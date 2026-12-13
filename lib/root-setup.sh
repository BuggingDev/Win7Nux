#!/usr/bin/env bash
# Win7Nux: system-wide setup steps. Runs as root, called by install.sh.
#
#   root-setup.sh files REPO_DIR USER   install Win7Nux scripts, launchers and widgets
#   root-setup.sh addons REPO_DIR STAGE REVISION   install Run7, gadgets and the control center
#   root-setup.sh addons-rollback                restore the previous Run7 and gadgets
#   root-setup.sh maintenance REPO_DIR enable pacman hooks and the repair timer
#   root-setup.sh wsl-maintenance REPO_DIR enable recovery for a managed headless Aero session
#   root-setup.sh gtk                   Windows 7 GTK theme (Windows-7-Better)
#   root-setup.sh extras                wallpaper package, default cursor, font fallback, apps
#   root-setup.sh waterfox              Geckium's loader in Waterfox's folder (for lib/waterfox.sh)
#   root-setup.sh apps                  hide developer tools from the Start menu
#   root-setup.sh dolphin               remove Dolphin once Explorer works (Explorer opens every folder)
#   root-setup.sh plymouth              Windows 7 boot screen (only if Plymouth is installed)
#   root-setup.sh sddm USER             Windows 7 login screen, default session, SDDM
set -Euo pipefail
umask 022

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"
[ "$(id -u)" -eq 0 ] || die "$(t 'must run as root' 'root olarak çalışmalı')"
ST=$W7N_STATE/state
mkdir -p "$ST"

