#!/usr/bin/env bash
# Win7Nux: fetch, build and install AeroThemePlasma. Runs as root.
#
#   build-atp.sh --install   first installation (called by install.sh)
#   build-atp.sh --hook      pacman hook after KDE/Qt package upgrades
#   build-atp.sh --heal      systemd timer: retry a pending or failed rebuild
#   build-atp.sh --force     rebuild everything from the latest upstream sources
#   build-atp.sh --sync      reinstall the last good build without compiling
#
# Each component is compiled into its own staging directory, then copied to /
# with rsync. rsync replaces a file by renaming a new copy over it, so running
# KWin or plasmashell processes keep the old library mapped instead of crashing
# on a half-written one. Staging also lets the pacman hook restore the files a
# libplasma upgrade overwrites without compiling anything.
set -Euo pipefail
umask 022

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"

MODE=${1:---install}
case "$MODE" in
    --install|--hook|--heal|--force|--sync) ;;
    *) die "usage: $0 --install|--hook|--heal|--force|--sync" ;;
esac
[ "$(id -u)" -eq 0 ] || die "$(t 'must run as root' 'root olarak çalışmalı')"

SRC=$W7N_STATE/src
BLD=$W7N_STATE/build
STG=$W7N_STATE/stage
ST=$W7N_STATE/state
mkdir -p "$SRC" "$BLD" "$STG" "$ST" "$W7N_LOG_DIR"
LOG=$W7N_LOG_DIR/build.log

if [ "$MODE" = --heal ]; then
    [ -e "$ST/needs-rebuild" ] || exit 0
    [ -e /var/lib/pacman/db.lck ] && exit 0   # pacman is running; its hook does the work
fi

exec 9>"$W7N_STATE/build.lock"
flock -w 3600 9 || die "$(t 'another Win7Nux build is still running' 'başka bir Win7Nux derlemesi hâlâ sürüyor')"

[ -f "$LOG" ] && mv -f "$LOG" "$LOG.1"
log() { printf '[%s] %s\n' "$(date '+%F %T')" "$*" >>"$LOG"; }
run() { log "+ $*"; "$@" >>"$LOG" 2>&1; }
log "mode $MODE"

# ---------------------------------------------------------------- branch
MM=$(plasma_mm)
[ -n "$MM" ] || die "$(t 'KDE Plasma (plasma-workspace) is not installed' 'KDE Plasma (plasma-workspace) kurulu değil')"
WANT="Plasma/$MM"
NET=0
REMOTE_BRANCHES=""
if [ "$MODE" != --sync ]; then
    for try in 1 2 3; do   # gitgud.io has short hiccups now and then
        if REMOTE_BRANCHES=$(timeout 30 git ls-remote --heads "$ATP_TOP_URL" 'refs/heads/Plasma/*' 2>>"$LOG" |
            sed 's#.*refs/heads/##' | sort -V); then
            NET=1
            break
        fi
        [ "$try" -lt 3 ] && sleep 10
    done
fi

if [ "$NET" = 1 ] && grep -Fqx "$WANT" <<<"$REMOTE_BRANCHES"; then
    BRANCH=$WANT
elif [ "$NET" = 1 ] && [ -n "$REMOTE_BRANCHES" ]; then
    # No branch for this Plasma yet: newest older branch, else the newest one.
    BRANCH=$({ printf '%s\n' "$REMOTE_BRANCHES"; echo "$WANT"; } | sort -uV | grep -Fx -B1 "$WANT" | head -n1)
    [ "$BRANCH" = "$WANT" ] && BRANCH=$(printf '%s\n' "$REMOTE_BRANCHES" | tail -n1)
else
    BRANCH=$(cat "$ST/branch" 2>/dev/null || true)
    [ -n "$BRANCH" ] || BRANCH=$WANT
fi
SUPPORTED=0
[ "$BRANCH" = "$WANT" ] && SUPPORTED=1
log "plasma $MM, branch $BRANCH, supported $SUPPORTED, network $NET"

FP="$BRANCH $(pacman -Q "${W7N_ABI_PKGS[@]}" 2>/dev/null | tr '\n' ' ')"
OLD_FP=$(cat "$ST/fingerprint" 2>/dev/null || true)

