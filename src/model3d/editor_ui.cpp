// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The bar at the top of the 3D view, the gizmo bar at its left and their menus.
// Only the layout and the actions live here: the program draws the buttons with
// its own font and shows the menus with its own widgets.

#include "model3d/editor.h"
#include "model3d/camera.h"

#include "model3d/primitives.h"

#include <algorithm>
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace model3d {

namespace {

constexpr double kGridShown = 16;   // grid sizes are shown in 1/16 units
constexpr int kMargin = 4;
constexpr int kIconW = 16;          // vertex / edge / face, snap, x-ray
constexpr int kGap = 3;

const char* const kPrimitives[] = {"Cube", "Plane", "Wall", "Pyramid", "Cylinder", "Cone", "Prism", "Sphere"};

std::string gridText(double g)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "Grid %g", std::round(g * kGridShown * 100) / 100);
  return buf;
}

std::string shadingText(const Editor& ed)
{
  if (ed.wireframe) return "Wireframe";
  return ed.shading ? "Solid" : "Flat";
}

} // namespace

int Editor::headerBottom() const
{
  int bottom = ui(kMargin) + ui(kHeaderH);
  for (const HeaderItem& it : headerItems(nullptr))
    if (it.id.rfind("gz_", 0) != 0 && it.id.rfind("mt:", 0) != 0)
      bottom = std::max(bottom, it.y + it.h);
  return bottom;
}

int Editor::headerH() const
{
  return headerBottom() - ui(kMargin);
}

