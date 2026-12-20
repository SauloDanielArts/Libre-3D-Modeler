// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/mesh.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <unordered_set>

namespace model3d {

// ===== numbers and vectors =====

double clean(double x)
{
  double r = std::floor(x * 1e5 + 0.5) / 1e5;
  if (r == 0) r = 0.0;   // no -0
  return r;
}

double snap(double x, double grid)
{
  return std::floor(x / grid + 0.5) * grid;
}

double dot(const Vec3& a, const Vec3& b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Vec3 cross(const Vec3& a, const Vec3& b)
{
  return Vec3{{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
}

Vec3 normalize(const Vec3& a)
{
  double l = std::sqrt(dot(a, a));
  if (l < 1e-12) return Vec3{{0, 0, 0}};
  return Vec3{{a[0] / l, a[1] / l, a[2] / l}};
}

Vec3 rotatePoint(const Vec3& p, const Vec3& c, const Vec3& a, double ang)
{
  double x = p[0] - c[0], y = p[1] - c[1], z = p[2] - c[2];
  double cs = std::cos(ang), sn = std::sin(ang);
  double d = a[0] * x + a[1] * y + a[2] * z;
  double cx = a[1] * z - a[2] * y, cy = a[2] * x - a[0] * z, cz = a[0] * y - a[1] * x;
  return Vec3{{clean(c[0] + x * cs + cx * sn + a[0] * d * (1 - cs)),
               clean(c[1] + y * cs + cy * sn + a[1] * d * (1 - cs)),
               clean(c[2] + z * cs + cz * sn + a[2] * d * (1 - cs))}};
}

// ===== faces and edges =====

std::vector<std::array<int, 3>> triangulate(const Mesh& m, const Face& f)
{
  std::vector<std::array<int, 3>> out;
  const int n = int(f.v.size());
  if (n < 3) return out;
  // the polygon in its own plane (the axis the normal points most along is dropped)
  const Vec3 nrm = faceNormal(m, f);
  int ax = 0;
  for (int k = 1; k < 3; ++k)
    if (std::abs(nrm[k]) > std::abs(nrm[ax])) ax = k;
  const int i0 = (ax + 1) % 3, i1 = (ax + 2) % 3;
  const double sgn = nrm[ax] < 0 ? -1 : 1;
  std::vector<std::array<double, 2>> p;
  for (int vi : f.v) p.push_back({m.verts[size_t(vi)].p[i0], m.verts[size_t(vi)].p[i1] * sgn});
  auto turn = [&](int a, int b, int c) {
    return (p[b][0] - p[a][0]) * (p[c][1] - p[a][1]) - (p[b][1] - p[a][1]) * (p[c][0] - p[a][0]);
  };
  bool convex = true;
  for (int k = 0; k < n && convex; ++k)
    if (turn(k, (k + 1) % n, (k + 2) % n) < -1e-12) convex = false;
  if (convex) {
    for (int k = 1; k + 1 < n; ++k) out.push_back({{0, k, k + 1}});
    return out;
  }
  std::vector<int> idx(static_cast<size_t>(n));
  for (int k = 0; k < n; ++k) idx[size_t(k)] = k;
  auto inside = [&](int a, int b, int c, int q) {
    return turn(a, b, q) >= -1e-12 && turn(b, c, q) >= -1e-12 && turn(c, a, q) >= -1e-12;
  };
  int guard = 0;
  while (idx.size() > 3 && guard++ < n * n) {
    bool cut = false;
    const int s = int(idx.size());
    for (int k = 0; k < s; ++k) {
      const int a = idx[size_t((k + s - 1) % s)], b = idx[size_t(k)], c = idx[size_t((k + 1) % s)];
      if (turn(a, b, c) <= 1e-12) continue;   // a reflex corner is no ear
      bool empty = true;
      for (int q : idx)
        if (q != a && q != b && q != c && inside(a, b, c, q)) {
          empty = false;
          break;
        }
      if (!empty) continue;
      out.push_back({{a, b, c}});
      idx.erase(idx.begin() + k);
      cut = true;
      break;
    }
    if (!cut) break;
  }
  if (idx.size() == 3) out.push_back({{idx[0], idx[1], idx[2]}});
  else   // not a simple polygon: what is left as a fan
    for (size_t k = 1; k + 1 < idx.size(); ++k) out.push_back({{idx[0], idx[k], idx[k + 1]}});
  return out;
}

Vec3 faceNormal(const Mesh& m, const Face& f)
{
  double nx = 0, ny = 0, nz = 0;
  const std::size_t n = f.v.size();
  for (std::size_t i = 0; i < n; ++i) {
    const Vec3& a = m.verts[f.v[i]].p;
    const Vec3& b = m.verts[f.v[(i + 1) % n]].p;
    nx += (a[1] - b[1]) * (a[2] + b[2]);
    ny += (a[2] - b[2]) * (a[0] + b[0]);
    nz += (a[0] - b[0]) * (a[1] + b[1]);
  }
  return normalize(Vec3{{nx, ny, nz}});
}

std::vector<std::vector<Vec3>> cornerNormals(const Mesh& m)
{
  std::vector<Vec3> fn(m.faces.size());
  std::vector<std::vector<int>> at(m.verts.size());   // vertex -> its smooth faces
  bool any = false;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    const Face& f = m.faces[fi];
    fn[fi] = faceNormal(m, f);
    if (!f.smooth) continue;
    any = true;
    for (int vi : f.v)
      if (vi >= 0 && vi < int(at.size())) at[size_t(vi)].push_back(int(fi));
  }
  std::vector<std::vector<Vec3>> out(m.faces.size());
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    const Face& f = m.faces[fi];
    out[fi].assign(f.v.size(), fn[fi]);
    if (!any || !f.smooth) continue;
    double minDot = -2;
    auto as = m.autoSmooth.find(f.obj);
    if (as != m.autoSmooth.end()) minDot = std::cos(as->second * 3.14159265358979323846 / 180) - 1e-9;
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      Vec3 s{{0, 0, 0}};
      for (int g : at[size_t(f.v[k])]) {
        const Face& o = m.faces[size_t(g)];
        if (o.obj != f.obj || dot(fn[size_t(g)], fn[fi]) < minDot) continue;
        for (int i = 0; i < 3; ++i) s[i] += fn[size_t(g)][i];
      }
      const Vec3 n = normalize(s);
      if (n[0] != 0 || n[1] != 0 || n[2] != 0) out[fi][k] = n;
    }
  }
  return out;
}

Vec3 faceCenter(const Mesh& m, const Face& f)
{
  double x = 0, y = 0, z = 0;
  for (int vi : f.v) {
    const Vec3& p = m.verts[vi].p;
    x += p[0]; y += p[1]; z += p[2];
  }
  const double n = double(f.v.size());
  return Vec3{{x / n, y / n, z / n}};
}

std::vector<int> compact(Mesh& m)
{
  std::vector<bool> used(m.verts.size(), false);
  for (const Face& f : m.faces)
    for (int vi : f.v) used[vi] = true;
  for (const Edge& e : m.edges) {
    if (e.a >= 0 && e.a < int(used.size())) used[e.a] = true;
    if (e.b >= 0 && e.b < int(used.size())) used[e.b] = true;
  }
  std::vector<int> remap(m.verts.size(), -1);
  std::vector<Vertex> nv;
  nv.reserve(m.verts.size());
  for (std::size_t i = 0; i < m.verts.size(); ++i) {
    if (used[i]) {
      remap[i] = int(nv.size());
      nv.push_back(std::move(m.verts[i]));
    }
  }
  m.verts = std::move(nv);
  for (Face& f : m.faces)
    for (int& vi : f.v) vi = remap[vi];
  const int nv0 = int(remap.size());
  for (Edge& e : m.edges) {
    e.a = (e.a >= 0 && e.a < nv0) ? remap[e.a] : -1;
    e.b = (e.b >= 0 && e.b < nv0) ? remap[e.b] : -1;
  }
  return remap;
}

namespace {

inline long long edgeKey(int a, int b)
{
  const long long K = 1LL << 32;
  return a < b ? a * K + b : b * K + a;
}

} // anonymous namespace

void cleanEdges(Mesh& m)
{
  if (m.edges.empty()) return;
  std::unordered_set<long long> have;
  for (const Face& f : m.faces) {
    const std::size_t n = f.v.size();
    for (std::size_t i = 0; i < n; ++i) have.insert(edgeKey(f.v[i], f.v[(i + 1) % n]));
  }
  const int nv = int(m.verts.size());
  std::vector<Edge> out;
  for (const Edge& e : m.edges) {
    if (e.a == e.b || e.a < 0 || e.b < 0 || e.a >= nv || e.b >= nv) continue;
    if (have.insert(edgeKey(e.a, e.b)).second) out.push_back(e);
  }
  m.edges = std::move(out);
}

int addEdge(Mesh& m, int a, int b)
{
  if (a < 0 || b < 0 || a == b) return -1;
  const std::size_t n = m.edges.size();
  m.edges.push_back(Edge{a, b});
  cleanEdges(m);
  if (m.edges.size() == n) return -1;
  return int(m.edges.size()) - 1;
}

int removeEdgesAt(Mesh& m, const std::set<int>& verts)
{
  std::vector<Edge> out;
  int removed = 0;
  for (const Edge& e : m.edges) {
    if (verts.count(e.a) || verts.count(e.b)) ++removed;
    else out.push_back(e);
  }
  m.edges = std::move(out);
  return removed;
}

void cleanFaces(Mesh& m)
{
  std::vector<Face> out;
  for (Face& f : m.faces) {
    std::vector<int> nv;
    std::vector<UV> nuv;
    const std::size_t n = f.v.size();
    for (std::size_t i = 0; i < n; ++i) {
      if (f.v[i] != f.v[(i + 1) % n]) {
        nv.push_back(f.v[i]);
        nuv.push_back(i < f.uv.size() ? f.uv[i] : UV());
      }
    }
    std::set<int> seen;
    bool ok = true;
    for (int vi : nv)
      if (!seen.insert(vi).second) ok = false;
    if (ok && nv.size() >= 3) {
      f.v = std::move(nv);
      f.uv = std::move(nuv);
      out.push_back(std::move(f));
    }
  }
  m.faces = std::move(out);
  cleanEdges(m);
}

std::vector<int> removeFaces(Mesh& m, const std::set<int>& faces)
{
  std::vector<Face> out;
  for (std::size_t i = 0; i < m.faces.size(); ++i)
    if (!faces.count(int(i))) out.push_back(std::move(m.faces[i]));
  m.faces = std::move(out);
  return compact(m);
}

bool bounds(const Mesh& m, Vec3& lo, Vec3& hi, const std::set<int>* only)
{
  const double inf = std::numeric_limits<double>::infinity();
  lo = Vec3{{inf, inf, inf}};
  hi = Vec3{{-inf, -inf, -inf}};
  bool any = false;
  for (std::size_t i = 0; i < m.verts.size(); ++i) {
    if (only && !only->count(int(i))) continue;
    any = true;
    for (int k = 0; k < 3; ++k) {
      lo[k] = std::min(lo[k], m.verts[i].p[k]);
      hi[k] = std::max(hi[k], m.verts[i].p[k]);
    }
  }
  return any;
}

// ===== objects =====

int nextObjId(const Mesh& m)
{
  int hi = 0;
  for (const Face& f : m.faces) hi = std::max(hi, f.obj);
  // ids still used by data of deleted objects are not given again, so a new
  // object never inherits their keys, visibility or flags
  for (const auto& kv : m.objNames) hi = std::max(hi, kv.first);
  for (const auto& kv : m.objFlags) hi = std::max(hi, kv.first);
  for (const auto& kv : m.anim.objs) hi = std::max(hi, std::max(kv.first, kv.second.parent));
  for (const auto& kv : m.anim.vis) hi = std::max(hi, kv.first);
  for (const auto& kv : m.modifiers) hi = std::max(hi, kv.first);
  for (const auto& kv : m.autoSmooth) hi = std::max(hi, kv.first);
  for (const Action& a : m.anim.actions) {
    for (const auto& kv : a.okeys) hi = std::max(hi, kv.first);
    for (const auto& kv : a.vkeys) hi = std::max(hi, kv.first);
  }
  return hi + 1;
}

std::string uniqueName(const Mesh& m, std::string base)
{
  // "Name.001" -> "Name"
  const std::size_t n = base.size();
  if (n >= 4 && base[n - 4] == '.' && std::isdigit((unsigned char)base[n - 3]) &&
      std::isdigit((unsigned char)base[n - 2]) && std::isdigit((unsigned char)base[n - 1]))
    base.resize(n - 4);
  std::set<int> alive;
  for (const Face& f : m.faces)
    if (f.obj) alive.insert(f.obj);
  std::set<std::string> used;
  for (const auto& kv : m.objNames)
    if (alive.count(kv.first)) used.insert(kv.second);
  if (!used.count(base)) return base;
  for (int i = 1; i <= 999; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", i);
    std::string s = base + buf;
    if (!used.count(s)) return s;
  }
  return base;
}

int newObject(Mesh& m, const std::vector<int>& faces, const std::string& name)
{
  const int id = nextObjId(m);
  m.objNames[id] = uniqueName(m, name.empty() ? std::string("Object") : name);
  for (int fi : faces) m.faces[fi].obj = id;
  return id;
}

bool ensureObjects(Mesh& m)
{
  bool missing = false;
  for (const Face& f : m.faces)
    if (!f.obj) { missing = true; break; }
  if (!missing) return false;
  std::map<int, std::vector<int>> vf;   // vertex -> faces without an object
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi)
    if (!m.faces[fi].obj)
      for (int vi : m.faces[fi].v) vf[vi].push_back(int(fi));
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    if (m.faces[fi].obj) continue;
    const int id = nextObjId(m);
    m.objNames[id] = uniqueName(m, "Object");
    std::vector<int> stack{int(fi)};
    m.faces[fi].obj = id;
    while (!stack.empty()) {
      const int c = stack.back();
      stack.pop_back();
      for (int vi : m.faces[c].v)
        for (int o : vf[vi])
          if (!m.faces[o].obj) {
            m.faces[o].obj = id;
            stack.push_back(o);
          }
    }
  }
  return true;
}

