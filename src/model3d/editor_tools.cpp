// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The Edit Mode tools driven by the mouse: Inset, Bevel, Knife, Poly Build, Smooth,
// Edge / Vertex Slide, Shrink / Fatten, Rip and the extrude variants.

#include "model3d/editor.h"

#include "model3d/canvas.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

constexpr uint32_t kKnifeLine = rgba(255, 214, 0);
constexpr uint32_t kKnifePoint = rgba(255, 90, 40);
constexpr uint32_t kBuildEdge = rgba(80, 220, 255);

std::string num(double v, int dec = 3)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, v);
  return buf;
}

Vec3 vsub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }

bool hitPlane(const Vec3& O, const Vec3& D, const Vec3& P0, const Vec3& N, Vec3& out)
{
  const double den = dot(D, N);
  if (std::abs(den) < 1e-12) return false;
  const double t = dot(vsub(P0, O), N) / den;
  out = {{O[0] + D[0] * t, O[1] + D[1] * t, O[2] + D[2] * t}};
  return true;
}

double segDist(double px, double py, double ax, double ay, double bx, double by)
{
  const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
  t = std::max(0.0, std::min(1.0, t));
  return std::hypot(ax + dx * t - px, ay + dy * t - py);
}

const char* toolName(MeshTool k)
{
  switch (k) {
    case MeshTool::Inset: return "Inset Faces";
    case MeshTool::Bevel: return "Bevel";
    case MeshTool::Smooth: return "Smooth Vertices";
    case MeshTool::Shrink: return "Shrink/Fatten";
    case MeshTool::EdgeSlide: return "Edge Slide";
    case MeshTool::VertexSlide: return "Vertex Slide";
    case MeshTool::Knife: return "Knife";
    case MeshTool::ExtrudeNormals: return "Extrude";
    default: return "";
  }
}

} // namespace

void Editor::endOtherTools()
{
  if (polyBuild) polyBuild = false;
  if (m_loop.active) {
    if (m_loop.sliding) loopCutFinish(true);   // the cut is made: keep it where it is
    else m_loop = LoopCutState();              // still choosing the edge: nothing to keep
  }
  m_dirty = true;
}

void Editor::toolSelection(const ToolResult& r)
{
  if (m_mode == SelectMode::Face) {
    if (!r.faces.empty()) selectFaces(r.faces);
    else {
      m_selF.clear();
      m_selV = r.verts;
    }
    return;
  }
  m_selV = r.verts;
  m_selF = r.faces;
}

bool Editor::startMeshTool(MeshTool kind, bool alt)
{
  const char* name = toolName(kind);
  if (m_objMode || tool != ToolAction::Model || m_animMode != AnimMode::None) {
    say(std::string(name) + " works in Edit Mode (Tab)");
    return false;
  }
  if (dragging()) return false;
  ToolState t;
  t.kind = kind;
  t.label = name;
  t.base = m_mesh;
  t.work = m_mesh;
  t.selV = m_selV;
  t.selF = m_selF;
  const std::set<int> sv = selVerts();
  std::set<int> around = sv;   // where the pivot is
  switch (kind) {
    case MeshTool::Inset:
      t.faces = targetFaces();
      if (t.faces.empty()) {
        say("Inset: select faces first (I)");
        return false;
      }
      break;
    case MeshTool::Bevel:
      t.vertsMode = alt;
      t.verts = sv;
      t.edges = selectedEdges(m_mesh, sv);
      if (alt ? sv.empty() : t.edges.empty()) {
        say(alt ? "Bevel Vertices: select vertices first (Ctrl+Shift+B)" : "Bevel: select edges first (Ctrl+B)");
        return false;
      }
      t.label = alt ? "Bevel Vertices" : "Bevel";
      break;
    case MeshTool::Smooth:
    case MeshTool::Shrink:
    case MeshTool::VertexSlide:
      t.verts = sv;
      if (sv.empty()) {
        say(std::string(name) + ": select vertices first");
        return false;
      }
      break;
    case MeshTool::EdgeSlide:
      t.rails = edgeSlideRails(m_mesh, sv);
      if (t.rails.empty()) {
        if (sv.empty()) {
          say("Edge Slide: select edges first");
          return false;
        }
        return startMeshTool(MeshTool::VertexSlide);   // lone vertices slide on their own
      }
      break;
    case MeshTool::Knife:
      break;
    default:
      return false;
  }
  if (around.empty())
    for (int fi : t.faces) around.insert(m_mesh.faces[size_t(fi)].v.begin(), m_mesh.faces[size_t(fi)].v.end());
  const RenderCamera cam = camera();
  t.x0 = m_mx >= 0 ? m_mx : cam.cx;
  t.y0 = m_my >= 0 ? m_my : cam.cy;
  Vec3 P{{0, 0, 0}};
  if (!around.empty()) P = pivotOf(around);
  if (!toScreen(P, t.px, t.py)) {
    t.px = cam.cx;
    t.py = cam.cy;
  }
  t.r0 = std::hypot(t.x0 - t.px, t.y0 - t.py);
  double x1, y1;
  const Vec3 Q{{P[0] + cam.R[0], P[1] + cam.R[1], P[2] + cam.R[2]}};
  const double ppu = toScreen(Q, x1, y1) ? std::hypot(x1 - t.px, y1 - t.py) : 100;
  t.wpp = 1 / std::max(1e-6, ppu);
  endOtherTools();
  m_tool = std::move(t);
  meshToolUpdate();
  return true;
}

