// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/tools.h"

#include "model3d/ops.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace model3d {

namespace {

Vec3 sub(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
Vec3 plus(const Vec3& a, const Vec3& b) { return {{a[0] + b[0], a[1] + b[1], a[2] + b[2]}}; }
Vec3 times(const Vec3& a, double s) { return {{a[0] * s, a[1] * s, a[2] * s}}; }
Vec3 lerp(const Vec3& a, const Vec3& b, double t) { return plus(a, times(sub(b, a), t)); }
double length(const Vec3& a) { return std::sqrt(dot(a, a)); }
UV lerpUV(const UV& a, const UV& b, double t) { return UV{a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t}; }

using HalfEdges = std::map<std::pair<int, int>, int>;   // a -> b: the face

HalfEdges halfEdges(const Mesh& m)
{
  HalfEdges he;
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    const Face& f = m.faces[size_t(fi)];
    const size_t n = f.v.size();
    for (size_t k = 0; k < n; ++k) he[{f.v[k], f.v[(k + 1) % n]}] = fi;
  }
  return he;
}

int cornerOf(const Face& f, int v)
{
  for (size_t k = 0; k < f.v.size(); ++k)
    if (f.v[k] == v) return int(k);
  return -1;
}

UV uvAt(const Face& f, size_t k) { return k < f.uv.size() ? f.uv[k] : UV(); }

// d = al * a + be * b (least squares, in the plane of a and b)
void coef(const Vec3& d, const Vec3& a, const Vec3& b, double& al, double& be)
{
  const double aa = dot(a, a), ab = dot(a, b), bb = dot(b, b), ad = dot(a, d), bd = dot(b, d);
  const double det = aa * bb - ab * ab;
  if (std::abs(det) < 1e-18) {
    al = aa > 0 ? ad / aa : 0;
    be = 0;
    return;
  }
  al = (ad * bb - bd * ab) / det;
  be = (bd * aa - ad * ab) / det;
}

// the texture place of p near the corner k of f (f with its original vertices)
UV cornerUV(const Mesh& m, const Face& f, size_t k, const Vec3& p)
{
  const size_t n = f.v.size();
  const size_t kp = (k + n - 1) % n, kn = (k + 1) % n;
  const Vec3& v = m.verts[size_t(f.v[k])].p;
  double al = 0, be = 0;
  coef(sub(p, v), sub(m.verts[size_t(f.v[kp])].p, v), sub(m.verts[size_t(f.v[kn])].p, v), al, be);
  const UV u = uvAt(f, k), up = uvAt(f, kp), un = uvAt(f, kn);
  return UV{u.u + al * (up.u - u.u) + be * (un.u - u.u), u.v + al * (up.v - u.v) + be * (un.v - u.v)};
}

int newVertFrom(Mesh& m, int from, const Vec3& p)
{
  Vertex v = m.verts[size_t(from)];
  v.p = p;
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

int newVertBetween(Mesh& m, int a, int b, double t)
{
  Vertex v;
  v.p = lerp(m.verts[size_t(a)].p, m.verts[size_t(b)].p, t);
  for (const auto& kv : m.verts[size_t(a)].weights) v.weights[kv.first] += kv.second * (1 - t);
  for (const auto& kv : m.verts[size_t(b)].weights) v.weights[kv.first] += kv.second * t;
  for (auto it = v.weights.begin(); it != v.weights.end();)
    it = it->second > 1e-9 ? std::next(it) : v.weights.erase(it);
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

int newFace(Mesh& m, const std::vector<int>& v, const std::vector<UV>& uv, const Face& like)
{
  Face f;
  f.v = v;
  f.uv = uv;
  f.uv.resize(v.size());
  f.doubleSided = like.doubleSided;
  f.obj = like.obj;
  f.hide = false;
  m.faces.push_back(f);
  return int(m.faces.size()) - 1;
}

// closes the holes whose vertices all belong to the same group (the new vertices made
// around one old vertex): returns the new faces
std::vector<int> fillHoles(Mesh& m, const std::map<int, int>& group, const std::map<int, UV>& uvOf,
                           const std::map<int, int>& likeFace)
{
  std::vector<int> added;
  std::set<std::pair<int, int>> he;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) he.insert({f.v[k], f.v[(k + 1) % f.v.size()]});
  std::multimap<int, int> open;   // a -> b, with no b -> a
  for (const auto& e : he) {
    auto ga = group.find(e.first), gb = group.find(e.second);
    if (ga == group.end() || gb == group.end() || ga->second != gb->second) continue;
    if (!he.count({e.second, e.first})) open.insert({e.first, e.second});
  }
  std::set<std::pair<int, int>> used;
  for (const auto& start : open) {
    if (used.count(start)) continue;
    std::vector<int> path{start.first};
    std::vector<std::pair<int, int>> walked{start};
    int cur = start.second;
    bool closed = false;
    for (int guard = 0; guard < 1000; ++guard) {
      if (cur == start.first) {
        closed = true;
        break;
      }
      path.push_back(cur);
      bool next = false;
      auto range = open.equal_range(cur);
      for (auto it = range.first; it != range.second; ++it)
        if (!used.count(*it) && std::find(walked.begin(), walked.end(), *it) == walked.end()) {
          walked.push_back(*it);
          cur = it->second;
          next = true;
          break;
        }
      if (!next) break;
    }
    if (!closed || path.size() < 3) continue;
    for (const auto& w : walked) used.insert(w);
    std::reverse(path.begin(), path.end());
    std::vector<UV> uv;
    for (int v : path) {
      auto u = uvOf.find(v);
      uv.push_back(u != uvOf.end() ? u->second : UV());
    }
    auto lf = likeFace.find(group.at(path[0]));
    const Face like = lf != likeFace.end() ? m.faces[size_t(lf->second)] : Face();
    added.push_back(newFace(m, path, uv, like));
  }
  return added;
}

// the result after compact(): old vertex numbers -> new
void remapResult(ToolResult& r, const std::vector<int>& remap)
{
  std::set<int> v;
  for (int i : r.verts)
    if (i >= 0 && i < int(remap.size()) && remap[size_t(i)] >= 0) v.insert(remap[size_t(i)]);
  r.verts = v;
}

// edges with both ends selected, oriented along their chains
std::vector<std::pair<int, int>> orientChains(const std::set<EdgeKey>& se)
{
  std::map<int, std::vector<int>> adj;
  for (const EdgeKey& e : se) {
    adj[e.first].push_back(e.second);
    adj[e.second].push_back(e.first);
  }
  std::vector<std::pair<int, int>> out;
  std::set<EdgeKey> done;
  auto walk = [&](int s) {
    std::vector<int> stack{s};
    while (!stack.empty()) {
      const int v = stack.back();
      stack.pop_back();
      for (int w : adj[v])
        if (done.insert(edgeKey(v, w)).second) {
          out.push_back({v, w});
          stack.push_back(w);
        }
    }
  };
  for (const auto& kv : adj)
    if (kv.second.size() == 1) walk(kv.first);
  for (const auto& kv : adj) walk(kv.first);
  return out;
}

} // namespace

std::set<EdgeKey> selectedEdges(const Mesh& m, const std::set<int>& verts)
{
  std::set<EdgeKey> out;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) {
      const int a = f.v[k], b = f.v[(k + 1) % f.v.size()];
      if (verts.count(a) && verts.count(b)) out.insert(edgeKey(a, b));
    }
  for (const Edge& e : m.edges)
    if (verts.count(e.a) && verts.count(e.b)) out.insert(edgeKey(e.a, e.b));
  return out;
}

