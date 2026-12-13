#!/usr/bin/env bash
# Win7Nux: write the Windows 7 settings into the current user's configuration.
# Runs as the user (never root). Safe to run again at any time.
#
# This is what AeroThemePlasma's first-run wizard does, without the wizard,
# plus the GTK, terminal, desktop and lightness settings.
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"
[ "$(id -u)" -ne 0 ] || die "$(t 'run this as your normal user, not root' 'bunu root ile değil, kendi kullanıcınla çalıştır')"
command -v kwriteconfig6 >/dev/null 2>&1 || die "kwriteconfig6 not found (KDE Frameworks 6)"

CFG=${XDG_CONFIG_HOME:-$HOME/.config}
STATE_DIR=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
XDG_ATP=/etc/xdg/aerothemeplasma
mkdir -p "$CFG" "$STATE_DIR"

kw() { kwriteconfig6 "$@" 2>/dev/null || true; }

# ------------------------------------------------------------------ backup
# The first run keeps the original files so uninstall.sh can put them back.
BACKUP=$STATE_DIR/backup-original
FILES=(kdeglobals kwinrc kcminputrc plasmarc ksplashrc kscreenlockerrc ksmserverrc klaunchrc
    kglobalshortcutsrc kded5rc krunnerrc baloofilerc aerothemeplasmarc Kvantum/kvantum.kvconfig
    gtk-3.0/settings.ini gtk-4.0/settings.ini xsettingsd/xsettingsd.conf
    kdedefaults/kdeglobals kdedefaults/kwinrc kdedefaults/kcminputrc kdedefaults/plasmarc
    kdedefaults/ksplashrc autostart/org.kde.discover.notifier.desktop
    autostart/baloo_file.desktop autostart/kup-daemon.desktop)
if [ ! -d "$BACKUP" ]; then
    mkdir -p "$BACKUP/config"
    : >"$BACKUP/absent.txt"
    for f in "${FILES[@]}"; do
        if [ -e "$CFG/$f" ]; then
            mkdir -p "$BACKUP/config/$(dirname "$f")"
            cp -a "$CFG/$f" "$BACKUP/config/$f"
        else
            echo "$f" >>"$BACKUP/absent.txt"
        fi
    done
    if [ -e "$HOME/.gtkrc-2.0" ]; then cp -a "$HOME/.gtkrc-2.0" "$BACKUP/gtkrc-2.0"; else echo .gtkrc-2.0 >>"$BACKUP/absent.txt"; fi
fi

# --------------------------------------------- AeroThemePlasma defaults
# The Windows 7 session puts /etc/xdg/aerothemeplasma first in XDG_CONFIG_DIRS,
# but values already in ~/.config (CachyOS ships Breeze Dark there) or in
# ~/.config/kdedefaults win over it. Copy every key into ~/.config instead.
merge_ini() { # source-file target-file
    local g k v part args parts
    awk '
        /^[[:space:]]*[#;]/ || /^[[:space:]]*$/ { next }
        /^\[.*\][[:space:]]*$/ { g = $0; sub(/^\[/, "", g); sub(/\][[:space:]]*$/, "", g); gsub(/\]\[/, "\034", g); next }
        /=/ { i = index($0, "="); printf "%s\035%s\035%s\n", g, substr($0, 1, i - 1), substr($0, i + 1) }
    ' "$1" | while IFS=$'\035' read -r g k v; do
        [ -n "$g" ] && [ -n "$k" ] || continue
        args=()
        IFS=$'\034' read -r -a parts <<<"$g"
        for part in "${parts[@]}"; do args+=(--group "$part"); done
        kw --file "$2" "${args[@]}" --key "$k" -- "$v"
    done
}

if [ -d "$XDG_ATP" ]; then
    for src in "$XDG_ATP"/*; do
        [ -f "$src" ] || continue
        case "${src##*/}" in
            kcm-about-distrorc) ;;   # only meant for the Windows 7 session
            kvantum.kvconfig) mkdir -p "$CFG/Kvantum"; merge_ini "$src" "$CFG/Kvantum/kvantum.kvconfig" ;;
            *) merge_ini "$src" "$CFG/${src##*/}" ;;
        esac
    done
