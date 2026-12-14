// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "doc/brush_lib.h"

#include "doc/image.h"
#include "doc/primitives.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace doc {
namespace brushlib {



namespace {

std::string trim(const std::string& s)
{
  size_t a = 0, b = s.size();
  while (a < b && std::isspace((unsigned char)s[a])) ++a;
  while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
  return s.substr(a, b - a);
}

std::string lower(std::string s)
{
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

color_t texel(const Image* img, int x, int y)
{
  return get_pixel(img, x, y);
}

} // namespace

std::vector<std::string> parseTags(const std::string& text)
{
  std::vector<std::string> out;
  std::string cur;
  auto flush = [&] {
    std::string t = lower(trim(cur));
    cur.clear();
    if (!t.empty() && std::find(out.begin(), out.end(), t) == out.end())
      out.push_back(t);
  };
  for (char c : text) {
    if (c == '#' || c == ',' || std::isspace((unsigned char)c)) flush();
    else cur += c;
  }
  flush();
  return out;
}

bool parseFileName(const std::string& file, int& number, std::string& name,
                   std::vector<std::string>& tags)
{
  std::string base = file;
  const size_t dot = base.find_last_of('.');
  if (dot == std::string::npos || lower(base.substr(dot)) != ".png") return false;
  base = base.substr(0, dot);
  number = 0;
  size_t i = 0;
  while (i < base.size() && std::isdigit((unsigned char)base[i])) ++i;
  if (i > 0 && i < base.size() && base[i] == '_') {
    number = std::atoi(base.substr(0, i).c_str());
    base = base.substr(i + 1);
  }
  const size_t hash = base.find('#');
  name = hash == std::string::npos ? base : base.substr(0, hash);
  std::replace(name.begin(), name.end(), '_', ' ');
  name = trim(name);
  tags = hash == std::string::npos ? std::vector<std::string>() : parseTags(base.substr(hash));
  if (name.empty()) name = "Brush";
  return true;
}

std::string makeFileName(int number, const std::string& name,
                         const std::vector<std::string>& tags)
{
  std::string clean;
  for (char c : trim(name)) {
    if (c == '#' || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|')
      continue;
    clean += c;
  }
  if (clean.empty()) clean = "Brush";
  char num[16];
  std::snprintf(num, sizeof(num), "%02d_", std::max(0, number));
  std::string out = num + clean;
  for (const auto& t : tags) out += " #" + t;
  return out + ".png";
}

std::vector<std::string> allTags(const std::vector<Entry>& entries)
{
  std::set<std::string> s;
  for (const auto& e : entries)
    for (const auto& t : e.tags) s.insert(t);
  return std::vector<std::string>(s.begin(), s.end());
}

bool matches(const Entry& e, const std::string& search, const std::string& tag)
{
  if (!tag.empty() && std::find(e.tags.begin(), e.tags.end(), lower(tag)) == e.tags.end())
    return false;
  const std::string q = lower(trim(search));
  if (q.empty()) return true;
  if (lower(e.name).find(q) != std::string::npos) return true;
  for (const auto& t : e.tags)
    if (t.find(q) != std::string::npos) return true;
  return false;
}

ImageRef transformTile(const Image* tile, bool flipX, bool flipY, int rot)
{
  rot = ((rot % 360) + 360) % 360;
  const int w = tile->width(), h = tile->height();
  const bool swap = rot == 90 || rot == 270;
  ImageRef out(Image::create(IMAGE_RGB, swap ? h : w, swap ? w : h));
  for (int y = 0; y < out->height(); ++y)
    for (int x = 0; x < out->width(); ++x) {
      // the output pixel (x, y) comes from (sx, sy) of the flipped tile
      int sx = x, sy = y;
      switch (rot) {
        case 90:  sx = y;         sy = h - 1 - x; break;
        case 180: sx = w - 1 - x; sy = h - 1 - y; break;
        case 270: sx = w - 1 - y; sy = x;         break;
        default: break;
      }
      if (flipX) sx = w - 1 - sx;
      if (flipY) sy = h - 1 - sy;
      put_pixel(out.get(), x, y, texel(tile, sx, sy));
    }
  return out;
}

ImageRef zoomTile(const Image* tile, int zoom)
{
  zoom = std::max(1, zoom);
  ImageRef out(Image::create(IMAGE_RGB, tile->width() * zoom, tile->height() * zoom));
  for (int y = 0; y < out->height(); ++y)
    for (int x = 0; x < out->width(); ++x)
      put_pixel(out.get(), x, y, texel(tile, x / zoom, y / zoom));
  return out;
}

bool isMonochrome(const Image* tile)
{
  bool have = false;
  color_t rgb = 0;
  for (int y = 0; y < tile->height(); ++y)
    for (int x = 0; x < tile->width(); ++x) {
      const color_t c = texel(tile, x, y);
      if (rgba_geta(c) == 0) continue;
      const color_t v = c & 0x00ffffff;
      if (!have) { have = true; rgb = v; }
      else if (v != rgb) return false;
    }
  return true;
}

bool insideRound(int x, int y, int size)
{
  if (size <= 2) return true;
  const double r = size / 2.0;
  const double dx = x + 0.5 - r, dy = y + 0.5 - r;
  return dx * dx + dy * dy <= r * r;
}

ImageRef buildTip(const Image* tile, int size, bool round, bool recolor, color_t fg)
{
  size = std::max(1, size);
  ImageRef out(Image::create(IMAGE_RGB, size, size));
  clear_image(out.get(), 0);
  const int tw = tile->width(), th = tile->height();
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x) {
      if (round && !insideRound(x, y, size)) continue;
      color_t c = texel(tile, x % tw, y % th);
      if (rgba_geta(c) == 0)
        c = rgba(rgba_getr(fg), rgba_getg(fg), rgba_getb(fg), 1);
      else if (recolor)
        c = rgba(rgba_getr(fg), rgba_getg(fg), rgba_getb(fg), rgba_geta(c));
      put_pixel(out.get(), x, y, c);
    }
  return out;
}

gfx::Rect visibleBounds(const Image* img)
{
  int x0 = img->width(), y0 = img->height(), x1 = -1, y1 = -1;
  for (int y = 0; y < img->height(); ++y)
    for (int x = 0; x < img->width(); ++x)
      if (rgba_geta(texel(img, x, y)) != 0) {
        x0 = std::min(x0, x); y0 = std::min(y0, y);
        x1 = std::max(x1, x); y1 = std::max(y1, y);
      }
  if (x1 < 0) return gfx::Rect();
  return gfx::Rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}

ImageRef crop(const Image* img, const gfx::Rect& rc)
{
  ImageRef out(Image::create(IMAGE_RGB, std::max(1, rc.w), std::max(1, rc.h)));
  clear_image(out.get(), 0);
  for (int y = 0; y < rc.h; ++y)
    for (int x = 0; x < rc.w; ++x) {
      const int sx = rc.x + x, sy = rc.y + y;
      if (sx >= 0 && sy >= 0 && sx < img->width() && sy < img->height())
        put_pixel(out.get(), x, y, texel(img, sx, sy));
    }
  return out;
}

std::vector<gfx::Rect> gridSlices(const Image* sheet, int tileW, int tileH,
                                  int border, int spacing, int offX, int offY)
{
  std::vector<gfx::Rect> out;
  if (tileW < 1 || tileH < 1) return out;
  spacing = std::max(0, spacing);
  border = std::max(0, border);
  for (int y = border + offY; y + tileH <= sheet->height() - border; y += tileH + spacing)
    for (int x = border + offX; x + tileW <= sheet->width() - border; x += tileW + spacing) {
      if (x < 0 || y < 0) continue;
      const gfx::Rect rc(x, y, tileW, tileH);
      ImageRef part = crop(sheet, rc);
      if (!visibleBounds(part.get()).isEmpty()) out.push_back(rc);
    }
  return out;
}

} // namespace brushlib
} // namespace doc
