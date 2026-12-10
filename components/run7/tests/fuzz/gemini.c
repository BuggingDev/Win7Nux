// SPDX-License-Identifier: MIT
// Fuzz target: what Run7 makes of Gemini's replies. The first byte picks the
// reader: '0' a streamed answer's event, '1' an error reply, '2' the model
// list, '3' a whole stream of server-sent events (the next byte sets the size
// of the pieces it comes in), '4' a web tool's reply (the next byte picks its
// HTTP status).

#include "engine.h"

#include "../../src/gemini.c"
#include "../../src/web.h"

// The tools are not under test
JsonArray *tools_declarations(void)
{
    return json_array_new();
}

void tools_execute(const char *name, JsonObject *args, ToolDone done, void *data)
{
}

void tools_cancel(void)
{
}

char *tools_os_name(void)
{
    return g_strdup("Linux");
}

void tools_set_web(WebAsk ask)
{
}

bool tools_web_available(WebKind kind)
{
    return kind == WEB_PAGE;
}

void tools_user_said(const char *text)
{
}

void tools_forget(void)
{
}

void tools_prepare(ToolsReady ready, void *data)
{
    ready(data);
}

char *tools_web_names(bool search)
{
    return search ? NULL : g_strdup("read_page");
}

char *tools_apps_prompt(void)
{
    return g_strdup("");
}

static int web_replies;

static void on_web_reply(const WebAnswer *answer, void *data)
{
    web_replies++;
    if (answer->outcome != WEB_OK && (!answer->error || answer->body))
        fuzz_fail("a refused web question has no reason, or has a body");
    if (answer->outcome == WEB_OK && !answer->body)
        fuzz_fail("an answered web question has no body");
}

static void on_text(const char *text, void *data)
{
    *(size_t *)data += strlen(text);
}

static GeminiHandler handler = { .text = on_text };
static size_t text_bytes;

const char *const fuzz_seeds[] = {
    "0{\"candidates\":[{\"content\":{\"role\":\"model\",\"parts\":[{\"text\":\"Hello\"},{\"text\":\" there\"}]},\"finishReason\":\"STOP\"}],"
    "\"usageMetadata\":{\"promptTokenCount\":3}}",
    "0{\"candidates\":[{\"content\":{\"parts\":[{\"thought\":true,\"text\":\"hm\"},{\"functionCall\":{\"name\":\"run_command\","
    "\"args\":{\"command\":\"uname -r\"},\"id\":\"c1\"},\"thoughtSignature\":\"abc\"}]}}]}",
    "0{\"promptFeedback\":{\"blockReason\":\"SAFETY\"}}",
    "0{\"candidates\":[{\"content\":{\"parts\":[{\"text\":7},{\"text\":null},{\"text\":[1]},\"x\",{\"functionCall\":\"no\"}]},"
    "\"finishReason\":5}]}",
    "1{\"error\":{\"code\":429,\"message\":\"Quota exceeded\",\"status\":\"RESOURCE_EXHAUSTED\",\"details\":[{\"@type\":"
    "\"type.googleapis.com/google.rpc.QuotaFailure\",\"violations\":[{\"quotaMetric\":\"m\",\"quotaId\":\"GenerateRequestsPerDayPerProject\"}]}]}}",
    "1{\"error\":{\"code\":400,\"message\":\"Function calling is not enabled for this model\"}}",
    "2{\"models\":[{\"name\":\"models/gemini-3.5-flash-lite\",\"supportedGenerationMethods\":[\"generateContent\",\"countTokens\"]},"
    "{\"name\":\"models/gemma-4-26b-a4b-it\",\"supportedGenerationMethods\":[\"generateContent\"]},{\"name\":5},{\"name\":\"x\"}]}",
    "3\x05" "data: {\"candidates\":[{\"content\":{\"role\":\"model\",\"parts\":[{\"text\":\"Hi\"}]}}]}\r\n\r\n"
    "data: {\"candidates\":[{\"content\":{\"parts\":[{\"text\":\" there\"}]},\r\ndata: \"finishReason\":\"STOP\"}]}\r\n\r\n: comment\n\n",
    // A search refused on the free tier: no quota named
    "4\x03{\"error\":{\"code\":429,\"message\":\"You exceeded your current quota.\",\"status\":\"RESOURCE_EXHAUSTED\",\"details\":"
    "[{\"@type\":\"type.googleapis.com/google.rpc.Help\",\"links\":[{\"url\":\"https://ai.google.dev/gemini-api/docs/rate-limits\"}]}]}}",
    "4\x02{\"error\":{\"code\":400,\"message\":\"Search Grounding is not supported for this model.\",\"status\":\"INVALID_ARGUMENT\"}}",
    "4\x00{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Plasma 6.8\"}]},\"groundingMetadata\":{\"webSearchQueries\":[\"plasma\"],"
    "\"groundingChunks\":[{\"web\":{\"uri\":\"https://kde.org/\",\"title\":\"kde.org\"}}]}}]}",
    NULL,
};
const char *const fuzz_dictionary[] = { "{", "}", "[", "]", ":", ",", "\"", "null", "true", "false", "0", "-1", "1e999",
                                        "\"candidates\"", "\"content\"", "\"parts\"", "\"text\"", "\"thought\"", "\"functionCall\"",
                                        "\"name\"", "\"args\"", "\"id\"", "\"finishReason\"", "\"promptFeedback\"", "\"blockReason\"",
                                        "\"error\"", "\"message\"", "\"details\"", "\"violations\"", "\"quotaId\"", "PerDay",
                                        "\"models\"", "\"supportedGenerationMethods\"", "\"generateContent\"", "models/", "\\u0000",
                                        "\\ud83d\\ude00", "data: ", "data:", "\r\n\r\n", "\n\n", "\r\n", "not supported",
                                        "\"groundingMetadata\"", "\"webSearchQueries\"", "\"groundingChunks\"", "\"web\"", "\"uri\"",
                                        "\"title\"", "\"urlContextMetadata\"", "\"urlMetadata\"", "URL_RETRIEVAL_STATUS_SUCCESS",
                                        "PerMinute", NULL };