// ===== extrude variants =====

ToolResult extrudeIndividual(Mesh& m, const std::set<int>& faces, double uvScale, int tw, int th,
                             std::vector<std::pair<int, Vec3>>& dirs)
{
  ToolResult r;
  dirs.clear();
  for (int fi : faces) {
    if (fi < 0 || fi >= int(m.faces.size())) continue;
    const Vec3 n = faceNormal(m, m.faces[size_t(fi)]);
    for (int v : extrude(m, {fi}, 0, uvScale, tw, th)) {
      r.verts.insert(v);
      dirs.push_back({v, n});
    }
    r.faces.insert(fi);
  }
  return r;
}

ToolResult extrudeEdges(Mesh& m, const std::set<EdgeKey>& edges, double uvScale, int tw, int th)
{
  ToolResult r;
  const HalfEdges he = halfEdges(m);
  std::map<int, int> copy;
  auto dup = [&](int v) {
    auto it = copy.find(v);
    if (it != copy.end()) return it->second;
    const int n = newVertFrom(m, v, m.verts[size_t(v)].p);
    copy[v] = n;
    r.verts.insert(n);
    return n;
  };
  std::vector<int> made;
  for (const EdgeKey& e : edges) {
    int a = e.first, b = e.second;
    Face like;
    auto ab = he.find({a, b});
    if (ab != he.end()) {
      like = m.faces[size_t(ab->second)];
      std::swap(a, b);   // the new face goes the other way along the edge
    }
    else if (he.count({b, a}))
      like = m.faces[size_t(he.at({b, a}))];
    const int a2 = dup(a), b2 = dup(b);
    made.push_back(newFace(m, {a, b, b2, a2}, {}, like));
  }
  if (!made.empty()) autoUV(m, made, uvScale, tw, th);
  return r;
}

ToolResult extrudeVerts(Mesh& m, const std::set<int>& verts)
{
  ToolResult r;
  for (int v : verts) {
    if (v < 0 || v >= int(m.verts.size())) continue;
    const int n = newVertFrom(m, v, m.verts[size_t(v)].p);
    addEdge(m, v, n);
    r.verts.insert(n);
  }
  return r;
}

// ===== inset =====

namespace {

ToolResult insetRegion(Mesh& m, const std::set<int>& region, double thick, double depth)
{
  ToolResult r;
  std::set<std::pair<int, int>> inside;
  for (int fi : region) {
    const Face& f = m.faces[size_t(fi)];
    for (size_t k = 0; k < f.v.size(); ++k) inside.insert({f.v[k], f.v[(k + 1) % f.v.size()]});
  }
  // the border: edges of the region with no region face on the other side
  std::map<int, std::vector<int>> ins, outs;
  std::vector<std::pair<std::pair<int, int>, int>> border;   // a -> b, face
  for (int fi : region) {
    const Face& f = m.faces[size_t(fi)];
    for (size_t k = 0; k < f.v.size(); ++k) {
      const int a = f.v[k], b = f.v[(k + 1) % f.v.size()];
      if (inside.count({b, a})) continue;
      border.push_back({{a, b}, fi});
      outs[a].push_back(b);
      ins[b].push_back(a);
    }
  }
  if (border.empty()) return r;
  // where each border vertex goes: inward in the region's plane, and along its normal
  std::map<int, Vec3> normal;
  for (int fi : region) {
    const Vec3 n = faceNormal(m, m.faces[size_t(fi)]);
    for (int v : m.faces[size_t(fi)].v) normal[v] = plus(normal[v], n);
  }
  std::map<int, int> moved;
  for (const auto& kv : outs) {
    const int v = kv.first;
    const Vec3 N = normalize(normal[v]);
    const Vec3& p = m.verts[size_t(v)].p;
    auto inward = [&](int a, int b) { return normalize(cross(N, sub(m.verts[size_t(b)].p, m.verts[size_t(a)].p))); };
    Vec3 off{{0, 0, 0}};
    if (kv.second.size() == 1 && ins[v].size() == 1) {
      const Vec3 n1 = inward(ins[v][0], v), n2 = inward(v, kv.second[0]);
      const double c = std::max(0.1, 1 + dot(n1, n2));   // the miter: deeper in sharp corners
      off = times(plus(n1, n2), 1 / c);
    }
    else {
      for (int b : kv.second) off = plus(off, inward(v, b));
      for (int a : ins[v]) off = plus(off, inward(a, v));
      off = normalize(off);
    }
    moved[v] = newVertFrom(m, v, plus(p, plus(times(off, thick), times(N, depth))));
  }
  // the faces of the region move in; a ring of quads fills the border
  std::map<int, Face> before;
  for (int fi : region) before[fi] = m.faces[size_t(fi)];
  std::map<std::pair<int, int>, UV> newUV;   // (face, old vertex) -> the texture place of its new vertex
  for (int fi : region) {
    Face& f = m.faces[size_t(fi)];
    const Face& o = before[fi];
    for (size_t k = 0; k < f.v.size(); ++k) {
      auto it = moved.find(o.v[k]);
      if (it == moved.end()) continue;
      const UV uv = cornerUV(m, o, k, m.verts[size_t(it->second)].p);
      newUV[{fi, o.v[k]}] = uv;
      f.v[k] = it->second;
      if (k < f.uv.size()) f.uv[k] = uv;
    }
    r.faces.insert(fi);
    for (int v : f.v) r.verts.insert(v);
  }
  for (const auto& e : border) {
    const int a = e.first.first, b = e.first.second, fi = e.second;
    const Face& o = before[fi];
    const int ka = cornerOf(o, a), kb = cornerOf(o, b);
    newFace(m, {a, b, moved[b], moved[a]}, {uvAt(o, size_t(ka)), uvAt(o, size_t(kb)), newUV[{fi, b}], newUV[{fi, a}]}, o);
  }
  return r;
}

} // namespace