std::vector<HeaderItem> Editor::headerItems(const std::function<int(const std::string&)>& textWidth) const
{
  const auto& tw = textWidth ? textWidth : this->textWidth;
  auto textW = [&](const std::string& s, int pad) { return (tw ? tw(s) : int(s.size()) * 6) + pad / 2 * uiScale; };
  std::vector<HeaderItem> list;
  const int h = ui(kHeaderH);
  int x = ui(kMargin), y = ui(kMargin);
  bool wrap = false;
  auto add = [&](const std::string& id, int w, const std::string& text, bool on, bool menu) {
    // a narrow view (a phone held upright): the buttons go on more rows
    if (wrap && x > ui(kMargin) + ui(kGap) && x + w > m_w - ui(kMargin)) {
      x = ui(kMargin);
      y += h + ui(2);
    }
    HeaderItem it;
    it.id = id;
    it.x = x;
    it.y = y;
    it.w = w;
    it.h = h;
    it.text = text;
    it.on = on;
    it.menu = menu;
    list.push_back(it);
    x += w;
  };

  // the right side needs this much room; without it the texts get shorter
  const int sw = std::max({textW("Solid", 22), textW("Flat", 22), textW("Wireframe", 22)});
  const int rightW = ui(kGap) + ui(kIconW) + ui(kGap) + ui(kIconW) + ui(kGap) + ui(kIconW) + ui(kGap) + sw + ui(kMargin);
  for (int pass = 0; pass < 2; ++pass) {
  const bool compact = pass == 1;
  list.clear();
  x = ui(kMargin);
  y = ui(kMargin);
  wrap = compact;

  // left: mode, selection modes, menus, snap and grid
  static const char* const kFull[] = {"Object Mode", "Edit Mode", "Pose Mode", "Bone Edit", "Weight Paint"};
  static const char* const kShort[] = {"Object", "Edit", "Pose", "Bones", "Weight"};
  const int mi = m_animMode == AnimMode::Pose ? 2 : m_animMode == AnimMode::Bones ? 3
               : m_animMode == AnimMode::Weight ? 4 : m_objMode ? 0 : 1;
  const std::string mode = compact ? kShort[mi] : kFull[mi];
  int modeW = 0;
  for (int i = 0; i < 5; ++i) modeW = std::max(modeW, textW(compact ? kShort[i] : kFull[i], 22));
  add("mode", modeW, mode, false, true);
  x += ui(kGap);
  const bool edit = !m_objMode;
  add("vertex", ui(kIconW), "", edit && m_mode == SelectMode::Vertex, false);
  x -= 1;
  add("edge", ui(kIconW), "", edit && m_mode == SelectMode::Edge, false);
  x -= 1;
  add("face", ui(kIconW), "", edit && m_mode == SelectMode::Face, false);
  x += ui(kGap);
  add("add", textW("Add", 22), "Add", false, true);
  x += ui(kGap) - 1;
  {
    // the menu of the mode: Object / Mesh, Pose in Pose Mode, Armature in Bone Edit
    const bool pose = m_animMode == AnimMode::Pose || m_animMode == AnimMode::Weight;
    const bool arm = m_animMode == AnimMode::Bones;
    const std::string mid = arm ? "armature" : pose ? "pose" : m_objMode ? "object" : "mesh";
    const std::string mt = arm ? "Armature" : pose ? "Pose" : m_objMode ? "Object" : "Mesh";
    add(mid, textW(mt, 22), mt, false, true);
  }
  x += ui(kGap) - 1;
  add("uvwin", textW(compact ? "UV Ed." : "UV Editing", 12), compact ? "UV Ed." : "UV Editing", uvShown, false);
  x += ui(kGap) - 1;
  add("uv", textW("UV", 22), "UV", false, true);
  x += ui(kGap);
  if (compact)
    add("orient", textW("G", 22) + 4, std::string(1, orientationName(orientation)[0]), false, true);
  else
    add("orient", textW("Gimbal", 22) + 4, orientationName(orientation), false, true);
  x += ui(kGap);
  add("snap", ui(kIconW), "", snap, false);
  x -= 1;
  {
    std::string gt = gridText(grid);
    if (compact && gt.rfind("Grid ", 0) == 0) gt = gt.substr(5);
    add("grid", textW(compact ? "16.00" : "Grid 16.00", 30), gt, false, true);
  }
  list.back().stepper = true;
  x += ui(kGap);
  add("mirA", ui(kIconW) + 2, mirror.a == 1 ? "Y" : "X", mirror.a >= 0, false);
  x -= 1;
  add("mirZ", ui(kIconW) + 2, "Z", mirror.z, false);
  x -= 1;
  // the offset box leaves first when there is no room (it is also in the Tool tab)
  if (mirrorOn() && (!compact || x + textW("X offset -000", 30) + rightW <= m_w)) {
    add("miroff", textW("X offset -000", 30), mirrorOffsetText(), false, false);
    list.back().entry = true;
    list.back().stepper = true;
  }
  if (x + rightW <= m_w) break;
  }
  int leftEnd = x;

  // right: x-ray and the shading menu (on a new row when there is no room)
  const int rx = m_w - ui(kMargin) - sw;
  if (rx - 2 * (kGap + ui(kIconW)) < leftEnd + ui(kGap) && wrap) {
    y += h + ui(2);
    leftEnd = ui(kMargin);
  }
  if (rx - 2 * (kGap + ui(kIconW)) >= leftEnd + ui(kGap)) {
    x = rx - 2 * (kGap + ui(kIconW));
    add("timeline", ui(kIconW), "", timelineShown, false);
    x = rx - ui(kGap) - ui(kIconW);
    add("xray", ui(kIconW), "", xray, false);
    x = rx;
    add("shading", sw, shadingText(*this), false, true);
  }

  // the gizmo bar at the left, below the view name
  const int gy = y + h + ui(26);
  const char* const gz[] = {"gz_move", "gz_rotate", "gz_scale", "gz_all"};
  const GizmoMode gm[] = {GizmoMode::Move, GizmoMode::Rotate, GizmoMode::Scale, GizmoMode::All};
  for (int i = 0; i < 4; ++i) {
    HeaderItem it;
    it.id = gz[i];
    it.x = ui(kMargin);
    it.y = gy + i * ui(17);
    it.w = it.h = ui(16);
    it.on = gizmo == gm[i];
    list.push_back(it);
  }
  // the mesh tools at the left, in a column under the gizmo bar (Edit Mode)
  if (!m_objMode && m_animMode == AnimMode::None && tool == ToolAction::Model) {
    struct Tool { const char* id; const char* tip; bool on; };
    const MeshTool k = m_tool.kind;
    const Tool tools[] = {
      {"mt:extrude", "Extrude Region (E)\nmoves a copy of the selection out\n(Alt+E: individual faces, along normals...)", false},
      {"mt:inset", "Inset Faces (I)\na smaller face inside each selected face", k == MeshTool::Inset},
      {"mt:bevel", "Bevel (Ctrl+B)\ncuts the selected edges into a slope\n(the wheel: more segments)", k == MeshTool::Bevel && !m_tool.vertsMode},
      {"mt:bevelverts", "Bevel Vertices (Ctrl+Shift+B)\ncuts the corners of the selected vertices", k == MeshTool::Bevel && m_tool.vertsMode},
      {"mt:loopcut", "Loop Cut (Ctrl+R)\nrest on an edge, then click: a ring of new edges", m_loop.active},
      {"mt:knife", "Knife (K)\nclick points on the faces, Enter cuts", k == MeshTool::Knife},
      {"mt:polybuild", "Poly Build\nCtrl+click by a border edge: a new face\nShift+click: delete a face", polyBuild},
      {"mt:smooth", "Smooth Vertices\nmoves the vertices toward their neighbours", k == MeshTool::Smooth},
      {"mt:edgeslide", "Edge Slide (G G)\nslides the selection along the edges beside it", k == MeshTool::EdgeSlide},
      {"mt:vertexslide", "Vertex Slide (Shift+V)\nslides a vertex along one of its edges", k == MeshTool::VertexSlide},
      {"mt:shrink", "Shrink/Fatten (Alt+S)\nmoves the vertices along their normals", k == MeshTool::Shrink},
      {"mt:rip", "Rip (V)\ntears the selection off its faces and moves it", false},
      {"mt:ripfill", "Rip Fill (Alt+V)\nrip, then fill the gap with new faces", false},
    };
    // groups like the toolbar of other modelers: a gap after extrude/inset/bevel, the cuts, the smoothing
    const int groupEnd[] = {3, 7, 10};
    const int bs = ui(16), step = ui(17), gap = ui(5);   // like the gizmo bar at the left
    const int top = gy + 4 * ui(17) + ui(10);   // under the gizmo bar
    const int bottom = m_h - timelineH() - ui(6);
    int col = 0, y = top;
    for (int i = 0; i < int(sizeof(tools) / sizeof(tools[0])); ++i) {
      if (y + bs > bottom && y > top) {   // no room: a new column at the right
        ++col;
        y = top;
      }
      HeaderItem it;
      it.id = tools[i].id;
      it.x = ui(kMargin) + col * step;
      it.y = y;
      it.w = it.h = bs;
      it.on = tools[i].on;
      it.tip = tools[i].tip;
      list.push_back(it);
      y += step;
      for (int g : groupEnd)
        if (i == g - 1) y += gap;
    }
  }

  // what the buttons do, shown when the mouse rests on them
  static const std::map<std::string, std::string> kTips = {
    {"mode", "Mode (Tab, Ctrl+Tab)\nObject, Edit, Pose, Bone Edit, Weight Paint"},
    {"vertex", "Vertex Select (1)"},
    {"edge", "Edge Select (2)"},
    {"face", "Face Select (3)"},
    {"add", "Add (Shift+A)\nprimitives, camera, armature, bones"},
    {"uvwin", "UV Editing\nthe UV editor in a tab at the right"},
    {"orient", "Transform Orientation\nthe axes of the gizmo and of X / Y / Z"},
    {"snap", "Snap to Grid\nCtrl while moving inverts it"},
    {"grid", "Grid Size (- / =)"},
    {"mirA", "Mirror X / Y\nmodeling is repeated on the other side"},
    {"mirZ", "Mirror Z"},
    {"timeline", "Timeline\nshows or hides the animation timeline"},
    {"xray", "X-Ray (Z)\nsee and select through the model"},
    {"shading", "Viewport Shading"},
    {"gz_move", "Move Gizmo (T cycles)"},
    {"gz_rotate", "Rotate Gizmo (T cycles)"},
    {"gz_scale", "Scale Gizmo (T cycles)"},
    {"gz_all", "Move, Rotate and Scale Gizmo (T cycles)"},
    {"object", "Object menu\nmove, rotate, scale, duplicate, join, delete, mirror,\nnormals of the selected objects"},
    {"mesh", "Mesh menu (Edit Mode)\nextrude, loop cut, fill, merge, weld, separate,\nnormals, UVs of the selection"},
    {"pose", "Pose menu\nmove, rotate, scale, keyframes, parents and IK\nof the selected bones"},
    {"armature", "Armature menu (Bone Edit)\nadd, extrude, move, parent and delete bones"},
    {"uv", "UV menu\nunwrap, project, rotate and flip the UVs\nof the selected faces"},
    {"miroff", "Mirror Offset\nwhere the mirror plane is, from the origin:\ndrag left / right or click to type"},
  };
  for (HeaderItem& it : list) {
    const auto t = kTips.find(it.id);
    if (t != kTips.end() && it.tip.empty()) it.tip = t->second;
  }
  return list;
}

