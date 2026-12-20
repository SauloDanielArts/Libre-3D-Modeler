// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The lights of the scene in the editor: adding, picking, moving, drawing,
// their keyframes and the Light tab of the sidebar (light.h).

#include "model3d/editor.h"
#include "model3d/camera_fx.h"
#include "model3d/canvas.h"
#include "model3d/light.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;
const int kAx[3] = {0, 2, 1};   // sidebar X / Y / Z -> model axis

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

std::string num(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

std::string hexColor(uint32_t c)
{
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", unsigned(c & 255), unsigned((c >> 8) & 255),
                unsigned((c >> 16) & 255));
  return buf;
}

const char* const kBgNames[] = {"Transparent", "Color", "Linear Gradient", "Radial Gradient"};

} // anonymous namespace

// ===== selection =====

bool Editor::lightFlag(int i, ObjFlag f) const
{
  const std::vector<Light>& ls = model().lights;
  return i >= 1 && i <= int(ls.size()) && (ls[size_t(i - 1)].flags & f) != 0;
}

void Editor::setLightFlag(int i, ObjFlag f, bool on)
{
  std::vector<Light>& ls = camModel().lights;
  if (i < 1 || i > int(ls.size()) || lightFlag(i, f) == on) return;
  int& bits = ls[size_t(i - 1)].flags;
  bits = on ? bits | f : bits & ~f;
  if (on && (f == kHidden || f == kNoSelect) && m_selLight == i) m_selLight = 0;
  changed(f == kHidden ? (on ? "Hide Light" : "Show Light") : f == kNoRender ? "Render Visibility" : "Selectability");
}

void Editor::selectLight(int i)
{
  const int n = int(model().lights.size());
  m_selLight = i >= 1 && i <= n && !lightFlag(i, kHidden) && !lightFlag(i, kNoSelect) ? i : 0;
  if (m_selLight) {
    m_selCam = 0;
    m_selArm = false;
    m_selF.clear();
    m_selV.clear();
    m_selBones.clear();   // the light is the selection
    m_joints.clear();
    updateSelectionForObjects();
  }
  m_dirty = true;
}

bool Editor::lightSelected() const
{
  // selecting objects later lets the light go
  return m_selLight >= 1 && m_selLight <= int(model().lights.size()) && m_selObj.empty();
}

int Editor::addLight(int type)
{
  Mesh& m = camModel();
  Light l;
  l.type = std::max(int(kLightPoint), std::min(int(kLightSpot), type));
  l.name = uniqueLightName(m, lightTypeName(l.type));
  // over the 3D cursor, pointing down (a sun: from the side, for shape)
  l.pos = vadd(cursor3d, Vec3{{0, 4, 0}});
  if (l.type == kLightSun) {
    l.power = 1;
    l.yaw = 35 * kPi / 180;
    l.pitch = 55 * kPi / 180;
  }
  m.lights.push_back(l);
  const int i = int(m.lights.size());
  selectLight(i);
  say("Added " + l.name + " (" + lightTypeName(l.type) + " light). The camera renders and the Rendered view (Shift+Z) use it");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;   // a new light has no keyframe, as a new camera
  changed("Add Light");
  m_keyingNow = wasKeying;
  return i;
}

void Editor::deleteLight(int i)
{
  Mesh& m = camModel();
  if (i < 1 || i > int(m.lights.size())) return;
  const std::string name = m.lights[size_t(i - 1)].name;
  m.lights.erase(m.lights.begin() + (i - 1));
  if (m_selLight == i) m_selLight = 0;
  else if (m_selLight > i) --m_selLight;
  say(name + " deleted");
  changed("Delete Light");
}

// ===== keyframes =====

void Editor::keyLightEdit(Light& l)
{
  if (keyingOn()) putLightKey(l, m_frame);
}

void Editor::lightInsertKey()
{
  if (!lightSelected()) {
    say("Insert Keyframe: select a light first");
    return;
  }
  if (m_animMode != AnimMode::Pose) {
    say(kPoseOnlyKeys);
    return;
  }
  Light& l = camModel().lights[size_t(m_selLight - 1)];
  putLightKey(l, m_frame);
  say("Keyframe of " + l.name + " at frame " + std::to_string(m_frame) + " (location, rotation, color, power, cone, shadow)");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  changed("Light Keyframe");
  commit("Light Keyframe");
  m_keyingNow = wasKeying;
}

