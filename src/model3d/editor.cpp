// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/editor.h"

#include "model3d/canvas.h"
#include "model3d/modifiers.h"
#include "model3d/primitives.h"
#include "model3d/serialize.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kTurnSteps = 10;
constexpr double kGridShown = 16;          // the grid is shown in 1/16 units
constexpr double kStage = 2, kCheck = 0.5; // the floor (framing) and the grid's line step
constexpr double kGridExtent = 8;           // the reference grid goes this far from the origin

namespace col {
constexpr uint32_t win = rgba(0x62, 0x56, 0x60);
constexpr uint32_t check1 = rgba(0x80, 0x80, 0x80);
constexpr uint32_t check2 = rgba(0xc0, 0xc0, 0xc0);
constexpr uint32_t stageBorder = rgba(0, 0, 0);
constexpr uint32_t gridMinor = rgba(0x6e, 0x69, 0x76);
constexpr uint32_t gridMajor = rgba(0x80, 0x7b, 0x88);
constexpr uint32_t gridX = rgba(0xc0, 0x50, 0x5a);   // the X axis (red)
constexpr uint32_t gridY = rgba(0x7a, 0xa8, 0x3c);   // the Y axis (green)
constexpr uint32_t edgeHidden = rgba(30, 30, 36, 60);
constexpr uint32_t xrayEdge = rgba(12, 12, 18, 220);
constexpr uint32_t selEdge = rgba(255, 160, 40);      // a selected edge (edge / vertex mode)
constexpr uint32_t selEdgeDim = rgba(255, 160, 40, 90);
constexpr uint32_t looseEdge = rgba(24, 24, 28);
constexpr uint32_t looseHalo = rgba(235, 235, 240, 150);
constexpr uint32_t antsA = rgba(0, 0, 0);
constexpr uint32_t antsB = rgba(255, 255, 255);
constexpr uint32_t antsDimA = rgba(0, 0, 0, 90);
constexpr uint32_t antsDimB = rgba(255, 255, 255, 90);
constexpr uint32_t selShade = rgba(0, 0, 0, 70);
constexpr uint32_t vert = rgba(20, 20, 26);
constexpr uint32_t loop = rgba(255, 214, 0);
constexpr uint32_t cursorRed = rgba(220, 40, 40);
constexpr uint32_t cursorWhite = rgba(250, 250, 250);
constexpr uint32_t ax = rgba(200, 40, 40);
constexpr uint32_t ay = rgba(30, 150, 40);
constexpr uint32_t az = rgba(40, 80, 210);
constexpr uint32_t gzHot = rgba(255, 222, 80);
constexpr uint32_t gzWhite = rgba(240, 240, 240);
constexpr uint32_t gzDark = rgba(0, 0, 0, 170);
} // namespace col

// gizmo sizes (pixels)
constexpr double kGzLen = 56, kGzRing = 46, kGzViewRing = 58, kGzHit = 6;
constexpr double kNavR = 30, kNavBall = 7;
// the gizmo axes: X right, Y forward (model z), Z up (model y)
struct GzAxisDef { const char* name; Vec3 a; uint32_t col; };
const GzAxisDef kGzAxes[3] = {
  {"X", {{1, 0, 0}}, col::ax},
  {"Y", {{0, 0, 1}}, col::ay},
  {"Z", {{0, 1, 0}}, col::az},
};

double distSeg(double x, double y, double x0, double y0, double x1, double y1)
{
  const double dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
  const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((x - x0) * dx + (y - y0) * dy) / l2)) : 0;
  const double ex = x0 + dx * t - x, ey = y0 + dy * t - y;
  return std::sqrt(ex * ex + ey * ey);
}

uint32_t withAlpha(uint32_t c, int a) { return (c & 0x00ffffffu) | (uint32_t(a & 255) << 24); }

Vec3 add(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 mul(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }

// the axis nearest to d (skip: an axis not to use, -1 none); returns it as a unit vector
Vec3 nearestAxis(const Vec3& d, int skip, int* which = nullptr)
{
  int best = 0;
  double bv = -1;
  for (int i = 0; i < 3; ++i)
    if (i != skip && std::abs(d[i]) > bv) {
      bv = std::abs(d[i]);
      best = i;
    }
  Vec3 a{{0, 0, 0}};
  a[best] = d[best] >= 0 ? 1 : -1;
  if (which) *which = best;
  return a;
}

bool rayPlane(const Vec3& O, const Vec3& D, const Vec3& P0, const Vec3& N, Vec3& out)
{
  const double den = dot(D, N);
  if (std::abs(den) < 1e-6) return false;
  const double t = (dot(P0, N) - dot(O, N)) / den;
  if (t <= 0) return false;
  out = add(O, mul(D, t));
  return true;
}

bool pointInPoly(double x, double y, const std::vector<double>& xs, const std::vector<double>& ys)
{
  bool in = false;
  const size_t n = xs.size();
  for (size_t i = 0, j = n - 1; i < n; j = i++) {
    if (((ys[i] > y) != (ys[j] > y)) && (x < (xs[j] - xs[i]) * (y - ys[i]) / (ys[j] - ys[i]) + xs[i]))
      in = !in;
  }
  return in;
}

std::string fmt(const char* f, double a, double b = 0, double c = 0)
{
  char buf[160];
  std::snprintf(buf, sizeof(buf), f, a, b, c);
  return buf;
}

} // namespace

// ===== view =====

ViewParams OrbitView::params() const
{
  ViewParams p;
  p.persp = true;
  p.yaw = yaw;
  p.pitch = pitch;
  p.dist = dist;
  p.ortho = ortho;
  p.target = target;
  p.lens = lens;
  p.clipStart = clipStart;
  p.clipEnd = clipEnd;
  p.roll = roll;
  p.shiftX = shiftX;
  p.shiftY = shiftY;
  p.hasCamZoom = hasCamZoom;
  p.camZoom = camZoom;
  p.camAspect = camAspect;
  return p;
}

Editor::Editor()
{
  for (int i = 0; i < 8; ++i) {
    m_primParams[i].sides = sides;
    if (Primitive(i) == Primitive::Prism) m_primParams[i].sides = 3;
  }
  ensureObjects(m_mesh);
}

void Editor::setModelText(const std::string& text)
{
  Mesh m;
  if (!text.empty() && !deserialize(text, m))
    return;
  if (m_posed)
    m_rest = std::move(m);
  else
    m_mesh = std::move(m);
  m_saved = text;
  m_ad = AnimDrag();
  {
    const int nb = int(model().anim.bones.size());
    for (auto it = m_selBones.begin(); it != m_selBones.end();)
      it = *it > nb ? m_selBones.erase(it) : std::next(it);
    for (auto it = m_joints.begin(); it != m_joints.end();)
      it = it->first > nb ? m_joints.erase(it) : std::next(it);
    if (m_activeBone > nb) m_activeBone = nb;
    m_ov = AnimOverrides();
    m_frame = std::max(1, std::min(frameCount(), m_frame));
    repose();
  }
  {
    const int nc = int(model().cameras.size());
    if (m_selCam > nc) m_selCam = 0;
    if (m_camView > nc) exitCameraView(true);
  }
  // drop what no longer exists
  const int nv = int(m_mesh.verts.size()), nf = int(m_mesh.faces.size());
  for (auto it = m_selV.begin(); it != m_selV.end();)
    it = *it >= nv ? m_selV.erase(it) : std::next(it);
  for (auto it = m_selF.begin(); it != m_selF.end();)
    it = *it >= nf ? m_selF.erase(it) : std::next(it);
  updateSelectionForObjects();
  if (m_drag.type != DragType::None)
    m_drag = Drag();
  m_loop = LoopCutState();
  m_dirty = true;
}

std::string Editor::modelText() const
{
  return serialize(model());
}

void Editor::setTexture(std::vector<uint32_t> pixels, int w, int h)
{
  m_tex = std::move(pixels);
  m_tw = w;
  m_th = h;
  m_dirty = true;
}

void Editor::setUvTexture(std::vector<uint32_t> pixels)
{
  m_uvTex = std::move(pixels);
}

void Editor::setMaterialTextures(std::vector<MaterialTexture> textures)
{
  m_matTex = std::move(textures);
  m_dirty = true;
}

void Editor::setMaterialTextures(std::vector<std::vector<uint32_t>> textures)
{
  std::vector<MaterialTexture> t(textures.size());
  for (size_t i = 0; i < t.size(); ++i) {
    t[i].px = std::move(textures[i]);
    if (!t[i].px.empty()) {
      t[i].w = m_tw;
      t[i].h = m_th;
    }
  }
  setMaterialTextures(std::move(t));
}

namespace {
bool validTex(const Editor::MaterialTexture& t)
{
  return t.w > 0 && t.h > 0 && t.px.size() == size_t(t.w) * t.h;
}
} // anonymous namespace

void Editor::setMatTexel(int mat, int x, int y, uint32_t rgba)
{
  if (mat < 1 || mat > int(m_matTex.size())) return;
  MaterialTexture& t = m_matTex[size_t(mat - 1)];
  if (!validTex(t) || x < 0 || y < 0 || x >= t.w || y >= t.h) return;
  uint32_t& c = t.px[size_t(y) * t.w + x];
  if (c == rgba) return;
  c = rgba;
  m_dirty = true;
}

std::pair<int, int> Editor::faceTexSize(int face) const
{
  if (face >= 0 && face < int(m_mesh.faces.size())) {
    const int mat = m_mesh.faces[size_t(face)].mat;
    if (mat >= 1 && mat <= int(m_mesh.materials.size()) && !m_mesh.materials[size_t(mat - 1)].sprite.empty() &&
        mat <= int(m_matTex.size()) && validTex(m_matTex[size_t(mat - 1)]))
      return {m_matTex[size_t(mat - 1)].w, m_matTex[size_t(mat - 1)].h};
  }
  return {m_tw, m_th};
}

uint32_t Editor::texelColor(int face, int x, int y) const
{
  if (face >= 0 && face < int(m_mesh.faces.size())) {
    const int mat = m_mesh.faces[size_t(face)].mat;
    if (mat >= 1 && mat <= int(m_matTex.size()) && validTex(m_matTex[size_t(mat - 1)])) {
      const MaterialTexture& t = m_matTex[size_t(mat - 1)];
      return x >= 0 && y >= 0 && x < t.w && y < t.h ? t.px[size_t(y) * t.w + x] : 0;
    }
  }
  // the default material (no material): its gray, no texture
  return kDefaultMaterialColor;
}

const uint32_t* Editor::uvImage(int& w, int& h) const
{
  const int act = activeMaterial();
  if (act >= 1 && act <= int(m_matTex.size()) && validTex(m_matTex[size_t(act - 1)])) {
    const MaterialTexture& t = m_matTex[size_t(act - 1)];
    w = t.w;
    h = t.h;
    return t.px.data();
  }
  w = m_tw;
  h = m_th;
  return nullptr;
}

bool Editor::paintableFace(int face) const
{
  if (face < 0 || face >= int(m_mesh.faces.size())) return false;
  const int mat = m_mesh.faces[size_t(face)].mat;
  return mat >= 1 && mat <= int(m_matTex.size()) && validTex(m_matTex[size_t(mat - 1)]);
}

std::vector<Texture> Editor::materialTextures(const std::vector<MaterialTexture>& textures) const
{
  std::vector<Texture> out(m_mesh.materials.size());
  for (size_t i = 0; i < out.size() && i < textures.size(); ++i) {
    const Material& mt = m_mesh.materials[i];
    const MaterialTexture& t = textures[i];
    if (!validTex(t)) continue;
    out[i].data = t.px.data();
    // a layer's texture may use only its top left (texW x texH); an own sprite is all of it
    out[i].w = mt.sprite.empty() && mt.texW > 0 ? std::min(mt.texW, t.w) : t.w;
    out[i].h = mt.sprite.empty() && mt.texH > 0 ? std::min(mt.texH, t.h) : t.h;
    out[i].stride = t.w;
    out[i].wrap = mt.wrap;
  }
  return out;
}

void Editor::resize(int w, int h)
{
  w = std::max(1, w);
  h = std::max(1, h);
  if (w != m_w || h != m_h) {
    m_w = w;
    m_h = h;
    m_dirty = true;
  }
}

void Editor::setPixelSize(int px)
{
  px = std::max(1, std::min(8, px));
  if (px != m_px) {
    m_px = px;
    m_dirty = true;
  }
}

RenderCamera Editor::bufferCamera() const
{
  const int bw = std::max(1, m_w / m_px), bh = std::max(1, m_h / m_px);
  return makeCamera(m_view.params(), bw, bh, m_px);
}

RenderCamera Editor::camera() const
{
  const int bw = std::max(1, m_w / m_px), bh = std::max(1, m_h / m_px);
  return makeCamera(m_view.params(), bw * m_px, bh * m_px, 1);
}

bool Editor::toScreen(const Vec3& p, double& x, double& y, double* iz) const
{
  const Projected q = project(camera(), p);
  if (!q.ok) return false;
  x = q.x;
  y = q.y;
  if (iz) *iz = q.iz;
  return true;
}

void Editor::rayAt(double x, double y, Vec3& O, Vec3& D) const
{
  const RenderCamera cam = camera();
  const double xc = (x - cam.cx) / cam.k, yc = -(y - cam.cy) / cam.k;
  if (cam.persp) {
    O = cam.pos;
    D = sub(add(mul(cam.R, xc), mul(cam.U, yc)), cam.F);
    return;
  }
  const double u = cam.panX + xc, w = cam.panY + yc;
  O = add(add(mul(cam.R, u), mul(cam.U, w)), mul(cam.F, 1000));
  D = mul(cam.F, -1);
}

void Editor::axesOfView(Vec3& R, Vec3& U, Vec3& F) const
{
  const RenderCamera cam = makeCamera(m_view.params(), 400, 300, 1);
  int fi = 0, ri = 0;
  F = nearestAxis(cam.F, -1, &fi);
  R = nearestAxis(cam.R, fi, &ri);
  U = nearestAxis(cam.U, fi);
  if (U[ri] != 0) U = nearestAxis(cam.U, ri);
}

void Editor::setNamedView(const std::string& name, double yaw, double pitch)
{
  OrbitView& v = m_view;
  double dy = std::fmod(yaw - v.yaw + kPi, 2 * kPi);
  if (dy < 0) dy += 2 * kPi;
  dy -= kPi;
  v.turning = true;
  v.turnYaw0 = v.yaw;
  v.turnPitch0 = v.pitch;
  v.turnDYaw = dy;
  v.turnYaw = yaw;
  v.turnPitch = pitch;
  v.turnStep = 0;
  v.name = name;
}

bool Editor::stepViewTurn()
{
  OrbitView& v = m_view;
  if (!v.turning) return false;
  ++v.turnStep;
  const double t = std::min(1.0, double(v.turnStep) / kTurnSteps);
  const double e = t * t * (3 - 2 * t);
  if (t >= 1) {
    v.yaw = v.turnYaw;
    v.pitch = v.turnPitch;
    v.ortho = v.autoOrtho = true;
    v.turning = false;
  }
  else {
    v.yaw = v.turnYaw0 + v.turnDYaw * e;
    v.pitch = v.turnPitch0 + (v.turnPitch - v.turnPitch0) * e;
    v.ortho = false;
  }
  m_dirty = true;
  return v.turning;
}

void Editor::frameSelection()
{
  const std::set<int> vs = selVerts();
  Vec3 lo, hi;
  if (!bounds(m_mesh, lo, hi, vs.empty() ? nullptr : &vs)) {
    lo = {{-1, -1, -1}};
    hi = {{1, 1, 1}};
  }
  const Vec3 c{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  const Vec3 ext = sub(hi, lo);
  const double radius = std::max(0.25, std::sqrt(dot(ext, ext)) / 2);
  m_view.target = c;
  m_view.dist = radius * 2.6 + 0.3;
  m_dirty = true;
}

void Editor::zoomBy(double f)
{
  m_view.dist = std::max(0.3, std::min(200.0, m_view.dist / f));
  m_dirty = true;
}

void Editor::orbitBy(double dx, double dy)
{
  m_view.turning = false;
  if (m_view.autoOrtho) {
    m_view.ortho = false;
    m_view.autoOrtho = false;
  }
  m_view.name.clear();
  m_view.yaw -= dx * 0.012;
  m_view.pitch = std::max(-1.55, std::min(1.55, m_view.pitch + dy * 0.012));
  m_dirty = true;
}

void Editor::panBy(double dx, double dy)
{
  const RenderCamera cam = camera();
  const double k = cam.persp ? m_view.dist / cam.k : 1 / cam.k;
  for (int i = 0; i < 3; ++i)
    m_view.target[i] = m_view.target[i] - cam.R[i] * dx * k + cam.U[i] * dy * k;
  m_dirty = true;
}

void Editor::setGrid(double g)
{
  if (!(g > 0)) return;
  grid = std::max(1 / kGridShown, std::min(16.0, g));
  say(fmt("Grid %g (1 = 1/16 unit)", grid * kGridShown));
}

// ===== selection =====

std::string Editor::objName(int id) const
{
  return model3d::objName(m_mesh, id);
}

bool Editor::isEditable(int fi) const
{
  if (fi < 0 || fi >= int(m_mesh.faces.size())) return false;
  const Face& f = m_mesh.faces[fi];
  if (f.obj && (objFlag(m_mesh, f.obj, kHidden) || objFlag(m_mesh, f.obj, kNoSelect))) return false;
  if (!m_objMode && f.hide) return false;   // hidden in Edit Mode (H)
  if (m_objMode || m_editObjs.empty()) return true;
  return m_editObjs.count(f.obj) > 0;
}

bool Editor::limitVerts() const
{
  if (m_objMode) return false;
  if (!m_editObjs.empty()) return true;
  for (const Face& f : m_mesh.faces)
    if (f.hide) return true;
  return false;
}

std::set<int> Editor::editableVerts() const
{
  std::set<int> s;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
    if (isEditable(fi))
      for (int vi : m_mesh.faces[fi].v) s.insert(vi);
  // the loose edges that come out of them (an extruded vertex, a chain of edges): their far
  // ends are part of the same object
  for (bool grew = true; grew;) {
    grew = false;
    for (const Edge& e : m_mesh.edges) {
      const bool a = s.count(e.a) > 0, b = s.count(e.b) > 0;
      if (a != b) {
        s.insert(a ? e.b : e.a);
        grew = true;
      }
    }
  }
  return s;
}

std::set<int> Editor::facesOfObjects(const std::set<int>& objs) const
{
  std::set<int> s;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
    if (m_mesh.faces[fi].obj && objs.count(m_mesh.faces[fi].obj)) s.insert(fi);
  return s;
}

std::vector<int> Editor::objectsHidden() const
{
  std::vector<int> out;
  for (const auto& kv : m_mesh.objFlags)
    if (kv.second & kHidden) out.push_back(kv.first);
  return out;
}

void Editor::updateSelectionForObjects()
{
  if (m_objMode) {
    std::set<int> objs;
    for (int fi : m_selF)
      if (fi < int(m_mesh.faces.size()) && m_mesh.faces[fi].obj) objs.insert(m_mesh.faces[fi].obj);
    for (auto it = objs.begin(); it != objs.end();)
      it = (objFlag(m_mesh, *it, kHidden) || objFlag(m_mesh, *it, kNoSelect)) ? objs.erase(it) : std::next(it);
    m_selObj = objs;
    if (!objs.count(m_activeObj)) m_activeObj = objs.empty() ? 0 : *objs.begin();
    m_selF = facesOfObjects(objs);
    m_selV.clear();
  }
  else if (limitVerts()) {
    for (auto it = m_selF.begin(); it != m_selF.end();)
      it = isEditable(*it) ? std::next(it) : m_selF.erase(it);
    if (!m_selV.empty()) {
      const std::set<int> ev = editableVerts();
      for (auto it = m_selV.begin(); it != m_selV.end();)
        it = ev.count(*it) ? std::next(it) : m_selV.erase(it);
    }
  }
}

std::set<int> Editor::selVerts() const
{
  if (m_mode != SelectMode::Face) return m_selV;
  std::set<int> s;
  for (int fi : m_selF)
    if (fi < int(m_mesh.faces.size()))
      for (int vi : m_mesh.faces[fi].v) s.insert(vi);
  return s;
}

std::set<int> Editor::targetFaces() const
{
  if (m_mode == SelectMode::Face) return m_selF;
  std::set<int> s;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    bool all = true;
    for (int vi : m_mesh.faces[fi].v)
      if (!m_selV.count(vi)) {
        all = false;
        break;
      }
    if (all) s.insert(fi);
  }
  return s;
}

