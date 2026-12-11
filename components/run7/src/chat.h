// SPDX-License-Identifier: MIT
// Run7: the conversation with Gemini under the search field: prompts, answers
// (Markdown), what the tools did, and the card that asks the user before
// something is deleted, overwritten or uninstalled: pale yellow as Windows 7's
// information bars, red when a slip could cost whole folders or the system.

#pragma once

#include "run7.h"

#include <cairo.h>

typedef enum
{
    CHAT_NONE,
    CHAT_ALLOW,
    CHAT_CANCEL,
    CHAT_LINK,
    CHAT_TOGGLE,  // the line of a question's web research: a click opens or closes it
} ChatHit;

void chat_init(void (*changed)(void *data), void *data);
void chat_use_actions(bool actions);
bool chat_showing_actions(void);
void chat_add_prompt(const char *text);
void chat_append_answer(const char *delta);
void chat_end_answer(void);
void chat_add_activity(const char *text, const char *icon);
// What the question's answer drew on, listed under it when the question is
// done: a source (a page's title or its site), or a search Google ran for it
// (url: Google's page for it). Only http and https addresses
void chat_add_source(const char *title, const char *url);
void chat_add_search(const char *query, const char *url);
// A step of the question's web research, in one block of its own: a line
// that says what was searched and found, which a click opens to list each
// step with its sources (closed at first, Windows 7's tree view triangle in
// front). A search for what (page false) or a page read (page true; what is
// the address as shown, url the page), done by via ("Google", or an MCP
// server); failed: why it did not get through, or NULL. The sources and
// searches added after it are listed under it as well
void chat_add_research(const char *what, const char *url, const char *via, bool page, const char *failed);
// The question is done: its sources go under its answer
void chat_end_question(void);
void chat_add_error(const char *text);
// Markdown, in a colour
void chat_add_note(const char *markdown, uint32_t color);
typedef enum
{
    CARD_PLAIN,    // a question
    CARD_WARNING,  // with what could be lost
    CARD_DANGER,   // red: Cancel is what Enter presses
} CardLevel;

// warning: a line each, or NULL
void chat_ask(CardLevel level, const char *title, const char *warning, const char *detail);
CardLevel chat_card_level(void);
// The button Enter presses, CHAT_ALLOW or CHAT_CANCEL; Tab and the arrows move it
ChatHit chat_card_focus(void);
void chat_card_move_focus(void);
void chat_close_card(void);
bool chat_asking(void);
int64_t chat_asking_ms(void);
void chat_clear(void);
bool chat_empty(void);
char *chat_last_answer(void);

int chat_height(int width, int max);
void chat_draw(cairo_t *cr, double x, double y, int width, int height, const cairo_rectangle_int_t *clip);
void chat_scroll(int steps);
// x, y from the chat's top left
ChatHit chat_hit(double x, double y, char **link);
// Opens or closes the research block whose line is at x, y; false when none is
bool chat_toggle(double x, double y);
bool chat_hover(double x, double y);  // true when what is under the pointer changed
void chat_relayout(void);
