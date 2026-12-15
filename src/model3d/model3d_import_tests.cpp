// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "tests/test.h"

#include "model3d/anim.h"
#include "model3d/export.h"
#include "model3d/import.h"
#include "model3d/primitives.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>

using namespace model3d;

namespace {

// two cubes: "Left" at x = -2 and "Right" at x = 2, UVs on a 64 x 64 texture
Mesh twoCubes()
{
  Mesh m;
  Primitive kind;
  primitiveFromName("Cube", kind);
  std::vector<int> a = addPrimitive(m, kind, 1, 8);
  autoUV(m, a, 8, 64, 64);
  const int left = newObject(m, a, "Left");
  std::set<int> va;
  for (int fi : a) va.insert(m.faces[size_t(fi)].v.begin(), m.faces[size_t(fi)].v.end());
  for (int v : va) m.verts[size_t(v)].p[0] -= 2;
  std::vector<int> b = addPrimitive(m, kind, 1, 8);
  autoUV(m, b, 8, 64, 64);
  newObject(m, b, "Right");
  std::set<int> vb;
  for (int fi : b) vb.insert(m.faces[size_t(fi)].v.begin(), m.faces[size_t(fi)].v.end());
  for (int v : vb) m.verts[size_t(v)].p[0] += 2;
  (void)left;
  return m;
}

double area(const Mesh& m)
{
  double s = 0;
  for (const Face& f : m.faces)
    for (size_t i = 1; i + 1 < f.v.size(); ++i) {
      const Vec3& a = m.verts[size_t(f.v[0])].p;
      const Vec3& b = m.verts[size_t(f.v[i])].p;
      const Vec3& c = m.verts[size_t(f.v[i + 1])].p;
      const Vec3 n = cross({{b[0] - a[0], b[1] - a[1], b[2] - a[2]}}, {{c[0] - a[0], c[1] - a[1], c[2] - a[2]}});
      s += std::sqrt(dot(n, n)) / 2;
    }
  return s;
}

// the model written to a format and read back
bool roundTrip(const Mesh& m, const std::string& ext, const ExportOptions& o, ImportedModel& back,
               std::string* text = nullptr)
{
  std::vector<ExportFile> files;
  std::string error;
  if (!exportModel(m, "model." + ext, o, files, error)) {
    ADD_FAILURE() << ext << ": " << error;
    return false;
  }
  if (text) *text = files[0].data;
  if (!importModelData(files[0].data, ext, "", back, error)) {
    ADD_FAILURE() << ext << ": " << error;
    return false;
  }
  return true;
}

} // namespace

TEST(Model3dImport, ReadsOBJWithObjectsAndUVs)
{
  const std::string obj =
    "# a quad and a triangle\n"
    "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 5 0 0\nv 6 0 0\nv 5 1 0\n"
    "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
    "o Quad\nf 1/1 2/2 3/3 4/4\n"
    "o Tri\nf -3/1 -2/2 -1/4\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(obj, "obj", "", im, error)) << error;
  EXPECT_EQ(2u, im.mesh.faces.size());
  EXPECT_EQ(7u, im.mesh.verts.size());
  EXPECT_EQ(4u, im.mesh.faces[0].v.size());
  EXPECT_TRUE(im.hasUV);
  // v goes down in the texture
  EXPECT_DOUBLE_EQ(1.0, im.mesh.faces[0].uv[0].v);
  EXPECT_DOUBLE_EQ(0.0, im.mesh.faces[0].uv[2].v);
  EXPECT_EQ("Quad", objName(im.mesh, im.mesh.faces[0].obj));
  EXPECT_EQ("Tri", objName(im.mesh, im.mesh.faces[1].obj));
  finishImport(im, 32, 16);
  EXPECT_DOUBLE_EQ(32.0, im.mesh.faces[0].uv[1].u);
  EXPECT_DOUBLE_EQ(16.0, im.mesh.faces[0].uv[0].v);
}

TEST(Model3dImport, JoinsVerticesAtTheSamePlace)
{
  // a cube written with one vertex per corner of each face (as glTF does)
  Mesh m = twoCubes();
  ImportedModel im;
  ExportOptions o;
  o.tw = o.th = 64;
  ASSERT_TRUE(roundTrip(m, "glb", o, im));
  EXPECT_EQ(m.verts.size(), im.mesh.verts.size());
}

