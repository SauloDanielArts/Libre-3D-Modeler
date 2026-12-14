// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/import.h"

#include "model3d/anim.h"
#include "model3d/uv.h"

#include <tinyxml2.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace model3d {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ===== small helpers =====

struct Bad : std::runtime_error {
  using std::runtime_error::runtime_error;
};

std::string lower(std::string s)
{
  for (char& c : s) c = char(std::tolower((unsigned char)c));
  return s;
}

std::string extOf(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  const size_t dot = path.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
  return lower(path.substr(dot + 1));
}

std::string dirOf(const std::string& path)
{
  const size_t s = path.find_last_of("/\\");
  return s == std::string::npos ? std::string() : path.substr(0, s);
}

std::string baseName(const std::string& path)
{
  const size_t s = path.find_last_of("/\\");
  return s == std::string::npos ? path : path.substr(s + 1);
}

std::string stemOf(const std::string& path)
{
  std::string b = baseName(path);
  const size_t dot = b.find_last_of('.');
  return dot == std::string::npos ? b : b.substr(0, dot);
}

bool readFile(const std::string& path, std::string& out)
{
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  out = ss.str();
  return true;
}

bool fileExists(const std::string& path)
{
  std::ifstream in(path, std::ios::binary);
  return bool(in);
}

std::string joinPath(const std::string& dir, const std::string& name)
{
  if (dir.empty()) return name;
  return dir + "/" + name;
}

bool isAbsolute(const std::string& p)
{
  return (!p.empty() && (p[0] == '/' || p[0] == '\\')) || (p.size() > 1 && p[1] == ':');
}

std::string percentDecode(const std::string& s)
{
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) &&
        std::isxdigit((unsigned char)s[i + 2])) {
      out += char(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    }
    else
      out += s[i];
  }
  return out;
}

// a texture named by the model: as written, next to the model, or in a "textures" folder
std::string findSideFile(const std::string& dir, std::string name)
{
  if (name.compare(0, 7, "file://") == 0) name = name.substr(7);
  name = percentDecode(name);
  std::vector<std::string> tries;
  if (isAbsolute(name)) tries.push_back(name);
  else tries.push_back(joinPath(dir, name));
  tries.push_back(joinPath(dir, baseName(name)));
  tries.push_back(joinPath(joinPath(dir, "textures"), baseName(name)));
  tries.push_back(joinPath(joinPath(dir, "Textures"), baseName(name)));
  for (const std::string& t : tries)
    if (fileExists(t)) return t;
  return "";
}

// an image file a material uses (each file once); -1 when it is not found
int imageFile(ImportedModel& im, const std::string& dir, const std::string& name)
{
  if (name.empty()) return -1;
  const std::string found = findSideFile(dir, name);
  if (found.empty()) {
    const std::string note = "texture not found: " + baseName(name);
    if (std::find(im.notes.begin(), im.notes.end(), note) == im.notes.end()) im.notes.push_back(note);
    return -1;
  }
  for (size_t i = 0; i < im.images.size(); ++i)
    if (im.images[i].key == found) return int(i);
  ImportedImage img;
  img.path = found;
  img.key = found;
  img.name = stemOf(found);
  im.images.push_back(img);
  return int(im.images.size()) - 1;
}

// an image embedded in the model (key: the same one is kept once)
int imageData(ImportedModel& im, const std::string& key, std::vector<unsigned char> data, const std::string& ext,
              const std::string& name)
{
  if (data.size() < 8) return -1;
  for (size_t i = 0; i < im.images.size(); ++i)
    if (im.images[i].key == key) return int(i);
  ImportedImage img;
  img.data = std::move(data);
  img.ext = ext.empty() ? std::string("png") : ext;
  img.key = key;
  img.name = name.empty() ? "Texture" : name;
  im.images.push_back(img);
  return int(im.images.size()) - 1;
}

// a material of the file (its name made unique); its number for Face::mat
int addMaterial(ImportedModel& im, Material mt, const ImportedMaps& maps)
{
  mt.name = uniqueMaterialName(im.mesh, mt.name.empty() ? std::string("Material") : mt.name);
  im.mesh.materials.push_back(mt);
  im.maps.push_back(maps);
  return int(im.mesh.materials.size());
}

double clamp01(double v) { return std::isfinite(v) ? std::max(0.0, std::min(1.0, v)) : 0.0; }

std::vector<unsigned char> base64(const std::string& s)
{
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
  };
  std::vector<unsigned char> out;
  int bits = 0, acc = 0;
  for (char c : s) {
    const int v = val(c);
    if (v < 0) continue;
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back((unsigned char)((acc >> bits) & 0xff));
    }
  }
  return out;
}

// ===== matrices (column-major, m[col * 4 + row]) =====

using Mat4 = std::array<double, 16>;

Mat4 identity()
{
  Mat4 m{};
  m[0] = m[5] = m[10] = m[15] = 1;
  return m;
}

Mat4 mul(const Mat4& a, const Mat4& b)
{
  Mat4 r{};
  for (int c = 0; c < 4; ++c)
    for (int rr = 0; rr < 4; ++rr) {
      double s = 0;
      for (int k = 0; k < 4; ++k) s += a[k * 4 + rr] * b[c * 4 + k];
      r[c * 4 + rr] = s;
    }
  return r;
}

Vec3 xformPoint(const Mat4& m, const Vec3& p)
{
  return {{m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
           m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
           m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]}};
}

double det3(const Mat4& m)
{
  return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) +
         m[8] * (m[1] * m[6] - m[5] * m[2]);
}

Mat4 translation(double x, double y, double z)
{
  Mat4 m = identity();
  m[12] = x; m[13] = y; m[14] = z;
  return m;
}

Mat4 scaling(double x, double y, double z)
{
  Mat4 m = identity();
  m[0] = x; m[5] = y; m[10] = z;
  return m;
}

// a turn of deg degrees around the axis
Mat4 rotation(double x, double y, double z, double deg)
{
  const double l = std::sqrt(x * x + y * y + z * z);
  if (l < 1e-12) return identity();
  x /= l; y /= l; z /= l;
  const double a = deg * kPi / 180, c = std::cos(a), s = std::sin(a), t = 1 - c;
  Mat4 m = identity();
  m[0] = t * x * x + c;     m[4] = t * x * y - s * z; m[8] = t * x * z + s * y;
  m[1] = t * x * y + s * z; m[5] = t * y * y + c;     m[9] = t * y * z - s * x;
  m[2] = t * x * z - s * y; m[6] = t * y * z + s * x; m[10] = t * z * z + c;
  return m;
}

Mat4 fromQuat(double x, double y, double z, double w)
{
  Mat4 m = identity();
  m[0] = 1 - 2 * (y * y + z * z); m[4] = 2 * (x * y - z * w);     m[8] = 2 * (x * z + y * w);
  m[1] = 2 * (x * y + z * w);     m[5] = 1 - 2 * (x * x + z * z); m[9] = 2 * (y * z - x * w);
  m[2] = 2 * (x * z - y * w);     m[6] = 2 * (y * z + x * w);     m[10] = 1 - 2 * (x * x + y * y);
  return m;
}

// Z up (x, y, z) -> Y up (x, z, -y)
Mat4 zUpToYUp()
{
  Mat4 m{};
  m[0] = 1;
  m[6] = -1;   // y goes to -z
  m[9] = 1;    // z goes to y
  m[15] = 1;
  return m;
}

// ===== the mesh builder: objects, joined vertices, faces =====

class Builder {
public:
  explicit Builder(ImportedModel& im) : m_im(im) { }
  ~Builder() { }

  void begin(const std::string& name, const Mat4& xf)
  {
    end();
    m_name = name;
    m_xf = xf;
    m_flip = det3(xf) < 0;
    m_weld.clear();
  }

  int vert(const Vec3& p)
  {
    const Vec3 q = xformPoint(m_xf, p);
    const auto key = std::make_tuple(std::llround(q[0] * 1e6), std::llround(q[1] * 1e6),
                                     std::llround(q[2] * 1e6));
    auto it = m_weld.find(key);
    if (it != m_weld.end()) return it->second;
    Vertex v;
    v.p = q;
    m_im.mesh.verts.push_back(v);
    const int idx = int(m_im.mesh.verts.size()) - 1;
    m_weld.emplace(key, idx);
    return idx;
  }

  // a polygon; uv is empty or one per vertex (0..1, v down)
  void face(std::vector<int> vs, std::vector<UV> uv, bool doubleSided = false)
  {
    const bool hasUV = uv.size() == vs.size();
    if (!hasUV) uv.clear();
    // drop repeated corners (joined vertices)
    std::vector<int> v2;
    std::vector<UV> uv2;
    for (size_t i = 0; i < vs.size(); ++i) {
      if (!v2.empty() && v2.back() == vs[i]) continue;
      if (std::find(v2.begin(), v2.end(), vs[i]) != v2.end()) continue;
      v2.push_back(vs[i]);
      if (hasUV) uv2.push_back(uv[i]);
    }
    if (v2.size() < 3) return;
    if (m_flip) {
      std::reverse(v2.begin(), v2.end());
      std::reverse(uv2.begin(), uv2.end());
    }
    Face f;
    f.v = v2;
    f.uv = uv2;
    f.doubleSided = doubleSided;
    f.mat = m_mat;
    if (hasUV) m_im.hasUV = true;
    m_im.mesh.faces.push_back(f);
    m_faces.push_back(int(m_im.mesh.faces.size()) - 1);
  }

  // the material of the next faces (1-based, 0: none)
  void material(int mat) { m_mat = mat; }

  void end()
  {
    if (!m_faces.empty()) newObject(m_im.mesh, m_faces, m_name.empty() ? "Object" : m_name);
    m_faces.clear();
  }

private:
  ImportedModel& m_im;
  std::string m_name;
  Mat4 m_xf = identity();
  bool m_flip = false;
  std::map<std::tuple<long long, long long, long long>, int> m_weld;
  std::vector<int> m_faces;
  int m_mat = 0;
};

// ===== skeletons: joints and their motion, turned into the editor's bones and actions =====

Mat4 inverse(const Mat4& m)
{
  // affine: the inverse of the 3 x 3 part, then of the translation
  const double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], k = m[10];
  const double A = e * k - f * h, B = -(d * k - f * g), C = d * h - e * g;
  const double det = a * A + b * B + c * C;
  if (std::abs(det) < 1e-300) return identity();
  const double id = 1 / det;
  Mat4 r = identity();
  r[0] = A * id;                  r[4] = -(b * k - c * h) * id; r[8] = (b * f - c * e) * id;
  r[1] = B * id;                  r[5] = (a * k - c * g) * id;  r[9] = -(a * f - c * d) * id;
  r[2] = C * id;                  r[6] = -(a * h - b * g) * id; r[10] = (a * e - b * d) * id;
  for (int i = 0; i < 3; ++i)
    r[12 + i] = -(r[i] * m[12] + r[4 + i] * m[13] + r[8 + i] * m[14]);
  return r;
}

Vec3 originOf(const Mat4& m) { return {{m[12], m[13], m[14]}}; }

struct SkelAction {
  std::string name;
  std::vector<std::vector<Mat4>> world;   // [frame][joint]: where each joint is
};

struct Skeleton {
  std::vector<std::string> names;
  std::vector<int> parent;                 // joint index, -1 = a root
  std::vector<Mat4> rest;                  // where each joint is when the mesh is at rest
  std::vector<SkelAction> actions;
  double fps = 24;
  std::vector<double> length;              // of each bone when the file says it (0 = unknown)
  std::map<int, std::map<int, double>> weights;   // vertex -> joint -> weight
};

double len3(const Vec3& v) { return std::sqrt(dot(v, v)); }
Vec3 minus(const Vec3& a, const Vec3& b) { return {{a[0] - b[0], a[1] - b[1], a[2] - b[2]}}; }

// the editor's channels of a bone (loc, rot, scale) for its matrix relative to its parent
Pose9 poseOf(const Mat4& L, const Vec3& head)
{
  Mat34 m;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 4; ++c) m[size_t(r * 4 + c)] = L[size_t(c * 4 + r)];
  const Vec3 q = matApply(m, head);
  const Vec3 loc = minus(q, head);
  Vec3 col[3] = {{{m[0], m[4], m[8]}}, {{m[1], m[5], m[9]}}, {{m[2], m[6], m[10]}}};
  double sc[3];
  for (int i = 0; i < 3; ++i) sc[i] = len3(col[i]);
  const double det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
                     m[2] * (m[4] * m[9] - m[5] * m[8]);
  if (det < 0) sc[0] = -sc[0];
  Mat34 R = matIdent();
  for (int c = 0; c < 3; ++c)
    for (int r = 0; r < 3; ++r) R[size_t(r * 4 + c)] = std::abs(sc[c]) > 1e-12 ? col[c][r] / sc[c] : (r == c ? 1 : 0);
  const Vec3 e = matEuler(R);
  // the channels: location X, Y, Z and scale X, Y, Z along the animation axes (Y and Z of the model swapped)
  Pose9 v{{loc[0], loc[2], loc[1], e[0], e[1], e[2], sc[0], sc[2], sc[1]}};
  for (double& x : v) x = clean(x);
  return v;
}

bool samePose(const Pose9& a, const Pose9& b, double tol)
{
  for (int i = 0; i < 9; ++i)
    if (std::abs(a[size_t(i)] - b[size_t(i)]) > (i >= 3 && i < 6 ? tol * 100 : tol)) return false;
  return true;
}

// keys of every frame, without those a straight line between their neighbours already gives
std::vector<AnimKey> reduceKeys(const std::vector<Pose9>& frames)
{
  std::vector<AnimKey> keys;
  const int n = int(frames.size());
  bool still = true;
  for (const Pose9& p : frames)
    if (!samePose(p, kRestPose, 1e-5)) still = false;
  if (still) return keys;
  int last = 0;
  auto add = [&](int i) {
    AnimKey k;
    k.f = i + 1;
    k.ip = kLinear;
    k.v = frames[size_t(i)];
    keys.push_back(k);
    last = i;
  };
  add(0);
  for (int i = 1; i + 1 < n; ++i) {
    const double t = double(i - last) / double(i + 1 - last);
    Pose9 lerp;
    for (int c = 0; c < 9; ++c)
      lerp[size_t(c)] = frames[size_t(last)][size_t(c)] + (frames[size_t(i + 1)][size_t(c)] - frames[size_t(last)][size_t(c)]) * t;
    if (!samePose(lerp, frames[size_t(i)], 1e-4)) add(i);
  }
  if (n > 1) add(n - 1);
  return keys;
}

bool endsWithEnd(const std::string& name)
{
  const std::string l = lower(name);
  return l.size() >= 4 && (l.compare(l.size() - 4, 4, "_end") == 0 || l.compare(l.size() - 4, 4, ".end") == 0);
}

