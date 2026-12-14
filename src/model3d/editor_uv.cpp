// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The UV view (UV Editing): the texture with the UVs of the faces over it.
// It shares the model and the selection with the 3D view: select and move
// UVs (whole faces or corners), pan, zoom and paint on the texture.

#include "model3d/editor.h"

#include "model3d/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

namespace col {
constexpr uint32_t win = rgba(0x62, 0x56, 0x60);
constexpr uint32_t check1 = rgba(0x80, 0x80, 0x80);
constexpr uint32_t check2 = rgba(0xc0, 0xc0, 0xc0);
constexpr uint32_t texBorder = rgba(0, 0, 0);
constexpr uint32_t pixGrid = rgba(0, 0, 0, 40);
constexpr uint32_t antsA = rgba(0, 0, 0);
constexpr uint32_t antsB = rgba(255, 255, 255);
constexpr uint32_t antsDimA = rgba(0, 0, 0, 90);
constexpr uint32_t antsDimB = rgba(255, 255, 255, 90);
constexpr uint32_t selShade = rgba(0, 0, 0, 70);
constexpr uint32_t vert = rgba(20, 20, 26);
} // namespace col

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

bool sameUV(const UV& a, const UV& b) { return std::abs(a.u - b.u) < 1e-6 && std::abs(a.v - b.v) < 1e-6; }

} // namespace

void Editor::uvResize(int w, int h)
{
  if (w == m_uv.w && h == m_uv.h) return;
  m_uv.w = std::max(1, w);
  m_uv.h = std::max(1, h);
  if (!m_uv.fitted) uvFit();
}

void Editor::uvFit()
{
  int tw = 0, th = 0;
  uvImage(tw, th);
  tw = std::max(1, tw);
  th = std::max(1, th);
  if (m_uv.w <= 0 || m_uv.h <= 0) return;
  m_uv.zoom = std::max(1.0, std::min(double(m_uv.w - 20) / tw, double(m_uv.h - 20 - ui(kHeaderH)) / th));
  m_uv.panX = tw / 2.0;
  m_uv.panY = th / 2.0;
  m_uv.fitted = true;
}

void Editor::uvToScreen(double u, double v, double& x, double& y) const
{
  x = m_uv.w / 2.0 + (u - m_uv.panX) * m_uv.zoom;
  y = (m_uv.h + ui(kHeaderH)) / 2.0 + (v - m_uv.panY) * m_uv.zoom;
}

void Editor::screenToUV(double x, double y, double& u, double& v) const
{
  u = (x - m_uv.w / 2.0) / m_uv.zoom + m_uv.panX;
  v = (y - (m_uv.h + ui(kHeaderH)) / 2.0) / m_uv.zoom + m_uv.panY;
}

bool Editor::uvVisible(int fi) const
{
  if (m_objMode) {
    if (m_selObj.empty()) return true;
    return fi >= 0 && fi < int(m_mesh.faces.size()) && m_selObj.count(m_mesh.faces[fi].obj) > 0;
  }
  return isEditable(fi);
}

// ===== drawing =====