# The hook only needs new upstream sources when KDE/Qt actually changed.
FETCH=1
[ "$MODE" = --hook ] && [ "$FP" = "$OLD_FP" ] && FETCH=0

cpus=$(nproc 2>/dev/null || echo 2)
mem_gb=$(awk '/MemAvailable/ {print int($2 / 1048576)}' /proc/meminfo 2>/dev/null || echo 2)
JOBS=$((mem_gb * 3 / 4))
[ "$JOBS" -gt "$cpus" ] && JOBS=$cpus
[ "$JOBS" -lt 1 ] && JOBS=1

LAUNCHER=()
if command -v ccache >/dev/null 2>&1; then
    export CCACHE_DIR=$W7N_STATE/ccache CCACHE_MAXSIZE=3G CCACHE_COMPILERCHECK=content
    LAUNCHER=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

# ---------------------------------------------------------------- helpers
fetch_src() { # name url
    local dir=$SRC/$1 try
    if [ ! -d "$dir/.git" ]; then
        [ "$NET" = 1 ] || { log "$1: no sources and no network"; return 1; }
        for try in 1 2 3; do
            rm -rf "$dir"
            run timeout 1800 git clone --filter=blob:none --no-checkout "$2" "$dir" && return 0
            [ "$try" -lt 3 ] && sleep 10
        done
        rm -rf "$dir"
        return 1
    elif [ "$FETCH" = 1 ] && [ "$NET" = 1 ]; then
        for try in 1 2 3; do
            run timeout 900 git -C "$dir" fetch --prune origin && return 0
            [ "$try" -lt 3 ] && sleep 10
        done
        log "$1: fetch failed, using local sources"
    fi
    return 0
}

target_commit() { # name branch-mode
    local dir=$SRC/$1 ref=refs/remotes/origin/HEAD
    if [ "$2" = b ] && git -C "$dir" rev-parse -q --verify "refs/remotes/origin/$BRANCH^{commit}" >/dev/null; then
        ref=refs/remotes/origin/$BRANCH
    fi
    git -C "$dir" rev-parse -q --verify "$ref^{commit}"
}

# TuxManager7 (qmake): the Windows 7 Task Manager, installed as taskmgr with
# its menu entry and the Ctrl+Shift+Esc shortcut (kglobalaccel reads the
# X-KDE-Shortcuts of the desktop files linked in kglobalaccel/)
build_taskmgr() { # name commit
    local name=$1 dir=$SRC/$1 bdir=$BLD/$1 dest=$STG/$1.new cxx=()
    command -v ccache >/dev/null 2>&1 && cxx=("QMAKE_CXX=ccache g++")
    run git -C "$dir" checkout -q --force --detach "$2" || return 1
    run git -C "$dir" clean -qfdx
    rm -rf "$bdir"
    mkdir -p "$bdir"
    (cd "$bdir" && run qmake6 "$dir/src/TuxManager.pro" CONFIG+=release "${cxx[@]}") || return 1
    run make -C "$bdir" -j"$JOBS" || return 1
    rm -rf "$dest"
    run install -D -m 755 "$bdir/taskmgr" "$dest/usr/local/bin/taskmgr" || return 1
    run install -D -m 644 "$W7N_PREFIX/config/taskmgr.desktop" "$dest/usr/local/share/applications/taskmgr.desktop" || return 1
    mkdir -p "$dest/usr/local/share/kglobalaccel"
    ln -s /usr/local/share/applications/taskmgr.desktop "$dest/usr/local/share/kglobalaccel/taskmgr.desktop"
}

build_commit() { # name commit "extra cmake options" clean(0|1)
    local name=$1 commit=$2 extra=$3 dir=$SRC/$1 bdir=$BLD/$1
    if [ "$extra" = qmake ]; then
        build_taskmgr "$name" "$commit"
        return
    fi
    run git -C "$dir" checkout -q --force --detach "$commit" || return 1
    run git -C "$dir" clean -qfdx
    [ "$4" = 1 ] && rm -rf "$bdir"
    # shellcheck disable=SC2086  # $extra holds whole cmake options
    run cmake -S "$dir" -B "$bdir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_TESTING=OFF "${LAUNCHER[@]}" $extra || return 1
    run cmake --build "$bdir" --parallel "$JOBS" || return 1
    rm -rf "$STG/$name.new"
    run env DESTDIR="$STG/$name.new" cmake --install "$bdir"
}

