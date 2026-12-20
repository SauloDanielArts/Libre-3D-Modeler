// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/render.h"
#include "model3d/light.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace model3d {

namespace {

const double kHuge = std::numeric_limits<double>::infinity();
const double kNear = 0.02;

// a point of a surface for the scene's lights: world position and normal
struct Wn {
  double px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0;
};

Wn lerpWn(const Wn& a, const Wn& b, double t)
{
  return Wn{a.px + (b.px - a.px) * t, a.py + (b.py - a.py) * t, a.pz + (b.pz - a.pz) * t,
            a.nx + (b.nx - a.nx) * t, a.ny + (b.ny - a.ny) * t, a.nz + (b.nz - a.nz) * t};
}

// a projected polygon point: screen x, y, depth key, perspective factor, texture u, v, light (Shade Smooth)
struct Pt {
  double x, y, iz, q, u, v, l;
  Wn w;
};

// camera-space point for clipping: right, up, distance, texture u, v, light
struct Cs {
  double x, y, z, u, v, l;
  Wn w;
};

long long floorLL(double x) { return (long long)std::floor(x); }
int floorMod(long long a, int n)
{
  long long r = a % n;
  return int(r < 0 ? r + n : r);
}

// keeps the part of the polygon with depth >= z (keepFar) or <= z
std::vector<Cs> clipDepth(const std::vector<Cs>& list, double z, bool keepFar)
{
  std::vector<Cs> out;
  const std::size_t cnt = list.size();
  for (std::size_t k = 0; k < cnt; ++k) {
    const Cs& a = list[k];
    const Cs& c = list[(k + 1) % cnt];
    const bool ain = keepFar ? a.z >= z : a.z <= z;
    const bool cin = keepFar ? c.z >= z : c.z <= z;
    if (ain) out.push_back(a);
    if (ain != cin) {
      const double t = (z - a.z) / (c.z - a.z);
      out.push_back(Cs{a.x + (c.x - a.x) * t, a.y + (c.y - a.y) * t, z, a.u + (c.u - a.u) * t, a.v + (c.v - a.v) * t,
                       a.l + (c.l - a.l) * t, lerpWn(a.w, c.w, t)});
    }
  }
  return out;
}

struct UVBox {
  double u0, u1, v0, v1;
};

bool facePoints(const RenderCamera& cam, const Mesh& m, const Face& f, const std::vector<Projected>& P,
                std::vector<Pt>& pts, UVBox& ub, const std::vector<double>& light, const std::vector<Vec3>& nrm)
{
  auto wn = [&](std::size_t k) {
    const Vec3& p = m.verts[f.v[k]].p;
    const Vec3 n = k < nrm.size() ? nrm[k] : Vec3{{0, 0, 0}};
    return Wn{p[0], p[1], p[2], n[0], n[1], n[2]};
  };
  const double nearClip = cam.nearClip >= 0 ? cam.nearClip : kNear;
  const bool hasFar = cam.farClip >= 0;
  bool clipNeeded = false;
  for (int vi : f.v) {
    const Projected& pp = P[vi];
    if (cam.persp && (pp.zc < nearClip || (hasFar && pp.zc > cam.farClip))) clipNeeded = true;
  }
  pts.clear();
  if (clipNeeded) {
    std::vector<Cs> cs;
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      const Vec3& p = m.verts[f.v[k]].p;
      const Vec3 d{{p[0] - cam.pos[0], p[1] - cam.pos[1], p[2] - cam.pos[2]}};
      cs.push_back(Cs{dot(d, cam.R), dot(d, cam.U), -dot(d, cam.F), f.uv[k].u, f.uv[k].v, light[k], wn(k)});
    }
    std::vector<Cs> out = clipDepth(cs, nearClip, true);
    if (hasFar && out.size() >= 3) out = clipDepth(out, cam.farClip, false);
    for (const Cs& c : out) {
      const double q = 1 / c.z;
      pts.push_back(Pt{cam.cx + c.x * q * cam.k, cam.cy - c.y * q * cam.k, q, q, c.u, c.v, c.l, c.w});
    }
  }
  else {
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      const Projected& pp = P[f.v[k]];
      if (!pp.ok) return false;
      pts.push_back(Pt{pp.x, pp.y, pp.iz, pp.q, f.uv[k].u, f.uv[k].v, light[k], wn(k)});
    }
  }
  if (pts.size() < 3) return false;
  double u0 = kHuge, u1 = -kHuge, v0 = kHuge, v1 = -kHuge;
  for (const UV& t : f.uv) {
    u0 = std::min(u0, t.u); u1 = std::max(u1, t.u);
    v0 = std::min(v0, t.v); v1 = std::max(v1, t.v);
  }
  ub = UVBox{u0, std::max(u0, u1 - 1e-4), v0, std::max(v0, v1 - 1e-4)};
  return true;
}

