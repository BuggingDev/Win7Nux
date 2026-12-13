#!/usr/bin/env bash
# Win7Nux: fetch, build and install AeroThemePlasma. Runs as root.
#
#   build-atp.sh --install   first installation (called by install.sh)
#   build-atp.sh --hook      prepare the login and queue the rebuild after KDE/Qt upgrades
#   build-atp.sh --startup   finish offline recovery before an interrupted login
#   build-atp.sh --heal      systemd timer: retry a pending or failed rebuild
#   build-atp.sh --force     rebuild everything from the latest upstream sources
#   build-atp.sh --sync      reinstall the last good build without compiling
#   build-atp.sh --rollback restore the preceding build for this KDE/Qt ABI
#   build-atp.sh --adopt-wsl MANIFEST_DIR record an existing headless Aero build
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
. "$HERE/recovery.sh"

MODE=${1:---install}
case "$MODE" in
    --install|--hook|--startup|--heal|--force|--sync|--rollback|--adopt-wsl) ;;
    *) die "usage: $0 --install|--hook|--startup|--heal|--force|--sync|--rollback|--adopt-wsl MANIFEST_DIR" ;;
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
    # The hook starts this service without waiting. Give pacman time to
    # finish its remaining hooks and release the package database lock.
    for ((attempt = 0; attempt < 60; ++attempt)); do
        [ -e /var/lib/pacman/db.lck ] || break
        sleep 2
    done
    [ ! -e /var/lib/pacman/db.lck ] || exit 0
fi

exec 9>"$W7N_STATE/build.lock"
lock_wait=3600
if [[ "$MODE" = --hook || "$MODE" = --startup ]]; then lock_wait=2; fi
if ! flock -w "$lock_wait" 9; then
    if [[ "$MODE" = --hook || "$MODE" = --startup ]]; then
        touch "$ST/needs-rebuild"
        w7n_session_fallback on || true
        warn "$(t 'Aero maintenance is already running. The rebuild will be retried.' 'Aero bakımı sürüyor. Derleme yeniden denenecek.')"
        exit 0
    fi
    die "$(t 'another Win7Nux build is still running' 'başka bir Win7Nux derlemesi hâlâ sürüyor')"
fi

[ -f "$LOG" ] && mv -f "$LOG" "$LOG.1"
log() { printf '[%s] %s\n' "$(date '+%F %T')" "$*" >>"$LOG"; }
run() { log "+ $*"; "$@" >>"$LOG" 2>&1; }
log "mode $MODE"

# ---------------------------------------------------------------- branch
MM=$(plasma_mm)
[ -n "$MM" ] || die "$(t 'KDE Plasma (plasma-workspace) is not installed' 'KDE Plasma (plasma-workspace) kurulu değil')"
WANT="Plasma/$MM"
NET=0
BRANCH=$WANT
SUPPORTED=0
check_branch() {
    local try branches=""
    for try in 1 2 3; do   # gitgud.io has short hiccups now and then
        if branches=$(timeout 30 git ls-remote --heads "$ATP_TOP_URL" 'refs/heads/Plasma/*' 2>>"$LOG" |
            sed 's#.*refs/heads/##' | sort -V); then
            NET=1
            break
        fi
        [ "$try" -lt 3 ] && sleep 10
    done
    if [ "$NET" = 1 ]; then
        if grep -Fqx "$WANT" <<<"$branches"; then SUPPORTED=1; fi
    elif [ "$(cat "$ST/branch" 2>/dev/null || true)" = "$WANT" ] ||
         git -C "$SRC/aerothemeplasma" show-ref -q --verify "refs/remotes/origin/$WANT" 2>/dev/null; then
        SUPPORTED=1
    fi
    log "plasma $MM, branch $BRANCH, supported $SUPPORTED, network $NET"
}