void Editor::selectFaces(const std::set<int>& faces)
{
  m_selF.clear();
  m_selV.clear();
  for (int fi : faces) {
    if (fi < 0 || fi >= int(m_mesh.faces.size())) continue;
    m_selF.insert(fi);
    for (int vi : m_mesh.faces[fi].v) m_selV.insert(vi);
  }
}

void Editor::selectVerts(const std::set<int>& verts)
{
  m_selV.clear();
  for (int vi : verts)
    if (vi >= 0 && vi < int(m_mesh.verts.size())) m_selV.insert(vi);
  m_dirty = true;
}

Vec3 Editor::pivotOf(const std::set<int>& vs) const
{
  if (pivot == PivotMode::Origin) return {{0, 0, 0}};
  if (pivot == PivotMode::Cursor) return cursor3d;
  Vec3 lo, hi;
  if (!bounds(m_mesh, lo, hi, &vs)) return {{0, 0, 0}};
  return {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
}

void Editor::turnObjectAxes(const std::map<int, std::array<Vec3, 3>>& from, const Vec3& axis, double angle)
{
  if (!m_objMode || m_animMode != AnimMode::None) return;
  std::set<int> objs = childObjects();   // the children turn with their parents
  objs.insert(m_selObj.begin(), m_selObj.end());
  for (int o : objs) {
    const auto it = from.find(o);
    const Axes a0 = it != from.end() ? it->second : kGlobalAxes;
    Axes a;
    for (int k = 0; k < 3; ++k) {
      a[k] = rotatePoint(a0[k], Vec3{{0, 0, 0}}, axis, angle);
      for (int i = 0; i < 3; ++i) a[k][i] = clean(a[k][i]);
    }
    if (const std::optional<Axes> c = cleanAxes(a)) m_mesh.objAxes[o] = *c;
  }
}

std::optional<Axes> Editor::objectAxes(int obj) const
{
  const auto it = m_mesh.objAxes.find(obj);
  if (it == m_mesh.objAxes.end()) return std::nullopt;
  return cleanAxes(it->second);
}

bool Editor::armXform() const
{
  return m_selArm && m_objMode && m_animMode == AnimMode::None && !m_mesh.anim.bones.empty();
}

Vec3 Editor::xformPivot(const std::set<int>& vs) const
{
  if (!armXform()) return pivotOf(vs);
  if (pivot == PivotMode::Origin) return {{0, 0, 0}};
  if (pivot == PivotMode::Cursor) return cursor3d;
  Vec3 lo, hi;
  bool any = !vs.empty() && bounds(m_mesh, lo, hi, &vs);
  for (const Bone& b : m_mesh.anim.bones)
    for (const Vec3* p : {&b.head, &b.tail}) {
      if (!any) {
        lo = hi = *p;
        any = true;
      }
      for (int i = 0; i < 3; ++i) {
        lo[i] = std::min(lo[i], (*p)[i]);
        hi[i] = std::max(hi[i], (*p)[i]);
      }
    }
  return {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
}

std::set<int> Editor::childObjects() const
{
  std::set<int> kids;
  if (!m_objMode || m_animMode != AnimMode::None || m_selObj.empty()) return kids;
  std::set<int> in = m_selObj;
  for (bool grew = true; grew;) {
    grew = false;
    for (const auto& kv : m_mesh.anim.objs)
      if (kv.second.parent && in.count(kv.second.parent) && !in.count(kv.first)) {
        in.insert(kv.first);
        grew = true;
      }
  }
  for (int o : in)
    if (!m_selObj.count(o)) kids.insert(o);
  return kids;
}

void Editor::moveChildren(const std::function<Vec3(const Vec3&)>& f, const std::set<int>& done)
{
  if (!m_objMode || m_animMode != AnimMode::None) return;
  const std::set<int> kids = childObjects();
  std::set<int> vs;
  for (int fi : facesOfObjects(kids))
    for (int v : m_mesh.faces[fi].v)
      if (!done.count(v)) vs.insert(v);
  for (int v : vs) {
    const Vec3 q = f(m_mesh.verts[size_t(v)].p);
    for (int i = 0; i < 3; ++i) m_mesh.verts[size_t(v)].p[i] = clean(q[i]);
  }
  std::set<int> objs = kids;
  objs.insert(m_selObj.begin(), m_selObj.end());
  for (int o : objs) {
    auto it = m_mesh.anim.objs.find(o);
    if (it == m_mesh.anim.objs.end()) continue;
    const Vec3 q = f(it->second.origin);
    for (int i = 0; i < 3; ++i) it->second.origin[i] = clean(q[i]);
  }
}

void Editor::addArmJoints(Drag& d) const
{
  // Object Mode: the children of the selected objects go with them, and the origins too
  if (m_objMode && m_animMode == AnimMode::None) {
    const std::set<int> kids = childObjects();
    std::set<int> have;
    for (const auto& mv : d.list) have.insert(mv.v);
    for (int fi : facesOfObjects(kids))
      for (int v : m_mesh.faces[fi].v)
        if (have.insert(v).second) d.list.push_back({v, m_mesh.verts[size_t(v)].p});
    std::set<int> objs = kids;
    objs.insert(m_selObj.begin(), m_selObj.end());
    for (int o : objs) {
      const auto it = m_mesh.anim.objs.find(o);
      if (it != m_mesh.anim.objs.end()) d.origins.push_back({o, it->second.origin});
    }
  }
  if (!armXform()) return;
  // as in Blender, the armature's children move with it: the objects parented to it (Ctrl+P)
  // and the vertices its bones deform (they have weights)
  std::set<int> have, kids;
  for (const auto& mv : d.list) have.insert(mv.v);
  for (const Face& f : m_mesh.faces)
    if (f.obj && objFlag(m_mesh, f.obj, kArmChild)) kids.insert(f.v.begin(), f.v.end());
  for (int i = 0; i < int(m_mesh.verts.size()); ++i)
    if (!m_mesh.verts[size_t(i)].weights.empty()) kids.insert(i);
  for (int v : kids)
    if (!have.count(v)) d.list.push_back({v, m_mesh.verts[size_t(v)].p});
  const std::vector<Bone>& bones = m_mesh.anim.bones;
  for (int i = 0; i < int(bones.size()); ++i) {
    d.joints.push_back({i * 2, bones[i].head});
    d.joints.push_back({i * 2 + 1, bones[i].tail});
  }
}

void Editor::placeArmJoints(const Drag& d, const std::function<Vec3(const Vec3&)>& f)
{
  for (const auto& o : d.origins) {
    auto it = m_mesh.anim.objs.find(o.first);
    if (it == m_mesh.anim.objs.end()) continue;
    const Vec3 q = f(o.second);
    for (int i = 0; i < 3; ++i) it->second.origin[i] = clean(q[i]);
  }
  std::vector<Bone>& bones = m_mesh.anim.bones;
  for (const auto& j : d.joints) {
    const int b = j.first / 2;
    if (b >= int(bones.size())) continue;
    Vec3 q = f(j.second);
    for (int i = 0; i < 3; ++i) q[i] = clean(q[i]);
    (j.first % 2 ? bones[b].tail : bones[b].head) = q;
  }
}

void Editor::selectArmature(bool on)
{
  m_selArm = on && !model().anim.bones.empty();
  if (m_selArm) m_selCam = 0;
  m_dirty = true;
}

bool Editor::needSelection()
{
  if (selSet().empty()) {
    say("Select something first");
    return false;
  }
  return true;
}

void Editor::setSelectMode(SelectMode mode)
{
  if (m_objMode) {
    m_editSelMode = mode;
    return;
  }
  if (mode == m_mode) return;
  // keep what was selected: faces -> their vertices, vertices -> whole faces
  if (mode == SelectMode::Face) {
    m_selF = targetFaces();
  }
  else if (m_mode == SelectMode::Face) {
    m_selV = selVerts();
  }
  m_mode = mode;
  m_dirty = true;
}

void Editor::setObjectMode(bool on)
{
  if (m_animMode != AnimMode::None && !dragging()) setAnimMode(AnimMode::None);
  if (on == m_objMode || dragging()) return;
  if (on) {
    std::set<int> objs = m_editObjs;
    if (objs.empty())
      for (int fi : targetFaces())
        if (m_mesh.faces[fi].obj) objs.insert(m_mesh.faces[fi].obj);
    m_editSelMode = m_mode;
    m_mode = SelectMode::Face;
    m_objMode = true;
    m_editObjs.clear();
    m_selF = facesOfObjects(objs);
    m_selV.clear();
    updateSelectionForObjects();
    say("Object Mode");
  }
  else {
    std::set<int> objs = m_selObj;
    if (objs.empty()) {
      const int fi = m_mx >= 0 ? pickFace(m_mx, m_my) : -1;
      if (fi >= 0 && m_mesh.faces[fi].obj)
        objs.insert(m_mesh.faces[fi].obj);
      else {
        std::set<int> all;
        for (const Face& f : m_mesh.faces)
          if (f.obj) all.insert(f.obj);
        if (all.size() == 1) objs = all;
      }
    }
    if (objs.empty()) {
      say("Click an object first, then Tab to edit it");
      return;
    }
    m_objMode = false;
    m_editObjs = objs;
    if (!objs.count(m_activeObj)) m_activeObj = *objs.begin();
    m_mode = m_editSelMode;
    m_selF.clear();
    m_selV.clear();
    say("Edit Mode: " + objName(m_activeObj));
  }
  m_dirty = true;
}

// ===== committing =====

void Editor::commit(const std::string& label)
{
  std::string text = serialize(model());
  if (text == m_saved) return;
  m_saved = text;
  if (onCommit) {
    Commit c;
    c.text = std::move(text);
    c.label = label;
    c.newSprites = std::move(m_newSprites);
    m_newSprites.clear();
    c.sounds = std::move(m_newSounds);
    m_newSounds.clear();
    onCommit(c);
  }
}

void Editor::changed(const std::string& label)
{
  updateSelectionForObjects();
  m_dirty = true;
  if (!dragging() && !m_loop.sliding) {
    // Auto Keying guards the pose/camera beside committed edits too (sidebar
    // variables of every tab, not only posing by dragging); only when this
    // edit actually changes the model (a selection-only changed() must not key)
    if (keyingOn() && !m_keyingNow && serialize(model()) != m_saved) keyCurrentState();
    commit(label);
  }
}

// ===== picking =====

void Editor::ensureRender()
{
  const int bw = std::max(1, m_w / m_px), bh = std::max(1, m_h / m_px);
  // a setting changed from a menu or the sidebar also redraws, without a click
  // the camera is part of the key: a view change that forgot to set m_dirty would
  // leave the model drawn from the old view under the floor and overlays of the new
  const RenderCamera cam = bufferCamera();
  auto same = [](const RenderCamera& a, const RenderCamera& b) {
    return a.w == b.w && a.h == b.h && a.cx == b.cx && a.cy == b.cy && a.R == b.R && a.U == b.U && a.F == b.F &&
           a.pos == b.pos && a.persp == b.persp && a.k == b.k && a.panX == b.panX && a.panY == b.panY &&
           a.nearClip == b.nearClip && a.farClip == b.farClip;
  };
  const bool rendered = renderedView && !model().lights.empty();
  if (!m_dirty && m_buf.w == bw && m_buf.h == bh && m_bufShading == shading && m_bufOrient == faceOrientation &&
      m_bufRendered == rendered && same(cam, m_bufCam))
    return;
  m_bufCam = cam;
  m_bufShading = shading;
  m_bufOrient = faceOrientation;
  m_bufRendered = rendered;
  RenderOptions opts;
  opts.shading = shading;
  opts.faceOrientation = faceOrientation;
  for (int id : objectsHidden()) opts.hiddenObjects.insert(id);
  opts.editHidden = !m_objMode;
  const bool modeling = tool == ToolAction::Model;
  if (modeling && !m_objMode) opts.darken = targetFaces();
  if (m_animMode == AnimMode::Weight) weightFaceColors(opts.faceColor);
  // faces without a material: the default material, a fixed gray without a texture
  opts.solid = kDefaultMaterialColor;
  opts.matTex = materialTextures(m_matTex);
  if (hasModifiers(model(), false)) {
    // the modifiers work on the rest model, then the pose moves the result
    std::vector<int> src;
    Mesh ev = evaluate(model(), false, &src);
    if (m_posed) ev = poseMesh(ev, m_frame, &m_ov);
    if (rendered) {
      m_rig = buildLightRig(ev, model().lights, model().world, opts.hiddenObjects, 512);
      opts.lights = &m_rig;
    }
    render(ev, bufferCamera(), m_buf, nullptr, remapOptions(opts, src));
    remapBuffer(m_buf, src);
  }
  else {
    if (rendered) {
      m_rig = buildLightRig(m_mesh, model().lights, model().world, opts.hiddenObjects, 512);
      opts.lights = &m_rig;
    }
    render(m_mesh, bufferCamera(), m_buf, nullptr, opts);
  }
  if (modeling && !m_objMode && m_mode != SelectMode::Vertex) darkenEdges(m_buf, 150);
  m_dirty = false;
}

int Editor::pickFace(double x, double y) const
{
  if (xray) {
    int best = -1;
    double bd = 0;
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
      const Face& f = m_mesh.faces[fi];
      std::vector<double> xs, ys;
      double cx = 0, cy = 0;
      bool ok = true;
      for (int vi : f.v) {
        double sx, sy;
        if (!toScreen(m_mesh.verts[vi].p, sx, sy)) {
          ok = false;
          break;
        }
        xs.push_back(sx);
        ys.push_back(sy);
        cx += sx;
        cy += sy;
      }
      if (ok && xs.size() >= 3 && isEditable(fi) && pointInPoly(x, y, xs, ys)) {
        const double n = double(xs.size());
        const double d = (cx / n - x) * (cx / n - x) + (cy / n - y) * (cy / n - y);
        if (best < 0 || d < bd) {
          best = fi;
          bd = d;
        }
      }
    }
    return best;
  }
  const int px = int(std::floor(x / m_px)), py = int(std::floor(y / m_px));
  if (px < 0 || py < 0 || px >= m_buf.w || py >= m_buf.h) return -1;
  const int fi = m_buf.fid[size_t(py) * m_buf.w + px] - 1;
  return (fi >= 0 && isEditable(fi)) ? fi : -1;
}

bool Editor::vertexVisible(const Vec3& p) const
{
  if (xray) return true;
  const RenderCamera cam = bufferCamera();
  const Projected q = project(cam, p);
  if (!q.ok) return false;
  const int cx = int(std::floor(q.x)), cy = int(std::floor(q.y));
  if (cx < 0 || cy < 0 || cx >= m_buf.w || cy >= m_buf.h) return false;
  for (int oy = -1; oy <= 1; ++oy)
    for (int ox = -1; ox <= 1; ++ox) {
      const int x = cx + ox, y = cy + oy;
      if (x >= 0 && y >= 0 && x < m_buf.w && y < m_buf.h) {
        const double tol = cam.persp ? q.iz * 0.03 : 0.03;
        if (q.iz >= m_buf.dep[size_t(y) * m_buf.w + x] - tol) return true;
      }
    }
  return false;
}

std::optional<int> Editor::pickVertex(double x, double y) const
{
  int best = -1;
  double bd = 8 * 8;
  const bool limit = limitVerts();
  const std::set<int> ev = limit ? editableVerts() : std::set<int>();
  for (int i = 0; i < int(m_mesh.verts.size()); ++i) {
    if (limit && !ev.count(i)) continue;
    double sx, sy;
    if (!toScreen(m_mesh.verts[i].p, sx, sy)) continue;
    const double d = (sx - x) * (sx - x) + (sy - y) * (sy - y);
    if (d <= bd && vertexVisible(m_mesh.verts[i].p)) {
      best = i;
      bd = d;
    }
  }
  if (best < 0) return std::nullopt;
  return best;
}

bool Editor::pickEdge(double x, double y, int& ra, int& rb) const
{
  const bool limit = limitVerts();
  const std::set<int> ev = limit ? editableVerts() : std::set<int>();
  std::set<std::pair<int, int>> seen;
  double bd = 6 * 6;
  bool found = false;
  auto tryEdge = [&](int a, int b) {
    const auto key = a < b ? std::make_pair(a, b) : std::make_pair(b, a);
    if (!seen.insert(key).second) return;
    if (limit && !(ev.count(a) && ev.count(b))) return;
    const Vec3& pa = m_mesh.verts[a].p;
    const Vec3& pb = m_mesh.verts[b].p;
    double x1, y1, x2, y2;
    if (!toScreen(pa, x1, y1) || !toScreen(pb, x2, y2)) return;
    const double dx = x2 - x1, dy = y2 - y1, l2 = dx * dx + dy * dy;
    const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((x - x1) * dx + (y - y1) * dy) / l2)) : 0;
    const double d = (x1 + dx * t - x) * (x1 + dx * t - x) + (y1 + dy * t - y) * (y1 + dy * t - y);
    if (d < bd) {
      const Vec3 p = add(pa, mul(sub(pb, pa), t));
      if (vertexVisible(p)) {
        ra = a;
        rb = b;
        bd = d;
        found = true;
      }
    }
  };
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    if (!isEditable(fi)) continue;
    const auto& fv = m_mesh.faces[fi].v;
    for (size_t k = 0; k < fv.size(); ++k) tryEdge(fv[k], fv[(k + 1) % fv.size()]);
  }
  for (const Edge& e : m_mesh.edges) tryEdge(e.a, e.b);
  return found;
}

std::set<int> Editor::hitTest(double x, double y, bool) const
{
  std::set<int> hit;
  if (m_mode == SelectMode::Vertex) {
    if (auto v = pickVertex(x, y)) hit.insert(*v);
  }
  else if (m_mode == SelectMode::Edge) {
    int a, b;
    if (pickEdge(x, y, a, b)) {
      hit.insert(a);
      hit.insert(b);
    }
  }
  else {
    const int fi = pickFace(x, y);
    if (fi >= 0) hit.insert(fi);
  }
  return hit;
}

void Editor::applyClickSelection(const std::set<int>& hit, bool shift)
{
  std::set<int>& cur = m_mode != SelectMode::Face ? m_selV : m_selF;
  if (shift) {
    bool allSel = true;
    for (int k : hit)
      if (!cur.count(k)) allSel = false;
    for (int k : hit) {
      if (allSel) cur.erase(k);
      else cur.insert(k);
    }
  }
  else {
    cur = hit;
  }
}

void Editor::boxSelect(double ax, double ay, double bx, double by, bool shift)
{
  const double x0 = std::min(ax, bx), x1 = std::max(ax, bx);
  const double y0 = std::min(ay, by), y1 = std::max(ay, by);
  const bool big = std::abs(bx - ax) >= 3 || std::abs(by - ay) >= 3;
  if (m_objMode && m_animMode == AnimMode::None) {
    // the armature: any of its joints in the box
    if (!shift) m_selArm = false;
    if (big)
      for (int i = 1; i <= int(model().anim.bones.size()) && !m_selArm; ++i)
        for (int w = 0; w < 2; ++w) {
          double x, y;
          if (toScreen(jointPos(i, w), x, y) && x >= x0 && x <= x1 && y >= y0 && y <= y1) m_selArm = true;
        }
  }
  if (m_mode != SelectMode::Face) {
    if (!shift) m_selV.clear();
    if (!big) return;
    for (int i = 0; i < int(m_mesh.verts.size()); ++i) {
      double x, y;
      const Vec3& p = m_mesh.verts[i].p;
      if (toScreen(p, x, y) && x >= x0 && x <= x1 && y >= y0 && y <= y1 && vertexVisible(p)) m_selV.insert(i);
    }
    return;
  }
  if (!shift) m_selF.clear();
  if (!big) return;
  if (xray) {
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
      bool all = true;
      for (int vi : m_mesh.faces[fi].v) {
        double x, y;
        if (!toScreen(m_mesh.verts[vi].p, x, y) || x < x0 || x > x1 || y < y0 || y > y1) {
          all = false;
          break;
        }
      }
      if (all && isEditable(fi)) m_selF.insert(fi);
    }
    return;
  }
  const int px0 = int(std::floor(x0 / m_px)), px1 = int(std::floor(x1 / m_px));
  const int py0 = int(std::floor(y0 / m_px)), py1 = int(std::floor(y1 / m_px));
  for (int y = std::max(0, py0); y <= std::min(m_buf.h - 1, py1); ++y)
    for (int x = std::max(0, px0); x <= std::min(m_buf.w - 1, px1); ++x) {
      const int fi = m_buf.fid[size_t(y) * m_buf.w + x] - 1;
      if (fi >= 0 && isEditable(fi)) m_selF.insert(fi);
    }
}

