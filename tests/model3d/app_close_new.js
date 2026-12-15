// Libre 3D Modeler: after closing a 3D model's tab, creating a new file (a new
// 3D model or a plain sprite) must work - no crash, no hang.
//   libre3dmodeler --batch --script tests/model3d/app_close_new.js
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
    step("material created and bound", probe()[0] == "1");
    step("save the model", command.SaveFileAs({ filename: "C:/Users/saulo/AppData/Local/Temp/opencode/close_new.ase3d" }) == 1);
    command.Model3DAction({ action: "closeview" });
    setTimeout(function () {
      step("create a new 3D model after closing", command.NewModel3D() == 1);
      setTimeout(function () {
        step("the new model is active", !!app.activeSprite && app.activeSprite.width == 128);
        command.Model3DAction({ action: "selectall" });
        command.Model3DAction({ action: "side:mat.new" });
        setTimeout(function () {
          step("a material works in the new model", probe()[0] == "1");
          step("save the second model", command.SaveFileAs({ filename: "C:/Users/saulo/AppData/Local/Temp/opencode/close_new2.ase3d" }) == 1);
          command.Model3DAction({ action: "closeview" });
          setTimeout(function () {
            step("create a plain sprite after closing", command.NewFile({ filename: "C:/Users/saulo/AppData/Local/Temp/opencode/plain.ase", width: "32", height: "32" }) == 1);
            step("the plain sprite is active", !!app.activeSprite);
            console.log("done");
          }, 500);
        }, 500);
      }, 500);
    }, 600);
  }, 600);
}, 500);
