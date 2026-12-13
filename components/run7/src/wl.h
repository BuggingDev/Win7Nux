// SPDX-License-Identifier: MIT
// Run7: the Wayland side. One layer-shell surface (KWin gives it AeroThemePlasma's
// popup fade), drawn with cairo into shared memory, with KWin's blur behind it.

#pragma once

#include "run7.h"

#include <cairo.h>
#include <xkbcommon/xkbcommon.h>

enum
{
    MOD_SHIFT = 1,
    MOD_CTRL = 2,
    MOD_ALT = 4,
    MOD_SUPER = 8,
};

typedef enum
{
    CURSOR_DEFAULT,
    CURSOR_TEXT,
    CURSOR_POINTER,
} WlCursor;

typedef struct Wl Wl;

typedef struct
{
    void (*configure)(void *data, int width, int height);  // draw at this size now
    void (*frame)(void *data);                              // the compositor shows the last frame: time for the next
    void (*closed)(void *data);                             // the compositor took the surface away
    void (*focus)(void *data, bool focused);
    void (*key)(void *data, xkb_keysym_t sym, const char *text, unsigned mods);
    void (*motion)(void *data, double x, double y);
    void (*button)(void *data, double x, double y, unsigned button, bool pressed);
    void (*leave)(void *data);
    void (*scroll)(void *data, int steps);
    void (*paste)(void *data, const char *text);
    void (*rescale)(void *data);
    void (*lost)(void *data);                               // the compositor is gone
} WlHandler;

typedef void (*WlTokenFunc)(const char *token, void *data);

// NULL without a Wayland compositor that has the layer-shell protocol
Wl *wl_new(const WlHandler *handler, void *data);

// Shown at the top of the active screen, top_fraction of its height down
void wl_show(Wl *wl, int width, int height, double top_fraction);
void wl_hide(Wl *wl);
void wl_resize(Wl *wl, int width, int height);
bool wl_shown(Wl *wl);
bool wl_configured(Wl *wl);
bool wl_focused(Wl *wl);
void wl_stop_repeat(Wl *wl);

// Drawing: a cairo context in surface coordinates on a free buffer, or NULL
// when none is free. keeps is true when the buffer holds the last frame, so
// only what changed needs drawing. damage NULL: all of it changed.
cairo_t *wl_draw_begin(Wl *wl, bool *keeps);
void wl_draw_end(Wl *wl, cairo_t *cr, const cairo_rectangle_int_t *damage);
bool wl_frame_pending(Wl *wl);
// The frame handler is called at the screen's next refresh
void wl_request_frame(Wl *wl);

void wl_set_blur(Wl *wl, const cairo_rectangle_int_t *rects, int count);
void wl_set_opaque(Wl *wl, const cairo_rectangle_int_t *rect);
void wl_set_cursor(Wl *wl, WlCursor cursor);
double wl_scale(Wl *wl);

void wl_copy(Wl *wl, const char *text);
void wl_paste(Wl *wl);
typedef void (*WlClipboardFunc)(void *data, const char *text);
void wl_read_clipboard(Wl *wl, WlClipboardFunc done, void *data);
// A token that lets a started program take the focus; NULL when there is none
void wl_activation_token(Wl *wl, WlTokenFunc done, void *data);
