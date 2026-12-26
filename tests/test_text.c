/* Checks json.c, text.c, history.c and config.c on the Mac (make test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/json.h"
#include "../src/text.h"
#include "../src/history.h"
#include "../src/config.h"

static long mem_used;
void *mem_alloc(unsigned long n) { mem_used += n; return malloc(n); }
void mem_free(void *p, unsigned long n) { mem_used -= n; free(p); }

/* The conversation in short: role letter and first character of the text. */
static const char *summary(void)
{
    static char s[200];
    const struct message *m;
    char *p = s;
    for (m = history_first(); m; m = m->next) {
        *p++ = "UMAR"[m->role];
        *p++ = m->text[0];
    }
    *p = 0;
    return s;
}
static void fill(int n)
{
    char t[101];
    int i;
    memset(t, 'x', 100); t[100] = 0;
    for (i = 0; i < n; i++) {
        t[0] = '1' + i; history_add(USER, t);
        t[0] = 'a' + i; history_add(MODEL, t);
    }
}

static int failures, total;
static void check(const char *what, const char *a, const char *b)
{
    total++;
    if (a == b || (a && b && !strcmp(a, b))) return;
    failures++;
    printf("FAILED %s: [%s] instead of [%s]\n", what, a ? a : "NULL", b ? b : "NULL");
}
static const char *latin1(const char *p)
{
    static char s[200];
    struct utf8 e = { 0, 0 };
    for (s[0] = 0; *p; p++) strcat(s, utf8_to_latin1(&e, *p));
    return s;
}
static char *delta(char *l, const char *name)
{
    return json_string(json_member(json_member(json_element(
        json_member(l, "choices"), 0), "delta"), name));
}
int main(void)
{
    char a[] = "{\"x\":{\"content\":\"piege\",\"t\":[1,{\"a\":\"}]\"}]},\"choices\" : [ {\"finish_reason\":null,\"delta\":{\"content\":\"l\\\"\\u00e9t\\u00e9\\n\\\\\\ud83d\\ude00\"}}]}";
    char b[] = "{\"choices\":[],\"usage\":{\"n\":3}}";
    char c[] = "{\"choices\":[{\"delta\":{\"role\":\"assistant\",\"content\":null}}]}";
    char d[] = "{\"choices\":[{\"delta\":{\"content\":\"coup";
    char e[] = "[10,\"deux\",[3]]";
    char u[20];
    int i;
    check("echappements", delta(a, "content"), "l\"été\n\\\xF0\x9F\x98\x80");
    check("tableau vide", delta(b, "content"), NULL);
    check("null", delta(c, "content"), NULL);
    check("absent", delta(c, "reasoning_content"), NULL);
    check("tronque", delta(d, "content"), "coup");
    check("element", json_string(json_element(e, 1)), "deux");
    check("hors tableau", json_element(e, 3), NULL);
    check("accents", latin1("été ç"), "\xE9t\xE9 \xE7");
    check("remplacements", latin1("l’œuf — 5 € → “oui”…"), "l'oeuf - 5 EUR -> \"oui\"...");
    check("emoji", latin1("a😀b"), "a?b");
    check("commande console", latin1("a\x1B[2Jb\xC2\x9B" "c"), "a[2Jbc");
    check("utf8 invalide", latin1("a\x80" "b\xC3z"), "a?bz");
    {   /* no replacement longer than the original, over the whole basic plane */
        long c; int worst = 0;
        for (c = 0x80; c < 0x10000; c++) {
            struct utf8 x = { 0, 0 };
            int n = c < 0x800 ? 2 : 3, k; size_t s = 0;
            for (k = 0; k < n; k++)
                s += strlen(utf8_to_latin1(&x, k ? 0x80 | (c >> 6 * (n - 1 - k) & 0x3F)
                    : (n == 2 ? 0xC0 : 0xE0) | c >> 6 * (n - 1)));
            if ((int)s > n) worst++;
        }
        check("longueur", worst ? "trop long" : "", "");
    }
    latin1_to_utf8("\xE9t\xE9", u);
    check("vers utf8", u, "été");
    fill(5);
    history_add(USER, "?");
    check("suite", summary(), "U1MaU2MbU3McU4MdU5MeU?");
    history_forget(750);
    check("oubli", summary(), "U1M[U4MdU5MeU?");
    check("sous la cible", history_bytes() <= 750 ? "oui" : "non", "oui");
    history_forget(500);
    check("second oubli", summary(), "U1M[U5MeU?");
    history_forget(0);
    check("oubli extreme", summary(), "U1M[U?");
    check("plus rien", history_forget(0) ? "oui" : "non", "non");
    check("note unique", summary(), "U1M[U?");
    history_remove_last();
    check("retrait", summary(), "U1M[");
    history_clear();
    check("une seule demande", (fill(0), history_add(USER, "z"), history_forget(0), summary()), "Uz");
    history_clear();
    history_add(USER, "1");
    for (i = 0; i < 4; i++) {
        char x[101];
        memset(x, 'x', 100); x[100] = 0;
        x[0] = 'a' + i; history_add(CALL, x);
        x[0] = 'A' + i; history_add(RESULT, x);
    }
    check("etapes", summary(), "U1AaRAAbRBAcRCAdRD");
    history_forget(700);
    check("oubli d'etapes", summary(), "U1M[AcRCAdRD");
    history_forget(0);
    check("derniere etape gardee", summary(), "U1M[AdRD");
    history_add(MODEL, "fin"); history_add(USER, "2");
    history_forget(0);
    check("etapes d'un echange passe", summary(), "U1M[U2");
    history_clear();
    check("complet", json_is_complete(" {\"a\":\"}\",\"b\":[1]} ") ? "oui" : "non", "oui");
    check("incomplet", json_is_complete("{\"a\":\"b}") || json_is_complete("{\"a\":[1}") || json_is_complete("") ? "oui" : "non", "non");
    check("memoire", mem_used || history_bytes() ? "fuite" : "", "");
    {
        char l1[] = "  # comment\n", l2[] = "\n", l3[] = " thinking =  High \r\n", l4[] = "nonsense\n", l5[] = "COLOR = red";
        check("comment", config_line(l1), NULL);
        check("blank line", config_line(l2), NULL);
        check("line", config_line(l3), NULL);
        check("level", config_thinking_name(), "high");
        check("no equals", config_line(l4), "expected NAME = value");
        check("unknown", config_line(l5), "unknown setting");
        check("budget high", config_think_budget(100000) == 8192 ? "ok" : "", "ok");
        check("budget capped", config_think_budget(8000) == 4000 ? "ok" : "", "ok");
        config_set("THINKING", "low");
        check("budget low", config_think_budget(100000) == 512 ? "ok" : "", "ok");
        check("provider", config_set("PROVIDER", "Ollama"), NULL);
        check("provider name", config_provider_name(), "ollama");
        check("bad provider", config_set("PROVIDER", "x"), "expected LLAMACPP or OLLAMA");
        check("endpoint", config_set("ENDPOINT", "http://mac.local:1234/v1/"), NULL);
        check("host", config.host, "mac.local");
        check("path", config.path, "/v1");
        check("port", config.port == 1234 ? "ok" : "", "ok");
        check("short endpoint", config_set("ENDPOINT", "10.0.0.2"), NULL);
        check("default port", config.port == 80 && !*config.path ? "ok" : "", "ok");
        check("https", config_set("ENDPOINT", "https://x/v1"), "https is not supported, use http");
        check("bad port", config_set("ENDPOINT", "http://x:99999/v1"), "bad port number");
        check("bad port text", config_set("ENDPOINT", "http://x:80a/v1"), "bad port number");
        check("kept", config.host, "10.0.0.2");
        check("temperature", config_set("TEMPERATURE", "0.7"), NULL);
        check("bad temperature", config_set("TEMPERATURE", "1,5") ? "refused" : "", "refused");
        check("json injection", config_set("TEMPERATURE", "1.") ? "refused" : "", "refused");
        check("context", config_set("CONTEXT", "12x"), "expected a number");
        check("context auto", config_set("CONTEXT", "Auto"), NULL);
    }
    check("control code on screen", latin1("a\rb"), "ab");
    {
        struct utf8 s = { 0, 0 };
        check("control code in file", utf8_to_file(&s, '\r'), "\r");
        utf8_to_file(&s, 0xC2);
        check("0x9B in file", utf8_to_file(&s, 0x9B), "\x9B");
    }
    check("find", find_bytes("aab\0aab", 7, "aab", 3, 1) == 4 ? "ok" : "", "ok");
    check("find at end only", find_bytes("aab", 3, "aabc", 4, 0) == -1 ? "ok" : "", "ok");
    check("find nothing", find_bytes("aab", 3, "", 0, 0) == -1 ? "ok" : "", "ok");
    check("answer limit", config_answer_limit(16384) == 4096 && config_answer_limit(8192) == 2048
          && config_answer_limit(131072) == 4096 ? "ok" : "", "ok");
    check("confirm", config_set("CONFIRM", "maybe"), "expected on or off");
    {   /* the file shipped with the program must be valid */
        FILE *f = fopen("GuruCode.conf", "r");
        char line[256]; const char *e = f ? NULL : "missing";
        while (f && !e && fgets(line, sizeof line, f)) e = config_line(line);
        if (f) fclose(f);
        check("shipped file", e, NULL);
    }
    printf("%d tests, %d failure(s)\n", total, failures);
    return failures != 0;
}
