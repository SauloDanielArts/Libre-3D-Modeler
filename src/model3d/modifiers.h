// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Modifiers: the Mirror and the Subdivision Surface of each object (Mesh::modifiers).
// The model keeps the faces as they are edited; evaluate() gives the result. The result
// keeps every vertex of the model at its index and adds the new ones after them.

#include "model3d/mesh.h"

#include <string>
#include <vector>

namespace model3d {

struct RenderCamera;
struct RenderBuffer;
struct RenderOptions;
struct Texture;

const char* modifierName(int kind);
// true if an object has a modifier on (in the view, or in renders)
bool hasModifiers(const Mesh& m, bool render);
// the model with the modifiers of each object applied; source: the face of m each face of
// the result comes from
Mesh evaluate(const Mesh& m, bool render, std::vector<int>* source = nullptr);
// applies the modifiers 0..upto of an object to the model and removes them from its list
void applyModifiers(Mesh& m, int obj, int upto);
// the bone with the name of the other side (Hand.L <-> Hand.R), or b
int mirroredBone(const Mesh& m, int b);
// the origin and the axes the Mirror of an object uses
Vec3 objectOrigin(const Mesh& m, int obj);
std::array<Vec3, 3> objectMirrorAxes(const Mesh& m, int obj);
// a copy of object src (in from) as dst: its modifiers and Auto Smooth, and the origin
// its Mirror uses, moved by off
void copyObjectModifiers(Mesh& to, const Mesh& from, int src, int dst, const Vec3& off);
// Clipping: puts the vertices of the objects with a clipping Mirror back on the plane when
// they were on it (wasOn) or went past it
void clipToMirror(Mesh& m, const std::vector<int>& verts, const std::vector<Vec3>& before);

// render() of the evaluated model; the face numbers in the buffer are those of m
void renderModified(const Mesh& m, bool render, const RenderCamera& cam, RenderBuffer& b, const Texture* tex,
                    const RenderOptions& opts);
// the face numbers of a buffer made from the evaluated model, made those of the model
void remapBuffer(RenderBuffer& b, const std::vector<int>& source);
// options for the evaluated model: the faces of the model they name become their copies
RenderOptions remapOptions(const RenderOptions& opts, const std::vector<int>& source);

} // namespace model3d
