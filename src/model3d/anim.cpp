// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/anim.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180;

Vec3 sub3(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }
double dot3(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 cross3(const Vec3& a, const Vec3& b)
{
  return {{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}};
}
double len3(const Vec3& a) { return std::sqrt(dot3(a, a)); }
Vec3 flat3(const Vec3& a, const Vec3& n)
{
  const double k = dot3(a, n);
  return {{a[0] - n[0] * k, a[1] - n[1] * k, a[2] - n[2] * k}};
}
Vec3 scale3(const Vec3& a, double k) { return {{a[0] * k, a[1] * k, a[2] * k}}; }
double nearAngle(double a, double ref) { return a + std::floor((ref - a) / 360 + 0.5) * 360; }

void sortKeys(std::vector<AnimKey>& keys)
{
  std::stable_sort(keys.begin(), keys.end(), [](const AnimKey& a, const AnimKey& b) { return a.f < b.f; });
}
void sortSteps(std::vector<StepKey>& keys)
{
  std::stable_sort(keys.begin(), keys.end(), [](const StepKey& a, const StepKey& b) { return a.f < b.f; });
}

// auto-clamped slope (value per frame) of channel c at key i
double slope(const std::vector<AnimKey>& keys, int i, int c)
{
  const int n = int(keys.size());
  if (i <= 0 || i >= n - 1) return 0;
  const AnimKey &k0 = keys[i - 1], &k1 = keys[i], &k2 = keys[i + 1];
  const double p0 = k0.v[c], p1 = k1.v[c], p2 = k2.v[c];
  if ((p1 - p0) * (p2 - p1) <= 0) return 0;
  return (p2 - p0) / (k2.f - k0.f);
}

void subtree(const std::vector<std::vector<int>>& ch, int b, std::vector<int>& out)
{
  out.push_back(b);
  for (int c : ch[b - 1]) subtree(ch, c, out);
}

std::vector<int> subtreeOf(const std::vector<std::vector<int>>& ch, int b)
{
  std::vector<int> out;
  subtree(ch, b, out);
  return out;
}

Vec3 boneHead(const std::vector<Bone>& bones, const std::vector<Mat34>& W, int b)
{
  return matApply(W[b - 1], bones[b - 1].head);
}
Vec3 boneTail(const std::vector<Bone>& bones, const std::vector<Mat34>& W, int b)
{
  return matApply(W[b - 1], bones[b - 1].tail);
}

bool validBone(const std::vector<Bone>& bones, int b) { return b >= 1 && b <= int(bones.size()); }

// keeps the rotation of bone c inside its limits; its subtree follows
void clampLimits(const std::vector<Bone>& bones, std::vector<Mat34>& W, int c, const std::vector<Pose9>* fk,
                 const std::vector<int>& sub)
{
  const Bone& b = bones[c - 1];
  if (!fk || c > int(fk->size())) return;
  bool any = false;
  for (const IKLimit& l : b.lim)
    if (l.lock || l.on) any = true;
  if (!any) return;
  const Pose9& v = (*fk)[c - 1];
  Pose9 nv = boneLocalValues(bones, W, c, v);
  bool changed = false;
  for (int k = 0; k < 3; ++k) {
    const IKLimit& l = b.lim[k];
    if (!(l.lock || l.on)) continue;
    const double t = l.lock ? v[3 + k] : std::max(l.lo, std::min(l.hi, nv[3 + k]));
    if (std::abs(t - nv[3 + k]) > 1e-7) {
      changed = true;
      nv[3 + k] = t;
    }
  }
  if (!changed) return;
  const Mat34 Wp = validBone(bones, b.parent) ? W[b.parent - 1] : matIdent();
  const Mat34 D = matMul(matMul(Wp, localMat(b.head, nv)), matInverse(W[c - 1]));
  for (int d : sub) W[d - 1] = matMul(D, W[d - 1]);
}

struct SolveOpts {
  int iter = 24;
  const Vec3* plane = nullptr;
  const std::vector<Pose9>* fk = nullptr;
  const std::vector<std::vector<int>>* ch = nullptr;
};

// Cyclic coordinate descent: rotates the bones of chain (eff first, then its
// parents) so that the tail of bone eff reaches goal
Vec3 solveChain(const std::vector<Bone>& bones, std::vector<Mat34>& W, const std::vector<int>& chain, int eff,
                const Vec3& goal, const SolveOpts& o)
{
  std::vector<std::vector<int>> own;
  const std::vector<std::vector<int>>& ch = o.ch ? *o.ch : (own = boneChildren(bones));
  const Vec3* N = o.plane;
  std::vector<std::vector<int>> subs;
  for (int c : chain) subs.push_back(subtreeOf(ch, c));
  Vec3 E = boneTail(bones, W, eff);
  const int root = chain.back();
  for (int it = 0; it < o.iter; ++it) {
    if (len3(sub3(E, goal)) < 1e-5) break;
    bool moved = false;
    for (size_t k = 0; k < chain.size(); ++k) {
      const int c = chain[k];
      const Vec3 P = boneHead(bones, W, c);
      Vec3 u = sub3(E, P), w = sub3(goal, P);
      if (N) {
        u = flat3(u, *N);
        w = flat3(w, *N);
      }
      const double lu = len3(u), lw = len3(w);
      if (lu > 1e-9 && lw > 1e-9) {
        const Vec3 ax = cross3(u, w);
        const double s = len3(ax), cs = dot3(u, w);
        bool has = false;
        Vec3 axis{{0, 0, 0}};
        double ang = 0;
        if (N) {
          axis = *N;
          ang = std::atan2(dot3(ax, *N), cs);
          has = true;
        }
        else if (s > 1e-10) {
          axis = scale3(ax, 1 / s);
          ang = std::atan2(s, cs);
          has = true;
        }
        else if (cs < 0) {
          const Vec3 q = std::abs(u[0]) < 0.9 ? Vec3{{1, 0, 0}} : Vec3{{0, 1, 0}};
          const Vec3 pa = cross3(u, q);
          axis = scale3(pa, 1 / len3(pa));
          ang = kPi;
          has = true;
        }
        if (has && std::abs(ang) > 1e-10) {
          const Mat34 Rm = matAround(matRot(axis, ang), P);
          for (int d : subs[k]) W[d - 1] = matMul(Rm, W[d - 1]);
          clampLimits(bones, W, c, o.fk, subs[k]);
          E = boneTail(bones, W, eff);
          moved = true;
        }
      }
    }
    // a straight chain pointing at a goal inside its reach does not know where
    // to bend: turn its root a little
    if (!moved && chain.size() >= 2) {
      const Vec3 R0 = boneHead(bones, W, root);
      if (len3(sub3(goal, R0)) < len3(sub3(E, R0)) - 1e-6) {
        const Vec3 u = sub3(E, R0);
        Vec3 axis;
        if (N)
          axis = *N;
        else {
          const Vec3 q = std::abs(u[0]) < 0.9 * len3(u) ? Vec3{{1, 0, 0}} : Vec3{{0, 0, 1}};
          const Vec3 pa = cross3(u, q);
          const double pl = len3(pa);
          if (pl <= 1e-12) break;
          axis = scale3(pa, 1 / pl);
        }
        const Mat34 Rm = matAround(matRot(axis, 0.35), R0);
        for (int d : subs.back()) W[d - 1] = matMul(Rm, W[d - 1]);
        clampLimits(bones, W, root, o.fk, subs.back());
        E = boneTail(bones, W, eff);
      }
      else
        break;
    }
  }
  return E;
}

// the joints between the root and the end of the chain point at the pole
void applyPole(const std::vector<Bone>& bones, std::vector<Mat34>& W, const std::vector<int>& chain,
               const Vec3& goal, const Vec3& poleP, double angle, const Vec3* N,
               const std::vector<std::vector<int>>& ch)
{
  const int root = chain.back();
  if (chain.size() < 2) return;
  const Vec3 P0 = boneHead(bones, W, root);
  Vec3 a = sub3(goal, P0);
  const double la = len3(a);
  if (la < 1e-9) return;
  a = scale3(a, 1 / la);
  Vec3 J{{0, 0, 0}};
  const double n = double(chain.size() - 1);
  for (size_t k = 0; k + 1 < chain.size(); ++k) {
    const Vec3 p = boneHead(bones, W, chain[k]);
    J = {{J[0] + p[0] / n, J[1] + p[1] / n, J[2] + p[2] / n}};
  }
  const Vec3 d = flat3(sub3(J, P0), a);
  Vec3 q = flat3(sub3(poleP, P0), a);
  if (len3(d) < 1e-6 || len3(q) < 1e-6) return;
  if (angle != 0) q = matApply(matRot(a, angle * kRad), q);
  double ang = std::atan2(dot3(cross3(d, q), a), dot3(d, q));
  if (N) ang = std::abs(ang) > kPi / 2 ? kPi : 0;
  if (std::abs(ang) < 1e-9) return;
  const Mat34 Rm = matAround(matRot(a, ang), P0);
  for (int b : subtreeOf(ch, root)) W[b - 1] = matMul(Rm, W[b - 1]);
}

// the chain grows along the line root -> goal when the goal is out of reach
void applyStretch(const std::vector<Bone>& bones, std::vector<Mat34>& W, const std::vector<int>& chain,
                  const Vec3& goal, double stretch, const std::vector<std::vector<int>>& ch)
{
  const int root = chain.back();
  const Vec3 P0 = boneHead(bones, W, root);
  double reach = 0;
  for (int c : chain) reach += len3(sub3(boneTail(bones, W, c), boneHead(bones, W, c)));
  const Vec3 dv = sub3(goal, P0);
  const double dist = len3(dv);
  if (reach < 1e-9 || dist <= reach + 1e-9) return;
  const double s = 1 + stretch * (dist / reach - 1);
  const Vec3 a = scale3(dv, 1 / dist);
  const double t = s - 1;
  const Mat34 Sm{{1 + t * a[0] * a[0], t * a[0] * a[1], t * a[0] * a[2], 0,
                  t * a[1] * a[0], 1 + t * a[1] * a[1], t * a[1] * a[2], 0,
                  t * a[2] * a[0], t * a[2] * a[1], 1 + t * a[2] * a[2], 0}};
  const Mat34 Sa = matAround(Sm, P0);
  const std::set<int> inChain(chain.begin(), chain.end());
  for (int b : subtreeOf(ch, root)) {
    if (inChain.count(b))
      W[b - 1] = matMul(Sa, W[b - 1]);
    else {
      const Vec3 h = boneHead(bones, W, b);
      const Vec3 h2 = matApply(Sa, h);
      W[b - 1] = matMul(matTranslate(sub3(h2, h)), W[b - 1]);
    }
  }
}

template <class T>
bool isAncestor(const std::function<int(int)>& parentOf, int a, int b)
{
  int n = 0;
  while (b && n < 1000) {
    if (a == b) return true;
    b = parentOf(b);
    ++n;
  }
  return false;
}

} // namespace

