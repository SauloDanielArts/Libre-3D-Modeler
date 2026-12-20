// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/modifiers.h"

#include "model3d/csg.h"
#include "model3d/orientation.h"
#include "model3d/render.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <utility>

namespace model3d {

namespace {

using EdgeKey = std::pair<int, int>;

EdgeKey edgeKey(int a, int b) { return a < b ? EdgeKey(a, b) : EdgeKey(b, a); }

Vec3 mix(const Vec3& a, const Vec3& b, double t)
{
  return Vec3{{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}};
}

UV mixUV(const UV& a, const UV& b, double t) { return UV{a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t}; }

UV uvAt(const Face& f, std::size_t k) { return k < f.uv.size() ? f.uv[k] : UV(); }

// the mean of some bone weights
std::map<int, double> meanWeights(const Mesh& m, const std::vector<int>& verts)
{
  std::map<int, double> w;
  if (verts.empty()) return w;
  for (int vi : verts)
    for (const auto& kv : m.verts[size_t(vi)].weights) w[kv.first] += kv.second / double(verts.size());
  return w;
}

double side(const Mesh& m, int vi, const Vec3& o, const Vec3& n)
{
  const Vec3& p = m.verts[size_t(vi)].p;
  return (p[0] - o[0]) * n[0] + (p[1] - o[1]) * n[1] + (p[2] - o[2]) * n[2];
}

// cuts the faces of obj by the plane and keeps the part on the side n points to
void bisectObject(Mesh& m, std::vector<int>& src, int obj, const Vec3& o, const Vec3& n, double eps)
{
  std::map<EdgeKey, int> cut;   // an edge cut by the plane -> its new vertex
  std::vector<Face> faces;
  std::vector<int> from;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    const Face& f = m.faces[fi];
    if (f.obj != obj) {
      faces.push_back(f);
      from.push_back(src[fi]);
      continue;
    }
    const std::size_t cnt = f.v.size();
    std::vector<double> d(cnt);
    bool out = false, in = false;
    for (std::size_t k = 0; k < cnt; ++k) {
      d[k] = side(m, f.v[k], o, n);
      if (d[k] < -eps) out = true;
      else in = true;
    }
    if (!out) {
      faces.push_back(f);
      from.push_back(src[fi]);
      continue;
    }
    if (!in) continue;
    Face g = f;
    g.v.clear();
    g.uv.clear();
    for (std::size_t k = 0; k < cnt; ++k) {
      const std::size_t j = (k + 1) % cnt;
      if (d[k] >= -eps) {
        g.v.push_back(f.v[k]);
        g.uv.push_back(uvAt(f, k));
      }
      if ((d[k] > eps && d[j] < -eps) || (d[k] < -eps && d[j] > eps)) {
        const double t = d[k] / (d[k] - d[j]);
        const EdgeKey key = edgeKey(f.v[k], f.v[j]);
        auto it = cut.find(key);
        if (it == cut.end()) {
          // the same point from both faces of the edge: measured from its first vertex
          const double tk = key.first == f.v[k] ? t : 1 - t;
          Vertex v;
          v.p = mix(m.verts[size_t(key.first)].p, m.verts[size_t(key.second)].p, tk);
          const Vertex &a = m.verts[size_t(key.first)], &b = m.verts[size_t(key.second)];
          for (const auto& kv : a.weights) v.weights[kv.first] += kv.second * (1 - tk);
          for (const auto& kv : b.weights) v.weights[kv.first] += kv.second * tk;
          it = cut.emplace(key, int(m.verts.size())).first;
          m.verts.push_back(v);
        }
        g.v.push_back(it->second);
        g.uv.push_back(mixUV(uvAt(f, k), uvAt(f, j), t));
      }
    }
    if (g.v.size() >= 3) {
      faces.push_back(g);
      from.push_back(src[fi]);
    }
  }
  m.faces = std::move(faces);
  src = std::move(from);
}

// adds the faces of obj reflected on the plane
void mirrorObject(Mesh& m, std::vector<int>& src, int obj, const Vec3& o, const Vec3& n, const Modifier& md,
                  const std::vector<int>& boneMap)
{
  std::map<int, int> copyOf;
  const std::size_t nf = m.faces.size();
  for (std::size_t fi = 0; fi < nf; ++fi) {
    if (m.faces[fi].obj != obj) continue;
    Face g = m.faces[fi];
    for (int& vi : g.v) {
      auto it = copyOf.find(vi);
      if (it == copyOf.end()) {
        const double d = side(m, vi, o, n);
        int nv = vi;
        if (!md.merge || std::abs(d) > md.mergeDist) {
          Vertex v;
          const Vec3& p = m.verts[size_t(vi)].p;
          v.p = Vec3{{p[0] - 2 * d * n[0], p[1] - 2 * d * n[1], p[2] - 2 * d * n[2]}};
          for (const auto& kv : m.verts[size_t(vi)].weights) {
            const int b = md.mirrorBones && kv.first >= 1 && kv.first <= int(boneMap.size())
                            ? boneMap[size_t(kv.first - 1)] : kv.first;
            v.weights[b] += kv.second;
          }
          nv = int(m.verts.size());
          m.verts.push_back(v);
        }
        it = copyOf.emplace(vi, nv).first;
      }
      vi = it->second;
    }
    // a reflection turns the face over: its corners go the other way round
    std::reverse(g.v.begin(), g.v.end());
    std::reverse(g.uv.begin(), g.uv.end());
    m.faces.push_back(g);
    src.push_back(src[fi]);
  }
}

// one step of Catmull-Clark on the faces of obj
void subdivideObject(Mesh& m, std::vector<int>& src, int obj)
{
  std::vector<int> fl;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi)
    if (m.faces[fi].obj == obj && m.faces[fi].v.size() >= 3) fl.push_back(int(fi));
  if (fl.empty()) return;
  struct EdgeInfo {
    std::vector<int> faces;   // in fl
    int pt = -1;
  };
  std::map<EdgeKey, EdgeInfo> edges;
  std::map<int, std::vector<int>> vfaces;          // vertex -> its faces (in fl)
  std::map<int, std::vector<EdgeKey>> vedges;      // vertex -> its edges
  std::vector<Vec3> fp(fl.size());
  for (std::size_t i = 0; i < fl.size(); ++i) {
    const Face& f = m.faces[size_t(fl[i])];
    fp[i] = faceCenter(m, f);
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      const EdgeKey key = edgeKey(f.v[k], f.v[(k + 1) % f.v.size()]);
      EdgeInfo& e = edges[key];
      if (e.faces.empty()) {
        vedges[key.first].push_back(key);
        vedges[key.second].push_back(key);
      }
      e.faces.push_back(int(i));
      vfaces[f.v[k]].push_back(int(i));
    }
  }
  // the new places of the old vertices (from the old places)
  std::map<int, Vec3> moved;
  for (const auto& kv : vfaces) {
    const int v = kv.first;
    const Vec3& P = m.verts[size_t(v)].p;
    const std::vector<EdgeKey>& es = vedges[v];
    std::vector<int> rim;   // the other ends of the border edges
    for (const EdgeKey& e : es)
      if (edges[e].faces.size() != 2) rim.push_back(e.first == v ? e.second : e.first);
    Vec3 q = P;
    if (rim.empty() && es.size() >= 3) {
      const double n = double(es.size());
      Vec3 F{{0, 0, 0}}, R{{0, 0, 0}};
      for (int i : kv.second)
        for (int a = 0; a < 3; ++a) F[a] += fp[size_t(i)][a] / double(kv.second.size());
      for (const EdgeKey& e : es)
        for (int a = 0; a < 3; ++a)
          R[a] += (m.verts[size_t(e.first)].p[a] + m.verts[size_t(e.second)].p[a]) / (2 * n);
      for (int a = 0; a < 3; ++a) q[a] = (F[a] + 2 * R[a] + (n - 3) * P[a]) / n;
    }
    else if (rim.size() == 2) {
      const Vec3 &A = m.verts[size_t(rim[0])].p, &B = m.verts[size_t(rim[1])].p;
      for (int a = 0; a < 3; ++a) q[a] = (A[a] + B[a] + 6 * P[a]) / 8;
    }
    moved[v] = q;
  }
  // the edge points
  for (auto& kv : edges) {
    const int a = kv.first.first, b = kv.first.second;
    Vertex v;
    const Vec3 &A = m.verts[size_t(a)].p, &B = m.verts[size_t(b)].p;
    if (kv.second.faces.size() == 2) {
      const Vec3 &F0 = fp[size_t(kv.second.faces[0])], &F1 = fp[size_t(kv.second.faces[1])];
      for (int k = 0; k < 3; ++k) v.p[k] = (A[k] + B[k] + F0[k] + F1[k]) / 4;
    }
    else
      v.p = mix(A, B, 0.5);
    v.weights = meanWeights(m, {a, b});
    kv.second.pt = int(m.verts.size());
    m.verts.push_back(v);
  }
  for (const auto& kv : moved) m.verts[size_t(kv.first)].p = kv.second;
  // the face points and the new faces, each in the place of its face
  std::vector<Face> faces;
  std::vector<int> from;
  std::size_t next = 0;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    const Face& f = m.faces[fi];
    if (next >= fl.size() || int(fi) != fl[next]) {
      faces.push_back(f);
      from.push_back(src[fi]);
      continue;
    }
    Vertex c;
    c.p = fp[next];
    c.weights = meanWeights(m, f.v);
    const int ci = int(m.verts.size());
    m.verts.push_back(c);
    ++next;
    const std::size_t n = f.v.size();
    UV cuv;
    for (std::size_t k = 0; k < n; ++k) {
      cuv.u += uvAt(f, k).u / double(n);
      cuv.v += uvAt(f, k).v / double(n);
    }
    for (std::size_t k = 0; k < n; ++k) {
      const std::size_t nx = (k + 1) % n, pv = (k + n - 1) % n;
      Face g = f;
      g.v = {f.v[k], edges[edgeKey(f.v[k], f.v[nx])].pt, ci, edges[edgeKey(f.v[pv], f.v[k])].pt};
      g.uv = {uvAt(f, k), mixUV(uvAt(f, k), uvAt(f, nx), 0.5), cuv, mixUV(uvAt(f, pv), uvAt(f, k), 0.5)};
      faces.push_back(g);
      from.push_back(src[fi]);
    }
  }
  m.faces = std::move(faces);
  src = std::move(from);
}

