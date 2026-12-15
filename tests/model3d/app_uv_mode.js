// Libre 3D Modeler: the UV Editing panel's mode only changes through its Mode
// button (or the explicit uvmode action): assigning/selecting a material must
// not switch it from UV to Paint, and it always opens in UV mode.
//   libre3dmodeler --batch --script tests/model3d/app_uv_mode.js
// uvprobe answers "none" in UV mode (no paint editor) and coordinates in Paint.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function uvprobe() {
  command.Model3DAction({ action: "uvprobe" });
  return String(storage.get("uvprobe"));
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  step("open UV Editing in UV mode", command.Model3DAction({ action: "uvmode:uv" }) == 1);
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "sidetab:mat" });
  command.Model3DAction({ action: "side:mat.new" });
  setTimeout(function () {
    step("assigning a material does not switch to Paint", uvprobe() == "none");
    step("the explicit mode action still switches to Paint",
         command.Model3DAction({ action: "uvmode:paint" }) == 1);
    setTimeout(function () {
      step("Paint mode shows its editor", uvprobe() != "none");
      step("and back to UV by the explicit action",
           command.Model3DAction({ action: "uvmode:uv" }) == 1);
      setTimeout(function () {
        step("UV mode has no paint editor again", uvprobe() == "none");
        console.log("done");
      }, 400);
    }, 600);
  }, 600);
}, 500);