FP=$(w7n_abi_fingerprint "$BRANCH")
OLD_FP=$(cat "$ST/fingerprint" 2>/dev/null || true)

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
    elif [ "$NET" = 1 ]; then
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
    if [ "$2" = b ]; then
        if git -C "$dir" show-ref -q --verify "refs/remotes/origin/$BRANCH"; then
            ref=refs/remotes/origin/$BRANCH
        elif [ "$1" = libplasma ] || [ "$1" = aerothemeplasma ]; then
            return 1
        fi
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
    if [ "$name" = smod ]; then
        run git -C "$dir" apply "$W7N_PREFIX/config/smod/10-caption-hit-area.patch" || return 1
        # Start the caption icon at the 8px frame edge, without Aero's 2px inset.
        run sed -i '/^\[FrameLeft\]$/,/^\[/s/^inset=2$/inset=0/' "$dir/theme/decoration/sizingmargins" || return 1
    elif [ "$name" = linux-explorer ]; then
        run git -C "$dir" apply "$W7N_PREFIX/config/explorer/10-win7nux-center.patch" || return 1
    fi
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
    plasmoid_patches "$STG/$1/usr/share/plasma/shells/io.gitgud.wackyideas.desktop" \
        "$STG/$1.w7n-orig-shell" shell "Desktop Gadgets"
    if [ -d "$d/contents/ui" ] && grep -q 'ConfigGadgets.qml' "$d/contents/config/config.qml" 2>/dev/null; then
        install -m 644 "$W7N_PREFIX"/config/desktopcontainment/*.qml "$d/contents/ui/"
    fi
    return 0
}

sync_stage() { # name [stage directory]
    local s=${2:-$STG/$1} top d exclude=()
    [ -d "$s" ] || return 1
    if [ -e /var/lib/pacman/db.lck ] || [ -e "$ST/pending-upgrade" ]; then
        log "$1: pacman is changing packages"
        return 1
    fi
    if [ "$(w7n_abi_fingerprint "Plasma/$(plasma_mm)")" != "$FP" ]; then
        log "$1: the KDE/Qt package versions changed during the build"
        return 1
    fi
    save_stock_files "$1" "$s" || return 1
    for top in "$s"/*; do
        [ -e "$top" ] || continue
        case "${top##*/}" in usr|etc) ;; *) log "$1: not installing unexpected path /${top##*/}" ;; esac
    done
    for d in usr etc; do
        [ -d "$s/$d" ] || continue
        if [ "$d" = usr ]; then exclude=(--exclude=/share/wayland-sessions/aerothemeplasma.desktop); fi
        # -K keeps symlinked directories on the system (e.g. /usr/lib64) as they are
        run rsync -rlptcK --omit-dir-times "${exclude[@]}" "$s/$d/" "/$d/" || return 1
        exclude=()
    done
}

publish_aero_session() {
    local staged="$STG/aerothemeplasma/usr/share/wayland-sessions/aerothemeplasma.desktop"
    [ ! -e /var/lib/pacman/db.lck ] && [ ! -e "$ST/pending-upgrade" ] &&
        [ "$(w7n_abi_fingerprint "Plasma/$(plasma_mm)")" = "$FP" ] || return 1
    [ -f "$staged" ] || return 0
    run rsync -rlpt -- "$staged" "$ATP_SESSION_FILE"
}

# Win7Nux overlays a few files owned by Plasma packages, most importantly
# libplasma. Keep the distribution copies for the exact installed versions
# so that a Qt-only update can return to stock Plasma as well.
declare -A STOCK_PACKAGE=() STOCK_VERSION=()
declare -A STOCK_ARCHIVE_CHECKED=()
STOCK_READY=0
load_stock_owners() {
    [ "$STOCK_READY" = 0 ] || return 0
    local package version path
    local packages=()
    while read -r package version; do
        STOCK_VERSION[$package]=$version
        packages+=("$package")
    done < <(pacman -Q "${W7N_ABI_PKGS[@]}" 2>/dev/null)
    if [ "${#packages[@]}" -gt 0 ]; then
        while read -r package path; do
            if [[ $path != */ ]]; then STOCK_PACKAGE[$path]=$package; fi
        done < <(pacman -Ql "${packages[@]}" 2>/dev/null)
    fi
    STOCK_READY=1
}

