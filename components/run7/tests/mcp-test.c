// SPDX-License-Identifier: MIT
// Test of src/mcp.c: JSON-RPC replies as JSON and as server-sent events,
// MCP input schemas as Gemini takes them, function names, and what Run7
// takes from tool results. With RUN7_MCP_MOCK set (and XDG_CONFIG_HOME
// pointing at a run7.conf with an [MCP mock] server, see tests/mcp-mock.py)
// it also makes a round trip: initialize, tools/list, tools/call.

#include "../src/mcp.h"
#include "../src/json.h"

#include <stdio.h>
#include <string.h>

static int failed, total;

static void check(bool ok, const char *what)
{
    total++;
    if (!ok)
    {
        failed++;
        printf("FAIL %s\n", what);
    }
}

// The kind, and the result's JSON or the error's message
static McpReplyKind reply(const char *body, bool sse, gint64 id, char **out)
{
    JsonNode *result = NULL;
    int code = 0;
    char *message = NULL;
    McpReplyKind kind = mcp_reply_parse(body, -1, sse, id, &result, &code, &message);
    *out = NULL;
    if (result)
    {
        *out = json_to_string(result, FALSE);
        json_node_unref(result);
        g_free(message);
    }
    else
    {
        *out = message;
    }
    return kind;
}