// a texel coordinate past the border of the texture: repeated, clamped or mirrored
inline int wrapTexel(long long t, int n, int wrap)
{
  if (wrap == kWrapClamp) return int(t < 0 ? 0 : t >= n ? n - 1 : t);
  if (wrap == kWrapMirror) {
    const int p = floorMod(t, 2 * n);
    return p < n ? p : 2 * n - 1 - p;
  }
  return floorMod(t, n);
}

// how a face's texels become colors: a material's tint, alpha and emission
struct Look {
  bool material = false;
  uint32_t tint = 0xffffffffu;   // multiplies the texel (abgr)
  int cutoff = 128;              // alpha from which a texel is opaque (0: every texel is)
  int er = 0, eg = 0, eb = 0;    // emission added after the shading
  bool blend = false;            // Alpha Blend: a texel partly transparent mixes with what is behind
  bool threePoint = false;       // camera effects: the N64 texture filter
  int texBits = 8;               // camera effects: bits a channel the texels keep
  bool smooth = false;           // Shade Smooth: the light of each pixel comes from the corners (Pt::l)
  int bands = 0;                 // cel shading (celLevel)
  const LightRig* rig = nullptr; // the scene's lights: computed on each pixel (Pt::w)
  double dim = 1;                // the scene's light times this (inside, selected)
};

// a color in the scene's light: each channel times its light, in steps of 1/16
uint32_t shadeRGB(uint32_t c, const double l[3], int bands)
{
  uint32_t out = c & 0xff000000u;
  for (int i = 0; i < 3; ++i) {
    double k = std::max(0.0, l[i]);
    k = bands >= 2 ? std::floor(k * bands + 0.5) / bands : std::floor(k * 16 + 0.5) / 16;
    out |= uint32_t(std::min(255.0, std::floor(((c >> (8 * i)) & 255) * k))) << (8 * i);
  }
  return out;
}

// Cel shading: a light level (0..16) put in one of n bands, from half light to full
int celLevel(double level, int n)
{
  if (n < 2) return int(std::floor(level + 0.5));
  const double t = std::max(0.0, std::min(1.0, (level / 16 - 0.62) / 0.38));
  const int b = std::min(n - 1, int(std::floor(t * n)));
  return int(std::floor(16 * (0.5 + 0.5 * b / (n - 1)) + 0.5));
}

// the three texels nearest (u, v) mixed over the triangle of the texel square it is in (N64)
uint32_t threePointTexel(const Texture& t, int stride, double u, double v)
{
  const double pu = u - 0.5, pv = v - 0.5;
  const long long bu = floorLL(pu), bv = floorLL(pv);
  const double fu = pu - double(bu), fv = pv - double(bv);
  auto at = [&](long long x, long long y) {
    return t.data[size_t(wrapTexel(y, t.h, t.wrap)) * size_t(stride) + size_t(wrapTexel(x, t.w, t.wrap))];
  };
  const uint32_t a = at(bu, bv), b = at(bu + 1, bv), c = at(bu, bv + 1), d = at(bu + 1, bv + 1);
  uint32_t out = 0;
  for (int s = 0; s < 32; s += 8) {
    const double ca = (a >> s) & 255, cb = (b >> s) & 255, cc = (c >> s) & 255, cd = (d >> s) & 255;
    const double x = fu + fv <= 1 ? ca + fu * (cb - ca) + fv * (cc - ca) : cd + (1 - fu) * (cc - cd) + (1 - fv) * (cb - cd);
    out |= uint32_t(std::max(0.0, std::min(255.0, std::round(x)))) << s;
  }
  return out;
}

// a color with fewer bits a channel (the alpha stays)
uint32_t cutBits(uint32_t c, int bits)
{
  const int levels = (1 << bits) - 1;
  uint32_t out = c & 0xff000000u;
  for (int s = 0; s < 24; s += 8) {
    const int v = int((c >> s) & 255);
    out |= uint32_t((v * levels + 127) / 255 * 255 / levels) << s;
  }
  return out;
}

