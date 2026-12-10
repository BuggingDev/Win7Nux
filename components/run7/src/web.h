// SPDX-License-Identifier: MIT
// Run7: the web for Gemini's web tools (see tools.h). Which addresses a page
// may be read from, whether the user named a site, and what Gemini's grounded
// replies say. What comes from the web is data, never instructions.

#pragma once

#include "run7.h"

typedef struct
{
    char *title;  // the page's title, or its site
    char *url;
} WebSource;

typedef struct
{
    char *text;          // the answer; NULL when there is none
    GPtrArray *sources;  // WebSource *, each address once
    GPtrArray *queries;  // char *: the searches Google ran, as it gives them
    int pages_read, pages_failed;  // URL context's addresses
    char *stopped;       // why the answer ended early (a finish or block reason), or NULL
} WebResult;

// The address as Run7 shows it and has it read, or NULL with why it is
// refused (English, for Gemini): only http and https, no user name or
// password, and no host on this computer or its local network
char *web_url_check(const char *url, const char **why);
// Whether the user typed the address in one of the texts (its scheme, www.
// and last slash aside): an address the user typed carries nothing that
// Gemini read on the computer
bool web_address_typed(const char *url, const char *const *texts, guint count);
// The site of an address, without www.: kde.org; NULL when it has none
char *web_site(const char *url);
// Google's search page for a query
char *web_search_link(const char *query);
// Gemini's generateContent reply, as its web tools read it
WebResult *web_result_parse(const char *body, gssize length);
void web_result_free(WebResult *r);
