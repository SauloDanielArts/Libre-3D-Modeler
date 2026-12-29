// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The sidebar (N) of the 3D view: the Item, Tool and View tabs. The editor
// lays out the rows and applies the values; the host draws them with its
// own font, shows the menus of the choices and asks for typed numbers.

#include "model3d/editor.h"
#include "model3d/camera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kGridShown = 16;
constexpr int kRowH = 12, kHeadH = 14, kTabH = 14, kPad = 4;
// X, Y, Z of the sidebar: model x, model z (forward), model y (up)
constexpr int kAx[3] = {0, 2, 1};
const Vec3 kAxDir[3] = {{{1, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}};
Vec3 add(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 mul(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }

std::string num(double x, int dec = 3)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  std::string s = buf;
  // no "-0.000"
  bool zero = true;
  for (char c : s)
    if (c != '-' && c != '0' && c != '.') zero = false;
  if (zero && !s.empty() && s[0] == '-') s.erase(0, 1);
  return s;
}

double cleanNum(double x)
{
  const double r = std::round(x * 1e5) / 1e5;
  return r == 0 ? 0 : r;
}


// what each sidebar row does: the second and later lines of its popup (the first is its name)
const std::map<std::string, std::string>& sideHelp()
{
  static const std::map<std::string, std::string> kHelp = {
    // tabs and the handle
    {"tab:item", "The selection: its name, location, rotation, scale\nand size, typed or dragged."},
    {"tab:tool", "Selection mode, gizmo, pivot, orientation,\nsnapping, mirror and new shapes."},
    {"tab:view", "The view: lens, clipping, 3D cursor, display\nand the camera with its render output."},
    {"tab:anim", "Animation: frames, keyframes, tracks\nand the parent of objects."},
    {"tab:rig", "Armature and bones: display, IK, parenting\nand weights."},
    {"tab:face", "PS1/N64 expressions: faces whose texture\nchanges by frame (eyes, mouths)."},
    {"tab:mat", "Materials: their faces, color, texture layers,\nalpha, emission and settings for game engines."},
    {"tab:mod", "Modifiers of the active object: Mirror,\nSubdivision Surface and Boolean. The model keeps the faces\nas you edit them; the view, renders and exports\nshow the result. Also Shade Smooth / Flat."},
    {"mod.add", "Adds a modifier at the end of the list:\nMirror, Subdivision Surface or Boolean."},
    {"tab:fx", "Camera effects: a PS1 / N64 look and palettes\non the picture of the active camera."},
    {"tab:light", "Lights (Point, Sun, Spot) and the world's\nambient light. Camera renders use them;\nthe viewport shows them in Rendered view (Shift+Z)."},
    {"lt.rendered", "The viewport shows the scene's lights and shadows\n(Shift+Z). Off: the fixed light of Solid view."},
    {"lt.ambientFg", "The color of the light that reaches every surface."},
    {"lt.ambient", "How strong the ambient light is (0: none)."},
    {"lt.pick:", "Selects this light."},
    {"lt.addPoint", "A light that shines in all directions\nfrom a point (a lamp)."},
    {"lt.addSun", "Light from far away in one direction:\nthe same everywhere (the sun)."},
    {"lt.addSpot", "A cone of light (a spotlight)."},
    {"lt.name", "The light's name."},
    {"lt.type", "Point, Sun or Spot."},
    {"lt.colorFg", "The light's color from the foreground color."},
    {"lt.power", "Point and Spot: watts (1000 W lights a surface\nabout 4.5 units away fully). Sun: 1 is full light."},
    {"lt.spotSize", "The angle of the cone, in degrees."},
    {"lt.spotBlend", "How soft the edge of the cone is (0..1)."},
    {"lt.shadow", "Hard shadows: what is between the light\nand a surface keeps the light off it."},
    {"lt.loc", "Where the light is."},
    {"lt.rot", "Where the light points (Sun, Spot)."},
    {"lt.aim", "Points the light at the 3D cursor."},
    {"lt.size", "How big the light is drawn in the viewport."},
    {"lt.key", "Keyframe of the light at this frame:\nlocation, rotation, color, power, cone, shadow (Pose Mode).\nThe values change smoothly between keys; the shadow changes at the key."},
    {"lt.worldKey", "Keyframe of the World at this frame: ambient color and strength (Pose Mode).\nThe ambient light changes smoothly between keys."},
    {"lt.worldUnkey", "Delete the World keyframe at this frame."},
    {"lt.unkey", "Deletes the light's keyframe at this frame."},
    {"lt.delete", "Deletes the light (X)."},
    {"tab:audio", "The sounds of the animation: a bank of sounds\n(WAV, OGG, MP3, FLAC, MIDI) and tracks of clips\nthat play with the animation and go in the videos."},
    {"au.panel", "Shows the audio tracks above the timeline\n(the Audio button of the timeline)."},
    {"au.sound:", "Selects this sound of the bank."},
    {"au.import", "Reads a sound file into the model (it is saved\ninside the .ase3d) and puts it at the current frame."},
    {"au.place", "Puts the selected sound on the active track\nat the current frame."},
    {"au.removeSound", "Removes the sound from the model, with its clips."},
    {"au.track:", "Makes this track the active one."},
    {"au.addTrack", "Adds an empty track."},
    {"au.trackName", "The track's name."},
    {"au.trackVolume", "The volume of the whole track (1: as it is)."},
    {"au.mute", "The track is not heard."},
    {"au.solo", "Only the soloed tracks are heard."},
    {"au.removeTrack", "Removes the track and its clips."},
    {"au.start", "The frame where the clip starts."},
    {"au.offset", "Seconds cut from the start of the sound."},
    {"au.length", "Seconds of the sound that are heard."},
    {"au.volume", "The clip's volume (1: as it is)."},
    {"au.fadeIn", "Seconds the clip takes to go up from silence."},
    {"au.fadeOut", "Seconds the clip takes to go down to silence."},
    {"au.split", "Cuts the selected clip in two at the current frame (K)."},
    {"au.deleteClip", "Deletes the selected clip (X)."},
    {"au.export", "Writes the mix of all the tracks, over the\nwhole timeline, to a WAV file."},
    {"cam.bgPreset", "The background of the renders: transparent,\nphoto studio or showcase backdrops, sky,\nchroma key screens."},
    {"cam.bg", "Transparent, one color, or a gradient\nfrom top to bottom or from the center out."},
    {"cam.bgFg", "The first background color from the foreground color."},
    {"cam.bg2Fg", "The second background color from the foreground color."},
    {"fx.camera", "The camera the effects belong to: the active one.\nEach camera has its own effects."},
    {"fx.on", "Turns the effects of this camera on or off.\nThey change Render, the Camera Preview\nand the render command. Not the 3D view."},
    {"fx.preset", "A whole look at once. Changing a value\nafter it makes it Custom."},
    {"fx.pixel", "Size of a picture pixel in output pixels:\nthe picture is drawn smaller and made bigger\nin square pixels. 1: off."},
    {"fx.colorBits", "Bits a color channel keeps: 5 is the PS1's\n15-bit color. 8: off."},
    {"fx.dither", "Mixes the color steps with a fixed pattern:\nthe PS1's 4x4 or a 2x2 one."},
    {"fx.saturation", "0 is gray, 1 the colors as they are, 2 stronger."},
    {"fx.tintFg", "Multiplies the picture by the foreground color."},
    {"fx.tintReset", "No tint (white)."},
    {"fx.scanlines", "How dark the gaps between the lines are,\nas on a CRT. 0: off."},
    {"fx.snap", "Vertices on a grid of this many pixels:\nthe model jumps as on the PS1. 0: off."},
    {"fx.affine", "Textures without the perspective correction:\nthey warp as on the PS1. 0: correct, 1: affine."},
    {"fx.filter", "Nearest texel (pixel art) or the N64's\nthree-point filter (soft)."},
    {"fx.texBits", "Bits a color channel of the textures keeps:\n5 is the PS1's. 8: off."},
    {"fx.drawDist", "Faces farther than this are not drawn\nand appear as the camera comes near. 0: off."},
    {"fx.fog", "Mixes the far parts with the fog color,\nfrom Fog Start to Fog End."},
    {"fx.fogFg", "The fog color: the foreground color."},
    {"fx.fogStart", "Distance from the camera where the fog starts."},
    {"fx.fogEnd", "Distance from the camera where the fog is full."},
    {"fx.palMode", "Nearest Color: each pixel takes the nearest\ncolor of the palette. Tones by Brightness:\nthe palette's tones from dark to light (Game Boy)."},
    {"fx.palette", "The palette of the Palette mode."},
    {"fx.tones", "How many tones Tones by Brightness uses (2 to 8)."},
    {"fx.outline", "Draws lines on the edges of the picture,\nas in a cartoon."},
    {"fx.outlineFg", "The line color: the foreground color."},
    {"fx.outlineWidth", "Thickness of the lines in picture pixels (1 to 8)."},
    {"fx.outlineEdges", "Silhouette: only around the model.\nObjects: also where two objects meet.\nAll Edges: also at creases and depth gaps."},
    {"fx.outlinePos", "Outside: the line goes on the far side of the edge\n(the model keeps its size). Inside: on the near side."},
    {"fx.outlineAngle", "All Edges: two faces with more than this angle\nbetween them make a line."},
    {"fx.lens", "Barrel: lines bend out, the center comes near.\nPincushion: lines bend in.\nFisheye: a round picture with a wide view."},
    {"fx.lensAmount", "How strong the distortion is (0 to 1)."},
    {"fx.chroma", "Red and blue move apart toward the corners,\nas with a cheap lens. Picture pixels at the corners."},
    {"fx.vignette", "Makes the corners darker (0 to 1)."},
    {"fx.brightness", "Adds light to the picture (-1 to 1)."},
    {"fx.contrast", "Moves the colors away from the middle gray:\n1 is as it is, 0 is all gray."},
    {"fx.gamma", "Above 1 the dark parts get lighter,\nbelow 1 they get darker."},
    {"fx.celBands", "Cel shading: the light in this many bands\n(2 to 8), as in a cartoon. Off below 2."},
    {"fx.ao", "Ambient occlusion: corners and creases\nget darker (0 to 1)."},
    {"fx.aoRadius", "How far a corner darkens, in picture pixels."},
    {"fx.silhouette", "The whole model in one color."},
    {"fx.silhouetteFg", "The silhouette color: the foreground color."},
    {"fx.heightFog", "Fog near the ground, in the fog color (0 to 1)."},
    {"fx.heightFogLevel", "The height where the height fog ends."},
    {"fx.heightFogFade", "The height over which the height fog fades out."},
    {"fx.dofBlur", "Depth of field: how blurred the parts out of\nfocus get, in picture pixels. 0: off."},
    {"fx.dofFocus", "Distance from the camera that is in focus."},
    {"fx.dofRange", "How much in front of and behind the focus\nstays sharp."},
    {"fx.bloom", "The light parts glow around them (0 to 2)."},
    {"fx.bloomThreshold", "Brightness from which a part glows (0 to 1)."},
    {"fx.bloomRadius", "How far the glow goes, in picture pixels."},
    {"fx.grain", "Film grain, new on each frame (0 to 1)."},
    {"fx.vhs", "A VHS tape: lines that shake, a band that tears\nand smeared color (0 to 1)."},
    {"fx.motionBlur", "Animation renders: mixes this many moments of\nthe last half frame. Off: 0."},
    {"fx.ink", "Halftone: dots, bigger where it is dark.\nHatching: lines, more where it is dark."},
    {"fx.inkSize", "Size of the dots or the gap between the lines,\nin picture pixels."},
    {"fx.letterbox", "Black bars that give the picture this shape,\nas in a film."},
    {"fx.border", "A frame around the picture, in picture pixels."},
    {"fx.borderFg", "The frame color: the foreground color."},
    // Material
    {"mat.new", "A new material, given at once to the selected\nfaces (or objects) that have none."},
    {"mat.dup", "A copy of the active material."},
    {"mat.del", "Deletes the active material: its faces\nshow the sprite again."},
    {"mat.unused", "Deletes the materials no face uses."},
    {"mat.assign", "Gives the active material to the selected faces\n(Object Mode: to every face of the selected objects)."},
    {"mat.select", "Selects the faces of the active material."},
    {"mat.deselect", "Deselects the faces of the active material."},
    {"mat.clear", "The selected faces get no material:\nthey show the sprite again."},
    {"mat.name", "The name of the active material.\nClick to type a new one."},
    {"mat.color", "Base Color: multiplies the texture\n(white keeps it as it is). A is the opacity."},
    {"mat.fg", "The program's foreground color becomes the base color."},
    {"mat.texture", "The sprite layer that is the material's texture.\nPainting its faces paints this layer."},
    {"mat.newTex", "A new layer for the material's texture, filled\nwith its base color, the sprite's size."},
    {"mat.newSprite", "A sprite of its own for the material's texture, kept\nin the file: its own size, layers and frames."},
    {"mat.editSprite", "Opens the material's texture sprite in a tab of its own,\nwith its own timeline. Its changes go into the model."},
    {"mat.dropSprite", "The material stops using its own texture sprite\n(it is taken out of the file; Undo brings it back)."},
    {"mat.texW", "The texture's width in its layer (from the left).\n0: the whole sprite."},
    {"mat.texH", "The texture's height in its layer (from the top).\n0: the whole sprite."},
    {"mat.metallic", "0: not metal, 1: metal (exported to the engines)."},
    {"mat.roughness", "0: mirror-like, 1: matte (exported to the engines)."},
    {"mat.normal", "A layer with a normal map (exported)."},
    {"mat.normalScale", "How strong the normal map is."},
    {"mat.emission", "Light the material gives: added after the shading."},
    {"mat.emStrength", "How strong the emission is."},
    {"mat.emTex", "A layer with the emission map (exported)."},
    {"mat.alpha", "Opaque: alpha ignored. Alpha Clip: texels under the\nthreshold are holes. Alpha Blend: see-through (engines)."},
    {"mat.cutoff", "Alpha Clip: the opacity from which a texel is drawn."},
    {"mat.cull", "Hides the back of the faces."},
    {"pd.density", "Texture pixels per unit of the model: the size of a pixel\non the model. Saved in the model; every new UV uses it."},
    {"pd.preset", "Pixel sizes ready to use: Chunky 8, Standard 16,\nFine 32, Detailed 64 pixels per unit."},
    {"pd.useMeasured", "Takes the density the UVs of these faces have now\n(the selection, or the whole model)."},
    {"pd.unwrap", "Lays the selected faces (or all) flat with their true shape\nat this density: no stretched pixels, the up of the world\npointing up. The painting goes along to the new UVs."},
    {"pd.fit", "Grows the texture to the size the whole model needs at this\ndensity (it never shrinks), then lays every face flat on it.\nThe painting goes along."},
    {"pd.bleed", "The paint bucket on the model, and filling the selected faces,\ngo this many texels past the edge of the faces\n(never over the other faces of the texture)."},
    {"pd.dilRadius", "How far the dilation spreads the colors of the art\ninto the transparent texels around it."},
    {"pd.dilCrop", "First clears the painted texels this close to a\ntransparent one (a soft or dirty edge), then fills them\nagain from further inside."},
    {"pd.dilateLayer", "Fills the transparent texels around the art of the layer\nselected in the material's sprite with the nearest color.\nOne undo step."},
    {"pd.dilateTexture", "Spreads what all the visible layers show into the\ntransparent texels, on a new layer (Dilation) under the\nothers: the art stays as it is."},
    {"pd.sg:", "A group of stacked faces: they share one spot of the\ntexture. Click for what to do with it."},
    {"pd.jg:", "A group of joined faces: the unwrap lays them out as\none piece. Click for what to do with it."},
    {"pd.sgclear", "Takes every stack apart: each face gets its own\nspot in the next unwrap."},
    {"pd.jgclear", "Takes every joined group apart: the next unwrap\nlays the faces out by plane again."},
    {"mat.art", "The frame of the sprite this material's textures show at\nthis frame of the animation. Changing it keys it here:\nthe material gets its own art timeline (the keys show\nin the timeline while the Material tab is open)."},
    {"mat.artKey", "Keys the art frame shown now at this frame (I)."},
    {"mat.artUnkey", "Deletes the art key at this frame (Alt+I)."},
    {"mat.artClear", "Deletes every art key of this track: the textures\nshow the frame the animation is at again."},
    {"mat.unlit", "No light or shade: the texture as painted\n(KHR_materials_unlit in glTF)."},
    {"mat.filter", "Nearest keeps the pixels sharp in the engines;\nLinear smooths them."},
    {"mat.wrap", "Past the border of the texture: repeat it,\nstretch its edge (clamp) or mirror it."},
    {"close", "Closes the sidebar (N opens it again)."},
    {"open", "Opens the sidebar (N)."},
    // Item
    {"name", "The name of the active object.\nClick to type a new one."},
    {"loc", "Where the selection is.\nDrag left / right or click to type."},
    {"rot", "Turns the selection by this angle\n(the rotation goes into the mesh)."},
    {"scale", "Scales the selection by this factor\n(the scale goes into the mesh)."},
    {"dim", "The size of the selection's box\non this axis."},
    // Tool
    {"mode", "Object Mode works on whole objects,\nEdit Mode on vertices, edges and faces."},
    {"select", "What a click selects in Edit Mode:\nvertices, edges or faces (1, 2, 3)."},
    {"gizmo", "The handles drawn on the selection:\nmove, rotate, scale, all, or off (T)."},
    {"pivot", "The center of rotate and scale: the selection,\nthe origin or the 3D cursor."},
    {"orient", "The axes of the gizmo and of X / Y / Z:\nGlobal, Local, Normal, Gimbal, View, Cursor, Parent."},
    {"snap", "Moves go in steps of the grid\n(Ctrl while moving inverts it)."},
    {"grid", "The step of the snapping grid (- / =)."},
    {"mirror", "Edits are repeated on the other side\nof the X or Y axis."},
    {"mirZ", "Edits are repeated on the other side\nof the Z axis (up and down)."},
    {"mirOff", "Where the mirror plane is,\nfrom the origin."},
    {"mirClip", "Vertices stop on the mirror plane\ninstead of crossing it."},
    {"mirMerge", "Mirrored vertices within this distance\nof the plane snap onto it (merge)."},
    {"weldDist", "Merge by Distance merges the vertices\ncloser than this (Mesh > Merge)."},
    {"sides", "How many sides new cylinders, cones\nand spheres have."},
    {"addArmature", "A new armature: one bone at the 3D cursor.\nOpens Bone Edit to shape it."},
    {"addBone", "A bone connected to the tail of the active bone\n(at the 3D cursor when there is none)."},
    // View
    {"proj", "Perspective (things far away look smaller)\nor Orthographic (Numpad 5)."},
    {"lens", "The focal length of the view:\nsmaller is wider."},
    {"clipStart", "Things nearer than this\nare not drawn."},
    {"clipEnd", "Things farther than this\nare not drawn."},
    {"dist", "How far the view is\nfrom the point it turns around."},
    {"cur", "Where the 3D cursor is: new shapes,\nbones and cameras go there."},
    {"curRot", "How the 3D cursor is turned\n(the Cursor orientation uses it)."},
    {"curReset", "Puts the 3D cursor back\nat the origin."},
    {"curToSel", "Puts the 3D cursor at the center\nof the selection."},
    {"selToCur", "Moves the selection\nto the 3D cursor."},
    {"xray", "See and select through the model."},
    {"shading", "Light and shade on the faces\n(off: the texture only)."},
    {"wire", "Draws only the edges of the faces."},
    {"checker", "The floor as a checkerboard\ninstead of grid lines."},
    {"faceorient", "Paints the front of the faces blue\nand the back red."},
    {"cam.view", "Looks through the active camera."},
    {"cam.lock", "In Camera View, moving the view\nmoves the camera too."},
    {"cam.passe", "How dark the area outside\nthe camera frame is."},
    {"cam.addCam", "A new camera where the view is."},
    {"cam.align", "Moves the active camera\nto the current view."},
    {"cam.outW", "Width of the rendered image, in pixels."},
    {"cam.outH", "Height of the rendered image, in pixels."},
    {"cam.useRegion", "Renders only a part of the camera frame\n(drag its corners in Camera View)."},
    {"cam.crop", "The rendered image has the size\nof the region only."},
    {"cam.renderImage", "Renders this frame from the active camera\ninto a new sprite."},
    {"cam.renderAnim", "Records a video of every frame through\nthe active camera: mp4 (H.264),\navi, or frames into an .ase file."},
    {"cam.renderFrames", "Renders every frame from the active camera\ninto a sprite sheet: you choose\nthe columns and rows."},
    {"cam.renderKeys", "Renders only the frames with keyframes."},
    {"cam.renderTurntable", "Renders a full orbit around the model\n(turntable, 24 frames) into a new sprite."},
    {"panel:outliner", "The tree of objects, bones, cameras\nand animations, in a tab."},
    {"panel:uv", "The UV editor, in a tab."},
    {"panel:campreview", "What the active camera sees, in a tab."},
    // the selected camera (Item tab)
    {"cam.name", "The camera's name."},
    {"cam.loc", "Where the camera is."},
    {"cam.rot", "Where the camera looks."},
    {"cam.type", "Perspective or Orthographic."},
    {"cam.dist", "How much an orthographic camera sees."},
    {"cam.lens", "The focal length: smaller is wider."},
    {"cam.shiftX", "Moves the frame sideways\nwithout turning the camera."},
    {"cam.shiftY", "Moves the frame up and down\nwithout turning the camera."},
    {"cam.clipStart", "Things nearer than this are not rendered."},
    {"cam.clipEnd", "Things farther than this are not rendered."},
    {"cam.size", "How big the camera is drawn in the view."},
    {"cam.key", "Keeps the camera's place and lens\nat this frame."},
    {"cam.unkey", "Removes the camera's keyframe\nat this frame."},
    {"cam.active", "This camera renders\nand Numpad 0 looks through it."},
    {"cam.look", "Looks through this camera."},
    // Anim
    {"an.mode", "Object Mode, Pose Mode (animate),\nBone Edit or Weight Paint."},
    {"an.frame", "The frame shown."},
    {"an.fps", "Frames per second of the animation."},
    {"an.key", "Keeps the pose of the selection\nat this frame."},
    {"an.unkey", "Removes the keyframe of the selection\nat this frame."},
    {"an.interp", "How the values go from one keyframe\nto the next: Constant, Linear or Bezier."},
    {"an.autoKey", "In Pose Mode, moving, posing, painting or editing\na sidebar variable inserts keyframes by itself."},
    {"an.play", "Plays the animation (Space)."},
    {"an.timeline", "Shows or hides the timeline."},
    {"an.graph", "The curves of the active item,\nto edit them."},
    {"an.linkCels", "Frames whose textures are the same\nshare one image."},
    {"an.track", "The animation (action) shown and keyed."},
    {"an.trackName", "The track's name."},
    {"an.trackLen", "How many frames the track has."},
    {"an.fake", "Keeps the track saved\neven when nothing uses it."},
    {"an.newTrack", "A new, empty track."},
    {"an.copyTrack", "A copy of this track."},
    {"an.delTrack", "Deletes this track."},
    {"an.parent", "The selected objects follow the active one."},
    {"an.clearParent", "The selected objects stop following\ntheir parent."},
    {"an.visible", "Shows or hides the object\nfrom this frame on."},
    // Rig
    {"an.boneDisplay", "How the bones are drawn: Octahedral, Stick,\nB-Bone, Envelope or Wire."},
    {"an.boneNames", "Shows each bone's name next to it."},
    {"an.boneWire", "Draws the bones as outlines only."},
    {"an.autoIK", "In Pose Mode, G on a bone moves its chain:\nthe parent bones bend to follow it."},
    {"an.autoIKLen", "How many parent bones Auto IK bends\n(Connected: up to the first loose bone)."},
    {"an.autoIKPlane", "Keeps the IK chain on one plane (2D),\nor free in 3D."},
    {"an.addArmature", "A new armature: one bone at the 3D cursor."},
    {"an.addBone", "A bone connected to the tail of the active bone\n(at the 3D cursor when there is none)."},
    {"an.parentMenu", "Makes the selected bones children of the active bone:\nConnected or Keep Offset."},
    {"an.delBones", "Deletes the selected bones; their children\ngo to the deleted bone's parent."},
    {"an.selBones", "Selects every bone of the armature, and only the bones\n(in Pose Mode and Bone Edit; not the hidden ones)."},
    {"an.autoWeights", "Gives the selected meshes weights from their\ndistance to each bone, so the bones move them."},
    {"an.clearWeights", "Removes the bone weights of the selected meshes."},
    {"an.boneName", "The active bone's name."},
    {"an.deform", "The bone moves the mesh\n(off: a control bone)."},
    {"an.connect", "The bone's head stays\non its parent's tail."},
    {"an.ikTarget", "The bone this chain reaches for (IK)."},
    {"an.ikChain", "How many bones the IK bends."},
    {"an.ikPole", "A bone the chain's knee or elbow points to."},
    {"an.ikPoleAngle", "Turns the chain around\nthe line to its target."},
    {"an.ikInf", "How much the IK moves the bones\n(0: not at all)."},
    {"an.ikStretch", "How much the bones may stretch\nto reach the target."},
    {"an.ikIter", "How many steps the IK solver takes."},
    {"an.ikPlane", "Keeps this IK chain on one plane (2D)."},
    {"an.wValue", "The weight the brush paints (0 to 1).\nDrag along the bar."},
    {"an.wRadius", "The size of the weight brush, in pixels.\nDrag along the bar; [ and ] in the view."},
    {"an.rigid", "The selected objects follow the active bone\nwhole, without weights."},
    // Face
    {"an.newExpr", "A new expression from the selected faces\n(pick them in Edit Mode first): 4 cells,\neach a copy of their drawing to change."},
    {"an.copyNext", "Copies the drawing shown onto the next cell\nand shows it from this frame: paint the change."},
    {"an.expr", "The expression the buttons below change."},
    {"an.prevCell", "Shows the previous drawing\nof the expression from this frame."},
    {"an.nextCell", "Shows the next drawing\nof the expression from this frame."},
    {"an.cellCount", "How many drawings (cells)\nthe expression has (new ones start\nas a copy of the first)."},
    {"an.cellCols", "How many cells side by side\nin the texture."},
    {"an.cellW", "Width of each cell, in texture pixels."},
    {"an.cellH", "Height of each cell, in texture pixels."},
    {"an.selExpr", "Selects the faces of this expression."},
    {"an.delExpr", "Deletes this expression\n(the faces stay)."},
    {"an.hideKey", "Hides the selected objects\nfrom this frame on."},
    {"an.showKey", "Shows the selected objects\nfrom this frame on."},
    {"an.pickCell", "Shows this drawing from this frame on\n(a keyframe of the expression)."},
    {"an.limLock", "The bone cannot turn\naround this axis."},
    {"an.limOn", "The bone turns around this axis\nonly between Min and Max."},
    {"an.limLo", "The smallest angle allowed\naround this axis."},
    {"an.limHi", "The largest angle allowed\naround this axis."},
  };
  return kHelp;
}

} // namespace

