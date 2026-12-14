// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifndef MODEL3D_ANIM_H_INCLUDED
#define MODEL3D_ANIM_H_INCLUDED
#pragma once

// Animation math (no UI): object hierarchy, keyframes (location, rotation,
// scale), armature bones with pose, IK (cyclic coordinate descent, pole,
// stretch, limits, 2D planes), vertex weights (linear blend skinning),
// PS1-style face tools (expression cells, visibility) and tracks.
//
// The rest pose is the identity: the posed model is the mesh as modelled,
// moved by the keys. Matrices are 3x4 affine: {a b c tx, d e f ty, g h i tz}.

#include "model3d/mesh.h"

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace model3d {

using Mat34 = std::array<double, 12>;

extern const Pose9 kRestPose;
extern const Vec3 kAnimAxes[3];          // X, Y, Z of the animation in model coordinates
extern const char* const kChannelNames[9];

// ===== matrices =====
Mat34 matIdent();
Mat34 matMul(const Mat34& a, const Mat34& b);
Vec3 matApply(const Mat34& m, const Vec3& p);
Mat34 matTranslate(const Vec3& t);
Mat34 matRot(const Vec3& axis, double angle);           // radians, unit axis
Mat34 matAround(const Mat34& m, const Vec3& p);         // m applied around p
Mat34 matInverse(const Mat34& m);
Mat34 eulerMat(double rx, double ry, double rz);         // degrees
Vec3 matEuler(const Mat34& m);                           // degrees (inverse of eulerMat)
Mat34 localMat(const Vec3& pivot, const Pose9& v);       // T(pivot + loc) R S T(-pivot)

// ===== keyframes =====
double channel(const std::vector<AnimKey>& keys, int c, double f);
Pose9 evalKeys(const std::vector<AnimKey>& keys, double f);
AnimKey* keyAt(std::vector<AnimKey>& keys, int f);
void setKey(std::vector<AnimKey>& keys, int f, const Pose9& v, int ip = -1);   // ip -1: keep / bezier
bool delKey(std::vector<AnimKey>& keys, int f);
void moveKey(std::vector<AnimKey>& keys, int f0, int f1);
double linValue(const std::vector<StepKey>& keys, double f, double def);
double stepValue(const std::vector<StepKey>& keys, double f, double def);
void setStep(std::vector<StepKey>& keys, int f, double v);
bool delStep(std::vector<StepKey>& keys, int f);

// ===== data =====
bool hasAnimData(const Mesh& m);
AnimObj& animObj(Mesh& m, int id);                       // created with the centre of its vertices
bool setObjParent(Mesh& m, int id, int parent);         // false if it would make a loop
bool setBoneParent(Mesh& m, int b, int parent);
int addBone(Mesh& m, const Vec3& head, const Vec3& tail, int parent, const std::string& name = "Bone");
void deleteBones(Mesh& m, const std::set<int>& bones);
// drops the animation data of these objects (keys, visibility, flags, the keys
// in every track); their children go to `into` (if not 0) or to the nearest
// ancestor that stays
void dropObjectData(Mesh& m, const std::set<int>& ids, int into = 0);
std::vector<std::vector<int>> boneChildren(const std::vector<Bone>& bones);   // [i-1]: children of bone i

// ===== evaluation =====
// unkeyed edits: they replace the keys of these objects / bones / visibility / cells
struct AnimOverrides {
  std::map<int, Pose9> obj, bone;
  std::map<int, bool> vis;
  std::map<int, int> cell;
  std::map<int, int> art;                  // material -> art frame
};

// the sprite frame (1-based) a material's textures show at frame f of the animation; 0: it
// has no art keys (the frame the animation is at)
int materialArtFrame(const Mesh& m, int mat, double f, const AnimOverrides* ov = nullptr);
// whether a layer of a material's texture sprite shows at frame f: its keys, else `shown`
// (its eye in the sprite)
bool materialLayerShown(const Mesh& m, int mat, const std::string& layer, double f, bool shown);

Pose9 objValues(const Mesh& m, int id, double f, const AnimOverrides* ov = nullptr);
Pose9 boneValues(const Mesh& m, int b, double f, const AnimOverrides* ov = nullptr);
std::map<int, Mat34> objMats(const Mesh& m, double f, const AnimOverrides* ov = nullptr);
std::vector<Mat34> boneMats(const Mesh& m, double f, const AnimOverrides* ov = nullptr, bool noIK = false);

// ===== inverse kinematics =====
double ikInfluence(const Bone& b, double f);
std::vector<int> ikChain(const std::vector<Bone>& bones, int b, int n);
std::vector<int> autoIKChain(const std::vector<Bone>& bones, int b, int n);
void solveIK(const std::vector<Bone>& bones, std::vector<Mat34>& W, double f, const std::vector<Pose9>& fk);
Pose9 boneLocalValues(const std::vector<Bone>& bones, const std::vector<Mat34>& W, int b, const Pose9& v);
// Auto IK: the tail of bone b goes to goal; W0 and fk: the pose when the drag started.
// Returns the pose values of the chain's bones.
std::map<int, Pose9> autoIK(const std::vector<Bone>& bones, const std::vector<Mat34>& W0,
                            const std::vector<Pose9>& fk, int b, const Vec3& goal,
                            const std::vector<int>& chain, int iter = 32, int plane = 0);

// ===== the pose =====
// the posed copy of the rest model at frame f; bm / om: the matrices used
Mesh poseMesh(const Mesh& rest, double f, const AnimOverrides* ov = nullptr,
              std::vector<Mat34>* bm = nullptr, std::map<int, Mat34>* om = nullptr);
std::vector<int> vertObjects(const Mesh& m);             // the object of each vertex (0 = none)

// ===== face tools =====
bool objVisible(const Mesh& m, int id, double f, const AnimOverrides* ov = nullptr);
int slotCell(const Mesh& m, int slot, double f, const AnimOverrides* ov = nullptr);
int addSlot(Mesh& m, const std::set<int>& faces, const std::string& name = "");
int addCell(Mesh& m, int slot);
// the cells of an expression in a grid of `cols` columns, left to right then down,
// each slot.w x slot.h texels apart (cell 1 stays where the faces' UVs are)
void layoutCells(ExprSlot& s, int count, int cols);
int slotColumns(const ExprSlot& s);   // the cells in its first row (1 or more)
// the UV box (texels) of the faces of an expression at cell 1; false if it has none
bool slotBounds(const Mesh& m, int slot, double lo[2], double hi[2]);
void deleteSlot(Mesh& m, int slot);

// ===== tracks =====
std::vector<Action>& actions(Mesh& m);                   // at least one
void stashAction(Mesh& m);                               // the active keys into the active track
bool setAction(Mesh& m, int j);
int newAction(Mesh& m, const std::string& name, bool copyKeys, int len = -1);
bool deleteAction(Mesh& m, int j);

// ===== weights =====
int autoWeights(Mesh& m, const std::set<int>* verts = nullptr);
double weightOf(const Vertex& v, int bone);
void setWeight(Vertex& v, int bone, double x);
void weightColor(double x, int& r, int& g, int& b);

// ===== text format =====
void serializeAnim(const Mesh& m, std::vector<std::string>& out);
bool parseAnimLine(Mesh& m, const std::string& line);   // false: not an animation line
void fixAnim(Mesh& m);                                   // drops bad references after reading
std::string animNum(double x);

} // namespace model3d

#endif