std::vector<MenuEntry> Editor::menuItems(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, const std::string& key = "",
                 bool checked = false, bool enabled = true) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.shortcut = key;
    e.checked = checked;
    e.enabled = enabled;
    list.push_back(e);
  };
  auto sep = [&] { list.push_back(MenuEntry()); };
  const bool hasSel = m_objMode ? !m_selObj.empty() : (!m_selF.empty() || !m_selV.empty());

  if (menu == "mode") {
    const bool anim = m_animMode != AnimMode::None;
    add("objmode", "Object Mode", "Tab", !anim && m_objMode);
    add("editmode", "Edit Mode", "Tab", !anim && !m_objMode);
    add("animmode:pose", "Pose Mode", "Ctrl+Tab", m_animMode == AnimMode::Pose);
    add("animmode:bones", "Bone Edit", "", m_animMode == AnimMode::Bones);
    add("animmode:weight", "Weight Paint", "", m_animMode == AnimMode::Weight, !model().anim.bones.empty());
  }
  else if (menu == "add") {
    if (m_animMode == AnimMode::Bones) {
      add("add:bone", "Bone (on the active bone)");
      add("add:armature", "Armature (new, at the 3D cursor)");
      return list;
    }
    for (const char* p : kPrimitives) add(std::string("add:") + p, p);
    sep();
    add("add:Camera", "Camera");
    add("addlight:point", "Light: Point");
    add("addlight:sun", "Light: Sun");
    add("addlight:spot", "Light: Spot");
    add("add:armature", "Armature");
    add("add:bone", "Bone");
    sep();
    add("file:import", "Import Model... (OBJ, glTF, FBX, DAE, STL, PLY)");
    add("file:export", "Export Model...");
  }
  else if (menu == "object") {
    add("grab", "Move", "G", false, hasSel);
    add("rotate", "Rotate", "R", false, hasSel);
    add("scale", "Scale", "S", false, hasSel);
    sep();
    add("duplicate", "Duplicate", "Shift+D", false, hasSel);
    add("join", "Join", "Ctrl+J", false, m_selObj.size() > 1);
    add("delete", "Delete", "X", false, hasSel);
    sep();
    add("rot90cw", "Rotate -90\xC2\xB0", "]", false, hasSel);
    add("rot90ccw", "Rotate +90\xC2\xB0", "[", false, hasSel);
    add("mirror", "Mirror", "", false, hasSel);
    add("bisect", "Bisect Mirror Plane", "", false, hasSel);
    add("normout", "Recalculate Normals Outside", "Alt+Shift+N", false, hasSel);
    add("normin", "Recalculate Normals Inside", "", false, hasSel);
    sep();
    add("shading:smooth", "Shade Smooth", "", false, hasSel && !m_posed);
    add("shading:auto", "Shade Auto Smooth", "", false, hasSel && !m_posed);
    add("shading:flat", "Shade Flat", "", false, hasSel && !m_posed);
    add("modadd:1", "Add Mirror Modifier", "", false, modObject() != 0);
    add("modadd:2", "Add Subdivision Modifier", "", false, modObject() != 0);
    add("modadd:3", "Add Boolean Modifier", "", false, modObject() != 0);
    sep();
    add("selectall", "Select All", "A");
    add("deselect", "Select None", "Alt+A");
    add("frame", "Frame Selected", "Home");
    sep();
    add("hide", "Hide Selected", "H", false, hasSel);
    add("hideunsel", "Hide Unselected", "Shift+H");
    add("reveal", "Reveal Hidden", "Alt+H");
  }
  else if (menu == "mesh") {
    // grouped in submenus, as in Blender, so the menu fits on the screen
    add("sub:mesh.transform", "Transform");
    add("sub:extrude", "Extrude");
    add("extrude", "Extrude Region", "E", false, hasSel);
    sep();
    add("inset", "Inset Faces", "I", false, !targetFaces().empty());
    add("bevel", "Bevel Edges", "Ctrl+B", false, hasSel);
    add("bevelverts", "Bevel Vertices", "Ctrl+Shift+B", false, hasSel);
    add("loopcut", "Loop Cut", "Ctrl+R");
    add("knife", "Knife", "K");
    add("polybuild", "Poly Build", "", polyBuild);
    add("sub:mesh.deform", "Deform");
    add("sub:mesh.split", "Split");
    sep();
    add("duplicate", "Duplicate", "Shift+D", false, hasSel);
    add("fill", "Fill", "F", false, m_selV.size() >= 2);
    add("sub:mesh.merge", "Merge");
    add("delete", "Delete", "X", false, hasSel);
    sep();
    add("sub:mesh.normals", "Normals");
    add("sub:mesh.shading", "Shading");
    add("sub:vgroups", "Bone Weights");
    add("sub:mesh.select", "Select");
    add("sub:mesh.showhide", "Show/Hide");
  }
  else if (menu == "mesh.transform") {
    add("grab", "Move", "G", false, hasSel);
    add("rotate", "Rotate", "R", false, hasSel);
    add("scale", "Scale", "S", false, hasSel);
    sep();
    add("rot90cw", "Rotate -90\xC2\xB0", "]", false, hasSel);
    add("rot90ccw", "Rotate +90\xC2\xB0", "[", false, hasSel);
    add("mirror", "Mirror", "", false, hasSel);
    add("bisect", "Bisect Mirror Plane", "", false, hasSel);
  }
  else if (menu == "mesh.shading") {
    const bool faces = !targetFaces().empty() && !m_posed;
    add("shading:smooth", "Smooth Faces", "", false, faces);
    add("shading:flat", "Flat Faces", "", false, faces);
  }
  else if (menu == "mesh.deform") {
    add("smooth", "Smooth Vertices", "", false, hasSel);
    add("edgeslide", "Edge Slide", "G G", false, hasSel);
    add("vertexslide", "Vertex Slide", "Shift+V", false, hasSel);
    add("shrink", "Shrink/Fatten", "Alt+S", false, hasSel);
  }
  else if (menu == "mesh.split") {
    add("rip", "Rip", "V", false, hasSel && m_mode != SelectMode::Face);
    add("ripfill", "Rip Fill", "Alt+V", false, hasSel && m_mode != SelectMode::Face);
    add("separate", "Separate", "P", false, !m_selF.empty());
  }
  else if (menu == "mesh.merge") {
    add("merge", "Merge at Center", "", false, m_selV.size() >= 2);
    add("mergecursor", "Merge at Cursor", "", false, m_selV.size() >= 2);
    add("mergefirst", "Merge First", "", false, m_selV.size() >= 2);
    add("mergelast", "Merge Last", "", false, m_selV.size() >= 2);
    add("collapse", "Collapse Edges and Faces", "", false, hasSel);
    add("weld", "Weld by Distance", "");
  }
  else if (menu == "mesh.normals") {
    add("flip", "Flip Normals", "Shift+N", false, !m_selF.empty());
    add("normout", "Recalculate Normals Outside", "Alt+Shift+N", false, hasSel);
    add("normin", "Recalculate Normals Inside", "", false, hasSel);
    add("doublesided", "Double Sided", "", false, !m_selF.empty());
  }
  else if (menu == "mesh.select") {
    add("selectall", "Select All", "A");
    add("deselect", "Select None", "Alt+A");
    add("linked", "Select Linked", "L");
    add("loops", "Edge Loops", "Alt+click", false, m_mode != SelectMode::Face && !m_selV.empty());
    add("rings", "Edge Rings", "Ctrl+Alt+click", false, m_mode != SelectMode::Face && !m_selV.empty());
    sep();
    add("frame", "Frame Selected", "Home");
  }
  else if (menu == "vgroups") {
    // Ctrl+G, as Blender's vertex groups: the selected vertices and the bones
    const bool bones = !model().anim.bones.empty();
    const bool sel = !m_objMode && !selVerts().empty();
    if (!bones) {
      add("vg:none", "No bones: add an armature (Shift+A)", "", false, false);
    }
    else {
      add("sub:vgassign", "Assign to Bone (100%)");
      add("sub:vgremove", "Remove from Bone");
      add("vg:clear", "Remove from All Bones", "", false, sel);
    }
  }
  else if (menu == "vgassign" || menu == "vgremove") {
    const bool sel = !m_objMode && !selVerts().empty();
    const auto& bones = model().anim.bones;
    for (int i = 1; i <= int(bones.size()); ++i)
      add(std::string(menu == "vgassign" ? "vg:assign:" : "vg:remove:") + std::to_string(i), bones[size_t(i - 1)].name, "",
          false, sel);
  }
  else if (menu == "mesh.showhide") {
    add("hide", "Hide Selected", "H", false, hasSel);
    add("hideunsel", "Hide Unselected", "Shift+H");
    add("reveal", "Reveal Hidden", "Alt+H");
  }
  else if (menu == "extrude") {
    const bool faces = !targetFaces().empty();
    add("extrude:region", "Extrude Region", "E", false, faces);
    add("extrude:normals", "Extrude Region Along Normals", "", false, faces);
    add("extrude:individual", "Extrude Individual Faces", "", false, faces);
    add("extrude:edges", "Extrude Edges", "", false, m_mode != SelectMode::Face && !selectedEdges(m_mesh, m_selV).empty());
    add("extrude:verts", "Extrude Vertices", "", false, m_mode != SelectMode::Face && !m_selV.empty());
  }
  else if (menu == "uv") {
    add("autouv", "Auto UV (whole model)", "U");
    add("unwrap", "Unwrap Selection", "", false, hasSel);
    add("pixelunwrap", "Pixel Art Unwrap", "", false, !m_mesh.faces.empty() && !m_posed);
    add("pixelfit", "Fit Texture and Unwrap", "", false, !m_mesh.faces.empty() && !m_posed);
    add("project", "Project from View", "", false, hasSel);
    sep();
    add("uvrot", "Rotate UVs 90\xC2\xB0", "", false, hasSel);
    add("uvflipu", "Flip UVs Horizontally", "", false, hasSel);
    add("uvflipv", "Flip UVs Vertically", "", false, hasSel);
    add("uvbig", "Scale UVs Up (x2)", "", false, hasSel);
    add("uvsmall", "Scale UVs Down (/2)", "", false, hasSel);
    sep();
    add("uvstack", "Stack UVs", "", false, hasSel && !m_posed);
    add("uvunstack", "Unstack UVs", "", false, hasSel && !m_posed);
    add("uvjoin", "Keep UVs Together (Join)", "", false, hasSel && !m_posed);
    add("uvrelease", "Release Joined Faces", "", false, hasSel && !m_posed);
    add("uvsellinked", "Select Linked UV Faces", "", false, hasSel);
    sep();
    add("paint:fill", "Paint Faces with Brush", "");
  }
  else if (menu.rfind("side:an.", 0) == 0) return animMenu(menu.substr(8));
  else if (menu.rfind("side:mat.", 0) == 0) return materialMenu(menu.substr(9));
  else if (menu.rfind("side:fx.", 0) == 0) return fxMenu(menu.substr(8));
  else if (menu.rfind("side:mod.", 0) == 0) return modMenu(menu.substr(9));
  else if (menu.rfind("side:lt.", 0) == 0) return lightMenu(menu.substr(8));
  else if (menu == "audio") return audioMenu("panel");
  else if (menu == "side:cam.bg" || menu == "side:cam.bgPreset") return backgroundMenu(menu.substr(9));
  else if (menu.rfind("side:pd.", 0) == 0) return densityMenu(menu.substr(8));
  else if (menu == "parent" || menu == "clearparent" || menu == "pose" || menu == "armature" || menu == "tlkeys")
    return animMenu(menu);
  else if (menu == "tl:fps") {
    for (int f : {6, 8, 10, 12, 15, 24, 25, 30, 60})
      add("fps:" + std::to_string(f), std::to_string(f) + " fps", "", fps == f);
    sep();
    add("ask:fps", "Custom...");
  }
  else if (menu == "side:mode") {
    add("objmode", "Object", "", m_objMode);
    add("editmode", "Edit", "", !m_objMode);
  }
  else if (menu == "side:select") {
    add("vertex", "Vertex", "1", m_mode == SelectMode::Vertex);
    add("edge", "Edge", "2", m_mode == SelectMode::Edge);
    add("face", "Face", "3", m_mode == SelectMode::Face);
  }
  else if (menu == "side:gizmo") {
    const char* ids[] = {"move", "rotate", "scale", "all", "off"};
    const char* names[] = {"Move", "Rotate", "Scale", "All", "Off"};
    for (int i = 0; i < 5; ++i) add(std::string("set:gizmo=") + ids[i], names[i], "", int(gizmo) == i);
  }
  else if (menu == "side:pivot") {
    add("pivot:selection", "Selection", "", pivot == PivotMode::Selection);
    add("pivot:origin", "Origin", "", pivot == PivotMode::Origin);
    add("pivot:cursor", "3D Cursor", "", pivot == PivotMode::Cursor);
  }
  else if (menu == "side:orient") {
    for (int i = 0; i < kOrientationCount; ++i)
      add(std::string("orient:") + orientationId(Orientation(i)), orientationName(Orientation(i)), "",
          orientation == Orientation(i));
  }
  else if (menu == "side:mirror") {
    add("set:mirror=off", "Off", "", mirror.a < 0);
    add("set:mirror=x", "X", "", mirror.a == 0);
    add("set:mirror=y", "Y", "", mirror.a == 1);
  }
  else if (menu == "outres") {
    const RenderOutput& out = model().render;
    std::string group;
    for (const ResolutionPreset& p : resolutionPresets()) {
      if (p.group != group) {
        if (!group.empty()) sep();
        group = p.group;
      }
      add("outres:" + std::to_string(p.w) + "x" + std::to_string(p.h),
          std::string(p.group) + ": " + p.name + "  " + std::to_string(p.w) + " x " + std::to_string(p.h), "",
          out.w == p.w && out.h == p.h);
    }
    sep();
    const int tw = std::max(4, std::min(4096, m_tw)), th = std::max(4, std::min(4096, m_th));
    add("outres:" + std::to_string(tw) + "x" + std::to_string(th),
        "The sprite's size  " + std::to_string(tw) + " x " + std::to_string(th), "", out.w == tw && out.h == th);
  }
  else if (menu == "cameras") {
    const Mesh& m = model();
    for (int i = 1; i <= int(m.cameras.size()); ++i)
      add("camactive:" + std::to_string(i), m.cameras[i - 1].name, "", activeCamera(m) == i);
    if (m.cameras.empty()) add("add:Camera", "Add Camera");
  }
  else if (menu == "side:cam.type") {
    const bool o = m_selCam && m_selCam <= int(model().cameras.size()) && model().cameras[m_selCam - 1].ortho;
    add("camset:type=persp", "Perspective", "", !o);
    add("camset:type=ortho", "Orthographic", "", o);
  }
  else if (menu == "side:proj") {
    add("set:proj=persp", "Perspective", "", !m_view.ortho);
    add("set:proj=ortho", "Orthographic", "Numpad 5", m_view.ortho);
  }
  else if (menu == "orient") {
    for (int i = 0; i < kOrientationCount; ++i)
      add(std::string("orient:") + orientationId(Orientation(i)), orientationName(Orientation(i)), "",
          orientation == Orientation(i));
    sep();
    add("pivot:selection", "Pivot: Selection", "", pivot == PivotMode::Selection);
    add("pivot:origin", "Pivot: Origin", "", pivot == PivotMode::Origin);
    add("pivot:cursor", "Pivot: 3D Cursor", "", pivot == PivotMode::Cursor);
  }
  else if (menu == "grid") {
    for (double g : {1.0, 2.0, 4.0, 8.0, 16.0, 32.0})
      add("grid:" + std::to_string(int(g)), gridText(g / kGridShown), "", std::abs(grid - g / kGridShown) < 1e-9);
    sep();
    add("gridsmaller", "Smaller Grid", "-");
    add("gridbigger", "Bigger Grid", "=");
    add("ask:grid", "Custom Size...");
    add("snap", "Snap to Grid", "", snap);
  }
  else if (menu == "shading") {
    add("shade:solid", "Solid", "", !wireframe && shading);
    add("shade:flat", "Flat (texture only)", "", !wireframe && !shading);
    add("shade:wire", "Wireframe", "", wireframe);
    add("shade:rendered", "Rendered (the scene's lights)", "Shift+Z", renderedView && !wireframe);
    sep();
    add("xray", "X-Ray", "Z", xray);
    add("faceorient", "Face Orientation (blue front, red back)", "", faceOrientation);
    sep();
    add("floor:grid", "Floor: Grid Lines", "", !checkerFloor);
    add("floor:checker", "Floor: Checkerboard", "", checkerFloor);
  }
  return list;
}

