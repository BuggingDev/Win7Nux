// SPDX-License-Identifier: MIT
// Win7Nux game watcher: finds games already running on this desktop
// (Proton/Wine under a Steam compatdata prefix, native Steam titles under
// steamapps) and registers them with GameMode's supervisor API, so the
// governor, renice and IO priority GameMode is configured with apply
// without any per-game launch options. Registration is
// RegisterGameByPID(requester_pid, game_pid) — the daemon checks the
// requester's executable against the supervisor whitelist in
// /etc/gamemode.ini, which is why this is a compiled binary named
// win7nux-gamedetect and not a script.

#include <gio/gio.h>

#include <dirent.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static volatile sig_atomic_t stop_requested = 0;

static void on_signal(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static char *read_file(const char *path, gsize *length)
{
    char *contents = NULL;
    if (g_file_get_contents(path, &contents, length, NULL))
        return contents;
    return NULL;
}

// The start time from /proc/<pid>/stat (field 22); 0 when unreadable.
// Comm may contain spaces and parens, so fields are counted from the
// last closing paren.
static unsigned long long proc_starttime(pid_t pid)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
    gsize length = 0;
    char *contents = read_file(path, &length);
    if (!contents)
        return 0;
    char *close = strrchr(contents, ')');
    unsigned long long start = 0;
    if (close) {
        // Fields after comm start at field 3 (state); starttime is field 22.
        char *save = NULL;
        char *token = strtok_r(close + 2, " ", &save);
        for (int field = 3; token && field < 22; ++field)
            token = strtok_r(NULL, " ", &save);
        if (token)
            start = strtoull(token, NULL, 10);
    }
    g_free(contents);
    return start;
}

static bool has_suffix(const char *text, const char *suffix)
{
    size_t tlen = strlen(text), slen = strlen(suffix);
    return tlen >= slen && g_ascii_strcasecmp(text + tlen - slen, suffix) == 0;
}

static bool excluded_basename(const char *base)
{
    static const char *const excluded[] = {
        "steamwebhelper", "steam", "pressure-vessel", "pv-adverb",
        "wineserver", "start.exe", "reaper", "gamescope",
        "win7nux-gamedetect", NULL,
    };
    for (int i = 0; excluded[i]; ++i) {
        if (g_ascii_strcasecmp(base, excluded[i]) == 0)
            return true;
    }
    return false;
}

// One process candidate: pid, identity (starttime) and where it was seen.
typedef struct {
    pid_t pid;
    unsigned long long starttime;
    int seen;
    bool registered;
    bool rejected;
} Candidate;

// Is this process a game? Sets *exe_out to a newly allocated path when yes.
static bool looks_like_game(pid_t pid, char **exe_out)
{
    char path[128];
    snprintf(path, sizeof(path), "/proc/%d/exe", (int)pid);
    char exe[4096];
    ssize_t len = readlink(path, exe, sizeof(exe) - 1);
    if (len < 0)
        return false;
    exe[len] = '\0';
    const char *base = strrchr(exe, '/');
    base = base ? base + 1 : exe;
    if (excluded_basename(base))
        return false;
    if (strstr(exe, "compatibilitytools.d") || strstr(exe, "steamwebhelper"))
        return false;

    bool native = strstr(exe, "/steamapps/common/") != NULL;

    // Environment signals: Proton sets STEAM_COMPAT_DATA_PATH for the game
    // and for its machinery alike, so the exe still has to look like a game.
    bool proton = false, wine = false;
    snprintf(path, sizeof(path), "/proc/%d/environ", (int)pid);
    gsize envlen = 0;
    char *env = read_file(path, &envlen);
    if (env) {
        for (char *p = env; p < env + envlen; ++p)
            if (*p == '\0')
                *p = '\n';
        proton = strstr(env, "\nSTEAM_COMPAT_DATA_PATH=") != NULL
              || g_str_has_prefix(env, "STEAM_COMPAT_DATA_PATH=");
        wine = strstr(env, "\nWINEPREFIX=") != NULL
            || g_str_has_prefix(env, "WINEPREFIX=");
        g_free(env);
    }

    const bool is_exe = has_suffix(base, ".exe");
    if (!native && !(is_exe && (proton || wine)))
        return false;
    *exe_out = g_strdup(exe);
    return true;
}

static GDBusConnection *bus;
static pid_t self_pid;

// One GameMode supervisor call; returns the daemon's status int or -99
// when D-Bus itself failed (daemon not reachable yet).
static int gamemode_call(const char *method, pid_t game_pid)
{
    if (!bus)
        return -99;
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_sync(
        bus, "com.feralinteractive.GameMode", "/com/feralinteractive/GameMode",
        "com.feralinteractive.GameMode", method,
        g_variant_new("(ii)", (gint)self_pid, (gint)game_pid),
        G_VARIANT_TYPE("(i)"), G_DBUS_CALL_FLAGS_NONE, 2000, NULL, &error);
    if (!reply) {
        g_clear_error(&error);
        return -99;
    }
    gint status = -1;
    g_variant_get(reply, "(i)", &status);
    g_variant_unref(reply);
    return status;
}

// Registration is the whole job: GameMode itself applies the configured
// governor, renice and IO priority while a game is registered and restores
// them when the last one leaves. The session-wide switch in
// `win7nux game on` stays a manual extra (EPP, swappiness, power profile).

