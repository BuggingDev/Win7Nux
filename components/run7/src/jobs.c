// SPDX-License-Identifier: MIT

#include "jobs.h"
#include "json.h"

#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#define JOB_LIMIT 512
#define JOB_VIEW 12
#define JOB_BYTES (4 * 1024 * 1024)

static char *job_path(const char *id)
{
    if (!id || strlen(id) != 53 || id[16] != '-' ||
        strspn(id, "0123456789") != 16 || !g_uuid_string_is_valid(id + 17))
        return NULL;
    g_autofree char *name = g_strconcat(id, ".json", NULL);
    return g_build_filename(g_get_user_state_dir(), "run7", "jobs", name, NULL);
}

static bool job_save(JsonObject *job)
{
    g_autofree char *path = job_path(string_member(job, "id", NULL));
    if (!path)
        return false;
    g_autofree char *directory = g_path_get_dirname(path);
    GStatBuf st;
    if (g_mkdir_with_parents(directory, 0700) != 0 || g_lstat(directory, &st) != 0 ||
        !S_ISDIR(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077))
        return false;
    g_autoptr(JsonNode) node = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(node, job);
    g_autofree char *data = json_to_string(node, FALSE);
    return strlen(data) <= JOB_BYTES && g_file_set_contents_full(path, data, -1,
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}

static JsonObject *identity(const char *path)
{
    GStatBuf st;
    if (g_lstat(path, &st) != 0)
        return NULL;
    JsonObject *value = json_object_new();
    json_object_set_string_member(value, "path", path);
    json_object_set_int_member(value, "dev", (gint64)st.st_dev);
    json_object_set_int_member(value, "ino", (gint64)st.st_ino);
    json_object_set_int_member(value, "size", st.st_size);
    json_object_set_int_member(value, "mtime_s", st.st_mtim.tv_sec);
    json_object_set_int_member(value, "mtime_ns", st.st_mtim.tv_nsec);
    return value;
}

static bool same_file(JsonObject *expected, const char *path, bool directory)
{
    if (!expected || !g_path_is_absolute(path))
        return false;
    GStatBuf st;
    if (g_lstat(path, &st) != 0 || int_member(expected, "dev", -1) != (gint64)st.st_dev ||
        int_member(expected, "ino", -1) != (gint64)st.st_ino)
        return false;
    if (directory)
        return S_ISDIR(st.st_mode) && st.st_uid == getuid() && (st.st_mode & 077) == 0;
    return int_member(expected, "size", -1) == st.st_size &&
        int_member(expected, "mtime_s", -1) == st.st_mtim.tv_sec &&
        int_member(expected, "mtime_ns", -1) == st.st_mtim.tv_nsec;
}

static JsonObject *item_at(JsonObject *job, guint index)
{
    return object_at(array_member(job, "items"), index);
}

JsonObject *job_plan(const char *operation, const char *folder, const char *format, guint width,
    GPtrArray *paths, GPtrArray *targets, const char *name)
{
    if (!paths->len || paths->len > JOB_LIMIT)
        return NULL;
    g_autoptr(JsonObject) job = json_object_new();
    g_autofree char *uuid = g_uuid_string_random();
    g_autofree char *id = g_strdup_printf("%016" G_GINT64_FORMAT "-%s", g_get_real_time(), uuid);
    json_object_set_string_member(job, "id", id);
    json_object_set_string_member(job, "action", operation);
    json_object_set_string_member(job, "folder", folder);
    json_object_set_string_member(job, "format", format ? format : "");
    json_object_set_int_member(job, "width", width);
    JsonArray *items = json_array_new();
    json_object_set_array_member(job, "items", items);
    for (guint i = 0; i < paths->len; ++i)
    {
        const char *path = g_ptr_array_index(paths, i);
        if (!g_utf8_validate(path, -1, NULL))
            return NULL;
        JsonObject *source = identity(path);
        if (!source)
            return NULL;
        JsonObject *item = json_object_new();
        g_autofree char *base = name ? g_strdup(name) : g_path_get_basename(path);
        g_autofree char *target = targets ? g_strdup(g_ptr_array_index(targets, i)) : g_build_filename(folder, base, NULL);
        json_object_set_object_member(item, "source", source);
        json_object_set_string_member(item, "target", target);
        json_array_add_object_element(items, item);
    }
    return job_save(job) ? g_steal_pointer(&job) : NULL;
}

bool job_source_matches(JsonObject *job, guint index)
{
    if (!job)
        return true;
    JsonObject *source = object_member(item_at(job, index), "source");
    return same_file(source, string_member(source, "path", ""), false);
}

bool job_done(JsonObject *job, guint index)
{
    return *string_member(item_at(job, index), "output", "") != '\0';
}

bool job_checkpoint(JsonObject *job, guint index, const char *staged, const char *target)
{
    if (!job)
        return true;
    JsonObject *intent = identity(staged);
    if (!intent)
        return false;
    json_object_set_string_member(intent, "path", target);
    json_object_set_object_member(item_at(job, index), "intent", intent);
    return job_save(job);
}

bool job_finish_item(JsonObject *job, guint index, const char *output, const char *error)
{
    if (!job)
        return true;
    JsonObject *item = item_at(job, index);
    json_object_remove_member(item, "intent");
    if (output)
    {
        json_object_set_string_member(item, "output", output);
        json_object_remove_member(item, "error");
    }
    else if (error)
        json_object_set_string_member(item, "error", error);
    return job_save(job);
}

bool job_set_stage(JsonObject *job, const char *path)
{
    if (!job)
        return true;
    JsonObject *stage = identity(path);
    if (!stage)
        return false;
    json_object_set_object_member(job, "stage", stage);
    return job_save(job);
}

const char *job_old_stage(JsonObject *job)
{
    JsonObject *stage = object_member(job, "stage");
    const char *path = string_member(stage, "path", "");
    if (!g_path_is_absolute(path))
        return NULL;
    g_autofree char *parent = g_path_get_dirname(path);
    g_autofree char *name = g_path_get_basename(path);
    return g_str_equal(parent, string_member(job, "folder", "")) && g_str_has_prefix(name, ".run7-files-") &&
        same_file(stage, path, true) ? path : NULL;
}

static JsonObject *job_read(const char *id)
{
    g_autofree char *path = job_path(id);
    GStatBuf st;
    if (!path || g_lstat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != getuid() ||
        (st.st_mode & 077) || st.st_size <= 0 || st.st_size > JOB_BYTES)
        return NULL;
    g_autoptr(JsonParser) parser = json_parser_new();
    if (!json_parser_load_from_file(parser, path, NULL))
        return NULL;
    JsonNode *root = json_parser_get_root(parser);
    JsonObject *job = root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
    JsonArray *items = array_member(job, "items");
    if (!items || !json_array_get_length(items) || json_array_get_length(items) > JOB_LIMIT ||
        !g_str_equal(id, string_member(job, "id", "")) || !g_path_is_absolute(string_member(job, "folder", "")))
        return NULL;
    bool recovered = false;
    for (guint i = 0; i < json_array_get_length(items); ++i)
    {
        JsonObject *item = object_at(items, i);
        const char *source = string_member(object_member(item, "source"), "path", "");
        const char *target = string_member(item, "target", "");
        if (!g_path_is_absolute(source) || !g_path_is_absolute(target))
            return NULL;
        g_autofree char *parent = g_path_get_dirname(target);
        g_autofree char *base = g_path_get_basename(target);
        if (!g_str_equal(parent, string_member(job, "folder", "")) ||
            g_str_equal(base, ".") || g_str_equal(base, ".."))
            return NULL;
        JsonObject *intent = object_member(item, "intent");
        const char *output = string_member(intent, "path", "");
        g_autofree char *output_folder = intent ? g_path_get_dirname(output) : NULL;
        const char *operation = string_member(job, "action", "");
        bool moving = g_str_equal(operation, "move") || g_str_equal(operation, "rename") ||
            g_str_equal(operation, "batch rename");
        if (intent && g_str_equal(parent, output_folder) && same_file(intent, output, false) &&
            (!moving || !same_file(object_member(item, "source"), source, false)))
        {
            // Rename committed before the application could record its result.
            json_object_set_string_member(item, "output", output);
            json_object_remove_member(item, "intent");
            json_object_remove_member(item, "error");
            recovered = true;
        }
    }
    if (recovered)
        job_save(job);
    return json_object_ref(job);
}

static gint latest_first(gconstpointer a, gconstpointer b)
{
    return g_strcmp0(*(const char *const *)b, *(const char *const *)a);
}

static GPtrArray *job_ids(void)
{
    GPtrArray *ids = g_ptr_array_new_with_free_func(g_free);
    g_autofree char *path = g_build_filename(g_get_user_state_dir(), "run7", "jobs", NULL);
    g_autoptr(GDir) dir = g_dir_open(path, 0, NULL);
    if (!dir)
        return ids;
    const char *entry;
    while ((entry = g_dir_read_name(dir)))
        if (strlen(entry) == 58 && g_str_has_suffix(entry, ".json"))
            g_ptr_array_add(ids, g_strndup(entry, 53));
    g_ptr_array_sort(ids, latest_first);
    return ids;
}

void job_report(JsonObject *job, JsonObject *result)
{
    if (!job)
        return;
    const guint total = json_array_get_length(array_member(job, "items"));
    guint done = 0, conflicts = 0;
    for (guint i = 0; i < total; ++i)
    {
        done += job_done(job, i);
        conflicts += !job_done(job, i) && *string_member(item_at(job, i), "error", "");
    }
    json_object_set_string_member(result, "job_id", string_member(job, "id", ""));
    json_object_set_int_member(result, "job_total", total);
    json_object_set_int_member(result, "job_done", done);
    json_object_set_int_member(result, "job_conflicts", conflicts);
    json_object_set_int_member(result, "job_remaining", total - done);
}

JsonObject *job_lookup(const char *id)
{
    if (id && *id)
        return job_read(id);
    g_autoptr(GPtrArray) ids = job_ids();
    for (guint i = 0; i < ids->len; ++i)
    {
        g_autoptr(JsonObject) job = job_read(g_ptr_array_index(ids, i));
        JsonArray *items = array_member(job, "items");
        for (guint j = 0; items && j < json_array_get_length(items); ++j)
            if (!job_done(job, j))
                return g_steal_pointer(&job);
    }
    return NULL;
}

JsonArray *job_list(void)
{
    JsonArray *view = json_array_new();
    g_autoptr(JsonArray) completed = json_array_new();
    g_autoptr(GPtrArray) ids = job_ids();
    for (guint i = 0; i < ids->len; ++i)
    {
        g_autoptr(JsonObject) job = job_read(g_ptr_array_index(ids, i));
        if (!job)
            continue;
        JsonObject *entry = json_object_new();
        job_report(job, entry);
        bool unfinished = int_member(entry, "job_remaining", 0) > 0;
        JsonArray *group = unfinished ? view : completed;
        if (json_array_get_length(group) >= JOB_VIEW)
        {
            if (!unfinished)
            {
                g_autofree char *path = job_path(string_member(job, "id", NULL));
                if (path)
                    g_unlink(path);
            }
            json_object_unref(entry);
            continue;
        }
        json_object_set_string_member(entry, "action", string_member(job, "action", ""));
        json_object_set_string_member(entry, "folder", string_member(job, "folder", ""));
        JsonArray *samples = json_array_new();
        JsonArray *items = array_member(job, "items");
        guint counts[3] = {0};
        for (guint n = 0; n < json_array_get_length(items); ++n)
        {
            JsonObject *item = object_at(items, n);
            const char *output = string_member(item, "output", "");
            const char *error = string_member(item, "error", "");
            guint status = *output ? 0 : *error ? 1 : 2;
            if (counts[status]++ >= 2)
                continue;
            JsonObject *sample = json_object_new();
            json_object_set_string_member(sample, "path",
                *output ? output : string_member(object_member(item, "source"), "path", ""));
            json_object_set_string_member(sample, "error", error);
            json_object_set_string_member(sample, "status", status == 0 ? "Completed" : status == 1 ? "Failed" : "Pending");
            json_array_add_object_element(samples, sample);
        }
        json_object_set_array_member(entry, "samples", samples);
        json_array_add_object_element(group, entry);
    }
    for (guint i = 0; i < json_array_get_length(completed) && json_array_get_length(view) < JOB_VIEW; ++i)
        json_array_add_object_element(view, json_object_ref(object_at(completed, i)));
    return view;
}
