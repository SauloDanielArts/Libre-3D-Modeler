// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The renderer against testdata/render.txt: the same scene, cameras and
// options rendered by the script version (colors and face ids per pixel).

#include "tests/test.h"

#include "model3d/render.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace model3d;
using model3d::testdata::readTestFile;

namespace {

const int W = 48, H = 36, T = 32;

std::vector<uint32_t> testTexture()
{
  std::vector<uint32_t> data(T * T);
  for (int y = 0; y < T; ++y)
    for (int x = 0; x < T; ++x) {
      uint32_t c = 0xff000000u | ((x * 8) & 255) | (((y * 8) & 255) << 8) | ((((x + y) * 4) & 255) << 16);
      if ((x + y) % 7 == 0) c = 0x00102030u;
      data[y * T + x] = c;
    }
  return data;
}

struct Golden {
  std::vector<std::string> col, fid;
};

std::vector<std::string> words(const std::string& line)
{
  std::vector<std::string> out;
  std::istringstream in(line);
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}

std::map<std::string, Golden> readGolden()
{
  std::map<std::string, Golden> g;
  std::istringstream in(readTestFile("render.txt"));
  std::string line, name;
  int state = 0;
  while (std::getline(in, line)) {
    if (line.compare(0, 2, "R ") == 0) { name = line.substr(2); state = 1; }
    else if (state == 1) { g[name].col = words(line); state = 2; }
    else if (state == 2) { g[name].fid = words(line); state = 0; }
  }
  return g;
}

std::string hex(uint32_t c)
{
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%x", c);
  return buf;
}

ViewParams persp(double yaw, double pitch, double dist, double lens)
{
  ViewParams v;
  v.yaw = yaw; v.pitch = pitch; v.dist = dist; v.lens = lens;
  return v;
}

} // anonymous namespace

TEST(Model3dRender, MatchesTheLuaVersion)
{
  Mesh m;
  ASSERT_TRUE(deserialize(readTestFile("render_scene.p3d"), m));
  const std::vector<uint32_t> data = testTexture();
  const Texture tex{data.data(), T, T};
  const std::map<std::string, Golden> golden = readGolden();
  ASSERT_EQ(std::size_t(7), golden.size());

  auto run = [&](const std::string& name, const ViewParams& view, const RenderOptions& opts, bool useTex,
                 int edges = 0, double pxScale = 1) {
    RenderBuffer b;
    render(m, makeCamera(view, W, H, pxScale), b, useTex ? &tex : nullptr, opts);
    if (edges) darkenEdges(b, edges);
    const Golden& g = golden.at(name);
    ASSERT_EQ(std::size_t(W * H), g.col.size());
    int badCol = 0, badFid = 0;
    for (int i = 0; i < W * H; ++i) {
      if (hex(b.col[i]) != g.col[i]) ++badCol;
      if (std::to_string(b.fid[i]) != g.fid[i]) ++badFid;
    }
    if (badCol || badFid) std::printf("  %s: %d colors and %d face ids differ\n", name.c_str(), badCol, badFid);
    EXPECT_EQ(0, badCol);
    EXPECT_EQ(0, badFid);
  };

  run("persp", persp(0.6, 0.4, 4, 50), RenderOptions(), true, 160);
  {
    RenderOptions o;
    o.holes = true;
    run("holes", persp(-0.9, 0.3, 3.5, 50), o, true);
  }
  {
    ViewParams v = persp(2.2, 0.5, 3, 35);
    v.roll = 0.3; v.clipStart = 2.2; v.clipEnd = 3.6;
    RenderOptions o;
    o.faceColor[1] = 0xff3050e0u;
    o.darken = {2, 4};
    o.hiddenObjects = {2};
    run("roll-clip", v, o, true);
  }
  {
    ViewParams v = persp(0.3, 0.9, 3, 50);
    v.ortho = true;
    v.target = Vec3{{0.3, 0, 0}};
    RenderOptions o;
    o.shading = false;
    run("ortho", v, o, true);
  }
  {
    ViewParams v;
    v.persp = false;
    v.zoom = 24; v.panX = 0.5; v.panY = 0.1;
    run("axis", v, RenderOptions(), false, 0, 2);
  }
  {
    RenderOptions o;
    o.backfaces = true;
    run("inside", persp(0.2, 0.1, 0.25, 30), o, true);
  }
  {
    ViewParams v = persp(0.8, 0.35, 4, 60);
    v.hasCamZoom = true; v.camZoom = 0.8; v.camAspect = 1.5; v.shiftX = 0.1; v.shiftY = -0.05;
    run("frame", v, RenderOptions(), true);
  }
}

TEST(Model3dRender, ShadeAndChecker)
{
  EXPECT_EQ(0xff7f7f7fu, shadeColor(0xffffffffu, 8));
  EXPECT_EQ(0x12345678u, shadeColor(0x12345678u, 16));
  const std::vector<uint32_t> c = checkerTexture(16, 16);
  EXPECT_EQ(0xffc8c8c8u, c[0]);
  EXPECT_EQ(0xff8a8a8au, c[8]);
}

