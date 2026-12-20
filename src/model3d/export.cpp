// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/export.h"
#include "model3d/modifiers.h"

#include "model3d/anim.h"
#include "model3d/light.h"
#include "model3d/obj_export.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <sstream>

namespace model3d {

namespace {

// ===== small helpers =====

std::string lowerExt(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  const size_t dot = path.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
  std::string e = path.substr(dot + 1);
  for (char& c : e) c = char(std::tolower((unsigned char)c));
  return e;
}

std::string stemOf(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  std::string b = slash == std::string::npos ? path : path.substr(slash + 1);
  const size_t dot = b.find_last_of('.');
  return dot == std::string::npos ? b : b.substr(0, dot);
}

std::string dirPrefix(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

std::string num(double v)
{
  if (!std::isfinite(v)) v = 0;
  if (std::abs(v) < 1e-12) v = 0;
  char b[32];
  std::snprintf(b, sizeof(b), "%.9g", v);
  return b;
}

std::string jsonStr(const std::string& s)
{
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((unsigned char)c < 0x20) {
      char b[8];
      std::snprintf(b, sizeof(b), "\\u%04x", c);
      o += b;
    }
    else o += c;
  }
  return o + "\"";
}

std::string xmlStr(const std::string& s)
{
  std::string o;
  for (char c : s) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

// a name safe as an XML id
std::string idOf(const std::string& s)
{
  std::string o;
  for (char c : s) o += (std::isalnum((unsigned char)c) || c == '_' || c == '-') ? c : '_';
  if (o.empty() || std::isdigit((unsigned char)o[0])) o = "_" + o;
  return o;
}

std::string base64(const std::string& d)
{
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  size_t i = 0;
  for (; i + 2 < d.size(); i += 3) {
    const unsigned v = ((unsigned char)d[i] << 16) | ((unsigned char)d[i + 1] << 8) | (unsigned char)d[i + 2];
    o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63];
  }
  if (i + 1 == d.size()) {
    const unsigned v = (unsigned char)d[i] << 16;
    o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += "==";
  }
  else if (i + 2 == d.size()) {
    const unsigned v = ((unsigned char)d[i] << 16) | ((unsigned char)d[i + 1] << 8);
    o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '=';
  }
  return o;
}

template<typename T> void put(std::string& s, T v)
{
  char b[sizeof(T)];
  std::memcpy(b, &v, sizeof(T));
  s.append(b, sizeof(T));
}

// the objects to export, the others' faces dropped
Mesh pickObjects(const Mesh& m, const std::set<int>& objs)
{
  Mesh out = m;
  out.faces.erase(std::remove_if(out.faces.begin(), out.faces.end(),
                                 [&](const Face& f) { return !objs.empty() && !objs.count(f.obj); }),
                  out.faces.end());
  for (Face& f : out.faces) {
    f.hidden = false;
    if (f.uv.size() != f.v.size()) f.uv.assign(f.v.size(), UV());
  }
  out.edges.clear();
  compact(out);
  return out;
}

std::vector<int> objectIds(const Mesh& m)
{
  std::vector<int> ids;
  for (const Face& f : m.faces)
    if (std::find(ids.begin(), ids.end(), f.obj) == ids.end()) ids.push_back(f.obj);
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::string nameOf(const Mesh& m, int id)
{
  auto it = m.objNames.find(id);
  return it != m.objNames.end() && !it->second.empty() ? it->second : std::string("Model");
}

// one vertex per face corner (its normal, flat or Shade Smooth, and the UVs of that face)
struct Corners {
  std::vector<int> vert;
  std::vector<UV> uv;
  std::vector<Vec3> nrm;
  std::vector<std::array<uint32_t, 3>> tris;
};

void addFace(Corners& c, const Mesh& m, const Face& f, const std::vector<Vec3>& nrm)
{
  const uint32_t base = uint32_t(c.vert.size());
  for (size_t k = 0; k < f.v.size(); ++k) {
    c.vert.push_back(f.v[k]);
    c.uv.push_back(k < f.uv.size() ? f.uv[k] : UV());
    c.nrm.push_back(nrm[k]);
  }
  for (const auto& t : triangulate(m, f))
    c.tris.push_back({{base + uint32_t(t[0]), base + uint32_t(t[1]), base + uint32_t(t[2])}});
}

// ===== the materials written =====
// The model's own materials (the used ones) and, for faces without one, the sprite's
// texture: "Material" (glTF: one sided and two sided, "Material.DoubleSided").
struct OutMat {
  int mat = 0;          // 1-based in Mesh::materials; 0: the sprite's texture
  bool ds = false;      // the sprite's, two sided (glTF)
  std::string name;
};

struct OutMats {
  std::vector<OutMat> list;
  std::map<int, int> ofMat;
  int plain[2] = {-1, -1};

  int of(const Mesh& m, const Face& f) const
  {
    if (faceMaterial(m, f)) {
      auto it = ofMat.find(f.mat);
      return it != ofMat.end() ? it->second : 0;
    }
    const int k = plain[f.doubleSided ? 1 : 0];
    return k >= 0 ? k : std::max(0, plain[0]);
  }
};

OutMats outMaterials(const Mesh& m, bool splitSides)
{
  OutMats o;
  std::set<int> used;
  bool plain[2] = {false, false};
  for (const Face& f : m.faces) {
    if (faceMaterial(m, f)) used.insert(f.mat);
    else plain[splitSides && f.doubleSided ? 1 : 0] = true;
  }
  const bool always = m.materials.empty();   // a model without materials: as it always was
  for (int ds = 0; ds < (splitSides ? 2 : 1); ++ds)
    if (always || plain[ds]) {
      o.plain[ds] = int(o.list.size());
      o.list.push_back({0, ds == 1, ds ? "Material.DoubleSided" : "Material"});
    }
  if (!splitSides) o.plain[1] = o.plain[0];
  for (int i : used) {
    o.ofMat[i] = int(o.list.size());
    o.list.push_back({i, false, m.materials[size_t(i - 1)].name});
  }
  return o;
}

// ===== matrices of the animation (Mat34, row-major 3 x 4) =====

Mat34 inverseOf(const Mat34& m) { return matInverse(m); }

void decompose(const Mat34& m, Vec3& t, std::array<double, 4>& q, Vec3& s)
{
  t = {{m[3], m[7], m[11]}};
  Vec3 c[3] = {{{m[0], m[4], m[8]}}, {{m[1], m[5], m[9]}}, {{m[2], m[6], m[10]}}};
  for (int i = 0; i < 3; ++i) s[i] = std::sqrt(dot(c[i], c[i]));
  const double det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
                     m[2] * (m[4] * m[9] - m[5] * m[8]);
  if (det < 0) s[0] = -s[0];
  double r[3][3];
  for (int col = 0; col < 3; ++col)
    for (int row = 0; row < 3; ++row) r[row][col] = std::abs(s[col]) > 1e-12 ? c[col][row] / s[col] : (row == col);
  const double tr = r[0][0] + r[1][1] + r[2][2];
  double x, y, z, w;
  if (tr > 0) {
    const double k = 0.5 / std::sqrt(tr + 1);
    w = 0.25 / k; x = (r[2][1] - r[1][2]) * k; y = (r[0][2] - r[2][0]) * k; z = (r[1][0] - r[0][1]) * k;
  }
  else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
    const double k = 2 * std::sqrt(1 + r[0][0] - r[1][1] - r[2][2]);
    w = (r[2][1] - r[1][2]) / k; x = 0.25 * k; y = (r[0][1] + r[1][0]) / k; z = (r[0][2] + r[2][0]) / k;
  }
  else if (r[1][1] > r[2][2]) {
    const double k = 2 * std::sqrt(1 + r[1][1] - r[0][0] - r[2][2]);
    w = (r[0][2] - r[2][0]) / k; x = (r[0][1] + r[1][0]) / k; y = 0.25 * k; z = (r[1][2] + r[2][1]) / k;
  }
  else {
    const double k = 2 * std::sqrt(1 + r[2][2] - r[0][0] - r[1][1]);
    w = (r[1][0] - r[0][1]) / k; x = (r[0][2] + r[2][0]) / k; y = (r[1][2] + r[2][1]) / k; z = 0.25 * k;
  }
  const double l = std::sqrt(x * x + y * y + z * z + w * w);
  q = {{x / l, y / l, z / l, w / l}};
}

bool isIdentity(const Mat34& m)
{
  const Mat34 id = matIdent();
  for (int i = 0; i < 12; ++i)
    if (std::abs(m[i] - id[i]) > 1e-9) return false;
  return true;
}

// the last frame of the active action (0: no keys)
int lastFrame(const Mesh& m)
{
  int last = 0;
  for (const auto& kv : m.anim.objs)
    for (const AnimKey& k : kv.second.keys) last = std::max(last, k.f);
  for (const Bone& b : m.anim.bones) {
    for (const AnimKey& k : b.keys) last = std::max(last, k.f);
    for (const StepKey& k : b.ikKeys) last = std::max(last, k.f);
  }
  return last;
}

// the bones a vertex follows: up to 4, weights adding to 1 (none: the armature root, 0)
void vertexJoints(const Mesh& m, const Vertex& v, std::array<int, 4>& j, std::array<double, 4>& w)
{
  std::vector<std::pair<double, int>> list;
  for (const auto& kv : v.weights)
    if (kv.first >= 1 && kv.first <= int(m.anim.bones.size()) && kv.second > 0 && m.anim.bones[kv.first - 1].deform)
      list.push_back({kv.second, kv.first});
  std::sort(list.rbegin(), list.rend());
  if (list.size() > 4) list.resize(4);
  double sum = 0;
  for (const auto& p : list) sum += p.first;
  j = {{0, 0, 0, 0}};
  w = {{0, 0, 0, 0}};
  if (sum <= 1e-9) {
    w[0] = 1;
    return;
  }
  for (size_t i = 0; i < list.size(); ++i) {
    j[i] = list[i].second;
    w[i] = list[i].first / sum;
  }
}

bool objectSkinned(const Mesh& m, int obj)
{
  for (const Face& f : m.faces)
    if (f.obj == obj)
      for (int vi : f.v)
        for (const auto& kv : m.verts[size_t(vi)].weights)
          if (kv.first >= 1 && kv.first <= int(m.anim.bones.size()) && kv.second > 0 &&
              m.anim.bones[kv.first - 1].deform)
            return true;
  return false;
}

// the baked frames of each action
struct Baked {
  std::string name;
  int frames = 0;
  std::vector<std::map<int, Mat34>> obj;     // per frame: object -> world matrix
  std::vector<std::vector<Mat34>> joint;     // per frame: bone (0-based) -> local to its parent joint
};

std::vector<Baked> bake(const Mesh& m)
{
  std::vector<Baked> out;
  Mesh mm = m;
  const int n = int(actions(mm).size());
  for (int j = 1; j <= n; ++j) {
    setAction(mm, j);
    const Action& a = mm.anim.actions[size_t(j - 1)];
    const int last = lastFrame(mm);
    if (last <= 0) continue;
    Baked b;
    b.name = a.name;
    b.frames = std::max(2, a.len > 0 ? a.len : last);
    const std::vector<Bone>& bones = mm.anim.bones;
    for (int f = 1; f <= b.frames; ++f) {
      b.obj.push_back(objMats(mm, f));
      const std::vector<Mat34> W = boneMats(mm, f);
      std::vector<Mat34> G(bones.size()), L(bones.size());
      for (size_t i = 0; i < bones.size(); ++i) G[i] = matMul(W[i], matTranslate(bones[i].head));
      for (size_t i = 0; i < bones.size(); ++i) {
        const int p = bones[i].parent;
        L[i] = p >= 1 && p <= int(bones.size()) ? matMul(inverseOf(G[size_t(p - 1)]), G[i]) : G[i];
      }
      b.joint.push_back(L);
    }
    out.push_back(b);
  }
  return out;
}

// The motion of the skinned objects in an action, for the armature root: engines ignore
// the transform of a skinned mesh's own node. Empty: they do not move, or they move apart.
std::vector<Mat34> skinnedMotion(const Mesh& m, const Baked& b, const std::vector<int>& ids)
{
  std::vector<Mat34> out;
  bool moves = false;
  for (int id : ids) {
    if (!objectSkinned(m, id)) continue;
    std::vector<Mat34> mats;
    for (const auto& fm : b.obj) {
      auto it = fm.find(id);
      mats.push_back(it != fm.end() ? it->second : matIdent());
      if (!isIdentity(mats.back())) moves = true;
    }
    if (out.empty()) {
      out = mats;
      continue;
    }
    for (size_t f = 0; f < mats.size(); ++f)
      for (int k = 0; k < 12; ++k)
        if (std::abs(mats[f][k] - out[f][k]) > 1e-9) return {};
  }
  return moves ? out : std::vector<Mat34>();
}

// ===== glTF 2.0 =====

class GltfWriter {
public:
  GltfWriter(const Mesh& m, const ExportOptions& o, bool binary) : m_m(m), m_o(o), m_glb(binary) { }

