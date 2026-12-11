// SPDX-License-Identifier: MIT
// Run7: reading JSON that may not have the expected shape. json-glib's own
// getters complain of missing members and give NULL for a string member that
// holds a number: these look first, and give the fallback instead.

#pragma once

#include <json-glib/json-glib.h>

// A document's top object: NULL when it does not parse, is empty or is no object
static inline JsonObject *parse_object(JsonParser *p, const char *data, gssize length)
{
    if (!json_parser_load_from_data(p, data, length, NULL))
        return NULL;
    JsonNode *root = json_parser_get_root(p);  // NULL for an empty document
    return root && JSON_NODE_HOLDS_OBJECT(root) ? json_node_get_object(root) : NULL;
}

static inline JsonObject *object_member(JsonObject *o, const char *name)
{
    JsonNode *n = o ? json_object_get_member(o, name) : NULL;
    return n && JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : NULL;
}

static inline JsonArray *array_member(JsonObject *o, const char *name)
{
    JsonNode *n = o ? json_object_get_member(o, name) : NULL;
    return n && JSON_NODE_HOLDS_ARRAY(n) ? json_node_get_array(n) : NULL;
}

static inline JsonObject *object_at(JsonArray *a, guint i)
{
    JsonNode *n = a && i < json_array_get_length(a) ? json_array_get_element(a, i) : NULL;
    return n && JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : NULL;
}

static inline const char *string_value(JsonNode *n, const char *fallback)
{
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : fallback;
}

static inline const char *string_member(JsonObject *o, const char *name, const char *fallback)
{
    return string_value(o ? json_object_get_member(o, name) : NULL, fallback);
}

static inline const char *string_at(JsonArray *a, guint i, const char *fallback)
{
    return string_value(a && i < json_array_get_length(a) ? json_array_get_element(a, i) : NULL, fallback);
}

static inline bool bool_member(JsonObject *o, const char *name, bool fallback)
{
    JsonNode *n = o ? json_object_get_member(o, name) : NULL;
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_BOOLEAN ? json_node_get_boolean(n) : fallback;
}

static inline gint64 int_member(JsonObject *o, const char *name, gint64 fallback)
{
    JsonNode *n = o ? json_object_get_member(o, name) : NULL;
    return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_INT64 ? json_node_get_int(n) : fallback;
}
