// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Transform orientations: the axes of the gizmo and of the X / Y / Z keys
// while moving, rotating or scaling.
//
// Axes are { X, Y, Z } unit vectors in model coordinates, where X = model x,
// Y = model z (forward) and Z = model y (up): Global is {1,0,0}, {0,0,1}, {0,1,0}.

#ifndef MODEL3D_ORIENTATION_H_INCLUDED
#define MODEL3D_ORIENTATION_H_INCLUDED
#pragma once

#include "model3d/mesh.h"

#include <array>
#include <optional>
#include <set>
#include <string>

namespace model3d {

enum class Orientation { Global, Local, Normal, Gimbal, View, Cursor, Parent };
constexpr int kOrientationCount = 7;

using Axes = std::array<Vec3, 3>;
extern const Axes kGlobalAxes;

const char* orientationName(Orientation o);       // "Global"...
const char* orientationTip(Orientation o);
const char* orientationId(Orientation o);         // "global"...
std::optional<Orientation> orientationFromId(const std::string& id);

// a frame with Z along n (Y toward the hint, else up, else forward)
std::optional<Axes> frameZ(const Vec3& n, const std::optional<Vec3>& hint = std::nullopt);
// a frame with Y along dir and Z toward up
std::optional<Axes> frameY(const Vec3& dir);
// a bone's own axes at rest: Z from the head to the tail, X across it (near the world's X)
Axes boneRestAxes(const Vec3& head, const Vec3& tail);
// unit, perpendicular axes (X kept, then Y and Z rebuilt)
std::optional<Axes> cleanAxes(const Axes& ax);
// the axes of the 3D cursor rotated by Euler X, Y, Z degrees (X first)
Axes cursorAxes(const Vec3& rotDeg);
// Edit Mode "Normal": Z along the mean normal of the selected faces (or of the
// faces around the vertices); with two vertices, Y along their edge
std::optional<Axes> meshNormalAxes(const Mesh& m, const std::set<int>& verts);

} // namespace model3d

#endif
