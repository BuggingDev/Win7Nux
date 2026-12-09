#!/usr/bin/env bash
# Win7Nux: one-time setup inside the first Windows 7 (AeroThemePlasma)
# session. Both steps need a running Plasma session:
#   - Windows 7 wallpaper on the new desktop
#   - the Windows 7 keyboard shortcuts of shortcuts.sh, set live in kglobalaccel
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

# Windows 7 keyboard shortcuts (Win+Tab = Flip 3D, Win+E = Explorer, Win+Up,
# ...), set live in kglobalaccel: the table is in shortcuts.sh
# shellcheck source=shortcuts.sh
. "$(dirname "$(readlink -f "$0")")/shortcuts.sh"
w7n_shortcuts_live

mkdir -p "$STATE_DIR"
touch "$FLAG"
