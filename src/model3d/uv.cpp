// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <utility>

namespace model3d {

namespace {

const double kHuge = std::numeric_limits<double>::infinity();

double roundPx(double x) { return std::floor(x + 0.5); }

int floorMod(long long a, int n)
{
  long long r = a % n;
  return int(r < 0 ? r + n : r);
}

void projectFace(const Mesh& m, Face& f, const Vec3& R, const Vec3& U, double scale)
{
  for (std::size_t k = 0; k < f.v.size(); ++k) {
    const Vec3& p = m.verts[f.v[k]].p;
    f.uv[k] = UV{dot(p, R) * scale, -dot(p, U) * scale};
  }
}

void roundFace(Face& f)
{
  for (UV& t : f.uv) { t.u = roundPx(t.u); t.v = roundPx(t.v); }
}

void translateUV(const std::vector<Face*>& faces, double du, double dv)
{
  for (Face* f : faces)
    for (UV& t : f->uv) { t.u += du; t.v += dv; }
}

Rect boundsOf(const std::vector<Face*>& faces)
{
  std::vector<const Face*> c(faces.begin(), faces.end());
  return uvBounds(c);
}

struct Island {
  std::vector<int> faces;
  int side;
};

// connected faces (sharing an edge) that face the same main axis
std::vector<Island> islands(const Mesh& m, const std::vector<int>& faceIdx)
{
  std::map<int, int> side;
  for (int fi : faceIdx)
    side[fi] = axisBasis(faceNormal(m, m.faces[fi])).side;
  std::map<std::pair<int, int>, std::vector<int>> edgeFaces;
  for (int fi : faceIdx) {
    const Face& f = m.faces[fi];
    const std::size_t n = f.v.size();
    for (std::size_t i = 0; i < n; ++i) {
      int a = f.v[i], b = f.v[(i + 1) % n];
      if (a > b) std::swap(a, b);
      edgeFaces[{a, b}].push_back(fi);
    }
  }
  std::set<int> seen;
  std::vector<Island> out;
  for (int fi : faceIdx) {
    if (seen.count(fi)) continue;
    Island isl;
    isl.side = side[fi];
    std::vector<int> stack{fi};
    seen.insert(fi);
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      isl.faces.push_back(c);
      const Face& f = m.faces[c];
      const std::size_t n = f.v.size();
      for (std::size_t i = 0; i < n; ++i) {
        int a = f.v[i], b = f.v[(i + 1) % n];
        if (a > b) std::swap(a, b);
        for (int o : edgeFaces[{a, b}]) {
          if (!seen.count(o) && side[o] == side[c]) { seen.insert(o); stack.push_back(o); }
        }
      }
    }
    out.push_back(std::move(isl));
  }
  return out;
}

struct Box {
  std::vector<Face*> fs;
  std::map<const Face*, std::vector<UV>> pts;   // layoutAt only
  double u0 = 0, v0 = 0, w = 0, h = 0;
  double x = 0, y = 0;
};

void sortBoxes(std::vector<Box>& boxes)
{
  std::stable_sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) {
    if (a.h != b.h) return a.h > b.h;
    return a.w > b.w;
  });
}

// first free place for each box, scanning rows from the top left
bool packBoxes(std::vector<Box>& boxes, int tw, int th, const std::vector<Rect>& occupied, int gap)
{
  std::vector<Rect> rects = occupied;
  auto isFree = [&](double x, double y, double w, double h, double& skip) {
    const double x0 = x - gap, y0 = y - gap, x1 = x + w + gap, y1 = y + h + gap;
    for (const Rect& r : rects) {
      if (x0 < r[2] && x1 > r[0] && y0 < r[3] && y1 > r[1]) { skip = r[2]; return false; }
    }
    return true;
  };
  for (Box& b : boxes) {
    bool placed = false;
    for (double y = gap; y <= th - b.h - gap; y += 1) {
      double x = gap;
      while (x <= tw - b.w - gap) {
        double skip = 0;
        if (isFree(x, y, b.w, b.h, skip)) { b.x = x; b.y = y; placed = true; break; }
        x = std::max(x + 1, std::floor(skip) + gap);
      }
      if (placed) break;
    }
    if (!placed) return false;
    rects.push_back(Rect{{b.x, b.y, b.x + b.w, b.y + b.h}});
  }
  return true;
}