void Editor::lightDeleteKey()
{
  if (!lightSelected()) return;
  Light& l = camModel().lights[size_t(m_selLight - 1)];
  if (!deleteLightKey(l, m_frame)) {
    say("No keyframe of the light at this frame");
    return;
  }
  say("Keyframe deleted");
  const bool wasKeying = m_keyingNow;
  m_keyingNow = true;
  changed("Delete Light Keyframe");
  m_keyingNow = wasKeying;
}

// ===== picking and moving =====

int Editor::pickLight(double x, double y) const
{
  const std::vector<Light>& ls = model().lights;
  for (int i = int(ls.size()); i >= 1; --i) {
    if (lightFlag(i, kHidden) || lightFlag(i, kNoSelect)) continue;
    double sx, sy;
    if (!toScreen(ls[size_t(i - 1)].pos, sx, sy)) continue;
    if (std::abs(sx - x) <= 9 && std::abs(sy - y) <= 9) return i;
  }
  return 0;
}

bool Editor::lightMouseDown(const MouseEvent& ev)
{
  if (ev.button != Button::Left) return false;
  if (m_ld.on) {
    lightDragEnd(false);
    return true;
  }
  if (!m_objMode || (m_animMode != AnimMode::None && m_animMode != AnimMode::Pose) || tool != ToolAction::Model)
    return false;
  if (const int i = pickLight(ev.x, ev.y)) {
    if (m_drag.type != DragType::None) return false;
    selectLight(i);
    const Light& l = model().lights[size_t(i - 1)];
    say(l.name + " (" + lightTypeName(l.type) + ")  -  G moves it, R turns it, X deletes it");
    return true;
  }
  if (m_selLight) {
    m_selLight = 0;
    m_dirty = true;
  }
  return false;
}

bool Editor::startLightTransform(int kind)
{
  if (m_ld.on || !lightSelected()) return false;
  const Light& l = model().lights[size_t(m_selLight - 1)];
  const RenderCamera cam = camera();
  const Projected p = project(cam, l.pos);
  if (!p.ok) {
    say("The light is not in front of the view");
    return false;
  }
  LightDrag d;
  d.on = true;
  d.kind = kind;
  d.i = m_selLight;
  d.px = p.x;
  d.py = p.y;
  d.wpp = cam.persp ? p.zc / cam.k : 1 / cam.k;
  d.toCam = cam.persp ? normalize(vsub(cam.pos, l.pos)) : cam.F;
  d.before = l;
  d.x0 = d.x1 = m_mx;
  d.y0 = d.y1 = m_my;
  if (kind == 1 && std::abs(d.x0 - d.px) + std::abs(d.y0 - d.py) < 8) d.x0 = d.x1 = d.px + 60;
  m_ld = d;
  say(std::string(kind == 0 ? "Move " : "Rotate ") + l.name +
      ": X / Y / Z lock an axis, click or Enter confirms, right click or Esc cancels");
  m_dirty = true;
  return true;
}

void Editor::lightDragTo(const MouseEvent& ev)
{
  LightDrag& d = m_ld;
  d.x1 = ev.x;
  d.y1 = ev.y;
  if (d.i < 1 || d.i > int(model().lights.size())) return;
  Light& l = camModel().lights[size_t(d.i - 1)];
  const RenderCamera cam = camera();
  if (d.kind == 0) {
    const double dx = ev.x - d.x0, dy = ev.y - d.y0;
    Vec3 D = vmul(vsub(vmul(cam.R, dx), vmul(cam.U, dy)), d.wpp);
    if (d.axis) {
      // along the axis: the mouse motion over the axis on the screen
      const double Lw = d.wpp * 50;
      double ex, ey;
      D = {{0, 0, 0}};
      if (toScreen(vadd(d.before.pos, vmul(*d.axis, Lw)), ex, ey)) {
        const double sx = ex - d.px, sy = ey - d.py, s2 = sx * sx + sy * sy;
        if (s2 > 1e-6) {
          double t = (dx * sx + dy * sy) / s2 * Lw;
          if (snapping(ev.mods)) t = model3d::snap(t, grid);
          D = vmul(*d.axis, t);
        }
      }
    }
    else if (snapping(ev.mods))
      for (int k = 0; k < 3; ++k) D[size_t(k)] = model3d::snap(d.before.pos[size_t(k)] + D[size_t(k)], grid) - d.before.pos[size_t(k)];
    l.pos = vadd(d.before.pos, D);
  }
  else {
    const double a0 = std::atan2(d.y0 - d.py, d.x0 - d.px), a1 = std::atan2(ev.y - d.py, ev.x - d.px);
    const Vec3 N = d.axis ? *d.axis : d.toCam;
    double ang = -(a1 - a0) * (dot(N, d.toCam) >= 0 ? 1 : -1);
    if (ev.mods.ctrl) ang = std::floor(ang / (kPi / 36) + 0.5) * (kPi / 36);
    pointLight(l, normalize(rotV(N, ang, lightDirection(d.before))));
  }
  m_dirty = true;
}

