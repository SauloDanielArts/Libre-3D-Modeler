// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// UV, modeling operations and OBJ export, step by step as the script that
// wrote testdata/ops_log.txt and the other reference files of this test.

#include "tests/test.h"

#include "model3d/mesh.h"
#include "model3d/modifiers.h"
#include "model3d/obj_export.h"
#include "model3d/ops.h"
#include "model3d/primitives.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"
#include "model3d/tools.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace model3d;
using model3d::testdata::readTestFile;

namespace {

std::string fmt(double x) { return formatNumber(x); }
std::string str(int x) { return std::to_string(x); }
std::string boolStr(bool b) { return b ? "true" : "false"; }

std::string join(const std::vector<std::string>& l, const char* sep)
{
  std::string s;
  for (std::size_t i = 0; i < l.size(); ++i) s += (i ? sep : "") + l[i];
  return s;
}

// 1-based, as the text format and the reference log
std::string listStr(const std::vector<int>& l)
{
  if (l.empty()) return "-";
  std::vector<std::string> p;
  for (int i : l) p.push_back(str(i + 1));
  return join(p, ",");
}
std::string setStr(const std::set<int>& s) { return listStr(std::vector<int>(s.begin(), s.end())); }
std::string vec(const Vec3& v) { return fmt(v[0]) + "," + fmt(v[1]) + "," + fmt(v[2]); }
std::string uvStr(const Face& f)
{
  std::vector<std::string> p;
  for (const UV& t : f.uv) p.push_back(fmt(t.u) + ":" + fmt(t.v));
  return join(p, " ");
}
std::string scaleStr(double s) { return fmt(s > 0 ? s : -1); }
std::vector<int> range(int a, int b)
{
  std::vector<int> l;
  for (int i = a; i <= b; ++i) l.push_back(i);
  return l;
}

struct Log {
  std::vector<std::string> lines;
  void operator()(const std::vector<std::string>& parts) { lines.push_back(join(parts, " ")); }
};

std::vector<std::string> splitLines(const std::string& s)
{
  std::vector<std::string> out;
  std::istringstream in(s);
  std::string line;
  while (std::getline(in, line)) out.push_back(line);
  return out;
}

} // anonymous namespace

