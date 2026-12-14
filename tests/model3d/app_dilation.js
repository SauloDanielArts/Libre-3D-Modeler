// Libre 3D Modeler: Texture Dilation of a material's texture sprite, without a screen. A hole in
// the art is filled with the nearest painted color: on its selected layer, or for the whole
// texture on a new layer under the others.
//   libre3dmodeler --batch --script tests/model3d/app_dilation.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function px(layer, x, y) {
  var cel = app.activeSprite.layer(layer).cel(0);
  return cel && cel.image ? cel.image.getPixel(x - cel.x, y - cel.y) : 0;
}
// a transparent square in the material's sprite (its tab active)
function hole(x0, y0) {
  var cel = app.activeSprite.layer(app.activeSprite.layerCount - 1).cel(0);
  for (var y = y0; y < y0 + 8; ++y)
    for (var x = x0; x < x0 + 8; ++x) cel.image.putPixel(x - cel.x, y - cel.y, 0);
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  command.Model3DAction({ action: "side:mat.new" });
  command.Model3DAction({ action: "side:mat.editSprite" });
  setTimeout(function () {
    var white = px(0, 1, 1);
    step("the material's sprite is painted", white != 0);
    hole(10, 10);
    step("a hole in the art", px(0, 12, 12) == 0);
    command.Model3DView();
    setTimeout(function () {
      step("Dilate Selected Layer", command.Model3DAction({ action: "side:pd.dilateLayer" }) == 1);
      command.Model3DAction({ action: "side:mat.editSprite" });
      setTimeout(function () {
        step("the hole takes the nearest color", px(0, 12, 12) == white && px(0, 17, 17) == white);
        hole(30, 30);
        command.Model3DView();
        setTimeout(function () {
          command.Model3DAction({ action: "side:pd.dilateTexture" });
          command.Model3DAction({ action: "side:mat.editSprite" });
          setTimeout(function () {
            var s = app.activeSprite;
            step("Dilate Whole Texture: a new layer under the art",
                 s.layerCount == 2 && s.layer(0).name == "Dilation");
            step("the new layer fills the hole", px(0, 33, 33) == white);
            step("the art stays as it was", px(1, 33, 33) == 0 && px(1, 1, 1) == white);
            console.log("done");
          }, 300);
        }, 300);
      }, 300);
    }, 300);
  }, 400);
}, 400);
