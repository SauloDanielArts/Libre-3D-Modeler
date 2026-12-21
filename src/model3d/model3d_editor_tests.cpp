// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The 3D editor driven by mouse and keyboard events, without a screen.
// With MODEL3D_SHOTS=<folder> it also saves what the view shows as PNG files.

#include "tests/test.h"

#include "model3d/anim.h"
#include "model3d/camera.h"
#include "model3d/editor.h"
#include "model3d/export.h"
#include "model3d/outliner.h"
#include "model3d/serialize.h"
#include "model3d/texture_ops.h"
#include "model3d/testdata_path.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

using namespace model3d;

namespace {

// ===== a tiny PNG writer (stored zlib blocks) for the screenshots =====

uint32_t crcTable[256];
void initCrc()
{
  for (uint32_t n = 0; n < 256; ++n) {
    uint32_t c = n;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
    crcTable[n] = c;
  }
}
uint32_t crc(const std::vector<uint8_t>& d, size_t from)
{
  uint32_t c = 0xffffffffu;
  for (size_t i = from; i < d.size(); ++i) c = crcTable[(c ^ d[i]) & 255] ^ (c >> 8);
  return c ^ 0xffffffffu;
}
void put32(std::vector<uint8_t>& o, uint32_t v)
{
  o.push_back(v >> 24); o.push_back(v >> 16); o.push_back(v >> 8); o.push_back(v);
}
void chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data)
{
  put32(o, uint32_t(data.size()));
  const size_t start = o.size();
  o.insert(o.end(), type, type + 4);
  o.insert(o.end(), data.begin(), data.end());
  put32(o, crc(o, start));
}

void savePNG(const std::string& name, const std::vector<uint32_t>& px, int w, int h)
{
  const char* dir = std::getenv("MODEL3D_SHOTS");
  if (!dir || !*dir) return;
  initCrc();
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) {
      const uint32_t c = px[size_t(y) * w + x];
      raw.push_back(c & 255); raw.push_back((c >> 8) & 255); raw.push_back((c >> 16) & 255);
    }
  }
  std::vector<uint8_t> z{0x78, 0x01};
  size_t pos = 0;
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
  do {
    const size_t n = std::min<size_t>(65535, raw.size() - pos);
    z.push_back(pos + n == raw.size() ? 1 : 0);
    z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  } while (pos < raw.size());
  put32(z, (b << 16) | a);
  std::vector<uint8_t> o{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  std::vector<uint8_t> ihdr;
  put32(ihdr, w); put32(ihdr, h);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
  chunk(o, "IHDR", ihdr);
  chunk(o, "IDAT", z);
  chunk(o, "IEND", {});
  const std::string path = std::string(dir) + "/" + name + ".png";
  if (FILE* f = std::fopen(path.c_str(), "wb")) {
    std::fwrite(o.data(), 1, o.size(), f);
    std::fclose(f);
  }
}

// ===== helpers =====

struct Fixture {
  Editor ed;
  std::vector<uint32_t> px;
  std::vector<Editor::Commit> commits;

  Fixture(int w = 320, int h = 240)
  {
    ed.resize(w, h);
    ed.gizmo = GizmoMode::Off;   // the selection tests click where the gizmo would be
    ed.onCommit = [this](const Editor::Commit& c) { commits.push_back(c); };
    // a 64x64 texture: two colors in a checkerboard of 8 px
    std::vector<uint32_t> tex(64 * 64);
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 64; ++x)
        tex[y * 64 + x] = ((x / 8 + y / 8) & 1) ? 0xff3060c0u : 0xff60c0f0u;
    ed.setTexture(tex, 64, 64);
    checker = tex;
  }
  std::vector<uint32_t> checker;
  // every face gets a material with its own texture (the checkerboard, or px w x h): only
  // the faces with a material are painted (the default material is a gray)
  void textured(std::vector<uint32_t> tex = {}, int w = 64, int h = 64)
  {
    if (tex.empty()) tex = checker;
    Mesh m;
    ASSERT_TRUE(deserialize(ed.modelText(), m));
    Material mt;
    mt.name = "Textured";
    mt.sprite = "tex";
    m.materials.assign(1, mt);
    for (Face& f : m.faces) f.mat = 1;
    ed.setModelText(serialize(m));
    Editor::MaterialTexture t;
    t.px = std::move(tex);
    t.w = w;
    t.h = h;
    ed.setMaterialTextures(std::vector<Editor::MaterialTexture>{t});
  }
  void paint() { ed.paint(px); }
  void shot(const std::string& name) { paint(); savePNG(name, px, ed.width(), ed.height()); }

  void key(const std::string& k, bool shift = false, bool ctrl = false, bool alt = false)
  {
    KeyEvent e;
    e.key = k;
    e.mods.shift = shift;
    e.mods.ctrl = ctrl;
    e.mods.alt = alt;
    ed.keyDown(e);
    paint();
  }
  MouseEvent me(double x, double y, Button b = Button::Left, bool shift = false)
  {
    MouseEvent e;
    e.x = x;
    e.y = y;
    e.button = b;
    e.mods.shift = shift;
    return e;
  }
  void click(double x, double y, Button b = Button::Left, bool shift = false)
  {
    paint();
    ed.mouseDown(me(x, y, b, shift));
    ed.mouseUp(me(x, y, b, shift));
    paint();
  }
  void drag(double x0, double y0, double x1, double y1, Button b = Button::Left, bool shift = false)
  {
    paint();
    ed.mouseDown(me(x0, y0, b, shift));
    const int n = 8;
    for (int i = 1; i <= n; ++i)
      ed.mouseMove(me(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, b, shift));
    ed.mouseUp(me(x1, y1, b, shift));
    paint();
  }
  void move(double x, double y)
  {
    ed.mouseMove(me(x, y, Button::None));
    paint();
  }
  // where a model point is on screen
  void at(const Vec3& p, double& x, double& y)
  {
    ASSERT_TRUE(ed.toScreen(p, x, y));
  }
  int countNot(uint32_t bg) const
  {
    int n = 0;
    for (uint32_t c : px) if (c != bg) ++n;
    return n;
  }
};

Vec3 centerOf(const Mesh& m)
{
  Vec3 lo, hi;
  bounds(m, lo, hi);
  return {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
}

} // namespace

TEST(Model3dEditor, AddsACubeAndCommitsIt)
{
  Fixture t;
  t.shot("editor_empty");
  t.ed.addPrimitive("Cube");
  EXPECT_EQ(6u, t.ed.mesh().faces.size());
  EXPECT_EQ(8u, t.ed.mesh().verts.size());
  ASSERT_EQ(1u, t.commits.size());
  EXPECT_EQ("Add Cube", t.commits[0].label);
  Mesh back;
  ASSERT_TRUE(deserialize(t.commits[0].text, back));
  EXPECT_EQ(6u, back.faces.size());
  EXPECT_EQ(1u, back.objNames.size());
  // the new cube is selected, and drawn: textured pixels in the middle
  EXPECT_EQ(6u, t.ed.selectedFaces().size());
  t.shot("editor_cube");
  const uint32_t mid = t.px[120 * 320 + 160];
  EXPECT_TRUE(mid != 0xff605662u) << std::hex << mid;
}

TEST(Model3dEditor, SelectsObjectsAndFacesWithTheMouse)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.opDeselect();
  EXPECT_TRUE(t.ed.selectedFaces().empty());
  // Object Mode: a click on the cube selects all of it
  double x, y;
  t.at(centerOf(t.ed.mesh()), x, y);
  t.click(x, y);
  EXPECT_EQ(6u, t.ed.selectedFaces().size());
  EXPECT_EQ(1u, t.ed.selectedObjects().size());
  // a click on the floor clears it
  t.click(5, 5);
  EXPECT_TRUE(t.ed.selectedFaces().empty());
  // Edit Mode: a click selects one face
  t.click(x, y);
  t.key("tab");
  EXPECT_FALSE(t.ed.objectMode());
  t.click(x, y);
  EXPECT_EQ(1u, t.ed.selectedFaces().size());
  // Shift+click on another face adds it
  double tx, ty;
  t.at({{0, 0.5, 0}}, tx, ty);   // the top face
  t.click(tx, ty, Button::Left, true);
  EXPECT_EQ(2u, t.ed.selectedFaces().size());
  t.shot("editor_two_faces");
  // A selects all, Alt+A nothing
  t.key("a");
  EXPECT_EQ(6u, t.ed.selectedFaces().size());
  t.key("a", false, false, true);
  EXPECT_TRUE(t.ed.selectedFaces().empty());
}

TEST(Model3dEditor, BoxSelectsTheVisibleVertices)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Vertex);
  t.ed.opDeselect();
  t.drag(2, 2, 318, 238);
  // from the default view 7 corners are seen, the 8th is behind the cube
  EXPECT_EQ(7u, t.ed.selectedVerts().size());
  t.shot("editor_box_verts");
  // with x-ray all of them
  t.key("z");
  t.drag(2, 2, 318, 238);
  EXPECT_EQ(8u, t.ed.selectedVerts().size());
}

TEST(Model3dEditor, GrabMovesAndEscapeCancels)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  const std::string before = t.ed.modelText();
  const size_t commits = t.commits.size();
  t.move(160, 120);
  t.key("g");
  EXPECT_TRUE(t.ed.dragging());
  t.move(220, 120);
  EXPECT_NE(before, t.ed.modelText());
  t.key("escape");
  EXPECT_FALSE(t.ed.dragging());
  EXPECT_EQ(before, t.ed.modelText());
  EXPECT_EQ(commits, t.commits.size());

  // G, X: only along x, in grid steps; a click confirms (one commit)
  t.move(160, 120);
  t.key("g");
  t.key("x");
  t.move(230, 140);
  t.click(230, 140);
  ASSERT_EQ(commits + 1, t.commits.size());
  const Vec3 c = centerOf(t.ed.mesh());
  EXPECT_GT(c[0], 0.2);
  EXPECT_DOUBLE_EQ(0, c[1]);
  EXPECT_DOUBLE_EQ(0, c[2]);
  EXPECT_DOUBLE_EQ(c[0], snap(c[0], 0.25));
}

TEST(Model3dEditor, DragsAFaceAndRotatesAndScales)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.opDeselect();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);   // drag the top face up
  t.drag(x, y, x, y - 40);
  EXPECT_EQ(1u, t.ed.selectedFaces().size());
  Vec3 lo, hi;
  bounds(t.ed.mesh(), lo, hi);
  EXPECT_GT(hi[1], 0.5);
  // R then S on the whole cube
  t.key("a");
  const std::string before = t.ed.modelText();
  double px, py;
  t.at(centerOf(t.ed.mesh()), px, py);
  t.move(px + 60, py);
  t.key("r");
  t.move(px, py - 60);
  t.click(px, py - 60);
  EXPECT_NE(before, t.ed.modelText());
  bounds(t.ed.mesh(), lo, hi);
  const double w0 = hi[0] - lo[0];
  t.move(px + 60, py);
  t.key("s");
  t.move(px + 120, py);
  t.click(px + 120, py);
  bounds(t.ed.mesh(), lo, hi);
  EXPECT_NEAR(2 * w0, hi[0] - lo[0], 1e-4);
}

TEST(Model3dEditor, ExtrudesLoopCutsAndDeletes)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.opDeselect();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);
  t.click(x, y);
  ASSERT_EQ(1u, t.ed.selectedFaces().size());
  // E: four new sides, the top moves along its normal with the mouse
  t.move(x, y);
  t.key("e");
  t.move(x, y - 50);
  t.click(x, y - 50);
  EXPECT_EQ(10u, t.ed.mesh().faces.size());
  Vec3 lo, hi;
  bounds(t.ed.mesh(), lo, hi);
  EXPECT_GT(hi[1], 0.5);
  EXPECT_DOUBLE_EQ(-0.5, lo[0]);
  EXPECT_DOUBLE_EQ(0.5, hi[0]);
  t.shot("editor_extruded");

  // Ctrl+R on a side face, click, click: one more ring of vertices
  const size_t nv = t.ed.mesh().verts.size();
  double sx, sy;
  t.at({{0, 0, 0.5}}, sx, sy);   // the front face
  t.move(sx, sy);
  t.key("r", false, true);
  t.move(sx + 1, sy);
  t.shot("editor_loopcut_preview");
  t.click(sx + 1, sy);
  t.click(sx + 1, sy);
  EXPECT_GT(t.ed.mesh().verts.size(), nv);
  EXPECT_FALSE(t.ed.dragging());

  // X deletes the selected face
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.opDeselect();
  t.at({{0, 0, 0.5}}, sx, sy);
  t.click(sx, sy);
  const size_t nf = t.ed.mesh().faces.size();
  ASSERT_EQ(1u, t.ed.selectedFaces().size());
  t.key("x");
  EXPECT_EQ(nf - 1, t.ed.mesh().faces.size());
}

// Loop Cut with the X mirror on: a ring cut near the +X end of a long subdivided box
// also cuts the mirrored ring near the -X end (on a plain cube every ring mirrors onto itself)
TEST(Model3dEditor, MirrorLoopCut)
{
  using PosKey = std::array<long long, 3>;
  auto keyOf = [](const Vec3& p) {
    return PosKey{{(long long)std::floor(p[0] * 10000 + 0.5), (long long)std::floor(p[1] * 10000 + 0.5),
                   (long long)std::floor(p[2] * 10000 + 0.5)}};
  };
  // a box 3 long in X, split into 3 slabs along X (two core loop cuts on the front face)
  auto subdividedBox = [](Fixture& t) {
    t.ed.addPrimitive("Cube");
    Mesh m;
    ASSERT_TRUE(deserialize(t.ed.modelText(), m));
    for (auto& v : m.verts) v.p[0] *= 3;
    int fi = -1;
    for (int i = 0; i < int(m.faces.size()); ++i)
      if (faceNormal(m, m.faces[i])[2] > 0.9) { fi = i; break; }   // the front face
    ASSERT_GE(fi, 0);
    int edge = -1;   // the front face edge that runs along X
    for (int j = 0; j < 4; ++j) {
      const Vec3& a = m.verts[m.faces[fi].v[j]].p, &b = m.verts[m.faces[fi].v[(j + 1) % 4]].p;
      if (std::abs(b[0] - a[0]) > std::abs(b[1] - a[1])) { edge = j; break; }
    }
    ASSERT_GE(edge, 0);
    auto ring = loopRing(m, fi, edge);
    ASSERT_TRUE(ring.has_value());
    loopCut(m, *ring, 2, 0);   // two belts: slabs along X
    t.ed.setModelText(serialize(m));
  };
  auto cutFrontRight = [](Fixture& t) {
    t.key("tab");
    t.ed.opDeselect();
    double x, y;
    t.at({{1.25, 0.42, 0.5}}, x, y);   // the front face of the +X slab, near its top edge (the belt around X)
    t.move(x, y);
    t.key("r", false, true);       // Ctrl+R: loop cut
    t.move(x + 1, y);
    t.click(x + 1, y);
    t.click(x + 1, y);
    EXPECT_FALSE(t.ed.dragging());
  };
  auto positionsOf = [&](Fixture& t) {
    std::set<PosKey> at;
    for (const auto& v : t.ed.mesh().verts) at.insert(keyOf(v.p));
    return at;
  };
  // how many vertices appeared past x0 (newBeyond) or before x0 (newBefore)
  auto newBeyond = [&](Fixture& t, const std::set<PosKey>& before, double x0) {
    int n = 0;
    for (const auto& v : t.ed.mesh().verts)
      if (!before.count(keyOf(v.p)) && v.p[0] > x0) ++n;
    return n;
  };
  auto newBefore = [&](Fixture& t, const std::set<PosKey>& before, double x0) {
    int n = 0;
    for (const auto& v : t.ed.mesh().verts)
      if (!before.count(keyOf(v.p)) && v.p[0] < x0) ++n;
    return n;
  };

  // without the mirror: new vertices only near the +X end
  Fixture plain;
  subdividedBox(plain);
  const auto beforePlain = positionsOf(plain);
  cutFrontRight(plain);
  EXPECT_GT(newBeyond(plain, beforePlain, 0.9), 0);
  EXPECT_EQ(0, newBefore(plain, beforePlain, -0.9));

  // with the X mirror on: the mirrored ring at the -X end is cut too
  Fixture t;
  subdividedBox(t);
  t.ed.runAction("mirA");   // X mirror
  ASSERT_TRUE(t.ed.mirrorOn());
  const auto before = positionsOf(t);
  cutFrontRight(t);
  EXPECT_GT(newBeyond(t, before, 0.9), 0);
  EXPECT_GT(newBefore(t, before, -0.9), 0);
}

TEST(Model3dEditor, NavigatesAndUsesNamedViews)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  const double yaw = t.ed.view().yaw;
  t.drag(100, 100, 160, 100, Button::Middle);
  EXPECT_NEAR(yaw - 60 * 0.012, t.ed.view().yaw, 1e-9);
  const double dist = t.ed.view().dist;
  t.ed.wheel(t.me(160, 120, Button::None), 0, -1);
  EXPECT_NEAR(dist / 1.15, t.ed.view().dist, 1e-9);
  // numpad 1: turns to the front view and ends orthographic
  t.key("1");
  int steps = 0;
  while (t.ed.stepViewTurn()) ++steps;
  EXPECT_EQ(9, steps);
  EXPECT_DOUBLE_EQ(0, t.ed.view().yaw);
  EXPECT_TRUE(t.ed.view().ortho);
  EXPECT_EQ("Front", t.ed.view().name);
  t.shot("editor_front");
  // orbiting leaves the automatic orthographic view
  t.drag(100, 100, 110, 100, Button::Middle);
  EXPECT_FALSE(t.ed.view().ortho);
  // Home frames the model
  t.key("home");
  EXPECT_NEAR(std::sqrt(3.0) / 2 * 2.6 + 0.3, t.ed.view().dist, 1e-9);
}

TEST(Model3dEditor, ReloadsTheModelAfterUndo)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  const std::string one = t.commits.back().text;
  t.ed.addPrimitive("Plane");
  EXPECT_EQ(7u, t.ed.mesh().faces.size());
  // the program undoes and gives the old text back
  const size_t n = t.commits.size();
  t.ed.setModelText(one);
  EXPECT_EQ(6u, t.ed.mesh().faces.size());
  EXPECT_EQ(n, t.commits.size());
  for (int fi : t.ed.selectedFaces()) EXPECT_LT(fi, 6);
}

TEST(Model3dEditor, AutoUVAsksToMoveTheTexture)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("u");
  ASSERT_FALSE(t.commits.empty());
  const Editor::Commit& c = t.commits.back();
  EXPECT_EQ("Auto UV", c.label);
  EXPECT_TRUE(c.remap);
  EXPECT_EQ(6u, c.oldUV.size());
}

TEST(Model3dEditor, GizmoMovesScalesAndNavigates)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.gizmo = GizmoMode::Move;
  t.shot("editor_gizmo_move");
  // the X arrow: from the center along the screen direction of +X
  double cx, cy, ex, ey;
  t.at({{0, 0, 0}}, cx, cy);
  t.at({{0.2, 0, 0}}, ex, ey);
  double dx = ex - cx, dy = ey - cy;
  const double l = std::sqrt(dx * dx + dy * dy);
  dx /= l;
  dy /= l;
  t.move(cx + dx * 40, cy + dy * 40);
  EXPECT_EQ("m0", t.ed.hotHandle());
  const size_t commits = t.commits.size();
  t.drag(cx + dx * 40, cy + dy * 40, cx + dx * 100, cy + dy * 100);
  EXPECT_EQ(commits + 1, t.commits.size());
  Vec3 c = centerOf(t.ed.mesh());
  EXPECT_GT(c[0], 0.2);
  EXPECT_DOUBLE_EQ(0, c[1]);
  EXPECT_DOUBLE_EQ(0, c[2]);

  // uniform scale: the circle in the middle
  t.ed.gizmo = GizmoMode::Scale;
  t.at(centerOf(t.ed.mesh()), cx, cy);
  t.paint();
  t.drag(cx + 10, cy, cx + 20, cy);
  Vec3 lo, hi;
  bounds(t.ed.mesh(), lo, hi);
  EXPECT_NEAR(1.125, hi[1] - lo[1], 1e-6);
  t.shot("editor_gizmo_scale");

  // right click while dragging a handle cancels
  const std::string before = t.ed.modelText();
  t.paint();
  t.ed.mouseDown(t.me(cx + 10, cy));
  t.ed.mouseMove(t.me(cx + 40, cy));
  EXPECT_NE(before, t.ed.modelText());
  t.ed.mouseDown(t.me(cx + 40, cy, Button::Right));
  t.ed.mouseUp(t.me(cx + 40, cy));
  EXPECT_EQ(before, t.ed.modelText());

  // the navigation gizmo: the Z ball turns to the top view
  bool found = false;
  for (int y = 0; y < 90 && !found; y += 2)
    for (int x = 220; x < 320 && !found; x += 2) {
      t.ed.mouseMove(t.me(x, y, Button::None));
      if (t.ed.hotHandle() == "navZ") {
        t.click(x, y);
        found = true;
      }
    }
  ASSERT_TRUE(found);
  while (t.ed.stepViewTurn()) { }
  EXPECT_EQ("Top", t.ed.view().name);
  t.shot("editor_top");
}

TEST(Model3dEditor, PlacesTheCursorWithShiftRightClick)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);   // on the top face
  t.click(x, y, Button::Right, true);
  EXPECT_NEAR(0, t.ed.cursor3d[0], 1e-9);
  EXPECT_NEAR(0.5, t.ed.cursor3d[1], 1e-9);
  EXPECT_NEAR(0, t.ed.cursor3d[2], 1e-9);
  // a new cube goes there
  t.ed.addPrimitive("Cube");
  Vec3 lo, hi;
  bounds(t.ed.mesh(), lo, hi);
  EXPECT_DOUBLE_EQ(1, hi[1]);
}

TEST(Model3dEditor, HeaderButtonsAndMenus)
{
  // a narrow view puts the buttons on more rows, all inside the view
  {
    Fixture narrow(320, 240);
    bool shading = false;
    for (const HeaderItem& it : narrow.ed.headerItems(nullptr)) {
      EXPECT_LE(it.x + it.w, 320) << it.id;
      if (it.id == "shading") {
        shading = true;
        EXPECT_GT(it.y, narrow.ed.headerItems(nullptr).front().y);
      }
    }
    EXPECT_TRUE(shading);
    EXPECT_GT(narrow.ed.headerH(), Editor::kHeaderH);
  }
  // a medium view keeps every button with shorter texts
  {
    Fixture medium(500, 360);
    bool shading = false;
    for (const HeaderItem& it : medium.ed.headerItems(nullptr)) {
      if (it.id == "shading") shading = true;
      if (it.id == "mode") { EXPECT_EQ("Object", it.text); }
      if (it.id == "orient") { EXPECT_EQ("G", it.text); }
    }
    EXPECT_TRUE(shading);
  }
  Fixture t(1000, 360);
  auto find = [&](const std::string& id) -> std::optional<HeaderItem> {
    for (const HeaderItem& it : t.ed.headerItems(nullptr))
      if (it.id == id) return it;
    return std::nullopt;
  };
  auto entry = [&](const std::string& menu, const std::string& id) -> std::optional<MenuEntry> {
    for (const MenuEntry& e : t.ed.menuItems(menu))
      if (e.id == id) return e;
    return std::nullopt;
  };
  ASSERT_TRUE(find("mode"));
  EXPECT_EQ("Object Mode", find("mode")->text);
  EXPECT_TRUE(find("mode")->menu);
  ASSERT_TRUE(find("object"));
  EXPECT_FALSE(find("mesh"));
  // the buttons do not overlap
  const std::vector<HeaderItem> items = t.ed.headerItems(nullptr);
  for (size_t i = 0; i < items.size(); ++i)
    for (size_t j = i + 1; j < items.size(); ++j) {
      const HeaderItem &a = items[i], &b = items[j];
      const bool overlap = a.x < b.x + b.w - 1 && b.x < a.x + a.w - 1 && a.y < b.y + b.h && b.y < a.y + a.h;
      EXPECT_FALSE(overlap) << a.id << " and " << b.id;
    }

  // Add menu: a cube
  ASSERT_TRUE(entry("add", "add:Cube"));
  const size_t commits = t.commits.size();
  EXPECT_TRUE(t.ed.runAction("add:Cube"));
  EXPECT_EQ(commits + 1, t.commits.size());
  EXPECT_EQ(8u, t.ed.mesh().verts.size());

  // the face button goes to Edit Mode
  EXPECT_TRUE(t.ed.runAction("face"));
  EXPECT_FALSE(t.ed.objectMode());
  EXPECT_EQ(SelectMode::Face, t.ed.selectMode());
  EXPECT_TRUE(find("face")->on);
  EXPECT_FALSE(find("vertex")->on);
  EXPECT_EQ("Edit Mode", find("mode")->text);
  ASSERT_TRUE(find("mesh"));
  // with a selection the Mesh menu can extrude
  t.ed.runAction("selectall");
  EXPECT_TRUE(entry("mesh", "extrude")->enabled);
  t.ed.runAction("deselect");
  EXPECT_FALSE(entry("mesh", "extrude")->enabled);

  // grid and snap
  EXPECT_TRUE(t.ed.runAction("grid:8"));
  EXPECT_DOUBLE_EQ(0.5, t.ed.grid);
  EXPECT_TRUE(entry("grid", "grid:8")->checked);
  EXPECT_EQ("Grid 8", find("grid")->text);
  const bool snap = t.ed.snap;
  t.ed.runAction("snap");
  EXPECT_NE(snap, t.ed.snap);
  EXPECT_EQ(t.ed.snap, find("snap")->on);

  // shading and x-ray
  t.ed.runAction("shade:wire");
  EXPECT_TRUE(t.ed.wireframe);
  EXPECT_EQ("Wireframe", find("shading")->text);
  t.ed.runAction("shade:solid");
  EXPECT_FALSE(t.ed.wireframe);
  // a shading picked from the menu shows at the next paint, without a click
  t.paint();
  const std::vector<uint32_t> solid = t.px;
  t.ed.runAction("shade:flat");
  t.paint();
  EXPECT_NE(solid, t.px);
  t.ed.runAction("shade:solid");
  t.paint();
  EXPECT_EQ(solid, t.px);
  t.ed.runAction("xray");
  EXPECT_TRUE(t.ed.xray);
  EXPECT_TRUE(entry("shading", "xray")->checked);
  t.ed.runAction("xray");

  // the floor: grid lines by default, a checkerboard on request; both drawn at the origin
  EXPECT_FALSE(t.ed.checkerFloor);
  EXPECT_TRUE(entry("shading", "floor:grid")->checked);
  t.ed.runAction("floor:checker");
  EXPECT_TRUE(t.ed.checkerFloor);
  EXPECT_TRUE(entry("shading", "floor:checker")->checked);
  t.paint();
  const std::vector<uint32_t> checker = t.px;
  t.ed.runAction("side:checker");
  EXPECT_FALSE(t.ed.checkerFloor);
  t.paint();
  EXPECT_NE(checker, t.px);

  // the gizmo bar: a click picks a tool, a second one turns it off
  t.ed.runAction("gz_rotate");
  EXPECT_EQ(GizmoMode::Rotate, t.ed.gizmo);
  EXPECT_TRUE(find("gz_rotate")->on);
  t.ed.runAction("gz_rotate");
  EXPECT_EQ(GizmoMode::Off, t.ed.gizmo);

  // the mode menu
  t.ed.runAction("objmode");
  EXPECT_TRUE(t.ed.objectMode());
  EXPECT_FALSE(t.ed.runAction("no-such-action"));
}

TEST(Model3dEditor, TransformOrientations)
{
  Fixture t(640, 360);
  t.ed.addPrimitive("Cube");
  auto near = [](const Vec3& a, const Vec3& b) {
    return std::abs(a[0] - b[0]) < 1e-6 && std::abs(a[1] - b[1]) < 1e-6 && std::abs(a[2] - b[2]) < 1e-6;
  };

  // the menu of the bar
  EXPECT_TRUE(t.ed.runAction("orient:normal"));
  EXPECT_EQ(Orientation::Normal, t.ed.orientation);
  bool shown = false;
  for (const HeaderItem& it : t.ed.headerItems(nullptr))
    if (it.id == "orient") shown = it.text == "Normal" || it.text == "N";
  EXPECT_TRUE(shown);

  // Normal: the face at +x has Z along +x, Y up and X along the model z
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Face);
  int fx = -1;
  for (int i = 0; i < int(t.ed.mesh().faces.size()); ++i)
    if (near(faceNormal(t.ed.mesh(), t.ed.mesh().faces[i]), {{1, 0, 0}})) fx = i;
  ASSERT_GE(fx, 0);
  t.ed.selectFaces({fx});
  const Axes n = t.ed.orientAxes(Orientation::Normal);
  EXPECT_TRUE(near(n[2], {{1, 0, 0}}));
  EXPECT_TRUE(near(n[1], {{0, 1, 0}}));
  EXPECT_TRUE(near(n[0], {{0, 0, 1}}));

  // G, X: Normal X; X again: Global X; X again: free
  t.move(320, 180);
  t.key("g");
  t.key("x");
  EXPECT_NE(std::string::npos, t.ed.message().find("Normal X")) << t.ed.message();
  t.move(400, 200);
  Vec3 c = faceCenter(t.ed.mesh(), t.ed.mesh().faces[fx]);
  EXPECT_NEAR(0.5, c[0], 1e-9);    // moved along the model z only
  EXPECT_NEAR(0, c[1], 1e-9);
  EXPECT_GT(std::abs(c[2]), 0.1);
  t.key("x");
  EXPECT_NE(std::string::npos, t.ed.message().find("Global X")) << t.ed.message();
  c = faceCenter(t.ed.mesh(), t.ed.mesh().faces[fx]);
  EXPECT_NEAR(0, c[2], 1e-9);
  t.key("x");
  EXPECT_EQ(std::string::npos, t.ed.message().find("Global X")) << t.ed.message();
  EXPECT_EQ(std::string::npos, t.ed.message().find("Normal X")) << t.ed.message();
  t.key("escape");

  // Cursor: turned 45 degrees around Z (up); a snapped move stays on the tilted axis
  t.ed.setObjectMode(true);
  t.ed.opSelectAll();
  t.ed.runAction("orient:cursor");
  t.ed.cursorRot = {{0, 0, 45}};
  const Axes a = t.ed.orientAxes(Orientation::Cursor);
  const double s = std::sqrt(0.5);
  EXPECT_NEAR(s, a[0][0], 1e-9);
  EXPECT_NEAR(0, a[0][1], 1e-9);
  EXPECT_NEAR(s, std::abs(a[0][2]), 1e-9);
  const Vec3 c0 = centerOf(t.ed.mesh());
  t.move(320, 180);
  t.key("g");
  t.key("x");
  t.move(420, 190);
  t.click(420, 190);
  const Vec3 c1 = centerOf(t.ed.mesh());
  const Vec3 mv{{c1[0] - c0[0], c1[1] - c0[1], c1[2] - c0[2]}};
  const Vec3 side = cross(mv, a[0]);
  EXPECT_NEAR(0, std::sqrt(dot(side, side)), 1e-4) << mv[0] << " " << mv[1] << " " << mv[2];
  const double steps = dot(mv, a[0]) / t.ed.grid;
  EXPECT_GT(std::abs(steps), 0.5);
  EXPECT_NEAR(steps, std::round(steps), 1e-4);

  // the gizmo follows the orientation
  t.ed.gizmo = GizmoMode::Move;
  double cx, cy, ex, ey;
  t.at(centerOf(t.ed.mesh()), cx, cy);
  const Vec3 gc = centerOf(t.ed.mesh());
  t.at({{gc[0] + a[0][0] * 0.2, gc[1] + a[0][1] * 0.2, gc[2] + a[0][2] * 0.2}}, ex, ey);
  double dx = ex - cx, dy = ey - cy;
  const double l = std::sqrt(dx * dx + dy * dy);
  dx /= l;
  dy /= l;
  t.paint();
  t.move(cx + dx * 40, cy + dy * 40);
  EXPECT_EQ("m0", t.ed.hotHandle());
  t.shot("editor_orient_cursor");

  // View: Z toward the viewer
  const Axes v = t.ed.orientAxes(Orientation::View);
  EXPECT_NEAR(0, dot(v[0], v[2]), 1e-9);
  EXPECT_NEAR(1, std::sqrt(dot(v[1], v[1])), 1e-9);
}