TEST(Model3dOps, MatchesTheLuaVersion)
{
  Log log;
  const char* kSide[] = { "+y", "-y", "+x", "-x", "+z", "-z" };

  // 1. loops and loop cut
  Mesh m;
  newObject(m, addPrimitive(m, Primitive::Cube, 2, 8), "Box");
  const auto ring = loopRing(m, 0, 0);
  ASSERT_TRUE(bool(ring));
  std::vector<std::string> rf;
  for (const RingFace& r : ring->faces)
    rf.push_back(str(r.face + 1) + ":" + str(r.s + 1) + ":" + str(r.e + 1) + ":" + str(r.s2 + 1) + ":" + str(r.e2 + 1));
  log({"ring", str(ring->s0 + 1), str(ring->e0 + 1), boolStr(ring->closed), join(rf, " ")});
  double d = 0.5;
  const std::vector<double> ts = loopCutParams(3, d);
  log({"params", fmt(d), fmt(ts[0]), fmt(ts[1]), fmt(ts[2])});
  const LoopCutResult c1 = loopCut(m, *ring, 2, 0.1);
  log({"cut", listStr(c1.newVerts), listStr(c1.newEdges)});
  const auto ring2 = loopRing(m, 1, 1);
  ASSERT_TRUE(bool(ring2));
  const LoopCutResult c2 = loopCut(m, *ring2, 1, 0, {0.25});
  log({"cut2", listStr(c2.newVerts), listStr(c2.newEdges)});
  EXPECT_EQ(readTestFile("loopcut.p3d"), serialize(m));
  log({"loop", setStr(edgeLoop(m, c1.newEdges[0], c1.newEdges[1]))});
  log({"loop2", setStr(edgeLoop(m, c2.newEdges[0], c2.newEdges[1], [](int fi) { return fi != 2; }))});
  Mesh plane;
  addPrimitive(plane, Primitive::Plane, 2, 8);
  const auto open = loopRing(plane, 0, 0);
  log({"ring-open", boolStr(open->closed), str(int(open->faces.size()))});
  Mesh pyr;
  addPrimitive(pyr, Primitive::Pyramid, 1, 8);
  log({"ring-tri", loopRing(pyr, 0, 0) ? "ring" : "nil"});

  // 2. UV
  for (const Vec3& n : {Vec3{{0, 1, 0}}, Vec3{{0, -1, 0}}, Vec3{{1, 0.2, 0}}, Vec3{{-1, 0, 0.5}},
                        Vec3{{0.1, 0, 1}}, Vec3{{0, 0.3, -1}}}) {
    const AxisBasis ab = axisBasis(n);
    log({"axis", kSide[ab.side], vec(ab.R), vec(ab.U)});
  }
  Mesh u;
  newObject(u, addPrimitive(u, Primitive::Cube, 1, 8), "Cube");
  newObject(u, addPrimitive(u, Primitive::Sphere, 1, 8, Vec3{{2, 0, 0}}), "Ball");
  newObject(u, addPrimitive(u, Primitive::Cylinder, 1, 6, Vec3{{-2, 0, 0}}), "Can");
  const int nCube = 6;
  boxUV(u, u.faces[1], 16, 64, 64);
  log({"box", uvStr(u.faces[1])});
  log({"unwrap", scaleStr(unwrap(u, range(0, nCube - 1), 16, 64, 64))});
  int nSphere = 0;
  for (int i = 0; i < int(u.faces.size()); ++i)
    if (u.faces[i].obj == 2) nSphere = i;
  log({"fit", scaleStr(fitUnwrap(u, range(nCube, nSphere), 128, 128, 1))});
  log({"fit-none", scaleStr(fitUnwrap(u, range(0, int(u.faces.size()) - 1), 2, 2, 1))});
  const std::vector<int> rest = range(nSphere + 1, int(u.faces.size()) - 1);
  const std::vector<Rect> used = usedUVRects(u, std::set<int>(rest.begin(), rest.end()), 128, 128);
  log({"used", str(int(used.size())), fmt(used[0][0]) + "," + fmt(used[0][1]) + "," + fmt(used[0][2]) + "," + fmt(used[0][3])});
  log({"auto", scaleStr(autoUV(u, rest, 8, 128, 128))});
  log({"auto-small", scaleStr(autoUV(u, range(0, nCube - 1), 40, 64, 64))});
  EXPECT_EQ(readTestFile("uv.p3d"), serialize(u));
  projectUV(u, {0, 1}, Vec3{{1, 0, 0}}, Vec3{{0, 1, 0}}, 10);
  log({"project", uvStr(u.faces[0]), "|", uvStr(u.faces[1])});
  const std::pair<const char*, UVTransform> kinds[] = {
    {"rot", UVTransform::Rotate}, {"flipu", UVTransform::FlipU}, {"flipv", UVTransform::FlipV}, {"scale", UVTransform::Scale}};
  for (const auto& k : kinds) {
    std::vector<UV*> pts;
    for (UV& t : u.faces[2].uv) pts.push_back(&t);
    for (UV& t : u.faces[3].uv) pts.push_back(&t);
    transformUV(pts, k.second, 1.5);
    log({"xf", k.first, uvStr(u.faces[2]), "|", uvStr(u.faces[3])});
  }
  Mesh t;
  addPrimitive(t, Primitive::Plane, 1, 8);
  addPrimitive(t, Primitive::Pyramid, 1, 8, Vec3{{2, 0, 0}});
  t.faces[0].uv = {{1, 1}, {5, 1}, {5, 5}, {1, 5}};
  t.faces[1].uv = {{8, 2}, {12, 2}, {10, 6}};
  std::vector<std::vector<UV>> old(t.faces.size());
  old[0] = t.faces[0].uv;
  old[1] = t.faces[1].uv;
  t.faces[0].uv = {{14, 9}, {22, 9}, {22, 13}, {14, 13}};
  t.faces[1].uv = {{3, 12}, {3, 8}, {7.5, 10.5}};
  std::vector<int> img(256, -1);
  remapTexture(old, t.faces, 16, 16, [](int x, int y) { return uint32_t(x + 16 * y); },
               [&](int x, int y, uint32_t c) { img[y * 16 + x] = int(c); });
  std::vector<std::string> px;
  for (int c : img) px.push_back(c < 0 ? "." : str(c));
  log({"remap", join(px, " ")});

  // 3. extrude, duplicate
  Mesh e;
  newObject(e, addPrimitive(e, Primitive::Cube, 1, 8), "Box");
  e.faces[4].doubleSided = true;
  log({"extrude", setStr(extrude(e, {4}, 0.5, 8, 64, 64))});
  log({"extrude2", setStr(extrude(e, {0, 2}, -0.25, 8, 64, 64))});
  log({"dup", setStr(duplicate(e, {1, 3}, Vec3{{0.5, 0, -1}}))});
  EXPECT_EQ(readTestFile("extrude.p3d"), serialize(e));

  // 4. mirror
  const std::vector<Reflection> sets = mirrorSets({MirrorPlane{0, 0}, MirrorPlane{2, 0.5}});
  std::vector<std::string> ss;
  for (const Reflection& r : sets) {
    std::vector<std::string> p;
    for (const MirrorPlane& pl : r) p.push_back(str(pl.axis + 1) + "@" + fmt(pl.c));
    ss.push_back(join(p, "+"));
  }
  log({"sets", join(ss, " ")});
  log({"reflect", vec(reflect(Vec3{{1, 2, 3}}, sets[2])), vec(reflectDir(Vec3{{1, 2, 3}}, sets[2]))});
  Mesh mm;
  newObject(mm, addPrimitive(mm, Primitive::Cube, 2, 8), "A");
  newObject(mm, addPrimitive(mm, Primitive::Pyramid, 1, 8, Vec3{{0, 2, 0}}), "B");
  std::vector<MovedVert> moved;
  for (int vi = 0; vi < int(mm.verts.size()); ++vi) {
    const Vec3& p = mm.verts[vi].p;
    if (p[0] > 0.01 || (vi > 7 && std::fabs(p[0]) < 1e-6)) moved.push_back(MovedVert{vi, p});
  }
  for (const MovedVert& mv : moved) mm.verts[mv.v].p[1] += 0.25;
  const std::vector<Reflection> xOnly{Reflection{MirrorPlane{0, 0}}};
  std::vector<MirrorPair> pr;
  std::vector<MirrorLock> lock;
  mirrorPairs(mm, moved, xOnly, nullptr, pr, lock);
  std::vector<std::string> pl, lk;
  for (const MirrorPair& q : pr) pl.push_back(str(q.from + 1) + ">" + str(q.to + 1));
  for (const MirrorLock& k : lock) lk.push_back(str(k.v + 1) + ":" + str(k.axis + 1) + ":" + fmt(k.c));
  std::sort(lk.begin(), lk.end());
  log({"pairs", join(pl, " "), "lock", lk.empty() ? "-" : join(lk, ",")});
  applyMirror(mm, pr, lock);
  EXPECT_EQ(readTestFile("mirror.p3d"), serialize(mm));
  std::set<int> right;
  for (int fi = 0; fi < int(mm.faces.size()); ++fi)
    if (faceCenter(mm, mm.faces[fi])[0] > 0.5) right.insert(fi);
  log({"mfaces", setStr(right), setStr(mirrorFaces(mm, right, xOnly))});

  // 5. points on the surface
  Mesh s;
  addPrimitive(s, Primitive::Cube, 2, 8);
  for (int fi = 0; fi < int(s.faces.size()); ++fi) {
    const double o = (fi + 1) * 10;
    s.faces[fi].uv = {{o, 0}, {o + 10, 0}, {o + 10, 10}, {o, 10}};
  }
  const auto at = pointAtUV(s, s.faces[0], 13, 4);
  log({"at", at ? vec(*at) : "nil", pointAtUV(s, s.faces[0], 99, 4) ? "point" : "nil"});
  const Vec3 n1{{0, 0, 1}}, n2{{1, 0, 0}}, n4{{0, -1, 0}};
  const std::pair<Vec3, const Vec3*> probes[] = {
    {Vec3{{0.2, 0.3, 1}}, &n1}, {Vec3{{1.01, 0, 0}}, &n2}, {Vec3{{0, 0, 0}}, nullptr}, {Vec3{{0.5, 1, 0.5}}, &n4}};
  for (const auto& q : probes) {
    const auto hit = surfaceUV(s, q.first, q.second, 0.05);
    if (hit) log({"surf", str(hit->face + 1), fmt(hit->u), fmt(hit->v)});
    else log({"surf", "nil", "nil", "nil"});
  }

  // 6. merge, weld, fill, flip, linked
  Mesh w;
  newObject(w, addPrimitive(w, Primitive::Cube, 1, 8), "A");
  newObject(w, addPrimitive(w, Primitive::Cube, 1, 8, Vec3{{1, 0, 0}}), "B");
  addEdge(w, 0, 2);
  const int merged = mergeVerts(w, {1, 2}, Vec3{{0, 0.5, 0.5}});
  log({"merge", merged >= 0 ? str(merged + 1) : "nil"});
  duplicate(w, {0}, Vec3{{0, 0, 0}});
  w.faces.back().obj = w.faces[0].obj;
  log({"weld", str(weld(w))});
  EXPECT_EQ(readTestFile("weld.p3d"), serialize(w));
  Mesh f0;
  addPrimitive(f0, Primitive::Cube, 1, 8);
  const std::set<int> vs(f0.faces[4].v.begin(), f0.faces[4].v.end());
  removeFaces(f0, {4});
  const Vec3 up{{0, 1, 0}}, down{{0, -1, 0}};
  const int fa = fillFace(f0, vs, &up), fb = fillFace(f0, {0, 1});
  log({"fill", fa >= 0 ? str(fa + 1) : "nil", fb >= 0 ? str(fb + 1) : "nil"});
  const int fc = fillFace(f0, vs, &down);
  log({"fill-down", fc >= 0 ? str(fc + 1) : "nil"});
  flipFace(f0.faces[0]);
  EXPECT_EQ(readTestFile("fill.p3d"), serialize(f0));
  std::set<int> lv, lf;
  linkedVerts(u, {0}, lv, lf);
  log({"linked", setStr(lv), setStr(lf)});

  // compare the log
  const std::vector<std::string> want = splitLines(readTestFile("ops_log.txt"));
  ASSERT_EQ(want.size(), log.lines.size());
  for (std::size_t i = 0; i < want.size(); ++i) EXPECT_EQ(want[i], log.lines[i]);
}

