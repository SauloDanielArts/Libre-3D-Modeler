// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "tests/test.h"

#include "model3d/mesh.h"
#include "model3d/primitives.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace model3d;
using model3d::testdata::readTestFile;

namespace {

std::string fmt(double x) { return formatNumber(x); }

std::string fmt17(double x)
{
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.17g", x);
  return buf;
}

// the model of testdata/primitives.p3d
Mesh allPrimitives()
{
  Mesh m;
  struct P { Primitive kind; double size; int sides; Vec3 at; };
  const P list[] = {
    { Primitive::Cube, 1, 8, {{0, 0, 0}} },        { Primitive::Plane, 2, 8, {{1, 0, 0}} },
    { Primitive::Wall, 1.5, 8, {{0, 0, -2}} },     { Primitive::Pyramid, 1, 8, {{2, 0, 0}} },
    { Primitive::Cylinder, 1, 8, {{0.5, 0, 0}} },  { Primitive::Cone, 1, 6, {{-1, 0.5, 0}} },
    { Primitive::Prism, 1, 8, {{0, 2, 0}} },       { Primitive::Sphere, 1, 8, {{0, 1, 0}} },
    { Primitive::Sphere, 0.7, 12, {{3, 0, 1}} },   { Primitive::Cylinder, 0.5, 3, {{0, 0, 0}} },
  };
  for (const P& p : list)
    newObject(m, addPrimitive(m, p.kind, p.size, p.sides, p.at), primitiveName(p.kind));
  return m;
}

} // anonymous namespace

TEST(Model3dMesh, PrimitivesMatchTheLuaVersion)
{
  const Mesh m = allPrimitives();
  EXPECT_EQ(readTestFile("primitives.p3d"), serialize(m));
  EXPECT_EQ("Sphere.001", objName(m, 9));   // the second sphere gets a unique name
}

TEST(Model3dMesh, PrimitiveNames)
{
  Primitive p;
  ASSERT_TRUE(primitiveFromName("Cylinder", p));
  EXPECT_TRUE(p == Primitive::Cylinder);
  EXPECT_FALSE(primitiveFromName("Teapot", p));
}

TEST(Model3dMesh, GeometryMatchesTheLuaVersion)
{
  const Mesh m = allPrimitives();
  std::vector<std::string> lines;
  for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
    const Vec3 n = faceNormal(m, m.faces[fi]);
    const Vec3 c = faceCenter(m, m.faces[fi]);
    lines.push_back("n " + std::to_string(fi + 1) + " " + fmt(n[0]) + " " + fmt(n[1]) + " " + fmt(n[2]) +
                    " " + fmt(c[0]) + " " + fmt(c[1]) + " " + fmt(c[2]));
  }
  Vec3 lo, hi;
  ASSERT_TRUE(bounds(m, lo, hi));
  lines.push_back("b " + fmt(lo[0]) + " " + fmt(lo[1]) + " " + fmt(lo[2]) + " " + fmt(hi[0]) + " " +
                  fmt(hi[1]) + " " + fmt(hi[2]));
  struct R { Vec3 p, c, a; double ang; };
  const R rots[] = {
    { {{1, 0, 0}}, {{0, 0, 0}}, {{0, 1, 0}}, 0.5 },
    { {{1, 2, 3}}, {{0.5, 0.5, 0.5}}, {{0, 0, 1}}, -1.2 },
    { {{-2, 0.3, 4}}, {{1, 1, 1}}, {{0.6, 0, 0.8}}, 2.9 },
  };
  for (const R& r : rots) {
    const Vec3 q = rotatePoint(r.p, r.c, r.a, r.ang);
    lines.push_back("r " + fmt(q[0]) + " " + fmt(q[1]) + " " + fmt(q[2]));
  }
  for (double x : { 0.123456789, -0.000004, 2.5, -1e-6, 12345.678901 })
    lines.push_back("c " + fmt17(clean(x)) + " " + fmt17(snap(x, 0.25)));
  std::string text;
  for (const std::string& l : lines) text += l + "\n";
  EXPECT_EQ(readTestFile("geometry.txt"), text);
}

TEST(Model3dMesh, SeparateEdgesAndFlags)
{
  Mesh m;
  const std::vector<int> c = addPrimitive(m, Primitive::Cube, 2, 8);
  newObject(m, c, "Body");
  EXPECT_EQ(2, separate(m, { c[0], c[1] }, "Lid"));
  EXPECT_EQ(0, addEdge(m, 0, 2));    // a diagonal: a new loose edge
  EXPECT_EQ(-1, addEdge(m, 0, 1));   // the side of a face: not added
  setObjFlag(m, 1, kHidden, true);
  setObjFlag(m, 2, kNoRender, true);
  setObjFlag(m, 2, kNoSelect, true);
  EXPECT_TRUE(objFlag(m, 2, kNoSelect));
  EXPECT_FALSE(objFlag(m, 1, kNoSelect));
  EXPECT_EQ(readTestFile("ops_separate.p3d"), serialize(m));

  // remove two faces: the unused vertices go away
  Mesh m3;
  ASSERT_TRUE(deserialize(serialize(m), m3));
  removeFaces(m3, { 2, 3 });
  EXPECT_EQ(readTestFile("ops_remove.p3d"), serialize(m3));

  setObjFlag(m, 1, kHidden, false);
  EXPECT_TRUE(m.objFlags.find(1) == m.objFlags.end());
}