  std::string write()
  {
    const std::vector<int> ids = objectIds(m_m);
    const std::vector<Bone>& bones = m_m.anim.bones;
    const bool rig = m_o.animation && !bones.empty();
    const bool tex = m_o.materials && !m_o.texturePNG.empty();

    // the materials: the sprite's texture (one sided, two sided) and the model's own
    m_out = outMaterials(m_m, true);
    for (const OutMat& om : m_out.list) {
      const Material* mt = om.mat ? &m_m.materials[size_t(om.mat - 1)] : nullptr;
      if (!mt) {
        std::string mat = "{\"name\":" + jsonStr(om.name) + ",\"pbrMetallicRoughness\":{";
        if (tex) mat += "\"baseColorTexture\":{\"index\":" + std::to_string(texture(-1, nullptr)) + "},";
        else mat += "\"baseColorFactor\":[0.8,0.8,0.8,1],";
        mat += "\"metallicFactor\":0,\"roughnessFactor\":1}";
        if (om.ds) mat += ",\"doubleSided\":true";
        m_materials.push_back(mat + "}");
        continue;
      }
      const ExportMaps maps = size_t(om.mat - 1) < m_o.maps.size() ? m_o.maps[size_t(om.mat - 1)] : ExportMaps();
      auto img = [&](int k) { return k >= 0 && size_t(k) < m_o.images.size() && !m_o.images[size_t(k)].png.empty(); };
      std::string mat = "{\"name\":" + jsonStr(mt->name) + ",\"pbrMetallicRoughness\":{\"baseColorFactor\":[" +
                        num(mt->color[0]) + "," + num(mt->color[1]) + "," + num(mt->color[2]) + "," + num(mt->color[3]) + "],";
      if (img(maps.base)) mat += "\"baseColorTexture\":{\"index\":" + std::to_string(texture(maps.base, mt)) + "},";
      mat += "\"metallicFactor\":" + num(mt->metallic) + ",\"roughnessFactor\":" + num(mt->roughness) + "}";
      if (img(maps.normal))
        mat += ",\"normalTexture\":{\"index\":" + std::to_string(texture(maps.normal, mt)) + ",\"scale\":" + num(mt->normalScale) + "}";
      const bool emits = mt->emission[0] > 0 || mt->emission[1] > 0 || mt->emission[2] > 0;
      if (img(maps.emission)) mat += ",\"emissiveTexture\":{\"index\":" + std::to_string(texture(maps.emission, mt)) + "}";
      if (emits)
        mat += ",\"emissiveFactor\":[" + num(mt->emission[0]) + "," + num(mt->emission[1]) + "," + num(mt->emission[2]) + "]";
      if (mt->alphaMode == kAlphaClip) mat += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":" + num(mt->alphaCutoff);
      else if (mt->alphaMode == kAlphaBlend) mat += ",\"alphaMode\":\"BLEND\"";
      if (!mt->backfaceCulling) mat += ",\"doubleSided\":true";
      std::vector<std::string> ext;
      if (mt->unlit) {
        ext.push_back("\"KHR_materials_unlit\":{}");
        m_ext.insert("KHR_materials_unlit");
      }
      if (emits && mt->emissionStrength != 1) {
        ext.push_back("\"KHR_materials_emissive_strength\":{\"emissiveStrength\":" + num(mt->emissionStrength) + "}");
        m_ext.insert("KHR_materials_emissive_strength");
      }
      if (!ext.empty()) mat += ",\"extensions\":{" + join(ext) + "}";
      m_materials.push_back(mat + "}");
    }

    // the meshes and their nodes
    std::vector<int> sceneNodes;
    std::map<int, int> objNode;
    bool anySkin = false;
    for (int id : ids) {
      const bool skinned = rig && objectSkinned(m_m, id);
      anySkin = anySkin || skinned;
      const int meshIdx = mesh(id, skinned);
      const int node = int(m_nodes.size());
      m_nodes.push_back("{\"name\":" + jsonStr(nameOf(m_m, id)) + ",\"mesh\":" + std::to_string(meshIdx) +
                        (skinned ? ",\"skin\":0" : "") + "}");
      objNode[id] = node;
      sceneNodes.push_back(node);
    }

    // the skeleton: a root joint, then one joint per bone
    int rootJoint = -1;
    std::vector<int> jointNode;
    if (rig) {
      rootJoint = int(m_nodes.size());
      m_nodes.push_back("");
      for (size_t i = 0; i < bones.size(); ++i) {
        jointNode.push_back(int(m_nodes.size()));
        m_nodes.push_back("");
      }
      std::vector<std::vector<int>> kids(bones.size() + 1);
      for (size_t i = 0; i < bones.size(); ++i) {
        const int p = bones[i].parent;
        kids[p >= 1 && p <= int(bones.size()) ? size_t(p) : 0].push_back(jointNode[i]);
      }
      auto children = [&](size_t k) {
        if (kids[k].empty()) return std::string();
        std::string s = ",\"children\":[";
        for (size_t i = 0; i < kids[k].size(); ++i) s += (i ? "," : "") + std::to_string(kids[k][i]);
        return s + "]";
      };
      m_nodes[size_t(rootJoint)] = "{\"name\":\"Armature\"" + children(0) + "}";
      for (size_t i = 0; i < bones.size(); ++i) {
        const int p = bones[i].parent;
        Vec3 t = bones[i].head;
        if (p >= 1 && p <= int(bones.size()))
          for (int k = 0; k < 3; ++k) t[k] -= bones[size_t(p - 1)].head[k];
        m_nodes[size_t(jointNode[i])] = "{\"name\":" + jsonStr(bones[i].name) + ",\"translation\":[" + num(t[0]) +
                                        "," + num(t[1]) + "," + num(t[2]) + "]" + children(i + 1) + "}";
      }
      sceneNodes.push_back(rootJoint);
      // the skin: joint 0 is the root, then the bones; bind = their heads
      std::string ibm;
      auto mat4 = [&](double tx, double ty, double tz) {
        const float v[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, float(tx), float(ty), float(tz), 1};
        for (float f : v) put(ibm, f);
      };
      mat4(0, 0, 0);
      for (const Bone& b : bones) mat4(-b.head[0], -b.head[1], -b.head[2]);
      const int acc = accessor(view(ibm, 0), 5126, bones.size() + 1, "MAT4", "");
      std::string joints = std::to_string(rootJoint);
      for (int jn : jointNode) joints += "," + std::to_string(jn);
      if (anySkin)
        m_skins.push_back("{\"name\":\"Armature\",\"inverseBindMatrices\":" + std::to_string(acc) +
                          ",\"skeleton\":" + std::to_string(rootJoint) + ",\"joints\":[" + joints + "]}");
    }

    // the actions; the armature root carries the motion of the skinned objects
    const std::vector<Baked> baked = m_o.animation ? bake(m_m) : std::vector<Baked>();
    bool rootMoves = false;
    for (const Baked& b : baked)
      if (rig && !skinnedMotion(m_m, b, ids).empty()) rootMoves = true;
    if (!baked.empty())
      for (const Baked& b : baked) {
        const std::vector<Mat34> skinMove = rig ? skinnedMotion(m_m, b, ids) : std::vector<Mat34>();
        std::string times;
        for (int f = 0; f < b.frames; ++f) put(times, float(f / std::max(1.0, m_o.fps)));
        const int input = accessor(view(times, 0), 5126, size_t(b.frames), "SCALAR",
                                   ",\"min\":[0],\"max\":[" + num((b.frames - 1) / std::max(1.0, m_o.fps)) + "]");
        std::vector<std::string> samplers, channels;
        auto track = [&](int node, const std::vector<Mat34>& mats) {
          std::string tt, rr, ss;
          std::array<double, 4> prev{{0, 0, 0, 1}};
          for (const Mat34& mt : mats) {
            Vec3 t, s;
            std::array<double, 4> q;
            decompose(mt, t, q, s);
            if (q[0] * prev[0] + q[1] * prev[1] + q[2] * prev[2] + q[3] * prev[3] < 0)
              for (double& c : q) c = -c;
            prev = q;
            for (int k = 0; k < 3; ++k) put(tt, float(t[k]));
            for (int k = 0; k < 4; ++k) put(rr, float(q[size_t(k)]));
            for (int k = 0; k < 3; ++k) put(ss, float(s[k]));
          }
          const char* paths[3] = {"translation", "rotation", "scale"};
          const std::string* data[3] = {&tt, &rr, &ss};
          for (int k = 0; k < 3; ++k) {
            const int out = accessor(view(*data[k], 0), 5126, mats.size(), k == 1 ? "VEC4" : "VEC3", "");
            channels.push_back("{\"sampler\":" + std::to_string(samplers.size()) + ",\"target\":{\"node\":" +
                               std::to_string(node) + ",\"path\":\"" + paths[k] + "\"}}");
            samplers.push_back("{\"input\":" + std::to_string(input) + ",\"output\":" + std::to_string(out) +
                               ",\"interpolation\":\"LINEAR\"}");
          }
        };
        for (int id : ids) {
          if (!skinMove.empty() && objectSkinned(m_m, id)) continue;
          bool moves = false;
          std::vector<Mat34> mats;
          for (const auto& fm : b.obj) {
            auto it = fm.find(id);
            mats.push_back(it != fm.end() ? it->second : matIdent());
            if (!isIdentity(mats.back())) moves = true;
          }
          if (moves) track(objNode[id], mats);
        }
        if (rootMoves)
          track(rootJoint, skinMove.empty() ? std::vector<Mat34>(size_t(b.frames), matIdent()) : skinMove);
        if (rig)
          for (size_t i = 0; i < bones.size(); ++i) {
            std::vector<Mat34> mats;
            for (const auto& fj : b.joint) mats.push_back(fj[i]);
            track(jointNode[i], mats);
          }
        if (channels.empty()) continue;
        m_anims.push_back("{\"name\":" + jsonStr(b.name) + ",\"samplers\":[" + join(samplers) + "],\"channels\":[" +
                          join(channels) + "]}");
      }

    // the lights (KHR_lights_punctual): a node each, its -Z along the light
    std::vector<std::string> lights;
    for (const Light& l : m_m.lights) {
      if (l.flags & kNoRender) continue;
      const Vec3 d = lightDirection(l);
      // the turn from -Z to d
      std::array<double, 4> q{{0, 0, 0, 1}};
      const double c = -d[2];
      if (c < -0.999999)
        q = {{0, 1, 0, 0}};
      else {
        const Vec3 a = cross(Vec3{{0, 0, -1}}, d);
        const double s = std::sqrt((1 + c) * 2);
        q = {{a[0] / s, a[1] / s, a[2] / s, s / 2}};
      }
      const double k = 1 / 255.0;
      std::string e = "{\"name\":" + jsonStr(l.name) + ",\"type\":\"" +
                      (l.type == kLightSun ? "directional" : l.type == kLightSpot ? "spot" : "point") +
                      "\",\"color\":[" + num((l.color & 255) * k) + "," + num(((l.color >> 8) & 255) * k) + "," +
                      num(((l.color >> 16) & 255) * k) + "],\"intensity\":" +
                      // a sun in lux; watts as candela over the whole sphere (W / 4 pi)
                      num(l.type == kLightSun ? l.power : l.power / (4 * 3.14159265358979323846));
      if (l.type == kLightSpot) {
        const double outer = std::max(1.0, std::min(180.0, l.spotSize)) / 2 * 3.14159265358979323846 / 180;
        e += ",\"spot\":{\"innerConeAngle\":" + num(outer * (1 - std::max(0.0, std::min(1.0, l.spotBlend)))) +
             ",\"outerConeAngle\":" + num(outer) + "}";
      }
      lights.push_back(e + "}");
      m_nodes.push_back("{\"name\":" + jsonStr(l.name) + ",\"translation\":[" + num(l.pos[0]) + "," + num(l.pos[1]) +
                        "," + num(l.pos[2]) + "],\"rotation\":[" + num(q[0]) + "," + num(q[1]) + "," + num(q[2]) + "," +
                        num(q[3]) + "],\"extensions\":{\"KHR_lights_punctual\":{\"light\":" +
                        std::to_string(lights.size() - 1) + "}}}");
      sceneNodes.push_back(int(m_nodes.size()) - 1);
    }
    if (!lights.empty()) m_ext.insert("KHR_lights_punctual");

    // the document
    std::string j = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Libre 3D Modeler\"},\"scene\":0,";
    std::string sn;
    for (size_t i = 0; i < sceneNodes.size(); ++i) sn += (i ? "," : "") + std::to_string(sceneNodes[i]);
    j += "\"scenes\":[{\"name\":\"Scene\",\"nodes\":[" + sn + "]}]";
    auto list = [&](const char* key, const std::vector<std::string>& v) {
      if (!v.empty()) j += std::string(",\"") + key + "\":[" + join(v) + "]";
    };
    if (!m_ext.empty()) {
      std::vector<std::string> used;
      for (const std::string& e : m_ext) used.push_back(jsonStr(e));
      list("extensionsUsed", used);
    }
    if (!lights.empty()) j += ",\"extensions\":{\"KHR_lights_punctual\":{\"lights\":[" + join(lights) + "]}}";
    list("nodes", m_nodes);
    list("meshes", m_meshes);
    list("materials", m_materials);
    list("textures", m_textures);
    list("samplers", m_samplers);
    list("images", m_images);
    list("skins", m_skins);
    list("animations", m_anims);
    list("accessors", m_accessors);
    list("bufferViews", m_views);
    while (m_bin.size() % 4) m_bin += '\0';
    j += ",\"buffers\":[{\"byteLength\":" + std::to_string(m_bin.size());
    if (!m_glb) j += ",\"uri\":\"data:application/octet-stream;base64," + base64(m_bin) + "\"";
    j += "}]}";
    if (!m_glb) return j;

    while (j.size() % 4) j += ' ';
    std::string glb = "glTF";
    put(glb, uint32_t(2));
    put(glb, uint32_t(12 + 8 + j.size() + 8 + m_bin.size()));
    put(glb, uint32_t(j.size()));
    put(glb, uint32_t(0x4E4F534A));
    glb += j;
    put(glb, uint32_t(m_bin.size()));
    put(glb, uint32_t(0x004E4942));
    glb += m_bin;
    return glb;
  }

private:
  static std::string join(const std::vector<std::string>& v)
  {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + v[i];
    return s;
  }

