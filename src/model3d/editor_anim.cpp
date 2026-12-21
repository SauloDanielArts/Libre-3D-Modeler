// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Animation in the 3D view: Pose Mode (pose objects and bones, keyframes),
// Bone Edit (add, extrude, move, parent and delete bones), Weight Paint,
// the timeline at the bottom of the view and the Anim tab of the sidebar.
// In Pose Mode and Weight Paint the view shows the pose of the rest model
// (m_rest) at the current frame; what is saved is always the rest model.

#include "model3d/editor.h"

#include "model3d/camera.h"
#include "model3d/canvas.h"
#include "model3d/light.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <type_traits>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;

Vec3 add3(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 sub3(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 mul3(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }
double len3(const Vec3& a) { return std::sqrt(dot(a, a)); }

// the linear part only (no translation)
Mat34 linear(const Mat34& m)
{
  Mat34 r = m;
  r[3] = r[7] = r[11] = 0;
  return r;
}

// pose values of something whose world matrix is W and whose parent's is P:
// the rotation is read back, location and scale are kept
Pose9 valuesFromWorld(const Mat34& P, const Mat34& W, const Pose9& v)
{
  const Mat34 L = matMul(matInverse(P), W);
  auto nz = [](double x) { return std::abs(x) > 1e-9 ? x : 1.0; };
  const double cx = nz(v[6]), cy = nz(v[8]), cz = nz(v[7]);
  const Mat34 R{{L[0] / cx, L[1] / cy, L[2] / cz, 0, L[4] / cx, L[5] / cy, L[6] / cz, 0,
                 L[8] / cx, L[9] / cy, L[10] / cz, 0}};
  const Vec3 e = matEuler(R);
  auto near = [](double a, double ref) { return a + std::floor((ref - a) / 360 + 0.5) * 360; };
  return {{v[0], v[1], v[2], near(e[0], v[3]), near(e[1], v[4]), near(e[2], v[5]), v[6], v[7], v[8]}};
}

double clean5(double x)
{
  const double r = std::round(x * 1e5) / 1e5;
  return r == 0 ? 0 : r;
}

std::string fmtNum(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

const char* const kModeIds[] = {"object", "edit", "pose", "bones", "weight"};
const char* const kModeNames[] = {"Object Mode", "Edit Mode", "Pose Mode", "Bone Edit", "Weight Paint"};
const char* const kBoneDisplays[] = {"Octahedral", "Stick", "B-Bone", "Envelope", "Wire"};
const char* const kInterps[] = {"Constant", "Linear", "Bezier"};
const char* const kPlanes[] = {"3D", "X (2D)", "Y (2D)", "Z (2D)"};

} // namespace

// ===== modes, frames and the pose =====

int Editor::timelineH() const
{
  return timelineShown ? ui(kTimelineH) + audioH() + (graphShown ? graphH() : 0) : 0;
}

int Editor::graphH() const
{
  return std::max(90, std::min(190, int(m_h * 0.42)));
}

int Editor::frameCount() const
{
  const Anim& an = model().anim;
  // the 3D animation has its own length in the model, not the sprite's frames
  int n = an.frames > 0 ? an.frames : spriteFrames;
  if (an.act >= 1 && an.act <= int(an.actions.size())) {
    const int len = an.actions[an.act - 1].len;
    if (len > 0) n = std::max(1, std::min(n, len));
  }
  return n;
}

void Editor::repose()
{
  if (!m_posed) return;
  m_mesh = poseMesh(m_rest, m_frame, &m_ov, &m_bm, &m_om);
  m_dirty = true;
}

void Editor::setAnimMode(AnimMode m)
{
  if (dragging() || m == m_animMode) return;
  if (m == AnimMode::Weight && model().anim.bones.empty()) {
    say("Weight Paint: add bones first (Bone Edit, Shift+A)");
    return;
  }
  if (m_animMode == AnimMode::None && !m_objMode) setObjectMode(true);
  if (m_posed) {
    m_mesh = std::move(m_rest);
    m_rest = Mesh();
    m_posed = false;
  }
  m_animMode = m;
  if (m == AnimMode::Pose || m == AnimMode::Weight) {
    m_rest = m_mesh;
    m_posed = true;
    repose();
  }
  m_selV.clear();
  if (m == AnimMode::Bones || m == AnimMode::Weight) m_selF.clear();
  if (m != AnimMode::Bones) m_joints.clear();
  if (m == AnimMode::None) {
    m_selBones.clear();
    m_ov = AnimOverrides();
  }
  const int nb = int(model().anim.bones.size());
  if (m == AnimMode::Weight && !(m_activeBone >= 1 && m_activeBone <= nb)) m_activeBone = 1;
  updateSelectionForObjects();
  switch (m) {
    case AnimMode::Pose: {
      // objects hidden by visibility keys show in Object Mode, not here: say why they went
      int keyed = 0;
      for (int id : objectIds())
        if (!objVisible(model(), id, m_frame, &m_ov)) ++keyed;
      say(keyed ? "Pose Mode: " + std::to_string(keyed) +
                      " object(s) hidden by visibility keys at this frame (select them, Face tab > "
                      "Show from This Frame, or Alt+I on their keys)"
                : std::string("Pose Mode: click objects / bones, G R S pose them, I inserts a keyframe"));
      break;
    }
    case AnimMode::Bones: say("Bone Edit: Shift+A adds a bone, click joints, G moves, E extrudes, X deletes"); break;
    case AnimMode::Weight: say("Weight Paint: paint the weights of the active bone (Ctrl+click a bone picks it)"); break;
    default: say("Object Mode"); break;
  }
  m_dirty = true;
}

void Editor::setFrame(int f)
{
  f = std::max(1, std::min(frameCount(), f));
  if (f == m_frame) return;
  m_frame = f;
  // the timeline scrolls to keep the frame in sight
  {
    int x0, x1, y0, first, shown;
    double fw;
    timelineGeom(x0, x1, y0, first, shown, fw);
    if (f < first) tlScroll = f - 1;
    else if (f >= first + shown) tlScroll = f - shown;
  }
  m_ov = AnimOverrides();
  // animated cameras go where their keys put them at this frame
  if (syncCameras(editModelRef(), f) && m_camView >= 1 && m_camView <= int(model().cameras.size())) {
    applyCameraToView(model().cameras[m_camView - 1]);
  }
  syncLights(editModelRef(), f);
  repose();
  m_dirty = true;
}

void Editor::goFrame(int f)
{
  f = std::max(1, std::min(frameCount(), f));
  if (onFrame)
    onFrame(f);
  else
    setFrame(f);
}

void Editor::animChanged(const std::string& label)
{
  repose();
  changed(label);
}

bool Editor::boneFlag(int i, ObjFlag f) const
{
  const std::vector<Bone>& bones = model().anim.bones;
  return i >= 1 && i <= int(bones.size()) && (bones[size_t(i - 1)].flags & f) != 0;
}

void Editor::setBonesFlag(const std::vector<int>& list, ObjFlag f, bool on)
{
  std::vector<Bone>& bones = editModelRef().anim.bones;
  bool any = false;
  for (int b : list)
    if (b >= 1 && b <= int(bones.size()) && boneFlag(b, f) != on) {
      int& bits = bones[size_t(b - 1)].flags;
      bits = on ? bits | f : bits & ~f;
      any = true;
      if (on) {
        // hidden or locked bones leave the selection
        m_selBones.erase(b);
        m_joints.erase({b, 0});
        m_joints.erase({b, 1});
      }
    }
  if (!any) return;
  repose();
  changed(f == kHidden ? (on ? "Hide Bones" : "Show Bones") : "Bone Selectability");
}

void Editor::selectBones(const std::set<int>& bones, int active)
{
  m_selBones.clear();
  const int nb = int(model().anim.bones.size());
  for (int b : bones)
    if (b >= 1 && b <= nb && bonePickable(b)) m_selBones.insert(b);
  if (active >= 1 && active <= nb) m_activeBone = active;
  m_joints.clear();
  for (int b : m_selBones) {
    m_joints.insert({b, 0});
    m_joints.insert({b, 1});
  }
  m_dirty = true;
}

// ===== owners: what Pose Mode animates =====

std::vector<std::pair<bool, int>> Editor::owners() const
{
  std::vector<std::pair<bool, int>> out;
  if (m_animMode == AnimMode::Pose || m_animMode == AnimMode::Weight)
    for (int b : m_selBones) out.push_back({true, b});
  if (m_animMode != AnimMode::Bones)
    for (int id : m_selObj) out.push_back({false, id});
  return out;
}

Pose9 Editor::ownerValues(bool bone, int id) const
{
  return bone ? boneValues(model(), id, m_frame, &m_ov) : objValues(model(), id, m_frame, &m_ov);
}

void Editor::insertKeys()
{
  // I guards both timelines at once: the pose of the selected objects/bones and,
  // in the Material tab, the active material's art frame. (Assigning a material
  // leaves the Material tab open; diverting I to only one of them would silently
  // lose the other one's keyframes.)
  const bool matTab = sideTab == "mat" && activeMaterial();
  if (matTab) materialAction("artKey");
  if (m_animMode != AnimMode::Pose) {
    if (!matTab) say(kPoseOnlyKeys);
    return;
  }
  // a selected camera keys too (its whole state: location, rotation, lens,
  // type, clips), alone or beside the pose of the selected objects/bones
  const bool cam = m_selCam >= 1 && m_selCam <= int(model().cameras.size());
  if (owners().empty()) {
    if (cam)
      cameraInsertKey();
    else if (lightSelected())
      lightInsertKey();
    else if (!matTab)
      say("Insert Keyframe: select objects, bones, a camera or a light");
    return;
  }
  if (cam)
    putCameraKey(camModel().cameras[m_selCam - 1], m_frame);
  insertPoseKeys();
}

void Editor::insertPoseKeys()
{
  if (m_animMode != AnimMode::Pose) {
    say(kPoseOnlyKeys);
    return;
  }
  const auto list = owners();
  if (list.empty()) {
    say("Insert Keyframe: select objects or bones");
    return;
  }
  Mesh& m = editModelRef();
  for (const auto& o : list) {
    const Pose9 v = ownerValues(o.first, o.second);
    if (o.first) {
      if (o.second < 1 || o.second > int(m.anim.bones.size())) continue;
      setKey(m.anim.bones[o.second - 1].keys, m_frame, v);
      m_ov.bone.erase(o.second);
    }
    else {
      setKey(animObj(m, o.second).keys, m_frame, v);
      m_ov.obj.erase(o.second);
    }
  }
  say("Keyframe inserted at frame " + std::to_string(m_frame) + " (" + std::to_string(list.size()) + " item(s))");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  animChanged("Insert Keyframe");
  // never leave inserted keys uncommitted (a later undo reload would drop them all)
  commit("Insert Keyframe");
  m_keyingNow = wasKeying;
}

// Auto Keying beside a committed edit (changed()): key the current pose and
// camera at this frame, whatever tab or tool the change came from. Keying
// itself commits (through insertPoseKeys / changed below), so the edit and
// its key undo together as one step.
void Editor::keyCurrentState()
{
  if (m_animMode != AnimMode::Pose) return;
  const bool cam = m_selCam >= 1 && m_selCam <= int(model().cameras.size());
  const bool pose = !owners().empty();
  const bool light = lightSelected();
  if (!cam && !pose && !light) return;
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  if (cam)
    putCameraKey(camModel().cameras[m_selCam - 1], m_frame);
  if (light)
    putLightKey(camModel().lights[size_t(m_selLight - 1)], m_frame);
  if (pose)
    insertPoseKeys();
  else
    changed(cam ? "Camera Keyframe" : "Light Keyframe");
  m_keyingNow = wasKeying;
}

// Item tab location/rotation/scale in Pose Mode: posed through the overrides
// (like a gizmo drag), each field an absolute value of the shown center/angle.
// False: not a pose edit (the caller falls back to editing the mesh).
bool Editor::sidePoseSet(const std::string& id, int i, double x)
{
  if (m_animMode != AnimMode::Pose) return false;
  const auto list = owners();
  if (list.empty()) return false;
  const int ai = i >= 0 && i < 3 ? i : 0;
  const int kAxv[3] = {0, 2, 1};   // sidebar index -> model axis
  const Vec3 axis{{ai == 0 ? 1.0 : 0.0, ai == 2 ? 1.0 : 0.0, ai == 1 ? 1.0 : 0.0}};
  const Mesh& r = model();
  auto parentOf = [&](bool bone, int id) {
    if (bone) {
      const Bone& b = r.anim.bones[size_t(id - 1)];
      return b.parent >= 1 && b.parent <= int(r.anim.bones.size()) ? m_bm[size_t(b.parent - 1)] : matIdent();
    }
    const AnimObj& ao = animObj(editModelRef(), id);
    const auto pw = ao.parent ? m_om.find(ao.parent) : m_om.end();
    return ao.parent && pw != m_om.end() ? pw->second : matIdent();
  };
  auto worldOf = [&](bool bone, int id) {
    if (bone) return id >= 1 && id <= int(m_bm.size()) ? m_bm[size_t(id - 1)] : matIdent();
    const auto w = m_om.find(id);
    return w != m_om.end() ? w->second : matIdent();
  };
  std::string label;
  if (id == "loc") {
    const auto c = sideCenter(sideVerts());
    if (!c) return false;
    const double d = x - (*c)[kAxv[ai]];
    if (d == 0) return true;
    const Vec3 dv = mul3(axis, d);
    for (const auto& o : list) {
      Pose9 v = ownerValues(o.first, o.second);
      const Vec3 ld = matApply(matInverse(linear(parentOf(o.first, o.second))), dv);
      v[0] = clean5(v[0] + ld[0]);
      v[1] = clean5(v[1] + ld[2]);
      v[2] = clean5(v[2] + ld[1]);
      (o.first ? m_ov.bone : m_ov.obj)[o.second] = v;
    }
    label = "Location";
  }
  else if (id == "rot") {
    if (!m_sideEditing) m_sidePoseLastAng = 0;
    const double ang = (x - m_sidePoseLastAng) * 3.14159265358979323846 / 180;
    m_sidePoseLastAng = x;
    if (ang == 0) return true;
    for (const auto& o : list) {
      const Pose9 v0 = ownerValues(o.first, o.second);
      const Mat34 W0 = worldOf(o.first, o.second);
      const Vec3 pivotLocal = o.first ? r.anim.bones[size_t(o.second - 1)].head
                                      : animObj(editModelRef(), o.second).origin;
      const Vec3 pw = matApply(W0, pivotLocal);
      const Mat34 W1 = matMul(matAround(matRot(axis, ang), pw), W0);
      (o.first ? m_ov.bone : m_ov.obj)[o.second] = valuesFromWorld(parentOf(o.first, o.second), W1, v0);
    }
    label = "Rotation";
  }
  else if (id == "scale") {
    if (!m_sideEditing) m_sidePoseLastScale = 1;
    const double target = x <= 0 ? 0.001 : x;
    const double f = m_sidePoseLastScale > 1e-9 ? target / m_sidePoseLastScale : 1;
    m_sidePoseLastScale = target;
    if (f == 1) return true;
    for (const auto& o : list) {
      Pose9 v = ownerValues(o.first, o.second);
      v[6 + ai] = clean5(v[6 + ai] * f);
      (o.first ? m_ov.bone : m_ov.obj)[o.second] = v;
    }
    label = "Scale";
  }
  else
    return false;
  repose();
  if (m_sideEditing)
    m_sideLabel = label;   // sideEndEdit commits (and Auto Keying keys in changed())
  else if (keyingOn())
    insertPoseKeys();
  // else: the override alone poses for the session, like a gizmo drag without Auto Keying
  return true;
}

// with Auto Keying, a finished paint stroke (or fill) on an object inserts its keyframe
// at the current frame right away: the host has already given the frame its own texture
void Editor::keyPaintedObject(int obj)
{
  if (!keyingOn() || obj <= 0 || dragging()) return;
  const std::vector<int> alive = objectIds();
  if (!std::binary_search(alive.begin(), alive.end(), obj)) return;
  Mesh& m = editModelRef();
  setKey(animObj(m, obj).keys, m_frame, ownerValues(false, obj));
  m_ov.obj.erase(obj);
  say("Keyframe inserted at frame " + std::to_string(m_frame) + " for the painted object");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  animChanged("Insert Keyframe");
  m_keyingNow = wasKeying;
}

// ===== expressions (PS1 style) =====

void Editor::pickCell(int c)
{
  Mesh& m = editModelRef();
  Anim& an = m.anim;
  if (an.slots.empty() || dragging()) return;
  const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
  ExprSlot& sl = an.slots[s - 1];
  c = std::max(1, std::min(int(sl.cells.size()), c));
  // the frames before keep the first cell; this one shows c from here on
  if (sl.keys.empty() && m_frame > 1) setStep(sl.keys, 1, 1);
  setStep(sl.keys, m_frame, c);
  m_ov.cell.erase(s);
  const bool toPose = m_animMode == AnimMode::None;
  say(sl.name + ": cell " + std::to_string(c) + " from frame " + std::to_string(m_frame) +
      (toPose ? " (Pose Mode, where expressions are seen)" : ""));
  animChanged("Expression Cell");
  // the cells only show on the posed model
  if (toPose) setAnimMode(AnimMode::Pose);
  m_dirty = true;
}

// the texture an expression's faces show: their material's (nullptr: the default material)
const Editor::MaterialTexture* Editor::slotTexture(int slot, int* matOut) const
{
  for (const Face& f : model().faces)
    if (f.slot == slot && f.mat >= 1 && f.mat <= int(m_matTex.size())) {
      const MaterialTexture& t = m_matTex[size_t(f.mat - 1)];
      if (t.w <= 0 || t.h <= 0 || t.px.size() != size_t(t.w) * t.h) continue;
      if (matOut) *matOut = f.mat;
      return &t;
    }
  return nullptr;
}

int Editor::copyCellDrawing(int slot, int from, const std::vector<int>& to, bool onlyEmpty)
{
  const Mesh& r = model();
  if (slot < 1 || slot > int(r.anim.slots.size())) return 0;
  int mat = 0;
  const MaterialTexture* tx = slotTexture(slot, &mat);
  if (!tx) {
    say(kNoMaterialPaint);
    return 0;
  }
  const std::vector<uint32_t>& tex = tx->px;
  const int tw = tx->w, th = tx->h;
  const ExprSlot& sl = r.anim.slots[slot - 1];
  const int n = int(sl.cells.size());
  if (from < 1 || from > n) return 0;
  double lo[2], hi[2];
  if (!slotBounds(r, slot, lo, hi)) return 0;
  // the texels under the faces' UVs, in each cell
  const int w = std::max(1, int(std::ceil(hi[0] - 1e-9)) - int(std::floor(lo[0] + 1e-9)));
  const int h = std::max(1, int(std::ceil(hi[1] - 1e-9)) - int(std::floor(lo[1] + 1e-9)));
  auto corner = [&](int c) {
    return Texel{int(std::floor(lo[0] + 1e-9 + sl.cells[c - 1][0])), int(std::floor(lo[1] + 1e-9 + sl.cells[c - 1][1])), -1};
  };
  auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < tw && y < th; };
  PaintEvent e;
  e.kind = PaintEvent::Copy;
  e.atlas = true;
  e.mat = mat;
  e.w = w;
  e.h = h;
  const Texel src = corner(from);
  e.texels.push_back(src);
  for (int c : to) {
    if (c < 1 || c > n || c == from) continue;
    const Texel d = corner(c);
    bool empty = true, any = false;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        if (inside(d.x + x, d.y + y)) {
          any = true;
          if ((tex[size_t(d.y + y) * tw + d.x + x] >> 24) & 255) empty = false;
        }
    if (!any || (onlyEmpty && !empty)) continue;
    e.texels.push_back(d);
  }
  if (e.texels.size() < 2) return 0;
  // the preview at once (the host saves it in the sprite)
  std::vector<uint32_t> block(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      if (inside(src.x + x, src.y + y)) block[size_t(y) * w + x] = tex[size_t(src.y + y) * tw + src.x + x];
  if (std::none_of(block.begin(), block.end(), [](uint32_t c) { return (c >> 24) & 255; })) return 0;
  for (size_t k = 1; k < e.texels.size(); ++k)
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        if (inside(e.texels[k].x + x, e.texels[k].y + y))
          setMatTexel(mat, e.texels[k].x + x, e.texels[k].y + y, block[size_t(y) * w + x]);
  if (onPaint) onPaint(e);
  m_dirty = true;
  return int(e.texels.size()) - 1;
}

void Editor::cellBox(const SideItem& it, int j, int& x, int& y, int& w, int& h) const
{
  const int gap = ui(3);
  const int cw = std::max(4, (it.w - 4 - gap * (kCellsPerRow - 1)) / kCellsPerRow);
  x = it.x + 2 + j * (cw + gap);
  y = it.y + 1;
  w = cw;
  h = std::max(4, it.h - 2);
}

int Editor::cellAt(const SideItem& it, int px, int py) const
{
  if (it.kind != SideItem::Cells) return 0;
  for (int j = 0; j < it.count; ++j) {
    int x, y, w, h;
    cellBox(it, j, x, y, w, h);
    if (px >= x && py >= y && px < x + w && py < y + h) return it.index + j;
  }
  return 0;
}

bool Editor::cellThumbnail(int slot, int cell, int w, int h, std::vector<uint32_t>& out) const
{
  const Mesh& r = model();
  if (slot < 1 || slot > int(r.anim.slots.size()) || w < 1 || h < 1) return false;
  const ExprSlot& sl = r.anim.slots[slot - 1];
  if (cell < 1 || cell > int(sl.cells.size())) return false;
  double lo[2], hi[2];
  if (!slotBounds(r, slot, lo, hi)) return false;
  const double u0 = lo[0] + sl.cells[cell - 1][0], v0 = lo[1] + sl.cells[cell - 1][1];
  const double bw = std::max(1.0, hi[0] - lo[0]), bh = std::max(1.0, hi[1] - lo[1]);
  // the region, as big as fits, centered; a checkerboard behind its transparent texels
  const double k = std::min(w / bw, h / bh);
  const double ox = (w - bw * k) / 2, oy = (h - bh * k) / 2;
  const MaterialTexture* tx = slotTexture(slot, nullptr);
  const bool tex = tx != nullptr;
  out.assign(size_t(w) * h, rgba(0x2a, 0x27, 0x30));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      if (x < ox - 0.5 || y < oy - 0.5 || x >= ox + bw * k + 0.5 || y >= oy + bh * k + 0.5) continue;
      const bool ck = ((x / 4) + (y / 4)) & 1;
      uint32_t c = ck ? rgba(0x9a, 0x96, 0xa0) : rgba(0x7a, 0x76, 0x80);
      if (tex) {
        const int txx = int(std::floor(u0 + (x + 0.5 - ox) / k)), ty = int(std::floor(v0 + (y + 0.5 - oy) / k));
        const int tw = tx->w, th = tx->h;
        const uint32_t t = tx->px[size_t(((ty % th) + th) % th) * tw + ((txx % tw) + tw) % tw];
        const int a = int((t >> 24) & 255);
        auto mix = [&](int sh) {
          return (int((c >> sh) & 255) * (255 - a) + int((t >> sh) & 255) * a) / 255;
        };
        c = rgba(mix(0), mix(8), mix(16));
      }
      out[size_t(y) * w + x] = c;
    }
  return true;
}

void Editor::deleteKeys()
{
  if (sideTab == "mat" && activeMaterial()) {
    materialAction("artUnkey");
    return;
  }
  Mesh& m = editModelRef();
  int n = 0;
  // the expression and visibility keys shown with them go too
  std::set<int> slots, visObjs;
  stepKeyOwners(slots, visObjs);
  if (owners().empty()) slots.clear(), visObjs.clear();
  if (sideTab == "face" && !m.anim.slots.empty())
    slots.insert(std::max(1, std::min(int(m.anim.slots.size()), activeSlot)));
  if (m_selCam >= 1 && m_selCam <= int(m.cameras.size()) &&
      (m_animMode == AnimMode::None || m_animMode == AnimMode::Pose) &&
      deleteCameraKey(m.cameras[m_selCam - 1], m_frame))
    ++n;
  if (lightSelected() && deleteLightKey(m.lights[size_t(m_selLight - 1)], m_frame)) ++n;
  for (int s : slots)
    if (delStep(m.anim.slots[s - 1].keys, m_frame)) ++n;
  for (int id : visObjs)
    if (m.anim.vis.count(id) && delStep(m.anim.vis[id], m_frame)) ++n;
  for (const auto& o : owners()) {
    if (o.first) {
      if (o.second >= 1 && o.second <= int(m.anim.bones.size()) && delKey(m.anim.bones[o.second - 1].keys, m_frame)) ++n;
      m_ov.bone.erase(o.second);
    }
    else {
      auto it = m.anim.objs.find(o.second);
      if (it != m.anim.objs.end() && delKey(it->second.keys, m_frame)) ++n;
      m_ov.obj.erase(o.second);
    }
  }
  if (!n) {
    say("Delete Keyframe: no keyframe at frame " + std::to_string(m_frame));
    repose();
    return;
  }
  say(std::to_string(n) + " keyframe(s) deleted");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;   // deleting must not re-key through the Auto Keying hook
  animChanged("Delete Keyframe");
  m_keyingNow = wasKeying;
}

void Editor::clearPose(int which)
{
  const auto list = owners();
  if (list.empty()) return;
  for (const auto& o : list) {
    Pose9 v = ownerValues(o.first, o.second);
    for (int c = which * 3; c < which * 3 + 3; ++c) v[c] = kRestPose[c];
    (o.first ? m_ov.bone : m_ov.obj)[o.second] = v;
  }
  say(which == 0 ? "Location cleared" : which == 1 ? "Rotation cleared" : "Scale cleared");
  if (keyingOn())
    insertPoseKeys();
  else
    repose();
}

bool Editor::boneWeightAction(const std::string& what)
{
  if (m_objMode) {
    say("Bone weights: select vertices in Edit Mode (Tab), then Ctrl+G");
    return false;
  }
  const std::set<int> vs = selVerts();
  const int nb = int(m_mesh.anim.bones.size());
  if (vs.empty() || !nb) {
    say(nb ? "Bone weights: select vertices first" : "Bone weights: add an armature first (Shift+A)");
    return false;
  }
  int bone = 0;
  const size_t colon = what.find(':');
  if (colon != std::string::npos) bone = std::atoi(what.c_str() + colon + 1);
  const std::string op = what.substr(0, colon);
  if ((op == "assign" || op == "remove") && (bone < 1 || bone > nb)) return false;
  int n = 0;
  for (int v : vs) {
    auto& w = m_mesh.verts[size_t(v)].weights;
    if (op == "assign") w = {{bone, 1.0}};   // rigid: only this bone moves it
    else if (op == "remove") {
      if (!w.erase(bone)) continue;
    }
    else if (op == "clear") {
      if (w.empty()) continue;
      w.clear();
    }
    else return false;
    ++n;
  }
  const std::string name = bone ? m_mesh.anim.bones[size_t(bone - 1)].name : "";
  say(op == "assign"   ? std::to_string(n) + " vertices follow " + name + " (100%)"
      : op == "remove" ? std::to_string(n) + " vertices removed from " + name
                       : std::to_string(n) + " vertices without bone weights");
  m_dirty = true;
  changed(op == "assign" ? "Assign to Bone" : op == "remove" ? "Remove from Bone" : "Remove from All Bones");
  return true;
}

int Editor::setArmatureChildren(bool on)
{
  Mesh& m = editModelRef();
  int n = 0;
  for (int id : m_selObj) {
    int& bits = m.objFlags[id];
    const bool was = (bits & kArmChild) != 0;
    if (on) bits |= kArmChild;
    else bits &= ~kArmChild;
    if (!bits) m.objFlags.erase(id);
    if (was != on) ++n;
  }
  return n;
}

int Editor::selectAllBones()
{
  const int nb = int(model().anim.bones.size());
  if (!nb) {
    say("Select All Bones: there is no armature (Shift+A > Armature)");
    return 0;
  }
  // bones are picked in Pose Mode and Bone Edit
  if (m_animMode == AnimMode::None) setAnimMode(AnimMode::Pose);
  m_selBones.clear();
  m_joints.clear();
  for (int i = 1; i <= nb; ++i) {
    if (!bonePickable(i)) continue;
    m_selBones.insert(i);
    if (m_animMode == AnimMode::Bones) {
      m_joints.insert({i, 0});
      m_joints.insert({i, 1});
    }
  }
  // only the bones: the objects are let go
  if (m_animMode != AnimMode::Bones) {
    m_selF.clear();
    updateSelectionForObjects();
  }
  if (!m_selBones.count(m_activeBone) && !m_selBones.empty()) m_activeBone = *m_selBones.begin();
  const int n = int(m_selBones.size());
  say(std::to_string(n) + " bone(s) selected" + (n < nb ? " (" + std::to_string(nb - n) + " hidden)" : ""));
  m_dirty = true;
  return n;
}

void Editor::parentObjects(bool clear)
{
  Mesh& m = editModelRef();
  int n = 0;
  if (clear) {
    for (int id : m_selObj)
      if (m.anim.objs.count(id) && m.anim.objs[id].parent) {
        setObjParent(m, id, 0);
        ++n;
      }
    n += setArmatureChildren(false);   // nor a child of the armature
    say(std::to_string(n) + " parent(s) cleared");
  }
  else if (m_selArm && m_objMode && !m_selObj.empty() && !m.anim.bones.empty()) {
    // the armature is the parent (selected last): the objects follow it, without deforming
    setArmatureChildren(true);
    say(std::to_string(m_selObj.size()) + " object(s) parented to the armature (they move with it)");
    animChanged("Parent to Armature");
    return;
  }
  else {
    if (!m_activeObj || m_selObj.size() < 2) {
      say("Parent: select the children, then the parent last (Shift+click)");
      return;
    }
    animObj(m, m_activeObj);
    for (int id : m_selObj)
      if (id != m_activeObj && setObjParent(m, id, m_activeObj)) ++n;
    say(std::to_string(n) + " object(s) parented to " + objName(m_activeObj));
  }
  if (n) animChanged(clear ? "Clear Parent" : "Parent");
}

void Editor::parentBones(bool clear)
{
  if (!clear) {
    parentBonesTo(false);
    return;
  }
  Mesh& m = editModelRef();
  int n = 0;
  for (int b : m_selBones) {
    if (clear) {
      if (b >= 1 && b <= int(m.anim.bones.size()) && m.anim.bones[b - 1].parent) {
        setBoneParent(m, b, 0);
        ++n;
      }
    }
    else if (b != m_activeBone && setBoneParent(m, b, m_activeBone)) {
      m.anim.bones[b - 1].connect = false;
      ++n;
    }
  }
  if (!clear && n == 0) {
    say("Parent: select the bones, then the parent bone last");
    return;
  }
  say(clear ? std::to_string(n) + " parent(s) cleared" : std::to_string(n) + " bone(s) parented");
  if (n) animChanged(clear ? "Clear Bone Parent" : "Parent Bones");
}

int Editor::addBoneAtCursor()
{
  Mesh& m = editModelRef();
  const Vec3 head = cursor3d;
  const Vec3 tail{{head[0], head[1] + 0.5, head[2]}};
  const int b = addBone(m, head, tail, 0, "Bone");
  m_selBones = {b};
  m_activeBone = b;
  m_joints = {{b, 1}};
  say("Armature started at the 3D cursor: " + m.anim.bones[b - 1].name);
  animChanged("Add Armature");
  return b;
}

int Editor::addBoneToActive()
{
  Mesh& m = editModelRef();
  const int nb = int(m.anim.bones.size());
  if (m_activeBone < 1 || m_activeBone > nb) return addBoneAtCursor();
  const Bone from = m.anim.bones[m_activeBone - 1];
  Vec3 d{{from.tail[0] - from.head[0], from.tail[1] - from.head[1], from.tail[2] - from.head[2]}};
  if (std::sqrt(dot(d, d)) < 1e-6) d = Vec3{{0, 0.5, 0}};
  const Vec3 tail{{from.tail[0] + d[0], from.tail[1] + d[1], from.tail[2] + d[2]}};
  const int b = addBone(m, from.tail, tail, m_activeBone, from.name);
  m.anim.bones[b - 1].connect = true;
  m_selBones = {b};
  m_activeBone = b;
  m_joints = {{b, 1}};
  say("Bone added to " + from.name + ": " + m.anim.bones[b - 1].name);
  animChanged("Add Bone");
  return b;
}

void Editor::deleteSelectedBones()
{
  if (m_selBones.empty()) {
    say("Delete: select bones");
    return;
  }
  const size_t n = m_selBones.size();
  deleteBones(editModelRef(), m_selBones);
  m_selBones.clear();
  m_joints.clear();
  m_activeBone = 0;
  m_ov.bone.clear();
  say(std::to_string(n) + " bone(s) deleted");
  animChanged("Delete Bones");
}

void Editor::autoWeightsOfSelection()
{
  Mesh& m = editModelRef();
  if (m.anim.bones.empty()) {
    say("Automatic Weights: add bones first");
    return;
  }
  std::set<int> vs;
  for (int fi : facesOfObjects(m_selObj))
    for (int vi : m.faces[fi].v) vs.insert(vi);
  const int n = autoWeights(m, vs.empty() ? nullptr : &vs);
  say("Automatic weights: " + std::to_string(n) + " vertices");
  animChanged("Automatic Weights");
}

void Editor::parentRigid()
{
  Mesh& m = editModelRef();
  if (m_activeBone < 1 || m_activeBone > int(m.anim.bones.size()) || m_selObj.empty()) {
    say("Bone (rigid): select the objects, then the bone (Shift+click)");
    return;
  }
  std::set<int> vs;
  for (int fi : facesOfObjects(m_selObj))
    for (int vi : m.faces[fi].v) vs.insert(vi);
  for (int vi : vs) m.verts[vi].weights = {{m_activeBone, 1.0}};
  setArmatureChildren(true);
  say(std::to_string(m_selObj.size()) + " object(s) follow " + m.anim.bones[m_activeBone - 1].name +
      " rigidly (" + std::to_string(vs.size()) + " vertices)");
  animChanged("Parent to Bone, Rigid");
}

void Editor::keyVisibility(bool show)
{
  if (m_animMode != AnimMode::Pose) {
    say(kPoseOnlyKeys);
    return;
  }
  if (m_selObj.empty()) {
    say(show ? "Show: select objects" : "Hide: select objects");
    return;
  }
  Mesh& m = editModelRef();
  for (int id : m_selObj) {
    // the first key: visible until then
    if (m.anim.vis[id].empty() && m_frame > 1) setStep(m.anim.vis[id], 1, 1);
    setStep(m.anim.vis[id], m_frame, show ? 1 : 0);
    m_ov.vis.erase(id);
  }
  say(std::to_string(m_selObj.size()) + (show ? " object(s) shown" : " object(s) hidden") + " from frame " +
      std::to_string(m_frame));
  animChanged(show ? "Show (Keyed)" : "Hide (Keyed)");
}

void Editor::clearWeightsOfSelection()
{
  Mesh& m = editModelRef();
  std::set<int> vs;
  for (int fi : facesOfObjects(m_selObj))
    for (int vi : m.faces[fi].v) vs.insert(vi);
  int n = 0;
  for (int vi = 0; vi < int(m.verts.size()); ++vi)
    if ((vs.empty() || vs.count(vi)) && !m.verts[vi].weights.empty()) {
      m.verts[vi].weights.clear();
      ++n;
    }
  say("Weights cleared: " + std::to_string(n) + " vertices");
  if (n) animChanged("Clear Weights");
}

void Editor::parentBonesTo(bool connected)
{
  Mesh& m = editModelRef();
  const int nb = int(m.anim.bones.size());
  if (m_activeBone < 1 || m_activeBone > nb) {
    say("Parent: select the bones, then the parent bone last");
    return;
  }
  int n = 0;
  for (int b : m_selBones) {
    if (b == m_activeBone || b < 1 || b > nb || !setBoneParent(m, b, m_activeBone)) continue;
    Bone& c = m.anim.bones[b - 1];
    c.connect = connected;
    if (connected) c.head = m.anim.bones[m_activeBone - 1].tail;   // the head goes to the parent's tail
    ++n;
  }
  if (n == 0) {
    say("Parent: select the bones, then the parent bone last");
    return;
  }
  say(std::to_string(n) + " bone(s) parented to " + m.anim.bones[m_activeBone - 1].name +
      (connected ? " (connected)" : " (keep offset)"));
  animChanged(connected ? "Parent Bones, Connected" : "Parent Bones");
}

void Editor::parentObjectsToArmature(bool weights)
{
  Mesh& m = editModelRef();
  if (m.anim.bones.empty()) {
    say("Armature Deform: add bones first (Bone Edit, Shift+A)");
    return;
  }
  setArmatureChildren(true);   // the objects also move with the armature (Object Mode)
  if (weights) {
    autoWeightsOfSelection();
    return;
  }
  if (m_selObj.empty()) {
    say("Armature Deform: select the objects");
    return;
  }
  clearWeightsOfSelection();
  say("Armature Deform with empty groups: paint the weights in Weight Paint");
}

// ===== the gizmo in Pose Mode and Bone Edit =====

bool Editor::animGizmoCenter(Vec3& c) const
{
  // rotating and scaling keep their pivot
  if (m_ad.on && m_ad.gizmo && (m_ad.kind == 1 || m_ad.kind == 2 || (m_ad.kind == 3 && m_ad.jointOp != 0))) {
    c = m_ad.pivot;
    return true;
  }
  Vec3 sum{{0, 0, 0}};
  int n = 0;
  if (m_animMode == AnimMode::Bones) {
    for (const auto& j : m_joints) {
      sum = add3(sum, jointPos(j.first, j.second));
      ++n;
    }
  }
  else {
    if (m_ad.on && m_ad.ikBone) {
      c = jointPos(m_ad.ikBone, 1);
      return true;
    }
    const Mesh& r = model();
    for (const auto& o : owners()) {
      if (o.first) {
        if (o.second < 1 || o.second > int(r.anim.bones.size())) continue;
        sum = add3(sum, jointPos(o.second, 0));
        ++n;
        continue;
      }
      // an object: its origin where the pose puts it
      Vec3 origin;
      const auto it = r.anim.objs.find(o.second);
      if (it != r.anim.objs.end())
        origin = it->second.origin;
      else {
        std::set<int> vs;
        for (int fi : facesOfObjects({o.second}))
          for (int vi : m_mesh.faces[fi].v) vs.insert(vi);
        if (vs.empty()) continue;
        origin = pivotOf(vs);
        sum = add3(sum, origin);
        ++n;
        continue;
      }
      const auto w = m_om.find(o.second);
      sum = add3(sum, w != m_om.end() ? matApply(w->second, origin) : origin);
      ++n;
    }
  }
  if (!n) return false;
  c = mul3(sum, 1.0 / n);
  return true;
}

// a bone's own axes at rest: Z along it (head to tail); X across it, as near the world's X
// as it can be (the world's Y for a bone along X); Y completes them as the world's axes do
Axes boneRestAxes(const Vec3& head, const Vec3& tail)
{
  const Vec3 z = normalize(sub3(tail, head));
  if (z[0] == 0 && z[1] == 0 && z[2] == 0) return kGlobalAxes;
  Vec3 ref = kGlobalAxes[0];
  if (std::abs(dot(ref, z)) > 0.99) ref = kGlobalAxes[1];
  const Vec3 x = normalize(sub3(ref, mul3(z, dot(ref, z))));
  const Vec3 y = cross(x, z);   // the world's axes: X x Z = Y here (y is up inside)
  return cleanAxes(Axes{x, y, z}).value_or(kGlobalAxes);
}

std::optional<Axes> Editor::animOrientAxes(Orientation o) const
{
  if (o != Orientation::Local && o != Orientation::Gimbal && o != Orientation::Parent) return std::nullopt;
  const Mesh& r = model();
  const int nb = int(r.anim.bones.size());
  auto axesOf = [&](const Mat34& M) -> std::optional<Axes> {
    const Mat34 L = linear(M);
    return cleanAxes(Axes{matApply(L, kGlobalAxes[0]), matApply(L, kGlobalAxes[1]), matApply(L, kGlobalAxes[2])});
  };
  // the active bone, else the active object, else the first selected
  int bone = 0, obj = 0;
  if (m_selBones.count(m_activeBone)) bone = m_activeBone;
  else if (m_selObj.count(m_activeObj)) obj = m_activeObj;
  else if (!m_selBones.empty()) bone = *m_selBones.begin();
  else if (!m_selObj.empty()) obj = *m_selObj.begin();
  // Bone Edit: the bone of a selected joint
  if (!bone && !obj && m_animMode == AnimMode::Bones && !m_joints.empty()) bone = m_joints.begin()->first;
  if (bone >= 1 && bone <= nb) {
    if (o == Orientation::Parent) bone = r.anim.bones[bone - 1].parent;
    if (bone < 1 || bone > nb) return kGlobalAxes;
    // the bone's own axes: Z from the head to the tail (the thin end), turned by the pose
    const Bone& bn = r.anim.bones[bone - 1];
    const Axes rest = boneRestAxes(bn.head, bn.tail);
    if (m_animMode == AnimMode::Bones || bone > int(m_bm.size())) return rest;
    const Mat34 L = linear(m_bm[bone - 1]);
    return cleanAxes(Axes{matApply(L, rest[0]), matApply(L, rest[1]), matApply(L, rest[2])}).value_or(rest);
  }
  if (obj) {
    if (o == Orientation::Parent) {
      const auto it = r.anim.objs.find(obj);
      obj = it != r.anim.objs.end() ? it->second.parent : 0;
    }
    const auto w = m_om.find(obj);
    if (!obj || w == m_om.end()) return kGlobalAxes;
    return axesOf(w->second).value_or(kGlobalAxes);
  }
  return std::nullopt;
}

bool Editor::animGizmoBegin(const GizmoElement& e, const GizmoFrame& g, const MouseEvent& ev)
{
  const int kind = e.kind == Handle::Move || e.kind == Handle::Plane || e.kind == Handle::Free ? 0
                 : e.kind == Handle::Rot || e.kind == Handle::RotView                       ? 1
                                                                                             : 2;
  m_mx = ev.x;
  m_my = ev.y;
  const bool ok = m_animMode == AnimMode::Bones ? startJointMove(false, kind) : startPose(kind);
  if (!ok) return false;
  AnimDrag& d = m_ad;
  d.grab = false;   // dragged with the button held: releasing confirms
  d.gizmo = true;
  d.gizmoKey = e.key;
  d.frame = Axes{g.axes[0].a, g.axes[1].a, g.axes[2].a};
  if (!d.ikBone) {
    d.pivot = g.c;
    toScreen(d.pivot, d.psx, d.psy);
  }
  if (e.axis >= 0) {
    if (e.kind == Handle::Plane)
      d.planeN = g.axes[e.axis].a;
    else {
      d.axisV = g.axes[e.axis].a;
      d.axis = e.axis;
    }
  }
  m_gzHot = e.key;
  m_dirty = true;
  return true;
}

void Editor::animLockAxis(int a)
{
  AnimDrag& d = m_ad;
  // as for meshes: the 1st press locks to the axis of the chosen orientation, the 2nd to
  // Global (to Local when the chosen one is Global), the 3rd frees it
  const Orientation seq[2] = {orientation, orientation == Orientation::Global ? Orientation::Local
                                                                             : Orientation::Global};
  const int step = d.axis == a && !d.planeN ? d.lockStep + 1 : 1;
  if (step > 2) {
    d.axis = -1;
    d.axisV.reset();
    d.lockStep = 0;
    say("Axis lock off");
  }
  else {
    const Orientation o = seq[step - 1];
    const Axes ax = orientAxes(o);
    d.axis = a;
    d.axisV = ax[size_t(a)];
    d.frame = ax;
    d.lockStep = step;
    d.planeN.reset();
    say(std::string("Locked to ") + orientationName(o) + " " + char('X' + a));
  }
  MouseEvent e;
  e.x = d.x1;
  e.y = d.y1;
  animDragTo(e);
}

// ===== picking =====

Vec3 Editor::jointPos(int b, int which) const
{
  const Bone& bn = model().anim.bones[b - 1];
  const Vec3& p = which ? bn.tail : bn.head;
  if (m_posed && b - 1 < int(m_bm.size())) return matApply(m_bm[b - 1], p);
  return p;
}

int Editor::pickBone(double x, double y) const
{
  int best = 0;
  double bd = 8;
  for (int i = 1; i <= int(model().anim.bones.size()); ++i) {
    if (!bonePickable(i)) continue;
    double hx, hy, tx, ty;
    if (!toScreen(jointPos(i, 0), hx, hy) || !toScreen(jointPos(i, 1), tx, ty)) continue;
    const double dx = tx - hx, dy = ty - hy, l2 = dx * dx + dy * dy;
    const double t = l2 > 1e-9 ? std::max(0.0, std::min(1.0, ((x - hx) * dx + (y - hy) * dy) / l2)) : 0;
    const double d = std::hypot(x - (hx + dx * t), y - (hy + dy * t));
    if (d < bd) {
      bd = d;
      best = i;
    }
  }
  return best;
}

bool Editor::pickJoint(double x, double y, std::pair<int, int>& out) const
{
  double bd = 7;
  bool found = false;
  for (int i = 1; i <= int(model().anim.bones.size()); ++i)
    for (int w = 1; w >= 0; --w) {
      if (!bonePickable(i)) continue;
      double sx, sy;
      if (!toScreen(jointPos(i, w), sx, sy)) continue;
      const double d = std::hypot(x - sx, y - sy);
      if (d < bd) {
        bd = d;
        out = {i, w};
        found = true;
      }
    }
  return found;
}

Vec3 Editor::viewPlaneHit(double x, double y, const Vec3& p) const
{
  Vec3 o, d, co, n;
  rayAt(x, y, o, d);
  rayAt(m_w / 2.0, m_h / 2.0, co, n);
  const double dn = dot(d, n);
  if (std::abs(dn) < 1e-12) return p;
  const double t = dot(sub3(p, o), n) / dn;
  return add3(o, mul3(d, t));
}

// ===== Pose Mode transforms =====

bool Editor::startPose(int kind)
{
  if (m_animMode != AnimMode::Pose && m_animMode != AnimMode::Weight) return false;
  const auto list = owners();
  if (list.empty()) {
    say("Select objects or bones first");
    return false;
  }
  AnimDrag d;
  d.on = d.grab = true;
  d.kind = kind;
  d.x0 = d.x1 = m_mx;
  d.y0 = d.y1 = m_my;
  Vec3 sum{{0, 0, 0}};
  const Mesh& r = model();
  for (const auto& o : list) {
    const bool had = (o.first ? m_ov.bone : m_ov.obj).count(o.second) > 0;
    const Pose9 v = ownerValues(o.first, o.second);
    if (o.first) {
      const Bone& b = r.anim.bones[o.second - 1];
      d.bones[o.second] = {had, v};
      d.boneW[o.second] = m_bm[o.second - 1];
      d.boneParent[o.second] = b.parent ? m_bm[b.parent - 1] : matIdent();
      sum = add3(sum, matApply(m_bm[o.second - 1], b.head));
    }
    else {
      // an object posed for the first time gets its entry (origin: the centre of its vertices)
      const Vec3 origin = animObj(editModelRef(), o.second).origin;
      const AnimObj& ao = r.anim.objs.at(o.second);
      const auto w = m_om.find(o.second);
      const Mat34 W = w != m_om.end() ? w->second : matIdent();
      const auto pw = m_om.find(ao.parent);
      d.objs[o.second] = {had, v};
      d.objW[o.second] = W;
      d.objParent[o.second] = ao.parent && pw != m_om.end() ? pw->second : matIdent();
      sum = add3(sum, matApply(W, origin));
    }
  }
  d.pivot = mul3(sum, 1.0 / list.size());
  // Auto IK: moving one bone moves the tail of its chain (a bone with no parent just moves)
  if (autoIK && kind == 0 && list.size() == 1 && list[0].first && list[0].second >= 1 &&
      list[0].second <= int(r.anim.bones.size()) && r.anim.bones[list[0].second - 1].parent > 0) {
    const std::vector<Bone>& bones = r.anim.bones;
    const int b = list[0].second;
    d.chain = autoIKChain(bones, b, autoIKLen);
    if (!d.chain.empty()) {
      d.ikBone = b;
      d.W0 = m_bm;
      for (int i = 1; i <= int(bones.size()); ++i) d.fk.push_back(boneValues(r, i, m_frame, &m_ov));
      for (int c : d.chain)
        if (!d.bones.count(c)) d.bones[c] = {m_ov.bone.count(c) > 0, d.fk[c - 1]};
      d.tail0 = matApply(m_bm[b - 1], bones[b - 1].tail);
      d.pivot = d.tail0;
    }
  }
  toScreen(d.pivot, d.psx, d.psy);
  d.label = kind == 0 ? "Pose Move" : kind == 1 ? "Pose Rotate" : "Pose Scale";
  m_ad = d;
  say(std::string(kind == 0 ? "G move" : kind == 1 ? "R rotate" : "S scale") +
      ": move the mouse, click or Enter confirms, X / Y / Z locks an axis, Esc cancels");
  return true;
}

bool Editor::startJointMove(bool extrude, int op)
{
  if (m_animMode != AnimMode::Bones) return false;
  Mesh& m = m_mesh;
  AnimDrag d;
  d.bonesBefore = m.anim.bones;
  if (extrude) {
    std::set<std::pair<int, int>> tails;
    for (const auto& j : m_joints)
      if (j.second == 1) tails.insert(j);
    if (tails.empty()) {
      say("Extrude: select the tail of a bone");
      return false;
    }
    std::set<std::pair<int, int>> fresh;
    for (const auto& j : tails) {
      const Bone& from = m.anim.bones[j.first - 1];
      const int nb = addBone(m, from.tail, from.tail, j.first, from.name);
      m.anim.bones[nb - 1].connect = true;
      fresh.insert({nb, 1});
      m_activeBone = nb;
    }
    m_joints = fresh;
    m_selBones.clear();
    for (const auto& j : fresh) m_selBones.insert(j.first);
  }
  if (m_joints.empty()) {
    say("Select joints or bones first");
    return false;
  }
  d.on = d.grab = true;
  d.kind = 3;
  d.jointOp = extrude ? 0 : std::max(0, std::min(2, op));
  d.x0 = d.x1 = m_mx;
  d.y0 = d.y1 = m_my;
  Vec3 sum{{0, 0, 0}};
  for (const auto& j : m_joints) {
    const Vec3 p = jointPos(j.first, j.second);
    d.joints[j] = p;
    sum = add3(sum, p);
  }
  d.pivot = mul3(sum, 1.0 / m_joints.size());
  toScreen(d.pivot, d.psx, d.psy);
  d.label = extrude ? "Extrude Bone" : d.jointOp == 1 ? "Rotate Joints" : d.jointOp == 2 ? "Scale Joints" : "Move Joints";
  m_ad = d;
  say(std::string(extrude ? "E extrude" : d.jointOp == 1 ? "R rotate" : d.jointOp == 2 ? "S scale" : "G move") +
      ": move the mouse, click confirms, X / Y / Z locks, Esc cancels");
  m_dirty = true;
  return true;
}

void Editor::animDragTo(const MouseEvent& ev)
{
  AnimDrag& d = m_ad;
  d.x1 = ev.x;
  d.y1 = ev.y;
  if (std::hypot(d.x1 - d.x0, d.y1 - d.y0) > 2) d.moved = true;
  // the locked axis: a gizmo axis (any orientation) or X / Y / Z
  const std::optional<Vec3> lockA = d.axisV ? d.axisV : d.axis >= 0 ? std::optional<Vec3>(kAnimAxes[d.axis]) : std::nullopt;
  auto planeDelta = [&]() {
    Vec3 dv = sub3(viewPlaneHit(d.x1, d.y1, d.pivot), viewPlaneHit(d.x0, d.y0, d.pivot));
    if (lockA) dv = mul3(*lockA, dot(dv, *lockA));
    else if (d.planeN) dv = sub3(dv, mul3(*d.planeN, dot(dv, *d.planeN)));
    return dv;
  };
  // rotate: the angle around the pivot on screen, about the locked axis or the view
  auto rotation = [&](Vec3& axis) {
    double ang = std::atan2(d.y1 - d.psy, d.x1 - d.psx) - std::atan2(d.y0 - d.psy, d.x0 - d.psx);
    Vec3 o, dir;
    rayAt(d.psx, d.psy, o, dir);
    if (lockA) {
      axis = *lockA;
      if (dot(axis, dir) < 0) ang = -ang;
    }
    else
      axis = normalize(dir);
    return ang;
  };
  auto scaleFactor = [&]() {
    const double r0 = std::max(1.0, std::hypot(d.x0 - d.psx, d.y0 - d.psy));
    return std::hypot(d.x1 - d.psx, d.y1 - d.psy) / r0;
  };
  if (d.kind == 0 && d.ikBone) {
    const Vec3 goal = add3(d.tail0, planeDelta());
    for (const auto& kv : model3d::autoIK(model().anim.bones, d.W0, d.fk, d.ikBone, goal, d.chain, 32, autoIKPlane))
      m_ov.bone[kv.first] = kv.second;
    repose();
  }
  else if (d.kind <= 2) {
    Vec3 axis{{0, 0, 0}};
    double ang = 0, f = 1;
    Vec3 dv{{0, 0, 0}};
    if (d.kind == 0)
      dv = planeDelta();
    else if (d.kind == 1)
      ang = rotation(axis);
    else
      f = scaleFactor();
    auto apply = [&](bool bone, int id, const Pose9& v0, const Mat34& W0, const Mat34& P, const Vec3& pivotLocal) {
      Pose9 v = v0;
      if (d.kind == 0) {
        const Vec3 ld = matApply(matInverse(linear(P)), dv);
        v[0] = clean5(v0[0] + ld[0]);
        v[1] = clean5(v0[1] + ld[2]);
        v[2] = clean5(v0[2] + ld[1]);
      }
      else if (d.kind == 1) {
        const Vec3 pw = matApply(W0, pivotLocal);
        const Mat34 W1 = matMul(matAround(matRot(axis, ang), pw), W0);
        v = valuesFromWorld(P, W1, v0);
      }
      else {
        if (d.axis < 0)
          for (int c = 6; c < 9; ++c) v[c] = clean5(v0[c] * f);
        else
          v[6 + d.axis] = clean5(v0[6 + d.axis] * f);
      }
      (bone ? m_ov.bone : m_ov.obj)[id] = v;
    };
    const Mesh& r = model();
    for (const auto& kv : d.bones)
      apply(true, kv.first, kv.second.second, d.boneW[kv.first], d.boneParent[kv.first],
            r.anim.bones[kv.first - 1].head);
    for (const auto& kv : d.objs) {
      const auto it = r.anim.objs.find(kv.first);
      apply(false, kv.first, kv.second.second, d.objW[kv.first], d.objParent[kv.first],
            it != r.anim.objs.end() ? it->second.origin : Vec3{{0, 0, 0}});
    }
    repose();
  }
  else if (d.kind == 3) {
    std::vector<Bone>& bones = m_mesh.anim.bones;
    Vec3 dv{{0, 0, 0}}, axis{{0, 0, 0}};
    double ang = 0, f = 1;
    if (d.jointOp == 0) dv = planeDelta();
    else if (d.jointOp == 1) ang = rotation(axis);
    else f = scaleFactor();
    const Mat34 R = d.jointOp == 1 ? matAround(matRot(axis, ang), d.pivot) : matIdent();
    for (const auto& kv : d.joints) {
      Bone& b = bones[kv.first.first - 1];
      Vec3 p = kv.second;
      if (d.jointOp == 0) p = add3(p, dv);
      else if (d.jointOp == 1) p = matApply(R, p);
      else if (lockA) p = add3(p, mul3(*lockA, dot(sub3(p, d.pivot), *lockA) * (f - 1)));
      else p = add3(d.pivot, mul3(sub3(p, d.pivot), f));
      (kv.first.second ? b.tail : b.head) = p;
    }
    // connected bones keep their head on the parent's tail
    for (int i = 1; i <= int(bones.size()); ++i) {
      Bone& b = bones[i - 1];
      if (!b.connect || b.parent < 1 || b.parent > int(bones.size())) continue;
      if (d.joints.count({i, 0}))
        bones[b.parent - 1].tail = b.head;
      else
        b.head = bones[b.parent - 1].tail;
    }
    m_dirty = true;
  }
  else if (d.kind == 4) {
    goFrame(timelineFrameAt(d.x1));
  }
  else if (d.kind == 5) {
    d.toFrame = timelineFrameAt(d.x1);
    m_dirty = true;
  }
  else if (d.kind == 8) {
    int x0, x1, y0, y1, px0, px1, py0, py1;
    graphGeom(x0, x1, y0, y1, px0, px1, py0, py1);
    const double t = (d.x1 - px0) / std::max(1, px1 - px0);
    goFrame(int(std::floor(t * std::max(1, frameCount() - 1) + 1.5)));
  }
  else if (d.kind == 6) {
    paintWeights(d.x1, d.y1);
  }
  else if (d.kind == 7) {
    std::vector<AnimKey>* keys = graphKeysRef();
    if (!keys) return;
    int x0, x1, y0, y1, px0, px1, py0, py1;
    graphGeom(x0, x1, y0, y1, px0, px1, py0, py1);
    const int n = frameCount();
    const double per = (d.gHi - d.gLo) / std::max(1, py1 - py0);
    double val = d.gVal0 - (d.y1 - d.y0) * per;
    if (ev.mods.ctrl) val = std::round(val * 10) / 10;
    *keys = d.keysBefore;
    AnimKey* k = keyAt(*keys, d.gFrame0);
    if (!k) return;
    k->v[d.gChannel] = clean5(val);
    const double gx0 = px0 + (d.gFrame0 - 1) / double(std::max(1, n - 1)) * (px1 - px0);
    const double fx = gx0 + (d.x1 - d.x0);
    const int f = std::max(1, std::min(n, int(std::floor((fx - px0) / std::max(1, px1 - px0) * std::max(1, n - 1) + 1.5))));
    m_gsel.frame = d.gFrame0;
    if (f != d.gFrame0 && !keyAt(*keys, f)) {
      moveKey(*keys, d.gFrame0, f);
      m_gsel.frame = f;
    }
    d.moved = true;
    repose();
  }
}

void Editor::animDragEnd(bool cancel)
{
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;   // a drag end keys (or poses) by itself: no hook re-entry
  AnimDrag d = m_ad;
  m_ad = AnimDrag();
  if (d.kind <= 2) {
    if (cancel) {
      for (const auto& kv : d.bones) {
        if (kv.second.first) m_ov.bone[kv.first] = kv.second.second;
        else m_ov.bone.erase(kv.first);
      }
      for (const auto& kv : d.objs) {
        if (kv.second.first) m_ov.obj[kv.first] = kv.second.second;
        else m_ov.obj.erase(kv.first);
      }
      say("Cancelled");
      repose();
    }
    else if (keyingOn()) {
      // the whole chain moved by Auto IK gets its keys
      if (d.ikBone) {
        Mesh& m = editModelRef();
        for (const auto& kv : d.bones) {
          setKey(m.anim.bones[kv.first - 1].keys, m_frame, ownerValues(true, kv.first));
          m_ov.bone.erase(kv.first);
        }
      }
      insertPoseKeys();
    }
    else {
      say("Posed (I inserts a keyframe; changing the frame drops an unkeyed pose)");
      repose();
    }
  }
  else if (d.kind == 3) {
    if (cancel) {
      m_mesh.anim.bones = d.bonesBefore;
      std::set<std::pair<int, int>> keep;
      for (const auto& j : m_joints)
        if (j.first <= int(d.bonesBefore.size())) keep.insert(j);
      m_joints = keep;
      std::set<int> sb;
      for (int b : m_selBones)
        if (b <= int(d.bonesBefore.size())) sb.insert(b);
      m_selBones = sb;
      say("Cancelled");
      m_dirty = true;
    }
    else
      changed(d.label);
  }
  else if (d.kind == 5) {
    // every selected key moves with the one dragged (all the rows shown)
    if (!cancel && d.toFrame >= 1 && d.toFrame != d.keyFrame) {
      std::set<int> frames = m_keySel;
      frames.insert(d.keyFrame);
      if (moveKeyFrames(frames, d.toFrame - d.keyFrame)) goFrame(d.toFrame);
    }
  }
  else if (d.kind == 6) {
    animChanged("Weight Paint");
  }
  else if (d.kind == 7) {
    if (cancel) {
      if (std::vector<AnimKey>* keys = graphKeysRef()) *keys = d.keysBefore;
      m_gsel.frame = d.gFrame0;
      repose();
    }
    else if (d.moved)
      animChanged("Graph Edit");
  }
  m_keyingNow = wasKeying;
  m_dirty = true;
}

// ===== weights =====

void Editor::weightFaceColors(std::map<int, uint32_t>& out) const
{
  const Mesh& r = model();
  for (int fi = 0; fi < int(r.faces.size()); ++fi) {
    const Face& f = r.faces[fi];
    if (f.v.empty()) continue;
    double s = 0;
    for (int vi : f.v) s += weightOf(r.verts[vi], m_activeBone);
    int cr, cg, cb;
    weightColor(s / f.v.size(), cr, cg, cb);
    out[fi] = rgba(cr, cg, cb);
  }
}

void Editor::paintWeights(double x, double y)
{
  if (!m_posed || m_activeBone < 1) return;
  bool any = false;
  for (int vi = 0; vi < int(m_mesh.verts.size()) && vi < int(m_rest.verts.size()); ++vi) {
    double sx, sy;
    if (!toScreen(m_mesh.verts[vi].p, sx, sy)) continue;
    if (std::hypot(sx - x, sy - y) > weightRadius) continue;
    setWeight(m_rest.verts[vi], m_activeBone, m_ad.sub ? 0 : weightValue);
    any = true;
  }
  if (any) {
    m_ad.moved = true;
    repose();
  }
}

// ===== mouse and keys =====

bool Editor::animMouseDown(const MouseEvent& ev)
{
  if (m_ad.on) {
    if (m_ad.grab) {
      if (ev.button == Button::Left) animDragEnd(false);
      else if (ev.button == Button::Right) animDragEnd(true);
    }
    return true;
  }
  if (ev.button == Button::Left && timelineShown && ev.y >= m_h - kFootH - ui(kTimelineH) && ev.y < m_h - kFootH &&
      !sideContains(ev.x, ev.y))
    return timelineDown(ev);
  // the keys' menu: a right click on the frames (on a key not selected: that key)
  if (ev.button == Button::Right && overTimelineFrames(ev.x, ev.y)) {
    const int f = timelineFrameAt(ev.x);
    const std::vector<int> keys = keyFramesShown();
    if (std::binary_search(keys.begin(), keys.end(), f) && !m_keySel.count(f)) m_keySel = {f};
    pendingMenu = "tlkeys";
    m_dirty = true;
    return true;
  }
  if ((ev.button == Button::Left || ev.button == Button::Right) && overAudio(ev.x, ev.y)) return audioDown(ev);
  if (ev.button == Button::Left && timelineShown && graphShown && ev.y >= m_h - kFootH - timelineH() &&
      ev.y < m_h - kFootH - ui(kTimelineH) - audioH() && !sideContains(ev.x, ev.y))
    return graphDown(ev);
  if (m_animMode == AnimMode::None || ev.button != Button::Left) return false;
  if (tool == ToolAction::Pan || tool == ToolAction::Zoom) return false;
  // the paint tools paint the posed model (Pose Mode, Bone Edit): the click is theirs
  if (m_animMode != AnimMode::Weight && (tool == ToolAction::Paint || tool == ToolAction::Erase ||
                                         tool == ToolAction::Fill || tool == ToolAction::Pick))
    return false;
  const bool shift = ev.mods.shift;
  ensureRender();
  // the gizmo moves, rotates and scales the bones, the joints and the objects
  if (tool == ToolAction::Model && m_animMode != AnimMode::Weight && gizmoBegin(ev)) return true;
  // Pose Mode: a click on a camera selects it (missing it clears it, below)
  if (m_animMode == AnimMode::Pose && lightMouseDown(ev)) return true;
  if (m_animMode == AnimMode::Pose && cameraMouseDown(ev)) return true;
  if (m_animMode == AnimMode::Bones) {
    std::pair<int, int> j;
    if (pickJoint(ev.x, ev.y, j)) {
      if (shift && m_joints.count(j))
        m_joints.erase(j);
      else {
        if (!shift) m_joints.clear();
        m_joints.insert(j);
      }
      m_activeBone = j.first;
    }
    else if (const int b = pickBone(ev.x, ev.y)) {
      const bool both = m_joints.count({b, 0}) && m_joints.count({b, 1});
      if (!shift) m_joints.clear();
      if (shift && both) {
        m_joints.erase({b, 0});
        m_joints.erase({b, 1});
      }
      else {
        m_joints.insert({b, 0});
        m_joints.insert({b, 1});
      }
      m_activeBone = b;
    }
    else if (!shift)
      m_joints.clear();
    m_selBones.clear();
    for (const auto& jj : m_joints)
      if (m_joints.count({jj.first, 0}) && m_joints.count({jj.first, 1})) m_selBones.insert(jj.first);
    // a tail selected alone also counts for parenting and deleting
    for (const auto& jj : m_joints)
      if (jj.second == 1) m_selBones.insert(jj.first);
    m_dirty = true;
    return true;
  }
  if (m_animMode == AnimMode::Weight && !ev.mods.ctrl) {
    AnimDrag d;
    d.on = true;
    d.kind = 6;
    d.sub = shift;
    d.x0 = d.x1 = ev.x;
    d.y0 = d.y1 = ev.y;
    m_ad = d;
    paintWeights(ev.x, ev.y);
    return true;
  }
  // Pose Mode (and Ctrl+click in Weight Paint): bones first, then objects
  if (const int b = pickBone(ev.x, ev.y)) {
    if (shift && m_selBones.count(b) && m_activeBone == b)
      m_selBones.erase(b);
    else {
      if (!shift) {
        m_selBones.clear();
        if (m_animMode == AnimMode::Pose) {
          m_selF.clear();
          updateSelectionForObjects();
        }
      }
      m_selBones.insert(b);
      m_activeBone = b;
    }
    m_dirty = true;
    return true;
  }
  if (m_animMode == AnimMode::Weight) return true;
  const int fi = pickFace(ev.x, ev.y);
  const int id = fi >= 0 ? m_mesh.faces[fi].obj : 0;
  std::set<int> objs = shift ? m_selObj : std::set<int>();
  if (!shift) m_selBones.clear();
  if (id) {
    if (shift && objs.count(id) && m_activeObj == id)
      objs.erase(id);
    else
      objs.insert(id);
  }
  m_selF = facesOfObjects(objs);
  updateSelectionForObjects();
  if (id && objs.count(id)) m_activeObj = id;
  m_dirty = true;
  return true;
}

bool Editor::animKeyDown(const KeyEvent& ev)
{
  const std::string& k = ev.key;
  const bool ctrl = ev.mods.ctrl, shift = ev.mods.shift, alt = ev.mods.alt;
  if (m_ad.on) {
    if (!m_ad.grab) return true;
    if (k == "escape") animDragEnd(true);
    else if (k == "enter") animDragEnd(false);
    else if (k == "x" || k == "y" || k == "z")
      animLockAxis(k == "x" ? 0 : k == "y" ? 1 : 2);
    return true;
  }
  if (ctrl && k == "tab") {
    setAnimMode(m_animMode == AnimMode::None ? AnimMode::Pose : AnimMode::None);
    return true;
  }
  // Weight Paint: [ and ] make the brush smaller / bigger (also the Radius slider, Rig tab)
  if (m_animMode == AnimMode::Weight && !ctrl && !alt && (k == "[" || k == "]")) {
    const double r = std::round(weightRadius * (k == "]" ? 1.25 : 0.8));
    weightRadius = std::max(kBrushMin, std::min(kBrushMax, k == "]" ? std::max(r, weightRadius + 1)
                                                                   : std::min(r, weightRadius - 1)));
    say("Brush radius: " + std::to_string(int(weightRadius)) + " px  ([ smaller, ] bigger)");
    m_dirty = true;
    return true;
  }
  // the timeline's keys: Ctrl+C / Ctrl+V copy and paste them, Delete / X and Ctrl+A over it
  if (ctrl && !alt && !shift && k == "c" && (!m_keySel.empty() || overTimelineFrames(m_mx, m_my))) {
    copyKeys();
    return true;
  }
  if (ctrl && !alt && !shift && k == "v" && hasCopiedKeys()) {
    pasteKeys();
    return true;
  }
  if (overTimelineFrames(m_mx, m_my) && !alt && !shift) {
    if (!ctrl && (k == "delete" || k == "x")) {
      deleteSelectedKeys();
      return true;
    }
    if (ctrl && k == "a") {
      animAction("tlk:all");
      return true;
    }
  }
  // the program's frame shortcuts: New Frame, Remove Frame
  if (alt && !ctrl && ((k == "n" && !shift) || (k == "c" && shift))) {
    timelineAction(k == "n" ? "tl:newframe" : "tl:delframe");
    return true;
  }
  if (m_animMode == AnimMode::None) {
    if (!m_objMode) return false;
    if (k == "i" && !ctrl) {
      if (alt) deleteKeys();
      else insertKeys();
      return true;
    }
    if (k == "p" && ctrl) {
      if (model().anim.bones.empty()) parentObjects(false);
      else pendingMenu = "parent";
      return true;
    }
    if (k == "p" && alt) {
      parentObjects(true);
      return true;
    }
    return false;
  }
  if (ctrl && (k == "z" || k == "y")) return false;   // undo / redo: the program's
  // timeline keys in the animation modes
  if (k == "left" || k == "right") {
    if (shift) goFrame(k == "left" ? 1 : frameCount());
    else goFrame(m_frame + (k == "left" ? -1 : 1));
    return true;
  }
  if (k == "up" || k == "down") {
    const std::vector<int> fs = keyFramesShown();
    int to = 0;
    if (k == "up") {
      for (int f : fs)
        if (f > m_frame) { to = f; break; }
    }
    else
      for (auto it = fs.rbegin(); it != fs.rend(); ++it)
        if (*it < m_frame) { to = *it; break; }
    if (to) goFrame(to);
    return true;
  }
  if (k == "t" && !ctrl && !shift && graphShown && m_gsel.frame > 0) {
    if (std::vector<AnimKey>* keys = graphKeysRef())
      if (AnimKey* key = keyAt(*keys, m_gsel.frame)) {
        key->ip = (key->ip + 1) % 3;
        say(std::string("Interpolation: ") + kInterps[key->ip]);
        animChanged("Interpolation");
        return true;
      }
  }
  if (k == " ") {
    togglePlay();
    return true;
  }
  if (k == "tab" && !ctrl) {
    if (m_animMode == AnimMode::Bones) {
      // Bone Edit: back to Object Mode with the armature selected
      setAnimMode(AnimMode::None);
      setObjectMode(true);
      m_selF.clear();
      updateSelectionForObjects();
      selectArmature(true);
      return true;
    }
    setAnimMode(AnimMode::None);
    setObjectMode(false);
    return true;
  }
  // the view keys work as in the other modes
  const bool digit = k.size() == 1 && k[0] >= '0' && k[0] <= '9';
  const bool viewKey = ev.numpad || digit || k == "home" || k == "." || k == "n" || (k == "t" && !shift) ||
                       (k == "z" && !ctrl) || k == "-" || k == "=" || k == "+";
  if (m_animMode == AnimMode::Bones) {
    if (k == "a" && shift) addBoneAtCursor();
    else if (k == "a" && alt) {
      m_joints.clear();
      m_selBones.clear();
    }
    else if (k == "a") {
      m_joints.clear();
      m_selBones.clear();
      for (int i = 1; i <= int(m_mesh.anim.bones.size()); ++i) {
        if (!bonePickable(i)) continue;
        m_joints.insert({i, 0});
        m_joints.insert({i, 1});
        m_selBones.insert(i);
      }
    }
    else if (k == "g") startJointMove(false);
    else if (k == "r" && !ctrl) startJointMove(false, 1);
    else if (k == "s" && !ctrl) startJointMove(false, 2);
    else if (k == "e") startJointMove(true);
    else if (k == "x" || k == "delete") deleteSelectedBones();
    else if (k == "l" && !ctrl && !alt && !shift) selectAllBones();
    else if (k == "p" && ctrl) pendingMenu = "parent";
    else if (k == "p" && alt) pendingMenu = "clearparent";
    else if (viewKey) return false;
    m_dirty = true;
    return true;
  }
  // Pose Mode / Weight Paint
  if (k == "i") {
    if (alt) deleteKeys();
    else insertKeys();
  }
  else if ((k == "g" || k == "r" || k == "s") && alt) clearPose(k == "g" ? 0 : k == "r" ? 1 : 2);
  else if (k == "g") startPose(0);
  else if (k == "r") startPose(1);
  else if (k == "s") startPose(2);
  else if (k == "a" && alt) {
    m_selBones.clear();
    m_selF.clear();
    updateSelectionForObjects();
  }
  else if (k == "a") {
    for (int i = 1; i <= int(model().anim.bones.size()); ++i)
      if (bonePickable(i)) m_selBones.insert(i);
    std::set<int> all;
    for (int id : objectIds()) all.insert(id);
    m_selF = facesOfObjects(all);
    updateSelectionForObjects();
  }
  else if (k == "p" && ctrl) pendingMenu = "parent";
  else if (k == "p" && alt) pendingMenu = "clearparent";
  else if (k == "l" && !ctrl && !alt && !shift) selectAllBones();
  else if (k == "h" && m_animMode == AnimMode::Pose) {
    // as in Blender: H hides the selected bones, Alt+H shows them all again (the eye of the
    // Outliner; objects are hidden by key with Hide from This Frame in the Face tab)
    std::vector<int> list;
    if (alt) {
      for (int i = 1; i <= int(model().anim.bones.size()); ++i)
        if (boneHidden(i)) list.push_back(i);
      setBonesFlag(list, kHidden, false);
      for (int b : list)
        if (bonePickable(b)) m_selBones.insert(b);
      say(list.empty() ? "No hidden bones" : std::to_string(list.size()) + " bone(s) shown");
    }
    else if (m_selBones.empty())
      say("Hide: select bones (objects: Hide from This Frame, in the Face tab)");
    else {
      list.assign(m_selBones.begin(), m_selBones.end());
      setBonesFlag(list, kHidden, true);
      say(std::to_string(list.size()) + " bone(s) hidden (Alt+H shows them)");
      m_selBones.clear();
      m_joints.clear();
    }
  }
  else if (viewKey) return false;
  m_dirty = true;
  return true;
}

// ===== the timeline =====

void Editor::togglePlay()
{
  playing = !playing;
  // the animation plays in Pose Mode, where the keys are
  if (playing && m_animMode != AnimMode::Pose) setAnimMode(AnimMode::Pose);
  say(playing ? "Playing (Space stops)" : "Stopped");
  m_dirty = true;
}

void Editor::timelineGeom(int& x0, int& x1, int& y0, int& first, int& shown, double& fw) const
{
  x0 = 8;
  // with the Audio panel, a column at the right keeps the Mute / Solo buttons off the frames
  x1 = std::max(x0 + 40, m_w - 8 - (audioShown ? 2 * ui(14) + 4 : 0));
  y0 = m_h - kFootH - ui(kTimelineH);
  const int n = frameCount();
  // the frames keep their width and start at the left; the rest scrolls (wheel)
  fw = timelineFrameW();
  const int fit = std::max(1, int((x1 - x0) / fw));
  shown = std::min(n, fit);
  first = std::max(1, std::min(n - shown + 1, tlScroll + 1));
}

void Editor::setFps(int f)
{
  f = std::max(1, std::min(120, f));
  if (onFps) onFps(f);
  fps = f;
  say("Frame rate: " + std::to_string(f) + " fps (" + std::to_string(int(std::lround(1000.0 / f))) + " ms a frame)");
  m_dirty = true;
}

void Editor::shiftFrames(int at, int delta)
{
  if (delta == 0) return;
  Mesh& m = editModelRef();
  Anim& an = m.anim;
  // delta > 0: the keys after frame at move on; delta < 0: the keys of frame at go, the later ones move back
  auto fix = [&](auto& keys) {
    using K = typename std::decay<decltype(keys)>::type::value_type;
    std::vector<K> out;
    for (K k : keys) {
      if (delta < 0 && k.f == at) continue;
      if (k.f > at) k.f = std::max(1, k.f + delta);
      out.push_back(k);
    }
    keys = std::move(out);
  };
  for (auto& kv : an.objs) fix(kv.second.keys);
  for (Bone& b : an.bones) {
    fix(b.keys);
    fix(b.ikKeys);
  }
  for (auto& kv : an.vis) fix(kv.second);
  for (ExprSlot& s : an.slots) fix(s.keys);
  for (Camera& c : m.cameras) {
    std::vector<CameraKey> out;
    for (CameraKey k : c.keys) {
      if (delta < 0 && k.frame == at) continue;
      if (k.frame > at) k.frame = std::max(1, k.frame + delta);
      out.push_back(k);
    }
    c.keys = std::move(out);
  }
  // a track as long as the frames grows / shrinks with them
  if (an.act >= 1 && an.act <= int(an.actions.size())) {
    int& len = an.actions[an.act - 1].len;
    if (len >= at) len = std::max(1, len + delta);
  }
  m_ov = AnimOverrides();
  animChanged(delta > 0 ? "New Frame" : "Remove Frame");
}

void Editor::timelineRange(int& first, int& shown) const
{
  int x0, x1, y0;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
}

int Editor::timelineFrameW() const
{
  return std::max(ui(kTlFrameW), Canvas::textWidth("000") + 5);
}

int Editor::timelineFrameAt(double x) const
{
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  const int f = first + int(std::floor((x - x0) / fw));
  return std::max(1, std::min(std::min(frameCount(), first + shown - 1), f));
}

std::vector<int> Editor::keyFramesShown() const
{
  std::set<int> fs;
  Mesh& m = const_cast<Mesh&>(model());   // read only: nothing is created
  for (const KeyChan& c : keyChannels()) {
    if (const std::vector<AnimKey>* k = animKeysOf(m, c, false))
      for (const AnimKey& a : *k) fs.insert(a.f);
    if (const std::vector<StepKey>* k = stepKeysOf(m, c, false))
      for (const StepKey& a : *k) fs.insert(a.f);
  }
  // the selected camera's keys too
  if (m_selCam >= 1 && m_selCam <= int(m.cameras.size()))
    for (const CameraKey& k : m.cameras[m_selCam - 1].keys) fs.insert(k.frame);
  if (lightSelected())
    for (const LightKey& k : m.lights[size_t(m_selLight - 1)].keys) fs.insert(k.frame);
  return std::vector<int>(fs.begin(), fs.end());
}

std::vector<Editor::KeyChan> Editor::keyChannels() const
{
  const Mesh& r = model();
  std::vector<KeyChan> out;
  auto list = owners();
  // a selected camera alone: only its keys (keyFramesShown), not those of every object
  if (list.empty() && ((m_selCam >= 1 && m_selCam <= int(r.cameras.size())) || lightSelected())) return out;
  // nothing selected: no keys of objects or bones
  for (const auto& o : list) {
    if (o.first) {
      if (o.second < 1 || o.second > int(r.anim.bones.size())) continue;
      out.push_back({1, o.second});
      out.push_back({2, o.second});
    }
    else
      out.push_back({0, o.second});
  }
  std::set<int> slots, visObjs;
  stepKeyOwners(slots, visObjs);
  for (int sl : slots) out.push_back({3, sl});
  for (int id : visObjs) out.push_back({4, id});
  // the art timelines of the materials: the active one on the Material tab, and those of
  // the faces of the selected objects
  std::set<int> mats;
  const int nm = int(r.materials.size());
  if (sideTab == "mat" && activeMaterial()) mats.insert(activeMaterial());
  std::set<int> objs;
  for (const auto& o : owners())
    if (!o.first) objs.insert(o.second);
  if (!objs.empty())
    for (const Face& fc : r.faces)
      if (fc.mat >= 1 && fc.mat <= nm && objs.count(fc.obj) && !r.materials[size_t(fc.mat - 1)].artKeys.empty())
        mats.insert(fc.mat);
  for (int i : mats) out.push_back({5, i});
  return out;
}

std::vector<AnimKey>* Editor::animKeysOf(Mesh& m, const KeyChan& c, bool create) const
{
  if (c.kind == 0) {
    auto it = m.anim.objs.find(c.id);
    if (it != m.anim.objs.end()) return &it->second.keys;
    return create ? &animObj(m, c.id).keys : nullptr;
  }
  if (c.kind == 1 && c.id >= 1 && c.id <= int(m.anim.bones.size())) return &m.anim.bones[c.id - 1].keys;
  return nullptr;
}

std::vector<StepKey>* Editor::stepKeysOf(Mesh& m, const KeyChan& c, bool create) const
{
  if (c.kind == 2 && c.id >= 1 && c.id <= int(m.anim.bones.size())) return &m.anim.bones[c.id - 1].ikKeys;
  if (c.kind == 3 && c.id >= 1 && c.id <= int(m.anim.slots.size())) return &m.anim.slots[c.id - 1].keys;
  if (c.kind == 5 && c.id >= 1 && c.id <= int(m.materials.size())) return &m.materials[size_t(c.id - 1)].artKeys;
  if (c.kind == 4) {
    auto it = m.anim.vis.find(c.id);
    if (it != m.anim.vis.end()) return &it->second;
    return create ? &m.anim.vis[c.id] : nullptr;
  }
  return nullptr;
}

namespace {

// the keys at `frames` go `delta` frames away, over the keys that were there
template <class K>
void shiftKeys(std::vector<K>& keys, const std::set<int>& frames, int delta)
{
  std::vector<K> moved, kept;
  for (const K& k : keys) (frames.count(k.f) ? moved : kept).push_back(k);
  if (moved.empty()) return;
  std::set<int> to;
  for (K& k : moved) to.insert(k.f += delta);
  keys.clear();
  for (const K& k : kept)
    if (!to.count(k.f)) keys.push_back(k);
  keys.insert(keys.end(), moved.begin(), moved.end());
  std::sort(keys.begin(), keys.end(), [](const K& a, const K& b) { return a.f < b.f; });
}

template <class K>
int eraseKeys(std::vector<K>& keys, const std::set<int>& frames)
{
  const size_t n = keys.size();
  keys.erase(std::remove_if(keys.begin(), keys.end(), [&](const K& k) { return frames.count(k.f) > 0; }), keys.end());
  return int(n - keys.size());
}

template <class K>
std::vector<K> keysAt(const std::vector<K>& keys, const std::set<int>& frames)
{
  std::vector<K> out;
  for (const K& k : keys)
    if (frames.count(k.f)) out.push_back(k);
  return out;
}

// the keys put at their frame + delta, over the ones there
template <class K>
void putKeys(std::vector<K>& keys, const std::vector<K>& add, int delta)
{
  for (K k : add) {
    k.f += delta;
    if (k.f < 1) continue;
    keys.erase(std::remove_if(keys.begin(), keys.end(), [&](const K& o) { return o.f == k.f; }), keys.end());
    keys.push_back(k);
  }
  std::sort(keys.begin(), keys.end(), [](const K& a, const K& b) { return a.f < b.f; });
}

}  // namespace

void Editor::selectKeyFrames(const std::set<int>& frames)
{
  m_keySel.clear();
  const std::vector<int> shown = keyFramesShown();
  for (int f : frames)
    if (std::binary_search(shown.begin(), shown.end(), f)) m_keySel.insert(f);
  m_dirty = true;
}

bool Editor::moveKeyFrames(const std::set<int>& frames, int delta)
{
  if (frames.empty() || delta == 0 || dragging()) return false;
  if (*frames.begin() + delta < 1) {
    say("Move Keyframes: no frame before 1");
    return false;
  }
  const std::vector<KeyChan> chans = keyChannels();
  Mesh& m = editModelRef();
  for (const KeyChan& c : chans) {
    if (std::vector<AnimKey>* k = animKeysOf(m, c, false)) shiftKeys(*k, frames, delta);
    if (std::vector<StepKey>* k = stepKeysOf(m, c, false)) shiftKeys(*k, frames, delta);
  }
  if (m_selCam >= 1 && m_selCam <= int(m.cameras.size())) {
    std::vector<CameraKey>& ck = m.cameras[m_selCam - 1].keys;
    std::vector<CameraKey> moved, kept;
    for (const CameraKey& k : ck) (frames.count(k.frame) ? moved : kept).push_back(k);
    std::set<int> to;
    for (CameraKey& k : moved) to.insert(k.frame += delta);
    ck.clear();
    for (const CameraKey& k : kept)
      if (!to.count(k.frame)) ck.push_back(k);
    ck.insert(ck.end(), moved.begin(), moved.end());
    std::sort(ck.begin(), ck.end(), [](const CameraKey& a, const CameraKey& b) { return a.frame < b.frame; });
  }
  if (lightSelected()) {
    std::vector<LightKey>& lk = m.lights[size_t(m_selLight - 1)].keys;
    std::vector<LightKey> moved, kept;
    for (const LightKey& k : lk) (frames.count(k.frame) ? moved : kept).push_back(k);
    std::set<int> to;
    for (LightKey& k : moved) to.insert(k.frame += delta);
    lk.clear();
    for (const LightKey& k : kept)
      if (!to.count(k.frame)) lk.push_back(k);
    lk.insert(lk.end(), moved.begin(), moved.end());
    std::sort(lk.begin(), lk.end(), [](const LightKey& a, const LightKey& b) { return a.frame < b.frame; });
  }
  std::set<int> sel;
  for (int f : m_keySel) sel.insert(frames.count(f) ? f + delta : f);
  m_keySel = sel;
  say(std::to_string(frames.size()) + " keyframe(s) moved " + (delta > 0 ? "+" : "") + std::to_string(delta) +
      " frame(s)");
  animChanged("Move Keyframes");
  return true;
}

bool Editor::copyKeys()
{
  std::set<int> frames = m_keySel;
  if (frames.empty()) frames.insert(m_frame);
  KeyClip clip;
  clip.base = *frames.begin();
  Mesh& m = const_cast<Mesh&>(model());   // read only
  int n = 0;
  for (const KeyChan& c : keyChannels()) {
    if (const std::vector<AnimKey>* k = animKeysOf(m, c, false)) {
      std::vector<AnimKey> v = keysAt(*k, frames);
      n += int(v.size());
      if (!v.empty()) clip.a.push_back({c, v});
    }
    if (const std::vector<StepKey>* k = stepKeysOf(m, c, false)) {
      std::vector<StepKey> v = keysAt(*k, frames);
      n += int(v.size());
      if (!v.empty()) clip.s.push_back({c, v});
    }
  }
  if (!n) {
    say("Copy Keyframes: no keyframe at the selected frames");
    return false;
  }
  m_keyClip = clip;
  say(std::to_string(n) + " keyframe(s) of " + std::to_string(frames.size()) + " frame(s) copied");
  return true;
}

bool Editor::pasteKeys()
{
  if (!hasCopiedKeys()) {
    say("Paste Keyframes: copy some first (Ctrl+C on the timeline)");
    return false;
  }
  if (dragging()) return false;
  const int delta = m_frame - m_keyClip.base;
  Mesh& m = editModelRef();
  std::set<int> pasted;
  for (const auto& e : m_keyClip.a)
    if (std::vector<AnimKey>* k = animKeysOf(m, e.first, true)) {
      putKeys(*k, e.second, delta);
      for (const AnimKey& a : e.second) pasted.insert(a.f + delta);
      if (e.first.kind == 0) m_ov.obj.erase(e.first.id);
      else m_ov.bone.erase(e.first.id);
    }
  for (const auto& e : m_keyClip.s)
    if (std::vector<StepKey>* k = stepKeysOf(m, e.first, true)) {
      putKeys(*k, e.second, delta);
      for (const StepKey& a : e.second) pasted.insert(a.f + delta);
      if (e.first.kind == 3) m_ov.cell.erase(e.first.id);
      if (e.first.kind == 4) m_ov.vis.erase(e.first.id);
      if (e.first.kind == 5) m_ov.art.erase(e.first.id);
    }
  m_keySel.clear();
  for (int f : pasted)
    if (f >= 1) m_keySel.insert(f);
  say("Keyframes pasted at frame " + std::to_string(m_frame));
  animChanged("Paste Keyframes");
  return true;
}

bool Editor::deleteSelectedKeys()
{
  if (m_keySel.empty()) {
    deleteKeys();
    return true;
  }
  const std::vector<KeyChan> chans = keyChannels();
  Mesh& m = editModelRef();
  int n = 0;
  for (const KeyChan& c : chans) {
    if (std::vector<AnimKey>* k = animKeysOf(m, c, false)) n += eraseKeys(*k, m_keySel);
    if (std::vector<StepKey>* k = stepKeysOf(m, c, false)) n += eraseKeys(*k, m_keySel);
  }
  if (m_selCam >= 1 && m_selCam <= int(m.cameras.size())) {
    std::vector<CameraKey>& ck = m.cameras[m_selCam - 1].keys;
    const size_t before = ck.size();
    ck.erase(std::remove_if(ck.begin(), ck.end(), [&](const CameraKey& k) { return m_keySel.count(k.frame) > 0; }),
             ck.end());
    n += int(before - ck.size());
  }
  if (lightSelected()) {
    std::vector<LightKey>& lk = m.lights[size_t(m_selLight - 1)].keys;
    const size_t before = lk.size();
    lk.erase(std::remove_if(lk.begin(), lk.end(), [&](const LightKey& k) { return m_keySel.count(k.frame) > 0; }),
             lk.end());
    n += int(before - lk.size());
  }
  m_keySel.clear();
  if (!n) return false;
  say(std::to_string(n) + " keyframe(s) deleted");
  animChanged("Delete Keyframes");
  return true;
}

bool Editor::overTimelineFrames(double x, double y) const
{
  if (!timelineShown || sideContains(x, y)) return false;
  return y >= m_h - kFootH - ui(kTimelineH) + ui(kTlTopH) && y < m_h - kFootH;
}

void Editor::stepKeyOwners(std::set<int>& slots, std::set<int>& visObjs) const
{
  const Mesh& r = model();
  const int ns = int(r.anim.slots.size());
  std::set<int> objs;
  for (const auto& o : owners())
    if (!o.first) objs.insert(o.second);
  // the active slot of the Face tab; else only the keys of the selected objects
  if (sideTab == "face" && ns) slots.insert(std::max(1, std::min(ns, activeSlot)));
  if (objs.empty()) return;
  for (const Face& fc : r.faces)
    if (fc.slot >= 1 && fc.slot <= ns && objs.count(fc.obj)) slots.insert(fc.slot);
  for (const auto& kv : r.anim.vis)
    if (objs.count(kv.first)) visObjs.insert(kv.first);
}

std::vector<HeaderItem> Editor::timelineItems() const
{
  std::vector<HeaderItem> list;
  if (!timelineShown) return list;
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  auto textW = [&](const std::string& s, int pad) { return (textWidth ? textWidth(s) : int(s.size()) * 6) + pad / 2 * uiScale; };
  int x = x0;
  const int y = y0 + ui(2), h = ui(15);
  auto add = [&](const std::string& id, int w, const std::string& text, bool on, bool menu = false,
                 const std::string& tip = "") {
    HeaderItem it;
    it.id = id;
    it.x = x;
    it.y = y;
    it.w = w;
    it.h = h;
    it.text = text;
    it.on = on;
    it.menu = menu;
    it.tip = tip;
    list.push_back(it);
    x += w;
  };
  const int gw0 = textW("Graph", 14), aw = textW("Audio", 14);
  const int gw = gw0 + aw + ui(4);   // the Graph and Audio buttons at the right
  // a narrow view drops groups of buttons (they are also in the menus and the
  // shortcuts): New / Remove Frame first, then First / Last, then the keys
  for (int drop = 0; drop < 4; ++drop) {
  list.clear();
  x = x0;
  // icon buttons; their names and shortcuts show when the mouse rests on them
  add("tl:hide", ui(16), "", false, false, "Hide the Timeline\nthe header button shows it again");
  x += ui(4);
  if (drop < 2) {
    add("tl:first", ui(16), "", false, false, "First Frame (Shift+Left)");
    x -= 1;
  }
  add("tl:prev", ui(16), "", false, false, "Previous Frame (Left)");
  x -= 1;
  add("tl:play", ui(17), "", playing, false, playing ? "Pause (Space)" : "Play (Space)");
  x -= 1;
  add("tl:next", ui(16), "", false, false, "Next Frame (Right)");
  if (drop < 2) {
    x -= 1;
    add("tl:last", ui(16), "", false, false, "Last Frame (Shift+Right)");
  }
  x += ui(4);
  if (drop < 3) {
    add("tl:key", ui(16), "", false, false, "Insert Keyframe (I)\nkeeps the current pose of the selection");
    x -= 1;
    add("tl:unkey", ui(16), "", false, false, "Delete Keyframe (Alt+I)\nof the selection, at this frame");
    x -= 1;
    add("tl:auto", ui(16), "", autoKey, false, "Auto Keying\nposing inserts keyframes; a finished paint stroke keys\nthe painted object and gives the frame its own texture");
    x += ui(4);
  }
  if (drop < 1) {
    add("tl:newframe", ui(16), "", false, false, "New Frame (Alt+N)\na copy of this frame after it");
    x -= 1;
    add("tl:delframe", ui(16), "", false, false, "Remove Frame (Alt+Shift+C)\nthe keyframes after it move back");
    x += ui(4);
  }
  if (x + textW("000 / 000", 14) + ui(4) + gw <= x1) break;
  }
  // the Graph Editor at the right; the frame and the track between them when there is room
  const std::string nums = std::to_string(m_frame) + " / " + std::to_string(frameCount());
  const int room = x1 - gw - ui(4) - x;
  if (textW("Frame 000 / 000", 14) <= room)
    add("tl:frame", textW("Frame 000 / 000", 14), "Frame " + nums, false);
  else
    add("tl:frame", std::max(ui(12), std::min(room, textW("000 / 000", 14))), nums, false);
  list.back().entry = true;
  list.back().tip = "Current Frame\nclick to type it";
  {
    const std::string ft = std::to_string(fps) + " fps";
    const int fpw = textW("00 fps", 24);
    if (x + ui(4) + fpw + ui(4) + gw <= x1) {
      x += ui(4);
      add("tl:fps", fpw, ft, false, true, "Frame Rate\nframes per second of the animation (all the frames)");
    }
  }
  const Anim& an = model().anim;
  const std::string tn = an.actions.empty() ? "Action"
                       : an.actions[std::max(1, std::min(int(an.actions.size()), an.act)) - 1].name;
  const int trw = std::min(textW(tn, 24), 160);
  if (x + 6 + trw + 6 + gw <= x1) {
    x += ui(4);
    add("side:an.track", trw, tn, false, true, "Track (Action)\nthe animation shown and keyed");
  }
  x = x1 - gw0;
  add("tl:graph", gw0, "Graph", graphShown, false, "Graph Editor\nthe curves of the active item");
  // the Audio panel, left of the Graph Editor: always there, to show or hide it
  x = x1 - gw;
  add("tl:audio", aw, "Audio", audioShown, false, "Audio Tracks\nshow or hide the sounds of the animation (WAV, OGG, MP3, FLAC, MIDI)");
  return list;
}

bool Editor::timelineAction(const std::string& id)
{
  if (id == "tl:hide") timelineShown = false;
  else if (id == "tl:first") goFrame(1);
  else if (id == "tl:prev") goFrame(m_frame - 1);
  else if (id == "tl:play") togglePlay();
  else if (id == "tl:next") goFrame(m_frame + 1);
  else if (id == "tl:last") goFrame(frameCount());
  else if (id == "tl:key") insertKeys();
  else if (id == "tl:unkey") deleteKeys();
  else if (id == "tl:newframe" || id == "tl:delframe") {
    const bool add = id == "tl:newframe";
    const int at = m_frame;
    if (!add && frameCount() <= 1) {
      say("Remove Frame: the last frame is kept");
      return true;
    }
    if (!onFrameCommand || !onFrameCommand(add ? "new" : "remove")) {
      say(add ? "New Frame: the sprite could not get a frame" : "Remove Frame: the frame could not be removed");
      return true;
    }
    shiftFrames(at, add ? 1 : -1);
    say(add ? "Frame " + std::to_string(at + 1) + " added" : "Frame " + std::to_string(at) + " removed");
    goFrame(add ? at + 1 : std::max(1, std::min(at, frameCount())));
  }
  else if (id == "tl:auto") {
    autoKey = !autoKey;
    say(autoKey ? "Auto Keying on: posing in Pose Mode inserts keyframes" : "Auto Keying off");
  }
  else if (id == "tl:graph") graphShown = !graphShown;
  else if (id == "tl:audio") audioShown = !audioShown;
  else return false;
  m_dirty = true;
  return true;
}

bool Editor::timelineDown(const MouseEvent& ev)
{
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  if (ev.y < y0 + ui(kTlTopH)) {
    for (const HeaderItem& it : timelineItems())
      if (ev.x >= it.x && ev.x < it.x + it.w && ev.y >= it.y && ev.y < it.y + it.h && !it.menu && !it.entry)
        return runAction(it.id) || true;
    return true;
  }
  const int f = timelineFrameAt(ev.x);
  AnimDrag d;
  d.on = true;
  d.x0 = d.x1 = ev.x;
  d.y0 = d.y1 = ev.y;
  const std::vector<int> keys = keyFramesShown();
  const bool onKey = std::binary_search(keys.begin(), keys.end(), f);
  if (onKey && ev.mods.shift) {
    // Shift+click: the key joins the selection or leaves it
    if (!m_keySel.erase(f)) m_keySel.insert(f);
    m_dirty = true;
    return true;
  }
  if (onKey) {
    // a key: selected (with the others selected, if it was one of them) and dragged
    if (!m_keySel.count(f)) m_keySel = {f};
    d.kind = 5;
    d.keyFrame = d.toFrame = f;
  }
  else {
    if (!ev.mods.shift) m_keySel.clear();
    d.kind = 4;
  }
  m_ad = d;
  goFrame(f);
  m_dirty = true;
  return true;
}

void Editor::drawTimeline(Canvas& cv) const
{
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  const uint32_t bg = rgba(32, 32, 38, 235), text = rgba(225, 225, 232), dim = rgba(130, 130, 140),
                 btn = rgba(70, 70, 80), on = rgba(71, 114, 179), key = rgba(240, 200, 60), cur = rgba(71, 114, 179);
  cv.fillRect(0, y0, m_w, ui(kTimelineH), bg);
  // the buttons of the top row (timelineItems): a plain drawing here, the host draws them themed on top
  char buf[64];
  for (const HeaderItem& b : timelineItems()) {
    const int bx = b.x, by = b.y;
    const std::string id = b.id.substr(b.id.find(':') + 1);
    cv.fillRect(bx, by, b.w - 1, b.h, b.on ? on : btn);
    const int cx = bx + b.w / 2, cy = by + b.h / 2;
    if (!b.text.empty()) cv.text(bx + 5, cy - 3, b.text.c_str(), text);
    else if (id == "hide")
      cv.fillPolygon({double(cx - 4), double(cx + 4), double(cx)}, {double(cy - 2), double(cy - 2), double(cy + 3)}, text);
    else if (id == "first" || id == "last") {
      const int s = id == "first" ? -1 : 1;
      cv.line(cx + 4 * s, cy - 4, cx + 4 * s, cy + 4, text);
      cv.fillPolygon({double(cx - 3 * s), double(cx + 3 * s), double(cx - 3 * s)}, {double(cy - 4), double(cy), double(cy + 4)}, text);
    }
    else if (id == "prev" || id == "next") {
      const int s = id == "prev" ? -1 : 1;
      cv.fillPolygon({double(cx - 3 * s), double(cx + 3 * s), double(cx - 3 * s)}, {double(cy - 4), double(cy), double(cy + 4)}, text);
    }
    else if (id == "play") {
      if (playing) {
        cv.fillRect(cx - 4, cy - 4, 3, 9, text);
        cv.fillRect(cx + 1, cy - 4, 3, 9, text);
      }
      else
        cv.fillPolygon({double(cx - 3), double(cx + 4), double(cx - 3)}, {double(cy - 5), double(cy), double(cy + 5)}, text);
    }
    else if (id == "newframe" || id == "delframe") {
      cv.fillRect(cx - 5, cy - 4, 8, 9, dim);
      cv.fillRect(cx - 4, cy - 3, 6, 7, btn);
      cv.line(cx + 1, cy + 3, cx + 5, cy + 3, text);
      if (id == "newframe") cv.line(cx + 3, cy + 1, cx + 3, cy + 5, text);
    }
    else if (id == "key" || id == "unkey") {
      cv.fillPolygon({double(cx), double(cx + 4), double(cx), double(cx - 4)}, {double(cy - 4), double(cy), double(cy + 4), double(cy)}, key);
      if (id == "unkey") cv.line(cx - 5, cy + 5, cx + 5, cy - 5, rgba(230, 70, 70), 2);
    }
    else if (id == "auto")
      cv.disc(cx, cy, 3.5, autoKey ? rgba(230, 70, 70) : dim);
  }
  // the frames
  const int ry = y0 + ui(kTlTopH), rh = ui(kTimelineH) - ui(kTlTopH) - 2;
  cv.fillRect(x0, ry, x1 - x0, rh, rgba(46, 46, 54));
  const std::vector<int> keys = keyFramesShown();
  for (int i = 0; i < shown; ++i) {
    const int f = first + i;
    const int fx = x0 + int(std::lround(i * fw));
    const int fx1 = x0 + int(std::lround((i + 1) * fw));
    if (f == m_frame) cv.fillRect(fx, ry, std::max(1, fx1 - fx), rh, cur);
    cv.line(fx, ry, fx, ry + 3, dim);
    if (fw >= 14 || f % 5 == 0 || f == 1) {
      std::snprintf(buf, sizeof(buf), "%d", f);
      cv.text(fx + 2, ry + 1, buf, f == m_frame ? text : dim);
    }
  }
  const int ky = ry + rh - 6;
  const bool moving = m_ad.on && m_ad.kind == 5;
  const int delta = moving ? m_ad.toFrame - m_ad.keyFrame : 0;
  auto diamond = [&](int f, uint32_t c, bool ring) {
    if (f < first || f >= first + shown) return;
    const double kx = x0 + (f - first + 0.5) * fw;
    if (ring)
      cv.fillPolygon({kx, kx + 6, kx, kx - 6}, {double(ky - 6), double(ky), double(ky + 6), double(ky)}, rgba(255, 255, 255));
    cv.fillPolygon({kx, kx + 4, kx, kx - 4}, {double(ky - 4), double(ky), double(ky + 4), double(ky)}, c);
  };
  const uint32_t selKey = rgba(255, 140, 40);
  for (int f : keys) {
    const bool sel = m_keySel.count(f) || (moving && f == m_ad.keyFrame);
    diamond(f, moving && sel && delta ? dim : sel ? selKey : key, sel && !(moving && delta));
  }
  // where the selected keys go while they are dragged
  if (moving && delta)
    for (int f : keys)
      if (m_keySel.count(f) || f == m_ad.keyFrame) diamond(f + delta, selKey, true);
}

// ===== drawing the bones =====

void Editor::drawBones(Canvas& cv) const
{
  const std::vector<Bone>& bones = model().anim.bones;
  if (bones.empty()) return;
  const bool active = m_animMode != AnimMode::None;
  const int alpha = active ? 255 : 120;
  // a child bone away from its parent: a dotted line from its head to the parent's tail
  for (int i = 1; i <= int(bones.size()); ++i) {
    const int par = bones[i - 1].parent;
    if (par < 1 || par > int(bones.size()) || boneHidden(i)) continue;
    const Vec3 h = jointPos(i, 0), pt = jointPos(par, 1);
    if (len3(sub3(h, pt)) < 1e-6) continue;   // connected: nothing to show
    double x1, y1, x2, y2;
    if (!toScreen(h, x1, y1) || !toScreen(pt, x2, y2)) continue;
    const uint32_t dc = rgba(200, 200, 210, active ? 220 : 110);
    cv.lineWith(x1, y1, x2, y2, [&](int x, int y, double) -> uint32_t {
      const double d = std::hypot(x - x1, y - y1);
      return (int(d) / 3) % 2 == 0 ? dc : 0;
    });
  }
  for (int i = 1; i <= int(bones.size()); ++i) {
    if (boneHidden(i)) continue;
    const Vec3 h = jointPos(i, 0), t = jointPos(i, 1);
    double hx, hy, tx, ty;
    if (!toScreen(h, hx, hy) || !toScreen(t, tx, ty)) continue;
    const bool sel = m_selBones.count(i) > 0;
    const bool act = sel && m_activeBone == i;
    // Object Mode: the selected armature is drawn whole, in orange
    const bool armSel = !active && m_selArm && m_objMode;
    uint32_t c = armSel ? rgba(255, 160, 40)
               : act ? rgba(255, 220, 140, alpha) : sel ? rgba(120, 190, 255, alpha)
               : bones[i - 1].hasIK && m_animMode == AnimMode::Pose ? rgba(230, 190, 90, alpha) : rgba(170, 170, 180, alpha);
    const uint32_t fill = (c & 0x00ffffff) | (uint32_t(active ? 90 : 50) << 24);
    const uint32_t outline = rgba(20, 20, 24, alpha);
    const Vec3 dv = sub3(t, h);
    const double L = len3(dv);
    if (L < 1e-9) {
      cv.disc(hx, hy, 3, c);
      continue;
    }
    const Vec3 dir = mul3(dv, 1 / L);
    Vec3 a = cross(dir, Vec3{{0, 1, 0}});
    if (len3(a) < 1e-6) a = cross(dir, Vec3{{1, 0, 0}});
    a = normalize(a);
    const Vec3 b = cross(dir, a);
    auto proj = [&](const Vec3& p, double& x, double& y) { return toScreen(p, x, y); };
    const int shape = boneDisplay;
    if (shape == 1) {
      cv.line(hx, hy, tx, ty, outline, 4);
      cv.line(hx, hy, tx, ty, c, 2);
    }
    else if (shape == 4)
      cv.line(hx, hy, tx, ty, c, 1);
    else if (shape == 3) {
      double ex, ey;
      proj(add3(h, mul3(a, 0.12 * L)), ex, ey);
      const double pr = std::max(2.0, std::hypot(ex - hx, ey - hy));
      if (boneWire) {
        cv.circle(hx, hy, pr, c);
        cv.circle(tx, ty, pr, c);
        cv.line(hx, hy, tx, ty, c, 1);
      }
      else {
        cv.disc(hx, hy, pr, fill);
        cv.disc(tx, ty, pr, fill);
        cv.line(hx, hy, tx, ty, fill, int(std::max(1.0, pr * 2)));
        cv.circle(hx, hy, pr, c);
        cv.circle(tx, ty, pr, c);
      }
    }
    else {
      // octahedral (4 points at 10% of the bone) or a box (b-bone)
      const double r = shape == 2 ? 0.06 * L : 0.1 * L;
      std::vector<Vec3> ring;
      for (int k = 0; k < 4; ++k) {
        const double ang = k * kPi / 2 + (shape == 2 ? kPi / 4 : 0);
        ring.push_back(add3(shape == 2 ? h : add3(h, mul3(dir, 0.1 * L)),
                            add3(mul3(a, std::cos(ang) * r), mul3(b, std::sin(ang) * r))));
      }
      std::vector<double> rx(4), ry(4);
      bool ok = true;
      for (int k = 0; k < 4; ++k) ok = ok && proj(ring[k], rx[k], ry[k]);
      if (!ok) continue;
      if (shape == 2) {
        std::vector<double> qx(4), qy(4);
        for (int k = 0; k < 4; ++k) ok = ok && proj(add3(ring[k], dv), qx[k], qy[k]);
        if (!ok) continue;
        for (int k = 0; k < 4; ++k) {
          const int n = (k + 1) % 4;
          if (!boneWire) cv.fillPolygon({rx[k], rx[n], qx[n], qx[k]}, {ry[k], ry[n], qy[n], qy[k]}, fill);
          cv.line(rx[k], ry[k], rx[n], ry[n], c);
          cv.line(qx[k], qy[k], qx[n], qy[n], c);
          cv.line(rx[k], ry[k], qx[k], qy[k], c);
        }
      }
      else {
        for (int k = 0; k < 4; ++k) {
          const int n = (k + 1) % 4;
          if (!boneWire) {
            cv.fillPolygon({hx, rx[k], rx[n]}, {hy, ry[k], ry[n]}, fill);
            cv.fillPolygon({tx, rx[k], rx[n]}, {ty, ry[k], ry[n]}, fill);
          }
          cv.line(hx, hy, rx[k], ry[k], c);
          cv.line(tx, ty, rx[k], ry[k], c);
          cv.line(rx[k], ry[k], rx[n], ry[n], c);
        }
      }
    }
    // the joints
    if (m_animMode == AnimMode::Bones) {
      for (int w = 0; w < 2; ++w) {
        const double jx = w ? tx : hx, jy = w ? ty : hy;
        if (m_joints.count({i, w}))
          cv.disc(jx, jy, 3.5, rgba(255, 220, 140));
        else
          cv.circle(jx, jy, 3.5, c);
      }
    }
    else if (shape != 4 && shape != 3) {
      if (boneWire) {
        cv.circle(hx, hy, 2.5, c);
        cv.circle(tx, ty, 2.5, c);
      }
      else {
        cv.disc(hx, hy, 2.5, c);
        cv.disc(tx, ty, 2.5, c);
      }
    }
    if (boneNames) {
      std::string n = bones[i - 1].name;
      for (char& ch : n) ch = char(std::toupper((unsigned char)ch));
      cv.text(int((hx + tx) / 2) + 5, int((hy + ty) / 2) - 3, n.c_str(), c);
    }
  }
}

void Editor::drawAnim(Canvas& cv) const
{
  drawBones(cv);
  if (m_animMode == AnimMode::Weight) cv.circle(m_mx, m_my, weightRadius, rgba(255, 255, 255, 160));
  if (timelineShown) {
    if (graphShown) drawGraph(cv);
    if (audioShown) drawAudio(cv);
    drawTimeline(cv);
  }
}

// ===== the Graph Editor =====

bool Editor::graphOwner(bool& bone, int& id) const
{
  const int nb = int(model().anim.bones.size());
  if (m_animMode != AnimMode::Bones && !m_selBones.empty()) {
    bone = true;
    id = m_selBones.count(m_activeBone) && m_activeBone <= nb ? m_activeBone : *m_selBones.begin();
    return id >= 1 && id <= nb;
  }
  if (m_activeObj && m_selObj.count(m_activeObj)) {
    bone = false;
    id = m_activeObj;
    return true;
  }
  return false;
}

const std::vector<AnimKey>* Editor::graphKeys() const
{
  bool bone;
  int id;
  if (!graphOwner(bone, id)) return nullptr;
  const Anim& an = model().anim;
  if (bone) return &an.bones[id - 1].keys;
  const auto it = an.objs.find(id);
  return it != an.objs.end() ? &it->second.keys : nullptr;
}

std::vector<AnimKey>* Editor::graphKeysRef()
{
  bool bone;
  int id;
  if (!graphOwner(bone, id)) return nullptr;
  Anim& an = editModelRef().anim;
  if (bone) return &an.bones[id - 1].keys;
  const auto it = an.objs.find(id);
  return it != an.objs.end() ? &it->second.keys : nullptr;
}

void Editor::graphGeom(int& x0, int& x1, int& y0, int& y1, int& px0, int& px1, int& py0, int& py1) const
{
  x0 = 0;
  x1 = m_w;
  y1 = m_h - kFootH - ui(kTimelineH) - audioH() - 1;
  y0 = y1 - graphH() + 1;
  px0 = x0 + 84 + 8;
  px1 = x1 - 8;
  py0 = y0 + 14;
  py1 = y1 - 8;
}

void Editor::graphRange(const std::vector<AnimKey>& keys, double& lo, double& hi) const
{
  lo = 1e300;
  hi = -1e300;
  const int n = frameCount();
  for (int c = 0; c < 9; ++c) {
    if (!graphChannels[c]) continue;
    for (int f = 1; f <= n; ++f) {
      const double x = channel(keys, c, f);
      lo = std::min(lo, x);
      hi = std::max(hi, x);
    }
    for (const AnimKey& k : keys) {
      lo = std::min(lo, k.v[c]);
      hi = std::max(hi, k.v[c]);
    }
  }
  if (lo > hi) {
    lo = -1;
    hi = 1;
  }
  if (hi - lo < 1e-3) {
    lo -= 1;
    hi += 1;
  }
  const double m = (hi - lo) * 0.08;
  lo -= m;
  hi += m;
}

namespace {
const uint32_t kChannelCols[9] = {rgba(230, 90, 90), rgba(120, 200, 90), rgba(90, 140, 240),
                                  rgba(240, 150, 150), rgba(170, 230, 140), rgba(150, 180, 250),
                                  rgba(200, 120, 60), rgba(100, 170, 70), rgba(70, 110, 200)};
const char* const kChannelShort[9] = {"LOC X", "LOC Y", "LOC Z", "ROT X", "ROT Y", "ROT Z", "SCALE X", "SCALE Y",
                                      "SCALE Z"};
} // namespace

void Editor::drawGraph(Canvas& cv) const
{
  int x0, x1, y0, y1, px0, px1, py0, py1;
  graphGeom(x0, x1, y0, y1, px0, px1, py0, py1);
  const uint32_t text = rgba(225, 225, 232), dim = rgba(130, 130, 140), grid = rgba(255, 255, 255, 22);
  cv.fillRect(x0, y0, x1 - x0, y1 - y0 + 1, rgba(28, 28, 33, 240));
  for (int c = 0; c < 9; ++c) {
    const int y = y0 + 6 + c * 11;
    if (y + 9 > y1) break;
    cv.fillRect(x0 + 6, y, 7, 7, graphChannels[c] ? kChannelCols[c] : rgba(66, 66, 76));
    cv.text(x0 + 18, y + 1, kChannelShort[c], graphChannels[c] ? text : dim);
  }
  bool bone;
  int id;
  const std::vector<AnimKey>* keys = graphKeys();
  if (!graphOwner(bone, id)) {
    cv.text(px0 + 4, y0 + 6, "GRAPH EDITOR: SELECT AN OBJECT OR A BONE", dim);
    return;
  }
  const std::string owner = bone ? model().anim.bones[id - 1].name : objName(id);
  cv.text(px0 + 2, y0 + 4, owner.c_str(), text);
  static const std::vector<AnimKey> kNone;
  const std::vector<AnimKey>& ks = keys ? *keys : kNone;
  double lo, hi;
  graphRange(ks, lo, hi);
  const int n = frameCount();
  auto gx = [&](double f) { return px0 + (f - 1) / std::max(1, n - 1) * (px1 - px0); };
  auto gy = [&](double v) { return py1 - (v - lo) / (hi - lo) * (py1 - py0); };
  if (lo < 0 && hi > 0) cv.fillRect(px0, int(gy(0)), px1 - px0, 1, grid);
  for (int f = 1; f <= n; ++f) cv.fillRect(int(gx(f)), py0, 1, py1 - py0, grid);
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.2f", hi);
  cv.text(px1 - 30, py0, buf, dim);
  std::snprintf(buf, sizeof(buf), "%.2f", lo);
  cv.text(px1 - 30, py1 - 6, buf, dim);
  cv.fillRect(int(gx(m_frame)), y0 + 1, 2, y1 - y0 - 1, rgba(71, 114, 179));
  const bool selHere = m_gsel.bone == bone && m_gsel.owner == id;
  for (int c = 0; c < 9; ++c) {
    if (!graphChannels[c]) continue;
    const int steps = std::max(8, (n - 1) * 4);
    double lx = gx(1), ly = gy(channel(ks, c, 1));
    for (int s = 1; s <= steps; ++s) {
      const double f = 1 + (n - 1) * double(s) / steps;
      const double x = gx(f), y = gy(channel(ks, c, f));
      cv.line(lx, ly, x, y, kChannelCols[c]);
      lx = x;
      ly = y;
    }
    for (const AnimKey& k : ks) {
      const int x = int(std::lround(gx(k.f))), y = int(std::lround(gy(k.v[c])));
      const bool sel = selHere && m_gsel.frame == k.f && m_gsel.channel == c;
      cv.fillRect(x - 3, y - 3, 7, 7, rgba(20, 20, 24));
      cv.fillRect(x - 2, y - 2, 5, 5, sel ? rgba(255, 255, 255) : rgba(240, 200, 60));
    }
  }
  if (selHere && m_gsel.channel >= 0) {
    for (const AnimKey& k : ks)
      if (k.f == m_gsel.frame) {
        std::snprintf(buf, sizeof(buf), "FRAME %d  %s %.3f  %s  T: INTERPOLATION", k.f, kChannelShort[m_gsel.channel],
                      k.v[m_gsel.channel], kInterps[std::max(0, std::min(2, k.ip))]);
        cv.text(px0 + 90, y0 + 4, buf, text);
      }
  }
}

bool Editor::graphDown(const MouseEvent& ev)
{
  int x0, x1, y0, y1, px0, px1, py0, py1;
  graphGeom(x0, x1, y0, y1, px0, px1, py0, py1);
  // the channel list: a click shows only that channel (again: all), Shift adds or removes it
  if (ev.x < x0 + 84) {
    const int c = int(std::floor((ev.y - y0 - 6) / 11.0));
    if (c >= 0 && c < 9) {
      if (ev.mods.shift)
        graphChannels[c] = !graphChannels[c];
      else {
        bool only = true;
        for (int k = 0; k < 9; ++k)
          if (graphChannels[k] != (k == c)) only = false;
        for (int k = 0; k < 9; ++k) graphChannels[k] = only || k == c;
      }
      m_dirty = true;
    }
    return true;
  }
  bool bone;
  int id;
  if (!graphOwner(bone, id)) return true;
  const std::vector<AnimKey>* keys = graphKeys();
  const int n = frameCount();
  int best = -1, bestC = -1;
  double bd = 49;
  double lo = 0, hi = 1;
  if (keys) {
    graphRange(*keys, lo, hi);
    for (int c = 0; c < 9; ++c) {
      if (!graphChannels[c]) continue;
      for (const AnimKey& k : *keys) {
        const double kx = px0 + (k.f - 1) / double(std::max(1, n - 1)) * (px1 - px0);
        const double ky = py1 - (k.v[c] - lo) / (hi - lo) * (py1 - py0);
        const double d = (kx - ev.x) * (kx - ev.x) + (ky - ev.y) * (ky - ev.y);
        if (d <= bd) {
          bd = d;
          best = k.f;
          bestC = c;
        }
      }
    }
  }
  AnimDrag d;
  d.on = true;
  d.x0 = d.x1 = ev.x;
  d.y0 = d.y1 = ev.y;
  if (best > 0) {
    m_gsel = GraphKey{bone, id, best, bestC};
    d.kind = 7;
    d.gChannel = bestC;
    d.gFrame0 = best;
    for (const AnimKey& k : *keys)
      if (k.f == best) d.gVal0 = k.v[bestC];
    d.gLo = lo;
    d.gHi = hi;
    d.keysBefore = *keys;
    m_ad = d;
  }
  else {
    m_gsel = GraphKey();
    d.kind = 8;
    m_ad = d;
    const double t = (ev.x - px0) / std::max(1, px1 - px0);
    goFrame(int(std::floor(t * std::max(1, n - 1) + 1.5)));
  }
  m_dirty = true;
  return true;
}

// ===== the Anim tab of the sidebar =====

void Editor::animSideRows(std::vector<SideItem>& rows, const std::string& part) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() ? id : "an." + id;
    it.label = label;
    it.value = value;
    it.on = on;
    rows.push_back(it);
  };
  const Mesh& r = model();
  const Anim& an = r.anim;
  const int modeIdx = m_animMode == AnimMode::Pose ? 2 : m_animMode == AnimMode::Bones ? 3
                    : m_animMode == AnimMode::Weight ? 4 : m_objMode ? 0 : 1;
  if (part == "anim") {
  add(SideItem::Head, "", "Animation");
  add(SideItem::Choice, "mode", "Mode", kModeNames[modeIdx]);
  add(SideItem::Number, "frame", "Frame", std::to_string(m_frame) + " / " + std::to_string(frameCount()));
  add(SideItem::Choice, "fps", "Frame Rate", std::to_string(fps) + " fps");
  add(SideItem::Button, "key", "Insert Keyframe (I)");
  add(SideItem::Button, "unkey", "Delete Keyframe (Alt+I)");
  add(SideItem::Choice, "interp", "Interpolation", "Set...");
  add(SideItem::Toggle, "autoKey", "Auto Keying", "", autoKey);
  add(SideItem::Toggle, "play", "Play (Space)", "", playing);
  add(SideItem::Toggle, "timeline", "Timeline", "", timelineShown);
  add(SideItem::Toggle, "graph", "Graph Editor", "", graphShown);
  add(SideItem::Button, "linkCels", "Link Repeated Textures");

  add(SideItem::Head, "", "Track");
  const int nAct = std::max(1, int(an.actions.size()));
  const std::string tname = an.actions.empty() ? "Action" : an.actions[std::max(1, std::min(nAct, an.act)) - 1].name;
  add(SideItem::Choice, "track", "Track", tname);
  add(SideItem::Text, "trackName", "Name", tname);
  add(SideItem::Number, "trackLen", "Length", std::to_string(an.actions.empty() ? 0 : an.actions[an.act - 1].len));
  add(SideItem::Toggle, "fake", "Fake User", "", !an.actions.empty() && an.actions[an.act - 1].fake);
  add(SideItem::Button, "newTrack", "New Track");
  add(SideItem::Button, "copyTrack", "Duplicate Track");
  add(SideItem::Button, "delTrack", "Delete Track");

  add(SideItem::Head, "", "Object");
  add(SideItem::Button, "parent", "Parent to Active (Ctrl+P)");
  add(SideItem::Button, "clearParent", "Clear Parent (Alt+P)");
  if (m_activeObj)
    add(SideItem::Toggle, "visible", "Visible at this frame", "", objVisible(r, m_activeObj, m_frame, &m_ov));
  }

  if (part == "rig") {
  // the brush: sliders (drag along the bar; the circle in the view shows the size), at the
  // top while painting weights, else at the end
  auto weightRows = [&] {
    add(SideItem::Head, "", "Weight Paint");
    add(SideItem::Slider, "wValue", "Weight", fmtNum(weightValue, 2));
    rows.back().lo = 0, rows.back().hi = 1, rows.back().val = weightValue;
    add(SideItem::Slider, "wRadius", "Radius", fmtNum(weightRadius, 0) + " px");
    rows.back().lo = kBrushMin, rows.back().hi = kBrushMax, rows.back().val = weightRadius;
  };
  if (m_animMode == AnimMode::Weight) weightRows();
  add(SideItem::Head, "", "Armature");
  auto tip = [&](const std::string& t) { rows.back().tip = t; };
  add(SideItem::Choice, "boneDisplay", "Display As", kBoneDisplays[std::max(0, std::min(4, boneDisplay))]);
  tip("Display As\nHow the bones are drawn: Octahedral, Stick, B-Bone,\nEnvelope or Wire.");
  add(SideItem::Toggle, "boneNames", "Names", "", boneNames);
  tip("Names\nShows each bone's name next to it.");
  add(SideItem::Toggle, "boneWire", "Wireframe", "", boneWire);
  tip("Wireframe\nDraws the bones as outlines only.");
  add(SideItem::Toggle, "autoIK", "Auto IK", "", autoIK);
  tip("Auto IK  (on by default)\nIn Pose Mode, G on a bone moves its chain:\nthe parent bones bend to follow it.");
  if (autoIK) {
    add(SideItem::Number, "autoIKLen", "Chain Length", autoIKLen ? std::to_string(autoIKLen) : "Connected");
    tip("Chain Length\nHow many parent bones Auto IK bends\n(Connected: up to the first loose bone).");
    add(SideItem::Choice, "autoIKPlane", "Plane", kPlanes[std::max(0, std::min(3, autoIKPlane))]);
    tip("Plane\nKeeps the IK chain on one plane (2D),\nor free in 3D.");
  }
  add(SideItem::Button, "addArmature", "Add Armature");
  tip("Add Armature  (Shift+A > Armature)\nA new armature: one bone at the 3D cursor.");
  add(SideItem::Button, "addBone", "Add Bone");
  tip("Add Bone  (Shift+A > Bone)\nA bone connected to the tail of the active bone\n(at the 3D cursor when there is none).");
  add(SideItem::Button, "parentMenu", "Parent...");
  tip("Parent  (Ctrl+P)\nMakes the selected bones children of the active bone:\nConnected or Keep Offset.");
  add(SideItem::Button, "selBones", "Select All Bones");
  tip("Select All Bones  (L)\nSelects every bone of the armature, and only the bones\n(in Pose Mode and Bone Edit; not the hidden ones).");
  add(SideItem::Button, "delBones", "Delete Bones");
  tip("Delete Bones  (X)\nDeletes the selected bones; their children\ngo to the deleted bone's parent.");
  add(SideItem::Button, "autoWeights", "Automatic Weights");
  tip("Automatic Weights\nGives the selected meshes weights from their\ndistance to each bone, so the bones move them.");
  add(SideItem::Button, "clearWeights", "Clear Weights");
  tip("Clear Weights\nRemoves the bone weights of the selected meshes.");

  const int nb = int(an.bones.size());
  if (m_activeBone >= 1 && m_activeBone <= nb) {
    const Bone& b = an.bones[m_activeBone - 1];
    add(SideItem::Head, "", "Bone");
    add(SideItem::Text, "boneName", "Name", b.name);
    add(SideItem::Toggle, "deform", "Deform", "", b.deform);
    add(SideItem::Toggle, "connect", "Connected", "", b.connect);
    add(SideItem::Choice, "ikTarget", "IK Target", b.hasIK ? an.bones[b.ik.target - 1].name : "None");
    if (b.hasIK) {
      add(SideItem::Number, "ikChain", "Chain Length", std::to_string(b.ik.chain));
      add(SideItem::Choice, "ikPole", "Pole", b.ik.pole ? an.bones[b.ik.pole - 1].name : "None");
      add(SideItem::Number, "ikPoleAngle", "Pole Angle", fmtNum(b.ik.poleAngle, 1));
      add(SideItem::Number, "ikInf", "Influence", fmtNum(b.ik.inf, 2));
      add(SideItem::Number, "ikStretch", "Stretch", fmtNum(b.ik.stretch, 2));
      add(SideItem::Number, "ikIter", "Iterations", fmtNum(b.ik.iter, 0));
      add(SideItem::Choice, "ikPlane", "Plane", kPlanes[std::max(0, std::min(3, b.ik.plane))]);
    }
    const char* ax[] = {"X", "Y", "Z"};
    for (int k = 0; k < 3; ++k) {
      add(SideItem::Toggle, std::string("limLock") + char('0' + k), std::string("Lock Rotation ") + ax[k], "", b.lim[k].lock);
      add(SideItem::Toggle, std::string("limOn") + char('0' + k), std::string("Limit Rotation ") + ax[k], "", b.lim[k].on);
      if (b.lim[k].on) {
        add(SideItem::Number, std::string("limLo") + char('0' + k), "Min", fmtNum(b.lim[k].lo, 1));
        add(SideItem::Number, std::string("limHi") + char('0' + k), "Max", fmtNum(b.lim[k].hi, 1));
      }
    }
  }

  if (m_animMode != AnimMode::Weight) weightRows();
  }
  if (part != "face") return;

  // PS1 / N64 style expressions: the eyes or the mouth are a few faces whose UVs jump
  // to another drawing (cell) of a grid in the texture, frame by frame
  add(SideItem::Head, "", "Expressions (PS1/N64)");
  if (an.slots.empty()) {
    add(SideItem::Info, "", "1. Edit Mode: select");
    add(SideItem::Info, "", "   the eye/mouth faces");
    add(SideItem::Info, "", "2. New Expression:");
    add(SideItem::Info, "", "   4 copies of them");
    add(SideItem::Info, "", "3. Click a cell, then");
    add(SideItem::Info, "", "   paint its change");
    add(SideItem::Button, "newExpr", "New Expression");
  }
  else {
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    const ExprSlot& sl = an.slots[s - 1];
    const int cur = slotCell(r, s, m_frame, &m_ov);
    const int n = int(sl.cells.size());
    add(SideItem::Choice, "expr", "Expression", sl.name);
    add(SideItem::Info, "", "Shown", "cell " + std::to_string(cur) + " / " + std::to_string(n));
    // the picker: a thumbnail of each cell, kCellsPerRow a row
    for (int first = 1; first <= n; first += kCellsPerRow) {
      add(SideItem::Cells, "cells", "");
      rows.back().index = first;
      rows.back().count = std::min(kCellsPerRow, n - first + 1);
      rows.back().current = cur;
    }
    add(SideItem::Button, "prevCell", "< Previous Cell");
    add(SideItem::Button, "nextCell", "Next Cell >");
    add(SideItem::Button, "copyNext", "Copy to Next Cell");
    add(SideItem::Head, "", "Cell Grid");
    add(SideItem::Number, "cellCount", "Cells", std::to_string(n));
    add(SideItem::Number, "cellCols", "Columns", std::to_string(slotColumns(sl)));
    add(SideItem::Number, "cellW", "Width", fmtNum(sl.w, 0) + " px");
    add(SideItem::Number, "cellH", "Height", fmtNum(sl.h, 0) + " px");
    add(SideItem::Button, "selExpr", "Select Its Faces");
    add(SideItem::Button, "newExpr", "New Expression");
    add(SideItem::Button, "delExpr", "Delete Expression");
  }
  add(SideItem::Head, "", "Visibility");
  add(SideItem::Button, "hideKey", "Hide from This Frame");
  add(SideItem::Button, "showKey", "Show from This Frame");
  add(SideItem::Button, "rigid", "Parent to Bone, Rigid");
}

