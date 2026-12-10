#!/usr/bin/env bash
# Exercise the native hooks and rollback with an isolated package database,
# SDDM configuration, and installation destination.
set -euo pipefail

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export W7N_FIXTURE=$work
export LC_ALL=C.UTF-8
export PATH=$work/bin:$PATH
mkdir -p "$work"/{bin,lib,state/state,sddm,etc/sddm.conf.d,usr/share/wayland-sessions,usr/share/sddm/themes/breeze,prefix}

cp "$repo/lib/common.sh" "$work/lib/"
cat >>"$work/lib/common.sh" <<'EOF'
W7N_STATE=$W7N_FIXTURE/state
W7N_LOG_DIR=$W7N_FIXTURE/log
W7N_PREFIX=$W7N_FIXTURE/prefix
W7N_ABI_PKGS=(plasma-workspace qt6-base)
ATP_SESSION_FILE=$W7N_FIXTURE/usr/share/wayland-sessions/aerothemeplasma.desktop
ATP_COMPONENTS=("desktop|example.invalid|d||")
EOF
for script in recovery guard build-atp; do
    sed -e "s|/etc/sddm.conf|$work/etc/sddm.conf|g" \
        -e "s|/usr/share/wayland-sessions/plasma.desktop|$work/usr/share/wayland-sessions/plasma.desktop|g" \
        -e "s|/usr/share/sddm/themes/breeze|$work/usr/share/sddm/themes/breeze|g" \
        -e "s|/var/lib/pacman/db.lck|$work/pacman.lock|g" \
        -e 's|"/\$d/"|"\$W7N_FIXTURE/\$d/"|g' \
        -e 's%\[ -e "\$f" \] || \[ -L "\$f" \]%[ -e "$W7N_FIXTURE$f" ] || [ -L "$W7N_FIXTURE$f" ]%' \
        -e 's|rm -f "\$f"|rm -f "$W7N_FIXTURE$f"|' \
        "$repo/lib/$script.sh" >"$work/lib/$script.sh"
done

cat >"$work/bin/pacman" <<'EOF'
#!/usr/bin/env bash
case $1 in
    -Q)
        printf 'plasma-workspace %s\n' "$(cat "$W7N_FIXTURE/version")"
        if [ "$#" -gt 2 ]; then printf 'qt6-base 6.12.1-1\n'; fi
        ;;
    -Si) printf 'Version : %s\n' "$(cat "$W7N_FIXTURE/available")" ;;
    -Ql|-Qlq) exit 0 ;;
    *) exit 2 ;;
esac
EOF
cat >"$work/bin/git" <<'EOF'
#!/usr/bin/env bash
if [ "$1" = ls-remote ]; then
    cat "$W7N_FIXTURE/branches"
    exit 0
fi
exit 1
EOF
cat >"$work/bin/id" <<'EOF'
#!/usr/bin/env bash
case "$1" in -u) echo 0 ;; *) /usr/bin/id "$@" ;; esac
EOF
cat >"$work/bin/getent" <<'EOF'
#!/usr/bin/env bash
printf 'sddm:x:1000:1000::%s:/usr/bin/bash\n' "$W7N_FIXTURE/sddm"
EOF
cat >"$work/bin/systemctl" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$*" >>"$W7N_FIXTURE/queued"
EOF
chmod +x "$work/bin/"*

read_session() { kreadconfig6 --file "$1" --group "$2" --key Session; }
auto=$work/etc/sddm.conf.d/test.conf
last=$work/sddm/state.conf
st=$work/state/state
touch "$work/usr/share/wayland-sessions/plasma.desktop"
printf '[Autologin]\nSession=aerothemeplasma.desktop\n[Theme]\nCurrent=sddm-theme-mod\n' >"$auto"
printf '[Last]\nSession=%s\n' "$work/usr/share/wayland-sessions/aerothemeplasma.desktop" >"$last"
printf '%s\n' 6.8.4-1 >"$work/version"
printf '%s\n' 6.9.0-1 >"$work/available"
printf '0123\trefs/heads/Plasma/6.8\n' >"$work/branches"

! grep -q '^AbortOnFail' "$repo/system/10-win7nux-guard.hook"
bash "$work/lib/guard.sh"
test "$(read_session "$auto" Autologin)" = plasma.desktop
test "$(read_session "$last" Last)" = "$work/usr/share/wayland-sessions/plasma.desktop"
test "$(kreadconfig6 --file "$auto" --group Theme --key Current)" = breeze

# A change to the selected login while waiting must survive restoration.
kwriteconfig6 --file "$last" --group Last --key Session other.desktop
(
    . "$work/lib/common.sh"
    . "$work/lib/recovery.sh"
    w7n_session_fallback off
)
test "$(read_session "$auto" Autologin)" = aerothemeplasma.desktop
test "$(read_session "$last" Last)" = other.desktop
test "$(kreadconfig6 --file "$auto" --group Theme --key Current)" = sddm-theme-mod

previous=$work/state/previous
mkdir -p "$previous/state" "$previous/stage/desktop/usr/share/win7nux-release-test"
printf 'previous working build\n' >"$previous/stage/desktop/usr/share/win7nux-release-test/build"
(
    . "$work/lib/common.sh"
    . "$work/lib/recovery.sh"
    w7n_abi_fingerprint Plasma/6.8
) >"$previous/state/fingerprint"
cp "$previous/state/fingerprint" "$st/fingerprint"
printf 'Plasma/6.8\n' >"$previous/state/branch"
cp "$previous/state/branch" "$st/branch"

# On a supported ABI the snapshot is restored without contacting upstream.
bash "$work/lib/build-atp.sh" --rollback
test "$(cat "$work/usr/share/win7nux-release-test/build")" = 'previous working build'
test "$(cat "$st/status")" = ok
: >"$work/branches"
bash "$work/lib/build-atp.sh" --force
test "$(cat "$st/status")" = ok
test -f "$work/usr/share/win7nux-release-test/build"

printf '%s\n' 6.9.0-1 >"$work/version"
bash "$work/lib/build-atp.sh" --hook
test "$(cat "$work/queued")" = 'start --no-block win7nux-heal.service'
test "$(cat "$st/status")" = fallback
test -f "$st/needs-rebuild"
test "$(read_session "$auto" Autologin)" = plasma.desktop
test "$(kreadconfig6 --file "$auto" --group Theme --key Current)" = breeze
test ! -e "$work/usr/share/win7nux-release-test/build"
if bash "$work/lib/build-atp.sh" --rollback || bash "$work/lib/build-atp.sh" --sync; then
    printf '%s\n' "An incompatible build was accepted" >&2
    exit 1
fi
bash "$work/lib/build-atp.sh" --heal
test "$(cat "$st/status")" = fallback
test -f "$st/needs-rebuild"
printf '%s\n' 'Native maintenance smoke test passed.'
