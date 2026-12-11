// SPDX-License-Identifier: MIT

#include "content.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_TEXT_BYTES (4 * 1024 * 1024)
#define MAX_PDF_BYTES (64 * 1024 * 1024)

bool content_is_pdf(const char *name)
{
    gsize length = strlen(name);
    return length > 4 && g_ascii_strcasecmp(name + length - 4, ".pdf") == 0;
}

GRegex *content_pattern(const char *text)
{
    g_autofree char *escaped = g_regex_escape_string(text, -1);
    return g_regex_new(escaped, G_REGEX_CASELESS | G_REGEX_OPTIMIZE, 0, NULL);
}

static bool is_text_name(const char *name)
{
    static const char *const extensions[] = {
        "txt", "md", "rst", "csv", "tsv", "log", "json", "toml", "ini", "conf", "yaml", "yml",
        "xml", "html", "htm", "css", "c", "h", "cpp", "hpp", "rs", "py", "sh", "js", "ts",
        "qml", "java", "go", "sql", "tex", "srt", "nfo", "desktop",
    };
    const char *dot = strrchr(name, '.');
    if (!dot)
        return true;
    for (guint i = 0; i < G_N_ELEMENTS(extensions); ++i)
        if (g_ascii_strcasecmp(dot + 1, extensions[i]) == 0)
            return true;
    return false;
}

static char *read_text(int fd, GCancellable *cancel)
{
    g_autoptr(GString) text = g_string_sized_new(4096);
    char chunk[8192];
    while (text->len < MAX_TEXT_BYTES && !g_cancellable_is_cancelled(cancel))
    {
        ssize_t got = read(fd, chunk, MIN(sizeof(chunk), MAX_TEXT_BYTES - text->len));
        if (got < 0)
        {
            if (errno == EINTR)
                continue;
            return NULL;
        }
        if (!got)
            break;
        g_string_append_len(text, chunk, got);
    }
    if (memchr(text->str, '\0', text->len))
        return NULL;
    return g_utf8_make_valid(text->str, text->len);
}

static char *read_pdf(int fd, gint64 remain, GCancellable *cancel)
{
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_fd(launcher, fd, 3);
    // GNU timeout accepts decimal seconds.
    remain = CLAMP(remain, 1, 2400);
    g_autofree char *duration = g_strdup_printf("%" G_GINT64_FORMAT ".%03" G_GINT64_FORMAT "s", remain / 1000, remain % 1000);
    g_autoptr(GSubprocess) process = g_subprocess_launcher_spawn(launcher, NULL,
        "timeout", "-s", "KILL", duration, "pdftotext", "-q", "-enc", "UTF-8", "/proc/self/fd/3", "-", NULL);
    if (!process)
        return NULL;
    GInputStream *stream = g_subprocess_get_stdout_pipe(process);
    g_autoptr(GString) text = g_string_sized_new(4096);
    char chunk[8192];
    while (text->len < MAX_TEXT_BYTES)
    {
        gssize got = g_input_stream_read(stream, chunk, MIN(sizeof(chunk), MAX_TEXT_BYTES - text->len), cancel, NULL);
        if (got <= 0)
            break;
        g_string_append_len(text, chunk, got);
    }
    g_input_stream_close(stream, NULL, NULL);
    g_subprocess_wait(process, NULL, NULL);
    return text->len ? g_utf8_make_valid(text->str, text->len) : NULL;
}

static char *matching_line(char *text, GRegex *pattern, bool pdf, guint *position, GCancellable *cancel)
{
    guint line_number = 1;
    for (char *line = text; line && *line && !g_cancellable_is_cancelled(cancel);)
    {
        char *end = strpbrk(line, "\n\f");
        const char separator = end ? *end : '\0';
        if (end)
            *end = '\0';
        g_autoptr(GMatchInfo) match = NULL;
        if (g_regex_match(pattern, line, 0, &match))
        {
            gint start = 0, stop = 0;
            g_match_info_fetch_pos(match, 0, &start, &stop);
            const char *first = line + start;
            for (guint i = 0; i < 55 && first > line; ++i)
                first = g_utf8_find_prev_char(line, first);
            const char *last = line + stop;
            for (guint i = 0; i < 115 && *last; ++i)
                last = g_utf8_next_char(last);
            g_autofree char *sample = g_strndup(first, last - first);
            *position = line_number;
            return g_strdup_printf("%s%s%s", first == line ? "" : "…", g_strstrip(sample), *last ? "…" : "");
        }
        if ((pdf && separator == '\f') || (!pdf && separator == '\n'))
            ++line_number;
        line = end ? end + 1 : NULL;
    }
    return NULL;
}

char *content_find(int directory_fd, const char *name, GRegex *pattern, bool pdf,
    gint64 deadline_ms, GCancellable *cancel, guint *position)
{
    if ((!pdf && !is_text_name(name)) || deadline_ms <= now_ms())
        return NULL;
    int fd = openat(directory_fd, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size > (pdf ? MAX_PDF_BYTES : MAX_TEXT_BYTES))
    {
        close(fd);
        return NULL;
    }
    g_autofree char *text = pdf ? read_pdf(fd, deadline_ms - now_ms(), cancel) : read_text(fd, cancel);
    if (!pdf)
        close(fd);
    return text ? matching_line(text, pattern, pdf, position, cancel) : NULL;
}
