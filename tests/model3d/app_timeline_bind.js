// Libre 3D Modeler: in the 3D view, the 2D timeline edits the bound sprite --
// the model's own (default gray) sprite with no material, or the selected
// material's own texture sprite when a material is assigned, even with no
// texture tab open. On the default gray texture the 2D frame commands are off.
//   libre3dmodeler --batch --script tests/model3d/app_timeline_bind.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
// the model document's filename is plain ("Model-0001"); a material texture
// document's filename carries the material name ("Model-0001 - <material>")
function isMaterialBound(sprite) {
  return String(sprite.filename).indexOf(" - ") >= 0;
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var model = app.activeSprite;
  step("the 3D view starts bound to the model sprite", !isMaterialBound(model) && probe()[5] == "0");
  // default gray: the 2D timeline commands are blocked in the 3D context
  step("New Frame is blocked on the default gray texture", command.NewFrame() == 0 && probe()[6] == "1");
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "sidetab:mat" });
  command.Model3DAction({ action: "side:mat.new" });
  // wait for a few view ticks: the bound editor must follow the new material
  setTimeout(function () {
    step("the 2D timeline bound switches to the material sprite (no tab opened)",
         isMaterialBound(app.activeSprite) && probe()[5] == "0");
    step("New Frame now edits the material sprite", command.NewFrame() == 1);
    setTimeout(function () {
      step("the model sprite keeps its single frame", probe()[6] == "1");
      step("the material sprite has the new frame", probe()[2] == "2");
      step("the bound sprite shows 2 frames", app.activeSprite.totalFrames == 2);
      // I with the Material tab open still keys the pose (and the art frame), in Pose Mode
      var poseKeys = Number(probe()[8]);
      command.Model3DAction({ action: "animmode:pose" });
      command.Model3DAction({ action: "side:an.key" });
      step("I keys the pose after assigning a material", Number(probe()[8]) == poseKeys + 1);
      console.log("done");
    }, 400);
  }, 600);
}, 500);