TEST(Model3dImport, ReadsSTLAndPLY)
{
  const std::string stl =
    "solid t\nfacet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\nendsolid t\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(stl, "stl", "", im, error)) << error;
  ASSERT_EQ(1u, im.mesh.faces.size());
  // Z up becomes Y up: (0, 1, 0) goes to (0, 0, -1)
  EXPECT_NEAR(-1.0, im.mesh.verts[size_t(im.mesh.faces[0].v[2])].p[2], 1e-9);

  const std::string ply =
    "ply\nformat ascii 1.0\nelement vertex 4\nproperty float x\nproperty float y\nproperty float z\n"
    "property float s\nproperty float t\nelement face 1\nproperty list uchar int vertex_indices\nend_header\n"
    "0 0 0 0 0\n1 0 0 1 0\n1 1 0 1 1\n0 1 0 0 1\n4 0 1 2 3\n";
  ASSERT_TRUE(importModelData(ply, "ply", "", im, error)) << error;
  ASSERT_EQ(1u, im.mesh.faces.size());
  EXPECT_EQ(4u, im.mesh.faces[0].v.size());
  EXPECT_TRUE(im.hasUV);
}

TEST(Model3dImport, ReadsTextFBX)
{
  const std::string fbx =
    "; FBX 7.4.0 project file\n"
    "FBXHeaderExtension:  {\n\tFBXVersion: 7400\n}\n"
    "GlobalSettings:  {\n\tProperties70:  {\n\t\tP: \"UpAxis\", \"int\", \"Integer\", \"\",1\n"
    "\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",100\n\t}\n}\n"
    "Objects:  {\n"
    "\tGeometry: 100, \"Geometry::Plane\", \"Mesh\" {\n"
    "\t\tVertices: *12 {\n\t\t\ta: 0,0,0,1,0,0,\n1,0,1,0,0,1\n\t\t}\n"
    "\t\tPolygonVertexIndex: *4 {\n\t\t\ta: 0,1,2,-4\n\t\t}\n"
    "\t\tLayerElementUV: 0 {\n\t\t\tMappingInformationType: \"ByPolygonVertex\"\n"
    "\t\t\tReferenceInformationType: \"IndexToDirect\"\n"
    "\t\t\tUV: *8 {\n\t\t\t\ta: 0,0,1,0,1,1,0,1\n\t\t\t}\n"
    "\t\t\tUVIndex: *4 {\n\t\t\t\ta: 0,1,2,3\n\t\t\t}\n\t\t}\n\t}\n"
    "\tModel: 200, \"Model::Floor\", \"Mesh\" {\n\t\tProperties70:  {\n"
    "\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",0,2,0\n\t\t}\n\t}\n"
    "}\n"
    "Connections:  {\n\tC: \"OO\",200,0\n\tC: \"OO\",100,200\n}\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(fbx, "fbx", "", im, error)) << error;
  ASSERT_EQ(1u, im.mesh.faces.size());
  EXPECT_EQ(4u, im.mesh.faces[0].v.size());
  EXPECT_EQ("Floor", objName(im.mesh, im.mesh.faces[0].obj));
  EXPECT_NEAR(2.0, im.mesh.verts[0].p[1], 1e-9);   // the model's translation
  EXPECT_TRUE(im.hasUV);
}

TEST(Model3dImport, EveryFormatRoundTrips)
{
  const Mesh m = twoCubes();
  ExportOptions o;
  o.tw = o.th = 64;
  o.textureFile = "model.png";
  for (const char* ext : {"gltf", "glb", "fbx", "dae", "obj", "stl", "ply"}) {
    SCOPED_TRACE(ext);
    ImportedModel im;
    ASSERT_TRUE(roundTrip(m, ext, o, im));
    EXPECT_NEAR(area(m), area(im.mesh), 1e-4);
    Vec3 lo0, hi0, lo1, hi1;
    bounds(m, lo0, hi0);
    bounds(im.mesh, lo1, hi1);
    for (int k = 0; k < 3; ++k) {
      EXPECT_NEAR(lo0[k], lo1[k], 1e-5);
      EXPECT_NEAR(hi0[k], hi1[k], 1e-5);
    }
    if (std::string(ext) != "stl") {
      EXPECT_TRUE(im.hasUV);
      // the same texture coordinates, in pixels
      finishImport(im, 64, 64);
      auto uvSet = [](const Mesh& mm) {
        std::set<std::pair<long, long>> out;
        for (const Face& f : mm.faces)
          for (const UV& t : f.uv) out.insert({std::lround(t.u * 100), std::lround(t.v * 100)});
        return out;
      };
      EXPECT_EQ(uvSet(m), uvSet(im.mesh));
    }
    // the objects keep their names (STL and PLY have none)
    if (std::string(ext) != "stl" && std::string(ext) != "ply") {
      std::set<std::string> names;
      for (const auto& kv : im.mesh.objNames) names.insert(kv.second);
      EXPECT_TRUE(names.count("Left") && names.count("Right"));
    }
  }
}

