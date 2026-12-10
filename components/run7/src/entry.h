// SPDX-License-Identifier: MIT
// Run7: the one-line text field: cursor, selection, words, clipboard, undo,
// and dots instead of the letters of a key.

#pragma once

#include "run7.h"
#include "wl.h"

#include <cairo.h>
#include <pango/pango.h>

typedef struct
{
    GString *text;
    int cursor, anchor;  // byte offsets; the selection is between them
    bool secret;
    double scroll;  // how far the text is moved left to keep the cursor in sight
    PangoLayout *layout;
    char *undo;
    int undo_cursor;
    int64_t edited_at;
    int64_t typed_at;  // the caret blinks again after typing
    int last_edit;     // the kind of the last change, for grouping undo
} Entry;

void entry_init(Entry *e);
const char *entry_text(Entry *e);
void entry_set_text(Entry *e, const char *text);
void entry_set_secret(Entry *e, bool secret);
void entry_select_all(Entry *e);
bool entry_has_selection(Entry *e);
void entry_insert(Entry *e, const char *text);
// True when the field took the key; changed tells whether the text changed
bool entry_key(Entry *e, Wl *wl, xkb_keysym_t sym, const char *text, unsigned mods, bool *changed);
// x from the field's left edge
void entry_click(Entry *e, double x, bool extend, int clicks);
void entry_drag(Entry *e, double x);
void entry_draw(Entry *e, cairo_t *cr, double x, double y, double w, double h, bool focused, bool caret);
// The text was laid out for another scale
void entry_relayout(Entry *e);