double Editor::animSideValue(const std::string& id, int) const
{
  const Anim& an = model().anim;
  const int nb = int(an.bones.size());
  const Bone* b = m_activeBone >= 1 && m_activeBone <= nb ? &an.bones[m_activeBone - 1] : nullptr;
  if (id == "frame") return m_frame;
  if (id == "fps") return fps;
  if (id == "trackLen") return an.actions.empty() ? 0 : an.actions[an.act - 1].len;
  if (id == "wValue") return weightValue;
  if (id == "autoIKLen") return autoIKLen;
  if (id == "wRadius") return weightRadius;
  if (id == "cell" && !an.slots.empty()) return slotCell(model(), std::max(1, std::min(int(an.slots.size()), activeSlot)), m_frame, &m_ov);
  if (!an.slots.empty() && (id == "cellCount" || id == "cellCols" || id == "cellW" || id == "cellH")) {
    const ExprSlot& sl = an.slots[std::max(1, std::min(int(an.slots.size()), activeSlot)) - 1];
    if (id == "cellCount") return double(sl.cells.size());
    if (id == "cellCols") return slotColumns(sl);
    return id == "cellW" ? sl.w : sl.h;
  }
  if (!b) return 0;
  if (id == "ikChain") return b->ik.chain;
  if (id == "ikPoleAngle") return b->ik.poleAngle;
  if (id == "ikInf") return b->ik.inf;
  if (id == "ikStretch") return b->ik.stretch;
  if (id == "ikIter") return b->ik.iter;
  if (id.size() == 6 && (id.rfind("limLo", 0) == 0 || id.rfind("limHi", 0) == 0)) {
    const int k = id[5] - '0';
    if (k >= 0 && k < 3) return id[3] == 'L' ? b->lim[k].lo : b->lim[k].hi;
  }
  return 0;
}

