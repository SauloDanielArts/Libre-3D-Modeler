#!/usr/bin/env bash
# Runs the 3D view inside the program without a screen.
#   tests/model3d/run-app-tests.sh <build>/bin/libre3dmodeler [shots folder]
set -u
BIN=${1:?path to the libre3dmodeler binary}
SHOTS=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
ARGS=(--batch)
[ -n "$SHOTS" ] && ARGS+=(--set "shots=$SHOTS")   # before --script
ARGS+=(--script "$HERE/app_view.js")
OUT=$(cd "$(dirname "$BIN")" && timeout 120 "./$(basename "$BIN")" "${ARGS[@]}" 2>&1)
echo "$OUT" | grep -E '^(ok|FAILED) |^done'
# UV Editing in Paint mode: the mouse paints with the program's 2D editor
OUT2=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_uv_paint.js" 2>&1)
echo "$OUT2" | grep -E '^(ok|FAILED) |^done'
echo "$OUT2" | grep -q '^done' && ! echo "$OUT2" | grep -q '^FAILED' || OUT="$OUT
FAILED uv paint"
# the same on a New 3D Model, painting a material's hidden texture layer
OUT3=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_uv_paint_material.js" 2>&1)
echo "$OUT3" | grep -E '^(ok|FAILED) |^done'
echo "$OUT3" | grep -q '^done' && ! echo "$OUT3" | grep -q '^FAILED' || OUT="$OUT
FAILED uv paint material"
# a material's own texture sprite: its tab, its frames, kept in the saved file
TMPD=$(mktemp -d)
OUT4=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD" --script "$HERE/app_material_sprite.js" 2>&1)
rm -rf "$TMPD"
echo "$OUT4" | grep -E '^(ok|FAILED) |^done'
echo "$OUT4" | grep -q '^done' && ! echo "$OUT4" | grep -q '^FAILED' || OUT="$OUT
FAILED material sprite"
# ... its own layers, made and painted in UV Editing's Paint mode
OUT5=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_material_sprite_layers.js" 2>&1)
echo "$OUT5" | grep -E '^(ok|FAILED) |^done'
echo "$OUT5" | grep -q '^done' && ! echo "$OUT5" | grep -q '^FAILED' || OUT="$OUT
FAILED material sprite layers"
# ... Texture Dilation of its sprite
OUT6=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_dilation.js" 2>&1)
echo "$OUT6" | grep -E '^(ok|FAILED) |^done'
echo "$OUT6" | grep -q '^done' && ! echo "$OUT6" | grep -q '^FAILED' || OUT="$OUT
FAILED dilation"
OUT7=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_texture_palette.js" 2>&1)
echo "$OUT7" | grep -E '^(ok|FAILED) |^done'
echo "$OUT7" | grep -q '^done' && ! echo "$OUT7" | grep -q '^FAILED' || OUT="$OUT
FAILED texture palette"
OUT8=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_uv_tools.js" 2>&1)
echo "$OUT8" | grep -E '^(ok|FAILED) |^done'
echo "$OUT8" | grep -q '^done' && ! echo "$OUT8" | grep -q '^FAILED' || OUT="$OUT
FAILED uv tools"
OUT9=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_model_layers.js" 2>&1)
echo "$OUT9" | grep -E '^(ok|FAILED) |^done'
echo "$OUT9" | grep -q '^done' && ! echo "$OUT9" | grep -q '^FAILED' || OUT="$OUT
FAILED model layers"
# closing a model with no 2D tab (Exit calls Close All Files)
TMPD2=$(mktemp -d)
OUT10=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD2" --script "$HERE/app_close.js" 2>&1)
rm -rf "$TMPD2"
echo "$OUT10" | grep -E '^(ok|FAILED) |^done'
echo "$OUT10" | grep -q '^done' && ! echo "$OUT10" | grep -q '^FAILED' || OUT="$OUT
FAILED close model"
# in the 3D view: the 2D timeline bound to the default gray sprite, then to the material sprite
OUT11=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_timeline_bind.js" 2>&1)
echo "$OUT11" | grep -E '^(ok|FAILED) |^done'
echo "$OUT11" | grep -q '^done' && ! echo "$OUT11" | grep -q '^FAILED' || OUT="$OUT
FAILED timeline bind"
# Normal/Emission maps from the material's own texture sprite, exported as files
TMPD3=$(mktemp -d)
OUT12=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD3" --script "$HERE/app_material_maps.js" 2>&1)
echo "$OUT12" | grep -E '^(ok|FAILED) |^done'
if echo "$OUT12" | grep -q '^done' && ! echo "$OUT12" | grep -q '^FAILED' && \
   grep -q 'map_Ke model_Glow.png' "$TMPD3/model.mtl" && grep -q 'map_Bump' "$TMPD3/model.mtl" && \
   [ -f "$TMPD3/model_Glow.png" ] && [ -f "$TMPD3/model_Normals.png" ]; then
  echo "ok material maps exported"
