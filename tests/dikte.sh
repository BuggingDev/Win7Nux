#!/usr/bin/env bash
# lib/dikte.sh status must answer cleanly on a machine without Dikte
# (the CI container), without installing anything.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd -P)
out=$(bash "$repo/lib/dikte.sh" status)
grep -q '^dikte:' <<<"$out"
echo "Dikte status check passed."
