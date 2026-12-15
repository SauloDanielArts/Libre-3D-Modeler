// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/obj_export.h"

#include "model3d/serialize.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace model3d {

ObjFiles toOBJ(const Mesh& m, int tw, int th, const std::string& mtlName, const std::string& texName,
               const std::function<std::string(const Face&)>& matName)
{
  std::string out = "# Libre 3D Modeler export\nmtllib " + mtlName + "\n";
  for (const Vertex& v : m.verts)
    out += "v " + formatNumber(v.p[0]) + " " + formatNumber(v.p[1]) + " " + formatNumber(v.p[2]) + "\n";

  // faces grouped by object, in their order inside each object
  std::vector<int> order(m.faces.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = int(i);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return m.faces[a].obj < m.faces[b].obj; });
  for (int fi : order) {
    const Face& f = m.faces[fi];
    for (const UV& t : f.uv)
      out += "vt " + formatNumber(t.u / tw) + " " + formatNumber(1 - t.v / th) + "\n";
  }
  // flat normals, one per face side (engines recompute smooth ones when the file has none)
  std::vector<int> front(m.faces.size()), back(m.faces.size());
  int nn = 0;
  auto addNormal = [&](const Vec3& n) {
    // "+ 0.0" turns -0 into 0
    out += "vn " + formatNumber(n[0] + 0.0) + " " + formatNumber(n[1] + 0.0) + " " + formatNumber(n[2] + 0.0) + "\n";
    return ++nn;
  };
  for (int fi : order) {
    const Face& f = m.faces[fi];
    const Vec3 n = faceNormal(m, f);
    front[fi] = addNormal(n);
    if (f.doubleSided) back[fi] = addNormal({{-n[0], -n[1], -n[2]}});
  }
  int t = 0;
  auto faceLine = [&](const Face& f, bool rev) {
    const int fi = int(&f - m.faces.data());
    const std::string ni = std::to_string(rev ? back[fi] : front[fi]);
    std::string s = "f";
    const int n = int(f.v.size());
    for (int i = 0; i < n; ++i) {
      const int k = rev ? n - 1 - i : i;
      s += " " + std::to_string(f.v[k] + 1) + "/" + std::to_string(t + k + 1) + "/" + ni;
    }
    return s + "\n";
  };
  int cur = -1;
  std::string curMat;
  for (int fi : order) {
    const Face& f = m.faces[fi];
    if (!f.hidden) {
      const std::string mat = matName ? matName(f) : std::string("tex");
      if (f.obj != cur) {
        cur = f.obj;
        std::string name = "model";
        if (cur) {
          auto it = m.objNames.find(cur);
          if (it != m.objNames.end()) name = it->second;
        }
        for (char& c : name)
          if (std::isspace((unsigned char)c)) c = '_';
        out += "o " + name + "\nusemtl " + mat + "\n";
        curMat = mat;
      }
      else if (mat != curMat) {
        out += "usemtl " + mat + "\n";
        curMat = mat;
      }
      out += faceLine(f, false);
      if (f.doubleSided) out += faceLine(f, true);
    }
    t += int(f.v.size());
  }
  if (!m.edges.empty()) {
    out += "o loose_edges\n";
    for (const Edge& e : m.edges) out += "l " + std::to_string(e.a + 1) + " " + std::to_string(e.b + 1) + "\n";
  }
  ObjFiles files;
  files.obj = out;
  files.mtl = "newmtl tex\nKa 1 1 1\nKd 1 1 1\nd 1\nillum 1\nmap_Kd " + texName + "\n";
  return files;
}

} // namespace model3d
