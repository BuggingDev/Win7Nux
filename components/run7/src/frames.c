// SPDX-License-Identifier: MIT

#include "frames.h"

#include "svg.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// Where AeroThemePlasma installs the pictures of its Start menu
#define PICTURES "/usr/share/plasma/plasmoids/io.gitgud.wackyideas.SevenStart/contents/ui/svgs/"

enum
{
    TOPLEFT,
    TOP,
    TOPRIGHT,
    LEFT,
    CENTER,
    RIGHT,
    BOTTOMLEFT,
    BOTTOM,
    BOTTOMRIGHT,
};

static const char *const Pieces[9] = { "topleft", "top", "topright", "left", "center", "right", "bottomleft", "bottom", "bottomright" };

static const struct
{
    const char *file;
    const char *prefix;
    const char *name;
    Margins plain;  // without the theme
} Sources[FRAME_COUNT] = {
    [FRAME_GLASS] = { "dialog.svgz", "-", "glass", { 7, 7, 7, 7 } },
    [FRAME_MASK] = { "dialog.svgz", "mask", "glass-mask", { 7, 7, 7, 7 } },
    [FRAME_PANEL] = { "background.svg", "-", "panel", { 2, 2, 2, 2 } },
    [FRAME_FIELD] = { "lineedit.svg", "focus", "field", { 3, 3, 3, 3 } },
    [FRAME_ITEM] = { "menuitem.svg", "hover", "item", { 2, 2, 2, 2 } },
};

typedef struct
{
    cairo_surface_t *pieces[9];
    double scale;       // the scale the pieces were drawn for
    double margins[4];  // from the picture's hints, -1 for none
    bool stretch, tile, loaded;
    char *job;  // the helper's job while its pieces are being drawn
} Frame;

static Frame frames[FRAME_COUNT];
static double current_scale = 1;
static void (*changed_func)(void *data);
static void *changed_data;

static char *frame_dir(FrameKind kind, double scale)
{
    char name[16];
    snprintf(name, sizeof name, "%d", (int)lround(scale * 100));
    return cache_path("frames", name, Sources[kind].name, NULL);
}

static char *frame_svg(FrameKind kind)
{
    return g_strconcat(PICTURES, Sources[kind].file, NULL);
}

static void frame_clear(Frame *f)
{
    for (int i = 0; i < 9; ++i)
        g_clear_pointer(&f->pieces[i], cairo_surface_destroy);
    f->loaded = false;
}

static bool frame_load(FrameKind kind, double scale)
{
    g_autofree char *svg = frame_svg(kind);
    g_autofree char *dir = frame_dir(kind, scale);
    g_autofree char *info_path = g_build_filename(dir, "info", NULL);
    g_autofree char *info = NULL;
    if (!g_file_test(svg, G_FILE_TEST_EXISTS) || !cache_fresh(info_path, svg)
        || !g_file_get_contents(info_path, &info, NULL, NULL))
        return false;
    Frame loaded = { .scale = scale, .margins = { -1, -1, -1, -1 } };
    int stretch = 1, tile = 0;
    sscanf(info, "margins %lf %lf %lf %lf\nstretch %d\ntile %d", &loaded.margins[0], &loaded.margins[1], &loaded.margins[2],
           &loaded.margins[3], &stretch, &tile);
    loaded.stretch = stretch;
    loaded.tile = tile;
    int found = 0;
    for (int i = 0; i < 9; ++i)
    {
        g_autofree char *png = g_strdup_printf("%s/%s.png", dir, Pieces[i]);
        if (!g_file_test(png, G_FILE_TEST_EXISTS))
            continue;
        cairo_surface_t *piece = cairo_image_surface_create_from_png(png);
        if (cairo_surface_status(piece) != CAIRO_STATUS_SUCCESS)
        {
            cairo_surface_destroy(piece);
            continue;
        }
        loaded.pieces[i] = piece;
        ++found;
    }
    if (found == 0)
        return false;
    loaded.loaded = true;
    loaded.job = frames[kind].job;
    frame_clear(&frames[kind]);
    frames[kind] = loaded;
    return true;
}

