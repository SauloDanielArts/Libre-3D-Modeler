// Aseprite
// Copyright (C) 2001-2016  David Capello
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/app.h"
#include "app/commands/command.h"
#include "app/commands/commands.h"
#include "app/context_access.h"
#include "app/document_access.h"
#include "app/modules/editors.h"
#include "app/ui/document_view.h"
#include "app/ui/model3d_view.h"
#include "app/ui/status_bar.h"
#include "app/ui/workspace.h"
#include "app/ui_context.h"
#include "doc/sprite.h"
#include "ui/ui.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace app {

using namespace ui;

class CloseFileCommand : public Command {
public:
  CloseFileCommand()
    : Command("CloseFile",
              "Close File",
              CmdUIOnlyFlag) {
  }

  Command* clone() const override { return new CloseFileCommand(*this); }

protected:

  bool onEnabled(Context* context) override {
    Workspace* workspace = App::instance()->workspace();
    WorkspaceView* view = workspace->activeView();
    return (view != nullptr);
  }

  void onExecute(Context* context) override {
    Workspace* workspace = App::instance()->workspace();
    WorkspaceView* view = workspace->activeView();
    if (view)
      workspace->closeView(view, false);
  }
};

class CloseAllFilesCommand : public Command {
public:
  CloseAllFilesCommand()
    : Command("CloseAllFiles",
              "Close All Files",
              CmdRecordableFlag) {
    m_quitting = false;
  }

  Command* clone() const override { return new CloseAllFilesCommand(*this); }

protected:

  void onLoadParams(const Params& params) override {
    m_quitting = params.get_as<bool>("quitting");
  }

  std::vector<CommandParamInfo> onDescribeParams() const override {
    return {
      {"quitting", "true when the app is quitting (true or false).", false, "false"},
    };
  }

  void onExecute(Context* context) override {
    Workspace* workspace = App::instance()->workspace();

    // Document tabs and 3D views: a new 3D model has no 2D tab, so its document
    // is only closed with its 3D view (otherwise Exit cannot quit).
    std::vector<WorkspaceView*> views;
    for (auto view : *workspace)
      if (dynamic_cast<DocumentView*>(view) || dynamic_cast<Model3dView*>(view))
        views.push_back(view);

    for (auto view : views) {
      // closing a 3D view destroys its document and can close its texture tabs
      if (std::find(workspace->begin(), workspace->end(), view) == workspace->end())
        continue;
      if (!workspace->closeView(view, m_quitting))
        break;
    }
  }

private:
  bool m_quitting;
};

Command* CommandFactory::createCloseFileCommand()
{
  return new CloseFileCommand;
}

Command* CommandFactory::createCloseAllFilesCommand()
{
  return new CloseAllFilesCommand;
}

} // namespace app
