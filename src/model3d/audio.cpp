// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/audio.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace model3d {

namespace {

std::mutex g_fontMutex;
std::string g_fontPath;

} // namespace

// the decoders (audio_decode.cpp)
bool decodeWav(const std::string& bytes, Pcm& out, std::string& error);
bool decodeOgg(const std::string& bytes, Pcm& out, std::string& error);
bool decodeMp3(const std::string& bytes, Pcm& out, std::string& error);
bool decodeFlac(const std::string& bytes, Pcm& out, std::string& error);
bool decodeMidi(const std::string& bytes, const std::string& font, Pcm& out, std::string& error);

void setSoundFontPath(const std::string& path)
{
  std::lock_guard<std::mutex> lock(g_fontMutex);
  g_fontPath = path;
}

std::string soundFontPath()
{
  std::lock_guard<std::mutex> lock(g_fontMutex);
  return g_fontPath;
}

std::string soundFormat(const std::string& b)
{
  auto at = [&](size_t i, const char* s) { return b.size() >= i + std::strlen(s) && b.compare(i, std::strlen(s), s) == 0; };
  if (at(0, "RIFF") && at(8, "WAVE")) return "WAV";
  if (at(0, "OggS")) return "OGG";
  if (at(0, "fLaC")) return "FLAC";
  if (at(0, "MThd")) return "MIDI";
  if (at(0, "ID3")) return "MP3";
  // an MP3 frame without a tag: 11 sync bits
  if (b.size() >= 2 && uint8_t(b[0]) == 0xff && (uint8_t(b[1]) & 0xe0) == 0xe0) return "MP3";
  return "";
}

const char* soundExtensions() { return "wav,ogg,mp3,flac,mid,midi"; }

bool decodeSound(const std::string& bytes, Pcm& out, std::string& error)
{
  out.s.clear();
  const std::string f = soundFormat(bytes);
  bool ok = false;
  if (f == "WAV") ok = decodeWav(bytes, out, error);
  else if (f == "OGG") ok = decodeOgg(bytes, out, error);
  else if (f == "MP3") ok = decodeMp3(bytes, out, error);
  else if (f == "FLAC") ok = decodeFlac(bytes, out, error);
  else if (f == "MIDI") ok = decodeMidi(bytes, soundFontPath(), out, error);
  else error = "not a WAV, OGG, MP3, FLAC or MIDI file";
  if (ok && out.s.empty()) {
    error = "the sound is empty";
    ok = false;
  }
  return ok;
}

const SoundInfo* findSound(const Audio& a, const std::string& key)
{
  for (const SoundInfo& s : a.sounds)
    if (s.key == key) return &s;
  return nullptr;
}

double clipEndFrame(const AudioClip& c, double fps) { return c.start + c.length * fps; }

bool trackHeard(const Audio& a, int track)
{
  if (track < 0 || track >= int(a.tracks.size())) return false;
  if (a.tracks[size_t(track)].mute) return false;
  bool solo = false;
  for (const AudioTrack& t : a.tracks) solo = solo || t.solo;
  return !solo || a.tracks[size_t(track)].solo;
}

void mixAudio(const Audio& a, const PcmLookup& pcm, double fps, int64_t start, int count, float* out)
{
  if (count <= 0 || fps <= 0) return;
  for (const AudioClip& c : a.clips) {
    if (!trackHeard(a, c.track) || c.volume <= 0 || c.length <= 0) continue;
    const int64_t at = std::llround(frameTime(c.start, fps) * kAudioRate);   // where the clip starts
    const int64_t len = std::llround(c.length * kAudioRate);
    const int64_t from = std::max(start, at), to = std::min(start + count, at + len);
    if (from >= to) continue;
    const std::shared_ptr<const Pcm> p = pcm ? pcm(c.sound) : nullptr;
    if (!p) continue;
    const int64_t off = std::llround(c.offset * kAudioRate);
    const double gain = c.volume * a.tracks[size_t(c.track)].volume;
    const double fin = c.fadeIn * kAudioRate, fout = c.fadeOut * kAudioRate;
    for (int64_t i = from; i < to; ++i) {
      const int64_t src = off + (i - at);
      if (src < 0 || src >= p->frames()) continue;
      double g = gain;
      if (fin > 0 && i - at < fin) g *= double(i - at) / fin;
      if (fout > 0 && at + len - i < fout) g *= double(at + len - i) / fout;
      out[(i - start) * 2] += float(p->s[size_t(src * 2)] * g);
      out[(i - start) * 2 + 1] += float(p->s[size_t(src * 2 + 1)] * g);
    }
  }
}

std::vector<float> mixRange(const Audio& a, const PcmLookup& pcm, double fps, double seconds)
{
  const int64_t n = std::max<int64_t>(0, std::llround(seconds * kAudioRate));
  std::vector<float> out(size_t(n) * 2, 0.0f);
  const int block = 1 << 16;
  for (int64_t i = 0; i < n; i += block) mixAudio(a, pcm, fps, i, int(std::min<int64_t>(block, n - i)), &out[size_t(i) * 2]);
  return out;
}

std::string encodeWav(const std::vector<float>& stereo, int rate)
{
  const uint32_t data = uint32_t(stereo.size() * 2);
  std::string w;
  auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) w.push_back(char((v >> (8 * i)) & 255)); };
  auto u16 = [&](uint32_t v) { for (int i = 0; i < 2; ++i) w.push_back(char((v >> (8 * i)) & 255)); };
  w += "RIFF";
  u32(36 + data);
  w += "WAVEfmt ";
  u32(16);
  u16(1);   // PCM
  u16(2);
  u32(uint32_t(rate));
  u32(uint32_t(rate) * 4);
  u16(4);
  u16(16);
  w += "data";
  u32(data);
  w.reserve(w.size() + data);
  for (float v : stereo) {
    const int s = int(std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767));
    u16(uint32_t(s) & 0xffff);
  }
  return w;
}

void soundPeaks(const Pcm& p, double t0, double t1, int n, std::vector<float>& lo, std::vector<float>& hi)
{
  lo.assign(size_t(std::max(0, n)), 0.0f);
  hi.assign(size_t(std::max(0, n)), 0.0f);
  if (n <= 0 || t1 <= t0) return;
  const int64_t frames = p.frames();
  for (int c = 0; c < n; ++c) {
    int64_t a = int64_t((t0 + (t1 - t0) * c / n) * kAudioRate);
    int64_t b = int64_t((t0 + (t1 - t0) * (c + 1) / n) * kAudioRate);
    a = std::max<int64_t>(0, a);
    b = std::min(frames, std::max(a + 1, b));
    // long columns: a few hundred samples are enough to show the shape
    const int64_t step = std::max<int64_t>(1, (b - a) / 256);
    float l = 0, h = 0;
    for (int64_t i = a; i < b; i += step) {
      const float v = (p.s[size_t(i * 2)] + p.s[size_t(i * 2 + 1)]) * 0.5f;
      l = std::min(l, v);
      h = std::max(h, v);
    }
    lo[size_t(c)] = l;
    hi[size_t(c)] = h;
  }
}

} // namespace model3d
