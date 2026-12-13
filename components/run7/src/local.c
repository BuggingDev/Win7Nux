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

static char *named_match(const char *prefix, const char *text)
{
    g_autofree char *wanted = g_utf8_casefold(text, -1);
    g_auto(GStrv) groups = settings_groups();
    for (guint i = 0; groups && groups[i]; ++i)
    {
        if (!g_str_has_prefix(groups[i], prefix))
            continue;
        const char *name = groups[i] + strlen(prefix);
        g_autofree char *folded = g_utf8_casefold(name, -1);
        if (g_str_equal(folded, wanted))
            return g_strdup(name);
    }
    return NULL;
}

char *local_workspace_match(const char *text)
{
    return named_match("Workspace ", text);
}

char *local_workflow_match(const char *text)
{
    return named_match("Workflow ", text);
}

LocalAction *local_action_parse(const char *text)
{
    g_autofree char *input = g_strstrip(g_strdup(text ? text : ""));
    if (!*input || strlen(input) > 4096 || !g_utf8_validate(input, -1, NULL))
        return NULL;
    // Unicode case folding keeps the dot on capital Turkish İ. Command words
    // can begin with it, while paths and names in their arguments stay intact.
    if (g_str_has_prefix(input, "İ"))
    {
        char *command = g_strconcat("i", input + strlen("İ"), NULL);
        g_free(input);
        input = command;
    }
    g_autofree char *folded = g_utf8_casefold(input, -1);
    if (word(folded, "işler", "jobs"))
        return action_new("file_history", "File operations");
    if (word(folded, "geri al", "undo"))
        return action_new("undo_files", "Undo the last file operation");
    if (word(folded, "run7 komutları", "run7 commands"))
        return action_new("local_help", "Run7 commands");
    if (word(folded, "araçlar", "tools") || g_str_has_prefix(folded, "araç ") || g_str_has_prefix(folded, "tool "))
    {
        const char *arguments = strchr(input, ' ');
        LocalAction *action = action_new("extra_action", "Local tools");
        json_object_set_string_member(action->args, "command", arguments ? arguments + 1 : "help");
        return action;
    }
    if (word(folded, "seçilenleri arşivle", "zip selection"))
        return action_new("zip_files", "Archive the Explorer selection");
    if (word(folded, "ekrandan metin al", "read text from screen"))
        return action_new("ocr_region", "Read text from a screen region");
    if (word(folded, "bu sekmeyi özetle", "summarize this tab"))
        return action_new("shared_summary", "Summarize the shared tab");
    if (word(folded, "açık sekmeyi oku", "read active tab") || word(folded, "bu sekmeyi oku", "read this tab"))
        return action_new("read_browser", "Read the active browser tab");
    if (word(folded, "çalışma alanları", "workspaces"))
        return action_new("workspace_list", "Saved workspaces");
    if (word(folded, "iş akışları", "workflows"))
        return action_new("workflow_list", "Saved workflows");
    if (word(folded, "iş akışı editörü", "workflow editor"))
        return action_new("workflow_editor", "Workflow editor");
    if (word(folded, "işe devam et", "resume job"))
        return action_new("resume_job", "Resume a file job");
    if (word(folded, "panodaki bağlantıyı temizle", "clean clipboard link"))
        return action_new("clipboard_link", "Clean the clipboard link");
    if (word(folded, "panodaki json’u biçimlendir", "format clipboard json") ||
        g_str_equal(folded, "panodaki json'u biçimlendir"))
        return action_new("clipboard_json", "Format clipboard JSON");
    if (word(folded, "panodaki tabloyu csv’ye dönüştür", "convert clipboard table to csv") ||
        g_str_equal(folded, "panodaki tabloyu csv'ye dönüştür"))
        return action_new("clipboard_csv", "Convert the clipboard table to CSV");
    if (word(folded, "panoyu not olarak kaydet", "save clipboard as a note"))
        return action_new("clipboard_note", "Save the clipboard as a note");

    // These forms only name Run7's tools. No part of the user's phrase is
    // interpreted as a shell command.
    static const struct
    {
        const char *pattern, *tool, *title, *first, *second, *third, *kind;
    } forms[] = {
        { "^(?:run7 ayarlarını dışa aktar|export run7 settings)\\s+(.+)$",
          "settings_export", "Export Run7 settings", "path", NULL },
        { "^(?:run7 ayarlarını içe aktar|import run7 settings)\\s+(.+)$",
          "settings_import", "Import Run7 settings", "path", NULL },
        { "^(yer imleri|tarayıcı geçmişi|tarayıcı indirmeleri|paylaşılan sayfalarda ara|find bookmarks|browser history|browser downloads|search shared pages)(?:\\s+(.+))?$",
          "browser_catalog", "Search browser collections", "section", "query" },
        { "^(.+?)\\s+klasörü\\s+oluştur\\s+ve\\s+içine\\s+([0-9]{1,5})\\s+(?:tane\\s+)?(.+?)\\s+(?:dosyası\\s+)?oluştur$",
          "create_files", "Create files in a new folder", "into", "count", "name" },
        { "^create\\s+(?:a\\s+|the\\s+)?(?:new\\s+)?folder\\s+(?:called\\s+|named\\s+)?(.+?)\\s+and\\s+(?:put|create)\\s+([0-9]{1,5})\\s+(.+?)(?:\\s+files?)?\\s+inside\\s+it$",
          "create_files", "Create files in a new folder", "into", "count", "name" },
        { "^(?:burada\\s+)?([0-9]{1,5})\\s+(?:tane\\s+)?(.+?)\\s+(?:dosyası\\s+)?oluştur$",
          "create_files", "Create files", "count", "name" },
        { "^create\\s+([0-9]{1,5})\\s+(.+?)(?:\\s+files?)?(?:\\s+here)?$",
          "create_files", "Create files", "count", "name" },
        { "^(?:yeni\\s+)?(.+?)\\s+klasör(?:ü)?\\s+oluştur$",
          "create_files", "Create folder", "name", NULL, NULL, "folder" },
        { "^(?:create|make)(?:\\s+a)?(?:\\s+new)?\\s+folder\\s+(?:called\\s+|named\\s+)?(.+)$",
          "create_files", "Create folder", "name", NULL, NULL, "folder" },
        { "^son\\s+([0-9]{1,3})\\s+günde\\s+indirdiğim\\s+(pdf)[’']?leri\\s+bul$",
          "find_files", "Find recent downloads", "days", "query" },
        { "^son\\s+([0-9]{1,3})\\s+günde(?:ki)?\\s+pdf[’']?lerde\\s+(.+?)\\s+ara$",
          "find_content", "Search recent PDF contents", "days", "query" },
        { "^son\\s+([0-9]{1,3})\\s+günde\\s+(.+?)\\s+geçen pdf[’']?leri bul$",
          "find_content", "Search recent PDF contents", "days", "query" },
        { "^(?:içerikte ara|search contents)\\s+([^|]+?)(?:\\s*\\|\\s*(.+))?$",
          "find_content", "Search file contents", "query", "folder" },
        { "^(?:pdf içinde ara|search pdfs)\\s+([^|]+?)(?:\\s*\\|\\s*(.+))?$",
          "find_content", "Search PDF contents", "query", "folder" },
        { "^seçilenleri\\s+(.+?)\\s+olarak\\s+(?:yeniden\\s+)?adlandır$",
          "batch_rename", "Rename the Explorer selection", "pattern", NULL },
        { "^rename selection\\s+(.+)$",
          "batch_rename", "Rename the Explorer selection", "pattern", NULL },
        { "^seçilenleri\\s+(.+?)\\s+(?:klasörüne\\s+)?kopyala$",
          "transfer_files", "Copy the Explorer selection", "destination", NULL },
        { "^seçilenleri\\s+(.+?)\\s+(?:klasörüne\\s+)?taşı$",
          "transfer_files", "Move the Explorer selection", "destination", NULL },
        { "^bu klasördeki\\s+(\\S+)\\s+dosyalarını\\s+(.+?)\\s+(?:klasörüne\\s+)?kopyala$",
          "transfer_files", "Copy matching files in this folder", "glob", "destination" },
        { "^copy matching\\s+(\\S+)\\s+to\\s+(.+)$",
          "transfer_files", "Copy matching files in this folder", "glob", "destination" },
        { "^(?:geri al|undo)\\s+([A-Za-z0-9-]+)$",
          "undo_files", "Undo a file operation", "operation_id", NULL },
        { "^seçili\\s+(?:görselleri|fotoğrafları)\\s+([0-9]{1,5})\\s+(?:piksele|px[’']?e)\\s+küçült$",
          "resize_images", "Resize the selected images", "width", NULL },
        { "^resize selection\\s+([0-9]{1,5})$",
          "resize_images", "Resize the selected images", "width", NULL },
        { "^(?:seçili görselleri|convert selection to)\\s+(png|jpg|jpeg|webp)(?:\\s+biçimine dönüştür)?$",
          "convert_images", "Convert the selected images", "format", NULL },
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
        { "^(?:iş akışı kaydet|save workflow)\\s+(.+)$",
          "workflow_save", "Save a workflow", "definition", NULL },
        { "^(?:iş akışı çalıştır|run workflow)\\s+(.+)$",
          "workflow_run", "Run a saved workflow", "name", NULL },
        { "^(?:iş akışı düzenle|edit workflow)\\s+(.+)$",
          "workflow_edit", "Edit a saved workflow", "name", NULL },
        { "^(?:iş akışı sürümleri|workflow versions)\\s+(.+)$",
          "workflow_versions", "Workflow versions", "name", NULL },
        { "^(?:iş akışı sürümüne dön|restore workflow)\\s+([1-9][0-9]*)\\s+(.+)$",
          "workflow_restore", "Restore a workflow version", "version", "name" },
        { "^(?:işe devam et|resume job)\\s+([0-9a-z-]+)$",
          "resume_job", "Resume a file job", "job_id", NULL },
        { "^(?:panoyu not olarak kaydet|save clipboard as a note)\\s+(.+)$",
          "clipboard_note", "Save the clipboard as a note", "name", NULL },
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
        const char *keys[] = {forms[i].first, forms[i].second, forms[i].third};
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
            json_object_set_string_member(action->args, "action",
                g_str_has_suffix(folded, "kopyala") || g_str_has_prefix(folded, "copy matching ") ? "copy" : "move");
        if (g_str_equal(action->tool, "create_files"))
        {
            if (forms[i].kind)
                json_object_set_string_member(action->args, "kind", forms[i].kind);
            if (!json_object_has_member(action->args, "count"))
                json_object_set_int_member(action->args, "count", 1);
            // "1 tane Test klasör oluştur" and "create 1 folder Test" say the
            // kind inside the name; without that the folder word would become
            // a file name. A combined command already names its folder in into.
            const char *name = json_object_get_string_member(action->args, "name");
            if (name && !json_object_has_member(action->args, "into") &&
                !json_object_has_member(action->args, "kind"))
            {
                g_autofree char *folded_name = g_utf8_casefold(name, -1);
                static const char *suffixes[] = { " klasörü", " klasör" };
                for (guint s = 0; s < G_N_ELEMENTS(suffixes); ++s)
                {
                    if (g_str_has_suffix(folded_name, suffixes[s]) &&
                        strlen(name) > strlen(suffixes[s]))
                    {
                        g_autofree char *trimmed = g_strndup(name, strlen(name) - strlen(suffixes[s]));
                        json_object_set_string_member(action->args, "name", trimmed);
                        json_object_set_string_member(action->args, "kind", "folder");
                        break;
                    }
                }
                if (!json_object_has_member(action->args, "kind"))
                {
                    static const char *prefixes[] = { "folders ", "folder " };
                    for (guint s = 0; s < G_N_ELEMENTS(prefixes); ++s)
                    {
                        if (g_str_has_prefix(folded_name, prefixes[s]) &&
                            strlen(name) > strlen(prefixes[s]))
                        {
                            json_object_set_string_member(action->args, "name", name + strlen(prefixes[s]));
                            json_object_set_string_member(action->args, "kind", "folder");
                            break;
                        }
                    }
                }
            }
        }
        if (g_str_equal(action->tool, "find_content"))
        {
            bool recent = json_object_has_member(action->args, "days");
            bool pdf = recent || g_str_has_prefix(folded, "pdf ") || g_str_has_prefix(folded, "search pdfs ");
            json_object_set_boolean_member(action->args, "pdf_only", pdf);
            const char *query = json_object_get_string_member(action->args, "query");
            const char *quotes[][2] = {{"“", "”"}, {"\"", "\""}, {"‘", "’"}, {"'", "'"}};
            for (guint j = 0; j < G_N_ELEMENTS(quotes); ++j)
            {
                gsize ends = strlen(quotes[j][0]) + strlen(quotes[j][1]);
                if (query && strlen(query) > ends && g_str_has_prefix(query, quotes[j][0]) &&
                    g_str_has_suffix(query, quotes[j][1]))
                {
                    g_autofree char *term = g_strndup(query + strlen(quotes[j][0]), strlen(query) - ends);
                    json_object_set_string_member(action->args, "query", term);
                    break;
                }
            }
        }
        return action;
    }
    return NULL;
}
