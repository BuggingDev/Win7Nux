// SPDX-License-Identifier: MIT

#include "wl.h"

#include "blur-client.h"
#include "cursor-shape-v1-client.h"
#include "ext-background-effect-v1-client.h"
#include "fractional-scale-v1-client.h"
#include "viewporter-client.h"
#include "wlr-layer-shell-unstable-v1-client.h"
#include "xdg-activation-v1-client.h"
#include "xdg-output-unstable-v1-client.h"

#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <math.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon-compose.h>

#define BUFFERS 3

typedef struct
{
    struct wl_shm_pool *pool;
    struct wl_buffer *buffer;
    cairo_surface_t *surface;
    uint8_t *data;
    size_t capacity;
    int fd;
    int width, height;
    uint64_t frame;  // the frame it holds, 0 for none
    bool busy;
} Buffer;

typedef struct
{
    struct wl_output *output;
    struct zxdg_output_v1 *xdg;
    uint32_t name;
    int scale;
    int mode_height;
    int logical_height;
} Output;

typedef struct
{
    int rank;  // the best text type it offers, -1 for none
} Offer;

typedef struct
{
    Wl *wl;
    WlTokenFunc done;
    void *data;
} TokenRequest;

typedef struct
{
    GSource source;
    Wl *wl;
    gpointer tag;
} WlSource;

struct Wl
{
    const WlHandler *handler;
    void *data;
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_keyboard *keyboard;
    struct wl_pointer *pointer;
    struct zwlr_layer_shell_v1 *layer_shell;
    struct xdg_activation_v1 *activation;
    struct ext_background_effect_manager_v1 *effect_manager;  // the standard blur
    struct org_kde_kwin_blur_manager *blur_manager;           // KWin's own, before it
    struct wp_cursor_shape_manager_v1 *cursor_manager;
    struct wp_cursor_shape_device_v1 *cursor_device;
    struct wp_fractional_scale_manager_v1 *fractional_manager;
    struct wp_viewporter *viewporter;
    struct zxdg_output_manager_v1 *output_manager;
    struct wl_data_device_manager *data_manager;
    struct wl_data_device *data_device;
    GPtrArray *outputs;
    Output *output;  // the one the surface is on
    uint32_t layer_version;
    uint32_t seat_version;

    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    struct wp_fractional_scale_v1 *fractional;
    struct ext_background_effect_surface_v1 *effect;
    struct org_kde_kwin_blur *blur;
    struct wl_callback *frame_callback;
    Buffer buffers[BUFFERS];
    uint64_t frames;  // the last frame committed
    Buffer *drawing;
    int width, height;  // as configured
    int want_width, want_height;
    double top_fraction;
    int top;
    double scale;
    bool integer_scale_known;
    bool shown, configured, activate;

    uint32_t serial;          // of the last key or button press
    uint32_t pointer_serial;  // of the pointer's enter
    WlCursor cursor;
    double pointer_x, pointer_y;
    double scroll_rest;
    int scroll_steps;
    double scroll_value;
    bool scrolled;
    struct xkb_context *xkb;
    struct xkb_keymap *keymap;
    struct xkb_state *state;
    struct xkb_compose_table *compose_table;
    struct xkb_compose_state *compose;
    int repeat_rate, repeat_delay;
    uint32_t repeat_key;
    guint repeat_timer;
    bool focused;

    struct wl_data_offer *selection;
    struct wl_data_offer *dnd_offer;
    struct wl_data_source *source;
    char *copied;
};

static const char *const TextTypes[] = { "text/plain;charset=utf-8", "UTF8_STRING", "text/plain", "TEXT", "STRING" };

// --- Buffers

static void buffer_release(void *data, struct wl_buffer *buffer)
{
    Buffer *b = data;
    b->busy = false;
}

static const struct wl_buffer_listener buffer_listener = { .release = buffer_release };

static void buffer_free(Buffer *b)
{
    g_clear_pointer(&b->surface, cairo_surface_destroy);
    g_clear_pointer(&b->buffer, wl_buffer_destroy);
    g_clear_pointer(&b->pool, wl_shm_pool_destroy);
    if (b->data)
        munmap(b->data, b->capacity);
    if (b->fd >= 0)
        close(b->fd);
    *b = (Buffer) { .fd = -1 };
}

static bool buffer_ensure(Wl *wl, Buffer *b, int width, int height)
{
    if (b->buffer && b->width == width && b->height == height)
        return true;
    int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, width);
    size_t size = (size_t)stride * height;
    g_clear_pointer(&b->surface, cairo_surface_destroy);
    g_clear_pointer(&b->buffer, wl_buffer_destroy);
    if (size > b->capacity)
    {
        // Room to grow into: the height animates
        size_t capacity = size + size / 2;
        if (b->fd < 0)
            b->fd = memfd_create("run7", MFD_CLOEXEC);
        if (b->fd < 0 || ftruncate(b->fd, capacity) < 0)
        {
            buffer_free(b);
            return false;
        }
        if (b->data)
            munmap(b->data, b->capacity);
        b->data = mmap(NULL, capacity, PROT_READ | PROT_WRITE, MAP_SHARED, b->fd, 0);
        if (b->data == MAP_FAILED)
        {
            b->data = NULL;
            buffer_free(b);
            return false;
        }
        if (b->pool)
            wl_shm_pool_resize(b->pool, capacity);
        else
            b->pool = wl_shm_create_pool(wl->shm, b->fd, capacity);
        b->capacity = capacity;
    }
    b->buffer = wl_shm_pool_create_buffer(b->pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
    wl_buffer_add_listener(b->buffer, &buffer_listener, b);
    b->surface = cairo_image_surface_create_for_data(b->data, CAIRO_FORMAT_ARGB32, width, height, stride);
    b->width = width;
    b->height = height;
    b->frame = 0;
    b->busy = false;
    return true;
}

