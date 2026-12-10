// SPDX-License-Identifier: MIT

#include "icons.h"

#include "settings.h"
#include "svg.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct
{
    char *name;
    int size, min, max, threshold, scale;
    char type;  // 'F'ixed, 'S'calable, 'T'hreshold
} Subdir;

typedef struct
{
    char *path;
    GMappedFile *cache;  // GTK's icon-theme.cache, when it is up to date
    int *cache_map;      // the cache's folder numbers to the theme's subdirs
    uint32_t cache_dirs;
} Base;

typedef struct
{
    char *name;
    GArray *subdirs;  // Subdir
    GArray *bases;    // Base
    char **inherits;
} Theme;

typedef struct
{
    cairo_surface_t *surface;
    char *job;  // the helper's job while its SVG is being drawn
    bool missing;
} Picture;

static GPtrArray *themes;    // the user's theme, what it inherits, hicolor
static GHashTable *paths;    // "name@pixels" -> file, "" when there is none
static GHashTable *pictures; // "name@pixels" -> Picture
static double current_scale = 1;
static void (*ready_func)(void *data);
static void *ready_data;

// --- Themes

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)(p[0] << 8 | p[1]);
}

// The file's offsets are 32 bits: sums and products of them are checked in 64
static bool cache_ok(const Base *b, guint64 offset, guint64 length)
{
    return offset + length <= g_mapped_file_get_length(b->cache);
}

// A NUL-terminated name at this offset, all of it inside the file
static bool cache_name_is(const Base *b, uint32_t offset, const char *name)
{
    size_t n = strlen(name) + 1;
    return cache_ok(b, offset, n) && memcmp(g_mapped_file_get_contents(b->cache) + offset, name, n) == 0;
}

// The cache's header and its folder list, matched to the theme's folders
static bool cache_parse(Base *b, const Theme *theme)
{
    const uint8_t *d = (const uint8_t *)g_mapped_file_get_contents(b->cache);
    if (!cache_ok(b, 0, 12) || be16(d) != 1)
        return false;
    uint32_t list = be32(d + 8);
    if (!cache_ok(b, list, 4))
        return false;
    b->cache_dirs = be32(d + list);
    if (!cache_ok(b, (guint64)list + 4, (guint64)b->cache_dirs * 4))
        return false;
    b->cache_map = g_new(int, b->cache_dirs);
    for (uint32_t i = 0; i < b->cache_dirs; ++i)
    {
        b->cache_map[i] = -1;
        uint32_t name = be32(d + (size_t)list + 4 + 4 * (size_t)i);
        for (guint j = 0; j < theme->subdirs->len; ++j)
        {
            if (cache_name_is(b, name, g_array_index(theme->subdirs, Subdir, j).name))
            {
                b->cache_map[i] = (int)j;
                break;
            }
        }
    }
    return true;
}

static void base_open_cache(Base *b, const Theme *theme)
{
    g_autofree char *file = g_build_filename(b->path, "icon-theme.cache", NULL);
    struct stat cache, dir;
    if (stat(file, &cache) != 0 || stat(b->path, &dir) != 0 || cache.st_mtime < dir.st_mtime)
        return;  // missing, or older than the theme: GTK ignores it then too
    b->cache = g_mapped_file_new(file, FALSE, NULL);
    if (b->cache && !cache_parse(b, theme))
        g_clear_pointer(&b->cache, g_mapped_file_unref);
}

