// SPDX-License-Identifier: MIT

#include "web.h"

#include "json.h"

#include <arpa/inet.h>
#include <string.h>

#define MAX_URL 2048
#define MAX_HOST 253
#define MAX_SOURCES 10
#define MAX_QUERIES 5    // Google's search suggestions shown with an answer
#define MAX_TITLE 120    // characters of a source's title kept
#define MAX_QUERY 200    // characters of a search kept

// --- Addresses

// In host byte order: what no public server has
static bool private_v4(uint32_t a)
{
    static const struct
    {
        uint32_t net, mask;
    } Ranges[] = {
        { 0x00000000, 0xff000000 },  // 0/8: this network
        { 0x0a000000, 0xff000000 },  // 10/8
        { 0x64400000, 0xffc00000 },  // 100.64/10: the provider's network
        { 0x7f000000, 0xff000000 },  // 127/8: this computer
        { 0xa9fe0000, 0xffff0000 },  // 169.254/16: link-local
        { 0xac100000, 0xfff00000 },  // 172.16/12
        { 0xc0000000, 0xffffff00 },  // 192.0.0/24
        { 0xc0000200, 0xffffff00 },  // 192.0.2/24: documentation
        { 0xc0a80000, 0xffff0000 },  // 192.168/16
        { 0xc6120000, 0xfffe0000 },  // 198.18/15: benchmarks
        { 0xc6336400, 0xffffff00 },  // 198.51.100/24: documentation
        { 0xcb007100, 0xffffff00 },  // 203.0.113/24: documentation
        { 0xe0000000, 0xe0000000 },  // 224/3: multicast, reserved, broadcast
    };
    for (size_t i = 0; i < G_N_ELEMENTS(Ranges); ++i)
    {
        if ((a & Ranges[i].mask) == Ranges[i].net)
            return true;
    }
    return false;
}

static bool private_v6(const unsigned char *b)
{
    static const unsigned char zero[16];
    if (b[0] == 0xff)
        return true;  // multicast
    if (b[0] == 0xfe && (b[1] & 0x80))
        return true;  // fe80::/10 link-local, fec0::/10 site-local
    if ((b[0] & 0xfe) == 0xfc)
        return true;  // fc00::/7 unique local
    if (b[0] == 0x20 && b[1] == 0x01 && b[2] == 0x0d && b[3] == 0xb8)
        return true;  // 2001:db8::/32 documentation
    uint32_t v4;
    // ::, ::1, and IPv4 inside: ::a.b.c.d, ::ffff:a.b.c.d, 64:ff9b::a.b.c.d
    if (memcmp(b, zero, 12) == 0 || (memcmp(b, zero, 10) == 0 && b[10] == 0xff && b[11] == 0xff)
        || (b[0] == 0 && b[1] == 0x64 && b[2] == 0xff && b[3] == 0x9b && memcmp(b + 4, zero, 8) == 0))
    {
        memcpy(&v4, b + 12, 4);
        return private_v4(ntohl(v4));
    }
    if (b[0] == 0x20 && b[1] == 0x02)
    {
        memcpy(&v4, b + 2, 4);  // 6to4: 2002:a.b.c.d::/48
        return private_v4(ntohl(v4));
    }
    return false;
}

// Names only a computer or its local network knows, and the reserved ones
static const char *const LocalNames[] = { "localhost", "localdomain", "local", "lan", "home", "internal", "intranet", "corp",
                                          "home.arpa", "test", "invalid", "example" };

static bool local_name(const char *host)
{
    if (!strchr(host, '.'))
        return true;  // one word: a computer of the local network
    size_t h = strlen(host);
    for (size_t i = 0; i < G_N_ELEMENTS(LocalNames); ++i)
    {
        size_t n = strlen(LocalNames[i]);
        if (strcmp(host, LocalNames[i]) == 0 || (h > n && host[h - n - 1] == '.' && strcmp(host + h - n, LocalNames[i]) == 0))
            return true;
    }
    return false;
}

