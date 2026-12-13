#!/usr/bin/env bash
# Win7Nux: keep the Windows 7 taskbar from staying broken.
#
# Opening a panel applet's settings once left the panel layout scattered
# (SevenTasks back at x=0 under the Start button, the tray and clock in
# mid-panel) until plasmashell was restarted. This watcher snapshots the
# panel's layout-critical config while the layout is healthy and, when
# the layout is broken or that config was lost, restores it and restarts
# plasmashell. Applet settings are never touched: launchers, tray items
# and other [Configuration]/[General] values stay the user's; only which
# widgets the panel has, their order, and the panel's own keys are kept.
#
# Modes: watch (the loop session-addons.sh starts at login), check (one
# cycle, printing what it does), snapshot (record the current panel if
# it is healthy), status (report only).

set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"

APPLETSRC=${W7N_APPLETSRC:-$HOME/.config/plasma-$ATP_SHELL-appletsrc}
STATE_DIR=${XDG_DATA_HOME:-$HOME/.local/share}/win7nux
SNAPSHOT=$STATE_DIR/taskbar-panel.snapshot
LAST_RESTART=$STATE_DIR/taskbar-guard.last-restart
LOG=$STATE_DIR/taskbar-guard.log
LOCK=${XDG_RUNTIME_DIR:-/run/user/$UID}/win7nux-taskbar-guard.lock

export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$UID}
export DBUS_SESSION_BUS_ADDRESS=${DBUS_SESSION_BUS_ADDRESS:-unix:path=$XDG_RUNTIME_DIR/bus}

mkdir -p "$STATE_DIR" 2>/dev/null || true

log() {
    printf '%s %s\n' "$(date '+%F %T')" "$*" >>"$LOG" 2>/dev/null || true
}

# TASKBAR_OK, TASKBAR_BROKEN <detail>, NOPLASMA or UNKNOWN, from the live
# panel: the fill task manager must follow Start, and the tray, clock
# and show-desktop must sit in order after it, at the panel's right end
geometry_verdict() {
    pgrep -u "$UID" -x plasmashell >/dev/null 2>&1 || { echo NOPLASMA; return; }
    local js out
    js=$(cat <<'JS'
var result = "TASKBAR_BROKEN nopanel";
var ps = panels();
for (var pi = 0; pi < ps.length; pi++) {
    var ws = ps[pi].widgets();
    var by = {};
    for (var i = 0; i < ws.length; i++) {
        by[ws[i].type] = ws[i].geometry;
    }
    var s = by["io.gitgud.wackyideas.SevenStart"];
    var t = by["io.gitgud.wackyideas.seventasks"];
    var tray = by["io.gitgud.wackyideas.systemtray"];
    var clk = by["io.gitgud.wackyideas.digitalclocklite"];
    var sd = by["io.gitgud.wackyideas.win7showdesktop"];
    if (!s || !t || !tray || !clk || !sd) {
        result = "TASKBAR_BROKEN missing-widget";
    } else if (t.x >= s.x + s.width - 2 && tray.x >= t.x + t.width - 5
               && clk.x >= tray.x + tray.width - 2 && sd.x > clk.x) {
        result = "TASKBAR_OK";
        break;
    } else {
        result = "TASKBAR_BROKEN geo tasks=" + t.x + "+" + t.width
               + " tray=" + tray.x + " clock=" + clk.x
               + " start=" + s.x + "+" + s.width;
    }
}
print(result);
JS
)
    out=$(busctl --user --timeout=5 call org.kde.plasmashell /PlasmaShell \
        org.kde.PlasmaShell evaluateScript s "$js" 2>/dev/null || true)
    case "$out" in
        *TASKBAR_OK*) echo OK ;;
        *TASKBAR_BROKEN*) echo "BROKEN $out" ;;
        *) echo UNKNOWN ;;
    esac
}