const Pose9 kRestPose{{0, 0, 0, 0, 0, 0, 1, 1, 1}};
const Vec3 kAnimAxes[3] = {{{1, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}};
const char* const kChannelNames[9] = {"Location X", "Location Y", "Location Z", "Rotation X", "Rotation Y",
                                      "Rotation Z", "Scale X", "Scale Y", "Scale Z"};

// ===== matrices =====

Mat34 matIdent()
{
  return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
}

Mat34 matMul(const Mat34& a, const Mat34& b)
{
  Mat34 r;
  for (int row = 0; row < 3; ++row) {
    const int o = row * 4;
    const double a1 = a[o], a2 = a[o + 1], a3 = a[o + 2], a4 = a[o + 3];
    r[o] = a1 * b[0] + a2 * b[4] + a3 * b[8];
    r[o + 1] = a1 * b[1] + a2 * b[5] + a3 * b[9];
    r[o + 2] = a1 * b[2] + a2 * b[6] + a3 * b[10];
    r[o + 3] = a1 * b[3] + a2 * b[7] + a3 * b[11] + a4;
  }
  return r;
}

Vec3 matApply(const Mat34& m, const Vec3& p)
{
  const double x = p[0], y = p[1], z = p[2];
  return {{m[0] * x + m[1] * y + m[2] * z + m[3], m[4] * x + m[5] * y + m[6] * z + m[7],
           m[8] * x + m[9] * y + m[10] * z + m[11]}};
}

Mat34 matTranslate(const Vec3& t)
{
  return {{1, 0, 0, t[0], 0, 1, 0, t[1], 0, 0, 1, t[2]}};
}

Mat34 matRot(const Vec3& ax, double ang)
{
  const double x = ax[0], y = ax[1], z = ax[2];
  const double c = std::cos(ang), s = std::sin(ang), t = 1 - c;
  return {{t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0,
           t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0,
           t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0}};
}

Mat34 matAround(const Mat34& m, const Vec3& p)
{
  return matMul(matTranslate(p), matMul(m, matTranslate({{-p[0], -p[1], -p[2]}})));
}

Mat34 matInverse(const Mat34& m)
{
  const double a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
  const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
  if (std::abs(det) < 1e-14) return matIdent();
  const double k = 1 / det;
  Mat34 r{{(e * i - f * h) * k, (c * h - b * i) * k, (b * f - c * e) * k, 0,
           (f * g - d * i) * k, (a * i - c * g) * k, (c * d - a * f) * k, 0,
           (d * h - e * g) * k, (b * g - a * h) * k, (a * e - b * d) * k, 0}};
  const double tx = m[3], ty = m[7], tz = m[11];
  r[3] = -(r[0] * tx + r[1] * ty + r[2] * tz);
  r[7] = -(r[4] * tx + r[5] * ty + r[6] * tz);
  r[11] = -(r[8] * tx + r[9] * ty + r[10] * tz);
  return r;
}

Mat34 eulerMat(double rx, double ry, double rz)
{
  return matMul(matRot(kAnimAxes[2], rz * kRad), matMul(matRot(kAnimAxes[1], ry * kRad), matRot(kAnimAxes[0], rx * kRad)));
}

Vec3 matEuler(const Mat34& m)
{
  // in the basis of the animation axes (y and z swapped: angles change sign)
  const double m11 = m[0], m21 = m[8], m31 = m[4], m32 = m[6], m33 = m[5];
  const double m12 = m[2], m22 = m[10];
  const double b = std::asin(std::max(-1.0, std::min(1.0, -m31)));
  double a, c;
  if (std::abs(m31) < 0.999999) {
    a = std::atan2(m32, m33);
    c = std::atan2(m21, m11);
  }
  else if (m31 < 0) {
    a = std::atan2(m12, m22);
    c = 0;
  }
  else {
    a = std::atan2(-m12, m22);
    c = 0;
  }
  return {{-a / kRad, -b / kRad, -c / kRad}};
}

Mat34 localMat(const Vec3& pivot, const Pose9& v)
{
  const Mat34 R = eulerMat(v[3], v[4], v[5]);
  // scale along the animation axes: model x = sx, model y (up) = sz, model z = sy
  const Mat34 S{{v[6], 0, 0, 0, 0, v[8], 0, 0, 0, 0, v[7], 0}};
  Mat34 M = matMul(R, S);
  const Vec3 loc{{v[0], v[2], v[1]}};
  const Vec3 q = matApply(M, pivot);
  M[3] = pivot[0] + loc[0] - q[0];
  M[7] = pivot[1] + loc[1] - q[1];
  M[11] = pivot[2] + loc[2] - q[2];
  return M;
}

// ===== keyframes =====

double channel(const std::vector<AnimKey>& keys, int c, double f)
{
  const int n = int(keys.size());
  if (n == 0) return kRestPose[c];
  if (f <= keys[0].f) return keys[0].v[c];
  if (f >= keys[n - 1].f) return keys[n - 1].v[c];
  int i = 0;
  while (i < n - 1 && keys[i + 1].f <= f) ++i;
  const AnimKey &k0 = keys[i], &k1 = keys[i + 1];
  const double p0 = k0.v[c], p1 = k1.v[c];
  if (k0.ip == kConstant) return p0;
  const double df = k1.f - k0.f;
  const double t = (f - k0.f) / df;
  if (k0.ip == kLinear) return p0 + (p1 - p0) * t;
  const double m0 = slope(keys, i, c) * df, m1 = slope(keys, i + 1, c) * df;
  const double t2 = t * t, t3 = t * t * t;
  return (2 * t3 - 3 * t2 + 1) * p0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * p1 + (t3 - t2) * m1;
}

Pose9 evalKeys(const std::vector<AnimKey>& keys, double f)
{
  Pose9 v;
  for (int c = 0; c < 9; ++c) v[c] = channel(keys, c, f);
  return v;
}

AnimKey* keyAt(std::vector<AnimKey>& keys, int f)
{
  for (AnimKey& k : keys)
    if (k.f == f) return &k;
  return nullptr;
}

void setKey(std::vector<AnimKey>& keys, int f, const Pose9& v, int ip)
{
  AnimKey* k = keyAt(keys, f);
  if (!k) {
    AnimKey nk;
    nk.f = f;
    nk.ip = ip >= 0 ? ip : kBezier;
    nk.v = v;
    keys.push_back(nk);
  }
  else {
    if (ip >= 0) k->ip = ip;
    k->v = v;
  }
  sortKeys(keys);
}

bool delKey(std::vector<AnimKey>& keys, int f)
{
  for (size_t i = 0; i < keys.size(); ++i)
    if (keys[i].f == f) {
      keys.erase(keys.begin() + i);
      return true;
    }
  return false;
}

void moveKey(std::vector<AnimKey>& keys, int f0, int f1)
{
  if (f0 == f1 || !keyAt(keys, f0)) return;
  delKey(keys, f1);
  keyAt(keys, f0)->f = f1;
  sortKeys(keys);
}

double linValue(const std::vector<StepKey>& keys, double f, double def)
{
  if (keys.empty()) return def;
  if (f <= keys[0].f) return keys[0].v;
  for (size_t k = 1; k < keys.size(); ++k) {
    const StepKey &a = keys[k - 1], &b = keys[k];
    if (f <= b.f) {
      if (b.f == a.f) return b.v;
      return a.v + (b.v - a.v) * (f - a.f) / (b.f - a.f);
    }
  }
  return keys.back().v;
}

double stepValue(const std::vector<StepKey>& keys, double f, double def)
{
  if (keys.empty()) return def;
  double v = keys[0].v;
  for (const StepKey& k : keys) {
    if (k.f <= f)
      v = k.v;
    else
      break;
  }
  return v;
}

void setStep(std::vector<StepKey>& keys, int f, double v)
{
  for (StepKey& k : keys)
    if (k.f == f) {
      k.v = v;
      return;
    }
  keys.push_back({f, v});
  sortSteps(keys);
}

// ===== data =====

bool hasAnimData(const Mesh& m)
{
  const Anim& an = m.anim;
  if (!an.bones.empty() || an.actions.size() > 1 || !an.slots.empty()) return true;
  for (const auto& kv : an.vis)
    if (!kv.second.empty()) return true;
  for (const auto& kv : an.objs)
    if (kv.second.parent || !kv.second.keys.empty()) return true;
  return false;
}

AnimObj& animObj(Mesh& m, int id)
{
  auto it = m.anim.objs.find(id);
  if (it != m.anim.objs.end()) return it->second;
  AnimObj o;
  Vec3 lo{{1e300, 1e300, 1e300}}, hi{{-1e300, -1e300, -1e300}};
  bool any = false;
  std::set<int> seen;
  for (const Face& f : m.faces)
    if (f.obj == id)
      for (int vi : f.v)
        if (seen.insert(vi).second && vi >= 0 && vi < int(m.verts.size())) {
          any = true;
          for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], m.verts[vi].p[k]);
            hi[k] = std::max(hi[k], m.verts[vi].p[k]);
          }
        }
  if (any) o.origin = {{(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}};
  return m.anim.objs[id] = o;
}

