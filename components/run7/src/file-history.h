// SPDX-License-Identifier: MIT
#pragma once

#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdbool.h>
#include <sys/stat.h>

JsonObject *file_history_begin(const char *action, const char *folder);
void file_history_record(JsonObject *operation, const char *path, const char *original, const struct stat *st, bool created);
void file_history_save(JsonObject *operation, JsonObject *result);
JsonObject *file_history_list(void);
JsonObject *file_history_lookup(const char *id);
JsonObject *file_history_undo(JsonObject *operation, GCancellable *cancel);