  // a texture: an image (-1: the sprite's) with the sampler of the material (each pair once)
  int texture(int image, const Material* mt)
  {
    const bool linear = mt && mt->linear;
    const int wrap = mt ? mt->wrap : kWrapRepeat;
    const int sk = (linear ? 8 : 0) + wrap;
    auto si = m_samplerOf.find(sk);
    if (si == m_samplerOf.end()) {
      const char* w = wrap == kWrapClamp ? "33071" : wrap == kWrapMirror ? "33648" : "10497";
      m_samplers.push_back(std::string("{\"magFilter\":") + (linear ? "9729,\"minFilter\":9987" : "9728,\"minFilter\":9728") +
                           ",\"wrapS\":" + w + ",\"wrapT\":" + w + "}");
      si = m_samplerOf.emplace(sk, int(m_samplers.size()) - 1).first;
    }
    auto ii = m_imageOf.find(image);
    if (ii == m_imageOf.end()) {
      const std::vector<unsigned char>& png = image < 0 ? m_o.texturePNG : m_o.images[size_t(image)].png;
      std::string bytes(png.begin(), png.end());
      if (m_glb) m_images.push_back("{\"bufferView\":" + std::to_string(view(bytes, 0)) + ",\"mimeType\":\"image/png\"}");
      else m_images.push_back("{\"uri\":\"data:image/png;base64," + base64(bytes) + "\"}");
      ii = m_imageOf.emplace(image, int(m_images.size()) - 1).first;
    }
    const auto key = std::make_pair(ii->second, si->second);
    auto ti = m_textureOf.find(key);
    if (ti == m_textureOf.end()) {
      m_textures.push_back("{\"sampler\":" + std::to_string(si->second) + ",\"source\":" + std::to_string(ii->second) + "}");
      ti = m_textureOf.emplace(key, int(m_textures.size()) - 1).first;
    }
    return ti->second;
  }

  int view(const std::string& bytes, int target)
  {
    while (m_bin.size() % 4) m_bin += '\0';
    const size_t off = m_bin.size();
    m_bin += bytes;
    m_views.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(off) + ",\"byteLength\":" +
                      std::to_string(bytes.size()) + (target ? ",\"target\":" + std::to_string(target) : "") + "}");
    return int(m_views.size()) - 1;
  }

  int accessor(int v, int ct, size_t count, const char* type, const std::string& extra)
  {
    m_accessors.push_back("{\"bufferView\":" + std::to_string(v) + ",\"componentType\":" + std::to_string(ct) +
                          ",\"count\":" + std::to_string(count) + ",\"type\":\"" + type + "\"" + extra + "}");
    return int(m_accessors.size()) - 1;
  }

  int mesh(int id, bool skinned)
  {
    std::map<int, Corners> c;   // by material written
    const std::vector<std::vector<Vec3>> cn = cornerNormals(m_m);
    for (const Face& f : m_m.faces)
      if (f.obj == id) addFace(c[m_out.of(m_m, f)], m_m, f, cn[size_t(&f - m_m.faces.data())]);
    std::vector<std::string> prims;
    for (const auto& ck : c) {
      const int ds = ck.first;   // the material's number
      const Corners& k = ck.second;
      if (k.tris.empty()) continue;
      std::string pos, nrm, uv, joints, weights, idx;
      Vec3 lo{{1e30, 1e30, 1e30}}, hi{{-1e30, -1e30, -1e30}};
      for (size_t i = 0; i < k.vert.size(); ++i) {
        const Vertex& v = m_m.verts[size_t(k.vert[i])];
        for (int a = 0; a < 3; ++a) {
          put(pos, float(v.p[a]));
          lo[a] = std::min(lo[a], double(float(v.p[a])));
          hi[a] = std::max(hi[a], double(float(v.p[a])));
          put(nrm, float(k.nrm[i][a]));
        }
        put(uv, float(k.uv[i].u / std::max(1, m_o.tw)));
        put(uv, float(k.uv[i].v / std::max(1, m_o.th)));
        if (skinned) {
          std::array<int, 4> jj;
          std::array<double, 4> ww;
          vertexJoints(m_m, v, jj, ww);
          for (int a = 0; a < 4; ++a) {
            put(joints, uint16_t(jj[size_t(a)]));
            put(weights, float(ww[size_t(a)]));
          }
        }
      }
      for (const auto& t : k.tris)
        for (uint32_t i : t) put(idx, i);
      const size_t n = k.vert.size();
      const int aPos = accessor(view(pos, 34962), 5126, n, "VEC3",
                                ",\"min\":[" + num(lo[0]) + "," + num(lo[1]) + "," + num(lo[2]) + "],\"max\":[" +
                                  num(hi[0]) + "," + num(hi[1]) + "," + num(hi[2]) + "]");
      const int aNrm = accessor(view(nrm, 34962), 5126, n, "VEC3", "");
      const int aUV = accessor(view(uv, 34962), 5126, n, "VEC2", "");
      std::string attrs = "\"POSITION\":" + std::to_string(aPos) + ",\"NORMAL\":" + std::to_string(aNrm) +
                          ",\"TEXCOORD_0\":" + std::to_string(aUV);
      if (skinned) {
        attrs += ",\"JOINTS_0\":" + std::to_string(accessor(view(joints, 34962), 5123, n, "VEC4", ""));
        attrs += ",\"WEIGHTS_0\":" + std::to_string(accessor(view(weights, 34962), 5126, n, "VEC4", ""));
      }
      const int aIdx = accessor(view(idx, 34963), 5125, k.tris.size() * 3, "SCALAR", "");
      prims.push_back("{\"attributes\":{" + attrs + "},\"indices\":" + std::to_string(aIdx) + ",\"material\":" +
                      std::to_string(ds) + ",\"mode\":4}");
    }
    m_meshes.push_back("{\"name\":" + jsonStr(nameOf(m_m, id)) + ",\"primitives\":[" + join(prims) + "]}");
    return int(m_meshes.size()) - 1;
  }

