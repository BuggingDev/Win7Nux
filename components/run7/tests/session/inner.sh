#!/bin/bash
# Inside dbus-run-session (see run.sh): Explorer shows ~/r7test with
# notes.txt selected; Run7, against mock-gemini.py, extracts, deletes, and
# shows its yellow, red and administrator cards.
set -u
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KDE_SESSION_VERSION=6
export DESKTOP_SESSION=plasma XDG_MENU_PREFIX=plasma- QT_QPA_PLATFORM=wayland
export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 QT_FORCE_STDERR_LOGGING=1
SOCK=${R7_SOCKET:-wayland-r7e2e}
T=$HOME/r7test
PORT=${R7_PORT:-8766}

# Other sessions of this user may run beside this one: nothing is stopped by
# name. A socket left by a session that ended is removed; a live one stops the test
if ss -xl 2>/dev/null | grep -q "$XDG_RUNTIME_DIR/$SOCK "; then
    echo "$SOCK is in use: set R7_SOCKET to another name"
    exit 1
fi
rm -f "$XDG_RUNTIME_DIR/$SOCK" "$XDG_RUNTIME_DIR/$SOCK.lock"

# The folder the user is in
rm -rf "$T"; mkdir -p "$T/pack" "$T/build"
echo notes >"$T/notes.txt"; echo a >"$T/pack/a.txt"; echo b >"$T/pack/b.txt"; echo o >"$T/build/out.o"
(cd "$T" && bsdtar -a -cf pack.zip pack && rm -rf pack)
rm -rf "$HOME/.local/share/Trash/files/notes.txt" "$HOME/.local/share/Trash/info/notes.txt.trashinfo"

LD_PRELOAD=/usr/local/lib/kwin-fauxfix.so kwin_wayland --virtual --width 1920 --height 1080 \
    --socket "$SOCK" --xwayland >"$OUT/kwin.log" 2>&1 &
KWIN=$!
for _ in $(seq 1 100); do [ -S "$XDG_RUNTIME_DIR/$SOCK" ] && break; sleep 0.1; done
[ -S "$XDG_RUNTIME_DIR/$SOCK" ] || { echo "kwin did not start"; tail "$OUT/kwin.log"; exit 1; }
export WAYLAND_DISPLAY=$SOCK
export XDG_CONFIG_DIRS="$HOME/.config/kdedefaults:/etc/xdg/aerothemeplasma:/etc/xdg"
export PLASMA_DEFAULT_SHELL=io.gitgud.wackyideas.desktop QML_DISABLE_DISTANCEFIELD=1
export XDG_DATA_DIRS=/usr/local/share:/usr/share
/usr/lib/kactivitymanagerd >"$OUT/kamd.log" 2>&1 &
kded6 >"$OUT/kded.log" 2>&1 &
sleep 2
plasmashell >"$OUT/plasmashell.log" 2>&1 &
sleep 15

cshot() { spectacle -b -n -f -o "$OUT/$1.png" >/dev/null 2>&1; sleep 0.5; }
key()   { fakekey "$@"; sleep "${WAIT:-0.8}"; }
declare -A CODE=([a]=30 [b]=48 [c]=46 [d]=32 [e]=18 [f]=33 [g]=34 [h]=35 [i]=23 [j]=36 [k]=37 [l]=38 [m]=50
                 [n]=49 [o]=24 [p]=25 [q]=16 [r]=19 [s]=31 [t]=20 [u]=22 [v]=47 [w]=17 [x]=45 [y]=21 [z]=44
                 [-]=12 [ ]=57)
typeword() { local w=$1 i c; for ((i = 0; i < ${#w}; i++)); do c=${CODE[${w:i:1}]}; fakekey "d$c" "u$c"; sleep 0.04; done; }
altspace() { key d56 d57 u57 u56; }
ask() { typeword "$1"; key d28 u28; sleep "${2:-2.5}"; }
there() { [ -e "$1" ] && echo "yes" || echo "no"; }

# The mock Gemini, and Run7 with a settings file of its own
python3 "$HERE/mock-gemini.py" $PORT "$OUT/mock.log" >"$OUT/mock.out" 2>&1 &
MOCK=$!
# rm and pkexec that only log: a card allowed by mistake harms nothing
FAKE=$HOME/.cache/r7e2e-bin
rm -rf "$FAKE"; mkdir -p "$FAKE"
printf '#!/bin/sh\necho "rm $*" >>"%s/fake.log"\nexit 1\n' "$OUT" >"$FAKE/rm"
printf '#!/bin/sh\necho "pkexec $*" >>"%s/fake.log"\nexit 126\n' "$OUT" >"$FAKE/pkexec"
chmod +x "$FAKE/rm" "$FAKE/pkexec"
CFG=$HOME/.cache/r7e2e-config
rm -rf "$CFG"; mkdir -p "$CFG/run7"
printf '[Gemini]\nApiKey=test-key\nEndpoint=http://127.0.0.1:%s/v1beta/\n' $PORT >"$CFG/run7/run7.conf"
PATH=$FAKE:$PATH XDG_CONFIG_HOME=$CFG G_MESSAGES_DEBUG=run7 "$RUN7" --background >"$OUT/run7.log" 2>&1 &
R7=$!

"$EXPLORER" --select "$T/notes.txt" >"$OUT/explorer.log" 2>&1 &
EX=$!
sleep 5
cshot e01-explorer
echo "--- ActiveFolder, Explorer focused"
gdbus call --session --dest io.github.actuallyaridan.LinuxExplorer --object-path /io/github/actuallyaridan/LinuxExplorer \
    --method io.github.actuallyaridan.LinuxExplorer.ActiveFolder 2>&1

altspace
key d15 u15; sleep 1; cshot e02-ai
ask "unzip it" 3; cshot e03-unzip
echo "extracted pack/a.txt: $(there "$T/pack/a.txt"); leftover: $(ls -A "$T" | grep -c run7-extract)"
ask "delete"; cshot e04-delete-card
key d28 u28; sleep 2; cshot e05-deleted
echo "notes.txt gone: $([ -e "$T/notes.txt" ] && echo no || echo yes); in Trash: $(there "$HOME/.local/share/Trash/files/notes.txt")"
ask "wipe"; cshot e06-red-card
key d15 u15; sleep 0.5; cshot e07-red-tab
key d1 u1; sleep 1.5; cshot e08-cancelled
echo "build kept after cancel: $(there "$T/build/out.o")"
ask "admin"; cshot e09-admin-card
key d1 u1; sleep 1
ask "safe"; cshot e10-safe
ask "root"; cshot e11-root-card
key d28 u28; sleep 1.5; cshot e12-root-enter
key d1 u1; sleep 0.5

echo "--- fake rm/pkexec calls (none expected)"; cat "$OUT/fake.log" 2>/dev/null || echo none
echo "--- what Gemini was told about the folder"
python3 - "$OUT/mock.log" <<'EOF'
import json, sys
for line in open(sys.argv[1]):
    entry = json.loads(line)
    body = entry.get('body')
    if not body:
        continue
    text = ''.join(p.get('text', '') for p in body.get('systemInstruction', {}).get('parts', []))
    for sentence in text.split('\n'):
        if 'Explorer' in sentence or 'caveman' in sentence:
            print(sentence[:400])
    break
EOF
echo "--- run7 log"; grep -v -E '^\s*$' "$OUT/run7.log" | grep -v -i 'icon' | tail -25
kill $R7 $MOCK $EX 2>/dev/null
kill $KWIN 2>/dev/null