TEST(Model3dExport, OnlyTheSelectedObjects)
{
  const Mesh m = twoCubes();
  int right = 0;
  for (const auto& kv : m.objNames)
    if (kv.second == "Right") right = kv.first;
  ExportOptions o;
  o.objects = {right};
  for (const char* ext : {"glb", "fbx", "obj"}) {
    SCOPED_TRACE(ext);
    ImportedModel im;
    ASSERT_TRUE(roundTrip(m, ext, o, im));
    Vec3 lo, hi;
    bounds(im.mesh, lo, hi);
    EXPECT_GT(lo[0], 0);   // only the cube at x = 2
    EXPECT_EQ(1u, im.mesh.objNames.size());
  }
}

TEST(Model3dExport, AnimationsAndMaterialsAreOptional)
{
  Mesh m = twoCubes();
  const int b = addBone(m, {{-2, 0, 0}}, {{-2, 1, 0}}, 0, "Arm");
  for (Vertex& v : m.verts)
    if (v.p[0] < 0) setWeight(v, b, 1);
  Pose9 p = kRestPose;
  setKey(m.anim.bones[0].keys, 1, p, kLinear);
  p[4] = 90;   // a turn around Y
  setKey(m.anim.bones[0].keys, 10, p, kLinear);
  ExportOptions o;
  o.texturePNG = {0x89, 'P', 'N', 'G', 1, 2, 3, 4};
  o.textureFile = "model.png";
  std::vector<ExportFile> files;
  std::string error;

  ASSERT_TRUE(exportModel(m, "a.gltf", o, files, error)) << error;
  const std::string full = files[0].data;
  for (const char* key : {"\"animations\"", "\"skins\"", "\"JOINTS_0\"", "\"images\"", "\"Arm\""})
    EXPECT_NE(std::string::npos, full.find(key)) << key;

  ExportOptions still = o;
  still.animation = false;
  still.materials = false;
  ASSERT_TRUE(exportModel(m, "a.gltf", still, files, error)) << error;
  for (const char* key : {"\"animations\"", "\"skins\"", "\"JOINTS_0\"", "\"images\""})
    EXPECT_EQ(std::string::npos, files[0].data.find(key)) << key;

  ASSERT_TRUE(exportModel(m, "a.fbx", o, files, error)) << error;
  for (const char* key : {"AnimationStack", "AnimationCurve", "Cluster", "LimbNode", "Texture", "Content"})
    EXPECT_NE(std::string::npos, files[0].data.find(key)) << key;
  ASSERT_TRUE(exportModel(m, "a.fbx", still, files, error)) << error;
  for (const char* key : {"AnimationStack", "Cluster", "LimbNode", "Material"})
    EXPECT_EQ(std::string::npos, files[0].data.find(key)) << key;

  // the FBX with the animation still reads back
  ImportedModel im;
  ASSERT_TRUE(exportModel(m, "a.fbx", o, files, error)) << error;
  ASSERT_TRUE(importModelData(files[0].data, "fbx", "", im, error)) << error;
  EXPECT_NEAR(area(m), area(im.mesh), 1e-4);

  // OBJ: the .mtl and the texture image only with the material
  ASSERT_TRUE(exportModel(m, "dir/a.obj", o, files, error)) << error;
  ASSERT_EQ(3u, files.size());
  EXPECT_EQ("dir/a.mtl", files[1].path);
  EXPECT_NE(std::string::npos, files[1].data.find("model.png"));
  EXPECT_EQ("dir/model.png", files[2].path);   // the referenced texture is written too
  // DAE: the texture image is written next to the model as well
  ASSERT_TRUE(exportModel(m, "dir/a.dae", o, files, error)) << error;
  bool daeTex = false;
  for (const ExportFile& f : files)
    if (f.path == "dir/model.png") daeTex = true;
  EXPECT_TRUE(daeTex);
  ASSERT_TRUE(exportModel(m, "dir/a.obj", still, files, error)) << error;
  EXPECT_EQ(1u, files.size());
}

TEST(Model3dImport, BadFilesSayWhy)
{
  ImportedModel im;
  std::string error;
  EXPECT_FALSE(importModelData("not a model", "gltf", "", im, error));
  EXPECT_FALSE(error.empty());
  EXPECT_FALSE(importModelData("Kaydara FBX Binary  \0\x1a\0", "fbx", "", im, error));
  EXPECT_FALSE(importModelData("<x/>", "dae", "", im, error));
  EXPECT_FALSE(importModelData("v 0 0 0\n", "obj", "", im, error));
  EXPECT_FALSE(importModelData("x", "abc", "", im, error));
  EXPECT_TRUE(canImport("A/B.GLB"));
  EXPECT_FALSE(canImport("a.png"));
  EXPECT_TRUE(canExport("x.fbx"));
}

