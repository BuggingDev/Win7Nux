// SPDX-License-Identifier: MIT

#include "search.h"

#include "apps.h"
#include "calc.h"
#include "launch.h"
#include "settings.h"

#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAX_RESULTS 60
#define RUNNER_TIMEOUT_MS 3000

struct Runner
{
    char *id, *name, *service, *path;
    bool wildcard;  // the service name ends with *: every service of that prefix
};

struct Query
{
    char *text, *folded;
    char **favorites;
    GPtrArray *results;
    bool needs_sort;
    GCancellable *cancellable;
    int pending;
    QueryChanged changed;
    void *data;
    guint notify;
};

typedef struct
{
    Query *query;
    GCancellable *cancellable;
    Runner *runner;
} RunnerCall;

typedef struct
{
    char *name, *query;
    char **keys;
} WebEngine;

static GPtrArray *runners;       // the enabled D-Bus runners
static GHashTable *used;         // service -> path of the runners asked since the launcher opened
static GPtrArray *engines;       // the web search providers
static char *default_engine;
static GHashTable *history;      // result id -> times run
static GDBusConnection *bus;

// --- Results

static Result *result_new(Kind kind, const char *id, const char *title, const char *subtitle, const char *icon,
                          const char *category, const char *target, int score)
{
    Result *r = g_new0(Result, 1);
    r->kind = kind;
    r->id = g_strdup(id);
    r->title = g_strdup(title);
    r->subtitle = g_strdup(subtitle);
    r->icon = g_strdup(icon);
    r->category = g_strdup(category);
    r->target = g_strdup(target);
    r->score = score;
    return r;
}

static void result_free(gpointer data)
{
    Result *r = data;
    g_free(r->id);
    g_free(r->title);
    g_free(r->subtitle);
    g_free(r->icon);
    g_free(r->category);
    g_free(r->target);
    g_free(r->argument);
    g_free(r);
}

// --- History: what was run, how often

static char *history_path(void)
{
    return g_build_filename(g_get_user_state_dir(), "run7", "history", NULL);
}

static void history_load(void)
{
    if (history)
        return;
    history = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_autofree char *path = history_path();
    g_autofree char *text = NULL;
    if (!g_file_get_contents(path, &text, NULL, NULL))
        return;
    g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
    for (char **line = lines; *line; ++line)
    {
        char *tab = strchr(*line, '\t');
        if (!tab)
            continue;
        *tab = '\0';
        g_hash_table_insert(history, g_strdup(tab + 1), GINT_TO_POINTER(atoi(*line)));
    }
}

static void history_bump(const char *id)
{
    history_load();
    int count = GPOINTER_TO_INT(g_hash_table_lookup(history, id));
    g_hash_table_insert(history, g_strdup(id), GINT_TO_POINTER(count + 1));
    GString *text = g_string_new(NULL);
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, history);
    int kept = 0;
    while (g_hash_table_iter_next(&iter, &key, &value) && kept++ < 500)
        g_string_append_printf(text, "%d\t%s\n", GPOINTER_TO_INT(value), (char *)key);
    g_autofree char *path = history_path();
    g_autofree char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    g_file_set_contents(path, text->str, text->len, NULL);
    g_string_free(text, TRUE);
}

static int history_boost(const char *id)
{
    int count = GPOINTER_TO_INT(g_hash_table_lookup(history, id));
    return count > 0 ? MIN(15, (int)(4 * log2(1 + count))) : 0;
}

// --- Local answers

static int keyword_score(const char *const *keywords, const char *query)
{
    if (!keywords)
        return 0;
    int best = 0;
    for (; *keywords && best < 100; ++keywords)
    {
        const int score = match_text(*keywords, query);
        best = MAX(best, score);
    }
    return best;
}

static int app_score(const App *a, const char *q)
{
    int s = match_text(a->f_name, q);
    // An exact match scores 100. Skip fields whose penalty rules out
    // improving the current result, and evaluate each match only once.
    if (s < 85)
    {
        int exec = match_text(a->f_exec, q) - 15;
        s = MAX(s, exec);
    }
    if (s < 80)
    {
        int generic = match_text(a->f_generic, q) - 20;
        s = MAX(s, generic);
    }
    if (s < 75)
    {
        int keyword = keyword_score((const char *const *)a->keyword_phrases, q) - 25;
        s = MAX(s, keyword);
    }
    if (s < 55 && strlen(q) >= 3)
    {
        int comment = match_text(a->f_comment, q);
        if (comment >= 75)
            s = MAX(s, comment - 45);
    }
    return s;
}

static Result *app_result(const App *app, int score)
{
    const char *subtitle = app->generic && g_utf8_collate(app->generic, app->name) != 0 ? app->generic : app->comment;
    if (app->setting && app->comment)
        subtitle = app->comment;
    g_autofree char *id = g_strconcat("app:", app->id, NULL);
    return result_new(app->setting ? KIND_SETTING : KIND_APP, id, app->name, subtitle, app->icon,
        app->setting ? T("System Settings") : T("Applications"), app->path, score + history_boost(id));
}

static void find_apps(Query *query)
{
    GPtrArray *all = apps_all();
    for (guint i = 0; i < all->len; ++i)
    {
        const App *a = g_ptr_array_index(all, i);
        int score = app_score(a, query->folded);
        if (score > 0)
            g_ptr_array_add(query->results, app_result(a, score));
    }
    if (query->results->len)
        return;
    for (guint i = 0; i < all->len; ++i)
    {
        const App *app = g_ptr_array_index(all, i);
        if (match_typo(app->f_name, query->folded) || match_typo(app->f_generic, query->folded))
            g_ptr_array_add(query->results, app_result(app, 40));
    }
}

