// SPDX-License-Identifier: MIT
// Fuzz target: Gemini's answers as the chat lays them out and draws them
// (Markdown to Pango markup). Markup Pango cannot parse is a bug here: the
// chat would show its tags.

#include "engine.h"

#include "../../src/draw.h"

#include <glib.h>
#include <pango/pango.h>
#include <stdio.h>

static PangoLayout *checked_markup(FontKind font, const char *markup, int width)
{
    if (!pango_parse_markup(markup, -1, 0, NULL, NULL, NULL, NULL))
    {
        fprintf(stderr, "markup Pango refuses: %s\n", markup);
        fuzz_fail("the chat made markup Pango cannot parse");
    }
    return draw_markup(font, markup, width);
}

#define draw_markup checked_markup
#include "../../src/chat.c"
#undef draw_markup

// The chat's icons are not under test
bool icon_paint(cairo_t *cr, const char *name, int size, double x, double y, double alpha)
{
    return false;
}

bool icon_exists(const char *name)
{
    return false;
}

static cairo_surface_t *surface;
static cairo_t *cr;

const char *const fuzz_seeds[] = {
    "\x05# Title\n\nSome **bold**, *italic*, __bold__, _italic_, ~~gone~~ and `code` with a [link](https://example.com) and "
    "https://bare.example/path?q=1.\n\n- one\n- two\n  - nested *x*\n1. first\n2. second\n\n> a quote\n> more\n\n"
    "```bash\n$ uname -r\n6.18 <b>&amp;\n```\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\n---\nline  \nbreak \\*not italic\\*\n",
    "\x04Your kernel is **6.18.58.1-microsoft-standard-WSL2**.\n\n```\n$ uname -r\n```",
    "\x01<b>not markup</b> & <i>x</i> &amp; &#x41; \"quotes\" 'single'",
    "\x02**unclosed *mixed _styles `code\n[broken](link\n***\n* * *\n#\n##### deep\n",
    NULL,
};
const char *const fuzz_dictionary[] = { "**", "*", "__", "_", "~~", "`", "```", "```\n", "\n", "\n\n", "# ", "## ", "> ", "- ",
                                        "* ", "1. ", "  ", "    ", "[", "](", ")", "](https://x.y/z)", "https://", "|", "|---|",
                                        "---", "\\", "<", ">", "&", "&amp;", "\"", "'", "\xc4\xb1", "\xe2\x80\x8b", "\t", NULL };
const size_t fuzz_max_size = 4096;

static void changed(void *data)
{
}

void fuzz_init(void)
{
    draw_init();
    draw_set_scale(1);
    chat_init(changed, NULL);
    surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 600, 200);
    cr = cairo_create(surface);
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (!size)
        return;
    // json-glib refuses an answer that is not UTF-8
    g_autofree char *text = g_utf8_make_valid((const char *)data + 1, (gssize)size - 1);
    chat_clear();
    // In two pieces, as a stream brings it
    glong chars = g_utf8_strlen(text, -1);
    const char *middle = g_utf8_offset_to_pointer(text, chars / 2);
    g_autofree char *first = g_strndup(text, (gsize)(middle - text));
    chat_append_answer(first);
    chat_append_answer(middle);
    chat_end_answer();
    // The first byte picks one of the other blocks to hold the text too
    switch (data[0] % 6)
    {
        case 5:
        {
            // Under the answer: a web page's title as a source, and a search
            chat_add_source(text, "https://example.com/a");
            chat_add_source(first, middle);
            chat_add_search(middle, "https://www.google.com/search?q=x");
            chat_add_search(text, text);
            chat_end_question();
            break;
        }
        case 0:
            // Three questions: the first goes from view
            chat_add_prompt(text);
            chat_add_prompt(first);
            chat_append_answer(middle);
            chat_add_prompt(text);
            break;
        case 1:
            chat_add_activity(text, "utilities-terminal");
            break;
        case 2:
            chat_add_note(text, 0x606060);
            break;
        case 3:
            chat_add_error(text);
            break;
        case 4:
        {
            // The first byte also picks the card's level, a warning or none,
            // and the button with the focus
            chat_ask((CardLevel)(data[0] / 6 % 3), text, data[0] & 0x40 ? first : NULL, text);
            if (data[0] & 0x80)
                chat_card_move_focus();
            if (chat_card_level() > CARD_DANGER || chat_card_focus() == CHAT_NONE)
                abort();
            break;
        }
    }
    int height = chat_height(560, 440);
    cairo_rectangle_int_t clip = { 0, 0, 600, 200 };
    chat_draw(cr, 0, 0, 560, MIN(height, 200), &clip);
    chat_scroll(2);
    char *link = NULL;
    chat_hit(30, 40, &link);
    g_free(link);
    chat_hover(30, 40);
    g_free(chat_last_answer());
    chat_close_card();
}