fi

# The lock screen background named by upstream was renamed; use the existing one.
SDDM_BG=/usr/share/sddm/themes/sddm-theme-mod/background
if [ ! -e /usr/share/sddm/themes/sddm-theme-mod/bgtexture.jpg ] && [ -e "$SDDM_BG" ]; then
    for k in Image PreviewImage; do
        kw --file "$CFG/kscreenlockerrc" --group Greeter --group Wallpaper --group org.kde.image \
            --group General --key "$k" "file://$SDDM_BG"
    done
fi

# ------------------------------------------- look and feel (authui7 defaults)
F9="Segoe UI,9,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
F8="Segoe UI,8,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
apply_lnf() { # base directory (~/.config or ~/.config/kdedefaults)
    local d=$1
    mkdir -p "$d"
    kw --file "$d/kdeglobals" --group General --key ColorScheme Aero
    kw --file "$d/kdeglobals" --group Icons --key Theme "Windows 7 Aero"
    kw --file "$d/kdeglobals" --group KDE --key widgetStyle kvantum
    kw --file "$d/kdeglobals" --group KDE --key LookAndFeelPackage authui7
    kw --file "$d/kwinrc" --group TabBox --key LayoutName thumbnail_aero
    kw --file "$d/kwinrc" --group WindowSwitcher --key LayoutName thumbnail_aero
    kw --file "$d/kwinrc" --group org.kde.kdecoration2 --key library org.smod.smod
    kw --file "$d/kwinrc" --group org.kde.kdecoration2 --key theme SMOD
    kw --file "$d/plasmarc" --group Theme --key name Seven-Black
    kw --file "$d/kcminputrc" --group Mouse --key cursorTheme aero-drop
    kw --file "$d/kcminputrc" --group Mouse --key cursorSize 32
    kw --file "$d/ksplashrc" --group KSplash --key Theme authui7
    kw --file "$d/ksplashrc" --group KSplash --key Engine KSplashQML
}
apply_lnf "$CFG"
apply_lnf "$CFG/kdedefaults"   # "Defaults" buttons in System Settings stay Windows 7

for k in font menuFont toolBarFont; do kw --file kdeglobals --group General --key "$k" "$F9"; done
kw --file kdeglobals --group General --key smallestReadableFont "$F8"
# Qt wordSpacing adds one pixel per space to match the Win7 caption advances.
kw --file kdeglobals --group WM --key activeFont "Segoe UI,9,-1,5,400,0,0,0,0,0,0,0,0,1,0,1,,0,0"
kw --file kdeglobals --group General --key accentColorFromWallpaper false
kw --file kdeglobals --group Sounds --key Theme "Windows 7"
kw --file kdeglobals --group Sounds --key Enable true
# Windows 7 animation speed (CachyOS ships 4x faster animations)
kw --file kdeglobals --group KDE --key AnimationDurationFactor 1
# never switch away from the Windows 7 look automatically (day/night)
kw --file kdeglobals --group KDE --key AutomaticLookAndFeel false

# ------------------------------------------------------------- KWin
for e in smodpeekscript minimizeall aeroglassblur aeroglide smodglow smodpeekeffect \
    libkwin_effect_smodsnap launchfeedback fadingpopupsaero squashaero dimscreenaero aeroshell-thumbnails; do
    kw --file kwinrc --group Plugins --key "${e}Enabled" true
done
for e in blur contrast login logout maximize scale squash slide fade slidingpopups \
    slidingnotifications dialogparent fadingpopups windowaperture; do
    kw --file kwinrc --group Plugins --key "${e}Enabled" false