// the joints become bones of the model (with the weights and the actions)
void applySkeleton(ImportedModel& im, const Skeleton& s)
{
  const int n = int(s.names.size());
  if (!n) return;
  Mesh& m = im.mesh;
  std::vector<std::vector<int>> kids(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i)
    if (s.parent[size_t(i)] >= 0) kids[size_t(s.parent[size_t(i)])].push_back(i);
  std::set<int> weighted;
  for (const auto& vw : s.weights)
    for (const auto& jw : vw.second) weighted.insert(jw.first);
  auto moves = [&](int j) {
    for (const SkelAction& a : s.actions)
      for (const auto& fr : a.world)
        for (int k = 0; k < 16; ++k)
          if (std::abs(fr[size_t(j)][size_t(k)] - s.rest[size_t(j)][size_t(k)]) > 1e-6) return true;
    return false;
  };
  // left out: the end of a chain ("Hand_end": only says where the bone before ends) and
  // the "Armature" root that the export of this program adds and never moves
  std::vector<char> drop(static_cast<size_t>(n), 0);
  for (int i = 0; i < n; ++i) {
    const bool leaf = kids[size_t(i)].empty();
    if (leaf && s.parent[size_t(i)] >= 0 && endsWithEnd(s.names[size_t(i)]) && !weighted.count(i)) drop[size_t(i)] = 1;
    bool identityRest = true;
    const Mat4 id = identity();
    for (int k = 0; k < 16; ++k)
      if (std::abs(s.rest[size_t(i)][size_t(k)] - id[size_t(k)]) > 1e-9) identityRest = false;
    if (s.parent[size_t(i)] < 0 && s.names[size_t(i)] == "Armature" && identityRest && !moves(i)) drop[size_t(i)] = 2;
  }
  // the bone of each joint (a dropped end: its parent's; the dropped root: none)
  std::vector<int> bone(static_cast<size_t>(n), -1);
  int next = 0;
  for (int i = 0; i < n; ++i)
    if (!drop[size_t(i)]) bone[size_t(i)] = next++;
  std::function<int(int)> boneOf = [&](int j) -> int {
    if (j < 0) return -1;
    if (!drop[size_t(j)]) return bone[size_t(j)];
    return drop[size_t(j)] == 1 ? boneOf(s.parent[size_t(j)]) : -1;
  };
  std::vector<Vec3> head(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) head[size_t(i)] = originOf(s.rest[size_t(i)]);
  Vec3 lo{{1e30, 1e30, 1e30}}, hi{{-1e30, -1e30, -1e30}};
  auto grow = [&](const Vec3& h) {
    for (int k = 0; k < 3; ++k) {
      lo[k] = std::min(lo[k], h[k]);
      hi[k] = std::max(hi[k], h[k]);
    }
  };
  for (const Vec3& h : head) grow(h);
  for (const Vertex& v : m.verts) grow(v.p);
  const double size = std::max(1e-3, len3(minus(hi, lo)));

  const int first = int(m.anim.bones.size());
  std::vector<int> order;
  for (int i = 0; i < n; ++i)
    if (!drop[size_t(i)]) order.push_back(i);
  for (int i : order) {
    Bone b;
    b.name = s.names[size_t(i)].empty() ? "Bone" : s.names[size_t(i)];
    b.head = head[size_t(i)];
    std::vector<int> kept, ends;
    for (int c : kids[size_t(i)]) (drop[size_t(c)] == 1 ? ends : kept).push_back(c);
    const int p = s.parent[size_t(i)];
    const Vec3 dirIn = p >= 0 && drop[size_t(p)] != 2 ? minus(head[size_t(i)], head[size_t(p)]) : Vec3{{0, 0, 0}};
    double given = size_t(i) < s.length.size() ? s.length[size_t(i)] : 0.0;
    if (given > size * 2) given = 0;   // a size that does not fit the model
    Vec3 tail = head[size_t(i)];
    if (kept.empty() && !ends.empty())
      tail = head[size_t(ends[0])];
    else if (kept.size() == 1)
      tail = head[size_t(kept[0])];
    else if (kept.size() > 1) {
      // the child that goes on in the same direction; for a root, the middle of the children
      if (len3(dirIn) > 1e-9) {
        double best = -1e30;
        for (int c : kept) {
          const Vec3 d = minus(head[size_t(c)], head[size_t(i)]);
          const double l = len3(d);
          if (l < 1e-9) continue;
          const double score = dot(d, dirIn) / (l * len3(dirIn));
          if (score > best) {
            best = score;
            tail = head[size_t(c)];
          }
        }
      }
      else {
        Vec3 sum{{0, 0, 0}};
        for (int c : kept)
          for (int k = 0; k < 3; ++k) sum[k] += head[size_t(c)][k] / double(kept.size());
        tail = sum;
      }
    }
    else if (len3(dirIn) > 1e-9) {
      const double l = given > 0 ? given : std::max(len3(dirIn) * 0.5, size * 0.02);
      for (int k = 0; k < 3; ++k) tail[k] = head[size_t(i)][k] + dirIn[k] / len3(dirIn) * l;
    }
    if (len3(minus(tail, b.head)) < size * 1e-3) {
      tail = b.head;
      tail[1] += given > 0 ? given : size * 0.1;
    }
    b.tail = tail;
    const int pb = boneOf(p);
    b.parent = pb >= 0 ? first + pb + 1 : 0;
    m.anim.bones.push_back(b);
  }
  for (int i : order) {
    Bone& b = m.anim.bones[size_t(first + bone[size_t(i)])];
    if (b.parent) b.connect = len3(minus(m.anim.bones[size_t(b.parent - 1)].tail, b.head)) < size * 1e-4;
  }
  // the weights
  for (const auto& vw : s.weights) {
    if (vw.first < 0 || vw.first >= int(m.verts.size())) continue;
    Vertex& v = m.verts[size_t(vw.first)];
    for (const auto& jw : vw.second) {
      const int b = boneOf(jw.first);
      if (b >= 0 && jw.second > 0) v.weights[first + b + 1] += jw.second;
    }
    for (auto& w : v.weights) w.second = clean(std::min(1.0, w.second));
  }
  // the actions: the motion of each bone relative to its parent, as keys
  std::vector<Action> acts;
  for (const SkelAction& sa : s.actions) {
    if (sa.world.empty()) continue;
    Action a;
    a.name = sa.name.empty() ? "Action" : sa.name;
    a.len = int(sa.world.size());
    for (int i : order) {
      const int j = i;
      std::vector<Pose9> frames;
      for (const auto& fr : sa.world) {
        const Mat4 W = mul(fr[size_t(j)], inverse(s.rest[size_t(j)]));
        Mat4 L = W;
        int pj = s.parent[size_t(j)];
        while (pj >= 0 && drop[size_t(pj)]) pj = s.parent[size_t(pj)];
        if (pj >= 0) L = mul(inverse(mul(fr[size_t(pj)], inverse(s.rest[size_t(pj)]))), W);
        frames.push_back(poseOf(L, head[size_t(j)]));
      }
      std::vector<AnimKey> keys = reduceKeys(frames);
      if (!keys.empty()) a.bkeys[first + bone[size_t(i)] + 1] = keys;
    }
    acts.push_back(a);
  }
  if (!acts.empty()) {
    m.anim.actions = acts;
    m.anim.act = 1;
    for (size_t b = 0; b < m.anim.bones.size(); ++b) {
      auto it = acts[0].bkeys.find(int(b) + 1);
      m.anim.bones[b].keys = it != acts[0].bkeys.end() ? it->second : std::vector<AnimKey>();
    }
    im.fps = s.fps;
  }
}

// ===== Wavefront OBJ =====

// a material of a .mtl file: its settings and its maps (file names)
struct MtlDef {
  Material mt;
  std::string kd, bump, ke, alpha;
  bool hasPr = false;
};

void readMtl(ImportedModel& im, const std::string& dir, const std::string& mtlName, std::map<std::string, MtlDef>& out)
{
  std::string text;
  const std::string path = findSideFile(dir, mtlName);
  if (path.empty() || !readFile(path, text)) {
    im.notes.push_back("material file not found: " + baseName(mtlName));
    return;
  }
  std::istringstream in(text);
  std::string line;
  MtlDef* cur = nullptr;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream ls(line);
    std::string key;
    ls >> key;
    key = lower(key);
    if (key == "newmtl") {
      std::string name;
      std::getline(ls >> std::ws, name);
      cur = &out[name];
      cur->mt.name = name;
      continue;
    }
    if (!cur) continue;
    // options (-s 1 1 1, -bm 0.5 ...) come first: the file name is the last word
    std::vector<std::string> words;
    std::string w;
    while (ls >> w) words.push_back(w);
    auto num = [&](size_t i, double def) { return i < words.size() ? std::atof(words[i].c_str()) : def; };
    Material& mt = cur->mt;
    if (key == "kd" && !words.empty())
      for (int k = 0; k < 3; ++k) mt.color[size_t(k)] = clamp01(num(size_t(k), num(0, 1)));
    else if (key == "d") mt.color[3] = clamp01(num(0, 1));
    else if (key == "tr") mt.color[3] = clamp01(1 - num(0, 0));
    else if (key == "ke" && !words.empty())
      for (int k = 0; k < 3; ++k) mt.emission[size_t(k)] = clamp01(num(size_t(k), num(0, 0)));
    else if (key == "pm") mt.metallic = clamp01(num(0, 0));
    else if (key == "pr") {
      mt.roughness = clamp01(num(0, 1));
      cur->hasPr = true;
    }
    else if (key == "ns" && !cur->hasPr)
      mt.roughness = clamp01(1 - std::sqrt(clamp01(num(0, 0) / 1000)));
    else if (words.empty())
      continue;
    else if (key == "map_kd") cur->kd = words.back();
    else if (key == "map_ke") cur->ke = words.back();
    else if (key == "map_d") cur->alpha = words.back();
    else if (key == "map_bump" || key == "bump" || key == "norm") {
      cur->bump = words.back();
      for (size_t i = 0; i + 1 < words.size(); ++i)
        if (words[i] == "-bm") mt.normalScale = std::max(0.0, std::min(2.0, num(i + 1, 1)));
    }
  }
}

// the material of usemtl: made the first time it is used
int objMaterial(ImportedModel& im, const std::string& dir, std::map<std::string, MtlDef>& defs,
                std::map<std::string, int>& made, const std::string& name)
{
  auto m = made.find(name);
  if (m != made.end()) return m->second;
  auto d = defs.find(name);
  if (d == defs.end()) return made[name] = 0;
  MtlDef& def = d->second;
  Material mt = def.mt;
  ImportedMaps maps;
  maps.base = imageFile(im, dir, def.kd);
  maps.normal = imageFile(im, dir, def.bump);
  maps.emission = imageFile(im, dir, def.ke);
  if (maps.base >= 0)   // the texture gives the color (the opacity stays)
    mt.color = {{1, 1, 1, mt.color[3]}};
  if (maps.emission >= 0 && mt.emission == Vec3{{0, 0, 0}}) mt.emission = {{1, 1, 1}};
  if (!def.alpha.empty() || (maps.base >= 0 && mt.color[3] >= 1)) mt.alphaMode = kAlphaClip;
  if (mt.color[3] < 1) mt.alphaMode = kAlphaBlend;
  return made[name] = addMaterial(im, mt, maps);
}

void readOBJ(const std::string& text, const std::string& dir, const std::string& stem, ImportedModel& im)
{
  std::vector<Vec3> pos;
  std::vector<UV> tex;
  std::map<std::string, MtlDef> mtls;
  std::map<std::string, int> made;
  Builder b(im);
  b.begin(stem, identity());
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream ls(line);
    std::string key;
    ls >> key;
    if (key == "v") {
      Vec3 p{{0, 0, 0}};
      ls >> p[0] >> p[1] >> p[2];
      pos.push_back(p);
    }
    else if (key == "vt") {
      UV t;
      ls >> t.u >> t.v;
      t.v = 1 - t.v;
      tex.push_back(t);
    }
    else if (key == "o" || key == "g") {
      std::string name;
      std::getline(ls >> std::ws, name);
      if (!name.empty()) b.begin(name, identity());
    }
    else if (key == "mtllib") {
      std::string name;
      std::getline(ls >> std::ws, name);
      readMtl(im, dir, name, mtls);
    }
    else if (key == "usemtl") {
      std::string name;
      std::getline(ls >> std::ws, name);
      b.material(objMaterial(im, dir, mtls, made, name));
    }
    else if (key == "f") {
      std::vector<int> vs;
      std::vector<UV> uv;
      bool allUV = true;
      std::string tok;
      while (ls >> tok) {
        const size_t s1 = tok.find('/');
        int vi = std::atoi(tok.substr(0, s1).c_str());
        vi = vi < 0 ? int(pos.size()) + vi : vi - 1;
        if (vi < 0 || vi >= int(pos.size())) throw Bad("a face uses a missing vertex");
        vs.push_back(b.vert(pos[vi]));
        int ti = 0;
        if (s1 != std::string::npos) {
          const size_t s2 = tok.find('/', s1 + 1);
          const std::string t = tok.substr(s1 + 1, s2 == std::string::npos ? std::string::npos : s2 - s1 - 1);
          if (!t.empty()) ti = std::atoi(t.c_str());
        }
        ti = ti < 0 ? int(tex.size()) + ti : ti - 1;
        if (ti >= 0 && ti < int(tex.size())) uv.push_back(tex[ti]);
        else allUV = false;
      }
      b.face(vs, allUV ? uv : std::vector<UV>());
    }
  }
  b.end();
}

// ===== STL =====

float f32le(const unsigned char* p)
{
  float f;
  std::memcpy(&f, p, 4);
  return f;
}

