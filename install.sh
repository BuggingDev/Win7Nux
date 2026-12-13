#!/usr/bin/env bash
# Win7Nux installer: the Windows 7 look on CachyOS / Arch Linux with KDE Plasma 6,
# built on AeroThemePlasma. Run it as your normal user; it asks for the sudo
# password once and needs no other input.
#
#   curl -fsSL https://raw.githubusercontent.com/BuggingDev/Win7Nux/main/install.sh | bash
#
# Options: --no-plymouth  keep the current boot screen
#          --no-gtk       keep the current GTK theme
#          --no-ms-fonts  never download Microsoft fonts from Microsoft's image
#          --waterfox     install and select Waterfox with the Aero theme
#          --sddm         use the Windows 7 login screen via SDDM
#          --profile=daily|light   choose the desktop background services
#          --keep-dolphin keep Dolphin (by default Explorer replaces it)
#          --addons       update Run7 and gadgets on an existing Plasma desktop
#                         selected automatically on WSL
#          --reboot       reboot when done
#
# Everything is inside main() so that "curl | bash" runs nothing until the
# whole file has arrived.

main() {
    set -Euo pipefail

    # ------------------------------------------------ fetch the repository
    local self=${BASH_SOURCE[0]:-} here=""
    if [ -n "$self" ] && [ -f "$self" ]; then
        here=$(cd "$(dirname "$self")" && pwd)
    fi
    if [ -z "$here" ] || [ ! -f "$here/lib/common.sh" ]; then
        echo "==> Win7Nux: downloading..."
        command -v git >/dev/null 2>&1 || sudo pacman -S --needed --noconfirm git
        W7N_CHECKOUT=$(mktemp -d "${TMPDIR:-/tmp}/win7nux.XXXXXX") || exit 1
        trap 'rm -rf -- "$W7N_CHECKOUT"' EXIT
        git clone -q --depth 1 --branch main https://github.com/BuggingDev/Win7Nux.git "$W7N_CHECKOUT/Win7Nux" || {
            echo "==> ERROR: could not download Win7Nux from GitHub" >&2
            exit 1
        }
        bash "$W7N_CHECKOUT/Win7Nux/install.sh" "$@" </dev/null
        exit $?
    fi

    # shellcheck source=lib/common.sh
    . "$here/lib/common.sh"

    local opt_plymouth=1 opt_gtk=1 opt_msfonts=1 opt_waterfox=0 opt_sddm=0 opt_profile=
    local opt_dolphin=0 opt_addons=0 opt_reboot=0 a
    if w7n_is_wsl; then opt_addons=1; fi
    for a in "$@"; do
        case "$a" in
            --no-plymouth) opt_plymouth=0 ;;
            --no-gtk) opt_gtk=0 ;;
            --no-ms-fonts) opt_msfonts=0 ;;
            --waterfox) opt_waterfox=1 ;;
            --no-waterfox) opt_waterfox=0 ;;
            --sddm) opt_sddm=1 ;;
            --profile=daily|--profile=light) opt_profile=${a#*=} ;;
            --keep-dolphin) opt_dolphin=1 ;;
            --addons) opt_addons=1 ;;
            --reboot) opt_reboot=1 ;;
            -h|--help) sed -n '2,17p' "$here/install.sh"; exit 0 ;;
            *) die "$(t "unknown option: $a" "bilinmeyen seçenek: $a")" ;;
        esac
    done

    # ------------------------------------------------------- preflight
    if [ "$(id -u)" -eq 0 ]; then
        if [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != root ]; then
            exec sudo -u "$SUDO_USER" -H bash "$here/install.sh" "$@"
        fi
        die "$(t 'run the installer as your normal user, not root' 'kurulumu root ile değil, kendi kullanıcınla çalıştır')"
    fi
    command -v pacman >/dev/null 2>&1 || die "$(t 'Win7Nux needs CachyOS or another Arch-based system' 'Win7Nux için CachyOS ya da Arch tabanlı bir sistem gerekli')"
    [ "$(uname -m)" = x86_64 ] || die "x86_64 only"
    command -v sudo >/dev/null 2>&1 || die "sudo is required"
    if [ "$opt_addons" = 1 ]; then
        pacman -Q plasma-workspace >/dev/null 2>&1 ||
            die "$(t 'Install a KDE Plasma desktop before updating its addons' 'Masaüstü araçlarını güncellemeden önce KDE Plasma kurulu olmalı')"
    else
        local free_gb
        free_gb=$(df -Pk /var | awk 'NR == 2 {print int($4 / 1048576)}')
        [ "${free_gb:-0}" -ge 4 ] || die "$(t 'at least 4 GB free space is needed under /var' '/var altında en az 4 GB boş alan gerekli')"
    fi
    # (gitgud.io answers plain web requests from scripts with 403; git works)
    if [ "$opt_addons" = 0 ] && command -v git >/dev/null 2>&1; then
        local try reach=0
        for try in 1 2 3; do
            if timeout 45 git ls-remote --heads "$ATP_TOP_URL" >/dev/null 2>&1; then reach=1; break; fi
            [ "$try" -lt 3 ] && sleep 10
        done
        [ "$reach" = 1 ] ||
            die "$(t 'no connection to gitgud.io (AeroThemePlasma source); try again later' 'gitgud.io adresine (AeroThemePlasma kaynağı) bağlanılamıyor; biraz sonra yeniden dene')"
    fi

    local logdir=${XDG_CACHE_HOME:-$HOME/.cache}/win7nux
    mkdir -p "$logdir" || die "could not create the installation log directory"
    local install_lock
    exec {install_lock}>"$logdir/install.lock" || die "could not open the installation lock"
    flock -n "$install_lock" ||
        die "$(t 'Win7Nux is already being installed' 'Win7Nux kurulumu zaten çalışıyor')"
    LOGF=$logdir/install-$(date +%Y%m%d-%H%M%S).log

    msg "Win7Nux: $(t 'Windows 7 look for KDE Plasma' 'KDE Plasma için Windows 7 görünümü')"
    info "$(t 'Your sudo password is asked once; everything else is automatic.' 'sudo parolan bir kez sorulur; gerisi otomatik.')"
    sudo -v || die "sudo"
    (
        exec {install_lock}>&-
        while sleep 50; do sudo -n -v 2>/dev/null || exit; kill -0 "$$" 2>/dev/null || exit; done
    ) &
    W7N_KEEPALIVE=$!
    trap 'kill "$W7N_KEEPALIVE" 2>/dev/null' EXIT

    install_bundled_addons() (
        local stage revision
        run7_build=$(mktemp -d "${TMPDIR:-/tmp}/win7nux-run7.XXXXXX") || exit 1
        trap 'rm -rf -- "$run7_build"' EXIT
        stage=$run7_build/stage
        revision=$(git -C "$here" rev-parse --short HEAD 2>/dev/null || printf local)
        cmake -S "$here/components/run7" -B "$run7_build/obj" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DRUN7_TESTS=ON -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_SYSCONFDIR=/etc || exit 1
        cmake --build "$run7_build/obj" --parallel 4 || exit 1
        ctest --test-dir "$run7_build/obj" --output-on-failure || exit 1
        DESTDIR="$stage" cmake --install "$run7_build/obj" || exit 1
        "$stage/usr/local/bin/run7" --version || exit 1
        cmake -S "$here/components/control-center" -B "$run7_build/center" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local || exit 1
        cmake --build "$run7_build/center" --parallel 4 || exit 1
        DESTDIR="$stage" cmake --install "$run7_build/center" || exit 1
        sudo bash "$here/lib/root-setup.sh" addons "$here" "$stage" "$revision" || exit 1
        /usr/local/bin/run7 --register-browser || warn "Run7 browser connection could not be registered"
    )

    if [ "$opt_addons" = 1 ]; then
        msg "$(t 'Updating Run7 and desktop gadgets' 'Run7 ve masaüstü araçları güncelleniyor')"
        local missing=() package
        for package in "${W7N_RUN7_PACKAGES[@]}"; do
            pacman -Q "$package" >/dev/null 2>&1 || missing+=("$package")
        done
        if [ "${#missing[@]}" -gt 0 ]; then
            sudo pacman -S --needed --noconfirm "${missing[@]}" 2>&1 | tee -a "$LOGF" ||
                die "$(t "Package installation failed. Log: $LOGF" "Paket kurulamadı. Kayıt $LOGF")"
        fi
        install_bundled_addons 2>&1 | tee -a "$LOGF" ||
            die "$(t "Addon installation failed. Log: $LOGF" "Araçlar kurulamadı. Kayıt $LOGF")"
        if [ -n "$opt_profile" ]; then bash "$here/lib/profile.sh" "$opt_profile" | tee -a "$LOGF"; fi
        bash "$here/lib/session-addons.sh" reload 2>&1 | tee -a "$LOGF" ||
            die "$(t "Addons are installed. Restart the desktop to load them. Log: $LOGF" \
                "Araçlar kuruldu. Yüklemek için masaüstünü yeniden başlat. Kayıt $LOGF")"
        return 0
    fi

    # -------------------------------------------------------- packages
    # Migrate the old blocking pacman hook before the first system update.
    # On a fresh installation these files are installed after dependencies.
    local tools_ready=0
    if [ -f "$W7N_STATE/state/user" ]; then
        sudo bash "$here/lib/root-setup.sh" files "$here" "$USER" 2>&1 | tee -a "$LOGF"
        sudo bash "$here/lib/root-setup.sh" maintenance "$here" 2>&1 | tee -a "$LOGF"
        tools_ready=1
    fi
    msg "$(t 'Updating the system and installing packages' 'Sistem güncelleniyor, paketler kuruluyor')"
    local pkgs=("${W7N_RUN7_PACKAGES[@]}" git extra-cmake-modules unzip qt6-virtualkeyboard qt6-multimedia
        qt6-5compat qt6-wayland vulkan-headers plasma5support python-gobject ffmpeg
        kvantum base-devel plasma-nm plasma-pa plasma-workspace plasma-desktop
        ccache konsole ttf-cascadia-code qt6-tools
        frameworkintegration kcompletion kio kio-extras solid libcups)
    if [ "$opt_sddm" = 1 ]; then pkgs+=(sddm sddm-kcm); fi
    pacman -Q plasma-workspace >/dev/null 2>&1 || pkgs+=(plasma-meta)
    local attempt ok=0
    for attempt in 1 2 3; do   # mirrors time out now and then
        if sudo pacman -Syu --needed --noconfirm "${pkgs[@]}" 2>&1 | tee -a "$LOGF"; then
            ok=1
            break
        fi
        [ "$attempt" -lt 3 ] && warn "$(t "pacman failed (try $attempt/3), retrying" "pacman başarısız (deneme $attempt/3), tekrar deneniyor")" && sleep 15
    done
    [ "$ok" = 1 ] || die "$(t "pacman failed, see $LOGF" "pacman hata verdi, bkz. $LOGF")"

    # CachyOS can provide optional packages in its repositories. On Arch,
    # makepkg also works on a fresh system with no AUR helper installed.
    optional_package() {
        local pkg=$1 limit=$2
        pacman -Q "$pkg" >/dev/null 2>&1 && return 0
        if pacman -Si "$pkg" >/dev/null 2>&1; then
            sudo pacman -S --needed --noconfirm "$pkg"
        elif command -v paru >/dev/null 2>&1; then
            timeout "$limit" paru -S --needed --noconfirm --skipreview "$pkg"
        else
            (
                local build_dir
                build_dir=$(mktemp -d "${TMPDIR:-/tmp}/win7nux-aur.XXXXXX") || exit 1
                trap 'rm -rf "$build_dir"' EXIT
                timeout 120 git clone -q --depth 1 "https://aur.archlinux.org/$pkg.git" "$build_dir/$pkg" &&
                    cd "$build_dir/$pkg" && timeout "$limit" makepkg --syncdeps --install --needed --noconfirm
            )
        fi
    }

    # ---------------------------------------------- Win7Nux and AeroThemePlasma
    msg "$(t 'Installing Win7Nux' 'Win7Nux kuruluyor')"
    if [ "$tools_ready" = 0 ]; then
        sudo bash "$here/lib/root-setup.sh" files "$here" "$USER" 2>&1 | tee -a "$LOGF" ||
            die "$(t "setup failed, see $LOGF" "kurulum hata verdi, bkz. $LOGF")"
        sudo bash "$here/lib/root-setup.sh" maintenance "$here" 2>&1 | tee -a "$LOGF"
    fi

    msg "$(t 'Building AeroThemePlasma (5-15 minutes the first time)' 'AeroThemePlasma derleniyor (ilk seferde 5-15 dakika)')"
    local aero_ready=1
    if ! sudo "$W7N_PREFIX/build-atp.sh" --install 2>&1 | tee -a "$LOGF"; then
        aero_ready=0
        warn "$(t "Plasma is available while Aero is pending. The maintenance timer will retry. Log: $W7N_LOG_DIR/build.log" \
            "Aero beklenirken Plasma oturumu kullanılabilir. Bakım zamanlayıcısı yeniden deneyecek. Kayıt: $W7N_LOG_DIR/build.log")"
    fi

    msg "$(t 'Installing Run7 (Alt+Space)' 'Run7 kuruluyor (Alt+Space)')"
    install_bundled_addons 2>&1 | tee -a "$LOGF" ||
        die "$(t "Addon installation failed. Log: $LOGF" "Araçlar kurulamadı. Kayıt $LOGF")"
    bash "$here/lib/session-addons.sh" refresh-gadgets 2>&1 | tee -a "$LOGF" ||
        die "$(t "Could not update the user gadgets. Log: $LOGF" "Kullanıcı araçları güncellenemedi. Kayıt $LOGF")"
    if [ "$aero_ready" = 0 ]; then
        if [ -n "$opt_profile" ]; then bash "$here/lib/profile.sh" "$opt_profile" | tee -a "$LOGF"; fi
        info "$(t 'Run win7nux status to check Aero readiness.' 'Aero durumunu görmek için win7nux status komutunu çalıştır.')"
        return 0
    fi

    # ------------------------------------------------------------ fonts
    msg "$(t 'Fonts (Segoe UI)' 'Yazı tipleri (Segoe UI)')"
    if ! sudo "$W7N_PREFIX/fonts.sh" --user "$USER" 2>&1 | tee -a "$LOGF"; then
        if [ "$opt_msfonts" = 1 ]; then
            info "$(t 'No Windows partition found: fetching the fonts from Microsoft'"'"'s Windows 11 image (AUR ttf-ms-win11-auto, a few minutes)...' \
                'Windows bölümü bulunamadı: yazı tipleri Microsoft'"'"'un Windows 11 kalıbından alınıyor (AUR ttf-ms-win11-auto, birkaç dakika)...')"
            optional_package ttf-ms-win11-auto 45m </dev/null >>"$LOGF" 2>&1 ||
                warn "$(t 'Microsoft font download failed' 'Microsoft yazı tipi indirmesi başarısız')"
        fi
        if [ -z "$(fc-list ':family=Segoe UI' family)" ]; then
            optional_package ttf-selawik 15m </dev/null >>"$LOGF" 2>&1 ||
                warn "$(t 'Selawik could not be installed; using the available fallback fonts' 'Selawik kurulamadı; mevcut yedek yazı tipleri kullanılacak')"
        fi
    fi

    # ---------------------------------------------------------- browser
    # Waterfox from the AUR (waterfox-bin: Waterfox's own build, unpacked into
    # /opt/waterfox); root-setup.sh extras and apply-user.sh then give it the
    # Windows 7 look and make it the web browser
    if [ "$opt_waterfox" = 1 ] && [ ! -x "$WATERFOX_DIR/waterfox" ]; then
        msg "$(t 'Web browser (Waterfox)' 'Web tarayıcısı (Waterfox)')"
        optional_package waterfox-bin 30m </dev/null >>"$LOGF" 2>&1 ||
            warn "$(t "Waterfox could not be installed. See $LOGF. Install waterfox-bin to try again with win7nux waterfox." \
                "Waterfox kurulamadı. Kayıt: $LOGF. Yeniden denemek için waterfox-bin paketini kurup win7nux waterfox komutunu çalıştır.")"
    fi

    # ----------------------------------------------------- file manager
    # Explorer, built with AeroThemePlasma above, opens every folder, so Dolphin
    # goes (only once Explorer runs; uninstall.sh puts it back)
    if [ "$opt_dolphin" = 0 ]; then
        msg "$(t 'File manager: Explorer instead of Dolphin' 'Dosya yöneticisi: Dolphin yerine Explorer')"
        sudo bash "$W7N_PREFIX/root-setup.sh" dolphin 2>&1 | tee -a "$LOGF" || warn "Dolphin"
    fi

    # ----------------------------------------------------------- extras
    if [ "$opt_gtk" = 1 ]; then
        msg "$(t 'GTK theme' 'GTK teması')"
        sudo bash "$W7N_PREFIX/root-setup.sh" gtk 2>&1 | tee -a "$LOGF" || warn "GTK theme"
    fi
    if [ "$opt_plymouth" = 1 ] && pacman -Q plymouth >/dev/null 2>&1; then
        msg "$(t 'Boot screen' 'Açılış ekranı')"
        sudo bash "$W7N_PREFIX/root-setup.sh" plymouth 2>&1 | tee -a "$LOGF" || warn "Plymouth"
    fi
    sudo bash "$W7N_PREFIX/root-setup.sh" extras 2>&1 | tee -a "$LOGF" || warn "extras"
    local browser=
    if [ "$opt_waterfox" = 1 ]; then
        browser=waterfox
        sudo bash "$W7N_PREFIX/root-setup.sh" waterfox 2>&1 | tee -a "$LOGF" || warn "Geckium loader"
    fi

    msg "$(t 'Windows 7 settings' 'Windows 7 ayarları')"
    bash "$W7N_PREFIX/apply-user.sh" "$browser" "$opt_profile" 2>&1 | tee -a "$LOGF" ||
        die "$(t "settings failed, see $LOGF" "ayarlar yazılamadı, bkz. $LOGF")"

    if [ "$opt_sddm" = 1 ]; then
        msg "$(t 'Login screen' 'Giriş ekranı')"
        sudo bash "$W7N_PREFIX/root-setup.sh" sddm "$USER" 2>&1 | tee -a "$LOGF" ||
            die "$(t "login screen setup failed, see $LOGF" "giriş ekranı ayarlanamadı, bkz. $LOGF")"
    fi
    echo
    msg "$(t 'Done. Select AeroThemePlasma at your next login.' 'Bitti. Bir sonraki girişte AeroThemePlasma oturumunu seç.')"
    info "$(t 'After KDE updates AeroThemePlasma is rebuilt automatically. Help: win7nux' \
        'KDE güncellemelerinden sonra AeroThemePlasma kendiliğinden yeniden derlenir. Yardım: win7nux')"
    if [ "$opt_reboot" = 1 ]; then
        sudo systemctl reboot
    fi
}

main "$@"
