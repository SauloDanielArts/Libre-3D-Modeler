// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "app/cmd/with_sprite.h"
#include "app/cmd.h"

#include <string>

namespace app {
namespace cmd {

  // Changes the 3D model of a sprite (undoable).
  class SetModel3d : public Cmd
                   , public WithSprite {
  public:
    SetModel3d(doc::Sprite* sprite, const std::string& text);

  protected:
    void onExecute() override;
    void onUndo() override;
    size_t onMemSize() const override {
      return sizeof(*this) + m_oldText.size() + m_newText.size();
    }

  private:
    std::string m_oldText;
    std::string m_newText;
  };

} // namespace cmd
} // namespace app