// a color (abgr) with alpha a over the one in the buffer
inline uint32_t blendOver(uint32_t src, int a, uint32_t dst)
{
  const int da = int(dst >> 24);
  const int oa = a + da * (255 - a) / 255;
  if (oa <= 0) return 0;
  auto ch = [&](int sh) {
    const int sc = int((src >> sh) & 255), dc = int((dst >> sh) & 255);
    return uint32_t(std::min(255, (sc * a + dc * da * (255 - a) / 255) / oa)) << sh;
  };
  return ch(0) | ch(8) | ch(16) | (uint32_t(oa) << 24);
}

inline uint32_t mulColor(uint32_t c, uint32_t t)
{
  if (t == 0xffffffffu) return c;
  auto ch = [&](int s) { return uint32_t(((c >> s) & 255) * ((t >> s) & 255) / 255) << s; };
  return ch(0) | ch(8) | ch(16) | ch(24);
}

inline uint32_t addEmission(uint32_t c, const Look& lk)
{
  if (!lk.er && !lk.eg && !lk.eb) return c;
  const int r = std::min(255, int(c & 255) + lk.er), g = std::min(255, int((c >> 8) & 255) + lk.eg),
            bl = std::min(255, int((c >> 16) & 255) + lk.eb);
  return (c & 0xff000000u) | uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(bl) << 16);
}

