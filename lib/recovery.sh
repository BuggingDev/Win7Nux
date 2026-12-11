# shellcheck shell=bash

w7n_abi_fingerprint() {
    local branch=$1
    printf '%s %s\n' "$branch" "$(pacman -Q "${W7N_ABI_PKGS[@]}" 2>/dev/null | tr '\n' ' ')"
}

w7n_aero_ready() {
    local state=$W7N_STATE/state
    [ ! -e "$state/pending-upgrade" ] &&
        [ "$(cat "$state/status" 2>/dev/null || true)" = ok ] &&
        [ "$(cat "$state/fingerprint" 2>/dev/null || true)" = "$(w7n_abi_fingerprint "Plasma/$(plasma_mm)")" ]
}

# Record only login settings Win7Nux actually changes. A user can pick
# another session while waiting for a compatible Aero build.
w7n_session_fallback() {
    local state=$W7N_STATE/state stock=/usr/share/wayland-sessions/plasma.desktop
    local marker=$state/session-fallback file group old setting replacement sddm_home key greeter=
    case "$1" in
        on)
            [ -f "$stock" ] || return 0
            if [ -d /usr/share/sddm/themes/breeze ]; then greeter=breeze; fi
            mkdir -p "$state"
            touch "$marker"
            for file in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
                [ -f "$file" ] || continue
                w7n_switch_sddm_session "$file" Autologin "$stock" "$marker" || return 1
                if [ "$(kreadconfig6 --file "$file" --group Theme --key Current)" = sddm-theme-mod ]; then
                    w7n_set_sddm_fallback "$file" Theme Current sddm-theme-mod "$greeter" "$marker" || return 1
                fi
            done
            sddm_home=$(getent passwd sddm | cut -d: -f6)
            if [ -n "$sddm_home" ] && [ -f "$sddm_home/state.conf" ]; then
                w7n_switch_sddm_session "$sddm_home/state.conf" Last "$stock" "$marker" || return 1
                chown sddm:sddm "$sddm_home/state.conf" 2>/dev/null || true
            fi
            ;;
        off)
            [ -e "$marker" ] || return 0
            while IFS=$'\t' read -r file group old setting replacement; do
                [ -f "$file" ] || continue
                # Compatibility with the marker written by earlier versions.
                group=${group:-Autologin}
                old=${old:-${ATP_SESSION_FILE##*/}}
                case "$setting" in
                    Session|Current) key=$setting ;;
                    *) key=Session; replacement=${setting:-${stock##*/}} ;;
                esac
                if [ "$(kreadconfig6 --file "$file" --group "$group" --key "$key")" = "$replacement" ]; then
                    kwriteconfig6 --file "$file" --group "$group" --key "$key" -- "$old" || return 1
                    if [ "$group" = Last ]; then chown sddm:sddm "$file" 2>/dev/null || true; fi
                fi
            done <"$marker"
            rm -f "$marker"
            ;;
    esac
}

w7n_switch_sddm_session() {
    local file=$1 group=$2 stock=$3 marker=$4 old replacement
    old=$(kreadconfig6 --file "$file" --group "$group" --key Session) || return 1
    case "$old" in
        "$ATP_SESSION_FILE") replacement=$stock ;;
        "${ATP_SESSION_FILE##*/}") replacement=${stock##*/} ;;
        *) return 0 ;;
    esac
    w7n_set_sddm_fallback "$file" "$group" Session "$old" "$replacement" "$marker"
}

w7n_set_sddm_fallback() {
    local file=$1 group=$2 key=$3 old=$4 replacement=$5 marker=$6
    printf '%s\t%s\t%s\t%s\t%s\n' "$file" "$group" "$old" "$key" "$replacement" >>"$marker"
    kwriteconfig6 --file "$file" --group "$group" --key "$key" -- "$replacement"
}
