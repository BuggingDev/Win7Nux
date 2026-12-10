// SPDX-License-Identifier: MIT

#include "file-history.h"
#include "json.h"

#include <fcntl.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>

#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1 << 0)
#endif

#define HISTORY_LENGTH 8
#define MAX_HISTORY_BYTES (16 * 1024 * 1024)

static char *history_dir(void)
{
    return g_build_filename(g_get_user_state_dir(), "run7", "file-history", NULL);
}

static bool valid_id(const char *id)
{
    if (!id || strlen(id) != 53 || id[16] != '-')
        return false;
    return strspn(id, "0123456789") == 16 && g_uuid_string_is_valid(id + 17);
}

static char *history_path(const char *id)
{
    g_autofree char *dir = history_dir();
    g_autofree char *name = g_strconcat(id, ".json", NULL);
    return g_build_filename(dir, name, NULL);
}

static gint newest_first(gconstpointer a, gconstpointer b)
{
    return g_strcmp0(*(const char *const *)b, *(const char *const *)a);
}

static GPtrArray *history_ids(void)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    g_autofree char *base = history_dir();
    g_autoptr(GDir) dir = g_dir_open(base, 0, NULL);
    if (!dir)
        return ids;
    const char *entry;
    while ((entry = g_dir_read_name(dir)))
    {
        if (strlen(entry) != 58 || !g_str_has_suffix(entry, ".json"))
            continue;
        g_autofree char *id = g_strndup(entry, 53);
        if (valid_id(id))
            g_ptr_array_add(ids, g_steal_pointer(&id));
    }
    g_ptr_array_sort(ids, newest_first);
    return ids;
}

