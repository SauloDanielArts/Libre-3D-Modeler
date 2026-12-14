// Libre 3D Modeler: a material's Normal Map and Emission Map choices reference
// layers of the material's OWN texture sprite (the selected texture), and the
// export takes those maps from that sprite. The runner checks the exported files.
//   libre3dmodeler --batch --set out=<folder> --script tests/model3d/app_material_maps.js
// Prints "ok <step>" for each step.
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  var modelName = String(app.activeSprite.filename);
  command.Model3DAction({ action: "selectall" });
  command.Model3DAction({ action: "sidetab:mat" });
  command.Model3DAction({ action: "side:mat.new" });
  command.Model3DAction({ action: "side:mat.editSprite" });
  setTimeout(function () {
    var tex = app.activeSprite;
    step("the material sprite tab is open", String(tex.filename) != modelName && tex.layerCount == 1);
    // two more layers in the material's own sprite: Glow (emission) and Normals
    command.NewLayer();
    tex = app.activeSprite;
    tex.layer(1).name = "Glow";
    command.NewLayer();
    tex = app.activeSprite;
    tex.layer(2).name = "Normals";
    step("the own sprite has the map layers", tex.layerCount == 3);
    app.activeDocument.close();
    setTimeout(function () {
      step("assign the emission map from the own sprite",
           command.Model3DAction({ action: "side:mat.setemTex:Glow" }) == 1);
      step("assign the normal map from the own sprite",
           command.Model3DAction({ action: "side:mat.setnormal:Normals" }) == 1);
      step("export OBJ", command.ExportModel3D({ filename: out + "/model.obj" }) == 1);
      console.log("done");
    }, 500);
  }, 500);
}, 500);
