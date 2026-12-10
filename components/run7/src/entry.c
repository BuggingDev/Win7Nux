// SPDX-License-Identifier: MIT

#include "entry.h"

#include "draw.h"

#include <math.h>
#include <string.h>

#define DOT "\xe2\x97\x8f"  // ●, three bytes

enum
{
    EDIT_NONE,
    EDIT_TYPE,
    EDIT_DELETE,
    EDIT_OTHER,
};

void entry_init(Entry *e)
{
    *e = (Entry) { .text = g_string_new(NULL) };
}

const char *entry_text(Entry *e)
{
    return e->text->str;
}

static void forget_layout(Entry *e)
{
    g_clear_object(&e->layout);
}

void entry_relayout(Entry *e)
{
    forget_layout(e);
}

static void remember(Entry *e, int kind)
{
    // Typing in one go is undone at once
    int64_t now = now_ms();
    if (kind != e->last_edit || kind == EDIT_OTHER || now - e->edited_at > 1500)
    {
        g_free(e->undo);
        e->undo = g_strdup(e->text->str);
        e->undo_cursor = e->cursor;
    }
    e->last_edit = kind;
    e->edited_at = now;
}

void entry_set_text(Entry *e, const char *text)
{
    g_string_assign(e->text, text ? text : "");
    e->cursor = e->anchor = (int)e->text->len;
    e->scroll = 0;
    e->last_edit = EDIT_NONE;
    g_clear_pointer(&e->undo, g_free);
    forget_layout(e);
}

void entry_set_secret(Entry *e, bool secret)
{
    if (e->secret == secret)
        return;
    e->secret = secret;
    forget_layout(e);
}

void entry_select_all(Entry *e)
{
    e->anchor = 0;
    e->cursor = (int)e->text->len;
}

bool entry_has_selection(Entry *e)
{
    return e->cursor != e->anchor;
}

static void delete_selection(Entry *e)
{
    int start = MIN(e->cursor, e->anchor), end = MAX(e->cursor, e->anchor);
    g_string_erase(e->text, start, end - start);
    e->cursor = e->anchor = start;
}

void entry_insert(Entry *e, const char *text)
{
    // One line: line breaks of pasted text become spaces
    g_autofree char *line = g_strdup(text);
    g_strdelimit(line, "\r\n\t", ' ');
    remember(e, EDIT_OTHER);
    if (entry_has_selection(e))
        delete_selection(e);
    g_string_insert(e->text, e->cursor, line);
    e->cursor = e->anchor = e->cursor + (int)strlen(line);
    e->typed_at = now_ms();
    forget_layout(e);
}

static int previous_char(Entry *e, int at)
{
    if (at <= 0)
        return 0;
    return (int)(g_utf8_find_prev_char(e->text->str, e->text->str + at) - e->text->str);
}

static int next_char(Entry *e, int at)
{
    if (at >= (int)e->text->len)
        return (int)e->text->len;
    return (int)(g_utf8_next_char(e->text->str + at) - e->text->str);
}

static bool word_char(Entry *e, int at)
{
    gunichar c = g_utf8_get_char(e->text->str + at);
    return g_unichar_isalnum(c) || c == '_';
}

static int previous_word(Entry *e, int at)
{
    if (e->secret)
        return 0;
    while (at > 0 && !word_char(e, previous_char(e, at)))
        at = previous_char(e, at);
    while (at > 0 && word_char(e, previous_char(e, at)))
        at = previous_char(e, at);
    return at;
}

static int next_word(Entry *e, int at)
{
    int end = (int)e->text->len;
    if (e->secret)
        return end;
    while (at < end && !word_char(e, at))
        at = next_char(e, at);
    while (at < end && word_char(e, at))
        at = next_char(e, at);
    return at;
}

static void move_to(Entry *e, int at, bool extend)
{
    e->cursor = at;
    if (!extend)
        e->anchor = at;
    e->typed_at = now_ms();
}

static char *selection(Entry *e)
{
    int start = MIN(e->cursor, e->anchor), end = MAX(e->cursor, e->anchor);
    return g_strndup(e->text->str + start, end - start);
}