static Theme *theme_load(const char *name)
{
    GPtrArray *dirs = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(dirs, g_build_filename(g_get_user_data_dir(), "icons", name, NULL));
    g_ptr_array_add(dirs, g_build_filename(g_get_home_dir(), ".icons", name, NULL));
    for (const char *const *data = g_get_system_data_dirs(); *data; ++data)
        g_ptr_array_add(dirs, g_build_filename(*data, "icons", name, NULL));

    Theme *theme = NULL;
    GKeyFile *index = NULL;
    for (guint i = 0; i < dirs->len; ++i)
    {
        const char *dir = g_ptr_array_index(dirs, i);
        if (!g_file_test(dir, G_FILE_TEST_IS_DIR))
            continue;
        if (!theme)
        {
            theme = g_new0(Theme, 1);
            theme->name = g_strdup(name);
            theme->subdirs = g_array_new(FALSE, TRUE, sizeof(Subdir));
            theme->bases = g_array_new(FALSE, TRUE, sizeof(Base));
        }
        Base b = { .path = g_strdup(dir) };
        g_array_append_val(theme->bases, b);
        if (!index)
        {
            g_autofree char *path = g_build_filename(dir, "index.theme", NULL);
            index = g_key_file_new();
            g_key_file_set_list_separator(index, ',');  // the icon theme spec's lists
            if (!g_key_file_load_from_file(index, path, G_KEY_FILE_NONE, NULL))
                g_clear_pointer(&index, g_key_file_free);
        }
    }
    g_ptr_array_free(dirs, TRUE);
    if (!theme)
        return NULL;
    if (index)
    {
        theme->inherits = g_key_file_get_string_list(index, "Icon Theme", "Inherits", NULL, NULL);
        const char *keys[] = { "Directories", "ScaledDirectories" };
        for (int k = 0; k < 2; ++k)
        {
            g_auto(GStrv) list = g_key_file_get_string_list(index, "Icon Theme", keys[k], NULL, NULL);
            for (char **dir = list; dir && *dir; ++dir)
            {
                if (!**dir || !g_key_file_has_group(index, *dir))
                    continue;
                Subdir s = { .name = g_strdup(*dir) };
                s.size = g_key_file_get_integer(index, *dir, "Size", NULL);
                s.scale = MAX(1, g_key_file_get_integer(index, *dir, "Scale", NULL));
                s.min = g_key_file_has_key(index, *dir, "MinSize", NULL) ? g_key_file_get_integer(index, *dir, "MinSize", NULL) : s.size;
                s.max = g_key_file_has_key(index, *dir, "MaxSize", NULL) ? g_key_file_get_integer(index, *dir, "MaxSize", NULL) : s.size;
                s.threshold = g_key_file_has_key(index, *dir, "Threshold", NULL)
                                  ? g_key_file_get_integer(index, *dir, "Threshold", NULL)
                                  : 2;
                g_autofree char *type = g_key_file_get_string(index, *dir, "Type", NULL);
                s.type = type && strcmp(type, "Fixed") == 0 ? 'F' : (type && strcmp(type, "Scalable") == 0 ? 'S' : 'T');
                if (s.size > 0)
                    g_array_append_val(theme->subdirs, s);
            }
        }
        g_key_file_free(index);
    }
    for (guint i = 0; i < theme->bases->len; ++i)
        base_open_cache(&g_array_index(theme->bases, Base, i), theme);
    return theme;
}

static bool theme_listed(const char *name)
{
    for (guint i = 0; i < themes->len; ++i)
    {
        if (strcmp(((Theme *)g_ptr_array_index(themes, i))->name, name) == 0)
            return true;
    }
    return false;
}

static void theme_add(const char *name, int depth)
{
    if (depth > 8 || theme_listed(name))
        return;
    Theme *theme = theme_load(name);
    if (!theme)
        return;
    g_ptr_array_add(themes, theme);
    for (char **parent = theme->inherits; parent && *parent; ++parent)
    {
        if (strcmp(*parent, "hicolor") != 0)
            theme_add(*parent, depth + 1);
    }
}

// --- Lookup

typedef struct
{
    char *path;
    int score;  // lower is better
} Best;

// How well a picture of this folder fits: exact first, then larger (scaled
// down), then smaller (scaled up and blurred)
static int fit(const Subdir *s, int pixels, bool svg)
{
    if (svg)
        return 1;  // drawn at the size asked for
    int size = s->size * s->scale;
    if (size == pixels)
        return 0;
    if (size > pixels)
        return 2 + (size - pixels) * 100 / pixels;
    return 1000 + (pixels - size);
}

static void consider(Best *best, char *path, int score)
{
    if (score < best->score)
    {
        g_free(best->path);
        best->path = path;
        best->score = score;
    }
    else
    {
        g_free(path);
    }
}

static uint32_t icon_hash(const char *key)
{
    const signed char *p = (const signed char *)key;
    uint32_t h = (uint32_t)*p;
    if (h)
    {
        for (p += 1; *p; p++)
            h = (h << 5) - h + (uint32_t)*p;
    }
    return h;
}

static void cache_lookup(Theme *theme, Base *b, const char *name, int pixels, Best *best)
{
    const uint8_t *d = (const uint8_t *)g_mapped_file_get_contents(b->cache);
    uint32_t hash = be32(d + 4);
    if (!cache_ok(b, hash, 4))
        return;
    uint32_t buckets = be32(d + hash);
    if (buckets == 0 || !cache_ok(b, (guint64)hash + 4, (guint64)buckets * 4))
        return;
    uint32_t chain = be32(d + (size_t)hash + 4 + 4 * (size_t)(icon_hash(name) % buckets));
    for (int guard = 0; chain != 0xffffffff && guard < 10000; ++guard)
    {
        if (!cache_ok(b, chain, 12))
            return;
        uint32_t name_offset = be32(d + (size_t)chain + 4);
        if (cache_name_is(b, name_offset, name))
        {
            uint32_t list = be32(d + (size_t)chain + 8);
            if (!cache_ok(b, list, 4))
                return;
            uint32_t images = be32(d + list);
            if (!cache_ok(b, (guint64)list + 4, (guint64)images * 8))
                return;
            for (uint32_t i = 0; i < images; ++i)
            {
                const uint8_t *image = d + (size_t)list + 4 + 8 * (size_t)i;
                uint16_t dir = be16(image);
                uint16_t flags = be16(image + 2);
                if (dir >= b->cache_dirs || b->cache_map[dir] < 0)
                    continue;
                const Subdir *s = &g_array_index(theme->subdirs, Subdir, b->cache_map[dir]);
                if (flags & 4)  // a PNG
                    consider(best, g_strdup_printf("%s/%s/%s.png", b->path, s->name, name), fit(s, pixels, false));
                if (flags & 2)  // an SVG
                    consider(best, g_strdup_printf("%s/%s/%s.svg", b->path, s->name, name), fit(s, pixels, true));
            }
            return;
        }
        chain = be32(d + chain);
    }
}

