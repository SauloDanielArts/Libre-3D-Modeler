// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/orientation.h"

#include <cmath>
#include <vector>

namespace model3d {

const Axes kGlobalAxes = {{{{1, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}}};

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Info { const char* id; const char* name; const char* tip; };
const Info kInfo[kOrientationCount] = {
  {"global", "Global", "the axes of the world"},
  {"local", "Local", "the axes of the active object, bone or camera"},
  {"normal", "Normal", "Edit Mode: Z along the normal of the selection (else as Local)"},
  {"gimbal", "Gimbal", "the axes of the rotation channels (Euler X, Y, Z)"},
  {"view", "View", "X right, Y up and Z toward you, as the view"},
  {"cursor", "Cursor", "the axes of the 3D cursor (its rotation)"},
  {"parent", "Parent", "the axes of the parent of the active object or bone"},
};

std::optional<Vec3> unit(const Vec3& a)
{
  const double l = std::sqrt(dot(a, a));
  if (l < 1e-9) return std::nullopt;
  return Vec3{{a[0] / l, a[1] / l, a[2] / l}};
}

Vec3 minus(const Vec3& a, const Vec3& b, double k)
{
  return {{a[0] - b[0] * k, a[1] - b[1] * k, a[2] - b[2] * k}};
}

// rotation of the vector p around the unit axis ax
Vec3 rotV(const Vec3& ax, double ang, const Vec3& p)
{
  const double x = ax[0], y = ax[1], z = ax[2];
  const double c = std::cos(ang), s = std::sin(ang), t = 1 - c;
  return {{(t * x * x + c) * p[0] + (t * x * y - s * z) * p[1] + (t * x * z + s * y) * p[2],
           (t * x * y + s * z) * p[0] + (t * y * y + c) * p[1] + (t * y * z - s * x) * p[2],
           (t * x * z - s * y) * p[0] + (t * y * z + s * x) * p[1] + (t * z * z + c) * p[2]}};
}

} // namespace

const char* orientationName(Orientation o) { return kInfo[int(o)].name; }
const char* orientationTip(Orientation o) { return kInfo[int(o)].tip; }
const char* orientationId(Orientation o) { return kInfo[int(o)].id; }

std::optional<Orientation> orientationFromId(const std::string& id)
{
  for (int i = 0; i < kOrientationCount; ++i)
    if (id == kInfo[i].id) return Orientation(i);
  return std::nullopt;
}

// The model basis swaps y and z, so a right-handed frame has X = cross(Z, Y) here.
std::optional<Axes> frameZ(const Vec3& n, const std::optional<Vec3>& hint)
{
  const auto Z = unit(n);
  if (!Z) return std::nullopt;
  std::optional<Vec3> Y;
  if (hint) Y = unit(minus(*hint, *Z, dot(*hint, *Z)));
  if (!Y) {
    const Vec3 up{{0, 1, 0}};
    Y = unit(minus(up, *Z, dot(up, *Z)));
    if (!Y || std::abs(dot(up, *Z)) > 0.999) {
      const Vec3 fw{{0, 0, 1}};
      Y = unit(minus(fw, *Z, dot(fw, *Z)));
    }
  }
  if (!Y) return std::nullopt;
  return Axes{cross(*Z, *Y), *Y, *Z};
}

std::optional<Axes> frameY(const Vec3& dir)
{
  const auto Y = unit(dir);
  if (!Y) return std::nullopt;
  const Vec3 up{{0, 1, 0}};
  std::optional<Vec3> Z;
  if (std::abs(dot(up, *Y)) < 0.999) Z = unit(minus(up, *Y, dot(up, *Y)));
  if (!Z) {
    const Vec3 bk{{0, 0, -1}};
    Z = unit(minus(bk, *Y, dot(bk, *Y)));
  }
  if (!Z) return std::nullopt;
  return Axes{cross(*Z, *Y), *Y, *Z};
}

std::optional<Axes> cleanAxes(const Axes& ax)
{
  const auto X = unit(ax[0]);
  if (!X) return std::nullopt;
  const auto Y = unit(minus(ax[1], *X, dot(ax[1], *X)));
  if (!Y) return std::nullopt;
  Vec3 Z = cross(*Y, *X);
  if (dot(Z, ax[2]) < 0) Z = {{-Z[0], -Z[1], -Z[2]}};
  return Axes{*X, *Y, Z};
}

Axes cursorAxes(const Vec3& r)
{
  if (r[0] == 0 && r[1] == 0 && r[2] == 0) return kGlobalAxes;
  const double RAD = kPi / 180;
  Axes ax;
  for (int j = 0; j < 3; ++j) {
    Vec3 p = rotV(kGlobalAxes[0], r[0] * RAD, kGlobalAxes[j]);
    p = rotV(kGlobalAxes[1], r[1] * RAD, p);
    ax[j] = rotV(kGlobalAxes[2], r[2] * RAD, p);
  }
  return ax;
}

std::optional<Axes> meshNormalAxes(const Mesh& m, const std::set<int>& vs)
{
  if (vs.empty()) return std::nullopt;
  Vec3 n{{0, 0, 0}};
  bool any = false;
  for (int pass = 1; pass <= 2 && !any; ++pass)
    for (const Face& f : m.faces) {
      bool all = true, some = false;
      for (int vi : f.v) {
        if (vs.count(vi)) some = true;
        else all = false;
      }
      if ((pass == 1 && all) || (pass == 2 && some)) {
        const Vec3 fn = faceNormal(m, f);
        for (int i = 0; i < 3; ++i) n[i] += fn[i];
        any = true;
      }
    }
  std::optional<Vec3> hint;
  if (vs.size() == 2) {
    const Vec3& a = m.verts[*vs.begin()].p;
    const Vec3& b = m.verts[*vs.rbegin()].p;
    hint = Vec3{{b[0] - a[0], b[1] - a[1], b[2] - a[2]}};
  }
  if (!any || !unit(n)) return hint ? frameY(*hint) : std::nullopt;
  return frameZ(n, hint);
}

} // namespace model3d