bool entry_key(Entry *e, Wl *wl, xkb_keysym_t sym, const char *text, unsigned mods, bool *changed)
{
    *changed = false;
    bool shift = mods & MOD_SHIFT, ctrl = mods & MOD_CTRL;
    int end = (int)e->text->len;
    switch (sym)
    {
        case XKB_KEY_Left:
        case XKB_KEY_KP_Left:
            if (!shift && entry_has_selection(e))
                move_to(e, MIN(e->cursor, e->anchor), false);
            else
                move_to(e, ctrl ? previous_word(e, e->cursor) : previous_char(e, e->cursor), shift);
            return true;
        case XKB_KEY_Right:
        case XKB_KEY_KP_Right:
            if (!shift && entry_has_selection(e))
                move_to(e, MAX(e->cursor, e->anchor), false);
            else
                move_to(e, ctrl ? next_word(e, e->cursor) : next_char(e, e->cursor), shift);
            return true;
        case XKB_KEY_Home:
        case XKB_KEY_KP_Home:
            move_to(e, 0, shift);
            return true;
        case XKB_KEY_End:
        case XKB_KEY_KP_End:
            move_to(e, end, shift);
            return true;
        case XKB_KEY_BackSpace:
            if (!entry_has_selection(e))
            {
                if (e->cursor == 0)
                    return true;
                e->anchor = ctrl ? previous_word(e, e->cursor) : previous_char(e, e->cursor);
            }
            remember(e, EDIT_DELETE);
            delete_selection(e);
            *changed = true;
            break;
        case XKB_KEY_Delete:
        case XKB_KEY_KP_Delete:
            if (shift && !entry_has_selection(e))
                return true;
            if (shift)
            {
                g_autofree char *cut = selection(e);
                wl_copy(wl, cut);
            }
            else if (!entry_has_selection(e))
            {
                if (e->cursor == end)
                    return true;
                e->anchor = ctrl ? next_word(e, e->cursor) : next_char(e, e->cursor);
            }
            remember(e, EDIT_DELETE);
            delete_selection(e);
            *changed = true;
            break;
        case XKB_KEY_Insert:
            if (shift)
                wl_paste(wl);
            else if (ctrl && entry_has_selection(e) && !e->secret)
            {
                g_autofree char *copied = selection(e);
                wl_copy(wl, copied);
            }
            return true;
        default:
            if (ctrl && !(mods & MOD_ALT))
            {
                switch (xkb_keysym_to_lower(sym))
                {
                    case XKB_KEY_a:
                        entry_select_all(e);
                        return true;
                    case XKB_KEY_c:
                    case XKB_KEY_x:
                        if (!entry_has_selection(e) || e->secret)
                            return false;  // the launcher may copy something else
                        {
                            g_autofree char *copied = selection(e);
                            wl_copy(wl, copied);
                        }
                        if (xkb_keysym_to_lower(sym) == XKB_KEY_x)
                        {
                            remember(e, EDIT_OTHER);
                            delete_selection(e);
                            *changed = true;
                            break;
                        }
                        return true;
                    case XKB_KEY_v:
                        wl_paste(wl);
                        return true;
                    case XKB_KEY_z:
                        if (e->undo)
                        {
                            g_autofree char *before = g_strdup(e->text->str);
                            int cursor = e->cursor;
                            g_string_assign(e->text, e->undo);
                            e->cursor = e->anchor = MIN(e->undo_cursor, (int)e->text->len);
                            g_free(e->undo);
                            e->undo = g_steal_pointer(&before);
                            e->undo_cursor = cursor;
                            e->last_edit = EDIT_NONE;
                            *changed = true;
                            break;
                        }
                        return true;
                    default:
                        return false;
                }
                break;
            }
            // Text: printable characters only
            if (!text || !*text || (unsigned char)text[0] < 0x20 || text[0] == 0x7f || (mods & MOD_ALT))
                return false;
            remember(e, EDIT_TYPE);
            if (entry_has_selection(e))
                delete_selection(e);
            g_string_insert(e->text, e->cursor, text);
            e->cursor = e->anchor = e->cursor + (int)strlen(text);
            *changed = true;
            break;
    }
    e->typed_at = now_ms();
    forget_layout(e);
    return true;
}

// Byte offsets of the text and of what is shown differ for a key: every letter is a dot
static int shown_index(Entry *e, int index)
{
    if (!e->secret)
        return index;
    return (int)g_utf8_pointer_to_offset(e->text->str, e->text->str + index) * 3;
}

static int text_index(Entry *e, int shown)
{
    if (!e->secret)
        return shown;
    long chars = shown / 3;
    return (int)(g_utf8_offset_to_pointer(e->text->str, MIN(chars, g_utf8_strlen(e->text->str, -1))) - e->text->str);
}

