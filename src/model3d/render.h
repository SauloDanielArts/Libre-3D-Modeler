// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Software renderer: projection, a z-buffer rasterizer with perspective
// correct texture lookups (nearest texel, the pixel-art look), flat shading
// in 16 levels and near/far clipping. Colors are 32-bit RGBA with red in the
// low byte (0xAABBGGRR); a texel with alpha < 128 is transparent.

#include "model3d/mesh.h"

#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace model3d {

// Where the view looks from.
struct ViewParams {
  bool persp = true;            // orbit camera (yaw/pitch/dist around target)
  double yaw = 0, pitch = 0, roll = 0, dist = 5, lens = 50;
  bool ortho = false;           // orthographic orbit camera
  Vec3 target{{0, 0, 0}};
  double clipStart = -1, clipEnd = -1;   // < 0: default near plane / no far plane
  // camera view framing: the camera frame is camZoom of the view height
  bool hasCamZoom = false;
  double camZoom = 1;
  double camAspect = 0;                  // 0: w / h
  double shiftX = 0, shiftY = 0;
  // fixed axis views (persp == false): the view axes, zoom and pan
  Vec3 R{{1, 0, 0}}, U{{0, 1, 0}}, F{{0, 0, 1}};
  double zoom = 1, panX = 0, panY = 0;
};

struct RenderCamera {
  int w = 0, h = 0;
  double cx = 0, cy = 0;
  Vec3 R{{1, 0, 0}}, U{{0, 1, 0}}, F{{0, 0, 1}};
  Vec3 pos{{0, 0, 0}};
  bool persp = false;
  double k = 1;
  double panX = 0, panY = 0;
  double nearClip = -1, farClip = -1;   // < 0: default / none
};

RenderCamera makeCamera(const ViewParams& view, int w, int h, double pxScale = 1);

struct Projected {
  bool ok = false;       // false: behind the eye
  double x = 0, y = 0;   // screen position
  double iz = 0;         // depth key (bigger = nearer)
  double q = 1;          // perspective factor
  double zc = 0;         // distance along the view direction
};
Projected project(const RenderCamera& cam, const Vec3& p);

struct RenderBuffer {
  int w = 0, h = 0;
  std::vector<uint32_t> col;    // color of the nearest opaque surface (0 = nothing)
  std::vector<double> cdep;     // its depth key
  std::vector<double> dep;      // depth key of the nearest surface, even a transparent texel
  std::vector<int> fid;         // face at dep (index + 1, 0 = none): for picking
  std::vector<int> cfid;        // face at cdep
  std::vector<int> ti;          // texel at dep (index + 1)
  std::vector<int> cti;         // texel at cdep
  std::map<int, int> faceLevel; // shading level (0..16) of each face drawn (index + 1)

  RenderBuffer() { }
  RenderBuffer(int w, int h) { resize(w, h); }
  void resize(int w, int h);
  void clear();
};

struct Texture {
  const uint32_t* data = nullptr;
  int w = 0, h = 0;
  int stride = 0;     // pixels of a row of data (0: w); a material may use only part of its layer
  int wrap = 0;       // past the border: 0 repeat, 1 clamp, 2 mirror (TexWrap)
};

struct LightRig;   // light.h

struct RenderOptions {
  uint32_t solid = 0xffb0b0b0;          // color without a texture
  bool holes = false;                    // transparent texels as a checkerboard
  bool backfaces = false;                // draw the back of one-sided faces too
  bool shading = true;
  std::set<int> darken;                  // faces drawn darker (selected)
  std::map<int, uint32_t> faceColor;     // faces drawn with a plain color
  std::set<int> hiddenObjects;           // objects not drawn
  bool editHidden = false;               // the faces hidden in Edit Mode (Face::hide) are not drawn
  bool faceOrientation = false;          // fronts blue, backs red (the backs are drawn too)
  // the base color texture of each material (index = Face::mat - 1); no data: its color alone
  std::vector<Texture> matTex;
  // camera effects (camera_fx.h); the defaults change nothing
  double snap = 0;                       // vertices on a grid of this many pixels
  double affine = 0;                     // 0 perspective-correct textures, 1 affine
  bool threePoint = false;               // three-point texture filter (N64)
  int texBits = 8;                       // bits a channel the texels keep
  double drawDist = 0;                   // faces with a vertex farther than this are not drawn (0: all)
  int celBands = 0;                      // cel shading: the light in this many bands (0: off)
  const LightRig* lights = nullptr;      // the scene's lights, on each pixel (null: the fixed light)
  const RenderOutput* output = nullptr;  // renderPicture: the background of the picture
};

void render(const Mesh& m, const RenderCamera& cam, RenderBuffer& b, const Texture* tex,
            const RenderOptions& opts = RenderOptions());

// darkens the outline of each face (k / 256)
void darkenEdges(RenderBuffer& b, int k);

uint32_t shadeColor(uint32_t c, int level);
std::vector<uint32_t> checkerTexture(int w, int h);

} // namespace model3d
