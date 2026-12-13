// SPDX-License-Identifier: MIT

#include "ui.h"

#include "browser-share.h"
#include "chat.h"
#include "content.h"
#include "draw.h"
#include "entry.h"
#include "focus.h"
#include "frames.h"
#include "gemini.h"
#include "icons.h"
#include "json.h"
#include "launch.h"
#include "local.h"
#include "search.h"
#include "tools.h"
#include "wl.h"

#include <linux/input-event-codes.h>
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// The window
#define WIDTH 620
#define BAND_HEIGHT 54  // the strip that holds the search field
#define FIELD_MARGIN_X 10
#define FIELD_HEIGHT 36
#define MAX_CHAT_HEIGHT 440
#define TOP_FRACTION 0.22  // the window's top edge, down the screen
#define GROW_MS 140
#define SEARCHING_DELAY_MS 150  // "Searching..." only when results are slow
#define RUN_WAIT_MS 600         // Enter before the results: the longest wait for them
#define SETTLE_MS 300           // focus changes right after showing are KWin's, not the user's
#define CONFIRM_GUARD_MS 400    // an Enter pressed before the question could be read does not answer it
#define DANGER_GUARD_MS 1000    // nor a click on a red card's Allow before it could be read
#define FORGET_AFTER_MS (10 * 60 * 1000)  // a conversation hidden this long starts over

// The results
#define MAX_ROWS 7  // rows on screen; more scroll
#define MAX_KEPT 60
#define ROW_HEIGHT 46
#define LIST_PADDING 4    // above the first and below the last row
#define MESSAGE_HEIGHT 42 // "Searching...", "No items match your search."
#define ICON_SIZE 32
#define ICON_LEFT 12
#define TEXT_LEFT (ICON_LEFT + ICON_SIZE + 10)
#define RIGHT_PADDING 14
#define CATEGORY_GAP 16  // category to the title
#define CATEGORY_WIDTH 150
#define HIGHLIGHT_INSET 5
#define SCROLL_SPACE 10
// Windows 7 lights a hovered item quickly and lets it fade slowly
#define GLOW_IN_MS 90.0
#define GLOW_OUT_MS 320.0

// The search field
#define FIELD_ICON 16
#define FIELD_ICON_RIGHT 9  // icon to the inner right edge
#define FIELD_TEXT_LEFT 6
#define TEXT_INSET 2        // as a line edit's own margin
#define HINT_GAP 10
#define SEND_PAD 4  // the send button's box around its glyph
#define GLOW_WIDTH 160
#define BUSY_CYCLE_MS 1500
#define MODE_FADE_MS 180
#define CARET_BLINK_MS 530
#define CARET_IDLE_MS 10000  // the caret stops blinking after this long without typing
#define DOUBLE_CLICK_MS 400

#define API_KEY_URL "https://aistudio.google.com/apikey"

typedef cairo_rectangle_int_t Rect;

typedef enum
{
    MODE_SEARCH,
    MODE_AI,
    MODE_ACTIONS,
} Mode;

typedef struct
{
    char *id, *title, *subtitle, *icon, *category;
    double glow;
    int laid_width;  // the width the layouts were made for
    PangoLayout *title_layout, *subtitle_layout, *category_layout;
} Row;

static struct
{
    Wl *wl;
    int width, height;  // as the compositor configured the surface
    int want_height;    // as last asked for
    Mode mode;
    Entry entry;

    // Search
    Query *query;
    JsonObject *tab_snapshot;
    char **tab_keys;  // case-folded title and URL pairs, valid for this snapshot
    char *query_text;
    GPtrArray *rows;
    GPtrArray *marked_paths;
    bool use_marked_results;
    bool rows_fresh;  // the rows are the current query's
    int current, first;
    const char *message;
    PangoLayout *message_layout;
    guint searching_timer, run_timer;
    bool run_pending, result_selected;
    double pointer_x, pointer_y;

    // Gemini
    bool ai_ready, asking_key, checking_key;
    char *search_text, *prompt_text;

    bool action_running, capture_pending;
    guint action_timer;
    char *action_progress, *action_path;
    const char *retry_tool;
    JsonObject *retry_args;
    JsonObject *action_args;

    // The field
    bool busy;
    int64_t busy_start;
    int64_t fade_start;
    bool caret_on;
    guint caret_timer;
    const char *search_icon;
    const char *placeholder;  // the text placeholder_layout shows
    char *ai_placeholder;     // Ask Gemini about the folder the user is in
    PangoLayout *placeholder_layout, *hint_layout;
    bool selecting;
    int clicks;
    int64_t click_at;
    double click_x, click_y;
    bool send_hover, send_pressed;  // the send button under the pointer; pressed on it
    int64_t sent_at;                // when it last sent: a second click then does not stop the answer

    // Animation and drawing
    bool growing;
    int grow_from, grow_to;
    int64_t grow_start;
    bool glowing;
    int64_t glow_tick;
    cairo_region_t *damage;
    guint draw_idle, draw_retry;

    int64_t shown_at, hidden_at;
    gint64 open_started_us;
    guint focus_check;
} ui;

static void tick(void);
static void set_mode(Mode mode);
static void enter_action(const char *text);
static void submit_action(const char *text);
static void update_height(void);

// --- Geometry, in surface coordinates

static bool inside(const Rect *r, double x, double y)
{
    return x >= r->x && x < r->x + r->width && y >= r->y && y < r->y + r->height;
}

static Margins frame_box(void)
{
    Margins g = frame_margins(FRAME_GLASS), p = frame_margins(FRAME_PANEL);
    return (Margins) { ceil(g.left) + ceil(p.left), ceil(g.top) + ceil(p.top), ceil(g.right) + ceil(p.right), ceil(g.bottom) + ceil(p.bottom) };
}

static Rect content_rect(void)
{
    Margins m = frame_box();
    return (Rect) { (int)m.left, (int)m.top, ui.width - (int)(m.left + m.right), ui.height - (int)(m.top + m.bottom) };
}

static int content_width(void)
{
    Margins m = frame_box();
    return WIDTH - (int)(m.left + m.right);
}

static Rect band_rect(void)
{
    Rect c = content_rect();
    return (Rect) { c.x, c.y, c.width, BAND_HEIGHT };
}

static Rect body_rect(void)
{
    // The body follows the window's edge while the height animates, so the
    // rows are uncovered as it grows
    Rect c = content_rect();
    int top = c.y + BAND_HEIGHT + 1;
    return (Rect) { c.x, top, c.width, MAX(0, c.y + c.height - top) };
}

static Rect field_rect(void)
{
    Rect b = band_rect();
    return (Rect) { b.x + FIELD_MARGIN_X, b.y + (BAND_HEIGHT - FIELD_HEIGHT) / 2, b.width - 2 * FIELD_MARGIN_X, FIELD_HEIGHT };
}

static Rect field_inner(void)
{
    Rect f = field_rect();
    Margins m = frame_margins(FRAME_FIELD);
    int l = (int)lround(m.left), t = (int)lround(m.top), r = (int)lround(m.right), b = (int)lround(m.bottom);
    return (Rect) { f.x + l, f.y + t, f.width - l - r, f.height - t - b };
}

static Rect edit_rect(void)
{
    Rect i = field_inner();
    return (Rect) { i.x + FIELD_TEXT_LEFT, i.y, i.width - FIELD_TEXT_LEFT - FIELD_ICON_RIGHT - FIELD_ICON - HINT_GAP, i.height };
}

static Rect icon_rect(void)
{
    Rect i = field_inner();
    return (Rect) { i.x + i.width - FIELD_ICON_RIGHT - FIELD_ICON, i.y + (i.height - 1) / 2 - FIELD_ICON / 2 + 1, FIELD_ICON, FIELD_ICON };
}

// The send button: the AI mode's sign becomes one, as the search box of
// Windows 7's Explorer turns its magnifier into a clear button once there is
// text. An arrow while there is something to send, a square while Gemini
// answers (a click stops it), else the sign, which does nothing
typedef enum
{
    SEND_NONE,
    SEND_GO,
    SEND_STOP,
} SendState;

static SendState send_state(void)
{
    if (ui.mode == MODE_ACTIONS)
    {
        if (chat_asking())
            return SEND_NONE;
        if (ui.action_running)
            return SEND_STOP;
    }
    else if (ui.mode != MODE_AI || ui.checking_key)
        return SEND_NONE;
    if (ui.mode == MODE_AI && gemini_busy())
        return SEND_STOP;
    for (const char *p = entry_text(&ui.entry); *p; ++p)
    {
        if (!g_ascii_isspace(*p))
            return SEND_GO;
    }
    return SEND_NONE;
}

static Rect send_rect(void)
{
    Rect i = icon_rect();
    return (Rect) { i.x - SEND_PAD, i.y - SEND_PAD, i.width + 2 * SEND_PAD, i.height + 2 * SEND_PAD };
}

static int body_height(void)
{
    if (ui.mode != MODE_SEARCH)
        return chat_height(content_width(), MAX_CHAT_HEIGHT);
    if (!ui.query_text || !*ui.query_text)
        return 0;
    if (!ui.rows->len)
        return ui.message ? MESSAGE_HEIGHT : 0;
    return 2 * LIST_PADDING + MIN((int)ui.rows->len, MAX_ROWS) * ROW_HEIGHT;
}

static int target_height(void)
{
    Margins m = frame_box();
    int body = body_height();
    return (int)(m.top + BAND_HEIGHT + (body > 0 ? 1 + body : 0) + m.bottom);
}

// --- Drawing: only what changed, at the screen's pace

static void draw_now(void);

static gboolean draw_idle(gpointer data)
{
    ui.draw_idle = 0;
    tick();
    return G_SOURCE_REMOVE;
}

static void schedule(void)
{
    // A pending frame callback draws; else soon, after the events at hand
    if (ui.draw_idle || !wl_configured(ui.wl) || wl_frame_pending(ui.wl))
        return;
    ui.draw_idle = g_idle_add_full(G_PRIORITY_HIGH_IDLE, draw_idle, NULL, NULL);
}

static void invalidate(const Rect *r)
{
    // Before the first configure the size is unknown: that one draws it all
    if (!wl_configured(ui.wl) || ui.width <= 0 || ui.height <= 0)
        return;
    Rect area = { 0, 0, ui.width, ui.height };
    if (r)
    {
        int x1 = MAX(r->x, 0), y1 = MAX(r->y, 0);
        int x2 = MIN(r->x + r->width, ui.width), y2 = MIN(r->y + r->height, ui.height);
        if (x2 <= x1 || y2 <= y1)
            return;
        area = (Rect) { x1, y1, x2 - x1, y2 - y1 };
    }
    cairo_region_union_rectangle(ui.damage, &area);
    schedule();
}

static void invalidate_field(void)
{
    Rect f = field_rect();
    invalidate(&f);
}

static void invalidate_body(void)
{
    Rect b = body_rect();
    if (b.height > 0)
        invalidate(&b);
}

// Fills the path with the AI mode's colours, blue to violet across box
static void fill_ai(cairo_t *cr, const Rect *box, double alpha)
{
    cairo_pattern_t *fill = cairo_pattern_create_linear(box->x, box->y, box->x + box->width, box->y + box->height);
    cairo_pattern_add_color_stop_rgba(fill, 0, 0x2f / 255.0, 0x86 / 255.0, 0xeb / 255.0, alpha);
    cairo_pattern_add_color_stop_rgba(fill, 1, 0x8e / 255.0, 0x5c / 255.0, 0xf2 / 255.0, alpha);
    cairo_set_source(cr, fill);
    cairo_fill(cr);
    cairo_pattern_destroy(fill);
}

