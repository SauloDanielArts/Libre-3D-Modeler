// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors

#include "model3d/video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
#elif defined(__ANDROID__)
  #include <fcntl.h>
  #include <unistd.h>
  #include <media/NdkMediaCodec.h>
  #include <media/NdkMediaFormat.h>
  #include <media/NdkMediaMuxer.h>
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

// the 16-bit samples of the audio heard during frame i (video frames at fpsNum/fpsDen)
void audioOfFrame(const std::vector<float>& audio, int i, int fpsNum, int fpsDen, std::vector<int16_t>& out)
{
  const int64_t n = int64_t(audio.size() / 2);
  auto at = [&](int k) { return std::min(n, int64_t(double(k) * 44100 * fpsDen / fpsNum + 0.5)); };
  const int64_t a = at(i), b = at(i + 1);
  out.resize(size_t(std::max<int64_t>(0, b - a)) * 2);
  for (int64_t k = a; k < b; ++k)
    for (int c = 0; c < 2; ++c) {
      const float v = std::max(-1.0f, std::min(1.0f, audio[size_t(k * 2 + c)]));
      out[size_t((k - a) * 2 + c)] = int16_t(std::lround(v * 32767));
    }
}

} // namespace

bool writeAvi(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error,
              const std::vector<float>* audio)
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
  const bool sound = audio && !audio->empty();
  const int64_t soundFrames = sound ? std::min(int64_t(audio->size() / 2), int64_t(double(frames) * 44100 * fpsDen / fpsNum + 0.5)) : 0;
  put32(f, sound ? 2 : 1);                                       // dwStreams
  put32(f, frameBytes);                                          // dwSuggestedBufferSize
  put32(f, uint32_t(w));
  put32(f, uint32_t(h));
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  put32(f, 0);
  patchSize(f, avihAt, avihAt + std::streamoff(4));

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
  patchSize(f, strhAt, strhAt + std::streamoff(4));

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
  patchSize(f, strfAt, strfAt + std::streamoff(4));

  patchSize(f, strlSizeAt, strlSizeAt + std::streamoff(4));
  if (sound) {
    // the audio stream: 16-bit PCM, stereo, 44100 Hz
    fourcc(f, "LIST");
    const std::streampos aSizeAt = f.tellp();
    put32(f, 0);
    fourcc(f, "strl");
    const std::streampos ahAt = chunkHead(f, "strh");
    fourcc(f, "auds");
    put32(f, 0);
    put32(f, 0);
    put16(f, 0);
    put16(f, 0);
    put32(f, 0);
    put32(f, 4);                                                 // dwScale: a block
    put32(f, 44100 * 4);                                         // dwRate: bytes a second
    put32(f, 0);
    put32(f, uint32_t(soundFrames));                             // dwLength in blocks
    put32(f, 44100 * 4);
    put32(f, 0xFFFFFFFF);
    put32(f, 4);                                                 // dwSampleSize
    put16(f, 0);
    put16(f, 0);
    put16(f, 0);
    put16(f, 0);
    patchSize(f, ahAt, ahAt + std::streamoff(4));
    const std::streampos afAt = chunkHead(f, "strf");            // WAVEFORMATEX
    put16(f, 1);
    put16(f, 2);
    put32(f, 44100);
    put32(f, 44100 * 4);
    put16(f, 4);
    put16(f, 16);
    put16(f, 0);
    patchSize(f, afAt, afAt + std::streamoff(4));
    patchSize(f, aSizeAt, aSizeAt + std::streamoff(4));
  }
  patchSize(f, hdrlSizeAt, hdrlSizeAt + std::streamoff(4));

  // ---- movie list ----
  fourcc(f, "LIST");
  const std::streampos moviSizeAt = f.tellp();
  put32(f, 0);
  const std::streampos moviAt = f.tellp();
  fourcc(f, "movi");

  std::vector<uint32_t> offsets;
  std::vector<std::pair<uint32_t, uint32_t>> soundChunks;   // offset, size
  std::vector<int16_t> pcm;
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
    if (sound) {
      audioOfFrame(*audio, i, fpsNum, fpsDen, pcm);
      if (!pcm.empty()) {
        soundChunks.push_back({uint32_t(f.tellp() - moviAt), uint32_t(pcm.size() * 2)});
        fourcc(f, "01wb");
        put32(f, uint32_t(pcm.size() * 2));
        for (int16_t v : pcm) put16(f, uint16_t(v));
      }
    }
    if (!f) {
      error = "writing " + path + " failed";
      f.close();
      std::remove(path.c_str());
      return false;
    }
  }
  patchSize(f, moviSizeAt, moviSizeAt + std::streamoff(4));

  // ---- index ----
  const std::streampos idxAt = chunkHead(f, "idx1");
  for (uint32_t off : offsets) {
    fourcc(f, "00db");
    put32(f, 0x10);   // keyframe
    put32(f, off);
    put32(f, frameBytes);
  }
  for (const auto& sc : soundChunks) {
    fourcc(f, "01wb");
    put32(f, 0x10);
    put32(f, sc.first);
    put32(f, sc.second);
  }
  patchSize(f, idxAt, idxAt + std::streamoff(4));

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

