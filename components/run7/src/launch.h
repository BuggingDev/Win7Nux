// SPDX-License-Identifier: MIT
// Run7: starting programs. Each runs in a systemd scope of its own, as KDE's
// launchers do, so it lives on when Run7 stops; the activation token lets it
// take the focus.

#pragma once

#include "run7.h"

bool launch_desktop(const char *path, const char *token);
// The same with files or addresses (NULL-terminated URIs, or NULL): the
// program's Exec line gets them as its field codes ask
bool launch_desktop_uris(const char *path, const char *const *uris, const char *token);
// A shell command line, run by sh in folder (NULL: the home folder)
bool launch_command(const char *command, const char *folder, const char *token);
// A file, folder or web address, with its default program
bool launch_uri(const char *uri, const char *token);
bool launch_document(const char *path, int position, const char *token);
bool launch_preview(const char *path, const char *token);