static void paint_sparkle(cairo_t *cr, const Rect *box, double alpha)
{
    // A four-pointed star with curved sides: the sign of the AI mode
    double cx = box->x + box->width / 2.0, cy = box->y + box->height / 2.0;
    double r = box->width / 2.0, k = r * 0.18;
    const double points[4][4] = {
        // control, end
        { cx + k, cy - k, cx + r, cy },
        { cx + k, cy + k, cx, cy + r },
        { cx - k, cy + k, cx - r, cy },
        { cx - k, cy - k, cx, cy - r },
    };
    double x = cx, y = cy - r;
    cairo_move_to(cr, x, y);
    for (int i = 0; i < 4; ++i)
    {
        // A quadratic curve as a cubic one
        double qx = points[i][0], qy = points[i][1], ex = points[i][2], ey = points[i][3];
        cairo_curve_to(cr, x + 2.0 / 3 * (qx - x), y + 2.0 / 3 * (qy - y), ex + 2.0 / 3 * (qx - ex), ey + 2.0 / 3 * (qy - ey), ex, ey);
        x = ex;
        y = ey;
    }
    cairo_close_path(cr);
    fill_ai(cr, box, alpha);
}

// The send button: as Windows 7's toolbar buttons, nothing around it until
// the pointer is over it, then the theme's hover box, deeper while pressed
static void paint_send(cairo_t *cr, SendState state, double alpha)
{
    Rect b = send_rect(), g = icon_rect();
    if (ui.send_hover)
    {
        frame_paint(cr, FRAME_ITEM, b.x, b.y, b.width, b.height, alpha);
        if (ui.send_pressed)
        {
            rounded_rect(cr, b.x + 1, b.y + 1, b.width - 2, b.height - 2, 2);
            set_color(cr, 0x7da2ce, 0.3 * alpha);
            cairo_fill(cr);
        }
    }
    double cx = g.x + g.width / 2.0, cy = g.y + g.height / 2.0;
    cairo_new_path(cr);
    if (state == SEND_GO)
    {
        // An arrow to the right, shaft and head in one outline
        cairo_move_to(cr, cx - 6, cy - 1.5);
        cairo_line_to(cr, cx + 1, cy - 1.5);
        cairo_line_to(cr, cx + 1, cy - 5.5);
        cairo_line_to(cr, cx + 7, cy);
        cairo_line_to(cr, cx + 1, cy + 5.5);
        cairo_line_to(cr, cx + 1, cy + 1.5);
        cairo_line_to(cr, cx - 6, cy + 1.5);
        cairo_close_path(cr);
    }
    else
    {
        rounded_rect(cr, cx - 4.5, cy - 4.5, 9, 9, 1.5);
    }
    fill_ai(cr, &g, alpha);
}

static double mode_fade(int64_t now)
{
    double t = clampd((now - ui.fade_start) / (double)MODE_FADE_MS, 0, 1);
    return 1 - (1 - t) * (1 - t);  // ease out
}

static const char *placeholder_text(void)
{
    if (ui.entry.secret)
        return T("Paste your Gemini API key and press Enter");
    if (ui.mode == MODE_ACTIONS)
        return ui.action_progress ? ui.action_progress : T("Enter a Run7 command");
    if (ui.mode != MODE_AI)
        return T("Search programs and files");
    return ui.ai_placeholder ? ui.ai_placeholder : T("Ask Gemini");
}

static void paint_field(cairo_t *cr, int64_t now)
{
    Rect f = field_rect(), in = field_inner();
    frame_paint(cr, FRAME_FIELD, f.x, f.y, f.width, f.height, 1);
    if (ui.busy)
    {
        // Windows Explorer fills its address bar with green while it works
        double t = fmod((now - ui.busy_start) / (double)BUSY_CYCLE_MS, 1.0);
        double x = in.x - GLOW_WIDTH + t * (in.width + GLOW_WIDTH);
        cairo_pattern_t *glow = cairo_pattern_create_linear(x, 0, x + GLOW_WIDTH, 0);
        cairo_pattern_add_color_stop_rgba(glow, 0, 0x9d / 255.0, 0xe3 / 255.0, 0x8f / 255.0, 0);
        cairo_pattern_add_color_stop_rgba(glow, 0.5, 0x9d / 255.0, 0xe3 / 255.0, 0x8f / 255.0, 140 / 255.0);
        cairo_pattern_add_color_stop_rgba(glow, 1, 0x9d / 255.0, 0xe3 / 255.0, 0x8f / 255.0, 0);
        cairo_rectangle(cr, in.x, in.y, in.width, in.height);
        cairo_set_source(cr, glow);
        cairo_fill(cr);
        cairo_pattern_destroy(glow);
    }

    // What belongs to the mode fades in when Tab changes it
    double fade = mode_fade(now);
    Rect icon = icon_rect();
    SendState send = send_state();
    if (send != SEND_NONE)
    {
        paint_send(cr, send, fade);
    }
    else if (ui.mode == MODE_AI)
    {
        paint_sparkle(cr, &icon, fade);
    }
    else
    {
        if (!ui.search_icon)
            ui.search_icon = icon_exists("gtk-search") ? "gtk-search" : "edit-find";
        icon_paint(cr, ui.search_icon, FIELD_ICON, icon.x, icon.y, fade);
    }

    Rect e = edit_rect();
    bool focused = wl_focused(ui.wl);
    entry_draw(&ui.entry, cr, e.x + TEXT_INSET, e.y, e.width - TEXT_INSET, e.height, focused, ui.caret_on);
    if (*entry_text(&ui.entry))
        return;
    const char *placeholder = placeholder_text();
    if (placeholder != ui.placeholder || !ui.placeholder_layout)
    {
        g_clear_object(&ui.placeholder_layout);
        ui.placeholder = placeholder;
        ui.placeholder_layout = draw_layout(FONT_PLACEHOLDER, placeholder, e.width - TEXT_INSET, PANGO_ELLIPSIZE_END);
    }
    draw_text(cr, ui.placeholder_layout, e.x + TEXT_INSET, e.y + round((e.height - layout_height(ui.placeholder_layout)) / 2.0),
              COLOR_PLACEHOLDER, fade);
    if (ui.entry.secret)
        return;
    const char *hint = ui.mode != MODE_SEARCH ? T("Tab: search") : T("Tab: ask Gemini");
    if (!ui.hint_layout || strcmp(pango_layout_get_text(ui.hint_layout), hint) != 0)
    {
        g_clear_object(&ui.hint_layout);
        ui.hint_layout = draw_layout(FONT_BASE, hint, -1, PANGO_ELLIPSIZE_NONE);
    }
    int right = icon.x - HINT_GAP;
    draw_text(cr, ui.hint_layout, right - layout_width(ui.hint_layout), in.y + round((in.height - layout_height(ui.hint_layout)) / 2.0),
              COLOR_HINT, fade);
}

static void row_free(gpointer data)
{
    Row *row = data;
    g_free(row->id);
    g_free(row->title);
    g_free(row->subtitle);
    g_free(row->icon);
    g_free(row->category);
    g_clear_object(&row->title_layout);
    g_clear_object(&row->subtitle_layout);
    g_clear_object(&row->category_layout);
    g_free(row);
}

static void row_forget_layouts(Row *row)
{
    g_clear_object(&row->title_layout);
    g_clear_object(&row->subtitle_layout);
    g_clear_object(&row->category_layout);
    row->laid_width = 0;
}

static void row_layout(Row *row, int width)
{
    if (row->laid_width == width && row->title_layout)
        return;
    row_forget_layouts(row);
    row->laid_width = width;
    int text_right = width - 1 - RIGHT_PADDING;
    if (row->category && *row->category)
    {
        row->category_layout = draw_layout(FONT_BASE, row->category, CATEGORY_WIDTH, PANGO_ELLIPSIZE_END);
        text_right -= layout_width(row->category_layout) + CATEGORY_GAP;
    }
    int text_width = MAX(1, text_right - TEXT_LEFT);
    row->title_layout = draw_layout(FONT_TITLE, row->title, text_width, PANGO_ELLIPSIZE_END);
    if (row->subtitle && *row->subtitle)
        row->subtitle_layout = draw_layout(FONT_BASE, row->subtitle, text_width, PANGO_ELLIPSIZE_MIDDLE);
}

static int visible_rows(void)
{
    return MIN(MAX_ROWS, (int)ui.rows->len - ui.first);
}

static Rect row_rect(const Rect *body, int slot)
{
    bool scrolls = ui.rows->len > MAX_ROWS;
    return (Rect) { body->x, body->y + LIST_PADDING + slot * ROW_HEIGHT, body->width - (scrolls ? SCROLL_SPACE : 0), ROW_HEIGHT };
}

static void paint_rows(cairo_t *cr, const Rect *body, const Rect *clip)
{
    if (!ui.rows->len)
    {
        if (!ui.message)
            return;
        if (!ui.message_layout)
            ui.message_layout = draw_layout(FONT_BASE, ui.message, body->width, PANGO_ELLIPSIZE_END);
        draw_text(cr, ui.message_layout, body->x + round((body->width - layout_width(ui.message_layout)) / 2.0),
                  body->y + round((MESSAGE_HEIGHT - layout_height(ui.message_layout)) / 2.0), COLOR_GRAY, 1);
        return;
    }
    for (int slot = 0; slot < visible_rows(); ++slot)
    {
        Row *row = g_ptr_array_index(ui.rows, ui.first + slot);
        Rect r = row_rect(body, slot);
        if (r.y >= body->y + body->height)
            break;
        if (!rects_meet(clip, r.x, r.y, r.width, r.height))
            continue;
        if (row->glow > 0.004)
            frame_paint(cr, FRAME_ITEM, r.x + HIGHLIGHT_INSET, r.y + 1, r.width - 2 * HIGHLIGHT_INSET, r.height - 2, row->glow);
        // A program whose icon the theme lacks gets the plain one, as on Windows
        double icon_y = r.y + (ROW_HEIGHT - ICON_SIZE) / 2;
        if (!icon_paint(cr, row->icon, ICON_SIZE, r.x + ICON_LEFT, icon_y, 1) && icon_missing(row->icon, ICON_SIZE))
            icon_paint(cr, "application-x-executable", ICON_SIZE, r.x + ICON_LEFT, icon_y, 1);
        row_layout(row, r.width);
        if (row->category_layout)
        {
            int w = layout_width(row->category_layout);
            draw_text(cr, row->category_layout, r.x + r.width - 1 - RIGHT_PADDING - w,
                      r.y + round((ROW_HEIGHT - layout_height(row->category_layout)) / 2.0), COLOR_CATEGORY, 1);
        }
        int title_height = layout_height(row->title_layout);
        if (!row->subtitle_layout)
        {
            draw_text(cr, row->title_layout, r.x + TEXT_LEFT, r.y + round((ROW_HEIGHT - title_height) / 2.0), COLOR_TEXT, 1);
            continue;
        }
        int top = r.y + (ROW_HEIGHT - title_height - 1 - layout_height(row->subtitle_layout)) / 2;
        draw_text(cr, row->title_layout, r.x + TEXT_LEFT, top, COLOR_TEXT, 1);
        draw_text(cr, row->subtitle_layout, r.x + TEXT_LEFT, top + title_height + 1, COLOR_GRAY, 1);
    }
    if (ui.rows->len > MAX_ROWS)
    {
        // A slim marker of where the shown rows sit among all of them
        int count = (int)ui.rows->len;
        double track = MAX_ROWS * ROW_HEIGHT;
        double thumb = MAX(18, track * MAX_ROWS / count);
        double y = body->y + LIST_PADDING + (track - thumb) * ui.first / MAX(1, count - MAX_ROWS);
        rounded_rect(cr, body->x + body->width - 7, y, 3, thumb, 1.5);
        set_color(cr, 0x000000, 60 / 255.0);
        cairo_fill(cr);
    }
}

