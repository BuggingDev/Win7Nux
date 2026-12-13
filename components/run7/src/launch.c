// SPDX-License-Identifier: MIT

#include "launch.h"

#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>
#include <string.h>

// systemd's escaping for unit names
static char *unit_escape(const char *name)
{
    GString *out = g_string_new(NULL);
    for (const char *p = name; *p; ++p)
    {
        if (g_ascii_isalnum(*p) || *p == '_' || *p == '.' || *p == ':')
            g_string_append_c(out, *p);
        else
            g_string_append_printf(out, "\\x%02x", (unsigned char)*p);
    }
    return g_string_free(out, FALSE);
}

// app-run7-<id>-<pid>.scope, as systemd's naming for desktop programs asks
static void move_to_scope(GPid pid, const char *id)
{
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus || pid <= 0)
    {
        g_clear_object(&bus);
        return;
    }
    g_autofree char *escaped = unit_escape(id);
    g_autofree char *unit = g_strdup_printf("app-run7-%s-%d.scope", escaped, (int)pid);
    GVariantBuilder properties;
    g_variant_builder_init(&properties, G_VARIANT_TYPE("a(sv)"));
    g_variant_builder_add(&properties, "(sv)", "PIDs", g_variant_new_fixed_array(G_VARIANT_TYPE_UINT32, &(guint32) { (guint32)pid }, 1, sizeof(guint32)));
    g_variant_builder_add(&properties, "(sv)", "Slice", g_variant_new_string("app.slice"));
    g_variant_builder_add(&properties, "(sv)", "CollectMode", g_variant_new_string("inactive-or-failed"));
    g_dbus_connection_call(bus, "org.freedesktop.systemd1", "/org/freedesktop/systemd1", "org.freedesktop.systemd1.Manager",
                           "StartTransientUnit", g_variant_new("(ssa(sv)a(sa(sv)))", unit, "fail", &properties, NULL), NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, NULL, NULL, NULL);
    g_object_unref(bus);
}

static void launched(GDesktopAppInfo *info, GPid pid, gpointer data)
{
    move_to_scope(pid, g_app_info_get_id(G_APP_INFO(info)) ? g_app_info_get_id(G_APP_INFO(info)) : "app");
}

bool launch_desktop(const char *path, const char *token)
{
    return launch_desktop_uris(path, NULL, token);
}

bool launch_desktop_uris(const char *path, const char *const *uris, const char *token)
{
    g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new_from_filename(path);
    if (!info)
        return false;
    g_autoptr(GAppLaunchContext) context = g_app_launch_context_new();
    if (token)
        g_app_launch_context_setenv(context, "XDG_ACTIVATION_TOKEN", token);
    GList *list = NULL;
    for (const char *const *u = uris; u && *u; ++u)
        list = g_list_prepend(list, (gpointer)*u);
    list = g_list_reverse(list);
    g_autoptr(GError) error = NULL;
    bool ok = g_desktop_app_info_launch_uris_as_manager(info, list, context, G_SPAWN_SEARCH_PATH, NULL, NULL, launched, NULL, &error);
    g_list_free(list);
    if (!ok)
        g_warning("cannot start %s: %s", path, error->message);
    return ok;
}

static bool spawn(char **argv, const char *token, const char *id, const char *folder)
{
    g_auto(GStrv) env = g_get_environ();
    if (token)
        env = g_environ_setenv(env, "XDG_ACTIVATION_TOKEN", token, TRUE);
    else
        env = g_environ_unsetenv(env, "XDG_ACTIVATION_TOKEN");
    GPid pid = 0;
    g_autoptr(GError) error = NULL;
    if (!g_spawn_async(folder ? folder : g_get_home_dir(), argv, env, G_SPAWN_SEARCH_PATH | G_SPAWN_STDIN_FROM_DEV_NULL, NULL, NULL, &pid, &error))
    {
        g_warning("cannot start %s: %s", argv[0], error->message);
        return false;
    }
    move_to_scope(pid, id);
    return true;
}

bool launch_command(const char *command, const char *folder, const char *token)
{
    char *argv[] = { "/bin/sh", "-c", (char *)command, NULL };
    return spawn(argv, token, "command", folder);
}

bool launch_uri(const char *uri, const char *token)
{
    // xdg-open hands it to KDE's own opener, which knows the user's choices
    char *argv[] = { "xdg-open", (char *)uri, NULL };
    return spawn(argv, token, "open", NULL);
}

bool launch_preview(const char *path, const char *token)
{
#ifndef RUN7_ACTIONS_PROGRAM
#define RUN7_ACTIONS_PROGRAM "run7-actions"
#endif
    char *argv[] = { RUN7_ACTIONS_PROGRAM, "--preview", (char *)path, NULL };
    return spawn(argv, token, "preview", NULL);
}

bool launch_document(const char *path, int position, const char *token)
{
    g_autofree char *number = g_strdup_printf("%d", ABS(position));
    if (position > 0)
    {
        g_autofree char *viewer = g_find_program_in_path("okular");
        if (viewer)
        {
            char *argv[] = {viewer, "--page", number, (char *)path, NULL};
            if (spawn(argv, token, "okular", NULL))
                return true;
        }
        g_autoptr(GAppInfo) browser = g_app_info_get_default_for_uri_scheme("https");
        g_autofree char *file = g_filename_to_uri(path, NULL, NULL);
        if (G_IS_DESKTOP_APP_INFO(browser) && file)
        {
            g_autofree char *page = g_strdup_printf("%s#page=%s", file, number);
            const char *uris[] = {page, NULL};
            const char *desktop = g_desktop_app_info_get_filename(G_DESKTOP_APP_INFO(browser));
            if (desktop && launch_desktop_uris(desktop, uris, token))
                return true;
        }
    }
    else if (position < 0)
    {
        g_autofree char *editor = g_find_program_in_path("kate");
        if (!editor)
            editor = g_find_program_in_path("kwrite");
        if (editor)
        {
            char *argv[] = {editor, "--line", number, (char *)path, NULL};
            if (spawn(argv, token, "editor", NULL))
                return true;
        }
    }
    return launch_uri(path, token);
}
