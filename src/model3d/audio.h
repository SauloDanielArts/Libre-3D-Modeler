// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "model3d/mesh.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace model3d {

// all the sounds are decoded and mixed at this rate, in stereo
constexpr int kAudioRate = 44100;

// a decoded sound: stereo samples (left, right, left...) at kAudioRate
struct Pcm {
  std::vector<float> s;
  int64_t frames() const { return int64_t(s.size() / 2); }
  double seconds() const { return double(frames()) / kAudioRate; }
};

// the SoundFont (.sf2) that plays MIDI files
void setSoundFontPath(const std::string& path);
std::string soundFontPath();

// "WAV", "OGG", "MP3", "FLAC", "MIDI", or "" when the bytes are not a known sound
std::string soundFormat(const std::string& bytes);
// the file extensions of the sounds the program reads
const char* soundExtensions();
// decodes WAV, OGG Vorbis, MP3, FLAC and MIDI (with the SoundFont)
bool decodeSound(const std::string& bytes, Pcm& out, std::string& error);

// the decoded sound of a key (null when it is missing)
using PcmLookup = std::function<std::shared_ptr<const Pcm>(const std::string& key)>;

// the time of frame f (1-based) in seconds
inline double frameTime(int f, double fps) { return (f - 1) / fps; }
const SoundInfo* findSound(const Audio& a, const std::string& key);
// the frame after the last frame a clip is heard in
double clipEndFrame(const AudioClip& c, double fps);
// true when the track is heard (not muted; when tracks are soloed, a soloed one)
bool trackHeard(const Audio& a, int track);

// adds the mix of samples [start, start + count) of the timeline to out (2 * count values)
void mixAudio(const Audio& a, const PcmLookup& pcm, double fps, int64_t start, int count, float* out);
// the mix of the first seconds of the timeline
std::vector<float> mixRange(const Audio& a, const PcmLookup& pcm, double fps, double seconds);
// a 16-bit stereo WAV file of the samples
std::string encodeWav(const std::vector<float>& stereo, int rate = kAudioRate);
// the lowest and highest sample (left and right mixed) of n columns from t0 to t1 seconds
void soundPeaks(const Pcm& p, double t0, double t1, int n, std::vector<float>& lo, std::vector<float>& hi);

} // namespace model3d