# Small fixes on top of upstream, applied to the staged files (idempotent):
#  - SevenStart declares itself an application launcher, so the Windows key
#    (Plasma's "activate application launcher" shortcut) opens the Start menu
#  - its right column shows "Games", as in Windows 7 Ultimate
#  - "Task Manager" in the Start button, taskbar and Ctrl+Alt+Del menus starts
#    TuxManager7 instead of ksysguard, which Plasma 6 no longer has (Plasma's
#    System Monitor while TuxManager7 is missing)
#  - "Computer" in the Start menu opens Explorer on the Computer page instead
#    of the file manager at / (which it still does while Explorer is missing)
#  - the volume flyout lists every application with its own slider, as
#    Windows 11's does, in Windows 7's style and without microphone controls
#    (config/volume); the Volume Mixer window shows no microphone either
#  - Personalize (the desktop's settings) has a Desktop Gadgets page that
#    adds Win7Nux's gadgets and sets their size, opacity and options
#    (config/desktopcontainment)
# Applies config/<dir>/*.patch (paths below the plasmoid, -p1) to a plasmoid:
# config/sevenstart to SevenStart, config/seventasks to SevenTasks,
# config/desktopcontainment to the desktop. Every run
# patches the files as they were before the first patch (the orig dir, e.g.
# $STG/<name>.w7n-orig, keeps them in files/ and lists the ones that did not
# exist in absent; it is dropped when the component is rebuilt), so a changed
# or removed patch replaces the old one; only changed files are written.
plasmoid_patches() { # plasmoid-dir orig-dir patch-dir label
    local d=$1 o=$2 pd=$W7N_PREFIX/config/$3 label=$4 w p f
    [ -d "$d" ] || return 0
    [ -d "$o" ] || compgen -G "$pd/*.patch" >/dev/null || return 0
    mkdir -p "$o/files"
    touch "$o/absent"
    for p in "$pd"/*.patch; do
        [ -f "$p" ] || continue
        for f in $(sed -n 's|^+++ b/||p' "$p" | cut -f1); do
            if [ -f "$o/files/$f" ] || grep -qxF "$f" "$o/absent"; then
                continue
            elif [ -f "$d/$f" ]; then
                install -D -m 644 "$d/$f" "$o/files/$f"
            else
                echo "$f" >>"$o/absent"
            fi
        done
    done
    w=$(mktemp -d)
    cp -a "$o/files/." "$w/"
    for p in "$pd"/*.patch; do
        [ -f "$p" ] || continue
        if patch -d "$w" -p1 -s -f -F0 --dry-run <"$p" >>"$LOG" 2>&1; then
            patch -d "$w" -p1 -s -f -F0 --no-backup-if-mismatch <"$p" >>"$LOG" 2>&1
        else
            log "local fix: $label ${p##*/} not applied (layout changed)"
            warn "$label: ${p##*/} needs updating. See $LOG"
        fi
    done
    (cd "$w" && find . -type f -printf '%P\n') | while IFS= read -r f; do
        cmp -s "$w/$f" "$d/$f" || install -D -m 644 "$w/$f" "$d/$f"
    done
    # A file only a patch made goes when no patch makes it any more
    while IFS= read -r f; do
        [ -e "$w/$f" ] || rm -f "$d/$f"
    done <"$o/absent"
    rm -rf "$w"
}

