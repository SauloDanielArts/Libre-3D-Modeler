// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/camera_fx.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace model3d {

namespace {

// The PS1's ordered dither: added to 8-bit colors before they lose 3 bits (rows by y).
const int kPs1Dither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};
const int kBayer2[2][2] = {{0, 2}, {3, 1}};

// the dither offset at a pixel, in steps of the color levels (about -0.5 .. 0.5)
double ditherOffset(int mode, int x, int y)
{
  if (mode == 1) return kPs1Dither[y & 3][x & 3] / 8.0;
  if (mode == 2) return (kBayer2[y & 1][x & 1] - 1.5) / 4.0;
  return 0;
}

double luma(double r, double g, double b) { return 0.299 * r + 0.587 * g + 0.114 * b; }

uint32_t pack(double r, double g, double b)
{
  auto ch = [](double v) { return uint32_t(std::max(0.0, std::min(255.0, std::round(v)))); };
  return ch(r) | (ch(g) << 8) | (ch(b) << 16) | 0xff000000u;
}

CameraFx look(int pixel, int colorBits, int dither, double snap, double affine)
{
  CameraFx fx;
  fx.on = true;
  fx.pixel = pixel;
  fx.colorBits = colorBits;
  fx.dither = dither;
  fx.snap = snap;
  fx.affine = affine;
  return fx;
}

} // anonymous namespace

bool sameFx(const CameraFx& a, const CameraFx& b)
{
  return a.on == b.on && a.pixel == b.pixel && a.snap == b.snap && a.affine == b.affine &&
         a.threePoint == b.threePoint && a.texBits == b.texBits && a.drawDist == b.drawDist && a.fog == b.fog &&
         a.fogColor == b.fogColor && a.fogStart == b.fogStart && a.fogEnd == b.fogEnd &&
         a.saturation == b.saturation && a.tint == b.tint && a.colorBits == b.colorBits && a.dither == b.dither &&
         a.scanlines == b.scanlines && a.palMode == b.palMode && a.palette == b.palette && a.tones == b.tones;
}

const std::vector<FxPreset>& fxPresets()
{
  static const std::vector<FxPreset> list = [] {
    std::vector<FxPreset> v;
    v.push_back({"Off", CameraFx()});
    v.push_back({"PS1", look(2, 5, 1, 1, 0.6)});
    v.push_back({"PS1 Hi-Res", look(1, 5, 1, 0.5, 0.4)});
    CameraFx n64 = look(2, 6, 0, 0, 0);
    n64.threePoint = true;
    n64.fog = true;
    n64.fogColor = 0xffb4a096u;   // a light gray blue
    n64.fogStart = 4;
    n64.fogEnd = 20;
    v.push_back({"N64", n64});
    CameraFx gb = look(2, 8, 2, 1, 0.6);
    gb.palMode = 2;
    gb.palette = "gameboy";
    gb.tones = 4;
    v.push_back({"Game Boy", gb});
    CameraFx crt = look(2, 6, 0, 0, 0);
    crt.scanlines = 0.4;
    crt.saturation = 1.1;
    v.push_back({"CRT", crt});
    return v;
  }();
  return list;
}

std::string fxPresetName(const CameraFx& fx)
{
  if (!fx.on) return "Off";
  for (const FxPreset& p : fxPresets())
    if (sameFx(p.fx, fx)) return p.name;
  return "Custom";
}