// ===== moving =====

void Editor::startMove(double x, double y, bool grab, bool fromDepth)
{
  const RenderCamera cam = camera();
  const Vec3 N = nearestAxis(cam.F, -1);
  Vec3 O, D;
  rayAt(x, y, O, D);
  const std::set<int> vs = selVerts();
  Vec3 P0 = xformPivot(vs);
  if (grab) {
    Vec3 hit;
    if (rayPlane(O, D, P0, N, hit)) P0 = hit;
  }
  else if (fromDepth) {
    const int px = int(std::floor(x / m_px)), py = int(std::floor(y / m_px));
    if (px >= 0 && py >= 0 && px < m_buf.w && py < m_buf.h) {
      const double iz = m_buf.dep[size_t(py) * m_buf.w + px];
      if (std::isfinite(iz) && std::abs(iz) < 1e300) {
        if (cam.persp) P0 = add(O, mul(D, 1 / iz));
        else {
          const double u = cam.panX + (x - cam.cx) / cam.k, w = cam.panY - (y - cam.cy) / cam.k;
          P0 = add(add(mul(cam.R, u), mul(cam.U, w)), mul(cam.F, iz));
        }
      }
    }
  }
  Drag d;
  d.type = DragType::Move;
  d.x0 = d.x1 = x;
  d.y0 = d.y1 = y;
  d.P0 = P0;
  d.N = N;
  d.grab = grab;
  for (int vi : vs) d.list.push_back({vi, m_mesh.verts[vi].p});
  addArmJoints(d);
  d.snap = m_mesh;
  d.selV = m_selV;
  d.selF = m_selF;
  m_drag = std::move(d);
}

bool Editor::startGrab()
{
  if (selVerts().empty() && !armXform()) {
    say("G: select something first");
    return false;
  }
  const RenderCamera cam = camera();
  const double x = m_mx >= 0 ? m_mx : cam.cx, y = m_my >= 0 ? m_my : cam.cy;
  startMove(x, y, true, false);
  say("G move   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)");
  return true;
}

bool Editor::startRotate() { return startXform(true); }
bool Editor::startScale() { return startXform(false); }

bool Editor::startXform(bool rotate)
{
  const std::set<int> vs = selVerts();
  if (vs.empty() && !armXform()) {
    say(rotate ? "R: select something first" : "S: select something first");
    return false;
  }
  const Vec3 c = xformPivot(vs);
  double px, py;
  if (!toScreen(c, px, py)) return false;
  double x = m_mx >= 0 ? m_mx : px + 60, y = m_my >= 0 ? m_my : py;
  if (rotate && std::abs(x - px) + std::abs(y - py) < 8) x = px + 60;
  Drag d;
  d.type = rotate ? DragType::Rotate : DragType::Scale;
  d.grab = true;
  d.x0 = d.x1 = x;
  d.y0 = d.y1 = y;
  d.px = px;
  d.py = py;
  d.center = c;
  for (int vi : vs) d.list.push_back({vi, m_mesh.verts[vi].p});
  addArmJoints(d);
  d.snap = m_mesh;
  d.selV = m_selV;
  d.selF = m_selF;
  m_drag = std::move(d);
  say(rotate ? "Rotate   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)"
             : "Scale   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)");
  return true;
}

bool Editor::startExtrude()
{
  if (m_objMode) {
    say("Extrude works in Edit Mode (Tab)");
    return false;
  }
  const std::set<int> tf = targetFaces();
  if (tf.empty()) {
    // no whole faces: the selected edges, or the lone vertices
    if (m_mode != SelectMode::Face && !selectedEdges(m_mesh, m_selV).empty()) return extrudeVariant("edges");
    if (m_mode != SelectMode::Face && !m_selV.empty()) return extrudeVariant("verts");
    say("E: select faces to extrude");
    return false;
  }
  endOtherTools();
  Mesh pre = m_mesh;
  const std::set<int> selV0 = m_selV, selF0 = m_selF;
  Vec3 n{{0, 0, 0}};
  for (int fi : tf) n = add(n, faceNormal(m_mesh, m_mesh.faces[fi]));
  n = normalize(n);
  if (n[0] == 0 && n[1] == 0 && n[2] == 0) {
    say("E: faces point in opposite directions");
    return false;
  }
  const std::set<int> cap = extrude(m_mesh, tf, 0, density(), std::max(1, m_tw), std::max(1, m_th));
  if (m_mode != SelectMode::Face) m_selV = cap;
  const RenderCamera cam = camera();
  startMove(m_mx >= 0 ? m_mx : cam.cx, m_my >= 0 ? m_my : cam.cy, true, false);
  m_drag.snap = std::move(pre);
  m_drag.selV = selV0;
  m_drag.selF = selF0;
  m_drag.extrude = true;
  m_drag.axis = n;
  m_drag.P0 = pivotOf(selVerts());
  m_dirty = true;
  say("Extrude: move the mouse, click to confirm, RMB/Esc to cancel");
  return true;
}

void Editor::finishGrab(bool cancel)
{
  if (m_drag.type == DragType::None || !m_drag.grab) return;
  Drag d = std::move(m_drag);
  m_drag = Drag();
  m_mirCands.clear();
  if (cancel) {
    m_mesh = std::move(d.snap);
    m_selV = d.selV;
    m_selF = d.selF;
    say(!d.opLabel.empty() ? d.opLabel + " cancelled"
        : d.extrude ? "Extrude cancelled"
        : d.type == DragType::Rotate ? "Rotate cancelled"
        : d.type == DragType::Scale ? "Scale cancelled" : "Move cancelled");
    m_dirty = true;
    return;
  }
  m_msg.clear();
  changed(!d.opLabel.empty() ? d.opLabel : d.extrude ? "Extrude" : d.type == DragType::Rotate ? "Rotate"
          : d.type == DragType::Scale ? "Scale" : "Move");
}

void Editor::dragTo(const MouseEvent& ev)
{
  Drag& d = m_drag;
  const double dx = ev.x - d.x0, dy = ev.y - d.y0;
  d.x1 = ev.x;
  d.y1 = ev.y;
  switch (d.type) {
    case DragType::Orbit:
      if (std::abs(dx) + std::abs(dy) > 2) d.moved = true;
      if (d.moved) {
        m_view.turning = false;
        if (m_view.autoOrtho) {
          m_view.ortho = false;
          m_view.autoOrtho = false;
        }
        m_view.name.clear();
        m_view.yaw = d.yaw - dx * 0.012;
        m_view.pitch = std::max(-1.55, std::min(1.55, d.pitch + dy * 0.012));
        m_dirty = true;
      }
      break;
    case DragType::Pan: {
      if (std::abs(dx) + std::abs(dy) > 2) d.moved = true;
      m_view.target = d.target;
      const RenderCamera cam = camera();
      const double k = cam.persp ? m_view.dist / cam.k : 1 / cam.k;
      for (int i = 0; i < 3; ++i)
        m_view.target[i] = d.target[i] - cam.R[i] * dx * k + cam.U[i] * dy * k;
      m_dirty = true;
      break;
    }
    case DragType::Box:
      d.moved = true;
      break;
    case DragType::Paint:
      paintTo(ev.x, ev.y);
      break;
    case DragType::Move: {
      const bool snapOn = snapping(ev.mods);
      Vec3 delta;
      const std::optional<Vec3> A = d.axis ? d.axis : (ev.mods.shift ? std::optional<Vec3>(d.N) : std::nullopt);
      if (A) {
        double ax, ay, bx, by;
        if (!toScreen(d.P0, ax, ay) || !toScreen(add(d.P0, *A), bx, by)) return;
        const double sx = bx - ax, sy = by - ay, l2 = sx * sx + sy * sy;
        if (l2 < 1e-6) return;
        double amt = (dx * sx + dy * sy) / l2;
        if (snapOn) amt = model3d::snap(amt, grid);
        delta = mul(*A, amt);
      }
      else {
        Vec3 O, D, H;
        rayAt(ev.x, ev.y, O, D);
        if (!rayPlane(O, D, d.P0, d.N, H)) return;
        delta = sub(H, d.P0);
        const double kN = dot(delta, d.N);
        delta = sub(delta, mul(d.N, kN));
        if (snapOn && d.frame) {
          // snap along the axes of the gizmo (tilted orientations stay in their plane)
          Vec3 s{{0, 0, 0}};
          for (int j = 0; j < 3; ++j) s = add(s, mul((*d.frame)[j], model3d::snap(dot(delta, (*d.frame)[j]), grid)));
          delta = s;
          const double k2 = dot(delta, d.N);
          if (std::abs(k2) > 1e-9) delta = sub(delta, mul(d.N, k2));
        }
        else if (snapOn) {
          for (int i = 0; i < 3; ++i) delta[i] = model3d::snap(delta[i], grid);
          const double k2 = dot(delta, d.N);
          if (std::abs(k2) > 1e-9) delta = sub(delta, mul(d.N, k2));
        }
      }
      for (int i = 0; i < 3; ++i) delta[i] = clean(delta[i]);
      if (delta[0] == 0 && delta[1] == 0 && delta[2] == 0 && !d.started) return;
      d.started = true;
      for (const Moved& e : d.list)
        for (int i = 0; i < 3; ++i) m_mesh.verts[e.v].p[i] = clean(e.p[i] + delta[i]);
      placeArmJoints(d, [&](const Vec3& p) { return add(p, delta); });
      mirrorDrag(d);
      say(std::string(d.extrude ? "Extrude" : d.grab ? "G move" : "move") +
          (d.axisKey.empty() ? std::string() : " " + d.axisKey) + fmt(" %g, %g, %g", delta[0], delta[1], delta[2]) +
          (d.grab ? (d.extrude ? "   (click: OK, RMB/Esc: cancel)" : "   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)") : ""));
      m_dirty = true;
      break;
    }
    case DragType::Rotate: {
      const RenderCamera cam = camera();
      double ang = std::atan2(-(ev.y - d.py), ev.x - d.px) - std::atan2(-(d.y0 - d.py), d.x0 - d.px);
      ang = std::fmod(ang + kPi, 2 * kPi);
      if (ang < 0) ang += 2 * kPi;
      ang -= kPi;
      if (snapping(ev.mods)) ang = model3d::snap(ang, kPi / 12);
      const Vec3 axis = d.axis ? *d.axis : nearestAxis(cam.F, -1);
      double a = ang;
      if (dot(axis, cam.F) < 0) a = -a;
      say("Rotate" + (d.axisKey.empty() ? std::string() : " " + d.axisKey) +
          fmt(" %g°", std::floor(ang * 180 / kPi + 0.5)) + "   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)");
      if (ang == 0 && !d.started) return;
      d.started = true;
      for (const Moved& e : d.list) m_mesh.verts[e.v].p = rotatePoint(e.p, d.center, axis, a);
      placeArmJoints(d, [&](const Vec3& p) { return rotatePoint(p, d.center, axis, a); });
      turnObjectAxes(d.snap.objAxes, axis, a);
      mirrorDrag(d);
      m_dirty = true;
      break;
    }
    case DragType::Scale: {
      const double d0 = std::sqrt((d.x0 - d.px) * (d.x0 - d.px) + (d.y0 - d.py) * (d.y0 - d.py));
      const double dist = std::sqrt((ev.x - d.px) * (ev.x - d.px) + (ev.y - d.py) * (ev.y - d.py));
      double f = d0 >= 60 ? dist / d0 : 1 + (dist - d0) / 60;
      if (snapping(ev.mods)) f = model3d::snap(f, 0.125);
      f = std::max(0.0, f);
      say("Scale" + (d.axisKey.empty() ? std::string() : " " + d.axisKey) + fmt(" %g", f) +
          "   (click: OK, RMB/Esc: cancel, X/Y/Z: lock axis)");
      if (f == 1 && !d.started) return;
      d.started = true;
      const Vec3& c = d.center;
      auto scaled = [&](const Vec3& p) {
        const Vec3 o = sub(p, c);
        if (d.axis) return add(p, mul(*d.axis, dot(o, *d.axis) * (f - 1)));
        return add(c, mul(o, f));
      };
      for (const Moved& e : d.list) {
        const Vec3 q = scaled(e.p);
        for (int i = 0; i < 3; ++i) m_mesh.verts[e.v].p[i] = clean(q[i]);
      }
      placeArmJoints(d, scaled);
      mirrorDrag(d);
      m_dirty = true;
      break;
    }
    default:
      break;
  }
}

// ===== loop cut =====

bool Editor::edgeAt(double x, double y, int& face, int& side) const
{
  const int fi = pickFace(x, y);
  if (fi < 0 || m_mesh.faces[fi].v.size() != 4) return false;
  const auto& fv = m_mesh.faces[fi].v;
  int best = -1;
  double bd = 0;
  for (int j = 0; j < 4; ++j) {
    double x1, y1, x2, y2;
    if (!toScreen(m_mesh.verts[fv[j]].p, x1, y1) || !toScreen(m_mesh.verts[fv[(j + 1) % 4]].p, x2, y2)) continue;
    const double dx = x2 - x1, dy = y2 - y1, l2 = dx * dx + dy * dy;
    const double t = l2 > 0 ? std::max(0.0, std::min(1.0, ((x - x1) * dx + (y - y1) * dy) / l2)) : 0;
    const double d = (x1 + dx * t - x) * (x1 + dx * t - x) + (y1 + dy * t - y) * (y1 + dy * t - y);
    if (best < 0 || d < bd) {
      best = j;
      bd = d;
    }
  }
  if (best < 0) return false;
  face = fi;
  side = best;
  return true;
}

bool Editor::startLoopCut()
{
  if (m_objMode) {
    say("Loop cut works in Edit Mode (Tab)");
    return false;
  }
  if (tool != ToolAction::Model || dragging()) return false;
  endOtherTools();
  m_loop = LoopCutState();
  m_loop.active = true;
  loopCutHover();
  say("Loop cut: wheel = number of cuts, click = cut, then move to slide and click; RMB / Esc cancels");
  return true;
}

void Editor::loopCutHover()
{
  m_loop.ring.reset();
  int fi, j;
  if (m_mx >= 0 && edgeAt(m_mx, m_my, fi, j))
    m_loop.ring = loopRing(m_mesh, fi, j, [this](int f) { return isEditable(f); });
}

std::vector<std::pair<Ring, int>> Editor::mirrorLoopRings(const Ring& ring) const
{
  std::vector<std::pair<Ring, int>> out;
  if (!mirrorOn()) return out;
  std::set<int> faces;
  for (const RingFace& rf : ring.faces) faces.insert(rf.face);
  VertIndex idx;
  bool haveIdx = false;
  for (const auto& g : mirrorFacesBy(faces)) {
    // a reflection whose ring overlaps the original (on the mirror plane) is not cut twice
    bool overlap = false;
    for (int fi : g.second)
      if (faces.count(fi)) { overlap = true; break; }
    if (overlap) continue;
    if (!haveIdx) { idx = vertIndex(m_mesh); haveIdx = true; }
    const std::vector<int>* cs = vertsAt(idx, reflect(m_mesh.verts[ring.s0].p, g.first));
    const std::vector<int>* ce = vertsAt(idx, reflect(m_mesh.verts[ring.e0].p, g.first));
    if (!cs || !ce) continue;
    std::set<int> mverts;
    for (int fi : g.second) mverts.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
    bool done = false;
    for (int a : *cs) {
      if (done || !mverts.count(a)) continue;
      for (int b : *ce) {
        if (done || !mverts.count(b) || a == b) continue;
        for (int fi : g.second) {
          const auto& fv = m_mesh.faces[fi].v;
          if (fv.size() != 4) continue;
          for (int j = 0; j < 4; ++j) {
            const int u = fv[j], w = fv[(j + 1) % 4];
            int sign = 0;
            if (u == a && w == b) sign = 1;        // the mirrored ring runs s0 -> e0, like the original
            else if (u == b && w == a) sign = -1;  // mirrored winding: slide the opposite way
            if (!sign) continue;
            if (auto mr = loopRing(m_mesh, fi, j, [this](int f) { return isEditable(f); })) {
              bool dup = false;
              for (const auto& o : out)
                if (o.first.s0 == mr->s0 && o.first.e0 == mr->e0) dup = true;
              if (!dup) out.push_back({*mr, sign});
              done = true;
            }
            break;
          }
          if (done) break;
        }
      }
    }
  }
  return out;
}

void Editor::applyLoopCuts(double d)
{
  const LoopCutResult r = loopCut(m_mesh, *m_loop.ring, m_loop.cuts, d);
  m_loop.newVerts = r.newVerts;
  m_loop.newEdges = r.newEdges;
  for (const auto& mr : m_loop.mirrorRings) {
    const LoopCutResult rr = loopCut(m_mesh, mr.first, m_loop.cuts, mr.second * d);
    m_loop.newVerts.insert(m_loop.newVerts.end(), rr.newVerts.begin(), rr.newVerts.end());
    m_loop.newEdges.insert(m_loop.newEdges.end(), rr.newEdges.begin(), rr.newEdges.end());
  }
  m_dirty = true;
}

void Editor::loopCutApply()
{
  if (!m_loop.ring) {
    m_loop = LoopCutState();
    m_msg.clear();
    return;
  }
  m_loop.sliding = true;
  m_loop.d = 0;
  m_loop.snap = m_mesh;
  m_loop.x0 = m_mx;
  m_loop.y0 = m_my;
  double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
  toScreen(m_mesh.verts[m_loop.ring->s0].p, x1, y1);
  toScreen(m_mesh.verts[m_loop.ring->e0].p, x2, y2);
  m_loop.dx = x2 - x1;
  m_loop.dy = y2 - y1;
  m_loop.mirrorRings = mirrorLoopRings(*m_loop.ring);
  applyLoopCuts(0);
  say(std::string("Edge slide: move the mouse, click to confirm (RMB / Esc: keep them in the middle)") +
      (m_loop.mirrorRings.empty() ? "" : " (mirrored cut too)"));
}

void Editor::loopCutSlide(double x, double y)
{
  const double l2 = m_loop.dx * m_loop.dx + m_loop.dy * m_loop.dy;
  if (l2 < 1) return;
  double d = ((x - m_loop.x0) * m_loop.dx + (y - m_loop.y0) * m_loop.dy) / l2;
  loopCutParams(m_loop.cuts, d);
  if (d == m_loop.d) return;
  m_loop.d = d;
  m_mesh = m_loop.snap;
  applyLoopCuts(d);
}

void Editor::loopCutFinish(bool keep)
{
  if (!keep && m_loop.d != 0) {
    m_mesh = m_loop.snap;
    applyLoopCuts(0);
  }
  const int n = m_loop.cuts;
  const std::vector<int> nv = m_loop.newVerts;
  m_loop = LoopCutState();
  m_selF.clear();
  m_selV.clear();
  if (m_mode != SelectMode::Face) m_selV.insert(nv.begin(), nv.end());
  say(n == 1 ? "Loop cut" : fmt("%g loop cuts", n));
  changed("Loop Cut");
}

// ===== operations =====

void Editor::addPrimitive(const std::string& kind)
{
  Primitive p;
  if (!primitiveFromName(kind, p)) return;
  addPrimitiveWith(p, m_primParams[int(p)]);
}

