#!/usr/bin/env bash
# Runs the Brush Manager inside the program without a screen.
#   tests/brushes/run-brush-tests.sh <build>/bin/libre3dmodeler [shots folder]
set -u
BIN=${1:?path to the libre3dmodeler binary}
SHOTS=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
ARGS=(--batch)
[ -n "$SHOTS" ] && ARGS+=(--set "shots=$SHOTS")   # before --script
ARGS+=(--script "$HERE/app_brushes.js")
OUT=$(cd "$(dirname "$BIN")" && timeout 120 "./$(basename "$BIN")" "${ARGS[@]}" 2>&1)
echo "$OUT" | grep -E '^(ok|FAILED) |^done'
echo "$OUT" | grep -q '^done' && ! echo "$OUT" | grep -q '^FAILED' && echo "PASSED" && exit 0
echo "FAILED"; exit 1
