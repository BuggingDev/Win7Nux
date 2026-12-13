// SPDX-License-Identifier: MIT

#include "settings.h"

#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>

static GKeyFile *keys;

static char *settings_path(void)
{
    return g_build_filename(g_get_user_config_dir(), "run7", "run7.conf", NULL);
}

static GKeyFile *settings_file(void)
{
    if (!keys)
    {
        keys = g_key_file_new();
        g_autofree char *path = settings_path();
        g_key_file_load_from_file(keys, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    }
    return keys;
}

static bool write_settings(GKeyFile *file)
{
    g_autofree char *path = settings_path();
    g_autofree char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    // The API key lives here: only the user may read it
    g_autoptr(GError) error = NULL;
    bool saved = g_key_file_save_to_file(file, path, &error);
    if (!saved)
        g_warning("cannot save %s: %s", path, error->message);
    g_chmod(path, 0600);
    return saved;
}

static bool settings_save(void)
{
    return write_settings(settings_file());
}

char *settings_get(const char *group, const char *key)
{
    char *value = g_key_file_get_string(settings_file(), group, key, NULL);
    if (value && !*value)
        g_clear_pointer(&value, g_free);
    return value;
}

char **settings_get_list(const char *group, const char *key)
{
    return g_key_file_get_string_list(settings_file(), group, key, NULL, NULL);
}

char **settings_groups(void)
{
    return g_key_file_get_groups(settings_file(), NULL);
}

bool settings_get_bool(const char *group, const char *key, bool fallback)
{
    g_autoptr(GError) error = NULL;
    gboolean value = g_key_file_get_boolean(settings_file(), group, key, &error);
    return error ? fallback : value;
}

void settings_set(const char *group, const char *key, const char *value)
{
    if (value)
        g_key_file_set_string(settings_file(), group, key, value);
    else
        g_key_file_remove_key(settings_file(), group, key, NULL);
    settings_save();
}

static bool settings_save_or_restore(const char *group, const char *key, const char *previous)
{
    if (settings_save())
        return true;
    if (previous)
        g_key_file_set_value(settings_file(), group, key, previous);
    else
        g_key_file_remove_key(settings_file(), group, key, NULL);
    return false;
}

bool settings_set_checked(const char *group, const char *key, const char *value)
{
    GKeyFile *file = settings_file();
    g_autofree char *previous = g_key_file_get_value(file, group, key, NULL);
    g_key_file_set_string(file, group, key, value);
    return settings_save_or_restore(group, key, previous);
}

void settings_set_bool(const char *group, const char *key, bool value)
{
    g_key_file_set_boolean(settings_file(), group, key, value);
    settings_save();
}

bool settings_set_list(const char *group, const char *key, const char *const *values, gsize count)
{
    GKeyFile *file = settings_file();
    g_autofree char *previous = g_key_file_get_value(file, group, key, NULL);
    if (count)
        g_key_file_set_string_list(file, group, key, values, count);
    else
        g_key_file_remove_key(file, group, key, NULL);
    return settings_save_or_restore(group, key, previous);
}

static guint copy_portable_settings(GKeyFile *source, GKeyFile *destination)
{
    guint count = 0;
    g_auto(GStrv) groups = g_key_file_get_groups(source, NULL);
    for (char **group = groups; group && *group; ++group)
    {
        const char *key = NULL;
        if (g_str_equal(*group, "Launcher"))
            key = "Favorites";
        else if (g_str_has_prefix(*group, "Workspace "))
            key = "Location";
        else if (g_str_has_prefix(*group, "Workflow "))
            key = "Definition";
        else if (g_str_has_prefix(*group, "WorkflowVersions "))
            key = "Definitions";
        if (!key)
            continue;
        g_autofree char *value = g_key_file_get_value(source, *group, key, NULL);
        if (value)
        {
            if (destination)
                g_key_file_set_value(destination, *group, key, value);
            ++count;
        }
    }
    return count;
}

char *settings_export(gsize *length)
{
    g_autoptr(GKeyFile) snapshot = g_key_file_new();
    g_key_file_set_integer(snapshot, "Run7 Backup", "Format", 1);
    copy_portable_settings(settings_file(), snapshot);
    return g_key_file_to_data(snapshot, length, NULL);
}

static bool load_snapshot(GKeyFile *snapshot, const char *data)
{
    return g_key_file_load_from_data(snapshot, data, strlen(data), G_KEY_FILE_NONE, NULL) &&
        g_key_file_get_integer(snapshot, "Run7 Backup", "Format", NULL) == 1;
}

guint settings_import_count(const char *data)
{
    g_autoptr(GKeyFile) snapshot = g_key_file_new();
    return load_snapshot(snapshot, data) ? copy_portable_settings(snapshot, NULL) : 0;
}

bool settings_import(const char *data)
{
    g_autoptr(GKeyFile) snapshot = g_key_file_new();
    if (!load_snapshot(snapshot, data))
        return false;
    g_autoptr(GKeyFile) updated = g_key_file_new();
    gsize size = 0;
    g_autofree char *current = g_key_file_to_data(settings_file(), &size, NULL);
    if (!g_key_file_load_from_data(updated, current, size, G_KEY_FILE_KEEP_COMMENTS, NULL) ||
        !copy_portable_settings(snapshot, updated) || !write_settings(updated))
        return false;
    g_key_file_unref(keys);
    keys = g_steal_pointer(&updated);
    return true;
}

// KDE's files hold keys like "Theme[$e]=" that GKeyFile does not take: read them line by line
static char *kde_read_file(const char *path, const char *group, const char *key)
{
    FILE *file = fopen(path, "re");
    if (!file)
        return NULL;
    char line[1024];
    bool in_group = false;
    size_t key_length = strlen(key);
    char *value = NULL;
    while (!value && fgets(line, sizeof line, file))
    {
        g_strchomp(line);
        if (line[0] == '[')
        {
            char *end = strchr(line, ']');
            in_group = end && (size_t)(end - line - 1) == strlen(group) && strncmp(line + 1, group, end - line - 1) == 0
                       && end[1] == '\0';
            continue;
        }
        if (!in_group || strncmp(line, key, key_length) != 0)
            continue;
        const char *rest = line + key_length;
        if (rest[0] == '[' && rest[1] == '$')
            rest = strchr(rest, ']') ? strchr(rest, ']') + 1 : rest;
        if (rest[0] == '=')
            value = g_strdup(g_strstrip((char *)rest + 1));
    }
    fclose(file);
    return value;
}

char *kde_read(const char *file, const char *group, const char *key)
{
    g_autofree char *user = g_build_filename(g_get_user_config_dir(), file, NULL);
    char *value = kde_read_file(user, group, key);
    for (const char *const *dir = g_get_system_config_dirs(); !value && *dir; ++dir)
    {
        g_autofree char *path = g_build_filename(*dir, file, NULL);
        value = kde_read_file(path, group, key);
    }
    return value;
}

KdeFont kde_font(void)
{
    // "Segoe UI,9,-1,5,400,0,..." : family, point size
    KdeFont font = { g_strdup("Sans"), 9 };
    g_autofree char *value = kde_read("kdeglobals", "General", "font");
    if (!value)
        return font;
    g_auto(GStrv) fields = g_strsplit(value, ",", 3);
    if (fields[0] && *fields[0])
    {
        g_free(font.family);
        font.family = g_strdup(fields[0]);
    }
    if (fields[0] && fields[1])
    {
        double points = g_ascii_strtod(fields[1], NULL);
        if (points >= 5 && points <= 40)
            font.points = points;
    }
    return font;
}

char *kde_icon_theme(void)
{
    char *theme = kde_read("kdeglobals", "Icons", "Theme");
    return theme ? theme : g_strdup("breeze");
}

char *kde_terminal(void)
{
    char *terminal = kde_read("kdeglobals", "General", "TerminalApplication");
    return terminal ? terminal : g_strdup("konsole");
}

// --- The words of the user interface

static bool turkish;

static const char *const Turkish[][2] = {
    { "Search programs and files", "Programları ve dosyaları ara" },
    { "Run7 actions", "Run7 işlemleri" },
    { "Local tools", "Yerel araçlar" },
    { "Application actions", "Uygulama işlemleri" },
    { "File actions", "Dosya işlemleri" },
    { "Open containing folder", "Bulunduğu klasörü aç" },
    { "Open with %s", "%s ile aç" },
    { "Preview file", "Dosyayı önizle" },
    { "Read the active browser tab", "Açık tarayıcı sekmesini oku" },
    { "Open Firefox or Waterfox with the Run7 extension connected.", "Run7 eklentisi etkin olan Waterfox veya Firefox’u aç." },
    { "Allow Run7 to read this site from its browser extension, then ask again.", "Run7 eklentisinden bu siteye okuma izni verip tekrar sor." },
    { "Select an HTTP or HTTPS tab in Firefox or Waterfox.", "Waterfox veya Firefox’ta bir web sekmesi seç." },
    { "The selected tab has no readable text yet.", "Açık sekmede henüz okunabilir metin yok." },
    { "The browser did not answer the read request.", "Tarayıcı okuma isteğine yanıt vermedi." },
    { "Selected", "Seçili" },
    { "%u marked results", "%u işaretli sonuç" },
    { "Archive marked files", "İşaretli dosyaları arşivle" },
    { "Edit a saved workflow", "Kayıtlı iş akışını düzenle" },
    { "Workflow editor", "İş akışı editörü" },
    { "Export Run7 settings", "Run7 ayarlarını dışa aktar" },
    { "Import Run7 settings", "Run7 ayarlarını içe aktar" },
    { "Restore %u settings groups from %s?", "%u ayar grubu %s yedeğinden geri yüklensin mi?" },
    { "Run7 settings restored.", "Run7 ayarları geri yüklendi." },
    { "Workflow versions", "İş akışı sürümleri" },
    { "Restore a workflow version", "İş akışı sürümünü geri yükle" },
    { "No saved versions.", "Kayıtlı sürüm yok." },
    { "This workflow version is unavailable.", "Bu iş akışı sürümü bulunamadı." },
    { "Search browser collections", "Tarayıcı koleksiyonlarında ara" },
    { "Share this collection from the Run7 browser extension first.", "Önce listeyi Run7 tarayıcı eklentisinden paylaş." },
    { "Run7 commands", "Run7 komutları" },
    { "Enter a Run7 command", "Run7 komutu yaz" },
    { "Review and run", "Önizle ve çalıştır" },
    { "%" G_GINT64_FORMAT " items · %s", "%" G_GINT64_FORMAT " öğe · %s" },
    { "Working…", "İşleniyor…" },
    { "Working… %u / %u", "İşleniyor… %u / %u" },
    { "Cancelling…", "İptal ediliyor…" },
    { "Finish the current request first.", "Önce süren işlemi tamamla." },
    { "Run7 command not found. Type “run7 commands” for examples.", "Run7 komutu bulunamadı. Örnekler için “run7 komutları” yaz." },
    { "File operations", "Dosya işlemleri" },
    { "Browser tabs", "Tarayıcı sekmeleri" },
    { "File contents", "Dosya içeriği" },
    { "%s · Page %d", "%s · Sayfa %d" },
    { "%s · Line %d", "%s · Satır %d" },
    { "%u selected · %s", "%u seçili · %s" },
    { "Search this folder's contents", "Bu klasördeki dosyaların içinde ara" },
    { "Create a file here", "Burada dosya oluştur" },
    { "Resize to 1280 pixels", "1280 piksele küçült" },
    { "Convert to WebP", "WebP’ye dönüştür" },
    { "Number the selected files", "Seçili dosyaları numaralandır" },
    { "search contents ", "İçerikte ara " },
    { "create 1 note.txt here", "Burada 1 not.txt oluştur" },
    { "rename selection file-001{ext}", "Seçilenleri dosya-001{ext} olarak adlandır" },
    { "Search file contents", "Dosyaların içinde ara" },
    { "Search PDF contents", "PDF’lerin içinde ara" },
    { "Search recent PDF contents", "Son PDF’lerin içinde ara" },
    { "No files contain that text.", "Bu metni içeren dosya bulunamadı." },
    { "Search limit reached. Try a smaller folder.", "Arama sınırına ulaşıldı. Daha küçük bir klasör dene." },
    { "Search limit reached. The preview includes the matches found so far.",
      "Arama sınırına ulaşıldı. Önizlemede şu ana kadar bulunan eşleşmeler var." },
    { "Convert the selected images", "Seçili görselleri dönüştür" },
    { "Convert %u images?", "%u görsel dönüştürülsün mü?" },
    { " (already exists)", " (zaten var)" },
    { "Copy matching files in this folder", "Bu klasörde eşleşen dosyaları kopyala" },
    { "Resume a file job", "Dosya işine devam et" },
    { "Continue the remaining %u items?", "Kalan %u öğeyle devam edilsin mi?" },
    { "Remaining in this job", "Bu işte kalan" },
    { "%" G_GINT64_FORMAT "/%" G_GINT64_FORMAT " complete · %" G_GINT64_FORMAT " need attention",
      "%" G_GINT64_FORMAT "/%" G_GINT64_FORMAT " tamamlandı · %" G_GINT64_FORMAT " işlem bekliyor" },
    { "Ctrl+R resumes the newest unfinished job.", "Ctrl+R en son yarım kalan işe devam eder." },
    { "There is no unfinished file job.", "Yarım kalan bir dosya işi yok." },
    { "Could not save the file job.", "Dosya işi kaydedilemedi." },
    { "Could not checkpoint the file job.", "Dosya işinin ilerlemesi kaydedilemedi." },
    { "The source changed or disappeared.", "Kaynak değişti veya artık bulunamıyor." },
    { "The destination already exists.", "Hedef zaten var." },
    { "The job destination is unavailable.", "İşin hedefi kullanılamıyor." },
    { "Saved workflows", "Kayıtlı iş akışları" },
    { "Favorites", "Favoriler" },
    { "Could not save favorites.", "Favoriler kaydedilemedi." },
    { "Ctrl+D pins or unpins the selected search result.", "Ctrl+D seçili arama sonucunu favorilere ekler veya çıkarır." },
    { "Save a workflow", "İş akışı kaydet" },
    { "Run a saved workflow", "Kayıtlı iş akışını çalıştır" },
    { "Workflow saved. Search for its name to run it.", "İş akışı kaydedildi. Çalıştırmak için adını ara." },
    { "Run %s with %u files?", "%s iş akışı %u dosyayla çalıştırılsın mı?" },
    { "Copy and number files by date", "Dosyaları kopyala ve tarihe göre numaralandır" },
    { "Merge into", "Şu dosyada birleştir" },
    { "Archive into", "Şu dosyada arşivle" },
    { "Open the result", "Sonucu aç" },
    { "No files match this workflow.", "Bu iş akışına uyan dosya bulunamadı." },
    { "This workflow has not been saved.", "Bu iş akışı henüz kaydedilmedi." },
    { "The workflow could not be saved.", "İş akışı kaydedilemedi." },
    { "Use name | selection or pdf DAYS WORDS | existing folder | copy, merge FILE or zip FILE | optional open.",
      "Ad | seçim veya pdf GÜN SÖZCÜK | mevcut klasör | kopyala, birleştir DOSYA veya zip DOSYA | isteğe bağlı aç biçimini kullan." },
    { "Clean the clipboard link", "Panodaki bağlantıyı temizle" },
    { "Format clipboard JSON", "Panodaki JSON’u biçimlendir" },
    { "Convert the clipboard table to CSV", "Panodaki tabloyu CSV’ye dönüştür" },
    { "Save the clipboard as a note", "Panoyu not olarak kaydet" },
    { "Clipboard.txt", "Pano.txt" },
    { "Copy text up to 1 MiB first.", "Önce en fazla 1 MiB boyutunda bir metin kopyala." },
    { "The clipboard does not contain valid JSON.", "Panoda geçerli JSON bulunamadı." },
    { "Copy one HTTP or HTTPS link first.", "Önce bir HTTP veya HTTPS bağlantısı kopyala." },
    { "Copy cells from a table with tab-separated columns.", "Önce tablodan sekmeyle ayrılmış hücreleri kopyala." },
    { "Share the open tabs again to reconnect to the browser.", "Tarayıcıya yeniden bağlanmak için açık sekmeleri tekrar paylaş." },
    { "batch rename", "toplu adlandırma" },
    { "convert", "dönüştürme" },
    { "workflow", "iş akışı" },
    { "Retry failed items", "Başarısız öğeleri yeniden dene" },
    { "Undo the last file operation", "Son dosya işlemini geri al" },
    { "Undo a file operation", "Bir dosya işlemini geri al" },
    { "Ctrl+R retries the failed items. Ctrl+Z undoes the latest file operation.",
      "Ctrl+R başarısız öğeleri yeniden dener. Ctrl+Z son dosya işlemini geri alır." },
    { "Create files", "Dosya oluştur" },
    { "Find recent downloads", "Son indirilen dosyaları bul" },
    { "Archive the Explorer selection", "Explorer seçimini arşivle" },
    { "Archive %u items?", "%u öğe arşivlensin mi?" },
    { "Rename the Explorer selection", "Explorer seçimini yeniden adlandır" },
    { "Copy the Explorer selection", "Explorer seçimini kopyala" },
    { "Move the Explorer selection", "Explorer seçimini taşı" },
    { "Resize the selected images", "Seçili görselleri küçült" },
    { "Resize %u images?", "%u görsel küçültülsün mü?" },
    { "Rename %u files?", "%u dosya yeniden adlandırılsın mı?" },
    { "Merge the selected PDFs", "Seçili PDF’leri birleştir" },
    { "Merge %u PDFs?", "%u PDF birleştirilsin mi?" },
    { "Read text from a screen region", "Ekrandan metin al" },
    { "Summarize the shared tab", "Paylaşılan sekmeyi özetle" },
    { "Search the shared tabs", "Paylaşılan sekmelerde ara" },
    { "Compare extension permissions", "Eklenti izinlerini karşılaştır" },
    { "Permissions", "İzinler" },
    { "Site access", "Site erişimi" },
    { "Optional permissions", "İsteğe bağlı izinler" },
    { "Optional site access", "İsteğe bağlı site erişimi" },
    { "Data collection", "Veri toplama" },
    { "Optional data collection", "İsteğe bağlı veri toplama" },
    { "Version", "Sürüm" },
    { "No permissions listed by the store.", "Mağaza izin bilgisi listelemiyor." },
    { "Save a workspace", "Çalışma alanı kaydet" },
    { "Open a workspace", "Çalışma alanı aç" },
    { "Saved workspaces", "Kayıtlı çalışma alanları" },
    { "Workspace saved.", "Çalışma alanı kaydedildi." },
    { "The workspace terminal could not be started.", "Çalışma alanının terminali açılamadı." },
    { "Created", "Oluşturulan" },
    { "Transferred", "Aktarılan" },
    { "Completed", "Tamamlanan" },
    { "Pending", "Bekleyen" },
    { "Failed", "Başarısız" },
    { "Undone", "Geri alınan" },
    { "Skipped", "Atlanan" },
    { "Matches", "Eşleşme" },
    { "Tabs opened", "Açılan sekme" },
    { "Copied to the clipboard.", "Panoya kopyalandı." },
    { "No entries yet.", "Henüz kayıt yok." },
    { "Undoable items", "Geri alınabilir öğe" },
    { "Cancelled", "İptal edildi" },
    { "Could not save Undo history.", "Geri alma geçmişi kaydedilemedi." },
    { "Could not update Undo history.", "Geri alma geçmişi güncellenemedi." },
    { "Share the active page with the Run7 browser extension first.", "Önce etkin sayfayı Run7 eklentisiyle paylaş." },
    { "Share the tab list with the Run7 browser extension first.", "Önce sekme listesini Run7 eklentisiyle paylaş." },
    { "create 52 sa.txt here\nzip selection\nrename selection holiday-001.jpg\nresize selection 1280\n"
      "merge pdf selection\nread text from screen\nsummarize this tab\nfind tabs example\ncompare extensions uBlock Origin, Privacy Badger\n"
      "save workspace Win7Nux | ~/projects/Win7Nux | https://github.com/BuggingDev/Win7Nux\nopen workspace Win7Nux\n"
      "search contents warranty | ~/Downloads\nsave workflow Invoices | pdf 30 invoice | ~ | merge Invoices.pdf | open\n"
      "format clipboard JSON\nclean clipboard link\nconvert clipboard table to CSV\nsave clipboard as a note\n"
      "Ctrl+J opens operations · Ctrl+R resumes · Esc cancels · Ctrl+Z undoes · Ctrl+O opens the result",
      "Burada 52 tane sa.txt oluştur\nSeçilenleri arşivle\nSeçilenleri tatil-001.jpg olarak adlandır\nSeçili görselleri 1280 piksele küçült\n"
      "Seçili PDF’leri birleştir\nEkrandan metin al\nBu sekmeyi özetle\nAçık sekmelerde örnek bul\nEklentileri karşılaştır uBlock Origin, Privacy Badger\n"
      "Çalışma alanı kaydet Win7Nux | ~/projeler/Win7Nux | https://github.com/BuggingDev/Win7Nux\nÇalışma alanı aç Win7Nux\n"
      "İçerikte ara garanti | ~/Downloads\nİş akışı kaydet Faturaları hazırla | pdf 30 fatura | ~ | birleştir Faturalar.pdf | aç\n"
      "Panodaki JSON’u biçimlendir\nPanodaki bağlantıyı temizle\nPanodaki tabloyu CSV’ye dönüştür\nPanoyu not olarak kaydet\n"
      "Ctrl+J işlemler · Ctrl+R devam · Esc iptal · Ctrl+Z geri al · Ctrl+O sonucu aç" },
    { "Ask Gemini", "Gemini'ye sor" },
    { "Paste your Gemini API key and press Enter", "Gemini API anahtarını yapıştırıp Enter'a bas" },
    { "Tab: ask Gemini", "Tab: Gemini'ye sor" },
    { "Tab: search", "Tab: ara" },
    { "No items match your search.", "Aramanızla eşleşen öğe yok." },
    { "Searching...", "Aranıyor..." },
    { "Applications", "Uygulamalar" },
    { "System Settings", "Sistem Ayarları" },
    { "Calculator", "Hesap Makinesi" },
    { "Command Line", "Komut Satırı" },
    { "Places", "Konumlar" },
    { "Web", "Web" },
    { "Power", "Güç" },
    { "Web Search", "Web'de Ara" },
    { "Lock Screen", "Ekranı Kilitle" },
    { "Log Out", "Oturumu Kapat" },
    { "Shut Down", "Bilgisayarı Kapat" },
    { "Restart", "Yeniden Başlat" },
    { "Sleep", "Uyku" },
    { "Hibernate", "Hazırda Beklet" },
    { "Run %s", "Çalıştır: %s" },
    { "Open %s", "Aç: %s" },
    { "Search %s for “%s”", "%s ile ara: “%s”" },
    { "Copy to clipboard", "Panoya kopyala" },
    { "Run in Terminal", "Uçbirimde çalıştır" },
    { "Open", "Aç" },
    { "Run", "Çalıştır" },
    { "Open Containing Folder", "Bulunduğu klasörü aç" },
    { "Copy Path", "Yolu kopyala" },
    { "Back", "Geri" },
    { "Allow", "İzin ver" },
    { "Cancel", "İptal" },
    { "Enter allows, Esc cancels", "Enter izin verir, Esc iptal eder" },
    { "Gemini wants to run this command:", "Gemini bu komutu çalıştırmak istiyor:" },
    { "Gemini wants to read this file:", "Gemini bu dosyayı okumak istiyor:" },
    { "Gemini wants to do this:", "Gemini bunu yapmak istiyor:" },
    { "Searched for “%s”", "“%s” arandı" },
    { "Opened %s", "%s açıldı" },
    { "Ran: %s", "Çalıştırıldı: %s" },
    { "Started: %s", "Başlatıldı: %s" },
    { "Read %s", "Okundu: %s" },
    { "Looked up this computer's details", "Bilgisayarın bilgilerine bakıldı" },
    { "Gemini needs a free API key.", "Gemini için ücretsiz bir API anahtarı gerekiyor." },
    { "Get one at %s (a Google account is enough, no card), paste it above and press Enter.",
      "%s adresinden al (Google hesabı yeter, kart gerekmez), yukarı yapıştırıp Enter'a bas." },
    { "On the free tier Google may use what you send to improve its products, and people may read it. Do not send anything private.",
      "Ücretsiz katmanda Google gönderdiklerini ürünlerini geliştirmek için kullanabilir ve insanlar okuyabilir. Özel bir şey gönderme." },
    { "Ready. Ask anything, or have Gemini do something on this computer: what only reads runs at once, and it asks you before anything is deleted, overwritten or uninstalled.",
      "Hazır. Ne istersen sor ya da bilgisayarda bir şey yaptır: yalnızca okuyan işler hemen çalışır; bir şey silinmeden, üzerine yazılmadan ya da kaldırılmadan önce sana sorar." },
    { "Google did not accept this key: %s", "Google bu anahtarı kabul etmedi: %s" },
    { "Google did not accept the API key.", "Google API anahtarını kabul etmedi." },
    { "Gemini's free quota is used up for now. It renews every day.", "Gemini'nin ücretsiz kotası şimdilik doldu. Her gün yenilenir." },
    { "Gemini cannot be reached: %s", "Gemini'ye ulaşılamıyor: %s" },
    { "Gemini sent no answer.", "Gemini cevap göndermedi." },
    { "Gemini stopped after %d steps.", "Gemini %d adımdan sonra durdu." },
    { "Stopped.", "Durduruldu." },
    { "Enter cancels, Tab moves to Allow", "Enter iptal eder, Tab İzin ver'e geçer" },
    { "Gemini wants to run this command as administrator:", "Gemini bu komutu yönetici olarak çalıştırmak istiyor:" },
    { "Gemini wants to move this to the Recycle Bin:", "Gemini bunu Geri Dönüşüm Kutusu'na taşımak istiyor:" },
    { "Gemini wants to move these %u items to the Recycle Bin:", "Gemini bu %u öğeyi Geri Dönüşüm Kutusu'na taşımak istiyor:" },
    { "Gemini wants to uninstall this software:", "Gemini bu yazılımı kaldırmak istiyor:" },
    { "You can bring it back from the Recycle Bin.", "Geri Dönüşüm Kutusu'ndan geri getirebilirsin." },
    { "You can bring them back from the Recycle Bin.", "Geri Dönüşüm Kutusu'ndan geri getirebilirsin." },
    { "Moves %s, which the system or your files need, to the Recycle Bin", "Sistemin ya da dosyalarının ihtiyaç duyduğu %s konumunu Geri Dönüşüm Kutusu'na taşır" },
    { "Also removes:", "Ayrıca kaldırılacaklar:" },
    { "Takes %u packages with it", "Beraberinde %u paketi götürür" },
    { "Ask Gemini about %s", "Gemini'ye sor: %s" },
    { "Looked in %s", "Bakıldı: %s" },
    { "Extracted %s to %s", "%s, %s konumuna çıkarıldı" },
    { "%s and %u more", "%s ve %u öğe daha" },
    { "Moved to the Recycle Bin: %s", "Geri Dönüşüm Kutusu'na taşındı: %s" },
    { "Searched for software: “%s”", "Yazılım arandı: “%s”" },
    { "Downloading %s…", "İndiriliyor: %s…" },
    { "Downloaded %s", "İndirildi: %s" },
    { "Could not download %s", "İndirilemedi: %s" },
    { "Installing %s…", "Kuruluyor: %s…" },
    { "Installed %s", "Kuruldu: %s" },
    { "Could not install %s", "Kurulamadı: %s" },
    { "Uninstalled %s", "Kaldırıldı: %s" },
    { "Could not uninstall %s", "Kaldırılamadı: %s" },
    { "Updating all software…", "Tüm yazılımlar güncelleniyor…" },
    { "Updated all software", "Tüm yazılımlar güncellendi" },
    { "Deletes everything in %s", "%s içindeki her şeyi siler" },
    { "Deletes %s, which the system or your files need", "Sistemin ya da dosyalarının ihtiyaç duyduğu %s konumunu siler" },
    { "Deletes folders and everything in them: %s", "Klasörleri ve içlerindeki her şeyi siler: %s" },
    { "Deletes for good: %s", "Kalıcı olarak siler: %s" },
    { "Not there now, so nothing to delete: %s", "Şu an yok, silinecek bir şey yok: %s" },
    { "Deletes empty folders: %s", "Boş klasörleri siler: %s" },
    { "Moves %s, which the system or your files need", "Sistemin ya da dosyalarının ihtiyaç duyduğu %s konumunu taşır" },
    { "Overwrites: %s", "Üzerine yazar: %s" },
    { "Writes straight to a disk: %s", "Doğrudan diske yazar: %s" },
    { "Can erase a disk or a partition", "Bir diski ya da bölümü silebilir" },
    { "Changes the permissions or owner of %s", "%s için izinleri ya da sahibi değiştirir" },
    { "Destroys files so they cannot be recovered: %s", "Dosyaları kurtarılamayacak biçimde yok eder: %s" },
    { "Empties or shortens: %s", "Boşaltır ya da kısaltır: %s" },
    { "Deletes files and folders that Git does not track", "Git'in izlemediği dosya ve klasörleri siler" },
    { "Deletes files that Git does not track", "Git'in izlemediği dosyaları siler" },
    { "Throws away changes that are not committed", "Commit edilmemiş değişiklikleri atar" },
    { "Overwrites or deletes history on the server", "Sunucudaki geçmişin üzerine yazar ya da siler" },
    { "Deletes files in the destination that the source does not have", "Hedefte olup kaynakta olmayan dosyaları siler" },
    { "Deletes the source files after copying them", "Kopyaladıktan sonra kaynak dosyaları siler" },
    { "Uninstalls a part of the system: %s", "Sistemin bir parçasını kaldırır: %s" },
    { "Uninstalls software and everything that needs it: %s", "Yazılımı ve ona ihtiyaç duyan her şeyi kaldırır: %s" },
    { "Uninstalls software that other software needs: %s", "Başka yazılımların ihtiyaç duyduğu yazılımı kaldırır: %s" },
    { "Uninstalls software: %s", "Yazılımı kaldırır: %s" },
    { "Uninstalls all Flatpak software", "Tüm Flatpak yazılımlarını kaldırır" },
    { "Empties the package cache", "Paket önbelleğini boşaltır" },
    { "Shuts down or restarts the computer, or ends the session: unsaved work is lost", "Bilgisayarı kapatır, yeniden başlatır ya da oturumu kapatır: kaydedilmemiş işler kaybolur" },
    { "Stops all of your programs", "Tüm programlarını durdurur" },
    { "Deletes your scheduled tasks", "Zamanlanmış görevlerini siler" },
    { "Empties the Recycle Bin: what is in it is gone for good", "Geri Dönüşüm Kutusu'nu boşaltır: içindekiler kalıcı olarak gider" },
    { "Moves to the Recycle Bin: %s", "Geri Dönüşüm Kutusu'na taşır: %s" },
    { "Builds what it runs while it runs, so Run7 cannot check it", "Ne çalıştıracağını çalışırken oluşturuyor, bu yüzden Run7 denetleyemez" },
    { "Runs commands that another program hands it, such as a download", "Başka bir programın verdiği komutları çalıştırır (ör. bir indirmeyi)" },
    { "Deletes every file in a list that another command makes", "Başka bir komutun ürettiği listedeki her dosyayı siler" },
    { "Deletes everything that find matches", "find'ın bulduğu her şeyi siler" },
    { "Reads files that may hold passwords or keys", "Parola ya da anahtar içerebilecek dosyaları okur" },
    { "Starts copies of itself until the computer stops responding", "Bilgisayar yanıt vermez olana dek kendi kopyalarını başlatır" },
    { "Searched the web for “%s”", "Web'de arandı: “%s”" },
    { "Sources:", "Kaynaklar:" },
    { "Search Google:", "Google'da ara:" },
    { "Gemini wants to read this web page:", "Gemini bu web sayfasını okumak istiyor:" },
    { "Gemini wants to open this web address:", "Gemini bu web adresini açmak istiyor:" },
    { "Gemini has read files or command output of this computer in this chat: the address could carry some of it to the site.",
      "Gemini bu sohbette bu bilgisayarın dosyalarını ya da komut çıktılarını okudu: adres bunların bir kısmını siteye taşıyabilir." },
    { "Google does not allow web search with this API key (its free tier does not include it): Gemini answers without searching.",
      "Google bu API anahtarıyla web aramasına izin vermiyor (ücretsiz katmanda yok): Gemini aramadan cevaplıyor." },
    { "Web search's quota is used up for now: Gemini answers without searching.",
      "Web aramasının kotası şimdilik doldu: Gemini aramadan cevaplıyor." },
    { "Web search is not available now: Gemini answers without searching.", "Web araması şu an kullanılamıyor: Gemini aramadan cevaplıyor." },
    { "The quota for reading web pages is used up for now: Gemini answers without them.",
      "Web sayfası okuma kotası şimdilik doldu: Gemini sayfalar olmadan cevaplıyor." },
    { "Web pages cannot be read now: Gemini answers without them.", "Web sayfaları şu an okunamıyor: Gemini sayfalar olmadan cevaplıyor." },
    { "%s cannot be used now: Gemini uses the other web tools.", "%s şu an kullanılamıyor: Gemini diğer web araçlarını kullanıyor." },
    { "not in this API key's plan", "bu API anahtarının planında yok" },
    { "its quota is used up for now", "kotası şimdilik doldu" },
    { "not available now", "şu an kullanılamıyor" },
    { "found nothing", "bir şey bulamadı" },
    { "the site refused it, or it is not a page", "site reddetti ya da bu bir sayfa değil" },
    { "it does not answer now; skipped for a while", "şu an cevap vermiyor; bir süre atlanacak" },
    { "it did not answer", "cevap vermedi" },
    { "1 web search", "1 web araması" },
    { "%u web searches", "%u web araması" },
    { "1 page read", "1 sayfa okundu" },
    { "%u pages read", "%u sayfa okundu" },
    { "1 source", "1 kaynak" },
    { "%u sources", "%u kaynak" },
    { "1 did not get through", "1 tanesi sonuç vermedi" },
    { "%u did not get through", "%u tanesi sonuç vermedi" },
    { "The web search did not get through", "Web araması sonuç vermedi" },
    { "Searched “%s”", "“%s” arandı" },
    { "Started %s", "%s başlatıldı" },
    { "Opened %s in %s", "%s, %s ile açıldı" },
    { "Created %u files in %s", "%u dosya oluşturuldu (%s)" },
    { "Create %u files?", "%u dosya oluşturulsun mu?" },
    { "Create %u folders?", "%u klasör oluşturulsun mu?" },
    { "Copy %u items?", "%u öğe kopyalansın mı?" },
    { "Move %u items?", "%u öğe taşınsın mı?" },
    { "Undo changes to %u items?", "%u öğedeki işlem geri alınsın mı?" },
    { "Undid changes to %u items", "%u öğedeki işlem geri alındı" },
    { "Run7 keeps edited files and preserves occupied destinations.", "Run7 değiştirilmiş dosyaları ve hedefteki mevcut öğeleri korur." },
    { "Created %u folders in %s", "%u klasör oluşturuldu (%s)" },
    { "Copied %u items to %s", "%u öğe %s konumuna kopyalandı" },
    { "Moved %u items to %s", "%u öğe %s konumuna taşındı" },
    { "Renamed the item to %s", "Öğe %s olarak yeniden adlandırıldı" },
    { "Created archive %s", "%s arşivi oluşturuldu" },
    { "Gemini wants to rename this item:", "Gemini bu öğeyi yeniden adlandırmak istiyor:" },
    { "Gemini wants to move these items:", "Gemini bu öğeleri taşımak istiyor:" },
    { "Moving this item could break the system or your files.", "Bu öğeyi taşımak sistemi veya dosyalarını bozabilir." },
    { "Sent extension search to %s", "Eklenti araması %s tarayıcısına gönderildi" },
    { "Extension store search", "Eklenti mağazası araması" },
    { "Gemini wants to open this with %s:", "Gemini bunu %s ile açmak istiyor:" },
    { "It is a program or script: opening it may run it.", "Bu bir program ya da betik: açmak onu çalıştırabilir." },
    { "This app can run what it opens as a program.", "Bu uygulama açtığını program olarak çalıştırabilir." },
    { "Playing %s", "%s oynatılıyor" },
    { "Paused %s", "%s duraklatıldı" },
    { "Played or paused %s", "%s oynatıldı ya da duraklatıldı" },
    { "Next track in %s", "%s: sonraki parça" },
    { "Previous track in %s", "%s: önceki parça" },
    { "Stopped %s", "%s durduruldu" },
    { "Volume of %s set to %d%%", "%s ses düzeyi %%%d yapıldı" },
    { "Moved %s by %d seconds", "%s %d saniye kaydırıldı" },
    { "Switched to %s", "%s öne getirildi" },
    { "Minimized %s", "%s simge durumuna küçültüldü" },
    { "Maximized %s", "%s ekranı kaplayacak biçimde büyütüldü" },
    { "Closed %s", "%s kapatıldı" },
    { "Gemini wants to close this window:", "Gemini bu pencereyi kapatmak istiyor:" },
    { "What is not saved in it may be lost.", "İçinde kaydedilmemiş olanlar kaybolabilir." },
    { "Gemini wants to send this to %s:", "Gemini bunu %s sunucusuna göndermek istiyor:" },
    { "Gemini has read files or command output of this computer in this chat: what it sends could carry some of it to that server.",
      "Gemini bu sohbette bu bilgisayarın dosyalarını ya da komut çıktılarını okudu: gönderdikleri bunların bir kısmını o sunucuya taşıyabilir." },
};

void strings_init(void)
{
    const char *const *languages = g_get_language_names();
    turkish = languages[0] && g_str_has_prefix(languages[0], "tr");
}

const char *T(const char *english)
{
    if (!turkish)
        return english;
    for (size_t i = 0; i < G_N_ELEMENTS(Turkish); ++i)
    {
        if (strcmp(Turkish[i][0], english) == 0)
            return Turkish[i][1];
    }
    return english;
}
