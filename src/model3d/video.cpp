// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

#include "model3d/video.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace model3d {

namespace {

void put16(std::ofstream& f, uint32_t v)
{
  const char b[2] = {char(v & 255), char((v >> 8) & 255)};
  f.write(b, 2);
}

void put32(std::ofstream& f, uint32_t v)
{
  const char b[4] = {char(v & 255), char((v >> 8) & 255), char((v >> 16) & 255), char((v >> 24) & 255)};
  f.write(b, 4);
}

void fourcc(std::ofstream& f, const char* s)
{
  f.write(s, 4);
}

// a chunk header with a placeholder size; returns its offset for patching
std::streampos chunkHead(std::ofstream& f, const char* id)
{
  fourcc(f, id);
  const std::streampos at = f.tellp();
  put32(f, 0);
  return at;
}

void patchSize(std::ofstream& f, std::streampos sizeAt, std::streampos dataStart)
{
  const std::streampos end = f.tellp();
  f.seekp(sizeAt);
  put32(f, uint32_t(end - dataStart));
  f.seekp(end);
}

} // namespace

bool writeAvi(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error)
{
  if (w < 1 || h < 1 || frames < 1 || fpsNum < 1 || fpsDen < 1) {
    error = "invalid video size or frame rate";
    return false;
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) {
    error = "cannot create " + path;
    return false;
  }
  const uint32_t stride = (uint32_t(w) * 3 + 3) & ~3u;
  const uint32_t frameBytes = stride * uint32_t(h);
  const uint32_t usecPerFrame = uint32_t(1000000.0 * fpsDen / fpsNum + 0.5);

  fourcc(f, "RIFF");
  const std::streampos riffSizeAt = f.tellp();
  put32(f, 0);
  fourcc(f, "AVI ");

  // ---- header list ----
  fourcc(f, "LIST");
  const std::streampos hdrlSizeAt = f.tellp();
  put32(f, 0);
  fourcc(f, "hdrl");

  const std::streampos avihAt = chunkHead(f, "avih");
  put32(f, usecPerFrame);
  put32(f, frameBytes * uint32_t(fpsNum) / uint32_t(fpsDen));   // dwMaxBytesPerSec
  put32(f, 0);                                                   // dwPaddingGranularity
  put32(f, 0x10);                                                // dwFlags: HASINDEX
  put32(f, uint32_t(frames));                                    // dwTotalFrames
  put32(f, 0);                                                   // dwInitialFrames
  put32(f, 1);                                                   // dwStreams
  put32(f, frameBytes);                                          // dwSuggestedBufferSize
  put32(f, uint32_t(w));
  put32(f, uint32_t(h));
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  patchSize(f, avihAt, avihAt + 4);

  fourcc(f, "LIST");
  const std::streampos strlSizeAt = f.tellp();
  put32(f, 0);
  fourcc(f, "strl");

  const std::streampos strhAt = chunkHead(f, "strh");
  fourcc(f, "vids");
  fourcc(f, "DIB ");
  put32(f, 0);                                                   // dwFlags
  put16(f, 0);                                                   // wPriority
  put16(f, 0);                                                   // wLanguage
  put32(f, 0);                                                   // dwInitialFrames
  put32(f, uint32_t(fpsDen));                                    // dwScale
  put32(f, uint32_t(fpsNum));                                    // dwRate
  put32(f, 0);                                                   // dwStart
  put32(f, uint32_t(frames));                                    // dwLength
  put32(f, frameBytes);                                          // dwSuggestedBufferSize
  put32(f, 0xFFFFFFFF);                                          // dwQuality
  put32(f, 0);                                                   // dwSampleSize
  put16(f, 0);                                                   // rcFrame
  put16(f, 0);
  put16(f, uint32_t(w));
  put16(f, uint32_t(h));
  patchSize(f, strhAt, strhAt + 4);

  const std::streampos strfAt = chunkHead(f, "strf");            // BITMAPINFOHEADER
  put32(f, 40);
  put32(f, uint32_t(w));
  put32(f, uint32_t(h));                                         // > 0: bottom-up
  put16(f, 1);
  put16(f, 24);
  put32(f, 0);                                                   // biCompression: BI_RGB
  put32(f, frameBytes);
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  patchSize(f, strfAt, strfAt + 4);

  patchSize(f, strlSizeAt, strlSizeAt + 4);
  patchSize(f, hdrlSizeAt, hdrlSizeAt + 4);

  // ---- movie list ----
  fourcc(f, "LIST");
  const std::streampos moviSizeAt = f.tellp();
  put32(f, 0);
  const std::streampos moviAt = f.tellp();
  fourcc(f, "movi");

  std::vector<uint32_t> offsets;
  const size_t rowSize = stride;
  std::vector<uint8_t> row(rowSize);
  std::vector<uint32_t> px;
  for (int i = 0; i < frames; ++i) {
    if (!frameAt(i, px) || int(px.size()) != w * h) {
      error = "rendering frame " + std::to_string(i + 1) + " failed";
      f.close();
      std::remove(path.c_str());
      return false;
    }
    offsets.push_back(uint32_t(f.tellp() - moviAt));
    fourcc(f, "00db");
    put32(f, frameBytes);
    for (int y = h - 1; y >= 0; --y) {
      std::fill(row.begin(), row.end(), uint8_t(0));
      for (int x = 0; x < w; ++x) {
        const uint32_t c = px[size_t(y) * w + x];   // red in the low byte
        row[size_t(x) * 3 + 0] = uint8_t((c >> 16) & 255);
        row[size_t(x) * 3 + 1] = uint8_t((c >> 8) & 255);
        row[size_t(x) * 3 + 2] = uint8_t(c & 255);
      }
      f.write(reinterpret_cast<const char*>(row.data()), stride);
    }
    if (!f) {
      error = "writing " + path + " failed";
      f.close();
      std::remove(path.c_str());
      return false;
    }
  }
  patchSize(f, moviSizeAt, moviSizeAt + 4);

  // ---- index ----
  const std::streampos idxAt = chunkHead(f, "idx1");
  for (uint32_t off : offsets) {
    fourcc(f, "00db");
    put32(f, 0x10);   // keyframe
    put32(f, off);
    put32(f, frameBytes);
  }
  patchSize(f, idxAt, idxAt + 4);

  const std::streampos end = f.tellp();
  f.seekp(riffSizeAt);
  put32(f, uint32_t(std::streamoff(end) - 8));
  f.close();
  if (!f) {
    error = "writing " + path + " failed";
    std::remove(path.c_str());
    return false;
  }
  return true;
}

} // namespace model3d