TEST(Model3dExport, TheArmatureAloneOrTheMeshesAlone)
{
  Mesh m = twoCubes();
  const int b = addBone(m, {{-2, 0, 0}}, {{-2, 1, 0}}, 0, "Arm");
  for (Vertex& v : m.verts)
    if (v.p[0] < 0) setWeight(v, b, 1);
  Pose9 p = kRestPose;
  setKey(m.anim.bones[0].keys, 1, p, kLinear);
  p[4] = 90;
  setKey(m.anim.bones[0].keys, 10, p, kLinear);
  ExportOptions o;
  o.materials = false;
  std::vector<ExportFile> files;
  std::string error;

  // no object selected: the armature alone, in the formats that keep bones
  ExportOptions alone = o;
  alone.noObjects = true;
  for (const char* ext : {"gltf", "glb", "fbx"}) {
    SCOPED_TRACE(ext);
    ASSERT_TRUE(exportModel(m, std::string("a.") + ext, alone, files, error)) << error;
    ImportedModel im;
    ASSERT_TRUE(importModelData(files[0].data, ext, "", im, error)) << error;
    EXPECT_TRUE(im.mesh.faces.empty());
    EXPECT_FALSE(im.mesh.anim.bones.empty());
  }
  EXPECT_FALSE(exportModel(m, "a.obj", alone, files, error));
  EXPECT_NE(std::string::npos, error.find("armature"));

  // the meshes alone: no bones, skinning or bone keys
  ExportOptions meshes = o;
  meshes.armature = false;
  ASSERT_TRUE(exportModel(m, "a.gltf", meshes, files, error)) << error;
  for (const char* key : {"\"skins\"", "\"JOINTS_0\"", "\"Arm\""})
    EXPECT_EQ(std::string::npos, files[0].data.find(key)) << key;
  ASSERT_TRUE(exportModel(m, "a.fbx", meshes, files, error)) << error;
  for (const char* key : {"Cluster", "LimbNode"})
    EXPECT_EQ(std::string::npos, files[0].data.find(key)) << key;
}

