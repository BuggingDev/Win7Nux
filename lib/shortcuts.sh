# shellcheck shell=bash
# Win7Nux: the Windows 7 Win-key shortcuts, all in one table. Sourced by
# apply-user.sh (writes kglobalshortcutsrc for the next session and, when a
# session is running, also sets the keys live) and first-login.sh (sets them
# live once per login after apply-user.sh). The behaviours KWin lacks come from
# the Win7Nux KWin script (config/kwin/win7nux-keys, "Win7Nux ..." actions).
#
# Fields: component|action|keys|friendly name
#   component: a kglobalaccel component (kwin, ...) or services/<file>.desktop
#   keys: "none", or several separated by a tab (\t)
# Entries with keys "none" free a KDE key Windows 7 uses otherwise; they are
# applied first so the keys are free for the entries after them.
W7N_SHORTCUTS=(
    "kwin|Win7Nux Snap Layouts|Meta+Z|Snap layouts and groups"
    # Alt+Tab: Aero thumbnails; Win+Tab: Flip 3D (Windows 7)
    "kwin|Walk Through Windows|Alt+Tab|Walk Through Windows"
    "kwin|Walk Through Windows (Reverse)|Alt+Shift+Tab|Walk Through Windows (Reverse)"
    "kwin|Walk Through Windows Alternative|Meta+Tab|Walk Through Windows Alternative"
    "kwin|Walk Through Windows Alternative (Reverse)|Meta+Shift+Tab|Walk Through Windows Alternative (Reverse)"
    # Win+Up maximizes, Win+Down restores or minimizes: KDE's top/bottom quick tiles go
    "kwin|Window Quick Tile Top|none|Quick Tile Window to the Top"
    "kwin|Window Quick Tile Bottom|none|Quick Tile Window to the Bottom"
    # Win+Up: maximize (never restores, unlike KWin's toggle); a snapped window too
    "kwin|Win7Nux Maximize|Meta+Up|Maximize Window (Windows 7)"
    # Win+Down: a maximized or snapped window is restored, a restored one minimized
    "kwin|Win7Nux Restore or Minimize|Meta+Down|Restore or Minimize Window (Windows 7)"
    # Win+Shift+Up: stretch the window to the top and bottom of the screen
    "kwin|Win7Nux Maximize Vertically|Meta+Shift+Up|Maximize Window Vertically (Windows 7)"
    # Win+Shift+Left/Right: move the window to the other monitor (KDE's default keys)
    "kwin|Window to Previous Screen|Meta+Shift+Left|Move Window to Previous Screen"
    "kwin|Window to Next Screen|Meta+Shift+Right|Move Window to Next Screen"
    # Win+Space: Aero Peek, look through all windows at the desktop. KWin's Show
    # Desktop is AeroThemePlasma's peek look (glass outlines). Windows 7 peeks
    # while the keys are held; KWin only sees the press, so press again (or
    # click) to end it. It leaves Meta+D first, for the line after it.
    "kwin|Show Desktop|Meta+Space|Peek at Desktop"
    # Win+D: show the desktop, as the Show desktop button does (AeroThemePlasma's
    # button minimizes all windows and restores them on the next click)
    "kwin|MinimizeAll|Meta+D\tMeta+Shift+D|Minimize all windows"
    # Win+M: minimize all windows; Win+Shift+M: restore them (undo Minimize All)
    "kwin|Win7Nux Minimize All|Meta+M|Minimize All Windows (Windows 7)"
    "kwin|Win7Nux Undo Minimize All|Meta+Shift+M|Undo Minimize All (Windows 7)"
    # Win+Home: Aero Shake, minimize all but the active window; again restores them
    # (KWin's own MinimizeAll script, which AeroThemePlasma's setup enables)
    "kwin|minimizeAllOthers|Meta+Home\tMeta+Shift+O|Minimize all other windows"
    # Win+Esc: leave the magnifier (KWin zoom back to actual size)
    "kwin|view_actual_size|Meta+0\tMeta+Esc|Zoom to Actual Size"
    # Win+T is the taskbar in Windows 7, Win+G the gadgets: KDE's tile editor
    # and grid view lose them
    "kwin|Edit Tiles|none|Toggle Tiles Editor"
    "kwin|Grid View|none|Toggle Grid View"
    # Win+P: choose the presentation display mode (Plasma's display switcher)
    "services/org.kde.kscreen.desktop|ShowOSD|Display\tMeta+P|Switch Display"
    # Win+L: lock the screen (KDE's ksmserver action, kept explicit so a
    # shortcuts reset does not lose it; Screensaver cannot be encoded by
    # w7n_keycode, so this entry applies from the file on the next login)
    "ksmserver|Lock Session|Meta+L\tScreensaver|Lock Session"
    # Win+U: the Ease of Access Center, with KDE accessibility as its fallback
    "services/kcm_access.desktop|_launch|none|Accessibility"
    "services/win7nux-system.desktop|Accessibility|Meta+U|Ease of Access Center"
    # Win+F: search; the Start menu with its search box, as the Win key alone opens it
    "services/win7nux-search.desktop|_launch|Meta+F|Search"
    # Windows 10's virtual desktops: Ctrl+Win+Left/Right go to the desktop on the
    # left or right (KDE's default keys), Ctrl+Win+D adds a desktop and goes to it,
    # Ctrl+Win+F4 closes the one you are on (Win7Nux's KWin script, win7nux-desktops)
    "kwin|Switch One Desktop to the Left|Meta+Ctrl+Left|Switch One Desktop to the Left"
    "kwin|Switch One Desktop to the Right|Meta+Ctrl+Right|Switch One Desktop to the Right"
    "kwin|Win7Nux New Desktop|Meta+Ctrl+D|New Virtual Desktop (Windows 10)"
    "kwin|Win7Nux Close Desktop|Meta+Ctrl+F4|Close Virtual Desktop (Windows 10)"
    # Win+Shift: the Command Prompt in the folder that has the focus in Explorer
    # (win7nux-cmd-here). It fires when both are let go with no key between, so
    # Win+Shift+Up and the like stay as they are, and the Win key alone still
    # opens the Start menu.
    "services/win7nux-cmd-here.desktop|_launch|Meta+Shift|Open Command Prompt Here"
)
# Win+E: Explorer on Computer, only with Explorer installed (Dolphin's Meta+E
# goes, while Dolphin is there at all)
if [ -x /usr/local/bin/explorer ]; then
    [ -f /usr/share/applications/org.kde.dolphin.desktop ] &&
        W7N_SHORTCUTS+=("services/org.kde.dolphin.desktop|_launch|none|Dolphin")
    W7N_SHORTCUTS+=(
        "services/linux-explorer.desktop|_launch|Meta+E|File Explorer"
        # Win+R: the Run box (explorer --run); Spectacle keeps only Meta+Shift+R
        # for recording a region, and it comes first so Meta+R is free
        "services/org.kde.spectacle.desktop|RecordRegion|Meta+Shift+R|Record Rectangular Region"
        "services/win7nux-run.desktop|_launch|Meta+R|Run"
        # Win+Pause: System in the Control Panel (Explorer's System page)
        "services/win7nux-system.desktop|_launch|Meta+Pause|System"
    )