#if defined(_WIN32) || defined(__ANDROID__)

namespace {

#ifdef _WIN32
std::wstring widen(const std::string& s)
{
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &out[0], n);
  out.resize(size_t(n - 1));
  return out;
}
#endif

// RGBA (red in the low byte) to YUV 4:2:0, BT.709 limited range. w and h are even;
// rows and columns past the source repeat its last ones. A luma row takes stride
// bytes and the luma plane rows rows; planar puts U then V (I420), else UV pairs (NV12).
void toYuv420(const std::vector<uint32_t>& px, int srcW, int srcH, int w, int h, uint8_t* out,
              int stride, int rows, bool planar)
{
  auto at = [&](int x, int y) { return px[size_t(std::min(y, srcH - 1)) * srcW + std::min(x, srcW - 1)]; };
  uint8_t* luma = out;
  uint8_t* chroma = out + size_t(stride) * rows;
  uint8_t* chromaV = chroma + size_t(stride / 2) * (rows / 2);
  for (int y = 0; y < h; y += 2) {
    for (int x = 0; x < w; x += 2) {
      int sr = 0, sg = 0, sb = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          const uint32_t c = at(x + dx, y + dy);
          const int r = int(c & 255), g = int((c >> 8) & 255), b = int((c >> 16) & 255);
          luma[size_t(y + dy) * stride + x + dx] = uint8_t(16 + ((47 * r + 157 * g + 16 * b + 128) >> 8));
          sr += r;
          sg += g;
          sb += b;
        }
      // the 2x2 average: the sums are 4x, so shift by 10 instead of 8
      const uint8_t u = uint8_t(128 + ((-26 * sr - 86 * sg + 112 * sb + 512) >> 10));
      const uint8_t v = uint8_t(128 + ((112 * sr - 102 * sg - 10 * sb + 512) >> 10));
      if (planar) {
        chroma[size_t(y / 2) * (stride / 2) + x / 2] = u;
        chromaV[size_t(y / 2) * (stride / 2) + x / 2] = v;
      }
      else {
        uint8_t* uv = chroma + size_t(y / 2) * stride + x;
        uv[0] = u;
        uv[1] = v;
      }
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
#ifdef _WIN32
  const bool moved = f && MoveFileExW(widen(tmp).c_str(), widen(path).c_str(), MOVEFILE_REPLACE_EXISTING);
#else
  const bool moved = f && std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
  if (!moved)
    std::remove(tmp.c_str());
}

// about 0.15 bit per pixel, kept between 2 and 50 Mbit/s
double bitrateFor(int w, int h, double fps)
{
  return std::clamp(double(w) * h * fps * 0.15, 2e6, 5e7);
}

} // namespace

#endif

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

void setBt709(IMFMediaType* t)
{
  t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
  t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
  t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
  t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
}

} // namespace

