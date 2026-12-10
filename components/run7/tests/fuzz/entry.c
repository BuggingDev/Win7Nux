// SPDX-License-Identifier: MIT
// Fuzz target: the search field's editing. The input is a list of steps
// (typing, keys, clicks, drawing); after each, the cursor and the selection
// must sit on character boundaries of valid UTF-8 text.

#include "engine.h"

#include "../../src/entry.c"

#include <xkbcommon/xkbcommon-keysyms.h>

// The clipboard is not under test
void wl_copy(Wl *wl, const char *text)
{
}

void wl_paste(Wl *wl)
{
}

static Entry entry;
static cairo_surface_t *surface;
static cairo_t *cr;

static const xkb_keysym_t Keys[] = { XKB_KEY_Left, XKB_KEY_Right, XKB_KEY_Home, XKB_KEY_End, XKB_KEY_BackSpace, XKB_KEY_Delete,
                                     XKB_KEY_Insert, XKB_KEY_a, XKB_KEY_c, XKB_KEY_x, XKB_KEY_v, XKB_KEY_z, XKB_KEY_Up,
                                     XKB_KEY_KP_Left, XKB_KEY_space, XKB_KEY_Return };
static const char *const Typed[] = { "a", "\xc4\xb1", "\xe2\x82\xac", "\xf0\x9f\x98\x80", " ", "-", "e\xcc\x81", "\xd8\xa8", "" };

const char *const fuzz_seeds[] = { "\x00\x05hello\x01\x00\x03\x01\x04\x02\x02\x10\x01\x03\x07", NULL };
const char *const fuzz_dictionary[] = { NULL };
const size_t fuzz_max_size = 512;

static void check(void)
{
    const GString *t = entry.text;
    if (!g_utf8_validate(t->str, (gssize)t->len, NULL))
        fuzz_fail("the field's text is not UTF-8");
    if (entry.cursor < 0 || entry.anchor < 0 || (size_t)entry.cursor > t->len || (size_t)entry.anchor > t->len)
        fuzz_fail("the cursor or the selection is outside the text");
    if (((size_t)entry.cursor < t->len && (t->str[entry.cursor] & 0xc0) == 0x80)
        || ((size_t)entry.anchor < t->len && (t->str[entry.anchor] & 0xc0) == 0x80))
        fuzz_fail("the cursor or the selection is inside a character");
}

void fuzz_init(void)
{
    draw_init();
    draw_set_scale(1);
    entry_init(&entry);
    surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 400, 40);
    cr = cairo_create(surface);
}

void fuzz_one(const uint8_t *data, size_t size)
{
    entry_set_text(&entry, "");
    entry_set_secret(&entry, false);
    size_t i = 0;
    while (i < size)
    {
        uint8_t step = data[i++];
        uint8_t a = i < size ? data[i] : 0, b = i + 1 < size ? data[i + 1] : 0;
        bool changed = false;
        switch (step % 9)
        {
            case 0:  // typed or pasted text
            {
                size_t n = MIN((size_t)a % 16, size - MIN(i + 1, size));
                g_autofree char *text = g_utf8_make_valid((const char *)data + MIN(i + 1, size), (gssize)n);
                entry_insert(&entry, text);
                i += 1 + n;
                break;
            }
            case 1:  // a key, with Shift, Ctrl or both
                entry_key(&entry, NULL, Keys[a % G_N_ELEMENTS(Keys)], Typed[b % G_N_ELEMENTS(Typed)], b & (MOD_SHIFT | MOD_CTRL),
                          &changed);
                i += 2;
                break;
            case 2:  // a click: once, twice, three times
                entry_click(&entry, a * 1.7 - 20, b & 1, 1 + b % 3);
                i += 2;
                break;
            case 3:
                entry_drag(&entry, a * 1.7 - 20);
                i += 1;
                break;
            case 4:
                entry_select_all(&entry);
                break;
            case 5:  // the API key's dots
                entry_set_secret(&entry, a & 1);
                i += 1;
                break;
            case 6:
                entry_draw(&entry, cr, 6, 2, 300 + a, 32, true, b & 1);
                i += 2;
                break;
            case 7:
                entry_relayout(&entry);
                break;
            case 8:  // a word typed fast
                for (int k = 0; k < a % 8; ++k)
                    entry_key(&entry, NULL, XKB_KEY_a, Typed[(b + k) % G_N_ELEMENTS(Typed)], 0, &changed);
                i += 2;
                break;
        }
        check();
    }
    entry_draw(&entry, cr, 6, 2, 300, 32, true, true);
}