void Editor::meshToolUpdate()
{
  ToolState& t = m_tool;
  if (t.kind == MeshTool::None) return;
  const double mx = m_mx >= 0 ? m_mx : t.x0, my = m_my >= 0 ? m_my : t.y0;
  const double r = std::hypot(mx - t.px, my - t.py);
  const double dx = mx - t.x0, dy = my - t.y0;
  const std::string keys = "  (click: OK, RMB/Esc: cancel)";
  switch (t.kind) {
    case MeshTool::Inset: {
      // as in Blender: thicker as the mouse goes toward the center of the faces
      t.amount = std::max(0.0, (t.r0 - r) * t.wpp);
      m_mesh = t.base;
      toolSelection(insetFaces(m_mesh, t.faces, t.amount, 0, t.individual));
      say("Inset: thickness " + num(t.amount) + (t.individual ? ", each face" : ", region") +
          "  (I: individual)" + keys);
      break;
    }
    case MeshTool::Bevel: {
      // as in Blender: wider as the mouse goes away from the center of the selection
      t.amount = std::max(0.0, (r - t.r0) * t.wpp);
      m_mesh = t.base;
      const ToolResult res = t.vertsMode ? bevelVerts(m_mesh, t.verts, t.amount)
                                         : bevelEdges(m_mesh, t.edges, t.amount, t.segments);
      if (!res.faces.empty()) toolSelection(res);
      else {
        m_selV = t.selV;
        m_selF = t.selF;
      }
      say(std::string(t.vertsMode ? "Bevel Vertices" : "Bevel") + ": width " + num(t.amount) +
          (t.vertsMode ? "" : ", " + std::to_string(t.segments) + " segment(s)  (wheel / +/-: segments)") +
          "  (V: edges / vertices)" + keys);
      break;
    }
    case MeshTool::Smooth: {
      t.amount = std::max(0.0, std::min(1.0, 0.5 + dx / 300));
      m_mesh = t.base;
      smoothVerts(m_mesh, t.verts, t.amount, t.segments);
      say("Smooth: factor " + num(t.amount, 2) + ", repeat " + std::to_string(t.segments) +
          "  (move left / right; wheel / +/-: repeat)" + keys);
      break;
    }
    case MeshTool::Shrink: {
      t.amount = (r - t.r0) * t.wpp;
      m_mesh = t.base;
      shrinkFatten(m_mesh, t.base, t.verts, t.amount);
      say("Shrink/Fatten: " + num(t.amount) + keys);
      break;
    }
    case MeshTool::EdgeSlide: {
      // the rail nearest to where the mouse started says which way is which
      const SlideRail* ref = nullptr;
      double best = 1e300;
      for (const SlideRail& rl : t.rails) {
        double x, y;
        if (!toScreen(t.base.verts[size_t(rl.v)].p, x, y)) continue;
        const double d = std::hypot(x - t.x0, y - t.y0);
        if (d < best && (rl.left >= 0 || rl.right >= 0)) {
          best = d;
          ref = &rl;
        }
      }
      double s = 0;
      if (ref) {
        double vx, vy, wx, wy;
        const bool left = ref->left >= 0;
        if (toScreen(t.base.verts[size_t(ref->v)].p, vx, vy) &&
            toScreen(t.base.verts[size_t(left ? ref->left : ref->right)].p, wx, wy)) {
          const double ex = wx - vx, ey = wy - vy, l2 = ex * ex + ey * ey;
          if (l2 > 1e-9) s = (dx * ex + dy * ey) / l2 * (left ? 1 : -1);
        }
      }
      t.amount = std::max(-1.0, std::min(1.0, s));
      m_mesh = t.base;
      edgeSlide(m_mesh, t.base, t.rails, t.amount);
      say("Edge Slide: " + num(t.amount, 2) + keys);
      break;
    }
    case MeshTool::VertexSlide: {
      m_mesh = t.base;
      std::map<int, std::set<int>> nb;
      for (const Face& f : t.base.faces)
        for (size_t k = 0; k < f.v.size(); ++k) {
          const int a = f.v[k], b = f.v[(k + 1) % f.v.size()];
          if (t.verts.count(a)) nb[a].insert(b);
          if (t.verts.count(b)) nb[b].insert(a);
        }
      for (const Edge& e : t.base.edges) {
        if (t.verts.count(e.a)) nb[e.a].insert(e.b);
        if (t.verts.count(e.b)) nb[e.b].insert(e.a);
      }
      double shown = 0;
      if (std::hypot(dx, dy) > 2)
        for (const auto& kv : nb) {
          double vx, vy;
          if (!toScreen(t.base.verts[size_t(kv.first)].p, vx, vy)) continue;
          int bw = -1;
          double bc = -2, bl2 = 0, bex = 0, bey = 0;
          for (int w : kv.second) {
            double wx, wy;
            if (!toScreen(t.base.verts[size_t(w)].p, wx, wy)) continue;
            const double ex = wx - vx, ey = wy - vy, l2 = ex * ex + ey * ey;
            if (l2 < 1e-9) continue;
            const double c = (dx * ex + dy * ey) / (std::sqrt(l2) * std::hypot(dx, dy));
            if (c > bc) {
              bc = c;
              bw = w;
              bl2 = l2;
              bex = ex;
              bey = ey;
            }
          }
          if (bw < 0) continue;
          const double s = std::max(0.0, std::min(1.0, (dx * bex + dy * bey) / bl2));
          const Vec3& p = t.base.verts[size_t(kv.first)].p;
          const Vec3& q = t.base.verts[size_t(bw)].p;
          m_mesh.verts[size_t(kv.first)].p = {{p[0] + (q[0] - p[0]) * s, p[1] + (q[1] - p[1]) * s, p[2] + (q[2] - p[2]) * s}};
          shown = s;
        }
      t.amount = shown;
      say("Vertex Slide: " + num(shown, 2) + "  (along the edge the mouse goes)" + keys);
      break;
    }
    case MeshTool::ExtrudeNormals: {
      t.amount = (r - t.r0) * t.wpp;
      m_mesh = t.work;
      for (const auto& vd : t.dirs) {
        Vec3& p = m_mesh.verts[size_t(vd.first)].p;
        const Vec3& o = t.work.verts[size_t(vd.first)].p;
        p = {{o[0] + vd.second[0] * t.amount, o[1] + vd.second[1] * t.amount, o[2] + vd.second[2] * t.amount}};
      }
      say(t.label + ": " + num(t.amount) + keys);
      break;
    }
    case MeshTool::Knife:
      say("Knife: click the points of the cut, Enter: cut, Backspace: undo a point, Z: cut through" +
          std::string(t.cutThrough ? " (on)" : "") + ", Esc: cancel");
      break;
    default:
      break;
  }
  m_dirty = true;
}

