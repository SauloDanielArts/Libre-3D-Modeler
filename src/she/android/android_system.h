// SHE library
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#pragma once

#include <string>
#include <vector>

// The Android side of the program: the Java activity (android/ folder) calls in and is called.
namespace she {
namespace android {

  // A finger or stylus event from the Java view, in screen pixels
  struct Touch {
    int type;        // 0 down, 1 move, 2 up, 3 cancel
    int id;
    int pen;     // 0 finger, 1 stylus, 2 eraser end, 3 stylus with its side button
    float x, y, pressure;
  };

  // The touches received since the last call
  std::vector<Touch> takeTouches();

  // Screen pixels for each density-independent pixel (1 on a 160 dpi screen)
  double density();

  // Shows the system file picker. Returns a local path for the file, or "" if cancelled.
  // A saved local file is written back to the picked document after each change.
  std::string pickFile(bool save, const std::string& title, const std::string& name,
                       const std::vector<std::string>& extensions);

} // namespace android
} // namespace she
