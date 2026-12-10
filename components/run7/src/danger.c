// SPDX-License-Identifier: MIT

#include "danger.h"

#include <dirent.h>
#include <fts.h>
#include <glob.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_DEPTH 6     // nested bash -c, eval and $( ) that are still read
#define MAX_NESTING 64  // quotes and brackets inside each other, when looking for an end
#define MAX_REASONS 5
#define SHOWN_TARGETS 3
#define MAX_LOOKED_AT 20000  // folder entries a pattern or a recursive search may cost to check
#define MAX_EXPANSIONS 256   // words {a,b} and {1..9} may make of one

#define LIST(...) ((const char *const[]) { __VA_ARGS__, NULL })

// --- Paths

static const char *const SecretParts[] = {
    "/.ssh/", "/.gnupg/", "/.password-store/", "/kwalletd/", "/keyrings/", "/.config/run7/", "/.mozilla/", "/.pki/",
    "/.aws/", "/.kube/", "/.docker/config.json", "/.config/gh/", ".netrc", ".git-credentials", "/.npmrc", "/.pypirc",
    "id_rsa", "id_ed25519", "id_ecdsa", "id_dsa", "credentials", "secret", "password", "api_key", "apikey", "api-key",
    "gemini-key", "_token", ".token", "-token", "auth.json", "rclone.conf", "_history", ".histfile", "/environ",
    "/etc/shadow", "/etc/gshadow", "/etc/sudoers", "/.env",
};
static const char *const SecretEndings[] = { ".pem", ".p12", ".pfx", ".key", ".kdbx", ".gpg", ".asc" };

bool danger_secret_path(const char *path)
{
    if (!path)
        return false;
    // Run7's own settings hold the Gemini key, wherever XDG_CONFIG_HOME puts them
    static char *run7;
    static gsize once;
    if (g_once_init_enter(&once))
    {
        run7 = g_build_filename(g_get_user_config_dir(), "run7", NULL);
        g_once_init_leave(&once, 1);
    }
    size_t r = strlen(run7);
    if (strncmp(path, run7, r) == 0 && (path[r] == '/' || !path[r]))
        return true;
    // With a slash after it, so ~/.ssh itself counts as well as what is in it
    g_autofree char *lower = g_ascii_strdown(path, -1);
    g_autofree char *folder = g_strconcat(lower, "/", NULL);
    for (size_t i = 0; i < G_N_ELEMENTS(SecretParts); ++i)
    {
        if (strstr(folder, SecretParts[i]))
            return true;
    }
    for (size_t i = 0; i < G_N_ELEMENTS(SecretEndings); ++i)
    {
        if (g_str_has_suffix(lower, SecretEndings[i]))
            return true;
    }
    return false;
}

static int depth_of(const char *path)
{
    if (strcmp(path, "/") == 0)
        return 0;
    int n = 0;
    for (const char *p = path; *p; ++p)
        n += *p == '/';
    return n;
}

bool danger_vital_path(const char *path)
{
    if (!path || path[0] != '/')
        return false;
    const char *home = g_get_home_dir();
    size_t h = strlen(home);
    if (strcmp(path, "/") == 0 || strcmp(path, home) == 0)
        return true;
    int depth = depth_of(path);
    if (depth <= 1)
        return true;  // /usr, /etc, /home, /mnt, /tmp, ...
    if (h > 1 && strncmp(path, home, h) == 0 && path[h] == '/')
    {
        // What sits right in the home folder: Documents, Downloads, .config, ...
        return !strchr(path + h + 1, '/') && g_file_test(path, G_FILE_TEST_IS_DIR);
    }
    if (g_str_has_prefix(path, "/tmp/") || g_str_has_prefix(path, "/var/tmp/"))
        return false;
    if (g_str_has_prefix(path, "/mnt/"))
    {
        // WSL's Windows drives: a drive, what is right on it, and each profile
        if (depth <= 3)
            return true;
        g_auto(GStrv) parts = g_strsplit(path + 1, "/", 5);
        return depth == 4 && g_ascii_strcasecmp(parts[2], "Users") == 0;
    }
    return depth <= 2;  // /usr/lib, /etc/fstab, /var/lib, /home/someone, ...
}

static const char *const VitalPackages[] = {
    "base", "filesystem", "glibc", "gcc-libs", "bash", "coreutils", "util-linux", "systemd", "systemd-libs",
    "systemd-sysvcompat", "pacman", "pacman-mirrorlist", "archlinux-keyring", "sudo", "shadow", "pam", "polkit", "dbus",
    "dbus-broker", "dbus-broker-units", "iproute2", "kmod", "mkinitcpio", "linux-firmware", "grub", "efibootmgr",
    "openssl", "zlib", "xz", "zstd", "bzip2", "ncurses", "readline", "curl", "gnupg", "procps-ng", "sed", "grep", "gawk",
    "findutils", "tar", "gzip", "networkmanager", "wayland", "mesa", "xorg-xwayland", "kwin", "plasma-workspace",
    "plasma-desktop", "plasma-meta", "plasma-integration", "libplasma", "sddm", "qt6-base", "qt6-declarative",
    "qt6-wayland", "kio", "kcoreaddons", "kconfig", "kwindowsystem", "pipewire", "wireplumber",
};

bool danger_vital_package(const char *name)
{
    if (!name)
        return false;
    for (size_t i = 0; i < G_N_ELEMENTS(VitalPackages); ++i)
    {
        if (strcmp(name, VitalPackages[i]) == 0)
            return true;
    }
    // The kernels: linux, linux-lts, linux-zen, ..., but not their headers or documents
    return g_str_has_prefix(name, "linux") && (name[5] == '\0' || name[5] == '-') && !g_str_has_suffix(name, "-headers")
        && !g_str_has_suffix(name, "-docs") && !g_str_has_prefix(name, "linux-api");
}

char *danger_display_path(const char *path)
{
    const char *home = g_get_home_dir();
    size_t h = strlen(home);
    g_autofree char *shown = NULL;
    if (strcmp(path, home) == 0)
        shown = g_strdup("~");
    else if (h > 1 && strncmp(path, home, h) == 0 && path[h] == '/')
        shown = g_strconcat("~", path + h, NULL);
    else
        shown = g_strdup(path);
    return g_utf8_make_valid(shown, -1);
}

// Without . and .., and no link followed: rm and mv do not follow them either
static char *normalize(const char *path)
{
    g_auto(GStrv) pieces = g_strsplit(path, "/", -1);
    GPtrArray *parts = g_ptr_array_new();
    for (char **p = pieces; *p; ++p)
    {
        if (!**p || strcmp(*p, ".") == 0)
            continue;
        if (strcmp(*p, "..") == 0)
        {
            if (parts->len)
                g_ptr_array_remove_index(parts, parts->len - 1);
            continue;
        }
        g_ptr_array_add(parts, *p);
    }
    GString *out = g_string_new(NULL);
    for (guint i = 0; i < parts->len; ++i)
    {
        g_string_append_c(out, '/');
        g_string_append(out, g_ptr_array_index(parts, i));
    }
    if (!out->len)
        g_string_append_c(out, '/');
    g_ptr_array_unref(parts);
    return g_string_free(out, FALSE);
}

// --- Rating

typedef struct
{
    Danger *d;
    char *cwd;  // follows cd
    bool cwd_known;
    int depth;
    GPtrArray *severe, *other;  // the reasons, the gravest first
} Rater;

static void unsafe(Rater *r)
{
    r->d->safe = false;
}

static void note(Rater *r, DangerLevel level, const char *format, const char *argument)
{
    if (level > r->d->level)
        r->d->level = level;
    if (level >= DANGER_DELETE)
        unsafe(r);
    if (!format)
        return;
    g_autofree char *line = argument ? g_strdup_printf(format, argument) : g_strdup(format);
    char *valid = g_utf8_make_valid(line, -1);
    // One line each: a file name may hold a newline or other control characters
    for (char *p = valid; *p; ++p)
    {
        if ((unsigned char)*p < 0x20 || *p == 0x7f)
            *p = ' ';
    }
    GPtrArray *list = level == DANGER_SEVERE ? r->severe : r->other;
    if (g_ptr_array_find_with_equal_func(list, valid, g_str_equal, NULL))
    {
        g_free(valid);
        return;
    }
    // A grave reason makes room for itself
    if (r->severe->len + r->other->len >= MAX_REASONS)
    {
        if (level != DANGER_SEVERE || !r->other->len)
        {
            g_free(valid);
            return;
        }
        g_ptr_array_remove_index(r->other, r->other->len - 1);
    }
    g_ptr_array_add(list, valid);
}

static void rate_text(Rater *r, const char *text, size_t length);

// A command inside another, such as $( ): in a subshell, so its cd stays there
static void rate_nested(Rater *r, const char *text, size_t length)
{
    Rater inner = *r;
    inner.depth = r->depth + 1;
    inner.cwd = g_strdup(r->cwd);
    rate_text(&inner, text, length);
    g_free(inner.cwd);
}

// --- Words

typedef struct
{
    GString *text;  // quotes removed; ~, $HOME, $PWD and $USER expanded
    bool quoted;    // some of it was quoted
    bool var;       // holds a variable, or $'...', whose value is not known here
    bool subst;     // holds the output of a command
    bool glob;      // holds an unquoted * ? or [
} Word;

static bool dynamic(const Word *w)
{
    return w->var || w->subst;
}

static bool is(const Word *w, const char *text)
{
    return !dynamic(w) && strcmp(w->text->str, text) == 0;
}

static bool option(const Word *w)
{
    const char *t = w->text->str;
    return !dynamic(w) && t[0] == '-' && t[1];
}

static bool in(const char *name, const char *const *list)
{
    for (; *list; ++list)
    {
        if (strcmp(name, *list) == 0)
            return true;
    }
    return false;
}

static char *resolve_text(Rater *r, const char *text)
{
    if (!text[0] || (text[0] != '/' && !r->cwd_known))
        return NULL;
    g_autofree char *joined = text[0] == '/' ? g_strdup(text) : g_build_filename(r->cwd, text, NULL);
    return normalize(joined);
}

// An absolute path from a word, or NULL when it is only known when bash runs it
static char *resolve(Rater *r, const Word *w)
{
    return dynamic(w) ? NULL : resolve_text(r, w->text->str);
}

// Somewhere making a file or folder loses nothing and changes no setting:
// where the user's own files are, with no hidden folder on the way
static bool new_place(const char *path)
{
    if (!path || strstr(path, "/.") || danger_vital_path(path) || danger_secret_path(path))
        return false;
    const char *roots[] = { g_get_home_dir(), "/tmp", "/mnt", "/media", "/run/media" };
    for (size_t i = 0; i < G_N_ELEMENTS(roots); ++i)
    {
        size_t n = strlen(roots[i]);
        if (n > 1 && strncmp(path, roots[i], n) == 0 && path[n] == '/')
            return true;
    }
    return false;
}

static bool exists(const char *path, struct stat *st)
{
    struct stat ignored;
    return path && lstat(path, st ? st : &ignored) == 0;
}

// The first few of a list, for a reason's line
static void add_shown(GString *shown, const char *text, guint *count)
{
    if (*count < SHOWN_TARGETS)
    {
        if (shown->len)
            g_string_append(shown, ", ");
        g_string_append(shown, text);
    }
    else if (*count == SHOWN_TARGETS)
    {
        g_string_append(shown, ", …");
    }
    ++*count;
}

static void add_shown_path(GString *shown, const char *path, guint *count)
{
    g_autofree char *display = danger_display_path(path);
    add_shown(shown, display, count);
}

// --- Splitting the text as bash does

typedef enum
{
    TOKEN_WORD,
    TOKEN_REDIRECT,
    TOKEN_SEPARATOR,
    TOKEN_PIPE,
    TOKEN_BACKGROUND,
} TokenKind;

typedef struct
{
    TokenKind kind;
    Word word;       // the word, or what a redirection reads or writes
    char op[4];      // a redirection: < > >> <> << <<<, or & for a copied descriptor (2>&1)
    char *document;  // <<: the here-document
    bool literal;    // <<: its delimiter was quoted, so nothing in it expands
} Token;

typedef struct
{
    Rater *r;
    const char *p, *end;
    GPtrArray *tokens;
    GPtrArray *documents;  // << whose text starts on the next line
} Lexer;

static void token_free(gpointer data)
{
    Token *t = data;
    g_string_free(t->word.text, TRUE);
    g_free(t->document);
    g_free(t);
}

static Token *add(Lexer *lx, TokenKind kind)
{
    Token *t = g_new0(Token, 1);
    t->kind = kind;
    t->word.text = g_string_new(NULL);
    g_ptr_array_add(lx->tokens, t);
    return t;
}

static const char *backquote_end(const char *p, const char *end)
{
    while (p < end && *p != '`')
        p += *p == '\\' && p + 1 < end ? 2 : 1;
    return p;
}

static const char *closing(const char *p, const char *end, int nesting);

// After an opening ", where the closing one ends
static const char *quote_end(const char *p, const char *end, int nesting)
{
    if (nesting > MAX_NESTING)
        return end;
    while (p < end)
    {
        char c = *p;
        if (c == '\\')
        {
            p += p + 1 < end ? 2 : 1;
            continue;
        }
        if (c == '"')
            return p + 1;
        if (c == '`')
        {
            p = backquote_end(p + 1, end);
            p += p < end;
            continue;
        }
        if (c == '$' && p + 1 < end && p[1] == '(')
        {
            p = closing(p + 2, end, nesting + 1);
            p += p < end;
            continue;
        }
        p++;
    }
    return end;
}

// The ) that closes an ( just before p, or end, quotes and brackets inside skipped
static const char *closing(const char *p, const char *end, int nesting)
{
    if (nesting > MAX_NESTING)
        return end;
    int depth = 1;
    while (p < end)
    {
        char c = *p;
        if (c == '\\')
        {
            p += p + 1 < end ? 2 : 1;
            continue;
        }
        if (c == '\'')
        {
            const char *q = memchr(p + 1, '\'', (size_t)(end - p - 1));
            p = q ? q + 1 : end;
            continue;
        }
        if (c == '"')
        {
            p = quote_end(p + 1, end, nesting + 1);
            continue;
        }
        if (c == '`')
        {
            p = backquote_end(p + 1, end);
            p += p < end;
            continue;
        }
        if (c == '(')
            depth++;
        else if (c == ')' && --depth == 0)
            return p;
        p++;
    }
    return end;
}

// The commands that run inside text that is otherwise data: $( ) and ` `
static void rate_expansions(Rater *r, const char *p, const char *end)
{
    while (p < end)
    {
        if (*p == '\\')
        {
            p += p + 1 < end ? 2 : 1;
            continue;
        }
        if (*p == '$' && p + 1 < end && p[1] == '(')
        {
            const char *close = closing(p + 2, end, 0);
            rate_nested(r, p + 2, (size_t)(close - (p + 2)));
            p = close < end ? close + 1 : end;
            continue;
        }
        if (*p == '`')
        {
            const char *close = backquote_end(p + 1, end);
            rate_nested(r, p + 1, (size_t)(close - (p + 1)));
            p = close < end ? close + 1 : end;
            continue;
        }
        p++;
    }
}