void Editor::addPrimitiveWith(Primitive kind, const PrimitiveParams& params)
{
  const Mesh snap = m_mesh;
  const std::vector<int> faces = model3d::addPrimitiveP(m_mesh, kind, params, cursor3d);
  autoUV(m_mesh, faces, density(), std::max(1, m_tw), std::max(1, m_th));
  const std::string name = primitiveName(kind);
  if (!m_objMode && !m_editObjs.empty()) {
    const int id = m_editObjs.count(m_activeObj) ? m_activeObj : *m_editObjs.begin();
    for (int fi : faces) m_mesh.faces[fi].obj = id;
  }
  else {
    const int id = newObject(m_mesh, faces, name);
    if (m_objMode) m_activeObj = id;
  }
  selectFaces(std::set<int>(faces.begin(), faces.end()));
  say("Added " + name);
  changed("Add " + name);
  m_primParams[int(kind)] = params;
  if (kind == Primitive::Cylinder || kind == Primitive::Cone || kind == Primitive::Sphere ||
      kind == Primitive::Prism)
    sides = params.sides;
  m_lastPrim.active = true;
  m_lastPrim.kind = kind;
  m_lastPrim.params = params;
  m_lastPrim.snap = snap;
  m_lastPrim.text = serialize(model());
}

bool Editor::adjustPrimitive(const PrimitiveParams& params)
{
  if (!m_lastPrim.active) return false;
  if (serialize(model()) != m_lastPrim.text) {
    // something else changed the model since the add: the panel expires (as in Blender)
    m_lastPrim.active = false;
    return false;
  }
  m_mesh = m_lastPrim.snap;
  addPrimitiveWith(m_lastPrim.kind, params);
  return true;
}

void Editor::opSelectAll()
{
  if (m_mode != SelectMode::Face) {
    for (int i = 0; i < int(m_mesh.verts.size()); ++i) m_selV.insert(i);
  }
  else {
    for (int i = 0; i < int(m_mesh.faces.size()); ++i) m_selF.insert(i);
  }
  if (m_objMode) m_selArm = !m_mesh.anim.bones.empty();
  changed();
}

void Editor::opDeselect()
{
  m_selV.clear();
  m_selF.clear();
  m_selArm = false;
  changed();
}

void Editor::opDelete()
{
  if (armXform()) {
    // Object Mode: the selected armature goes, with its bones
    std::set<int> all;
    for (int i = 1; i <= int(m_mesh.anim.bones.size()); ++i) all.insert(i);
    deleteBones(m_mesh, all);
    m_selArm = false;
    m_selBones.clear();
    m_activeBone = 0;
    if (selSet().empty()) {
      say("Armature deleted");
      changed("Delete Armature");
      return;
    }
  }
  if (!needSelection()) return;
  std::set<int> set;
  if (m_mode == SelectMode::Face)
    set = m_selF;
  else {
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
      const auto& fv = m_mesh.faces[fi].v;
      const size_t n = fv.size();
      for (size_t k = 0; k < n; ++k) {
        const bool hit = m_mode == SelectMode::Edge ? (m_selV.count(fv[k]) && m_selV.count(fv[(k + 1) % n]))
                                                    : m_selV.count(fv[k]) > 0;
        if (hit) {
          set.insert(fi);
          break;
        }
      }
    }
  }
  for (int fi : mirrorFacesOf(set)) set.insert(fi);
  if (m_mode == SelectMode::Vertex)
    removeEdgesAt(m_mesh, m_selV);
  else if (m_mode == SelectMode::Edge) {
    std::vector<Edge> keep;
    for (const Edge& e : m_mesh.edges)
      if (!(m_selV.count(e.a) && m_selV.count(e.b))) keep.push_back(e);
    m_mesh.edges = keep;
  }
  const std::vector<int> before = objectIds();
  removeFaces(m_mesh, set);
  // objects left without faces: their animation data goes too
  const std::vector<int> after = objectIds();
  std::set<int> gone;
  for (int id : before)
    if (!std::binary_search(after.begin(), after.end(), id)) gone.insert(id);
  dropObjectData(m_mesh, gone);
  m_selV.clear();
  m_selF.clear();
  changed("Delete");
}

void Editor::opExtrude()
{
  if (m_objMode) return say("Extrude works in Edit Mode (Tab)");
  std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Extrude: select faces");
  std::set<int> mf = mirrorFacesOf(tf);
  if (!mf.empty()) {
    // mirrored faces that touch the selection are extruded with it
    std::set<int> vs;
    for (int fi : tf) vs.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
    bool touch = false;
    for (int fi : mf)
      for (int vi : m_mesh.faces[fi].v)
        if (vs.count(vi)) touch = true;
    if (touch) {
      tf.insert(mf.begin(), mf.end());
      mf.clear();
    }
  }
  if (!mf.empty()) extrude(m_mesh, mf, grid, density(), std::max(1, m_tw), std::max(1, m_th));
  const std::set<int> cap = extrude(m_mesh, tf, grid, density(), std::max(1, m_tw), std::max(1, m_th));
  if (m_mode != SelectMode::Face) m_selV = cap;
  say("Extruded");
  changed("Extrude");
}

void Editor::opDuplicate(bool inPlace)
{
  const std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Duplicate: select faces");
  Vec3 R, U, F;
  axesOfView(R, U, F);
  const Vec3 off = inPlace ? Vec3{{0, 0, 0}} : mul(R, grid * 4);
  std::set<int> mnew, mverts;
  for (const auto& g : mirrorFacesBy(tf))
    for (int fi : duplicate(m_mesh, g.second, reflectDir(off, g.first))) {
      mnew.insert(fi);
      mverts.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
    }
  const std::set<int> made = duplicate(m_mesh, tf, off);
  if (m_objMode) {
    std::map<int, int> mmap;
    for (int fi : mnew) {
      Face& f = m_mesh.faces[fi];
      auto it = mmap.find(f.obj);
      if (it == mmap.end()) {
        it = mmap.emplace(f.obj, newObject(m_mesh, {}, objName(f.obj))).first;
        auto ax = m_mesh.objAxes.find(f.obj);
        if (ax != m_mesh.objAxes.end()) m_mesh.objAxes[it->second] = ax->second;
        copyObjectModifiers(m_mesh, m_mesh, f.obj, it->second, off);
      }
      f.obj = it->second;
    }
  }
  m_mirCands = inPlace ? mverts : std::set<int>();
  if (m_objMode) {
    std::map<int, int> map;
    for (int fi : made) {
      Face& f = m_mesh.faces[fi];
      auto it = map.find(f.obj);
      if (it == map.end()) {
        it = map.emplace(f.obj, newObject(m_mesh, {}, objName(f.obj))).first;
        auto ax = m_mesh.objAxes.find(f.obj);
        if (ax != m_mesh.objAxes.end()) m_mesh.objAxes[it->second] = ax->second;
        copyObjectModifiers(m_mesh, m_mesh, f.obj, it->second, off);
      }
      f.obj = it->second;
    }
    auto it = map.find(m_activeObj);
    if (it != map.end()) m_activeObj = it->second;
  }
  selectFaces(made);
  say("Duplicated");
  changed("Duplicate");
}

void Editor::opMerge()
{
  opMergeAt(MergeTarget::Center);
}

void Editor::opMergeAt(MergeTarget target)
{
  if (m_objMode) return say("Merge works in Edit Mode (Tab)");
  if (m_mode == SelectMode::Face || m_selV.size() < 2) return say("Merge: select 2+ vertices");
  Vec3 c;
  const char* label = "Merge";
  switch (target) {
    case MergeTarget::Cursor:
      c = cursor3d;
      label = "Merge at Cursor";
      break;
    case MergeTarget::First:
      c = m_mesh.verts[size_t(*m_selV.begin())].p;
      label = "Merge First";
      break;
    case MergeTarget::Last:
      c = m_mesh.verts[size_t(*m_selV.rbegin())].p;
      label = "Merge Last";
      break;
    case MergeTarget::Center: {
      Vec3 lo, hi;
      bounds(m_mesh, lo, hi, &m_selV);
      c = Vec3{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
      break;
    }
  }
  std::vector<std::pair<std::vector<Vec3>, Vec3>> groups;   // the mirrored vertices and their center
  for (const Reflection& r : mirrorOn() ? mirrorRefls() : std::vector<Reflection>()) {
    std::vector<Vec3> pts;
    for (int vi : m_selV) pts.push_back(reflect(m_mesh.verts[vi].p, r));
    groups.push_back({pts, reflect(c, r)});
  }
  const int k = mergeVerts(m_mesh, m_selV, c);
  const std::optional<Vec3> kp = k >= 0 ? std::optional<Vec3>(m_mesh.verts[k].p) : std::nullopt;
  for (const auto& g : groups) {
    const std::set<int> ev = editableVerts();
    const VertIndex idx = vertIndex(m_mesh, &ev);
    const std::vector<int>* atK = kp ? vertsAt(idx, *kp) : nullptr;
    const int skip = atK && !atK->empty() ? (*atK)[0] : -1;
    std::set<int> set;
    for (const Vec3& p : g.first)
      if (const std::vector<int>* at = vertsAt(idx, p))
        for (int vi : *at)
          if (vi != skip) set.insert(vi);
    if (set.size() >= 2) mergeVerts(m_mesh, set, g.second);
  }
  m_selV.clear();
  m_selF.clear();
  if (k >= 0) {
    const VertIndex idx = vertIndex(m_mesh);
    if (const std::vector<int>* at = vertsAt(idx, c)) m_selV.insert((*at)[0]);
  }
  changed(label);
}

void Editor::opCollapse()
{
  if (m_objMode) return say("Collapse works in Edit Mode (Tab)");
  std::vector<std::pair<std::set<int>, Vec3>> groups;
  if (m_mode == SelectMode::Face) {
    if (m_selF.empty()) return say("Collapse: select faces or edges");
    for (int fi : m_selF) {
      if (fi < 0 || fi >= int(m_mesh.faces.size())) continue;
      const Face& f = m_mesh.faces[size_t(fi)];
      Vec3 c{{0, 0, 0}};
      std::set<int> vs;
      for (int vi : f.v) {
        vs.insert(vi);
        for (int k = 0; k < 3; ++k) c[k] += m_mesh.verts[size_t(vi)].p[k];
      }
      if (vs.size() < 2 || f.v.empty()) continue;
      for (int k = 0; k < 3; ++k) c[k] = clean(c[k] / double(f.v.size()));
      groups.push_back({vs, c});
    }
  }
  else {
    std::set<std::pair<int, int>> edges;
    for (const Edge& e : m_mesh.edges)
      if (m_selV.count(e.a) && m_selV.count(e.b)) edges.insert({std::min(e.a, e.b), std::max(e.a, e.b)});
    for (const Face& f : m_mesh.faces) {
      const int n = int(f.v.size());
      for (int k = 0; k < n; ++k) {
        const int a = f.v[size_t(k)], b = f.v[size_t((k + 1) % n)];
        if (m_selV.count(a) && m_selV.count(b)) edges.insert({std::min(a, b), std::max(a, b)});
      }
    }
    if (edges.empty()) return say("Collapse: select edges or faces");
    for (const auto& e : edges) {
      Vec3 c{{0, 0, 0}};
      for (int vi : {e.first, e.second})
        for (int k = 0; k < 3; ++k) c[k] += m_mesh.verts[size_t(vi)].p[k];
      for (int k = 0; k < 3; ++k) c[k] = clean(c[k] / 2);
      groups.push_back({{e.first, e.second}, c});
    }
  }
  if (groups.empty()) return say("Collapse: select edges or faces");
  // the mirrored copies, found by their reflected positions before anything moves
  if (mirrorOn()) {
    const std::set<int> ev = editableVerts();
    const VertIndex idx = vertIndex(m_mesh, &ev);
    const std::vector<std::pair<std::set<int>, Vec3>> main = groups;
    for (const Reflection& r : mirrorRefls()) {
      for (const auto& g : main) {
        std::set<int> ms;
        for (int vi : g.first)
          if (const std::vector<int>* at = vertsAt(idx, reflect(m_mesh.verts[size_t(vi)].p, r)))
            ms.insert(at->begin(), at->end());
        if (ms.size() >= 2) groups.push_back({ms, reflect(g.second, r)});
      }
    }
  }
  collapseVerts(m_mesh, groups);
  // select what the collapses landed on
  m_selV.clear();
  m_selF.clear();
  {
    const VertIndex idx = vertIndex(m_mesh);
    for (const auto& g : groups)
      if (const std::vector<int>* at = vertsAt(idx, g.second)) m_selV.insert((*at)[0]);
  }
  changed("Collapse Edges and Faces");
}

void Editor::opFill()
{
  if (m_objMode) return say("Make face / edge works in Edit Mode (Tab)");
  if (m_mode == SelectMode::Face) return say("Make face / edge: select vertices or edges (vertex / edge select mode)");
  if (m_selV.size() == 2) {
    const int a = *m_selV.begin(), b = *std::next(m_selV.begin());
    if (addEdge(m_mesh, a, b) < 0) return say("Make edge: these vertices are already joined");
    if (mirrorOn()) {
      std::vector<MirrorPair> pairs;
      std::vector<MirrorLock> lock;
      mirrorPairs(m_mesh, {{a, m_mesh.verts[a].p}, {b, m_mesh.verts[b].p}}, mirrorRefls(), nullptr, pairs, lock);
      std::map<Reflection, std::vector<int>> byR;
      for (const MirrorPair& pr : pairs) byR[pr.r].push_back(pr.to);
      for (const auto& g : byR)
        if (g.second.size() == 2) addEdge(m_mesh, g.second[0], g.second[1]);
    }
    say("Edge created");
    changed("Make Edge");
    return;
  }
  if (m_selV.size() < 2) return say("F: select 2 vertices for an edge, 3+ for a face");
  const Vec3 toward = camera().F;
  const int fi = fillFace(m_mesh, m_selV, &toward);
  if (fi < 0) return say("Make face: vertices are collinear");
  for (const Face& f : m_mesh.faces) {
    if (!f.obj || &f == &m_mesh.faces[fi]) continue;
    bool touch = false;
    for (int vi : f.v)
      if (m_selV.count(vi)) touch = true;
    if (touch) {
      m_mesh.faces[fi].obj = f.obj;
      break;
    }
  }
  if (!m_mesh.faces[fi].obj) newObject(m_mesh, {fi}, "Object");
  autoUV(m_mesh, {fi}, density(), std::max(1, m_tw), std::max(1, m_th));
  if (mirrorOn()) {
    std::vector<MovedVert> list;
    for (int vi : m_selV) list.push_back({vi, m_mesh.verts[vi].p});
    std::vector<MirrorPair> pairs;
    std::vector<MirrorLock> lock;
    mirrorPairs(m_mesh, list, mirrorRefls(), nullptr, pairs, lock);
    std::map<Reflection, std::set<int>> byR;
    for (const MirrorPair& pr : pairs) byR[pr.r].insert(pr.to);
    for (const auto& g : byR) {
      if (g.second.size() != list.size()) continue;
      const Vec3 tw = reflectDir(toward, g.first);
      const int mfi = fillFace(m_mesh, g.second, &tw);
      if (mfi < 0) continue;
      const Vec3 nf = faceNormal(m_mesh, m_mesh.faces[fi]), nm = faceNormal(m_mesh, m_mesh.faces[mfi]);
      if (dot(reflectDir(nf, g.first), nm) < 0) flipFace(m_mesh.faces[mfi]);
      for (const Face& f : m_mesh.faces) {
        if (!f.obj || &f == &m_mesh.faces[mfi]) continue;
        bool touch = false;
        for (int vi : f.v)
          if (g.second.count(vi)) touch = true;
        if (touch) {
          m_mesh.faces[mfi].obj = f.obj;
          break;
        }
      }
      if (!m_mesh.faces[mfi].obj) m_mesh.faces[mfi].obj = m_mesh.faces[fi].obj;
      autoUV(m_mesh, {mfi}, density(), std::max(1, m_tw), std::max(1, m_th));
    }
  }
  say("Face created");
  changed("Make Face");
}

void Editor::opFlip()
{
  const std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Flip: select faces");
  for (int fi : mirrorFacesOf(tf)) flipFace(m_mesh.faces[fi]);
  for (int fi : tf) flipFace(m_mesh.faces[fi]);
  changed("Flip Faces");
}

void Editor::opRecalcNormals(bool outside)
{
  std::set<int> tf;
  if (m_objMode) {
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
      if (m_selObj.count(m_mesh.faces[fi].obj)) tf.insert(fi);
  }
  else
    tf = targetFaces();
  if (tf.empty()) return say(outside ? "Normals Outside: select faces" : "Normals Inside: select faces");
  const std::set<int> mf = mirrorFacesOf(tf);
  tf.insert(mf.begin(), mf.end());
  const int n = recalcNormals(m_mesh, tf, outside);
  say(std::to_string(n) + (n == 1 ? " face" : " faces") + " flipped, normals " + (outside ? "outside" : "inside"));
  if (n > 0) changed(outside ? "Recalculate Normals Outside" : "Recalculate Normals Inside");
}

void Editor::opDoubleSided()
{
  const std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Double-sided: select faces");
  bool any = false;
  for (int fi : tf)
    if (!m_mesh.faces[fi].doubleSided) any = true;
  for (int fi : mirrorFacesOf(tf)) m_mesh.faces[fi].doubleSided = any;
  for (int fi : tf) m_mesh.faces[fi].doubleSided = any;
  say(any ? "Faces are double-sided" : "Faces are single-sided");
  changed("Double-sided");
}

void Editor::opShade(int how)
{
  std::set<int> tf;
  if (m_objMode) {
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
      if (m_selObj.count(m_mesh.faces[size_t(fi)].obj)) tf.insert(fi);
    for (int o : m_selObj) {
      if (how == 2) m_mesh.autoSmooth[o] = 30;
      else m_mesh.autoSmooth.erase(o);
    }
  }
  else {
    tf = targetFaces();
    for (int fi : mirrorFacesOf(tf)) m_mesh.faces[size_t(fi)].smooth = how != 0;
  }
  if (tf.empty()) return say(m_objMode ? "Shade: select objects" : "Shade: select faces");
  for (int fi : tf) m_mesh.faces[size_t(fi)].smooth = how != 0;
  const char* name = how == 0 ? "Shade Flat" : how == 1 ? "Shade Smooth" : "Shade Auto Smooth";
  say(name);
  changed(name);
}

void Editor::opWeld()
{
  const int n = weld(m_mesh, weldDist);
  m_selV.clear();
  m_selF.clear();
  say(fmt("Welded %g vertices", n));
  changed("Weld");
}

void Editor::opRotate90(int sign)
{
  if (!needSelection()) return;
  const std::set<int> vs = selVerts();
  const Vec3 c = pivotOf(vs);
  Vec3 R, U, F;
  axesOfView(R, U, F);
  std::vector<MovedVert> moved;
  for (int vi : vs) {
    moved.push_back({vi, m_mesh.verts[vi].p});
    m_mesh.verts[vi].p = rotatePoint(m_mesh.verts[vi].p, c, F, sign * kPi / 2);
  }
  turnObjectAxes(std::map<int, std::array<Vec3, 3>>(m_mesh.objAxes), F, sign * kPi / 2);
  moveChildren([&](const Vec3& p) { return rotatePoint(p, c, F, sign * kPi / 2); }, vs);
  mirrorFollow(moved);
  changed("Rotate");
}

void Editor::opMirror()
{
  if (!needSelection()) return;
  const std::set<int> vs = selVerts();
  const Vec3 c = pivotOf(vs);
  Vec3 R, U, F;
  axesOfView(R, U, F);
  for (int vi : vs) {
    Vec3& p = m_mesh.verts[vi].p;
    const double d = dot(sub(p, c), R);
    for (int i = 0; i < 3; ++i) p[i] = clean(p[i] - 2 * d * R[i]);
  }
  for (Face& f : m_mesh.faces) {
    bool all = true;
    for (int vi : f.v)
      if (!vs.count(vi)) all = false;
    if (all) flipFace(f);
  }
  changed("Mirror");
}

void Editor::opBisectMirror()
{
  if (!mirrorOn()) return say("Bisect: turn Mirror on first (X / Y / Z)");
  if (m_objMode) return say("Bisect works in Edit Mode (Tab)");
  // the plane of the axis last used in the sidebar (or the first mirror plane)
  MirrorPlane pl = mirrorPlanes().front();
  for (const MirrorPlane& p : mirrorPlanes()) {
    const int axis = mirror.last == 2 ? 1 : mirror.last;
    if (p.axis == axis) pl = p;
  }
  const int cut = bisectPlane(m_mesh, pl, [this](int f) { return isEditable(f); });
  if (!cut) return say("Bisect: no faces cross the mirror plane");
  say("Bisected at the mirror plane: " + std::to_string(cut) + (cut == 1 ? " face cut" : " faces cut") + ", filled");
  changed("Bisect Mirror");
}

void Editor::opJoin()
{
  if (!m_objMode) return say("Join works in Object Mode (Tab)");
  if (m_selObj.size() < 2) return say("Join: select 2 or more objects (Shift+click)");
  const int a = m_selObj.count(m_activeObj) ? m_activeObj : *m_selObj.begin();
  for (Face& f : m_mesh.faces)
    if (m_selObj.count(f.obj)) f.obj = a;
  // the joined objects are gone: their children go under the result
  std::set<int> gone = m_selObj;
  gone.erase(a);
  dropObjectData(m_mesh, gone, a);
  m_activeObj = a;
  m_selF = facesOfObjects({a});
  say("Joined into " + objName(a));
  changed("Join");
}

void Editor::opSeparate()
{
  if (m_objMode) return opJoin();
  const std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Separate: select faces");
  const int src = m_mesh.faces[*tf.begin()].obj;
  const int id = separate(m_mesh, tf, objName(src));
  m_selV.clear();
  m_selF.clear();
  say("Separated into " + objName(id));
  changed("Separate");
}

void Editor::opLinked()
{
  const int fi = m_mx >= 0 ? pickFace(m_mx, m_my) : -1;
  std::set<int> start;
  if (fi >= 0)
    start.insert(m_mesh.faces[fi].v.begin(), m_mesh.faces[fi].v.end());
  else
    start = selVerts();
  if (start.empty()) return say("Linked: select something first");
  std::set<int> verts, faces;
  linkedVerts(m_mesh, start, verts, faces);
  if (m_mode != SelectMode::Face && !m_objMode)
    m_selV.insert(verts.begin(), verts.end());
  else {
    m_selF.insert(faces.begin(), faces.end());
    if (m_objMode && fi >= 0) m_activeObj = m_mesh.faces[fi].obj;
  }
  changed();
}

void Editor::selectLoopAt(double x, double y, bool ring, bool toggle)
{
  const FaceFilter ok = [this](int f) { return isEditable(f); };
  const bool faceMode = m_mode == SelectMode::Face;
  int fi = -1, j = -1, a = -1, b = -1;
  if (edgeAt(x, y, fi, j)) {
    const auto& fv = m_mesh.faces[fi].v;
    a = fv[j];
    b = fv[(j + 1) % 4];
  }
  else if ((faceMode || ring) || !pickEdge(x, y, a, b))
    return say(faceMode || ring ? "Select Loop: click on a quad, near the edge the loop goes to"
                                : "Select Loop: click on an edge");
  std::set<int> hit;
  if (faceMode || ring) {
    const std::optional<Ring> r = loopRing(m_mesh, fi, j, ok);
    if (!r) return say("Select Loop: no quads to go through");
    for (const RingFace& rf : r->faces) {
      if (faceMode) hit.insert(rf.face);
      else hit.insert({rf.s, rf.e, rf.s2, rf.e2});
    }
  }
  else
    hit = edgeLoop(m_mesh, a, b, ok);
  applyClickSelection(hit, toggle);
  say(std::string(faceMode ? "Face loop: " : ring ? "Edge ring: " : "Edge loop: ") +
      std::to_string(hit.size()) + (faceMode ? " face(s)" : " vertices"));
  changed();
}

void Editor::opSelectLoops(bool ring)
{
  if (m_objMode || m_mode == SelectMode::Face) return say("Select Loops: use the vertex or edge select mode");
  const FaceFilter ok = [this](int f) { return isEditable(f); };
  std::set<int> add;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    if (!isEditable(fi)) continue;
    const auto& fv = m_mesh.faces[fi].v;
    for (size_t k = 0; k < fv.size(); ++k) {
      const int a = fv[k], b = fv[(k + 1) % fv.size()];
      if (!m_selV.count(a) || !m_selV.count(b)) continue;
      if (!ring) {
        const std::set<int> loop = edgeLoop(m_mesh, a, b, ok);
        add.insert(loop.begin(), loop.end());
      }
      else if (fv.size() == 4) {
        if (const std::optional<Ring> r = loopRing(m_mesh, fi, int(k), ok))
          for (const RingFace& rf : r->faces) add.insert({rf.s, rf.e, rf.s2, rf.e2});
      }
    }
  }
  if (add.empty()) return say("Select Loops: select an edge first");
  m_selV.insert(add.begin(), add.end());
  say(std::string(ring ? "Edge rings" : "Edge loops") + ": " + std::to_string(m_selV.size()) + " vertices selected");
  changed();
}

