// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Drawing on an RGBA pixel buffer (red in the low byte): rectangles, lines,
// polygons and marching ants, blended by the color's alpha.

#include <cstdint>
#include <functional>
#include <vector>

namespace model3d {

constexpr uint32_t rgba(int r, int g, int b, int a = 255)
{
  return uint32_t(r & 255) | (uint32_t(g & 255) << 8) | (uint32_t(b & 255) << 16) | (uint32_t(a & 255) << 24);
}

class Canvas {
public:
  Canvas(std::vector<uint32_t>& pixels, int w, int h);

  int width() const { return m_w; }
  int height() const { return m_h; }
  // drawing is limited to this rectangle (x0 y0 inclusive, x1 y1 exclusive)
  void clip(int x0, int y0, int x1, int y1);

  void blend(int x, int y, uint32_t color);
  void fillRect(int x, int y, int w, int h, uint32_t color);
  void strokeRect(int x, int y, int w, int h, uint32_t color);
  // a line from the center of pixel (x0, y0) to (x1, y1); width 1 or more
  void line(double x0, double y0, double x1, double y1, uint32_t color, int width = 1);
  // a line where each pixel's color is chosen by fn(x, y, t), t = 0..1 along it
  // (0 = skip the pixel)
  void lineWith(double x0, double y0, double x1, double y1,
                const std::function<uint32_t(int x, int y, double t)>& fn);
  // marching ants: dashes of 4 pixels in a and b, moving with phase
  void ants(double x0, double y0, double x1, double y1, uint32_t a, uint32_t b, int phase);
  void antsRect(int x0, int y0, int x1, int y1, uint32_t a, uint32_t b, int phase);
  void fillPolygon(const std::vector<double>& xs, const std::vector<double>& ys, uint32_t color);
  void circle(double cx, double cy, double r, uint32_t color, int width = 1);
  void disc(double cx, double cy, double r, uint32_t color);
  // capitals (lowercase drawn as capitals), digits and - . / : _ (a 3x5 pixel font); (x, y) = top left
  void text(int x, int y, const char* s, uint32_t color);
  static int textWidth(const char* s);
  // a white square with a black border centered at (x, y)
  void handleBox(double x, double y, int half);

private:
  std::vector<uint32_t>& m_px;
  int m_w, m_h;
  int m_cx0 = 0, m_cy0 = 0, m_cx1, m_cy1;
};

} // namespace model3d