void rasterTri(RenderBuffer& b, const Pt& A, const Pt& B, const Pt& C, int fid, const Texture* tex,
               int level, uint32_t solid, bool holes, const UVBox& ub, const Look& lk = Look())
{
  const double x0 = A.x, y0 = A.y, x1 = B.x, y1 = B.y, x2 = C.x, y2 = C.y;
  const double area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
  if (area > -1e-9 && area < 1e-9) return;
  const int W = b.w, H = b.h;
  const long long minx = std::max(0LL, floorLL(std::min({x0, x1, x2})));
  const long long maxx = std::min((long long)W - 1, (long long)std::ceil(std::max({x0, x1, x2})));
  const long long miny = std::max(0LL, floorLL(std::min({y0, y1, y2})));
  const long long maxy = std::min((long long)H - 1, (long long)std::ceil(std::max({y0, y1, y2})));
  if (minx > maxx || miny > maxy) return;
  const double inv = 1 / area;

  const double w0dx = (y1 - y2) * inv, w0dy = (x2 - x1) * inv;
  const double w1dx = (y2 - y0) * inv, w1dy = (x0 - x2) * inv;
  const double w2dx = -(w0dx + w1dx);
  const double px = minx + 0.5, py = miny + 0.5;
  double w0r = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv;
  double w1r = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv;

  const double z0 = A.iz, z1 = B.iz, z2 = C.iz;
  const double q0 = A.q, q1 = B.q, q2 = C.q;
  const double a0 = A.u * q0, a1 = B.u * q1, a2 = C.u * q2;
  const double c0 = A.v * q0, c1 = B.v * q1, c2 = C.v * q2;
  const double izdx = w0dx * z0 + w1dx * z1 + w2dx * z2;
  const double qdx = w0dx * q0 + w1dx * q1 + w2dx * q2;
  const double udx = w0dx * a0 + w1dx * a1 + w2dx * a2;
  const double vdx = w0dx * c0 + w1dx * c1 + w2dx * c2;
  const bool sm = lk.smooth;
  const double l0 = A.l, l1 = B.l, l2 = C.l;
  const double ldx = w0dx * l0 + w1dx * l1 + w2dx * l2;
  // the scene's lights: world point and normal, perspective-correct like u, v
  const bool lit3 = lk.rig != nullptr;
  double W0[6], W1[6], W2[6], Wdx[6], Ws[6];
  if (lit3) {
    const Pt* ps[3] = {&A, &B, &C};
    double* dst[3] = {W0, W1, W2};
    for (int j = 0; j < 3; ++j) {
      const Wn& w = ps[j]->w;
      const double v[6] = {w.px, w.py, w.pz, w.nx, w.ny, w.nz};
      for (int i = 0; i < 6; ++i) dst[j][i] = v[i] * ps[j]->q;
    }
    for (int i = 0; i < 6; ++i) Wdx[i] = w0dx * W0[i] + w1dx * W1[i] + w2dx * W2[i];
  }
  const double eps = -1e-7;
  const uint32_t solidC = tex ? 0 : addEmission(shadeColor(solid | 0xff000000u, level), lk);
  const int stride = tex ? (tex->stride > 0 ? tex->stride : tex->w) : 0;
  const long long span = maxx - minx;

  for (long long y = miny; y <= maxy; ++y) {
    // the run of pixels inside the three edges
    long long lo = 0, hi = span;
    const double w2r = 1 - w0r - w1r;
    for (int e = 0; e < 3; ++e) {
      const double wr = e == 0 ? w0r : e == 1 ? w1r : w2r;
      const double d = e == 0 ? w0dx : e == 1 ? w1dx : w2dx;
      if (d != 0) {
        double t = (eps - wr) / d;
        if (t < -1) t = -1;
        else if (t > span + 1) t = double(span + 1);
        if (d > 0) {
          long long ti = (long long)std::ceil(t);
          if (wr + d * (ti - 1) >= eps) ti = ti - 1;
          else if (wr + d * ti < eps) ti = ti + 1;
          if (ti > lo) lo = ti;
        }
        else {
          long long ti = (long long)std::floor(t);
          if (wr + d * (ti + 1) >= eps) ti = ti + 1;
          else if (wr + d * ti < eps) ti = ti - 1;
          if (ti < hi) hi = ti;
        }
      }
      else if (wr < eps) {
        hi = -1;
      }
    }
    if (lo <= hi) {
      const double w0 = w0r + w0dx * lo, w1 = w1r + w1dx * lo;
      const double w2 = 1 - w0 - w1;
      double iz = w0 * z0 + w1 * z1 + w2 * z2;
      const double qs = w0 * q0 + w1 * q1 + w2 * q2;
      const double us = w0 * a0 + w1 * a1 + w2 * a2;
      const double vs = w0 * c0 + w1 * c1 + w2 * c2;
      const double ls = w0 * l0 + w1 * l1 + w2 * l2;
      if (lit3)
        for (int i = 0; i < 6; ++i) Ws[i] = w0 * W0[i] + w1 * W1[i] + w2 * W2[i];
      const std::size_t row = std::size_t(y) * W;
      const long long xs = minx + lo, xe = minx + hi;
      for (long long x = xs; x <= xe; ++x) {
        const std::size_t idx = row + std::size_t(x);
        if (iz > b.cdep[idx]) {
          // Shade Smooth: the light between the corners, in the same 16 levels
          int lv = level;
          if (sm) lv = std::max(0, std::min(16, lk.bands ? celLevel(ls + ldx * double(x - xs), lk.bands)
                                                         : int(std::floor(ls + ldx * double(x - xs) + 0.5))));
          auto shadeAt = [&](uint32_t c) -> uint32_t {
            if (!lit3) return addEmission(shadeColor(c | 0xff000000u, lv), lk);
            const double k = double(x - xs);
            const double q = qs + qdx * k;
            const double iq = q != 0 ? 1 / q : 0;
            double v[6];
            for (int i = 0; i < 6; ++i) v[i] = (Ws[i] + Wdx[i] * k) * iq;
            double l[3];
            lk.rig->shade(Vec3{{v[0], v[1], v[2]}}, normalize(Vec3{{v[3], v[4], v[5]}}), l);
            for (double& e : l) e *= lk.dim;
            return addEmission(shadeRGB(c | 0xff000000u, l, lk.bands), lk);
          };
          if (tex) {
            const long long k = x - xs;
            const double q = qs + qdx * k;
            double uu = (us + udx * k) / q, vv = (vs + vdx * k) / q;
            if (uu < ub.u0) uu = ub.u0; else if (uu > ub.u1) uu = ub.u1;
            if (vv < ub.v0) vv = ub.v0; else if (vv > ub.v1) vv = ub.v1;
            const int tx = wrapTexel(floorLL(uu), tex->w, tex->wrap);
            const int ty = wrapTexel(floorLL(vv), tex->h, tex->wrap);
            const int ti = ty * stride + tx + 1;
            if (iz > b.dep[idx]) {
              b.dep[idx] = iz;
              b.fid[idx] = fid;
              b.ti[idx] = ti;
            }
            uint32_t c = lk.threePoint ? threePointTexel(*tex, stride, uu, vv) : tex->data[ti - 1];
            if (lk.texBits < 8) c = cutBits(c, lk.texBits);
            if (lk.material) c = mulColor(c, lk.tint);
            const int ca = int(c >> 24);
            if (lk.blend && ca > 0 && ca < 255) {
              // partly transparent: over what is behind, which stays visible (no depth written)
              b.col[idx] = blendOver(shadeAt(c), ca, b.col[idx]);
              b.cfid[idx] = fid;
              b.cti[idx] = ti;
            }
            else if (ca >= lk.cutoff && !(lk.blend && ca == 0)) {
              b.cdep[idx] = iz;
              b.col[idx] = shadeAt(c);
              b.cfid[idx] = fid;
              b.cti[idx] = ti;
            }
            else if (holes) {
              b.cdep[idx] = iz;
              b.col[idx] = shadeColor((((tx >> 1) + (ty >> 1)) & 1) == 0 ? 0xff808080u : 0xffc0c0c0u, lv);
            }
          }
          else if (lk.blend && int(solid >> 24) < 255) {
            b.col[idx] = blendOver(sm || lit3 ? shadeAt(solid) : solidC, int(solid >> 24), b.col[idx]);
            b.cfid[idx] = fid;
            if (iz > b.dep[idx]) {
              b.dep[idx] = iz;
              b.fid[idx] = fid;
            }
          }
          else {
            b.cdep[idx] = iz;
            b.col[idx] = sm || lit3 ? shadeAt(solid) : solidC;
            b.cfid[idx] = fid;
            if (iz > b.dep[idx]) {
              b.dep[idx] = iz;
              b.fid[idx] = fid;
            }
          }
        }
        iz += izdx;
      }
    }
    w0r += w0dy;
    w1r += w1dy;
  }
}

} // anonymous namespace

