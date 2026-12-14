// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// doc-lib pulls the "she" library, which has its own main()
#ifndef LINKED_WITH_SHE
#define LINKED_WITH_SHE
#endif
#include "tests/test.h"

#include "doc/brush_lib.h"
#include "doc/image.h"
#include "doc/primitives.h"

using namespace doc::brushlib;
using namespace doc;

namespace {

// a 3x2 tile with a different color per pixel: (x, y) -> r = x, g = y
ImageRef numbered(int w, int h)
{
  ImageRef img(Image::create(IMAGE_RGB, w, h));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      put_pixel(img.get(), x, y, rgba(x, y, 7, 255));
  return img;
}

int rOf(const Image* img, int x, int y) { return rgba_getr(get_pixel(img, x, y)); }
int gOf(const Image* img, int x, int y) { return rgba_getg(get_pixel(img, x, y)); }

} // namespace

TEST(BrushLib, FileNames)
{
  int n;
  std::string name;
  std::vector<std::string> tags;
  ASSERT_TRUE(parseFileName("03_Dither 37 Crosshatch #dither #Cross.png", n, name, tags));
  EXPECT_EQ(3, n);
  EXPECT_EQ("Dither 37 Crosshatch", name);
  ASSERT_EQ(2u, tags.size());
  EXPECT_EQ("dither", tags[0]);
  EXPECT_EQ("cross", tags[1]);

  ASSERT_TRUE(parseFileName("Brick_Wall.PNG", n, name, tags));
  EXPECT_EQ(0, n);
  EXPECT_EQ("Brick Wall", name);
  EXPECT_TRUE(tags.empty());
  EXPECT_FALSE(parseFileName("notes.txt", n, name, tags));

  EXPECT_EQ("07_Grass #tile #green.png", makeFileName(7, "Gr/ass", { "tile", "green" }));
  ASSERT_TRUE(parseFileName(makeFileName(12, "Stone 2", { "tileset" }), n, name, tags));
  EXPECT_EQ(12, n);
  EXPECT_EQ("Stone 2", name);
  EXPECT_EQ(std::vector<std::string>({ "tileset" }), tags);

  EXPECT_EQ(std::vector<std::string>({ "a", "b", "c" }), parseTags("#a #B, c #a"));
}

TEST(BrushLib, Filter)
{
  std::vector<Entry> list(2);
  list[0].name = "Checker Fine";
  list[0].tags = { "dither", "checker" };
  list[1].name = "Brick";
  list[1].tags = { "tileset" };
  EXPECT_EQ(std::vector<std::string>({ "checker", "dither", "tileset" }), allTags(list));
  EXPECT_TRUE(matches(list[0], "", ""));
  EXPECT_TRUE(matches(list[0], "fine", ""));
  EXPECT_TRUE(matches(list[0], "dith", ""));
  EXPECT_FALSE(matches(list[1], "fine", ""));
  EXPECT_TRUE(matches(list[1], "", "tileset"));
  EXPECT_FALSE(matches(list[0], "", "tileset"));
  EXPECT_FALSE(matches(list[0], "brick", "dither"));
}

