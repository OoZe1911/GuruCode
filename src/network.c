#include <string.h>
#include <stdlib.h>
#include <exec/types.h>
#include <dos/dos.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <proto/exec.h>
#include <proto/bsdsocket.h>
#include "network.h"
#include "tls.h"

struct Library *SocketBase;
const char *network_error;
BOOL interrupted, network_reused;
LONG recv_count;
char response_type[64], response_location[900];
LONG response_size;

static LONG sock = -1;
static char open_host[128];
static LONG open_port;
static BOOL will_close, ended;              /* told by the server; answer read to its end */
static BOOL secure, keep_library;            /* AmiSSL holds bsdsocket.library */

static char output[1024];
static LONG output_len, byte_count;
static BOOL counting;

static unsigned char input[4096];
static LONG input_len, input_pos;
static BOOL chunked;
static LONG left;                          /* of the chunk or of the body; -1: unknown */

/* A Ctrl-C wakes up the network call without consuming the signal. */
static BOOL fail(const char *message)
{
    if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
        interrupted = TRUE;
        message = "Interrupted.";
    }
    if (!network_error) network_error = message;
    return FALSE;
}

BOOL network_available(void)
{
    struct Library *l = OpenLibrary("bsdsocket.library", 4);

    if (l) CloseLibrary(l);
    return l != NULL;
}

BOOL network_open(const char *host, LONG port, BOOL tls)
{
    struct sockaddr_in a;
    const char *error;

    network_error = NULL;
    interrupted = FALSE;
    output_len = input_len = input_pos = 0;
    counting = FALSE;
    network_reused = sock >= 0 && port == open_port && tls == secure && !strcmp(host, open_host);
    if (network_reused) return TRUE;
    network_close();
    if (!SocketBase && !(SocketBase = OpenLibrary("bsdsocket.library", 4)))
        return fail("No bsdsocket.library: the network is not running.");

    memset(&a, 0, sizeof a);
    a.sin_len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = inet_addr((STRPTR)host);
    if (a.sin_addr.s_addr == INADDR_NONE) {
        struct hostent *h = gethostbyname((STRPTR)host);
        if (!h) return fail("Server name not found.");
        memcpy(&a.sin_addr, h->h_addr_list[0], sizeof a.sin_addr);
    }
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0)
        return fail("Cannot create a connection.");
    if (connect(sock, (struct sockaddr *)&a, sizeof a) < 0)
        return fail("The server does not answer: is it running?");
    if (tls) {
        secure = keep_library = TRUE;
        if ((error = tls_open(SocketBase, sock, host))) return fail(error);
    }
    if (strlen(host) < sizeof open_host) strcpy(open_host, host);
    else *open_host = 0;
    open_port = port;
    return TRUE;
}

void network_close(void)
{
    if (secure) tls_close();
    secure = FALSE;
    if (sock >= 0) CloseSocket(sock);
    sock = -1;
    if (SocketBase && !keep_library) {
        CloseLibrary(SocketBase);
        SocketBase = NULL;
    }
}

void network_keep(void)
{
    int i;

    /* The end of the answer is usually waiting, after its last useful byte. */
    for (i = 0; i < 1024 && !ended && response_byte() >= 0; i++) ;
    if (!ended || will_close || network_error) network_close();
}

void network_end(void)
{
    network_close();
    tls_end();
    keep_library = FALSE;
    network_close();
}

/* --- Sending --- */

/* With the error number of the system, to find the cause. */
static BOOL send_failed(void)
{
    static char message[64];
    char *p;
    LONG n = secure ? 0 : Errno();

    strcpy(message, "The server broke off while sending");
    p = message + strlen(message);
    if (n > 0 && n < 1000) {
        strcpy(p, " (network error ");
        p += strlen(p);
        if (n >= 100) *p++ = '0' + n / 100;
        if (n >= 10) *p++ = '0' + n / 10 % 10;
        *p++ = '0' + n % 10;
        *p++ = ')';
    }
    strcpy(p, ".");
    return fail(message);
}

static void flush_output(void)
{
    LONG i = 0, n;

    while (i < output_len && !network_error) {
        n = secure ? tls_send(output + i, output_len - i) : send(sock, output + i, output_len - i, 0);
        if (n <= 0) send_failed();
        else i += n;
    }
    output_len = 0;
}

