// Libre 3D Modeler: a material with its own texture sprite, kept inside the model's file,
// with its own frames, edited in a tab of its own.
//   libre3dmodeler --batch --set out=<folder> --script tests/model3d/app_material_sprite.js
// Prints "ok <step>" for each step.
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function isMaterialBound(sprite) {
  return String(sprite.filename).indexOf(" - ") >= 0;
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
// a known pencil color: the one saved by an earlier run may be the canvas's own
command.ChangeColor({ change: "set", color: "#000000" });
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var model = app.activeSprite;
  var w = model.width, h = model.height;
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "side:mat.new" });
  var p = probe();
  step("New Material makes its own texture sprite", p[0] == "1");
  step("as big as the model's texture", p[1] == w + "x" + h);
  step("with one frame", p[2] == "1");
  step("painted in the material's color", p[3] && p[3] != "00000000");
  step("no layer was added to the model", model.layerCount == 1);
  // clearing the assignment rebinds the 2D editor to the model sprite on the next ticks,
  // so Undo goes to the model history where the new-material commit lives
  command.Model3DAction({ action: "side:mat.clear" });
  setTimeout(function () {
    command.Undo();   // undoes the tick art-key commit
    command.Undo();   // undoes the clear
    command.Undo();   // undoes the new material and its sprite
    step("undoing the new material takes its sprite away too", probe()[0] == "0");
  command.Redo();
    command.Redo();   // redoes the clear
    command.Redo();
  p = probe();
  step("redo brings them back", p[0] == "1");
    command.Model3DAction({ action: "side:mat.pick:1" });
  command.Model3DAction({ action: "side:mat.editSprite" });
  setTimeout(function () {
    var tex = app.activeSprite;
    step("Edit Texture Sprite opens it in its own tab", tex.width == w && tex.layerCount == 1 && tex.totalFrames == 1);
    // its own timeline: a frame more here, none in the model
    command.NewFrame();
    step("the texture sprite has its own frames", app.activeSprite.totalFrames == 2);
    app.activeDocument.close();
    setTimeout(function () {
      step("closing its tab rebinds to the material sprite", isMaterialBound(app.activeSprite) && app.activeSprite.totalFrames == 2);
      p = probe();
      step("the model keeps the texture's new frame", p[0] == "1" && p[2] == "2");
      var file = out + "/material_sprite.ase";
      step("save the model", command.SaveFileAs({ filename: file }) == 1);
      app.activeDocument.close();
      setTimeout(function () {
        step("open it again", command.OpenFile({ filename: file }) == 1 &&
                              String(app.activeSprite.filename).indexOf("material_sprite") >= 0);
        setTimeout(function () {
          p = probe();
          step("the file has the texture sprite and its frames", p[0] == "1" && p[1] == w + "x" + h && p[2] == "2");
          command.Model3DAction({ action: "side:mat.pick:1" });
          command.Model3DAction({ action: "side:mat.del" });
          p = probe();
          step("Delete Material takes its sprite out of the file", p[0] == "0");
          command.Undo();
          p = probe();
          step("undo brings it back", p[0] == "1");
          command.Model3DAction({ action: "side:mat.pick:1" });
          // UV Editing's Paint mode shows the active material's own sprite and paints it
          var before = p[3];
          step("UV Editing in Paint mode", command.Model3DAction({ action: "uvmode:paint" }) == 1);
          setTimeout(function () {
            command.Model3DAction({ action: "uvprobe" });
            var q = String(storage.get("uvprobe")).split(",");
            var ox = Number(q[0]), oy = Number(q[1]), z = Number(q[2]);
            var sx = function (x) { return ox + (x + 0.5) * z; };
            var sy = function (y) { return oy + (y + 0.5) * z; };
            app.selectTool("pencil");
            app.mouse("move", sx(0), sy(0), "left");
            setTimeout(function () {
              app.mouse("down", sx(0), sy(0), "left");
              setTimeout(function () {
                app.mouse("move", sx(4), sy(0), "left");
                setTimeout(function () {
                  app.mouse("up", sx(4), sy(0), "left");
                  setTimeout(function () {
                    p = probe();
                    step("the pencil paints the material's own sprite", p[0] == "1" && p[3] != before);
                    console.log("done");
                  }, 300);
                }, 150);
              }, 150);
            }, 150);
          }, 600);
        }, 500);
      }, 300);
    }, 300);
  }, 300);
}, 500);

}, 500);