ToolResult insetFaces(Mesh& m, const std::set<int>& faces, double thickness, double depth, bool individual)
{
  ToolResult r;
  std::set<int> valid;
  for (int fi : faces)
    if (fi >= 0 && fi < int(m.faces.size())) valid.insert(fi);
  if (individual) {
    for (int fi : valid) {
      ToolResult one = insetRegion(m, {fi}, thickness, depth);
      r.faces.insert(one.faces.begin(), one.faces.end());
      r.verts.insert(one.verts.begin(), one.verts.end());
    }
    return r;
  }
  return insetRegion(m, valid, thickness, depth);
}

// ===== bevel =====

ToolResult bevelEdges(Mesh& m, const std::set<EdgeKey>& edgesIn, double d, int segs)
{
  ToolResult r;
  segs = std::max(1, std::min(64, segs));
  if (d <= 0) return r;
  const HalfEdges he = halfEdges(m);
  std::set<EdgeKey> E;   // only edges between two faces
  for (const EdgeKey& e : edgesIn)
    if (he.count({e.first, e.second}) && he.count({e.second, e.first})) E.insert(e);
  if (E.empty()) return r;
  std::set<int> V;
  for (const EdgeKey& e : E) {
    V.insert(e.first);
    V.insert(e.second);
  }
  auto bev = [&](int a, int b) { return E.count(edgeKey(a, b)) > 0; };
  const std::vector<Face> orig = m.faces;
  const std::vector<Vertex> vorig = m.verts;
  auto P = [&](int v) { return vorig[size_t(v)].p; };

  std::map<std::pair<int, int>, int> slide;     // (v, w): the new vertex on the edge v-w
  std::map<std::pair<int, int>, int> corner;    // (face, v): the vertex that takes v's place
  std::map<int, int> group;                     // new vertex -> the old vertex it was made for
  std::map<int, int> plain;                     // v -> corners without a beveled edge
  auto slideOn = [&](int v, int w) {
    auto it = slide.find({v, w});
    if (it != slide.end()) return it->second;
    const double L = length(sub(P(w), P(v)));
    const double t = L > 1e-12 ? std::min(d / L, V.count(w) ? 0.45 : 0.95) : 0;
    const int id = newVertBetween(m, v, w, t);
    slide[{v, w}] = id;
    group[id] = v;
    return id;
  };
  for (int fi = 0; fi < int(orig.size()); ++fi) {
    const Face& f = orig[size_t(fi)];
    const size_t n = f.v.size();
    for (size_t k = 0; k < n; ++k) {
      const int v = f.v[k];
      if (!V.count(v)) continue;
      const int prev = f.v[(k + n - 1) % n], next = f.v[(k + 1) % n];
      const bool bIn = bev(prev, v), bOut = bev(v, next);
      if (bIn && bOut) {
        // where the two offset lines meet, inside the face
        const Vec3 ua = normalize(sub(P(prev), P(v))), ub = normalize(sub(P(next), P(v)));
        const double c = std::max(-1.0, std::min(1.0, dot(ua, ub)));
        const double s = std::sqrt(std::max(1e-6, (1 - c) / 2));
        const Vec3 bis = normalize(plus(ua, ub));
        const int id = newVertFrom(m, v, plus(P(v), times(bis, std::min(d / s, 0.45 * std::min(length(sub(P(prev), P(v))),
                                                                                                length(sub(P(next), P(v)))) / std::max(0.2, s)))));
        corner[{fi, v}] = id;
        group[id] = v;
      }
      else if (bIn)
        corner[{fi, v}] = slideOn(v, next);
      else if (bOut)
        corner[{fi, v}] = slideOn(v, prev);
      else
        ++plain[v];
    }
  }
  // the faces: each corner of a beveled vertex is replaced
  std::map<int, UV> uvOf;
  std::map<std::pair<int, int>, UV> cornerUVs;   // (face, new vertex)
  std::map<int, int> likeFace;
  for (int fi = 0; fi < int(orig.size()); ++fi) {
    const Face& f = orig[size_t(fi)];
    const size_t n = f.v.size();
    bool touched = false;
    for (int v : f.v) touched = touched || V.count(v);
    if (!touched) continue;
    std::vector<int> nv;
    std::vector<UV> nu;
    auto put = [&](int id, size_t k) {
      const UV uv = id == f.v[k] ? uvAt(f, k) : cornerUV(m, f, k, m.verts[size_t(id)].p);
      nv.push_back(id);
      nu.push_back(uv);
      cornerUVs[{fi, id}] = uv;
      if (!uvOf.count(id)) uvOf[id] = uv;
    };
    for (size_t k = 0; k < n; ++k) {
      const int v = f.v[k];
      if (!V.count(v)) {
        nv.push_back(v);
        nu.push_back(uvAt(f, k));
        continue;
      }
      likeFace[v] = fi;
      auto c = corner.find({fi, v});
      if (c != corner.end()) {
        put(c->second, k);
        continue;
      }
      const int prev = f.v[(k + n - 1) % n], next = f.v[(k + 1) % n];
      auto sIn = slide.find({v, prev}), sOut = slide.find({v, next});
      const bool keep = plain[v] > 1 || (sIn == slide.end() && sOut == slide.end());
      if (sIn != slide.end()) put(sIn->second, k);
      if (keep) put(v, k);
      if (sOut != slide.end()) put(sOut->second, k);
    }
    m.faces[size_t(fi)].v = nv;
    m.faces[size_t(fi)].uv = nu;
  }
  for (int v : V)
    if (plain[v] > 1) group[v] = v;
  // the faces of the bevel: a strip along each edge, rounded with more segments. Two strips
  // that end on the same pair of vertices (a corner with two beveled edges) share the arc
  std::map<std::pair<int, std::pair<int, int>>, std::vector<int>> arcs;   // (x, (from, to)) -> inner vertices
  for (const EdgeKey& e : E) {
    const int a = e.first, b = e.second;
    const int F = he.at({a, b}), G = he.at({b, a});
    auto chain = [&](int x, std::vector<int>& ids, std::vector<UV>& uvs) {
      const int cf = corner.at({F, x}), cg = corner.at({G, x});
      const UV uf = cornerUVs[{F, cf}], ug = cornerUVs[{G, cg}];
      ids = {cf};
      uvs = {uf};
      auto shared = arcs.find({x, {cg, cf}});
      if (shared != arcs.end()) {   // the arc of a strip met before, walked the other way
        const std::vector<int>& in = shared->second;
        for (size_t k = in.size(); k-- > 0;) {
          ids.push_back(in[k]);
          uvs.push_back(lerpUV(uf, ug, double(in.size() - k) / segs));
        }
        ids.push_back(cg);
        uvs.push_back(ug);
        return;
      }
      if (arcs.count({x, {cf, cg}})) {
        for (int id : arcs.at({x, {cf, cg}})) {
          ids.push_back(id);
          uvs.push_back(lerpUV(uf, ug, double(ids.size() - 1) / segs));
        }
        ids.push_back(cg);
        uvs.push_back(ug);
        return;
      }
      const Vec3 p0 = m.verts[size_t(cf)].p, p2 = m.verts[size_t(cg)].p, c = P(x);
      const double cosPhi = dot(normalize(sub(p0, c)), normalize(sub(p2, c)));
      const double w = std::sqrt(std::max(0.0, (1 - cosPhi) / 2));   // a circular arc
      for (int k = 1; k < segs; ++k) {
        const double t = double(k) / segs, a0 = (1 - t) * (1 - t), a1 = 2 * t * (1 - t) * w, a2 = t * t;
        const Vec3 p = times(plus(plus(times(p0, a0), times(c, a1)), times(p2, a2)), 1 / (a0 + a1 + a2));
        const int id = newVertFrom(m, x, p);
        group[id] = x;
        ids.push_back(id);
        uvs.push_back(lerpUV(uf, ug, t));
        uvOf[id] = uvs.back();
      }
      arcs[{x, {cf, cg}}] = std::vector<int>(ids.begin() + 1, ids.end());
      ids.push_back(cg);
      uvs.push_back(ug);
    };
    std::vector<int> A, B;
    std::vector<UV> ua, ub;
    chain(a, A, ua);
    chain(b, B, ub);
    for (int k = 0; k < segs; ++k)
      r.faces.insert(newFace(m, {B[size_t(k)], A[size_t(k)], A[size_t(k + 1)], B[size_t(k + 1)]},
                             {ub[size_t(k)], ua[size_t(k)], ua[size_t(k + 1)], ub[size_t(k + 1)]}, orig[size_t(F)]));
  }
  for (int f : fillHoles(m, group, uvOf, likeFace)) r.faces.insert(f);
  for (int f : r.faces)
    for (int v : m.faces[size_t(f)].v) r.verts.insert(v);
  remapResult(r, compact(m));
  return r;
}