void Editor::lightDragEnd(bool cancel)
{
  const LightDrag d = m_ld;
  m_ld = LightDrag();
  if (d.i < 1 || d.i > int(model().lights.size())) return;
  Light& l = camModel().lights[size_t(d.i - 1)];
  if (cancel) {
    l = d.before;
    say("Cancelled");
    m_dirty = true;
    return;
  }
  keyLightEdit(l);
  say(l.name + (d.kind == 0 ? " moved" : " rotated") +
      (keyingOn() ? " (Auto Keying)" : !l.keys.empty() ? "  -  I in Pose Mode: insert keyframe" : ""));
  changed(d.kind == 0 ? "Move Light" : "Rotate Light");
}

bool Editor::lightKeyDown(const KeyEvent& ev)
{
  const std::string& k = ev.key;
  const bool ctrl = ev.mods.ctrl, shift = ev.mods.shift, alt = ev.mods.alt;
  if (m_ld.on) {
    if (k == "escape") lightDragEnd(true);
    else if (k == "enter") lightDragEnd(false);
    else if (k == "x" || k == "y" || k == "z") {
      // the 1st press locks to the global axis, the 2nd frees it
      static const Vec3 axes[3] = {{{1, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}};   // X, Y (forward), Z (up)
      const int a = k == "x" ? 0 : k == "y" ? 1 : 2;
      if (m_ld.lockKey == k) {
        m_ld.axis.reset();
        m_ld.lockKey.clear();
      }
      else {
        m_ld.axis = axes[a];
        m_ld.lockKey = k;
      }
      say(std::string(m_ld.kind == 0 ? "Move" : "Rotate") + ": " + (m_ld.axis ? std::string("Global ") + char('X' + a) : "free"));
      MouseEvent e;
      e.x = m_ld.x1;
      e.y = m_ld.y1;
      lightDragTo(e);
    }
    return true;
  }
  if (shift && !ctrl && !alt && k == "z") {
    renderedView = !renderedView;
    if (renderedView) {
      wireframe = false;
      shading = true;
    }
    say(renderedView ? (model().lights.empty() ? "Viewport shading: Rendered (no lights yet: Shift+A > Light)"
                                               : "Viewport shading: Rendered (the scene's lights)")
                     : "Viewport shading: Solid");
    m_dirty = true;
    return true;
  }
  if (!lightSelected() || !m_objMode || m_ad.on || ctrl || overTimelineFrames(m_mx, m_my)) return false;
  if (!(m_animMode == AnimMode::None || (m_animMode == AnimMode::Pose && owners().empty()))) return false;
  if (!m_keySel.empty() && !shift && !alt && (k == "x" || k == "delete")) {
    deleteSelectedKeys();
    return true;
  }
  if ((k == "g" || k == "r") && !shift && !alt) {
    startLightTransform(k == "g" ? 0 : 1);
    return true;
  }
  if (k == "i" && !shift) {
    if (alt) lightDeleteKey();
    else lightInsertKey();
    return true;
  }
  if ((k == "x" || k == "delete") && !shift) {
    deleteLight(m_selLight);
    return true;
  }
  return false;
}

// ===== drawing =====

void Editor::drawLights(Canvas& cv) const
{
  const std::vector<Light>& ls = model().lights;
  for (int i = 1; i <= int(ls.size()); ++i) {
    if (lightFlag(i, kHidden)) continue;
    const Light& l = ls[size_t(i - 1)];
    double x, y;
    if (!toScreen(l.pos, x, y)) continue;
    const bool sel = m_selLight == i;
    const uint32_t c = sel ? rgba(255, 170, 60) : rgba(20, 20, 24);
    const uint32_t fill = (l.color & 0x00ffffffu) | 0xff000000u;
    cv.disc(x, y, 5, fill);
    cv.circle(x, y, 6, c, sel ? 2 : 1);
    if (l.type == kLightSun)
      for (int k = 0; k < 8; ++k) {
        const double a = k * kPi / 4;
        cv.line(x + std::cos(a) * 9, y + std::sin(a) * 9, x + std::cos(a) * 13, y + std::sin(a) * 13, c);
      }
    else
      cv.circle(x, y, 10, c);
    // where it points: a line (and the cone of a spot)
    if (l.type != kLightPoint) {
      const Vec3 D = lightDirection(l);
      const double len = std::max(0.3, l.size * 4);
      double ex, ey;
      if (toScreen(vadd(l.pos, vmul(D, len)), ex, ey)) cv.line(x, y, ex, ey, c, sel ? 2 : 1);
      if (l.type == kLightSpot) {
        const double half = std::max(1.0, std::min(180.0, l.spotSize)) / 2 * kPi / 180;
        const Vec3 up = std::abs(D[1]) > 0.99 ? Vec3{{1, 0, 0}} : Vec3{{0, 1, 0}};
        const Vec3 R = normalize(cross(D, up)), U = cross(R, D);
        const double r = len * std::tan(std::min(half, 80 * kPi / 180));
        for (int k = 0; k < 4; ++k) {
          const double a = k * kPi / 2;
          const Vec3 rim = vadd(vadd(l.pos, vmul(D, len)), vadd(vmul(R, std::cos(a) * r), vmul(U, std::sin(a) * r)));
          double rx, ry;
          if (toScreen(rim, rx, ry)) cv.line(x, y, rx, ry, c);
        }
      }
    }
  }
}

// ===== the Light tab =====

void Editor::lightSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 int index = -1, bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() ? id : "lt." + id;
    it.label = label;
    it.value = value;
    it.index = index;
    it.on = on;
    rows.push_back(it);
  };
  const Mesh& m = model();
  add(SideItem::Head, "", "Viewport");
  add(SideItem::Toggle, "rendered", "Rendered View (Shift+Z)", "", -1, renderedView);
  add(SideItem::Head, "", "World");
  add(SideItem::Info, "", "Ambient Color", hexColor(m.world.ambient));
  add(SideItem::Button, "ambientFg", "Ambient Color from Foreground");
  add(SideItem::Number, "ambient", "Ambient Strength", num(m.world.strength, 2));
  add(SideItem::Info, "", "World Keyframes", std::to_string(m.world.keys.size()));
  add(SideItem::Button, "worldKey", "Insert World Keyframe (Pose Mode)");
  add(SideItem::Button, "worldUnkey", "Delete World Keyframe");
  add(SideItem::Head, "", "Lights");
  for (int i = 1; i <= int(m.lights.size()); ++i) {
    const Light& l = m.lights[size_t(i - 1)];
    add(SideItem::Toggle, "pick:" + std::to_string(i), l.name, lightTypeName(l.type), -1, m_selLight == i);
  }
  if (m.lights.empty()) add(SideItem::Info, "", "No lights: the fixed light is used");
  add(SideItem::Button, "addPoint", "Add Point Light");
  add(SideItem::Button, "addSun", "Add Sun Light");
  add(SideItem::Button, "addSpot", "Add Spot Light");
  if (!lightSelected()) return;
  const Light& l = m.lights[size_t(m_selLight - 1)];
  add(SideItem::Head, "", "Light");
  add(SideItem::Text, "name", "Name", l.name);
  add(SideItem::Choice, "type", "Type", lightTypeName(l.type));
  add(SideItem::Info, "", "Color", hexColor(l.color));
  add(SideItem::Button, "colorFg", "Color from Foreground");
  add(SideItem::Number, "power", l.type == kLightSun ? "Strength" : "Power", num(l.power, l.type == kLightSun ? 2 : 0) + (l.type == kLightSun ? "" : " W"));
  if (l.type == kLightSpot) {
    add(SideItem::Number, "spotSize", "Spot Size", num(l.spotSize, 1));
    add(SideItem::Number, "spotBlend", "Spot Blend", num(l.spotBlend, 2));
  }
  add(SideItem::Toggle, "shadow", "Shadow", "", -1, l.shadow);
  add(SideItem::Info, "", "Location");
  const char* names[] = {"X", "Y", "Z"};
  for (int i = 0; i < 3; ++i) add(SideItem::Number, "loc", names[i], num(l.pos[size_t(kAx[i])], 3), i);
  if (l.type != kLightPoint) {
    add(SideItem::Info, "", "Rotation");
    add(SideItem::Number, "rot", "Pitch", num(l.pitch * 180 / kPi, 1), 0);
    add(SideItem::Number, "rot", "Yaw", num(l.yaw * 180 / kPi, 1), 1);
    add(SideItem::Button, "aim", "Point at the 3D Cursor");
  }
  add(SideItem::Number, "size", "Display Size", num(l.size, 2));
  add(SideItem::Info, "", "Keyframes", std::to_string(l.keys.size()));
  add(SideItem::Button, "key", "Insert Keyframe (I, Pose Mode)");
  add(SideItem::Button, "unkey", "Delete Keyframe (Alt+I)");
  add(SideItem::Button, "delete", "Delete Light (X)");
}

