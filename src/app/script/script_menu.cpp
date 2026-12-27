// LibreSprite
// Copyright (C) 2021-2026 LibreSprite contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "script_menu.h"
#include "app/app.h"
#include "app/app_menus.h"
#include "app/commands/command.h"
#include "app/commands/commands.h"
#include "app/commands/params.h"
#include "app/file_system.h"
#include "app/script/app_scripting.h"
#include "app/ui/app_menuitem.h"
#include "app/resource_finder.h"
#include "base/bind.h"
#include "base/log.h"
#include "base/path.h"
#include "base/fs.h"
#include "base/string.h"

#include <cstdlib>

namespace app {
using namespace ui;

void scanFolder(const std::string& scriptsDir, Command* cmd_run_script, Menu* parent) {
  auto fs = FileSystemModule::instance();
  auto item = fs->getFileItemFromPath(base::fix_path_separators(scriptsDir));
  if (!item)
    return;
  Params params;
  FileItemList list = item->children();
  for (auto child : list) {
    bool isFolder = child->isFolder();
    std::string fullPath = child->fileName();
    if (!isFolder && !app::AppScripting::scanScript(fullPath)) {
        continue;
    }
    auto cmd = isFolder ? nullptr : cmd_run_script;
    params.set("filename", fullPath.c_str());
    auto menuitem = new AppMenuItem(child->displayName().c_str(), cmd, params);
    parent->addChild(menuitem);
    if (isFolder) {
      auto menu = new Menu();
      scanFolder(fullPath, cmd_run_script, menu);
      menuitem->setSubmenu(menu);
    }
  }
}

std::string user_scripts_dir()
{
  std::string dir;
#ifdef ANDROID
  if (const char* storage = std::getenv("L3D_STORAGE_DIR"); storage && *storage)
    dir = base::join_path(storage, "scripts");
#endif
  if (dir.empty()) {
    ResourceFinder rf;
    rf.includeUserDir("scripts");
    dir = rf.getFirstOrCreateDefault();
  }
  try {
    if (!base::is_directory(dir))
      base::make_directory(dir);
  } catch(...){
    LOG("Could not create scripts directory: %s", dir.c_str());
  }
  return dir;
}

bool ScriptMenu::rebuildScriptsList(Menu* menu)
{
  // Update the recent file list menu item
  if (!menu)
    return false;

  app::AppScripting::clearEventHooks();

  const WidgetsList& children = menu->children();
  while (children.size() && children.back()->type() != kSeparatorWidget) {
    menu->removeChild(children.back());
  }

  Command* cmd_run_script = CommandsModule::instance()->getCommandByName(CommandId::RunScript);
  FileSystemModule* fs = FileSystemModule::instance();

  const std::string userDir = user_scripts_dir();

  LockFS lock(fs);
  fs->refresh();

  if (base::is_directory(userDir))
    scanFolder(userDir, cmd_run_script, menu);

  ResourceFinder rf;
  rf.includeUserDir("scripts");
  rf.includeDataDir("scripts");
  while (rf.next()) {
    std::string scriptsDir = rf.filename();
    if (!base::is_directory(scriptsDir) || base::fix_path_separators(scriptsDir) == base::fix_path_separators(userDir))
      continue;
    scanFolder(scriptsDir, cmd_run_script, menu);
  }

  return true;
}

}
