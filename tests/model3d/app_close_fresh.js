// Libre 3D Modeler: closing a freshly created 3D model (never saved, no
// material) must not take the program down, and creating files right after
// must work. Regression test: the document was destroyed before its tab was
// removed, so updating the tabs read the freed document (crash on close).
//   libre3dmodeler --batch --script tests/model3d/app_close_fresh.js
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  step("the model is the active sprite", !!app.activeSprite);
  command.Model3DAction({ action: "closeview" });
  setTimeout(function () {
    step("closed without saving", !app.activeSprite);
    step("create a new 3D model after closing", command.NewModel3D() == 1);
    setTimeout(function () {
      step("the new model is active", !!app.activeSprite);
      command.Model3DAction({ action: "closeview" });
      setTimeout(function () {
        step("closed again without saving", !app.activeSprite);
        step("create a plain sprite after closing", command.NewFile({ width: "32", height: "32" }) == 1);
        step("the plain sprite is active", !!app.activeSprite);
        console.log("done");
      }, 600);
    }, 600);
  }, 600);
}, 600);