bool setObjParent(Mesh& m, int id, int parent)
{
  if (parent) {
    if (parent == id) return false;
    const Anim& an = m.anim;
    std::function<int(int)> par = [&](int x) {
      auto it = an.objs.find(x);
      return it != an.objs.end() ? it->second.parent : 0;
    };
    if (isAncestor<int>(par, id, parent)) return false;
  }
  animObj(m, id).parent = parent;
  return true;
}

bool setBoneParent(Mesh& m, int b, int parent)
{
  std::vector<Bone>& bones = m.anim.bones;
  if (!validBone(bones, b)) return false;
  if (parent) {
    if (parent == b || !validBone(bones, parent)) return false;
    std::function<int(int)> par = [&](int x) { return validBone(bones, x) ? bones[x - 1].parent : 0; };
    if (isAncestor<int>(par, b, parent)) return false;
  }
  bones[b - 1].parent = parent;
  if (!parent) bones[b - 1].connect = false;
  return true;
}

int addBone(Mesh& m, const Vec3& head, const Vec3& tail, int parent, const std::string& name)
{
  std::vector<Bone>& bones = m.anim.bones;
  std::set<std::string> used;
  for (const Bone& b : bones) used.insert(b.name);
  const std::string base = name.empty() ? "Bone" : name;
  std::string nm = base;
  for (int k = 1; used.count(nm); ++k) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", k);
    nm = base + buf;
  }
  Bone b;
  b.name = nm;
  b.head = head;
  b.tail = tail;
  b.parent = parent;
  b.connect = parent != 0;
  bones.push_back(b);
  return int(bones.size());
}

void deleteBones(Mesh& m, const std::set<int>& set)
{
  Anim& an = m.anim;
  if (!an.actions.empty()) stashAction(m);
  const std::vector<Bone> old = an.bones;
  std::map<int, int> map;
  std::vector<Bone> nb;
  for (int i = 1; i <= int(old.size()); ++i)
    if (!set.count(i)) {
      nb.push_back(old[i - 1]);
      map[i] = int(nb.size());
    }
  auto mapped = [&](int i) {
    auto it = map.find(i);
    return it != map.end() ? it->second : 0;
  };
  for (Bone& b : nb) {
    int p = b.parent;
    while (p && set.count(p)) p = validBone(old, p) ? old[p - 1].parent : 0;
    b.parent = p ? mapped(p) : 0;
    if (!b.parent) b.connect = false;
    if (b.hasIK) {
      b.ik.target = mapped(b.ik.target);
      b.ik.pole = mapped(b.ik.pole);
      if (!b.ik.target) {
        b.hasIK = false;
        b.ik = BoneIK();
      }
    }
  }
  an.bones = nb;
  for (Action& a : an.actions) {
    std::map<int, std::vector<AnimKey>> bk;
    for (auto& kv : a.bkeys)
      if (mapped(kv.first)) bk[mapped(kv.first)] = kv.second;
    a.bkeys = bk;
    std::map<int, std::vector<StepKey>> ik;
    for (auto& kv : a.ikeys)
      if (mapped(kv.first)) ik[mapped(kv.first)] = kv.second;
    a.ikeys = ik;
  }
  for (Vertex& v : m.verts) {
    std::map<int, double> w;
    for (const auto& kv : v.weights)
      if (mapped(kv.first)) w[mapped(kv.first)] = kv.second;
    v.weights = w;
  }
}

void dropObjectData(Mesh& m, const std::set<int>& ids, int into)
{
  if (ids.empty()) return;
  Anim& an = m.anim;
  auto parentOf = [&](int id) {
    auto it = an.objs.find(id);
    return it != an.objs.end() ? it->second.parent : 0;
  };
  // the new parents first, while the chain of the dropped objects is still there
  std::map<int, int> newParent;
  for (const auto& kv : an.objs) {
    if (ids.count(kv.first) || !ids.count(kv.second.parent)) continue;
    int p = into;
    if (!p || p == kv.first || ids.count(p)) {
      p = kv.second.parent;
      for (int guard = 0; p && ids.count(p) && guard < 100000; ++guard) p = parentOf(p);
      if (ids.count(p) || p == kv.first) p = 0;
    }
    newParent[kv.first] = p;
  }
  for (const auto& kv : newParent) an.objs[kv.first].parent = 0;
  for (const auto& kv : newParent)
    if (kv.second) setObjParent(m, kv.first, kv.second);   // refuses loops
  for (int id : ids) {
    an.objs.erase(id);
    an.vis.erase(id);
    m.objFlags.erase(id);
  }
  for (Action& a : an.actions)
    for (int id : ids) {
      a.okeys.erase(id);
      a.vkeys.erase(id);
    }
}

std::vector<std::vector<int>> boneChildren(const std::vector<Bone>& bones)
{
  std::vector<std::vector<int>> ch(bones.size());
  for (int i = 1; i <= int(bones.size()); ++i) {
    const int p = bones[i - 1].parent;
    if (validBone(bones, p)) ch[p - 1].push_back(i);
  }
  return ch;
}

// ===== evaluation =====

Pose9 objValues(const Mesh& m, int id, double f, const AnimOverrides* ov)
{
  if (ov) {
    auto it = ov->obj.find(id);
    if (it != ov->obj.end()) return it->second;
  }
  auto it = m.anim.objs.find(id);
  if (it != m.anim.objs.end() && !it->second.keys.empty()) return evalKeys(it->second.keys, f);
  return kRestPose;
}

Pose9 boneValues(const Mesh& m, int b, double f, const AnimOverrides* ov)
{
  if (ov) {
    auto it = ov->bone.find(b);
    if (it != ov->bone.end()) return it->second;
  }
  if (validBone(m.anim.bones, b) && !m.anim.bones[b - 1].keys.empty()) return evalKeys(m.anim.bones[b - 1].keys, f);
  return kRestPose;
}