static void pixel_size(Wl *wl, int *width, int *height)
{
    *width = (int)lround(wl->width * wl->scale);
    *height = (int)lround(wl->height * wl->scale);
}

cairo_t *wl_draw_begin(Wl *wl, bool *keeps)
{
    *keeps = false;
    if (!wl->shown || !wl->configured || wl->width <= 0 || wl->height <= 0)
        return NULL;
    int width, height;
    pixel_size(wl, &width, &height);
    Buffer *b = NULL, *last = NULL;
    for (int i = 0; i < BUFFERS; ++i)
    {
        Buffer *slot = &wl->buffers[i];
        if (slot->frame && slot->frame == wl->frames)
            last = slot;
        if (!slot->busy && (!b || slot == last))
            b = slot;
    }
    if (!b || !buffer_ensure(wl, b, width, height))
        return NULL;
    if (b->frame && b->frame == wl->frames)
    {
        *keeps = true;
    }
    else if (last && last != b && last->width == width && last->height == height && last->data)
    {
        // The compositor still reads the last frame: start from a copy of it
        cairo_surface_flush(b->surface);
        memcpy(b->data, last->data, (size_t)cairo_image_surface_get_stride(b->surface) * height);
        cairo_surface_mark_dirty(b->surface);
        *keeps = true;
    }
    wl->drawing = b;
    cairo_t *cr = cairo_create(b->surface);
    cairo_scale(cr, (double)width / wl->width, (double)height / wl->height);
    return cr;
}

static void frame_done(void *data, struct wl_callback *callback, uint32_t time)
{
    Wl *wl = data;
    wl_callback_destroy(callback);
    wl->frame_callback = NULL;
    if (wl->shown && wl->handler->frame)
        wl->handler->frame(wl->data);
}

static const struct wl_callback_listener frame_listener = { .done = frame_done };

static void activate_self(const char *token, void *data)
{
    Wl *wl = data;
    if (token && wl->shown)
        xdg_activation_v1_activate(wl->activation, token, wl->surface);
}

void wl_draw_end(Wl *wl, cairo_t *cr, const cairo_rectangle_int_t *damage)
{
    Buffer *b = wl->drawing;
    cairo_destroy(cr);
    wl->drawing = NULL;
    if (!b)
        return;
    cairo_surface_flush(b->surface);
    b->frame = ++wl->frames;
    b->busy = true;
    wl_surface_attach(wl->surface, b->buffer, 0, 0);
    if (damage)
    {
        double sx = (double)b->width / wl->width, sy = (double)b->height / wl->height;
        int x = (int)floor(damage->x * sx), y = (int)floor(damage->y * sy);
        wl_surface_damage_buffer(wl->surface, x, y, (int)ceil((damage->x + damage->width) * sx) - x,
                                 (int)ceil((damage->y + damage->height) * sy) - y);
    }
    else
    {
        wl_surface_damage_buffer(wl->surface, 0, 0, INT32_MAX, INT32_MAX);
    }
    if (wl->viewport)
        wp_viewport_set_destination(wl->viewport, wl->width, wl->height);
    else
        wl_surface_set_buffer_scale(wl->surface, (int)wl->scale);
    if (!wl->frame_callback)
    {
        wl->frame_callback = wl_surface_frame(wl->surface);
        wl_callback_add_listener(wl->frame_callback, &frame_listener, wl);
    }
    wl_surface_commit(wl->surface);
    if (wl->activate)
    {
        // Mapped now: ask to be the active window, as LayerShellQt does
        wl->activate = false;
        wl_activation_token(wl, activate_self, wl);
    }
}

bool wl_frame_pending(Wl *wl)
{
    return wl->frame_callback != NULL;
}

void wl_request_frame(Wl *wl)
{
    // An animation waits for the screen without a new picture
    if (!wl->shown || !wl->configured || wl->frame_callback)
        return;
    wl->frame_callback = wl_surface_frame(wl->surface);
    wl_callback_add_listener(wl->frame_callback, &frame_listener, wl);
    wl_surface_commit(wl->surface);
    wl_display_flush(wl->display);
}

// --- The layer surface

static int screen_height(Wl *wl)
{
    Output *o = wl->output;
    if (!o && wl->outputs->len > 0)
        o = g_ptr_array_index(wl->outputs, 0);
    if (!o)
        return 1080;
    if (o->logical_height > 0)
        return o->logical_height;
    return o->mode_height > 0 ? o->mode_height / MAX(1, o->scale) : 1080;
}

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *layer, uint32_t serial, uint32_t width, uint32_t height)
{
    Wl *wl = data;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    wl->width = width ? (int)width : wl->want_width;
    wl->height = height ? (int)height : wl->want_height;
    wl->configured = true;
    wl->handler->configure(wl->data, wl->width, wl->height);
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *layer)
{
    Wl *wl = data;
    wl_hide(wl);
    if (wl->handler->closed)
        wl->handler->closed(wl->data);
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    .configure = layer_configure,
    .closed = layer_closed,
};