void Editor::uvPaint(std::vector<uint32_t>& px)
{
  const int W = m_uv.w, H = m_uv.h;
  px.assign(size_t(W) * H, col::win);
  Canvas cv(px, W, H);
  // the active material's texture (none: the default material, gray, is not drawn)
  int iw = 0, ih = 0;
  const uint32_t* shown = uvImage(iw, ih);
  const int tw = std::max(1, iw), th = std::max(1, ih);
  const double z = m_uv.zoom;
  double x0, y0, x1, y1;
  uvToScreen(0, 0, x0, y0);
  uvToScreen(tw, th, x1, y1);

  // the texture, repeated around (dim) as UVs may go past its border
  const bool hasTex = shown != nullptr;
  for (int y = 0; y < H; ++y) {
    const double v = (y + 0.5 - (H + ui(kHeaderH)) / 2.0) / z + m_uv.panY;
    const int ty = int(std::floor(v));
    const int wy = ((ty % th) + th) % th;
    const bool inY = ty >= 0 && ty < th;
    for (int x = 0; x < W; ++x) {
      const double u = (x + 0.5 - W / 2.0) / z + m_uv.panX;
      const int tx = int(std::floor(u));
      if (tx < -tw || tx >= 2 * tw || ty < -th || ty >= 2 * th) continue;
      const bool center = inY && tx >= 0 && tx < tw;
      const int wx = ((tx % tw) + tw) % tw;
      if (center) {
        // a checkerboard of 8 texels behind the transparent parts
        const bool c = ((wx / 8) + (wy / 8)) & 1;
        cv.blend(x, y, c ? col::check1 : col::check2);
      }
      if (!hasTex) continue;
      uint32_t c = shown[size_t(wy) * tw + wx];
      if (!center) {
        const int a = int(((c >> 24) & 255) * 60 / 255);
        c = (c & 0x00ffffffu) | (uint32_t(a) << 24);
      }
      cv.blend(x, y, c);
    }
  }
  if (z >= 8) {
    for (int i = 0; i <= tw; ++i) {
      const double x = std::floor(x0 + i * z);
      cv.line(x, y0, x, y1, col::pixGrid);
    }
    for (int j = 0; j <= th; ++j) {
      const double y = std::floor(y0 + j * z);
      cv.line(x0, y, x1, y, col::pixGrid);
    }
  }
  cv.strokeRect(int(std::floor(x0)) - 1, int(std::floor(y0)) - 1, int(std::floor(tw * z + 0.5)) + 2,
                int(std::floor(th * z + 0.5)) + 2, col::texBorder);

  // the Face tab: the cells of the active expression, numbered, the one shown now bright
  const Anim& an = model().anim;
  if (sideOpen && sideTab == "face" && !an.slots.empty()) {
    const int s = std::max(1, std::min(int(an.slots.size()), activeSlot));
    const ExprSlot& sl = an.slots[s - 1];
    const int cur = slotCell(model(), s, m_frame, &m_ov);
    double lo[2], hi[2];
    if (slotBounds(model(), s, lo, hi))
      for (int c = 1; c <= int(sl.cells.size()); ++c) {
        double ax, ay, bx, by;
        uvToScreen(lo[0] + sl.cells[c - 1][0], lo[1] + sl.cells[c - 1][1], ax, ay);
        uvToScreen(hi[0] + sl.cells[c - 1][0], hi[1] + sl.cells[c - 1][1], bx, by);
        const uint32_t col = c == cur ? rgba(255, 196, 60) : rgba(120, 190, 255, 200);
        const int x = int(std::floor(ax)), y = int(std::floor(ay));
        const int w = std::max(2, int(std::floor(bx)) - x), h = std::max(2, int(std::floor(by)) - y);
        cv.strokeRect(x, y, w, h, col);
        if (c == cur) cv.strokeRect(x - 1, y - 1, w + 2, h + 2, col);
        const std::string n = std::to_string(c);
        cv.fillRect(x + 1, y + 1, Canvas::textWidth(n.c_str()) + 3, 7, rgba(0, 0, 0, 170));
        cv.text(x + 2, y + 2, n.c_str(), col);
      }
  }

  const Mesh& m = m_mesh;
  const std::set<int> tf = targetFaces();
  auto edge = [&](const UV& a, const UV& b, uint32_t ca, uint32_t cb) {
    double ax, ay, bx, by;
    uvToScreen(a.u, a.v, ax, ay);
    uvToScreen(b.u, b.v, bx, by);
    cv.ants(ax, ay, bx, by, ca, cb, antsPhase);
  };
  // the other faces: dim ants, each UV edge once
  std::set<std::array<long long, 4>> seen;
  auto key = [](const UV& a, const UV& b) {
    std::array<long long, 4> k{{std::llround(a.u * 1e4), std::llround(a.v * 1e4), std::llround(b.u * 1e4),
                                std::llround(b.v * 1e4)}};
    if (std::make_pair(k[2], k[3]) < std::make_pair(k[0], k[1])) {
      std::swap(k[0], k[2]);
      std::swap(k[1], k[3]);
    }
    return k;
  };
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    if (tf.count(fi) || !uvVisible(fi)) continue;
    const auto& uv = m.faces[fi].uv;
    for (size_t k = 0; k < uv.size(); ++k) {
      const UV& a = uv[k];
      const UV& b = uv[(k + 1) % uv.size()];
      if (seen.insert(key(a, b)).second) edge(a, b, col::antsDimA, col::antsDimB);
    }
  }
  // the selected faces: shaded, with ants
  for (int fi : tf) {
    const auto& uv = m.faces[fi].uv;
    std::vector<double> xs, ys;
    for (const UV& t : uv) {
      double x, y;
      uvToScreen(t.u, t.v, x, y);
      xs.push_back(x);
      ys.push_back(y);
    }
    if (xs.size() >= 3) cv.fillPolygon(xs, ys, col::selShade);
    for (size_t k = 0; k < uv.size(); ++k) edge(uv[k], uv[(k + 1) % uv.size()], col::antsA, col::antsB);
  }
  // corners
  const bool faceMode = m_objMode || m_mode == SelectMode::Face;
  if (faceMode) {
    if (!m_objMode)
      for (int fi : tf)
        for (const UV& t : m.faces[fi].uv) {
          double x, y;
          uvToScreen(t.u, t.v, x, y);
          cv.handleBox(x, y, 5);
        }
  }
  else {
    for (int fi = 0; fi < int(m.faces.size()); ++fi) {
      const Face& f = m.faces[fi];
      for (int k = 0; k < int(f.uv.size()); ++k) {
        double x, y;
        uvToScreen(f.uv[k].u, f.uv[k].v, x, y);
        if (m_uv.sel.count({fi, k})) cv.handleBox(x, y, 5);
        else if (m_selV.count(f.v[k])) cv.fillRect(int(std::floor(x)) - 1, int(std::floor(y)) - 1, 3, 3, col::vert);
      }
    }
  }
  if (m_uv.drag == UvDrag::Box) {
    cv.antsRect(int(std::min(m_uv.x0, m_uv.x1)), int(std::min(m_uv.y0, m_uv.y1)), int(std::max(m_uv.x0, m_uv.x1)),
                int(std::max(m_uv.y0, m_uv.y1)), col::antsA, col::antsB, antsPhase);
  }
}