static void paint(cairo_t *cr, const Rect *clip, int64_t now)
{
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_restore(cr);

    frame_paint(cr, FRAME_GLASS, 0, 0, ui.width, ui.height, 1);
    Margins g = frame_margins(FRAME_GLASS);
    frame_paint(cr, FRAME_PANEL, ceil(g.left), ceil(g.top), ui.width - ceil(g.left) - ceil(g.right), ui.height - ceil(g.top) - ceil(g.bottom), 1);
    Rect band = band_rect(), body = body_rect();
    set_color(cr, COLOR_BAND, 1);
    cairo_rectangle(cr, band.x, band.y, band.width, band.height);
    cairo_fill(cr);
    if (body.height > 0)
    {
        set_color(cr, COLOR_BAND_LINE, 1);
        cairo_rectangle(cr, band.x, band.y + BAND_HEIGHT, band.width, 1);
        cairo_fill(cr);
    }
    Rect field = field_rect();
    if (rects_meet(clip, field.x, field.y, field.width, field.height))
        paint_field(cr, now);
    if (body.height <= 0 || !rects_meet(clip, body.x, body.y, body.width, body.height))
        return;
    cairo_save(cr);
    cairo_rectangle(cr, body.x, body.y, body.width, body.height);
    cairo_clip(cr);
    if (ui.mode != MODE_SEARCH)
        chat_draw(cr, body.x, body.y, body.width, body.height, clip);
    else
        paint_rows(cr, &body, clip);
    cairo_restore(cr);
}

static gboolean draw_retry(gpointer data)
{
    ui.draw_retry = 0;
    tick();
    return G_SOURCE_REMOVE;
}

static void draw_now(void)
{
    g_clear_handle_id(&ui.draw_idle, g_source_remove);
    bool keeps = false;
    cairo_t *cr = wl_draw_begin(ui.wl, &keeps);
    if (!cr)
    {
        // Every buffer is still the compositor's: soon again
        if (!ui.draw_retry && wl_configured(ui.wl))
            ui.draw_retry = g_timeout_add(8, draw_retry, NULL);
        return;
    }
    if (!keeps)
    {
        Rect all = { 0, 0, ui.width, ui.height };
        cairo_region_union_rectangle(ui.damage, &all);
    }
    Rect extents;
    cairo_region_get_extents(ui.damage, &extents);
    int n = cairo_region_num_rectangles(ui.damage);
    for (int i = 0; i < n; ++i)
    {
        Rect r;
        cairo_region_get_rectangle(ui.damage, i, &r);
        cairo_rectangle(cr, r.x, r.y, r.width, r.height);
    }
    cairo_clip(cr);
    paint(cr, &extents, now_ms());
    cairo_region_destroy(ui.damage);
    ui.damage = cairo_region_create();
    wl_draw_end(ui.wl, cr, &extents);
    if (ui.open_started_us)
    {
        g_debug("open: first Wayland buffer committed in %.2f ms",
                (g_get_monotonic_time() - ui.open_started_us) / 1000.0);
        ui.open_started_us = 0;
    }
}

// --- Animation, stepped once a frame

static bool step_height(int64_t now)
{
    if (!ui.growing)
        return false;
    double t = clampd((now - ui.grow_start) / (double)GROW_MS, 0, 1);
    double eased = 1 - pow(1 - t, 3);  // OutCubic
    int height = (int)lround(ui.grow_from + (ui.grow_to - ui.grow_from) * eased);
    if (height != ui.want_height)
    {
        ui.want_height = height;
        wl_resize(ui.wl, WIDTH, height);  // drawn when the compositor configures the new size
    }
    if (t >= 1)
        ui.growing = false;
    return ui.growing;
}

static void start_glow(void)
{
    if (!ui.glowing)
    {
        ui.glowing = true;
        ui.glow_tick = now_ms();
    }
    schedule();
}

static bool step_glow(int64_t now)
{
    double dt = MAX(1, now - ui.glow_tick);
    ui.glow_tick = now;
    bool moving = false;
    Rect body = body_rect();
    for (guint i = 0; i < ui.rows->len; ++i)
    {
        Row *row = g_ptr_array_index(ui.rows, i);
        double target = (int)i == ui.current ? 1.0 : 0.0;
        if (row->glow < target)
            row->glow = MIN(target, row->glow + dt / GLOW_IN_MS);
        else if (row->glow > target)
            row->glow = MAX(target, row->glow - dt / GLOW_OUT_MS);
        else
            continue;
        moving = true;
        int slot = (int)i - ui.first;
        if (slot >= 0 && slot < MAX_ROWS)
        {
            Rect r = row_rect(&body, slot);
            invalidate(&r);
        }
    }
    return moving;
}

static void tick(void)
{
    if (!wl_configured(ui.wl))
        return;
    int64_t now = now_ms();
    bool more = step_height(now);
    if (ui.glowing)
    {
        ui.glowing = step_glow(now);
        more |= ui.glowing;
    }
    if (ui.busy)
    {
        Rect in = field_inner();
        invalidate(&in);
        more = true;
    }
    if (now - ui.fade_start <= MODE_FADE_MS + 20)
    {
        invalidate_field();
        more = true;
    }
    if (!cairo_region_is_empty(ui.damage))
        draw_now();
    else if (more)
        wl_request_frame(ui.wl);
}

static void update_height(void)
{
    int target = target_height();
    if (!wl_shown(ui.wl))
    {
        ui.growing = false;
        ui.want_height = target;
        return;
    }
    if (ui.growing ? ui.grow_to == target : ui.want_height == target)
        return;
    ui.grow_from = ui.want_height;
    ui.grow_to = target;
    ui.grow_start = now_ms();
    ui.growing = true;
    schedule();
}

// --- The caret

static gboolean caret_blink(gpointer data)
{
    if (now_ms() - ui.entry.typed_at > CARET_IDLE_MS)
    {
        // Resting: it stays on and stops waking the launcher
        ui.caret_on = true;
        invalidate_field();
        ui.caret_timer = 0;
        return G_SOURCE_REMOVE;
    }
    ui.caret_on = !ui.caret_on;
    invalidate_field();
    return G_SOURCE_CONTINUE;
}

static void caret_restart(void)
{
    ui.caret_on = true;
    g_clear_handle_id(&ui.caret_timer, g_source_remove);
    if (wl_shown(ui.wl) && wl_focused(ui.wl))
        ui.caret_timer = g_timeout_add(CARET_BLINK_MS, caret_blink, NULL);
    invalidate_field();
}

// --- The results

static void clear_rows(void)
{
    g_ptr_array_set_size(ui.rows, 0);
    ui.current = -1;
    ui.first = 0;
    ui.glowing = false;
}

static void set_message(const char *message)
{
    if (message == ui.message)
        return;
    ui.message = message;
    g_clear_object(&ui.message_layout);
}

static void ensure_visible(void)
{
    if (ui.current < 0)
        return;
    if (ui.current < ui.first)
        ui.first = ui.current;
    else if (ui.current >= ui.first + MAX_ROWS)
        ui.first = ui.current - MAX_ROWS + 1;
}

static void set_current(int index)
{
    ui.result_selected = ui.rows_fresh;
    if (index == ui.current)
        return;
    int first = ui.first;
    ui.current = index;
    ensure_visible();
    if (first != ui.first)
        invalidate_body();
    start_glow();
}

static void move_current(int delta)
{
    int count = (int)ui.rows->len;
    if (!count)
        return;
    int next = ui.current + delta;
    if (delta == 1 || delta == -1)
        next = (next + count) % count;  // single steps wrap around, as in the Start menu
    else
        next = CLAMP(next, 0, count - 1);
    set_current(next);
}

static bool marked_path(const Result *result, guint *index)
{
    return (result->kind == KIND_PATH || result->kind == KIND_DOCUMENT) &&
        g_ptr_array_find_with_equal_func(ui.marked_paths, result->target, g_str_equal, index);
}

static void show_results(bool new_query)
{
    g_clear_handle_id(&ui.searching_timer, g_source_remove);
    set_message(NULL);
    GPtrArray *results = query_results(ui.query);
    g_autofree char *current_id = NULL;
    if (!new_query && ui.result_selected && ui.current >= 0 && ui.current < (int)ui.rows->len)
        current_id = g_strdup(((Row *)g_ptr_array_index(ui.rows, ui.current))->id);

    // A row that stays keeps its glow and, when its words are the same, its layouts
    GHashTable *before = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < ui.rows->len; ++i)
    {
        Row *row = g_ptr_array_index(ui.rows, i);
        g_hash_table_insert(before, row->id, row);
    }
    GPtrArray *rows = g_ptr_array_new_with_free_func(row_free);
    for (guint i = 0; i < results->len && i < MAX_KEPT; ++i)
    {
        const Result *r = g_ptr_array_index(results, i);
        Row *row = g_new0(Row, 1);
        row->id = g_strdup(r->id);
        row->title = g_strdup(r->title);
        row->subtitle = g_strdup(r->subtitle);
        row->icon = g_strdup(r->icon);
        const char *category = result_is_pinned(ui.query, r) ? T("Favorites") : r->category;
        row->category = g_strdup(marked_path(r, NULL) ? T("Selected") : category);
        Row *old = g_hash_table_lookup(before, r->id);
        if (old)
        {
            row->glow = old->glow;
            if (g_strcmp0(old->title, row->title) == 0 && g_strcmp0(old->subtitle, row->subtitle) == 0
                && g_strcmp0(old->category, row->category) == 0)
            {
                row->title_layout = g_steal_pointer(&old->title_layout);
                row->subtitle_layout = g_steal_pointer(&old->subtitle_layout);
                row->category_layout = g_steal_pointer(&old->category_layout);
                row->laid_width = old->laid_width;
            }
        }
        g_ptr_array_add(rows, row);
    }
    g_hash_table_destroy(before);
    g_ptr_array_free(ui.rows, TRUE);
    ui.rows = rows;

    int current = rows->len ? 0 : -1;
    for (guint i = 0; current_id && i < rows->len; ++i)
    {
        if (strcmp(((Row *)g_ptr_array_index(rows, i))->id, current_id) == 0)
        {
            current = (int)i;
            break;
        }
    }
    if (new_query)
        ui.first = 0;
    ui.current = current;
    ui.first = CLAMP(ui.first, 0, MAX(0, (int)rows->len - MAX_ROWS));
    ensure_visible();
    ui.rows_fresh = true;
    start_glow();
    invalidate_body();
    update_height();
}

static void no_matches(void)
{
    g_clear_handle_id(&ui.searching_timer, g_source_remove);
    clear_rows();
    set_message(T("No items match your search."));
    ui.rows_fresh = true;
    invalidate_body();
    update_height();
}

