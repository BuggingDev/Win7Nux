// SPDX-License-Identifier: MIT

#include "focus.h"

#include <gio/gio.h>

#define EXPLORER_NAME "io.github.actuallyaridan.LinuxExplorer"
#define EXPLORER_PATH "/io/github/actuallyaridan/LinuxExplorer"
#define ANSWER_TIMEOUT_MS 400  // Explorer answers in a few; a hung one must not hold Run7 up
#define MAX_SELECTED 200

static struct
{
    char *folder;
    char **selected;
    uint64_t generation;  // a late answer to an older question is dropped
    void (*changed)(void *data);
    void *data;
} focus;

static const char *const Nothing[] = { NULL };

static void forget(void)
{
    g_clear_pointer(&focus.folder, g_free);
    g_clear_pointer(&focus.selected, g_strfreev);
}

static void answered(GObject *source, GAsyncResult *result, gpointer data)
{
    uint64_t generation = (uint64_t)(guintptr)data;
    g_autoptr(GError) error = NULL;
    g_autoptr(GVariant) reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    if (generation != focus.generation)
        return;
    if (!reply)
    {
        // No Explorer running, or one without the method: nothing to act on
        g_debug("no folder from Explorer: %s", error->message);
        return;
    }
    g_autoptr(GVariant) answer = g_variant_get_child_value(reply, 0);
    const char *folder = NULL;
    if (!g_variant_lookup(answer, "folder", "&s", &folder) || !g_path_is_absolute(folder) || !g_utf8_validate(folder, -1, NULL))
        return;
    // One spelling for each path, so a folder ends without a slash and its
    // items compare with it
    focus.folder = g_canonicalize_filename(folder, NULL);
    GPtrArray *selected = g_ptr_array_new();
    g_autoptr(GVariant) list = g_variant_lookup_value(answer, "selected", G_VARIANT_TYPE_STRING_ARRAY);
    for (gsize i = 0; list && i < g_variant_n_children(list) && selected->len < MAX_SELECTED; ++i)
    {
        const char *path = NULL;
        g_variant_get_child(list, i, "&s", &path);
        if (g_path_is_absolute(path) && g_utf8_validate(path, -1, NULL))
            g_ptr_array_add(selected, g_canonicalize_filename(path, NULL));
    }
    g_ptr_array_add(selected, NULL);
    focus.selected = (char **)g_ptr_array_free(selected, FALSE);
    g_debug("Explorer shows %s, %u selected", focus.folder, g_strv_length(focus.selected));
    if (focus.changed)
        focus.changed(focus.data);
}

void focus_refresh(void (*changed)(void *data), void *data)
{
    forget();
    focus.changed = changed;
    focus.data = data;
    uint64_t generation = ++focus.generation;
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus)
        return;
    // Only an Explorer already running: asking must not start one
    g_dbus_connection_call(bus, EXPLORER_NAME, EXPLORER_PATH, EXPLORER_NAME, "ActiveFolder", NULL, G_VARIANT_TYPE("(a{sv})"),
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, ANSWER_TIMEOUT_MS, NULL, answered, (gpointer)(guintptr)generation);
    g_object_unref(bus);
    if (changed)
        changed(data);  // what was shown for the last folder goes
}

const char *focus_folder(void)
{
    return focus.folder;
}

const char *const *focus_selected(void)
{
    return focus.selected ? (const char *const *)focus.selected : Nothing;
}