void Editor::meshToolFinish(bool cancel)
{
  ToolState t = std::move(m_tool);
  m_tool = ToolState();
  if (cancel) {
    m_mesh = std::move(t.base);
    m_selV = t.selV;
    m_selF = t.selF;
    say(t.label + " cancelled");
    m_dirty = true;
    return;
  }
  if (t.kind == MeshTool::Knife) {
    if (t.points.size() < 2) {
      say("Knife: click at least two points");
      return;
    }
    ensureRender();
    KnifeView view;
    view.project = [this](const Vec3& p, double& x, double& y, double& iz) { return toScreen(p, x, y, &iz); };
    if (!t.cutThrough) view.visible = [this](const Vec3& p) { return vertexVisible(p); };
    const ToolResult res = knifeCut(m_mesh, t.points, view, [this](int fi) { return isEditable(fi); });
    if (res.verts.empty()) {
      say("Knife: the line does not cut a face from side to side");
      return;
    }
    if (m_mode == SelectMode::Face) setSelectMode(SelectMode::Vertex);
    m_selV = res.verts;
    m_selF.clear();
    say("Knife: " + std::to_string(res.verts.size()) + " new vertices");
  }
  else
    m_msg.clear();
  m_dirty = true;
  changed(t.label);
}

bool Editor::meshToolKey(const KeyEvent& ev)
{
  ToolState& t = m_tool;
  const std::string& k = ev.key;
  if (k == "escape") {
    meshToolFinish(true);
    return true;
  }
  if (k == "enter" || k == "space" || k == " ") {
    meshToolFinish(false);
    return true;
  }
  const bool more = k == "+" || k == "=" || k == "pageup", less = k == "-" || k == "pagedown";
  if (t.kind == MeshTool::Inset && k == "i") t.individual = !t.individual;
  else if (t.kind == MeshTool::Bevel && k == "v") t.vertsMode = !t.vertsMode;
  else if ((t.kind == MeshTool::Bevel || t.kind == MeshTool::Smooth) && (more || less))
    t.segments = std::max(1, std::min(t.kind == MeshTool::Bevel ? 32 : 50, t.segments + (more ? 1 : -1)));
  else if (t.kind == MeshTool::Knife && k == "z") t.cutThrough = !t.cutThrough;
  else if (t.kind == MeshTool::Knife && k == "backspace" && !t.points.empty()) t.points.pop_back();
  else return true;   // the other keys wait for the tool to end
  meshToolUpdate();
  return true;
}