static void find_calculation(Query *query)
{
    g_autofree char *value = NULL;
    if (!calc_eval(query->text, &value))
        return;
    Result *r = result_new(KIND_CALC, "calc", value, T("Copy to clipboard"), "accessories-calculator", T("Calculator"), value, 100);
    r->category_relevance = 100;
    g_ptr_array_add(query->results, r);
}

static char *expand_home(const char *path)
{
    if (strcmp(path, "~") == 0)
        return g_strdup(g_get_home_dir());
    if (g_str_has_prefix(path, "~/"))
        return g_build_filename(g_get_home_dir(), path + 2, NULL);
    if (g_str_has_prefix(path, "file://"))
        return g_filename_from_uri(path, NULL, NULL);
    return g_strdup(path);
}

static void find_path(Query *query)
{
    const char *text = query->text;
    if (text[0] != '/' && text[0] != '~' && !g_str_has_prefix(text, "file://"))
        return;
    g_autofree char *path = expand_home(text);
    if (path)
        query_add_path(query, path);
}

void query_add_path(Query *query, const char *path)
{
    if (!g_path_is_absolute(path) || !g_file_test(path, G_FILE_TEST_EXISTS))
        return;
    bool folder = g_file_test(path, G_FILE_TEST_IS_DIR);
    const char *icon = "folder";
    g_autofree char *generic = NULL;
    if (!folder)
    {
        g_autofree char *type = g_content_type_guess(path, NULL, 0, NULL);
        generic = type ? g_content_type_get_generic_icon_name(type) : NULL;
        icon = generic ? generic : "text-x-generic";
    }
    // A file name may be any bytes: shown as UTF-8, opened as it is
    g_autofree char *name = g_filename_display_basename(path);
    g_autofree char *shown = g_filename_display_name(path);
    g_autofree char *id = g_strconcat("path:", path, NULL);
    Result *r = result_new(KIND_PATH, id, name, shown, icon, T("Places"), path, 100);
    r->category_relevance = 90;
    g_ptr_array_add(query->results, r);
}

static char *as_url(const char *text)
{
    if (strchr(text, ' ') || strchr(text, '\n'))
        return NULL;
    if (g_str_has_prefix(text, "http://") || g_str_has_prefix(text, "https://") || g_str_has_prefix(text, "ftp://"))
        return g_strdup(text);
    if (g_str_has_prefix(text, "www."))
        return g_strconcat("https://", text, NULL);
    // example.com, example.com.tr/path: a name, a dot and letters
    const char *slash = strchr(text, '/');
    g_autofree char *host = slash ? g_strndup(text, slash - text) : g_strdup(text);
    const char *dot = strrchr(host, '.');
    if (!dot || dot == host || strlen(dot + 1) < 2)
        return NULL;
    for (const char *p = dot + 1; *p; ++p)
    {
        if (!g_ascii_isalpha(*p))
            return NULL;
    }
    for (const char *p = host; *p; ++p)
    {
        if (!g_ascii_isalnum(*p) && *p != '.' && *p != '-')
            return NULL;
    }
    return g_strconcat("https://", text, NULL);
}

static void find_url(Query *query)
{
    g_autofree char *url = as_url(query->text);
    if (!url)
        return;
    g_autofree char *id = g_strconcat("url:", url, NULL);
    g_autofree char *title = g_strdup_printf(T("Open %s"), query->text);
    Result *r = result_new(KIND_URL, id, title, url, "internet-web-browser", T("Web"), url, 100);
    r->category_relevance = 90;
    g_ptr_array_add(query->results, r);
}

static void find_command(Query *query)
{
    const char *line = query->text;
    bool forced = line[0] == '>';
    if (forced)
        line++;
    while (*line == ' ')
        ++line;
    if (!*line || line[0] == '/' || line[0] == '~')
        return;
    size_t first = strcspn(line, " \t");
    g_autofree char *word = g_strndup(line, first);
    g_autofree char *program = g_find_program_in_path(word);
    if (!program && !forced)
        return;
    g_autofree char *id = g_strconcat("command:", line, NULL);
    Result *r = result_new(KIND_COMMAND, id, line, program ? program : T("Command Line"), "utilities-terminal",
                           T("Command Line"), line, forced ? 100 : 60);
    r->category_relevance = forced ? 95 : 50;
    g_ptr_array_add(query->results, r);
}

static const struct
{
    const char *action;
    const char *title;
    const char *icon;
    const char *words[7];  // folded phrases, NULL terminated
} Power[] = {
    { "lock", "Lock Screen", "system-lock-screen", { "lock", "lock screen", "kilitle", "ekrani kilitle" } },
    { "logout", "Log Out", "system-log-out", { "log out", "logout", "sign out", "oturumu kapat", "cikis yap" } },
    { "shutdown", "Shut Down", "system-shutdown", { "shut down", "shutdown", "power off", "turn off", "bilgisayari kapat", "kapat" } },
    { "reboot", "Restart", "system-reboot", { "restart", "reboot", "yeniden baslat" } },
    { "suspend", "Sleep", "system-suspend", { "sleep", "suspend", "uyku", "uyut" } },
    { "hibernate", "Hibernate", "system-suspend-hibernate", { "hibernate", "hazirda beklet" } },
};

