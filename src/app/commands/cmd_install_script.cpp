// LibreSprite
// Copyright (C) 2025 LibreSprite Contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "base/path.h"
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/app.h"
#include "app/commands/command.h"
#include "app/commands/commands.h"
#include "app/context.h"
#include "app/document.h"
#include "app/file_selector.h"
#include "app/resource_finder.h"
#include "app/script/script_menu.h"
#include "base/log.h"
#include "app/ui/main_window.h"
#include "ui/alert.h"
#include "base/path.h"
#include "base/fs.h"

#include <iostream>

namespace app {

class InstallScriptCommand : public Command {
public:
  InstallScriptCommand();
  Command* clone() const override { return new InstallScriptCommand(*this); }

protected:
  bool onEnabled(Context* context) override {
#if defined(__EMSCRIPTEN__)
    return false;
#endif
    return true;
  }

  void onLoadParams(const Params& params) override;
  std::vector<CommandParamInfo> onDescribeParams() const override;
  void onExecute(Context* context) override;

private:
  std::string m_filename;
};

InstallScriptCommand::InstallScriptCommand()
  : Command("InstallScript",
            "Import Script",
            CmdRecordableFlag)
{
}

void InstallScriptCommand::onLoadParams(const Params& params)
{
  m_filename = params.get("filename");
}

std::vector<CommandParamInfo> InstallScriptCommand::onDescribeParams() const
{
  return {
    {"filename", "Script file to copy to the scripts folder (empty: the user picks it).", false, ""},
  };
}

void InstallScriptCommand::onExecute(Context* ctx)
{
  // without a file name (the Scripts menu): the user picks the script
  std::string src = m_filename;
  if (src.empty()) {
    if (!ctx->isUIAvailable())
      return;
    src = show_file_selector("Import Script", "", "js", FileSelectorType::Open);
    if (src.empty())
      return;
  }
  std::cout << "Installing " << src << std::endl;

  const std::string dest = base::join_path(user_scripts_dir(), base::get_file_name(src));
  if (base::fix_path_separators(dest) == base::fix_path_separators(src))
    return;
  if (base::is_file(dest) && ctx->isUIAvailable() &&
      ui::Alert::show("Import Script<<A script with this name is already in the scripts folder:<<%s<<Replace it?||&Replace||&Cancel",
                      base::get_file_name(dest).c_str()) != 1)
    return;

  try {
    base::copy_file(src, dest);
  } catch (const std::exception& e) {
    LOG("Could not copy the script: %s", e.what());
    if (ctx->isUIAvailable())
      ui::Alert::show("Import Script<<Could not copy the script to:<<%s||&OK", dest.c_str());
    return;
  }
  ctx->executeCommand(CommandId::RescanScripts);
}

Command* CommandFactory::createInstallScriptCommand()
{
  return new InstallScriptCommand;
}

} // namespace app