void Editor::opNudge(int dx, int dy)
{
  if (!needSelection()) return;
  Vec3 R, U, F;
  axesOfView(R, U, F);
  std::vector<MovedVert> moved;
  for (int vi : selVerts()) {
    Vec3& p = m_mesh.verts[vi].p;
    moved.push_back({vi, p});
    for (int i = 0; i < 3; ++i) p[i] = clean(p[i] + (R[i] * dx + U[i] * dy) * grid);
  }
  mirrorFollow(moved);
  changed("Nudge");
}

void Editor::opAutoUV(int gap)
{
  if (m_mesh.faces.empty()) return;
  const int tw = std::max(1, m_tw), th = std::max(1, m_th);
  std::vector<int> all;
  std::vector<std::vector<UV>> oldUV;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    all.push_back(fi);
    oldUV.push_back(m_mesh.faces[fi].uv);
  }
  Mesh work = m_mesh;
  if (fitUnwrap(work, all, tw, th, gap) == 0) return say("Auto UV: the model does not fit this texture");
  m_mesh = std::move(work);
  m_dirty = true;
  std::string text = serialize(m_mesh);
  m_saved = text;
  say("Auto UV");
  if (onCommit) {
    Commit c;
    c.text = std::move(text);
    c.label = "Auto UV";
    c.remap = true;
    c.oldUV = std::move(oldUV);
    onCommit(c);
  }
}

void Editor::opUnwrap()
{
  std::set<int> tf = targetFaces();
  std::vector<int> l(tf.begin(), tf.end());
  if (l.empty())
    for (int i = 0; i < int(m_mesh.faces.size()); ++i) l.push_back(i);
  if (l.empty()) return;
  const double s = unwrap(m_mesh, l, density(), std::max(1, m_tw), std::max(1, m_th));
  if (s > 0) say(fmt("Unwrapped %g faces at %.1f px/unit", double(l.size()), s));
  else say("Unwrap: does not fit — enlarge the texture (Sprite > Canvas Size)");
  changed("Unwrap");
}

void Editor::opProject()
{
  const std::set<int> tf = targetFaces();
  if (tf.empty()) return say("Project: select faces");
  const RenderCamera cam = camera();
  projectUV(m_mesh, std::vector<int>(tf.begin(), tf.end()), cam.R, cam.U, density());
  say("Projected UVs from the 3D view");
  changed("Project UVs");
}

void Editor::opUV(int kind, double factor)
{
  std::vector<UV*> pts;
  for (int fi : targetFaces())
    for (UV& t : m_mesh.faces[fi].uv) pts.push_back(&t);
  if (pts.empty()) return say("UV: select faces");
  const UVTransform k = kind == 0 ? UVTransform::Rotate : kind == 1 ? UVTransform::FlipU
                      : kind == 2 ? UVTransform::FlipV : UVTransform::Scale;
  transformUV(pts, k, factor);
  changed("UV Transform");
}

// ===== gizmo =====

void Editor::setGizmo(GizmoMode mode)
{
  gizmo = mode;
  m_gzHot.clear();
  static const char* names[] = {"Move", "Rotate", "Scale", "Transform", "Off"};
  say(std::string("Gizmo: ") + names[int(mode)] + "   (T: next gizmo)");
}

void Editor::cycleGizmo()
{
  setGizmo(GizmoMode((int(gizmo) + 1) % 5));
}

void Editor::setOrientation(Orientation o)
{
  orientation = o;
  say(std::string("Transform Orientation: ") + orientationName(o) + " (" + orientationTip(o) + ")");
  m_dirty = true;
}

Axes Editor::orientAxes(Orientation o) const
{
  return orientAxesOf(o, m_mesh);
}

Axes Editor::orientAxesOf(Orientation o, const Mesh& m) const
{
  // Pose Mode: Local, Gimbal and Parent follow the posed bone / object
  if (m_animMode == AnimMode::Pose || m_animMode == AnimMode::Weight || m_animMode == AnimMode::Bones)
    if (const std::optional<Axes> a = animOrientAxes(o)) return *a;
  // a selected camera: its own axes, as an object's
  if (const std::optional<Axes> a = cameraAxesFor(o)) return *a;
  switch (o) {
    case Orientation::View: {
      const RenderCamera cam = camera();
      return cleanAxes(Axes{cam.R, cam.U, cam.F}).value_or(kGlobalAxes);
    }
    case Orientation::Cursor:
      return cleanAxes(cursorAxes(cursorRot)).value_or(kGlobalAxes);
    case Orientation::Normal:
      if (!m_objMode) {
        std::set<int> vs;
        for (int v : selVerts())
          if (v < int(m.verts.size())) vs.insert(v);
        return meshNormalAxes(m, vs).value_or(kGlobalAxes);
      }
      // Object Mode: as Local
      [[fallthrough]];
    case Orientation::Local:
    case Orientation::Gimbal: {
      // the active object's own axes: they turned with it when it was rotated
      int obj = m_activeObj;
      if (!m_objMode && !m_editObjs.empty() && !m_editObjs.count(obj)) obj = *m_editObjs.begin();
      return objectAxes(obj).value_or(kGlobalAxes);
    }
    case Orientation::Parent: {
      // the axes of the active object's parent (none: the world's)
      const auto& objs = model().anim.objs;
      const auto it = objs.find(m_activeObj);
      if (it == objs.end() || it->second.parent <= 0) return kGlobalAxes;
      return objectAxes(it->second.parent).value_or(kGlobalAxes);
    }
    default:
      return kGlobalAxes;
  }
}

// ===== mirror =====

std::vector<MirrorPlane> Editor::mirrorPlanes() const
{
  std::vector<MirrorPlane> out;
  // X is the model x, Y the model z (its offset goes the other way), Z the model y
  if (mirror.a == 0) out.push_back({0, mirror.off[0]});
  else if (mirror.a == 1) out.push_back({2, -mirror.off[1]});
  if (mirror.z) out.push_back({1, mirror.off[2]});
  return out;
}

std::vector<Reflection> Editor::mirrorRefls() const
{
  return mirrorSets(mirrorPlanes());
}

void Editor::mirrorClick(bool zButton)
{
  Mirror& m = mirror;
  if (!zButton) {
    m.a = m.a < 0 ? 0 : m.a == 0 ? 1 : -1;
    if (m.a >= 0) m.last = m.a;
    else if (m.z) m.last = 2;
  }
  else {
    m.z = !m.z;
    if (m.z) m.last = 2;
    else if (m.a >= 0) m.last = m.a;
  }
  std::string names;
  if (m.a >= 0) names = m.a == 0 ? "X" : "Y";
  if (m.z) names += names.empty() ? "Z" : " + Z";
  say(names.empty() ? "Mirror off" : "Mirror " + names + ": modeling is mirrored");
  m_dirty = true;
}

void Editor::setMirrorOffset(double units)
{
  if (!(units == units)) return;
  mirror.off[mirror.last] = clean(std::max(-1000.0, std::min(1000.0, units)));
  say(mirrorOffsetText());
  m_dirty = true;
}

std::string Editor::mirrorOffsetText() const
{
  const char* names[] = {"X", "Y", "Z"};
  return std::string(names[mirror.last]) + fmt(" offset %g", clean(mirror.off[mirror.last] * kGridShown));
}

std::vector<std::pair<Reflection, std::set<int>>> Editor::mirrorFacesBy(const std::set<int>& fset) const
{
  std::vector<std::pair<Reflection, std::set<int>>> out;
  if (!mirrorOn() || fset.empty()) return out;
  std::set<int> seen;
  for (const Reflection& r : mirrorRefls()) {
    std::set<int> set;
    for (int fi : mirrorFaces(m_mesh, fset, {r}, [this](int f) { return isEditable(f); }))
      if (seen.insert(fi).second) set.insert(fi);
    if (!set.empty()) out.push_back({r, set});
  }
  return out;
}

std::set<int> Editor::mirrorFacesOf(const std::set<int>& fset) const
{
  std::set<int> all;
  for (const auto& g : mirrorFacesBy(fset)) all.insert(g.second.begin(), g.second.end());
  return all;
}

void Editor::mirrorFollow(const std::vector<MovedVert>& moved, const std::set<int>* cands)
{
  if (!mirrorOn() || moved.empty()) return;
  std::set<int> ev;
  if (!cands && !m_objMode && !m_editObjs.empty()) {
    ev = editableVerts();
    cands = &ev;
  }
  std::vector<MirrorPair> pairs;
  std::vector<MirrorLock> lock;
  mirrorPairs(m_mesh, moved, mirrorRefls(), cands, pairs, lock);
  applyMirror(m_mesh, pairs, lock, mirror.merge, mirror.clip);
}

void Editor::mirrorDrag(Drag& d)
{
  // the Mirror modifier's Clipping
  if (!m_objMode && !d.list.empty() && !model().modifiers.empty()) {
    std::vector<int> vs;
    std::vector<Vec3> before;
    for (const Moved& e : d.list) {
      vs.push_back(e.v);
      before.push_back(e.p);
    }
    clipToMirror(m_mesh, vs, before);
  }
  if (!mirrorOn() || d.list.empty()) return;
  if (!d.mirInit) {
    d.mirInit = true;
    std::vector<MovedVert> list;
    for (const Moved& e : d.list) list.push_back({e.v, e.p});
    std::set<int> ev;
    const std::set<int>* cands = nullptr;
    if (!m_mirCands.empty()) cands = &m_mirCands;
    else if (!m_objMode && !m_editObjs.empty()) {
      ev = editableVerts();
      cands = &ev;
    }
    mirrorPairs(d.snap, list, mirrorRefls(), cands, d.mirPairs, d.mirLock);
  }
  applyMirror(m_mesh, d.mirPairs, d.mirLock, mirror.merge, mirror.clip);
}

void Editor::drawMirror(Canvas& cv) const
{
  if (!mirrorOn()) return;
  const Mesh& m = m_mesh;
  const uint32_t c = rgba(0, 0, 255);
  // on the floor: a line for each vertical plane, the outline of a horizontal one
  Vec3 lo, hi;
  const bool any = bounds(m, lo, hi);
  const double fy = any ? std::min(0.0, lo[1]) : 0;
  double S = kStage;
  if (any)
    S = std::max({S, std::abs(lo[0]) + 0.25, std::abs(hi[0]) + 0.25, std::abs(lo[2]) + 0.25, std::abs(hi[2]) + 0.25});
  double x1, y1, i1, x2, y2, i2;
  for (const MirrorPlane& pl : mirrorPlanes()) {
    if (pl.axis == 1) {
      const Vec3 q[4] = {{{-S, pl.c, -S}}, {{S, pl.c, -S}}, {{S, pl.c, S}}, {{-S, pl.c, S}}};
      for (int k = 0; k < 4; ++k)
        if (segment(q[k], q[(k + 1) % 4], x1, y1, i1, x2, y2, i2)) cv.line(x1, y1, x2, y2, c);
    }
    else {
      const int b = 2 - pl.axis;
      Vec3 A{{0, fy, 0}}, B{{0, fy, 0}};
      A[pl.axis] = B[pl.axis] = pl.c;
      A[b] = -S;
      B[b] = S;
      if (segment(A, B, x1, y1, i1, x2, y2, i2)) cv.line(x1, y1, x2, y2, c);
    }
  }
  // where the planes cut the model
  for (const MirrorPlane& pl : mirrorPlanes()) {
    const int a = pl.axis;
    for (const Face& f : m.faces) {
      const size_t n = f.v.size();
      std::vector<Vec3> cut;
      for (size_t i = 0; i < n; ++i) {
        const Vec3& p = m.verts[f.v[i]].p;
        const Vec3& q = m.verts[f.v[(i + 1) % n]].p;
        const double sp = p[a] - pl.c, sq = q[a] - pl.c;
        if ((sp < 0) != (sq < 0)) {
          const double t = sp / (sp - sq);
          cut.push_back({{p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t, p[2] + (q[2] - p[2]) * t}});
        }
      }
      for (size_t k = 0; k + 1 < cut.size(); k += 2) depthLine(cv, cut[k], cut[k + 1], c, 0);
    }
  }
}

bool Editor::gizmoFrame(GizmoFrame& g) const
{
  if (tool != ToolAction::Model || m_loop.active || gizmo == GizmoMode::Off) return false;
  Vec3 c;
  if (m_animMode != AnimMode::None) {
    // Pose Mode: the selected bones and objects; Bone Edit: the selected joints.
    // A selected camera with nothing posing takes the gizmo instead (its center).
    if (m_animMode == AnimMode::Weight || m_drag.type != DragType::None) return false;
    if (m_ad.on && !m_ad.gizmo) return false;
    if (!cameraGizmoCenter(c) && !animGizmoCenter(c)) return false;
  }
  else {
    if (m_drag.type != DragType::None && !m_drag.gizmo) return false;
    if (m_drag.gizmo && m_drag.gizmoCenter)
      c = *m_drag.gizmoCenter;
    else if (cameraGizmoCenter(c)) {
    }
    else {
      const std::set<int> vs = selVerts();
      if (vs.empty() && !armXform()) return false;
      c = xformPivot(vs);
    }
  }
  const RenderCamera cam = camera();
  const Projected p = project(cam, c);
  if (!p.ok) return false;
  g.c = c;
  g.x = p.x;
  g.y = p.y;
  g.wpp = cam.persp ? p.zc / cam.k : 1 / cam.k;
  g.toCam = cam.persp ? normalize(sub(cam.pos, c)) : cam.F;
  const Axes ax = m_drag.gizmo && m_drag.frame ? *m_drag.frame
                : m_ad.on && m_ad.frame      ? *m_ad.frame
                : m_cd.on && m_cd.frame      ? *m_cd.frame
                                             : orientAxes(orientation);
  for (int i = 0; i < 3; ++i) {
    GizmoAxis& e = g.axes[i];
    e.a = ax[i];
    e.col = kGzAxes[i].col;
    const Projected q = project(cam, add(c, mul(e.a, g.wpp * kGzLen)));
    if (q.ok) {
      const double dx = q.x - g.x, dy = q.y - g.y, l = std::sqrt(dx * dx + dy * dy);
      if (l > 1e-6) {
        e.dx = dx / l;
        e.dy = dy / l;
        e.vis = std::min(1.0, l / kGzLen);
      }
    }
  }
  return true;
}

bool Editor::gizmoAt(double& x, double& y, Axes& axes) const
{
  GizmoFrame g;
  if (!gizmoFrame(g)) return false;
  x = g.x;
  y = g.y;
  axes = Axes{g.axes[0].a, g.axes[1].a, g.axes[2].a};
  return true;
}

