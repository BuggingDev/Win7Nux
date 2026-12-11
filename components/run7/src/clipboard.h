// SPDX-License-Identifier: MIT
#pragma once

#include <glib.h>

char *clipboard_transform(const char *kind, const char *text, GError **error);