  const Mesh& m_m;
  const ExportOptions& m_o;
  bool m_glb;
  std::string m_bin;
  std::vector<std::string> m_views, m_accessors, m_nodes, m_meshes, m_materials, m_textures, m_samplers,
    m_images, m_skins, m_anims;
  OutMats m_out;
  std::set<std::string> m_ext;
  std::map<int, int> m_samplerOf, m_imageOf;
  std::map<std::pair<int, int>, int> m_textureOf;
};

// ===== FBX (binary 7.4) =====

struct FbxOut {
  std::string name;
  std::string props;
  uint32_t count = 0;
  std::vector<FbxOut> kids;

  FbxOut& add(const std::string& n)
  {
    kids.emplace_back();
    kids.back().name = n;
    return kids.back();
  }
  FbxOut& i32(int v) { props += 'I'; put(props, int32_t(v)); ++count; return *this; }
  FbxOut& i64(long long v) { props += 'L'; put(props, int64_t(v)); ++count; return *this; }
  FbxOut& f64(double v) { props += 'D'; put(props, v); ++count; return *this; }
  FbxOut& boolean(bool v) { props += 'C'; props += char(v ? 1 : 0); ++count; return *this; }
  FbxOut& str(const std::string& s)
  {
    props += 'S';
    put(props, uint32_t(s.size()));
    props += s;
    ++count;
    return *this;
  }
  FbxOut& raw(const std::string& s)
  {
    props += 'R';
    put(props, uint32_t(s.size()));
    props += s;
    ++count;
    return *this;
  }
  FbxOut& arrD(const std::vector<double>& a)
  {
    props += 'd';
    put(props, uint32_t(a.size()));
    put(props, uint32_t(0));
    put(props, uint32_t(a.size() * 8));
    for (double v : a) put(props, v);
    ++count;
    return *this;
  }
  FbxOut& arrI(const std::vector<int>& a)
  {
    props += 'i';
    put(props, uint32_t(a.size()));
    put(props, uint32_t(0));
    put(props, uint32_t(a.size() * 4));
    for (int v : a) put(props, int32_t(v));
    ++count;
    return *this;
  }
  FbxOut& arrL(const std::vector<long long>& a)
  {
    props += 'l';
    put(props, uint32_t(a.size()));
    put(props, uint32_t(0));
    put(props, uint32_t(a.size() * 8));
    for (long long v : a) put(props, int64_t(v));
    ++count;
    return *this;
  }
  FbxOut& arrF(const std::vector<float>& a)
  {
    props += 'f';
    put(props, uint32_t(a.size()));
    put(props, uint32_t(0));
    put(props, uint32_t(a.size() * 4));
    for (float v : a) put(props, v);
    ++count;
    return *this;
  }
};

void writeFbxNode(std::string& out, const FbxOut& n)
{
  const size_t start = out.size();
  put(out, uint32_t(0));   // end offset, set below
  put(out, uint32_t(n.count));
  put(out, uint32_t(n.props.size()));
  out += char(n.name.size());
  out += n.name;
  out += n.props;
  for (const FbxOut& k : n.kids) writeFbxNode(out, k);
  // the FBX SDK needs the end-of-block record on the animation stacks and layers
  // even without children, else it drops every animation (Blender does the same)
  const bool alwaysBlock = n.name == "AnimationStack" || n.name == "AnimationLayer";
  if (!n.kids.empty() || n.count == 0 || alwaysBlock) out.append(13, '\0');
  const uint32_t end = uint32_t(out.size());
  std::memcpy(&out[start], &end, 4);
}

// Properties70 entries
FbxOut& pInt(FbxOut& p70, const std::string& name, int v)
{
  return p70.add("P").str(name).str("int").str("Integer").str("").i32(v);
}
FbxOut& pDouble(FbxOut& p70, const std::string& name, double v)
{
  return p70.add("P").str(name).str("double").str("Number").str("").f64(v);
}
FbxOut& pVec(FbxOut& p70, const std::string& name, const char* type, const char* type2, const char* flags, const Vec3& v)
{
  return p70.add("P").str(name).str(type).str(type2).str(flags).f64(v[0]).f64(v[1]).f64(v[2]);
}
FbxOut& pStr(FbxOut& p70, const std::string& name, const char* type, const char* type2, const std::string& v)
{
  return p70.add("P").str(name).str(type).str(type2).str("").str(v);
}

std::string fbxName(const std::string& name, const char* cls)
{
  return name + std::string("\0\x01", 2) + cls;
}

// 1 second in FBX time
constexpr long long kFbxSecond = 46186158000LL;

class FbxWriter {
public:
  // dir: the folder of the model (ends with a slash, or empty)
  FbxWriter(const Mesh& m, const ExportOptions& o, const std::string& dir) : m_m(m), m_o(o), m_dir(dir) { }

