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

// the distance from the camera of a depth key (infinity: nothing)
double depthOf(double key, const RenderCamera& cam)
{
  if (cam.persp) return key > 0 ? 1 / key : std::numeric_limits<double>::infinity();
  return dot(cam.pos, cam.F) - key;
}

// Lines on the edges of the picture: where the covered pixels end, where objects meet and
// (all edges) at creases and depth gaps. The depth keys of the lines follow the front surface.
void outlineFx(const CameraFx& fx, const Mesh& m, std::vector<uint32_t>& img, std::vector<double>& key,
               const std::vector<int>& face, int w, int h, const RenderCamera& cam)
{
  const size_t n = size_t(w) * h;
  const double inf = std::numeric_limits<double>::infinity();
  std::vector<double> z(n, inf);
  for (size_t i = 0; i < n; ++i)
    if (img[i] >> 24) z[i] = depthOf(key[i], cam);
  std::vector<Vec3> normal(m.faces.size());
  std::vector<char> hasNormal(m.faces.size(), 0);
  auto faceAt = [&](size_t i) { return face[i] > 0 && face[i] <= int(m.faces.size()) ? face[i] - 1 : -1; };
  auto normalOf = [&](int f) -> const Vec3& {
    if (!hasNormal[size_t(f)]) {
      normal[size_t(f)] = faceNormal(m, m.faces[size_t(f)]);
      hasNormal[size_t(f)] = 1;
    }
    return normal[size_t(f)];
  };
  const double cosMax = std::cos(std::max(1.0, std::min(179.0, fx.outlineAngle)) * 3.14159265358979323846 / 180);
  auto edge = [&](size_t a, size_t b) {
    const bool ca = (img[a] >> 24) != 0, cb = (img[b] >> 24) != 0;
    if (ca != cb) return true;
    if (!ca || fx.outlineEdges < 1) return false;
    const int fa = faceAt(a), fb = faceAt(b);
    if (fa < 0 || fb < 0 || fa == fb) return false;
    if (m.faces[size_t(fa)].obj != m.faces[size_t(fb)].obj) return true;
    if (fx.outlineEdges < 2) return false;
    if (dot(normalOf(fa), normalOf(fb)) < cosMax) return true;
    return std::abs(z[a] - z[b]) > 0.08 * std::min(z[a], z[b]);
  };
  // each edge marks the far pixel (outside) or the near one (inside), with the depth of the other side
  const bool outside = fx.outlinePos == 0;
  std::vector<double> mark(n, std::numeric_limits<double>::quiet_NaN());
  auto put = [&](size_t a, size_t b) {
    const size_t far = z[a] >= z[b] ? a : b, near = far == a ? b : a;
    const size_t at = outside ? far : near;
    const double side = outside ? z[near] : z[far];
    if (!(mark[at] == mark[at]) || (outside ? side < mark[at] : side > mark[at])) mark[at] = side;
  };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = size_t(y) * w + x;
      if (x + 1 < w && edge(i, i + 1)) put(i, i + 1);
      if (y + 1 < h && edge(i, i + w)) put(i, i + w);
    }
  // thicker lines: a disc around each mark, only on its own side of the edge
  const int r = std::max(1, std::min(8, fx.outlineWidth)) - 1;
  const uint32_t c = fx.outlineColor | 0xff000000u;
  std::vector<double> front(n, std::numeric_limits<double>::quiet_NaN());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const double side = mark[size_t(y) * w + x];
      if (!(side == side)) continue;
      for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
          const int px = x + dx, py = y + dy;
          if (px < 0 || py < 0 || px >= w || py >= h || dx * dx + dy * dy > r * r + r) continue;
          const size_t j = size_t(py) * w + px;
          if (outside ? z[j] < side * (1 - 1e-6) : !(z[j] < side)) continue;
          if (!(front[j] == front[j]) || side < front[j]) front[j] = side;
        }
    }
  for (size_t j = 0; j < n; ++j) {
    if (!(front[j] == front[j])) continue;
    // a line on empty space takes the depth of the surface in front, for the fog
    if (outside && std::isfinite(front[j]) && !(img[j] >> 24))
      key[j] = cam.persp ? 1 / front[j] : dot(cam.pos, cam.F) - front[j];
    img[j] = c;
  }
}