std::vector<Face*> facesOf(Mesh& m, const std::vector<int>& idx)
{
  std::vector<Face*> fs;
  for (int fi : idx) fs.push_back(&m.faces[fi]);
  return fs;
}

// lays the islands out at scale s; changes the UVs only when it fits and apply is set
bool layoutAt(Mesh& m, const std::vector<Island>& isl, double s, int tw, int th, int gap, bool apply)
{
  std::vector<Box> boxes;
  for (const Island& I : isl) {
    Box b;
    b.fs = facesOf(m, I.faces);
    const AxisBasis ab = axisBasis(faceNormal(m, *b.fs[0]));
    double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
    for (Face* f : b.fs) {
      std::vector<UV> list;
      for (int vi : f->v) {
        const Vec3& p = m.verts[vi].p;
        const double u = roundPx(dot(p, ab.R) * s), w = roundPx(-dot(p, ab.U) * s);
        list.push_back(UV{u, w});
        u0 = std::min(u0, u); v0 = std::min(v0, w); u1 = std::max(u1, u); v1 = std::max(v1, w);
      }
      b.pts[f] = std::move(list);
    }
    b.u0 = u0; b.v0 = v0; b.w = u1 - u0; b.h = v1 - v0;
    boxes.push_back(std::move(b));
  }
  sortBoxes(boxes);
  if (!packBoxes(boxes, tw, th, {}, gap)) return false;
  if (apply) {
    for (Box& b : boxes)
      for (Face* f : b.fs) {
        const std::vector<UV>& pts = b.pts[f];
        for (std::size_t k = 0; k < pts.size(); ++k)
          f->uv[k] = UV{pts[k].u - b.u0 + b.x, pts[k].v - b.v0 + b.y};
      }
  }
  return true;
}

} // anonymous namespace

AxisBasis axisBasis(const Vec3& n)
{
  const double ax = std::fabs(n[0]), ay = std::fabs(n[1]), az = std::fabs(n[2]);
  if (ay >= ax && ay >= az) {
    if (n[1] >= 0) return AxisBasis{Vec3{{1, 0, 0}}, Vec3{{0, 0, -1}}, 0};
    return AxisBasis{Vec3{{1, 0, 0}}, Vec3{{0, 0, 1}}, 1};
  }
  if (ax >= az) {
    if (n[0] >= 0) return AxisBasis{Vec3{{0, 0, -1}}, Vec3{{0, 1, 0}}, 2};
    return AxisBasis{Vec3{{0, 0, 1}}, Vec3{{0, 1, 0}}, 3};
  }
  if (n[2] >= 0) return AxisBasis{Vec3{{1, 0, 0}}, Vec3{{0, 1, 0}}, 4};
  return AxisBasis{Vec3{{-1, 0, 0}}, Vec3{{0, 1, 0}}, 5};
}

Rect uvBounds(const std::vector<const Face*>& faces)
{
  double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
  for (const Face* f : faces)
    for (const UV& t : f->uv) {
      u0 = std::min(u0, t.u); v0 = std::min(v0, t.v);
      u1 = std::max(u1, t.u); v1 = std::max(v1, t.v);
    }
  return Rect{{u0, v0, u1, v1}};
}

void boxUV(Mesh& m, Face& f, double scale, int tw, int th)
{
  const AxisBasis ab = axisBasis(faceNormal(m, f));
  projectFace(m, f, ab.R, ab.U, scale);
  roundFace(f);
  const Rect r = uvBounds({&f});
  translateUV({&f}, -std::floor(r[0] / tw) * tw, -std::floor(r[1] / th) * th);
}

std::vector<Rect> usedUVRects(const Mesh& m, const std::set<int>& exclude, int tw, int th)
{
  std::vector<Rect> out;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    if (exclude.count(int(fi))) continue;
    const Rect r = uvBounds({&m.faces[fi]});
    if (r[2] > r[0] && r[3] > r[1] && r[0] < tw && r[1] < th && r[2] > 0 && r[3] > 0)
      out.push_back(r);
  }
  return out;
}

