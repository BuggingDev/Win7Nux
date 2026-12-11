// SPDX-License-Identifier: MIT

#include "browser-share.h"
#include "run7.h"
#include "json.h"

#include <curl/curl.h>
#include <glib/gstdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MAX_MESSAGE (256 * 1024)
#define MAX_PAGE_BYTES 64000
#define TAB_LIMIT 96
#define SHARE_SECONDS (30 * 60)
#define RESPONSE_LIMIT (512 * 1024)

static JsonObject *error_result(const char *message)
{
    JsonObject *result = json_object_new();
    json_object_set_string_member(result, "error", message);
    return result;
}

static bool web_url(const char *text)
{
    if (!text || strlen(text) > 3072)
        return false;
    g_autoptr(GUri) uri = g_uri_parse(text, G_URI_FLAGS_NONE, NULL);
    return uri && !g_uri_get_userinfo(uri) && g_uri_get_host(uri) &&
        (g_strcmp0(g_uri_get_scheme(uri), "https") == 0 || g_strcmp0(g_uri_get_scheme(uri), "http") == 0);
}

static char *limited(const char *text, gsize bytes)
{
    const char *end = NULL;
    if (strlen(text) <= bytes)
        return g_strdup(text);
    g_utf8_validate(text, (gssize)bytes, &end);
    return g_strndup(text, end - text);
}

static char *share_path(const char *kind)
{
    g_autofree char *dir = g_build_filename(g_get_user_runtime_dir(), "run7-browser", NULL);
    if (g_mkdir_with_parents(dir, 0700) != 0)
        return NULL;
    struct stat st;
    if (g_lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077))
        return NULL;
    return g_build_filename(dir, kind, NULL);
}

static JsonObject *sanitize_tab(JsonObject *item)
{
    const char *url = string_member(item, "url", NULL);
    if (!web_url(url))
        return NULL;
    JsonObject *tab = json_object_new();
    g_autofree char *title = limited(string_member(item, "title", url), 480);
    json_object_set_string_member(tab, "title", title);
    json_object_set_string_member(tab, "url", url);
    return tab;
}

static bool save_share(JsonObject *message, const char *channel, GHashTable *allowed)
{
    const char *kind = string_member(message, "kind", "");
    g_autoptr(JsonObject) shared = json_object_new();
    if (g_str_equal(kind, "page"))
    {
        JsonObject *page = sanitize_tab(message);
        const char *text = string_member(message, "text", "");
        if (!page || !*text)
        {
            if (page)
                json_object_unref(page);
            return false;
        }
        g_autofree char *content = limited(text, MAX_PAGE_BYTES);
        json_object_set_string_member(page, "text", content);
        json_object_set_object_member(shared, "page", page);
    }
    else if (g_str_equal(kind, "tabs"))
    {
        JsonArray *submitted = array_member(message, "tabs");
        if (!submitted)
            return false;
        JsonArray *tabs = json_array_new();
        for (guint i = 0; i < MIN(json_array_get_length(submitted), TAB_LIMIT); ++i)
        {
            JsonObject *source = object_at(submitted, i);
            JsonObject *tab = sanitize_tab(source);
            if (tab)
            {
                gint64 id = int_member(source, "id", -1);
                if (channel && id > 0 && id <= G_MAXINT32)
                {
                    json_object_set_int_member(tab, "id", id);
                    g_hash_table_add(allowed, GINT_TO_POINTER((gint)id));
                }
                json_array_add_object_element(tabs, tab);
            }
        }
        json_object_set_array_member(shared, "tabs", tabs);
        if (channel)
            json_object_set_string_member(shared, "channel", channel);
    }
    else
        return false;
    json_object_set_int_member(shared, "shared_at", g_get_real_time() / G_USEC_PER_SEC);
    g_autofree char *path = share_path(kind);
    g_autoptr(JsonNode) node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, shared);
    g_autofree char *body = json_to_string(node, FALSE);
    return path && g_file_set_contents_full(path, body, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
}

static bool native_reply(const char *body)
{
    uint32_t length = (uint32_t)strlen(body);
    return fwrite(&length, sizeof(length), 1, stdout) == 1 &&
        fwrite(body, 1, length, stdout) == length && fflush(stdout) == 0;
}

static char *channel_path(const char *channel)
{
    if (!channel || !g_uuid_string_is_valid(channel))
        return NULL;
    g_autofree char *name = g_strconcat(channel, ".sock", NULL);
    return share_path(name);
}