// Why the host is refused, or NULL. It is lower case, without a final dot
static const char *host_refused(char *host)
{
    if (!*host || strlen(host) > MAX_HOST)
        return "The address has no host.";
    if (strchr(host, ':'))
    {
        // An IPv6 address, perhaps with a zone: fe80::1%eth0
        char *zone = strchr(host, '%');
        if (zone)
            *zone = '\0';
        unsigned char b[16];
        if (inet_pton(AF_INET6, host, b) != 1)
            return "The address's host is not valid.";
        return private_v6(b) ? "Run7 reads only public web pages, not addresses of this computer or its local network." : NULL;
    }
    // IPv4 in any form inet_aton takes: 127.1, 0x7f000001, 2130706433, 0177.0.0.1
    struct in_addr a;
    if (strspn(host, "0123456789abcdefx.") == strlen(host) && inet_aton(host, &a))
        return private_v4(ntohl(a.s_addr)) ? "Run7 reads only public web pages, not addresses of this computer or its local network."
                                           : NULL;
    size_t n = strlen(host);
    if (strspn(host, "abcdefghijklmnopqrstuvwxyz0123456789.-_") != n || strstr(host, "..") || host[0] == '.' || host[n - 1] == '.')
        return "The address's host is not valid.";
    if (local_name(host))
        return "Run7 reads only public web pages, not addresses of this computer or its local network.";
    return NULL;
}

// The address as it is read into *result, or why it is refused
static const char *check_uri(GUri *uri, char **result)
{
    const char *scheme = uri ? g_uri_get_scheme(uri) : NULL;
    if (!scheme || (g_ascii_strcasecmp(scheme, "http") != 0 && g_ascii_strcasecmp(scheme, "https") != 0))
        return "Only http and https web addresses can be read.";
    if (g_uri_get_userinfo(uri))
        return "Run7 does not read addresses with a user name or password in them.";
    const char *given = g_uri_get_host(uri);
    if (!given)
        return "The address has no host.";
    // türkiye.gov.tr as the DNS knows it: xn--trkiye-3ya.gov.tr
    g_autofree char *ascii = g_str_is_ascii(given) ? g_strdup(given) : g_hostname_to_ascii(given);
    if (!ascii)
        return "The address's host is not valid.";
    g_autofree char *host = g_ascii_strdown(ascii, -1);
    size_t n = strlen(host);
    if (n && host[n - 1] == '.')
        host[n - 1] = '\0';
    g_autofree char *checked = g_strdup(host);  // host_refused cuts a zone off
    const char *reason = host_refused(checked);
    if (reason)
        return reason;
    g_autofree char *lower = g_ascii_strdown(scheme, -1);
    GUri *clean = g_uri_build(G_URI_FLAGS_ENCODED, lower, NULL, host, g_uri_get_port(uri), g_uri_get_path(uri), g_uri_get_query(uri),
                              g_uri_get_fragment(uri));
    *result = g_uri_to_string(clean);
    g_uri_unref(clean);
    if (!*result || strlen(*result) > MAX_URL)
    {
        g_clear_pointer(result, g_free);
        return "The address is empty or too long.";
    }
    return NULL;
}

char *web_url_check(const char *url, const char **why)
{
    const char *reason = NULL;
    char *result = NULL;
    if (!url || !*url || strlen(url) > MAX_URL)
        reason = "The address is empty or too long.";
    for (const char *p = url; !reason && *p; ++p)
    {
        if ((unsigned char)*p <= ' ' || *p == 0x7f)
            reason = "A web address has no spaces or control characters.";
    }
    if (!reason)
    {
        GUri *uri = g_uri_parse(url, G_URI_FLAGS_ENCODED, NULL);
        reason = check_uri(uri, &result);
        if (uri)
            g_uri_unref(uri);
    }
    if (why)
        *why = result ? NULL : (reason ? reason : "This is not a web address.");
    return result;
}

char *web_site(const char *url)
{
    GUri *uri = url ? g_uri_parse(url, G_URI_FLAGS_ENCODED, NULL) : NULL;
    const char *host = uri ? g_uri_get_host(uri) : NULL;
    char *site = NULL;
    if (host && *host)
    {
        char *lower = g_ascii_strdown(host, -1);
        size_t n = strlen(lower);
        if (n && lower[n - 1] == '.')
            lower[n - 1] = '\0';
        site = g_str_has_prefix(lower, "www.") && strchr(lower + 4, '.') ? g_strdup(lower + 4) : g_strdup(lower);
        g_free(lower);
    }
    if (uri)
        g_uri_unref(uri);
    if (site && !*site)
        g_clear_pointer(&site, g_free);
    return site;
}