// ===== the selection =====

std::set<int> Editor::sideVerts() const
{
  if (m_objMode) {
    std::set<int> s;
    for (int fi : m_selF)
      if (fi >= 0 && fi < int(m_mesh.faces.size()))
        s.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
    return s;
  }
  return selVerts();
}

int Editor::sideParent(Vec3* center, Axes* axes) const
{
  if (!m_objMode || m_animMode != AnimMode::None || !m_activeObj || !m_selObj.count(m_activeObj)) return 0;
  const auto it = m_mesh.anim.objs.find(m_activeObj);
  if (it == m_mesh.anim.objs.end() || !it->second.parent) return 0;
  const int par = it->second.parent;
  std::set<int> vs;
  for (int fi : facesOfObjects({par}))
    vs.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
  Vec3 lo, hi;
  if (vs.empty() || !bounds(m_mesh, lo, hi, &vs)) return 0;
  if (center) *center = {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  if (axes) *axes = objectAxes(par).value_or(kGlobalAxes);
  return par;
}

// Edit Mode: the median of the vertices; Object Mode: the center of the bounds
std::optional<Vec3> Editor::sideCenter(const std::set<int>& vs) const
{
  if (vs.empty()) return std::nullopt;
  if (!m_objMode) {
    Vec3 c{{0, 0, 0}};
    for (int vi : vs)
      for (int i = 0; i < 3; ++i) c[i] += m_mesh.verts[vi].p[i];
    for (int i = 0; i < 3; ++i) c[i] /= double(vs.size());
    return c;
  }
  Vec3 lo, hi;
  if (!bounds(m_mesh, lo, hi, &vs)) return std::nullopt;
  return Vec3{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
}

void Editor::sideBeginEdit()
{
  m_sideEditing = true;
  m_sidePoseLastAng = 0;
  m_sidePoseLastScale = 1;
  m_sideSnap = m_mesh.verts;
  m_sideAxesSnap = m_mesh.objAxes;
  m_sideObjSnap = m_mesh.anim.objs;
  m_sideLabel.clear();
  m_sideNoKey = false;
}

void Editor::sideEndEdit()
{
  if (!m_sideEditing) return;
  m_sideEditing = false;
  m_sideSnap.clear();
  const bool was = m_keyingNow;
  if (m_sideNoKey) m_keyingNow = true;
  if (!m_sideLabel.empty()) changed(m_sideLabel);
  m_keyingNow = was;
  m_sideNoKey = false;
  m_sideLabel.clear();
}

void Editor::sideXform(const std::function<Vec3(const Vec3&)>& fn, const std::string& label)
{
  const std::set<int> vs = sideVerts();
  if (vs.empty()) return;
  std::vector<MovedVert> moved;
  for (int vi : vs) {
    Vec3& p = m_mesh.verts[vi].p;
    moved.push_back({vi, p});
    const Vec3 q = fn(p);
    for (int i = 0; i < 3; ++i) p[i] = cleanNum(q[i]);
  }
  moveChildren(fn, vs);   // the children go with their parents
  mirrorFollow(moved);
  if (m_sideEditing) {
    m_sideLabel = label;
    m_dirty = true;
  }
  else
    changed(label);
}

// ===== values =====

double Editor::sideValue(const std::string& id, int i) const
{
  if (id.rfind("an.", 0) == 0) return animSideValue(id.substr(3), i);
  if (id.rfind("cam.", 0) == 0) return cameraSideValue(id.substr(4), i);
  if (id.rfind("mat.", 0) == 0) return materialSideValue(id.substr(4), i);
  if (id.rfind("pd.", 0) == 0) return densitySideValue(id.substr(3));
  if (id.rfind("fx.", 0) == 0) return fxSideValue(id.substr(3));
  if (id.rfind("mod.", 0) == 0) return modSideValue(id.substr(4));
  if (id.rfind("lt.", 0) == 0) return lightSideValue(id.substr(3), i);
  if (id.rfind("au.", 0) == 0) return audioSideValue(id.substr(3), i);
  const int k = i >= 0 && i < 3 ? kAx[i] : 0;
  if (id == "loc") {
    const auto c = sideCenter(sideVerts());
    if (!c) return 0;
    Vec3 pc;
    Axes pa;
    if (sideParent(&pc, &pa)) return dot(sub(*c, pc), pa[i >= 0 && i < 3 ? i : 0]);   // from the parent
    return (*c)[k];
  }
  if (id == "rot") return 0;
  if (id == "scale") return 1;
  if (id == "dim") {
    Vec3 lo, hi;
    const std::set<int> vs = sideVerts();
    if (vs.empty() || !bounds(m_mesh, lo, hi, &vs)) return 0;
    return hi[k] - lo[k];
  }
  if (id == "grid") return grid * kGridShown;
  if (id == "mirOff") return mirror.off[mirror.last] * kGridShown;
  if (id == "mirMerge") return mirror.merge * kGridShown;
  if (id == "weldDist") return weldDist * kGridShown;
  if (id == "lens") return m_view.lens;
  if (id == "clipStart") return m_view.clipStart;
  if (id == "clipEnd") return m_view.clipEnd;
  if (id == "dist") return m_view.dist;
  if (id == "cur") return cursor3d[k];
  if (id == "curRot") return cursorRot[i >= 0 && i < 3 ? i : 0];
  if (id == "sides") return sides;
  return 0;
}

void Editor::sideSet(const std::string& id, int i, double x)
{
  if (!(x == x)) return;
  if (id.rfind("an.", 0) == 0) {
    animSideSet(id.substr(3), i, x);
    return;
  }
  if (id.rfind("cam.", 0) == 0) {
    cameraSideSet(id.substr(4), i, x);
    return;
  }
  if (id.rfind("mat.", 0) == 0) {
    materialSideSet(id.substr(4), i, x);
    return;
  }
  if (id.rfind("pd.", 0) == 0) {
    densitySideSet(id.substr(3), x);
    return;
  }
  if (id.rfind("fx.", 0) == 0) {
    fxSideSet(id.substr(3), x);
    return;
  }
  if (id.rfind("mod.", 0) == 0) {
    modSideSet(id.substr(4), x);
    return;
  }
  if (id.rfind("lt.", 0) == 0) {
    lightSideSet(id.substr(3), i, x);
    return;
  }
  if (id.rfind("au.", 0) == 0) {
    audioSideSet(id.substr(3), i, x);
    return;
  }
  const int k = i >= 0 && i < 3 ? kAx[i] : 0;
  // a number drag starts again from the vertices it began with
  if (m_sideEditing && (id == "loc" || id == "rot" || id == "scale" || id == "dim")) {
    for (size_t vi = 0; vi < m_sideSnap.size() && vi < m_mesh.verts.size(); ++vi)
      m_mesh.verts[vi].p = m_sideSnap[vi].p;
    m_mesh.objAxes = m_sideAxesSnap;
    for (const auto& kv : m_sideObjSnap)
      if (m_mesh.anim.objs.count(kv.first)) m_mesh.anim.objs[kv.first].origin = kv.second.origin;
  }
  // a child: its location, rotation and scale are along its parent's axes, from the parent
  Vec3 pc;
  Axes pa = kGlobalAxes;
  const bool child = sideParent(&pc, &pa) > 0;
  const int ai = i >= 0 && i < 3 ? i : 0;
  if (id == "loc") {
    if (sidePoseSet(id, i, x)) {
      m_dirty = true;
      return;
    }
    const auto c = sideCenter(sideVerts());
    if (!c) return;
    if (child) {
      const double d = x - dot(sub(*c, pc), pa[ai]);
      if (d == 0) return;
      const Vec3 dv = mul(pa[ai], d);
      sideXform([&](const Vec3& p) { return add(p, dv); }, "Location");
      m_dirty = true;
      return;
    }
    const double d = x - (*c)[k];
    if (d == 0) return;
    sideXform([&](const Vec3& p) { Vec3 q = p; q[k] = p[k] + d; return q; }, "Location");
  }
  else if (id == "rot") {
    if (sidePoseSet(id, i, x)) {
      m_dirty = true;
      return;
    }
    if (x == 0) return;
    const Vec3 c = pivotOf(sideVerts());
    const Vec3 a = child ? pa[ai] : kAxDir[ai];
    turnObjectAxes(std::map<int, std::array<Vec3, 3>>(m_mesh.objAxes), a, x * kPi / 180);
    sideXform([&](const Vec3& p) { return rotatePoint(p, c, a, x * kPi / 180); }, "Rotation");
  }
  else if (id == "scale" || id == "dim") {
    if (id == "scale" && sidePoseSet(id, i, x)) {
      m_dirty = true;
      return;
    }
    const std::set<int> vs = sideVerts();
    Vec3 lo, hi;
    if (vs.empty() || !bounds(m_mesh, lo, hi, &vs)) return;
    double f = x;
    Vec3 c = pivotOf(vs);
    if (id == "dim") {
      const double cur = hi[k] - lo[k];
      if (cur <= 1e-9 || x <= 0) return;
      f = x / cur;
      c = {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
    }
    if (f == 1) return;
    if (f == 0) f = 0.001;
    if (child && id == "scale") {
      const Vec3 a = pa[ai];
      sideXform([&](const Vec3& p) { return add(p, mul(a, dot(sub(p, c), a) * (f - 1))); }, "Scale");
    }
    else
      sideXform([&](const Vec3& p) { Vec3 q = p; q[k] = c[k] + (p[k] - c[k]) * f; return q; },
                id == "dim" ? "Dimensions" : "Scale");
  }
  else if (id == "grid") setGrid(x / kGridShown);
  else if (id == "mirOff") setMirrorOffset(x / kGridShown);
  else if (id == "mirMerge") mirror.merge = std::max(0.0, std::min(5.0, x / kGridShown));
  else if (id == "weldDist") weldDist = std::max(0.0, std::min(5.0, x / kGridShown));
  else if (id == "lens") m_view.lens = std::max(1.0, std::min(500.0, x));
  else if (id == "clipStart") m_view.clipStart = std::max(0.001, std::min(x, m_view.clipEnd - 0.001));
  else if (id == "clipEnd") m_view.clipEnd = std::max(m_view.clipStart + 0.001, std::min(100000.0, x));
  else if (id == "dist") m_view.dist = std::max(0.05, std::min(1000.0, x));
  else if (id == "cur") cursor3d[k] = cleanNum(x);
  else if (id == "curRot") cursorRot[i >= 0 && i < 3 ? i : 0] = cleanNum(x);
  else if (id == "sides") {
    sides = std::max(3, std::min(64, int(std::round(x))));
    for (int i = 0; i < 8; ++i) {
      const Primitive k = Primitive(i);
      if (k == Primitive::Cylinder || k == Primitive::Cone || k == Primitive::Sphere || k == Primitive::Prism)
        m_primParams[i].sides = sides;
    }
  }
  m_dirty = true;
}

std::string Editor::sideText(const std::string& id) const
{
  if (id.rfind("an.", 0) == 0) return animSideText(id.substr(3));
  if (id.rfind("mat.", 0) == 0) return materialSideText(id.substr(4));
  if (id == "cam.name" && m_selCam && m_selCam <= int(model().cameras.size()))
    return model().cameras[m_selCam - 1].name;
  if (id == "lt.name" && lightSelected()) return model().lights[size_t(m_selLight - 1)].name;
  if (id.rfind("au.", 0) == 0) return audioSideText(id.substr(3));
  if (id == "name" && m_activeObj) return objName(m_activeObj);
  return "";
}

void Editor::sideSetText(const std::string& id, const std::string& text)
{
  if (id.rfind("an.", 0) == 0) {
    animSideSetText(id.substr(3), text);
    return;
  }
  if (id.rfind("mat.", 0) == 0) {
    materialSideSetText(id.substr(4), text);
    return;
  }
  if (id.rfind("au.", 0) == 0) {
    audioSideSetText(id.substr(3), text);
    return;
  }
  if (id == "lt.name") {
    if (!lightSelected() || text.empty()) return;
    std::string s = text;
    for (char& c : s)
      if (c == '\r' || c == '\n') c = ' ';
    Light& l = camModel().lights[size_t(m_selLight - 1)];
    if (s == l.name) return;
    Mesh& m = camModel();
    l.name = s;
    for (const Light& o : m.lights)
      if (&o != &l && o.name == s) {
        l.name = uniqueLightName(m, s);
        break;
      }
    changed("Rename Light");
    return;
  }
  if (id == "cam.name") {
    if (!m_selCam || m_selCam > int(model().cameras.size()) || text.empty()) return;
    std::string s = text;
    for (char& c : s)
      if (c == '\r' || c == '\n') c = ' ';
    Mesh& m = camModel();
    if (m.cameras[m_selCam - 1].name == s) return;
    m.cameras[m_selCam - 1].name = "";
    m.cameras[m_selCam - 1].name = uniqueCameraName(m, s);
    changed("Rename Camera");
    return;
  }
  if (id != "name" || !m_activeObj || text.empty()) return;
  std::string s = text;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  m_mesh.objNames[m_activeObj] = s;
  changed("Rename Object");
}

// ===== layout =====

// the bottom of the strip of tabs (with its fold button)
int Editor::sideTabsBottom() const
{
  return ui(kPad) + headerH() + 4 + 3 + 11 * (ui(kTabH) + 2) + 4 + ui(12);
}

bool Editor::sideContains(double x, double y) const
{
  for (const SideItem& it : sideItems())
    if (x >= it.x && y >= it.y && x < it.x + it.w && y < it.y + it.h) return true;
  if (!sideOpen) return false;
  const int x0 = m_w - ui(kSideW) - 2, top = ui(kPad) + headerH() + 4;
  return x >= x0 && x < m_w && y >= top && y < m_h - kFootH - timelineH();
}

std::vector<SideItem> Editor::sideItems() const
{
  std::vector<SideItem> out;
  const int top = ui(kPad) + headerH() + 4;
  const int x1 = m_w - 2;
  if (!sideOpen) {
    // a small handle at the right edge opens it
    SideItem h;
    h.kind = SideItem::Handle;
    h.id = "open";
    h.x = x1 - 13;
    h.y = top;
    h.w = 13;
    h.h = 28;
    h.label = "<";
    h.tip = "Sidebar  (N)\n" + sideHelp().at("open");
    out.push_back(h);
    return out;
  }
  const int x0 = std::max(2, x1 - ui(kSideW));
  const int tabX = x1 - ui(kSideTabW);
  const int bottom = m_h - kFootH - timelineH();   // above the timeline

  // the tabs, one under the other in the strip at the right, and the button that folds it
  const char* const tabs[][2] = {{"item", "Item"}, {"tool", "Tool"}, {"view", "View"},
                                 {"anim", "Anim"}, {"rig", "Rig"}, {"face", "Face"}, {"mat", "Material"},
                                 {"fx", "Effects"}, {"mod", "Modifiers"}, {"light", "Light"}, {"audio", "Audio"}};
  const int nTabs = 11;
  for (int t = 0; t < nTabs; ++t) {
    SideItem it;
    it.kind = SideItem::Tab;
    it.id = tabs[t][0];
    it.label = tabs[t][1];
    it.x = tabX + 3;
    it.y = top + 3 + t * (ui(kTabH) + 2);
    it.w = ui(kSideTabW) - 5;
    it.h = ui(kTabH);
    it.on = sideTab == tabs[t][0];
    it.tip = std::string(tabs[t][1]) + " tab\n" + sideHelp().at(std::string("tab:") + tabs[t][0]);
    out.push_back(it);
  }
  {
    SideItem c;
    c.kind = SideItem::Handle;
    c.id = "close";
    c.label = ">";
    c.x = tabX + 3;
    c.y = top + 3 + nTabs * (ui(kTabH) + 2) + 4;
    c.w = ui(kSideTabW) - 5;
    c.h = ui(12);
    c.tip = "Close the Sidebar  (N)\n" + sideHelp().at("close");
    out.push_back(c);
  }

  // the rows (scrolled)
  std::vector<SideItem> rows;
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 int index = -1, bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id;
    it.label = label;
    it.value = value;
    it.index = index;
    it.on = on;
    it.h = kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
    rows.push_back(it);
  };
  auto xyz = [&](const std::string& id, const std::string& label, int dec) {
    add(SideItem::Info, "", label);
    const char* names[] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) add(SideItem::Number, id, names[i], num(sideValue(id, i), dec), i);
  };
  const char* gzNames[] = {"Move", "Rotate", "Scale", "All", "Off"};
  const char* pvNames[] = {"Selection", "Origin", "3D Cursor"};

  if (sideTab == "item" && m_selCam && m_objMode && m_animMode == AnimMode::None) {
    const size_t first = rows.size();
    cameraSideRows(rows);
    // a material's row: a thumbnail and two lines (name, then what uses it and its layer)
    for (size_t i = first; i < rows.size(); ++i)
      rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : rows[i].kind == SideItem::MatRow ? ui(kRowH) * 2 + ui(4) : ui(kRowH);
  }
  else if (sideTab == "item") {
    const std::set<int> vs = sideVerts();
    if (m_objMode) {
      add(SideItem::Head, "", "Object");
      if (m_activeObj) add(SideItem::Text, "name", "Name", objName(m_activeObj));
      else add(SideItem::Info, "", "No object selected");
    }
    else
      add(SideItem::Head, "", "Mesh (Edit Mode)");
    const int par = sideParent();
    if (par) add(SideItem::Info, "", "Parent", objName(par));
    if (!vs.empty()) {
      xyz("loc", m_objMode ? (par ? "Location (from parent)" : "Location") : (vs.size() == 1 ? "Vertex" : "Median"), 3);
      xyz("rot", par ? "Rotation (parent axes)" : "Rotation (applied)", 1);
      xyz("scale", par ? "Scale (parent axes)" : "Scale (applied)", 3);
      xyz("dim", "Dimensions", 3);
    }
    else
      add(SideItem::Info, "", "Select something to transform it");
    add(SideItem::Head, "", "Mesh Data");
    std::set<int> objs;
    for (const Face& f : m_mesh.faces)
      if (f.obj) objs.insert(f.obj);
    const size_t sf = m_objMode ? m_selF.size() : targetFaces().size();
    add(SideItem::Info, "", "Vertices", std::to_string(vs.size()) + " / " + std::to_string(m_mesh.verts.size()));
    add(SideItem::Info, "", "Faces", std::to_string(sf) + " / " + std::to_string(m_mesh.faces.size()));
    add(SideItem::Info, "", "Objects", std::to_string(objs.size()));
  }
  else if (sideTab == "tool") {
    add(SideItem::Head, "", "Mode");
    add(SideItem::Choice, "mode", "Mode", m_objMode ? "Object" : "Edit");
    if (!m_objMode)
      add(SideItem::Choice, "select", "Select",
          m_mode == SelectMode::Vertex ? "Vertex" : m_mode == SelectMode::Edge ? "Edge" : "Face");
    add(SideItem::Head, "", "Transform");
    add(SideItem::Choice, "gizmo", "Gizmo", gzNames[int(gizmo)]);
    add(SideItem::Choice, "pivot", "Pivot", pvNames[int(pivot)]);
    add(SideItem::Choice, "orient", "Orientation", orientationName(orientation));
    add(SideItem::Head, "", "Snapping");
    add(SideItem::Toggle, "snap", "Snap to grid", "", -1, snap);
    add(SideItem::Number, "grid", "Grid", num(sideValue("grid", -1), 2));
    add(SideItem::Number, "weldDist", "Weld Distance", num(sideValue("weldDist", -1), 3));
    add(SideItem::Head, "", "Mirror");
    add(SideItem::Choice, "mirror", "Mirror", mirror.a < 0 ? "Off" : mirror.a == 0 ? "X" : "Y");
    add(SideItem::Toggle, "mirZ", "Mirror Z", "", -1, mirror.z);
    const char* axn[] = {"X", "Y", "Z"};
    add(SideItem::Number, "mirOff", std::string(axn[mirror.last]) + " offset", num(sideValue("mirOff", -1), 2));
    add(SideItem::Toggle, "mirClip", "Clipping", "", -1, mirror.clip);
    add(SideItem::Number, "mirMerge", "Merge Distance", num(sideValue("mirMerge", -1), 3));
    add(SideItem::Head, "", "New Shapes");
    add(SideItem::Number, "sides", "Round sides", std::to_string(sides));
    densitySideRows(rows);
    add(SideItem::Head, "", "Armature");
    add(SideItem::Button, "addArmature", "Add Armature");
    rows.back().tip = "Add Armature  (Shift+A > Armature)\nA new armature: one bone at the 3D cursor.\nOpens Bone Edit to shape it.";
    add(SideItem::Button, "addBone", "Add Bone");
    rows.back().tip = "Add Bone  (Shift+A > Bone)\nA bone connected to the tail of the active bone\n(at the 3D cursor when there is none).";
  }
  else if (sideTab == "mat") {
    const size_t first = rows.size();
    materialSideRows(rows);
    for (size_t i = first; i < rows.size(); ++i) rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
  }
  else if (sideTab == "mod") {
    const size_t first = rows.size();
    modSideRows(rows);
    for (size_t i = first; i < rows.size(); ++i) rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
  }
  else if (sideTab == "audio") {
    const size_t first = rows.size();
    audioSideRows(rows);
    for (size_t i = first; i < rows.size(); ++i) rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
  }
  else if (sideTab == "light") {
    const size_t first = rows.size();
    lightSideRows(rows);
    for (size_t i = first; i < rows.size(); ++i) rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
  }
  else if (sideTab == "fx") {
    const size_t first = rows.size();
    fxSideRows(rows);
    for (size_t i = first; i < rows.size(); ++i) rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : ui(kRowH);
  }
  else if (sideTab == "anim" || sideTab == "rig" || sideTab == "face") {
    const size_t first = rows.size();
    animSideRows(rows, sideTab);
    // the expression picker's thumbnails are about square
    const int cellH = std::max(ui(kRowH), (ui(kSideW - kSideTabW) - ui(16)) / kCellsPerRow);
    for (size_t i = first; i < rows.size(); ++i)
      rows[i].h = rows[i].kind == SideItem::Head ? ui(kHeadH) : rows[i].kind == SideItem::Cells ? cellH : ui(kRowH);
  }
  else {
    add(SideItem::Head, "", "View");
    add(SideItem::Choice, "proj", "Projection", m_view.ortho ? "Orthographic" : "Perspective");
    add(SideItem::Number, "lens", "Focal Length", num(m_view.lens, 1) + " mm");
    add(SideItem::Number, "clipStart", "Clip Start", num(m_view.clipStart, 3));
    add(SideItem::Number, "clipEnd", "Clip End", num(m_view.clipEnd, 1));
    add(SideItem::Number, "dist", "Distance", num(m_view.dist, 3));
    add(SideItem::Head, "", "3D Cursor");
    xyz("cur", "Location", 3);
    xyz("curRot", "Rotation", 1);
    add(SideItem::Button, "curReset", "Reset Cursor (Shift+C)");
    add(SideItem::Button, "curToSel", "Cursor to Selected");
    add(SideItem::Button, "selToCur", "Selection to Cursor");
    add(SideItem::Head, "", "Display");
    add(SideItem::Toggle, "xray", "X-ray (Z)", "", -1, xray);
    add(SideItem::Toggle, "shading", "Shading", "", -1, shading);
    add(SideItem::Toggle, "wire", "Wireframe", "", -1, wireframe);
    add(SideItem::Toggle, "checker", "Checkerboard Floor", "", -1, checkerFloor);
    add(SideItem::Toggle, "faceorient", "Face Orientation", "", -1, faceOrientation);
    add(SideItem::Head, "", "Camera");
    add(SideItem::Info, "", "Active",
        activeCamera(model()) ? model().cameras[activeCamera(model()) - 1].name : "(none)");
    add(SideItem::Toggle, "cam.view", "Camera View (Numpad 0)", "", -1, m_camView != 0);
    add(SideItem::Toggle, "cam.lock", "Lock Camera to View", "", -1, lockCamera);
    add(SideItem::Number, "cam.passe", "Passepartout", num(passepartout, 2));
    add(SideItem::Button, "cam.addCam", "Add Camera from View");
    add(SideItem::Button, "cam.align", "Align Active Camera to View");
    add(SideItem::Head, "", "Output");
    add(SideItem::Number, "cam.outW", "Width", std::to_string(model().render.w) + " px");
    add(SideItem::Number, "cam.outH", "Height", std::to_string(model().render.h) + " px");
    add(SideItem::Toggle, "cam.useRegion", "Use Render Region", "", -1, model().render.useRegion);
    add(SideItem::Toggle, "cam.crop", "Crop to Render Region", "", -1, model().render.crop);
    {
      const size_t first = rows.size();
      backgroundSideRows(rows);
      for (size_t i = first; i < rows.size(); ++i) rows[i].h = ui(kRowH);
    }
    add(SideItem::Button, "cam.renderImage", "Render Image");
    add(SideItem::Button, "cam.renderAnim", "Render Animation");
    add(SideItem::Button, "cam.renderFrames", "Render Frames to Sprite");
    add(SideItem::Button, "cam.renderKeys", "Render Keyframes");
  add(SideItem::Button, "cam.renderTurntable", "Render Turntable");
    add(SideItem::Head, "", "Panels");
    add(SideItem::Toggle, "panel:outliner", "Outliner", "", -1, outlinerShown);
    add(SideItem::Toggle, "panel:uv", "UV Editing", "", -1, uvShown);
    add(SideItem::Toggle, "panel:campreview", "Camera Preview", "", -1, cameraPreviewShown);
  }

  // every row that does something has a popup: its name (with what it had in parentheses,
  // a shortcut or a hint, which leaves the label) and what it does
  for (SideItem& r : rows) {
    if (r.kind != SideItem::Button && r.kind != SideItem::Toggle && r.kind != SideItem::Number &&
        r.kind != SideItem::Choice && r.kind != SideItem::Text && r.kind != SideItem::Cells &&
        r.kind != SideItem::Slider)
      continue;
    std::string name = r.label, hint;
    const size_t p = r.label.find(" (");
    if (p != std::string::npos && r.label.back() == ')') {
      name = r.label.substr(0, p);
      hint = r.label.substr(p + 2, r.label.size() - p - 3);
      r.label = name;
    }
    if (!r.tip.empty()) continue;
    std::string key = r.id;
    if (r.kind == SideItem::Cells) key = "an.pickCell";
    auto h = sideHelp().find(key);
    if (h == sideHelp().end() && !key.empty() && key.back() >= '0' && key.back() <= '9')
      h = sideHelp().find(key.substr(0, key.size() - 1));   // one of X / Y / Z
    if (h == sideHelp().end() && key.find(':') != std::string::npos)
      h = sideHelp().find(key.substr(0, key.find(':') + 1));   // one of a list (pd.sg:2)
    std::string title = r.kind == SideItem::Cells ? "Expression Cells" : name;
    if (r.index >= 0 && r.index <= 2 && r.kind == SideItem::Number && (key == "loc" || key == "rot" || key == "scale" ||
                                                                     key == "dim" || key == "cam.loc" ||
                                                                     key == "cam.rot" || key == "cur" ||
                                                                     key == "curRot"))
      title = name;   // X / Y / Z: the name is the axis
    r.tip = title + (hint.empty() ? "" : "  (" + hint + ")");
    if (h != sideHelp().end()) r.tip += "\n" + h->second;
  }

  // the rows fill the panel at the left of the tabs (scrolled); a section starts with a little gap
  const int cx0 = x0 + 5, cx1 = tabX - 4;
  auto gapBefore = [&](size_t i) { return i > 0 && rows[i].kind == SideItem::Head ? 3 : 0; };
  int total = 4;
  for (size_t i = 0; i < rows.size(); ++i) total += gapBefore(i) + rows[i].h + 1;
  const int area = bottom - top;
  const int maxScroll = std::max(0, total - area);
  const int scroll = std::max(0, std::min(sideScroll, maxScroll));
  int y = top + 4 - scroll;
  for (size_t i = 0; i < rows.size(); ++i) {
    SideItem r = rows[i];
    y += gapBefore(i);
    r.x = cx0;
    r.w = cx1 - cx0;
    r.y = y;
    y += r.h + 1;
    if (r.y < top + 2 || r.y + r.h > bottom - 2) continue;   // scrolled out
    out.push_back(r);
  }
  return out;
}

} // namespace model3d
