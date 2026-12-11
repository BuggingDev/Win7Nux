// SPDX-License-Identifier: MIT
#pragma once

#include "run7.h"
#include <json-glib/json-glib.h>

JsonObject *job_plan(const char *operation, const char *folder, const char *format, guint width,
    GPtrArray *paths, GPtrArray *targets, const char *name);
JsonObject *job_lookup(const char *id);
JsonArray *job_list(void);
bool job_checkpoint(JsonObject *job, guint index, const char *staged, const char *target);
bool job_finish_item(JsonObject *job, guint index, const char *output, const char *error);
bool job_source_matches(JsonObject *job, guint index);
bool job_done(JsonObject *job, guint index);
bool job_set_stage(JsonObject *job, const char *path);
const char *job_old_stage(JsonObject *job);
void job_report(JsonObject *job, JsonObject *result);
