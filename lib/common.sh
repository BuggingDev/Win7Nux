# shellcheck shell=bash
# shellcheck disable=SC2034  # the variables are used by the scripts that source this file
# Win7Nux: shared settings and helpers. Sourced by every other script.

W7N_REPO_URL="https://github.com/BuggingDev/Win7Nux.git"
W7N_PREFIX=/usr/local/lib/win7nux     # installed scripts and data
W7N_STATE=/var/lib/win7nux            # sources, builds, staging, state (root only)
W7N_LOG_DIR=/var/log/win7nux
WATERFOX_DIR=${W7N_TEST_WATERFOX_DIR:-/opt/waterfox}   # Waterfox (AUR waterfox-bin); the variable is for tests

ATP_SESSION_FILE=/usr/share/wayland-sessions/aerothemeplasma.desktop
ATP_SHELL=io.gitgud.wackyideas.desktop
ATP_TOP_URL="https://gitgud.io/aeroshell/atp/aerothemeplasma.git"

# Run7 is built from the source shipped with Win7Nux.
W7N_RUN7_PACKAGES=(cmake ninja gcc pkgconf wayland wayland-protocols plasma-wayland-protocols
    libxkbcommon cairo pango glib2 curl json-glib dbus rsync qt6-base python tk
    imagemagick poppler spectacle tesseract tesseract-data-eng tesseract-data-tur wl-clipboard yt-dlp)

w7n_is_wsl() {
    [ -n "${WSL_DISTRO_NAME:-}" ] || grep -qi microsoft /proc/sys/kernel/osrelease 2>/dev/null
}

# Repositories Win7Nux builds, in build order: AeroThemePlasma (same order
# and options as upstream install.sh), then the Windows 7 programs:
# TuxManager7 (Task Manager), libAeroQt and the Linux Explorer fork (Explorer,
# the Computer window and the Control Panel).
# Fields: name|url|branch mode|extra cmake options, or "qmake"|kind
#   branch mode b = Plasma/<major.minor> branch, d = default branch
#   kind: empty = part of the desktop, data = nothing compiled (rebuilt only
#   when upstream changes), app = a program the desktop works without
ATP_COMPONENTS=(
    "libplasma|https://gitgud.io/aeroshell/libplasma.git|b||"
    "uac-polkit-agent|https://gitgud.io/aeroshell/uac-polkit-agent.git|b|-DCMAKE_INSTALL_LIBEXECDIR=lib|"
    "smod|https://gitgud.io/aeroshell/smod.git|b||"
    "aeroshell-workspace|https://gitgud.io/aeroshell/aeroshell-workspace.git|b||"
    "aeroshell-kwin-components|https://gitgud.io/aeroshell/aeroshell-kwin-components.git|b|-DKWIN_BUILD_WAYLAND=ON|"
    "aeroshell-sddm-kcm|https://gitgud.io/aeroshell/aeroshell-sddm-kcm.git|b||"
    "aerothemeplasma-icons|https://gitgud.io/aeroshell/atp/aerothemeplasma-icons.git|d||data"
    "aerothemeplasma-sounds|https://gitgud.io/aeroshell/atp/aerothemeplasma-sounds.git|d||data"
    "aerothemeplasma|${ATP_TOP_URL}|b|-DCMAKE_INSTALL_LIBEXECDIR=lib|"
    "TuxManager7|https://github.com/BuggingDev/TuxManager7.git|d|qmake|app"
    # In /usr: Arch's loader does not search /usr/local/lib
    "libaero-qt|https://gitgud.io/atmk/libaero-qt.git|d||app"
    "linux-explorer|https://github.com/BuggingDev/linux-explorer.git|d|-DCMAKE_INSTALL_PREFIX=/usr/local|app"
)

# Packages whose upgrade can break the compiled parts of AeroThemePlasma.
# Keep in sync with system/90-win7nux-rebuild.hook.
W7N_ABI_PKGS=(libplasma kwin plasma-workspace plasma-desktop kdecoration plasma5support
    plasma-activities layer-shell-qt qt6-base qt6-declarative qt6-wayland qt6-5compat)

if [ -z "${LANG:-}" ] && [ -r /etc/locale.conf ]; then
    LANG=$(sed -n 's/^LANG=//p' /etc/locale.conf | tr -d '"' | head -n1)
    export LANG
fi
# Qt tools (kwriteconfig6...) complain loudly without a UTF-8 locale, which
# pacman hooks and sudo often do not have.
case "$(locale charmap 2>/dev/null)" in
    UTF-8) ;;
    *) export LC_CTYPE=C.UTF-8 ;;
esac

# t "English text" "Türkçe metin": pick the message language from the locale.
t() {
    case "${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}" in
        tr*) printf '%s' "$2" ;;
        *) printf '%s' "$1" ;;
    esac
}

if [ -t 1 ]; then
    C_B=$'\e[1m' C_G=$'\e[32m' C_Y=$'\e[33m' C_R=$'\e[31m' C_0=$'\e[0m'
else
    C_B='' C_G='' C_Y='' C_R='' C_0=''
fi
msg()  { printf '%s==>%s %s%s%s\n' "$C_B$C_G" "$C_0" "$C_B" "$*" "$C_0"; }
info() { printf '    %s\n' "$*"; }
warn() { printf '%s==> %s%s %s\n' "$C_B$C_Y" "$(t 'WARNING:' 'UYARI:')" "$C_0" "$*" >&2; }
die()  { printf '%s==> %s%s %s\n' "$C_B$C_R" "$(t 'ERROR:' 'HATA:')" "$C_0" "$*" >&2; exit 1; }

# Major.minor of an Arch package version string: "1:6.8.4-1.1" -> "6.8"
mm_of() { printf '%s\n' "$1" | sed -E 's/^[0-9]+://; s/^([0-9]+)\.([0-9]+).*/\1.\2/'; }

# Installed Plasma version, major.minor ("6.8"), empty if Plasma is missing.
plasma_mm() {
    local v
    v=$(pacman -Q plasma-workspace 2>/dev/null | awk '{print $2}')
    [ -n "$v" ] && mm_of "$v"
}

# Send a desktop notification to every active graphical session (run as root).
notify_users() {
    local title=$1 body=$2 icon=${3:-preferences-desktop-theme} sid uid user
    command -v loginctl >/dev/null 2>&1 || return 0
    for sid in $(loginctl list-sessions --no-legend 2>/dev/null | awk '{print $1}'); do
        [ "$(loginctl show-session "$sid" -p Active --value 2>/dev/null)" = yes ] || continue
        case "$(loginctl show-session "$sid" -p Type --value 2>/dev/null)" in
            wayland|x11) ;;
            *) continue ;;
        esac
        uid=$(loginctl show-session "$sid" -p User --value 2>/dev/null)
        user=$(id -nu "$uid" 2>/dev/null) || continue
        [ -S "/run/user/$uid/bus" ] || continue
        runuser -u "$user" -- env XDG_RUNTIME_DIR="/run/user/$uid" \
            DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$uid/bus" \
            busctl --user call org.freedesktop.Notifications /org/freedesktop/Notifications \
            org.freedesktop.Notifications Notify susssasa\{sv\}i \
            Win7Nux 0 "$icon" "$title" "$body" 0 0 -1 >/dev/null 2>&1 || true
    done
}