// the object cut with (or joined to) the operand object; its faces are made again
void booleanObject(Mesh& m, std::vector<int>& src, int obj, const Modifier& md)
{
  if (!md.operand || md.operand == obj) return;
  std::vector<CsgPoly> a, b;
  auto add = [&](int fi, std::vector<CsgPoly>& list) {
    const Face& f = m.faces[size_t(fi)];
    auto corner = [&](std::size_t k) {
      CsgVert v;
      v.p = m.verts[size_t(f.v[k])].p;
      v.uv = uvAt(f, k);
      v.w = m.verts[size_t(f.v[k])].weights;
      return v;
    };
    // a convex face is one polygon, a concave one its triangles
    const std::vector<std::array<int, 3>> tris = triangulate(m, f);
    bool fan = tris.size() + 2 == f.v.size();
    for (std::size_t k = 0; fan && k < tris.size(); ++k)
      fan = tris[k][0] == 0 && tris[k][1] == int(k) + 1 && tris[k][2] == int(k) + 2;
    if (fan) {
      CsgPoly p;
      for (std::size_t k = 0; k < f.v.size(); ++k) p.v.push_back(corner(k));
      p.tag = fi;
      list.push_back(std::move(p));
    }
    else
      for (const auto& t : tris)
        list.push_back(CsgPoly{{corner(size_t(t[0])), corner(size_t(t[1])), corner(size_t(t[2]))}, fi});
  };
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    const Face& f = m.faces[size_t(fi)];
    if (f.v.size() < 3) continue;
    if (f.obj == obj) add(fi, a);
    else if (f.obj == md.operand) add(fi, b);
  }
  if (a.empty() || b.empty()) return;
  const std::vector<CsgPoly> res = csg(a, b, md.op);
  std::vector<Face> faces;
  std::vector<int> from;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi)
    if (m.faces[fi].obj != obj) {
      faces.push_back(m.faces[fi]);
      from.push_back(src[fi]);
    }
  // the corners at one place share a vertex
  std::map<std::array<long long, 3>, int> at;
  for (const CsgPoly& p : res) {
    Face g = m.faces[size_t(p.tag)];
    g.obj = obj;
    g.v.clear();
    g.uv.clear();
    for (const CsgVert& c : p.v) {
      const std::array<long long, 3> key{{std::llround(c.p[0] * 1e6), std::llround(c.p[1] * 1e6),
                                          std::llround(c.p[2] * 1e6)}};
      auto it = at.find(key);
      if (it == at.end()) {
        Vertex v;
        v.p = c.p;
        v.weights = c.w;
        it = at.emplace(key, int(m.verts.size())).first;
        m.verts.push_back(v);
      }
      if (!g.v.empty() && (g.v.back() == it->second || (g.v.size() > 1 && g.v.front() == it->second))) continue;
      g.v.push_back(it->second);
      g.uv.push_back(c.uv);
    }
    if (g.v.size() < 3) continue;
    faces.push_back(g);
    from.push_back(src[size_t(p.tag)]);
  }
  m.faces = std::move(faces);
  src = std::move(from);
}