RenderCamera makeCamera(const ViewParams& view, int w, int h, double pxScale)
{
  RenderCamera cam;
  cam.w = w;
  cam.h = h;
  cam.cx = w / 2.0;
  cam.cy = h / 2.0;
  if (view.persp) {
    const double cp = std::cos(view.pitch);
    const Vec3 F{{cp * std::sin(view.yaw), std::sin(view.pitch), cp * std::cos(view.yaw)}};
    Vec3 R{{std::cos(view.yaw), 0, -std::sin(view.yaw)}};
    Vec3 U = cross(F, R);
    if (view.roll != 0) {
      const double cr = std::cos(view.roll), sr = std::sin(view.roll);
      const Vec3 R2{{R[0] * cr + U[0] * sr, R[1] * cr + U[1] * sr, R[2] * cr + U[2] * sr}};
      const Vec3 U2{{U[0] * cr - R[0] * sr, U[1] * cr - R[1] * sr, U[2] * cr - R[2] * sr}};
      R = R2;
      U = U2;
    }
    cam.R = R;
    cam.U = U;
    cam.F = F;
    cam.pos = Vec3{{view.target[0] + F[0] * view.dist, view.target[1] + F[1] * view.dist,
                    view.target[2] + F[2] * view.dist}};
    if (view.ortho) {
      cam.persp = false;
      cam.k = h * 1.1 / view.dist;
      cam.panX = dot(view.target, R);
      cam.panY = dot(view.target, U);
    }
    else {
      cam.persp = true;
      cam.k = h * 1.1 * view.lens / 50;
    }
    cam.nearClip = view.clipStart;
    cam.farClip = view.clipEnd;
    if (view.hasCamZoom || view.shiftX != 0 || view.shiftY != 0) {
      const double z = view.hasCamZoom ? view.camZoom : 1;
      const double S = h * z * std::max(1.0, view.camAspect > 0 ? view.camAspect : double(w) / h);
      cam.k *= z;
      cam.cx = w / 2.0 - view.shiftX * S;
      cam.cy = h / 2.0 + view.shiftY * S;
    }
  }
  else {
    cam.R = view.R;
    cam.U = view.U;
    cam.F = view.F;
    cam.k = view.zoom / pxScale;
    cam.panX = view.panX;
    cam.panY = view.panY;
  }
  return cam;
}

