#!/usr/bin/env bash
# Win7Nux: one-time setup inside the first Windows 7 (AeroThemePlasma)
# session. Both steps need a running Plasma session:
#   - Windows 7 wallpaper on the new desktop
#   - Win+Tab = Flip 3D, Alt+Tab = Aero thumbnails (set live in kglobalaccel)
#   - Win+E = Explorer instead of Dolphin, when Explorer is installed
# Started from /etc/xdg/autostart; does nothing in other sessions or later.
set -uo pipefail

STATE_DIR=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
FLAG=$STATE_DIR/first-login.done
[ -e "$FLAG" ] && exit 0

in_atp() {
    local pid
    [ "${PLASMA_DEFAULT_SHELL:-}" = io.gitgud.wackyideas.desktop ] && return 0
    pid=$(pgrep -u "$(id -u)" -x plasmashell | head -n1) || return 1
    grep -qx 'PLASMA_DEFAULT_SHELL=io.gitgud.wackyideas.desktop' < <(tr '\0' '\n' <"/proc/$pid/environ" 2>/dev/null)
}

for _ in $(seq 1 90); do
    busctl --user status org.kde.plasmashell >/dev/null 2>&1 && break
    sleep 1
done
in_atp || exit 0
sleep 5   # let the panel and the desktop finish loading

WP=/usr/local/share/wallpapers/Win7Nux
if [ -d "$WP" ]; then
    plasma-apply-wallpaperimage "$WP" >/dev/null 2>&1 || true
fi

# Qt key codes: Alt 0x08000000, Shift 0x02000000, Meta 0x10000000, Tab 0x01000001
ALT_TAB=150994945 ALT_SHIFT_TAB=184549377 META_TAB=285212673 META_SHIFT_TAB=318767105
set_keys() { # action keycode...
    local action=$1 k
    shift
    local args=(4 kwin "$action" KWin "$action" $#)
    for k in "$@"; do args+=(4 "$k" 0 0 0); done
    busctl --user call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel \
        setForeignShortcutKeys 'asa(ai)' "${args[@]}" >/dev/null 2>&1
}
# Free Meta+Tab first, then give it to Flip 3D.
set_keys "Walk Through Windows" "$ALT_TAB"
set_keys "Walk Through Windows (Reverse)" "$ALT_SHIFT_TAB"
set_keys "Walk Through Windows Alternative" "$META_TAB"
set_keys "Walk Through Windows Alternative (Reverse)" "$META_SHIFT_TAB"

# Meta 0x10000000 + E 0x45. Dolphin's launch shortcut is freed first.
META_E=268435525
launch_keys() { # desktop-file friendly-name keycode...
    local comp=$1 name=$2 k
    shift 2
    local args=(4 "$comp" _launch "$name" "$name" $#)
    for k in "$@"; do args+=(4 "$k" 0 0 0); done
    busctl --user call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel         setForeignShortcutKeys 'asa(ai)' "${args[@]}" >/dev/null 2>&1
}
if [ -x /usr/local/bin/explorer ]; then
    launch_keys org.kde.dolphin.desktop Dolphin
    launch_keys linux-explorer.desktop "File Explorer" "$META_E"
fi

mkdir -p "$STATE_DIR"
touch "$FLAG"