const size_t fuzz_max_size = 8192;

void fuzz_init(void)
{
    g.handler = &handler;
    g.data = &text_bytes;
    g.unavailable = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g.models = g_ptr_array_new_with_free_func(g_free);
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (!size)
        return;
    g_autofree char *json = g_strndup((const char *)data + 1, size - 1);
    switch (data[0] % 5)
    {
        case 4:
        {
            // Without a key no other model is asked: each reply comes at once, once
            static const long statuses[] = { 200, 400, 403, 404, 429, 500, 503, 0 };
            Http http = { .kind = HTTP_WEB, .status = statuses[size > 1 ? data[1] % G_N_ELEMENTS(statuses) : 0] };
            http.data = g_string_new(size > 2 ? json + 1 : "");
            http.web = g_new0(WebCall, 1);
            http.web->kind = data[0] & 0x40 ? WEB_PAGE : WEB_SEARCH;
            http.web->prompt = g_strdup("q");
            http.web->reply = on_web_reply;
            if (data[0] & 0x80)
                http.error = g_strdup("Timeout was reached");
            web_replies = 0;
            web_done(&http);
            if (web_replies != 1)
                fuzz_fail("a web question was not answered exactly once");
            if (http.web)
                fuzz_fail("the web question was kept");
            if (http.status == 200 && !http.error)
            {
                WebResult *r = web_result_parse(http.data->str, (gssize)http.data->len);
                web_result_free(r);
            }
            g_string_free(http.data, TRUE);
            g_free(http.error);
            break;
        }
        case 3:
        {
            size_t piece = size > 1 ? 1 + data[1] % 64 : 1;
            Http http = { .kind = HTTP_STREAM, .data = g_string_new(NULL), .pending = g_string_new(NULL) };
            g.http = &http;
            g.parts = json_array_new();
            g.calls = json_array_new();
            for (size_t at = MIN(size, 2); at < size; at += piece)
            {
                if (!cut_events(&http, (const char *)data + at, MIN(piece, size - at)))
                    break;
            }
            // The events go out through the main loop, as in Run7
            while (g_main_context_iteration(NULL, FALSE))
                ;
            g.http = NULL;
            g_clear_pointer(&g.parts, json_array_unref);
            g_clear_pointer(&g.calls, json_array_unref);
            g_clear_pointer(&g.finish_reason, g_free);
            g_string_free(http.data, TRUE);
            g_string_free(http.pending, TRUE);
            break;
        }
        case 0:
        {
            g.parts = json_array_new();
            g.calls = json_array_new();
            handle_event(json);
            g_clear_pointer(&g.parts, json_array_unref);
            g_clear_pointer(&g.calls, json_array_unref);
            g_clear_pointer(&g.finish_reason, g_free);
            break;
        }
        case 1:
        {
            g_autoptr(JsonParser) parser = json_parser_new();
            JsonObject *error = object_member(parse_object(parser, json, -1), "error");
            // Without a model asked, it only reads
            const long statuses[] = { 429, 400, 404, 503 };
            for (size_t i = 0; i < G_N_ELEMENTS(statuses); ++i)
                retry_elsewhere(statuses[i], error);
            break;
        }
        case 2:
        {
            Http http = { .data = g_string_new(json) };
            GPtrArray *models = usable_models(&http);
            if (models)
                g_ptr_array_free(models, TRUE);
            g_string_free(http.data, TRUE);
            break;
        }
    }
}
