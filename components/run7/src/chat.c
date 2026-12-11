// SPDX-License-Identifier: MIT

#include "chat.h"

#include "draw.h"
#include "icons.h"
#include "settings.h"

#include <math.h>
#include <string.h>

#define MARGIN 12
#define CARD_MARGIN 8
#define CARD_PAD_X 10
#define CARD_PAD_Y 8
#define CARD_GAP 6
#define BUTTON_W 75
#define BUTTON_H 23
#define RENDER_DELAY_MS 40  // streamed text is laid out at most this often
#define GAP 6               // between paragraphs of an answer
#define INDENT 18           // list items
#define CODE_PAD 5
#define ICON_SPACE 22
#define STEP 40             // a scroll step
#define SHOWN_QUESTIONS 2   // questions in view, each with its answer
#define MAX_SOURCES 8       // sources shown under an answer
#define MAX_SEARCHES 5      // Google's searches shown with it, as Google asks
#define SOURCE_CHARS 48     // characters of a source's title shown
#define TOGGLE_SPACE 14     // the research line's open/close triangle
#define STEP_INDENT 14      // what a research step found, under it
#define STEP_GAP 2          // between the lines of a research block
#define MAX_STEPS 24        // research steps kept for a question
#define MAX_STEP_SOURCES 6  // sources listed under a research step
#define RESEARCH_CHARS 50   // characters of a search shown on the research line
#define STEP_CHARS 90       // characters of a search shown on its step's line

typedef enum
{
    B_PROMPT,
    B_ANSWER,
    B_ACTIVITY,
    B_ERROR,
    B_NOTE,
    B_SOURCES,   // what an answer drew on: sources, and the searches Google ran
    B_RESEARCH,  // the question's web searches and page reads, opened and closed by a click
} BlockKind;

typedef struct
{
    char *text;  // a source's title, or a search
    char *url;
    bool search;
} Source;

typedef struct
{
    char *what;    // the search, or the page's address as shown
    char *url;     // the page's, or NULL
    char *via;     // who did it: Google, or an MCP server
    char *failed;  // why it did not get through, or NULL
    bool page;
    GPtrArray *sources;  // Source *: what it found, and the searches Google ran for it
} Step;

typedef enum
{
    S_TEXT,
    S_CODE,
    S_ITEM,
    S_RULE,
    S_QUOTE,
} SegmentKind;

typedef struct
{
    int start, end;  // byte offsets in the laid out text
    char *url;
} Link;

typedef struct
{
    SegmentKind kind;
    FontKind font;
    char *markup;
    char *bullet;
    int indent;
    GArray *links;
    PangoLayout *layout;
    PangoLayout *bullet_layout;
    int y, height;
} Segment;

typedef struct
{
    BlockKind kind;
    GString *text;
    char *icon;
    uint32_t color;
    GPtrArray *sources;  // Source *: a sources block's
    GPtrArray *steps;    // Step *: a research block's
    bool open;           // a research block shows its steps
    GPtrArray *segments;
    bool parsed;
    int width;  // laid out for it, 0 for not laid out
    int height;
    int top, bottom;
} Block;

typedef struct
{
    GPtrArray *blocks;
    GPtrArray *sources;  // Source *: the question's, shown when it is done
    Block *answer;  // being streamed
    Block *research;  // the question's research block, while it is asked
    Block *hover_research;  // the research block whose line is under the pointer
    guint render;
    double scroll;
    bool stick;  // follows the newest text
    bool asking;
    int64_t asked_at;
    CardLevel card_level;
    char *card_title, *card_warning, *card_detail;
    PangoLayout *title_layout, *warning_layout, *detail_layout, *hint_layout, *allow_layout, *cancel_layout;
    int card_width, card_height;
    int hover;
    int focus;  // the button Enter presses
    // the last drawing's geometry
    int width, height, view_height, text_height;
    void (*changed)(void *data);
    void *changed_data;
} ChatLog;

static ChatLog logs[2];
static ChatLog *active_log = &logs[0];
#define chat (*active_log)

// --- Markdown to Pango markup

typedef struct
{
    GString *markup;
    GArray *links;
    int plain;  // bytes of text so far, for the links' places
} Builder;

static void put_text(Builder *b, const char *text, size_t length)
{
    g_autofree char *escaped = g_markup_escape_text(text, (gssize)length);
    g_string_append(b->markup, escaped);
    b->plain += (int)length;
}

static void put_link(Builder *b, const char *text, const char *url)
{
    Link link = { b->plain, 0, g_strdup(url) };
    g_string_append_printf(b->markup, "<span foreground=\"#%06x\" underline=\"single\">", COLOR_LINK);
    put_text(b, text, strlen(text));
    g_string_append(b->markup, "</span>");
    link.end = b->plain;
    g_array_append_val(b->links, link);
}

static void put_colored(Builder *b, const char *text, uint32_t color)
{
    g_string_append_printf(b->markup, "<span foreground=\"#%06x\">", color);
    put_text(b, text, strlen(text));
    g_string_append(b->markup, "</span>");
}

// What a click may open: web pages and mail. A link to anything else, such
// as a file or a program, could be planted by a web page Gemini read
static bool openable(const char *url, size_t length)
{
    return (length > 8 && g_ascii_strncasecmp(url, "https://", 8) == 0) || (length > 7 && g_ascii_strncasecmp(url, "http://", 7) == 0)
        || (length > 7 && g_ascii_strncasecmp(url, "mailto:", 7) == 0);
}

static const char *find(const char *p, const char *end, const char *marker)
{
    size_t n = strlen(marker);
    for (; p + n <= end; ++p)
    {
        if (memcmp(p, marker, n) == 0)
            return p;
    }
    return NULL;
}

