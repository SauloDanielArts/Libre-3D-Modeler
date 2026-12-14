// Libre 3D Modeler: no new layers in a 3D model's own sprite, without a screen. Its faces without
// a material use the default gray material, which is not painted: the art goes into the
// materials' own sprites, where New Layer works.
//   libre3dmodeler --batch --script tests/model3d/app_model_layers.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var model = app.activeSprite;
  // texprobe ends with the 2D tab flag (0: none), whatever the number of fields
  step("the default gray material opens no 2D tab", probe().slice(-1)[0] == "0");
  var n = model.layerCount;
  command.NewLayer();
  command.NewLayerSet();
  command.DuplicateLayer();
  step("no new layer in the model's sprite (the default material)", app.activeSprite.layerCount == n);
  command.Model3DAction({ action: "side:mat.new" });
  command.Model3DAction({ action: "side:mat.editSprite" });
  setTimeout(function () {
    var m = app.activeSprite.layerCount;
    command.NewLayer();
    step("New Layer works in a material's sprite", app.activeSprite.layerCount == m + 1);
    step("the model's sprite still has no 2D tab", probe().slice(-1)[0] == "0");
    step("a plain sprite", command.NewFile({ width: "32", height: "32" }) == 1);
    var k = app.activeSprite.layerCount;
    command.NewLayer();
    step("New Layer works in a plain sprite", app.activeSprite.layerCount == k + 1);
    console.log("done");
  }, 100);
}, 100);
