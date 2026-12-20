// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Light objects (Point, Sun, Spot) without a user interface: their keyframes
// and the light they give to a point of a surface, with hard shadows.

#include "model3d/mesh.h"

#include <set>
#include <string>
#include <vector>

namespace model3d {

// the direction the light points to (unit)
Vec3 lightDirection(const Light& l);
// yaw / pitch that point a light along d
void pointLight(Light& l, const Vec3& d);
std::string uniqueLightName(const Mesh& m, const std::string& base);
const char* lightTypeName(int type);

// ===== keyframes =====
LightKey lightState(const Light& l);
void setLightState(Light& l, const LightKey& k);
bool evalLightKeys(const Light& l, double f, LightKey& out);
void putLightKey(Light& l, int f);
bool deleteLightKey(Light& l, int f);
// the World (ambient light) keys
bool evalWorldKeys(const World& w, double f, WorldKey& out);
void putWorldKey(World& w, int f);
bool deleteWorldKey(World& w, int f);
World worldAt(const Mesh& m, double f);
// animated lights and World take their state at frame f; true if one changed
bool syncLights(Mesh& m, int f);

// ===== shading =====
// depth from a light: a square image seen along F
struct ShadowMap {
  bool ortho = false;
  Vec3 pos{{0, 0, 0}}, R{{1, 0, 0}}, U{{0, 1, 0}}, F{{0, 0, 1}};
  double k = 1, c = 0;          // pixels a unit (at distance 1 in perspective), center
  int n = 0;
  std::vector<float> depth;     // distance along F; infinity = nothing
};

struct RigLight {
  int type = kLightPoint;
  Vec3 pos{{0, 0, 0}}, dir{{0, -1, 0}};
  double r = 1, g = 1, b = 1;   // color times strength
  double cosOuter = -1, cosInner = -1;
  std::vector<ShadowMap> maps;  // 6 for a point light, 1 otherwise, none without shadows
};

// the lights of a scene ready to shade a frame
struct LightRig {
  double ar = 0, ag = 0, ab = 0;   // the world's ambient light
  std::vector<RigLight> lights;
  // the light at point p with normal n: 1 = full, more is brighter
  void shade(const Vec3& p, const Vec3& n, double out[3]) const;
};

// the rig of these lights as they are (keys already applied); the faces of m,
// except the hidden objects, cast the shadows
LightRig buildLightRig(const Mesh& m, const std::vector<Light>& lights, const World& world,
                       const std::set<int>& hiddenObjects = {}, int shadowSize = 1024);
// the lights of m at frame f (their keys)
std::vector<Light> lightsAt(const Mesh& m, double f);

} // namespace model3d
