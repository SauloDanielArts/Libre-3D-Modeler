// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/ops.h"

#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <tuple>
#include <utility>

namespace model3d {

namespace {

const double kHuge = std::numeric_limits<double>::infinity();

inline long long ekey(int a, int b)
{
  if (a > b) std::swap(a, b);
  return (long long)a * (1LL << 32) + b;
}

inline bool pass(const FaceFilter& ok, int fi) { return !ok || ok(fi); }

int addVert(Mesh& m, const Vec3& p)
{
  Vertex v;
  v.p = p;
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

// a copy of vertex `from` (with its bone weights) at p
int addVertFrom(Mesh& m, int from, const Vec3& p)
{
  Vertex v = m.verts[from];
  v.p = p;
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

// a vertex at p between a and b (t: 0 at a, 1 at b), with their weights blended
int addVertBetween(Mesh& m, int a, int b, double t, const Vec3& p)
{
  Vertex v;
  v.p = p;
  for (const auto& kv : m.verts[a].weights) v.weights[kv.first] += kv.second * (1 - t);
  for (const auto& kv : m.verts[b].weights) v.weights[kv.first] += kv.second * t;
  for (auto it = v.weights.begin(); it != v.weights.end();)
    it = it->second > 1e-9 ? std::next(it) : v.weights.erase(it);
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

int addPoly(Mesh& m, const std::vector<int>& idx, bool doubleSided)
{
  Face f;
  f.v = idx;
  f.uv.assign(idx.size(), UV());
  f.doubleSided = doubleSided;
  m.faces.push_back(std::move(f));
  return int(m.faces.size()) - 1;
}

std::array<long long, 3> pkey(const Vec3& p)
{
  return {{(long long)std::floor(p[0] * 1e4 + 0.5), (long long)std::floor(p[1] * 1e4 + 0.5),
           (long long)std::floor(p[2] * 1e4 + 0.5)}};
}

Vec3 sub(const Vec3& a, const Vec3& b) { return Vec3{{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }

} // anonymous namespace

// ===== loops =====

std::optional<Ring> loopRing(const Mesh& m, int fi, int j, const FaceFilter& ok)
{
  const auto& faces = m.faces;
  if (fi < 0 || fi >= int(faces.size()) || faces[fi].v.size() != 4 || !pass(ok, fi)) return std::nullopt;
  std::map<long long, std::vector<int>> edgeFaces;
  for (int i = 0; i < int(faces.size()); ++i) {
    const Face& f = faces[i];
    if (f.v.size() == 4 && pass(ok, i))
      for (int k = 0; k < 4; ++k) edgeFaces[ekey(f.v[k], f.v[(k + 1) % 4])].push_back(i);
  }
  // the edge opposite to s-e in the quad cur, in the same direction
  auto across = [&](int cur, int s, int e, int& s2, int& e2) {
    const auto& v = faces[cur].v;
    for (int k = 0; k < 4; ++k) {
      const int A = v[k], B = v[(k + 1) % 4], C = v[(k + 2) % 4], D = v[(k + 3) % 4];
      if (A == s && B == e) { s2 = D; e2 = C; return true; }
      if (A == e && B == s) { s2 = C; e2 = D; return true; }
    }
    return false;
  };
  const int s0 = faces[fi].v[j], e0 = faces[fi].v[(j + 1) % 4];
  const long long k0 = ekey(s0, e0);
  auto walk = [&](int start, bool& closed) {
    std::vector<RingFace> out;
    std::set<int> seen;
    int s = s0, e = e0, cur = start;
    closed = false;
    while (cur >= 0 && !seen.count(cur)) {
      seen.insert(cur);
      int s2, e2;
      if (!across(cur, s, e, s2, e2)) break;
      out.push_back(RingFace{cur, s, e, s2, e2});
      const long long k2 = ekey(s2, e2);
      if (k2 == k0) { closed = true; return out; }
      int nxt = -1;
      auto it = edgeFaces.find(k2);
      if (it != edgeFaces.end())
        for (int o : it->second) if (o != cur) nxt = o;
      s = s2; e = e2; cur = nxt;
    }
    return out;
  };
  Ring ring;
  ring.s0 = s0;
  ring.e0 = e0;
  ring.faces = walk(fi, ring.closed);
  if (!ring.closed) {
    auto it = edgeFaces.find(k0);
    const std::vector<int> around = it != edgeFaces.end() ? it->second : std::vector<int>{fi};
    for (int o : around) {
      if (o != fi) {
        bool c;
        for (const RingFace& r : walk(o, c)) ring.faces.push_back(r);
        break;
      }
    }
  }
  return ring;
}

std::set<int> edgeLoop(const Mesh& m, int a, int b, const FaceFilter& ok)
{
  std::map<int, std::set<int>> nb;
  std::map<long long, std::vector<int>> edgeFaces;
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    if (!pass(ok, fi)) continue;
    const Face& f = m.faces[fi];
    const std::size_t n = f.v.size();
    for (std::size_t k = 0; k < n; ++k) {
      const int p = f.v[k], q = f.v[(k + 1) % n];
      nb[p].insert(q);
      nb[q].insert(p);
      edgeFaces[ekey(p, q)].push_back(fi);
    }
  }
  std::set<int> out{a, b};
  static const std::vector<int> kNone;
  auto facesOf = [&](int p, int q) -> const std::vector<int>& {
    auto it = edgeFaces.find(ekey(p, q));
    return it != edgeFaces.end() ? it->second : kNone;
  };
  auto walk = [&](int prev, int cur) {
    for (;;) {
      auto it = nb.find(cur);
      if (it == nb.end() || it->second.size() != 4) return;
      const std::vector<int>& came = facesOf(prev, cur);
      int nxt = -1;
      for (int w : it->second) {
        if (w == prev) continue;
        bool shares = false;
        for (int f1 : facesOf(cur, w))
          for (int f2 : came)
            if (f1 == f2) shares = true;
        if (!shares) nxt = w;
      }
      if (nxt < 0 || out.count(nxt)) return;
      out.insert(nxt);
      prev = cur;
      cur = nxt;
    }
  };
  walk(a, b);
  walk(b, a);
  return out;
}

std::vector<double> loopCutParams(int n, double& d)
{
  const double lim = 1.0 / (n + 1) - 0.02;
  d = std::max(-lim, std::min(lim, d));
  std::vector<double> ts;
  for (int i = 1; i <= n; ++i) ts.push_back(double(i) / (n + 1) + d);
  return ts;
}

LoopCutResult loopCut(Mesh& m, const Ring& ring, int n, double d, const std::vector<double>& tsList)
{
  std::vector<double> ts = tsList;
  if (ts.empty()) ts = loopCutParams(n, d);
  n = int(ts.size());
  LoopCutResult res;
  std::map<long long, std::vector<int>> onEdge;
  auto pointsOn = [&](int s, int e) -> std::vector<int> {
    const long long k = ekey(s, e);
    auto it = onEdge.find(k);
    if (it != onEdge.end()) return it->second;
    std::vector<int> rec;
    for (int i = 0; i < n; ++i) {
      const Vec3 ps = m.verts[s].p, pe = m.verts[e].p;
      const double t = ts[i];
      const int vi = addVertBetween(m, s, e, t,
                                    Vec3{{clean(ps[0] + (pe[0] - ps[0]) * t), clean(ps[1] + (pe[1] - ps[1]) * t),
                                          clean(ps[2] + (pe[2] - ps[2]) * t)}});
      rec.push_back(vi);
      res.newVerts.push_back(vi);
    }
    onEdge[k] = rec;
    return rec;
  };
  auto lerpUV = [](const UV& a, const UV& b, double t) { return UV{a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t}; };
  for (const RingFace& r : ring.faces) {
    const Face f = m.faces[r.face];
    const auto& v = f.v;
    int kA = -1;
    for (int k = 0; k < 4; ++k)
      if ((v[k] == r.s && v[(k + 1) % 4] == r.e) || (v[k] == r.e && v[(k + 1) % 4] == r.s)) kA = k;
    if (kA < 0) continue;
    const int kB = (kA + 1) % 4, kC = (kA + 2) % 4, kD = (kA + 3) % 4;
    const int A = v[kA], B = v[kB], C = v[kC], D = v[kD];
    const UV uA = f.uv[kA], uB = f.uv[kB], uC = f.uv[kC], uD = f.uv[kD];
    const std::vector<int> P = pointsOn(r.s, r.e), Q = pointsOn(r.s2, r.e2);
    const bool fromS = (A == r.s);
    std::vector<int> X{A}, Y{D};
    std::vector<UV> XU{uA}, YU{uD};
    for (int i = 0; i < n; ++i) {
      const int idx = fromS ? i : n - 1 - i;
      const double x = fromS ? ts[idx] : 1 - ts[idx];
      X.push_back(P[idx]);
      Y.push_back(Q[idx]);
      XU.push_back(lerpUV(uA, uB, x));
      YU.push_back(lerpUV(uD, uC, x));
      res.newEdges.push_back(P[idx]);
      res.newEdges.push_back(Q[idx]);
    }
    X.push_back(B); Y.push_back(C); XU.push_back(uB); YU.push_back(uC);
    for (int i = 0; i <= n; ++i) {
      Face nf;
      nf.v = {X[i], X[i + 1], Y[i + 1], Y[i]};
      nf.uv = {XU[i], XU[i + 1], YU[i + 1], YU[i]};
      nf.doubleSided = f.doubleSided;
      nf.obj = f.obj;
      if (i == 0) m.faces[r.face] = nf;
      else m.faces.push_back(nf);
    }
  }
  return res;
}

// ===== extrude and duplicate =====

std::set<int> extrude(Mesh& m, const std::set<int>& faceSet, double dist, double uvScale, int tw, int th)
{
  std::set<int> capSet;
  const std::vector<int> list(faceSet.begin(), faceSet.end());
  if (list.empty()) return capSet;
  std::set<std::pair<int, int>> dir;
  for (int fi : list) {
    const Face& f = m.faces[fi];
    const std::size_t n = f.v.size();
    for (std::size_t i = 0; i < n; ++i) dir.insert({f.v[i], f.v[(i + 1) % n]});
  }
  std::map<int, int> newIdx;
  for (int fi : list)
    for (int vi : m.faces[fi].v)
      if (!newIdx.count(vi)) {
        const int nv = addVertFrom(m, vi, m.verts[vi].p);
        newIdx[vi] = nv;
        capSet.insert(nv);
      }
  Vec3 avg{{0, 0, 0}};
  std::vector<int> sides;
  for (int fi : list) {
    const Face f = m.faces[fi];
    const std::size_t n = f.v.size();
    const Vec3 nn = faceNormal(m, f);
    for (int k = 0; k < 3; ++k) avg[k] += nn[k];
    for (std::size_t i = 0; i < n; ++i) {
      const int a = f.v[i], b = f.v[(i + 1) % n];
      if (!dir.count({b, a})) {
        const int nf = addPoly(m, {a, b, newIdx[b], newIdx[a]}, f.doubleSided);
        m.faces[nf].obj = f.obj;
        sides.push_back(nf);
      }
    }
  }
  for (int fi : list)
    for (int& vi : m.faces[fi].v) vi = newIdx[vi];
  const Vec3 d = normalize(avg);
  for (int vi : capSet) {
    Vec3& p = m.verts[vi].p;
    for (int k = 0; k < 3; ++k) p[k] = clean(p[k] + d[k] * dist);
  }
  if (!sides.empty()) autoUV(m, sides, uvScale, tw, th);
  return capSet;
}

std::set<int> duplicate(Mesh& m, const std::set<int>& faceSet, const Vec3& offset)
{
  std::map<int, int> map;
  std::set<int> out;
  for (int fi : faceSet) {
    const Face f = m.faces[fi];
    Face nf;
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      const int vi = f.v[k];
      if (!map.count(vi)) {
        const Vec3 p = m.verts[vi].p;
        map[vi] = addVertFrom(m, vi, Vec3{{p[0] + offset[0], p[1] + offset[1], p[2] + offset[2]}});
      }
      nf.v.push_back(map[vi]);
      nf.uv.push_back(f.uv[k]);
    }
    nf.doubleSided = f.doubleSided;
    nf.obj = f.obj;
    nf.slot = f.slot;
    m.faces.push_back(nf);
    out.insert(int(m.faces.size()) - 1);
  }
  return out;
}

// ===== mirror =====

Vec3 reflect(const Vec3& p, const Reflection& r)
{
  Vec3 q = p;
  for (const MirrorPlane& pl : r) q[pl.axis] = 2 * pl.c - q[pl.axis];
  return q;
}

Vec3 reflectDir(const Vec3& d, const Reflection& r)
{
  Vec3 q = d;
  for (const MirrorPlane& pl : r) q[pl.axis] = -q[pl.axis];
  return q;
}

std::vector<Reflection> mirrorSets(const std::vector<MirrorPlane>& planes)
{
  std::vector<Reflection> out;
  const int n = int(planes.size());
  for (int mask = 1; mask < (1 << n); ++mask) {
    Reflection r;
    for (int i = 0; i < n; ++i)
      if (mask & (1 << i)) r.push_back(planes[i]);
    out.push_back(r);
  }
  return out;
}

VertIndex vertIndex(const Mesh& m, const std::set<int>* only)
{
  VertIndex idx;
  for (int vi = 0; vi < int(m.verts.size()); ++vi)
    if (!only || only->count(vi)) idx[pkey(m.verts[vi].p)].push_back(vi);
  return idx;
}

const std::vector<int>* vertsAt(const VertIndex& idx, const Vec3& p)
{
  auto it = idx.find(pkey(p));
  return it != idx.end() ? &it->second : nullptr;
}

void mirrorPairs(const Mesh& m, const std::vector<MovedVert>& list, const std::vector<Reflection>& refls,
                 const std::set<int>* cands, std::vector<MirrorPair>& out, std::vector<MirrorLock>& lock)
{
  out.clear();
  lock.clear();
  std::set<int> moved;
  for (const MovedVert& e : list) moved.insert(e.v);
  std::set<int> only;
  for (int vi = 0; vi < int(m.verts.size()); ++vi)
    if (!moved.count(vi) && (!cands || cands->count(vi))) only.insert(vi);
  const VertIndex idx = vertIndex(m, &only);
  std::map<int, int> vobj;
  for (const Face& f : m.faces)
    for (int vi : f.v) vobj[vi] = f.obj;
  auto objOf = [&](int vi) { auto it = vobj.find(vi); return it != vobj.end() ? it->second : 0; };
  struct Across { std::set<int> objs; };
  std::map<std::pair<int, double>, Across> across;
  std::set<int> taken;
  for (const Reflection& r : refls)
    for (const MovedVert& e : list) {
      const std::vector<int>* l = vertsAt(idx, reflect(e.p, r));
      if (!l) continue;
      for (int w : *l) {
        if (taken.count(w)) continue;
        taken.insert(w);
        out.push_back(MirrorPair{e.v, w, r, e.p});
        for (const MirrorPlane& pl : r) across[{pl.axis, pl.c}].objs.insert(objOf(e.v));
      }
    }
  for (const MovedVert& e : list)
    for (const auto& kv : across)
      if (kv.second.objs.count(objOf(e.v)) && std::fabs(e.p[kv.first.first] - kv.first.second) < 1e-5)
        lock.push_back(MirrorLock{e.v, kv.first.first, kv.first.second});
}

void applyMirror(Mesh& m, const std::vector<MirrorPair>& pairs, const std::vector<MirrorLock>& lock,
                 double mergeDist, bool clip)
{
  for (const MirrorLock& k : lock) m.verts[k.v].p[k.axis] = k.c;
  for (const MirrorPair& pr : pairs) {
    Vec3& q = m.verts[pr.to].p;
    q = m.verts[pr.from].p;
    for (const MirrorPlane& pl : pr.r) q[pl.axis] = clean(2 * pl.c - q[pl.axis]);
    // merge (snap to the plane within the distance) and clipping (never cross it)
    for (const MirrorPlane& pl : pr.r) {
      double& fa = m.verts[pr.from].p[pl.axis];
      double& fb = m.verts[pr.to].p[pl.axis];
      const double dOld = pr.fromOld[pl.axis] - pl.c;
      const double dNew = fa - pl.c;
      if (clip && dOld * dNew < 0) {
        fa = pl.c;
        fb = pl.c;
      }
      else if (mergeDist > 0 && std::fabs(dNew) <= mergeDist) {
        fa = pl.c;
        fb = pl.c;
      }
    }
  }
}

int bisectPlane(Mesh& m, const MirrorPlane& pl, const FaceFilter& ok)
{
  auto dist = [&](int vi) { return m.verts[size_t(vi)].p[pl.axis] - pl.c; };
  std::map<long long, int> onEdge;
  auto inter = [&](int a, int b) {
    const long long k = ekey(a, b);
    auto it = onEdge.find(k);
    if (it != onEdge.end()) return it->second;
    const double da = dist(a), db = dist(b);
    const double t = (da - db) != 0 ? da / (da - db) : 0.5;
    const Vec3 ps = m.verts[size_t(a)].p, pe = m.verts[size_t(b)].p;
    const Vec3 p{{clean(ps[0] + (pe[0] - ps[0]) * t), clean(ps[1] + (pe[1] - ps[1]) * t),
                  clean(ps[2] + (pe[2] - ps[2]) * t)}};
    const int vi = addVertBetween(m, a, b, t, p);
    onEdge[k] = vi;
    return vi;
  };
  auto lerpUV = [](const UV& a, const UV& b, double t) { return UV{a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t}; };
  std::set<int> remove;
  std::map<int, std::set<int>> boundary;   // object -> its verts on the plane
  int cut = 0;
  const int nf = int(m.faces.size());
  for (int fi = 0; fi < nf; ++fi) {
    if (!pass(ok, fi)) continue;
    const Face f = m.faces[size_t(fi)];
    const int n = int(f.v.size());
    if (n < 3) continue;
    bool pos = false, neg = false;
    for (int vi : f.v) {
      const double d = dist(vi);
      if (d > 1e-9) pos = true;
      if (d < -1e-9) neg = true;
    }
    if (!neg) continue;                    // kept side (or on the plane): untouched
    if (!pos) {                            // discarded side
      remove.insert(fi);
      continue;
    }
    ++cut;
    // the kept polygon: corners on or above the plane, with the cut points between
    std::vector<int> poly;
    std::vector<UV> puv;
    for (int k = 0; k < n; ++k) {
      const int a = f.v[size_t(k)], b = f.v[size_t((k + 1) % n)];
      const double da = dist(a);
      if (da >= -1e-9) {
        poly.push_back(a);
        puv.push_back(f.uv[size_t(k)]);
        if (std::fabs(da) <= 1e-9) boundary[f.obj].insert(a);
      }
      const double db = dist(b);
      if ((da > 1e-9 && db < -1e-9) || (da < -1e-9 && db > 1e-9)) {
        const int vi = inter(a, b);
        const double t = (da - db) != 0 ? da / (da - db) : 0.5;
        poly.push_back(vi);
        puv.push_back(lerpUV(f.uv[size_t(k)], f.uv[size_t((k + 1) % n)], t));
        boundary[f.obj].insert(vi);
      }
    }
    if (poly.size() >= 3) {
      Face& nf2 = m.faces[size_t(fi)];
      nf2.v = poly;
      nf2.uv = puv;
    }
    else
      remove.insert(fi);
  }
  // fill each object's opening on the plane (before removing faces: that compacts
  // the vertices and would stale the boundary indices collected above)
  for (const auto& kv : boundary) {
    if (kv.second.size() < 3) continue;
    Vec3 c{{0, 0, 0}};
    for (int vi : kv.second)
      for (int i = 0; i < 3; ++i) c[i] += m.verts[size_t(vi)].p[i];
    for (int i = 0; i < 3; ++i) c[i] /= double(kv.second.size());
    Vec3 toward = c;
    toward[pl.axis] += 1;
    const int fi = fillFace(m, kv.second, &toward);
    if (fi >= 0) m.faces[size_t(fi)].obj = kv.first;
  }
  if (!remove.empty()) removeFaces(m, remove);
  return cut;
}

std::set<int> mirrorFaces(const Mesh& m, const std::set<int>& fset, const std::vector<Reflection>& refls,
                          const FaceFilter& ok)
{
  const VertIndex idx = vertIndex(m);
  std::map<int, std::vector<int>> vf;
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (pass(ok, fi))
      for (int vi : m.faces[fi].v) vf[vi].push_back(fi);
  std::set<int> out;
  for (const Reflection& r : refls)
    for (int fi : fset) {
      if (fi < 0 || fi >= int(m.faces.size())) continue;
      const Face& f = m.faces[fi];
      std::map<std::array<long long, 3>, int> want;
      for (int vi : f.v) ++want[pkey(reflect(m.verts[vi].p, r))];
      const std::vector<int>* first = vertsAt(idx, reflect(m.verts[f.v[0]].p, r));
      if (!first) continue;
      for (int w : *first) {
        auto it = vf.find(w);
        if (it == vf.end()) continue;
        for (int g : it->second) {
          const Face& gf = m.faces[g];
          if (fset.count(g) || out.count(g) || gf.v.size() != f.v.size()) continue;
          std::map<std::array<long long, 3>, int> have;
          for (int vi : gf.v) ++have[pkey(m.verts[vi].p)];
          bool same = true;
          for (const auto& kv : want) {
            auto h = have.find(kv.first);
            if (h == have.end() || h->second != kv.second) { same = false; break; }
          }
          if (same) out.insert(g);
        }
      }
    }
  return out;
}

// ===== points on the surface =====

std::optional<Vec3> pointAtUV(const Mesh& m, const Face& f, double u, double v)
{
  const std::size_t n = f.v.size();
  for (std::size_t k = 1; k + 1 < n; ++k) {
    const UV &a = f.uv[0], &b = f.uv[k], &c = f.uv[k + 1];
    const double x1 = b.u - a.u, y1 = b.v - a.v, x2 = c.u - a.u, y2 = c.v - a.v;
    const double den = x1 * y2 - x2 * y1;
    if (std::fabs(den) <= 1e-12) continue;
    const double px = u - a.u, py = v - a.v;
    const double s = (px * y2 - x2 * py) / den;
    const double t = (x1 * py - px * y1) / den;
    if (s >= -1e-6 && t >= -1e-6 && s + t <= 1 + 1e-6) {
      const Vec3 &A = m.verts[f.v[0]].p, &B = m.verts[f.v[k]].p, &C = m.verts[f.v[k + 1]].p;
      return Vec3{{A[0] + (B[0] - A[0]) * s + (C[0] - A[0]) * t, A[1] + (B[1] - A[1]) * s + (C[1] - A[1]) * t,
                   A[2] + (B[2] - A[2]) * s + (C[2] - A[2]) * t}};
    }
  }
  return std::nullopt;
}

std::optional<SurfaceHit> surfaceUV(const Mesh& m, const Vec3& p, const Vec3* nrm, double tol, const FaceFilter& ok)
{
  std::optional<SurfaceHit> best;
  double bd = 0;
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    if (!pass(ok, fi)) continue;
    const Face& f = m.faces[fi];
    const Vec3& A = m.verts[f.v[0]].p;
    for (std::size_t k = 1; k + 1 < f.v.size(); ++k) {
      const Vec3 e1 = sub(m.verts[f.v[k]].p, A), e2 = sub(m.verts[f.v[k + 1]].p, A);
      const Vec3 c = cross(e1, e2);
      const double len = std::sqrt(dot(c, c));
      if (len < 1e-12) continue;
      const Vec3 nn = normalize(c);
      if (!(f.doubleSided || !nrm || dot(nn, *nrm) > 0.3)) continue;
      const Vec3 w = sub(p, A);
      const double dist = std::fabs(dot(w, nn));
      if (dist > tol || (best && dist >= bd)) continue;
      const double d00 = dot(e1, e1), d01 = dot(e1, e2), d11 = dot(e2, e2);
      const double d20 = dot(w, e1), d21 = dot(w, e2);
      const double den = d00 * d11 - d01 * d01;
      const double s = (d11 * d20 - d01 * d21) / den;
      const double t = (d00 * d21 - d01 * d20) / den;
      if (s >= -1e-4 && t >= -1e-4 && s + t <= 1 + 1e-4) {
        const UV &ua = f.uv[0], &ub = f.uv[k], &uc = f.uv[k + 1];
        const double u = ua.u + (ub.u - ua.u) * s + (uc.u - ua.u) * t;
        const double v = ua.v + (ub.v - ua.v) * s + (uc.v - ua.v) * t;
        double u0 = kHuge, v0 = kHuge, u1 = -kHuge, v1 = -kHuge;
        for (const UV& q : f.uv) {
          u0 = std::min(u0, q.u); v0 = std::min(v0, q.v); u1 = std::max(u1, q.u); v1 = std::max(v1, q.v);
        }
        best = SurfaceHit{fi, std::max(u0, std::min(u1 - 1e-6, u)), std::max(v0, std::min(v1 - 1e-6, v))};
        bd = dist;
      }
    }
  }
  return best;
}

// ===== merge, weld, fill =====

int mergeVerts(Mesh& m, const std::set<int>& set, const Vec3& pos)
{
  if (set.empty()) return -1;
  const int keep = *set.begin();
  m.verts[keep].p = pos;
  for (Face& f : m.faces)
    for (int& vi : f.v) if (set.count(vi)) vi = keep;
  for (Edge& e : m.edges) {
    if (set.count(e.a)) e.a = keep;
    if (set.count(e.b)) e.b = keep;
  }
  cleanFaces(m);
  const std::vector<int> remap = compact(m);
  return remap[keep];
}

int weld(Mesh& m, double eps)
{
  std::map<int, int> objOf;
  for (const Face& f : m.faces)
    for (int vi : f.v)
      if (!objOf.count(vi)) objOf[vi] = f.obj;
  // merge by true distance: each vertex looks in its own and neighboring cells
  // for the closest earlier vertex of the same object within eps
  using Cell = std::tuple<int, long long, long long, long long>;
  std::map<Cell, std::vector<int>> bucket;
  auto cellOf = [&](const Vec3& p, int obj) {
    return Cell{obj, (long long)std::floor(p[0] / eps), (long long)std::floor(p[1] / eps),
                (long long)std::floor(p[2] / eps)};
  };
  std::map<int, int> map;
  int merged = 0;
  const double eps2 = eps * eps;
  for (int i = 0; i < int(m.verts.size()); ++i) {
    const Vec3& p = m.verts[size_t(i)].p;
    auto it = objOf.find(i);
    const int obj = it != objOf.end() ? it->second : 0;
    const Cell c = cellOf(p, obj);
    int best = -1;
    double bestd = eps2;
    for (int dx = -1; dx <= 1; ++dx)
      for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz) {
          auto b = bucket.find(Cell{obj, std::get<1>(c) + dx, std::get<2>(c) + dy, std::get<3>(c) + dz});
          if (b == bucket.end()) continue;
          for (int j : b->second) {
            const Vec3& q = m.verts[size_t(j)].p;
            const double d = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) +
                             (p[2] - q[2]) * (p[2] - q[2]);
            if (d <= eps2 && (best < 0 || d < bestd || (d == bestd && j < best))) {
              bestd = d;
              best = j;
            }
          }
        }
    if (best >= 0 && bestd <= eps2) {
      map[i] = best;
      ++merged;
    }
    else
      bucket[c].push_back(i);
  }
  if (merged == 0) return 0;
  auto to = [&](int vi) { auto it = map.find(vi); return it != map.end() ? it->second : vi; };
  for (Face& f : m.faces)
    for (int& vi : f.v) vi = to(vi);
  for (Edge& e : m.edges) { e.a = to(e.a); e.b = to(e.b); }
  cleanFaces(m);
  compact(m);
  return merged;
}

void collapseVerts(Mesh& m, const std::vector<std::pair<std::set<int>, Vec3>>& groups)
{
  std::map<int, int> remap;   // vertex -> its current representative
  auto resolve = [&](int v) {
    int r = v;
    while (true) {
      auto it = remap.find(r);
      if (it == remap.end() || it->second == r) break;
      r = it->second;
    }
    return r;
  };
  bool any = false;
  for (const auto& g : groups) {
    std::set<int> reps;
    for (int vi : g.first) reps.insert(resolve(vi));
    if (reps.size() < 2) continue;
    const int keep = *reps.begin();
    m.verts[size_t(keep)].p = g.second;
    for (int v : reps) remap[v] = keep;
    any = true;
  }
  if (!any) return;
  for (Face& f : m.faces)
    for (int& vi : f.v) vi = resolve(vi);
  for (Edge& e : m.edges) {
    e.a = resolve(e.a);
    e.b = resolve(e.b);
  }
  cleanFaces(m);
  compact(m);
}

int fillFace(Mesh& m, const std::set<int>& set, const Vec3* toward)
{
  std::vector<int> idx(set.begin(), set.end());
  if (idx.size() < 3) return -1;
  Vec3 c{{0, 0, 0}};
  for (int vi : idx)
    for (int k = 0; k < 3; ++k) c[k] += m.verts[vi].p[k];
  for (int k = 0; k < 3; ++k) c[k] /= double(idx.size());
  Vec3 best{{0, 0, 0}};
  double bl = 0;
  bool any = false;
  for (std::size_t i = 0; i < idx.size(); ++i)
    for (std::size_t j = i + 1; j < idx.size(); ++j) {
      const Vec3 n = cross(sub(m.verts[idx[i]].p, c), sub(m.verts[idx[j]].p, c));
      const double l = dot(n, n);
      if (l > bl) { bl = l; best = n; any = true; }
    }
  if (!any || bl < 1e-12) return -1;
  Vec3 n = normalize(best);
  if (toward && dot(n, *toward) < 0) n = Vec3{{-n[0], -n[1], -n[2]}};
  const Vec3 e1 = normalize(sub(m.verts[idx[0]].p, c));
  const Vec3 e2 = cross(n, e1);
  std::map<int, double> ang;
  for (int vi : idx) {
    const Vec3 d = sub(m.verts[vi].p, c);
    ang[vi] = std::atan2(dot(d, e2), dot(d, e1));
  }
  std::stable_sort(idx.begin(), idx.end(), [&](int x, int y) { return ang[x] < ang[y]; });
  return addPoly(m, idx, false);
}

void flipFace(Face& f)
{
  std::reverse(f.v.begin(), f.v.end());
  std::reverse(f.uv.begin(), f.uv.end());
}

int recalcNormals(Mesh& m, const std::set<int>& faces, bool outside)
{
  // the vertices are matched by place, so parts with split vertices are still one part
  std::map<std::array<long long, 3>, int> place;
  std::vector<int> key(m.verts.size());
  for (std::size_t vi = 0; vi < m.verts.size(); ++vi) {
    const Vec3& p = m.verts[vi].p;
    const std::array<long long, 3> q{{std::llround(p[0] * 1e4), std::llround(p[1] * 1e4), std::llround(p[2] * 1e4)}};
    key[vi] = place.emplace(q, int(place.size())).first->second;
  }
  std::vector<int> list;
  for (int fi : faces)
    if (fi >= 0 && fi < int(m.faces.size()) && m.faces[fi].v.size() >= 3) list.push_back(fi);
  // the faces on each undirected edge (only edges with two faces of the same object join faces)
  std::map<std::pair<int, int>, std::vector<int>> onEdge;
  auto edgesOf = [&](int fi, auto&& fn) {
    const Face& f = m.faces[fi];
    const std::size_t n = f.v.size();
    for (std::size_t i = 0; i < n; ++i) {
      const int a = key[f.v[i]], b = key[f.v[(i + 1) % n]];
      if (a != b) fn(a, b);
    }
  };
  for (int fi : list)
    edgesOf(fi, [&](int a, int b) { onEdge[{std::min(a, b), std::max(a, b)}].push_back(fi); });

  std::map<int, bool> flip; // face -> flipped relative to its current winding
  int flipped = 0;
  for (int seed : list) {
    if (flip.count(seed)) continue;
    std::vector<int> part{seed};
    flip[seed] = false;
    for (std::size_t k = 0; k < part.size(); ++k) {
      const int fi = part[k];
      const bool fFlip = flip[fi];
      edgesOf(fi, [&](int a, int b) {
        if (fFlip) std::swap(a, b); // the edge as the face really goes
        const auto& fs = onEdge[{std::min(a, b), std::max(a, b)}];
        if (fs.size() != 2) return;
        const int g = fs[0] == fi ? fs[1] : fs[0];
        if (g == fi || flip.count(g) || m.faces[g].obj != m.faces[fi].obj) return;
        // the neighbor turns the same way when it runs the shared edge the other way
        bool same = false;
        edgesOf(g, [&](int c, int d) {
          if (c == b && d == a) same = true;
        });
        flip[g] = !same;
        part.push_back(g);
      });
    }
    // which way the part points: the area-weighted normals against the part's center
    Vec3 c{{0, 0, 0}};
    int nv = 0;
    for (int fi : part)
      for (int vi : m.faces[fi].v) {
        for (int k = 0; k < 3; ++k) c[k] += m.verts[vi].p[k];
        ++nv;
      }
    for (int k = 0; k < 3; ++k) c[k] /= std::max(1, nv);
    double s = 0;
    for (int fi : part) {
      const Face& f = m.faces[fi];
      const std::size_t n = f.v.size();
      Vec3 nrm{{0, 0, 0}};
      for (std::size_t i = 0; i < n; ++i) {
        const Vec3& a = m.verts[f.v[i]].p;
        const Vec3& b = m.verts[f.v[(i + 1) % n]].p;
        nrm[0] += (a[1] - b[1]) * (a[2] + b[2]);
        nrm[1] += (a[2] - b[2]) * (a[0] + b[0]);
        nrm[2] += (a[0] - b[0]) * (a[1] + b[1]);
      }
      const Vec3 fc = faceCenter(m, f);
      const double d = dot(nrm, Vec3{{fc[0] - c[0], fc[1] - c[1], fc[2] - c[2]}});
      s += flip[fi] ? -d : d;
    }
    const bool invert = std::abs(s) > 1e-12 && ((s < 0) == outside);
    for (int fi : part)
      if (flip[fi] != invert) {
        flipFace(m.faces[fi]);
        ++flipped;
      }
  }
  return flipped;
}

void linkedVerts(const Mesh& m, const std::set<int>& vset, std::set<int>& out, std::set<int>& seenF)
{
  std::map<int, std::vector<int>> vf;
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    for (int vi : m.faces[fi].v) vf[vi].push_back(fi);
  out = vset;
  seenF.clear();
  std::vector<int> stack(vset.begin(), vset.end());
  while (!stack.empty()) {
    const int vi = stack.back();
    stack.pop_back();
    auto it = vf.find(vi);
    if (it == vf.end()) continue;
    for (int fi : it->second) {
      if (seenF.count(fi)) continue;
      seenF.insert(fi);
      for (int w : m.faces[fi].v)
        if (!out.count(w)) { out.insert(w); stack.push_back(w); }
    }
  }
}

} // namespace model3d