// damaged or hostile files end with an error, quickly, and never read outside the file
TEST(Model3dImport, DamagedFilesAreRefusedSafely)
{
  ImportedModel im;
  std::string error;
  const std::string plyHead =
    "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
    "element face 1\nproperty list uchar int vertex_indices\nend_header\n0 0 0\n1 0 0\n0 1 0\n";
  // an index out of the int range, a list longer than the file
  EXPECT_FALSE(importModelData(plyHead + "3 0 1 99999999999\n", "ply", "", im, error));
  EXPECT_FALSE(importModelData(plyHead + "1e12 0 1 2\n", "ply", "", im, error));
  // an element with no properties and a giant count: nothing to read, no long loop
  EXPECT_FALSE(importModelData("ply\nformat ascii 1.0\nelement junk 4000000000\nend_header\n", "ply", "", im, error));

  // glTF: a negative offset and a giant count do not read outside the buffer
  const std::string buf = "data:application/octet-stream;base64,AAAAAAAAAAAAAAAA";   // 12 zero bytes
  auto gltf = [&](const std::string& accessor) {
    return "{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":12,\"uri\":\"" + buf + "\"}],"
           "\"bufferViews\":[{\"buffer\":0,\"byteLength\":12}],\"accessors\":[" + accessor + "],"
           "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":[{\"mesh\":0}]}";
  };
  EXPECT_FALSE(importModelData(gltf("{\"bufferView\":0,\"byteOffset\":-8,\"componentType\":5126,\"count\":1,\"type\":\"VEC3\"}"),
                               "gltf", "", im, error));
  EXPECT_FALSE(importModelData(gltf("{\"bufferView\":0,\"componentType\":5126,\"count\":2000000000,\"type\":\"VEC3\"}"),
                               "gltf", "", im, error));
  // a count that is not a whole number counts as none: no faces
  ImportedModel empty;
  if (importModelData(gltf("{\"bufferView\":0,\"componentType\":5126,\"count\":1e300,\"type\":\"VEC3\"}"),
                      "gltf", "", empty, error)) {
    EXPECT_TRUE(empty.mesh.faces.empty());
  }

  // glTF: each node lists the next one twice (2^60 paths): every node is read once
  std::string nodes;
  for (int i = 0; i < 60; ++i)
    nodes += std::string(i ? "," : "") + "{\"children\":[" + std::to_string(i + 1) + "," + std::to_string(i + 1) + "]}";
  nodes += ",{}";
  importModelData("{\"asset\":{\"version\":\"2.0\"},\"scenes\":[{\"nodes\":[0]}],\"nodes\":[" + nodes + "]}",
                  "gltf", "", im, error);   // ends (with or without a skeleton)

  // binary FBX: a node whose end points back into the file would be read forever
  std::string fbx("Kaydara FBX Binary  \0\x1a\0", 23);
  const unsigned char ver[4] = {0xE8, 0x1C, 0, 0};   // 7400
  fbx.append(reinterpret_cast<const char*>(ver), 4);
  const unsigned char node[13] = {10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  fbx.append(reinterpret_cast<const char*>(node), 13);
  fbx += "A";
  EXPECT_FALSE(importModelData(fbx, "fbx", "", im, error));
  EXPECT_FALSE(error.empty());
}

TEST(Model3dExport, WritesAPNG)
{
  const std::vector<uint32_t> px = {0xff0000ffu, 0xff00ff00u, 0xffff0000u, 0x00000000u};
  const std::vector<unsigned char> png = encodePNG(px, 2, 2);
  ASSERT_GT(png.size(), 40u);
  EXPECT_EQ(0x89, png[0]);
  EXPECT_EQ('P', png[1]);
  EXPECT_EQ('I', png[12]);   // IHDR first
  EXPECT_EQ(2, png[19]);     // width
  EXPECT_TRUE(encodePNG(px, 3, 3).empty());
}

TEST(Model3dImport, ASkeletonWithoutAMesh)
{
  // two joints: Hips at y = 1, Spine at y = 1.5 (cm: unit 1), the spine turned 90 degrees at 1 s
  const std::string fbx =
    "GlobalSettings:  {\n\tProperties70:  {\n\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",100\n"
    "\t\tP: \"TimeMode\", \"enum\", \"\", \"\",11\n\t}\n}\n"
    "Objects:  {\n"
    "\tModel: 1, \"Model::Hips\", \"LimbNode\" {\n\t\tProperties70:  {\n"
    "\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",0,1,0\n\t\t}\n\t}\n"
    "\tModel: 2, \"Model::Spine\", \"LimbNode\" {\n\t\tProperties70:  {\n"
    "\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",0,0.5,0\n\t\t}\n\t}\n"
    "\tModel: 3, \"Model::Spine_end\", \"LimbNode\" {\n\t\tProperties70:  {\n"
    "\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",0,0.25,0\n\t\t}\n\t}\n"
    "\tAnimationStack: 10, \"AnimStack::Armature|Bend\", \"\" {\n\t}\n"
    "\tAnimationLayer: 11, \"AnimLayer::Base\", \"\" {\n\t}\n"
    "\tAnimationCurveNode: 12, \"AnimCurveNode::R\", \"\" {\n\t}\n"
    "\tAnimationCurve: 13, \"AnimCurve::\", \"\" {\n"
    "\t\tKeyTime: *2 {\n\t\t\ta: 0,46186158000\n\t\t}\n"
    "\t\tKeyValueFloat: *2 {\n\t\t\ta: 0,90\n\t\t}\n\t}\n"
    "}\n"
    "Connections:  {\n\tC: \"OO\",1,0\n\tC: \"OO\",2,1\n\tC: \"OO\",3,2\n"
    "\tC: \"OO\",11,10\n\tC: \"OO\",12,11\n\tC: \"OP\",12,2, \"Lcl Rotation\"\n\tC: \"OP\",13,12, \"d|Z\"\n}\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(fbx, "fbx", "", im, error)) << error;
  const std::vector<Bone>& bones = im.mesh.anim.bones;
  ASSERT_EQ(2u, bones.size());   // the "_end" joint only says where Spine ends
  EXPECT_EQ("Hips", bones[0].name);
  EXPECT_EQ("Spine", bones[1].name);
  EXPECT_EQ(1, bones[1].parent);
  EXPECT_TRUE(bones[1].connect);
  EXPECT_NEAR(1.0, bones[0].head[1], 1e-6);
  EXPECT_NEAR(1.5, bones[0].tail[1], 1e-6);
  EXPECT_NEAR(1.75, bones[1].tail[1], 1e-6);
  // the action: 24 fps, one second
  ASSERT_EQ(1u, im.mesh.anim.actions.size());
  EXPECT_EQ("Bend", im.mesh.anim.actions[0].name);
  EXPECT_EQ(25, im.mesh.anim.actions[0].len);
  EXPECT_DOUBLE_EQ(24.0, im.fps);
  EXPECT_TRUE(bones[0].keys.empty());   // Hips does not move
  ASSERT_FALSE(bones[1].keys.empty());
  // at the end the spine points along -X (90 degrees around Z)
  const std::vector<Mat34> W = boneMats(im.mesh, 25);
  const Vec3 tip = matApply(W[1], bones[1].tail);
  EXPECT_NEAR(-0.25, tip[0], 1e-4);
  EXPECT_NEAR(1.5, tip[1], 1e-4);
  // halfway, 45 degrees
  const Vec3 mid = matApply(boneMats(im.mesh, 13)[1], bones[1].tail);
  EXPECT_NEAR(-0.25 * std::sqrt(0.5), mid[0], 1e-3);
}

