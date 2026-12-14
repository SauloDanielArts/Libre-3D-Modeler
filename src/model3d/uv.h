// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Texture coordinates: projections, automatic unwrap into the texture
// (islands packed without overlapping) and moving pixels when the UV changes.
// UVs are in texture pixels; tw x th is the texture size.

#include "model3d/mesh.h"

#include <array>
#include <cstdint>
#include <functional>
#include <set>
#include <utility>
#include <vector>

namespace model3d {

using Rect = std::array<double, 4>;   // u0 v0 u1 v1

// Main axis of a normal: the right (R) and up (U) directions of the
// projection, and which side it faces (0..5 = +y -y +x -x +z -z).
struct AxisBasis {
  Vec3 R, U;
  int side;
};
AxisBasis axisBasis(const Vec3& normal);

Rect uvBounds(const std::vector<const Face*>& faces);

// one face projected on its main axis, moved inside the texture
void boxUV(Mesh& m, Face& f, double scale, int tw, int th);

// rectangles used by the UVs of the faces not in exclude (inside the texture)
std::vector<Rect> usedUVRects(const Mesh& m, const std::set<int>& exclude, int tw, int th);

// Projects the faces by islands (connected faces facing the same side) and
// packs them in the free space of the texture, shrinking until they fit.
// Returns the scale used, or 0 if they did not fit.
double unwrap(Mesh& m, const std::vector<int>& faces, double scale, int tw, int th,
              const std::vector<Rect>& occupied = {});

// The largest scale at which all the islands fit in the whole texture.
// Returns the scale, or 0 if they never fit.
double fitUnwrap(Mesh& m, const std::vector<int>& faces, int tw, int th, int gap = 1);

// unwrap into the free space, or one box projection per face (returns 0 then)
double autoUV(Mesh& m, const std::vector<int>& faces, double scale, int tw, int th);

// Texture pixels per model unit of the faces: the square root of their UV area over their
// 3D area, both summed. 0 when they have no area.
double measureDensity(const Mesh& m, const std::vector<int>& faces);

// Pixel art unwrap: each group of connected faces in one plane lies flat with its true shape
// (no stretched pixels) at density pixels per unit, the world's up pointing up (on a floor or a
// ceiling: as seen from above or below), packed without overlapping each other or occupied.
// It never shrinks: false (UVs untouched) when it does not fit in tw x th.
bool pixelUnwrap(Mesh& m, const std::vector<int>& faces, double density, int tw, int th,
                 const std::vector<Rect>& occupied = {}, int gap = 1);
// The smallest texture (sides powers of two from 8 to maxSide) where pixelUnwrap fits the
// faces; {0, 0} when none.
std::pair<int, int> pixelUnwrapSize(const Mesh& m, const std::vector<int>& faces, double density,
                                    int maxSide = 4096, int gap = 1);

// Stacked and joined UV groups (Face::stack, Face::join).
// The faces plus every face in a stacked or joined group with one of them.
std::vector<int> linkedUVFaces(const Mesh& m, const std::vector<int>& faces);
// The face whose UVs the others of its stacked group follow: its lowest face (-1 when none).
int stackLeader(const Mesh& m, int face);
// Lays the faces out as one flat piece at density pixels per unit, unfolded across the edges
// they share (corners joined in the mesh or only at the same place), its top left at u, v.
void layFlat(Mesh& m, const std::vector<int>& faces, double density, double u, double v);
// Connected pieces of the faces (sharing an edge, by vertex or by position).
std::vector<std::vector<int>> facePieces(const Mesh& m, const std::vector<int>& faces);

// projects the faces on the plane R x U, keeping where their UVs were
void projectUV(Mesh& m, const std::vector<int>& faces, const Vec3& R, const Vec3& U, double scale);

enum class UVTransform { Rotate, FlipU, FlipV, Scale };
// rotates, flips or scales the points around their center, rounded to pixels
void transformUV(const std::vector<UV*>& points, UVTransform kind, double factor = 1);

// Copies the pixels of each face from its old UVs to its new ones.
// oldUV[i] are the old UVs of face i (empty: leave the face alone).
using GetPixel = std::function<uint32_t(int x, int y)>;
using PutPixel = std::function<void(int x, int y, uint32_t color)>;
void remapTexture(const std::vector<std::vector<UV>>& oldUV, const std::vector<Face>& faces,
                  int tw, int th, const GetPixel& getOld, const PutPixel& putNew);

} // namespace model3d