  std::string write()
  {
    const std::vector<int> ids = objectIds(m_m);
    const std::vector<Bone>& bones = m_m.anim.bones;
    const bool rig = m_o.animation && !bones.empty();
    const bool tex = m_o.materials;
    std::vector<Baked> baked;
    if (m_o.animation) baked = bake(m_m);
    long long maxTime = kFbxSecond;
    for (const Baked& b : baked)
      maxTime = std::max(maxTime, (long long)((b.frames - 1) / std::max(1.0, m_o.fps) * kFbxSecond));

    FbxOut root;
    FbxOut& hx = root.add("FBXHeaderExtension");
    hx.add("FBXHeaderVersion").i32(1003);
    hx.add("FBXVersion").i32(7400);
    FbxOut& ts = hx.add("CreationTimeStamp");
    ts.add("Version").i32(1000);
    ts.add("Year").i32(1970); ts.add("Month").i32(1); ts.add("Day").i32(1);
    ts.add("Hour").i32(10); ts.add("Minute").i32(0); ts.add("Second").i32(0); ts.add("Millisecond").i32(0);
    hx.add("Creator").str("Libre 3D Modeler");
    root.add("FileId").raw(std::string("\x28\xb3\x2a\xeb\xb6\x24\xcc\xc2\xbf\xc8\xb0\x2a\xa9\x2b\xfc\xf1", 16));
    root.add("CreationTime").str("1970-01-01 10:00:00:000");
    root.add("Creator").str("Libre 3D Modeler");

    FbxOut& gs = root.add("GlobalSettings");
    gs.add("Version").i32(1000);
    FbxOut& g70 = gs.add("Properties70");
    pInt(g70, "UpAxis", 1); pInt(g70, "UpAxisSign", 1);
    pInt(g70, "FrontAxis", 2); pInt(g70, "FrontAxisSign", 1);
    pInt(g70, "CoordAxis", 0); pInt(g70, "CoordAxisSign", 1);
    pInt(g70, "OriginalUpAxis", 1); pInt(g70, "OriginalUpAxisSign", 1);
    pDouble(g70, "UnitScaleFactor", 100);
    pDouble(g70, "OriginalUnitScaleFactor", 100);
    g70.add("P").str("TimeMode").str("enum").str("").str("").i32(14);   // custom frame rate
    g70.add("P").str("TimeSpanStart").str("KTime").str("Time").str("").i64(0);
    g70.add("P").str("TimeSpanStop").str("KTime").str("Time").str("").i64(maxTime);
    g70.add("P").str("CustomFrameRate").str("double").str("Number").str("").f64(m_o.fps);

    FbxOut& docs = root.add("Documents");
    docs.add("Count").i32(1);
    FbxOut& doc = docs.add("Document").i64(newId()).str("").str("Scene");
    doc.add("Properties70");
    doc.add("RootNode").i64(0);
    root.add("References");

    FbxOut defs;   // filled at the end, with the counts
    FbxOut& objects = m_objects;
    objects.name = "Objects";
    FbxOut& conns = m_conns;
    conns.name = "Connections";

    // the materials: the sprite's texture for faces without one, and the model's own
    std::vector<long long> matIds;
    std::map<std::string, long long> texOf;   // each image once
    auto texture = [&](const std::string& file, const std::vector<unsigned char>& png, const std::string& key) {
      auto it = texOf.find(key);
      if (it != texOf.end()) return it->second;
      const long long texId = newId(), vidId = newId();
      FbxOut& t = objects.add("Texture").i64(texId).str(fbxName(file, "Texture")).str("");
      t.add("Type").str("TextureVideoClip");
      t.add("Version").i32(202);
      t.add("TextureName").str(fbxName(file, "Texture"));
      FbxOut& tp = t.add("Properties70");
      pInt(tp, "UseMaterial", 1);
      t.add("Media").str(fbxName(file, "Video"));
      // the full path and the name, as Blender writes them: the importers that miss the
      // file next to the model then take the embedded copy (Content)
      t.add("FileName").str(m_dir + file);
      t.add("RelativeFilename").str(file);
      t.add("ModelUVTranslation").f64(0).f64(0);
      t.add("ModelUVScaling").f64(1).f64(1);
      t.add("Texture_Alpha_Source").str("None");
      t.add("Cropping").i32(0).i32(0).i32(0).i32(0);
      FbxOut& v = objects.add("Video").i64(vidId).str(fbxName(file, "Video")).str("Clip");
      v.add("Type").str("Clip");
      FbxOut& vp = v.add("Properties70");
      pStr(vp, "Path", "KString", "XRefUrl", m_dir + file);
      pStr(vp, "RelPath", "KString", "XRefUrl", file);
      v.add("UseMipMap").i32(0);
      v.add("Filename").str(m_dir + file);
      v.add("RelativeFilename").str(file);
      if (!png.empty()) v.add("Content").raw(std::string(png.begin(), png.end()));
      count("Texture");
      count("Video");
      link("OO", vidId, texId);
      return texOf[key] = texId;
    };
    if (tex) {
      m_out = outMaterials(m_m, false);
      for (const OutMat& om : m_out.list) {
        const Material* mt = om.mat ? &m_m.materials[size_t(om.mat - 1)] : nullptr;
        const long long matId = newId();
        matIds.push_back(matId);
        FbxOut& mat = objects.add("Material").i64(matId).str(fbxName(om.name, "Material")).str("");
        mat.add("Version").i32(102);
        mat.add("ShadingModel").str("lambert");
        mat.add("MultiLayer").i32(0);
        FbxOut& p = mat.add("Properties70");
        count("Material");
        if (!mt) {
          pVec(p, "DiffuseColor", "Color", "", "A", {{0.8, 0.8, 0.8}});
          pDouble(p, "DiffuseFactor", 1);
          if (!m_o.textureFile.empty())
            link("OP", texture(m_o.textureFile, m_o.texturePNG, "sprite"), matId, "DiffuseColor");
          continue;
        }
        pVec(p, "DiffuseColor", "Color", "", "A", {{mt->color[0], mt->color[1], mt->color[2]}});
        pDouble(p, "DiffuseFactor", 1);
        if (mt->color[3] < 1) pDouble(p, "Opacity", mt->color[3]);
        pVec(p, "EmissiveColor", "Color", "", "A", {{mt->emission[0], mt->emission[1], mt->emission[2]}});
        pDouble(p, "EmissiveFactor", mt->emissionStrength);
        const ExportMaps maps = size_t(om.mat - 1) < m_o.maps.size() ? m_o.maps[size_t(om.mat - 1)] : ExportMaps();
        auto add = [&](int k, const char* prop) {
          if (k < 0 || size_t(k) >= m_o.images.size() || m_o.images[size_t(k)].file.empty()) return;
          const ExportImage& im = m_o.images[size_t(k)];
          link("OP", texture(im.file, im.png, "image:" + std::to_string(k)), matId, prop);
        };
        add(maps.base, "DiffuseColor");
        add(maps.normal, "NormalMap");
        add(maps.emission, "EmissiveColor");
      }
    }

    // the skeleton: a null "Armature", then the bones as limb nodes
    std::vector<long long> boneModel(bones.size(), 0);
    long long armId = 0;
    if (rig) {
      armId = newId();
      FbxOut& a = objects.add("Model").i64(armId).str(fbxName("Armature", "Model")).str("Null");
      a.add("Version").i32(232);
      a.add("Properties70");
      a.add("Shading").boolean(true);
      a.add("Culling").str("CullingOff");
      count("Model");
      link("OO", armId, 0);
      for (size_t i = 0; i < bones.size(); ++i) boneModel[i] = newId();
      for (size_t i = 0; i < bones.size(); ++i) {
        const int p = bones[i].parent;
        const bool hasParent = p >= 1 && p <= int(bones.size());
        Vec3 t = bones[i].head;
        if (hasParent)
          for (int k = 0; k < 3; ++k) t[k] -= bones[size_t(p - 1)].head[k];
        const long long attr = newId();
        FbxOut& na = objects.add("NodeAttribute").i64(attr).str(fbxName(bones[i].name, "NodeAttribute")).str("LimbNode");
        na.add("TypeFlags").str("Skeleton");
        FbxOut& nap = na.add("Properties70");
        const Vec3 d{{bones[i].tail[0] - bones[i].head[0], bones[i].tail[1] - bones[i].head[1], bones[i].tail[2] - bones[i].head[2]}};
        pDouble(nap, "Size", std::sqrt(dot(d, d)));
        count("NodeAttribute");
        FbxOut& bm = objects.add("Model").i64(boneModel[i]).str(fbxName(bones[i].name, "Model")).str("LimbNode");
        bm.add("Version").i32(232);
        FbxOut& bp = bm.add("Properties70");
        pVec(bp, "Lcl Translation", "Lcl Translation", "", "A", t);
        bm.add("Shading").boolean(true);
        bm.add("Culling").str("CullingOff");
        count("Model");
        link("OO", attr, boneModel[i]);
        link("OO", boneModel[i], hasParent ? boneModel[size_t(p - 1)] : armId);
      }
      for (size_t i = 0; i < bones.size(); ++i) m_poseNodes.push_back({boneModel[i], bones[i].head});
    }

    // the objects: a model and its geometry (and its skin)
    std::map<int, long long> objModel;
    for (int id : ids) {
      const long long modelId = newId(), geoId = newId();
      objModel[id] = modelId;
      const std::string name = nameOf(m_m, id);
      FbxOut& g = objects.add("Geometry").i64(geoId).str(fbxName(name, "Geometry")).str("Mesh");
      std::vector<double> verts;
      std::map<int, int> local;
      std::vector<int> back;
      std::vector<int> poly;
      std::vector<double> normals, uvs;
      std::vector<int> uvIdx;
      const std::vector<std::vector<Vec3>> cn = cornerNormals(m_m);
      auto addPoly = [&](const Face& f, bool rev) {
        const std::vector<Vec3>& fn = cn[size_t(&f - m_m.faces.data())];
        const size_t k = f.v.size();
        for (size_t i = 0; i < k; ++i) {
          const size_t c = rev ? k - 1 - i : i;
          const int vi = f.v[c];
          auto it = local.find(vi);
          if (it == local.end()) {
            it = local.emplace(vi, int(back.size())).first;
            back.push_back(vi);
            for (int a = 0; a < 3; ++a) verts.push_back(m_m.verts[size_t(vi)].p[a]);
          }
          poly.push_back(i + 1 == k ? ~it->second : it->second);
          for (int a = 0; a < 3; ++a) normals.push_back(rev ? -fn[c][a] : fn[c][a]);
          const UV t = c < f.uv.size() ? f.uv[c] : UV();
          uvs.push_back(t.u / std::max(1, m_o.tw));
          uvs.push_back(1 - t.v / std::max(1, m_o.th));
          uvIdx.push_back(int(uvIdx.size()));
        }
      };
      // the object's materials, in the order its polygons number them
      std::vector<int> objMats, polyMat;
      std::map<int, int> localMat;
      for (const Face& f : m_m.faces)
        if (f.obj == id) {
          int lm = 0;
          if (tex) {
            const int om = m_out.of(m_m, f);
            auto it = localMat.find(om);
            if (it == localMat.end()) {
              it = localMat.emplace(om, int(objMats.size())).first;
              objMats.push_back(om);
            }
            lm = it->second;
          }
          addPoly(f, false);
          polyMat.push_back(lm);
          if (f.doubleSided) {
            addPoly(f, true);
            polyMat.push_back(lm);
          }
        }
      g.add("Vertices").arrD(verts);
      g.add("PolygonVertexIndex").arrI(poly);
      g.add("GeometryVersion").i32(124);
      FbxOut& ln = g.add("LayerElementNormal").i32(0);
      ln.add("Version").i32(101);
      ln.add("Name").str("");
      ln.add("MappingInformationType").str("ByPolygonVertex");
      ln.add("ReferenceInformationType").str("Direct");
      ln.add("Normals").arrD(normals);
      FbxOut& lu = g.add("LayerElementUV").i32(0);
      lu.add("Version").i32(101);
      lu.add("Name").str("UVMap");
      lu.add("MappingInformationType").str("ByPolygonVertex");
      lu.add("ReferenceInformationType").str("IndexToDirect");
      lu.add("UV").arrD(uvs);
      lu.add("UVIndex").arrI(uvIdx);
      if (tex) {
        FbxOut& lm = g.add("LayerElementMaterial").i32(0);
        lm.add("Version").i32(101);
        lm.add("Name").str("");
        const bool one = objMats.size() <= 1;
        lm.add("MappingInformationType").str(one ? "AllSame" : "ByPolygon");
        lm.add("ReferenceInformationType").str("IndexToDirect");
        lm.add("Materials").arrI(one ? std::vector<int>{0} : polyMat);
      }
      FbxOut& layer = g.add("Layer").i32(0);
      layer.add("Version").i32(100);
      auto layerElem = [&](const char* type) {
        FbxOut& le = layer.add("LayerElement");
        le.add("Type").str(type);
        le.add("TypedIndex").i32(0);
      };
      layerElem("LayerElementNormal");
      layerElem("LayerElementUV");
      if (tex) layerElem("LayerElementMaterial");
      count("Geometry");

      FbxOut& mo = objects.add("Model").i64(modelId).str(fbxName(name, "Model")).str("Mesh");
      mo.add("Version").i32(232);
      mo.add("Properties70");
      mo.add("Shading").boolean(true);
      mo.add("Culling").str("CullingOff");
      count("Model");
      link("OO", modelId, 0);
      link("OO", geoId, modelId);
      if (tex)
        for (int om : objMats) link("OO", matIds[size_t(om)], modelId);

      // the skin: one cluster per bone that moves some vertex of it
      if (rig && objectSkinned(m_m, id)) {
        const long long skinId = newId();
        FbxOut& sk = objects.add("Deformer").i64(skinId).str(fbxName(name, "Deformer")).str("Skin");
        sk.add("Version").i32(101);
        sk.add("Link_DeformAcuracy").f64(50);
        count("Deformer");
        link("OO", skinId, geoId);
        for (size_t b = 0; b < bones.size(); ++b) {
          std::vector<int> idx;
          std::vector<double> w;
          for (size_t li = 0; li < back.size(); ++li) {
            std::array<int, 4> jj;
            std::array<double, 4> ww;
            vertexJoints(m_m, m_m.verts[size_t(back[li])], jj, ww);
            for (int k = 0; k < 4; ++k)
              if (jj[size_t(k)] == int(b) + 1 && ww[size_t(k)] > 0) {
                idx.push_back(int(li));
                w.push_back(ww[size_t(k)]);
              }
          }
          if (idx.empty()) continue;
          const long long clId = newId();
          FbxOut& cl = objects.add("Deformer").i64(clId).str(fbxName(bones[b].name, "SubDeformer")).str("Cluster");
          cl.add("Version").i32(100);
          cl.add("UserData").str("").str("");
          cl.add("Indexes").arrI(idx);
          cl.add("Weights").arrD(w);
          const Vec3& h = bones[b].head;
          cl.add("Transform").arrD({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -h[0], -h[1], -h[2], 1});
          cl.add("TransformLink").arrD({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, h[0], h[1], h[2], 1});
          count("Deformer");
          link("OO", clId, skinId);
          link("OO", boneModel[b], clId);
        }
        m_poseNodes.push_back({modelId, {{0, 0, 0}}});
      }
    }

    // the rest pose of the skinned objects and their bones
    if (rig) {
      FbxOut& pose = objects.add("Pose").i64(newId()).str(fbxName("BindPose", "Pose")).str("BindPose");
      pose.add("Type").str("BindPose");
      pose.add("Version").i32(100);
      pose.add("NbPoseNodes").i32(int(m_poseNodes.size()));
      for (const auto& pn : m_poseNodes) {
        FbxOut& n = pose.add("PoseNode");
        n.add("Node").i64(pn.first);
        const Vec3& at = pn.second;
        n.add("Matrix").arrD({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, at[0], at[1], at[2], 1});
      }
      count("Pose");
    }

    // the actions: one stack and one layer each, curves per frame
    bool rootMoves = false;
    for (const Baked& b : baked)
      if (rig && !skinnedMotion(m_m, b, ids).empty()) rootMoves = true;
    if (m_o.animation)
      for (const Baked& b : baked) {
        const long long stackId = newId(), layerId = newId();
        const long long stop = (long long)((b.frames - 1) / std::max(1.0, m_o.fps) * kFbxSecond);
        FbxOut& st = objects.add("AnimationStack").i64(stackId).str(fbxName(b.name, "AnimStack")).str("");
        FbxOut& sp = st.add("Properties70");
        // ufbx (Godot) reads the time span only when both its start and its stop are present
        sp.add("P").str("LocalStart").str("KTime").str("Time").str("").i64(0);
        sp.add("P").str("LocalStop").str("KTime").str("Time").str("").i64(stop);
        sp.add("P").str("ReferenceStart").str("KTime").str("Time").str("").i64(0);
        sp.add("P").str("ReferenceStop").str("KTime").str("Time").str("").i64(stop);
        objects.add("AnimationLayer").i64(layerId).str(fbxName("BaseLayer", "AnimLayer")).str("");
        count("AnimationStack");
        count("AnimationLayer");
        link("OO", layerId, stackId);
        std::vector<long long> times;
        for (int f = 0; f < b.frames; ++f) times.push_back((long long)(f / std::max(1.0, m_o.fps) * kFbxSecond));
        auto curves = [&](long long model, const std::vector<Mat34>& mats, const Vec3& restT) {
          std::vector<Vec3> T, R, S;
          for (const Mat34& mt : mats) {
            Vec3 t, s;
            std::array<double, 4> q;
            decompose(mt, t, q, s);
            T.push_back(t);
            S.push_back(s);
            R.push_back(quatEuler(q));
          }
          // continuous angles
          for (size_t i = 1; i < R.size(); ++i)
            for (int k = 0; k < 3; ++k) {
              while (R[i][k] - R[i - 1][k] > 180) R[i][k] -= 360;
              while (R[i][k] - R[i - 1][k] < -180) R[i][k] += 360;
            }
          (void)restT;
          const char* names[3] = {"T", "R", "S"};
          const char* props[3] = {"Lcl Translation", "Lcl Rotation", "Lcl Scaling"};
          const std::vector<Vec3>* data[3] = {&T, &R, &S};
          for (int c = 0; c < 3; ++c) {
            const long long nodeId = newId();
            FbxOut& cn = objects.add("AnimationCurveNode").i64(nodeId).str(fbxName(names[c], "AnimCurveNode")).str("");
            FbxOut& cp = cn.add("Properties70");
            const Vec3& first = (*data[c])[0];
            const char* axes[3] = {"d|X", "d|Y", "d|Z"};
            for (int k = 0; k < 3; ++k) cp.add("P").str(axes[k]).str("Number").str("").str("A").f64(first[k]);
            count("AnimationCurveNode");
            link("OO", nodeId, layerId);
            link("OP", nodeId, model, props[c]);
            for (int k = 0; k < 3; ++k) {
              const long long curveId = newId();
              FbxOut& cv = objects.add("AnimationCurve").i64(curveId).str(fbxName("", "AnimCurve")).str("");
              cv.add("Default").f64(first[k]);
              cv.add("KeyVer").i32(4009);
              cv.add("KeyTime").arrL(times);
              std::vector<float> vals;
              for (const Vec3& v : *data[c]) vals.push_back(float(v[k]));
              cv.add("KeyValueFloat").arrF(vals);
              cv.add("KeyAttrFlags").arrI({24836});   // linear
              cv.add("KeyAttrDataFloat").arrF({0, 0, 0, 0});
              cv.add("KeyAttrRefCount").arrI({int(times.size())});
              count("AnimationCurve");
              link("OP", curveId, nodeId, axes[k]);
            }
          }
        };
        const std::vector<Mat34> skinMove = rig ? skinnedMotion(m_m, b, ids) : std::vector<Mat34>();
        for (int id : ids) {
          if (!skinMove.empty() && objectSkinned(m_m, id)) continue;
          bool moves = false;
          std::vector<Mat34> mats;
          for (const auto& fm : b.obj) {
            auto it = fm.find(id);
            mats.push_back(it != fm.end() ? it->second : matIdent());
            if (!isIdentity(mats.back())) moves = true;
          }
          if (moves) curves(objModel[id], mats, {{0, 0, 0}});
        }
        // the armature root carries the motion of the skinned objects
        if (rootMoves)
          curves(armId, skinMove.empty() ? std::vector<Mat34>(size_t(b.frames), matIdent()) : skinMove, {{0, 0, 0}});
        if (rig)
          for (size_t i = 0; i < bones.size(); ++i) {
            std::vector<Mat34> mats;
            for (const auto& fj : b.joint) mats.push_back(fj[i]);
            curves(boneModel[i], mats, bones[i].head);
          }
      }

    // the definitions: how many objects of each kind
    FbxOut& d = root.add("Definitions");
    d.add("Version").i32(100);
    int total = 1;
    for (const auto& kv : m_counts) total += kv.second;
    d.add("Count").i32(total);
    d.add("ObjectType").str("GlobalSettings").add("Count").i32(1);
    for (const auto& kv : m_counts) d.add("ObjectType").str(kv.first).add("Count").i32(kv.second);
    root.kids.push_back(objects);
    root.kids.push_back(conns);
    // one take per action: importers (Unity, Sketchfab) make their clips from these
    FbxOut& takes = root.add("Takes");
    takes.add("Current").str("");
    if (m_o.animation)
      for (const Baked& b : baked) {
        const long long stop = (long long)((b.frames - 1) / std::max(1.0, m_o.fps) * kFbxSecond);
        FbxOut& take = takes.add("Take").str(b.name);
        take.add("FileName").str(b.name + ".tak");
        take.add("LocalTime").i64(0).i64(stop);
        take.add("ReferenceTime").i64(0).i64(stop);
      }

    std::string out = std::string("Kaydara FBX Binary  ", 20);
    out += '\0';
    out += '\x1a';
    out += '\0';
    put(out, uint32_t(7400));
    for (const FbxOut& n : root.kids) writeFbxNode(out, n);
    out.append(13, '\0');
    // the footer
    out += std::string("\xfa\xbc\xab\x09\xd0\xc8\xd4\x66\xb1\x76\xfb\x83\x1c\xf7\x26\x7e", 16);
    out.append(4, '\0');
    size_t pad = ((out.size() + 15) & ~size_t(15)) - out.size();
    if (pad == 0) pad = 16;
    out.append(pad, '\0');
    put(out, uint32_t(7400));
    out.append(120, '\0');
    out += std::string("\xf8\x5a\x8c\x6a\xde\xf5\xd9\x7e\xec\xe9\x0c\xe3\x75\x8f\x29\x0b", 16);
    return out;
  }

private:
  long long newId() { return ++m_nextId; }
  void count(const std::string& kind) { ++m_counts[kind]; }
  void link(const char* type, long long child, long long parent, const std::string& prop = "")
  {
    FbxOut& c = m_conns.add("C").str(type).i64(child).i64(parent);
    if (!prop.empty()) c.str(prop);
  }
  // rotation in degrees, X then Y then Z (the FBX default order)
  static Vec3 quatEuler(const std::array<double, 4>& q)
  {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double r00 = 1 - 2 * (y * y + z * z), r10 = 2 * (x * y + z * w), r20 = 2 * (x * z - y * w);
    const double r21 = 2 * (y * z + x * w), r22 = 1 - 2 * (x * x + y * y);
    const double r01 = 2 * (x * y - z * w), r11 = 1 - 2 * (x * x + z * z);
    const double deg = 180 / 3.14159265358979323846;
    const double sy = std::clamp(-r20, -1.0, 1.0);
    const double ry = std::asin(sy);
    double rx, rz;
    if (std::abs(sy) < 0.999999) {
      rx = std::atan2(r21, r22);
      rz = std::atan2(r10, r00);
    }
    else {
      rx = std::atan2(-r01 * sy, r11) * 0;   // gimbal lock: put it all on Z
      rz = std::atan2(-r01, r11);
    }
    return {{rx * deg, ry * deg, rz * deg}};
  }

