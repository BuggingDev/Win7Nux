// SPDX-License-Identifier: MIT
// Test of the chat's blocks (src/chat.c, included to see them): it shows the
// newest two questions, each with what came of it. Build with
// cmake -DRUN7_TESTS=ON.

#include "../src/chat.c"

#include <stdio.h>

static int failed, total;

static void check(bool ok, const char *what)
{
    total++;
    if (!ok)
    {
        failed++;
        printf("FAIL %s\n", what);
    }
}

static void changed(void *data)
{
}

// The blocks, one letter each: P question, A answer, a activity, E error, N note, S sources, R research
static char *shape(void)
{
    GString *s = g_string_new(NULL);
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        g_string_append_c(s, "PAaENSR"[b->kind]);
    }
    return g_string_free(s, FALSE);
}

static Block *last_block(void)
{
    return chat.blocks->len ? g_ptr_array_index(chat.blocks, chat.blocks->len - 1) : NULL;
}

// The links of a block's segments, a line each
static char *links_of(Block *b)
{
    if (!b->parsed)
        block_parse(b);
    GString *s = g_string_new(NULL);
    for (guint i = 0; i < b->segments->len; ++i)
    {
        Segment *seg = g_ptr_array_index(b->segments, i);
        for (guint j = 0; seg->links && j < seg->links->len; ++j)
            g_string_append_printf(s, "%s\n", g_array_index(seg->links, Link, j).url);
    }
    return g_string_free(s, FALSE);
}

static bool is(const char *expected, const char *what)
{
    g_autofree char *now = shape();
    bool ok = strcmp(now, expected) == 0;
    if (!ok)
        printf("  %s: %s, not %s\n", what, now, expected);
    return ok;
}

static void question(const char *prompt, const char *answer)
{
    chat_add_prompt(prompt);
    chat_add_activity("Ran: ls", NULL);  // no icon: the icon theme is not under test
    chat_append_answer(answer);
    chat_end_answer();
}

// Where a block's first line is, from the chat's top left
static double line_y(Block *target)
{
    double top = MARGIN - chat.scroll;
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        if (b == target)
            return top + b->top + ((Segment *)g_ptr_array_index(b->segments, 0))->y + 2;
        top += b->height;
    }
    return -1;
}

// The icon theme is not under test
static void no_icons(void)
{
    for (guint i = 0; i < chat.blocks->len; ++i)
        g_clear_pointer(&((Block *)g_ptr_array_index(chat.blocks, i))->icon, g_free);
}

// With RUN7_SHOTS set to a folder, the chat as drawn, there as name.png
static void shot(const char *name)
{
    const char *dir = g_getenv("RUN7_SHOTS");
    if (!dir)
        return;
    int height = chat_height(560, 2000);
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 560, height);
    cairo_t *cr = cairo_create(surface);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_rectangle_int_t clip = { 0, 0, 560, height };
    chat_draw(cr, 0, 0, 560, height, &clip);
    g_autofree char *path = g_strdup_printf("%s/%s.png", dir, name);
    cairo_surface_write_to_png(surface, path);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

static const char *head_of(Block *b)
{
    if (!b->parsed)
        block_parse(b);
    return ((Segment *)g_ptr_array_index(b->segments, 0))->markup;
}

static const char *first_text(void)
{
    return ((Block *)g_ptr_array_index(chat.blocks, 0))->text->str;
}