std::map<int, Mat34> objMats(const Mesh& m, double f, const AnimOverrides* ov)
{
  std::map<int, Mat34> mats;
  const Anim& an = m.anim;
  std::function<const Mat34*(int, int)> world = [&](int id, int depth) -> const Mat34* {
    auto done = mats.find(id);
    if (done != mats.end()) return &done->second;
    auto it = an.objs.find(id);
    if (it == an.objs.end() || depth > 64) return nullptr;
    const Mat34 L = localMat(it->second.origin, objValues(m, id, f, ov));
    const Mat34* P = it->second.parent ? world(it->second.parent, depth + 1) : nullptr;
    const Mat34 W = P ? matMul(*P, L) : L;
    return &(mats[id] = W);
  };
  for (const auto& kv : an.objs) world(kv.first, 0);
  return mats;
}

std::vector<Mat34> boneMats(const Mesh& m, double f, const AnimOverrides* ov, bool noIK)
{
  const std::vector<Bone>& bones = m.anim.bones;
  const int n = int(bones.size());
  std::vector<Mat34> W(n);
  std::vector<char> done(n, 0);
  std::function<Mat34(int, int)> world = [&](int i, int depth) -> Mat34 {
    if (done[i - 1]) return W[i - 1];
    if (depth > 256) return matIdent();
    const Bone& b = bones[i - 1];
    const Mat34 L = localMat(b.head, boneValues(m, i, f, ov));
    W[i - 1] = validBone(bones, b.parent) ? matMul(world(b.parent, depth + 1), L) : L;
    done[i - 1] = 1;
    return W[i - 1];
  };
  for (int i = 1; i <= n; ++i) world(i, 0);
  if (!noIK) {
    bool any = false;
    for (const Bone& b : bones)
      if (b.hasIK) any = true;
    if (any) {
      std::vector<Pose9> fk(n);
      for (int i = 1; i <= n; ++i) fk[i - 1] = boneValues(m, i, f, ov);
      solveIK(bones, W, f, fk);
    }
  }
  return W;
}

// ===== inverse kinematics =====

double ikInfluence(const Bone& b, double f)
{
  if (!b.hasIK) return 0;
  return std::max(0.0, std::min(1.0, linValue(b.ikKeys, f, b.ik.inf)));
}

std::vector<int> ikChain(const std::vector<Bone>& bones, int b, int n)
{
  std::vector<int> chain;
  const size_t lim = n > 0 ? size_t(n) : 1000;
  for (int j = b; validBone(bones, j) && chain.size() < lim; j = bones[j - 1].parent) chain.push_back(j);
  return chain;
}

std::vector<int> autoIKChain(const std::vector<Bone>& bones, int b, int n)
{
  std::vector<int> chain;
  const bool limit = n > 0;
  for (int j = b; validBone(bones, j) && (!limit || int(chain.size()) < n); j = bones[j - 1].parent) {
    chain.push_back(j);
    if (!limit && !bones[j - 1].connect) break;
  }
  return chain;
}

void solveIK(const std::vector<Bone>& bones, std::vector<Mat34>& W, double f, const std::vector<Pose9>& fk)
{
  std::vector<std::vector<int>> ch;
  bool haveCh = false;
  for (int i = 1; i <= int(bones.size()); ++i) {
    const Bone& b = bones[i - 1];
    if (!b.hasIK || !validBone(bones, b.ik.target) || b.ik.target == i) continue;
    const double inf = ikInfluence(b, f);
    if (inf <= 0) continue;
    if (!haveCh) {
      ch = boneChildren(bones);
      haveCh = true;
    }
    const std::vector<int> chain = ikChain(bones, i, b.ik.chain);
    std::set<int> inChain;
    for (int c : chain)
      for (int d : subtreeOf(ch, c)) inChain.insert(d);
    if (inChain.count(b.ik.target)) continue;
    const Vec3 T = boneHead(bones, W, b.ik.target);
    const Vec3 E0 = boneTail(bones, W, i);
    Vec3 goal{{E0[0] + (T[0] - E0[0]) * inf, E0[1] + (T[1] - E0[1]) * inf, E0[2] + (T[2] - E0[2]) * inf}};
    const int root = chain.back();
    const Vec3* N = b.ik.plane >= 1 && b.ik.plane <= 3 ? &kAnimAxes[b.ik.plane - 1] : nullptr;
    if (N) {
      const Vec3 P0 = boneHead(bones, W, root);
      const double k = dot3(sub3(goal, P0), *N);
      goal = {{goal[0] - (*N)[0] * k, goal[1] - (*N)[1] * k, goal[2] - (*N)[2] * k}};
    }
    const int iter = std::max(1, std::min(500, int(std::floor(b.ik.iter))));
    SolveOpts o;
    o.iter = iter;
    o.plane = N;
    o.fk = &fk;
    o.ch = &ch;
    solveChain(bones, W, chain, i, goal, o);
    const int pole = b.ik.pole;
    if (validBone(bones, pole) && pole != i && !inChain.count(pole)) {
      applyPole(bones, W, chain, goal, boneHead(bones, W, pole), b.ik.poleAngle, N, ch);
      o.iter = std::max(4, iter / 2);
      solveChain(bones, W, chain, i, goal, o);
    }
    if (b.ik.stretch > 0) applyStretch(bones, W, chain, goal, std::min(1.0, b.ik.stretch), ch);
  }
}

Pose9 boneLocalValues(const std::vector<Bone>& bones, const std::vector<Mat34>& W, int c, const Pose9& v)
{
  const Bone& b = bones[c - 1];
  const Mat34 Wp = validBone(bones, b.parent) ? W[b.parent - 1] : matIdent();
  const Mat34 L = matMul(matInverse(Wp), W[c - 1]);
  auto nz = [](double x) { return std::abs(x) > 1e-9 ? x : 1.0; };
  const double cx = nz(v[6]), cy = nz(v[8]), cz = nz(v[7]);
  const Mat34 R{{L[0] / cx, L[1] / cy, L[2] / cz, 0, L[4] / cx, L[5] / cy, L[6] / cz, 0,
                 L[8] / cx, L[9] / cy, L[10] / cz, 0}};
  const Vec3 e = matEuler(R);
  return {{v[0], v[1], v[2], nearAngle(e[0], v[3]), nearAngle(e[1], v[4]), nearAngle(e[2], v[5]), v[6], v[7], v[8]}};
}

std::map<int, Pose9> autoIK(const std::vector<Bone>& bones, const std::vector<Mat34>& W0,
                            const std::vector<Pose9>& fk, int b, const Vec3& goal,
                            const std::vector<int>& chain, int iter, int plane)
{
  std::vector<Mat34> W = W0;
  const std::vector<std::vector<int>> ch = boneChildren(bones);
  SolveOpts o;
  o.iter = iter;
  o.plane = plane >= 1 && plane <= 3 ? &kAnimAxes[plane - 1] : nullptr;
  o.fk = &fk;
  o.ch = &ch;
  std::map<int, Pose9> out;
  if (chain.empty()) return out;
  solveChain(bones, W, chain, b, goal, o);
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) out[*it] = boneLocalValues(bones, W, *it, fk[*it - 1]);
  return out;
}

// ===== the pose =====

std::vector<int> vertObjects(const Mesh& m)
{
  std::vector<int> vo(m.verts.size(), 0);
  for (const Face& f : m.faces)
    if (f.obj)
      for (int vi : f.v)
        if (vi >= 0 && vi < int(vo.size()) && !vo[vi]) vo[vi] = f.obj;
  return vo;
}

