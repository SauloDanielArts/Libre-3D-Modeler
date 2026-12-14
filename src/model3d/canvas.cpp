// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/canvas.h"

#include <algorithm>
#include <cmath>

namespace model3d {

Canvas::Canvas(std::vector<uint32_t>& pixels, int w, int h)
  : m_px(pixels), m_w(w), m_h(h), m_cx1(w), m_cy1(h)
{
  if (int(m_px.size()) < w * h)
    m_px.resize(size_t(w) * size_t(h), 0);
}

void Canvas::clip(int x0, int y0, int x1, int y1)
{
  m_cx0 = std::max(0, x0);
  m_cy0 = std::max(0, y0);
  m_cx1 = std::min(m_w, x1);
  m_cy1 = std::min(m_h, y1);
}

void Canvas::blend(int x, int y, uint32_t c)
{
  if (x < m_cx0 || y < m_cy0 || x >= m_cx1 || y >= m_cy1)
    return;
  const uint32_t a = c >> 24;
  if (a == 0)
    return;
  uint32_t& d = m_px[size_t(y) * m_w + x];
  if (a == 255) {
    d = c;
    return;
  }
  const uint32_t ia = 255 - a;
  const uint32_t r = ((c & 255) * a + (d & 255) * ia + 127) / 255;
  const uint32_t g = (((c >> 8) & 255) * a + ((d >> 8) & 255) * ia + 127) / 255;
  const uint32_t b = (((c >> 16) & 255) * a + ((d >> 16) & 255) * ia + 127) / 255;
  const uint32_t da = d >> 24;
  const uint32_t oa = a + (da * ia + 127) / 255;
  d = r | (g << 8) | (b << 16) | (std::min<uint32_t>(255, oa) << 24);
}

void Canvas::fillRect(int x, int y, int w, int h, uint32_t c)
{
  const int x0 = std::max(x, m_cx0), y0 = std::max(y, m_cy0);
  const int x1 = std::min(x + w, m_cx1), y1 = std::min(y + h, m_cy1);
  for (int yy = y0; yy < y1; ++yy)
    for (int xx = x0; xx < x1; ++xx)
      blend(xx, yy, c);
}

void Canvas::strokeRect(int x, int y, int w, int h, uint32_t c)
{
  if (w <= 0 || h <= 0)
    return;
  fillRect(x, y, w, 1, c);
  if (h > 1)
    fillRect(x, y + h - 1, w, 1, c);
  fillRect(x, y + 1, 1, h - 2, c);
  if (w > 1)
    fillRect(x + w - 1, y + 1, 1, h - 2, c);
}

void Canvas::lineWith(double x0, double y0, double x1, double y1,
                      const std::function<uint32_t(int, int, double)>& fn)
{
  if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1))
    return;
  // keep the line inside a sane range (points far outside the view)
  const double lim = 1e5;
  if (std::abs(x0) > lim || std::abs(y0) > lim || std::abs(x1) > lim || std::abs(y1) > lim) {
    // clip to a big box by parameter
    double t0 = 0, t1 = 1;
    const double dx = x1 - x0, dy = y1 - y0;
    auto clipT = [&](double p, double q) {
      if (p == 0)
        return q >= 0;
      const double r = q / p;
      if (p < 0) {
        if (r > t1) return false;
        if (r > t0) t0 = r;
      }
      else {
        if (r < t0) return false;
        if (r < t1) t1 = r;
      }
      return true;
    };
    const double bx0 = -10, by0 = -10, bx1 = m_w + 10, by1 = m_h + 10;
    if (!clipT(-dx, x0 - bx0) || !clipT(dx, bx1 - x0) || !clipT(-dy, y0 - by0) || !clipT(dy, by1 - y0))
      return;
    const double nx0 = x0 + dx * t0, ny0 = y0 + dy * t0;
    x1 = x0 + dx * t1;
    y1 = y0 + dy * t1;
    x0 = nx0;
    y0 = ny0;
  }
  const int ix0 = int(std::floor(x0)), iy0 = int(std::floor(y0));
  const int ix1 = int(std::floor(x1)), iy1 = int(std::floor(y1));
  const int dx = std::abs(ix1 - ix0), dy = -std::abs(iy1 - iy0);
  const int sx = ix0 < ix1 ? 1 : -1, sy = iy0 < iy1 ? 1 : -1;
  const int n = std::max(dx, -dy);
  int err = dx + dy;
  int x = ix0, y = iy0;
  for (int i = 0; i <= n; ++i) {
    if (x >= m_cx0 - 1 && y >= m_cy0 - 1 && x <= m_cx1 && y <= m_cy1) {
      const uint32_t c = fn(x, y, n > 0 ? double(i) / n : 0);
      if (c)
        blend(x, y, c);
    }
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y += sy;
    }
  }
}