std::vector<Editor::UvWireEdge> Editor::uvWire() const
{
  std::vector<UvWireEdge> out;
  const Mesh& m = m_mesh;
  const std::set<int> tf = targetFaces();
  std::set<std::array<long long, 4>> seen;
  auto key = [](const UV& a, const UV& b) {
    std::array<long long, 4> k{{std::llround(a.u * 1e4), std::llround(a.v * 1e4), std::llround(b.u * 1e4),
                                std::llround(b.v * 1e4)}};
    if (std::make_pair(k[2], k[3]) < std::make_pair(k[0], k[1])) {
      std::swap(k[0], k[2]);
      std::swap(k[1], k[3]);
    }
    return k;
  };
  // the selected faces first: an edge they share with another face is drawn as selected
  for (int pass = 0; pass < 2; ++pass)
    for (int fi = 0; fi < int(m.faces.size()); ++fi) {
      const bool sel = tf.count(fi) > 0;
      if (sel != (pass == 0) || !uvVisible(fi)) continue;
      const auto& uv = m.faces[fi].uv;
      for (size_t k = 0; k < uv.size(); ++k) {
        const UV& a = uv[k];
        const UV& b = uv[(k + 1) % uv.size()];
        if (seen.insert(key(a, b)).second) out.push_back({a.u, a.v, b.u, b.v, sel});
      }
    }
  return out;
}

// ===== input =====

std::optional<Texel> Editor::uvTexelAt(double x, double y) const
{
  int tw = 0, th = 0;
  uvImage(tw, th);
  if (tw <= 0 || th <= 0) return std::nullopt;
  double u, v;
  screenToUV(x, y, u, v);
  Texel t;
  t.x = ((int(std::floor(u)) % tw) + tw) % tw;
  t.y = ((int(std::floor(v)) % th) + th) % th;
  // the face whose UVs hold the point (for fills); the selected ones first
  for (int fi = int(m_mesh.faces.size()) - 1; fi >= 0; --fi)
    if (uvVisible(fi) && inPoly(u, v, m_mesh.faces[fi].uv) &&
        (t.face < 0 || (m_selF.count(fi) && !m_selF.count(t.face))))
      t.face = fi;
  return t;
}