static void relay_activations(GSocket *socket, GHashTable *allowed)
{
    GPollFD fds[] = {{STDIN_FILENO, G_IO_IN, 0}, {g_socket_get_fd(socket), G_IO_IN, 0}};
    gint64 deadline = now_ms() + SHARE_SECONDS * 1000;
    while (now_ms() < deadline)
    {
        if (g_poll(fds, G_N_ELEMENTS(fds), MAX(0, deadline - now_ms())) <= 0 || fds[0].revents)
            break;
        if (!(fds[1].revents & G_IO_IN))
            break;
        gint32 id = 0;
        if (g_socket_receive(socket, (char *)&id, sizeof(id), NULL, NULL) == sizeof(id) &&
            g_hash_table_contains(allowed, GINT_TO_POINTER(id)))
        {
            g_autofree char *body = g_strdup_printf("{\"kind\":\"activate\",\"id\":%d}", id);
            if (!native_reply(body))
                break;
        }
    }
}

int browser_host_main(void)
{
    // The WebExtensions native messaging protocol uses native byte order.
    const char *failure = "{\"ok\":false,\"error\":\"Run7 could not save this share.\"}";
    uint32_t length = 0;
    if (fread(&length, sizeof(length), 1, stdin) != 1 || !length || length > MAX_MESSAGE)
        return native_reply(failure) ? 0 : 1;
    g_autofree char *buffer = g_malloc(length);
    if (fread(buffer, 1, length, stdin) != length || !g_utf8_validate(buffer, length, NULL))
        return native_reply(failure) ? 0 : 1;
    g_autoptr(JsonParser) parser = json_parser_new();
    JsonObject *message = parse_object(parser, buffer, length);
    if (!message)
        return native_reply(failure) ? 0 : 1;
    if (!bool_member(message, "live", false) || !g_str_equal(string_member(message, "kind", ""), "tabs"))
        return native_reply(save_share(message, NULL, NULL) ? "{\"ok\":true}" : failure) ? 0 : 1;

    g_autofree char *channel = g_uuid_string_random();
    g_autofree char *path = channel_path(channel);
    g_autoptr(GSocket) socket = path ? g_socket_new(G_SOCKET_FAMILY_UNIX, G_SOCKET_TYPE_DATAGRAM,
        G_SOCKET_PROTOCOL_DEFAULT, NULL) : NULL;
    g_autoptr(GSocketAddress) address = path ? g_unix_socket_address_new(path) : NULL;
    if (!socket || !g_socket_bind(socket, address, FALSE, NULL))
        return native_reply(failure) ? 0 : 1;
    g_autoptr(GHashTable) allowed = g_hash_table_new(g_direct_hash, g_direct_equal);
    bool stored = save_share(message, channel, allowed);
    bool replied = native_reply(stored ? "{\"ok\":true}" : failure);
    if (stored && replied)
        relay_activations(socket, allowed);
    g_unlink(path);
    if (!replied)
        return 1;
    return 0;
}

int browser_register(const char *manifest)
{
    const struct { const char *binary, *profile; } browsers[] = {
        {"firefox", ".mozilla"}, {"waterfox", ".waterfox"},
    };
    g_autofree char *body = NULL;
    if (!g_file_get_contents(manifest, &body, NULL, NULL))
        return 1;
    for (guint i = 0; i < G_N_ELEMENTS(browsers); ++i)
    {
        g_autofree char *binary = g_find_program_in_path(browsers[i].binary);
        if (!binary)
            continue;
        g_autofree char *dir = g_build_filename(g_get_home_dir(), browsers[i].profile, "native-messaging-hosts", NULL);
        g_autofree char *path = g_build_filename(dir, "io.github.buggingdev.run7.json", NULL);
        if (g_mkdir_with_parents(dir, 0700) != 0 ||
            !g_file_set_contents_full(path, body, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0644, NULL))
            return 1;
    }
    return 0;
}

static JsonObject *read_share(const char *kind)
{
    g_autofree char *path = share_path(kind);
    struct stat st;
    if (!path || g_lstat(path, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != getuid() ||
        (st.st_mode & 077) || st.st_size <= 0 || st.st_size > MAX_MESSAGE)
        return NULL;
    g_autoptr(JsonParser) parser = json_parser_new();
    g_autofree char *body = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &body, &length, NULL) || length > MAX_MESSAGE)
        return NULL;
    JsonObject *message = parse_object(parser, body, length);
    JsonNode *saved = message ? json_object_get_member(message, "shared_at") : NULL;
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    if (!saved || !JSON_NODE_HOLDS_VALUE(saved) || json_node_get_value_type(saved) != G_TYPE_INT64 ||
        json_node_get_int(saved) > now || now - json_node_get_int(saved) > SHARE_SECONDS)
        return NULL;
    return json_object_ref(message);
}