double unwrap(Mesh& m, const std::vector<int>& faceIdx, double scale, int tw, int th,
              const std::vector<Rect>& occupied)
{
  if (faceIdx.empty()) return 0;
  const std::vector<Island> isl = islands(m, faceIdx);
  double s = scale;
  for (int tries = 0; tries < 30; ++tries) {
    std::vector<Box> boxes;
    for (const Island& I : isl) {
      Box b;
      b.fs = facesOf(m, I.faces);
      const AxisBasis ab = axisBasis(faceNormal(m, *b.fs[0]));
      for (Face* f : b.fs) projectFace(m, *f, ab.R, ab.U, s);
      for (Face* f : b.fs) roundFace(*f);
      const Rect r = boundsOf(b.fs);
      translateUV(b.fs, -r[0], -r[1]);
      b.w = r[2] - r[0];
      b.h = r[3] - r[1];
      boxes.push_back(std::move(b));
    }
    sortBoxes(boxes);
    if (packBoxes(boxes, tw, th, occupied, 1)) {
      for (Box& b : boxes) translateUV(b.fs, b.x, b.y);
      return s;
    }
    s *= 0.85;
    if (s < 1) return 0;
  }
  return 0;
}

double fitUnwrap(Mesh& m, const std::vector<int>& faceIdx, int tw, int th, int gap)
{
  if (faceIdx.empty()) return 0;
  const std::vector<Island> isl = islands(m, faceIdx);

  double area = 0;
  for (const Island& I : isl) {
    const AxisBasis ab = axisBasis(faceNormal(m, m.faces[I.faces[0]]));
    double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
    for (int fi : I.faces)
      for (int vi : m.faces[fi].v) {
        const Vec3& p = m.verts[vi].p;
        const double u = dot(p, ab.R), w = -dot(p, ab.U);
        u0 = std::min(u0, u); v0 = std::min(v0, w); u1 = std::max(u1, u); v1 = std::max(v1, w);
      }
    area += std::max(u1 - u0, 1e-3) * std::max(v1 - v0, 1e-3);
  }
  long long hi = std::max(1LL, (long long)std::floor(std::sqrt(double(tw) * th / area)) + 1);
  long long lo = 1, best = 0;
  while (lo <= hi) {
    const long long mid = (lo + hi) / 2;
    if (layoutAt(m, isl, double(mid), tw, th, gap, false)) { best = mid; lo = mid + 1; }
    else hi = mid - 1;
  }
  if (best) {
    layoutAt(m, isl, double(best), tw, th, gap, true);
    return double(best);
  }
  for (double s : {0.5, 0.25, 0.125})
    if (layoutAt(m, isl, s, tw, th, gap, true)) return s;
  return 0;
}

double autoUV(Mesh& m, const std::vector<int>& faceIdx, double scale, int tw, int th)
{
  const std::set<int> set(faceIdx.begin(), faceIdx.end());
  const double s = unwrap(m, faceIdx, scale, tw, th, usedUVRects(m, set, tw, th));
  if (s > 0 && s >= scale * 0.5) return s;
  for (int fi : faceIdx) boxUV(m, m.faces[fi], scale, tw, th);
  return 0;
}