TEST(Model3dImport, BonesAndActionsRoundTrip)
{
  // the left cube follows a two-bone arm; the arm bends and moves, in two actions
  Mesh m = twoCubes();
  const int upper = addBone(m, {{-2, -0.5, 0}}, {{-2, 0, 0}}, 0, "Upper");
  const int lower = addBone(m, {{-2, 0, 0}}, {{-2, 0.5, 0}}, upper, "Lower");
  m.anim.bones[size_t(lower - 1)].connect = true;
  for (Vertex& v : m.verts)
    if (v.p[0] < 0) {
      if (v.p[1] > 0) {
        setWeight(v, lower, 0.75);
        setWeight(v, upper, 0.25);
      }
      else
        setWeight(v, upper, 1);
    }
  Pose9 p = kRestPose;
  setKey(m.anim.bones[size_t(upper - 1)].keys, 1, p, kLinear);
  setKey(m.anim.bones[size_t(lower - 1)].keys, 1, p, kLinear);
  p[3] = 30;   // rotation X
  p[0] = 0.5;  // and a move
  setKey(m.anim.bones[size_t(upper - 1)].keys, 10, p, kLinear);
  Pose9 q = kRestPose;
  q[5] = -45;  // rotation Z (up)
  q[7] = 1.5;  // scale
  setKey(m.anim.bones[size_t(lower - 1)].keys, 10, q, kLinear);
  stashAction(m);
  newAction(m, "Wave", false, 6);
  Pose9 w = kRestPose;
  setKey(m.anim.bones[size_t(lower - 1)].keys, 1, w, kLinear);
  w[4] = 60;
  setKey(m.anim.bones[size_t(lower - 1)].keys, 6, w, kLinear);
  stashAction(m);
  setAction(m, 1);

  auto posed = [](Mesh mm, int action, int f) {
    setAction(mm, action);
    std::vector<std::array<long, 3>> pts;
    for (const Vertex& v : poseMesh(mm, f).verts)
      pts.push_back({std::lround(v.p[0] * 1000), std::lround(v.p[1] * 1000), std::lround(v.p[2] * 1000)});
    std::sort(pts.begin(), pts.end());
    return pts;
  };
  ExportOptions o;
  for (const char* ext : {"gltf", "glb", "fbx"}) {
    SCOPED_TRACE(ext);
    ImportedModel im;
    ASSERT_TRUE(roundTrip(m, ext, o, im));
    ASSERT_EQ(2u, im.mesh.anim.bones.size());
    EXPECT_EQ("Upper", im.mesh.anim.bones[0].name);
    EXPECT_EQ(1, im.mesh.anim.bones[1].parent);
    EXPECT_TRUE(im.mesh.anim.bones[1].connect);
    if (std::string(ext) == "fbx") {   // the length of the last bone is in the file
      EXPECT_NEAR(0.5, im.mesh.anim.bones[1].tail[1], 1e-6);
    }
    ASSERT_EQ(2u, im.mesh.anim.actions.size());
    EXPECT_EQ("Wave", im.mesh.anim.actions[1].name);
    EXPECT_NEAR(12.0, im.fps, 1e-9);
    int weighted = 0;
    for (const Vertex& v : im.mesh.verts) weighted += v.weights.empty() ? 0 : 1;
    EXPECT_EQ(8, weighted);
    for (int f : {1, 4, 7, 10})
      EXPECT_EQ(posed(m, 1, f), posed(im.mesh, 1, f)) << "action 1, frame " << f;
    for (int f : {1, 3, 6})
      EXPECT_EQ(posed(m, 2, f), posed(im.mesh, 2, f)) << "action 2, frame " << f;
  }
}

