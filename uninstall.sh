#!/usr/bin/env bash
# Win7Nux uninstaller: removes AeroThemePlasma and everything Win7Nux set up,
# and puts back the settings you had before. Run it as your normal user:
#   win7nux uninstall        (or: bash uninstall.sh)
# Copied Windows fonts stay in /usr/local/share/fonts/win7nux.

main() {
    set -Euo pipefail
    local here lib
    here=$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")
    if [ -f "$here/lib/common.sh" ]; then lib=$here/lib; else lib=/usr/local/lib/win7nux; fi
    # shellcheck source=lib/common.sh
    . "$lib/common.sh"

    if [ "${1:-}" = --root-part ]; then
        root_part
        return
    fi
    [ "$(id -u)" -ne 0 ] || die "$(t 'run this as your normal user, not root' 'bunu root ile değil, kendi kullanıcınla çalıştır')"

    msg "$(t 'Removing Win7Nux' 'Win7Nux kaldırılıyor')"
    sudo -v || die sudo

    # Waterfox: Geckium + Aero UserChrome out of every profile lib/waterfox.sh put
    # them in (first, so a running Waterfox stops the uninstall before anything is changed)
    bash "$lib/waterfox.sh" --uninstall ||
        die "$(t 'close Waterfox, then run the uninstall again' 'Waterfox'"'"'u kapat, sonra kaldırmayı yeniden çalıştır')"

    local cfg=${XDG_CONFIG_HOME:-$HOME/.config}
    local sdir=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
    local b=$sdir/backup-original f snapshot
    if [ -d "$b/config" ]; then
        snapshot=$(mktemp -d "${sdir%/*}/win7nux-before-uninstall.XXXXXX")
        backup_current_settings "$b" "$cfg" "$snapshot"
        info "$(t "current settings saved in $snapshot" "güncel ayarlar $snapshot içine kaydedildi")"
    fi

    systemctl --user disable --now win7nux-game-watch.service >/dev/null 2>&1 || true
    rm -f "${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/win7nux-game-watch.service"

    # Restore the stock desktop before changing the user's file associations.
    sudo bash "$(readlink -f "${BASH_SOURCE[0]}")" --root-part ||
        die "$(t 'system restore failed; fix the error and run the uninstall again' 'sistem geri yüklenemedi; hatayı giderip kaldırmayı yeniden çalıştır')"

    local mpv_link=$cfg/mpv/scripts/win7nux.lua
    if [ "$(readlink "$mpv_link")" = "$W7N_PREFIX/config/mpv/win7nux.lua" ]; then
        rm -- "$mpv_link"
    fi

    # ------------------------------------------------ user settings back
    if [ -d "$b/config" ]; then
        while IFS= read -r -d '' f; do
            mkdir -p "$cfg/$(dirname "$f")"
            cp -a "$b/config/$f" "$cfg/$f"
        done < <(cd "$b/config" && find . \( -type f -o -type l \) -printf '%P\0')
        if [ -f "$b/absent.txt" ]; then
            while IFS= read -r f; do
                [ -n "$f" ] || continue
                if [ "$f" = .gtkrc-2.0 ]; then rm -f "$HOME/.gtkrc-2.0"; else rm -f "${cfg:?}/$f"; fi
            done <"$b/absent.txt"
        fi
        [ -f "$b/gtkrc-2.0" ] && cp -a "$b/gtkrc-2.0" "$HOME/.gtkrc-2.0"
        info "$(t 'previous KDE/GTK settings restored' 'önceki KDE/GTK ayarları geri yüklendi')"
    fi
    if [ -s "$sdir/button-layout.prev" ] &&
        [ "$(gsettings get org.gnome.desktop.wm.preferences button-layout 2>/dev/null)" = "'appmenu:minimize,maximize,close'" ]; then
        gsettings set org.gnome.desktop.wm.preferences button-layout "$(cat "$sdir/button-layout.prev")" || true
    fi
    # Folders open in the program that opened them before Win7Nux
    local mime=(--file mimeapps.list --group "Default Applications" --key inode/directory) prev
    if [ "$(kreadconfig6 "${mime[@]}" 2>/dev/null)" = linux-explorer.desktop ]; then
        prev=$(cat "$sdir/folder-handler.prev" 2>/dev/null || true)
        if [ -n "$prev" ]; then
            kwriteconfig6 "${mime[@]}" -- "$prev"
        else
            kwriteconfig6 "${mime[@]}" --delete
        fi
    fi
    # Web links open in the browser that opened them before Win7Nux (apply-user.sh;
    # BrowserApplication comes back with kdeglobals)
    local m
    if [ -f "$sdir/browser.prev" ]; then
        while IFS='=' read -r m prev; do
            [ -n "$m" ] || continue
            mime=(--file mimeapps.list --group "Default Applications" --key "$m")
            [ "$(kreadconfig6 "${mime[@]}" 2>/dev/null)" = waterfox.desktop ] || continue
            if [ -n "$prev" ]; then kwriteconfig6 "${mime[@]}" -- "$prev"; else kwriteconfig6 "${mime[@]}" --delete; fi
        done <"$sdir/browser.prev"
    fi
    for f in "$HOME/.local/share/icons/default/index.theme" "$HOME/.icons/default/index.theme"; do
        grep -qs '^Inherits=aero-drop' "$f" && rm -f "$f" && rmdir "${f%/index.theme}" 2>/dev/null
    done

    rm -rf "$sdir"
    echo
    msg "$(t 'Win7Nux removed. Reboot to finish.' 'Win7Nux kaldırıldı. Bitirmek için yeniden başlat.')"
    info "$(t 'Windows fonts were kept in /usr/local/share/fonts/win7nux.' 'Windows yazı tipleri /usr/local/share/fonts/win7nux içinde bırakıldı.')"
    if pacman -Q waterfox-bin >/dev/null 2>&1; then
        info "$(t 'Waterfox stays installed, with your data (to remove it: sudo pacman -Rns waterfox-bin).' \
            'Waterfox verilerinle birlikte kurulu kalır (kaldırmak için: sudo pacman -Rns waterfox-bin).')"
    fi
}