void screenFx(const CameraFx& fx, std::vector<uint32_t>& img, int w, int h, const std::vector<double>* depth,
              const RenderCamera* cam, const std::vector<uint32_t>& palette)
{
  if (w <= 0 || h <= 0 || img.size() < size_t(w) * size_t(h)) return;
  const bool fog = fx.fog && depth && cam && depth->size() >= img.size();
  const double fr = fx.fogColor & 255, fg = (fx.fogColor >> 8) & 255, fb = (fx.fogColor >> 16) & 255;
  const double tr = (fx.tint & 255) / 255.0, tg = ((fx.tint >> 8) & 255) / 255.0, tb = ((fx.tint >> 16) & 255) / 255.0;
  const double camF = cam ? dot(cam->pos, cam->F) : 0;

  // the palette: as it is (nearest color) or its tones from dark to light
  std::vector<uint32_t> pal;
  for (uint32_t c : palette)
    if ((c >> 24) >= 0x80) pal.push_back(c | 0xff000000u);
  const int mode = pal.empty() && fx.palMode == 1 ? 0 : fx.palMode;
  std::vector<uint32_t> tones;
  if (mode == 2) {
    std::vector<uint32_t> sorted = pal;
    auto lum = [](uint32_t c) { return luma(c & 255, (c >> 8) & 255, (c >> 16) & 255); };
    std::stable_sort(sorted.begin(), sorted.end(), [&](uint32_t a, uint32_t b) { return lum(a) < lum(b); });
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    int n = std::max(2, std::min(8, fx.tones));
    if (sorted.empty())
      for (int k = 0; k < n; ++k) tones.push_back(pack(255.0 * k / (n - 1), 255.0 * k / (n - 1), 255.0 * k / (n - 1)));
    else {
      n = std::min(n, int(sorted.size()));
      for (int k = 0; k < n; ++k)
        tones.push_back(sorted[n == 1 ? 0 : size_t(std::lround(double(k) * (sorted.size() - 1) / (n - 1)))]);
    }
  }
  // nearest color: one search a 15-bit color
  std::vector<int> nearest(mode == 1 ? 32768 : 0, -1);
  auto nearestOf = [&](int r, int g, int b) {
    const int key = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
    int& slot = nearest[size_t(key)];
    if (slot < 0) {
      long best = std::numeric_limits<long>::max();
      for (int i = 0; i < int(pal.size()); ++i) {
        const long dr = long(pal[i] & 255) - r, dg = long((pal[i] >> 8) & 255) - g, db = long((pal[i] >> 16) & 255) - b;
        const long d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < best) {
          best = d;
          slot = i;
        }
      }
    }
    return pal[size_t(slot)];
  };
  const int levels = (1 << std::max(1, std::min(8, fx.colorBits))) - 1;
  const double step = 255.0 / levels;

  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      uint32_t& px = img[size_t(y) * w + x];
      if ((px >> 24) == 0) continue;
      double r = px & 255, g = (px >> 8) & 255, b = (px >> 16) & 255;
      if (fog) {
        const double iz = (*depth)[size_t(y) * w + x];
        const double z = cam->persp ? (iz > 0 ? 1 / iz : std::numeric_limits<double>::infinity()) : camF - iz;
        double t = fx.fogEnd > fx.fogStart ? (z - fx.fogStart) / (fx.fogEnd - fx.fogStart) : (z >= fx.fogStart ? 1 : 0);
        t = std::max(0.0, std::min(1.0, t));
        r += (fr - r) * t;
        g += (fg - g) * t;
        b += (fb - b) * t;
      }
      if (fx.saturation != 1) {
        const double l = luma(r, g, b);
        r = l + (r - l) * fx.saturation;
        g = l + (g - l) * fx.saturation;
        b = l + (b - l) * fx.saturation;
      }
      r *= tr;
      g *= tg;
      b *= tb;
      const double d = ditherOffset(fx.dither, x, y);
      if (mode == 2) {
        const int n = int(tones.size());
        const double l = std::max(0.0, std::min(255.0, luma(r, g, b))) / 255.0;
        px = tones[size_t(std::max(0, std::min(n - 1, int(std::floor(l * n + d)))))];
      }
      else if (mode == 1) {
        auto ch = [&](double v) { return int(std::max(0.0, std::min(255.0, std::round(v + d * 32)))); };
        px = nearestOf(ch(r), ch(g), ch(b));
      }
      else if (levels < 255) {
        auto ch = [&](double v) { return std::max(0.0, std::min(double(levels), std::round(v / step + d))) * step; };
        px = pack(ch(r), ch(g), ch(b));
      }
      else
        px = pack(r, g, b);
    }
}

std::vector<uint32_t> renderPicture(const Mesh& m, const std::function<RenderCamera(int, int)>& camAt, int W, int H,
                                    RenderOptions opts, const CameraFx* fx, const std::vector<uint32_t>& palette)
{
  const bool on = fx && fx->on;
  const int N = on ? std::max(1, std::min(16, fx->pixel)) : 1;
  const int lw = (W + N - 1) / N, lh = (H + N - 1) / N;
  if (on) {
    opts.snap = std::max(0.0, fx->snap);
    opts.affine = std::max(0.0, std::min(1.0, fx->affine));
    opts.threePoint = fx->threePoint;
    opts.texBits = std::max(1, std::min(8, fx->texBits));
    opts.drawDist = std::max(0.0, fx->drawDist);
  }
  const RenderCamera cam = camAt(lw, lh);
  RenderBuffer buf;
  render(m, cam, buf, nullptr, opts);
  std::vector<uint32_t> low(size_t(lw) * lh, 0);
  for (int y = 0; y < lh && y < buf.h; ++y)
    for (int x = 0; x < lw && x < buf.w; ++x) {
      const uint32_t c = buf.col[size_t(y) * buf.w + x];
      if ((c >> 24) >= 0x80) low[size_t(y) * lw + x] = c | 0xff000000u;
    }
  if (!on) return low;
  screenFx(*fx, low, lw, lh, &buf.cdep, &cam, palette);
  // bigger in square pixels, the part past the output cut evenly at both sides
  const int ox = (lw * N - W) / 2, oy = (lh * N - H) / 2;
  const double dark = std::max(0.0, std::min(1.0, fx->scanlines));
  std::vector<uint32_t> out(size_t(W) * H, 0);
  for (int y = 0; y < H; ++y) {
    const int ly = std::min(lh - 1, (y + oy) / N);
    // the gaps between the lines: the last row of each picture line (two from 6 rows up)
    const int r = (y + oy) % N;
    const bool gap = dark > 0 && (N == 1 ? (y & 1) == 1 : r >= N - (N >= 6 ? 2 : 1));
    for (int x = 0; x < W; ++x) {
      uint32_t c = low[size_t(ly) * lw + std::min(lw - 1, (x + ox) / N)];
      if (gap && (c >> 24)) {
        const double k = 1 - dark;
        c = pack((c & 255) * k, ((c >> 8) & 255) * k, ((c >> 16) & 255) * k);
      }
      out[size_t(y) * W + x] = c;
    }
  }
  return out;
}

} // namespace model3d
