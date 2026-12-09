#!/usr/bin/env bash
# Win7Nux: Waterfox with the old Chrome look inside a Windows 7 Aero frame:
# Geckium + Aero UserChrome in Waterfox's default profile (the [Install...]
# Default= line of ~/.waterfox/profiles.ini). Runs as the user (never root);
# Waterfox must be closed.
#
#   waterfox.sh              install (a second run changes nothing)
#   waterfox.sh --auto       the same for apply-user.sh: skipped quietly while Waterfox is not
#                            installed, and after --undo
#   waterfox.sh --undo       remove exactly what it added, in every profile it touched, and
#                            remember that (--auto then leaves Waterfox alone)
#   waterfox.sh --uninstall  remove it, for uninstall.sh
#
# A Waterfox that never ran has no profile yet: it is started once without a
# window to make one. Sources, downloaded here (pinned, sha256 checked), never
# part of Win7Nux (Aero UserChrome's pictures come from Windows 7):
#   Aero UserChrome 2025.04.12, Souris, MPL-2.0   https://gitgud.io/souris/aero-userchrome
#   Geckium b0.20.22.0 (Public Beta 1.5), MPL-2.0  https://github.com/Neo-Kitchenfox/Geckium
# What it adds:
#   <profile>/chrome/..., <profile>/chrThemes   Geckium's chrome folder and themes, with Aero
#                            UserChrome's Aero, CSS, GTK, JS and config/waterfox/aero-titlebar-buttons.css
#   <profile>/chrome/userChrome.css   our @import lines, first in the file
#   <profile>/user.js        three prefs (PREFS below); the user's own lines for them are commented out
#   <profile>/prefs.js       once: Geckium's first-run choices and the classic sidebar (ONCE below)
#   ~/.config/gtk-3.0/gtk.css         Aero UserChrome's window shadow, between two marker lines
# What was there before (files with the same names, the old values of the
# prefs) is kept in ~/.local/state/win7nux/waterfox/ and put back by --undo.
# Geckium also needs its loader in Waterfox's folder (root-setup.sh waterfox).
# The glass behind the frame is AeroThemePlasma's Aero Glass Blur effect; its
# list of Firefox windows gets Waterfox in apply-user.sh.
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
# shellcheck source=common.sh
. "$HERE/common.sh"
[ "$(id -u)" -ne 0 ] || die "$(t 'run this as your normal user, not root' 'bunu root ile değil, kendi kullanıcınla çalıştır')"

AERO_URL=https://gitgud.io/souris/aero-userchrome/-/package_files/17324/download   # 2025.04.12
AERO_SHA=e7bbd2ae6ecc990439845bb76dac9254dfd86255113535c55ab9fa5b89d05145
GECK_URL=https://github.com/Neo-Kitchenfox/Geckium/releases/download/b0.20.22.0/Geckium_Public_Beta_1.5.0.zip
GECK_SHA=d24ad3e8a7f8a8d761fa051f10b4753ad91b2d9e13e1f3c2e893901111e34571
VERSION="$AERO_SHA $GECK_SHA"
AERO_DIRS=(Aero CSS GTK JS)
IMPORTS=('@import url("geckiumChrome.css");' '@import url("Aero/Geckium.css");'
    '@import url("Aero/aero-titlebar-buttons.css");')
# Waterfox's own (Lepton) style would paint over Geckium: chromeSheet 2 turns it off
PREFS=(browser.theme.waterfox.chromeSheet widget.gtk.rounded-bottom-corners.enabled browser.tabs.inTitlebar)
PREF_LINES='user_pref("browser.theme.waterfox.chromeSheet", 2);
user_pref("widget.gtk.rounded-bottom-corners.enabled", true);
user_pref("browser.tabs.inTitlebar", 1);'
# Once, into prefs.js so they stay changeable in the settings: Geckium's first
# run as AeroThemePlasma-TR's geckium-kur.sh sets it (Windows 7 look, native
# Aero title bar), and the classic sidebar (Waterfox turns on the new one,
# whose icon strip runs down the left edge of the window)
ONCE='user_pref("Geckium.appearance.choice", 11);
user_pref("Geckium.appearance.titlebarStyle", "win");
user_pref("Geckium.appearance.titlebarNative", 1);
user_pref("Geckium.firstRun.complete", true);
user_pref("sidebar.revamp", false);'
OFF='// Win7Nux off: '   # prefix of the user's own user.js lines for PREFS while installed
GTK_BEGIN='/* Win7Nux: Aero UserChrome shadow begin */'
GTK_END='/* Win7Nux: Aero UserChrome shadow end */'