backup_current_settings() {
    local original=$1 cfg=$2 snapshot=$3 f source target
    while IFS= read -r -d '' f; do
        if [ "$f" = .gtkrc-2.0 ]; then
            source=$HOME/$f
            target=$snapshot/$f
        else
            source=$cfg/$f
            target=$snapshot/config/$f
        fi
        if [ -e "$source" ] || [ -L "$source" ]; then
            mkdir -p "$(dirname "$target")"
            cp -a "$source" "$target"
        fi
    done < <(
        (cd "$original/config" && find . \( -type f -o -type l \) -printf '%P\0')
        if [ -f "$original/absent.txt" ]; then
            while IFS= read -r f; do [ -z "$f" ] || printf '%s\0' "$f"; done <"$original/absent.txt"
        fi
        if [ -f "$original/gtkrc-2.0" ]; then printf '.gtkrc-2.0\0'; fi
    )
}

# sddm_restore GROUP KEY VALUE [fallback]: in every SDDM file under /etc that
# has KEY=VALUE, put back the value from before Win7Nux, or remove the key.
# With "fallback", only files the build fallback switched to plain Plasma.
sddm_restore() {
    local g=$1 k=$2 ours=$3 prev f
    prev=$(awk -v key="$g/$k=" 'index($0, key) == 1 { print substr($0, length(key) + 1); exit }' \
        "$W7N_STATE/state/previous-sddm.txt" 2>/dev/null)
    [ "$prev" = "$ours" ] && prev=""
    [ "$prev" = aerothemeplasma.desktop ] && prev=plasma.desktop
    for f in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
        [ -f "$f" ] || continue
        if [ "${4:-}" = fallback ]; then
            grep -Fqx "$f" "$W7N_STATE/state/session-fallback" 2>/dev/null || continue
        fi
        [ "$(kreadconfig6 --file "$f" --group "$g" --key "$k")" = "$ours" ] || continue
        if [ -n "$prev" ]; then
            kwriteconfig6 --file "$f" --group "$g" --key "$k" -- "$prev"
        else
            kwriteconfig6 --file "$f" --group "$g" --key "$k" --delete
        fi
    done
}