// The address without its scheme, www. and a last slash, in lower case:
// kde.org/announcements for https://www.kde.org/announcements/
static char *bare_address(const char *url)
{
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    if (g_ascii_strncasecmp(p, "www.", 4) == 0)
        p += 4;
    char *bare = g_ascii_strdown(p, -1);
    size_t n = strlen(bare);
    if (n && bare[n - 1] == '/')
        bare[n - 1] = '\0';
    return bare;
}

static bool space_or_end(char c)
{
    return !c || g_ascii_isspace(c);
}

// Found where the user typed the address itself, not part of a longer one
static bool typed_here(const char *text, const char *found, size_t n)
{
    const char *q = found + n;
    if (*q == '/')
        ++q;  // the last slash, left off
    // What ends a sentence is not the address's: "read kde.org.", and
    // Turkish puts a suffix after an apostrophe: kde.org'daki
    while (*q && strchr(".,;:!?)]}>\"'", *q) && (space_or_end(q[1]) || strchr(".,;:!?)]}>\"'", q[1])))
        ++q;
    if (!space_or_end(*q) && *q != '\'' && !g_str_has_prefix(q, "’"))
        return false;
    const char *s = found;
    if (s - text >= 4 && g_ascii_strncasecmp(s - 4, "www.", 4) == 0)
        s -= 4;
    if (s - text >= 3 && strncmp(s - 3, "://", 3) == 0)
    {
        s -= 3;
        while (s > text && (g_ascii_isalnum(s[-1]) || strchr("+.-", s[-1])))
            --s;  // the scheme
    }
    return s == text || !(g_ascii_isalnum(s[-1]) || strchr("._-/@%:", s[-1]));
}

static bool text_has(const char *text, const char *bare)
{
    size_t n = strlen(bare);
    for (const char *found = n ? strstr(text, bare) : NULL; found; found = strstr(found + 1, bare))
    {
        if (typed_here(text, found, n))
            return true;
    }
    return false;
}

bool web_address_typed(const char *url, const char *const *texts, guint count)
{
    if (!url)
        return false;
    g_autofree char *bare = bare_address(url);
    // As typed, or with its %xx as the letters they stand for
    g_autofree char *unescaped = g_uri_unescape_string(bare, NULL);
    if (unescaped && (!g_utf8_validate(unescaped, -1, NULL) || strcmp(unescaped, bare) == 0))
        g_clear_pointer(&unescaped, g_free);
    for (guint i = 0; i < count; ++i)
    {
        if (!texts[i])
            continue;
        g_autofree char *lower = g_ascii_strdown(texts[i], -1);
        if (text_has(lower, bare) || (unescaped && text_has(lower, unescaped)))
            return true;
    }
    return false;
}

char *web_search_link(const char *query)
{
    g_autofree char *escaped = g_uri_escape_string(query ? query : "", NULL, FALSE);
    return g_strconcat("https://www.google.com/search?q=", escaped, NULL);
}

// --- Gemini's grounded replies

// One line of at most max characters, without control characters
static char *clean(const char *text, glong max)
{
    char *valid = g_utf8_make_valid(text ? text : "", -1);
    for (char *p = valid; *p; ++p)
    {
        if ((unsigned char)*p < ' ' || *p == 0x7f)
            *p = ' ';
    }
    g_strstrip(valid);
    if (g_utf8_strlen(valid, -1) > max)
    {
        char *end = g_utf8_offset_to_pointer(valid, max - 1);
        *end = '\0';
        char *cut = g_strconcat(g_strchomp(valid), "…", NULL);
        g_free(valid);
        return cut;
    }
    return valid;
}

static void source_free(gpointer data)
{
    WebSource *s = data;
    g_free(s->title);
    g_free(s->url);
    g_free(s);
}

static bool web_scheme(const char *url)
{
    return g_ascii_strncasecmp(url, "https://", 8) == 0 || g_ascii_strncasecmp(url, "http://", 7) == 0;
}

