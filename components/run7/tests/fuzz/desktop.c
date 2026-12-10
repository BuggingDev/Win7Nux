// SPDX-License-Identifier: MIT
// Fuzz target: desktop entries as Run7 reads them, and the matching of what they hold.

#include "engine.h"

#include "../../src/apps.c"

#include <sys/mman.h>
#include <unistd.h>

static int file = -1;
static char path[64];

const char *const fuzz_seeds[] = {
    "[Desktop Entry]\nType=Application\nName=System Settings\nName[tr]=Sistem Ayarlar\xc4\xb1\nGenericName=Control Panel\n"
    "Comment=Configure the system\nComment[tr]=Sistemi yap\xc4\xb1land\xc4\xb1r\nIcon=preferences-system\nExec=systemsettings %u\n"
    "Keywords=settings;config;\nX-KDE-Keywords=system,setup\nOnlyShowIn=KDE;\nTryExec=sh\n\n[Desktop Action New]\nName=New\nExec=x\n",
    "[Desktop Entry]\nType=Application\nNoDisplay=true\nX-KDE-AliasFor=systemsettings\nExec=systemsettings kcm_soundtheme\n"
    "Icon=emblem-music-symbolic\nName=System Sounds\nName[tr]=Sistem Sesleri\n",
    "[Desktop Entry]\nType=Application\nName=Esc\\saped\\n\\t\\\\\nExec=env FOO=1 \"/usr/bin/a b\" --x\nHidden=false\n",
    NULL,
};
const char *const fuzz_dictionary[] = { "[Desktop Entry]\n", "Type=Application\n", "Name=", "Name[tr]=", "Name[tr_TR]=", "Comment=",
                                        "GenericName=", "Keywords=", "X-KDE-Keywords=", "Exec=", "Exec=systemsettings kcm_soundtheme\n",
                                        "Icon=", "NoDisplay=true\n", "Hidden=true\n", "OnlyShowIn=KDE;\n", "NotShowIn=", "TryExec=",
                                        "\\s", "\\n", "\\", "[", "]", "=", ";", ",", "\n", NULL };
const size_t fuzz_max_size = 16 * 1024;

void fuzz_init(void)
{
    file = memfd_create("fuzz-desktop", MFD_CLOEXEC);
    snprintf(path, sizeof path, "/proc/self/fd/%d", file);
    g_setenv("XDG_CURRENT_DESKTOP", "KDE", TRUE);
    g_setenv("LANGUAGE", "tr_TR:tr", TRUE);
}

static void try(const char *id)
{
    App *app = read_entry(path, id);
    if (!app)
        return;
    static const char *const queries[] = { "sys", "system settings", "ss", "sistem", "\xc4\xb1", "a b", NULL };
    for (int i = 0; queries[i]; ++i)
    {
        g_autofree char *q = fold(queries[i]);
        match_text(app->f_name, q);
        match_text(app->f_generic, q);
        match_text(app->f_comment, q);
        match_text(app->f_keywords, q);
        match_text(app->f_exec, q);
    }
    app_free(app);
}

void fuzz_one(const uint8_t *data, size_t size)
{
    if (ftruncate(file, 0) != 0 || (size && pwrite(file, data, size, 0) != (ssize_t)size))
        return;
    try("fuzz.desktop");
    try("kcm_soundtheme.desktop");
}
