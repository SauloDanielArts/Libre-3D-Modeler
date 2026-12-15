// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/camera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;

double wrapAngle(double a)
{
  return a - 2 * kPi * std::floor((a + kPi) / (2 * kPi));
}

Vec3 forwardOf(double yaw, double pitch)
{
  const double cp = std::cos(pitch);
  return {{cp * std::sin(yaw), std::sin(pitch), cp * std::cos(yaw)}};
}

} // namespace

void cameraBasis(const Camera& c, Vec3& P, Vec3& F, Vec3& R, Vec3& U)
{
  F = forwardOf(c.yaw, c.pitch);
  R = {{std::cos(c.yaw), 0, -std::sin(c.yaw)}};
  U = cross(F, R);
  if (c.roll != 0) {
    const double cr = std::cos(c.roll), sr = std::sin(c.roll);
    const Vec3 R2{{R[0] * cr + U[0] * sr, R[1] * cr + U[1] * sr, R[2] * cr + U[2] * sr}};
    const Vec3 U2{{U[0] * cr - R[0] * sr, U[1] * cr - R[1] * sr, U[2] * cr - R[2] * sr}};
    R = R2;
    U = U2;
  }
  P = {{c.target[0] + F[0] * c.dist, c.target[1] + F[1] * c.dist, c.target[2] + F[2] * c.dist}};
}

Vec3 cameraPosition(const Camera& c)
{
  Vec3 P, F, R, U;
  cameraBasis(c, P, F, R, U);
  return P;
}

void cameraOrient(const Vec3& F, const Vec3& R, double yawRef, double& yaw, double& pitch, double& roll)
{
  pitch = std::asin(std::max(-1.0, std::min(1.0, F[1])));
  const double cp = std::cos(pitch);
  yaw = cp > 1e-6 ? std::atan2(F[0], F[2]) : yawRef;
  const Vec3 R0{{std::cos(yaw), 0, -std::sin(yaw)}};
  const Vec3 U0 = cross(forwardOf(yaw, pitch), R0);
  roll = std::atan2(dot(R, U0), dot(R, R0));
  if (std::abs(roll) < 1e-9) roll = 0;
}

void setCameraPosition(Camera& c, const Vec3& P)
{
  const Vec3 F = forwardOf(c.yaw, c.pitch);
  c.target = {{P[0] - F[0] * c.dist, P[1] - F[1] * c.dist, P[2] - F[2] * c.dist}};
}

// ===== keyframes =====

CameraKey cameraState(const Camera& c)
{
  CameraKey k;
  k.pos = cameraPosition(c);
  k.yaw = c.yaw;
  k.pitch = c.pitch;
  k.roll = c.roll;
  k.dist = c.dist;
  k.lens = c.lens;
  k.shiftX = c.shiftX;
  k.shiftY = c.shiftY;
  k.ortho = c.ortho;
  k.clipStart = c.clipStart;
  k.clipEnd = c.clipEnd;
  return k;
}

void setCameraState(Camera& c, const CameraKey& k)
{
  c.yaw = k.yaw;
  c.pitch = k.pitch;
  c.roll = k.roll;
  c.dist = k.dist;
  c.lens = k.lens;
  c.shiftX = k.shiftX;
  c.shiftY = k.shiftY;
  c.ortho = k.ortho;
  c.clipStart = k.clipStart;
  c.clipEnd = k.clipEnd;
  setCameraPosition(c, k.pos);
}