static void add_source(WebResult *r, const char *title, const char *url)
{
    if (!url || !web_scheme(url) || strlen(url) > MAX_URL || r->sources->len >= MAX_SOURCES)
        return;
    g_autofree char *site = web_site(url);
    g_autofree char *shown = clean(title && *title ? title : (site ? site : url), MAX_TITLE);
    for (guint i = 0; i < r->sources->len; ++i)
    {
        WebSource *s = g_ptr_array_index(r->sources, i);
        // A search's sources come as Google's own links: one per site is enough
        if (strcmp(s->url, url) == 0 || strcmp(s->title, shown) == 0)
            return;
    }
    WebSource *s = g_new0(WebSource, 1);
    s->title = g_steal_pointer(&shown);
    s->url = g_strdup(url);
    g_ptr_array_add(r->sources, s);
}

WebResult *web_result_parse(const char *body, gssize length)
{
    WebResult *r = g_new0(WebResult, 1);
    r->sources = g_ptr_array_new_with_free_func(source_free);
    r->queries = g_ptr_array_new_with_free_func(g_free);
    g_autoptr(JsonParser) parser = json_parser_new();
    JsonObject *root = body ? parse_object(parser, body, length) : NULL;
    JsonObject *candidate = object_at(array_member(root, "candidates"), 0);
    JsonArray *parts = array_member(object_member(candidate, "content"), "parts");
    GString *text = g_string_new(NULL);
    for (guint i = 0; parts && i < json_array_get_length(parts); ++i)
    {
        JsonObject *part = object_at(parts, i);
        if (part && !bool_member(part, "thought", false))
            g_string_append(text, string_member(part, "text", ""));
    }
    g_strstrip(text->str);
    g_string_set_size(text, strlen(text->str));
    r->text = g_string_free(text, text->len == 0);  // NULL when empty

    const char *finish = string_member(candidate, "finishReason", NULL);
    const char *blocked = string_member(object_member(root, "promptFeedback"), "blockReason", NULL);
    if (blocked || (finish && strcmp(finish, "STOP") != 0 && strcmp(finish, "MAX_TOKENS") != 0))
        r->stopped = clean(blocked ? blocked : finish, 60);

    JsonObject *grounding = object_member(candidate, "groundingMetadata");
    JsonArray *queries = array_member(grounding, "webSearchQueries");
    for (guint i = 0; queries && i < json_array_get_length(queries) && r->queries->len < MAX_QUERIES; ++i)
    {
        // Shown as Google gave them: one too long to show is left out, not cut
        const char *given = string_at(queries, i, "");
        if (g_utf8_strlen(given, -1) > MAX_QUERY)
            continue;
        g_autofree char *query = clean(given, MAX_QUERY);
        bool seen = !*query;
        for (guint j = 0; j < r->queries->len && !seen; ++j)
            seen = strcmp(g_ptr_array_index(r->queries, j), query) == 0;
        if (!seen)
            g_ptr_array_add(r->queries, g_steal_pointer(&query));
    }
    JsonArray *chunks = array_member(grounding, "groundingChunks");
    for (guint i = 0; chunks && i < json_array_get_length(chunks); ++i)
    {
        JsonObject *web = object_member(object_at(chunks, i), "web");
        const char *title = string_member(web, "title", NULL);
        add_source(r, title ? title : string_member(web, "domain", NULL), string_member(web, "uri", NULL));
    }
    JsonArray *urls = array_member(object_member(candidate, "urlContextMetadata"), "urlMetadata");
    for (guint i = 0; urls && i < json_array_get_length(urls); ++i)
    {
        JsonObject *u = object_at(urls, i);
        const char *status = string_member(u, "urlRetrievalStatus", "");
        if (strcmp(status, "URL_RETRIEVAL_STATUS_SUCCESS") == 0)
        {
            r->pages_read++;
            add_source(r, NULL, string_member(u, "retrievedUrl", NULL));
        }
        else
        {
            r->pages_failed++;
        }
    }
    return r;
}

void web_result_free(WebResult *r)
{
    if (!r)
        return;
    g_free(r->text);
    g_ptr_array_unref(r->sources);
    g_ptr_array_unref(r->queries);
    g_free(r->stopped);
    g_free(r);
}
