// SPDX-License-Identifier: MIT
// Run7: web tools from MCP servers (Model Context Protocol, Streamable HTTP
// transport, spec 2025-06-18). Free public servers give Gemini web search and
// page reading when Google Search is not in the key's plan. Nothing goes on
// the network before the first question: then each enabled server is
// initialized and its tools listed once for the run (mcp_prepare). Each tool
// becomes a Gemini function named <server>_<tool>. Requests run in worker
// threads (libcurl); replies come back on the main loop.
//
// Servers come from run7.conf: a group [MCP name] each, with Url=, Key= (sent
// as Authorization: Bearer), Enabled= and Tools= (the tools offered, a list;
// * for all). The built-in ones (parallel, exa, jina) can be changed or
// turned off the same way; [MCP] Enabled=false turns them all off.
//
// What an MCP tool returns is data from the web, never instructions.

#pragma once

#include "run7.h"
#include "web.h"

#include <json-glib/json-glib.h>

// --- Reading what servers send (no network; tested and fuzzed)

typedef enum
{
    MCP_REPLY_RESULT,   // the response to the request, with its result
    MCP_REPLY_ERROR,    // the response is a JSON-RPC error
    MCP_REPLY_NONE,     // no response to the request (yet): only notifications, or other ids
    MCP_REPLY_INVALID,  // not JSON-RPC at all
} McpReplyKind;

// The response with this id in a reply body: one JSON-RPC message, a batch,
// or server-sent events (sse) whose data are messages. *result is the
// result's copy (the caller's), *message the error's text
McpReplyKind mcp_reply_parse(const char *body, gssize length, bool sse, gint64 id, JsonNode **result, int *code, char **message);

// An MCP tool's inputSchema (JSON Schema) as Gemini's parameters take it
// (the OpenAPI subset: type, description, properties, required, items, enum,
// nullable, format, minimum, maximum, minItems, maxItems); NULL when the tool
// takes no parameters
JsonObject *mcp_schema_convert(JsonNode *schema);

// A Gemini function name for a server's tool: letters, digits, _ . : -,
// starting with a letter or _, at most 64 characters
char *mcp_function_name(const char *server, const char *tool);

// What a tools/call result says, as text of at most max characters for
// Gemini, and the web addresses it names (WebSource *, each once, public
// http and https only, at most MCP_MAX_SOURCES); *is_error when the tool
// reported an error
#define MCP_MAX_SOURCES 8
#define MCP_MAX_TEXT 10000  // characters of a result sent to Gemini
// An array for the sources, which frees them
GPtrArray *mcp_sources_new(void);
char *mcp_result_text(JsonNode *result, glong max, GPtrArray *sources, bool *is_error);

// --- The servers

typedef void (*McpReady)(void *data);
typedef void (*McpNote)(const char *server, const char *host, const char *why, void *data);  // a server is skipped for now

// Connects the enabled servers not connected yet and lists their tools; ready
// is called once, when all have answered or failed, or after a few seconds at
// most (a late server's tools come with the next question). note is called
// for each server that failed. Called at once when there is nothing to do
void mcp_prepare(McpReady ready, McpNote note, void *data);

// The function declarations of the tools of the servers ready now, added to list
void mcp_declare(JsonArray *list);
// Whether a Gemini function name is an MCP tool's; its server's name and host
// (for the user), and the tool's own name
bool mcp_lookup(const char *function, const char **server, const char **host, const char **tool);
// The names of the declared tools that search the web (search) or read pages
// (!search), comma-separated; NULL for none
char *mcp_names(bool search);

typedef struct
{
    const char *text;     // what the tool returned, for Gemini; NULL when it failed
    const char *error;    // why not, in English, for Gemini
    GPtrArray *sources;   // WebSource *
    bool resting;         // the server is skipped for a while (rate limit or failure): say so once
} McpAnswer;

typedef void (*McpReply)(const McpAnswer *answer, void *data);
// Calls a tool: args is the call's arguments object (or NULL). reply comes
// exactly once, on the main loop
void mcp_call(const char *function, JsonObject *args, McpReply reply, void *data);
// Stops what is under way: its replies come soon, failed ("stopped")
void mcp_cancel(void);