double Editor::lightSideValue(const std::string& id, int i) const
{
  if (id == "ambient") return model().world.strength;
  if (!lightSelected()) return 0;
  const Light& l = model().lights[size_t(m_selLight - 1)];
  if (id == "power") return l.power;
  if (id == "spotSize") return l.spotSize;
  if (id == "spotBlend") return l.spotBlend;
  if (id == "size") return l.size;
  if (id == "loc" && i >= 0 && i < 3) return l.pos[size_t(kAx[i])];
  if (id == "rot") return (i == 1 ? l.yaw : l.pitch) * 180 / kPi;
  return 0;
}

void Editor::lightSideSet(const std::string& id, int i, double v)
{
  if (!(v == v)) return;
  std::string label = "Light";
  if (id == "ambient") {
    camModel().world.strength = std::max(0.0, std::min(100.0, v));
    if (keyingOn()) putWorldKey(camModel().world, m_frame);
    label = "World Strength";
  }
  else {
    if (!lightSelected()) return;
    Light& l = camModel().lights[size_t(m_selLight - 1)];
    if (id == "power") l.power = std::max(0.0, std::min(1e7, v));
    else if (id == "spotSize") l.spotSize = std::max(1.0, std::min(180.0, v));
    else if (id == "spotBlend") l.spotBlend = std::max(0.0, std::min(1.0, v));
    else if (id == "size") l.size = std::max(0.01, std::min(100.0, v));
    else if (id == "loc" && i >= 0 && i < 3) l.pos[size_t(kAx[i])] = v;
    else if (id == "rot") {
      const double r = v * kPi / 180;
      if (i == 1) l.yaw = r;
      else l.pitch = std::max(-kPi / 2, std::min(kPi / 2, r));
    }
    else return;
    keyLightEdit(l);
  }
  m_dirty = true;
  if (m_sideEditing) m_sideLabel = label;
  else changed(label);
}