int separate(Mesh& m, const std::set<int>& faces, const std::string& name)
{
  if (faces.empty()) return 0;
  std::vector<bool> outside(m.verts.size(), false);
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi)
    if (!faces.count(int(fi)))
      for (int vi : m.faces[fi].v) outside[vi] = true;
  std::map<int, int> copy;
  std::vector<int> list(faces.begin(), faces.end());   // sorted
  for (int fi : list) {
    for (int& vi : m.faces[fi].v) {
      if (!outside[vi]) continue;
      auto it = copy.find(vi);
      if (it == copy.end()) {
        const Vertex nv = m.verts[vi];   // with its weights
        m.verts.push_back(nv);
        it = copy.emplace(vi, int(m.verts.size()) - 1).first;
      }
      vi = it->second;
    }
  }
  return newObject(m, list, name);
}

std::string objName(const Mesh& m, int id)
{
  auto it = m.objNames.find(id);
  return it != m.objNames.end() ? it->second : std::string("Object");
}

bool objFlag(const Mesh& m, int id, ObjFlag flag)
{
  auto it = m.objFlags.find(id);
  return it != m.objFlags.end() && (it->second & flag) != 0;
}

void setObjFlag(Mesh& m, int id, ObjFlag flag, bool on)
{
  int bits = 0;
  auto it = m.objFlags.find(id);
  if (it != m.objFlags.end()) bits = it->second;
  bits = on ? (bits | flag) : (bits & ~flag);
  if (bits) m.objFlags[id] = bits;
  else if (it != m.objFlags.end()) m.objFlags.erase(it);
}

} // namespace model3d

