// Libre 3D Modeler: UV Editing in Paint mode on a New 3D Model whose material's own texture
// sprite has its layer hidden. The 2D editor stays inside the panel (the texture is centered
// on the panel's real size); a layer with the eye off is hidden there too (as in the 3D view
// and the sprite's tab), so it is not painted until it is shown again.
//   libre3dmodeler --batch --script tests/model3d/app_uv_paint_material.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function pixelOf(l, x, y) {
  var cel = l ? l.cel(0) : null;
  return cel && cel.image ? cel.image.getPixel(x - cel.x, y - cel.y) : -1;
}
// a known pencil color: the one saved by an earlier run may be the canvas's own
command.ChangeColor({ change: "set", color: "#000000" });
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var modelName = app.activeSprite.filename;
  command.Model3DAction({ action: "side:mat.new" });
  step("UV Editing in Paint mode", command.Model3DAction({ action: "uvmode:paint" }) == 1);
  setTimeout(function () {
    command.Model3DAction({ action: "uvprobe" });
    var p = String(storage.get("uvprobe")).split(",");
    var ox = Number(p[0]), oy = Number(p[1]), z = Number(p[2]);
    var sx = function (x) { return ox + (x + 0.5) * z; };
    var sy = function (y) { return oy + (y + 0.5) * z; };
    // a click with the hand (it changes nothing) makes the panel active
    app.selectTool("hand");
    app.mouse("move", sx(60), sy(60), "left");
    app.mouse("down", sx(60), sy(60), "left");
    app.mouse("up", sx(60), sy(60), "left");
    setTimeout(function () {
      var tex = app.activeSprite;
      step("the material's texture sprite", tex.filename != modelName && tex.layerCount == 1);
      var mat = tex.layer(0);
      mat.isVisible = false;
      step("the pencil is the active tool", app.selectTool("pencil") == true);
      // the left top part of the texture: out of the panel when it was centered on an old size
      var before = pixelOf(mat, 10, 10);
      app.mouse("move", sx(10), sy(10), "left");
      setTimeout(function () {
        app.mouse("down", sx(10), sy(10), "left");
        setTimeout(function () {
          app.mouse("move", sx(20), sy(10), "left");
          setTimeout(function () {
            app.mouse("up", sx(20), sy(10), "left");
            setTimeout(function () {
              step("the hidden layer of the material is not painted", pixelOf(mat, 10, 10) == before);
              step("the layer stays hidden", !mat.isVisible);
              mat.isVisible = true;
              app.mouse("move", sx(10), sy(12), "left");
              setTimeout(function () {
                app.mouse("down", sx(10), sy(12), "left");
                setTimeout(function () {
                  app.mouse("move", sx(20), sy(12), "left");
                  setTimeout(function () {
                    app.mouse("up", sx(20), sy(12), "left");
                    setTimeout(function () {
                      step("shown again, the pencil paints it", pixelOf(mat, 10, 12) != before);
                      console.log("done");
                    }, 300);
                  }, 150);
                }, 150);
              }, 150);
            }, 300);
          }, 150);
        }, 150);
      }, 150);
    }, 300);
  }, 500);
}, 500);