done
kw --file kwinrc --group TabBoxAlternative --key LayoutName flip3d
kw --file kwinrc --group TabBoxAlternative --key ShowDesktopMode 1
kw --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnLeft M
kw --file kwinrc --group org.kde.kdecoration2 --key ButtonsOnRight H_IAX
# Games: let full screen games tear (lowest latency, VRR friendly).
kw --file kwinrc --group Compositing --key AllowTearing true
# Aero Glass Blur draws the glass behind the browser frame (lib/waterfox.sh)
# only for the windows in its Firefox list (default "firefox"). On Wayland KWin
# names Waterfox's window after its executable, waterfox-bin; on X11 it is waterfox.
if [ ! -e "$STATE_DIR/waterfox.off" ]; then
    blurff=$(kreadconfig6 --file kwinrc --group Effect-aeroglassblur --key BlurFirefox --default firefox 2>/dev/null)
    kw --file kwinrc --group Effect-aeroglassblur --key BlurFirefox \
        "$(printf '%s\n' "${blurff:-firefox}" waterfox-bin waterfox waterfox-default | awk 'NF && !seen[$0]++')"
    busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects reconfigureEffect s aeroglassblur >/dev/null 2>&1 || true
fi

# Windows 7 keyboard shortcuts (Win+Tab = Flip 3D, Win+Up/Down, Win+M, ...):
# all of them are in lib/shortcuts.sh, with what Windows 7 did. Written to
# kglobalshortcutsrc for the next session and, in a running session, set live
# too (the running kglobalaccel would otherwise overwrite the file).
# The behaviours KWin lacks come from Win7Nux's KWin script.
kw --file kwinrc --group Plugins --key win7nux-keysEnabled true
kw --file kwinrc --group Plugins --key win7nux-snapEnabled true
# The panel clock the way Windows 7 shows it: AM/PM with a full year in the
# popup date (the locale default closes the year to two digits). Both clock
# applets get both key spellings; each reads its own.
for appletsrc in "$CFG/plasma-org.kde.plasma.desktop-appletsrc" "$CFG/plasma-io.gitgud.wackyideas.desktop-appletsrc"; do
    [ -f "$appletsrc" ] || continue
    header=$(awk '/^\[/ { h=$0 } /^plugin=.*digitalclock/ { print h; exit }' "$appletsrc" 2>/dev/null |
        sed 's/^\[//; s/\]$//; s/\]\[/|/g')
    [ -n "$header" ] || continue
    args=()
    IFS='|' read -ra parts <<<"$header"
    for part in "${parts[@]}"; do args+=(--group "$part"); done
    case "${LANG:-}" in
        tr*) time_format='HH:mm'; date_format='d.MM.yyyy' ;;
        *) time_format='h:mm tt'; date_format='M/d/yyyy' ;;
    esac
    base=$(basename "$appletsrc")
    kw --file "$base" "${args[@]}" --group Configuration --key useCustomTimeFormat true
    kw --file "$base" "${args[@]}" --group Configuration --key customTimeFormat "$time_format"
    kw --file "$base" "${args[@]}" --group Configuration --key useCustomDateFormat true
    kw --file "$base" "${args[@]}" --group Configuration --key customDateFormat "$date_format"
    kw --file "$base" "${args[@]}" --group Configuration --key dateFormat customDate
    kw --file "$base" "${args[@]}" --group Configuration --key customFormat "$date_format"
done
# Windows 10's virtual desktops: Ctrl+Win+D adds one, Ctrl+Win+F4 closes it
# (Win7Nux's KWin script), Ctrl+Win+Left/Right go to the next one and, as in
# Windows, stop at the first and the last
kw --file kwinrc --group Plugins --key win7nux-desktopsEnabled true
kw --file kwinrc --group Windows --key RollOverDesktops false
# shellcheck source=shortcuts.sh
. "$HERE/shortcuts.sh"
w7n_shortcuts_file
if busctl --user status org.kde.KWin >/dev/null 2>&1; then
    # load the KWin script now, so its actions exist when the keys are set
    # (Scripting.start loads newly enabled scripts; reconfigure does not)
    busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting start >/dev/null 2>&1
    sleep 2
    w7n_shortcuts_live
fi

# Explorer (the Linux Explorer fork) opens folders, as in Windows 7. While it
# is missing, KDE skips this entry and uses the next file manager. The first
# run keeps the previous choice for uninstall.sh.
prev=$(kreadconfig6 --file mimeapps.list --group "Default Applications" --key inode/directory 2>/dev/null)
if [ ! -e "$STATE_DIR/folder-handler.prev" ] && [ "$prev" != linux-explorer.desktop ]; then
    printf '%s
