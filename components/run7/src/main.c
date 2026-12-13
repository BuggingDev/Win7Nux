// SPDX-License-Identifier: MIT
// Run7: a Windows 7 styled launcher for KDE Plasma. Alt+Space searches
// programs, files and settings; Tab asks Gemini, which can act on the PC.
//
//   run7               shows the launcher (or toggles the running one)
//   run7 --background  starts it hidden, as the session's autostart does

#include "run7.h"
#include "browser-share.h"
#include "json.h"
#include "local.h"
#include "settings.h"
#include "svg.h"
#include "tools.h"
#include "ui.h"

#include <gio/gio.h>
#include <glib-unix.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#define SERVICE "io.github.buggingdev.Run7"
#define OBJECT_PATH "/Run7"
#define PRELOAD_DELAY_MS 2000  // after login there is other work first

// KDE's global shortcuts (kglobalaccel, inside KWin)
#define KGA_SERVICE "org.kde.kglobalaccel"
#define KGA_PATH "/kglobalaccel"
#define KGA_INTERFACE "org.kde.KGlobalAccel"
#define ALT_SPACE 0x08000020  // Qt::ALT | Qt::Key_Space
enum
{
    SET_PRESENT = 2,
    NO_AUTOLOADING = 4,
    IS_DEFAULT = 8,
};

static const char Introspection[] = "<node><interface name='" SERVICE "'>"
    "<method name='Toggle'/>"
    "<method name='ListWorkflows'><arg type='as' direction='out'/></method>"
    "<method name='RunWorkflow'><arg type='s' direction='in'/><arg type='b' direction='out'/></method>"
    "<method name='WorkflowDefinition'><arg type='s' direction='in'/><arg type='s' direction='out'/></method>"
    "<method name='SaveWorkflow'><arg type='s' direction='in'/><arg type='b' direction='out'/><arg type='s' direction='out'/></method>"
    "</interface></node>";

static void saved_workflow_reply(JsonObject *result, void *data)
{
    bool saved = bool_member(result, "workflow_saved", false);
    g_dbus_method_invocation_return_value(data, g_variant_new("(bs)", saved, string_member(result, "error", "")));
    json_object_unref(result);
}

static void method_call(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *method,
                        GVariant *parameters, GDBusMethodInvocation *invocation, gpointer data)
{
    if (strcmp(method, "Toggle") == 0)
    {
        ui_toggle();
        g_dbus_method_invocation_return_value(invocation, NULL);
    }
    else if (strcmp(method, "ListWorkflows") == 0)
    {
        GVariantBuilder names;
        g_variant_builder_init(&names, G_VARIANT_TYPE("as"));
        g_auto(GStrv) groups = settings_groups();
        for (char **group = groups; group && *group; ++group)
        {
            if (!g_str_has_prefix(*group, "Workflow "))
                continue;
            g_autofree char *definition = settings_get(*group, "Definition");
            if (definition)
                g_variant_builder_add(&names, "s", *group + strlen("Workflow "));
        }
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(as)", &names));
    }
    else if (strcmp(method, "RunWorkflow") == 0)
    {
        const char *name;
        g_variant_get(parameters, "(&s)", &name);
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(b)", ui_open_workflow(name)));
    }
    else if (strcmp(method, "WorkflowDefinition") == 0)
    {
        const char *name;
        g_variant_get(parameters, "(&s)", &name);
        g_autofree char *known = *name && strlen(name) <= 100 ? local_workflow_match(name) : NULL;
        g_autofree char *group = known ? g_strconcat("Workflow ", known, NULL) : NULL;
        g_autofree char *definition = group ? settings_get(group, "Definition") : NULL;
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(s)", definition ? definition : ""));
    }
    else if (strcmp(method, "SaveWorkflow") == 0)
    {
        const char *definition;
        g_variant_get(parameters, "(&s)", &definition);
        if (strlen(definition) > 4096)
        {
            g_dbus_method_invocation_return_value(invocation, g_variant_new("(bs)", false, "The workflow definition is too long."));
            return;
        }
        g_autoptr(JsonObject) args = json_object_new();
        json_object_set_string_member(args, "definition", definition);
        tools_execute_local("workflow_save", args, saved_workflow_reply, invocation);
    }
    else
        g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_UNKNOWN_METHOD,
            "Unknown Run7 method: %s", method);
}