ToolResult bevelVerts(Mesh& m, const std::set<int>& verts, double d)
{
  ToolResult r;
  if (d <= 0) return r;
  const std::vector<Face> orig = m.faces;
  const std::vector<Vertex> vorig = m.verts;
  std::map<std::pair<int, int>, int> slide;
  std::map<int, int> group, likeFace;
  std::map<int, UV> uvOf;
  auto slideOn = [&](int v, int w) {
    auto it = slide.find({v, w});
    if (it != slide.end()) return it->second;
    const double L = length(sub(vorig[size_t(w)].p, vorig[size_t(v)].p));
    const double t = L > 1e-12 ? std::min(d / L, verts.count(w) ? 0.45 : 0.95) : 0;
    const int id = newVertBetween(m, v, w, t);
    slide[{v, w}] = id;
    group[id] = v;
    return id;
  };
  bool any = false;
  for (int fi = 0; fi < int(orig.size()); ++fi) {
    const Face& f = orig[size_t(fi)];
    const size_t n = f.v.size();
    std::vector<int> nv;
    std::vector<UV> nu;
    bool touched = false;
    for (size_t k = 0; k < n; ++k) {
      const int v = f.v[k];
      if (!verts.count(v)) {
        nv.push_back(v);
        nu.push_back(uvAt(f, k));
        continue;
      }
      touched = any = true;
      likeFace[v] = fi;
      for (int id : {slideOn(v, f.v[(k + n - 1) % n]), slideOn(v, f.v[(k + 1) % n])}) {
        const UV uv = cornerUV(m, f, k, m.verts[size_t(id)].p);
        nv.push_back(id);
        nu.push_back(uv);
        if (!uvOf.count(id)) uvOf[id] = uv;
      }
    }
    if (touched) {
      m.faces[size_t(fi)].v = nv;
      m.faces[size_t(fi)].uv = nu;
    }
  }
  if (!any) return r;
  for (int f : fillHoles(m, group, uvOf, likeFace)) r.faces.insert(f);
  for (int f : r.faces)
    for (int v : m.faces[size_t(f)].v) r.verts.insert(v);
  remapResult(r, compact(m));
  return r;
}

