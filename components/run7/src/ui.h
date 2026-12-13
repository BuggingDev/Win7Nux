// SPDX-License-Identifier: MIT
// Run7: the launcher window. A search field on Windows 7's Start menu glass;
// under it the results, or with Tab the conversation with Gemini.

#pragma once

#include "run7.h"

// False without a Wayland compositor that has the layer-shell protocol
bool ui_init(void);
void ui_toggle(void);
void ui_show(void);
void ui_hide(void);
bool ui_open_workflow(const char *name);
// Loads what the first search needs, while the launcher is hidden
void ui_preload(void);
