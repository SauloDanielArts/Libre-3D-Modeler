// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Cameras in the 3D view: camera objects (drawn, picked, moved and rotated
// with G / R / S or the gizmo, keyframes), Camera View (Numpad 0) with Lock
// Camera to View, Render Region (Ctrl+B) and rendering what a camera sees.

#include "model3d/editor.h"
#include "model3d/modifiers.h"
#include "model3d/camera_fx.h"

#include "model3d/camera.h"
#include "model3d/canvas.h"
#include "model3d/light.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;

Vec3 vadd(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 vsub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 vmul(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }

// v turned by angle a around the unit axis N
Vec3 rotV(const Vec3& N, double a, const Vec3& v)
{
  const double c = std::cos(a), s = std::sin(a);
  const Vec3 k = cross(N, v);
  const double d = dot(N, v) * (1 - c);
  return {{v[0] * c + k[0] * s + N[0] * d, v[1] * c + k[1] * s + N[1] * d, v[2] * c + k[2] * s + N[2] * d}};
}

bool inPoly(double x, double y, const std::vector<std::array<double, 2>>& pts)
{
  bool inside = false;
  for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
    const auto& a = pts[i];
    const auto& b = pts[j];
    if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) inside = !inside;
  }
  return inside;
}

// the animation axes: X = x, Y = z (forward), Z = y (up)
const int kAx[3] = {0, 2, 1};
const Vec3 kAxisVec[3] = {{{1, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}};

std::string num(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

} // namespace

// ===== selection and Camera View =====

bool Editor::cameraFlag(int i, ObjFlag f) const
{
  const std::vector<Camera>& cams = model().cameras;
  return i >= 1 && i <= int(cams.size()) && (cams[size_t(i - 1)].flags & f) != 0;
}

void Editor::setCameraFlag(int i, ObjFlag f, bool on)
{
  std::vector<Camera>& cams = camModel().cameras;
  if (i < 1 || i > int(cams.size()) || cameraFlag(i, f) == on) return;
  int& bits = cams[size_t(i - 1)].flags;
  bits = on ? bits | f : bits & ~f;
  // a hidden or locked camera leaves the selection
  if (on && (f == kHidden || f == kNoSelect) && m_selCam == i) m_selCam = 0;
  repose();
  changed(f == kHidden ? (on ? "Hide Camera" : "Show Camera")
          : f == kNoRender ? "Render Visibility" : "Selectability");
}

void Editor::selectCamera(int i)
{
  const int n = int(model().cameras.size());
  m_selCam = i >= 1 && i <= n && !cameraFlag(i, kHidden) && !cameraFlag(i, kNoSelect) ? i : 0;
  if (m_selCam) {
    m_selLight = 0;
    m_selArm = false;
    m_selF.clear();
    m_selV.clear();
    m_selBones.clear();   // the camera is the selection (Pose Mode posing lets go)
    m_joints.clear();
    updateSelectionForObjects();
  }
  m_dirty = true;
}

std::string Editor::viewSnapshot() const
{
  char buf[256];
  std::snprintf(buf, sizeof(buf), "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d", m_view.yaw, m_view.pitch, m_view.dist,
                m_view.target[0], m_view.target[1], m_view.target[2], m_view.lens, int(m_view.ortho));
  return buf;
}

void Editor::applyCameraToView(const Camera& c)
{
  m_view.turning = false;
  m_view.target = c.target;
  m_view.yaw = c.yaw;
  m_view.pitch = c.pitch;
  m_view.dist = c.dist;
  m_view.lens = c.lens;
  m_view.ortho = c.ortho;
  m_view.autoOrtho = false;
  if (c.clipStart > 0) m_view.clipStart = c.clipStart;
  if (c.clipEnd > 0) m_view.clipEnd = c.clipEnd;
  m_view.shiftX = c.shiftX;
  m_view.shiftY = c.shiftY;
  m_view.roll = c.roll;
  m_view.hasCamZoom = true;
  const RenderOutput& out = model().render;
  m_view.camAspect = double(std::max(1, out.w)) / std::max(1, out.h);
  m_view.name = "Camera";
  m_camSnap = viewSnapshot();
  m_dirty = true;
}

void Editor::enterCameraView(int i)
{
  if (i < 1 || i > int(model().cameras.size())) return;
  if (!m_camView) m_savedView = m_view;
  m_camView = i;
  m_camFit = true;
  applyCameraToView(model().cameras[i - 1]);
  say("Camera View: " + model().cameras[i - 1].name + (lockCamera ? " (Lock Camera to View)" : "") +
      "  -  Numpad 0: back");
}

void Editor::exitCameraView(bool restore)
{
  if (!m_camView) return;
  m_camView = 0;
  if (restore) {
    m_view = m_savedView;
  }
  m_view.hasCamZoom = false;
  m_view.camAspect = 0;
  m_view.shiftX = m_view.shiftY = m_view.roll = 0;
  m_view.name.clear();
  m_dirty = true;
}

void Editor::toggleCameraView()
{
  if (m_camView) {
    exitCameraView(true);
    say("User view");
    return;
  }
  const int i = activeCamera(model());
  if (!i) {
    say("No camera: Ctrl+Alt+Numpad 0 adds one aligned to the view (or Shift+A > Camera)");
    return;
  }
  enterCameraView(i);
}

void Editor::setActiveCameraSelected()
{
  if (!m_selCam) {
    say("Set Active Camera: select a camera first (click it or in the Outliner)");
    return;
  }
  const int i = m_selCam;
  camModel().activeCam = i;
  changed("Set Active Camera");
  enterCameraView(i);
}

void Editor::alignCameraToView()
{
  int i = activeCamera(model());
  if (!i)
    i = addCamera();
  else if (!m_camView) {
    // only where the camera is and where it looks: its lens and type stay
    Camera& c = camModel().cameras[i - 1];
    c.target = m_view.target;
    c.yaw = m_view.yaw;
    c.pitch = m_view.pitch;
    c.dist = m_view.dist;
    c.roll = 0;
    keyCameraEdit(c);
    changed("Align Camera to View");
  }
  enterCameraView(i);
  say("Active camera aligned to the view: " + model().cameras[i - 1].name);
}

// after a camera edit: Auto Keying keys it at this frame
void Editor::keyCameraEdit(Camera& c)
{
  if (keyingOn()) putCameraKey(c, m_frame);
}

int Editor::addCamera(const std::string& name)
{
  if (m_camView) exitCameraView(false);
  Mesh& m = camModel();
  Camera c;
  c.name = uniqueCameraName(m, name.empty() ? "Camera" : name);
  c.target = m_view.target;
  c.yaw = m_view.yaw;
  c.pitch = m_view.pitch;
  c.dist = m_view.dist;
  c.lens = m_view.lens;
  // an automatic orthographic side view is not a camera type
  c.ortho = m_view.ortho && !m_view.autoOrtho;
  c.size = 0.5;
  m.cameras.push_back(c);
  const int i = int(m.cameras.size());
  if (m.activeCam < 1 || m.activeCam > i) m.activeCam = i;
  if (!m.hasRender) m.hasRender = true;
  selectCamera(i);
  say("Added " + c.name + " (aligned to the view)" + (m.activeCam == i ? ", active camera" : ""));
  // a new camera has no keyframe, also with Auto Keying (as in Blender)
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  changed("Add Camera");
  m_keyingNow = wasKeying;
  return i;
}

void Editor::deleteCamera(int i)
{
  Mesh& m = camModel();
  if (i < 1 || i > int(m.cameras.size())) return;
  if (m_camView == i)
    exitCameraView(true);
  else if (m_camView > i)
    --m_camView;
  const std::string name = m.cameras[i - 1].name;
  m.cameras.erase(m.cameras.begin() + (i - 1));
  if (m.activeCam == i)
    m.activeCam = m.cameras.empty() ? 0 : 1;
  else if (m.activeCam > i)
    --m.activeCam;
  if (m_selCam == i)
    m_selCam = 0;
  else if (m_selCam > i)
    --m_selCam;
  say(name + " deleted");
  changed("Delete Camera");
}

void Editor::cameraInsertKey()
{
  if (!m_selCam) {
    say("Insert Keyframe: select a camera first");
    return;
  }
  if (m_animMode != AnimMode::Pose) {
    say(kPoseOnlyKeys);
    return;
  }
  Camera& c = camModel().cameras[m_selCam - 1];
  putCameraKey(c, m_frame);
  say("Keyframe of " + c.name + " at frame " + std::to_string(m_frame) +
      " (location, rotation, lens, type, clips)");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  changed("Camera Keyframe");
  commit("Camera Keyframe");   // never leave the key uncommitted (see insertPoseKeys)
  m_keyingNow = wasKeying;
}

void Editor::cameraDeleteKey()
{
  if (!m_selCam) return;
  Camera& c = camModel().cameras[m_selCam - 1];
  if (!deleteCameraKey(c, m_frame)) {
    say("No keyframe of the camera at this frame");
    return;
  }
  say("Keyframe deleted");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;   // deleting must not re-key through the Auto Keying hook
  changed("Delete Camera Keyframe");
  m_keyingNow = wasKeying;
}

// before drawing: the frame fits between the bar at the top and the timeline
void Editor::prepareCameraView()
{
  if (!m_camView) return;
  if (m_camView > int(model().cameras.size())) {
    exitCameraView(false);
    return;
  }
  const RenderOutput& out = model().render;
  const double asp = double(std::max(1, out.w)) / std::max(1, out.h);
  if (m_view.camAspect != asp) {
    m_view.camAspect = asp;
    m_dirty = true;
  }
  if (m_camFit) {
    const double top = ui(kHeaderH) + 10, bottom = 18 + timelineH();
    const double half = std::min(m_h / 2.0 - top, m_h / 2.0 - bottom);
    const double z = std::max(0.1, std::min(0.95 * 2 * half / m_h, 0.95 * m_w / (m_h * asp)));
    if (m_view.camZoom != z) {
      m_view.camZoom = z;
      m_dirty = true;
    }
    m_camFit = false;
  }
}

void Editor::cameraFrameRect(double& x, double& y, double& w, double& h) const
{
  const double z = m_view.hasCamZoom ? m_view.camZoom : 1;
  const double asp = m_view.camAspect > 0 ? m_view.camAspect : 1;
  h = m_h * z;
  w = h * asp;
  x = (m_w - w) / 2;
  y = (m_h - h) / 2;
}

// after each event: Lock Camera to View moves the camera with the view;
// without it, navigating leaves Camera View
void Editor::cameraAfterEvent()
{
  if (m_selCam > int(model().cameras.size())) m_selCam = 0;
  if (m_selCam && !m_selF.empty()) m_selCam = 0;
  if (m_camDirty && !dragging()) {
    m_camDirty = false;
    changed("Lock Camera to View");
  }
  if (!m_camView) return;
  if (m_camView > int(model().cameras.size())) {
    exitCameraView(false);
    return;
  }
  const std::string snap = viewSnapshot();
  if (snap == m_camSnap) return;
  if (lockCamera) {
    Camera& c = camModel().cameras[m_camView - 1];
    c.target = m_view.target;
    c.yaw = m_view.yaw;
    c.pitch = m_view.pitch;
    c.dist = m_view.dist;
    c.lens = m_view.lens;
    c.ortho = m_view.ortho;
    m_camSnap = snap;
    keyCameraEdit(c);
    if (dragging())
      m_camDirty = true;
    else
      changed("Lock Camera to View");
  }
  else {
    exitCameraView(false);
    say("Left Camera View (turn on Lock Camera to View to move the camera)");
  }
}

// ===== moving the selected camera =====

std::optional<Axes> Editor::cameraAxesFor(Orientation o) const
{
  // Pose Mode too: with no bones/objects posing (see cameraGizmoCenter), the
  // camera transforms like an object there
  if (!m_objMode || (m_animMode != AnimMode::None && m_animMode != AnimMode::Pose)) return std::nullopt;
  const int i = m_cd.on ? m_cd.i : m_selCam;
  if (i < 1 || i > int(model().cameras.size()) || (m_cd.on && m_cd.region)) return std::nullopt;
  if (o == Orientation::Parent) return kGlobalAxes;   // cameras have no parent
  if (o != Orientation::Local && o != Orientation::Gimbal && o != Orientation::Normal) return std::nullopt;
  // while it moves: the camera as it was, so the axes stay still
  const Camera& c = m_cd.on ? m_cd.before : model().cameras[size_t(i - 1)];
  Vec3 P, F, R, U;
  cameraBasis(c, P, F, R, U);
  return cleanAxes(Axes{R, U, F});   // X right, Y up, Z out of the back
}

bool Editor::cameraGizmoCenter(Vec3& c) const
{
  if (m_cd.on && !m_cd.region) {
    c = m_cd.gzC;
    return true;
  }
  // in Pose Mode the gizmo belongs to the camera only with nothing posing
  const bool poseCam = m_animMode == AnimMode::Pose && owners().empty();
  if (!m_selCam || m_selCam > int(model().cameras.size()) || !m_objMode ||
      (m_animMode != AnimMode::None && !poseCam) || m_camView == m_selCam)
    return false;
  c = cameraPosition(model().cameras[m_selCam - 1]);
  return true;
}

namespace {
const char* const kXfNames[] = {"Move", "Rotate", "Display size"};
}

bool Editor::cameraGizmoBegin(int handleKind, const std::optional<Vec3>& axis, double x, double y)
{
  // Handle: Free, UScale, Move, Scale, Plane, Rot, RotView
  int kind = 0;
  std::optional<Vec3> ax, plane;
  switch (handleKind) {
    case 2: ax = axis; break;
    case 4: plane = axis; break;
    case 5: kind = 1; ax = axis; break;
    case 6: kind = 1; break;
    case 1:
    case 3: kind = 2; break;
    default: break;
  }
  m_mx = x;
  m_my = y;
  if (!startCameraTransform(kind)) return false;
  m_cd.modal = false;
  m_cd.axis = ax;
  m_cd.planeN = plane;
  m_cd.x0 = m_cd.x1 = x;
  m_cd.y0 = m_cd.y1 = y;
  return true;
}

bool Editor::startCameraTransform(int kind)
{
  Vec3 P;
  if (m_cd.on || !cameraGizmoCenter(P)) return false;
  const Camera& c = model().cameras[m_selCam - 1];
  CamDrag d;
  Vec3 F, R, U;
  cameraBasis(c, P, F, R, U);
  const RenderCamera cam = camera();
  const Projected p = project(cam, P);
  if (!p.ok) {
    say("The camera is not in front of the view");
    return false;
  }
  d.on = d.modal = true;
  d.kind = kind;
  d.i = m_selCam;
  d.px = p.x;
  d.py = p.y;
  d.wpp = cam.persp ? p.zc / cam.k : 1 / cam.k;
  d.toCam = cam.persp ? normalize(vsub(cam.pos, P)) : cam.F;
  d.P0 = d.gzC = P;
  d.F0 = F;
  d.R0 = R;
  d.before = c;
  d.frame = orientAxes(orientation);
  d.x0 = d.x1 = m_mx;
  d.y0 = d.y1 = m_my;
  if (kind != 0 && std::abs(d.x0 - d.px) + std::abs(d.y0 - d.py) < 8) d.x0 = d.x1 = d.px + 60;
  m_cd = d;
  say(std::string(kXfNames[kind]) + " " + c.name +
      ": X / Y / Z lock an axis, click or Enter confirms, right click or Esc cancels");
  m_dirty = true;
  return true;
}

void Editor::cameraDragTo(const MouseEvent& ev)
{
  CamDrag& d = m_cd;
  d.x1 = ev.x;
  d.y1 = ev.y;
  if (d.region) {
    m_dirty = true;
    return;
  }
  if (d.i < 1 || d.i > int(model().cameras.size())) return;
  Camera& c = camModel().cameras[d.i - 1];
  const double dist = c.dist;
  if (d.kind == 0) {
    const RenderCamera cam = camera();
    const double dx = ev.x - d.x0, dy = ev.y - d.y0;
    Vec3 D = vmul(vsub(vmul(cam.R, dx), vmul(cam.U, dy)), d.wpp);
    if (d.axis) {
      const double Lw = d.wpp * 50;
      double ex, ey;
      D = {{0, 0, 0}};
      if (toScreen(vadd(d.P0, vmul(*d.axis, Lw)), ex, ey)) {
        const double sx = ex - d.px, sy = ey - d.py, s2 = sx * sx + sy * sy;
        if (s2 > 1e-6) {
          double t = (dx * sx + dy * sy) / s2 * Lw;
          if (snapping(ev.mods)) t = model3d::snap(t, grid);
          D = vmul(*d.axis, t);
        }
      }
    }
    else {
      if (d.planeN) D = vsub(D, vmul(*d.planeN, dot(D, *d.planeN)));
      if (snapping(ev.mods)) {
        for (int k = 0; k < 3; ++k) D[k] = model3d::snap(d.P0[k] + D[k], grid) - d.P0[k];
        if (d.planeN) D = vsub(D, vmul(*d.planeN, dot(D, *d.planeN)));
      }
    }
    const Vec3 P = vadd(d.P0, D);
    c.target = vsub(P, vmul(d.F0, dist));
    d.gzC = P;
  }
  else if (d.kind == 1) {
    const double a0 = std::atan2(d.y0 - d.py, d.x0 - d.px), a1 = std::atan2(ev.y - d.py, ev.x - d.px);
    const Vec3 N = d.axis ? *d.axis : d.toCam;
    double ang = -(a1 - a0) * (dot(N, d.toCam) >= 0 ? 1 : -1);
    if (ev.mods.ctrl) ang = std::floor(ang / (kPi / 36) + 0.5) * (kPi / 36);
    const Vec3 F = normalize(rotV(N, ang, d.F0)), R = normalize(rotV(N, ang, d.R0));
    cameraOrient(F, R, c.yaw, c.yaw, c.pitch, c.roll);
    const double cp = std::cos(c.pitch);
    const Vec3 F2{{cp * std::sin(c.yaw), std::sin(c.pitch), cp * std::cos(c.yaw)}};
    c.target = vsub(d.P0, vmul(F2, dist));
  }
  else {
    const double r0 = std::hypot(d.x0 - d.px, d.y0 - d.py), r1 = std::hypot(ev.x - d.px, ev.y - d.py);
    c.size = std::max(0.01, d.before.size * (r0 > 2 ? r1 / r0 : 1));
  }
  if (m_camView == d.i) applyCameraToView(c);
  m_dirty = true;
}

void Editor::cameraDragEnd(bool cancel)
{
  const CamDrag d = m_cd;
  m_cd = CamDrag();
  if (d.region) {
    if (cancel) return;
    double x0 = 0, y0 = 0, w = m_w, h = m_h;
    if (m_camView) cameraFrameRect(x0, y0, w, h);
    auto nx = [&](double x) { return std::max(0.0, std::min(1.0, (x - x0) / w)); };
    auto ny = [&](double y) { return std::max(0.0, std::min(1.0, (y - y0) / h)); };
    const std::array<double, 4> reg{{std::min(nx(d.x0), nx(d.x1)), std::min(ny(d.y0), ny(d.y1)),
                                     std::max(nx(d.x0), nx(d.x1)), std::max(ny(d.y0), ny(d.y1))}};
    if (reg[2] - reg[0] < 0.005 || reg[3] - reg[1] < 0.005) {
      say("Render Region: too small");
      return;
    }
    if (m_camView) {
      Mesh& m = camModel();
      m.hasRender = true;
      m.render.region = reg;
      m.render.hasRegion = true;
      m.render.useRegion = true;
      changed("Render Region");
    }
    else {
      m_viewRegion = reg;
      m_hasViewRegion = true;
    }
    say("Render Region set (Ctrl+Alt+B clears it)");
    m_dirty = true;
    return;
  }
  if (d.i < 1 || d.i > int(model().cameras.size())) return;
  Camera& c = camModel().cameras[d.i - 1];
  if (cancel) {
    c = d.before;
    if (m_camView == d.i) applyCameraToView(c);
    say("Cancelled");
    m_dirty = true;
    return;
  }
  keyCameraEdit(c);
  say(c.name + (d.kind == 0 ? " moved" : d.kind == 1 ? " rotated" : " resized") +
      (autoKey ? " (Auto Keying)" : !c.keys.empty() ? "  -  I: insert keyframe" : ""));
  changed(d.kind == 0 ? "Move Camera" : d.kind == 1 ? "Rotate Camera" : "Camera Size");
}

// ===== Render Region =====

void Editor::startRenderRegion()
{
  m_regionNext = true;
  say(std::string("Render Region: drag a rectangle") + (m_camView ? " in the camera frame" : "") +
      "  -  Esc cancels");
}

void Editor::clearRenderRegion()
{
  m_regionNext = false;
  if (m_camView) {
    if (model().render.hasRegion) {
      camModel().render.hasRegion = false;
      changed("Clear Render Region");
    }
  }
  else
    m_hasViewRegion = false;
  say("Render Region cleared");
  m_dirty = true;
}

bool Editor::renderRegion(std::array<double, 4>& r) const
{
  if (m_camView) {
    const RenderOutput& out = model().render;
    if (!out.hasRegion || !out.useRegion) return false;
    r = out.region;
    return true;
  }
  if (!m_hasViewRegion) return false;
  r = m_viewRegion;
  return true;
}

// ===== mouse and keys =====

bool Editor::cameraShape(const Camera& c, std::vector<std::array<double, 2>>& corners,
                         std::vector<std::array<double, 2>>& apex, std::vector<std::array<double, 2>>& tri) const
{
  Vec3 P, F, R, U;
  cameraBasis(c, P, F, R, U);
  const double d = c.size > 0 ? c.size : 0.5;
  const RenderOutput& out = model().render;
  const double asp = double(std::max(1, out.w)) / std::max(1, out.h);
  double hh, hw;
  if (c.ortho) {
    hh = c.dist / 2.2;
    hw = hh * asp;
  }
  else {
    const double tv = 50 / (2.2 * (c.lens > 0 ? c.lens : 50));
    hh = d * tv;
    hw = hh * asp;
  }
  const Vec3 B = vsub(P, vmul(F, d));
  auto at = [&](const Vec3& base, double a, double b) { return vadd(base, vadd(vmul(R, a), vmul(U, b))); };
  std::vector<Vec3> cs{at(B, -hw, -hh), at(B, hw, -hh), at(B, hw, hh), at(B, -hw, hh)};
  std::vector<Vec3> ap = c.ortho ? std::vector<Vec3>{at(P, -hw, -hh), at(P, hw, -hh), at(P, hw, hh), at(P, -hw, hh)}
                                 : std::vector<Vec3>{P};
  std::vector<Vec3> tr{at(B, -hw * 0.5, hh * 1.1), at(B, hw * 0.5, hh * 1.1), at(B, 0, hh * 1.1 + hw * 0.6)};
  auto proj = [&](const std::vector<Vec3>& in, std::vector<std::array<double, 2>>& o) {
    o.clear();
    for (const Vec3& p : in) {
      double x, y;
      if (!toScreen(p, x, y)) return false;
      o.push_back({{x, y}});
    }
    return true;
  };
  return proj(cs, corners) && proj(ap, apex) && proj(tr, tri);
}

int Editor::pickCamera(double x, double y) const
{
  const std::vector<Camera>& cams = model().cameras;
  for (int i = 1; i <= int(cams.size()); ++i) {
    if (i == m_camView || cameraFlag(i, kHidden) || cameraFlag(i, kNoSelect)) continue;
    std::vector<std::array<double, 2>> cs, ap, tr;
    if (!cameraShape(cams[i - 1], cs, ap, tr)) continue;
    for (const auto& p : ap)
      if (std::abs(p[0] - x) <= 8 && std::abs(p[1] - y) <= 8) return i;
    if (inPoly(x, y, cs) || inPoly(x, y, tr) || (ap.size() > 1 && inPoly(x, y, ap))) return i;
  }
  return 0;
}

bool Editor::cameraMouseDown(const MouseEvent& ev)
{
  if (ev.button != Button::Left) return false;
  if (m_regionNext) {
    m_regionNext = false;
    CamDrag d;
    d.on = d.region = true;
    d.x0 = d.x1 = ev.x;
    d.y0 = d.y1 = ev.y;
    m_cd = d;
    return true;
  }
  if (!m_objMode || (m_animMode != AnimMode::None && m_animMode != AnimMode::Pose) || tool != ToolAction::Model)
    return false;
  if (const int i = pickCamera(ev.x, ev.y)) {
    if (m_drag.type != DragType::None) return false;
    selectCamera(i);
    say(model().cameras[i - 1].name + (activeCamera(model()) == i ? " (active camera)" : "") +
        "  -  Ctrl+Numpad 0: make it active");
    return true;
  }
  if (m_selCam) {
    m_selCam = 0;
    m_dirty = true;
  }
  return false;
}

bool Editor::cameraKeyDown(const KeyEvent& ev)
{
  const std::string& k = ev.key;
  const bool ctrl = ev.mods.ctrl, shift = ev.mods.shift, alt = ev.mods.alt;
  if (m_cd.on) {
    if (k == "escape") cameraDragEnd(true);
    else if (k == "enter") cameraDragEnd(false);
    else if (!m_cd.region && (k == "x" || k == "y" || k == "z")) {
      // as for meshes: the 1st press locks to the axis of the chosen orientation, the 2nd
      // to Global (to Local when the chosen one is Global), the 3rd frees it
      const int a = k == "x" ? 0 : k == "y" ? 1 : 2;
      const Orientation seq[2] = {orientation, orientation == Orientation::Global ? Orientation::Local
                                                                                 : Orientation::Global};
      const int step = m_cd.lockKey == k ? m_cd.lockStep + 1 : 1;
      std::string name;
      if (step > 2) {
        m_cd.axis.reset();
        m_cd.lockKey.clear();
        m_cd.lockStep = 0;
      }
      else {
        const Orientation o = seq[step - 1];
        const Axes ax = orientAxes(o);
        m_cd.axis = ax[size_t(a)];
        m_cd.frame = ax;
        m_cd.lockKey = k;
        m_cd.lockStep = step;
        name = std::string(orientationName(o)) + " " + char('X' + a);
      }
      m_cd.planeN.reset();
      say(std::string(kXfNames[m_cd.kind]) + ": " + (m_cd.axis ? name : "free"));
      MouseEvent e;
      e.x = m_cd.x1;
      e.y = m_cd.y1;
      cameraDragTo(e);
    }
    return true;
  }
  if (k == "0" && !shift) {
    if (ctrl && alt) alignCameraToView();
    else if (ctrl) setActiveCameraSelected();
    else toggleCameraView();
    return true;
  }
  if (ctrl && k == "b" && !(!m_objMode && tool == ToolAction::Model && m_animMode == AnimMode::None)) {
    if (alt) clearRenderRegion();
    else startRenderRegion();
    return true;
  }
  if (m_regionNext && k == "escape") {
    m_regionNext = false;
    say("Cancelled");
    return true;
  }
  if (m_camView && k == "home") {
    m_camFit = true;
    m_dirty = true;
    return true;
  }
  // the numpad views leave Camera View keeping the view
  if (m_camView && (k == "1" || k == "3" || k == "7" || k == "9")) exitCameraView(false);
  // Pose Mode too, but only as the selection: with bones/objects posing, G/R/S
  // and I are theirs (and never mid pose drag)
  // with keys selected on the timeline, X / Delete delete the keys, not the selected camera
  if (m_selCam && !m_keySel.empty() && !ctrl && !shift && !alt && (k == "x" || k == "delete")) {
    deleteSelectedKeys();
    return true;
  }
  // over the timeline the keys are the target of the camera shortcuts too
  if (m_selCam && m_selCam <= int(model().cameras.size()) && m_objMode && !m_ad.on && !ctrl &&
      !overTimelineFrames(m_mx, m_my) &&
      (m_animMode == AnimMode::None || (m_animMode == AnimMode::Pose && owners().empty()))) {
    if ((k == "g" || k == "r" || k == "s") && !shift && !alt) {
      startCameraTransform(k == "g" ? 0 : k == "r" ? 1 : 2);
      return true;
    }
    if (k == "i" && !shift) {
      if (alt) cameraDeleteKey();
      else cameraInsertKey();
      return true;
    }
    if ((k == "x" || k == "delete") && !shift) {
      deleteCamera(m_selCam);
      return true;
    }
  }
  return false;
}

// ===== drawing =====

void Editor::drawCameras(Canvas& cv) const
{
  const std::vector<Camera>& cams = model().cameras;
  const int active = activeCamera(model());
  for (int i = 1; i <= int(cams.size()); ++i) {
    if (i == m_camView || cameraFlag(i, kHidden)) continue;
    std::vector<std::array<double, 2>> cs, ap, tr;
    if (!cameraShape(cams[i - 1], cs, ap, tr)) continue;
    const bool sel = m_selCam == i;
    const uint32_t c = sel ? rgba(255, 170, 60) : rgba(20, 20, 24);
    const int w = sel ? 2 : 1;
    for (size_t k = 0; k < 4; ++k) cv.line(cs[k][0], cs[k][1], cs[(k + 1) % 4][0], cs[(k + 1) % 4][1], c, w);
    if (ap.size() == 1)
      for (const auto& p : cs) cv.line(ap[0][0], ap[0][1], p[0], p[1], c);
    else
      for (size_t k = 0; k < 4; ++k) {
        cv.line(ap[k][0], ap[k][1], ap[(k + 1) % 4][0], ap[(k + 1) % 4][1], c);
        cv.line(ap[k][0], ap[k][1], cs[k][0], cs[k][1], c);
      }
    // the triangle above the frame: filled on the active camera
    if (i == active)
      cv.fillPolygon({tr[0][0], tr[1][0], tr[2][0]}, {tr[0][1], tr[1][1], tr[2][1]}, c);
    else
      for (size_t k = 0; k < 3; ++k) cv.line(tr[k][0], tr[k][1], tr[(k + 1) % 3][0], tr[(k + 1) % 3][1], c);
  }
  if (m_camView && m_camView <= int(cams.size())) {
    double x, y, w, h;
    cameraFrameRect(x, y, w, h);
    const int ix = int(std::floor(x)), iy = int(std::floor(y)), iw = int(std::floor(w)), ih = int(std::floor(h));
    const int a = int(255 * std::max(0.0, std::min(1.0, passepartout)));
    if (a > 0) {
      const uint32_t dark = rgba(0, 0, 0, a);
      if (iy > 0) cv.fillRect(0, 0, m_w, iy, dark);
      if (iy + ih < m_h) cv.fillRect(0, iy + ih, m_w, m_h - iy - ih, dark);
      if (ix > 0) cv.fillRect(0, iy, ix, ih, dark);
      if (ix + iw < m_w) cv.fillRect(ix + iw, iy, m_w - ix - iw, ih, dark);
    }
    cv.strokeRect(ix, iy, iw, ih, rgba(230, 230, 236));
    const RenderOutput& out = model().render;
    const std::string label = cams[m_camView - 1].name + "  " + std::to_string(out.w) + " X " +
                              std::to_string(out.h) + (lockCamera ? "  LOCKED" : "");
    cv.text(ix + 5, iy + 5, label.c_str(), rgba(0, 0, 0));
    cv.text(ix + 4, iy + 4, label.c_str(), rgba(255, 220, 150));
  }
  std::array<double, 4> reg;
  if (renderRegion(reg)) {
    double x0 = 0, y0 = 0, w = m_w, h = m_h;
    if (m_camView) cameraFrameRect(x0, y0, w, h);
    cv.antsRect(int(x0 + reg[0] * w), int(y0 + reg[1] * h), int(x0 + reg[2] * w), int(y0 + reg[3] * h),
                rgba(255, 90, 90), rgba(40, 0, 0), 0);
  }
  if (m_cd.on && m_cd.region)
    cv.antsRect(int(std::min(m_cd.x0, m_cd.x1)), int(std::min(m_cd.y0, m_cd.y1)), int(std::max(m_cd.x0, m_cd.x1)),
                int(std::max(m_cd.y0, m_cd.y1)), rgba(255, 90, 90), rgba(40, 0, 0), antsPhase);
}

// ===== rendering =====

const std::vector<ResolutionPreset>& resolutionPresets()
{
  static const std::vector<ResolutionPreset> list = {
    {"Retro", "Handheld 160p", 160, 144},
    {"Retro", "Console 224p", 256, 224},
    {"Retro", "QVGA", 320, 240},
    {"PC", "VGA", 640, 480},
    {"PC", "SVGA", 800, 600},
    {"PC", "XGA", 1024, 768},
    {"PC", "WXGA (laptop)", 1366, 768},
    {"PC", "HD+", 1600, 900},
    {"PC", "UltraWide 1440p", 3440, 1440},
    {"TV / video", "HD 720p", 1280, 720},
    {"TV / video", "Full HD 1080p", 1920, 1080},
    {"TV / video", "QHD 1440p", 2560, 1440},
    {"TV / video", "4K UHD 2160p", 3840, 2160},
    {"Phone / tablet", "HD 720p portrait", 720, 1280},
    {"Phone / tablet", "Full HD 1080p portrait", 1080, 1920},
    {"Phone / tablet", "Phone 20:9 portrait", 1080, 2400},
    {"Phone / tablet", "Tablet 4:3", 2048, 1536},
    {"Social", "Square 1:1", 1080, 1080},
    {"Social", "Portrait 4:5", 1080, 1350},
  };
  return list;
}

std::string resolutionName(int w, int h)
{
  for (const ResolutionPreset& p : resolutionPresets())
    if (p.w == w && p.h == h) return p.name;
  return "";
}

int Editor::renderCameraIndex() const
{
  if (m_camView >= 1 && m_camView <= int(model().cameras.size())) return m_camView;
  return activeCamera(model());
}

std::vector<uint32_t> Editor::renderFrame(int f, bool current, const Texture* tex, int& outW, int& outH, int maxW,
                                          int maxH, const std::vector<Texture>* matTex) const
{
  const RenderOutput& out = model().render;
  int W = std::max(4, std::min(4096, out.w)), H = std::max(4, std::min(4096, out.h));
  if (maxW > 0 && maxH > 0 && (W > maxW || H > maxH)) {
    const double k = std::min(double(maxW) / W, double(maxH) / H);
    W = std::max(1, int(std::lround(W * k)));
    H = std::max(1, int(std::lround(H * k)));
  }
  const int ci = renderCameraIndex();
  std::array<double, 4> reg{{0, 0, 1, 1}};
  bool hasReg = false;
  if (ci) {
    hasReg = out.hasRegion && out.useRegion;
    reg = out.region;
  }
  else if (m_hasViewRegion) {
    hasReg = true;
    reg = m_viewRegion;
  }
  const bool crop = hasReg && out.crop;
  ViewParams view;
  if (!ci) {
    view = m_view.params();
    view.hasCamZoom = false;
    view.shiftX = view.shiftY = view.roll = 0;
  }
  else if (current)
    view = model3d::cameraView(model().cameras[ci - 1]);
  else
    view = cameraViewAt(model().cameras[ci - 1], f);
  // the model: as it is now, or posed at frame f
  Mesh posed;
  const Mesh* mesh = &m_mesh;
  if (hasModifiers(model(), true)) {
    // the modifiers (render settings) on the rest model, then the pose
    posed = evaluate(model(), true);
    if (!current && hasAnimData(model())) posed = poseMesh(posed, f);
    else if (m_posed) posed = poseMesh(posed, m_frame, &m_ov);
    mesh = &posed;
  }
  else if (!current && hasAnimData(model())) {
    posed = poseMesh(model(), f);
    mesh = &posed;
  }
  RenderOptions opts;
  opts.shading = shading;
  opts.backfaces = true;
  for (const auto& kv : mesh->objFlags)
    if (kv.second & (kHidden | kNoRender)) opts.hiddenObjects.insert(kv.first);
  opts.matTex = matTex ? *matTex : materialTextures(m_matTex);
  opts.solid = kDefaultMaterialColor;   // faces without a material: the default material
  opts.output = &out;
  // the scene's lights at frame f (none: the fixed light)
  LightRig rig;
  if (!model().lights.empty()) {
    rig = buildLightRig(*mesh, current ? model().lights : lightsAt(model(), f), current ? model().world : worldAt(model(), f), opts.hiddenObjects);
    opts.lights = &rig;
  }
  (void)tex;
  const CameraFx* fx = ci ? &model().cameras[ci - 1].fx : nullptr;
  std::vector<uint32_t> full = renderPicture(*mesh, [&](int w, int h) { return cameraRender(view, w, h); }, W, H,
                                             opts, fx, fxPalette(fx), f);
  // motion blur: the mean with moments of the last half frame (the camera keeps its place)
  if (fx && fx->on && fx->motionBlur > 0 && !current && hasAnimData(model())) {
    const int n = std::min(8, fx->motionBlur);
    std::vector<std::vector<uint32_t>> pics{full};
    const bool mods = hasModifiers(model(), true);
    const Mesh rest = mods ? evaluate(model(), true) : Mesh();
    for (int i = 1; i <= n; ++i) {
      const Mesh at = poseMesh(mods ? rest : model(), f - 0.5 * i / n);
      pics.push_back(renderPicture(at, [&](int w, int h) { return cameraRender(view, w, h); }, W, H, opts, fx,
                                   fxPalette(fx), f));
    }
    full = meanPicture(pics);
  }
  if (!hasReg) {
    outW = W;
    outH = H;
    return full;
  }
  const int rx0 = int(std::floor(reg[0] * W)), ry0 = int(std::floor(reg[1] * H));
  const int rx1 = int(std::ceil(reg[2] * W)), ry1 = int(std::ceil(reg[3] * H));
  if (crop) {
    outW = std::max(1, rx1 - rx0);
    outH = std::max(1, ry1 - ry0);
    std::vector<uint32_t> img(size_t(outW) * outH, 0);
    for (int y = 0; y < outH; ++y)
      for (int x = 0; x < outW; ++x)
        if (rx0 + x < W && ry0 + y < H) img[size_t(y) * outW + x] = full[size_t(ry0 + y) * W + rx0 + x];
    return img;
  }
  outW = W;
  outH = H;
  std::vector<uint32_t> img(size_t(W) * H, 0);
  for (int y = std::max(0, ry0); y < std::min(H, ry1); ++y)
    for (int x = std::max(0, rx0); x < std::min(W, rx1); ++x) img[size_t(y) * W + x] = full[size_t(y) * W + x];
  return img;
}

// ===== the sidebar =====

std::vector<uint32_t> Editor::renderTurntableFrame(int idx, int count, const Texture* tex, int& outW, int& outH,
                                                   const std::vector<Texture>* matTex) const
{
  count = std::max(1, count);
  const RenderOutput& out = model().render;
  const int W = std::max(4, std::min(4096, out.w)), H = std::max(4, std::min(4096, out.h));
  ViewParams view = m_view.params();
  view.hasCamZoom = false;
  view.shiftX = view.shiftY = view.roll = 0;
  view.yaw += 2 * kPi * double(idx) / double(count);
  Vec3 lo, hi;
  if (bounds(m_mesh, lo, hi))
    view.target = Vec3{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  RenderOptions opts;
  opts.shading = shading;
  opts.backfaces = true;
  for (const auto& kv : m_mesh.objFlags)
    if (kv.second & (kHidden | kNoRender)) opts.hiddenObjects.insert(kv.first);
  opts.matTex = matTex ? *matTex : materialTextures(m_matTex);
  opts.solid = kDefaultMaterialColor;
  (void)tex;
  // the effects of the active camera
  const int ci = renderCameraIndex();
  const CameraFx* fx = ci ? &model().cameras[ci - 1].fx : nullptr;
  Mesh ev;
  const bool mods = hasModifiers(model(), true);
  if (mods) {
    ev = evaluate(model(), true);
    if (m_posed) ev = poseMesh(ev, m_frame, &m_ov);
  }
  opts.output = &out;
  LightRig rig;
  if (!model().lights.empty()) {
    rig = buildLightRig(mods ? ev : m_mesh, model().lights, model().world, opts.hiddenObjects);
    opts.lights = &rig;
  }
  std::vector<uint32_t> full = renderPicture(mods ? ev : m_mesh, [&](int w, int h) { return cameraRender(view, w, h); },
                                             W, H, opts, fx, fxPalette(fx), idx);
  outW = W;
  outH = H;
  return full;
}

std::vector<int> Editor::renderKeyFrames() const
{
  std::set<int> fs;
  const Mesh& r = model();
  for (const auto& kv : r.anim.objs)
    for (const AnimKey& k : kv.second.keys) fs.insert(k.f);
  for (const Bone& b : r.anim.bones)
    for (const AnimKey& k : b.keys) fs.insert(k.f);
  for (const auto& kv : r.anim.vis)
    for (const StepKey& k : kv.second) fs.insert(k.f);
  for (const ExprSlot& s : r.anim.slots)
    for (const StepKey& k : s.keys) fs.insert(k.f);
  if (const int ci = renderCameraIndex())
    for (const CameraKey& k : r.cameras[ci - 1].keys) fs.insert(k.frame);
  return std::vector<int>(fs.begin(), fs.end());
}

std::string Editor::renderCameraName() const
{
  const int ci = renderCameraIndex();
  return ci ? model().cameras[ci - 1].name : "";
}

void Editor::cameraSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 int index = -1, bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() ? id : "cam." + id;
    it.label = label;
    it.value = value;
    it.index = index;
    it.on = on;
    rows.push_back(it);
  };
  if (!m_selCam || m_selCam > int(model().cameras.size())) return;
  const Camera& c = model().cameras[m_selCam - 1];
  add(SideItem::Head, "", "Camera");
  add(SideItem::Text, "name", "Name", c.name);
  add(SideItem::Info, "", activeCamera(model()) == m_selCam ? "Active camera" : "Not the active camera");
  add(SideItem::Info, "", "Location");
  const char* names[] = {"X", "Y", "Z"};
  for (int i = 0; i < 3; ++i) add(SideItem::Number, "loc", names[i], num(cameraSideValue("loc", i), 3), i);
  add(SideItem::Info, "", "Rotation");
  const char* rn[] = {"Pitch", "Yaw", "Roll"};
  for (int i = 0; i < 3; ++i) add(SideItem::Number, "rot", rn[i], num(cameraSideValue("rot", i), 1), i);
  add(SideItem::Choice, "type", "Type", c.ortho ? "Orthographic" : "Perspective");
  if (c.ortho)
    add(SideItem::Number, "dist", "Ortho Scale", num(c.dist, 3));
  else
    add(SideItem::Number, "lens", "Focal Length", num(c.lens, 1) + " mm");
  add(SideItem::Number, "shiftX", "Shift X", num(c.shiftX, 3));
  add(SideItem::Number, "shiftY", "Shift Y", num(c.shiftY, 3));
  add(SideItem::Number, "clipStart", "Clip Start", c.clipStart > 0 ? num(c.clipStart, 3) : "View");
  add(SideItem::Number, "clipEnd", "Clip End", c.clipEnd > 0 ? num(c.clipEnd, 1) : "View");
  add(SideItem::Number, "size", "Display Size", num(c.size, 2));
  add(SideItem::Info, "", "Keyframes", std::to_string(c.keys.size()));
  add(SideItem::Button, "key", "Insert Keyframe (I)");
  add(SideItem::Button, "unkey", "Delete Keyframe (Alt+I)");
  add(SideItem::Button, "active", "Set Active Camera (Ctrl+Numpad 0)");
  add(SideItem::Button, "look", "Look Through (Numpad 0)");
}