// ===== knife =====

namespace {

double cross2(double ax, double ay, double bx, double by) { return ax * by - ay * bx; }

struct KEvent {
  double pos = 0;   // along the line: segment index + its fraction
  int kind = 0;     // 0 a corner of the face, 1 an edge, 2 inside the face
  int j = 0;        // the corner, or the edge (corner j to j + 1)
  double t = 0;     // on the edge, from corner j (on the screen)
  double x = 0, y = 0;
};

bool inPolygon(const std::vector<std::array<double, 2>>& poly, double x, double y)
{
  bool in = false;
  for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
    if (((poly[i][1] > y) != (poly[j][1] > y)) &&
        x < (poly[j][0] - poly[i][0]) * (y - poly[i][1]) / (poly[j][1] - poly[i][1]) + poly[i][0])
      in = !in;
  return in;
}

double segDist(double px, double py, double ax, double ay, double bx, double by)
{
  const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
  t = std::max(0.0, std::min(1.0, t));
  const double qx = ax + dx * t - px, qy = ay + dy * t - py;
  return std::sqrt(qx * qx + qy * qy);
}

} // namespace

ToolResult knifeCut(Mesh& m, const std::vector<std::array<double, 2>>& line, const KnifeView& view,
                    const std::function<bool(int face)>& editable)
{
  ToolResult r;
  if (line.size() < 2 || !view.project) return r;
  const size_t nv0 = m.verts.size();
  std::vector<std::array<double, 3>> scr(nv0);
  std::vector<char> ok(nv0, 0);
  for (size_t i = 0; i < nv0; ++i) ok[i] = view.project(m.verts[i].p, scr[i][0], scr[i][1], scr[i][2]) ? 1 : 0;

  struct Cut {
    int fi = 0;
    KEvent e1, e2;
    std::vector<KEvent> inner;
  };
  std::vector<Cut> cuts;
  // the 3D place of an event in a face (perspective correct)
  auto placeOf = [&](const Face& f, const KEvent& e, Vec3& p, UV& uv) {
    const size_t n = f.v.size();
    if (e.kind == 0) {
      p = m.verts[size_t(f.v[size_t(e.j)])].p;
      uv = uvAt(f, size_t(e.j));
      return true;
    }
    if (e.kind == 1) {
      const int a = f.v[size_t(e.j)], b = f.v[(size_t(e.j) + 1) % n];
      const double iza = scr[size_t(a)][2], izb = scr[size_t(b)][2];
      const double t = e.t * izb / std::max(1e-30, (1 - e.t) * iza + e.t * izb);
      p = lerp(m.verts[size_t(a)].p, m.verts[size_t(b)].p, t);
      uv = lerpUV(uvAt(f, size_t(e.j)), uvAt(f, (size_t(e.j) + 1) % n), t);
      return true;
    }
    for (size_t k = 1; k + 1 < n; ++k) {
      const size_t ids[3] = {0, k, k + 1};
      const auto& A = scr[size_t(f.v[ids[0]])];
      const auto& B = scr[size_t(f.v[ids[1]])];
      const auto& C = scr[size_t(f.v[ids[2]])];
      const double den = cross2(B[0] - A[0], B[1] - A[1], C[0] - A[0], C[1] - A[1]);
      if (std::abs(den) < 1e-12) continue;
      const double l1 = cross2(e.x - A[0], e.y - A[1], C[0] - A[0], C[1] - A[1]) / den;
      const double l2 = cross2(B[0] - A[0], B[1] - A[1], e.x - A[0], e.y - A[1]) / den;
      const double l0 = 1 - l1 - l2;
      if (l0 < -1e-9 || l1 < -1e-9 || l2 < -1e-9) continue;
      double w[3] = {l0 * A[2], l1 * B[2], l2 * C[2]};
      const double s = w[0] + w[1] + w[2];
      if (s <= 0) return false;
      p = {{0, 0, 0}};
      uv = UV();
      for (int i = 0; i < 3; ++i) {
        w[i] /= s;
        p = plus(p, times(m.verts[size_t(f.v[ids[i]])].p, w[i]));
        const UV u = uvAt(f, ids[i]);
        uv.u += u.u * w[i];
        uv.v += u.v * w[i];
      }
      return true;
    }
    return false;
  };

  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    if (editable && !editable(fi)) continue;
    const Face& f = m.faces[size_t(fi)];
    const size_t n = f.v.size();
    bool all = true;
    std::vector<std::array<double, 2>> poly;
    for (int v : f.v) {
      all = all && ok[size_t(v)];
      poly.push_back({scr[size_t(v)][0], scr[size_t(v)][1]});
    }
    if (!all || n < 3) continue;
    std::vector<KEvent> ev;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
      const double qx = line[i][0], qy = line[i][1];
      const double rx = line[i + 1][0] - qx, ry = line[i + 1][1] - qy;
      for (size_t j = 0; j < n; ++j) {
        const auto& A = poly[j];
        const auto& B = poly[(j + 1) % n];
        const double sx = B[0] - A[0], sy = B[1] - A[1];
        const double den = cross2(rx, ry, sx, sy);
        if (std::abs(den) < 1e-12) continue;
        const double ax = A[0] - qx, ay = A[1] - qy;
        const double u = cross2(ax, ay, sx, sy) / den, t = cross2(ax, ay, rx, ry) / den;
        if (u < 0 || u > 1 || t < 0 || t > 1) continue;
        KEvent e;
        e.pos = double(i) + u;
        e.x = qx + rx * u;
        e.y = qy + ry * u;
        if (t < 1e-4) e.kind = 0, e.j = int(j);
        else if (t > 1 - 1e-4) e.kind = 0, e.j = int((j + 1) % n);
        else e.kind = 1, e.j = int(j), e.t = t;
        ev.push_back(e);
      }
    }
    for (size_t i = 0; i < line.size(); ++i) {
      if (!inPolygon(poly, line[i][0], line[i][1])) continue;
      bool near = false;
      for (size_t j = 0; j < n && !near; ++j)
        near = segDist(line[i][0], line[i][1], poly[j][0], poly[j][1], poly[(j + 1) % n][0], poly[(j + 1) % n][1]) < 0.5;
      if (near) continue;
      KEvent e;
      e.pos = double(i);
      e.kind = 2;
      e.x = line[i][0];
      e.y = line[i][1];
      ev.push_back(e);
    }
    std::sort(ev.begin(), ev.end(), [](const KEvent& a, const KEvent& b) { return a.pos < b.pos; });
    // a corner met by two edges counts once
    std::vector<KEvent> uniq;
    for (const KEvent& e : ev)
      if (uniq.empty() || !(e.kind == 0 && uniq.back().kind == 0 && uniq.back().j == e.j)) uniq.push_back(e);
    // the first piece of the line that goes in and out of the face
    for (size_t s = 0; s < uniq.size(); ++s) {
      if (uniq[s].kind == 2) continue;
      std::vector<KEvent> inner;
      size_t t = s + 1;
      while (t < uniq.size() && uniq[t].kind == 2) inner.push_back(uniq[t++]);
      if (t >= uniq.size()) break;
      const KEvent &a = uniq[s], &b = uniq[t];
      auto cornerIdx = [&](const KEvent& e) { return e.kind == 0 ? e.j : -1; };
      bool valid = true;
      if (a.kind == 0 && b.kind == 0) {
        const int d = (cornerIdx(b) - cornerIdx(a) + int(n)) % int(n);
        valid = d != 0 && ((d != 1 && d != int(n) - 1) || !inner.empty());
      }
      else if (a.kind == 0 || b.kind == 0) {
        const KEvent& c = a.kind == 0 ? a : b;
        const KEvent& e = a.kind == 0 ? b : a;
        valid = !inner.empty() || (c.j != e.j && c.j != (e.j + 1) % int(n));
      }
      else
        valid = a.j != b.j || !inner.empty();
      if (valid && view.visible) {
        Vec3 pa, pb;
        UV ua, ub;
        if (!placeOf(f, a, pa, ua) || !placeOf(f, b, pb, ub) || !view.visible(lerp(pa, pb, 0.5))) valid = false;
      }
      if (!valid) {
        s = t - 1;
        continue;
      }
      Cut c;
      c.fi = fi;
      c.e1 = a;
      c.e2 = b;
      c.inner = inner;
      cuts.push_back(c);
      break;
    }
  }
  if (cuts.empty()) return r;

  // the new vertices on the edges (shared by the faces on both sides)
  std::map<EdgeKey, std::vector<std::pair<double, int>>> splits;
  auto edgeParam = [&](const Face& f, const KEvent& e, EdgeKey& key, double& t3) {
    const size_t n = f.v.size();
    const int a = f.v[size_t(e.j)], b = f.v[(size_t(e.j) + 1) % n];
    const double iza = scr[size_t(a)][2], izb = scr[size_t(b)][2];
    double t = e.t * izb / std::max(1e-30, (1 - e.t) * iza + e.t * izb);
    key = edgeKey(a, b);
    if (a != key.first) t = 1 - t;
    t3 = t;
  };
  for (const Cut& c : cuts)
    for (const KEvent* e : {&c.e1, &c.e2})
      if (e->kind == 1) {
        EdgeKey key;
        double t;
        edgeParam(m.faces[size_t(c.fi)], *e, key, t);
        splits[key].push_back({t, -1});
      }
  for (auto& kv : splits) {
    auto& list = kv.second;
    std::sort(list.begin(), list.end());
    std::vector<std::pair<double, int>> u;
    for (const auto& s : list)
      if (u.empty() || s.first - u.back().first > 1e-6) u.push_back({s.first, newVertBetween(m, kv.first.first, kv.first.second, s.first)});
    list = u;
    for (const auto& s : list) r.verts.insert(s.second);
  }
  auto splitVert = [&](const EdgeKey& key, double t) {
    int best = -1;
    double bd = 1e30;
    for (const auto& s : splits[key])
      if (std::abs(s.first - t) < bd) {
        bd = std::abs(s.first - t);
        best = s.second;
      }
    return best;
  };
  // the cut faces: the ends and inner points of their cuts (from the faces as they were)
  struct Plan {
    int x = -1, y = -1;
    std::vector<int> inner;
    std::vector<UV> innerUV;
  };
  std::map<int, Plan> plans;
  for (const Cut& c : cuts) {
    const Face& f = m.faces[size_t(c.fi)];
    Plan pl;
    for (int end = 0; end < 2; ++end) {
      const KEvent& e = end ? c.e2 : c.e1;
      int id = -1;
      if (e.kind == 0) id = f.v[size_t(e.j)];
      else {
        EdgeKey key;
        double t;
        edgeParam(f, e, key, t);
        id = splitVert(key, t);
      }
      (end ? pl.y : pl.x) = id;
    }
    for (const KEvent& e : c.inner) {
      Vec3 p;
      UV uv;
      if (!placeOf(f, e, p, uv)) continue;
      const int id = newVertFrom(m, f.v[0], p);
      pl.inner.push_back(id);
      pl.innerUV.push_back(uv);
      r.verts.insert(id);
    }
    plans[c.fi] = pl;
  }
  // every face gets the new vertices of its edges
  const size_t nf = m.faces.size();
  for (size_t fi = 0; fi < nf; ++fi) {
    Face& f = m.faces[fi];
    const size_t n = f.v.size();
    std::vector<int> nv;
    std::vector<UV> nu;
    for (size_t k = 0; k < n; ++k) {
      const int a = f.v[k], b = f.v[(k + 1) % n];
      nv.push_back(a);
      nu.push_back(uvAt(f, k));
      auto it = splits.find(edgeKey(a, b));
      if (it == splits.end()) continue;
      std::vector<std::pair<double, int>> list = it->second;
      if (a != it->first.first) {
        for (auto& s : list) s.first = 1 - s.first;
        std::sort(list.begin(), list.end());
      }
      for (const auto& s : list) {
        nv.push_back(s.second);
        nu.push_back(lerpUV(uvAt(f, k), uvAt(f, (k + 1) % n), s.first));
      }
    }
    f.v = nv;
    f.uv = nu;
  }
  // and the cut faces become two
  for (const auto& kv : plans) {
    const Plan& pl = kv.second;
    const Face f = m.faces[size_t(kv.first)];
    const int ix = cornerOf(f, pl.x), iy = cornerOf(f, pl.y);
    if (ix < 0 || iy < 0 || ix == iy) continue;
    const size_t n = f.v.size();
    std::vector<int> v1, v2;
    std::vector<UV> u1, u2;
    for (size_t k = size_t(ix);; k = (k + 1) % n) {
      v1.push_back(f.v[k]);
      u1.push_back(uvAt(f, k));
      if (int(k) == iy) break;
    }
    for (size_t i = pl.inner.size(); i-- > 0;) {
      v1.push_back(pl.inner[i]);
      u1.push_back(pl.innerUV[i]);
    }
    for (size_t k = size_t(iy);; k = (k + 1) % n) {
      v2.push_back(f.v[k]);
      u2.push_back(uvAt(f, k));
      if (int(k) == ix) break;
    }
    for (size_t i = 0; i < pl.inner.size(); ++i) {
      v2.push_back(pl.inner[i]);
      u2.push_back(pl.innerUV[i]);
    }
    m.faces[size_t(kv.first)].v = v1;
    m.faces[size_t(kv.first)].uv = u1;
    newFace(m, v2, u2, f);
  }
  return r;
}

