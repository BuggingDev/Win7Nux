// SPDX-License-Identifier: MIT
// Test of src/web.c: which addresses Gemini's read_page may have read, when
// the user typed an address, and what Run7 takes from Gemini's grounded
// replies. Build with cmake -DRUN7_TESTS=ON.

#include "../src/web.h"

#include <stdio.h>
#include <string.h>

static int failed, total;

static void check(bool ok, const char *what)
{
    total++;
    if (!ok)
    {
        failed++;
        printf("FAIL %s\n", what);
    }
}

// expected: the address as it is read, or NULL for refused
static void url(const char *given, const char *expected)
{
    const char *why = NULL;
    g_autofree char *got = web_url_check(given, &why);
    bool ok = expected ? got && strcmp(got, expected) == 0 && !why : !got && why && *why;
    if (!ok)
        printf("  %s gave %s (%s)\n", given ? given : "NULL", got ? got : "NULL", why ? why : "");
    g_autofree char *what = g_strdup_printf("%s %s", expected ? "reads" : "refuses", given ? given : "NULL");
    check(ok, what);
    if (got)
    {
        // What it gives is checked as it is
        g_autofree char *again = web_url_check(got, NULL);
        g_autofree char *same = g_strdup_printf("%s stays as it is", got);
        check(again && strcmp(again, got) == 0, same);
    }
}

static void typed(const char *address, const char *text, bool expected)
{
    const char *texts[] = { "an earlier question", text };
    bool got = web_address_typed(address, texts, G_N_ELEMENTS(texts));
    g_autofree char *what = g_strdup_printf("%s %s typed in “%s”", address, expected ? "is" : "is not", text);
    check(got == expected, what);
}

static const WebSource *source(const WebResult *r, guint i)
{
    return i < r->sources->len ? g_ptr_array_index(r->sources, i) : NULL;
}