TEST(Model3dOps, ObjExportMatchesTheLuaVersion)
{
  Mesh o;
  newObject(o, addPrimitive(o, Primitive::Pyramid, 1, 8), "My Pyramid");
  addPrimitive(o, Primitive::Plane, 1, 8, Vec3{{2, 0, 0}});
  newObject(o, addPrimitive(o, Primitive::Cube, 0.5, 8, Vec3{{-2, 0, 0}}), "Box");
  o.faces[0].obj = 0;
  o.faces[1].hidden = true;
  o.faces[0].uv = {{0, 0}, {16, 0}, {8, 8}};
  addEdge(o, 0, 6);
  const ObjFiles files = toOBJ(o, 32, 16, "model.mtl", "model.png");
  EXPECT_EQ(readTestFile("export.obj"), files.obj);
  EXPECT_EQ(readTestFile("export.mtl"), files.mtl);
}

TEST(Model3dOps, LoopCutParamsClampTheSlide)
{
  double d = -1;
  const std::vector<double> ts = loopCutParams(1, d);
  EXPECT_NEAR(-0.48, d, 1e-12);
  EXPECT_NEAR(0.02, ts[0], 1e-12);
}

TEST(Model3dOps, RecalcNormalsPointOutOrIn)
{
  Mesh m;
  addPrimitive(m, Primitive::Cube, 1);
  addPrimitive(m, Primitive::Sphere, 1, 8, Vec3{{3, 0, 0}});
  const int cubeFaces = 6;
  auto outward = [&](int fi) {
    const Vec3 c = fi < cubeFaces ? Vec3{{0, 0, 0}} : Vec3{{3, 0, 0}};
    const Vec3 fc = faceCenter(m, m.faces[fi]);
    return dot(faceNormal(m, m.faces[fi]), Vec3{{fc[0] - c[0], fc[1] - c[1], fc[2] - c[2]}}) > 0;
  };
  std::set<int> all;
  for (int fi = 0; fi < int(m.faces.size()); ++fi) all.insert(fi);
  // scrambled: every third face turned around, the whole sphere inside out
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (fi % 3 == 0) flipFace(m.faces[fi]);
  for (int fi = cubeFaces; fi < int(m.faces.size()); ++fi) flipFace(m.faces[fi]);
  EXPECT_TRUE(recalcNormals(m, all, true) > 0);
  for (int fi : all) EXPECT_TRUE(outward(fi));
  EXPECT_EQ(0, recalcNormals(m, all, true));
  EXPECT_EQ(int(all.size()), recalcNormals(m, all, false));
  for (int fi : all) EXPECT_FALSE(outward(fi));
  // only the cube
  EXPECT_EQ(cubeFaces, recalcNormals(m, {0, 1, 2, 3, 4, 5}, true));
  for (int fi = 0; fi < cubeFaces; ++fi) EXPECT_TRUE(outward(fi));
  EXPECT_FALSE(outward(cubeFaces));
}