# Panel layout-critical config in the appletsrc: snapshot, divergence
# (same|order|critical|nosnap) and restore. Hand-rolled INI on purpose:
# KConfig section names ([Containments][2][Applets][3]) must survive
# verbatim, which neither configparser's writing nor kwriteconfig gives.
panel_py() {
    python3 - "$1" "$APPLETSRC" "$SNAPSHOT" <<'PY'
import os
import re
import sys

mode, live_path, snap_path = sys.argv[1], sys.argv[2], sys.argv[3]
PANELS = {"io.gitgud.wackyideas.panel", "org.kde.plasma.panel"}
CRITICAL = {
    "contain": ["plugin", "location", "formfactor", "immutability"],
    "applet": ["plugin", "immutability"],
}


def load(path):
    secs, order = {}, []
    try:
        lines = open(path, encoding="utf-8", errors="surrogateescape").read().splitlines()
    except FileNotFoundError:
        return secs, order
    cur = None
    for line in lines:
        s = line.strip()
        if not s or s[0] in "#;":
            continue
        if s.startswith("[") and s.endswith("]"):
            cur = s
            if cur not in secs:
                secs[cur] = {}
                order.append(cur)
        elif cur is not None and "=" in line:
            key, val = line.split("=", 1)
            secs[cur][key.strip()] = val.strip()
    return secs, order


def write(path, secs, order):
    tmp = path + ".tmp-taskbar-guard"
    with open(tmp, "w", encoding="utf-8", errors="surrogateescape") as f:
        for name in order:
            if name not in secs:
                continue
            f.write("%s\n" % name)
            for key, val in secs[name].items():
                f.write("%s=%s\n" % (key, val))
            f.write("\n")
    os.replace(tmp, path)


def panel_id(secs):
    for name, keys in secs.items():
        m = re.fullmatch(r"\[Containments\]\[(\d+)\]", name)
        if m and keys.get("plugin") in PANELS:
            return m.group(1)
    return None


def scoped(secs, pid):
    """Layout-critical sections of panel pid: the containment, its
    [General] (AppletOrder) and applet core sections (also tray
    sub-applets). [Configuration] and applet [General] sections are the
    user's applet settings and never part of the snapshot."""
    prefix = "[Containments][%s]" % pid
    out = {}
    for name, keys in secs.items():
        if not name.startswith(prefix):
            continue
        rest = name[len(prefix):]
        if rest == "" or rest == "[General]":
            out[name] = dict(keys)
        elif rest.startswith("[Applets]") and "[Configuration]" not in name \
                and not name.endswith("[General]"):
            out[name] = dict(keys)
    return out


def mapped(name, src, dst):
    if src == dst:
        return name
    prefix = "[Containments][%s]" % src
    if name.startswith(prefix):
        return "[Containments][%s]" % dst + name[len(prefix):]
    return name


live, live_order = load(live_path)
snap, snap_order = load(snap_path)
snap_pid = panel_id(snap)
live_pid = panel_id(live)

if mode == "snapshot":
    if snap_pid is None and live_pid is None:
        print("nosnap-panel")
        sys.exit(1)
    pid = live_pid if live_pid is not None else snap_pid
    secs = scoped(live, pid)
    text = []
    for name in live_order:
        if name in secs:
            text.append(name)
            text += ["%s=%s" % kv for kv in secs[name].items()]
            text.append("")
    body = "\n".join(text)
    try:
        old = open(snap_path, encoding="utf-8", errors="surrogateescape").read()
    except FileNotFoundError:
        old = None
    if old != body:
        tmp = snap_path + ".tmp-taskbar-guard"
        with open(tmp, "w", encoding="utf-8", errors="surrogateescape") as f:
            f.write(body)
        os.replace(tmp, snap_path)
    print("snapshotted")
elif mode == "diverged":
    if snap_pid is None:
        print("nosnap")
        sys.exit(0)
    if live_pid is None:
        print("critical")
        sys.exit(0)
    want = scoped(snap, snap_pid)
    have = scoped(live, live_pid)
    critical = False
    for name, keys in want.items():
        lname = mapped(name, snap_pid, live_pid)
        if lname not in have:
            critical = True
            break
        kind = "contain" if re.fullmatch(r"\[Containments\]\[\d+\]", name) else "applet"
        # The containment's own keys beyond the critical set, and applet
        # popup sizes etc., are Plasma's to maintain, not checked
        for key in CRITICAL[kind]:
            if key in keys and have[lname].get(key) != keys[key]:
                critical = True
                break
        if critical:
            break
    if critical:
        print("critical")
        sys.exit(0)
    # Same widgets: a different AppletOrder alone is only a divergence
    # to act on when the geometry is broken too (the caller decides)
    sname = "[Containments][%s][General]" % snap_pid
    lname = mapped(sname, snap_pid, live_pid)
    s_ord = want.get(sname, {}).get("AppletOrder", "")
    l_ord = have.get(lname, {}).get("AppletOrder", "")
    if s_ord == l_ord:
        print("same")
    elif sorted(s_ord.split(";")) == sorted(l_ord.split(";")):
        print("order")
    else:
        print("critical")
elif mode == "restore":
    if snap_pid is None:
        print("nosnap")
        sys.exit(1)
    dest_pid = live_pid if live_pid is not None else snap_pid
    want = {}
    for name in snap_order:
        if snap_pid is not None and name in scoped(snap, snap_pid):
            want[mapped(name, snap_pid, dest_pid)] = snap[name]
    have_scoped = scoped(live, dest_pid) if live_pid is not None else {}
    new_secs, new_order = {}, []
    for name in live_order:
        if name in want:
            new_secs[name] = want.pop(name)
            new_order.append(name)
        elif name in have_scoped:
            continue  # layout-critical section the snapshot does not have
        else:
            new_secs[name] = live[name]
            new_order.append(name)
    for name in snap_order:
        mname = mapped(name, snap_pid, dest_pid)
        if mname in want:
            new_secs[mname] = want.pop(mname)
            new_order.append(mname)
    write(live_path, new_secs, new_order)
    print("restored")
PY
}

