// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Wavefront OBJ export: one "o" per object, texture coordinates 0..1,
// double-sided faces written twice, loose edges as lines.

#include "model3d/mesh.h"

#include <functional>
#include <string>

namespace model3d {

struct ObjFiles {
  std::string obj;
  std::string mtl;
};
// matName: the material of a face (usemtl), empty: "tex", the sprite's texture
ObjFiles toOBJ(const Mesh& m, int tw, int th, const std::string& mtlName, const std::string& texName,
               const std::function<std::string(const Face&)>& matName = nullptr);

} // namespace model3d