static void put_byte(char c)
{
    if (counting) { byte_count++; return; }
    if (output_len == sizeof output) flush_output();
    output[output_len++] = c;
}

void count_begin(void) { counting = TRUE; byte_count = 0; }
LONG count_end(void) { counting = FALSE; return byte_count; }

void put(const char *p) { while (*p) put_byte(*p++); }

void put_part(const char *p, LONG n) { while (n-- > 0) put_byte(*p++); }

void put_number(LONG n)
{
    char t[12], *p = t + sizeof t - 1;

    *p = 0;
    do *--p = '0' + n % 10; while (n /= 10);
    put(p);
}

void put_json(const char *p)
{
    static const char hex[] = "0123456789abcdef";
    unsigned char c;

    while ((c = *p++)) {
        if (c == '"' || c == '\\') { put_byte('\\'); put_byte(c); }
        else if (c == '\n') put("\\n");
        else if (c < 0x20) {
            put("\\u00");
            put_byte(hex[c >> 4]);
            put_byte(hex[c & 15]);
        } else put_byte(c);
    }
}

BOOL put_flush(void) { flush_output(); return !network_error; }

/* --- Receiving --- */

static LONG next_byte(void)
{
    if (input_pos == input_len) {
        if (network_error) return -1;
        input_pos = 0;
        input_len = secure ? tls_recv(input, sizeof input) : recv(sock, input, sizeof input, 0);
        recv_count++;
        if (input_len <= 0) {
            if (input_len < 0) fail("Connection lost while receiving.");
            input_len = 0;
            return -1;
        }
        /* The signal may come while data is already available. */
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) {
            fail(NULL);
            input_len = 0;
            return -1;
        }
    }
    return input[input_pos++];
}

/* Line without its ending, cut to `max`; FALSE if the connection is lost. */
static BOOL read_line(char *s, LONG max)
{
    LONG n = 0, c;

    while ((c = next_byte()) != '\n') {
        if (c < 0) return fail("Incomplete answer from the server.");
        if (c != '\r' && n < max - 1) s[n++] = c;
    }
    s[n] = 0;
    return TRUE;
}

/* Value of the header if `l` has this name (given in lower case), or NULL. */
static const char *header_value(const char *l, const char *name)
{
    for (; *name; l++, name++)
        if ((*l >= 'A' && *l <= 'Z' ? *l + 32 : *l) != *name) return NULL;
    while (*l == ' ') l++;
    return l;
}

static void copy_value(char *to, LONG size, const char *value)
{
    strncpy(to, value, size - 1);
    to[size - 1] = 0;
}

LONG response_status(void)
{
    char l[1024];
    const char *v;
    LONG code;

    chunked = will_close = ended = FALSE;
    left = -1;
    *response_type = *response_location = 0;
    if (!read_line(l, sizeof l)) return -1;
    if (strncmp(l, "HTTP/1.", 7) || strlen(l) < 12) {
        fail("This server does not speak HTTP.");
        return -1;
    }
    code = atol(l + 9);
    for (;;) {
        if (!read_line(l, sizeof l)) return -1;
        if (!*l) break;
        if ((v = header_value(l, "content-length:"))) left = atol(v);
        else if ((v = header_value(l, "transfer-encoding:")) && header_value(v, "chunked"))
            chunked = TRUE;
        else if ((v = header_value(l, "connection:"))) will_close = header_value(v, "close") != NULL;
        else if ((v = header_value(l, "content-type:"))) copy_value(response_type, sizeof response_type, v);
        else if ((v = header_value(l, "location:"))) copy_value(response_location, sizeof response_location, v);
    }
    response_size = chunked ? -1 : left;
    if (chunked) left = 0;
    return code;
}

LONG response_byte(void)
{
    LONG c;

    if (chunked && left == 0) {
        char l[32];

        if (!read_line(l, sizeof l)) return -1;
        if (!*l && !read_line(l, sizeof l)) return -1;  /* end of the previous chunk */
        left = strtol(l, NULL, 16);
        if (left <= 0) {
            while (read_line(l, sizeof l) && *l) ;      /* what follows the last chunk */
            ended = !network_error;
            chunked = FALSE;
            left = 0;
            return -1;
        }
    }
    if (left == 0) {
        ended = TRUE;
        return -1;
    }
    if ((c = next_byte()) < 0) {
        if (left > 0) fail("Incomplete answer from the server.");
        return -1;
    }
    if (left > 0) left--;
    return c;
}