bool used(const Modifier& md, bool render) { return render ? md.render : md.viewport; }

} // anonymous namespace

const char* modifierName(int kind)
{
  return kind == kModMirror ? "Mirror" : kind == kModSubdiv ? "Subdivision" : kind == kModBoolean ? "Boolean" : "Modifier";
}

bool hasModifiers(const Mesh& m, bool render)
{
  for (const auto& kv : m.modifiers)
    for (const Modifier& md : kv.second)
      if (used(md, render) && (md.kind != kModSubdiv || (render ? md.renderLevels : md.levels) > 0)) return true;
  return false;
}

int mirroredBone(const Mesh& m, int b)
{
  const std::vector<Bone>& bones = m.anim.bones;
  if (b < 1 || b > int(bones.size())) return b;
  const std::string& name = bones[size_t(b - 1)].name;
  static const std::pair<const char*, const char*> kSides[] = {
    {".L", ".R"}, {"_L", "_R"}, {".l", ".r"}, {"_l", "_r"}, {"Left", "Right"}, {"left", "right"}, {"LEFT", "RIGHT"}};
  auto ends = [](const std::string& s, const std::string& e) {
    return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0;
  };
  auto starts = [](const std::string& s, const std::string& e) { return s.compare(0, e.size(), e) == 0; };
  std::string other;
  for (const auto& sd : kSides)
    for (int dir = 0; dir < 2 && other.empty(); ++dir) {
      const std::string a = dir ? sd.second : sd.first, z = dir ? sd.first : sd.second;
      if (ends(name, a)) other = name.substr(0, name.size() - a.size()) + z;
      else if (starts(name, a) && a.size() > 2) other = z + name.substr(a.size());
    }
  if (other.empty()) return b;
  for (int i = 0; i < int(bones.size()); ++i)
    if (bones[size_t(i)].name == other) return i + 1;
  return b;
}