static const GDBusInterfaceVTable vtable = { .method_call = method_call };

// --- Alt+Space

static GVariant *action_id(void)
{
    // component, action, and their names in the Shortcuts settings
    const char *const id[] = { "run7", "Toggle", "Run7", "Show Run7", NULL };
    return g_variant_new_strv(id, -1);
}

static GVariant *key_sequence(int key)
{
    // A QKeySequence on D-Bus: four key codes
    GVariantBuilder codes;
    g_variant_builder_init(&codes, G_VARIANT_TYPE("ai"));
    g_variant_builder_add(&codes, "i", key);
    for (int i = 0; i < 3; ++i)
        g_variant_builder_add(&codes, "i", 0);
    return g_variant_new("(ai)", &codes);
}

static GVariant *key_list(int key)
{
    GVariantBuilder list;
    g_variant_builder_init(&list, G_VARIANT_TYPE("a(ai)"));
    if (key)
        g_variant_builder_add_value(&list, key_sequence(key));
    return g_variant_builder_end(&list);
}

static GVariant *kga(GDBusConnection *bus, const char *method, GVariant *parameters, const char *reply)
{
    g_autoptr(GError) error = NULL;
    GVariant *result = g_dbus_connection_call_sync(bus, KGA_SERVICE, KGA_PATH, KGA_INTERFACE, method, parameters,
                                                   reply ? G_VARIANT_TYPE(reply) : NULL, G_DBUS_CALL_FLAGS_NONE, 3000, NULL, &error);
    if (!result)
        g_message("kglobalaccel %s: %s", method, error->message);
    return result;
}

static void steal_alt_space(GDBusConnection *bus)
{
    // KRunner holds Alt+Space by default. Run7 takes it over once; if the
    // user gives it back to KRunner later, Run7 leaves it there.
    GVariant *owner = kga(bus, "actionList", g_variant_new("(@(ai))", key_sequence(ALT_SPACE)), "(as)");
    if (!owner)
        return;
    g_autofree const char **action = NULL;
    g_variant_get(owner, "(^a&s)", &action);
    if (action && g_strv_length((char **)action) >= 4 && strcmp(action[0], "run7") != 0)
    {
        g_message("taking Alt+Space from %s/%s", action[0], action[1]);
        GVariant *strv = g_variant_new_strv(action, -1);
        GVariant *taken = kga(bus, "shortcutKeys", g_variant_new("(@as)", strv), "(a(ai))");
        GVariantBuilder rest;
        g_variant_builder_init(&rest, G_VARIANT_TYPE("a(ai)"));
        if (taken)
        {
            GVariantIter *iter;
            g_variant_get(taken, "(a(ai))", &iter);
            GVariant *sequence;
            while ((sequence = g_variant_iter_next_value(iter)))
            {
                GVariantIter *codes;
                g_variant_get(sequence, "(ai)", &codes);
                int first = 0;
                g_variant_iter_next(codes, "i", &first);
                g_variant_iter_free(codes);
                if (first == ALT_SPACE)
                    g_variant_builder_add_value(&rest, key_sequence(0));
                else
                    g_variant_builder_add_value(&rest, sequence);
                g_variant_unref(sequence);
            }
            g_variant_iter_free(iter);
            g_variant_unref(taken);
        }
        GVariant *keys = g_variant_ref_sink(g_variant_builder_end(&rest));
        GVariant *result = kga(bus, "setForeignShortcutKeys", g_variant_new("(@as@a(ai))", g_variant_new_strv(action, -1), keys), NULL);
        if (result)
            g_variant_unref(result);
        result = kga(bus, "setShortcutKeys", g_variant_new("(@as@a(ai)u)", g_variant_new_strv(action, -1), keys, NO_AUTOLOADING), "(a(ai))");
        if (result)
            g_variant_unref(result);
        g_variant_unref(keys);
    }
    g_variant_unref(owner);
}

