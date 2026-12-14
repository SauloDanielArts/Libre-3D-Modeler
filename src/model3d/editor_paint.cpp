// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Painting on the model: the editor finds the texels under the mouse (and
// their mirrors) and tells the host, which stamps the brush on the image of
// the sprite and gives the new texels back for an immediate preview.

#include "model3d/editor.h"

#include "model3d/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

Vec3 add(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 sub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 mul(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }

bool inPoly(double x, double y, const std::vector<UV>& poly)
{
  bool inside = false;
  const size_t n = poly.size();
  for (size_t i = 0, j = n - 1; i < n; j = i++) {
    const double xi = poly[i].u, yi = poly[i].v, xj = poly[j].u, yj = poly[j].v;
    if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) inside = !inside;
  }
  return inside;
}

// a texel belongs to a face when one of these points of it is inside its UVs
const double kProbes[5][2] = {{0.5, 0.5}, {0.02, 0.02}, {0.98, 0.02}, {0.02, 0.98}, {0.98, 0.98}};

} // namespace

std::optional<Texel> Editor::texelAt(double x, double y) const
{
  const int px = int(std::floor(x / m_px)), py = int(std::floor(y / m_px));
  if (px < 0 || py < 0 || px >= m_buf.w || py >= m_buf.h) return std::nullopt;
  const size_t i = size_t(py) * m_buf.w + px;
  const int fi = m_buf.fid[i] - 1, ti = m_buf.ti[i] - 1;
  if (fi < 0 || ti < 0) return std::nullopt;
  const int stride = std::max(1, faceTexSize(fi).first);
  Texel t;
  t.x = ti % stride;
  t.y = ti / stride;
  t.face = fi;
  return t;
}

void Editor::drawBrushCursor(Canvas& cv) const
{
  const bool stamps = tool == ToolAction::Paint || tool == ToolAction::Erase;
  if (!stamps && tool != ToolAction::Fill && tool != ToolAction::Pick) return;
  if (m_animMode == AnimMode::Weight || m_mx < 0 || m_my < 0) return;
  if (m_drag.type != DragType::None && m_drag.type != DragType::Paint) return;
  // not over the bars, the sidebar, the timeline or the status line
  if (sideContains(m_mx, m_my) || m_my < ui(kHeaderH) || m_my >= m_h - kFootH - timelineH()) return;
  const std::optional<Texel> t = texelAt(m_mx, m_my);
  if (!t || t->face < 0 || t->face >= int(m_mesh.faces.size())) return;
  if (tool != ToolAction::Pick && !paintTarget(t->face)) return;   // not the selected object
  const Face& f = m_mesh.faces[t->face];
  if (f.v.size() < 3 || f.uv.size() != f.v.size()) return;

  // the point of the face under the mouse
  Vec3 O, D;
  rayAt(m_mx, m_my, O, D);
  const Vec3 n = faceNormal(m_mesh, f);
  const Vec3& A = m_mesh.verts[f.v[0]].p;
  const double den = dot(D, n);
  if (std::abs(den) < 1e-12) return;
  const Vec3 P = add(O, mul(D, dot(sub(A, O), n) / den));

  // the cross
  double sx, sy;
  if (toScreen(P, sx, sy)) {
    const double r = ui(5);
    cv.line(sx - r, sy, sx + r, sy, rgba(0, 0, 0, 200), 3);
    cv.line(sx, sy - r, sx, sy + r, rgba(0, 0, 0, 200), 3);
    cv.line(sx - r + 1, sy, sx + r - 1, sy, rgba(255, 255, 255));
    cv.line(sx, sy - r + 1, sx, sy + r - 1, rgba(255, 255, 255));
  }
  if (!stamps) return;

  // texture -> model on this face: P(u, v) = p0 + Pu (u - u0) + Pv (v - v0),
  // from the first triangle of the fan that is not flat in the texture
  Vec3 Pu{{0, 0, 0}}, Pv{{0, 0, 0}};
  bool ok = false;
  for (size_t k = 1; k + 1 < f.v.size() && !ok; ++k) {
    const Vec3 e1 = sub(m_mesh.verts[f.v[k]].p, A), e2 = sub(m_mesh.verts[f.v[k + 1]].p, A);
    const double du1 = f.uv[k].u - f.uv[0].u, dv1 = f.uv[k].v - f.uv[0].v;
    const double du2 = f.uv[k + 1].u - f.uv[0].u, dv2 = f.uv[k + 1].v - f.uv[0].v;
    const double det = du1 * dv2 - du2 * dv1;
    if (std::abs(det) < 1e-9) continue;
    Pu = mul(sub(mul(e1, dv2), mul(e2, dv1)), 1 / det);
    Pv = mul(sub(mul(e2, du1), mul(e1, du2)), 1 / det);
    ok = true;
  }
  if (!ok) return;
  // the texture point under the mouse
  const double a11 = dot(Pu, Pu), a12 = dot(Pu, Pv), a22 = dot(Pv, Pv);
  const double dd = a11 * a22 - a12 * a12;
  if (std::abs(dd) < 1e-18) return;
  const Vec3 d = sub(P, A);
  const double b1 = dot(d, Pu), b2 = dot(d, Pv);
  const double u = f.uv[0].u + (b1 * a22 - b2 * a12) / dd;
  const double v = f.uv[0].v + (a11 * b2 - a12 * b1) / dd;
  auto at = [&](double uu, double vv) { return add(P, add(mul(Pu, uu - u), mul(Pv, vv - v))); };

  // the pixels the brush covers (the stamp is at the texel under the mouse)
  const BrushShape& b = brushShape;
  const double x0 = std::floor(u) + b.x, y0 = std::floor(v) + b.y, x1 = x0 + b.w, y1 = y0 + b.h;
  std::vector<Vec3> outline;
  if (b.round && b.w > 2 && b.h > 2) {
    const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const int segs = 48;
    for (int i = 0; i < segs; ++i) {
      const double k = 6.283185307179586 * i / segs;
      outline.push_back(at(cx + std::cos(k) * b.w / 2, cy + std::sin(k) * b.h / 2));
    }
  }
  else
    outline = {at(x0, y0), at(x1, y0), at(x1, y1), at(x0, y1)};
  for (size_t i = 0; i < outline.size(); ++i) {
    double ax, ay, bx, by;
    if (toScreen(outline[i], ax, ay) && toScreen(outline[(i + 1) % outline.size()], bx, by))
      cv.ants(ax, ay, bx, by, rgba(0, 0, 0), rgba(255, 255, 255), 0);
  }
}