static PangoLayout *layout(Entry *e)
{
    if (e->layout)
        return e->layout;
    if (e->secret)
    {
        long n = g_utf8_strlen(e->text->str, -1);
        GString *dots = g_string_sized_new(n * 3);
        for (long i = 0; i < n; ++i)
            g_string_append(dots, DOT);
        e->layout = draw_layout(FONT_FIELD, dots->str, -1, PANGO_ELLIPSIZE_NONE);
        g_string_free(dots, TRUE);
    }
    else
    {
        e->layout = draw_layout(FONT_FIELD, e->text->str, -1, PANGO_ELLIPSIZE_NONE);
    }
    return e->layout;
}

static int index_at(Entry *e, double x)
{
    int index, trailing;
    pango_layout_xy_to_index(layout(e), (int)((x + e->scroll) * PANGO_SCALE), 0, &index, &trailing);
    const char *shown = pango_layout_get_text(layout(e));
    for (; trailing > 0 && shown[index]; --trailing)
        index = (int)(g_utf8_next_char(shown + index) - shown);
    return text_index(e, index);
}

void entry_click(Entry *e, double x, bool extend, int clicks)
{
    int at = index_at(e, x);
    if (clicks >= 3 || (clicks == 2 && e->secret))
    {
        entry_select_all(e);
        return;
    }
    if (clicks == 2)
    {
        // The word under the pointer
        int start = at, end = at;
        while (start > 0 && word_char(e, previous_char(e, start)))
            start = previous_char(e, start);
        while (end < (int)e->text->len && word_char(e, end))
            end = next_char(e, end);
        e->anchor = start;
        e->cursor = end;
        return;
    }
    move_to(e, at, extend);
}

void entry_drag(Entry *e, double x)
{
    e->cursor = index_at(e, x);
}

void entry_draw(Entry *e, cairo_t *cr, double x, double y, double w, double h, bool focused, bool caret)
{
    PangoLayout *l = layout(e);
    PangoRectangle strong;
    pango_layout_get_cursor_pos(l, shown_index(e, e->cursor), &strong, NULL);
    double cursor_x = strong.x / (double)PANGO_SCALE;
    // Keep the cursor in sight
    if (cursor_x - e->scroll > w - 2)
        e->scroll = cursor_x - w + 2;
    if (cursor_x - e->scroll < 0)
        e->scroll = cursor_x;
    int text_width = layout_width(l);
    if (e->scroll > 0 && text_width - e->scroll < w - 2)
        e->scroll = MAX(0, text_width - w + 2);
    int height = layout_height(l);
    double top = y + (h - height) / 2.0;

    cairo_save(cr);
    cairo_rectangle(cr, x, y, w, h);
    cairo_clip(cr);
    PangoAttrList *attrs = NULL;
    if (entry_has_selection(e) && focused)
    {
        int start = shown_index(e, MIN(e->cursor, e->anchor)), end = shown_index(e, MAX(e->cursor, e->anchor));
        int n = 0;
        int *pieces = NULL;
        PangoLayoutLine *line = pango_layout_get_line_readonly(l, 0);
        if (line)
            pango_layout_line_get_x_ranges(line, start, end, &pieces, &n);
        set_color(cr, COLOR_SELECTION, 1);
        for (int i = 0; i < n; ++i)
            cairo_rectangle(cr, x - e->scroll + pieces[2 * i] / (double)PANGO_SCALE, top, (pieces[2 * i + 1] - pieces[2 * i]) / (double)PANGO_SCALE, height);
        cairo_fill(cr);
        g_free(pieces);
        attrs = pango_attr_list_new();
        PangoAttribute *white = pango_attr_foreground_new(0xffff, 0xffff, 0xffff);
        white->start_index = start;
        white->end_index = end;
        pango_attr_list_insert(attrs, white);
        pango_layout_set_attributes(l, attrs);
    }
    draw_text(cr, l, x - e->scroll, top, COLOR_TEXT, 1);
    if (attrs)
    {
        pango_layout_set_attributes(l, NULL);
        pango_attr_list_unref(attrs);
    }
    if (focused && caret)
    {
        set_color(cr, COLOR_TEXT, 1);
        cairo_rectangle(cr, x - e->scroll + round(cursor_x), top, 1, height);
        cairo_fill(cr);
    }
    cairo_restore(cr);
}
