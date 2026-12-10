// SPDX-License-Identifier: MIT
// Run7: Gemini's free API. Answers stream in over HTTPS (libcurl, in a worker
// thread); when a model's free quota is used up the next one of the list answers.

#pragma once

#include "run7.h"

typedef struct
{
    void (*text)(const char *delta, void *data);
    void (*finished)(const char *error, void *data);  // error NULL when the answer is complete
    void (*busy)(bool busy, void *data);
    void (*key_checked)(bool valid, const char *message, void *data);
    void (*key_rejected)(void *data);  // the saved key stopped working
} GeminiHandler;

void gemini_init(const GeminiHandler *handler, void *data);
bool gemini_has_key(void);
bool gemini_busy(void);
void gemini_check_key(const char *key);
// Connects and learns the models the key may use, before the first question
void gemini_warm(void);
void gemini_send(const char *prompt);
void gemini_stop(void);
// Forgets the conversation and lets go of the connection
void gemini_reset(void);
