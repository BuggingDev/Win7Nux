#!/usr/bin/env bash
# Dikte (github.com/yusufipk/dikte): system-wide voice dictation that
# Explorer's search box dictates through. Installed by default from
# apply-user.sh; this is the manual way back in after removing it.
set -euo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"

dest=${XDG_DATA_HOME:-$HOME/.local/share}/dikte

present() {
    command -v dikte >/dev/null 2>&1 || [ -x "$HOME/.local/bin/dikte" ]
}

case "${1:-status}" in
    status)
        if present; then
            printf '%-18s%s\n' 'dikte:' "$(command -v dikte 2>/dev/null || echo "$HOME/.local/bin/dikte")"
        else
            printf '%-18s%s\n' 'dikte:' "$(t 'not installed (win7nux dikte install)' 'kurulu değil (win7nux dikte install)')"
        fi
        ;;
    install)
        if present; then
            msg "$(t 'Dikte is already installed.' 'Dikte zaten kurulu.')"
            exit 0
        fi
        sudo pacman -S --needed --noconfirm python-pyqt6 ydotool wl-clipboard ffmpeg pipewire-audio ||
            die "$(t 'Installing Dikte dependencies failed.' 'Dikte bağımlılıkları kurulamadı.')"
        systemctl --user enable --now ydotool >/dev/null 2>&1 ||
            warn "$(t 'ydotool could not be started; auto-paste will not work until it runs.' 'ydotool başlatılamadı; otomatik yapıştırma çalışmayacak.')"
        if [ -d "$dest/.git" ]; then
            git -C "$dest" pull --ff-only >/dev/null 2>&1 ||
                warn "$(t 'Could not update the existing Dikte clone.' 'Var olan Dikte klonu güncellenemedi.')"
        elif [ -e "$dest" ]; then
            die "$(t '%s exists and is not a Dikte clone; move it aside and retry.' '%s var ve bir Dikte klonu değil; kenara alıp yeniden dene.') $dest"
        else
            git clone --depth 1 https://github.com/yusufipk/dikte "$dest" ||
                die "$(t 'Could not clone Dikte (network?).' 'Dikte klonlanamadı (ağ?).')"
        fi
        (cd "$dest" && ./install.sh) ||
            die "$(t 'Dikte installer failed.' 'Dikte kurulumu başarısız.')"
        msg "$(t 'Dikte installed. Its shortcuts apply at the next login; download a speech model in its Settings on first start.' 'Dikte kuruldu. Kısayolları sonraki girişte etkinleşir; ilk açılışta Ayarlar’dan bir konuşma modeli indir.')"
        ;;
    *) die "usage: win7nux dikte [install|status]" ;;
esac