void Editor::animSideSet(const std::string& id, int, double v)
{
  if (!(v == v)) return;
  Mesh& m = editModelRef();
  Anim& an = m.anim;
  const int nb = int(an.bones.size());
  Bone* b = m_activeBone >= 1 && m_activeBone <= nb ? &an.bones[m_activeBone - 1] : nullptr;
  std::string label;
  std::pair<int, int> added{0, 0};   // the expression's cells before and after
  if (id == "frame") {
    goFrame(int(std::lround(v)));
    return;
  }

  if (id == "wValue") {
    weightValue = std::max(0.0, std::min(1.0, std::round(v * 100) / 100));
    return;
  }
  if (id == "autoIKLen") {
    autoIKLen = std::max(0, std::min(64, int(std::lround(v))));
    return;
  }
  if (id == "wRadius") {
    weightRadius = std::max(kBrushMin, std::min(kBrushMax, std::round(v)));
    return;
  }
  if (id == "trackLen") {
    actions(m)[an.act - 1].len = std::max(0, int(std::lround(v)));
    label = "Track Length";
  }
  else if (id == "cell" && !an.slots.empty()) {
    pickCell(int(std::lround(v)));
    return;
  }
  else if (!an.slots.empty() && (id == "cellCount" || id == "cellCols" || id == "cellW" || id == "cellH")) {
    ExprSlot& sl = an.slots[std::max(1, std::min(int(an.slots.size()), activeSlot)) - 1];
    int count = int(sl.cells.size()), cols = slotColumns(sl);
    added.first = count;
    const int k = int(std::lround(v));
    if (id == "cellCount") count = std::max(1, std::min(256, k));
    else if (id == "cellCols") cols = std::max(1, std::min(64, k));
    else if (id == "cellW") sl.w = std::max(1.0, std::min(4096.0, std::round(v)));
    else sl.h = std::max(1.0, std::min(4096.0, std::round(v)));
    layoutCells(sl, count, cols);
    added.second = id == "cellCount" ? count : 0;
    label = "Expression Cells";
  }
  else if (b) {
    if (id == "ikChain") b->ik.chain = std::max(0, int(std::lround(v)));
    else if (id == "ikPoleAngle") b->ik.poleAngle = clean5(v);
    else if (id == "ikInf") b->ik.inf = std::max(0.0, std::min(1.0, clean5(v)));
    else if (id == "ikStretch") b->ik.stretch = std::max(0.0, std::min(1.0, clean5(v)));
    else if (id == "ikIter") b->ik.iter = std::max(1.0, std::min(500.0, std::round(v)));
    else if (id.size() == 6 && (id.rfind("limLo", 0) == 0 || id.rfind("limHi", 0) == 0)) {
      const int k = id[5] - '0';
      if (k < 0 || k > 2) return;
      (id[3] == 'L' ? b->lim[k].lo : b->lim[k].hi) = std::max(-180.0, std::min(180.0, clean5(v)));
    }
    else
      return;
    label = id.rfind("lim", 0) == 0 ? "Rotation Limit" : "IK";
  }
  else
    return;
  if (m_sideEditing) {
    m_sideLabel = label;
    repose();
    m_dirty = true;
  }
  else
    animChanged(label);
  // more cells: the new ones start as a copy of the first drawing (the empty ones only)
  if (added.second > added.first) {
    std::vector<int> fresh;
    for (int c = added.first + 1; c <= added.second; ++c) fresh.push_back(c);
    copyCellDrawing(std::max(1, std::min(int(model().anim.slots.size()), activeSlot)), 1, fresh, true);
  }
}