TEST(Model3dEditor, MirrorModeling)
{
  Fixture t(900, 360);
  t.ed.addPrimitive("Cube");
  auto findItem = [&](const std::string& id) -> std::optional<HeaderItem> {
    for (const HeaderItem& it : t.ed.headerItems(nullptr))
      if (it.id == id) return it;
    return std::nullopt;
  };
  // the buttons: X, Y, off; Z on its own; the offset only while on
  EXPECT_FALSE(findItem("miroff"));
  t.ed.runAction("mirA");
  EXPECT_EQ(0, t.ed.mirror.a);
  EXPECT_TRUE(findItem("mirA")->on);
  ASSERT_TRUE(findItem("miroff"));
  EXPECT_TRUE(findItem("miroff")->entry);
  t.ed.runAction("mirA");
  EXPECT_EQ(1, t.ed.mirror.a);
  EXPECT_EQ("Y", findItem("mirA")->text);
  t.ed.runAction("mirA");
  EXPECT_EQ(-1, t.ed.mirror.a);
  t.ed.runAction("mirZ");
  EXPECT_TRUE(t.ed.mirror.z);
  t.ed.numberAction("miroff", 8);          // 8/16 of a unit
  ASSERT_EQ(1u, t.ed.mirrorPlanes().size());
  EXPECT_EQ(1, t.ed.mirrorPlanes()[0].axis);
  EXPECT_DOUBLE_EQ(0.5, t.ed.mirrorPlanes()[0].c);
  t.ed.numberAction("miroff", 0);
  t.ed.runAction("mirZ");
  t.ed.runAction("mirA");                   // X at 0
  ASSERT_TRUE(t.ed.mirrorOn());

  // a moved vertex takes its mirror with it
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Vertex);
  int v = -1, w = -1;
  for (int i = 0; i < int(t.ed.mesh().verts.size()); ++i) {
    const Vec3& p = t.ed.mesh().verts[i].p;
    if (p[0] > 0 && p[1] > 0 && p[2] > 0) v = i;
    if (p[0] < 0 && p[1] > 0 && p[2] > 0) w = i;
  }
  ASSERT_GE(v, 0);
  ASSERT_GE(w, 0);
  t.ed.selectVerts({v});
  t.move(320, 180);
  t.key("g");
  t.key("z");
  t.move(320, 120);
  t.click(320, 120);
  const Vec3 pv = t.ed.mesh().verts[v].p, pw = t.ed.mesh().verts[w].p;
  EXPECT_GT(pv[1], 0.5);
  EXPECT_DOUBLE_EQ(pv[1], pw[1]);
  EXPECT_DOUBLE_EQ(-pv[0], pw[0]);
  EXPECT_DOUBLE_EQ(pv[2], pw[2]);
  t.shot("editor_mirror");

  // deleting the face at +x deletes the one at -x too
  t.key("z", false, true);   // (the program undoes; here: start from a new cube)
  Fixture u(640, 360);
  u.ed.addPrimitive("Cube");
  u.ed.runAction("mirA");
  u.ed.setObjectMode(false);
  u.ed.setSelectMode(SelectMode::Face);
  int fx = -1;
  for (int i = 0; i < int(u.ed.mesh().faces.size()); ++i)
    if (faceNormal(u.ed.mesh(), u.ed.mesh().faces[i])[0] > 0.9) fx = i;
  ASSERT_GE(fx, 0);
  u.ed.selectFaces({fx});
  u.ed.opDelete();
  EXPECT_EQ(4u, u.ed.mesh().faces.size());
  for (const Face& f : u.ed.mesh().faces) EXPECT_LT(std::abs(faceNormal(u.ed.mesh(), f)[0]), 0.5);

  // object mode: Shift+D and a move along X: the copy and the cube go to each side
  Fixture o(640, 360);
  o.ed.addPrimitive("Cube");
  o.ed.runAction("mirA");
  o.ed.opSelectAll();
  o.move(320, 180);
  o.key("d", true);
  EXPECT_TRUE(o.ed.dragging());
  o.key("x");
  o.move(420, 200);
  o.click(420, 200);
  EXPECT_EQ(16u, o.ed.mesh().verts.size());   // a symmetric cube is its own mirror
  Vec3 lo, hi;
  bounds(o.ed.mesh(), lo, hi);
  EXPECT_GT(hi[0], 0.6);
  EXPECT_DOUBLE_EQ(-lo[0], hi[0]);
}

// Mirror merge distance and clipping from the sidebar; bisect at the plane
TEST(Model3dEditor, MirrorMergeClipBisect)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.runAction("mirA");   // X mirror
  ASSERT_TRUE(t.ed.mirrorOn());
  t.ed.runAction("side:mirClip");
  EXPECT_TRUE(t.ed.mirror.clip);
  t.ed.sideSet("mirMerge", -1, 3.2);   // shown units (1/16): 3.2 = 0.2 model units
  EXPECT_NEAR(0.2, t.ed.mirror.merge, 1e-9);
  t.ed.runAction("side:mirClip");
  EXPECT_FALSE(t.ed.mirror.clip);

  // bisect at x=0 in Edit Mode: the -x half goes, the opening is filled
  t.ed.setObjectMode(false);
  t.ed.runAction("bisect");
  EXPECT_EQ(6u, t.ed.mesh().faces.size());
  for (const auto& v : t.ed.mesh().verts) EXPECT_GE(v.p[0], -1e-9);
  bool filled = false;
  for (const auto& f : t.ed.mesh().faces) {
    bool onPlane = !f.v.empty();
    for (int vi : f.v)
      if (std::fabs(t.ed.mesh().verts[size_t(vi)].p[0]) > 1e-9) onPlane = false;
    if (onPlane && f.v.size() >= 3) filled = true;
  }
  EXPECT_TRUE(filled);
}

TEST(Model3dEditor, KeepsTheViewSettings)
{
  Fixture t;
  t.ed.runAction("grid:8");
  t.ed.runAction("snap");
  t.ed.runAction("gz_scale");
  t.ed.runAction("orient:view");
  t.ed.runAction("pivot:cursor");
  t.ed.runAction("xray");
  t.ed.runAction("shade:wire");
  const auto s = t.ed.settings();
  EXPECT_EQ("cursor", s.at("pivot"));
  EXPECT_EQ("view", s.at("orientation"));

  Fixture u;
  u.ed.applySettings(s);
  EXPECT_DOUBLE_EQ(0.5, u.ed.grid);
  EXPECT_EQ(t.ed.snap, u.ed.snap);
  EXPECT_EQ(GizmoMode::Scale, u.ed.gizmo);
  EXPECT_EQ(Orientation::View, u.ed.orientation);
  EXPECT_EQ(PivotMode::Cursor, u.ed.pivot);
  EXPECT_TRUE(u.ed.xray);
  EXPECT_TRUE(u.ed.wireframe);
  EXPECT_EQ(s, u.ed.settings());
  // bad values are ignored
  u.ed.applySettings({{"grid", "-3"}, {"gizmo", "nope"}, {"orientation", "?"}});
  EXPECT_DOUBLE_EQ(0.5, u.ed.grid);
  EXPECT_EQ(GizmoMode::Scale, u.ed.gizmo);
  EXPECT_EQ(Orientation::View, u.ed.orientation);
}

TEST(Model3dEditor, BrushCursorOnTheModel)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.textured();
  t.paint();
  double x, y;
  t.at({{0.1, 0.5, 0.1}}, x, y);   // on the top face
  const int W = t.ed.width();
  // how far from the mouse the drawing changed (against the mouse away from the model)
  auto reach = [&](ToolAction a, int size) {
    t.ed.tool = a;
    t.ed.brushShape.x = -size / 2;
    t.ed.brushShape.y = -size / 2;
    t.ed.brushShape.w = t.ed.brushShape.h = size;
    t.ed.brushShape.round = true;
    t.ed.mouseMove(t.me(W - 40, t.ed.height() - 60));
    t.paint();
    const std::vector<uint32_t> plain = t.px;
    const bool redraw = t.ed.mouseMove(t.me(x, y));
    if (a != ToolAction::Model) EXPECT_TRUE(redraw);   // redraws while the mouse moves
    t.paint();
    double far = 0;
    for (int py = 0; py < t.ed.height(); ++py)
      for (int px = 0; px < W; ++px)
        if (t.px[size_t(py) * W + px] != plain[size_t(py) * W + px])
          far = std::max(far, std::hypot(px - x, py - y));
    return far;
  };
  // the cross: white at the point under the mouse
  const double crossOnly = reach(ToolAction::Fill, 1);
  EXPECT_GT(crossOnly, 2);
  EXPECT_LT(crossOnly, 12);
  int white = 0;
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx)
      if ((t.px[size_t(std::floor(y) + dy) * W + size_t(std::floor(x) + dx)] & 0xffffff) == 0xffffff) ++white;
  EXPECT_GT(white, 0);
  // the brush grows with its size, on the surface
  const double small = reach(ToolAction::Paint, 4), big = reach(ToolAction::Paint, 16);
  EXPECT_GT(big, small + 10);
  t.shot("editor_brush_cursor");
  // not drawn when the mouse is over the timeline (the model may be under it)
  t.ed.mouseMove(t.me(W - 40, t.ed.height() - 60));
  t.paint();
  const std::vector<uint32_t> away = t.px;
  t.ed.mouseMove(t.me(x, t.ed.height() - 25));
  t.paint();
  EXPECT_EQ(away, t.px);
  // nothing with the modeling tool
  EXPECT_EQ(0, reach(ToolAction::Model, 16));
}

TEST(Model3dEditor, SelectedEdgeIsShown)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Edge);
  t.ed.runAction("deselect");
  auto orange = [&] {
    t.paint();
    int n = 0;
    for (uint32_t c : t.px)
      if ((c & 0xffffff) == 0x28a0ffu) ++n;   // rgba(255, 160, 40)
    return n;
  };
  EXPECT_EQ(0, orange());
  // a click on the middle of the top front edge selects that edge alone
  double x, y;
  t.at({{0, 0.5, 0.5}}, x, y);
  t.click(x, y);
  EXPECT_EQ(2u, t.ed.selectedVerts().size());
  EXPECT_TRUE(t.ed.selectedFaces().empty() || t.ed.targetFaces().empty());
  EXPECT_GT(orange(), 20);
  t.shot("editor_edge_selected");
}

TEST(Model3dEditor, TimelineKeys)
{
  Fixture t(480, 360);
  t.ed.spriteFrames = 20;
  t.ed.addPrimitive("Cube");
  const int id = t.ed.activeObject();
  t.ed.insertKeys();   // keys only in Pose Mode
  EXPECT_EQ(0u, t.ed.model().anim.objs.count(id));
  t.ed.runAction("animmode:pose");
  t.ed.setFrame(2);
  t.ed.insertKeys();
  t.ed.setFrame(5);
  t.ed.insertKeys();
  t.ed.runAction("side:an.hideKey");   // a visibility key at 5 too
  auto objFrames = [&] {
    std::vector<int> fs;
    for (const AnimKey& k : t.ed.model().anim.objs.at(id).keys) fs.push_back(k.f);
    return fs;
  };
  auto visFrames = [&] {
    std::vector<int> fs;
    if (t.ed.model().anim.vis.count(id))
      for (const StepKey& k : t.ed.model().anim.vis.at(id)) fs.push_back(k.f);
    return fs;
  };
  ASSERT_EQ((std::vector<int>{2, 5}), objFrames());
  auto hasVis = [&](int f) {
    const std::vector<int> v = visFrames();
    return std::count(v.begin(), v.end(), f) > 0;
  };
  ASSERT_TRUE(hasVis(5));

  const double fw = t.ed.timelineFrameW();
  const double ty = 360 - Editor::kFootH - Editor::kTimelineH + Editor::kTlTopH + 6;
  auto fx = [&](int f) { return 8 + (f - 0.5) * fw; };
  // a click selects a key, Shift+click adds one
  t.click(fx(2), ty);
  EXPECT_EQ(std::set<int>{2}, t.ed.selectedKeyFrames());
  t.click(fx(5), ty, Button::Left, true);
  EXPECT_EQ((std::set<int>{2, 5}), t.ed.selectedKeyFrames());
  // dragging one moves them all, the visibility key with them
  const size_t c0 = t.commits.size();
  t.drag(fx(2), ty, fx(4), ty);
  EXPECT_EQ((std::vector<int>{4, 7}), objFrames());
  EXPECT_TRUE(hasVis(7));
  EXPECT_FALSE(hasVis(5));
  EXPECT_EQ((std::set<int>{4, 7}), t.ed.selectedKeyFrames());
  ASSERT_EQ(c0 + 1, t.commits.size());
  EXPECT_EQ("Move Keyframes", t.commits.back().label);
  EXPECT_EQ(4, t.ed.frame());
  // not before frame 1
  EXPECT_FALSE(t.ed.moveKeyFrames({4}, -5));

  // Ctrl+C over the timeline, Ctrl+V at frame 10
  t.move(fx(12), ty);
  t.key("c", false, true);
  EXPECT_TRUE(t.ed.hasCopiedKeys());
  t.ed.setFrame(10);
  t.key("v", false, true);
  EXPECT_EQ((std::vector<int>{4, 7, 10, 13}), objFrames());
  EXPECT_TRUE(hasVis(13));
  EXPECT_EQ("Paste Keyframes", t.commits.back().label);
  EXPECT_EQ((std::set<int>{10, 13}), t.ed.selectedKeyFrames());
  // the pasted keys keep their values
  const auto& ks = t.ed.model().anim.objs.at(id).keys;
  EXPECT_EQ(ks[0].v, ks[2].v);

  // a right click: the keys' menu
  t.ed.mouseDown(t.me(fx(10), ty, Button::Right));
  t.ed.mouseUp(t.me(fx(10), ty, Button::Right));
  EXPECT_EQ("tlkeys", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  bool paste = false;
  for (const MenuEntry& e : t.ed.menuItems("tlkeys"))
    if (e.id == "tlk:paste") paste = e.enabled;
  EXPECT_TRUE(paste);
  t.ed.runAction("tlk:delete");
  EXPECT_EQ((std::vector<int>{4, 7}), objFrames());
  EXPECT_TRUE(t.ed.selectedKeyFrames().empty());

  // X over the timeline with nothing selected: the keys of the current frame
  t.ed.setFrame(7);
  t.move(fx(12), ty);
  t.key("x");
  EXPECT_EQ((std::vector<int>{4}), objFrames());
  EXPECT_FALSE(t.ed.model().faces.empty());   // X deleted keys, not the model
  // Ctrl+A over the timeline selects every key shown
  t.key("a", false, true);
  EXPECT_TRUE(t.ed.selectedKeyFrames().count(4));
  EXPECT_EQ(7, t.ed.frame());
}

TEST(Model3dEditor, Expressions)
{
  Fixture t(480, 720);
  t.ed.spriteFrames = 10;
  t.ed.addPrimitive("Cube");
  t.textured();
  t.ed.sideOpen = true;
  t.ed.sideTab = "face";
  auto rows = [&](SideItem::Kind k, const std::string& id = "") {
    std::vector<SideItem> out;
    for (const SideItem& it : t.ed.sideItems())
      if (it.kind == k && (id.empty() || it.id == id)) out.push_back(it);
    return out;
  };
  // no expression yet: the steps and the button
  EXPECT_GE(rows(SideItem::Info).size(), 5u);
  EXPECT_EQ(1u, rows(SideItem::Button, "an.newExpr").size());
  EXPECT_TRUE(rows(SideItem::Cells).empty());
  // in Object Mode it asks for faces
  t.ed.runAction("side:an.newExpr");
  EXPECT_TRUE(t.ed.model().anim.slots.empty());

  // Edit Mode: the top face becomes an expression of 4 cells in a row
  t.ed.setObjectMode(false);
  int top = -1;
  for (int fi = 0; fi < int(t.ed.mesh().faces.size()); ++fi)
    if (faceNormal(t.ed.mesh(), t.ed.mesh().faces[fi])[1] > 0.9) top = fi;
  ASSERT_GE(top, 0);
  t.ed.selectFaces({top});
  t.ed.runAction("side:an.newExpr");
  ASSERT_EQ(1u, t.ed.model().anim.slots.size());
  const ExprSlot* sl = &t.ed.model().anim.slots[0];
  ASSERT_EQ(4u, sl->cells.size());
  const double w = sl->w, h = sl->h;
  EXPECT_DOUBLE_EQ(16, w);
  EXPECT_DOUBLE_EQ(3 * w, sl->cells[3][0]);
  EXPECT_EQ(4, slotColumns(*sl));
  // the picker: rows of 3 thumbnails
  std::vector<SideItem> cells = rows(SideItem::Cells);
  ASSERT_EQ(2u, cells.size());
  EXPECT_EQ(1, cells[0].index);
  EXPECT_EQ(3, cells[0].count);
  EXPECT_EQ(4, cells[1].index);
  EXPECT_EQ(1, cells[1].count);
  EXPECT_EQ(1, cells[0].current);
  int bx, by, bw, bh;
  t.ed.cellBox(cells[0], 1, bx, by, bw, bh);
  EXPECT_EQ(2, t.ed.cellAt(cells[0], bx + bw / 2, by + bh / 2));
  EXPECT_EQ(0, t.ed.cellAt(cells[1], bx + bw / 2, by + bh / 2));
  std::vector<uint32_t> thumb;
  ASSERT_TRUE(t.ed.cellThumbnail(1, 2, 24, 24, thumb));
  EXPECT_EQ(24u * 24u, thumb.size());

  // the grid: 2 columns, so 2 rows of 2
  t.ed.sideSet("an.cellCols", -1, 2);
  sl = &t.ed.model().anim.slots[0];
  ASSERT_EQ(4u, sl->cells.size());
  EXPECT_DOUBLE_EQ(w, sl->cells[1][0]);
  EXPECT_DOUBLE_EQ(0, sl->cells[2][0]);
  EXPECT_DOUBLE_EQ(h, sl->cells[2][1]);
  t.ed.sideSet("an.cellCount", -1, 6);
  EXPECT_EQ(6u, t.ed.model().anim.slots[0].cells.size());
  EXPECT_EQ(2, slotColumns(t.ed.model().anim.slots[0]));
  t.ed.sideSet("an.cellW", -1, 20);
  EXPECT_DOUBLE_EQ(20, t.ed.model().anim.slots[0].cells[1][0]);
  t.ed.sideSet("an.cellW", -1, w);
  // the UV view shows the cells with the Face tab
  t.ed.uvResize(300, 300);
  std::vector<uint32_t> uvpx;
  t.ed.uvPaint(uvpx);

  // a click on a cell at frame 3: a step key, and Pose Mode to see it
  t.ed.setObjectMode(true);
  t.ed.setFrame(3);
  const size_t c0 = t.commits.size();
  t.ed.runAction("side:an.pickCell:2");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);
  EXPECT_EQ(2, slotCell(t.ed.model(), 1, 3));
  EXPECT_EQ(1, slotCell(t.ed.model(), 1, 2));
  ASSERT_GT(t.commits.size(), c0);
  EXPECT_EQ("Expression Cell", t.commits[c0].label);
  // the posed face shows the drawing one cell to the right
  EXPECT_DOUBLE_EQ(t.ed.model().faces[top].uv[0].u + w, t.ed.mesh().faces[top].uv[0].u);
  EXPECT_EQ(2, rows(SideItem::Cells)[0].current);
  // its keys are in the timeline
  const std::vector<int> fs = t.ed.keyFramesShown();
  EXPECT_TRUE(std::count(fs.begin(), fs.end(), 1));
  EXPECT_TRUE(std::count(fs.begin(), fs.end(), 3));
  // next / previous cell
  t.ed.runAction("side:an.nextCell");
  EXPECT_EQ(3, slotCell(t.ed.model(), 1, 3));
  t.ed.runAction("side:an.prevCell");
  t.ed.runAction("side:an.prevCell");
  EXPECT_EQ(1, slotCell(t.ed.model(), 1, 3));
  t.ed.runAction("side:an.prevCell");
  EXPECT_EQ(6, slotCell(t.ed.model(), 1, 3));   // wraps around
  // painting the expression's faces with Auto Keying: shared drawings, no object keyframe
  std::vector<PaintEvent> events;
  t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  t.ed.autoKey = true;
  t.ed.tool = ToolAction::Paint;
  t.paint();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);
  t.ed.mouseDown(t.me(x, y));
  t.ed.mouseUp(t.me(x, y));
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(PaintEvent::Begin, events[0].kind);
  EXPECT_TRUE(events[0].atlas);
  EXPECT_TRUE(t.ed.model().anim.objs.empty());
  t.ed.autoKey = false;
  // Alt+I at frame 3 takes the expression key away
  t.ed.deleteKeys();
  EXPECT_EQ(1u, t.ed.model().anim.slots[0].keys.size());
  EXPECT_EQ(1, slotCell(t.ed.model(), 1, 3));
  // Select Its Faces: back to Edit Mode with the face
  t.ed.runAction("side:an.selExpr");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::None);
  EXPECT_FALSE(t.ed.objectMode());
  EXPECT_EQ(std::set<int>{top}, t.ed.selectedFaces());
}

TEST(Model3dEditor, ExpressionCellsStartAsCopies)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.setObjectMode(false);
  int top = -1;
  for (int fi = 0; fi < int(t.ed.mesh().faces.size()); ++fi)
    if (faceNormal(t.ed.mesh(), t.ed.mesh().faces[fi])[1] > 0.9) top = fi;
  ASSERT_GE(top, 0);
  // a texture with only the top face drawn (red), the rest transparent
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (const UV& uv : t.ed.model().faces[top].uv) {
    lo[0] = std::min(lo[0], uv.u), lo[1] = std::min(lo[1], uv.v);
    hi[0] = std::max(hi[0], uv.u), hi[1] = std::max(hi[1], uv.v);
  }
  const int x0 = int(lo[0]), y0 = int(lo[1]), fw = int(hi[0] - lo[0]), fh = int(hi[1] - lo[1]);
  const int tw = x0 + 8 * fw, th = y0 + 4 * fh;   // room for 8 cells in a row
  std::vector<uint32_t> tex(size_t(tw) * th, 0);
  for (int y = y0; y < y0 + fh; ++y)
    for (int x = x0; x < x0 + fw; ++x) tex[size_t(y) * tw + x] = 0xff0000ffu;
  // cell 3 has a drawing already: it is kept
  tex[size_t(y0) * tw + x0 + 2 * fw] = 0xff00ff00u;
  t.textured(tex, tw, th);
  std::vector<PaintEvent> events;
  t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  auto center = [&](int cell) {
    std::vector<uint32_t> px;
    EXPECT_TRUE(t.ed.cellThumbnail(1, cell, 20, 20, px));
    return px.empty() ? 0u : px[10 * 20 + 10];
  };

  t.ed.selectFaces({top});
  t.ed.runAction("side:an.newExpr");
  ASSERT_EQ(1u, t.ed.model().anim.slots.size());
  // one copy: the drawing onto the empty cells 2 and 4
  ASSERT_EQ(1u, events.size());
  EXPECT_EQ(PaintEvent::Copy, events[0].kind);
  EXPECT_TRUE(events[0].atlas);
  EXPECT_EQ(fw, events[0].w);
  EXPECT_EQ(fh, events[0].h);
  ASSERT_EQ(3u, events[0].texels.size());
  EXPECT_EQ(x0, events[0].texels[0].x);
  EXPECT_EQ(y0, events[0].texels[0].y);
  EXPECT_EQ(x0 + fw, events[0].texels[1].x);
  EXPECT_EQ(x0 + 3 * fw, events[0].texels[2].x);
  // the thumbnails show it at once
  EXPECT_EQ(center(1), center(2));
  EXPECT_EQ(center(1), center(4));
  EXPECT_NE(0u, center(1));

  // more cells: the new ones are copies too
  events.clear();
  t.ed.sideOpen = true;
  t.ed.sideTab = "face";
  t.ed.sideSet("an.cellCount", -1, 6);
  ASSERT_EQ(1u, events.size());
  ASSERT_EQ(3u, events[0].texels.size());
  // 4 columns: cells 5 and 6 start the second row
  EXPECT_EQ(x0, events[0].texels[1].x);
  EXPECT_EQ(y0 + fh, events[0].texels[1].y);
  EXPECT_EQ(x0 + fw, events[0].texels[2].x);

  // Copy to Next Cell: the shown cell onto the next one (even one with a drawing), shown from here
  bool button = false;
  for (const SideItem& it : t.ed.sideItems()) button |= it.kind == SideItem::Button && it.id == "an.copyNext";
  EXPECT_TRUE(button);
  t.ed.setMatTexel(1, x0 + fw + 1, y0 + 1, 0xffff0000u);   // a change painted on cell 2
  t.ed.spriteFrames = 10;
  t.ed.setFrame(5);
  t.ed.runAction("side:an.pickCell:2");
  events.clear();
  t.ed.runAction("side:an.copyNext");
  ASSERT_EQ(1u, events.size());
  ASSERT_EQ(2u, events[0].texels.size());
  EXPECT_EQ(x0 + fw, events[0].texels[0].x);
  EXPECT_EQ(x0 + 2 * fw, events[0].texels[1].x);
  EXPECT_EQ(3, slotCell(t.ed.model(), 1, 5));
  EXPECT_EQ(1, slotCell(t.ed.model(), 1, 4));
  std::vector<uint32_t> a, b;
  t.ed.cellThumbnail(1, 2, 20, 20, a);
  t.ed.cellThumbnail(1, 3, 20, 20, b);
  EXPECT_EQ(a, b);
}

TEST(Model3dEditor, PaintingMakesTheObjectActive)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  const int a = t.ed.activeObject();
  t.ed.cursor3d = {{3, 0, 0}};
  t.ed.addPrimitive("Cube");
  const int b = t.ed.activeObject();
  ASSERT_NE(a, b);
  t.textured();
  EXPECT_EQ(std::set<int>{b}, t.ed.selectedObjects());
  t.ed.tool = ToolAction::Paint;
  std::vector<PaintEvent> events;
  t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  t.paint();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);   // the top of the first cube
  // only the selected object takes paint: the first cube is left alone
  t.ed.mouseDown(t.me(x, y));
  t.ed.mouseUp(t.me(x, y));
  EXPECT_TRUE(events.empty());
  EXPECT_EQ(b, t.ed.activeObject());
  EXPECT_EQ(std::set<int>{b}, t.ed.selectedObjects());
  // the selected cube is outlined while painting
  auto blackWhite = [&] {   // around the first cube (not the bars)
    t.paint();
    int n = 0;
    for (int py = 50; py < 190; ++py)
      for (int px = 90; px < 230; ++px) {
        const uint32_t c = t.px[size_t(py) * 320 + px] & 0xffffff;
        if (c == 0 || c == 0xffffff) ++n;
      }
    return n;
  };
  // with nothing selected, painting picks the object
  t.ed.opDeselect();
  const int plain = blackWhite();
  t.ed.mouseDown(t.me(x, y));
  t.ed.mouseUp(t.me(x, y));
  EXPECT_FALSE(events.empty());
  EXPECT_EQ(a, t.ed.activeObject());
  // the cube being painted is outlined
  const int outlined = blackWhite();
  EXPECT_TRUE(outlined - plain > 30) << outlined << " " << plain;
  t.shot("editor_paint_outlined");
  EXPECT_EQ(std::set<int>{a}, t.ed.selectedObjects());
  EXPECT_EQ(0u, t.ed.model().anim.objs.count(a));   // no Auto Keying: no keyframe

  // with Auto Keying, the keyframe is there as soon as the stroke ends
  t.ed.spriteFrames = 10;
  t.ed.autoKey = true;
  t.ed.runAction("animmode:pose");
  t.ed.setFrame(4);
  t.paint();
  const size_t c0 = t.commits.size();
  t.ed.mouseDown(t.me(x, y));
  t.ed.mouseMove(t.me(x + 4, y));
  EXPECT_EQ(0u, t.ed.model().anim.objs.count(a));   // not while painting
  t.ed.mouseUp(t.me(x + 4, y));
  ASSERT_EQ(1u, t.ed.model().anim.objs.count(a));
  ASSERT_EQ(1u, t.ed.model().anim.objs.at(a).keys.size());
  EXPECT_EQ(4, t.ed.model().anim.objs.at(a).keys[0].f);
  ASSERT_EQ(c0 + 1, t.commits.size());
  EXPECT_EQ("Insert Keyframe", t.commits.back().label);
  EXPECT_EQ(0u, t.ed.model().anim.objs.count(b));
}

TEST(Model3dEditor, PaintsOnTheModel)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.textured();
  t.ed.tool = ToolAction::Paint;
  std::vector<PaintEvent> events;
  t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  t.paint();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);   // the middle of the top face
  t.ed.mouseDown(t.me(x, y));
  ASSERT_GE(events.size(), 2u);
  EXPECT_EQ(PaintEvent::Begin, events[0].kind);
  EXPECT_EQ(PaintEvent::Stamp, events[1].kind);
  ASSERT_EQ(1u, events[1].texels.size());
  const Texel first = events[1].texels[0];
  ASSERT_GE(first.face, 0);
  EXPECT_GT(faceNormal(t.ed.mesh(), t.ed.mesh().faces[first.face])[1], 0.9);
  // the texel is inside the UVs of that face
  const std::set<std::pair<int, int>> cover = t.ed.coverTexels({first.face});
  EXPECT_EQ(256u, cover.size());      // 16 x 16 texels for a face of 1 x 1
  EXPECT_TRUE(cover.count({first.x, first.y}));
  // a drag stamps each texel once
  t.ed.mouseMove(t.me(x + 30, y));
  std::set<std::pair<int, int>> seen;
  size_t stamps = 0;
  for (const PaintEvent& e : events)
    if (e.kind == PaintEvent::Stamp)
      for (const Texel& tx : e.texels) {
        seen.insert({tx.x, tx.y});
        ++stamps;
      }
  EXPECT_GT(seen.size(), 3u);
  EXPECT_EQ(seen.size(), stamps);
  t.ed.mouseUp(t.me(x + 30, y));
  EXPECT_EQ(PaintEvent::End, events.back().kind);
  EXPECT_FALSE(t.ed.dragging());
  // the preview shows the painted texel
  t.ed.setMatTexel(1, first.x, first.y, 0xff0000ff);
  t.ed.shading = false;
  t.paint();
  EXPECT_EQ(0xff0000ffu, t.ed.buffer().col[size_t(y / t.ed.pixelSize()) * t.ed.buffer().w + size_t(x / t.ed.pixelSize())] | 0xff000000u);

  // the mirror paints the other side too
  t.ed.shading = true;
  t.ed.runAction("mirA");
  events.clear();
  double sx, sy;
  t.at({{0.3, 0.5, 0.1}}, sx, sy);
  t.ed.mouseDown(t.me(sx, sy));
  t.ed.mouseUp(t.me(sx, sy));
  ASSERT_GE(events.size(), 2u);
  ASSERT_EQ(2u, events[1].texels.size());
  EXPECT_NE(events[1].texels[0].x, events[1].texels[1].x);
  EXPECT_EQ(events[1].texels[0].y, events[1].texels[1].y);
  t.ed.runAction("mirA");
  t.ed.runAction("mirA");

  // pick: the color of the texture there
  t.ed.tool = ToolAction::Pick;
  events.clear();
  t.ed.mouseDown(t.me(x, y, Button::Right));
  ASSERT_EQ(1u, events.size());
  EXPECT_EQ(PaintEvent::Pick, events[0].kind);
  EXPECT_TRUE(events[0].secondary);
  EXPECT_EQ(0xff0000ffu, events[0].color);

  // fill: from one texel, the same color inside the face
  t.ed.tool = ToolAction::Fill;
  events.clear();
  t.at({{0.2, 0.5, 0.2}}, x, y);
  t.ed.mouseDown(t.me(x, y));
  ASSERT_EQ(1u, events.size());
  EXPECT_EQ(PaintEvent::Fill, events[0].kind);
  ASSERT_EQ(1u, events[0].texels.size());
  const Texel s = events[0].texels[0];
  const int tw = t.ed.textureWidth();
  std::vector<uint32_t> img(size_t(tw) * t.ed.textureHeight());
  for (int yy = 0; yy < t.ed.textureHeight(); ++yy)
    for (int xx = 0; xx < tw; ++xx) img[size_t(yy) * tw + xx] = ((xx / 8 + yy / 8) % 2) ? 1 : 2;
  const auto area = t.ed.fillTexels([&](int xx, int yy) { return img[size_t(yy) * tw + xx]; }, s);
  EXPECT_GT(area.size(), 0u);
  EXPECT_LE(area.size(), 64u);       // one square of the checkerboard at most
  for (const auto& p : area) {
    EXPECT_EQ(img[size_t(s.y) * tw + s.x], img[size_t(p.second) * tw + p.first]);
    EXPECT_TRUE(cover.count(p) || t.ed.coverTexels({s.face}).count(p));
  }
  // Edit Mode with a face selected: the whole face
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.selectFaces({first.face});
  events.clear();
  t.ed.mouseDown(t.me(x, y));
  ASSERT_EQ(1u, events.size());
  EXPECT_EQ(256u, events[0].texels.size());
}

