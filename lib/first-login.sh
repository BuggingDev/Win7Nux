#!/usr/bin/env bash
# Win7Nux: one-time setup inside the first Windows 7 (AeroThemePlasma)
# session. The steps need a running Plasma session:
#   - Windows 7 wallpaper on the new desktop
#   - the Windows 7 keyboard shortcuts of shortcuts.sh, set live in kglobalaccel
#   - the virtual desktop dots on the taskbar, left of the notification area
#     (once, also for installs whose first login came before them; taken off,
#     they stay off)
# Started from /etc/xdg/autostart; does nothing in other sessions or later.
set -uo pipefail

STATE_DIR=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
FLAG=$STATE_DIR/first-login.done
DOTS=$STATE_DIR/desktop-dots.done
[ -e "$FLAG" ] && [ -e "$DOTS" ] && exit 0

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

HERE=$(dirname "$(readlink -f "$0")")
mkdir -p "$STATE_DIR"

if [ ! -e "$FLAG" ]; then
    WP=/usr/local/share/wallpapers/Win7Nux
    if [ -d "$WP" ]; then
        plasma-apply-wallpaperimage "$WP" >/dev/null 2>&1 || true
    fi

    # Windows 7 keyboard shortcuts (Win+Tab = Flip 3D, Win+E = Explorer, Win+Up,
    # ...), set live in kglobalaccel: the table is in shortcuts.sh
    # shellcheck source=shortcuts.sh
    . "$HERE/shortcuts.sh"
    w7n_shortcuts_live
    touch "$FLAG"
fi

# The virtual desktop dots, dropped left of the notification area
# (config/desktop-dots.js; installed next to this script, or in the checkout)
if [ ! -e "$DOTS" ] && [ -d /usr/local/share/plasma/plasmoids/org.win7nux.desktops ]; then
    js=$HERE/config/desktop-dots.js
    [ -f "$js" ] || js=$HERE/../config/desktop-dots.js
    if [ -f "$js" ] && busctl --user call org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell \
        evaluateScript s "$(cat "$js")" >/dev/null 2>&1; then
        touch "$DOTS"
    fi
fi
