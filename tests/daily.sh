#!/usr/bin/env bash
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export PATH="$work:$PATH" LC_ALL=C.UTF-8 WSL_DISTRO_NAME=fixture
export calls=$work/calls
cat > "$work/pacman" <<'SH'
#!/bin/bash
[[ "$*" == -Qq ]] || exit 1
printf '%s\n' libreoffice-still kate kcalc spectacle plasma-systemmonitor xdg-utils xdg-desktop-portal-kde
SH
cat > "$work/sudo" <<'SH'
#!/bin/bash
echo "$*" >> "$calls"
SH
printf '#!/bin/bash\necho sample.desktop\n' > "$work/xdg-mime"
chmod +x "$work"/{sudo,pacman,xdg-mime}
run_daily() { bash "$repo/lib/daily.sh" "$@"; }
run_daily > "$work/report"
grep -q 'office .*Missing  noto-fonts-emoji' "$work/report"
grep -q 'desktop .*Installed' "$work/report"
! grep -q '^devices' "$work/report"
run_daily install desktop
for invalid in devices print unknown --noconfirm 'desktop backup'; do
    if run_daily install "$invalid" 2>/dev/null; then exit 1; fi
done
test ! -e "$calls"
run_daily install office
test "$(cat "$calls")" = 'pacman -Syu --needed -- noto-fonts-emoji'
