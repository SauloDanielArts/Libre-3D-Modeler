// Aseprite
// Copyright (C) 2016  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "gfx/point.h"

namespace app {
namespace tools {

// Simple container of mouse events information.
class Pointer {
public:
  enum Button { None, Left, Middle, Right };

  Pointer()
    : m_point{0, 0}, m_button{None}, m_pressure{0} { }

  Pointer(const gfx::Point& point, Button button, float pressure, bool pen = false)
    : m_point{point}, m_button{button}, m_pressure{pressure}, m_pen{pen} { }

  const gfx::Point& point() const { return m_point; }
  Button button() const { return m_button; }
  float pressure() const { return m_pressure; }
  // From a stylus: its right button is the side button
  bool pen() const { return m_pen; }

private:
  gfx::Point m_point;
  Button m_button;
  float m_pressure;
  bool m_pen = false;
};

} // namespace tools
} // namespace app
