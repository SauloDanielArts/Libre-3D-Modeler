// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

#include "model3d/video.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <tuple>

#ifdef _WIN32
  #include <windows.h>
  #include <codecapi.h>
  #include <mfapi.h>
  #include <mferror.h>
  #include <mfidl.h>
  #include <mfreadwrite.h>
#endif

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

#ifdef _WIN32

namespace {

// releases a COM pointer at the end of its scope
template <typename T>
struct ComPtr {
  T* p = nullptr;
  ~ComPtr()
  {
    if (p) p->Release();
  }
  T** operator&() { return &p; }
  T* operator->() const { return p; }
};

std::wstring widen(const std::string& s)
{
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], n);
  out.resize(size_t(n - 1));
  return out;
}

// RGBA (red in the low byte) to NV12, BT.709 limited range. w and h are even;
// rows and columns past the source repeat its last ones.
void toNv12(const std::vector<uint32_t>& px, int srcW, int srcH, int w, int h, uint8_t* out)
{
  auto at = [&](int x, int y) { return px[size_t(std::min(y, srcH - 1)) * srcW + std::min(x, srcW - 1)]; };
  uint8_t* luma = out;
  uint8_t* chroma = out + size_t(w) * h;
  for (int y = 0; y < h; y += 2) {
    for (int x = 0; x < w; x += 2) {
      int sr = 0, sg = 0, sb = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const uint32_t c = at(x + dx, y + dy);
          const int r = int(c & 255), g = int((c >> 8) & 255), b = int((c >> 16) & 255);
          luma[size_t(y + dy) * w + x + dx] = uint8_t(16 + ((47 * r + 157 * g + 16 * b + 128) >> 8));
          sr += r;
          sg += g;
          sb += b;
        }
      // the 2x2 average: the sums are 4x, so shift by 10 instead of 8
      uint8_t* uv = chroma + size_t(y / 2) * w + x;
      uv[0] = uint8_t(128 + ((-26 * sr - 86 * sg + 112 * sb + 512) >> 10));
      uv[1] = uint8_t(128 + ((112 * sr - 102 * sg - 10 * sb + 512) >> 10));
    }
  }
}

uint64_t getBe(const std::string& d, size_t at, int bytes)
{
  uint64_t v = 0;
  for (int i = 0; i < bytes; ++i) v = (v << 8) | uint8_t(d[at + i]);
  return v;
}

void putBe(std::string& d, size_t at, int bytes, uint64_t v)
{
  for (int i = bytes - 1; i >= 0; --i, v >>= 8) d[at + i] = char(v & 255);
}

// the boxes of d[from, to): type, start, header size, end; false when malformed
bool mp4Boxes(const std::string& d, size_t from, size_t to,
              std::vector<std::tuple<std::string, size_t, size_t, size_t>>& out)
{
  for (size_t at = from; at < to;) {
    if (to - at < 8) return false;
    uint64_t size = getBe(d, at, 4);
    size_t head = 8;
    if (size == 1) {
      if (to - at < 16) return false;
      size = getBe(d, at + 8, 8);
      head = 16;
    }
    else if (size == 0)
      size = to - at;
    if (size < head || size > to - at) return false;
    out.emplace_back(d.substr(at + 4, 4), at, head, at + size_t(size));
    at += size_t(size);
  }
  return true;
}

// adds delta to every chunk offset (stco/co64) inside the box d[from, to)
bool shiftChunkOffsets(std::string& d, size_t from, size_t to, uint64_t delta)
{
  std::vector<std::tuple<std::string, size_t, size_t, size_t>> boxes;
  if (!mp4Boxes(d, from, to, boxes)) return false;
  for (const auto& [type, start, head, end] : boxes) {
    const size_t body = start + head;
    if (type == "trak" || type == "mdia" || type == "minf" || type == "stbl") {
      if (!shiftChunkOffsets(d, body, end, delta)) return false;
    }
    else if (type == "stco" || type == "co64") {
      const int bytes = type == "stco" ? 4 : 8;
      if (end - body < 8) return false;
      const uint64_t n = getBe(d, body + 4, 4);
      if (n > (end - body - 8) / bytes) return false;
      for (uint64_t i = 0; i < n; ++i) {
        const size_t at = body + 8 + size_t(i) * bytes;
        const uint64_t v = getBe(d, at, bytes) + delta;
        if (bytes == 4 && v > 0xFFFFFFFFull) return false;
        putBe(d, at, bytes, v);
      }
    }
  }
  return true;
}

