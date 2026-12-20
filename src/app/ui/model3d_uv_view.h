// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifndef APP_UI_MODEL3D_UV_VIEW_H_INCLUDED
#define APP_UI_MODEL3D_UV_VIEW_H_INCLUDED
#pragma once

#include "app/ui/tabs.h"
#include "app/ui/workspace_view.h"
#include "gfx/rect.h"
#include "render/zoom.h"
#include "ui/widget.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace she {
  class Surface;
}

namespace doc {
  class Layer;
}

namespace app {
  class Document;
  class DocumentView;
  class Model3dView;

  // UV Editing: the texture of a 3D view with the UVs of its model over it,
  // in a panel at the right of the 3D view. It edits the same model and
  // selection as the 3D view.
  class Model3dUvView : public ui::Widget
                      , public TabView
                      , public WorkspaceView {
  public:
    explicit Model3dUvView(Model3dView* owner);
    ~Model3dUvView();

    // closes it when the 3D view goes away
    void ownerClosed();
    // the panels follow the focus: another 3D view takes this panel over
    // (the widget stays; what it shows becomes the new owner's model)
    void rebind(Model3dView* owner);
    Model3dView* owner() const { return m_owner; }

    // TabView
    std::string getTabText() override;
    TabIcon getTabIcon() override;

    // WorkspaceView
    ui::Widget* getContentWidget() override { return this; }
    void onWorkspaceViewSelected() override;
    bool onCloseView(Workspace* workspace, bool quitting) override;
    // Paint mode: Delete, Cut, Copy and Paste act on the panel's 2D editor
    InputChainElement* onGetInputChainElement() override;
    void onTabPopup(Workspace* workspace) override;
    DocumentView* boundDocumentView() override;

    // Paint mode: the sprite in the program's 2D editor (all its tools), with
    // the UVs over it; UV mode: select and move UVs
    // (without an active material with a texture there is nothing to paint: no editor)
    bool paintMode() const { return m_paintOn; }
    void setPaintMode(bool on);
    void makeDocView(Document* doc);
    // Paint mode: the document its 2D editor shows (the model's, or a material's own sprite)
    Document* shownDocument() const;
    void showDocument(Document* doc);
    DocumentView* paintDocView() const { return m_docView; }
    bool isActiveView() const;
    void activateForPaint();
    void followFrame(int frame);               // 0-based
    void followLayer(doc::Layer* layer);
    void probe();                              // for tests: prints the 2D editor's origin and zoom

  protected:
    bool onProcessMessage(ui::Message* msg) override;
    void onPaint(ui::PaintEvent& ev) override;
    void onResize(ui::ResizeEvent& ev) override;

  private:
    void close();
    void dropDocView();
    void dropDocViewImpl();
    int headerHeight() const;
    void drawWire(ui::Graphics* g);

    Model3dView* m_owner;
    she::Surface* m_surface = nullptr;
    std::vector<uint32_t> m_px;
    bool m_closing = false;
    gfx::Rect m_layerBtn;   // the layer picker of the header (in the view's pixels)
    bool m_layerHot = false;
    gfx::Rect m_modeBtn;    // UV / Paint
    bool m_modeHot = false;
    DocumentView* m_docView = nullptr;   // Paint mode
    bool m_paintOn = false;
    // Paint mode: the zoom and the sprite point at the middle of each texture shown, by its id
    struct SavedView {
      render::Zoom zoom;
      gfx::Point center;
      bool centered;
    };
    std::map<uint32_t, SavedView> m_views;
    void saveView();
    gfx::Point viewCenter();
    bool viewIsDefault();
  };

} // namespace app

#endif
