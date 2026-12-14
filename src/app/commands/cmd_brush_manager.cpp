// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/commands/command.h"
#include "app/commands/params.h"
#include "app/ui/brush_manager_view.h"

#include <algorithm>
#include <cstdlib>

namespace app {

class BrushManagerCommand : public Command {
public:
  BrushManagerCommand() : Command("BrushManager", "Brush Manager", CmdUIOnlyFlag) { }

protected:
  void onLoadParams(const Params& params) override
  {
    m_brush = params.get("brush");
    m_size = params.get("size");
    m_round = params.get("round");
    m_close = params.get("close");
  }

  std::vector<CommandParamInfo> onDescribeParams() const override
  {
    return {
      {"brush", "Number of the brush to use (0 = the normal brush).", false, ""},
      {"size", "Tip size, 1 to 64.", false, ""},
      {"round", "1 for a round tip, 0 for square.", false, ""},
      {"close", "1 closes the Brush Manager tab.", false, ""},
    };
  }

  void onExecute(Context* context) override
  {
    if (m_close == "1") {
      BrushManagerView::closeView();
      return;
    }
    BrushManagerView::show();
    BrushManager& bm = BrushManager::instance();
    if (!m_size.empty()) bm.size = std::clamp(std::atoi(m_size.c_str()), 1, 64);
    if (!m_round.empty()) bm.round = m_round == "1";
    if (!m_brush.empty()) {
      const int n = std::atoi(m_brush.c_str());
      bm.active = -1;
      for (int i = 0; i < int(bm.entries.size()); ++i)
        if (bm.entries[i].number == n) bm.active = i;
    }
    if (!m_brush.empty() || !m_size.empty() || !m_round.empty()) {
      bm.apply();
      if (BrushManagerView* v = BrushManagerView::current()) v->refresh();
    }
  }

private:
  std::string m_brush, m_size, m_round, m_close;
};

Command* CommandFactory::createBrushManagerCommand()
{
  return new BrushManagerCommand;
}

} // namespace app