bool evalCameraKeys(const Camera& c, double f, CameraKey& out)
{
  const std::vector<CameraKey>& ks = c.keys;
  if (ks.empty()) return false;
  if (f <= ks.front().frame) {
    out = ks.front();
    return true;
  }
  if (f >= ks.back().frame) {
    out = ks.back();
    return true;
  }
  const CameraKey* a = nullptr;
  const CameraKey* b = nullptr;
  for (size_t j = 0; j + 1 < ks.size(); ++j)
    if (ks[j].frame <= f && f <= ks[j + 1].frame) {
      a = &ks[j];
      b = &ks[j + 1];
      break;
    }
  if (!a) {
    out = ks.back();
    return true;
  }
  double t = (f - a->frame) / std::max(1, b->frame - a->frame);
  t = t * t * (3 - 2 * t);   // eased in and out
  auto L = [t](double x, double y) { return x + (y - x) * t; };
  auto LA = [t](double x, double y) { return x + wrapAngle(y - x) * t; };
  out.frame = int(f);
  out.pos = {{L(a->pos[0], b->pos[0]), L(a->pos[1], b->pos[1]), L(a->pos[2], b->pos[2])}};
  out.yaw = LA(a->yaw, b->yaw);
  out.pitch = L(a->pitch, b->pitch);
  out.roll = LA(a->roll, b->roll);
  out.dist = L(a->dist, b->dist);
  out.lens = L(a->lens, b->lens);
  out.shiftX = L(a->shiftX, b->shiftX);
  out.shiftY = L(a->shiftY, b->shiftY);
  out.ortho = t >= 1 ? b->ortho : a->ortho;   // the type steps in at its keyframe
  out.clipStart = L(a->clipStart, b->clipStart);
  out.clipEnd = L(a->clipEnd, b->clipEnd);
  return true;
}

void putCameraKey(Camera& c, int f)
{
  deleteCameraKey(c, f);
  CameraKey k = cameraState(c);
  k.frame = f;
  c.keys.push_back(k);
  std::sort(c.keys.begin(), c.keys.end(), [](const CameraKey& a, const CameraKey& b) { return a.frame < b.frame; });
}

bool deleteCameraKey(Camera& c, int f)
{
  const size_t n = c.keys.size();
  c.keys.erase(std::remove_if(c.keys.begin(), c.keys.end(), [f](const CameraKey& k) { return k.frame == f; }),
               c.keys.end());
  return c.keys.size() != n;
}

bool syncCameras(Mesh& m, int f)
{
  bool any = false;
  for (Camera& c : m.cameras) {
    CameraKey k;
    if (!evalCameraKeys(c, f, k)) continue;
    const CameraKey before = cameraState(c);
    setCameraState(c, k);
    const CameraKey after = cameraState(c);
    if (before.ortho != after.ortho ||
        std::abs(before.yaw - after.yaw) + std::abs(before.pitch - after.pitch) + std::abs(before.roll - after.roll) +
            std::abs(before.dist - after.dist) + std::abs(before.lens - after.lens) +
            std::abs(before.shiftX - after.shiftX) + std::abs(before.shiftY - after.shiftY) +
            std::abs(before.clipStart - after.clipStart) + std::abs(before.clipEnd - after.clipEnd) +
            std::abs(before.pos[0] - after.pos[0]) + std::abs(before.pos[1] - after.pos[1]) +
            std::abs(before.pos[2] - after.pos[2]) >
        1e-12)
      any = true;
  }
  return any;
}

// ===== rendering =====

ViewParams cameraView(const Camera& c)
{
  ViewParams v;
  v.persp = true;
  v.yaw = c.yaw;
  v.pitch = c.pitch;
  v.roll = c.roll;
  v.dist = c.dist;
  v.lens = c.lens;
  v.ortho = c.ortho;
  v.target = c.target;
  v.clipStart = c.clipStart;
  v.clipEnd = c.clipEnd;
  v.shiftX = c.shiftX;
  v.shiftY = c.shiftY;
  return v;
}

ViewParams cameraViewAt(const Camera& c, double f)
{
  CameraKey k;
  if (!evalCameraKeys(c, f, k)) return cameraView(c);
  Camera tmp = c;
  setCameraState(tmp, k);
  return cameraView(tmp);
}

RenderCamera cameraRender(const ViewParams& v, int w, int h)
{
  return makeCamera(v, w, h, 1);
}

std::string uniqueCameraName(const Mesh& m, const std::string& base)
{
  std::set<std::string> used;
  for (const Camera& c : m.cameras) used.insert(c.name);
  if (!used.count(base)) return base;
  for (int i = 1; i <= 999; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", i);
    if (!used.count(base + buf)) return base + buf;
  }
  return base;
}

int activeCamera(const Mesh& m)
{
  if (m.activeCam >= 1 && m.activeCam <= int(m.cameras.size())) return m.activeCam;
  return m.cameras.empty() ? 0 : 1;
}

} // namespace model3d
