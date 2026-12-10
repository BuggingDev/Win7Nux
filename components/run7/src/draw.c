// SPDX-License-Identifier: MIT

#include "draw.h"

#include "settings.h"

#include <string.h>

static PangoContext *context;
static PangoFontDescription *fonts[FONT_COUNT];

void draw_init(void)
{
    context = pango_font_map_create_context(pango_cairo_font_map_get_default());
    pango_cairo_context_set_resolution(context, 96);
    KdeFont kde = kde_font();
    PangoFontDescription *base = pango_font_description_new();
    pango_font_description_set_family(base, kde.family);
    pango_font_description_set_size(base, (int)(kde.points * PANGO_SCALE));
    g_free(kde.family);
    const double sizes[FONT_COUNT] = {
        [FONT_BASE] = 1.0, [FONT_TITLE] = 1.12, [FONT_FIELD] = 1.4, [FONT_PLACEHOLDER] = 1.4,
        [FONT_BOLD] = 1.0, [FONT_HEADING] = 1.15, [FONT_MONO] = 1.0,
    };
    for (int i = 0; i < FONT_COUNT; ++i)
    {
        fonts[i] = pango_font_description_copy(base);
        pango_font_description_set_size(fonts[i], (int)(pango_font_description_get_size(base) * sizes[i]));
    }
    pango_font_description_set_style(fonts[FONT_PLACEHOLDER], PANGO_STYLE_ITALIC);
    pango_font_description_set_weight(fonts[FONT_BOLD], PANGO_WEIGHT_BOLD);
    pango_font_description_set_weight(fonts[FONT_HEADING], PANGO_WEIGHT_BOLD);
    // KDE's fixed width font
    g_autofree char *fixed = kde_read("kdeglobals", "General", "fixed");
    g_auto(GStrv) fields = g_strsplit(fixed ? fixed : "monospace,9", ",", 3);
    // fontconfig's monospace when the named font is not installed
    g_autofree char *family = g_strconcat(fields[0] && *fields[0] ? fields[0] : "monospace", ",monospace", NULL);
    pango_font_description_set_family(fonts[FONT_MONO], family);
    double points = fields[0] && fields[1] ? g_ascii_strtod(fields[1], NULL) : 9;
    pango_font_description_set_size(fonts[FONT_MONO], (int)((points >= 5 && points <= 40 ? points : 9) * PANGO_SCALE));
    pango_font_description_free(base);
}

void draw_set_scale(double scale)
{
    PangoMatrix m = PANGO_MATRIX_INIT;
    pango_matrix_scale(&m, scale, scale);
    pango_context_set_matrix(context, &m);
}

PangoContext *draw_context(void)
{
    return context;
}

const PangoFontDescription *draw_font(FontKind kind)
{
    return fonts[kind];
}

PangoLayout *draw_layout(FontKind font, const char *text, int width, PangoEllipsizeMode ellipsize)
{
    PangoLayout *layout = pango_layout_new(context);
    pango_layout_set_font_description(layout, fonts[font]);
    pango_layout_set_text(layout, text ? text : "", -1);
    if (width >= 0)
    {
        pango_layout_set_width(layout, width * PANGO_SCALE);
        if (ellipsize != PANGO_ELLIPSIZE_NONE)
        {
            pango_layout_set_ellipsize(layout, ellipsize);
            pango_layout_set_single_paragraph_mode(layout, TRUE);
        }
        else
        {
            pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
        }
    }
    return layout;
}

PangoLayout *draw_markup(FontKind font, const char *markup, int width)
{
    PangoLayout *layout = draw_layout(font, NULL, width, PANGO_ELLIPSIZE_NONE);
    // What the markup cannot be parsed as is shown as it is
    if (pango_parse_markup(markup, -1, 0, NULL, NULL, NULL, NULL))
        pango_layout_set_markup(layout, markup, -1);
    else
        pango_layout_set_text(layout, markup, -1);
    return layout;
}

void draw_text(cairo_t *cr, PangoLayout *layout, double x, double y, uint32_t rgb, double alpha)
{
    set_color(cr, rgb, alpha);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, layout);
}

int layout_width(PangoLayout *layout)
{
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    return w;
}

int layout_height(PangoLayout *layout)
{
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    return h;
}

void set_color(cairo_t *cr, uint32_t rgb, double alpha)
{
    cairo_set_source_rgba(cr, ((rgb >> 16) & 0xff) / 255.0, ((rgb >> 8) & 0xff) / 255.0, (rgb & 0xff) / 255.0, alpha);
}

void rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}