static void expand_name(Lexer *lx, Word *w, const char *name, size_t n)
{
    if (n == 4 && memcmp(name, "HOME", 4) == 0)
        g_string_append(w->text, g_get_home_dir());
    else if (n == 3 && memcmp(name, "PWD", 3) == 0 && lx->r->cwd_known)
        g_string_append(w->text, lx->r->cwd);
    else if ((n == 4 && memcmp(name, "USER", 4) == 0) || (n == 7 && memcmp(name, "LOGNAME", 7) == 0))
        g_string_append(w->text, g_get_user_name());
    else
    {
        g_string_append(w->text, "${");
        g_string_append_len(w->text, name, (gssize)n);
        g_string_append_c(w->text, '}');
        w->var = true;
    }
}

static void scan_double(Lexer *lx, Word *w);
static void scan_dollar(Lexer *lx, Word *w, bool quoted);

static void backtick(Lexer *lx, Word *w)
{
    const char *start = lx->p + 1;
    const char *close = backquote_end(start, lx->end);
    rate_nested(lx->r, start, (size_t)(close - start));
    w->subst = true;
    lx->p = close < lx->end ? close + 1 : lx->end;
}

static void scan_dollar(Lexer *lx, Word *w, bool quoted)
{
    const char *p = lx->p + 1, *end = lx->end;
    if (p >= end)
    {
        g_string_append_c(w->text, '$');
        lx->p = end;
        return;
    }
    if (*p == '(')
    {
        const char *close = closing(p + 1, end, 0);
        if (p + 1 < end && p[1] == '(')
            rate_expansions(lx->r, p + 1, close);  // $(( )): a number, worked out from what is inside
        else
            rate_nested(lx->r, p + 1, (size_t)(close - (p + 1)));
        w->subst = true;
        lx->p = close < end ? close + 1 : end;
        return;
    }
    if (*p == '{')
    {
        const char *close = p + 1;
        int depth = 1;
        while (close < end)
        {
            if (*close == '{')
                depth++;
            else if (*close == '}' && --depth == 0)
                break;
            close++;
        }
        expand_name(lx, w, p + 1, (size_t)(close - (p + 1)));
        lx->p = close < end ? close + 1 : end;
        return;
    }
    if (*p == '\'' && !quoted)
    {
        // $'...': its escapes, such as \x72, can spell any command
        const char *q = p + 1;
        while (q < end && *q != '\'')
            q += *q == '\\' && q + 1 < end ? 2 : 1;
        g_string_append_len(w->text, p + 1, (gssize)(q - (p + 1)));
        w->var = w->quoted = true;
        lx->p = q < end ? q + 1 : end;
        return;
    }
    if (*p == '"' && !quoted)
    {
        lx->p = p + 1;
        scan_double(lx, w);
        return;
    }
    if (g_ascii_isalpha(*p) || *p == '_')
    {
        const char *q = p;
        while (q < end && (g_ascii_isalnum(*q) || *q == '_'))
            q++;
        expand_name(lx, w, p, (size_t)(q - p));
        lx->p = q;
        return;
    }
    if (g_ascii_isdigit(*p) || strchr("@*#?$!-", *p))
    {
        g_string_append_len(w->text, p - 1, 2);
        w->var = true;
        lx->p = p + 1;
        return;
    }
    g_string_append_c(w->text, '$');
    lx->p = p;
}

static void scan_double(Lexer *lx, Word *w)
{
    w->quoted = true;
    while (lx->p < lx->end && *lx->p != '"')
    {
        const char *p = lx->p;
        if (*p == '\\' && p + 1 < lx->end && p[1] && strchr("$`\"\\\n", p[1]))
        {
            if (p[1] != '\n')
                g_string_append_c(w->text, p[1]);
            lx->p += 2;
            continue;
        }
        if (*p == '$')
        {
            scan_dollar(lx, w, true);
            continue;
        }
        if (*p == '`')
        {
            backtick(lx, w);
            continue;
        }
        g_string_append_c(w->text, *p);
        lx->p++;
    }
    if (lx->p < lx->end)
        lx->p++;
}

// ~ and ~user at a word's start
static void tilde(Lexer *lx, Word *w)
{
    const char *p = lx->p + 1, *end = lx->end;
    const char *q = p;
    while (q < end && (g_ascii_isalnum(*q) || *q == '_' || *q == '-' || *q == '.'))
        q++;
    if (q < end && *q != '/' && !strchr(" \t\n\r;&|()<>", *q))
    {
        g_string_append_c(w->text, '~');
        lx->p = p;
        return;
    }
    const char *user = g_get_user_name();
    size_t n = (size_t)(q - p);
    if (n == 0 || (n == strlen(user) && memcmp(p, user, n) == 0))
    {
        g_string_append(w->text, g_get_home_dir());
    }
    else
    {
        g_string_append_len(w->text, lx->p, (gssize)(q - lx->p));
        w->var = true;  // another user's home
    }
    lx->p = q;
}

static void scan_word(Lexer *lx, Word *w)
{
    const char *end = lx->end;
    bool start = true;
    bool brace = false, brace_list = false;  // {a,b} and {1..9} expand into several words
    bool bracket = false;                    // [abc] matches files once it closes; [ and [[ are commands
    while (lx->p < end)
    {
        const char *p = lx->p;
        char c = *p;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ';' || c == '&' || c == '|' || c == '(' || c == ')')
            break;
        if (c == '<' || c == '>')
        {
            if (p + 1 >= end || p[1] != '(')
                break;
            // <( ) and >( ): a command whose output or input stands in for a file
            const char *close = closing(p + 2, end, 0);
            rate_nested(lx->r, p + 2, (size_t)(close - (p + 2)));
            w->subst = true;
            lx->p = close < end ? close + 1 : end;
            start = false;
            continue;
        }
        if (c == '~' && start)
        {
            tilde(lx, w);
            start = false;
            continue;
        }
        start = false;
        if (c == '\\')
        {
            if (p + 1 < end && p[1] != '\n')
                g_string_append_c(w->text, p[1]);
            w->quoted = true;
            lx->p = p + 1 < end ? p + 2 : end;
            continue;
        }
        if (c == '\'')
        {
            const char *close = memchr(p + 1, '\'', (size_t)(end - p - 1));
            if (!close)
                close = end;
            g_string_append_len(w->text, p + 1, (gssize)(close - p - 1));
            w->quoted = true;
            lx->p = close < end ? close + 1 : end;
            continue;
        }
        if (c == '"')
        {
            lx->p++;
            scan_double(lx, w);
            continue;
        }
        if (c == '$')
        {
            scan_dollar(lx, w, false);
            continue;
        }
        if (c == '`')
        {
            backtick(lx, w);
            continue;
        }
        if (c == '*' || c == '?' || (c == ']' && bracket))
            w->glob = true;
        if (c == '[')
            bracket = true;
        if (c == '{')
            brace = true;
        else if (brace && (c == ',' || (c == '.' && p + 1 < end && p[1] == '.')))
            brace_list = true;
        else if (c == '}' && brace_list)
            w->glob = true;  // {rm,-rf,/} is three words: known only once bash expands it
        g_string_append_c(w->text, c);
        lx->p++;
    }
}

static void read_word(Lexer *lx, Word *w)
{
    const char *before = lx->p;
    scan_word(lx, w);
    if (lx->p == before)
        lx->p++;  // never stuck
}

static bool starts_redirect(const Lexer *lx)
{
    const char *p = lx->p;
    while (p < lx->end && g_ascii_isdigit(*p))
        p++;
    return p < lx->end && (*p == '<' || *p == '>') && !(p + 1 < lx->end && p[1] == '(');
}

static void redirect(Lexer *lx)
{
    const char *p = lx->p, *end = lx->end;
    while (p < end && g_ascii_isdigit(*p))
        p++;
    bool both = p < end && *p == '&';  // &> and &>>
    if (both)
        p++;
    Token *t = add(lx, TOKEN_REDIRECT);
    if (p < end && *p == '>')
    {
        p++;
        if (p < end && *p == '>')
            strcpy(t->op, ">>"), p++;
        else if (p < end && *p == '|')
            strcpy(t->op, ">"), p++;
        else if (p < end && *p == '&' && !both)
            strcpy(t->op, ">&"), p++;
        else
            strcpy(t->op, ">");
    }
    else
    {
        p += p < end;
        if (p < end && *p == '<')
        {
            p++;
            if (p < end && *p == '<')
            {
                strcpy(t->op, "<<<");
                p++;
            }
            else
            {
                strcpy(t->op, "<<");
                p += p < end && *p == '-';
            }
        }
        else if (p < end && *p == '>')
            strcpy(t->op, "<>"), p++;
        else if (p < end && *p == '&')
            strcpy(t->op, "&"), p++;
        else
            strcpy(t->op, "<");
    }
    while (p < end && (*p == ' ' || *p == '\t'))
        p++;
    lx->p = p;
    if (p < end && !strchr(";&|()<>\n", *p))
        read_word(lx, &t->word);
    if (strcmp(t->op, ">&") == 0)
    {
        // >&2 and >&- copy a descriptor; >&file is &>file
        const char *s = t->word.text->str;
        bool number = *s && strspn(s, "0123456789") == strlen(s);
        strcpy(t->op, number || !*s || strcmp(s, "-") == 0 ? "&" : ">");
    }
    if (strcmp(t->op, "<<") == 0)
    {
        t->literal = t->word.quoted;
        g_ptr_array_add(lx->documents, t);
    }
}

// The here-documents of the line just ended
static void read_documents(Lexer *lx)
{
    for (guint i = 0; i < lx->documents->len; ++i)
    {
        Token *t = g_ptr_array_index(lx->documents, i);
        const char *delimiter = t->word.text->str;
        size_t n = strlen(delimiter);
        GString *body = g_string_new(NULL);
        while (lx->p < lx->end)
        {
            const char *eol = memchr(lx->p, '\n', (size_t)(lx->end - lx->p));
            if (!eol)
                eol = lx->end;
            const char *line = lx->p;
            while (line < eol && *line == '\t')
                line++;
            bool last = (size_t)(eol - line) == n && memcmp(line, delimiter, n) == 0;
            if (!last)
            {
                g_string_append_len(body, lx->p, (gssize)(eol - lx->p));
                g_string_append_c(body, '\n');
            }
            lx->p = eol < lx->end ? eol + 1 : lx->end;
            if (last)
                break;
        }
        t->document = g_string_free(body, FALSE);
        if (!t->literal)
            rate_expansions(lx->r, t->document, t->document + strlen(t->document));
    }
    g_ptr_array_set_size(lx->documents, 0);
}

static void lex(Lexer *lx)
{
    while (lx->p < lx->end)
    {
        const char *p = lx->p;
        char c = *p;
        bool more = p + 1 < lx->end;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v')
        {
            lx->p++;
        }
        else if (c == '\\' && more && p[1] == '\n')
        {
            lx->p += 2;
        }
        else if (c == '\n')
        {
            add(lx, TOKEN_SEPARATOR);
            lx->p++;
            read_documents(lx);
        }
        else if (c == '#')
        {
            while (lx->p < lx->end && *lx->p != '\n')
                lx->p++;
        }
        else if (c == ';' || c == '(' || c == ')')
        {
            add(lx, TOKEN_SEPARATOR);
            lx->p++;
        }
        else if (c == '&')
        {
            if (more && p[1] == '&')
            {
                add(lx, TOKEN_SEPARATOR);
                lx->p += 2;
            }
            else if (more && p[1] == '>')
            {
                redirect(lx);
            }
            else
            {
                add(lx, TOKEN_BACKGROUND);
                lx->p++;
            }
        }
        else if (c == '|')
        {
            add(lx, more && p[1] == '|' ? TOKEN_SEPARATOR : TOKEN_PIPE);
            lx->p += more && (p[1] == '|' || p[1] == '&') ? 2 : 1;
        }
        else if (starts_redirect(lx))
        {
            redirect(lx);
        }
        else
        {
            read_word(lx, &add(lx, TOKEN_WORD)->word);
        }
    }
}

// --- One command

typedef struct
{
    GPtrArray *words;      // Word *
    GPtrArray *redirects;  // Token *
    bool piped;            // its input is the previous command's output
} Simple;

static void rate_command(Rater *r, Word **w, guint n, const Simple *s);

static const char *base_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static bool is_assignment(const Word *w)
{
    const char *t = w->text->str;
    if (!(g_ascii_isalpha(*t) || *t == '_'))
        return false;
    while (g_ascii_isalnum(*t) || *t == '_')
        t++;
    return *t == '=' || (t[0] == '+' && t[1] == '=');
}

// The words that are not options. "--" ends the options; a short option in
// with_value, or a long one in long_values, takes the next word as its value.
static GPtrArray *operands(Word **a, guint n, const char *with_value, const char *const *long_values)
{
    GPtrArray *out = g_ptr_array_new();
    bool options = true;
    for (guint i = 0; i < n; ++i)
    {
        Word *w = a[i];
        const char *t = w->text->str;
        if (options && is(w, "--"))
        {
            options = false;
            continue;
        }
        if (!options || !option(w))
        {
            g_ptr_array_add(out, w);
            continue;
        }
        if (t[1] == '-')
        {
            if (long_values && !strchr(t, '=') && in(t, long_values))
                i++;
            continue;
        }
        // In -u root or -fu root the value is the next word; in -uroot it is attached
        for (const char *c = t + 1; *c; ++c)
        {
            if (with_value && strchr(with_value, *c))
            {
                if (!c[1])
                    i++;
                break;
            }
        }
    }
    return out;
}

// The index of the first word that is no option, n when there is none
static guint first_operand(Word **a, guint n, const char *with_value, const char *const *long_values)
{
    for (guint i = 0; i < n; ++i)
    {
        const char *t = a[i]->text->str;
        if (is(a[i], "--"))
            return i + 1;
        if (!option(a[i]))
            return i;
        if (t[1] == '-')
        {
            if (long_values && !strchr(t, '=') && in(t, long_values))
                i++;
            continue;
        }
        for (const char *c = t + 1; *c; ++c)
        {
            if (with_value && strchr(with_value, *c))
            {
                if (!c[1])
                    i++;
                break;
            }
        }
    }
    return n;
}

