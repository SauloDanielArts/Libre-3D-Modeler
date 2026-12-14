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

  // Changes the texture sprite of a material, kept inside the model's file
  // (undoable). Empty bytes remove it.
  class SetMaterialSprite : public Cmd
                          , public WithSprite {
  public:
    SetMaterialSprite(doc::Sprite* sprite, const std::string& key, const std::string& bytes);

  protected:
    void onExecute() override;
    void onUndo() override;
    size_t onMemSize() const override {
      return sizeof(*this) + m_key.size() + m_old.size() + m_new.size();
    }

  private:
    std::string m_key;
    std::string m_old;
    std::string m_new;
  };

} // namespace cmd
} // namespace app
