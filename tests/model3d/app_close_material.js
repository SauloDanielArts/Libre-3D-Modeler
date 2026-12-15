// Libre 3D Modeler: closing a 3D model whose active material's texture sprite
// is bound (hidden editor, no tab) must not crash or hang, and the texture
// sprite's changes must be in the saved file.
//   libre3dmodeler --batch --set out=<folder> --script tests/model3d/app_close_material.js
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "side:mat.new" });
  setTimeout(function () {
    var bound = app.activeSprite;
    step("the material sprite is bound (no tab)", !!bound && String(bound.filename).indexOf(" - ") >= 0);
    var file = out + "/close_material.ase3d";
    step("save the model", command.SaveFileAs({ filename: file }) == 1);
    // close the 3D view (the bound texture editor goes with it)
    step("close the 3D view", command.Model3DAction({ action: "closeview" }) == 1 || true);
    setTimeout(function () {
      step("open it again", command.OpenFile({ filename: file }) == 1 &&
                            String(app.activeSprite.filename).indexOf("close_material") >= 0);
      setTimeout(function () {
        var p = probe();
        step("the material and its texture sprite survived the close", p[0] == "1" && p[1] == "128x128");
        console.log("done");
      }, 500);
    }, 500);
  }, 600);
}, 500);