static void inline_markdown(Builder *b, const char *p, const char *end, int depth)
{
    const char *start = p;
    while (p < end)
    {
        if (*p == '\\' && p + 1 < end && strchr("\\`*_{}[]()#+-.!~>|", p[1]))
        {
            put_text(b, p + 1, 1);
            p += 2;
            continue;
        }
        if (*p == '`')
        {
            const char *close = memchr(p + 1, '`', end - p - 1);
            if (close)
            {
                g_autofree char *tag = g_markup_printf_escaped("<span font_family=\"%s\" background=\"#eeeeee\">",
                                                               pango_font_description_get_family(draw_font(FONT_MONO)));
                g_string_append(b->markup, tag);
                put_text(b, p + 1, close - p - 1);
                g_string_append(b->markup, "</span>");
                p = close + 1;
                continue;
            }
        }
        if (depth < 4 && p + 1 < end && ((p[0] == '*' && p[1] == '*') || (p[0] == '_' && p[1] == '_') || (p[0] == '~' && p[1] == '~')))
        {
            char marker[3] = { p[0], p[1], 0 };
            const char *close = find(p + 2, end, marker);
            if (close && close > p + 2)
            {
                const char *tag = p[0] == '~' ? "s" : "b";
                g_string_append_printf(b->markup, "<%s>", tag);
                inline_markdown(b, p + 2, close, depth + 1);
                g_string_append_printf(b->markup, "</%s>", tag);
                p = close + 2;
                continue;
            }
        }
        if (depth < 4 && (*p == '*' || *p == '_') && p + 1 < end && !g_ascii_isspace(p[1])
            && (*p == '*' || p == start || !g_ascii_isalnum(p[-1])))
        {
            const char *q = p + 1;
            for (; q < end; ++q)
            {
                if (*q == *p && !g_ascii_isspace(q[-1]) && (q + 1 >= end || q[1] != *p) && (*p == '*' || q + 1 >= end || !g_ascii_isalnum(q[1])))
                    break;
            }
            if (q < end && q > p + 1)
            {
                g_string_append(b->markup, "<i>");
                inline_markdown(b, p + 1, q, depth + 1);
                g_string_append(b->markup, "</i>");
                p = q + 1;
                continue;
            }
        }
        if (*p == '[')
        {
            const char *middle = find(p + 1, end, "](");
            const char *close = middle ? memchr(middle + 2, ')', end - middle - 2) : NULL;
            if (middle && close && !openable(middle + 2, close - middle - 2))
            {
                // Shown as text: only web and mail links open
                inline_markdown(b, p + 1, middle, depth + 1);
                p = close + 1;
                continue;
            }
            if (middle && close)
            {
                Link link = { b->plain, 0, g_strndup(middle + 2, close - middle - 2) };
                g_string_append_printf(b->markup, "<span foreground=\"#%06x\" underline=\"single\">", COLOR_LINK);
                inline_markdown(b, p + 1, middle, depth + 1);
                g_string_append(b->markup, "</span>");
                link.end = b->plain;
                g_array_append_val(b->links, link);
                p = close + 1;
                continue;
            }
        }
        if ((end - p > 8 && strncmp(p, "https://", 8) == 0) || (end - p > 7 && strncmp(p, "http://", 7) == 0))
        {
            const char *q = p;
            while (q < end && !g_ascii_isspace(*q) && *q != '<' && *q != '>' && *q != '"')
                ++q;
            while (q > p && strchr(".,;:!?)", q[-1]))
                --q;  // a sentence's end is not the address's
            Link link = { b->plain, 0, g_strndup(p, q - p) };
            g_string_append_printf(b->markup, "<span foreground=\"#%06x\" underline=\"single\">", COLOR_LINK);
            put_text(b, p, q - p);
            g_string_append(b->markup, "</span>");
            link.end = b->plain;
            g_array_append_val(b->links, link);
            p = q;
            continue;
        }
        const char *q = p + 1;
        while (q < end && !strchr("\\`*_~[h", *q))
            ++q;
        put_text(b, p, q - p);
        p = q;
    }
}

static void link_free(gpointer data)
{
    g_free(((Link *)data)->url);
}

static void segment_free(gpointer data)
{
    Segment *s = data;
    g_free(s->markup);
    g_free(s->bullet);
    if (s->links)
        g_array_free(s->links, TRUE);
    g_clear_object(&s->layout);
    g_clear_object(&s->bullet_layout);
    g_free(s);
}

static Segment *add_segment(Block *block, SegmentKind kind, FontKind font, const char *text, size_t length, bool markdown)
{
    Segment *s = g_new0(Segment, 1);
    s->kind = kind;
    s->font = font;
    Builder b = { g_string_new(NULL), g_array_new(FALSE, TRUE, sizeof(Link)), 0 };
    g_array_set_clear_func(b.links, link_free);
    if (markdown)
        inline_markdown(&b, text, text + length, 0);
    else
        put_text(&b, text, length);
    s->markup = g_string_free(b.markup, FALSE);
    s->links = b.links;
    g_ptr_array_add(block->segments, s);
    return s;
}

static const char *skip_spaces(const char *s, int most)
{
    for (int i = 0; i < most && *s == ' '; ++i)
        ++s;
    return s;
}

static bool is_fence(const char *line)
{
    const char *s = skip_spaces(line, 3);
    return strncmp(s, "```", 3) == 0 || strncmp(s, "~~~", 3) == 0;
}

static bool is_rule(const char *line)
{
    const char *s = skip_spaces(line, 3);
    char c = *s;
    if (c != '-' && c != '*' && c != '_')
        return false;
    int count = 0;
    for (; *s; ++s)
    {
        if (*s == c)
            ++count;
        else if (*s != ' ')
            return false;
    }
    return count >= 3;
}

static int heading_level(const char *line)
{
    const char *s = skip_spaces(line, 3);
    int level = 0;
    while (s[level] == '#' && level < 7)
        ++level;
    return level >= 1 && level <= 6 && s[level] == ' ' ? level : 0;
}

// "- item", "* item", "+ item", "1. item": the bullet and where the text starts
static const char *list_item(const char *line, char **bullet, int *depth)
{
    int spaces = 0;
    while (line[spaces] == ' ')
        ++spaces;
    const char *s = line + spaces;
    if ((*s == '-' || *s == '*' || *s == '+') && s[1] == ' ')
    {
        if (bullet)
            *bullet = g_strdup("•");
        if (depth)
            *depth = spaces / 2;
        return s + 2;
    }
    int digits = 0;
    while (g_ascii_isdigit(s[digits]) && digits < 9)
        ++digits;
    if (digits > 0 && (s[digits] == '.' || s[digits] == ')') && s[digits + 1] == ' ')
    {
        if (bullet)
            *bullet = g_strndup(s, digits + 1);
        if (depth)
            *depth = spaces / 2;
        return s + digits + 2;
    }
    return NULL;
}

static bool blank(const char *line)
{
    for (; *line; ++line)
    {
        if (!g_ascii_isspace(*line))
            return false;
    }
    return true;
}

static bool block_start(const char *line)
{
    const char *s = skip_spaces(line, 3);
    return is_fence(line) || heading_level(line) || is_rule(line) || *s == '|' || *s == '>' || list_item(line, NULL, NULL);
}