static void find_power(Query *query)
{
    if (strlen(query->folded) < 3)
        return;
    for (size_t i = 0; i < G_N_ELEMENTS(Power); ++i)
    {
        g_autofree char *title = fold(T(Power[i].title));
        int keywords = keyword_score(Power[i].words, query->folded);
        int title_score = match_text(title, query->folded);
        int score = MAX(keywords, title_score);
        if (score < 75)
            continue;
        g_autofree char *id = g_strconcat("power:", Power[i].action, NULL);
        Result *r = result_new(KIND_POWER, id, T(Power[i].title), NULL, Power[i].icon, T("Power"), Power[i].action, score);
        r->category_relevance = 60;
        g_ptr_array_add(query->results, r);
    }
}

// --- Web search: KDE's web shortcuts

static void engines_load(void)
{
    if (engines)
        return;
    engines = g_ptr_array_new();
    default_engine = kde_read("kuriikwsfilterrc", "General", "DefaultWebShortcut");
    if (!default_engine)
        default_engine = g_strdup("duckduckgo");
    for (const char *const *dir = g_get_system_data_dirs(); *dir; ++dir)
    {
        g_autofree char *folder = g_build_filename(*dir, "kf6", "searchproviders", NULL);
        GDir *d = g_dir_open(folder, 0, NULL);
        if (!d)
            continue;
        const char *file;
        while ((file = g_dir_read_name(d)))
        {
            if (!g_str_has_suffix(file, ".desktop"))
                continue;
            g_autofree char *path = g_build_filename(folder, file, NULL);
            g_autoptr(GKeyFile) keys = g_key_file_new();
            if (!g_key_file_load_from_file(keys, path, G_KEY_FILE_NONE, NULL))
                continue;
            WebEngine *e = g_new0(WebEngine, 1);
            e->name = g_key_file_get_locale_string(keys, "Desktop Entry", "Name", NULL, NULL);
            e->query = g_key_file_get_string(keys, "Desktop Entry", "Query", NULL);
            g_autofree char *list = g_key_file_get_string(keys, "Desktop Entry", "Keys", NULL);
            // The file name is the shortcut's id too: duckduckgo.desktop
            g_autofree char *id = g_strndup(file, strlen(file) - strlen(".desktop"));
            g_autofree char *all = g_strconcat(id, ",", list ? list : "", NULL);
            e->keys = g_strsplit(all, ",", -1);
            for (char **k = e->keys; *k; ++k)
                g_strstrip(*k);
            if (e->name && e->query)
                g_ptr_array_add(engines, e);
            else
            {
                g_free(e->name);
                g_free(e->query);
                g_strfreev(e->keys);
                g_free(e);
            }
        }
        g_dir_close(d);
    }
}

static WebEngine *engine_by_key(const char *key)
{
    for (guint i = 0; i < engines->len; ++i)
    {
        WebEngine *e = g_ptr_array_index(engines, i);
        for (char **k = e->keys; *k; ++k)
        {
            if (**k && g_ascii_strcasecmp(*k, key) == 0)
                return e;
        }
    }
    return NULL;
}

// The address of a search: \{@} and \{0} stand for the words
static char *engine_url(const WebEngine *e, const char *words)
{
    g_autofree char *escaped = g_uri_escape_string(words, NULL, FALSE);
    GString *url = g_string_new(NULL);
    for (const char *p = e->query; *p; ++p)
    {
        if (p[0] == '\\' && p[1] == '{')
        {
            const char *close = strchr(p, '}');
            if (close)
            {
                g_string_append(url, escaped);
                p = close;
                continue;
            }
        }
        g_string_append_c(url, *p);
    }
    return g_string_free(url, FALSE);
}

static void find_web(Query *query)
{
    engines_load();
    const char *words = query->text;
    WebEngine *engine = NULL;
    int relevance = 0;
    // gg:words, dd:words
    const char *colon = strchr(words, ':');
    if (colon && colon - words <= 12 && colon[1] && colon[1] != '/')
    {
        g_autofree char *key = g_strndup(words, colon - words);
        engine = engine_by_key(key);
        if (engine)
        {
            words = colon + 1;
            relevance = 95;
        }
    }
    if (!engine)
        engine = engine_by_key(default_engine);
    g_autofree char *url = NULL;
    const char *name = "DuckDuckGo";
    if (engine)
    {
        url = engine_url(engine, words);
        name = engine->name;
    }
    else
    {
        g_autofree char *escaped = g_uri_escape_string(words, NULL, FALSE);
        url = g_strconcat("https://duckduckgo.com/?q=", escaped, NULL);
    }
    g_autofree char *title = g_strdup_printf(T("Search %s for “%s”"), name, words);
    Result *r = result_new(KIND_WEB, "web", title, url, "internet-web-browser", T("Web Search"), url, relevance ? 100 : 1);
    r->category_relevance = relevance;
    g_ptr_array_add(query->results, r);
}

// --- KRunner's D-Bus runners

