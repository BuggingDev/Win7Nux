// SPDX-License-Identifier: MIT

#include "apps.h"

#include "plugin.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static GPtrArray *apps;
static GHashTable *folder_times;  // folder -> its mtime when read
static GHashTable *kcm_plugins;   // a settings module -> its plugin, while reading

// --- Matching

char *fold(const char *text)
{
    if (!text)
        return NULL;
    // GLib's UTF-8 functions read past the end of text that is not UTF-8
    g_autofree char *valid = g_utf8_validate(text, -1, NULL) ? NULL : g_utf8_make_valid(text, -1);
    if (valid)
        text = valid;
    g_autofree char *lower = g_utf8_casefold(text, -1);
    g_autofree char *parts = g_utf8_normalize(lower, -1, G_NORMALIZE_NFKD);
    if (!parts)
        return g_strdup(lower);
    GString *out = g_string_sized_new(strlen(parts));
    for (const char *p = parts; *p; p = g_utf8_next_char(p))
    {
        gunichar c = g_utf8_get_char(p);
        if (g_unichar_combining_class(c) != 0)
            continue;  // accents
        if (c == 0x131)
            c = 'i';  // dotless i
        g_string_append_unichar(out, c);
    }
    return g_string_free(out, FALSE);
}

static bool separator(char c)
{
    return c == ' ' || c == '-' || c == '_' || c == '.' || c == '/' || c == ',' || c == '(' || c == ':' || c == ';' || c == '+';
}

// "sm" for "system monitor"
static bool initials(const char *text, const char *query, size_t n)
{
    size_t got = 0;
    for (const char *p = text; *p && got < n; ++p)
    {
        if (p != text && !separator(p[-1]))
            continue;
        if (separator(*p))
            continue;
        if (*p != query[got])
            return false;
        ++got;
    }
    return got == n;
}

// Match a span of the query without allocating a separate string for each
// word on every application field and keyword.
static bool word_start(const char *text, const char *word, size_t n)
{
    for (const char *p = text; (p = strchr(p, *word)); ++p)
    {
        if ((p == text || separator(p[-1])) && strncmp(p, word, n) == 0)
            return true;
    }
    return false;
}

int match_text(const char *text, const char *query)
{
    if (!text || !*text || !query || !*query)
        return 0;
    size_t n = strlen(query);
    if (strncmp(text, query, n) == 0)
        return text[n] ? 90 : 100;
    bool inside = false;
    for (const char *p = strstr(text + 1, query); p; p = strstr(p + 1, query))
    {
        if (separator(p[-1]))
            return 80;
        inside = true;
    }
    if (!strchr(query, ' '))
    {
        if (n >= 2 && initials(text, query, n))
            return 70;
    }
    else
    {
        const char *word = query + strspn(query, " ");
        bool all = *word != 0;
        while (*word)
        {
            size_t length = strcspn(word, " ");
            if (!word_start(text, word, length))
            {
                all = false;
                break;
            }
            word += length;
            word += strspn(word, " ");
        }
        if (all)
            return 75;
    }
    if (inside && n >= 3)
        return 55;
    return 0;
}

static bool one_edit(const char *a, size_t alen, const char *b, size_t blen)
{
    size_t prefix = 0;
    while (prefix < alen && prefix < blen && a[prefix] == b[prefix])
        ++prefix;
    if (alen == blen && prefix < alen)
    {
        size_t rest = alen - prefix - 1;
        return memcmp(a + prefix + 1, b + prefix + 1, rest) == 0 ||
            (rest && a[prefix] == b[prefix + 1] && a[prefix + 1] == b[prefix] &&
             memcmp(a + prefix + 2, b + prefix + 2, rest - 1) == 0);
    }
    if (alen == blen + 1)
        return memcmp(a + prefix + 1, b + prefix, blen - prefix) == 0;
    if (blen == alen + 1)
        return memcmp(a + prefix, b + prefix + 1, alen - prefix) == 0;
    return false;
}