# ---------------------------------------------------------------- files
install_tools() {
    local repo=$1 revision=${2:-} f
    [ -f "$repo/lib/common.sh" ] || die "not a Win7Nux checkout: $repo"
    install -d -m 755 "$W7N_PREFIX"
    for f in "$repo"/lib/*.sh; do install -m 755 "$f" "$W7N_PREFIX/"; done
    chmod 644 "$W7N_PREFIX/common.sh"
    if [ -z "$revision" ]; then
        revision=$(git -c "safe.directory=$repo" -C "$repo" rev-parse --short HEAD 2>/dev/null || echo local)
    fi
    printf '%s\n' "$revision" >"$W7N_PREFIX/VERSION"
    install -Dm644 -t "$W7N_PREFIX/config/mpv" "$repo/config/mpv/"{win7nux.lua,import-wmp.py}
    install -D -m 755 "$repo/bin/win7nux" /usr/local/bin/win7nux
}

install_config() {
    install -d -m 755 "$W7N_PREFIX/config"
    rsync -rlptc --chmod=u=rwX,go=rX --delete -- "$1/config/" "$W7N_PREFIX/config/"
}

do_files() {
    local repo=$1 user=$2
    install_tools "$repo"
    install -m 755 "$repo/uninstall.sh" "$W7N_PREFIX/uninstall.sh"
    install_config "$repo"
    install -m 755 "$repo/config/win7nux-app" /usr/local/bin/win7nux-app
    install -m 755 "$repo/config/win7nux-endtask" /usr/local/bin/win7nux-endtask
    install -m 755 "$repo/config/win7nux-close-hung" /usr/local/bin/win7nux-close-hung

    # Windows 7 style "Command Prompt" (Konsole profile + menu entry)
    install -d -m 755 /usr/local/share/konsole /usr/local/share/applications /usr/local/share/win7nux
    install -m 644 "$repo/config/konsole/CommandPrompt.profile" "$repo/config/konsole/CommandPrompt.colorscheme" /usr/local/share/konsole/
    install -m 644 "$repo/config/win7nux-cmd.desktop" /usr/local/share/applications/
    # Win+R (Run box), Win+Pause (System) and Win+F (Start menu search) of lib/shortcuts.sh
    install -m 644 "$repo/config/win7nux-run.desktop" "$repo/config/win7nux-system.desktop" \
        "$repo/config/win7nux-search.desktop" /usr/local/share/applications/
    install -m 644 "$repo/config/cmd-bashrc" /usr/local/share/win7nux/cmd-bashrc
    # Win+Shift: the Command Prompt in the folder that has the focus (lib/shortcuts.sh);
    # a launcher of kglobalaccel's own folder, so it is in no menu
    install -m 755 "$repo/config/win7nux-cmd-here" /usr/local/bin/win7nux-cmd-here
    install -d -m 755 /usr/local/share/kglobalaccel
    install -m 644 "$repo/config/win7nux-cmd-here.desktop" /usr/local/share/kglobalaccel/
    install_keys_script "$repo"
    install_plasmoids "$repo"

    echo "$user" >"$ST/user"
}

install_aero_hooks() {
    local repo=$1
    install -d -m 755 /etc/pacman.d/hooks
    install -m 644 "$repo/system/10-win7nux-guard.hook" \
        "$repo/system/90-win7nux-rebuild.hook" /etc/pacman.d/hooks/
    install -m 644 "$repo/system/win7nux-plasma-recovery.service" \
        "$repo/system/win7nux-heal.service" "$repo/system/win7nux-heal.timer" /etc/systemd/system/
    systemctl daemon-reload
    systemctl enable --now win7nux-heal.timer || warn "could not enable win7nux-heal.timer"
}

do_maintenance() {
    local repo=$1
    install -D -m 644 "$repo/config/win7nux-firstlogin.desktop" /etc/xdg/autostart/win7nux-firstlogin.desktop
    install -D -m 644 "$repo/system/80-win7nux-hidden-apps.hook" /etc/pacman.d/hooks/80-win7nux-hidden-apps.hook
    install_aero_hooks "$repo"
    install_game_tuning "$repo"
    systemctl enable win7nux-plasma-recovery.service
}

# Persistent game tunings: kernel values games rely on, file limits for
# Proton's sync primitives, and GameMode's system configuration. The
# runtime half (governor, swappiness) is `win7nux game on|off`.
install_game_tuning() {
    local repo=$1
    install -D -m 644 "$repo/config/game/sysctl.conf" /etc/sysctl.d/99-win7nux-game.conf
    install -D -m 644 "$repo/config/game/limits.conf" /etc/security/limits.d/99-win7nux-game.conf
    install -D -m 644 "$repo/config/game/environment.conf" /etc/environment.d/99-win7nux-gaming.conf
    install -D -m 644 "$repo/config/game/ntsync-modules.conf" /etc/modules-load.d/win7nux-ntsync.conf
    install -D -m 644 "$repo/config/game/io-sched.rules" /etc/udev/rules.d/99-win7nux-io-sched.rules
    udevadm control --reload-rules >/dev/null 2>&1 || true
    if [ ! -e /etc/gamemode.ini ]; then
        install -D -m 644 "$repo/config/game/gamemode.ini" /etc/gamemode.ini
    fi
    # The automatic game watcher is a small compiled binary: GameMode's
    # supervisor whitelist matches on the executable name, so a script
    # interpreter there would whitelist every script on the system.
    if command -v cc >/dev/null 2>&1 && pkg-config --exists gio-unix-2.0 2>/dev/null; then
        if cc -O2 -o /usr/local/bin/win7nux-gamedetect.new \
            "$repo/components/game-watch/main.c" $(pkg-config --cflags --libs gio-unix-2.0) 2>/dev/null; then
            install -m 755 /usr/local/bin/win7nux-gamedetect.new /usr/local/bin/win7nux-gamedetect
            rm -f /usr/local/bin/win7nux-gamedetect.new
        else
            warn "win7nux-gamedetect did not compile; automatic game detection is unavailable"
            rm -f /usr/local/bin/win7nux-gamedetect.new
        fi
    else
        warn "gcc/glib development files missing; automatic game detection is unavailable"
    fi
}

wsl_maintenance() {
    w7n_is_wsl && [ -e "$ST/wsl-aero" ] || die "a managed WSL Aero session is required"
    install_config "$1"
    install -D -m 644 "$1/system/35-win7nux-aero-recovery.conf" \
        /etc/systemd/system/aero-session.service.d/35-win7nux-aero-recovery.conf
    install_aero_hooks "$1"
    install_game_tuning "$1"
}

# Windows 7 style desktop gadgets (config/gadgets): Plasma widgets in
# /usr/local/share/plasma/plasmoids, which Plasma finds through
# XDG_DATA_DIRS. Every gadget gets its own copy of the shared frame
# (hover strip, menu, moving) in contents/ui/gadget/.
stage_gadgets() {
    local src=$1/config/gadgets dest=$2/usr/local/share/plasma/plasmoids g id
    for g in "$src"/org.win7nux.gadget.*/; do
        id=$(basename "$g")
        install -d -m 755 "$dest/$id/contents/ui/gadget"
        cp -R "$g/." "$dest/$id/"
        install -m 644 "$src"/shared/*.qml "$dest/$id/contents/ui/gadget/"
        chmod -R u=rwX,go=rX "$dest/$id"
    done
}

RUN7_CORE_FILES=(usr/local/bin/run7 usr/local/share/applications/run7.desktop etc/xdg/autostart/run7.desktop)
RUN7_BROWSER_FILES=(usr/local/libexec/run7-browser-host usr/local/share/run7/browser/io.github.buggingdev.run7.json
    usr/local/share/run7/browser/run7-browser.xpi)
RUN7_OPTIONAL_FILES=("${RUN7_BROWSER_FILES[@]}" usr/local/bin/run7-actions)
RUN7_FILES=("${RUN7_CORE_FILES[@]}" "${RUN7_OPTIONAL_FILES[@]}")
GADGETS=usr/local/share/plasma/plasmoids

sync_addons() { # stage
    local stage=$1 gadget dest file
    local files=("${RUN7_CORE_FILES[@]}")
    for file in "${RUN7_OPTIONAL_FILES[@]}"; do
        if [ -f "$stage/$file" ]; then files+=("$file"); fi
    done
    printf '%s\n' "${files[@]}" |
        rsync -cptR --no-implied-dirs --files-from=- -- "$stage/" / || return 1
    for gadget in "$stage"/"$GADGETS"/org.win7nux.gadget.*/; do
        [ -d "$gadget" ] || continue
        dest=/$GADGETS/$(basename "$gadget")
        [ ! -L "$dest" ] || { warn "gadget destination is a symlink: $dest"; return 1; }
        rsync -rlptc --omit-dir-times --delete -- "$gadget" "$dest/" || return 1
    done
    for file in "${RUN7_OPTIONAL_FILES[@]}"; do
        if [ ! -f "$stage/$file" ]; then rm -f -- "/$file" || return 1; fi
    done
}