std::vector<Editor::GizmoElement> Editor::gizmoElements(const GizmoFrame& g) const
{
  std::vector<GizmoElement> els;
  const bool moveOn = gizmo == GizmoMode::Move || gizmo == GizmoMode::All;
  const bool rotOn = gizmo == GizmoMode::Rotate || gizmo == GizmoMode::All;
  const bool scaleOn = gizmo == GizmoMode::Scale || gizmo == GizmoMode::All;
  auto el = [&](Handle k, const std::string& key, int axis = -1) {
    GizmoElement e;
    e.kind = k;
    e.key = key;
    e.axis = axis;
    return e;
  };
  if (moveOn) els.push_back(el(Handle::Free, "free"));
  else if (scaleOn) els.push_back(el(Handle::UScale, "uscale"));
  for (int i = 0; i < 3; ++i) {
    const GizmoAxis& a = g.axes[i];
    if (a.vis < 0.2) continue;
    if (moveOn) {
      GizmoElement e = el(Handle::Move, "m" + std::to_string(i), i);
      e.len = kGzLen * a.vis;
      els.push_back(e);
    }
    if (scaleOn) {
      GizmoElement e = el(Handle::Scale, "s" + std::to_string(i), i);
      const double len = (gizmo == GizmoMode::All ? kGzLen * 0.62 : kGzLen) * a.vis;
      e.x = g.x + a.dx * len;
      e.y = g.y + a.dy * len;
      els.push_back(e);
    }
  }
  if (moveOn)
    for (int k = 0; k < 3; ++k) {
      const GizmoAxis& a = g.axes[(k + 1) % 3];
      const GizmoAxis& b = g.axes[(k + 2) % 3];
      if (a.vis >= 0.25 && b.vis >= 0.25) {
        GizmoElement e = el(Handle::Plane, "p" + std::to_string(k), k);
        const double q = kGzLen * 0.3;
        e.x = g.x + (a.dx * a.vis + b.dx * b.vis) * q;
        e.y = g.y + (a.dy * a.vis + b.dy * b.vis) * q;
        els.push_back(e);
      }
    }
  if (rotOn) {
    const RenderCamera cam = camera();
    for (int i = 0; i < 3; ++i) {
      GizmoElement e = el(Handle::Rot, "r" + std::to_string(i), i);
      const Vec3& u = g.axes[(i + 1) % 3].a;
      const Vec3& w = g.axes[(i + 2) % 3].a;
      const double rw = g.wpp * kGzRing;
      for (int k = 0; k <= 48; ++k) {
        const double t = 2 * kPi * k / 48, cs = std::cos(t), sn = std::sin(t);
        const Vec3 o = add(mul(u, cs), mul(w, sn));
        const Projected q = project(cam, add(g.c, mul(o, rw)));
        e.pts.push_back({{q.ok ? q.x : NAN, q.ok ? q.y : NAN, dot(o, g.toCam) >= -0.02 ? 1.0 : 0.0}});
      }
      els.push_back(e);
    }
    els.push_back(el(Handle::RotView, "rv"));
  }
  return els;
}

bool Editor::gizmoHit(double x, double y, GizmoElement& out, GizmoFrame& g) const
{
  if (!gizmoFrame(g)) return false;
  double bd = kGzHit;
  bool found = false;
  auto tryEl = [&](const GizmoElement& e, double dist) {
    if (dist < bd) {
      bd = dist;
      out = e;
      found = true;
    }
  };
  const double dc = std::sqrt((x - g.x) * (x - g.x) + (y - g.y) * (y - g.y));
  for (const GizmoElement& e : gizmoElements(g)) {
    switch (e.kind) {
      case Handle::Free:
      case Handle::UScale: tryEl(e, dc - 9); break;
      case Handle::Scale:
      case Handle::Plane: tryEl(e, std::max(std::abs(x - e.x), std::abs(y - e.y)) - 5); break;
      case Handle::Move: {
        const GizmoAxis& a = g.axes[e.axis];
        tryEl(e, distSeg(x, y, g.x + a.dx * 12, g.y + a.dy * 12, g.x + a.dx * (e.len + 8),
                         g.y + a.dy * (e.len + 8)) - 1);
        break;
      }
      case Handle::Rot:
        for (size_t n = 0; n + 1 < e.pts.size(); ++n) {
          const auto& p = e.pts[n];
          const auto& q = e.pts[n + 1];
          if (std::isfinite(p[0]) && std::isfinite(q[0]) && p[2] > 0 && q[2] > 0)
            tryEl(e, distSeg(x, y, p[0], p[1], q[0], q[1]));
        }
        break;
      case Handle::RotView: tryEl(e, std::abs(dc - kGzViewRing)); break;
    }
  }
  return found;
}

bool Editor::gizmoBegin(const MouseEvent& ev)
{
  GizmoElement e;
  GizmoFrame g;
  if (!gizmoHit(ev.x, ev.y, e, g)) return false;
  if (m_animMode != AnimMode::None) {
    // Pose Mode with a camera selected (nothing posing): its gizmo drags it
    Vec3 camC;
    if (cameraGizmoCenter(camC)) {
      std::optional<Vec3> ax;
      if (e.axis >= 0) ax = g.axes[e.axis].a;
      m_gzHot = e.key;
      return cameraGizmoBegin(int(e.kind), ax, ev.x, ev.y);
    }
    return animGizmoBegin(e, g, ev);
  }
  const Vec3 A = e.axis >= 0 ? g.axes[e.axis].a : Vec3{{0, 0, 0}};
  Vec3 camC;
  if (cameraGizmoCenter(camC)) {
    std::optional<Vec3> ax;
    if (e.axis >= 0) ax = A;
    m_gzHot = e.key;
    return cameraGizmoBegin(int(e.kind), ax, ev.x, ev.y);
  }
  if (e.kind == Handle::Move || e.kind == Handle::Plane || e.kind == Handle::Free) {
    startMove(ev.x, ev.y, false, false);
    m_drag.P0 = g.c;
    if (e.kind == Handle::Move) m_drag.axis = A;
    else if (e.kind == Handle::Plane) m_drag.N = A;
  }
  else {
    const std::set<int> vs = selVerts();
    Drag d;
    const bool scale = e.kind == Handle::Scale || e.kind == Handle::UScale;
    d.type = scale ? DragType::Scale : DragType::Rotate;
    d.x0 = d.x1 = ev.x;
    d.y0 = d.y1 = ev.y;
    d.px = g.x;
    d.py = g.y;
    d.center = g.c;
    d.gizmoCenter = g.c;
    if (e.kind == Handle::RotView) d.axis = camera().F;
    else if (e.kind != Handle::UScale) d.axis = A;
    for (int vi : vs) d.list.push_back({vi, m_mesh.verts[vi].p});
    addArmJoints(d);
    d.snap = m_mesh;
    d.selV = m_selV;
    d.selF = m_selF;
    m_drag = std::move(d);
  }
  m_drag.gizmo = true;
  m_drag.gizmoKey = e.key;
  m_drag.frame = Axes{g.axes[0].a, g.axes[1].a, g.axes[2].a};
  if (e.axis >= 0 && e.kind != Handle::Plane)
    m_drag.axisKey = orientation == Orientation::Global
                       ? std::string(kGzAxes[e.axis].name)
                       : std::string(orientationName(orientation)) + " " + kGzAxes[e.axis].name;
  m_gzHot = e.key;
  return true;
}

void Editor::gizmoCancel()
{
  if (!m_drag.gizmo) return;
  Drag d = std::move(m_drag);
  m_drag = Drag();
  if (d.started) {
    m_mesh = std::move(d.snap);
    m_dirty = true;
  }
  say("Cancelled");
}

void Editor::drawGizmo(Canvas& cv) const
{
  GizmoFrame g;
  if (!gizmoFrame(g)) return;
  const bool dragging = m_drag.gizmo || m_ad.gizmo;
  const std::string dragKey = m_drag.gizmo ? m_drag.gizmoKey : m_ad.gizmoKey;
  const std::string hot = dragging ? dragKey : m_gzHot;
  for (const GizmoElement& e : gizmoElements(g)) {
    if (dragging && e.key != dragKey) continue;
    const bool isHot = e.key == hot;
    const GizmoAxis* a = e.axis >= 0 ? &g.axes[e.axis] : nullptr;
    const uint32_t c = isHot ? col::gzHot : a ? a->col : col::gzWhite;
    switch (e.kind) {
      case Handle::Free:
      case Handle::UScale:
        cv.circle(g.x, g.y, 7, col::gzDark, 3);
        cv.circle(g.x, g.y, 7, isHot ? col::gzHot : col::gzWhite);
        break;
      case Handle::Move: {
        const double x0 = g.x + a->dx * 12, y0 = g.y + a->dy * 12;
        const double x1 = g.x + a->dx * e.len, y1 = g.y + a->dy * e.len;
        cv.line(x0, y0, x1, y1, c, 2);
        const double nx = -a->dy * 4, ny = a->dx * 4;
        cv.fillPolygon({x1 + a->dx * 10, x1 + nx, x1 - nx}, {y1 + a->dy * 10, y1 + ny, y1 - ny}, c);
        break;
      }
      case Handle::Scale:
        if (gizmo != GizmoMode::All) cv.line(g.x + a->dx * 12, g.y + a->dy * 12, e.x, e.y, c, 2);
        cv.fillRect(int(std::floor(e.x)) - 4, int(std::floor(e.y)) - 4, 9, 9, col::gzDark);
        cv.fillRect(int(std::floor(e.x)) - 3, int(std::floor(e.y)) - 3, 7, 7, c);
        break;
      case Handle::Plane:
        cv.fillRect(int(std::floor(e.x)) - 3, int(std::floor(e.y)) - 3, 7, 7,
                    isHot ? col::gzHot : withAlpha(a->col, 190));
        break;
      case Handle::Rot:
        for (size_t n = 0; n + 1 < e.pts.size(); ++n) {
          const auto& p = e.pts[n];
          const auto& q = e.pts[n + 1];
          if (std::isfinite(p[0]) && std::isfinite(q[0]) && p[2] > 0 && q[2] > 0)
            cv.line(p[0], p[1], q[0], q[1], c, 2);
        }
        break;
      case Handle::RotView:
        cv.circle(g.x, g.y, kGzViewRing, isHot ? col::gzHot : col::gzWhite);
        break;
    }
  }
}

