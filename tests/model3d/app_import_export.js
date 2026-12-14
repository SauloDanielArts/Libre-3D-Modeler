// Libre 3D Modeler: 3D model import and export inside the program, without a screen.
//   libre3dmodeler --batch --set out=<folder> --script tests/model3d/app_import_export.js
// Prints "ok <step>" for each step; the runner checks the files it wrote.
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
function probe() {
  command.Model3DAction({ action: "texprobe" });
  return String(storage.get("texprobe")).split(",");
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var formats = ["gltf", "glb", "fbx", "dae", "obj", "stl", "ply"];
  for (var i = 0; i < formats.length; ++i)
    step("export ." + formats[i], command.ExportModel3D({ filename: out + "/model." + formats[i] }) == 1);
  step("export without animation and texture",
       command.ExportModel3D({ filename: out + "/plain.glb", animation: "0", materials: "0" }) == 1);
  setTimeout(function () {
    step("import the GLB as a new model", command.ImportModel3D({ filename: out + "/model.glb" }) == 1);
    step("its texture is the sprite (128 x 128)",
         app.activeSprite && app.activeSprite.width == 128 && app.activeSprite.height == 128);
    step("import the OBJ (texture file next to it)", command.ImportModel3D({ filename: out + "/model.obj" }) == 1);
    step("import the FBX", command.ImportModel3D({ filename: out + "/model.fbx" }) == 1);
    step("import the DAE", command.ImportModel3D({ filename: out + "/model.dae" }) == 1);
    step("import the STL", command.ImportModel3D({ filename: out + "/model.stl" }) == 1);
    setTimeout(function () {
      step("import into the open model", command.ImportModel3D({ filename: out + "/model.ply", into: "1" }) == 1);
      setTimeout(function () {
        // a model without materials gets a material and its own texture sprite (no layer)
        var own = false;
        for (var li = 0; app.activeSprite && li < app.activeSprite.layerCount; ++li)
          if (app.activeSprite.layer(li).name == "model") own = true;
        step("the model without materials gets its own texture sprite", !own && probe()[0] == "1");
        step("export what is selected", command.ExportModel3D({ filename: out + "/selected.gltf", selected: "1" }) == 1);
        step("import a skeleton with an animation", command.ImportModel3D({ filename: out + "/rig.fbx" }) == 1);
        step("one frame per frame of the animation (25)", app.activeSprite && app.activeSprite.totalFrames == 25);
        step("new 3D model for the skeleton", command.NewModel3D() == 1);
        setTimeout(function () {
          step("import the skeleton into the open model", command.ImportModel3D({ filename: out + "/rig.fbx", into: "1" }) == 1);
          step("the open model gets the frames (25)", app.activeSprite && app.activeSprite.totalFrames == 25);
          step("new plain sprite (64 x 64)", command.NewFile({ width: "64", height: "64" }) == 1);
          step("import into the open file without a 3D model",
               command.ImportModel3D({ filename: out + "/model.glb", into: "1" }) == 1);
          // the texture (128 x 128) goes into the material's own sprite: no layer, the canvas stays
          step("the canvas stays (64 x 64)",
               app.activeSprite && app.activeSprite.width == 64 && app.activeSprite.height == 64);
          step("no texture layer", app.activeSprite && app.activeSprite.layerCount == 1);
          var tp = probe();
          step("the texture is the material's own sprite (128 x 128)", tp[0] == "1" && tp[1] == "128x128");
          step("the file now has a 3D model", command.Model3DOutliner() == 1);
          console.log("done");
        }, 300);
      }, 300);
    }, 300);
  }, 300);
}, 500);
