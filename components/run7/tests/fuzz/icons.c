// SPDX-License-Identifier: MIT
// Fuzz target: the reader of GTK's icon-theme.cache, against hicolor's folders.
// The cache is read from a heap copy of the input instead of a mapped file, so
// AddressSanitizer sees a read past its end.

#include "engine.h"

#include <glib.h>

static const uint8_t *fuzz_data;
static size_t fuzz_size;
static int sentinel;
#define FUZZ_CACHE ((GMappedFile *)&sentinel)

static gchar *contents_of(GMappedFile *f)
{
    return f == FUZZ_CACHE ? (gchar *)fuzz_data : g_mapped_file_get_contents(f);
}

static gsize length_of(GMappedFile *f)
{
    return f == FUZZ_CACHE ? fuzz_size : g_mapped_file_get_length(f);
}

#define g_mapped_file_get_contents contents_of
#define g_mapped_file_get_length length_of
#include "../../src/icons.c"

#include <stdio.h>

static Theme *theme;

const char *const fuzz_seeds[] = { NULL };
const char *const fuzz_dictionary[] = { "16x16/apps", "32x32/apps", "scalable/apps", "folder", "\xff\xff\xff\xff", NULL };
const size_t fuzz_max_size = 16 * 1024;

void fuzz_init(void)
{
    theme = theme_load("hicolor");
    if (!theme)
    {
        fprintf(stderr, "fuzz-icons needs the hicolor icon theme\n");
        exit(1);
    }
}

void fuzz_one(const uint8_t *data, size_t size)
{
    fuzz_data = data;
    fuzz_size = size;
    Base b = { .path = (char *)"/fuzz", .cache = FUZZ_CACHE };
    if (cache_parse(&b, theme))
    {
        static const char *const names[] = { "folder", "user-home", "applications-system", "computer", "a", "", NULL };
        for (int i = 0; names[i]; ++i)
        {
            Best best = { NULL, INT_MAX };
            cache_lookup(theme, &b, names[i], 32, &best);
            g_free(best.path);
        }
    }
    g_free(b.cache_map);
}