static void parse_markdown(Block *block, const char *text)
{
    g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
    for (char **l = lines; *l; ++l)
        g_strchomp(*l);
    for (int i = 0; lines[i];)
    {
        const char *line = lines[i];
        if (blank(line))
        {
            ++i;
            continue;
        }
        if (is_fence(line))
        {
            GString *code = g_string_new(NULL);
            for (++i; lines[i] && !is_fence(lines[i]); ++i)
            {
                g_string_append(code, lines[i]);
                g_string_append_c(code, '\n');
            }
            if (lines[i])
                ++i;
            if (code->len && code->str[code->len - 1] == '\n')
                g_string_truncate(code, code->len - 1);
            add_segment(block, S_CODE, FONT_MONO, code->str, code->len, false);
            g_string_free(code, TRUE);
            continue;
        }
        int level = heading_level(line);
        if (level)
        {
            const char *s = strchr(line, ' ') + 1;
            add_segment(block, S_TEXT, level <= 2 ? FONT_HEADING : FONT_BOLD, s, strlen(s), true);
            ++i;
            continue;
        }
        if (is_rule(line))
        {
            add_segment(block, S_RULE, FONT_BASE, "", 0, false);
            ++i;
            continue;
        }
        const char *s = skip_spaces(line, 3);
        if (*s == '|')
        {
            // A table: shown as it is, in fixed width letters
            GString *table = g_string_new(NULL);
            for (; lines[i] && *skip_spaces(lines[i], 3) == '|'; ++i)
            {
                g_string_append(table, skip_spaces(lines[i], 3));
                g_string_append_c(table, '\n');
            }
            g_string_truncate(table, table->len - 1);
            add_segment(block, S_CODE, FONT_MONO, table->str, table->len, false);
            g_string_free(table, TRUE);
            continue;
        }
        if (*s == '>')
        {
            GString *quote = g_string_new(NULL);
            for (; lines[i] && *skip_spaces(lines[i], 3) == '>'; ++i)
            {
                const char *q = skip_spaces(lines[i], 3) + 1;
                if (*q == ' ')
                    ++q;
                if (quote->len)
                    g_string_append_c(quote, ' ');
                g_string_append(quote, q);
            }
            add_segment(block, S_QUOTE, FONT_BASE, quote->str, quote->len, true);
            g_string_free(quote, TRUE);
            continue;
        }
        char *bullet = NULL;
        int depth = 0;
        const char *item = list_item(line, &bullet, &depth);
        if (item)
        {
            GString *text_of_item = g_string_new(item);
            for (++i; lines[i] && !blank(lines[i]) && !block_start(lines[i]) && lines[i][0] == ' '; ++i)
            {
                g_string_append_c(text_of_item, ' ');
                g_string_append(text_of_item, g_strchug(lines[i]));
            }
            Segment *seg = add_segment(block, S_ITEM, FONT_BASE, text_of_item->str, text_of_item->len, true);
            seg->bullet = bullet;
            seg->indent = INDENT * (1 + MIN(depth, 4));
            g_string_free(text_of_item, TRUE);
            continue;
        }
        GString *paragraph = g_string_new(g_strchug((char *)line));
        for (++i; lines[i] && !blank(lines[i]) && !block_start(lines[i]); ++i)
        {
            // Two spaces or \ at a line's end break it; other line ends are spaces
            bool hard = g_str_has_suffix(lines[i - 1], "  ") || g_str_has_suffix(paragraph->str, "\\");
            if (g_str_has_suffix(paragraph->str, "\\"))
                g_string_truncate(paragraph, paragraph->len - 1);
            g_string_append_c(paragraph, hard ? '\n' : ' ');
            g_string_append(paragraph, g_strchug(lines[i]));
        }
        add_segment(block, S_TEXT, FONT_BASE, paragraph->str, paragraph->len, true);
        g_string_free(paragraph, TRUE);
    }
}

// --- Sources: what an answer drew on, under it

static void source_free(gpointer data)
{
    Source *s = data;
    g_free(s->text);
    g_free(s->url);
    g_free(s);
}

// Its first characters, with … when there were more
static char *shorten(const char *text, glong most)
{
    if (g_utf8_strlen(text, -1) <= most)
        return g_strdup(text);
    g_autofree char *start = g_utf8_substring(text, 0, most - 1);
    return g_strconcat(g_strchomp(start), "…", NULL);
}

// Text from the web or from a tool as one line
static char *one_line(const char *text)
{
    char *line = g_utf8_make_valid(text, -1);
    for (char *p = line; *p; ++p)
    {
        if ((unsigned char)*p < ' ')
            *p = ' ';
    }
    return line;
}

static Source *source_new(const char *text, const char *url, bool search)
{
    Source *s = g_new0(Source, 1);
    s->text = one_line(text);
    s->url = g_strdup(url);
    s->search = search;
    return s;
}

static Builder builder_new(void)
{
    Builder b = { g_string_new(NULL), g_array_new(FALSE, TRUE, sizeof(Link)), 0 };
    g_array_set_clear_func(b.links, link_free);
    return b;
}

// The built line becomes a segment of the block; an empty one is dropped
static void builder_segment(Block *block, Builder *b, int indent)
{
    if (!b->plain)
    {
        g_string_free(b->markup, TRUE);
        g_array_free(b->links, TRUE);
        return;
    }
    Segment *seg = g_new0(Segment, 1);
    seg->kind = S_TEXT;
    seg->font = FONT_BASE;
    seg->markup = g_string_free(b->markup, FALSE);
    seg->links = b->links;
    seg->indent = indent;
    g_ptr_array_add(block->segments, seg);
}

// "label a · b · c": sources (search false) or Google's searches, as links
static void put_sources(Builder *b, const GPtrArray *sources, const char *label, bool search)
{
    for (guint i = 0; i < sources->len; ++i)
    {
        Source *s = g_ptr_array_index(sources, i);
        if (s->search != search)
            continue;
        const char *gap = b->plain ? " · " : label;
        put_text(b, gap, strlen(gap));
        if (!search)
        {
            g_autofree char *shown = shorten(s->text, SOURCE_CHARS);
            put_link(b, shown, s->url);
        }
        else
        {
            put_link(b, s->text, s->url);  // as Google gave it
        }
    }
}

// "Sources: a · b · c" or "Search Google: x · y", built here: a web page's
// title is never read as Markdown
static void sources_line(Block *block, const char *label, bool search)
{
    Builder b = builder_new();
    put_sources(&b, block->sources, label, search);
    builder_segment(block, &b, 0);
}

// --- Research: the question's web searches and page reads