TEST(Model3dMesh, EnsureObjects)
{
  Mesh m;
  addPrimitive(m, Primitive::Cube, 1, 8);
  addPrimitive(m, Primitive::Pyramid, 1, 8, Vec3{{3, 0, 0}});
  EXPECT_TRUE(ensureObjects(m));
  EXPECT_FALSE(ensureObjects(m));
  EXPECT_EQ(readTestFile("ops_ensure.p3d"), serialize(m));
}

TEST(Model3dMesh, CleanFaces)
{
  Mesh m;
  newObject(m, addPrimitive(m, Primitive::Cube, 1, 8), "C");
  m.faces[0].v[1] = m.faces[0].v[0];                  // a collapsed edge: 3 corners left
  const std::vector<int> f2 = m.faces[1].v;
  m.faces[1].v = { f2[0], f2[1], f2[0], f2[2] };       // a repeated corner: the face goes
  cleanFaces(m);
  EXPECT_EQ(readTestFile("ops_clean.p3d"), serialize(m));
}

TEST(Model3dMesh, UniqueNames)
{
  Mesh m;
  newObject(m, addPrimitive(m, Primitive::Cube, 1), "Box");
  EXPECT_EQ("Box.001", uniqueName(m, "Box"));
  EXPECT_EQ("Box.001", uniqueName(m, "Box.004"));
  EXPECT_EQ("Other", uniqueName(m, "Other"));
}

// per-kind properties (the floating panel's): cylinder/cone depth and radii,
// sphere ring count, prism segments
TEST(Model3dMesh, PrimitiveParams)
{
  // cylinder: 6 vertices around, radius 1, depth 3
  {
    Mesh m;
    PrimitiveParams pr;
    pr.size = 2;
    pr.sides = 6;
    pr.depth = 3;
    const auto faces = addPrimitiveP(m, Primitive::Cylinder, pr);
    EXPECT_EQ(8u, faces.size());       // 6 sides + 2 caps
    EXPECT_EQ(12u, m.verts.size());
    Vec3 lo, hi;
    ASSERT_TRUE(bounds(m, lo, hi));
    EXPECT_NEAR(3, hi[1] - lo[1], 1e-9);                    // depth
    EXPECT_NEAR(2, hi[0] - lo[0], 0.5);                     // diameter (hexagon)
  }
  // cone with a top radius: a truncated cone keeps both rings
  {
    Mesh m;
    PrimitiveParams pr;
    pr.size = 2;
    pr.sides = 6;
    pr.radius2 = 0.5;
    const auto faces = addPrimitiveP(m, Primitive::Cone, pr);
    EXPECT_EQ(8u, faces.size());       // 6 sides + 2 caps
    EXPECT_EQ(12u, m.verts.size());
    int onTop = 0;
    for (const Vertex& v : m.verts)
      if (v.p[1] > 0.99) {
        ++onTop;
        EXPECT_NEAR(0.5, std::hypot(v.p[0], v.p[2]), 1e-4);   // coords are cleaned to 1e-5
      }
    EXPECT_EQ(6, onTop);
    // pointed cone (radius2 = -1): one apex
    Mesh p;
    pr.radius2 = -1;
    addPrimitiveP(p, Primitive::Cone, pr);
    EXPECT_EQ(7u, p.verts.size());
  }
  // sphere: explicit segments and ring count
  {
    Mesh m;
    PrimitiveParams pr;
    pr.size = 2;
    pr.sides = 5;
    pr.rings = 3;
    const auto faces = addPrimitiveP(m, Primitive::Sphere, pr);
    EXPECT_EQ(15u, faces.size());      // 5 top + 5 middle + 5 bottom
    EXPECT_EQ(12u, m.verts.size());    // 2 rows of 5 + 2 poles
  }
  // prism: segments honored by the params version (the classic call forces 3)
  {
    Mesh m;
    PrimitiveParams pr;
    pr.sides = 5;
    addPrimitiveP(m, Primitive::Prism, pr);
    EXPECT_EQ(10u, m.verts.size());    // 2 rings of 5
    Mesh t;
    addPrimitive(t, Primitive::Prism, 1, 8);
    EXPECT_EQ(6u, t.verts.size());     // classic call: triangular
  }
}