uint32_t u32le(const unsigned char* p)
{
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

void readSTL(const std::string& data, const std::string& stem, ImportedModel& im)
{
  Builder b(im);
  b.begin(stem, zUpToYUp());
  const auto* u = reinterpret_cast<const unsigned char*>(data.data());
  const bool binary = data.size() >= 84 && data.size() == 84 + size_t(u32le(u + 80)) * 50;
  if (binary) {
    const uint32_t n = u32le(u + 80);
    for (uint32_t i = 0; i < n; ++i) {
      const unsigned char* t = u + 84 + size_t(i) * 50 + 12;
      std::vector<int> vs;
      for (int k = 0; k < 3; ++k)
        vs.push_back(b.vert({{f32le(t + k * 12), f32le(t + k * 12 + 4), f32le(t + k * 12 + 8)}}));
      b.face(vs, {});
    }
  }
  else {
    std::istringstream in(data);
    std::string w;
    std::vector<int> vs;
    while (in >> w) {
      if (w != "vertex") continue;
      Vec3 p{{0, 0, 0}};
      in >> p[0] >> p[1] >> p[2];
      vs.push_back(b.vert(p));
      if (vs.size() == 3) {
        b.face(vs, {});
        vs.clear();
      }
    }
  }
  b.end();
}

// ===== PLY =====

struct PlyProp {
  std::string name, type, countType;
  bool list = false;
};
struct PlyElem {
  std::string name;
  size_t count = 0;
  std::vector<PlyProp> props;
};

class PlyReader {
public:
  PlyReader(const std::string& d, size_t pos, int format) : m_d(d), m_pos(pos), m_format(format)
  {
    if (format == 0) m_text.str(d.substr(pos));
  }

  double value(const std::string& type)
  {
    if (m_format == 0) {
      double v;
      if (!(m_text >> v)) throw Bad("PLY: data ends early");
      return v;
    }
    const std::string t = lower(type);
    int size = 4;
    if (t == "char" || t == "uchar" || t == "int8" || t == "uint8") size = 1;
    else if (t == "short" || t == "ushort" || t == "int16" || t == "uint16") size = 2;
    else if (t == "double" || t == "float64") size = 8;
    if (m_pos + size > m_d.size()) throw Bad("PLY: data ends early");
    unsigned char b[8];
    std::memcpy(b, m_d.data() + m_pos, size);
    m_pos += size;
    if (m_format == 2) std::reverse(b, b + size);
    if (t == "char" || t == "int8") return double(int8_t(b[0]));
    if (t == "uchar" || t == "uint8") return double(b[0]);
    if (t == "short" || t == "int16") { int16_t v; std::memcpy(&v, b, 2); return v; }
    if (t == "ushort" || t == "uint16") { uint16_t v; std::memcpy(&v, b, 2); return v; }
    if (t == "int" || t == "int32") { int32_t v; std::memcpy(&v, b, 4); return v; }
    if (t == "uint" || t == "uint32") { uint32_t v; std::memcpy(&v, b, 4); return v; }
    if (t == "float" || t == "float32") { float v; std::memcpy(&v, b, 4); return v; }
    double v;
    std::memcpy(&v, b, 8);
    return v;
  }

private:
  const std::string& m_d;
  size_t m_pos;
  int m_format;   // 0 ascii, 1 little endian, 2 big endian
  std::istringstream m_text;
};

void readPLY(const std::string& data, const std::string& stem, ImportedModel& im)
{
  const size_t endHeader = data.find("end_header");
  if (data.compare(0, 3, "ply") != 0 || endHeader == std::string::npos) throw Bad("not a PLY file");
  size_t dataPos = data.find('\n', endHeader);
  if (dataPos == std::string::npos) throw Bad("PLY: no data");
  ++dataPos;
  int format = 0;
  std::vector<PlyElem> elems;
  std::istringstream hs(data.substr(0, endHeader));
  std::string line;
  while (std::getline(hs, line)) {
    std::istringstream ls(line);
    std::string key;
    ls >> key;
    if (key == "format") {
      std::string f;
      ls >> f;
      format = f == "ascii" ? 0 : f == "binary_big_endian" ? 2 : 1;
    }
    else if (key == "element") {
      PlyElem e;
      ls >> e.name >> e.count;
      elems.push_back(e);
    }
    else if (key == "property" && !elems.empty()) {
      PlyProp p;
      ls >> p.type;
      if (p.type == "list") {
        p.list = true;
        ls >> p.countType >> p.type;
      }
      ls >> p.name;
      elems.back().props.push_back(p);
    }
  }
  // a whole number read from the file, as an int (an error when it is not one)
  auto plyInt = [](double v) -> int {
    if (!(v >= -2147483647.0 && v <= 2147483647.0)) throw Bad("PLY: a number is out of range");
    return int(v);
  };
  PlyReader r(data, dataPos, format);
  std::vector<Vec3> pos;
  std::vector<UV> vuv;
  bool vertexUV = false;
  Builder b(im);
  b.begin(stem, zUpToYUp());
  for (const PlyElem& e : elems) {
    if (e.props.empty()) continue;   // no data to read
    for (size_t i = 0; i < e.count; ++i) {
      Vec3 p{{0, 0, 0}};
      UV t;
      std::vector<int> idx;
      std::vector<double> tc;
      for (const PlyProp& pr : e.props) {
        if (pr.list) {
          const int n = plyInt(r.value(pr.countType));
          if (n < 0 || size_t(n) > data.size()) throw Bad("PLY: a list is too long");
          std::vector<double> vals;
          for (int k = 0; k < n; ++k) vals.push_back(r.value(pr.type));
          if (pr.name == "vertex_indices" || pr.name == "vertex_index")
            for (double v : vals) idx.push_back(plyInt(v));
          else if (pr.name == "texcoord")
            tc = vals;
          continue;
        }
        const double v = r.value(pr.type);
        if (e.name != "vertex") continue;
        if (pr.name == "x") p[0] = v;
        else if (pr.name == "y") p[1] = v;
        else if (pr.name == "z") p[2] = v;
        else if (pr.name == "s" || pr.name == "u" || pr.name == "texture_u" || pr.name == "texture_s") {
          t.u = v;
          vertexUV = true;
        }
        else if (pr.name == "t" || pr.name == "v" || pr.name == "texture_v" || pr.name == "texture_t")
          t.v = 1 - v;
      }
      if (e.name == "vertex") {
        pos.push_back(p);
        vuv.push_back(t);
      }
      else if (e.name == "face" && idx.size() >= 3) {
        std::vector<int> vs;
        std::vector<UV> uv;
        for (size_t k = 0; k < idx.size(); ++k) {
          if (idx[k] < 0 || idx[k] >= int(pos.size())) throw Bad("PLY: a face uses a missing vertex");
          vs.push_back(b.vert(pos[idx[k]]));
          if (tc.size() == idx.size() * 2) uv.push_back({tc[2 * k], 1 - tc[2 * k + 1]});
          else if (vertexUV) uv.push_back(vuv[idx[k]]);
        }
        b.face(vs, uv);
      }
    }
  }
  b.end();
}

// ===== JSON (for glTF) =====

struct JVal {
  enum Type { Null, Bool, Num, Str, Arr, Obj } t = Null;
  double n = 0;
  bool b = false;
  std::string s;
  std::vector<JVal> a;
  std::vector<std::pair<std::string, JVal>> o;

  const JVal& operator[](const char* k) const
  {
    for (const auto& kv : o)
      if (kv.first == k) return kv.second;
    return none();
  }
  const JVal& operator[](size_t i) const { return i < a.size() ? a[i] : none(); }
  const JVal& operator[](int i) const { return i >= 0 ? (*this)[size_t(i)] : none(); }
  bool has(const char* k) const { return &(*this)[k] != &none(); }
  double num(double def = 0) const { return t == Num ? n : def; }
  int integer(int def = -1) const
  {
    // a number out of the int range (or not finite) counts as missing
    return (t == Num && n >= -2147483647.0 && n <= 2147483647.0) ? int(n) : def;
  }
  size_t size() const { return a.size(); }
  static const JVal& none()
  {
    static const JVal v;
    return v;
  }
};

class JsonParser {
public:
  explicit JsonParser(const std::string& s) : m_s(s) { }

  JVal parse()
  {
    JVal v = value();
    return v;
  }

private:
  void ws()
  {
    while (m_i < m_s.size() && std::isspace((unsigned char)m_s[m_i])) ++m_i;
  }
  char peek()
  {
    ws();
    if (m_i >= m_s.size()) throw Bad("JSON ends early");
    return m_s[m_i];
  }
  void expect(char c)
  {
    if (peek() != c) throw Bad(std::string("JSON: expected ") + c);
    ++m_i;
  }
  std::string str()
  {
    expect('"');
    std::string out;
    while (m_i < m_s.size() && m_s[m_i] != '"') {
      char c = m_s[m_i++];
      if (c == '\\' && m_i < m_s.size()) {
        c = m_s[m_i++];
        switch (c) {
          case 'n': out += '\n'; break;
          case 't': out += '\t'; break;
          case 'r': out += '\r'; break;
          case 'b': out += '\b'; break;
          case 'f': out += '\f'; break;
          case 'u': {
            if (m_i + 4 > m_s.size()) throw Bad("JSON: bad escape");
            const unsigned cp = unsigned(std::strtoul(m_s.substr(m_i, 4).c_str(), nullptr, 16));
            m_i += 4;
            if (cp < 0x80) out += char(cp);
            else if (cp < 0x800) {
              out += char(0xc0 | (cp >> 6));
              out += char(0x80 | (cp & 0x3f));
            }
            else {
              out += char(0xe0 | (cp >> 12));
              out += char(0x80 | ((cp >> 6) & 0x3f));
              out += char(0x80 | (cp & 0x3f));
            }
            break;
          }
          default: out += c;
        }
      }
      else
        out += c;
    }
    if (m_i >= m_s.size()) throw Bad("JSON: unfinished string");
    ++m_i;
    return out;
  }
  JVal value()
  {
    if (++m_depth > 200) throw Bad("JSON: too deep");
    JVal v;
    const char c = peek();
    if (c == '{') {
      ++m_i;
      v.t = JVal::Obj;
      if (peek() == '}') ++m_i;
      else
        for (;;) {
          std::string k = str();
          expect(':');
          v.o.emplace_back(k, value());
          if (peek() == ',') { ++m_i; continue; }
          expect('}');
          break;
        }
    }
    else if (c == '[') {
      ++m_i;
      v.t = JVal::Arr;
      if (peek() == ']') ++m_i;
      else
        for (;;) {
          v.a.push_back(value());
          if (peek() == ',') { ++m_i; continue; }
          expect(']');
          break;
        }
    }
    else if (c == '"') {
      v.t = JVal::Str;
      v.s = str();
    }
    else if (m_s.compare(m_i, 4, "true") == 0) { v.t = JVal::Bool; v.b = true; m_i += 4; }
    else if (m_s.compare(m_i, 5, "false") == 0) { v.t = JVal::Bool; m_i += 5; }
    else if (m_s.compare(m_i, 4, "null") == 0) { m_i += 4; }
    else {
      char* end = nullptr;
      v.n = std::strtod(m_s.c_str() + m_i, &end);
      if (end == m_s.c_str() + m_i) throw Bad("JSON: unexpected character");
      v.t = JVal::Num;
      m_i = size_t(end - m_s.c_str());
    }
    --m_depth;
    return v;
  }

  const std::string& m_s;
  size_t m_i = 0;
  int m_depth = 0;
};

// ===== glTF 2.0 =====

class GltfReader {
public:
  GltfReader(const JVal& j, const std::string& dir, const std::string* bin, ImportedModel& im)
    : m_j(j), m_dir(dir), m_im(im), m_b(im)
  {
    const JVal& bufs = j["buffers"];
    for (size_t i = 0; i < bufs.size(); ++i) {
      const JVal& u = bufs[i]["uri"];
      std::string data;
      if (u.t != JVal::Str) {
        if (bin) data = *bin;
      }
      else if (u.s.compare(0, 5, "data:") == 0) {
        const size_t comma = u.s.find(',');
        if (comma != std::string::npos) {
          const auto bytes = base64(u.s.substr(comma + 1));
          data.assign(bytes.begin(), bytes.end());
        }
      }
      else {
        const std::string path = findSideFile(dir, u.s);
        if (path.empty() || !readFile(path, data)) throw Bad("glTF: buffer not found: " + u.s);
      }
      m_bufs.push_back(data);
    }
    // the nodes: parent and rest transform
    const JVal& nodes = j["nodes"];
    m_parent.assign(nodes.size(), -1);
    m_trs.resize(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
      const JVal& ch = nodes[i]["children"];
      for (size_t k = 0; k < ch.size(); ++k) {
        const int c = ch[k].integer();
        if (c >= 0 && c < int(nodes.size()) && c != int(i)) m_parent[size_t(c)] = int(i);
      }
      Trs& t = m_trs[i];
      const JVal& mat = nodes[i]["matrix"];
      if (mat.size() == 16) {
        t.hasMatrix = true;
        for (int k = 0; k < 16; ++k) t.matrix[size_t(k)] = mat[size_t(k)].num();
      }
      const JVal& tr = nodes[i]["translation"];
      const JVal& ro = nodes[i]["rotation"];
      const JVal& sc = nodes[i]["scale"];
      if (tr.size() == 3) t.t = {{tr[0].num(), tr[1].num(), tr[2].num()}};
      if (ro.size() == 4) t.r = {{ro[0].num(), ro[1].num(), ro[2].num(), ro[3].num(1)}};
      if (sc.size() == 3) t.s = {{sc[0].num(1), sc[1].num(1), sc[2].num(1)}};
    }
    // the joints of the skins
    const JVal& skins = j["skins"];
    for (size_t k = 0; k < skins.size(); ++k)
      for (size_t i = 0; i < skins[k]["joints"].size(); ++i) {
        const int n = skins[k]["joints"][i].integer();
        if (n >= 0 && n < int(nodes.size()) && !m_joint.count(n)) {
          m_joint[n] = int(m_joints.size());
          m_joints.push_back(n);
        }
      }
  }

  void read()
  {
    const JVal& nodes = m_j["nodes"];
    const JVal& scenes = m_j["scenes"];
    std::vector<int> roots;
    if (scenes.size()) {
      const int s = std::max(0, m_j["scene"].integer(0));
      const JVal& rn = scenes[size_t(s)]["nodes"];
      for (size_t i = 0; i < rn.size(); ++i) roots.push_back(rn[i].integer());
    }
    else {
      std::set<int> children;
      for (size_t i = 0; i < nodes.size(); ++i)
        for (size_t k = 0; k < nodes[i]["children"].size(); ++k) children.insert(nodes[i]["children"][k].integer());
      for (size_t i = 0; i < nodes.size(); ++i)
        if (!children.count(int(i))) roots.push_back(int(i));
    }
    for (int r : roots) node(r, identity(), 0);
    if (m_im.mesh.faces.empty() && !nodes.size()) {
      const JVal& meshes = m_j["meshes"];
      for (size_t i = 0; i < meshes.size(); ++i) mesh(int(i), identity(), "", -1);
    }
    m_b.end();
    // a file with only a skeleton: every node is a joint
    if (m_joints.empty() && m_im.mesh.faces.empty())
      for (size_t i = 0; i < nodes.size(); ++i) {
        m_joint[int(i)] = int(m_joints.size());
        m_joints.push_back(int(i));
      }
    skeleton();
  }

private:
  void node(int n, const Mat4& parent, int depth)
  {
    const JVal& nd = m_j["nodes"][size_t(std::max(0, n))];
    if (n < 0 || nd.t != JVal::Obj || depth > 100) return;
    // each node once: a node listed twice (or a loop) would repeat whole branches
    if (!m_visited.insert(n).second) return;
    Mat4 local = identity();
    const JVal& mat = nd["matrix"];
    if (mat.size() == 16) {
      for (int i = 0; i < 16; ++i) local[i] = mat[size_t(i)].num();
    }
    else {
      const JVal& t = nd["translation"];
      const JVal& r = nd["rotation"];
      const JVal& s = nd["scale"];
      if (t.size() == 3) local = translation(t[0].num(), t[1].num(), t[2].num());
      if (r.size() == 4) local = mul(local, fromQuat(r[0].num(), r[1].num(), r[2].num(), r[3].num(1)));
      if (s.size() == 3) local = mul(local, scaling(s[0].num(1), s[1].num(1), s[2].num(1)));
    }
    const Mat4 world = mul(parent, local);
    if (nd["mesh"].t == JVal::Num) mesh(nd["mesh"].integer(), world, nd["name"].s, nd["skin"].integer());
    const JVal& ch = nd["children"];
    for (size_t i = 0; i < ch.size(); ++i) node(ch[i].integer(), world, depth + 1);
  }

  // the values of an accessor as numbers (normalized integers become 0..1)
  std::vector<double> accessor(int idx, int& comps)
  {
    const JVal& a = m_j["accessors"][size_t(std::max(0, idx))];
    comps = 0;
    if (idx < 0 || a.t != JVal::Obj) return {};
    const std::string type = a["type"].s;
    comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 0;
    const int ct = a["componentType"].integer(5126);
    const int csize = (ct == 5120 || ct == 5121) ? 1 : (ct == 5122 || ct == 5123) ? 2 : 4;
    const size_t count = size_t(std::max(0, a["count"].integer(0)));
    if (count > 50000000) throw Bad("glTF: an accessor is too big");
    if (!a.has("bufferView") || !comps) return std::vector<double>(count * size_t(comps), 0.0);
    const JVal& bv = m_j["bufferViews"][size_t(std::max(0, a["bufferView"].integer()))];
    const int bi = bv["buffer"].integer(0);
    if (bi < 0 || bi >= int(m_bufs.size())) throw Bad("glTF: bad buffer");
    const std::string& buf = m_bufs[size_t(bi)];
    const int off1 = bv["byteOffset"].integer(0), off2 = a["byteOffset"].integer(0);
    const size_t need0 = comps * size_t(csize);
    const int strideIn = bv.has("byteStride") ? bv["byteStride"].integer(0) : comps * csize;
    if (off1 < 0 || off2 < 0 || strideIn < 0) throw Bad("glTF: bad offset");
    const size_t off = size_t(off1) + size_t(off2);
    const size_t stride = strideIn > 0 ? size_t(strideIn) : need0;
    // the last value must be inside the buffer (checked before making room)
    const size_t need = comps * size_t(csize);
    if (count && (off > buf.size() || (count - 1) > (buf.size() - off) / std::max<size_t>(stride, 1) ||
                  off + (count - 1) * stride + need > buf.size()))
      throw Bad("glTF: data out of the buffer");
    std::vector<double> out(count * size_t(comps), 0.0);
    const bool norm = a["normalized"].b;
    for (size_t i = 0; i < count; ++i)
      for (int c = 0; c < comps; ++c) {
        const size_t p = off + i * stride + size_t(c * csize);
        if (p > buf.size() || size_t(csize) > buf.size() - p) throw Bad("glTF: data out of the buffer");
        const unsigned char* q = reinterpret_cast<const unsigned char*>(buf.data()) + p;
        double v = 0;
        switch (ct) {
          case 5120: v = int8_t(q[0]); if (norm) v = std::max(-1.0, v / 127); break;
          case 5121: v = q[0]; if (norm) v /= 255; break;
          case 5122: { int16_t x; std::memcpy(&x, q, 2); v = x; if (norm) v = std::max(-1.0, v / 32767); break; }
          case 5123: { uint16_t x; std::memcpy(&x, q, 2); v = x; if (norm) v /= 65535; break; }
          case 5125: v = u32le(q); break;
          default: v = f32le(q); break;
        }
        out[i * size_t(comps) + size_t(c)] = v;
      }
    return out;
  }

  // an image of the file through a texture (each image once); -1: none
  int image(int ti)
  {
    if (ti < 0) return -1;
    const JVal& tex = m_j["textures"][ti];
    if (tex.t != JVal::Obj) return -1;
    const int src = tex["source"].integer();
    const JVal& img = m_j["images"][src];
    if (src < 0 || img.t != JVal::Obj) return -1;
    const std::string key = "gltf-image:" + std::to_string(src);
    const std::string name = !img["name"].s.empty() ? img["name"].s : "Texture " + std::to_string(src + 1);
    auto extOfMime = [](const std::string& m) { return m == "image/jpeg" ? "jpg" : "png"; };
    if (img["uri"].t == JVal::Str) {
      const std::string& u = img["uri"].s;
      if (u.compare(0, 5, "data:") == 0) {
        const size_t comma = u.find(',');
        const size_t semi = u.find(';');
        if (comma == std::string::npos) return -1;
        return imageData(m_im, key, base64(u.substr(comma + 1)),
                         extOfMime(u.substr(5, (semi == std::string::npos ? comma : semi) - 5)), name);
      }
      return imageFile(m_im, m_dir, u);
    }
    if (img.has("bufferView")) {
      const JVal& bv = m_j["bufferViews"][img["bufferView"].integer()];
      const int bi = bv["buffer"].integer(0);
      if (bi < 0 || bi >= int(m_bufs.size())) return -1;
      const size_t off = size_t(std::max(0, bv["byteOffset"].integer(0)));
      const size_t len = size_t(std::max(0, bv["byteLength"].integer(0)));
      const std::string& buf = m_bufs[size_t(bi)];
      if (off > buf.size() || len > buf.size() - off) return -1;
      return imageData(m_im, key, std::vector<unsigned char>(buf.begin() + off, buf.begin() + off + len),
                       extOfMime(img["mimeType"].s), name);
    }
    return -1;
  }

  // the material of a primitive, made once (1-based, 0: none)
  int material(int index)
  {
    const JVal& mat = m_j["materials"][index];
    if (index < 0 || mat.t != JVal::Obj) return 0;
    auto it = m_mats.find(index);
    if (it != m_mats.end()) return it->second;
    Material mt;
    mt.name = !mat["name"].s.empty() ? mat["name"].s : "Material " + std::to_string(index + 1);
    const JVal& pbr = mat["pbrMetallicRoughness"];
    const JVal& bcf = pbr["baseColorFactor"];
    if (bcf.size() == 4)
      for (size_t k = 0; k < 4; ++k) mt.color[k] = clamp01(bcf[k].num(1));
    mt.metallic = clamp01(pbr["metallicFactor"].num(1));
    mt.roughness = clamp01(pbr["roughnessFactor"].num(1));
    const JVal& ef = mat["emissiveFactor"];
    if (ef.size() == 3)
      for (size_t k = 0; k < 3; ++k) mt.emission[k] = clamp01(ef[k].num(0));
    mt.emissionStrength = std::max(0.0, std::min(1000.0, mat["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].num(1)));
    const std::string am = mat["alphaMode"].s;
    mt.alphaMode = am == "MASK" ? kAlphaClip : am == "BLEND" ? kAlphaBlend : kAlphaOpaque;
    mt.alphaCutoff = clamp01(mat["alphaCutoff"].num(0.5));
    mt.backfaceCulling = !mat["doubleSided"].b;
    mt.unlit = mat["extensions"].has("KHR_materials_unlit");
    ImportedMaps maps;
    const int bt = pbr["baseColorTexture"]["index"].integer();
    maps.base = image(bt);
    maps.normal = image(mat["normalTexture"]["index"].integer());
    mt.normalScale = std::max(0.0, std::min(2.0, mat["normalTexture"]["scale"].num(1)));
    maps.emission = image(mat["emissiveTexture"]["index"].integer());
    // the sampler of the base color: filter and wrap
    const JVal& smp = m_j["samplers"][m_j["textures"][bt]["sampler"].integer()];
    if (bt >= 0 && smp.t == JVal::Obj) {
      const int mag = smp["magFilter"].integer(9728);
      mt.linear = mag == 9729;
      const int ws = smp["wrapS"].integer(10497);
      mt.wrap = ws == 33071 ? kWrapClamp : ws == 33648 ? kWrapMirror : kWrapRepeat;
    }
    return m_mats[index] = addMaterial(m_im, mt, maps);
  }

  void mesh(int mi, const Mat4& xf, const std::string& nodeName, int skin)
  {
    const JVal& me = m_j["meshes"][size_t(std::max(0, mi))];
    if (mi < 0 || me.t != JVal::Obj) return;
    // a skinned mesh: where its joints put it at rest (the node's own transform does not count)
    const JVal& sk = m_j["skins"][size_t(std::max(0, skin))];
    const bool skinned = skin >= 0 && sk.t == JVal::Obj;
    std::vector<Mat4> jointMat;
    std::vector<int> jointOf;
    if (skinned) {
      int ic = 0;
      const std::vector<double> ibm = sk.has("inverseBindMatrices") ? accessor(sk["inverseBindMatrices"].integer(), ic)
                                                                    : std::vector<double>();
      for (size_t i = 0; i < sk["joints"].size(); ++i) {
        const int n = sk["joints"][i].integer();
        Mat4 inv = identity();
        if (ic == 16 && ibm.size() >= (i + 1) * 16)
          for (int k = 0; k < 16; ++k) inv[size_t(k)] = ibm[i * 16 + size_t(k)];
        jointMat.push_back(mul(restWorld(n), inv));
        jointOf.push_back(m_joint.count(n) ? m_joint[n] : -1);
      }
    }
    m_b.begin(!nodeName.empty() ? nodeName : !me["name"].s.empty() ? me["name"].s : "Mesh", skinned ? identity() : xf);
    const JVal& prims = me["primitives"];
    for (size_t p = 0; p < prims.size(); ++p) {
      const JVal& pr = prims[p];
      const int mode = pr["mode"].integer(4);
      if (mode < 4 || mode > 6) continue;
      int pc = 0, tc = 0, ic = 0;
      const std::vector<double> pos = accessor(pr["attributes"]["POSITION"].integer(), pc);
      if (pc != 3) continue;
      std::vector<double> uv;
      if (pr["attributes"].has("TEXCOORD_0")) uv = accessor(pr["attributes"]["TEXCOORD_0"].integer(), tc);
      const size_t nv = pos.size() / 3;
      const bool hasUV = tc == 2 && uv.size() / 2 == nv;
      std::vector<int> idx;
      if (pr.has("indices")) {
        const std::vector<double> iv = accessor(pr["indices"].integer(), ic);
        for (double v : iv) idx.push_back(v >= 0 && v <= 2147483647.0 ? int(v) : -1);
      }
      else
        for (size_t i = 0; i < nv; ++i) idx.push_back(int(i));
      const int material = pr["material"].integer();
      const bool ds = material >= 0 && m_j["materials"][material]["doubleSided"].b;
      m_b.material(this->material(material));
      std::vector<double> joints, weights;
      int jc = 0, wc = 0;
      if (skinned && pr["attributes"].has("JOINTS_0") && pr["attributes"].has("WEIGHTS_0")) {
        joints = accessor(pr["attributes"]["JOINTS_0"].integer(), jc);
        weights = accessor(pr["attributes"]["WEIGHTS_0"].integer(), wc);
        if (jc != 4 || wc != 4 || joints.size() != nv * 4 || weights.size() != nv * 4) joints.clear();
      }
      std::vector<int> local(nv, -1);
      auto vert = [&](int i) {
        if (i < 0 || size_t(i) >= nv) throw Bad("glTF: an index is out of range");
        if (local[size_t(i)] < 0) {
          Vec3 p{{pos[size_t(i) * 3], pos[size_t(i) * 3 + 1], pos[size_t(i) * 3 + 2]}};
          std::map<int, double> w;
          if (!joints.empty()) {
            Vec3 q{{0, 0, 0}};
            double sum = 0;
            for (int k = 0; k < 4; ++k) {
              const double jd = joints[size_t(i) * 4 + size_t(k)];
              const int jj = jd >= 0 && jd < 1e6 ? int(jd) : -1;
              const double ww = weights[size_t(i) * 4 + size_t(k)];
              if (ww <= 0 || jj < 0 || jj >= int(jointMat.size())) continue;
              const Vec3 a = xformPoint(jointMat[size_t(jj)], p);
              for (int c = 0; c < 3; ++c) q[c] += a[c] * ww;
              sum += ww;
              if (jointOf[size_t(jj)] >= 0) w[jointOf[size_t(jj)]] += ww;
            }
            if (sum > 1e-9) {
              for (int c = 0; c < 3; ++c) q[c] /= sum;
              p = q;
              for (auto& kv : w) kv.second /= sum;
            }
            else
              p = xformPoint(xf, p);
          }
          else if (skinned)
            p = xformPoint(xf, p);
          local[size_t(i)] = m_b.vert(p);
          for (const auto& kv : w) {
            double& d = m_skel.weights[local[size_t(i)]][kv.first];
            d = std::max(d, kv.second);
          }
        }
        return local[size_t(i)];
      };
      auto tri = [&](int a, int b, int c) {
        std::vector<UV> t;
        if (hasUV)
          for (int i : {a, b, c}) t.push_back({uv[size_t(i) * 2], uv[size_t(i) * 2 + 1]});
        m_b.face({vert(a), vert(b), vert(c)}, t, ds);
      };
      if (mode == 4)
        for (size_t i = 0; i + 2 < idx.size(); i += 3) tri(idx[i], idx[i + 1], idx[i + 2]);
      else if (mode == 5)
        for (size_t i = 0; i + 2 < idx.size(); ++i) {
          if (i % 2) tri(idx[i + 1], idx[i], idx[i + 2]);
          else tri(idx[i], idx[i + 1], idx[i + 2]);
        }
      else
        for (size_t i = 1; i + 1 < idx.size(); ++i) tri(idx[0], idx[i], idx[i + 1]);
    }
    m_b.end();
  }

  // ===== the skeleton and the animations =====

  struct Trs {
    bool hasMatrix = false;
    Mat4 matrix = identity();
    Vec3 t{{0, 0, 0}};
    std::array<double, 4> r{{0, 0, 0, 1}};
    Vec3 s{{1, 1, 1}};
  };

  static Mat4 matOf(const Trs& t)
  {
    if (t.hasMatrix) return t.matrix;
    return mul(translation(t.t[0], t.t[1], t.t[2]),
               mul(fromQuat(t.r[0], t.r[1], t.r[2], t.r[3]), scaling(t.s[0], t.s[1], t.s[2])));
  }

  Mat4 worldWith(int n, const std::vector<Trs>& trs, std::vector<Mat4>& memo, std::vector<char>& done, int depth = 0)
  {
    if (n < 0 || n >= int(trs.size()) || depth > 200) return identity();
    if (done[size_t(n)]) return memo[size_t(n)];
    const Mat4 local = matOf(trs[size_t(n)]);
    memo[size_t(n)] = m_parent[size_t(n)] >= 0 ? mul(worldWith(m_parent[size_t(n)], trs, memo, done, depth + 1), local) : local;
    done[size_t(n)] = 1;
    return memo[size_t(n)];
  }

  Mat4 restWorld(int n)
  {
    std::vector<Mat4> memo(m_trs.size());
    std::vector<char> done(m_trs.size(), 0);
    return worldWith(n, m_trs, memo, done);
  }

  // the value of a sampler at time t
  static std::vector<double> sample(const std::vector<double>& in, const std::vector<double>& out, int comps,
                                    const std::string& interp, double t)
  {
    std::vector<double> v(size_t(comps), 0.0);
    const size_t n = in.size();
    if (!n) return v;
    const bool cubic = interp == "CUBICSPLINE";
    auto at = [&](size_t k, int c) {
      const size_t i = cubic ? (k * 3 + 1) * size_t(comps) + size_t(c) : k * size_t(comps) + size_t(c);
      return i < out.size() ? out[i] : 0.0;
    };
    size_t k = 0;
    while (k + 1 < n && in[k + 1] <= t) ++k;
    if (t <= in[0] || k + 1 >= n || interp == "STEP") {
      for (int c = 0; c < comps; ++c) v[size_t(c)] = at(t <= in[0] ? 0 : k, c);
      return v;
    }
    const double u = (t - in[k]) / std::max(1e-12, in[k + 1] - in[k]);
    if (comps == 4) {
      // rotations: the shorter way
      double d = 0;
      for (int c = 0; c < 4; ++c) d += at(k, c) * at(k + 1, c);
      const double sgn = d < 0 ? -1 : 1;
      double l = 0;
      for (int c = 0; c < 4; ++c) {
        v[size_t(c)] = at(k, c) * (1 - u) + sgn * at(k + 1, c) * u;
        l += v[size_t(c)] * v[size_t(c)];
      }
      l = std::sqrt(std::max(1e-24, l));
      for (double& x : v) x /= l;
    }
    else
      for (int c = 0; c < comps; ++c) v[size_t(c)] = at(k, c) * (1 - u) + at(k + 1, c) * u;
    return v;
  }

  void skeleton()
  {
    if (m_joints.empty()) {
      if (m_j.has("animations")) m_im.notes.push_back("animations of objects were left out");
      return;
    }
    Skeleton s;
    std::vector<Mat4> memo(m_trs.size());
    std::vector<char> done(m_trs.size(), 0);
    for (int n : m_joints) {
      s.names.push_back(m_j["nodes"][size_t(n)]["name"].s.empty() ? "Bone" : m_j["nodes"][size_t(n)]["name"].s);
      int p = m_parent[size_t(n)];
      while (p >= 0 && !m_joint.count(p)) p = m_parent[size_t(p)];
      s.parent.push_back(p >= 0 ? m_joint[p] : -1);
      s.rest.push_back(worldWith(n, m_trs, memo, done));
    }
    s.weights = m_skel.weights;
    // the animations, frame by frame
    const JVal& anims = m_j["animations"];
    double step = 1e30;
    struct Chan { int node; int path; std::vector<double> in, out; int comps; std::string interp; };
    std::vector<std::vector<Chan>> all;
    for (size_t a = 0; a < anims.size(); ++a) {
      std::vector<Chan> chans;
      const JVal& samplers = anims[a]["samplers"];
      const JVal& channels = anims[a]["channels"];
      for (size_t c = 0; c < channels.size(); ++c) {
        const std::string path = channels[c]["target"]["path"].s;
        const int pi = path == "translation" ? 0 : path == "rotation" ? 1 : path == "scale" ? 2 : -1;
        const int node = channels[c]["target"]["node"].integer();
        const JVal& sm = samplers[size_t(std::max(0, channels[c]["sampler"].integer()))];
        if (pi < 0 || node < 0 || node >= int(m_trs.size()) || sm.t != JVal::Obj) continue;
        Chan ch;
        ch.node = node;
        ch.path = pi;
        int ic = 0, oc = 0;
        ch.in = accessor(sm["input"].integer(), ic);
        ch.out = accessor(sm["output"].integer(), oc);
        ch.comps = oc;
        ch.interp = sm["interpolation"].s.empty() ? "LINEAR" : sm["interpolation"].s;
        if (ch.in.empty() || oc != (pi == 1 ? 4 : 3)) continue;
        for (size_t k = 1; k < ch.in.size(); ++k)
          if (ch.in[k] - ch.in[k - 1] > 1e-4) step = std::min(step, ch.in[k] - ch.in[k - 1]);
        chans.push_back(ch);
      }
      all.push_back(chans);
    }
    s.fps = step < 1e29 ? std::max(1.0, std::min(120.0, std::round(1 / step))) : 24;
    for (size_t a = 0; a < all.size(); ++a) {
      double end = 0;
      for (const Chan& c : all[a]) end = std::max(end, c.in.back());
      if (all[a].empty()) continue;
      const int frames = std::max(2, int(std::lround(end * s.fps)) + 1);
      SkelAction sa;
      sa.name = anims[a]["name"].s.empty() ? "Action" : anims[a]["name"].s;
      if (frames > 20000) throw Bad("glTF: an animation is too long");
      for (int f = 0; f < frames; ++f) {
        const double t = f / s.fps;
        std::vector<Trs> trs = m_trs;
        for (const Chan& c : all[a]) {
          const std::vector<double> v = sample(c.in, c.out, c.comps, c.interp, t);
          Trs& x = trs[size_t(c.node)];
          if (x.hasMatrix) {
            // a node with a matrix that is also animated: its parts are animated alone
            x.hasMatrix = false;
          }
          if (c.path == 0) x.t = {{v[0], v[1], v[2]}};
          else if (c.path == 1) x.r = {{v[0], v[1], v[2], v[3]}};
          else x.s = {{v[0], v[1], v[2]}};
        }
        std::vector<Mat4> mm(trs.size());
        std::vector<char> dd(trs.size(), 0);
        std::vector<Mat4> fr;
        for (int n : m_joints) fr.push_back(worldWith(n, trs, mm, dd));
        sa.world.push_back(fr);
      }
      s.actions.push_back(sa);
    }
    applySkeleton(m_im, s);
  }

  const JVal& m_j;
  std::string m_dir;
  ImportedModel& m_im;
  Builder m_b;
  std::vector<std::string> m_bufs;
  std::map<int, int> m_mats;   // glTF material -> Mesh::materials number
  std::vector<int> m_parent;
  std::vector<Trs> m_trs;
  std::vector<int> m_joints;          // the joint nodes, in order
  std::set<int> m_visited;            // the nodes read
  std::map<int, int> m_joint;         // node -> joint index
  Skeleton m_skel;                    // the weights, while reading the meshes
};

void readGLTF(const std::string& json, const std::string* bin, const std::string& dir, ImportedModel& im)
{
  JsonParser p(json);
  const JVal j = p.parse();
  if (j.t != JVal::Obj || !j.has("asset")) throw Bad("not a glTF file");
  const std::string ver = j["asset"]["version"].s;
  if (!ver.empty() && ver[0] == '1') throw Bad("glTF 1.0 is not supported (only 2.0)");
  GltfReader r(j, dir, bin, im);
  r.read();
}

void readGLB(const std::string& d, const std::string& dir, ImportedModel& im)
{
  const auto* u = reinterpret_cast<const unsigned char*>(d.data());
  if (d.size() < 20 || d.compare(0, 4, "glTF") != 0) throw Bad("not a GLB file");
  std::string json, bin;
  bool hasBin = false;
  size_t p = 12;
  while (p + 8 <= d.size()) {
    const uint32_t len = u32le(u + p), type = u32le(u + p + 4);
    if (p + 8 + len > d.size()) throw Bad("GLB: a chunk is cut");
    if (type == 0x4E4F534A) json = d.substr(p + 8, len);
    else if (type == 0x004E4942) {
      bin = d.substr(p + 8, len);
      hasBin = true;
    }
    p += 8 + len;
  }
  if (json.empty()) throw Bad("GLB: no JSON");
  readGLTF(json, hasBin ? &bin : nullptr, dir, im);
}

// ===== FBX (binary and text) =====

struct FbxProp {
  char t = 0;
  double d = 0;
  long long i = 0;
  std::string s;
  std::vector<double> a;
};

struct FbxNode {
  std::string name;
  std::vector<FbxProp> p;
  std::vector<FbxNode> c;

  const FbxNode* find(const char* n) const
  {
    for (const FbxNode& k : c)
      if (k.name == n) return &k;
    return nullptr;
  }
};

// a number as a whole number (0 when it does not fit, or is not a number)
long long toInt64(double d)
{
  return (d > -9.2e18 && d < 9.2e18) ? (long long)d : 0;
}

class FbxBinary {
public:
  explicit FbxBinary(const std::string& d) : m_d(d), m_u(reinterpret_cast<const unsigned char*>(d.data())) { }

  void read(FbxNode& root)
  {
    if (m_d.size() < 27) throw Bad("FBX: too short");
    m_big = u32le(m_u + 23) >= 7500;
    m_pos = 27;
    while (m_pos < m_d.size()) {
      FbxNode n;
      if (!node(n, 0)) break;
      root.c.push_back(std::move(n));
    }
  }

private:
  void need(size_t n)
  {
    if (m_pos + n > m_d.size()) throw Bad("FBX: the file is cut");
  }
  uint64_t off()
  {
    if (m_big) {
      need(8);
      uint64_t v = u32le(m_u + m_pos) | (uint64_t(u32le(m_u + m_pos + 4)) << 32);
      m_pos += 8;
      return v;
    }
    need(4);
    const uint32_t v = u32le(m_u + m_pos);
    m_pos += 4;
    return v;
  }
  template<typename T> T get()
  {
    need(sizeof(T));
    T v;
    std::memcpy(&v, m_u + m_pos, sizeof(T));
    m_pos += sizeof(T);
    return v;
  }

  bool node(FbxNode& n, int depth)
  {
    if (depth > 64) throw Bad("FBX: too deep");
    const uint64_t end = off();
    const uint64_t numProps = off();
    off();   // property list length
    need(1);
    const int nameLen = m_u[m_pos++];
    if (end == 0) return false;   // the null record that closes a list
    if (end > m_d.size() || end < m_pos) throw Bad("FBX: bad node");
    need(size_t(nameLen));
    n.name = m_d.substr(m_pos, size_t(nameLen));
    m_pos += size_t(nameLen);
    for (uint64_t i = 0; i < numProps; ++i) n.p.push_back(prop());
    while (m_pos < end) {
      FbxNode k;
      if (!node(k, depth + 1)) break;
      n.c.push_back(std::move(k));
    }
    if (m_pos > end) throw Bad("FBX: bad node");   // never back: it would read forever
    m_pos = size_t(end);
    return true;
  }

  FbxProp prop()
  {
    FbxProp p;
    need(1);
    p.t = char(m_u[m_pos++]);
    switch (p.t) {
      case 'Y': p.i = get<int16_t>(); p.d = double(p.i); break;
      case 'C': p.i = get<uint8_t>(); p.d = double(p.i); break;
      case 'I': p.i = get<int32_t>(); p.d = double(p.i); break;
      case 'F': p.d = get<float>(); p.i = toInt64(p.d); break;
      case 'D': p.d = get<double>(); p.i = toInt64(p.d); break;
      case 'L': p.i = get<int64_t>(); p.d = double(p.i); break;
      case 'S':
      case 'R': {
        const uint32_t len = get<uint32_t>();
        need(len);
        p.s = m_d.substr(m_pos, len);
        m_pos += len;
        break;
      }
      case 'f': case 'd': case 'l': case 'i': case 'b': {
        const uint32_t count = get<uint32_t>(), enc = get<uint32_t>(), clen = get<uint32_t>();
        const size_t esize = (p.t == 'd' || p.t == 'l') ? 8 : p.t == 'b' ? 1 : 4;
        if (count > (1u << 28)) throw Bad("FBX: array too big");
        need(clen);
        // zlib packs 1032:1 at most: a bigger array cannot be in the file
        if (enc == 1 ? size_t(count) * esize > size_t(clen) * 1032 + 64 : size_t(count) * esize != clen)
          throw Bad("FBX: bad array");
        std::vector<unsigned char> raw(size_t(count) * esize);
        if (enc == 1) {
          uLongf dl = uLongf(raw.size());
          if (uncompress(raw.data(), &dl, m_u + m_pos, uLong(clen)) != Z_OK || dl != raw.size())
            throw Bad("FBX: bad compressed array");
        }
        else {
          if (clen != raw.size()) throw Bad("FBX: bad array");
          if (!raw.empty()) std::memcpy(raw.data(), m_u + m_pos, raw.size());
        }
        m_pos += clen;
        p.a.resize(count);
        for (uint32_t k = 0; k < count; ++k) {
          const unsigned char* q = raw.data() + size_t(k) * esize;
          switch (p.t) {
            case 'f': { float v; std::memcpy(&v, q, 4); p.a[k] = v; break; }
            case 'd': { double v; std::memcpy(&v, q, 8); p.a[k] = v; break; }
            case 'l': { int64_t v; std::memcpy(&v, q, 8); p.a[k] = double(v); break; }
            case 'i': { int32_t v; std::memcpy(&v, q, 4); p.a[k] = v; break; }
            default: p.a[k] = q[0]; break;
          }
        }
        break;
      }
      default: throw Bad(std::string("FBX: unknown property type ") + p.t);
    }
    return p;
  }

  const std::string& m_d;
  const unsigned char* m_u;
  size_t m_pos = 0;
  bool m_big = false;
};

class FbxText {
public:
  explicit FbxText(const std::string& s) : m_s(s) { }

  void read(FbxNode& root)
  {
    while (true) {
      skip();
      if (m_i >= m_s.size()) break;
      FbxNode n;
      if (!node(n, 0)) break;
      root.c.push_back(std::move(n));
    }
  }

private:
  void skip()
  {
    while (m_i < m_s.size()) {
      const char c = m_s[m_i];
      if (c == ';') {
        while (m_i < m_s.size() && m_s[m_i] != '\n') ++m_i;
      }
      else if (std::isspace((unsigned char)c))
        ++m_i;
      else
        break;
    }
  }
  bool word(std::string& w)
  {
    skip();
    const size_t b = m_i;
    while (m_i < m_s.size() && (std::isalnum((unsigned char)m_s[m_i]) || m_s[m_i] == '_' || m_s[m_i] == '|' ||
                                m_s[m_i] == '-' || m_s[m_i] == '.' || m_s[m_i] == '+'))
      ++m_i;
    w = m_s.substr(b, m_i - b);
    return !w.empty();
  }

  // Name: values { children }
  bool node(FbxNode& n, int depth)
  {
    if (depth > 64) throw Bad("FBX: too deep");
    skip();
    if (m_i < m_s.size() && m_s[m_i] == '}') return false;
    if (!word(n.name) || m_i >= m_s.size() || m_s[m_i] != ':') throw Bad("FBX: bad text near " + n.name);
    ++m_i;
    // values, separated by commas, on the same line (or continued after a comma)
    for (;;) {
      size_t j = m_i;
      while (j < m_s.size() && (m_s[j] == ' ' || m_s[j] == '\t' || m_s[j] == '\r')) ++j;
      if (j >= m_s.size() || m_s[j] == '\n' || m_s[j] == '{' || m_s[j] == ';' || m_s[j] == '}') {
        m_i = j;
        break;
      }
      m_i = j;
      FbxProp p;
      const char c = m_s[m_i];
      if (c == '"') {
        const size_t e = m_s.find('"', m_i + 1);
        if (e == std::string::npos) throw Bad("FBX: unfinished string");
        p.t = 'S';
        p.s = m_s.substr(m_i + 1, e - m_i - 1);
        m_i = e + 1;
      }
      else if (c == '*') {
        ++m_i;
        p.t = '*';
        p.i = std::strtoll(m_s.c_str() + m_i, nullptr, 10);
        while (m_i < m_s.size() && std::isdigit((unsigned char)m_s[m_i])) ++m_i;
      }
      else if ((c == '-' || c == '+' || c == '.' || std::isdigit((unsigned char)c)) &&
               [&] { char* t = nullptr; std::strtod(m_s.c_str() + m_i, &t); return t != m_s.c_str() + m_i; }()) {
        char* e = nullptr;
        p.d = std::strtod(m_s.c_str() + m_i, &e);
        const std::string tok = m_s.substr(m_i, size_t(e - (m_s.c_str() + m_i)));
        p.t = tok.find_first_of(".eE") == std::string::npos ? 'L' : 'D';
        p.i = p.t == 'L' ? std::strtoll(tok.c_str(), nullptr, 10) : toInt64(p.d);
        m_i = size_t(e - m_s.c_str());
      }
      else {
        std::string w;
        if (!word(w)) throw Bad("FBX: unexpected character");
        p.t = 'S';
        p.s = w;
      }
      n.p.push_back(p);
      skip0();
      if (m_i < m_s.size() && m_s[m_i] == ',') {
        ++m_i;
        skip();   // a comma continues on the next line
        continue;
      }
    }
    skip();
    if (m_i < m_s.size() && m_s[m_i] == '{') {
      ++m_i;
      for (;;) {
        skip();
        if (m_i >= m_s.size()) throw Bad("FBX: missing }");
        if (m_s[m_i] == '}') {
          ++m_i;
          break;
        }
        FbxNode k;
        if (!node(k, depth + 1)) continue;
        n.c.push_back(std::move(k));
      }
    }
    // an array: "*N { a: values }" becomes one array value
    if (n.p.size() == 1 && n.p[0].t == '*') {
      FbxProp arr;
      arr.t = 'd';
      if (const FbxNode* a = n.find("a"))
        for (const FbxProp& v : a->p) arr.a.push_back(v.d);
      n.p[0] = arr;
      n.c.clear();
    }
    return true;
  }
  void skip0()
  {
    while (m_i < m_s.size() && (m_s[m_i] == ' ' || m_s[m_i] == '\t' || m_s[m_i] == '\r')) ++m_i;
  }

  const std::string& m_s;
  size_t m_i = 0;
};

// "Cube\0\x01Model" (binary) or "Model::Cube" (text) -> "Cube"
std::string fbxName(const std::string& s)
{
  const size_t z = s.find(std::string("\0\x01", 2));
  if (z != std::string::npos) return s.substr(0, z);
  const size_t c = s.find("::");
  if (c != std::string::npos) return s.substr(c + 2);
  return s;
}

const FbxNode* fbxProperty(const FbxNode& n, const char* name)
{
  const FbxNode* p70 = n.find("Properties70");
  if (!p70) return nullptr;
  for (const FbxNode& p : p70->c)
    if (p.name == "P" && !p.p.empty() && p.p[0].s == name) return &p;
  return nullptr;
}

bool fbxVec(const FbxNode& n, const char* name, double& x, double& y, double& z)
{
  const FbxNode* p = fbxProperty(n, name);
  if (!p || p->p.size() < 7) return false;
  x = p->p[4].d; y = p->p[5].d; z = p->p[6].d;
  return true;
}

double fbxNum(const FbxNode* gs, const char* name, double def)
{
  const FbxNode* p = gs ? fbxProperty(*gs, name) : nullptr;
  return p && p->p.size() >= 5 ? p->p[4].d : def;
}

const std::vector<double>* fbxArray(const FbxNode& n, const char* name)
{
  const FbxNode* k = n.find(name);
  return k && !k->p.empty() ? &k->p[0].a : nullptr;
}

std::string fbxString(const FbxNode& n, const char* name)
{
  const FbxNode* k = n.find(name);
  return k && !k->p.empty() ? k->p[0].s : std::string();
}

// the rotation of FBX angles in degrees, X then Y then Z (the default order)
Mat4 fbxEuler(const Vec3& r)
{
  return mul(rotation(0, 0, 1, r[2]), mul(rotation(0, 1, 0, r[1]), rotation(1, 0, 0, r[0])));
}

Vec3 fbxVecOr(const FbxNode& n, const char* name, const Vec3& def)
{
  double x, y, z;
  return fbxVec(n, name, x, y, z) ? Vec3{{x, y, z}} : def;
}

// a model's transform relative to its parent, with optional animated T, R, S
Mat4 fbxLocal(const FbxNode& m, const Vec3* T, const Vec3* R, const Vec3* S)
{
  const Vec3 zero{{0, 0, 0}}, one{{1, 1, 1}};
  const Vec3 t = T ? *T : fbxVecOr(m, "Lcl Translation", zero);
  const Vec3 r = R ? *R : fbxVecOr(m, "Lcl Rotation", zero);
  const Vec3 sc = S ? *S : fbxVecOr(m, "Lcl Scaling", one);
  const Vec3 roff = fbxVecOr(m, "RotationOffset", zero), rp = fbxVecOr(m, "RotationPivot", zero);
  const Vec3 soff = fbxVecOr(m, "ScalingOffset", zero), sp = fbxVecOr(m, "ScalingPivot", zero);
  const Vec3 pre = fbxVecOr(m, "PreRotation", zero), post = fbxVecOr(m, "PostRotation", zero);
  Mat4 l = translation(t[0], t[1], t[2]);
  l = mul(l, translation(roff[0], roff[1], roff[2]));
  l = mul(l, translation(rp[0], rp[1], rp[2]));
  l = mul(l, fbxEuler(pre));
  l = mul(l, fbxEuler(r));
  l = mul(l, inverse(fbxEuler(post)));
  l = mul(l, translation(-rp[0], -rp[1], -rp[2]));
  l = mul(l, translation(soff[0], soff[1], soff[2]));
  l = mul(l, translation(sp[0], sp[1], sp[2]));
  l = mul(l, scaling(sc[0], sc[1], sc[2]));
  l = mul(l, translation(-sp[0], -sp[1], -sp[2]));
  return l;
}

Mat4 fbxMatrix(const std::vector<double>* a)
{
  Mat4 m = identity();
  if (a && a->size() == 16)
    for (int k = 0; k < 16; ++k) m[size_t(k)] = (*a)[size_t(k)];
  return m;
}

// frames per second of the file's time mode
double fbxFps(const FbxNode* gs)
{
  const int mode = int(fbxNum(gs, "TimeMode", 0));
  static const double rates[] = {24, 120, 100, 60, 50, 48, 30, 30, 29.97, 25, 30, 24, 1000, 23.976, 0, 96, 72, 59.94};
  if (mode == 14) {
    const double c = fbxNum(gs, "CustomFrameRate", 24);
    return c > 0 ? c : 24;
  }
  return mode > 0 && mode < 18 ? rates[mode] : 24;
}

void readFBX(const std::string& data, const std::string& dir, ImportedModel& im)
{
  FbxNode root;
  if (data.compare(0, 18, "Kaydara FBX Binary") == 0) FbxBinary(data).read(root);
  else FbxText(data).read(root);
  const FbxNode* objects = root.find("Objects");
  if (!objects) throw Bad("FBX: no objects");

  std::map<long long, const FbxNode*> byId;
  for (const FbxNode& o : objects->c)
    if (!o.p.empty()) byId[o.p[0].i] = &o;
  struct Link { long long child, parent; std::string prop; };
  std::vector<Link> links;
  if (const FbxNode* cs = root.find("Connections"))
    for (const FbxNode& c : cs->c)
      if (c.name == "C" && c.p.size() >= 3)
        links.push_back({c.p[1].i, c.p[2].i, c.p.size() >= 4 ? c.p[3].s : std::string()});
  auto kind = [&](long long id) -> std::string {
    auto it = byId.find(id);
    return it == byId.end() ? std::string() : it->second->name;
  };
  auto subKind = [&](long long id) -> std::string {
    auto it = byId.find(id);
    return it == byId.end() || it->second->p.size() < 3 ? std::string() : it->second->p[2].s;
  };
  std::map<long long, long long> parentModel;
  for (const Link& l : links)
    if (l.prop.empty() && kind(l.child) == "Model" && kind(l.parent) == "Model") parentModel[l.child] = l.parent;

  // the axes and the unit of the file
  const FbxNode* gs = root.find("GlobalSettings");
  const int up = int(fbxNum(gs, "UpAxis", 1)), front = int(fbxNum(gs, "FrontAxis", 2)),
            coord = int(fbxNum(gs, "CoordAxis", 0));
  const double upS = fbxNum(gs, "UpAxisSign", 1), frontS = fbxNum(gs, "FrontAxisSign", 1),
               coordS = fbxNum(gs, "CoordAxisSign", 1);
  const double unit = fbxNum(gs, "UnitScaleFactor", 1) / 100;   // to meters
  Mat4 conv{};
  conv[15] = 1;
  if (up >= 0 && up < 3 && front >= 0 && front < 3 && coord >= 0 && coord < 3 && up != front && up != coord &&
      front != coord) {
    conv[size_t(coord) * 4 + 0] = coordS < 0 ? -1 : 1;
    conv[size_t(up) * 4 + 1] = upS < 0 ? -1 : 1;
    conv[size_t(front) * 4 + 2] = frontS < 0 ? -1 : 1;
  }
  else
    conv = identity();
  conv = mul(scaling(unit, unit, unit), conv);

  // the world matrix of a model at rest, or with animated values
  struct Anim3 { const Vec3* t = nullptr; const Vec3* r = nullptr; const Vec3* s = nullptr; };
  std::function<Mat4(long long, const std::map<long long, Anim3>*, int)> world =
    [&](long long id, const std::map<long long, Anim3>* anim, int depth) -> Mat4 {
      auto it = byId.find(id);
      if (it == byId.end() || depth > 128) return identity();
      Anim3 a;
      if (anim) {
        auto ai = anim->find(id);
        if (ai != anim->end()) a = ai->second;
      }
      const Mat4 local = fbxLocal(*it->second, a.t, a.r, a.s);
      auto p = parentModel.find(id);
      return p != parentModel.end() ? mul(world(p->second, anim, depth + 1), local) : local;
    };

  // the bones: limb nodes and every model a skin cluster follows
  std::vector<long long> joints;
  std::map<long long, int> jointOf;
  auto addJoint = [&](long long id) {
    if (!jointOf.count(id) && kind(id) == "Model") {
      jointOf[id] = int(joints.size());
      joints.push_back(id);
    }
  };
  for (const FbxNode& o : objects->c)
    if (o.name == "Model" && o.p.size() > 2 && o.p[2].s == "LimbNode") addJoint(o.p[0].i);
  std::map<long long, Mat4> bindOf;   // model -> where it was when the skin was bound
  for (const Link& l : links)
    if (subKind(l.parent) == "Cluster" && kind(l.child) == "Model") {
      addJoint(l.child);
      bindOf[l.child] = fbxMatrix(fbxArray(*byId[l.parent], "TransformLink"));
    }
  // ...or the bind pose
  for (const FbxNode& o : objects->c)
    if (o.name == "Pose" && o.p.size() > 2 && o.p[2].s == "BindPose")
      for (const FbxNode& pn : o.c)
        if (pn.name == "PoseNode") {
          const FbxNode* nd = pn.find("Node");
          const std::vector<double>* mat = fbxArray(pn, "Matrix");
          if (nd && !nd->p.empty() && mat && !bindOf.count(nd->p[0].i)) bindOf[nd->p[0].i] = fbxMatrix(mat);
        }
  // joints in parent order (a parent before its children)
  std::sort(joints.begin(), joints.end(), [&](long long a, long long b) {
    auto depth = [&](long long id) {
      int d = 0;
      for (auto p = parentModel.find(id); p != parentModel.end() && d < 128; p = parentModel.find(p->second)) ++d;
      return d;
    };
    const int da = depth(a), db = depth(b);
    return da != db ? da < db : a < b;
  });
  jointOf.clear();
  for (size_t i = 0; i < joints.size(); ++i) jointOf[joints[i]] = int(i);

  Skeleton skel;
  skel.fps = fbxFps(gs);

  // the image of a texture: embedded in its Video, or its file (each once)
  auto fbxImage = [&](long long texId) -> int {
    const FbxNode* tex = byId[texId];
    if (!tex) return -1;
    for (const Link& l : links)
      if (l.parent == texId && kind(l.child) == "Video") {
        const FbxNode* v = byId[l.child];
        if (const FbxNode* content = v->find("Content"))
          if (!content->p.empty() && content->p[0].s.size() > 8) {
            std::string f = fbxString(*v, "RelativeFilename");
            if (f.empty()) f = fbxString(*v, "Filename");
            const std::string name = !f.empty() ? stemOf(baseName(f)) : tex->p.size() > 1 ? fbxName(tex->p[1].s) : "Texture";
            return imageData(im, "fbx-video:" + std::to_string(l.child),
                             std::vector<unsigned char>(content->p[0].s.begin(), content->p[0].s.end()),
                             extOf(f).empty() ? "png" : extOf(f), name);
          }
      }
    std::string f = fbxString(*tex, "RelativeFilename");
    if (f.empty()) f = fbxString(*tex, "FileName");
    return imageFile(im, dir, f);
  };
  // a material: its colors and its textures (made once)
  std::map<long long, int> matOf;
  auto fbxMaterial = [&](long long id) -> int {
    auto it = matOf.find(id);
    if (it != matOf.end()) return it->second;
    const FbxNode* mn = byId[id];
    Material mt;
    mt.name = mn->p.size() > 1 ? fbxName(mn->p[1].s) : std::string("Material");
    double r, g, bl;
    if (fbxVec(*mn, "DiffuseColor", r, g, bl) || fbxVec(*mn, "Diffuse", r, g, bl))
      mt.color = {{clamp01(r), clamp01(g), clamp01(bl), 1}};
    const double op = fbxNum(mn, "Opacity", -1);
    if (op >= 0) mt.color[3] = clamp01(op);
    else if (fbxProperty(*mn, "TransparencyFactor")) mt.color[3] = clamp01(1 - fbxNum(mn, "TransparencyFactor", 0));
    if (fbxVec(*mn, "EmissiveColor", r, g, bl)) {
      const double f = fbxNum(mn, "EmissiveFactor", 1);
      mt.emission = {{clamp01(r * f), clamp01(g * f), clamp01(bl * f)}};
    }
    if (fbxProperty(*mn, "ShininessExponent"))
      mt.roughness = clamp01(1 - std::sqrt(clamp01(fbxNum(mn, "ShininessExponent", 0) / 100)));
    ImportedMaps maps;
    for (const Link& l : links) {
      if (l.parent != id || kind(l.child) != "Texture") continue;
      const std::string& pr = l.prop;
      int* slot = pr == "DiffuseColor" || pr == "Maps|base_color" || pr == "Diffuse" ? &maps.base
                  : pr == "NormalMap" || pr == "Bump" || pr == "Maps|normal" ? &maps.normal
                  : pr == "EmissiveColor" || pr == "Maps|emission" ? &maps.emission : nullptr;
      if (slot && *slot < 0) *slot = fbxImage(l.child);
    }
    if (maps.base >= 0) {
      mt.color = {{1, 1, 1, mt.color[3]}};
      if (mt.color[3] >= 1) mt.alphaMode = kAlphaClip;
    }
    if (mt.color[3] < 1) mt.alphaMode = kAlphaBlend;
    if (maps.emission >= 0 && mt.emission == Vec3{{0, 0, 0}}) mt.emission = {{1, 1, 1}};
    return matOf[id] = addMaterial(im, mt, maps);
  };

  Builder b(im);
  for (const FbxNode& g : objects->c) {
    if (g.name != "Geometry" || g.p.size() < 3 || g.p[2].s != "Mesh") continue;
    const std::vector<double>* verts = fbxArray(g, "Vertices");
    const std::vector<double>* polys = fbxArray(g, "PolygonVertexIndex");
    if (!verts || !polys) continue;
    // its UVs
    const std::vector<double>* uvs = nullptr;
    const std::vector<double>* uvIdx = nullptr;
    bool byPolyVert = true, indexed = false;
    if (const FbxNode* luv = g.find("LayerElementUV")) {
      uvs = fbxArray(*luv, "UV");
      uvIdx = fbxArray(*luv, "UVIndex");
      byPolyVert = fbxString(*luv, "MappingInformationType") == "ByPolygonVertex";
      indexed = fbxString(*luv, "ReferenceInformationType") == "IndexToDirect";
    }
    // its weights: control point -> joint -> weight
    std::map<int, std::map<int, double>> cpWeights;
    for (const Link& sl : links)
      if (sl.parent == g.p[0].i && subKind(sl.child) == "Skin")
        for (const Link& cl : links)
          if (cl.parent == sl.child && subKind(cl.child) == "Cluster") {
            const FbxNode* cluster = byId[cl.child];
            long long bone = 0;
            for (const Link& bl : links)
              if (bl.parent == cl.child && kind(bl.child) == "Model") bone = bl.child;
            const std::vector<double>* idx = fbxArray(*cluster, "Indexes");
            const std::vector<double>* w = fbxArray(*cluster, "Weights");
            if (!bone || !idx || !w || !jointOf.count(bone)) continue;
            for (size_t k = 0; k < idx->size() && k < w->size(); ++k)
              cpWeights[int((*idx)[k])][jointOf[bone]] += (*w)[k];
          }
    // the models that use it (none: the geometry alone)
    std::vector<long long> models;
    for (const Link& l : links)
      if (l.child == g.p[0].i && kind(l.parent) == "Model") models.push_back(l.parent);
    if (models.empty()) models.push_back(0);
    for (long long mid : models) {
      const auto mit = byId.find(mid);
      const std::string name = mit != byId.end() && mit->second->p.size() > 1 ? fbxName(mit->second->p[1].s)
                                                                             : fbxName(g.p[1].s);
      // the geometric transform belongs to the mesh only
      Mat4 geo = identity();
      if (mit != byId.end()) {
        const Vec3 gt = fbxVecOr(*mit->second, "GeometricTranslation", {{0, 0, 0}});
        const Vec3 gr = fbxVecOr(*mit->second, "GeometricRotation", {{0, 0, 0}});
        const Vec3 gsc = fbxVecOr(*mit->second, "GeometricScaling", {{1, 1, 1}});
        geo = mul(translation(gt[0], gt[1], gt[2]), mul(fbxEuler(gr), scaling(gsc[0], gsc[1], gsc[2])));
      }
      b.begin(name, mul(conv, mul(mid ? world(mid, nullptr, 0) : identity(), geo)));
      // its materials, in the order the polygons number them
      std::vector<int> modelMats;
      for (const Link& l : links)
        if (mid && l.parent == mid && kind(l.child) == "Material") modelMats.push_back(fbxMaterial(l.child));
      const std::vector<double>* matIdx = nullptr;
      bool matAll = true;
      if (const FbxNode* lm = g.find("LayerElementMaterial")) {
        matIdx = fbxArray(*lm, "Materials");
        matAll = fbxString(*lm, "MappingInformationType") == "AllSame";
      }
      size_t polyNo = 0;
      auto polyMat = [&]() {
        const size_t i = matAll ? 0 : polyNo;
        const long long k = matIdx && i < matIdx->size() ? toInt64((*matIdx)[i]) : 0;
        return k >= 0 && k < (long long)modelMats.size() ? modelMats[size_t(k)] : 0;
      };
      std::vector<int> vs;
      std::vector<UV> uv;
      bool faceUV = uvs != nullptr;
      const size_t nv = verts->size() / 3;
      std::map<int, int> cpVert;
      for (size_t k = 0; k < polys->size(); ++k) {
        long long cp = toInt64((*polys)[k]);
        const bool last = cp < 0;
        if (last) cp = ~cp;
        if (cp < 0 || size_t(cp) >= nv) throw Bad("FBX: a polygon uses a missing vertex");
        const int vi = b.vert({{(*verts)[size_t(cp) * 3], (*verts)[size_t(cp) * 3 + 1], (*verts)[size_t(cp) * 3 + 2]}});
        vs.push_back(vi);
        cpVert[int(cp)] = vi;
        if (uvs) {
          long long j = byPolyVert ? (long long)k : cp;
          if (indexed) j = uvIdx && size_t(j) < uvIdx->size() ? toInt64((*uvIdx)[size_t(j)]) : -1;
          if (j >= 0 && size_t(j) * 2 + 1 < uvs->size())
            uv.push_back({(*uvs)[size_t(j) * 2], 1 - (*uvs)[size_t(j) * 2 + 1]});
          else
            faceUV = false;
        }
        if (last) {
          b.material(polyMat());
          ++polyNo;
          b.face(vs, faceUV ? uv : std::vector<UV>());
          vs.clear();
          uv.clear();
          faceUV = uvs != nullptr;
        }
      }
      b.end();
      for (const auto& cw : cpWeights) {
        auto v = cpVert.find(cw.first);
        if (v == cpVert.end()) continue;
        for (const auto& jw : cw.second) {
          double& d = skel.weights[v->second][jw.first];
          d = std::max(d, jw.second);
        }
      }
    }
  }

  // the skeleton: where each joint is at rest, and its moves in each animation stack
  if (!joints.empty()) {
    for (long long id : joints) {
      const FbxNode* m = byId[id];
      skel.names.push_back(m->p.size() > 1 ? fbxName(m->p[1].s) : std::string("Bone"));
      long long p = parentModel.count(id) ? parentModel[id] : 0;
      while (p && !jointOf.count(p)) p = parentModel.count(p) ? parentModel[p] : 0;
      skel.parent.push_back(p ? jointOf[p] : -1);
      auto bi = bindOf.find(id);
      skel.rest.push_back(mul(conv, bi != bindOf.end() ? bi->second : world(id, nullptr, 0)));
      double length = 0;   // the "Size" of its LimbNode
      for (const Link& l : links)
        if (l.parent == id && kind(l.child) == "NodeAttribute") length = fbxNum(byId[l.child], "Size", 0) * unit;
      skel.length.push_back(length);
    }
    constexpr double kTick = 46186158000.0;
    for (const FbxNode& st : objects->c) {
      if (st.name != "AnimationStack" || st.p.empty()) continue;
      // its curves: model -> channel (0 T, 1 R, 2 S) -> axis -> keys
      struct Curve { std::vector<double> t, v; };
      std::map<long long, std::array<std::array<const Curve*, 3>, 3>> curves;
      std::map<long long, std::array<Vec3, 3>> defaults;
      std::deque<Curve> store;
      double t0 = 1e300, t1 = -1e300;
      for (const Link& ll : links) {
        if (ll.parent != st.p[0].i || kind(ll.child) != "AnimationLayer") continue;
        for (const Link& cn : links) {
          if (cn.parent != ll.child || kind(cn.child) != "AnimationCurveNode") continue;
          long long model = 0;
          int ch = -1;
          for (const Link& ml : links)
            if (ml.child == cn.child && kind(ml.parent) == "Model") {
              model = ml.parent;
              ch = ml.prop == "Lcl Translation" ? 0 : ml.prop == "Lcl Rotation" ? 1 : ml.prop == "Lcl Scaling" ? 2 : -1;
            }
          if (!model || ch < 0) continue;
          if (!curves.count(model)) {
            curves[model] = {};
            for (auto& c3 : curves[model]) c3 = {nullptr, nullptr, nullptr};
            const FbxNode* m = byId[model];
            defaults[model] = {fbxVecOr(*m, "Lcl Translation", {{0, 0, 0}}), fbxVecOr(*m, "Lcl Rotation", {{0, 0, 0}}),
                               fbxVecOr(*m, "Lcl Scaling", {{1, 1, 1}})};
          }
          const FbxNode* cnode = byId[cn.child];
          const char* axes[3] = {"d|X", "d|Y", "d|Z"};
          for (int k = 0; k < 3; ++k)
            if (const FbxNode* dp = fbxProperty(*cnode, axes[k]))
              if (dp->p.size() >= 5) defaults[model][size_t(ch)][k] = dp->p[4].d;
          for (const Link& cl : links) {
            if (cl.parent != cn.child || kind(cl.child) != "AnimationCurve") continue;
            const int axis = cl.prop == "d|X" ? 0 : cl.prop == "d|Y" ? 1 : cl.prop == "d|Z" ? 2 : -1;
            const FbxNode* cv = byId[cl.child];
            const std::vector<double>* kt = fbxArray(*cv, "KeyTime");
            const std::vector<double>* kv = fbxArray(*cv, "KeyValueFloat");
            if (!kv) kv = fbxArray(*cv, "KeyValueDouble");
            if (axis < 0 || !kt || !kv || kt->empty() || kv->size() < kt->size()) continue;
            store.push_back({*kt, *kv});
            curves[model][size_t(ch)][size_t(axis)] = &store.back();
            t0 = std::min(t0, kt->front());
            t1 = std::max(t1, kt->back());
          }
        }
      }
      if (curves.empty() || t1 < t0) continue;
      const int frames = std::max(2, int(std::lround((t1 - t0) / kTick * skel.fps)) + 1);
      if (frames > 20000) throw Bad("FBX: an animation is too long");
      auto eval = [](const Curve& c, double t) {
        if (t <= c.t.front()) return c.v.front();
        if (t >= c.t.back()) return c.v[c.t.size() - 1];
        size_t k = size_t(std::upper_bound(c.t.begin(), c.t.end(), t) - c.t.begin()) - 1;
        const double u = (t - c.t[k]) / std::max(1.0, c.t[k + 1] - c.t[k]);
        return c.v[k] + (c.v[k + 1] - c.v[k]) * u;
      };
      SkelAction sa;
      std::string name = st.p.size() > 1 ? fbxName(st.p[1].s) : std::string("Action");
      // "Armature|Walk" (Blender): the action's own name
      const size_t bar = name.rfind('|');
      if (bar != std::string::npos && bar + 1 < name.size()) name = name.substr(bar + 1);
      sa.name = name;
      std::map<long long, std::array<Vec3, 3>> values;
      for (int f = 0; f < frames; ++f) {
        const double t = t0 + f / skel.fps * kTick;
        std::map<long long, Anim3> anim;
        for (const auto& mc : curves) {
          std::array<Vec3, 3>& v = values[mc.first];
          v = defaults[mc.first];
          for (int ch = 0; ch < 3; ++ch)
            for (int ax = 0; ax < 3; ++ax)
              if (const Curve* c = mc.second[size_t(ch)][size_t(ax)]) v[size_t(ch)][ax] = eval(*c, t);
          anim[mc.first] = {&v[0], &v[1], &v[2]};
        }
        std::vector<Mat4> fr;
        for (long long id : joints) fr.push_back(mul(conv, world(id, &anim, 0)));
        sa.world.push_back(fr);
      }
      skel.actions.push_back(sa);
    }
    applySkeleton(im, skel);
  }
  else {
    for (const FbxNode& o : objects->c)
      if (o.name == "AnimationStack") {
        im.notes.push_back("animations of objects were left out");
        break;
      }
  }
}

// ===== COLLADA (.dae) =====

using tinyxml2::XMLElement;

std::vector<double> numbers(const char* text)
{
  std::vector<double> out;
  if (!text) return out;
  const char* p = text;
  char* e = nullptr;
  for (;;) {
    const double v = std::strtod(p, &e);
    if (e == p) break;
    out.push_back(v);
    p = e;
  }
  return out;
}

class DaeReader {
public:
  DaeReader(tinyxml2::XMLDocument& doc, const std::string& dir, ImportedModel& im)
    : m_dir(dir), m_im(im), m_b(im)
  {
    m_root = doc.RootElement();
    if (!m_root || std::strcmp(m_root->Name(), "COLLADA") != 0) throw Bad("not a COLLADA file");
    index(m_root, 0);
  }

  void read()
  {
    Mat4 conv = identity();
    if (XMLElement* asset = m_root->FirstChildElement("asset")) {
      if (XMLElement* upAxis = asset->FirstChildElement("up_axis"))
        if (upAxis->GetText() && std::string(upAxis->GetText()).find("Z_UP") != std::string::npos)
          conv = zUpToYUp();
      if (XMLElement* unit = asset->FirstChildElement("unit")) {
        const double m = unit->DoubleAttribute("meter", 1);
        if (m > 0) conv = mul(conv, scaling(m, m, m));
      }
    }
    XMLElement* scene = nullptr;
    if (XMLElement* s = m_root->FirstChildElement("scene"))
      if (XMLElement* ivs = s->FirstChildElement("instance_visual_scene")) scene = ref(ivs->Attribute("url"));
    if (!scene)
      if (XMLElement* lib = m_root->FirstChildElement("library_visual_scenes")) scene = lib->FirstChildElement("visual_scene");
    if (scene)
      for (XMLElement* n = scene->FirstChildElement("node"); n; n = n->NextSiblingElement("node")) node(n, conv, 0);
    if (m_im.mesh.faces.empty())
      if (XMLElement* lib = m_root->FirstChildElement("library_geometries"))
        for (XMLElement* g = lib->FirstChildElement("geometry"); g; g = g->NextSiblingElement("geometry"))
          geometry(g, conv, g->Attribute("name") ? g->Attribute("name") : "Mesh", Binds());
    m_b.end();
    if (m_root->FirstChildElement("library_controllers") || m_root->FirstChildElement("library_animations"))
      m_im.notes.push_back("bones and animations were left out");
  }

private:
  void index(XMLElement* e, int depth)
  {
    if (depth > 64) return;
    if (const char* id = e->Attribute("id")) m_ids[id] = e;
    for (XMLElement* k = e->FirstChildElement(); k; k = k->NextSiblingElement()) index(k, depth + 1);
  }
  XMLElement* ref(const char* url)
  {
    if (!url) return nullptr;
    std::string s = url;
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    auto it = m_ids.find(s);
    return it == m_ids.end() ? nullptr : it->second;
  }

  void node(XMLElement* n, const Mat4& parent, int depth)
  {
    if (depth > 64) return;
    // nodes may be instanced many times; a file that multiplies them without end is refused
    if (++m_nodeVisits > 200000) throw Bad("DAE: too many nodes");
    Mat4 local = identity();
    for (XMLElement* t = n->FirstChildElement(); t; t = t->NextSiblingElement()) {
      const std::string k = t->Name();
      const std::vector<double> v = numbers(t->GetText());
      if (k == "matrix" && v.size() == 16) {
        Mat4 m;
        for (int r = 0; r < 4; ++r)
          for (int c = 0; c < 4; ++c) m[size_t(c * 4 + r)] = v[size_t(r * 4 + c)];
        local = mul(local, m);
      }
      else if (k == "translate" && v.size() == 3) local = mul(local, translation(v[0], v[1], v[2]));
      else if (k == "rotate" && v.size() == 4) local = mul(local, rotation(v[0], v[1], v[2], v[3]));
      else if (k == "scale" && v.size() == 3) local = mul(local, scaling(v[0], v[1], v[2]));
    }
    const Mat4 world = mul(parent, local);
    const std::string name = n->Attribute("name") ? n->Attribute("name") : n->Attribute("id") ? n->Attribute("id") : "Mesh";
    for (XMLElement* ig = n->FirstChildElement("instance_geometry"); ig; ig = ig->NextSiblingElement("instance_geometry"))
      if (XMLElement* g = ref(ig->Attribute("url"))) geometry(g, world, name, binds(ig));
    for (XMLElement* ic = n->FirstChildElement("instance_controller"); ic; ic = ic->NextSiblingElement("instance_controller"))
      if (XMLElement* c = ref(ic->Attribute("url")))
        if (XMLElement* skin = c->FirstChildElement("skin"))
          if (XMLElement* g = ref(skin->Attribute("source"))) geometry(g, world, name, binds(ic));
    for (XMLElement* k = n->FirstChildElement("node"); k; k = k->NextSiblingElement("node")) node(k, world, depth + 1);
    if (XMLElement* in = n->FirstChildElement("instance_node"))
      if (XMLElement* k = ref(in->Attribute("url"))) node(k, world, depth + 1);
  }

  // the materials an instance binds: symbol -> material element
  using Binds = std::map<std::string, XMLElement*>;
  Binds binds(XMLElement* inst)
  {
    Binds out;
    XMLElement* bm = inst->FirstChildElement("bind_material");
    XMLElement* tc = bm ? bm->FirstChildElement("technique_common") : nullptr;
    for (XMLElement* im = tc ? tc->FirstChildElement("instance_material") : nullptr; im;
         im = im->NextSiblingElement("instance_material"))
      if (const char* sym = im->Attribute("symbol"))
        if (XMLElement* m = ref(im->Attribute("target"))) out[sym] = m;
    return out;
  }

  static XMLElement* findNamed(XMLElement* e, const char* name, int depth = 0)
  {
    if (!e || depth > 16) return nullptr;
    for (XMLElement* k = e->FirstChildElement(); k; k = k->NextSiblingElement()) {
      if (std::strcmp(k->Name(), name) == 0) return k;
      if (XMLElement* f = findNamed(k, name, depth + 1)) return f;
    }
    return nullptr;
  }

  static std::string textOf(XMLElement* e) { return e && e->GetText() ? std::string(e->GetText()) : std::string(); }

  // the image a <texture texture="..."> names: through the sampler and surface params, or directly
  int samplerImage(XMLElement* profile, const std::string& sid)
  {
    auto param = [&](const std::string& id) -> XMLElement* {
      for (XMLElement* np = profile ? profile->FirstChildElement("newparam") : nullptr; np; np = np->NextSiblingElement("newparam"))
        if (np->Attribute("sid") && id == np->Attribute("sid")) return np;
      return nullptr;
    };
    std::string imageId = sid;
    if (XMLElement* np = param(sid)) {
      XMLElement* smp = np->FirstChildElement("sampler2D");
      std::string src = smp ? textOf(smp->FirstChildElement("source")) : std::string();
      if (smp && smp->FirstChildElement("instance_image")) imageId = smp->FirstChildElement("instance_image")->Attribute("url") ? smp->FirstChildElement("instance_image")->Attribute("url") : "";
      if (XMLElement* sp = param(src))
        if (XMLElement* surf = sp->FirstChildElement("surface")) {
          XMLElement* init = surf->FirstChildElement("init_from");
          if (init && init->FirstChildElement("ref")) init = init->FirstChildElement("ref");
          imageId = textOf(init);
        }
    }
    XMLElement* img = ref(imageId.c_str());
    if (!img || std::strcmp(img->Name(), "image") != 0) return -1;
    XMLElement* init = img->FirstChildElement("init_from");
    if (init && init->FirstChildElement("ref")) init = init->FirstChildElement("ref");
    return imageFile(m_im, m_dir, textOf(init));
  }

  // a material: the common profile of its effect (made once; 1-based, 0: none)
  int material(XMLElement* m)
  {
    if (!m) return 0;
    auto it = m_mats.find(m);
    if (it != m_mats.end()) return it->second;
    Material mt;
    mt.name = m->Attribute("name") ? m->Attribute("name") : m->Attribute("id") ? m->Attribute("id") : "Material";
    ImportedMaps maps;
    XMLElement* ie = m->FirstChildElement("instance_effect");
    XMLElement* fx = ie ? ref(ie->Attribute("url")) : nullptr;
    XMLElement* prof = fx ? fx->FirstChildElement("profile_COMMON") : nullptr;
    XMLElement* tech = prof ? prof->FirstChildElement("technique") : nullptr;
    XMLElement* sh = nullptr;
    for (XMLElement* k = tech ? tech->FirstChildElement() : nullptr; k && !sh; k = k->NextSiblingElement())
      for (const char* kind : {"phong", "lambert", "blinn", "constant"})
        if (std::strcmp(k->Name(), kind) == 0) sh = k;
    if (sh) {
      mt.unlit = std::strcmp(sh->Name(), "constant") == 0;
      auto color = [&](const char* what, double* out, int n) {
        XMLElement* e = sh->FirstChildElement(what);
        const std::vector<double> v = numbers(e && e->FirstChildElement("color") ? e->FirstChildElement("color")->GetText() : nullptr);
        if (int(v.size()) < n) return false;
        for (int k = 0; k < n; ++k) out[k] = clamp01(v[size_t(k)]);
        return true;
      };
      auto texture = [&](const char* what) -> int {
        XMLElement* e = sh->FirstChildElement(what);
        XMLElement* t = e ? e->FirstChildElement("texture") : nullptr;
        return t && t->Attribute("texture") ? samplerImage(prof, t->Attribute("texture")) : -1;
      };
      color("diffuse", mt.color.data(), 3);
      color("emission", mt.emission.data(), 3);
      maps.base = texture("diffuse");
      maps.emission = texture("emission");
      if (mt.unlit) {   // constant: the color is its emission
        XMLElement* em = sh->FirstChildElement("emission");
        if (em && em->FirstChildElement("color")) mt.color = {{mt.emission[0], mt.emission[1], mt.emission[2], 1}};
        mt.emission = {{0, 0, 0}};
        if (maps.base < 0) maps.base = maps.emission;
        maps.emission = -1;
      }
      // the opacity, when the file says how to read it (A_ONE: 1 is opaque)
      XMLElement* tr = sh->FirstChildElement("transparency");
      XMLElement* tp = sh->FirstChildElement("transparent");
      const std::vector<double> f = numbers(tr && tr->FirstChildElement("float") ? tr->FirstChildElement("float")->GetText() : nullptr);
      if (!f.empty() && tp && tp->Attribute("opaque", "A_ONE")) mt.color[3] = clamp01(f[0]);
      if (XMLElement* sh2 = sh->FirstChildElement("shininess"))
        if (XMLElement* fl = sh2->FirstChildElement("float")) {
          const std::vector<double> v = numbers(fl->GetText());
          if (!v.empty()) mt.roughness = clamp01(1 - std::sqrt(clamp01(v[0] / 100)));
        }
    }
    if (XMLElement* bump = findNamed(fx, "bump"))
      if (XMLElement* t = bump->FirstChildElement("texture"))
        if (t->Attribute("texture")) maps.normal = samplerImage(prof, t->Attribute("texture"));
    if (XMLElement* ds = findNamed(fx, "double_sided")) mt.backfaceCulling = textOf(ds).find('0') != std::string::npos;
    if (maps.base >= 0) {
      mt.color = {{1, 1, 1, mt.color[3]}};
      if (mt.color[3] >= 1) mt.alphaMode = kAlphaClip;
    }
    if (mt.color[3] < 1) mt.alphaMode = kAlphaBlend;
    if (maps.emission >= 0 && mt.emission == Vec3{{0, 0, 0}}) mt.emission = {{1, 1, 1}};
    return m_mats[m] = addMaterial(m_im, mt, maps);
  }

  struct Source { std::vector<double> v; int stride = 1; };

  Source source(const char* url)
  {
    Source s;
    XMLElement* e = ref(url);
    if (!e) return s;
    if (std::strcmp(e->Name(), "vertices") == 0) {
      for (XMLElement* in = e->FirstChildElement("input"); in; in = in->NextSiblingElement("input"))
        if (in->Attribute("semantic", "POSITION")) return source(in->Attribute("source"));
      return s;
    }
    if (XMLElement* fa = e->FirstChildElement("float_array")) s.v = numbers(fa->GetText());
    if (XMLElement* tc = e->FirstChildElement("technique_common"))
      if (XMLElement* acc = tc->FirstChildElement("accessor")) s.stride = std::max(1, acc->IntAttribute("stride", 1));
    return s;
  }

  void geometry(XMLElement* g, const Mat4& xf, const std::string& name, const Binds& bound)
  {
    XMLElement* mesh = g->FirstChildElement("mesh");
    if (!mesh) return;
    m_b.begin(name, xf);
    for (XMLElement* pr = mesh->FirstChildElement(); pr; pr = pr->NextSiblingElement()) {
      const std::string kindName = pr->Name();
      if (kindName != "triangles" && kindName != "polylist" && kindName != "polygons") continue;
      // its material: bound by the instance, or named directly
      if (const char* sym = pr->Attribute("material")) {
        auto bi = bound.find(sym);
        XMLElement* me = bi != bound.end() ? bi->second : ref(sym);
        m_b.material(me && std::strcmp(me->Name(), "material") == 0 ? material(me) : 0);
      }
      else
        m_b.material(0);
      Source pos, uv;
      int posOff = -1, uvOff = -1, stride = 1;
      for (XMLElement* in = pr->FirstChildElement("input"); in; in = in->NextSiblingElement("input")) {
        const int off = in->IntAttribute("offset", 0);
        stride = std::max(stride, off + 1);
        const char* sem = in->Attribute("semantic");
        if (!sem) continue;
        if (std::strcmp(sem, "VERTEX") == 0) {
          posOff = off;
          pos = source(in->Attribute("source"));
        }
        else if (std::strcmp(sem, "TEXCOORD") == 0 && uvOff < 0) {
          uvOff = off;
          uv = source(in->Attribute("source"));
        }
      }
      if (posOff < 0 || pos.stride < 3) continue;
      auto polygon = [&](const std::vector<double>& p, size_t at, int n) {
        std::vector<int> vs;
        std::vector<UV> t;
        bool allUV = uvOff >= 0;
        for (int k = 0; k < n; ++k) {
          const size_t base = at + size_t(k * stride);
          if (base + size_t(stride) > p.size()) throw Bad("COLLADA: a polygon is cut");
          const size_t pi = size_t(p[base + size_t(posOff)]) * size_t(pos.stride);
          if (pi + 2 >= pos.v.size()) throw Bad("COLLADA: a missing vertex");
          vs.push_back(m_b.vert({{pos.v[pi], pos.v[pi + 1], pos.v[pi + 2]}}));
          if (allUV) {
            const size_t ti = size_t(p[base + size_t(uvOff)]) * size_t(uv.stride);
            if (uv.stride >= 2 && ti + 1 < uv.v.size()) t.push_back({uv.v[ti], 1 - uv.v[ti + 1]});
            else allUV = false;
          }
        }
        m_b.face(vs, allUV ? t : std::vector<UV>());
      };
      if (kindName == "polygons") {
        for (XMLElement* pe = pr->FirstChildElement("p"); pe; pe = pe->NextSiblingElement("p")) {
          const std::vector<double> p = numbers(pe->GetText());
          polygon(p, 0, int(p.size()) / stride);
        }
        continue;
      }
      XMLElement* pe = pr->FirstChildElement("p");
      if (!pe) continue;
      const std::vector<double> p = numbers(pe->GetText());
      if (kindName == "triangles") {
        for (size_t at = 0; at + size_t(3 * stride) <= p.size(); at += size_t(3 * stride)) polygon(p, at, 3);
      }
      else {
        const std::vector<double> counts = numbers(pr->FirstChildElement("vcount") ? pr->FirstChildElement("vcount")->GetText() : nullptr);
        size_t at = 0;
        for (double c : counts) {
          polygon(p, at, int(c));
          at += size_t(c) * size_t(stride);
        }
      }
    }
    m_b.end();
  }

  XMLElement* m_root = nullptr;
  std::string m_dir;
  ImportedModel& m_im;
  Builder m_b;
  std::map<std::string, XMLElement*> m_ids;
  std::map<XMLElement*, int> m_mats;
  int m_nodeVisits = 0;
};

void readDAE(const std::string& data, const std::string& dir, ImportedModel& im)
{
  tinyxml2::XMLDocument doc;
  if (doc.Parse(data.c_str(), data.size()) != tinyxml2::XML_SUCCESS) throw Bad("COLLADA: bad XML");
  DaeReader r(doc, dir, im);
  r.read();
}

} // namespace

const char* importExtensions()
{
  return "obj,gltf,glb,fbx,dae,stl,ply";
}

bool canImport(const std::string& path)
{
  const std::string e = extOf(path);
  return e == "obj" || e == "gltf" || e == "glb" || e == "fbx" || e == "dae" || e == "stl" || e == "ply";
}

bool importModelData(const std::string& data, const std::string& ext, const std::string& dir,
                     ImportedModel& out, std::string& error)
{
  out = ImportedModel();
  const std::string e = lower(ext);
  const std::string stem = "Imported";
  try {
    if (e == "obj") readOBJ(data, dir, stem, out);
    else if (e == "stl") readSTL(data, stem, out);
    else if (e == "ply") readPLY(data, stem, out);
    else if (e == "gltf") readGLTF(data, nullptr, dir, out);
    else if (e == "glb") readGLB(data, dir, out);
    else if (e == "fbx") readFBX(data, dir, out);
    else if (e == "dae") readDAE(data, dir, out);
    else {
      error = "unknown format: ." + ext;
      return false;
    }
  }
  catch (const std::exception& ex) {
    error = ex.what();
    return false;
  }
  if (out.mesh.faces.empty() && out.mesh.anim.bones.empty()) {
    error = "the file has no faces and no skeleton";
    return false;
  }
  return true;
}

bool importModelFile(const std::string& path, ImportedModel& out, std::string& error)
{
  std::string data;
  if (!readFile(path, data)) {
    error = "cannot read " + baseName(path);
    return false;
  }
  if (!importModelData(data, extOf(path), dirOf(path), out, error)) return false;
  // one object named after the file when the format has no names
  const std::string stem = stemOf(path);
  for (auto& kv : out.mesh.objNames)
    if (kv.second.compare(0, 8, "Imported") == 0) kv.second = uniqueName(out.mesh, stem);
  return true;
}

void finishImport(ImportedModel& im, int tw, int th)
{
  Mesh& m = im.mesh;
  Vec3 lo, hi;
  bool any = bounds(m, lo, hi);
  for (const Bone& b : m.anim.bones)
    for (const Vec3* p : {&b.head, &b.tail}) {
      if (!any) {
        lo = hi = *p;
        any = true;
      }
      for (int k = 0; k < 3; ++k) {
        lo[k] = std::min(lo[k], (*p)[k]);
        hi[k] = std::max(hi[k], (*p)[k]);
      }
    }
  if (any) {
    const double ext = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]});
    if (ext > 0 && (ext > 50 || ext < 0.05)) {
      const double s = 4 / ext;
      for (Vertex& v : m.verts)
        for (int i = 0; i < 3; ++i) v.p[i] = clean(v.p[i] * s);
      // the bones and how far they move
      auto scaleKeys = [&](std::vector<AnimKey>& keys) {
        for (AnimKey& k : keys)
          for (int i = 0; i < 3; ++i) k.v[size_t(i)] = clean(k.v[size_t(i)] * s);
      };
      for (Bone& b : m.anim.bones) {
        for (int i = 0; i < 3; ++i) {
          b.head[i] = clean(b.head[i] * s);
          b.tail[i] = clean(b.tail[i] * s);
        }
        scaleKeys(b.keys);
      }
      for (Action& a : m.anim.actions)
        for (auto& kv : a.bkeys) scaleKeys(kv.second);
      char buf[64];
      std::snprintf(buf, sizeof(buf), "scaled by %g to fit the view", s);
      im.notes.push_back(buf);
    }
    else
      for (Vertex& v : m.verts)
        for (int i = 0; i < 3; ++i) v.p[i] = clean(v.p[i]);
  }
  std::vector<int> without;
  for (size_t i = 0; i < m.faces.size(); ++i) {
    Face& f = m.faces[i];
    if (f.uv.size() == f.v.size()) {
      // the texture of its material may be smaller than the sprite (top left of its layer)
      const Material* mt = faceMaterial(m, f);
      const int fw = mt && mt->texW > 0 ? mt->texW : tw, fh = mt && mt->texH > 0 ? mt->texH : th;
      for (UV& t : f.uv) {
        t.u *= fw;
        t.v *= fh;
      }
    }
    else {
      f.uv.assign(f.v.size(), UV());
      without.push_back(int(i));
    }
  }
  if (without.empty()) return;
  if (!im.hasUV) {
    if (fitUnwrap(m, without, tw, th) <= 0)
      for (int fi : without) boxUV(m, m.faces[size_t(fi)], 16, tw, th);
  }
  else
    autoUV(m, without, 16, tw, th);
}

} // namespace model3d
