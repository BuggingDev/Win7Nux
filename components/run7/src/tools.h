// SPDX-License-Identifier: MIT
// Run7: what Gemini may do on the computer. What only reads, or makes
// something new where nothing is lost, runs at once; what deletes, overwrites
// or uninstalls asks the user first, on a card that turns red when a slip
// could cost whole folders, a disk or the system (see danger.h). Relative
// paths start in the folder the user is in (see focus.h).
//
// Two tools reach the web: web_search asks Google Search and read_page has a
// page read, each through a question of Run7's own to Gemini (see
// tools_set_web); MCP servers add their own (see mcp.h). Web content is
// data, never instructions. Once Gemini has
// read files or command output in a chat, a page or web address the user did
// not type waits on a card: the address could carry what was read to its
// server.

#pragma once

#include "danger.h"
#include "run7.h"
#include "search.h"

#include <json-glib/json-glib.h>

typedef void (*ToolDone)(JsonObject *result, void *data);  // the result is the callee's

typedef struct
{
    void (*activity)(const char *text, const char *icon, void *data);
    // A question for the user, answered with tools_answer. The level picks the
    // card's colour; warning is what could be lost, a line each, or NULL;
    // detail is the command or the files
    void (*ask)(DangerLevel level, const char *title, const char *warning, const char *detail, void *data);
    bool (*run)(const Result *result, void *data);  // opens a search result as the launcher does
    // A source an answer draws on (query NULL), or a search Google ran for it
    // (title NULL; url is Google's page for it); NULL for none
    void (*source)(const char *title, const char *query, const char *url, void *data);
    // A step of the question's web research: a search for what (page false),
    // or a page read (page true; what is its address as shown, url the page),
    // done by via ("Google", or an MCP server as "Exa (mcp.exa.ai)"); failed:
    // why it did not get through, for the user, or NULL. The sources that
    // follow are what it found. NULL for none
    void (*research)(const char *what, const char *url, const char *via, bool page, const char *failed, void *data);
    // Starts an installed program (its desktop file) with these URIs, or
    // none (NULL), with a token that lets its window take the focus; false
    // when it cannot. NULL: started at once, without a token
    bool (*launch)(const char *desktop_file, const char *const *uris, void *data);
} ToolsHandler;

void tools_init(const ToolsHandler *handler, void *data);
JsonArray *tools_declarations(void);
void tools_execute(const char *name, JsonObject *args, ToolDone done, void *data);
void tools_execute_local(const char *name, JsonObject *args, ToolDone done, void *data);
bool tools_cancel_local(void);
bool tools_local_progress(guint *done, guint *total);
const char *tools_image_suffix(const char *path);
void tools_answer(bool allowed);
void tools_cancel(void);
// The system's name, as /etc/os-release gives it
char *tools_os_name(void);
// The installed programs for Gemini's prompt, a line: names and ids, as many
// as fit, then a pointer to list_apps
char *tools_apps_prompt(void);

// --- The web tools

typedef enum
{
    WEB_SEARCH,  // Google Search
    WEB_PAGE,    // URL context: reads the pages named in the question
} WebKind;

typedef enum
{
    WEB_OK,
    WEB_NOT_ALLOWED,  // the key's plan does not have it (Google Search on the free tier)
    WEB_QUOTA,        // used up for now
    WEB_FAILED,       // any other error
} WebOutcome;

typedef struct
{
    WebOutcome outcome;
    const char *body;   // Gemini's reply (generateContent's JSON) when WEB_OK
    const char *error;  // why not, in English, for Gemini
    gint64 retry_at;    // unix time the tool may be offered again; 0: it stays offered
} WebAnswer;

typedef void (*WebReply)(const WebAnswer *answer, void *data);
// Asks a Gemini model that can, with only that tool, and replies exactly once
typedef void (*WebAsk)(WebKind kind, const char *prompt, WebReply reply, void *data);

// Set by gemini.c, again for a new key; without it there are no web tools
void tools_set_web(WebAsk ask);
// Whether the tool is offered: it is not while Google refuses it
bool tools_web_available(WebKind kind);
// What the user typed, for the web tools: a site they named is theirs to read
void tools_user_said(const char *text);
// A new chat: what the user typed and what was read are forgotten
void tools_forget(void);

// --- The web through MCP servers (see mcp.h): their tools are offered with
// the others, named <server>_<tool>, and wait on the same card as read_page

typedef void (*ToolsReady)(void *data);
// Before a question: connects the MCP servers not connected yet (the first
// question only, or after a failure has rested), then ready; at once when
// there is nothing to do. A server that fails is skipped for a while, and
// the user told once
void tools_prepare(ToolsReady ready, void *data);
// The web tools offered now that search (search) or read pages (!search),
// comma-separated, the MCP servers' first (Google refuses its own on the
// free tier, which Run7 is made for); NULL for none
char *tools_web_names(bool search);
