// SPDX-License-Identifier: MIT

#include "clipboard.h"

#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdbool.h>
#include <string.h>

static char *clean_link(const char *text)
{
    g_autofree char *url = g_strstrip(g_strdup(text));
    g_autoptr(GUri) parsed = g_uri_parse(url, G_URI_FLAGS_ENCODED, NULL);
    if (!parsed || !g_uri_get_host(parsed) || g_uri_get_userinfo(parsed) ||
        !(g_str_equal(g_uri_get_scheme(parsed), "https") || g_str_equal(g_uri_get_scheme(parsed), "http")))
        return NULL;
    const char *fragment = strchr(url, '#');
    const char *query = strchr(url, '?');
    if (!query || (fragment && fragment < query))
        return g_steal_pointer(&url);
    static const char *const tracker[] = {"fbclid", "gclid", "dclid", "msclkid", "igshid", "mc_cid", "mc_eid", "ttclid", "yclid"};
    g_autofree char *search = fragment ? g_strndup(query + 1, fragment - query - 1) : g_strdup(query + 1);
    g_auto(GStrv) pairs = g_strsplit(search, "&", -1);
    g_autoptr(GString) out = g_string_new_len(url, query - url);
    bool began = false;
    for (guint i = 0; pairs[i]; ++i)
    {
        const char *end = strchr(pairs[i], '=');
        g_autofree char *name = g_uri_unescape_segment(pairs[i], end, NULL);
        g_autofree char *lower = name ? g_ascii_strdown(name, -1) : NULL;
        bool tracking = lower && g_str_has_prefix(lower, "utm_");
        for (guint j = 0; lower && j < G_N_ELEMENTS(tracker); ++j)
            tracking |= g_str_equal(lower, tracker[j]);
        if (tracking)
            continue;
        g_string_append_c(out, began ? '&' : '?');
        g_string_append(out, pairs[i]);
        began = true;
    }
    if (fragment)
        g_string_append(out, fragment);
    return g_string_free(g_steal_pointer(&out), FALSE);
}

static char *table_csv(const char *text)
{
    g_autoptr(GString) out = g_string_new(NULL);
    bool tabular = false;
    for (const char *p = text; *p;)
    {
        bool quoted = *p == '"';
        g_string_append_c(out, '"');
        if (quoted)
        {
            for (++p; *p; ++p)
            {
                if (*p == '"' && p[1] != '"')
                    break;
                if (*p == '"')
                    ++p;
                if (*p == '"')
                    g_string_append_c(out, '"');
                g_string_append_c(out, *p);
            }
            if (*p != '"')
                return NULL;
            ++p;
            if (*p && *p != '\t' && *p != '\r' && *p != '\n')
                return NULL;
        }
        else
        {
            while (*p && *p != '\t' && *p != '\r' && *p != '\n')
            {
                if (*p == '"')
                    g_string_append_c(out, '"');
                g_string_append_c(out, *p++);
            }
        }
        g_string_append_c(out, '"');
        if (*p == '\t')
        {
            tabular = true;
            g_string_append_c(out, ',');
            if (!*++p)
                g_string_append(out, "\"\"");
        }
        else if (*p == '\r' || *p == '\n')
        {
            if (*p == '\r' && p[1] == '\n')
                ++p;
            ++p;
            g_string_append_c(out, '\n');
        }
    }
    return tabular ? g_string_free(g_steal_pointer(&out), FALSE) : NULL;
}

char *clipboard_transform(const char *kind, const char *text, GError **error)
{
    if (!text || !*text || strlen(text) > (1 << 20))
    {
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Copy text up to 1 MiB first.");
        return NULL;
    }
    if (g_str_equal(kind, "json"))
    {
        g_autoptr(JsonParser) parser = json_parser_new();
        if (json_parser_load_from_data(parser, text, -1, NULL) && json_parser_get_root(parser))
            return json_to_string(json_parser_get_root(parser), TRUE);
    }
    else if (g_str_equal(kind, "link"))
    {
        char *link = clean_link(text);
        if (link)
            return link;
    }
    else if (g_str_equal(kind, "csv"))
    {
        char *csv = table_csv(text);
        if (csv)
            return csv;
    }
    const char *message = g_str_equal(kind, "json") ? "The clipboard does not contain valid JSON." :
        g_str_equal(kind, "link") ? "Copy one HTTP or HTTPS link first." : "Copy cells from a table with tab-separated columns.";
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, message);
    return NULL;
}
