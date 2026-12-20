// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
//
// The sound decoders: dr_wav, dr_mp3, dr_flac (public domain or MIT-0),
// stb_vorbis (public domain or MIT) and TinySoundFont (MIT), in third_party/audio.

#include "model3d/audio.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#define DR_WAV_IMPLEMENTATION
#include "audio/dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "audio/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "audio/dr_flac.h"
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#include "audio/stb_vorbis.c"
#define TSF_IMPLEMENTATION
#include "audio/tsf.h"
#define TML_IMPLEMENTATION
#include "audio/tml.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// stb_vorbis defines these short names
#undef L
#undef C
#undef R

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

// sounds longer than this are refused: they would take too much memory
constexpr double kMaxSeconds = 20 * 60;

// to stereo at kAudioRate (linear steps between the samples)
bool toPcm(const float* src, uint64_t frames, int channels, int rate, Pcm& out, std::string& error)
{
  if (!src || channels < 1 || rate < 1) {
    error = "the sound could not be decoded";
    return false;
  }
  if (double(frames) / rate > kMaxSeconds) {
    error = "the sound is longer than 20 minutes";
    return false;
  }
  auto at = [&](uint64_t i, int c) { return src[i * uint64_t(channels) + uint64_t(std::min(c, channels - 1))]; };
  if (rate == kAudioRate) {
    out.s.resize(size_t(frames) * 2);
    for (uint64_t i = 0; i < frames; ++i) {
      out.s[size_t(i * 2)] = at(i, 0);
      out.s[size_t(i * 2 + 1)] = at(i, 1);
    }
    return true;
  }
  const uint64_t n = uint64_t(double(frames) * kAudioRate / rate);
  out.s.resize(size_t(n) * 2);
  for (uint64_t i = 0; i < n; ++i) {
    const double p = double(i) * rate / kAudioRate;
    const uint64_t a = std::min<uint64_t>(frames - 1, uint64_t(p));
    const uint64_t b = std::min<uint64_t>(frames - 1, a + 1);
    const float t = float(p - double(a));
    for (int c = 0; c < 2; ++c) out.s[size_t(i * 2 + uint64_t(c))] = at(a, c) + (at(b, c) - at(a, c)) * t;
  }
  return true;
}

} // namespace

bool decodeWav(const std::string& bytes, Pcm& out, std::string& error)
{
  unsigned int ch = 0, rate = 0;
  drwav_uint64 frames = 0;
  float* p = drwav_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &ch, &rate, &frames, nullptr);
  if (!p) {
    error = "the WAV file could not be read (unknown encoding?)";
    return false;
  }
  const bool ok = toPcm(p, frames, int(ch), int(rate), out, error);
  drwav_free(p, nullptr);
  return ok;
}

bool decodeMp3(const std::string& bytes, Pcm& out, std::string& error)
{
  drmp3_config cfg{};
  drmp3_uint64 frames = 0;
  float* p = drmp3_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &cfg, &frames, nullptr);
  if (!p) {
    error = "the MP3 file could not be read";
    return false;
  }
  const bool ok = toPcm(p, frames, int(cfg.channels), int(cfg.sampleRate), out, error);
  drmp3_free(p, nullptr);
  return ok;
}

bool decodeFlac(const std::string& bytes, Pcm& out, std::string& error)
{
  unsigned int ch = 0, rate = 0;
  drflac_uint64 frames = 0;
  float* p = drflac_open_memory_and_read_pcm_frames_f32(bytes.data(), bytes.size(), &ch, &rate, &frames, nullptr);
  if (!p) {
    error = "the FLAC file could not be read";
    return false;
  }
  const bool ok = toPcm(p, frames, int(ch), int(rate), out, error);
  drflac_free(p, nullptr);
  return ok;
}

bool decodeOgg(const std::string& bytes, Pcm& out, std::string& error)
{
  int ch = 0, rate = 0;
  short* p = nullptr;
  const int frames = stb_vorbis_decode_memory(reinterpret_cast<const unsigned char*>(bytes.data()), int(bytes.size()),
                                              &ch, &rate, &p);
  if (frames <= 0 || !p) {
    if (p) free(p);
    error = "the OGG file could not be read (only Ogg Vorbis is read)";
    return false;
  }
  std::vector<float> f(size_t(frames) * size_t(std::max(1, ch)));
  for (size_t i = 0; i < f.size(); ++i) f[i] = p[i] / 32768.0f;
  free(p);
  return toPcm(f.data(), uint64_t(frames), ch, rate, out, error);
}

bool decodeMidi(const std::string& bytes, const std::string& font, Pcm& out, std::string& error)
{
  if (font.empty()) {
    error = "MIDI needs a SoundFont (data/soundfonts/TimGM6mb.sf2)";
    return false;
  }
  tsf* sf = tsf_load_filename(font.c_str());
  if (!sf) {
    error = "the SoundFont " + font + " could not be read";
    return false;
  }
  tml_message* midi = tml_load_memory(bytes.data(), int(bytes.size()));
  if (!midi) {
    tsf_close(sf);
    error = "the MIDI file could not be read";
    return false;
  }
  tsf_set_output(sf, TSF_STEREO_INTERLEAVED, kAudioRate, 0);
  tsf_channel_set_bank_preset(sf, 9, 128, 0);   // channel 10: drums
  const int block = 64;
  const double blockMs = 1000.0 * block / kAudioRate;
  double ms = 0;
  float buf[block * 2];
  const tml_message* m = midi;
  bool ok = true;
  // the notes, then up to 3 seconds while the last ones fade
  double tail = 0;
  while (m || (tail < 3000 && tsf_active_voice_count(sf) > 0)) {
    for (ms += blockMs; m && m->time <= ms; m = m->next) {
      switch (m->type) {
        case TML_PROGRAM_CHANGE: tsf_channel_set_presetnumber(sf, m->channel, m->program, m->channel == 9); break;
        case TML_NOTE_ON: tsf_channel_note_on(sf, m->channel, m->key, m->velocity / 127.0f); break;
        case TML_NOTE_OFF: tsf_channel_note_off(sf, m->channel, m->key); break;
        case TML_PITCH_BEND: tsf_channel_set_pitchwheel(sf, m->channel, m->pitch_bend); break;
        case TML_CONTROL_CHANGE: tsf_channel_midi_control(sf, m->channel, m->control, m->control_value); break;
        default: break;
      }
    }
    if (!m) tail += blockMs;
    tsf_render_float(sf, buf, block, 0);
    out.s.insert(out.s.end(), buf, buf + block * 2);
    if (out.seconds() > kMaxSeconds) {
      error = "the MIDI file is longer than 20 minutes";
      ok = false;
      break;
    }
  }
  tml_free(midi);
  tsf_close(sf);
  return ok;
}

} // namespace model3d
