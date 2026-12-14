// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Texture edges: dilation (the colors of the art reach into the transparent texels around it,
// so no seam shows at the edges of the UV islands) and the bleed of a fill past its faces.
// Pixels are RGBA (abgr in memory, alpha in the top byte); 0 alpha is transparent.

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace model3d {

// Fills each transparent texel up to radius texels (8 neighbours a step) from the art with the
// color of the nearest painted texel. crop first clears the painted texels that close to a
// transparent one (a soft or dirty edge), which are then filled again from further inside.
// Returns how many texels changed.
int dilateTexels(std::vector<uint32_t>& px, int w, int h, int radius, int crop = 0);

// The texels (x, y) up to n steps (8 neighbours) from pts, inside w x h, without going into
// blocked; pts themselves included.
std::vector<std::pair<int, int>> growTexels(const std::vector<std::pair<int, int>>& pts, int w, int h, int n,
                                            const std::set<std::pair<int, int>>& blocked);

} // namespace model3d
