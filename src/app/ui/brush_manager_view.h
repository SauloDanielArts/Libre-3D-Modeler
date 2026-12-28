// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Brush Manager: a library of texture brushes (dithers, patterns, tiles)
// shown in a workspace tab. The chosen brush paints with its tile lined
// up with the canvas origin, with size, square or round tip, rotation,
// flips, texture zoom, jitter after each stroke and a tiling preview.

#pragma once

#include "doc/brush_lib.h"
#include "app/ui/tabs.h"
#include "app/ui/workspace_view.h"
#include "ui/box.h"

#include <string>
#include <vector>

namespace ui {
  class Button;
  class CheckBox;
  class ComboBox;
  class Entry;
  class Label;
  class Slider;
  class View;
}

namespace app {

  class BrushGrid;
  class TilingPreview;

  // the library and the settings; one for the whole program
  class BrushManager {
  public:
    static BrushManager& instance();

    std::vector<doc::brushlib::Entry> entries;
    int active = -1;         // index of the brush in use, -1 = normal brush
    int size = 16;           // tip size (1..64)
    bool round = false;
    int rot = 0;             // 0, 90, 180, 270
    bool flipX = false, flipY = false;
    int zoom = 1;            // texture zoom (1..3)
    bool jitterRot = false, jitterFlipX = false, jitterFlipY = false;
    int colorMode = 0;       // 0 auto (one-color tiles take the main color), 1 original, 2 main color
    bool tileGrid = true;    // grid lines in the tiling preview
    std::string search, tag;

    // folders: the bundled brushes (read only) and the user's own
    std::string userFolder() const;
    void reload();
    void load();             // settings
    void save() const;

    // the tile with the current rotation, flips and zoom
    doc::ImageRef currentTile() const;
    bool recolor(const doc::Image* tile) const;

    // makes the brush active (pencil, shapes and bucket paint with it)
    void apply();
    // back to the normal brush of the tool
    void release();
    // after each stroke: new random rotation and flips if jitter is on
    void strokeEnded();

    // new brushes; false with the error in `error`
    bool addImage(const doc::Image* rgba, const std::string& name,
                  const std::vector<std::string>& tags, std::string& error,
                  int number = 0);   // 0: the next free number
    bool remove(int index, std::string& error);
    int nextNumber() const;

  private:
    BrushManager();
    bool m_loaded = false;
  };

  class BrushManagerView : public ui::Box
                         , public TabView
                         , public WorkspaceView {
  public:
    BrushManagerView();
    ~BrushManagerView();

    // opens the tab (beside the active view) or selects it
    static void show();
    static BrushManagerView* current();
    static void closeView();
    // called by the editor at the end of each stroke
    static void onStrokeEnd();

    void refresh();          // after the library or settings change

    // TabView
    std::string getTabText() override;
    TabIcon getTabIcon() override;

    // WorkspaceView
    ui::Widget* getContentWidget() override { return this; }
    void onWorkspaceViewSelected() override;
    bool onCloseView(Workspace* workspace, bool quitting) override;
    void onTabPopup(Workspace* workspace) override;
    // the sprite being painted stays the active document while this tab
    // is shown (menus, scripts and the color bar keep working)
    DocumentView* boundDocumentView() override;

  protected:
    bool onProcessMessage(ui::Message* msg) override;

  private:
    void updateStatus();
    void syncControls();
    void choose(int index);
    void changeSize(int delta);
    void newFromSelection();
    void sliceSheet();
    void importImage();
    void removeActive();

    ui::Label* m_status;
    ui::Entry* m_search;
    ui::ComboBox* m_tags;
    ui::View* m_gridView;
    BrushGrid* m_grid;
    ui::Slider* m_size;
    ui::CheckBox* m_round;
    ui::ComboBox* m_color;
    ui::ComboBox* m_zoom;
    ui::CheckBox* m_jRot;
    ui::CheckBox* m_jFlipX;
    ui::CheckBox* m_jFlipY;
    TilingPreview* m_preview;
    ui::CheckBox* m_gridLines;
    bool m_syncing = false;
    WorkspaceView* m_source = nullptr;
  };

} // namespace app
