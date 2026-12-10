// SPDX-License-Identifier: MIT

#include "svg.h"

#include <cairo.h>
#include <dlfcn.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

// --- The launcher's side

typedef struct
{
    void (*done)(void *data);
    void *data;
} Listener;

static GString *queued;  // the next batch
static GBytes *batch;    // the jobs the running helper draws
static GArray *listeners;
static bool running;
static guint starting;

static gboolean helper_start(gpointer data);

static void helper_finished(GObject *object, GAsyncResult *result, gpointer data)
{
    GSubprocess *helper = G_SUBPROCESS(object);
    g_autoptr(GError) error = NULL;
    if (!g_subprocess_communicate_finish(helper, result, NULL, NULL, &error))
        g_warning("the SVG helper failed: %s", error->message);
    g_object_unref(helper);
    running = false;
    g_clear_pointer(&batch, g_bytes_unref);
    for (guint i = 0; listeners && i < listeners->len; ++i)
    {
        Listener *l = &g_array_index(listeners, Listener, i);
        l->done(l->data);
    }
    if (queued && queued->len && !starting)
        starting = g_idle_add(helper_start, NULL);
}

static gboolean helper_start(gpointer data)
{
    starting = 0;
    if (running || !queued || !queued->len)
        return G_SOURCE_REMOVE;
    g_autoptr(GError) error = NULL;
    // The same program, which may have been replaced on disk since it started
    GSubprocess *helper = g_subprocess_new(G_SUBPROCESS_FLAGS_STDIN_PIPE, &error, "/proc/self/exe", "--render", NULL);
    GBytes *input = g_string_free_to_bytes(queued);
    queued = NULL;
    if (!helper)
    {
        g_warning("cannot start the SVG helper: %s", error->message);
        g_bytes_unref(input);
        return G_SOURCE_REMOVE;
    }
    running = true;
    batch = input;
    g_subprocess_communicate_async(helper, input, NULL, helper_finished, NULL);
    return G_SOURCE_REMOVE;
}

void svg_queue(const char *job)
{
    // The same job twice is drawn once
    if (svg_pending(job))
        return;
    if (!queued)
        queued = g_string_new(NULL);
    g_string_append(queued, job);
    g_string_append_c(queued, '\n');
    if (!running && !starting)
        starting = g_idle_add(helper_start, NULL);
}

bool svg_pending(const char *job)
{
    g_autofree char *line = g_strconcat(job, "\n", NULL);
    if (queued && strstr(queued->str, line))
        return true;
    gsize size = 0;
    const char *jobs = batch ? g_bytes_get_data(batch, &size) : NULL;
    return jobs && memmem(jobs, size, line, strlen(line)) != NULL;
}

void svg_listen(void (*done)(void *data), void *data)
{
    if (!listeners)
        listeners = g_array_new(FALSE, FALSE, sizeof(Listener));
    Listener l = { done, data };
    g_array_append_val(listeners, l);
}

char *cache_path(const char *first, ...)
{
    va_list args;
    va_start(args, first);
    GPtrArray *parts = g_ptr_array_new();
    g_ptr_array_add(parts, (char *)g_get_user_cache_dir());
    g_ptr_array_add(parts, "run7");
    for (const char *part = first; part; part = va_arg(args, const char *))
        g_ptr_array_add(parts, (char *)part);
    g_ptr_array_add(parts, NULL);
    va_end(args);
    char *path = g_build_filenamev((char **)parts->pdata);
    g_ptr_array_free(parts, TRUE);
    return path;
}

bool cache_fresh(const char *file, const char *source)
{
    struct stat cached, original;
    if (stat(file, &cached) != 0)
        return false;
    return stat(source, &original) != 0 || cached.st_mtime >= original.st_mtime;
}

// --- The helper's side: librsvg, loaded only here

typedef struct
{
    double x, y, width, height;
} RsvgRect;

typedef struct
{
    double length;
    int unit;
} RsvgLength;

typedef struct _RsvgHandle RsvgHandle;

typedef struct
{
    RsvgHandle *(*new_from_file)(const char *file, GError **error);
    gboolean (*intrinsic_size)(RsvgHandle *handle, double *width, double *height);
    void (*intrinsic_dimensions)(RsvgHandle *handle, gboolean *has_width, RsvgLength *width, gboolean *has_height,
                                 RsvgLength *height, gboolean *has_viewbox, RsvgRect *viewbox);
    gboolean (*has_sub)(RsvgHandle *handle, const char *id);
    gboolean (*geometry)(RsvgHandle *handle, const char *id, const RsvgRect *viewport, RsvgRect *ink, RsvgRect *logical,
                         GError **error);
    gboolean (*render_layer)(RsvgHandle *handle, cairo_t *cr, const char *id, const RsvgRect *viewport, GError **error);
    gboolean (*render_document)(RsvgHandle *handle, cairo_t *cr, const RsvgRect *viewport, GError **error);
} Rsvg;

static const char *const Pieces[9] = { "topleft", "top", "topright", "left", "center", "right", "bottomleft", "bottom", "bottomright" };
static const char *const Sides[4] = { "left", "top", "right", "bottom" };

static void write_png(cairo_surface_t *surface, const char *path)
{
    g_autofree char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    g_autofree char *temporary = g_strdup_printf("%s.%d.tmp", path, (int)getpid());
    if (cairo_surface_write_to_png(surface, temporary) == CAIRO_STATUS_SUCCESS)
        g_rename(temporary, path);
    else
        g_unlink(temporary);
}

