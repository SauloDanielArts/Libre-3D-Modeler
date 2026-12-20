// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/light.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;
const float kFar = std::numeric_limits<float>::infinity();

double wrapAngle(double a)
{
  return a - 2 * kPi * std::floor((a + kPi) / (2 * kPi));
}

Vec3 forwardOf(double yaw, double pitch)
{
  const double cp = std::cos(pitch);
  return {{cp * std::sin(yaw), std::sin(pitch), cp * std::cos(yaw)}};
}

// a right and an up for a map that looks along F
void basisOf(const Vec3& F, Vec3& R, Vec3& U)
{
  const Vec3 up = std::abs(F[1]) > 0.99 ? Vec3{{1, 0, 0}} : Vec3{{0, 1, 0}};
  R = normalize(cross(up, F));
  U = cross(F, R);
}

double channel(uint32_t c, int s)
{
  return ((c >> s) & 255) / 255.0;
}

// a point in the map's space: x, y in pixels, z along F
struct MapPt {
  double x, y, z;
};

MapPt toMap(const ShadowMap& sm, const Vec3& p)
{
  const Vec3 d{{p[0] - sm.pos[0], p[1] - sm.pos[1], p[2] - sm.pos[2]}};
  const double x = dot(d, sm.R), y = dot(d, sm.U), z = dot(d, sm.F);
  if (sm.ortho) return {sm.c + x * sm.k, sm.c - y * sm.k, z};
  const double q = z > 1e-9 ? 1 / z : 0;
  return {sm.c + x * q * sm.k, sm.c - y * q * sm.k, z};
}