static gboolean searching(gpointer data)
{
    ui.searching_timer = 0;
    if (ui.rows_fresh)
        return G_SOURCE_REMOVE;
    // The rows of the last search are no answer to this one
    clear_rows();
    set_message(T("Searching..."));
    invalidate_body();
    update_height();
    return G_SOURCE_REMOVE;
}

static void run_selected(void);
static const Result *current_result(void);

static bool best_match_pending(void)
{
    if (!ui.rows_fresh)
        return true;
    const Result *result = current_result();
    return ui.query && query_pending(ui.query) && result && result->kind == KIND_WEB &&
        result->score == 1 && !ui.result_selected;
}

static void query_changed(Query *query, void *data)
{
    if (query != ui.query)
        return;
    if (query_results(query)->len)
        show_results(!ui.rows_fresh);
    else if (!query_pending(query))
        no_matches();
    if (ui.run_pending && !best_match_pending())
        run_selected();
}

static Query *context_results(void)
{
    Query *query = query_new("", NULL, NULL);
    const char *folder = focus_folder();
    if (!folder)
        return query;
    const char *const *selected = focus_selected();
    guint files = 0, images = 0, pdfs = 0, count = 0;
    for (; selected && selected[count]; ++count)
    {
        if (!g_file_test(selected[count], G_FILE_TEST_IS_REGULAR))
            continue;
        ++files;
        images += tools_image_suffix(selected[count]) != NULL;
        pdfs += content_is_pdf(selected[count]);
    }
    g_autofree char *detail = count ? g_strdup_printf(T("%u selected · %s"), count, folder) : g_strdup(folder);
    if (!count)
    {
        query_add_action(query, T("Search this folder's contents"), detail, "system-search", T("search contents "), true);
        query_add_action(query, T("Create a file here"), detail, "document-new", T("create 1 note.txt here"), true);
        return query;
    }
    if (images == count)
    {
        query_add_action(query, T("Resize to 1280 pixels"), detail, "image-x-generic", "resize selection 1280", false);
        query_add_action(query, T("Convert to WebP"), detail, "image-x-generic", "convert selection to webp", false);
    }
    if (pdfs >= 2 && pdfs == count)
        query_add_action(query, T("Merge the selected PDFs"), detail, "application-pdf", "merge pdf selection", false);
    if (files == count)
        query_add_action(query, T("Number the selected files"), detail, "edit-rename", T("rename selection file-001{ext}"), true);
    query_add_action(query, T("Archive the Explorer selection"), detail, "package-x-generic", "zip selection", false);
    return query;
}

static void add_matching_tabs(Query *query, const char *text)
{
    if (g_utf8_strlen(text, -1) < 2)
        return;
    // Opening Run7 and entering a local action need no browser file access.
    // Cache an empty snapshot too, so a missing share costs one lookup.
    if (!ui.tab_keys)
        ui.tab_snapshot = browser_tab_snapshot();
    JsonArray *tabs = array_member(ui.tab_snapshot, "tabs");
    const guint count = tabs ? json_array_get_length(tabs) : 0;
    if (!ui.tab_keys)
        ui.tab_keys = g_new0(char *, 2 * count + 1);
    if (!count)
        return;
    g_autofree char *needle = g_utf8_casefold(text, -1);
    guint matches = 0;
    for (guint i = 0; i < count && matches < 20; ++i)
    {
        // Scan in order, keeping a contiguous prefix for g_strfreev().
        char **keys = ui.tab_keys + 2 * i;
        if (!keys[0])
        {
            JsonObject *tab = object_at(tabs, i);
            keys[0] = g_utf8_casefold(string_member(tab, "title", ""), -1);
            keys[1] = g_utf8_casefold(string_member(tab, "url", ""), -1);
        }
        if (*keys[1] && (strstr(keys[0], needle) || strstr(keys[1], needle)))
        {
            JsonObject *tab = object_at(tabs, i);
            g_autofree char *target = browser_tab_target(ui.tab_snapshot, tab);
            query_add_tab(query, string_member(tab, "title", ""), string_member(tab, "url", ""), target);
            ++matches;
        }
    }
}

static void search(const char *text)
{
    g_autofree char *words = g_strstrip(g_strdup(text ? text : ""));
    if (ui.query_text && strcmp(words, ui.query_text) == 0)
        return;
    g_free(ui.query_text);
    ui.query_text = g_steal_pointer(&words);
    g_ptr_array_set_size(ui.marked_paths, 0);
    ui.use_marked_results = false;
    ui.run_pending = false;
    ui.result_selected = false;
    g_clear_handle_id(&ui.run_timer, g_source_remove);
    g_clear_handle_id(&ui.searching_timer, g_source_remove);
    g_clear_pointer(&ui.query, query_free);
    if (!*ui.query_text)
    {
        ui.query = context_results();
        query_add_favorites(ui.query);
        if (query_results(ui.query)->len)
        {
            show_results(true);
            return;
        }
        clear_rows();
        set_message(NULL);
        ui.rows_fresh = true;
        invalidate_body();
        update_height();
        return;
    }
    int64_t started = g_get_monotonic_time();
    g_autoptr(LocalAction) action = local_action_parse(ui.query_text);
    g_autofree char *workspace = action ? NULL : local_workspace_match(ui.query_text);
    g_autofree char *workflow = action || workspace ? NULL : local_workflow_match(ui.query_text);
    if (action)
    {
        g_autofree char *detail = NULL;
        JsonNode *count = json_object_get_member(action->args, "count");
        if (count)
        {
            const char *folder = focus_folder();
            detail = g_strdup_printf(T("%" G_GINT64_FORMAT " items · %s"),
                json_node_get_int(count), folder ? folder : g_get_home_dir());
        }
        ui.query = query_action(action->title, detail ? detail : T("Review and run"), ui.query_text);
    }
    else if (workspace || workflow)
        ui.query = workspace ? query_saved(KIND_WORKSPACE, workspace) : query_saved(KIND_WORKFLOW, workflow);
    else
    {
        ui.query = query_new(ui.query_text, query_changed, NULL);
        add_matching_tabs(ui.query, ui.query_text);
    }
    ui.rows_fresh = false;
    const guint count = query_results(ui.query)->len;
    g_debug("search: %u local results in %.2f ms", count, (g_get_monotonic_time() - started) / 1000.0);
    if (count)
        show_results(true);
    else if (query_pending(ui.query))
        ui.searching_timer = g_timeout_add(SEARCHING_DELAY_MS, searching, NULL);  // the last rows stay until then
    else
        no_matches();
}

static const Result *current_result(void)
{
    if (!ui.query || !ui.rows_fresh || ui.current < 0 || ui.current >= (int)ui.rows->len)
        return NULL;
    const char *id = ((Row *)g_ptr_array_index(ui.rows, ui.current))->id;
    GPtrArray *results = query_results(ui.query);
    for (guint i = 0; i < results->len; ++i)
    {
        const Result *r = g_ptr_array_index(results, i);
        if (strcmp(r->id, id) == 0)
            return r;
    }
    return NULL;
}

static void toggle_favorite(void)
{
    const Result *result = current_result();
    if (!result_can_pin(result))
        return;
    if (!query_toggle_pin(ui.query, result))
    {
        enter_action("");
        chat_add_error(T("Could not save favorites."));
        return;
    }
    if (*ui.query_text)
        show_results(false);
    else
    {
        g_clear_pointer(&ui.query_text, g_free);
        search("");
    }
}

static void run_with_token(const char *token, void *data)
{
    g_autofree char *id = data;
    if (!wl_shown(ui.wl) || !ui.query)
        return;
    GPtrArray *results = query_results(ui.query);
    for (guint i = 0; i < results->len; ++i)
    {
        const Result *r = g_ptr_array_index(results, i);
        if (strcmp(r->id, id) != 0)
            continue;
        if (result_run(r, token))
            ui_hide();
        return;
    }
}

static void run_selected(void)
{
    ui.run_pending = false;
    g_clear_handle_id(&ui.run_timer, g_source_remove);
    const Result *r = current_result();
    if (!r || r->kind == KIND_INFO)
        return;
    if (r->kind == KIND_ACTION || r->kind == KIND_WORKSPACE || r->kind == KIND_WORKFLOW)
    {
        g_autofree char *command = g_strdup(r->target);
        enter_action(command);
        return;
    }
    if (r->kind == KIND_INPUT)
    {
        entry_set_text(&ui.entry, r->target);
        caret_restart();
        search(entry_text(&ui.entry));
        return;
    }
    if (r->kind == KIND_TAB)
    {
        if (browser_activate_tab(r->target))
            ui_hide();
        else
        {
            enter_action("");
            chat_add_error(T("Share the open tabs again to reconnect to the browser."));
        }
        return;
    }
    if (r->kind == KIND_CALC)
    {
        wl_copy(ui.wl, r->target);
        ui_hide();
        return;
    }
    // The program gets the right to take the focus from the launcher
    wl_activation_token(ui.wl, run_with_token, g_strdup(r->id));
}

static void open_result_actions(void)
{
    const Result *result = current_result();
    if (!result)
        return;
    Query *menu;
    if (ui.marked_paths->len)
    {
        menu = query_new("", NULL, NULL);
        g_autofree char *detail = g_strdup_printf(T("%u marked results"), ui.marked_paths->len);
        query_add_action(menu, T("Archive marked files"), detail, "package-x-generic", "zip selection", false);
        bool images = true, pdfs = ui.marked_paths->len > 1;
        for (guint i = 0; i < ui.marked_paths->len; ++i)
        {
            const char *path = g_ptr_array_index(ui.marked_paths, i);
            images = images && tools_image_suffix(path) != NULL;
            pdfs = pdfs && content_is_pdf(path);
        }
        if (images)
        {
            query_add_action(menu, T("Resize to 1280 pixels"), detail, "image-x-generic", "resize selection 1280", false);
            query_add_action(menu, T("Convert to WebP"), detail, "image-x-generic", "convert selection to webp", false);
        }
        if (pdfs)
            query_add_action(menu, T("Merge the selected PDFs"), detail, "application-pdf", "merge pdf selection", false);
        ui.use_marked_results = true;
    }
    else
        menu = query_result_actions(result);
    if (!query_results(menu)->len)
    {
        query_free(menu);
        return;
    }
    ui.run_pending = false;
    g_clear_handle_id(&ui.run_timer, g_source_remove);
    g_clear_pointer(&ui.query, query_free);
    ui.query = menu;
    show_results(true);
}

static void toggle_result_mark(void)
{
    const Result *result = current_result();
    if (!result || (result->kind != KIND_PATH && result->kind != KIND_DOCUMENT) ||
        !g_file_test(result->target, G_FILE_TEST_IS_REGULAR))
        return;
    guint index;
    if (marked_path(result, &index))
        g_ptr_array_remove_index(ui.marked_paths, index);
    else
        g_ptr_array_add(ui.marked_paths, g_strdup(result->target));
    ui.result_selected = true;
    show_results(false);
}

static gboolean run_timeout(gpointer data)
{
    ui.run_timer = 0;
    if (ui.run_pending)
        run_selected();
    return G_SOURCE_REMOVE;
}

