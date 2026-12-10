// SPDX-License-Identifier: MIT
// Fuzz target: what Run7 makes of MCP servers' replies (src/mcp.c). The first
// byte picks: '0' a JSON reply, '1' a reply as server-sent events, '2' a
// tool's input schema, '3' a tools/call result, '4' a function name from two
// lines. The next byte, for '0' and '1', is the id looked for.

#include "engine.h"

#include "../../src/mcp.c"

static void check_schema(JsonObject *o, int depth)
{
    if (depth > MAX_DEPTH + 3)
        fuzz_fail("a converted schema is too deep");
    const char *type = string_member(o, "type", NULL);
    if (!known_type(type))
        fuzz_fail("a converted schema has no known type");
    JsonObject *properties = object_member(o, "properties");
    if (properties && json_object_get_size(properties) > MAX_PROPERTIES)
        fuzz_fail("too many properties");
    GList *values = properties ? json_object_get_values(properties) : NULL;
    for (GList *l = values; l; l = l->next)
    {
        if (!JSON_NODE_HOLDS_OBJECT((JsonNode *)l->data))
            fuzz_fail("a property is no schema");
        check_schema(json_node_get_object(l->data), depth + 1);
    }
    g_list_free(values);
    JsonObject *items = object_member(o, "items");
    if (items)
        check_schema(items, depth + 1);
    if (strcmp(type, "array") == 0 && !items)
        fuzz_fail("an array has no items");
    JsonArray *required = array_member(o, "required");
    for (guint i = 0; required && i < json_array_get_length(required); ++i)
    {
        if (!properties || !json_object_has_member(properties, string_at(required, i, "")))
            fuzz_fail("a required parameter is not a property");
    }
}

const char *const fuzz_seeds[] = {
    "0\x03{\"jsonrpc\":\"2.0\",\"id\":3,\"result\":{\"content\":[]}}",
    "0\x03[{\"jsonrpc\":\"2.0\",\"method\":\"x\"},{\"jsonrpc\":\"2.0\",\"id\":\"3\",\"error\":{\"code\":-32602,\"message\":\"m\"}}]",
    "1\x07event: message\r\ndata: {\"jsonrpc\":\"2.0\",\r\ndata: \"id\":7,\"result\":{}}\r\n\r\n",
    "1\x07: c\n\ndata:{\"id\":7,\"error\":{}}\rdata: x\n\n",
    "2{\"type\":\"object\",\"properties\":{\"q\":{\"anyOf\":[{\"type\":\"string\"},{\"type\":\"null\"}]},\"n\":{\"type\":[\"integer\",\"null\"],"
    "\"minimum\":1},\"u\":{\"type\":\"array\",\"items\":{\"type\":\"string\",\"enum\":[\"a\",2]}}},\"required\":[\"q\",\"z\"]}",
    "3{\"isError\":false,\"content\":[{\"type\":\"text\",\"text\":\"Title: A\\nURL: https://a.example/\"},{\"text\":\"{\\\"url\\\":"
    "\\\"https://b.example/\\\",\\\"title\\\":\\\"B\\\"}\"},{\"type\":\"resource_link\",\"uri\":\"http://10.0.0.1/\"},{\"type\":\"image\"}],"
    "\"structuredContent\":{\"link\":\"https://c.example\"}}",
    "4my server\nweb/search",
    NULL,
};
const char *const fuzz_dictionary[] = { "\"jsonrpc\"", "\"2.0\"", "\"id\"", "\"result\"", "\"error\"", "\"code\"", "\"message\"",
                                        "\"method\"", "data:", "data: ", "event: message", "\r\n", "\n\n", "\r", "\"type\"",
                                        "\"object\"", "\"array\"", "\"string\"", "\"null\"", "\"integer\"", "\"anyOf\"", "\"oneOf\"",
                                        "\"properties\"", "\"items\"", "\"required\"", "\"enum\"", "\"const\"", "\"minimum\"",
                                        "\"maxItems\"", "\"content\"", "\"text\"", "\"isError\"", "\"structuredContent\"",
                                        "\"resource\"", "\"resource_link\"", "\"uri\"", "\"url\"", "\"title\"", "Title: ",
                                        "URL: ", "https://", "http://", "\\u0000", "\\ud800", NULL };
