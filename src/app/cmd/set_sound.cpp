// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/cmd/set_sound.h"

#include "doc/sprite.h"

namespace app {
namespace cmd {

SetSound::SetSound(doc::Sprite* sprite, const std::string& key, const std::string& bytes)
  : WithSprite(sprite)
  , m_key(key)
  , m_new(bytes)
{
  auto it = sprite->sounds().find(key);
  if (it != sprite->sounds().end()) m_old = it->second;
}

void SetSound::onExecute()
{
  sprite()->setSound(m_key, m_new);
  sprite()->incrementVersion();
}

void SetSound::onUndo()
{
  sprite()->setSound(m_key, m_old);
  sprite()->incrementVersion();
}

} // namespace cmd
} // namespace app