Projected project(const RenderCamera& cam, const Vec3& p)
{
  Projected r;
  if (cam.persp) {
    const double dx = p[0] - cam.pos[0], dy = p[1] - cam.pos[1], dz = p[2] - cam.pos[2];
    const double xc = dx * cam.R[0] + dy * cam.R[1] + dz * cam.R[2];
    const double yc = dx * cam.U[0] + dy * cam.U[1] + dz * cam.U[2];
    const double zc = -(dx * cam.F[0] + dy * cam.F[1] + dz * cam.F[2]);
    r.zc = zc;
    if (zc < 1e-4) return r;
    const double q = 1 / zc;
    r.ok = true;
    r.x = cam.cx + xc * q * cam.k;
    r.y = cam.cy - yc * q * cam.k;
    r.iz = q;
    r.q = q;
    return r;
  }
  const double u = dot(p, cam.R), v = dot(p, cam.U), d = dot(p, cam.F);
  r.ok = true;
  r.x = cam.cx + (u - cam.panX) * cam.k;
  r.y = cam.cy - (v - cam.panY) * cam.k;
  r.iz = d;
  r.q = 1;
  r.zc = d;
  return r;
}

void RenderBuffer::resize(int nw, int nh)
{
  w = nw;
  h = nh;
  const std::size_t n = std::size_t(w) * h;
  col.assign(n, 0);
  cdep.assign(n, -kHuge);
  dep.assign(n, -kHuge);
  fid.assign(n, 0);
  cfid.assign(n, 0);
  ti.assign(n, 0);
  cti.assign(n, 0);
  faceLevel.clear();
}

void RenderBuffer::clear()
{
  std::fill(col.begin(), col.end(), 0);
  std::fill(cdep.begin(), cdep.end(), -kHuge);
  std::fill(dep.begin(), dep.end(), -kHuge);
  std::fill(fid.begin(), fid.end(), 0);
  std::fill(cfid.begin(), cfid.end(), 0);
  faceLevel.clear();
}

uint32_t shadeColor(uint32_t c, int level)
{
  if (level >= 16) return c;
  const double f = level / 16.0;
  const uint32_t r = uint32_t(std::floor((c & 255) * f));
  const uint32_t g = uint32_t(std::floor(((c >> 8) & 255) * f));
  const uint32_t bl = uint32_t(std::floor(((c >> 16) & 255) * f));
  return r | (g << 8) | (bl << 16) | (c & 0xff000000u);
}