static void frames_rendered(void *data)
{
    bool changed = false;
    for (int kind = 0; kind < FRAME_COUNT; ++kind)
    {
        Frame *f = &frames[kind];
        // A job of the next batch is still to come
        if (!f->job || svg_pending(f->job))
            continue;
        g_clear_pointer(&f->job, g_free);
        changed |= frame_load(kind, current_scale);
    }
    if (changed && changed_func)
        changed_func(changed_data);
}

void frames_set_scale(double scale)
{
    current_scale = scale;
    for (int kind = 0; kind < FRAME_COUNT; ++kind)
    {
        Frame *f = &frames[kind];
        if ((f->loaded && fabs(f->scale - scale) < 0.001) || frame_load(kind, scale))
            continue;
        g_autofree char *svg = frame_svg(kind);
        if (!g_file_test(svg, G_FILE_TEST_EXISTS))
            continue;
        // Drawn in the background; until then the frames of another scale or the stand-ins
        g_autofree char *dir = frame_dir(kind, scale);
        g_free(f->job);
        f->job = g_strdup_printf("F\t%s\t%s\t%s\t%.4f", svg, Sources[kind].prefix, dir, scale);
        svg_queue(f->job);
    }
}

void frames_init(double scale, void (*changed)(void *data), void *data)
{
    changed_func = changed;
    changed_data = data;
    svg_listen(frames_rendered, NULL);
    frames_set_scale(scale);
}

static int piece_width(Frame *f, int a, int b)
{
    cairo_surface_t *s = f->pieces[a] ? f->pieces[a] : f->pieces[b];
    return s ? cairo_image_surface_get_width(s) : 0;
}

static int piece_height(Frame *f, int a, int b)
{
    cairo_surface_t *s = f->pieces[a] ? f->pieces[a] : f->pieces[b];
    return s ? cairo_image_surface_get_height(s) : 0;
}

Margins frame_margins(FrameKind kind)
{
    Frame *f = &frames[kind];
    if (!f->loaded)
        return Sources[kind].plain;
    double borders[4] = {
        piece_width(f, LEFT, TOPLEFT) / f->scale,
        piece_height(f, TOP, TOPLEFT) / f->scale,
        piece_width(f, RIGHT, TOPRIGHT) / f->scale,
        piece_height(f, BOTTOM, BOTTOMLEFT) / f->scale,
    };
    double m[4];
    for (int i = 0; i < 4; ++i)
        m[i] = f->margins[i] >= 0 ? f->margins[i] : borders[i];
    return (Margins) { m[0], m[1], m[2], m[3] };
}

// One piece into a rectangle of device pixels: stretched, or tiled at its own size
static void paint_piece(cairo_t *cr, cairo_surface_t *piece, double x, double y, double w, double h, bool tile, double k)
{
    if (!piece || w <= 0 || h <= 0)
        return;
    int pw = cairo_image_surface_get_width(piece), ph = cairo_image_surface_get_height(piece);
    cairo_pattern_t *pattern = cairo_pattern_create_for_surface(piece);
    cairo_matrix_t m;
    if (tile)
    {
        cairo_matrix_init_scale(&m, 1 / k, 1 / k);
        cairo_pattern_set_extend(pattern, CAIRO_EXTEND_REPEAT);
    }
    else
    {
        cairo_matrix_init_scale(&m, pw / w, ph / h);
        cairo_pattern_set_extend(pattern, CAIRO_EXTEND_PAD);
    }
    cairo_matrix_translate(&m, -x, -y);
    cairo_pattern_set_matrix(pattern, &m);
    cairo_set_source(cr, pattern);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
    cairo_pattern_destroy(pattern);
}

