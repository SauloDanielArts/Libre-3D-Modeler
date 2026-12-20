// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The renderer against testdata/render.txt: the same scene, cameras and
// options rendered by the script version (colors and face ids per pixel).

#include "tests/test.h"

#include "model3d/camera_fx.h"
#include "model3d/canvas.h"
#include "model3d/primitives.h"
#include "model3d/render.h"
#include "model3d/serialize.h"
#include "model3d/testdata_path.h"
#include "model3d/video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <fstream>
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

TEST(Model3dRender, ShadeSmooth)
{
  // a sphere: a flat face has one light level, a smooth one several (in steps of 1/16)
  Mesh m;
  Primitive kind;
  ASSERT_TRUE(primitiveFromName("Sphere", kind));
  addPrimitive(m, kind, 2, 8);
  ViewParams view;
  view.dist = 5;
  auto levels = [&]() {
    RenderBuffer b;
    render(m, makeCamera(view, 64, 64), b, nullptr);
    std::set<uint32_t> cols;
    for (size_t i = 0; i < b.col.size(); ++i)
      if (b.fid[i] == b.fid[size_t(32) * 64 + 32]) cols.insert(b.col[i]);
    return cols.size();
  };
  EXPECT_EQ(1u, levels());
  for (Face& f : m.faces) f.smooth = true;
  EXPECT_LT(1u, levels());
  // the corner normals: the mean of the faces around; Auto Smooth keeps sharp corners
  const std::vector<std::vector<Vec3>> cn = cornerNormals(m);
  EXPECT_GT(1 - 1e-9, dot(cn[0][0], faceNormal(m, m.faces[0])));
  m.autoSmooth[m.faces[0].obj] = 1;
  EXPECT_NEAR(1, dot(cornerNormals(m)[0][0], faceNormal(m, m.faces[0])), 1e-9);
}

TEST(Model3dRender, CameraEffects)
{
  Mesh m;
  addPrimitive(m, Primitive::Cube, 2);
  ViewParams view;
  view.dist = 6;
  view.yaw = 0.6;
  view.pitch = 0.4;
  const auto camAt = [&](int w, int h) { return makeCamera(view, w, h); };
  const RenderOptions opts;
  // off: the same picture as a plain render
  RenderBuffer b;
  render(m, makeCamera(view, 40, 30), b, nullptr, opts);
  const CameraFx off;
  const std::vector<uint32_t> plain = renderPicture(m, camAt, 40, 30, opts, &off, {});
  ASSERT_EQ(size_t(40 * 30), plain.size());
  for (size_t i = 0; i < plain.size(); ++i)
    EXPECT_EQ((b.col[i] >> 24) >= 0x80 ? b.col[i] | 0xff000000u : 0u, plain[i]);

  // PS1: 5 bits a channel, in 2 x 2 pixels
  const CameraFx ps1 = fxPresets()[1].fx;
  EXPECT_EQ("PS1", fxPresetName(ps1));
  CameraFx custom = ps1;
  custom.pixel = 3;
  EXPECT_EQ("Custom", fxPresetName(custom));
  std::set<int> levels;
  for (int i = 0; i < 32; ++i) levels.insert(int(std::lround(i * 255.0 / 31)));
  const std::vector<uint32_t> p = renderPicture(m, camAt, 40, 30, opts, &ps1, {});
  int filled = 0;
  for (int y = 0; y < 30; ++y)
    for (int x = 0; x < 40; ++x) {
      const uint32_t c = p[size_t(y) * 40 + x];
      EXPECT_EQ(c, p[size_t(y & ~1) * 40 + (x & ~1)]);
      if (!c) continue;
      ++filled;
      for (int s = 0; s < 24; s += 8) EXPECT_TRUE(levels.count(int((c >> s) & 255)));
    }
  EXPECT_GT(filled, 100);

  // tones by brightness: only the palette's colors
  CameraFx gb;
  gb.on = true;
  gb.palMode = 2;
  gb.tones = 4;
  gb.dither = 2;
  const std::vector<uint32_t> pal = {0xff0f380fu, 0xff306230u, 0xff0fac8bu, 0xff0fbc9bu};
  const std::vector<uint32_t> g = renderPicture(m, camAt, 40, 30, opts, &gb, pal);
  for (uint32_t c : g)
    if (c) EXPECT_TRUE(std::find(pal.begin(), pal.end(), c) != pal.end());

  // outline outside: red lines around the cube, on pixels that were empty; inside: on the cube
  auto count = [](const std::vector<uint32_t>& img, uint32_t c) { return std::count(img.begin(), img.end(), c); };
  CameraFx line;
  line.on = true;
  line.outline = true;
  line.outlineColor = 0xff0000ffu;
  const std::vector<uint32_t> o = renderPicture(m, camAt, 40, 30, opts, &line, {});
  EXPECT_GT(count(o, 0xff0000ffu), 20);
  EXPECT_LT(count(o, 0u), count(plain, 0u));
  for (size_t i = 0; i < o.size(); ++i)
    if (plain[i]) EXPECT_NE(0xff0000ffu, o[i]);
  line.outlinePos = 1;
  line.outlineWidth = 2;
  const std::vector<uint32_t> in = renderPicture(m, camAt, 40, 30, opts, &line, {});
  EXPECT_EQ(count(in, 0u), count(plain, 0u));
  EXPECT_GT(count(in, 0xff0000ffu), count(o, 0xff0000ffu));

  // fisheye: nothing outside the circle
  CameraFx fish;
  fish.on = true;
  fish.lens = 3;
  fish.lensAmount = 0.6;
  const std::vector<uint32_t> f = renderPicture(m, camAt, 40, 30, opts, &fish, {});
  EXPECT_EQ(0u, f[0]);
  EXPECT_EQ(0u, f[39]);
  EXPECT_NE(0u, f[size_t(15) * 40 + 20]);

  // silhouette: one color; letterbox 2.35: black bars at the top and the bottom
  CameraFx sil;
  sil.on = true;
  sil.silhouette = true;
  sil.silhouetteColor = 0xff00ff00u;
  sil.letterbox = 2.35;
  const std::vector<uint32_t> s = renderPicture(m, camAt, 40, 30, opts, &sil, {});
  EXPECT_EQ(0xff000000u, s[0]);
  EXPECT_EQ(0xff000000u, s[size_t(29) * 40 + 39]);
  for (size_t i = 0; i < s.size(); ++i)
    if (plain[i] && i / 40 >= 7 && i / 40 < 23) EXPECT_EQ(0xff00ff00u, s[i]);

  // cel shading: fewer levels of light than the plain render
  CameraFx cel;
  cel.on = true;
  cel.celBands = 2;
  const std::vector<uint32_t> c = renderPicture(m, camAt, 40, 30, opts, &cel, {});
  std::set<uint32_t> plainColors(plain.begin(), plain.end()), celColors(c.begin(), c.end());
  EXPECT_LE(celColors.size(), 3u);
  EXPECT_LT(celColors.size(), plainColors.size());
}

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