namespace {

double area3D(const Mesh& m, const Face& f)
{
  if (f.v.size() < 3) return 0;
  const Vec3& o = m.verts[f.v[0]].p;
  Vec3 sum{{0, 0, 0}};
  for (std::size_t k = 1; k + 1 < f.v.size(); ++k) {
    const Vec3& a = m.verts[f.v[k]].p;
    const Vec3& b = m.verts[f.v[k + 1]].p;
    const Vec3 c = cross(Vec3{{a[0] - o[0], a[1] - o[1], a[2] - o[2]}}, Vec3{{b[0] - o[0], b[1] - o[1], b[2] - o[2]}});
    for (int i = 0; i < 3; ++i) sum[i] += c[i];
  }
  return 0.5 * std::sqrt(dot(sum, sum));
}

double areaUV(const Face& f)
{
  double a = 0;
  const std::size_t n = f.uv.size();
  for (std::size_t k = 0; k < n; ++k) {
    const UV& p = f.uv[k];
    const UV& q = f.uv[(k + 1) % n];
    a += p.u * q.v - q.u * p.v;
  }
  return 0.5 * std::fabs(a);
}

// the axes a plane with normal n is laid out on: up is the world's up where it can be
AxisBasis planeBasis(const Vec3& n)
{
  const Vec3 y{{0, 1, 0}};
  const double d = dot(y, n);
  Vec3 up{{y[0] - n[0] * d, y[1] - n[1] * d, y[2] - n[2] * d}};
  if (dot(up, up) < 0.01) return axisBasis(n);   // a floor or a ceiling
  up = normalize(up);
  AxisBasis b;
  b.U = up;
  b.R = normalize(cross(up, n));
  b.side = axisBasis(n).side;
  return b;
}

// connected faces in one plane
std::vector<std::vector<int>> planeGroups(const Mesh& m, const std::vector<int>& faceIdx)
{
  std::map<int, Vec3> normal;
  for (int fi : faceIdx) normal[fi] = faceNormal(m, m.faces[fi]);
  std::map<std::pair<int, int>, std::vector<int>> edgeFaces;
  for (int fi : faceIdx) {
    const Face& f = m.faces[fi];
    for (std::size_t i = 0; i < f.v.size(); ++i) {
      int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
      if (a > b) std::swap(a, b);
      edgeFaces[{a, b}].push_back(fi);
    }
  }
  auto samePlane = [&](int f0, int f1) {
    const Vec3& n0 = normal[f0];
    if (dot(n0, normal[f1]) < 0.9995) return false;
    const Vec3& p0 = m.verts[m.faces[f0].v[0]].p;
    for (int vi : m.faces[f1].v) {
      const Vec3& p = m.verts[vi].p;
      if (std::fabs(dot(n0, Vec3{{p[0] - p0[0], p[1] - p0[1], p[2] - p0[2]}})) > 1e-4) return false;
    }
    return true;
  };
  std::set<int> seen;
  std::vector<std::vector<int>> out;
  for (int fi : faceIdx) {
    if (seen.count(fi)) continue;
    std::vector<int> group, stack{fi};
    seen.insert(fi);
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      group.push_back(c);
      const Face& f = m.faces[c];
      for (std::size_t i = 0; i < f.v.size(); ++i) {
        int a = f.v[i], b = f.v[(i + 1) % f.v.size()];
        if (a > b) std::swap(a, b);
        for (int o : edgeFaces[{a, b}])
          if (!seen.count(o) && samePlane(fi, o)) {
            seen.insert(o);
            stack.push_back(o);
          }
      }
    }
    out.push_back(std::move(group));
  }
  return out;
}

// a corner's place, to find faces that only touch (their corners not joined in the mesh)
using PosKey = std::array<long long, 3>;
PosKey posKey(const Vec3& p)
{
  return PosKey{{std::llround(p[0] * 1e4), std::llround(p[1] * 1e4), std::llround(p[2] * 1e4)}};
}
using EdgeKey = std::pair<PosKey, PosKey>;
EdgeKey edgeKey(const Mesh& m, int a, int b)
{
  PosKey ka = posKey(m.verts[size_t(a)].p), kb = posKey(m.verts[size_t(b)].p);
  if (kb < ka) std::swap(ka, kb);
  return {ka, kb};
}
// the faces on each edge (by position): face, first corner of the edge
std::map<EdgeKey, std::vector<std::pair<int, int>>> edgesByPlace(const Mesh& m, const std::vector<int>& faceIdx)
{
  std::map<EdgeKey, std::vector<std::pair<int, int>>> out;
  for (int fi : faceIdx) {
    const Face& f = m.faces[size_t(fi)];
    for (std::size_t i = 0; i < f.v.size(); ++i)
      out[edgeKey(m, f.v[i], f.v[(i + 1) % f.v.size()])].push_back({fi, int(i)});
  }
  return out;
}