int main(int argc, char **argv)
{
    bool dry_run = false, once = false;
    int interval = 1;
    for (int i = 1; i < argc; ++i) {
        if (g_str_equal(argv[i], "--dry-run"))
            dry_run = true;
        else if (g_str_equal(argv[i], "--once"))
            once = true;
        else if (g_str_equal(argv[i], "--interval") && i + 1 < argc) {
            const int value = atoi(argv[++i]);
            interval = MAX(1, value);
        }
        else {
            fprintf(stderr, "usage: win7nux-gamedetect [--dry-run] [--once] [--interval SECONDS]\n");
            return 2;
        }
    }

    self_pid = getpid();
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    if (!dry_run) {
        GError *error = NULL;
        bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
        if (!bus) {
            fprintf(stderr, "win7nux-gamedetect: no session bus: %s\n",
                    error ? error->message : "unknown error");
            g_clear_error(&error);
            if (!once)
                return 1;
        }
    }

    GHashTable *tracked = g_hash_table_new(g_direct_hash, g_direct_equal);
    GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);

    while (!stop_requested) {
        // Collect this scan's candidates, same uid only.
        DIR *proc = opendir("/proc");
        if (!proc)
            break;
        struct dirent *entry;
        GHashTable *current = g_hash_table_new(g_direct_hash, g_direct_equal);
        while ((entry = readdir(proc)) != NULL) {
            char *end = NULL;
            long num = strtol(entry->d_name, &end, 10);
            if (!end || *end || num <= 0 || (pid_t)num == self_pid)
                continue;
            pid_t pid = (pid_t)num;
            char path[128];
            snprintf(path, sizeof(path), "/proc/%d", (int)pid);
            struct stat st;
            if (stat(path, &st) != 0 || st.st_uid != getuid())
                continue;
            char *exe = NULL;
            if (!looks_like_game(pid, &exe))
                continue;
            unsigned long long start = proc_starttime(pid);
            Candidate *cand = g_hash_table_lookup(seen, GINT_TO_POINTER(pid));
            if (!cand || cand->starttime != start) {
                cand = g_new0(Candidate, 1);
                cand->pid = pid;
                cand->starttime = start;
                g_hash_table_insert(seen, GINT_TO_POINTER(pid), cand);
            }
            cand->seen++;
            g_hash_table_insert(current, GINT_TO_POINTER(pid), cand);
            if (dry_run && (once || cand->seen >= 2))
                printf("candidate pid=%d exe=%s seen=%d\n", (int)pid, exe, cand->seen);
            g_free(exe);
            if (once && dry_run) {
                // keep scanning every process for a complete --once report
            }
        }
        closedir(proc);

        if (!dry_run) {
            // Unregister games that ended or were replaced (pid reuse).
            GHashTableIter iter;
            gpointer key, value;
            GList *gone = NULL;
            g_hash_table_iter_init(&iter, tracked);
            while (g_hash_table_iter_next(&iter, &key, &value)) {
                Candidate *cand = value;
                Candidate *now = g_hash_table_lookup(current, key);
                if (!now || now->starttime != cand->starttime)
                    gone = g_list_prepend(gone, cand);
            }
            for (GList *l = gone; l; l = l->next) {
                Candidate *cand = l->data;
                gamemode_call("UnregisterGameByPID", cand->pid);
                g_hash_table_remove(tracked, GINT_TO_POINTER(cand->pid));
            }
            g_list_free(gone);

            // Forget stale sightings so the map stays bounded. Tracked
            // candidates are still in current, so freeing here cannot
            // leave the tracked map with a dangling pointer.
            GList *stale = NULL;
            g_hash_table_iter_init(&iter, seen);
            while (g_hash_table_iter_next(&iter, &key, &value)) {
                if (!g_hash_table_contains(current, key))
                    stale = g_list_prepend(stale, value);
            }
            for (GList *l = stale; l; l = l->next) {
                Candidate *cand = l->data;
                g_hash_table_remove(seen, GINT_TO_POINTER(cand->pid));
                g_free(cand);
            }
            g_list_free(stale);

            // Register games seen twice in a row (launchers and installers
            // flash by too fast to be worth a registration).
            g_hash_table_iter_init(&iter, current);
            while (g_hash_table_iter_next(&iter, &key, &value)) {
                Candidate *cand = value;
                if (cand->seen < 2 || cand->registered || cand->rejected
                    || g_hash_table_contains(tracked, key))
                    continue;
                int status = gamemode_call("QueryStatusByPID", cand->pid);
                if (status == 2) {
                    cand->registered = true;
                    g_hash_table_insert(tracked, key, cand);
                    continue;
                }
                status = gamemode_call("RegisterGameByPID", cand->pid);
                if (status == 0) {
                    cand->registered = true;
                    g_hash_table_insert(tracked, key, cand);
                    fprintf(stderr, "win7nux-gamedetect: game %d registered\n", (int)cand->pid);
                } else if (status == -2) {
                    cand->rejected = true;
                    fprintf(stderr,
                        "win7nux-gamedetect: GameMode rejected game %d "
                        "(supervisor not whitelisted in gamemode.ini?)\n", (int)cand->pid);
                }
            }

        }
        g_hash_table_destroy(current);

        if (once)
            break;
        for (int i = 0; i < interval && !stop_requested; ++i)
            sleep(1);
    }

    if (!dry_run && bus) {
        GHashTableIter iter;
        gpointer key, value;
        g_hash_table_iter_init(&iter, tracked);
        while (g_hash_table_iter_next(&iter, &key, &value))
            gamemode_call("UnregisterGameByPID", ((Candidate *)value)->pid);
    }
    return 0;
}