std::string Editor::animSideText(const std::string& id) const
{
  const Anim& an = model().anim;
  if (id == "boneName" && m_activeBone >= 1 && m_activeBone <= int(an.bones.size())) return an.bones[m_activeBone - 1].name;
  if (id == "trackName") return an.actions.empty() ? "Action" : an.actions[an.act - 1].name;
  return "";
}

void Editor::animSideSetText(const std::string& id, const std::string& text)
{
  std::string s = text;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  if (s.empty()) return;
  Mesh& m = editModelRef();
  Anim& an = m.anim;
  if (id == "boneName" && m_activeBone >= 1 && m_activeBone <= int(an.bones.size())) {
    std::set<std::string> used;
    for (int i = 1; i <= int(an.bones.size()); ++i)
      if (i != m_activeBone) used.insert(an.bones[i - 1].name);
    std::string nm = s;
    for (int k = 1; used.count(nm) && k < 1000; ++k) {
      char buf[16];
      std::snprintf(buf, sizeof(buf), ".%03d", k);
      nm = s + buf;
    }
    an.bones[m_activeBone - 1].name = nm;
    animChanged("Rename Bone");
  }
  else if (id == "trackName") {
    actions(m)[an.act - 1].name = s;
    animChanged("Rename Track");
  }
}