bool Editor::uvPaintDown(const MouseEvent& ev)
{
  const bool secondary = ev.button == Button::Right;
  const std::optional<Texel> t = uvTexelAt(ev.x, ev.y);
  if (!t) return true;
  {
    // only a material's texture is painted (the default material is a gray)
    int tw = 0, th = 0;
    if (!uvImage(tw, th)) {
      say(kNoMaterialPaint);
      return true;
    }
  }
  if (tool == ToolAction::Pick) {
    PaintEvent e;
    e.kind = PaintEvent::Pick;
    e.secondary = secondary;
    double u, v;
    screenToUV(ev.x, ev.y, u, v);
    int tw = 0, th = 0;
    if (uvImage(tw, th) && u >= 0 && v >= 0 && u < tw && v < th && t->face >= 0)
      e.color = texelColor(t->face, t->x, t->y);
    if (onPaint) onPaint(e);
    return true;
  }
  if (tool == ToolAction::Fill) {
    PaintEvent e;
    e.kind = PaintEvent::Fill;
    e.secondary = secondary;
    e.mat = activeMaterial();   // UV Editing shows the active material's texture
    Texel s = *t;
    if (s.face < 0) s.face = -2;   // no face: flood the whole texture
    e.texels.push_back(s);
    if (onPaint) onPaint(e);
    return true;
  }
  m_uv.drag = UvDrag::Paint;
  m_uv.secondary = secondary;
  m_uv.lx = ev.x;
  m_uv.ly = ev.y;
  m_uv.lastTexel = std::make_pair(t->x, t->y);
  PaintEvent b;
  b.kind = PaintEvent::Begin;
  b.secondary = secondary;
  b.mat = activeMaterial();
  if (onPaint) onPaint(b);
  PaintEvent s;
  s.kind = PaintEvent::Stamp;
  s.secondary = secondary;
  s.texels.push_back(*t);
  if (onPaint) onPaint(s);
  return true;
}

bool Editor::uvMouseDown(const MouseEvent& ev)
{
  if (m_uv.drag != UvDrag::None) return true;
  m_uv.x0 = m_uv.x1 = ev.x;
  m_uv.y0 = m_uv.y1 = ev.y;
  m_uv.shift = ev.mods.shift;
  m_uv.started = false;
  m_uv.clickOnlyFace = -1;
  const bool painting = tool == ToolAction::Paint || tool == ToolAction::Erase || tool == ToolAction::Fill ||
                        tool == ToolAction::Pick;
  if (painting && (ev.button == Button::Left || ev.button == Button::Right)) {
    if (!uvPaintAllowed && tool != ToolAction::Pick) {
      say("UV Editing is in UV mode: switch it to Paint mode to paint the texture");
      return true;
    }
    return uvPaintDown(ev);
  }
  if (ev.button == Button::Middle || ev.button == Button::Right ||
      (ev.button == Button::Left && tool == ToolAction::Pan)) {
    m_uv.drag = UvDrag::Pan;
    m_uv.panX0 = m_uv.panX;
    m_uv.panY0 = m_uv.panY;
    return true;
  }
  if (ev.button != Button::Left) return false;
  if (tool == ToolAction::Zoom) {
    MouseEvent z = ev;
    return uvWheel(z, 0, ev.mods.alt || ev.mods.shift ? 1 : -1);
  }
  if (tool != ToolAction::Model) return false;

  Mesh& m = m_mesh;
  auto startMove = [&](std::vector<UvMoved> pts) {
    m_uv.drag = UvDrag::Move;
    m_uv.pts = std::move(pts);
    m_uv.snap = m;
  };
  double u, v;
  screenToUV(ev.x, ev.y, u, v);
  const bool faceMode = m_objMode || m_mode == SelectMode::Face;

  if (!faceMode) {
    // the nearest UV corner: it and the corners at the same place
    std::optional<std::pair<int, int>> best;
    double bd = 8 * 8;
    for (int fi = 0; fi < int(m.faces.size()); ++fi) {
      if (!uvVisible(fi)) continue;
      const auto& uv = m.faces[fi].uv;
      for (int k = 0; k < int(uv.size()); ++k) {
        double x, y;
        uvToScreen(uv[k].u, uv[k].v, x, y);
        const double d = (x - ev.x) * (x - ev.x) + (y - ev.y) * (y - ev.y);
        if (d < bd) {
          bd = d;
          best = std::make_pair(fi, k);
        }
      }
    }
    if (!best) {
      m_uv.drag = UvDrag::Box;
      return true;
    }
    const UV t0 = m.faces[best->first].uv[best->second];
    std::set<std::pair<int, int>> group;
    for (int fj = 0; fj < int(m.faces.size()); ++fj)
      for (int kk = 0; kk < int(m.faces[fj].uv.size()); ++kk)
        if (sameUV(m.faces[fj].uv[kk], t0)) group.insert({fj, kk});
    if (ev.mods.shift) {
      const bool on = !m_uv.sel.count(*best);
      for (const auto& g : group) {
        if (on) m_uv.sel.insert(g);
        else m_uv.sel.erase(g);
      }
    }
    else if (!m_uv.sel.count(*best))
      m_uv.sel = group;
    if (m_uv.sel.count(*best)) {
      std::vector<UvMoved> pts;
      for (const auto& s : m_uv.sel)
        if (s.first < int(m.faces.size()) && s.second < int(m.faces[s.first].uv.size()))
          pts.push_back({s.first, s.second, m.faces[s.first].uv[s.second]});
      startMove(pts);
    }
    return true;
  }

  // face mode: a corner of the selected faces moves with its twins
  const std::set<int> tf = targetFaces();
  if (!m_objMode) {
    std::optional<UV> corner;
    double cd = 6 * 6;
    for (int fi : tf)
      for (const UV& t : m.faces[fi].uv) {
        double x, y;
        uvToScreen(t.u, t.v, x, y);
        const double d = (x - ev.x) * (x - ev.x) + (y - ev.y) * (y - ev.y);
        if (d <= cd) {
          cd = d;
          corner = t;
        }
      }
    if (corner) {
      std::vector<UvMoved> pts;
      for (int fi : tf)
        for (int k = 0; k < int(m.faces[fi].uv.size()); ++k)
          if (sameUV(m.faces[fi].uv[k], *corner)) pts.push_back({fi, k, m.faces[fi].uv[k]});
      startMove(pts);
      return true;
    }
  }
  int hit = -1;
  for (int fi = int(m.faces.size()) - 1; fi >= 0; --fi)
    if (uvVisible(fi) && inPoly(u, v, m.faces[fi].uv) && (hit < 0 || (tf.count(fi) && !tf.count(hit)))) hit = fi;
  if (hit < 0) {
    if (m_objMode) m_uv.drag = UvDrag::Pan, m_uv.panX0 = m_uv.panX, m_uv.panY0 = m_uv.panY;
    else m_uv.drag = UvDrag::Box;
    return true;
  }
  if (m_objMode) {
    // Object Mode: drag the UVs of the selected objects
    if (!tf.count(hit)) return true;
  }
  else {
    if (ev.mods.shift) {
      if (m_selF.count(hit)) m_selF.erase(hit);
      else m_selF.insert(hit);
    }
    else if (!m_selF.count(hit))
      m_selF = {hit};
    m_dirty = true;
    if (!m_selF.count(hit)) return true;
    if (!ev.mods.shift) m_uv.clickOnlyFace = hit;
  }
  std::vector<UvMoved> pts;
  for (int fi : targetFaces())
    for (int k = 0; k < int(m.faces[fi].uv.size()); ++k) pts.push_back({fi, k, m.faces[fi].uv[k]});
  startMove(pts);
  return true;
}

