// Libre 3D Modeler: the program's 2D tools in UV Editing's Paint mode, without a screen. Once
// the panel is clicked its 2D editor takes the keyboard: the tools' shortcuts choose them (not
// the UV editor's keys), and the tools paint the material's texture sprite.
//   libre3dmodeler --batch --script tests/model3d/app_uv_tools.js
// Prints "ok <step>" for each step.
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function pixel(x, y) {
  var s = app.activeSprite;
  var cel = s && s.layer(0) ? s.layer(0).cel(0) : null;
  return cel && cel.image ? cel.image.getPixel(x - cel.x, y - cel.y) : -1;
}
// steps one after another, a little time between them (the queued mouse and keys)
function run(list) {
  if (!list.length) {
    console.log("done");
    return;
  }
  list.shift()();
  setTimeout(function () { run(list); }, 60);
}
command.ChangeColor({ change: "set", color: "#000000" });
step("new 3D model", command.NewModel3D() == 1);
var modelName = app.activeSprite.filename;
var sx, sy, white;
function drag(x0, y0, x1, y1) {
  return [
    function () { app.mouse("move", sx(x0), sy(y0), "left"); },
    function () { app.mouse("down", sx(x0), sy(y0), "left"); },
    function () { app.mouse("move", sx((x0 + x1) / 2), sy((y0 + y1) / 2), "left"); },
    function () { app.mouse("move", sx(x1), sy(y1), "left"); },
    function () { app.mouse("up", sx(x1), sy(y1), "left"); },
  ];
}
setTimeout(function () {
  command.Model3DAction({ action: "uvmode:paint" });
  command.Model3DAction({ action: "side:mat.new" });
  setTimeout(function () {
    command.Model3DAction({ action: "uvprobe" });
    var o = String(storage.get("uvprobe"));
    step("the 2D editor shows the material's sprite", o != "none");
    if (o == "none") {
      console.log("done");
      return;
    }
    var p = o.split(",");
    var ox = Number(p[0]), oy = Number(p[1]), z = Number(p[2]);
    sx = function (x) { return ox + (x + 0.5) * z; };
    sy = function (y) { return oy + (y + 0.5) * z; };
    app.selectTool("hand");
    run([].concat(drag(60, 60, 60, 60), [
      function () {
        step("the program works on the material's sprite", app.activeSprite.filename != modelName);
        white = pixel(3, 3);
        app.key("u");
      },
      function () { step("U: the rectangle tool (not a UV key)", app.activeTool == "rectangle"); app.key("l"); },
      function () { step("L: the line tool", app.activeTool == "line"); app.key("g"); },
      function () { step("G: the paint bucket", app.activeTool == "paint_bucket"); app.key("e"); },
      function () { step("E: the eraser", app.activeTool == "eraser"); app.key("b"); },
      function () { step("B: the pencil", app.activeTool == "pencil"); app.selectTool("rectangle"); },
    ], drag(10, 10, 30, 30), [
      function () {
        step("the rectangle draws its border", pixel(10, 20) != white && pixel(30, 15) != white && pixel(20, 20) == white);
        app.selectTool("paint_bucket");
      },
    ], drag(20, 20, 20, 20), [
      function () {
        step("the paint bucket fills inside the border", pixel(20, 20) != white && pixel(5, 5) == white);
        app.selectTool("eraser");
      },
    ], drag(40, 40, 50, 40), [
      function () {
        step("the eraser makes the texels transparent", pixel(45, 40) == 0);
        app.selectTool("ellipse");
      },
    ], drag(60, 10, 80, 30), [
      function () {
        step("the ellipse draws its outline", pixel(70, 10) != white && pixel(70, 20) == white);
      },
    ]));
  }, 100);
}, 100);