// the faces of one piece unfolded flat at density (not rounded): the first lies on its plane,
// each other turns about the edge it shares with one already laid, to the far side of it
std::map<int, std::vector<UV>> unfold(const Mesh& m, const std::vector<int>& piece, double density)
{
  std::map<int, std::vector<UV>> out;
  if (piece.empty()) return out;
  const std::set<int> in(piece.begin(), piece.end());
  const auto edges = edgesByPlace(m, piece);
  const int root = piece[0];
  {
    const Face& f = m.faces[size_t(root)];
    const AxisBasis ab = planeBasis(faceNormal(m, f));
    std::vector<UV> list;
    for (int vi : f.v) {
      const Vec3& p = m.verts[size_t(vi)].p;
      list.push_back(UV{dot(p, ab.R) * density, -dot(p, ab.U) * density});
    }
    out[root] = std::move(list);
  }
  std::vector<int> queue{root};
  for (std::size_t qi = 0; qi < queue.size(); ++qi) {
    const int c = queue[qi];
    const Face& fc = m.faces[size_t(c)];
    const std::vector<UV> C = out[c];
    const std::size_t n = fc.v.size();
    double cu = 0, cv = 0;
    for (const UV& t : C) { cu += t.u; cv += t.v; }
    cu /= double(n); cv /= double(n);
    for (std::size_t i = 0; i < n; ++i) {
      const int va = fc.v[i], vb = fc.v[(i + 1) % n];
      auto it = edges.find(edgeKey(m, va, vb));
      if (it == edges.end()) continue;
      const Vec3& Pa = m.verts[size_t(va)].p;
      const Vec3& Pb = m.verts[size_t(vb)].p;
      const Vec3 e{{Pb[0] - Pa[0], Pb[1] - Pa[1], Pb[2] - Pa[2]}};
      const double len = std::sqrt(dot(e, e));
      const UV& A2 = C[i];
      const UV& B2 = C[(i + 1) % n];
      const double du = B2.u - A2.u, dv = B2.v - A2.v, len2 = std::sqrt(du * du + dv * dv);
      if (len < 1e-9 || len2 < 1e-9) continue;
      const double Eu = du / len2, Ev = dv / len2;
      double Nu = -Ev, Nv = Eu;
      // to the far side of the face already laid
      if ((cu - A2.u) * Nu + (cv - A2.v) * Nv > 0) { Nu = -Nu; Nv = -Nv; }
      const double k = len2 / len;
      for (const std::pair<int, int>& fo : it->second) {
        const int o = fo.first;
        if (o == c || out.count(o) || !in.count(o)) continue;
        const Face& f = m.faces[size_t(o)];
        std::vector<UV> list;
        for (int vi : f.v) {
          const Vec3& p = m.verts[size_t(vi)].p;
          const Vec3 d{{p[0] - Pa[0], p[1] - Pa[1], p[2] - Pa[2]}};
          const double along = dot(d, e) / len;
          const Vec3 perp{{d[0] - e[0] * along / len, d[1] - e[1] * along / len, d[2] - e[2] * along / len}};
          const double h = std::sqrt(dot(perp, perp));
          list.push_back(UV{A2.u + (Eu * along + Nu * h) * k, A2.v + (Ev * along + Nv * h) * k});
        }
        out[o] = std::move(list);
        queue.push_back(o);
      }
    }
  }
  return out;
}

// the box of points laid at 0, 0 (rounded to pixels)
Box boxOfPoints(Mesh& m, std::map<int, std::vector<UV>>& pts)
{
  Box b;
  double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
  for (auto& kv : pts) {
    Face* f = &m.faces[size_t(kv.first)];
    b.fs.push_back(f);
    std::vector<UV> list;
    for (const UV& t : kv.second) {
      const UV r{roundPx(t.u), roundPx(t.v)};
      list.push_back(r);
      u0 = std::min(u0, r.u); v0 = std::min(v0, r.v); u1 = std::max(u1, r.u); v1 = std::max(v1, r.v);
    }
    b.pts[f] = std::move(list);
  }
  b.u0 = u0; b.v0 = v0;
  b.w = std::max(1.0, u1 - u0);
  b.h = std::max(1.0, v1 - v0);
  return b;
}

