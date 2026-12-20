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
// audio (optional): stereo samples (left, right...) at 44100 Hz from the first frame, in 16-bit PCM.
bool writeAvi(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error,
              const std::vector<float>* audio = nullptr);

// Writes an H.264 (BT.709) MP4 through Windows Media Foundation or Android
// MediaCodec, which web players and YouTube accept. Same arguments as writeAvi.
// Returns false with an error on other systems or when there is no H.264 encoder.
// audio (optional, as writeAvi) goes in an AAC track.
bool writeMp4(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error,
              const std::vector<float>* audio = nullptr);

} // namespace model3d
