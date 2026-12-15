// Libre 3D Modeler: the open panels (UV Editing, Outliner, Camera Preview) follow
// the focus: switching to another 3D model rebinds them to the new project
// instead of still showing the previous one.
//   libre3dmodeler --batch --script tests/model3d/app_panels_follow.js
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function panelprobe() {
  command.Model3DAction({ action: "panelprobe" });
  return String(storage.get("panelprobe")).split(",");
}
step("new 3D model A", command.NewModel3D() == 1);
setTimeout(function () {
  command.Model3DAction({ action: "uvmode:paint" });
  command.Model3DOutliner();
  command.Model3DCameraPreview();
  setTimeout(function () {
    var a = panelprobe();
    step("A owns its three panels", a[0] == "1" && a[1] == "1" && a[2] == "1");
    step("new 3D model B", command.NewModel3D() == 1);
    setTimeout(function () {
      var b = panelprobe();
      step("the panels followed the focus to B", b[0] == "1" && b[1] == "1" && b[2] == "1");
      command.Model3DAction({ action: "closeview" });
      setTimeout(function () {
        var back = panelprobe();
        step("closing B closed its panels (A owns none)", back[0] == "0" && back[1] == "0" && back[2] == "0");
        console.log("done");
      }, 600);
    }, 600);
  }, 600);
}, 600);