TEST(Model3dEditor, UVEditing)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.textured();
  Editor& ed = t.ed;
  ed.uvResize(320, 240);
  EXPECT_NEAR(double(240 - 20 - Editor::kHeaderH) / 64, ed.uvZoom(), 1e-9);
  double u, v, x, y;
  ed.uvToScreen(10, 20, x, y);
  ed.screenToUV(x, y, u, v);
  EXPECT_NEAR(10, u, 1e-9);
  EXPECT_NEAR(20, v, 1e-9);
  std::vector<uint32_t> px;
  ed.uvPaint(px);
  ASSERT_EQ(320u * 240u, px.size());

  // face mode: a click selects the face under it, a drag moves its UVs in whole texels
  ed.setObjectMode(false);
  ed.setSelectMode(SelectMode::Face);
  ed.opDeselect();
  const Face& f0 = ed.mesh().faces[0];
  double cu = 0, cv = 0;
  for (const UV& p : f0.uv) {
    cu += p.u / f0.uv.size();
    cv += p.v / f0.uv.size();
  }
  ed.uvToScreen(cu, cv, x, y);
  const size_t commits = t.commits.size();
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseUp(t.me(x, y));
  EXPECT_EQ(std::set<int>{0}, ed.selectedFaces());
  EXPECT_EQ(commits, t.commits.size());
  const std::vector<UV> before = ed.mesh().faces[0].uv;
  const double z = ed.uvZoom();
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseMove(t.me(x + 3 * z + 1, y - 2 * z));
  ed.uvMouseUp(t.me(x + 3 * z + 1, y - 2 * z));
  EXPECT_EQ(commits + 1, t.commits.size());
  for (size_t k = 0; k < before.size(); ++k) {
    EXPECT_DOUBLE_EQ(before[k].u + 3, ed.mesh().faces[0].uv[k].u);
    EXPECT_DOUBLE_EQ(before[k].v - 2, ed.mesh().faces[0].uv[k].v);
  }
  t.paint();
  ed.uvPaint(px);
  savePNG("editor_uv", px, 320, 240);

  // Esc cancels a move
  ed.uvMouseDown(t.me(x + 3 * z, y - 2 * z));
  ed.uvMouseMove(t.me(x + 10 * z, y));
  ed.uvKeyDown({"escape", false, {}});
  EXPECT_FALSE(ed.uvDragging());
  EXPECT_DOUBLE_EQ(before[0].u + 3, ed.mesh().faces[0].uv[0].u);

  // vertex mode: a click near a corner takes the corners at the same place
  ed.setSelectMode(SelectMode::Vertex);
  const UV c = ed.mesh().faces[0].uv[0];
  ed.uvToScreen(c.u, c.v, x, y);
  ed.uvMouseDown(t.me(x + 2, y + 1));
  ed.uvMouseUp(t.me(x + 2, y + 1));
  ASSERT_FALSE(ed.uvSelection().empty());
  for (const auto& s : ed.uvSelection()) {
    EXPECT_DOUBLE_EQ(c.u, ed.mesh().faces[s.first].uv[s.second].u);
    EXPECT_DOUBLE_EQ(c.v, ed.mesh().faces[s.first].uv[s.second].v);
  }
  // a box over the whole texture takes every corner
  ed.uvToScreen(-1, -1, x, y);
  double x2, y2;
  ed.uvToScreen(65, 65, x2, y2);
  ed.uvMouseDown(t.me(std::max(0.0, x), std::max(0.0, y)));
  ed.uvMouseMove(t.me(x2, y2));
  ed.uvMouseUp(t.me(x2, y2));
  EXPECT_EQ(24u, ed.uvSelection().size());

  // pan with the right button, zoom around the mouse
  const double zz = ed.uvZoom();
  ed.screenToUV(100, 100, u, v);
  ed.uvWheel(t.me(100, 100, Button::None), 0, -1);
  EXPECT_GT(ed.uvZoom(), zz);
  double u2, v2;
  ed.screenToUV(100, 100, u2, v2);
  EXPECT_NEAR(u, u2, 1e-9);
  EXPECT_NEAR(v, v2, 1e-9);
  ed.uvMouseDown(t.me(100, 100, Button::Right));
  ed.uvMouseMove(t.me(140, 100, Button::Right));
  ed.uvMouseUp(t.me(140, 100, Button::Right));
  ed.screenToUV(140, 100, u2, v2);
  EXPECT_NEAR(u, u2, 1e-9);

  // painting: the texel under the mouse
  ed.uvFit();
  ed.tool = ToolAction::Paint;
  std::vector<PaintEvent> events;
  ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  ed.uvToScreen(5.5, 7.5, x, y);
  // not where painting is not allowed (UV mode in the program): the pencil changes nothing
  ed.uvPaintAllowed = false;
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseMove(t.me(x + 4 * ed.uvZoom(), y));
  ed.uvMouseUp(t.me(x + 4 * ed.uvZoom(), y));
  EXPECT_TRUE(events.empty());
  EXPECT_NE(std::string::npos, ed.message().find("Paint mode"));
  ed.tool = ToolAction::Erase;
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseUp(t.me(x, y));
  ed.tool = ToolAction::Fill;
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseUp(t.me(x, y));
  EXPECT_TRUE(events.empty());
  // the eyedropper still picks
  ed.tool = ToolAction::Pick;
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseUp(t.me(x, y));
  ASSERT_EQ(1u, events.size());
  EXPECT_EQ(PaintEvent::Pick, events[0].kind);
  events.clear();
  ed.uvPaintAllowed = true;
  ed.tool = ToolAction::Paint;
  ed.uvMouseDown(t.me(x, y));
  ed.uvMouseMove(t.me(x + 4 * ed.uvZoom(), y));
  ed.uvMouseUp(t.me(x + 4 * ed.uvZoom(), y));
  ASSERT_GE(events.size(), 3u);
  EXPECT_EQ(PaintEvent::Begin, events[0].kind);
  ASSERT_EQ(1u, events[1].texels.size());
  EXPECT_EQ(5, events[1].texels[0].x);
  EXPECT_EQ(7, events[1].texels[0].y);
  EXPECT_EQ(4u, events[2].texels.size());
  EXPECT_EQ(PaintEvent::End, events.back().kind);
}

TEST(Model3dEditor, Sidebar)
{
  Fixture t;
  t.ed.resize(800, 600);
  // closed: only the handle; N opens it on the Item tab
  t.ed.sideOpen = false;
  auto items = t.ed.sideItems();
  ASSERT_EQ(1u, items.size());
  EXPECT_EQ(SideItem::Handle, items[0].kind);
  t.ed.runAction("side:open");
  EXPECT_TRUE(t.ed.sideOpen);
  t.ed.addPrimitive("Cube");
  const size_t before = t.commits.size();
  items = t.ed.sideItems();
  auto find = [&](const std::string& id, int index) -> const SideItem* {
    for (const SideItem& it : items)
      if (it.id == id && it.index == index) return &it;
    return nullptr;
  };
  ASSERT_TRUE(find("loc", 0));
  ASSERT_TRUE(find("dim", 2));
  ASSERT_TRUE(find("name", -1));
  EXPECT_TRUE(t.ed.sideContains(find("loc", 0)->x + 2, find("loc", 0)->y + 2));
  EXPECT_FALSE(t.ed.sideContains(10, 300));

  // a dragged number counts once, as one undo step
  const double x0 = t.ed.sideValue("loc", 0);
  t.ed.sideBeginEdit();
  t.ed.sideSet("loc", 0, x0 + 0.5);
  t.ed.sideSet("loc", 0, x0 + 1.0);
  t.ed.sideEndEdit();
  EXPECT_NEAR(x0 + 1.0, t.ed.sideValue("loc", 0), 1e-6);
  ASSERT_EQ(before + 1, t.commits.size());
  EXPECT_EQ("Location", t.commits.back().label);

  // typed dimension (Z is the model's up axis)
  const double z = t.ed.sideValue("dim", 2);
  t.ed.sideSet("dim", 2, z * 2);
  EXPECT_NEAR(z * 2, t.ed.sideValue("dim", 2), 1e-4);
  EXPECT_EQ("Dimensions", t.commits.back().label);

  // rename the object
  t.ed.sideSetText("name", "Box");
  EXPECT_EQ("Box", t.ed.sideText("name"));
  EXPECT_EQ("Rename Object", t.commits.back().label);

  // Tool and View tabs: choices and numbers
  t.ed.runAction("sidetab:tool");
  items = t.ed.sideItems();
  ASSERT_TRUE(find("orient", -1));
  t.ed.runAction("set:gizmo=rotate");
  EXPECT_EQ(GizmoMode::Rotate, t.ed.gizmo);
  t.ed.sideSet("grid", -1, 8);
  EXPECT_DOUBLE_EQ(0.5, t.ed.grid);
  t.ed.runAction("sidetab:view");
  items = t.ed.sideItems();
  ASSERT_TRUE(find("lens", -1));
  t.ed.sideSet("lens", -1, 35);
  t.ed.sideSet("cur", 2, 1.25);
  EXPECT_DOUBLE_EQ(1.25, t.ed.cursor3d[1]);
  t.ed.runAction("side:curReset");
  EXPECT_DOUBLE_EQ(0, t.ed.cursor3d[1]);
  t.paint();
  t.shot("editor_sidebar");

  // the sidebar and its tab are kept with the view settings
  const auto s = t.ed.settings();
  Fixture u;
  u.ed.applySettings(s);
  EXPECT_TRUE(u.ed.sideOpen);
  EXPECT_EQ("view", u.ed.sideTab);
  EXPECT_EQ(s, u.ed.settings());
}

TEST(Model3dEditor, Outliner)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.addPrimitive("Cone");
  t.ed.addPrimitive("Sphere");
  Outliner ol(t.ed);
  ol.resize(240, 300);
  auto rows = ol.rows();
  // Scene, then the objects by name
  ASSERT_EQ(4u, rows.size());
  EXPECT_EQ("Scene", rows[0].name);
  EXPECT_EQ("Cone", rows[1].name);
  EXPECT_EQ("Cube", rows[2].name);
  EXPECT_EQ("Sphere", rows[3].name);
  EXPECT_TRUE(rows[1].toggles);
  EXPECT_EQ(3u, ol.toggleKinds().size());   // wide: arrow, eye and camera
  const int cone = rows[1].id, cube = rows[2].id, sphere = rows[3].id;
  // the last object added is the active one, as in the 3D view
  EXPECT_TRUE(rows[3].active);

  // click selects in the 3D view; Ctrl adds; Shift selects a range
  auto rowY = [&](const std::string& name) {
    for (const OutlinerRow& r : ol.rows())
      if (r.name == name) return r.y + 5.0;
    return -100.0;
  };
  auto me = [&](double y, bool ctrl = false, bool shift = false) {
    MouseEvent e;
    e.x = 60;
    e.y = y;
    e.button = Button::Left;
    e.mods.ctrl = ctrl;
    e.mods.shift = shift;
    return e;
  };
  ol.mouseDown(me(rowY("Cube")));
  EXPECT_EQ(std::set<int>{cube}, t.ed.selectedObjects());
  EXPECT_EQ(cube, t.ed.activeObject());
  ol.mouseDown(me(rowY("Sphere"), true));
  EXPECT_EQ((std::set<int>{cube, sphere}), t.ed.selectedObjects());
  ol.mouseDown(me(rowY("Cone")));
  ol.mouseDown(me(rowY("Sphere"), false, true));
  EXPECT_EQ(3u, t.ed.selectedObjects().size());
  // empty space deselects; a box selects rows
  ol.mouseDown(me(250));
  ol.mouseUp(me(250));
  EXPECT_TRUE(t.ed.selectedObjects().empty());
  MouseEvent b = me(rowY("Cone") - 2);
  b.x = 200;
  ol.mouseDown(me(250));
  ol.mouseMove(me(rowY("Cube")));
  ol.mouseUp(me(rowY("Cube")));
  // the box went up from the empty space to Cube: Cube and Sphere
  EXPECT_EQ((std::set<int>{cube, sphere}), t.ed.selectedObjects());

  // keys: Down walks from the active item (Cone stays active, as in other outliners)
  KeyEvent k;
  k.key = "down";
  ol.keyDown(k);
  EXPECT_EQ(std::set<int>{cube}, t.ed.selectedObjects());
  k.key = "a";
  ol.keyDown(k);
  EXPECT_EQ(3u, t.ed.selectedObjects().size());
  k.mods.alt = true;
  ol.keyDown(k);
  EXPECT_TRUE(t.ed.selectedObjects().empty());
  k.mods.alt = false;

  // the arrow opens the object: its mesh below it
  ol.mouseDown([&] { MouseEvent e = me(rowY("Cube")); e.x = 4 + Outliner::kIndent + 2; return e; }());
  rows = ol.rows();
  ASSERT_EQ(5u, rows.size());
  EXPECT_EQ("mesh", rows[3].kind);
  EXPECT_EQ(2, rows[3].depth);

  // the eye hides the object in the 3D view (one undo step), Ctrl+eye isolates
  const size_t c0 = t.commits.size();
  MouseEvent eye = me(rowY("Cone"));
  eye.x = ol.toggleCenter('h');
  ol.mouseDown(eye);
  EXPECT_TRUE(t.ed.objectFlag(cone, kHidden));
  EXPECT_EQ(c0 + 1, t.commits.size());
  for (const OutlinerRow& r : ol.rows()) {
    if (r.name == "Cone") {
      EXPECT_TRUE(r.dim && r.hidden);
    }
  }
  eye.y = rowY("Cube");
  eye.mods.ctrl = true;
  ol.mouseDown(eye);
  EXPECT_FALSE(t.ed.objectFlag(cube, kHidden));
  EXPECT_TRUE(t.ed.objectFlag(sphere, kHidden));
  // Alt+H shows all; H in the 3D view hides the selection, Shift+H the rest
  k.key = "h";
  k.mods.alt = true;
  ol.keyDown(k);
  EXPECT_TRUE(t.ed.objectsHidden().empty());
  t.ed.selectObjects({cube}, cube);
  KeyEvent h;
  h.key = "h";
  h.mods.shift = true;
  t.ed.keyDown(h);
  EXPECT_TRUE(t.ed.objectFlag(cone, kHidden));
  EXPECT_TRUE(t.ed.objectFlag(sphere, kHidden));
  EXPECT_FALSE(t.ed.objectFlag(cube, kHidden));
  h.mods.alt = true;
  h.mods.shift = false;
  t.ed.keyDown(h);
  EXPECT_TRUE(t.ed.objectsHidden().empty());
  // the camera column leaves an object out of renders
  MouseEvent cam = me(rowY("Sphere"));
  cam.x = ol.toggleCenter('r');
  ol.mouseDown(cam);
  EXPECT_TRUE(t.ed.objectFlag(sphere, kNoRender));
  // narrow: only the eye
  ol.resize(150, 300);
  EXPECT_EQ(std::vector<char>{'h'}, ol.toggleKinds());
  ol.resize(240, 300);

  // rename (double click asks the host), unique names
  std::string asked;
  ol.onRenameRequest = [&](const std::string& key, const std::string&) { asked = key; };
  ol.mouseDown(me(rowY("Cone")), true);
  EXPECT_EQ("obj:" + std::to_string(cone), asked);
  ol.rename(asked, "Cube");
  EXPECT_EQ("Cube.001", t.ed.objectName(cone));
  EXPECT_EQ("Rename Object", t.commits.back().label);

  // search shows the matches and the items above them
  ol.search = "sph";
  rows = ol.rows();
  // Scene, the Sphere object and its mesh
  ASSERT_EQ(3u, rows.size());
  EXPECT_EQ("Sphere", rows[1].name);
  EXPECT_EQ("mesh", rows[2].kind);
  ol.search.clear();

  // a right click on an unselected item selects it and opens the context menu
  ol.click("obj:" + std::to_string(cube), false, false);
  bool menu = false;
  ol.onContextMenu = [&](double, double) { menu = true; };
  MouseEvent rc = me(rowY("Sphere"));
  rc.button = Button::Right;
  ol.mouseDown(rc);
  EXPECT_TRUE(menu);
  EXPECT_EQ(std::set<int>{sphere}, t.ed.selectedObjects());
  bool hasDelete = false;
  for (const MenuEntry& m : ol.contextMenu()) hasDelete |= m.id == "ol:delete";
  EXPECT_TRUE(hasDelete);

  // delete: the mesh name stays as orphan data until Purge
  ol.runAction("ol:delete");
  EXPECT_EQ(2u, t.ed.objectIds().size());
  ol.mode = Outliner::Mode::Orphan;
  rows = ol.rows();
  ASSERT_GE(rows.size(), 2u);
  EXPECT_EQ(1, ol.orphanCount());
  bool deadShown = false;
  ol.setOpen("cat:mesh", true, false);
  for (const OutlinerRow& r : ol.rows())
    if (r.name == "Sphere") {
      deadShown = r.dim && r.users == 0;
    }
  EXPECT_TRUE(deadShown);
  ol.purge();
  EXPECT_EQ(0, ol.orphanCount());

  // Data Blocks: the categories with their items and users
  ol.mode = Outliner::Mode::DataBlocks;
  ol.setOpen("cat:obj", true, false);
  int objects = 0;
  for (const OutlinerRow& r : ol.rows()) {
    if (r.kind == "cat" && r.key == "cat:obj") EXPECT_EQ("Objects (2)", r.name);
    if (r.kind == "obj") {
      ++objects;
      EXPECT_EQ(1, r.users);
    }
  }
  EXPECT_EQ(2, objects);

  // cameras: listed, set active, renamed and deleted
  t.ed.editModel([](Mesh& m) {
    m.cameras.push_back(Camera());
    m.cameras.push_back(Camera());
    m.cameras[1].name = "Side";
    m.activeCam = 1;
  }, "Add Cameras");
  ol.mode = Outliner::Mode::ViewLayer;
  ol.setActiveCamera("cam:2");
  EXPECT_EQ(2, t.ed.mesh().activeCam);
  ol.rename("cam:1", "Side");
  EXPECT_EQ("Side.001", t.ed.mesh().cameras[0].name);
  ol.remove("cam:1");
  ASSERT_EQ(1u, t.ed.mesh().cameras.size());
  EXPECT_EQ(1, t.ed.mesh().activeCam);
  EXPECT_EQ("Side", t.ed.mesh().cameras[0].name);
}

TEST(Model3dEditor, Animation)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 10;
  const int id = *t.ed.selectedObjects().begin();
  const size_t c0 = t.commits.size();

  // Ctrl+Tab: Pose Mode; the header says so and the mode menu lists the modes
  t.key("tab", false, true);
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);
  bool found = false;
  for (const HeaderItem& h : t.ed.headerItems([](const std::string& s) { return int(s.size()) * 6; }))
    if (h.id == "mode") {
      EXPECT_TRUE(h.text == "Pose Mode" || h.text == "Pose") << h.text;
      found = true;
    }
  EXPECT_TRUE(found);
  int animEntries = 0;
  for (const MenuEntry& e : t.ed.menuItems("mode"))
    if (e.id.rfind("animmode:", 0) == 0) ++animEntries;
  EXPECT_EQ(3, animEntries);

  // click the cube, G X moves the pose; the saved model stays where it was
  t.click(160, 110);
  ASSERT_EQ(1u, t.ed.selectedObjects().count(id));
  t.move(160, 110);
  t.key("g");
  EXPECT_TRUE(t.ed.dragging());
  t.key("x");
  t.move(230, 110);
  t.click(230, 110);
  EXPECT_FALSE(t.ed.dragging());
  const double posedX = centerOf(t.ed.mesh())[0];
  EXPECT_GT(posedX, 0.2);
  EXPECT_NEAR(0, centerOf(t.ed.mesh())[1], 1e-9);
  EXPECT_NEAR(0, centerOf(t.ed.model())[0], 1e-9);
  EXPECT_EQ(c0, t.commits.size());

  // I: a keyframe at frame 1 (one undo step)
  t.key("i");
  ASSERT_EQ(c0 + 1, t.commits.size());
  EXPECT_EQ("Insert Keyframe", t.commits.back().label);
  ASSERT_EQ(1u, t.ed.model().anim.objs.count(id));
  ASSERT_EQ(1u, t.ed.model().anim.objs.at(id).keys.size());
  EXPECT_EQ(1, t.ed.model().anim.objs.at(id).keys[0].f);

  // frame 5: Alt+G clears the location, I keys it; frame 3 is in between
  t.ed.setFrame(5);
  EXPECT_EQ(5, t.ed.frame());
  EXPECT_NEAR(posedX, centerOf(t.ed.mesh())[0], 1e-6);   // holds the only key
  t.key("g", false, false, true);
  EXPECT_NEAR(0, centerOf(t.ed.mesh())[0], 1e-6);
  t.key("i");
  t.ed.setFrame(3);
  const double mid = centerOf(t.ed.mesh())[0];
  EXPECT_GT(mid, 0.01);
  EXPECT_LT(mid, posedX - 0.01);
  // Alt+I at a frame without a key does nothing; at frame 5 it deletes
  const size_t c1 = t.commits.size();
  t.key("i", false, false, true);
  EXPECT_EQ(c1, t.commits.size());

  // the timeline: a click on frame 4 shows it; the right arrow goes on
  t.paint();
  const double fw = t.ed.timelineFrameW();
  const double ty = 240 - Editor::kFootH - Editor::kTimelineH + Editor::kTlTopH + 6;
  t.click(8 + 3.5 * fw, ty);
  EXPECT_EQ(4, t.ed.frame());
  t.key("right");
  EXPECT_EQ(5, t.ed.frame());
  t.key("up");      // next key: none after 5
  EXPECT_EQ(5, t.ed.frame());
  t.key("down");    // previous key
  EXPECT_EQ(1, t.ed.frame());
  t.shot("editor_pose");

  // Bone Edit: Shift+A adds a bone at the cursor, E extrudes a connected one
  t.ed.runAction("animmode:bones");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Bones);
  t.key("a", true);
  ASSERT_EQ(1u, t.ed.model().anim.bones.size());
  t.move(160, 100);
  t.key("e");
  EXPECT_TRUE(t.ed.dragging());
  t.move(160, 60);
  t.click(160, 60);
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  const Bone& b2 = t.ed.model().anim.bones[1];
  EXPECT_EQ(1, b2.parent);
  EXPECT_TRUE(b2.connect);
  EXPECT_GT(b2.tail[1], b2.head[1]);
  EXPECT_EQ("Extrude Bone", t.commits.back().label);
  t.shot("editor_bones");

  // Weight Paint: automatic weights give every vertex a weight
  t.ed.runAction("animmode:weight");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Weight);
  t.ed.runAction("side:an.autoWeights");
  int weighted = 0;
  for (const Vertex& v : t.ed.model().verts)
    if (!v.weights.empty()) ++weighted;
  EXPECT_EQ(int(t.ed.model().verts.size()), weighted);
  t.shot("editor_weights");

  // the Anim tab of the sidebar
  t.ed.resize(480, 720);
  t.ed.sideOpen = true;
  t.ed.sideTab = "anim";
  bool modeRow = false, bonesRow = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "an.mode") modeRow = true;
  t.ed.sideTab = "rig";
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "an.boneDisplay") bonesRow = true;
  EXPECT_TRUE(modeRow);
  EXPECT_TRUE(bonesRow);
  for (const MenuEntry& e : t.ed.menuItems("side:an.boneDisplay"))
    if (e.text == "Stick") EXPECT_TRUE(t.ed.runAction(e.id));
  EXPECT_EQ(1, t.ed.boneDisplay);
  t.shot("editor_anim_side");

  // what is saved has the keys and the bones; back in Object Mode the model is at rest
  Mesh back;
  ASSERT_TRUE(deserialize(t.ed.modelText(), back));
  EXPECT_EQ(2u, back.anim.bones.size());
  EXPECT_EQ(2u, back.anim.objs.at(id).keys.size());
  t.ed.runAction("objmode");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::None);
  EXPECT_TRUE(t.ed.objectMode());
  EXPECT_NEAR(0, centerOf(t.ed.mesh())[0], 1e-9);
  EXPECT_EQ(2u, t.ed.mesh().anim.bones.size());
}

TEST(Model3dEditor, OutlinerHierarchy)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.addPrimitive("Sphere");
  Outliner ol(t.ed);
  ol.resize(240, 400);
  int cube = 0, sphere = 0;
  for (const OutlinerRow& r : ol.rows()) {
    if (r.name == "Cube") cube = r.id;
    if (r.name == "Sphere") sphere = r.id;
  }
  ASSERT_TRUE(cube && sphere);
  const std::string kc = "obj:" + std::to_string(cube), ks = "obj:" + std::to_string(sphere);
  auto rowOf = [&](const std::string& key) {
    for (const OutlinerRow& r : ol.rows())
      if (r.key == key) return r;
    return OutlinerRow();
  };
  auto me = [](double y, double x = 80) {
    MouseEvent e;
    e.x = x;
    e.y = y;
    e.button = Button::Left;
    return e;
  };

  // drag the sphere onto the cube: it becomes its child (one undo step)
  const size_t c0 = t.commits.size();
  const double sy = rowOf(ks).y + 5, cy = rowOf(kc).y + 5;
  ol.mouseDown(me(sy));
  ol.mouseMove(me((sy + cy) / 2));
  ol.mouseMove(me(cy));
  EXPECT_TRUE(rowOf(kc).drop);
  ol.mouseUp(me(cy));
  ASSERT_EQ(c0 + 1, t.commits.size());
  EXPECT_EQ("Parent", t.commits.back().label);
  EXPECT_EQ(cube, t.ed.model().anim.objs.at(sphere).parent);
  ol.setOpen(kc, true, false);
  EXPECT_EQ(2, rowOf(ks).depth);
  EXPECT_EQ(rowOf(kc).depth + 1, rowOf("mesh:" + std::to_string(cube)).depth);
  // no loops; the context menu clears the parent
  EXPECT_FALSE(ol.canParent(kc, ks));
  EXPECT_TRUE(ol.canParent(ks, "scene"));
  EXPECT_TRUE(ol.parentTo(ks, "scene"));
  EXPECT_EQ(0, t.ed.model().anim.objs.at(sphere).parent);
  EXPECT_EQ(1, rowOf(ks).depth);

  // the armature and its bones; a click selects the bone in the 3D view
  t.ed.runAction("animmode:bones");
  KeyEvent sa;
  sa.key = "a";
  sa.mods.shift = true;
  t.ed.keyDown(sa);
  t.ed.cursor3d = {{1, 0, 0}};
  t.ed.keyDown(sa);
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  EXPECT_EQ("Armature", rowOf("arm").name);
  EXPECT_TRUE(ol.parentTo("bone:2", "bone:1"));
  EXPECT_EQ(1, t.ed.model().anim.bones[1].parent);
  ol.setOpen("arm", true, false);
  ol.setOpen("bone:1", true, false);
  EXPECT_EQ(rowOf("bone:1").depth + 1, rowOf("bone:2").depth);
  ol.click("bone:1", false, false);
  EXPECT_EQ(1u, t.ed.selectedBones().count(1));
  EXPECT_EQ(1, t.ed.activeBone());
  EXPECT_TRUE(rowOf("bone:1").selected);
  ol.rename("bone:1", "Spine");
  EXPECT_EQ("Spine", t.ed.model().anim.bones[0].name);
  // the active track is shown under the scene
  EXPECT_EQ("action", rowOf("action:1").kind);

  // Data Blocks: Actions and Armatures; a second track leaves the first unused
  t.ed.runAction("side:an.newTrack");
  ASSERT_EQ(2u, t.ed.model().anim.actions.size());
  EXPECT_EQ(2, t.ed.model().anim.act);
  ol.mode = Outliner::Mode::DataBlocks;
  ol.setOpen("file", true, false);
  ol.setOpen("cat:action", true, false);
  EXPECT_EQ(0, rowOf("action:1").users);
  EXPECT_EQ(1, rowOf("action:2").users);
  EXPECT_TRUE(rowOf("action:1").fakeable);
  EXPECT_EQ("arm", rowOf("cat:arm").icon);
  // the fake user keeps it from Purge
  ol.toggleFake("action:1");
  EXPECT_TRUE(rowOf("action:1").fake);
  EXPECT_EQ(1, rowOf("action:1").users);
  ol.mode = Outliner::Mode::Orphan;
  const int before = ol.orphanCount();
  ol.purge();
  EXPECT_EQ(2u, t.ed.model().anim.actions.size());
  ol.toggleFake("action:1");
  EXPECT_EQ(before + 1, ol.orphanCount());
  ol.purge();
  ASSERT_EQ(1u, t.ed.model().anim.actions.size());
  EXPECT_EQ(1, t.ed.model().anim.act);

  // delete a bone from the outliner
  ol.mode = Outliner::Mode::ViewLayer;
  ol.remove("bone:2");
  EXPECT_EQ(1u, t.ed.model().anim.bones.size());
}

TEST(Model3dEditor, AutoIK)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 4;
  // two connected bones going up from the origin
  t.ed.runAction("animmode:bones");
  t.key("a", true);
  t.move(160, 100);
  t.key("e");
  t.move(160, 60);
  t.click(160, 60);
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  ASSERT_TRUE(t.ed.model().anim.bones[1].connect);
  const Vec3 tip = t.ed.model().anim.bones[1].tail;

  // Pose Mode, Auto IK: G on the second bone bends the first one too
  t.ed.runAction("animmode:pose");
  EXPECT_TRUE(t.ed.autoIK);   // on by default
  t.ed.autoIK = false;
  t.ed.runAction("side:an.autoIK");
  ASSERT_TRUE(t.ed.autoIK);
  t.ed.selectBones({2}, 2);
  t.paint();
  double tx, ty;
  t.at(tip, tx, ty);
  t.move(tx, ty);
  t.key("g");
  t.move(tx + 50, ty + 30);
  t.click(tx + 50, ty + 30);
  ASSERT_EQ(1u, t.ed.overrides().bone.count(1));
  ASSERT_EQ(1u, t.ed.overrides().bone.count(2));
  const Pose9 r1 = t.ed.overrides().bone.at(1);
  EXPECT_GT(std::abs(r1[3]) + std::abs(r1[4]) + std::abs(r1[5]), 1.0);
  // the bones keep their length: the head of the first one does not move
  const Pose9 v2 = t.ed.overrides().bone.at(2);
  EXPECT_NEAR(0, v2[0], 1e-9);
  EXPECT_NEAR(0, v2[1], 1e-9);
  EXPECT_NEAR(0, v2[2], 1e-9);
  // Auto Keying keys the whole chain
  t.ed.autoKey = true;
  t.key("g");
  t.move(tx + 30, ty + 40);
  t.click(tx + 30, ty + 40);
  EXPECT_EQ(1u, t.ed.model().anim.bones[0].keys.size());
  EXPECT_EQ(1u, t.ed.model().anim.bones[1].keys.size());
  t.shot("editor_autoik");
}