# Reinstall the exact installed version (from the package cache when
# possible), so this never becomes a partial upgrade.
reinstall_pkgs() {
    local p ver file dir failed=0
    for p in "$@"; do
        ver=$(pacman -Q "$p" 2>/dev/null | awk '{print $2}') || continue
        [ -n "$ver" ] || continue
        file=""
        for dir in $(pacman-conf CacheDir 2>/dev/null || echo /var/cache/pacman/pkg/); do
            file=$(find "$dir" -maxdepth 1 -name "$p-$ver-*.pkg.tar.*" ! -name '*.sig' 2>/dev/null | head -n1)
            [ -n "$file" ] && break
        done
        if [ -n "$file" ] && pacman -U --noconfirm "$file"; then
            continue
        fi
        if [ "$(pacman -Si "$p" 2>/dev/null | awk -F': *' '/^Version/ {print $2; exit}')" = "$ver" ] &&
            pacman -S --noconfirm "$p"; then
            continue
        fi
        warn "$(t "could not reinstall $p; run: sudo pacman -Syu $p" "$p yeniden kurulamadı; şunu çalıştır: sudo pacman -Syu $p")"
        failed=1
    done
    return "$failed"
}

# Geckium's loader (root-setup.sh waterfox): remove the files Win7Nux put into
# Waterfox's folder and put back the ones that were there before
waterfox_loader_undo() {
    local st=$W7N_STATE/waterfox-loader fx=$WATERFOX_DIR f
    [ -f "$st/installed" ] || return 0
    while IFS= read -r f; do
        [ -n "$f" ] || continue
        rm -f "${fx:?}/$f"
        if [ -f "$st/backup/$f" ]; then install -D -m 644 "$st/backup/$f" "$fx/$f"; fi
    done <"$st/installed"
    rm -rf "$st"
}

