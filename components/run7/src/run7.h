// SPDX-License-Identifier: MIT
// Run7: what every part shares. Debug output: G_MESSAGES_DEBUG=run7

#pragma once

#include <glib.h>
#include <stdbool.h>
#include <stdint.h>

// Milliseconds on the monotonic clock
static inline int64_t now_ms(void)
{
    return g_get_monotonic_time() / 1000;
}

static inline double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

// The user interface's words in the user's language (English or Turkish)
const char *T(const char *english);
void strings_init(void);
