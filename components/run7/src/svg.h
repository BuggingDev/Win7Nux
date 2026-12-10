// SPDX-License-Identifier: MIT
// Run7: SVG pictures are drawn by a short-lived helper process (run7 --render)
// into PNG files in ~/.cache/run7, so librsvg never loads into the launcher.

#pragma once

#include "run7.h"

// Jobs, one per line:
//   I <svg> <png> <pixels>                  a whole picture, pixels square
//   F <svg> <prefix or -> <folder> <scale>  the nine pieces of a Plasma frame
void svg_queue(const char *job);
// The job waits for the helper or is being drawn
bool svg_pending(const char *job);
// Called after each batch of jobs the helper finished
void svg_listen(void (*done)(void *data), void *data);

// The helper's own main: reads jobs from stdin
int svg_main(void);

char *cache_path(const char *first, ...) G_GNUC_NULL_TERMINATED;
// The file exists and is at least as new as the source
bool cache_fresh(const char *file, const char *source);