// ===== the Edit Mode tools =====

namespace {

Mesh toolCube()
{
  Mesh m;
  Primitive kind;
  primitiveFromName("Cube", kind);
  std::vector<int> f = addPrimitive(m, kind, 1, 8);
  autoUV(m, f, 8, 64, 64);
  newObject(m, f, "Cube");
  return m;
}

// a strip of two quads in the XY plane, facing +Z: 0 1 2 at y = 0, 3 4 5 at y = 1
Mesh strip()
{
  Mesh m;
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 3; ++x) {
      Vertex v;
      v.p = {{double(x), double(y), 0}};
      m.verts.push_back(v);
    }
  for (const std::vector<int>& q : {std::vector<int>{0, 1, 4, 3}, std::vector<int>{1, 2, 5, 4}}) {
    Face f;
    f.v = q;
    f.uv.assign(4, UV());
    m.faces.push_back(f);
  }
  return m;
}

// every edge has a face on both sides, the same way round
bool closedSurface(const Mesh& m)
{
  std::map<std::pair<int, int>, int> he;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) ++he[{f.v[k], f.v[(k + 1) % f.v.size()]}];
  for (const auto& kv : he)
    if (kv.second != 1 || !he.count({kv.first.second, kv.first.first})) return false;
  return true;
}

double meshArea(const Mesh& m)
{
  double s = 0;
  for (const Face& f : m.faces)
    for (const auto& t : triangulate(m, f)) {
      const Vec3& a = m.verts[size_t(f.v[size_t(t[0])])].p;
      const Vec3& b = m.verts[size_t(f.v[size_t(t[1])])].p;
      const Vec3& c = m.verts[size_t(f.v[size_t(t[2])])].p;
      const Vec3 n = cross({{b[0] - a[0], b[1] - a[1], b[2] - a[2]}}, {{c[0] - a[0], c[1] - a[1], c[2] - a[2]}});
      s += std::sqrt(dot(n, n)) / 2;
    }
  return s;
}

int faceWith(const Mesh& m, const Vec3& normal)
{
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (dot(faceNormal(m, m.faces[size_t(fi)]), normal) > 0.99) return fi;
  return -1;
}

// the top view of the strip: 100 px a unit, nothing hidden
KnifeView topView()
{
  KnifeView v;
  v.project = [](const Vec3& p, double& x, double& y, double& iz) {
    x = p[0] * 100;
    y = -p[1] * 100;
    iz = 1;
    return true;
  };
  return v;
}

} // namespace

TEST(Model3dTools, InsetsAFaceAndARegion)
{
  Mesh m = toolCube();
  const int top = faceWith(m, {{0, 1, 0}});
  ASSERT_GE(top, 0);
  ToolResult r = insetFaces(m, {top}, 0.25, 0, false);
  EXPECT_EQ(10u, m.faces.size());
  EXPECT_EQ(12u, m.verts.size());
  EXPECT_TRUE(closedSurface(m));
  EXPECT_NEAR(6.0, meshArea(m), 1e-9);   // flat: the same surface
  Mesh one;
  one.verts = m.verts;
  one.faces = {m.faces[size_t(top)]};
  EXPECT_NEAR(0.25, meshArea(one), 1e-9);   // the inner face: 0.5 x 0.5
  EXPECT_EQ(std::set<int>({top}), r.faces);

  // two faces side by side: as one region (one ring), or each on its own
  Mesh s = strip();
  insetFaces(s, {0, 1}, 0.1, 0, false);
  EXPECT_EQ(2u + 6u, s.faces.size());
  Mesh t = strip();
  insetFaces(t, {0, 1}, 0.1, 0.2, true);
  EXPECT_EQ(2u + 8u, t.faces.size());
  EXPECT_NEAR(0.2, t.verts[size_t(t.faces[0].v[0])].p[2], 1e-9);   // with depth
}