Mesh poseMesh(const Mesh& rest, double f, const AnimOverrides* ov, std::vector<Mat34>* bmOut,
              std::map<int, Mat34>* omOut)
{
  Mesh out = rest;
  const std::map<int, Mat34> om = objMats(rest, f, ov);
  const std::vector<Mat34> bm = boneMats(rest, f, ov);
  const std::vector<Bone>& bones = rest.anim.bones;
  const bool hasBones = !bones.empty();
  const std::vector<int> vo = vertObjects(rest);
  for (size_t i = 0; i < rest.verts.size(); ++i) {
    const Vertex& p = rest.verts[i];
    Vec3 q = p.p;
    if (hasBones && !p.weights.empty()) {
      double sx = 0, sy = 0, sz = 0, sw = 0;
      for (const auto& kv : p.weights) {
        const int bi = kv.first;
        const double w = kv.second;
        if (validBone(bones, bi) && w > 0 && bones[bi - 1].deform) {
          const Vec3 a = matApply(bm[bi - 1], p.p);
          sx += a[0] * w;
          sy += a[1] * w;
          sz += a[2] * w;
          sw += w;
        }
      }
      if (sw > 1e-9) q = {{sx / sw, sy / sw, sz / sw}};
    }
    auto it = om.find(vo[i]);
    if (it != om.end()) q = matApply(it->second, q);
    out.verts[i].p = q;
  }
  // faces: hidden objects and the UV cells of the expressions
  std::map<int, bool> hidden;
  for (const Face& fc : rest.faces)
    if (fc.obj && !hidden.count(fc.obj)) hidden[fc.obj] = !objVisible(rest, fc.obj, f, ov);
  std::map<int, std::array<double, 2>> cellOf;
  for (int i = 1; i <= int(rest.anim.slots.size()); ++i) {
    const ExprSlot& s = rest.anim.slots[i - 1];
    const int c = slotCell(rest, i, f, ov);
    const std::array<double, 2> off = c >= 1 && c <= int(s.cells.size()) ? s.cells[c - 1] : std::array<double, 2>{{0, 0}};
    if (off[0] != 0 || off[1] != 0) cellOf[i] = off;
  }
  for (Face& fc : out.faces) {
    if (fc.obj && hidden[fc.obj]) fc.hidden = true;
    auto c = cellOf.find(fc.slot);
    if (fc.slot && c != cellOf.end())
      for (UV& t : fc.uv) {
        t.u += c->second[0];
        t.v += c->second[1];
      }
  }
  if (bmOut) *bmOut = bm;
  if (omOut) *omOut = om;
  return out;
}

// ===== face tools =====

bool objVisible(const Mesh& m, int id, double f, const AnimOverrides* ov)
{
  if (ov) {
    auto it = ov->vis.find(id);
    if (it != ov->vis.end()) return it->second;
  }
  auto it = m.anim.vis.find(id);
  if (it == m.anim.vis.end()) return true;
  return stepValue(it->second, f, 1) != 0;
}

int materialArtFrame(const Mesh& m, int mat, double f, const AnimOverrides* ov)
{
  if (ov) {
    auto it = ov->art.find(mat);
    if (it != ov->art.end()) return std::max(1, it->second);
  }
  if (mat < 1 || mat > int(m.materials.size())) return 0;
  const std::vector<StepKey>& keys = m.materials[size_t(mat - 1)].artKeys;
  if (keys.empty()) return 0;
  const double x = stepValue(keys, f, 1);
  return std::max(1, int(std::lround(x)));
}

bool materialLayerShown(const Mesh& m, int mat, const std::string& layer, double f, bool shown)
{
  if (mat < 1 || mat > int(m.materials.size())) return shown;
  const auto& keys = m.materials[size_t(mat - 1)].layerKeys;
  auto it = keys.find(layer);
  if (it == keys.end() || it->second.empty()) return shown;
  return stepValue(it->second, f, shown ? 1 : 0) != 0;
}

int slotCell(const Mesh& m, int i, double f, const AnimOverrides* ov)
{
  if (ov) {
    auto it = ov->cell.find(i);
    if (it != ov->cell.end()) return it->second;
  }
  if (i < 1 || i > int(m.anim.slots.size())) return 1;
  const ExprSlot& s = m.anim.slots[i - 1];
  const double x = stepValue(s.keys, f, 1);
  const int c = x == std::floor(x) ? int(x) : 1;
  return std::max(1, std::min(int(s.cells.size()), c));
}

int addSlot(Mesh& m, const std::set<int>& faces, const std::string& name)
{
  std::vector<ExprSlot>& slots = m.anim.slots;
  const int i = int(slots.size()) + 1;
  double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300};
  for (int fi : faces) {
    if (fi < 0 || fi >= int(m.faces.size())) continue;
    Face& fc = m.faces[fi];
    fc.slot = i;
    for (const UV& t : fc.uv) {
      lo[0] = std::min(lo[0], t.u);
      lo[1] = std::min(lo[1], t.v);
      hi[0] = std::max(hi[0], t.u);
      hi[1] = std::max(hi[1], t.v);
    }
  }
  ExprSlot s;
  if (lo[0] <= hi[0]) {
    s.w = std::max(1.0, hi[0] - lo[0]);
    s.h = std::max(1.0, hi[1] - lo[1]);
  }
  s.name = name.empty() ? "Expression " + std::to_string(i) : name;
  s.cells.push_back({{0, 0}});
  slots.push_back(s);
  return i;
}

bool delStep(std::vector<StepKey>& keys, int f)
{
  const size_t n = keys.size();
  keys.erase(std::remove_if(keys.begin(), keys.end(), [f](const StepKey& k) { return k.f == f; }), keys.end());
  return keys.size() != n;
}

int addCell(Mesh& m, int i)
{
  if (i < 1 || i > int(m.anim.slots.size())) return 0;
  ExprSlot& s = m.anim.slots[i - 1];
  const std::array<double, 2> last = s.cells.empty() ? std::array<double, 2>{{0, 0}} : s.cells.back();
  s.cells.push_back({{last[0] + s.w, last[1]}});
  return int(s.cells.size());
}

void layoutCells(ExprSlot& s, int count, int cols)
{
  count = std::max(1, std::min(256, count));
  cols = std::max(1, std::min(64, cols));
  s.cells.clear();
  for (int k = 0; k < count; ++k) s.cells.push_back({{(k % cols) * s.w, (k / cols) * s.h}});
}

int slotColumns(const ExprSlot& s)
{
  int n = 0;
  for (const auto& c : s.cells) {
    if (c[1] != (s.cells.empty() ? 0 : s.cells[0][1])) break;
    ++n;
  }
  return std::max(1, n);
}

bool slotBounds(const Mesh& m, int slot, double lo[2], double hi[2])
{
  lo[0] = lo[1] = 1e300;
  hi[0] = hi[1] = -1e300;
  for (const Face& fc : m.faces)
    if (fc.slot == slot)
      for (const UV& t : fc.uv) {
        lo[0] = std::min(lo[0], t.u);
        lo[1] = std::min(lo[1], t.v);
        hi[0] = std::max(hi[0], t.u);
        hi[1] = std::max(hi[1], t.v);
      }
  return lo[0] <= hi[0];
}

void deleteSlot(Mesh& m, int i)
{
  std::vector<ExprSlot>& slots = m.anim.slots;
  if (i < 1 || i > int(slots.size())) return;
  slots.erase(slots.begin() + (i - 1));
  for (Face& fc : m.faces) {
    if (fc.slot == i)
      fc.slot = 0;
    else if (fc.slot > i)
      --fc.slot;
  }
  for (Action& a : m.anim.actions) {
    std::map<int, std::vector<StepKey>> nk;
    for (auto& kv : a.skeys) {
      if (kv.first < i)
        nk[kv.first] = kv.second;
      else if (kv.first > i)
        nk[kv.first - 1] = kv.second;
    }
    a.skeys = nk;
  }
}

// ===== tracks =====

std::vector<Action>& actions(Mesh& m)
{
  Anim& an = m.anim;
  if (an.actions.empty()) an.actions.push_back(Action());
  if (an.act < 1 || an.act > int(an.actions.size())) an.act = 1;
  return an.actions;
}

void stashAction(Mesh& m)
{
  Anim& an = m.anim;
  Action& a = actions(m)[an.act - 1];
  a.okeys.clear();
  a.bkeys.clear();
  a.vkeys.clear();
  a.skeys.clear();
  a.ikeys.clear();
  a.mkeys.clear();
  a.lkeys.clear();
  for (int i = 1; i <= int(m.materials.size()); ++i) {
    if (!m.materials[size_t(i - 1)].artKeys.empty()) a.mkeys[i] = m.materials[size_t(i - 1)].artKeys;
    for (const auto& kv : m.materials[size_t(i - 1)].layerKeys)
      if (!kv.second.empty()) a.lkeys[i][kv.first] = kv.second;
  }
  for (const auto& kv : an.objs)
    if (!kv.second.keys.empty()) a.okeys[kv.first] = kv.second.keys;
  for (int i = 1; i <= int(an.bones.size()); ++i) {
    if (!an.bones[i - 1].keys.empty()) a.bkeys[i] = an.bones[i - 1].keys;
    if (!an.bones[i - 1].ikKeys.empty()) a.ikeys[i] = an.bones[i - 1].ikKeys;
  }
  for (const auto& kv : an.vis)
    if (!kv.second.empty()) a.vkeys[kv.first] = kv.second;
  for (int i = 1; i <= int(an.slots.size()); ++i)
    if (!an.slots[i - 1].keys.empty()) a.skeys[i] = an.slots[i - 1].keys;
}