TEST(BrushLib, Transforms)
{
  ImageRef t = numbered(3, 2);
  // 90 degrees clockwise: 2 wide, 3 tall; the top-left comes from the
  // bottom-left of the tile
  ImageRef r90 = transformTile(t.get(), false, false, 90);
  ASSERT_EQ(2, r90->width());
  ASSERT_EQ(3, r90->height());
  EXPECT_EQ(0, rOf(r90.get(), 0, 0));
  EXPECT_EQ(1, gOf(r90.get(), 0, 0));
  EXPECT_EQ(0, rOf(r90.get(), 1, 0));
  EXPECT_EQ(0, gOf(r90.get(), 1, 0));
  EXPECT_EQ(2, rOf(r90.get(), 1, 2));
  EXPECT_EQ(0, gOf(r90.get(), 1, 2));

  // four quarter turns give the tile back
  ImageRef r = t;
  for (int i = 0; i < 4; ++i) r = transformTile(r.get(), false, false, 90);
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 3; ++x)
      EXPECT_EQ(get_pixel(t.get(), x, y), get_pixel(r.get(), x, y));

  ImageRef fx = transformTile(t.get(), true, false, 0);
  EXPECT_EQ(2, rOf(fx.get(), 0, 0));
  ImageRef fy = transformTile(t.get(), false, true, 0);
  EXPECT_EQ(1, gOf(fy.get(), 0, 0));
  ImageRef r180 = transformTile(t.get(), false, false, 180);
  ImageRef both = transformTile(t.get(), true, true, 0);
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 3; ++x)
      EXPECT_EQ(get_pixel(r180.get(), x, y), get_pixel(both.get(), x, y));

  ImageRef z = zoomTile(t.get(), 3);
  ASSERT_EQ(9, z->width());
  ASSERT_EQ(6, z->height());
  EXPECT_EQ(1, rOf(z.get(), 5, 5));
  EXPECT_EQ(1, gOf(z.get(), 5, 5));
}

TEST(BrushLib, Tip)
{
  // a checkerboard dither with transparent holes
  ImageRef dither(Image::create(IMAGE_RGB, 2, 2));
  clear_image(dither.get(), 0);
  put_pixel(dither.get(), 0, 0, rgba(10, 20, 30, 255));
  put_pixel(dither.get(), 1, 1, rgba(10, 20, 30, 255));
  EXPECT_TRUE(isMonochrome(dither.get()));
  EXPECT_FALSE(isMonochrome(numbered(2, 2).get()));

  const color_t fg = rgba(200, 0, 0, 255);
  ImageRef tip = buildTip(dither.get(), 5, false, true, fg);
  ASSERT_EQ(5, tip->width());
  // the tile lands as on the canvas, recolored; holes keep the shape (alpha 1)
  EXPECT_EQ(rgba(200, 0, 0, 255), get_pixel(tip.get(), 0, 0));
  EXPECT_EQ(rgba(200, 0, 0, 1), get_pixel(tip.get(), 1, 0));
  EXPECT_EQ(rgba(200, 0, 0, 255), get_pixel(tip.get(), 4, 4));

  ImageRef keep = buildTip(dither.get(), 4, false, false, fg);
  EXPECT_EQ(rgba(10, 20, 30, 255), get_pixel(keep.get(), 2, 2));

  // round tips leave the corners empty
  ImageRef round = buildTip(dither.get(), 8, true, false, fg);
  EXPECT_EQ(0u, get_pixel(round.get(), 0, 0));
  EXPECT_NE(0u, rgba_geta(get_pixel(round.get(), 4, 4)));
  EXPECT_TRUE(insideRound(0, 0, 2));
}

TEST(BrushLib, GridSlices)
{
  // a 2x2 sheet of 4x4 tiles with 1 px spacing and a 1 px border; the
  // bottom-right tile is empty
  ImageRef sheet(Image::create(IMAGE_RGB, 11, 11));
  clear_image(sheet.get(), 0);
  const int at[3][2] = { { 1, 1 }, { 6, 1 }, { 1, 6 } };
  for (const auto& p : at) put_pixel(sheet.get(), p[0] + 2, p[1] + 1, rgba(255, 255, 255, 255));
  std::vector<gfx::Rect> parts = gridSlices(sheet.get(), 4, 4, 1, 1, 0, 0);
  ASSERT_EQ(3u, parts.size());
  EXPECT_EQ(gfx::Rect(1, 1, 4, 4), parts[0]);
  EXPECT_EQ(gfx::Rect(6, 1, 4, 4), parts[1]);
  EXPECT_EQ(gfx::Rect(1, 6, 4, 4), parts[2]);

  ImageRef part = crop(sheet.get(), parts[1]);
  EXPECT_EQ(gfx::Rect(2, 1, 1, 1), visibleBounds(part.get()));
  EXPECT_TRUE(gridSlices(sheet.get(), 0, 4, 0, 0, 0, 0).empty());
}
