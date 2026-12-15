// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace model3d {

// Writes an uncompressed AVI video (24-bit DIB frames, bottom-up): the
// dependency-free fallback when no ffmpeg is around for MP4. frameAt(i, px)
// fills px with the w*h RGBA pixels (red in the low byte) of frame i and
// returns false to abort. fps is fpsNum/fpsDen frames per second.
bool writeAvi(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error);

} // namespace model3d