int main(void)
{
    draw_init();
    draw_set_scale(1);
    chat_init(changed, NULL);
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 400);
    cairo_t *cr = cairo_create(surface);
    cairo_rectangle_int_t clip = { 0, 0, 600, 400 };

    chat_add_note("Ready.", 0x606060);
    question("one", "first answer");
    check(is("NPaA", "one question"), "one question shows with the note before it");
    question("two", "second answer");
    check(is("NPaAPaA", "two questions"), "two questions both show");
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);

    question("three", "third answer");
    check(is("PaAPaA", "three questions"), "a third question takes the place of the first");
    check(strcmp(first_text(), "two") == 0, "the second question is now first");
    check(((Block *)g_ptr_array_index(chat.blocks, 0))->top == 0, "the first block has no space above it");
    g_autofree char *last = chat_last_answer();
    check(last && strcmp(last, "third answer") == 0, "the last answer is still the newest");
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);

    // An error, and a question asked while an answer streams
    chat_add_prompt("four");
    chat_add_error("Gemini cannot be reached");
    check(is("PaAPE", "an error"), "an error stays with its question");
    chat_add_prompt("five");
    chat_append_answer("streaming…");
    chat_add_prompt("six");
    check(is("PAP", "while streaming"), "a question during an answer keeps that answer");
    check(chat.answer == NULL, "the streamed answer was ended, not left dangling");

    // A card belongs to no block
    chat_ask(CARD_DANGER, "Gemini wants to run this command:", "Deletes for good: x", "~ $ rm x");
    question("seven", "seventh");
    check(chat_asking() && is("PPaA", "with a card"), "a card stays while old questions go");
    chat_close_card();
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);

    // A new chat starts empty, and counts again
    chat_clear();
    check(chat_empty(), "a new chat is empty");
    question("eight", "eighth");
    check(is("PaA", "after clearing"), "a new chat's first question shows");

    // Sources go under the answer once the question is done: each once, web
    // addresses only, five of Google's searches at most
    chat_clear();
    chat_add_prompt("dolar kaç TL?");
    chat_add_activity("Searched the web", NULL);
    chat_add_source("bloomberght.com", "https://vertexaisearch.cloud.google.com/grounding-api-redirect/a");
    chat_add_source("bloomberght.com", "https://vertexaisearch.cloud.google.com/grounding-api-redirect/b");
    chat_add_source("local", "file:///etc/passwd");
    chat_add_source("script", "javascript:alert(1)");
    chat_add_source("A [link](https://evil.example/) *title*\nwith a new line", "https://example.com/");
    for (int i = 0; i < 7; ++i)
    {
        g_autofree char *query = g_strdup_printf("dolar kuru %d", i);
        g_autofree char *link = g_strdup_printf("https://www.google.com/search?q=dolar%%20kuru%%20%d", i);
        chat_add_search(query, link);
    }
    chat_append_answer("1 dolar 43,1 TL.");
    check(is("PaA", "sources wait"), "sources wait for the question's end");
    chat_end_question();
    check(is("PaAS", "sources"), "sources come under the answer");
    Block *sources = last_block();
    check(sources->sources->len == 2 + 5, "each source once, web addresses only, five searches at most");
    g_autofree char *links = links_of(sources);
    check(strstr(links, "https://vertexaisearch.cloud.google.com/grounding-api-redirect/a\nhttps://example.com/\n")
              && strstr(links, "https://www.google.com/search?q=dolar%20kuru%204\n") && !strstr(links, "evil.example")
              && !strstr(links, "file:") && !strstr(links, "javascript:"),
          "the sources and searches are links, a title's Markdown is not");
    Segment *line = g_ptr_array_index(sources->segments, 0);
    check(sources->segments->len == 2 && strstr(line->markup, "Sources:") && strstr(line->markup, "*title*")
              && !strchr(line->markup, '\n'),
          "a title shows as it is, on one line");
    check(strstr(((Segment *)g_ptr_array_index(sources->segments, 1))->markup, "Search Google:") != NULL, "Google's searches have their line");
    check(sources->icon != NULL, "the sources line has an icon");
    g_clear_pointer(&sources->icon, g_free);  // the icon theme is not under test
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);
    chat_end_question();
    check(is("PaAS", "once"), "a question's sources show once");

    // Only web and mail links open: a page Gemini read could plant others
    chat_add_prompt("links");
    chat_append_answer("[passwd](file:///etc/passwd), [app](kde.org), [run](javascript:x), [mail](mailto:a@b.org) and "
                       "[KDE](https://kde.org/) or https://example.com/x.");
    chat_end_question();
    check(is("PaASPA", "no sources"), "a question without sources has no sources line");
    g_autofree char *answer_links = links_of(last_block());
    check(strcmp(answer_links, "mailto:a@b.org\nhttps://kde.org/\nhttps://example.com/x\n") == 0, "only web and mail links open");
    check(openable("https://a.b", 11) && openable("HTTP://a.b", 10) && openable("mailto:x@y", 10) && !openable("file:///x", 9)
              && !openable("https://", 8),
          "what a click may open");

    // A new question flushes what an unfinished one found
    chat_add_source("kde.org", "https://kde.org/");
    chat_add_prompt("next");
    check(is("PASP", "flushed"), "sources of a stopped question show before the next");

    // A question's web research: a block of its own, closed at first; a click
    // on its line opens it to list each step, what it found under it
    chat_clear();
    chat_add_prompt("ada lovelace kimdir");
    chat_add_research("ada lovelace kimdir", NULL, "Google", false, "not in this API key's plan");
    chat_add_research("ada lovelace · ada lovelace biography", NULL, "Exa (mcp.exa.ai)", false, NULL);
    chat_add_source("Ada Lovelace - Wikipedia", "https://en.wikipedia.org/wiki/Ada_Lovelace");
    chat_add_source("Ada Lovelace | Britannica", "https://www.britannica.com/biography/Ada-Lovelace");
    chat_add_research("en.wikipedia.org/wiki/Ada_Lovelace", "https://en.wikipedia.org/wiki/Ada_Lovelace", "Exa (mcp.exa.ai)", true, NULL);
    chat_add_source("Ada Lovelace - Wikipedia", "https://en.wikipedia.org/wiki/Ada_Lovelace");
    chat_add_research("x", "file:///etc/passwd", "Jina (mcp.jina.ai)", true, "it did not answer");
    chat_append_answer("Ada Lovelace, ilk programcı.");
    chat_end_question();
    check(is("PRAS", "research"), "a question's research is one block, before the answer");
    Block *research = g_ptr_array_index(chat.blocks, 1);
    check(research->steps->len == 4 && !research->open && research->icon, "it has each step, is closed at first and has an icon");
    no_icons();
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);
    check(research->segments->len == 1 && strstr(head_of(research), "1 web search · 1 page read · 2 sources · 2 did not get through"),
          "closed, it is a line that sums it up");
    int closed = research->height;
    double ly = line_y(research);
    check(chat_hit(300, ly, NULL) == CHAT_TOGGLE && chat_hover(300, ly) && chat.hover_research == research,
          "its line, across the chat, opens and closes it");
    shot("research-closed-hover");
    check(chat_hit(300, ly + closed + 4, NULL) != CHAT_TOGGLE && chat_hover(300, ly + closed + 4) && !chat.hover_research,
          "below it is not");
    shot("research-closed");
    check(chat_toggle(300, ly) && research->open, "a click opens it");
    shot("research-open");
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);
    check(research->height > closed && research->segments->len == 1 + 4 + 2, "open, it lists the steps and what they found");
    g_autofree char *found = links_of(research);
    check(strcmp(found, "https://en.wikipedia.org/wiki/Ada_Lovelace\nhttps://www.britannica.com/biography/Ada-Lovelace\n"
                        "https://en.wikipedia.org/wiki/Ada_Lovelace\nhttps://en.wikipedia.org/wiki/Ada_Lovelace\n")
              == 0,
          "each step's sources are links under it, a page read links its page, an address that cannot open does not");
    const char *failure = ((Segment *)g_ptr_array_index(research->segments, research->segments->len - 1))->markup;
    check(strstr(failure, "Read x · Jina (mcp.jina.ai) — ") && strstr(failure, "it did not answer</span>"), "a failed step says why");
    check(strstr(((Segment *)g_ptr_array_index(research->segments, 1))->markup, "Searched “ada lovelace kimdir” · Google — ") != NULL,
          "a step says what it searched, and with what");
    check(line_y(research) == ly && !chat.stick, "the line stays where it was");
    check(chat_toggle(300, ly) && !research->open, "a second click closes it");
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);
    check(research->segments->len == 1 && research->height == closed, "closed again, it is one line");

    // One search says what it searched; Google's searches have their line; markup is text
    chat_add_prompt("<b>dolar</b> & TL");
    chat_add_research("<b>dolar</b> & TL", NULL, "Google", false, NULL);
    chat_add_search("dolar kuru", "https://www.google.com/search?q=dolar%20kuru");
    chat_add_source("bloomberght.com", "https://vertexaisearch.cloud.google.com/grounding-api-redirect/a");
    chat_end_question();
    check(is("PRASPRS", "one search"), "each question has its own research");
    research = g_ptr_array_index(chat.blocks, 5);
    no_icons();
    check(strstr(head_of(research), "Searched the web for “&lt;b&gt;dolar&lt;/b&gt; &amp; TL” · 1 source") != NULL,
          "one search is named on the line, as text");
    research->open = true;
    research->parsed = false;
    g_autofree char *google = links_of(research);
    check(strcmp(google, "https://vertexaisearch.cloud.google.com/grounding-api-redirect/a\nhttps://www.google.com/search?q=dolar%20kuru\n") == 0
              && strstr(((Segment *)g_ptr_array_index(research->segments, 3))->markup, "Search Google:"),
          "Google's searches show under its step");
    chat_draw(cr, 0, 0, 560, chat_height(560, 2000), &clip);

    // A search that never got through; a new question while one searches
    chat_add_prompt("x");
    chat_add_research("x", NULL, "Google", false, "not available now");
    check(strstr(head_of(last_block()), "The web search did not get through") != NULL, "a research that got nothing says so");
    chat_add_prompt("y");
    chat_add_research("y", NULL, "Google", false, NULL);
    check(is("PRPR", "a new question"), "a new question starts its own research");
    chat_clear();
    check(!chat.research && !chat.hover_research, "a new chat forgets the research");

    chat_clear();
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    printf("%d of %d passed\n", total - failed, total);
    return failed ? 1 : 0;
}
