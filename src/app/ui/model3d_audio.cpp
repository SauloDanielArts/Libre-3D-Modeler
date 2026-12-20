// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_audio.h"

#include <atomic>
#include <cstring>
#include <map>
#include <mutex>

#if !defined(USE_SDL3_BACKEND) && __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#define M3D_SDL_AUDIO 1
#elif !defined(USE_SDL3_BACKEND) && __has_include(<SDL.h>)
#include <SDL.h>
#define M3D_SDL_AUDIO 1
#endif

namespace app {

struct Model3dAudio::State {
  std::mutex mutex;
  model3d::Audio audio;
  std::map<std::string, std::shared_ptr<const model3d::Pcm>> pcm;
  double fps = 12;
  int64_t end = -1;                    // the sample where it stops (-1: never)
  std::atomic<int64_t> pos{0};         // the next sample of the timeline
  std::atomic<bool> on{false};
#ifdef M3D_SDL_AUDIO
  SDL_AudioDeviceID dev = 0;
#endif
};

#ifdef M3D_SDL_AUDIO
namespace {

void SDLCALL fill(void* user, Uint8* stream, int len)
{
  auto* s = static_cast<Model3dAudio::State*>(user);
  float* out = reinterpret_cast<float*>(stream);
  const int n = len / int(sizeof(float) * 2);
  std::memset(stream, 0, size_t(len));
  std::lock_guard<std::mutex> lock(s->mutex);
  const int64_t at = s->pos.load();
  int count = n;
  if (s->end >= 0) count = int(std::max<int64_t>(0, std::min<int64_t>(n, s->end - at)));
  if (count > 0) {
    const auto lookup = [s](const std::string& key) -> std::shared_ptr<const model3d::Pcm> {
      auto it = s->pcm.find(key);
      return it != s->pcm.end() ? it->second : nullptr;
    };
    model3d::mixAudio(s->audio, lookup, s->fps, at, count, out);
    for (int i = 0; i < count * 2; ++i) out[i] = std::max(-1.0f, std::min(1.0f, out[i]));
  }
  s->pos.store(at + n);
  if (s->end >= 0 && at + n >= s->end) s->on.store(false);
}

} // namespace
#endif

Model3dAudio::Model3dAudio() : m_s(std::make_shared<State>()) {}

Model3dAudio::~Model3dAudio() { stop(); }

bool Model3dAudio::play(const model3d::Audio& audio, const model3d::PcmLookup& pcm, double fps, double from,
                        double seconds)
{
#ifdef M3D_SDL_AUDIO
  if (!m_s->dev) {
    if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return false;
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = model3d::kAudioRate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = fill;
    want.userdata = m_s.get();
    m_s->dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!m_s->dev) return false;
  }
  {
    // the decoded sounds are taken here, on the program's thread
    std::map<std::string, std::shared_ptr<const model3d::Pcm>> sounds;
    for (const model3d::AudioClip& c : audio.clips)
      if (!sounds.count(c.sound)) sounds[c.sound] = pcm ? pcm(c.sound) : nullptr;
    std::lock_guard<std::mutex> lock(m_s->mutex);
    m_s->audio = audio;
    m_s->pcm = std::move(sounds);
    m_s->fps = fps > 0 ? fps : 12;
    const int64_t start = std::max<int64_t>(0, int64_t(from * model3d::kAudioRate));
    m_s->pos.store(start);
    m_s->end = seconds > 0 ? start + int64_t(seconds * model3d::kAudioRate) : -1;
    m_s->on.store(true);
  }
  SDL_PauseAudioDevice(m_s->dev, 0);
  return true;
#else
  (void)audio;
  (void)pcm;
  (void)fps;
  (void)from;
  (void)seconds;
  return false;
#endif
}

void Model3dAudio::stop()
{
#ifdef M3D_SDL_AUDIO
  if (m_s->dev) {
    SDL_CloseAudioDevice(m_s->dev);   // waits for the callback to end
    m_s->dev = 0;
  }
#endif
  m_s->on.store(false);
}

bool Model3dAudio::playing() const { return m_s->on.load(); }

double Model3dAudio::position() const { return double(m_s->pos.load()) / model3d::kAudioRate; }

} // namespace app