bool Editor::meshToolMouseDown(const MouseEvent& ev)
{
  if (ev.button == Button::Right) meshToolFinish(true);
  else if (ev.button == Button::Left) {
    if (m_tool.kind == MeshTool::Knife) {
      m_tool.points.push_back({{ev.x, ev.y}});
      m_dirty = true;
    }
    else
      meshToolFinish(false);
  }
  return true;
}

bool Editor::meshToolWheel(double dy)
{
  ToolState& t = m_tool;
  if (dy != 0 && (t.kind == MeshTool::Bevel || t.kind == MeshTool::Smooth)) {
    t.segments = std::max(1, std::min(t.kind == MeshTool::Bevel ? 32 : 50, t.segments + (dy < 0 ? 1 : -1)));
    meshToolUpdate();
  }
  return true;
}

void Editor::drawMeshTool(Canvas& cv) const
{
  if (m_tool.kind == MeshTool::Knife) {
    const auto& p = m_tool.points;
    for (size_t i = 0; i + 1 < p.size(); ++i) cv.line(p[i][0], p[i][1], p[i + 1][0], p[i + 1][1], kKnifeLine);
    if (!p.empty() && m_mx >= 0) cv.line(p.back()[0], p.back()[1], m_mx, m_my, kKnifeLine);
    for (const auto& q : p) cv.fillRect(int(std::floor(q[0])) - 2, int(std::floor(q[1])) - 2, 5, 5, kKnifePoint);
  }
  else if (m_tool.kind == MeshTool::Inset || m_tool.kind == MeshTool::Bevel || m_tool.kind == MeshTool::Shrink ||
           m_tool.kind == MeshTool::ExtrudeNormals) {
    // a line from the pivot to the mouse, as in other 3D editors
    if (m_mx >= 0) cv.line(m_tool.px, m_tool.py, m_mx, m_my, rgba(20, 20, 26, 160));
  }
  // Poly Build: the border edge a click would build on
  if (polyBuild && !m_objMode && m_tool.kind == MeshTool::None && m_drag.type == DragType::None && m_mx >= 0) {
    std::vector<EdgeKey> border;
    borderEdges(m_mesh, border, [this](int fi) { return isEditable(fi); });
    double best = 60;
    std::array<double, 4> seg{};
    bool found = false;
    for (const EdgeKey& e : border) {
      double ax, ay, bx, by;
      if (!toScreen(m_mesh.verts[size_t(e.first)].p, ax, ay) || !toScreen(m_mesh.verts[size_t(e.second)].p, bx, by)) continue;
      const double d = segDist(m_mx, m_my, ax, ay, bx, by);
      if (d < best) {
        best = d;
        seg = {{ax, ay, bx, by}};
        found = true;
      }
    }
    if (found) {
      cv.line(seg[0], seg[1], seg[2], seg[3], kBuildEdge);
      cv.line(seg[0], seg[1], m_mx, m_my, rgba(80, 220, 255, 120));
      cv.line(seg[2], seg[3], m_mx, m_my, rgba(80, 220, 255, 120));
    }
  }
}