config_divergence() {
    if [ ! -s "$SNAPSHOT" ]; then
        echo nosnap
        return
    fi
    panel_py diverged 2>/dev/null || echo critical
}

snapshot_panel() {
    panel_py snapshot >/dev/null 2>&1
}

# Restart plasmashell the way session-addons.sh reload does, keeping the
# running shell's environment (its PULSE_SERVER points at WSLg's server)
SESSION_ENV=()
capture_env() {
    local pid=$1 setting
    SESSION_ENV=()
    while IFS= read -r -d '' setting; do
        case "$setting" in
            WAYLAND_DISPLAY=*|DISPLAY=*|XDG_RUNTIME_DIR=*|DBUS_SESSION_BUS_ADDRESS=*|QT_QPA_PLATFORM=*|\
            XDG_MENU_PREFIX=*|XDG_CONFIG_HOME=*|XDG_CONFIG_DIRS=*|XDG_DATA_DIRS=*|XDG_CURRENT_DESKTOP=*|XDG_SESSION_TYPE=*|\
            DESKTOP_SESSION=*|PLASMA_DEFAULT_SHELL=*|QML_DISABLE_DISTANCEFIELD=*|USE_UAC_AGENT=*|PULSE_SERVER=*)
                SESSION_ENV+=("--setenv=$setting")
                ;;
        esac
    done <"/proc/$pid/environ" 2>/dev/null || true
}

wait_plasma() {
    local what=$1 attempt
    for ((attempt = 0; attempt < 40; ++attempt)); do
        if [ "$what" = gone ]; then
            pgrep -u "$UID" -x plasmashell >/dev/null 2>&1 || return 0
        else
            busctl --user --timeout=1 status org.kde.plasmashell >/dev/null 2>&1 && return 0
        fi
        sleep 0.25
    done
    return 1
}

