// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Export to the 3D formats used in games: glTF 2.0 (.gltf, .glb), FBX
// (binary 7.4), COLLADA (.dae), Wavefront OBJ, STL and PLY.
//   - only some objects, or all of them
//   - with or without the bones, the skinning and the actions (glTF, GLB and FBX)
//   - with or without the materials and their textures

#include "model3d/mesh.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace model3d {

// a texture of the materials: a layer of the sprite as a PNG
struct ExportImage {
  std::string file;                      // its name next to the model (OBJ, DAE, FBX)
  std::vector<unsigned char> png;        // the image itself, embedded in glTF, GLB and FBX
};

// the images (in ExportOptions::images) of a material; -1: none
struct ExportMaps {
  int base = -1, normal = -1, emission = -1;
};

struct ExportOptions {
  std::set<int> objects;                 // empty: every object
  bool noObjects = false;                // no object at all: the armature alone
  bool armature = true;                  // bones, skinning and their keys; false: the meshes alone
  bool animation = true;                 // bones, skinning and every action
  bool materials = true;                 // the material and its texture
  bool modifiers = true;                 // the result of the modifiers (their render settings)
  int tw = 128, th = 128;                // texture size (the UVs are in its pixels)
  double fps = 12;                       // of the actions
  std::string textureFile;               // the texture next to the model (OBJ, DAE, FBX)
  std::vector<unsigned char> texturePNG; // the texture itself, embedded in glTF, GLB and FBX
  // the materials (Mesh::materials): their textures, each layer once (faces without a
  // material use the sprite's texture above)
  std::vector<ExportImage> images;
  std::vector<ExportMaps> maps;          // one per material
};

struct ExportFile {
  std::string path;
  std::string data;
};

// "gltf,glb,fbx,dae,obj,stl,ply"
const char* exportExtensions();
bool canExport(const std::string& path);
// the formats that keep the bones and the actions
bool exportKeepsAnimation(const std::string& path);
// the formats that use a texture file written next to the model
bool exportUsesTextureFile(const std::string& path);

// a PNG of RGBA pixels (r in the low byte of each value)
std::vector<unsigned char> encodePNG(const std::vector<uint32_t>& rgba, int w, int h);

// the files to write: the model (path) first, then side files (.mtl)
bool exportModel(const Mesh& m, const std::string& path, const ExportOptions& o,
                 std::vector<ExportFile>& files, std::string& error);

} // namespace model3d