local_fixes() { # name
    local d=$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.SevenStart f
    local tm='command -v taskmgr >/dev/null \&\& kstart taskmgr || kstart plasma-systemmonitor'
    local ex='command -v explorer >/dev/null \&\& kstart explorer || kde-open file:///'
    [ "$1" = aerothemeplasma ] && [ -d "$d" ] || return 0
    for f in "$d/contents/ui/main.qml" \
        "$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.seventasks/contents/ui/main.qml" \
        "$STG/$1/usr/share/plasma/shells/io.gitgud.wackyideas.desktop/contents/logout/Logout.qml"; do
        [ -f "$f" ] && grep -q 'kstart ksysguard' "$f" && sed -i "s#kstart ksysguard#$tm#g" "$f"
    done
    f=$d/metadata.json
    if [ -f "$f" ] && ! grep -q 'org.kde.plasma.launchermenu' "$f"; then
        sed -i '1s|^{$|{\n    "X-Plasma-Provides": [ "org.kde.plasma.launchermenu" ],|' "$f"
        grep -q 'org.kde.plasma.launchermenu' "$f" || log "local fix: SevenStart metadata.json not patched (layout changed)"
    fi
    f=$d/contents/config/main.xml
    if [ -f "$f" ] && ! grep -q '"Games":1' "$f"; then
        sed -i 's|"Music":1,|"Music":1,"Games":1,|' "$f"
        grep -q '"Games":1' "$f" || log "local fix: SevenStart main.xml not patched (layout changed)"
    fi
    # The entry opens its executableString as a URL unless executeProgram is set
    f=$d/contents/ui/SidePanelModels.qml
    if [ -f "$f" ] && ! grep -q 'kstart explorer' "$f"; then
        sed -i "/executableString: \"file:\/\/\/\.\",/,/executeProgram:/{s#\"file:///\.\",#\"$ex\",#;s#executeProgram: false#executeProgram: true#}" "$f"
        grep -q 'kstart explorer' "$f" || log "local fix: SevenStart SidePanelModels.qml not patched (layout changed)"
    fi
    if [ -f "$f" ]; then
        sed -i -E \
            -e 's@(executableString:[[:space:]]*)"(kstart )?systemsettings"@\1"win7nux-app settings control-panel"@' \
            -e 's@(executableString:[[:space:]]*)"(kstart )?systemsettings kcm_printer_manager"@\1"win7nux-app settings devices"@' "$f"
    fi
    # After the edits above, so they are part of the files the patches start from
    plasmoid_patches "$d" "$STG/$1.w7n-orig" sevenstart SevenStart
    plasmoid_patches "$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.seventasks" \
        "$STG/$1.w7n-orig-seventasks" seventasks SevenTasks
    # The old flyout stays in main.qml as a component that is never created.
    # The new one's files are copied on every run, so a Win7Nux update brings
    # them even when AeroThemePlasma is not rebuilt.
    d=$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.volume
    f=$d/contents/ui/main.qml
    if [ -f "$f" ] && [ -d "$W7N_PREFIX/config/volume" ]; then
        if ! grep -q 'Win7NuxFlyout' "$f" && grep -q '^    fullRepresentation: Item {$' "$f"; then
            sed -i 's/^    fullRepresentation: Item {$/    fullRepresentation: Win7NuxFlyout {}\n    property Component atpFullRepresentation: Item {/' "$f"
        fi
        if grep -q 'Win7NuxFlyout' "$f"; then
            install -m 644 "$W7N_PREFIX"/config/volume/*.qml "$d/contents/ui/"
        else
            log "local fix: volume main.qml not patched (layout changed)"
        fi
    fi
    f=$d/contents/ui/MixerWindow.qml
    if [ -f "$f" ] && ! grep -q 'Win7Nux' "$f"; then
        sed -i 's|^\( *\)visible: count != 0$|\1visible: false // Win7Nux: no microphone, as in Windows 7|' "$f"
        grep -q 'Win7Nux' "$f" || log "local fix: volume MixerWindow.qml not patched (layout changed)"
    fi
    # The volume flyout is the mixer itself: the tray draws neither its footer
    # link nor its pin under a flyout that sets win7nuxNoFooter
    f=$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.systemtray/contents/ui/ExpandedRepresentation.qml
    if [ -f "$f" ] && ! grep -q 'win7nuxNoFooter' "$f"; then
        sed -i -e 's|^\(    property bool useTransparentFlyout: .*\)$|\1\n    // Win7Nux: no footer under a flyout that asks for none (the volume flyout)\n    readonly property bool noFooter: !!(container.activeApplet \&\& container.activeApplet.fullRepresentationItem \&\& container.activeApplet.fullRepresentationItem.win7nuxNoFooter === true)|' \
            -e 's|^\(        visible: !hiddenItemsView.visible && Plasmoid.configuration.showPinButton\)$|\1 \&\& !popup.noFooter|' \
            -e 's|^\(        visible: trayHeading.applet && trayHeading.applet.plasmoid.internalAction("configure")\)$|\1 \&\& !popup.noFooter|' "$f"
        [ "$(grep -c 'noFooter' "$f")" -ge 3 ] || log "local fix: systemtray ExpandedRepresentation.qml not patched (layout changed)"
    fi
    # The patch adds the Desktop Gadgets category to Personalize; its page is
    # copied on every run, as the volume flyout's files are
    d=$STG/$1/usr/share/plasma/plasmoids/io.gitgud.wackyideas.desktopcontainment
    plasmoid_patches "$d" "$STG/$1.w7n-orig-desktop" desktopcontainment "desktop"
    if [ -d "$d/contents/ui" ] && grep -q 'ConfigGadgets.qml' "$d/contents/config/config.qml" 2>/dev/null; then
        install -m 644 "$W7N_PREFIX"/config/desktopcontainment/*.qml "$d/contents/ui/"
    fi
    return 0
}

sync_stage() { # name
    local s=$STG/$1 top d
    [ -d "$s" ] || return 1
    for top in "$s"/*; do
        [ -e "$top" ] || continue
        case "${top##*/}" in usr|etc) ;; *) log "$1: not installing unexpected path /${top##*/}" ;; esac
    done
    for d in usr etc; do
        [ -d "$s/$d" ] || continue
        # -K keeps symlinked directories on the system (e.g. /usr/lib64) as they are
        run rsync -rlptK --omit-dir-times "$s/$d/" "/$d/" || return 1
    done
}

