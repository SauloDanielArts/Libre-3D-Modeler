// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/csg.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace model3d {

namespace {

const double kEps = 1e-5;
enum { kCoplanar = 0, kFront = 1, kBack = 2, kSpanning = 3 };

struct Plane {
  Vec3 n{{0, 0, 0}};
  double w = 0;
};

struct Poly {
  std::vector<CsgVert> v;
  Plane plane;
  int tag = 0;
};

bool planeOf(const std::vector<CsgVert>& v, Plane& pl)
{
  // Newell's normal: right for any flat polygon, even with collinear corners
  Vec3 n{{0, 0, 0}};
  for (std::size_t i = 0; i < v.size(); ++i) {
    const Vec3& a = v[i].p;
    const Vec3& b = v[(i + 1) % v.size()].p;
    n[0] += (a[1] - b[1]) * (a[2] + b[2]);
    n[1] += (a[2] - b[2]) * (a[0] + b[0]);
    n[2] += (a[0] - b[0]) * (a[1] + b[1]);
  }
  n = normalize(n);
  if (n[0] == 0 && n[1] == 0 && n[2] == 0) return false;
  pl.n = n;
  pl.w = dot(n, v[0].p);
  return true;
}

CsgVert lerp(const CsgVert& a, const CsgVert& b, double t)
{
  CsgVert r;
  for (int k = 0; k < 3; ++k) r.p[k] = a.p[k] + (b.p[k] - a.p[k]) * t;
  r.uv.u = a.uv.u + (b.uv.u - a.uv.u) * t;
  r.uv.v = a.uv.v + (b.uv.v - a.uv.v) * t;
  for (const auto& kv : a.w) r.w[kv.first] += kv.second * (1 - t);
  for (const auto& kv : b.w) r.w[kv.first] += kv.second * t;
  return r;
}

void flip(Poly& p)
{
  std::reverse(p.v.begin(), p.v.end());
  for (double& x : p.plane.n) x = -x;
  p.plane.w = -p.plane.w;
}

// puts p (or its parts) in the lists of the side of the plane it is on
void split(const Plane& pl, const Poly& p, std::vector<Poly>& cofront, std::vector<Poly>& coback,
           std::vector<Poly>& front, std::vector<Poly>& back)
{
  int type = 0;
  std::vector<int> types(p.v.size());
  for (std::size_t i = 0; i < p.v.size(); ++i) {
    const double t = dot(pl.n, p.v[i].p) - pl.w;
    types[i] = t < -kEps ? kBack : t > kEps ? kFront : kCoplanar;
    type |= types[i];
  }
  switch (type) {
    case kCoplanar: (dot(pl.n, p.plane.n) > 0 ? cofront : coback).push_back(p); break;
    case kFront: front.push_back(p); break;
    case kBack: back.push_back(p); break;
    default: {
      std::vector<CsgVert> f, b;
      const std::size_t n = p.v.size();
      for (std::size_t i = 0; i < n; ++i) {
        const std::size_t j = (i + 1) % n;
        const int ti = types[i], tj = types[j];
        const CsgVert &vi = p.v[i], &vj = p.v[j];
        if (ti != kBack) f.push_back(vi);
        if (ti != kFront) b.push_back(vi);
        if ((ti | tj) == kSpanning) {
          const Vec3 d{{vj.p[0] - vi.p[0], vj.p[1] - vi.p[1], vj.p[2] - vi.p[2]}};
          const double t = (pl.w - dot(pl.n, vi.p)) / dot(pl.n, d);
          const CsgVert v = lerp(vi, vj, t);
          f.push_back(v);
          b.push_back(v);
        }
      }
      if (f.size() >= 3) front.push_back(Poly{std::move(f), p.plane, p.tag});
      if (b.size() >= 3) back.push_back(Poly{std::move(b), p.plane, p.tag});
    }
  }
}

struct Node {
  bool hasPlane = false;
  Plane plane;
  std::unique_ptr<Node> front, back;
  std::vector<Poly> polys;

  void invert()
  {
    for (Poly& p : polys) flip(p);
    for (double& x : plane.n) x = -x;
    plane.w = -plane.w;
    if (front) front->invert();
    if (back) back->invert();
    std::swap(front, back);
  }

  // the parts of ps outside the solid of this tree
  std::vector<Poly> clip(const std::vector<Poly>& ps) const
  {
    if (!hasPlane) return ps;
    std::vector<Poly> f, b;
    for (const Poly& p : ps) split(plane, p, f, b, f, b);
    if (front) f = front->clip(f);
    if (back) b = back->clip(b);
    else b.clear();
    f.insert(f.end(), b.begin(), b.end());
    return f;
  }

  void clipTo(const Node& bsp)
  {
    polys = bsp.clip(polys);
    if (front) front->clipTo(bsp);
    if (back) back->clipTo(bsp);
  }

  void all(std::vector<Poly>& out) const
  {
    out.insert(out.end(), polys.begin(), polys.end());
    if (front) front->all(out);
    if (back) back->all(out);
  }

  void build(const std::vector<Poly>& ps)
  {
    if (ps.empty()) return;
    if (!hasPlane) {
      plane = ps[0].plane;
      hasPlane = true;
    }
    std::vector<Poly> f, b;
    for (const Poly& p : ps) split(plane, p, polys, polys, f, b);
    if (!f.empty()) {
      if (!front) front = std::make_unique<Node>();
      front->build(f);
    }
    if (!b.empty()) {
      if (!back) back = std::make_unique<Node>();
      back->build(b);
    }
  }
};

std::vector<Poly> polysOf(const std::vector<CsgPoly>& in)
{
  std::vector<Poly> out;
  for (const CsgPoly& c : in) {
    Poly p;
    p.v = c.v;
    p.tag = c.tag;
    if (p.v.size() >= 3 && planeOf(p.v, p.plane)) out.push_back(std::move(p));
  }
  return out;
}

} // anonymous namespace

std::vector<CsgPoly> csg(const std::vector<CsgPoly>& pa, const std::vector<CsgPoly>& pb, int op)
{
  Node a, b;
  a.build(polysOf(pa));
  b.build(polysOf(pb));
  if (op == kBoolUnion) {
    a.clipTo(b);
    b.clipTo(a);
    b.invert();
    b.clipTo(a);
    b.invert();
    std::vector<Poly> bp;
    b.all(bp);
    a.build(bp);
  }
  else if (op == kBoolIntersect) {
    a.invert();
    b.clipTo(a);
    b.invert();
    a.clipTo(b);
    b.clipTo(a);
    std::vector<Poly> bp;
    b.all(bp);
    a.build(bp);
    a.invert();
  }
  else {
    a.invert();
    a.clipTo(b);
    b.clipTo(a);
    b.invert();
    b.clipTo(a);
    b.invert();
    std::vector<Poly> bp;
    b.all(bp);
    a.build(bp);
    a.invert();
  }
  std::vector<Poly> res;
  a.all(res);
  std::vector<CsgPoly> out;
  out.reserve(res.size());
  for (Poly& p : res) out.push_back(CsgPoly{std::move(p.v), p.tag});
  return out;
}

} // namespace model3d
