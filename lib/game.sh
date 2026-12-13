#!/usr/bin/env bash
# Game mode: the Windows "Maximum Performance" plan for one gaming session.
# While it is on, the CPU governor and energy preference favour performance
# and swappiness drops, the way the Windows plan keeps the processor at its
# highest state; `off` puts back exactly what was there before. Persistent
# base tunings (sysctl, file limits, GameMode's own config) are installed
# into /etc by root-setup.sh and by `win7nux game install`; this switch is
# the runtime part only, and it tolerates systems where a knob does not
# exist (WSL, fixed-frequency hosts) by warning instead of failing.
set -euo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"

state=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
saved=$state/game-mode.saved
# Tests point this at a fixture tree; production reads the real sysfs.
sysfs=${WIN7NUX_GAME_SYSFS:-/sys/devices/system/cpu/cpufreq}

priv() {
    # Without a terminal (watchers, timers) sudo must not wait for a
    # password forever; -n fails at once and the caller warns instead.
    if [ "$(id -u)" -eq 0 ]; then "$@";
    elif [ -t 0 ]; then sudo "$@";
    else sudo -n "$@"; fi
}

gov_files() { compgen -G "$sysfs/policy*/scaling_governor" || true; }
epp_files() { compgen -G "$sysfs/policy*/energy_performance_preference" || true; }
read1() { local v; v=$(cat "$1" 2>/dev/null) && printf '%s' "$v" || true; }

have_ppd() {
    command -v powerprofilesctl >/dev/null 2>&1 && powerprofilesctl get >/dev/null 2>&1
}

save_state() {
    mkdir -p "$state"
    {
        local f
        for f in $(gov_files); do printf 'governor:%s=%s\n' "$f" "$(read1 "$f")"; done
        for f in $(epp_files); do printf 'epp:%s=%s\n' "$f" "$(read1 "$f")"; done
        printf 'swappiness=%s\n' "$(sysctl -n vm.swappiness 2>/dev/null || true)"
        if have_ppd; then printf 'ppd=%s\n' "$(powerprofilesctl get 2>/dev/null || true)"; fi
        if systemctl is-active ananicy-cpp >/dev/null 2>&1; then
            echo 'ananicy=active'
        else
            echo 'ananicy=inactive'
        fi
    } >"$saved.tmp"
    mv "$saved.tmp" "$saved"
}

write_value() { # file value
    printf '%s\n' "$2" | priv tee "$1" >/dev/null 2>&1
}

game_on() {
    if [ -e "$saved" ]; then
        msg "$(t 'Game mode is already on.' 'Oyun modu zaten açık.')"
        return 0
    fi
    save_state

    if have_ppd; then
        # The daemon owns the governor; asking it for performance is the
        # supported way and needs no root.
        powerprofilesctl set performance >/dev/null 2>&1 ||
            warn "$(t 'power-profiles-daemon did not accept the performance profile.' 'power-profiles-daemon performans profilini kabul etmedi.')"
        info "$(t 'Power profile: performance (power-profiles-daemon)' 'Güç profili: performans (power-profiles-daemon)')"
    else
        local f any=0
        for f in $(gov_files); do
            if write_value "$f" performance; then any=1; fi
        done
        [ "$any" = 1 ] ||
            warn "$(t 'CPU governor is not writable here; performance mode may already be fixed by the host.' 'CPU yöneticisi burada yazılabilir değil; performans modu ana sistemce sabitlenmiş olabilir.')"
    fi

    local epp_done=0
    for f in $(epp_files); do
        if write_value "$f" performance; then epp_done=1; fi
    done
    [ "$epp_done" = 0 ] || info "$(t 'Energy performance preference: performance' 'Enerji performans tercihi: performans')"

    # Low swappiness is for disk swap; on zram it is backwards (compressed
    # pages are cheap, the file cache is not), so leave zram systems alone.
    if grep -qE '^[^[:space:]]*/zram' /proc/swaps 2>/dev/null; then
        info "$(t 'zram swap detected; swappiness left as the system set it.' 'zram takas algılandı; swappiness sistemin ayarına bırakıldı.')"
    elif priv sysctl -w vm.swappiness=10 >/dev/null 2>&1; then
        info "$(t 'Swappiness: 10 (restored when game mode ends)' 'Swappiness: 10 (oyun modu bitince geri yüklenir)')"
    else
        warn "$(t 'Could not set vm.swappiness.' 'vm.swappiness ayarlanamadı.')"
    fi

    if grep -qx 'ananicy=active' "$saved"; then
        # GameMode and ananicy-cpp fight over process priorities; CachyOS
        # documents disabling one while the other runs.
        if priv systemctl stop ananicy-cpp >/dev/null 2>&1; then
            info "$(t 'ananicy-cpp stopped while game mode is on.' 'Oyun modu açıkken ananicy-cpp durduruldu.')"
        else
            warn "$(t 'ananicy-cpp is running and may fight GameMode over priorities.' 'ananicy-cpp çalışıyor ve öncelikler için GameMode ile çakışabilir.')"
        fi
    fi

    msg "$(t 'Game mode on. In Steam use: gamemoderun %command%' 'Oyun modu açık. Steam’de şunu kullan: gamemoderun %command%')"
}

