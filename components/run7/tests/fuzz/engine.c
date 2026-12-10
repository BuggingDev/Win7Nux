// SPDX-License-Identifier: MIT
// A small coverage-guided fuzzer, for GCC without libFuzzer. The code under
// test is built with -fsanitize-coverage=trace-pc, which calls
// __sanitizer_cov_trace_pc in each of its basic blocks; an input that reaches
// a new edge, or an edge a new number of times, joins the corpus. Built with
// AddressSanitizer and UBSan, which catch the bugs. This file itself is not
// instrumented for coverage.
//
// fuzz-<target> [seconds] [inputs]   fuzz for that long (default 60)
// fuzz-<target> --run inputs         run these once (to reproduce)
// Inputs are files or folders of them; the first folder given also keeps the
// new inputs the run finds. A crashing input is saved as crash-<target> in
// the current folder.

#include "engine.h"

#include <glib.h>
#include <sanitizer/common_interface_defs.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAP_SIZE (1 << 16)
#define HANG_SECONDS 10

static uint8_t hits[MAP_SIZE];  // this run's edges
static uint8_t seen[MAP_SIZE];  // the hit count buckets all runs reached
static uintptr_t previous;
static GByteArray *current;     // the input being run
static char crash_file[256], hang_file[256];

__attribute__((no_sanitize_address, no_sanitize_undefined)) void __sanitizer_cov_trace_pc(void)
{
    uintptr_t here = (uintptr_t)__builtin_return_address(0);
    here = (here >> 4) ^ (here << 8);
    hits[(here ^ previous) & (MAP_SIZE - 1)]++;
    previous = here >> 1;
}

static uint8_t bucket(uint8_t n)
{
    return n >= 128 ? 128 : n >= 32 ? 64 : n >= 16 ? 32 : n >= 8 ? 16 : n >= 4 ? 8 : n == 3 ? 4 : n;
}

static bool novel(size_t *edges)
{
    bool found = false;
    for (size_t i = 0; i < MAP_SIZE; i += 8)
    {
        uint64_t word;
        memcpy(&word, hits + i, 8);
        if (!word)
            continue;
        for (size_t j = i; j < i + 8; ++j)
        {
            if (!hits[j])
                continue;
            uint8_t b = bucket(hits[j]);
            if (!(seen[j] & b))
            {
                if (!seen[j])
                    ++*edges;
                seen[j] |= b;
                found = true;
            }
        }
    }
    return found;
}

// Async-signal-safe: open and write only
static void save(const char *file)
{
    if (!current)
        return;
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    ssize_t ignored = write(fd, current->data, current->len);
    (void)ignored;
    close(fd);
    static const char note[] = "fuzz: the input is saved in ";
    ignored = write(2, note, sizeof note - 1);
    ignored = write(2, file, strlen(file));
    ignored = write(2, "\n", 1);
}

static void on_death(void)
{
    save(crash_file);
}

static void on_alarm(int sig)
{
    (void)sig;
    save(hang_file);
    static const char note[] = "fuzz: an input ran too long\n";
    ssize_t ignored = write(2, note, sizeof note - 1);
    (void)ignored;
    _exit(2);
}

void fuzz_fail(const char *what)
{
    fprintf(stderr, "fuzz: %s\n", what);
    save(crash_file);
    abort();
}

static void run(void)
{
    memset(hits, 0, sizeof hits);
    previous = 0;
    // A copy of the exact size, never NULL: a read past its end is one
    // AddressSanitizer sees
    uint8_t *copy = malloc(current->len);
    if (current->len)
        memcpy(copy, current->data, current->len);
    alarm(HANG_SECONDS);
    fuzz_one(copy, current->len);
    alarm(0);
    free(copy);
}

// --- Mutations

static const uint8_t Bytes[] = { 0, 1, 2, 0x7f, 0x80, 0xff, 0xfe, ' ', '\n', '\t', '\\', '*', '_', '`', '~', '[', ']', '(', ')',
                                 '"', '{', '}', ':', ',', '#', '|', '>', '-', '.', '/', '=', '<', '&', ';', '0', '9' };