do_addons() ( # repo stage revision
    local repo=$1 input=$2 revision=$3 f gadget stage save changed=0
    local previous=$W7N_STATE/addons-previous
    local center_files=(usr/local/bin/win7nux-center usr/local/share/applications/win7nux-center.desktop)
    for f in "${RUN7_FILES[@]}" "${center_files[@]}"; do
        [ -s "$input/$f" ] || die "missing addon build output: $f"
    done
    exec 8>"$W7N_STATE/addons.lock"
    flock -w 60 8 || die "another addon update is running"

    addon_work=$(mktemp -d "$W7N_STATE/.addons.XXXXXX")
    trap 'rm -rf -- "$addon_work"' EXIT
    stage=$addon_work/stage
    save=$addon_work/previous
    mkdir -p "$stage" "$save"
    (cd "$input" && cp -p --parents "${RUN7_FILES[@]}" "${center_files[@]}" "$stage")
    stage_gadgets "$repo" "$stage"
    if [ -x /usr/local/bin/run7 ]; then
        (
            cd /
            for f in "${RUN7_FILES[@]}"; do
                if [ -f "$f" ]; then cp -a --reflink=auto --parents "$f" "$save"; fi
            done
            for gadget in "$stage/$GADGETS"/org.win7nux.gadget.*/; do
                f=$GADGETS/$(basename "$gadget")
                if [ -d "$f" ]; then cp -a --reflink=auto --parents "$f" "$save"; fi
            done
        )
        cat "$ST/run7-version" >"$save/revision" 2>/dev/null || echo local >"$save/revision"
    fi
    for f in "${RUN7_FILES[@]}"; do
        if ! cmp -s "$stage/$f" "/$f"; then changed=1; fi
    done
    for gadget in "$stage/$GADGETS"/org.win7nux.gadget.*/; do
        if ! diff -qr -- "$gadget" "/$GADGETS/$(basename "$gadget")" >/dev/null 2>&1; then changed=1; fi
    done
    if ! sync_addons "$stage"; then
        if [ -x "$save/usr/local/bin/run7" ]; then sync_addons "$save" || warn "addon restore failed"; fi
        die "could not install Run7 and the gadgets"
    fi
    printf '%s\n' "${center_files[@]}" |
        rsync -cptR --no-implied-dirs --files-from=- -- "$stage/" /
    install_tools "$repo" "$revision"
    printf '/%s\n' "${RUN7_FILES[@]}" "${center_files[@]}" >"$ST/manifest-run7.txt"

    if w7n_is_wsl && systemctl cat aero-session.service >/dev/null 2>&1; then
        local dropin=/etc/systemd/system/aero-session.service.d/40-win7nux-run7.conf
        install -D -m 644 "$repo/system/40-win7nux-run7.conf" "$dropin"
        printf '%s\n' "$dropin" >>"$ST/manifest-run7.txt"
        systemctl daemon-reload
        if [ -e "$ST/wsl-aero" ]; then wsl_maintenance "$repo"; fi
    fi

    if [ "$changed" = 1 ] && [ -x "$save/usr/local/bin/run7" ] && [ "$(cat "$save/revision")" != "$revision" ]; then
        rm -rf -- "$previous"
        mv -- "$save" "$previous"
    fi
    printf '%s\n' "$revision" >"$ST/run7-version"
)

do_addons_rollback() {
    local previous=$W7N_STATE/addons-previous
    exec 8>"$W7N_STATE/addons.lock"
    flock -w 60 8 || die "another addon update is running"
    [ -x "$previous/usr/local/bin/run7" ] && [ -s "$previous/revision" ] ||
        die "$(t 'There is no previous addon version.' 'Önceki bir araç sürümü yok.')"
    sync_addons "$previous" || die "could not restore the previous addons"
    cp -- "$previous/revision" "$ST/run7-version"
}