static void paint_pieces(cairo_t *cr, Frame *f, double x, double y, double w, double h, double k)
{
    double l = piece_width(f, LEFT, TOPLEFT) * k, r = piece_width(f, RIGHT, TOPRIGHT) * k;
    double t = piece_height(f, TOP, TOPLEFT) * k, b = piece_height(f, BOTTOM, BOTTOMLEFT) * k;
    // A frame smaller than its borders: they shrink
    if (l + r > w)
    {
        double s = w / (l + r);
        l *= s;
        r *= s;
    }
    if (t + b > h)
    {
        double s = h / (t + b);
        t *= s;
        b *= s;
    }
    bool tile_borders = !f->stretch;
    paint_piece(cr, f->pieces[TOPLEFT], x, y, l, t, false, k);
    paint_piece(cr, f->pieces[TOP], x + l, y, w - l - r, t, tile_borders, k);
    paint_piece(cr, f->pieces[TOPRIGHT], x + w - r, y, r, t, false, k);
    paint_piece(cr, f->pieces[LEFT], x, y + t, l, h - t - b, tile_borders, k);
    paint_piece(cr, f->pieces[CENTER], x + l, y + t, w - l - r, h - t - b, f->tile, k);
    paint_piece(cr, f->pieces[RIGHT], x + w - r, y + t, r, h - t - b, tile_borders, k);
    paint_piece(cr, f->pieces[BOTTOMLEFT], x, y + h - b, l, b, false, k);
    paint_piece(cr, f->pieces[BOTTOM], x + l, y + h - b, w - l - r, b, tile_borders, k);
    paint_piece(cr, f->pieces[BOTTOMRIGHT], x + w - r, y + h - b, r, b, false, k);
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

// Stand-ins in Windows 7's colours, for a desktop without AeroThemePlasma
static void paint_plain(cairo_t *cr, FrameKind kind, double x, double y, double w, double h)
{
    x += 0.5;
    y += 0.5;
    w -= 1;
    h -= 1;
    cairo_set_line_width(cr, 1);
    switch (kind)
    {
        case FRAME_GLASS:
        case FRAME_MASK:
            rounded(cr, x, y, w, h, 6);
            cairo_set_source_rgba(cr, 0x40 / 255.0, 0x66 / 255.0, 0x99 / 255.0, 200 / 255.0);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 0, 0, 0, 120 / 255.0);
            break;
        case FRAME_PANEL:
            rounded(cr, x, y, w, h, 3);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 0, 0, 0, 0x44 / 255.0);
            break;
        case FRAME_FIELD:
            rounded(cr, x, y, w, h, 2);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0xab / 255.0, 0xad / 255.0, 0xb3 / 255.0);
            break;
        case FRAME_ITEM:
        {
            rounded(cr, x, y, w, h, 3);
            cairo_pattern_t *fill = cairo_pattern_create_linear(0, y, 0, y + h);
            cairo_pattern_add_color_stop_rgb(fill, 0, 0xfa / 255.0, 0xfb / 255.0, 0xfd / 255.0);
            cairo_pattern_add_color_stop_rgb(fill, 1, 0xeb / 255.0, 0xf3 / 255.0, 0xfd / 255.0);
            cairo_set_source(cr, fill);
            cairo_fill_preserve(cr);
            cairo_pattern_destroy(fill);
            cairo_set_source_rgb(cr, 0xb8 / 255.0, 0xd6 / 255.0, 0xfb / 255.0);
            break;
        }
        default:
            return;
    }
    cairo_stroke(cr);
}

void frame_paint(cairo_t *cr, FrameKind kind, double x, double y, double width, double height, double alpha)
{
    if (width < 1 || height < 1 || alpha <= 0)
        return;
    Frame *f = &frames[kind];
    cairo_save(cr);
    double x0 = x, y0 = y, x1 = x + width, y1 = y + height;
    if (f->loaded)
    {
        // The pieces are pixel pictures: drawn on whole device pixels
        cairo_user_to_device(cr, &x0, &y0);
        cairo_user_to_device(cr, &x1, &y1);
        x0 = round(x0);
        y0 = round(y0);
        x1 = round(x1);
        y1 = round(y1);
        cairo_identity_matrix(cr);
    }
    if (alpha < 1)
    {
        cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
        cairo_clip(cr);
        cairo_push_group(cr);
    }
    // The pieces may be of another scale while the right ones are drawn
    if (f->loaded)
        paint_pieces(cr, f, x0, y0, x1 - x0, y1 - y0, current_scale / f->scale);
    else
        paint_plain(cr, kind, x0, y0, x1 - x0, y1 - y0);
    if (alpha < 1)
    {
        cairo_pop_group_to_source(cr);
        cairo_paint_with_alpha(cr, alpha);
    }
    cairo_restore(cr);
}