else
  OUT="$OUT
FAILED material maps"
fi
rm -rf "$TMPD3"
# the UV panel stays in UV mode unless its Mode button (or uvmode action) switches it
OUT13=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_uv_mode.js" 2>&1)
echo "$OUT13" | grep -E '^(ok|FAILED) |^done'
echo "$OUT13" | grep -q '^done' && ! echo "$OUT13" | grep -q '^FAILED' || OUT="$OUT
FAILED uv mode persistence"
# closing a 3D model with its material sprite bound (hidden editor, no tab)
TMPD4=$(mktemp -d)
OUT14=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD4" --script "$HERE/app_close_material.js" 2>&1)
echo "$OUT14" | grep -E '^(ok|FAILED) |^done'
echo "$OUT14" | grep -q '^done' && ! echo "$OUT14" | grep -q '^FAILED' || OUT="$OUT
FAILED close material"
rm -rf "$TMPD4"
# close a 3D tab (material bound) and create new files right after
TMPD6=$(mktemp -d)
OUT15=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD6" --script "$HERE/app_close_new.js" 2>&1)
echo "$OUT15" | grep -E '^(ok|FAILED) |^done'
echo "$OUT15" | grep -q '^done' && ! echo "$OUT15" | grep -q '^FAILED' || OUT="$OUT
FAILED close then new"
rm -rf "$TMPD6"
# close a fresh, never-saved 3D model (no material) and create new files right after
OUT16=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_close_fresh.js" 2>&1)
echo "$OUT16" | grep -E '^(ok|FAILED) |^done'
echo "$OUT16" | grep -q '^done' && ! echo "$OUT16" | grep -q '^FAILED' || OUT="$OUT
FAILED close fresh model"
# the open panels (UV Editing, Outliner, Camera Preview) follow the focus to the new model
OUT17=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_panels_follow.js" 2>&1)
echo "$OUT17" | grep -E '^(ok|FAILED) |^done'
echo "$OUT17" | grep -q '^done' && ! echo "$OUT17" | grep -q '^FAILED' || OUT="$OUT
FAILED panels follow focus"
# Render Animation records a video of the whole timeline (mp4 via ffmpeg, else avi)
TMPD5=$(mktemp -d)
OUT18=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --set "out=$TMPD5" --script "$HERE/app_render_video.js" 2>&1)
echo "$OUT18" | grep -E '^(ok|FAILED) |^done'
echo "$OUT18" | grep -q '^done' && ! echo "$OUT18" | grep -q '^FAILED' || OUT="$OUT
FAILED render animation video"
rm -rf "$TMPD5"
# each inserted keyframe is its own undo step (one Ctrl+Z removes one key)
OUT19=$(cd "$(dirname "$BIN")" && timeout 60 "./$(basename "$BIN")" --batch --script "$HERE/app_undo_keys.js" 2>&1)
echo "$OUT19" | grep -E '^(ok|FAILED) |^done'
echo "$OUT19" | grep -q '^done' && ! echo "$OUT19" | grep -q '^FAILED' || OUT="$OUT
FAILED undo per keyframe"
echo "$OUT" | grep -q '^done' && ! echo "$OUT" | grep -q '^FAILED' && echo "PASSED" && exit 0
echo "FAILED"; exit 1