// ===== poly build =====

bool borderEdges(const Mesh& m, std::vector<EdgeKey>& out, const std::function<bool(int face)>& editable)
{
  out.clear();
  std::set<std::pair<int, int>> he;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) he.insert({f.v[k], f.v[(k + 1) % f.v.size()]});
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    if (editable && !editable(fi)) continue;
    const Face& f = m.faces[size_t(fi)];
    for (size_t k = 0; k < f.v.size(); ++k) {
      const int a = f.v[k], b = f.v[(k + 1) % f.v.size()];
      if (!he.count({b, a})) out.push_back(edgeKey(a, b));
    }
  }
  return !out.empty();
}

int polyBuildFace(Mesh& m, int a, int b, const Vec3& p, int to, double uvScale, int tw, int th)
{
  const HalfEdges he = halfEdges(m);
  const bool ab = he.count({a, b}) > 0, ba = he.count({b, a}) > 0;
  if (ab == ba) return -1;
  const Face like = m.faces[size_t(ab ? he.at({a, b}) : he.at({b, a}))];
  if (to == a || to == b) return -1;
  const int c = to >= 0 ? to : newVertFrom(m, a, p);
  if (to < 0) m.verts[size_t(c)].weights = m.verts[size_t(a)].weights;
  const int nf = ab ? newFace(m, {b, a, c}, {}, like) : newFace(m, {a, b, c}, {}, like);
  autoUV(m, {nf}, uvScale, tw, th);
  return nf;
}

