// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Import of the 3D model files most used in games: Wavefront OBJ, glTF 2.0
// (.gltf and .glb), FBX (binary and text), COLLADA (.dae), STL and PLY.
// Every mesh becomes an object; the node transforms are applied to the
// vertices, vertices at the same place are joined, Z-up files are turned
// to Y-up. The materials come with their settings and their textures (files or
// embedded bytes), each image once; the program makes a layer of each.

#include "model3d/mesh.h"

#include <string>
#include <vector>

namespace model3d {

// an image a material uses: a file, or bytes embedded in the model
struct ImportedImage {
  std::string path;                       // a texture file (absolute or next to the model)
  std::vector<unsigned char> data;        // or an embedded image
  std::string ext;                        // of the embedded image: png, jpg...
  std::string name;                       // for its layer
  std::string key;                        // the same image is read once
};

// the images (in ImportedModel::images) of a material; -1: none
struct ImportedMaps {
  int base = -1, normal = -1, emission = -1;
};

struct ImportedModel {
  Mesh mesh;                              // UVs from 0 to 1, v = 0 at the top of the image;
                                          // mesh.materials hold the settings (their layers: "")
  bool hasUV = false;                     // some face had texture coordinates
  std::vector<ImportedImage> images;
  std::vector<ImportedMaps> maps;         // one per material of the mesh
  std::vector<std::string> notes;         // what was left out or changed
  double fps = 0;                         // of the imported actions (0: none)
};

// the extensions it reads, without dots: "obj,gltf,glb,fbx,dae,stl,ply"
const char* importExtensions();
bool canImport(const std::string& path);

// reads the file (the extension says the format)
bool importModelFile(const std::string& path, ImportedModel& out, std::string& error);
// the same from bytes; dir is where side files (.mtl, .bin, textures) are looked for
bool importModelData(const std::string& data, const std::string& ext, const std::string& dir,
                     ImportedModel& out, std::string& error);

// last step: a too big or too small model is scaled to about 4 units (with its bones and their
// moves), UVs go to texture pixels (tw x th, or the texW x texH of the face's material) and
// faces without UVs are unwrapped
void finishImport(ImportedModel& im, int tw, int th);

} // namespace model3d