std::vector<Texel> Editor::mirrorTexels(double x, double y, const Texel& t) const
{
  std::vector<Texel> out;
  if (!mirrorOn() || t.face < 0 || t.face >= int(m_mesh.faces.size())) return out;
  const Face& f = m_mesh.faces[t.face];
  const Vec3 n = faceNormal(m_mesh, f);
  std::optional<Vec3> P = pointAtUV(m_mesh, f, t.x + 0.5, t.y + 0.5);
  if (!P) {
    Vec3 O, D;
    rayAt(x, y, O, D);
    const Vec3& A = m_mesh.verts[f.v[0]].p;
    const double den = dot(D, n);
    if (std::abs(den) < 1e-9) return out;
    const double k = dot(sub(A, O), n) / den;
    P = add(O, mul(D, k));
  }
  for (const Reflection& r : mirrorRefls()) {
    const Vec3 q = reflect(*P, r);
    const Vec3 rn = reflectDir(n, r);
    if (auto hit = surfaceUV(m_mesh, q, &rn, 0.05)) {
      Texel m;
      const std::pair<int, int> ts = faceTexSize(hit->face);
      const int tw = std::max(1, ts.first), th = std::max(1, ts.second);
      m.x = ((int(std::floor(hit->u)) % tw) + tw) % tw;
      m.y = ((int(std::floor(hit->v)) % th) + th) % th;
      m.face = hit->face;
      if (!(m.x == t.x && m.y == t.y)) out.push_back(m);
    }
  }
  return out;
}

std::vector<std::pair<int, int>> Editor::fillTexels(const std::function<uint32_t(int, int)>& get,
                                                    const Texel& t) const
{
  std::vector<std::pair<int, int>> out;
  const std::pair<int, int> ts = faceTexSize(t.face);
  const int tw = ts.first, th = ts.second;
  if (tw <= 0 || th <= 0 || t.x < 0 || t.y < 0 || t.x >= tw || t.y >= th) return out;
  std::vector<UV> poly;
  if (t.face >= 0 && t.face < int(m_mesh.faces.size())) poly = m_mesh.faces[t.face].uv;
  auto inside = [&](int x, int y) {
    if (poly.size() < 3) return true;
    for (int sy = -1; sy <= 1; ++sy)
      for (int sx = -1; sx <= 1; ++sx)
        for (const auto& pr : kProbes)
          if (inPoly(x + pr[0] + sx * tw, y + pr[1] + sy * th, poly)) return true;
    return false;
  };
  const uint32_t target = get(t.x, t.y);
  std::vector<char> seen(size_t(tw) * th, 0);
  std::vector<std::pair<int, int>> stack{{t.x, t.y}};
  while (!stack.empty()) {
    const auto [x, y] = stack.back();
    stack.pop_back();
    if (x < 0 || y < 0 || x >= tw || y >= th) continue;
    char& s = seen[size_t(y) * tw + x];
    if (s) continue;
    s = 1;
    if (get(x, y) != target || !inside(x, y)) continue;
    out.push_back({x, y});
    stack.push_back({x + 1, y});
    stack.push_back({x - 1, y});
    stack.push_back({x, y + 1});
    stack.push_back({x, y - 1});
  }
  return out;
}