bool match_typo(const char *text, const char *query)
{
    if (!text || !query)
        return false;
    size_t size = strlen(query);
    if (size < 4 || size > 40 || strspn(query, "abcdefghijklmnopqrstuvwxyz0123456789 ") != size)
        return false;
    if (strchr(query, ' '))
    {
        size_t length = strlen(text);
        return length >= size - 1 && length <= size + 1 &&
            strspn(text, "abcdefghijklmnopqrstuvwxyz0123456789 ") == length &&
            one_edit(text, length, query, size);
    }
    for (const char *start = text; *start;)
    {
        if (separator(*start))
        {
            ++start;
            continue;
        }
        const char *end = start;
        while (*end && !separator(*end))
            ++end;
        size_t length = (size_t)(end - start);
        if (length >= size - 1 && length <= size + 1 &&
            strspn(start, "abcdefghijklmnopqrstuvwxyz0123456789") >= length &&
            one_edit(start, length, query, size))
            return true;
        start = end;
    }
    return false;
}

// --- Desktop files

static const char *const *languages(void)
{
    return g_get_language_names();
}

// The rank of a key's locale among the user's languages, lower is better
static int locale_rank(const char *locale, size_t length)
{
    const char *const *names = languages();
    for (int i = 0; names[i]; ++i)
    {
        if (strlen(names[i]) == length && strncmp(names[i], locale, length) == 0)
            return i;
    }
    return -1;
}

static char *unescape(const char *value)
{
    GString *out = g_string_sized_new(strlen(value));
    for (const char *p = value; *p; ++p)
    {
        if (*p != '\\' || !p[1])
        {
            g_string_append_c(out, *p);
            continue;
        }
        ++p;
        switch (*p)
        {
            case 's':
                g_string_append_c(out, ' ');
                break;
            case 'n':
                g_string_append_c(out, '\n');
                break;
            case 't':
                g_string_append_c(out, '\t');
                break;
            case 'r':
                g_string_append_c(out, '\r');
                break;
            default:
                g_string_append_c(out, *p);
                break;
        }
    }
    // Desktop files are meant to be UTF-8; what is shown and searched must be
    if (!g_utf8_validate(out->str, (gssize)out->len, NULL))
    {
        char *valid = g_utf8_make_valid(out->str, (gssize)out->len);
        g_string_free(out, TRUE);
        return valid;
    }
    return g_string_free(out, FALSE);
}

typedef struct
{
    char *value;
    int rank;
} Localized;

enum
{
    K_NAME,
    K_GENERIC,
    K_COMMENT,
    K_KEYWORDS,
    K_KDE_KEYWORDS,
    K_COUNT
};

static const char *const LocalizedKeys[K_COUNT] = { "Name", "GenericName", "Comment", "Keywords", "X-KDE-Keywords" };

static bool listed_desktop(const char *list)
{
    // XDG_CURRENT_DESKTOP is "KDE" in Plasma
    const char *current = g_getenv("XDG_CURRENT_DESKTOP");
    if (!current || !list)
        return false;
    g_auto(GStrv) desktops = g_strsplit(current, ":", -1);
    g_auto(GStrv) entries = g_strsplit(list, ";", -1);
    for (char **d = desktops; *d; ++d)
    {
        for (char **e = entries; *e; ++e)
        {
            if (**e && g_ascii_strcasecmp(*d, *e) == 0)
                return true;
        }
    }
    return false;
}

static bool program_exists(const char *program)
{
    if (program[0] == '/')
        return g_file_test(program, G_FILE_TEST_IS_EXECUTABLE);
    g_autofree char *found = g_find_program_in_path(program);
    return found != NULL;
}

// The program of an Exec line, without its folder: "dolphin" of "/usr/bin/dolphin %u"
static char *exec_program(const char *exec)
{
    g_auto(GStrv) argv = NULL;
    if (!exec || !g_shell_parse_argv(exec, NULL, &argv, NULL) || !argv[0])
        return NULL;
    int i = 0;
    // "env FOO=1 prog", "flatpak run ... id"
    if (strcmp(argv[0], "env") == 0)
    {
        for (i = 1; argv[i] && strchr(argv[i], '='); ++i)
            ;
    }
    if (!argv[i])
        return NULL;
    return g_path_get_basename(argv[i]);
}

// --- Plasma's settings modules: their desktop files have only a name and an icon

