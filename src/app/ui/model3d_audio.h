// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "model3d/audio.h"

#include <memory>

namespace app {

// Plays the mix of the audio timeline on the sound card (SDL). The mix is made
// on the audio thread from a copy of the tracks and of the decoded sounds.
class Model3dAudio {
public:
  Model3dAudio();
  ~Model3dAudio();
  // plays from second `from`; with seconds > 0, only that long (a short part when scrubbing)
  bool play(const model3d::Audio& audio, const model3d::PcmLookup& pcm, double fps, double from, double seconds = 0);
  void stop();
  bool playing() const;
  double position() const;   // seconds of the timeline played

  struct State;   // shared with the audio thread

private:
  std::shared_ptr<State> m_s;
};

} // namespace app