bool Editor::uvMouseMove(const MouseEvent& ev)
{
  if (m_uv.drag == UvDrag::None) return false;
  const double dx = ev.x - m_uv.x0, dy = ev.y - m_uv.y0;
  m_uv.x1 = ev.x;
  m_uv.y1 = ev.y;
  switch (m_uv.drag) {
    case UvDrag::Pan:
      m_uv.panX = m_uv.panX0 - dx / m_uv.zoom;
      m_uv.panY = m_uv.panY0 - dy / m_uv.zoom;
      break;
    case UvDrag::Move: {
      // whole texels
      const double du = std::round(dx / m_uv.zoom), dv = std::round(dy / m_uv.zoom);
      if (du == 0 && dv == 0 && !m_uv.started) return true;
      m_uv.started = true;
      for (const UvMoved& p : m_uv.pts) {
        UV& t = m_mesh.faces[p.face].uv[p.corner];
        t.u = p.uv.u + du;
        t.v = p.uv.v + dv;
      }
      char buf[48];
      std::snprintf(buf, sizeof(buf), "UV move %g, %g", du, dv);
      say(buf);
      m_dirty = true;
      break;
    }
    case UvDrag::Paint: {
      const int steps = std::max(1, int(std::max(std::abs(ev.x - m_uv.lx), std::abs(ev.y - m_uv.ly)) /
                                        std::max(1.0, m_uv.zoom)));
      PaintEvent s;
      s.kind = PaintEvent::Stamp;
      s.secondary = m_uv.secondary;
      for (int i = 1; i <= steps; ++i) {
        const double t = double(i) / steps;
        const auto tx = uvTexelAt(m_uv.lx + (ev.x - m_uv.lx) * t, m_uv.ly + (ev.y - m_uv.ly) * t);
        if (!tx) continue;
        if (m_uv.lastTexel && m_uv.lastTexel->first == tx->x && m_uv.lastTexel->second == tx->y) continue;
        m_uv.lastTexel = std::make_pair(tx->x, tx->y);
        s.texels.push_back(*tx);
      }
      m_uv.lx = ev.x;
      m_uv.ly = ev.y;
      if (!s.texels.empty() && onPaint) onPaint(s);
      break;
    }
    default:
      break;
  }
  return true;
}