JsonObject *browser_shared_page(void)
{
    JsonObject *page = read_share("page");
    return page ? page : error_result("Share the active page with the Run7 browser extension first.");
}

JsonObject *browser_tab_snapshot(void)
{
    return read_share("tabs");
}

char *browser_tab_target(JsonObject *snapshot, JsonObject *tab)
{
    const char *channel = string_member(snapshot, "channel", NULL);
    gint64 id = int_member(tab, "id", -1);
    return channel && g_uuid_string_is_valid(channel) && id > 0 && id <= G_MAXINT32 ?
        g_strdup_printf("%s:%" G_GINT64_FORMAT, channel, id) : NULL;
}

bool browser_activate_tab(const char *target)
{
    g_auto(GStrv) parts = g_strsplit(target, ":", 2);
    g_autofree char *path = channel_path(parts[0]);
    gint64 number;
    if (!path || !parts[1] || !g_ascii_string_to_signed(parts[1], 10, 1, G_MAXINT32, &number, NULL))
        return false;
    gint32 id = (gint32)number;
    g_autoptr(GSocket) socket = g_socket_new(G_SOCKET_FAMILY_UNIX, G_SOCKET_TYPE_DATAGRAM, G_SOCKET_PROTOCOL_DEFAULT, NULL);
    if (!socket)
        return false;
    g_socket_set_blocking(socket, FALSE);
    g_autoptr(GSocketAddress) address = g_unix_socket_address_new(path);
    return g_socket_send_to(socket, address, (const char *)&id, sizeof(id), NULL, NULL) == sizeof(id);
}

JsonObject *browser_page_summary(void)
{
    g_autoptr(JsonObject) shared = browser_shared_page();
    JsonObject *page = object_member(shared, "page");
    if (!page)
        return json_object_ref(shared);
    const char *text = string_member(page, "text", "");
    g_autoptr(GRegex) sentence = g_regex_new("(?<=[.!?])\\s+|\\r?\\n+", 0, 0, NULL);
    g_auto(GStrv) parts = g_regex_split_full(sentence, text, -1, 0, 0, 150, NULL);
    g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);
    g_autoptr(GString) outline = g_string_new(NULL);
    guint hits = 0;
    for (guint i = 0; parts && parts[i] && hits < 5; ++i)
    {
        const char *part = g_strstrip(parts[i]);
        if (g_utf8_strlen(part, -1) < 32 || g_hash_table_contains(seen, part))
            continue;
        g_hash_table_add(seen, (gpointer)part);
        g_autofree char *sentence_text = limited(part, 360);
        g_string_append_printf(outline, "%s%s\n", sentence_text, strlen(part) > strlen(sentence_text) ? "…" : "");
        ++hits;
    }
    if (!hits)
    {
        g_autofree char *short_text = limited(text, 600);
        g_string_append(outline, short_text);
    }
    JsonObject *result = json_object_new();
    json_object_set_string_member(result, "title", string_member(page, "title", ""));
    json_object_set_string_member(result, "url", string_member(page, "url", ""));
    json_object_set_string_member(result, "summary", outline->str);
    return result;
}

JsonObject *browser_shared_tabs(const char *query)
{
    g_autoptr(JsonObject) shared = read_share("tabs");
    JsonArray *tabs = array_member(shared, "tabs");
    if (!tabs)
        return error_result("Share the tab list with the Run7 browser extension first.");
    g_autofree char *needle = g_utf8_casefold(query, -1);
    JsonArray *matches = json_array_new();
    guint count = 0;
    for (guint i = 0; i < json_array_get_length(tabs); ++i)
    {
        JsonObject *tab = object_at(tabs, i);
        g_autofree char *title = g_utf8_casefold(string_member(tab, "title", ""), -1);
        g_autofree char *url = g_utf8_casefold(string_member(tab, "url", ""), -1);
        if (tab && (strstr(title, needle) || strstr(url, needle)) && ++count <= 20)
            json_array_add_object_element(matches, json_object_ref(tab));
    }
    JsonObject *result = json_object_new();
    json_object_set_int_member(result, "matches", count);
    json_object_set_array_member(result, "tabs", matches);
    return result;
}

static size_t amo_write(void *bytes, size_t size, size_t count, void *data)
{
    GString *body = data;
    gsize length = size * count;
    if (length > RESPONSE_LIMIT - body->len)
        return 0;
    g_string_append_len(body, bytes, length);
    return length;
}