// The rows of a corner's picture that are covered, as rectangles
static void corner_shape(GArray *rects, cairo_surface_t *piece, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0)
        return;
    if (!piece)
    {
        cairo_rectangle_int_t all = { x, y, w, h };
        g_array_append_val(rects, all);
        return;
    }
    cairo_surface_flush(piece);
    const uint8_t *data = cairo_image_surface_get_data(piece);
    int pw = cairo_image_surface_get_width(piece), ph = cairo_image_surface_get_height(piece);
    int stride = cairo_image_surface_get_stride(piece);
    for (int row = 0; row < h; ++row)
    {
        int py = MIN(ph - 1, (int)((row + 0.5) * ph / h));
        int first = -1, last = -1;
        for (int col = 0; col < w; ++col)
        {
            int px = MIN(pw - 1, (int)((col + 0.5) * pw / w));
            uint32_t pixel = *(const uint32_t *)(data + py * stride + px * 4);
            if ((pixel >> 24) >= 128)
            {
                if (first < 0)
                    first = col;
                last = col;
            }
        }
        if (first < 0)
            continue;
        cairo_rectangle_int_t span = { x + first, y + row, last - first + 1, 1 };
        // Rows alike join into one rectangle
        if (rects->len > 0)
        {
            cairo_rectangle_int_t *before = &g_array_index(rects, cairo_rectangle_int_t, rects->len - 1);
            if (before->x == span.x && before->width == span.width && before->y + before->height == span.y)
            {
                before->height += 1;
                continue;
            }
        }
        g_array_append_val(rects, span);
    }
}

int frame_shape(int width, int height, cairo_rectangle_int_t **out)
{
    GArray *rects = g_array_new(FALSE, FALSE, sizeof(cairo_rectangle_int_t));
    Frame *f = frames[FRAME_MASK].loaded ? &frames[FRAME_MASK] : (frames[FRAME_GLASS].loaded ? &frames[FRAME_GLASS] : NULL);
    if (!f)
    {
        cairo_rectangle_int_t all = { 0, 0, width, height };
        g_array_append_val(rects, all);
    }
    else
    {
        int l = (int)lround(piece_width(f, LEFT, TOPLEFT) / f->scale), r = (int)lround(piece_width(f, RIGHT, TOPRIGHT) / f->scale);
        int t = (int)lround(piece_height(f, TOP, TOPLEFT) / f->scale), b = (int)lround(piece_height(f, BOTTOM, BOTTOMLEFT) / f->scale);
        l = MIN(l, width / 2);
        r = MIN(r, width / 2);
        t = MIN(t, height / 2);
        b = MIN(b, height / 2);
        corner_shape(rects, f->pieces[TOPLEFT], 0, 0, l, t);
        corner_shape(rects, f->pieces[TOPRIGHT], width - r, 0, r, t);
        cairo_rectangle_int_t middle[3] = {
            { l, 0, width - l - r, height },
            { 0, t, l, height - t - b },
            { width - r, t, r, height - t - b },
        };
        g_array_append_vals(rects, middle, 3);
        corner_shape(rects, f->pieces[BOTTOMLEFT], 0, height - b, l, b);
        corner_shape(rects, f->pieces[BOTTOMRIGHT], width - r, height - b, r, b);
    }
    int count = (int)rects->len;
    *out = (cairo_rectangle_int_t *)g_array_free(rects, FALSE);
    return count;
}