void wl_show(Wl *wl, int width, int height, double top_fraction)
{
    if (wl->shown)
        return;
    wl->shown = true;
    wl->configured = false;
    wl->activate = wl->activation != NULL;
    wl->want_width = width;
    wl->want_height = height;
    wl->top_fraction = top_fraction;
    wl->top = (int)lround(screen_height(wl) * top_fraction);
    wl->layer = zwlr_layer_shell_v1_get_layer_surface(wl->layer_shell, wl->surface, NULL, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "run7");
    zwlr_layer_surface_v1_add_listener(wl->layer, &layer_listener, wl);
    zwlr_layer_surface_v1_set_size(wl->layer, width, height);
    zwlr_layer_surface_v1_set_anchor(wl->layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP);
    zwlr_layer_surface_v1_set_margin(wl->layer, wl->top, 0, 0, 0);
    zwlr_layer_surface_v1_set_keyboard_interactivity(wl->layer, wl->layer_version >= 4
                                                                    ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND
                                                                    : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
    wl_surface_commit(wl->surface);
    wl_display_flush(wl->display);
}

void wl_stop_repeat(Wl *wl)
{
    g_clear_handle_id(&wl->repeat_timer, g_source_remove);
    wl->repeat_key = 0;
}

void wl_hide(Wl *wl)
{
    if (!wl->shown)
        return;
    wl->shown = false;
    wl->configured = false;
    wl->activate = false;
    wl_stop_repeat(wl);
    g_clear_pointer(&wl->frame_callback, wl_callback_destroy);
    wl_surface_attach(wl->surface, NULL, 0, 0);
    wl_surface_commit(wl->surface);
    g_clear_pointer(&wl->layer, zwlr_layer_surface_v1_destroy);
    // A hidden launcher keeps no pictures
    for (int i = 0; i < BUFFERS; ++i)
        buffer_free(&wl->buffers[i]);
    wl->frames = 0;
    wl_display_flush(wl->display);
}

void wl_resize(Wl *wl, int width, int height)
{
    wl->want_width = width;
    wl->want_height = height;
    if (!wl->layer)
        return;
    zwlr_layer_surface_v1_set_size(wl->layer, width, height);
    wl_surface_commit(wl->surface);
}

bool wl_shown(Wl *wl)
{
    return wl->shown;
}

bool wl_configured(Wl *wl)
{
    return wl->shown && wl->configured;
}

bool wl_focused(Wl *wl)
{
    return wl->focused;
}

double wl_scale(Wl *wl)
{
    return wl->scale;
}

void wl_set_blur(Wl *wl, const cairo_rectangle_int_t *rects, int count)
{
    if (!wl->effect_manager && !wl->blur_manager)
        return;
    struct wl_region *region = wl_compositor_create_region(wl->compositor);
    for (int i = 0; i < count; ++i)
        wl_region_add(region, rects[i].x, rects[i].y, rects[i].width, rects[i].height);
    // Both apply with the next commit of the surface
    if (wl->effect_manager)
    {
        if (!wl->effect)
            wl->effect = ext_background_effect_manager_v1_get_background_effect(wl->effect_manager, wl->surface);
        ext_background_effect_surface_v1_set_blur_region(wl->effect, region);
    }
    else
    {
        // A new blur object for each region, as KWindowSystem does
        if (wl->blur)
            org_kde_kwin_blur_release(wl->blur);
        wl->blur = org_kde_kwin_blur_manager_create(wl->blur_manager, wl->surface);
        org_kde_kwin_blur_set_region(wl->blur, region);
        org_kde_kwin_blur_commit(wl->blur);
    }
    wl_region_destroy(region);
}

void wl_set_opaque(Wl *wl, const cairo_rectangle_int_t *rect)
{
    struct wl_region *region = NULL;
    if (rect)
    {
        region = wl_compositor_create_region(wl->compositor);
        wl_region_add(region, rect->x, rect->y, rect->width, rect->height);
    }
    wl_surface_set_opaque_region(wl->surface, region);
    if (region)
        wl_region_destroy(region);
}

static void set_scale(Wl *wl, double scale)
{
    if (scale <= 0 || fabs(scale - wl->scale) < 0.001)
        return;
    wl->scale = scale;
    if (wl->handler->rescale)
        wl->handler->rescale(wl->data);
}

static void surface_enter(void *data, struct wl_surface *surface, struct wl_output *output)
{
    Wl *wl = data;
    for (guint i = 0; i < wl->outputs->len; ++i)
    {
        Output *o = g_ptr_array_index(wl->outputs, i);
        if (o->output == output)
            wl->output = o;
    }
    if (!wl->output)
        return;
    if (!wl->fractional && !wl->integer_scale_known)
        set_scale(wl, wl->output->scale);
    // The compositor chose another screen than the one guessed
    int top = (int)lround(screen_height(wl) * wl->top_fraction);
    if (wl->layer && top != wl->top)
    {
        wl->top = top;
        zwlr_layer_surface_v1_set_margin(wl->layer, top, 0, 0, 0);
        wl_surface_commit(wl->surface);
    }
}

static void surface_leave(void *data, struct wl_surface *surface, struct wl_output *output)
{
}

static void surface_preferred_scale(void *data, struct wl_surface *surface, int32_t factor)
{
    Wl *wl = data;
    wl->integer_scale_known = true;
    if (!wl->fractional)
        set_scale(wl, factor);
}

static void surface_preferred_transform(void *data, struct wl_surface *surface, uint32_t transform)
{
}

static const struct wl_surface_listener surface_listener = {
    .enter = surface_enter,
    .leave = surface_leave,
    .preferred_buffer_scale = surface_preferred_scale,
    .preferred_buffer_transform = surface_preferred_transform,
};

static void fractional_preferred(void *data, struct wp_fractional_scale_v1 *fractional, uint32_t scale)
{
    set_scale(data, scale / 120.0);
}

static const struct wp_fractional_scale_v1_listener fractional_listener = { .preferred_scale = fractional_preferred };

// --- Keyboard

static unsigned modifiers(Wl *wl)
{
    unsigned mods = 0;
    if (xkb_state_mod_name_is_active(wl->state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0)
        mods |= MOD_SHIFT;
    if (xkb_state_mod_name_is_active(wl->state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
        mods |= MOD_CTRL;
    if (xkb_state_mod_name_is_active(wl->state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0)
        mods |= MOD_ALT;
    if (xkb_state_mod_name_is_active(wl->state, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0)
        mods |= MOD_SUPER;
    return mods;
}

static void key_press(Wl *wl, uint32_t code)
{
    xkb_keysym_t sym = xkb_state_key_get_one_sym(wl->state, code);
    char text[64] = "";
    if (wl->compose && sym != XKB_KEY_NoSymbol && xkb_compose_state_feed(wl->compose, sym) == XKB_COMPOSE_FEED_ACCEPTED)
    {
        switch (xkb_compose_state_get_status(wl->compose))
        {
            case XKB_COMPOSE_COMPOSING:
                return;  // a dead key waits for the next one
            case XKB_COMPOSE_COMPOSED:
                xkb_compose_state_get_utf8(wl->compose, text, sizeof text);
                sym = xkb_compose_state_get_one_sym(wl->compose);
                xkb_compose_state_reset(wl->compose);
                break;
            case XKB_COMPOSE_CANCELLED:
                xkb_compose_state_reset(wl->compose);
                return;
            case XKB_COMPOSE_NOTHING:
                break;
        }
    }
    if (!text[0])
        xkb_state_key_get_utf8(wl->state, code, text, sizeof text);
    wl->handler->key(wl->data, sym, text, modifiers(wl));
}

static gboolean repeat_tick(gpointer data)
{
    Wl *wl = data;
    key_press(wl, wl->repeat_key);
    return G_SOURCE_CONTINUE;
}

static gboolean repeat_start(gpointer data)
{
    Wl *wl = data;
    wl->repeat_timer = 0;
    uint32_t code = wl->repeat_key;
    key_press(wl, code);
    if (code && wl->repeat_key == code && !wl->repeat_timer)
        wl->repeat_timer = g_timeout_add(MAX(1, 1000 / wl->repeat_rate), repeat_tick, wl);
    return G_SOURCE_REMOVE;
}

static void keyboard_keymap(void *data, struct wl_keyboard *keyboard, uint32_t format, int32_t fd, uint32_t size)
{
    Wl *wl = data;
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1)
    {
        close(fd);
        return;
    }
    char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED)
        return;
    struct xkb_keymap *keymap = xkb_keymap_new_from_string(wl->xkb, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(map, size);
    if (!keymap)
        return;
    xkb_state_unref(wl->state);
    xkb_keymap_unref(wl->keymap);
    wl->keymap = keymap;
    wl->state = xkb_state_new(keymap);
}

static void keyboard_enter(void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface,
                           struct wl_array *keys)
{
    Wl *wl = data;
    wl->focused = true;
    wl->serial = serial;
    if (wl->handler->focus)
        wl->handler->focus(wl->data, true);
}

static void keyboard_leave(void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface)
{
    Wl *wl = data;
    wl->focused = false;
    wl_stop_repeat(wl);
    if (wl->compose)
        xkb_compose_state_reset(wl->compose);
    if (wl->handler->focus)
        wl->handler->focus(wl->data, false);
}

static void keyboard_key(void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
{
    Wl *wl = data;
    if (!wl->state)
        return;
    uint32_t code = key + 8;
    if (state != WL_KEYBOARD_KEY_STATE_PRESSED)
    {
        if (code == wl->repeat_key)
            wl_stop_repeat(wl);
        return;
    }
    wl->serial = serial;
    wl_stop_repeat(wl);
    if (wl->repeat_rate > 0 && xkb_keymap_key_repeats(wl->keymap, code))
    {
        wl->repeat_key = code;
        wl->repeat_timer = g_timeout_add(wl->repeat_delay, repeat_start, wl);
    }
    key_press(wl, code);
}

static void keyboard_modifiers(void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t depressed, uint32_t latched,
                               uint32_t locked, uint32_t group)
{
    Wl *wl = data;
    if (wl->state)
        xkb_state_update_mask(wl->state, depressed, latched, locked, 0, 0, group);
}

static void keyboard_repeat(void *data, struct wl_keyboard *keyboard, int32_t rate, int32_t delay)
{
    Wl *wl = data;
    wl->repeat_rate = rate;
    wl->repeat_delay = delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat,
};

// --- Pointer

static void apply_cursor(Wl *wl)
{
    if (!wl->cursor_device || !wl->pointer_serial)
        return;
    uint32_t shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
    if (wl->cursor == CURSOR_TEXT)
        shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
    else if (wl->cursor == CURSOR_POINTER)
        shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
    wp_cursor_shape_device_v1_set_shape(wl->cursor_device, wl->pointer_serial, shape);
}

void wl_set_cursor(Wl *wl, WlCursor cursor)
{
    if (cursor == wl->cursor)
        return;
    wl->cursor = cursor;
    apply_cursor(wl);
}

static void pointer_enter(void *data, struct wl_pointer *pointer, uint32_t serial, struct wl_surface *surface, wl_fixed_t x,
                          wl_fixed_t y)
{
    Wl *wl = data;
    wl->pointer_serial = serial;
    wl->pointer_x = wl_fixed_to_double(x);
    wl->pointer_y = wl_fixed_to_double(y);
    apply_cursor(wl);
    if (wl->handler->motion)
        wl->handler->motion(wl->data, wl->pointer_x, wl->pointer_y);
}

static void pointer_leave(void *data, struct wl_pointer *pointer, uint32_t serial, struct wl_surface *surface)
{
    Wl *wl = data;
    wl->pointer_serial = 0;
    if (wl->handler->leave)
        wl->handler->leave(wl->data);
}

static void pointer_motion(void *data, struct wl_pointer *pointer, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
    Wl *wl = data;
    wl->pointer_x = wl_fixed_to_double(x);
    wl->pointer_y = wl_fixed_to_double(y);
    if (wl->handler->motion)
        wl->handler->motion(wl->data, wl->pointer_x, wl->pointer_y);
}

static void pointer_button(void *data, struct wl_pointer *pointer, uint32_t serial, uint32_t time, uint32_t button, uint32_t state)
{
    Wl *wl = data;
    bool pressed = state == WL_POINTER_BUTTON_STATE_PRESSED;
    if (pressed)
        wl->serial = serial;
    if (wl->handler->button)
        wl->handler->button(wl->data, wl->pointer_x, wl->pointer_y, button, pressed);
}

static void deliver_scroll(Wl *wl)
{
    int steps = wl->scroll_steps;
    if (steps == 0)
    {
        // A touchpad: about 15 units make a wheel step
        wl->scroll_rest += wl->scroll_value;
        steps = (int)(wl->scroll_rest / 15.0);
        wl->scroll_rest -= steps * 15.0;
    }
    else
    {
        wl->scroll_rest = 0;
    }
    wl->scroll_steps = 0;
    wl->scroll_value = 0;
    wl->scrolled = false;
    if (steps && wl->handler->scroll)
        wl->handler->scroll(wl->data, steps);
}

static void pointer_axis(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis, wl_fixed_t value)
{
    Wl *wl = data;
    if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL)
        return;
    wl->scroll_value += wl_fixed_to_double(value);
    wl->scrolled = true;
    if (wl->seat_version < 5)
        deliver_scroll(wl);
}

static void pointer_frame(void *data, struct wl_pointer *pointer)
{
    Wl *wl = data;
    if (wl->scrolled)
        deliver_scroll(wl);
}

static void pointer_axis_source(void *data, struct wl_pointer *pointer, uint32_t source)
{
}

static void pointer_axis_stop(void *data, struct wl_pointer *pointer, uint32_t time, uint32_t axis)
{
}

static void pointer_axis_discrete(void *data, struct wl_pointer *pointer, uint32_t axis, int32_t discrete)
{
    Wl *wl = data;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL)
        wl->scroll_steps += discrete;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
    .frame = pointer_frame,
    .axis_source = pointer_axis_source,
    .axis_stop = pointer_axis_stop,
    .axis_discrete = pointer_axis_discrete,
};

// --- Seat

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
{
    Wl *wl = data;
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !wl->keyboard)
    {
        wl->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(wl->keyboard, &keyboard_listener, wl);
    }
    else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && wl->keyboard)
    {
        g_clear_pointer(&wl->keyboard, wl_keyboard_destroy);
    }
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !wl->pointer)
    {
        wl->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(wl->pointer, &pointer_listener, wl);
        if (wl->cursor_manager)
            wl->cursor_device = wp_cursor_shape_manager_v1_get_pointer(wl->cursor_manager, wl->pointer);
    }
    else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && wl->pointer)
    {
        g_clear_pointer(&wl->cursor_device, wp_cursor_shape_device_v1_destroy);
        g_clear_pointer(&wl->pointer, wl_pointer_destroy);
    }
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name = seat_name,
};