// the groups laid flat at density, as boxes at 0, 0 (their points in pts), largest first
std::vector<Box> flatBoxes(Mesh& m, const std::vector<std::vector<int>>& groups, double density)
{
  std::vector<Box> boxes;
  for (const std::vector<int>& g : groups) {
    Box b;
    b.fs = facesOf(m, g);
    const AxisBasis ab = planeBasis(faceNormal(m, *b.fs[0]));
    double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
    for (Face* f : b.fs) {
      std::vector<UV> list;
      for (int vi : f->v) {
        const Vec3& p = m.verts[vi].p;
        const double u = roundPx(dot(p, ab.R) * density), w = roundPx(-dot(p, ab.U) * density);
        list.push_back(UV{u, w});
        u0 = std::min(u0, u); v0 = std::min(v0, w); u1 = std::max(u1, u); v1 = std::max(v1, w);
      }
      b.pts[f] = std::move(list);
    }
    b.u0 = u0; b.v0 = v0;
    b.w = std::max(1.0, u1 - u0);   // a face too small for one pixel still gets one
    b.h = std::max(1.0, v1 - v0);
    boxes.push_back(std::move(b));
  }
  sortBoxes(boxes);
  return boxes;
}

// The units the pixel art unwrap packs: stacked faces that follow another are left out
// (followers), joined pieces are unfolded, the other faces go by plane. Largest first.
std::vector<Box> unitBoxes(Mesh& m, const std::vector<int>& faceIdx, double density, std::vector<int>* followers)
{
  std::vector<int> rest;
  std::map<int, std::vector<int>> joined;
  for (int fi : faceIdx) {
    const Face& f = m.faces[size_t(fi)];
    if (f.stack > 0) {
      const int lead = stackLeader(m, fi);
      if (lead >= 0 && lead != fi) {
        if (followers) followers->push_back(fi);
        continue;
      }
    }
    if (f.join > 0) joined[f.join].push_back(fi);
    else rest.push_back(fi);
  }
  std::vector<Box> boxes = flatBoxes(m, planeGroups(m, rest), density);
  for (auto& kv : joined)
    for (const std::vector<int>& piece : facePieces(m, kv.second)) {
      std::map<int, std::vector<UV>> pts = unfold(m, piece, density);
      boxes.push_back(boxOfPoints(m, pts));
    }
  sortBoxes(boxes);
  return boxes;
}

} // anonymous namespace

std::vector<int> linkedUVFaces(const Mesh& m, const std::vector<int>& faceIdx)
{
  std::set<int> stacks, joins, out;
  for (int fi : faceIdx) {
    if (fi < 0 || fi >= int(m.faces.size())) continue;
    out.insert(fi);
    if (m.faces[size_t(fi)].stack > 0) stacks.insert(m.faces[size_t(fi)].stack);
    if (m.faces[size_t(fi)].join > 0) joins.insert(m.faces[size_t(fi)].join);
  }
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (stacks.count(m.faces[size_t(fi)].stack) || joins.count(m.faces[size_t(fi)].join)) out.insert(fi);
  return std::vector<int>(out.begin(), out.end());
}

int stackLeader(const Mesh& m, int face)
{
  if (face < 0 || face >= int(m.faces.size()) || m.faces[size_t(face)].stack <= 0) return -1;
  const int g = m.faces[size_t(face)].stack;
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (m.faces[size_t(fi)].stack == g) return fi;
  return -1;
}

std::vector<std::vector<int>> facePieces(const Mesh& m, const std::vector<int>& faceIdx)
{
  const auto edges = edgesByPlace(m, faceIdx);
  std::set<int> seen;
  std::vector<std::vector<int>> out;
  for (int fi : faceIdx) {
    if (seen.count(fi)) continue;
    std::vector<int> piece, stack{fi};
    seen.insert(fi);
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      piece.push_back(c);
      const Face& f = m.faces[size_t(c)];
      for (std::size_t i = 0; i < f.v.size(); ++i) {
        auto it = edges.find(edgeKey(m, f.v[i], f.v[(i + 1) % f.v.size()]));
        if (it == edges.end()) continue;
        for (const std::pair<int, int>& fo : it->second)
          if (!seen.count(fo.first)) {
            seen.insert(fo.first);
            stack.push_back(fo.first);
          }
      }
    }
    out.push_back(std::move(piece));
  }
  return out;
}

void layFlat(Mesh& m, const std::vector<int>& faceIdx, double density, double u, double v)
{
  if (faceIdx.empty() || density <= 0) return;
  std::map<int, std::vector<UV>> pts = unfold(m, faceIdx, density);
  // faces of other pieces: each on its own plane
  for (int fi : faceIdx)
    if (!pts.count(fi)) {
      std::map<int, std::vector<UV>> one = unfold(m, {fi}, density);
      pts[fi] = one[fi];
    }
  Box b = boxOfPoints(m, pts);
  for (Face* f : b.fs) {
    const std::vector<UV>& list = b.pts[f];
    for (std::size_t k = 0; k < list.size() && k < f->uv.size(); ++k)
      f->uv[k] = UV{list[k].u - b.u0 + u, list[k].v - b.v0 + v};
  }
}