# Remove the listed files that no package owns (stale or quarantined files).
OWNED=""
trap '[ -n "$OWNED" ] && rm -f "$OWNED"' EXIT
remove_files() { # list-file
    local f
    if [ -z "$OWNED" ]; then
        OWNED=$(mktemp)
        pacman -Qlq 2>/dev/null | LC_ALL=C sort -u >"$OWNED"
    fi
    LC_ALL=C sort -u "$1" | LC_ALL=C comm -23 - "$OWNED" | while IFS= read -r f; do
        case "$f" in /usr/*|/etc/*) ;; *) continue ;; esac
        if [ -e "$f" ] || [ -L "$f" ]; then
            log "remove $f"
            rm -f "$f"
        fi
    done
}

update_manifest() { # name
    local new old=$ST/manifest-$1.txt
    new=$(mktemp)
    (cd "$STG/$1" && find . \( -type f -o -type l \) -printf '/%P\n') | LC_ALL=C sort >"$new"
    if [ -s "$old" ] && [ -s "$new" ]; then
        # files the previous build installed and this one no longer does
        grep -Fxv -f "$new" "$old" >"$new.stale" || true
        remove_files "$new.stale"
        rm -f "$new.stale"
    fi
    mv -f "$new" "$old"
}

# A component that no longer builds against the new KDE/Qt must not stay
# installed: a stale KWin effect or Plasma plugin can crash the session.
quarantine() { # name
    [ -f "$ST/manifest-$1.txt" ] || return 0
    log "$1: removing the old build, it does not match the installed KDE/Qt"
    remove_files "$ST/manifest-$1.txt"
    rm -f "$ST/manifest-$1.txt" "$ST/$1.commit" "$ST/$1.fp"
    rm -rf "${STG:?}/$1"
}

# Boot into plain Plasma while the Windows 7 session is broken, and back.
# Covers the preselected session on the login screen and automatic login.
# $ST/session-fallback lists the SDDM files whose autologin session changed.
session_fallback() { # on|off
    local f
    if [ "$1" = on ]; then
        [ -e "$ST/session-fallback" ] && return 0
        [ -f /usr/share/wayland-sessions/plasma.desktop ] || return 0
        : >"$ST/session-fallback"
        for f in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
            [ -f "$f" ] || continue
            if [ "$(kreadconfig6 --file "$f" --group Autologin --key Session 2>/dev/null)" = aerothemeplasma.desktop ]; then
                kwriteconfig6 --file "$f" --group Autologin --key Session plasma.desktop
                echo "$f" >>"$ST/session-fallback"
            fi
        done
        set_last_session /usr/share/wayland-sessions/plasma.desktop
    elif [ "$1" = off ] && [ -e "$ST/session-fallback" ]; then
        while IFS= read -r f; do
            [ -f "$f" ] && kwriteconfig6 --file "$f" --group Autologin --key Session aerothemeplasma.desktop
        done <"$ST/session-fallback"
        set_last_session "$ATP_SESSION_FILE"
        rm -f "$ST/session-fallback"
    fi
    return 0
}
set_last_session() { # session file
    local shome
    shome=$(getent passwd sddm | cut -d: -f6)
    [ -n "$shome" ] && [ -d "$shome" ] || return 0
    kwriteconfig6 --file "$shome/state.conf" --group Last --key Session "$1"
    chown sddm:sddm "$shome/state.conf" 2>/dev/null || true
}

# ---------------------------------------------------------------- main
if [ "$MODE" != --sync ]; then
    if [ "$SUPPORTED" = 1 ]; then
        msg "AeroThemePlasma: Plasma $MM ($BRANCH)"
    else
        warn "$(t "AeroThemePlasma has no branch for Plasma $MM yet; trying $BRANCH" \
            "AeroThemePlasma'nın Plasma $MM dalı henüz yok; $BRANCH deneniyor")"
    fi
fi

FAILED=()       # parts of the Windows 7 desktop
APP_FAILED=()   # programs (Task Manager, Explorer): the desktop works without them
failed() { # name kind
    if [ "$2" = app ]; then APP_FAILED+=("$1"); else FAILED+=("$1"); fi
}
SYNCED_ICONS=0
TOTAL=${#ATP_COMPONENTS[@]}
i=0
for entry in "${ATP_COMPONENTS[@]}"; do
    IFS='|' read -r name url mode extra kind <<<"$entry"
    i=$((i + 1))

    if [ "$MODE" = --sync ]; then
        if [ -d "$STG/$name" ]; then
            local_fixes "$name"
            sync_stage "$name" || failed "$name" "$kind"
        fi
        continue
    fi

    # A libplasma fork from an older Plasma branch would not match the
    # installed Plasma libraries; keep the distribution's libplasma then.
    if [ "$name" = libplasma ] && [ "$SUPPORTED" = 0 ]; then
        quarantine libplasma
        info "[$i/$TOTAL] libplasma: $(t 'skipped (no matching branch)' 'atlandı (uygun dal yok)')"
        FAILED+=("$name")
        continue
    fi

    compiled=1
    [ "$kind" = data ] && compiled=0
    if ! fetch_src "$name" "$url" || ! tip=$(target_commit "$name" "$mode"); then
        info "[$i/$TOTAL] $name: $(t 'download failed' 'indirilemedi')"
        failed "$name" "$kind"
        continue
    fi
    cur=$(cat "$ST/$name.commit" 2>/dev/null || true)
    cfp=$(cat "$ST/$name.fp" 2>/dev/null || true)
    abi_changed=0
    [ "$compiled" = 1 ] && [ "$cfp" != "$FP" ] && abi_changed=1

    need=0
    [ -d "$STG/$name" ] || need=1
    [ "$tip" = "$cur" ] || need=1
    [ "$abi_changed" = 1 ] && need=1
    [ "$MODE" = --force ] && need=1

    if [ "$need" = 1 ]; then
        printf '    [%d/%d] %s ... ' "$i" "$TOTAL" "$name"
        start=$SECONDS
        ok=0
        if build_commit "$name" "$tip" "$extra" "$abi_changed"; then
            ok=1
        elif [ "$abi_changed" = 0 ] && build_commit "$name" "$tip" "$extra" 1; then
            ok=1
        elif [ -n "$cur" ] && [ "$cur" != "$tip" ] && build_commit "$name" "$cur" "$extra" 1; then
            ok=1
            tip=$cur
        fi
        if [ "$ok" = 1 ]; then
            rm -rf "${STG:?}/$name.old"
            [ -d "$STG/$name" ] && mv "$STG/$name" "$STG/$name.old"
            mv "$STG/$name.new" "$STG/$name"
            rm -rf "${STG:?}/$name.old" "${STG:?}/$name.w7n-orig" "${STG:?}/$name.w7n-orig-seventasks" \
                "${STG:?}/$name.w7n-orig-desktop"
            echo "$tip" >"$ST/$name.commit"
            echo "$FP" >"$ST/$name.fp"
            echo "$(t ok tamam) ($((SECONDS - start)) s)"
        else
            echo "$(t FAILED BAŞARISIZ)"
            rm -rf "${STG:?}/$name.new"
            failed "$name" "$kind"
            # A program built for the older Qt keeps working (Qt 6 stays
            # binary compatible); a plugin of the older KDE may not.
            [ "$abi_changed" = 1 ] && [ "$kind" != app ] && quarantine "$name"
            continue
        fi
    fi

    local_fixes "$name"
    if sync_stage "$name"; then
        update_manifest "$name"
        [ "$name" = aeroshell-workspace ] && run update-mime-database /usr/share/mime
        [ "$name" = aerothemeplasma-icons ] && SYNCED_ICONS=1
    else
        failed "$name" "$kind"
    fi
done

if [ "$SYNCED_ICONS" = 1 ] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
    run gtk-update-icon-cache -q -t -f "/usr/share/icons/Windows 7 Aero" || true
fi

if [ "$MODE" = --sync ]; then
    [ "${#FAILED[@]}" -eq 0 ] && [ "${#APP_FAILED[@]}" -eq 0 ] || exit 1
    exit 0
fi

echo "$BRANCH" >"$ST/branch"
echo "$FP" >"$ST/fingerprint"
date '+%F %T' >"$ST/last-build"
[ "$MODE" = --hook ] && rm -f "$W7N_STATE/allow-plasma-upgrade"

if [ "${#FAILED[@]}" -eq 0 ] && [ "$SUPPORTED" = 1 ]; then
    if [ "${#APP_FAILED[@]}" -eq 0 ]; then
        rm -f "$ST/needs-rebuild" "$ST/failed"
    else
        # The desktop is complete; the heal timer retries the programs
        touch "$ST/needs-rebuild"
        printf '%s\n' "${APP_FAILED[@]}" >"$ST/failed"
        log "not built: ${APP_FAILED[*]}"
        warn "$(t "Not built: ${APP_FAILED[*]}. The desktop works without them; Win7Nux retries automatically. Log: $LOG" \
            "Derlenemedi: ${APP_FAILED[*]}. Masaüstü onlarsız da çalışır; Win7Nux kendiliğinden yeniden dener. Kayıt: $LOG")"
    fi
    echo ok >"$ST/status"
    if [ -e "$ST/session-fallback" ]; then
        session_fallback off
        notify_users "$(t 'Windows 7 look restored' 'Windows 7 görünümü geri geldi')" \
            "$(t 'Log out and back in to use it.' 'Kullanmak için oturumu kapatıp yeniden aç.')"
    fi
    log "done: ok"
    exit 0
fi

touch "$ST/needs-rebuild"
echo degraded >"$ST/status"
printf '%s\n' "${FAILED[@]}" "${APP_FAILED[@]}" >"$ST/failed"
log "done: degraded, failed: ${FAILED[*]} ${APP_FAILED[*]}"
warn "$(t "Some AeroThemePlasma parts could not be built: ${FAILED[*]}" \
    "Bazı AeroThemePlasma parçaları derlenemedi: ${FAILED[*]}")"
info "$(t "Log: $LOG. Win7Nux retries automatically every few hours." \
    "Kayıt: $LOG. Win7Nux birkaç saatte bir kendiliğinden yeniden dener.")"

critical=0
for name in "${FAILED[@]}"; do
    case "$name" in libplasma|aerothemeplasma|smod|aeroshell-kwin-components|aeroshell-workspace) critical=1 ;; esac
done
if [ "$critical" = 1 ] && [ "$MODE" != --install ]; then
    session_fallback on
    notify_users "$(t 'Windows 7 look paused' 'Windows 7 görünümü geçici olarak kapalı')" \
        "$(t 'The last KDE update broke parts of AeroThemePlasma. Plain Plasma is used until a fix arrives; Win7Nux retries automatically.' \
            'Son KDE güncellemesi AeroThemePlasma parçalarını bozdu. Düzeltme gelene kadar düz Plasma açılacak; Win7Nux kendiliğinden yeniden deniyor.')" \
        dialog-warning
fi

case "$MODE" in
    --hook|--heal) exit 0 ;;
    *) exit 1 ;;
esac