static void run_current(void)
{
    if (best_match_pending())
    {
        // Typed and pressed Enter at once: the best match runs when it is there
        ui.run_pending = true;
        g_clear_handle_id(&ui.run_timer, g_source_remove);
        ui.run_timer = g_timeout_add(RUN_WAIT_MS, run_timeout, NULL);
        return;
    }
    run_selected();
}

static int row_at(double y)
{
    // y from the body's top
    double offset = y - LIST_PADDING;
    if (offset < 0)
        return -1;
    int slot = (int)(offset / ROW_HEIGHT);
    return slot < visible_rows() ? ui.first + slot : -1;
}

// --- Gemini

static void set_busy(bool busy)
{
    if (busy == ui.busy)
        return;
    ui.busy = busy;
    if (busy)
        ui.busy_start = now_ms();
    invalidate_field();
}

static void on_chat_changed(void *data)
{
    if (ui.mode == MODE_SEARCH || chat_showing_actions() != (ui.mode == MODE_ACTIONS))
        return;
    invalidate_body();
    update_height();
}

static void ask_for_key(bool explain)
{
    ui.asking_key = true;
    entry_set_secret(&ui.entry, true);
    entry_set_text(&ui.entry, "");
    caret_restart();
    if (!explain)
        return;
    g_autofree char *link = g_strdup_printf("[aistudio.google.com/apikey](%s)", API_KEY_URL);
    g_autofree char *how = g_strdup_printf(T("Get one at %s (a Google account is enough, no card), paste it above and press Enter."), link);
    g_autofree char *note = g_strdup_printf("**%s** %s", T("Gemini needs a free API key."), how);
    chat_add_note(note, COLOR_TEXT);
    chat_add_note(T("On the free tier Google may use what you send to improve its products, and people may read it. Do not send anything private."),
                  COLOR_GRAY);
}

static void gemini_text(const char *delta, void *data)
{
    chat_use_actions(false);
    chat_append_answer(delta);
    chat_use_actions(ui.mode == MODE_ACTIONS);
}

static void gemini_finished(const char *error, void *data)
{
    chat_use_actions(false);
    chat_end_question();
    chat_close_card();
    if (error)
        chat_add_error(error);
    chat_use_actions(ui.mode == MODE_ACTIONS);
}

static void gemini_busy_changed(bool busy, void *data)
{
    if (ui.mode == MODE_AI)
        set_busy(busy || ui.checking_key);
}

static void gemini_key_checked(bool valid, const char *message, void *data)
{
    chat_use_actions(false);
    ui.checking_key = false;
    if (ui.mode == MODE_AI)
        set_busy(gemini_busy());
    if (!valid)
    {
        g_autofree char *text = g_strdup_printf(T("Google did not accept this key: %s"), message);
        chat_add_error(text);
        if (ui.mode == MODE_AI)
        {
            entry_select_all(&ui.entry);
            invalidate_field();
        }
        chat_use_actions(ui.mode == MODE_ACTIONS);
        return;
    }
    ui.asking_key = false;
    if (ui.mode == MODE_AI)
    {
        entry_set_secret(&ui.entry, false);
        entry_set_text(&ui.entry, "");
    }
    chat_clear();
    chat_add_note(T("Ready. Ask anything, or have Gemini do something on this computer: what only reads runs at once, and it asks you before anything is deleted, overwritten or uninstalled."),
                  COLOR_TEXT);
    caret_restart();
    chat_use_actions(ui.mode == MODE_ACTIONS);
}

static void gemini_key_rejected(void *data)
{
    if (ui.mode == MODE_AI)
        ask_for_key(true);
    else
        ui.asking_key = true;
}

static const GeminiHandler gemini_handler = {
    .text = gemini_text,
    .finished = gemini_finished,
    .busy = gemini_busy_changed,
    .key_checked = gemini_key_checked,
    .key_rejected = gemini_key_rejected,
};

static void tool_activity(const char *text, const char *icon, void *data)
{
    chat_use_actions(ui.action_running);
    chat_add_activity(text, icon);
    chat_use_actions(ui.mode == MODE_ACTIONS);
}

static void tool_ask(DangerLevel level, const char *title, const char *warning, const char *detail, void *data)
{
    // A question waits for the user; it does not pop up over what they are doing
    CardLevel card = level == DANGER_SEVERE ? CARD_DANGER : level == DANGER_DELETE || warning ? CARD_WARNING : CARD_PLAIN;
    chat_use_actions(ui.action_running);
    chat_ask(card, title, warning, detail);
    chat_use_actions(ui.mode == MODE_ACTIONS);
}

// What Gemini opens gets a token first, so its window takes the focus; the
// result is copied, as the search that found it may be gone by then
static void tool_run_with_token(const char *token, void *data)
{
    Result *r = data;
    result_run(r, token);
    g_free(r->id);
    g_free(r->target);
    g_free(r);
}

static bool tool_run(const Result *r, void *data)
{
    if (r->kind == KIND_CALC)
    {
        wl_copy(ui.wl, r->target);
        return true;
    }
    // Runner matches stay with their search, and power actions take no focus
    if (r->kind == KIND_RUNNER || r->kind == KIND_POWER)
        return result_run(r, NULL);
    Result *copy = g_new0(Result, 1);
    copy->kind = r->kind;
    copy->id = g_strdup(r->id);
    copy->target = g_strdup(r->target);
    wl_activation_token(ui.wl, tool_run_with_token, copy);
    return true;
}

typedef struct
{
    char *file;
    GStrv uris;
} Launch;

static void launch_with_token(const char *token, void *data)
{
    Launch *l = data;
    launch_desktop_uris(l->file, (const char *const *)l->uris, token);
    g_free(l->file);
    g_strfreev(l->uris);
    g_free(l);
}

static bool tool_launch(const char *desktop_file, const char *const *uris, void *data)
{
    if (!g_file_test(desktop_file, G_FILE_TEST_IS_REGULAR))
        return false;
    Launch *l = g_new0(Launch, 1);
    l->file = g_strdup(desktop_file);
    l->uris = uris ? g_strdupv((char **)uris) : NULL;
    wl_activation_token(ui.wl, launch_with_token, l);
    return true;
}

static void tool_source(const char *title, const char *query, const char *url, void *data)
{
    if (query)
        chat_add_search(query, url);
    else
        chat_add_source(title, url);
}

static void tool_research(const char *what, const char *url, const char *via, bool page, const char *failed, void *data)
{
    chat_add_research(what, url, via, page, failed);
}

static const ToolsHandler tools_handler = {
    .activity = tool_activity,
    .ask = tool_ask,
    .run = tool_run,
    .source = tool_source,
    .research = tool_research,
    .launch = tool_launch,
};

static void ensure_ai(void)
{
    if (ui.ai_ready)
        return;
    ui.ai_ready = true;
    gemini_init(&gemini_handler, NULL);
    gemini_warm();
}

static void answer(bool allowed)
{
    chat_close_card();
    tools_answer(allowed);
}

// Allow, unless the card came up too short a while ago to have been read
static void allow(void)
{
    if (chat_asking_ms() >= (chat_card_level() == CARD_DANGER ? DANGER_GUARD_MS : CONFIRM_GUARD_MS))
        answer(true);
}

// The folder the user is in, as Explorer tells when Run7 opens over it
static void focus_changed(void *data)
{
    g_clear_pointer(&ui.ai_placeholder, g_free);
    const char *folder = focus_folder();
    if (folder)
    {
        g_autofree char *name = strcmp(folder, g_get_home_dir()) == 0 ? g_strdup("~") : g_path_get_basename(folder);
        ui.ai_placeholder = g_strdup_printf(T("Ask Gemini about %s"), name);
    }
    g_clear_object(&ui.placeholder_layout);
    invalidate_field();
    if (wl_shown(ui.wl) && ui.mode == MODE_SEARCH && !*entry_text(&ui.entry))
    {
        g_clear_pointer(&ui.query_text, g_free);
        search("");
    }
}

static void stop_ai(void)
{
    gemini_stop();
    chat_end_question();
    chat_close_card();
    chat_add_note(T("Stopped."), COLOR_GRAY);
}

static void submit(void)
{
    g_autofree char *text = g_strstrip(g_strdup(entry_text(&ui.entry)));
    if (!*text || ui.checking_key)
        return;
    if (ui.action_running)
    {
        chat_add_error(T("Finish the current request first."));
        return;
    }
    if (ui.asking_key)
    {
        ui.checking_key = true;
        set_busy(true);
        gemini_check_key(text);
        return;
    }
    if (gemini_busy())
        return;
    chat_add_prompt(text);
    entry_set_text(&ui.entry, "");
    g_clear_pointer(&ui.prompt_text, g_free);
    caret_restart();
    gemini_send(text);
}

static void new_chat(void)
{
    if (ui.ai_ready)
        gemini_reset();
    chat_use_actions(false);
    chat_clear();
    chat_use_actions(ui.mode == MODE_ACTIONS);
    g_clear_pointer(&ui.prompt_text, g_free);
    if (ui.mode == MODE_AI)
    {
        if (ui.asking_key)
            ask_for_key(true);
        else
            entry_set_text(&ui.entry, "");
        caret_restart();
    }
    update_height();
}

// --- Local actions and file operations

static void action_lines(GString *text, JsonArray *items)
{
    for (guint i = 0; items && i < json_array_get_length(items); ++i)
    {
        const char *item = string_at(items, i, "");
        if (*item)
            g_string_append_printf(text, "• %s\n", item);
    }
}

static void action_list(GString *text, JsonArray *items)
{
    for (guint i = 0; items && i < json_array_get_length(items); ++i)
    {
        JsonObject *item = object_at(items, i);
        if (!item)
            continue;
        const char *path = string_member(item, "path", string_member(item, "to", ""));
        const char *error = string_member(item, "error", "");
        const char *title = string_member(item, "title", "");
        const char *url = string_member(item, "url", "");
        const char *action = string_member(item, "action", "");
        if (*path)
            g_string_append_printf(text, "• %s%s%s\n", path, *error ? " — " : "", error);
        if (*action)
            g_string_append_printf(text, "• %s · %s · %s %" G_GINT64_FORMAT "\n%s\n", T(action),
                string_member(item, "folder", ""), T("Undoable items"),
                json_object_get_int_member(item, "undoable_items"), string_member(item, "id", ""));
        if (*title)
            g_string_append_printf(text, "**%s**\n%s\n", title, url);
        if (json_object_has_member(item, "version"))
        {
            const char *fields[] = {"permissions", "host_permissions", "optional_permissions", "optional_host_permissions",
                "data_collection_permissions", "optional_data_collection_permissions"};
            const char *labels[] = {"Permissions", "Site access", "Optional permissions", "Optional site access",
                "Data collection", "Optional data collection"};
            g_string_append_printf(text, "%s %s\n", T("Version"), string_member(item, "version", ""));
            bool listed = false;
            for (guint j = 0; j < G_N_ELEMENTS(fields); ++j)
            {
                JsonArray *values = array_member(item, fields[j]);
                if (!values || !json_array_get_length(values))
                    continue;
                listed = true;
                g_string_append_printf(text, "%s\n", T(labels[j]));
                action_lines(text, values);
            }
            if (!listed)
                g_string_append_printf(text, "%s\n", T("No permissions listed by the store."));
            g_string_append_c(text, '\n');
        }
    }
}

