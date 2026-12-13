#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export XDG_CACHE_HOME=$work/cache
export XDG_CONFIG_HOME=$work/config
export XDG_STATE_HOME=$work/state
unset DBUS_SESSION_BUS_ADDRESS

for script in install.sh uninstall.sh bin/win7nux lib/*.sh tests/*.sh; do bash -n "$script"; done
bash tests/maintenance.sh
bash tests/daily.sh
bash tests/mpv.sh
bash tests/game.sh
bash tests/dikte.sh
python3 components/run7/tests/local-tools.py

cmake -S components/run7 -B "$work/run7" -G Ninja -DRUN7_TESTS=ON \
    -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_SYSCONFDIR=/etc
cmake --build "$work/run7" --parallel 4
ctest --test-dir "$work/run7" --output-on-failure
dbus-run-session -- "$work/run7/tools-test" --runner-test
DESTDIR="$work/stage" cmake --install "$work/run7"
"$work/stage/usr/local/bin/run7" --version
test -f "$work/stage/etc/xdg/autostart/run7.desktop"
python3 components/run7/tests/browser-host.py "$work/stage/usr/local/bin/run7" \
    "$work/stage/usr/local/share/run7/browser/run7-browser.xpi"

cmake -S components/control-center -B "$work/center" -G Ninja -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build "$work/center" --parallel 2
DESTDIR="$work/stage" cmake --install "$work/center"
QT_QPA_PLATFORM=offscreen "$work/stage/usr/local/bin/win7nux-center" --check
test -f "$work/stage/usr/local/share/applications/win7nux-center.desktop"

dbus-run-session -- python3 -B tests/local-media.py
QT_QPA_PLATFORM=offscreen "$(pkg-config --variable=bindir Qt6Core)/qmltestrunner" -input tests/tst_CoverImage.qml
read -r -a qt <<<"$(pkg-config --cflags --libs Qt6Qml)"
c++ -std=c++17 -fPIC tests/widgets.cpp -o "$work/widget-tests" "${qt[@]}"
"$work/widget-tests" config/gadgets/org.win7nux.gadget.mediaplayer/contents/ui
printf '%s\n' 'QV4 Start menu, volume and gadget checks passed.'