// glTF materials: colors, alpha, sides, unlit, emission, the texture (embedded, read once) and
// its sampler; each primitive's faces get their material
TEST(Model3dImport, GLTFMaterialsAndTextures)
{
  const std::string gltf = R"({"asset":{"version":"2.0"},
    "buffers":[{"byteLength":72,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAAAAAAAAAAAAIA/AACAPwAAAAAAAIA/AAAAAAAAgD8AAIA/"}],
    "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36}],
    "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
                 {"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"}],
    "images":[{"name":"Skin","uri":"data:image/png;base64,iVBORw0KGgoAAAAAAAAA"}],
    "samplers":[{"magFilter":9729,"wrapS":33071}],
    "textures":[{"source":0,"sampler":0}],
    "materials":[{"name":"Red","pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1],"metallicFactor":0,"roughnessFactor":0.25},
                  "alphaMode":"MASK","alphaCutoff":0.3,"doubleSided":true,"extensions":{"KHR_materials_unlit":{}}},
                 {"name":"Glow","pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"emissiveFactor":[0,1,0],
                  "emissiveTexture":{"index":0}}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0},{"attributes":{"POSITION":1},"material":1}]}],
    "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(gltf, "gltf", "", im, error)) << error;
  ASSERT_EQ(2u, im.mesh.materials.size());
  ASSERT_EQ(2u, im.mesh.faces.size());
  EXPECT_EQ(1, im.mesh.faces[0].mat);
  EXPECT_EQ(2, im.mesh.faces[1].mat);
  const Material& red = im.mesh.materials[0];
  EXPECT_EQ("Red", red.name);
  EXPECT_EQ(0.0, red.color[1]);
  EXPECT_EQ(kAlphaClip, red.alphaMode);
  EXPECT_NEAR(0.3, red.alphaCutoff, 1e-9);
  EXPECT_FALSE(red.backfaceCulling);
  EXPECT_TRUE(red.unlit);
  EXPECT_NEAR(0.25, red.roughness, 1e-9);
  const Material& glow = im.mesh.materials[1];
  EXPECT_TRUE(glow.backfaceCulling);   // one-sided in the file
  EXPECT_EQ(1.0, glow.emission[1]);
  EXPECT_TRUE(glow.linear);
  EXPECT_EQ(kWrapClamp, glow.wrap);
  // the image is read once, for both maps
  ASSERT_EQ(1u, im.images.size());
  EXPECT_EQ("Skin", im.images[0].name);
  EXPECT_EQ("png", im.images[0].ext);
  EXPECT_EQ(-1, im.maps[0].base);
  EXPECT_EQ(0, im.maps[1].base);
  EXPECT_EQ(0, im.maps[1].emission);
}

// OBJ + MTL: the materials used, their maps (files next to the model) and settings
TEST(Model3dImport, OBJMaterialsFromMTL)
{
  const std::string dir = ::testing::TempDir();
  const std::string png = dir + "/l3d-test-wood.png", mtl = dir + "/l3d-test.mtl";
  std::ofstream(png, std::ios::binary) << "\x89PNG fake";
  std::ofstream(mtl) << "newmtl Wood\nKd 0.5 0.4 0.3\nmap_Kd l3d-test-wood.png\n"
                        "newmtl Paint\nKd 0 0 1\nd 0.5\nKe 1 1 0\nPr 0.2\nPm 0.7\nmap_Bump -bm 0.5 missing-normal.png\n";
  const std::string obj = "mtllib l3d-test.mtl\nv 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\n"
                          "usemtl Wood\nf 1 2 3\nusemtl Paint\nf 2 4 3\nusemtl Wood\nf 1 3 4\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(obj, "obj", dir, im, error)) << error;
  std::remove(png.c_str());
  std::remove(mtl.c_str());
  ASSERT_EQ(2u, im.mesh.materials.size());
  ASSERT_EQ(3u, im.mesh.faces.size());
  EXPECT_EQ(1, im.mesh.faces[0].mat);
  EXPECT_EQ(2, im.mesh.faces[1].mat);
  EXPECT_EQ(1, im.mesh.faces[2].mat);
  const Material& wood = im.mesh.materials[0];
  EXPECT_EQ("Wood", wood.name);
  EXPECT_EQ(1.0, wood.color[0]);   // the texture gives the color
  EXPECT_EQ(kAlphaClip, wood.alphaMode);
  const Material& paint = im.mesh.materials[1];
  EXPECT_EQ(kAlphaBlend, paint.alphaMode);
  EXPECT_NEAR(0.5, paint.color[3], 1e-9);
  EXPECT_EQ(1.0, paint.emission[1]);
  EXPECT_NEAR(0.2, paint.roughness, 1e-9);
  EXPECT_NEAR(0.7, paint.metallic, 1e-9);
  EXPECT_NEAR(0.5, paint.normalScale, 1e-9);
  ASSERT_EQ(1u, im.images.size());
  EXPECT_EQ("l3d-test-wood", im.images[0].name);
  EXPECT_EQ(0, im.maps[0].base);
  EXPECT_EQ(-1, im.maps[1].normal);   // not found: a note says so
  EXPECT_TRUE(std::any_of(im.notes.begin(), im.notes.end(),
                          [](const std::string& n) { return n.find("missing-normal.png") != std::string::npos; }));
}

