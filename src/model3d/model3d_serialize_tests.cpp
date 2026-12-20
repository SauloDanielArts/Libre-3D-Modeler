// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "tests/test.h"

#include "model3d/camera_fx.h"
#include "model3d/mesh.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"

using namespace model3d;
using model3d::testdata::readTestFile;

TEST(Model3dSerialize, FullFileRoundTrip)
{
  // objects, flags, double-sided faces, UVs, loose edges, cameras with roll and
  // keyframes, render output with a region and animation lines
  const std::string text = readTestFile("full.p3d");
  Mesh m;
  ASSERT_TRUE(deserialize(text, m));
  EXPECT_EQ(text, serialize(m));

  EXPECT_EQ(13u, m.verts.size());
  EXPECT_EQ(11u, m.faces.size());
  EXPECT_TRUE(m.faces[2].doubleSided);
  EXPECT_EQ(16.5, m.faces[0].uv[2].v);
  EXPECT_EQ("Head", objName(m, 2));
  EXPECT_TRUE(objFlag(m, 2, kHidden));
  EXPECT_TRUE(objFlag(m, 2, kNoSelect));
  EXPECT_FALSE(objFlag(m, 2, kNoRender));
  ASSERT_EQ(1u, m.edges.size());
  EXPECT_EQ(0, m.edges[0].a);
  EXPECT_EQ(2, m.edges[0].b);

  ASSERT_EQ(2u, m.cameras.size());
  EXPECT_EQ("Camera", m.cameras[0].name);
  EXPECT_EQ(0.3, m.cameras[0].roll);
  ASSERT_EQ(2u, m.cameras[0].keys.size());
  EXPECT_EQ(7, m.cameras[0].keys[1].frame);
  EXPECT_FALSE(m.cameras[0].keys[0].ortho);   // key type and clips round-trip too
  EXPECT_EQ(-1, m.cameras[0].keys[0].clipStart);
  EXPECT_TRUE(m.cameras[0].keys[1].ortho);
  EXPECT_EQ(0.5, m.cameras[0].keys[1].clipStart);
  EXPECT_EQ(80, m.cameras[0].keys[1].clipEnd);
  EXPECT_EQ("Side cam 2", m.cameras[1].name);
  EXPECT_TRUE(m.cameras[1].ortho);
  EXPECT_EQ(100, m.cameras[1].clipEnd);
  EXPECT_EQ(-1, m.cameras[0].clipStart);
  EXPECT_EQ(2, m.activeCam);
  EXPECT_EQ(160, m.render.w);
  EXPECT_FALSE(m.render.useRegion);
  EXPECT_TRUE(m.render.crop);
  EXPECT_TRUE(m.render.hasRegion);
  EXPECT_EQ(0.9, m.render.region[3]);

  ASSERT_EQ(2u, m.anim.bones.size());
  EXPECT_EQ("Spine", m.anim.bones[0].name);
}

TEST(Model3dSerialize, RejectsBadText)
{
  Mesh m;
  EXPECT_FALSE(deserialize("nothing\nv 0 0 0", m));
  // a face with a vertex that does not exist
  EXPECT_FALSE(deserialize("polyprite 1\nv 0 0 0\nf 0 3 1 0 0 2 0 0 9 0 0 1", m));
}

// a damaged file must not ask for giant tables or images
TEST(Model3dSerialize, DamagedNumbersAreLimited)
{
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\nv 0 0 0\nab 2000000000 0 0 1 -1 0 0 0 0 0 1 0 Bone\n"
                          "as 2000000000 8 8 Eyes\naa 2000000000 10 1 Walk", m));
  EXPECT_TRUE(m.anim.bones.empty());
  EXPECT_TRUE(m.anim.slots.empty());
  EXPECT_TRUE(m.anim.actions.empty());
  ASSERT_TRUE(deserialize("polyprite 1\ncm 0 0 5 0 0 -1 -1 0 0 0.5 0 0 0\ncr 999999 -5 1 0", m));
  EXPECT_EQ(4096, m.render.w);
  EXPECT_EQ(4, m.render.h);
  ASSERT_EQ(1u, m.cameras.size());
  EXPECT_EQ(1.0, m.cameras[0].lens);
}