bool Editor::lightAction(const std::string& id)
{
  Mesh& m = camModel();
  if (id == "rendered") {
    renderedView = !renderedView;
    if (renderedView) {
      wireframe = false;
      shading = true;
    }
    m_dirty = true;
    return true;
  }
  if (id == "addPoint" || id == "addSun" || id == "addSpot") {
    addLight(id == "addSun" ? kLightSun : id == "addSpot" ? kLightSpot : kLightPoint);
    return true;
  }
  if (id.rfind("pick:", 0) == 0) {
    selectLight(std::atoi(id.c_str() + 5));
    return true;
  }
  if (id == "ambientFg") {
    if (!fgColor) return false;
    m.world.ambient = fgColor() | 0xff000000u;
    if (keyingOn()) putWorldKey(m.world, m_frame);
    changed("World Color");
    return true;
  }
  if (id == "worldKey") {
    if (m_animMode != AnimMode::Pose) {
      say(kPoseOnlyKeys);
      return true;
    }
    putWorldKey(m.world, m_frame);
    say("World keyframe at frame " + std::to_string(m_frame) + " (ambient color, strength)");
    const bool wasKeying = m_keyingNow;
    m_keyingNow = true;
    changed("World Keyframe");
    commit("World Keyframe");
    m_keyingNow = wasKeying;
    return true;
  }
  if (id == "worldUnkey") {
    if (!deleteWorldKey(m.world, m_frame)) {
      say("No World keyframe at frame " + std::to_string(m_frame));
      return true;
    }
    changed("Delete World Keyframe");
    return true;
  }
  if (id.rfind("type=", 0) == 0) {
    if (!lightSelected()) return false;
    Light& l = m.lights[size_t(m_selLight - 1)];
    const std::string t = id.substr(5);
    const int type = t == "sun" ? kLightSun : t == "spot" ? kLightSpot : kLightPoint;
    if (type == l.type) return true;
    // the power of a sun is a strength: other defaults
    if (type == kLightSun) l.power = 1;
    else if (l.type == kLightSun) l.power = 1000;
    l.type = type;
    keyLightEdit(l);
    changed("Light Type");
    return true;
  }
  if (!lightSelected()) return false;
  Light& l = m.lights[size_t(m_selLight - 1)];
  if (id == "colorFg") {
    if (!fgColor) return false;
    l.color = fgColor() | 0xff000000u;
    keyLightEdit(l);
    changed("Light Color");
  }
  else if (id == "shadow") {
    l.shadow = !l.shadow;
    keyLightEdit(l);
    changed(l.shadow ? "Shadow On" : "Shadow Off");
  }
  else if (id == "aim") {
    const Vec3 d = vsub(cursor3d, l.pos);
    if (std::sqrt(dot(d, d)) < 1e-6) {
      say("The light is on the 3D cursor");
      return true;
    }
    pointLight(l, normalize(d));
    keyLightEdit(l);
    changed("Point Light at Cursor");
  }
  else if (id == "key") lightInsertKey();
  else if (id == "unkey") lightDeleteKey();
  else if (id == "delete") deleteLight(m_selLight);
  else return false;
  m_dirty = true;
  return true;
}

