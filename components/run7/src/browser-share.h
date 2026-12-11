// SPDX-License-Identifier: MIT
#pragma once

#include <gio/gio.h>
#include <json-glib/json-glib.h>

int browser_host_main(void);
int browser_register(const char *manifest);
JsonObject *browser_shared_page(void);
JsonObject *browser_page_summary(void);
JsonObject *browser_shared_tabs(const char *query);
JsonObject *browser_compare_extensions(const char *query, GCancellable *cancel);