Vec3 objectOrigin(const Mesh& m, int obj)
{
  auto it = m.anim.objs.find(obj);
  return it != m.anim.objs.end() ? it->second.origin : Vec3{{0, 0, 0}};
}

std::array<Vec3, 3> objectMirrorAxes(const Mesh& m, int obj)
{
  auto it = m.objAxes.find(obj);
  if (it != m.objAxes.end())
    if (const std::optional<Axes> a = cleanAxes(it->second)) return *a;
  return kGlobalAxes;
}

Mesh evaluate(const Mesh& m, bool render, std::vector<int>* source)
{
  Mesh out = m;
  out.modifiers.clear();
  std::vector<int> src(m.faces.size());
  std::iota(src.begin(), src.end(), 0);
  std::vector<int> boneMap;
  for (int b = 1; b <= int(m.anim.bones.size()); ++b) boneMap.push_back(mirroredBone(m, b));
  for (const auto& kv : m.modifiers) {
    const int obj = kv.first;
    for (const Modifier& md : kv.second) {
      if (!used(md, render)) continue;
      if (md.kind == kModMirror) {
        const Vec3 o = objectOrigin(m, obj);
        const std::array<Vec3, 3> ax = objectMirrorAxes(m, obj);
        for (int i = 0; i < 3; ++i) {
          if (!md.axis[size_t(i)]) continue;
          const Vec3& n = ax[size_t(i)];
          if (md.bisect[size_t(i)]) {
            const Vec3 keep = md.flip[size_t(i)] ? Vec3{{-n[0], -n[1], -n[2]}} : n;
            bisectObject(out, src, obj, o, keep, std::max(1e-9, md.mergeDist));
          }
          mirrorObject(out, src, obj, o, n, md, boneMap);
        }
      }
      else if (md.kind == kModBoolean)
        booleanObject(out, src, obj, md);
      else if (md.kind == kModSubdiv) {
        const int lv = std::max(0, std::min(6, render ? md.renderLevels : md.levels));
        for (int k = 0; k < lv; ++k) subdivideObject(out, src, obj);
      }
    }
  }
  if (source) *source = std::move(src);
  return out;
}