fi

# Qt key code of one key sequence ("Meta+Shift+Up"); empty for unknown keys
w7n_keycode() {
    local code=0 part
    local IFS=+
    for part in $1; do
        case "$part" in
            Meta) code=$((code | 0x10000000)) ;;
            Ctrl) code=$((code | 0x04000000)) ;;
            Alt) code=$((code | 0x08000000)) ;;
            Shift) code=$((code | 0x02000000)) ;;
            Esc) code=$((code | 0x01000000)) ;;
            Tab) code=$((code | 0x01000001)) ;;
            Pause) code=$((code | 0x01000008)) ;;
            Home) code=$((code | 0x01000010)) ;;
            Left) code=$((code | 0x01000012)) ;;
            Up) code=$((code | 0x01000013)) ;;
            Right) code=$((code | 0x01000014)) ;;
            Down) code=$((code | 0x01000015)) ;;
            Space) code=$((code | 0x20)) ;;
            [A-Z0-9]) code=$((code | $(printf '%d' "'$part"))) ;;
            *) return 1 ;;
        esac
    done
    echo "$code"
}

# For the next session: kglobalshortcutsrc (a running kglobalaccel keeps its
# own copy in memory, so w7n_shortcuts_live sets the same keys in it)
w7n_shortcuts_file() {
    local e comp action keys name old def
    for e in "${W7N_SHORTCUTS[@]}"; do
        IFS='|' read -r comp action keys name <<<"$e"
        keys=${keys//\\t/$'\t'}
        if [ "${comp%%/*}" = services ]; then
            kwriteconfig6 --file kglobalshortcutsrc --group services --group "${comp#services/}" \
                --key "$action" -- "$keys" 2>/dev/null
        else
            # keep KDE's default (second field) so "Defaults" in System Settings still means KDE's
            old=$(kreadconfig6 --file kglobalshortcutsrc --group "$comp" --key "$action" 2>/dev/null)
            def=$(cut -d, -f2 <<<"$old")
            [ -n "$old" ] && [ -n "$def" ] || def=$keys
            kwriteconfig6 --file kglobalshortcutsrc --group "$comp" --key "$action" -- "$keys,$def,$name" 2>/dev/null
        fi
    done
    return 0
}

# Live, in the running kglobalaccel (needs a session; actions that are not
# registered yet are skipped by kglobalaccel and come from the file next time)
w7n_shortcuts_live() {
    busctl --user status org.kde.kglobalaccel >/dev/null 2>&1 || return 0
    local pass e comp action keys name k code args ok
    local kga=(busctl --user call org.kde.kglobalaccel /kglobalaccel org.kde.KGlobalAccel)
    for pass in free set; do
        for e in "${W7N_SHORTCUTS[@]}"; do
            IFS='|' read -r comp action keys name <<<"$e"
            if [ "$keys" = none ]; then [ "$pass" = free ] || continue; else [ "$pass" = set ] || continue; fi
            # A launcher kglobalaccel has not read yet, one installed during
            # this session, is made known as System Settings adds one: an
            # action registered and dropped again makes it read the file
            if [ "${comp%%/*}" = services ] && [ "$keys" != none ] &&
                ! "${kga[@]}" getComponent s "${comp#services/}" >/dev/null 2>&1; then
                "${kga[@]}" doRegister as 4 "${comp#services/}" "" "" "" >/dev/null 2>&1
                "${kga[@]}" unRegister as 4 "${comp#services/}" "" "" "" >/dev/null 2>&1
            fi
            comp=${comp#services/}
            args=()
            ok=1
            if [ "$keys" != none ]; then
                while IFS= read -r k; do
                    [ -n "$k" ] || continue
                    if code=$(w7n_keycode "$k"); then args+=(4 "$code" 0 0 0); else ok=0; fi
                done < <(printf '%b\n' "$keys" | tr '\t' '\n')
            fi
            [ "$ok" = 1 ] || continue   # a key this table cannot encode (e.g. Display): file only
            "${kga[@]}" setForeignShortcutKeys 'asa(ai)' 4 "$comp" "$action" "$comp" "$name" \
                $((${#args[@]} / 5)) "${args[@]}" >/dev/null 2>&1
        done
    done
    return 0
}
