// Libre 3D Modeler: UV Editing's Paint mode on a material's own texture sprite. A click on it
// makes it the active view: New Layer adds the layer to the material's sprite (not to the
// model's) and the painting tools paint that new layer.
//   libre3dmodeler --batch --script tests/model3d/app_material_sprite_layers.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
// a known pencil color: the one saved by an earlier run may be the canvas's own
command.ChangeColor({ change: "set", color: "#000000" });
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var modelName = app.activeSprite.filename;
  // two frames of animation, from the first
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "tl:first" });
  command.Model3DAction({ action: "side:mat.new" });
  step("UV Editing in Paint mode", command.Model3DAction({ action: "uvmode:paint" }) == 1);
  setTimeout(function () {
    command.Model3DAction({ action: "uvprobe" });
    var q = String(storage.get("uvprobe")).split(",");
    var ox = Number(q[0]), oy = Number(q[1]), z = Number(q[2]);
    var sx = function (x) { return ox + (x + 0.5) * z; };
    var sy = function (y) { return oy + (y + 0.5) * z; };
    // a click with the hand (it changes nothing) makes the panel active
    app.selectTool("hand");
    app.mouse("move", sx(60), sy(60), "left");
    app.mouse("down", sx(60), sy(60), "left");
    app.mouse("up", sx(60), sy(60), "left");
    setTimeout(function () {
      var tex = app.activeSprite;
      step("the program works on the material's sprite", tex.filename != modelName && tex.layerCount == 1);
      step("New Layer", command.NewLayer() == 1);
      tex = app.activeSprite;
      step("the new layer is the material's", tex.filename != modelName && tex.layerCount == 2);
      // the base layer hidden: what the model shows at 0,0 is the new layer alone
      tex.layer(0).isVisible = false;
      // the new layer makes the timeline taller: the panel moved
      command.Model3DAction({ action: "uvprobe" });
      q = String(storage.get("uvprobe")).split(",");
      ox = Number(q[0]); oy = Number(q[1]); z = Number(q[2]);
      app.selectTool("pencil");
      app.mouse("move", sx(0), sy(0), "left");
      setTimeout(function () {
        app.mouse("down", sx(0), sy(0), "left");
        setTimeout(function () {
          app.mouse("move", sx(9), sy(0), "left");
          setTimeout(function () {
            app.mouse("up", sx(9), sy(0), "left");
            setTimeout(function () {
              var s = app.activeSprite;
              var top = s.layer(1).cel(0);
              step("the pencil paints the new layer",
                   !!top && !!top.image && top.image.getPixel(5 - top.x, 0 - top.y) != 0);
              var p = probe();
              step("the model shows the new layer", p[0] == "1" && p[3] != "00000000");
              // the eye clicked was keyed at frame 1 of the animation: at frame 2 the base
              // layer is still hidden; shown there, it is keyed again, and the eyes follow
              // the keys when the frame changes
              // (a 3D action makes the model the active sprite: Edit Texture Sprite brings the material's back)
              var mat = function () {
                command.Model3DAction({ action: "side:mat.editSprite" });
                return app.activeSprite;
              };
              var base = function () { return mat().layer(0).isVisible; };
              command.Model3DAction({ action: "tl:next" });
              setTimeout(function () {
                step("frame 2: the base layer still hidden", base() == false);
                mat().layer(0).isVisible = true;
                setTimeout(function () {
                  command.Model3DAction({ action: "tl:first" });
                  setTimeout(function () {
                    step("frame 1: the key hides the base layer again", base() == false);
                    command.Model3DAction({ action: "tl:next" });
                    setTimeout(function () {
                      step("frame 2: the key shows it", base() == true);
                      console.log("done");
                    }, 300);
                  }, 300);
                }, 300);
              }, 300);
            }, 300);
          }, 150);
        }, 150);
      }, 150);
    }, 300);
  }, 600);
}, 500);