double Editor::cameraSideValue(const std::string& id, int i) const
{
  const RenderOutput& out = model().render;
  if (id == "outW") return out.w;
  if (id == "outH") return out.h;
  if (id == "passe") return passepartout;
  if (!m_selCam || m_selCam > int(model().cameras.size())) return 0;
  const Camera& c = model().cameras[m_selCam - 1];
  if (id == "loc" && i >= 0 && i < 3) return cameraPosition(c)[kAx[i]];
  if (id == "rot" && i >= 0 && i < 3) return (i == 0 ? c.pitch : i == 1 ? c.yaw : c.roll) * 180 / kPi;
  if (id == "lens") return c.lens;
  if (id == "dist") return c.dist;
  if (id == "shiftX") return c.shiftX;
  if (id == "shiftY") return c.shiftY;
  if (id == "clipStart") return c.clipStart > 0 ? c.clipStart : m_view.clipStart;
  if (id == "clipEnd") return c.clipEnd > 0 ? c.clipEnd : m_view.clipEnd;
  if (id == "size") return c.size;
  return 0;
}

void Editor::cameraSideSet(const std::string& id, int i, double v)
{
  if (!(v == v)) return;
  std::string label = "Camera";
  bool camEdited = false;   // a camera field changed: Auto Keying keys it below
  if (id == "outW" || id == "outH") {
    Mesh& m = camModel();
    m.hasRender = true;
    (id == "outW" ? m.render.w : m.render.h) = std::max(4, std::min(4096, int(std::lround(v))));
    label = "Output Resolution";
  }
  else if (id == "passe") {
    passepartout = std::max(0.0, std::min(1.0, v));
    m_dirty = true;
    return;
  }
  else {
    if (!m_selCam || m_selCam > int(model().cameras.size())) return;
    Camera& c = camModel().cameras[m_selCam - 1];
    if (id == "loc" && i >= 0 && i < 3) {
      Vec3 P = cameraPosition(c);
      P[kAx[i]] = v;
      setCameraPosition(c, P);
    }
    else if (id == "rot" && i >= 0 && i < 3) {
      // turning around the eye: it stays where it is
      const Vec3 P = cameraPosition(c);
      const double r = v * kPi / 180;
      if (i == 0) c.pitch = std::max(-kPi / 2 + 1e-4, std::min(kPi / 2 - 1e-4, r));
      else if (i == 1) c.yaw = r;
      else c.roll = r;
      setCameraPosition(c, P);
    }
    else if (id == "lens") c.lens = std::max(1.0, std::min(500.0, v));
    else if (id == "dist") {
      const Vec3 P = cameraPosition(c);
      c.dist = std::max(0.01, v);
      setCameraPosition(c, P);
    }
    else if (id == "shiftX") c.shiftX = v;
    else if (id == "shiftY") c.shiftY = v;
    else if (id == "clipStart") c.clipStart = std::max(1e-4, v);
    else if (id == "clipEnd") c.clipEnd = std::max(1e-3, v);
    else if (id == "size") c.size = std::max(0.01, v);
    else return;
    camEdited = true;
    if (m_camView == m_selCam) applyCameraToView(c);
  }
  if (camEdited && m_selCam >= 1 && m_selCam <= int(camModel().cameras.size()))
    keyCameraEdit(camModel().cameras[m_selCam - 1]);
  m_dirty = true;
  if (m_sideEditing)
    m_sideLabel = label;
  else
    changed(label);
}

} // namespace model3d