// the fallback video writer: a valid uncompressed AVI, frames bottom-up in BGR
TEST(Model3dRender, WritesUncompressedAvi)
{
  const int w = 6, h = 4, frames = 3;
  const std::string path = "test_video.avi";
  std::string error;
  auto at = [&](int i, std::vector<uint32_t>& px) {
    px.assign(size_t(w) * h, 0);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        px[size_t(y) * w + x] = rgba(i * 40 + x, y * 50, x + y, 255);
    return true;
  };
  ASSERT_TRUE(writeAvi(path, w, h, 12, 1, frames, at, error)) << error;
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string data = ss.str();
  in.close();
  std::remove(path.c_str());
  ASSERT_GT(data.size(), 200u);
  EXPECT_EQ(0, data.compare(0, 4, "RIFF"));
  EXPECT_EQ(0, data.compare(8, 4, "AVI "));
  int chunks = 0;
  for (size_t p = data.find("00db"); p != std::string::npos; p = data.find("00db", p + 4)) ++chunks;
  EXPECT_EQ(frames * 2, chunks);   // one per frame in movi, plus one per frame in idx1
  // every header chunk carries its real size (players reject zero-size chunks)
  const auto chunkSize = [&](const char* id) {
    const size_t p = data.find(id);
    if (p == std::string::npos) return 0u;
    return uint32_t(uint8_t(data[p + 4])) | (uint32_t(uint8_t(data[p + 5])) << 8) |
           (uint32_t(uint8_t(data[p + 6])) << 16) | (uint32_t(uint8_t(data[p + 7])) << 24);
  };
  EXPECT_EQ(56u, chunkSize("avih"));
  EXPECT_EQ(56u, chunkSize("strh"));
  EXPECT_EQ(40u, chunkSize("strf"));
  EXPECT_EQ(uint32_t(frames * 16), chunkSize("idx1"));
  // the first stored row is the image's bottom row, BGR bytes: pixel (0, h-1) of frame 0
  const size_t movi = data.find("movi");
  ASSERT_NE(std::string::npos, movi);
  // every stride row is padded to 4 bytes: 6 px * 3 = 18 -> 20, frame = 80 bytes
  const size_t chunk = data.find("00db", movi);
  ASSERT_NE(std::string::npos, chunk);
  const auto byteAt = [&](size_t p) { return uint8_t(data[p]); };
  EXPECT_EQ(uint8_t(0 + (h - 1)), byteAt(chunk + 8));        // B of (0,3): x+y = 3
  EXPECT_EQ(uint8_t((h - 1) * 50), byteAt(chunk + 9));       // G
  EXPECT_EQ(uint8_t(0), byteAt(chunk + 10));                 // R of frame 0, x=0
  EXPECT_EQ(uint8_t(1), byteAt(chunk + 13));                 // R of pixel (1,3): 0*40+1
}