stock_from_cache() {
    local package=$1 version=${STOCK_VERSION[$1]} cachedir archive dest
    if [ "${STOCK_ARCHIVE_CHECKED[$package]:-}" = "$version" ]; then return 1; fi
    STOCK_ARCHIVE_CHECKED[$package]=$version
    dest=$W7N_STATE/stock/$package/$version
    while IFS= read -r cachedir; do
        for archive in "$cachedir/$package-${version#*:}"-*.pkg.tar.*; do
            [ -f "$archive" ] && [[ "$archive" != *.sig ]] || continue
            [ "$(LC_ALL=C pacman -Qp "$archive" 2>/dev/null)" = "$package $version" ] || continue
            mkdir -p "$dest" && run bsdtar -xpf "$archive" -C "$dest" || return 1
            return 0
        done
    done < <(pacman-conf CacheDir 2>/dev/null)
    log "stock: no cached package for $package $version"
    return 1
}

package_version_in_fp() {
    awk -v p="$1" '{ for (i=2;i<NF;i+=2) if ($i==p) print $(i+1) }' <<<"$2"
}

save_stock_files() {
    local name=$1 stage=$2 path package copy previous_version
    local saved_fingerprint
    load_stock_owners
    saved_fingerprint=$(cat "$ST/$name.fp" 2>/dev/null || true)
    while IFS= read -r -d '' path; do
        path=${path#"$stage"}
        package=${STOCK_PACKAGE[$path]:-}
        [ -n "$package" ] || continue
        [ -e "$path" ] || [ -L "$path" ] || continue
        copy=$W7N_STATE/stock/$package/${STOCK_VERSION[$package]}$path
        [ -e "$copy" ] || [ -L "$copy" ] || {
            previous_version=$(package_version_in_fp "$package" "$saved_fingerprint")
            if [ "$previous_version" = "${STOCK_VERSION[$package]}" ] &&
                grep -Fxq "$path" "$ST/manifest-$name.txt" 2>/dev/null; then
                stock_from_cache "$package" || return 1
                [ -e "$copy" ] || [ -L "$copy" ] || return 1
            else
                mkdir -p "${copy%/*}" && cp -a --reflink=auto -- "$path" "$copy" || return 1
            fi
        }
    done < <(find "$stage" \( -type f -o -type l \) -print0)
}

restore_stock_files() { # manifest fingerprint
    load_stock_owners
    local manifest=$1 fingerprint=$2 path package copy version
    local -A previous=() paths=()
    while IFS= read -r path; do
        package=${STOCK_PACKAGE[$path]:-}
        [ -n "$package" ] || continue
        copy=$W7N_STATE/stock/$package/${STOCK_VERSION[$package]}$path
        # When pacman replaced this package, its new files are already in
        # place. A Qt-only upgrade can leave the older Plasma overlay intact.
        if [[ ! -v previous[$package] ]]; then
            previous[$package]=$(package_version_in_fp "$package" "$fingerprint")
        fi
        if [ "${previous[$package]}" = "${STOCK_VERSION[$package]}" ]; then
            if [ ! -e "$copy" ] && [ ! -L "$copy" ]; then stock_from_cache "$package" || return 1; fi
            [ -e "$copy" ] || [ -L "$copy" ] || return 1
            paths[$package]+="$path"$'\n'
        fi
    done <"$manifest"
    for package in "${!paths[@]}"; do
        version=${STOCK_VERSION[$package]}
        printf '%s' "${paths[$package]}" |
            run rsync -rlptcR --no-implied-dirs --files-from=- -- "$W7N_STATE/stock/$package/$version/" / || return 1
    done
}

# Remove the listed files that no package owns (stale or quarantined files).
OWNED=""
SNAPSHOT=""
trap 'if [ -n "$OWNED" ]; then rm -f "$OWNED"; fi
      if [ -n "$SNAPSHOT" ]; then rm -rf -- "$SNAPSHOT"; fi' EXIT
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
    if [ "$MODE" != --hook ] && [ -e /var/lib/pacman/db.lck ]; then return 1; fi
    local result=0
    log "$1: switching the installed files back to the distribution"
    restore_stock_files "$ST/manifest-$1.txt" "$(cat "$ST/$1.fp" 2>/dev/null || printf '%s' "$OLD_FP")" || result=1
    remove_files "$ST/manifest-$1.txt" || result=1
    return "$result"
}

stock_desktop() {
    local entry name result=0
    w7n_session_fallback on || warn "could not select stock Plasma in SDDM"
    STOCK_READY=0
    STOCK_PACKAGE=()
    STOCK_VERSION=()
    STOCK_ARCHIVE_CHECKED=()
    for entry in "${ATP_COMPONENTS[@]}"; do
        case "${entry##*|}" in app|data) continue ;; esac
        name=${entry%%|*}
        quarantine "$name" || result=1
    done
    return "$result"
}

