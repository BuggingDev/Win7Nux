#!/usr/bin/env bash
# Prepare a stock Plasma login for an upgrade without delaying the transaction.
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
. "$HERE/common.sh"
. "$HERE/recovery.sh"

cur=$(plasma_mm)
new_ver=${W7N_TEST_TARGET_VERSION:-$(pacman -Si plasma-workspace 2>/dev/null | awk -F': *' '/^Version/ {print $2; exit}')}
[ -n "$cur" ] && [ -n "$new_ver" ] || exit 0
new=$(mm_of "$new_ver")
[ -n "$new" ] && [ "$new" != "$cur" ] || exit 0

w7n_session_fallback on || warn "$(t 'Check the Plasma session on the login screen.' 'Giriş ekranında Plasma oturumunu kontrol et.')"
warn "$(t "Plasma $new: a compatible Aero build is pending. The system update will continue." \
    "Plasma $new: uyumlu Aero derlemesi bekleniyor. Sistem güncellemesi devam edecek.")"
exit 0
