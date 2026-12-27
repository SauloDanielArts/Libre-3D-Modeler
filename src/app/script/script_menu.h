// LibreSprite
// Copyright (C) 2021  LibreSprite contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "ui/menu.h"

#include <string>

namespace app {

// The folder of the user's scripts (made if missing). On Android it is a folder that the device shows over USB.
std::string user_scripts_dir();

class ScriptMenu {
public:
  bool rebuildScriptsList(ui::Menu* menu);
};

}