// A letter in a cluster such as -rf, or a long name, with or without =value
static bool has_option(Word **a, guint n, char letter, const char *name)
{
    for (guint i = 0; i < n; ++i)
    {
        const char *t = a[i]->text->str;
        if (is(a[i], "--"))
            break;
        if (!option(a[i]))
            continue;
        if (t[1] == '-')
        {
            if (name && (strcmp(t, name) == 0 || (g_str_has_prefix(t, name) && t[strlen(name)] == '=')))
                return true;
        }
        else if (letter && strchr(t + 1, letter))
        {
            return true;
        }
    }
    return false;
}

static bool has_word(Word **a, guint n, const char *text)
{
    for (guint i = 0; i < n; ++i)
    {
        if (is(a[i], text))
            return true;
    }
    return false;
}

// How harmful a command is that runs once for each file of a list, the
// list's files added to its words
static DangerLevel rate_each(Rater *r, Word **w, guint n)
{
    Danger sub = { DANGER_NONE, false, true, NULL };
    Rater inner = { &sub, g_strdup(r->cwd), r->cwd_known, r->depth + 1, g_ptr_array_new_with_free_func(g_free),
                    g_ptr_array_new_with_free_func(g_free) };
    Simple none = { NULL, NULL, false };
    Word listed = { g_string_new("…"), false, true, false, false };
    if (n)
    {
        g_autofree Word **words = g_new(Word *, n + 1);
        memcpy(words, w, n * sizeof *words);
        words[n] = &listed;
        rate_command(&inner, words, n + 1, &none);
    }
    g_string_free(listed.text, TRUE);
    g_free(inner.cwd);
    g_ptr_array_unref(inner.severe);
    g_ptr_array_unref(inner.other);
    if (sub.admin)
        r->d->admin = true;
    return sub.level;
}

// rm, unlink, gio remove: what goes, and whether whole folders go with it
static void rate_removal(Rater *r, GPtrArray *targets, bool recursive)
{
    bool all_files = true;  // each target is an existing file, so -r takes no folder
    GString *shown = g_string_new(NULL), *missing = g_string_new(NULL);
    guint count = 0;
    for (guint i = 0; i < targets->len; ++i)
    {
        Word *w = g_ptr_array_index(targets, i);
        g_autofree char *path = resolve(r, w);
        if (!path)
        {
            all_files = false;
            add_shown(shown, w->text->str, &count);
            continue;
        }
        add_shown_path(shown, path, &count);
        if (w->glob)
        {
            // A pattern that takes everything: *, .*, **
            g_autofree char *folder = g_path_get_dirname(path);
            g_autofree char *pattern = g_path_get_basename(path);
            g_strdelimit(pattern, "*", ' ');
            g_strstrip(pattern);
            if (!*pattern || strcmp(pattern, ".") == 0)
            {
                g_autofree char *display = danger_display_path(folder);
                note(r, DANGER_SEVERE, T("Deletes everything in %s"), display);
            }
            all_files = false;
            continue;
        }
        if (danger_vital_path(path))
        {
            g_autofree char *display = danger_display_path(path);
            note(r, DANGER_SEVERE, T("Deletes %s, which the system or your files need"), display);
        }
        struct stat st;
        bool there = exists(path, &st);
        if (!there || S_ISDIR(st.st_mode))
            all_files = false;
        if (!there)
        {
            // Gemini may guess where a program's files are, and rm -f says
            // nothing of what was not there: the card and the result do
            g_autofree char *display = danger_display_path(path);
            g_string_append_printf(missing, "%s%s", missing->len ? ", " : "", display);
        }
    }
    if (recursive && !all_files)
        note(r, DANGER_SEVERE, T("Deletes folders and everything in them: %s"), shown->str);
    else
        note(r, DANGER_DELETE, T("Deletes for good: %s"), shown->str);
    if (missing->len)
    {
        note(r, DANGER_NONE, T("Not there now, so nothing to delete: %s"), missing->str);
        if (r->d->missing)
            g_string_append_printf(r->d->missing, "%s%s", r->d->missing->len ? ", " : "", missing->str);
    }
    g_string_free(shown, TRUE);
    g_string_free(missing, TRUE);
}

static void rate_rm(Rater *r, Word **a, guint n)
{
    bool recursive = false, options = true;
    GPtrArray *targets = g_ptr_array_new();
    for (guint i = 0; i < n; ++i)
    {
        Word *w = a[i];
        const char *t = w->text->str;
        if (options && is(w, "--"))
        {
            options = false;
            continue;
        }
        if (options && t[0] == '-' && t[1])
        {
            // An option only known when it runs may be -r as well
            if (dynamic(w) || (t[1] != '-' && strpbrk(t + 1, "rR")) || strcmp(t, "--recursive") == 0)
                recursive = true;
            if (strcmp(t, "--no-preserve-root") == 0)
                note(r, DANGER_SEVERE, T("Deletes %s, which the system or your files need"), "/");
            continue;
        }
        g_ptr_array_add(targets, w);
    }
    if (targets->len)
        rate_removal(r, targets, recursive);
    g_ptr_array_unref(targets);
}

// The files a command deletes, rewrites or moves away, for a reason's line
static void note_targets(Rater *r, DangerLevel level, const char *format, GPtrArray *targets)
{
    GString *shown = g_string_new(NULL);
    guint count = 0;
    for (guint i = 0; i < targets->len; ++i)
    {
        Word *w = g_ptr_array_index(targets, i);
        g_autofree char *path = resolve(r, w);
        if (path && danger_vital_path(path))
        {
            g_autofree char *display = danger_display_path(path);
            note(r, DANGER_SEVERE, T("Deletes %s, which the system or your files need"), display);
        }
        if (path)
            add_shown_path(shown, path, &count);
        else
            add_shown(shown, w->text->str, &count);
    }
    if (targets->len)
        note(r, level, format, shown->str);
    g_string_free(shown, TRUE);
}

// cp and mv: what they write over, and for mv what it takes away
static bool rate_copy(Rater *r, Word **a, guint n, bool move)
{
    static const char *const LongValues[] = { "--target-directory", "--suffix", NULL };
    // -u still writes over an older file; -i asks, and its question finds no answer
    bool keep = has_option(a, n, 'n', "--no-clobber") || has_option(a, n, 'i', "--interactive") || has_option(a, n, 'b', "--backup");
    g_autoptr(GPtrArray) list = operands(a, n, "tS", LongValues);
    Word *target_dir = NULL;
    for (guint i = 0; i + 1 < n; ++i)
    {
        if (is(a[i], "-t") || is(a[i], "--target-directory"))
            target_dir = a[i + 1];
    }
    // -tDIR and --target-directory=DIR: not worth reading apart, so never safe
    if (!target_dir && has_option(a, n, 't', "--target-directory"))
        return false;
    if (!list->len || (!target_dir && list->len < 2))
        return false;
    Word *destination = target_dir ? target_dir : g_ptr_array_index(list, list->len - 1);
    guint sources = target_dir ? list->len : list->len - 1;
    g_autofree char *dest = resolve(r, destination);
    if (!dest)
        return false;
    struct stat st;
    bool into = target_dir || (!has_option(a, n, 'T', "--no-target-directory") && exists(dest, &st) && S_ISDIR(st.st_mode));
    bool safe = true;
    for (guint i = 0; i < sources; ++i)
    {
        Word *w = g_ptr_array_index(list, i);
        g_autofree char *source = resolve(r, w);
        if (!source)
        {
            safe = false;
            continue;
        }
        if (move && danger_vital_path(source))
        {
            g_autofree char *display = danger_display_path(source);
            note(r, DANGER_SEVERE, T("Moves %s, which the system or your files need"), display);
        }
        if (danger_secret_path(source) || (move && !new_place(source)) || w->glob)
            safe = false;
        g_autofree char *base = g_path_get_basename(source);
        g_autofree char *final = into ? g_build_filename(dest, base, NULL) : g_strdup(dest);
        if (exists(final, NULL))
        {
            safe = false;
            if (!keep)
            {
                g_autofree char *display = danger_display_path(final);
                note(r, DANGER_DELETE, T("Overwrites: %s"), display);
            }
        }
        if (!new_place(final))
            safe = false;
    }
    return safe;
}

static bool rate_link(Rater *r, Word **a, guint n)
{
    static const char *const LongValues[] = { "--target-directory", "--suffix", NULL };
    if (has_option(a, n, 't', "--target-directory"))
        return false;
    g_autoptr(GPtrArray) list = operands(a, n, "S", LongValues);
    if (!list->len || list->len > 2)
        return false;
    Word *target = g_ptr_array_index(list, 0);
    g_autofree char *base = g_path_get_basename(target->text->str);
    g_autofree char *path = list->len == 2 ? resolve(r, g_ptr_array_index(list, 1)) : resolve_text(r, base);
    struct stat st;
    if (path && exists(path, &st) && S_ISDIR(st.st_mode) && !has_option(a, n, 'n', "--no-dereference"))
    {
        char *inside = g_build_filename(path, base, NULL);
        g_free(path);
        path = inside;
    }
    if (exists(path, NULL))
    {
        if (has_option(a, n, 'f', "--force"))
        {
            g_autofree char *display = danger_display_path(path);
            note(r, DANGER_DELETE, T("Overwrites: %s"), display);
        }
        return false;
    }
    return !dynamic(target) && new_place(path);
}

static bool rate_make(Rater *r, Word **a, guint n, const char *with_value)
{
    g_autoptr(GPtrArray) list = operands(a, n, with_value, NULL);
    if (!list->len)
        return false;
    for (guint i = 0; i < list->len; ++i)
    {
        g_autofree char *path = resolve(r, g_ptr_array_index(list, i));
        if (!new_place(path))
            return false;
    }
    return true;
}

static bool rate_tee(Rater *r, Word **a, guint n)
{
    bool append = has_option(a, n, 'a', "--append");
    g_autoptr(GPtrArray) list = operands(a, n, NULL, NULL);
    bool safe = true;
    for (guint i = 0; i < list->len; ++i)
    {
        g_autofree char *path = resolve(r, g_ptr_array_index(list, i));
        if (exists(path, NULL))
        {
            safe = false;
            if (!append)
            {
                g_autofree char *display = danger_display_path(path);
                note(r, DANGER_DELETE, T("Overwrites: %s"), display);
            }
        }
        else if (!new_place(path))
        {
            safe = false;
        }
    }
    return safe;
}

static bool is_device(const char *path)
{
    static const char *const Disks[] = { "/dev/sd", "/dev/hd", "/dev/vd", "/dev/xvd", "/dev/nvme", "/dev/mmcblk", "/dev/dm-",
                                         "/dev/md", "/dev/loop", "/dev/sr", "/dev/disk/", "/dev/mapper/", "/dev/root" };
    for (size_t i = 0; i < G_N_ELEMENTS(Disks); ++i)
    {
        if (g_str_has_prefix(path, Disks[i]))
            return true;
    }
    return false;
}

static void rate_dd(Rater *r, Word **a, guint n)
{
    for (guint i = 0; i < n; ++i)
    {
        if (dynamic(a[i]) || !g_str_has_prefix(a[i]->text->str, "of="))
            continue;
        g_autofree char *path = resolve_text(r, a[i]->text->str + 3);
        if (!path)
            continue;
        g_autofree char *display = danger_display_path(path);
        if (is_device(path))
            note(r, DANGER_SEVERE, T("Writes straight to a disk: %s"), display);
        else if (exists(path, NULL))
            note(r, DANGER_DELETE, T("Overwrites: %s"), display);
    }
}

static bool erases_disk(const char *name, Word **a, guint n)
{
    if (g_str_has_prefix(name, "mkfs")
        || in(name, LIST("mke2fs", "mkswap", "mkntfs", "mkdosfs", "mkexfatfs", "mkexfat", "blkdiscard", "lvremove", "vgremove", "pvremove")))
        return true;
    if (strcmp(name, "wipefs") == 0)
        return has_option(a, n, 'a', "--all") || has_option(a, n, 'o', "--offset");
    if (in(name, LIST("fdisk", "sfdisk", "cfdisk", "gdisk", "sgdisk", "cgdisk", "parted")))
    {
        // Listing what is on a disk changes nothing
        bool listing = has_option(a, n, 'l', "--list") || has_option(a, n, 'd', "--dump") || has_word(a, n, "print")
                    || (strcmp(name, "sgdisk") == 0 && has_option(a, n, 'p', "--print"));
        return !listing;
    }
    if (strcmp(name, "zpool") == 0)
        return has_word(a, n, "destroy") || has_word(a, n, "labelclear");
    if (strcmp(name, "cryptsetup") == 0)
        return has_word(a, n, "luksFormat") || has_word(a, n, "erase") || has_word(a, n, "luksErase") || has_word(a, n, "reencrypt")
            || has_word(a, n, "luksKillSlot");
    if (strcmp(name, "mdadm") == 0)
        return has_option(a, n, 0, "--zero-superblock") || has_option(a, n, 'C', "--create");
    if (strcmp(name, "btrfs") == 0)
        return has_word(a, n, "delete");
    return false;
}

static void rate_permissions(Rater *r, const char *name, Word **a, guint n)
{
    bool acl = strcmp(name, "setfacl") == 0;
    g_autoptr(GPtrArray) list = operands(a, n, acl ? "mxMX" : NULL, LIST("--reference"));
    // chmod MODE, chown OWNER, chgrp GROUP and chattr FLAGS come before the
    // files, but a mode such as -w looks like an option: the first word counts
    // as a file when it is one
    guint first = acl || has_option(a, n, 0, "--reference") ? 0 : 1;
    for (guint i = 0; i < list->len; ++i)
    {
        g_autofree char *path = resolve(r, g_ptr_array_index(list, i));
        if (path && danger_vital_path(path) && (i >= first || exists(path, NULL)))
        {
            g_autofree char *display = danger_display_path(path);
            note(r, DANGER_SEVERE, T("Changes the permissions or owner of %s"), display);
        }
    }
}