static void runners_load(void)
{
    if (runners)
        return;
    runners = g_ptr_array_new();
    used = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    g_autofree char *user = g_build_filename(g_get_user_data_dir(), "krunner", "dbusplugins", NULL);
    GPtrArray *folders = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(folders, g_strdup(user));
    for (const char *const *dir = g_get_system_data_dirs(); *dir; ++dir)
        g_ptr_array_add(folders, g_build_filename(*dir, "krunner", "dbusplugins", NULL));
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint f = 0; f < folders->len; ++f)
    {
        GDir *d = g_dir_open(g_ptr_array_index(folders, f), 0, NULL);
        if (!d)
            continue;
        const char *file;
        while ((file = g_dir_read_name(d)))
        {
            if (!g_str_has_suffix(file, ".desktop") || g_hash_table_contains(seen, file))
                continue;
            g_hash_table_add(seen, g_strdup(file));
            g_autofree char *path = g_build_filename(g_ptr_array_index(folders, f), file, NULL);
            g_autoptr(GKeyFile) keys = g_key_file_new();
            if (!g_key_file_load_from_file(keys, path, G_KEY_FILE_NONE, NULL))
                continue;
            const char *group = "Desktop Entry";
            g_autofree char *api = g_key_file_get_string(keys, group, "X-Plasma-API", NULL);
            g_autofree char *service = g_key_file_get_string(keys, group, "X-Plasma-DBusRunner-Service", NULL);
            g_autofree char *object = g_key_file_get_string(keys, group, "X-Plasma-DBusRunner-Path", NULL);
            g_autofree char *id = g_key_file_get_string(keys, group, "X-KDE-PluginInfo-Name", NULL);
            if (!api || strcmp(api, "DBus") != 0 || !service || !object || !id)
                continue;
            // KRunner's own switches for its plugins
            g_autofree char *enabled_key = g_strconcat(id, "Enabled", NULL);
            g_autofree char *enabled = kde_read("krunnerrc", "Plugins", enabled_key);
            bool on = enabled ? strcmp(enabled, "true") == 0
                              : !g_key_file_has_key(keys, group, "X-KDE-PluginInfo-EnabledByDefault", NULL)
                                    || g_key_file_get_boolean(keys, group, "X-KDE-PluginInfo-EnabledByDefault", NULL);
            if (!on)
                continue;
            Runner *r = g_new0(Runner, 1);
            r->id = g_strdup(id);
            r->name = g_key_file_get_locale_string(keys, group, "Name", NULL, NULL);
            r->wildcard = g_str_has_suffix(service, "*");
            if (r->wildcard)
                service[strlen(service) - 1] = '\0';
            r->service = g_strdup(service);
            r->path = g_strdup(object);
            g_ptr_array_add(runners, r);
            g_debug("D-Bus runner %s at %s%s %s", r->id, r->service, r->wildcard ? "*" : "", r->path);
        }
        g_dir_close(d);
    }
    g_hash_table_destroy(seen);
    g_ptr_array_free(folders, TRUE);
}

static gboolean query_notify(gpointer data)
{
    Query *query = data;
    query->notify = 0;
    if (query->changed)
        query->changed(query, query->data);
    return G_SOURCE_REMOVE;
}

// A runner's reply to Match, as results
static void add_matches(GPtrArray *results, Runner *runner, GVariant *reply)
{
    GVariantIter *matches;
    g_variant_get(reply, "(a(sssida{sv}))", &matches);
    const char *match_id, *text, *icon;
    int category_relevance;
    double relevance;
    GVariant *properties;
    while (g_variant_iter_next(matches, "(&s&s&sid@a{sv})", &match_id, &text, &icon, &category_relevance, &relevance, &properties))
    {
        const char *subtext = NULL, *category = NULL;
        g_variant_lookup(properties, "subtext", "&s", &subtext);
        g_variant_lookup(properties, "category", "&s", &category);
        g_autofree char *id = g_strconcat("runner:", runner->id, ":", match_id, NULL);
        Result *r = result_new(KIND_RUNNER, id, text, subtext, icon, category && *category ? category : runner->name, match_id,
                               (int)lround(clampd(relevance, 0, 1) * 99));
        r->runner = runner;
        r->category_relevance = category_relevance;
        g_ptr_array_add(results, r);
        g_variant_unref(properties);
    }
    g_variant_iter_free(matches);
}

static RunnerCall *runner_call(Query *query, Runner *runner)
{
    RunnerCall *call = g_new(RunnerCall, 1);
    call->query = query;
    call->cancellable = g_object_ref(query->cancellable);
    call->runner = runner;
    query->pending++;
    return call;
}

// query_free cancels before freeing the query. Only the cancellable is
// guaranteed to outlive an outstanding connection, discovery or match call.
static Query *finish_call(RunnerCall *call)
{
    Query *query = g_cancellable_is_cancelled(call->cancellable) ? NULL : call->query;
    g_object_unref(call->cancellable);
    g_free(call);
    if (query)
        query->pending--;
    return query;
}

static void notify_results(Query *query)
{
    if (query->changed && !query->notify)
        query->notify = g_idle_add(query_notify, query);
}

static void match_done(GObject *source, GAsyncResult *result, gpointer data)
{
    RunnerCall *call = data;
    Runner *runner = call->runner;
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    Query *query = finish_call(call);
    if (!query)
        return;
    guint before = query->results->len;
    if (!reply)
        g_debug("runner %s: %s", runner->id, error->message);
    else
        add_matches(query->results, runner, reply);
    if (query->results->len != before)
        query->needs_sort = true;
    if (query->results->len != before || !query->pending)
        notify_results(query);
}

static void ask_runner(Query *query, Runner *runner, const char *service)
{
    g_hash_table_insert(used, g_strdup(service), g_strdup(runner->path));
    g_dbus_connection_call(bus, service, runner->path, "org.kde.krunner1", "Match", g_variant_new("(s)", query->text),
                           G_VARIANT_TYPE("(a(sssida{sv}))"), G_DBUS_CALL_FLAGS_NONE, RUNNER_TIMEOUT_MS, query->cancellable,
                           match_done, runner_call(query, runner));
}