bool setAction(Mesh& m, int j)
{
  Anim& an = m.anim;
  std::vector<Action>& acts = actions(m);
  if (j < 1 || j > int(acts.size())) return false;
  stashAction(m);
  const Action& a = acts[j - 1];
  for (const auto& kv : a.okeys)
    if (!an.objs.count(kv.first)) an.objs[kv.first] = AnimObj();
  for (auto& kv : an.objs) {
    auto it = a.okeys.find(kv.first);
    kv.second.keys = it != a.okeys.end() ? it->second : std::vector<AnimKey>();
  }
  for (int i = 1; i <= int(an.bones.size()); ++i) {
    auto it = a.bkeys.find(i);
    an.bones[i - 1].keys = it != a.bkeys.end() ? it->second : std::vector<AnimKey>();
    auto ik = a.ikeys.find(i);
    an.bones[i - 1].ikKeys = ik != a.ikeys.end() ? ik->second : std::vector<StepKey>();
  }
  an.vis = a.vkeys;
  for (int i = 1; i <= int(an.slots.size()); ++i) {
    auto it = a.skeys.find(i);
    an.slots[i - 1].keys = it != a.skeys.end() ? it->second : std::vector<StepKey>();
  }
  for (int i = 1; i <= int(m.materials.size()); ++i) {
    auto it = a.mkeys.find(i);
    m.materials[size_t(i - 1)].artKeys = it != a.mkeys.end() ? it->second : std::vector<StepKey>();
    auto lt = a.lkeys.find(i);
    m.materials[size_t(i - 1)].layerKeys =
      lt != a.lkeys.end() ? lt->second : std::map<std::string, std::vector<StepKey>>();
  }
  an.act = j;
  return true;
}

int newAction(Mesh& m, const std::string& name, bool copyKeys, int len)
{
  std::vector<Action>& acts = actions(m);
  stashAction(m);
  const Action cur = acts[m.anim.act - 1];
  std::set<std::string> used;
  for (const Action& x : acts) used.insert(x.name);
  std::string nm = name.empty() ? "Action" : name;
  if (used.count(nm)) {
    std::string base = nm;
    const size_t n = base.size();
    if (n >= 4 && base[n - 4] == '.' && std::isdigit((unsigned char)base[n - 3]) &&
        std::isdigit((unsigned char)base[n - 2]) && std::isdigit((unsigned char)base[n - 1]))
      base.resize(n - 4);
    for (int k = 1; k <= 999; ++k) {
      char buf[16];
      std::snprintf(buf, sizeof(buf), ".%03d", k);
      if (!used.count(base + buf)) {
        nm = base + buf;
        break;
      }
    }
  }
  Action a;
  a.name = nm;
  a.len = len >= 0 ? len : cur.len;
  if (copyKeys) {
    a.okeys = cur.okeys;
    a.bkeys = cur.bkeys;
    a.vkeys = cur.vkeys;
    a.skeys = cur.skeys;
    a.ikeys = cur.ikeys;
    a.mkeys = cur.mkeys;
    a.lkeys = cur.lkeys;
  }
  acts.push_back(a);
  setAction(m, int(acts.size()));
  return int(acts.size());
}

bool deleteAction(Mesh& m, int j)
{
  Anim& an = m.anim;
  std::vector<Action>& acts = actions(m);
  if (acts.size() < 2 || j < 1 || j > int(acts.size())) return false;
  if (an.act == j) setAction(m, j == 1 ? 2 : 1);
  stashAction(m);
  acts.erase(acts.begin() + (j - 1));
  if (an.act > j) --an.act;
  return true;
}

// ===== weights =====

int autoWeights(Mesh& m, const std::set<int>* vset)
{
  const std::vector<Bone>& bones = m.anim.bones;
  std::vector<int> list;
  for (int i = 1; i <= int(bones.size()); ++i)
    if (bones[i - 1].deform) list.push_back(i);
  if (list.empty()) return 0;
  auto segDist2 = [](const Vec3& p, const Vec3& a, const Vec3& b) {
    const Vec3 ab = sub3(b, a), ap = sub3(p, a);
    const double l2 = dot3(ab, ab);
    const double t = l2 > 1e-12 ? std::max(0.0, std::min(1.0, dot3(ap, ab) / l2)) : 0;
    const Vec3 d{{ap[0] - ab[0] * t, ap[1] - ab[1] * t, ap[2] - ab[2] * t}};
    return dot3(d, d);
  };
  int n = 0;
  for (int vi = 0; vi < int(m.verts.size()); ++vi) {
    if (vset && !vset->count(vi)) continue;
    Vertex& p = m.verts[vi];
    std::vector<std::pair<int, double>> cand;
    for (int bi : list) cand.push_back({bi, segDist2(p.p, bones[bi - 1].head, bones[bi - 1].tail)});
    std::stable_sort(cand.begin(), cand.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    const double d0 = std::sqrt(cand[0].second);
    std::map<int, double> w;
    double sum = 0;
    for (size_t k = 0; k < std::min<size_t>(4, cand.size()); ++k) {
      const double d = std::sqrt(cand[k].second);
      if (k == 0 || d <= d0 * 2.5 + 1e-6) {
        const double x = 1 / std::pow(d + 0.02, 4);
        w[cand[k].first] = x;
        sum += x;
      }
    }
    std::map<int, double> out;
    for (const auto& kv : w) {
      const double x = kv.second / sum;
      if (x >= 0.01) out[kv.first] = std::floor(x * 1000 + 0.5) / 1000;
    }
    p.weights = out;
    ++n;
  }
  return n;
}

double weightOf(const Vertex& v, int bone)
{
  auto it = v.weights.find(bone);
  return it != v.weights.end() ? it->second : 0;
}

void setWeight(Vertex& v, int bone, double x)
{
  x = std::max(0.0, std::min(1.0, x));
  if (x <= 0)
    v.weights.erase(bone);
  else
    v.weights[bone] = std::floor(x * 1000 + 0.5) / 1000;
}

void weightColor(double x, int& r, int& g, int& b)
{
  x = std::max(0.0, std::min(1.0, x));
  double R, G, B;
  if (x < 0.25) { R = 0; G = x * 4; B = 1; }
  else if (x < 0.5) { R = 0; G = 1; B = 1 - (x - 0.25) * 4; }
  else if (x < 0.75) { R = (x - 0.5) * 4; G = 1; B = 0; }
  else { R = 1; G = 1 - (x - 0.75) * 4; B = 0; }
  r = int(std::floor(R * 255 + 0.5));
  g = int(std::floor(G * 255 + 0.5));
  b = int(std::floor(B * 255 + 0.5));
}

// ===== text format =====

std::string animNum(double x)
{
  char buf[64];
  if (x == std::floor(x) && std::abs(x) < 1e15) {
    std::snprintf(buf, sizeof(buf), "%lld", (long long)x);
    return buf;
  }
  std::snprintf(buf, sizeof(buf), "%.6f", x);
  std::string s = buf;
  for (char& c : s)
    if (c == ',') c = '.';
  while (!s.empty() && s.back() == '0') s.pop_back();
  if (!s.empty() && s.back() == '.') s.pop_back();
  return s;
}

namespace {

std::string I(int x) { return std::to_string(x); }

std::string oneLine(std::string s)
{
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  return s;
}

std::string nineLine(const std::string& head, const AnimKey& k)
{
  std::string s = head + " " + I(k.f) + " " + I(k.ip >= 0 && k.ip <= 2 ? k.ip : 2);
  for (double x : k.v) s += " " + animNum(x);
  return s;
}

} // namespace

void serializeAnim(const Mesh& m, std::vector<std::string>& out)
{
  const Anim& an = m.anim;
  if (an.frames > 0) out.push_back("aL " + I(an.frames));
  for (const auto& kv : an.objs) {
    const AnimObj& o = kv.second;
    out.push_back("ao " + I(kv.first) + " " + I(o.parent ? o.parent : -1) + " " + animNum(o.origin[0]) + " " +
                  animNum(o.origin[1]) + " " + animNum(o.origin[2]));
    for (const AnimKey& k : o.keys) out.push_back(nineLine("ak " + I(kv.first), k));
  }
  for (int i = 1; i <= int(an.bones.size()); ++i) {
    const Bone& b = an.bones[i - 1];
    std::string s = "ab " + I(i) + " " + I(b.parent ? b.parent : -1) + " " + (b.connect ? "1" : "0") + " " +
                    (b.deform ? "1" : "0") + " " + I(b.hasIK ? b.ik.target : -1) + " " + I(b.hasIK ? b.ik.chain : 0);
    for (int k = 0; k < 3; ++k) s += " " + animNum(b.head[k]);
    for (int k = 0; k < 3; ++k) s += " " + animNum(b.tail[k]);
    s += " " + oneLine(b.name);
    out.push_back(s);
    for (const AnimKey& k : b.keys) out.push_back(nineLine("bk " + I(i), k));
    if (b.flags & (kHidden | kNoSelect)) out.push_back("ar " + I(i) + " " + I(b.flags & (kHidden | kNoSelect)));
    const BoneIK& ik = b.ik;
    if (b.hasIK && (ik.pole || ik.poleAngle != 0 || ik.iter != 24 || ik.inf != 1 || ik.stretch != 0 || ik.plane))
      out.push_back("ag " + I(i) + " " + I(ik.pole ? ik.pole : -1) + " " + animNum(ik.poleAngle) + " " +
                    animNum(ik.iter) + " " + animNum(ik.inf) + " " + animNum(ik.stretch) + " " + I(ik.plane));
    for (int k = 0; k < 3; ++k) {
      const IKLimit& l = b.lim[k];
      if (l.lock || l.on || l.lo != -180 || l.hi != 180)
        out.push_back("al " + I(i) + " " + I(k + 1) + " " + (l.lock ? "1" : "0") + " " + (l.on ? "1" : "0") + " " +
                      animNum(l.lo) + " " + animNum(l.hi));
    }
    for (const StepKey& k : b.ikKeys) out.push_back("ae " + I(i) + " " + I(k.f) + " " + animNum(k.v));
  }
  for (int i = 1; i <= int(an.slots.size()); ++i) {
    const ExprSlot& s = an.slots[i - 1];
    out.push_back("as " + I(i) + " " + animNum(s.w) + " " + animNum(s.h) + " " + oneLine(s.name));
    for (const auto& q : s.cells) out.push_back("ac " + I(i) + " " + animNum(q[0]) + " " + animNum(q[1]));
    std::string fl = "af " + I(i);
    for (int fi = 0; fi < int(m.faces.size()); ++fi)
      if (m.faces[fi].slot == i) fl += " " + I(fi + 1);
    out.push_back(fl);
    for (const StepKey& k : s.keys) out.push_back("aq " + I(i) + " " + I(k.f) + " " + animNum(k.v));
  }
  for (const auto& kv : an.vis)
    for (const StepKey& k : kv.second) out.push_back("av " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v));
  const std::vector<Action>& acts = an.actions;
  if (!acts.empty() && (acts.size() > 1 || acts[0].name != "Action" || acts[0].len || acts[0].fake)) {
    for (int j = 1; j <= int(acts.size()); ++j) {
      const Action& a = acts[j - 1];
      out.push_back("aa " + I(j) + " " + I(a.len) + " " + I((j == an.act ? 1 : 0) + (a.fake ? 2 : 0)) + " " +
                    oneLine(a.name));
      if (j == an.act) continue;
      for (const auto& kv : a.okeys)
        for (const AnimKey& k : kv.second) out.push_back(nineLine("ax " + I(j) + " " + I(kv.first), k));
      for (const auto& kv : a.bkeys)
        for (const AnimKey& k : kv.second) out.push_back(nineLine("ay " + I(j) + " " + I(kv.first), k));
      for (const auto& kv : a.vkeys)
        for (const StepKey& k : kv.second)
          out.push_back("ai " + I(j) + " " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v));
      for (const auto& kv : a.skeys)
        for (const StepKey& k : kv.second)
          out.push_back("aj " + I(j) + " " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v));
      for (const auto& kv : a.ikeys)
        for (const StepKey& k : kv.second)
          out.push_back("ah " + I(j) + " " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v));
      for (const auto& kv : a.mkeys)
        for (const StepKey& k : kv.second)
          out.push_back("am " + I(j) + " " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v));
      for (const auto& kv : a.lkeys)
        for (const auto& lk : kv.second)
          for (const StepKey& k : lk.second)
            out.push_back("an " + I(j) + " " + I(kv.first) + " " + I(k.f) + " " + animNum(k.v) + " " + lk.first);
    }
  }
  for (int vi = 0; vi < int(m.verts.size()); ++vi) {
    const Vertex& v = m.verts[vi];
    if (v.weights.empty()) continue;
    std::string s = "aw " + I(vi + 1);
    for (const auto& kv : v.weights) s += " " + I(kv.first) + " " + animNum(kv.second);
    out.push_back(s);
  }
}

