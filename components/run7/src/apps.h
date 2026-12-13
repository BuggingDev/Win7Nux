// SPDX-License-Identifier: MIT
// Run7: the programs and System Settings pages of the menu, read from their
// .desktop files: only what the search needs, in the user's language.

#pragma once

#include "run7.h"

typedef struct
{
    char *id;    // desktop file id, such as org.kde.dolphin.desktop
    char *path;
    char *name, *generic, *comment, *icon, *exec;
    char *categories, *mime;  // as the file has them, ;-separated, or NULL
    // Folded for matching (see fold)
    char *f_name, *f_generic, *f_comment, *f_keywords, *f_exec;
    char **keyword_phrases;  // folded and trimmed when the app list is built
    bool setting;  // a System Settings page
} App;

// Loads them on the first call, and again when a folder of them changed
GPtrArray *apps_all(void);

// Lower case without accents, so "Ayarlar", "AYARLAR" and "ayarlar" match;
// Turkish dotless and dotted i fold to i
char *fold(const char *text);
// How well folded text matches a folded query: 0 for not at all, 100 for exactly
int match_text(const char *text, const char *query);
bool match_typo(const char *text, const char *query);