root_part() {
    local st=$W7N_STATE/state f prev shome owned m pkgs current
    local manifests=()
    [ "$(id -u)" -eq 0 ] || die "root part needs root"

    # updates must no longer rebuild anything
    systemctl disable --now win7nux-heal.timer >/dev/null 2>&1 || true
    systemctl disable win7nux-plasma-recovery.service >/dev/null 2>&1 || true
    rm -f /etc/systemd/system/win7nux-plasma-recovery.service \
        /etc/systemd/system/win7nux-heal.service /etc/systemd/system/win7nux-heal.timer
    rm -f /etc/pacman.d/hooks/10-win7nux-guard.hook /etc/pacman.d/hooks/80-win7nux-hidden-apps.hook \
        /etc/pacman.d/hooks/90-win7nux-rebuild.hook
    rm -f /etc/sysctl.d/99-win7nux-game.conf /etc/security/limits.d/99-win7nux-game.conf \
        /etc/environment.d/99-win7nux-gaming.conf /etc/modules-load.d/win7nux-ntsync.conf \
        /etc/udev/rules.d/99-win7nux-io-sched.rules /usr/local/bin/win7nux-gamedetect
    udevadm control --reload-rules >/dev/null 2>&1 || true
    if [ -f /etc/gamemode.ini ] && cmp -s /etc/gamemode.ini "$lib/../config/game/gamemode.ini" 2>/dev/null; then
        rm -f /etc/gamemode.ini
    fi
    systemctl daemon-reload

    # Bring back the file manager while Explorer is still available.
    if [ -s "$st/dolphin-removed" ]; then
        pkgs=$(LC_ALL=C sort -u "$st/dolphin-removed" | tr '\n' ' ')
        info "$(t "reinstalling the file manager: $pkgs" "dosya yöneticisi yeniden kuruluyor: $pkgs")"
        # shellcheck disable=SC2086  # one word per package
        pacman -S --needed --noconfirm $pkgs ||
            die "$(t "could not reinstall $pkgs; run: sudo pacman -Syu $pkgs" "$pkgs yeniden kurulamadı; şunu çalıştır: sudo pacman -Syu $pkgs")"
    fi

    for m in "$st"/manifest-*.txt; do
        if [ -f "$m" ]; then manifests+=("$m"); fi
    done
    owned=$(mktemp)
    if ! pacman -Qlq 2>/dev/null | LC_ALL=C sort -u >"$owned"; then
        rm -f "$owned"
        die "could not read installed package files"
    fi
    if [ "${#manifests[@]}" -gt 0 ]; then
        if ! pkgs=$(cat "${manifests[@]}" | LC_ALL=C sort -u | LC_ALL=C comm -12 - "$owned" |
            xargs -r -d '\n' pacman -Qoq -- 2>/dev/null | sort -u | tr '\n' ' '); then
            rm -f "$owned"
            die "could not identify packages to reinstall"
        fi
        if [ -n "$pkgs" ]; then
            info "$(t "reinstalling the stock packages: $pkgs" "orijinal paketler yeniden kuruluyor: $pkgs")"
            # shellcheck disable=SC2086  # one word per package
            if ! reinstall_pkgs $pkgs; then
                rm -f "$owned"
                return 1
            fi
        fi
    fi

    prev=$(cat "$st/previous-dm" 2>/dev/null || true)
    current=$(basename "$(readlink -f /etc/systemd/system/display-manager.service)")
    if [ "$current" = sddm.service ] && [ -n "$prev" ] && [ "$prev" != none ] &&
        [ "$prev" != sddm.service ] && systemctl cat "$prev" >/dev/null 2>&1; then
        if ! systemctl enable --force "$prev"; then
            systemctl enable --force sddm.service || warn "could not restore sddm.service"
            rm -f "$owned"
            die "could not enable $prev"
        fi
        info "login manager: sddm -> $prev"
    fi

    # login screen and login manager: every value Win7Nux set goes back to
    # what it was before (previous-sddm.txt), or is removed
    sddm_restore Theme Current sddm-theme-mod
    sddm_restore Theme CursorTheme aero-drop
    sddm_restore Theme CursorSize 32
    sddm_restore Theme Font "Segoe UI,9,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
    sddm_restore Autologin Session aerothemeplasma.desktop
    sddm_restore Autologin Session plasma.desktop fallback
    local genv
    for f in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
        [ -f "$f" ] || continue
        genv=$(kreadconfig6 --file "$f" --group General --key GreeterEnvironment)
        case ",$genv," in *,QML_DISABLE_DISTANCEFIELD=1,*) ;; *) continue ;; esac
        genv=$(tr ',' '\n' <<<"$genv" | grep -v -e '^QML_DISABLE_DISTANCEFIELD=1$' -e '^$' | paste -sd, -)
        if [ -n "$genv" ]; then
            kwriteconfig6 --file "$f" --group General --key GreeterEnvironment -- "$genv"
        else
            kwriteconfig6 --file "$f" --group General --key GreeterEnvironment --delete
        fi
    done
    shome=$(getent passwd sddm | cut -d: -f6)
    if [ -n "$shome" ] && [ -f "$shome/state.conf" ]; then
        kwriteconfig6 --file "$shome/state.conf" --group Last --key Session /usr/share/wayland-sessions/plasma.desktop
        chown sddm:sddm "$shome/state.conf"
    fi
    # the greeter's copies of the user's settings: back to what was there
    if [ -n "$shome" ] && [ -d "$st/sddm-config-backup" ]; then
        for f in kdeglobals plasmarc kcminputrc kwinoutputconfig.json fontconfig; do
            rm -rf "${shome:?}/.config/$f"
            [ -e "$st/sddm-config-backup/$f" ] && cp -a "$st/sddm-config-backup/$f" "$shome/.config/$f"
        done
    fi
    # account picture, if Win7Nux set it and it was not changed since
    local user obj uhome icon pic=/usr/share/plasma/avatars/photos/Sunflower.png
    user=$(cat "$st/user" 2>/dev/null || true)
    if [ -e "$st/user-picture" ] && [ -n "$user" ]; then
        icon=$(kreadconfig6 --file "/var/lib/AccountsService/users/$user" --group User --key Icon 2>/dev/null)
        if [ "$icon" = "$pic" ] || cmp -s "$pic" "/var/lib/AccountsService/icons/$user"; then
            obj=$(busctl call org.freedesktop.Accounts /org/freedesktop/Accounts org.freedesktop.Accounts \
                FindUserByName s "$user" 2>/dev/null | awk '{print $2}' | tr -d '"')
            if [ -z "$obj" ] || ! busctl call org.freedesktop.Accounts "$obj" org.freedesktop.Accounts.User \
                SetIconFile s "" >/dev/null 2>&1; then
                rm -f "/var/lib/AccountsService/icons/$user"
                [ -f "/var/lib/AccountsService/users/$user" ] &&
                    kwriteconfig6 --file "/var/lib/AccountsService/users/$user" --group User --key Icon --delete
            fi
        fi
        uhome=$(getent passwd "$user" | cut -d: -f6)
        [ -n "$uhome" ] && cmp -s "$pic" "$uhome/.face.icon" && rm -f "$uhome/.face.icon"
    fi

    # boot screen
    if [ -f /usr/share/plymouth/themes/PlymouthVista/uninstall.sh ]; then
        (cd /usr/share/plymouth/themes/PlymouthVista && bash ./uninstall.sh -y) || warn "PlymouthVista uninstall"
        # its theme switch rebuilds the initramfs only with mkinitcpio
        if ! command -v mkinitcpio >/dev/null 2>&1 && command -v dracut >/dev/null 2>&1; then
            dracut --regenerate-all --force >/dev/null 2>&1 || warn "dracut --regenerate-all failed"
        fi
    fi

    # AeroThemePlasma files and icon caches that no package owns.
    if [ "${#manifests[@]}" -gt 0 ]; then
        sed -n 's|^\(/usr/share/icons/[^/]\+\)/.*|\1|p' "${manifests[@]}" | LC_ALL=C sort -u |
            while IFS= read -r f; do
                grep -Fqx "$f/" "$owned" || rm -f "$f/icon-theme.cache"
            done
    fi
    for m in "${manifests[@]}"; do
        LC_ALL=C sort -u "$m" | LC_ALL=C comm -23 - "$owned" | while IFS= read -r f; do
            case "$f" in /usr/*|/etc/*) rm -f "$f" ;; esac
        done
        # empty directories left behind, deepest first (never ones a package owns)
        awk -F/ '{ p = ""; for (i = 2; i < NF; i++) { p = p "/" $i; print p "/" } }' "$m" |
            LC_ALL=C sort -u | LC_ALL=C comm -23 - "$owned" | LC_ALL=C sort -r | while IFS= read -r f; do
                f=${f%/}
                case "$f" in /usr/?*/?*|/etc/?*/?*) rmdir "$f" 2>/dev/null || true ;; esac
            done
    done
    rm -f "$owned"
    if grep -qF '/etc/systemd/system/aero-session.service.d/40-win7nux-run7.conf' \
        "$st/manifest-run7.txt" 2>/dev/null; then
        systemctl daemon-reload
    fi
    update-mime-database /usr/share/mime >/dev/null 2>&1 || true

    # the rest of Win7Nux
    if ! pacman -Qo /usr/share/themes/Windows-7-Better >/dev/null 2>&1; then
        rm -rf /usr/share/themes/Windows-7-Better
    fi
    rm -rf /usr/local/share/wallpapers/Win7Nux /usr/local/share/win7nux
    rm -f /usr/local/share/konsole/CommandPrompt.profile /usr/local/share/konsole/CommandPrompt.colorscheme \
        /usr/local/share/konsole/CommandPrompt.colors
    rm -f /usr/local/share/applications/win7nux-cmd.desktop /etc/xdg/autostart/win7nux-firstlogin.desktop
    rm -f /usr/local/bin/win7nux-cmd-here /usr/local/share/kglobalaccel/win7nux-cmd-here.desktop
    rmdir /usr/local/share/kglobalaccel 2>/dev/null || true
    rm -f /usr/local/share/applications/win7nux-run.desktop /usr/local/share/applications/win7nux-system.desktop \
        /usr/local/share/applications/win7nux-search.desktop
    # the KWin scripts with the Windows 7 window and virtual desktop keys, and the
    # virtual desktop dots of the taskbar (root-setup.sh files)
    rm -rf /usr/local/share/kwin/scripts/win7nux-keys /usr/local/share/kwin/scripts/win7nux-desktops \
        /usr/local/share/kwin/scripts/win7nux-snap /usr/local/share/plasma/plasmoids/org.win7nux.desktops
    # the desktop gadgets (root-setup.sh files)
    rm -rf /usr/local/share/plasma/plasmoids/org.win7nux.gadget.*
    # the hidden copies of developer tools' menu entries (root-setup.sh apps)
    for f in /usr/local/share/applications/*.desktop; do
        if [ -f "$f" ] && grep -qx 'X-Win7Nux-Hidden=true' "$f"; then rm -f "$f"; fi
    done
    rm -f /etc/fonts/conf.d/50-win7nux-segoe-fallback.conf
    waterfox_loader_undo
    f=/usr/share/icons/default/index.theme
    if grep -qs '^Inherits=aero-drop' "$f" && ! pacman -Qo "$f" >/dev/null 2>&1; then rm -f "$f"; fi
    rm -f /usr/local/bin/win7nux /usr/local/bin/win7nux-app
    rm -f /usr/local/bin/win7nux-endtask
    rm -f /usr/local/bin/win7nux-close-hung
    rm -rf "${W7N_STATE:?}" "${W7N_LOG_DIR:?}" "${W7N_PREFIX:?}"
}

main "$@"
