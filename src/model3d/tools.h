// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Edit Mode tools that change the shape of the mesh: inset, bevel, knife,
// poly build, smooth, edge and vertex slide, shrink / fatten, rip and the
// extrude variants. They work on the mesh alone (no camera, no UI): the
// editor gives them what the mouse did.

#include "model3d/mesh.h"

#include <array>
#include <functional>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace model3d {

using EdgeKey = std::pair<int, int>;   // a < b
inline EdgeKey edgeKey(int a, int b) { return a < b ? EdgeKey(a, b) : EdgeKey(b, a); }

// what a tool leaves selected
struct ToolResult {
  std::set<int> verts, faces;
};

// the edges of faces with both ends in verts
std::set<EdgeKey> selectedEdges(const Mesh& m, const std::set<int>& verts);

// ===== extrude variants =====

// each face on its own: returns the new caps; dirs gets, for each moved vertex, the
// normal of its face (to move them with extrudeMove)
ToolResult extrudeIndividual(Mesh& m, const std::set<int>& faces, double uvScale, int tw, int th,
                             std::vector<std::pair<int, Vec3>>& dirs);
// edges without faces of the selection: a quad grows from each one
ToolResult extrudeEdges(Mesh& m, const std::set<EdgeKey>& edges, double uvScale, int tw, int th);
// lone vertices: a new vertex joined to each one by an edge
ToolResult extrudeVerts(Mesh& m, const std::set<int>& verts);

// ===== inset =====

// a ring of faces inside the border of the faces (individual: of each face), thickness
// in model units, depth along the normal
ToolResult insetFaces(Mesh& m, const std::set<int>& faces, double thickness, double depth, bool individual);

// ===== bevel =====

// the edges become faces of width 2 x offset (segments > 1: rounded)
ToolResult bevelEdges(Mesh& m, const std::set<EdgeKey>& edges, double offset, int segments);
// the corners are cut off: each vertex becomes a face
ToolResult bevelVerts(Mesh& m, const std::set<int>& verts, double offset);

// ===== knife =====

// how the knife sees the model: the screen position and inverse depth of a point
// (false when it is behind the camera), and whether a point is visible
struct KnifeView {
  std::function<bool(const Vec3& p, double& x, double& y, double& iz)> project;
  std::function<bool(const Vec3& p)> visible;   // nullptr: everything (cut through)
};
// cuts the faces along the line through the screen points; returns the new vertices
ToolResult knifeCut(Mesh& m, const std::vector<std::array<double, 2>>& line, const KnifeView& view,
                    const std::function<bool(int face)>& editable = nullptr);

// ===== poly build =====

// a triangle from the border edge a-b to the point p (or to the vertex to >= 0); -1 if
// a-b is not on the border
int polyBuildFace(Mesh& m, int a, int b, const Vec3& p, int to, double uvScale, int tw, int th);
// the border edge nearest to a test (the faces passing the filter); false if none
bool borderEdges(const Mesh& m, std::vector<EdgeKey>& out, const std::function<bool(int face)>& editable = nullptr);

// ===== smooth, shrink / fatten =====

void smoothVerts(Mesh& m, const std::set<int>& verts, double factor, int repeat);
std::vector<Vec3> vertexNormals(const Mesh& m);
void shrinkFatten(Mesh& m, const Mesh& base, const std::set<int>& verts, double dist);

// ===== slide =====

struct SlideRail {
  int v = -1;
  int left = -1, right = -1;   // the vertex at the other end of the rail on each side (-1: none)
};
// the rails of the selected edges (each vertex slides along the edge beside it)
std::vector<SlideRail> edgeSlideRails(const Mesh& m, const std::set<int>& verts);
// t in -1..1: 0 where they were, 1 at the left rail's end, -1 at the right's
void edgeSlide(Mesh& m, const Mesh& base, const std::vector<SlideRail>& rails, double t);

// ===== rip =====

// the selected vertices come apart: the faces on one side (nearer, by the score: lower is
// nearer) get copies of them; fill joins the two sides with faces. Returns the copies.
ToolResult ripVerts(Mesh& m, const std::set<int>& verts, const std::function<double(const Vec3&)>& score,
                    bool fill);

} // namespace model3d