// --- Outputs

static void output_geometry(void *data, struct wl_output *output, int32_t x, int32_t y, int32_t width, int32_t height,
                            int32_t subpixel, const char *make, const char *model, int32_t transform)
{
}

static void output_mode(void *data, struct wl_output *output, uint32_t flags, int32_t width, int32_t height, int32_t refresh)
{
    Output *o = data;
    if (flags & WL_OUTPUT_MODE_CURRENT)
        o->mode_height = height;
}

static void output_done(void *data, struct wl_output *output)
{
}

static void output_scale(void *data, struct wl_output *output, int32_t factor)
{
    Output *o = data;
    o->scale = factor;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
};

static void xdg_output_position(void *data, struct zxdg_output_v1 *xdg, int32_t x, int32_t y)
{
}

static void xdg_output_size(void *data, struct zxdg_output_v1 *xdg, int32_t width, int32_t height)
{
    Output *o = data;
    o->logical_height = height;
}

static void xdg_output_done(void *data, struct zxdg_output_v1 *xdg)
{
}

static void xdg_output_name(void *data, struct zxdg_output_v1 *xdg, const char *name)
{
}

static void xdg_output_description(void *data, struct zxdg_output_v1 *xdg, const char *description)
{
}

static const struct zxdg_output_v1_listener xdg_output_listener = {
    .logical_position = xdg_output_position,
    .logical_size = xdg_output_size,
    .done = xdg_output_done,
    .name = xdg_output_name,
    .description = xdg_output_description,
};