static void shortcut_pressed(GDBusConnection *bus, const char *sender, const char *path, const char *interface, const char *signal,
                             GVariant *parameters, gpointer data)
{
    const char *component = NULL, *action = NULL;
    gint64 timestamp = 0;
    g_variant_get(parameters, "(&s&sx)", &component, &action, &timestamp);
    if (strcmp(component, "run7") == 0 && strcmp(action, "Toggle") == 0)
        ui_toggle();
}

static void claim_shortcut(GDBusConnection *bus)
{
    GVariant *result = kga(bus, "doRegister", g_variant_new("(@as)", action_id()), NULL);
    if (!result)
        return;
    g_variant_unref(result);
    if (!settings_get_bool("General", "ShortcutClaimed", false))
    {
        steal_alt_space(bus);
        settings_set_bool("General", "ShortcutClaimed", true);
    }
    // The user's own choice in the Shortcuts settings wins over Alt+Space
    result = kga(bus, "setShortcutKeys", g_variant_new("(@as@a(ai)u)", action_id(), key_list(ALT_SPACE), SET_PRESENT), "(a(ai))");
    if (result)
        g_variant_unref(result);
    result = kga(bus, "setShortcutKeys", g_variant_new("(@as@a(ai)u)", action_id(), key_list(ALT_SPACE), IS_DEFAULT), "(a(ai))");
    if (result)
        g_variant_unref(result);
    GVariant *component = kga(bus, "getComponent", g_variant_new("(s)", "run7"), "(o)");
    if (!component)
        return;
    const char *path = NULL;
    g_variant_get(component, "(&o)", &path);
    g_dbus_connection_signal_subscribe(bus, NULL, "org.kde.kglobalaccel.Component", "globalShortcutPressed", path, NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE, shortcut_pressed, NULL, NULL);
    g_variant_unref(component);
}

// --- Start

static gboolean preload(gpointer data)
{
    ui_preload();
    return G_SOURCE_REMOVE;
}

// The session ends: leave through main, so what runs at exit runs
static gboolean quit(gpointer loop)
{
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static GVariant *workflow_call(const char *method, const char *argument, const GVariantType *reply_type)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    g_autoptr(GVariant) reply = bus ? g_dbus_connection_call_sync(bus, SERVICE, OBJECT_PATH, SERVICE,
        method, argument ? g_variant_new("(s)", argument) : NULL, reply_type,
        G_DBUS_CALL_FLAGS_NONE, 3000, NULL, &error) : NULL;
    if (!reply)
    {
        fprintf(stderr, "run7: %s\n", error->message);
        return NULL;
    }
    return g_steal_pointer(&reply);
}

static int workflow_cli(const char *name)
{
    g_autoptr(GVariant) reply = workflow_call(name ? "RunWorkflow" : "ListWorkflows", name,
        name ? G_VARIANT_TYPE("(b)") : G_VARIANT_TYPE("(as)"));
    if (!reply)
        return 1;
    if (name)
    {
        gboolean started = false;
        g_variant_get(reply, "(b)", &started);
        if (!started)
            fprintf(stderr, "run7: the workflow is unavailable or Run7 is busy\n");
        return started ? 0 : 1;
    }
    g_auto(GStrv) names = NULL;
    g_variant_get(reply, "(^as)", &names);
    for (char **item = names; item && *item; ++item)
        puts(*item);
    return 0;
}

static int edit_workflow_cli(const char *argument, bool save)
{
    g_autoptr(GVariant) reply = workflow_call(save ? "SaveWorkflow" : "WorkflowDefinition", argument,
        save ? G_VARIANT_TYPE("(bs)") : G_VARIANT_TYPE("(s)"));
    if (!reply)
        return 1;
    const char *text;
    if (save)
    {
        gboolean saved;
        g_variant_get(reply, "(b&s)", &saved, &text);
        if (!saved)
            fprintf(stderr, "%s\n", text);
        return saved ? 0 : 1;
    }
    g_variant_get(reply, "(&s)", &text);
    if (!*text)
        return 1;
    puts(text);
    return 0;
}

