#include <string.h>
#include <exec/types.h>
#include <proto/exec.h>
#include <utility/tagitem.h>          /* Tag, that the next one needs with GCC 16 */
#include <proto/amisslmaster.h>
#include <proto/amissl.h>
#include <libraries/amisslmaster.h>
#include <amissl/tags.h>
#include <openssl/ssl.h>
#include <openssl/x509_vfy.h>
#include "tls.h"

/* Any AmiSSL 6 will do. AmiSSL 5 has its functions at other places. */
#define API AMISSL_V4xx

struct Library *AmiSSLMasterBase, *AmiSSLBase, *AmiSSLExtBase;

static SSL_CTX *settings;
static SSL *connection;
static LONG socket_errno;

static BOOL open_master(void)
{
    return (AmiSSLMasterBase = OpenLibrary("amisslmaster.library", AMISSLMASTER_MIN_VERSION))
        && InitAmiSSLMaster(API, FALSE);
}

static void close_master(void)
{
    if (AmiSSLMasterBase) CloseLibrary(AmiSSLMasterBase);
    AmiSSLMasterBase = NULL;
}

BOOL tls_available(void)
{
    BOOL ok;

    if (AmiSSLBase) return TRUE;
    ok = open_master();
    close_master();
    return ok;
}

void tls_end(void)
{
    if (settings) SSL_CTX_free(settings);
    settings = NULL;
    if (AmiSSLBase) CloseAmiSSL();
    AmiSSLBase = AmiSSLExtBase = NULL;
    close_master();
}

/* OpenSSL on the 4 KB of a Shell overwrites memory and brings the machine down. */
static BOOL stack_is_large(void)
{
    struct Task *me = FindTask(NULL);

    return (ULONG)me->tc_SPUpper - (ULONG)me->tc_SPLower >= 60000;
}

static BOOL start(struct Library *bsdsocket)
{
    struct TagItem tags[] = {
        { AmiSSL_UsesOpenSSLStructs, FALSE },
        { AmiSSL_GetAmiSSLBase, (ULONG)&AmiSSLBase },
        { AmiSSL_GetAmiSSLExtBase, (ULONG)&AmiSSLExtBase },
        { AmiSSL_SocketBase, (ULONG)bsdsocket },
        { AmiSSL_ErrNoPtr, (ULONG)&socket_errno },
        { TAG_DONE, 0 }
    };

    if (settings) return TRUE;
    if (open_master() && OpenAmiSSLTagList(API, tags) == 0
        && (settings = SSL_CTX_new(TLS_client_method()))) {
        /* The certificates that AmiSSL trusts, in AmiSSL:Certs. */
        SSL_CTX_set_default_verify_paths(settings);
        SSL_CTX_set_verify(settings, SSL_VERIFY_PEER, NULL);
        /* Many servers close without a word. The end of the data is checked by
           the size that HTTP gives. */
        SSL_CTX_set_options(settings, SSL_OP_IGNORE_UNEXPECTED_EOF);
        /* The newer methods, proposed by default, are very slow on a 68k. */
        SSL_CTX_set1_groups_list(settings, "X25519:P-256");
        return TRUE;
    }
    tls_end();
    return FALSE;
}

/* The certificate must be the one of `host`, a name or a numeric address. */
static BOOL expect_host(const char *host)
{
    return host[strspn(host, "0123456789.")] ? SSL_set1_dnsname(connection, host)
                                             : SSL_set1_ipaddr(connection, host);
}

const char *tls_open(struct Library *bsdsocket, LONG sock, const char *host)
{
    static char message[200];
    long result;

    if (!stack_is_large()) return "HTTPS needs a larger stack.";
    if (!start(bsdsocket)) return "HTTPS needs AmiSSL 6.1 or later, which cannot be opened.";
    if (!(connection = SSL_new(settings)) || !SSL_set_fd(connection, sock)
        || !expect_host(host) || !SSL_set_tlsext_host_name(connection, host))
        return "Not enough memory for a secure connection.";
    if (SSL_connect(connection) == 1) return NULL;
    if ((result = SSL_get_verify_result(connection)) == X509_V_OK)
        return "The secure connection was refused.";
    strcpy(message, "The certificate of this server is not valid: ");
    strncat(message, X509_verify_cert_error_string(result), 80);
    strcat(message, result == X509_V_ERR_CERT_NOT_YET_VALID || result == X509_V_ERR_CERT_HAS_EXPIRED
           ? ". Is the clock of the Amiga right?" : ".");
    return message;
}

void tls_close(void)
{
    if (connection) SSL_free(connection);
    connection = NULL;
}

LONG tls_send(const char *p, LONG n) { return SSL_write(connection, p, n); }

LONG tls_recv(unsigned char *p, LONG n)
{
    LONG got = SSL_read(connection, p, n);

    if (got > 0) return got;
    return SSL_get_error(connection, got) == SSL_ERROR_ZERO_RETURN ? 0 : -1;
}
