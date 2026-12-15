// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Modeling operations: loops and loop cut, extrude, duplicate, mirror,
// merge and weld, fill, flip, linked parts, points on the surface.

#include "model3d/mesh.h"

#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace model3d {

// a filter of faces (nullptr / empty: all faces)
using FaceFilter = std::function<bool(int face)>;

// ===== loops =====

// One quad of a ring: the face, the edge it is entered by (s, e) and the
// opposite edge (s2, e2), where the ring goes on.
struct RingFace {
  int face, s, e, s2, e2;
};
struct Ring {
  std::vector<RingFace> faces;
  int s0 = -1, e0 = -1;    // the edge the ring started from
  bool closed = false;
};
// The ring of quads crossed by the edge j (0..3) of the quad fi.
std::optional<Ring> loopRing(const Mesh& m, int fi, int j, const FaceFilter& ok = nullptr);

// The vertices of the edge loop through the edge a-b (it stops at vertices
// that do not join four edges).
std::set<int> edgeLoop(const Mesh& m, int a, int b, const FaceFilter& ok = nullptr);

// positions (0..1) of n cuts, slid by d (clamped); d is updated
std::vector<double> loopCutParams(int n, double& d);

struct LoopCutResult {
  std::vector<int> newVerts;
  std::vector<int> newEdges;    // pairs of vertices: the new edges across the ring
};
// Cuts the ring in n parts (or at the positions ts, when not empty).
LoopCutResult loopCut(Mesh& m, const Ring& ring, int n, double d, const std::vector<double>& ts = {});


// ===== extrude and duplicate =====

// Extrudes the faces along their average normal; new side faces get UVs in
// the free space of the texture. Returns the vertices of the moved cap.
std::set<int> extrude(Mesh& m, const std::set<int>& faces, double dist, double uvScale, int tw, int th);

// Copies the faces (with their own vertices), moved by offset. Returns the new faces.
std::set<int> duplicate(Mesh& m, const std::set<int>& faces, const Vec3& offset);

// ===== mirror =====

struct MirrorPlane {
  int axis;      // 0 = x, 1 = y, 2 = z
  double c;      // the plane is axis = c
};
inline bool operator<(const MirrorPlane& a, const MirrorPlane& b)
{
  return a.axis != b.axis ? a.axis < b.axis : a.c < b.c;
}
inline bool operator==(const MirrorPlane& a, const MirrorPlane& b) { return a.axis == b.axis && a.c == b.c; }
using Reflection = std::vector<MirrorPlane>;   // one or more planes at once

Vec3 reflect(const Vec3& p, const Reflection& r);
Vec3 reflectDir(const Vec3& d, const Reflection& r);
// every combination of the planes (x, y, xy, z, xz, yz, xyz...)
std::vector<Reflection> mirrorSets(const std::vector<MirrorPlane>& planes);

// vertices by position (rounded to 1e-4)
using VertIndex = std::map<std::array<long long, 3>, std::vector<int>>;
VertIndex vertIndex(const Mesh& m, const std::set<int>* only = nullptr);
const std::vector<int>* vertsAt(const VertIndex& idx, const Vec3& p);

struct MovedVert {
  int v;
  Vec3 p;     // its position before the move
};
struct MirrorPair {
  int from, to;
  Reflection r;
  Vec3 fromOld{{0, 0, 0}};   // where the moved vertex was (for clipping)
};
struct MirrorLock {
  int v, axis;
  double c;
};
// The vertices that mirror the moved ones (found at their old mirrored
// position), and the moved vertices that stay on a mirror plane.
void mirrorPairs(const Mesh& m, const std::vector<MovedVert>& moved, const std::vector<Reflection>& refls,
                 const std::set<int>* cands, std::vector<MirrorPair>& pairs, std::vector<MirrorLock>& lock);
// mergeDist: pairs ending within it of a plane snap onto it (Blender's Mirror merge);
// clip: a vertex dragged across its mirror plane stops on the plane instead
void applyMirror(Mesh& m, const std::vector<MirrorPair>& pairs, const std::vector<MirrorLock>& lock,
                 double mergeDist = 0, bool clip = false);
// the faces that mirror the faces of fset
// Bisect at a plane (Blender's Mirror bisect): faces crossing it are cut there, the
// side below the plane is removed, and the opening is filled per object.
// Returns how many faces were cut.
int bisectPlane(Mesh& m, const MirrorPlane& pl, const FaceFilter& ok = nullptr);
std::set<int> mirrorFaces(const Mesh& m, const std::set<int>& fset, const std::vector<Reflection>& refls,
                          const FaceFilter& ok = nullptr);

// ===== points on the surface =====

// the 3D point of the face at texture coordinates (u, v)
std::optional<Vec3> pointAtUV(const Mesh& m, const Face& f, double u, double v);

struct SurfaceHit {
  int face;
  double u, v;
};
// the nearest face (within tol) under the point p, and its texture coordinates there
std::optional<SurfaceHit> surfaceUV(const Mesh& m, const Vec3& p, const Vec3* normal, double tol,
                                    const FaceFilter& ok = nullptr);

// ===== merge, weld, fill =====

// merges the vertices at pos; returns the new index of the merged vertex (-1 if none)
int mergeVerts(Mesh& m, const std::set<int>& verts, const Vec3& pos);
// merges the vertices of the same object at the same place; returns how many were merged
int weld(Mesh& m, double eps = 1e-4);
// Collapse groups of vertices onto points in one pass (Blender's Collapse Edges
// and Faces): each group's vertices merge into its first, moved to the point;
// shared vertices between groups chain through. Degenerate faces are cleaned.
void collapseVerts(Mesh& m, const std::vector<std::pair<std::set<int>, Vec3>>& groups);
// a face through the vertices, ordered around their center; returns it (-1 if not possible)
int fillFace(Mesh& m, const std::set<int>& verts, const Vec3* toward = nullptr);
void flipFace(Face& f);
// makes the faces of each connected part turn the same way and point out of (or into) the part;
// returns how many faces were flipped
int recalcNormals(Mesh& m, const std::set<int>& faces, bool outside);
// the vertices and faces connected to the vertices
void linkedVerts(const Mesh& m, const std::set<int>& verts, std::set<int>& outVerts, std::set<int>& outFaces);

} // namespace model3d