static const uint32_t Words[] = { 0, 1, 2, 4, 8, 12, 16, 32, 64, 0x7f, 0x80, 0xff, 0x100, 0xffff, 0x10000, 0x7fffffff,
                                  0x80000000, 0xfffffffe, 0xffffffff, 0x3fffffff, 0x40000000 };

static guint pick(guint n)
{
    return n ? (guint)g_random_int_range(0, (gint32)n) : 0;
}

static void insert(GByteArray *b, guint at, const void *data, guint n)
{
    g_array_insert_vals((GArray *)b, at, data, n);
}

static void mutate(GByteArray *b, GPtrArray *corpus)
{
    guint len = b->len;
    switch (g_random_int_range(0, 12))
    {
        case 0:  // a bit
            if (len)
                b->data[pick(len)] ^= (uint8_t)(1u << pick(8));
            break;
        case 1:  // a byte
            if (len)
                b->data[pick(len)] = (uint8_t)g_random_int();
            break;
        case 2:  // a telling byte
            if (len)
                b->data[pick(len)] = Bytes[pick(G_N_ELEMENTS(Bytes))];
            break;
        case 3:  // new bytes
        {
            guint n = 1 + pick(8), at = pick(len + 1);
            uint8_t add[8];
            for (guint i = 0; i < n; ++i)
                add[i] = g_random_boolean() ? (uint8_t)g_random_int() : Bytes[pick(G_N_ELEMENTS(Bytes))];
            insert(b, at, add, n);
            break;
        }
        case 4:  // fewer bytes
            if (len)
            {
                guint at = pick(len), n = 1 + pick(MIN(16u, len - at));
                g_byte_array_remove_range(b, at, n);
            }
            break;
        case 5:  // a piece again, elsewhere
            if (len)
            {
                guint from = pick(len), n = 1 + pick(MIN(32u, len - from)), to = pick(len + 1);
                uint8_t piece[32];
                memcpy(piece, b->data + from, n);
                insert(b, to, piece, n);
            }
            break;
        case 6:  // a word of the target's language
        case 7:
            if (fuzz_dictionary[0])
            {
                guint count = 0;
                while (fuzz_dictionary[count])
                    ++count;
                const char *word = fuzz_dictionary[pick(count)];
                insert(b, pick(len + 1), word, (guint)strlen(word));
            }
            break;
        case 8:  // the start of this, the end of another
        {
            GByteArray *other = g_ptr_array_index(corpus, pick(corpus->len));
            guint at = pick(len + 1), from = pick(other->len + 1);
            g_byte_array_set_size(b, at);
            g_byte_array_append(b, other->data + from, other->len - from);
            break;
        }
        case 9:  // a byte nudged
            if (len)
                b->data[pick(len)] += (uint8_t)(g_random_int_range(-16, 17));
            break;
        case 10:  // a telling 32-bit number, either byte order
            if (len >= 4)
            {
                uint32_t w = Words[pick(G_N_ELEMENTS(Words))];
                if (g_random_boolean())
                    w = GUINT32_SWAP_LE_BE(w);
                memcpy(b->data + pick(len - 3), &w, 4);
            }
            break;
        case 11:  // a telling 16-bit number
            if (len >= 2)
            {
                uint16_t w = (uint16_t)Words[pick(G_N_ELEMENTS(Words))];
                if (g_random_boolean())
                    w = GUINT16_SWAP_LE_BE(w);
                memcpy(b->data + pick(len - 1), &w, 2);
            }
            break;
    }
}

static const char *corpus_dir;  // where new inputs are kept, for the next run

static void add(GPtrArray *corpus, const void *data, gsize size)
{
    GByteArray *b = g_byte_array_sized_new((guint)size);
    g_byte_array_append(b, data, (guint)size);
    g_ptr_array_add(corpus, b);
}

static void keep(const GByteArray *b)
{
    if (!corpus_dir)
        return;
    g_autofree char *hash = g_compute_checksum_for_data(G_CHECKSUM_SHA1, b->data, b->len);
    g_autofree char *file = g_build_filename(corpus_dir, hash, NULL);
    g_file_set_contents(file, (const char *)b->data, b->len, NULL);
}