double measureDensity(const Mesh& m, const std::vector<int>& faceIdx)
{
  double a3 = 0, a2 = 0;
  for (int fi : faceIdx) {
    if (fi < 0 || fi >= int(m.faces.size())) continue;
    const Face& f = m.faces[fi];
    a3 += area3D(m, f);
    a2 += areaUV(f);
  }
  if (a3 <= 1e-12 || a2 <= 0) return 0;
  return std::sqrt(a2 / a3);
}

bool pixelUnwrap(Mesh& m, const std::vector<int>& faceIdx, double density, int tw, int th,
                 const std::vector<Rect>& occupied, int gap)
{
  if (faceIdx.empty() || density <= 0) return false;
  std::vector<int> followers;
  std::vector<Box> boxes = unitBoxes(m, faceIdx, density, &followers);
  if (!packBoxes(boxes, tw, th, occupied, gap)) return false;
  for (Box& b : boxes)
    for (Face* f : b.fs) {
      const std::vector<UV>& pts = b.pts[f];
      for (std::size_t k = 0; k < pts.size(); ++k) f->uv[k] = UV{pts[k].u - b.u0 + b.x, pts[k].v - b.v0 + b.y};
    }
  // stacked faces: on the place of the face they follow
  for (int fi : followers) {
    const int lead = stackLeader(m, fi);
    const Rect r = uvBounds({&m.faces[size_t(lead)]});
    layFlat(m, {fi}, density, r[0], r[1]);
  }
  return true;
}

std::pair<int, int> pixelUnwrapSize(const Mesh& m, const std::vector<int>& faceIdx, double density,
                                    int maxSide, int gap)
{
  if (faceIdx.empty() || density <= 0) return {0, 0};
  Mesh work = m;   // the boxes point into its faces
  std::vector<Box> boxes = unitBoxes(work, faceIdx, density, nullptr);
  double need = 0, wMax = 0, hMax = 0;
  for (const Box& b : boxes) {
    need += (b.w + gap) * (b.h + gap);
    wMax = std::max(wMax, b.w + 2 * gap);
    hMax = std::max(hMax, b.h + 2 * gap);
  }
  // the sizes by area (the squarer first), from the smallest that could hold the boxes
  std::vector<std::pair<int, int>> sizes;
  for (int w = 8; w <= maxSide; w *= 2)
    for (int h = 8; h <= maxSide; h *= 2)
      if (w >= wMax && h >= hMax && double(w) * h >= need && std::max(w, h) <= 4 * std::min(w, h))
        sizes.push_back({w, h});
  std::sort(sizes.begin(), sizes.end(), [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
    const double aa = double(a.first) * a.second, ba = double(b.first) * b.second;
    if (aa != ba) return aa < ba;
    if (std::abs(a.first - a.second) != std::abs(b.first - b.second))
      return std::abs(a.first - a.second) < std::abs(b.first - b.second);
    return a.first > b.first;
  });
  for (const std::pair<int, int>& wh : sizes) {
    std::vector<Box> test = boxes;
    if (packBoxes(test, wh.first, wh.second, {}, gap)) return wh;
  }
  return {0, 0};
}

void projectUV(Mesh& m, const std::vector<int>& faceIdx, const Vec3& R, const Vec3& U, double scale)
{
  std::vector<Face*> fs = facesOf(m, faceIdx);
  if (fs.empty()) return;
  const Rect o = boundsOf(fs);
  for (Face* f : fs) projectFace(m, *f, R, U, scale);
  for (Face* f : fs) roundFace(*f);
  const Rect r = boundsOf(fs);
  translateUV(fs, o[0] - r[0], o[1] - r[1]);
}