TEST(Model3dTools, BevelsEdgesAndVertices)
{
  // one edge of the cube: a strip and the corners closed
  {
    Mesh m = toolCube();
    const Face& top = m.faces[size_t(faceWith(m, {{0, 1, 0}}))];
    const EdgeKey e = edgeKey(top.v[0], top.v[1]);
    ToolResult r = bevelEdges(m, {e}, 0.1, 1);
    EXPECT_EQ(7u, m.faces.size());
    EXPECT_EQ(10u, m.verts.size());
    EXPECT_EQ(1u, r.faces.size());
    EXPECT_TRUE(closedSurface(m));
  }
  {
    Mesh m = toolCube();
    const Face& top = m.faces[size_t(faceWith(m, {{0, 1, 0}}))];
    bevelEdges(m, {edgeKey(top.v[0], top.v[1])}, 0.1, 3);
    EXPECT_EQ(6u + 3u + 2u, m.faces.size());
    EXPECT_EQ(14u, m.verts.size());
    EXPECT_TRUE(closedSurface(m));
  }
  // every edge: a face for each edge and a triangle at each corner
  {
    Mesh m = toolCube();
    std::set<EdgeKey> all;
    for (const Face& f : m.faces)
      for (size_t k = 0; k < 4; ++k) all.insert(edgeKey(f.v[k], f.v[(k + 1) % 4]));
    bevelEdges(m, all, 0.1, 1);
    EXPECT_EQ(6u + 12u + 8u, m.faces.size());
    EXPECT_EQ(24u, m.verts.size());
    EXPECT_TRUE(closedSurface(m));
    for (const Vertex& v : m.verts)
      for (int k = 0; k < 3; ++k) EXPECT_LE(std::abs(v.p[k]), 0.5 + 1e-9);
  }
  // a corner cut off
  {
    Mesh m = toolCube();
    ToolResult r = bevelVerts(m, {0}, 0.2);
    EXPECT_EQ(7u, m.faces.size());
    EXPECT_EQ(10u, m.verts.size());
    EXPECT_EQ(1u, r.faces.size());
    EXPECT_TRUE(closedSurface(m));
  }
}

TEST(Model3dTools, KnifeCutsAlongTheLine)
{
  // straight across both quads: each one is cut in two, the middle edge too
  {
    Mesh m = strip();
    ToolResult r = knifeCut(m, {{{-20, -50}}, {{220, -50}}}, topView());
    EXPECT_EQ(4u, m.faces.size());
    EXPECT_EQ(9u, m.verts.size());
    EXPECT_EQ(3u, r.verts.size());
    for (int v : r.verts) EXPECT_NEAR(0.5, m.verts[size_t(v)].p[1], 1e-9);
    EXPECT_NEAR(2.0, meshArea(m), 1e-9);
  }
  // from the left side to a point inside and out through the bottom: a corner cut off
  {
    Mesh m = strip();
    ToolResult r = knifeCut(m, {{{-20, -50}}, {{50, -50}}, {{50, 20}}}, topView());
    EXPECT_EQ(3u, m.faces.size());
    EXPECT_EQ(3u, r.verts.size());
    EXPECT_NEAR(2.0, meshArea(m), 1e-9);
  }
  // only the faces the filter lets through
  {
    Mesh m = strip();
    knifeCut(m, {{{-20, -50}}, {{220, -50}}}, topView(), [](int fi) { return fi == 1; });
    EXPECT_EQ(3u, m.faces.size());
  }
}

TEST(Model3dTools, SlidesSmoothsShrinksAndRips)
{
  // edge slide: the middle edge of the strip toward each side
  {
    Mesh m = strip();
    const Mesh base = m;
    const std::vector<SlideRail> rails = edgeSlideRails(m, {1, 4});
    ASSERT_EQ(2u, rails.size());
    edgeSlide(m, base, rails, 0.5);
    const double x1 = m.verts[1].p[0];
    EXPECT_TRUE(std::abs(x1 - 0.5) < 1e-9 || std::abs(x1 - 1.5) < 1e-9) << x1;
    EXPECT_NEAR(x1, m.verts[4].p[0], 1e-9);   // both on the same side
    edgeSlide(m, base, rails, -0.5);
    EXPECT_NEAR(2 - x1, m.verts[1].p[0], 1e-9);
  }
  // smooth: a vertex pulled out of the cube goes back toward its neighbours
  {
    Mesh m = toolCube();
    m.verts[0].p = {{m.verts[0].p[0] * 3, m.verts[0].p[1] * 3, m.verts[0].p[2] * 3}};
    const double before = std::sqrt(dot(m.verts[0].p, m.verts[0].p));
    smoothVerts(m, {0}, 0.5, 2);
    EXPECT_LT(std::sqrt(dot(m.verts[0].p, m.verts[0].p)), before * 0.6);
  }
  // shrink / fatten: along the vertex normals
  {
    Mesh m = toolCube();
    const Mesh base = m;
    std::set<int> all;
    for (int i = 0; i < 8; ++i) all.insert(i);
    shrinkFatten(m, base, all, std::sqrt(3.0) / 2);
    for (const Vertex& v : m.verts)
      for (int k = 0; k < 3; ++k) EXPECT_NEAR(1.0, std::abs(v.p[k]), 1e-9);
  }
  // rip: the middle edge comes apart, the right quad gets the copies; fill joins them again
  for (bool fill : {false, true}) {
    Mesh m = strip();
    ToolResult r = ripVerts(m, {1, 4}, [](const Vec3& p) { return std::abs(p[0] - 1.5); }, fill);
    EXPECT_EQ(2u, r.verts.size());
    EXPECT_EQ(8u, m.verts.size());
    EXPECT_EQ(fill ? 3u : 2u, m.faces.size());
    for (int v : m.faces[1].v) EXPECT_TRUE(v != 1 && v != 4);
    for (int v : m.faces[0].v) EXPECT_TRUE(v != 6 && v != 7);
  }
  // a lone vertex: only the face nearest to the mouse gets the copy
  {
    Mesh m = strip();
    ripVerts(m, {1}, [](const Vec3& p) { return std::abs(p[0] - 0.5); }, false);
    EXPECT_EQ(7u, m.verts.size());
    EXPECT_NE(std::find(m.faces[1].v.begin(), m.faces[1].v.end(), 1), m.faces[1].v.end());
  }
}