// ===== smooth, shrink / fatten =====

void smoothVerts(Mesh& m, const std::set<int>& verts, double factor, int repeat)
{
  std::map<int, std::set<int>> nb, border;
  std::set<std::pair<int, int>> he;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) he.insert({f.v[k], f.v[(k + 1) % f.v.size()]});
  for (const auto& e : he) {
    nb[e.first].insert(e.second);
    nb[e.second].insert(e.first);
    if (!he.count({e.second, e.first})) {
      border[e.first].insert(e.second);
      border[e.second].insert(e.first);
    }
  }
  for (const Edge& e : m.edges) {
    nb[e.a].insert(e.b);
    nb[e.b].insert(e.a);
  }
  for (int it = 0; it < std::max(1, repeat); ++it) {
    std::map<int, Vec3> to;
    for (int v : verts) {
      if (v < 0 || v >= int(m.verts.size())) continue;
      // a vertex on the border keeps to it
      const std::set<int>& n = border.count(v) ? border[v] : nb[v];
      if (n.empty()) continue;
      Vec3 avg{{0, 0, 0}};
      for (int w : n) avg = plus(avg, m.verts[size_t(w)].p);
      avg = times(avg, 1.0 / double(n.size()));
      to[v] = lerp(m.verts[size_t(v)].p, avg, factor);
    }
    for (const auto& kv : to) m.verts[size_t(kv.first)].p = kv.second;
  }
}

std::vector<Vec3> vertexNormals(const Mesh& m)
{
  std::vector<Vec3> n(m.verts.size(), Vec3{{0, 0, 0}});
  for (const Face& f : m.faces) {
    const Vec3 fn = faceNormal(m, f);
    for (int v : f.v) n[size_t(v)] = plus(n[size_t(v)], fn);
  }
  for (Vec3& x : n) x = normalize(x);
  return n;
}

void shrinkFatten(Mesh& m, const Mesh& base, const std::set<int>& verts, double dist)
{
  const std::vector<Vec3> n = vertexNormals(base);
  for (int v : verts)
    if (v >= 0 && v < int(base.verts.size()) && v < int(m.verts.size()))
      m.verts[size_t(v)].p = plus(base.verts[size_t(v)].p, times(n[size_t(v)], dist));
}

// ===== slide =====

std::vector<SlideRail> edgeSlideRails(const Mesh& m, const std::set<int>& verts)
{
  std::vector<SlideRail> out;
  std::set<EdgeKey> se;
  for (const EdgeKey& e : selectedEdges(m, verts)) se.insert(e);
  if (se.empty()) return out;
  const HalfEdges he = halfEdges(m);
  std::map<int, SlideRail> rails;
  auto other = [&](int fi, int v, bool before) {
    const Face& f = m.faces[size_t(fi)];
    const int k = cornerOf(f, v);
    const size_t n = f.v.size();
    return f.v[before ? (size_t(k) + n - 1) % n : (size_t(k) + 1) % n];
  };
  for (const auto& e : orientChains(se)) {
    const int a = e.first, b = e.second;
    auto L = he.find({a, b}), R = he.find({b, a});
    for (int v : {a, b}) {
      SlideRail& r = rails[v];
      r.v = v;
      // the left face has a -> b: at a the rail is the edge before, at b the one after
      if (L != he.end() && r.left < 0) {
        const int w = other(L->second, v, v == a);
        if (!se.count(edgeKey(v, w))) r.left = w;
      }
      if (R != he.end() && r.right < 0) {
        const int w = other(R->second, v, v == b);
        if (!se.count(edgeKey(v, w))) r.right = w;
      }
    }
  }
  for (const auto& kv : rails) out.push_back(kv.second);
  return out;
}