void transformUV(const std::vector<UV*>& points, UVTransform kind, double factor)
{
  if (points.empty()) return;
  double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
  for (const UV* t : points) {
    u0 = std::min(u0, t->u); v0 = std::min(v0, t->v);
    u1 = std::max(u1, t->u); v1 = std::max(v1, t->v);
  }
  const double cu = (u0 + u1) / 2, cv = (v0 + v1) / 2;
  for (UV* t : points) {
    double du = t->u - cu, dv = t->v - cv;
    switch (kind) {
      case UVTransform::Rotate: { const double a = du; du = -dv; dv = a; break; }
      case UVTransform::FlipU: du = -du; break;
      case UVTransform::FlipV: dv = -dv; break;
      case UVTransform::Scale: du *= factor; dv *= factor; break;
    }
    t->u = cu + du;
    t->v = cv + dv;
  }
  double n0u = kHuge, n0v = kHuge;
  for (const UV* t : points) { n0u = std::min(n0u, t->u); n0v = std::min(n0v, t->v); }
  for (UV* t : points) {
    t->u = roundPx(t->u - n0u + u0);
    t->v = roundPx(t->v - n0v + v0);
  }
}

void remapTexture(const std::vector<std::vector<UV>>& oldUV, const std::vector<Face>& faces,
                  int tw, int th, const GetPixel& getOld, const PutPixel& putNew)
{
  for (std::size_t fi = 0; fi < faces.size() && fi < oldUV.size(); ++fi) {
    const std::vector<UV>& ou = oldUV[fi];
    const std::vector<UV>& nu = faces[fi].uv;
    if (ou.empty() || ou.size() != nu.size()) continue;
    double ob[4] = { kHuge, -kHuge, kHuge, -kHuge };
    for (const UV& t : ou) {
      ob[0] = std::min(ob[0], t.u); ob[1] = std::max(ob[1], t.u);
      ob[2] = std::min(ob[2], t.v); ob[3] = std::max(ob[3], t.v);
    }
    ob[1] = std::max(ob[0], ob[1] - 1e-4);
    ob[3] = std::max(ob[2], ob[3] - 1e-4);
    for (std::size_t k = 1; k + 1 < nu.size(); ++k) {
      const UV &A = nu[0], &B = nu[k], &C = nu[k + 1];
      const UV &a = ou[0], &b = ou[k], &c = ou[k + 1];
      const double area = (B.u - A.u) * (C.v - A.v) - (C.u - A.u) * (B.v - A.v);
      if (std::fabs(area) <= 1e-9) continue;
      const long long x0 = (long long)std::floor(std::min({A.u, B.u, C.u}));
      const long long x1 = (long long)std::ceil(std::max({A.u, B.u, C.u}));
      const long long y0 = (long long)std::floor(std::min({A.v, B.v, C.v}));
      const long long y1 = (long long)std::ceil(std::max({A.v, B.v, C.v}));
      auto weights = [&](double qx, double qy, double& q0, double& q1) {
        q0 = ((B.u - qx) * (C.v - qy) - (C.u - qx) * (B.v - qy)) / area;
        q1 = ((C.u - qx) * (A.v - qy) - (A.u - qx) * (C.v - qy)) / area;
      };
      auto insideAt = [&](double qx, double qy) {
        double q0, q1;
        weights(qx, qy, q0, q1);
        return q0 >= -1e-6 && q1 >= -1e-6 && 1 - q0 - q1 >= -1e-6;
      };
      for (long long y = y0; y < y1; ++y)
        for (long long x = x0; x < x1; ++x) {
          double w0, w1;
          weights(x + 0.5, y + 0.5, w0, w1);
          const double w2 = 1 - w0 - w1;
          if ((w0 >= -1e-6 && w1 >= -1e-6 && w2 >= -1e-6) || insideAt(x + 0.02, y + 0.02) ||
              insideAt(x + 0.98, y + 0.02) || insideAt(x + 0.02, y + 0.98) || insideAt(x + 0.98, y + 0.98)) {
            double su = w0 * a.u + w1 * b.u + w2 * c.u;
            double sv = w0 * a.v + w1 * b.v + w2 * c.v;
            su = std::min(std::max(su, ob[0]), ob[1]);
            sv = std::min(std::max(sv, ob[2]), ob[3]);
            putNew(floorMod(x, tw), floorMod(y, th),
                   getOld(floorMod((long long)std::floor(su), tw), floorMod((long long)std::floor(sv), th)));
          }
        }
    }
  }
}

} // namespace model3d