TEST(Model3dTools, ExtrudeVariantsAndPolyBuild)
{
  {
    Mesh m = toolCube();
    std::vector<std::pair<int, Vec3>> dirs;
    ToolResult r = extrudeIndividual(m, {0, 1}, 8, 64, 64, dirs);
    EXPECT_EQ(6u + 8u, m.faces.size());
    EXPECT_EQ(8u, r.verts.size());
    EXPECT_EQ(8u, dirs.size());
  }
  {
    Mesh m = strip();
    ToolResult r = extrudeEdges(m, {edgeKey(2, 5)}, 8, 64, 64);
    EXPECT_EQ(3u, m.faces.size());
    EXPECT_EQ(2u, r.verts.size());
    for (int v : r.verts) m.verts[size_t(v)].p[0] += 1;
    EXPECT_NEAR(3.0, meshArea(m), 1e-9);
    std::map<std::pair<int, int>, int> he;   // the new face goes on the same way round
    for (const Face& f : m.faces)
      for (size_t k = 0; k < f.v.size(); ++k) ++he[{f.v[k], f.v[(k + 1) % f.v.size()]}];
    for (const auto& kv : he) EXPECT_EQ(1, kv.second);
  }
  {
    Mesh m = strip();
    ToolResult r = extrudeVerts(m, {5});
    EXPECT_EQ(1u, r.verts.size());
    EXPECT_EQ(1u, m.edges.size());
  }
  {
    Mesh m = strip();
    std::vector<EdgeKey> border;
    ASSERT_TRUE(borderEdges(m, border));
    EXPECT_EQ(6u, border.size());
    const int f = polyBuildFace(m, 2, 5, {{3, 0.5, 0}}, -1, 8, 64, 64);
    ASSERT_GE(f, 0);
    EXPECT_EQ(7u, m.verts.size());
    EXPECT_GT(faceNormal(m, m.faces[size_t(f)])[2], 0.99);   // facing the same way
    EXPECT_EQ(-1, polyBuildFace(m, 1, 4, {{0, 0, 0}}, -1, 8, 64, 64));   // not on the border
    EXPECT_GE(polyBuildFace(m, 5, 4, {{0, 0, 0}}, 6, 8, 64, 64), 0);    // to a vertex
  }
}

TEST(Model3dTools, TriangulatesConcaveFaces)
{
  // an L: the fan from the first corner would go outside
  Mesh m;
  for (const Vec3& p : std::vector<Vec3>{{{1, 1, 0}}, {{0, 1, 0}}, {{0, 0, 0}}, {{2, 0, 0}}, {{2, 0.5, 0}}, {{1, 0.5, 0}}}) {
    Vertex v;
    v.p = p;
    m.verts.push_back(v);
  }
  Face f;
  f.v = {0, 1, 2, 3, 4, 5};
  f.uv.assign(6, UV());
  m.faces.push_back(f);
  EXPECT_EQ(4u, triangulate(m, f).size());
  EXPECT_NEAR(1.5, meshArea(m), 1e-9);
}