std::set<std::pair<int, int>> Editor::coverTexels(const std::set<int>& faces) const
{
  std::set<std::pair<int, int>> cov;
  for (int fi : faces) {
    if (fi < 0 || fi >= int(m_mesh.faces.size())) continue;
    const std::pair<int, int> ts = faceTexSize(fi);
    const int tw = std::max(1, ts.first), th = std::max(1, ts.second);
    const std::vector<UV>& poly = m_mesh.faces[fi].uv;
    if (poly.size() < 3) continue;
    double u0 = 1e300, v0 = 1e300, u1 = -1e300, v1 = -1e300;
    for (const UV& t : poly) {
      u0 = std::min(u0, t.u);
      v0 = std::min(v0, t.v);
      u1 = std::max(u1, t.u);
      v1 = std::max(v1, t.v);
    }
    if ((u1 - u0) * (v1 - v0) > 4.0 * tw * th) continue;
    for (int y = int(std::floor(v0)); y < int(std::ceil(v1)); ++y)
      for (int x = int(std::floor(u0)); x < int(std::ceil(u1)); ++x)
        for (const auto& pr : kProbes)
          if (inPoly(x + pr[0], y + pr[1], poly)) {
            cov.insert({((y % th) + th) % th, ((x % tw) + tw) % tw});
            break;
          }
  }
  // (y, x) pairs above keep the rows together; give them back as (x, y)
  std::set<std::pair<int, int>> out;
  for (const auto& p : cov) out.insert({p.second, p.first});
  return out;
}

void Editor::setTexel(int x, int y, uint32_t rgba)
{
  if (x < 0 || y < 0 || x >= m_tw || y >= m_th || m_tex.empty()) return;
  uint32_t& c = m_tex[size_t(y) * m_tw + x];
  if (c == rgba) return;
  c = rgba;
  m_dirty = true;
}

void Editor::setUvTexel(int x, int y, uint32_t rgba)
{
  if (x < 0 || y < 0 || x >= m_tw || y >= m_th || m_uvTex.size() != size_t(m_tw) * m_th) return;
  m_uvTex[size_t(y) * m_tw + x] = rgba;
}

bool Editor::paintTarget(int face) const
{
  if (face < 0 || face >= int(m_mesh.faces.size())) return false;
  const int obj = m_mesh.faces[face].obj;
  // Edit Mode: the objects being edited; otherwise the selected objects (none: any)
  const std::set<int>& only = m_objMode ? m_selObj : m_editObjs;
  return only.empty() || only.count(obj) > 0;
}

void Editor::stampAt(double x, double y, std::vector<Texel>& out)
{
  const std::optional<Texel> t = texelAt(x, y);
  if (!t || !paintTarget(t->face) || !paintableFace(t->face)) return;
  Drag& d = m_drag;
  if (d.lastTexel && d.lastTexel->x == t->x && d.lastTexel->y == t->y) return;
  d.lastTexel = t;
  out.push_back(*t);
  for (const Texel& m : mirrorTexels(x, y, *t))
    if (paintTarget(m.face) && paintableFace(m.face)) out.push_back(m);
}

