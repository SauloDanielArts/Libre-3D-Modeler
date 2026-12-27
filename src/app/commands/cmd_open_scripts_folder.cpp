// LibreSprite
// Copyright (C) 2021  LibreSprite contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#include "app/app_menus.h"
#include "app/commands/command.h"
#include "app/commands/params.h"
#include "app/console.h"
#include "app/resource_finder.h"
#include "app/script/app_scripting.h"
#include "app/script/script_menu.h"
#include "ui/alert.h"
#include "base/path.h"
#include "script/engine_delegate.h"
#include "ui/manager.h"
#include "app/launcher.h"
#include <cstdio>

namespace app {

class OpenScriptsFolder : public Command {
public:
  OpenScriptsFolder();
  Command* clone() const override { return new OpenScriptsFolder(*this); }

protected:
  void onExecute(Context* context) override;
};

OpenScriptsFolder::OpenScriptsFolder()
  : Command("OpenScriptsFolder",
            "Open Scripts Folder",
            CmdRecordableFlag)
{
}

void OpenScriptsFolder::onExecute(Context* context)
{
  const std::string scriptsDir = user_scripts_dir();
#if defined(ANDROID)
  // Android cannot open a folder in another app: tell where it is
  ui::Alert::show("Scripts Folder<<Put .js files in this folder (with a USB cable or a file manager),<<or use Scripts > Import Script:<<%s||&OK",
                  scriptsDir.c_str());
#else
  launcher::open_folder(scriptsDir);
#endif
}

Command* CommandFactory::createOpenScriptsFolderCommand()
{
  return new OpenScriptsFolder;
}

} // namespace app