std::vector<MenuEntry> Editor::animMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, bool checked = false) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  auto item = [&](const std::string& id, const std::string& text, const std::string& key, bool enabled = true) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.shortcut = key;
    e.enabled = enabled;
    list.push_back(e);
  };
  auto sep = [&] { list.push_back(MenuEntry()); };
  const Anim& an = model().anim;
  const int nb = int(an.bones.size());
  const Bone* b = m_activeBone >= 1 && m_activeBone <= nb ? &an.bones[m_activeBone - 1] : nullptr;
  const bool bones = m_animMode == AnimMode::Bones;
  if (menu == "tlkeys") {
    // the timeline's keys (right click)
    const bool sel = !m_keySel.empty();
    item("tlk:copy", sel ? "Copy Keyframes" : "Copy Keyframes of This Frame", "Ctrl+C", !keyFramesShown().empty());
    item("tlk:paste", "Paste Keyframes Here", "Ctrl+V", hasCopiedKeys());
    item("tlk:delete", sel ? "Delete Keyframes" : "Delete Keyframes of This Frame", "Delete");
    sep();
    item("tlk:all", "Select All Keyframes", "Ctrl+A");
    item("tlk:none", "Deselect Keyframes", "", sel);
    return list;
  }
  if (menu == "parent") {
    // Ctrl+P: as in Blender, the parent is the active (last selected) item
    if (bones) {
      item("par:connected", "Connected", "", m_selBones.size() >= 2 && b);
      item("par:offset", "Keep Offset", "", m_selBones.size() >= 2 && b);
      return list;
    }
    item("par:object", "Object", "", (m_selObj.size() >= 2 && m_activeObj) || (m_selArm && !m_selObj.empty()));
    item("par:bone", "Bone" + std::string(b ? " (" + b->name + ")" : ""), "", b && !m_selObj.empty());
    sep();
    item("par:autoweights", "Armature Deform: With Automatic Weights", "", nb > 0);
    item("par:empty", "Armature Deform: With Empty Groups", "", nb > 0 && !m_selObj.empty());
    if (m_animMode == AnimMode::Pose && m_selBones.size() >= 2 && b) {
      sep();
      item("par:offset", "Bones: Keep Offset", "");
      item("par:connected", "Bones: Connected", "");
    }
    return list;
  }
  if (menu == "clearparent") {
    item("par:clear", "Clear Parent", "Alt+P");
    if (bones || m_selBones.size()) item("par:disconnect", "Disconnect Bone", "", !m_selBones.empty());
    return list;
  }
  if (menu == "pose") {
    const bool sel = !owners().empty();
    item("anim:g", "Move", "G", sel);
    item("anim:r", "Rotate", "R", sel);
    item("anim:s", "Scale", "S", sel);
    sep();
    item("anim:clearloc", "Clear Location", "Alt+G", sel);
    item("anim:clearrot", "Clear Rotation", "Alt+R", sel);
    item("anim:clearscale", "Clear Scale", "Alt+S", sel);
    sep();
    item("side:an.key", "Insert Keyframe", "I", sel);
    item("side:an.unkey", "Delete Keyframe", "Alt+I", sel);
    sep();
    item("side:an.parentMenu", "Parent...", "Ctrl+P");
    item("par:clear", "Clear Parent", "Alt+P");
    sep();
    item("anim:selectall", "Select All", "A");
    item("side:an.selBones", "Select All Bones", "L", !model().anim.bones.empty());
    item("anim:deselect", "Select None", "Alt+A");
    return list;
  }
  if (menu == "armature") {
    const bool sel = !m_joints.empty();
    item("add:bone", "Add Bone (on the active bone)", "");
    item("add:armature", "Add Armature (at the 3D cursor)", "");
    item("anim:e", "Extrude", "E", sel);
    sep();
    item("anim:g", "Move", "G", sel);
    item("anim:r", "Rotate", "R", sel);
    item("anim:s", "Scale", "S", sel);
    sep();
    item("side:an.parentMenu", "Parent...", "Ctrl+P");
    item("par:clear", "Clear Parent", "Alt+P", !m_selBones.empty());
    item("par:disconnect", "Disconnect Bone", "", !m_selBones.empty());
    sep();
    item("side:an.delBones", "Delete", "X", !m_selBones.empty());
    item("anim:selectall", "Select All", "A");
    item("side:an.selBones", "Select All Bones", "L", !model().anim.bones.empty());
    item("anim:deselect", "Select None", "Alt+A");
    return list;
  }
  if (menu == "fps") {
    for (int f : {6, 8, 10, 12, 15, 24, 25, 30, 60})
      add("fps:" + std::to_string(f), std::to_string(f) + " fps", fps == f);
    list.push_back(MenuEntry());
    item("ask:fps", "Custom...", "");
    return list;
  }
  if (menu == "mode") {
    const int cur = m_animMode == AnimMode::Pose ? 2 : m_animMode == AnimMode::Bones ? 3
                  : m_animMode == AnimMode::Weight ? 4 : m_objMode ? 0 : 1;
    for (int i = 0; i < 5; ++i) add(std::string("anset:mode=") + kModeIds[i], kModeNames[i], cur == i);
  }
  else if (menu == "track") {
    for (int j = 1; j <= std::max(1, int(an.actions.size())); ++j)
      add("anset:track=" + std::to_string(j), an.actions.empty() ? "Action" : an.actions[j - 1].name, j == an.act);
  }
  else if (menu == "boneDisplay") {
    for (int i = 0; i < 5; ++i) add("anset:boneDisplay=" + std::to_string(i), kBoneDisplays[i], boneDisplay == i);
  }
  else if (menu == "interp") {
    for (int i = 0; i < 3; ++i) add("anset:interp=" + std::to_string(i), kInterps[i]);
  }
  else if (menu == "ikTarget" && b) {
    add("anset:ikTarget=0", "None", !b->hasIK);
    for (int i = 1; i <= nb; ++i)
      if (i != m_activeBone) add("anset:ikTarget=" + std::to_string(i), an.bones[i - 1].name, b->hasIK && b->ik.target == i);
  }
  else if (menu == "ikPole" && b) {
    add("anset:ikPole=0", "None", !b->ik.pole);
    for (int i = 1; i <= nb; ++i)
      if (i != m_activeBone) add("anset:ikPole=" + std::to_string(i), an.bones[i - 1].name, b->ik.pole == i);
  }
  else if (menu == "autoIKPlane") {
    for (int i = 0; i < 4; ++i) add("anset:autoIKPlane=" + std::to_string(i), kPlanes[i], autoIKPlane == i);
  }
  else if (menu == "ikPlane" && b) {
    for (int i = 0; i < 4; ++i) add("anset:ikPlane=" + std::to_string(i), kPlanes[i], b->ik.plane == i);
  }
  else if (menu == "expr") {
    for (int i = 1; i <= int(an.slots.size()); ++i)
      add("anset:expr=" + std::to_string(i), an.slots[i - 1].name, activeSlot == i);
  }
  return list;
}