static void step_free(gpointer data)
{
    Step *s = data;
    g_free(s->what);
    g_free(s->url);
    g_free(s->via);
    g_free(s->failed);
    g_ptr_array_unref(s->sources);
    g_free(s);
}

static void put_count(GString *line, guint n, const char *one, const char *many)
{
    if (line->len)
        g_string_append(line, " · ");
    if (n == 1)
        g_string_append(line, one);
    else
        g_string_append_printf(line, many, n);
}

// A translated "... %s ..." with text, as a link when it has an address
static void put_format(Builder *b, const char *format, const char *text, const char *url)
{
    const char *at = strstr(format, "%s");
    if (!at)
    {
        put_text(b, format, strlen(format));
        return;
    }
    put_text(b, format, (size_t)(at - format));
    if (url)
        put_link(b, text, url);
    else
        put_text(b, text, strlen(text));
    put_text(b, at + 2, strlen(at + 2));
}

// Its line, then, when it is open, each step with what it found, built
// here: what the web gave is never read as Markdown
static void research_parse(Block *block)
{
    guint searches = 0, pages = 0, failures = 0;
    const Step *first = NULL;
    g_autoptr(GHashTable) found = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < block->steps->len; ++i)
    {
        const Step *s = g_ptr_array_index(block->steps, i);
        if (s->failed)
        {
            ++failures;
            continue;
        }
        if (s->page)
            ++pages;
        else if (!searches++)
            first = s;
        for (guint j = 0; j < s->sources->len; ++j)
        {
            const Source *source = g_ptr_array_index(s->sources, j);
            if (!source->search)
                g_hash_table_add(found, source->url);
        }
    }
    GString *line = g_string_new(NULL);
    if (searches == 1 && !pages)
    {
        g_autofree char *what = shorten(first->what, RESEARCH_CHARS);
        g_string_append_printf(line, T("Searched the web for “%s”"), what);
    }
    else if (searches || pages)
    {
        if (searches)
            put_count(line, searches, T("1 web search"), T("%u web searches"));
        if (pages)
            put_count(line, pages, T("1 page read"), T("%u pages read"));
    }
    else
    {
        g_string_append(line, T("The web search did not get through"));
    }
    guint sources = g_hash_table_size(found);
    if (sources)
        put_count(line, sources, T("1 source"), T("%u sources"));
    if (failures && (searches || pages))
        put_count(line, failures, T("1 did not get through"), T("%u did not get through"));
    Builder head = builder_new();
    put_text(&head, line->str, line->len);
    g_string_free(line, TRUE);
    builder_segment(block, &head, TOGGLE_SPACE);
    if (!block->open)
        return;
    g_autofree char *searched = g_strconcat(T("Search Google:"), " ", NULL);
    for (guint i = 0; i < block->steps->len; ++i)
    {
        const Step *s = g_ptr_array_index(block->steps, i);
        Builder b = builder_new();
        if (s->page)
        {
            put_format(&b, T("Read %s"), s->what, s->url);
        }
        else
        {
            g_autofree char *what = shorten(s->what, STEP_CHARS);
            put_format(&b, T("Searched “%s”"), what, NULL);
        }
        if (*s->via)
        {
            put_text(&b, " · ", strlen(" · "));
            put_text(&b, s->via, strlen(s->via));
        }
        if (s->failed)
        {
            put_text(&b, " — ", strlen(" — "));
            put_colored(&b, s->failed, COLOR_ERROR);
        }
        builder_segment(block, &b, TOGGLE_SPACE);
        Builder sources_of = builder_new();
        put_sources(&sources_of, s->sources, "", false);
        builder_segment(block, &sources_of, TOGGLE_SPACE + STEP_INDENT);
        Builder searches_of = builder_new();
        put_sources(&searches_of, s->sources, searched, true);
        builder_segment(block, &searches_of, TOGGLE_SPACE + STEP_INDENT);
    }
}

// --- Blocks

static bool iconed(const Block *b)
{
    return b->kind == B_ACTIVITY || b->kind == B_SOURCES || b->kind == B_RESEARCH;
}

static void block_parse(Block *block)
{
    if (block->segments)
        g_ptr_array_set_size(block->segments, 0);
    else
        block->segments = g_ptr_array_new_with_free_func(segment_free);
    const char *text = block->text->str;
    switch (block->kind)
    {
        case B_PROMPT:
            add_segment(block, S_TEXT, FONT_TITLE, text, block->text->len, false);
            break;
        case B_ERROR:
        case B_ACTIVITY:
            add_segment(block, S_TEXT, FONT_BASE, text, block->text->len, false);
            break;
        case B_NOTE:
        case B_ANSWER:
            parse_markdown(block, text);
            break;
        case B_SOURCES:
        {
            g_autofree char *sources = g_strconcat(T("Sources:"), " ", NULL);
            g_autofree char *searches = g_strconcat(T("Search Google:"), " ", NULL);
            sources_line(block, sources, false);
            sources_line(block, searches, true);
            break;
        }
        case B_RESEARCH:
            research_parse(block);
            break;
    }
    block->parsed = true;
    block->width = 0;
}

static void block_layout(Block *block, int width)
{
    if (!block->parsed)
        block_parse(block);
    if (block->width == width)
        return;
    block->width = width;
    int y = 0;
    int base = width - 2 * MARGIN - (iconed(block) ? ICON_SPACE : 0);
    for (guint i = 0; i < block->segments->len; ++i)
    {
        Segment *s = g_ptr_array_index(block->segments, i);
        g_clear_object(&s->layout);
        g_clear_object(&s->bullet_layout);
        int avail = MAX(20, base - s->indent - (s->kind == S_CODE ? 2 * CODE_PAD : 0) - (s->kind == S_QUOTE ? 12 : 0));
        if (s->kind == S_RULE)
        {
            s->height = 9;
        }
        else
        {
            s->layout = draw_markup(s->font, s->markup, avail);
            if (s->kind == S_CODE)
                pango_layout_set_wrap(s->layout, PANGO_WRAP_CHAR);
            s->height = layout_height(s->layout) + (s->kind == S_CODE ? 2 * CODE_PAD - 2 : 0);
        }
        if (s->bullet)
            s->bullet_layout = draw_layout(FONT_BASE, s->bullet, -1, PANGO_ELLIPSIZE_NONE);
        s->y = y;
        y += s->height + (i + 1 < block->segments->len ? (block->kind == B_RESEARCH ? STEP_GAP : GAP) : 0);
    }
    block->height = block->top + y + block->bottom;
}

