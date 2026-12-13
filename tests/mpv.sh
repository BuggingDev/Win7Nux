#!/usr/bin/env bash
# Isolate the activation link and simulate a separate user configuration.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export XDG_CONFIG_HOME=$work/config
mkdir -p "$work/config/mpv/scripts"
cp "$repo/lib/common.sh" "$repo/lib/recovery.sh" "$work/"
echo 'W7N_PREFIX=$XDG_CONFIG_HOME/..' >> "$work/common.sh"
ln -s "$repo/config/mpv/win7nux.lua" "$work/config/mpv/win7nux.lua"
sed 's|^\. /usr/local/lib/win7nux/common.sh|. "$XDG_CONFIG_HOME/../common.sh"|' "$repo/bin/win7nux" > "$work/cli"
# The CLI only manages regular users’ settings.
if [ "$(id -u)" = 0 ]; then exit 0; fi
run_theme() { bash "$work/cli" mpv "$@"; }
link=$work/config/mpv/scripts/win7nux.lua
echo 'volume=37' >"$work/config/mpv/mpv.conf"
test "$(run_theme status)" = off
test "$(run_theme on)" = on
test "$(run_theme on)" = on
cmp "$link" "$repo/config/mpv/win7nux.lua"
test "$(run_theme off)" = off
test ! -L "$link"
echo 'user script' >"$link"
if run_theme on 2>/dev/null; then exit 1; fi
run_theme off >/dev/null
grep -Fxq 'user script' "$link"
grep -Fxq 'volume=37' "$work/config/mpv/mpv.conf"
if command -v luac >/dev/null; then luac -p "$repo/config/mpv/win7nux.lua"; fi