# The KWin scripts with the shortcuts KWin has no action for: Windows 7's window
# keys (win7nux-keys: Win+Up, Win+Down, Win+M...) and Windows 10's virtual
# desktop keys (win7nux-desktops: Ctrl+Win+D, Ctrl+Win+F4); lib/shortcuts.sh
# sets the keys, apply-user.sh enables them
install_keys_script() { # repo
    local name d
    for name in win7nux-keys win7nux-desktops; do
        d=/usr/local/share/kwin/scripts/$name
        rm -rf "$d"
        install -d -m 755 "$d/contents/code"
        install -m 644 "$1/config/kwin/$name/metadata.json" "$d/"
        install -m 644 "$1/config/kwin/$name/contents/code/main.js" "$d/contents/code/"
    done
    d=/usr/local/share/kwin/scripts/win7nux-snap
    install -d -m 755 "$d/contents/ui"
    install -m 644 "$1/config/kwin/win7nux-snap/metadata.json" "$d/"
    install -m 644 "$1/config/kwin/win7nux-snap/contents/ui/"{main.qml,layouts.js} "$d/contents/ui/"
}

# Taskbar widgets of Win7Nux's own (config/plasmoids): the virtual desktop dots
install_plasmoids() { # repo
    local src=$1/config/plasmoids dest=/usr/local/share/plasma/plasmoids p id
    [ -d "$src" ] || return 0
    install -d -m 755 "$dest"
    for p in "$src"/org.win7nux.*/; do
        id=$(basename "$p")
        rm -rf "${dest:?}/$id"
        cp -R "$p" "$dest/$id"
        chmod -R u=rwX,go=rX "$dest/$id"
    done
}

# ------------------------------------------------------------------ gtk
do_gtk() {
    local src=$W7N_STATE/src/Windows-7-Better dest=/usr/share/themes/Windows-7-Better tmp
    if pacman -Qo "$dest" >/dev/null 2>&1; then
        info "GTK: using the package-managed theme at $dest"
        return 0
    fi
    if [ -d "$src/.git" ]; then
        timeout 300 git -C "$src" pull -q --ff-only || warn "Windows-7-Better: update failed, using the old copy"
    else
        rm -rf "$src"
        timeout 600 git clone -q --depth 1 https://gitgud.io/Gamer95875/Windows-7-Better.git "$src" ||
            die "could not download the Windows-7-Better GTK theme"
    fi
    tmp=$(mktemp -d /usr/share/themes/.win7nux.XXXXXX)
    rsync -a --exclude .git --exclude screenshots --exclude '*.md' "$src/" "$tmp/"
    chmod -R u=rwX,go=rX "$tmp"
    chmod 755 "$tmp"
    rm -rf "$dest"
    mv "$tmp" "$dest"
    info "GTK: $dest"
}

# --------------------------------------------------------------- extras
do_extras() {
    local bg=/usr/share/sddm/themes/sddm-theme-mod/background wp=/usr/local/share/wallpapers/Win7Nux
    # Wallpaper package from AeroThemePlasma's Windows 7 logon background
    if [ -f "$bg" ]; then
        install -d -m 755 "$wp/contents/images"
        install -m 644 "$bg" "$wp/contents/images/1360x768.jpg"
        install -m 644 "$bg" "$wp/contents/screenshot.jpg"
        install -m 644 "$W7N_PREFIX/config/wallpaper-metadata.json" "$wp/metadata.json"
    fi
    # Default cursor for X11 apps (only if no package owns the file)
    local f=/usr/share/icons/default/index.theme
    if ! pacman -Qo "$f" >/dev/null 2>&1; then
        install -d -m 755 /usr/share/icons/default
        printf '[Icon Theme]\nInherits=aero-drop\n' >"$f"
    fi
    # If Segoe UI is missing, prefer Selawik (its metric-compatible stand-in)
    install -m 644 "$W7N_PREFIX/config/50-win7nux-segoe-fallback.conf" /etc/fonts/conf.d/50-win7nux-segoe-fallback.conf
    fc-cache -s >/dev/null 2>&1 || true
    do_apps
}