static void find_kcm_plugins(void)
{
    kcm_plugins = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    GPtrArray *roots = g_ptr_array_new_with_free_func(g_free);
    const char *env = g_getenv("QT_PLUGIN_PATH");
    g_auto(GStrv) parts = env ? g_strsplit(env, ":", -1) : NULL;
    for (char **p = parts; p && *p; ++p)
    {
        if (**p)
            g_ptr_array_add(roots, g_strdup(*p));
    }
    // Arch, Fedora, Debian and Ubuntu
    static const char *const Usual[] = { "/usr/lib/qt6/plugins", "/usr/lib64/qt6/plugins", "/usr/lib/x86_64-linux-gnu/qt6/plugins",
                                         "/usr/lib/aarch64-linux-gnu/qt6/plugins", "/usr/local/lib/qt6/plugins" };
    for (size_t i = 0; i < G_N_ELEMENTS(Usual); ++i)
        g_ptr_array_add(roots, g_strdup(Usual[i]));
    // Where System Settings and Info Center look
    static const char *const Folders[] = { "plasma/kcms/systemsettings", "plasma/kcms/systemsettings_qwidgets", "plasma/kcms/kinfocenter",
                                           "plasma/kcms", "plasma/kcms/desktop" };
    for (guint r = 0; r < roots->len; ++r)
    {
        for (size_t f = 0; f < G_N_ELEMENTS(Folders); ++f)
        {
            g_autofree char *dir = g_build_filename(g_ptr_array_index(roots, r), Folders[f], NULL);
            GDir *d = g_dir_open(dir, 0, NULL);
            const char *name;
            while (d && (name = g_dir_read_name(d)))
            {
                if (!g_str_has_suffix(name, ".so"))
                    continue;
                char *module = g_strndup(name, strlen(name) - 3);
                if (g_hash_table_contains(kcm_plugins, module))
                    g_free(module);  // the first folder wins
                else
                    g_hash_table_insert(kcm_plugins, module, g_build_filename(dir, name, NULL));
            }
            if (d)
                g_dir_close(d);
        }
    }
    g_ptr_array_free(roots, TRUE);
}

typedef struct
{
    Localized *loc;
    int untranslated;  // the rank of a key without a locale
} KcmStrings;

static void kcm_string(const char *key, size_t key_length, const char *value, size_t value_length, void *data)
{
    KcmStrings *s = data;
    const char *bracket = memchr(key, '[', key_length);
    size_t base = bracket ? (size_t)(bracket - key) : key_length;
    int k;
    if (base == 11 && strncmp(key, "Description", 11) == 0)
        k = K_COMMENT;
    else if (base == 14 && strncmp(key, "X-KDE-Keywords", 14) == 0)
        k = K_KDE_KEYWORDS;
    else if (base == 8 && strncmp(key, "Keywords", 8) == 0)
        k = K_KEYWORDS;
    else
        return;
    int rank = s->untranslated;
    if (bracket)
    {
        if (key[key_length - 1] != ']')
            return;
        rank = locale_rank(bracket + 1, key_length - base - 2);
        if (rank < 0)
            return;
    }
    if (rank < s->loc[k].rank)
    {
        g_free(s->loc[k].value);
        s->loc[k].value = g_utf8_make_valid(value, (gssize)value_length);
        s->loc[k].rank = rank;
    }
}

// The description and keywords of "systemsettings kcm_soundtheme", from its plugin
static void read_kcm(const char *exec, const char *id, Localized *loc)
{
    g_auto(GStrv) argv = NULL;
    g_autofree char *module = NULL;
    if (g_shell_parse_argv(exec, NULL, &argv, NULL) && argv[1] && argv[1][0] != '-')
        module = g_strdup(argv[1]);
    else if (g_str_has_suffix(id, ".desktop"))
        module = g_strndup(id, strlen(id) - strlen(".desktop"));
    if (!module)
        return;
    if (!kcm_plugins)
        find_kcm_plugins();
    const char *plugin = g_hash_table_lookup(kcm_plugins, module);
    KcmStrings s = { loc, (int)g_strv_length((char **)languages()) };
    if (plugin)
        plugin_metadata(plugin, kcm_string, &s);
}

