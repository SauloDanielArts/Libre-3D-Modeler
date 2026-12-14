// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "model3d/mesh.h"

#include <string>
#include <vector>

namespace model3d {

enum class Primitive {
  Cube, Plane, Wall, Pyramid, Cylinder, Cone, Prism, Sphere,
};

// "Cube", "Plane"... (as shown in the Add menu); false if the name is unknown
bool primitiveFromName(const std::string& name, Primitive& out);
const char* primitiveName(Primitive kind);

// Adds a primitive of the given size (edge / diameter) centered at `at`.
// `sides`: segments of cylinders, cones and spheres (at least 3). The new faces
// have no object and zero UVs. Returns the indices of the new faces.
std::vector<int> addPrimitive(Mesh& m, Primitive kind, double size, int sides = 8,
                              const Vec3& at = Vec3{{0, 0, 0}});

} // namespace model3d
