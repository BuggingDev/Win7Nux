// SPDX-License-Identifier: MIT
// Run7's fuzz targets share a small coverage-guided fuzzer for GCC (see
// engine.c). Each target defines these.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void fuzz_init(void);
void fuzz_one(const uint8_t *data, size_t size);
extern const char *const fuzz_seeds[];       // NULL-terminated, used with any seed files given
extern const char *const fuzz_dictionary[];  // NULL-terminated pieces worth inserting
extern const size_t fuzz_max_size;

// For targets: a bug the sanitizers cannot see, such as a broken invariant
void fuzz_fail(const char *what);