bool Editor::runAction(const std::string& id)
{
  if (dragging() && id != "escape") return false;
  if (id.rfind("mt:", 0) == 0) return runAction(id.substr(3));   // the mesh tools column
  if (id.rfind("vg:", 0) == 0) return boneWeightAction(id.substr(3));
  if (id.rfind("tl:", 0) == 0) return timelineAction(id);
  if (id.rfind("anset:", 0) == 0) return animAction(id);
  if (id.rfind("side:an.", 0) == 0) return animAction(id.substr(8));
  if (id.rfind("side:mat.", 0) == 0) return materialAction(id.substr(9));
  if (id.rfind("side:fx.", 0) == 0 || id.rfind("fxset:", 0) == 0) return fxAction(id);
  if (id.rfind("side:mod.", 0) == 0 || id.rfind("modadd:", 0) == 0 || id.rfind("modset:", 0) == 0)
    return modAction(id);
  if (id.rfind("side:pd.", 0) == 0) return densityAction(id.substr(8));
  if (id.rfind("par:", 0) == 0 || id.rfind("anim:", 0) == 0 || id.rfind("tlk:", 0) == 0) return animAction(id);
  if (id.rfind("fps:", 0) == 0) {
    setFps(std::atoi(id.c_str() + 4));
    return true;
  }
  if (id == "file:import" || id == "file:export") {
    if (onFile) onFile(id.substr(5));
    else say("Import and export need the program");
    return true;
  }
  if (id == "add:bone" || id == "add:armature") {
    // in Bone Edit: a new armature at the 3D cursor, or a bone on the active one
    if (m_animMode != AnimMode::Bones) setAnimMode(AnimMode::Bones);
    if (m_animMode == AnimMode::Bones) id == "add:armature" ? addBoneAtCursor() : addBoneToActive();
    return true;
  }
  if (id.rfind("animmode:", 0) == 0) {
    const std::string m = id.substr(9);
    setAnimMode(m == "pose" ? AnimMode::Pose : m == "bones" ? AnimMode::Bones : AnimMode::Weight);
    return true;
  }
  if (id == "add:Camera") {
    setAnimMode(AnimMode::None);
    addCamera();
    return true;
  }
  if (id.rfind("outres:", 0) == 0) {
    int w = 0, h = 0;
    if (std::sscanf(id.c_str() + 7, "%dx%d", &w, &h) != 2 || w < 4 || h < 4) return false;
    Mesh& m = camModel();
    m.hasRender = true;
    m.render.w = std::min(4096, w);
    m.render.h = std::min(4096, h);
    const std::string name = resolutionName(w, h);
    say("Render size: " + std::to_string(m.render.w) + " x " + std::to_string(m.render.h) + (name.empty() ? "" : " (" + name + ")"));
    m_dirty = true;
    changed("Output Resolution");
    return true;
  }
  if (id.rfind("camactive:", 0) == 0) {
    const int i = std::atoi(id.c_str() + 10);
    if (i < 1 || i > int(model().cameras.size())) return false;
    Mesh& m = camModel();
    if (m.activeCam != i) {
      m.activeCam = i;
      changed("Set Active Camera");
    }
    if (m_camView && m_camView != i) enterCameraView(i);
    say("Active camera: " + m.cameras[i - 1].name);
    return true;
  }
  if (id.rfind("camset:type=", 0) == 0) {
    if (!m_selCam || m_selCam > int(model().cameras.size())) return false;
    Camera& c = camModel().cameras[m_selCam - 1];
    c.ortho = id.substr(12) == "ortho";
    keyCameraEdit(c);
    if (m_camView == m_selCam) applyCameraToView(c);
    changed("Camera Type");
    return true;
  }
  if (id.rfind("addlight:", 0) == 0) {
    const std::string t = id.substr(9);
    setAnimMode(AnimMode::None);
    addLight(t == "sun" ? kLightSun : t == "spot" ? kLightSpot : kLightPoint);
    return true;
  }
  if (id.rfind("side:lt.", 0) == 0) return lightAction(id.substr(8));
  if (id.rfind("side:au.", 0) == 0) return audioAction(id.substr(8));
  if (id.rfind("bgpreset:", 0) == 0 || id.rfind("bgmode:", 0) == 0 || id == "side:cam.bgFg" || id == "side:cam.bg2Fg")
    return backgroundAction(id);
  if (id.rfind("side:cam.", 0) == 0) {
    const std::string c = id.substr(9);
    if (c == "view") toggleCameraView();
    else if (c == "lock") {
      lockCamera = !lockCamera;
      say(lockCamera ? "Lock Camera to View on" : "Lock Camera to View off");
    }
    else if (c == "addCam") addCamera();
    else if (c == "align") alignCameraToView();
    else if (c == "useRegion") {
      Mesh& m = camModel();
      m.hasRender = true;
      m.render.useRegion = !m.render.useRegion;
      changed("Use Render Region");
    }
    else if (c == "crop") {
      Mesh& m = camModel();
      m.hasRender = true;
      m.render.crop = !m.render.crop;
      changed("Crop to Render Region");
    }
    else if (c == "renderImage" || c == "renderAnim" || c == "renderFrames" || c == "renderKeys" || c == "renderTurntable") {
      if (onRender)
        onRender(c == "renderImage" ? "image"
                 : c == "renderAnim" ? "animation"
                 : c == "renderFrames" ? "frames"
                 : c == "renderKeys" ? "keyframes"
                                      : "turntable");
      else say("Rendering is not available here");
    }
    else if (c == "key") cameraInsertKey();
    else if (c == "unkey") cameraDeleteKey();
    else if (c == "active") setActiveCameraSelected();
    else if (c == "look") {
      if (m_selCam) enterCameraView(m_selCam);
    }
    else return false;
    m_dirty = true;
    return true;
  }
  // a selected camera: G / R / S / Delete from the menus act on it
  if (m_selCam && m_selCam <= int(model().cameras.size()) && m_animMode == AnimMode::None) {
    if (id == "grab" || id == "rotate" || id == "scale") return startCameraTransform(id == "grab" ? 0 : id == "rotate" ? 1 : 2);
    if (id == "delete") {
      deleteCamera(m_selCam);
      return true;
    }
  }
  // in the animation modes G / R / S pose, Delete removes bones, the modeling leaves them
  if (m_animMode != AnimMode::None) {
    if (id == "grab" || id == "rotate" || id == "scale") {
      if (m_animMode == AnimMode::Bones) {
        if (id == "grab") startJointMove(false);
      }
      else
        startPose(id == "grab" ? 0 : id == "rotate" ? 1 : 2);
      return true;
    }
    if (id == "delete" && m_animMode == AnimMode::Bones) {
      deleteSelectedBones();
      return true;
    }
    static const char* const kModeling[] = {"add:", "extrude", "loopcut", "duplicate", "join", "delete", "fill",
                                            "merge", "weld", "separate", "flip", "normout", "normin", "doublesided", "shading", "rot90", "mirror",
                                            "autouv", "unwrap", "project", "uv", "inset", "bevel", "knife",
                                            "polybuild", "smooth", "edgeslide", "vertexslide", "shrink", "rip"};
    for (const char* p : kModeling)
      if (id.rfind(p, 0) == 0 && id != "mirA" && id != "mirZ") {
        setAnimMode(AnimMode::None);
        break;
      }
  }
  if (id == "mode") setObjectMode(!m_objMode);
  else if (id == "objmode") setObjectMode(true);
  else if (id == "editmode") setObjectMode(false);
  else if (id == "vertex" || id == "edge" || id == "face") {
    if (m_objMode) setObjectMode(false);
    setSelectMode(id == "vertex" ? SelectMode::Vertex : id == "edge" ? SelectMode::Edge : SelectMode::Face);
  }
  else if (id.rfind("add:", 0) == 0) addPrimitive(id.substr(4));
  else if (id == "grab") startGrab();
  else if (id == "rotate") startRotate();
  else if (id == "scale") startScale();
  else if (id == "extrude") startExtrude();
  else if (id == "loopcut") startLoopCut();
  else if (id == "duplicate") {
    opDuplicate(true);
    if (!dragging()) startGrab();
  }
  else if (id == "join") opJoin();
  else if (id == "delete") opDelete();
  else if (id == "fill") opFill();
  else if (id == "paint:fill") {
    // the texture of the selected faces (all of them if none), painted with
    // the brush of the program (a texture brush paints its pattern)
    std::set<int> faces = targetFaces();
    if (faces.empty())
      for (int i = 0; i < int(m_mesh.faces.size()); ++i) faces.insert(i);
    // each material's faces paint its own texture; the default material is not painted
    std::map<int, std::set<int>> byMat;
    for (int fi : faces)
      if (paintableFace(fi)) byMat[m_mesh.faces[size_t(fi)].mat].insert(fi);
    bool any = false;
    for (const auto& kv : byMat) {
      PaintEvent e;
      e.kind = PaintEvent::Fill;
      e.mat = kv.first;
      for (const auto& p : coverTexels(kv.second)) {
        Texel c;
        c.x = p.first;
        c.y = p.second;
        e.texels.push_back(c);
      }
      if (onPaint && !e.texels.empty()) onPaint(e);
      any |= !e.texels.empty();
    }
    say(byMat.empty() ? std::string(kNoMaterialPaint)
                      : any ? std::string("Painted the faces with the brush") : std::string("No faces with UVs to paint"));
  }
  else if (id == "merge") opMerge();
  else if (id == "mergecursor") opMergeAt(MergeTarget::Cursor);
  else if (id == "mergefirst") opMergeAt(MergeTarget::First);
  else if (id == "mergelast") opMergeAt(MergeTarget::Last);
  else if (id == "collapse") opCollapse();
  else if (id == "weld") opWeld();
  else if (id == "separate") opSeparate();
  else if (id == "flip") opFlip();
  else if (id == "normout" || id == "normin") opRecalcNormals(id == "normout");
  else if (id == "doublesided") opDoubleSided();
  else if (id == "shading:flat" || id == "shading:smooth" || id == "shading:auto")
    opShade(id == "shading:flat" ? 0 : id == "shading:smooth" ? 1 : 2);
  else if (id == "rot90cw") opRotate90(-1);
  else if (id == "rot90ccw") opRotate90(1);
  else if (id == "mirror") opMirror();
  else if (id == "bisect") opBisectMirror();
  else if (id == "selectall") opSelectAll();
  else if (id == "extrudemenu") pendingMenu = "extrude";
  else if (id.rfind("extrude:", 0) == 0) extrudeVariant(id.substr(8));
  else if (id == "inset") startMeshTool(MeshTool::Inset);
  else if (id == "bevel" || id == "bevelverts") startMeshTool(MeshTool::Bevel, id == "bevelverts");
  else if (id == "knife") startMeshTool(MeshTool::Knife);
  else if (id == "smooth") startMeshTool(MeshTool::Smooth);
  else if (id == "edgeslide") startMeshTool(MeshTool::EdgeSlide);
  else if (id == "vertexslide") startMeshTool(MeshTool::VertexSlide);
  else if (id == "shrink") startMeshTool(MeshTool::Shrink);
  else if (id == "rip" || id == "ripfill") startRip(id == "ripfill");
  else if (id == "polybuild") {
    const bool on = !polyBuild && !m_objMode;
    if (on) endOtherTools();
    polyBuild = on;
    say(polyBuild ? "Poly Build: Ctrl+click by a border edge to add a face, Ctrl+click a vertex to fill to it, "
                    "Shift+click to delete a face, click to select and move, Esc to stop"
                  : "Poly Build off");
    m_dirty = true;
  }
  else if (id == "hide" || id == "hideunsel") {
    if (m_objMode) hideObjects(id == "hideunsel");
    else hideElements(id == "hideunsel");
  }
  else if (id == "reveal") {
    if (m_objMode) revealObjects();
    else revealElements();
  }
  else if (id == "deselect") opDeselect();
  else if (id == "linked") opLinked();
  else if (id == "loops" || id == "rings") opSelectLoops(id == "rings");
  else if (id == "frame") frameSelection();
  else if (id == "autouv") opAutoUV();
  else if (id == "pixelunwrap") densityAction("unwrap");
  else if (id == "pixelfit") densityAction("fit");
  else if (id == "unwrap") opUnwrap();
  else if (id == "project") opProject();
  else if (id == "uvrot") opUV(0);
  else if (id == "uvflipu") opUV(1);
  else if (id == "uvflipv") opUV(2);
  else if (id == "uvbig") opUV(3, 2);
  else if (id == "uvsmall") opUV(3, 0.5);
  else if (id == "uvstack" || id == "uvunstack" || id == "uvjoin" || id == "uvrelease" || id == "uvsellinked")
    uvGroupAction(id);
  else if (id.rfind("pivot:", 0) == 0) {
    const std::string p = id.substr(6);
    pivot = p == "origin" ? PivotMode::Origin : p == "cursor" ? PivotMode::Cursor : PivotMode::Selection;
    say(std::string("Pivot: ") + (p == "origin" ? "Origin" : p == "cursor" ? "3D Cursor" : "Selection"));
  }
  else if (id == "sidebar") {
    sideOpen = !sideOpen;
    sideScroll = 0;
  }
  else if (id.rfind("sidetab:", 0) == 0) {
    sideTab = id.substr(8);
    sideScroll = 0;
  }
  else if (id == "side:close") {
    sideOpen = false;
    sideScroll = 0;
  }
  else if (id == "grid:prev") return runAction("gridsmaller");
  else if (id == "grid:next") return runAction("gridbigger");
  else if (id == "miroff:prev" || id == "miroff:next") {
    setMirrorOffset(mirror.off[mirror.last] + (id == "miroff:next" ? 1.0 : -1.0) / kGridShown);
    say(mirrorOffsetText());
  }
  else if (id == "timeline") {
    timelineShown = !timelineShown;
    say(timelineShown ? "Timeline shown" : "Timeline hidden (the button at the top right shows it again)");
  }
  else if (id == "side:open") {
    sideOpen = true;
    sideScroll = 0;
  }
  else if (id == "side:snap") return runAction("snap");
  else if (id == "side:xray") return runAction("xray");
  else if (id == "side:checker") return runAction(checkerFloor ? "floor:grid" : "floor:checker");
  else if (id == "side:faceorient") return runAction("faceorient");
  else if (id == "side:addArmature") return runAction("add:armature");
  else if (id == "side:addBone") return runAction("add:bone");
  else if (id == "side:mirZ") mirrorClick(true);
  else if (id == "side:mirClip") {
    mirror.clip = !mirror.clip;
    say(mirror.clip ? "Mirror clipping on: vertices stop on the plane" : "Mirror clipping off");
    m_dirty = true;
    return true;
  }
  else if (id == "side:shading") shading = !shading;
  else if (id == "side:wire") wireframe = !wireframe;
  else if (id == "side:curReset") {
    cursor3d = {{0, 0, 0}};
    cursorRot = {{0, 0, 0}};
    say("3D cursor back at the origin");
  }
  else if (id == "side:curToSel") {
    const auto c = sideCenter(sideVerts());
    if (!c) say("Cursor to Selected: nothing selected");
    else {
      cursor3d = *c;
      say("3D cursor moved to the selection");
    }
  }
  else if (id == "side:selToCur") {
    const auto c = sideCenter(sideVerts());
    if (!c) say("Selection to Cursor: nothing selected");
    else {
      const Vec3 d{{cursor3d[0] - (*c)[0], cursor3d[1] - (*c)[1], cursor3d[2] - (*c)[2]}};
      sideXform([&](const Vec3& p) { return Vec3{{p[0] + d[0], p[1] + d[1], p[2] + d[2]}}; }, "Selection to Cursor");
      say("Selection moved to the 3D cursor");
    }
  }
  else if (id.rfind("set:", 0) == 0) {
    const std::string kv = id.substr(4);
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) return false;
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    if (k == "gizmo") {
      const char* ids[] = {"move", "rotate", "scale", "all", "off"};
      for (int i = 0; i < 5; ++i)
        if (v == ids[i]) setGizmo(GizmoMode(i));
    }
    else if (k == "mirror") {
      mirror.a = v == "x" ? 0 : v == "y" ? 1 : -1;
      if (mirror.a >= 0) mirror.last = mirror.a;
      else if (mirror.z) mirror.last = 2;
      say(mirror.a < 0 ? "Mirror X / Y off" : std::string("Mirror ") + (mirror.a == 0 ? "X" : "Y"));
    }
    else if (k == "proj") {
      m_view.ortho = v == "ortho";
      m_view.autoOrtho = false;
    }
    else return false;
  }
  else if (id == "mirA") mirrorClick(false);
  else if (id == "mirZ") mirrorClick(true);
  else if (id.rfind("orient:", 0) == 0) {
    const auto o = orientationFromId(id.substr(7));
    if (!o) return false;
    setOrientation(*o);
  }
  else if (id == "snap") {
    snap = !snap;
    say(snap ? "Snap to grid on (Ctrl while moving: off)" : "Snap to grid off (Ctrl while moving: on)");
  }
  else if (id.rfind("grid:", 0) == 0) setGrid(std::atof(id.c_str() + 5) / kGridShown);
  else if (id == "gridsmaller") setGrid(grid / 2);
  else if (id == "gridbigger") setGrid(grid * 2);
  else if (id == "xray") {
    xray = !xray;
    say(xray ? "X-ray on: wireframe, select through the model (Z)" : "X-ray off");
  }
  else if (id == "faceorient") {
    faceOrientation = !faceOrientation;
    say(faceOrientation ? "Face Orientation: fronts blue, backs red" : "Face Orientation off");
  }
  else if (id == "floor:grid") { checkerFloor = false; say("Floor: grid lines"); }
  else if (id == "floor:checker") { checkerFloor = true; say("Floor: checkerboard"); }
  else if (id == "shade:solid") { wireframe = false; shading = true; renderedView = false; say("Viewport shading: Solid"); }
  else if (id == "shade:flat") { wireframe = false; shading = false; renderedView = false; say("Viewport shading: Flat"); }
  else if (id == "shade:wire") { wireframe = true; renderedView = false; say("Viewport shading: Wireframe"); }
  else if (id == "shade:rendered") { wireframe = false; shading = true; renderedView = true; say("Viewport shading: Rendered"); }
  else if (id.rfind("gz_", 0) == 0) {
    const std::string m = id.substr(3);
    const GizmoMode g = m == "move" ? GizmoMode::Move : m == "rotate" ? GizmoMode::Rotate
                      : m == "scale" ? GizmoMode::Scale : GizmoMode::All;
    setGizmo(gizmo == g ? GizmoMode::Off : g);
  }
  else return false;
  return true;
}