namespace model3d {

const Material* faceMaterial(const Mesh& m, const Face& f)
{
  return f.mat >= 1 && f.mat <= int(m.materials.size()) ? &m.materials[size_t(f.mat - 1)] : nullptr;
}

std::string uniqueMaterialName(const Mesh& m, std::string base)
{
  if (base.empty()) base = "Material";
  const std::size_t n = base.size();
  if (n >= 4 && base[n - 4] == '.' && std::isdigit((unsigned char)base[n - 3]) &&
      std::isdigit((unsigned char)base[n - 2]) && std::isdigit((unsigned char)base[n - 1]))
    base.resize(n - 4);
  std::set<std::string> used;
  for (const Material& mt : m.materials) used.insert(mt.name);
  if (!used.count(base)) return base;
  for (int i = 1; i <= 999; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", i);
    const std::string s = base + buf;
    if (!used.count(s)) return s;
  }
  return base;
}

void removeMaterial(Mesh& m, int i)
{
  if (i < 1 || i > int(m.materials.size())) return;
  m.materials.erase(m.materials.begin() + (i - 1));
  for (Face& f : m.faces) {
    if (f.mat == i) f.mat = 0;
    else if (f.mat > i) --f.mat;
  }
  for (Action& a : m.anim.actions) {
    std::map<int, std::vector<StepKey>> nk;
    for (auto& kv : a.mkeys)
      if (kv.first != i) nk[kv.first < i ? kv.first : kv.first - 1] = kv.second;
    a.mkeys = nk;
    std::map<int, std::map<std::string, std::vector<StepKey>>> nl;
    for (auto& kv : a.lkeys)
      if (kv.first != i) nl[kv.first < i ? kv.first : kv.first - 1] = kv.second;
    a.lkeys = nl;
  }
}

} // namespace model3d