static JsonObject *read_operation(const char *id)
{
    if (!valid_id(id))
        return NULL;
    g_autofree char *path = history_path(id);
    GStatBuf st;
    if (g_lstat(path, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size > MAX_HISTORY_BYTES)
        return NULL;
    g_autoptr(JsonParser) parser = json_parser_new();
    if (!json_parser_load_from_file(parser, path, NULL))
        return NULL;
    JsonNode *root = json_parser_get_root(parser);
    JsonObject *operation = root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
    if (!array_member(operation, "items") || g_strcmp0(id, string_member(operation, "id", NULL)) != 0)
        return NULL;
    return json_object_ref(operation);
}

static bool write_operation(JsonObject *operation)
{
    g_autofree char *dir = history_dir();
    if (g_mkdir_with_parents(dir, 0700) < 0)
        return false;
    g_autofree char *path = history_path(string_member(operation, "id", ""));
    g_autoptr(JsonNode) node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, operation);
    g_autofree char *data = json_to_string(node, FALSE);
    const gsize size = strlen(data);
    return size <= MAX_HISTORY_BYTES &&
        g_file_set_contents_full(path, data, size, G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}

JsonObject *file_history_begin(const char *action, const char *folder)
{
    g_autofree char *uuid = g_uuid_string_random();
    g_autofree char *id = g_strdup_printf("%016" G_GINT64_FORMAT "-%s", g_get_real_time(), uuid);
    JsonObject *operation = json_object_new();
    json_object_set_string_member(operation, "id", id);
    json_object_set_string_member(operation, "action", action);
    json_object_set_string_member(operation, "folder", folder);
    json_object_set_int_member(operation, "time", g_get_real_time() / G_USEC_PER_SEC);
    json_object_set_array_member(operation, "items", json_array_new());
    return operation;
}

static void identity(JsonObject *item, const struct stat *st)
{
    json_object_set_int_member(item, "device", (gint64)st->st_dev);
    json_object_set_int_member(item, "inode", (gint64)st->st_ino);
    json_object_set_int_member(item, "size", st->st_size);
    json_object_set_int_member(item, "modified_s", st->st_mtim.tv_sec);
    json_object_set_int_member(item, "modified_ns", st->st_mtim.tv_nsec);
    json_object_set_int_member(item, "changed_s", st->st_ctim.tv_sec);
    json_object_set_int_member(item, "changed_ns", st->st_ctim.tv_nsec);
}

void file_history_record(JsonObject *operation, const char *path, const char *original, const struct stat *st, bool created)
{
    // A copied directory can contain edited files even with unchanged
    // directory timestamps. Only new empty directories can go to trash.
    if (!S_ISREG(st->st_mode) && !original && !(created && S_ISDIR(st->st_mode)))
        return;
    if (!g_utf8_validate(path, -1, NULL) || (original && !g_utf8_validate(original, -1, NULL)))
        return;
    JsonObject *item = json_object_new();
    json_object_set_string_member(item, "path", path);
    if (original)
        json_object_set_string_member(item, "original", original);
    identity(item, st);
    json_array_add_object_element(array_member(operation, "items"), item);
}

void file_history_save(JsonObject *operation, JsonObject *result)
{
    guint count = json_array_get_length(array_member(operation, "items"));
    json_object_set_int_member(result, "undoable_items", 0);
    if (count == 0)
        return;
    if (!write_operation(operation))
    {
        json_object_set_string_member(result, "history_error", "Could not save Undo history.");
        return;
    }
    json_object_set_int_member(result, "undoable_items", count);
    json_object_set_string_member(result, "operation_id", string_member(operation, "id", ""));
    g_autoptr(GPtrArray) ids = history_ids();
    for (guint i = HISTORY_LENGTH; i < ids->len; ++i)
    {
        g_autofree char *path = history_path(g_ptr_array_index(ids, i));
        g_unlink(path);
    }
}

JsonObject *file_history_list(void)
{
    JsonArray *entries = json_array_new();
    g_autoptr(GPtrArray) ids = history_ids();
    for (guint i = 0; i < MIN(ids->len, HISTORY_LENGTH); ++i)
    {
        g_autoptr(JsonObject) operation = read_operation(g_ptr_array_index(ids, i));
        if (!operation)
            continue;
        JsonObject *entry = json_object_new();
        for (const char *const *key = (const char *[]){"id", "action", "folder", "time", NULL}; *key; ++key)
        {
            JsonNode *value = json_object_get_member(operation, *key);
            if (value)
                json_object_set_member(entry, *key, json_node_copy(value));
        }
        json_object_set_int_member(entry, "undoable_items", json_array_get_length(array_member(operation, "items")));
        json_array_add_object_element(entries, entry);
    }
    JsonObject *result = json_object_new();
    json_object_set_array_member(result, "operations", entries);
    return result;
}

JsonObject *file_history_lookup(const char *id)
{
    if (id && *id)
        return read_operation(id);
    g_autoptr(GPtrArray) ids = history_ids();
    return ids->len ? read_operation(g_ptr_array_index(ids, 0)) : NULL;
}

static bool same_item(JsonObject *item, const struct stat *st, bool moving_back)
{
    const char *const keys[] = {"device", "inode", "size", "modified_s", "modified_ns", "changed_s", "changed_ns"};
    const gint64 values[] = {(gint64)st->st_dev, (gint64)st->st_ino, st->st_size, st->st_mtim.tv_sec,
        st->st_mtim.tv_nsec, st->st_ctim.tv_sec, st->st_ctim.tv_nsec};
    guint checks = moving_back && S_ISDIR(st->st_mode) ? 2 : G_N_ELEMENTS(keys);
    for (guint i = 0; i < checks; ++i)
    {
        JsonNode *value = json_object_get_member(item, keys[i]);
        if (!value || !JSON_NODE_HOLDS_VALUE(value) || json_node_get_value_type(value) != G_TYPE_INT64 ||
            json_node_get_int(value) != values[i])
            return false;
    }
    return true;
}

static bool undo_item(JsonObject *item, GCancellable *cancel)
{
    const char *path = string_member(item, "path", ""), *original = string_member(item, "original", NULL);
    struct stat st;
    if (!g_path_is_absolute(path) || lstat(path, &st) < 0 || !same_item(item, &st, original != NULL))
        return false;
    if (original)
        return g_path_is_absolute(original) && renameat2(AT_FDCWD, path, AT_FDCWD, original, RENAME_NOREPLACE) == 0;
    if (S_ISDIR(st.st_mode))
    {
        g_autoptr(GDir) directory = g_dir_open(path, 0, NULL);
        if (!directory || g_dir_read_name(directory))
            return false;
    }
    g_autoptr(GFile) file = g_file_new_for_path(path);
    return g_file_trash(file, cancel, NULL);
}

JsonObject *file_history_undo(JsonObject *operation, GCancellable *cancel)
{
    JsonArray *items = array_member(operation, "items");
    JsonArray *remaining = json_array_new();
    guint undone = 0;
    for (guint i = 0; i < json_array_get_length(items); ++i)
    {
        JsonObject *item = object_at(items, i);
        if (item && !g_cancellable_is_cancelled(cancel) && undo_item(item, cancel))
            ++undone;
        else if (item)
            json_array_add_object_element(remaining, json_object_ref(item));
    }
    guint skipped = json_array_get_length(remaining);
    json_object_set_array_member(operation, "items", remaining);
    JsonObject *result = json_object_new();
    json_object_set_int_member(result, "undone", undone);
    json_object_set_int_member(result, "skipped", skipped);
    if (skipped == 0)
    {
        g_autofree char *path = history_path(string_member(operation, "id", ""));
        g_unlink(path);
    }
    else if (undone > 0 && !write_operation(operation))
        json_object_set_string_member(result, "history_error", "Could not update Undo history.");
    return result;
}