static void action_jobs(GString *text, JsonArray *jobs)
{
    for (guint i = 0; jobs && i < json_array_get_length(jobs); ++i)
    {
        JsonObject *job = object_at(jobs, i);
        g_string_append_printf(text, "• %s · %s\n", T(string_member(job, "action", "")), string_member(job, "folder", ""));
        g_string_append_printf(text, T("%" G_GINT64_FORMAT "/%" G_GINT64_FORMAT " complete · %" G_GINT64_FORMAT " need attention"),
            int_member(job, "job_done", 0), int_member(job, "job_total", 0), int_member(job, "job_conflicts", 0));
        g_string_append_printf(text, "\n%s\n", string_member(job, "job_id", ""));
        JsonArray *samples = array_member(job, "samples");
        for (guint j = 0; samples && j < json_array_get_length(samples); ++j)
        {
            JsonObject *sample = object_at(samples, j);
            const char *error = string_member(sample, "error", "");
            g_string_append_printf(text, "  %s · %s%s%s\n", T(string_member(sample, "status", "")),
                string_member(sample, "path", ""), *error ? " — " : "", T(error));
        }
    }
    if (jobs && json_array_get_length(jobs))
        g_string_append_printf(text, "%s\n", T("Ctrl+R resumes the newest unfinished job."));
}

static char *action_report(JsonObject *result)
{
    g_autoptr(GString) text = g_string_new(NULL);
    const char *counts[] = {"created", "transferred", "completed", "failed", "undone", "skipped", "matches", "tabs_opened", "job_remaining"};
    const char *labels[] = {"Created", "Transferred", "Completed", "Failed", "Undone", "Skipped", "Matches", "Tabs opened",
        "Remaining in this job"};
    for (guint i = 0; i < G_N_ELEMENTS(counts); ++i)
    {
        if (json_object_has_member(result, counts[i]))
            g_string_append_printf(text, "%s %" G_GINT64_FORMAT "\n", T(labels[i]), json_object_get_int_member(result, counts[i]));
    }
    const char *values[] = {"workspace", "workflow", "folder", "destination", "archive", "output", "title", "url", "summary", "ocr_text"};
    for (guint i = 0; i < G_N_ELEMENTS(values); ++i)
    {
        const char *value = string_member(result, values[i], "");
        if (*value)
            g_string_append_printf(text, "%s\n", value);
    }
    if (bool_member(result, "saved", false))
        g_string_append_printf(text, "%s\n", T("Workspace saved."));
    if (bool_member(result, "workflow_saved", false))
        g_string_append_printf(text, "%s\n", T("Workflow saved. Search for its name to run it."));
    if (bool_member(result, "copied", false))
        g_string_append_printf(text, "%s\n", T("Copied to the clipboard."));
    if (json_object_has_member(result, "terminal_opened") && !bool_member(result, "terminal_opened", false))
        g_string_append_printf(text, "%s\n", T("The workspace terminal could not be started."));
    const char *lists[] = {"operations", "results", "entries", "failures", "tabs", "addons"};
    for (guint i = 0; i < G_N_ELEMENTS(lists); ++i)
        action_list(text, array_member(result, lists[i]));
    action_jobs(text, array_member(result, "jobs"));
    const char *rows[] = {"first_names", "outputs", "workspaces", "workflows", "missing"};
    for (guint i = 0; i < G_N_ELEMENTS(rows); ++i)
        action_lines(text, array_member(result, rows[i]));
    const char *error = string_member(result, "error", "");
    if (*error)
        g_string_append_printf(text, "%s\n", T(error));
    const char *history_error = string_member(result, "history_error", "");
    if (*history_error)
        g_string_append_printf(text, "%s\n", T(history_error));
    if (bool_member(result, "scan_limited", false) && array_member(result, "documents"))
        g_string_append_printf(text, "%s\n", T("Search limit reached. The preview includes the matches found so far."));
    if (!text->len)
        g_string_append(text, T("No entries yet."));
    return g_strdup(text->str);
}

static void progress_text(char *text)
{
    if (g_strcmp0(text, ui.action_progress) != 0)
    {
        // The cached Pango layout can still refer to the previous label.
        ui.placeholder = NULL;
        g_clear_object(&ui.placeholder_layout);
        g_free(ui.action_progress);
        ui.action_progress = text;
        invalidate_field();
    }
    else
        g_free(text);
}

static gboolean action_progress(gpointer data)
{
    guint done = 0, total = 0;
    if (tools_local_progress(&done, &total) && total > 0)
        progress_text(g_strdup_printf(T("Working… %u / %u"), done, total));
    return G_SOURCE_CONTINUE;
}

static void show_documents(JsonObject *result, JsonArray *documents)
{
    set_mode(MODE_SEARCH);
    g_clear_pointer(&ui.query, query_free);
    ui.query = query_new("", NULL, NULL);
    for (guint i = 0; i < json_array_get_length(documents); ++i)
    {
        JsonObject *doc = object_at(documents, i);
        int position = (int)int_member(doc, "position", 0);
        query_add_document(ui.query, string_member(doc, "path", ""), string_member(doc, "snippet", ""),
            bool_member(doc, "pdf", false) ? position : -position);
    }
    if (query_results(ui.query)->len)
        show_results(true);
    else
    {
        no_matches();
        set_message(T(bool_member(result, "scan_limited", false) ?
            "Search limit reached. Try a smaller folder." : "No files contain that text."));
        invalidate_body();
    }
}

static void show_paths(JsonArray *paths)
{
    set_mode(MODE_SEARCH);
    g_clear_pointer(&ui.query, query_free);
    ui.query = query_new("", NULL, NULL);
    for (guint i = 0; i < json_array_get_length(paths); ++i)
        query_add_path(ui.query, string_at(paths, i, ""));
    if (query_results(ui.query)->len)
        show_results(true);
    else
        no_matches();
}

static void show_command_templates(JsonArray *commands)
{
    set_mode(MODE_SEARCH);
    g_clear_pointer(&ui.query, query_free);
    ui.query = query_new("", NULL, NULL);
    for (guint i = 0; i < json_array_get_length(commands); ++i)
    {
        const char *command = string_at(commands, i, "");
        if (*command)
            query_add_action(ui.query, command, T("Enter a Run7 command"), "system-run", command, true);
    }
    show_results(true);
}

static void show_browser_items(JsonArray *items)
{
    set_mode(MODE_SEARCH);
    g_clear_pointer(&ui.query, query_free);
    ui.query = query_new("", NULL, NULL);
    g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < json_array_get_length(items); ++i)
    {
        JsonObject *item = object_at(items, i);
        const char *path = string_member(item, "path", "");
        const char *url = string_member(item, "url", "");
        if (g_path_is_absolute(path) && g_file_test(path, G_FILE_TEST_IS_REGULAR))
        {
            if (g_hash_table_add(seen, (gpointer)path))
                query_add_path(ui.query, path);
        }
        else if (json_object_has_member(item, "detail"))
        {
            query_add_notice(ui.query, string_member(item, "title", url), string_member(item, "detail", ""));
        }
        else if (*url && g_hash_table_add(seen, (gpointer)url))
        {
            const char *name = string_member(item, "title", url);
            query_add_tab(ui.query, name, url, NULL);
        }
    }
    if (query_results(ui.query)->len)
        show_results(true);
    else
        no_matches();
}

static void action_finished(JsonObject *result, void *data)
{
    const char *tool = data;
    if (ui.capture_pending && !wl_shown(ui.wl))
        ui_show();
    ui.capture_pending = false;
    ui.action_running = false;
    g_clear_handle_id(&ui.action_timer, g_source_remove);
    progress_text(NULL);
    if (ui.mode == MODE_ACTIONS)
        set_busy(false);
    const char *clipboard = string_member(result, "clipboard_result", NULL);
    if (clipboard && wl_shown(ui.wl))
    {
        wl_copy(ui.wl, clipboard);
        json_object_set_boolean_member(result, "copied", true);
    }
    JsonObject *retry = object_member(result, "retry");
    if (json_object_has_member(result, "job_id"))
        g_clear_pointer(&ui.retry_args, json_object_unref);
    else if (retry || (json_object_has_member(result, "error") &&
        (g_str_equal(tool, "zip_files") || g_str_equal(tool, "merge_pdfs"))))
    {
        g_clear_pointer(&ui.retry_args, json_object_unref);
        ui.retry_args = json_object_ref(retry ? retry : ui.action_args);
        ui.retry_tool = tool;
    }
    g_clear_pointer(&ui.action_args, json_object_unref);
    const char *path = string_member(result, "output", string_member(result, "archive",
        string_member(result, "destination", string_member(result, "folder", ""))));
    if (g_path_is_absolute(path))
    {
        g_free(ui.action_path);
        ui.action_path = g_strdup(path);
    }
    g_autofree char *report = action_report(result);
    chat_use_actions(true);
    chat_append_answer(report);
    chat_end_answer();
    if (ui.retry_args)
        chat_add_note(T("Ctrl+R retries the failed items. Ctrl+Z undoes the latest file operation."), COLOR_GRAY);
    else if (int_member(result, "job_remaining", 0) > 0)
        chat_add_note(T("Ctrl+R resumes the newest unfinished job."), COLOR_GRAY);
    chat_use_actions(ui.mode == MODE_ACTIONS);
    JsonArray *documents = array_member(result, "documents");
    JsonArray *paths = array_member(result, "paths");
    JsonArray *browser_items = array_member(result, "browser_items");
    JsonArray *commands = array_member(result, "commands");
    const char *input = string_member(result, "input", "");
    if (ui.mode == MODE_ACTIONS && wl_shown(ui.wl) && !json_object_has_member(result, "error"))
    {
        if (*input)
        {
            set_mode(MODE_SEARCH);
            entry_set_text(&ui.entry, input);
            caret_restart();
            search(entry_text(&ui.entry));
        }
        else if (documents)
            show_documents(result, documents);
        else if (commands)
            show_command_templates(commands);
        else if (paths && json_array_get_length(paths))
            show_paths(paths);
        else if (browser_items)
            show_browser_items(browser_items);
    }
    if (bool_member(result, "open_result", false) && g_path_is_absolute(path))
    {
        Result output = {.kind = KIND_PATH, .id = "workflow-output", .target = (char *)path};
        tool_run(&output, NULL);
    }
    json_object_unref(result);
}

static void action_read_clipboard(void *data, const char *text)
{
    const char *tool = data;
    if (text && *text)
    {
        json_object_set_string_member(ui.action_args, "clipboard", text);
        tools_execute_local(tool, ui.action_args, action_finished, data);
    }
    else
    {
        JsonObject *result = json_object_new();
        json_object_set_string_member(result, "error", "Copy text up to 1 MiB first.");
        action_finished(result, data);
    }
}

static void start_action(const char *tool, JsonObject *args)
{
    if (ui.action_running || gemini_busy() || ui.checking_key)
    {
        chat_add_error(T("Finish the current request first."));
        return;
    }
    ui.action_running = true;
    ui.action_args = json_object_ref(args);
    progress_text(g_strdup(T("Working…")));
    set_busy(true);
    ui.action_timer = g_timeout_add(200, action_progress, NULL);
    if (g_str_equal(tool, "ocr_region") && !json_object_has_member(args, "path"))
    {
        ui.capture_pending = true;
        ui_hide();
    }
    if (g_str_has_prefix(tool, "clipboard_"))
        wl_read_clipboard(ui.wl, action_read_clipboard, (void *)tool);
    else
        tools_execute_local(tool, args, action_finished, (void *)tool);
}

