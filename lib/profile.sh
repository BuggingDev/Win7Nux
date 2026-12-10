#!/usr/bin/env bash
# Switch the services managed by the Win7Nux desktop profiles.
set -euo pipefail

HERE=$(dirname "$(readlink -f "$0")")
. "$HERE/common.sh"

cfg=${XDG_CONFIG_HOME:-$HOME/.config}
state=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux
mask=$'[Desktop Entry]\nHidden=true\nX-Win7Nux-Profile=light'
choice=${1:-status}
case "$choice" in
    status) cat "$state/profile" 2>/dev/null || printf '%s\n' "$(t 'System defaults' 'Sistem varsayılanları')"; exit 0 ;;
    daily|light) ;;
    *) die "usage: win7nux profile [daily|light]" ;;
esac
[ "$(id -u)" -ne 0 ] || die "$(t 'Run this as your desktop user.' 'Bunu masaüstü kullanıcınla çalıştır.')"

mkdir -p "$cfg/autostart" "$state"
enabled=true
[ "$choice" = light ] && enabled=false

kwriteconfig6 --file "$cfg/baloofilerc" --group 'Basic Settings' --key Indexing-Enabled "$enabled"
if [ "$choice" = daily ]; then
    kwriteconfig6 --file "$cfg/baloofilerc" --group 'General' --key 'only basic indexing' false
fi
kwriteconfig6 --file "$cfg/krunnerrc" --group Plugins --key baloosearchEnabled "$enabled"

for entry in baloo_file.desktop org.kde.discover.notifier.desktop; do
    local_entry=$cfg/autostart/$entry
    if [ "$choice" = daily ]; then
        if [ "$(cat "$local_entry" 2>/dev/null || true)" = "$mask" ]; then
            rm -f -- "$local_entry"
        elif [ -d "$state/backup-original" ] &&
             [ "$(cat "$local_entry" 2>/dev/null || true)" = $'[Desktop Entry]\nHidden=true' ]; then
            # Migrate overrides written by Win7Nux before profiles existed.
            original=$state/backup-original/config/autostart/$entry
            if [ -f "$original" ]; then
                cp -a -- "$original" "$local_entry"
            elif grep -Fxq "autostart/$entry" "$state/backup-original/absent.txt"; then
                rm -f -- "$local_entry"
            fi
        fi
    elif [ -f "/etc/xdg/autostart/$entry" ] && [ ! -e "$local_entry" ] && [ ! -L "$local_entry" ]; then
        printf '%s\n' "$mask" >"$local_entry"
    fi
done

printf '%s\n' "$choice" >"$state/profile"
if command -v balooctl6 >/dev/null 2>&1 && [ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
    if [ "$choice" = daily ]; then
        balooctl6 enable >/dev/null 2>&1 || true
    else
        balooctl6 disable >/dev/null 2>&1 || true
    fi
fi
msg "$(t 'Profile saved. Startup changes apply at the next login.' 'Profil kaydedildi. Başlangıç değişiklikleri sonraki girişte uygulanır.')"
