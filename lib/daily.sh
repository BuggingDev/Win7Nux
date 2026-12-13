#!/usr/bin/env bash
# Inventory is read-only. Package changes use pacman's normal confirmation.
set -euo pipefail
here=$(dirname "$(readlink -f "$0")")
. "$here/common.sh"

mode=${1:-check}
case "$mode" in
    check|install) ;;
    *) die "usage: win7nux daily [check|install]" ;;
esac
shift || true
groups=(files media office desktop backup games)
if w7n_is_wsl; then
    echo "$(t 'WSL • Check physical devices on the native installation.' 'WSL • Fiziksel aygıtları doğrudan kurulumda dene.')"
else
    groups+=(devices print)
fi
requested=("$@")
if [ "$mode" = install ] && [ "$#" = 0 ]; then
    requested=(files media desktop)
fi
for group in "${requested[@]}"; do
    [[ " ${groups[*]} " == *" $group "* && "$group" =~ ^[a-z]+$ ]] ||
        die "$(t 'Unavailable group' 'Kullanılamayan grup') $group"
done
if [ "${#requested[@]}" -eq 0 ]; then requested=("${groups[@]}"); fi
installed=$(pacman -Qq)
missing=()
for group in "${requested[@]}"; do
    case "$group" in
        files) packages=(ark 7zip unrar kio-extras kio-fuse smbclient baloo filelight) ;;
        media) packages=(gwenview okular mpv zenity python-pillow ffmpegthumbs kdegraphics-thumbnailers) ;;
        office) packages=(libreoffice-fresh noto-fonts-emoji)
            if grep -Fxq libreoffice-still <<<"$installed"; then packages[0]=libreoffice-still; fi ;;
        desktop) packages=(kate kcalc spectacle plasma-systemmonitor xdg-utils xdg-desktop-portal-kde) ;;
        backup) packages=(kup bup rsync) ;;
        games) packages=(gamemode lib32-gamemode) ;;
        devices) packages=(powerdevil plasma-nm plasma-pa bluedevil bluez bluez-utils kdeconnect fwupd dosfstools exfatprogs ntfs-3g) ;;
        print) packages=(cups print-manager skanpage sane) ;;
    esac
    need=()
    for pkg in "${packages[@]}"; do
        if ! grep -Fxq "$pkg" <<<"$installed"; then need+=("$pkg"); fi
    done
    printf '%-10s ' "$group"
    if [ "${#need[@]}" -eq 0 ]; then
        echo "$(t 'Installed' 'Kurulu')"
    else
        echo "$(t 'Missing' 'Eksik')  ${need[*]}"
        missing+=("${need[@]}")
    fi
done

if [ "$mode" = install ]; then
    [ "${#missing[@]}" -gt 0 ] || exit 0
    echo "$(t 'Full Arch update and selected packages. Review the transaction before confirming.' 'Tam Arch güncellemesi ve seçilen paketler. Onaylamadan önce işlem listesini incele.')"
    exec sudo pacman -Syu --needed -- "${missing[@]}"
fi

echo
echo "$(t 'Content indexing' 'İçerik dizini')  $(kreadconfig6 --file baloofilerc --group 'Basic Settings' --key Indexing-Enabled --default true)"
if [ ! -s "${XDG_CONFIG_HOME:-$HOME/.config}/kuprc" ]; then
    echo "$(t 'No Kup configuration found. Choose a backup destination in System Settings.' 'Kup yapılandırması bulunamadı. Sistem Ayarları’ndan yedek hedefi seç.')"
fi
echo "$(t 'Default applications' 'Varsayılan uygulamalar')"
for mime in inode/directory application/zip text/plain image/jpeg application/pdf video/mp4 audio/mpeg x-scheme-handler/https application/vnd.openxmlformats-officedocument.wordprocessingml.document; do
    app=$(timeout 3 xdg-mime query default "$mime" 2>/dev/null || true)
    if [ "$mime" = inode/directory ] && [ "$app" = linux-explorer.desktop ] && ! command -v explorer >/dev/null; then
        app=
    fi
    printf '%-25s %s\n' "${mime/application\/vnd.openxmlformats-officedocument.wordprocessingml.document/DOCX}" "${app:-$(t 'Unresolved' 'Bulunamadı')}"
done
echo
echo "$(t 'Free space' 'Boş alan')"
df -h --output=target,avail / "$HOME" | awk 'NR>1 && !seen[$0]++'
if ! w7n_is_wsl; then
    for unit in NetworkManager bluetooth cups; do
        printf '%-20s %s\n' "$unit" "$(systemctl is-active "$unit" 2>/dev/null || true)"
    done
fi
if [ "${#missing[@]}" -gt 0 ]; then
    echo "$(t 'Install selected groups, e.g.' 'Seçilen grupları kurmak için örnek')  win7nux daily install files media desktop"
fi