static void output_watch(Wl *wl, Output *o)
{
    if (!wl->output_manager || o->xdg)
        return;
    o->xdg = zxdg_output_manager_v1_get_xdg_output(wl->output_manager, o->output);
    zxdg_output_v1_add_listener(o->xdg, &xdg_output_listener, o);
}

static void output_free(Output *o)
{
    g_clear_pointer(&o->xdg, zxdg_output_v1_destroy);
    g_clear_pointer(&o->output, wl_output_destroy);
    g_free(o);
}

// --- Clipboard

static void offer_offer(void *data, struct wl_data_offer *offer, const char *mime)
{
    Offer *o = data;
    for (int i = 0; i < (int)G_N_ELEMENTS(TextTypes); ++i)
    {
        if (strcmp(mime, TextTypes[i]) == 0 && (o->rank < 0 || i < o->rank))
            o->rank = i;
    }
}

static void offer_source_actions(void *data, struct wl_data_offer *offer, uint32_t actions)
{
}

static void offer_action(void *data, struct wl_data_offer *offer, uint32_t action)
{
}

static const struct wl_data_offer_listener offer_listener = {
    .offer = offer_offer,
    .source_actions = offer_source_actions,
    .action = offer_action,
};

static void offer_free(struct wl_data_offer *offer)
{
    if (!offer)
        return;
    g_free(wl_data_offer_get_user_data(offer));
    wl_data_offer_destroy(offer);
}