// The lens: barrel, pincushion or fisheye distortion, chromatic aberration and vignette.
// Moves the depth keys with the colors.
void lensFx(const CameraFx& fx, std::vector<uint32_t>& img, std::vector<double>& key, int w, int h)
{
  const std::vector<uint32_t> src = img;
  const std::vector<double> srcKey = key;
  const double hw = w / 2.0, hh = h / 2.0;
  const double diag = std::sqrt(hw * hw + hh * hh);
  const double k = std::max(0.0, std::min(1.0, fx.lensAmount));
  const double rim = std::min(hw, hh);
  const double fishMax = std::max(0.02, k * 1.4);   // half the angle of view of the fisheye
  const double ca = std::max(0.0, std::min(8.0, fx.chroma)) / std::max(1.0, diag);
  const double vig = std::max(0.0, std::min(1.0, fx.vignette));
  auto sample = [&](double u, double v, size_t& at) {
    const int sx = int(std::floor(u + hw)), sy = int(std::floor(v + hh));
    if (sx < 0 || sy < 0 || sx >= w || sy >= h) return false;
    at = size_t(sy) * w + sx;
    return (src[at] >> 24) != 0;
  };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const double u = x + 0.5 - hw, v = y + 0.5 - hh;
      const double d = std::sqrt(u * u + v * v), r = d / diag;
      double s = 1;   // the source is at (u, v) * s
      if (fx.lens == 1) s = (1 + k * r * r) / (1 + k);
      else if (fx.lens == 2) s = 1 - 0.5 * k * r * r;
      else if (fx.lens == 3) {
        const double rf = d / std::max(1.0, rim);
        if (rf > 1) {
          img[size_t(y) * w + x] = 0;
          continue;
        }
        s = d > 0 ? std::tan(rf * fishMax) / std::tan(fishMax) * diag / d : 0;
      }
      const double su = u * s, sv = v * s;
      size_t at = 0, atR = 0, atB = 0;
      const bool on = sample(su, sv, at);
      double rr = 0, gg = 0, bb = 0;
      bool any = on;
      if (on) {
        rr = src[at] & 255;
        gg = (src[at] >> 8) & 255;
        bb = (src[at] >> 16) & 255;
        key[size_t(y) * w + x] = srcKey[at];
      }
      if (ca > 0) {
        // red a bit bigger, blue a bit smaller, more toward the corners
        const double e = ca * r * diag / std::max(1.0, std::sqrt(su * su + sv * sv));
        const bool onR = sample(su * (1 + e), sv * (1 + e), atR), onB = sample(su * (1 - e), sv * (1 - e), atB);
        rr = onR ? src[atR] & 255 : 0;
        bb = onB ? (src[atB] >> 16) & 255 : 0;
        if (!any && (onR || onB)) key[size_t(y) * w + x] = srcKey[onR ? atR : atB];
        any = any || onR || onB;
      }
      if (!any) {
        img[size_t(y) * w + x] = 0;
        continue;
      }
      if (vig > 0) {
        const double t = std::max(0.0, (r - 0.3) / 0.7), f = 1 - vig * t * t;
        rr *= f;
        gg *= f;
        bb *= f;
      }
      img[size_t(y) * w + x] = pack(rr, gg, bb);
    }
}

// a number from 0 to 1 for a pixel and a frame (the same each time)
double noise(int x, int y, int frame)
{
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(frame) * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return (h & 0xffffff) / double(0x1000000);
}

double chan(uint32_t c, int s) { return (c >> s) & 255; }