static void submit_action(const char *text)
{
    if (ui.action_running)
        return;
    g_autoptr(LocalAction) action = local_action_parse(text);
    if (action && (g_str_equal(action->tool, "workspace_list") || g_str_equal(action->tool, "workflow_list")))
    {
        Kind kind = g_str_equal(action->tool, "workspace_list") ? KIND_WORKSPACE : KIND_WORKFLOW;
        set_mode(MODE_SEARCH);
        entry_set_text(&ui.entry, text);
        g_free(ui.query_text);
        ui.query_text = g_strdup(text);
        g_clear_pointer(&ui.query, query_free);
        ui.query = query_saved(kind, NULL);
        if (query_results(ui.query)->len)
            show_results(true);
        else
            no_matches();
        caret_restart();
        return;
    }
    chat_add_prompt(text);
    if (!action)
    {
        chat_add_error(T("Run7 command not found. Type “run7 commands” for examples."));
        return;
    }
    if (g_str_equal(action->tool, "local_help"))
    {
        chat_add_note(T("create 52 sa.txt here\nTest klasörü oluştur ve içine 100 tane dosya oluştur\nzip selection\nrename selection holiday-001.jpg\nresize selection 1280\n"
            "merge pdf selection\nread text from screen\nsummarize this tab\nfind tabs example\ncompare extensions uBlock Origin, Privacy Badger\n"
            "save workspace Win7Nux | ~/projects/Win7Nux | https://github.com/BuggingDev/Win7Nux\nopen workspace Win7Nux\n"
            "search contents warranty | ~/Downloads\nsave workflow Invoices | pdf 30 invoice | ~ | merge Invoices.pdf | open\n"
            "format clipboard JSON\nclean clipboard link\nconvert clipboard table to CSV\nsave clipboard as a note\n"
            "Ctrl+J opens operations · Ctrl+R resumes · Esc cancels · Ctrl+Z undoes · Ctrl+O opens the result"), COLOR_TEXT);
        chat_add_note(T("Ctrl+D pins or unpins the selected search result."), COLOR_TEXT);
        return;
    }
    const char *selection_tools[] = {"zip_files", "batch_rename", "resize_images", "convert_images",
        "merge_pdfs", "transfer_files", "workflow_run"};
    for (guint i = 0; i < G_N_ELEMENTS(selection_tools); ++i)
    {
        if (!g_str_equal(action->tool, selection_tools[i]))
            continue;
        JsonArray *paths = json_array_new();
        if (ui.use_marked_results)
        {
            for (guint j = 0; j < ui.marked_paths->len; ++j)
                json_array_add_string_element(paths, g_ptr_array_index(ui.marked_paths, j));
        }
        else
        {
            const char *const *selected = focus_selected();
            for (guint j = 0; selected && selected[j]; ++j)
                json_array_add_string_element(paths, selected[j]);
        }
        json_object_set_array_member(action->args, "paths", paths);
        break;
    }
    ui.use_marked_results = false;
    entry_set_text(&ui.entry, "");
    caret_restart();
    start_action(action->tool, action->args);
}

static void enter_action(const char *text)
{
    set_mode(MODE_ACTIONS);
    if (*text)
        submit_action(text);
}

// --- Modes

static void set_mode(Mode mode)
{
    if (mode == ui.mode)
        return;
    if (ui.mode == MODE_SEARCH)
    {
        g_free(ui.search_text);
        ui.search_text = g_strdup(entry_text(&ui.entry));
    }
    else if (ui.mode == MODE_AI && !ui.asking_key)
    {
        g_free(ui.prompt_text);
        ui.prompt_text = g_strdup(entry_text(&ui.entry));
    }
    ui.mode = mode;
    chat_use_actions(mode == MODE_ACTIONS);
    entry_set_secret(&ui.entry, false);
    if (mode == MODE_AI)
    {
        ensure_ai();
        if (!gemini_has_key())
        {
            ask_for_key(chat_empty());
        }
        else
        {
            // Tab asks about what was typed
            g_autofree char *typed = g_strstrip(g_strdup(ui.search_text));
            entry_set_text(&ui.entry, ui.prompt_text && *ui.prompt_text ? ui.prompt_text : typed);
        }
        set_busy(gemini_busy() || ui.checking_key);
    }
    else if (mode == MODE_ACTIONS)
    {
        entry_set_text(&ui.entry, "");
        set_busy(ui.action_running);
    }
    else
    {
        set_busy(false);
        entry_set_text(&ui.entry, ui.search_text ? ui.search_text : "");
        search(ui.search_text);
    }
    ui.fade_start = now_ms();
    ui.selecting = false;
    caret_restart();
    invalidate(NULL);
    update_height();
}

// --- Wayland events

static void on_configure(void *data, int width, int height)
{
    if (width != ui.width || height != ui.height)
    {
        ui.width = width;
        ui.height = height;
        cairo_rectangle_int_t *rects = NULL;
        int n = frame_shape(width, height, &rects);
        wl_set_blur(ui.wl, rects, n);
        g_free(rects);
        // The panel's inside (alpha 252): no blur needed behind it
        Rect content = content_rect();
        wl_set_opaque(ui.wl, &content);
    }
    invalidate(NULL);
    tick();
}

static void on_frame(void *data)
{
    tick();
}

static void reset_session(void)
{
    g_ptr_array_set_size(ui.marked_paths, 0);
    ui.use_marked_results = false;
    // The next search starts empty, as in the Start menu
    ui.hidden_at = now_ms();
    ui.open_started_us = 0;
    g_clear_pointer(&ui.search_text, g_free);
    g_clear_pointer(&ui.query_text, g_free);
    g_clear_pointer(&ui.query, query_free);
    g_clear_pointer(&ui.tab_keys, g_strfreev);
    g_clear_pointer(&ui.tab_snapshot, json_object_unref);
    ui.run_pending = false;
    ui.result_selected = false;
    g_clear_handle_id(&ui.run_timer, g_source_remove);
    g_clear_handle_id(&ui.searching_timer, g_source_remove);
    g_clear_handle_id(&ui.caret_timer, g_source_remove);
    g_clear_handle_id(&ui.focus_check, g_source_remove);
    g_clear_handle_id(&ui.draw_idle, g_source_remove);
    g_clear_handle_id(&ui.draw_retry, g_source_remove);
    clear_rows();
    set_message(NULL);
    ui.rows_fresh = true;
    ui.growing = false;
    ui.selecting = false;
    cairo_region_destroy(ui.damage);
    ui.damage = cairo_region_create();
    if (ui.mode == MODE_SEARCH)
        entry_set_text(&ui.entry, "");
    // A hidden launcher keeps little: pictures and laid out text go
    g_clear_object(&ui.placeholder_layout);
    g_clear_object(&ui.hint_layout);
    icons_trim();
    search_session_end();
    malloc_trim(0);
}

static void on_closed(void *data)
{
    reset_session();
}

static gboolean check_focus(gpointer data)
{
    ui.focus_check = 0;
    // A click elsewhere closes it, as it closes the Start menu
    if (wl_shown(ui.wl) && !wl_focused(ui.wl))
        ui_hide();
    return G_SOURCE_REMOVE;
}

static void on_focus(void *data, bool focused)
{
    caret_restart();
    if (focused || !wl_shown(ui.wl) || now_ms() - ui.shown_at <= SETTLE_MS || ui.focus_check)
        return;
    ui.focus_check = g_idle_add(check_focus, NULL);
}

static void on_key(void *data, xkb_keysym_t sym, const char *text, unsigned mods)
{
    bool ai = ui.mode == MODE_AI;
    bool actions = ui.mode == MODE_ACTIONS;
    bool asking = (ai || actions) && chat_asking();
    switch (sym)
    {
        case XKB_KEY_Tab:
        case XKB_KEY_ISO_Left_Tab:
            // On a card Tab moves between its buttons, as in a dialog
            if (asking)
            {
                chat_card_move_focus();
                invalidate_body();
            }
            else
            {
                set_mode(ai || actions ? MODE_SEARCH : MODE_AI);
            }
            return;
        case XKB_KEY_Left:
        case XKB_KEY_KP_Left:
        case XKB_KEY_Right:
        case XKB_KEY_KP_Right:
            if (asking)
            {
                chat_card_move_focus();
                invalidate_body();
                return;
            }
            break;
        case XKB_KEY_Escape:
            if (asking)
                answer(false);
            else if (actions && tools_cancel_local())
                progress_text(g_strdup(T("Cancelling…")));
            else if (ai && gemini_busy())
                stop_ai();
            else
                ui_hide();
            return;
        case XKB_KEY_Return:
        case XKB_KEY_KP_Enter:
            if (!ai && !actions && (mods & (MOD_ALT | MOD_CTRL | MOD_SHIFT | MOD_SUPER)) == MOD_ALT)
            {
                wl_stop_repeat(ui.wl);
                open_result_actions();
            }
            else if (asking)
            {
                if (chat_card_focus() == CHAT_CANCEL)
                    answer(false);
                else
                    allow();
            }
            else if (ai)
            {
                submit();
            }
            else if (actions)
            {
                g_autofree char *command = g_strstrip(g_strdup(entry_text(&ui.entry)));
                if (*command)
                    submit_action(command);
            }
            else
            {
                run_current();
            }
            return;
        case XKB_KEY_Up:
        case XKB_KEY_KP_Up:
        case XKB_KEY_Down:
        case XKB_KEY_KP_Down:
        case XKB_KEY_Page_Up:
        case XKB_KEY_KP_Page_Up:
        case XKB_KEY_Page_Down:
        case XKB_KEY_KP_Page_Down:
        {
            bool up = sym == XKB_KEY_Up || sym == XKB_KEY_KP_Up || sym == XKB_KEY_Page_Up || sym == XKB_KEY_KP_Page_Up;
            bool page = sym == XKB_KEY_Page_Up || sym == XKB_KEY_KP_Page_Up || sym == XKB_KEY_Page_Down || sym == XKB_KEY_KP_Page_Down;
            int sign = up ? -1 : 1;
            if (ai || actions)
            {
                chat_scroll(sign * (page ? 5 : 1));
                invalidate_body();
            }
            else
            {
                move_current(sign * (page ? MAX_ROWS : 1));
            }
            return;
        }
        default:
            break;
    }
    unsigned lower = xkb_keysym_to_lower(sym);
    if (!asking && (mods & (MOD_CTRL | MOD_ALT | MOD_SHIFT)) == MOD_CTRL)
    {
        if (!ai && !actions && lower == XKB_KEY_space && !(mods & MOD_SUPER))
        {
            wl_stop_repeat(ui.wl);
            toggle_result_mark();
            return;
        }
        if (!ai && !actions && lower == XKB_KEY_d && !(mods & MOD_SUPER))
        {
            wl_stop_repeat(ui.wl);
            toggle_favorite();
            return;
        }
        if (lower == XKB_KEY_j)
        {
            if (!ui.action_running)
                enter_action("jobs");
            else
                set_mode(MODE_ACTIONS);
            return;
        }
        if (ai && lower == XKB_KEY_n && !ui.action_running)
        {
            new_chat();
            return;
        }
        if (actions && !ui.action_running && lower == XKB_KEY_z)
        {
            submit_action("undo");
            return;
        }
        if (actions && !ui.action_running && lower == XKB_KEY_r)
        {
            if (ui.retry_args)
            {
                g_autoptr(JsonObject) args = g_steal_pointer(&ui.retry_args);
                chat_add_prompt(T("Retry failed items"));
                start_action(ui.retry_tool, args);
            }
            else
                submit_action("resume job");
            return;
        }
        if (actions && !ui.action_running && lower == XKB_KEY_o && ui.action_path)
        {
            Result result = {.kind = KIND_PATH, .id = "action-output", .target = ui.action_path};
            tool_run(&result, NULL);
            return;
        }
    }
    bool changed = false;
    if (entry_key(&ui.entry, ui.wl, sym, text, mods, &changed))
    {
        caret_restart();
        if (changed && ui.mode == MODE_SEARCH)
            search(entry_text(&ui.entry));
        return;
    }
    if (ui.mode == MODE_SEARCH && (mods & (MOD_CTRL | MOD_ALT | MOD_SHIFT)) == MOD_CTRL && lower == XKB_KEY_c)
    {
        // entry_key already handled any selected input. Never run a result to copy it.
        const Result *r = current_result();
        if (r && !ui.entry.secret)
        {
            bool literal = r->kind == KIND_PATH || r->kind == KIND_URL ||
                           r->kind == KIND_COMMAND || r->kind == KIND_CALC;
            const char *value = literal ? r->target : r->title;
            if (value && *value)
                wl_copy(ui.wl, value);
        }
        return;
    }
    if ((ai || actions) && (mods & (MOD_CTRL | MOD_ALT)) == MOD_CTRL && lower == XKB_KEY_c)
    {
        // Ctrl+C with nothing selected: the last answer
        g_autofree char *last = chat_last_answer();
        if (last)
            wl_copy(ui.wl, last);
    }
}