// Blender Mirror: merge distance snaps near-plane pairs onto the plane; clipping
// stops a vertex dragged across the plane on it; bisect cuts, drops the far side
// and fills the opening
TEST(Model3dOps, MirrorMergeClipBisect)
{
  auto findVert = [](const Mesh& m, double x, double y, double z) {
    for (int i = 0; i < int(m.verts.size()); ++i) {
      const Vec3& p = m.verts[size_t(i)].p;
      if (std::fabs(p[0] - x) < 1e-9 && std::fabs(p[1] - y) < 1e-9 && std::fabs(p[2] - z) < 1e-9) return i;
    }
    return -1;
  };
  const std::vector<Reflection> xOnly{Reflection{MirrorPlane{0, 0}}};
  // merge: the moved vertex ends 0.05 from the plane, within the 0.1 merge distance
  {
    Mesh m;
    addPrimitive(m, Primitive::Cube, 1, 8);
    const int a = findVert(m, 0.5, 0.5, 0.5), b = findVert(m, -0.5, 0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    const Vec3 old = m.verts[size_t(a)].p;
    m.verts[size_t(a)].p[0] = 0.05;
    std::vector<MirrorPair> pr;
    std::vector<MirrorLock> lock;
    mirrorPairs(m, std::vector<MovedVert>{{a, old}}, xOnly, nullptr, pr, lock);
    applyMirror(m, pr, lock, 0.1, false);
    EXPECT_DOUBLE_EQ(0, m.verts[size_t(a)].p[0]);
    EXPECT_DOUBLE_EQ(0, m.verts[size_t(b)].p[0]);
  }
  // clipping: dragged across the plane, the vertex (and its mirror) stop on it
  {
    Mesh m;
    addPrimitive(m, Primitive::Cube, 1, 8);
    const int a = findVert(m, 0.5, 0.5, 0.5), b = findVert(m, -0.5, 0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    const Vec3 old = m.verts[size_t(a)].p;
    m.verts[size_t(a)].p[0] = -0.2;   // crossed the plane
    std::vector<MirrorPair> pr;
    std::vector<MirrorLock> lock;
    mirrorPairs(m, std::vector<MovedVert>{{a, old}}, xOnly, nullptr, pr, lock);
    applyMirror(m, pr, lock, 0, true);
    EXPECT_DOUBLE_EQ(0, m.verts[size_t(a)].p[0]);
    EXPECT_DOUBLE_EQ(0, m.verts[size_t(b)].p[0]);
    // without clipping it crosses freely
    m.verts[size_t(a)].p[0] = -0.2;
    applyMirror(m, pr, lock, 0, false);
    EXPECT_DOUBLE_EQ(-0.2, m.verts[size_t(a)].p[0]);
    EXPECT_DOUBLE_EQ(0.2, m.verts[size_t(b)].p[0]);
  }
  // bisect at x=0: four side faces cut, the -x face gone, the opening filled
  {
    Mesh m;
    addPrimitive(m, Primitive::Cube, 1, 8);
    EXPECT_EQ(6u, m.faces.size());
    EXPECT_EQ(4, bisectPlane(m, MirrorPlane{0, 0}));
    for (const Vertex& v : m.verts) EXPECT_GE(v.p[0], -1e-9);
    EXPECT_EQ(8u, m.verts.size());   // the +x corners + 4 on the plane (compacted)
    EXPECT_EQ(6u, m.faces.size());    // 4 halves + the +x face + the fill
    bool filled = false;
    for (const Face& f : m.faces) {
      bool onPlane = true;
      for (int vi : f.v)
        if (std::fabs(m.verts[size_t(vi)].p[0]) > 1e-9) onPlane = false;
      if (onPlane && f.v.size() >= 3) filled = true;
    }
    EXPECT_TRUE(filled);
    // closed half-cube: signed volume (divergence theorem over the triangles)
    double vol = 0;
    for (const Face& f : m.faces)
      for (size_t k = 1; k + 1 < f.v.size(); ++k) {
        const Vec3& a = m.verts[size_t(f.v[0])].p, &b = m.verts[size_t(f.v[k])].p, &c = m.verts[size_t(f.v[k + 1])].p;
        vol += (a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) +
                a[2] * (b[0] * c[1] - b[1] * c[0])) / 6;
      }
    EXPECT_NEAR(0.5, std::fabs(vol), 1e-9);
  }
}

// Collapse Verts (Blender's Collapse Edges and Faces core): a face's verts merge
// to its center in one pass; shared verts chain between groups
TEST(Model3dOps, Modifiers)
{
  // a quad on the plus side of x = 0: the Mirror adds its reflection, joined on the plane
  Mesh m;
  for (const auto& p : {Vec3{{0, 0, 0}}, Vec3{{1, 0, 0}}, Vec3{{1, 1, 0}}, Vec3{{0, 1, 0}}}) {
    Vertex v;
    v.p = p;
    m.verts.push_back(v);
  }
  m.verts[1].weights[1] = 1;
  Bone l, r;
  l.name = "Arm.L";
  r.name = "Arm.R";
  m.anim.bones = {l, r};
  Face f;
  f.v = {0, 1, 2, 3};
  f.uv.assign(4, UV());
  f.obj = 1;
  m.faces.push_back(f);
  m.modifiers[1].push_back(Modifier());
  std::vector<int> src;
  Mesh ev = evaluate(m, false, &src);
  ASSERT_EQ(2u, ev.faces.size());
  EXPECT_EQ(6u, ev.verts.size());
  EXPECT_EQ(std::vector<int>({0, 0}), src);
  EXPECT_NEAR(1, faceNormal(ev, ev.faces[1])[2], 1e-9);   // still facing +z
  EXPECT_EQ(1u, ev.verts[size_t(ev.faces[1].v[2])].weights.count(2));   // Arm.L -> Arm.R
  EXPECT_EQ(m.verts[2].p, ev.verts[2].p);   // the model's vertices keep their places

  // Bisect: the part on the minus side goes first
  for (Vertex& v : m.verts) v.p[0] -= 0.5;
  m.modifiers[1][0].bisect[0] = true;
  ev = evaluate(m, false);
  ASSERT_EQ(2u, ev.faces.size());
  for (int vi : ev.faces[0].v) EXPECT_LE(-1e-9, ev.verts[size_t(vi)].p[0]);

  // Clipping: a vertex on the plane stays on it, one does not go past it
  m.modifiers[1][0].clipping = true;
  m.verts[0].p = Vec3{{0, 0, 0}};
  m.verts[1].p = Vec3{{-0.3, 0, 0}};
  clipToMirror(m, {0, 1}, {Vec3{{0, 0, 0}}, Vec3{{0.2, 0, 0}}});
  EXPECT_DOUBLE_EQ(0, m.verts[0].p[0]);
  EXPECT_DOUBLE_EQ(0, m.verts[1].p[0]);

  // Subdivision: a cube becomes 24 quads, rounder, and Apply puts them in the model
  Mesh c;
  Primitive kind;
  ASSERT_TRUE(primitiveFromName("Cube", kind));
  addPrimitive(c, kind, 2);
  for (Face& g : c.faces) g.obj = 1;
  Modifier sd;
  sd.kind = kModSubdiv;
  c.modifiers[1].push_back(sd);
  ev = evaluate(c, false);
  EXPECT_EQ(24u, ev.faces.size());
  EXPECT_EQ(26u, ev.verts.size());
  for (int i = 0; i < 8; ++i) EXPECT_GT(std::abs(c.verts[size_t(i)].p[0]), std::abs(ev.verts[size_t(i)].p[0]));
  applyModifiers(c, 1, 0);
  EXPECT_EQ(24u, c.faces.size());
  EXPECT_TRUE(c.modifiers.empty());

  // the modifiers are kept in the file
  m.modifiers[1].push_back(sd);
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(m), back));
  ASSERT_EQ(2u, back.modifiers[1].size());
  EXPECT_TRUE(back.modifiers[1][0].bisect[0]);
  EXPECT_TRUE(back.modifiers[1][0].clipping);
  EXPECT_EQ(kModSubdiv, back.modifiers[1][1].kind);
}