static void block_free(gpointer data)
{
    Block *b = data;
    g_string_free(b->text, TRUE);
    g_free(b->icon);
    if (b->sources)
        g_ptr_array_unref(b->sources);
    if (b->steps)
        g_ptr_array_unref(b->steps);
    if (b->segments)
        g_ptr_array_free(b->segments, TRUE);
    g_free(b);
}

static void notify(void)
{
    chat.stick = true;
    if (chat.changed)
        chat.changed(chat.changed_data);
}

static Block *add_block(BlockKind kind, const char *text, int top, int bottom)
{
    Block *b = g_new0(Block, 1);
    b->kind = kind;
    b->text = g_string_new(text);
    b->top = chat.blocks->len ? top : 0;
    b->bottom = bottom;
    g_ptr_array_add(chat.blocks, b);
    return b;
}

void chat_init(void (*changed)(void *data), void *data)
{
    for (guint i = 0; i < G_N_ELEMENTS(logs); ++i)
    {
        logs[i].blocks = g_ptr_array_new_with_free_func(block_free);
        logs[i].changed = changed;
        logs[i].changed_data = data;
        logs[i].stick = true;
    }
}

void chat_use_actions(bool actions)
{
    active_log = &logs[actions ? 1 : 0];
}

bool chat_showing_actions(void)
{
    return active_log == &logs[1];
}

void chat_end_answer(void)
{
    if (!chat.answer)
        return;
    g_clear_handle_id(&chat.render, g_source_remove);
    chat.answer->parsed = false;
    chat.answer = NULL;
    notify();
}

// The chat shows the newest SHOWN_QUESTIONS questions, the one being added
// included, each with what came of it. What came before goes from view;
// Gemini still has it, until a new chat
static void forget_old_questions(void)
{
    // Where the newest questions but one start
    guint prompts = 0, keep = chat.blocks->len;
    for (guint i = chat.blocks->len; i > 0; --i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i - 1);
        if (b->kind == B_PROMPT && ++prompts < SHOWN_QUESTIONS)
            keep = i - 1;
    }
    if (prompts < SHOWN_QUESTIONS)
        return;
    chat.hover_research = NULL;
    g_ptr_array_remove_range(chat.blocks, 0, keep);
    if (chat.blocks->len)
    {
        // The first block has no space above it, as add_block makes it
        Block *first = g_ptr_array_index(chat.blocks, 0);
        first->top = 0;
        first->width = 0;
    }
}

// Adds a source to a list unless it has it, or has most of that kind
static bool list_source(GPtrArray *list, const char *text, const char *url, bool search, guint most)
{
    guint count = 0;
    for (guint i = 0; i < list->len; ++i)
    {
        Source *s = g_ptr_array_index(list, i);
        if (s->search != search)
            continue;
        if (strcmp(s->url, url) == 0 || strcmp(s->text, text) == 0)
            return false;
        ++count;
    }
    if (count >= most)
        return false;
    g_ptr_array_add(list, source_new(text, url, search));
    return true;
}

static void add_source(const char *text, const char *url, bool search)
{
    if (!text || !*text || !url || !openable(url, strlen(url)))
        return;
    // Under the research step it came from, and under the answer
    if (chat.research && chat.research->steps->len)
    {
        Step *step = g_ptr_array_index(chat.research->steps, chat.research->steps->len - 1);
        if (list_source(step->sources, text, url, search, search ? MAX_SEARCHES : MAX_STEP_SOURCES))
        {
            chat.research->parsed = false;
            notify();
        }
    }
    if (!chat.sources)
        chat.sources = g_ptr_array_new_with_free_func(source_free);
    list_source(chat.sources, text, url, search, search ? MAX_SEARCHES : MAX_SOURCES);
}

void chat_add_source(const char *title, const char *url)
{
    add_source(title, url, false);
}

void chat_add_search(const char *query, const char *url)
{
    add_source(query, url, true);
}

void chat_add_research(const char *what, const char *url, const char *via, bool page, const char *failed)
{
    if (!what || !*what)
        return;
    if (!chat.research)
    {
        chat_end_answer();
        chat.research = add_block(B_RESEARCH, "", 3, 3);
        chat.research->color = COLOR_GRAY;
        chat.research->icon = g_strdup("internet-web-browser");
        chat.research->steps = g_ptr_array_new_with_free_func(step_free);
    }
    if (chat.research->steps->len >= MAX_STEPS)
        return;
    Step *s = g_new0(Step, 1);
    s->what = one_line(what);
    s->url = url && openable(url, strlen(url)) ? g_strdup(url) : NULL;
    s->via = one_line(via ? via : "");
    s->failed = failed && *failed ? one_line(failed) : NULL;
    s->page = page;
    s->sources = g_ptr_array_new_with_free_func(source_free);
    g_ptr_array_add(chat.research->steps, s);
    chat.research->parsed = false;
    notify();
}

void chat_end_question(void)
{
    chat_end_answer();
    chat.research = NULL;
    if (!chat.sources || !chat.sources->len)
        return;
    Block *b = add_block(B_SOURCES, "", 6, 0);
    b->color = COLOR_GRAY;
    b->icon = g_strdup("internet-web-browser");
    b->sources = g_steal_pointer(&chat.sources);
    notify();
}

void chat_add_prompt(const char *text)
{
    chat_end_question();
    forget_old_questions();
    Block *b = add_block(B_PROMPT, text, 12, 3);
    b->color = COLOR_HEADING;
    notify();
}

static gboolean render_answer(gpointer data)
{
    ChatLog *previous = active_log;
    active_log = data;
    chat.render = 0;
    if (chat.answer)
    {
        chat.answer->parsed = false;
        notify();
    }
    active_log = previous;
    return G_SOURCE_REMOVE;
}

void chat_append_answer(const char *delta)
{
    if (!chat.answer)
    {
        chat.answer = add_block(B_ANSWER, "", 2, 0);
        chat.answer->color = COLOR_TEXT;
    }
    g_string_append(chat.answer->text, delta);
    if (!chat.render)
        chat.render = g_timeout_add(RENDER_DELAY_MS, render_answer, active_log);
}

void chat_add_activity(const char *text, const char *icon)
{
    chat_end_answer();
    Block *b = add_block(B_ACTIVITY, text, 3, 3);
    b->color = COLOR_GRAY;
    b->icon = g_strdup(icon);
    notify();
}

void chat_add_error(const char *text)
{
    chat_end_answer();
    Block *b = add_block(B_ERROR, text, 3, 0);
    b->color = COLOR_ERROR;
    notify();
}

void chat_add_note(const char *markdown, uint32_t color)
{
    chat_end_answer();
    Block *b = add_block(B_NOTE, markdown, 3, 0);
    b->color = color;
    notify();
}