// Ambient occlusion: a pixel in a hollow (the pixels at both sides nearer than a flat
// surface would put them: a corner, a crease) gets darker
void aoFx(const CameraFx& fx, std::vector<uint32_t>& img, const std::vector<double>& z, int w, int h)
{
  const int r = std::max(1, std::min(8, fx.aoRadius));
  const double amount = std::max(0.0, std::min(1.0, fx.ao));
  const int dirs[4][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
  const std::vector<uint32_t> src = img;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = size_t(y) * w + x;
      if (!(src[i] >> 24)) continue;
      int near = 0, all = 0;
      for (const auto& d : dirs)
        for (int s = 1; s <= r; ++s) {
          const int ax = x + d[0] * s, ay = y + d[1] * s, bx = x - d[0] * s, by = y - d[1] * s;
          if (ax < 0 || ay < 0 || ax >= w || ay >= h || bx < 0 || by < 0 || bx >= w || by >= h) break;
          const double za = z[size_t(ay) * w + ax], zb = z[size_t(by) * w + bx];
          if (!std::isfinite(za) || !std::isfinite(zb)) break;
          ++all;
          // a hollow, but not an object far in front (that is an edge, not a corner)
          const double mid = (za + zb) / 2;
          if (mid < z[i] * 0.99 && z[i] - std::min(za, zb) < z[i] * 0.3) ++near;
        }
      if (!all || !near) continue;
      const double f = 1 - amount * std::min(1.0, 1.5 * near / all);
      img[i] = pack(chan(src[i], 0) * f, chan(src[i], 8) * f, chan(src[i], 16) * f);
    }
}

// Depth of field: pixels away from the focus are mixed with the pixels around them
void dofFx(const CameraFx& fx, std::vector<uint32_t>& img, const std::vector<double>& z, int w, int h)
{
  const int maxR = std::max(0, std::min(8, fx.dofBlur));
  const double range = std::max(0.01, fx.dofRange);
  const std::vector<uint32_t> src = img;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = size_t(y) * w + x;
      const double off = std::isfinite(z[i]) ? std::abs(z[i] - fx.dofFocus) : 1e9;
      const int r = int(std::lround(maxR * std::max(0.0, std::min(1.0, (off - range) / range))));
      if (r <= 0) continue;
      double sr = 0, sg = 0, sb = 0;
      int n = 0, filled = 0;
      for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
          const int px = x + dx, py = y + dy;
          if (px < 0 || py < 0 || px >= w || py >= h || dx * dx + dy * dy > r * r + r) continue;
          const uint32_t c = src[size_t(py) * w + px];
          ++n;
          if (!(c >> 24)) continue;
          ++filled;
          sr += chan(c, 0);
          sg += chan(c, 8);
          sb += chan(c, 16);
        }
      img[i] = filled * 2 >= n && filled ? pack(sr / filled, sg / filled, sb / filled) : 0;
    }
}

// a box blur of r pixels on each side, rows then columns (in place, 3 channels)
void boxBlur(std::vector<double>& ch, int w, int h, int r)
{
  std::vector<double> tmp(ch.size());
  for (int pass = 0; pass < 2; ++pass) {
    const bool rows = pass == 0;
    const int len = rows ? w : h, lines = rows ? h : w;
    for (int l = 0; l < lines; ++l)
      for (int c = 0; c < 3; ++c) {
        auto at = [&](int k) -> size_t { return (rows ? size_t(l) * w + k : size_t(k) * w + l) * 3 + c; };
        for (int k = 0; k < len; ++k) {
          double s = 0;
          for (int j = std::max(0, k - r); j <= std::min(len - 1, k + r); ++j) s += ch[at(j)];
          tmp[at(k)] = s / (2 * r + 1);
        }
      }
    ch.swap(tmp);
  }
}

// Bloom: the parts brighter than the threshold glow around them
void bloomFx(const CameraFx& fx, std::vector<uint32_t>& img, int w, int h)
{
  const double thr = std::max(0.0, std::min(1.0, fx.bloomThreshold)) * 255;
  std::vector<double> glow(size_t(w) * h * 3, 0);
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    const uint32_t c = img[i];
    if (!(c >> 24) || luma(chan(c, 0), chan(c, 8), chan(c, 16)) < thr) continue;
    for (int k = 0; k < 3; ++k) glow[i * 3 + k] = std::max(0.0, chan(c, k * 8) - thr * 0.5);
  }
  const int r = std::max(1, std::min(8, fx.bloomRadius));
  boxBlur(glow, w, h, r);
  boxBlur(glow, w, h, r);
  const double k = std::max(0.0, std::min(2.0, fx.bloom)) * 2;
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    const double gr = glow[i * 3] * k, gg = glow[i * 3 + 1] * k, gb = glow[i * 3 + 2] * k;
    const uint32_t c = img[i];
    if (c >> 24) img[i] = pack(chan(c, 0) + gr, chan(c, 8) + gg, chan(c, 16) + gb);
  }
}

