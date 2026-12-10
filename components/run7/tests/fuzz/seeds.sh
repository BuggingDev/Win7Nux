#!/bin/sh
# Seeds from this system for the targets whose inputs have a structure random
# bytes seldom find. They go to the corpus folders: tests/fuzz/seeds.sh [build folder]
out=${1:-build-fuzz}

# A Qt plugin's metadata note, in a small ELF file and bare (see fuzz/plugin.c)
# A settings page's, whose metadata has translated names and keywords
plugin=$(ls /usr/lib*/qt6/plugins/plasma/kcms/systemsettings/kcm_*.so 2>/dev/null | head -1)
if [ -n "$plugin" ] && command -v objcopy >/dev/null; then
    mkdir -p "$out/corpus-plugin"
    tmp=$(mktemp -d)
    if objcopy -j .note.qt.metadata "$plugin" "$tmp/note.so" 2>/dev/null \
        && objcopy -O binary -j .note.qt.metadata "$plugin" "$tmp/note.bin" 2>/dev/null; then
        { printf '\0'; cat "$tmp/note.so"; } >"$out/corpus-plugin/seed-elf"
        # The description follows the note's 12-byte header and 12-byte name
        { printf '\1'; tail -c +25 "$tmp/note.bin"; } >"$out/corpus-plugin/seed-note"
    fi
    rm -rf "$tmp"
fi

# Icon caches: a small theme with names fuzz/icons.c looks up, and hicolor's own
if command -v gtk-update-icon-cache >/dev/null; then
    mkdir -p "$out/corpus-icons"
    tmp=$(mktemp -d)
    mkdir -p "$tmp/16x16/apps" "$tmp/32x32/apps" "$tmp/32x32/places" "$tmp/scalable/apps"
    touch "$tmp/16x16/apps/folder.png" "$tmp/32x32/places/folder.png" "$tmp/scalable/apps/folder.svg" \
        "$tmp/32x32/apps/computer.png" "$tmp/16x16/apps/a.xpm" "$tmp/scalable/apps/user-home.svg"
    gtk-update-icon-cache --force --ignore-theme-index --index-only --quiet "$tmp" && cp "$tmp/icon-theme.cache" "$out/corpus-icons/seed-small"
    rm -rf "$tmp"
    if [ -f /usr/share/icons/hicolor/icon-theme.cache ]; then
        cp /usr/share/icons/hicolor/icon-theme.cache "$out/corpus-icons/seed-hicolor"
    fi
fi
exit 0
