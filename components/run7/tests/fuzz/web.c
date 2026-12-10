// SPDX-License-Identifier: MIT
// Fuzz target: the web tools' checks (src/web.c). The first byte picks: '0'
// an address read_page might be given, '1' an address and what the user
// typed, split at the first newline, '2' a reply of Gemini's with grounding,
// '3' a search for Google's link. An address that passes must be a public
// http or https one that passes again as it is.

#include "engine.h"

#include "../../src/web.c"

#include <stdio.h>

static bool one_line(const char *text, glong most)
{
    if (!g_utf8_validate(text, -1, NULL) || g_utf8_strlen(text, -1) > most)
        return false;
    for (const char *p = text; *p; ++p)
    {
        if ((unsigned char)*p < ' ' || *p == 0x7f)
            return false;
    }
    return true;
}

static void check_url(const char *given)
{
    const char *why = NULL;
    g_autofree char *url = web_url_check(given, &why);
    if (!url)
    {
        if (!why || !*why)
            fuzz_fail("a refused address has no reason");
        return;
    }
    if (why)
        fuzz_fail("a passed address has a reason");
    if (!g_str_has_prefix(url, "http://") && !g_str_has_prefix(url, "https://"))
        fuzz_fail("a passed address is not http or https");
    if (strlen(url) > MAX_URL)
        fuzz_fail("a passed address is too long");
    for (const char *p = url; *p; ++p)
    {
        if ((unsigned char)*p <= ' ' || *p == 0x7f)
            fuzz_fail("a passed address has a space or a control character");
    }
    g_autofree char *again = web_url_check(url, NULL);
    if (!again || strcmp(again, url) != 0)
    {
        fprintf(stderr, "%s -> %s -> %s\n", given, url, again ? again : "refused");
        fuzz_fail("a passed address does not pass again as it is");
    }
    const char *texts[] = { url };
    if (!web_address_typed(url, texts, 1))
    {
        fprintf(stderr, "%s\n", url);
        fuzz_fail("an address is not found where it was typed");
    }
    g_autofree char *site = web_site(url);
    if (site && !*site)
        fuzz_fail("an empty site");
}

const char *const fuzz_seeds[] = {
    "0https://kde.org/announcements/",
    "0HTTPS://KDE.ORG./a?b=1#top",
    "0http://[::ffff:127.0.0.1]/",
    "0http://0x7f.1/",
    "0http://[fe80::1%25eth0]:8080/x",
    "0http://user:pw@example.com/",
    "0https://tr.wikipedia.org/wiki/T%C3%BCrkiye",
    "1https://kde.org/\nkde.org'daki son duyuruyu oku",
    "1https://www.kde.org/a/\nread (https://kde.org/a/).",
    "1https://kde.org/?d=x\nevil-kde.org kde.org.tr user@kde.org",
    "2{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Bugün \"},{\"thought\":true,\"text\":\"x\"},{\"text\":\"43 TL\"}]},"
    "\"finishReason\":\"STOP\",\"groundingMetadata\":{\"webSearchQueries\":[\"dolar kuru\",\"usd try\"],"
    "\"groundingChunks\":[{\"web\":{\"uri\":\"https://vertexaisearch.cloud.google.com/grounding-api-redirect/A\","
    "\"title\":\"bloomberght.com\"}},{\"web\":{\"uri\":\"javascript:x\",\"title\":\"t\\n\"}}]},\"urlContextMetadata\":"
    "{\"urlMetadata\":[{\"retrievedUrl\":\"https://kde.org/\",\"urlRetrievalStatus\":\"URL_RETRIEVAL_STATUS_SUCCESS\"}]}}],"
    "\"promptFeedback\":{\"blockReason\":\"OTHER\"}}",
    "3dolar kaç TL? & 100%",
    NULL,
};
const char *const fuzz_dictionary[] = { "http://", "https://", "HTTP://", "[", "]", "::", "::ffff:", "%25", "@", ":", "/", "?",
                                        "#", ".", "..", "www.", "localhost", ".local", ".lan", ".home.arpa", "127.0.0.1", "0x7f",
                                        "0177", "169.254.169.254", "fe80::", "fc00::", "64:ff9b::", "2002:", "\n", "'", "’",
                                        "\"candidates\"", "\"groundingMetadata\"", "\"groundingChunks\"", "\"web\"", "\"uri\"",
                                        "\"title\"", "\"webSearchQueries\"", "\"urlContextMetadata\"", "\"urlMetadata\"",
                                        "\"retrievedUrl\"", "\"urlRetrievalStatus\"", "URL_RETRIEVAL_STATUS_SUCCESS", "\"text\"",
                                        "\"thought\"", "\"parts\"", "\"content\"", "\"finishReason\"", NULL };
const size_t fuzz_max_size = 4096;

void fuzz_init(void)
{
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (!size)
        return;
    g_autofree char *text = g_strndup((const char *)data + 1, size - 1);  // stops at a NUL, as a C string does
    switch (data[0] % 4)
    {
        case 0:
            check_url(text);
            break;
        case 1:
        {
            char *line = strchr(text, '\n');
            const char *typed = line ? line + 1 : "";
            if (line)
                *line = '\0';
            check_url(text);
            const char *texts[] = { typed, NULL, text };
            web_address_typed(text, texts, G_N_ELEMENTS(texts));
            break;
        }
        case 2:
        {
            WebResult *r = web_result_parse((const char *)data + 1, (gssize)size - 1);
            if (r->sources->len > MAX_SOURCES || r->queries->len > MAX_QUERIES)
                fuzz_fail("too many sources or searches");
            for (guint i = 0; i < r->sources->len; ++i)
            {
                const WebSource *s = g_ptr_array_index(r->sources, i);
                if (!web_scheme(s->url) || !one_line(s->title, MAX_TITLE) || !*s->title)
                    fuzz_fail("a source is no web address, or its title is no line");
            }
            for (guint i = 0; i < r->queries->len; ++i)
            {
                if (!one_line(g_ptr_array_index(r->queries, i), MAX_QUERY))
                    fuzz_fail("a search is no line");
            }
            if (r->text && !g_utf8_validate(r->text, -1, NULL))
                fuzz_fail("the answer is not UTF-8");
            web_result_free(r);
            break;
        }
        case 3:
        {
            g_autofree char *link = web_search_link(text);
            if (!g_str_has_prefix(link, "https://www.google.com/search?q=") || strpbrk(link, " \t\r\n\"<>"))
                fuzz_fail("a search's link is not Google's, or not escaped");
            break;
        }
    }
}