  const Mesh& m_m;
  const ExportOptions& m_o;
  OutMats m_out;
  std::string m_dir;
  long long m_nextId = 1000000;
  std::map<std::string, int> m_counts;
  FbxOut m_objects, m_conns;
  std::vector<std::pair<long long, Vec3>> m_poseNodes;
};

// ===== COLLADA (.dae) =====

std::string toDAE(const Mesh& m, const ExportOptions& o)
{
  const std::vector<int> ids = objectIds(m);
  const bool tex = o.materials && !o.textureFile.empty();
  const OutMats out = o.materials ? outMaterials(m, false) : OutMats();
  auto matId = [&](int k) { return out.list[size_t(k)].mat ? "material-" + std::to_string(out.list[size_t(k)].mat) : std::string("material"); };
  auto mapsOf = [&](const OutMat& om) {
    return om.mat && size_t(om.mat - 1) < o.maps.size() ? o.maps[size_t(om.mat - 1)] : ExportMaps();
  };
  auto hasImage = [&](int k) { return k >= 0 && size_t(k) < o.images.size() && !o.images[size_t(k)].file.empty(); };
  std::ostringstream x;
  x << "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
       "<COLLADA xmlns=\"http://www.collada.org/2005/11/COLLADASchema\" version=\"1.4.1\">\n"
       "  <asset><contributor><authoring_tool>Libre 3D Modeler</authoring_tool></contributor>"
       "<unit name=\"meter\" meter=\"1\"/><up_axis>Y_UP</up_axis></asset>\n";
  // the images: the sprite's texture and the materials' (each once)
  std::set<int> images;
  for (const OutMat& om : out.list) {
    const ExportMaps mp = mapsOf(om);
    for (int k : {mp.base, mp.normal, mp.emission})
      if (hasImage(k)) images.insert(k);
  }
  if (tex || !images.empty()) {
    x << "  <library_images>";
    if (tex) x << "<image id=\"texture\" name=\"texture\"><init_from>" << xmlStr(o.textureFile) << "</init_from></image>";
    for (int k : images)
      x << "<image id=\"image-" << k << "\" name=\"" << xmlStr(o.images[size_t(k)].file) << "\"><init_from>"
        << xmlStr(o.images[size_t(k)].file) << "</init_from></image>";
    x << "</library_images>\n";
  }
  if (o.materials) {
    x << "  <library_effects>\n";
    for (size_t i = 0; i < out.list.size(); ++i) {
      const OutMat& om = out.list[i];
      const Material* mt = om.mat ? &m.materials[size_t(om.mat - 1)] : nullptr;
      const std::string id = matId(int(i));
      x << "  <effect id=\"" << id << "-effect\"><profile_COMMON>\n";
      // a sampler for each image the effect uses
      auto sampler = [&](const std::string& image, const std::string& sid, bool linear) {
        const char* f = linear ? "LINEAR" : "NEAREST";
        x << "    <newparam sid=\"" << sid << "-surface\"><surface type=\"2D\"><init_from>" << image
          << "</init_from></surface></newparam>\n    <newparam sid=\"" << sid << "-sampler\"><sampler2D><source>" << sid
          << "-surface</source><minfilter>" << f << "</minfilter><magfilter>" << f << "</magfilter></sampler2D></newparam>\n";
      };
      if (!mt) {
        if (tex) sampler("texture", "texture", false);
        x << "    <technique sid=\"common\"><lambert><diffuse>";
        if (tex) x << "<texture texture=\"texture-sampler\" texcoord=\"UVMap\"/>";
        else x << "<color>0.8 0.8 0.8 1</color>";
        x << "</diffuse></lambert></technique>\n  </profile_COMMON></effect>\n";
        continue;
      }
      const ExportMaps mp = mapsOf(om);
      if (hasImage(mp.base)) sampler("image-" + std::to_string(mp.base), "base", mt->linear);
      if (hasImage(mp.emission)) sampler("image-" + std::to_string(mp.emission), "emission", mt->linear);
      if (hasImage(mp.normal)) sampler("image-" + std::to_string(mp.normal), "normal", mt->linear);
      const char* shade = mt->unlit ? "constant" : "lambert";
      x << "    <technique sid=\"common\"><" << shade << "><emission>";
      // constant (unlit): the color is its emission
      if (mt->unlit && hasImage(mp.base)) x << "<texture texture=\"base-sampler\" texcoord=\"UVMap\"/>";
      else if (mt->unlit)
        x << "<color>" << num(mt->color[0]) << " " << num(mt->color[1]) << " " << num(mt->color[2]) << " 1</color>";
      else if (hasImage(mp.emission)) x << "<texture texture=\"emission-sampler\" texcoord=\"UVMap\"/>";
      else x << "<color>" << num(mt->emission[0] * mt->emissionStrength) << " " << num(mt->emission[1] * mt->emissionStrength)
             << " " << num(mt->emission[2] * mt->emissionStrength) << " 1</color>";
      x << "</emission>";
      if (!mt->unlit) {
        x << "<diffuse>";
        if (hasImage(mp.base)) x << "<texture texture=\"base-sampler\" texcoord=\"UVMap\"/>";
        else x << "<color>" << num(mt->color[0]) << " " << num(mt->color[1]) << " " << num(mt->color[2]) << " 1</color>";
        x << "</diffuse>";
      }
      if (mt->color[3] < 1)
        x << "<transparent opaque=\"A_ONE\"><color>1 1 1 1</color></transparent><transparency><float>" << num(mt->color[3])
          << "</float></transparency>";
      x << "</" << shade << ">";
      if (hasImage(mp.normal))
        x << "<extra><technique profile=\"FCOLLADA\"><bump><texture texture=\"normal-sampler\" texcoord=\"UVMap\"/></bump>"
             "</technique></extra>";
      x << "</technique>\n  </profile_COMMON>";
      x << "<extra><technique profile=\"GOOGLEEARTH\"><double_sided>" << (mt->backfaceCulling ? 0 : 1)
        << "</double_sided></technique></extra>";
      x << "</effect>\n";
    }
    x << "  </library_effects>\n  <library_materials>";
    for (size_t i = 0; i < out.list.size(); ++i)
      x << "<material id=\"" << matId(int(i)) << "\" name=\"" << xmlStr(out.list[i].name) << "\"><instance_effect url=\"#"
        << matId(int(i)) << "-effect\"/></material>";
    x << "</library_materials>\n";
  }
  x << "  <library_geometries>\n";
  std::map<int, std::vector<int>> usedBy;   // object -> its materials written
  for (int id : ids) {
    const std::string gid = idOf(nameOf(m, id)) + "-" + std::to_string(id);
    std::vector<int> local(m.verts.size(), -1), back;
    struct Part { std::string vcount, p; int npoly = 0; };
    std::map<int, Part> parts;   // by material written
    std::string uvs, normals;
    int nuv = 0;
    const std::vector<std::vector<Vec3>> cn = cornerNormals(m);
    auto poly = [&](Part& part, const Face& f, bool rev) {
      const size_t k = f.v.size();
      const std::vector<Vec3>& fn = cn[size_t(&f - m.faces.data())];
      const double sign = rev ? -1 : 1;
      part.vcount += std::to_string(k) + " ";
      for (size_t i = 0; i < k; ++i) {
        const size_t c = rev ? k - 1 - i : i;
        int& l = local[size_t(f.v[c])];
        if (l < 0) {
          l = int(back.size());
          back.push_back(f.v[c]);
        }
        const UV t = c < f.uv.size() ? f.uv[c] : UV();
        uvs += num(t.u / std::max(1, o.tw)) + " " + num(1 - t.v / std::max(1, o.th)) + " ";
        // a normal per corner: it shares the index (and offset) of the UV
        const Vec3& n = fn[c];
        normals += num(sign * n[0]) + " " + num(sign * n[1]) + " " + num(sign * n[2]) + " ";
        part.p += std::to_string(l) + " " + std::to_string(nuv++) + " ";
      }
      ++part.npoly;
    };
    for (const Face& f : m.faces)
      if (f.obj == id) {
        Part& part = parts[o.materials ? out.of(m, f) : 0];
        poly(part, f, false);
        if (f.doubleSided) poly(part, f, true);
      }
    std::string pos;
    for (int vi : back)
      for (int a = 0; a < 3; ++a) pos += num(m.verts[size_t(vi)].p[a]) + " ";
    x << "    <geometry id=\"" << gid << "\" name=\"" << xmlStr(nameOf(m, id)) << "\"><mesh>\n"
      << "      <source id=\"" << gid << "-pos\"><float_array id=\"" << gid << "-pos-array\" count=\"" << back.size() * 3
      << "\">" << pos << "</float_array><technique_common><accessor source=\"#" << gid << "-pos-array\" count=\""
      << back.size() << "\" stride=\"3\"><param name=\"X\" type=\"float\"/><param name=\"Y\" type=\"float\"/>"
         "<param name=\"Z\" type=\"float\"/></accessor></technique_common></source>\n"
      << "      <source id=\"" << gid << "-uv\"><float_array id=\"" << gid << "-uv-array\" count=\"" << nuv * 2 << "\">"
      << uvs << "</float_array><technique_common><accessor source=\"#" << gid << "-uv-array\" count=\"" << nuv
      << "\" stride=\"2\"><param name=\"S\" type=\"float\"/><param name=\"T\" type=\"float\"/></accessor>"
         "</technique_common></source>\n"
      << "      <source id=\"" << gid << "-nrm\"><float_array id=\"" << gid << "-nrm-array\" count=\"" << nuv * 3 << "\">"
      << normals << "</float_array><technique_common><accessor source=\"#" << gid << "-nrm-array\" count=\"" << nuv
      << "\" stride=\"3\"><param name=\"X\" type=\"float\"/><param name=\"Y\" type=\"float\"/>"
         "<param name=\"Z\" type=\"float\"/></accessor></technique_common></source>\n"
      << "      <vertices id=\"" << gid << "-vtx\"><input semantic=\"POSITION\" source=\"#" << gid << "-pos\"/></vertices>\n";
    for (const auto& pk : parts) {
      if (o.materials) usedBy[id].push_back(pk.first);
      x << "      <polylist count=\"" << pk.second.npoly << "\""
        << (o.materials ? " material=\"" + matId(pk.first) + "\"" : std::string()) << ">"
        << "<input semantic=\"VERTEX\" source=\"#" << gid << "-vtx\" offset=\"0\"/>"
        << "<input semantic=\"NORMAL\" source=\"#" << gid << "-nrm\" offset=\"1\"/>"
        << "<input semantic=\"TEXCOORD\" source=\"#" << gid << "-uv\" offset=\"1\" set=\"0\"/>"
        << "<vcount>" << pk.second.vcount << "</vcount><p>" << pk.second.p << "</p></polylist>\n";
    }
    x << "    </mesh></geometry>\n";
  }
  x << "  </library_geometries>\n  <library_visual_scenes><visual_scene id=\"scene\" name=\"Scene\">\n";
  for (int id : ids) {
    const std::string gid = idOf(nameOf(m, id)) + "-" + std::to_string(id);
    x << "    <node id=\"" << gid << "-node\" name=\"" << xmlStr(nameOf(m, id)) << "\" type=\"NODE\">"
      << "<instance_geometry url=\"#" << gid << "\">";
    if (o.materials && !usedBy[id].empty()) {
      x << "<bind_material><technique_common>";
      for (int k : usedBy[id])
        x << "<instance_material symbol=\"" << matId(k) << "\" target=\"#" << matId(k) << "\">"
             "<bind_vertex_input semantic=\"UVMap\" input_semantic=\"TEXCOORD\" input_set=\"0\"/></instance_material>";
      x << "</technique_common></bind_material>";
    }
    x << "</instance_geometry></node>\n";
  }
  x << "  </visual_scene></library_visual_scenes>\n  <scene><instance_visual_scene url=\"#scene\"/></scene>\n"
       "</COLLADA>\n";
  return x.str();
}

// ===== STL and PLY (Z up, the way 3D printing and most tools read them) =====

Vec3 toZUp(const Vec3& p) { return {{p[0], -p[2], p[1]}}; }

std::string toSTL(const Mesh& m)
{
  std::string out(80, '\0');
  const char* head = "Libre 3D Modeler";
  std::memcpy(&out[0], head, std::strlen(head));
  std::string tris;
  uint32_t n = 0;
  auto tri = [&](const Vec3& nrm, const Vec3& a, const Vec3& b, const Vec3& c) {
    for (const Vec3* v : {&nrm, &a, &b, &c})
      for (int k = 0; k < 3; ++k) put(tris, float((*v)[k]));
    put(tris, uint16_t(0));
    ++n;
  };
  for (const Face& f : m.faces) {
    const Vec3 nrm = toZUp(faceNormal(m, f));
    for (const auto& t : triangulate(m, f)) {
      const Vec3 a = toZUp(m.verts[size_t(f.v[size_t(t[0])])].p), b = toZUp(m.verts[size_t(f.v[size_t(t[1])])].p),
                 c = toZUp(m.verts[size_t(f.v[size_t(t[2])])].p);
      tri(nrm, a, b, c);
      if (f.doubleSided) tri({{-nrm[0], -nrm[1], -nrm[2]}}, a, c, b);
    }
  }
  put(out, n);
  return out + tris;
}

std::string toPLY(const Mesh& m, const ExportOptions& o)
{
  Corners c;
  const std::vector<std::vector<Vec3>> cn = cornerNormals(m);
  for (const Face& f : m.faces) addFace(c, m, f, cn[size_t(&f - m.faces.data())]);
  std::vector<std::vector<uint32_t>> faces;
  uint32_t base = 0;
  for (const Face& f : m.faces) {
    std::vector<uint32_t> idx;
    for (size_t k = 0; k < f.v.size(); ++k) idx.push_back(base + uint32_t(k));
    faces.push_back(idx);
    if (f.doubleSided) faces.push_back(std::vector<uint32_t>(idx.rbegin(), idx.rend()));
    base += uint32_t(f.v.size());
  }
  std::string out = "ply\nformat binary_little_endian 1.0\ncomment Libre 3D Modeler\nelement vertex " +
                    std::to_string(c.vert.size()) +
                    "\nproperty float x\nproperty float y\nproperty float z\n"
                    "property float nx\nproperty float ny\nproperty float nz\n"
                    "property float s\nproperty float t\nelement face " +
                    std::to_string(faces.size()) + "\nproperty list uchar uint vertex_indices\nend_header\n";
  for (size_t i = 0; i < c.vert.size(); ++i) {
    const Vec3 p = toZUp(m.verts[size_t(c.vert[i])].p), n = toZUp(c.nrm[i]);
    for (int k = 0; k < 3; ++k) put(out, float(p[k]));
    for (int k = 0; k < 3; ++k) put(out, float(n[k]));
    put(out, float(c.uv[i].u / std::max(1, o.tw)));
    put(out, float(1 - c.uv[i].v / std::max(1, o.th)));
  }
  for (const auto& f : faces) {
    put(out, uint8_t(std::min<size_t>(f.size(), 255)));
    for (size_t k = 0; k < f.size() && k < 255; ++k) put(out, f[k]);
  }
  return out;
}

} // namespace

