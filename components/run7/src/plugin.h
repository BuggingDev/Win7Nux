// SPDX-License-Identifier: MIT
// Run7: the metadata Qt 6 keeps in a plugin (KPluginMetaData's JSON, as CBOR
// in the ELF note "qt-project!"), read without loading the plugin. Plasma's
// settings modules keep their description and keywords only there.

#pragma once

#include "run7.h"

#include <stddef.h>

// A string of the metadata; neither is NUL-terminated
typedef void (*PluginStringFunc)(const char *key, size_t key_length, const char *value, size_t value_length, void *data);

// Calls func with each string of the metadata's top level and of its
// "KPlugin" object; false when the file has no metadata Run7 can read
bool plugin_metadata(const char *path, PluginStringFunc func, void *data);