TEST(Model3dEditor, AnimationTools)
{
  Fixture t(480, 360);
  t.ed.addPrimitive("Cube");
  t.textured();
  t.ed.spriteFrames = 10;
  const int id = *t.ed.selectedObjects().begin();
  auto tw = [](const std::string& s) { return int(s.size()) * 6; };

  // the timeline: frames of a fixed width from the left, the key buttons with names
  t.ed.runAction("animmode:pose");
  const int fw = t.ed.timelineFrameW();
  EXPECT_LT(fw, (480 - 16) / 10);
  const double ty = 360 - Editor::kFootH - Editor::kTimelineH + Editor::kTlTopH + 6;
  t.click(8 + 1.5 * fw, ty);
  EXPECT_EQ(2, t.ed.frame());
  t.click(8 + 9.5 * fw, ty);
  EXPECT_EQ(10, t.ed.frame());
  t.click(8 + 30.5 * fw, ty);   // past the last frame: the last one
  EXPECT_EQ(10, t.ed.frame());
  // icon buttons with tips (name, shortcut, what they do)
  std::set<std::string> ids;
  std::string keyTip;
  for (const HeaderItem& h : t.ed.timelineItems()) {
    ids.insert(h.id);
    if (h.id == "tl:key") keyTip = h.tip;
    if (h.id.rfind("tl:", 0) == 0) EXPECT_FALSE(h.tip.empty()) << h.id;
  }
  for (const char* id : {"tl:key", "tl:unkey", "tl:auto", "tl:newframe", "tl:delframe"})
    EXPECT_EQ(1u, ids.count(id)) << id;
  EXPECT_EQ(0u, keyTip.rfind("Insert Keyframe (I)", 0)) << keyTip;
  for (const HeaderItem& h : t.ed.headerItems(tw))
    if (h.id == "snap" || h.id == "xray") EXPECT_FALSE(h.tip.empty()) << h.id;
  // Insert Key / Delete Key: the I and Alt+I of the selection
  t.click(240, 170);
  ASSERT_EQ(1u, t.ed.selectedObjects().count(id));
  EXPECT_TRUE(t.ed.runAction("tl:key"));
  ASSERT_EQ(1u, t.ed.model().anim.objs.at(id).keys.size());
  EXPECT_EQ(10, t.ed.model().anim.objs.at(id).keys[0].f);
  EXPECT_TRUE(t.ed.runAction("tl:unkey"));
  EXPECT_EQ(0u, t.ed.model().anim.objs.at(id).keys.size());
  // a long animation scrolls: the frame shown stays in sight, the wheel scrolls
  t.ed.spriteFrames = 300;
  t.ed.setFrame(250);
  {
    int first, shown;
    t.ed.timelineRange(first, shown);
    EXPECT_LT(shown, 300);
    EXPECT_LE(first, 250);
    EXPECT_GT(first + shown, 250);
    t.ed.wheel(t.me(100, ty), 0, -1);
    int first2;
    t.ed.timelineRange(first2, shown);
    EXPECT_LT(first2, first);
  }
  t.ed.spriteFrames = 10;

  // New Frame (Alt+N) / Remove Frame: the host changes the sprite, the keys after it move
  std::vector<std::string> calls;
  t.ed.onFrameCommand = [&](const std::string& w) {
    calls.push_back(w);
    t.ed.spriteFrames += w == "new" ? 1 : w == "remove" ? -1 : 0;
    return true;
  };
  auto keyFrames = [&] {
    std::vector<int> fs;
    for (const AnimKey& k : t.ed.model().anim.objs.at(id).keys) fs.push_back(k.f);
    return fs;
  };
  t.ed.setFrame(2);
  t.ed.runAction("tl:key");
  t.ed.setFrame(5);
  t.ed.runAction("tl:key");
  t.ed.setFrame(3);
  t.key("n", false, false, true);
  ASSERT_EQ(1u, calls.size());
  EXPECT_EQ("new", calls[0]);
  EXPECT_EQ(11, t.ed.spriteFrames);
  EXPECT_EQ(4, t.ed.frame());
  EXPECT_EQ((std::vector<int>{2, 6}), keyFrames());
  EXPECT_EQ("New Frame", t.commits.back().label);
  t.ed.setFrame(2);
  t.ed.runAction("tl:delframe");
  EXPECT_EQ("remove", calls.back());
  EXPECT_EQ(10, t.ed.spriteFrames);
  EXPECT_EQ((std::vector<int>{5}), keyFrames());
  // Link Repeated Textures: the host links the cels (the model does not change)
  const int serial = t.ed.messageSerial();
  EXPECT_TRUE(t.ed.runAction("side:an.linkCels"));
  EXPECT_EQ("link", calls.back());
  EXPECT_EQ(10, t.ed.spriteFrames);
  // a message for the status bar each time, even the same text
  t.ed.say("x");
  t.ed.say("x");
  EXPECT_GE(t.ed.messageSerial(), serial + 2);
  t.ed.onFrameCommand = nullptr;

  // the frame rate: 12 fps at first; the timeline's menu and the Anim tab set it
  EXPECT_EQ(12, t.ed.fps);
  std::string fpsText;
  for (const HeaderItem& h : t.ed.timelineItems())
    if (h.id == "tl:fps") {
      fpsText = h.text;
      EXPECT_TRUE(h.menu);
    }
  EXPECT_EQ("12 fps", fpsText);
  int hostFps = 0;
  t.ed.onFps = [&](int f) { hostFps = f; };
  bool has24 = false;
  for (const MenuEntry& e : t.ed.menuItems("tl:fps"))
    if (e.id == "fps:24") has24 = true;
  EXPECT_TRUE(has24);
  EXPECT_TRUE(t.ed.runAction("fps:24"));
  EXPECT_EQ(24, hostFps);
  EXPECT_EQ(24, t.ed.fps);
  t.ed.numberAction("fps", 30);
  EXPECT_EQ(30, hostFps);
  t.ed.sideOpen = true;
  t.ed.sideTab = "anim";
  bool fpsRow = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "an.fps") {
      EXPECT_EQ("30 fps", it.value);
      fpsRow = true;
    }
  EXPECT_TRUE(fpsRow);
  bool side12 = false;
  for (const MenuEntry& e : t.ed.menuItems("side:an.fps"))
    if (e.id == "fps:12") side12 = true;
  EXPECT_TRUE(side12);
  t.ed.runAction("fps:12");
  t.ed.sideOpen = false;
  t.ed.onFps = nullptr;
  t.ed.setFrame(1);
  t.shot("editor_timeline_keys");

  // Pose Mode: the paint tools paint the model, the click does not select
  {
    std::vector<PaintEvent> events;
    t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
    t.ed.tool = ToolAction::Paint;
    t.paint();
    double px, py;
    t.at({{0, 0.5, 0}}, px, py);
    t.click(px, py);
    ASSERT_GE(events.size(), 2u);
    EXPECT_EQ(PaintEvent::Begin, events[0].kind);
    EXPECT_EQ(PaintEvent::Stamp, events[1].kind);
    ASSERT_FALSE(events[1].texels.empty());
    EXPECT_GE(events[1].texels[0].face, 0);
    EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);
    t.ed.tool = ToolAction::Model;
    t.ed.onPaint = nullptr;
  }
  // Play: the button is on (drawn as Pause) while playing
  EXPECT_TRUE(t.ed.runAction("tl:play"));
  for (const HeaderItem& h : t.ed.timelineItems())
    if (h.id == "tl:play") {
      EXPECT_TRUE(h.on);
      EXPECT_EQ(0u, h.tip.rfind("Pause", 0));
    }
  t.ed.runAction("tl:play");
  EXPECT_FALSE(t.ed.playing);

  // Add: in Bone Edit the menu adds a bone; from Object Mode too ("Armature")
  t.ed.runAction("objmode");
  bool armature = false;
  for (const MenuEntry& e : t.ed.menuItems("add"))
    if (e.id == "add:bone") armature = true;
  EXPECT_TRUE(armature);
  t.ed.cursor3d = {{0.9, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("add:bone"));
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Bones);
  ASSERT_EQ(1u, t.ed.model().anim.bones.size());
  const std::vector<MenuEntry> addMenu = t.ed.menuItems("add");
  ASSERT_FALSE(addMenu.empty());
  EXPECT_EQ("add:bone", addMenu[0].id);
  bool armMenu = false;
  for (const HeaderItem& h : t.ed.headerItems(tw))
    if (h.id == "armature") armMenu = true;
  EXPECT_TRUE(armMenu);
  t.ed.sideOpen = true;
  t.ed.sideTab = "rig";
  bool addRow = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "an.addBone") {
      EXPECT_EQ("Add Bone", it.label);
      EXPECT_EQ(0u, it.tip.rfind("Add Bone", 0));
      addRow = true;
    }
  EXPECT_TRUE(addRow);
  t.ed.sideOpen = false;

  // the gizmo in Bone Edit: the X arrow moves the selected joints
  t.ed.gizmo = GizmoMode::Move;
  t.ed.selectBones({1}, 1);
  const Bone b0 = t.ed.model().anim.bones[0];
  double cx, cy, ex, ey;
  const Vec3 mid{{(b0.head[0] + b0.tail[0]) / 2, (b0.head[1] + b0.tail[1]) / 2, (b0.head[2] + b0.tail[2]) / 2}};
  t.at(mid, cx, cy);
  t.at({{mid[0] + 0.2, mid[1], mid[2]}}, ex, ey);
  double dx = ex - cx, dy = ey - cy;
  double l = std::hypot(dx, dy);
  dx /= l;
  dy /= l;
  t.move(cx + dx * 40, cy + dy * 40);
  EXPECT_EQ("m0", t.ed.hotHandle());
  t.drag(cx + dx * 40, cy + dy * 40, cx + dx * 90, cy + dy * 90);
  EXPECT_FALSE(t.ed.dragging());
  const Bone b1 = t.ed.model().anim.bones[0];
  EXPECT_GT(b1.head[0], b0.head[0] + 0.1);
  EXPECT_NEAR(b1.head[0] - b0.head[0], b1.tail[0] - b0.tail[0], 1e-9);
  EXPECT_NEAR(b0.head[1], b1.head[1], 1e-9);
  EXPECT_NEAR(b0.tail[2], b1.tail[2], 1e-9);
  EXPECT_EQ("Move Joints", t.commits.back().label);
  t.shot("editor_bone_gizmo");

  // R in Bone Edit turns the joints around their center: the bone keeps its length
  auto len = [](const Bone& b) {
    return std::hypot(b.tail[0] - b.head[0], b.tail[1] - b.head[1], b.tail[2] - b.head[2]);
  };
  t.at({{(b1.head[0] + b1.tail[0]) / 2, (b1.head[1] + b1.tail[1]) / 2, (b1.head[2] + b1.tail[2]) / 2}}, cx, cy);
  t.move(cx + 60, cy);
  t.key("r");
  EXPECT_TRUE(t.ed.dragging());
  t.move(cx, cy - 60);
  t.click(cx, cy - 60);
  const Bone b2 = t.ed.model().anim.bones[0];
  EXPECT_NEAR(len(b1), len(b2), 1e-6);
  EXPECT_GT(std::abs(b2.tail[0] - b1.tail[0]), 0.05);
  EXPECT_EQ("Rotate Joints", t.commits.back().label);

  // a second bone; Ctrl+P: the menu; Connected puts its head on the parent's tail
  t.ed.cursor3d = {{-0.9, 0, 0}};
  t.key("a", true);
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  t.ed.selectBones({1, 2}, 1);
  t.key("p", false, true);
  EXPECT_EQ("parent", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  std::set<std::string> parentIds;
  for (const MenuEntry& e : t.ed.menuItems("parent")) parentIds.insert(e.id);
  EXPECT_EQ(1u, parentIds.count("par:connected"));
  EXPECT_EQ(1u, parentIds.count("par:offset"));
  EXPECT_TRUE(t.ed.runAction("par:connected"));
  ASSERT_EQ(1, t.ed.model().anim.bones[1].parent);
  EXPECT_TRUE(t.ed.model().anim.bones[1].connect);
  for (int c = 0; c < 3; ++c)
    EXPECT_NEAR(t.ed.model().anim.bones[0].tail[c], t.ed.model().anim.bones[1].head[c], 1e-9);
  EXPECT_TRUE(t.ed.runAction("par:clear"));
  EXPECT_EQ(0, t.ed.model().anim.bones[1].parent);

  // Pose Mode: the gizmo moves the active bone along X only
  t.ed.runAction("animmode:pose");
  t.ed.selectBones({1}, 1);
  bool poseMenu = false;
  for (const HeaderItem& h : t.ed.headerItems(tw))
    if (h.id == "pose") poseMenu = true;
  EXPECT_TRUE(poseMenu);
  t.paint();
  const Vec3 head = t.ed.model().anim.bones[0].head;
  t.at(head, cx, cy);
  t.at({{head[0] + 0.2, head[1], head[2]}}, ex, ey);
  dx = ex - cx;
  dy = ey - cy;
  l = std::hypot(dx, dy);
  dx /= l;
  dy /= l;
  t.move(cx + dx * 40, cy + dy * 40);
  EXPECT_EQ("m0", t.ed.hotHandle());
  t.drag(cx + dx * 40, cy + dy * 40, cx + dx * 90, cy + dy * 90);
  EXPECT_FALSE(t.ed.dragging());
  ASSERT_EQ(1u, t.ed.overrides().bone.count(1));
  const Pose9 pv = t.ed.overrides().bone.at(1);
  EXPECT_GT(pv[0], 0.1);
  EXPECT_NEAR(0, pv[1], 1e-9);
  EXPECT_NEAR(0, pv[2], 1e-9);
  // the gizmo followed the bone
  double gx, gy, hx, hy;
  Axes gax;
  ASSERT_TRUE(t.ed.gizmoAt(gx, gy, gax));
  t.at(head, hx, hy);
  EXPECT_GT(std::hypot(gx - hx, gy - hy), 30);
  // the view ring rotates it
  t.ed.gizmo = GizmoMode::Rotate;
  t.paint();
  ASSERT_TRUE(t.ed.gizmoAt(gx, gy, gax));
  t.drag(gx + 58, gy, gx, gy - 58);
  const Pose9 pr = t.ed.overrides().bone.at(1);
  EXPECT_GT(std::abs(pr[3]) + std::abs(pr[4]) + std::abs(pr[5]), 10.0);
  // Local: the gizmo axes turn with the bone
  t.ed.setOrientation(Orientation::Local);
  t.ed.gizmo = GizmoMode::Move;
  ASSERT_TRUE(t.ed.gizmoAt(gx, gy, gax));
  EXPECT_LT(std::abs(dot(gax[0], kGlobalAxes[0])), 0.99);
  t.ed.setOrientation(Orientation::Global);
  t.shot("editor_pose_gizmo");

  // Ctrl+P in Pose Mode with the cube and a bone: Bone / Armature Deform
  t.ed.selectBones({1}, 1);
  t.key("p", false, true);
  EXPECT_EQ("parent", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  bool autoW = false;
  for (const MenuEntry& e : t.ed.menuItems("parent"))
    if (e.id == "par:autoweights") autoW = e.enabled;
  EXPECT_TRUE(autoW);
  t.ed.runAction("objmode");
  t.ed.runAction("selectall");
  t.key("p", false, true);
  EXPECT_EQ("parent", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  EXPECT_TRUE(t.ed.runAction("par:autoweights"));
  int weighted = 0;
  for (const Vertex& v : t.ed.model().verts)
    if (!v.weights.empty()) ++weighted;
  EXPECT_EQ(int(t.ed.model().verts.size()), weighted);
}

TEST(Model3dEditor, GraphEditor)
{
  Fixture t(320, 360);
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 8;
  const int id = *t.ed.selectedObjects().begin();
  t.key("tab", false, true);
  // two keys on the cube: frame 1 at rest, frame 5 moved
  t.key("i");
  t.ed.setFrame(5);
  t.ed.editModel([&](Mesh& m) { m.anim.objs[id].keys[0].f = 1; }, "x");
  t.ed.insertKeys();
  t.ed.editModel([&](Mesh& m) { keyAt(m.anim.objs[id].keys, 5)->v[0] = 2; }, "x");
  ASSERT_EQ(2u, t.ed.model().anim.objs.at(id).keys.size());

  // the GRAPH button of the timeline shows it
  t.paint();
  const int ty = 360 - Editor::kFootH - Editor::kTimelineH + 6;
  t.click(320 - 15, ty);
  ASSERT_TRUE(t.ed.graphShown);
  EXPECT_EQ(Editor::kTimelineH + t.ed.graphH(), t.ed.timelineH());
  bool bone;
  int owner;
  ASSERT_TRUE(t.ed.graphOwner(bone, owner));
  EXPECT_FALSE(bone);
  EXPECT_EQ(id, owner);
  t.shot("editor_graph");

  // the channel list: a click shows only Location X
  const int gy0 = 360 - Editor::kFootH - Editor::kTimelineH - t.ed.graphH();
  t.click(30, gy0 + 6 + 3);
  EXPECT_TRUE(t.ed.graphChannels[0]);
  EXPECT_FALSE(t.ed.graphChannels[1]);

  // drag the key of frame 5 up: its value grows (one undo step)
  const int px0 = 92, px1 = 312, py1 = 360 - Editor::kFootH - Editor::kTimelineH - 1 - 8;
  const int py0 = gy0 + 14;
  // the range of Location X: 0..2 with 8% margins
  const double lo = 0 - 0.16, hi = 2 + 0.16;
  const double kx = px0 + 4.0 / 7 * (px1 - px0), ky = py1 - (2 - lo) / (hi - lo) * (py1 - py0);
  const size_t c0 = t.commits.size();
  t.drag(kx, ky, kx, ky - 20);
  ASSERT_EQ(c0 + 1, t.commits.size());
  EXPECT_EQ("Graph Edit", t.commits.back().label);
  const AnimKey* k5 = nullptr;
  for (const AnimKey& k : t.ed.model().anim.objs.at(id).keys)
    if (k.f == 5) k5 = &k;
  ASSERT_TRUE(k5);
  EXPECT_GT(k5->v[0], 2.1);
  EXPECT_EQ(5, t.ed.graphSelection().frame);
  EXPECT_EQ(0, t.ed.graphSelection().channel);
  // T cycles its interpolation
  const int ip = k5->ip;
  t.key("t");
  for (const AnimKey& k : t.ed.model().anim.objs.at(id).keys)
    if (k.f == 5) EXPECT_EQ((ip + 1) % 3, k.ip);
  // a click on the empty graph goes to that frame
  t.click(px0 + 2.0 / 7 * (px1 - px0), py1 - 2);
  EXPECT_EQ(3, t.ed.frame());
}

TEST(Model3dEditor, RigidPartsAndKeyedVisibility)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 6;
  const int id = *t.ed.selectedObjects().begin();
  t.ed.runAction("animmode:bones");
  t.key("a", true);
  t.ed.runAction("animmode:pose");
  // the cube, then the bone with Shift: every vertex follows it fully
  t.ed.selectObjects({id}, id);
  t.ed.selectBones({1}, 1);
  t.ed.parentRigid();
  for (const Vertex& v : t.ed.model().verts) {
    ASSERT_EQ(1u, v.weights.size());
    EXPECT_DOUBLE_EQ(1, v.weights.at(1));
  }
  EXPECT_EQ("Parent to Bone, Rigid", t.commits.back().label);
  // as in Blender, H in Pose Mode hides the selected bones (the view only), Alt+H shows them
  ASSERT_FALSE(t.ed.selectedBones().empty());
  const size_t k0 = t.ed.model().anim.vis.size();
  t.key("h");
  EXPECT_TRUE(t.ed.boneHidden(1));
  EXPECT_TRUE(t.ed.selectedBones().empty());
  EXPECT_EQ(k0, t.ed.model().anim.vis.size());   // no visibility key
  t.key("h", false, false, true);
  EXPECT_FALSE(t.ed.boneHidden(1));
  EXPECT_EQ(std::set<int>{1}, t.ed.selectedBones());
  // Hide from This Frame: the cube from frame 3 on; Show from This Frame at frame 5
  t.ed.selectBones({}, 0);
  t.ed.selectObjects({id}, id);
  t.ed.setFrame(3);
  t.ed.runAction("side:an.hideKey");
  t.ed.setFrame(5);
  t.ed.selectObjects({id}, id);
  t.ed.runAction("side:an.showKey");
  // entering Pose Mode where the cube is hidden by its keys says so
  t.ed.setFrame(4);
  t.ed.setAnimMode(Editor::AnimMode::None);
  t.ed.runAction("animmode:pose");
  EXPECT_NE(std::string::npos, t.ed.message().find("hidden by visibility keys")) << t.ed.message();
  auto shown = [&](int f) {
    t.ed.setFrame(f);
    int n = 0;
    for (const Face& fc : t.ed.mesh().faces)
      if (!fc.hidden) ++n;
    return n;
  };
  EXPECT_EQ(6, shown(2));
  EXPECT_EQ(0, shown(3));
  EXPECT_EQ(0, shown(4));
  EXPECT_EQ(6, shown(5));
}

TEST(Model3dEditor, CameraKeysAndView)
{
  Camera c;
  c.yaw = 0;
  c.dist = 4;
  putCameraKey(c, 1);
  c.yaw = 1;
  c.dist = 8;
  c.lens = 100;
  putCameraKey(c, 5);
  CameraKey k;
  ASSERT_TRUE(evalCameraKeys(c, 3, k));
  EXPECT_NEAR(0.5, k.yaw, 1e-9);          // halfway, eased symmetrically
  EXPECT_NEAR(6, k.dist, 1e-9);
  EXPECT_NEAR(75, k.lens, 1e-9);
  ASSERT_TRUE(evalCameraKeys(c, 9, k));   // after the last key: held
  EXPECT_NEAR(1, k.yaw, 1e-9);
  EXPECT_TRUE(deleteCameraKey(c, 5));
  EXPECT_EQ(1u, c.keys.size());
  // moving the eye keeps where it looks
  Camera d;
  d.yaw = 0.3;
  d.pitch = 0.2;
  Vec3 P0, F0, R0, U0;
  cameraBasis(d, P0, F0, R0, U0);
  setCameraPosition(d, {{P0[0] + 1, P0[1], P0[2]}});
  Vec3 P1, F1, R1, U1;
  cameraBasis(d, P1, F1, R1, U1);
  EXPECT_NEAR(P0[0] + 1, P1[0], 1e-9);
  for (int i = 0; i < 3; ++i) EXPECT_NEAR(F0[i], F1[i], 1e-9);
}

// the turntable orbit: each step shows another side, a full turn wraps around
TEST(Model3dEditor, TurntableRender)
{
  Fixture t(400, 600);
  t.ed.addPrimitive("Cube");
  int w = 0, h = 0;
  const std::vector<uint32_t> f0 = t.ed.renderTurntableFrame(0, 4, nullptr, w, h);
  ASSERT_GT(w, 0);
  ASSERT_GT(h, 0);
  EXPECT_EQ(size_t(w) * size_t(h), f0.size());
  const std::vector<uint32_t> f1 = t.ed.renderTurntableFrame(1, 4, nullptr, w, h);
  EXPECT_NE(f0, f1);   // a quarter turn shows another side
  const std::vector<uint32_t> f4 = t.ed.renderTurntableFrame(4, 4, nullptr, w, h);
  EXPECT_EQ(f0, f4);   // a full turn wraps around
  // the sidebar button asks the host (the app) for the turntable render
  bool asked = false;
  std::string mode;
  t.ed.onRender = [&](const std::string& m) { asked = true; mode = m; };
  t.ed.runAction("side:cam.renderTurntable");
  EXPECT_TRUE(asked);
  EXPECT_EQ("turntable", mode);
}

TEST(Model3dEditor, CameraKeysOnAddAndDelete)
{
  // a new camera has no key, also with Auto Keying: nothing puts it back on a frame change
  Fixture t(400, 600);
  t.ed.autoKey = true;
  t.ed.runAction("add:Camera");
  t.ed.autoKey = false;
  ASSERT_EQ(1u, t.ed.model().cameras.size());
  EXPECT_TRUE(t.ed.model().cameras[0].keys.empty());
  // I keys only in Pose Mode
  t.key("i");
  EXPECT_TRUE(t.ed.model().cameras[0].keys.empty());
  t.ed.runAction("animmode:pose");
  // with its key selected on the timeline, X deletes the key and keeps the camera
  t.key("i");
  ASSERT_EQ(1u, t.ed.model().cameras[0].keys.size());
  t.ed.selectKeyFrames({1});
  ASSERT_FALSE(t.ed.selectedKeyFrames().empty());
  t.key("x");
  ASSERT_EQ(1u, t.ed.model().cameras.size());
  EXPECT_TRUE(t.ed.model().cameras[0].keys.empty());
}

TEST(Model3dEditor, Cameras)
{
  Fixture t(400, 600);
  t.ed.addPrimitive("Cube");
  t.ed.runAction("add:Camera");
  ASSERT_EQ(1u, t.ed.model().cameras.size());
  EXPECT_EQ("Camera", t.ed.model().cameras[0].name);
  EXPECT_EQ(1, t.ed.selectedCamera());
  EXPECT_EQ(1, activeCamera(t.ed.model()));
  EXPECT_EQ("Add Camera", t.commits.back().label);
  EXPECT_TRUE(t.ed.selectedObjects().empty());
  // a second one gets a new name and the Item tab shows the camera
  t.ed.runAction("add:Camera");
  EXPECT_EQ("Camera.001", t.ed.model().cameras[1].name);
  t.ed.sideOpen = true;
  t.ed.sideTab = "item";
  bool hasLens = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "cam.lens") hasLens = true;
  EXPECT_TRUE(hasLens);
  t.ed.sideSetText("cam.name", "Close");
  EXPECT_EQ("Close", t.ed.model().cameras[1].name);
  t.ed.sideSet("cam.lens", -1, 35);
  EXPECT_DOUBLE_EQ(35, t.ed.model().cameras[1].lens);
  t.key("x");                               // deletes the selected camera
  ASSERT_EQ(1u, t.ed.model().cameras.size());
  EXPECT_EQ(0, t.ed.selectedCamera());

  // Numpad 0: Camera View, the frame inside the view
  t.key("0");
  EXPECT_EQ(1, t.ed.cameraView());
  double fx, fy, fw, fh;
  t.ed.cameraFrameRect(fx, fy, fw, fh);
  EXPECT_GT(fw, 50);
  EXPECT_GT(fh, 50);
  EXPECT_GE(fx, 0);
  EXPECT_LE(fx + fw, 400);
  t.shot("editor_camview");
  // the render is what the frame shows: the cube in the middle
  int w = 0, h = 0;
  std::vector<uint32_t> img = t.ed.renderFrame(1, true, nullptr, w, h);
  EXPECT_EQ(128, w);
  EXPECT_EQ(128, h);
  EXPECT_NE(0u, img[64 * 128 + 64]);
  EXPECT_EQ(0u, img[0]);
  savePNG("editor_camrender", img, w, h);
  // orbiting without Lock Camera to View leaves Camera View; with it, it moves the camera
  t.drag(100, 100, 130, 100, Button::Middle);
  EXPECT_EQ(0, t.ed.cameraView());
  const double yaw0 = t.ed.model().cameras[0].yaw;
  t.key("0");
  t.ed.lockCamera = true;
  t.drag(100, 100, 130, 100, Button::Middle);
  EXPECT_EQ(1, t.ed.cameraView());
  EXPECT_GT(std::abs(t.ed.model().cameras[0].yaw - yaw0), 0.1);
  t.ed.lockCamera = false;
  t.key("0");
  EXPECT_EQ(0, t.ed.cameraView());

  // G moves the selected camera; X locks the axis (seen from aside: the view orbits first)
  t.drag(100, 100, 160, 100, Button::Middle);
  t.ed.selectCamera(1);
  const Vec3 p0 = cameraPosition(t.ed.model().cameras[0]);
  t.move(200, 150);
  t.key("g");
  t.key("x");
  t.move(240, 150);
  t.click(240, 150);
  const Vec3 p1 = cameraPosition(t.ed.model().cameras[0]);
  EXPECT_GT(std::abs(p1[0] - p0[0]), 0.05);
  EXPECT_NEAR(p0[1], p1[1], 1e-6);
  EXPECT_NEAR(p0[2], p1[2], 1e-6);

  // keys at frames 1 and 5: frame 3 is in between, the render follows them
  t.ed.spriteFrames = 5;
  t.ed.runAction("animmode:pose");
  t.ed.setFrame(1);
  t.key("i");
  const double lens1 = t.ed.model().cameras[0].lens;
  t.ed.setFrame(5);
  t.ed.sideSet("cam.lens", -1, lens1 * 2);
  t.key("i");
  t.ed.setFrame(3);
  EXPECT_NEAR(lens1 * 1.5, t.ed.model().cameras[0].lens, 1e-6);
  std::vector<uint32_t> f1 = t.ed.renderFrame(1, false, nullptr, w, h);
  std::vector<uint32_t> f5 = t.ed.renderFrame(5, false, nullptr, w, h);
  int n1 = 0, n5 = 0;
  for (uint32_t c : f1) n1 += c != 0;
  for (uint32_t c : f5) n5 += c != 0;
  EXPECT_GT(n5, n1 * 2);                    // twice the focal length: the cube is bigger

  // Render Region: Ctrl+B and a drag in the camera frame; cropped, the image is smaller
  t.ed.setFrame(1);
  t.key("0");
  t.ed.cameraFrameRect(fx, fy, fw, fh);
  t.key("b", false, true);
  t.drag(fx + fw * 0.25, fy + fh * 0.25, fx + fw * 0.75, fy + fh * 0.75);
  ASSERT_TRUE(t.ed.model().render.hasRegion);
  t.ed.runAction("side:cam.crop");
  img = t.ed.renderFrame(1, true, nullptr, w, h);
  EXPECT_NEAR(64, w, 2);
  EXPECT_NEAR(64, h, 2);
  t.key("b", false, true, true);
  EXPECT_FALSE(t.ed.model().render.hasRegion);
  t.shot("editor_camregion");

  // the Outliner selects the camera in the 3D view
  t.ed.selectCamera(0);
  Outliner ol(t.ed);
  ol.resize(240, 300);
  double camY = -100;
  for (const OutlinerRow& r : ol.rows())
    if (r.kind == "cam") camY = r.y + 5.0;
  ASSERT_GT(camY, 0);
  MouseEvent e;
  e.x = 60;
  e.y = camY;
  e.button = Button::Left;
  ol.mouseDown(e);
  ol.mouseUp(e);
  EXPECT_EQ(1, t.ed.selectedCamera());
}

// Pose Mode: the camera is picked, gizmoed and G/R/S-transformed like an
// object (with bones/objects posing, they keep the gizmo and the keys), and
// its whole state (location, rotation, lens, type, clips) goes into keyframes
TEST(Model3dEditor, CameraInPoseMode)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  t.ed.runAction("add:armature");
  t.ed.runAction("add:Camera");
  ASSERT_EQ(1u, t.ed.model().cameras.size());
  t.ed.spriteFrames = 5;
  t.ed.runAction("animmode:pose");
  ASSERT_EQ(Editor::AnimMode::Pose, t.ed.animMode());
  t.ed.selectCamera(1);
  ASSERT_EQ(1, t.ed.selectedCamera());

  // the gizmo is linked to the camera: its X arrow drags it
  t.ed.gizmo = GizmoMode::Move;
  for (int i = 0; i < 3; ++i) t.ed.sideSet("cam.loc", i, 0);   // at the origin, in front of the view
  Vec3 p0 = cameraPosition(t.ed.model().cameras[0]);
  double cx, cy, ex, ey;
  t.at(p0, cx, cy);
  t.at({{p0[0] + 0.2, p0[1], p0[2]}}, ex, ey);
  double dx = ex - cx, dy = ey - cy;
  const double l = std::sqrt(dx * dx + dy * dy);
  ASSERT_GT(l, 1e-6);
  dx /= l;
  dy /= l;
  t.move(cx + dx * 40, cy + dy * 40);
  EXPECT_EQ("m0", t.ed.hotHandle());
  const size_t commits = t.commits.size();
  t.drag(cx + dx * 40, cy + dy * 40, cx + dx * 100, cy + dy * 100);
  EXPECT_EQ(commits + 1, t.commits.size());
  Vec3 p1 = cameraPosition(t.ed.model().cameras[0]);
  EXPECT_GT(p1[0], p0[0] + 0.05);
  EXPECT_NEAR(p0[1], p1[1], 1e-6);
  EXPECT_NEAR(p0[2], p1[2], 1e-6);

  // picking: a click on the camera selects it in Pose Mode
  t.ed.selectCamera(0);
  t.at(cameraPosition(t.ed.model().cameras[0]), cx, cy);
  t.click(cx, cy);
  EXPECT_EQ(1, t.ed.selectedCamera());

  // with a bone posing, G/R/S and the gizmo are the bone's, not the camera's
  const Vec3 before = cameraPosition(t.ed.model().cameras[0]);
  t.ed.selectBones({1}, 1);
  t.move(200, 150);
  t.key("g");
  t.move(240, 150);
  t.click(240, 150);
  const Vec3 after = cameraPosition(t.ed.model().cameras[0]);
  for (int i = 0; i < 3; ++i) EXPECT_NEAR(before[i], after[i], 1e-9) << i;

  // keyframes in Pose Mode: the whole camera state at frames 1 and 5
  t.ed.selectCamera(1);
  t.ed.setFrame(1);
  t.ed.sideSet("cam.loc", 0, 1);
  ASSERT_TRUE(t.ed.runAction("camset:type=ortho"));
  t.ed.sideSet("cam.clipStart", -1, 0.25);
  t.ed.sideSet("cam.clipEnd", -1, 9);
  t.key("i");
  const Camera& c1 = t.ed.model().cameras[0];
  ASSERT_EQ(1u, c1.keys.size());
  EXPECT_EQ(1, c1.keys[0].frame);
  EXPECT_NEAR(1, c1.keys[0].pos[0], 1e-9);
  EXPECT_TRUE(c1.keys[0].ortho);
  EXPECT_NEAR(0.25, c1.keys[0].clipStart, 1e-9);
  EXPECT_NEAR(9, c1.keys[0].clipEnd, 1e-9);

  t.ed.setFrame(5);
  t.ed.sideSet("cam.loc", 0, 3);
  ASSERT_TRUE(t.ed.runAction("camset:type=persp"));
  t.ed.sideSet("cam.clipStart", -1, 0.5);
  t.key("i");
  ASSERT_EQ(2u, c1.keys.size());
  EXPECT_EQ(5, c1.keys[1].frame);
  EXPECT_NEAR(3, c1.keys[1].pos[0], 1e-9);
  EXPECT_FALSE(c1.keys[1].ortho);
  EXPECT_NEAR(0.5, c1.keys[1].clipStart, 1e-9);

  // between the keys: eased location/clips, the type steps in at its keyframe
  t.ed.setFrame(3);
  EXPECT_NEAR(2, cameraPosition(c1)[0], 1e-9);
  EXPECT_TRUE(c1.ortho);
  EXPECT_NEAR(0.375, c1.clipStart, 1e-9);
  t.ed.setFrame(5);
  EXPECT_NEAR(3, cameraPosition(c1)[0], 1e-9);
  EXPECT_FALSE(c1.ortho);

  // Auto Keying: a sidebar edit in Pose Mode rekeys the camera at this frame
  t.ed.autoKey = true;
  t.ed.sideSet("cam.loc", 0, 4);
  ASSERT_EQ(2u, c1.keys.size());
  EXPECT_NEAR(4, c1.keys[1].pos[0], 1e-9);
  t.ed.autoKey = false;

  // the keys (type and clips included) survive a serialize round trip
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  ASSERT_EQ(1u, back.cameras.size());
  ASSERT_EQ(2u, back.cameras[0].keys.size());
  EXPECT_TRUE(back.cameras[0].keys[0].ortho);
  EXPECT_NEAR(0.25, back.cameras[0].keys[0].clipStart, 1e-9);
  EXPECT_FALSE(back.cameras[0].keys[1].ortho);
  EXPECT_NEAR(0.5, back.cameras[0].keys[1].clipStart, 1e-9);
}

