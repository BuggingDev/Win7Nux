// SPDX-License-Identifier: MIT
// Run7: the folder the user is in. When Run7 opens over an Explorer window,
// Explorer tells which folder that window shows and what is selected there, so
// Gemini can act on "this folder" and "these files".

#pragma once

#include "run7.h"

// Asks Explorer again, as Run7 opens: what was known is forgotten at once and
// the answer comes a moment later, when changed is called
void focus_refresh(void (*changed)(void *data), void *data);
// NULL when Run7 did not open over an Explorer window
const char *focus_folder(void);
// What is selected in it, local paths; never NULL
const char *const *focus_selected(void);