std::map<std::string, std::string> Editor::settings() const
{
  const char* gz[] = {"move", "rotate", "scale", "all", "off"};
  const char* pv[] = {"selection", "origin", "cursor"};
  std::map<std::string, std::string> s;
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.10g", grid);
  s["grid"] = buf;
  s["snap"] = snap ? "1" : "0";
  s["gizmo"] = gz[int(gizmo)];
  s["orientation"] = orientationId(orientation);
  s["pivot"] = pv[int(pivot)];
  s["xray"] = xray ? "1" : "0";
  s["shading"] = shading ? "1" : "0";
  s["wireframe"] = wireframe ? "1" : "0";
  s["checkerFloor"] = checkerFloor ? "1" : "0";
  s["faceOrientation"] = faceOrientation ? "1" : "0";
  s["sides"] = std::to_string(sides);
  s["sidebar"] = sideOpen ? "1" : "0";
  s["sidebarTab"] = sideTab;
  s["boneDisplay"] = std::to_string(boneDisplay);
  s["boneNames"] = boneNames ? "1" : "0";
  s["boneWire"] = boneWire ? "1" : "0";
  s["timeline"] = timelineShown ? "1" : "0";
  s["graph"] = graphShown ? "1" : "0";
  s["audio"] = audioShown ? "1" : "0";
  s["autoArtKey"] = autoArtKey ? "1" : "0";
  s["lockCamera"] = lockCamera ? "1" : "0";
  s["passepartout"] = std::to_string(passepartout);
  std::snprintf(buf, sizeof(buf), "%.10g", m_view.lens);
  s["lens"] = buf;
  std::snprintf(buf, sizeof(buf), "%.10g", m_view.clipStart);
  s["clipStart"] = buf;
  std::snprintf(buf, sizeof(buf), "%.10g", m_view.clipEnd);
  s["clipEnd"] = buf;
  return s;
}

