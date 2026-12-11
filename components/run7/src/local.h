// SPDX-License-Identifier: MIT
#pragma once

#include "run7.h"
#include <json-glib/json-glib.h>

typedef struct
{
    const char *tool;
    const char *title;
    JsonObject *args;
} LocalAction;

// NULL for ordinary launcher searches. Resolved paths and selections are
// checked by the same tools that the chat uses.
LocalAction *local_action_parse(const char *text);
void local_action_free(LocalAction *action);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(LocalAction, local_action_free)

char *local_workspace_match(const char *text);
char *local_workflow_match(const char *text);