static void names_done(GObject *source, GAsyncResult *result, gpointer data)
{
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, NULL);
    Query *query = finish_call(data);
    if (!query)
        return;
    if (reply)
    {
        g_auto(GStrv) names = NULL;
        g_variant_get(reply, "(^as)", &names);
        for (guint i = 0; i < runners->len; ++i)
        {
            Runner *runner = g_ptr_array_index(runners, i);
            if (!runner->wildcard)
                continue;
            for (char **name = names; *name; ++name)
                if (g_str_has_prefix(*name, runner->service))
                    ask_runner(query, runner, *name);
        }
    }
    if (!query->pending)
        notify_results(query);
}

static void dispatch_runners(Query *query)
{
    bool discover = false;
    for (guint i = 0; i < runners->len; ++i)
    {
        Runner *runner = g_ptr_array_index(runners, i);
        if (runner->wildcard)
            discover = true;
        else
            ask_runner(query, runner, runner->service);
    }
    if (discover)
        g_dbus_connection_call(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                               "ListNames", NULL, G_VARIANT_TYPE("(as)"), G_DBUS_CALL_FLAGS_NONE, 500,
                               query->cancellable, names_done, runner_call(query, NULL));
}

static void bus_ready(GObject *source, GAsyncResult *result, gpointer data)
{
    g_autoptr(GDBusConnection) connection = g_bus_get_finish(result, NULL);
    Query *query = finish_call(data);
    if (!query)
        return;
    if (!bus)
        bus = g_steal_pointer(&connection);
    if (bus)
        dispatch_runners(query);
    if (!query->pending)
        notify_results(query);
}

static void ask_runners(Query *query)
{
    if (g_utf8_strlen(query->text, -1) < 2)
        return;
    runners_load();
    if (!runners->len)
        return;
    if (bus)
        dispatch_runners(query);
    else
        g_bus_get(G_BUS_TYPE_SESSION, query->cancellable, bus_ready, runner_call(query, NULL));
}

// --- Order: SevenStart's. Programs first, settings next, the other categories
// by KRunner's category relevance and their best match; relevance only orders
// the results of one category.

typedef struct
{
    int favorite;
    int relevance;
    int best;
    guint first;
} Group;

static int compare_results(gconstpointer pa, gconstpointer pb, gpointer data)
{
    const Result *a = *(Result *const *)pa, *b = *(Result *const *)pb;
    if (strcmp(a->category, b->category) != 0)
    {
        const Group *x = g_hash_table_lookup(data, a->category), *y = g_hash_table_lookup(data, b->category);
        if (x->favorite != y->favorite)
            return y->favorite - x->favorite;
        if (x->relevance != y->relevance)
            return y->relevance - x->relevance;
        if (x->best != y->best)
            return y->best - x->best;
        return x->first < y->first ? -1 : 1;
    }
    if (a->score != b->score)
        return b->score - a->score;
    return g_utf8_collate(a->title, b->title);
}

static void query_sort(Query *query)
{
    query->needs_sort = false;
    if (query->results->len < 2)
        return;
    GHashTable *groups = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, g_free);
    for (guint i = 0; i < query->results->len; ++i)
    {
        const Result *r = g_ptr_array_index(query->results, i);
        Group *g = g_hash_table_lookup(groups, r->category);
        if (!g)
        {
            g = g_new0(Group, 1);
            g->first = i;
            g_hash_table_insert(groups, r->category, g);
        }
        if (r->kind == KIND_APP)
            g->favorite = 2;
        else if (r->kind == KIND_SETTING)
            g->favorite = MAX(g->favorite, 1);
        g->relevance = MAX(g->relevance, r->category_relevance);
        g->best = MAX(g->best, r->score);
    }
    g_ptr_array_sort_with_data(query->results, compare_results, groups);
    g_hash_table_destroy(groups);
    if (query->results->len > MAX_RESULTS)
        g_ptr_array_set_size(query->results, MAX_RESULTS);
}

Query *query_new(const char *text, QueryChanged changed, void *data)
{
    history_load();
    Query *query = g_new0(Query, 1);
    query->text = g_strstrip(g_strdup(text));
    query->folded = fold(query->text);
    query->favorites = settings_get_list("Launcher", "Favorites");
    query->results = g_ptr_array_new_with_free_func(result_free);
    query->cancellable = g_cancellable_new();
    query->changed = changed;
    query->data = data;
    if (!*query->text)
        return query;
    find_apps(query);
    find_calculation(query);
    const guint before_path = query->results->len;
    find_path(query);
    const bool has_path = query->results->len != before_path;
    find_url(query);
    find_command(query);
    find_power(query);
    // Only an existing path can suppress the web suggestion. Other searches
    // can wait to sort until the browser tabs have also been added.
    if (has_path)
        query_sort(query);
    if (!has_path || ((Result *)g_ptr_array_index(query->results, 0))->kind != KIND_PATH)
    {
        find_web(query);
        query->needs_sort = true;
    }
    ask_runners(query);
    return query;
}

GPtrArray *query_results(Query *query)
{
    // Sort a batch of tabs or runner replies once, at the point of use.
    if (query->needs_sort)
        query_sort(query);
    return query->results;
}