static void device_data_offer(void *data, struct wl_data_device *device, struct wl_data_offer *offer)
{
    Offer *o = g_new0(Offer, 1);
    o->rank = -1;
    wl_data_offer_add_listener(offer, &offer_listener, o);
}

static void device_enter(void *data, struct wl_data_device *device, uint32_t serial, struct wl_surface *surface, wl_fixed_t x,
                         wl_fixed_t y, struct wl_data_offer *offer)
{
    Wl *wl = data;
    offer_free(wl->dnd_offer);
    wl->dnd_offer = offer;  // dropping is not taken, the offer only waits to be freed
}

static void device_leave(void *data, struct wl_data_device *device)
{
    Wl *wl = data;
    offer_free(wl->dnd_offer);
    wl->dnd_offer = NULL;
}

static void device_motion(void *data, struct wl_data_device *device, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
}

static void device_drop(void *data, struct wl_data_device *device)
{
    device_leave(data, device);
}

static void device_selection(void *data, struct wl_data_device *device, struct wl_data_offer *offer)
{
    Wl *wl = data;
    if (wl->selection != offer)
        offer_free(wl->selection);
    wl->selection = offer;
}

static const struct wl_data_device_listener device_listener = {
    .data_offer = device_data_offer,
    .enter = device_enter,
    .leave = device_leave,
    .motion = device_motion,
    .drop = device_drop,
    .selection = device_selection,
};

typedef struct
{
    WlClipboardFunc done;
    void *data;
    GString *text;
    int fd;
    guint timeout, source;
} PasteRead;

static void paste_finish(PasteRead *p, bool valid)
{
    g_clear_handle_id(&p->source, g_source_remove);
    g_clear_handle_id(&p->timeout, g_source_remove);
    close(p->fd);
    p->done(p->data, valid ? p->text->str : NULL);
    g_string_free(p->text, TRUE);
    g_free(p);
}

static gboolean paste_timeout(gpointer data)
{
    PasteRead *p = data;
    p->timeout = 0;
    paste_finish(p, false);
    return G_SOURCE_REMOVE;
}

static gboolean paste_read(gint fd, GIOCondition condition, gpointer data)
{
    PasteRead *p = data;
    char chunk[4096];
    ssize_t n = read(fd, chunk, sizeof chunk);
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
        return G_SOURCE_CONTINUE;
    if (n > 0)
    {
        if (p->text->len + n <= (1 << 20))
        {
            g_string_append_len(p->text, chunk, n);
            return G_SOURCE_CONTINUE;
        }
    }
    p->source = 0;
    paste_finish(p, n == 0 && g_utf8_validate(p->text->str, p->text->len, NULL));
    return G_SOURCE_REMOVE;
}

void wl_read_clipboard(Wl *wl, WlClipboardFunc done, void *data)
{
    if (wl->source && wl->copied)
    {
        done(data, wl->copied);
        return;
    }
    Offer *o = wl->selection ? wl_data_offer_get_user_data(wl->selection) : NULL;
    int fds[2];
    if (!o || o->rank < 0 || pipe2(fds, O_CLOEXEC) < 0)
    {
        done(data, NULL);
        return;
    }
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    wl_data_offer_receive(wl->selection, TextTypes[o->rank], fds[1]);
    close(fds[1]);
    wl_display_flush(wl->display);
    PasteRead *p = g_new0(PasteRead, 1);
    p->done = done;
    p->data = data;
    p->fd = fds[0];
    p->text = g_string_new(NULL);
    p->source = g_unix_fd_add(fds[0], G_IO_IN | G_IO_HUP | G_IO_ERR, paste_read, p);
    p->timeout = g_timeout_add_seconds(4, paste_timeout, p);
}

static void paste_to_entry(void *data, const char *text)
{
    Wl *wl = data;
    if (text && wl->handler->paste)
        wl->handler->paste(wl->data, text);
}