bool Editor::polyBuildClick(const MouseEvent& ev)
{
  ensureRender();
  if (ev.mods.shift) {
    const int fi = pickFace(ev.x, ev.y);
    if (fi >= 0 && isEditable(fi)) {
      m_mesh.faces.erase(m_mesh.faces.begin() + fi);
      compact(m_mesh);
      m_selV.clear();
      m_selF.clear();
      say("Poly Build: face deleted");
      changed("Poly Build");
    }
    return true;
  }
  // as in Blender: Ctrl+click adds, a plain click selects and moves as usual
  if (!ev.mods.ctrl) return false;
  const std::optional<int> near = pickVertex(ev.x, ev.y);
  std::vector<EdgeKey> border;
  borderEdges(m_mesh, border, [this](int fi) { return isEditable(fi); });
  const EdgeKey* best = nullptr;
  double bd = 60;
  for (const EdgeKey& e : border) {
    if (near && (e.first == *near || e.second == *near)) continue;
    double ax, ay, bx, by;
    if (!toScreen(m_mesh.verts[size_t(e.first)].p, ax, ay) || !toScreen(m_mesh.verts[size_t(e.second)].p, bx, by)) continue;
    const double d = segDist(ev.x, ev.y, ax, ay, bx, by);
    if (d < bd) {
      bd = d;
      best = &e;
    }
  }
  if (!best) {
    say("Poly Build: Ctrl+click near a border edge (Ctrl+click a vertex: fill to it; Shift+click: delete a face)");
    return true;
  }
  const Vec3& a = m_mesh.verts[size_t(best->first)].p;
  const Vec3& b = m_mesh.verts[size_t(best->second)].p;
  const Vec3 mid{{(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2}};
  Vec3 O, D, hit = mid;
  rayAt(ev.x, ev.y, O, D);
  hitPlane(O, D, mid, camera().F, hit);
  const size_t nv = m_mesh.verts.size();
  const int f = polyBuildFace(m_mesh, best->first, best->second, hit, near ? *near : -1, density(),
                              std::max(1, m_tw), std::max(1, m_th));
  if (f < 0) {
    say("Poly Build: that edge is not on the border");
    return true;
  }
  m_selF.clear();
  m_selV.clear();
  if (m_mesh.verts.size() > nv) m_selV.insert(int(nv));
  if (m_mode == SelectMode::Face) m_selF.insert(f);
  say("Poly Build: face added");
  changed("Poly Build");
  return true;
}

bool Editor::startRip(bool fill)
{
  if (m_objMode || tool != ToolAction::Model || dragging()) {
    say("Rip works in Edit Mode (Tab)");
    return false;
  }
  if (m_mode == SelectMode::Face) {
    say("Rip: select vertices or edges (Vertex or Edge mode)");
    return false;
  }
  const std::set<int> sv = selVerts();
  if (sv.empty()) {
    say("Rip: select vertices or edges first (V)");
    return false;
  }
  Mesh pre = m_mesh;
  const std::set<int> selV0 = m_selV, selF0 = m_selF;
  const double mx = m_mx, my = m_my;
  endOtherTools();
  const ToolResult res = ripVerts(m_mesh, sv, [&](const Vec3& p) {
    double x, y;
    return toScreen(p, x, y) ? std::hypot(x - mx, y - my) : 1e9;
  }, fill);
  if (res.verts.empty()) {
    m_mesh = std::move(pre);
    say("Rip: nothing to tear here (inside the mesh a cut needs a selected edge chain)");
    return false;
  }
  m_selV = res.verts;
  m_selF.clear();
  const RenderCamera cam = camera();
  startMove(m_mx >= 0 ? m_mx : cam.cx, m_my >= 0 ? m_my : cam.cy, true, false);
  m_drag.snap = std::move(pre);
  m_drag.selV = selV0;
  m_drag.selF = selF0;
  m_drag.opLabel = fill ? "Rip Fill" : "Rip";
  m_dirty = true;
  say(m_drag.opLabel + ": move the torn side, click to confirm, RMB/Esc to cancel");
  return true;
}

bool Editor::extrudeVariant(const std::string& which)
{
  if (which == "region") return startExtrude();
  if (m_objMode || tool != ToolAction::Model || dragging()) {
    say("Extrude works in Edit Mode (Tab)");
    return false;
  }
  const std::set<int> sv = selVerts();
  endOtherTools();
  Mesh pre = m_mesh;
  const std::set<int> selV0 = m_selV, selF0 = m_selF;
  if (which == "normals" || which == "individual") {
    const std::set<int> tf = targetFaces();
    if (tf.empty()) {
      say("Extrude: select faces first");
      return false;
    }
    ToolState t;
    t.kind = MeshTool::ExtrudeNormals;
    t.base = pre;
    t.selV = selV0;
    t.selF = selF0;
    ToolResult res;
    if (which == "individual") {
      res = extrudeIndividual(m_mesh, tf, density(), std::max(1, m_tw), std::max(1, m_th), t.dirs);
      t.label = "Extrude Individual Faces";
    }
    else {
      res.verts = extrude(m_mesh, tf, 0, density(), std::max(1, m_tw), std::max(1, m_th));
      res.faces = tf;
      const std::vector<Vec3> n = vertexNormals(m_mesh);
      for (int v : res.verts) t.dirs.push_back({v, n[size_t(v)]});
      t.label = "Extrude Along Normals";
    }
    t.work = m_mesh;
    toolSelection(res);
    const RenderCamera cam = camera();
    t.x0 = m_mx >= 0 ? m_mx : cam.cx;
    t.y0 = m_my >= 0 ? m_my : cam.cy;
    const Vec3 P = pivotOf(res.verts);
    if (!toScreen(P, t.px, t.py)) {
      t.px = cam.cx;
      t.py = cam.cy;
    }
    t.r0 = std::hypot(t.x0 - t.px, t.y0 - t.py);
    double x1, y1;
    const Vec3 Q{{P[0] + cam.R[0], P[1] + cam.R[1], P[2] + cam.R[2]}};
    t.wpp = 1 / std::max(1e-6, toScreen(Q, x1, y1) ? std::hypot(x1 - t.px, y1 - t.py) : 100.0);
    m_tool = std::move(t);
    meshToolUpdate();
    return true;
  }
  ToolResult res;
  std::string label;
  if (which == "edges") {
    const std::set<EdgeKey> edges = selectedEdges(m_mesh, sv);
    if (edges.empty()) {
      say("Extrude Edges: select edges first");
      return false;
    }
    res = extrudeEdges(m_mesh, edges, density(), std::max(1, m_tw), std::max(1, m_th));
    label = "Extrude Edges";
  }
  else if (which == "verts") {
    if (sv.empty()) {
      say("Extrude Vertices: select vertices first");
      return false;
    }
    res = extrudeVerts(m_mesh, sv);
    label = "Extrude Vertices";
  }
  else
    return false;
  if (m_mode == SelectMode::Face) setSelectMode(which == "edges" ? SelectMode::Edge : SelectMode::Vertex);
  m_selV = res.verts;
  m_selF.clear();
  const RenderCamera cam = camera();
  startMove(m_mx >= 0 ? m_mx : cam.cx, m_my >= 0 ? m_my : cam.cy, true, false);
  m_drag.snap = std::move(pre);
  m_drag.selV = selV0;
  m_drag.selF = selF0;
  m_drag.opLabel = label;
  m_dirty = true;
  say(label + ": move the new part, click to confirm, RMB/Esc to cancel");
  return true;
}

} // namespace model3d
