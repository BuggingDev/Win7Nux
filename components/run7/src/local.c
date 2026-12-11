// SPDX-License-Identifier: MIT

#include "local.h"
#include "settings.h"

#include <string.h>

static LocalAction *action_new(const char *tool, const char *title)
{
    LocalAction *action = g_new(LocalAction, 1);
    *action = (LocalAction){tool, T(title), json_object_new()};
    return action;
}

void local_action_free(LocalAction *action)
{
    if (!action)
        return;
    json_object_unref(action->args);
    g_free(action);
}

static bool word(const char *text, const char *turkish, const char *english)
{
    return g_str_equal(text, turkish) || g_str_equal(text, english);
}

char *local_workspace_match(const char *text)
{
    g_autofree char *wanted = g_utf8_casefold(text, -1);
    g_auto(GStrv) groups = settings_groups();
    for (guint i = 0; groups && groups[i]; ++i)
    {
        if (!g_str_has_prefix(groups[i], "Workspace "))
            continue;
        const char *name = groups[i] + strlen("Workspace ");
        g_autofree char *folded = g_utf8_casefold(name, -1);
        if (g_str_equal(folded, wanted))
            return g_strdup(name);
    }
    return NULL;
}

LocalAction *local_action_parse(const char *text)
{
    g_autofree char *input = g_strstrip(g_strdup(text ? text : ""));
    if (!*input || strlen(input) > 4096 || !g_utf8_validate(input, -1, NULL))
        return NULL;
    g_autofree char *folded = g_utf8_casefold(input, -1);
    if (word(folded, "işler", "jobs"))
        return action_new("file_history", "File operations");
    if (word(folded, "geri al", "undo"))
        return action_new("undo_files", "Undo the last file operation");
    if (word(folded, "run7 komutları", "run7 commands"))
        return action_new("local_help", "Run7 commands");
    if (word(folded, "seçilenleri arşivle", "zip selection"))
        return action_new("zip_files", "Archive the Explorer selection");
    if (word(folded, "ekrandan metin al", "read text from screen"))
        return action_new("ocr_region", "Read text from a screen region");
    if (word(folded, "bu sekmeyi özetle", "summarize this tab"))
        return action_new("shared_summary", "Summarize the shared tab");
    if (word(folded, "çalışma alanları", "workspaces"))
        return action_new("workspace_list", "Saved workspaces");

    // These forms only name Run7's tools. No part of the user's phrase is
    // interpreted as a shell command.
    static const struct
    {
        const char *pattern, *tool, *title, *first, *second;
    } forms[] = {
        { "^(?:burada\\s+)?([0-9]{1,5})\\s+(?:tane\\s+)?(.+?)\\s+(?:dosyası\\s+)?oluştur$",
          "create_files", "Create files", "count", "name" },
        { "^create\\s+([0-9]{1,5})\\s+(.+?)(?:\\s+files?)?(?:\\s+here)?$",
          "create_files", "Create files", "count", "name" },
        { "^son\\s+([0-9]{1,3})\\s+günde\\s+indirdiğim\\s+(pdf)[’']?leri\\s+bul$",
          "find_files", "Find recent downloads", "days", "query" },
        { "^seçilenleri\\s+(.+?)\\s+olarak\\s+(?:yeniden\\s+)?adlandır$",
          "batch_rename", "Rename the Explorer selection", "pattern", NULL },
        { "^rename selection\\s+(.+)$",
          "batch_rename", "Rename the Explorer selection", "pattern", NULL },
        { "^seçilenleri\\s+(.+?)\\s+(?:klasörüne\\s+)?kopyala$",
          "transfer_files", "Copy the Explorer selection", "destination", NULL },
        { "^seçilenleri\\s+(.+?)\\s+(?:klasörüne\\s+)?taşı$",
          "transfer_files", "Move the Explorer selection", "destination", NULL },
        { "^(?:geri al|undo)\\s+([A-Za-z0-9-]+)$",
          "undo_files", "Undo a file operation", "operation_id", NULL },
        { "^seçili\\s+(?:görselleri|fotoğrafları)\\s+([0-9]{1,5})\\s+(?:piksele|px[’']?e)\\s+küçült$",
          "resize_images", "Resize the selected images", "width", NULL },
        { "^resize selection\\s+([0-9]{1,5})$",
          "resize_images", "Resize the selected images", "width", NULL },
        { "^(?:seçili pdf[’']?leri birleştir|merge pdf selection)(?:\\s+(.+))?$",
          "merge_pdfs", "Merge the selected PDFs", "name", NULL },
        { "^açık sekmelerde\\s+(.+?)\\s+bul$|^find tabs\\s+(.+)$",
          "shared_tabs", "Search the shared tabs", "query", NULL },
        { "^(?:eklentileri karşılaştır|compare extensions)\\s+(.+)$",
          "compare_extensions", "Compare extension permissions", "query", NULL },
        { "^(?:çalışma alanı kaydet|save workspace)\\s+(.+)$",
          "workspace_save", "Save a workspace", "definition", NULL },
        { "^(?:çalışma alanı aç|open workspace)\\s+(.+)$",
          "workspace_open", "Open a workspace", "name", NULL },
    };
    static GRegex *regex[G_N_ELEMENTS(forms)];
    for (guint i = 0; i < G_N_ELEMENTS(forms); ++i)
    {
        if (!regex[i])
            regex[i] = g_regex_new(forms[i].pattern, G_REGEX_CASELESS | G_REGEX_OPTIMIZE, 0, NULL);
        g_autoptr(GMatchInfo) match = NULL;
        if (!g_regex_match(regex[i], input, 0, &match))
            continue;
        LocalAction *action = action_new(forms[i].tool, forms[i].title);
        const char *keys[] = {forms[i].first, forms[i].second};
        for (guint j = 0; j < G_N_ELEMENTS(keys) && keys[j]; ++j)
        {
            g_autofree char *value = g_match_info_fetch(match, j + 1);
            if (value && !*value && g_str_equal(action->tool, "shared_tabs"))
            {
                g_free(value);
                value = g_match_info_fetch(match, 2);
            }
            if (!value || !*value)
                continue;
            if (g_str_equal(keys[j], "days") || g_str_equal(keys[j], "count") || g_str_equal(keys[j], "width"))
                json_object_set_int_member(action->args, keys[j], g_ascii_strtoll(value, NULL, 10));
            else
                json_object_set_string_member(action->args, keys[j], g_strstrip(value));
        }
        if (g_str_equal(action->tool, "find_files"))
        {
            const char *downloads = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
            g_autofree char *fallback = g_build_filename(g_get_home_dir(), "Downloads", NULL);
            json_object_set_string_member(action->args, "folder", downloads ? downloads : fallback);
            json_object_set_string_member(action->args, "query", "*.pdf");
        }
        if (g_str_equal(action->tool, "transfer_files"))
            json_object_set_string_member(action->args, "action", g_str_has_suffix(folded, "kopyala") ? "copy" : "move");
        return action;
    }
    return NULL;
}