bool Editor::animAction(const std::string& id)
{
  if (id.rfind("tlk:", 0) == 0) {
    if (id == "tlk:copy") copyKeys();
    else if (id == "tlk:paste") pasteKeys();
    else if (id == "tlk:delete") deleteSelectedKeys();
    else if (id == "tlk:all") {
      const std::vector<int> all = keyFramesShown();
      m_keySel = std::set<int>(all.begin(), all.end());
      say(std::to_string(m_keySel.size()) + " keyframe frame(s) selected");
    }
    else if (id == "tlk:none") m_keySel.clear();
    m_dirty = true;
    return true;
  }
  Mesh& m = editModelRef();
  Anim& an = m.anim;
  const int nb = int(an.bones.size());
  Bone* b = m_activeBone >= 1 && m_activeBone <= nb ? &an.bones[m_activeBone - 1] : nullptr;
  if (id.rfind("anset:", 0) == 0) {
    const std::string kv = id.substr(6);
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) return false;
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    const int n = std::atoi(v.c_str());
    if (k == "mode") {
      if (v == "object" || v == "edit") {
        setAnimMode(AnimMode::None);
        setObjectMode(v == "object");
      }
      else setAnimMode(v == "pose" ? AnimMode::Pose : v == "bones" ? AnimMode::Bones : AnimMode::Weight);
    }
    else if (k == "track") {
      if (setAction(m, n)) {
        m_ov = AnimOverrides();
        say("Track: " + an.actions[n - 1].name);
        animChanged("Set Track");
      }
    }
    else if (k == "boneDisplay") boneDisplay = std::max(0, std::min(4, n));
    else if (k == "interp") {
      int changedN = 0;
      for (const auto& o : owners()) {
        AnimKey* key = nullptr;
        if (o.first) key = keyAt(an.bones[o.second - 1].keys, m_frame);
        else if (an.objs.count(o.second)) key = keyAt(an.objs[o.second].keys, m_frame);
        if (key) {
          key->ip = std::max(0, std::min(2, n));
          ++changedN;
        }
      }
      say(changedN ? std::string("Interpolation: ") + kInterps[std::max(0, std::min(2, n))] : "No keyframe at this frame");
      if (changedN) animChanged("Interpolation");
    }
    else if (k == "ikTarget" && b) {
      if (n <= 0 || n > nb || n == m_activeBone) {
        b->hasIK = false;
        b->ik = BoneIK();
      }
      else {
        b->hasIK = true;
        b->ik.target = n;
      }
      animChanged("IK Target");
    }
    else if (k == "ikPole" && b) {
      b->ik.pole = n >= 1 && n <= nb && n != m_activeBone ? n : 0;
      animChanged("IK Pole");
    }
    else if (k == "ikPlane" && b) {
      b->ik.plane = std::max(0, std::min(3, n));
      animChanged("IK Plane");
    }
    else if (k == "expr") activeSlot = std::max(1, n);
    else if (k == "autoIKPlane") autoIKPlane = std::max(0, std::min(3, n));
    else return false;
    m_dirty = true;
    return true;
  }
  if (id.rfind("par:", 0) == 0) {
    const std::string p = id.substr(4);
    if (p == "object") parentObjects(false);
    else if (p == "bone") parentRigid();
    else if (p == "autoweights") parentObjectsToArmature(true);
    else if (p == "empty") parentObjectsToArmature(false);
    else if (p == "offset") parentBonesTo(false);
    else if (p == "connected") parentBonesTo(true);
    else if (p == "clear") {
      // the selected objects and bones lose their parent
      if (!m_selObj.empty() && m_animMode != AnimMode::Bones) parentObjects(true);
      if (!m_selBones.empty()) parentBones(true);
    }
    else if (p == "disconnect") {
      int n = 0;
      for (int sb : m_selBones)
        if (sb >= 1 && sb <= nb && an.bones[sb - 1].connect) {
          an.bones[sb - 1].connect = false;
          ++n;
        }
      say(std::to_string(n) + " bone(s) disconnected");
      if (n) animChanged("Disconnect Bone");
    }
    else return false;
    m_dirty = true;
    return true;
  }
  if (id.rfind("anim:", 0) == 0) {
    const std::string a = id.substr(5);
    const bool jointsMode = m_animMode == AnimMode::Bones;
    if (a == "g" || a == "r" || a == "s") {
      const int op = a == "g" ? 0 : a == "r" ? 1 : 2;
      if (jointsMode) startJointMove(false, op);
      else startPose(op);
    }
    else if (a == "e") startJointMove(true);
    else if (a == "clearloc") clearPose(0);
    else if (a == "clearrot") clearPose(1);
    else if (a == "clearscale") clearPose(2);
    else if (a == "selectall" || a == "deselect") {
      KeyEvent k;
      k.key = "a";
      k.mods.alt = a == "deselect";
      animKeyDown(k);
    }
    else return false;
    m_dirty = true;
    return true;
  }
  if (id == "key") insertKeys();
  else if (id == "unkey") deleteKeys();
  else if (id == "parentMenu") pendingMenu = "parent";
  else if (id == "linkCels") {
    // the frames whose texture repeats the one before share its cels (Link Cels)
    if (!onFrameCommand || !onFrameCommand("link")) say("Link Textures: no repeated or empty texture frames");
  }
  else if (id == "autoKey") autoKey = !autoKey;
  else if (id == "play") togglePlay();
  else if (id == "timeline") timelineShown = !timelineShown;
  else if (id == "graph") {
    graphShown = !graphShown;
    if (graphShown) timelineShown = true;
  }
  else if (id == "newTrack" || id == "copyTrack") {
    const int j = newAction(m, id == "newTrack" ? "Action" : an.actions.empty() ? "Action" : an.actions[an.act - 1].name,
                            id == "copyTrack");
    m_ov = AnimOverrides();
    say("New track: " + an.actions[j - 1].name);
    animChanged("New Track");
  }
  else if (id == "delTrack") {
    if (deleteAction(m, an.act)) {
      m_ov = AnimOverrides();
      animChanged("Delete Track");
    }
    else
      say("The last track is kept");
  }
  else if (id == "fake") {
    Action& a = actions(m)[an.act - 1];
    a.fake = !a.fake;
    animChanged("Fake User");
  }
  else if (id == "parent") parentObjects(false);
  else if (id == "clearParent") parentObjects(true);
  else if (id == "visible") {
    if (!m_activeObj) return false;
    if (m_animMode != AnimMode::Pose) {
      say(kPoseOnlyKeys);
      return true;
    }
    const bool vis = objVisible(m, m_activeObj, m_frame, &m_ov);
    if (an.vis[m_activeObj].empty() && m_frame > 1) setStep(an.vis[m_activeObj], 1, 1);
    setStep(an.vis[m_activeObj], m_frame, vis ? 0 : 1);
    m_ov.vis.erase(m_activeObj);
    say(vis ? "Hidden from this frame" : "Shown from this frame");
    animChanged("Visibility Key");
  }
  else if (id == "boneNames") boneNames = !boneNames;
  else if (id == "autoIK") {
    autoIK = !autoIK;
    say(autoIK ? "Auto IK: G on a bone moves its chain" : "Auto IK off");
  }
  else if (id == "boneWire") boneWire = !boneWire;
  else if (id == "addBone" || id == "addArmature") {
    if (m_animMode != AnimMode::Bones) setAnimMode(AnimMode::Bones);
    if (m_animMode == AnimMode::Bones) id == "addArmature" ? addBoneAtCursor() : addBoneToActive();
  }
  else if (id == "delBones") deleteSelectedBones();
  else if (id == "selBones") selectAllBones();
  else if (id == "autoWeights") autoWeightsOfSelection();
  else if (id == "rigid") parentRigid();
  else if (id == "hideKey" || id == "showKey") keyVisibility(id == "showKey");
  else if (id == "clearWeights") clearWeightsOfSelection();
  else if (id == "deform" && b) {
    b->deform = !b->deform;
    animChanged("Deform");
  }
  else if (id == "connect" && b) {
    b->connect = !b->connect && b->parent;
    if (b->connect) b->head = an.bones[b->parent - 1].tail;
    animChanged("Connect");
  }
  else if (id.size() == 8 && id.rfind("limLock", 0) == 0 && b) {
    const int k = id[7] - '0';
    if (k < 0 || k > 2) return false;
    b->lim[k].lock = !b->lim[k].lock;
    animChanged("Rotation Limit");
  }
  else if (id.size() == 6 && id.rfind("limOn", 0) == 0 && b) {
    const int k = id[5] - '0';
    if (k < 0 || k > 2) return false;
    b->lim[k].on = !b->lim[k].on;
    animChanged("Rotation Limit");
  }
  else if (id == "newExpr") {
    std::set<int> faces = m_objMode ? std::set<int>() : targetFaces();
    if (faces.empty()) {
      say("New Expression: select the faces of the eyes or the mouth in Edit Mode");
      return true;
    }
    activeSlot = addSlot(m, faces);
    ExprSlot& sl = m.anim.slots[activeSlot - 1];
    layoutCells(sl, 4, 4);   // a row of 4 drawings to start with
    const std::string name = sl.name;
    animChanged("New Expression");
    // each new cell starts as a copy of the drawing, to be changed (the empty ones only)
    std::vector<int> rest = {2, 3, 4};
    const int copied = copyCellDrawing(activeSlot, 1, rest, true);
    say(name + ": 4 cells" + (copied ? std::string(", copies of the drawing") : std::string()) +
        ". Click one and paint the change");
  }
  else if (id == "copyNext") {
    if (an.slots.empty()) return true;
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    const int n = int(an.slots[s - 1].cells.size());
    const int c = slotCell(model(), s, m_frame, &m_ov);
    if (n < 2) {
      say("Copy to Next Cell: the expression has one cell (set Cells)");
      return true;
    }
    const int next = c % n + 1;
    if (!copyCellDrawing(s, c, {next}, false)) {
      say("Copy to Next Cell: cell " + std::to_string(c) + " has no drawing to copy");
      return true;
    }
    pickCell(next);
    say("Cell " + std::to_string(c) + " copied to cell " + std::to_string(next) + ", shown from frame " +
        std::to_string(m_frame) + ": paint the change");
    return true;
  }
  else if (id == "prevCell" || id == "nextCell") {
    if (an.slots.empty()) return true;
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    const int n = int(an.slots[s - 1].cells.size());
    const int c = slotCell(model(), s, m_frame, &m_ov);
    pickCell(id == "nextCell" ? c % n + 1 : (c + n - 2) % n + 1);
    return true;
  }
  else if (id.rfind("pickCell:", 0) == 0) {
    pickCell(std::atoi(id.c_str() + 9));
    return true;
  }
  else if (id == "selExpr") {
    if (an.slots.empty()) return true;
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    const std::string name = an.slots[s - 1].name;   // leaving Pose Mode moves the model
    if (m_animMode != AnimMode::None) setAnimMode(AnimMode::None);
    if (m_objMode) setObjectMode(false);
    std::set<int> fs;
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
      if (m_mesh.faces[fi].slot == s) fs.insert(fi);
    setSelectMode(SelectMode::Face);
    selectFaces(fs);
    say(std::to_string(fs.size()) + " face(s) of " + name + " selected (Edit Mode)");
    return true;
  }
  else if (id == "addCell") {
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    if (addCell(m, s)) animChanged("Add Cell");
  }
  else if (id == "delExpr") {
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    deleteSlot(m, s);
    activeSlot = 1;
    animChanged("Delete Expression");
  }
  else
    return false;
  m_dirty = true;
  return true;
}

} // namespace model3d