# ------------------------------------------------------------- waterfox
# Geckium's loader (fx-autoconfig) in Waterfox's install folder (/opt/waterfox,
# AUR waterfox-bin): the same two files as AeroThemePlasma-TR's
# geckium-autoconfig package. lib/waterfox.sh puts Geckium into the user's
# profile; the loader runs scripts only for profiles that have Geckium's
# chrome/utils, so other profiles are untouched. pacman does not own these
# files, so Waterfox updates keep them. A different file that was already
# there is kept in $W7N_STATE/waterfox-loader/backup; uninstall.sh removes
# ours (listed in .../installed) and puts it back.
GECK_URL=https://github.com/Neo-Kitchenfox/Geckium/releases/download/b0.20.22.0/Geckium_Public_Beta_1.5.0.zip
GECK_SHA=d24ad3e8a7f8a8d761fa051f10b4753ad91b2d9e13e1f3c2e893901111e34571
do_waterfox() {
    local fx=$WATERFOX_DIR st=$W7N_STATE/waterfox-loader zip=$W7N_STATE/src/Geckium_Public_Beta_1.5.0.zip tmp f
    if [ ! -x "$fx/waterfox" ]; then
        info "$(t 'Waterfox is not installed: Geckium loader skipped' 'Waterfox kurulu değil: Geckium yükleyicisi atlandı')"
        return 0
    fi
    install -d -m 755 "$W7N_STATE/src" "$st"
    if ! echo "$GECK_SHA  $zip" | sha256sum -c --quiet - >/dev/null 2>&1; then
        rm -f "$zip"
        if ! timeout 600 curl -fsSL --retry 2 --connect-timeout 20 -o "$zip.part" "$GECK_URL" ||
            ! echo "$GECK_SHA  $zip.part" | sha256sum -c --quiet - >/dev/null 2>&1; then
            rm -f "$zip.part"
            warn "Geckium: download failed or sha256 mismatch: $GECK_URL"
            return 1
        fi
        mv "$zip.part" "$zip"
    fi
    tmp=$(mktemp -d)
    if ! unzip -q "$zip" 'Firefox Folder/*' -d "$tmp"; then rm -rf "$tmp"; warn "Geckium: unzip failed"; return 1; fi
    for f in config.js defaults/pref/config-prefs.js; do
        [ -f "$tmp/Firefox Folder/$f" ] || { rm -rf "$tmp"; warn "Geckium: zip lacks $f"; return 1; }
    done
    for f in config.js defaults/pref/config-prefs.js; do
        cmp -s "$tmp/Firefox Folder/$f" "$fx/$f" && continue
        if pacman -Qo "$fx/$f" >/dev/null 2>&1; then
            warn "Geckium: $fx/$f belongs to $(pacman -Qoq "$fx/$f"); left alone"
            continue
        fi
        if [ -e "$fx/$f" ] && ! grep -qxF "$f" "$st/installed" 2>/dev/null; then
            install -D -m 644 "$fx/$f" "$st/backup/$f"
        fi
        install -D -m 644 "$tmp/Firefox Folder/$f" "$fx/$f"
        grep -qxF "$f" "$st/installed" 2>/dev/null || echo "$f" >>"$st/installed"
        info "Geckium: $fx/$f"
    done
    rm -rf "$tmp"
}