CFG=${XDG_CONFIG_HOME:-$HOME/.config}
GTKCSS=$CFG/gtk-3.0/gtk.css
WSTATE=${XDG_STATE_HOME:-$HOME/.local/state}/win7nux/waterfox
OFFMARK=$WSTATE.off   # written by --undo
FIX=$HERE/config/waterfox/aero-titlebar-buttons.css                     # installed layout
[ -f "$FIX" ] || FIX=$HERE/../config/waterfox/aero-titlebar-buttons.css # repository layout
T=""
trap '[ -z "$T" ] || rm -rf "$T"' EXIT

# Waterfox processes of this user
waterfox_pid() {
    local p d
    d=$(readlink -f "$WATERFOX_DIR")
    for p in /proc/[0-9]*; do
        [ -O "$p" ] || continue
        # " (deleted)": still running from before a Waterfox update
        case $(readlink "$p/exe" 2>/dev/null) in
            "$d/waterfox"|"$d/waterfox-bin"|"$d/waterfox (deleted)"|"$d/waterfox-bin (deleted)")
                echo "${p#/proc/}"; return 0 ;;
        esac
    done
    return 1
}

# Path of the default profile; fails if Waterfox has none yet
default_profile() {
    local root name
    for root in "$HOME/.waterfox" "$CFG/waterfox"; do
        [ -f "$root/profiles.ini" ] || continue
        name=$(awk -F= '/^\[Install/ { f = 1; next } /^\[/ { f = 0 } f && /^Default=/ { print substr($0, 9); exit }' \
            "$root/profiles.ini")
        [ -n "$name" ] || continue
        case $name in /*) ;; *) name=$root/$name ;; esac
        [ -d "$name" ] && { echo "$name"; return 0; }
    done
    return 1
}

# A first start without a window makes the profile; --screenshot ends it by itself
make_profile() {
    local shot
    shot=$(mktemp "${TMPDIR:-/tmp}/win7nux-waterfox.XXXXXX") || return 1
    info "$(t 'Waterfox: making its profile (first start, without a window)' 'Waterfox: profili oluşturuluyor (pencere açmadan ilk başlatma)')"
    timeout 120 "$WATERFOX_DIR/waterfox" --headless --no-remote --screenshot "$shot" about:blank \
        >/dev/null 2>&1 </dev/null
    rm -f "$shot"
    default_profile >/dev/null
}

# key -> sed/grep pattern of its user_pref line
pref_re() { printf '^[[:space:]]*user_pref("%s",' "${1//./\\.}"; }
drop_prefs() { # file key...
    local f=$1 k; shift
    for k in "$@"; do sed -i -e "/$(pref_re "$k" | sed 's|/|\\/|g')/d" "$f"; done
}

drop_startup_cache() { # profile
    rm -rf "${XDG_CACHE_HOME:-$HOME/.cache}/waterfox/$(basename "$1")/startupCache" "$1/startupCache"
}

# userChrome.css without any of our import lines
uc_user_lines() { # file
    local a=() l
    for l in "${IMPORTS[@]}"; do a+=(-e "$l"); done
    grep -vxF "${a[@]}" "$1"
}

# Our import lines first (@import must come before any other rule), the user's lines after them
fix_userchrome() { # profile
    local p=$1 uc=$1/chrome/userChrome.css tmp want
    want=$(printf '%s\n' "${IMPORTS[@]}")
    if [ -f "$uc" ] && [ "$(head -n ${#IMPORTS[@]} "$uc")" = "$want" ] &&
        [ "$(grep -cxF -f <(printf '%s\n' "${IMPORTS[@]}") "$uc")" = ${#IMPORTS[@]} ]; then
        return 1
    fi
    tmp=$(mktemp "$p/chrome/.userChrome.XXXXXX") || return 1
    { printf '%s\n' "$want"; [ -f "$uc" ] && uc_user_lines "$uc"; } >"$tmp"
    cat "$tmp" >"$uc"   # keeps the file's mode
    rm -f "$tmp"
}

# Download, check and unpack ZIP into $T/NAME
fetch() { # url sha name
    curl -fsSL --retry 2 --connect-timeout 20 -o "$T/$3.zip" "$1" ||
        { warn "Waterfox: $(t 'download failed' 'indirme başarısız'): $1"; return 1; }
    echo "$2  $T/$3.zip" | sha256sum -c --quiet - >/dev/null 2>&1 ||
        { warn "Waterfox: sha256 $(t 'mismatch' 'uyuşmuyor'): $1"; return 1; }
    if ! mkdir "$T/$3" || ! unzip -q "$T/$3.zip" -d "$T/$3"; then warn "Waterfox: unzip failed: $1"; return 1; fi
}

# Build the files in $T/stage (chrome/ and chrThemes/)
stage() {
    local c d g
    for c in curl unzip sha256sum; do
        command -v "$c" >/dev/null 2>&1 || { warn "Waterfox: $c $(t 'is missing' 'yok')"; return 1; }
    done
    T=$(mktemp -d "${TMPDIR:-/tmp}/win7nux-waterfox.XXXXXX") || return 1
    fetch "$AERO_URL" "$AERO_SHA" aero || return 1
    for d in "${AERO_DIRS[@]}"; do
        [ -d "$T/aero/$d" ] || { warn "Waterfox: Aero UserChrome zip lacks $d/"; return 1; }
    done
    fetch "$GECK_URL" "$GECK_SHA" geckium || return 1
    g="$T/geckium/Profile Folder"
    [ -d "$g/chrome/utils" ] && [ -d "$g/chrThemes" ] ||
        { warn "Waterfox: Geckium zip lacks Profile Folder/chrome/utils or chrThemes"; return 1; }
    mkdir -p "$T/stage/chrome"
    cp -R "$g/chrome/." "$T/stage/chrome/"
    rm -f "$T/stage/chrome/userChrome.css"   # written by fix_userchrome
    cp -R "$g/chrThemes" "$T/stage/chrThemes"
    for d in "${AERO_DIRS[@]}"; do mkdir -p "$T/stage/chrome/$d"; cp -R "$T/aero/$d/." "$T/stage/chrome/$d/"; done
    cp "$FIX" "$T/stage/chrome/Aero/aero-titlebar-buttons.css"
}

# Paths (relative to the profile) that the staged files fill
stage_entries() {
    (cd "$T/stage" && for e in chrome/* chrome/.[!.]* chrThemes; do [ -e "$e" ] && echo "$e"; done)
}

# Undo one profile's install (state folder S); the gtk.css block is left alone
undo_profile() { # state-dir
    local s=$1 p e uc tmp
    p=$(cat "$s/profile-path")
    if [ -d "$p" ]; then
        while IFS= read -r e; do
            [ -n "$e" ] || continue
            rm -rf "${p:?}/$e"
            [ -e "$s/before/$e" ] && mkdir -p "$(dirname "$p/$e")" && mv "$s/before/$e" "$p/$e"
        done <"$s/entries"
        uc=$p/chrome/userChrome.css
        if [ -f "$uc" ]; then
            tmp=$(mktemp "$p/chrome/.userChrome.XXXXXX")
            uc_user_lines "$uc" >"$tmp"
            if grep -qx chrome/userChrome.css "$s/absent" && ! grep -q '[^[:space:]]' "$tmp"; then
                rm -f "$tmp" "$uc"
            else
                cat "$tmp" >"$uc"; rm -f "$tmp"
            fi
        fi
        rmdir "$p/chrome" 2>/dev/null
        # prefs: ours out, the previous lines (if any) back
        if [ -f "$p/user.js" ]; then
            drop_prefs "$p/user.js" "${PREFS[@]}"
            sed -i -e "s|^$OFF||" "$p/user.js"   # the user's own lines, in their place
            cat "$s/user.js.same" >>"$p/user.js" 2>/dev/null
        fi
        if [ -f "$p/prefs.js" ]; then
            drop_prefs "$p/prefs.js" "${PREFS[@]}" sidebar.revamp
            # Geckium's settings (ours and the ones it saved itself) out too
            sed -i -e '/^[[:space:]]*user_pref("Geckium\./d' "$p/prefs.js"
            cat "$s/prefs.js.prefs" "$s/prefs.js.once" >>"$p/prefs.js" 2>/dev/null
        fi
        if grep -qx user.js "$s/absent" && ! grep -q '[^[:space:]]' "$p/user.js" 2>/dev/null; then rm -f "$p/user.js"; fi
        drop_startup_cache "$p"
        info "$(t "Waterfox: Win7Nux look removed from $p" "Waterfox: Win7Nux görünümü kaldırıldı: $p")"
    fi
    rm -rf "$s"
}

do_install() { # auto
    local auto=$1 p s pid changed=0 e k id tmp
    if [ "$auto" = 1 ] && [ -e "$OFFMARK" ]; then
        info "$(t 'Waterfox: left in its own look (win7nux waterfox --undo); for the Windows 7 look: win7nux waterfox' \
            'Waterfox: kendi görünümünde bırakıldı (win7nux waterfox --undo); Windows 7 görünümü için: win7nux waterfox')"
        return 0
    fi
    if [ ! -x "$WATERFOX_DIR/waterfox" ]; then
        [ "$auto" = 1 ] && return 0
        warn "$(t "Waterfox is not installed ($WATERFOX_DIR); install the AUR package waterfox-bin (paru -S waterfox-bin)" \
            "Waterfox kurulu değil ($WATERFOX_DIR); AUR paketi waterfox-bin'i kur (paru -S waterfox-bin)")"
        return 1
    fi
    if pid=$(waterfox_pid); then
        info "$(t "Waterfox: skipped, it is running (pid $pid). Close it, then run: win7nux waterfox" \
            "Waterfox: atlandı, açık (pid $pid). Kapatıp şunu çalıştır: win7nux waterfox")"
        return 0
    fi
    if ! p=$(default_profile); then
        if ! make_profile || ! p=$(default_profile); then
            warn "$(t 'Waterfox: no profile; start Waterfox once, close it, then run: win7nux waterfox' \
                "Waterfox: profil yok; Waterfox'u bir kez açıp kapat, sonra şunu çalıştır: win7nux waterfox")"
            return 1
        fi
    fi
    [ -f "$FIX" ] || die "missing $FIX"
    s=$WSTATE/$(basename "$p")

    if [ "$(cat "$s/version" 2>/dev/null)" != "$VERSION" ] || ! [ -f "$p/chrome/Aero/Geckium.css" ] ||
        ! [ -f "$p/chrome/utils/chrome.manifest" ]; then
        stage || return 1
        mkdir -p "$p/chrome"
        # first run on this profile: keep what was there before
        if [ ! -f "$s/profile-path" ]; then
            mkdir -p "$s/before/chrome"
            : >"$s/absent"; : >"$s/entries"
            [ -e "$p/chrome/userChrome.css" ] || echo chrome/userChrome.css >>"$s/absent"
            [ -e "$p/user.js" ] || echo user.js >>"$s/absent"
            # lines the user already had exactly as ours (they are not commented out)
            grep -xF -f <(printf '%s\n' "$PREF_LINES") "$p/user.js" >"$s/user.js.same" 2>/dev/null
            for k in "${PREFS[@]}"; do grep -e "$(pref_re "$k")" "$p/prefs.js" 2>/dev/null; done >"$s/prefs.js.prefs"
            grep -e '^[[:space:]]*user_pref("Geckium\.' -e "$(pref_re sidebar.revamp)" "$p/prefs.js" \
                >"$s/prefs.js.once" 2>/dev/null
            if [ ! -f "$WSTATE/gtk.css.absent" ] && [ ! -f "$WSTATE/gtk.css.present" ]; then
                if [ -e "$GTKCSS" ]; then : >"$WSTATE/gtk.css.present"; else : >"$WSTATE/gtk.css.absent"; fi
            fi
            echo "$p" >"$s/profile-path"
        fi
        # new names: the user's files with these names go to the backup
        while IFS= read -r e; do
            grep -qxF "$e" "$s/entries" && continue
            if [ -e "$p/$e" ]; then mv "$p/$e" "$s/before/$e"; else echo "$e" >>"$s/absent"; fi
            echo "$e" >>"$s/entries"
        done < <(stage_entries)
        while IFS= read -r e; do
            rm -rf "${p:?}/$e"
            [ -e "$T/stage/$e" ] && cp -R "$T/stage/$e" "$p/$e"
        done <"$s/entries"
        echo "$VERSION" >"$s/version"
        changed=1
    fi
    if ! cmp -s "$FIX" "$p/chrome/Aero/aero-titlebar-buttons.css"; then
        cp "$FIX" "$p/chrome/Aero/aero-titlebar-buttons.css"
        changed=1
    fi
    fix_userchrome "$p" && changed=1

    # prefs: our lines replace only the same keys, every other line stays
    if [ "$(for k in "${PREFS[@]}"; do grep -e "$(pref_re "$k")" "$p/user.js" 2>/dev/null; done)" != "$PREF_LINES" ]; then
        touch "$p/user.js"
        # the user's own lines for these keys stay in place, commented out until --undo;
        # then our lines (an older copy of them) go and the current ones are appended
        tmp=$(mktemp "$p/.user.js.XXXXXX") || return 1
        awk -v off="$OFF" -v ours="$PREF_LINES" -v keys="${PREFS[*]}" '
            BEGIN { n = split(ours, o, "\n"); for (i = 1; i <= n; i++) mine[o[i]] = 1
                    m = split(keys, k, " ") }
            { for (i = 1; i <= m; i++)
                  if (index($0, "user_pref(\"" k[i] "\",") && $0 ~ /^[[:space:]]*user_pref\(/) {
                      if (!($0 in mine)) $0 = off $0
                      break
                  }
              print }' "$p/user.js" >"$tmp"
        cat "$tmp" >"$p/user.js"; rm -f "$tmp"
        drop_prefs "$p/user.js" "${PREFS[@]}"
        printf '%s\n' "$PREF_LINES" >>"$p/user.js"
        changed=1
    fi
    if ! grep -q '"Geckium\.firstRun\.complete"' "$p/prefs.js" 2>/dev/null; then
        drop_prefs "$p/prefs.js" sidebar.revamp 2>/dev/null
        printf '%s\n' "$ONCE" >>"$p/prefs.js"
        changed=1
    fi

    # Aero UserChrome's window shadow for GTK (its README, step 6), once
    if ! grep -qxF "$GTK_BEGIN" "$GTKCSS" 2>/dev/null; then
        mkdir -p "$(dirname "$GTKCSS")"
        [ -s "$GTKCSS" ] && echo >>"$GTKCSS"
        { echo "$GTK_BEGIN"; cat "$p/chrome/GTK/shadow.css"; echo "$GTK_END"; } >>"$GTKCSS"
        changed=1
    fi

    rm -f "$OFFMARK"
    if [ "$changed" = 1 ]; then
        drop_startup_cache "$p"
        info "$(t "Waterfox: Geckium + Aero UserChrome installed in $p (undo: win7nux waterfox --undo)" \
            "Waterfox: Geckium + Aero UserChrome kuruldu: $p (geri almak için: win7nux waterfox --undo)")"
    else
        info "$(t "Waterfox: Geckium + Aero UserChrome already installed in $p" "Waterfox: Geckium + Aero UserChrome zaten kurulu: $p")"
    fi
    if ! grep -qs 'utils' "$WATERFOX_DIR/config.js"; then
        info "$(t "Waterfox: Geckium also needs its loader in $WATERFOX_DIR: sudo $W7N_PREFIX/root-setup.sh waterfox" \
            "Waterfox: Geckium'un $WATERFOX_DIR içine yükleyicisi de gerekir: sudo $W7N_PREFIX/root-setup.sh waterfox")"
    fi
    # a browser theme paints over the frame; it stays the user's choice
    id=$(sed -n 's/^user_pref("extensions\.activeThemeID", "\(.*\)");$/\1/p' "$p/prefs.js" 2>/dev/null | tail -n1)
    if [ -n "$id" ] && [ "$id" != default-theme@mozilla.org ]; then
        info "$(t 'Waterfox: a browser theme paints over the Aero frame; for the Aero look pick the default theme in Add-ons > Themes' \
            'Waterfox: bir tarayıcı teması Aero çerçevesinin üstünü boyar; Aero görünümü için Eklentiler > Temalar'"'"'da varsayılan temayı seç')"
    fi
    return 0
}

do_undo() {
    local s pid tmp
    compgen -G "$WSTATE/*/profile-path" >/dev/null || { rm -rf "$WSTATE"; return 0; }
    if pid=$(waterfox_pid); then
        warn "$(t "Waterfox is running (pid $pid); close it first" "Waterfox açık (pid $pid); önce onu kapat")"
        return 1
    fi
    for s in "$WSTATE"/*/; do
        [ -f "$s/profile-path" ] && undo_profile "${s%/}"
    done
    if [ -f "$GTKCSS" ] && grep -qxF "$GTK_BEGIN" "$GTKCSS"; then
        tmp=$(mktemp "$(dirname "$GTKCSS")/.gtk.XXXXXX")
        # the block and the empty line put before it
        awk -v b="$GTK_BEGIN" -v e="$GTK_END" '
            $0 == b { skip = 1; blank = 0; next }
            skip { if ($0 == e) skip = 0; next }
            { if (blank) print ""; blank = ($0 == ""); if (!blank) print }
            END { if (blank) print "" }' "$GTKCSS" >"$tmp"
        if [ -f "$WSTATE/gtk.css.absent" ] && ! grep -q '[^[:space:]]' "$tmp"; then
            rm -f "$tmp" "$GTKCSS"
        else
            cat "$tmp" >"$GTKCSS"; rm -f "$tmp"
        fi
    fi
    rm -rf "$WSTATE"
}

case "${1:-}" in
    "") do_install 0 ;;
    --auto) do_install 1 ;;
    --undo) do_undo && mkdir -p "$(dirname "$OFFMARK")" && : >"$OFFMARK" ;;
    --uninstall) do_undo && rm -f "$OFFMARK" ;;
    *) die "usage: $0 [--auto|--undo|--uninstall]" ;;
esac