static void card_forget(void)
{
    g_clear_object(&chat.title_layout);
    g_clear_object(&chat.warning_layout);
    g_clear_object(&chat.detail_layout);
    g_clear_object(&chat.hint_layout);
    g_clear_object(&chat.allow_layout);
    g_clear_object(&chat.cancel_layout);
    chat.card_width = 0;
}

void chat_ask(CardLevel level, const char *title, const char *warning, const char *detail)
{
    g_free(chat.card_title);
    g_free(chat.card_warning);
    g_free(chat.card_detail);
    chat.card_level = level;
    chat.card_title = g_strdup(title);
    chat.card_warning = warning && *warning ? g_strdup(warning) : NULL;
    chat.card_detail = g_strdup(detail ? detail : "");
    // On a red card Enter cancels: allowing takes a choice
    chat.focus = level == CARD_DANGER ? CHAT_CANCEL : CHAT_ALLOW;
    chat.asking = true;
    chat.asked_at = now_ms();
    card_forget();
    notify();
}

void chat_close_card(void)
{
    if (!chat.asking)
        return;
    chat.asking = false;
    chat.hover = CHAT_NONE;
    notify();
}

CardLevel chat_card_level(void)
{
    return chat.card_level;
}

ChatHit chat_card_focus(void)
{
    return chat.focus == CHAT_CANCEL ? CHAT_CANCEL : CHAT_ALLOW;
}

void chat_card_move_focus(void)
{
    if (!chat.asking)
        return;
    chat.focus = chat.focus == CHAT_CANCEL ? CHAT_ALLOW : CHAT_CANCEL;
    g_clear_object(&chat.hint_layout);
    notify();
}

bool chat_asking(void)
{
    return chat.asking;
}

int64_t chat_asking_ms(void)
{
    return chat.asking ? now_ms() - chat.asked_at : 0;
}

void chat_clear(void)
{
    g_clear_handle_id(&chat.render, g_source_remove);
    chat.answer = NULL;
    chat.research = NULL;
    chat.hover_research = NULL;
    g_ptr_array_set_size(chat.blocks, 0);
    g_clear_pointer(&chat.sources, g_ptr_array_unref);
    chat.asking = false;
    chat.scroll = 0;
    notify();
}

bool chat_empty(void)
{
    return chat.blocks->len == 0 && !chat.asking;
}

char *chat_last_answer(void)
{
    for (guint i = chat.blocks->len; i > 0; --i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i - 1);
        if (b->kind == B_ANSWER)
            return g_strdup(b->text->str);
    }
    return NULL;
}

void chat_relayout(void)
{
    for (guint i = 0; i < chat.blocks->len; ++i)
        ((Block *)g_ptr_array_index(chat.blocks, i))->width = 0;
    card_forget();
}

// --- The card

#define WARNING_ICON 16
#define WARNING_INDENT (WARNING_ICON + 6)
#define DETAIL_MAX 160  // a long command shows its start; the card stays within the window

static const char *hint_text(void)
{
    return chat.focus == CHAT_CANCEL ? T("Enter cancels, Tab moves to Allow") : T("Enter allows, Esc cancels");
}

static int warning_height(void)
{
    return chat.warning_layout ? MAX(layout_height(chat.warning_layout), WARNING_ICON) + CARD_GAP : 0;
}

static void card_layout(int width)
{
    if (chat.card_width == width && chat.title_layout)
        return;
    card_forget();
    chat.card_width = width;
    int inner = width - 2 * CARD_MARGIN - 2 * CARD_PAD_X;
    chat.title_layout = draw_layout(FONT_BOLD, chat.card_title, inner, PANGO_ELLIPSIZE_NONE);
    if (chat.card_warning)
    {
        chat.warning_layout = draw_layout(FONT_BASE, chat.card_warning, inner - WARNING_INDENT, PANGO_ELLIPSIZE_NONE);
        pango_layout_set_wrap(chat.warning_layout, PANGO_WRAP_WORD_CHAR);
    }
    chat.detail_layout = draw_layout(FONT_MONO, chat.card_detail, inner - 10, PANGO_ELLIPSIZE_NONE);
    pango_layout_set_wrap(chat.detail_layout, PANGO_WRAP_CHAR);
    chat.hint_layout = draw_layout(FONT_BASE, hint_text(), -1, PANGO_ELLIPSIZE_NONE);
    chat.allow_layout = draw_layout(FONT_BASE, T("Allow"), -1, PANGO_ELLIPSIZE_NONE);
    chat.cancel_layout = draw_layout(FONT_BASE, T("Cancel"), -1, PANGO_ELLIPSIZE_NONE);
    int detail = MIN(layout_height(chat.detail_layout), DETAIL_MAX);
    chat.card_height = 2 * CARD_MARGIN + 2 * CARD_PAD_Y + layout_height(chat.title_layout) + CARD_GAP + warning_height() + detail + 10
                     + CARD_GAP + BUTTON_H;
}

static void button_rects(double x, double y, double w, double h, cairo_rectangle_t *allow, cairo_rectangle_t *cancel)
{
    double right = x + w - CARD_MARGIN - CARD_PAD_X, bottom = y + h - CARD_MARGIN - CARD_PAD_Y;
    *cancel = (cairo_rectangle_t) { right - BUTTON_W, bottom - BUTTON_H, BUTTON_W, BUTTON_H };
    *allow = (cairo_rectangle_t) { right - 2 * BUTTON_W - 6, bottom - BUTTON_H, BUTTON_W, BUTTON_H };
}

static void draw_button(cairo_t *cr, const cairo_rectangle_t *r, PangoLayout *label, bool hover, bool focused)
{
    // Windows 7's push button: two-tone gloss, blue when the pointer is on it;
    // the one Enter presses has a blue frame with a pale blue glow inside
    cairo_pattern_t *fill = cairo_pattern_create_linear(0, r->y, 0, r->y + r->height);
    const uint32_t stops[4] = { hover ? 0xeaf6fd : 0xf2f2f2, hover ? 0xd9f0fc : 0xebebeb, hover ? 0xbee6fd : 0xdddddd, hover ? 0xa7d9f5 : 0xcfcfcf };
    const double at[4] = { 0, 0.49, 0.5, 1 };
    for (int i = 0; i < 4; ++i)
        cairo_pattern_add_color_stop_rgb(fill, at[i], ((stops[i] >> 16) & 0xff) / 255.0, ((stops[i] >> 8) & 0xff) / 255.0, (stops[i] & 0xff) / 255.0);
    rounded_rect(cr, r->x + 0.5, r->y + 0.5, r->width - 1, r->height - 1, 3);
    cairo_set_source(cr, fill);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(fill);
    set_color(cr, hover || focused ? 0x3c7fb1 : 0x707070, 1);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    rounded_rect(cr, r->x + 1.5, r->y + 1.5, r->width - 3, r->height - 3, 2);
    if (focused && !hover)
        set_color(cr, 0x48d3fb, 0.85);
    else
        set_color(cr, 0xffffff, 0.7);
    cairo_stroke(cr);
    draw_text(cr, label, r->x + round((r->width - layout_width(label)) / 2), r->y + round((r->height - layout_height(label)) / 2), COLOR_TEXT, 1);
}

