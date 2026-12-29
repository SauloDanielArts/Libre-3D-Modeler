// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "app/ui/tabs.h"
#include "app/ui/workspace_view.h"
#include "doc/document_observer.h"
#include "doc/documents_observer.h"
#include "doc/image_ref.h"
#include "doc/object_id.h"
#include "app/ui/model3d_audio.h"
#include "model3d/editor.h"
#include "ui/timer.h"
#include "ui/widget.h"

#include <algorithm>
#include <string>
#include <map>
#include <memory>
#include <vector>

namespace doc {
  class Image;
  class Layer;
  class Palette;
  class Sprite;
}

namespace she {
  class Surface;
}

namespace ui {
  class KeyMessage;
}

namespace app {
  class Document;
  class Transaction;
  class Model3dUvView;
  class Model3dOutlinerView;
  class Model3dCameraView;

  // The 3D view of a sprite: a tab next to its editor where the 3D model
  // stored in the sprite is shown and edited, textured with the sprite.
  class Model3dView : public ui::Widget
                    , public TabView
                    , public WorkspaceView
                    , public doc::DocumentsObserver {
  public:
    int ensureFrames(int n);                      // the sprite gets at least n frames (linked cels); how many added
    explicit Model3dView(Document* document);
    ~Model3dView();

    // The 3D view of the document (opened and selected if needed).
    static Model3dView* show(Document* document);
    static Model3dView* find(Document* document);
    // The document that Undo / Redo changes: in the 3D view, the model and its texture
    // sprites share one history, and the newest change goes first
    static Document* undoDocument(Document* active, bool redo);
    // True when 2D timeline/layer edits should be blocked for the default gray texture.
    static bool blocksDefaultModel2d(doc::Document* document);
    void close();                                 // the view and its panels go away
    // The model's own sprite is the default gray material, not a texture: keep its 2D
    // editor in memory (as this view's bound one), without a tab in the workspace.
    void hideDocumentView();

    Document* document() const { return m_doc; }
    model3d::Editor& editor() { return m_ed; }

    // UV Editing, in a panel at the right
    void toggleUvView();
    void uvViewClosed(Model3dUvView* view);
    // the layer UV Editing shows (0: all of them, the texture of the model); picking one
    // makes it the active layer too, so painting goes to the texture seen
    doc::ObjectId uvLayer() const { return m_uvLayer; }
    std::string uvLayerName() const;
    void setUvLayer(doc::ObjectId id);
    void showUvLayerMenu(const gfx::Point& screenPos);
    // the Outliner, in a panel at the right
    void toggleOutlinerView();
    void outlinerViewClosed(Model3dOutlinerView* view);
    // Camera Preview, in a panel at the right
    void toggleCameraView();
    void cameraViewClosed(Model3dCameraView* view);
    // renders what the camera sees into a new sprite: "image" (the current
    // frame), "animation" (every frame) or "keyframes" (the keyed frames)
    // cols and rows: the grid of "frames" (0: asks for it)
    void renderTo(const std::string& mode, int cols = 0, int rows = 0);
    // mp4 (Media Foundation or ffmpeg), avi or .ase; askedOverwrite: the file selector already asked
    std::string renderAnimationVideo(const std::string& path, bool askedOverwrite = false);
    // the audio timeline: a sound file into the model; the mix to a WAV file (path "": ask)
    void importSound(const std::string& path);
    std::string exportAudio(const std::string& path);
    // the texture of the 3D view (the sprite at the current frame)
    model3d::Texture texture() const { return {m_tex.data(), m_texW, m_texH}; }
    void showMenu(const std::string& menu, const gfx::Point& screenPos);
    void openPendingMenu();   // a menu the editor asked for (Ctrl+P...), at the mouse
    static bool askTextDialog(const std::string& title, const std::string& label, std::string& value);
    // before a click in one of the views: the program's tool decides what it does
    void prepareInput() { updateTool(); }
    void dragChanged();
    Model3dUvView* uvView() const { return m_uvView; }
    Model3dOutlinerView* outlinerView() const { return m_olView; }
    Model3dCameraView* cameraView() const { return m_camView; }
    void adoptPanels();   // open panels of other 3D views come to this one (focus)
    // after a change in one of the views: both are drawn again
    void viewsChanged();
    // the editor takes the document's model when it changed (undo, redo, a script)
    void syncModel();
    static model3d::KeyEvent keyEventOf(const ui::KeyMessage* msg);

    // TabView
    std::string getTabText() override;
    TabIcon getTabIcon() override;

    // WorkspaceView
    ui::Widget* getContentWidget() override { return this; }
    void onWorkspaceViewSelected() override;
    void onWorkspaceViewSelectedImpl();
    bool onCloseView(Workspace* workspace, bool quitting) override;
    bool onCloseViewImpl(Workspace* workspace, bool quitting);
    void closeImpl();
    void onTabPopup(Workspace* workspace) override;
    DocumentView* boundDocumentView() override;
    // View > Duplicate View: another 3D view of the same model (they keep in step)
    WorkspaceView* cloneWorkspaceView() override;
    void onClonedFrom(WorkspaceView* from) override;

    // DocumentsObserver
    void onRemoveDocument(doc::Document* doc) override;

  protected:
    bool onProcessMessage(ui::Message* msg) override;
    void onPaint(ui::PaintEvent& ev) override;
    void onPaintImpl(ui::PaintEvent& ev);

  private:
    void onTick();
    void onTickImpl();
    void onCommit(const model3d::Editor::Commit& c);
    void syncTexture(bool force);
    // the eyes of the layers of the materials' texture sprites: shown as keyed at this frame,
    // and a click on one keys it
    void syncMaterialLayers();
    int currentFrame() const;
    void showSpriteFrame(int f);           // 1-based: the sprite editor and the 3D view
    void syncFrame();
    std::vector<model3d::HeaderItem> headerItems() const;
    const model3d::HeaderItem* headerAt(const gfx::Point& p) const;   // p in view pixels
    void spriteTexture(int frame, std::vector<uint32_t>& px, int& w, int& h) const;
    void drawHeader(ui::Graphics* g, const gfx::Rect& rc);
    int sideLabelW(const model3d::SideItem& it) const;
  void drawSidebar(ui::Graphics* g, const gfx::Rect& rc);
    void drawPrimPanel(ui::Graphics* g, const gfx::Rect& rc);
    void dropMatBoundView(bool destroyDoc);   // flush + delete the material bound editor (and its doc)
    bool primPanelMouseDown(const gfx::Point& p);   // a click on the floating primitive panel
    bool sideMouseDown(const gfx::Point& p);
    void loadSettings();
    void saveSettings();
    void updateTool();
    void updateBrushShape();   // the brush drawn on the model
    void onPaintEvent(const model3d::PaintEvent& e);
    // mat: the material of the face painted (its texture layer is the target), 0: the active layer
    bool beginPaintTarget(bool secondary, bool erase, bool atlas = false, int mat = 0);
    void commitPaint(const std::string& label);
    // Texture Dilation of a material's texture sprite (the Pixel Density panel)
    void dilateTexture(int mat, bool whole, int radius, int crop);
    struct Stroke;
    bool applyStroke(Transaction& transaction, Stroke& s);
    bool growSprite(app::Document* td, int w, int h, const std::string& label);
    std::string uvSpriteKey() const;
    DocumentView* materialBoundViewForActiveMaterial();
    void syncMaterialBoundView();
    bool is3dContextActive() const;
    std::string m_uvKey, m_uvClosedKey;   // the sprite UV Editing shows; one closed by its tab
    bool remapSprite(app::Document* td, const std::vector<std::vector<model3d::UV>>& oldUV,
                     const model3d::Mesh& mesh, const std::string& label);

    Document* m_doc;
    model3d::Editor m_ed;
    ui::Timer m_timer;
    she::Surface* m_surface = nullptr;
    std::vector<uint32_t> m_px;
    std::vector<uint32_t> m_tex;
    std::map<std::string, std::map<std::string, bool>> m_layerSeen;   // sprite key -> layer -> eye
    std::map<std::string, int> m_spriteKeyFrames;    // sprite key -> its last frame in its tab
    int m_layerFrame = -1;
    std::string m_layerKeysSig;
    int m_texW = 0, m_texH = 0, m_texFrame = -1;
    doc::ObjectId m_uvLayer = 0;        // UV Editing: the layer shown (0: all)
    std::vector<uint32_t> m_uvTex;      // its pixels at the current frame
    doc::Layer* findLayer(doc::ObjectId id) const;
  public:
    doc::Layer* layerNamed(const std::string& name) const;     // the first one, groups too
    bool newTextureLayer(int mat);                              // the Material tab: a layer for a texture
    // the Material tab: a material's own texture sprite ("new", "edit" or "drop")
    bool materialSprite(int mat, const std::string& what);
    // UV Editing's Paint mode: the document it shows (the active material's own sprite, else
    // the model's), the frame of that sprite, and a material's sprite closing
    Document* uvDocument();
    int uvSpriteFrame() const;
    void textureClosing(Document* doc);
    // the base color texture of each material at a frame (its layer alone; empty: none)
    // frame: the sprite frame shown; animFrame (1-based): where the animation is (art timelines)
    std::vector<model3d::Editor::MaterialTexture> materialPixels(int frame, int animFrame) const;
  private:
    std::vector<model3d::Editor::MaterialTexture> m_matPx;   // the ones the editor has
    bool layerTexture(doc::ObjectId id, int frame, std::vector<uint32_t>& px) const;
    static void spritePixels(doc::Sprite* spr, int frame, std::vector<uint32_t>& px);
    std::string m_known;
    bool m_revert = false;           // a change was not saved: show the document again        // the model text the editor has
    int m_ticks = 0;
    int m_playMs = 0;                      // time on the current frame while playing
    Model3dAudio m_audio;                  // the sound of the audio timeline
    bool m_audioPlays = false, m_audioScrub = false;
    std::string m_hotButton;    // the bar button under the mouse
    struct PrimRow { std::string id; gfx::Rect rc, fieldRc; };
    std::vector<PrimRow> m_primRows;
    gfx::Rect m_primPanelRc, m_primCloseRc;
    std::string m_primEditId, m_primEditText;   // the value being typed in the panel ("" = none)
    bool m_primEditFresh = false;               // the next typed char replaces the text
    int m_hotSince = 0;
    int m_msgSerial = 0;        // the last editor message sent to the program's status bar
    std::string m_lastStatus;   // the state of the view last shown in the status bar
    std::string statusText() const;         // the tick the mouse came on it (its tip shows a bit later)
    bool frameCommand(const std::string& what);   // New Frame / Remove Frame of the sprite
    void setFps(int fps);                         // the duration of every frame of the sprite
    void drawTip(ui::Graphics* g, const gfx::Rect& rc);
    std::map<std::string, std::string> m_saved;   // the view options last saved
    // a stroke being painted: the image of the cel it goes to
    struct Stroke {
      doc::Layer* layer = nullptr;
      int frame = 0;
      doc::Sprite* spr = nullptr;       // the sprite of the layer (the model's or a material's own)
      app::Document* texDoc = nullptr;  // a material's own texture sprite painted (else none)
      std::string texKey;
      std::unique_ptr<doc::Image> work;
      std::vector<std::pair<int, int>> brush;    // the offsets of the brush pixels
      uint32_t pixel = 0, rgba = 0;
      bool touched = false;
      bool atlas = false;               // on an expression's drawings: never a texture key
      std::vector<int> mats;            // the materials (1-based) whose texture is this layer
      // texture brush (Brush Manager): the tile repeats from the texture
      // origin; recolor uses rgba with the tile's alpha
      doc::ImageRef tile;
      bool recolor = false;
      // the pixel to put at (x, y): false leaves the texel as it is
      bool texel(int x, int y, const doc::Image* work, const doc::Palette* pal,
                 uint32_t& outPixel, uint32_t& outRgba) const;
    };
    std::unique_ptr<Stroke> m_stroke;
    // the sprite's pixels changed (a 2D tool drawing, here or in UV Editing): the
    // texture is shown again on the next tick, while the stroke goes on
    struct PixelsWatch : doc::DocumentObserver {
      bool dirty = false;
      void onSpritePixelsModified(doc::DocumentEvent&) override { dirty = true; }
      void onImagePixelsModified(doc::DocumentEvent&) override { dirty = true; }
    };
    PixelsWatch m_pixelsWatch;
    bool m_watching = false;
    void unwatchPixels();
    DocumentView* m_boundView = nullptr;      // the model's sprite editor, kept without a tab
    DocumentView* m_matBoundView = nullptr;   // the active material sprite editor, kept without a tab
    std::string m_matBoundKey;
    bool m_syncingMatBound = false;
    Model3dUvView* m_uvView = nullptr;
    Model3dOutlinerView* m_olView = nullptr;
    Model3dCameraView* m_camView = nullptr;
    void closePanels();
    // dragging a number of the sidebar
    struct Scrub {
      std::string id, label;
      int index = -1;
      double x0 = 0, v0 = 0, step = 0.01;
      bool moved = false;
      // a slider: the value is where the mouse is on the bar (fx .. fx + fw: lo .. hi)
      bool slider = false;
      int fx = 0, fw = 1;
      double lo = 0, hi = 1;
      double at(int x) const { return lo + std::max(0.0, std::min(1.0, double(x - fx) / std::max(1, fw))) * (hi - lo); }
    };
    std::unique_ptr<Scrub> m_scrub;
    bool m_closing = false;
    bool m_renderingVideo = false;   // a video render is running: input is held, Esc cancels
    bool m_videoCancel = false;
    double m_videoProgress = -1;     // 0..1 while rendering, -1 = idle (the overlay bar)
  };

} // namespace app