void Editor::applySettings(const std::map<std::string, std::string>& s)
{
  auto get = [&](const char* k) -> const std::string* {
    auto it = s.find(k);
    return it == s.end() || it->second.empty() ? nullptr : &it->second;
  };
  if (auto v = get("grid")) {
    const double g = std::atof(v->c_str());
    if (g > 0) grid = std::max(1 / kGridShown, std::min(16.0, g));
  }
  if (auto v = get("snap")) snap = *v == "1";
  if (auto v = get("gizmo")) {
    const char* gz[] = {"move", "rotate", "scale", "all", "off"};
    for (int i = 0; i < 5; ++i)
      if (*v == gz[i]) gizmo = GizmoMode(i);
  }
  if (auto v = get("orientation"))
    if (auto o = orientationFromId(*v)) orientation = *o;
  if (auto v = get("pivot"))
    pivot = *v == "origin" ? PivotMode::Origin : *v == "cursor" ? PivotMode::Cursor : PivotMode::Selection;
  if (auto v = get("xray")) xray = *v == "1";
  if (auto v = get("shading")) shading = *v == "1";
  if (auto v = get("wireframe")) wireframe = *v == "1";
  if (auto v = get("checkerFloor")) checkerFloor = *v == "1";
  if (auto v = get("faceOrientation")) faceOrientation = *v == "1";
  if (auto v = get("sides")) sides = std::max(3, std::min(64, std::atoi(v->c_str())));
  if (auto v = get("sidebar")) sideOpen = *v == "1";
  if (auto v = get("sidebarTab"))
    if (*v == "item" || *v == "tool" || *v == "view" || *v == "anim" || *v == "rig" || *v == "face" || *v == "fx" || *v == "mod" || *v == "light" || *v == "audio")
      sideTab = *v;
  if (auto v = get("boneDisplay")) boneDisplay = std::max(0, std::min(4, std::atoi(v->c_str())));
  if (auto v = get("boneNames")) boneNames = *v == "1";
  if (auto v = get("boneWire")) boneWire = *v == "1";
  if (auto v = get("timeline")) timelineShown = *v == "1";
  if (auto v = get("graph")) graphShown = *v == "1";
  if (auto v = get("audio")) audioShown = *v == "1";
  if (auto v = get("autoArtKey")) autoArtKey = *v == "1";
  if (auto v = get("lockCamera")) lockCamera = *v == "1";
  if (auto v = get("passepartout")) passepartout = std::max(0.0, std::min(1.0, std::atof(v->c_str())));
  if (auto v = get("lens")) {
    const double x = std::atof(v->c_str());
    if (x >= 1 && x <= 500) m_view.lens = x;
  }
  if (auto v = get("clipStart")) {
    const double x = std::atof(v->c_str());
    if (x > 0) m_view.clipStart = x;
  }
  if (auto v = get("clipEnd")) {
    const double x = std::atof(v->c_str());
    if (x > m_view.clipStart) m_view.clipEnd = x;
  }
  m_dirty = true;
}

double Editor::numberOf(const std::string& id) const
{
  if (id == "miroff") return mirror.off[mirror.last] * kGridShown;
  if (id == "grid") return grid * kGridShown;
  if (id == "tl:frame") return m_frame;
  if (id == "fps") return fps;
  return 0;
}

void Editor::numberAction(const std::string& id, double value)
{
  if (id == "miroff") setMirrorOffset(value / kGridShown);
  else if (id == "grid") setGrid(value / kGridShown);
  else if (id == "fps") setFps(int(std::lround(value)));
  else if (id == "tl:frame") {
    goFrame(std::max(1, std::min(frameCount(), int(std::lround(value)))));
    m_dirty = true;
  }
}

} // namespace model3d
