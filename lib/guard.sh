#!/usr/bin/env bash
# Record the transition before pacman can replace any desktop libraries.
set -uo pipefail

HERE=$(dirname "$(readlink -f "$0")")
. "$HERE/common.sh"
. "$HERE/recovery.sh"

st=$W7N_STATE/state
[ -s "$st/fingerprint" ] || exit 0

touch "$st/pending-upgrade" "$st/needs-rebuild" || exit 1
w7n_session_fallback on || warn "$(t 'Check the Plasma session on the login screen.' 'Giriş ekranında Plasma oturumunu kontrol et.')"
exit 0