void wl_paste(Wl *wl)
{
    wl_read_clipboard(wl, paste_to_entry, wl);
}

static void source_target(void *data, struct wl_data_source *source, const char *mime)
{
}

static void source_send(void *data, struct wl_data_source *source, const char *mime, int32_t fd)
{
    Wl *wl = data;
    const char *text = wl->copied ? wl->copied : "";
    size_t left = strlen(text);
    int flags = fcntl(fd, F_GETFL);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    while (left > 0)
    {
        ssize_t n = write(fd, text, left);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        text += n;
        left -= (size_t)n;
    }
    close(fd);
}

static void source_cancelled(void *data, struct wl_data_source *source)
{
    Wl *wl = data;
    if (wl->source == source)
    {
        wl->source = NULL;
        g_clear_pointer(&wl->copied, g_free);
    }
    wl_data_source_destroy(source);
}

static void source_dnd_performed(void *data, struct wl_data_source *source)
{
}

static void source_dnd_finished(void *data, struct wl_data_source *source)
{
}

static void source_action(void *data, struct wl_data_source *source, uint32_t action)
{
}

static const struct wl_data_source_listener source_listener = {
    .target = source_target,
    .send = source_send,
    .cancelled = source_cancelled,
    .dnd_drop_performed = source_dnd_performed,
    .dnd_finished = source_dnd_finished,
    .action = source_action,
};

void wl_copy(Wl *wl, const char *text)
{
    if (!wl->data_device || !text)
        return;
    g_clear_pointer(&wl->source, wl_data_source_destroy);
    g_free(wl->copied);
    wl->copied = g_strdup(text);
    wl->source = wl_data_device_manager_create_data_source(wl->data_manager);
    wl_data_source_add_listener(wl->source, &source_listener, wl);
    for (size_t i = 0; i < G_N_ELEMENTS(TextTypes); ++i)
        wl_data_source_offer(wl->source, TextTypes[i]);
    wl_data_device_set_selection(wl->data_device, wl->source, wl->serial);
    wl_display_flush(wl->display);
}

// --- Activation

static void token_done(void *data, struct xdg_activation_token_v1 *token, const char *name)
{
    TokenRequest *request = data;
    xdg_activation_token_v1_destroy(token);
    request->done(name, request->data);
    g_free(request);
}

static const struct xdg_activation_token_v1_listener token_listener = { .done = token_done };

void wl_activation_token(Wl *wl, WlTokenFunc done, void *data)
{
    if (!wl->activation)
    {
        done(NULL, data);
        return;
    }
    TokenRequest *request = g_new0(TokenRequest, 1);
    request->wl = wl;
    request->done = done;
    request->data = data;
    struct xdg_activation_token_v1 *token = xdg_activation_v1_get_activation_token(wl->activation);
    xdg_activation_token_v1_add_listener(token, &token_listener, request);
    if (wl->seat && wl->serial)
        xdg_activation_token_v1_set_serial(token, wl->serial, wl->seat);
    if (wl->shown)
        xdg_activation_token_v1_set_surface(token, wl->surface);
    xdg_activation_token_v1_commit(token);
    wl_display_flush(wl->display);
}

// --- Registry and the main loop

static void registry_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    Wl *wl = data;
#define BIND(type, max) wl_registry_bind(registry, name, &type##_interface, MIN(version, (uint32_t)(max)))
    if (strcmp(interface, wl_compositor_interface.name) == 0)
    {
        wl->compositor = BIND(wl_compositor, 6);
    }
    else if (strcmp(interface, wl_shm_interface.name) == 0)
    {
        wl->shm = BIND(wl_shm, 1);
    }
    else if (strcmp(interface, wl_seat_interface.name) == 0 && !wl->seat)
    {
        wl->seat_version = MIN(version, 5u);
        wl->seat = BIND(wl_seat, 5);
        wl_seat_add_listener(wl->seat, &seat_listener, wl);
    }
    else if (strcmp(interface, wl_output_interface.name) == 0)
    {
        Output *o = g_new0(Output, 1);
        o->name = name;
        o->scale = 1;
        o->output = BIND(wl_output, 2);
        wl_output_add_listener(o->output, &output_listener, o);
        g_ptr_array_add(wl->outputs, o);
        output_watch(wl, o);
    }
    else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0)
    {
        wl->layer_version = MIN(version, 4u);
        wl->layer_shell = BIND(zwlr_layer_shell_v1, 4);
    }
    else if (strcmp(interface, xdg_activation_v1_interface.name) == 0)
    {
        wl->activation = BIND(xdg_activation_v1, 1);
    }
    else if (strcmp(interface, ext_background_effect_manager_v1_interface.name) == 0)
    {
        wl->effect_manager = BIND(ext_background_effect_manager_v1, 1);
    }
    else if (strcmp(interface, org_kde_kwin_blur_manager_interface.name) == 0)
    {
        wl->blur_manager = BIND(org_kde_kwin_blur_manager, 1);
    }
    else if (strcmp(interface, wp_cursor_shape_manager_v1_interface.name) == 0)
    {
        wl->cursor_manager = BIND(wp_cursor_shape_manager_v1, 1);
    }
    else if (strcmp(interface, wp_fractional_scale_manager_v1_interface.name) == 0)
    {
        wl->fractional_manager = BIND(wp_fractional_scale_manager_v1, 1);
    }
    else if (strcmp(interface, wp_viewporter_interface.name) == 0)
    {
        wl->viewporter = BIND(wp_viewporter, 1);
    }
    else if (strcmp(interface, zxdg_output_manager_v1_interface.name) == 0)
    {
        wl->output_manager = BIND(zxdg_output_manager_v1, 3);
        for (guint i = 0; i < wl->outputs->len; ++i)
            output_watch(wl, g_ptr_array_index(wl->outputs, i));
    }
    else if (strcmp(interface, wl_data_device_manager_interface.name) == 0)
    {
        wl->data_manager = BIND(wl_data_device_manager, 3);
    }