namespace {

struct Tokens {
  std::vector<std::string> t;
  explicit Tokens(const std::string& line)
  {
    size_t i = 0;
    while (i < line.size()) {
      while (i < line.size() && std::isspace((unsigned char)line[i])) ++i;
      const size_t s = i;
      while (i < line.size() && !std::isspace((unsigned char)line[i])) ++i;
      if (i > s) t.push_back(line.substr(s, i - s));
    }
  }
  // token k (1-based, as in the text): a number, or false
  bool num(size_t k, double& x) const
  {
    if (k < 1 || k > t.size()) return false;
    const char* s = t[k - 1].c_str();
    char* end = nullptr;
    x = std::strtod(s, &end);
    return end && *end == 0 && end != s && std::isfinite(x);
  }
  double numOr(size_t k, double def) const
  {
    double x;
    return num(k, x) ? x : def;
  }
  bool integer(size_t k, int& x) const
  {
    double d;
    if (!num(k, d) || d != std::floor(d) || std::abs(d) > 2e9) return false;
    x = int(d);
    return true;
  }
  std::string rest(size_t k) const
  {
    std::string s;
    for (size_t i = k; i <= t.size(); ++i) {
      if (i > k) s += " ";
      s += t[i - 1];
    }
    return s;
  }
};

Bone& boneAt(Anim& an, int i)
{
  if (int(an.bones.size()) < i) an.bones.resize(i);
  return an.bones[i - 1];
}

ExprSlot& slotAt(Anim& an, int i)
{
  while (int(an.slots.size()) < i) {
    ExprSlot s;
    s.name = "Expression " + std::to_string(an.slots.size() + 1);
    an.slots.push_back(s);
  }
  return an.slots[i - 1];
}

Action& actionAt(Anim& an, int j)
{
  if (int(an.actions.size()) < j) an.actions.resize(j);
  return an.actions[j - 1];
}

AnimKey nineOf(const Tokens& t, size_t i0)
{
  AnimKey k;
  int f = 1, ip = 2;
  t.integer(i0 - 1, f);
  if (!t.integer(i0, ip) || ip < 0 || ip > 2) ip = 2;
  k.f = f;
  k.ip = ip;
  for (int c = 0; c < 9; ++c) k.v[c] = t.numOr(i0 + 1 + c, kRestPose[c]);
  return k;
}

} // namespace

// Numbers of bones, actions and expressions a file may name (a damaged file
// with "bone 2000000000" must not ask for room for all of them).
const int kMaxAnimIndex = 100000;

// the key just added put in its place among the others (kept in frame order,
// a key on the same frame after the ones already there)
template<typename K> void placeLast(std::vector<K>& keys)
{
  if (keys.size() < 2) return;
  const auto last = keys.end() - 1;
  const auto at = std::upper_bound(keys.begin(), last, *last,
                                   [](const K& a, const K& b) { return a.f < b.f; });
  std::rotate(at, last, keys.end());
}