void edgeSlide(Mesh& m, const Mesh& base, const std::vector<SlideRail>& rails, double t)
{
  t = std::max(-1.0, std::min(1.0, t));
  for (const SlideRail& r : rails) {
    const Vec3& p = base.verts[size_t(r.v)].p;
    const int w = t >= 0 ? r.left : r.right;
    m.verts[size_t(r.v)].p = w >= 0 ? lerp(p, base.verts[size_t(w)].p, std::abs(t)) : p;
  }
}

// ===== rip =====

ToolResult ripVerts(Mesh& m, const std::set<int>& verts, const std::function<double(const Vec3&)>& score, bool fill)
{
  ToolResult r;
  const HalfEdges he = halfEdges(m);
  const std::set<EdgeKey> se = selectedEdges(m, verts);
  const std::vector<std::pair<int, int>> chain = orientChains(se);
  auto center = [&](int fi) { return faceCenter(m, m.faces[size_t(fi)]); };
  // which side goes: the one nearer to the mouse
  bool leftSide = true;
  if (!chain.empty() && score) {
    double sl = 0, sr = 0;
    int nl = 0, nr = 0;
    for (const auto& e : chain) {
      auto L = he.find(e), R = he.find({e.second, e.first});
      if (L != he.end()) sl += score(center(L->second)), ++nl;
      if (R != he.end()) sr += score(center(R->second)), ++nr;
    }
    leftSide = nl && (!nr || sl / nl <= sr / nr);
  }
  std::set<int> sideFaces;
  for (const auto& e : chain) {
    auto it = leftSide ? he.find(e) : he.find({e.second, e.first});
    if (it != he.end()) sideFaces.insert(it->second);
  }
  std::map<int, int> ripped;
  const std::vector<Face> orig = m.faces;
  for (int v : verts) {
    // the faces around v, in order (crossing the edge after v in each)
    std::vector<int> around;
    for (int fi = 0; fi < int(orig.size()); ++fi)
      if (cornerOf(orig[size_t(fi)], v) >= 0) around.push_back(fi);
    if (around.size() < 1) continue;
    auto nextOf = [&](int fi) {
      const Face& f = orig[size_t(fi)];
      return f.v[(size_t(cornerOf(f, v)) + 1) % f.v.size()];
    };
    auto prevOf = [&](int fi) {
      const Face& f = orig[size_t(fi)];
      return f.v[(size_t(cornerOf(f, v)) + f.v.size() - 1) % f.v.size()];
    };
    int start = around[0];
    for (int fi : around)
      if (!he.count({v, prevOf(fi)})) start = fi;   // an open fan starts at the border
    std::vector<int> fan{start};
    std::vector<int> cross;   // the vertex at the end of the edge after each face of the fan
    bool closed = false;
    for (size_t guard = 0; guard < around.size() + 1; ++guard) {
      const int x = nextOf(fan.back());
      cross.push_back(x);
      auto g = he.find({x, v});
      if (g == he.end()) break;
      if (g->second == fan[0]) {
        closed = true;
        break;
      }
      fan.push_back(g->second);
    }
    // the fan cut at the selected edges
    std::vector<std::vector<int>> sectors{{}};
    size_t first = 0;
    if (closed)
      for (size_t i = 0; i < fan.size(); ++i)
        if (se.count(edgeKey(v, cross[(i + fan.size() - 1) % fan.size()]))) {
          first = i;
          break;
        }
    for (size_t s = 0; s < fan.size(); ++s) {
      const size_t i = (first + s) % fan.size();
      sectors.back().push_back(fan[i]);
      if (s + 1 < fan.size() && i < cross.size() && se.count(edgeKey(v, cross[i]))) sectors.push_back({});
    }
    std::vector<int> take;
    if (se.empty() || chain.empty()) {
      if (fan.size() < 2) continue;
      int best = fan[0];   // a lone vertex: the face nearest to the mouse
      double bs = 1e300;
      for (int fi : fan) {
        const double s = score ? score(center(fi)) : 0;
        if (s < bs) {
          bs = s;
          best = fi;
        }
      }
      take = {best};
    }
    else {
      if (sectors.size() < 2) continue;   // the end of a cut inside the mesh: it stays joined
      for (const auto& sec : sectors)
        for (int fi : sec)
          if (sideFaces.count(fi) && take.empty()) take = sec;
      if (take.empty()) take = sectors[0];
    }
    const int nv = newVertFrom(m, v, m.verts[size_t(v)].p);
    ripped[v] = nv;
    r.verts.insert(nv);
    for (int fi : take)
      for (int& x : m.faces[size_t(fi)].v)
        if (x == v) x = nv;
  }
  if (fill && !ripped.empty())
    for (const auto& e : chain) {
      const int a = e.first, b = e.second;
      const int A = ripped.count(a) ? ripped[a] : a, B = ripped.count(b) ? ripped[b] : b;
      if (A == a && B == b) continue;
      auto L = he.find(e);
      if (L == he.end()) continue;
      const Face& like = orig[size_t(L->second)];
      std::vector<int> poly = leftSide ? std::vector<int>{a, b, B, A} : std::vector<int>{b, a, A, B};
      poly.erase(std::unique(poly.begin(), poly.end()), poly.end());
      if (poly.size() > 1 && poly.front() == poly.back()) poly.pop_back();
      if (poly.size() < 3) continue;
      std::vector<UV> uv;
      for (int x : poly) {
        const int k = cornerOf(like, x == A ? a : x == B ? b : x);
        uv.push_back(k >= 0 ? uvAt(like, size_t(k)) : UV());
      }
      r.faces.insert(newFace(m, poly, uv, like));
    }
  return r;
}

} // namespace model3d
