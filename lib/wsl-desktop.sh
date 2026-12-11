# shellcheck shell=bash
# Sourced by the headless WSL session before it starts the compositor.

w7n_wsl_desktop_environment() {
    local helper
    helper=$(dirname -- "${BASH_SOURCE[0]}")
    . "$helper/common.sh"
    . "$helper/recovery.sh"
    if w7n_aero_ready; then
        export XDG_CONFIG_HOME="${XDG_CONFIG_HOME:-$HOME/.config}"
        export XDG_CONFIG_DIRS="/etc/xdg/aerothemeplasma:${XDG_CONFIG_DIRS:-/etc/xdg}"
        export PLASMA_DEFAULT_SHELL=$ATP_SHELL
        export QML_DISABLE_DISTANCEFIELD="$(kreadconfig6 --file aerothemeplasmarc --group General --key qmlDisableDistanceField --default 1)"
        export USE_UAC_AGENT=1
    else
        # The stock session needs its own KWin and Plasma config. Keep all
        # files and Aero settings in the user's usual home directory.
        export XDG_CONFIG_HOME="${XDG_STATE_HOME:-$HOME/.local/state}/win7nux/plasma-fallback"
        mkdir -p "$XDG_CONFIG_HOME" || return 1
        export XDG_CONFIG_DIRS=/etc/xdg
        export PLASMA_DEFAULT_SHELL=org.kde.plasma.desktop
        export QML_DISABLE_DISTANCEFIELD=0 USE_UAC_AGENT=0
    fi
}