static void draw_card(cairo_t *cr, double x, double y, double w, double h)
{
    double cx = x + CARD_MARGIN, cy = y + h - chat.card_height + CARD_MARGIN;
    double cw = w - 2 * CARD_MARGIN, ch = chat.card_height - 2 * CARD_MARGIN;
    bool danger = chat.card_level == CARD_DANGER;
    // Windows 7's information bars are pale yellow; a grave one is red
    rounded_rect(cr, cx + 0.5, cy + 0.5, cw - 1, ch - 1, 3);
    set_color(cr, danger ? 0xfde4e4 : 0xffffe1, 1);
    cairo_fill_preserve(cr);
    set_color(cr, danger ? 0xd0605e : 0xd8cf98, 1);
    cairo_set_line_width(cr, danger ? 2 : 1);
    cairo_stroke(cr);
    cairo_set_line_width(cr, 1);
    double tx = cx + CARD_PAD_X, ty = cy + CARD_PAD_Y;
    draw_text(cr, chat.title_layout, tx, ty, danger ? 0x8b0000 : COLOR_TEXT, 1);
    ty += layout_height(chat.title_layout) + CARD_GAP;
    if (chat.warning_layout)
    {
        icon_paint(cr, danger ? "dialog-error" : "dialog-warning", WARNING_ICON, tx, ty, 1);
        draw_text(cr, chat.warning_layout, tx + WARNING_INDENT, ty + round((WARNING_ICON - MIN(layout_height(chat.warning_layout), WARNING_ICON)) / 2.0),
                  danger ? COLOR_ERROR : COLOR_TEXT, 1);
        ty += warning_height();
    }
    int detail = MIN(layout_height(chat.detail_layout), DETAIL_MAX);
    double box_w = cw - 2 * CARD_PAD_X;
    cairo_rectangle(cr, tx + 0.5, ty + 0.5, box_w - 1, detail + 10 - 1);
    set_color(cr, 0xffffff, 1);
    cairo_fill_preserve(cr);
    set_color(cr, danger ? 0xe8b4b4 : 0xe3e3e3, 1);
    cairo_stroke(cr);
    cairo_save(cr);
    cairo_rectangle(cr, tx + 5, ty + 5, box_w - 10, detail);
    cairo_clip(cr);
    draw_text(cr, chat.detail_layout, tx + 5, ty + 5, COLOR_TEXT, 1);
    cairo_restore(cr);
    cairo_rectangle_t allow, cancel;
    button_rects(x, y, w, h, &allow, &cancel);
    if (!chat.hint_layout)
        chat.hint_layout = draw_layout(FONT_BASE, hint_text(), -1, PANGO_ELLIPSIZE_NONE);
    draw_text(cr, chat.hint_layout, tx, allow.y + round((BUTTON_H - layout_height(chat.hint_layout)) / 2), COLOR_GRAY, 1);
    draw_button(cr, &allow, chat.allow_layout, chat.hover == CHAT_ALLOW, chat.focus == CHAT_ALLOW);
    draw_button(cr, &cancel, chat.cancel_layout, chat.hover == CHAT_CANCEL, chat.focus == CHAT_CANCEL);
}

// --- Size, drawing, pointer

static int text_height(int width)
{
    int total = 0;
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        block_layout(b, width);
        total += b->height;
    }
    return chat.blocks->len ? total + 2 * MARGIN : 0;
}

int chat_height(int width, int max)
{
    if (chat_empty())
        return 0;
    int card = 0;
    if (chat.asking)
    {
        card_layout(width);
        card = chat.card_height;
    }
    return MIN(max, text_height(width) + card);
}

static void draw_segment(cairo_t *cr, Block *b, Segment *s, double x, double y)
{
    double sx = x + s->indent;
    switch (s->kind)
    {
        case S_RULE:
            set_color(cr, 0xd0d0d0, 1);
            cairo_rectangle(cr, x, y + 4, b->width - 2 * MARGIN, 1);
            cairo_fill(cr);
            return;
        case S_CODE:
            rounded_rect(cr, sx, y, b->width - 2 * MARGIN - s->indent, s->height, 2);
            set_color(cr, 0xf3f3f3, 1);
            cairo_fill(cr);
            draw_text(cr, s->layout, sx + CODE_PAD, y + CODE_PAD - 1, COLOR_TEXT, 1);
            return;
        case S_QUOTE:
            set_color(cr, 0xc8d4e8, 1);
            cairo_rectangle(cr, sx, y, 3, s->height);
            cairo_fill(cr);
            draw_text(cr, s->layout, sx + 12, y, COLOR_GRAY, 1);
            return;
        case S_ITEM:
            draw_text(cr, s->bullet_layout, sx - INDENT + 4, y, b->color, 1);
            draw_text(cr, s->layout, sx, y, b->color, 1);
            return;
        case S_TEXT:
            draw_text(cr, s->layout, sx, y, b->color, 1);
            return;
    }
}

