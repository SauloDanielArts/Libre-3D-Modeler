#!/usr/bin/env bash
# Exports and imports 3D models inside the program without a screen.
#   tests/model3d/run-import-export-tests.sh <build>/bin/libre3dmodeler
set -u
BIN=${1:?path to the libre3dmodeler binary}
HERE=$(cd "$(dirname "$0")" && pwd)
OUTDIR=$(mktemp -d)
# a skeleton without a mesh (text FBX): Hips and Spine, the spine bends in 1 s at 24 fps
cat > "$OUTDIR/rig.fbx" <<'FBX'
GlobalSettings:  {
	Properties70:  {
		P: "UnitScaleFactor", "double", "Number", "",100
		P: "TimeMode", "enum", "", "",11
	}
}
Objects:  {
	Model: 1, "Model::Hips", "LimbNode" {
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",0,0.5,0
		}
	}
	Model: 2, "Model::Spine", "LimbNode" {
		Properties70:  {
			P: "Lcl Translation", "Lcl Translation", "", "A",0,0.5,0
		}
	}
	AnimationStack: 10, "AnimStack::Armature|Bend", "" {
	}
	AnimationLayer: 11, "AnimLayer::Base", "" {
	}
	AnimationCurveNode: 12, "AnimCurveNode::R", "" {
	}
	AnimationCurve: 13, "AnimCurve::", "" {
		KeyTime: *2 {
			a: 0,46186158000
		}
		KeyValueFloat: *2 {
			a: 0,90
		}
	}
}
Connections:  {
	C: "OO",1,0
	C: "OO",2,1
	C: "OO",11,10
	C: "OO",12,11
	C: "OP",12,2, "Lcl Rotation"
	C: "OP",13,12, "d|Z"
}
FBX
OUT=$(cd "$(dirname "$BIN")" && timeout 120 "./$(basename "$BIN")" --batch --set "out=$OUTDIR" \
      --script "$HERE/app_import_export.js" 2>&1)
echo "$OUT" | grep -E '^(ok|FAILED|error:|Exported|Imported) |^done'
fail=0
for f in model.gltf model.glb model.fbx model.dae model.obj model.mtl model.png model.stl model.ply plain.glb selected.gltf; do
  if [ -s "$OUTDIR/$f" ]; then echo "ok wrote $f"; else echo "FAILED wrote $f"; fail=1; fi
done
grep -q '"animations"\|"images"' "$OUTDIR/plain.glb" && { echo "FAILED plain.glb has no texture"; fail=1; }
[ "$(echo "$OUT" | grep -c '^Imported')" -ge 6 ] || { echo "FAILED every import reported"; fail=1; }
echo "$OUT" | grep -q "24 new frame(s) from rig.fbx" || { echo "FAILED the 3D animation gets the frames of the skeleton (25)"; fail=1; }
rm -rf "$OUTDIR"
echo "$OUT" | grep -q '^done' && ! echo "$OUT" | grep -q '^FAILED\|^error:' && [ $fail = 0 ] && echo "PASSED" && exit 0
echo "FAILED"; exit 1
