// SPDX-License-Identifier: MIT
// Run7: the search. Programs, System Settings pages, the calculator, commands,
// paths, web addresses and the session's power actions answer at once; KRunner's
// D-Bus runners (open windows, files) answer later and join in.

#pragma once

#include "run7.h"

typedef enum
{
    KIND_APP,
    KIND_SETTING,
    KIND_CALC,
    KIND_COMMAND,
    KIND_PATH,
    KIND_URL,
    KIND_POWER,
    KIND_WEB,
    KIND_RUNNER,
    KIND_ACTION,
    KIND_INPUT,
    KIND_TAB,
    KIND_DOCUMENT,
} Kind;

typedef struct Runner Runner;

typedef struct
{
    Kind kind;
    char *id;  // the same for the same thing in another search
    char *title, *subtitle, *icon, *category;
    char *target;  // desktop file, command, path, address, value or runner match
    Runner *runner;
    int score;               // within its category
    int category_relevance;  // KRunner's, for categories past programs and settings
    int position;            // PDF page, or negative text line
} Result;

typedef struct Query Query;
typedef void (*QueryChanged)(Query *query, void *data);

// The local results are there at once; changed tells of the runners' answers
Query *query_new(const char *text, QueryChanged changed, void *data);
Query *query_action(const char *title, const char *subtitle, const char *command);
void query_add_action(Query *query, const char *title, const char *detail, const char *icon,
    const char *command, bool input);
void query_add_tab(Query *query, const char *title, const char *url, const char *target);
void query_add_document(Query *query, const char *path, const char *snippet, int position);
GPtrArray *query_results(Query *query);
bool query_pending(Query *query);
void query_free(Query *query);

// Acts on the system (a command, a power action): the AI asks the user first
bool result_asks_first(const Result *r);
// False when it did not start; a calculator result is the caller's to copy
bool result_run(const Result *r, const char *token);

// The open windows whose title or program matches text, best first ("" or
// NULL: all of them), from KWin's windows runner: KIND_RUNNER results whose
// title is the window's and icon its program's. NULL, with error set, when
// KWin cannot be asked
GPtrArray *windows_match(const char *text, char **error);
// activate, close, minimize or maximize (the last two toggle) one of them
bool windows_act(const Result *window, const char *action);

void search_warm(void);
// The launcher was hidden: the runners asked may let go of what they hold
void search_session_end(void);