# Stop plasmashell (capturing its environment), optionally restore the
# panel config from the snapshot, and start it again. A cooldown keeps
# a layout that stays broken from restarting the shell every cycle.
fix_by_restart() {
    local restore=$1 pid now last
    pid=$(pgrep -u "$UID" -xo plasmashell || true)
    [ -n "$pid" ] || return 1
    if [ -f "$LAST_RESTART" ]; then
        last=$(cat "$LAST_RESTART" 2>/dev/null || echo 0)
        now=$(date +%s)
        if [ "$now" -lt $((last + 180)) ]; then
            log "taskbar fix skipped (restarted recently)"
            return 1
        fi
    fi
    capture_env "$pid"
    kquitapp6 plasmashell >/dev/null 2>&1 || kill -TERM "$pid" 2>/dev/null || true
    wait_plasma gone || kill -9 "$pid" 2>/dev/null || true
    sleep 1
    if [ "$restore" = yes ]; then
        panel_py restore >/dev/null 2>&1 || true
    fi
    systemd-run --user --quiet --collect "${SESSION_ENV[@]}" /usr/bin/plasmashell >/dev/null 2>&1 || return 1
    wait_plasma up || return 1
    date +%s >"$LAST_RESTART" 2>/dev/null || true
    return 0
}

check_cycle() {
    local manual=${1:-no} verdict div
    verdict=$(geometry_verdict)
    div=$(config_divergence)
    case "$verdict" in
        NOPLASMA)
            # No session to fix up; a manual check still repairs the
            # config file (the next login then starts healthy)
            if [ "$manual" = yes ] && [ "$div" = critical ]; then
                panel_py restore >/dev/null 2>&1 || true
                warn "$(t 'Taskbar config restored (shell not running).' 'Görev çubuğu ayarı geri yüklendi (kabuk çalışmıyor).')"
            fi
            return 0
            ;;
        UNKNOWN*)
            log "taskbar check inconclusive ($verdict), leaving alone"
            return 0
            ;;
        BROKEN*)
            warn "$(t 'Taskbar layout is broken; restoring it.' 'Görev çubuğu düzeni bozuk; geri yükleniyor.')"
            log "broken layout: $verdict (config: $div)"
            if [ "$div" = critical ] || [ "$div" = order ]; then
                fix_by_restart yes || return 0
            else
                fix_by_restart no || return 0
            fi
            if [ "$(geometry_verdict)" = OK ]; then
                snapshot_panel
                warn "$(t 'Taskbar restored.' 'Görev çubuğu geri yüklendi.')"
            else
                log "taskbar still broken after restart"
            fi
            return 0
            ;;
        OK)
            if [ "$div" = critical ]; then
                warn "$(t 'Taskbar config was lost; restoring it.' 'Görev çubuğu ayarı kaybolmuş; geri yükleniyor.')"
                fix_by_restart yes || return 0
                if [ "$(geometry_verdict)" = OK ]; then
                    snapshot_panel
                fi
            else
                # Healthy: refresh the snapshot (also absorbs a layout
                # change the user made on purpose while the panel works)
                snapshot_panel
            fi
            return 0
            ;;
    esac
}

mode=${1:-check}
case "$mode" in
    watch)
        exec 9>"$LOCK"
        flock -n 9 || exit 0
        sleep 15
        while true; do
            check_cycle no
            sleep 120
        done
        ;;
    check)
        check_cycle yes
        ;;
    snapshot)
        if [ "$(geometry_verdict)" != OK ]; then
            warn "$(t 'Taskbar is not healthy; not snapshotting it.' 'Görev çubuğu sağlıklı değil; anlık görüntü alınmıyor.')"
            exit 1
        fi
        snapshot_panel || die "$(t 'Snapshotting the taskbar failed.' 'Görev çubuğu anlık görüntüsü alınamadı.')"
        info "$(t 'Taskbar snapshot saved.' 'Görev çubuğu anlık görüntüsü kaydedildi.')"
        ;;
    status)
        echo "geometry: $(geometry_verdict)"
        echo "config:   $(config_divergence)"
        if [ -s "$SNAPSHOT" ]; then
            echo "snapshot: $SNAPSHOT ($(stat -c %y "$SNAPSHOT" 2>/dev/null))"
        else
            echo "snapshot: none yet"
        fi
        ;;
    *)
        die "usage: $0 watch|check|snapshot|status"
        ;;
esac
