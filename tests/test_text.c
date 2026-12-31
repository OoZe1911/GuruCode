/* Checks json.c, text.c, history.c and config.c on the Mac (make test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/json.h"
#include "../src/text.h"
#include "../src/history.h"
#include "../src/config.h"
#include "../src/url.h"
#include "../src/html.h"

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
static char page[2000];
static void to_page(char c) { size_t n = strlen(page); if (n < sizeof page - 1) page[n] = c; }
static const char *html(const char *p)
{
    memset(page, 0, sizeof page);
    static struct url here;
    url_parse(&here, "http://h.i:81/d/e");
    html_start(to_page, &here);
    while (*p) html_byte(*p++);
    html_end();
    return page;
}
static struct url web;
static const char *address(const char *error)
{
    static char t[1200];
    if (error) return error;
    snprintf(t, sizeof t, "%d %s %ld %s", web.tls, web.host, web.port, web.path);
    return t;
}
static const char *stripped(const char *p)
{
    static char t[100];
    strcpy(t, p);
    t[strip_sequences(t, strlen(t))] = 0;
    return t;
}
static const char *guessed(const char *p)
{
    static char t[100];
    struct guess g = { { 0 }, 0, 0 };
    *t = 0;
    do strcat(t, guess_utf8(&g, *p)); while (*p++);
    return t;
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
#define YES(x) ((x) ? "oui" : "non")
    check("commentaire", YES(has_comment("List ; Info")), "oui");
    check("commentaire, ligne 2", YES(has_comment("List\nInfo;Avail")), "oui");
    check("sans commentaire", YES(has_comment("List\nInfo")), "non");
    check("; entre guillemets", YES(has_comment("Search a.c \"x;\" ALL")), "non");
    check("guillemet protege", YES(has_comment("Echo \"a*\";b\"")), "non");
    check("guillemet non ferme", YES(has_comment("Echo \"a\nList ; Info")), "oui");
    check("search", YES(last_command_is("Search a.c \"x\"", "search")), "oui");
    check("search, derniere ligne", YES(last_command_is("List\n  SEARCH a x\n \n", "search")), "oui");
    check("search, premiere ligne", YES(last_command_is("Search a x\nList", "search")), "non");
    check("autre commande", YES(last_command_is("SearchAll x", "search")), "non");
    {
        char l[40];
        #define GOES(x) (strcpy(l, x), goes_on(l) ? l : "end")
        check("suite", GOES("one \\\n"), "one \n");
        check("suite, espaces", GOES("one\\  \n"), "one\n");
        check("suite, ligne vide", GOES("\\\n"), "\n");
        check("suite, deux barres", GOES("a\\\\\n"), "a\\\n");
        check("suite, sans fin de ligne", GOES("a\\"), "a\n");
        check("fin", GOES("a\\b\n"), "end");
        check("fin, ligne vide", GOES("\n"), "end");
    }
    check("commande vide", YES(last_command_is("", "search")), "non");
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
    history_add(USER, "1"); history_add(THOUGHT, "t"); history_add(CALL, "a");
    history_add(RESULT, "A"); history_add(THOUGHT, "u"); history_add(MODEL, "m");
    history_remove_thoughts();
    check("thoughts removed", summary(), "U1AaRAMm");
    {
        struct message *last = history_last();

        history_add(THOUGHT, "t"); history_add(MODEL, "n"); history_add(CALL, "b");
        history_drop_turn(last);
        check("turn dropped", summary(), "U1AaRAMmMn");
        history_add(USER, "2"); history_add(MODEL, "s");
        history_compact(history_last()->text);
        check("compacted", summary(), "U1M[");
        check("summary", strchr(history_last()->text, '\n'), "\ns");
    }
    history_clear();
    {
        char l[] = "{\"item\":{\"a\":[\"}\"]},\"b\":1}", *item = json_member(l, "item");
        *json_end(item) = 0;
        check("fin de valeur", item, "{\"a\":[\"}\"]}");
    }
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
        check("budget high", config_think_budget(100000) == 25000 ? "ok" : "", "ok");
        check("budget capped", config_think_budget(8000) == 2000 ? "ok" : "", "ok");
        config_set("THINKING", "low");
        check("budget low", config_think_budget(100000) == 2048 ? "ok" : "", "ok");
        config_set("THINKING", "medium");
        check("budget auto", config_think_budget(65536) == 8192 ? "ok" : "", "ok");
        check("budget auto, middle", config_think_budget(32768) == 4096 ? "ok" : "", "ok");
        check("budget auto, small", config_think_budget(16384) == 2048 ? "ok" : "", "ok");
        check("budget set", config_set("THINKTOKENS", "3000"), NULL);
        check("budget as set", config_think_budget(100000) == 3000 ? "ok" : "", "ok");
        check("budget back to auto", config_set("THINKTOKENS", "Auto"), NULL);
        check("budget auto again", config_think_budget(65536) == 8192 ? "ok" : "", "ok");
        {
            const char *qwen = "\"low\",\"high\",\"xhigh\"", *old = "\"low\",\"medium\",\"xhigh\"";

            check("effort, none told", config_effort(""), NULL);
            check("effort, unknown words", config_effort("false,true"), NULL);
            check("effort, medium missing", config_effort(qwen), "high");
            check("effort, exact", config_effort(old), "medium");
            check("effort, only below", config_effort("\"minimal\""), "minimal");
            config_set("THINKING", "high");
            check("effort, high missing", config_effort(old), "xhigh");
            check("effort, high is not xhigh", config_effort(qwen), "high");
            check("effort, far below", config_effort("\"low\""), "low");
            check("xhigh", config_set("THINKING", "XHigh"), NULL);
            check("effort, xhigh", config_effort(qwen), "xhigh");
            check("effort, xhigh missing", config_effort("\"low\",\"high\""), "high");
            check("budget xhigh", config_think_budget(100000) == 25000 ? "ok" : "", "ok");
            check("bad level", config_set("THINKING", "huge"), "expected off, low, medium, high or xhigh");
            config_set("THINKING", "low");
            check("effort, low", config_effort(qwen), "low");
            config_set("THINKING", "off");
            check("effort, off", config_effort(qwen), "none");
        }
        config_set("THINKING", "low");
        check("provider", config_set("PROVIDER", "Ollama"), NULL);
        check("provider name", config_provider_name(), "ollama");
        check("bad provider", config_set("PROVIDER", "x"), "expected LLAMACPP, OLLAMA, OPENAI, OPENROUTER or CLAUDE");
        check("endpoint", config_set("ENDPOINT", "http://mac.local:1234/v1/"), NULL);
        check("host", config.host, "mac.local");
        check("path", config.path, "/v1");
        check("port", config.port == 1234 ? "ok" : "", "ok");
        check("short endpoint", config_set("ENDPOINT", "10.0.0.2"), NULL);
        check("default port", config.port == 80 && !*config.path ? "ok" : "", "ok");
        check("https", config_set("ENDPOINT", "https://x/v1"), NULL);
        check("https port", config.tls && config.port == 443 ? config.host : "", "x");
        config_set("ENDPOINT", "10.0.0.2");
        check("plain again", !config.tls && config.port == 80 ? "ok" : "", "ok");
        check("bad port", config_set("ENDPOINT", "http://x:99999/v1"), "bad port number");
        check("bad port text", config_set("ENDPOINT", "http://x:80a/v1"), "bad port number");
        check("kept", config.host, "10.0.0.2");
        check("auto compact", config_set("AUTOCOMPACT", "85"), NULL);
        check("auto compact value", config.auto_compact == 85 ? "85" : "", "85");
        check("auto compact off", config_set("AUTOCOMPACT", "off"), NULL);
        check("auto compact is off", config.auto_compact ? "" : "0", "0");
        check("auto compact 20", config_set("AUTOCOMPACT", "20") ? "refused" : "", "refused");
        check("auto compact 100", config_set("AUTOCOMPACT", "100") ? "refused" : "", "refused");
        check("auto compact 85%", config_set("AUTOCOMPACT", "85%") ? "refused" : "", "refused");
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
    {
        long at = -1;
        check("closest", closest_match("ab; ab  c;", 10, "ab c;", 5, &at) == 3 && at == 4 ? "ok" : "", "ok");
        check("closest none", closest_match("abc", 3, "x", 1, &at) == 0 ? "ok" : "", "ok");
    }
    check("find nothing", find_bytes("aab", 3, "", 0, 0) == -1 ? "ok" : "", "ok");
    check("answer limit", config_answer_limit(16384) == 4096 && config_answer_limit(8192) == 2048
          && config_answer_limit(131072) == 4096 ? "ok" : "", "ok");
    check("confirm", config_set("CONFIRM", "maybe"), "expected on or off");
    check("lha codes", stripped("files OK.\x9B" "K\n\x9B p\x9B" "27mend"), "files OK.\nend");
    check("esc codes", stripped("a\x1B[1;33mb\x1B" "cd\x9B"), "abd");
    check("utf-8 kept", guessed("\xC3\xA9t\xC3\xA9 \xE2\x82\xAC"), "\xC3\xA9t\xC3\xA9 \xE2\x82\xAC");
    check("latin-1 guessed", guessed("\xE9t\xE9 \xE0"), "\xC3\xA9t\xC3\xA9 \xC3\xA0");
    check("url", address(url_parse(&web, "http://m68k.aminet.net")), "0 m68k.aminet.net 80 /");
    check("url https", address(url_parse(&web, "HTTPS://a.b:8443/x y?q=\xC3\xA9#part")), "1 a.b 8443 /x%20y?q=%C3%A9");
    check("url injection", address(url_parse(&web, "http://a/b\r\nX: y")), "0 a 80 /b%0D%0AX:%20y");
    check("url host injection", url_parse(&web, "http://a\r\nb/") ? "refused" : "", "refused");
    check("url user", url_parse(&web, "http://me@host/") ? "refused" : "", "refused");
    check("url no scheme", url_parse(&web, "aminet.net/x"), "the address must start with http:// or https://");
    check("url port", url_parse(&web, "http://a:0/"), "bad port number in this address");
    url_parse(&web, "https://a.b/one/two/three?x=1");
    check("follow relative", address(url_follow(&web, "../four?y")), "1 a.b 443 /one/four?y");
    check("follow query", address(url_follow(&web, "?z=2")), "1 a.b 443 /one/four?z=2");
    check("follow root", address(url_follow(&web, "/r/./s")), "1 a.b 443 /r/s");
    check("follow above root", address(url_follow(&web, "/../../t")), "1 a.b 443 /t");
    check("follow same scheme", address(url_follow(&web, "//c.d/u")), "1 c.d 443 /u");
    check("follow other site", address(url_follow(&web, "http://e.f/v")), "0 e.f 80 /v");
    check("follow mail", url_follow(&web, "mailto:x@y"), "this kind of address is not supported");
    check("html", html("<!DOCTYPE html><html><head><title>A &amp; B</title><style>p{a:b}</style></head>"
                       "<body><p>Hello\n  <b>big</b> world</p><script>if (a<b) x='</p>';</script><p>End"),
          "A & B\nHello big world\nEnd\n");
    check("html link", html("<a class=\"x y\" href=\"/s?a=1&amp;b=2\">Next</a> <a href='#top'>Top</a> <a href=z><img></a>."),
          "Next <http://h.i:81/s?a=1&b=2> Top .\n");
    check("html table", html("<table><tr><td>a<td>b</tr><tr><td>c</td><td>d</td></tr></table>"), "a | b\nc | d\n");
    check("html list", html("<ul><li><p>one<li></li><li>two</ul>"), "- one\n- two\n");
    check("html pre", html("x<pre>a  b\n c</pre>y"), "x\na  b\n c\ny\n");
    check("html entities", html("&eacute;&#233;&#xE9; &unknown; a&b &lt;p&gt; 1 < 2"),
          "\xC3\xA9\xC3\xA9\xC3\xA9 &unknown; a&b <p> 1 < 2\n");
    check("html comment", html("a<!-- <p>no > -- x --><!---->b"), "ab\n");
    check("html quotes", html("<img alt=\"a > b\">c <p title=it's>d"), "c\nd\n");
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
