// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Brush library: texture brushes kept as PNG files named
// "NN_Name #tag1 #tag2.png". The tile of each brush repeats from the
// canvas origin, so strokes of any size line up (seamless dithers,
// patterns and tilesets). These helpers have no UI.

#pragma once

#include "doc/color.h"
#include "doc/image_ref.h"
#include "gfx/rect.h"

#include <string>
#include <vector>



namespace doc {
namespace brushlib {

  struct Entry {
    std::string path;               // full path of the PNG
    std::string file;               // file name
    int number = 0;                 // NN prefix (0 if none)
    std::string name;
    std::vector<std::string> tags;  // without '#'
    bool user = false;              // in the user folder (can be removed)
    doc::ImageRef image;            // RGBA tile
  };

  // "03_Checker Fine #dither #50.png" -> 3, "Checker Fine", {dither, 50}
  bool parseFileName(const std::string& file, int& number, std::string& name,
                     std::vector<std::string>& tags);
  std::string makeFileName(int number, const std::string& name,
                           const std::vector<std::string>& tags);
  // "#a #b, c" -> {a, b, c} (lower case, no duplicates)
  std::vector<std::string> parseTags(const std::string& text);

  // all the tags of the entries, sorted
  std::vector<std::string> allTags(const std::vector<Entry>& entries);
  // text matches the name or a tag (case-insensitive); tag "" = any
  bool matches(const Entry& e, const std::string& search, const std::string& tag);

  // rot: 0, 90, 180 or 270 (clockwise), applied after the flips
  doc::ImageRef transformTile(const doc::Image* tile, bool flipX, bool flipY, int rot);
  // each texel becomes zoom x zoom pixels
  doc::ImageRef zoomTile(const doc::Image* tile, int zoom);
  // true when every visible texel has the same RGB (dithers): those take
  // the main color when painting
  bool isMonochrome(const doc::Image* tile);

  // the brush tip: size x size (square or round), showing the tile as it
  // lands on the canvas when the tip is at the origin; texels that are
  // transparent get alpha 1 so the whole tip still paints its shape
  doc::ImageRef buildTip(const doc::Image* tile, int size, bool round,
                         bool recolor, doc::color_t fg);
  bool insideRound(int x, int y, int size);

  // tiles of a tileset: tile size, border (around the sheet), spacing
  // (between tiles) and offset; empty tiles are skipped
  std::vector<gfx::Rect> gridSlices(const doc::Image* sheet, int tileW, int tileH,
                                    int border, int spacing, int offX, int offY);
  // copy of a part of an RGBA image
  doc::ImageRef crop(const doc::Image* img, const gfx::Rect& rc);
  // the smallest rectangle with visible pixels (empty if none)
  gfx::Rect visibleBounds(const doc::Image* img);

} // namespace brushlib
} // namespace doc
