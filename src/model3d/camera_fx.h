// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Camera effects: a PS1 / N64 look and palettes on the picture of a camera.
// The geometry part goes to the rasterizer (RenderOptions); the screen part
// changes the finished picture. See docs/model3d/EFEITOS-DE-CAMERA.md.

#include "model3d/mesh.h"
#include "model3d/render.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace model3d {

bool sameFx(const CameraFx& a, const CameraFx& b);

struct FxPreset {
  std::string name;
  CameraFx fx;
};
// "Off" first, then the looks
const std::vector<FxPreset>& fxPresets();
// the name of the preset the effects are equal to, or "Custom"
std::string fxPresetName(const CameraFx& fx);

// The screen part on a picture of w x h (0 = empty pixel): fog and height fog (from the depth
// keys of cam), saturation, tint, brightness, contrast, gamma, grain, ink, then a palette or
// fewer bits a channel, with the dither. frame changes the grain.
void screenFx(const CameraFx& fx, std::vector<uint32_t>& img, int w, int h, const std::vector<double>* depth,
              const RenderCamera* cam, const std::vector<uint32_t>& palette, int frame = 0);

// Draws m at W x H (0 = empty pixel, the others opaque). camAt gives the camera of a
// picture of w x h. With fx on, the picture is drawn at W / pixel x H / pixel with the
// geometry effects, goes through the picture effects and screenFx and is made bigger in
// square pixels. frame changes the grain and the VHS lines.
std::vector<uint32_t> renderPicture(const Mesh& m, const std::function<RenderCamera(int, int)>& camAt, int W, int H,
                                    RenderOptions opts, const CameraFx* fx, const std::vector<uint32_t>& palette,
                                    int frame = 0);

// Motion blur: the mean of pictures of the same size (a pixel stays empty if most are empty)
std::vector<uint32_t> meanPicture(const std::vector<std::vector<uint32_t>>& pictures);

// ===== the background of a picture =====
struct BgPreset {
  std::string name;
  int mode;
  uint32_t color, color2;
};
const std::vector<BgPreset>& bgPresets();
std::string bgPresetName(const RenderOutput& out);   // "Custom" when no preset matches
// the empty pixels (alpha 0) take the background
void fillBackground(const RenderOutput& out, std::vector<uint32_t>& img, int w, int h);

} // namespace model3d