// Item tab location in Pose Mode poses through the overrides (not mesh edits);
// with Auto Keying it also keys the pose. A variable of another tab (Material)
// keys the pose beside its own change too.
TEST(Model3dEditor, SidebarPoseEditsAutoKey)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  const int id = t.ed.mesh().faces[0].obj;
  t.ed.runAction("animmode:pose");
  ASSERT_EQ(Editor::AnimMode::Pose, t.ed.animMode());
  t.ed.selectObjects({id}, id);
  const size_t commits0 = t.commits.size();

  // without Auto Keying: the override poses, nothing is keyed or committed
  t.ed.sideSet("loc", 0, 1.5);
  EXPECT_EQ(commits0, t.commits.size());
  ASSERT_TRUE(t.ed.model().anim.objs.count(id));
  EXPECT_TRUE(t.ed.model().anim.objs.at(id).keys.empty());
  EXPECT_GT(centerOf(t.ed.mesh())[0], 1.0);

  // with Auto Keying: the same edit keys the pose at this frame (one commit)
  t.ed.autoKey = true;
  t.ed.sideSet("loc", 0, 2.5);
  EXPECT_EQ(commits0 + 1, t.commits.size());
  const auto& keys = t.ed.model().anim.objs.at(id).keys;
  ASSERT_EQ(1u, keys.size());
  EXPECT_EQ(1, keys[0].f);
  EXPECT_NEAR(2.5, keys[0].v[0], 1e-4);
  EXPECT_NEAR(2.5, centerOf(t.ed.mesh())[0], 1e-4);

  // a variable of another tab keys the pose beside its own change (same frame)
  t.textured();
  const size_t commits1 = t.commits.size();
  t.ed.sideSet("mat.metallic", -1, 0.5);
  ASSERT_EQ(1u, t.ed.model().materials.size());
  EXPECT_DOUBLE_EQ(0.5, t.ed.model().materials[0].metallic);
  EXPECT_EQ(commits1 + 1, t.commits.size());
  EXPECT_EQ(1u, t.ed.model().anim.objs.at(id).keys.size());
}

TEST(Model3dEditor, RecalculatesNormalsInsideAndOutside)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  auto outward = [&] {
    int n = 0;
    const Vec3 c = centerOf(t.ed.mesh());
    for (const Face& f : t.ed.mesh().faces) {
      const Vec3 fc = faceCenter(t.ed.mesh(), f);
      if (dot(faceNormal(t.ed.mesh(), f), Vec3{{fc[0] - c[0], fc[1] - c[1], fc[2] - c[2]}}) > 0) ++n;
    }
    return n;
  };
  EXPECT_EQ(6, outward());
  // Face Orientation: the fronts blue, the backs red
  auto tint = [&](int& blue, int& red) {
    t.paint();
    blue = red = 0;
    for (int py = 85; py < 165; ++py)   // inside the cube (the red X axis runs outside it)
      for (int px = 125; px < 195; ++px) {
        const uint32_t c = t.px[size_t(py) * 320 + px];
        const int r = c & 0xff, b = (c >> 16) & 0xff;
        if (b > r + 80) ++blue;
        if (r > b + 80 && ((c >> 8) & 0xff) < 90) ++red;
      }
  };
  int blue = 0, red = 0;
  EXPECT_TRUE(t.ed.runAction("faceorient"));
  EXPECT_TRUE(t.ed.faceOrientation);
  tint(blue, red);
  EXPECT_TRUE(blue > 1500 && blue > 10 * red) << blue << " " << red;
  EXPECT_TRUE(t.ed.runAction("normin"));
  EXPECT_EQ(0, outward());
  tint(blue, red);
  EXPECT_TRUE(red > 1500 && red > 10 * blue) << blue << " " << red;
  t.shot("editor_normals_inside");
  EXPECT_EQ("Recalculate Normals Inside", t.commits.back().label);
  // Edit Mode, everything selected: Alt+Shift+N turns them out again
  t.key("tab");
  t.key("a");
  t.key("n", true, false, true);
  EXPECT_EQ(6, outward());
  EXPECT_EQ("Recalculate Normals Outside", t.commits.back().label);
}

TEST(Model3dEditor, AddsArmaturesAndBonesFromTheMenus)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  // Shift+A (Add) in Object Mode has both
  bool arm = false, bone = false;
  for (const MenuEntry& e : t.ed.menuItems("add")) {
    if (e.id == "add:armature") arm = true;
    if (e.id == "add:bone") bone = true;
  }
  EXPECT_TRUE(arm && bone);
  t.ed.cursor3d = {{2, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("add:armature"));
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Bones);
  ASSERT_EQ(1u, t.ed.model().anim.bones.size());
  EXPECT_EQ(0, t.ed.model().anim.bones[0].parent);
  EXPECT_NEAR(2, t.ed.model().anim.bones[0].head[0], 1e-9);
  // Bone: on the tail of the active bone, connected
  EXPECT_TRUE(t.ed.runAction("add:bone"));
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  const Bone& b1 = t.ed.model().anim.bones[1];
  EXPECT_EQ(1, b1.parent);
  EXPECT_TRUE(b1.connect);
  EXPECT_NEAR(t.ed.model().anim.bones[0].tail[1], b1.head[1], 1e-9);
  EXPECT_TRUE(b1.tail[1] > b1.head[1]);
  // the sidebar's Tool tab: a second armature at the cursor
  t.ed.cursor3d = {{-2, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("side:addArmature"));
  ASSERT_EQ(3u, t.ed.model().anim.bones.size());
  EXPECT_EQ(0, t.ed.model().anim.bones[2].parent);
  // the Armature menu and the Rig tab have them too
  bool menuArm = false;
  for (const MenuEntry& e : t.ed.menuItems("armature"))
    if (e.id == "add:armature") menuArm = true;
  EXPECT_TRUE(menuArm);
  t.ed.sideOpen = true;
  t.ed.sideTab = "rig";
  bool rigArm = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "an.addArmature") rigArm = true;
  EXPECT_TRUE(rigArm);
  EXPECT_TRUE(t.ed.runAction("side:an.addBone"));
  ASSERT_EQ(4u, t.ed.model().anim.bones.size());
  EXPECT_EQ(3, t.ed.model().anim.bones[3].parent);
}

TEST(Model3dEditor, MirrorIsShownWhilePainting)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  auto mirrorPixels = [&] {
    t.paint();
    int n = 0;
    for (uint32_t c : t.px)
      if ((c & 0xffffff) == 0xff0000u) ++n;   // rgba(0, 0, 255)
    return n;
  };
  t.ed.tool = ToolAction::Paint;
  EXPECT_EQ(0, mirrorPixels());
  t.ed.mirror.a = 0;   // X
  const int n = mirrorPixels();
  EXPECT_TRUE(n > 40) << n;
  t.shot("editor_mirror_paint");
}

TEST(Model3dEditor, FloorAxesAreAlwaysDrawn)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.tool = ToolAction::Paint;
  auto axisPixels = [&] {
    t.paint();
    int x = 0, y = 0;
    for (uint32_t c : t.px) {
      if ((c & 0xffffff) == 0x5a50c0u) ++x;   // rgba(0xc0, 0x50, 0x5a)
      if ((c & 0xffffff) == 0x3ca87au) ++y;   // rgba(0x7a, 0xa8, 0x3c)
    }
    return std::make_pair(x, y);
  };
  // the default view and views from close by, where the axes end far off the canvas
  for (int zoom = 0; zoom < 3; ++zoom) {
    const auto n = axisPixels();
    EXPECT_TRUE(n.first > 40 && n.second > 40) << zoom << ": " << n.first << " " << n.second;
    // the axes inside the cube stay hidden by it (an end near the eye kept its depth)
    for (const Vec3& p : {Vec3{{0.25, 0, 0}}, Vec3{{0, 0, 0.25}}, Vec3{{-0.25, 0, 0}}, Vec3{{0, 0, -0.25}}}) {
      double x, y;
      t.at(p, x, y);
      for (int oy = -1; oy <= 1; ++oy)
        for (int ox = -1; ox <= 1; ++ox) {
          const int px = int(x) + ox, py = int(y) + oy;
          if (px < 0 || py < 0 || px >= 320 || py >= 240) continue;
          const uint32_t c = t.px[size_t(py) * 320 + px] & 0xffffff;
          EXPECT_TRUE(c != 0x5a50c0u && c != 0x3ca87au) << zoom << " at " << p[0] << "," << p[2];
        }
    }
    for (int k = 0; k < 4; ++k) t.ed.wheel(t.me(160, 120, Button::None), 0, -1);
  }
  t.shot("editor_floor_axes");
}

TEST(Model3dEditor, FloorInFrontOfTheModelIsDrawnOverIt)
{
  // the cube goes half under the floor: the floor lines in front of its lower half
  // are drawn over it (they were hidden, as if the floor were behind the cube)
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.tool = ToolAction::Paint;
  t.ed.opDeselect();
  t.paint();
  double x, y;
  t.at({{0, -0.45, 0.5}}, x, y);   // the front face, just above its bottom
  int lines = 0;
  for (int py = int(y) - 25; py < int(y) + 3; ++py)
    for (int px = int(x) - 12; px <= int(x) + 12; ++px) {
      const uint32_t c = t.px[size_t(py) * 320 + px] & 0xffffff;
      const int r = c & 0xff, g = (c >> 8) & 0xff, b = (c >> 16) & 0xff;
      if (std::abs(r - g) < 25 && std::abs(g - b) < 25 && r > 150) ++lines;   // the light grid lines
      if (c == 0x5a50c0u || c == 0x3ca87au) ++lines;
    }
  EXPECT_TRUE(lines > 5) << lines;
  t.ed.checkerFloor = true;
  t.paint();
  t.shot("editor_floor_front_checker");
  t.ed.checkerFloor = false;
  t.paint();
  t.shot("editor_floor_front");
}

TEST(Model3dEditor, FloorAxesStayHiddenInsideTheModel)
{
  // all around the cube, from far and from close by, at every pixel size: the axes
  // through the cube never show over it
  struct Case { int w, h, px; };
  for (const Case& cs : {Case{640, 440, 2}, Case{1600, 1000, 1}, Case{1600, 1000, 3}}) {
    const int W = cs.w, H = cs.h, pxSize = cs.px;
    Fixture t(W, H);
    t.ed.setPixelSize(pxSize);
    t.ed.addPrimitive("Cube");
    t.ed.tool = ToolAction::Paint;
    t.ed.opDeselect();
    int bad = 0, checked = 0;
    std::string where;
    for (int zoom = 0; zoom < 4; ++zoom) {
      for (int pitch = 0; pitch < 3; ++pitch) {
        for (int yaw = 0; yaw < 22; ++yaw) {
          t.paint();
          for (const Vec3& p : {Vec3{{0.3, 0, 0}}, Vec3{{-0.3, 0, 0}}, Vec3{{0, 0, 0.3}}, Vec3{{0, 0, -0.3}},
                                Vec3{{0.1, 0, 0}}, Vec3{{0, 0, 0.1}}}) {
            double x, y;
            t.at(p, x, y);
            const int px = int(x), py = int(y);
            if (px < 0 || py < 40 || px >= W || py >= H - 80) continue;
            ++checked;
            const uint32_t c = t.px[size_t(py) * W + px] & 0xffffff;
            if (c == 0x5a50c0u || c == 0x3ca87au) {
              if (!bad) {
                where = std::to_string(zoom) + "/" + std::to_string(pitch) + "/" + std::to_string(yaw);
                t.shot("editor_axis_over_model_" + std::to_string(W) + "_" + std::to_string(pxSize));
              }
              ++bad;
            }
          }
          t.drag(300, 200, 324, 200, Button::Middle);   // turn around
        }
        t.drag(300, 200, 300, 212, Button::Middle);     // look more from above
      }
      t.drag(300, 200, 300, 164, Button::Middle);       // back to the first height
      for (int k = 0; k < 2; ++k) t.ed.wheel(t.me(320, 200, Button::None), 0, -1);
    }
    EXPECT_TRUE(checked > 100) << checked;
    EXPECT_EQ(0, bad) << W << "x" << H << " pixel size " << pxSize << ", first at zoom/pitch/yaw " << where;
  }
}

TEST(Model3dEditor, ChildBoneShowsADottedLineToItsParent)
{
  Fixture t;
  t.ed.cursor3d = {{-0.8, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("add:armature"));
  t.ed.cursor3d = {{0.8, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("add:armature"));
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  // the dots between bone 2's head and bone 1's tail
  auto dots = [&] {
    t.paint();
    const Vec3 h = t.ed.model().anim.bones[1].head, p = t.ed.model().anim.bones[0].tail;
    int n = 0;
    for (double s = 0.3; s <= 0.7; s += 0.02) {
      double x, y;
      t.at({{h[0] + (p[0] - h[0]) * s, h[1] + (p[1] - h[1]) * s, h[2] + (p[2] - h[2]) * s}}, x, y);
      const uint32_t c = t.px[size_t(int(y)) * 320 + int(x)];
      const int r = c & 0xff, g = (c >> 8) & 0xff, b = (c >> 16) & 0xff;
      if (r > 170 && g > 170 && b > 170) ++n;
    }
    return n;
  };
  EXPECT_EQ(0, dots());   // no parent yet
  t.ed.selectBones({2, 1}, 1);
  EXPECT_TRUE(t.ed.runAction("par:offset"));
  ASSERT_EQ(1, t.ed.model().anim.bones[1].parent);
  EXPECT_FALSE(t.ed.model().anim.bones[1].connect);
  EXPECT_TRUE(dots() > 3);
  t.shot("editor_bone_parent_line");
}

TEST(Model3dEditor, ArmatureIsAnObjectInObjectMode)
{
  Fixture t;
  t.ed.gizmo = GizmoMode::Move;
  t.ed.cursor3d = {{0, 0, 0}};
  EXPECT_TRUE(t.ed.runAction("add:armature"));
  EXPECT_TRUE(t.ed.runAction("add:bone"));
  ASSERT_EQ(2u, t.ed.model().anim.bones.size());
  // Tab: back to Object Mode with the armature selected
  t.key("tab");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::None);
  EXPECT_TRUE(t.ed.objectMode());
  EXPECT_TRUE(t.ed.armatureSelected());
  // a click away deselects it; a click on a bone selects it again
  t.click(20, 60);
  EXPECT_FALSE(t.ed.armatureSelected());
  const Bone b0 = t.ed.model().anim.bones[0], b1 = t.ed.model().anim.bones[1];
  const Vec3 mid{{(b0.head[0] + b0.tail[0]) / 2, (b0.head[1] + b0.tail[1]) / 2, (b0.head[2] + b0.tail[2]) / 2}};
  double x, y;
  t.at(mid, x, y);
  t.click(x, y);
  EXPECT_TRUE(t.ed.armatureSelected());
  // the gizmo is there
  double gx, gy;
  Axes gax;
  t.paint();
  EXPECT_TRUE(t.ed.gizmoAt(gx, gy, gax));
  t.shot("editor_armature_selected");
  // G along X moves every bone
  const size_t c0 = t.commits.size();
  t.key("g");
  EXPECT_TRUE(t.ed.dragging());
  t.key("x");
  t.move(x + 60, y);
  t.click(x + 60, y);
  ASSERT_EQ(c0 + 1, t.commits.size());
  const Bone m0 = t.ed.model().anim.bones[0], m1 = t.ed.model().anim.bones[1];
  EXPECT_GT(m0.head[0] - b0.head[0], 0.1);
  EXPECT_NEAR(m0.head[0] - b0.head[0], m1.tail[0] - b1.tail[0], 1e-9);   // all together
  EXPECT_NEAR(b0.head[1], m0.head[1], 1e-9);
  // S scales about the armature's center; Esc cancels R
  t.key("s");
  t.move(x + 200, y);
  t.click(x + 200, y);
  const Bone s0 = t.ed.model().anim.bones[0];
  EXPECT_GT(std::abs(s0.tail[1] - s0.head[1]), std::abs(m0.tail[1] - m0.head[1]) + 0.05);
  const std::string before = t.ed.modelText();
  t.key("r");
  t.move(x, y + 80);
  EXPECT_NE(before, t.ed.modelText());
  t.key("escape");
  EXPECT_EQ(before, t.ed.modelText());
  // Tab on the armature: Bone Edit
  t.key("tab");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Bones);
  t.key("tab");
  // X deletes it
  EXPECT_TRUE(t.ed.armatureSelected());
  t.key("x");
  EXPECT_TRUE(t.ed.model().anim.bones.empty());
  EXPECT_FALSE(t.ed.armatureSelected());
}

TEST(Model3dEditor, EveryButtonHasAPopup)
{
  Fixture t(900, 700);
  t.ed.addPrimitive("Cube");
  t.ed.runAction("add:Camera");
  t.ed.runAction("add:armature");
  t.ed.runAction("add:bone");
  t.ed.runAction("animmode:pose");
  t.ed.runAction("animmode:bones");
  t.ed.selectBones({2}, 2);
  std::set<std::string> missing;
  auto check = [&](const std::string& where) {
    for (const HeaderItem& h : t.ed.headerItems([](const std::string& x) { return int(x.size()) * 6; }))
      if (h.tip.empty()) missing.insert(where + " header " + h.id);
    for (const HeaderItem& h : t.ed.timelineItems())
      if (h.tip.empty()) missing.insert(where + " timeline " + h.id);
    for (const SideItem& s : t.ed.sideItems()) {
      using K = SideItem;
      if (s.kind == K::Head || s.kind == K::Info) continue;
      if (s.tip.find('\n') == std::string::npos) missing.insert(where + " side " + s.id + " [" + s.label + "]");
    }
  };
  const char* const tabs[] = {"item", "tool", "view", "anim", "rig", "face"};
  auto allTabs = [&](const std::string& where) {
    t.ed.sideOpen = false;
    check(where + "/closed");
    t.ed.sideOpen = true;
    for (const char* tab : tabs) {
      t.ed.sideTab = tab;
      t.ed.sideScroll = 0;
      // long tabs: look at every scroll position
      for (int s = 0; s < 40; ++s) {
        t.ed.sideScroll = s * 60;
        check(where + "/" + tab);
      }
    }
  };
  allTabs("bones");
  t.ed.runAction("animmode:pose");
  t.ed.selectBones({2}, 2);
  allTabs("pose");
  t.ed.runAction("animmode:weight");
  allTabs("weight");
  t.ed.runAction("objmode");
  allTabs("object");
  t.ed.selectCamera(1);
  allTabs("camera");
  t.ed.selectCamera(0);
  t.key("tab");
  allTabs("edit");
  std::string list;
  for (const std::string& m : missing) list += m + "\n";
  EXPECT_TRUE(missing.empty()) << missing.size() << " without a popup:\n" << list;
}

TEST(Model3dEditor, LocalAxesTurnWithTheObject)
{
  Fixture t(640, 360);
  t.ed.addPrimitive("Cube");
  if (!t.ed.objectMode()) t.key("tab");
  ASSERT_TRUE(t.ed.objectMode());
  t.ed.runAction("selectall");
  auto near = [](const Vec3& a, const Vec3& b) {
    return std::abs(a[0] - b[0]) < 1e-6 && std::abs(a[1] - b[1]) < 1e-6 && std::abs(a[2] - b[2]) < 1e-6;
  };
  auto same = [&](const Axes& a, const Axes& b) { return near(a[0], b[0]) && near(a[1], b[1]) && near(a[2], b[2]); };
  // not rotated yet: Local is the world's
  EXPECT_TRUE(same(kGlobalAxes, t.ed.orientAxes(Orientation::Local)));
  // a quarter turn: the Local axes turn with the object
  t.ed.opRotate90(1);
  const Axes a = t.ed.orientAxes(Orientation::Local);
  EXPECT_FALSE(same(kGlobalAxes, a));
  for (int k = 0; k < 3; ++k) EXPECT_NEAR(1.0, dot(a[k], a[k]), 1e-6);
  EXPECT_NEAR(0.0, dot(a[0], a[1]), 1e-6);
  EXPECT_TRUE(same(a, t.ed.orientAxes(Orientation::Gimbal)));
  EXPECT_TRUE(same(a, t.ed.orientAxes(Orientation::Normal)));  // in Object Mode
  EXPECT_TRUE(same(kGlobalAxes, t.ed.orientAxes(Orientation::Global)));
  // the gizmo uses them
  t.ed.orientation = Orientation::Local;
  t.ed.gizmo = GizmoMode::Move;
  t.paint();
  double gx, gy;
  Axes gax;
  ASSERT_TRUE(t.ed.gizmoAt(gx, gy, gax));
  EXPECT_TRUE(same(a, gax));
  // a free rotation with R turns them again
  const std::string before = t.ed.modelText();
  t.key("r");
  t.move(gx + 40, gy - 50);
  t.click(gx + 40, gy - 50);
  EXPECT_NE(before, t.ed.modelText());
  EXPECT_FALSE(same(a, t.ed.orientAxes(Orientation::Local)));
  // they are saved with the model
  const Axes b = t.ed.orientAxes(Orientation::Local);
  const std::string text = t.ed.modelText();
  EXPECT_NE(std::string::npos, text.find("\nox "));
  Fixture u(640, 360);
  u.ed.setModelText(text);
  if (!u.ed.objectMode()) u.key("tab");
  u.ed.runAction("selectall");
  EXPECT_TRUE(same(b, u.ed.orientAxes(Orientation::Local)));
  // a moved object keeps them
  t.key("g");
  t.move(gx + 30, gy);
  t.click(gx + 30, gy);
  EXPECT_TRUE(same(b, t.ed.orientAxes(Orientation::Local)));
}

TEST(Model3dEditor, ImportsASkeletonIntoTheModel)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  // the model has a bone and an action "Walk" of its own
  addBone(t.ed.mesh(), {{0, -1, 0}}, {{0, 0, 0}}, 0, "Own");
  setKey(t.ed.mesh().anim.bones[0].keys, 1, kRestPose, kLinear);
  t.ed.mesh().anim.actions = {Action()};
  t.ed.mesh().anim.actions[0].name = "Walk";
  t.ed.mesh().anim.actions[0].len = 8;

  // a skeleton without a mesh: two bones, actions "Walk" and "Jump"
  Mesh add;
  addBone(add, {{0, 0, 0}}, {{0, 1, 0}}, 0, "Hips");
  addBone(add, {{0, 1, 0}}, {{0, 2, 0}}, 1, "Spine");
  Pose9 p = kRestPose;
  p[3] = 20;
  Action walk, jump;
  walk.name = "Walk";
  walk.len = 20;
  walk.bkeys[2] = {AnimKey{1, kLinear, kRestPose}, AnimKey{20, kLinear, p}};
  jump.name = "Jump";
  jump.len = 10;
  jump.bkeys[1] = {AnimKey{1, kLinear, kRestPose}, AnimKey{10, kLinear, p}};
  add.anim.actions = {walk, jump};

  int bones = 0;
  EXPECT_EQ(0, t.ed.appendModel(add, &bones));
  EXPECT_EQ(2, bones);
  const Anim& an = t.ed.mesh().anim;
  ASSERT_EQ(3u, an.bones.size());
  EXPECT_EQ("Spine", an.bones[2].name);
  EXPECT_EQ(2, an.bones[2].parent);   // after the model's own bone
  ASSERT_EQ(2u, an.actions.size());
  EXPECT_EQ("Walk", an.actions[0].name);
  EXPECT_EQ(20, an.actions[0].len);
  EXPECT_EQ(1u, an.actions[0].bkeys.count(1));   // the model's keys stay
  EXPECT_EQ(1u, an.actions[0].bkeys.count(3));
  EXPECT_EQ("Jump", an.actions[1].name);
  EXPECT_EQ(1u, an.actions[1].bkeys.count(2));
  EXPECT_EQ(1, an.act);
  EXPECT_EQ(2u, an.bones[2].keys.size());       // the active action's keys are on the bones
  EXPECT_EQ(1u, an.bones[0].keys.size());
}

TEST(Model3dEditor, HidesAndRevealsVerticesEdgesAndFaces)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");   // Edit Mode
  auto hiddenFaces = [&] {
    int n = 0;
    for (const Face& f : t.ed.mesh().faces) n += f.hide ? 1 : 0;
    return n;
  };

  // a corner: its three faces go, and the corner with them
  t.ed.setSelectMode(SelectMode::Vertex);
  t.ed.selectVerts({0});
  t.key("h");
  EXPECT_EQ(3, hiddenFaces());
  EXPECT_TRUE(t.ed.selectedVerts().empty());
  t.key("a");   // Select All leaves the hidden out
  EXPECT_EQ(7u, t.ed.selectedVerts().size());
  EXPECT_EQ(0u, t.ed.selectedVerts().count(0));

  // Alt+H: all back, and what comes back is selected
  t.key("a", false, false, true);
  t.key("h", false, false, true);
  EXPECT_EQ(0, hiddenFaces());
  EXPECT_EQ(3u, t.ed.selectedFaces().size());

  // an edge: the two faces on it
  t.ed.setSelectMode(SelectMode::Edge);
  const std::vector<int>& f0 = t.ed.mesh().faces[0].v;
  t.ed.selectVerts({f0[0], f0[1]});
  t.key("h");
  EXPECT_EQ(2, hiddenFaces());
  t.key("h", false, false, true);

  // a face; then Shift+H: everything but the selected face
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.selectFaces({2});
  t.key("h");
  EXPECT_EQ(1, hiddenFaces());
  EXPECT_TRUE(t.ed.mesh().faces[2].hide);
  t.key("h", false, false, true);
  t.ed.selectFaces({2});
  t.key("h", true);
  EXPECT_EQ(5, hiddenFaces());
  EXPECT_FALSE(t.ed.mesh().faces[2].hide);
  EXPECT_EQ(1u, t.ed.selectedFaces().size());

  // saved with the model; Object Mode shows the whole cube
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.mesh()), back));
  int saved = 0;
  for (const Face& f : back.faces) saved += f.hide ? 1 : 0;
  EXPECT_EQ(5, saved);
  t.key("tab");
  t.key("a");
  EXPECT_EQ(6u, t.ed.selectedFaces().size());
  t.key("tab");
  t.key("h", false, false, true);
  EXPECT_EQ(0, hiddenFaces());
}

TEST(Model3dEditor, HiddenVerticesCannotBeClicked)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Vertex);
  // the corner nearest to the camera
  int best = -1;
  double bx = 0, by = 0, bz = 1e30;
  for (int i = 0; i < 8; ++i) {
    double x, y;
    if (!t.ed.toScreen(t.ed.mesh().verts[size_t(i)].p, x, y)) continue;
    const Vec3& p = t.ed.mesh().verts[size_t(i)].p;
    const double d = -(p[0] + p[1] + p[2]);   // the default view looks from +X +Y +Z
    if (d < bz) { bz = d; best = i; bx = x; by = y; }
  }
  ASSERT_GE(best, 0);
  t.click(bx, by);
  ASSERT_EQ(std::set<int>({best}), t.ed.selectedVerts());
  t.key("h");
  t.click(bx, by);   // nothing there now
  EXPECT_EQ(0u, t.ed.selectedVerts().count(best));
}

// ===== the mesh tools (Inset, Bevel, Knife, Poly Build...) =====

namespace {

bool closedMesh(const Mesh& m)
{
  std::map<std::pair<int, int>, int> he;
  for (const Face& f : m.faces)
    for (size_t k = 0; k < f.v.size(); ++k) ++he[{f.v[k], f.v[(k + 1) % f.v.size()]}];
  for (const auto& kv : he)
    if (kv.second != 1 || !he.count({kv.first.second, kv.first.first})) return false;
  return true;
}

int topFace(const Mesh& m)
{
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (faceNormal(m, m.faces[size_t(fi)])[1] > 0.99) return fi;
  return -1;
}

} // namespace

TEST(Model3dEditor, InsetAndBevelFollowTheMouse)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.selectFaces({topFace(t.ed.mesh())});
  t.move(160, 120);
  t.key("i");
  EXPECT_EQ(MeshTool::Inset, t.ed.meshTool());
  t.move(175, 120);
  t.click(175, 120);
  EXPECT_EQ(MeshTool::None, t.ed.meshTool());
  EXPECT_EQ(10u, t.ed.mesh().faces.size());
  EXPECT_TRUE(closedMesh(t.ed.mesh()));
  EXPECT_EQ("Inset Faces", t.commits.back().label);
  t.shot("tool_inset");

  // Esc puts it back
  t.move(160, 120);
  t.key("i");
  t.move(180, 120);
  EXPECT_GT(t.ed.mesh().faces.size(), 10u);
  t.key("escape");
  EXPECT_EQ(10u, t.ed.mesh().faces.size());

  // Ctrl+B on an edge, the wheel adds a segment
  Fixture u;
  u.ed.addPrimitive("Cube");
  u.key("tab");
  u.ed.setSelectMode(SelectMode::Edge);
  const Face& top = u.ed.mesh().faces[size_t(topFace(u.ed.mesh()))];
  u.ed.selectVerts({top.v[0], top.v[1]});
  u.move(160, 120);
  u.key("b", false, true);
  EXPECT_EQ(MeshTool::Bevel, u.ed.meshTool());
  u.move(170, 120);
  u.ed.wheel(u.me(170, 120, Button::None), 0, -1);
  u.click(170, 120);
  EXPECT_EQ(6u + 2u + 2u, u.ed.mesh().faces.size());
  EXPECT_TRUE(closedMesh(u.ed.mesh()));
  EXPECT_EQ("Bevel", u.commits.back().label);
  u.shot("tool_bevel");
}

TEST(Model3dEditor, KnifeCutsWhatItSees)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  const size_t faces0 = t.ed.mesh().faces.size(), verts0 = t.ed.mesh().verts.size();
  double cx, cy;
  t.at({{0, 0, 0}}, cx, cy);
  t.key("k");
  EXPECT_EQ(MeshTool::Knife, t.ed.meshTool());
  t.click(2, cy);
  t.click(318, cy);
  t.key("enter");
  EXPECT_EQ(MeshTool::None, t.ed.meshTool());
  EXPECT_GT(t.ed.mesh().faces.size(), faces0);
  EXPECT_GT(t.ed.mesh().verts.size(), verts0);
  EXPECT_FALSE(t.ed.selectedVerts().empty());
  EXPECT_TRUE(closedMesh(t.ed.mesh()));
  EXPECT_EQ("Knife", t.commits.back().label);
  t.shot("tool_knife");
}