void Canvas::line(double x0, double y0, double x1, double y1, uint32_t c, int width)
{
  if (width <= 1) {
    lineWith(x0, y0, x1, y1, [c](int, int, double) { return c; });
    return;
  }
  if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1))
    return;
  // only the part near the canvas: a line seen from close by can end far outside
  // it, and its box would be too big for the buffer below
  {
    const double m = width + 2;
    const double bxa = -m, bya = -m, bxb = m_w + m, byb = m_h + m;
    double t0 = 0, t1 = 1;
    const double dx = x1 - x0, dy = y1 - y0;
    auto clipT = [&](double p, double q) {
      if (p == 0) return q >= 0;
      const double r = q / p;
      if (p < 0) {
        if (r > t1) return false;
        if (r > t0) t0 = r;
      }
      else {
        if (r < t0) return false;
        if (r < t1) t1 = r;
      }
      return true;
    };
    if (!clipT(-dx, x0 - bxa) || !clipT(dx, bxb - x0) || !clipT(-dy, y0 - bya) || !clipT(dy, byb - y0))
      return;
    const double nx0 = x0 + dx * t0, ny0 = y0 + dy * t0;
    x1 = x0 + dx * t1;
    y1 = y0 + dy * t1;
    x0 = nx0;
    y0 = ny0;
  }
  // a thick line: a square brush along the line, each pixel blended once
  std::vector<uint8_t> done;
  int bx0 = 0, by0 = 0, bw = 0, bh = 0;
  const int r = width / 2;
  {
    bx0 = int(std::floor(std::min(x0, x1))) - r - 1;
    by0 = int(std::floor(std::min(y0, y1))) - r - 1;
    bw = int(std::floor(std::max(x0, x1))) + r + 2 - bx0;
    bh = int(std::floor(std::max(y0, y1))) + r + 2 - by0;
    if (bw <= 0 || bh <= 0 || double(bw) * bh > 4e6)
      return;
    done.assign(size_t(bw) * bh, 0);
  }
  lineWith(x0, y0, x1, y1, [&](int x, int y, double) -> uint32_t {
    for (int oy = -r; oy < width - r; ++oy)
      for (int ox = -r; ox < width - r; ++ox) {
        const int px = x + ox, py = y + oy;
        const int i = (py - by0) * bw + (px - bx0);
        if (px >= bx0 && py >= by0 && px < bx0 + bw && py < by0 + bh && !done[i]) {
          done[i] = 1;
          blend(px, py, c);
        }
      }
    return 0;
  });
}

void Canvas::ants(double x0, double y0, double x1, double y1, uint32_t a, uint32_t b, int phase)
{
  lineWith(x0, y0, x1, y1, [&](int x, int y, double) {
    return (((x + y + phase) >> 2) & 1) ? b : a;
  });
}

void Canvas::antsRect(int x0, int y0, int x1, int y1, uint32_t a, uint32_t b, int phase)
{
  ants(x0, y0, x1, y0, a, b, phase);
  ants(x1, y0, x1, y1, a, b, phase);
  ants(x1, y1, x0, y1, a, b, phase);
  ants(x0, y1, x0, y0, a, b, phase);
}

void Canvas::fillPolygon(const std::vector<double>& xs, const std::vector<double>& ys, uint32_t c)
{
  const size_t n = xs.size();
  if (n < 3 || ys.size() != n)
    return;
  double minY = ys[0], maxY = ys[0];
  for (size_t i = 1; i < n; ++i) {
    minY = std::min(minY, ys[i]);
    maxY = std::max(maxY, ys[i]);
  }
  const int y0 = std::max(m_cy0, int(std::ceil(minY - 0.5)));
  const int y1 = std::min(m_cy1 - 1, int(std::floor(maxY - 0.5)));
  std::vector<double> xsAt;
  for (int y = y0; y <= y1; ++y) {
    const double sy = y + 0.5;
    xsAt.clear();
    for (size_t i = 0; i < n; ++i) {
      const size_t j = (i + 1) % n;
      const double ya = ys[i], yb = ys[j];
      if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy))
        xsAt.push_back(xs[i] + (sy - ya) / (yb - ya) * (xs[j] - xs[i]));
    }
    std::sort(xsAt.begin(), xsAt.end());
    for (size_t k = 0; k + 1 < xsAt.size(); k += 2) {
      const int xa = std::max(m_cx0, int(std::ceil(xsAt[k] - 0.5)));
      const int xb = std::min(m_cx1 - 1, int(std::floor(xsAt[k + 1] - 0.5)));
      for (int x = xa; x <= xb; ++x)
        blend(x, y, c);
    }
  }
}