bool Editor::paintDown(const MouseEvent& ev)
{
  ensureRender();
  const bool secondary = ev.button == Button::Right;
  // only the selected object is painted; with nothing selected, painting on an
  // object's mesh (Object Mode) selects it and makes it the active object
  const int paintFace = tool != ToolAction::Pick ? pickFace(ev.x, ev.y) : -1;
  const int paintObj = paintFace >= 0 ? m_mesh.faces[paintFace].obj : 0;
  if (paintFace >= 0 && !paintTarget(paintFace)) {
    say("Paint: only the selected object is painted (select another to paint it)");
    return true;
  }
  if (paintFace >= 0 && !paintableFace(paintFace)) {
    say(kNoMaterialPaint);
    return true;
  }
  if (m_objMode && m_animMode == AnimMode::None) {
    const int fi = paintFace;
    if (fi >= 0) {
      const int obj = m_mesh.faces[fi].obj;
      if (!m_selF.count(fi)) {
        m_selF = facesOfObjects({obj});
        m_selV.clear();
      }
      m_activeObj = obj;
      m_dirty = true;
      updateSelectionForObjects();
    }
  }
  if (tool == ToolAction::Pick) {
    const int px = int(std::floor(ev.x / m_px)), py = int(std::floor(ev.y / m_px));
    if (px < 0 || py < 0 || px >= m_buf.w || py >= m_buf.h) return true;
    const size_t i = size_t(py) * m_buf.w + px;
    PaintEvent e;
    e.kind = PaintEvent::Pick;
    e.secondary = secondary;
    const int ti = m_buf.cti[i] - 1;
    if (m_buf.cfid[i] > 0 && ti >= 0 && m_tw > 0) {
      const int stride = std::max(1, faceTexSize(m_buf.cfid[i] - 1).first);
      e.color = texelColor(m_buf.cfid[i] - 1, ti % stride, ti / stride);
    }
    char buf[40];
    std::snprintf(buf, sizeof(buf), "Picked: #%02x%02x%02x", unsigned(e.color & 255),
                  unsigned((e.color >> 8) & 255), unsigned((e.color >> 16) & 255));
    say(((e.color >> 24) & 255) == 0 ? std::string("Picked: transparent") : std::string(buf));
    if (onPaint) onPaint(e);
    return true;
  }
  if (tool == ToolAction::Fill) {
    const std::optional<Texel> t = texelAt(ev.x, ev.y);
    PaintEvent e;
    e.kind = PaintEvent::Fill;
    e.secondary = secondary;
    e.atlas = paintFace >= 0 && m_mesh.faces[paintFace].slot != 0;
    e.mat = paintFace >= 0 ? m_mesh.faces[paintFace].mat : 0;
    if (!m_objMode && !targetFaces().empty()) {
      if (paintFace < 0) e.mat = m_mesh.faces[size_t(*targetFaces().begin())].mat;
      // Edit Mode with faces selected: fill them all (those with a material)
      std::set<int> fill;
      for (int fi : targetFaces())
        if (paintableFace(fi)) fill.insert(fi);
      if (fill.empty()) {
        say(kNoMaterialPaint);
        return true;
      }
      const std::set<std::pair<int, int>> cover = coverTexels(fill);
      for (const auto& p : bleedFill(std::vector<std::pair<int, int>>(cover.begin(), cover.end()), fill)) {
        Texel c;
        c.x = p.first;
        c.y = p.second;
        e.texels.push_back(c);
      }
      if (onPaint) onPaint(e);
      say("Filled the selected faces");
      if (!e.atlas) keyPaintedObject(m_activeObj);
      return true;
    }
    if (!t || !paintTarget(t->face) || !paintableFace(t->face)) return true;
    e.texels.push_back(*t);
    for (const Texel& m : mirrorTexels(ev.x, ev.y, *t))
      if (paintTarget(m.face) && paintableFace(m.face)) e.texels.push_back(m);
    // a single texel without a face means "flood fill from here"
    if (onPaint) onPaint(e);
    if (!e.atlas) keyPaintedObject(paintObj);
    return true;
  }
  // Paint / Erase: a stroke
  Drag d;
  d.type = DragType::Paint;
  d.x0 = d.x1 = d.px = ev.x;   // px, py: the last point of the stroke
  d.y0 = d.y1 = d.py = ev.y;
  d.secondary = secondary;
  // the drawings of an expression are shared by every frame: no keyframe for them
  d.paintObj = paintFace >= 0 && m_mesh.faces[paintFace].slot != 0 ? 0 : paintObj;
  m_drag = std::move(d);
  PaintEvent b;
  b.kind = PaintEvent::Begin;
  b.secondary = secondary;
  b.atlas = paintFace >= 0 && m_mesh.faces[paintFace].slot != 0;
  b.mat = paintFace >= 0 ? m_mesh.faces[paintFace].mat : 0;
  if (onPaint) onPaint(b);
  PaintEvent s;
  s.kind = PaintEvent::Stamp;
  s.secondary = secondary;
  stampAt(ev.x, ev.y, s.texels);
  if (!s.texels.empty() && onPaint) onPaint(s);
  return true;
}

void Editor::paintTo(double x, double y)
{
  Drag& d = m_drag;
  ensureRender();
  const double lx = d.px, ly = d.py;
  const int steps = std::max(1, int(std::max(std::abs(x - lx), std::abs(y - ly)) / std::max(1, m_px)));
  PaintEvent s;
  s.kind = PaintEvent::Stamp;
  s.secondary = d.secondary;
  for (int i = 1; i <= steps; ++i) {
    const double t = double(i) / steps;
    stampAt(lx + (x - lx) * t, ly + (y - ly) * t, s.texels);
  }
  d.px = x;
  d.py = y;
  if (!s.texels.empty() && onPaint) onPaint(s);
}

} // namespace model3d