void Editor::drawCursor(Canvas& cv) const
{
  if (tool != ToolAction::Model) return;
  double x, y;
  if (!toScreen(cursor3d, x, y)) return;
  x = std::floor(x) + 0.5;
  y = std::floor(y) + 0.5;
  const int n = 16;
  for (int k = 0; k < n; ++k) {
    const double t0 = 2 * kPi * k / n, t1 = 2 * kPi * (k + 1) / n;
    cv.line(x + std::cos(t0) * 9, y + std::sin(t0) * 9, x + std::cos(t1) * 9, y + std::sin(t1) * 9,
            (k % 2 == 0) ? col::cursorRed : col::cursorWhite);
  }
  const double s[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
  for (const auto& d : s) cv.line(x + d[0] * 5, y + d[1] * 5, x + d[0] * 13, y + d[1] * 13, col::antsA);
}

void Editor::placeCursor(double x, double y, bool snapToGrid)
{
  const RenderCamera cam = camera();
  Vec3 O, D, p;
  rayAt(x, y, O, D);
  bool ok = false;
  const int px = int(std::floor(x / m_px)), py = int(std::floor(y / m_px));
  if (px >= 0 && py >= 0 && px < m_buf.w && py < m_buf.h) {
    const double iz = m_buf.dep[size_t(py) * m_buf.w + px];
    if (std::isfinite(iz) && std::abs(iz) < 1e300 && iz != 0) {
      if (cam.persp) p = add(O, mul(D, 1 / iz));
      else {
        const double u = cam.panX + (x - cam.cx) / cam.k, w = cam.panY - (y - cam.cy) / cam.k;
        p = add(add(mul(cam.R, u), mul(cam.U, w)), mul(cam.F, iz));
      }
      ok = true;
    }
  }
  if (!ok) ok = rayPlane(O, D, cursor3d, cam.F, p);
  if (!ok) return;
  for (int i = 0; i < 3; ++i) p[i] = clean(snapToGrid ? model3d::snap(p[i], grid) : p[i]);
  cursor3d = p;
  say(fmt("3D cursor: %g, %g, %g   (Shift+C: back to the origin)", p[0], p[2], p[1]));
}

std::vector<Editor::NavBall> Editor::navBalls(double& cx, double& cy) const
{
  std::vector<NavBall> balls;
  // at the top right of the view, at the left of the sidebar when it is open
  cx = m_w - kNavR - 14 - (sideOpen ? ui(kSideW) + 2 : 14);
  cy = 6 + ui(kHeaderH) + 6 + kNavR + 12;
  const RenderCamera cam = camera();
  for (int i = 0; i < 3; ++i)
    for (int sg : {1, -1}) {
      const Vec3& A = kGzAxes[i].a;
      NavBall b;
      b.axis = i;
      b.sign = sg;
      b.name = std::string(sg < 0 ? "-" : "") + kGzAxes[i].name;
      b.col = kGzAxes[i].col;
      b.x = cx + dot(A, cam.R) * sg * kNavR;
      b.y = cy - dot(A, cam.U) * sg * kNavR;
      b.depth = dot(A, cam.F) * sg;
      balls.push_back(b);
    }
  std::stable_sort(balls.begin(), balls.end(), [](const NavBall& a, const NavBall& b) { return a.depth < b.depth; });
  return balls;
}

const Editor::NavBall* Editor::navHit(const std::vector<NavBall>& balls, double x, double y) const
{
  for (auto it = balls.rbegin(); it != balls.rend(); ++it)   // front balls first
    if ((x - it->x) * (x - it->x) + (y - it->y) * (y - it->y) <= (kNavBall + 1) * (kNavBall + 1))
      return &*it;
  return nullptr;
}

void Editor::drawNav(Canvas& cv) const
{
  double cx, cy;
  const std::vector<NavBall> balls = navBalls(cx, cy);
  const bool hotNav = m_gzHot.compare(0, 3, "nav") == 0;
  cv.disc(cx, cy, kNavR + kNavBall + 3, rgba(0, 0, 0, hotNav ? 60 : 30));
  for (const NavBall& b : balls)
    if (b.sign > 0) cv.line(cx, cy, b.x, b.y, b.col, 2);
  for (const NavBall& b : balls) {
    const bool hot = m_gzHot == "nav" + b.name;
    if (b.sign > 0) {
      cv.disc(b.x, b.y, kNavBall, hot ? col::gzWhite : b.col);
      const int tw = Canvas::textWidth(b.name.c_str());
      cv.text(int(std::floor(b.x - tw / 2.0 + 0.5)), int(std::floor(b.y - 2)), b.name.c_str(), rgba(0, 0, 0));
    }
    else {
      cv.disc(b.x, b.y, kNavBall - 1, hot ? col::gzWhite : withAlpha(b.col, 110));
      cv.circle(b.x, b.y, kNavBall - 1, b.col);
    }
  }
}

std::string Editor::hotAt(double x, double y) const
{
  double cx, cy;
  const std::vector<NavBall> balls = navBalls(cx, cy);
  if (const NavBall* b = navHit(balls, x, y)) return "nav" + b->name;
  GizmoElement e;
  GizmoFrame g;
  if (gizmoHit(x, y, e, g)) return e.key;
  return std::string();
}

// ===== input =====

// A grab or a mesh tool that follows the pointer (the knife adds points by clicks)
bool Editor::penGrab() const
{
  return (m_drag.type != DragType::None && m_drag.grab) ||
         (m_tool.kind != MeshTool::None && m_tool.kind != MeshTool::Knife);
}

// A stylus that touches: the grab or the tool starts again from this point
void Editor::penGrabStart(double x, double y)
{
  if (m_tool.kind != MeshTool::None) {
    m_tool.x0 = x;
    m_tool.y0 = y;
    m_tool.r0 = std::hypot(x - m_tool.px, y - m_tool.py);
    meshToolUpdate();
  }
  else {
    m_drag.x0 = m_drag.x1 = x;
    m_drag.y0 = m_drag.y1 = y;
    // a free move: the point under the stylus, on the plane of the move
    Vec3 O, D, H;
    rayAt(x, y, O, D);
    if (m_drag.type == DragType::Move && rayPlane(O, D, m_drag.P0, m_drag.N, H)) m_drag.P0 = H;
  }
  m_penHold = true;
  m_dirty = true;
}

bool Editor::mouseDown(const MouseEvent& ev)
{
  m_mx = ev.x;
  m_my = ev.y;
  if (m_ad.on) return animMouseDown(ev);
  if (m_ld.on) {
    if (ev.button == Button::Right) lightDragEnd(true);
    else if (ev.button == Button::Left) lightDragEnd(false);
    return true;
  }
  if (m_cd.on) {
    if (ev.button == Button::Right) cameraDragEnd(true);
    else if (ev.button == Button::Left && m_cd.modal) cameraDragEnd(false);
    return true;
  }
  if (m_loop.active) {
    if (ev.button == Button::Right) {
      if (!m_loop.sliding) {
        m_loop = LoopCutState();
        m_msg.clear();
      }
      else
        loopCutFinish(false);
    }
    else if (ev.button == Button::Left) {
      if (!m_loop.sliding) {
        loopCutHover();
        loopCutApply();
      }
      else
        loopCutFinish(true);
    }
    return true;
  }
  // a stylus hovers: it moves the grab only while it touches, and it lifts to confirm
  if (ev.pen && ev.button == Button::Left && penGrab()) {
    penGrabStart(ev.x, ev.y);
    return true;
  }
  if (m_tool.kind != MeshTool::None) return meshToolMouseDown(ev);
  if (m_drag.type != DragType::None && m_drag.grab) {
    if (ev.button == Button::Left) finishGrab(false);
    else if (ev.button == Button::Right) finishGrab(true);
    return true;
  }
  if (m_drag.type != DragType::None && m_drag.gizmo) {
    if (ev.button == Button::Right) gizmoCancel();
    return true;
  }
  // a right click on the timeline's frames: the keys' menu
  if (ev.button == Button::Right && m_drag.type == DragType::None && overTimelineFrames(ev.x, ev.y) && animMouseDown(ev))
    return true;
  if (ev.button == Button::Left && m_drag.type == DragType::None) {
    double ncx, ncy;
    const std::vector<NavBall> balls = navBalls(ncx, ncy);
    if (const NavBall* b = navHit(balls, ev.x, ev.y)) {
      static const struct { const char* name; const char* view; double yaw, pitch; } kViews[] = {
        {"X", "Right", kPi / 2, 0}, {"-X", "Left", -kPi / 2, 0},
        {"Y", "Back", kPi, 0}, {"-Y", "Front", 0, 0},
        {"Z", "Top", 0, kPi / 2}, {"-Z", "Bottom", 0, -kPi / 2},
      };
      for (const auto& v : kViews)
        if (b->name == v.name) setNamedView(v.view, v.yaw, v.pitch);
      return true;
    }
    if (!m_loop.active && animMouseDown(ev)) return true;
    if (tool == ToolAction::Model && !m_loop.active) {
      ensureRender();
      if (polyBuild && !m_objMode && m_animMode == AnimMode::None && polyBuildClick(ev)) return true;
      if (gizmoBegin(ev)) return true;
    }
    if (!m_loop.active && lightMouseDown(ev)) return true;
    if (!m_loop.active && cameraMouseDown(ev)) return true;
  }
  const bool painting = tool == ToolAction::Paint || tool == ToolAction::Erase || tool == ToolAction::Fill ||
                        tool == ToolAction::Pick;
  if (painting && m_drag.type == DragType::None && (ev.button == Button::Left || ev.button == Button::Right) &&
      !(ev.button == Button::Right && ev.mods.shift))
    return paintDown(ev);
  if (ev.button == Button::Middle || ev.button == Button::Right ||
      (ev.button == Button::Left && tool == ToolAction::Pan)) {
    Drag d;
    const bool pan = ev.mods.shift || (ev.button == Button::Left && tool == ToolAction::Pan);
    d.type = pan ? DragType::Pan : DragType::Orbit;
    d.x0 = d.x1 = ev.x;
    d.y0 = d.y1 = ev.y;
    d.yaw = m_view.yaw;
    d.pitch = m_view.pitch;
    d.target = m_view.target;
    d.shift = ev.mods.shift;
    // Shift+right click without moving: the 3D cursor goes there
    d.cursorClick = ev.button == Button::Right && ev.mods.shift;
    m_drag = std::move(d);
    return true;
  }
  if (ev.button != Button::Left) return false;
  if (tool == ToolAction::Zoom) {
    zoomBy(ev.mods.alt || ev.mods.shift ? 1 / 1.5 : 1.5);
    return true;
  }
  if (tool != ToolAction::Model) return false;
  ensureRender();

  auto box = [&] {
    Drag d;
    d.type = DragType::Box;
    d.x0 = d.x1 = ev.x;
    d.y0 = d.y1 = ev.y;
    d.shift = ev.mods.shift;
    m_drag = std::move(d);
  };

  // Object Mode: a click on a bone selects the armature (and can drag it)
  if (m_objMode && m_animMode == AnimMode::None && pickBone(ev.x, ev.y) > 0) {
    if (ev.mods.shift)
      m_selArm = !m_selArm;
    else {
      m_selF.clear();
      m_selV.clear();
      m_selArm = true;
    }
    m_selCam = 0;
    updateSelectionForObjects();
    if (m_selArm) startMove(ev.x, ev.y, false, false);
    m_dirty = true;
    return true;
  }
  if (m_objMode && !ev.mods.shift) m_selArm = false;

  // Alt+click: a loop; Ctrl+Alt+click: a ring; Shift adds it or takes it away
  if (!m_objMode && ev.mods.alt) {
    selectLoopAt(ev.x, ev.y, ev.mods.ctrl, ev.mods.shift);
    return true;
  }

  if (m_mode == SelectMode::Edge && !m_objMode) {
    int a, b;
    if (pickEdge(ev.x, ev.y, a, b)) {
      const bool both = m_selV.count(a) && m_selV.count(b);
      if (ev.mods.shift) {
        if (both) {
          m_selV.erase(a);
          m_selV.erase(b);
        }
        else {
          m_selV.insert(a);
          m_selV.insert(b);
        }
      }
      else if (!both)
        m_selV = {a, b};
      if (m_selV.count(a) && m_selV.count(b)) {
        startMove(ev.x, ev.y, false, true);
        if (!ev.mods.shift) {
          m_drag.clickOnly = true;
          m_drag.clickOnlyV = {a, b};
        }
      }
      m_dirty = true;
    }
    else
      box();
    return true;
  }
  if (m_mode == SelectMode::Vertex && !m_objMode) {
    if (auto vi = pickVertex(ev.x, ev.y)) {
      if (ev.mods.shift) {
        if (m_selV.count(*vi)) m_selV.erase(*vi);
        else m_selV.insert(*vi);
      }
      else if (!m_selV.count(*vi))
        m_selV = {*vi};
      if (m_selV.count(*vi)) {
        startMove(ev.x, ev.y, false, true);
        if (!ev.mods.shift) {
          m_drag.clickOnly = true;
          m_drag.clickOnlyV = {*vi};
        }
      }
      m_dirty = true;
    }
    else
      box();
    return true;
  }
  const int fi = pickFace(ev.x, ev.y);
  if (fi >= 0) {
    std::set<int> hit{fi};
    if (m_objMode) {
      const int obj = m_mesh.faces[fi].obj;
      hit = facesOfObjects({obj});
      m_activeObj = obj;
    }
    if (ev.mods.shift || !m_selF.count(fi)) applyClickSelection(hit, ev.mods.shift);
    updateSelectionForObjects();
    if (m_selF.count(fi)) {
      startMove(ev.x, ev.y, false, true);
      if (!ev.mods.shift) {
        m_drag.clickOnly = true;
        m_drag.clickOnlyF = hit;
      }
    }
    m_dirty = true;
  }
  else
    box();
  return true;
}

bool Editor::mouseMove(const MouseEvent& ev)
{
  const bool r = mouseMoveImpl(ev);
  if (m_drag.type == DragType::Orbit || m_drag.type == DragType::Pan) cameraAfterEvent();
  return r;
}

bool Editor::mouseMoveImpl(const MouseEvent& ev)
{
  if (ev.pen && !m_penHold && penGrab()) return false;   // a hovering stylus
  m_mx = ev.x;
  m_my = ev.y;
  if (m_ad.on) {
    animDragTo(ev);
    return true;
  }
  if (m_ld.on) {
    lightDragTo(ev);
    return true;
  }
  if (m_aud.on) {
    audioDragTo(ev);
    return true;
  }
  if (m_cd.on) {
    cameraDragTo(ev);
    return true;
  }
  if (m_animMode == AnimMode::Weight && m_drag.type == DragType::None) return true;   // the brush circle
  if (m_loop.active) {
    if (m_loop.sliding) loopCutSlide(ev.x, ev.y);
    else loopCutHover();
    return true;
  }
  if (m_tool.kind != MeshTool::None) {
    meshToolUpdate();
    return true;
  }
  if (m_drag.type == DragType::None && polyBuild && !m_objMode) return true;   // the edge under the mouse
  if (m_drag.type == DragType::None) {
    const std::string hot = hotAt(ev.x, ev.y);
    const bool painting = tool == ToolAction::Paint || tool == ToolAction::Erase ||
                          tool == ToolAction::Fill || tool == ToolAction::Pick;
    if (hot == m_gzHot) return painting;   // the brush follows the mouse
    m_gzHot = hot;
    return true;
  }
  dragTo(ev);
  return true;
}

bool Editor::mouseUp(const MouseEvent& ev)
{
  const bool r = mouseUpImpl(ev);
  cameraAfterEvent();
  return r;
}

bool Editor::mouseUpImpl(const MouseEvent& ev)
{
  m_mx = ev.x;
  m_my = ev.y;
  if (m_penHold) {
    m_penHold = false;
    if (m_tool.kind != MeshTool::None && m_tool.kind != MeshTool::Knife) meshToolFinish(false);
    else if (m_drag.type != DragType::None && m_drag.grab) finishGrab(false);
    return true;
  }
  if (m_ad.on) {
    if (!m_ad.grab) animDragEnd(false);
    return true;
  }
  if (m_aud.on) {
    audioDragEnd(false);
    return true;
  }
  if (m_cd.on) {
    if (!m_cd.modal) cameraDragEnd(false);
    return true;
  }
  if (m_drag.type == DragType::None) return false;
  if (m_drag.grab) return true;
  Drag d = std::move(m_drag);
  m_drag = Drag();
  m_mirCands.clear();
  if (d.type == DragType::Paint) {
    PaintEvent e;
    e.kind = PaintEvent::End;
    e.secondary = d.secondary;
    if (onPaint) onPaint(e);
    m_dirty = true;
    if (d.lastTexel) keyPaintedObject(d.paintObj);   // the stroke painted something
    return true;
  }
  switch (d.type) {
    case DragType::Orbit:
    case DragType::Pan:
      if (!d.moved && d.cursorClick) {
        ensureRender();
        placeCursor(ev.x, ev.y, snapping(ev.mods));
      }
      break;
    case DragType::Box:
      boxSelect(d.x0, d.y0, ev.x, ev.y, d.shift);
      changed();
      break;
    case DragType::Move:
    case DragType::Rotate:
    case DragType::Scale:
      if (!d.started && d.clickOnly) {
        if (!d.clickOnlyV.empty()) m_selV = d.clickOnlyV;
        if (!d.clickOnlyF.empty()) m_selF = d.clickOnlyF;
      }
      m_msg.clear();
      changed(d.started ? "Move" : "3D Model Edit");
      break;
    default:
      break;
  }
  m_dirty = true;
  return true;
}

bool Editor::wheel(const MouseEvent& ev, double dx, double dy)
{
  // over the Audio panel the wheel scrolls its tracks (Shift: the frames)
  if (overAudio(ev.x, ev.y) && dy != 0 && !ev.mods.shift && int(model().audio.tracks.size()) > audioRows()) {
    m_audioScroll = std::max(0, std::min(int(model().audio.tracks.size()) - audioRows(), m_audioScroll + (dy > 0 ? 1 : -1)));
    m_dirty = true;
    return true;
  }
  // over the timeline the wheel scrolls its frames
  if (timelineShown && ((ev.y >= m_h - kFootH - ui(kTimelineH) && ev.y < m_h - kFootH) || overAudio(ev.x, ev.y)) &&
      (dy != 0 || dx != 0)) {
    int x0, x1, y0, first, shown;
    double fw;
    timelineGeom(x0, x1, y0, first, shown, fw);
    const int step = std::max(1, shown / 4);
    const double d = dy != 0 ? dy : dx;
    tlScroll = std::max(0, std::min(std::max(0, frameCount() - shown), first - 1 + (d > 0 ? step : -step)));
    m_dirty = true;
    return true;
  }
  // Camera View: the wheel zooms the frame (with Lock Camera to View it moves the camera)
  if (m_tool.kind != MeshTool::None) return meshToolWheel(dy);
  if (m_camView && !lockCamera && dy != 0 && !(m_loop.active && !m_loop.sliding)) {
    m_view.camZoom = std::max(0.1, std::min(8.0, m_view.camZoom * (dy < 0 ? 1.12 : 1 / 1.12)));
    m_dirty = true;
    return true;
  }
  const bool r = wheelImpl(ev, dx, dy);
  cameraAfterEvent();
  return r;
}

void Editor::touchZoom(double f)
{
  if (!(f > 0)) return;
  if (m_camView && !lockCamera) {
    m_view.camZoom = std::max(0.1, std::min(8.0, m_view.camZoom * f));
    m_dirty = true;
    return;
  }
  zoomBy(f);
  cameraAfterEvent();
}

void Editor::touchSlide(double dx, double dy, bool pan)
{
  if (pan) panBy(dx, dy);
  else orbitBy(dx, dy);
  cameraAfterEvent();
}

bool Editor::wheelImpl(const MouseEvent&, double, double dy)
{
  if (dy == 0) return false;
  if (m_loop.active && !m_loop.sliding) {
    m_loop.cuts = std::max(1, std::min(32, m_loop.cuts + (dy < 0 ? 1 : -1)));
    say(m_loop.cuts == 1 ? std::string("Loop cut: 1 cut") : fmt("Loop cut: %g cuts", m_loop.cuts));
    return true;
  }
  zoomBy(dy < 0 ? 1.15 : 1 / 1.15);
  return true;
}

bool Editor::isProgramShortcut(const KeyEvent& ev)
{
  if (!ev.mods.ctrl || ev.mods.alt || ev.key.size() != 1) return false;
  const char c = ev.key[0];
  if (c < 'a' || c > 'z') return false;
  // the Ctrl + letter keys of the 3D view: select all (A), bevel (B), copy / paste keys (C / V),
  // duplicate (D), bone weights (G), join (J), parent (P), loop cut (R)
  static const std::string kOwn = "abcdgjprv";
  return kOwn.find(c) == std::string::npos;
}

bool Editor::keyDown(const KeyEvent& ev)
{
  // Ctrl + a letter the 3D view does not use is the program's (Ctrl+S saves, Ctrl+O opens,
  // Ctrl+H shows the extras...): S, G, E... must not take it as their own key
  if (isProgramShortcut(ev)) return false;
  const bool r = keyDownImpl(ev);
  cameraAfterEvent();
  return r;
}

bool Editor::keyDownImpl(const KeyEvent& ev)
{
  const std::string& k = ev.key;
  const bool ctrl = ev.mods.ctrl, shift = ev.mods.shift, alt = ev.mods.alt;

  if (m_loop.active) {
    if (k == "escape") {
      if (!m_loop.sliding) {
        m_loop = LoopCutState();
        m_msg.clear();
      }
      else
        loopCutFinish(false);
      return true;
    }
    if (m_loop.sliding) {
      if (k == "enter") loopCutFinish(true);
      return true;
    }
    if (!(ctrl && k == "r")) {
      m_loop = LoopCutState();
      m_msg.clear();
    }
  }

  if (m_tool.kind != MeshTool::None) return meshToolKey(ev);
  if (polyBuild && k == "escape" && m_drag.type == DragType::None) {
    polyBuild = false;
    say("Poly Build off");
    m_dirty = true;
    return true;
  }

  if (m_aud.on) {
    if (ev.key == "escape") audioDragEnd(true);
    return true;
  }
  if (m_drag.type == DragType::None && !m_ad.on && !m_loop.active && !m_cd.on && audioKeyDown(ev)) return true;
  if (m_drag.type == DragType::None && !m_ad.on && !m_loop.active && !m_cd.on && lightKeyDown(ev)) return true;
  if (m_drag.type == DragType::None && !m_ad.on && !m_loop.active && cameraKeyDown(ev)) return true;
  if (m_drag.type == DragType::None && !m_cd.on && !m_loop.active && animKeyDown(ev)) return true;

  if (m_drag.type != DragType::None && m_drag.grab) {
    Drag& d = m_drag;
    if ((k == "x" || k == "y" || k == "z") && !d.extrude) {
      // the 1st press locks to the axis of the chosen orientation, the 2nd to
      // Global (to Local when the chosen one is Global), the 3rd frees it
      const int i = k == "x" ? 0 : k == "y" ? 1 : 2;
      const Orientation seq[2] = {orientation, orientation == Orientation::Global ? Orientation::Local
                                                                                 : Orientation::Global};
      const int step = d.lockKey == k ? d.lockStep + 1 : 1;
      if (step > 2) {
        d.axis.reset();
        d.axisKey.clear();
        d.lockKey.clear();
        d.lockStep = 0;
      }
      else {
        const Orientation m = seq[step - 1];
        const Axes ax = orientAxesOf(m, d.snap);
        d.axis = ax[i];
        d.frame = ax;
        d.axisKey = std::string(orientationName(m)) + " " + char('X' + i);
        d.lockKey = k;
        d.lockStep = step;
      }
      const char* what = d.type == DragType::Rotate ? "Rotate" : d.type == DragType::Scale ? "Scale" : "Move";
      say(std::string(what) + ": " + (d.axisKey.empty() ? "free" : d.axisKey));
      if (m_mx >= 0) {
        MouseEvent me;
        me.x = m_mx;
        me.y = m_my;
        dragTo(me);
      }
    }
    else if (k == "g" && !m_objMode && !d.extrude && d.opLabel.empty() && d.type == DragType::Move &&
             m_animMode == AnimMode::None) {
      // G pressed again: the edges slide along the faces beside them
      finishGrab(true);
      startMeshTool(MeshTool::EdgeSlide);
    }
    else if (k == "escape")
      finishGrab(true);
    else if (k == "enter")
      finishGrab(false);
    return true;
  }
  if (m_drag.type != DragType::None && m_drag.gizmo) {
    if (k == "escape") gizmoCancel();
    return true;
  }
  if (m_drag.type != DragType::None) {
    if (k == "escape" && m_drag.type == DragType::Box) {
      m_drag = Drag();
      return true;
    }
    return false;
  }

  const bool modeling = tool == ToolAction::Model;
  const bool digit = k.size() == 1 && k[0] >= '0' && k[0] <= '9';
  if (k == "tab" && armXform() && m_selObj.empty())
    setAnimMode(AnimMode::Bones);   // Tab on the selected armature: its bones (Bone Edit)
  else if (k == "tab") setObjectMode(!m_objMode);
  else if (!ctrl && k == "t" && !shift) cycleGizmo();
  else if (!ctrl && k == "c" && shift) {
    cursor3d = {{0, 0, 0}};
    cursorRot = {{0, 0, 0}};
    m_dirty = true;
  }
  else if (!ctrl && k == "z") {
    xray = !xray;
    say(xray ? "X-ray on: wireframe, select through the model (Z)" : "X-ray off");
    m_dirty = true;
  }
  else if (!ctrl && k == "u") opAutoUV();
  else if (!ctrl && !shift && !alt && k == "n") {
    sideOpen = !sideOpen;
    sideScroll = 0;
  }
  else if (digit && k != "0") {
    if (k == "1") ctrl ? setNamedView("Back", kPi, 0) : setNamedView("Front", 0, 0);
    else if (k == "3") ctrl ? setNamedView("Left", -kPi / 2, 0) : setNamedView("Right", kPi / 2, 0);
    else if (k == "7") ctrl ? setNamedView("Bottom", 0, -kPi / 2) : setNamedView("Top", 0, kPi / 2);
    else if (k == "5") {
      while (stepViewTurn()) { }
      m_view.ortho = !m_view.ortho;
      m_view.autoOrtho = false;
      m_dirty = true;
    }
    else return false;
  }
  else if (!ctrl && k == "g") {
    if (!modeling) return false;
    startGrab();
  }
  else if (ctrl && (k == "z" || k == "y")) return false;   // undo / redo: the program's
  else if (ctrl && k == "d") opDuplicate(false);
  else if (ctrl && k == "j") opJoin();
  else if (ctrl && k == "r") startLoopCut();
  else if (ctrl && k == "g" && !m_objMode && modeling) pendingMenu = "vgroups";
  else if (ctrl && k == "b" && !m_objMode && modeling) startMeshTool(MeshTool::Bevel, shift);
  else if (!ctrl && k == "d" && shift) {
    if (!modeling) return false;
    opDuplicate(true);
    if (!dragging()) startGrab();
  }
  else if (!ctrl && k == "p") opSeparate();
  else if (ctrl && k == "a") opSelectAll();
  else if (!ctrl && k == "a" && alt) opDeselect();
  else if (!ctrl && k == "a" && shift) return false;      // the Add menu: the host's
  else if (!ctrl && k == "a") opSelectAll();
  else if (ctrl) return false;
  else if (k == "h" && modeling) {
    if (m_objMode) {
      if (alt) revealObjects();
      else hideObjects(shift);
    }
    else if (alt) revealElements();
    else hideElements(shift);
  }
  else if (k == "e" && alt && !m_objMode && modeling) pendingMenu = "extrude";
  else if (k == "e" && !shift && modeling) startExtrude();
  else if (k == "i" && !shift && !alt && !m_objMode && modeling) startMeshTool(MeshTool::Inset);
  else if (k == "k" && !alt && !m_objMode && modeling) startMeshTool(MeshTool::Knife);
  else if (k == "v" && shift && !alt && !m_objMode && modeling) startMeshTool(MeshTool::VertexSlide);
  else if (k == "v" && !shift && !m_objMode && modeling) startRip(alt);
  else if (k == "s" && alt && !shift && !m_objMode && modeling) startMeshTool(MeshTool::Shrink);
  else if ((k == "x" || k == "delete" || k == "backspace") && !shift && modeling) opDelete();
  else if (k == "r" && !shift && modeling) startRotate();
  else if (k == "s" && !shift && modeling) startScale();
  else if (k == "n" && shift && alt) opRecalcNormals(true);
  else if (k == "n" && shift) opFlip();
  else if (k == "f" && !shift && modeling) opFill();
  else if (k == "l" && m_objMode && m_selArm && !ctrl && !alt && !shift) selectAllBones();   // the armature's bones
  else if (k == "l") opLinked();
  else if (k == "home" || k == ".") frameSelection();
  else if (k == "[") opRotate90(1);
  else if (k == "]") opRotate90(-1);
  else if (k == "-") setGrid(grid / 2);
  else if (k == "=" || k == "+") setGrid(grid * 2);
  else if (k == "left") opNudge(-1, 0);
  else if (k == "right") opNudge(1, 0);
  else if (k == "up") opNudge(0, 1);
  else if (k == "down") opNudge(0, -1);
  else return false;
  return true;
}

// ===== drawing =====

bool Editor::segment(const Vec3& a, const Vec3& b, double& x1, double& y1, double& iz1,
                     double& x2, double& y2, double& iz2) const
{
  const RenderCamera cam = camera();
  if (!cam.persp) {
    const Projected p = project(cam, a), q = project(cam, b);
    x1 = p.x; y1 = p.y; iz1 = p.iz;
    x2 = q.x; y2 = q.y; iz2 = q.iz;
    return clipToView(x1, y1, iz1, x2, y2, iz2);
  }
  auto toCam = [&](const Vec3& p, double& cx, double& cy, double& cz) {
    const Vec3 d = sub(p, cam.pos);
    cx = dot(d, cam.R);
    cy = dot(d, cam.U);
    cz = -dot(d, cam.F);
  };
  double ax, ay, az, bx, by, bz;
  toCam(a, ax, ay, az);
  toCam(b, bx, by, bz);
  const double nearZ = 0.05;
  if (az < nearZ && bz < nearZ) return false;
  if (az < nearZ || bz < nearZ) {
    const double t = (nearZ - az) / (bz - az);
    const double px = ax + (bx - ax) * t, py = ay + (by - ay) * t;
    if (az < nearZ) { ax = px; ay = py; az = nearZ; }
    else { bx = px; by = py; bz = nearZ; }
  }
  x1 = cam.cx + ax / az * cam.k;
  y1 = cam.cy - ay / az * cam.k;
  iz1 = 1 / az;
  x2 = cam.cx + bx / bz * cam.k;
  y2 = cam.cy - by / bz * cam.k;
  iz2 = 1 / bz;
  return clipToView(x1, y1, iz1, x2, y2, iz2);
}

bool Editor::clipToView(double& x1, double& y1, double& iz1, double& x2, double& y2, double& iz2) const
{
  // only the part near the view: an end near the eye lands far off it, and the canvas
  // would cut it again without its depth (the depth key is linear on screen)
  const double m = 64;
  const double bx0 = -m, by0 = -m, bx1 = m_w + m, by1 = m_h + m;
  double t0 = 0, t1 = 1;
  const double dx = x2 - x1, dy = y2 - y1;
  auto clipT = [&](double p, double q) {
    if (p == 0) return q >= 0;
    const double r = q / p;
    if (p < 0) {
      if (r > t1) return false;
      if (r > t0) t0 = r;
    }
    else {
      if (r < t0) return false;
      if (r < t1) t1 = r;
    }
    return true;
  };
  if (!clipT(-dx, x1 - bx0) || !clipT(dx, bx1 - x1) || !clipT(-dy, y1 - by0) || !clipT(dy, by1 - y1))
    return false;
  const double di = iz2 - iz1;
  const double nx1 = x1 + dx * t0, ny1 = y1 + dy * t0, ni1 = iz1 + di * t0;
  x2 = x1 + dx * t1;
  y2 = y1 + dy * t1;
  iz2 = iz1 + di * t1;
  x1 = nx1;
  y1 = ny1;
  iz1 = ni1;
  return true;
}

bool Editor::depthVisible(int x, int y, double iz) const
{
  if (xray) return true;
  const int bx = x / m_px, by = y / m_px;
  if (x < 0 || y < 0 || bx >= m_buf.w || by >= m_buf.h) return true;
  const bool persp = !m_view.ortho;
  const double tol = persp ? std::abs(iz) * 0.03 : 0.03;
  return iz >= m_buf.dep[size_t(by) * m_buf.w + bx] - tol;
}

void Editor::depthLine(Canvas& cv, const Vec3& a, const Vec3& b, uint32_t front, uint32_t behind) const
{
  double x1, y1, i1, x2, y2, i2;
  if (!segment(a, b, x1, y1, i1, x2, y2, i2)) return;
  cv.lineWith(x1, y1, x2, y2, [&](int x, int y, double t) {
    return depthVisible(x, y, i1 + (i2 - i1) * t) ? front : behind;
  });
}

void Editor::depthAnts(Canvas& cv, const Vec3& a, const Vec3& b) const
{
  double x1, y1, i1, x2, y2, i2;
  if (!segment(a, b, x1, y1, i1, x2, y2, i2)) return;
  const int ph = antsPhase;
  cv.lineWith(x1, y1, x2, y2, [&](int x, int y, double t) {
    const bool on = (((x + y + ph) >> 2) & 1) != 0;
    if (depthVisible(x, y, i1 + (i2 - i1) * t)) return on ? col::antsB : col::antsA;
    return on ? col::antsDimB : col::antsDimA;
  });
}

void Editor::drawStage(Canvas& cv) const
{
  // the reference floor, always on the ground plane through the origin (0, 0, 0)
  if (checkerFloor) {
    const int n = int(std::floor(kStage / kCheck));
    const int N = 2 * n + 1;
    const RenderCamera cam = camera();
    std::vector<double> sx(N * N), sy(N * N);
    std::vector<char> ok(N * N, 0);
    for (int j = 0; j < N; ++j)
      for (int i = 0; i < N; ++i) {
        const Projected p = project(cam, {{(i - n) * kCheck, 0, (j - n) * kCheck}});
        const int idx = j * N + i;
        if (p.ok && !(cam.persp && p.zc < 0.05)) {
          ok[idx] = 1;
          sx[idx] = p.x;
          sy[idx] = p.y;
        }
      }
    for (int j = 0; j + 1 < N; ++j)
      for (int i = 0; i + 1 < N; ++i) {
        const int a = j * N + i, b = a + 1, c = a + N + 1, d = a + N;
        if (!(ok[a] && ok[b] && ok[c] && ok[d])) continue;
        const bool even = (((i - n) + (j - n)) % 2 == 0);
        cv.fillPolygon({sx[a], sx[b], sx[c], sx[d]}, {sy[a], sy[b], sy[c], sy[d]}, even ? col::check1 : col::check2);
      }
    const Vec3 c[4] = {{{-kStage, 0, -kStage}}, {{kStage, 0, -kStage}}, {{kStage, 0, kStage}}, {{-kStage, 0, kStage}}};
    for (int k = 0; k < 4; ++k) {
      double x1, y1, i1, x2, y2, i2;
      if (segment(c[k], c[(k + 1) % 4], x1, y1, i1, x2, y2, i2)) cv.line(x1, y1, x2, y2, col::stageBorder);
    }
    return;
  }
  // grid lines, with the X axis in red and the Y axis in green
  const int n = int(std::floor(kGridExtent / kCheck));
  for (int pass = 0; pass < 2; ++pass)   // the plain lines, then the axes on top
    for (int k = -n; k <= n; ++k) {
      const double t = k * kCheck;
      for (int dir = 0; dir < 2; ++dir) {
        const bool axis = k == 0;
        if ((pass == 1) != axis) continue;
        // dir 0: along X (at depth t); dir 1: along Y (forward, model z)
        const Vec3 a = dir == 0 ? Vec3{{-kGridExtent, 0, t}} : Vec3{{t, 0, -kGridExtent}};
        const Vec3 b = dir == 0 ? Vec3{{kGridExtent, 0, t}} : Vec3{{t, 0, kGridExtent}};
        double x1, y1, i1, x2, y2, i2;
        if (!segment(a, b, x1, y1, i1, x2, y2, i2)) continue;
        const uint32_t c = axis ? (dir == 0 ? col::gridX : col::gridY)
                         : (k % 4 == 0)       ? col::gridMajor
                                              : col::gridMinor;
        cv.line(x1, y1, x2, y2, c, axis ? 2 : 1);
      }
    }
}

void Editor::drawStageFront(Canvas& cv) const
{
  // the floor is drawn under the model; where it is nearer than the model (a model
  // going under the floor, seen from above) it is drawn again over it
  if (xray || m_buf.w <= 0 || m_buf.h <= 0) return;
  const int bw = m_buf.w, bh = m_buf.h;
  const bool persp = !m_view.ortho;
  auto nearer = [&](int x, int y, double iz) {
    const int bx = x / m_px, by = y / m_px;
    if (x < 0 || y < 0 || bx >= bw || by >= bh) return false;
    const double d = m_buf.dep[size_t(by) * bw + bx];
    if (d < -1e300) return false;   // no model here: the floor is already there
    const double tol = persp ? std::abs(iz) * 0.01 : 0.01;
    return iz > d + tol;
  };
  if (checkerFloor) {
    const RenderCamera cam = camera();
    for (int by = 0; by < bh; ++by)
      for (int bx = 0; bx < bw; ++bx) {
        if (m_buf.dep[size_t(by) * bw + bx] < -1e300) continue;
        const double x = (bx + 0.5) * m_px, y = (by + 0.5) * m_px;
        Vec3 O, D;
        rayAt(x, y, O, D);
        if (std::abs(D[1]) < 1e-12) continue;
        const double t = -O[1] / D[1];
        if (t <= 0) continue;
        const Vec3 P{{O[0] + D[0] * t, 0, O[2] + D[2] * t}};
        if (std::abs(P[0]) > kStage || std::abs(P[2]) > kStage) continue;
        const Projected p = project(cam, P);
        if (!p.ok || !nearer(int(x), int(y), p.iz)) continue;
        const long long ci = (long long)std::floor(P[0] / kCheck), cj = (long long)std::floor(P[2] / kCheck);
        cv.fillRect(bx * m_px, by * m_px, m_px, m_px, ((ci + cj) & 1) == 0 ? col::check1 : col::check2);
      }
    return;
  }
  const int n = int(std::floor(kGridExtent / kCheck));
  for (int pass = 0; pass < 2; ++pass)
    for (int k = -n; k <= n; ++k) {
      const double t = k * kCheck;
      for (int dir = 0; dir < 2; ++dir) {
        const bool axis = k == 0;
        if ((pass == 1) != axis) continue;
        const Vec3 a = dir == 0 ? Vec3{{-kGridExtent, 0, t}} : Vec3{{t, 0, -kGridExtent}};
        const Vec3 b = dir == 0 ? Vec3{{kGridExtent, 0, t}} : Vec3{{t, 0, kGridExtent}};
        double x1, y1, i1, x2, y2, i2;
        if (!segment(a, b, x1, y1, i1, x2, y2, i2)) continue;
        const uint32_t c = axis ? (dir == 0 ? col::gridX : col::gridY)
                         : (k % 4 == 0)       ? col::gridMajor
                                              : col::gridMinor;
        const bool steep = std::abs(y2 - y1) > std::abs(x2 - x1);
        for (int o = 0; o < (axis ? 2 : 1); ++o) {
          const double dx = steep ? o : 0, dy = steep ? 0 : o;
          cv.lineWith(x1 + dx, y1 + dy, x2 + dx, y2 + dy, [&](int x, int y, double s) -> uint32_t {
            return nearer(x, y, i1 + (i2 - i1) * s) ? c : 0;
          });
        }
      }
    }
}

void Editor::drawOverlay(Canvas& cv) const
{
  struct ToolLayer {   // the tools' lines go over everything else
    const Editor& ed;
    Canvas& cv;
    ~ToolLayer() { ed.drawMeshTool(cv); }
  } toolLayer{*this, cv};
  const Mesh& m = m_mesh;
  const bool modeling = tool == ToolAction::Model;
  std::set<int> hidden;
  for (int id : objectsHidden()) hidden.insert(id);
  auto shown = [&](const Face& f) { return !(f.obj && hidden.count(f.obj)) && !f.hidden && !(!m_objMode && f.hide); };

  const std::set<int> tf = modeling ? targetFaces() : std::set<int>();

  // x-ray: the selected faces shaded
  if (xray && modeling)
    for (int fi : tf) {
      std::vector<double> xs, ys;
      bool ok = true;
      for (int vi : m.faces[fi].v) {
        double x, y;
        if (!toScreen(m.verts[vi].p, x, y)) {
          ok = false;
          break;
        }
        xs.push_back(x);
        ys.push_back(y);
      }
      if (ok) cv.fillPolygon(xs, ys, col::selShade);
    }

  // wireframe / x-ray edges
  if (wireframe || xray) {
    std::set<std::pair<int, int>> seen;
    const uint32_t c = xray ? col::xrayEdge : col::edgeHidden;
    for (const Face& f : m.faces) {
      if (!shown(f)) continue;
      const size_t n = f.v.size();
      for (size_t k = 0; k < n; ++k) {
        int a = f.v[k], b = f.v[(k + 1) % n];
        if (a > b) std::swap(a, b);
        if (!seen.insert({a, b}).second) continue;
        double x1, y1, i1, x2, y2, i2;
        if (segment(m.verts[a].p, m.verts[b].p, x1, y1, i1, x2, y2, i2)) cv.line(x1, y1, x2, y2, c);
      }
    }
  }

  // loose edges
  for (int pass = 0; pass < 2; ++pass)
    for (const Edge& e : m.edges) {
      double x1, y1, i1, x2, y2, i2;
      if (e.a < int(m.verts.size()) && e.b < int(m.verts.size()) &&
          segment(m.verts[e.a].p, m.verts[e.b].p, x1, y1, i1, x2, y2, i2))
        cv.line(x1, y1, x2, y2, pass == 0 ? col::looseHalo : col::looseEdge, pass == 0 ? 3 : 1);
    }

  // marching ants around the faces as seen on screen (a mask of the render)
  auto maskOutline = [&](const std::set<int>& faces) {
    if (faces.empty() || m_buf.w <= 0) return;
    const int bw = m_buf.w, bh = m_buf.h, s = m_px;
    std::vector<char> isSel(m.faces.size() + 1, 0);
    for (int fi : faces) isSel[fi + 1] = 1;
    auto sel = [&](int x, int y) {
      if (x < 0 || y < 0 || x >= bw || y >= bh) return false;
      const int f = m_buf.fid[size_t(y) * bw + x];
      return f > 0 && f < int(isSel.size()) && isSel[f];
    };
    const int ph = antsPhase;
    auto ant = [&](int x, int y) { cv.blend(x, y, (((x + y + ph) >> 2) & 1) ? col::antsB : col::antsA); };
    for (int y = 0; y < bh; ++y)
      for (int x = 0; x < bw; ++x) {
        if (!sel(x, y)) continue;
        if (!sel(x - 1, y)) for (int k = 0; k < s; ++k) ant(x * s, y * s + k);
        if (!sel(x + 1, y)) for (int k = 0; k < s; ++k) ant(x * s + s - 1, y * s + k);
        if (!sel(x, y - 1)) for (int k = 0; k < s; ++k) ant(x * s + k, y * s);
        if (!sel(x, y + 1)) for (int k = 0; k < s; ++k) ant(x * s + k, y * s + s - 1);
      }
  };

  if (!modeling) {
    // painting: the outline of the object being painted (only it takes the paint)
    if (tool == ToolAction::Paint || tool == ToolAction::Erase || tool == ToolAction::Fill) {
      const std::set<int>& only = m_objMode ? m_selObj : m_editObjs;
      std::set<int> faces;
      for (int fi = 0; fi < int(m.faces.size()); ++fi)
        if (only.count(m.faces[fi].obj) && shown(m.faces[fi])) faces.insert(fi);
      maskOutline(faces);
    }
    // painting with the mirror on: its planes and where they cut the model
    drawMirror(cv);
    return;
  }

  // the outline of the selection: around the selected faces seen on screen
  // (a mask of the render), and the edges of selected faces not shared with
  // another selected face (they show through the model, dimmed)
  if (!xray) maskOutline(tf);
  {
    std::map<std::pair<int, int>, int> count;
    for (int fi : tf) {
      const auto& fv = m.faces[fi].v;
      if (!shown(m.faces[fi])) continue;
      for (size_t k = 0; k < fv.size(); ++k) {
        int a = fv[k], b = fv[(k + 1) % fv.size()];
        if (a > b) std::swap(a, b);
        ++count[{a, b}];
      }
    }
    for (const auto& kv : count)
      if (kv.second == 1) depthAnts(cv, m.verts[kv.first.first].p, m.verts[kv.first.second].p);
    // selected loose edges in edge / vertex mode
    if (m_mode != SelectMode::Face)
      for (const Edge& e : m.edges)
        if (m_selV.count(e.a) && m_selV.count(e.b)) depthAnts(cv, m.verts[e.a].p, m.verts[e.b].p);
  }
  // edge / vertex mode: every selected edge (both ends selected) drawn bold in orange, as in
  // Blender, dim where the model hides it (a lone edge selects no whole face)
  if (m_mode != SelectMode::Face && !m_objMode && !m_selV.empty()) {
    std::set<std::pair<int, int>> seen;
    for (const Face& f : m.faces) {
      if (!shown(f)) continue;
      const size_t n = f.v.size();
      for (size_t k = 0; k < n; ++k) {
        int a = f.v[k], b = f.v[(k + 1) % n];
        if (!m_selV.count(a) || !m_selV.count(b)) continue;
        if (a > b) std::swap(a, b);
        if (!seen.insert({a, b}).second) continue;
        double x1, y1, i1, x2, y2, i2;
        if (!segment(m.verts[a].p, m.verts[b].p, x1, y1, i1, x2, y2, i2)) continue;
        const bool steep = std::abs(y2 - y1) > std::abs(x2 - x1);
        for (int o = 0; o < 2; ++o) {
          const double dx = steep ? o : 0, dy = steep ? 0 : o;
          cv.lineWith(x1 + dx, y1 + dy, x2 + dx, y2 + dy, [&](int x, int y, double t) {
            return depthVisible(x - int(dx), y - int(dy), i1 + (i2 - i1) * t) ? col::selEdge : col::selEdgeDim;
          });
        }
      }
    }
  }

  // loop cut preview / slide
  if (m_loop.active) {
    if (!m_loop.sliding && m_loop.ring) {
      double d = 0;
      const std::vector<double> ts = loopCutParams(m_loop.cuts, d);
      for (const RingFace& r : m_loop.ring->faces) {
        const Vec3& ps = m.verts[r.s].p;
        const Vec3& pe = m.verts[r.e].p;
        const Vec3& qs = m.verts[r.s2].p;
        const Vec3& qe = m.verts[r.e2].p;
        for (double t : ts) {
          const Vec3 A = add(ps, mul(sub(pe, ps), t)), B = add(qs, mul(sub(qe, qs), t));
          double x1, y1, i1, x2, y2, i2;
          if (segment(A, B, x1, y1, i1, x2, y2, i2)) cv.line(x1, y1, x2, y2, col::loop);
        }
      }
    }
    else if (m_loop.sliding) {
      const auto& e = m_loop.newEdges;
      for (size_t i = 0; i + 1 < e.size(); i += 2) {
        double x1, y1, i1, x2, y2, i2;
        if (segment(m.verts[e[i]].p, m.verts[e[i + 1]].p, x1, y1, i1, x2, y2, i2))
          cv.line(x1, y1, x2, y2, col::loop);
      }
    }
  }

  // vertices
  if (m_mode == SelectMode::Vertex && !m_objMode) {
    const bool limit = limitVerts();
    const std::set<int> ev = limit ? editableVerts() : std::set<int>();
    for (int i = 0; i < int(m.verts.size()); ++i) {
      if (limit && !ev.count(i)) continue;
      const bool sel = m_selV.count(i) > 0;
      if (!sel && !vertexVisible(m.verts[i].p)) continue;
      double x, y;
      if (!toScreen(m.verts[i].p, x, y)) continue;
      if (sel) cv.handleBox(x, y, 2);
      else cv.fillRect(int(std::floor(x)) - 1, int(std::floor(y)) - 1, 3, 3, col::vert);
    }
  }

  // rotate / scale: a line from the pivot to the mouse
  if (m_drag.type == DragType::Rotate || m_drag.type == DragType::Scale) {
    cv.line(m_drag.px, m_drag.py, m_drag.x1, m_drag.y1, col::antsA);
    cv.handleBox(m_drag.px, m_drag.py, 2);
  }

  // box selection
  if (m_drag.type == DragType::Box && m_drag.moved)
    cv.antsRect(int(std::min(m_drag.x0, m_drag.x1)), int(std::min(m_drag.y0, m_drag.y1)),
                int(std::max(m_drag.x0, m_drag.x1)), int(std::max(m_drag.y0, m_drag.y1)),
                col::antsA, col::antsB, antsPhase);

  drawMirror(cv);
  drawCursor(cv);
  if (m_animMode == AnimMode::None) drawGizmo(cv);
}

void Editor::paint(std::vector<uint32_t>& pixels)
{
  prepareCameraView();
  pixels.assign(size_t(m_w) * m_h, col::win);
  Canvas cv(pixels, m_w, m_h);
  drawStage(cv);
  ensureRender();
  const int bw = m_buf.w, bh = m_buf.h;
  for (int y = 0; y < std::min(m_h, bh * m_px); ++y) {
    const uint32_t* row = &m_buf.col[size_t(y / m_px) * bw];
    uint32_t* out = &pixels[size_t(y) * m_w];
    for (int x = 0; x < std::min(m_w, bw * m_px); ++x) {
      const uint32_t c = row[x / m_px];
      if ((c >> 24) >= 0x80) out[x] = c | 0xff000000;
    }
  }
  drawStageFront(cv);
  drawOverlay(cv);
  drawCameras(cv);
  drawLights(cv);
  drawAnim(cv);
  if (m_animMode != AnimMode::None) drawGizmo(cv);   // over the bones
  drawBrushCursor(cv);
  drawNav(cv);
}

} // namespace model3d
