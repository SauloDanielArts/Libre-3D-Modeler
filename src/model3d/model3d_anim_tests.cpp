// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The animation module against the Lua version: the Lua build wrote
// testdata/anim.p3d (a model with hierarchy, keys, bones, IK, weights,
// expressions, visibility and tracks), anim_pose.txt (the pose at some
// frames) and anim_math.txt (channels, Euler angles, Auto IK).

#include "tests/test.h"

#include "model3d/anim.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

using namespace model3d;
using model3d::testdata::readTestFile;

namespace {

std::vector<std::vector<std::string>> linesOf(const std::string& text)
{
  std::vector<std::vector<std::string>> out;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::vector<std::string> t;
    std::string w;
    while (ls >> w) t.push_back(w);
    if (!t.empty()) out.push_back(t);
  }
  return out;
}

double d(const std::string& s) { return std::strtod(s.c_str(), nullptr); }

} // namespace

TEST(Model3dAnim, ReadsAndWritesTheLuaFormat)
{
  const std::string text = readTestFile("anim.p3d");
  Mesh m;
  ASSERT_TRUE(deserialize(text, m));
  EXPECT_EQ(text, serialize(m));
  ASSERT_EQ(8u, m.anim.bones.size());
  EXPECT_EQ("Foot", m.anim.bones[2].name);
  EXPECT_TRUE(m.anim.bones[2].hasIK);
  EXPECT_EQ(5, m.anim.bones[2].ik.pole);
  EXPECT_EQ(1, m.anim.bones[6].ik.plane);
  EXPECT_TRUE(m.anim.bones[5].lim[0].lock);
  ASSERT_EQ(3u, m.anim.actions.size());
  EXPECT_EQ("Run", m.anim.actions[1].name);
  EXPECT_TRUE(m.anim.actions[1].fake);
  EXPECT_EQ(1, m.anim.act);
  ASSERT_EQ(1u, m.anim.slots.size());
  EXPECT_EQ(3u, m.anim.slots[0].cells.size());
  EXPECT_EQ(1, m.faces[0].slot);
  EXPECT_TRUE(hasAnimData(m));
}

TEST(Model3dAnim, PosesLikeTheLuaVersion)
{
  Mesh rest;
  ASSERT_TRUE(deserialize(readTestFile("anim.p3d"), rest));
  const auto lines = linesOf(readTestFile("anim_pose.txt"));
  Mesh pose;
  std::vector<Mat34> bm;
  size_t vi = 0;
  std::set<int> hidden;
  int frames = 0;
  double f = 0;
  auto checkHidden = [&] {
    if (!frames) return;
    for (int fi = 0; fi < int(pose.faces.size()); ++fi)
      EXPECT_EQ(hidden.count(fi + 1) > 0, pose.faces[fi].hidden) << "frame " << f << " face " << fi + 1;
  };
  for (const auto& t : lines) {
    if (t[0] == "f") {
      checkHidden();
      f = d(t[1]);
      pose = poseMesh(rest, f, nullptr, &bm);
      vi = 0;
      hidden.clear();
      ++frames;
    }
    else if (t[0] == "v") {
      ASSERT_LT(vi, pose.verts.size());
      for (int k = 0; k < 3; ++k)
        EXPECT_NEAR(d(t[1 + k]), pose.verts[vi].p[k], 2e-5) << "frame " << f << " vertex " << vi + 1;
      ++vi;
    }
    else if (t[0] == "h")
      hidden.insert(std::atoi(t[1].c_str()));
    else if (t[0] == "u") {
      const Face& fc = pose.faces[std::atoi(t[1].c_str()) - 1];
      ASSERT_EQ(fc.uv.size() * 2, t.size() - 2);
      for (size_t k = 0; k < fc.uv.size(); ++k) {
        EXPECT_NEAR(d(t[2 + 2 * k]), fc.uv[k].u, 1e-6);
        EXPECT_NEAR(d(t[3 + 2 * k]), fc.uv[k].v, 1e-6);
      }
    }
    else if (t[0] == "b") {
      const int i = std::atoi(t[1].c_str());
      ASSERT_LE(i, int(bm.size()));
      const Vec3 h = matApply(bm[i - 1], rest.anim.bones[i - 1].head);
      const Vec3 tl = matApply(bm[i - 1], rest.anim.bones[i - 1].tail);
      for (int k = 0; k < 3; ++k) {
        EXPECT_NEAR(d(t[2 + k]), h[k], 2e-5) << "frame " << f << " bone " << i << " head";
        EXPECT_NEAR(d(t[5 + k]), tl[k], 2e-5) << "frame " << f << " bone " << i << " tail";
      }
    }
  }
  checkHidden();
  EXPECT_EQ(12, frames);
}