static void on_paste(void *data, const char *text)
{
    if (!wl_shown(ui.wl))
        return;
    entry_insert(&ui.entry, text);
    caret_restart();
    if (ui.mode == MODE_SEARCH)
        search(entry_text(&ui.entry));
}

static void hover_send(bool over)
{
    if (over == ui.send_hover)
        return;
    ui.send_hover = over;
    Rect send = send_rect();
    invalidate(&send);
}

// What a click on the send button does; a click that follows a send at
// double-click speed does not stop the answer it started
static void press_send(void)
{
    switch (send_state())
    {
        case SEND_GO:
            ui.sent_at = now_ms();
            if (ui.mode == MODE_ACTIONS)
            {
                g_autofree char *command = g_strstrip(g_strdup(entry_text(&ui.entry)));
                submit_action(command);
            }
            else
                submit();
            break;
        case SEND_STOP:
            if (now_ms() - ui.sent_at >= DOUBLE_CLICK_MS)
            {
                if (ui.mode == MODE_ACTIONS)
                {
                    if (tools_cancel_local())
                        progress_text(g_strdup(T("Cancelling…")));
                }
                else
                    stop_ai();
            }
            break;
        case SEND_NONE:
            break;
    }
}

static void on_motion(void *data, double x, double y)
{
    Rect edit = edit_rect(), body = body_rect(), send = send_rect();
    if (ui.selecting)
    {
        entry_drag(&ui.entry, x - edit.x - TEXT_INSET);
        invalidate_field();
        return;
    }
    hover_send(send_state() != SEND_NONE && inside(&send, x, y));
    WlCursor cursor = inside(&edit, x, y) ? CURSOR_TEXT : CURSOR_DEFAULT;
    if (inside(&body, x, y))
    {
        if (ui.mode != MODE_SEARCH)
        {
            if (chat_hover(x - body.x, y - body.y))
                invalidate_body();
            ChatHit hit = chat_hit(x - body.x, y - body.y, NULL);
            if (hit == CHAT_LINK || hit == CHAT_TOGGLE)
                cursor = CURSOR_POINTER;
        }
        else if (x != ui.pointer_x || y != ui.pointer_y)
        {
            int index = row_at(y - body.y);
            if (index >= 0)
                set_current(index);
        }
    }
    ui.pointer_x = x;
    ui.pointer_y = y;
    wl_set_cursor(ui.wl, cursor);
}

static void on_leave(void *data)
{
    hover_send(false);
    if (ui.mode != MODE_SEARCH && chat_hover(-1, -1))
        invalidate_body();
}

static void open_link(const char *token, void *data)
{
    g_autofree char *url = data;
    launch_uri(url, token);
}

static void on_button(void *data, double x, double y, unsigned button, bool pressed)
{
    Rect field = field_rect(), edit = edit_rect(), body = body_rect(), send = send_rect();
    // The send button acts when the button is let go over it, as Windows' buttons do
    if (button == BTN_LEFT && pressed && send_state() != SEND_NONE && inside(&send, x, y))
    {
        ui.send_pressed = true;
        hover_send(true);
        invalidate(&send);
        return;
    }
    if (button == BTN_LEFT && !pressed && ui.send_pressed)
    {
        ui.send_pressed = false;
        invalidate(&send);
        if (inside(&send, x, y))
            press_send();
        return;
    }
    if (button == BTN_LEFT && pressed && inside(&field, x, y))
    {
        int64_t now = now_ms();
        if (now - ui.click_at < DOUBLE_CLICK_MS && fabs(x - ui.click_x) < 4 && fabs(y - ui.click_y) < 4)
            ui.clicks = ui.clicks % 3 + 1;
        else
            ui.clicks = 1;
        ui.click_at = now;
        ui.click_x = x;
        ui.click_y = y;
        entry_click(&ui.entry, x - edit.x - TEXT_INSET, false, ui.clicks);
        ui.selecting = ui.clicks == 1;
        caret_restart();
        return;
    }
    if (button == BTN_LEFT && !pressed)
        ui.selecting = false;
    if (pressed || !inside(&body, x, y) || button != BTN_LEFT)
        return;
    if (ui.mode == MODE_SEARCH)
    {
        int index = row_at(y - body.y);
        if (index < 0)
            return;
        set_current(index);
        run_selected();
        return;
    }
    char *link = NULL;
    switch (chat_hit(x - body.x, y - body.y, &link))
    {
        case CHAT_ALLOW:
            allow();
            break;
        case CHAT_CANCEL:
            answer(false);
            break;
        case CHAT_LINK:
            wl_activation_token(ui.wl, open_link, g_steal_pointer(&link));
            break;
        case CHAT_TOGGLE:
            chat_toggle(x - body.x, y - body.y);
            break;
        case CHAT_NONE:
            break;
    }
    g_free(link);
}

static void on_scroll(void *data, int steps)
{
    if (ui.mode != MODE_SEARCH)
    {
        chat_scroll(steps);
        invalidate_body();
        return;
    }
    int first = CLAMP(ui.first + steps, 0, MAX(0, (int)ui.rows->len - MAX_ROWS));
    if (first == ui.first)
        return;
    ui.first = first;
    invalidate_body();
}

static void forget_layouts(void)
{
    for (guint i = 0; i < ui.rows->len; ++i)
        row_forget_layouts(g_ptr_array_index(ui.rows, i));
    g_clear_object(&ui.message_layout);
    g_clear_object(&ui.placeholder_layout);
    g_clear_object(&ui.hint_layout);
    entry_relayout(&ui.entry);
    chat_relayout();
}

static void on_rescale(void *data)
{
    double scale = wl_scale(ui.wl);
    draw_set_scale(scale);
    frames_set_scale(scale);
    icons_set_scale(scale);
    forget_layouts();
    invalidate(NULL);
}

static gboolean restart(gpointer data)
{
    // KWin restarted or crashed: a fresh Run7 joins the new one
    execl("/proc/self/exe", "run7", "--background", (char *)NULL);
    g_warning("run7 could not restart itself");
    exit(1);
    return G_SOURCE_REMOVE;
}

static void on_lost(void *data)
{
    g_message("the compositor is gone; restarting in a second");
    g_timeout_add(1000, restart, NULL);
}

static const WlHandler wl_handler = {
    .configure = on_configure,
    .frame = on_frame,
    .closed = on_closed,
    .focus = on_focus,
    .key = on_key,
    .motion = on_motion,
    .button = on_button,
    .leave = on_leave,
    .scroll = on_scroll,
    .paste = on_paste,
    .rescale = on_rescale,
    .lost = on_lost,
};

static void on_pictures(void *data)
{
    // Better frames or icons arrived
    invalidate(NULL);
    update_height();
}

// --- The launcher's own API

bool ui_init(void)
{
    ui.wl = wl_new(&wl_handler, NULL);
    if (!ui.wl)
        return false;
    double scale = wl_scale(ui.wl);
    draw_init();
    draw_set_scale(scale);
    frames_init(scale, on_pictures, NULL);
    icons_init(scale, on_pictures, NULL);
    chat_init(on_chat_changed, NULL);
    tools_init(&tools_handler, NULL);
    entry_init(&ui.entry);
    ui.rows = g_ptr_array_new_with_free_func(row_free);
    ui.marked_paths = g_ptr_array_new_with_free_func(g_free);
    ui.current = -1;
    ui.rows_fresh = true;
    ui.damage = cairo_region_create();
    ui.fade_start = -MODE_FADE_MS * 10;
    return true;
}

void ui_show(void)
{
    if (wl_shown(ui.wl))
        return;
    ui.open_started_us = g_get_monotonic_time();
    ui.shown_at = ui.open_started_us / 1000;
    // Which folder Explorer showed: asked before Run7 takes the focus from it
    focus_refresh(focus_changed, NULL);
    chat_use_actions(false);
    bool ai_waiting = ui.ai_ready && (gemini_busy() || chat_asking());
    chat_use_actions(ui.mode == MODE_ACTIONS);
    if (ui.ai_ready && !ai_waiting && ui.hidden_at && ui.shown_at - ui.hidden_at > FORGET_AFTER_MS)
        new_chat();
    // Alt+Space searches, unless Gemini is at work or waits for an answer
    set_mode(ui.action_running ? MODE_ACTIONS : ai_waiting ? MODE_AI : MODE_SEARCH);
    if (ui.mode == MODE_SEARCH)
        search(entry_text(&ui.entry));
    ui.fade_start = -MODE_FADE_MS * 10;  // no fade on showing
    ui.growing = false;
    ui.want_height = target_height();
    ui.width = ui.height = 0;
    wl_show(ui.wl, WIDTH, ui.want_height, TOP_FRACTION);
    caret_restart();
}

void ui_hide(void)
{
    if (!wl_shown(ui.wl))
        return;
    wl_hide(ui.wl);
    reset_session();
}

void ui_toggle(void)
{
    if (wl_shown(ui.wl))
        ui_hide();
    else
        ui_show();
}

bool ui_open_workflow(const char *name)
{
    if (!*name || strlen(name) > 100 || ui.action_running || ui.checking_key ||
        (ui.ai_ready && gemini_busy()) || chat_asking())
        return false;
    g_autofree char *saved = local_workflow_match(name);
    if (!saved)
        return false;
    ui_show();
    g_autofree char *command = g_strconcat("run workflow ", saved, NULL);
    set_mode(MODE_SEARCH);
    entry_set_text(&ui.entry, command);
    search(command);
    caret_restart();
    return true;
}

void ui_preload(void)
{
    if (wl_shown(ui.wl))
        return;
    // The programs, the history and the runners' list are read before the first search
    int64_t started = g_get_monotonic_time();
    search_warm();
    g_debug("preloaded in %.1f ms", (g_get_monotonic_time() - started) / 1000.0);
    malloc_trim(0);
}