bool parseAnimLine(Mesh& m, const std::string& line)
{
  if (line.size() < 3 || line[2] != ' ') return false;
  const std::string tag = line.substr(0, 2);
  static const std::set<std::string> kTags{"ao", "ak", "ab", "bk", "aw", "as", "ac", "af", "aq", "av", "aa",
                                           "ax", "ay", "ai", "aj", "ag", "al", "ae", "ah", "am", "an", "aL", "ar"};
  if (!kTags.count(tag)) return false;
  const Tokens t(line);
  Anim& an = m.anim;
  int i = 0, j = 0, f = 0, id = 0;
  if (tag == "aL") {
    if (t.integer(2, i) && i > 0) an.frames = std::min(10000, i);
  }
  else if (tag == "as") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex) {
      ExprSlot& s = slotAt(an, i);
      s.w = std::max(1.0, std::min(4096.0, t.numOr(3, 8)));   // the sidebar limits
      s.h = std::max(1.0, std::min(4096.0, t.numOr(4, 8)));
      s.name = t.rest(5);
      if (s.name.empty()) s.name = "Expression " + std::to_string(i);
    }
  }
  else if (tag == "ac") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex) slotAt(an, i).cells.push_back({{t.numOr(3, 0), t.numOr(4, 0)}});
  }
  else if (tag == "af") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex) {
      slotAt(an, i);
      for (size_t k = 3; k <= t.t.size(); ++k) {
        int fi = 0;
        if (t.integer(k, fi) && fi >= 1 && fi <= int(m.faces.size())) m.faces[fi - 1].slot = i;
      }
    }
  }
  else if (tag == "aq") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex && t.integer(3, f)) {
      ExprSlot& s = slotAt(an, i);
      s.keys.push_back({f, t.numOr(4, 1)});
      placeLast(s.keys);
    }
  }
  else if (tag == "av") {
    if (t.integer(2, id) && t.integer(3, f)) {
      auto& keys = an.vis[id];
      keys.push_back({f, t.numOr(4, 1)});
      placeLast(keys);
    }
  }
  else if (tag == "aa") {
    if (t.integer(2, j) && j >= 1 && j <= kMaxAnimIndex) {
      Action& a = actionAt(an, j);
      int len = 0;
      a.len = t.integer(3, len) && len > 0 ? len : 0;
      a.name = t.rest(5);
      if (a.name.empty()) a.name = "Action";
      int fl = 0;
      t.integer(4, fl);
      if (fl % 2 == 1) an.act = j;
      a.fake = fl >= 2;
    }
  }
  else if (tag == "ax" || tag == "ay") {
    if (t.integer(2, j) && j >= 1 && j <= kMaxAnimIndex && t.integer(3, id) && t.integer(4, f)) {
      Action& a = actionAt(an, j);
      auto& keys = (tag == "ax" ? a.okeys : a.bkeys)[id];
      keys.push_back(nineOf(t, 5));
      placeLast(keys);
    }
  }
  else if (tag == "ai" || tag == "aj" || tag == "ah" || tag == "am") {
    if (t.integer(2, j) && j >= 1 && j <= kMaxAnimIndex && t.integer(3, id) && t.integer(4, f)) {
      Action& a = actionAt(an, j);
      auto& keys = (tag == "ai" ? a.vkeys : tag == "aj" ? a.skeys : tag == "am" ? a.mkeys : a.ikeys)[id];
      keys.push_back({f, t.numOr(5, 1)});
      placeLast(keys);
    }
  }
  else if (tag == "an") {
    // a layer of a material's texture sprite in a track: an j mat f shown name
    if (t.integer(2, j) && j >= 1 && j <= kMaxAnimIndex && t.integer(3, id) && id >= 1 && t.integer(4, f)) {
      const std::string name = t.rest(6);
      if (!name.empty()) {
        Action& a = actionAt(an, j);
        setStep(a.lkeys[id][name], f, t.numOr(5, 1) != 0 ? 1 : 0);
      }
    }
  }
  else if (tag == "ag" || tag == "al" || tag == "ae" || tag == "ar") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex && i <= int(an.bones.size())) {
      Bone& b = an.bones[i - 1];
      if (tag == "ar") {
        if (t.integer(3, f) && f > 0) b.flags = f & (kHidden | kNoSelect);
      }
      else if (tag == "ag" && b.hasIK) {
        int pole = -1, pl = 0;
        t.integer(3, pole);
        b.ik.pole = pole >= 0 ? pole : 0;
        b.ik.poleAngle = t.numOr(4, 0);
        b.ik.iter = t.numOr(5, 24);
        b.ik.inf = t.numOr(6, 1);
        b.ik.stretch = t.numOr(7, 0);
        t.integer(8, pl);
        b.ik.plane = pl >= 1 && pl <= 3 ? pl : 0;
      }
      else if (tag == "al") {
        int k = 0;
        if (t.integer(3, k) && k >= 1 && k <= 3) {
          IKLimit& l = b.lim[k - 1];
          l.lock = t.numOr(4, 0) == 1;
          l.on = t.numOr(5, 0) == 1;
          l.lo = t.numOr(6, -180);
          l.hi = t.numOr(7, 180);
        }
      }
      else if (tag == "ae") {
        if (t.integer(3, f)) {
          b.ikKeys.push_back({f, t.numOr(4, 1)});
          placeLast(b.ikKeys);
        }
      }
    }
  }
  else if (tag == "ao") {
    if (t.integer(2, id)) {
      AnimObj& o = an.objs[id];
      int par = -1;
      o.parent = t.integer(3, par) && par >= 0 ? par : 0;
      o.origin = {{t.numOr(4, 0), t.numOr(5, 0), t.numOr(6, 0)}};
    }
  }
  else if (tag == "ak" || tag == "bk") {
    if (t.integer(2, id) && t.integer(3, f)) {
      std::vector<AnimKey>* keys = nullptr;
      if (tag == "ak")
        keys = &an.objs[id].keys;
      else if (id >= 1 && id <= kMaxAnimIndex)
        keys = &boneAt(an, id).keys;
      if (keys) {
        keys->push_back(nineOf(t, 4));
        placeLast(*keys);
      }
    }
  }
  else if (tag == "ab") {
    if (t.integer(2, i) && i >= 1 && i <= kMaxAnimIndex) {
      Bone& b = boneAt(an, i);
      int par = -1, ikt = -1, chain = 0;
      b.parent = t.integer(3, par) && par >= 0 ? par : 0;
      b.connect = t.numOr(4, 0) == 1;
      b.deform = t.numOr(5, 1) != 0;
      b.hasIK = t.integer(6, ikt) && ikt >= 0;
      b.ik = BoneIK();
      if (b.hasIK) {
        b.ik.target = ikt;
        b.ik.chain = t.integer(7, chain) ? chain : 0;
      }
      b.head = {{t.numOr(8, 0), t.numOr(9, 0), t.numOr(10, 0)}};
      b.tail = {{t.numOr(11, 0), t.numOr(12, 1), t.numOr(13, 0)}};
      b.name = t.rest(14);
      if (b.name.empty()) b.name = "Bone";
    }
  }
  else if (tag == "aw") {
    int vi = 0;
    if (t.integer(2, vi) && vi >= 1 && vi <= int(m.verts.size())) {
      std::map<int, double> w;
      for (size_t k = 3; k + 1 <= t.t.size(); k += 2) {
        int bi = 0;
        double x;
        if (t.integer(k, bi) && t.num(k + 1, x)) w[bi] = x;
      }
      m.verts[vi - 1].weights = w;
    }
  }
  return true;
}

void fixAnim(Mesh& m)
{
  Anim& an = m.anim;
  const int nb = int(an.bones.size());
  for (Bone& b : an.bones) {
    if (b.parent && !(b.parent >= 1 && b.parent <= nb)) b.parent = 0;
    if (b.hasIK && !(b.ik.target >= 1 && b.ik.target <= nb)) {
      b.hasIK = false;
      b.ik = BoneIK();
    }
    if (b.hasIK && b.ik.pole && !(b.ik.pole >= 1 && b.ik.pole <= nb)) b.ik.pole = 0;
  }
  // a file with a loop of parents (A under B under A): the loop is cut
  for (int i = 1; i <= nb; ++i) {
    std::set<int> seen{i};
    for (int p = an.bones[i - 1].parent; p; p = an.bones[p - 1].parent)
      if (!seen.insert(p).second) {
        an.bones[i - 1].parent = 0;
        an.bones[i - 1].connect = false;
        break;
      }
  }
  std::vector<int> missing;
  for (const auto& kv : an.objs)
    if (kv.second.parent && !an.objs.count(kv.second.parent)) missing.push_back(kv.second.parent);
  for (int id : missing) an.objs[id] = AnimObj();
  for (auto& kv : an.objs) {
    std::set<int> seen{kv.first};
    for (int p = kv.second.parent; p;) {
      if (!seen.insert(p).second) {
        kv.second.parent = 0;
        break;
      }
      auto it = an.objs.find(p);
      p = it != an.objs.end() ? it->second.parent : 0;
    }
  }
  // the data of objects that have no faces any more (deleted before the file was saved)
  std::set<int> alive, dead;
  for (const Face& f : m.faces)
    if (f.obj) alive.insert(f.obj);
  for (const auto& kv : an.objs)
    if (!alive.count(kv.first)) dead.insert(kv.first);
  for (const auto& kv : an.vis)
    if (!alive.count(kv.first)) dead.insert(kv.first);
  dropObjectData(m, dead);
  for (Vertex& v : m.verts)
    for (auto it = v.weights.begin(); it != v.weights.end();)
      it = (it->first >= 1 && it->first <= nb) ? std::next(it) : v.weights.erase(it);
  for (ExprSlot& s : an.slots)
    if (s.cells.empty()) s.cells.push_back({{0, 0}});
  if (!an.actions.empty() && (an.act < 1 || an.act > int(an.actions.size()))) an.act = 1;
}

} // namespace model3d