static int read_browser_cli(void)
{
    g_autoptr(GCancellable) cancel = g_cancellable_new();
    g_autoptr(JsonObject) result = browser_read_active(cancel);
    g_autoptr(JsonNode) node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, result);
    g_autofree char *body = json_to_string(node, FALSE);
    puts(body);
    return json_object_has_member(result, "error") ? 1 : 0;
}

int main(int argc, char **argv)
{
    // The SVG helper: no launcher, no main loop
    if (argc > 1 && strcmp(argv[1], "--render") == 0)
        return svg_main();
    if (argc > 1 && strcmp(argv[1], "--browser-host") == 0)
        return browser_host_main();
    if (argc > 1 && strcmp(argv[1], "--register-browser") == 0)
        return browser_register(RUN7_BROWSER_MANIFEST);
    if (argc == 2 && strcmp(argv[1], "--read-browser-page") == 0)
        return read_browser_cli();
    if (argc == 2 && strcmp(argv[1], "--workflows") == 0)
        return workflow_cli(NULL);
    if (argc == 3 && strcmp(argv[1], "--workflow") == 0)
        return workflow_cli(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--workflow-definition") == 0)
        return edit_workflow_cli(argv[2], false);
    if (argc == 3 && strcmp(argv[1], "--save-workflow") == 0)
        return edit_workflow_cli(argv[2], true);

    bool background = false;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--background") == 0)
        {
            background = true;
        }
        else if (strcmp(argv[i], "--version") == 0)
        {
            printf("run7 %s\n", RUN7_VERSION);
            return 0;
        }
        else
        {
            printf("Usage: run7 [--background | --workflows | --workflow NAME]\n"
                   "Windows 7 styled launcher: search, or Tab to ask Gemini.\n"
                   "  --background  start hidden; Alt+Space shows it\n"
                   "  --workflows   list saved workflows from the running launcher\n"
                   "  --workflow    open a saved workflow for review\n");
            return strcmp(argv[i], "--help") == 0 ? 0 : 1;
        }
    }

    // A pipe to a reader that went away is an error to handle, not a reason to die
    signal(SIGPIPE, SIG_IGN);
    // Tokens given to Run7 are not for the programs it starts later
    g_unsetenv("XDG_ACTIVATION_TOKEN");
    g_unsetenv("DESKTOP_STARTUP_ID");
    strings_init();

    g_autoptr(GError) error = NULL;
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (bus)
    {
        GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(Introspection, NULL);
        g_dbus_connection_register_object(bus, OBJECT_PATH, node->interfaces[0], &vtable, NULL, NULL, NULL);
        g_dbus_node_info_unref(node);
        GVariant *reply = g_dbus_connection_call_sync(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                                      "RequestName", g_variant_new("(su)", SERVICE, 4 /* do not queue */),
                                                      G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, NULL, NULL);
        guint32 owner = 0;
        if (reply)
        {
            g_variant_get(reply, "(u)", &owner);
            g_variant_unref(reply);
        }
        if (owner != 1 && owner != 4)
        {
            // One Run7 per session: the running one opens instead
            if (!background)
            {
                GVariant *done = g_dbus_connection_call_sync(bus, SERVICE, OBJECT_PATH, SERVICE, "Toggle", NULL, NULL,
                                                             G_DBUS_CALL_FLAGS_NONE, 3000, NULL, NULL);
                if (done)
                    g_variant_unref(done);
            }
            return 0;
        }
    }
    else
    {
        g_warning("no session bus: %s", error->message);
    }

    if (!ui_init())
    {
        fprintf(stderr, "run7: needs a Wayland session with the layer-shell protocol (KDE Plasma 6)\n");
        return 1;
    }
    if (bus)
        claim_shortcut(bus);
    if (background)
        g_timeout_add(PRELOAD_DELAY_MS, preload, NULL);
    else
        ui_show();
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, quit, loop);
    g_unix_signal_add(SIGINT, quit, loop);
    g_main_loop_run(loop);
    return 0;
}