static void render_icon(Rsvg *r, const char *svg, const char *png, int pixels)
{
    if (pixels < 1 || pixels > 1024)
        return;
    RsvgHandle *handle = r->new_from_file(svg, NULL);
    if (!handle)
        return;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pixels, pixels);
    cairo_t *cr = cairo_create(surface);
    RsvgRect viewport = { 0, 0, pixels, pixels };
    if (r->render_document(handle, cr, &viewport, NULL))
        write_png(surface, png);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    g_object_unref(handle);
}

// Plasma's pictures are drawn on a pixel grid, with rounding errors
static double snap(double v)
{
    return fabs(v - round(v)) < 0.01 ? round(v) : v;
}

static char *element(const char *prefix, const char *name)
{
    return *prefix ? g_strdup_printf("#%s-%s", prefix, name) : g_strdup_printf("#%s", name);
}

static void render_frame(Rsvg *r, const char *svg, const char *prefix, const char *dir, double scale)
{
    if (scale < 0.5 || scale > 8)
        return;
    RsvgHandle *handle = r->new_from_file(svg, NULL);
    if (!handle)
        return;
    double width = 0, height = 0;
    if (!r->intrinsic_size(handle, &width, &height))
    {
        gboolean has_width, has_height, has_viewbox;
        RsvgLength w, h;
        RsvgRect box = { 0 };
        r->intrinsic_dimensions(handle, &has_width, &w, &has_height, &h, &has_viewbox, &box);
        width = box.width;
        height = box.height;
    }
    RsvgRect viewport = { 0, 0, width, height };
    if (strcmp(prefix, "-") == 0)
        prefix = "";
    g_mkdir_with_parents(dir, 0700);
    GString *info = g_string_new(NULL);
    for (int i = 0; i < 9; ++i)
    {
        g_autofree char *id = element(prefix, Pieces[i]);
        RsvgRect ink, logical;
        if (!r->has_sub(handle, id) || !r->geometry(handle, id, &viewport, &ink, &logical, NULL) || logical.width <= 0
            || logical.height <= 0)
            continue;
        int pw = MAX(1, (int)lround(snap(logical.width) * scale));
        int ph = MAX(1, (int)lround(snap(logical.height) * scale));
        cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
        cairo_t *cr = cairo_create(surface);
        cairo_scale(cr, pw / logical.width, ph / logical.height);
        cairo_translate(cr, -logical.x, -logical.y);
        r->render_layer(handle, cr, id, &viewport, NULL);
        cairo_destroy(cr);
        g_autofree char *png = g_strdup_printf("%s/%s.png", dir, Pieces[i]);
        write_png(surface, png);
        cairo_surface_destroy(surface);
        g_debug("%s %s: %.2f,%.2f %.2fx%.2f (ink %.2fx%.2f)", svg, id, logical.x, logical.y, logical.width, logical.height,
                ink.width, ink.height);
    }
    // Where the content starts inside the frame, in the picture's units
    g_string_append(info, "margins");
    for (int i = 0; i < 4; ++i)
    {
        g_autofree char *name = g_strdup_printf("hint-%s-margin", Sides[i]);
        g_autofree char *id = element(prefix, name);
        RsvgRect ink, logical;
        double margin = -1;
        if (r->has_sub(handle, id) && r->geometry(handle, id, &viewport, &ink, &logical, NULL))
            margin = snap(i % 2 == 0 ? logical.width : logical.height);
        g_string_append_printf(info, " %.3f", margin);
    }
    g_autofree char *stretch = element(prefix, "hint-stretch-borders");
    g_autofree char *tile = element(prefix, "hint-tile-center");
    g_string_append_printf(info, "\nstretch %d\ntile %d\n", r->has_sub(handle, "#hint-stretch-borders") || r->has_sub(handle, stretch),
                           r->has_sub(handle, "#hint-tile-center") || r->has_sub(handle, tile));
    g_autofree char *path = g_strdup_printf("%s/info", dir);
    g_file_set_contents(path, info->str, info->len, NULL);
    g_string_free(info, TRUE);
    g_object_unref(handle);
}

int svg_main(void)
{
    void *library = dlopen("librsvg-2.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!library)
    {
        g_printerr("run7: librsvg is missing: %s\n", dlerror());
        return 1;
    }
    Rsvg r = {
        .new_from_file = dlsym(library, "rsvg_handle_new_from_file"),
        .intrinsic_size = dlsym(library, "rsvg_handle_get_intrinsic_size_in_pixels"),
        .intrinsic_dimensions = dlsym(library, "rsvg_handle_get_intrinsic_dimensions"),
        .has_sub = dlsym(library, "rsvg_handle_has_sub"),
        .geometry = dlsym(library, "rsvg_handle_get_geometry_for_layer"),
        .render_layer = dlsym(library, "rsvg_handle_render_layer"),
        .render_document = dlsym(library, "rsvg_handle_render_document"),
    };
    if (!r.new_from_file || !r.intrinsic_size || !r.intrinsic_dimensions || !r.has_sub || !r.geometry || !r.render_layer
        || !r.render_document)
    {
        g_printerr("run7: librsvg is older than 2.52\n");
        return 1;
    }
    char line[8192];
    while (fgets(line, sizeof line, stdin))
    {
        g_strchomp(line);
        g_auto(GStrv) f = g_strsplit(line, "\t", 6);
        guint n = g_strv_length(f);
        if (n == 4 && strcmp(f[0], "I") == 0)
            render_icon(&r, f[1], f[2], atoi(f[3]));
        else if (n == 5 && strcmp(f[0], "F") == 0)
            render_frame(&r, f[1], f[2], f[3], g_ascii_strtod(f[4], NULL));
    }
    return 0;
}
