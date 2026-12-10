// SPDX-License-Identifier: MIT

#include "plugin.h"

#include <elf.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define QT_NOTE_TYPE 0x74510001  // the plugin metadata among Qt's notes
#define MAX_NOTE (1 << 20)
#define MAX_DEPTH 32

// --- A small CBOR reader, enough for what QCborValue writes of a JSON

typedef struct
{
    const guint8 *p, *end;
} Cbor;

// An item's head: its major type and argument, or indefinite (info 31)
static bool head(Cbor *c, int *major, guint64 *arg, bool *indefinite)
{
    if (c->p >= c->end)
        return false;
    guint8 b = *c->p++;
    int info = b & 31;
    *major = b >> 5;
    *indefinite = info == 31;
    *arg = 0;
    if (info < 24)
    {
        *arg = (guint64)info;
        return true;
    }
    if (info == 31)
        return *major >= 2 && *major <= 5;  // a break (0xff) is the caller's
    if (info > 27)
        return false;
    int n = 1 << (info - 24);
    if (c->end - c->p < n)
        return false;
    for (int i = 0; i < n; ++i)
        *arg = *arg << 8 | *c->p++;
    return true;
}

// The end of an indefinite string, array or map
static bool at_break(Cbor *c)
{
    if (c->p >= c->end || *c->p != 0xff)
        return false;
    ++c->p;
    return true;
}

static bool skip(Cbor *c, int depth)
{
    int major;
    guint64 arg;
    bool indefinite;
    if (depth > MAX_DEPTH || !head(c, &major, &arg, &indefinite))
        return false;
    if (indefinite)
    {
        while (!at_break(c))
        {
            if (!skip(c, depth + 1))
                return false;
        }
        return true;
    }
    switch (major)
    {
        case 2:  // bytes
        case 3:  // text
            if ((guint64)(c->end - c->p) < arg)
                return false;
            c->p += arg;
            return true;
        case 4:  // array
        case 5:  // map
            // Each item takes a byte at least
            if (arg > (guint64)(c->end - c->p))
                return false;
            for (guint64 i = 0; i < (major == 5 ? arg * 2 : arg); ++i)
            {
                if (!skip(c, depth + 1))
                    return false;
            }
            return true;
        case 6:  // a tag, then its item
            return skip(c, depth + 1);
        default:  // numbers, simple values, floats: head read them
            return true;
    }
}

static bool text(Cbor *c, const char **s, size_t *length)
{
    Cbor at = *c;
    int major;
    guint64 arg;
    bool indefinite;
    if (!head(c, &major, &arg, &indefinite) || major != 3 || indefinite || (guint64)(c->end - c->p) < arg)
    {
        *c = at;
        return false;
    }
    *s = (const char *)c->p;
    *length = (size_t)arg;
    c->p += arg;
    return true;
}

typedef struct
{
    PluginStringFunc func;
    void *data;
} Walk;

// The strings of a map; at the top, those of its "KPlugin" map too
static bool strings(Cbor *c, Walk *w, bool top)
{
    int major;
    guint64 count;
    bool indefinite;
    if (!head(c, &major, &count, &indefinite) || major != 5 || (!indefinite && count > (guint64)(c->end - c->p)))
        return false;
    for (guint64 i = 0; indefinite || i < count; ++i)
    {
        if (indefinite && at_break(c))
            break;
        const char *key, *value;
        size_t key_length, value_length;
        if (!text(c, &key, &key_length))
        {
            if (!skip(c, 0) || !skip(c, 0))
                return false;
            continue;
        }
        if (text(c, &value, &value_length))
            w->func(key, key_length, value, value_length, w->data);
        else if (top && key_length == 7 && memcmp(key, "KPlugin", 7) == 0 && c->p < c->end && (*c->p >> 5) == 5)
        {
            if (!strings(c, w, false))
                return false;
        }
        else if (!skip(c, 0))
            return false;
    }
    return true;
}

// Four bytes of header (format, Qt's version, build), then a map whose key 4 holds the JSON
static bool walk_note(const guint8 *desc, size_t size, Walk *w)
{
    if (size < 5)
        return false;
    Cbor c = { desc + 4, desc + size };
    int major;
    guint64 count;
    bool indefinite;
    if (!head(&c, &major, &count, &indefinite) || major != 5 || (!indefinite && count > size))
        return false;
    for (guint64 i = 0; indefinite || i < count; ++i)
    {
        if (indefinite && at_break(&c))
            break;
        Cbor key_at = c;
        int key_major;
        guint64 key;
        bool key_indefinite;
        if (!head(&c, &key_major, &key, &key_indefinite))
            return false;
        if (key_major == 0 && key == 4)
            return strings(&c, w, true);
        // Keys that are not numbers: read again whole
        if (key_major != 0 && key_major != 1)
        {
            c = key_at;
            if (!skip(&c, 0))
                return false;
        }
        if (!skip(&c, 0))
            return false;
    }
    return false;
}

// --- The ELF file

static bool read_at(int fd, void *buffer, size_t size, guint64 offset)
{
    return pread(fd, buffer, size, (off_t)offset) == (ssize_t)size;
}

static size_t align_up(size_t n, size_t align)
{
    return (n + align - 1) & ~(align - 1);
}

static bool metadata_from(int fd, PluginStringFunc func, void *data)
{
    bool found = false;
    Elf64_Ehdr eh;
    Elf64_Shdr *sections = NULL;
    guint8 *note = NULL;
    // Little-endian 64-bit files: x86-64 and arm64
    if (read_at(fd, &eh, sizeof eh, 0) && memcmp(eh.e_ident, ELFMAG, SELFMAG) == 0 && eh.e_ident[EI_CLASS] == ELFCLASS64
        && eh.e_ident[EI_DATA] == ELFDATA2LSB && eh.e_shentsize == sizeof(Elf64_Shdr) && eh.e_shnum > 0 && eh.e_shnum < 4096)
    {
        sections = g_new(Elf64_Shdr, eh.e_shnum);
        if (!read_at(fd, sections, eh.e_shnum * sizeof(Elf64_Shdr), eh.e_shoff))
            eh.e_shnum = 0;
    }
    else
        eh.e_shnum = 0;
    for (int i = 0; i < eh.e_shnum && !found; ++i)
    {
        const Elf64_Shdr *s = &sections[i];
        if (s->sh_type != SHT_NOTE || s->sh_size < 12 || s->sh_size > MAX_NOTE)
            continue;
        note = g_realloc(note, s->sh_size);
        if (!read_at(fd, note, s->sh_size, s->sh_offset))
            continue;
        // Notes pad to 4 bytes, Qt's too, though its section aligns to 8
        size_t align = 4, p = 0, end = s->sh_size;
        while (end - p >= 12)
        {
            guint32 n[3];  // name size, description size, type
            memcpy(n, note + p, sizeof n);
            size_t name_at = p + 12, desc_at = name_at + align_up(n[0], align);
            if (desc_at > end || n[1] > end - desc_at)
                break;
            if (n[2] == QT_NOTE_TYPE && n[0] == 12 && memcmp(note + name_at, "qt-project!", 12) == 0)
            {
                Walk w = { func, data };
                found = walk_note(note + desc_at, n[1], &w);
                break;
            }
            p = desc_at + align_up(n[1], align);
            if (p > end)
                break;
        }
    }
    g_free(note);
    g_free(sections);
    return found;
}

bool plugin_metadata(const char *path, PluginStringFunc func, void *data)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    bool found = metadata_from(fd, func, data);
    close(fd);
    return found;
}