' "$prev" >"$STATE_DIR/folder-handler.prev"
fi
kw --file mimeapps.list --group "Default Applications" --key inode/directory linux-explorer.desktop
# (Win+E = Explorer, and Dolphin's Meta+E off, are in lib/shortcuts.sh)

# polkit / linver window rules shipped by AeroThemePlasma
if command -v aeroshell_update_default_rules >/dev/null 2>&1; then
    QT_QPA_PLATFORM=offscreen timeout 20 aeroshell_update_default_rules aeroshell.rules >/dev/null 2>&1 || true
fi

# ------------------------------------------------------------ Kvantum
mkdir -p "$CFG/Kvantum"
kw --file "$CFG/Kvantum/kvantum.kvconfig" --group General --key theme Windows7Aero

# ------------------------------------------------------------ cursor
for d in "$HOME/.local/share/icons/default" "$HOME/.icons/default"; do
    mkdir -p "$d"
    printf '[Icon Theme]\nInherits=aero-drop\n' >"$d/index.theme"
done

# --------------------------------------------------------------- GTK
GTK_THEME_NAME=Windows-7-Better
[ -d "/usr/share/themes/$GTK_THEME_NAME" ] || GTK_THEME_NAME=Breeze
for v in gtk-3.0 gtk-4.0; do
    f=$CFG/$v/settings.ini
    mkdir -p "$CFG/$v"
    kw --file "$f" --group Settings --key gtk-theme-name "$GTK_THEME_NAME"
    kw --file "$f" --group Settings --key gtk-icon-theme-name "Windows 7 Aero"
    kw --file "$f" --group Settings --key gtk-cursor-theme-name aero-drop
    kw --file "$f" --group Settings --key gtk-cursor-theme-size 32
    kw --file "$f" --group Settings --key gtk-font-name "Segoe UI 9"
    kw --file "$f" --group Settings --key gtk-application-prefer-dark-theme false
    kw --file "$f" --group Settings --key gtk-sound-theme-name "Windows 7"
    kw --file "$f" --group Settings --key gtk-decoration-layout "icon:minimize,maximize,close"
done
set_gtkrc2() { # key value
    local f=$HOME/.gtkrc-2.0
    touch "$f"
    if grep -q "^$1=" "$f"; then
        sed -i "s|^$1=.*|$1=$2|" "$f"
    else
        echo "$1=$2" >>"$f"
    fi
}
set_gtkrc2 gtk-theme-name "\"$GTK_THEME_NAME\""
set_gtkrc2 gtk-icon-theme-name '"Windows 7 Aero"'
set_gtkrc2 gtk-cursor-theme-name '"aero-drop"'
set_gtkrc2 gtk-cursor-theme-size 32
set_gtkrc2 gtk-font-name '"Segoe UI 9"'
XS=$CFG/xsettingsd/xsettingsd.conf
if [ -f "$XS" ]; then
    set_xs() { if grep -q "^$1 " "$XS"; then sed -i "s|^$1 .*|$1 $2|" "$XS"; else echo "$1 $2" >>"$XS"; fi; }
    set_xs Gtk/DecorationLayout '"icon:minimize,maximize,close"'
    set_xs Net/ThemeName "\"$GTK_THEME_NAME\""
    set_xs Net/IconThemeName '"Windows 7 Aero"'
    set_xs Gtk/CursorThemeName '"aero-drop"'
    set_xs Gtk/CursorThemeSize 32
    set_xs Gtk/FontName '"Segoe UI,  9"'
    set_xs Net/SoundThemeName '"Windows 7"'
fi
if command -v gsettings >/dev/null 2>&1 && grep -qx org.gnome.desktop.interface < <(gsettings list-schemas 2>/dev/null); then
    gs() { gsettings set org.gnome.desktop.interface "$1" "$2" 2>/dev/null || true; }
    gs gtk-theme "$GTK_THEME_NAME"
    gs icon-theme "Windows 7 Aero"
    gs cursor-theme aero-drop
    gs cursor-size 32
    gs font-name "Segoe UI 9"
    gs color-scheme default