save_generation() {
    local entry name kind file
    SNAPSHOT=$(mktemp -d "$W7N_STATE/.generation.XXXXXX")
    mkdir "$SNAPSHOT/state"
    cp -a --reflink=auto "$STG" "$SNAPSHOT/stage"
    for file in branch fingerprint revision last-build explorer-patch smod-patch; do
        if [ -f "$ST/$file" ]; then cp -a "$ST/$file" "$SNAPSHOT/state/"; fi
    done
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        kind=${entry##*|}
        for file in "$name.commit" "$name.fp" "manifest-$name.txt"; do
            if [ -f "$ST/$file" ]; then cp -a "$ST/$file" "$SNAPSHOT/state/"; fi
        done
        if [ "$kind" != app ] && [ ! -d "$SNAPSHOT/stage/$name" ]; then
            rm -rf -- "$SNAPSHOT"
            SNAPSHOT=""
            return 1
        fi
    done
}

commit_generation() {
    [ -n "$SNAPSHOT" ] || return 0
    local previous=$W7N_STATE/previous
    chmod 755 "$SNAPSHOT"
    rm -rf -- "$previous"
    mv -- "$SNAPSHOT" "$previous"
    SNAPSHOT=""
}

restore_generation() {
    local previous=$W7N_STATE/previous entry name kind file
    [ "$(cat "$previous/state/fingerprint" 2>/dev/null || true)" = "$FP" ] ||
        die "$(t 'There is no previous Aero build for the installed KDE/Qt versions.' 'Kurulu KDE/Qt sürümleri için önceki bir Aero derlemesi yok.')"
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        kind=${entry##*|}
        if [ "$kind" != app ] && [ ! -d "$previous/stage/$name" ]; then
            die "incomplete Aero snapshot: $name"
        fi
    done
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        [ -d "$previous/stage/$name" ] || continue
        sync_stage "$name" "$previous/stage/$name" || return 1
        rm -rf -- "$STG/$name" "$STG/$name".w7n-orig*
        cp -a --reflink=auto "$previous/stage/$name" "$STG/"
        for file in "$previous/stage/$name".w7n-orig*; do
            if [ -d "$file" ]; then cp -a --reflink=auto "$file" "$STG/"; fi
        done
        for file in "$name.commit" "$name.fp"; do
            if [ -f "$previous/state/$file" ]; then cp -a "$previous/state/$file" "$ST/"; fi
        done
        update_manifest "$name"
    done
    for file in branch fingerprint revision last-build explorer-patch smod-patch; do
        if [ -f "$previous/state/$file" ]; then cp -a "$previous/state/$file" "$ST/"; fi
    done
    publish_aero_session || return 1
    echo ok >"$ST/status"
    rm -f "$ST/needs-rebuild" "$ST/failed" "$ST/reinstall-staged"
    w7n_session_fallback off
    msg "$(t 'Previous Aero build restored. Log out and back in.' 'Önceki Aero derlemesi geri yüklendi. Oturumu kapatıp yeniden aç.')"
}

adopt_wsl_build() {
    local dir=$1 entry name manifest list path package copy
    w7n_is_wsl || die "adoption requires WSL"
    [ -z "$OLD_FP" ] || die "an Aero build is already managed"
    [ -s "$dir/aerothemeplasma_install_manifest.txt" ] && [ -f "$ATP_SESSION_FILE" ] ||
        die "select the manifests of the running Aero installation"
    SNAPSHOT=$(mktemp -d "$W7N_STATE/.adopt.XXXXXX")
    mkdir -p "$SNAPSHOT"/{stage,state}
    load_stock_owners
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        [ "${entry##*|}" != app ] || continue
        manifest=$dir/${name}_install_manifest.txt
        case "$name" in
            aerothemeplasma-icons) manifest=$dir/icons_install_manifest.txt ;;
            aerothemeplasma-sounds) manifest=$dir/sounds_install_manifest.txt ;;
        esac
        [ -s "$manifest" ] || die "missing Aero manifest: $manifest"
        list=$SNAPSHOT/state/manifest-$name.txt
        : >"$list"
        while IFS= read -r path || [ -n "$path" ]; do
            case "$path" in /usr/*|/etc/*) ;; *) continue ;; esac
            [[ "$path" != */../* && "$path" != */.. ]] || die "invalid Aero manifest path"
            [ -f "$path" ] || [ -L "$path" ] || continue
            printf '%s\n' "$path" >>"$list"
            package=${STOCK_PACKAGE[$path]:-}
            [ -n "$package" ] || continue
            copy=$W7N_STATE/stock/$package/${STOCK_VERSION[$package]}$path
            if [ ! -e "$copy" ] && [ ! -L "$copy" ]; then stock_from_cache "$package" || return 1; fi
            [ -e "$copy" ] || [ -L "$copy" ] || die "missing original package file: $path"
        done <"$manifest"
        [ -s "$list" ] || die "no installed files in $manifest"
        mkdir -p "$SNAPSHOT/stage/$name"
        run rsync -rlptR --no-implied-dirs --files-from="$list" / "$SNAPSHOT/stage/$name/"
        printf '%s\n' "$FP" >"$SNAPSHOT/state/$name.fp"
    done
    mv -- "$SNAPSHOT/stage"/* "$STG/"
    mv -- "$SNAPSHOT/state"/* "$ST/"
    printf '%s\n' "$BRANCH" >"$ST/branch"
    printf '%s\n' "$FP" >"$ST/fingerprint"
    date '+%F %T' >"$ST/last-build"
    printf '%s\n' ok >"$ST/status"
    touch "$ST/wsl-aero"
    msg "$(t 'Recorded the working WSL Aero build and its original Plasma files.' 'Çalışan WSL Aero derlemesi ve özgün Plasma dosyaları kaydedildi.')"
}

finish_upgrade() {
    touch "$ST/needs-rebuild"
    if [ "$OLD_FP" = "$FP" ] && [ "$(cat "$ST/status" 2>/dev/null || true)" = ok ]; then
        touch "$ST/reinstall-staged"
    elif [ "$OLD_FP" != "$FP" ]; then
        rm -f "$ST/reinstall-staged"
    fi
    echo fallback >"$ST/status"
    if stock_desktop; then
        rm -f "$ST/pending-upgrade"
        return 0
    fi
    touch "$ST/pending-upgrade"
    warn "$(t "Could not restore all Plasma files. See $LOG" "Bazı Plasma dosyaları geri yüklenemedi. Kayıt $LOG")"
    return 1
}

sync_cached() {
    local entry name kind
    [ "$OLD_FP" = "$FP" ] || return 1
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        kind=${entry##*|}
        if [ "$kind" != app ] && [ ! -d "$STG/$name" ]; then return 1; fi
        if [ "$kind" != data ] && [ "$kind" != app ] &&
            [ "$(cat "$ST/$name.fp" 2>/dev/null || true)" != "$FP" ]; then return 1; fi
    done
    for entry in "${ATP_COMPONENTS[@]}"; do
        name=${entry%%|*}
        kind=${entry##*|}
        [ -d "$STG/$name" ] || continue
        if [ "$kind" = app ] && [ "$(cat "$ST/$name.fp" 2>/dev/null || true)" != "$FP" ]; then continue; fi
        sync_stage "$name" || return 1
    done
    publish_aero_session && w7n_session_fallback off
}

# ---------------------------------------------------------------- main
if [ "$MODE" = --adopt-wsl ]; then
    adopt_wsl_build "${2:?installed Aero manifest directory}"
    exit
fi

if [[ "$MODE" = --hook || "$MODE" = --startup ]]; then
    [ -n "$OLD_FP" ] || exit 0
    if [ "$MODE" = --startup ] && [ -e /var/lib/pacman/db.lck ]; then exit 0; fi
    if [ "$OLD_FP" != "$FP" ] || [ -e "$ST/pending-upgrade" ]; then
        finish_upgrade || true
        systemctl start --no-block win7nux-heal.service || warn "Aero rebuild will retry via the maintenance timer"
        msg "$(t 'The Aero recovery is queued.' 'Aero kurtarma işlemi sıraya alındı.')"
    fi
    exit 0
fi

if [ -e "$ST/pending-upgrade" ]; then
    [ ! -e /var/lib/pacman/db.lck ] || die "$(t 'Wait for pacman to finish.' 'Pacman işleminin bitmesini bekle.')"
    finish_upgrade
fi

if [ "$MODE" = --rollback ]; then
    restore_generation
    exit
fi

if [ "$MODE" = --sync ]; then
    if [ "$OLD_FP" != "$FP" ] || [ "$(cat "$ST/status" 2>/dev/null || true)" != ok ]; then
        die "$(t 'A compatible Aero build is pending. Use win7nux rebuild to retry.' 'Uyumlu Aero derlemesi bekleniyor. Yeniden denemek için win7nux rebuild komutunu kullan.')"
    fi
    sync_cached
    exit
fi

if [ "$MODE" = --heal ] && [ -e "$ST/reinstall-staged" ]; then
    if sync_cached; then
        echo ok >"$ST/status"
        rm -f "$ST/reinstall-staged" "$ST/needs-rebuild"
        msg "$(t 'Restored the cached Aero build for the installed KDE and Qt.' 'Kurulu KDE ve Qt için kayıtlı Aero derlemesi geri yüklendi.')"
        exit 0
    fi
    stock_desktop || true
    rm -f "$ST/reinstall-staged"
fi

check_branch
if [ "$SUPPORTED" = 0 ]; then
    if [ "$OLD_FP" = "$FP" ] && [ "$(cat "$ST/status" 2>/dev/null || true)" = ok ]; then
        msg "$(t 'The installed Aero build still matches KDE and Qt.' 'Kurulu Aero derlemesi KDE ve Qt ile uyumlu.')"
        exit 0
    fi
    touch "$ST/needs-rebuild"
    echo fallback >"$ST/status"
    if [ "$OLD_FP" != "$FP" ]; then stock_desktop || true; fi
    warn "$(t "A compatible Aero build for Plasma $MM is pending. Use the Plasma session at login." \
        "Plasma $MM için uyumlu Aero derlemesi bekleniyor. Giriş ekranında Plasma oturumunu kullan.")"
    case "$MODE" in --hook|--heal) exit 0 ;; *) exit 1 ;; esac
else
    msg "AeroThemePlasma: Plasma $MM ($BRANCH)"
    if [ "$OLD_FP" = "$FP" ] && [ "$(cat "$ST/status" 2>/dev/null || true)" = ok ]; then
        save_generation || warn "Aero snapshot is incomplete"
    fi
fi

FAILED=()       # parts of the Windows 7 desktop
APP_FAILED=()   # programs (Task Manager, Explorer): the desktop works without them
failed() { # name kind
    if [ "$2" = app ]; then APP_FAILED+=("$1"); else FAILED+=("$1"); fi
}
SYNCED_ICONS=0
CHANGED=0
REVISION=$(cat "$W7N_PREFIX/VERSION" 2>/dev/null || true)
[ "$REVISION" = "$(cat "$ST/revision" 2>/dev/null || true)" ] || CHANGED=1
TOTAL=${#ATP_COMPONENTS[@]}
i=0
for entry in "${ATP_COMPONENTS[@]}"; do
    IFS='|' read -r name url mode extra kind <<<"$entry"
    i=$((i + 1))
    # A headless installation can have locally built Explorer and Task Manager
    # binaries. Rebuild the Plasma components without replacing those apps.
    if [ "$kind" = app ] && [ -e "$ST/wsl-aero" ]; then continue; fi

    compiled=1
    [ "$kind" = data ] && compiled=0
    if ! fetch_src "$name" "$url" || ! tip=$(target_commit "$name" "$mode"); then
        info "[$i/$TOTAL] $name: $(t 'download failed' 'indirilemedi')"
        failed "$name" "$kind"
        if [ "$compiled" = 1 ] && [ "$kind" != app ] &&
            [ "$(cat "$ST/$name.fp" 2>/dev/null || true)" != "$FP" ]; then
            quarantine "$name" || true
        fi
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
    if [ "$name" = smod ]; then
        smod_patch=$(sha256sum "$W7N_PREFIX/config/smod/10-caption-hit-area.patch" | cut -d' ' -f1)
        [ "$smod_patch" = "$(cat "$ST/smod-patch" 2>/dev/null || true)" ] || need=1
    elif [ "$name" = linux-explorer ]; then
        explorer_patch=$(sha256sum "$W7N_PREFIX/config/explorer/10-win7nux-center.patch" | cut -d' ' -f1)
        [ "$explorer_patch" = "$(cat "$ST/explorer-patch" 2>/dev/null || true)" ] || need=1
    fi

    if [ "$need" = 1 ]; then
        printf '    [%d/%d] %s ... ' "$i" "$TOTAL" "$name"
        start=$SECONDS
        ok=0
        if build_commit "$name" "$tip" "$extra" "$abi_changed"; then
            ok=1
        elif [ "$abi_changed" = 0 ] && build_commit "$name" "$tip" "$extra" 1; then
            ok=1
        elif [[ "$OLD_FP" == "$BRANCH "* && -n "$cur" && "$cur" != "$tip" ]] &&
            build_commit "$name" "$cur" "$extra" 1; then
            ok=1
            tip=$cur
        fi
        if [ "$ok" = 1 ]; then
            CHANGED=1
            rm -rf "${STG:?}/$name.old"
            [ -d "$STG/$name" ] && mv "$STG/$name" "$STG/$name.old"
            mv "$STG/$name.new" "$STG/$name"
            rm -rf "${STG:?}/$name.old" "${STG:?}/$name.w7n-orig" "${STG:?}/$name.w7n-orig-seventasks" \
                "${STG:?}/$name.w7n-orig-desktop" "${STG:?}/$name.w7n-orig-shell"
            echo "$(t ok tamam) ($((SECONDS - start)) s)"
        else
            echo "$(t FAILED BAŞARISIZ)"
            rm -rf "${STG:?}/$name.new"
            failed "$name" "$kind"
            # A program built for the older Qt keeps working (Qt 6 stays
            # binary compatible); a plugin of the older KDE may not.
            if [ "$abi_changed" = 1 ] && [ "$kind" != app ]; then quarantine "$name" || true; fi
            continue
        fi
    fi

    local_fixes "$name"
    if sync_stage "$name"; then
        update_manifest "$name"
        echo "$tip" >"$ST/$name.commit"
        echo "$FP" >"$ST/$name.fp"
        if [ "$name" = smod ]; then echo "$smod_patch" >"$ST/smod-patch"; fi
        if [ "$name" = linux-explorer ]; then echo "$explorer_patch" >"$ST/explorer-patch"; fi
        [ "$name" = aeroshell-workspace ] && run update-mime-database /usr/share/mime
        [ "$name" = aerothemeplasma-icons ] && SYNCED_ICONS=1
    else
        failed "$name" "$kind"
    fi
done

if [ "$SYNCED_ICONS" = 1 ] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
    run gtk-update-icon-cache -q -t -f "/usr/share/icons/Windows 7 Aero" || true
fi

echo "$BRANCH" >"$ST/branch"
echo "$FP" >"$ST/fingerprint"
echo "$REVISION" >"$ST/revision"
date '+%F %T' >"$ST/last-build"
if [ "$CHANGED" = 1 ]; then commit_generation; fi

if [ "${#FAILED[@]}" -eq 0 ] && [ "$SUPPORTED" = 1 ]; then
    publish_aero_session
    rm -f "$ST/reinstall-staged"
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
        w7n_session_fallback off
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
if [ "$critical" = 1 ]; then
    w7n_session_fallback on
    if [ "$OLD_FP" != "$FP" ] || [ -e "$ST/pending-upgrade" ]; then
        # A partially updated Aero desktop should not be offered alongside
        # the stock session. Keep data and standalone programs available.
        stock_desktop || true
    fi
    notify_users "$(t 'Windows 7 look paused' 'Windows 7 görünümü geçici olarak kapalı')" \
        "$(t 'The last KDE update broke parts of AeroThemePlasma. Plain Plasma is used until a fix arrives; Win7Nux retries automatically.' \
            'Son KDE güncellemesi AeroThemePlasma parçalarını bozdu. Düzeltme gelene kadar düz Plasma açılacak; Win7Nux kendiliğinden yeniden deniyor.')" \
        dialog-warning
fi

case "$MODE" in
    --hook|--heal) exit 0 ;;
    *) exit 1 ;;
esac