// moves the moov box (the index) before mdat, as ffmpeg's faststart does, so
// web playback starts before the whole file is downloaded
void moveMoovFirst(const std::string& path)
{
  std::string d;
  {
    std::ifstream in(path, std::ios::binary);
    if (!in) return;
    d.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  std::vector<std::tuple<std::string, size_t, size_t, size_t>> boxes;
  if (!mp4Boxes(d, 0, d.size(), boxes)) return;
  size_t moov = boxes.size(), mdat = boxes.size();
  for (size_t i = 0; i < boxes.size(); ++i) {
    if (std::get<0>(boxes[i]) == "moov" && moov == boxes.size()) moov = i;
    if (std::get<0>(boxes[i]) == "mdat" && mdat == boxes.size()) mdat = i;
  }
  if (moov == boxes.size() || mdat == boxes.size() || moov < mdat) return;
  const auto& [t, moovStart, moovHead, moovEnd] = boxes[moov];
  std::string moovBox = d.substr(moovStart, moovEnd - moovStart);
  if (!shiftChunkOffsets(moovBox, moovHead, moovBox.size(), moovBox.size())) return;
  const size_t mdatStart = std::get<1>(boxes[mdat]);
  std::string out = d.substr(0, mdatStart) + moovBox + d.substr(mdatStart, moovStart - mdatStart) + d.substr(moovEnd);
  // a new file first: a failed write keeps the playable original
  const std::string tmp = path + ".tmp";
  std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
  f.write(out.data(), std::streamsize(out.size()));
  f.close();
  if (!f || !MoveFileExW(widen(tmp).c_str(), widen(path).c_str(), MOVEFILE_REPLACE_EXISTING))
    std::remove(tmp.c_str());
}

void setBt709(IMFMediaType* t)
{
  t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
  t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
  t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
  t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
}

} // namespace

