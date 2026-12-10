// SPDX-License-Identifier: MIT
// Run7: what a command Gemini wants to run could do. A command that only reads
// or makes something new runs at once (so do downloads into new files and
// installs from the configured repositories: the user asked that they never
// ask); one that changes or deletes things asks
// the user first, and the card turns red when a slip would cost whole folders,
// a disk or the system. It reads the command's text the way bash splits it, so
// it is a careful guess: anything it does not know is never counted as safe.

#pragma once

#include "run7.h"

typedef enum
{
    DANGER_NONE,    // nothing that deletes or destroys was found
    DANGER_DELETE,  // deletes, overwrites or uninstalls something
    DANGER_SEVERE,  // can delete whole folders, wipe a disk or break the system
} DangerLevel;

typedef struct
{
    DangerLevel level;
    bool admin;        // runs something as administrator
    bool safe;         // only reads, or makes something new where nothing is lost
    GString *reasons;  // what was found, a line each, in the user's language
    GString *missing;  // what a deletion names that is not there now, ", "-separated
} Danger;

// A bash command line, run in cwd: relative paths are read from there
void danger_rate(Danger *d, const char *command, const char *cwd);
void danger_clear(Danger *d);

// /, the home folder and what sits right in either, and the like: losing one
// of them wrecks the system or the user's files
bool danger_vital_path(const char *path);
// A file that may hold passwords or keys
bool danger_secret_path(const char *path);
// A package without which the system does not start or the desktop is gone
bool danger_vital_package(const char *name);
// The path as the user knows it: ~/Downloads rather than /home/user/Downloads
char *danger_display_path(const char *path);
