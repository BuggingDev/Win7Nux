// SPDX-License-Identifier: MIT
// Run7: text and colours. Pango lays out text in KDE's font; Windows 7's colours.

#pragma once

#include "run7.h"

#include <cairo.h>
#include <pango/pangocairo.h>

enum
{
    COLOR_TEXT = 0x000000,
    COLOR_HEADING = 0x1d3287,
    COLOR_BAND = 0xf1f5fb,
    COLOR_BAND_LINE = 0xcddbea,
    COLOR_PLACEHOLDER = 0x707070,
    COLOR_GRAY = 0x6d6d6d,
    COLOR_CATEGORY = 0x8a8a8a,
    COLOR_HINT = 0x9a9a9a,
    COLOR_ERROR = 0xb00000,
    COLOR_LINK = 0x0066cc,
    COLOR_SELECTION = 0x3399ff,
};

typedef enum
{
    FONT_BASE,
    FONT_TITLE,   // result titles, prompts
    FONT_FIELD,   // the search field
    FONT_PLACEHOLDER,
    FONT_BOLD,
    FONT_HEADING,
    FONT_MONO,
    FONT_COUNT,
} FontKind;

void draw_init(void);
// Text is hinted for the scale it is shown at; layouts made before need remaking
void draw_set_scale(double scale);

PangoContext *draw_context(void);
const PangoFontDescription *draw_font(FontKind kind);
// width < 0: one line as long as it is; else wrapped, or one line cut with … when ellipsize
PangoLayout *draw_layout(FontKind font, const char *text, int width, PangoEllipsizeMode ellipsize);
PangoLayout *draw_markup(FontKind font, const char *markup, int width);
void draw_text(cairo_t *cr, PangoLayout *layout, double x, double y, uint32_t rgb, double alpha);
int layout_width(PangoLayout *layout);
int layout_height(PangoLayout *layout);
void set_color(cairo_t *cr, uint32_t rgb, double alpha);
void rounded_rect(cairo_t *cr, double x, double y, double w, double h, double r);

static inline bool rects_meet(const cairo_rectangle_int_t *a, double x, double y, double w, double h)
{
    return !a || (x < a->x + a->width && x + w > a->x && y < a->y + a->height && y + h > a->y);
}
