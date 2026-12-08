#!/usr/bin/env bash
# Win7Nux: install Segoe UI and the other Windows 7 UI fonts system wide.
# Runs as root. Microsoft fonts are never downloaded or shipped by this
# script: it copies them from a font folder you name, from your user font
# folder, or from a Windows installation on this computer (read-only mount).
#
#   fonts.sh [--user NAME] [FONT_DIR...]
# Exit status: 0 = Segoe UI is installed, 3 = no source found.
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"
[ "$(id -u)" -eq 0 ] || die "$(t 'must run as root' 'root olarak çalışmalı')"

TARGET_USER=""
DIRS=()
while [ $# -gt 0 ]; do
    case "$1" in
        --user) TARGET_USER=$2; shift 2 ;;
        *) DIRS+=("$1"); shift ;;
    esac
done

DEST=/usr/local/share/fonts/win7nux
# Segoe UI family, Lucida Console (boot screen), Consolas, Tahoma.
# Segoe UI Emoji is left out on purpose: it would replace Noto Color Emoji.
PATTERNS=(segoeui.ttf segoeuib.ttf segoeuii.ttf segoeuiz.ttf segoeuil.ttf seguili.ttf
    segoeuisl.ttf seguisli.ttf seguisb.ttf seguisbi.ttf seguibl.ttf seguibli.ttf
    seguisym.ttf lucon.ttf consola.ttf consolab.ttf consolai.ttf consolaz.ttf
    tahoma.ttf tahomabd.ttf)

have_segoe() { [ -n "$(fc-list ':family=Segoe UI' family 2>/dev/null)" ]; }

copy_from() { # dir -> 0 if segoeui.ttf was copied
    local dir=$1 p f n=0
    [ -d "$dir" ] || return 1
    [ -n "$(find "$dir" -maxdepth 1 -iname segoeui.ttf -print -quit 2>/dev/null)" ] || return 1
    install -d -m 755 "$DEST"
    for p in "${PATTERNS[@]}"; do
        f=$(find "$dir" -maxdepth 1 -iname "$p" -print -quit 2>/dev/null)
        [ -n "$f" ] || continue
        install -m 644 "$f" "$DEST/$p" && n=$((n + 1))
    done
    info "$(t "copied $n font files from $dir" "$dir klasöründen $n yazı tipi kopyalandı")"
    return 0
}

windows_fonts_dir() { # mount root -> prints <root>/Windows/Fonts (any case)
    local win fonts
    win=$(find "$1" -maxdepth 1 -iname windows -type d -print -quit 2>/dev/null)
    [ -n "$win" ] || return 1
    fonts=$(find "$win" -maxdepth 1 -iname fonts -type d -print -quit 2>/dev/null)
    [ -n "$fonts" ] && printf '%s\n' "$fonts"
}

finish() {
    fc-cache -f >/dev/null 2>&1
    have_segoe
}

if have_segoe && [ "${#DIRS[@]}" -eq 0 ]; then
    info "$(t 'Segoe UI is already installed' 'Segoe UI zaten kurulu')"
    exit 0
fi

# 1. folders given on the command line
for d in "${DIRS[@]}"; do
    copy_from "$d" && { finish; exit $?; }
done

# 2. the user's own font folders (make them visible to the login screen too)
if [ -n "$TARGET_USER" ]; then
    home=$(getent passwd "$TARGET_USER" | cut -d: -f6)
    for d in "$home/.local/share/fonts" "$home/.fonts"; do
        [ -d "$d" ] || continue
        f=$(find "$d" -iname segoeui.ttf -print -quit 2>/dev/null)
        [ -n "$f" ] && copy_from "$(dirname "$f")" && { finish; exit $?; }
    done
fi

# 3. Windows installations that are already mounted
while IFS= read -r mp; do
    [ -n "$mp" ] || continue
    fd=$(windows_fonts_dir "$mp") && copy_from "$fd" && { finish; exit $?; }
done < <({ findmnt -rn -t ntfs,ntfs3,fuseblk -o TARGET 2>/dev/null; ls -d /mnt/* /run/media/*/* /media/* 2>/dev/null; } | sed 's/\\x20/ /g' | sort -u)

# 4. Windows partitions that are not mounted: mount read-only, copy, unmount
TMP_MNT=$(mktemp -d /run/win7nux-fonts.XXXXXX)
cleanup() { mountpoint -q "$TMP_MNT" && umount "$TMP_MNT"; rmdir "$TMP_MNT" 2>/dev/null; }
trap cleanup EXIT
while read -r dev fstype; do
    [ "$fstype" = ntfs ] || continue
    findmnt -rn -S "$dev" >/dev/null 2>&1 && continue   # mounted: handled above
    mounted=0
    for opts in "-t ntfs3 -o ro,noexec,nosuid,nodev" "-t ntfs3 -o ro,noexec,nosuid,nodev,force" "-t ntfs-3g -o ro,noexec,nosuid,nodev"; do
        # shellcheck disable=SC2086
        if mount $opts "$dev" "$TMP_MNT" 2>/dev/null; then mounted=1; break; fi
    done
    [ "$mounted" = 1 ] || continue
    if fd=$(windows_fonts_dir "$TMP_MNT") && copy_from "$fd"; then
        umount "$TMP_MNT"
        finish
        exit $?
    fi
    umount "$TMP_MNT"
done < <(lsblk -rpno NAME,FSTYPE 2>/dev/null)

have_segoe && exit 0
exit 3