TEST(Model3dSerialize, CamerasWithoutRenderLine)
{
  // a camera without "cr": the output gets the default size
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\ncm 0 0 5 50 0 -1 -1 0 0 0.5 0 0 0", m));
  ASSERT_EQ(1u, m.cameras.size());
  EXPECT_EQ("Camera", m.cameras[0].name);
  EXPECT_EQ("polyprite 1\ncm 0 0 5 50 0 -1 -1 0 0 0.5 0 0 0 Camera\ncr 128 128 0 0", serialize(m));
}

TEST(Model3dSerialize, CameraEffectsRoundTrip)
{
  // no "ce" line: the effects are off, and none is written
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\ncm 0 0 5 50 0 -1 -1 0 0 0.5 0 0 0", m));
  EXPECT_FALSE(m.cameras[0].fx.on);
  EXPECT_EQ(std::string::npos, serialize(m).find("\nce "));
  CameraFx& fx = m.cameras[0].fx;
  fx.on = true;
  fx.pixel = 3;
  fx.snap = 1.5;
  fx.affine = 0.6;
  fx.threePoint = true;
  fx.texBits = 5;
  fx.drawDist = 12;
  fx.fog = true;
  fx.fogColor = 0xff8090a0u;
  fx.fogStart = 2;
  fx.fogEnd = 9;
  fx.saturation = 0.8;
  fx.tint = 0xffeeddccu;
  fx.colorBits = 5;
  fx.dither = 1;
  fx.scanlines = 0.25;
  fx.palMode = 2;
  fx.palette = "aap-64";
  fx.tones = 6;
  fx.outline = true;
  fx.outlineColor = 0xff102030u;
  fx.outlineWidth = 3;
  fx.outlineEdges = 2;
  fx.outlineAngle = 25;
  fx.outlinePos = 1;
  fx.lens = 1;
  fx.lensAmount = 0.45;
  fx.chroma = 1.5;
  fx.vignette = 0.3;
  fx.celBands = 3;
  fx.ao = 0.5;
  fx.silhouette = true;
  fx.silhouetteColor = 0xff405060u;
  fx.dofBlur = 2;
  fx.dofFocus = 7;
  fx.bloom = 0.8;
  fx.contrast = 1.3;
  fx.gamma = 0.9;
  fx.grain = 0.2;
  fx.vhs = 0.4;
  fx.motionBlur = 3;
  fx.ink = 2;
  fx.inkSize = 5;
  fx.heightFog = 0.6;
  fx.heightFogLevel = 1.5;
  fx.letterbox = 2.35;
  fx.border = 2;
  fx.borderColor = 0xffffffffu;
  const std::string text = serialize(m);
  Mesh back;
  ASSERT_TRUE(deserialize(text, back));
  EXPECT_TRUE(sameFx(fx, back.cameras[0].fx));
  EXPECT_EQ(text, serialize(back));
}

TEST(Model3dSerialize, ShadeSmoothRoundTrip)
{
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 3 1 0 0 2 0 0 3 0 0 1", m));
  EXPECT_FALSE(m.faces[0].smooth);
  m.faces[0].smooth = true;
  m.autoSmooth[1] = 45;
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(m), back));
  EXPECT_TRUE(back.faces[0].smooth);
  EXPECT_FALSE(back.faces[0].doubleSided);
  ASSERT_EQ(1u, back.autoSmooth.count(1));
  EXPECT_DOUBLE_EQ(45, back.autoSmooth[1]);
}

TEST(Model3dSerialize, NumbersIgnoreBrokenTokens)
{
  // "1-2" is not a number: the vertex has only two numbers and is skipped
  Mesh m;
  ASSERT_TRUE(deserialize("polyprite 1\nv 1-2 3 4\nv 1 2 3\ne 1 1\no 7 Name with 3 words", m));
  ASSERT_EQ(1u, m.verts.size());
  EXPECT_EQ(2, m.verts[0].p[1]);
  EXPECT_TRUE(m.edges.empty());   // an edge from a vertex to itself is dropped
  EXPECT_EQ("Name with 3 words", objName(m, 7));
}

TEST(Model3dSerialize, FormatNumber)
{
  EXPECT_EQ("0.1", formatNumber(0.1));
  EXPECT_EQ("-0.5", formatNumber(-0.5));
  EXPECT_EQ("1e+06", formatNumber(1e6));
  EXPECT_EQ("3.14159", formatNumber(3.14159265));
}