# ----------------------------------------------------------------- apps
# Developer tools that other packages pull in (config/hidden-apps.txt) stay
# out of the Start menu and its search: /usr/local/share/applications comes
# before /usr/share in XDG_DATA_DIRS, so a copy of the entry there with
# NoDisplay=true hides the original. The copies carry X-Win7Nux-Hidden=true;
# they are made again whenever an entry changes (pacman hook) and removed
# when their original or their line in the list is gone. An entry there that
# Win7Nux did not make is never replaced.
W7N_HIDDEN_MARK=X-Win7Nux-Hidden=true
do_apps() {
    local dir=/usr/local/share/applications list=$W7N_PREFIX/config/hidden-apps.txt
    local want pats pat src id f
    install -d -m 755 "$dir"
    want=$(mktemp -d)
    pats=$want/.patterns
    : >"$pats"
    if [ -f "$list" ]; then cat "$list" >>"$pats"; fi
    # Dolphin, when another package needed it and it stayed (do_dolphin)
    if [ -e "$ST/dolphin-hidden" ]; then echo org.kde.dolphin.desktop >>"$pats"; fi
    while IFS= read -r pat; do
        pat=${pat%%#*}
        pat=${pat//[[:space:]]/}
        [ -n "$pat" ] || continue
        for src in /usr/share/applications/$pat; do
            [ -f "$src" ] || continue
            id=${src##*/}
            [ -e "$dir/$id" ] && ! grep -qx "$W7N_HIDDEN_MARK" "$dir/$id" && continue
            awk -v mark="$W7N_HIDDEN_MARK" '
                function hide() { if (main && !done) { print "NoDisplay=true"; print mark; done = 1 } }
                /^\[/ { hide(); main = ($0 == "[Desktop Entry]") }
                main && /^NoDisplay=/ { next }
                { print }
                END { hide() }
            ' "$src" >"$want/$id"
        done
    done <"$pats"
    for f in "$dir"/*.desktop; do
        [ -f "$f" ] && grep -qx "$W7N_HIDDEN_MARK" "$f" && [ ! -e "$want/${f##*/}" ] && rm -f "$f"
    done
    for f in "$want"/*.desktop; do
        [ -f "$f" ] || continue
        cmp -s "$f" "$dir/${f##*/}" || install -m 644 "$f" "$dir/${f##*/}"
    done
    rm -rf "$want"
}

# -------------------------------------------------------------- dolphin
# Explorer opens every folder: it is the folder handler (apply-user.sh), and
# its D-Bus service in /usr/local/share comes before Dolphin's on the bus's
# search path, so "Open containing folder" in other programs starts Explorer.
# Dolphin itself goes, but only once Explorer runs. Only Dolphin and its
# plugins are removed, not their dependencies: Explorer is no package, so
# pacman would count the KDE libraries it uses (kio-extras and others) as
# orphans. The removed packages are listed in $ST/dolphin-removed for
# uninstall.sh. If another package needs Dolphin, it stays, out of the Start
# menu ($ST/dolphin-hidden, do_apps).
do_dolphin() {
    local exp=/usr/local/bin/explorer p pkgs=() pid req
    pacman -Q dolphin >/dev/null 2>&1 || return 0
    if [ ! -x "$exp" ] || ! QT_QPA_PLATFORM=offscreen timeout 30 "$exp" --version >/dev/null 2>&1; then
        warn "$(t 'Explorer is not working yet: Dolphin kept' 'Explorer henüz çalışmıyor: Dolphin bırakıldı')"
        return 0
    fi
    # Its plugins go with it; any other package that needs Dolphin keeps it
    req=$(pacman -Qi dolphin | sed -n 's/^Required By *: *//p' | tr -s ' ' '\n' |
        grep -v -x -e None -e dolphin-plugins -e '' | paste -sd' ' - || true)
    if [ -n "$req" ]; then
        : >"$ST/dolphin-hidden"
        do_apps
        warn "$(t "Dolphin is needed by $req: kept, out of the Start menu; Explorer still opens every folder" \
            "Dolphin şu paketlere gerekli: $req. Bırakıldı, Başlat menüsünden gizlendi; klasörler yine Explorer'da açılır")"
        return 0
    fi
    for p in dolphin dolphin-plugins; do
        pacman -Q "$p" >/dev/null 2>&1 && pkgs+=("$p")
    done
    mkdir -p "$W7N_LOG_DIR"
    if ! pacman -Rn --noconfirm "${pkgs[@]}" >>"$W7N_LOG_DIR/dolphin.log" 2>&1; then
        warn "$(t "Dolphin could not be removed (see $W7N_LOG_DIR/dolphin.log); Explorer still opens every folder" \
            "Dolphin kaldırılamadı (bkz. $W7N_LOG_DIR/dolphin.log); klasörler yine Explorer'da açılır")"
        return 0
    fi
    printf '%s\n' "${pkgs[@]}" >>"$ST/dolphin-removed"
    rm -f "$ST/dolphin-hidden"
    # Its background copy (dolphin --daemon) held the file manager's bus name;
    # a running Explorer takes it over once that is gone
    for pid in $(pgrep -x dolphin); do
        case " $(tr '\0' ' ' <"/proc/$pid/cmdline" 2>/dev/null) " in
            *' --daemon '*) kill "$pid" 2>/dev/null ;;
        esac
    done
    info "$(t "removed: ${pkgs[*]}; Explorer opens every folder" "kaldırıldı: ${pkgs[*]}; her klasör Explorer'da açılır")"
}

# ------------------------------------------------------------- plymouth
# The boot screen lives in the initramfs: rebuild it with whatever this
# system uses (CachyOS: mkinitcpio by default, dracut on some installs).
rebuild_initramfs() {
    local log=$W7N_LOG_DIR/initramfs.log
    mkdir -p "$W7N_LOG_DIR"
    if command -v mkinitcpio >/dev/null 2>&1; then
        mkinitcpio -P >"$log" 2>&1 && return 0
    elif command -v dracut >/dev/null 2>&1; then
        dracut --regenerate-all --force >"$log" 2>&1 && return 0
    else
        echo "no mkinitcpio or dracut" >"$log"
    fi
    warn "$(t "could not rebuild the initramfs (see $log); the new boot screen shows after the next kernel update" \
        "initramfs yenilenemedi (bkz. $log); yeni açılış ekranı bir sonraki çekirdek güncellemesinden sonra görünür")"
    return 0
}

do_plymouth() {
    command -v plymouth-set-default-theme >/dev/null 2>&1 || { info "Plymouth not installed, skipped"; return 0; }
    local src=$W7N_STATE/src/PlymouthVista work k v
    if [ -d "$src/.git" ]; then
        timeout 300 git -C "$src" pull -q --ff-only || true
    else
        rm -rf "$src"
        timeout 600 git clone -q --depth 1 https://github.com/furkrn/PlymouthVista.git "$src" ||
            { warn "could not download PlymouthVista"; return 1; }
    fi
    # The theme to go back to on uninstall: the one from before Win7Nux (a
    # reinstall must not record PlymouthVista itself)
    local old
    if [ ! -s "$ST/previous-plymouth-theme" ]; then
        old=$(plymouth-set-default-theme 2>/dev/null || true)
        [ -n "$old" ] && [ "$old" != PlymouthVista ] && echo "$old" >"$ST/previous-plymouth-theme"
    fi
    old=$(cat "$ST/previous-plymouth-theme" 2>/dev/null || true)
    work=$(mktemp -d /tmp/win7nux-plymouth.XXXXXX)
    rsync -a --exclude .git "$src/" "$work/PlymouthVista/"
    (
        cd "$work/PlymouthVista" || exit 1
        # ImageMagick looks formats up with locale case rules: under a Turkish
        # locale "info:" becomes "İNFO" and every boot screen text image fails.
        export LC_ALL=C.UTF-8
        chmod +x ./*.sh
        ./compile.sh
        [ -n "$old" ] && ./pv_conf.sh -s OldPlymouthTheme -v "$old" -i "$PWD/PlymouthVista.script" >/dev/null 2>&1
        # Windows 7 mode, no extra systemd services, no boot slowdown
        for kv in UseLegacyBootScreen=0 UseShadow=1 AuthuiStyle=7 Pref=0 UseHibernation=0 BootSlowdown=0 DisableWall=0; do
            k=${kv%%=*} v=${kv#*=}
            ./pv_conf.sh -s "$k" -v "$v" -i "$PWD/PlymouthVista.script" >/dev/null 2>&1 || true
        done
        # -n: install only; the theme switch and initramfs rebuild follow below
        ./install.sh -s -q -o -n
    ) || { rm -rf "$work"; warn "PlymouthVista install failed"; return 1; }
    rm -rf "$work"
    plymouth-set-default-theme PlymouthVista || { warn "plymouth-set-default-theme PlymouthVista failed"; return 1; }
    rebuild_initramfs
    # Its installer enables a boot "slowdown" unit by mistake (it checks a key
    # that does not exist); with BootSlowdown=0 the unit only costs boot time.
    if [ -f /etc/systemd/system/plymouth-vista-slow-boot-animation.service ]; then
        systemctl disable plymouth-vista-slow-boot-animation.service >/dev/null 2>&1 || true
        rm -f /etc/systemd/system/plymouth-vista-slow-boot-animation.service
        systemctl daemon-reload
    fi
    info "$(t 'boot screen: PlymouthVista (Windows 7)' 'açılış ekranı: PlymouthVista (Windows 7)')"
}

# ----------------------------------------------------------------- sddm
SDDM_SESSION=$ATP_SESSION_FILE
sddm_files() { # every SDDM config file, in the order SDDM reads them
    local f
    for f in /usr/lib/sddm/sddm.conf.d/*.conf; do [ -f "$f" ] && echo "$f"; done | LC_ALL=C sort
    for f in /etc/sddm.conf.d/*.conf; do [ -f "$f" ] && echo "$f"; done | LC_ALL=C sort
    [ -f /etc/sddm.conf ] && echo /etc/sddm.conf
    return 0
}
sddm_get() { # group key -> effective value
    local f v out=""
    while IFS= read -r f; do
        v=$(kreadconfig6 --file "$f" --group "$1" --key "$2" 2>/dev/null)
        [ -n "$v" ] && out=$v
    done < <(sddm_files)
    printf '%s' "$out"
}
sddm_set() { # group key value: kde_settings.conf, plus any /etc file that already sets it
    local f
    kwriteconfig6 --file /etc/sddm.conf.d/kde_settings.conf --group "$1" --key "$2" -- "$3"
    for f in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
        [ -f "$f" ] && [ "$f" != /etc/sddm.conf.d/kde_settings.conf ] || continue
        [ -n "$(kreadconfig6 --file "$f" --group "$1" --key "$2" 2>/dev/null)" ] &&
            kwriteconfig6 --file "$f" --group "$1" --key "$2" -- "$3"
    done
    return 0
}

# Windows 7 gives every account a picture (Start menu, logon screen). If this
# user has none, use Plasma's sunflower avatar, the closest to Windows 7's.
user_picture() { # user home
    local user=$1 uhome=$2 pic=/usr/share/plasma/avatars/photos/Sunflower.png obj
    [ -f "$pic" ] || return 0
    [ -e "/var/lib/AccountsService/icons/$user" ] || [ -e "$uhome/.face.icon" ] && return 0
    [ -n "$(kreadconfig6 --file "/var/lib/AccountsService/users/$user" --group User --key Icon 2>/dev/null)" ] && return 0
    # AccountsService (login screen), and ~/.face.icon (Plasma), as Plasma's Users page does
    obj=$(busctl call org.freedesktop.Accounts /org/freedesktop/Accounts org.freedesktop.Accounts \
        FindUserByName s "$user" 2>/dev/null | awk '{print $2}' | tr -d '"')
    if [ -z "$obj" ] || ! busctl call org.freedesktop.Accounts "$obj" org.freedesktop.Accounts.User \
        SetIconFile s "$pic" >/dev/null 2>&1; then
        install -D -m 644 "$pic" "/var/lib/AccountsService/icons/$user" || return 0
        install -d -m 700 /var/lib/AccountsService/users
        kwriteconfig6 --file "/var/lib/AccountsService/users/$user" --group User --key Icon "/var/lib/AccountsService/icons/$user"
    fi
    install -m 644 -o "$user" -g "$(id -gn "$user")" "$pic" "$uhome/.face.icon"
    touch "$ST/user-picture"
    return 0
}

do_sddm() {
    local user=$1 uhome shome env cur f
    uhome=$(getent passwd "$user" | cut -d: -f6)
    [ -n "$uhome" ] || die "unknown user $user"
    [ -d /usr/share/sddm/themes/sddm-theme-mod ] || die "sddm-theme-mod missing (AeroThemePlasma build incomplete)"
    install -d -m 755 /etc/sddm.conf.d

    # Remember the values this changes, for uninstall.sh (first run only)
    local gk
    if [ ! -e "$ST/previous-sddm.txt" ]; then
        for gk in Theme/Current Theme/CursorTheme Theme/CursorSize Theme/Font Autologin/Session; do
            printf '%s=%s\n' "$gk" "$(sddm_get "${gk%%/*}" "${gk#*/}")"
        done >"$ST/previous-sddm.txt"
    fi
    env=$(sddm_get General GreeterEnvironment | tr ',' '\n' | grep -v -e '^QML_DISABLE_DISTANCEFIELD=' -e '^$' | paste -sd, -)
    sddm_set General GreeterEnvironment "${env:+$env,}QML_DISABLE_DISTANCEFIELD=1"
    sddm_set Theme Current sddm-theme-mod
    sddm_set Theme CursorTheme aero-drop
    sddm_set Theme CursorSize 32
    sddm_set Theme Font "Segoe UI,9,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
    # Automatic login (if configured) also goes to the Windows 7 session
    [ -n "$(sddm_get Autologin User)" ] && sddm_set Autologin Session aerothemeplasma.desktop

    # Greeter uses the same screen layout, fonts and cursor as the user
    shome=$(getent passwd sddm | cut -d: -f6)
    if [ -n "$shome" ] && [ -d "$shome" ]; then
        install -d -o sddm -g sddm -m 755 "$shome/.config"
        if [ ! -d "$ST/sddm-config-backup" ]; then   # for uninstall.sh (first run only)
            mkdir -p "$ST/sddm-config-backup"
            for f in kdeglobals plasmarc kcminputrc kwinoutputconfig.json fontconfig; do
                [ -e "$shome/.config/$f" ] && cp -a "$shome/.config/$f" "$ST/sddm-config-backup/$f"
            done
        fi
        for f in kdeglobals plasmarc kcminputrc kwinoutputconfig.json; do
            [ -f "$uhome/.config/$f" ] && install -o sddm -g sddm -m 644 "$uhome/.config/$f" "$shome/.config/$f"
        done
        if [ -d "$uhome/.config/fontconfig" ]; then
            rm -rf "$shome/.config/fontconfig"
            cp -R "$uhome/.config/fontconfig" "$shome/.config/fontconfig"
            chown -R sddm:sddm "$shome/.config/fontconfig"
        fi
        # Windows 7 session preselected for this user
        kwriteconfig6 --file "$shome/state.conf" --group Last --key Session "$SDDM_SESSION"
        kwriteconfig6 --file "$shome/state.conf" --group Last --key User "$user"
        chown sddm:sddm "$shome/state.conf"
    fi

    user_picture "$user" "$uhome"

    # AeroThemePlasma's login screen needs SDDM (not Plasma Login Manager)
    cur=""
    [ -L /etc/systemd/system/display-manager.service ] &&
        cur=$(basename "$(readlink -f /etc/systemd/system/display-manager.service)")
    if [ "$cur" != sddm.service ]; then
        [ -e "$ST/previous-dm" ] || echo "${cur:-none}" >"$ST/previous-dm"
        if ! systemctl enable --force sddm.service; then
            if [ -n "$cur" ]; then systemctl enable --force "$cur" || warn "could not restore $cur"; fi
            die "could not enable sddm.service"
        fi
        info "$(t "login manager: ${cur:-none} -> sddm (after reboot)" "giriş yöneticisi: ${cur:-yok} -> sddm (yeniden başlatınca)")"
    fi
    return 0
}

case "${1:-}" in
    files) do_files "${2:?repo dir}" "${3:?user}" ;;
    addons) do_addons "${2:?repo dir}" "${3:?build stage}" "${4:?source revision}" ;;
    addons-rollback) do_addons_rollback ;;
    maintenance) do_maintenance "${2:?repo dir}" ;;
    wsl-maintenance) wsl_maintenance "${2:?repo dir}" ;;
    gtk) do_gtk ;;
    extras) do_extras ;;
    apps) do_apps ;;
    waterfox) do_waterfox ;;
    plymouth) do_plymouth ;;
    sddm) do_sddm "${2:?user}" ;;
    dolphin) do_dolphin ;;
    *) die "usage: $0 files|addons|addons-rollback|maintenance|wsl-maintenance|gtk|extras|waterfox|apps|dolphin|plymouth|sddm" ;;
esac