int main(void)
{
    // Public web pages, as Run7 has them read
    url("https://kde.org/announcements/", "https://kde.org/announcements/");
    url("HTTPS://KDE.ORG./a?b=1#top", "https://kde.org/a?b=1#top");
    url("http://example.com:8080/x", "http://example.com:8080/x");
    url("https://tr.wikipedia.org/wiki/T%C3%BCrkiye", "https://tr.wikipedia.org/wiki/T%C3%BCrkiye");
    url("https://8.8.8.8/", "https://8.8.8.8/");
    url("https://172.32.0.1/", "https://172.32.0.1/");
    url("https://[2606:4700:4700::1111]/dns", "https://[2606:4700:4700::1111]/dns");
    {
        g_autofree char *idn = web_url_check("https://türkiye.gov.tr/x", NULL);
        check(idn && g_str_has_prefix(idn, "https://xn--") && g_str_has_suffix(idn, ".gov.tr/x"), "a host in Turkish letters is read as the DNS knows it");
    }

    // Not web pages
    url(NULL, NULL);
    url("", NULL);
    url("kde.org", NULL);
    url("ftp://ftp.example.com/file", NULL);
    url("file:///etc/passwd", NULL);
    url("javascript:alert(1)", NULL);
    url("data:text/html,hello", NULL);
    url("http:///path", NULL);
    url("https://exa mple.com/", NULL);
    url("https://example.com/\n", NULL);
    url("https://example.com/\t", NULL);
    url("http://user:password@example.com/", NULL);
    url("http://user@example.com/", NULL);
    url("http://ex%61mple.com/", "http://example.com/");  // the host is checked as GLib decodes it
    url("http://127%2e0%2e0%2e1/", NULL);
    url("http://loc%61lhost/", NULL);
    url("http://example..com/", NULL);
    url("HTTPS://KDE../a?b=1#top", NULL);  // found by fuzz-web: kde. passed, then failed as kde
    url("http://kde.org../", NULL);
    {
        GString *long_url = g_string_new("https://example.com/");
        while (long_url->len < 3000)
            g_string_append(long_url, "aaaaaaaaaa");
        url(long_url->str, NULL);
        g_string_free(long_url, TRUE);
    }

    // This computer, its network, and what no public server has
    const char *const local[] = {
        "http://localhost/", "http://LOCALHOST./admin", "http://app.localhost/", "http://127.0.0.1:8080/", "http://127.1/",
        "http://0x7f000001/", "http://2130706433/", "http://0177.0.0.1/", "http://0x7f.1/", "http://0/", "http://0.0.0.0/",
        "http://10.1.2.3/", "http://172.16.0.1/", "http://172.31.255.255/", "http://192.168.1.1/",
        "http://169.254.169.254/latest/meta-data/", "http://100.64.0.1/", "http://192.0.2.1/", "http://198.18.0.1/",
        "http://224.0.0.1/", "http://255.255.255.255/", "http://[::1]/", "http://[::]/", "http://[fe80::1%25eth0]/",
        "http://[fe80::1]/", "http://[fec0::1]/", "http://[fc00::1]/", "http://[fd12:3456::1]/", "http://[ff02::1]/",
        "http://[::ffff:127.0.0.1]/", "http://[::ffff:7f00:1]/", "http://[::127.0.0.1]/", "http://[64:ff9b::a00:1]/",
        "http://[2002:c0a8:101::1]/", "http://[2001:db8::1]/", "http://router/", "http://printer.local/", "http://nas.lan/",
        "http://wiki.corp/", "http://x.internal/", "http://box.home.arpa/", "http://site.test/", "http://a.example/",
        "http://host.localdomain/", "http://intranet.intranet/", "http://media.home/",
    };
    for (size_t i = 0; i < G_N_ELEMENTS(local); ++i)
        url(local[i], NULL);

    // An address the user typed, and what is not
    typed("https://kde.org/", "kde.org'daki son duyuruyu oku", true);
    typed("https://kde.org/", "What's new at KDE.org?", true);
    typed("https://kde.org/announcements/", "read https://www.kde.org/announcements/ please", true);
    typed("https://kde.org/announcements/", "read (kde.org/announcements).", true);
    typed("https://tr.wikipedia.org/wiki/T%C3%BCrkiye", "https://tr.wikipedia.org/wiki/Türkiye özetle", true);
    typed("https://[2606:4700::1111]/", "open https://[2606:4700::1111]", true);
    typed("https://kde.org/", "evil-kde.org", false);
    typed("https://kde.org/", "kde.org.tr", false);
    typed("https://kde.org/?d=secret", "what is new at kde.org", false);
    typed("https://kde.org/announcements/", "kde.org", false);
    typed("https://kde.org.evil.com/", "kde.org", false);
    typed("https://evil.com/kde.org", "kde.org", false);
    typed("https://kde.org/a", "kde.org/a/b", false);
    typed("https://kde.org/", "user@kde.org", false);
    check(!web_address_typed("https://kde.org/", NULL, 0), "nothing typed, nothing named");

    // Sites and Google's links
    g_autofree char *site = web_site("https://www.KDE.org/x");
    check(site && strcmp(site, "kde.org") == 0, "the site leaves www. off");
    g_autofree char *bare = web_site("https://www.com/");
    check(bare && strcmp(bare, "www.com") == 0, "www.com keeps its name");
    g_autofree char *none = web_site("not an address");
    check(!none, "no site in what is no address");
    g_autofree char *link = web_search_link("dolar kaç TL?");
    check(strcmp(link, "https://www.google.com/search?q=dolar%20ka%C3%A7%20TL%3F") == 0, "a search's link is Google's, escaped");

    // A grounded search: its text without thoughts, Google's searches once
    // each, sources once each and only web addresses
    WebResult *r = web_result_parse(
        "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Bugün \"},{\"thought\":true,\"text\":\"hmm\"},{\"text\":\"43,1 TL.\"}]},"
        "\"finishReason\":\"STOP\",\"groundingMetadata\":{\"webSearchQueries\":[\"dolar kuru\",\"usd try\",\"dolar kuru\",\"\",7],"
        "\"searchEntryPoint\":{\"renderedContent\":\"<div></div>\"},\"groundingChunks\":["
        "{\"web\":{\"uri\":\"https://vertexaisearch.cloud.google.com/grounding-api-redirect/AAA\",\"title\":\"bloomberght.com\"}},"
        "{\"web\":{\"uri\":\"https://vertexaisearch.cloud.google.com/grounding-api-redirect/BBB\",\"title\":\"bloomberght.com\"}},"
        "{\"web\":{\"uri\":\"javascript:alert(1)\",\"title\":\"x\"}},{\"retrievedContext\":{}},"
        "{\"web\":{\"uri\":\"https://www.reuters.com/markets/\",\"title\":\"Line\\none\\tand\\u0007more\"}}]}}]}",
        -1);
    check(r->text && strcmp(r->text, "Bugün 43,1 TL.") == 0, "the answer is its text without the thoughts");
    check(r->queries->len == 2 && strcmp(g_ptr_array_index(r->queries, 0), "dolar kuru") == 0
              && strcmp(g_ptr_array_index(r->queries, 1), "usd try") == 0,
          "Google's searches, each once");
    check(r->sources->len == 2 && strcmp(source(r, 0)->title, "bloomberght.com") == 0
              && g_str_has_prefix(source(r, 0)->url, "https://vertexaisearch") && strcmp(source(r, 1)->title, "Line one and more") == 0,
          "sources once each, web addresses only, on one line");
    check(!r->stopped && !r->pages_read && !r->pages_failed, "a search reads no page");
    web_result_free(r);

    // A page read, one not
    r = web_result_parse("{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Plasma 6.8\"}]},\"finishReason\":\"STOP\","
                         "\"urlContextMetadata\":{\"urlMetadata\":[{\"retrievedUrl\":\"https://kde.org/announcements/\","
                         "\"urlRetrievalStatus\":\"URL_RETRIEVAL_STATUS_SUCCESS\"},{\"retrievedUrl\":\"https://x.org/\","
                         "\"urlRetrievalStatus\":\"URL_RETRIEVAL_STATUS_ERROR\"}]}}]}",
                         -1);
    check(r->pages_read == 1 && r->pages_failed == 1, "pages read and not");
    check(r->sources->len == 1 && strcmp(source(r, 0)->title, "kde.org") == 0, "a page read is a source, named by its site");
    web_result_free(r);

    // Many: ten sources and five searches at most; long titles shortened
    GString *many = g_string_new("{\"candidates\":[{\"groundingMetadata\":{\"webSearchQueries\":[");
    for (int i = 0; i < 9; ++i)
        g_string_append_printf(many, "%s\"q%d\"", i ? "," : "", i);
    g_string_append(many, "],\"groundingChunks\":[");
    for (int i = 0; i < 14; ++i)
        g_string_append_printf(many, "%s{\"web\":{\"uri\":\"https://s%d.example.org/\",\"title\":\"%s%d\"}}", i ? "," : "", i,
                               i == 0 ? "A very long title that goes on and on, well past what a line of sources has room for, and then some more words to be sure it is cut" : "t",
                               i);
    g_string_append(many, "]}}]}");
    r = web_result_parse(many->str, (gssize)many->len);
    check(r->sources->len == 10 && r->queries->len == 5, "ten sources and five searches at most");
    check(g_utf8_strlen(source(r, 0)->title, -1) <= 120 && g_str_has_suffix(source(r, 0)->title, "…"), "a long title is shortened");
    check(!r->text, "no text, no answer");
    web_result_free(r);
    g_string_free(many, TRUE);

    // Stopped early, blocked, broken
    r = web_result_parse("{\"promptFeedback\":{\"blockReason\":\"SAFETY\"}}", -1);
    check(!r->text && r->stopped && strcmp(r->stopped, "SAFETY") == 0, "a blocked question says why");
    web_result_free(r);
    r = web_result_parse("{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"cut\"}]},\"finishReason\":\"MAX_TOKENS\"}]}", -1);
    check(r->text && !r->stopped, "an answer cut at its length is still an answer");
    web_result_free(r);
    r = web_result_parse("{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"x\"}]},\"finishReason\":\"RECITATION\"}]}", -1);
    check(r->stopped && strcmp(r->stopped, "RECITATION") == 0, "another finish is told");
    web_result_free(r);
    const char *const broken[] = { "", "{", "[]", "null", "{\"candidates\":5}", "{\"candidates\":[{\"content\":{\"parts\":[7,{\"text\":[]}]}}]}",
                                   "{\"candidates\":[{\"groundingMetadata\":{\"groundingChunks\":[{\"web\":{\"uri\":5}}],\"webSearchQueries\":{}}}]}" };
    for (size_t i = 0; i < G_N_ELEMENTS(broken); ++i)
    {
        r = web_result_parse(broken[i], -1);
        g_autofree char *what = g_strdup_printf("a broken reply gives nothing: %s", broken[i]);
        check(!r->text && !r->sources->len && !r->queries->len, what);
        web_result_free(r);
    }
    web_result_free(web_result_parse(NULL, 0));

    printf("%d of %d passed\n", total - failed, total);
    return failed ? 1 : 0;
}
