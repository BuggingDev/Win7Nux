#!/usr/bin/env bash
# Start the bundled launcher in an existing Aero session or reload its addons.
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
# shellcheck source=common.sh
. "$here/common.sh"

mode=${1:-reload}
refresh_gadgets() {
    local user_gadgets=${XDG_DATA_HOME:-$HOME/.local/share}/plasma/plasmoids gadget destination
    for gadget in /usr/local/share/plasma/plasmoids/org.win7nux.gadget.*/; do
        destination=$user_gadgets/$(basename "$gadget")
        # User packages take precedence over the installed ones.
        [ -d "$destination" ] || continue
        rsync -rlptc --omit-dir-times -- "$gadget" "$destination/"
    done
}
case "$mode" in
    start|reload-run7) ;;
    reload) refresh_gadgets ;;
    refresh-gadgets) refresh_gadgets; exit 0 ;;
    *) die "usage: $0 start|reload|reload-run7|refresh-gadgets" ;;
esac

export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$UID}
export DBUS_SESSION_BUS_ADDRESS=${DBUS_SESSION_BUS_ADDRESS:-unix:path=$XDG_RUNTIME_DIR/bus}

wait_bus() {
    local service=$1 attempt
    for ((attempt = 0; attempt < 40; ++attempt)); do
        busctl --user --timeout=1 status "$service" >/dev/null 2>&1 && return 0
        sleep 0.25
    done
    die "$(t "The session did not start $service" "Oturum $service servisini başlatamadı")"
}

if [ "$mode" = start ]; then
    wait_bus org.kde.plasmashell
fi

plasma_pid=$(pgrep -u "$UID" -xo plasmashell || true)
if [ -z "$plasma_pid" ]; then
    info "$(t 'Run7 and the gadgets will load when Plasma starts.' 'Run7 ve araçlar Plasma açıldığında yüklenir.')"
    exit 0
fi

# A WSLg terminal can point at a different compositor from the Aero desktop.
session_env=()
wayland_display=
while IFS= read -r -d '' setting; do
    case "$setting" in
        WAYLAND_DISPLAY=*) wayland_display=${setting#*=} ;;
    esac
    case "$setting" in
        WAYLAND_DISPLAY=*|DISPLAY=*|XDG_RUNTIME_DIR=*|DBUS_SESSION_BUS_ADDRESS=*|QT_QPA_PLATFORM=*|\
        XDG_MENU_PREFIX=*|XDG_CONFIG_HOME=*|XDG_CONFIG_DIRS=*|XDG_DATA_DIRS=*|XDG_CURRENT_DESKTOP=*|XDG_SESSION_TYPE=*|\
        DESKTOP_SESSION=*|PLASMA_DEFAULT_SHELL=*|QML_DISABLE_DISTANCEFIELD=*|USE_UAC_AGENT=*)
            export "$setting"
            session_env+=("--setenv=$setting")
            ;;
    esac
done <"/proc/$plasma_pid/environ"
wait_bus org.kde.plasmashell

if [ -z "$wayland_display" ]; then
    info "$(t 'Run7 and the gadgets will load at the next Plasma Wayland login.' \
        'Run7 ve araçlar bir sonraki Plasma Wayland oturumunda yüklenir.')"
    exit 0
fi

wait_exit() {
    local name=$1 attempt
    for ((attempt = 0; attempt < 40; ++attempt)); do
        pgrep -u "$UID" -x "$name" >/dev/null || return 0
        sleep 0.25
    done
    die "$(t "$name is still running" "$name hâlâ çalışıyor")"
}

if [ "$mode" != start ] && systemctl --user is-active --quiet app-run7@autostart.service; then
    systemctl --user restart app-run7@autostart.service
else
    if [ "$mode" != start ]; then
        pkill -TERM -u "$UID" -x run7 || true
        wait_exit run7
    fi
    systemd-run --user --quiet --collect "${session_env[@]}" /usr/local/bin/run7 --background
fi
wait_bus io.github.buggingdev.Run7

# Win7Nux: watch the taskbar layout and restore it if it breaks
# (lib/taskbar-guard.sh; its lock keeps a single watcher per session)
if ! systemctl --user is-active --quiet win7nux-taskbar-guard.service 2>/dev/null; then
    systemd-run --user --quiet --collect --unit=win7nux-taskbar-guard \
        /usr/local/lib/win7nux/taskbar-guard.sh watch || true
fi

if [ "$mode" = reload ]; then
    if systemctl --user is-active --quiet plasma-plasmashell.service; then
        systemctl --user restart plasma-plasmashell.service
    else
        kquitapp6 plasmashell || kill -TERM "$plasma_pid"
        wait_exit plasmashell
        systemd-run --user --quiet --collect "${session_env[@]}" /usr/bin/plasmashell
    fi
    wait_bus org.kde.plasmashell
    msg "$(t 'Run7 and the updated gadgets are active.' 'Run7 ve güncellenen araçlar etkin.')"
fi