static App *read_entry(const char *path, const char *id)
{
    FILE *file = fopen(path, "re");
    if (!file)
        return NULL;
    Localized loc[K_COUNT] = { 0 };
    for (int k = 0; k < K_COUNT; ++k)
        loc[k].rank = G_MAXINT;
    char *icon = NULL, *exec = NULL, *categories = NULL, *mime = NULL, *try_exec = NULL, *only = NULL, *not_shown = NULL, *type = NULL;
    bool no_display = false, hidden = false, in_group = false;
    char line[4096];
    int nlanguages = (int)g_strv_length((char **)languages());
    while (fgets(line, sizeof line, file))
    {
        g_strchomp(line);
        if (line[0] == '[')
        {
            if (in_group)
                break;  // the other groups are actions
            in_group = strcmp(line, "[Desktop Entry]") == 0;
            continue;
        }
        if (!in_group || line[0] == '#' || !line[0])
            continue;
        char *equal = strchr(line, '=');
        if (!equal)
            continue;
        char *key_end = equal;
        while (key_end > line && key_end[-1] == ' ')
            --key_end;
        const char *value = equal + 1;
        while (*value == ' ')
            ++value;
        size_t key_length = key_end - line;
        // Localized keys: Name, Name[tr], Name[tr_TR]...
        char *bracket = memchr(line, '[', key_length);
        size_t base_length = bracket ? (size_t)(bracket - line) : key_length;
        bool handled = false;
        for (int k = 0; k < K_COUNT; ++k)
        {
            if (strlen(LocalizedKeys[k]) != base_length || strncmp(line, LocalizedKeys[k], base_length) != 0)
                continue;
            handled = true;
            int rank = nlanguages;  // the untranslated value
            if (bracket)
            {
                char *close = memchr(bracket, ']', key_end - bracket);
                rank = close ? locale_rank(bracket + 1, close - bracket - 1) : -1;
                if (rank < 0)
                    break;
            }
            if (rank < loc[k].rank)
            {
                g_free(loc[k].value);
                loc[k].value = unescape(value);
                loc[k].rank = rank;
            }
            break;
        }
        if (handled || bracket)
            continue;
        *key_end = '\0';
        if (strcmp(line, "Type") == 0)
            g_set_str(&type, value);
        else if (strcmp(line, "Icon") == 0)
            g_set_str(&icon, value);
        else if (strcmp(line, "Exec") == 0)
            g_set_str(&exec, value);
        else if (strcmp(line, "Categories") == 0)
            g_set_str(&categories, value);
        else if (strcmp(line, "MimeType") == 0)
            g_set_str(&mime, value);
        else if (strcmp(line, "TryExec") == 0)
            g_set_str(&try_exec, value);
        else if (strcmp(line, "OnlyShowIn") == 0)
            g_set_str(&only, value);
        else if (strcmp(line, "NotShowIn") == 0)
            g_set_str(&not_shown, value);
        else if (strcmp(line, "NoDisplay") == 0)
            no_display = strcmp(value, "true") == 0;
        else if (strcmp(line, "Hidden") == 0)
            hidden = strcmp(value, "true") == 0;
    }
    fclose(file);

    App *app = NULL;
    bool setting = g_str_has_prefix(id, "kcm_") || (exec && (g_str_has_prefix(exec, "systemsettings ") || g_str_has_prefix(exec, "kcmshell6 ")));
    bool shown = type && strcmp(type, "Application") == 0 && !hidden && loc[K_NAME].value && exec
                 && (!no_display || setting) && (!only || listed_desktop(only)) && !(not_shown && listed_desktop(not_shown))
                 && (!try_exec || program_exists(try_exec));
    if (shown && setting && !loc[K_COMMENT].value)
        read_kcm(exec, id, loc);
    if (shown)
    {
        app = g_new0(App, 1);
        app->id = g_strdup(id);
        app->path = g_strdup(path);
        app->name = g_steal_pointer(&loc[K_NAME].value);
        app->generic = g_steal_pointer(&loc[K_GENERIC].value);
        app->comment = g_steal_pointer(&loc[K_COMMENT].value);
        app->icon = g_steal_pointer(&icon);
        app->exec = g_steal_pointer(&exec);
        app->categories = g_steal_pointer(&categories);
        app->mime = g_steal_pointer(&mime);
        app->setting = setting;
        app->f_name = fold(app->name);
        app->f_generic = fold(app->generic);
        app->f_comment = fold(app->comment);
        g_autofree char *keywords = g_strjoin(";", loc[K_KEYWORDS].value ? loc[K_KEYWORDS].value : "",
                                              loc[K_KDE_KEYWORDS].value ? loc[K_KDE_KEYWORDS].value : "", NULL);
        // Keywords are words or phrases split by ; (KDE's by ,): one phrase a line
        g_strdelimit(keywords, ";,", '\n');
        app->f_keywords = fold(keywords);
        if (app->f_keywords && strspn(app->f_keywords, "\n") < strlen(app->f_keywords))
        {
            app->keyword_phrases = g_strsplit(app->f_keywords, "\n", -1);
            for (char **phrase = app->keyword_phrases; *phrase; ++phrase)
                g_strstrip(*phrase);
        }
        g_autofree char *program = exec_program(app->exec);
        app->f_exec = program ? fold(program) : NULL;
    }
    for (int k = 0; k < K_COUNT; ++k)
        g_free(loc[k].value);
    g_free(icon);
    g_free(exec);
    g_free(categories);
    g_free(mime);
    g_free(try_exec);
    g_free(only);
    g_free(not_shown);
    g_free(type);
    return app;
}

