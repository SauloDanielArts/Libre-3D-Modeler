// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifndef APP_UI_MODEL3D_OUTLINER_VIEW_H_INCLUDED
#define APP_UI_MODEL3D_OUTLINER_VIEW_H_INCLUDED
#pragma once

#include "app/ui/tabs.h"
#include "app/ui/workspace_view.h"
#include "model3d/outliner.h"
#include "ui/box.h"

#include <memory>
#include <string>

namespace ui {
  class CheckBox;
  class ComboBox;
  class Entry;
}

namespace app {
  class Model3dView;
  class Model3dOutlinerTree;

  // The Outliner of a 3D view: the tree of its scene or of its data-blocks,
  // in a panel at the right of the 3D view. It selects, renames, hides and
  // deletes the objects of the same model.
  class Model3dOutlinerView : public ui::Box
                            , public TabView
                            , public WorkspaceView {
  public:
    explicit Model3dOutlinerView(Model3dView* owner);
    ~Model3dOutlinerView();

    void ownerClosed();
    // the panels follow the focus: another 3D view takes this panel over
    void rebind(Model3dView* owner);
    Model3dView* owner() const { return m_owner; }
    model3d::Outliner* outliner() { return m_ol.get(); }
    // after a change of the model or of the selection
    void refresh();

    // TabView
    std::string getTabText() override;
    TabIcon getTabIcon() override;

    // WorkspaceView
    ui::Widget* getContentWidget() override { return this; }
    void onWorkspaceViewSelected() override;
    bool onCloseView(Workspace* workspace, bool quitting) override;
    void onTabPopup(Workspace* workspace) override;
    DocumentView* boundDocumentView() override;

  private:
    void close();

    Model3dView* m_owner;
    std::unique_ptr<model3d::Outliner> m_ol;
    ui::ComboBox* m_mode;
    ui::Entry* m_search;
    ui::CheckBox* m_sync;
    Model3dOutlinerTree* m_tree;
    bool m_closing = false;
  };

} // namespace app

#endif
