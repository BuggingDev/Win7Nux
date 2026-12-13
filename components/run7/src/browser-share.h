// SPDX-License-Identifier: MIT
#pragma once

#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdbool.h>

int browser_host_main(void);
int browser_register(const char *manifest);
JsonObject *browser_shared_page(void);
JsonObject *browser_read_active(GCancellable *cancel);
JsonObject *browser_page_summary(void);
JsonObject *browser_shared_tabs(const char *query);
JsonObject *browser_shared_catalog(const char *kind, const char *query);
JsonObject *browser_tab_snapshot(void);
char *browser_tab_target(JsonObject *snapshot, JsonObject *tab);
bool browser_activate_tab(const char *target);
JsonObject *browser_compare_extensions(const char *query, GCancellable *cancel);