TEST(Model3dEditor, RipSlideShrinkAndSmooth)
{
  // V on a corner: it comes apart and follows the mouse
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.key("tab");
    t.ed.setSelectMode(SelectMode::Vertex);
    t.ed.selectVerts({0});
    double x, y;
    t.at(t.ed.mesh().verts[0].p, x, y);
    t.move(x + 3, y + 3);
    t.key("v");
    t.move(x + 20, y + 20);
    t.click(x + 20, y + 20);
    EXPECT_EQ(9u, t.ed.mesh().verts.size());
    EXPECT_EQ("Rip", t.commits.back().label);
  }
  // G G: the edge slides along the faces beside it, and stays on them
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.key("tab");
    t.ed.setSelectMode(SelectMode::Edge);
    const Face& top = t.ed.mesh().faces[size_t(topFace(t.ed.mesh()))];
    const int a = top.v[0], b = top.v[1];
    const Mesh before = t.ed.mesh();
    t.ed.selectVerts({a, b});
    t.move(160, 120);
    t.key("g");
    t.key("g");
    EXPECT_EQ(MeshTool::EdgeSlide, t.ed.meshTool());
    t.move(200, 150);
    t.click(200, 150);
    EXPECT_EQ(before.verts.size(), t.ed.mesh().verts.size());
    bool moved = false;
    for (int v : {a, b}) {
      for (int k = 0; k < 3; ++k) {
        EXPECT_LE(std::abs(t.ed.mesh().verts[size_t(v)].p[k]), 0.5 + 1e-9);
        moved = moved || std::abs(t.ed.mesh().verts[size_t(v)].p[k] - before.verts[size_t(v)].p[k]) > 1e-6;
      }
    }
    EXPECT_TRUE(moved);
    EXPECT_EQ("Edge Slide", t.commits.back().label);
  }
  // Alt+S: every vertex goes out along its normal
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.key("tab");
    t.key("a");
    double cx, cy;
    t.at({{0, 0, 0}}, cx, cy);
    t.move(cx + 30, cy);
    t.key("s", false, false, true);
    EXPECT_EQ(MeshTool::Shrink, t.ed.meshTool());
    t.move(cx + 60, cy);
    t.click(cx + 60, cy);
    for (const Vertex& v : t.ed.mesh().verts) EXPECT_GT(std::abs(v.p[0]), 0.5);
  }
  // Smooth Vertices from the menu
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.key("tab");
    t.key("a");
    t.move(160, 120);
    EXPECT_TRUE(t.ed.runAction("smooth"));
    EXPECT_EQ(MeshTool::Smooth, t.ed.meshTool());
    t.click(160, 120);
    EXPECT_EQ("Smooth Vertices", t.commits.back().label);
  }
}

TEST(Model3dEditor, PolyBuildAndExtrudeVariants)
{
  Fixture t;
  t.ed.addPrimitive("Plane");
  t.key("tab");
  const size_t faces0 = t.ed.mesh().faces.size();
  ASSERT_GE(faces0, 1u);
  // a click just outside the middle of a border edge
  std::vector<EdgeKey> border;
  ASSERT_TRUE(borderEdges(t.ed.mesh(), border));
  const Vec3& a = t.ed.mesh().verts[size_t(border[0].first)].p;
  const Vec3& b = t.ed.mesh().verts[size_t(border[0].second)].p;
  double ax, ay, bx, by, cx, cy;
  t.at(a, ax, ay);
  t.at(b, bx, by);
  t.at(centerOf(t.ed.mesh()), cx, cy);
  const double mx = (ax + bx) / 2, my = (ay + by) / 2;
  EXPECT_TRUE(t.ed.runAction("polybuild"));
  EXPECT_TRUE(t.ed.polyBuild);
  // a plain click only selects, as in Blender; Ctrl+click adds the face
  t.click(mx + (mx - cx) * 0.3, my + (my - cy) * 0.3);
  EXPECT_EQ(faces0, t.ed.mesh().faces.size());
  {
    MouseEvent e = t.me(mx + (mx - cx) * 0.3, my + (my - cy) * 0.3);
    e.mods.ctrl = true;
    t.paint();
    t.ed.mouseDown(e);
    t.ed.mouseUp(e);
  }
  EXPECT_EQ(faces0 + 1, t.ed.mesh().faces.size());
  EXPECT_EQ("Poly Build", t.commits.back().label);
  t.key("escape");
  EXPECT_FALSE(t.ed.polyBuild);

  // E on a border edge (no faces selected): a new face grows from it
  t.ed.setSelectMode(SelectMode::Edge);
  ASSERT_TRUE(borderEdges(t.ed.mesh(), border));
  t.ed.selectVerts({border[0].first, border[0].second});
  const size_t faces1 = t.ed.mesh().faces.size();
  t.move(160, 120);
  t.key("e");
  t.move(180, 100);
  t.click(180, 100);
  EXPECT_EQ(faces1 + 1, t.ed.mesh().faces.size());
  EXPECT_EQ("Extrude Edges", t.commits.back().label);

  // Alt+E: the extrude menu; Extrude Individual Faces from it
  t.ed.setSelectMode(SelectMode::Face);
  t.key("a");
  t.key("e", false, false, true);
  EXPECT_EQ("extrude", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  const size_t faces2 = t.ed.mesh().faces.size();
  t.move(160, 120);
  EXPECT_TRUE(t.ed.runAction("extrude:individual"));
  t.move(160, 90);
  t.click(160, 90);
  EXPECT_GT(t.ed.mesh().faces.size(), faces2);
  EXPECT_EQ("Extrude Individual Faces", t.commits.back().label);
}

TEST(Model3dEditor, RenderSizesOfTheMarket)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  const std::vector<MenuEntry> sizes = t.ed.menuItems("outres");
  ASSERT_GT(sizes.size(), 10u);
  EXPECT_TRUE(t.ed.runAction("outres:1920x1080"));
  EXPECT_EQ(1920, t.ed.model().render.w);
  EXPECT_EQ(1080, t.ed.model().render.h);
  EXPECT_EQ("Full HD 1080p", resolutionName(1920, 1080));
  bool checked = false;
  for (const MenuEntry& e : sizes)
    if (e.id == "outres:1920x1080") checked = true;
  EXPECT_TRUE(checked);
  // the preview renders small, with the same shape
  int w = 0, h = 0;
  const std::vector<uint32_t> px = t.ed.renderFrame(1, true, nullptr, w, h, 192, 192);
  EXPECT_EQ(192, w);
  EXPECT_EQ(108, h);
  EXPECT_EQ(size_t(w) * h, px.size());
  EXPECT_EQ("Output Resolution", t.commits.back().label);
}

TEST(Model3dEditor, MeshToolsColumnAtTheLeft)
{
  Fixture t(800, 600);
  auto tools = [&] {
    std::vector<HeaderItem> list;
    for (const HeaderItem& it : t.ed.headerItems(nullptr))
      if (it.id.rfind("mt:", 0) == 0) list.push_back(it);
    return list;
  };
  t.ed.addPrimitive("Cube");
  EXPECT_TRUE(tools().empty());   // only in Edit Mode
  t.key("tab");
  const std::vector<HeaderItem> col = tools();
  ASSERT_GE(col.size(), 12u);
  // one column at the left, under the gizmo bar, top to bottom, with a tip for each tool
  int gzBottom = 0;
  for (const HeaderItem& it : t.ed.headerItems(nullptr))
    if (it.id.rfind("gz_", 0) == 0) gzBottom = std::max(gzBottom, it.y + it.h);
  for (size_t i = 0; i < col.size(); ++i) {
    EXPECT_EQ(col[0].x, col[i].x);
    EXPECT_LT(col[i].x, 800 / 4);
    EXPECT_GT(col[i].y, gzBottom);
    EXPECT_FALSE(col[i].tip.empty());
    if (i) EXPECT_GT(col[i].y, col[i - 1].y);
  }
  // a button starts its tool, and shows it on
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.selectFaces({topFace(t.ed.mesh())});
  EXPECT_TRUE(t.ed.runAction("mt:inset"));
  EXPECT_EQ(MeshTool::Inset, t.ed.meshTool());
  for (const HeaderItem& it : tools())
    EXPECT_EQ(it.id == "mt:inset", it.on);
  t.key("escape");
  EXPECT_EQ(MeshTool::None, t.ed.meshTool());
  // a short view: the column wraps into a second one at its right
  Fixture s(800, 260);
  s.ed.addPrimitive("Cube");
  s.key("tab");
  int xs = 0;
  std::set<int> cols;
  for (const HeaderItem& it : s.ed.headerItems(nullptr))
    if (it.id.rfind("mt:", 0) == 0) { cols.insert(it.x); ++xs; EXPECT_LE(it.y + it.h, 260); }
  EXPECT_GE(xs, 12);
  EXPECT_GT(cols.size(), 1u);
}

TEST(Model3dEditor, AnExtrudedVertexCanBePicked)
{
  // two objects: Edit Mode edits only the selected one
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Vertex);
  const int nv = int(t.ed.mesh().verts.size());
  // a vertex of the edited cube that faces the camera
  int v = -1;
  double vx = 0, vy = 0;
  for (int i = nv - 1; i >= 0 && v < 0; --i) {
    double x, y;
    if (!t.ed.toScreen(t.ed.mesh().verts[size_t(i)].p, x, y)) continue;
    t.click(x, y);
    if (t.ed.selectedVerts() == std::set<int>{i}) { v = i; vx = x; vy = y; }
  }
  ASSERT_GE(v, 0);
  t.move(vx, vy);
  t.key("e");
  t.move(vx + 40, vy - 30);
  t.click(vx + 40, vy - 30);
  ASSERT_EQ(size_t(nv + 1), t.ed.mesh().verts.size());
  const int tip = nv;
  EXPECT_EQ(std::set<int>{tip}, t.ed.selectedVerts());
  // the tip is a vertex like the others: deselect, then click on it
  double tx, ty;
  ASSERT_TRUE(t.ed.toScreen(t.ed.mesh().verts[size_t(tip)].p, tx, ty));
  t.ed.runAction("deselect");
  EXPECT_TRUE(t.ed.selectedVerts().empty());
  t.click(tx, ty);
  EXPECT_EQ(std::set<int>{tip}, t.ed.selectedVerts());
  // and extrudes again from there
  t.move(tx, ty);
  t.key("e");
  t.move(tx + 30, ty);
  t.click(tx + 30, ty);
  EXPECT_EQ(size_t(nv + 2), t.ed.mesh().verts.size());
  EXPECT_EQ(std::set<int>{nv + 1}, t.ed.selectedVerts());
}


TEST(Model3dEditor, BevelAndInsetLikeBlender)
{
  // the 4 edges around a face of a cube, 3 segments: the arcs of two strips meeting at a
  // corner are shared, so only quads (no flat patches at the corners)
  Fixture t;
  t.ed.addPrimitive("Cube");
  Mesh m = t.ed.mesh();
  const Face f = m.faces[0];
  std::set<EdgeKey> E;
  for (size_t k = 0; k < f.v.size(); ++k) E.insert(edgeKey(f.v[k], f.v[(k + 1) % f.v.size()]));
  bevelEdges(m, E, 0.1, 3);
  EXPECT_EQ(20u, m.verts.size());
  EXPECT_EQ(18u, m.faces.size());
  for (const Face& g : m.faces) EXPECT_EQ(4u, g.v.size());

  // Inset grows as the mouse goes toward the center, Bevel as it goes away
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Face);
  const int top = topFace(t.ed.mesh());
  t.ed.selectFaces({top});
  double cx, cy;
  t.at(centerOf(t.ed.mesh()), cx, cy);
  auto area = [&] {   // the size of the inset face on screen
    const Face& g = t.ed.mesh().faces[size_t(top)];
    double x0 = 1e9, x1 = -1e9;
    for (int v : g.v) {
      double x, y;
      t.at(t.ed.mesh().verts[size_t(v)].p, x, y);
      x0 = std::min(x0, x);
      x1 = std::max(x1, x);
    }
    return x1 - x0;
  };
  const double w0 = area();
  t.move(cx + 80, cy);
  t.key("i");
  t.move(cx + 120, cy);   // away: nothing
  EXPECT_NEAR(w0, area(), 0.5);
  t.move(cx + 50, cy);    // toward the center: thicker
  EXPECT_LT(area(), w0 - 2);
  t.key("escape");
  t.ed.setSelectMode(SelectMode::Edge);
  t.ed.selectVerts({f.v[0], f.v[1]});
  const size_t nv = t.ed.mesh().verts.size();
  t.move(cx + 80, cy);
  t.key("b", false, true);
  t.move(cx + 50, cy);    // toward the center: nothing
  EXPECT_EQ(nv, t.ed.mesh().verts.size());
  t.move(cx + 120, cy);   // away: a bevel
  EXPECT_GT(t.ed.mesh().verts.size(), nv);
  t.key("escape");
}

TEST(Model3dEditor, OneMeshToolAtATime)
{
  Fixture t(800, 600);
  t.ed.addPrimitive("Cube");
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Face);
  t.ed.selectFaces({topFace(t.ed.mesh())});
  auto lit = [&] {
    std::vector<std::string> on;
    for (const HeaderItem& it : t.ed.headerItems(nullptr))
      if (it.id.rfind("mt:", 0) == 0 && it.on) on.push_back(it.id);
    return on;
  };
  EXPECT_TRUE(t.ed.runAction("mt:polybuild"));
  EXPECT_EQ(std::vector<std::string>{"mt:polybuild"}, lit());
  EXPECT_TRUE(t.ed.runAction("mt:loopcut"));
  EXPECT_FALSE(t.ed.polyBuild);
  EXPECT_EQ(std::vector<std::string>{"mt:loopcut"}, lit());
  EXPECT_TRUE(t.ed.runAction("mt:inset"));
  EXPECT_EQ(MeshTool::Inset, t.ed.meshTool());
  EXPECT_EQ(std::vector<std::string>{"mt:inset"}, lit());
  t.key("escape");
  EXPECT_TRUE(lit().empty());
  // the keys too: Poly Build on, then E (extrude) turns it off
  EXPECT_TRUE(t.ed.runAction("mt:polybuild"));
  t.move(400, 300);
  t.key("e");
  EXPECT_FALSE(t.ed.polyBuild);
  t.key("escape");
}

TEST(Model3dEditor, CameraAndBoneGizmosFollowTheOrientation)
{
  Fixture t(400, 300);
  t.ed.runAction("add:Camera");   // aligned to the view: turned
  ASSERT_EQ(1, t.ed.selectedCamera());
  // at the origin, in front of the view (it was made where the eye is)
  t.ed.sideOpen = true;
  t.ed.sideTab = "item";
  for (int i = 0; i < 3; ++i) t.ed.sideSet("cam.loc", i, 0);
  t.ed.sideOpen = false;
  Vec3 P0, F, R, U;
  cameraBasis(t.ed.model().cameras[0], P0, F, R, U);
  EXPECT_LT(std::sqrt(dot(P0, P0)), 1e-6);
  // Local: the camera's own axes, not the world's
  t.ed.orientation = Orientation::Local;
  const Axes loc = t.ed.orientAxes(Orientation::Local);
  EXPECT_GT(dot(loc[0], R), 0.999);
  EXPECT_GT(dot(loc[1], U), 0.999);
  EXPECT_LT(std::abs(dot(loc[0], kGlobalAxes[0])), 0.999);
  t.drag(100, 100, 160, 100, Button::Middle);
  t.ed.selectCamera(1);
  // G, then X: along the camera's X; X again: along the world's X; again: free
  const double px = 200, py = 150;
  t.move(px, py);
  t.key("g");
  t.key("x");
  EXPECT_NE(std::string::npos, t.ed.message().find("Local X"));
  t.move(px + 40, py + 10);
  Vec3 P1, F1, R1, U1;
  cameraBasis(t.ed.model().cameras[0], P1, F1, R1, U1);
  const Vec3 d1{{P1[0] - P0[0], P1[1] - P0[1], P1[2] - P0[2]}};
  ASSERT_GT(std::sqrt(dot(d1, d1)), 1e-3);
  EXPECT_GT(std::abs(dot(normalize(d1), R)), 0.999);
  t.key("x");
  EXPECT_NE(std::string::npos, t.ed.message().find("Global X"));
  t.move(px + 60, py + 10);
  Vec3 P2;
  cameraBasis(t.ed.model().cameras[0], P2, F1, R1, U1);
  const Vec3 d2{{P2[0] - P0[0], P2[1] - P0[1], P2[2] - P0[2]}};
  ASSERT_GT(std::sqrt(dot(d2, d2)), 1e-3);
  EXPECT_GT(std::abs(dot(normalize(d2), kGlobalAxes[0])), 0.999);
  t.key("x");
  EXPECT_NE(std::string::npos, t.ed.message().find("free"));
  t.key("escape");

  // Bone Edit: Local is the bone's axes, as in Pose Mode (not the mesh object's)
  t.ed.runAction("add:armature");
  t.ed.runAction("animmode:pose");
  t.ed.selectBones({1}, 1);
  const Axes pose = t.ed.orientAxes(Orientation::Local);
  t.ed.runAction("animmode:bones");
  t.ed.selectBones({1}, 1);
  const Axes edit = t.ed.orientAxes(Orientation::Local);
  for (int i = 0; i < 3; ++i) EXPECT_GT(dot(pose[size_t(i)], edit[size_t(i)]), 0.999) << i;
  // Local Z points along the bone, from the head to the tail (the thin end)
  const Bone& bn = t.ed.model().anim.bones[0];
  const Vec3 along = normalize(Vec3{{bn.tail[0] - bn.head[0], bn.tail[1] - bn.head[1], bn.tail[2] - bn.head[2]}});
  EXPECT_GT(dot(edit[2], along), 0.999);
  EXPECT_NEAR(0, dot(edit[0], along), 1e-9);
  EXPECT_NEAR(0, dot(edit[0], edit[1]), 1e-9);
  // a tilted bone too, with the same handedness as the world's axes
  const Vec3 h{{0, 0, 0}}, tl{{1, 2, 0.5}};
  const Axes ax = boneRestAxes(h, tl);
  EXPECT_GT(dot(ax[2], normalize(tl)), 0.999);
  const Vec3 c = cross(ax[0], ax[2]);
  EXPECT_GT(dot(c, ax[1]), 0.999);   // as X x Z = Y for the world's axes
  const Axes along2 = boneRestAxes(h, Vec3{{2, 0, 0}});   // along X: still a frame
  EXPECT_GT(dot(along2[2], Vec3{{1, 0, 0}}), 0.999);
}

TEST(Model3dEditor, MeshMenuFitsWithSubmenus)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.key("tab");
  const std::vector<MenuEntry> top = t.ed.menuItems("mesh");
  EXPECT_LE(top.size(), 24u);   // short enough for a small screen
  // every action is still there, in the menu or in its submenus
  std::set<std::string> ids;
  for (const MenuEntry& e : top) {
    if (e.id.rfind("sub:", 0) == 0) {
      const std::vector<MenuEntry> sub = t.ed.menuItems(e.id.substr(4));
      EXPECT_FALSE(sub.empty()) << e.id;
      for (const MenuEntry& s : sub) ids.insert(s.id);
    }
    else ids.insert(e.id);
  }
  for (const char* id : {"grab", "rotate", "scale", "extrude", "extrude:normals", "inset", "bevel", "bevelverts",
                         "loopcut", "knife", "polybuild", "duplicate", "fill", "merge", "weld", "separate",
                         "delete", "smooth", "edgeslide", "vertexslide", "shrink", "rip", "ripfill", "flip",
                         "normout", "normin", "doublesided", "rot90cw", "rot90ccw", "mirror", "selectall",
                         "deselect", "linked", "frame", "hide", "hideunsel", "reveal"})
    EXPECT_TRUE(ids.count(id)) << id;
}

TEST(Model3dEditor, CtrlPLinksMeshesToTheArmature)
{
  // as in Blender: the mesh, then the armature last (Shift+click), Ctrl+P
  auto setup = [](Fixture& t) {
    t.ed.addPrimitive("Cube");
    t.ed.runAction("add:armature");
    t.ed.runAction("objmode");
    t.ed.runAction("selectall");
    t.ed.selectArmature(true);
    t.key("p", false, true);
    EXPECT_EQ("parent", t.ed.pendingMenu);
    t.ed.pendingMenu.clear();
  };
  // moves the armature alone along X; returns how far the cube's first vertex went
  auto moveArmature = [](Fixture& t) {
    const Vec3 v0 = t.ed.model().verts[0].p;
    const Vec3 h0 = t.ed.model().anim.bones[0].head;
    t.ed.runAction("deselect");
    t.ed.selectArmature(true);
    t.move(200, 150);
    t.key("g");
    t.key("x");
    t.move(260, 150);
    t.click(260, 150);
    const Vec3 v1 = t.ed.model().verts[0].p;
    const Vec3 h1 = t.ed.model().anim.bones[0].head;
    EXPECT_GT(std::abs(h1[0] - h0[0]), 0.05);   // the armature moved
    return std::array<double, 2>{{v1[0] - v0[0], h1[0] - h0[0]}};
  };
  {
    Fixture t(400, 300);
    setup(t);
    EXPECT_TRUE(t.ed.runAction("par:autoweights"));
    const auto d = moveArmature(t);
    EXPECT_NEAR(d[1], d[0], 1e-9);   // the cube went with it
  }
  {
    Fixture t(400, 300);
    setup(t);
    bool objOk = false;
    for (const MenuEntry& e : t.ed.menuItems("parent"))
      if (e.id == "par:object") objOk = e.enabled;
    EXPECT_TRUE(objOk);
    EXPECT_TRUE(t.ed.runAction("par:object"));   // a child without weights
    const int id = *t.ed.selectedObjects().begin();
    EXPECT_TRUE(objFlag(t.ed.model(), id, kArmChild));
    // kept in the file
    Mesh back;
    ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
    EXPECT_TRUE(objFlag(back, id, kArmChild));
    const auto d = moveArmature(t);
    EXPECT_NEAR(d[1], d[0], 1e-9);
    // Alt+P on the cube: it stays where it is when the armature moves
    t.ed.runAction("deselect");
    t.ed.selectObjects({id}, id);
    t.key("p", false, false, true);
    EXPECT_FALSE(objFlag(t.ed.model(), id, kArmChild));
    const auto e = moveArmature(t);
    EXPECT_NEAR(0, e[0], 1e-9);
  }
}

TEST(Model3dEditor, CtrlGAssignsVerticesToABone)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  t.ed.runAction("add:armature");
  t.ed.runAction("objmode");
  t.ed.runAction("selectall");
  t.ed.selectArmature(true);
  t.ed.runAction("par:empty");   // Empty Groups: linked, no weights yet
  for (const Vertex& v : t.ed.model().verts) EXPECT_TRUE(v.weights.empty());
  // Edit Mode: the top vertices, Ctrl+G, Assign to the bone
  t.ed.runAction("deselect");
  t.ed.selectObjects({1}, 1);
  t.key("tab");
  t.ed.setSelectMode(SelectMode::Vertex);
  std::set<int> topV;
  for (int v : t.ed.mesh().faces[size_t(topFace(t.ed.mesh()))].v) topV.insert(v);
  t.ed.selectVerts(topV);
  t.key("g", false, true);
  EXPECT_EQ("vgroups", t.ed.pendingMenu);
  t.ed.pendingMenu.clear();
  bool assign = false;
  for (const MenuEntry& e : t.ed.menuItems("vgassign"))
    if (e.id == "vg:assign:1") assign = e.enabled;
  EXPECT_TRUE(assign);
  EXPECT_TRUE(t.ed.runAction("vg:assign:1"));
  EXPECT_EQ("Assign to Bone", t.commits.back().label);
  for (int v = 0; v < int(t.ed.mesh().verts.size()); ++v) {
    const auto& w = t.ed.mesh().verts[size_t(v)].weights;
    if (topV.count(v)) {
      ASSERT_EQ(1u, w.size());
      EXPECT_DOUBLE_EQ(1.0, w.at(1));
    }
    else
      EXPECT_TRUE(w.empty());
  }
  EXPECT_TRUE(t.ed.runAction("vg:remove:1"));
  for (int v : topV) EXPECT_TRUE(t.ed.mesh().verts[size_t(v)].weights.empty());
}

TEST(Model3dEditor, PoseModeKeepsTheOtherObjects)
{
  auto covered = [](Fixture& t) {
    t.paint();
    int n = 0;
    for (uint32_t c : t.ed.buffer().col) n += (c >> 24) >= 0x80;
    return n;
  };
  for (int variant = 0; variant < 3; ++variant) {
    Fixture t(400, 300);
    t.ed.addPrimitive("Cube");
    const int a = t.ed.activeObject();
    t.ed.cursor3d = {{3, 0, 0}};
    t.ed.addPrimitive("Cube");
    t.ed.cursor3d = {{0, 0, 0}};
    if (variant >= 1) {
      t.ed.runAction("add:armature");
      t.ed.runAction("objmode");
      t.ed.runAction("deselect");
      t.ed.selectObjects({a}, a);
      t.ed.selectArmature(true);
      t.key("p", false, true);
      t.ed.pendingMenu.clear();
      t.ed.runAction(variant == 1 ? "par:autoweights" : "par:object");
    }
    t.ed.runAction("objmode");
    const int before = covered(t);
    t.ed.setAnimMode(Editor::AnimMode::Pose);
    const int pose = covered(t);
    EXPECT_NEAR(before, pose, before / 20) << variant;
  }
}

// UV Editing shows the active material's own texture; the default material (no
// material) has none, and nothing is painted on it
TEST(Model3dEditor, UvEditingShowsTheMaterialTexture)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.uvResize(300, 300);
  std::vector<uint32_t> none, mat;
  int w = 0, h = 0;
  EXPECT_EQ(nullptr, t.ed.uvImage(w, h));
  t.ed.uvPaint(none);
  int red = 0;
  for (uint32_t c : none) red += (c & 0xffffff) == 0x0000ff;
  EXPECT_EQ(0, red);
  // the model's sprite is not a texture: the faces are the default gray
  t.ed.shading = false;
  t.paint();
  double x, y;
  t.at({{0, 0.5, 0}}, x, y);
  const size_t at = size_t(y / t.ed.pixelSize()) * t.ed.buffer().w + size_t(x / t.ed.pixelSize());
  EXPECT_EQ(kDefaultMaterialColor, t.ed.buffer().col[at] | 0xff000000u);
  EXPECT_FALSE(t.ed.paintableFace(0));
  // painting there: nothing, and the message says why
  std::vector<PaintEvent> events;
  t.ed.onPaint = [&](const PaintEvent& e) { events.push_back(e); };
  t.ed.tool = ToolAction::Paint;
  t.ed.mouseDown(t.me(x, y));
  t.ed.mouseUp(t.me(x, y));
  EXPECT_TRUE(events.empty());
  EXPECT_NE(std::string::npos, t.ed.message().find("default material"));
  // the fill of the selected faces too
  t.ed.setObjectMode(false);
  t.ed.selectFaces({0, 1});
  t.ed.tool = ToolAction::Fill;
  t.ed.mouseDown(t.me(5, 5));
  t.ed.mouseUp(t.me(5, 5));
  EXPECT_TRUE(events.empty());
  // UV Editing (Paint allowed): nothing either
  t.ed.uvPaintAllowed = true;
  t.ed.tool = ToolAction::Paint;
  double ux, uy;
  t.ed.uvToScreen(4, 4, ux, uy);
  t.ed.uvMouseDown(t.me(ux, uy));
  t.ed.uvMouseUp(t.me(ux, uy));
  EXPECT_TRUE(events.empty());
  // a material with its own texture (red, 32 x 16): shown, its size, painted
  t.textured(std::vector<uint32_t>(32 * 16, 0xff0000ffu), 32, 16);
  ASSERT_NE(nullptr, t.ed.uvImage(w, h));
  EXPECT_EQ(32, w);
  EXPECT_EQ(16, h);
  t.ed.uvPaint(mat);
  red = 0;
  for (uint32_t c : mat) red += (c & 0xffffff) == 0x0000ff;
  EXPECT_GT(red, 500);
  EXPECT_TRUE(t.ed.paintableFace(0));
  t.ed.uvToScreen(4, 4, ux, uy);
  t.ed.uvMouseDown(t.me(ux, uy));
  t.ed.uvMouseUp(t.me(ux, uy));
  ASSERT_FALSE(events.empty());
  EXPECT_EQ(PaintEvent::Begin, events[0].kind);
  EXPECT_EQ(1, events[0].mat);
}

TEST(Model3dEditor, ChildrenFollowTheirParent)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  const int a = t.ed.activeObject();
  t.ed.cursor3d = {{3, 0, 0}};
  t.ed.addPrimitive("Cube");
  const int b = t.ed.activeObject();
  t.ed.cursor3d = {{0, 0, 0}};
  // b the child, a the parent (active, selected last)
  t.ed.selectObjects({a, b}, a);
  t.ed.runAction("par:object");
  ASSERT_EQ(a, t.ed.model().anim.objs.at(b).parent);
  auto centerOf = [&](int obj) {
    Vec3 lo{{1e9, 1e9, 1e9}}, hi{{-1e9, -1e9, -1e9}};
    for (const Face& f : t.ed.model().faces)
      if (f.obj == obj)
        for (int v : f.v)
          for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], t.ed.model().verts[v].p[i]);
            hi[i] = std::max(hi[i], t.ed.model().verts[v].p[i]);
          }
    return Vec3{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  };
  t.ed.sideOpen = true;
  t.ed.sideTab = "item";

  // the parent alone moves 1 along X: the child goes with it
  t.ed.selectObjects({a}, a);
  t.ed.sideSet("loc", 0, 1);
  EXPECT_NEAR(1, centerOf(a)[0], 1e-9);
  EXPECT_NEAR(4, centerOf(b)[0], 1e-9);
  // the origins go too (the pose pivots)
  EXPECT_NEAR(1, t.ed.model().anim.objs.at(a).origin[0], 1e-9);
  EXPECT_NEAR(4, t.ed.model().anim.objs.at(b).origin[0], 1e-9);

  // the parent turns 90° around Z: the child turns around it
  t.ed.sideSet("rot", 2, 90);
  const Vec3 cb = centerOf(b);
  EXPECT_NEAR(1, cb[0], 1e-6);
  EXPECT_NEAR(3, std::abs(cb[2]), 1e-6);   // 3 away along the world's Y now

  // G with the mouse: the child follows too
  const Vec3 b0 = centerOf(b), a0 = centerOf(a);
  t.move(200, 150);
  t.key("g");
  t.key("x");
  t.move(260, 150);
  t.click(260, 150);
  const double da = centerOf(a)[0] - a0[0], db = centerOf(b)[0] - b0[0];
  EXPECT_GT(std::abs(da), 0.05);
  EXPECT_NEAR(da, db, 1e-9);

  // the child's Item tab: its location from the parent, along the parent's axes
  t.ed.selectObjects({b}, b);
  bool parentRow = false, rel = false;
  for (const SideItem& it : t.ed.sideItems()) {
    parentRow |= it.kind == SideItem::Info && it.label == "Parent";
    rel |= it.label == "Location (from parent)";
  }
  EXPECT_TRUE(parentRow);
  EXPECT_TRUE(rel);
  // before the turn it was 3 along X: along the parent's turned X it still is
  EXPECT_NEAR(3, std::abs(t.ed.sideValue("loc", 0)), 1e-6);
  EXPECT_NEAR(0, t.ed.sideValue("loc", 1), 1e-6);
  EXPECT_NEAR(0, t.ed.sideValue("loc", 2), 1e-6);
  // setting it moves the child along the parent's axis; the parent stays
  const Vec3 pa = centerOf(a);
  const double was = t.ed.sideValue("loc", 0);
  t.ed.sideSet("loc", 0, was + (was > 0 ? 1 : -1));
  EXPECT_NEAR(4, std::abs(t.ed.sideValue("loc", 0)), 1e-6);
  EXPECT_NEAR(pa[0], centerOf(a)[0], 1e-9);
  EXPECT_NEAR(pa[2], centerOf(a)[2], 1e-9);
  // moving the child alone does not move the parent
  t.ed.sideSet("loc", 2, 1);
  EXPECT_NEAR(pa[1], centerOf(a)[1], 1e-9);
}