static int amo_progress(void *data, curl_off_t total, curl_off_t now, curl_off_t send_total, curl_off_t sent)
{
    return g_cancellable_is_cancelled(data);
}

static void addon_permissions(JsonObject *item, JsonObject *file, const char *api_key, const char *host_key)
{
    JsonArray *apis = json_array_new();
    JsonArray *hosts = json_array_new();
    g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);
    JsonArray *listed[] = {array_member(file, api_key), array_member(file, host_key)};
    for (guint group = 0; group < G_N_ELEMENTS(listed); ++group)
    {
        JsonArray *values = listed[group];
        for (guint i = 0; values && i < json_array_get_length(values); ++i)
        {
            const char *value = string_at(values, i, "");
            if (!*value || !g_hash_table_add(seen, (gpointer)value))
                continue;
            // Manifest V2 lists site patterns alongside API permissions.
            if (group == 1 || g_str_equal(value, "<all_urls>") || strstr(value, "://"))
                json_array_add_string_element(hosts, value);
            else
                json_array_add_string_element(apis, value);
        }
    }
    json_object_set_array_member(item, api_key, apis);
    json_object_set_array_member(item, host_key, hosts);
}

static void append_addon(JsonArray *result, JsonObject *addon)
{
    const char *url = string_member(addon, "url", "");
    if (!g_str_has_prefix(url, "https://addons.mozilla.org/") || !web_url(url))
        return;
    const char *slug = string_member(addon, "slug", "");
    if (!*slug)
        return;
    for (guint i = 0; i < json_array_get_length(result); ++i)
        if (g_str_equal(slug, string_member(object_at(result, i), "slug", "")))
            return;
    JsonObject *item = json_object_new();
    JsonObject *name = object_member(addon, "name");
    JsonObject *version = object_member(addon, "current_version");
    JsonObject *file = object_member(version, "file");
    json_object_set_string_member(item, "title", string_member(name, "tr", string_member(name, "en-US", slug)));
    json_object_set_string_member(item, "url", url);
    json_object_set_string_member(item, "slug", slug);
    json_object_set_string_member(item, "version", string_member(version, "version", ""));
    addon_permissions(item, file, "permissions", "host_permissions");
    addon_permissions(item, file, "optional_permissions", "optional_host_permissions");
    const char *fields[] = {"data_collection_permissions", "optional_data_collection_permissions"};
    for (guint i = 0; i < G_N_ELEMENTS(fields); ++i)
    {
        JsonArray *values = array_member(file, fields[i]);
        if (values)
            json_object_set_array_member(item, fields[i], json_array_ref(values));
    }
    json_array_add_object_element(result, item);
}

JsonObject *browser_compare_extensions(const char *query, GCancellable *cancel)
{
    if (!*query || strlen(query) > 500)
        return error_result("Give one or more extension names separated by commas.");
    CURL *curl = curl_easy_init();
    if (!curl)
        return error_result("The extension store connection could not be initialized.");
    g_auto(GStrv) names = g_strsplit(query, ",", 5);
    JsonArray *addons = json_array_new(), *missed = json_array_new();
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Run7 Mozilla Add-ons comparison");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, amo_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancel);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, amo_write);
    guint wanted = g_strv_length(names);
    for (guint i = 0; names[i] && !g_cancellable_is_cancelled(cancel); ++i)
    {
        char *name = g_strstrip(names[i]);
        if (!*name)
            continue;
        g_autofree char *escaped = g_uri_escape_string(name, NULL, FALSE);
        g_autofree char *url = g_strdup_printf("https://addons.mozilla.org/api/v5/addons/search/?app=firefox&page_size=%u&q=%s",
            wanted > 1 ? 1 : 4, escaped);
        g_autoptr(GString) body = g_string_new(NULL);
        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, body);
        CURLcode code = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        g_autoptr(JsonParser) parser = json_parser_new();
        JsonArray *hits = code == CURLE_OK && status == 200 ?
            array_member(parse_object(parser, body->str, body->len), "results") : NULL;
        if (!hits || !json_array_get_length(hits))
            json_array_add_string_element(missed, name);
        else
            for (guint j = 0; j < MIN(json_array_get_length(hits), 4); ++j)
                append_addon(addons, object_at(hits, j));
    }
    curl_easy_cleanup(curl);
    JsonObject *result = json_object_new();
    json_object_set_array_member(result, "addons", addons);
    json_object_set_array_member(result, "missing", missed);
    if (!json_array_get_length(addons))
        json_object_set_string_member(result, "error", g_cancellable_is_cancelled(cancel) ?
            "Cancelled" : "Mozilla Add-ons returned no matching extensions.");
    return result;
}