std::vector<MenuEntry> Editor::lightMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, bool checked) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  if (menu == "type" && lightSelected()) {
    const int t = model().lights[size_t(m_selLight - 1)].type;
    add("side:lt.type=point", "Point", t == kLightPoint);
    add("side:lt.type=sun", "Sun", t == kLightSun);
    add("side:lt.type=spot", "Spot", t == kLightSpot);
  }
  return list;
}

// ===== the background of the renders (View tab, Output) =====

void Editor::backgroundSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "") {
    SideItem it;
    it.kind = kind;
    it.id = id;
    it.label = label;
    it.value = value;
    rows.push_back(it);
  };
  const RenderOutput& out = model().render;
  add(SideItem::Choice, "cam.bgPreset", "Background", bgPresetName(out));
  add(SideItem::Choice, "cam.bg", "Fill", kBgNames[std::max(0, std::min(3, out.bg))]);
  if (out.bg != kBgTransparent) {
    add(SideItem::Info, "", out.bg == kBgColor ? "Color" : out.bg == kBgLinear ? "Top" : "Center", hexColor(out.bgColor));
    add(SideItem::Button, "cam.bgFg", "From Foreground");
    if (out.bg != kBgColor) {
      add(SideItem::Info, "", out.bg == kBgLinear ? "Bottom" : "Border", hexColor(out.bgColor2));
      add(SideItem::Button, "cam.bg2Fg", "From Foreground ");
    }
  }
}

std::vector<MenuEntry> Editor::backgroundMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, bool checked) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  const RenderOutput& out = model().render;
  if (menu == "bgPreset") {
    const std::string cur = bgPresetName(out);
    const std::vector<BgPreset>& ps = bgPresets();
    for (size_t i = 0; i < ps.size(); ++i) add("bgpreset:" + std::to_string(i), ps[i].name, ps[i].name == cur);
  }
  else if (menu == "bg")
    for (int i = 0; i < 4; ++i) add("bgmode:" + std::to_string(i), kBgNames[i], out.bg == i);
  return list;
}

bool Editor::backgroundAction(const std::string& id)
{
  Mesh& m = camModel();
  RenderOutput& out = m.render;
  if (id.rfind("bgpreset:", 0) == 0) {
    const std::vector<BgPreset>& ps = bgPresets();
    const int i = std::atoi(id.c_str() + 9);
    if (i < 0 || i >= int(ps.size())) return false;
    out.bg = ps[size_t(i)].mode;
    out.bgColor = ps[size_t(i)].color;
    out.bgColor2 = ps[size_t(i)].color2;
    m.hasRender = true;
    say("Background: " + ps[size_t(i)].name);
    changed("Background");
    return true;
  }
  if (id.rfind("bgmode:", 0) == 0) {
    out.bg = std::max(0, std::min(3, std::atoi(id.c_str() + 7)));
    m.hasRender = true;
    changed("Background");
    return true;
  }
  if (id == "side:cam.bgFg" || id == "side:cam.bg2Fg") {
    if (!fgColor) return false;
    (id == "side:cam.bgFg" ? out.bgColor : out.bgColor2) = fgColor() | 0xff000000u;
    if (out.bg == kBgTransparent) out.bg = kBgColor;
    m.hasRender = true;
    changed("Background Color");
    return true;
  }
  return false;
}

} // namespace model3d