bool writeMp4(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error)
{
  if (w < 1 || h < 1 || frames < 1 || fpsNum < 1 || fpsDen < 1) {
    error = "invalid video size or frame rate";
    return false;
  }
  // H.264 with 4:2:0 color needs an even size: pad by one row/column
  const int ew = (w + 1) & ~1, eh = (h + 1) & ~1;
  const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const bool coOwned = SUCCEEDED(co);   // else COM is already up in another mode: use it
  if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
    if (coOwned) CoUninitialize();
    error = "Media Foundation is not available";
    return false;
  }
  bool started = false;
  const bool ok = [&]() -> bool {
    auto fail = [&](const char* what, HRESULT hr) {
      char code[32];
      std::snprintf(code, sizeof(code), " (0x%08lx)", (unsigned long)hr);
      error = std::string(what) + code;
      return false;
    };
    ComPtr<IMFAttributes> attrs;
    HRESULT hr = MFCreateAttributes(&attrs, 2);
    if (FAILED(hr)) return fail("cannot create the writer attributes", hr);
    attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
    attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
    ComPtr<IMFSinkWriter> writer;
    hr = MFCreateSinkWriterFromURL(widen(path).c_str(), nullptr, attrs.p, &writer);
    if (FAILED(hr)) return fail(("cannot create " + path).c_str(), hr);
    started = true;

    // about 0.15 bit per pixel, kept between 2 and 50 Mbit/s
    const double fps = double(fpsNum) / fpsDen;
    const UINT32 bitrate = UINT32(std::clamp(double(ew) * eh * fps * 0.15, 2e6, 5e7));
    ComPtr<IMFMediaType> outType;
    if (FAILED(hr = MFCreateMediaType(&outType))) return fail("cannot create the video type", hr);
    outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    outType->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
    outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    outType->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    MFSetAttributeSize(outType.p, MF_MT_FRAME_SIZE, UINT32(ew), UINT32(eh));
    MFSetAttributeRatio(outType.p, MF_MT_FRAME_RATE, UINT32(fpsNum), UINT32(fpsDen));
    MFSetAttributeRatio(outType.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    setBt709(outType.p);
    DWORD stream = 0;
    if (FAILED(hr = writer->AddStream(outType.p, &stream))) return fail("cannot add the H.264 stream", hr);

    ComPtr<IMFMediaType> inType;
    if (FAILED(hr = MFCreateMediaType(&inType))) return fail("cannot create the video type", hr);
    inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(inType.p, MF_MT_FRAME_SIZE, UINT32(ew), UINT32(eh));
    MFSetAttributeRatio(inType.p, MF_MT_FRAME_RATE, UINT32(fpsNum), UINT32(fpsDen));
    MFSetAttributeRatio(inType.p, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    setBt709(inType.p);
    hr = writer->SetInputMediaType(stream, inType.p, nullptr);
    if (hr == MF_E_TOPO_CODEC_NOT_FOUND)
      return fail("Windows has no H.264 encoder (on N editions, install the Media Feature Pack)", hr);
    if (FAILED(hr)) return fail("the H.264 encoder refused the video format", hr);
    if (FAILED(hr = writer->BeginWriting())) return fail("cannot start writing", hr);

    // sample times in 100 ns units, computed from the frame index (no drift)
    auto timeOf = [&](int i) { return LONGLONG(10000000.0 * i * fpsDen / fpsNum + 0.5); };
    const DWORD frameBytes = DWORD(size_t(ew) * eh * 3 / 2);
    std::vector<uint32_t> px;
    for (int i = 0; i < frames; ++i) {
      if (!frameAt(i, px) || int(px.size()) != w * h) {
        error = "rendering frame " + std::to_string(i + 1) + " failed";
        return false;
      }
      ComPtr<IMFMediaBuffer> buffer;
      if (FAILED(hr = MFCreateMemoryBuffer(frameBytes, &buffer))) return fail("out of memory", hr);
      BYTE* data = nullptr;
      if (FAILED(hr = buffer->Lock(&data, nullptr, nullptr))) return fail("cannot lock a frame buffer", hr);
      toNv12(px, w, h, ew, eh, data);
      buffer->Unlock();
      buffer->SetCurrentLength(frameBytes);
      ComPtr<IMFSample> sample;
      if (FAILED(hr = MFCreateSample(&sample))) return fail("out of memory", hr);
      sample->AddBuffer(buffer.p);
      sample->SetSampleTime(timeOf(i));
      sample->SetSampleDuration(timeOf(i + 1) - timeOf(i));
      if (FAILED(hr = writer->WriteSample(stream, sample.p)))
        return fail(("encoding frame " + std::to_string(i + 1) + " failed").c_str(), hr);
    }
    if (FAILED(hr = writer->Finalize())) return fail(("writing " + path + " failed").c_str(), hr);
    writer->Release();   // close the file before moving its boxes
    writer.p = nullptr;
    moveMoovFirst(path);
    return true;
  }();
  MFShutdown();
  if (coOwned) CoUninitialize();
  if (!ok && started) std::remove(path.c_str());   // a partial file
  return ok;
}

#else

bool writeMp4(const std::string&, int, int, int, int, int, const std::function<bool(int, std::vector<uint32_t>&)>&,
              std::string& error)
{
  error = "MP4 without ffmpeg needs Windows (Media Foundation)";
  return false;
}

#endif

} // namespace model3d
