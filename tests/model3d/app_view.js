// Libre 3D Modeler: the 3D view inside the program, without a screen.
//   libre3dmodeler --batch --script tests/model3d/app_view.js [--set shots=<folder>]
// Prints "ok <step>" for each step; with shots set it also saves PNG
// screenshots of the whole window.
var shots = (typeof storage !== "undefined" && storage.get) ? storage.get("shots") : "";
function shot(name) {
  if (shots) app.takeScreenshot(shots + "/" + name + ".png");
}
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  shot("app_new_model");
  step("new sprite", command.NewFile({ width: "32", height: "32", background: "white" }) == 1);
  step("3D view of a sprite", command.Model3DView() == 1);
  setTimeout(function () {
    shot("app_make_3d");
    step("undo", command.Undo() == 1);
    setTimeout(function () {
      shot("app_undo");
      step("redo", command.Redo() == 1);
      setTimeout(function () {
        shot("app_redo");
        step("UV Editing opens", command.Model3DUVView() == 1);
        setTimeout(function () {
          shot("app_uv");
          step("UV Editing closes", command.Model3DUVView() == 1);
          setTimeout(function () {
            shot("app_uv_closed");
            step("UV Editing opens again", command.Model3DUVView() == 1);
            setTimeout(function () {
              shot("app_uv_again");
              step("Outliner opens", command.Model3DOutliner() == 1);
              setTimeout(function () {
                shot("app_outliner");
                step("Outliner closes", command.Model3DOutliner() == 1);
                setTimeout(function () {
                  shot("app_outliner_closed");
                  expressionSteps();
                }, 500);
              }, 600);
            }, 500);
          }, 500);
        }, 600);
      }, 500);
    }, 500);
  }, 500);
}, 800);

// expressions (PS1 style): faces made an expression, the Face tab's cell picker, a cell
// picked (Pose Mode) with the UV view showing the cells; then back to Object Mode
function expressionSteps() {
  var act = function (a) { return command.Model3DAction({ action: a }) == 1; };
  step("Edit Mode", act("editmode"));
  step("select all", act("selectall"));
  step("new expression", act("side:an.newExpr"));
  step("Face tab", act("sidetab:face"));
  setTimeout(function () {
    shot("app_expression");
    step("pick cell 2", act("side:an.pickCell:2"));
    step("next cell", act("side:an.nextCell"));
    setTimeout(function () {
      shot("app_expression_cell");
      step("select its faces", act("side:an.selExpr"));
      step("Object Mode", act("objmode"));
      setTimeout(function () {
        shot("app_expression_back");
        materialSteps();
      }, 400);
    }, 500);
  }, 500);
}

// the Material tab: a new material, with its own texture sprite made with it (filled with
// its base color), assigned to the model's faces
function materialSteps() {
  var act = function (a) { return command.Model3DAction({ action: a }) == 1; };
  var named = function (name) {
    var s = app.activeSprite;
    for (var i = 0; s && i < s.layerCount; ++i)
      if (s.layer(i).name == name) return s.layer(i);
    return null;
  };
  var layers = app.activeSprite.layerCount;
  step("Material tab", act("sidetab:mat"));
  step("new material", act("side:mat.new"));
  setTimeout(function () {
    command.Model3DAction({ action: "texprobe" });
    var p = String(storage.get("texprobe")).split(",");
    step("it has its own texture sprite, no layer", p[0] == "1" && app.activeSprite.layerCount == layers && !named("Material"));
    step("it has the base color (white)", p[3] == "ffffffff");
    step("select all", act("selectall"));
    step("assign the material", act("side:mat.assign"));
    setTimeout(function () {
      shot("app_material");
      cameraSteps();
    }, 400);
  }, 500);
}

// cameras: add one, the Camera Preview panel, Camera View and a captured frame
function cameraSteps() {
  step("add a camera", command.Model3DAction({ action: "add:Camera" }) == 1);
  step("Camera Preview opens", command.Model3DCameraPreview() == 1);
  setTimeout(function () {
    shot("app_camera_preview");
    step("Camera View", command.Model3DAction({ action: "side:cam.view" }) == 1);
    setTimeout(function () {
      shot("app_camera_view");
      var before = app.activeSprite.filename;
      step("capture the frame", command.Model3DAction({ action: "side:cam.renderImage" }) == 1);
      setTimeout(function () {
        var s = app.activeSprite;
        step("the capture is a new 128x128 sprite",
             s && s.filename != before && s.width == 128 && s.height == 128);
        shot("app_camera_capture");
        console.log("done");
      }, 600);
    }, 500);
  }, 600);
}