bool writeMp4(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error,
              const std::vector<float>* audio)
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

    const UINT32 bitrate = UINT32(bitrateFor(ew, eh, double(fpsNum) / fpsDen));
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
    // the sound: AAC from 16-bit PCM
    const bool sound = audio && !audio->empty();
    DWORD aStream = 0;
    if (sound) {
      ComPtr<IMFMediaType> aOut;
      if (FAILED(hr = MFCreateMediaType(&aOut))) return fail("cannot create the audio type", hr);
      aOut->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      aOut->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
      aOut->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
      aOut->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
      aOut->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
      aOut->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kbit/s
      if (FAILED(hr = writer->AddStream(aOut.p, &aStream))) return fail("cannot add the AAC stream", hr);
      ComPtr<IMFMediaType> aIn;
      if (FAILED(hr = MFCreateMediaType(&aIn))) return fail("cannot create the audio type", hr);
      aIn->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
      aIn->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
      aIn->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
      aIn->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 44100);
      aIn->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
      aIn->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
      aIn->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 44100 * 4);
      if (FAILED(hr = writer->SetInputMediaType(aStream, aIn.p, nullptr))) return fail("the AAC encoder refused the sound", hr);
    }
    if (FAILED(hr = writer->BeginWriting())) return fail("cannot start writing", hr);
    std::vector<int16_t> pcm;
    int64_t soundAt = 0;   // samples written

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
      toYuv420(px, w, h, ew, eh, data, ew, eh, false);
      buffer->Unlock();
      buffer->SetCurrentLength(frameBytes);
      ComPtr<IMFSample> sample;
      if (FAILED(hr = MFCreateSample(&sample))) return fail("out of memory", hr);
      sample->AddBuffer(buffer.p);
      sample->SetSampleTime(timeOf(i));
      sample->SetSampleDuration(timeOf(i + 1) - timeOf(i));
      if (FAILED(hr = writer->WriteSample(stream, sample.p)))
        return fail(("encoding frame " + std::to_string(i + 1) + " failed").c_str(), hr);
      if (sound) {
        audioOfFrame(*audio, i, fpsNum, fpsDen, pcm);
        if (!pcm.empty()) {
          const DWORD bytes = DWORD(pcm.size() * 2);
          ComPtr<IMFMediaBuffer> ab;
          if (FAILED(hr = MFCreateMemoryBuffer(bytes, &ab))) return fail("out of memory", hr);
          BYTE* ad = nullptr;
          if (FAILED(hr = ab->Lock(&ad, nullptr, nullptr))) return fail("cannot lock a sound buffer", hr);
          std::memcpy(ad, pcm.data(), bytes);
          ab->Unlock();
          ab->SetCurrentLength(bytes);
          ComPtr<IMFSample> as;
          if (FAILED(hr = MFCreateSample(&as))) return fail("out of memory", hr);
          as->AddBuffer(ab.p);
          const int64_t n = int64_t(pcm.size() / 2);
          as->SetSampleTime(LONGLONG(soundAt * 10000000 / 44100));
          as->SetSampleDuration(LONGLONG((soundAt + n) * 10000000 / 44100 - soundAt * 10000000 / 44100));
          soundAt += n;
          if (FAILED(hr = writer->WriteSample(aStream, as.p))) return fail("encoding the sound failed", hr);
        }
      }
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

#elif defined(__ANDROID__)

namespace {

// MediaCodec color formats for byte-buffer input
constexpr int32_t kColorNv12 = 21;   // COLOR_FormatYUV420SemiPlanar
constexpr int32_t kColorI420 = 19;   // COLOR_FormatYUV420Planar

struct AacPacket {
  std::vector<uint8_t> data;
  AMediaCodecBufferInfo info;
};

// the first `samples` of the sound as AAC packets; returns their format (null: no sound)
AMediaFormat* encodeAac(const std::vector<float>& audio, int64_t samples, std::vector<AacPacket>& out)
{
  AMediaCodec* c = AMediaCodec_createEncoderByType("audio/mp4a-latm");
  if (!c) return nullptr;
  AMediaFormat* f = AMediaFormat_new();
  AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
  AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_SAMPLE_RATE, 44100);
  AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
  AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, 192000);
  AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_AAC_PROFILE, 2);   // AAC LC
  AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, 16384);
  const bool started = AMediaCodec_configure(c, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK &&
                       AMediaCodec_start(c) == AMEDIA_OK;
  AMediaFormat_delete(f);
  if (!started) {
    AMediaCodec_delete(c);
    return nullptr;
  }
  AMediaFormat* fmt = nullptr;
  auto timeOf = [](int64_t s) { return uint64_t(s * 1000000 / 44100); };
  int64_t at = 0;
  bool inputDone = false, done = false;
  int idle = 0;
  while (!done && idle < 1000) {
    if (!inputDone) {
      const ssize_t in = AMediaCodec_dequeueInputBuffer(c, 10000);
      if (in >= 0) {
        size_t cap = 0;
        uint8_t* buf = AMediaCodec_getInputBuffer(c, size_t(in), &cap);
        const int64_t n = buf ? std::min<int64_t>(int64_t(cap / 4), samples - at) : 0;
        if (n <= 0) {
          AMediaCodec_queueInputBuffer(c, size_t(in), 0, 0, timeOf(at), AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
          inputDone = true;
        }
        else {
          int16_t* d = reinterpret_cast<int16_t*>(buf);
          for (int64_t k = 0; k < n * 2; ++k)
            d[k] = int16_t(std::lround(std::max(-1.0f, std::min(1.0f, audio[size_t(at * 2 + k)])) * 32767));
          AMediaCodec_queueInputBuffer(c, size_t(in), 0, size_t(n * 4), timeOf(at), 0);
          at += n;
        }
      }
    }
    AMediaCodecBufferInfo info;
    const ssize_t o = AMediaCodec_dequeueOutputBuffer(c, &info, 10000);
    if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
      if (fmt) AMediaFormat_delete(fmt);
      fmt = AMediaCodec_getOutputFormat(c);
      continue;
    }
    if (o < 0) {
      if (inputDone) ++idle;
      continue;
    }
    size_t size = 0;
    uint8_t* d = AMediaCodec_getOutputBuffer(c, size_t(o), &size);
    if (d && info.size > 0 && !(info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
      AacPacket p;
      p.data.assign(d + info.offset, d + info.offset + info.size);
      p.info = info;
      p.info.offset = 0;
      p.info.flags = 0;
      out.push_back(std::move(p));
    }
    AMediaCodec_releaseOutputBuffer(c, size_t(o), false);
    if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) done = true;
  }
  AMediaCodec_stop(c);
  AMediaCodec_delete(c);
  if (!done || out.empty()) {
    if (fmt) AMediaFormat_delete(fmt);
    out.clear();
    return nullptr;
  }
  return fmt;
}

} // namespace

