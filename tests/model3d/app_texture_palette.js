// Libre 3D Modeler: a material's texture sprite keeps the user's palette, without a screen. Its
// palette is the one the program shows (not one made from the colors of its art), so making its
// tab or the UV editor the active sprite (an undo there) keeps the colors in the color bar.
//   libre3dmodeler --batch --script tests/model3d/app_texture_palette.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function colors(pal) {
  var list = [];
  for (var i = 0; i < pal.length; ++i) list.push(pal.get(i));
  return list.join(",");
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var model = colors(app.activeSprite.palette);
  step("the model has a palette", app.activeSprite.palette.length > 8);
  command.Model3DAction({ action: "side:mat.new" });
  command.Model3DAction({ action: "side:mat.editSprite" });
  setTimeout(function () {
    var s = app.activeSprite;
    step("the material's sprite is open", s.layerCount >= 1);
    step("its palette is the program's, not its art's", colors(s.palette) == model);
    command.Model3DView();
    setTimeout(function () {
      command.Model3DAction({ action: "side:mat.editSprite" });
      setTimeout(function () {
        step("still the same palette", colors(app.activeSprite.palette) == model);
        console.log("done");
      }, 100);
    }, 100);
  }, 100);
}, 100);