void Canvas::circle(double cx, double cy, double r, uint32_t c, int width)
{
  const int n = std::max(12, int(r * 2));
  std::vector<double> xs, ys;
  for (int k = 0; k <= n; ++k) {
    const double t = 2 * 3.14159265358979323846 * k / n;
    xs.push_back(cx + std::cos(t) * r);
    ys.push_back(cy + std::sin(t) * r);
  }
  if (width <= 1) {
    for (int k = 0; k < n; ++k) line(xs[k], ys[k], xs[k + 1], ys[k + 1], c);
    return;
  }
  // a ring: every pixel once
  const double r0 = r - width / 2.0, r1 = r + width / 2.0;
  for (int y = int(std::floor(cy - r1)); y <= int(std::ceil(cy + r1)); ++y)
    for (int x = int(std::floor(cx - r1)); x <= int(std::ceil(cx + r1)); ++x) {
      const double d = std::sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
      if (d >= r0 && d <= r1) blend(x, y, c);
    }
}

void Canvas::disc(double cx, double cy, double r, uint32_t c)
{
  for (int y = int(std::floor(cy - r)); y <= int(std::ceil(cy + r)); ++y)
    for (int x = int(std::floor(cx - r)); x <= int(std::ceil(cx + r)); ++x)
      if ((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy) <= r * r) blend(x, y, c);
}

namespace {
// 3x5 glyphs, one row per 3 bits (top row first); lowercase is drawn as capitals
const char* glyph(char ch)
{
  switch (ch) {
    case 'A': return "010101111101101";
    case 'B': return "110101110101110";
    case 'C': return "011100100100011";
    case 'D': return "110101101101110";
    case 'E': return "111100110100111";
    case 'F': return "111100110100100";
    case 'G': return "011100101101011";
    case 'H': return "101101111101101";
    case 'I': return "111010010010111";
    case 'J': return "001001001101010";
    case 'K': return "101101110101101";
    case 'L': return "100100100100111";
    case 'M': return "101111111101101";
    case 'N': return "110101101101101";
    case 'O': return "010101101101010";
    case 'P': return "110101110100100";
    case 'Q': return "010101101110011";
    case 'R': return "110101110101101";
    case 'S': return "011100010001110";
    case 'T': return "111010010010010";
    case 'U': return "101101101101111";
    case 'V': return "101101101101010";
    case 'W': return "101101111111101";
    case '/': return "001001010100100";
    case ':': return "000010000010000";
    case '_': return "000000000000111";
    case 'X': return "101101010101101";
    case 'Y': return "101101010010010";
    case 'Z': return "111001010100111";
    case '-': return "000000111000000";
    case '.': return "000000000000010";
    case '0': return "111101101101111";
    case '1': return "010110010010111";
    case '2': return "111001111100111";
    case '3': return "111001111001111";
    case '4': return "101101111001001";
    case '5': return "111100111001111";
    case '6': return "111100111101111";
    case '7': return "111001001001001";
    case '8': return "111101111101111";
    case '9': return "111101111001111";
    default: return nullptr;
  }
}
} // namespace

int Canvas::textWidth(const char* s)
{
  int n = 0;
  for (const char* p = s; *p; ++p) ++n;
  return n > 0 ? n * 4 - 1 : 0;
}

void Canvas::text(int x, int y, const char* s, uint32_t c)
{
  for (const char* p = s; *p; ++p, x += 4) {
    const char ch = *p >= 'a' && *p <= 'z' ? char(*p - 'a' + 'A') : *p;
    const char* g = glyph(ch);
    if (!g) continue;
    for (int row = 0; row < 5; ++row)
      for (int col = 0; col < 3; ++col)
        if (g[row * 3 + col] == '1') blend(x + col, y + row, c);
  }
}

void Canvas::handleBox(double x, double y, int half)
{
  const int ix = int(std::floor(x)) - half, iy = int(std::floor(y)) - half;
  const int s = 2 * half + 1;
  fillRect(ix, iy, s, s, rgba(255, 255, 255));
  strokeRect(ix, iy, s, s, rgba(0, 0, 0));
}

} // namespace model3d