bool writeMp4(const std::string& path, int w, int h, int fpsNum, int fpsDen, int frames,
              const std::function<bool(int, std::vector<uint32_t>&)>& frameAt, std::string& error,
              const std::vector<float>* audio)
{
  if (w < 1 || h < 1 || frames < 1 || fpsNum < 1 || fpsDen < 1) {
    error = "invalid video size or frame rate";
    return false;
  }
  // H.264 with 4:2:0 color needs an even size: pad by one row/column
  const int ew = (w + 1) & ~1, eh = (h + 1) & ~1;
  const double fps = double(fpsNum) / fpsDen;
  AMediaCodec* codec = AMediaCodec_createEncoderByType("video/avc");
  if (!codec) {
    error = "this device has no H.264 encoder";
    return false;
  }

  // the encoder takes NV12 or I420, depending on the device
  bool planar = false;
  bool configured = false;
  for (int32_t color : {kColorNv12, kColorI420}) {
    AMediaFormat* f = AMediaFormat_new();
    AMediaFormat_setString(f, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_WIDTH, ew);
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_HEIGHT, eh);
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_BIT_RATE, int32_t(bitrateFor(ew, eh, fps)));
    AMediaFormat_setFloat(f, AMEDIAFORMAT_KEY_FRAME_RATE, float(fps));
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
    AMediaFormat_setInt32(f, AMEDIAFORMAT_KEY_COLOR_FORMAT, color);
    // BT.709, limited range, SDR
    AMediaFormat_setInt32(f, "color-standard", 1);
    AMediaFormat_setInt32(f, "color-range", 2);
    AMediaFormat_setInt32(f, "color-transfer", 3);
    configured = AMediaCodec_configure(codec, f, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) == AMEDIA_OK;
    AMediaFormat_delete(f);
    if (configured) {
      planar = color == kColorI420;
      break;
    }
  }
  if (!configured || AMediaCodec_start(codec) != AMEDIA_OK) {
    AMediaCodec_delete(codec);
    error = "the H.264 encoder refused the video format";
    return false;
  }

  // the buffer layout the encoder expects (Android 9 and newer tell it)
  int stride = ew, rows = eh;
  if (__builtin_available(android 28, *)) {
    if (AMediaFormat* in = AMediaCodec_getInputFormat(codec)) {
      int32_t v = 0;
      if (AMediaFormat_getInt32(in, "stride", &v) && v >= ew) stride = v;
      if (AMediaFormat_getInt32(in, "slice-height", &v) && v >= eh) rows = v;
      AMediaFormat_delete(in);
    }
  }

  // the sound, encoded before the frames: the muxer starts with both tracks
  std::vector<AacPacket> aac;
  AMediaFormat* aacFormat = nullptr;
  if (audio && !audio->empty()) {
    const int64_t n = std::min(int64_t(audio->size() / 2), int64_t(double(frames) * 44100 * fpsDen / fpsNum + 0.5));
    aacFormat = encodeAac(*audio, n, aac);
  }
  ssize_t aacTrack = -1;

  const int fd = open(path.c_str(), O_CREAT | O_TRUNC | O_RDWR, 0644);
  AMediaMuxer* muxer = fd >= 0 ? AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4) : nullptr;
  if (!muxer) {
    if (aacFormat) AMediaFormat_delete(aacFormat);
    if (fd >= 0) close(fd);
    AMediaCodec_stop(codec);
    AMediaCodec_delete(codec);
    error = "cannot create " + path;
    return false;
  }

  ssize_t track = -1;
  bool muxing = false, ended = false;
  // moves the encoded frames to the file; at the end, waits for the last one
  auto drain = [&](bool last) -> bool {
    for (;;) {
      AMediaCodecBufferInfo info;
      const ssize_t idx = AMediaCodec_dequeueOutputBuffer(codec, &info, last ? 10000 : 0);
      if (idx == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        AMediaFormat* of = AMediaCodec_getOutputFormat(codec);
        track = AMediaMuxer_addTrack(muxer, of);
        AMediaFormat_delete(of);
        if (aacFormat) aacTrack = AMediaMuxer_addTrack(muxer, aacFormat);
        if (track < 0 || AMediaMuxer_start(muxer) != AMEDIA_OK) {
          error = "cannot start the MP4 file";
          return false;
        }
        muxing = true;
        if (aacTrack >= 0)
          for (const AacPacket& p : aac) AMediaMuxer_writeSampleData(muxer, size_t(aacTrack), p.data.data(), &p.info);
        continue;
      }
      if (idx == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
        if (last && !ended) continue;
        return true;
      }
      if (idx < 0) continue;   // output buffers changed
      size_t size = 0;
      uint8_t* data = AMediaCodec_getOutputBuffer(codec, size_t(idx), &size);
      const bool config = (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) != 0;
      if (data && info.size > 0 && !config && muxing)
        AMediaMuxer_writeSampleData(muxer, size_t(track), data + info.offset, &info);
      AMediaCodec_releaseOutputBuffer(codec, size_t(idx), false);
      if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
        ended = true;
        return true;
      }
    }
  };

  // frame times in microseconds, computed from the frame index (no drift)
  auto timeOf = [&](int i) { return int64_t(1e6 * i * fpsDen / fpsNum + 0.5); };
  const size_t frameBytes = size_t(stride) * rows * 3 / 2;
  bool ok = true;
  std::vector<uint32_t> px;
  for (int i = 0; ok && i <= frames; ++i) {
    if (i < frames && (!frameAt(i, px) || int(px.size()) != w * h)) {
      error = "rendering frame " + std::to_string(i + 1) + " failed";
      ok = false;
      break;
    }
    ssize_t in = -1;
    while (ok && (in = AMediaCodec_dequeueInputBuffer(codec, 10000)) < 0)
      ok = drain(false);
    if (!ok) break;
    size_t cap = 0;
    uint8_t* buf = AMediaCodec_getInputBuffer(codec, size_t(in), &cap);
    if (i == frames) {
      // no more frames: the end of the stream
      AMediaCodec_queueInputBuffer(codec, size_t(in), 0, 0, uint64_t(timeOf(i)), AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
      break;
    }
    if (!buf || cap < frameBytes) {
      error = "the H.264 encoder's buffer is too small";
      ok = false;
      break;
    }
    toYuv420(px, w, h, ew, eh, buf, stride, rows, planar);
    if (AMediaCodec_queueInputBuffer(codec, size_t(in), 0, frameBytes, uint64_t(timeOf(i)), 0) != AMEDIA_OK) {
      error = "encoding frame " + std::to_string(i + 1) + " failed";
      ok = false;
    }
    else
      ok = drain(false);
  }
  if (ok) ok = drain(true);
  if (ok && !muxing) {
    error = "the H.264 encoder wrote no frames";
    ok = false;
  }

  if (muxing) AMediaMuxer_stop(muxer);
  AMediaMuxer_delete(muxer);
  if (aacFormat) AMediaFormat_delete(aacFormat);
  close(fd);
  AMediaCodec_stop(codec);
  AMediaCodec_delete(codec);
  if (!ok) {
    std::remove(path.c_str());   // a partial file
    return false;
  }
  moveMoovFirst(path);
  return true;
}

#else

bool writeMp4(const std::string&, int, int, int, int, int, const std::function<bool(int, std::vector<uint32_t>&)>&,
              std::string& error, const std::vector<float>*)
{
  error = "MP4 without ffmpeg needs Windows (Media Foundation) or Android (MediaCodec)";
  return false;
}

#endif

} // namespace model3d