Query *query_result_actions(const Result *selected)
{
    Query *menu = query_new("", NULL, NULL);
    if (selected->kind == KIND_APP || selected->kind == KIND_SETTING)
    {
        g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new_from_filename(selected->target);
        const char *const *actions = info ? g_desktop_app_info_list_actions(info) : NULL;
        for (const char *const *id = actions; id && *id; ++id)
        {
            g_autofree char *title = g_desktop_app_info_get_action_name(info, *id);
            Result *action = result_new(KIND_DESKTOP_ACTION, *id, title, selected->title,
                selected->icon, T("Application actions"), selected->target, 100);
            action->argument = g_strdup(*id);
            g_ptr_array_add(menu->results, action);
        }
    }
    else if (selected->kind == KIND_PATH || selected->kind == KIND_DOCUMENT)
    {
        const char *path = selected->target;
        g_autofree char *parent = g_path_get_dirname(path);
        const char *category = T("File actions");
        g_ptr_array_add(menu->results, result_new(KIND_PATH, "open", T("Open"), path, selected->icon, category, path, 100));
        g_ptr_array_add(menu->results, result_new(KIND_PATH, "parent", T("Open containing folder"), parent,
            "folder", category, parent, 100));
        if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
        {
            g_ptr_array_add(menu->results, result_new(KIND_PREVIEW, "preview", T("Preview file"), path,
                "document-preview", category, path, 100));
            g_autofree char *type = g_content_type_guess(path, NULL, 0, NULL);
            GList *apps = type ? g_app_info_get_all_for_type(type) : NULL;
            for (GList *item = apps; item && menu->results->len < MAX_RESULTS; item = item->next)
            {
                GAppInfo *app = item->data;
                if (!G_IS_DESKTOP_APP_INFO(app) || !g_app_info_should_show(app) || !g_app_info_get_id(app))
                    continue;
                const char *desktop = g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(app));
                if (!desktop)
                    continue;
                g_autofree char *label = g_strdup_printf(T("Open with %s"), g_app_info_get_display_name(app));
                Result *action = result_new(KIND_OPEN_WITH, g_app_info_get_id(app), label, path,
                    "application-x-executable", category, path, 100);
                action->argument = g_strdup(desktop);
                g_ptr_array_add(menu->results, action);
            }
            g_list_free_full(apps, g_object_unref);
        }
    }
    return menu;
}

Query *query_action(const char *title, const char *subtitle, const char *command)
{
    Query *query = query_new("", NULL, NULL);
    query_add_action(query, title, subtitle, "system-run", command, false);
    return query;
}

static const char *saved_group_prefix(Kind kind)
{
    return kind == KIND_WORKSPACE ? "Workspace " : "Workflow ";
}

static Result *saved_result(Kind kind, const char *name)
{
    bool workspace = kind == KIND_WORKSPACE;
    g_autofree char *group = g_strconcat(saved_group_prefix(kind), name, NULL);
    g_autofree char *saved = settings_get(group, workspace ? "Location" : "Definition");
    if (!saved || !*name)
        return NULL;
    g_autofree char *id = g_strconcat(workspace ? "workspace:" : "workflow:", name, NULL);
    g_autofree char *command = g_strconcat(workspace ? "open workspace " : "run workflow ", name, NULL);
    return result_new(kind, id, name, T(workspace ? "Open a workspace" : "Run a saved workflow"),
        workspace ? "folder" : "system-run", T(workspace ? "Saved workspaces" : "Saved workflows"), command, 100);
}

Query *query_saved(Kind kind, const char *name)
{
    Query *query = query_new("", NULL, NULL);
    if (name)
    {
        Result *result = saved_result(kind, name);
        if (result)
            g_ptr_array_add(query->results, result);
        return query;
    }
    const char *prefix = saved_group_prefix(kind);
    g_auto(GStrv) groups = settings_groups();
    for (char **group = groups; group && *group; ++group)
    {
        if (!g_str_has_prefix(*group, prefix))
            continue;
        Result *result = saved_result(kind, *group + strlen(prefix));
        if (result)
            g_ptr_array_add(query->results, result);
    }
    query_sort(query);
    return query;
}

bool result_can_pin(const Result *result)
{
    return result && (result->kind == KIND_APP || result->kind == KIND_SETTING ||
        result->kind == KIND_WORKSPACE || result->kind == KIND_WORKFLOW);
}

bool result_is_pinned(const Query *query, const Result *result)
{
    return result_can_pin(result) && query->favorites &&
        g_strv_contains((const char *const *)query->favorites, result->id);
}

bool query_toggle_pin(Query *query, const Result *result)
{
    if (!result_can_pin(result))
        return false;
    g_auto(GStrv) current = settings_get_list("Launcher", "Favorites");
    g_autoptr(GPtrArray) next = g_ptr_array_new();
    if (!current || !g_strv_contains((const char *const *)current, result->id))
        g_ptr_array_add(next, result->id);
    for (char **id = current; id && *id; ++id)
        if (!g_str_equal(*id, result->id))
            g_ptr_array_add(next, *id);
    if (!settings_set_list("Launcher", "Favorites", (const char *const *)next->pdata, next->len))
        return false;
    g_strfreev(query->favorites);
    query->favorites = settings_get_list("Launcher", "Favorites");
    return true;
}

