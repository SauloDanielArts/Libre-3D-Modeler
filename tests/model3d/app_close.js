// Libre 3D Modeler: closing a new 3D model without a screen. Its sprite has no
// 2D tab, so Close All Files (used by Exit) must still close its document.
//   libre3dmodeler --batch --script tests/model3d/app_close.js
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
var file = (out ? out : "/tmp") + "/close_test.ase";
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  step("the model is the active sprite", app.activeSprite != null);
  // a saved model closes without the save dialog (which needs a screen)
  step("save the model", command.SaveFileAs({ filename: file }) == 1);
  command.Model3DAction({ action: "closeview" });
  setTimeout(function () {
    step("Close All Files closes the model with no 2D tab", app.activeSprite == null);
    console.log("done");
  }, 400);
}, 400);
