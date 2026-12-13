// SPDX-License-Identifier: MIT
// Run7: its own settings (~/.config/run7/run7.conf) and what it reads of KDE's

#pragma once

#include "run7.h"

char *settings_get(const char *group, const char *key);
char **settings_get_list(const char *group, const char *key);
// The settings file's [Group] names
char **settings_groups(void);
bool settings_get_bool(const char *group, const char *key, bool fallback);
void settings_set(const char *group, const char *key, const char *value);
bool settings_set_checked(const char *group, const char *key, const char *value);
void settings_set_bool(const char *group, const char *key, bool value);
bool settings_set_list(const char *group, const char *key, const char *const *values, gsize count);
char *settings_export(gsize *length);
guint settings_import_count(const char *data);
bool settings_import(const char *data);

// A value of a KDE configuration file (kdeglobals, krunnerrc...), the user's
// file first, then the ones of XDG_CONFIG_DIRS
char *kde_read(const char *file, const char *group, const char *key);

typedef struct
{
    char *family;
    double points;
} KdeFont;

KdeFont kde_font(void);
char *kde_icon_theme(void);
char *kde_terminal(void);