// VHS: lines that move sideways, a band that tears, and color smeared to the right
void vhsFx(const CameraFx& fx, std::vector<uint32_t>& img, std::vector<double>& key, int w, int h, int frame)
{
  const double a = std::max(0.0, std::min(1.0, fx.vhs));
  const std::vector<uint32_t> src = img;
  const std::vector<double> srcKey = key;
  const int band = int(noise(frame, 7, 3) * h);
  for (int y = 0; y < h; ++y) {
    double shift = (noise(y / 2, frame, 1) - 0.5) * 2 * a;
    if (std::abs(y - band) < 1 + int(3 * a)) shift += (noise(y, frame, 2) - 0.3) * 8 * a;
    const int s = int(std::lround(shift));
    for (int x = 0; x < w; ++x) {
      const int sx = x - s;
      const size_t i = size_t(y) * w + x;
      if (sx < 0 || sx >= w) {
        img[i] = 0;
        continue;
      }
      img[i] = src[size_t(y) * w + sx];
      key[i] = srcKey[size_t(y) * w + sx];
    }
  }
  // the color (not the brightness) smeared over a few pixels to the right
  const int r = 1 + int(std::lround(3 * a));
  const std::vector<uint32_t> line = img;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const size_t i = size_t(y) * w + x;
      if (!(line[i] >> 24)) continue;
      double cb = 0, cr = 0;
      int n = 0;
      for (int k = 0; k <= r && x - k >= 0; ++k) {
        const uint32_t c = line[i - k];
        if (!(c >> 24)) continue;
        const double l = luma(chan(c, 0), chan(c, 8), chan(c, 16));
        cb += chan(c, 16) - l;
        cr += chan(c, 0) - l;
        ++n;
      }
      const uint32_t c = line[i];
      const double l = luma(chan(c, 0), chan(c, 8), chan(c, 16));
      cb /= n;
      cr /= n;
      // back to red, green, blue from the brightness and the two color differences
      const double rr = l + cr, bb = l + cb, gg = (l - 0.299 * rr - 0.114 * bb) / 0.587;
      img[i] = pack(rr, gg, bb);
    }
}

// Black bars to a picture shape, then a frame around it
void frameFx(const CameraFx& fx, std::vector<uint32_t>& img, int w, int h)
{
  const double ratio = fx.letterbox;
  int bx = 0, by = 0;
  if (ratio > 0) {
    if (double(w) / h < ratio) by = int(std::lround((h - w / ratio) / 2));
    else bx = int(std::lround((w - h * ratio) / 2));
  }
  const int b = std::max(0, std::min(64, fx.border));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      uint32_t& px = img[size_t(y) * w + x];
      if (y < by || y >= h - by || x < bx || x >= w - bx) px = 0xff000000u;
      else if (b && (y < by + b || y >= h - by - b || x < bx + b || x >= w - bx - b)) px = fx.borderColor | 0xff000000u;
    }
}

} // anonymous namespace

std::vector<uint32_t> meanPicture(const std::vector<std::vector<uint32_t>>& pictures)
{
  if (pictures.empty()) return {};
  const size_t n = pictures[0].size();
  std::vector<uint32_t> out(n, 0);
  for (size_t i = 0; i < n; ++i) {
    double r = 0, g = 0, b = 0;
    int filled = 0;
    for (const auto& p : pictures) {
      if (i >= p.size() || !(p[i] >> 24)) continue;
      r += chan(p[i], 0);
      g += chan(p[i], 8);
      b += chan(p[i], 16);
      ++filled;
    }
    if (filled * 2 >= int(pictures.size()) && filled) out[i] = pack(r / filled, g / filled, b / filled);
  }
  return out;
}