TEST(Model3dAnim, ChannelsEulerAndAutoIK)
{
  Mesh rest;
  ASSERT_TRUE(deserialize(readTestFile("anim.p3d"), rest));
  const auto lines = linesOf(readTestFile("anim_math.txt"));
  const auto& keys = rest.anim.objs.at(1).keys;
  const std::vector<std::vector<double>> rots{{10, 20, 30}, {-45, 89.9, 12}, {170, -60, -120}, {0, -90, 45}};
  size_t r = 0;
  const std::vector<Mat34> W0 = boneMats(rest, 1, nullptr, true);
  std::vector<Pose9> fk;
  for (int i = 1; i <= int(rest.anim.bones.size()); ++i) fk.push_back(boneValues(rest, i, 1));
  const std::vector<int> chain = autoIKChain(rest.anim.bones, 3, 0);
  const auto vals = autoIK(rest.anim.bones, W0, fk, 3, {{-1.4, 0.4, 0.3}}, chain);
  int weighted = 0;
  for (const Vertex& v : rest.verts)
    if (!v.weights.empty()) ++weighted;
  for (const auto& t : lines) {
    if (t[0] == "e") {
      const Pose9 v = evalKeys(keys, d(t[1]));
      for (int c = 0; c < 9; ++c) EXPECT_NEAR(d(t[2 + c]), v[c], 1e-6) << "frame " << t[1] << " channel " << c;
    }
    else if (t[0] == "r") {
      ASSERT_LT(r, rots.size());
      const Vec3 e = matEuler(eulerMat(rots[r][0], rots[r][1], rots[r][2]));
      for (int k = 0; k < 3; ++k) EXPECT_NEAR(d(t[1 + k]), e[k], 1e-5);
      ++r;
    }
    else if (t[0] == "k") {
      const int i = std::atoi(t[1].c_str());
      ASSERT_TRUE(vals.count(i));
      for (int c = 0; c < 9; ++c) EXPECT_NEAR(d(t[2 + c]), vals.at(i)[c], 1e-4) << "bone " << i << " channel " << c;
    }
    else if (t[0] == "w")
      EXPECT_EQ(std::atoi(t[1].c_str()), weighted);
  }
}

