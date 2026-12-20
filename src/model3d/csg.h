// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Boolean operations on closed polygon meshes with BSP trees (the classic CSG
// method): the polygons of each solid are cut by the planes of the other and the
// parts inside or outside are kept. The polygons come out convex.

#include "model3d/mesh.h"

#include <map>
#include <vector>

namespace model3d {

struct CsgVert {
  Vec3 p{{0, 0, 0}};
  UV uv;
  std::map<int, double> w;   // bone weights
};

struct CsgPoly {
  std::vector<CsgVert> v;    // counterclockwise seen from the front
  int tag = 0;               // the caller's number (a face), kept by the parts of the polygon
};

// a op b (BooleanOp: difference, union, intersection)
std::vector<CsgPoly> csg(const std::vector<CsgPoly>& a, const std::vector<CsgPoly>& b, int op);

} // namespace model3d