bool sameFx(const CameraFx& a, const CameraFx& b)
{
  return a.on == b.on && a.pixel == b.pixel && a.snap == b.snap && a.affine == b.affine &&
         a.threePoint == b.threePoint && a.texBits == b.texBits && a.drawDist == b.drawDist && a.fog == b.fog &&
         a.fogColor == b.fogColor && a.fogStart == b.fogStart && a.fogEnd == b.fogEnd &&
         a.saturation == b.saturation && a.tint == b.tint && a.colorBits == b.colorBits && a.dither == b.dither &&
         a.scanlines == b.scanlines && a.palMode == b.palMode && a.palette == b.palette && a.tones == b.tones &&
         a.outline == b.outline && a.outlineColor == b.outlineColor && a.outlineWidth == b.outlineWidth &&
         a.outlineEdges == b.outlineEdges && a.outlineAngle == b.outlineAngle && a.outlinePos == b.outlinePos &&
         a.lens == b.lens && a.lensAmount == b.lensAmount && a.chroma == b.chroma && a.vignette == b.vignette &&
         a.celBands == b.celBands && a.ao == b.ao && a.aoRadius == b.aoRadius && a.silhouette == b.silhouette &&
         a.silhouetteColor == b.silhouetteColor && a.dofBlur == b.dofBlur && a.dofFocus == b.dofFocus &&
         a.dofRange == b.dofRange && a.bloom == b.bloom && a.bloomThreshold == b.bloomThreshold &&
         a.bloomRadius == b.bloomRadius && a.brightness == b.brightness && a.contrast == b.contrast &&
         a.gamma == b.gamma && a.grain == b.grain && a.vhs == b.vhs && a.motionBlur == b.motionBlur &&
         a.ink == b.ink && a.inkSize == b.inkSize && a.heightFog == b.heightFog &&
         a.heightFogLevel == b.heightFogLevel && a.heightFogFade == b.heightFogFade && a.letterbox == b.letterbox &&
         a.border == b.border && a.borderColor == b.borderColor;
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
    CameraFx toon = look(2, 8, 0, 0, 0);
    toon.saturation = 1.15;
    toon.outline = true;
    v.push_back({"Toon", toon});
    CameraFx fish = look(1, 8, 0, 0, 0);
    fish.lens = 3;
    fish.lensAmount = 0.6;
    fish.vignette = 0.4;
    v.push_back({"Fisheye", fish});
    CameraFx cel = look(1, 8, 0, 0, 0);
    cel.celBands = 3;
    cel.outline = true;
    cel.saturation = 1.2;
    v.push_back({"Cel Shading", cel});
    CameraFx vhs = look(2, 8, 0, 0, 0);
    vhs.vhs = 0.6;
    vhs.grain = 0.15;
    vhs.scanlines = 0.2;
    vhs.saturation = 1.2;
    v.push_back({"VHS", vhs});
    CameraFx noir = look(1, 8, 0, 0, 0);
    noir.saturation = 0;
    noir.contrast = 1.4;
    noir.grain = 0.2;
    noir.vignette = 0.5;
    noir.letterbox = 2.35;
    v.push_back({"Film Noir", noir});
    CameraFx comic = look(1, 8, 0, 0, 0);
    comic.ink = 1;
    comic.outline = true;
    comic.outlineWidth = 2;
    comic.saturation = 1.3;
    v.push_back({"Comic", comic});
    return v;
  }();
  return list;
}

namespace {

constexpr uint32_t rgb(int r, int g, int b)
{
  return 0xff000000u | uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16);
}

} // anonymous namespace

const std::vector<BgPreset>& bgPresets()
{
  // photo studio and product showcase backdrops: top / center first
  static const std::vector<BgPreset> list = {
    {"Transparent", kBgTransparent, rgb(128, 128, 128), rgb(64, 64, 64)},
    {"Studio White", kBgLinear, rgb(255, 255, 255), rgb(214, 214, 214)},
    {"Studio Gray", kBgLinear, rgb(158, 158, 158), rgb(88, 88, 88)},
    {"Dark Infinity", kBgRadial, rgb(48, 48, 52), rgb(8, 8, 10)},
    {"Showcase Spotlight", kBgRadial, rgb(250, 248, 244), rgb(150, 144, 136)},
    {"Warm Paper", kBgLinear, rgb(246, 238, 222), rgb(214, 198, 170)},
    {"Sky", kBgLinear, rgb(86, 152, 226), rgb(214, 234, 250)},
    {"Sunset", kBgLinear, rgb(58, 40, 108), rgb(244, 156, 76)},
    {"Night", kBgLinear, rgb(4, 6, 16), rgb(28, 36, 66)},
    {"Green Screen", kBgColor, rgb(0, 177, 64), rgb(0, 177, 64)},
    {"Blue Screen", kBgColor, rgb(0, 71, 187), rgb(0, 71, 187)},
    {"Black", kBgColor, rgb(0, 0, 0), rgb(0, 0, 0)},
  };
  return list;
}