static void folder_lookup(Theme *theme, Base *b, const char *name, int pixels, Best *best)
{
    for (guint i = 0; i < theme->subdirs->len; ++i)
    {
        const Subdir *s = &g_array_index(theme->subdirs, Subdir, i);
        const char *extensions[] = { "png", "svg" };
        for (int e = 0; e < 2; ++e)
        {
            int score = fit(s, pixels, e == 1);
            if (score >= best->score)
                continue;
            char *path = g_strdup_printf("%s/%s/%s.%s", b->path, s->name, name, extensions[e]);
            if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
                consider(best, path, score);
            else
                g_free(path);
        }
    }
}

static char *theme_lookup(Theme *theme, const char *name, int pixels)
{
    Best best = { NULL, INT_MAX };
    for (guint i = 0; i < theme->bases->len; ++i)
    {
        Base *b = &g_array_index(theme->bases, Base, i);
        if (b->cache)
            cache_lookup(theme, b, name, pixels, &best);
        else
            folder_lookup(theme, b, name, pixels, &best);
    }
    return best.path;
}

static char *lookup(const char *name, int pixels)
{
    if (name[0] == '/')
        return g_file_test(name, G_FILE_TEST_IS_REGULAR) ? g_strdup(name) : NULL;
    // As KIconLoader: each theme tries "a-b-c", then the more general "a-b"
    // and "a", before the theme it inherits from. So the Windows 7 theme's
    // own note wins over Breeze's exact "emblem-music-symbolic".
    for (guint t = 0; t < themes->len; ++t)
    {
        g_autofree char *current = g_strdup(name);
        while (true)
        {
            char *path = theme_lookup(g_ptr_array_index(themes, t), current, pixels);
            if (path)
                return path;
            char *dash = strrchr(current, '-');
            if (!dash || dash - current < 2)  // keeps "x-office"
                break;
            *dash = '\0';
        }
    }
    // Pictures outside any theme
    const char *const *data = g_get_system_data_dirs();
    for (int i = 0; data[i]; ++i)
    {
        const char *extensions[] = { "png", "svg" };
        for (int e = 0; e < 2; ++e)
        {
            char *path = g_strdup_printf("%s/pixmaps/%s.%s", data[i], name, extensions[e]);
            if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
                return path;
            g_free(path);
        }
    }
    return NULL;
}

static const char *icon_path(const char *name, int pixels)
{
    g_autofree char *key = g_strdup_printf("%s@%d", name, pixels);
    const char *path = g_hash_table_lookup(paths, key);
    if (!path)
    {
        char *found = lookup(name, pixels);
        g_debug("icon %s at %d px: %s", name, pixels, found ? found : "none");
        path = found ? found : g_strdup("");
        g_hash_table_insert(paths, g_steal_pointer(&key), (char *)path);
    }
    return *path ? path : NULL;
}

// --- Pictures

static cairo_surface_t *fit_picture(cairo_surface_t *source, int pixels)
{
    int w = cairo_image_surface_get_width(source), h = cairo_image_surface_get_height(source);
    if (w == pixels && h == pixels)
        return source;
    cairo_surface_t *fitted = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixels, pixels);
    cairo_t *cr = cairo_create(fitted);
    double k = (double)pixels / MAX(w, h);
    cairo_translate(cr, (pixels - w * k) / 2, (pixels - h * k) / 2);
    cairo_scale(cr, k, k);
    cairo_set_source_surface(cr, source, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(source);
    return fitted;
}

static cairo_surface_t *load_png(const char *path, int pixels)
{
    cairo_surface_t *surface = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS)
    {
        cairo_surface_destroy(surface);
        return NULL;
    }
    return fit_picture(surface, pixels);
}