TEST(Model3dEditor, WeightBrushSlider)
{
  Fixture t(400, 1400);   // tall: the Rig tab without scrolling
  t.ed.addPrimitive("Cube");
  t.ed.runAction("add:armature");
  t.ed.runAction("animmode:weight");
  ASSERT_TRUE(t.ed.animMode() == Editor::AnimMode::Weight);
  t.ed.sideOpen = true;
  t.ed.sideTab = "rig";
  auto slider = [&](const std::string& id) {
    for (const SideItem& it : t.ed.sideItems())
      if (it.kind == SideItem::Slider && it.id == id) return it;
    return SideItem();
  };
  SideItem r = slider("an.wRadius");
  ASSERT_EQ(SideItem::Slider, r.kind);
  EXPECT_DOUBLE_EQ(Editor::kBrushMin, r.lo);
  EXPECT_DOUBLE_EQ(Editor::kBrushMax, r.hi);
  EXPECT_DOUBLE_EQ(t.ed.weightRadius, r.val);
  EXPECT_FALSE(r.tip.empty());
  EXPECT_EQ(SideItem::Slider, slider("an.wValue").kind);
  // while painting weights the brush comes first in the tab, before the armature's settings
  for (const SideItem& it : t.ed.sideItems())
    if (it.kind == SideItem::Head && it.label == "Armature") EXPECT_GT(it.y, r.y);
  // the bar sets it (whole pixels, within the limits)
  t.ed.sideSet("an.wRadius", -1, 50.4);
  EXPECT_DOUBLE_EQ(50, t.ed.weightRadius);
  EXPECT_DOUBLE_EQ(50, slider("an.wRadius").val);
  t.ed.sideSet("an.wRadius", -1, 1000);
  EXPECT_DOUBLE_EQ(Editor::kBrushMax, t.ed.weightRadius);
  t.ed.sideSet("an.wValue", -1, 0.333);
  EXPECT_DOUBLE_EQ(0.33, t.ed.weightValue);
  // [ and ] in the view
  t.ed.sideSet("an.wRadius", -1, 20);
  t.key("]");
  EXPECT_DOUBLE_EQ(25, t.ed.weightRadius);
  t.key("[");
  EXPECT_DOUBLE_EQ(20, t.ed.weightRadius);
  for (int i = 0; i < 40; ++i) t.key("[");
  EXPECT_DOUBLE_EQ(Editor::kBrushMin, t.ed.weightRadius);
}

TEST(Model3dEditor, OutlinerNestsTheArmaturesChildren)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  const int cube = t.ed.activeObject();
  t.ed.cursor3d = {{3, 0, 0}};
  t.ed.addPrimitive("Cube");
  t.ed.cursor3d = {{0, 0, 0}};
  t.ed.runAction("add:armature");
  t.ed.runAction("objmode");
  // the first cube, then the armature last: Ctrl+P > Object
  t.ed.runAction("deselect");
  t.ed.selectObjects({cube}, cube);
  t.ed.selectArmature(true);
  ASSERT_TRUE(t.ed.runAction("par:object"));
  ASSERT_TRUE(objFlag(t.ed.model(), cube, kArmChild));
  Outliner ol(t.ed);
  ol.resize(240, 400);
  ol.setOpen("scene", true, true);
  auto row = [&](const std::string& key) {
    for (const OutlinerRow& r : ol.rows())
      if (r.key == key) return r;
    return OutlinerRow();
  };
  const std::string ck = "obj:" + std::to_string(cube);
  const OutlinerRow arm = row("arm"), child = row(ck);
  ASSERT_EQ("arm", arm.key);
  ASSERT_EQ(ck, child.key);
  // under the armature, after its bone, not beside it
  EXPECT_EQ(arm.depth + 1, child.depth);
  EXPECT_GT(child.y, row("bone:1").y);
  EXPECT_GT(child.y, arm.y);
  // the other cube stays at the top
  const OutlinerRow other = row("obj:" + std::to_string(cube + 1));
  EXPECT_EQ(arm.depth, other.depth);
  // Clear Parent: beside the armature again, and no longer its child
  EXPECT_TRUE(ol.parentTo(ck, "scene"));
  EXPECT_FALSE(objFlag(t.ed.model(), cube, kArmChild));
  EXPECT_EQ(arm.depth, row(ck).depth);
  // dragging it onto the armature parents it again
  EXPECT_TRUE(ol.canParent(ck, "arm"));
  EXPECT_TRUE(ol.parentTo(ck, "arm"));
  EXPECT_TRUE(objFlag(t.ed.model(), cube, kArmChild));
  ol.setOpen("scene", true, true);
  EXPECT_EQ(row("arm").depth + 1, row(ck).depth);
}

TEST(Model3dEditor, SelectAllBones)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  const int cube = t.ed.activeObject();
  t.ed.runAction("add:armature");
  t.ed.runAction("add:bone");
  t.ed.runAction("add:bone");
  ASSERT_EQ(3u, t.ed.model().anim.bones.size());
  // Bone Edit: every bone and its joints
  t.ed.selectBones({}, 0);
  EXPECT_EQ(3, t.ed.selectAllBones());
  EXPECT_EQ((std::set<int>{1, 2, 3}), t.ed.selectedBones());
  // in the Armature menu and the Rig tab
  bool inMenu = false;
  for (const MenuEntry& e : t.ed.menuItems("armature")) inMenu |= e.id == "side:an.selBones" && e.enabled;
  EXPECT_TRUE(inMenu);
  t.ed.sideOpen = true;
  t.ed.sideTab = "rig";
  bool button = false;
  for (const SideItem& it : t.ed.sideItems()) button |= it.kind == SideItem::Button && it.id == "an.selBones";
  EXPECT_TRUE(button);
  // Pose Mode: only the bones (the selected cube is let go), not the hidden ones
  t.ed.runAction("animmode:pose");
  t.ed.selectObjects({cube}, cube);
  t.ed.selectBones({2}, 2);
  t.key("h");   // bone 2 hidden
  ASSERT_TRUE(t.ed.boneHidden(2));
  t.ed.selectObjects({cube}, cube);
  EXPECT_TRUE(t.ed.runAction("side:an.selBones"));
  EXPECT_EQ((std::set<int>{1, 3}), t.ed.selectedBones());
  EXPECT_TRUE(t.ed.selectedObjects().empty());
  bool inPose = false;
  for (const MenuEntry& e : t.ed.menuItems("pose")) inPose |= e.id == "side:an.selBones";
  EXPECT_TRUE(inPose);
  // Alt+H in Pose Mode shows bone 2 again; from Object Mode it goes to Pose Mode
  t.key("h", false, false, true);
  t.ed.setAnimMode(Editor::AnimMode::None);
  EXPECT_EQ(3, t.ed.selectAllBones());
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);

  // L: the same in Pose Mode and Bone Edit, and on the selected armature in Object Mode
  t.ed.selectBones({}, 0);
  t.key("l");
  EXPECT_EQ((std::set<int>{1, 2, 3}), t.ed.selectedBones());
  t.ed.runAction("animmode:bones");
  t.ed.selectBones({}, 0);
  t.key("l");
  EXPECT_EQ((std::set<int>{1, 2, 3}), t.ed.selectedBones());
  t.ed.setAnimMode(Editor::AnimMode::None);
  t.ed.runAction("deselect");
  t.ed.selectArmature(true);
  t.key("l");
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);
  EXPECT_EQ((std::set<int>{1, 2, 3}), t.ed.selectedBones());
}

TEST(Model3dEditor, CtrlLettersAreLeftToTheProgram)
{
  Fixture t(400, 300);
  t.ed.addPrimitive("Cube");
  auto press = [&](const std::string& k, bool ctrl) {
    KeyEvent e;
    e.key = k;
    e.mods.ctrl = ctrl;
    return t.ed.keyDown(e);
  };
  // Ctrl+S saves (the program's): no Scale starts; Ctrl+O, Ctrl+E, Ctrl+H, Ctrl+N... too
  t.move(200, 150);
  EXPECT_FALSE(press("s", true));
  EXPECT_FALSE(t.ed.dragging());
  for (const char* k : {"o", "e", "h", "n", "w", "q", "x", "i", "f", "k", "l", "m"}) {
    EXPECT_FALSE(press(k, true)) << k;
    EXPECT_FALSE(t.ed.dragging()) << k;
  }
  // in Edit Mode and Pose Mode as well
  t.key("tab");
  EXPECT_FALSE(press("s", true));
  EXPECT_FALSE(t.ed.dragging());
  t.key("tab");
  t.ed.runAction("add:armature");
  t.ed.runAction("animmode:pose");
  t.ed.selectBones({1}, 1);
  EXPECT_FALSE(press("s", true));
  EXPECT_FALSE(t.ed.dragging());
  // S alone still scales, and the 3D view's own Ctrl keys still work (Ctrl+P: the parent menu)
  t.ed.setAnimMode(Editor::AnimMode::None);
  t.ed.runAction("selectall");
  EXPECT_TRUE(press("s", false));
  EXPECT_TRUE(t.ed.dragging());
  t.key("escape");
  EXPECT_TRUE(press("p", true));
  EXPECT_EQ("parent", t.ed.pendingMenu);
}

TEST(Model3dEditor, MaterialTab)
{
  Fixture t(480, 1600);   // tall: every row of the tab fits
  t.ed.addPrimitive("Cube");   // selected, in Object Mode
  t.ed.layerNames = [] { return std::vector<std::string>{"Background", "Skin"}; };
  t.ed.fgColor = [] { return 0xff0000ffu; };
  int picked = 0;
  t.ed.onMaterialPicked = [&](int m) { picked = m; };
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  auto hasRow = [&](const std::string& id) {
    for (const SideItem& it : t.ed.sideItems())
      if (it.id == id) return true;
    return false;
  };
  EXPECT_EQ(0, t.ed.activeMaterial());
  EXPECT_TRUE(hasRow("mat.new"));
  EXPECT_FALSE(hasRow("mat.assign"));
  // New: the selected object's faces get it
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1u, t.ed.model().materials.size());
  EXPECT_EQ(1, t.ed.activeMaterial());
  EXPECT_EQ(1, picked);
  for (const Face& f : t.ed.model().faces) EXPECT_EQ(1, f.mat);
  EXPECT_TRUE(hasRow("mat.assign"));
  EXPECT_FALSE(hasRow("mat.texture"));   // the textures are the materials' own sprites
  EXPECT_FALSE(hasRow("mat.newTex"));
  // the color: a slider, and the foreground color
  t.ed.sideSet("mat.color", 1, 0.25);
  EXPECT_DOUBLE_EQ(0.25, t.ed.model().materials[0].color[1]);
  t.ed.runAction("side:mat.fg");
  EXPECT_DOUBLE_EQ(1, t.ed.model().materials[0].color[0]);
  EXPECT_DOUBLE_EQ(0, t.ed.model().materials[0].color[1]);
  // settings
  t.ed.runAction("side:mat.setalpha:1");
  EXPECT_EQ(kAlphaClip, t.ed.model().materials[0].alphaMode);
  EXPECT_TRUE(hasRow("mat.cutoff"));
  t.ed.runAction("side:mat.cull");
  EXPECT_TRUE(t.ed.model().materials[0].backfaceCulling);
  t.ed.runAction("side:mat.setwrap:1");
  EXPECT_EQ(kWrapClamp, t.ed.model().materials[0].wrap);
  t.ed.runAction("side:mat.setfilter:1");
  EXPECT_TRUE(t.ed.model().materials[0].linear);
  t.ed.sideSetText("mat.name", "Skin");
  EXPECT_EQ("Skin", t.ed.model().materials[0].name);
  // Duplicate, then in Edit Mode assign it to one face, select and deselect
  t.ed.runAction("side:mat.dup");
  ASSERT_EQ(2u, t.ed.model().materials.size());
  EXPECT_EQ("Skin.001", t.ed.model().materials[1].name);
  EXPECT_EQ(2, t.ed.activeMaterial());
  t.key("tab");
  ASSERT_FALSE(t.ed.objectMode());
  t.ed.selectFaces({0});
  t.ed.runAction("side:mat.assign");
  EXPECT_EQ(2, t.ed.model().faces[0].mat);
  EXPECT_EQ(1, t.ed.model().faces[1].mat);
  t.ed.selectFaces({});
  t.ed.runAction("side:mat.pick:1");
  t.ed.runAction("side:mat.select");
  EXPECT_EQ(5u, t.ed.selectedFaces().size());
  t.ed.runAction("side:mat.deselect");
  EXPECT_TRUE(t.ed.selectedFaces().empty());
  // Delete: its faces get none; Remove Unused deletes the materials no face uses
  t.ed.runAction("side:mat.pick:2");
  t.ed.runAction("side:mat.del");
  ASSERT_EQ(1u, t.ed.model().materials.size());
  EXPECT_EQ(0, t.ed.model().faces[0].mat);
  t.ed.runAction("side:mat.new");   // nothing selected: no face gets it
  ASSERT_EQ(2u, t.ed.model().materials.size());
  t.ed.runAction("side:mat.unused");
  EXPECT_EQ(1u, t.ed.model().materials.size());
  // each change is one undo step
  const size_t before = t.commits.size();
  t.ed.runAction("side:mat.unlit");
  EXPECT_EQ(before + 1, t.commits.size());
  EXPECT_NE(std::string::npos, t.commits.back().text.find("\nm "));
  // with the program: every new material gets its own texture sprite in the same undo step,
  // a duplicate a copy of the one it duplicates
  int keys = 0;
  t.ed.newSpriteKey = [&](const std::string&) { return "key" + std::to_string(++keys); };
  t.ed.runAction("side:mat.new");
  const int made = t.ed.activeMaterial();
  EXPECT_EQ("key1", t.ed.model().materials[size_t(made - 1)].sprite);
  ASSERT_EQ(1u, t.commits.back().newSprites.size());
  EXPECT_EQ("", t.commits.back().newSprites.at("key1"));
  t.ed.runAction("side:mat.dup");
  EXPECT_EQ("key2", t.ed.model().materials[size_t(t.ed.activeMaterial() - 1)].sprite);
  ASSERT_EQ(1u, t.commits.back().newSprites.size());
  EXPECT_EQ("key1", t.commits.back().newSprites.at("key2"));
  EXPECT_TRUE(hasRow("mat.editSprite"));
  EXPECT_FALSE(hasRow("mat.newSprite"));
}

TEST(Model3dEditor, PixelDensity)
{
  // a slanted face lies flat with its true shape: 1 x 1.41 units at 16 px per unit
  Mesh ramp;
  for (const Vec3& p : {Vec3{{0, 0, 0}}, Vec3{{1, 0, 0}}, Vec3{{1, 1, -1}}, Vec3{{0, 1, -1}}}) {
    Vertex v;
    v.p = p;
    ramp.verts.push_back(v);
  }
  Face f;
  f.v = {0, 1, 2, 3};
  f.uv.resize(4);
  ramp.faces.push_back(f);
  ASSERT_TRUE(pixelUnwrap(ramp, {0}, 16, 64, 64));
  const Rect r = uvBounds({&ramp.faces[0]});
  EXPECT_DOUBLE_EQ(16, r[2] - r[0]);
  EXPECT_DOUBLE_EQ(23, r[3] - r[1]);
  EXPECT_NEAR(16, measureDensity(ramp, {0}), 0.5);
  EXPECT_FALSE(pixelUnwrap(ramp, {0}, 64, 32, 32));   // it never shrinks
  const std::pair<int, int> need = pixelUnwrapSize(ramp, {0}, 64);
  EXPECT_GE(need.first, 66);
  EXPECT_GE(need.second, 92);

  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  EXPECT_DOUBLE_EQ(16, t.ed.density());
  t.ed.sideTab = "tool";
  t.ed.sideOpen = true;
  auto hasRow = [&](const std::string& id, const std::string& label = "") {
    for (const SideItem& it : t.ed.sideItems())
      if (it.id == id && (label.empty() || it.label == label)) return true;
    return false;
  };
  EXPECT_TRUE(hasRow("pd.density"));
  EXPECT_TRUE(hasRow("", "Default Material (UVs only)"));
  // the density is the model's: saved with it
  t.ed.sideSet("pd.density", -1, 8);
  EXPECT_DOUBLE_EQ(8, t.ed.model().density);
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  EXPECT_DOUBLE_EQ(8, back.density);
  // the presets
  const std::vector<MenuEntry> presets = t.ed.menuItems("side:pd.preset");
  ASSERT_EQ(4u, presets.size());
  t.ed.runAction(presets[2].id);
  EXPECT_DOUBLE_EQ(32, t.ed.density());
  // Pixel Art Unwrap at 8: every face at 8 px per unit, the painting goes along
  t.ed.sideSet("pd.density", -1, 8);
  std::vector<int> all;
  for (int i = 0; i < int(t.ed.model().faces.size()); ++i) all.push_back(i);
  t.ed.runAction("side:pd.unwrap");
  ASSERT_FALSE(t.commits.empty());
  EXPECT_EQ("Pixel Art Unwrap", t.commits.back().label);
  EXPECT_TRUE(t.commits.back().remap);
  EXPECT_EQ(0, t.commits.back().canvasW);
  EXPECT_NEAR(8, measureDensity(t.ed.model(), all), 0.5);
  EXPECT_FALSE(hasRow("pd.useMeasured"));
  // at 64 it does not fit in 64 x 64: nothing changes
  t.ed.sideSet("pd.density", -1, 64);
  EXPECT_TRUE(hasRow("pd.useMeasured"));
  const size_t n = t.commits.size();
  t.ed.runAction("side:pd.unwrap");
  EXPECT_EQ(n, t.commits.size());
  // Fit Texture and Unwrap: the default material has no texture to grow (the model's
  // sprite is not one), only its UVs are laid out
  t.ed.runAction("side:pd.fit");
  ASSERT_EQ(n + 1, t.commits.size());
  EXPECT_EQ("Fit Texture and Unwrap", t.commits.back().label);
  EXPECT_EQ(0, t.commits.back().canvasW);
  EXPECT_EQ(0, t.commits.back().canvasH);
  EXPECT_TRUE(t.commits.back().spriteSizes.empty());
  Mesh fitted;
  ASSERT_TRUE(deserialize(t.commits.back().text, fitted));
  EXPECT_NEAR(64, measureDensity(fitted, all), 1);
  // Use the Density of the UVs
  t.ed.sideSet("pd.density", -1, 8);
  t.ed.runAction("side:pd.useMeasured");
  EXPECT_NEAR(64, t.ed.density(), 1);
}

// texture edges: the dilation fills the transparent texels around the art with the nearest
// painted color; the bleed grows a fill past its faces without going over the others
TEST(Model3dEditor, TextureEdges)
{
  const uint32_t red = 0xff0000ffu, blue = 0xffff0000u;
  // 8 x 1: red at 1, blue at 6
  std::vector<uint32_t> row(8, 0);
  row[1] = red;
  row[6] = blue;
  std::vector<uint32_t> px = row;
  EXPECT_EQ(6, dilateTexels(px, 8, 1, 10));
  EXPECT_EQ(red, px[0]);
  EXPECT_EQ(red, px[3]);
  EXPECT_EQ(blue, px[4]);
  EXPECT_EQ(blue, px[7]);
  // the radius limits how far it goes
  px = row;
  EXPECT_EQ(4, dilateTexels(px, 8, 1, 1));
  EXPECT_EQ(red, px[2]);
  EXPECT_EQ(0u, px[3]);
  EXPECT_EQ(0u, px[4]);
  EXPECT_EQ(blue, px[5]);
  // crop: a dirty edge (a half transparent texel next to the art) is cleared and filled again
  std::vector<uint32_t> edge{red, red, red, 0x80ffffffu, 0, 0};
  EXPECT_EQ(3, dilateTexels(edge, 6, 1, 8, 1));
  for (uint32_t c : edge) EXPECT_EQ(red, c);
  // nothing painted, or nothing transparent: nothing changes
  std::vector<uint32_t> none(4, 0);
  EXPECT_EQ(0, dilateTexels(none, 2, 2, 4));
  std::vector<uint32_t> full(4, red);
  EXPECT_EQ(0, dilateTexels(full, 2, 2, 4, 1));
  // grow: two steps from 0,0, not into the blocked texel
  const std::vector<std::pair<int, int>> g = growTexels({{0, 0}}, 5, 5, 2, {{1, 1}});
  const std::set<std::pair<int, int>> gs(g.begin(), g.end());
  EXPECT_TRUE(gs.count({0, 0}));
  EXPECT_TRUE(gs.count({2, 0}));
  EXPECT_TRUE(gs.count({0, 2}));
  EXPECT_FALSE(gs.count({1, 1}));
  EXPECT_FALSE(gs.count({3, 0}));

  // the Pixel Density panel: the settings and the buttons
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.ed.sideTab = "tool";
  t.ed.sideOpen = true;
  auto hasRow = [&](const std::string& id) {
    for (const SideItem& it : t.ed.sideItems())
      if (it.id == id) return true;
    return false;
  };
  EXPECT_TRUE(hasRow("pd.bleed"));
  EXPECT_TRUE(hasRow("pd.dilateLayer"));
  EXPECT_TRUE(hasRow("pd.dilateTexture"));
  t.ed.sideSet("pd.bleed", -1, 40);
  EXPECT_EQ(16, t.ed.fillBleed);
  t.ed.sideSet("pd.dilRadius", -1, 8);
  EXPECT_EQ(8, t.ed.dilRadius);
  t.ed.sideSet("pd.dilCrop", -1, -3);
  EXPECT_EQ(0, t.ed.dilCrop);
  // without a material: a message, nothing asked to the host
  int asked = 0;
  bool whole = false;
  t.ed.onDilate = [&](int mat, bool w, int radius, int crop) {
    ++asked;
    whole = w;
    EXPECT_EQ(1, mat);
    EXPECT_EQ(8, radius);
    EXPECT_EQ(0, crop);
  };
  t.ed.runAction("side:pd.dilateLayer");
  EXPECT_EQ(0, asked);
  EXPECT_EQ(kNoMaterialPaint, t.ed.message());
  t.textured();
  t.ed.runAction("side:pd.dilateTexture");
  EXPECT_EQ(1, asked);
  EXPECT_TRUE(whole);
  // the fill bleed: past the face, not over the other faces of the texture
  t.ed.sideSet("pd.bleed", -1, 2);
  const std::set<std::pair<int, int>> mine = t.ed.coverTexels({0});
  const std::set<std::pair<int, int>> others = t.ed.coverTexels({1, 2, 3, 4, 5});
  const std::vector<std::pair<int, int>> grown =
    t.ed.bleedFill(std::vector<std::pair<int, int>>(mine.begin(), mine.end()), {0});
  EXPECT_GT(grown.size(), mine.size());
  for (const auto& p : grown) EXPECT_TRUE(mine.count(p) || !others.count(p));
  t.ed.sideSet("pd.bleed", -1, 0);
  EXPECT_EQ(mine.size(), t.ed.bleedFill(std::vector<std::pair<int, int>>(mine.begin(), mine.end()), {0}).size());
}

// UV groups: stacked faces share one UV spot, joined faces are one island; both are saved,
// listed in the Pixel Density panel and kept by the pixel art unwrap
TEST(Model3dEditor, UvGroups)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Face);
  // a face, one sharing an edge with it, and the one opposite
  int a = 0, b = -1, c = -1;
  for (int fi = 1; fi < int(t.ed.model().faces.size()); ++fi) {
    const size_t pieces = facePieces(t.ed.model(), {a, fi}).size();
    if (pieces == 1 && b < 0) b = fi;
    if (pieces == 2) c = fi;
  }
  ASSERT_GE(b, 0);
  ASSERT_GE(c, 0);
  auto sameSpot = [&](int f0, int f1) {
    const Rect r0 = uvBounds({&t.ed.model().faces[size_t(f0)]});
    const Rect r1 = uvBounds({&t.ed.model().faces[size_t(f1)]});
    return r0 == r1;
  };
  // the corners two faces share have the same UVs in both
  auto joinedUV = [&](int f0, int f1) {
    const Face& x = t.ed.model().faces[size_t(f0)];
    const Face& y = t.ed.model().faces[size_t(f1)];
    int shared = 0;
    for (size_t i = 0; i < x.v.size(); ++i)
      for (size_t k = 0; k < y.v.size(); ++k)
        if (x.v[i] == y.v[k]) {
          if (std::fabs(x.uv[i].u - y.uv[k].u) > 1e-6 || std::fabs(x.uv[i].v - y.uv[k].v) > 1e-6) return false;
          ++shared;
        }
    return shared == 2;
  };

  // Stack UVs: one spot
  t.ed.selectFaces({a, c});
  t.ed.runAction("uvstack");
  ASSERT_FALSE(t.commits.empty());
  EXPECT_EQ("Stack UVs", t.commits.back().label);
  EXPECT_GT(t.ed.model().faces[size_t(a)].stack, 0);
  EXPECT_EQ(t.ed.model().faces[size_t(a)].stack, t.ed.model().faces[size_t(c)].stack);
  EXPECT_TRUE(sameSpot(a, c));
  {   // saved with the model
    Mesh back;
    ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
    EXPECT_GT(back.faces[size_t(c)].stack, 0);
    EXPECT_EQ(back.faces[size_t(a)].stack, back.faces[size_t(c)].stack);
    EXPECT_EQ(0, back.faces[size_t(b)].stack);
  }
  // listed in the Pixel Density panel, with a menu for each group
  t.ed.sideTab = "tool";
  t.ed.sideOpen = true;
  auto hasRow = [&](const std::string& id) {
    for (const SideItem& it : t.ed.sideItems())
      if (it.id == id) return true;
    return false;
  };
  EXPECT_TRUE(hasRow("pd.sg:1"));
  EXPECT_FALSE(hasRow("pd.jg:1"));
  EXPECT_EQ(3u, t.ed.menuItems("side:pd.sg:1").size());
  // Select Linked UV Faces
  t.ed.selectFaces({a});
  t.ed.runAction("uvsellinked");
  EXPECT_EQ(2u, t.ed.selectedFaces().size());
  EXPECT_TRUE(t.ed.selectedFaces().count(c));
  // the pixel art unwrap of the whole model keeps them on one spot
  t.ed.runAction("selectall");
  t.ed.runAction("side:pd.unwrap");
  EXPECT_EQ("Pixel Art Unwrap", t.commits.back().label);
  EXPECT_TRUE(sameSpot(a, c));
  EXPECT_FALSE(sameSpot(a, b));

  // Keep UVs Together: two faces of different planes, one island
  t.ed.selectFaces({a, b});
  t.ed.runAction("uvjoin");
  EXPECT_EQ("Keep UVs Together", t.commits.back().label);
  EXPECT_TRUE(t.commits.back().remap);
  EXPECT_GT(t.ed.model().faces[size_t(b)].join, 0);
  EXPECT_EQ(t.ed.model().faces[size_t(a)].join, t.ed.model().faces[size_t(b)].join);
  EXPECT_TRUE(joinedUV(a, b));
  EXPECT_TRUE(hasRow("pd.jg:1"));
  // the unwrap keeps the island (and the stacked face on its spot)
  t.ed.runAction("selectall");
  t.ed.runAction("side:pd.unwrap");
  EXPECT_TRUE(joinedUV(a, b));
  EXPECT_TRUE(sameSpot(a, c));
  // faces that touch none of the others are left out
  t.ed.selectFaces({a, b});
  t.ed.runAction("uvrelease");
  EXPECT_EQ(0, t.ed.model().faces[size_t(a)].join);
  t.ed.selectFaces({a, c});
  t.ed.runAction("uvjoin");
  EXPECT_EQ(0, t.ed.model().faces[size_t(a)].join);
  EXPECT_EQ(0, t.ed.model().faces[size_t(c)].join);
  t.ed.selectFaces({a, b});
  t.ed.runAction("uvjoin");
  EXPECT_GT(t.ed.model().faces[size_t(a)].join, 0);
  // Unstack: a stack of one face is no stack; the UVs stay
  const Rect before = uvBounds({&t.ed.model().faces[size_t(c)]});
  t.ed.selectFaces({c});
  t.ed.runAction("uvunstack");
  EXPECT_EQ(0, t.ed.model().faces[size_t(a)].stack);
  EXPECT_EQ(0, t.ed.model().faces[size_t(c)].stack);
  EXPECT_TRUE(before == uvBounds({&t.ed.model().faces[size_t(c)]}));
  // Release All from the panel
  t.ed.runAction("side:pd.jgclear");
  EXPECT_EQ(0, t.ed.model().faces[size_t(a)].join);
  EXPECT_EQ(0, t.ed.model().faces[size_t(b)].join);
}

// the eyes of a material's texture sprite layers keyed along the animation: saved with the
// model and in each track
TEST(Model3dEditor, MaterialLayerKeys)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.textured();
  t.ed.spriteFrames = 4;
  // hidden at frame 3: shown until then (the eye as it was), hidden from there
  t.ed.setFrame(3);
  t.ed.keyMaterialLayers("tex", {{"Shadow", false}});
  ASSERT_FALSE(t.commits.empty());
  EXPECT_EQ("Layer Visibility Key", t.commits.back().label);
  const Mesh& m = t.ed.model();
  EXPECT_TRUE(materialLayerShown(m, 1, "Shadow", 1, false));
  EXPECT_TRUE(materialLayerShown(m, 1, "Shadow", 2, false));
  EXPECT_FALSE(materialLayerShown(m, 1, "Shadow", 3, true));
  EXPECT_FALSE(materialLayerShown(m, 1, "Shadow", 4, true));
  // a layer without keys: its eye
  EXPECT_TRUE(materialLayerShown(m, 1, "Base", 3, true));
  EXPECT_FALSE(materialLayerShown(m, 1, "Base", 3, false));
  // another sprite: nothing
  const size_t n = t.commits.size();
  t.ed.keyMaterialLayers("other", {{"Shadow", true}});
  EXPECT_EQ(n, t.commits.size());
  // saved with the model, names with spaces included
  t.ed.setFrame(4);
  t.ed.keyMaterialLayers("tex", {{"Rim Light", true}});
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  EXPECT_FALSE(materialLayerShown(back, 1, "Shadow", 3, true));
  EXPECT_TRUE(materialLayerShown(back, 1, "Shadow", 2, false));
  EXPECT_TRUE(materialLayerShown(back, 1, "Rim Light", 4, false));
  EXPECT_FALSE(materialLayerShown(back, 1, "Rim Light", 3, true));
  // each track keeps its own
  Mesh tracks = t.ed.model();
  newAction(tracks, "Walk", false, 0);
  EXPECT_TRUE(tracks.materials[0].layerKeys.empty());
  ASSERT_TRUE(setAction(tracks, 1));
  EXPECT_FALSE(materialLayerShown(tracks, 1, "Shadow", 3, true));
  Mesh tracksBack;
  ASSERT_TRUE(deserialize(serialize(tracks), tracksBack));
  ASSERT_TRUE(setAction(tracksBack, 2));
  ASSERT_TRUE(setAction(tracksBack, 1));
  EXPECT_FALSE(materialLayerShown(tracksBack, 1, "Shadow", 3, true));
  // the Material tab counts them and clears them
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  bool listed = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.id == "mat.layerClear") listed = true;
  EXPECT_TRUE(listed);
  t.ed.runAction("side:mat.layerClear");
  EXPECT_EQ("Clear Layer Keys", t.commits.back().label);
  EXPECT_TRUE(t.ed.model().materials[0].layerKeys.empty());
}

// a material with its own texture sprite: its own size and its own frames
// the active material follows the selection: another object, other faces, a material assigned
TEST(Model3dEditor, ActiveMaterialFollowsSelection)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  const int a = t.ed.activeObject();
  t.ed.runAction("side:mat.new");
  t.ed.addPrimitive("Cube");
  const int b = t.ed.activeObject();
  ASSERT_NE(a, b);
  t.ed.selectObjects({b}, b);
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(2u, t.ed.model().materials.size());
  EXPECT_EQ(2, t.ed.activeMaterial());
  t.ed.followSelectionMaterial();
  // the first cube selected: its material is the active one
  t.ed.selectObjects({a}, a);
  EXPECT_EQ(1, t.ed.selectionMaterial());
  EXPECT_TRUE(t.ed.followSelectionMaterial());
  EXPECT_EQ(1, t.ed.activeMaterial());
  // a material picked in the list stays while the selection keeps its material
  t.ed.setActiveMaterial(2);
  EXPECT_FALSE(t.ed.followSelectionMaterial());
  EXPECT_EQ(2, t.ed.activeMaterial());
  // assigning it to the selection: the selection's material is that one now
  t.ed.runAction("side:mat.assign");
  EXPECT_EQ(2, t.ed.selectionMaterial());
  t.ed.followSelectionMaterial();
  EXPECT_EQ(2, t.ed.activeMaterial());
  // the other cube again, then the first one: material 2 on both now
  t.ed.setActiveMaterial(1);
  t.ed.selectObjects({b}, b);
  EXPECT_TRUE(t.ed.followSelectionMaterial());
  EXPECT_EQ(2, t.ed.activeMaterial());
  // Edit Mode: the selected faces' material
  t.ed.setObjectMode(false);
  t.ed.setSelectMode(SelectMode::Face);
  int fa = -1;
  for (int fi = 0; fi < int(t.ed.model().faces.size()); ++fi)
    if (t.ed.model().faces[size_t(fi)].obj == b) fa = fi;
  ASSERT_GE(fa, 0);
  t.ed.selectFaces({fa});
  EXPECT_EQ(2, t.ed.selectionMaterial());
}

