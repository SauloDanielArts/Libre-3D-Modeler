// Libre 3D Modeler: the Brush Manager inside the program, without a screen.
//   libre3dmodeler --batch --script tests/brushes/app_brushes.js [--set shots=<folder>]
// Prints "ok <step>" for each step; with shots set it also saves PNG
// screenshots of the whole window.
var shots = (typeof storage !== "undefined" && storage.get) ? storage.get("shots") : "";
function shot(name) {
  if (shots) app.takeScreenshot(shots + "/" + name + ".png");
}
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
// alpha of a canvas pixel: the cel image may be trimmed around the strokes
function alpha(img, x, y) {
  var cel = app.activeSprite.layer(0).cel(0);
  var ix = x - cel.x, iy = y - cel.y, im = cel.image;
  if (ix < 0 || iy < 0 || ix >= im.width || iy >= im.height) return 0;
  return (im.getPixel(ix, iy) >>> 24) & 255;
}
// the checkerboard brush paints the pixels where x + y is even, counted
// from the canvas origin, in every stroke
function checker(img, x0, y0, x1, y1) {
  var bad = 0, painted = 0;
  for (var y = y0; y <= y1; ++y)
    for (var x = x0; x <= x1; ++x) {
      var a = alpha(img, x, y);
      if (a > 0) ++painted;
      if (((x + y) % 2 == 0) != (a > 0)) ++bad;
    }
  return { bad: bad, painted: painted };
}

// a known pencil color: the default one can be the color of the texture
command.ChangeColor({ change: "set", color: "#000000" });
step("new sprite", command.NewFile({ width: "32", height: "32", background: "transparent" }) == 1);
step("Brush Manager opens", command.BrushManager() == 1);
setTimeout(function () {
  shot("brushes_open");
  step("checkerboard brush, 8 px square", command.BrushManager({ brush: "6", size: "8", round: "0" }) == 1);
  tools.stroke({ tool: "pencil", points: [[8, 8]] });
  tools.stroke({ tool: "pencil", points: [[13, 9]] });
  var img = app.activeImage;
  step("the strokes made a cel", app.activeSprite.layer(0).cel(0) != null);
  var r = checker(img, 5, 5, 15, 11);
  step("both strokes follow the canvas checkerboard (" + r.bad + " wrong, " + r.painted + " painted)",
       r.bad == 0 && r.painted > 20);
  step("outside the strokes stays empty", alpha(img, 25, 25) == 0 && alpha(img, 0, 0) == 0);
  setTimeout(function () {
    shot("brushes_painted");
    step("normal brush again", command.BrushManager({ brush: "0" }) == 1);
    tools.stroke({ tool: "pencil", points: [[24, 24]] });
    step("the normal brush paints solid", alpha(app.activeImage, 24, 24) > 0);
    step("Brush Manager closes", command.BrushManager({ close: "1" }) == 1);
    setTimeout(function () {
      shot("brushes_closed");
      meshSteps();
    }, 400);
  }, 400);
}, 800);

// texture brushes on a 3D model: the faces (with a material: its own texture sprite) get
// the tile, lined up with the texture origin; one-color tiles take the main color
function meshSteps() {
  step("new 3D model", command.NewModel3D() == 1);
  setTimeout(function () {
    step("select the model", command.Model3DAction({ action: "selectall" }) == 1);
    step("a material for the model", command.Model3DAction({ action: "side:mat.new" }) == 1);
    // its texture sprite starts in one color (white)
    var before = 0xffffffff;
    step("checkerboard brush for the model", command.BrushManager({ brush: "6", size: "4" }) == 1);
    // the material's texture sprite open in its tab: its selected layer and frame are painted
    command.Model3DAction({ action: "side:mat.editSprite" });
    step("3D view again", command.Model3DView() == 1);
    setTimeout(function () {
      step("paint the faces with the brush", command.Model3DAction({ action: "paint:fill" }) == 1);
      // the material's texture sprite, in its own tab
      command.Model3DAction({ action: "side:mat.editSprite" });
      setTimeout(function () {
        var c = app.activeSprite.layer(0).cel(0), im = c.image;
        // the first face's UVs are at the top-left of the texture, after a
        // 1 px margin; count the checker there
        var even = 0, odd = 0, evenPainted = 0, oddKept = 0;
        for (var y = 1; y < 16; ++y)
          for (var x = 1; x < 16; ++x) {
            var p = im.getPixel(x - c.x, y - c.y);
            // the starting texture is one gray: painted texels differ from it
            var changed = p != before;
            if ((x + y) % 2 == 0) { ++even; if (changed) ++evenPainted; }
            else { ++odd; if (!changed) ++oddKept; }
          }
        step("even texels painted (" + evenPainted + "/" + even + ")", evenPainted == even);
        step("odd texels kept (" + oddKept + "/" + odd + ")", oddKept == odd);
        step("outside the UVs untouched",
             im.getPixel(im.width - 1 - c.x, im.height - 1 - c.y) == before);
        shot("brushes_mesh");
        command.BrushManager({ brush: "0" });
        console.log("done");
      }, 500);
    }, 600);
  }, 800);
}