static char *svg_cache_file(const char *svg, int pixels)
{
    struct stat st;
    long long mtime = stat(svg, &st) == 0 ? (long long)st.st_mtime : 0;
    g_autofree char *key = g_strdup_printf("%s:%lld:%d", svg, mtime, pixels);
    g_autofree char *sum = g_compute_checksum_for_string(G_CHECKSUM_SHA1, key, -1);
    g_autofree char *file = g_strconcat(sum, ".png", NULL);
    return cache_path("icons", file, NULL);
}

// may_draw: an SVG not in the cache yet is given to the helper
static void load_picture(Picture *p, const char *name, int pixels, bool may_draw)
{
    const char *path = icon_path(name, pixels);
    p->missing = true;
    if (!path)
        return;
    if (g_str_has_suffix(path, ".png"))
    {
        p->surface = load_png(path, pixels);
        p->missing = p->surface == NULL;
        return;
    }
    if (!g_str_has_suffix(path, ".svg") && !g_str_has_suffix(path, ".svgz"))
        return;
    g_autofree char *png = svg_cache_file(path, pixels);
    if (g_file_test(png, G_FILE_TEST_EXISTS))
    {
        p->surface = load_png(png, pixels);
        p->missing = p->surface == NULL;
        return;
    }
    if (!may_draw)
        return;  // the helper drew it and failed
    p->job = g_strdup_printf("I\t%s\t%s\t%d", path, png, pixels);
    p->missing = false;
    svg_queue(p->job);
}

static Picture *picture(const char *name, int size)
{
    if (!name || !*name)
        return NULL;
    int pixels = (int)lround(size * current_scale);
    g_autofree char *key = g_strdup_printf("%s@%d", name, pixels);
    Picture *p = g_hash_table_lookup(pictures, key);
    if (!p)
    {
        p = g_new0(Picture, 1);
        load_picture(p, name, pixels, true);
        g_hash_table_insert(pictures, g_steal_pointer(&key), p);
    }
    return p;
}

bool icon_paint(cairo_t *cr, const char *name, int size, double x, double y, double alpha)
{
    Picture *p = picture(name, size);
    if (!p || !p->surface)
        return false;
    cairo_save(cr);
    cairo_translate(cr, x, y);
    double k = (double)size / cairo_image_surface_get_width(p->surface);
    cairo_scale(cr, k, k);
    cairo_set_source_surface(cr, p->surface, 0, 0);
    if (alpha < 1)
        cairo_paint_with_alpha(cr, alpha);
    else
        cairo_paint(cr);
    cairo_restore(cr);
    return true;
}

bool icon_missing(const char *name, int size)
{
    Picture *p = picture(name, size);
    return !p || p->missing;
}

bool icon_exists(const char *name)
{
    return name && *name && icon_path(name, (int)lround(32 * current_scale)) != NULL;
}

static void picture_free(gpointer data)
{
    Picture *p = data;
    if (p->surface)
        cairo_surface_destroy(p->surface);
    g_free(p->job);
    g_free(p);
}

static void icons_rendered(void *data)
{
    bool any = false;
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, pictures);
    while (g_hash_table_iter_next(&iter, &key, &value))
    {
        Picture *p = value;
        // Not drawn yet, or drawn by a later batch
        if (!p->job || svg_pending(p->job))
            continue;
        g_clear_pointer(&p->job, g_free);
        // "name@pixels"
        g_autofree char *name = g_strdup(key);
        char *at = strrchr(name, '@');
        int pixels = atoi(at + 1);
        *at = '\0';
        load_picture(p, name, pixels, false);
        any |= p->surface != NULL;
    }
    if (any && ready_func)
        ready_func(ready_data);
}

void icons_trim(void)
{
    GHashTableIter iter;
    gpointer value;
    g_hash_table_iter_init(&iter, pictures);
    while (g_hash_table_iter_next(&iter, NULL, &value))
    {
        if (!((Picture *)value)->job)
            g_hash_table_iter_remove(&iter);
    }
}

void icons_set_scale(double scale)
{
    current_scale = scale;
}

void icons_init(double scale, void (*ready)(void *data), void *data)
{
    current_scale = scale;
    ready_func = ready;
    ready_data = data;
    themes = g_ptr_array_new();
    paths = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    pictures = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, picture_free);
    g_autofree char *theme = kde_icon_theme();
    theme_add(theme, 0);
    theme_add("hicolor", 0);
    for (guint i = 0; i < themes->len; ++i)
    {
        Theme *t = g_ptr_array_index(themes, i);
        for (guint j = 0; j < t->bases->len; ++j)
        {
            Base *b = &g_array_index(t->bases, Base, j);
            g_debug("icon theme %s: %s, %u folders, cache %s", t->name, b->path, t->subdirs->len, b->cache ? "used" : "not used");
        }
    }
    svg_listen(icons_rendered, NULL);
}