// fills one triangle of depths (perspective: 1/z is linear on the image)
void rasterDepth(ShadowMap& sm, const MapPt& a, const MapPt& b, const MapPt& c)
{
  const double area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
  if (std::abs(area) < 1e-12) return;
  const int n = sm.n;
  const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
  const int x1 = std::min(n - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
  const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
  const int y1 = std::min(n - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
  const double za = sm.ortho ? a.z : 1 / a.z, zb = sm.ortho ? b.z : 1 / b.z, zc = sm.ortho ? c.z : 1 / c.z;
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) {
      const double px = x + 0.5, py = y + 0.5;
      const double w0 = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area;
      const double w1 = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area;
      const double w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      const double v = w0 * za + w1 * zb + w2 * zc;
      const float z = float(sm.ortho ? v : 1 / v);
      float& d = sm.depth[size_t(y) * n + x];
      if (z < d) d = z;
    }
}

// the triangles of the faces drawn into the map; perspective cuts them at a near plane
void fillMap(ShadowMap& sm, const Mesh& m, const std::set<int>& hidden)
{
  sm.depth.assign(size_t(sm.n) * sm.n, kFar);
  const double nearZ = 0.01;
  std::vector<Vec3> poly, cut;
  for (const Face& f : m.faces) {
    if (f.v.size() < 3 || hidden.count(f.obj)) continue;
    poly.clear();
    for (int vi : f.v) {
      const Vec3& p = m.verts[size_t(vi)].p;
      const Vec3 d{{p[0] - sm.pos[0], p[1] - sm.pos[1], p[2] - sm.pos[2]}};
      poly.push_back({{dot(d, sm.R), dot(d, sm.U), dot(d, sm.F)}});
    }
    if (!sm.ortho) {
      cut.clear();
      for (size_t k = 0; k < poly.size(); ++k) {
        const Vec3& a = poly[k];
        const Vec3& b = poly[(k + 1) % poly.size()];
        if (a[2] >= nearZ) cut.push_back(a);
        if ((a[2] >= nearZ) != (b[2] >= nearZ)) {
          const double t = (nearZ - a[2]) / (b[2] - a[2]);
          cut.push_back({{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, nearZ}});
        }
      }
      poly.swap(cut);
      if (poly.size() < 3) continue;
    }
    std::vector<MapPt> pts;
    for (const Vec3& v : poly) {
      if (sm.ortho) pts.push_back({sm.c + v[0] * sm.k, sm.c - v[1] * sm.k, v[2]});
      else pts.push_back({sm.c + v[0] / v[2] * sm.k, sm.c - v[1] / v[2] * sm.k, v[2]});
    }
    for (size_t k = 1; k + 1 < pts.size(); ++k) rasterDepth(sm, pts[0], pts[k], pts[k + 1]);
  }
}

// true when something nearer to the light covers p (moved a map pixel along its normal n,
// so that a surface does not shade itself)
bool inShadow(const ShadowMap& sm, const Vec3& p0, const Vec3& n)
{
  const MapPt q0 = toMap(sm, p0);
  if (!sm.ortho && q0.z <= 1e-6) return false;
  const double t0 = sm.ortho ? 1 / sm.k : q0.z / sm.k;
  const Vec3 p{{p0[0] + n[0] * t0, p0[1] + n[1] * t0, p0[2] + n[2] * t0}};
  const MapPt q = toMap(sm, p);
  if (!sm.ortho && q.z <= 1e-6) return false;
  const int x = int(std::floor(q.x)), y = int(std::floor(q.y));
  if (x < 0 || y < 0 || x >= sm.n || y >= sm.n) return false;
  // the size of a map pixel there: the depth may be that much off
  const double texel = sm.ortho ? 1 / sm.k : q.z / sm.k;
  return sm.depth[size_t(y) * sm.n + x] < q.z - 1.5 * texel;
}

double smoothStep(double a, double b, double x)
{
  if (b <= a) return x >= b ? 1 : 0;
  const double t = std::max(0.0, std::min(1.0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

} // anonymous namespace

Vec3 lightDirection(const Light& l)
{
  const Vec3 F = forwardOf(l.yaw, l.pitch);
  return {{-F[0], -F[1], -F[2]}};
}

void pointLight(Light& l, const Vec3& d)
{
  const Vec3 F = normalize(Vec3{{-d[0], -d[1], -d[2]}});
  l.pitch = std::asin(std::max(-1.0, std::min(1.0, F[1])));
  if (std::cos(l.pitch) > 1e-6) l.yaw = std::atan2(F[0], F[2]);
}

std::string uniqueLightName(const Mesh& m, const std::string& base)
{
  auto used = [&](const std::string& n) {
    for (const Light& l : m.lights)
      if (l.name == n) return true;
    return false;
  };
  if (!used(base)) return base;
  for (int i = 1;; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", i);
    if (!used(base + buf)) return base + buf;
  }
}

const char* lightTypeName(int type)
{
  return type == kLightSun ? "Sun" : type == kLightSpot ? "Spot" : "Point";
}

// ===== keyframes =====

LightKey lightState(const Light& l)
{
  LightKey k;
  k.pos = l.pos;
  k.yaw = l.yaw;
  k.pitch = l.pitch;
  k.color = l.color;
  k.power = l.power;
  k.spotSize = l.spotSize;
  k.spotBlend = l.spotBlend;
  k.shadow = l.shadow;
  return k;
}

void setLightState(Light& l, const LightKey& k)
{
  l.pos = k.pos;
  l.yaw = k.yaw;
  l.pitch = k.pitch;
  l.color = k.color;
  l.power = k.power;
  l.spotSize = k.spotSize;
  l.spotBlend = k.spotBlend;
  l.shadow = k.shadow;
}

bool evalLightKeys(const Light& l, double f, LightKey& out)
{
  const std::vector<LightKey>& ks = l.keys;
  if (ks.empty()) return false;
  if (f <= ks.front().frame) {
    out = ks.front();
    return true;
  }
  if (f >= ks.back().frame) {
    out = ks.back();
    return true;
  }
  size_t j = 0;
  while (j + 2 < ks.size() && ks[j + 1].frame < f) ++j;
  const LightKey& a = ks[j];
  const LightKey& b = ks[j + 1];
  double t = (f - a.frame) / std::max(1, b.frame - a.frame);
  t = t * t * (3 - 2 * t);   // eased in and out, like the cameras
  auto L = [t](double x, double y) { return x + (y - x) * t; };
  out.frame = int(f);
  for (int i = 0; i < 3; ++i) out.pos[size_t(i)] = L(a.pos[size_t(i)], b.pos[size_t(i)]);
  out.yaw = a.yaw + wrapAngle(b.yaw - a.yaw) * t;
  out.pitch = L(a.pitch, b.pitch);
  out.color = 0xff000000u;
  for (int s = 0; s < 24; s += 8)
    out.color |= uint32_t(std::lround(L(double((a.color >> s) & 255), double((b.color >> s) & 255)))) << s;
  out.power = L(a.power, b.power);
  out.spotSize = L(a.spotSize, b.spotSize);
  out.spotBlend = L(a.spotBlend, b.spotBlend);
  out.shadow = a.shadow;
  return true;
}

bool evalWorldKeys(const World& w, double f, WorldKey& out)
{
  const std::vector<WorldKey>& ks = w.keys;
  if (ks.empty()) return false;
  if (f <= ks.front().frame) {
    out = ks.front();
    return true;
  }
  if (f >= ks.back().frame) {
    out = ks.back();
    return true;
  }
  size_t j = 0;
  while (j + 2 < ks.size() && ks[j + 1].frame < f) ++j;
  const WorldKey& a = ks[j];
  const WorldKey& b = ks[j + 1];
  double t = (f - a.frame) / std::max(1, b.frame - a.frame);
  t = t * t * (3 - 2 * t);
  out.frame = int(f);
  out.ambient = 0xff000000u;
  for (int s = 0; s < 24; s += 8)
    out.ambient |= uint32_t(std::lround(double((a.ambient >> s) & 255) +
                                        (double((b.ambient >> s) & 255) - double((a.ambient >> s) & 255)) * t))
                   << s;
  out.strength = a.strength + (b.strength - a.strength) * t;
  return true;
}

void putWorldKey(World& w, int f)
{
  deleteWorldKey(w, f);
  WorldKey k;
  k.frame = f;
  k.ambient = w.ambient;
  k.strength = w.strength;
  w.keys.push_back(k);
  std::sort(w.keys.begin(), w.keys.end(), [](const WorldKey& a, const WorldKey& b) { return a.frame < b.frame; });
}

bool deleteWorldKey(World& w, int f)
{
  const size_t n = w.keys.size();
  w.keys.erase(std::remove_if(w.keys.begin(), w.keys.end(), [f](const WorldKey& k) { return k.frame == f; }),
               w.keys.end());
  return w.keys.size() != n;
}

World worldAt(const Mesh& m, double f)
{
  World w = m.world;
  WorldKey k;
  if (evalWorldKeys(w, f, k)) {
    w.ambient = k.ambient;
    w.strength = k.strength;
  }
  return w;
}

void putLightKey(Light& l, int f)
{
  deleteLightKey(l, f);
  LightKey k = lightState(l);
  k.frame = f;
  l.keys.push_back(k);
  std::sort(l.keys.begin(), l.keys.end(), [](const LightKey& a, const LightKey& b) { return a.frame < b.frame; });
}

bool deleteLightKey(Light& l, int f)
{
  const size_t n = l.keys.size();
  l.keys.erase(std::remove_if(l.keys.begin(), l.keys.end(), [f](const LightKey& k) { return k.frame == f; }),
               l.keys.end());
  return l.keys.size() != n;
}

bool syncLights(Mesh& m, int f)
{
  bool any = false;
  for (Light& l : m.lights) {
    LightKey k;
    if (!evalLightKeys(l, f, k)) continue;
    const LightKey before = lightState(l);
    setLightState(l, k);
    const LightKey& a = before;
    if (a.color != k.color || a.shadow != k.shadow || std::abs(a.yaw - k.yaw) + std::abs(a.pitch - k.pitch) + std::abs(a.power - k.power) +
                                  std::abs(a.spotSize - k.spotSize) + std::abs(a.spotBlend - k.spotBlend) +
                                  std::abs(a.pos[0] - k.pos[0]) + std::abs(a.pos[1] - k.pos[1]) +
                                  std::abs(a.pos[2] - k.pos[2]) >
                              1e-12)
      any = true;
  }
  WorldKey w;
  if (evalWorldKeys(m.world, f, w) && (w.ambient != m.world.ambient || w.strength != m.world.strength)) {
    m.world.ambient = w.ambient;
    m.world.strength = w.strength;
    any = true;
  }
  return any;
}

// ===== shading =====

void LightRig::shade(const Vec3& p, const Vec3& n, double out[3]) const
{
  out[0] = ar;
  out[1] = ag;
  out[2] = ab;
  for (const RigLight& l : lights) {
    Vec3 L;
    double k = 1;
    if (l.type == kLightSun)
      L = {{-l.dir[0], -l.dir[1], -l.dir[2]}};
    else {
      const Vec3 v{{l.pos[0] - p[0], l.pos[1] - p[1], l.pos[2] - p[2]}};
      const double d2 = std::max(1e-4, dot(v, v));
      const double d = std::sqrt(d2);
      L = {{v[0] / d, v[1] / d, v[2] / d}};
      k = 1 / d2;
      if (l.type == kLightSpot) {
        k *= smoothStep(l.cosOuter, l.cosInner, -dot(L, l.dir));
        if (k <= 0) continue;
      }
    }
    const double ndl = dot(n, L);
    if (ndl <= 0) continue;
    if (!l.maps.empty()) {
      // a point light: the cube side the point is in
      const ShadowMap* sm = &l.maps[0];
      if (l.maps.size() == 6) {
        const Vec3 v{{p[0] - l.pos[0], p[1] - l.pos[1], p[2] - l.pos[2]}};
        int best = 0;
        for (int i = 1; i < 6; ++i)
          if (dot(v, l.maps[size_t(i)].F) > dot(v, l.maps[size_t(best)].F)) best = i;
        sm = &l.maps[size_t(best)];
      }
      if (inShadow(*sm, p, n)) continue;
    }
    k *= ndl;
    out[0] += l.r * k;
    out[1] += l.g * k;
    out[2] += l.b * k;
  }
}

std::vector<Light> lightsAt(const Mesh& m, double f)
{
  std::vector<Light> out = m.lights;
  for (Light& l : out) {
    LightKey k;
    if (evalLightKeys(l, f, k)) setLightState(l, k);
  }
  return out;
}

LightRig buildLightRig(const Mesh& m, const std::vector<Light>& lights, const World& world,
                       const std::set<int>& hiddenObjects, int shadowSize)
{
  LightRig rig;
  const double ws = std::max(0.0, world.strength);
  rig.ar = channel(world.ambient, 0) * ws;
  rig.ag = channel(world.ambient, 8) * ws;
  rig.ab = channel(world.ambient, 16) * ws;
  // the bounds of what casts shadows: where a sun's map must look
  Vec3 lo{{1e300, 1e300, 1e300}}, hi{{-1e300, -1e300, -1e300}};
  for (const Face& f : m.faces) {
    if (hiddenObjects.count(f.obj)) continue;
    for (int vi : f.v)
      for (int i = 0; i < 3; ++i) {
        lo[size_t(i)] = std::min(lo[size_t(i)], m.verts[size_t(vi)].p[size_t(i)]);
        hi[size_t(i)] = std::max(hi[size_t(i)], m.verts[size_t(vi)].p[size_t(i)]);
      }
  }
  const bool any = lo[0] <= hi[0];
  const Vec3 mid{{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  const double rad = any ? std::max(0.01, std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) +
                                                    (hi[2] - lo[2]) * (hi[2] - lo[2])) / 2)
                         : 1.0;
  const int size = std::max(64, std::min(4096, shadowSize));
  for (const Light& l : lights) {
    if (l.flags & kNoRender) continue;
    RigLight r;
    r.type = l.type;
    r.pos = l.pos;
    r.dir = lightDirection(l);
    // Point and Spot in watts: 1000 W at about 4.5 units is full light
    const double s = l.type == kLightSun ? std::max(0.0, l.power) : std::max(0.0, l.power) / (20 * kPi);
    r.r = channel(l.color, 0) * s;
    r.g = channel(l.color, 8) * s;
    r.b = channel(l.color, 16) * s;
    const double half = std::max(1.0, std::min(180.0, l.spotSize)) / 2 * kPi / 180;
    r.cosOuter = std::cos(half);
    r.cosInner = std::cos(half * (1 - std::max(0.0, std::min(1.0, l.spotBlend))));
    if (l.shadow && any) {
      if (l.type == kLightSun) {
        ShadowMap sm;
        sm.ortho = true;
        sm.n = size;
        sm.F = r.dir;
        basisOf(sm.F, sm.R, sm.U);
        sm.pos = {{mid[0] - sm.F[0] * (rad + 1), mid[1] - sm.F[1] * (rad + 1), mid[2] - sm.F[2] * (rad + 1)}};
        // the map's center on the middle of the scene
        sm.c = size / 2.0;
        sm.k = size / (2.1 * rad);
        fillMap(sm, m, hiddenObjects);
        r.maps.push_back(std::move(sm));
      }
      else if (l.type == kLightSpot) {
        ShadowMap sm;
        sm.n = size;
        sm.F = r.dir;
        basisOf(sm.F, sm.R, sm.U);
        sm.pos = l.pos;
        sm.c = size / 2.0;
        sm.k = sm.c / std::tan(std::min(half, 85 * kPi / 180));
        fillMap(sm, m, hiddenObjects);
        r.maps.push_back(std::move(sm));
      }
      else {
        const Vec3 axes[6] = {{{1, 0, 0}}, {{-1, 0, 0}}, {{0, 1, 0}}, {{0, -1, 0}}, {{0, 0, 1}}, {{0, 0, -1}}};
        for (const Vec3& a : axes) {
          ShadowMap sm;
          sm.n = std::max(64, size / 2);
          sm.F = a;
          basisOf(sm.F, sm.R, sm.U);
          sm.pos = l.pos;
          sm.c = sm.n / 2.0;
          sm.k = sm.c;   // 90 degrees
          fillMap(sm, m, hiddenObjects);
          r.maps.push_back(std::move(sm));
        }
      }
    }
    rig.lights.push_back(std::move(r));
  }
  return rig;
}

} // namespace model3d
