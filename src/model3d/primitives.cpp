// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/primitives.h"

#include <algorithm>
#include <cmath>

namespace model3d {

namespace {

const double kPi = 3.14159265358979323846;

const char* kNames[] = { "Cube", "Plane", "Wall", "Pyramid", "Cylinder", "Cone", "Prism", "Sphere" };

int addVert(Mesh& m, const Vec3& at, double x, double y, double z)
{
  Vertex v;
  v.p = Vec3{{at[0] + x, at[1] + y, at[2] + z}};
  m.verts.push_back(v);
  return int(m.verts.size()) - 1;
}

void addPoly(Mesh& m, std::vector<int> idx, bool doubleSided = false)
{
  Face f;
  f.uv.assign(idx.size(), UV());
  f.v = std::move(idx);
  f.doubleSided = doubleSided;
  m.faces.push_back(std::move(f));
}

} // anonymous namespace

bool primitiveFromName(const std::string& name, Primitive& out)
{
  for (int i = 0; i < 8; ++i)
    if (name == kNames[i]) { out = Primitive(i); return true; }
  return false;
}

const char* primitiveName(Primitive kind)
{
  return kNames[int(kind)];
}

std::vector<int> addPrimitive(Mesh& m, Primitive kind, double size, int sides, const Vec3& at)
{
  PrimitiveParams params;
  params.size = size;
  params.sides = sides;
  if (kind == Primitive::Prism) params.sides = 3;   // the classic call: a triangular prism
  return addPrimitiveP(m, kind, params, at);
}

std::vector<int> addPrimitiveP(Mesh& m, Primitive kind, const PrimitiveParams& params, const Vec3& at)
{
  const double size = params.size;
  const double h = size / 2;
  int sides = params.sides;
  const std::size_t first = m.faces.size();
  auto V = [&](double x, double y, double z) { return addVert(m, at, x, y, z); };
  sides = std::max(3, sides);

  switch (kind) {
    case Primitive::Cube: {
      int a = V(-h, -h, h), b = V(h, -h, h), c = V(h, h, h), d = V(-h, h, h);
      int e = V(-h, -h, -h), f = V(h, -h, -h), g = V(h, h, -h), i = V(-h, h, -h);
      addPoly(m, {a, b, c, d});
      addPoly(m, {f, e, i, g});
      addPoly(m, {b, f, g, c});
      addPoly(m, {e, a, d, i});
      addPoly(m, {d, c, g, i});
      addPoly(m, {e, f, b, a});
      break;
    }
    case Primitive::Plane: {
      int a = V(-h, 0, h), b = V(h, 0, h), c = V(h, 0, -h), d = V(-h, 0, -h);
      addPoly(m, {a, b, c, d}, true);
      break;
    }
    case Primitive::Wall: {
      int a = V(-h, -h, 0), b = V(h, -h, 0), c = V(h, h, 0), d = V(-h, h, 0);
      addPoly(m, {a, b, c, d}, true);
      break;
    }
    case Primitive::Pyramid: {
      int a = V(-h, -h, h), b = V(h, -h, h), c = V(h, -h, -h), d = V(-h, -h, -h);
      int t = V(0, h, 0);
      addPoly(m, {a, b, t});
      addPoly(m, {b, c, t});
      addPoly(m, {c, d, t});
      addPoly(m, {d, a, t});
      addPoly(m, {d, c, b, a});
      break;
    }
    case Primitive::Cylinder:
    case Primitive::Cone:
    case Primitive::Prism: {
      const bool cone = kind == Primitive::Cone;
      const double hd = (params.depth >= 0 ? params.depth : size) / 2;
      const double topR = cone ? (params.radius2 >= 0 ? params.radius2 : 0) : h;
      std::vector<int> bot, top;
      for (int i = 0; i < sides; ++i) {
        const double ang = (i + 0.5) / sides * kPi * 2;
        const double sn = std::sin(ang), cs = std::cos(ang);
        bot.push_back(V(clean(sn * h), -hd, clean(cs * h)));
        if (!cone || topR > 0) top.push_back(V(clean(sn * topR), hd, clean(cs * topR)));
      }
      const int apex = cone && topR <= 0 ? V(0, hd, 0) : -1;
      for (int i = 0; i < sides; ++i) {
        const int j = (i + 1) % sides;
        if (apex >= 0) addPoly(m, {bot[i], bot[j], apex});
        else addPoly(m, {bot[i], bot[j], top[j], top[i]});
      }
      std::vector<int> capB(bot.rbegin(), bot.rend());
      addPoly(m, capB);
      if (apex < 0) addPoly(m, top);
      break;
    }
    case Primitive::Sphere: {
      const int rings = params.rings > 0 ? std::max(3, params.rings) : std::max(3, sides / 2 + 1);
      std::vector<std::vector<int>> rows;
      for (int r = 1; r <= rings - 1; ++r) {
        const double phi = double(r) / rings * kPi;
        const double y = clean(std::cos(phi) * h), rr = std::sin(phi) * h;
        std::vector<int> row;
        for (int i = 0; i < sides; ++i) {
          const double ang = double(i) / sides * kPi * 2;
          row.push_back(V(clean(std::sin(ang) * rr), y, clean(std::cos(ang) * rr)));
        }
        rows.push_back(std::move(row));
      }
      const int topV = V(0, h, 0), botV = V(0, -h, 0);
      const std::size_t nr = rows.size();
      for (int i = 0; i < sides; ++i) {
        const int j = (i + 1) % sides;
        addPoly(m, {rows[0][i], rows[0][j], topV});
        for (std::size_t r = 0; r + 1 < nr; ++r)
          addPoly(m, {rows[r + 1][i], rows[r + 1][j], rows[r][j], rows[r][i]});
        addPoly(m, {rows[nr - 1][j], rows[nr - 1][i], botV});
      }
      break;
    }
  }

  std::vector<int> out;
  for (std::size_t i = first; i < m.faces.size(); ++i) out.push_back(int(i));
  return out;
}

} // namespace model3d