// I in the Material tab guards both timelines: the pose of the selected objects
// and the active material's art frame; Auto Keying after a drag also keys the pose
// there (assigning a material leaves the Material tab open)
TEST(Model3dEditor, InsertKeysGuardsPoseAndArt)
{
  Fixture t(640, 360);
  t.ed.addPrimitive("Cube");
  const int obj = t.ed.activeObject();
  ASSERT_GT(obj, 0);
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  const auto& asked0 = t.ed.model();
  (void)asked0;
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1, t.ed.activeMaterial());
  t.ed.runAction("animmode:pose");
  // manual I: pose key + art key, both at frame 1
  t.key("i");
  ASSERT_EQ(1u, t.ed.model().anim.objs.count(obj));
  EXPECT_EQ(1u, t.ed.model().anim.objs.at(obj).keys.size());
  EXPECT_EQ(1u, t.ed.model().materials[0].artKeys.size());
  // Auto Keying: a pose drag at frame 2 keys the pose there too, still in the Material tab
  t.ed.spriteFrames = 4;
  t.ed.setFrame(2);
  t.ed.autoKey = true;
  t.ed.runAction("animmode:pose");
  double x, y;
  t.at({{0, 0, 0}}, x, y);
  t.click(x, y);
  t.key("g");
  t.drag(x, y, x + 40, y);
  EXPECT_EQ(2u, t.ed.model().anim.objs.at(obj).keys.size());
  EXPECT_EQ(2, t.ed.model().anim.objs.at(obj).keys.back().f);
}

// several meshes and materials: the active material follows the selection's
// majority, face picks in Edit Mode, and deleting clamps the active index
TEST(Model3dEditor, MaterialsFollowMultiMeshSelection)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  const int a = t.ed.activeObject();
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1, t.ed.activeMaterial());
  t.ed.addPrimitive("Cube");
  const int b = t.ed.activeObject();
  ASSERT_NE(a, b);
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(2u, t.ed.model().materials.size());
  EXPECT_EQ(2, t.ed.activeMaterial());
  // both selected, equal faces: the lower material index wins the majority vote
  t.ed.selectObjects({a, b}, a);
  EXPECT_EQ(1, t.ed.selectionMaterial());
  EXPECT_TRUE(t.ed.followSelectionMaterial());
  EXPECT_EQ(1, t.ed.activeMaterial());
  // Edit Mode: a face of the second cube makes its material the selection's
  t.ed.setObjectMode(false);
  int fb = -1;
  for (int fi = 0; fi < int(t.ed.model().faces.size()); ++fi)
    if (t.ed.model().faces[size_t(fi)].obj == b) { fb = fi; break; }
  ASSERT_GE(fb, 0);
  t.ed.selectFaces({fb});
  EXPECT_EQ(2, t.ed.selectionMaterial());
  EXPECT_TRUE(t.ed.followSelectionMaterial());
  EXPECT_EQ(2, t.ed.activeMaterial());
  // deleting the active material clamps the active index to what remains
  t.ed.runAction("side:mat.del");
  ASSERT_EQ(1u, t.ed.model().materials.size());
  EXPECT_EQ(1, t.ed.activeMaterial());
  t.ed.runAction("side:mat.del");
  EXPECT_TRUE(t.ed.model().materials.empty());
  EXPECT_EQ(0, t.ed.activeMaterial());
}

// a new material asks its texture size: the callback's size lands on the material,
// and cancelling creates nothing
TEST(Model3dEditor, NewMaterialAsksTextureSize)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.ed.newSpriteKey = [](const std::string& n) { return n; };
  t.ed.onMaterialSize = [](int& w, int& h) {
    w = 256;
    h = 64;
    return true;
  };
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1u, t.ed.model().materials.size());
  EXPECT_EQ(256, t.ed.model().materials[0].texW);
  EXPECT_EQ(64, t.ed.model().materials[0].texH);
  EXPECT_FALSE(t.ed.model().materials[0].sprite.empty());
  // the size is in the committed text (the host makes the sprite at that size)
  Mesh back;
  ASSERT_TRUE(deserialize(t.commits.back().text, back));
  ASSERT_EQ(1u, back.materials.size());
  EXPECT_EQ(256, back.materials[0].texW);
  EXPECT_EQ(64, back.materials[0].texH);
  // cancelling creates nothing
  t.ed.onMaterialSize = [](int&, int&) { return false; };
  t.ed.runAction("side:mat.new");
  EXPECT_EQ(1u, t.ed.model().materials.size());
  // no callback (headless/tests): the model's size (0 = unspecified)
  t.ed.onMaterialSize = nullptr;
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(2u, t.ed.model().materials.size());
  EXPECT_EQ(0, t.ed.model().materials[1].texW);
  EXPECT_EQ(0, t.ed.model().materials[1].texH);
}

// the floating adjust panel: after adding a primitive, its properties can be
// re-set (rebuilding it) until the model changes some other way
TEST(Model3dEditor, AdjustLastPrimitive)
{
  Fixture t;
  EXPECT_FALSE(t.ed.primAdjustActive());
  t.ed.addPrimitive("Cube");
  ASSERT_TRUE(t.ed.primAdjustActive());
  EXPECT_EQ(Primitive::Cube, t.ed.primKind());
  auto boundsOf = [&] {
    Vec3 lo, hi;
    bounds(t.ed.mesh(), lo, hi);
    return std::array<double, 3>{{hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}};
  };
  EXPECT_NEAR(1, boundsOf()[0], 1e-9);
  // adjust the size: the cube is rebuilt twice the size
  PrimitiveParams pr = t.ed.primParams();
  pr.size = 2;
  ASSERT_TRUE(t.ed.adjustPrimitive(pr));
  EXPECT_TRUE(t.ed.primAdjustActive());
  EXPECT_NEAR(2, boundsOf()[0], 1e-9);
  EXPECT_EQ(1u, t.ed.selectedObjects().size());
  // and again (the panel stays alive across adjusts)
  pr.size = 3;
  ASSERT_TRUE(t.ed.adjustPrimitive(pr));
  EXPECT_NEAR(3, boundsOf()[0], 1e-9);
  // any other change expires the panel
  t.ed.opSelectAll();
  t.ed.opDelete();
  EXPECT_FALSE(t.ed.adjustPrimitive(pr));
  EXPECT_FALSE(t.ed.primAdjustActive());
  // a cylinder remembers its panel values for the next add of the same kind
  Fixture u;
  u.ed.addPrimitive("Cylinder");
  PrimitiveParams cp = u.ed.primParams();
  EXPECT_EQ(8, cp.sides);
  cp.sides = 6;
  cp.depth = 2.5;
  ASSERT_TRUE(u.ed.adjustPrimitive(cp));
  EXPECT_EQ(6, u.ed.primParams().sides);
  EXPECT_DOUBLE_EQ(2.5, u.ed.primParams().depth);
  Vec3 lo, hi;
  ASSERT_TRUE(bounds(u.ed.mesh(), lo, hi));
  EXPECT_NEAR(2.5, hi[1] - lo[1], 1e-9);
}

// Blender's Merge menu: at Cursor, First, Last; Collapse Edges and Faces;
// Weld by Distance honoring the sidebar distance
TEST(Model3dEditor, MergeTargetsCollapseWeld)
{
  auto findVert = [](const Editor& ed, double x, double y, double z) {
    for (int i = 0; i < int(ed.mesh().verts.size()); ++i) {
      const Vec3& p = ed.mesh().verts[size_t(i)].p;
      if (std::fabs(p[0] - x) < 1e-9 && std::fabs(p[1] - y) < 1e-9 && std::fabs(p[2] - z) < 1e-9) return i;
    }
    return -1;
  };
  // Merge at Cursor / First / Last on a cube corner pair
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.ed.setObjectMode(false);
    t.ed.setSelectMode(SelectMode::Vertex);
    const int a = findVert(t.ed, -0.5, -0.5, 0.5), b = findVert(t.ed, 0.5, -0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    t.ed.selectVerts({a, b});
    t.ed.cursor3d = {{0.25, -0.5, 0.5}};
    t.ed.runAction("mergecursor");
    EXPECT_EQ(7u, t.ed.mesh().verts.size());
    EXPECT_GE(findVert(t.ed, 0.25, -0.5, 0.5), 0);
  }
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.ed.setObjectMode(false);
    t.ed.setSelectMode(SelectMode::Vertex);
    const int a = findVert(t.ed, -0.5, -0.5, 0.5), b = findVert(t.ed, 0.5, -0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    t.ed.selectVerts({a, b});
    t.ed.runAction("mergefirst");
    EXPECT_EQ(7u, t.ed.mesh().verts.size());
    EXPECT_GE(findVert(t.ed, -0.5, -0.5, 0.5), 0);
    EXPECT_LT(findVert(t.ed, 0.5, -0.5, 0.5), 0);
  }
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.ed.setObjectMode(false);
    t.ed.setSelectMode(SelectMode::Vertex);
    const int a = findVert(t.ed, -0.5, -0.5, 0.5), b = findVert(t.ed, 0.5, -0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    t.ed.selectVerts({a, b});
    t.ed.runAction("mergelast");
    EXPECT_EQ(7u, t.ed.mesh().verts.size());
    EXPECT_GE(findVert(t.ed, 0.5, -0.5, 0.5), 0);
    EXPECT_LT(findVert(t.ed, -0.5, -0.5, 0.5), 0);
  }
  // Collapse: a face collapses to its center; an edge to its midpoint
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.ed.setObjectMode(false);
    int top = -1;
    for (int fi = 0; fi < int(t.ed.mesh().faces.size()); ++fi)
      if (faceNormal(t.ed.mesh(), t.ed.mesh().faces[size_t(fi)])[1] > 0.9) top = fi;
    ASSERT_GE(top, 0);
    t.ed.setSelectMode(SelectMode::Face);
    t.ed.selectFaces({top});
    t.ed.runAction("collapse");
    EXPECT_EQ(5u, t.ed.mesh().verts.size());
    EXPECT_EQ(5u, t.ed.mesh().faces.size());
    EXPECT_GE(findVert(t.ed, 0, 0.5, 0), 0);
  }
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    t.ed.setObjectMode(false);
    t.ed.setSelectMode(SelectMode::Vertex);
    const int a = findVert(t.ed, -0.5, -0.5, 0.5), b = findVert(t.ed, 0.5, -0.5, 0.5);
    ASSERT_GE(a, 0);
    ASSERT_GE(b, 0);
    t.ed.selectVerts({a, b});
    t.ed.runAction("collapse");
    EXPECT_EQ(7u, t.ed.mesh().verts.size());
    EXPECT_GE(findVert(t.ed, 0, -0.5, 0.5), 0);   // the edge midpoint
  }
  // Weld by Distance: the sidebar distance decides what merges
  {
    Fixture t;
    t.ed.addPrimitive("Cube");
    // a second cube shifted so its left verts sit 0.05 from the first's right verts
    Mesh m;
    ASSERT_TRUE(deserialize(t.ed.modelText(), m));
    const int aobj = m.faces[0].obj;
    std::vector<int> nf = addPrimitive(m, Primitive::Cube, 1, 8, Vec3{{1.05, 0, 0}});
    for (int fi : nf) m.faces[size_t(fi)].obj = aobj;   // same object: weld can merge across
    t.ed.setModelText(serialize(m));
    const size_t before = t.ed.mesh().verts.size();
    t.ed.runAction("weld");   // default distance (1e-4): nothing merges
    EXPECT_EQ(before, t.ed.mesh().verts.size());
    t.ed.sideSet("weldDist", -1, 1.6);   // 0.1 model units
    EXPECT_NEAR(0.1, t.ed.weldDist, 1e-9);
    t.ed.runAction("weld");
    EXPECT_LT(t.ed.mesh().verts.size(), before);
  }
}

TEST(Model3dEditor, MaterialOwnSprite)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 8;
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1, t.ed.activeMaterial());
  std::vector<std::pair<int, std::string>> asked;
  t.ed.onMaterialSprite = [&](int mat, const std::string& what) {
    asked.push_back({mat, what});
    return true;
  };
  t.ed.materialSpriteFrames = [](int) { return 3; };
  // no sprite yet: the button to make one
  auto has = [&](const std::string& id) {
    for (const SideItem& it : t.ed.sideItems())
      if (it.id == id) return true;
    return false;
  };
  EXPECT_TRUE(has("mat.newSprite"));
  EXPECT_FALSE(has("mat.editSprite"));
  t.ed.runAction("side:mat.newSprite");
  ASSERT_EQ(1u, asked.size());
  EXPECT_EQ(1, asked[0].first);
  EXPECT_EQ("new", asked[0].second);
  // the host made it: every face shows it, 16 x 8 px
  Mesh m = t.ed.model();
  m.materials[0].sprite = "Material";
  for (Face& f : m.faces) f.mat = 1;
  t.ed.setModelText(serialize(m));
  Editor::MaterialTexture tex;
  tex.w = 16;
  tex.h = 8;
  tex.px.assign(16 * 8, 0xff0000ffu);
  t.ed.setMaterialTextures(std::vector<Editor::MaterialTexture>{tex});
  EXPECT_EQ(std::make_pair(16, 8), t.ed.faceTexSize(0));
  EXPECT_EQ(0xff0000ffu, t.ed.texelColor(0, 15, 7));
  EXPECT_EQ(0u, t.ed.texelColor(0, 20, 2));   // out of its own size
  EXPECT_TRUE(has("mat.editSprite"));
  EXPECT_FALSE(has("mat.texture"));
  // its frames loop along the timeline; a key picks one of them (no more than it has)
  t.ed.setFrame(5);
  EXPECT_EQ(2, t.ed.materialArtFrameNow(1));
  t.ed.sideSet("mat.art", 0, 99);
  EXPECT_EQ(3, materialArtFrame(t.ed.model(), 1, 5));
  EXPECT_EQ(3, t.ed.materialArtFrameNow(1));
  t.ed.runAction("side:mat.editSprite");
  t.ed.runAction("side:mat.dropSprite");
  ASSERT_EQ(3u, asked.size());
  EXPECT_EQ("edit", asked[1].second);
  EXPECT_EQ("drop", asked[2].second);
  // Fit Texture and Unwrap grows its own sprite (16 x 8), not the model's texture
  t.ed.sideTab = "tool";
  t.ed.sideSet("pd.density", -1, 16);
  bool needed = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.label == "Needed: Material") needed = true;
  EXPECT_TRUE(needed);
  const size_t n = t.commits.size();
  t.ed.runAction("side:pd.fit");
  ASSERT_EQ(n + 1, t.commits.size());
  const Editor::Commit& c = t.commits.back();
  EXPECT_EQ(0, c.canvasW);
  ASSERT_EQ(1u, c.spriteSizes.count("Material"));
  const std::pair<int, int> grown = c.spriteSizes.at("Material");
  EXPECT_GT(grown.first, 16);
  EXPECT_GT(grown.second, 8);
  Mesh fitted;
  ASSERT_TRUE(deserialize(c.text, fitted));
  EXPECT_EQ(16, fitted.materials[0].texW == 0 ? 16 : -1);   // the layer size stays unused
  for (const Face& face : fitted.faces)
    for (const UV& uv : face.uv) {
      EXPECT_LE(uv.u, grown.first);
      EXPECT_LE(uv.v, grown.second);
    }
}

TEST(Model3dEditor, MaterialArtTimeline)
{
  Fixture t(480, 1600);
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 8;
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1, t.ed.activeMaterial());
  // the list: one row per material, with its use
  bool row = false;
  for (const SideItem& it : t.ed.sideItems())
    if (it.kind == SideItem::MatRow && it.id == "mat.pick:1") {
      row = true;
      EXPECT_TRUE(it.on);
      EXPECT_NE(std::string::npos, it.value.find("6 faces"));
    }
  EXPECT_TRUE(row);
  // no keys: the material follows the timeline
  t.ed.setFrame(3);
  EXPECT_EQ(3, t.ed.materialArtFrameNow(1));
  EXPECT_EQ(0, materialArtFrame(t.ed.model(), 1, 3));
  // keys: frame 1 shows art 5, frame 4 shows art 2 (holds between keys)
  t.ed.setFrame(1);
  t.ed.sideSet("mat.art", 0, 5);
  t.ed.setFrame(4);
  t.ed.sideSet("mat.art", 0, 2);
  ASSERT_EQ(2u, t.ed.model().materials[0].artKeys.size());
  EXPECT_EQ(5, materialArtFrame(t.ed.model(), 1, 1));
  EXPECT_EQ(5, materialArtFrame(t.ed.model(), 1, 3));
  EXPECT_EQ(2, materialArtFrame(t.ed.model(), 1, 6));
  t.ed.setFrame(2);
  EXPECT_EQ(5, t.ed.materialArtFrameNow(1));
  // clamped to the sprite's frames
  t.ed.setFrame(6);
  t.ed.sideSet("mat.art", 0, 99);
  EXPECT_EQ(8, materialArtFrame(t.ed.model(), 1, 6));
  t.ed.runAction("side:mat.artUnkey");
  EXPECT_EQ(2u, t.ed.model().materials[0].artKeys.size());
  // saved and loaded
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  ASSERT_EQ(1u, back.materials.size());
  EXPECT_EQ(2u, back.materials[0].artKeys.size());
  EXPECT_EQ(2, materialArtFrame(back, 1, 6));
  // each action keeps its own art keys
  Mesh m = t.ed.model();
  const int other = newAction(m, "Other", false);
  stashAction(m);
  ASSERT_TRUE(setAction(m, other));
  EXPECT_TRUE(m.materials[0].artKeys.empty());
  stashAction(m);
  ASSERT_TRUE(setAction(m, 1));
  EXPECT_EQ(2u, m.materials[0].artKeys.size());
  Mesh m2;
  ASSERT_TRUE(deserialize(serialize(m), m2));
  EXPECT_EQ(serialize(m), serialize(m2));
  // Follow the Timeline clears the keys
  t.ed.runAction("side:mat.artClear");
  EXPECT_TRUE(t.ed.model().materials[0].artKeys.empty());
}

TEST(Model3dEditor, ThreeDTimelineAndSpriteFramesAreIndependent)
{
  Fixture t;
  t.ed.addPrimitive("Cube");
  t.ed.spriteFrames = 12;
  t.ed.sideTab = "mat";
  t.ed.sideOpen = true;
  t.ed.runAction("side:mat.new");
  ASSERT_EQ(1, t.ed.activeMaterial());
  // the 3D timeline's length lives in the model, not in the sprite's frames
  Mesh m = t.ed.model();
  m.anim.frames = 7;
  t.ed.setModelText(serialize(m));
  EXPECT_EQ(7, t.ed.frameCount());
  t.ed.spriteFrames = 30;
  EXPECT_EQ(7, t.ed.frameCount());
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  EXPECT_EQ(7, back.anim.frames);
  // a frame picked in the sprite's 2D timeline becomes an art key in the 3D one
  t.ed.setFrame(3);
  t.ed.keyArtFrameFromSprite(1, 5);
  ASSERT_EQ(1u, t.ed.model().materials[0].artKeys.size());
  EXPECT_EQ(3, t.ed.model().materials[0].artKeys[0].f);
  EXPECT_EQ(5, materialArtFrame(t.ed.model(), 1, 3));
  // the option turns the automatic keys off
  t.ed.runAction("side:mat.autoArtKey");
  EXPECT_FALSE(t.ed.autoArtKey);
  t.ed.keyArtFrameFromSprite(1, 8);
  EXPECT_EQ(1u, t.ed.model().materials[0].artKeys.size());
  Mesh saved;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), saved));
  EXPECT_EQ(1u, saved.materials[0].artKeys.size());
  EXPECT_EQ(5, materialArtFrame(saved, 1, 3));
}

// lights: shadows, color, the background of the renders, the file and keys only in Pose Mode
TEST(Model3dEditor, Lights)
{
  Fixture t(400, 300);
  Mesh m;
  addPrimitive(m, Primitive::Plane, 8);
  addPrimitive(m, Primitive::Cube, 1, 8, Vec3{{0, 0.5, 0}});
  t.ed.setModelText(serialize(m));
  t.ed.runAction("add:Camera");
  int w = 0, h = 0;
  auto pic = [&] { return t.ed.renderFrame(1, true, nullptr, w, h); };
  auto lum = [](uint32_t c) { return int(c & 255) + int((c >> 8) & 255) + int((c >> 16) & 255); };
  const std::vector<uint32_t> fixed = pic();
  savePNG("lights_fixed", fixed, w, h);

  t.ed.runAction("addlight:sun");
  ASSERT_EQ(1u, t.ed.model().lights.size());
  EXPECT_EQ(1, t.ed.selectedLight());
  EXPECT_TRUE(t.ed.model().lights[0].keys.empty());
  // low, from behind the cube: its shadow falls toward the camera
  const Vec3 cp = cameraPosition(t.ed.model().cameras[0]);
  t.ed.sideSet("lt.rot", 1, std::atan2(-cp[0], -cp[2]) * 180 / 3.14159265358979);
  t.ed.sideSet("lt.rot", 0, 35);
  const std::vector<uint32_t> sun = pic();
  savePNG("lights_sun", sun, w, h);
  t.ed.runAction("side:lt.shadow");
  EXPECT_FALSE(t.ed.model().lights[0].shadow);
  const std::vector<uint32_t> noShadow = pic();
  savePNG("lights_sun_noshadow", noShadow, w, h);
  int shaded = 0;
  for (size_t i = 0; i < sun.size(); ++i) shaded += lum(sun[i]) + 60 < lum(noShadow[i]);
  EXPECT_GT(shaded, 50);   // the cube's shadow on the floor

  // a red point light: the picture is red
  t.ed.runAction("side:lt.delete");
  EXPECT_TRUE(t.ed.model().lights.empty());
  t.ed.fgColor = [] { return 0xff0000ffu; };
  t.ed.runAction("addlight:point");
  t.ed.runAction("side:lt.colorFg");
  const std::vector<uint32_t> red = pic();
  savePNG("lights_point_red", red, w, h);
  long r = 0, b = 0;
  for (uint32_t c : red) {
    r += c & 255;
    b += (c >> 16) & 255;
  }
  EXPECT_GT(r, b * 3);
  t.ed.renderedView = true;   // the viewport with the scene's lights (Shift+Z)
  t.shot("lights_viewport_rendered");
  t.ed.renderedView = false;

  // the background: a preset fills what is empty
  t.ed.runAction("bgpreset:9");   // Green Screen
  EXPECT_EQ(kBgColor, t.ed.model().render.bg);
  const std::vector<uint32_t> green = pic();
  savePNG("lights_green_screen", green, w, h);
  EXPECT_EQ(0xff40b100u, green[0]);
  t.ed.runAction("bgpreset:3");   // Dark Infinity: radial
  savePNG("lights_dark_infinity", pic(), w, h);

  // the file keeps them
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  ASSERT_EQ(1u, back.lights.size());
  EXPECT_EQ(int(kLightPoint), back.lights[0].type);
  EXPECT_EQ(0xff0000ffu, back.lights[0].color);
  EXPECT_EQ(kBgRadial, back.render.bg);

  // I keys the light only in Pose Mode
  t.ed.selectLight(1);
  t.key("i");
  EXPECT_TRUE(t.ed.model().lights[0].keys.empty());
  t.ed.runAction("animmode:pose");
  t.ed.selectLight(1);
  t.key("i");
  EXPECT_EQ(1u, t.ed.model().lights[0].keys.size());

  // the lighting changes between two keys: power and World smoothly, the shadow at the key
  t.ed.spriteFrames = 20;
  t.ed.runAction("side:lt.worldKey");
  t.ed.setFrame(11);
  t.ed.sideSet("lt.power", 0, 0);
  t.ed.runAction("side:lt.shadow");
  t.ed.sideSet("lt.ambient", 0, 1);
  t.ed.runAction("side:lt.key");
  t.ed.runAction("side:lt.worldKey");
  EXPECT_EQ(2u, t.ed.model().lights[0].keys.size());
  EXPECT_EQ(2u, t.ed.model().world.keys.size());
  t.ed.setFrame(6);
  EXPECT_NEAR(500, t.ed.model().lights[0].power, 1);
  EXPECT_TRUE(t.ed.model().lights[0].shadow);
  EXPECT_NEAR(0.55, t.ed.model().world.strength, 0.01);
  t.ed.setFrame(11);
  EXPECT_FALSE(t.ed.model().lights[0].shadow);
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  ASSERT_EQ(2u, back.world.keys.size());
  EXPECT_FALSE(back.lights[0].keys[1].shadow);

  // glTF: KHR_lights_punctual
  std::vector<ExportFile> files;
  std::string err;
  ASSERT_TRUE(exportModel(t.ed.model(), "lights.gltf", ExportOptions(), files, err));
  EXPECT_NE(std::string::npos, files[0].data.find("\"KHR_lights_punctual\":{\"lights\":[{\"name\""));
  EXPECT_NE(std::string::npos, files[0].data.find("\"type\":\"point\""));
}

TEST(Model3dEditor, AudioTimeline)
{
  Fixture t(480, 360);
  t.ed.spriteFrames = 48;
  t.ed.fps = 24;
  // a second of a 440 Hz tone, as a WAV file
  std::vector<float> tone(size_t(kAudioRate) * 2);
  for (int i = 0; i < kAudioRate; ++i) tone[size_t(i) * 2] = tone[size_t(i) * 2 + 1] = float(0.5 * std::sin(i * 2 * 3.14159265358979 * 440 / kAudioRate));
  const std::string wav = encodeWav(tone);
  EXPECT_EQ("WAV", soundFormat(wav));
  t.ed.setFrame(5);
  ASSERT_TRUE(t.ed.importSound("tone.wav", wav));
  const Audio& a = t.ed.model().audio;
  ASSERT_EQ(1u, a.sounds.size());
  EXPECT_NEAR(1.0, a.sounds[0].seconds, 0.01);
  ASSERT_EQ(1u, a.clips.size());
  EXPECT_EQ(5, a.clips[0].start);
  EXPECT_TRUE(t.ed.audioShown);
  // the file goes to the document with the commit
  ASSERT_EQ(1u, t.commits.back().sounds.size());
  EXPECT_EQ(wav, t.commits.back().sounds.begin()->second);
  t.shot("audio_panel");

  // silence before frame 5, the tone after it
  std::vector<float> mix = t.ed.audioMix(2);
  auto peak = [&](double t0, double t1) {
    float p = 0;
    for (int64_t i = int64_t(t0 * kAudioRate); i < int64_t(t1 * kAudioRate); ++i) p = std::max(p, std::abs(mix[size_t(i) * 2]));
    return p;
  };
  EXPECT_EQ(0.0f, peak(0, 4.0 / 24 - 0.01));
  EXPECT_NEAR(0.5, peak(0.3, 0.6), 0.01);

  // split at frame 17: two clips that play the same sound
  t.ed.setFrame(17);
  ASSERT_TRUE(t.ed.splitClip(1, 17));
  ASSERT_EQ(2u, a.clips.size());
  EXPECT_NEAR(0.5, a.clips[0].length, 1e-6);
  EXPECT_EQ(17, a.clips[1].start);
  EXPECT_NEAR(0.5, a.clips[1].offset, 1e-6);
  std::vector<float> split = t.ed.audioMix(2);
  for (size_t i = 0; i < mix.size(); i += 997) EXPECT_NEAR(mix[i], split[i], 1e-5);

  // the file keeps the tracks and clips; the sound bytes are the document's
  Mesh back;
  ASSERT_TRUE(deserialize(serialize(t.ed.model()), back));
  ASSERT_EQ(2u, back.audio.clips.size());
  EXPECT_EQ(a.sounds[0].key, back.audio.clips[1].sound);
  EXPECT_NEAR(0.5, back.audio.clips[1].offset, 1e-6);

  // a muted track is not heard; nor is a deleted clip
  t.ed.runAction("side:au.track:1");
  t.ed.runAction("side:au.mute");
  EXPECT_FALSE(t.ed.hasAudio());
  t.ed.runAction("side:au.mute");
  t.ed.deleteClip(2);
  EXPECT_EQ(1u, a.clips.size());

  // the tools of the panel bar, on the clip at frames 5..17
  t.ed.runAction("side:au.snap");   // off: exact frames
  t.ed.selectClip(1);
  t.ed.runAction("side:au.duplicate");
  ASSERT_EQ(2u, a.clips.size());
  EXPECT_EQ(17, a.clips[1].start);
  t.paint();
  const int rowY = t.ed.audioItems()[0].y - 1 + t.ed.ui(Editor::kAudioHeadH) + t.ed.ui(Editor::kTrackH) / 2;
  t.ed.runAction("side:au.toolSlip");   // the sound slides, the clip stays
  t.drag(t.ed.frameX(9), rowY, t.ed.frameX(6), rowY);
  EXPECT_EQ(5, a.clips[0].start);
  EXPECT_NEAR(3.0 / 24, a.clips[0].offset, 1e-6);
  t.ed.runAction("side:au.toolRipple");   // a shorter clip pulls the next one
  t.drag(t.ed.frameX(17) - 1, rowY, t.ed.frameX(13) - 1, rowY);
  EXPECT_NEAR(8.0 / 24, a.clips[0].length, 1e-6);
  EXPECT_EQ(13, a.clips[1].start);
  t.ed.runAction("side:au.toolSpacer");   // the clips after the point move
  t.drag(t.ed.frameX(12) + 1, rowY, t.ed.frameX(17) + 1, rowY);
  EXPECT_EQ(5, a.clips[0].start);
  EXPECT_EQ(18, a.clips[1].start);
  t.ed.runAction("side:au.toolRazor");   // a click cuts there
  t.click(t.ed.frameX(22), rowY);
  ASSERT_EQ(3u, a.clips.size());
  EXPECT_EQ(22, a.clips[2].start);
  t.ed.runAction("side:au.fadeInT");
  EXPECT_GT(a.clips[2].fadeIn, 0);
  t.ed.runAction("side:au.volDown");
  EXPECT_NEAR(0.9, a.tracks[0].volume, 1e-9);
  t.ed.runAction("side:au.volReset");
  EXPECT_NEAR(1.0, a.tracks[0].volume, 1e-9);
  t.ed.runAction("side:au.toolSelect");
  t.ed.runAction("side:au.snap");
  // a click on a clip goes to that frame too
  t.click((t.ed.frameX(9) + t.ed.frameX(10)) / 2, rowY);
  EXPECT_EQ(9, t.ed.frame());
  EXPECT_EQ(1, t.ed.selectedClip());
  // many tracks: the panel stays under the tabs of the sidebar (the rest scroll)
  t.ed.sideOpen = true;
  for (int i = 0; i < 8; ++i) t.ed.runAction("side:au.addTrack");
  t.paint();
  int tabsEnd = 0;
  for (const SideItem& it : t.ed.sideItems())
    if (it.kind == SideItem::Tab || it.kind == SideItem::Handle) tabsEnd = std::max(tabsEnd, it.y + it.h);
  EXPECT_GE(t.ed.audioItems()[0].y, tabsEnd);
  t.shot("audio_tools");
  t.ed.deleteClip(3);
  t.ed.deleteClip(2);

  // Play turns Pose Mode on
  t.ed.togglePlay();
  EXPECT_TRUE(t.ed.playing);
  EXPECT_TRUE(t.ed.animMode() == Editor::AnimMode::Pose);
  t.ed.togglePlay();

  // MIDI with the SoundFont of the program
  setSoundFontPath(testdata::testDataDir() + "../../../data/soundfonts/TimGM6mb.sf2");
  const unsigned char mid[] = {'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96, 'M', 'T', 'r', 'k', 0, 0, 0, 12,
                               0, 0x90, 60, 100, 96, 0x80, 60, 0, 0, 0xff, 0x2f, 0};
  Pcm midi;
  std::string err;
  ASSERT_TRUE(decodeSound(std::string(reinterpret_cast<const char*>(mid), sizeof(mid)), midi, err)) << err;
  EXPECT_GT(midi.seconds(), 0.5);
  float p = 0;
  for (float v : midi.s) p = std::max(p, std::abs(v));
  EXPECT_GT(p, 0.01f);
}
