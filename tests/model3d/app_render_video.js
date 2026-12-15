// Libre 3D Modeler: Render Animation records a video of the whole 3D timeline
// through the render camera (mp4 via ffmpeg when one is around, else avi).
//   libre3dmodeler --batch --set out=<folder> --script tests/model3d/app_render_video.js
function step(name, result) {
  console.log((result ? "ok " : "FAILED ") + name);
}
var out = (typeof storage !== "undefined" && storage.get) ? storage.get("out") : "";
var video = (out ? out : "/tmp") + "/render_anim.mp4";
step("new 3D model", command.NewModel3D() == 1);
setTimeout(function () {
  command.Model3DAction({ action: "add:Camera" });
  command.Model3DAction({ action: "tl:newframe" });
  command.Model3DAction({ action: "tl:newframe" });
  setTimeout(function () {
    command.Model3DAction({ action: "renderanim|" + video });
    var r = String(storage.get("renderanim"));
    console.log("renderanim " + r);
    // mp4 honored when ffmpeg is around; without it, a clear message (no silent .avi)
    step("mp4 honored or clear ffmpeg message",
         (r.indexOf("animation video (mp4,") >= 0 && r.indexOf(".mp4:") >= 0 && r.indexOf("3 frame(s)") >= 0) ||
         r.indexOf("needs FFmpeg") >= 0);
    command.Model3DAction({ action: "renderanim|" + (out ? out : "/tmp") + "/render_anim.avi" });
    var r3 = String(storage.get("renderanim"));
    console.log("renderanim " + r3);
    step("avi rendered", r3.indexOf("animation video (avi") >= 0 && r3.indexOf("3 frame(s)") >= 0);
    command.Model3DAction({ action: "renderanim|" + (out ? out : "/tmp") + "/render_anim.ase" });
    var r2 = String(storage.get("renderanim"));
    console.log("renderanim " + r2);
    step("the timeline also renders as .ase frames", r2.indexOf("aseprite frames") >= 0 && r2.indexOf("3 frame(s)") >= 0);
    console.log("done");
  }, 600);
}, 600);