game_off() {
    [ -e "$saved" ] || { msg "$(t 'Game mode is not on.' 'Oyun modu açık değil.')"; return 0; }
    local key value
    while IFS='=' read -r key value; do
        case "$key" in
            governor:*|epp:*)
                if [ -n "$value" ]; then
                    write_value "${key#*:}" "$value" ||
                        warn "$(t 'Could not restore:' 'Şu geri yüklenemedi:') ${key#*:}"
                fi
                ;;
            swappiness)
                if [ -n "$value" ]; then
                    priv sysctl -w "vm.swappiness=$value" >/dev/null 2>&1 ||
                        warn "$(t 'Could not restore vm.swappiness.' 'vm.swappiness geri yüklenemedi.')"
                fi
                ;;
            ppd)
                if [ -n "$value" ]; then
                    powerprofilesctl set "$value" >/dev/null 2>&1 || true
                fi
                ;;
            ananicy)
                if [ "$value" = active ]; then
                    priv systemctl start ananicy-cpp >/dev/null 2>&1 ||
                        warn "$(t 'Could not restart ananicy-cpp.' 'ananicy-cpp yeniden başlatılamadı.')"
                fi
                ;;
        esac
    done <"$saved"
    rm -f -- "$saved"
    msg "$(t 'Game mode off. Previous settings restored.' 'Oyun modu kapalı. Önceki ayarlar geri yüklendi.')"
}

game_status() {
    local f values
    if [ -e "$saved" ]; then
        printf '%-18s%s\n' "$(t 'Game mode:' 'Oyun modu:')" "$(t 'on' 'açık')"
    else
        printf '%-18s%s\n' "$(t 'Game mode:' 'Oyun modu:')" "$(t 'off' 'kapalı')"
    fi
    if have_ppd; then
        printf '%-18s%s\n' "$(t 'Power profile:' 'Güç profili:')" "$(powerprofilesctl get 2>/dev/null || echo '-')"
    fi
    values=$(for f in $(gov_files); do read1 "$f"; done | sort -u | paste -sd, -)
    printf '%-18s%s\n' "$(t 'Governor:' 'Yönetici:')" "${values:--}"
    values=$(for f in $(epp_files); do read1 "$f"; done | sort -u | paste -sd, -)
    printf '%-18s%s\n' "$(t 'EPP:' 'EPP:')" "${values:--}"
    printf '%-18s%s\n' 'Swappiness:' "$(sysctl -n vm.swappiness 2>/dev/null || echo '-')"
    printf '%-18s%s\n' 'vm.max_map_count:' "$(sysctl -n vm.max_map_count 2>/dev/null || echo '-')"
    printf '%-18s%s\n' 'nofile:' "$(ulimit -Hn 2>/dev/null || echo '-')"
    game_auto status
    if command -v gamemoded >/dev/null 2>&1; then
        local out rc=0
        out=$(timeout 15 gamemoded -t 2>&1) || rc=$?
        if [ "$rc" = 0 ] && ! printf '%s\n' "$out" | grep -q 'Tests Failed'; then
            printf '%-18s%s\n' 'GameMode:' "$(t 'tests pass' 'testler geçiyor')"
        else
            printf '%-18s%s\n' 'GameMode:' "$(t 'tests did not pass (run: gamemoded -t)' 'testler geçmedi (çalıştır: gamemoded -t)')"
        fi
    else
        printf '%-18s%s\n' 'GameMode:' "$(t 'not installed (win7nux game install)' 'kurulu değil (win7nux game install)')"
    fi
}