std::vector<unsigned char> encodePNG(const std::vector<uint32_t>& rgba, int w, int h)
{
  std::vector<unsigned char> out;
  if (w <= 0 || h <= 0 || rgba.size() < size_t(w) * size_t(h)) return out;
  std::string rows;
  rows.reserve(size_t(h) * (size_t(w) * 4 + 1));
  for (int y = 0; y < h; ++y) {
    rows += '\0';
    for (int x = 0; x < w; ++x) {
      const uint32_t c = rgba[size_t(y) * size_t(w) + size_t(x)];
      rows += char(c & 0xff);
      rows += char((c >> 8) & 0xff);
      rows += char((c >> 16) & 0xff);
      rows += char((c >> 24) & 0xff);
    }
  }
  uLongf zlen = compressBound(uLong(rows.size()));
  std::string z(zlen, '\0');
  if (compress2(reinterpret_cast<Bytef*>(&z[0]), &zlen, reinterpret_cast<const Bytef*>(rows.data()),
                uLong(rows.size()), 9) != Z_OK)
    return out;
  z.resize(zlen);
  std::string png("\x89PNG\r\n\x1a\n", 8);
  auto be = [](std::string& s, uint32_t v) {
    s += char(v >> 24); s += char((v >> 16) & 0xff); s += char((v >> 8) & 0xff); s += char(v & 0xff);
  };
  auto chunk = [&](const char* type, const std::string& data) {
    be(png, uint32_t(data.size()));
    std::string body = std::string(type, 4) + data;
    png += body;
    be(png, uint32_t(crc32(0, reinterpret_cast<const Bytef*>(body.data()), uInt(body.size()))));
  };
  std::string ihdr;
  be(ihdr, uint32_t(w));
  be(ihdr, uint32_t(h));
  ihdr += char(8); ihdr += char(6); ihdr += '\0'; ihdr += '\0'; ihdr += '\0';
  chunk("IHDR", ihdr);
  chunk("IDAT", z);
  chunk("IEND", "");
  out.assign(png.begin(), png.end());
  return out;
}

