// SPDX-License-Identifier: MIT
#pragma once

#include "run7.h"
#include <gio/gio.h>

bool content_is_pdf(const char *name);
GRegex *content_pattern(const char *text);
// The first matching line and its page (PDF) or line number (text).
char *content_find(int directory_fd, const char *name, GRegex *pattern, bool pdf,
    gint64 deadline_ms, GCancellable *cancel, guint *position);