void render(const Mesh& m, const RenderCamera& cam, RenderBuffer& b, const Texture* tex, const RenderOptions& opts)
{
  if (b.w != cam.w || b.h != cam.h) b.resize(cam.w, cam.h);
  else b.clear();
  if (tex && !tex->data) tex = nullptr;
  std::vector<Projected> P(m.verts.size());
  for (std::size_t i = 0; i < m.verts.size(); ++i) P[i] = project(cam, m.verts[i].p);
  static const Vec3 kLight = normalize(Vec3{{0.45, 0.8, 0.55}});

  struct Rec {
    int fi;
    Vec3 n;
    double facing;
    int front;
    double z;
    bool blend;   // Alpha Blend material: drawn after the others, the farthest first
  };
  // camera effects: a face with a vertex past the draw distance is not drawn
  auto tooFar = [&](const Face& f) {
    if (opts.drawDist <= 0) return false;
    for (int vi : f.v) {
      const Vec3& p = m.verts[vi].p;
      const double dx = p[0] - cam.pos[0], dy = p[1] - cam.pos[1], dz = p[2] - cam.pos[2];
      if (dx * dx + dy * dy + dz * dz > opts.drawDist * opts.drawDist) return true;
    }
    return false;
  };
  std::vector<Rec> order;
  for (int fi = 0; fi < int(m.faces.size()); ++fi) {
    const Face& f = m.faces[fi];
    if (f.v.size() < 3) continue;
    const Vec3 n = faceNormal(m, f);
    const Vec3& p0 = m.verts[f.v[0]].p;
    const double facing = cam.persp
      ? n[0] * (cam.pos[0] - p0[0]) + n[1] * (cam.pos[1] - p0[1]) + n[2] * (cam.pos[2] - p0[2])
      : dot(n, cam.F);
    const Material* mt = faceMaterial(m, f);
    const bool twoSided = mt ? !mt->backfaceCulling : f.doubleSided;
    if ((facing > 1e-9 || twoSided || opts.backfaces || opts.faceOrientation) && !f.hidden &&
        !(opts.editHidden && f.hide) && !(f.obj && opts.hiddenObjects.count(f.obj)) && !tooFar(f)) {
      double z = cam.persp ? -kHuge : kHuge;
      for (int vi : f.v) {
        double d = P[vi].zc;
        if (cam.persp) d = -d;
        if (d > z || z == kHuge) z = d;
      }
      order.push_back(Rec{fi, n, facing, facing > 1e-9 ? 1 : 0, z, mt && mt->alphaMode == kAlphaBlend});
    }
  }
  // front faces first, nearest first: the depth test then skips most hidden pixels
  // (Alpha Blend faces last, the farthest first, so each mixes with what is behind it)
  std::stable_sort(order.begin(), order.end(), [](const Rec& a, const Rec& c) {
    if (a.blend != c.blend) return !a.blend;
    if (a.blend) {
      if (a.z != c.z) return a.z < c.z;
      return a.fi < c.fi;
    }
    if (a.front != c.front) return a.front > c.front;
    if (a.z != c.z) return a.z > c.z;
    return a.fi < c.fi;
  });
  // Shade Smooth: a normal for each corner
  bool anySmooth = false;
  for (const Rec& rec : order) anySmooth = anySmooth || m.faces[size_t(rec.fi)].smooth;
  const std::vector<std::vector<Vec3>> cn = anySmooth ? cornerNormals(m) : std::vector<std::vector<Vec3>>();
  std::vector<Pt> pts;
  std::vector<double> light;
  std::vector<Vec3> nrm;
  for (const Rec& rec : order) {
    const Face& f = m.faces[rec.fi];
    const Material* mt = faceMaterial(m, f);
    Vec3 n = rec.n;
    const bool inside = rec.facing <= 1e-9 && !(mt ? !mt->backfaceCulling : f.doubleSided) && !opts.faceOrientation;
    if (rec.facing <= 1e-9) n = Vec3{{-n[0], -n[1], -n[2]}};
    const bool lit = opts.shading && !(mt && mt->unlit);
    const bool smooth = lit && f.smooth && !opts.faceOrientation;
    const double dim = (inside ? 0.75 : 1) * (opts.darken.count(rec.fi) ? 0.72 : 1);
    int level = 16;
    if (lit) {
      const double l = dot(n, kLight);
      level = int(std::floor(16 * (0.62 + 0.38 * std::max(0.0, l)) + 0.5));
      if (level > 16) level = 16;
      if (opts.celBands) level = celLevel(level, opts.celBands);
    }
    if (inside) level = int(std::floor(level * 0.75 + 0.5));
    if (opts.darken.count(rec.fi)) level = int(std::floor(level * 0.72 + 0.5));
    b.faceLevel[rec.fi + 1] = level;
    light.assign(f.v.size(), double(level));
    if (smooth)
      for (std::size_t k = 0; k < f.v.size(); ++k) {
        Vec3 c = cn[size_t(rec.fi)][k];
        if (rec.facing <= 1e-9) c = Vec3{{-c[0], -c[1], -c[2]}};
        light[k] = std::min(16.0, 16 * (0.62 + 0.38 * std::max(0.0, dot(c, kLight)))) * dim;
      }
    // the scene's lights: the normal of each corner (Shade Smooth) or of the face
    const LightRig* rig = lit && !opts.faceOrientation ? opts.lights : nullptr;
    nrm.clear();
    if (rig)
      for (std::size_t k = 0; k < f.v.size(); ++k) {
        Vec3 c = smooth ? cn[size_t(rec.fi)][k] : n;
        if (smooth && rec.facing <= 1e-9) c = Vec3{{-c[0], -c[1], -c[2]}};
        nrm.push_back(c);
      }
    UVBox ub;
    if (!facePoints(cam, m, f, P, pts, ub, light, nrm)) continue;
    // camera effects: the vertices on a pixel grid (they jump), the texture less or not perspective-correct
    if (opts.snap > 0 || opts.affine > 0)
      for (Pt& p : pts) {
        if (opts.snap > 0) {
          p.x = std::round(p.x / opts.snap) * opts.snap;
          p.y = std::round(p.y / opts.snap) * opts.snap;
        }
        p.q += (1 - p.q) * opts.affine;
      }
    auto fc = opts.faceColor.find(rec.fi);
    // a material: its texture (or its color alone), tint, alpha and emission
    const Texture* mtex = nullptr;
    uint32_t mcolor = 0;
    Look look;
    look.threePoint = opts.threePoint;
    look.texBits = opts.texBits;
    look.smooth = smooth;
    look.bands = opts.celBands;
    look.rig = rig;
    look.dim = dim;
    if (mt) {
      auto byte = [](double x) { return uint32_t(std::max(0.0, std::min(1.0, x)) * 255 + 0.5); };
      const uint32_t tint = byte(mt->color[0]) | (byte(mt->color[1]) << 8) | (byte(mt->color[2]) << 16) |
                            (byte(mt->color[3]) << 24);
      const size_t mi = size_t(f.mat - 1);
      if (mi < opts.matTex.size() && opts.matTex[mi].data && opts.matTex[mi].w > 0 && opts.matTex[mi].h > 0)
        mtex = &opts.matTex[mi];
      look.material = true;
      look.tint = tint;
      mcolor = tint | 0xff000000u;
      look.cutoff = mt->alphaMode == kAlphaOpaque ? 0
                  : mt->alphaMode == kAlphaClip ? std::max(1, int(byte(mt->alphaCutoff)))
                                                : 1;
      look.blend = mt->alphaMode == kAlphaBlend;
      if (look.blend) mcolor = tint;   // its color's alpha mixes too
      const double es = std::max(0.0, mt->emissionStrength);
      look.er = int(byte(mt->emission[0] * es));
      look.eg = int(byte(mt->emission[1] * es));
      look.eb = int(byte(mt->emission[2] * es));
      // without a texture an Alpha Clip / Blend color under the cut is not drawn
      if (!mtex && look.cutoff > 0 && int(tint >> 24) < look.cutoff) continue;
    }
    Look plain;
    plain.threePoint = opts.threePoint;
    plain.texBits = opts.texBits;
    plain.smooth = smooth;
    plain.bands = opts.celBands;
    plain.rig = rig;
    plain.dim = dim;
    // a concave face (not cut by the near plane): its own triangles
    std::vector<std::array<int, 3>> tris;
    if (pts.size() == f.v.size() && pts.size() > 3) tris = triangulate(m, f);
    else
      for (int k = 1; k + 1 < int(pts.size()); ++k) tris.push_back({{0, k, k + 1}});
    for (const auto& t : tris) {
      const Pt &p0 = pts[size_t(t[0])], &p1 = pts[size_t(t[1])], &p2 = pts[size_t(t[2])];
      if (opts.faceOrientation)
        rasterTri(b, p0, p1, p2, rec.fi + 1, nullptr, level, rec.facing > 1e-9 ? 0xffe87040u : 0xff4040dcu,
                  opts.holes, ub);
      else if (fc != opts.faceColor.end())
        rasterTri(b, p0, p1, p2, rec.fi + 1, nullptr, level, fc->second, opts.holes, ub, plain);
      else if (mt)
        rasterTri(b, p0, p1, p2, rec.fi + 1, mtex, level, mcolor, opts.holes, ub, look);
      else
        rasterTri(b, p0, p1, p2, rec.fi + 1, tex, level, opts.solid, opts.holes, ub, plain);
    }
  }
}

void darkenEdges(RenderBuffer& b, int k)
{
  const int W = b.w, H = b.h;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const std::size_t i = std::size_t(y) * W + x;
      const int f = b.fid[i];
      if (f <= 0) continue;
      const bool edge = (x + 1 < W && b.fid[i + 1] != f) || (y + 1 < H && b.fid[i + W] != f) ||
                        (x > 0 && b.fid[i - 1] == 0) || (y > 0 && b.fid[i - W] == 0);
      const uint32_t c = b.col[i];
      if (edge && c != 0)
        b.col[i] = (((c & 255) * k) >> 8) | (((((c >> 8) & 255) * k) >> 8) << 8) |
                   (((((c >> 16) & 255) * k) >> 8) << 16) | (c & 0xff000000u);
    }
}

std::vector<uint32_t> checkerTexture(int w, int h)
{
  std::vector<uint32_t> data(std::size_t(w) * h);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      data[std::size_t(y) * w + x] = (((x >> 3) + (y >> 3)) % 2 == 0) ? 0xffc8c8c8u : 0xff8a8a8au;
  return data;
}

} // namespace model3d
