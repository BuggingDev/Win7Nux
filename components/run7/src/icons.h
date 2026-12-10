// SPDX-License-Identifier: MIT
// Run7: icons of the user's icon theme (freedesktop.org lookup, with GTK's
// icon-theme.cache files when they are there). PNG pictures load directly;
// SVG ones are drawn once by the helper process into ~/.cache/run7.

#pragma once

#include "run7.h"

#include <cairo.h>

void icons_init(double scale, void (*ready)(void *data), void *data);
void icons_set_scale(double scale);

// Draws the icon at x, y, size surface units square. False when there is no
// such icon, or while its picture is being drawn.
bool icon_paint(cairo_t *cr, const char *name, int size, double x, double y, double alpha);
// True when the theme has no such icon (not while its picture is being drawn)
bool icon_missing(const char *name, int size);
bool icon_exists(const char *name);
// Frees the pictures; the lookups stay
void icons_trim(void);