TEST(Model3dAnim, KeysTracksAndBones)
{
  Mesh m;
  ASSERT_TRUE(deserialize(readTestFile("anim.p3d"), m));
  // tracks: switching keeps each one's keys
  ASSERT_TRUE(setAction(m, 2));
  EXPECT_EQ(5u, m.anim.objs.at(1).keys.size());   // Run has the extra key at frame 5
  ASSERT_TRUE(setAction(m, 3));
  EXPECT_TRUE(m.anim.objs.at(1).keys.empty());
  ASSERT_TRUE(setAction(m, 1));
  EXPECT_EQ(4u, m.anim.objs.at(1).keys.size());
  const int j = newAction(m, "Run", true);
  EXPECT_EQ("Run.001", m.anim.actions[j - 1].name);
  EXPECT_TRUE(deleteAction(m, j));
  EXPECT_EQ(3u, m.anim.actions.size());

  // keys: set, move, delete
  auto& keys = animObj(m, 2).keys;
  setKey(keys, 4, kRestPose, kLinear);
  EXPECT_EQ(kLinear, keyAt(keys, 4)->ip);
  moveKey(keys, 4, 5);
  EXPECT_FALSE(keyAt(keys, 4));
  EXPECT_TRUE(delKey(keys, 5));

  // parents: no loops
  EXPECT_FALSE(setObjParent(m, 1, 2));    // 2 is a child of 1
  EXPECT_FALSE(setBoneParent(m, 1, 3));   // 3 is below 1
  EXPECT_TRUE(setBoneParent(m, 4, 1));

  // deleting a bone renumbers parents, IK and weights
  const size_t n = m.anim.bones.size();
  deleteBones(m, {2});
  ASSERT_EQ(n - 1, m.anim.bones.size());
  EXPECT_EQ("Foot", m.anim.bones[1].name);
  EXPECT_EQ(1, m.anim.bones[1].parent);   // its parent (Shin) is gone: now Thigh
  EXPECT_EQ(3, m.anim.bones[1].ik.target);
  for (const Vertex& v : m.verts)
    for (const auto& kv : v.weights) EXPECT_LE(kv.first, int(m.anim.bones.size()));
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(m), back));
  EXPECT_EQ(serialize(m), serialize(back));

  // expressions: a new slot and cells
  const int s = addSlot(m, {4, 5});
  EXPECT_EQ(2, s);
  EXPECT_EQ(2, addCell(m, s));
  deleteSlot(m, 1);
  EXPECT_EQ(1, m.faces[4].slot);
  EXPECT_EQ(0, m.faces[0].slot);

  // weights and their colors
  Vertex v;
  setWeight(v, 2, 0.12345);
  EXPECT_DOUBLE_EQ(0.123, weightOf(v, 2));
  setWeight(v, 2, 0);
  EXPECT_TRUE(v.weights.empty());
  int r, g, b;
  weightColor(1, r, g, b);
  EXPECT_EQ(255, r);
  EXPECT_EQ(0, g);
  weightColor(0, r, g, b);
  EXPECT_EQ(255, b);
}

#include "model3d/ops.h"
#include "model3d/primitives.h"

namespace {

Mesh reloaded(const Mesh& m)
{
  Mesh out;
  EXPECT_TRUE(deserialize(serialize(m), out));
  return out;
}

std::set<int> facesOf(const Mesh& m, int id)
{
  std::set<int> s;
  for (int i = 0; i < int(m.faces.size()); ++i)
    if (m.faces[i].obj == id) s.insert(i);
  return s;
}

} // namespace

TEST(Model3dAnim, DeletedObjectsLeaveNoData)
{
  // an animated parent and its child
  Mesh m;
  newObject(m, addPrimitive(m, Primitive::Cube, 1), "Parent");
  newObject(m, addPrimitive(m, Primitive::Cube, 1, 8, Vec3{{3, 0, 0}}), "Child");
  ASSERT_TRUE(setObjParent(m, 2, 1));
  setKey(animObj(m, 1).keys, 1, Pose9{{4, 0, 0, 0, 0, 0, 1, 1, 1}});
  m.anim.vis[1].push_back({5, 0});
  setObjFlag(m, 1, kHidden, true);

  // deleting the parent (as the editor does): the child stops following it
  removeFaces(m, facesOf(m, 1));
  dropObjectData(m, {1});
  EXPECT_EQ(0, m.anim.objs[2].parent);
  EXPECT_EQ(0u, m.anim.objs.count(1));
  EXPECT_EQ(0u, m.anim.vis.count(1));
  EXPECT_FALSE(objFlag(m, 1, kHidden));
  EXPECT_DOUBLE_EQ(0, objMats(m, 1)[2][3]);

  // a file saved with the data of a deleted object (older versions): after
  // loading, a new object does not get its keys
  Mesh old;
  newObject(old, addPrimitive(old, Primitive::Cube, 1), "Gone");
  setKey(animObj(old, 1).keys, 1, Pose9{{0, 0, 0, 0, 0, 0, 1, 1, 1}});
  old.anim.vis[1].push_back({5, 0});
  removeFaces(old, facesOf(old, 1));
  Mesh r = reloaded(old);
  const int id = newObject(r, addPrimitive(r, Primitive::Cube, 1), "New");
  EXPECT_EQ(0u, r.anim.objs.count(id) ? r.anim.objs[id].keys.size() : 0u);
  EXPECT_EQ(0u, r.anim.vis.count(id));

  // ids of data that is still there are not given again
  Mesh k;
  newObject(k, addPrimitive(k, Primitive::Cube, 1), "A");
  setKey(animObj(k, 5).keys, 1, Pose9{{0, 0, 0, 0, 0, 0, 1, 1, 1}});
  EXPECT_EQ(6, nextObjId(k));
}