fi

# On Wayland GTK reads the window controls from GSettings before settings.ini.
if previous=$(gsettings get org.gnome.desktop.wm.preferences button-layout 2>/dev/null); then
    if [ ! -f "$STATE_DIR/button-layout.prev" ]; then
        printf '%s\n' "$previous" >"$STATE_DIR/button-layout.prev"
    fi
    gsettings set org.gnome.desktop.wm.preferences button-layout 'appmenu:minimize,maximize,close' || true
fi

# ------------------------------------------------------------ profile
if [ -n "${2:-}" ]; then
    bash "$HERE/profile.sh" "$2" || exit 1
elif [ ! -f "$STATE_DIR/profile" ] && [ ! -f "$STATE_DIR/first-login.done" ]; then
    bash "$HERE/profile.sh" daily || exit 1
fi

# ------------------------------------------------------------ desktop
DESK=$(xdg-user-dir DESKTOP 2>/dev/null || true)
{ [ -z "$DESK" ] || [ "$DESK" = "$HOME" ]; } && DESK=$HOME/Desktop
mkdir -p "$DESK"
if ! grep -lqs 'trash:/' "$DESK"/*.desktop 2>/dev/null; then
    cat >"$DESK/trash.desktop" <<'EOF'
[Desktop Entry]
Name=Recycle Bin
Name[tr]=Geri Dönüşüm Kutusu
Comment=Contains deleted files
Comment[tr]=Silinen dosyaları içerir
Icon=user-trash-full
EmptyIcon=user-trash
Type=Link
URL=trash:/
OnlyShowIn=KDE;
EOF
fi

# ----------------------------------------------------------- Waterfox
# Waterfox (install.sh puts it in) with the old Chrome look in the Aero frame
# (waterfox.sh), and as the web browser: links and the Start menu's Internet
# item open in it. The browser is set once, keeping the previous one for
# uninstall.sh; a browser picked later stays. Skipped while Waterfox is not
# installed; while it runs, the look is skipped with a note on how to put it in later.
if [ "${1:-}" = waterfox ] && [ -x "$WATERFOX_DIR/waterfox" ]; then
    bash "$HERE/waterfox.sh" --auto ||
        warn "$(t 'Waterfox: not themed; run later: win7nux waterfox' 'Waterfox: temalanmadı; sonra çalıştır: win7nux waterfox')"
    if [ ! -e "$STATE_DIR/browser.prev" ]; then
        web=(text/html application/xhtml+xml x-scheme-handler/http x-scheme-handler/https)
        for m in "${web[@]}"; do
            echo "$m=$(kreadconfig6 --file mimeapps.list --group "Default Applications" --key "$m" 2>/dev/null)"
        done >"$STATE_DIR/browser.prev"
        for m in "${web[@]}"; do kw --file mimeapps.list --group "Default Applications" --key "$m" waterfox.desktop; done
        kw --file kdeglobals --group General --key BrowserApplication waterfox.desktop
    fi
fi

# ---------------------------------------------------------- Dikte
# Voice dictation belongs to the default desktop (Explorer's search box
# dictates through it). Best effort: no network must not fail the install.
if ! command -v dikte >/dev/null 2>&1 && [ ! -x "$HOME/.local/bin/dikte" ]; then
    bash "$HERE/dikte.sh" install ||
        warn "$(t 'Dikte: not installed; voice typing will need it or whisper.cpp. Later: win7nux dikte install' 'Dikte: kurulmadı; sesle yazma için o ya da whisper.cpp gerekir. Sonra: win7nux dikte install')"
fi

# ---------------------------------------------------------- first run
# AeroThemePlasma's wizard would otherwise start at the first login.
kw --file aerothemeplasmarc --group OOTB --key wizardRun true
rm -f "$STATE_DIR/first-login.done"   # let first-login.sh run (again) in the next session

info "$(t 'Windows 7 settings written for' 'Windows 7 ayarları yazıldı:') $USER"