install_configs() {
    local src=$HERE/../config/game
    [ -d "$src" ] || return 0
    priv install -Dm644 "$src/sysctl.conf" /etc/sysctl.d/99-win7nux-game.conf
    priv install -Dm644 "$src/limits.conf" /etc/security/limits.d/99-win7nux-game.conf
    priv install -Dm644 "$src/environment.conf" /etc/environment.d/99-win7nux-gaming.conf
    priv install -Dm644 "$src/ntsync-modules.conf" /etc/modules-load.d/win7nux-ntsync.conf
    priv install -Dm644 "$src/io-sched.rules" /etc/udev/rules.d/99-win7nux-io-sched.rules
    priv udevadm control --reload-rules >/dev/null 2>&1 || true
    if [ ! -e /etc/gamemode.ini ]; then
        priv install -Dm644 "$src/gamemode.ini" /etc/gamemode.ini
    else
        info "$(t '/etc/gamemode.ini already exists; keeping it.' '/etc/gamemode.ini zaten var; olduğu gibi bırakıldı.')"
    fi
    priv sysctl -p /etc/sysctl.d/99-win7nux-game.conf >/dev/null 2>&1 ||
        warn "$(t 'Could not apply the sysctl file now; it applies at boot.' 'Sysctl dosyası şimdi uygulanamadı; açılışta uygulanır.')"
}

install_watcher_unit() {
    local src=$HERE/../config/game/win7nux-game-watch.service
    [ -f "$src" ] || return 0
    local unit=${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/win7nux-game-watch.service
    mkdir -p "$(dirname "$unit")"
    install -m 644 "$src" "$unit"
}

game_auto() {
    case "${1:-status}" in
        on)
            install_watcher_unit
            if [ ! -x /usr/local/bin/win7nux-gamedetect ]; then
                die "$(t 'win7nux-gamedetect is not installed; reinstall Win7Nux or run its build step.' 'win7nux-gamedetect kurulu değil; Win7Nux’u yeniden kur ya da derleme adımını çalıştır.')"
            fi
            systemctl --user enable --now win7nux-game-watch.service >/dev/null 2>&1 ||
                die "$(t 'Could not enable the game watcher.' 'Oyun izleyicisi açılamadı.')"
            msg "$(t 'Automatic game detection on: games are registered with GameMode as they start.' 'Otomatik oyun algılama açık: oyunlar başlarken GameMode’a kaydedilir.')"
            ;;
        off)
            systemctl --user disable --now win7nux-game-watch.service >/dev/null 2>&1 || true
            msg "$(t 'Automatic game detection off.' 'Otomatik oyun algılama kapalı.')"
            ;;
        status)
            local state
            state=$(systemctl --user is-active win7nux-game-watch.service 2>/dev/null || echo inactive)
            printf '%-18s%s\n' "$(t 'Auto-detect:' 'Otomatik algılama:')" "$state"
            ;;
        *) die "usage: win7nux game auto [on|off|status]" ;;
    esac
}

install_game() {
    if ! priv pacman -S --needed --noconfirm gamemode lib32-gamemode; then
        die "$(t 'Package installation failed. lib32-gamemode needs the multilib repository enabled in /etc/pacman.conf.' 'Paket kurulumu başarısız. lib32-gamemode için /etc/pacman.conf içinde multilib deposu açık olmalı.')"
    fi
    local user=${SUDO_USER:-$USER}
    if [ "$(id -u)" -eq 0 ] && [ -z "${SUDO_USER:-}" ]; then
        info "$(t 'Run as your desktop user (win7nux game install) so your account joins the gamemode group.' 'Masaüstü kullanıcınla çalıştır (win7nux game install), hesabın gamemode grubuna girsin.')"
    else
        priv usermod -aG gamemode "$user" ||
            warn "$(t 'Could not add %s to the gamemode group.' 'Şu kullanıcı gamemode grubuna eklenemedi: %s') $user"
    fi
    install_configs
    install_watcher_unit
    systemctl --user enable --now win7nux-game-watch.service >/dev/null 2>&1 ||
        warn "$(t 'Automatic game detection could not be started now; enable it with: win7nux game auto on' 'Otomatik oyun algılama şimdi başlatılamadı; şununla aç: win7nux game auto on')"
    msg "$(t 'Game packages installed. Log out and back in for the gamemode group, then use: gamemoderun %command% in Steam. Optional overlay: sudo pacman -S mangohud' 'Oyun paketleri kuruldu. gamemode grubu için oturumu kapatıp yeniden aç, sonra Steam’de şunu kullan: gamemoderun %command%. İsteğe bağlı katman: sudo pacman -S mangohud')"
}

choice=${1:-status}
case "$choice" in
    on) game_on ;;
    off) game_off ;;
    status) game_status ;;
    install) install_game ;;
    auto) game_auto "$@" ;;
    *) die "usage: win7nux game [on|off|status|install|auto [on|off|status]]" ;;
esac
