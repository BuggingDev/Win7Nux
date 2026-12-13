#!/usr/bin/env bash
# Exercise lib/game.sh against a fake sysfs and recording mocks, the way
# tests/daily.sh fakes pacman and sudo.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export PATH="$work:$PATH" LC_ALL=C.UTF-8
sysfs=$work/sysfs
export HOME=$work/home XDG_STATE_HOME=$work/state USER=tester SUDO_USER=tester WIN7NUX_GAME_SYSFS=$sysfs
export calls=$work/calls
mkdir -p "$work/home" "$sysfs/policy0" "$sysfs/policy1" "$work/state"
printf 'schedutil\n' > "$sysfs/policy0/scaling_governor"
printf 'powersave\n' > "$sysfs/policy1/scaling_governor"
printf 'balance_power\n' > "$sysfs/policy0/energy_performance_preference"

cat > "$work/sudo" <<'SH'
#!/bin/bash
if [ "$1" = -n ]; then shift; fi
echo "sudo $*" >> "$calls"
exec "$@"
SH
cat > "$work/sysctl" <<'SH'
#!/bin/bash
echo "sysctl $*" >> "$calls"
case "$*" in
    '-n vm.swappiness') echo 60 ;;
    '-n vm.max_map_count') echo 1048576 ;;
    '-w vm.swappiness='*) ;;
    '-p '*) ;;
    *) echo "unknown sysctl mock: $*" >&2; exit 1 ;;
esac
SH
cat > "$work/systemctl" <<'SH'
#!/bin/bash
echo "systemctl $*" >> "$calls"
if [ "$1" = is-active ]; then echo active; fi
SH
cat > "$work/powerprofilesctl" <<'SH'
#!/bin/bash
echo "powerprofilesctl $*" >> "$calls"
if [ "$1" = get ]; then echo balanced; fi
SH
cat > "$work/gamemoded" <<'SH'
#!/bin/bash
echo "gamemode tests passed"
SH
cat > "$work/pacman" <<'SH'
#!/bin/bash
echo "pacman $*" >> "$calls"
SH
cat > "$work/usermod" <<'SH'
#!/bin/bash
echo "usermod $*" >> "$calls"
SH
cat > "$work/install" <<'SH'
#!/bin/bash
echo "install $*" >> "$calls"
SH
chmod +x "$work"/{sudo,sysctl,systemctl,powerprofilesctl,gamemoded,pacman,usermod,install}

run_game() { bash "$repo/lib/game.sh" "$@"; }
saved="$XDG_STATE_HOME/win7nux/game-mode.saved"

# --- status against the fixture sysfs ---
status_out=$(run_game status)
grep -q 'schedutil' <<<"$status_out"
grep -q '1048576' <<<"$status_out"
grep -q 'tests pass' <<<"$status_out"

# --- on/off through power-profiles-daemon when it is there ---
run_game on >/dev/null
test -e "$saved"
grep -q '^ppd=balanced$' "$saved"
grep -qx 'powerprofilesctl set performance' "$calls"
run_game off >/dev/null
test ! -e "$saved"
grep -qx 'powerprofilesctl set balanced' "$calls"

# --- on/off writes sysfs directly when there is no daemon ---
mv "$work/powerprofilesctl" "$work/powerprofilesctl.off"
run_game on >/dev/null
test "$(cat "$sysfs/policy0/scaling_governor")" = performance
test "$(cat "$sysfs/policy1/scaling_governor")" = performance
test "$(cat "$sysfs/policy0/energy_performance_preference")" = performance
grep -qx 'sysctl -w vm.swappiness=10' "$calls"
grep -qx 'systemctl stop ananicy-cpp' "$calls"
run_game on >/dev/null
run_game off >/dev/null
test ! -e "$saved"
test "$(cat "$sysfs/policy0/scaling_governor")" = schedutil
test "$(cat "$sysfs/policy1/scaling_governor")" = powersave
test "$(cat "$sysfs/policy0/energy_performance_preference")" = balance_power
grep -qx 'sysctl -w vm.swappiness=60' "$calls"
grep -qx 'systemctl start ananicy-cpp' "$calls"

# --- install records the packages, the group and the /etc files ---
run_game install >"$work/install.out"
grep -q 'pacman -S --needed --noconfirm gamemode lib32-gamemode' "$calls"
! grep -q 'mangohud' "$calls"
grep -q 'usermod -aG gamemode tester' "$calls"
grep -q '99-win7nux-game.conf' "$calls"
# A machine that already has /etc/gamemode.ini keeps it instead of installing ours
grep -qE 'gamemode.ini|already exists' "$calls" "$work/install.out"

# --- the watcher finds a fake Proton game by its environment ---
cc -O2 -o "$work/win7nux-gamedetect" "$repo/components/game-watch/main.c" \
    $(pkg-config --cflags --libs gio-unix-2.0)
cp "$(command -v sleep)" "$work/fakegame.exe"
STEAM_COMPAT_DATA_PATH=$work/compatdata/123 "$work/fakegame.exe" 10 &
fake=$!
out=$("$work/win7nux-gamedetect" --once --dry-run)
kill $fake 2>/dev/null || true
grep -q "pid=$fake" <<<"$out"
echo "Game mode on/off/install checks passed."
