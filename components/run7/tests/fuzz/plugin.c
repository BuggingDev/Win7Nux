// SPDX-License-Identifier: MIT
// Fuzz target: the reader of Qt plugin metadata (ELF notes, CBOR). The first
// byte says what the rest is: odd, a note's description; even, a whole file.

#include "engine.h"

#include "../../src/plugin.c"

#include <sys/mman.h>

static int file = -1;

const char *const fuzz_seeds[] = { NULL };
const char *const fuzz_dictionary[] = { "KPlugin", "Description", "Description[tr]", "X-KDE-Keywords", "Keywords", "Name",
                                        "qt-project!", "\x7f" "ELF", "\xbf", "\xff", "\x9f", "\x7f", "\x5f", "\xfb", NULL };
const size_t fuzz_max_size = 64 * 1024;

static void take(const char *key, size_t key_length, const char *value, size_t value_length, void *data)
{
    // Each byte read, so AddressSanitizer checks the whole range
    size_t sum = 0;
    for (size_t i = 0; i < key_length; ++i)
        sum += (unsigned char)key[i];
    for (size_t i = 0; i < value_length; ++i)
        sum += (unsigned char)value[i];
    *(size_t *)data += sum;
}

void fuzz_init(void)
{
    file = memfd_create("fuzz-plugin", MFD_CLOEXEC);
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (!size)
        return;
    size_t sum = 0;
    if (data[0] & 1)
    {
        Walk w = { take, &sum };
        walk_note(data + 1, size - 1, &w);
    }
    else if (ftruncate(file, 0) == 0 && pwrite(file, data + 1, size - 1, 0) == (ssize_t)(size - 1))
    {
        metadata_from(file, take, &sum);
    }
}
