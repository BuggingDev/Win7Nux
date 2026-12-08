#!/usr/bin/env bash
# Win7Nux pacman PreTransaction guard.
#
# Pauses an upgrade that moves KDE Plasma to a new major.minor version
# (6.8 -> 6.9) before AeroThemePlasma has a branch for it: installing it would
# leave the Windows 7 session broken until upstream catches up. Bugfix updates
# (6.8.4 -> 6.8.5) always pass; the rebuild hook handles them.
#
# Never blocks on its own errors (no network, odd versions). One-time override:
#   sudo win7nux allow-plasma-upgrade
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"

[ -e "$W7N_STATE/allow-plasma-upgrade" ] && exit 0

cur=$(plasma_mm)
new_ver=${W7N_TEST_TARGET_VERSION:-$(pacman -Si plasma-workspace 2>/dev/null | awk -F': *' '/^Version/ {print $2; exit}')}
[ -n "$cur" ] && [ -n "$new_ver" ] || exit 0
new=$(mm_of "$new_ver")
[ "$new" = "$cur" ] && exit 0
# Only guard upgrades, never downgrades.
[ "$(printf '%s\n%s\n' "$cur" "$new" | sort -V | tail -n1)" = "$new" ] || exit 0

out=$(timeout 25 git ls-remote --heads "$ATP_TOP_URL" "refs/heads/Plasma/$new" 2>/dev/null) || exit 0
[ -n "$out" ] && exit 0

cat >&2 <<EOF

$(t "==> Win7Nux: KDE Plasma $new upgrade paused" "==> Win7Nux: KDE Plasma $new güncellemesi bekletildi")

$(t "    AeroThemePlasma does not support Plasma $new yet. Installing it now would
    break your Windows 7 look, so this update was stopped before anything changed.
    Support usually arrives within days; after that this update installs normally." \
"    AeroThemePlasma henüz Plasma $new desteklemiyor. Şimdi kurulsaydı Windows 7
    görünümün bozulurdu; bu yüzden güncelleme hiçbir şey değişmeden durduruldu.
    Destek genelde birkaç gün içinde gelir; sonra bu güncelleme normal kurulur.")

$(t "    To update anyway (the Windows 7 look may break until support arrives):" \
"    Yine de güncellemek için (destek gelene kadar Windows 7 görünümü bozulabilir):")
        sudo win7nux allow-plasma-upgrade

EOF
# Graphical updaters often hide hook output: tell the desktop as well.
notify_users "$(t "Plasma $new update paused" "Plasma $new güncellemesi bekletildi")" \
    "$(t "AeroThemePlasma does not support Plasma $new yet, so the system update was stopped to keep the Windows 7 look (pacman updates everything together). It goes through once support arrives, usually within days. To update now: sudo win7nux allow-plasma-upgrade" \
        "AeroThemePlasma henüz Plasma $new desteklemiyor; Windows 7 görünümü bozulmasın diye sistem güncellemesi durduruldu (pacman her şeyi birlikte günceller). Destek gelince, genelde birkaç gün içinde, normal geçer. Hemen güncellemek için: sudo win7nux allow-plasma-upgrade")" \
    dialog-information
exit 1