void applyModifiers(Mesh& m, int obj, int upto)
{
  auto it = m.modifiers.find(obj);
  if (it == m.modifiers.end() || upto < 0) return;
  std::vector<Modifier> list = it->second;
  upto = std::min(upto, int(list.size()) - 1);
  std::map<int, std::vector<Modifier>> all = m.modifiers;
  m.modifiers.clear();
  m.modifiers[obj].assign(list.begin(), list.begin() + upto + 1);
  for (Modifier& md : m.modifiers[obj]) md.viewport = true;   // as it is shown, even when hidden
  Mesh out = evaluate(m, false);
  all[obj].erase(all[obj].begin(), all[obj].begin() + upto + 1);
  if (all[obj].empty()) all.erase(obj);
  out.modifiers = all;
  compact(out);
  m = std::move(out);
}

void copyObjectModifiers(Mesh& to, const Mesh& from, int src, int dst, const Vec3& off)
{
  auto as = from.autoSmooth.find(src);
  if (as != from.autoSmooth.end()) to.autoSmooth[dst] = as->second;
  auto md = from.modifiers.find(src);
  if (md == from.modifiers.end()) return;
  to.modifiers[dst] = md->second;
  if (!to.anim.objs.count(dst)) {
    const Vec3 o = objectOrigin(from, src);
    to.anim.objs[dst].origin = Vec3{{o[0] + off[0], o[1] + off[1], o[2] + off[2]}};
  }
}

void clipToMirror(Mesh& m, const std::vector<int>& verts, const std::vector<Vec3>& before)
{
  if (m.modifiers.empty() || verts.empty()) return;
  std::map<int, int> objOf;
  for (int vi : verts) objOf[vi] = 0;
  for (const Face& f : m.faces)
    for (int vi : f.v) {
      auto it = objOf.find(vi);
      if (it != objOf.end() && !it->second) it->second = f.obj;
    }
  for (std::size_t i = 0; i < verts.size() && i < before.size(); ++i) {
    const int obj = objOf[verts[i]];
    auto mods = m.modifiers.find(obj);
    if (!obj || mods == m.modifiers.end()) continue;
    for (const Modifier& md : mods->second) {
      if (md.kind != kModMirror || !md.clipping || !md.viewport) continue;
      const Vec3 o = objectOrigin(m, obj);
      const std::array<Vec3, 3> ax = objectMirrorAxes(m, obj);
      for (int a = 0; a < 3; ++a) {
        if (!md.axis[size_t(a)]) continue;
        const Vec3& n = ax[size_t(a)];
        Vec3& p = m.verts[size_t(verts[i])].p;
        const Vec3& b = before[i];
        const double d0 = (b[0] - o[0]) * n[0] + (b[1] - o[1]) * n[1] + (b[2] - o[2]) * n[2];
        const double d = (p[0] - o[0]) * n[0] + (p[1] - o[1]) * n[1] + (p[2] - o[2]) * n[2];
        // on the plane it stays there; past the plane it stops on it
        if (std::abs(d0) <= md.mergeDist || (d0 > 0 && d < 0) || (d0 < 0 && d > 0))
          for (int k = 0; k < 3; ++k) p[k] -= d * n[k];
      }
    }
  }
}

RenderOptions remapOptions(const RenderOptions& opts, const std::vector<int>& source)
{
  RenderOptions o = opts;
  if (opts.darken.empty() && opts.faceColor.empty()) return o;
  o.darken.clear();
  o.faceColor.clear();
  for (int i = 0; i < int(source.size()); ++i) {
    if (opts.darken.count(source[size_t(i)])) o.darken.insert(i);
    auto it = opts.faceColor.find(source[size_t(i)]);
    if (it != opts.faceColor.end()) o.faceColor[i] = it->second;
  }
  return o;
}

void remapBuffer(RenderBuffer& b, const std::vector<int>& source)
{
  auto map = [&](int& id) {
    if (id > 0 && id <= int(source.size())) id = source[size_t(id - 1)] + 1;
  };
  for (int& id : b.fid) map(id);
  for (int& id : b.cfid) map(id);
  std::map<int, int> lv;
  for (const auto& kv : b.faceLevel) {
    int id = kv.first;
    map(id);
    lv.emplace(id, kv.second);
  }
  b.faceLevel = std::move(lv);
}

void renderModified(const Mesh& m, bool render, const RenderCamera& cam, RenderBuffer& b, const Texture* tex,
                    const RenderOptions& opts)
{
  if (!hasModifiers(m, render)) {
    model3d::render(m, cam, b, tex, opts);
    return;
  }
  std::vector<int> src;
  const Mesh ev = evaluate(m, render, &src);
  model3d::render(ev, cam, b, tex, remapOptions(opts, src));
  remapBuffer(b, src);
}

} // namespace model3d
