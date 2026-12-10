# shellcheck shell=bash

w7n_abi_fingerprint() {
    local branch=$1
    printf '%s %s\n' "$branch" "$(pacman -Q "${W7N_ABI_PKGS[@]}" 2>/dev/null | tr '\n' ' ')"
}

# Record only login settings Win7Nux actually changes. A user can pick
# another session while waiting for a compatible Aero build.
w7n_session_fallback() {
    local state=$W7N_STATE/state stock=/usr/share/wayland-sessions/plasma.desktop
    local marker=$state/session-fallback file group key old replacement sddm_home
    case "$1" in
        on)
            [ -f "$stock" ] || return 0
            mkdir -p "$state"
            touch "$marker"
            for file in /etc/sddm.conf.d/*.conf /etc/sddm.conf; do
                [ -f "$file" ] || continue
                w7n_switch_sddm_session "$file" Autologin "$stock" "$marker"
            done
            sddm_home=$(getent passwd sddm | cut -d: -f6)
            if [ -n "$sddm_home" ] && [ -f "$sddm_home/state.conf" ]; then
                w7n_switch_sddm_session "$sddm_home/state.conf" Last "$stock" "$marker"
                chown sddm:sddm "$sddm_home/state.conf" 2>/dev/null || true
            fi
            ;;
        off)
            [ -e "$marker" ] || return 0
            while IFS=$'\t' read -r file group old replacement; do
                [ -f "$file" ] || continue
                # Compatibility with the marker written by earlier versions.
                group=${group:-Autologin}
                old=${old:-${ATP_SESSION_FILE##*/}}
                replacement=${replacement:-${stock##*/}}
                if [ "$(kreadconfig6 --file "$file" --group "$group" --key Session)" = "$replacement" ]; then
                    kwriteconfig6 --file "$file" --group "$group" --key Session -- "$old" || return 1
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
    printf '%s\t%s\t%s\t%s\n' "$file" "$group" "$old" "$replacement" >>"$marker"
    kwriteconfig6 --file "$file" --group "$group" --key Session -- "$replacement"
}
