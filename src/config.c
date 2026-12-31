#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"

/* vbcc makes this assign on the C headers of the NDK, wherever it is installed. */
#define AUTODOCS_DEFAULT "vincludeos3:/Autodocs"

struct config config = {
    LLAMACPP, "127.0.0.1", "/v1", 8081, "", 0, THINK_MEDIUM, 0, 4096, "", 0, 1, 1, 1,
    AUTODOCS_DEFAULT, 0, 0, 0, ""
};

static const char *const providers[] = { "llamacpp", "ollama", "openai", "openrouter", "claude" };
static const char *const levels[] = { "off", "low", "medium", "high", "xhigh" };

static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int same_word(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return lower(*a) == lower(*b);
}

static const char *set_text(char *to, size_t size, const char *value)
{
    if (strlen(value) >= size) return "value too long";
    strcpy(to, value);
    return NULL;
}

static const char *set_number(long *to, const char *value, long min)
{
    const char *p = value;

    while (*p >= '0' && *p <= '9') p++;
    if (!*value || *p || p - value > 7) return "expected a number";
    if (atol(value) < min) return "number too small";
    *to = atol(value);
    return NULL;
}

static const char *set_switch(int *to, const char *value)
{
    if (!same_word(value, "on") && !same_word(value, "off")) return "expected on or off";
    *to = same_word(value, "on");
    return NULL;
}

/* http[s]://host[:port][/path] */
static const char *set_endpoint(const char *value)
{
    char host[sizeof config.host];
    const char *p, *error;
    size_t n;
    int tls = !strncmp(value, "https://", 8);
    long port = tls ? 443 : 80;

    if (tls) value += 8;
    else if (!strncmp(value, "http://", 7)) value += 7;
    n = strcspn(value, ":/");
    if (!n || n >= sizeof host) return "expected http://host:port/path";
    memcpy(host, value, n);
    host[n] = 0;
    p = value + n;
    if (*p == ':') {
        char digits[8];

        n = strcspn(++p, "/");
        if (n >= sizeof digits) return "bad port number";
        memcpy(digits, p, n);
        digits[n] = 0;
        if (set_number(&port, digits, 1) || port > 65535) return "bad port number";
        p += n;
    }
    n = strlen(p);
    while (n && p[n - 1] == '/') n--;
    if (n >= sizeof config.path) return "value too long";
    if ((error = set_text(config.host, sizeof config.host, host))) return error;
    memcpy(config.path, p, n);
    config.path[n] = 0;
    config.port = port;
    config.tls = tls;
    return NULL;
}

static const char *set_thinking(const char *value)
{
    int i;

    for (i = THINK_OFF; i <= THINK_XHIGH; i++)
        if (same_word(value, levels[i])) {
            config.thinking = i;
            return NULL;
        }
    return "expected off, low, medium, high or xhigh";
}

static const char *set_provider(const char *value)
{
    int i;

    for (i = LLAMACPP; i <= CLAUDE; i++)
        if (same_word(value, providers[i])) {
            config.provider = i;
            return NULL;
        }
    return "expected LLAMACPP, OLLAMA, OPENAI, OPENROUTER or CLAUDE";
}

static const char *set_temperature(const char *value)
{
    if (same_word(value, "auto")) value = "";
    else if (*value < '0' || *value > '9' || strspn(value, "0123456789.") != strlen(value)
             || strchr(value, '.') != strrchr(value, '.') || value[strlen(value) - 1] == '.')
        return "expected a number such as 0.7, or auto";
    return set_text(config.temperature, sizeof config.temperature, value);
}

static const char *set_auto_compact(const char *value)
{
    long n = 0;

    if (!same_word(value, "off") && (set_number(&n, value, 30) || n > 95))
        return "expected OFF, or a number from 30 to 95";
    config.auto_compact = n;
    return NULL;
}

const char *config_set(const char *name, const char *value)
{
    if (same_word(name, "PROVIDER")) return set_provider(value);
    if (same_word(name, "ENDPOINT")) return set_endpoint(value);
    if (same_word(name, "MODEL")) return set_text(config.model, sizeof config.model, value);
    if (same_word(name, "CONTEXT")) {
        if (!same_word(value, "auto")) return set_number(&config.context, value, 256);
        config.context = 0;
        return NULL;
    }
    if (same_word(name, "AUTOCOMPACT")) return set_auto_compact(value);
    if (same_word(name, "THINKING")) return set_thinking(value);
    if (same_word(name, "THINKTOKENS")) {
        if (!same_word(value, "auto")) return set_number(&config.think_tokens, value, 64);
        config.think_tokens = 0;
        return NULL;
    }
    if (same_word(name, "ANSWERTOKENS")) return set_number(&config.answer_tokens, value, 64);
    if (same_word(name, "KEYFILE")) return set_text(config.key_file, sizeof config.key_file, value);
    if (same_word(name, "AUTODOCS"))
        return set_text(config.autodocs, sizeof config.autodocs,
                        same_word(value, "auto") ? AUTODOCS_DEFAULT : value);
    if (same_word(name, "TEMPERATURE")) return set_temperature(value);
    if (same_word(name, "STATS")) return set_switch(&config.stats, value);
    if (same_word(name, "SHOWTHINKING")) return set_switch(&config.show_thinking, value);
    if (same_word(name, "CONFIRMRUN")) return set_switch(&config.confirm_run, value);
    if (same_word(name, "CONFIRMFETCH")) return set_switch(&config.confirm_fetch, value);
    if (same_word(name, "CONFIRM")) return set_switch(&config.confirm, value);
    return "unknown setting";
}

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static char *trim(char *p)
{
    char *end = p + strlen(p);

    while (end > p && is_space(end[-1])) *--end = 0;
    while (is_space(*p)) p++;
    return p;
}

const char *config_line(char *line)
{
    char *value;

    line = trim(line);
    if (!*line || *line == '#' || *line == ';') return NULL;
    if (!(value = strchr(line, '='))) return "expected NAME = value";
    *value++ = 0;
    return config_set(trim(line), trim(value));
}

const char *config_provider_name(void) { return providers[config.provider]; }

const char *config_thinking_name(void) { return levels[config.thinking]; }

const char *config_effort(const char *accepted)
{
    static const char *const scale[] = { "minimal", "low", "medium", "high", "xhigh", "max" };
    int wanted = config.thinking, step, i;  /* same order: LOW is scale[1] */

    if (!*accepted) return NULL;
    if (config.thinking == THINK_OFF) return "none";
    for (step = 0; step < 6; step++)
        for (i = wanted + step; ; i = wanted - step) {      /* above, then below */
            char quoted[12] = "\"";

            if (i >= 0 && i < 6) {
                strcat(quoted, scale[i]);
                strcat(quoted, "\"");
                if (strstr(accepted, quoted)) return scale[i];
            }
            if (i <= wanted) break;
        }
    return NULL;
}

long config_answer_limit(long context)
{
    return config.answer_tokens < context / 4 ? config.answer_tokens : context / 4;
}

long config_think_budget(long context)
{
    long n = config.think_tokens;

    if (config.thinking == THINK_OFF) return 0;
    if (!n) {                               /* long enough to plan a change in a source */
        n = context / 8;
        if (n < 2048) n = 2048;
        if (n > 8192) n = 8192;
    }
    if (config.thinking == THINK_LOW) n /= 4;
    if (config.thinking >= THINK_HIGH) n *= 4;
    return n < context / 4 ? n : context / 4;
}