// Windows 7's tree view glyph in front of a research line: a hollow triangle
// pointing right while closed, a filled one pointing down and right while
// open, blue under the pointer. line: the height of the text's first line
static void draw_toggle(cairo_t *cr, double x, double top, double line, bool open, bool hover)
{
    double cy = top + floor(line / 2) + 0.5;
    cairo_save(cr);
    cairo_set_line_width(cr, 1);
    cairo_new_path(cr);
    if (open)
    {
        cairo_move_to(cr, x + 8.5, cy - 3.5);
        cairo_line_to(cr, x + 8.5, cy + 2.5);
        cairo_line_to(cr, x + 2.5, cy + 2.5);
        cairo_close_path(cr);
        set_color(cr, hover ? 0x82dfff : 0x595959, 1);
        cairo_fill_preserve(cr);
        set_color(cr, hover ? 0x1cc4f7 : 0x262626, 1);
        cairo_stroke(cr);
    }
    else
    {
        cairo_move_to(cr, x + 3.5, cy - 4);
        cairo_line_to(cr, x + 7.5, cy);
        cairo_line_to(cr, x + 3.5, cy + 4);
        cairo_close_path(cr);
        set_color(cr, 0xffffff, 1);
        cairo_fill_preserve(cr);
        set_color(cr, hover ? 0x1cc4f7 : 0xa6a6a6, 1);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

void chat_draw(cairo_t *cr, double x, double y, int width, int height, const cairo_rectangle_int_t *clip)
{
    chat.width = width;
    chat.height = height;
    int card = 0;
    if (chat.asking)
    {
        card_layout(width);
        card = chat.card_height;
    }
    chat.text_height = text_height(width);
    chat.view_height = MAX(0, height - card);
    double most = MAX(0, chat.text_height - chat.view_height);
    if (chat.stick)
        chat.scroll = most;
    chat.scroll = clampd(chat.scroll, 0, most);

    cairo_save(cr);
    cairo_rectangle(cr, x, y, width, chat.view_height);
    cairo_clip(cr);
    double top = y + MARGIN - chat.scroll;
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        double by = top + b->top;
        if (rects_meet(clip, x, top, width, b->height) && top + b->height > y && top < y + chat.view_height)
        {
            for (guint j = 0; j < b->segments->len; ++j)
            {
                Segment *s = g_ptr_array_index(b->segments, j);
                double sx = x + MARGIN + (iconed(b) ? ICON_SPACE : 0);
                draw_segment(cr, b, s, sx, by + s->y);
            }
            if (iconed(b) && b->segments->len)
            {
                Segment *s = g_ptr_array_index(b->segments, 0);
                double line = MIN(s->layout ? layout_height(s->layout) : 16, 20);
                if (b->icon)
                    icon_paint(cr, b->icon, 16, x + MARGIN, by + round((line - 16) / 2), 1);
                if (b->kind == B_RESEARCH)
                    draw_toggle(cr, x + MARGIN + ICON_SPACE, by + s->y, line, b->open, b == chat.hover_research);
            }
        }
        top += b->height;
    }
    if (most > 0)
    {
        // A slim marker of where the shown part sits
        double track = chat.view_height - 8;
        double thumb = MAX(18, track * chat.view_height / chat.text_height);
        double ty = y + 4 + (track - thumb) * chat.scroll / most;
        rounded_rect(cr, x + width - 7, ty, 3, thumb, 1.5);
        set_color(cr, 0x000000, 60 / 255.0);
        cairo_fill(cr);
    }
    cairo_restore(cr);
    if (chat.asking && rects_meet(clip, x, y + height - card, width, card))
        draw_card(cr, x, y, width, height);
}

void chat_scroll(int steps)
{
    double most = MAX(0, chat.text_height - chat.view_height);
    chat.scroll = clampd(chat.scroll + steps * STEP, 0, most);
    chat.stick = chat.scroll >= most;
}

static ChatHit button_at(double x, double y)
{
    if (!chat.asking || !chat.width)
        return CHAT_NONE;
    cairo_rectangle_t allow, cancel;
    button_rects(0, 0, chat.width, chat.height, &allow, &cancel);
    if (x >= allow.x && x < allow.x + allow.width && y >= allow.y && y < allow.y + allow.height)
        return CHAT_ALLOW;
    if (x >= cancel.x && x < cancel.x + cancel.width && y >= cancel.y && y < cancel.y + cancel.height)
        return CHAT_CANCEL;
    return CHAT_NONE;
}

static const char *link_at(double x, double y)
{
    if (y >= chat.view_height)
        return NULL;
    double top = MARGIN - chat.scroll;
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        if (y >= top && y < top + b->height)
        {
            for (guint j = 0; j < b->segments->len; ++j)
            {
                Segment *s = g_ptr_array_index(b->segments, j);
                double sy = top + b->top + s->y;
                double sx = MARGIN + s->indent + (iconed(b) ? ICON_SPACE : 0) + (s->kind == S_QUOTE ? 12 : 0);
                if (!s->layout || !s->links->len || y < sy || y >= sy + s->height)
                    continue;
                int index, trailing;
                if (!pango_layout_xy_to_index(s->layout, (int)((x - sx) * PANGO_SCALE), (int)((y - sy) * PANGO_SCALE), &index, &trailing))
                    return NULL;
                for (guint k = 0; k < s->links->len; ++k)
                {
                    Link *l = &g_array_index(s->links, Link, k);
                    if (index >= l->start && index < l->end)
                        return openable(l->url, strlen(l->url)) ? l->url : NULL;
                }
            }
            return NULL;
        }
        top += b->height;
    }
    return NULL;
}

// The research block whose line (its whole row) is at x, y
static Block *toggle_at(double x, double y)
{
    if (x < 0 || y < 0 || x >= chat.width || y >= chat.view_height || button_at(x, y) != CHAT_NONE)
        return NULL;
    double top = MARGIN - chat.scroll;
    for (guint i = 0; i < chat.blocks->len; ++i)
    {
        Block *b = g_ptr_array_index(chat.blocks, i);
        if (y >= top && y < top + b->height)
        {
            if (b->kind != B_RESEARCH || !b->segments || !b->segments->len)
                return NULL;
            Segment *s = g_ptr_array_index(b->segments, 0);
            double sy = top + b->top + s->y;
            return y >= sy - STEP_GAP && y < sy + s->height + STEP_GAP ? b : NULL;
        }
        top += b->height;
    }
    return NULL;
}

ChatHit chat_hit(double x, double y, char **link)
{
    ChatHit button = button_at(x, y);
    if (button != CHAT_NONE)
        return button;
    if (toggle_at(x, y))
        return CHAT_TOGGLE;
    const char *url = link_at(x, y);
    if (url && link)
        *link = g_strdup(url);
    return url ? CHAT_LINK : CHAT_NONE;
}

bool chat_toggle(double x, double y)
{
    Block *b = toggle_at(x, y);
    if (!b)
        return false;
    b->open = !b->open;
    b->parsed = false;
    // The line stays where it is: the view does not jump to the newest text
    chat.stick = false;
    if (chat.changed)
        chat.changed(chat.changed_data);
    return true;
}

bool chat_hover(double x, double y)
{
    int hover = button_at(x, y);
    Block *research = toggle_at(x, y);
    if (hover == chat.hover && research == chat.hover_research)
        return false;
    chat.hover = hover;
    chat.hover_research = research;
    return true;
}
