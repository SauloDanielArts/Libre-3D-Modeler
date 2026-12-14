// Libre 3D Modeler: UV Editing in Paint mode, without a screen. Without a material
// there is nothing to paint (the default material is a gray); with one, the program's
// 2D editor paints its own texture sprite with the mouse, as in the sprite editor.
//   libre3dmodeler --batch --script tests/model3d/app_uv_paint.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function pixel(x, y) {
  var s = app.activeSprite;
  var cel = s && s.layer(0) ? s.layer(0).cel(0) : null;
  return cel && cel.image ? cel.image.getPixel(x - cel.x, y - cel.y) : -1;
}
// a known pencil color: the one saved by an earlier run may be the canvas's own
command.ChangeColor({ change: "set", color: "#000000" });
step("new 3D model", command.NewModel3D() == 1);
var modelName = app.activeSprite.filename;
setTimeout(function () {
  step("UV Editing in Paint mode", command.Model3DAction({ action: "uvmode:paint" }) == 1);
  command.Model3DAction({ action: "uvprobe" });
  step("no material: nothing to paint (the default material)", String(storage.get("uvprobe")) == "none");
  command.Model3DAction({ action: "side:mat.new" });
  setTimeout(function () {
    command.Model3DAction({ action: "uvprobe" });
    // where the 2D editor shows the sprite's pixel 0,0, and its zoom
    var o = String(storage.get("uvprobe"));
    step("the 2D editor shows the new material's sprite", o != "none" && o.split(",").length == 3);
    if (o == "none") {
      console.log("done");
      return;
    }
    var p = o.split(",");
    var ox = Number(p[0]), oy = Number(p[1]), z = Number(p[2]);
    var sx = function (x) { return ox + (x + 0.5) * z; };
    var sy = function (y) { return oy + (y + 0.5) * z; };
    // a click with the hand (it changes nothing) makes the panel active
    app.selectTool("hand");
    app.mouse("move", sx(60), sy(60), "left");
    app.mouse("down", sx(60), sy(60), "left");
    app.mouse("up", sx(60), sy(60), "left");
    setTimeout(function () {
    step("the program works on the material's sprite", app.activeSprite.filename != modelName);
    var before = pixel(20, 20);
    step("the pencil is the active tool", app.selectTool("pencil") == true);
    app.mouse("move", sx(20), sy(20), "left");
    setTimeout(function () {
      app.mouse("down", sx(20), sy(20), "left");
      setTimeout(function () {
        app.mouse("move", sx(30), sy(20), "left");
        setTimeout(function () {
          app.mouse("up", sx(30), sy(20), "left");
          setTimeout(function () {
            step("the pencil paints with the mouse", pixel(20, 20) != before && pixel(25, 20) != before);
            step("the stroke is one undo step", command.Undo() == 1);
            setTimeout(function () {
              step("undo gives the texture back", pixel(20, 20) == before);
              // the line tool draws a straight line, as in the sprite editor
              step("the line is the active tool", app.selectTool("line") == true);
              app.mouse("move", sx(10), sy(40), "left");
              app.mouse("down", sx(10), sy(40), "left");
              setTimeout(function () {
                app.mouse("move", sx(25), sy(45), "left");
                setTimeout(function () {
                  app.mouse("move", sx(40), sy(40), "left");
                  setTimeout(function () {
                    app.mouse("up", sx(40), sy(40), "left");
                    setTimeout(function () {
                      step("the line goes straight from end to end", pixel(25, 40) != before && pixel(25, 45) == before);
                      // a selection and Delete erase its pixels (transparent)
                      app.selectTool("rectangular_marquee");
                      app.mouse("move", sx(5), sy(35), "left");
                      app.mouse("down", sx(5), sy(35), "left");
                      setTimeout(function () {
                      app.mouse("move", sx(45), sy(50), "left");
                      setTimeout(function () {
                      app.mouse("up", sx(45), sy(50), "left");
                      setTimeout(function () {
                      app.key("delete");
                      setTimeout(function () {
                      step("Delete erases the selected pixels", pixel(25, 40) == 0 && pixel(20, 20) == before);
                      command.DeselectMask();
                      step("UV Editing back to UV mode", command.Model3DAction({ action: "uvmode:uv" }) == 1);
                      // in UV mode the painting tools change nothing on its canvas
                      var sum = function () {
                        var t = 0;
                        for (var y = 0; y < 64; ++y)
                          for (var x = 0; x < 64; ++x) t = (t * 31 + pixel(x, y)) % 1000000007;
                        return t;
                      };
                      var was = sum();
                      app.selectTool("pencil");
                      app.mouse("move", sx(5), sy(5), "left");
                      app.mouse("down", sx(5), sy(5), "left");
                      setTimeout(function () {
                        app.mouse("move", sx(60), sy(60), "left");
                        setTimeout(function () {
                          app.mouse("up", sx(60), sy(60), "left");
                          setTimeout(function () {
                            step("the pencil does not paint in UV mode", sum() == was);
                            console.log("done");
                          }, 200);
                        }, 100);
                      }, 100);
                      }, 300);
                      }, 200);
                      }, 100);
                      }, 100);
                    }, 200);
                  }, 100);
                }, 100);
              }, 100);
            }, 200);
          }, 200);
        }, 200);
      }, 200);
    }, 200);
    }, 300);
  }, 400);
}, 400);