// the UVs of a face go to the pixels of its material's texture (texW x texH), not the sprite's
TEST(Model3dImport, UVsFollowTheMaterialTextureSize)
{
  const std::string obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nf 1/1 2/2 3/3\nf 1/1 3/3 2/2\n";
  ImportedModel im;
  std::string error;
  ASSERT_TRUE(importModelData(obj, "obj", "", im, error)) << error;
  ASSERT_EQ(2u, im.mesh.faces.size());
  Material mt;
  mt.texW = 32;
  mt.texH = 16;
  im.mesh.materials.push_back(mt);
  im.mesh.faces[0].mat = 1;
  finishImport(im, 64, 64);
  EXPECT_EQ(32.0, im.mesh.faces[0].uv[1].u);
  EXPECT_EQ(16.0, im.mesh.faces[0].uv[0].v);
  EXPECT_EQ(64.0, im.mesh.faces[1].uv[2].u);
}

// the materials go out and come back in every format that has them: names, colors, opacity,
// emission, which faces use them and the texture (a file next to the model or embedded)
TEST(Model3dExport, MaterialsRoundTrip)
{
  Mesh m = twoCubes();
  Material a;
  a.name = "LeftMat";
  a.texture = "Wood";
  a.texW = a.texH = 32;
  Material b;
  b.name = "Blue";
  b.color = {{0, 0, 1, 0.5}};
  b.alphaMode = kAlphaBlend;
  b.emission = {{0, 0.5, 0}};
  m.materials = {a, b};
  int left = 0;
  for (const auto& kv : m.objNames)
    if (kv.second == "Left") left = kv.first;
  for (Face& f : m.faces) f.mat = f.obj == left ? 1 : 2;
  ExportOptions o;
  o.tw = o.th = 64;
  ExportImage img;
  img.file = "model_Wood.png";
  img.png = encodePNG(std::vector<uint32_t>(4, 0xff00ff00u), 2, 2);
  o.images = {img};
  ExportMaps maps;
  maps.base = 0;
  o.maps = {maps, ExportMaps()};
  const std::string dir = ::testing::TempDir();
  for (const char* ext : {"gltf", "glb", "fbx", "dae", "obj"}) {
    SCOPED_TRACE(ext);
    std::vector<ExportFile> files;
    std::string error;
    ASSERT_TRUE(exportModel(m, dir + "/l3d-mat." + std::string(ext), o, files, error)) << error;
    for (const ExportFile& f : files) std::ofstream(f.path, std::ios::binary) << f.data;
    const std::string png = dir + "/" + img.file;
    std::ofstream(png, std::ios::binary).write(reinterpret_cast<const char*>(img.png.data()), std::streamsize(img.png.size()));
    ImportedModel im;
    const bool ok = importModelFile(files[0].path, im, error);
    for (const ExportFile& f : files) std::remove(f.path.c_str());
    std::remove(png.c_str());
    ASSERT_TRUE(ok) << error;
    ASSERT_EQ(2u, im.mesh.materials.size());
    int leftMat = 0, blueMat = 0;
    for (size_t i = 0; i < im.mesh.materials.size(); ++i) {
      if (im.mesh.materials[i].name == "LeftMat") leftMat = int(i) + 1;
      if (im.mesh.materials[i].name == "Blue") blueMat = int(i) + 1;
    }
    ASSERT_TRUE(leftMat && blueMat);
    const Material& blue = im.mesh.materials[size_t(blueMat - 1)];
    EXPECT_NEAR(1.0, blue.color[2], 1e-6);
    EXPECT_NEAR(0.0, blue.color[0], 1e-6);
    EXPECT_NEAR(0.5, blue.color[3], 1e-6);
    EXPECT_EQ(kAlphaBlend, blue.alphaMode);
    EXPECT_NEAR(0.5, blue.emission[1], 1e-6);
    EXPECT_GE(im.maps[size_t(leftMat - 1)].base, 0);
    EXPECT_EQ(-1, im.maps[size_t(blueMat - 1)].base);
    for (const Face& f : im.mesh.faces) {
      const std::string obj = objName(im.mesh, f.obj);
      EXPECT_EQ(obj.find("Left") != std::string::npos ? leftMat : blueMat, f.mat) << obj;
    }
  }
}
