// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/cmd/set_model3d.h"

#include "doc/sprite.h"

namespace app {
namespace cmd {

SetModel3d::SetModel3d(doc::Sprite* sprite, const std::string& text)
  : WithSprite(sprite)
  , m_oldText(sprite->model3d())
  , m_newText(text)
{
}

void SetModel3d::onExecute()
{
  sprite()->setModel3d(m_newText);
  sprite()->incrementVersion();
}

void SetModel3d::onUndo()
{
  sprite()->setModel3d(m_oldText);
  sprite()->incrementVersion();
}

} // namespace cmd
} // namespace app