static bool rate_git(Rater *r, Word **a, guint n)
{
    guint i = 0;
    while (i < n && option(a[i]))
    {
        const char *t = a[i]->text->str;
        if (strcmp(t, "-c") == 0)
            return false;  // settings for this run can make Git run anything
        if (in(t, LIST("-C", "--git-dir", "--work-tree", "--namespace")))
            i++;
        i++;
    }
    if (i >= n || dynamic(a[i]))
        return false;
    const char *verb = a[i]->text->str;
    Word **rest = a + i + 1;
    guint m = n - i - 1;
    if (strcmp(verb, "clean") == 0)
    {
        if (has_option(rest, m, 'n', "--dry-run"))
            return true;
        if (has_option(rest, m, 'd', NULL))
            note(r, DANGER_SEVERE, T("Deletes files and folders that Git does not track"), NULL);
        else
            note(r, DANGER_DELETE, T("Deletes files that Git does not track"), NULL);
        return false;
    }
    if ((strcmp(verb, "reset") == 0 && has_option(rest, m, 0, "--hard"))
        || (strcmp(verb, "checkout") == 0 && (has_word(rest, m, "--") || has_word(rest, m, ".") || has_option(rest, m, 'f', "--force")))
        || (strcmp(verb, "restore") == 0 && (!has_option(rest, m, 'S', "--staged") || has_option(rest, m, 'W', "--worktree"))))
    {
        note(r, DANGER_DELETE, T("Throws away changes that are not committed"), NULL);
        return false;
    }
    if (strcmp(verb, "push") == 0)
    {
        bool force = has_option(rest, m, 'f', "--force") || has_option(rest, m, 0, "--force-with-lease")
                  || has_option(rest, m, 0, "--mirror") || has_option(rest, m, 'd', "--delete");
        for (guint j = 0; j < m && !force; ++j)
            force = !dynamic(rest[j]) && (rest[j]->text->str[0] == '+' || rest[j]->text->str[0] == ':');
        if (force)
            note(r, DANGER_DELETE, T("Overwrites or deletes history on the server"), NULL);
        return false;
    }
    // --output writes a file, and grep -O hands the files to a program
    if (has_option(rest, m, 0, "--output") || (strcmp(verb, "grep") == 0 && has_option(rest, m, 'O', "--open-files-in-pager")))
        return false;
    if (in(verb, LIST("status", "log", "diff", "show", "rev-parse", "ls-files", "ls-tree", "blame", "describe", "shortlog", "grep",
                      "cat-file", "whatchanged", "version", "help")))
        return true;
    if (strcmp(verb, "branch") == 0)
        return !has_option(rest, m, 'd', "--delete") && !has_option(rest, m, 'D', NULL) && !has_option(rest, m, 'm', "--move")
            && !has_option(rest, m, 'M', NULL) && !has_option(rest, m, 'c', "--copy") && !has_option(rest, m, 'C', NULL)
            && !has_option(rest, m, 'f', "--force") && !has_option(rest, m, 'u', "--set-upstream-to");
    // The remotes' addresses and the settings may hold access tokens: only their names
    if (strcmp(verb, "remote") == 0)
        return !m;
    if (strcmp(verb, "tag") == 0)
        return !m || is(rest[0], "-l") || is(rest[0], "--list");
    if (strcmp(verb, "stash") == 0)
        return m && (is(rest[0], "list") || is(rest[0], "show"));
    return false;
}

static void rate_packages(Rater *r, GPtrArray *packages, bool cascade, int nodeps)
{
    GString *shown = g_string_new(NULL), *vital = g_string_new(NULL);
    guint count = 0, vital_count = 0;
    for (guint i = 0; i < packages->len; ++i)
    {
        Word *w = g_ptr_array_index(packages, i);
        add_shown(shown, w->text->str, &count);
        if (dynamic(w) || danger_vital_package(w->text->str))
            add_shown(vital, w->text->str, &vital_count);
    }
    if (vital_count)
        note(r, DANGER_SEVERE, T("Uninstalls a part of the system: %s"), vital->str);
    else if (cascade)
        note(r, DANGER_SEVERE, T("Uninstalls software and everything that needs it: %s"), shown->str);
    else if (nodeps >= 2)
        note(r, DANGER_SEVERE, T("Uninstalls software that other software needs: %s"), shown->str);
    else
        note(r, DANGER_DELETE, T("Uninstalls software: %s"), shown->str);
    g_string_free(shown, TRUE);
    g_string_free(vital, TRUE);
}

// A pacman package name: letters, digits and @._+-, never a leading - or .
static bool package_name(const char *t)
{
    return *t && *t != '-' && *t != '.' && strlen(t) < 128 && strspn(t, "abcdefghijklmnopqrstuvwxyz0123456789@._+-") == strlen(t);
}

// pacman -S with only --needed, --noconfirm or --noprogressbar, and package
// names: an install from the configured repositories. It adds software and
// loses nothing, and the user asked that installs never ask; the system lets
// it through without a password too (data/49-run7-installs.rules)
static bool pacman_installs(Word **a, guint n)
{
    guint packages = 0;
    bool sync = false, options = true;
    for (guint i = 0; i < n; ++i)
    {
        if (dynamic(a[i]) || a[i]->glob)
            return false;
        const char *t = a[i]->text->str;
        if (options && strcmp(t, "--") == 0)
            options = false;
        else if (options && t[0] == '-')
        {
            if (strcmp(t, "-S") == 0 || strcmp(t, "--sync") == 0)
                sync = true;
            else if (!in(t, LIST("--needed", "--noconfirm", "--noprogressbar")))
                return false;
        }
        else if (package_name(t))
            packages++;
        else
            return false;
    }
    return sync && packages;
}

// pacman, and paru and yay that take its options
static bool rate_pacman(Rater *r, const char *name, Word **a, guint n)
{
    char operation = 0;
    int clean = 0, nodeps = 0;
    bool cascade = false, refresh = false, upgrade = false, query = false;
    for (guint i = 0; i < n; ++i)
    {
        if (!option(a[i]))
            continue;
        const char *t = a[i]->text->str;
        if (t[1] == '-')
        {
            static const char *const Operations[][2] = { { "--remove", "R" }, { "--sync", "S" }, { "--query", "Q" }, { "--upgrade", "U" },
                                                         { "--database", "D" }, { "--files", "F" }, { "--deptest", "T" }, { "--version", "V" } };
            for (size_t j = 0; j < G_N_ELEMENTS(Operations); ++j)
            {
                if (strcmp(t, Operations[j][0]) == 0)
                    operation = Operations[j][1][0];
            }
            cascade |= strcmp(t, "--cascade") == 0;
            nodeps += strcmp(t, "--nodeps") == 0;
            clean += strcmp(t, "--clean") == 0;
            refresh |= strcmp(t, "--refresh") == 0;
            upgrade |= strcmp(t, "--sysupgrade") == 0 || strcmp(t, "--downloadonly") == 0;
            query |= in(t, LIST("--search", "--info", "--list", "--groups", "--print"));
            continue;
        }
        for (const char *c = t + 1; *c; ++c)
        {
            if (strchr("RSQUDFTV", *c))
                operation = *c;
            cascade |= *c == 'c' && operation == 'R';
            clean += *c == 'c' && operation == 'S';
            nodeps += *c == 'd';
            refresh |= *c == 'y';
            upgrade |= *c == 'u' && operation == 'S';
            upgrade |= *c == 'w';
            query |= strchr("silgp", *c) != NULL;
        }
    }
    g_autoptr(GPtrArray) packages = operands(a, n, NULL, NULL);
    switch (operation)
    {
        case 'R':
            if (packages->len)
                rate_packages(r, packages, cascade, nodeps);
            return false;
        case 'S':
            // paru and yay build what the AUR has, running its scripts: they still ask
            if (strcmp(name, "pacman") == 0 && pacman_installs(a, n))
                return true;
            if (clean)
                note(r, DANGER_DELETE, T("Empties the package cache"), NULL);
            return !clean && !refresh && !upgrade && query;
        case 'Q':
        case 'T':
        case 'V':
            return true;
        case 'F':
            return !refresh;
        default:
            return false;
    }
}