static void parse_replies(void)
{
    char *out;
    check(reply("{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"a\":1}}", false, 3, &out) == MCP_REPLY_RESULT && strcmp(out, "{\"a\":1}") == 0,
          "a JSON response");
    g_free(out);
    check(reply("{\"jsonrpc\":\"2.0\",\"id\":\"3\",\"result\":{}}", false, 3, &out) == MCP_REPLY_RESULT, "an id given as a string");
    g_free(out);
    check(reply("{\"jsonrpc\":\"2.0\",\"id\":4,\"result\":{}}", false, 3, &out) == MCP_REPLY_NONE && !out, "another id is not the response");
    check(reply("{\"jsonrpc\":\"2.0\",\"id\":3,\"error\":{\"code\":-32602,\"message\":\"Unknown tool\"}}", false, 3, &out) == MCP_REPLY_ERROR
              && strcmp(out, "Unknown tool") == 0,
          "a JSON-RPC error");
    g_free(out);
    check(reply("{\"jsonrpc\":\"2.0\",\"id\":3}", false, 3, &out) == MCP_REPLY_ERROR, "a response with neither result nor error");
    g_free(out);
    check(reply("[{\"jsonrpc\":\"2.0\",\"method\":\"notifications/message\"},{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"b\":2}}]", false, 3, &out)
              == MCP_REPLY_RESULT && strstr(out, "\"b\""),
          "a batch");
    g_free(out);
    check(reply("<html>Bad gateway</html>", false, 3, &out) == MCP_REPLY_INVALID, "HTML is no reply");
    check(reply("", false, 3, &out) == MCP_REPLY_INVALID, "an empty body is no reply");
    check(reply("[1,2]", false, 3, &out) == MCP_REPLY_INVALID, "numbers are no messages");
    // Server-sent events, as Exa and Jina send them
    check(reply("event: message\ndata: {\"result\":{\"c\":3},\"jsonrpc\":\"2.0\",\"id\":7}\n\n", true, 7, &out) == MCP_REPLY_RESULT
              && strstr(out, "\"c\""),
          "an event with the response");
    g_free(out);
    check(reply("event: message\r\ndata: {\"jsonrpc\":\"2.0\",\"method\":\"notifications/progress\",\"params\":{}}\r\n\r\n"
                ": a comment\r\nid: 5\r\ndata: {\"jsonrpc\":\"2.0\",\r\ndata: \"id\":7,\"result\":{\"d\":4}}\r\n\r\n",
                true, 7, &out)
              == MCP_REPLY_RESULT && strstr(out, "\"d\""),
          "CR LF events, a notification first, data over two lines");
    g_free(out);
    check(reply("data:{\"jsonrpc\":\"2.0\",\"id\":7,\"result\":{\"e\":5}}", true, 7, &out) == MCP_REPLY_RESULT,
          "the last event without its blank line, no space after the colon");
    g_free(out);
    check(reply("data: {\"jsonrpc\":\"2.0\",\"id\":7,\"result\":{\"e\":5}\r", true, 7, &out) == MCP_REPLY_NONE, "half an event is no reply yet");
    check(reply("data: {\"jsonrpc\":\"2.0\",\"id\":7,\"error\":{\"code\":-32000,\"message\":\"Rate limited\"}}\n\n", true, 7, &out)
              == MCP_REPLY_ERROR && strcmp(out, "Rate limited") == 0,
          "an error in an event");
    g_free(out);
    check(reply("event: ping\n\n", true, 7, &out) == MCP_REPLY_NONE, "events without data");
    check(reply("dataX: {\"jsonrpc\":\"2.0\",\"id\":7,\"result\":{}}\n\n", true, 7, &out) == MCP_REPLY_NONE, "only data lines carry data");
    // A NUL ends the body
    JsonNode *result = NULL;
    int code;
    char *message = NULL;
    const char body[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\0garbage";
    check(mcp_reply_parse(body, sizeof body - 1, false, 1, &result, &code, &message) == MCP_REPLY_RESULT, "a body with a NUL");
    if (result)
        json_node_unref(result);
    g_free(message);
}

static JsonObject *schema(const char *json, JsonParser *p)
{
    json_parser_load_from_data(p, json, -1, NULL);
    return mcp_schema_convert(json_parser_get_root(p));
}

static char *to_text(JsonObject *o)
{
    if (!o)
        return g_strdup("NULL");
    JsonNode *n = json_node_init_object(json_node_alloc(), o);
    char *text = json_to_string(n, FALSE);
    json_node_unref(n);
    return text;
}

static void convert(const char *json, const char *expected)
{
    g_autoptr(JsonParser) p = json_parser_new();
    JsonObject *o = schema(json, p);
    g_autofree char *got = to_text(o);
    if (o)
        json_object_unref(o);
    bool ok = strcmp(got, expected) == 0;
    if (!ok)
        printf("  %s\n  gave     %s\n  expected %s\n", json, got, expected);
    g_autofree char *what = g_strdup_printf("schema %.60s", json);
    check(ok, what);
}

static void schemas(void)
{
    // Exa's: $schema, minLength and additionalProperties go
    convert("{\"type\":\"object\",\"$schema\":\"http://json-schema.org/draft-07/schema#\",\"properties\":{\"query\":{\"type\":\"string\","
            "\"minLength\":1,\"description\":\"Query\"},\"numResults\":{\"type\":\"number\",\"minimum\":1,\"maximum\":100}},"
            "\"required\":[\"query\",\"query\",\"gone\"],\"additionalProperties\":false}",
            "{\"type\":\"object\",\"properties\":{\"query\":{\"type\":\"string\",\"description\":\"Query\"},\"numResults\":{\"type\":"
            "\"number\",\"minimum\":1.0,\"maximum\":100.0}},\"required\":[\"query\"]}");
    // Parallel's: anyOf with null, title and default go; arrays keep items
    convert("{\"properties\":{\"urls\":{\"items\":{\"type\":\"string\"},\"title\":\"Urls\",\"type\":\"array\",\"maxItems\":20},"
            "\"objective\":{\"anyOf\":[{\"type\":\"string\"},{\"type\":\"null\"}],\"default\":null,\"description\":\"What\"}},"
            "\"required\":[\"urls\"],\"type\":\"object\"}",
            "{\"type\":\"object\",\"properties\":{\"urls\":{\"type\":\"array\",\"items\":{\"type\":\"string\"},\"maxItems\":20},"
            "\"objective\":{\"type\":\"string\",\"description\":\"What\",\"nullable\":true}},\"required\":[\"urls\"]}");
    // Jina's: a string or an array of them, format uri goes
    convert("{\"type\":\"object\",\"properties\":{\"url\":{\"anyOf\":[{\"type\":\"string\",\"format\":\"uri\"},{\"type\":\"array\","
            "\"items\":{\"type\":\"string\"}}],\"description\":\"Page\"}},\"required\":[\"url\"]}",
            "{\"type\":\"object\",\"properties\":{\"url\":{\"type\":\"string\",\"description\":\"Page\"}},\"required\":[\"url\"]}");
    // Type lists, enums of strings only, const, a missing items, nesting
    convert("{\"type\":\"object\",\"properties\":{\"a\":{\"type\":[\"null\",\"integer\"],\"format\":\"int64\"},\"b\":{\"type\":\"string\","
            "\"enum\":[\"x\",1,\"y\"]},\"c\":{\"const\":\"only\"},\"d\":{\"type\":\"array\"},\"e\":{\"properties\":{\"f\":{\"type\":"
            "\"boolean\"}}},\"g\":{\"type\":\"integer\",\"enum\":[1,2]},\"h\":{\"type\":\"string\",\"format\":\"date-time\"}}}",
            "{\"type\":\"object\",\"properties\":{\"a\":{\"type\":\"integer\",\"nullable\":true,\"format\":\"int64\"},\"b\":{\"type\":"
            "\"string\",\"format\":\"enum\",\"enum\":[\"x\",\"y\"]},\"c\":{\"type\":\"string\",\"format\":\"enum\",\"enum\":[\"only\"]},"
            "\"d\":{\"type\":\"array\",\"items\":{\"type\":\"string\"}},\"e\":{\"type\":\"object\",\"properties\":{\"f\":{\"type\":"
            "\"boolean\"}}},\"g\":{\"type\":\"integer\"},\"h\":{\"type\":\"string\",\"format\":\"date-time\"}}}");
    // No parameters
    convert("{\"$schema\":\"http://json-schema.org/draft-07/schema#\",\"type\":\"object\",\"properties\":{}}", "NULL");
    convert("{\"type\":\"string\"}", "NULL");
    convert("[1]", "NULL");
    convert("{\"type\":\"object\",\"properties\":{\"x\":5,\"y\":{\"type\":\"wat\"}}}",
            "{\"type\":\"object\",\"properties\":{\"x\":{\"type\":\"string\"},\"y\":{\"type\":\"string\"}}}");
    // Deep nesting stops
    GString *deep = g_string_new("{\"type\":\"object\",\"properties\":{\"a\":");
    for (int i = 0; i < 50; ++i)
        g_string_append(deep, "{\"type\":\"array\",\"items\":");
    g_string_append(deep, "{\"type\":\"string\"}");
    for (int i = 0; i < 50; ++i)
        g_string_append_c(deep, '}');
    g_string_append(deep, "}}");
    g_autoptr(JsonParser) p = json_parser_new();
    JsonObject *o = schema(deep->str, p);
    g_autofree char *text = to_text(o);
    check(o && strlen(text) < 400, "a deep schema is cut short");
    if (o)
        json_object_unref(o);
    g_string_free(deep, TRUE);
}

static void names(void)
{
    struct
    {
        const char *server, *tool, *expected;
    } cases[] = {
        { "parallel", "web_search", "parallel_web_search" },
        { "exa", "web_search_exa", "exa_web_search_exa" },
        { "my server", "read/url!", "my_server_read_url_" },
        { "9lives", "x", "_9lives_x" },
        { "a", "tool.v2:fetch-page", "a_tool.v2:fetch-page" },
        { "ü", "ç", "_____" },
    };
    for (size_t i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_autofree char *got = mcp_function_name(cases[i].server, cases[i].tool);
        g_autofree char *what = g_strdup_printf("%s + %s is %s (gave %s)", cases[i].server, cases[i].tool, cases[i].expected, got);
        check(strcmp(got, cases[i].expected) == 0, what);
    }
    g_autofree char *tool = g_strnfill(100, 'x');
    g_autofree char *got = mcp_function_name("server", tool);
    check(strlen(got) == 64, "a name is 64 characters at most");
}

static char *result_of(const char *json, GPtrArray *sources, bool *is_error, glong max)
{
    g_autoptr(JsonParser) p = json_parser_new();
    json_parser_load_from_data(p, json, -1, NULL);
    return mcp_result_text(json_parser_get_root(p), max, sources, is_error);
}

static const char *source_url(GPtrArray *s, guint i)
{
    return i < s->len ? ((WebSource *)g_ptr_array_index(s, i))->url : "";
}

static const char *source_title(GPtrArray *s, guint i)
{
    return i < s->len ? ((WebSource *)g_ptr_array_index(s, i))->title : "";
}

static void results(void)
{
    bool is_error;
    // Exa's text: Title and URL lines
    g_autoptr(GPtrArray) s1 = mcp_sources_new();
    g_autofree char *t1 = result_of("{\"content\":[{\"type\":\"text\",\"text\":\"Title: USDTRY | 51.07\\nURL: https://exa.ai/library/x?quote=TRY\\n"
                                    "Highlights: ...\\n---\\nTitle: Google Finance\\nURL: https://www.google.com/finance/quote/USD-TRY\\n"
                                    "URL: http://192.168.1.1/admin\\nURL: javascript:alert(1)\"}]}",
                                    s1, &is_error, 10000);
    check(!is_error && strstr(t1, "51.07") && s1->len == 2 && strcmp(source_title(s1, 0), "USDTRY | 51.07") == 0
              && strcmp(source_url(s1, 1), "https://www.google.com/finance/quote/USD-TRY") == 0,
          "Exa's sources, without local or script addresses");
    // Parallel's: JSON in a text item, long excerpts cut
    g_autofree char *excerpt = g_strnfill(5000, 'e');
    g_autofree char *json = g_strdup_printf("{\"content\":[{\"text\":\"{\\\"results\\\":[{\\\"url\\\":\\\"https://endoflife.date/kde-plasma\\\","
                                            "\\\"title\\\":\\\"KDE Plasma | endoflife.date\\\",\\\"excerpts\\\":[\\\"%s\\\"]},"
                                            "{\\\"url\\\":\\\"https://kde.org/announcements/\\\"}]}\"}]}",
                                            excerpt);
    g_autoptr(GPtrArray) s2 = mcp_sources_new();
    g_autofree char *t2 = result_of(json, s2, &is_error, 10000);
    check(s2->len == 2 && strcmp(source_title(s2, 0), "KDE Plasma | endoflife.date") == 0 && strcmp(source_title(s2, 1), "kde.org") == 0,
          "Parallel's sources, a site for a missing title");
    check(g_utf8_strlen(t2, -1) < 2000 && strstr(t2, "endoflife.date"), "Parallel's long excerpt is cut");
    // The whole text is cut at max
    g_autoptr(GPtrArray) s3 = mcp_sources_new();
    g_autofree char *long_text = g_strdup_printf("{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}]}", excerpt);
    g_autofree char *t3 = result_of(long_text, s3, &is_error, 100);
    check(g_utf8_strlen(t3, -1) < 200 && strstr(t3, "cut"), "a long result is cut, and says so");
    // Errors, images, resources, links
    g_autoptr(GPtrArray) s4 = mcp_sources_new();
    g_autofree char *t4 = result_of("{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"Rate limit\"},{\"type\":\"image\",\"data\":\"AAA\"},"
                                    "{\"type\":\"resource_link\",\"uri\":\"https://a.example.com/x\",\"name\":\"A\"},"
                                    "{\"type\":\"resource\",\"resource\":{\"uri\":\"https://b.example.com/\",\"text\":\"B text\"}}]}",
                                    s4, &is_error, 10000);
    check(is_error && strstr(t4, "Rate limit") && strstr(t4, "an image") && !strstr(t4, "AAA") && strstr(t4, "B text") && s4->len == 2,
          "an error result, an image left out, links and resources");
    // structuredContent when there is no content
    g_autoptr(GPtrArray) s5 = mcp_sources_new();
    g_autofree char *t5 = result_of("{\"structuredContent\":{\"items\":[{\"link\":\"https://c.example.com/\",\"name\":\"C\"}]}}", s5, &is_error, 10000);
    check(strstr(t5, "c.example.com") && s5->len == 1 && strcmp(source_title(s5, 0), "C") == 0, "structured content");
    // Not UTF-8, and nothing
    g_autoptr(GPtrArray) s6 = mcp_sources_new();
    g_autofree char *t6 = result_of("{\"content\":[{\"type\":\"text\",\"text\":\"\\u00e7\\ud800x\"}]}", s6, &is_error, 10000);
    check(g_utf8_validate(t6, -1, NULL), "the text is UTF-8");
    g_autofree char *t7 = result_of("[]", s6, &is_error, 10000);
    check(t7 && !*t7 && !is_error, "no result is no text");
    // At most MCP_MAX_SOURCES
    GString *many = g_string_new("{\"content\":[{\"type\":\"text\",\"text\":\"");
    for (int i = 0; i < 20; ++i)
        g_string_append_printf(many, "URL: https://s%d.example.com/\\n", i);
    g_string_append(many, "\"}]}");
    g_autoptr(GPtrArray) s8 = mcp_sources_new();
    g_autofree char *t8 = result_of(many->str, s8, &is_error, 10000);
    check(s8->len == MCP_MAX_SOURCES, "sources are capped");
    g_string_free(many, TRUE);
}

// --- The round trip with tests/mcp-mock.py

static GMainLoop *loop;
static int notes;

static void on_ready(void *data)
{
    *(bool *)data = true;
    g_main_loop_quit(loop);
}

static void on_note(const char *server, const char *host, const char *why, void *data)
{
    printf("  note: %s (%s): %s\n", server, host, why);
    notes++;
}

typedef struct
{
    bool done;
    char *text, *error;
    guint sources;
    bool resting;
} Got;

static void on_reply(const McpAnswer *a, void *data)
{
    Got *g = data;
    g->done = true;
    g->text = g_strdup(a->text);
    g->error = g_strdup(a->error);
    g->sources = a->sources ? a->sources->len : 0;
    g->resting = a->resting;
    g_main_loop_quit(loop);
}

static Got call(const char *function, const char *args)
{
    g_autoptr(JsonParser) p = json_parser_new();
    json_parser_load_from_data(p, args, -1, NULL);
    Got g = { 0 };
    mcp_call(function, json_node_get_object(json_parser_get_root(p)), on_reply, &g);
    if (!g.done)
        g_main_loop_run(loop);
    return g;
}

static bool declared(const char *name, const char *needle)
{
    JsonArray *list = json_array_new();
    mcp_declare(list);
    bool found = false;
    for (guint i = 0; i < json_array_get_length(list); ++i)
    {
        JsonObject *d = object_at(list, i);
        if (g_strcmp0(string_member(d, "name", NULL), name) != 0)
            continue;
        JsonNode *n = json_node_init_object(json_node_alloc(), d);
        g_autofree char *text = json_to_string(n, FALSE);
        json_node_unref(n);
        found = !needle || strstr(text, needle);
        if (!found)
            printf("  %s\n", text);
    }
    json_array_unref(list);
    return found;
}

static void round_trip(void)
{
    loop = g_main_loop_new(NULL, FALSE);
    bool ready = false;
    gint64 start = g_get_monotonic_time();
    mcp_prepare(on_ready, on_note, &ready);
    if (!ready)
        g_main_loop_run(loop);
    printf("  prepared in %.2f s\n", (g_get_monotonic_time() - start) / 1e6);
    check(ready, "the servers were prepared");
    check(declared("mock_web_search", "\"required\":[\"query\"]"), "the mock's search is declared, its schema converted");
    check(declared("mock_fetch", NULL), "the mock's fetch (sent as events) is declared");
    check(!declared("mock_hidden", NULL), "a tool left out of Tools= is not declared");
    check(declared("mock_paged", NULL), "a tool of the second page of tools/list is declared");
    g_autofree char *names = mcp_names(true);
    check(names && strstr(names, "mock_web_search") && !strstr(names, "mock_fetch"), "search tools are named as such");
    check(notes == 1, "the broken server gives one note");
    Got g = call("mock_web_search", "{\"query\":\"dolar kaç TL\"}");
    check(g.text && strstr(g.text, "dolar kaç TL") && strstr(g.text, "session ok") && g.sources == 2, "a search's round trip");
    g_free(g.text);
    g_free(g.error);
    g = call("mock_fetch", "{\"url\":\"https://kde.org/\"}");
    check(g.text && strstr(g.text, "Plasma 6.8.4") && g.sources == 1, "a fetch answered as server-sent events");
    g_free(g.text);
    g_free(g.error);
    g = call("mock_web_search", "{\"query\":\"error please\"}");
    check(!g.text && g.error && strstr(g.error, "bad query") && !g.resting, "a tool's error result");
    g_free(g.text);
    g_free(g.error);
    g = call("mock_paged", "{}");
    check(!g.text && g.error && strstr(g.error, "Unknown") && !g.resting, "a JSON-RPC error");
    g_free(g.text);
    g_free(g.error);
    g = call("mock_web_search", "{\"query\":\"limit\"}");
    check(!g.text && g.resting && strstr(g.error, "rate limit"), "a rate limit rests the server");
    g_free(g.text);
    g_free(g.error);
    check(!declared("mock_web_search", NULL), "a resting server's tools are not declared");
    g = call("mock_web_search", "{\"query\":\"x\"}");
    check(!g.text && g.error, "a resting server's tools are not called");
    g_free(g.text);
    g_free(g.error);
    g_main_loop_unref(loop);
}

int main(void)
{
    parse_replies();
    schemas();
    names();
    results();
    if (g_getenv("RUN7_MCP_MOCK"))
        round_trip();
    printf("%d of %d checks failed\n", failed, total);
    return failed ? 1 : 0;
}