const char* exportExtensions()
{
  return "gltf,glb,fbx,dae,obj,stl,ply";
}

bool canExport(const std::string& path)
{
  const std::string e = lowerExt(path);
  return e == "gltf" || e == "glb" || e == "fbx" || e == "dae" || e == "obj" || e == "stl" || e == "ply";
}

bool exportKeepsAnimation(const std::string& path)
{
  const std::string e = lowerExt(path);
  return e == "gltf" || e == "glb" || e == "fbx";
}

bool exportUsesTextureFile(const std::string& path)
{
  const std::string e = lowerExt(path);
  return e == "obj" || e == "dae" || e == "fbx";
}

bool exportModel(const Mesh& src, const std::string& path, const ExportOptions& o,
                 std::vector<ExportFile>& files, std::string& error)
{
  files.clear();
  const std::string e = lowerExt(path);
  if (!canExport(path)) {
    error = "unknown format: ." + e;
    return false;
  }
  Mesh m = pickObjects(src, o.noObjects ? std::set<int>{std::numeric_limits<int>::min()} : o.objects);
  if (o.modifiers && hasModifiers(m, true)) m = evaluate(m, true);
  if (!o.armature) {
    // the meshes alone: no bones, no skinning, no bone keys
    m.anim.bones.clear();
    for (Vertex& v : m.verts) v.weights.clear();
    for (Action& a : m.anim.actions) {
      a.bkeys.clear();
      a.ikeys.clear();
    }
  }
  if (m.faces.empty()) {
    // the armature alone: only the formats that keep bones
    const bool rig = o.animation && o.armature && !m.anim.bones.empty();
    if (!rig || !exportKeepsAnimation(path)) {
      error = rig ? "this format keeps no armature: use glTF, GLB or FBX"
                  : o.objects.empty() && !o.noObjects ? "the model has no faces"
                                                      : "the selected objects have no faces";
      return false;
    }
  }
  // the UVs of a material's face are in the pixels of its texture: written as if they were the
  // sprite's (every format divides them by tw x th)
  if (!o.materials) {
    m.materials.clear();
    for (Face& f : m.faces) f.mat = 0;
  }
  for (Face& f : m.faces)
    if (const Material* mt = faceMaterial(m, f)) {
      const double su = mt->texW > 0 ? double(std::max(1, o.tw)) / mt->texW : 1;
      const double sv = mt->texH > 0 ? double(std::max(1, o.th)) / mt->texH : 1;
      for (UV& t : f.uv) {
        t.u *= su;
        t.v *= sv;
      }
    }
    else
      f.mat = 0;
  if (e == "gltf" || e == "glb") files.push_back({path, GltfWriter(m, o, e == "glb").write()});
  else if (e == "fbx") files.push_back({path, FbxWriter(m, o, dirPrefix(path)).write()});
  else if (e == "dae") files.push_back({path, toDAE(m, o)});
  else if (e == "stl") files.push_back({path, toSTL(m)});
  else if (e == "ply") files.push_back({path, toPLY(m, o)});
  else {
    const std::string mtl = stemOf(path) + ".mtl";
    if (o.materials && !m.materials.empty()) {
      // the model's materials (names without spaces, each once) and the sprite's texture
      std::vector<std::string> names(m.materials.size());
      std::set<std::string> taken = {"tex", "default"};
      for (size_t i = 0; i < m.materials.size(); ++i) {
        std::string n = m.materials[i].name;
        for (char& c : n)
          if (std::isspace((unsigned char)c)) c = '_';
        if (n.empty()) n = "Material";
        std::string u = n;
        for (int k = 2; taken.count(u); ++k) u = n + "_" + std::to_string(k);
        taken.insert(u);
        names[i] = u;
      }
      const std::string plain = o.textureFile.empty() ? "default" : "tex";
      ObjFiles f = toOBJ(m, o.tw, o.th, mtl, o.textureFile, [&](const Face& face) {
        return faceMaterial(m, face) ? names[size_t(face.mat - 1)] : plain;
      });
      std::set<int> used;
      bool plainUsed = false;
      for (const Face& face : m.faces) {
        if (faceMaterial(m, face)) used.insert(face.mat);
        else plainUsed = true;
      }
      std::string lib;
      if (plainUsed)
        lib += plain == "tex" ? "newmtl tex\nKa 1 1 1\nKd 1 1 1\nd 1\nillum 1\nmap_Kd " + o.textureFile + "\n\n"
                              : "newmtl default\nKd 0.8 0.8 0.8\nd 1\nillum 1\n\n";
      auto file = [&](int k) { return k >= 0 && size_t(k) < o.images.size() ? o.images[size_t(k)].file : std::string(); };
      for (int i : used) {
        const Material& mt = m.materials[size_t(i - 1)];
        const ExportMaps mp = size_t(i - 1) < o.maps.size() ? o.maps[size_t(i - 1)] : ExportMaps();
        const double es = mt.emissionStrength;
        lib += "newmtl " + names[size_t(i - 1)] + "\nKd " + num(mt.color[0]) + " " + num(mt.color[1]) + " " + num(mt.color[2]) +
               "\nd " + num(mt.color[3]) + "\nKe " + num(mt.emission[0] * es) + " " + num(mt.emission[1] * es) + " " +
               num(mt.emission[2] * es) + "\nPm " + num(mt.metallic) + "\nPr " + num(mt.roughness) + "\nillum 2\n";
        if (!file(mp.base).empty()) lib += "map_Kd " + file(mp.base) + "\n";
        if (!file(mp.normal).empty()) lib += "map_Bump -bm " + num(mt.normalScale) + " " + file(mp.normal) + "\n";
        if (!file(mp.emission).empty()) lib += "map_Ke " + file(mp.emission) + "\n";
        lib += "\n";
      }
      files.push_back({path, f.obj});
      files.push_back({dirPrefix(path) + mtl, lib});
      return true;
    }
    ObjFiles f = toOBJ(m, o.tw, o.th, mtl, o.textureFile);
    if (!o.materials || o.textureFile.empty()) {
      // no material: drop its lines
      std::istringstream in(f.obj);
      std::string line, out;
      while (std::getline(in, line))
        if (line.compare(0, 7, "mtllib ") != 0 && line.compare(0, 7, "usemtl ") != 0) out += line + "\n";
      files.push_back({path, out});
    }
    else {
      files.push_back({path, f.obj});
      files.push_back({dirPrefix(path) + mtl, f.mtl});
    }
  }
  // the texture images the formats above reference by file name (OBJ, DAE):
  // written next to the model (FBX embeds them instead)
  if (o.materials && (e == "obj" || e == "dae")) {
    bool plainUsed = false;
    std::set<int> usedMats;
    for (const Face& face : m.faces) {
      if (const Material* mt = faceMaterial(m, face))
        usedMats.insert(int(mt - &m.materials[0]) + 1);
      else
        plainUsed = true;
    }
    std::set<std::string> written;
    auto addImage = [&](const std::string& file, const std::vector<unsigned char>& png) {
      if (file.empty() || png.empty()) return;
      const std::string at = dirPrefix(path) + file;
      if (!written.insert(at).second) return;
      files.push_back({at, std::string(reinterpret_cast<const char*>(png.data()), png.size())});
    };
    if (plainUsed) addImage(o.textureFile, o.texturePNG);
    for (int mi : usedMats) {
      const ExportMaps mp = size_t(mi - 1) < o.maps.size() ? o.maps[size_t(mi - 1)] : ExportMaps();
      for (int k : {mp.base, mp.normal, mp.emission})
        if (k >= 0 && size_t(k) < o.images.size()) addImage(o.images[size_t(k)].file, o.images[size_t(k)].png);
    }
  }
  return true;
}

} // namespace model3d