static Result *favorite_result(const char *id)
{
    if (g_str_has_prefix(id, "workspace:"))
        return saved_result(KIND_WORKSPACE, id + strlen("workspace:"));
    if (g_str_has_prefix(id, "workflow:"))
        return saved_result(KIND_WORKFLOW, id + strlen("workflow:"));
    if (!g_str_has_prefix(id, "app:"))
        return NULL;
    GPtrArray *apps = apps_all();
    const char *desktop_id = id + strlen("app:");
    for (guint i = 0; i < apps->len; ++i)
    {
        const App *app = g_ptr_array_index(apps, i);
        if (g_str_equal(app->id, desktop_id))
            return app_result(app, 100);
    }
    return NULL;
}

void query_add_favorites(Query *query)
{
    if (!query->favorites || !*query->favorites)
        return;
    g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);
    for (char **id = query->favorites; *id && query->results->len < MAX_RESULTS; ++id)
    {
        if (!g_hash_table_add(seen, *id))
            continue;
        Result *result = favorite_result(*id);
        if (result)
            g_ptr_array_add(query->results, result);
    }
}

void query_add_action(Query *query, const char *title, const char *detail, const char *icon,
    const char *command, bool input)
{
    g_autofree char *id = g_strconcat("run7:", command, NULL);
    g_ptr_array_add(query->results, result_new(input ? KIND_INPUT : KIND_ACTION, id,
        title, detail, icon, T("Run7 actions"), command, 100));
}

void query_add_tab(Query *query, const char *title, const char *url, const char *target)
{
    g_autofree char *id = g_strconcat("tab:", target ? target : url, NULL);
    Result *result = result_new(target ? KIND_TAB : KIND_URL, id, *title ? title : url,
        url, "internet-web-browser", T("Browser tabs"), target ? target : url, 100);
    result->category_relevance = 75;
    g_ptr_array_add(query->results, result);
    query->needs_sort = true;
}

void query_add_document(Query *query, const char *path, const char *snippet, int position)
{
    g_autofree char *name = g_path_get_basename(path);
    g_autofree char *folder = g_path_get_dirname(path);
    g_autofree char *title = g_strdup_printf(position > 0 ? T("%s · Page %d") : T("%s · Line %d"),
        name, ABS(position));
    g_autofree char *detail = g_strdup_printf("%s — %s", snippet, folder);
    Result *result = result_new(KIND_DOCUMENT, path, title, detail,
        position > 0 ? "application-pdf" : "text-plain", T("File contents"), path, 100);
    result->position = position;
    g_ptr_array_add(query->results, result);
}

void query_add_notice(Query *query, const char *title, const char *detail)
{
    g_autofree char *id = g_strdup_printf("notice:%u", query->results->len);
    g_ptr_array_add(query->results, result_new(KIND_INFO, id, title, detail,
        "folder-download", T("Downloads"), NULL, 100));
}

bool query_pending(Query *query)
{
    return query->pending > 0;
}

void query_free(Query *query)
{
    if (!query)
        return;
    g_cancellable_cancel(query->cancellable);
    g_object_unref(query->cancellable);
    if (query->notify)
        g_source_remove(query->notify);
    g_ptr_array_free(query->results, TRUE);
    g_strfreev(query->favorites);
    g_free(query->text);
    g_free(query->folded);
    g_free(query);
}

// --- Running

bool result_asks_first(const Result *r)
{
    return r->kind == KIND_COMMAND || r->kind == KIND_POWER;
}