const size_t fuzz_max_size = 4096;

void fuzz_init(void)
{
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (!size)
        return;
    const char *rest = (const char *)data + 1;
    gssize length = (gssize)size - 1;
    switch (data[0] % 5)
    {
        case 0:
        case 1:
        {
            if (!length)
                return;
            JsonNode *result = NULL;
            int code = 0;
            char *message = NULL;
            McpReplyKind kind = mcp_reply_parse(rest + 1, length - 1, data[0] % 5 == 1, (unsigned char)rest[0], &result, &code, &message);
            if ((kind == MCP_REPLY_RESULT) != (result != NULL))
                fuzz_fail("a result without its kind, or the kind without a result");
            if ((kind == MCP_REPLY_ERROR) != (message != NULL))
                fuzz_fail("an error without its message, or a message without an error");
            if (message && !g_utf8_validate(message, -1, NULL))
                fuzz_fail("an error's message is not UTF-8");
            if (result)
                json_node_unref(result);
            g_free(message);
            break;
        }
        case 2:
        {
            g_autoptr(JsonParser) p = json_parser_new();
            if (!json_parser_load_from_data(p, rest, length, NULL))
                return;
            JsonObject *o = mcp_schema_convert(json_parser_get_root(p));
            if (o)
            {
                if (strcmp(string_member(o, "type", ""), "object") != 0 || !object_member(o, "properties"))
                    fuzz_fail("the parameters are no object with properties");
                check_schema(o, 0);
                JsonNode *n = json_node_init_object(json_node_alloc(), o);
                g_autofree char *text = json_to_string(n, FALSE);
                json_node_unref(n);
                json_object_unref(o);
                if (!g_utf8_validate(text, -1, NULL))
                    fuzz_fail("a converted schema is not UTF-8");
            }
            break;
        }
        case 3:
        {
            g_autoptr(JsonParser) p = json_parser_new();
            if (!json_parser_load_from_data(p, rest, length, NULL))
                return;
            GPtrArray *sources = mcp_sources_new();
            bool is_error;
            g_autofree char *text = mcp_result_text(json_parser_get_root(p), 300, sources, &is_error);
            if (!g_utf8_validate(text, -1, NULL) || g_utf8_strlen(text, -1) > 360)
                fuzz_fail("a result's text is not UTF-8, or too long");
            if (sources->len > MCP_MAX_SOURCES)
                fuzz_fail("too many sources");
            for (guint i = 0; i < sources->len; ++i)
            {
                const WebSource *s = g_ptr_array_index(sources, i);
                g_autofree char *again = web_url_check(s->url, NULL);
                if (!again || strcmp(again, s->url) != 0 || !*s->title || strchr(s->title, '\n'))
                    fuzz_fail("a source is no public web address, or its title is no line");
            }
            g_ptr_array_unref(sources);
            break;
        }
        case 4:
        {
            g_autofree char *text = g_strndup(rest, (gsize)length);
            char *line = strchr(text, '\n');
            if (line)
                *line++ = '\0';
            g_autofree char *name = mcp_function_name(text, line ? line : "");
            size_t n = strlen(name);
            if (!n || n > 64 || (!g_ascii_isalpha(name[0]) && name[0] != '_'))
                fuzz_fail("a function name breaks Gemini's rules");
            for (const char *p = name; *p; ++p)
            {
                if (!g_ascii_isalnum(*p) && !strchr("_.:-", *p))
                    fuzz_fail("a function name has a character Gemini refuses");
            }
            break;
        }
    }
}