static void app_free(gpointer data)
{
    App *a = data;
    g_free(a->id);
    g_free(a->path);
    g_free(a->name);
    g_free(a->generic);
    g_free(a->comment);
    g_free(a->icon);
    g_free(a->exec);
    g_free(a->categories);
    g_free(a->mime);
    g_free(a->f_name);
    g_free(a->f_generic);
    g_free(a->f_comment);
    g_free(a->f_keywords);
    g_strfreev(a->keyword_phrases);
    g_free(a->f_exec);
    g_free(a);
}

static void read_folder(const char *dir, const char *prefix, GHashTable *seen, int depth)
{
    struct stat st;
    if (depth > 3 || stat(dir, &st) != 0)
        return;
    g_hash_table_insert(folder_times, g_strdup(dir), GINT_TO_POINTER((int)st.st_mtime));
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d)
        return;
    const char *name;
    while ((name = g_dir_read_name(d)))
    {
        g_autofree char *path = g_build_filename(dir, name, NULL);
        if (g_str_has_suffix(name, ".desktop"))
        {
            // Desktop ids of subfolders: kde4/foo.desktop is kde4-foo.desktop
            g_autofree char *id = g_strconcat(prefix, name, NULL);
            if (g_hash_table_contains(seen, id))
                continue;  // a file of the user's own folder hides the system's
            g_hash_table_add(seen, g_strdup(id));
            App *app = read_entry(path, id);
            if (app)
                g_ptr_array_add(apps, app);
        }
        else if (g_file_test(path, G_FILE_TEST_IS_DIR))
        {
            g_autofree char *sub = g_strconcat(prefix, name, "-", NULL);
            read_folder(path, sub, seen, depth + 1);
        }
    }
    g_dir_close(d);
}

static bool folders_changed(void)
{
    if (!folder_times)
        return true;
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, folder_times);
    while (g_hash_table_iter_next(&iter, &key, &value))
    {
        struct stat st;
        if (stat(key, &st) != 0 || (int)st.st_mtime != GPOINTER_TO_INT(value))
            return true;
    }
    // A folder that did not exist may have appeared
    g_autofree char *user = g_build_filename(g_get_user_data_dir(), "applications", NULL);
    return !g_hash_table_contains(folder_times, user) && g_file_test(user, G_FILE_TEST_IS_DIR);
}

GPtrArray *apps_all(void)
{
    if (apps && !folders_changed())
        return apps;
    gint64 started = g_get_monotonic_time();
    if (apps)
        g_ptr_array_free(apps, TRUE);
    if (folder_times)
        g_hash_table_destroy(folder_times);
    apps = g_ptr_array_new_with_free_func(app_free);
    folder_times = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g_autofree char *user = g_build_filename(g_get_user_data_dir(), "applications", NULL);
    read_folder(user, "", seen, 0);
    for (const char *const *dir = g_get_system_data_dirs(); *dir; ++dir)
    {
        g_autofree char *path = g_build_filename(*dir, "applications", NULL);
        read_folder(path, "", seen, 0);
    }
    g_hash_table_destroy(seen);
    g_clear_pointer(&kcm_plugins, g_hash_table_destroy);
    g_debug("%u programs and settings read in %lld ms", apps->len, (long long)(g_get_monotonic_time() - started) / 1000);
    return apps;
}
