#!/bin/bash
# Run7's Gemini tools end to end, in a Windows 7 (AeroThemePlasma) session on a
# virtual KWin output with a D-Bus of its own, against mock-gemini.py:
#   tests/session/run.sh OUT [LANG]
# OUT gets the screenshots and logs. Needs the Win7Nux test setup (KWin,
# plasmashell, spectacle, fakekey, kwin-fauxfix.so), python3, Run7 built in
# $RUN7_BUILD (default ~/.cache/run7-build/build) and Explorer in $EXPLORER.
# rm and pkexec are replaced with stand-ins that only log, so a card allowed
# by mistake harms nothing; the test works in ~/r7test, which it recreates.
# R7_SOCKET and R7_PORT pick the Wayland socket and the mock's port, for
# sessions that run beside others.
here=$(cd "$(dirname "$0")" && pwd)
OUT=${1:?usage: run.sh OUT [LANG]}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -f "$OUT"/*.png "$OUT"/*.log "$OUT"/*.out
export XDG_RUNTIME_DIR=/run/user/$(id -u)
[ -d "$XDG_RUNTIME_DIR" ] || { echo "no $XDG_RUNTIME_DIR"; exit 1; }
cd "$HOME"
exec env -i HOME="$HOME" USER="$USER" LOGNAME="$USER" PATH=/usr/local/bin:/usr/bin LANG="${2:-en_US.UTF-8}" \
    XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR" OUT="$OUT" HERE="$here" R7_SOCKET="${R7_SOCKET:-wayland-r7e2e}" R7_PORT="${R7_PORT:-8766}" \
    RUN7="${RUN7_BUILD:-$HOME/.cache/run7-build/build}/run7" EXPLORER="${EXPLORER:-/usr/local/bin/explorer}" \
    dbus-run-session -- bash "$here/inner.sh"