namespace {

// a square facing the view (or away from it), with UVs 0..4 x 0..4 and material 1
Mesh materialQuad(bool facingAway = false)
{
  Mesh m;
  const double s = 1;
  for (const auto& p : {Vec3{{-s, -s, 0}}, Vec3{{s, -s, 0}}, Vec3{{s, s, 0}}, Vec3{{-s, s, 0}}}) {
    Vertex v;
    v.p = p;
    m.verts.push_back(v);
  }
  Face f;
  f.v = facingAway ? std::vector<int>{0, 3, 2, 1} : std::vector<int>{0, 1, 2, 3};
  for (int vi : f.v) f.uv.push_back(UV{m.verts[vi].p[0] > 0 ? 4.0 : 0.0, m.verts[vi].p[1] > 0 ? 0.0 : 4.0});
  f.mat = 1;
  m.faces.push_back(f);
  m.materials.push_back(Material());
  return m;
}

uint32_t centerColor(const Mesh& m, const RenderOptions& opts, const Texture* tex = nullptr)
{
  ViewParams view;
  view.dist = 4;
  RenderBuffer b;
  render(m, makeCamera(view, 32, 32), b, tex, opts);
  return b.col[size_t(16) * 32 + 16];
}

} // anonymous namespace

TEST(Model3dRender, MaterialColorTextureAlphaAndSides)
{
  RenderOptions opts;
  opts.shading = false;
  Mesh m = materialQuad();
  // no texture: the base color
  m.materials[0].color = {{1, 0, 0, 1}};
  EXPECT_EQ(0xff0000ffu, centerColor(m, opts));
  // a texture in a bigger layer (stride): its texels, tinted by the color
  std::vector<uint32_t> layer(8 * 8, 0xff00ff00u);
  Texture t;
  t.data = layer.data();
  t.w = 4;
  t.h = 4;
  t.stride = 8;
  opts.matTex = {t};
  m.materials[0].color = {{1, 1, 1, 1}};
  EXPECT_EQ(0xff00ff00u, centerColor(m, opts));
  m.materials[0].color = {{1, 0.5, 1, 1}};
  EXPECT_EQ(0xff008000u, centerColor(m, opts));   // green x 0.5 (128 / 255)
  m.materials[0].color = {{1, 1, 1, 1}};
  // alpha: half transparent texels are cut by Alpha Clip 0.5, kept by Opaque
  for (uint32_t& c : layer) c = 0x6400ff00u;
  m.materials[0].alphaMode = kAlphaClip;
  EXPECT_EQ(0u, centerColor(m, opts));
  m.materials[0].alphaCutoff = 0.3;
  EXPECT_NE(0u, centerColor(m, opts));
  m.materials[0].alphaMode = kAlphaOpaque;
  EXPECT_EQ(0xff00ff00u, centerColor(m, opts));
  // Alpha Blend: a half transparent texel keeps its alpha (mixes with what is behind),
  // a transparent one is a hole, an opaque one is opaque
  m.materials[0].alphaMode = kAlphaBlend;
  EXPECT_EQ(0x6400ff00u, centerColor(m, opts));
  for (uint32_t& c : layer) c = 0x0000ff00u;
  EXPECT_EQ(0u, centerColor(m, opts));
  for (uint32_t& c : layer) c = 0xff00ff00u;
  EXPECT_EQ(0xff00ff00u, centerColor(m, opts));
  m.materials[0].alphaMode = kAlphaOpaque;
  // emission adds its color after the shading
  for (uint32_t& c : layer) c = 0xff000000u;
  m.materials[0].emission = {{1, 0, 0}};
  EXPECT_EQ(0xff0000ffu, centerColor(m, opts));
  m.materials[0].emission = {{0, 0, 0}};
  // unlit: the shading does not darken it
  opts.shading = true;
  for (uint32_t& c : layer) c = 0xffffffffu;
  m.materials[0].unlit = true;
  EXPECT_EQ(0xffffffffu, centerColor(m, opts));
  // the back: seen without backface culling, not with it
  opts.shading = false;
  Mesh back = materialQuad(true);
  back.materials[0] = m.materials[0];
  EXPECT_NE(0u, centerColor(back, opts));
  back.materials[0].backfaceCulling = true;
  EXPECT_EQ(0u, centerColor(back, opts));
}

TEST(Model3dRender, TextureWrapModes)
{
  // a 2 x 1 texture seen with UVs 0..4: repeat, clamp and mirror give other texels at u = 2.5
  RenderOptions opts;
  opts.shading = false;
  Mesh m = materialQuad();
  std::vector<uint32_t> layer = {0xff0000ffu, 0xff00ff00u};
  Texture t;
  t.data = layer.data();
  t.w = 2;
  t.h = 1;
  t.stride = 2;
  // u = 2.5 at the center: repeat -> texel 0, clamp -> texel 1, mirror -> texel 1
  t.wrap = kWrapRepeat;
  opts.matTex = {t};
  EXPECT_EQ(0xff0000ffu, centerColor(m, opts));
  opts.matTex[0].wrap = kWrapClamp;
  EXPECT_EQ(0xff00ff00u, centerColor(m, opts));
  opts.matTex[0].wrap = kWrapMirror;
  EXPECT_EQ(0xff00ff00u, centerColor(m, opts));
}