// A file, or each file of a folder; the first folder keeps the new inputs
static void load(GPtrArray *inputs, const char *path)
{
    if (g_file_test(path, G_FILE_TEST_IS_DIR))
    {
        if (!corpus_dir)
            corpus_dir = path;
        GDir *dir = g_dir_open(path, 0, NULL);
        for (const char *name; dir && (name = g_dir_read_name(dir));)
        {
            g_autofree char *file = g_build_filename(path, name, NULL);
            if (g_file_test(file, G_FILE_TEST_IS_REGULAR))
                load(inputs, file);
        }
        if (dir)
            g_dir_close(dir);
        return;
    }
    g_autofree char *data = NULL;
    gsize size = 0;
    if (g_file_get_contents(path, &data, &size, NULL))
        add(inputs, data, MIN(size, fuzz_max_size));
}

int main(int argc, char **argv)
{
    const char *name = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
    snprintf(crash_file, sizeof crash_file, "crash-%s", name);
    snprintf(hang_file, sizeof hang_file, "hang-%s", name);
    __sanitizer_set_death_callback(on_death);
    signal(SIGALRM, on_alarm);
    current = g_byte_array_new();
    fuzz_init();

    GPtrArray *corpus = g_ptr_array_new_with_free_func((GDestroyNotify)g_byte_array_unref);
    if (argc > 1 && strcmp(argv[1], "--run") == 0)
    {
        for (int i = 2; i < argc; ++i)
            load(corpus, argv[i]);
        corpus_dir = NULL;
        for (guint i = 0; i < corpus->len; ++i)
        {
            GByteArray *input = g_ptr_array_index(corpus, i);
            g_byte_array_set_size(current, 0);
            g_byte_array_append(current, input->data, input->len);
            run();
        }
        printf("%s: ran %u inputs\n", name, corpus->len);
        g_ptr_array_free(corpus, TRUE);
        g_clear_pointer(&current, g_byte_array_unref);
        return 0;
    }

    int seconds = argc > 1 ? atoi(argv[1]) : 60;
    for (int i = 0; fuzz_seeds[i]; ++i)
        add(corpus, fuzz_seeds[i], strlen(fuzz_seeds[i]));
    for (int i = 2; i < argc; ++i)
        load(corpus, argv[i]);
    if (!corpus->len)
        add(corpus, "", 0);
    size_t edges = 0;
    guint seeds = corpus->len;
    for (guint i = 0; i < seeds; ++i)
    {
        GByteArray *seed = g_ptr_array_index(corpus, i);
        g_byte_array_set_size(current, 0);
        g_byte_array_append(current, seed->data, seed->len);
        run();
        novel(&edges);
    }
    printf("%s: %u seeds, %zu edges\n", name, seeds, edges);
    fflush(stdout);

    gint64 started = g_get_monotonic_time(), end = started + (gint64)seconds * G_USEC_PER_SEC, report = started;
    guint64 runs = 0;
    while (g_get_monotonic_time() < end)
    {
        GByteArray *base = g_ptr_array_index(corpus, pick(corpus->len));
        g_byte_array_set_size(current, 0);
        g_byte_array_append(current, base->data, base->len);
        for (guint n = 1u << pick(4); n > 0; --n)
            mutate(current, corpus);
        if (current->len > fuzz_max_size)
            g_byte_array_set_size(current, (guint)fuzz_max_size);
        run();
        ++runs;
        if (novel(&edges))
        {
            add(corpus, current->data, current->len);
            keep(current);
        }
        gint64 now = g_get_monotonic_time();
        if (now - report > 10 * G_USEC_PER_SEC)
        {
            report = now;
            printf("%s: %llu runs (%.0f/s), corpus %u, edges %zu\n", name, (unsigned long long)runs,
                   runs / ((now - started) / (double)G_USEC_PER_SEC), corpus->len, edges);
            fflush(stdout);
        }
    }
    printf("%s: done, %llu runs, corpus %u, edges %zu, no crash\n", name, (unsigned long long)runs, corpus->len, edges);
    // What LeakSanitizer finds at exit is no input's fault
    g_ptr_array_free(corpus, TRUE);
    g_clear_pointer(&current, g_byte_array_unref);
    return 0;
}
