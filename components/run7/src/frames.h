// SPDX-License-Identifier: MIT
// Run7: the frames of AeroThemePlasma's Start menu (SevenStart): its glass,
// its white panel, its search field and its highlighted item. Drawn from the
// theme's own SVG pieces, cached as PNG; plain stand-ins without the theme.

#pragma once

#include "run7.h"

#include <cairo.h>

typedef enum
{
    FRAME_GLASS,
    FRAME_MASK,  // the glass's outline, for the blur behind it
    FRAME_PANEL,
    FRAME_FIELD,
    FRAME_ITEM,
    FRAME_COUNT,
} FrameKind;

typedef struct
{
    double left, top, right, bottom;
} Margins;

// Loads the frames for this scale; changed is called when better pictures arrive
void frames_init(double scale, void (*changed)(void *data), void *data);
void frames_set_scale(double scale);

void frame_paint(cairo_t *cr, FrameKind kind, double x, double y, double width, double height, double alpha);
Margins frame_margins(FrameKind kind);
// The glass's shape at this size, as rectangles in surface coordinates
int frame_shape(int width, int height, cairo_rectangle_int_t **rects);