TEST(Model3dSerialize, MaterialsRoundTrip)
{
  Mesh m;
  for (int i = 0; i < 3; ++i) {
    Vertex v;
    v.p = Vec3{{double(i), double(i % 2), 0}};
    m.verts.push_back(v);
  }
  Face f;
  f.v = {0, 1, 2};
  f.uv = {UV{0, 0}, UV{1, 0}, UV{1, 1}};
  f.mat = 2;
  m.faces.push_back(f);
  f.mat = 0;
  f.obj = 3;
  m.faces.push_back(f);
  Material a;
  a.name = "Skin 2";
  a.color = {{0.5, 0.25, 1, 0.75}};
  a.texture = "Skin layer";
  a.sprite = "Skin_2";
  a.normalTex = "Normals";
  a.emissionTex = "Glow";
  a.texW = 64;
  a.texH = 32;
  a.alphaMode = kAlphaClip;
  a.alphaCutoff = 0.25;
  a.backfaceCulling = true;
  a.unlit = true;
  a.linear = true;
  a.wrap = kWrapMirror;
  a.metallic = 0.5;
  a.roughness = 0.125;
  a.emission = {{1, 0.5, 0}};
  a.emissionStrength = 2;
  a.normalScale = 0.5;
  m.materials.push_back(Material());
  m.materials.push_back(a);
  Mesh r;
  ASSERT_TRUE(deserialize(serialize(m), r));
  ASSERT_EQ(2u, r.materials.size());
  const Material& b = r.materials[1];
  EXPECT_EQ("Skin 2", b.name);
  EXPECT_EQ(a.color, b.color);
  EXPECT_EQ("Skin layer", b.texture);
  EXPECT_EQ("Skin_2", b.sprite);
  EXPECT_TRUE(r.materials[0].sprite.empty());
  EXPECT_EQ("Normals", b.normalTex);
  EXPECT_EQ("Glow", b.emissionTex);
  EXPECT_EQ(64, b.texW);
  EXPECT_EQ(32, b.texH);
  EXPECT_EQ(kAlphaClip, b.alphaMode);
  EXPECT_DOUBLE_EQ(0.25, b.alphaCutoff);
  EXPECT_TRUE(b.backfaceCulling && b.unlit && b.linear);
  EXPECT_EQ(kWrapMirror, b.wrap);
  EXPECT_DOUBLE_EQ(0.5, b.metallic);
  EXPECT_DOUBLE_EQ(0.125, b.roughness);
  EXPECT_EQ(a.emission, b.emission);
  EXPECT_DOUBLE_EQ(2, b.emissionStrength);
  EXPECT_DOUBLE_EQ(0.5, b.normalScale);
  EXPECT_EQ("Material", r.materials[0].name);
  ASSERT_EQ(2u, r.faces.size());
  EXPECT_EQ(2, r.faces[0].mat);
  EXPECT_EQ(0, r.faces[0].obj);
  EXPECT_EQ(0, r.faces[1].mat);
  EXPECT_EQ(3, r.faces[1].obj);
  // a face with a material that is not there gets none; damaged numbers are limited
  Mesh d;
  ASSERT_TRUE(deserialize("polyprite 1\nm 9 -1 0.5 1 7 3 0 2 2 1 1 1 1e9 1e9 -5 50\nv 0 0 0\nv 1 0 0\nv 1 1 0\n"
                          "f 0 3 1 0 0 2 1 0 3 1 1 0 4",
                          d));
  ASSERT_EQ(1u, d.materials.size());
  EXPECT_EQ(0, d.faces[0].mat);
  EXPECT_DOUBLE_EQ(1, d.materials[0].color[0]);
  EXPECT_DOUBLE_EQ(0, d.materials[0].color[1]);
  EXPECT_EQ(kAlphaOpaque, d.materials[0].alphaMode);
  EXPECT_EQ(65535, d.materials[0].texW);
  EXPECT_DOUBLE_EQ(1000, d.materials[0].emissionStrength);
  // removing a material: its faces get none, the later ones move down
  Mesh rm = r;
  rm.faces[1].mat = 1;
  removeMaterial(rm, 1);
  EXPECT_EQ(1, rm.faces[0].mat);
  EXPECT_EQ(0, rm.faces[1].mat);
  EXPECT_EQ("Material", uniqueMaterialName(rm, "Material"));
  EXPECT_EQ("Skin 2.001", uniqueMaterialName(rm, "Skin 2"));
}