std::string bgPresetName(const RenderOutput& out)
{
  for (const BgPreset& p : bgPresets()) {
    if (p.mode != out.bg) continue;
    if (p.mode == kBgTransparent) return p.name;
    if (p.color == out.bgColor && (p.mode == kBgColor || p.color2 == out.bgColor2)) return p.name;
  }
  return "Custom";
}

void fillBackground(const RenderOutput& out, std::vector<uint32_t>& img, int w, int h)
{
  if (out.bg == kBgTransparent || w <= 0 || h <= 0 || img.size() < size_t(w) * size_t(h)) return;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      uint32_t& px = img[size_t(y) * w + x];
      if (px >> 24) continue;
      double t = 0;
      if (out.bg == kBgLinear) t = h > 1 ? double(y) / (h - 1) : 0;
      else if (out.bg == kBgRadial) {
        const double dx = (x + 0.5) / w - 0.5, dy = ((y + 0.5) / h - 0.5) * h / std::max(1, w);
        t = std::min(1.0, std::sqrt(dx * dx + dy * dy) / 0.62);
      }
      px = pack(chan(out.bgColor, 0) + (chan(out.bgColor2, 0) - chan(out.bgColor, 0)) * t,
                chan(out.bgColor, 8) + (chan(out.bgColor2, 8) - chan(out.bgColor, 8)) * t,
                chan(out.bgColor, 16) + (chan(out.bgColor2, 16) - chan(out.bgColor, 16)) * t);
    }
}

std::string fxPresetName(const CameraFx& fx)
{
  if (!fx.on) return "Off";
  for (const FxPreset& p : fxPresets())
    if (sameFx(p.fx, fx)) return p.name;
  return "Custom";
}