bool Editor::uvMouseUp(const MouseEvent& ev)
{
  if (m_uv.drag == UvDrag::None) return false;
  const UvDrag kind = m_uv.drag;
  m_uv.drag = UvDrag::None;
  m_uv.x1 = ev.x;
  m_uv.y1 = ev.y;
  switch (kind) {
    case UvDrag::Move:
      if (m_uv.started) {
        m_msg.clear();
        changed("UV Move");
      }
      else if (m_uv.clickOnlyFace >= 0) {
        m_selF = {m_uv.clickOnlyFace};
        m_dirty = true;
      }
      m_uv.pts.clear();
      m_uv.snap = Mesh();
      break;
    case UvDrag::Box: {
      const double x0 = std::min(m_uv.x0, m_uv.x1), x1 = std::max(m_uv.x0, m_uv.x1);
      const double y0 = std::min(m_uv.y0, m_uv.y1), y1 = std::max(m_uv.y0, m_uv.y1);
      const bool tiny = x1 - x0 < 3 && y1 - y0 < 3;
      auto in = [&](const UV& t) {
        double x, y;
        uvToScreen(t.u, t.v, x, y);
        return x >= x0 && x <= x1 && y >= y0 && y <= y1;
      };
      if (m_mode != SelectMode::Face) {
        if (!m_uv.shift) m_uv.sel.clear();
        if (!tiny)
          for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
            if (uvVisible(fi))
              for (int k = 0; k < int(m_mesh.faces[fi].uv.size()); ++k)
                if (in(m_mesh.faces[fi].uv[k])) m_uv.sel.insert({fi, k});
      }
      else {
        if (!m_uv.shift) m_selF.clear();
        if (!tiny)
          for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
            if (!uvVisible(fi)) continue;
            bool all = true;
            for (const UV& t : m_mesh.faces[fi].uv)
              if (!in(t)) all = false;
            if (all) m_selF.insert(fi);
          }
      }
      m_dirty = true;
      break;
    }
    case UvDrag::Paint: {
      PaintEvent e;
      e.kind = PaintEvent::End;
      e.secondary = m_uv.secondary;
      if (onPaint) onPaint(e);
      m_uv.lastTexel.reset();
      break;
    }
    default:
      break;
  }
  return true;
}

bool Editor::uvWheel(const MouseEvent& ev, double dx, double dy)
{
  if (dy == 0) return false;
  double u, v;
  screenToUV(ev.x, ev.y, u, v);
  const double f = dy < 0 ? 1.25 : 1 / 1.25;
  m_uv.zoom = std::max(0.25, std::min(64.0, m_uv.zoom * f));
  double u2, v2;
  screenToUV(ev.x, ev.y, u2, v2);
  m_uv.panX += u - u2;
  m_uv.panY += v - v2;
  return true;
}

bool Editor::uvKeyDown(const KeyEvent& ev)
{
  const std::string& k = ev.key;
  if (k == "escape" && m_uv.drag == UvDrag::Move) {
    m_mesh = m_uv.snap;
    m_uv.drag = UvDrag::None;
    m_uv.pts.clear();
    m_dirty = true;
    say("UV move cancelled");
    return true;
  }
  if (m_uv.drag != UvDrag::None) return true;
  if (k == "home" || k == ".") {
    uvFit();
    return true;
  }
  if (k == "a" && !ev.mods.ctrl && !ev.mods.shift) {
    if (ev.mods.alt) {
      m_uv.sel.clear();
      opDeselect();
    }
    else if (m_mode != SelectMode::Face && !m_objMode) {
      m_uv.sel.clear();
      for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
        if (uvVisible(fi))
          for (int k2 = 0; k2 < int(m_mesh.faces[fi].uv.size()); ++k2) m_uv.sel.insert({fi, k2});
    }
    else
      opSelectAll();
    return true;
  }
  // the keys that work on the selection as in the 3D view
  static const char* const shared[] = {"tab", "u", "l", "1", "2", "3"};
  for (const char* s : shared)
    if (k == s && !ev.numpad) {
      if (k == "1" || k == "2" || k == "3") {
        if (m_objMode || ev.mods.ctrl) return false;
        setSelectMode(k == "1" ? SelectMode::Vertex : k == "2" ? SelectMode::Edge : SelectMode::Face);
        return true;
      }
      return keyDown(ev);
    }
  return false;
}

} // namespace model3d