#undef BIND
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t name)
{
    Wl *wl = data;
    for (guint i = 0; i < wl->outputs->len; ++i)
    {
        Output *o = g_ptr_array_index(wl->outputs, i);
        if (o->name != name)
            continue;
        if (wl->output == o)
            wl->output = NULL;
        g_ptr_array_remove_index(wl->outputs, i);
        output_free(o);
        return;
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

static gboolean source_prepare(GSource *base, gint *timeout)
{
    Wl *wl = ((WlSource *)base)->wl;
    *timeout = -1;
    if (wl_display_prepare_read(wl->display) != 0)
        return TRUE;  // events wait in the queue
    wl_display_cancel_read(wl->display);
    wl_display_flush(wl->display);
    return FALSE;
}

static gboolean source_check(GSource *base)
{
    WlSource *source = (WlSource *)base;
    return g_source_query_unix_fd(base, source->tag) != 0;
}

static gboolean source_dispatch(GSource *base, GSourceFunc callback, gpointer data)
{
    WlSource *source = (WlSource *)base;
    Wl *wl = source->wl;
    GIOCondition revents = g_source_query_unix_fd(base, source->tag);
    int result = (revents & G_IO_IN) ? wl_display_dispatch(wl->display) : wl_display_dispatch_pending(wl->display);
    if (result < 0 || (revents & (G_IO_ERR | G_IO_HUP) && !(revents & G_IO_IN)))
    {
        g_warning("the Wayland connection is lost");
        if (wl->handler->lost)
            wl->handler->lost(wl->data);
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static GSourceFuncs source_funcs = {
    .prepare = source_prepare,
    .check = source_check,
    .dispatch = source_dispatch,
};

Wl *wl_new(const WlHandler *handler, void *data)
{
    struct wl_display *display = wl_display_connect(NULL);
    if (!display)
        return NULL;
    Wl *wl = g_new0(Wl, 1);
    wl->handler = handler;
    wl->data = data;
    wl->display = display;
    wl->outputs = g_ptr_array_new();
    wl->scale = 1;
    wl->repeat_rate = 25;
    wl->repeat_delay = 600;
    for (int i = 0; i < BUFFERS; ++i)
        wl->buffers[i].fd = -1;

    wl->xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    const char *locale = g_getenv("LC_ALL");
    if (!locale || !*locale)
        locale = g_getenv("LC_CTYPE");
    if (!locale || !*locale)
        locale = g_getenv("LANG");
    if (!locale || !*locale)
        locale = "C";
    wl->compose_table = xkb_compose_table_new_from_locale(wl->xkb, locale, XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (wl->compose_table)
        wl->compose = xkb_compose_state_new(wl->compose_table, XKB_COMPOSE_STATE_NO_FLAGS);

    wl->registry = wl_display_get_registry(display);
    wl_registry_add_listener(wl->registry, &registry_listener, wl);
    wl_display_roundtrip(display);  // the globals
    wl_display_roundtrip(display);  // what they tell: seat capabilities, screens
    if (!wl->compositor || !wl->shm || !wl->layer_shell)
    {
        g_warning("the compositor has no %s", !wl->layer_shell ? "layer-shell protocol" : "shared memory buffers");
        wl_display_disconnect(display);
        return NULL;  // a launcher at exit: the rest is not freed
    }
    if (wl->seat && wl->data_manager)
    {
        wl->data_device = wl_data_device_manager_get_data_device(wl->data_manager, wl->seat);
        wl_data_device_add_listener(wl->data_device, &device_listener, wl);
    }
    if (wl->pointer && wl->cursor_manager && !wl->cursor_device)
        wl->cursor_device = wp_cursor_shape_manager_v1_get_pointer(wl->cursor_manager, wl->pointer);

    wl->surface = wl_compositor_create_surface(wl->compositor);
    wl_surface_add_listener(wl->surface, &surface_listener, wl);
    if (wl->fractional_manager && wl->viewporter)
    {
        wl->fractional = wp_fractional_scale_manager_v1_get_fractional_scale(wl->fractional_manager, wl->surface);
        wp_fractional_scale_v1_add_listener(wl->fractional, &fractional_listener, wl);
        wl->viewport = wp_viewporter_get_viewport(wl->viewporter, wl->surface);
    }
    // The first guess at the scale: the first screen's
    if (!wl->fractional && wl->outputs->len > 0)
        wl->scale = MAX(1, ((Output *)g_ptr_array_index(wl->outputs, 0))->scale);

    GSource *source = g_source_new(&source_funcs, sizeof(WlSource));
    ((WlSource *)source)->wl = wl;
    ((WlSource *)source)->tag = g_source_add_unix_fd(source, wl_display_get_fd(display), G_IO_IN | G_IO_ERR | G_IO_HUP);
    g_source_set_priority(source, G_PRIORITY_DEFAULT);
    g_source_attach(source, NULL);
    g_source_unref(source);
    return wl;
}
