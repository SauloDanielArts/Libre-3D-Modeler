// Libre 3D Modeler: each inserted keyframe is its own undo step - one Undo
// removes only the last key, never every key of the timeline at once.
//   libre3dmodeler --batch --script tests/model3d/app_undo_keys.js
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
function poseKeys() { return Number(probe()[8]); }
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "animmode:pose" });
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "tl:first" });
  setTimeout(function () {
    command.Model3DAction({ action: "side:an.key" });
    step("key at frame 1", poseKeys() == 1);
    command.Model3DAction({ action: "tl:next" });
    command.Model3DAction({ action: "tl:next" });
    setTimeout(function () {
      command.Model3DAction({ action: "side:an.key" });
      step("key at frame 3", poseKeys() == 2);
      command.Model3DAction({ action: "tl:next" });
      command.Model3DAction({ action: "tl:next" });
      setTimeout(function () {
        command.Model3DAction({ action: "side:an.key" });
        step("key at frame 5", poseKeys() == 3);
        step("undo once", command.Undo() == 1);
        setTimeout(function () {
          step("only the last key went", poseKeys() == 2);
          console.log("done");
        }, 400);
      }, 400);
    }, 400);
  }, 400);
}, 500);
