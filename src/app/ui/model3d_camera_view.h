// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifndef APP_UI_MODEL3D_CAMERA_VIEW_H_INCLUDED
#define APP_UI_MODEL3D_CAMERA_VIEW_H_INCLUDED
#pragma once

#include "app/ui/tabs.h"
#include "app/ui/workspace_view.h"
#include "gfx/rect.h"
#include "ui/widget.h"

#include <cstdint>
#include <string>
#include <vector>

namespace she {
  class Surface;
}

namespace app {
  class Model3dView;

  // Camera Preview: what the active camera of a 3D view sees, live, in a
  // panel at the right of the 3D view: buttons to capture the current frame or
  // render the animation, the size of the render (screen sizes on the market)
  // and the list of the scene's cameras (a click picks the one that renders).
  class Model3dCameraView : public ui::Widget
                      , public TabView
                      , public WorkspaceView {
  public:
    explicit Model3dCameraView(Model3dView* owner);
    ~Model3dCameraView();

    // closes it when the 3D view goes away
    void ownerClosed();
    // the panels follow the focus: another 3D view takes this panel over
    void rebind(Model3dView* owner);
    Model3dView* owner() const { return m_owner; }

    // TabView
    std::string getTabText() override;
    TabIcon getTabIcon() override;

    // WorkspaceView
    ui::Widget* getContentWidget() override { return this; }
    void onWorkspaceViewSelected() override;
    bool onCloseView(Workspace* workspace, bool quitting) override;
    void onTabPopup(Workspace* workspace) override;
    DocumentView* boundDocumentView() override;

  protected:
    bool onProcessMessage(ui::Message* msg) override;
    void onPaint(ui::PaintEvent& ev) override;

  private:
    void close();
    struct Button {
      std::string id, text;
      gfx::Rect rc;              // in the panel (local coordinates)
      bool label = false;        // text only
      bool on = false;           // the camera that renders
    };
    std::vector<Button> buttons() const;
    int rowHeight() const;
    gfx::Rect previewArea() const;
    void press(const Button& b);

    Model3dView* m_owner;
    she::Surface* m_surface = nullptr;
    std::vector<uint32_t> m_px;
    std::string m_hot;            // the button under the mouse
    int m_scroll = 0;             // the first camera shown in the list
    bool m_closing = false;
  };

} // namespace app

#endif