TEST(Model3dAnim, LoopsOfParentsInAFileAreCut)
{
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\n"
                          "ab 1 2 0 1 -1 0 0 0 0 0 1 0 A\n"
                          "ab 2 1 0 1 -1 0 0 1 0 0 2 0 B\n",
                          m));
  ASSERT_EQ(2u, m.anim.bones.size());
  EXPECT_TRUE(m.anim.bones[0].parent == 0 || m.anim.bones[1].parent == 0);

  Mesh o;
  newObject(o, addPrimitive(o, Primitive::Cube, 1), "A");
  newObject(o, addPrimitive(o, Primitive::Cube, 1), "B");
  ASSERT_TRUE(deserialize(serialize(o) + "\nao 1 2 0 0 0\nao 2 1 0 0 0", o));
  EXPECT_TRUE(o.anim.objs[1].parent == 0 || o.anim.objs[2].parent == 0);

  // and other bad values
  Mesh c;
  ASSERT_TRUE(deserialize("polyprite 1\ncr 64 64 5 0\nv 1e999 0 0\nv 1 2 3\n", c));
  EXPECT_EQ(0, c.activeCam);
  ASSERT_EQ(1u, c.verts.size());
  EXPECT_DOUBLE_EQ(1, c.verts[0].p[0]);
}

TEST(Model3dAnim, NewVerticesKeepTheirWeights)
{
  Mesh m;
  newObject(m, addPrimitive(m, Primitive::Cube, 1), "A");
  addBone(m, Vec3{{0, 0, 0}}, Vec3{{0, 1, 0}}, 0);
  addBone(m, Vec3{{0, 1, 0}}, Vec3{{0, 2, 0}}, 1);
  for (Vertex& v : m.verts) v.weights[v.p[1] > 0 ? 2 : 1] = 1;
  auto weighted = [&](const std::set<int>& faces) {
    int bad = 0;
    for (int fi : faces)
      for (int vi : m.faces[fi].v)
        if (m.verts[vi].weights.empty()) ++bad;
    return bad;
  };

  // duplicate and extrude copy the weights
  EXPECT_EQ(0, weighted(duplicate(m, {0}, Vec3{{2, 0, 0}})));
  int capNoWeights = 0;
  for (int vi : extrude(m, {1}, 0.5, 1, 16, 16))   // the vertices of the cap
    if (m.verts[vi].weights.empty()) ++capNoWeights;
  EXPECT_EQ(0, capNoWeights);

  // separate: the copies of shared vertices too
  const int id = separate(m, {2}, "B");
  EXPECT_EQ(0, weighted(facesOf(m, id)));

  // a loop cut blends the weights of the two ends
  Mesh c;
  newObject(c, addPrimitive(c, Primitive::Cube, 1), "C");
  for (Vertex& v : c.verts) v.weights[v.p[1] > 0 ? 2 : 1] = 1;
  bool cut = false;
  for (int fi = 0; fi < int(c.faces.size()) && !cut; ++fi)
    for (int j = 0; j < 4 && !cut; ++j)
      if (auto ring = loopRing(c, fi, j)) {
        double d = 0;
        const LoopCutResult res = loopCut(c, *ring, 1, d);
        for (int vi : res.newVerts) {
          double sum = 0;
          for (const auto& kv : c.verts[vi].weights) sum += kv.second;
          EXPECT_NEAR(1, sum, 1e-9);
        }
        cut = !res.newVerts.empty();
      }
  EXPECT_TRUE(cut);
}