void screenFx(const CameraFx& fx, std::vector<uint32_t>& img, int w, int h, const std::vector<double>* depth,
              const RenderCamera* cam, const std::vector<uint32_t>& palette, int frame)
{
  const bool hfog = fx.heightFog > 0 && depth && cam && depth->size() >= img.size();
  const double contrast = std::max(0.0, std::min(3.0, fx.contrast));
  const double invGamma = 1 / std::max(0.2, std::min(5.0, fx.gamma));
  const bool grade = fx.brightness != 0 || contrast != 1 || invGamma != 1;
  const double grain = std::max(0.0, std::min(1.0, fx.grain)) * 90;
  const int cell = std::max(2, std::min(16, fx.inkSize));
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
      // the background (no surface): no fog
      const bool surface = depth && std::isfinite((*depth)[size_t(y) * w + x]);
      if (fog && surface) {
        const double iz = (*depth)[size_t(y) * w + x];
        const double z = cam->persp ? (iz > 0 ? 1 / iz : std::numeric_limits<double>::infinity()) : camF - iz;
        double t = fx.fogEnd > fx.fogStart ? (z - fx.fogStart) / (fx.fogEnd - fx.fogStart) : (z >= fx.fogStart ? 1 : 0);
        t = std::max(0.0, std::min(1.0, t));
        r += (fr - r) * t;
        g += (fg - g) * t;
        b += (fb - b) * t;
      }
      if (hfog && surface) {
        // the point of the pixel in the world, from its depth: its height is y
        const double key = (*depth)[size_t(y) * w + x];
        Vec3 p;
        if (cam->persp) {
          const double zc = key > 0 ? 1 / key : 1e9;
          const double xc = (x + 0.5 - cam->cx) * zc / cam->k, yc = -(y + 0.5 - cam->cy) * zc / cam->k;
          for (int k = 0; k < 3; ++k) p[k] = cam->pos[k] + cam->R[k] * xc + cam->U[k] * yc - cam->F[k] * zc;
        }
        else {
          const double u = (x + 0.5 - cam->cx) / cam->k + cam->panX, v = -(y + 0.5 - cam->cy) / cam->k + cam->panY;
          for (int k = 0; k < 3; ++k) p[k] = cam->R[k] * u + cam->U[k] * v + cam->F[k] * key;
        }
        const double t = std::max(0.0, std::min(1.0, (fx.heightFogLevel - p[1]) / std::max(0.01, fx.heightFogFade))) *
                         std::max(0.0, std::min(1.0, fx.heightFog));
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
      if (grade) {
        auto adj = [&](double v) {
          v = (v / 255 - 0.5) * contrast + 0.5 + fx.brightness;
          return 255 * std::pow(std::max(0.0, std::min(1.0, v)), invGamma);
        };
        r = adj(r);
        g = adj(g);
        b = adj(b);
      }
      if (grain > 0) {
        const double n = (noise(x, y, frame) - 0.5) * grain;
        r += n;
        g += n;
        b += n;
      }
      if (fx.ink) {
        // dark ink where the pattern of the brightness says so
        const double l = std::max(0.0, std::min(255.0, luma(r, g, b))) / 255;
        bool inkHere = false;
        if (fx.ink == 1) {
          const double cx = (x % cell) + 0.5 - cell / 2.0, cy = (y % cell) + 0.5 - cell / 2.0;
          // the dot covers about (1 - brightness) of the cell
          inkHere = std::sqrt(cx * cx + cy * cy) < std::sqrt((1 - l) / 3.14159265358979) * cell;
        }
        else {
          inkHere = (l < 0.8 && (x + y) % cell == 0) || (l < 0.55 && ((x - y) % cell + cell) % cell == 0) ||
                    (l < 0.3 && y % std::max(2, cell / 2) == 0);
        }
        if (inkHere) {
          r *= 0.2;
          g *= 0.2;
          b *= 0.2;
        }
      }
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
                                    RenderOptions opts, const CameraFx* fx, const std::vector<uint32_t>& palette,
                                    int frame)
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
    opts.celBands = fx->celBands >= 2 ? std::min(8, fx->celBands) : 0;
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
  if (!on) {
    if (opts.output) fillBackground(*opts.output, low, lw, lh);
    return low;
  }
  std::vector<double> key(size_t(lw) * lh, 0);
  std::vector<int> face(size_t(lw) * lh, 0);
  for (int y = 0; y < lh && y < buf.h; ++y)
    for (int x = 0; x < lw && x < buf.w; ++x) {
      key[size_t(y) * lw + x] = buf.cdep[size_t(y) * buf.w + x];
      face[size_t(y) * lw + x] = buf.cfid[size_t(y) * buf.w + x];
    }
  if (fx->silhouette)
    for (uint32_t& c : low)
      if (c >> 24) c = fx->silhouetteColor | 0xff000000u;
  if (fx->ao > 0 || fx->dofBlur > 0) {
    std::vector<double> z(key.size(), std::numeric_limits<double>::infinity());
    for (size_t i = 0; i < z.size(); ++i)
      if (low[i] >> 24) z[i] = depthOf(key[i], cam);
    if (fx->ao > 0) aoFx(*fx, low, z, lw, lh);
    if (fx->outline) outlineFx(*fx, m, low, key, face, lw, lh, cam);
    if (fx->dofBlur > 0) dofFx(*fx, low, z, lw, lh);
  }
  else if (fx->outline)
    outlineFx(*fx, m, low, key, face, lw, lh, cam);
  // the background before the effects of the whole picture (bloom, film, color, palette)
  if (opts.output) fillBackground(*opts.output, low, lw, lh);
  if (fx->bloom > 0) bloomFx(*fx, low, lw, lh);
  if (fx->vhs > 0) vhsFx(*fx, low, key, lw, lh, frame);
  if (fx->lens || fx->chroma > 0 || fx->vignette > 0) lensFx(*fx, low, key, lw, lh);
  screenFx(*fx, low, lw, lh, &key, &cam, palette, frame);
  if (fx->letterbox > 0 || fx->border > 0) frameFx(*fx, low, lw, lh);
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