TEST(Model3dOps, BooleanModifier)
{
  // a cube of side 2 and a cube of side 1 on its corner (1, 1, 1)
  Mesh m;
  Primitive kind;
  ASSERT_TRUE(primitiveFromName("Cube", kind));
  addPrimitive(m, kind, 2);
  for (Face& f : m.faces) f.obj = 1;
  const std::size_t nv = m.verts.size();
  for (int fi : addPrimitive(m, kind, 1)) m.faces[size_t(fi)].obj = 2;
  for (std::size_t i = nv; i < m.verts.size(); ++i)
    for (double& x : m.verts[i].p) x += 1;
  Modifier b;
  b.kind = kModBoolean;
  b.operand = 2;
  m.modifiers[1].push_back(b);
  auto bounds1 = [](const Mesh& r, Vec3& lo, Vec3& hi) {
    std::set<int> vs;
    for (const Face& f : r.faces)
      if (f.obj == 1) vs.insert(f.v.begin(), f.v.end());
    return bounds(r, lo, hi, &vs);
  };
  Vec3 lo, hi;
  // Difference: the corner is cut away, the cube keeps its size
  Mesh ev = evaluate(m, false);
  ASSERT_TRUE(bounds1(ev, lo, hi));
  EXPECT_NEAR(1, hi[0], 1e-9);
  EXPECT_NEAR(-1, lo[0], 1e-9);
  for (const Face& f : ev.faces)
    if (f.obj == 1)
      for (int vi : f.v) EXPECT_FALSE(ev.verts[size_t(vi)].p == (Vec3{{1, 1, 1}}));
  // Union: it reaches the small cube's far corner
  m.modifiers[1][0].op = kBoolUnion;
  ev = evaluate(m, false);
  ASSERT_TRUE(bounds1(ev, lo, hi));
  EXPECT_NEAR(1.5, hi[0], 1e-9);
  // Intersect: only the part in both
  m.modifiers[1][0].op = kBoolIntersect;
  ev = evaluate(m, false);
  ASSERT_TRUE(bounds1(ev, lo, hi));
  EXPECT_NEAR(0.5, lo[0], 1e-9);
  EXPECT_NEAR(1, hi[0], 1e-9);
  // kept in the file
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(m), back));
  EXPECT_EQ(kModBoolean, back.modifiers[1][0].kind);
  EXPECT_EQ(kBoolIntersect, back.modifiers[1][0].op);
  EXPECT_EQ(2, back.modifiers[1][0].operand);
}

TEST(Model3dOps, CollapseVertsGroups)
{
  Mesh m;
  addPrimitive(m, Primitive::Cube, 1, 8);
  // the top face (all verts at y=+0.5) collapses to its center
  std::set<int> top;
  for (int i = 0; i < int(m.verts.size()); ++i)
    if (m.verts[size_t(i)].p[1] > 0.49) top.insert(i);
  ASSERT_EQ(4u, top.size());
  collapseVerts(m, {{top, Vec3{{0, 0.5, 0}}}});
  EXPECT_EQ(5u, m.verts.size());   // 4 bottom + the center
  EXPECT_EQ(5u, m.faces.size());   // bottom + 4 sides (now triangles)
  bool center = false;
  for (const Vertex& v : m.verts)
    if (std::fabs(v.p[0]) < 1e-9 && std::fabs(v.p[1] - 0.5) < 1e-9 && std::fabs(v.p[2]) < 1e-9) center = true;
  EXPECT_TRUE(center);
  // two edge groups sharing a vertex chain into one merge
  Mesh e;
  addPrimitive(e, Primitive::Cube, 1, 8);
  auto find = [&](double x, double y, double z) {
    for (int i = 0; i < int(e.verts.size()); ++i) {
      const Vec3& p = e.verts[size_t(i)].p;
      if (std::fabs(p[0] - x) < 1e-9 && std::fabs(p[1] - y) < 1e-9 && std::fabs(p[2] - z) < 1e-9) return i;
    }
    return -1;
  };
  const int a = find(-0.5, -0.5, 0.5), b = find(0.5, -0.5, 0.5), c = find(0.5, 0.5, 0.5);
  ASSERT_GE(a, 0);
  ASSERT_GE(b, 0);
  ASSERT_GE(c, 0);
  collapseVerts(e, {{{a, b}, Vec3{{0, -0.5, 0.5}}}, {{b, c}, Vec3{{0.5, 0, 0.5}}}});
  // a+b merged first, then the shared vertex chains c into the same point
  EXPECT_EQ(6u, e.verts.size());
  int atMid = 0;
  for (const Vertex& v : e.verts)
    if (std::fabs(v.p[0] - 0.5) < 1e-9 && std::fabs(v.p[1]) < 1e-9 && std::fabs(v.p[2] - 0.5) < 1e-9) ++atMid;
  EXPECT_EQ(1, atMid);
}