static bool power_run(const char *action)
{
    if (!bus)
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (strcmp(action, "lock") == 0)
    {
        g_dbus_connection_call(bus, "org.freedesktop.ScreenSaver", "/ScreenSaver", "org.freedesktop.ScreenSaver", "Lock", NULL, NULL,
                               G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
        return true;
    }
    const char *prompt = strcmp(action, "logout") == 0 ? "promptLogout"
                         : strcmp(action, "shutdown") == 0 ? "promptShutDown"
                         : strcmp(action, "reboot") == 0 ? "promptReboot"
                                                          : NULL;
    if (prompt)
    {
        // Plasma's own dialog asks to confirm
        g_dbus_connection_call(bus, "org.kde.LogoutPrompt", "/LogoutPrompt", "org.kde.LogoutPrompt", prompt, NULL, NULL,
                               G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
        return true;
    }
    g_autoptr(GDBusConnection) system = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
    if (!system)
        return false;
    g_dbus_connection_call(system, "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager",
                           strcmp(action, "hibernate") == 0 ? "Hibernate" : "Suspend", g_variant_new("(b)", TRUE), NULL,
                           G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
    return true;
}

bool result_run(const Result *r, const char *token)
{
    bool ok = false;
    switch (r->kind)
    {
        case KIND_APP:
        case KIND_SETTING:
            ok = launch_desktop(r->target, token);
            break;
        case KIND_COMMAND:
            ok = launch_command(r->target, NULL, token);
            break;
        case KIND_DESKTOP_ACTION:
        {
            g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new_from_filename(r->target);
            const char *const *actions = info ? g_desktop_app_info_list_actions(info) : NULL;
            if (!actions || !g_strv_contains(actions, r->argument))
                break;
            g_autoptr(GAppLaunchContext) context = g_app_launch_context_new();
            if (token)
                g_app_launch_context_setenv(context, "XDG_ACTIVATION_TOKEN", token);
            g_desktop_app_info_launch_action(info, r->argument, context);
            return true;
        }
        case KIND_OPEN_WITH:
        {
            g_autofree char *uri = g_filename_to_uri(r->target, NULL, NULL);
            const char *uris[] = { uri, NULL };
            return uri && launch_desktop_uris(r->argument, uris, token);
        }
        case KIND_PREVIEW:
            return launch_preview(r->target, token);
        case KIND_PATH:
        case KIND_URL:
        case KIND_WEB:
            ok = launch_uri(r->target, token);
            break;
        case KIND_DOCUMENT:
            ok = launch_document(r->target, r->position, token);
            break;
        case KIND_POWER:
            ok = power_run(r->target);
            break;
        case KIND_RUNNER:
        {
            // Every service of a wildcard runner that answered has its own matches: ask the ones asked
            GHashTableIter iter;
            gpointer service, path;
            g_hash_table_iter_init(&iter, used);
            while (g_hash_table_iter_next(&iter, &service, &path))
            {
                if (strcmp(path, r->runner->path) != 0 || !g_str_has_prefix(service, r->runner->service))
                    continue;
                g_dbus_connection_call(bus, service, path, "org.kde.krunner1", "Run", g_variant_new("(ss)", r->target, ""), NULL,
                                       G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL, NULL);
                ok = true;
            }
            break;
        }
        case KIND_CALC:
        case KIND_ACTION:
        case KIND_INPUT:
        case KIND_TAB:
        case KIND_WORKSPACE:
        case KIND_WORKFLOW:
        case KIND_INFO:
            return false;
    }
    if (ok && r->kind != KIND_WEB)
        history_bump(r->id);
    return ok;
}

void search_warm(void)
{
    history_load();
    apps_all();
    runners_load();
}

void search_session_end(void)
{
    if (!used || !bus)
        return;
    GHashTableIter iter;
    gpointer service, path;
    g_hash_table_iter_init(&iter, used);
    while (g_hash_table_iter_next(&iter, &service, &path))
        g_dbus_connection_call(bus, service, path, "org.kde.krunner1", "Teardown", NULL, NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, -1,
                               NULL, NULL, NULL);
    g_hash_table_remove_all(used);
}

// --- KWin's open windows: its windows runner, asked directly so it answers
// even when the user turned it off for KRunner. Its match ids are
// "<action>_<window uuid>", the action 0 to activate, 1 to close, 2 to
// minimize and 3 to maximize (the last two toggle); 8 is a virtual desktop

static Runner kwin_windows = { (char *)"windows", (char *)"Windows", (char *)"org.kde.KWin", (char *)"/WindowsRunner", false };

static int by_score(gconstpointer a, gconstpointer b)
{
    return (*(Result *const *)b)->score - (*(Result *const *)a)->score;
}

GPtrArray *windows_match(const char *text, char **error)
{
    *error = NULL;
    if (!bus)
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus)
    {
        *error = g_strdup("The session bus cannot be reached.");
        return NULL;
    }
    GPtrArray *found = g_ptr_array_new_with_free_func(result_free);
    // An empty text names every window; "window", the runner's keyword for
    // them all, is the fallback (KWin translates it into the user's language)
    bool all = !text || !*text;
    const char *const tries[] = { all ? "" : text, all ? "window" : NULL };
    for (size_t t = 0; t < G_N_ELEMENTS(tries) && tries[t] && !found->len; ++t)
    {
        g_autoptr(GError) e = NULL;
        GVariant *reply = g_dbus_connection_call_sync(bus, kwin_windows.service, kwin_windows.path, "org.kde.krunner1", "Match",
                                                      g_variant_new("(s)", tries[t]), G_VARIANT_TYPE("(a(sssida{sv}))"),
                                                      G_DBUS_CALL_FLAGS_NO_AUTO_START, RUNNER_TIMEOUT_MS, NULL, &e);
        if (!reply)
        {
            *error = g_strdup_printf("KWin's list of windows cannot be reached: %s", e->message);
            g_ptr_array_free(found, TRUE);
            return NULL;
        }
        g_autoptr(GPtrArray) matches = g_ptr_array_new_with_free_func(result_free);
        add_matches(matches, &kwin_windows, reply);
        g_variant_unref(reply);
        // Windows with a title only, not desktops, nor the shell's own surfaces
        for (guint i = matches->len; i-- > 0;)
        {
            Result *r = g_ptr_array_steal_index(matches, i);
            if (g_str_has_prefix(r->target, "0_") && r->title && *r->title)
                g_ptr_array_add(found, r);
            else
                result_free(r);
        }
    }
    // A window can match twice, by its title and by its program: the best once
    g_ptr_array_sort(found, by_score);
    for (guint i = 0; i < found->len; ++i)
    {
        for (guint j = found->len; j-- > i + 1;)
        {
            if (strcmp(((Result *)found->pdata[i])->target, ((Result *)found->pdata[j])->target) == 0)
                g_ptr_array_remove_index(found, j);
        }
    }
    return found;
}

bool windows_act(const Result *window, const char *action)
{
    static const char *const Actions[] = { "activate", "close", "minimize", "maximize" };
    const char *uuid = strchr(window->target, '_');
    for (size_t i = 0; uuid && bus && i < G_N_ELEMENTS(Actions); ++i)
    {
        if (strcmp(action, Actions[i]) != 0)
            continue;
        g_autofree char *id = g_strdup_printf("%zu%s", i, uuid);
        GVariant *reply = g_dbus_connection_call_sync(bus, kwin_windows.service, kwin_windows.path, "org.kde.krunner1", "Run",
                                                      g_variant_new("(ss)", id, ""), NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START,
                                                      RUNNER_TIMEOUT_MS, NULL, NULL);
        if (reply)
            g_variant_unref(reply);
        return reply != NULL;
    }
    return false;
}