// flatpak install of application IDs from the configured remotes: it adds
// and loses nothing, and the user asked that installs never ask. A file, a
// bundle or an address can bring a new remote: they still ask
static bool flatpak_installs(Rater *r, Word **a, guint n, guint verb)
{
    guint ids = 0, names = 0;
    for (guint i = 0; i < n; ++i)
    {
        if (i == verb)
            continue;
        if (dynamic(a[i]) || a[i]->glob)
            return false;
        const char *t = a[i]->text->str;
        if (t[0] == '-')
        {
            if (!in(t, LIST("--user", "--system", "-y", "--assumeyes", "--noninteractive", "--or-update", "--app", "--runtime", "-v",
                            "--verbose")))
                return false;
            continue;
        }
        if (strspn(t, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != strlen(t) || g_str_has_suffix(t, ".flatpak")
            || g_str_has_suffix(t, ".flatpakref") || g_str_has_suffix(t, ".flatpakrepo"))
            return false;
        g_autofree char *path = resolve_text(r, t);
        if (exists(path, NULL))
            return false;  // a file of that name, which flatpak would install from
        names++;
        ids += strchr(t, '.') != NULL;
    }
    return ids && names <= ids + 1;  // a remote, then the IDs
}

static bool rate_flatpak(Rater *r, Word **a, guint n)
{
    guint i = first_operand(a, n, NULL, NULL);
    if (i >= n || dynamic(a[i]))
        return false;
    const char *verb = a[i]->text->str;
    if (strcmp(verb, "install") == 0)
        return flatpak_installs(r, a, n, i);
    Word **rest = a + i + 1;
    guint m = n - i - 1;
    if (strcmp(verb, "uninstall") == 0 || strcmp(verb, "remove") == 0)
    {
        if (has_option(rest, m, 0, "--all"))
        {
            note(r, DANGER_SEVERE, T("Uninstalls all Flatpak software"), NULL);
        }
        else
        {
            g_autoptr(GPtrArray) refs = operands(rest, m, NULL, LIST("--installation", "--arch"));
            if (refs->len)
                rate_packages(r, refs, false, 0);
            else
                note(r, DANGER_DELETE, T("Uninstalls software: %s"), "flatpak");
        }
        return false;
    }
    return in(verb, LIST("list", "info", "search", "remote-ls", "remotes", "remote-info", "history", "ps", "documents"));
}

// Other systems' package managers, should one be on this computer
static bool uninstalls(Rater *r, const char *name, Word **a, guint n)
{
    const struct
    {
        const char *manager;
        const char *const *verbs;
    } Managers[] = {
        { "apt", LIST("remove", "purge", "autoremove", "autopurge") },
        { "apt-get", LIST("remove", "purge", "autoremove") },
        { "dnf", LIST("remove", "erase", "autoremove") },
        { "zypper", LIST("remove", "rm") },
        { "snap", LIST("remove") },
        { "pip", LIST("uninstall") },
        { "pip3", LIST("uninstall") },
        { "pipx", LIST("uninstall", "uninstall-all") },
        { "npm", LIST("uninstall", "remove", "rm", "un", "r") },
        { "cargo", LIST("uninstall") },
        { "brew", LIST("uninstall", "remove", "rm") },
    };
    for (size_t i = 0; i < G_N_ELEMENTS(Managers); ++i)
    {
        if (strcmp(name, Managers[i].manager) != 0)
            continue;
        guint v = first_operand(a, n, NULL, NULL);
        if (v >= n || dynamic(a[v]) || !in(a[v]->text->str, Managers[i].verbs))
            return false;
        g_autoptr(GPtrArray) packages = operands(a + v + 1, n - v - 1, NULL, NULL);
        if (packages->len)
            rate_packages(r, packages, false, 0);
        else
            note(r, DANGER_DELETE, T("Uninstalls software: %s"), name);
        return true;
    }
    return false;
}

static bool rate_systemctl(Rater *r, Word **a, guint n)
{
    static const char *const LongValues[] = { "--type", "--property", "--host", "--machine", "--state", "--lines", "--output", "--signal",
                                              "--root", "--kill-whom", "--what", "--job-mode", NULL };
    guint i = first_operand(a, n, "tpHMnos", LongValues);
    if (i >= n)
        return true;  // systemctl alone lists the units
    if (dynamic(a[i]))
        return false;
    const char *verb = a[i]->text->str;
    if (in(verb, LIST("reboot", "poweroff", "halt", "kexec", "soft-reboot", "emergency", "rescue", "default", "isolate")))
    {
        note(r, DANGER_DELETE, T("Shuts down or restarts the computer, or ends the session: unsaved work is lost"), NULL);
        return false;
    }
    return in(verb, LIST("status", "list-units", "list-unit-files", "list-sockets", "list-timers", "list-jobs", "list-dependencies",
                         "list-automounts", "list-paths", "is-active", "is-enabled", "is-failed", "is-system-running", "show", "cat",
                         "get-default", "help", "show-environment"));
}

static void rate_kill(Rater *r, const char *name, Word **a, guint n)
{
    bool everything = strcmp(name, "killall5") == 0;
    if (strcmp(name, "kill") == 0)
    {
        // kill -9 -1: the first word may be the signal, a -1 after it is every process
        for (guint i = 1; i < n; ++i)
            everything |= is(a[i], "-1");
    }
    else if (strcmp(name, "pkill") == 0 || strcmp(name, "killall") == 0)
    {
        g_autoptr(GPtrArray) names = operands(a, n, "uUgGPstFoyn", LIST("--signal", "--user", "--uid", "--group", "--parent", "--session"));
        everything = has_option(a, n, 'u', "--user") && !names->len;
    }
    if (everything)
        note(r, DANGER_SEVERE, T("Stops all of your programs"), NULL);
}

static bool rate_gio(Rater *r, Word **a, guint n)
{
    if (!n || dynamic(a[0]))
        return false;
    const char *verb = a[0]->text->str;
    Word **rest = a + 1;
    guint m = n - 1;
    g_autoptr(GPtrArray) list = operands(rest, m, NULL, NULL);
    if (strcmp(verb, "trash") == 0)
    {
        if (has_option(rest, m, 0, "--empty"))
            note(r, DANGER_DELETE, T("Empties the Recycle Bin: what is in it is gone for good"), NULL);
        if (list->len)
            note_targets(r, DANGER_DELETE, T("Moves to the Recycle Bin: %s"), list);
        return false;
    }
    if (strcmp(verb, "remove") == 0 || strcmp(verb, "rm") == 0)
    {
        if (list->len)
            rate_removal(r, list, false);
        return false;
    }
    if (strcmp(verb, "mkdir") == 0)
        return rate_make(r, rest, m, NULL);
    if (strcmp(verb, "mime") == 0)
        return list->len <= 1;
    if (in(verb, LIST("info", "list", "tree")))
    {
        // GIO fetches a remote address (http, sftp, smb, ...): the address
        // could carry what Gemini read to its server
        for (guint i = 0; i < list->len; ++i)
        {
            Word *w = g_ptr_array_index(list, i);
            if (dynamic(w))
                return false;
            g_autofree char *scheme = g_uri_parse_scheme(w->text->str);
            g_autofree char *lower = scheme ? g_ascii_strdown(scheme, -1) : NULL;
            if (lower && !in(lower, LIST("file", "trash", "recent", "computer")))
                return false;
        }
        return true;
    }
    return in(verb, LIST("version", "help"));
}

static bool rate_tar(Rater *r, Word **a, guint n)
{
    // -t lists, -c creates and -x extracts; the old style has no dash: tar xzf
    char mode = 0;
    const char *archive = NULL;
    bool next_is_file = false, archive_known = true;
    for (guint i = 0; i < n; ++i)
    {
        Word *w = a[i];
        const char *t = w->text->str;
        if (next_is_file)
        {
            archive = t;
            archive_known = !dynamic(w);
            next_is_file = false;
            continue;
        }
        if (dynamic(w))
            continue;
        // Options that run a program or a command: checkpoints, filters, scripts, a remote shell
        static const char *const Running[] = { "--checkpoint-action", "--to-command", "--use-compress-program", "--info-script",
                                               "--new-volume-script", "--rsh-command", "--rmt-command", NULL };
        for (const char *const *o = Running; *o; ++o)
        {
            if (g_str_has_prefix(t, *o))
            {
                const char *command = strstr(t, "exec=");
                command = command ? command + strlen("exec=") : strchr(t, '=') ? strchr(t, '=') + 1 : NULL;
                if (command)
                    rate_nested(r, command, strlen(command));
                return false;
            }
        }
        if (g_str_has_prefix(t, "--"))
        {
            if (strcmp(t, "--list") == 0)
                mode = 't';
            else if (strcmp(t, "--create") == 0)
                mode = 'c';
            else if (in(t, LIST("--extract", "--get", "--append", "--update", "--concatenate", "--catenate", "--delete")))
                mode = 'x';
            else if (strcmp(t, "--file") == 0)
                next_is_file = true;
            else if (g_str_has_prefix(t, "--file="))
                archive = t + strlen("--file=");
            continue;
        }
        if (t[0] != '-' && i != 0)
            continue;
        for (const char *c = t[0] == '-' ? t + 1 : t; *c; ++c)
        {
            if (*c == 't')
                mode = 't';
            else if (*c == 'c' && mode != 't')
                mode = 'c';
            else if (strchr("xurA", *c))
                mode = 'x';
            if (*c == 'I' || *c == 'F')
                return false;  // -I and -F run a program
            if (*c == 'f')
            {
                if (c[1])
                    archive = c + 1;
                else
                    next_is_file = true;
                break;
            }
        }
    }
    if (mode == 't')
        return true;
    if (mode != 'c' || !archive_known)
        return false;  // extracting may overwrite files: the extract tool does it without that
    if (!archive || strcmp(archive, "-") == 0)
        return true;
    if (strchr(archive, ':') && !has_option(a, n, 0, "--force-local"))
        return false;  // host:file goes to another computer through a remote shell
    g_autofree char *path = resolve_text(r, archive);
    if (exists(path, NULL))
    {
        g_autofree char *display = danger_display_path(path);
        note(r, DANGER_DELETE, T("Overwrites: %s"), display);
        return false;
    }
    return new_place(path);
}

// Change nothing and read no file's contents
static const char *const Plain[] = {
    "ls", "dir", "vdir", "pwd", "echo", "printf", "true", "false", "test", "[", "[[", "]]", "basename", "dirname", "realpath",
    "readlink", "stat", "du", "df", "free", "uptime", "uname", "whoami", "id", "groups", "who", "w", "cal", "which", "whereis",
    "type", "file", "lsblk", "lscpu", "lsusb", "lspci", "lsmod", "nproc", "arch", "locale", "ps", "pgrep", "pidof", "sensors",
    "seq", "expr", "sleep", "tree", "ss", "fc-list", "pactree", "pacman-conf", "checkupdates", "glxinfo", "fastfetch", "date",
    "getconf", "xdg-user-dir", "kreadconfig6", "nvidia-smi", "lsof", "wait", "hostname", NULL,
};

// Read the files they are given, which must not hold secrets
static const char *const Reading[] = {
    "cat", "head", "tail", "wc", "grep", "egrep", "fgrep", "rg", "cut", "tr", "nl", "tac", "rev", "column", "paste", "join",
    "comm", "diff", "cmp", "md5sum", "sha1sum", "sha224sum", "sha256sum", "sha384sum", "sha512sum", "b2sum", "cksum",
    "strings", "od", "hexdump", "jq", "zcat", "bzcat", "xzcat", "zstdcat", "base64", "sort", "uniq", "xxd", NULL,
};

// The options with which a plain or reading command writes a file or runs a program
static bool writes_or_runs(const char *name, Word **a, guint n)
{
    if (strcmp(name, "tree") == 0 || strcmp(name, "zstdcat") == 0)
        return has_option(a, n, 'o', NULL);
    if (strcmp(name, "file") == 0)
        return has_option(a, n, 'C', "--compile");
    if (strcmp(name, "fastfetch") == 0)
    {
        // Its Command module runs commands, PublicIp and Weather ask servers
        // on the internet (at any address given), and a settings file may
        // have any of them: only the options that pick how it looks
        for (guint i = 0; i < n; ++i)
        {
            const char *t = a[i]->text->str;
            if (dynamic(a[i]))
                return true;
            if (in(t, LIST("--pipe", "--pipe=true", "--pipe=false", "-l", "--logo", "none", "small", "--logo=none", "--logo=small",
                           "--json", "--format", "json", "--format=json")))
                continue;
            const char *modules = g_str_has_prefix(t, "--structure=") ? t + strlen("--structure=") : NULL;
            if (!modules && (strcmp(t, "-s") == 0 || strcmp(t, "--structure") == 0) && i + 1 < n && !dynamic(a[i + 1]))
                modules = a[++i]->text->str;
            if (!modules)
                return true;
            g_autofree char *lower = g_ascii_strdown(modules, -1);
            g_auto(GStrv) names = g_strsplit(lower, ":", -1);
            for (char **m = names; *m; ++m)
            {
                if (in(*m, LIST("command", "publicip", "weather")))
                    return true;
            }
        }
        return false;
    }
    if (strcmp(name, "nvidia-smi") == 0)
        return has_option(a, n, 'f', "--filename");  // writes its report over a file
    if (strcmp(name, "rg") == 0)
        return has_option(a, n, 0, "--pre");
    if (strcmp(name, "jq") == 0)
    {
        // env and $ENV show every variable, keys among them
        for (guint i = 0; i < n; ++i)
        {
            g_autofree char *lower = g_ascii_strdown(a[i]->text->str, -1);
            if (strstr(lower, "env"))
                return true;
        }
        return false;
    }
    // --files0-from reads the files a list names, which Run7 does not see
    if (strcmp(name, "sort") == 0)
        return has_option(a, n, 'o', "--output") || has_option(a, n, 0, "--compress-program") || has_option(a, n, 0, "--files0-from");
    return false;
}

static bool rate_reading(Rater *r, const char *name, Word **a, guint n)
{
    g_autoptr(GPtrArray) list = operands(a, n, strcmp(name, "grep") == 0 || strcmp(name, "rg") == 0 ? "efmABCdD" : NULL, NULL);
    if ((strcmp(name, "uniq") == 0 && list->len > 1) || (strcmp(name, "xxd") == 0 && (list->len > 1 || has_option(a, n, 'r', NULL))))
        return false;  // these write their second file
    for (guint i = 0; i < list->len; ++i)
    {
        Word *w = g_ptr_array_index(list, i);
        if (dynamic(w))
            return false;  // which file is read is only known when it runs
        if (!r->cwd_known && w->text->str[0] != '/' && !is(w, "-"))
            return false;  // in a folder cd went to that is only known when it runs
    }
    return true;
}

// A shell: bash -c 'text', a script, or commands it reads from its input
static bool rate_shell(Rater *r, Word **a, guint n, const Simple *s)
{
    bool inline_text = false, from_input = false;  // -c TEXT, or -s: the words after it are arguments
    guint i = 0;
    for (; i < n; ++i)
    {
        Word *w = a[i];
        const char *t = w->text->str;
        if (dynamic(w))
            break;
        if (strcmp(t, "--") == 0 || strcmp(t, "-") == 0)
        {
            i++;
            break;
        }
        if (t[0] != '-' && t[0] != '+')
            break;
        if (t[1] == '-')
        {
            if (in(t, LIST("--rcfile", "--init-file")))
                i++;
            continue;
        }
        if (strchr(t, 'c'))
            inline_text = true;
        if (t[0] == '-' && strchr(t, 's'))
            from_input = true;
        if (strchr(t, 'o') || strchr(t, 'O'))
            i++;  // -o option and -O shopt take a name
    }
    if (inline_text)
    {
        if (i >= n)
            return false;
        if (dynamic(a[i]))
        {
            note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
            return false;
        }
        rate_nested(r, a[i]->text->str, a[i]->text->len);
        return true;  // as safe as what it runs
    }
    if (i < n && !from_input)
        return false;  // a script file, which Run7 does not read
    if (s->piped)
    {
        note(r, DANGER_SEVERE, T("Runs commands that another program hands it, such as a download"), NULL);
        return false;
    }
    bool given = false;
    for (guint j = 0; s->redirects && j < s->redirects->len; ++j)
    {
        Token *t = g_ptr_array_index(s->redirects, j);
        if (strcmp(t->op, "<<") == 0 && t->document)
        {
            rate_nested(r, t->document, strlen(t->document));
            given = true;
        }
        else if (strcmp(t->op, "<<<") == 0)
        {
            if (dynamic(&t->word))
                note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
            else
                rate_nested(r, t->word.text->str, t->word.text->len);
            given = true;
        }
        else if (strcmp(t->op, "<") == 0)
        {
            return false;  // a script file
        }
    }
    return given;
}

static bool rate_eval(Rater *r, Word **a, guint n)
{
    GString *text = g_string_new(NULL);
    for (guint i = 0; i < n; ++i)
    {
        if (dynamic(a[i]))
        {
            note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
            g_string_free(text, TRUE);
            return false;
        }
        if (i)
            g_string_append_c(text, ' ');
        g_string_append(text, a[i]->text->str);
    }
    rate_nested(r, text->str, text->len);
    g_string_free(text, TRUE);
    return true;
}

static void change_dir(Rater *r, Word **a, guint n)
{
    guint i = 0;
    while (i < n && option(a[i]))
        i++;
    if (i >= n)
    {
        g_free(r->cwd);
        r->cwd = g_strdup(g_get_home_dir());
        r->cwd_known = true;
        return;
    }
    g_autofree char *path = a[i]->glob || is(a[i], "-") ? NULL : resolve(r, a[i]);
    if (!path)
    {
        r->cwd_known = false;
        return;
    }
    g_free(r->cwd);
    r->cwd = g_steal_pointer(&path);
}

// --- Secrets behind patterns, links and folders

// {1..5}, {a..e}, {9..1..2}: 1 with its words, 0 when it is no sequence, -1
// when it makes too many
static int brace_sequence(const char *from, const char *to, GPtrArray *items)
{
    g_autofree char *inner = g_strndup(from, (gsize)(to - from));
    g_auto(GStrv) parts = g_strsplit(inner, "..", 4);
    guint count = g_strv_length(parts);
    if (count != 2 && count != 3)
        return 0;
    guint64 step = 1;
    if (count == 3)
    {
        char *end;
        gint64 given = g_ascii_strtoll(parts[2], &end, 10);
        if (!*parts[2] || *end)
            return 0;
        step = given < 0 ? (guint64)0 - (guint64)given : (guint64)given;
        if (!step)
            step = 1;
    }
    char *end0, *end1;
    gint64 a = g_ascii_strtoll(parts[0], &end0, 10), b = g_ascii_strtoll(parts[1], &end1, 10);
    bool letters = false;
    if (!*parts[0] || !*parts[1] || *end0 || *end1)
    {
        letters = strlen(parts[0]) == 1 && strlen(parts[1]) == 1 && g_ascii_isalpha(parts[0][0]) && g_ascii_isalpha(parts[1][0]);
        if (!letters)
            return 0;
        a = parts[0][0];
        b = parts[1][0];
    }
    guint64 span = a <= b ? (guint64)b - (guint64)a : (guint64)a - (guint64)b;
    if (span / step >= MAX_EXPANSIONS)
        return -1;
    for (guint64 i = 0; i <= span / step; ++i)
    {
        guint64 v = a <= b ? (guint64)a + i * step : (guint64)a - i * step;
        g_ptr_array_add(items, letters ? g_strdup_printf("%c", (char)v) : g_strdup_printf("%" G_GINT64_FORMAT, (gint64)v));
    }
    return 1;
}

static const char *brace_close(const char *open, bool *comma)
{
    int level = 0;
    *comma = false;
    for (const char *p = open; *p; ++p)
    {
        if (*p == '{')
            level++;
        else if (*p == '}' && --level == 0)
            return p;
        else if (*p == ',' && level == 1)
            *comma = true;
    }
    return NULL;
}

// The words bash makes of a word's {a,b} and {1..5}, before anything else:
// false when they would be too many
static bool expand_braces(const char *text, GPtrArray *out, int depth)
{
    if (depth > 16)
        return false;
    for (const char *open = strchr(text, '{'); open; open = strchr(open + 1, '{'))
    {
        bool comma;
        const char *close = brace_close(open, &comma);
        if (!close)
            break;
        g_autoptr(GPtrArray) items = g_ptr_array_new_with_free_func(g_free);
        if (comma)
        {
            int level = 0;
            const char *start = open + 1;
            for (const char *p = open + 1; p <= close; ++p)
            {
                if (*p == '{')
                    level++;
                else if (*p == '}' && p != close)
                    level--;
                if (p == close || (*p == ',' && level == 0))
                {
                    g_ptr_array_add(items, g_strndup(start, (gsize)(p - start)));
                    start = p + 1;
                }
            }
        }
        else
        {
            int made = brace_sequence(open + 1, close, items);
            if (made < 0)
                return false;
            if (!made)
                continue;  // {x} stays as it is
        }
        for (guint i = 0; i < items->len; ++i)
        {
            g_autofree char *word = g_strdup_printf("%.*s%s%s", (int)(open - text), text, (char *)g_ptr_array_index(items, i), close + 1);
            if (!expand_braces(word, out, depth + 1))
                return false;
        }
        return true;
    }
    if (out->len >= MAX_EXPANSIONS)
        return false;
    g_ptr_array_add(out, g_strdup(text));
    return true;
}

// glob(3), reading at most MAX_LOOKED_AT folder entries
static struct
{
    guint left;
    bool over;
} looked;

static void *budget_opendir(const char *path)
{
    return opendir(path);
}

static struct dirent *budget_readdir(void *dir)
{
    if (!looked.left)
    {
        looked.over = true;
        return NULL;
    }
    looked.left--;
    return readdir(dir);
}

static void budget_closedir(void *dir)
{
    closedir(dir);
}

static int budget_lstat(const char *path, struct stat *st)
{
    return lstat(path, st);
}

static int budget_stat(const char *path, struct stat *st)
{
    return stat(path, st);
}

// The files a pattern matches, or the pattern when none: false when it
// matches more than can be looked at
static bool glob_paths(const char *pattern, GPtrArray *out)
{
    glob_t g = { 0 };
    g.gl_opendir = budget_opendir;
    g.gl_readdir = budget_readdir;
    g.gl_closedir = budget_closedir;
    g.gl_lstat = budget_lstat;
    g.gl_stat = budget_stat;
    looked.left = MAX_LOOKED_AT;
    looked.over = false;
    int status = glob(pattern, GLOB_ALTDIRFUNC | GLOB_NOCHECK | GLOB_NOSORT | GLOB_NOESCAPE, NULL, &g);
    bool ok = !looked.over && status != GLOB_NOSPACE && (status != 0 || g.gl_pathc <= MAX_LOOKED_AT);
    for (size_t i = 0; ok && status == 0 && i < g.gl_pathc; ++i)
        g_ptr_array_add(out, g_strdup(g.gl_pathv[i]));
    if (status != 0)
        g_ptr_array_add(out, g_strdup(pattern));
    globfree(&g);
    return ok;
}

// The paths a word stands for once bash has expanded it: false when there
// are more than can be looked at
static bool word_paths(Rater *r, const Word *w, GPtrArray *out)
{
    if (!w->glob)
    {
        char *path = resolve(r, w);
        if (path)
            g_ptr_array_add(out, path);
        return true;
    }
    g_autoptr(GPtrArray) words = g_ptr_array_new_with_free_func(g_free);
    if (!expand_braces(w->text->str, words, 0))
        return false;
    for (guint i = 0; i < words->len; ++i)
    {
        const char *word = g_ptr_array_index(words, i);
        g_autofree char *home = NULL;
        if (word[0] == '~' && (word[1] == '/' || !word[1]))
            word = home = g_strconcat(g_get_home_dir(), word + 1, NULL);  // {~,x}/a: ~ expands after the braces
        g_autofree char *pattern = resolve_text(r, word);
        if (!pattern)
            return false;  // in a folder known only when it runs
        if (!strpbrk(pattern, "*?["))
            g_ptr_array_add(out, g_steal_pointer(&pattern));
        else if (!glob_paths(pattern, out))
            return false;
    }
    return true;
}

static bool path_secret(const char *path)
{
    if (!path)
        return false;
    if (danger_secret_path(path))
        return true;
    // A link may lead to one: ~/notes -> ~/.ssh/id_rsa
    char *real = realpath(path, NULL);
    bool secret = real && danger_secret_path(real);
    free(real);
    return secret;
}

// A word that names a secret file, or may: a pattern matching more files than can be looked at
static bool word_secret(Rater *r, const Word *w)
{
    if (dynamic(w))
        return false;
    g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func(g_free);
    if (!word_paths(r, w, paths))
        return true;
    for (guint i = 0; i < paths->len; ++i)
    {
        if (path_secret(g_ptr_array_index(paths, i)))
            return true;
    }
    return false;
}

static bool touches_secret(Rater *r, Word **a, guint n)
{
    for (guint i = 0; i < n; ++i)
    {
        Word *w = a[i];
        if (dynamic(w))
            continue;
        const char *t = w->text->str;
        // Options too: --file=~/.ssh/id_rsa, -f.ssh/key
        if (danger_secret_path(t))
            return true;
        if (option(w))
        {
            const char *value = t[1] == '-' ? strchr(t, '=') : NULL;
            g_autofree char *path = value && value[1] ? resolve_text(r, value + 1) : NULL;
            if (path_secret(path))
                return true;
            continue;
        }
        if (word_secret(r, w))
            return true;
    }
    return false;
}

typedef struct
{
    guint left;   // entries that may still be looked at
    bool hidden;  // the search reads hidden files and folders
    bool follow;  // and follows links
} Walk;

// A secret within a folder, or more in it than can be looked at. fts(3), the
// walk GNU grep makes, goes through it without following links or changing
// Run7's folder
static bool secret_within(const char *folder, Walk *walk)
{
    char *roots[] = { (char *)folder, NULL };
    FTS *fts = fts_open(roots, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
    if (!fts)
        return true;
    bool secret = false;
    FTSENT *e;
    while (!secret && (e = fts_read(fts)))
    {
        // The folder itself, folders left, and what cannot be opened or
        // looked at (it cannot be read either)
        if (e->fts_level == FTS_ROOTLEVEL || e->fts_info == FTS_DP || e->fts_info == FTS_DNR || e->fts_info == FTS_NS
            || e->fts_info == FTS_ERR)
            continue;
        if (!walk->left)
        {
            secret = true;
            break;
        }
        walk->left--;
        if (e->fts_name[0] == '.' && !walk->hidden)
        {
            fts_set(fts, e, FTS_SKIP);
            continue;
        }
        if (danger_secret_path(e->fts_path) || (e->fts_info == FTS_D && e->fts_level > 64))
        {
            secret = true;
        }
        else if ((e->fts_info == FTS_SL || e->fts_info == FTS_SLNONE) && walk->follow)
        {
            // Where a link to a folder leads is not looked into
            char *real = realpath(e->fts_path, NULL);
            struct stat target;
            secret = real && (danger_secret_path(real) || (stat(real, &target) == 0 && S_ISDIR(target.st_mode)));
            free(real);
        }
    }
    fts_close(fts);
    return secret;
}

// A folder whose files a recursive search would read: holding secrets, or
// too big to know. The home folder and what holds it always hold some
static bool folder_secret(const char *path, Walk *walk)
{
    if (!path)
        return true;  // in a folder known only when it runs
    char *real = realpath(path, NULL);
    if (!real)
        return false;
    struct stat st;
    const char *home = g_get_home_dir();
    size_t r = strlen(real);
    bool secret;
    if (danger_secret_path(real))
        secret = true;
    else if (stat(real, &st) != 0 || !S_ISDIR(st.st_mode))
        secret = false;  // a file: touches_secret looks at it
    else if (strcmp(real, "/") == 0 || strcmp(real, home) == 0 || (strncmp(home, real, r) == 0 && home[r] == '/'))
        secret = true;
    else
        secret = secret_within(real, walk);
    free(real);
    return secret;
}

// grep -r, rg, diff -r and zcat -r read every file in the folders they are given
static bool searches_secrets(Rater *r, const char *name, Word **a, guint n)
{
    bool grep = in(name, LIST("grep", "egrep", "fgrep")), rg = strcmp(name, "rg") == 0;
    Walk walk = { MAX_LOOKED_AT, true, false };
    bool recursive = rg, pattern_first = grep || rg;
    // The long options that take the next word as their value
    static const char *const GrepValues[] = { "--regexp", "--file", "--max-count", "--after-context", "--before-context", "--context",
                                              "--directories", "--devices", "--exclude", "--include", "--exclude-dir",
                                              "--exclude-from", "--label", "--binary-files", "--group-separator", NULL };
    static const char *const RgValues[] = { "--regexp", "--file", "--glob", "--iglob", "--type", "--type-not", "--type-add",
                                            "--type-clear", "--max-count", "--max-depth", "--max-filesize", "--after-context",
                                            "--before-context", "--context", "--replace", "--encoding", "--engine", "--sort", "--sortr",
                                            "--threads", "--ignore-file", "--colors", "--context-separator", "--path-separator",
                                            "--dfa-size-limit", "--regex-size-limit", NULL };
    static const char *const DiffValues[] = { "--label", "--ignore-matching-lines", "--exclude", "--exclude-from", "--starting-file",
                                              "--horizon-lines", "--line-format", "--old-line-format", "--new-line-format",
                                              "--unchanged-line-format", "--palette", NULL };
    const char *with_value = NULL;
    const char *const *long_values = NULL;
    if (grep)
    {
        recursive = has_option(a, n, 'r', "--recursive") || has_option(a, n, 'R', "--dereference-recursive");
        for (guint i = 0; i < n && !recursive; ++i)
        {
            const char *t = a[i]->text->str;
            recursive = !dynamic(a[i])
                     && (strcmp(t, "-drecurse") == 0 || strcmp(t, "--directories=recurse") == 0
                         || ((strcmp(t, "-d") == 0 || strcmp(t, "--directories") == 0) && i + 1 < n && !is(a[i + 1], "read")
                             && !is(a[i + 1], "skip")));
        }
        walk.follow = has_option(a, n, 'R', "--dereference-recursive");
        with_value = "efmABCdD";
        long_values = GrepValues;
    }
    else if (rg)
    {
        // Hidden files only with --hidden, -. or -uu; links only with -L
        walk.hidden = has_option(a, n, '.', "--hidden") || has_option(a, n, 'u', NULL);
        walk.follow = has_option(a, n, 'L', "--follow");
        with_value = "ABCEMTdefgjmrt";
        long_values = RgValues;
    }
    else if (strcmp(name, "diff") == 0)
    {
        recursive = has_option(a, n, 'r', "--recursive");
        walk.follow = true;
        if (recursive && (has_option(a, n, 0, "--from-file") || has_option(a, n, 0, "--to-file")))
            return true;
        long_values = DiffValues;
        with_value = "ISXxCFDLUW";
    }
    else if (strcmp(name, "zcat") == 0)
    {
        recursive = has_option(a, n, 'r', "--recursive");
    }
    if (!recursive)
        return false;
    g_autoptr(GPtrArray) list = operands(a, n, with_value, long_values);
    bool given_pattern = has_option(a, n, 'e', "--regexp") || has_option(a, n, 'f', "--file");
    guint first = pattern_first && !given_pattern ? 1 : 0;
    if (list->len <= first)
    {
        // grep -r and rg search the folder they are in
        if (!pattern_first)
            return false;
        g_autofree char *here = r->cwd_known ? g_strdup(r->cwd) : NULL;
        return folder_secret(here, &walk);
    }
    for (guint i = first; i < list->len; ++i)
    {
        Word *w = g_ptr_array_index(list, i);
        if (dynamic(w))
            return true;
        if (is(w, "-"))
            continue;
        g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func(g_free);
        if (!word_paths(r, w, paths))
            return true;
        for (guint j = 0; j < paths->len; ++j)
        {
            if (folder_secret(g_ptr_array_index(paths, j), &walk))
                return true;
        }
    }
    return false;
}

// kreadconfig6 --file NAME reads the settings file NAME in ~/.config, or the one named
static bool reads_secret_settings(Rater *r, Word **a, guint n)
{
    for (guint i = 0; i < n; ++i)
    {
        const char *t = a[i]->text->str, *value = NULL;
        if (dynamic(a[i]))
            continue;
        if (strcmp(t, "--file") == 0)
        {
            if (i + 1 >= n || dynamic(a[i + 1]))
                return true;
            value = a[i + 1]->text->str;
        }
        else if (g_str_has_prefix(t, "--file="))
        {
            value = t + strlen("--file=");
        }
        if (!value)
            continue;
        g_autofree char *joined = value[0] == '/' ? g_strdup(value) : g_build_filename(g_get_user_config_dir(), value, NULL);
        g_autofree char *path = normalize(joined);
        if (strstr(value, "..") || path_secret(path))
            return true;
    }
    return false;
}

static bool any_variable(Word **a, guint n)
{
    for (guint i = 0; i < n; ++i)
    {
        if (a[i]->var)
            return true;
    }
    return false;
}

// --- Downloads: curl and wget that only fetch. A download makes something
// new where nothing is lost, and the user asked that downloads never ask

static bool web_address(const Word *w)
{
    const char *t = w->text->str;
    return !dynamic(w) && (g_ascii_strncasecmp(t, "https://", 8) == 0 || g_ascii_strncasecmp(t, "http://", 7) == 0);
}

// Where a download writes: a new place where the user's files are; writing
// over a file turns the card yellow
static bool download_target(Rater *r, const char *path)
{
    if (!path)
        return false;
    if (exists(path, NULL))
    {
        g_autofree char *display = danger_display_path(path);
        note(r, DANGER_DELETE, T("Overwrites: %s"), display);
        return false;
    }
    return new_place(path);
}

// The name curl -O and wget give an address's file: its path's last part;
// NULL when the path ends with / or there is none
static char *address_file(const char *url)
{
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    const char *path = p + strcspn(p, "/?#");
    if (*path != '/')
        return NULL;
    const char *end = path + strcspn(path, "?#");
    const char *last = path;
    for (const char *q = path; q < end; ++q)
    {
        if (*q == '/')
            last = q + 1;
    }
    return last < end ? g_strndup(last, (gsize)(end - last)) : NULL;
}

// A file a download names, in folder (an absolute path) or where it runs
static char *download_path(Rater *r, const char *folder, const char *name)
{
    if (!folder || g_path_is_absolute(name))
        return resolve_text(r, name);
    g_autofree char *joined = g_build_filename(folder, name, NULL);
    return resolve_text(r, joined);
}

// A file the server names, which may start with a dot: a new place, never
// right in the home folder, where .profile and the like run at login
static bool server_named(Rater *r, const char *folder)
{
    g_autofree char *any = download_path(r, folder, "file");
    g_autofree char *where = any ? g_path_get_dirname(any) : NULL;
    return new_place(any) && strcmp(where, g_get_home_dir()) != 0;
}

// curl that only fetches, from http and https addresses: to its output, or
// to new files where the user's files are. Sending files or data, settings
// files, cookies and any option not named here wait on a card
static bool rate_curl(Rater *r, Word **a, guint n)
{
    static const char *const LongFlags[] = { "--location", "--fail", "--fail-with-body", "--silent", "--show-error", "--progress-bar",
                                             "--globoff", "--create-dirs", "--no-clobber", "--remote-name", "--remote-header-name",
                                             "--remote-name-all", "--compressed", "--ipv4", "--ipv6", "--http1.1", "--http2", "--no-buffer",
                                             "--remove-on-error", "--verbose", "--include", "--head", "--no-progress-meter", NULL };
    static const char *const LongValues[] = { "--output", "--output-dir", "--user-agent", "--referer", "--header", "--retry",
                                              "--retry-delay", "--retry-max-time", "--max-time", "--connect-timeout", "--max-filesize",
                                              "--limit-rate", "--max-redirs", "--write-out", "--range", "--proto", "--proto-redir", NULL };
    static const char *const ShortValues[][2] = { { "o", "--output" }, { "A", "--user-agent" }, { "e", "--referer" }, { "H", "--header" },
                                                  { "m", "--max-time" }, { "w", "--write-out" }, { "r", "--range" } };
    g_autoptr(GPtrArray) outputs = g_ptr_array_new();
    g_autoptr(GPtrArray) urls = g_ptr_array_new();
    const char *folder_text = NULL;
    bool remote = false, server = false, keep = false, globoff = false, options = true;
    for (guint i = 0; i < n; ++i)
    {
        if (dynamic(a[i]))
            return false;
        const char *t = a[i]->text->str;
        if (!options || t[0] != '-' || !t[1])
        {
            if (!web_address(a[i]))
                return false;
            g_ptr_array_add(urls, (gpointer)t);
            continue;
        }
        if (strcmp(t, "--") == 0)
        {
            options = false;
            continue;
        }
        const char *option = NULL, *value = NULL;
        if (t[1] == '-')
        {
            if (in(t, LongFlags))
            {
                remote |= strcmp(t, "--remote-name") == 0 || strcmp(t, "--remote-name-all") == 0;
                server |= strcmp(t, "--remote-header-name") == 0;
                keep |= strcmp(t, "--no-clobber") == 0;
                globoff |= strcmp(t, "--globoff") == 0;
                continue;
            }
            if (!in(t, LongValues) || i + 1 >= n || dynamic(a[i + 1]))
                return false;
            option = t;
            value = a[++i]->text->str;
        }
        else
        {
            // A cluster such as -fsSLO, whose last letter may take a value: -o file or -ofile
            for (const char *c = t + 1; *c && !option; ++c)
            {
                if (strchr("LfsS#g46NviIOJ", *c))
                {
                    globoff |= *c == 'g';
                    remote |= *c == 'O';
                    server |= *c == 'J';
                    continue;
                }
                for (size_t k = 0; k < G_N_ELEMENTS(ShortValues); ++k)
                {
                    if (*c == ShortValues[k][0][0])
                        option = ShortValues[k][1];
                }
                if (!option)
                    return false;
                if (c[1])
                    value = c + 1;
                else if (i + 1 < n && !dynamic(a[i + 1]))
                    value = a[++i]->text->str;
                else
                    return false;
            }
            if (!option)
                continue;
        }
        if (strcmp(option, "--output") == 0)
            g_ptr_array_add(outputs, (gpointer)value);
        else if (strcmp(option, "--output-dir") == 0)
            folder_text = value;
        else if ((strcmp(option, "--header") == 0 && value[0] == '@')
                 || (strcmp(option, "--write-out") == 0 && (value[0] == '@' || strstr(value, "output{"))))
            return false;  // reads a file, or writes one
    }
    if (!urls->len)
        return false;
    for (guint i = 0; i < urls->len; ++i)
    {
        if (!globoff && strpbrk(g_ptr_array_index(urls, i), "[]{}"))
            return false;  // a pattern: curl fetches several addresses, under names it makes
    }
    g_autofree char *folder = folder_text ? resolve_text(r, folder_text) : NULL;
    bool safe = true;
    for (guint i = 0; i < outputs->len; ++i)
    {
        const char *o = g_ptr_array_index(outputs, i);
        if (strcmp(o, "-") == 0 || strcmp(o, "/dev/null") == 0)
            continue;
        g_autofree char *path = download_path(r, folder, o);
        safe &= download_target(r, path);
    }
    // -O names a file after its address; with -J the server may name it, but
    // curl never writes over a file the server names
    if (remote || server)
    {
        for (guint i = 0; i < urls->len; ++i)
        {
            g_autofree char *name = address_file(g_ptr_array_index(urls, i));
            if (!name)
                return false;
            g_autofree char *path = download_path(r, folder, name);
            safe &= keep ? new_place(path) : download_target(r, path);
            if (server)
                safe &= server_named(r, folder);
        }
    }
    return safe;
}

// wget that only fetches, from http and https addresses: to its output, or
// to new files where the user's files are. It names a file that is there
// name.1 rather than writing over it, unless -O names the file
static bool rate_wget(Rater *r, Word **a, guint n)
{
    static const char *const LongFlags[] = { "--quiet", "--no-verbose", "--verbose", "--show-progress", "--no-clobber",
                                             "--content-disposition", "--inet4-only", "--inet6-only", "--https-only", NULL };
    static const char *const LongValues[] = { "--output-document", "--directory-prefix", "--user-agent", "--header", "--tries",
                                              "--timeout", "--referer", "--max-redirect", "--limit-rate", "--progress", NULL };
    static const char *const ShortValues[][2] = { { "O", "--output-document" }, { "P", "--directory-prefix" }, { "U", "--user-agent" },
                                                  { "t", "--tries" }, { "T", "--timeout" } };
    g_autoptr(GPtrArray) outputs = g_ptr_array_new();
    g_autoptr(GPtrArray) urls = g_ptr_array_new();
    const char *folder_text = NULL;
    bool server = false, options = true;
    for (guint i = 0; i < n; ++i)
    {
        if (dynamic(a[i]))
            return false;
        const char *t = a[i]->text->str;
        if (!options || t[0] != '-' || !t[1])
        {
            if (!web_address(a[i]))
                return false;
            g_ptr_array_add(urls, (gpointer)t);
            continue;
        }
        if (strcmp(t, "--") == 0)
        {
            options = false;
            continue;
        }
        if (strcmp(t, "-nv") == 0 || strcmp(t, "-nc") == 0)
            continue;
        const char *option = NULL, *value = NULL;
        g_autofree char *name = NULL;
        if (t[1] == '-')
        {
            const char *equals = strchr(t, '=');
            name = equals ? g_strndup(t, (gsize)(equals - t)) : g_strdup(t);
            if (!equals && in(name, LongFlags))
            {
                server |= strcmp(name, "--content-disposition") == 0;
                continue;
            }
            if (!in(name, LongValues))
                return false;
            option = name;
            if (equals)
                value = equals + 1;
            else if (i + 1 < n && !dynamic(a[i + 1]))
                value = a[++i]->text->str;
            else
                return false;
        }
        else
        {
            for (const char *c = t + 1; *c && !option; ++c)
            {
                if (strchr("q46v", *c))
                    continue;
                for (size_t k = 0; k < G_N_ELEMENTS(ShortValues); ++k)
                {
                    if (*c == ShortValues[k][0][0])
                        option = ShortValues[k][1];
                }
                if (!option)
                    return false;
                if (c[1])
                    value = c + 1;
                else if (i + 1 < n && !dynamic(a[i + 1]))
                    value = a[++i]->text->str;
                else
                    return false;
            }
            if (!option)
                continue;
        }
        if (strcmp(option, "--output-document") == 0)
            g_ptr_array_add(outputs, (gpointer)value);
        else if (strcmp(option, "--directory-prefix") == 0)
            folder_text = value;
    }
    if (!urls->len)
        return false;
    bool safe = true;
    if (outputs->len)
    {
        // -O writes every address into its file, where it runs, over what is there
        for (guint i = 0; i < outputs->len; ++i)
        {
            const char *o = g_ptr_array_index(outputs, i);
            if (strcmp(o, "-") == 0 || strcmp(o, "/dev/null") == 0)
                continue;
            g_autofree char *path = download_path(r, NULL, o);
            safe &= download_target(r, path);
        }
        return safe;
    }
    g_autofree char *folder = folder_text ? resolve_text(r, folder_text) : NULL;
    for (guint i = 0; i < urls->len; ++i)
    {
        g_autofree char *file = address_file(g_ptr_array_index(urls, i));
        g_autofree char *path = download_path(r, folder, file ? file : "index.html");
        safe &= server ? server_named(r, folder) : new_place(path);
    }
    return safe;
}

static bool rate_program(Rater *r, const char *name, Word **a, guint n, const Simple *s)
{
    if (in(name, LIST("sh", "bash", "zsh", "dash", "ksh", "mksh", "ash", "fish", "rbash", "yash", "tcsh", "csh")))
        return rate_shell(r, a, n, s);
    if (g_str_has_prefix(name, "python") || in(name, LIST("perl", "ruby", "node", "nodejs", "php", "lua", "luajit", "tclsh", "Rscript", "pwsh", "deno", "bun")))
    {
        if (s->piped && first_operand(a, n, "cemrWX", NULL) >= n && !has_option(a, n, 'c', NULL) && !has_option(a, n, 'e', NULL))
            note(r, DANGER_SEVERE, T("Runs commands that another program hands it, such as a download"), NULL);
        return false;
    }
    if (strcmp(name, "eval") == 0)
        return rate_eval(r, a, n);
    if (strcmp(name, "watch") == 0)
    {
        // Hands the rest to sh -c, again and again
        guint i = first_operand(a, n, "nd", LIST("--interval", "--differences"));
        if (i < n)
            rate_eval(r, a + i, n - i);
        return false;
    }
    if (strcmp(name, "script") == 0)
    {
        for (guint i = 0; i + 1 < n; ++i)
        {
            if (is(a[i], "-c") || is(a[i], "--command"))
                rate_eval(r, a + i + 1, 1);
        }
        return false;
    }
    if (strcmp(name, "cd") == 0 || strcmp(name, "pushd") == 0)
    {
        change_dir(r, a, n);
        return true;
    }
    if (strcmp(name, "popd") == 0)
    {
        r->cwd_known = false;
        return true;
    }
    if (strcmp(name, "xargs") == 0)
    {
        guint i = first_operand(a, n, "adEILnPs", LIST("--arg-file", "--delimiter", "--eof", "--replace", "--max-lines", "--max-args",
                                                        "--max-procs", "--max-chars", "--process-slot-var"));
        if (i < n && rate_each(r, a + i, n - i) >= DANGER_DELETE)
            note(r, DANGER_SEVERE, T("Deletes every file in a list that another command makes"), NULL);
        return false;
    }
    if (strcmp(name, "find") == 0)
    {
        bool safe = true;
        for (guint i = 0; i < n; ++i)
        {
            const char *t = a[i]->text->str;
            if (dynamic(a[i]))
                continue;
            if (strcmp(t, "-delete") == 0)
            {
                note(r, DANGER_SEVERE, T("Deletes everything that find matches"), NULL);
                safe = false;
            }
            else if (in(t, LIST("-exec", "-execdir", "-ok", "-okdir")))
            {
                guint j = i + 1;
                while (j < n && !is(a[j], ";") && !is(a[j], "+"))
                    j++;
                if (rate_each(r, a + i + 1, j - i - 1) >= DANGER_DELETE)
                    note(r, DANGER_SEVERE, T("Deletes everything that find matches"), NULL);
                safe = false;
                i = j;
            }
            else if (g_str_has_prefix(t, "-fprint") || strcmp(t, "-fls") == 0)
            {
                safe = false;
            }
        }
        return safe;
    }
    if (strcmp(name, "rm") == 0)
    {
        rate_rm(r, a, n);
        return false;
    }
    if (strcmp(name, "unlink") == 0 || strcmp(name, "rmdir") == 0)
    {
        g_autoptr(GPtrArray) list = operands(a, n, NULL, NULL);
        if (list->len)
            note_targets(r, DANGER_DELETE, strcmp(name, "rmdir") == 0 ? T("Deletes empty folders: %s") : T("Deletes for good: %s"), list);
        return false;
    }
    if (in(name, LIST("shred", "wipe", "srm", "sfill", "scrub")))
    {
        g_autoptr(GPtrArray) list = operands(a, n, "nsu", NULL);
        if (list->len)
            note_targets(r, DANGER_SEVERE, T("Destroys files so they cannot be recovered: %s"), list);
        else
            note(r, DANGER_SEVERE, T("Destroys files so they cannot be recovered: %s"), name);
        return false;
    }
    if (strcmp(name, "truncate") == 0)
    {
        g_autoptr(GPtrArray) list = operands(a, n, "sr", LIST("--size", "--reference"));
        if (list->len)
            note_targets(r, DANGER_DELETE, T("Empties or shortens: %s"), list);
        return false;
    }
    if (strcmp(name, "mv") == 0 || strcmp(name, "cp") == 0)
        return rate_copy(r, a, n, strcmp(name, "mv") == 0);
    if (strcmp(name, "ln") == 0)
        return rate_link(r, a, n);
    if (strcmp(name, "mkdir") == 0)
        return rate_make(r, a, n, "m");
    if (strcmp(name, "touch") == 0)
        return rate_make(r, a, n, "drt");
    if (strcmp(name, "tee") == 0)
        return rate_tee(r, a, n);
    if (strcmp(name, "dd") == 0)
    {
        rate_dd(r, a, n);
        return false;
    }
    if (erases_disk(name, a, n))
    {
        note(r, DANGER_SEVERE, T("Can erase a disk or a partition"), NULL);
        return false;
    }
    if (in(name, LIST("chmod", "chown", "chgrp", "chattr", "setfacl")))
    {
        rate_permissions(r, name, a, n);
        return false;
    }
    if (strcmp(name, "git") == 0)
        return rate_git(r, a, n);
    if (strcmp(name, "rsync") == 0)
    {
        for (guint i = 0; i < n; ++i)
        {
            if (!dynamic(a[i]) && (g_str_has_prefix(a[i]->text->str, "--del") || strcmp(a[i]->text->str, "--existing") == 0))
                note(r, DANGER_SEVERE, T("Deletes files in the destination that the source does not have"), NULL);
        }
        if (has_option(a, n, 0, "--remove-source-files"))
            note(r, DANGER_DELETE, T("Deletes the source files after copying them"), NULL);
        return false;
    }
    if (strcmp(name, "curl") == 0)
        return rate_curl(r, a, n);
    if (strcmp(name, "wget") == 0)
        return rate_wget(r, a, n);
    if (in(name, LIST("pacman", "paru", "yay")))
        return rate_pacman(r, name, a, n);
    if (strcmp(name, "flatpak") == 0)
        return rate_flatpak(r, a, n);
    if (uninstalls(r, name, a, n))
        return false;
    if (in(name, LIST("reboot", "poweroff", "shutdown", "halt")))
    {
        note(r, DANGER_DELETE, T("Shuts down or restarts the computer, or ends the session: unsaved work is lost"), NULL);
        return false;
    }
    if (strcmp(name, "systemctl") == 0)
        return rate_systemctl(r, a, n);
    if (strcmp(name, "loginctl") == 0)
    {
        if (has_word(a, n, "terminate-session") || has_word(a, n, "terminate-user") || has_word(a, n, "kill-session")
            || has_word(a, n, "kill-user") || has_word(a, n, "poweroff") || has_word(a, n, "reboot"))
            note(r, DANGER_DELETE, T("Shuts down or restarts the computer, or ends the session: unsaved work is lost"), NULL);
        return has_word(a, n, "list-sessions") || has_word(a, n, "show-session") || has_word(a, n, "session-status") || !n;
    }
    if (strcmp(name, "journalctl") == 0)
    {
        for (guint i = 0; i < n; ++i)
        {
            const char *t = a[i]->text->str;
            if (g_str_has_prefix(t, "--vacuum")
                || in(t, LIST("--rotate", "--flush", "--relinquish-var", "--smart-relinquish-var", "--sync", "--setup-keys", "--update-catalog")))
                return false;
        }
        return true;
    }
    if (in(name, LIST("kill", "pkill", "killall", "killall5")))
    {
        rate_kill(r, name, a, n);
        return false;
    }
    if (strcmp(name, "crontab") == 0)
    {
        if (has_option(a, n, 'r', NULL))
            note(r, DANGER_DELETE, T("Deletes your scheduled tasks"), NULL);
        return has_option(a, n, 'l', NULL) && !has_option(a, n, 'r', NULL);
    }
    if (strcmp(name, "gio") == 0)
        return rate_gio(r, a, n);
    if (strcmp(name, "trash-empty") == 0)
    {
        note(r, DANGER_DELETE, T("Empties the Recycle Bin: what is in it is gone for good"), NULL);
        return false;
    }
    if (in(name, LIST("trash-put", "trash")) || (g_str_has_prefix(name, "kioclient") && has_word(a, n, "trash:/")))
    {
        g_autoptr(GPtrArray) list = operands(a, n, NULL, NULL);
        if (list->len)
            note_targets(r, DANGER_DELETE, T("Moves to the Recycle Bin: %s"), list);
        return false;
    }
    if (strcmp(name, "tar") == 0 || strcmp(name, "bsdtar") == 0)
        return rate_tar(r, a, n);
    if (strcmp(name, "unzip") == 0)
        return has_option(a, n, 'l', NULL) || has_option(a, n, 'Z', NULL) || has_option(a, n, 't', NULL);
    if (in(name, LIST("7z", "7za", "7zz", "unrar")))
    {
        guint i = first_operand(a, n, NULL, NULL);
        return i < n && in(a[i]->text->str, LIST("l", "lt", "lb", "t"));
    }
    if (strcmp(name, "xdg-mime") == 0)
        return n && is(a[0], "query");
    if ((strcmp(name, "kreadconfig6") == 0 && reads_secret_settings(r, a, n)) || (in(name, Reading) && searches_secrets(r, name, a, n)))
    {
        note(r, DANGER_NONE, T("Reads files that may hold passwords or keys"), NULL);
        return false;
    }
    if (in(name, Plain))
        return !writes_or_runs(name, a, n);
    if (in(name, Reading))
        return !writes_or_runs(name, a, n) && rate_reading(r, name, a, n);
    return false;
}

// A program that runs another: the index of that one's name, n when it runs
// none, or i when the word is no such program
static guint wrapped(Rater *r, const char *name, Word **w, guint n, guint i)
{
    static const char *const SudoLong[] = { "--user", "--group", "--close-from", "--chdir", "--host", "--prompt", "--role", "--type",
                                            "--command-timeout", "--other-user", "--chroot", NULL };
    static const char *const SystemdRunLong[] = { "--unit", "--property", "--description", "--slice", "--setenv", "--uid", "--gid",
                                                  "--nice", "--working-directory", "--machine", "--host", "--service-type", "--on-active",
                                                  "--on-boot", "--on-startup", "--on-unit-active", "--on-unit-inactive", "--on-calendar",
                                                  "--path-property", "--socket-property", "--timer-property", NULL };
    const struct
    {
        const char *name;
        const char *with_value;
        const char *const *long_values;
        guint positionals;  // its own words before the command, such as timeout's duration
        bool admin, harmful;
    } Wrappers[] = {
        { "sudo", "ugCDhprtTUR", SudoLong, 0, true, true },
        { "doas", "uC", NULL, 0, true, true },
        { "run0", "ugDp", SudoLong, 0, true, true },
        { "pkexec", "", (const char *const[]) { "--user", NULL }, 0, true, true },
        { "env", "uCS", (const char *const[]) { "--unset", "--chdir", "--split-string", NULL }, 0, false, false },
        { "nice", "n", (const char *const[]) { "--adjustment", NULL }, 0, false, false },
        { "ionice", "cn", NULL, 0, false, false },
        { "nohup", "", NULL, 0, false, false },
        { "setsid", "", NULL, 0, false, false },
        { "stdbuf", "ioe", NULL, 0, false, false },
        { "timeout", "sk", (const char *const[]) { "--signal", "--kill-after", NULL }, 1, false, false },
        { "chrt", "", NULL, 1, false, false },
        { "taskset", "", NULL, 1, false, false },
        { "command", "", NULL, 0, false, false },
        { "builtin", "", NULL, 0, false, false },
        { "exec", "a", NULL, 0, false, false },
        { "time", "f", (const char *const[]) { "--format", NULL }, 0, false, false },
        { "strace", "abeEIoOPsSuUX", NULL, 0, false, true },
        { "ltrace", "aAeEfFlnosSu", NULL, 0, false, true },
        { "unbuffer", "", NULL, 0, false, false },
        { "catchsegv", "", NULL, 0, false, false },
        { "systemd-run", "upEMH", SystemdRunLong, 0, false, true },
        { "flock", "wE", NULL, 1, false, false },
        { "busybox", "", NULL, 0, false, false },
        { "toybox", "", NULL, 0, false, false },
        { "firejail", "", NULL, 0, false, true },
    };
    Word **a = w + i + 1;
    guint count = n - i - 1;
    if (strcmp(name, "su") == 0)
    {
        r->d->admin = true;
        unsafe(r);
        for (guint j = 0; j < count; ++j)
        {
            const char *t = a[j]->text->str;
            if ((is(a[j], "-c") || is(a[j], "--command")) && j + 1 < count)
            {
                if (dynamic(a[j + 1]))
                    note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
                else
                    rate_nested(r, a[j + 1]->text->str, a[j + 1]->text->len);
            }
            else if (!dynamic(a[j]) && g_str_has_prefix(t, "--command="))
            {
                rate_nested(r, t + strlen("--command="), strlen(t + strlen("--command=")));
            }
        }
        return n;
    }
    for (size_t k = 0; k < G_N_ELEMENTS(Wrappers); ++k)
    {
        if (strcmp(name, Wrappers[k].name) != 0)
            continue;
        if (Wrappers[k].admin)
            r->d->admin = true;
        // pkexec pacman -S of packages: an install, which never asks (see pacman_installs)
        bool installs = strcmp(name, "pkexec") == 0 && count > 1 && !dynamic(a[0])
            && (strcmp(a[0]->text->str, "pacman") == 0 || strcmp(a[0]->text->str, "/usr/bin/pacman") == 0)
            && pacman_installs(a + 1, count - 1);
        if ((Wrappers[k].harmful && !installs) || (strcmp(name, "time") == 0 && has_option(a, count, 'o', "--output")))
            unsafe(r);
        // These act on running processes, or only print what a command is
        if ((in(name, LIST("ionice", "chrt", "taskset", "strace", "ltrace")) && has_option(a, count, 'p', "--pid"))
            || (strcmp(name, "command") == 0 && (has_option(a, count, 'v', NULL) || has_option(a, count, 'V', NULL))))
        {
            if (strcmp(name, "command") != 0)
                unsafe(r);
            return n;
        }
        if (strcmp(name, "env") == 0)
        {
            for (guint j = 0; j + 1 < count; ++j)
            {
                if (is(a[j], "-S") || is(a[j], "--split-string"))
                {
                    if (dynamic(a[j + 1]))
                        note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
                    else
                        rate_nested(r, a[j + 1]->text->str, a[j + 1]->text->len);
                    return n;
                }
            }
        }
        if (strcmp(name, "flock") == 0 && (has_option(a, count, 'c', "--command")))
        {
            unsafe(r);
            for (guint j = 0; j + 1 < count; ++j)
            {
                if ((is(a[j], "-c") || is(a[j], "--command")) && !dynamic(a[j + 1]))
                    rate_nested(r, a[j + 1]->text->str, a[j + 1]->text->len);
            }
            return n;
        }
        guint next = first_operand(a, count, Wrappers[k].with_value, Wrappers[k].long_values) + Wrappers[k].positionals;
        while (strcmp(name, "env") == 0 && next < count && is_assignment(a[next]))
        {
            unsafe(r);  // the command runs with changed variables
            next++;
        }
        if (next >= count)
        {
            if (strcmp(name, "env") == 0)
                unsafe(r);  // env alone shows every variable, keys among them
            return n;
        }
        return i + 1 + next;
    }
    return i;
}

static void rate_command(Rater *r, Word **w, guint n, const Simple *s)
{
    guint i = 0;
    bool assigned = false;
    // Variables set for the command, and the words that open a block
    while (i < n)
    {
        if (is_assignment(w[i]))
        {
            assigned = true;
            i++;
            continue;
        }
        if (dynamic(w[i]) || w[i]->glob)
            break;
        const char *t = w[i]->text->str;
        if (in(t, LIST("!", "{", "}", "then", "else", "elif", "do", "if", "while", "until")))
        {
            i++;
            continue;
        }
        // function NAME { ...: the body is on the same line, up to its first ;
        // coproc NAME { ... runs it in the background, as does coproc COMMAND
        if (strcmp(t, "function") == 0 || strcmp(t, "coproc") == 0)
        {
            if (strcmp(t, "coproc") == 0)
                unsafe(r);
            i += i + 2 < n && is(w[i + 2], "{") ? 3 : strcmp(t, "function") == 0 ? n : 1;
            continue;
        }
        break;
    }
    if (i >= n)
    {
        if (assigned)
            unsafe(r);  // a variable set for what comes later, such as PATH
        return;
    }
    // A loop's or a case's words are data: what runs comes after the next ; or newline
    if (!dynamic(w[i]) && in(w[i]->text->str, LIST("for", "case", "select", "done", "fi", "esac", "in")))
        return;
    for (;;)
    {
        if (dynamic(w[i]) || w[i]->glob)
        {
            note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
            return;
        }
        guint next = wrapped(r, base_name(w[i]->text->str), w, n, i);
        if (next == i)
            break;
        if (next >= n)
            return;
        i = next;
    }
    Word **a = w + i + 1;
    guint count = n - i - 1;
    bool safe = rate_program(r, base_name(w[i]->text->str), a, count, s);
    if (touches_secret(r, a, count))
    {
        note(r, DANGER_NONE, T("Reads files that may hold passwords or keys"), NULL);
        safe = false;
    }
    if (!safe || assigned || any_variable(a, count))
        unsafe(r);
}

static void rate_redirect(Rater *r, Token *t)
{
    if (strcmp(t->op, "&") == 0 || strcmp(t->op, "<<") == 0 || strcmp(t->op, "<<<") == 0)
        return;  // a copied descriptor, or data written into the command line
    Word *w = &t->word;
    g_autofree char *path = resolve(r, w);
    if (path && (g_str_has_prefix(path, "/dev/tcp/") || g_str_has_prefix(path, "/dev/udp/")))
    {
        unsafe(r);  // bash connects to the address: its name could carry what was read
        return;
    }
    if (strcmp(t->op, "<") == 0)
    {
        bool secret = danger_secret_path(path) || word_secret(r, w);
        if (secret)
            note(r, DANGER_NONE, T("Reads files that may hold passwords or keys"), NULL);
        if (w->var || !path || secret)
            unsafe(r);
        return;
    }
    if (!path)
    {
        unsafe(r);
        return;
    }
    g_autofree char *display = danger_display_path(path);
    if (is_device(path))
    {
        note(r, DANGER_SEVERE, T("Writes straight to a disk: %s"), display);
        return;
    }
    if (in(path, LIST("/dev/null", "/dev/stdout", "/dev/stderr", "/dev/tty")) || g_str_has_prefix(path, "/dev/fd/"))
        return;
    struct stat st;
    bool there = exists(path, &st);
    if (there && strcmp(t->op, ">") == 0 && S_ISREG(st.st_mode))
        note(r, DANGER_DELETE, T("Overwrites: %s"), display);
    if (there || !new_place(path))
        unsafe(r);  // changes a file, or makes one where settings live
}

static void rate_tokens(Rater *r, GPtrArray *tokens)
{
    Simple s = { g_ptr_array_new(), g_ptr_array_new(), false };
    for (guint i = 0; i <= tokens->len; ++i)
    {
        Token *t = i < tokens->len ? g_ptr_array_index(tokens, i) : NULL;
        if (t && t->kind == TOKEN_WORD)
        {
            g_ptr_array_add(s.words, &t->word);
            continue;
        }
        if (t && t->kind == TOKEN_REDIRECT)
        {
            g_ptr_array_add(s.redirects, t);
            continue;
        }
        for (guint j = 0; j < s.redirects->len; ++j)
            rate_redirect(r, g_ptr_array_index(s.redirects, j));
        if (s.words->len)
            rate_command(r, (Word **)s.words->pdata, s.words->len, &s);
        g_ptr_array_set_size(s.words, 0);
        g_ptr_array_set_size(s.redirects, 0);
        s.piped = t && t->kind == TOKEN_PIPE;
        if (t && t->kind == TOKEN_BACKGROUND)
            unsafe(r);  // starts something that keeps running
    }
    g_ptr_array_unref(s.words);
    g_ptr_array_unref(s.redirects);
}

static bool fork_bomb(const char *text, size_t length)
{
    // name() { name | name & }: each copy starts two more
    static GRegex *bomb;
    if (!bomb)
        bomb = g_regex_new("([A-Za-z_:.][A-Za-z0-9_:.]*)\\s*\\(\\s*\\)\\s*\\{[^}]*?\\1\\s*\\|\\s*\\1", G_REGEX_RAW | G_REGEX_OPTIMIZE, 0, NULL);
    return bomb && g_regex_match_full(bomb, text, (gssize)length, 0, 0, NULL, NULL);
}

static void rate_text(Rater *r, const char *text, size_t length)
{
    if (r->depth > MAX_DEPTH)
    {
        note(r, DANGER_SEVERE, T("Builds what it runs while it runs, so Run7 cannot check it"), NULL);
        return;
    }
    if (fork_bomb(text, length))
        note(r, DANGER_SEVERE, T("Starts copies of itself until the computer stops responding"), NULL);
    Lexer lx = { r, text, text + length, g_ptr_array_new_with_free_func(token_free), g_ptr_array_new() };
    lex(&lx);
    read_documents(&lx);
    rate_tokens(r, lx.tokens);
    g_ptr_array_unref(lx.tokens);
    g_ptr_array_unref(lx.documents);
}

void danger_rate(Danger *d, const char *command, const char *cwd)
{
    d->level = DANGER_NONE;
    d->admin = false;
    d->safe = true;
    d->reasons = g_string_new(NULL);
    d->missing = g_string_new(NULL);
    char *start = normalize(cwd && g_path_is_absolute(cwd) ? cwd : g_get_home_dir());
    Rater r = { d, start, true, 0, g_ptr_array_new_with_free_func(g_free), g_ptr_array_new_with_free_func(g_free) };
    const char *text = command ? command : "";
    size_t length = strlen(text);
    if (!length)
        unsafe(&r);
    rate_text(&r, text, length);
    GPtrArray *lists[] = { r.severe, r.other };
    for (size_t i = 0; i < G_N_ELEMENTS(lists); ++i)
    {
        for (guint j = 0; j < lists[i]->len; ++j)
        {
            if (d->reasons->len)
                g_string_append_c(d->reasons, '\n');
            g_string_append(d->reasons, g_ptr_array_index(lists[i], j));
        }
    }
    if (d->level >= DANGER_DELETE)
        d->safe = false;
    g_free(r.cwd);
    g_ptr_array_unref(r.severe);
    g_ptr_array_unref(r.other);
}

void danger_clear(Danger *d)
{
    if (d->reasons)
        g_string_free(d->reasons, TRUE);
    d->reasons = NULL;
    if (d->missing)
        g_string_free(d->missing, TRUE);
    d->missing = NULL;
}
