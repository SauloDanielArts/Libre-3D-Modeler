// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_view.h"
#include "app/document_undo.h"
#include "app/file/palette_file.h"
#include "app/resource_finder.h"
#include "base/fs.h"
#include "base/path.h"
#include "base/string.h"

#include "app/ui/preview_editor.h"

#include "app/app.h"
#include "app/app_menus.h"
#include "app/cmd/add_cel.h"
#include "app/cmd/replace_image.h"
#include "app/cmd/set_cel_position.h"
#include "app/cmd/set_material_sprite.h"
#include "app/cmd/set_sound.h"
#include "base/file_handle.h"
#include "model3d/audio.h"
#include "app/cmd/set_model3d.h"
#include "app/cmd/unlink_cel.h"
#include "app/color_utils.h"
#include "app/commands/command.h"
#include "app/commands/commands.h"
#include "app/context_access.h"
#include "app/document.h"
#include "app/document_access.h"
#include "app/document_api.h"
#include "app/ui/status_bar.h"
#include "app/ini_file.h"
#include "app/pref/preferences.h"
#include "app/tools/active_tool.h"
#include "app/tools/tool.h"
#include "app/tools/tool_box.h"
#include "app/ui/context_bar.h"
#include "app/ui/document_view.h"
#include "app/ui/editor/editor.h"
#include "app/transaction.h"
#include "app/ui/main_window.h"
#include "app/ui/model3d_uv_view.h"
#include "app/ui/model3d_outliner_view.h"
#include "app/ui/model3d_camera_view.h"
#include "app/ui/model3d_textures.h"
#include "model3d/texture_ops.h"
#include "app/ui/workspace.h"
#include "app/ui/workspace_tabs.h"
#include "app/ui_context.h"
#include "ui/alert.h"
#include "doc/brush.h"
#include "doc/cel.h"
#include "doc/image.h"
#include "doc/layer.h"
#include "doc/palette.h"
#include "doc/primitives.h"
#include "doc/site.h"
#include "doc/sprite.h"
#include "model3d/anim.h"
#include "app/file_selector.h"
#include "model3d/camera.h"
#include "model3d/serialize.h"
#include "model3d/uv.h"
#include "model3d/video.h"
#include "render/render.h"
#include "she/font.h"
#include "she/surface.h"
#include "she/system.h"
#include "ui/box.h"
#include "ui/button.h"
#include "ui/combobox.h"
#include "ui/entry.h"
#include "ui/graphics.h"
#include "ui/label.h"
#include "ui/manager.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/system.h"
#include "ui/window.h"

#include <algorithm>
#include "app/ui/model3d_i18n.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cmath>
#include <functional>
#include <map>
#include <cstring>
#include <memory>
#include <set>
#include <stdexcept>

namespace app {

namespace {

// the rows of the sidebar in the language of the program; the names of things
// (tracks, bones, expressions) stay as they are
std::vector<model3d::SideItem> sideRows(const model3d::Editor& ed)
{
  std::vector<model3d::SideItem> rows = ed.sideItems();
  for (model3d::SideItem& it : rows) {
    if (it.kind == model3d::SideItem::MatRow) {
      // the material's name and the objects' names stay; the rest is translated
      const size_t colon = it.value.find(": ");
      if (colon == std::string::npos) it.value = m3d::tr(it.value);
      else it.value = m3d::tr(it.value.substr(0, colon)) + it.value.substr(colon);
      const size_t nl = it.sub.find('\n');
      std::string layer = it.sub.substr(0, nl);
      if (layer == "no texture") layer = m3d::tr(layer);
      it.sub = layer + (nl == std::string::npos ? std::string() : "  -  " + m3d::tr(it.sub.substr(nl + 1)));
      it.tip = it.label + "\n" + it.value + "\n" + m3d::tr("Texture") + ": " + it.sub + "\n" +
               m3d::tr("Click: makes it the active material (its texture layer becomes the active layer).") + "\n" +
               m3d::tr("The dot: the selection uses it.");
      continue;
    }
    if (it.id == "mat.art" || it.label == "Art Keys" || it.label == "UVs Now" || it.label == "Texture Needed" ||
        it.label.rfind("Needed: ", 0) == 0)
      it.value = m3d::tr(it.value);
    it.label = m3d::tr(it.label);
    it.tip = m3d::tr(it.tip);
    if (it.kind == model3d::SideItem::Choice || it.kind == model3d::SideItem::Tab) {
      const std::string& id = it.id;
      const bool name = id.find("track") != std::string::npos || id.find("ikTarget") != std::string::npos ||
                        id.find("ikPole") != std::string::npos || id.find("expr") != std::string::npos;
      if (!name) it.value = m3d::tr(it.value);
    }
  }
  return rows;
}

} // anonymous namespace


using namespace ui;

namespace {

std::vector<Model3dView*> g_views;

// the palette files of the program and of the user (the Effects tab): name -> file
std::map<std::string, std::string> paletteFiles()
{
  std::map<std::string, std::string> files;
  ResourceFinder rf;
  rf.includeDataDir("palettes");
  rf.includeUserDir("palettes");
  while (rf.next()) {
    if (!base::is_directory(rf.filename())) continue;
    for (const std::string& f : base::list_files(rf.filename())) {
      const std::string ext = base::string_to_lower(base::get_file_extension(f));
      if (ext == "gpl" || ext == "pal" || ext == "act" || ext == "col" || ext == "ase")
        files.emplace(base::get_file_title(f), base::join_path(rf.filename(), f));
    }
  }
  return files;
}

std::vector<uint32_t> paletteColorsOf(const doc::Palette* pal)
{
  std::vector<uint32_t> out;
  if (!pal) return out;
  for (int i = 0; i < pal->size(); ++i) out.push_back(pal->getEntry(i));
  return out;
}

// the name of a key for the editor ("" = not one it uses)
model3d::KeyEvent keyOf(const KeyMessage* msg)
{
  model3d::KeyEvent e;
  e.mods.shift = msg->shiftPressed();
  e.mods.ctrl = msg->ctrlPressed();
  e.mods.alt = msg->altPressed();
  const KeyScancode sc = msg->scancode();
  if (sc >= kKeyA && sc <= kKeyZ)
    e.key = std::string(1, char('a' + (sc - kKeyA)));
  else if (sc >= kKey0 && sc <= kKey9)
    e.key = std::string(1, char('0' + (sc - kKey0)));
  else if (sc >= kKey0Pad && sc <= kKey9Pad) {
    e.key = std::string(1, char('0' + (sc - kKey0Pad)));
    e.numpad = true;
  }
  else switch (sc) {
    case kKeyEsc: e.key = "escape"; break;
    case kKeyEnter: e.key = "enter"; break;
    case kKeyEnterPad: e.key = "enter"; e.numpad = true; break;
    case kKeyTab: e.key = "tab"; break;
    case kKeyDel: e.key = "delete"; break;
    case kKeyBackspace: e.key = "backspace"; break;
    case kKeyHome: e.key = "home"; break;
    case kKeyLeft: e.key = "left"; break;
    case kKeyRight: e.key = "right"; break;
    case kKeyUp: e.key = "up"; break;
    case kKeyDown: e.key = "down"; break;
    case kKeyMinus: e.key = "-"; break;
    case kKeyMinusPad: e.key = "-"; e.numpad = true; break;
    case kKeyEquals: e.key = "="; break;
    case kKeyPlusPad: e.key = "+"; e.numpad = true; break;
    case kKeyOpenbrace: e.key = "["; break;
    case kKeyClosebrace: e.key = "]"; break;
    case kKeyStop: e.key = "."; break;
    case kKeyDelPad: e.key = "."; e.numpad = true; break;
    default: break;
  }
  return e;
}

// a small window that asks for a number; false when cancelled
bool askNumber(const std::string& title, const std::string& label, double& value)
{
  Window win(Window::WithTitleBar, title);
  auto* box = new Box(VERTICAL);
  auto* row = new Box(HORIZONTAL);
  auto* entry = new Entry(32, "%g", value);
  auto* ok = new Button("&OK");
  auto* cancel = new Button("&Cancel");
  entry->setExpansive(true);
  entry->setFocusMagnet(true);
  ok->setFocusMagnet(true);
  ok->Click.connect([&win, ok] { win.closeWindow(ok); });
  cancel->Click.connect([&win, cancel] { win.closeWindow(cancel); });
  box->addChild(new Label(label));
  box->addChild(entry);
  row->addChild(ok);
  row->addChild(cancel);
  box->addChild(row);
  win.addChild(box);
  win.remapWindow();
  win.centerWindow();
  win.openWindowInForeground();
  if (win.closer() != ok) return false;
  try {
    size_t used = 0;
    const double v = std::stod(entry->text(), &used);
    if (used == 0 || !(v == v)) return false;
    value = v;
    return true;
  }
  catch (const std::exception&) {
    return false;
  }
}

// a small window that asks for a text; false when cancelled
bool askText(const std::string& title, const std::string& label, std::string& value)
{
  Window win(Window::WithTitleBar, title);
  auto* box = new Box(VERTICAL);
  auto* row = new Box(HORIZONTAL);
  auto* entry = new Entry(256, "%s", value.c_str());
  auto* ok = new Button("&OK");
  auto* cancel = new Button("&Cancel");
  entry->setExpansive(true);
  entry->setFocusMagnet(true);
  ok->Click.connect([&win, ok] { win.closeWindow(ok); });
  cancel->Click.connect([&win, cancel] { win.closeWindow(cancel); });
  box->addChild(new Label(label));
  box->addChild(entry);
  row->addChild(ok);
  row->addChild(cancel);
  box->addChild(row);
  win.addChild(box);
  win.remapWindow();
  win.centerWindow();
  win.openWindowInForeground();
  if (win.closer() != ok) return false;
  value = entry->text();
  return true;
}

// the columns and rows of a sheet for n frames: 0 is chosen here, and every frame fits
void fitSheet(int n, int& cols, int& rows)
{
  n = std::max(1, n);
  cols = std::max(0, std::min(n, cols));
  rows = std::max(0, std::min(n, rows));
  if (cols == 0) cols = rows > 0 ? (n + rows - 1) / rows : int(std::ceil(std::sqrt(double(n))));
  rows = std::max(rows, (n + cols - 1) / cols);
}

// asks for the columns and rows of the sheet; false when cancelled
bool askSheet(int n, int w, int h, int& cols, int& rows)
{
  fitSheet(n, cols, rows);
  Window win(Window::WithTitleBar, app::m3d::tr("Render Frames to Sprite"));
  auto* box = new Box(VERTICAL);
  auto* grid = new Grid(2, false);
  auto* cEntry = new Entry(5, "%d", cols);
  auto* rEntry = new Entry(5, "%d", rows);
  auto* info = new Label("");
  auto* row = new Box(HORIZONTAL | HOMOGENEOUS);
  auto* ok = new Button("&OK");
  auto* cancel = new Button("&Cancel");
  cEntry->setFocusMagnet(true);
  ok->setFocusMagnet(true);
  const auto number = [n](Entry* e) { return std::max(0, std::min(n, std::atoi(e->text().c_str()))); };
  int userCols = 0, userRows = 0;   // what was typed: the other number follows it, so every frame fits
  const auto sizeText = [&](int c, int r) {
    return app::m3d::tr("Frames") + ": " + std::to_string(n) + "   " + app::m3d::tr("Size") + ": " +
           std::to_string(int64_t(c) * w) + " x " + std::to_string(int64_t(r) * h) + " px";
  };
  const auto showSize = [&] { info->setText(sizeText(cols, rows)); };
  cEntry->Change.connect([&] {
    if (!(userCols = number(cEntry))) return;
    cols = userCols;
    rows = userRows;
    fitSheet(n, cols, rows);
    rEntry->setText(std::to_string(rows));
    showSize();
  });
  rEntry->Change.connect([&] {
    if (!(userRows = number(rEntry))) return;
    rows = userRows;
    cols = std::max(userCols, (n + rows - 1) / rows);
    cEntry->setText(std::to_string(cols));
    showSize();
  });
  ok->Click.connect([&win, ok] { win.closeWindow(ok); });
  cancel->Click.connect([&win, cancel] { win.closeWindow(cancel); });
  info->setText(sizeText(n, n));   // the widest text gives the width of the window
  grid->addChildInCell(new Label(app::m3d::tr("Columns")), 1, 1, 0);
  grid->addChildInCell(cEntry, 1, 1, 0);
  grid->addChildInCell(new Label(app::m3d::tr("Rows")), 1, 1, 0);
  grid->addChildInCell(rEntry, 1, 1, 0);
  box->addChild(grid);
  box->addChild(info);
  row->addChild(ok);
  row->addChild(cancel);
  box->addChild(row);
  win.addChild(box);
  win.remapWindow();
  win.centerWindow();
  showSize();
  win.openWindowInForeground();
  return win.closer() == ok;
}

// the texture size for a new material: presets, the model's own size, or custom
// (0x0 = the model's size); false = cancelled
bool askMaterialSize(int modelW, int modelH, int& w, int& h)
{
  w = h = 0;
  Window win(Window::WithTitleBar, app::m3d::tr("New Material Texture"));
  auto* box = new Box(VERTICAL);
  auto* combo = new ComboBox();
  const std::vector<std::pair<int, int>> presets{{16, 16}, {32, 32}, {64, 64}, {128, 128},
                                                 {256, 256}, {512, 512}, {1024, 1024}, {2048, 2048}};
  int modelIdx = -1;
  for (const auto& pr : presets) {
    if (pr.first == modelW && pr.second == modelH) modelIdx = combo->getItemCount();
    combo->addItem(std::to_string(pr.first) + " x " + std::to_string(pr.second));
  }
  if (modelIdx < 0) {
    modelIdx = combo->getItemCount();
    combo->addItem(app::m3d::tr("Model size") + " (" + std::to_string(modelW) + " x " +
                   std::to_string(modelH) + ")");
  }
  const int customIdx = combo->getItemCount();
  combo->addItem(app::m3d::tr("Custom..."));
  combo->setSelectedItemIndex(modelIdx);
  auto* grid = new Grid(2, false);
  auto* wEntry = new Entry(16, "%s", std::to_string(modelW).c_str());
  auto* hEntry = new Entry(16, "%s", std::to_string(modelH).c_str());
  grid->addChildInCell(new Label(app::m3d::tr("Width")), 1, 1, 0);
  grid->addChildInCell(wEntry, 1, 1, 0);
  grid->addChildInCell(new Label(app::m3d::tr("Height")), 1, 1, 0);
  grid->addChildInCell(hEntry, 1, 1, 0);
  auto* row = new Box(HORIZONTAL);
  auto* ok = new Button("&OK");
  auto* cancel = new Button("&Cancel");
  ok->Click.connect([&win, ok] { win.closeWindow(ok); });
  cancel->Click.connect([&win, cancel] { win.closeWindow(cancel); });
  box->addChild(new Label(app::m3d::tr("Texture size for the new material:")));
  box->addChild(combo);
  box->addChild(grid);
  row->addChild(ok);
  row->addChild(cancel);
  box->addChild(row);
  win.addChild(box);
  win.remapWindow();
  win.centerWindow();
  win.openWindowInForeground();
  if (win.closer() != ok) return false;
  const int idx = combo->getSelectedItemIndex();
  if (idx == customIdx) {
    auto clampDim = [](const std::string& t) {
      int v = std::atoi(t.c_str());
      return std::max(1, std::min(8192, v));
    };
    w = clampDim(wEntry->text());
    h = clampDim(hEntry->text());
  }
  else if (idx != modelIdx && idx >= 0 && idx < int(presets.size())) {
    w = presets[size_t(idx)].first;
    h = presets[size_t(idx)].second;
  }
  // the model size item (or no selection): 0x0, the model's own size
  return true;
}

// how much a pixel of drag changes each number of the sidebar
double scrubStep(const std::string& id)
{
  if (id == "rot" || id == "curRot" || id == "clipEnd") return 1;
  if (id == "lens") return 0.5;
  if (id == "grid" || id == "mirOff") return 0.25;
  if (id == "clipStart") return 0.002;
  if (id == "sides") return 0.2;
  if (id == "mat.art") return 0.1;
  return 0.01;
}

model3d::Button buttonOf(const MouseMessage* msg)
{
  if (msg->left()) return model3d::Button::Left;
  if (msg->right()) return model3d::Button::Right;
  if (msg->middle()) return model3d::Button::Middle;
  return model3d::Button::None;
}

} // namespace

Model3dView::Model3dView(Document* document)
  : Widget(kGenericWidget)
  , m_doc(document)
  , m_timer(40, this)
{
  setFocusStop(true);
  setExpansive(true);
  m_ed.onCommit = [this](const model3d::Editor::Commit& c) { onCommit(c); };
  m_doc->addObserver(&m_pixelsWatch);
  m_watching = true;
  m_ed.onPaint = [this](const model3d::PaintEvent& e) { onPaintEvent(e); };
  m_ed.onFrame = [this](int f) { showSpriteFrame(f); };
  m_ed.onFrameCommand = [this](const std::string& what) { return frameCommand(what); };
  m_ed.onFps = [this](int fps) { setFps(fps); };
  m_ed.onRender = [this](const std::string& mode) { renderTo(mode); };
  // the audio timeline: the sound files are kept by the document
  m_ed.soundBytes = [this](const std::string& key) -> const std::string* {
    const auto& sounds = m_doc->sprite()->sounds();
    auto it = sounds.find(key);
    return it != sounds.end() ? &it->second : nullptr;
  };
  m_ed.onImportSound = [this] { importSound(""); };
  if (model3d::soundFontPath().empty()) {
    // the General MIDI instruments for MIDI files
    ResourceFinder rf;
    rf.includeDataDir("soundfonts/TimGM6mb.sf2");
    if (rf.findFirst()) model3d::setSoundFontPath(rf.filename());
  }
  m_ed.onExportAudio = [this] { exportAudio(""); };
  m_ed.onFile = [this](const std::string& what) {
    UIContext* ctx = UIContext::instance();
    if (!is3dContextActive()) return m_ed.say("Select the 3D view tab first");
    if (Command* cmd = CommandsModule::instance()->getCommandByName(what == "import" ? "ImportModel3D" : "ExportModel3D")) {
      Params p;
      if (what == "import") p.set("into", "1");
      ctx->executeCommand(cmd, p);
    }
  };
  // the Material tab: the image layers (top first) of the active material's own
  // texture sprite when it has one, else of the model's sprite; then the color bar
  // and new texture layers
  m_ed.layerNames = [this] {
    std::vector<std::string> names;
    std::function<void(doc::LayerFolder*)> in = [&](doc::LayerFolder* folder) {
      const doc::LayerList& list = folder->getLayersList();
      for (auto it = list.rbegin(); it != list.rend(); ++it) {
        if ((*it)->isFolder()) in(static_cast<doc::LayerFolder*>(*it));
        else if ((*it)->isImage()) names.push_back((*it)->name());
      }
    };
    const int act = m_ed.activeMaterial();
    const auto& mats = m_ed.model().materials;
    bool own = false;
    if (act >= 1 && act <= int(mats.size()) && !mats[size_t(act - 1)].sprite.empty())
      if (app::Document* td = m3dtex::current(m_doc, mats[size_t(act - 1)].sprite)) {
        in(td->sprite()->folder());
        own = true;
      }
    if (!own) in(m_doc->sprite()->folder());
    return names;
  };
  m_ed.fgColor = [] {
    return uint32_t(color_utils::color_for_image(Preferences::instance().colorBar.fgColor(), doc::IMAGE_RGB));
  };
  // the Effects tab: "Sprite" (the model sprite's palette) and the palette files
  m_ed.paletteNames = [] {
    std::vector<std::string> names{"Sprite"};
    for (const auto& kv : paletteFiles()) names.push_back(kv.first);
    return names;
  };
  m_ed.paletteColors = [this](const std::string& name) {
    if (name == "Sprite") return paletteColorsOf(m_doc->sprite()->palette(doc::frame_t(0)));
    static std::map<std::string, std::vector<uint32_t>> cache;   // a render asks once a frame
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    const auto files = paletteFiles();
    auto f = files.find(name);
    std::vector<uint32_t> colors;
    if (f != files.end())
      if (auto pal = load_palette(f->second.c_str())) colors = paletteColorsOf(pal.get());
    cache[name] = colors;
    return colors;
  };
  m_ed.onNewTexture = [this](int mat) { return newTextureLayer(mat); };
  // UV Editing in UV mode only edits UVs: painting is for its Paint mode
  m_ed.uvPaintAllowed = false;
  m_ed.onMaterialSprite = [this](int mat, const std::string& what) { return materialSprite(mat, what); };
  // every new material gets its own texture sprite (made with its commit)
  m_ed.newSpriteKey = [this](const std::string& name) { return m3dtex::newKey(m_doc, name); };
  // a new material asks its texture size (presets or custom); headless keeps the model's
  m_ed.onMaterialSize = [this](int& w, int& h) {
    w = h = 0;
    if (!App::instance() || !App::instance()->isGui()) return true;
    return askMaterialSize(m_doc->sprite()->width(), m_doc->sprite()->height(), w, h);
  };
  m_ed.onDilate = [this](int mat, bool whole, int radius, int crop) { dilateTexture(mat, whole, radius, crop); };
  m_ed.materialSpriteFrames = [this](int mat) {
    const auto& mats = m_ed.model().materials;
    if (mat < 1 || mat > int(mats.size())) return 0;
    app::Document* td = m3dtex::current(m_doc, mats[size_t(mat - 1)].sprite);
    return td ? std::max(1, int(td->sprite()->totalFrames())) : 0;
  };
  m_ed.onMaterialPicked = [this](int mat) {
    const auto& mats = m_ed.model().materials;
    if (mat < 1 || mat > int(mats.size())) return;
    const model3d::Material& mt = mats[size_t(mat - 1)];
    // (the UV panel's mode is only changed by its Mode button: picking or
    //  assigning a material follows it without switching UV <-> Paint)
    // Bind 2D timeline/editor to this material's sprite (without opening a tab).
    syncMaterialBoundView();
    if (!mt.sprite.empty()) {
      // UV Editing / paint follows the material's own sprite; do not open a 2D tab.
      if (m_uvView) m_uvView->followLayer(nullptr);
      return;
    }
    doc::Layer* layer = layerNamed(mt.texture);
    if (!layer) return;
    if (DocumentView* dv = boundDocumentView())
      if (dv->editor()) dv->editor()->setLayer(layer);
    if (m_uvView) m_uvView->followLayer(layer);
  };
  m_ed.uiScale = ui::guiscale();
  m_ed.textWidth = [this](const std::string& s) {
    const std::string t = app::m3d::tr(s);
    return font() ? font()->textLength(t) : int(t.size()) * 6;
  };
  loadSettings();
  // a new panel starts with the selection tool and the Move gizmo
  m_ed.gizmo = model3d::GizmoMode::Move;
  if (App* app = App::instance())
    if (app->toolBox() && app->activeToolManager())
      if (tools::Tool* sel = app->toolBox()->getToolById("rectangular_marquee"))
        app->activeToolManager()->setSelectedTool(sel);
  m_ed.tool = model3d::ToolAction::Model;
  m_known = m_doc->sprite()->model3d();
  m_ed.spriteFrames = int(m_doc->sprite()->totalFrames());
  m_ed.setModelText(m_known);
  m_ed.setFrame(currentFrame() + 1);
  syncTexture(true);
  // a model bigger than the default view is framed
  model3d::Vec3 lo, hi;
  if (model3d::bounds(m_ed.mesh(), lo, hi) &&
      std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}) > 2.5)
    m_ed.frameSelection();
  m_timer.Tick.connect([this] { onTick(); });
  m_timer.start();
  UIContext::instance()->documents().addObserver(this);
  g_views.push_back(this);
}

model3d::KeyEvent Model3dView::keyEventOf(const ui::KeyMessage* msg)
{
  return keyOf(msg);
}

void Model3dView::toggleUvView()
{
  if (m_uvView) {
    Model3dUvView* v = m_uvView;
    m_uvView = nullptr;
    m_ed.uvShown = false;
    v->ownerClosed();
    invalidate();
    return;
  }
  MainWindow* win = App::instance()->mainWindow();
  if (!win) return;
  Workspace* ws = win->getWorkspace();
  m_uvView = new Model3dUvView(this);
  m_ed.uvShown = true;
  ws->addViewBeside(m_uvView, this, ui::RIGHT);
  ws->setActiveView(this);
  win->getTabsBar()->selectTab(this);
  requestFocus();
  invalidate();
}

bool Model3dView::askTextDialog(const std::string& title, const std::string& label, std::string& value)
{
  return askText(title, label, value);
}

namespace {

// one editable property of the floating primitive panel (Blender's operator panel)
struct PrimField {
  std::string id, label;
  double value;
  bool integer = false;
};

std::vector<PrimField> primFields(model3d::Primitive kind, const model3d::PrimitiveParams& pr)
{
  using P = model3d::Primitive;
  const double depth = pr.depth >= 0 ? pr.depth : pr.size;
  const int rings = pr.rings > 0 ? pr.rings : std::max(3, pr.sides / 2 + 1);
  switch (kind) {
    case P::Cylinder:
      return {{"sides", "Vertices", double(pr.sides), true},
              {"radius", "Radius", pr.size / 2},
              {"depth", "Depth", depth}};
    case P::Cone:
      return {{"sides", "Vertices", double(pr.sides), true},
              {"radius", "Radius 1", pr.size / 2},
              {"radius2", "Radius 2", pr.radius2 >= 0 ? pr.radius2 : 0},
              {"depth", "Depth", depth}};
    case P::Prism:
      return {{"sides", "Vertices", double(pr.sides), true},
              {"radius", "Radius", pr.size / 2},
              {"depth", "Depth", depth}};
    case P::Sphere:
      return {{"sides", "Segments", double(pr.sides), true},
              {"rings", "Ring Count", double(rings), true},
              {"radius", "Radius", pr.size / 2}};
    default:
      return {{"size", "Size", pr.size}};
  }
}

void applyPrimField(const std::string& id, double v, model3d::PrimitiveParams& pr)
{
  auto clampd = [](double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); };
  if (id == "size") pr.size = clampd(v, 0.01, 1000);
  else if (id == "radius") pr.size = 2 * clampd(v, 0.005, 500);
  else if (id == "radius2") pr.radius2 = clampd(v, 0, 500);
  else if (id == "depth") pr.depth = clampd(v, 0.01, 1000);
  else if (id == "sides") pr.sides = int(std::max(3.0, std::min(64.0, std::round(v))));
  else if (id == "rings") pr.rings = int(std::max(3.0, std::min(64.0, std::round(v))));
}

std::string primValueText(double v, bool integer)
{
  if (integer) return std::to_string(int(std::round(v)));
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%g", v);
  return buf;
}

} // namespace

void Model3dView::toggleOutlinerView()
{
  if (m_olView) {
    Model3dOutlinerView* v = m_olView;
    m_olView = nullptr;
    m_ed.outlinerShown = false;
    v->ownerClosed();
    invalidate();
    return;
  }
  MainWindow* win = App::instance()->mainWindow();
  if (!win) return;
  Workspace* ws = win->getWorkspace();
  m_olView = new Model3dOutlinerView(this);
  m_ed.outlinerShown = true;
  ws->addViewBeside(m_olView, this, ui::RIGHT);
  ws->setActiveView(this);
  win->getTabsBar()->selectTab(this);
  requestFocus();
  invalidate();
}

void Model3dView::outlinerViewClosed(Model3dOutlinerView* view)
{
  if (m_olView != view) return;
  m_olView = nullptr;
  m_ed.outlinerShown = false;
  invalidate();
}

void Model3dView::closePanels()
{
  if (m_uvView) {
    Model3dUvView* v = m_uvView;
    m_uvView = nullptr;
    v->ownerClosed();
  }
  if (m_olView) {
    Model3dOutlinerView* v = m_olView;
    m_olView = nullptr;
    v->ownerClosed();
  }
  if (m_camView) {
    Model3dCameraView* v = m_camView;
    m_camView = nullptr;
    v->ownerClosed();
  }
  // the hidden material editor goes with the panels: leaving it alive would
  // outlive its texture document when the documents are destroyed (crash at exit)
  dropMatBoundView(false);
}

// The open panels follow the focus: switching to another 3D model moves the
// previous view's panels (UV Editing, Outliner, Camera Preview) to this view,
// same widgets rebinded to this model, so they never show the unfocused project.
void Model3dView::adoptPanels()
{
  static bool adopting = false;
  if (adopting || m_closing) return;
  adopting = true;
  bool changed = false;
  try {
    const std::vector<Model3dView*> views = g_views;   // a copy: closing a panel may select a view
    for (Model3dView* other : views) {
      if (!other || other == this || other->m_closing) continue;
      if (other->m_uvView) {
        Model3dUvView* v = other->m_uvView;
        other->m_uvView = nullptr;
        other->m_ed.uvShown = false;
        changed = true;
        if (m_uvView)
          v->ownerClosed();   // this view already has its own UV Editing open
        else {
          m_uvView = v;
          m_ed.uvShown = true;
          v->rebind(this);
        }
      }
      if (other->m_olView) {
        Model3dOutlinerView* v = other->m_olView;
        other->m_olView = nullptr;
        other->m_ed.outlinerShown = false;
        changed = true;
        if (m_olView)
          v->ownerClosed();
        else {
          m_olView = v;
          m_ed.outlinerShown = true;
          v->rebind(this);
        }
      }
      if (other->m_camView) {
        Model3dCameraView* v = other->m_camView;
        other->m_camView = nullptr;
        other->m_ed.cameraPreviewShown = false;
        changed = true;
        if (m_camView)
          v->ownerClosed();
        else {
          m_camView = v;
          m_ed.cameraPreviewShown = true;
          v->rebind(this);
        }
      }
    }
  }
  catch (...) {
  }
  adopting = false;
  if (changed) {
    if (Workspace* ws = App::instance() ? App::instance()->workspace() : nullptr)
      ws->updateTabs();
    invalidate();
  }
}

void Model3dView::toggleCameraView()
{
  if (m_camView) {
    Model3dCameraView* v = m_camView;
    m_camView = nullptr;
    m_ed.cameraPreviewShown = false;
    v->ownerClosed();
    invalidate();
    return;
  }
  MainWindow* win = App::instance()->mainWindow();
  if (!win) return;
  Workspace* ws = win->getWorkspace();
  m_camView = new Model3dCameraView(this);
  m_ed.cameraPreviewShown = true;
  ws->addViewBeside(m_camView, this, ui::RIGHT);
  ws->setActiveView(this);
  win->getTabsBar()->selectTab(this);
  requestFocus();
  invalidate();
}

void Model3dView::cameraViewClosed(Model3dCameraView* view)
{
  if (m_camView != view) return;
  m_camView = nullptr;
  m_ed.cameraPreviewShown = false;
  invalidate();
}

void Model3dView::spriteTexture(int frame, std::vector<uint32_t>& px, int& w, int& h) const
{
  doc::Sprite* spr = m_doc->sprite();
  w = spr->width();
  h = spr->height();
  frame = std::max(0, std::min(frame, int(spr->totalFrames()) - 1));
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  render.setBgType(render::BgType::NONE);
  render.renderSprite(img.get(), spr, doc::frame_t(frame));
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
}

namespace {

// the lowercase extension of a path (with dot), "" when there is none
std::string extOfLower(const std::string& path)
{
  const size_t slash = path.find_last_of("/\\");
  const size_t dot = path.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return "";
  std::string ext = path.substr(dot);
  for (char& c : ext)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return ext;
}

bool fileExists(const std::string& p)
{
  std::FILE* f = std::fopen(p.c_str(), "rb");
  if (!f) return false;
  std::fclose(f);
  return true;
}

// exporting over an existing file asks first (headless/tests just overwrite)
bool confirmOverwrite(const std::string& p)
{
  if (!fileExists(p)) return true;
  if (!App::instance() || !App::instance()->isGui()) return true;
  const int ret = Alert::show("Warning"
                              "<<\"%s\" already exists."
                              "<<Overwrite it?"
                              "||&Overwrite||&Cancel",
                              p.c_str());
  return ret == 1;
}

bool readBytes(const std::string& path, std::string& out)
{
  base::FileHandle h = base::open_file(path, "rb");
  if (!h) return false;
  std::fseek(h.get(), 0, SEEK_END);
  const long n = std::ftell(h.get());
  std::fseek(h.get(), 0, SEEK_SET);
  if (n <= 0) return false;
  out.resize(size_t(n));
  return std::fread(&out[0], 1, out.size(), h.get()) == out.size();
}

bool writeBytes(const std::string& path, const std::string& data)
{
  base::FileHandle h = base::open_file(path, "wb");
  return h && std::fwrite(data.data(), 1, data.size(), h.get()) == data.size();
}

// the folder of this executable (where a bundled ffmpeg.exe may sit)
std::string exeFolder()
{
#ifdef _WIN32
  char buf[MAX_PATH] = {};
  const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
  if (!n) return "";
  const std::string s(buf, n);
#else
  char buf[4096] = {};
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return "";
  const std::string s(buf, size_t(n));
#endif
  const size_t slash = s.find_last_of("/\\");
  return slash == std::string::npos ? std::string() : s.substr(0, slash);
}

// ffmpeg candidates: beside the executable first, then the PATH
std::vector<std::string> ffmpegCandidates()
{
  std::vector<std::string> out;
  const std::string dir = exeFolder();
  if (!dir.empty()) {
#ifdef _WIN32
    const std::string beside = dir + "\\ffmpeg.exe";
    if (GetFileAttributesA(beside.c_str()) != INVALID_FILE_ATTRIBUTES) out.push_back(beside);
#else
    const std::string beside = dir + "/ffmpeg";
    if (access(beside.c_str(), X_OK) == 0) out.push_back(beside);
#endif
  }
  out.push_back(
#ifdef _WIN32
    "ffmpeg.exe"
#else
    "ffmpeg"
#endif
  );
  return out;
}

#ifdef _WIN32
std::string quoteArg(const std::string& s)
{
  if (s.find_first_of(" \t\"") == std::string::npos) return s;
  std::string out = "\"";
  for (char c : s) {
    if (c == '"') out += "\\\"";
    else out += c;
  }
  return out + "\"";
}
#endif

// raw frames go in, a video file comes out: a pipe into an ffmpeg process
struct FfmpegPipe {
#ifdef _WIN32
  HANDLE writeHandle = nullptr;
  HANDLE process = nullptr;
#else
  int writeFd = -1;
  pid_t pid = -1;
#endif
  bool ok = false;

  bool writeAll(const void* data, size_t size)
  {
    const char* p = static_cast<const char*>(data);
    while (size) {
#ifdef _WIN32
      DWORD done = 0;
      if (!WriteFile(writeHandle, p, DWORD(std::min<size_t>(size, 1 << 20)), &done, nullptr) || !done) return false;
#else
      const ssize_t done = write(writeFd, p, size);
      if (done <= 0) {
        if (done < 0 && errno == EINTR) continue;
        return false;
      }
#endif
      p += done;
      size -= size_t(done);
    }
    return true;
  }

  // close the pipe and wait: true when ffmpeg exited happily
  bool finish()
  {
    bool good = false;
#ifdef _WIN32
    if (writeHandle) CloseHandle(writeHandle);
    writeHandle = nullptr;
    if (process) {
      WaitForSingleObject(process, INFINITE);
      DWORD code = 1;
      GetExitCodeProcess(process, &code);
      good = code == 0;
      CloseHandle(process);
      process = nullptr;
    }
#else
    if (writeFd >= 0) close(writeFd);
    writeFd = -1;
    if (pid > 0) {
      int status = 0;
      while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
      }
      good = WIFEXITED(status) && WEXITSTATUS(status) == 0;
      pid = -1;
    }
#endif
    ok = false;
    return good;
  }

  void abandon()
  {
#ifdef _WIN32
    if (writeHandle) CloseHandle(writeHandle);
    writeHandle = nullptr;
    if (process) CloseHandle(process);
    process = nullptr;
#else
    if (writeFd >= 0) close(writeFd);
    writeFd = -1;
    pid = -1;
#endif
    ok = false;
  }

  ~FfmpegPipe()
  {
    if (ok) abandon();
  }
};

bool startFfmpeg(const std::string& exe, const std::vector<std::string>& args, FfmpegPipe& pipe)
{
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE inR = nullptr, inW = nullptr;
  if (!CreatePipe(&inR, &inW, &sa, 0)) return false;
  SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);   // ours: the child gets inR
  HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = inR;
  si.hStdOutput = nul ? nul : GetStdHandle(STD_OUTPUT_HANDLE);
  si.hStdError = nul ? nul : GetStdHandle(STD_ERROR_HANDLE);
  std::string cmd = quoteArg(exe);
  for (const std::string& a : args) cmd += " " + quoteArg(a);
  std::vector<char> mutableCmd(cmd.begin(), cmd.end());
  mutableCmd.push_back('\0');
  PROCESS_INFORMATION pi{};
  const BOOL spawned = CreateProcessA(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                      nullptr, nullptr, &si, &pi);
  CloseHandle(inR);
  if (nul) CloseHandle(nul);
  if (!spawned) {
    CloseHandle(inW);
    return false;
  }
  CloseHandle(pi.hThread);
  pipe.writeHandle = inW;
  pipe.process = pi.hProcess;
  pipe.ok = true;
  return true;
#else
  int fds[2];
  if (::pipe(fds) != 0) return false;
  std::signal(SIGPIPE, SIG_IGN);   // a dead ffmpeg reads as a failed write
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[0], STDIN_FILENO);
    const int nul = open("/dev/null", O_WRONLY);
    if (nul >= 0) {
      dup2(nul, STDOUT_FILENO);
      dup2(nul, STDERR_FILENO);
    }
    close(fds[0]);
    close(fds[1]);
    std::vector<std::string> all{exe};
    all.insert(all.end(), args.begin(), args.end());
    std::vector<char*> argv;
    for (std::string& s : all) argv.push_back(s.data());
    argv.push_back(nullptr);
    if (exe.find('/') != std::string::npos)
      execv(exe.c_str(), argv.data());
    else
      execvp(exe.c_str(), argv.data());
    _exit(127);
  }
  close(fds[0]);
  if (pid < 0) {
    close(fds[1]);
    return false;
  }
  pipe.writeFd = fds[1];
  pipe.pid = pid;
  pipe.ok = true;
  return true;
#endif
}

} // namespace

// Render Animation: a video of the render camera over the whole 3D timeline
// (every frame, posed and camera-keyed as it goes). MP4 through Media Foundation
// on Windows or MediaCodec on Android, else ffmpeg (beside the executable or in the PATH); AVI through
// ffmpeg, else uncompressed.
// ffmpeg is external free software (LGPL/GPL; its libx264 and native mpeg4
// encoders are free software whose licenses permit distribution): it is only
// invoked as a separate process, never linked nor distributed with the app.
std::string Model3dView::renderAnimationVideo(const std::string& path, bool askedOverwrite)
{
  if (m_closing) return "Render Animation: the view is closing";
  if (!askedOverwrite && !confirmOverwrite(path)) return "Render Animation cancelled";
  m_renderingVideo = true;
  m_videoCancel = false;
  m_videoProgress = 0;
  struct VideoGuard {
    Model3dView* v;
    ~VideoGuard()
    {
      v->m_renderingVideo = false;
      v->m_videoProgress = -1;
      v->invalidate();
    }
  } videoGuard{this};
  const auto pumpUi = [&]() {
    // let the progress bar paint (and Esc cancel) between frames
    if (!App::instance() || !App::instance()->isGui()) return;
    if (ui::Manager* man = ui::Manager::getDefault()) {
      man->generateMessages();
      man->dispatchMessages();
    }
  };
  doc::Sprite* spr = m_doc->sprite();
  const int nf = std::max(1, m_ed.frameCount());   // every frame of the 3D timeline
  int ms = int(spr->frameDuration(doc::frame_t(0)));
  if (ms < 1) ms = 83;   // the new-model default (12 fps)
  // the animation's own frame rate: a frame keeps it as whole milliseconds (24 fps: 42 ms),
  // so the rate is the nearest whole number, not 1000 / ms
  const int fpsNum = std::max(1, int(std::lround(1000.0 / ms))), fpsDen = 1;
  const std::string cam = m_ed.renderCameraName();
  // the audio timeline, mixed over the length of the video
  std::vector<float> sound;
  if (m_ed.hasAudio()) sound = model3d::mixRange(m_ed.model().audio, m_ed.pcmLookup(), fpsNum, double(nf) / fpsNum);
  const std::vector<float>* soundPtr = sound.empty() ? nullptr : &sound;

  int W = 0, H = 0;
  auto frameAt = [&](int i, std::vector<uint32_t>& px) {
    if (m_videoCancel) return false;
    m_videoProgress = nf > 0 ? double(i) / nf : 0;
    const int f = i + 1;
    std::vector<uint32_t> tex;
    int tw = 0, th = 0;
    spriteTexture(f - 1, tex, tw, th);
    const model3d::Texture t{tex.data(), tw, th};
    const std::vector<model3d::Editor::MaterialTexture> matPx = materialPixels(f - 1, f);
    const std::vector<model3d::Texture> matTex = m_ed.materialTextures(matPx);
    int w = 0, h = 0;
    std::vector<uint32_t> img = m_ed.renderFrame(f, false, &t, w, h, 0, 0, &matTex);
    if (w <= 0 || h <= 0) return false;
    if (i == 0) {
      W = w;
      H = h;
      px = std::move(img);
    }
    else if (w == W && h == H) {
      px = std::move(img);
    }
    else {
      px.assign(size_t(W) * H, 0);   // anchor any other size at the top-left
      for (int y = 0; y < std::min(h, H); ++y)
        std::memcpy(&px[size_t(y) * W], &img[size_t(y) * w], size_t(std::min(w, W)) * 4);
    }
    m_videoProgress = nf > 0 ? double(i + 1) / nf : 1;
    invalidate();
    pumpUi();
    return !m_videoCancel;
  };
  {
    std::vector<uint32_t> first;
    if (!frameAt(0, first) || W <= 0 || H <= 0)
      return m_videoCancel ? "Render Animation cancelled" : "Render Animation: nothing was rendered";
  }

  auto done = [&](const std::string& file, const std::string& kind) {
    return "Rendered animation video (" + kind + ") " + file + ": " + std::to_string(W) + "x" +
           std::to_string(H) + ", " + std::to_string(nf) + " frame(s) through " +
           (cam.empty() ? std::string("the 3D view") : cam) + (soundPtr ? ", with sound" : "");
  };
  auto writeFallbackAvi = [&](const std::string& aviPath) {
    if (!confirmOverwrite(aviPath)) return std::string("Render Animation cancelled");
    std::string error;
    if (model3d::writeAvi(aviPath, W, H, fpsNum, fpsDen, nf, frameAt, error, soundPtr))
      return done(aviPath, "avi, uncompressed (ffmpeg not available)");
    return m_videoCancel ? std::string("Render Animation cancelled") : "Render Animation failed: " + error;
  };
  auto aviPathOf = [&](const std::string& p) {
    const std::string ext = extOfLower(p);
    if (ext.empty()) return p + ".avi";
    return p.substr(0, p.size() - ext.size()) + ".avi";
  };

  // encode through ffmpeg (the chosen format is honored: an .mp4 request
  // never silently becomes an .avi file; see the end of this function)
  auto tryFfmpeg = [&](const std::string& outPath, bool mp4Container) -> std::string {
    const std::string sizeArg = std::to_string(W) + "x" + std::to_string(H);
    const std::string rateArg = std::to_string(fpsNum) + "/" + std::to_string(fpsDen);
    // the sound goes to ffmpeg as a WAV file beside the video, removed at the end
    const std::string wavPath = outPath + ".sound.wav";
    struct WavGuard {
      std::string path;
      ~WavGuard()
      {
        if (!path.empty()) std::remove(path.c_str());
      }
    } wavGuard;
    if (soundPtr && writeBytes(wavPath, model3d::encodeWav(*soundPtr))) wavGuard.path = wavPath;
    for (const char* encoder : {"libx264", "mpeg4"}) {
      for (const std::string& exe : ffmpegCandidates()) {
        FfmpegPipe pipe;
        std::vector<std::string> args = {"-y", "-hide_banner", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt",
                                         "rgba", "-s", sizeArg, "-r", rateArg, "-i", "-"};
        if (!wavGuard.path.empty()) {
          for (const char* a : {"-i", wavGuard.path.c_str(), "-map", "0:v", "-map", "1:a", "-c:a"}) args.push_back(a);
          args.push_back(mp4Container ? "aac" : "pcm_s16le");
          if (mp4Container) {
            args.push_back("-b:a");
            args.push_back("192k");
          }
        }
        else
          args.push_back("-an");
        for (const char* a : {"-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-c:v"}) args.push_back(a);
        args.push_back(encoder);
        args.push_back("-pix_fmt");
        args.push_back("yuv420p");
        if (std::string(encoder) == "libx264") {
          args.push_back("-profile:v");
          args.push_back("high");   // the profile web players and YouTube expect
        }
        if (mp4Container) {
          args.push_back("-movflags");
          args.push_back("+faststart");   // the moov atom first: web playback starts at once
        }
        args.push_back(outPath);
        if (!startFfmpeg(exe, args, pipe)) continue;
        std::vector<uint32_t> px;
        bool wrote = true;
        for (int i = 0; i < nf && wrote; ++i)
          wrote = frameAt(i, px) && pipe.writeAll(px.data(), size_t(W) * H * 4);
        if (m_videoCancel) {
          pipe.abandon();
          std::remove(outPath.c_str());
          return "";
        }
        if (wrote && pipe.finish())
          return done(outPath, std::string(mp4Container ? "mp4, " : "avi, ") + encoder);
        pipe.abandon();
        std::remove(outPath.c_str());   // a partial file from the failed attempt
      }
    }
    return "";
  };

  if (extOfLower(path) == ".avi") {
    // a real codec in the AVI container when ffmpeg is around (players and
    // YouTube reject the raw frames), else the program's own uncompressed AVI
    if (std::string r = tryFfmpeg(path, false); !r.empty() || m_videoCancel)
      return m_videoCancel ? std::string("Render Animation cancelled") : r;
    return writeFallbackAvi(path);
  }

  if (extOfLower(path) == ".ase" || extOfLower(path) == ".aseprite") {
    // the timeline as .ase frames: a rendered sprite, saved to the chosen file
    std::vector<std::vector<uint32_t>> imgs;
    imgs.reserve(size_t(nf));
    for (int i = 0; i < nf; ++i) {
      std::vector<uint32_t> px;
      if (!frameAt(i, px))
        return m_videoCancel ? std::string("Render Animation cancelled")
                             : "Render Animation failed: rendering frame " + std::to_string(i + 1);
      imgs.push_back(std::move(px));
    }
    if (m_videoCancel) return "Render Animation cancelled";
    std::unique_ptr<doc::Sprite> out(doc::Sprite::createBasicSprite(doc::IMAGE_RGB, W, H, 256));
    out->setTotalFrames(doc::frame_t(imgs.size()));
    doc::LayerImage* layer = static_cast<doc::LayerImage*>(out->folder()->getFirstLayer());
    layer->setName("Render");
    for (size_t i = 0; i < imgs.size(); ++i) {
      doc::ImageRef image;
      if (i == 0)
        image = layer->cel(doc::frame_t(0))->imageRef();
      else {
        image.reset(doc::Image::create(doc::IMAGE_RGB, W, H));
        layer->addCel(std::make_shared<doc::Cel>(doc::frame_t(i), image));
      }
      for (int y = 0; y < H; ++y)
        std::memcpy(image->getPixelAddress(0, y), &imgs[i][size_t(y) * W], size_t(W) * 4);
      const int di = std::min(int(i), std::max(0, int(spr->totalFrames()) - 1));
      int dur = spr->frameDuration(doc::frame_t(di));
      out->setFrameDuration(doc::frame_t(i), dur >= 1 ? dur : ms);
    }
    Document* doc = new Document(out.get());
    out.release();
    doc->setFilename(path);
    doc->setContext(UIContext::instance());
    struct SaveCtx : app::Context {
      doc::Site site;
    protected:
      void onGetActiveSite(doc::Site* s) const override { *s = site; }
    };
    SaveCtx saveCtx;
    saveCtx.site.document(doc);
    saveCtx.site.sprite(doc->sprite());
    if (Command* cmd = CommandsModule::instance()->getCommandByName(CommandId::SaveFileAs)) {
      Params p;
      p.set("filename", path.c_str());
      saveCtx.executeCommand(cmd, p);
    }
    return done(path, "aseprite frames");
  }

  // MP4: Windows (Media Foundation) and Android (MediaCodec) encode H.264 themselves, else ffmpeg
  std::string mfError;
  if (extOfLower(path) == ".mp4") {
    if (model3d::writeMp4(path, W, H, fpsNum, fpsDen, nf, frameAt, mfError, soundPtr))
      return done(path, "mp4, H.264");
    if (m_videoCancel) return "Render Animation cancelled";
  }
  if (std::string r = tryFfmpeg(path, true); !r.empty() || m_videoCancel)
    return m_videoCancel ? std::string("Render Animation cancelled") : r;
  if (extOfLower(path).empty())   // no format chosen (scripts): the AVI fallback
    return writeFallbackAvi(aviPathOf(path));
  // an explicit format was chosen and could not be written: say so
  // instead of silently producing a file with another format's name
#if defined(_WIN32) || defined(ANDROID)
  return "Render Animation: MP4 failed: " + mfError + "; nothing was written (choose AVI or .ase instead)";
#else
  return "Render Animation: MP4 needs FFmpeg (free software) beside the program or in the PATH; "
         "nothing was written (choose AVI or .ase to export without it)";
#endif
}

void Model3dView::renderTo(const std::string& mode, int cols, int rows)
{
  if (m_closing) return;
  if (mode == "animation") {
    // the whole 3D timeline as a video through the render camera
    if (!App::instance() || !App::instance()->isGui()) {
      m_ed.say("Render Animation: it saves a video file (scripts: renderanim|<path>)");
      return;
    }
    std::string name = m_doc->name();
    const size_t dot = name.rfind('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
    const std::string cam = m_ed.renderCameraName();
    name += "-" + (cam.empty() ? std::string("view") : cam) + ".mp4";
    std::string path = app::show_file_selector(app::m3d::tr("Render Animation"), name, "mp4,avi,ase",
                                                FileSelectorType::Save);
    if (path.empty()) return;
    // the selector asks about an existing file (it adds the extension too)
    const bool asked = !extOfLower(path).empty();
    if (!asked) path += ".mp4";
    m_ed.say(renderAnimationVideo(path, asked));
    invalidate();
    return;
  }
  doc::Sprite* spr = m_doc->sprite();
  const bool sheet = mode == "frames";   // every frame of the 3D timeline, in a grid
  const int nf = std::max(1, sheet ? m_ed.frameCount() : int(spr->totalFrames()));
  const bool current = mode == "image";
  const bool turntable = mode == "turntable";
  std::vector<int> frames;
  if (current)
    frames.push_back(std::max(1, m_ed.frame()));
  else if (turntable)
    frames.assign(24, std::max(1, m_ed.frame()));   // one full orbit, 24 steps of 15 degrees
  else
    for (int f = 1; f <= nf; ++f) frames.push_back(f);
  if (sheet) {
    int w = 0, h = 0;
    m_ed.renderFrame(1, false, nullptr, w, h);   // the size of a frame (the render region may crop it)
    if (cols <= 0 && rows <= 0 && App::instance() && App::instance()->isGui()) {
      if (!askSheet(nf, w, h, cols, rows)) return;
    }
    else
      fitSheet(nf, cols, rows);
    const int64_t sw = int64_t(cols) * w, sh = int64_t(rows) * h;
    if (sw > 65535 || sh > 65535 || sw * sh > int64_t(16384) * 16384) {
      m_ed.say("The sprite sheet is too big: use a smaller render size");
      invalidate();
      return;
    }
  }
  std::set<int> keys;
  if (mode == "keyframes") {
    for (int f : m_ed.renderKeyFrames()) keys.insert(f);
    keys.insert(1);
  }
  std::vector<std::vector<uint32_t>> imgs;
  int W = 0, H = 0;
  int ttStep = 0;
  for (int f : frames) {
    if (mode == "keyframes" && !keys.count(f) && !imgs.empty()) {
      imgs.push_back(imgs.back());
      continue;
    }
    std::vector<uint32_t> tex;
    int tw = 0, th = 0;
    spriteTexture(f - 1, tex, tw, th);
    const model3d::Texture t{tex.data(), tw, th};
    // the materials' textures of that frame
    const std::vector<model3d::Editor::MaterialTexture> matPx = materialPixels(f - 1, f);
    const std::vector<model3d::Texture> matTex = m_ed.materialTextures(matPx);
    int w = 0, h = 0;
    std::vector<uint32_t> img = turntable ? m_ed.renderTurntableFrame(ttStep++, int(frames.size()), &t, w, h, &matTex)
                                          : m_ed.renderFrame(f, current, &t, w, h, 0, 0, &matTex);
    if (imgs.empty()) {
      W = w;
      H = h;
    }
    if (w != W || h != H) img.assign(size_t(W) * H, 0);
    imgs.push_back(std::move(img));
  }
  if (imgs.empty() || W <= 0 || H <= 0) return;

  std::unique_ptr<doc::Sprite> out(sheet ? doc::Sprite::createBasicSprite(doc::IMAGE_RGB, W * cols, H * rows, 256)
                                         : doc::Sprite::createBasicSprite(doc::IMAGE_RGB, W, H, 256));
  out->setTotalFrames(doc::frame_t(sheet ? 1 : imgs.size()));
  doc::LayerImage* layer = static_cast<doc::LayerImage*>(out->folder()->getFirstLayer());
  layer->setName("Render");
  for (size_t i = 0; i < imgs.size(); ++i) {
    if (sheet) {
      // left to right, then top to bottom
      const doc::ImageRef image = layer->cel(doc::frame_t(0))->imageRef();
      const int x = int(i) % cols * W, top = int(i) / cols * H;
      for (int y = 0; y < H; ++y)
        std::memcpy(image->getPixelAddress(x, top + y), &imgs[i][size_t(y) * W], size_t(W) * 4);
      continue;
    }
    doc::ImageRef image;
    if (i == 0)
      image = layer->cel(doc::frame_t(0))->imageRef();
    else {
      image.reset(doc::Image::create(doc::IMAGE_RGB, W, H));
      layer->addCel(std::make_shared<doc::Cel>(doc::frame_t(i), image));
    }
    for (int y = 0; y < H; ++y)
      std::memcpy(image->getPixelAddress(0, y), &imgs[i][size_t(y) * W], size_t(W) * 4);
    if (!current)
      out->setFrameDuration(doc::frame_t(i), spr->frameDuration(doc::frame_t(frames[i] - 1)));
  }
  std::string name = m_doc->name();
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  const std::string cam = turntable ? std::string("turntable") : m_ed.renderCameraName();
  name += "-" + (cam.empty() ? std::string("view") : cam) + (current || turntable ? "" : sheet ? "-sheet" : "-anim");
  Document* doc = new Document(out.get());
  out.release();
  doc->setFilename(name);
  doc->setContext(UIContext::instance());
  m_ed.say(std::string(current ? "Captured frame " + std::to_string(frames[0]) : std::to_string(imgs.size()) + " frame(s) rendered") +
           " through " + (cam.empty() ? std::string("the 3D view") : cam) + " into " + name +
           (sheet ? " (" + std::to_string(cols) + " x " + std::to_string(rows) + ")" : ""));
  invalidate();
}

void Model3dView::uvViewClosed(Model3dUvView* view)
{
  if (m_uvView != view) return;
  m_uvView = nullptr;
  m_ed.uvShown = false;
  invalidate();
}

// during a drag: only the drawings (no outliner rebuild nor settings saved on each move)
void Model3dView::dragChanged()
{
  invalidate();
  if (m_uvView) m_uvView->invalidate();
  if (m_camView) m_camView->invalidate();
}

void Model3dView::viewsChanged()
{
  invalidate();
  if (m_uvView) m_uvView->invalidate();
  if (m_olView) m_olView->refresh();
  if (m_camView) m_camView->invalidate();
  saveSettings();
}

void Model3dView::unwatchPixels()
{
  if (!m_watching) return;
  m_watching = false;
  m_doc->removeObserver(&m_pixelsWatch);
}

Model3dView::~Model3dView()
{
  try {
  unwatchPixels();
  closePanels();
  if (m_boundView && UIContext::instance()) {
    UIContext* ctx = UIContext::instance();
    const bool docAlive = m_doc &&
                          std::find(ctx->documents().begin(), ctx->documents().end(), m_doc) != ctx->documents().end();
    if (docAlive) {
      if (ctx->activeView() == m_boundView) ctx->setActiveView(nullptr);
      delete m_boundView;
    }
    m_boundView = nullptr;
  }
  saveSettings();
  m_timer.stop();
  UIContext::instance()->documents().removeObserver(this);
  g_views.erase(std::remove(g_views.begin(), g_views.end(), this), g_views.end());
  if (m_surface)
    m_surface->dispose();
  }
  catch (...) {
    // a destructor must not throw (it would terminate during teardown)
  }
}

Document* Model3dView::undoDocument(Document* active, bool redo)
{
  if (!active) return active;
  Document* model = active->textureOwner() ? active->textureOwner() : active;
  Model3dView* view = find(model);
  if (!view || !view->is3dContextActive()) return active;
  Document* best = nullptr;
  uint64_t bestStamp = 0;
  auto consider = [&](Document* d) {
    DocumentUndo* u = d->undoHistory();
    if (redo ? !u->canRedo() : !u->canUndo()) return;
    const uint64_t s = redo ? u->nextRedoStamp() : u->nextUndoStamp();
    if (!best || (redo ? s < bestStamp : s > bestStamp)) {
      best = d;
      bestStamp = s;
    }
  };
  consider(model);
  for (doc::Document* d : UIContext::instance()->documents())
    if (static_cast<Document*>(d)->textureOwner() == model) consider(static_cast<Document*>(d));
  return best ? best : active;
}

Model3dView* Model3dView::find(Document* document)
{
  for (Model3dView* v : g_views)
    if (v->m_doc == document && !v->m_closing) return v;
  return nullptr;
}

bool Model3dView::blocksDefaultModel2d(doc::Document* document)
{
  auto* doc = static_cast<Document*>(document);
  if (!doc) return false;
  Model3dView* v = find(doc);
  if (!v) return false;
  // Default gray material: no real material assigned.
  return v->editor().activeMaterial() < 1;
}

// The sprite of a new 3D model is its default gray material, not a texture: its 2D
// editor is kept in memory as this view's bound view, so no second tab opens for it.
void Model3dView::hideDocumentView()
{
  if (m_boundView || m_closing) return;
  DocumentView* dv = UIContext::instance()->getFirstDocumentView(m_doc);
  if (!dv) return;
  if (Workspace* ws = App::instance()->workspace()) ws->removeView(dv);
  dv->setEmbedded(true);
  m_boundView = dv;
}

Model3dView* Model3dView::show(Document* document)
{
  MainWindow* win = App::instance()->mainWindow();
  if (!win || !document) return nullptr;
  Workspace* ws = win->getWorkspace();
  Model3dView* view = find(document);
  if (!view) {
    view = new Model3dView(document);
    ws->addView(view);
  }
  win->getTabsBar()->selectTab(view);
  if (ws->activeView() != view)
    ws->setActiveView(view);
  view->requestFocus();
  return view;
}

WorkspaceView* Model3dView::cloneWorkspaceView()
{
  return new Model3dView(m_doc);
}

void Model3dView::onClonedFrom(WorkspaceView* from)
{
  // the copy starts looking from the same place, at the same frame
  if (auto* src = dynamic_cast<Model3dView*>(from)) {
    m_ed.view() = src->m_ed.view();
    m_ed.setFrame(src->m_ed.frame());
  }
  invalidate();
}

std::string Model3dView::getTabText()
{
  return m_doc ? m_doc->name() + " (3D)" : std::string("(3D)");
}

TabIcon Model3dView::getTabIcon()
{
  return TabIcon::NONE;
}

void Model3dView::onWorkspaceViewSelected()
{
  try {
    onWorkspaceViewSelectedImpl();
  }
  catch (...) {
    // switching to this view must not take the program down
  }
}

void Model3dView::onWorkspaceViewSelectedImpl()
{
  requestFocus();
  adoptPanels();   // the open panels come with the focus to this project
  syncModel();
  syncTexture(false);
  syncMaterialBoundView();
  invalidate();
}

bool Model3dView::onCloseView(Workspace* workspace, bool quitting)
{
  // a failure while closing (documents, panels, save dialog) must never take
  // the whole program down with it: log it and finish the close best-effort
  try {
    return onCloseViewImpl(workspace, quitting);
  }
  catch (const std::exception& e) {
    m_ed.say(e.what());
  }
  catch (...) {
    m_ed.say("Closing the 3D view failed halfway");
  }
  try {
    m_timer.stop();
    if (workspace) workspace->removeView(this);
    deferDelete();
  }
  catch (...) {
  }
  return true;
}

bool Model3dView::onCloseViewImpl(Workspace* workspace, bool quitting)
{
  // Ask first, tear down after (as DocumentView does): cancelling the close must
  // leave this view fully working (timer, panels and observers intact).
  m_closing = true;

  // The model's sprite has no 2D tab: this view owns its lifecycle. Ask to save and
  // destroy the document here, as DocumentView does. Otherwise the document stays
  // modified and Exit cannot quit the program. The bound editor goes first: deleting it
  // after the document would disconnect already destroyed observers.
  if (m_boundView && m_doc) {
    UIContext* ctx = UIContext::instance();
    m3dtex::flushAll(m_doc);
    try {
      bool tryAgain = true;
      while (tryAgain) {
        tryAgain = false;
        if (!m_doc->isModified())
          break;
        const int ret = Alert::show("Warning"
                                    "<<Saving changes to the sprite"
                                    "<<\"%s\" before %s?"
                                    "||&Save||Do&n't Save||&Cancel",
                                    m_doc->name().c_str(), quitting ? "quitting" : "closing");
        if (ret == 2) {
          // don't save
          break;
        }
        if (ret != 1) {
          m_closing = false;
          return false;   // cancel
        }
        // save
        if (ctx) {
          ctx->setActiveView(m_boundView);
          ctx->updateFlags();
          if (Command* cmd = CommandsModule::instance()->getCommandByName(CommandId::SaveFile))
            ctx->executeCommand(cmd);
        }
        tryAgain = m_doc->isModified();
      }
    }
    catch (const std::exception& e) {
      m_ed.say(e.what());
      m_closing = false;
      return false;
    }

    m_timer.stop();
    unwatchPixels();
    closePanels();   // before the document goes away
    dropMatBoundView(true);
    if (UIContext::instance()->activeView() == m_boundView)
      UIContext::instance()->setActiveView(nullptr);
    delete m_boundView;
    m_boundView = nullptr;
    // the tab goes before the document: removing it updates the tabs, which
    // still asks this view for its tab text (read from the document)
    if (workspace)
      workspace->removeView(this);
    auto& docs = UIContext::instance()->documents();
    if (std::find(docs.begin(), docs.end(), m_doc) != docs.end()) {
      try {
        DocumentDestroyer destroyer(UIContext::instance(), m_doc, 500);
        destroyer.destroyDocument();
      }
      catch (const std::exception& e) {
        m_ed.say(e.what());
      }
    }
    m_doc = nullptr;   // destroyed above: nothing may read it through this view
    deferDelete();
    return true;
  }
  else {
    // A normal DocumentView tab owns the document lifecycle.
    m_timer.stop();
    unwatchPixels();
    closePanels();
    dropMatBoundView(true);
    if (UIContext::instance()->activeView() == m_boundView)
      UIContext::instance()->setActiveView(nullptr);
    delete m_boundView;
    m_boundView = nullptr;
  }

  workspace->removeView(this);
  deferDelete();
  return true;
}

void Model3dView::onTabPopup(Workspace* workspace)
{
  Menu* menu = AppMenus::instance()->getTabPopupMenu();
  if (menu)
    menu->showPopup(ui::get_mouse_position());
}

DocumentView* Model3dView::materialBoundViewForActiveMaterial()
{
  if (m_closing || m_syncingMatBound) return nullptr;
  const int mat = m_ed.activeMaterial();
  const auto& mats = m_ed.model().materials;
  if (mat < 1 || mat > int(mats.size())) {
    // no real material -> no material sprite bound view
    return nullptr;
  }
  const std::string key = mats[size_t(mat - 1)].sprite;
  if (key.empty()) return nullptr;

  // If a real (non-embedded) tab is open for this texture sprite, use it.
  if (app::Document* texDoc = m3dtex::openDoc(m_doc, key)) {
    if (DocumentView* dv = UIContext::instance()->getFirstDocumentView(texDoc)) {
      if (!dv->isEmbedded()) {
        m_matBoundKey = key;
        return dv;
      }
    }
  }

  // Reuse our hidden embedded view if it matches.
  if (m_matBoundView && m_matBoundKey == key) {
    app::Document* dvDoc = m_matBoundView->document();
    if (dvDoc && dvDoc->textureOwner() == m_doc && dvDoc->textureKey() == key)
      return m_matBoundView;
    delete m_matBoundView;
    m_matBoundView = nullptr;
    m_matBoundKey.clear();
  }

  // Ensure the texture document exists (decode/cache).
  app::Document* texDoc = m3dtex::openDoc(m_doc, key);
  std::string name = m_doc->name();
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  const std::string title = name + " - " + mats[size_t(mat - 1)].name;

  DocumentView* dv = nullptr;
  if (!texDoc) {
    const auto& sprites = m_doc->sprite()->materialSprites();
    if (sprites.find(key) == sprites.end()) {
      // Material has a sprite key but bytes were never created (e.g. newly created material).
      const model3d::Material& mt = mats[size_t(mat - 1)];
      const int w = mt.texW > 0 ? mt.texW : std::max(1, m_doc->sprite()->width());
      const int h = mt.texH > 0 ? mt.texH : std::max(1, m_doc->sprite()->height());
      auto ch = [](double v) { return uint32_t(std::clamp(int(std::lround(v * 255)), 0, 255)); };
      const uint32_t rgba = ch(mt.color[0]) | (ch(mt.color[1]) << 8) | (ch(mt.color[2]) << 16) | (ch(mt.color[3]) << 24);
      std::unique_ptr<app::Document> td = m3dtex::make(w, h, 1, rgba, mt.name);
      const std::string bytes = m3dtex::encode(td.get());
      if (!bytes.empty()) {
        // Store directly (avoid locks/transactions during tick/sync).
        m_doc->sprite()->setMaterialSprite(key, bytes);
      }
    }
    // Creates doc + tab; edit(activate=false) restores previous active view.
    m_syncingMatBound = true;
    texDoc = m3dtex::edit(m_doc, key, title, false);
    m_syncingMatBound = false;
    if (!texDoc) return nullptr;
    dv = UIContext::instance()->getFirstDocumentView(texDoc);
  }
  else {
    dv = UIContext::instance()->getFirstDocumentView(texDoc);
    if (!dv) {
      // Doc exists in context but no workspace view (we may have removed it before).
      // Create a fresh DocumentView manually (embedded, no tab).
      dv = new DocumentView(texDoc, DocumentView::Normal,
                            App::instance()->mainWindow()->getPreviewEditor());
      dv->setEmbedded(true);
      // Do not add to workspace; it's used as a hidden bound view.
      m_matBoundView = dv;
      m_matBoundKey = key;
      return m_matBoundView;
    }
  }

  if (!dv) return nullptr;
  if (!dv->isEmbedded()) {
    // Hide the tab: keep as embedded bound view.
    if (Workspace* ws = App::instance()->workspace()) ws->removeView(dv);
    dv->setEmbedded(true);
  }

  if (m_matBoundView && m_matBoundView != dv)
    delete m_matBoundView;
  m_matBoundView = dv;
  m_matBoundKey = key;
  return m_matBoundView;
}


bool Model3dView::is3dContextActive() const
{
  if (m_closing) return false;
  UIContext* ctx = UIContext::instance();
  if (!ctx) return false;
  if (ctx->activeDocument() == m_doc) return true;
  if (Workspace* ws = App::instance() ? App::instance()->workspace() : nullptr)
    return ws->activeView() == const_cast<Model3dView*>(this);
  return false;
}
void Model3dView::syncMaterialBoundView()
{
  if (m_closing) return;
  // Only meaningful when this 3D view is the active workspace view.
  Workspace* ws = App::instance() ? App::instance()->workspace() : nullptr;
  if (!ws || ws->activeView() != this) return;
  DocumentView* dv = boundDocumentView();
  if (!dv) return;
  UIContext* ctx = UIContext::instance();
  if (!ctx) return;
  // Update timeline/editor to follow the bound view.
  // Do not skip when activeView() already resolves to dv: the timeline may still need sync.
  ctx->setActiveView(dv);

  // For materials that use a model sprite layer (no own sprite), select that layer.
  const int mat = m_ed.activeMaterial();
  const auto& mats = m_ed.model().materials;
  if (mat >= 1 && mat <= int(mats.size())) {
    const model3d::Material& mt = mats[size_t(mat - 1)];
    if (mt.sprite.empty() && !mt.texture.empty()) {
      if (doc::Layer* layer = layerNamed(mt.texture)) {
        if (dv->editor() && dv->editor()->layer() != layer)
          dv->editor()->setLayer(layer);
      }
    }
  }
}

DocumentView* Model3dView::boundDocumentView()
{
  if (m_closing) return nullptr;
  // When a real material with its own sprite is active, bind to that sprite's 2D editor
  // (even if no tab is open) so the 2D timeline/canvas edits the material sprite.
  if (DocumentView* mv = materialBoundViewForActiveMaterial())
    return mv;
  return m_boundView ? m_boundView : UIContext::instance()->getFirstDocumentView(m_doc);
}

void Model3dView::onRemoveDocument(doc::Document* doc)
{
  if (doc == m_doc) close();
}

void Model3dView::dropMatBoundView(bool destroyDoc)
{
  DocumentView* dv = m_matBoundView;
  if (!dv) return;
  m_matBoundView = nullptr;
  m_matBoundKey.clear();
  app::Document* td = dv->document();
  UIContext* ctx = UIContext::instance();
  auto alive = [&](app::Document* d) {
    return d && ctx && std::find(ctx->documents().begin(), ctx->documents().end(), d) != ctx->documents().end();
  };
  if (!alive(td)) return;   // both already gone: leaking the view beats touching freed documents
  if (alive(m_doc) && td->textureOwner() == m_doc) {
    m3dtex::flush(td);
    // move the program's active editor off it first (timeline/preview keep its Editor,
    // which would dangle after the delete)
    if (DocumentView* mv = m_boundView ? m_boundView : ctx->getFirstDocumentView(m_doc))
      ctx->setActiveView(mv);
    delete dv;
    if (destroyDoc) {
      try {
        DocumentDestroyer(ctx, td, 500).destroyDocument();
      }
      catch (...) {
      }
    }
  }
  else
    delete dv;
}

void Model3dView::close()
{
  try {
    closeImpl();
  }
  catch (...) {
    // closing must not take the program down (see onCloseView)
    try {
      if (MainWindow* win = App::instance()->mainWindow())
        win->getWorkspace()->removeView(this);
      deferDelete();
    }
    catch (...) {
    }
  }
}

void Model3dView::closeImpl()
{
  if (m_closing) return;
  m_closing = true;
  m_timer.stop();
  unwatchPixels();
  closePanels();
  dropMatBoundView(false);
  // the model's 2D editor has no tab: it goes with this view, not with the document
  if (UIContext::instance()->activeView() == m_boundView)
    UIContext::instance()->setActiveView(nullptr);
  delete m_boundView;
  m_boundView = nullptr;
  if (MainWindow* win = App::instance()->mainWindow())
    win->getWorkspace()->removeView(this);
  deferDelete();
}

int Model3dView::currentFrame() const
{
  UIContext* ctx = UIContext::instance();
  if (is3dContextActive()) {
    const doc::Site site = ctx->activeSite();
    return int(site.frame());
  }
  return m_texFrame >= 0 ? m_texFrame : 0;
}

void Model3dView::setFps(int fps)
{
  if (m_closing || fps < 1) return;
  UIContext* ctx = UIContext::instance();
  if (!is3dContextActive()) {
    m_ed.say("Select the 3D view tab first");
    return;
  }
  try {
    ContextWriter writer(ctx, 500);
    Transaction transaction(writer.context(), app::m3d::tr("Frame Rate"), ModifyDocument);
    doc::Sprite* spr = m_doc->sprite();
    m_doc->getApi(transaction).setFrameRangeDuration(spr, doc::frame_t(0), spr->lastFrame(),
                                                     int(std::lround(1000.0 / fps)));
    transaction.commit();
  }
  catch (const std::exception& e) {
    m_ed.say(std::string("The frame rate could not be changed: ") + e.what());
  }
}

int Model3dView::ensureFrames(int n)
{
  // 3D animation length is independent from the sprite's 2D timeline.
  if (m_closing || n <= 0) return 0;
  model3d::Mesh m = m_ed.model();
  const int before = m.anim.frames > 0 ? m.anim.frames : m_ed.spriteFrames;
  if (n <= before) return 0;
  m.anim.frames = n;
  try {
    ContextWriter writer(UIContext::instance(), 500);
    Transaction transaction(writer.context(), app::m3d::tr("New 3D Frames"), ModifyDocument);
    transaction.execute(new cmd::SetModel3d(m_doc->sprite(), model3d::serialize(m)));
    transaction.commit();
  }
  catch (const std::exception& e) {
    m_ed.say(std::string("The 3D frames could not be added: ") + e.what());
    return 0;
  }
  return n - before;
}

bool Model3dView::frameCommand(const std::string& what)
{
  if (m_closing) return false;
  UIContext* ctx = UIContext::instance();
  if (!is3dContextActive()) {
    m_ed.say("Select the 3D view tab first");
    return false;
  }

  // "link" links texture cels in the sprite (a sprite operation). New/Remove change
  // the 3D animation's own frame count (separate from the sprite's 2D timeline).
  if (what == "remove" || what == "new") {
    model3d::Mesh m = m_ed.model();
    const int before = m.anim.frames > 0 ? m.anim.frames : m_ed.spriteFrames;
    if (what == "remove" && before <= 1) return false;
    const int after = what == "remove" ? before - 1 : before + 1;
    m.anim.frames = std::max(1, after);
    try {
      ContextWriter writer(ctx, 500);
      Transaction transaction(writer.context(), app::m3d::tr(what == "remove" ? "Remove 3D Frame" : "New 3D Frame"), ModifyDocument);
      transaction.execute(new cmd::SetModel3d(m_doc->sprite(), model3d::serialize(m)));
      transaction.commit();
    }
    catch (const std::exception& e) {
      m_ed.say(std::string("The 3D frame could not be changed: ") + e.what());
      return false;
    }
    m_known = m_doc->sprite()->model3d();
    m_ed.setModelText(m_known);
    if (what == "new") m_ed.setFrame(std::min(after, m_ed.frame() + 1));
    else if (m_ed.frame() > m.anim.frames) m_ed.setFrame(m.anim.frames);
    return true;
  }

  // the texture of the new frame (and of the frames whose texture repeats the one before)
  // is not copied: its cels are linked to the frame before (Link Cels)
  const bool linkAll = what == "link";
  int linked = 0;
  try {
    ContextWriter writer(ctx, 500);
    Transaction transaction(writer.context(), app::m3d::tr("Link Texture Cels"), ModifyDocument);
    DocumentApi api = m_doc->getApi(transaction);
    doc::Sprite* spr = m_doc->sprite();
    std::vector<doc::Layer*> layers;
    spr->getLayersList(layers);
    auto linkTo = [&](doc::LayerImage* layer, doc::frame_t from, doc::frame_t to) {
      api.copyCel(layer, from, layer, to, true);
      ++linked;
    };
    for (doc::Layer* layer : layers) {
      if (!layer->isImage()) continue;
      auto* li = static_cast<doc::LayerImage*>(layer);
      for (doc::frame_t f(1); f < spr->totalFrames(); ++f) {
        const auto prev = li->cel(f - 1);
        const auto cel = li->cel(f);
        if (!prev || (cel && cel->data() == prev->data())) continue;
        // an empty frame, or the same pixels at the same place: linked
        const bool same = cel && cel->x() == prev->x() && cel->y() == prev->y() &&
                          cel->opacity() == prev->opacity() && cel->image()->width() == prev->image()->width() &&
                          cel->image()->height() == prev->image()->height() &&
                          cel->image()->pixelFormat() == prev->image()->pixelFormat() &&
                          doc::count_diff_between_images(cel->image(), prev->image()) == 0;
        if (!cel || same) linkTo(li, f - 1, f);
      }
    }
    if (linkAll && !linked) return false;
    transaction.commit();
  }
  catch (const std::exception& e) {
    m_ed.say(std::string("The frames could not be changed: ") + e.what());
    return false;
  }
  if (linkAll) {
    m_ed.say(std::to_string(linked) + " texture cel(s) linked to the frame before");
    syncTexture(true);
    return true;
  }
  return false;
}

void Model3dView::showSpriteFrame(int f)
{
  if (m_closing) return;
  // key any pending layer-eye flips at the current frame before it changes
  syncMaterialLayers();
  doc::Sprite* spr = m_doc->sprite();
  const int spriteFrame = std::max(1, std::min(int(spr->totalFrames()), f));
  // Keep the sprite editor in range, but the 3D timeline frame is independent.
  if (DocumentView* dv = boundDocumentView())
    if (dv->editor()) dv->editor()->setFrame(doc::frame_t(spriteFrame - 1));
  if (m_uvView) m_uvView->followFrame(spriteFrame - 1);
  m_playMs = 0;
  m_ed.setFrame(f);
  // a frame chosen by hand plays its part of the sound (scrubbing)
  if (!m_ed.playing && m_ed.hasAudio()) {
    const double fps = std::max(1, m_ed.fps);
    m_audioScrub = true;
    m_audioPlays = m_audio.play(m_ed.model().audio, m_ed.pcmLookup(), fps, model3d::frameTime(m_ed.frame(), fps),
                                std::max(0.08, 1.0 / fps));
  }
  syncTexture(false);
  invalidate();
  if (m_uvView) m_uvView->invalidate();
}

// File > Import Sound (the Audio tab): the file goes inside the model
void Model3dView::importSound(const std::string& givenPath)
{
  std::string path = givenPath;
  if (path.empty()) {
    if (!App::instance() || !App::instance()->isGui()) return m_ed.say("Import Sound: give a file (sound <file>)");
    path = app::show_file_selector(app::m3d::tr("Import Sound"), "", model3d::soundExtensions(), FileSelectorType::Open);
    if (path.empty()) return;
  }
  std::string bytes;
  if (!readBytes(path, bytes)) return m_ed.say("Import Sound: " + path + " could not be read");
  m_ed.importSound(base::get_file_name(path), bytes);
}

// the mix of every track over the whole timeline, as a WAV file
std::string Model3dView::exportAudio(const std::string& givenPath)
{
  std::string path = givenPath;
  if (path.empty()) {
    if (!App::instance() || !App::instance()->isGui()) return "Export Audio Mix: give a file";
    std::string name = m_doc->name();
    const size_t dot = name.rfind('.');
    if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
    path = app::show_file_selector(app::m3d::tr("Export Audio Mix"), name + "-audio.wav", "wav", FileSelectorType::Save);
    if (path.empty()) return "";
  }
  const double fps = std::max(1, m_ed.fps);
  // the whole timeline, and the clips that go past its end
  double secs = m_ed.frameCount() / fps;
  for (const model3d::AudioClip& c : m_ed.model().audio.clips)
    secs = std::max(secs, model3d::frameTime(c.start, fps) + c.length);
  if (!writeBytes(path, model3d::encodeWav(m_ed.audioMix(secs)))) {
    m_ed.say("Export Audio Mix: " + path + " could not be written");
    return "";
  }
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.2f", secs);
  m_ed.say("Exported the audio mix (" + std::string(buf) + " s) to " + path);
  return path;
}

// The 3D animation has its own timeline, separate from the sprite's 2D timeline.
void Model3dView::syncFrame()
{
  doc::Sprite* spr = m_doc->sprite();
  m_ed.spriteFrames = int(spr->totalFrames());
  // the frame rate the animation shows: from the first frame's duration
  m_ed.fps = std::max(1, int(std::lround(1000.0 / std::max(1, spr->frameDuration(doc::frame_t(0))))));
  if (m_ed.dragging()) return;
  if (!m_ed.playing && m_audioPlays && !m_audioScrub) {
    m_audio.stop();
    m_audioPlays = false;
  }
  if (m_ed.playing && isVisible() && m_ed.hasAudio()) {
    // with sound, the frame follows the sound card's clock
    const double fps = std::max(1, m_ed.fps);
    const int n = m_ed.frameCount();
    if (!m_audioPlays || m_audioScrub) {
      m_audioScrub = false;
      m_audioPlays = m_audio.play(m_ed.model().audio, m_ed.pcmLookup(), fps, model3d::frameTime(m_ed.frame(), fps));
    }
    if (m_audioPlays) {
      m_ed.playPos = 1 + m_audio.position() * fps;
      if (m_ed.audioShown) invalidate();   // the red line follows the sound
      int f = 1 + int(m_audio.position() * fps);
      if (f > n) {
        // the end of the timeline: again from the first frame
        m_audio.play(m_ed.model().audio, m_ed.pcmLookup(), fps, 0);
        f = 1;
      }
      if (f != m_ed.frame()) {
        m_ed.setFrame(f);
        syncTexture(false);
        invalidate();
        if (m_uvView) m_uvView->invalidate();
      }
      return;
    }
  }
  if (m_ed.playing && isVisible()) {
    const int f = m_ed.frame();
    m_playMs += 40;
    const int dur = std::max(10, spr->frameDuration(doc::frame_t(std::max(0, std::min(int(spr->totalFrames()) - 1, f - 1)))));
    if (m_playMs >= dur) {
      m_playMs = 0;
      m_ed.setFrame(f >= m_ed.frameCount() ? 1 : f + 1);
      syncTexture(false);
      invalidate();
      if (m_uvView) m_uvView->invalidate();
      return;
    }
  }
  // keep the 3D frame inside its own range (it no longer follows the sprite editor frame)
  const int maxF = m_ed.frameCount();
  if (m_ed.frame() > maxF) {
    m_ed.setFrame(maxF);
    syncTexture(false);
    invalidate();
  }
}

void Model3dView::syncModel()
{
  if (m_closing || m_ed.dragging() || m_ed.uvDragging()) return;
  const std::string& text = m_doc->sprite()->model3d();
  if (text != m_known || m_revert) {
    m_revert = false;
    m_known = text;
    m_ed.setModelText(text);
    // Ensure materials with a sprite key have actual sprite bytes.
    const auto& mats = m_ed.model().materials;
    auto& sprites = m_doc->sprite()->materialSprites();
    for (const auto& mt : mats) {
      if (mt.sprite.empty() || sprites.find(mt.sprite) != sprites.end()) continue;
      const int w = mt.texW > 0 ? mt.texW : std::max(1, m_doc->sprite()->width());
      const int h = mt.texH > 0 ? mt.texH : std::max(1, m_doc->sprite()->height());
      auto ch = [](double v) { return uint32_t(std::clamp(int(std::lround(v * 255)), 0, 255)); };
      const uint32_t rgba = ch(mt.color[0]) | (ch(mt.color[1]) << 8) | (ch(mt.color[2]) << 16) | (ch(mt.color[3]) << 24);
      std::unique_ptr<app::Document> td = m3dtex::make(w, h, 1, rgba, mt.name);
      const std::string bytes = m3dtex::encode(td.get());
    }
    invalidate();
    if (m_uvView) m_uvView->invalidate();
    if (m_olView) m_olView->refresh();
  }
  syncMaterialBoundView();
}

void Model3dView::syncTexture(bool force)
{
  if (m_closing) return;
  doc::Sprite* spr = m_doc->sprite();
  const int w = spr->width(), h = spr->height();
  const int frame = std::min(currentFrame(), int(spr->totalFrames()) - 1);
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  render.setBgType(render::BgType::NONE);
  render.renderSprite(img.get(), spr, doc::frame_t(frame));
  std::vector<uint32_t> px(size_t(w) * h);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
  // UV Editing may show one layer alone
  std::vector<uint32_t> uv;
  if (m_uvLayer && !layerTexture(m_uvLayer, frame, uv)) m_uvLayer = 0;   // the layer is gone
  // a texture sprite changed in its tab changes the model's document
  for (doc::Document* d : UIContext::instance()->documents())
    if (static_cast<app::Document*>(d)->textureOwner() == m_doc && static_cast<app::Document*>(d)->isModified())
      m_doc->impossibleToBackToSavedState();
  std::vector<model3d::Editor::MaterialTexture> mats = materialPixels(frame, m_ed.frame());
  if (!force && w == m_texW && h == m_texH && px == m_tex && uv == m_uvTex && mats == m_matPx) return;
  m_matPx = mats;
  m_tex = px;
  m_texW = w;
  m_texH = h;
  m_texFrame = frame;
  m_uvTex = uv;
  m_ed.setTexture(std::move(px), w, h);
  m_ed.setUvTexture(std::move(uv));
  m_ed.setMaterialTextures(std::move(mats));
  invalidate();
  if (m_uvView) m_uvView->invalidate();
}

doc::Layer* Model3dView::layerNamed(const std::string& name) const
{
  if (name.empty()) return nullptr;
  std::function<doc::Layer*(doc::LayerFolder*)> in = [&](doc::LayerFolder* folder) -> doc::Layer* {
    for (doc::Layer* l : folder->getLayersList()) {
      if (l->name() == name) return l;
      if (l->isFolder())
        if (doc::Layer* r = in(static_cast<doc::LayerFolder*>(l))) return r;
    }
    return nullptr;
  };
  return in(m_doc->sprite()->folder());
}

// a new layer named after the material, filled with its base color, becomes its texture
bool Model3dView::newTextureLayer(int mat)
{
  const auto& mats = m_ed.model().materials;
  if (mat < 1 || mat > int(mats.size())) return false;
  UIContext* ctx = UIContext::instance();
  if (!is3dContextActive()) {
    m_ed.say("Select the 3D view tab first");
    return true;
  }
  const model3d::Material mt = mats[size_t(mat - 1)];
  std::string name = mt.name;
  for (int k = 2; layerNamed(name); ++k) name = mt.name + " " + std::to_string(k);
  doc::Layer* made = nullptr;
  try {
    ContextWriter writer(ctx, 500);
    Transaction transaction(writer.context(), app::m3d::tr("New Texture Layer"), ModifyDocument);
    doc::Sprite* spr = m_doc->sprite();
    DocumentApi api = m_doc->getApi(transaction);
    doc::LayerImage* layer = api.newLayer(spr, name);
    auto ch = [](double v) { return std::clamp(int(std::lround(v * 255)), 0, 255); };
    const app::Color c = app::Color::fromRgb(ch(mt.color[0]), ch(mt.color[1]), ch(mt.color[2]), ch(mt.color[3]));
    for (doc::frame_t f(0); f < spr->totalFrames(); ++f) {
      doc::ImageRef img(doc::Image::create(spr->pixelFormat(), spr->width(), spr->height()));
      doc::clear_image(img.get(), color_utils::color_for_image(c, spr->pixelFormat()));
      api.addCel(layer, f, img);
    }
    transaction.commit();
    made = layer;
  }
  catch (const std::exception& e) {
    m_ed.say(e.what());
    return true;
  }
  m_ed.runAction("side:mat.settexture:" + name);
  if (DocumentView* dv = boundDocumentView())
    if (dv->editor()) dv->editor()->setLayer(made);
  if (m_uvView) m_uvView->followLayer(made);
  m_ed.say("New texture layer " + name + " for " + mt.name);
  syncTexture(true);
  return true;
}

// the active material's own texture sprite ("": it has none)
std::string Model3dView::uvSpriteKey() const
{
  const int act = m_ed.activeMaterial();
  const auto& mats = m_ed.model().materials;
  return act >= 1 && act <= int(mats.size()) ? mats[size_t(act - 1)].sprite : std::string();
}

// what UV Editing's Paint mode shows: the active material's own sprite (opened in its tab,
// behind this one), else the model's sprite
Document* Model3dView::uvDocument()
{
  const std::string key = uvSpriteKey();
  m_uvKey = key;
  // no material (the default one) or its tab just closed: nothing to paint
  if (key.empty() || key == m_uvClosedKey) return nullptr;
  const auto& mats = m_ed.model().materials;
  std::string name = m_doc->name();
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  return m3dtex::edit(m_doc, key, name + " - " + mats[size_t(m_ed.activeMaterial() - 1)].name, false);
}

// the frame of the active material's own sprite shown now (0-based)
int Model3dView::uvSpriteFrame() const
{
  const int act = m_ed.activeMaterial();
  return act > 0 ? std::max(0, m_ed.materialArtFrameNow(act) - 1) : 0;
}

// a material's texture sprite is closing: UV Editing goes back to the model's sprite
void Model3dView::textureClosing(Document* doc)
{
  if (!m_uvView || m_uvView->shownDocument() != doc) return;
  m_uvClosedKey = doc->textureKey();
  m_uvView->showDocument(nullptr);
}

// the Material tab: a material's own texture sprite, made, opened in its tab or removed
bool Model3dView::materialSprite(int mat, const std::string& what)
{
  const auto& mats = m_ed.model().materials;
  if (mat < 1 || mat > int(mats.size())) return false;
  const model3d::Material mt = mats[size_t(mat - 1)];
  UIContext* ctx = UIContext::instance();
  std::string name = m_doc->name();
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos && dot > 0) name = name.substr(0, dot);
  if (what == "edit") {
    if (mt.sprite.empty()) return false;
    // Promote our hidden bound view to a real tab when the user explicitly asks to open it.
    if (m_matBoundView && m_matBoundKey == mt.sprite && m_matBoundView->document()) {
      DocumentView* dv = m_matBoundView;
      m_matBoundView = nullptr;
      m_matBoundKey.clear();
      dv->setEmbedded(false);
      if (Workspace* ws = App::instance()->workspace()) {
        ws->addView(dv);
        ws->setActiveView(dv);
      }
      m_ed.say("Texture sprite opened in its own tab: " + mt.name);
      return true;
    }
    if (!m3dtex::edit(m_doc, mt.sprite, name + " - " + mt.name)) {
      m_ed.say("The texture sprite is missing: " + mt.name);
      return true;
    }
    m_ed.say("Texture sprite opened in its own tab: " + mt.name);
    return true;
  }
  if (!is3dContextActive()) {
    m_ed.say("Select the 3D view tab first");
    return true;
  }
  model3d::Mesh mesh;
  if (!model3d::deserialize(m_doc->sprite()->model3d(), mesh) || mat > int(mesh.materials.size())) return false;
  std::string bytes, key;
  if (what == "new") {
    if (!mt.sprite.empty()) return false;
    // the size of its texture (the sprite's when it has none), its base color, one frame
    doc::Sprite* spr = m_doc->sprite();
    const int w = mt.texW > 0 ? mt.texW : spr->width();
    const int h = mt.texH > 0 ? mt.texH : spr->height();
    auto ch = [](double v) { return uint32_t(std::clamp(int(std::lround(v * 255)), 0, 255)); };
    const uint32_t rgba = ch(mt.color[0]) | (ch(mt.color[1]) << 8) | (ch(mt.color[2]) << 16) | (ch(mt.color[3]) << 24);
    std::unique_ptr<app::Document> td = m3dtex::make(w, h, 1, rgba, mt.name);
    bytes = m3dtex::encode(td.get());
    if (bytes.empty()) {
      m_ed.say("The texture sprite could not be made");
      return true;
    }
    key = m3dtex::newKey(m_doc, mt.name);
    mesh.materials[size_t(mat - 1)].sprite = key;
  }
  else if (what == "drop") {
    if (mt.sprite.empty()) return false;
    if (m3dtex::openDoc(m_doc, mt.sprite)) {
      m_ed.say("Close the tab of the texture sprite first");
      return true;
    }
    key = mt.sprite;
    mesh.materials[size_t(mat - 1)].sprite.clear();
    // other materials may share it
    for (const model3d::Material& o : mesh.materials)
      if (o.sprite == key) key.clear();
  }
  else
    return false;
  try {
    ContextWriter writer(ctx, 500);
    Transaction transaction(writer.context(),
                            app::m3d::tr(what == "new" ? "New Texture Sprite" : "Remove Texture Sprite"),
                            ModifyDocument);
    if (!key.empty()) transaction.execute(new cmd::SetMaterialSprite(m_doc->sprite(), key, bytes));
    transaction.execute(new cmd::SetModel3d(m_doc->sprite(), model3d::serialize(mesh)));
    transaction.commit();
  }
  catch (const std::exception& e) {
    m_ed.say(e.what());
    return true;
  }
  syncModel();
  syncTexture(true);
  syncMaterialBoundView();
  m_ed.say(what == "new" ? "New texture sprite (Edit Texture Sprite opens it): " + mt.name
                         : "No texture sprite now: " + mt.name);
  return true;
}

std::vector<model3d::Editor::MaterialTexture> Model3dView::materialPixels(int frame, int animFrame) const
{
  const std::vector<model3d::Material>& mats = m_ed.model().materials;
  std::vector<model3d::Editor::MaterialTexture> out(mats.size());
  const int last = std::max(0, int(m_doc->sprite()->totalFrames()) - 1);
  std::map<std::pair<std::string, int>, size_t> done;   // a layer at a frame is rendered once
  for (size_t i = 0; i < mats.size(); ++i) {
    const model3d::Material& mt = mats[i];
    // a material with its own art timeline shows its frame of art
    const int art = model3d::materialArtFrame(m_ed.model(), int(i) + 1, animFrame,
                                              animFrame == m_ed.frame() ? &m_ed.overrides() : nullptr);
    if (!mt.sprite.empty()) {
      // its own texture sprite: its frames loop along the timeline, an art key picks one
      app::Document* td = m3dtex::current(m_doc, mt.sprite);
      if (!td) continue;
      doc::Sprite* ts = td->sprite();
      const int n = std::max(1, int(ts->totalFrames()));
      const int f = art > 0 ? std::min(n, art) - 1 : std::max(0, animFrame - 1) % n;
      const std::pair<std::string, int> key{"\x01" + mt.sprite, f};
      auto it = done.find(key);
      if (it != done.end()) {
        out[i] = out[it->second];
        continue;
      }
      {
        // the layers keyed at this frame of the animation shown or hidden (put back after)
        std::vector<doc::Layer*> layers;
        ts->getLayersList(layers);
        std::vector<std::pair<doc::Layer*, bool>> was;
        for (doc::Layer* l : layers) {
          const bool want = model3d::materialLayerShown(m_ed.model(), int(i) + 1, l->name(), animFrame, l->isVisible());
          if (want != l->isVisible()) {
            was.push_back({l, l->isVisible()});
            l->setVisible(want);
          }
        }
        spritePixels(ts, f, out[i].px);
        for (const auto& w : was) w.first->setVisible(w.second);
      }
      out[i].w = ts->width();
      out[i].h = ts->height();
      done[key] = i;
      continue;
    }
    const std::string& name = mt.texture;
    if (name.empty()) continue;
    const int f = art > 0 ? std::min(last, art - 1) : frame;
    auto it = done.find({name, f});
    if (it != done.end()) {
      out[i] = out[it->second];
      continue;
    }
    if (doc::Layer* l = layerNamed(name))
      if (layerTexture(l->id(), f, out[i].px)) {
        out[i].w = m_doc->sprite()->width();
        out[i].h = m_doc->sprite()->height();
      }
    done[{name, f}] = i;
  }
  return out;
}

// all the visible layers of a sprite at a frame, as RGBA pixels
void Model3dView::spritePixels(doc::Sprite* spr, int frame, std::vector<uint32_t>& px)
{
  const int w = spr->width(), h = spr->height();
  frame = std::max(0, std::min(frame, int(spr->totalFrames()) - 1));
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  render.setBgType(render::BgType::NONE);
  render.renderSprite(img.get(), spr, doc::frame_t(frame));
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
}

doc::Layer* Model3dView::findLayer(doc::ObjectId id) const
{
  if (!id) return nullptr;
  std::function<doc::Layer*(doc::LayerFolder*)> in = [&](doc::LayerFolder* folder) -> doc::Layer* {
    for (doc::Layer* l : folder->getLayersList()) {
      if (l->id() == id) return l;
      if (l->isFolder())
        if (doc::Layer* f = in(static_cast<doc::LayerFolder*>(l))) return f;
    }
    return nullptr;
  };
  return in(m_doc->sprite()->folder());
}

// the pixels of one layer (a group: its visible layers) at a frame, as the texture is
bool Model3dView::layerTexture(doc::ObjectId id, int frame, std::vector<uint32_t>& px) const
{
  doc::Layer* layer = findLayer(id);
  if (!layer) return false;
  doc::Sprite* spr = m_doc->sprite();
  const int w = spr->width(), h = spr->height();
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  const doc::Palette* pal = spr->palette(doc::frame_t(frame));
  // the layer picked shows even when it is hidden; inside a group, the visible ones
  std::function<void(const doc::Layer*, bool)> draw = [&](const doc::Layer* l, bool picked) {
    if (!picked && !l->isVisible()) return;
    if (l->isFolder()) {
      for (const doc::Layer* c : const_cast<doc::LayerFolder*>(static_cast<const doc::LayerFolder*>(l))->getLayersList()) draw(c, false);
      return;
    }
    if (!l->isImage()) return;
    const auto* li = static_cast<const doc::LayerImage*>(l);
    const auto cel = li->cel(doc::frame_t(frame));
    if (!cel || !cel->image()) return;
    render.renderImage(img.get(), cel->image(), pal, cel->x(), cel->y(), render::Zoom(1, 1),
                       cel->opacity() * li->opacity() / 255, li->blendMode());
  };
  draw(layer, true);
  px.resize(size_t(w) * h);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
  return true;
}

std::string Model3dView::uvLayerName() const
{
  const doc::Layer* l = findLayer(m_uvLayer);
  return l ? l->name() : "All Layers";
}

void Model3dView::setUvLayer(doc::ObjectId id)
{
  doc::Layer* layer = findLayer(id);
  m_uvLayer = layer ? id : 0;
  // painting goes to the layer seen
  if (layer)
    if (DocumentView* dv = boundDocumentView())
      if (dv->editor()) dv->editor()->setLayer(layer);
  if (layer && m_uvView) m_uvView->followLayer(layer);
  m_ed.say(layer ? "UV Editing shows the layer " + layer->name() + (layer->isVisible() ? "" : " (hidden)") +
                     "; painting goes to it"
                 : std::string("UV Editing shows all the layers (the model's texture)"));
  syncTexture(true);
}

void Model3dView::showUvLayerMenu(const gfx::Point& screenPos)
{
  doc::ObjectId chosen = 0;
  bool picked = false;
  // the layers top first, as in the Layers panel; a group opens as a submenu
  std::function<void(Menu&, doc::LayerFolder*)> fill = [&](Menu& menu, doc::LayerFolder* folder) {
    const doc::LayerList& list = folder->getLayersList();
    for (auto it = list.rbegin(); it != list.rend(); ++it) {
      doc::Layer* l = *it;
      const std::string name = l->name() + (l->isVisible() ? "" : "  (hidden)");
      const doc::ObjectId id = l->id();
      MenuItem* item = new MenuItem(name);
      if (l->isFolder()) {
        Menu* sub = new Menu;
        MenuItem* whole = new MenuItem(l->name() + " (whole group)");
        whole->setSelected(id == m_uvLayer);
        whole->Click.connect([&chosen, &picked, id] { chosen = id, picked = true; });
        sub->addChild(whole);
        sub->addChild(new MenuSeparator);
        fill(*sub, static_cast<doc::LayerFolder*>(l));
        item->setSubmenu(sub);
      }
      else {
        item->setSelected(id == m_uvLayer);
        item->Click.connect([&chosen, &picked, id] { chosen = id, picked = true; });
      }
      menu.addChild(item);
    }
  };
  {
    Menu menu;
    MenuItem* all = new MenuItem("All Layers (the model's texture)");
    all->setSelected(m_uvLayer == 0);
    all->Click.connect([&chosen, &picked] { chosen = 0, picked = true; });
    menu.addChild(all);
    menu.addChild(new MenuSeparator);
    fill(menu, m_doc->sprite()->folder());
    menu.showPopup(screenPos);
  }
  if (picked) setUvLayer(chosen);
}

void Model3dView::onTick()
{
  // ticks run during modals and deferred deletions too: a failure here must
  // never escape to the top-level handler (fatal dialog + app exit)
  try {
    onTickImpl();
  }
  catch (...) {
  }
}

void Model3dView::onTickImpl()
{
  if (m_closing || m_renderingVideo) return;   // a video render owns the loop
  ++m_ticks;
  // the material of the selected object (or faces) becomes the active one
  if (m_ed.followSelectionMaterial()) invalidate();
  // UV Editing's Paint mode shows the active material's own texture sprite
  if (m_uvView && m_uvView->paintMode()) {
    const std::string key = uvSpriteKey();
    if (key != m_uvKey) {
      m_uvKey = key;
      m_uvClosedKey.clear();
      m_uvView->showDocument(uvDocument());
    }
    if (!m_uvKey.empty()) m_uvView->followFrame(0);   // the frame the material shows
  }
  syncModel();
  // Keep 2D timeline bound to the selected material's sprite when in 3D view.
  syncMaterialBoundView();

  // A frame selected in a material's 2D timeline is stored in the 3D timeline as an art key
  // (which 2D frame is active at this 3D frame), and the 3D texture follows it.
  if (m_ed.autoArtKey) {
    auto syncSpriteDoc = [&](app::Document* active, int frame) {
      if (!active || active->textureOwner() != m_doc || active->textureKey().empty()) return;
      const std::string key = active->textureKey();
      auto seen = m_spriteKeyFrames.find(key);
      if (seen != m_spriteKeyFrames.end() && seen->second == frame) return;
      m_spriteKeyFrames[key] = frame;
      int mat = 0;
      const auto& mats = m_ed.model().materials;
      for (std::size_t i = 0; i < mats.size(); ++i)
        if (mats[i].sprite == key) { mat = int(i) + 1; break; }
      if (mat) {
        m_ed.keyArtFrameFromSprite(mat, frame + 1);
        syncTexture(true);
      }
    };
    if (DocumentView* dv = UIContext::instance()->activeView()) {
      if (app::Document* active = dv->document()) {
        // Accept embedded bound views for material sprites (our hidden 3D-bound editor).
        const bool materialSpriteDoc = (active->textureOwner() == m_doc && !active->textureKey().empty());
        if (!dv->isEmbedded() || materialSpriteDoc)
          if (dv->editor()) syncSpriteDoc(active, int(dv->editor()->frame()));
      }
    }
    // Also follow material sprite frames even when not the active view.
    for (const auto& mt : m_ed.model().materials) {
      if (mt.sprite.empty()) continue;
      if (app::Document* td = m3dtex::openDoc(m_doc, mt.sprite)) {
        if (DocumentView* dv = UIContext::instance()->getFirstDocumentView(td)) {
          if (dv->editor()) syncSpriteDoc(td, int(dv->editor()->frame()));
        }
        else if (m_matBoundView && m_matBoundKey == mt.sprite && m_matBoundView->document() == td) {
          if (m_matBoundView->editor()) syncSpriteDoc(td, int(m_matBoundView->editor()->frame()));
        }
      }
    }
  }
  syncMaterialLayers();
  if (m_ticks % 3 == 0 && isVisible()) {
    updateTool();
    updateBrushShape();
  }
  syncFrame();
  // what the actions say goes to the program's status bar (the footer)
  if (m_ed.messageSerial() != m_msgSerial) {
    m_msgSerial = m_ed.messageSerial();
    if (!m_ed.message().empty() && StatusBar::instance())
      StatusBar::instance()->setStatusText(4000, "%s", app::m3d::tr(m_ed.message()).c_str());
  }
  // the state of the view, when the mouse is on it (an action's message stays a moment first)
  if (m_ticks % 3 == 0 && isVisible() && hasMouse() && StatusBar::instance()) {
    const std::string s = statusText();
    if (s != m_lastStatus && StatusBar::instance()->setStatusText(0, "%s", s.c_str())) m_lastStatus = s;
  }
  if (!m_hotButton.empty() && m_ticks - m_hotSince == 12) invalidate();   // the tip appears
  if (m_pixelsWatch.dirty || (m_ticks % 5 == 0 && isVisible())) {
    m_pixelsWatch.dirty = false;
    syncTexture(false);
  }
  if (m_ed.view().turning) {
    m_ed.stepViewTurn();
    invalidate();
  }
  if (m_ticks % 4 == 0 && isVisible() &&
      (!m_ed.selectedFaces().empty() || !m_ed.selectedVerts().empty())) {
    ++m_ed.antsPhase;
    invalidate();
    if (m_uvView) m_uvView->invalidate();
  }
}

namespace {

// A context whose active document is the model's, while one of its materials' texture
// sprites is the active tab (a layer's eye keyed there goes to the model)
class ModelContext : public app::Context {
public:
  doc::Site site;
protected:
  void onGetActiveSite(doc::Site* s) const override { *s = site; }
};

} // namespace

void Model3dView::syncMaterialLayers()
{
  const std::vector<model3d::Material>& mats = m_ed.model().materials;
  const int f = m_ed.frame();
  // the keys signature (without the frame): what the keys say changed (an undo above all)
  std::string sig;
  std::map<std::string, int> first;   // sprite key -> its first material
  for (size_t i = 0; i < mats.size(); ++i) {
    if (mats[i].sprite.empty()) continue;
    first.emplace(mats[i].sprite, int(i) + 1);
    for (const auto& kv : mats[i].layerKeys) {
      sig += "|" + std::to_string(i) + ":" + kv.first;
      for (const model3d::StepKey& k : kv.second) sig += "," + std::to_string(k.f) + "=" + std::to_string(int(k.v));
    }
  }
  const bool keysChanged = sig != m_layerKeysSig;
  const bool frameChanged = (f != m_layerFrame);
  for (auto it = m_layerSeen.begin(); it != m_layerSeen.end();)
    it = first.count(it->first) ? std::next(it) : m_layerSeen.erase(it);
  for (const auto& kv : first) {
    app::Document* td = m3dtex::openDoc(m_doc, kv.first);
    if (!td) {
      m_layerSeen.erase(kv.first);
      continue;
    }
    std::vector<doc::Layer*> layers;
    td->sprite()->getLayersList(layers);
    auto seenIt = m_layerSeen.find(kv.first);
    // an eye clicked since the last sync: key it at the current frame (the one it
    // was clicked on), before any frame change below reapplies the keys over it
    if (seenIt != m_layerSeen.end()) {
      std::vector<std::pair<std::string, bool>> flips;
      for (doc::Layer* l : layers) {
        auto s = seenIt->second.find(l->name());
        if (s != seenIt->second.end() && s->second != l->isVisible())
          flips.push_back({l->name(), l->isVisible()});
      }
      if (!flips.empty()) {
        m_ed.keyMaterialLayers(kv.first, flips, f);
        m_pixelsWatch.dirty = true;
        // the key lands in the model on the next sync; resync the seen eyes now
        seenIt->second.clear();
        for (doc::Layer* l : layers) seenIt->second[l->name()] = l->isVisible();
        continue;
      }
    }
    if (seenIt == m_layerSeen.end() || keysChanged || frameChanged) {
      // the eyes show what the keys say at this frame
      bool moved = false;
      std::map<std::string, bool> now;
      for (doc::Layer* l : layers) {
        const bool want = model3d::materialLayerShown(m_ed.model(), kv.second, l->name(), f, l->isVisible());
        if (want != l->isVisible()) {
          l->setVisible(want);
          moved = true;
        }
        now[l->name()] = want;
      }
      if (moved) {
        td->notifyGeneralUpdate();
        m_pixelsWatch.dirty = true;
      }
      m_layerSeen[kv.first] = now;
    }
  }
  m_layerKeysSig = sig;
  m_layerFrame = f;
}


void Model3dView::onCommit(const model3d::Editor::Commit& c)
{
  if (m_closing) return;
  UIContext* ctx = UIContext::instance();
  app::Context* target = ctx;
  static ModelContext modelCtx;
  {
    auto* active = static_cast<app::Document*>(ctx->activeDocument());
    if (active != m_doc) {
      if (is3dContextActive() || (active && active->textureOwner() == m_doc)) {
        modelCtx.site = doc::Site();
        modelCtx.site.document(m_doc);
        modelCtx.site.sprite(m_doc->sprite());
        modelCtx.site.frame(doc::frame_t(std::max(0, currentFrame())));
        target = &modelCtx;
      }
      else {
        // the view shows what the document has: the change is undone (on the next tick)
        m_revert = true;
        m_ed.say("This change could not be saved (select the 3D view tab first): it was undone");
        return;
      }
    }
  }
  {
    // A texture sprite no material uses any more goes out of the file below; when only
    // our hidden bound editor keeps it open, flush it, drop the editor and destroy its
    // document first (a real tab still keeps it, as before).
    model3d::Mesh mesh;
    if (model3d::deserialize(c.text, mesh)) {
      for (const auto& kv : m_doc->sprite()->materialSprites()) {
        bool used = false;
        for (const model3d::Material& mt : mesh.materials)
          if (mt.sprite == kv.first) used = true;
        if (used) continue;
        app::Document* od = m3dtex::openDoc(m_doc, kv.first);
        if (od && m_matBoundView && m_matBoundView->document() == od) {
          m3dtex::flush(od);
          // move the program's active editor off the bound view first (the timeline
          // and preview keep its Editor, which would dangle after the delete)
          if (DocumentView* mv = m_boundView ? m_boundView : UIContext::instance()->getFirstDocumentView(m_doc))
            UIContext::instance()->setActiveView(mv);
          delete m_matBoundView;
          m_matBoundView = nullptr;
          m_matBoundKey.clear();
          try {
            DocumentDestroyer(UIContext::instance(), od, 500).destroyDocument();
          }
          catch (...) {
          }
        }
      }
    }
  }
  try {
    ContextWriter writer(target, 500);
    Transaction transaction(writer.context(), app::m3d::tr(c.label), ModifyDocument);
    doc::Sprite* spr = m_doc->sprite();
    m3dtex::commitModelLayers(transaction, m_doc, c);
    if (c.remap || !c.spriteSizes.empty()) {
      // the materials' own texture sprites: they grow first, then their faces' pixels move
      // too (in their own history when their tab is open, else in the model's)
      model3d::Mesh mesh;
      model3d::deserialize(c.text, mesh);
      std::set<std::string> keys;
      for (const model3d::Material& mt : mesh.materials)
        if (!mt.sprite.empty()) keys.insert(mt.sprite);
      for (const std::string& key : keys) {
        app::Document* td = m3dtex::current(m_doc, key);
        if (!td) continue;
        bool changed = false;
        auto size = c.spriteSizes.find(key);
        if (size != c.spriteSizes.end()) changed = growSprite(td, size->second.first, size->second.second, c.label);
        if (c.remap) {
          std::vector<std::vector<model3d::UV>> oldUV = c.oldUV;
          bool any = false;
          for (size_t fi = 0; fi < oldUV.size(); ++fi) {
            const model3d::Material* mt = fi < mesh.faces.size() ? model3d::faceMaterial(mesh, mesh.faces[fi]) : nullptr;
            if (!mt || mt->sprite != key) oldUV[fi].clear();
            else if (!oldUV[fi].empty()) any = true;
          }
          if (any && remapSprite(td, oldUV, mesh, c.label)) changed = true;
        }
        if (changed && m3dtex::openDoc(m_doc, key) != td) {
          const std::string bytes = m3dtex::encode(td);
          if (!bytes.empty()) transaction.execute(new cmd::SetMaterialSprite(spr, key, bytes));
        }
      }
    }
    m3dtex::commitSprites(transaction, m_doc, c);
    for (const auto& kv : c.sounds) transaction.execute(new cmd::SetSound(spr, kv.first, kv.second));
    transaction.execute(new cmd::SetModel3d(spr, c.text));
    transaction.commit();
    m_known = c.text;
  }
  catch (const std::exception& e) {
    m_revert = true;
    m_ed.say(std::string("This change could not be saved, it was undone: ") + e.what());
  }
  if (c.remap || !c.spriteSizes.empty() || !c.newSprites.empty()) syncTexture(true);
}

bool Model3dView::onProcessMessage(Message* msg)
{
  if (m_renderingVideo) {
    // while a video renders: paint and the timer pass (the progress bar), Esc
    // cancels, everything else is held so nothing mutates the model midway
    if (msg->type() == kKeyDownMessage && static_cast<KeyMessage*>(msg)->scancode() == kKeyEsc) {
      m_videoCancel = true;
      return true;
    }
    if (msg->type() == kPaintMessage || msg->type() == kTimerMessage)
      return Widget::onProcessMessage(msg);
    return true;
  }
  switch (msg->type()) {

    case kMouseDownMessage: {
      auto* mm = static_cast<MouseMessage*>(msg);
      requestFocus();
      // a click makes the 3D view the active one again (UV Editing may have been)
      if (MainWindow* win = App::instance()->mainWindow())
        if (win->getWorkspace()->activeView() != this) win->getWorkspace()->setActiveView(this);
      updateTool();
      const gfx::Point p = mm->position() - bounds().origin();
      if (m_ed.primAdjustActive() && mm->left()) {
        if (primPanelMouseDown(p)) {
          viewsChanged();
          return true;
        }
        m_primEditId.clear();
        m_primEditText.clear();
        m_ed.deactivatePrimAdjust();   // a click elsewhere ends the adjust panel
      }
      if (!m_ed.dragging() && mm->left() && m_ed.sideContains(p.x, p.y)) {
        if (sideMouseDown(p)) captureMouse();
        viewsChanged();
        if (!m_ed.pendingMenu.empty()) {
          if (hasCapture()) releaseMouse();
          openPendingMenu();
        }
        return true;
      }
      if (!m_ed.dragging() && mm->left()) {
        if (const model3d::HeaderItem* it = headerAt(p)) {
          const model3d::HeaderItem item = *it;
          const int sw = m_ed.ui(12);
          if (item.stepper && (p.x < item.x + sw || p.x >= item.x + item.w - sw))
            m_ed.runAction(item.id + (p.x < item.x + sw ? ":prev" : ":next"));
          else if (item.menu)
            showMenu(item.id, bounds().origin() + gfx::Point(item.x, item.y + item.h + 1));
          else if (item.entry) {
            double v = m_ed.numberOf(item.id);
            if (askNumber(app::m3d::tr(item.text), app::m3d::tr(item.id == "tl:frame" ? "Frame" : "Value (1 = 1/16 of a unit)"), v))
              m_ed.numberAction(item.id, v);
            requestFocus();
          }
          else if (item.id == "uvwin")
            toggleUvView();
          else
            m_ed.runAction(item.id);
          viewsChanged();
          openPendingMenu();
          return true;
        }
      }
      captureMouse();
      model3d::MouseEvent e;
      e.x = p.x;
      e.y = p.y;
      e.button = buttonOf(mm);
      e.mods.shift = mm->shiftPressed();
      e.mods.ctrl = mm->ctrlPressed();
      e.mods.alt = mm->altPressed();
      e.pen = mm->pointerType() == ui::PointerType::Pen || mm->pointerType() == ui::PointerType::Eraser;
      m_ed.mouseDown(e);
      viewsChanged();
      if (!m_ed.pendingMenu.empty() && !m_ed.dragging()) {
        // a menu the click asked for (the timeline's keys): without the mouse captured
        if (hasCapture()) releaseMouse();
        openPendingMenu();
      }
      return true;
    }

    case kMouseMoveMessage: {
      auto* mm = static_cast<MouseMessage*>(msg);
      model3d::MouseEvent e;
      const gfx::Point p = mm->position() - bounds().origin();
      if (m_scrub && m_scrub->slider) {
        m_ed.sideSet(m_scrub->id, m_scrub->index, m_scrub->at(p.x));
        viewsChanged();
        return true;
      }
      if (m_scrub) {
        const double dx = p.x - m_scrub->x0;
        if (std::abs(dx) >= 2) m_scrub->moved = true;
        if (m_scrub->moved) {
          m_ed.sideSet(m_scrub->id, m_scrub->index, m_scrub->v0 + dx * m_scrub->step);
          viewsChanged();
        }
        return true;
      }
      e.x = p.x;
      e.y = p.y;
      e.mods.shift = mm->shiftPressed();
      e.mods.ctrl = mm->ctrlPressed();
      e.mods.alt = mm->altPressed();
      e.pen = mm->pointerType() == ui::PointerType::Pen || mm->pointerType() == ui::PointerType::Eraser;
      const model3d::HeaderItem* it = m_ed.dragging() ? nullptr : headerAt(p);
      std::string hot = it ? it->id : "";
      if (!it && !m_ed.dragging())
        for (const model3d::SideItem& s : sideRows(m_ed))   // a sidebar row with a popup
          if (!s.tip.empty() && p.x >= s.x && p.y >= s.y && p.x < s.x + s.w && p.y < s.y + s.h) {
            hot = "side#" + s.id + "#" + std::to_string(s.index);
            break;
          }
      if (hot != m_hotButton) {
        m_hotButton = hot;
        m_hotSince = m_ticks;
        invalidate();
      }
      if (m_ed.mouseMove(e)) {
        invalidate();
        if (m_uvView && m_ed.dragging()) m_uvView->invalidate();
      }
      return true;
    }

    case kMouseUpMessage: {
      auto* mm = static_cast<MouseMessage*>(msg);
      if (hasCapture()) releaseMouse();
      if (m_scrub) {
        std::unique_ptr<Scrub> s = std::move(m_scrub);
        m_ed.sideEndEdit();
        if (!s->moved && !s->slider) {
          double v = s->v0;
          if (askNumber(s->label, s->label, v)) m_ed.sideSet(s->id, s->index, v);
          requestFocus();
        }
        viewsChanged();
        return true;
      }
      model3d::MouseEvent e;
      const gfx::Point p = mm->position() - bounds().origin();
      e.x = p.x;
      e.y = p.y;
      e.button = buttonOf(mm);
      e.mods.shift = mm->shiftPressed();
      e.mods.ctrl = mm->ctrlPressed();
      e.mods.alt = mm->altPressed();
      e.pen = mm->pointerType() == ui::PointerType::Pen || mm->pointerType() == ui::PointerType::Eraser;
      m_ed.mouseUp(e);
      viewsChanged();
      return true;
    }

    case kMouseWheelMessage: {
      auto* mm = static_cast<MouseMessage*>(msg);
      model3d::MouseEvent e;
      const gfx::Point p = mm->position() - bounds().origin();
      e.x = p.x;
      e.y = p.y;
      const gfx::Point d = mm->wheelDelta();
      if (m_ed.sideOpen && m_ed.sideContains(p.x, p.y)) {
        m_ed.sideScroll = std::max(0, m_ed.sideScroll + d.y * 24);
        invalidate();
        return true;
      }
      // fingers sliding on a touch screen: two turn the view, three (sent with Shift) move it
      if (mm->pointerType() == ui::PointerType::Multitouch && mm->preciseWheel()) {
        m_ed.touchSlide(-d.x, -d.y, mm->shiftPressed());
        invalidate();
        return true;
      }
      if (m_ed.wheel(e, d.x, d.y)) invalidate();
      return true;
    }

    case kTouchMagnifyMessage: {
      // a pinch on a touch screen zooms the view
      m_ed.touchZoom(1 + static_cast<TouchMessage*>(msg)->magnification());
      invalidate();
      return true;
    }

    case kMouseEnterMessage:
      m_lastStatus.clear();   // shown again: other views change the status bar
      break;

    case kKeyDownMessage: {
      if (!hasFocus()) break;
      const model3d::KeyEvent e = keyOf(static_cast<KeyMessage*>(msg));
      if (e.key == "a" && e.mods.shift && !e.mods.ctrl && !e.mods.alt && !m_ed.dragging()) {
        showMenu("add", ui::get_mouse_position());
        invalidate();
        return true;
      }
      if (!m_primEditId.empty()) {
        // typing a value into the floating panel: Enter applies it, Esc cancels the edit
        if (e.key == "enter") {
          const std::string id = m_primEditId;
          const double v = std::atof(m_primEditText.c_str());
          m_primEditId.clear();
          m_primEditText.clear();
          model3d::PrimitiveParams next = m_ed.primParams();
          applyPrimField(id, v, next);
          m_ed.adjustPrimitive(next);
          invalidate();
          return true;
        }
        if (e.key == "escape") {
          m_primEditId.clear();
          m_primEditText.clear();
          invalidate();
          return true;
        }
        if (e.key == "backspace") {
          if (!m_primEditText.empty()) m_primEditText.pop_back();
          m_primEditFresh = false;
          invalidate();
          return true;
        }
        if (e.key.size() == 1 && (std::isdigit((unsigned char)e.key[0]) || e.key == "." || e.key == "-")) {
          if (m_primEditFresh) {
            m_primEditText.clear();
            m_primEditFresh = false;
          }
          if (!(e.key == "." && m_primEditText.find('.') != std::string::npos))
            m_primEditText += e.key;
          invalidate();
          return true;
        }
      }
      if (e.key == "escape" && m_ed.primAdjustActive() && !m_ed.dragging()) {
        m_primEditId.clear();
        m_primEditText.clear();
        m_ed.deactivatePrimAdjust();
        invalidate();
        return true;
      }
      if (!e.key.empty() && m_ed.keyDown(e)) {
        viewsChanged();
        openPendingMenu();
        return true;
      }
      break;
    }

    case kSetCursorMessage:
      ui::set_mouse_cursor(m_ed.dragging() ? kMoveCursor : kArrowCursor);
      return true;

    default:
      break;
  }
  return Widget::onProcessMessage(msg);
}

void Model3dView::onPaint(PaintEvent& ev)
{
  try {
    onPaintImpl(ev);
  }
  catch (...) {
  }
}

void Model3dView::onPaintImpl(PaintEvent& ev)
{
  Graphics* g = ev.graphics();
  const gfx::Rect rc = clientBounds();
  const int w = std::max(1, rc.w), h = std::max(1, rc.h);
  updateTool();
  m_ed.uiScale = ui::guiscale();
  m_ed.resize(w, h);
  m_ed.paint(m_px);
  if (!m_surface || m_surface->width() != w || m_surface->height() != h) {
    if (m_surface) m_surface->dispose();
    m_surface = she::instance()->createRgbaSurface(w, h);
  }
  m_surface->lock();
  for (int y = 0; y < h; ++y)
    std::memcpy(m_surface->getData(0, y), &m_px[size_t(y) * w], size_t(w) * 4);
  m_surface->unlock();
  g->drawRgbaSurface(m_surface, rc.x, rc.y);

  // the view name, the active object and the message line
  const gfx::Color text = gfx::rgba(225, 222, 232);
  const model3d::OrbitView& v = m_ed.view();
  std::string name = app::m3d::tr(v.name.empty() ? "User" : v.name) + " " + app::m3d::tr(v.ortho ? "Ortho" : "Persp");
  if (m_ed.xray) name += "  " + app::m3d::tr("X-ray");
  const int ny = rc.y + 6 + m_ed.headerH() + 6;
  g->drawString(name, text, gfx::ColorNone, gfx::Point(rc.x + 6, ny));
  if (m_ed.activeObject())
    g->drawString(model3d::objName(m_ed.mesh(), m_ed.activeObject()), text, gfx::ColorNone,
                  gfx::Point(rc.x + 6, ny + 14));
  drawHeader(g, rc);
  drawSidebar(g, rc);
  drawPrimPanel(g, rc);
  drawTip(g, rc);
  // what the 3D view shows changed: so may what the camera sees
  if (m_camView) m_camView->invalidate();
  if (m_videoProgress >= 0) {
    // the video render progress (Esc cancels)
    const int s = std::max(1, int(ui::guiscale()));
    const int bw = std::min(rc.w - 16 * s, 420 * s);
    const int bh = 20 * s;
    const int bx = rc.x + (rc.w - bw) / 2;
    const int by = rc.y2() - bh - 28 * s;
    const gfx::Rect bar{bx, by, bw, bh};
    g->fillRect(gfx::rgba(24, 24, 30, 220), bar);
    const int fw = int(bw * std::max(0.0, std::min(1.0, m_videoProgress)));
    if (fw > 0) g->fillRect(gfx::rgba(70, 130, 220, 220), gfx::Rect(bx, by, fw, bh));
    g->drawRect(gfx::rgba(200, 205, 220), bar);
    if (font()) {
      const std::string label = app::m3d::tr("Rendering video") + " " +
                                std::to_string(int(m_videoProgress * 100.0 + 0.5)) + "%";
      const int tw = font()->textLength(label);
      const int tx = bx + (bw - tw) / 2, ty = by + (bh - font()->height()) / 2;
      g->drawString(label, gfx::rgba(0, 0, 0), gfx::ColorNone, gfx::Point(tx + 1, ty + 1));
      g->drawString(label, gfx::rgba(255, 255, 255), gfx::ColorNone, gfx::Point(tx, ty));
    }
  }
}

// the state of the view (mode, frame, selection), shown in the program's status bar
std::string Model3dView::statusText() const
{
  std::string status;
  {
    const size_t nsel = m_ed.selectMode() == model3d::SelectMode::Face ? m_ed.selectedFaces().size()
                                                                     : m_ed.selectedVerts().size();
    using AM = model3d::Editor::AnimMode;
    const AM am = m_ed.animMode();
    if (am != AM::None)
      status = app::m3d::tr(am == AM::Pose ? "Pose Mode" : am == AM::Bones ? "Bone Edit" : "Weight Paint") +
               " | " + app::m3d::tr("Frame") + " " + std::to_string(m_ed.frame()) + " / " + std::to_string(m_ed.frameCount()) +
               " | " + app::m3d::tr("Bones") + " " + std::to_string(m_ed.model().anim.bones.size()) +
               " | Ctrl+Tab: " + app::m3d::tr("Object Mode");
    else
    status = app::m3d::tr(m_ed.objectMode() ? "Object Mode" : "Edit Mode") + " | " + app::m3d::tr("Selected") + " " +
             std::to_string(nsel) + " | V " + std::to_string(m_ed.mesh().verts.size()) + " F " +
             std::to_string(m_ed.mesh().faces.size()) + " | Tab: " +
             app::m3d::tr(m_ed.objectMode() ? "Edit Mode" : "Object Mode");
  }
  return status;
}

// the name, shortcut and use of the button under the mouse, after a moment
void Model3dView::drawTip(Graphics* g, const gfx::Rect& rc)
{
  if (m_hotButton.empty() || m_ticks - m_hotSince < 12 || m_ed.dragging() || !font()) return;
  if (m_hotButton.rfind("side#", 0) == 0) {
    // a sidebar row: the popup at the left of the sidebar, level with the row
    for (const model3d::SideItem& it : sideRows(m_ed)) {
      if (it.tip.empty() || "side#" + it.id + "#" + std::to_string(it.index) != m_hotButton) continue;
      std::vector<std::string> lines;
      size_t a = 0;
      while (a <= it.tip.size()) {
        const size_t b = it.tip.find('\n', a);
        lines.push_back(it.tip.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
      }
      const int lh = font()->height() + 2;
      int tw = 0;
      for (const std::string& l : lines) tw = std::max(tw, font()->textLength(l));
      const int bw = tw + 12, bh = int(lines.size()) * lh + 8;
      int x = rc.x + it.x - bw - 6;
      if (x < rc.x + 2) x = rc.x + it.x + 8;
      int y = rc.y + it.y;
      y = std::max(rc.y + 2, std::min(y, rc.y + rc.h - bh - 2));
      const gfx::Rect box(x, y, bw, bh);
      g->fillRect(gfx::rgba(24, 24, 30), box);
      g->drawRect(gfx::rgba(110, 110, 125), box);
      for (size_t i = 0; i < lines.size(); ++i)
        g->drawString(lines[i], i == 0 ? gfx::rgba(240, 238, 246) : gfx::rgba(170, 168, 180), gfx::ColorNone,
                      gfx::Point(x + 6, y + 4 + int(i) * lh));
      return;
    }
    return;
  }
  for (const model3d::HeaderItem& it : headerItems()) {
    if (it.id != m_hotButton || it.tip.empty()) continue;
    std::vector<std::string> lines;
    size_t a = 0;
    while (a <= it.tip.size()) {
      const size_t b = it.tip.find('\n', a);
      lines.push_back(it.tip.substr(a, b == std::string::npos ? std::string::npos : b - a));
      if (b == std::string::npos) break;
      a = b + 1;
    }
    const int lh = font()->height() + 2;
    int tw = 0;
    for (const std::string& l : lines) tw = std::max(tw, font()->textLength(l));
    const int bw = tw + 12, bh = int(lines.size()) * lh + 8;
    int x = rc.x + it.x;
    int y = rc.y + it.y + it.h + 4;                         // below a button of the top bar
    if (it.id.rfind("mt:", 0) == 0) {                       // at the right of the mesh tools column
      x = rc.x + it.x + it.w + 4;
      y = std::min(rc.y + it.y, rc.y + rc.h - bh - 2);
    }
    else if (it.y > rc.h / 2) y = rc.y + it.y - bh - 4;     // above a button of the timeline
    x = std::max(rc.x + 2, std::min(x, rc.x + rc.w - bw - 2));
    const gfx::Rect box(x, y, bw, bh);
    g->fillRect(gfx::rgba(24, 24, 30), box);
    g->drawRect(gfx::rgba(110, 110, 125), box);
    for (size_t i = 0; i < lines.size(); ++i)
      g->drawString(lines[i], i == 0 ? gfx::rgba(240, 238, 246) : gfx::rgba(170, 168, 180), gfx::ColorNone,
                    gfx::Point(x + 6, y + 4 + int(i) * lh));
    return;
  }
}

void Model3dView::loadSettings()
{
  std::map<std::string, std::string> s = m_ed.settings();
  for (auto& kv : s) kv.second = get_config_string("Model3D", kv.first.c_str(), kv.second.c_str());
  m_ed.applySettings(s);
  m_saved = m_ed.settings();
}

void Model3dView::saveSettings()
{
  const std::map<std::string, std::string> s = m_ed.settings();
  if (s == m_saved) return;
  for (const auto& kv : s) set_config_string("Model3D", kv.first.c_str(), kv.second.c_str());
  m_saved = s;
}

// the brush of the active tool: drawn on the model under the mouse
void Model3dView::updateBrushShape()
{
  model3d::Editor::BrushShape s;
  doc::BrushRef brush;
  if (ContextBar* bar = App::instance()->contextBar())
    brush = bar->activeBrush(App::instance()->activeTool());
  if (brush) {
    const gfx::Rect b = brush->bounds();
    s.x = b.x;
    s.y = b.y;
    s.w = std::max(1, b.w);
    s.h = std::max(1, b.h);
    s.round = brush->type() == doc::kCircleBrushType;
  }
  if (!(s == m_ed.brushShape)) {
    m_ed.brushShape = s;
    invalidate();
  }
}

// the program's active tool decides what a click does in the 3D view
void Model3dView::updateTool()
{
  if (m_ed.dragging()) return;
  tools::Tool* t = App::instance()->activeTool();
  const std::string id = t ? t->getId() : "";
  using model3d::ToolAction;
  ToolAction a = ToolAction::Model;
  static const char* const paintTools[] = {"pencil", "spray", "line", "curve", "contour", "polygon",
                                           "rectangle", "filled_rectangle", "ellipse", "filled_ellipse",
                                           "blur", "jumble"};
  for (const char* p : paintTools)
    if (id == p) a = ToolAction::Paint;
  if (id == "eraser") a = ToolAction::Erase;
  else if (id == "eyedropper") a = ToolAction::Pick;
  else if (id == "paint_bucket") a = ToolAction::Fill;
  else if (id == "hand") a = ToolAction::Pan;
  else if (id == "zoom") a = ToolAction::Zoom;
  if (a != m_ed.tool) {
    m_ed.tool = a;
    invalidate();
  }
}

bool Model3dView::Stroke::texel(int x, int y, const doc::Image* work, const doc::Palette* pal,
                                uint32_t& outPixel, uint32_t& outRgba) const
{
  if (!tile) {
    outPixel = pixel;
    outRgba = rgba;
    return true;
  }
  const int tw = tile->width(), th = tile->height();
  doc::color_t c = doc::get_pixel(tile.get(), x % tw, y % th);
  const int a = doc::rgba_geta(c);
  if (a == 0) return false;
  if (recolor)
    c = doc::rgba(doc::rgba_getr(rgba), doc::rgba_getg(rgba), doc::rgba_getb(rgba),
                  a * doc::rgba_geta(rgba) / 255);
  outRgba = c;
  switch (work->pixelFormat()) {
    case doc::IMAGE_RGB: outPixel = c; break;
    case doc::IMAGE_GRAYSCALE: {
      const int v = (doc::rgba_getr(c) * 30 + doc::rgba_getg(c) * 59 + doc::rgba_getb(c) * 11) / 100;
      outPixel = doc::graya(v, doc::rgba_geta(c));
      break;
    }
    case doc::IMAGE_INDEXED:
      outPixel = recolor ? pixel
                         : (pal ? pal->findBestfit(doc::rgba_getr(c), doc::rgba_getg(c), doc::rgba_getb(c),
                                                   doc::rgba_geta(c), 0)
                                : pixel);
      break;
    default: outPixel = pixel; break;
  }
  return true;
}

bool Model3dView::beginPaintTarget(bool secondary, bool erase, bool atlas, int mat)
{
  m_stroke.reset();
  UIContext* ctx = UIContext::instance();
  doc::Sprite* spr = m_doc->sprite();
  doc::Layer* layer = nullptr;
  app::Document* texDoc = nullptr;
  std::string texKey;
  int frame = currentFrame();
  int selFrame = -1;   // the frame selected in the material's sprite
  // only a material's own texture sprite is painted: the faces without a material use the
  // default material, a gray that is not painted
  const std::vector<model3d::Material>& mats = m_ed.model().materials;
  if (mat < 1 || mat > int(mats.size())) {
    m_ed.say(model3d::kNoMaterialPaint);
    return false;
  }
  {
    const model3d::Material& mt = mats[size_t(mat - 1)];
    if (!mt.sprite.empty()) {
      // its own texture sprite: the layer active in its tab, else its top visible one
      texDoc = m3dtex::current(m_doc, mt.sprite);
      if (!texDoc) {
        m_ed.say("The texture sprite is missing: " + mt.name);
        return false;
      }
      texKey = mt.sprite;
      spr = texDoc->sprite();
      // Use the active tab's layer/frame when open; otherwise paint directly without opening a tab.
      DocumentView* dv = nullptr;
      if (m3dtex::openDoc(m_doc, texKey) == texDoc)
        dv = m_uvView && m_uvView->paintDocView() && m_uvView->paintDocView()->document() == texDoc
               ? m_uvView->paintDocView()
               : ctx->getFirstDocumentView(texDoc);
      if (dv && dv->editor()) {
        layer = dv->editor()->layer();
        selFrame = int(dv->editor()->frame());
      }
      else {
        // No 2D tab open: pick the top visible editable image layer and the current art frame.
        std::vector<doc::Layer*> layers;
        spr->getLayersList(layers);
        for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
          if ((*it)->isImage() && (*it)->isVisible() && (*it)->isEditable()) { layer = *it; break; }
        }
        const int art = m_ed.materialArtFrameNow(mat);
        selFrame = art > 0 ? art - 1 : std::max(0, m_ed.frame() - 1);
      }
      if (!layer || !layer->isImage()) {
        m_ed.say("Select an image layer to paint in the texture sprite of " + mt.name);
        return false;
      }
      if (!layer->isVisible() || !layer->isEditable()) {
        m_ed.say("The layer " + layer->name() + " is hidden or locked: show or unlock it to paint");
        return false;
      }
    }
    else {
      m_ed.say("The material " + mt.name + " has no texture sprite");
      return false;
    }
  }
  auto s = std::make_unique<Stroke>();
  s->layer = layer;
  s->spr = spr;
  s->texDoc = texDoc;
  s->texKey = texKey;
  // the frame selected in the material's sprite
  frame = std::max(0, std::min(int(spr->totalFrames()) - 1, selFrame));
  for (size_t i = 0; i < mats.size(); ++i) {
    const bool same = texKey.empty() ? mats[i].sprite.empty() && !mats[i].texture.empty() && mats[i].texture == layer->name()
                                     : mats[i].sprite == texKey;
    if (same && std::min(int(spr->totalFrames()) - 1, m_ed.materialArtFrameNow(int(i) + 1) - 1) == frame)
      s->mats.push_back(int(i) + 1);
  }
  if (!texKey.empty() && s->mats.empty())
    m_ed.say("Painting frame " + std::to_string(frame + 1) + " of the texture sprite: the model shows another one now");
  s->frame = frame;
  s->atlas = atlas;
  const int w = spr->width(), h = spr->height();
  s->work.reset(doc::Image::create(spr->pixelFormat(), w, h));
  doc::clear_image(s->work.get(), layer->isBackground() ? 0 : spr->transparentColor());
  if (auto cel = layer->cel(doc::frame_t(frame)))
    doc::copy_image(s->work.get(), cel->image(), cel->x(), cel->y());

  // the brush of the tool
  doc::BrushRef brush;
  if (ContextBar* bar = App::instance()->contextBar())
    brush = bar->activeBrush(App::instance()->activeTool());
  if (brush && brush->image()) {
    doc::Image* bi = brush->image();
    const gfx::Rect b = brush->bounds();
    for (int y = 0; y < bi->height(); ++y)
      for (int x = 0; x < bi->width(); ++x)
        if (doc::get_pixel(bi, x, y)) s->brush.push_back({b.x + x, b.y + y});
  }
  if (s->brush.empty()) s->brush.push_back({0, 0});
  // a texture brush paints its tile (the eraser only uses the tip shape)
  if (brush && brush->tile() && !erase) {
    s->tile.reset(doc::Image::createCopy(brush->tile()));
    s->recolor = brush->tileRecolor();
  }

  // the color
  Preferences& pref = Preferences::instance();
  if (erase) {
    if (layer->isBackground()) {
      const app::Color c = pref.colorBar.bgColor();
      s->pixel = color_utils::color_for_image(c, spr->pixelFormat());
      s->rgba = color_utils::color_for_image(c, doc::IMAGE_RGB);
    }
    else {
      s->pixel = spr->transparentColor();
      s->rgba = 0;
    }
  }
  else {
    const app::Color c = secondary ? pref.colorBar.bgColor() : pref.colorBar.fgColor();
    s->pixel = color_utils::color_for_image(c, spr->pixelFormat());
    s->rgba = color_utils::color_for_image(c, doc::IMAGE_RGB);
  }
  m_stroke = std::move(s);
  return true;
}

namespace {

// A context whose active site is a sprite of no tab of its own (a material's
// texture sprite): its changes are undone in its own history.
class TextureContext : public app::Context {
public:
  doc::Site site;
protected:
  void onGetActiveSite(doc::Site* s) const override { *s = site; }
};

TextureContext& textureContext(app::Document* doc, doc::Layer* layer, int frame)
{
  static TextureContext c;
  c.site = doc::Site();
  c.site.document(doc);
  c.site.sprite(doc->sprite());
  c.site.layer(layer);
  c.site.frame(doc::frame_t(frame));
  return c;
}

} // namespace

// the stroke's image goes into its layer's cel at its frame
bool Model3dView::applyStroke(Transaction& transaction, Stroke& s)
{
  doc::Sprite* spr = s.spr;
  doc::ImageRef img(s.work.release());
  bool newKey = false;
  if (auto cel = s.layer->cel(doc::frame_t(s.frame))) {
    // with Auto Keying, painting a texture shared by linked frames gives this frame
    // its own copy first (a new texture keyframe), so the other frames keep theirs
    if (m_ed.keyingOn() && !s.atlas && cel->links() > 0) {
      transaction.execute(new cmd::UnlinkCel(cel));
      newKey = true;
    }
    transaction.execute(new cmd::ReplaceImage(spr, cel->imageRef(), img));
    if (cel->x() != 0 || cel->y() != 0) transaction.execute(new cmd::SetCelPosition(cel, 0, 0));
  }
  else {
    auto added = std::make_shared<doc::Cel>(doc::frame_t(s.frame), img);
    transaction.execute(new cmd::AddCel(s.layer, added));
    newKey = m_ed.keyingOn() && !s.atlas;
  }
  return newKey;
}

// a material's own sprite grows (to the right and down: the UVs stay where they are)
bool Model3dView::growSprite(app::Document* td, int w, int h, const std::string& label)
{
  doc::Sprite* ts = td->sprite();
  w = std::max(w, int(ts->width()));
  h = std::max(h, int(ts->height()));
  if (w == ts->width() && h == ts->height()) return false;
  Transaction transaction(&textureContext(td, ts->folder()->getFirstLayer(), 0), app::m3d::tr(label), ModifyDocument);
  DocumentApi api = td->getApi(transaction);
  api.cropSprite(ts, gfx::Rect(0, 0, w, h));
  transaction.commit();
  td->notifyGeneralUpdate();
  return true;
}

// the pixels of the faces in a material's own sprite go to their new UVs (every frame)
bool Model3dView::remapSprite(app::Document* td, const std::vector<std::vector<model3d::UV>>& oldUV,
                              const model3d::Mesh& mesh, const std::string& label)
{
  doc::Sprite* ts = td->sprite();
  const int w = ts->width(), h = ts->height();
  std::vector<doc::Layer*> layers;
  ts->getLayersList(layers);
  Transaction transaction(&textureContext(td, ts->folder()->getFirstLayer(), 0), app::m3d::tr(label), ModifyDocument);
  std::set<doc::ObjectId> done;   // linked cels share their image
  bool changed = false;
  for (doc::Layer* layer : layers) {
    if (!layer->isImage()) continue;
    for (doc::frame_t frame = 0; frame < ts->totalFrames(); ++frame) {
      auto cel = layer->cel(frame);
      if (!cel || !done.insert(cel->image()->id()).second) continue;
      std::unique_ptr<doc::Image> src(doc::Image::create(ts->pixelFormat(), w, h));
      doc::clear_image(src.get(), ts->transparentColor());
      doc::copy_image(src.get(), cel->image(), cel->x(), cel->y());
      doc::ImageRef dst(layer->isBackground() ? doc::Image::createCopy(src.get())
                                              : doc::Image::create(ts->pixelFormat(), w, h));
      if (!layer->isBackground()) doc::clear_image(dst.get(), ts->transparentColor());
      model3d::remapTexture(
        oldUV, mesh.faces, w, h,
        [&](int x, int y) { return uint32_t(doc::get_pixel(src.get(), x, y)); },
        [&](int x, int y, uint32_t color) { doc::put_pixel(dst.get(), x, y, color); });
      transaction.execute(new cmd::ReplaceImage(ts, cel->imageRef(), dst));
      if (cel->x() != 0 || cel->y() != 0) transaction.execute(new cmd::SetCelPosition(cel, 0, 0));
      changed = true;
    }
  }
  transaction.commit();
  td->notifyGeneralUpdate();
  return changed;
}

void Model3dView::commitPaint(const std::string& label)
{
  std::unique_ptr<Stroke> s = std::move(m_stroke);
  if (!s || !s->touched) return;
  UIContext* ctx = UIContext::instance();
  if (!is3dContextActive()) {
    m_ed.say("The paint could not be saved: select the 3D view tab first");
    syncTexture(true);
    return;
  }
  try {
    bool newKey = false;
    if (s->texDoc) {
      // a material's own texture sprite: painted in its own history; when its tab is not
      // open, the sprite goes back into the model (an undoable step of the model)
      app::Document* td = s->texDoc;
      const bool open = m3dtex::openDoc(m_doc, s->texKey) == td;
      {
        Transaction transaction(&textureContext(td, s->layer, s->frame), app::m3d::tr(label), ModifyDocument);
        newKey = applyStroke(transaction, *s);
        transaction.commit();
      }
      if (open) {
        td->notifyGeneralUpdate();
        m_doc->impossibleToBackToSavedState();
      }
      else {
        const std::string bytes = m3dtex::encode(td);
        if (bytes.empty()) throw std::runtime_error("the texture sprite could not be kept");
        ContextWriter writer(ctx, 500);
        Transaction transaction(writer.context(), app::m3d::tr(label), ModifyDocument);
        transaction.execute(new cmd::SetMaterialSprite(m_doc->sprite(), s->texKey, bytes));
        transaction.commit();
      }
    }
    else {
      ContextWriter writer(ctx, 500);
      Transaction transaction(writer.context(), app::m3d::tr(label), ModifyDocument);
      newKey = applyStroke(transaction, *s);
      transaction.commit();
    }
    if (newKey) m_ed.say("New texture keyframe at frame " + std::to_string(s->frame + 1));
  }
  catch (const std::exception& e) {
    m_ed.say(std::string("The paint could not be saved: ") + e.what());
  }
  syncTexture(true);
}

void Model3dView::dilateTexture(int mat, bool whole, int radius, int crop)
{
  const std::vector<model3d::Material>& mats = m_ed.model().materials;
  if (mat < 1 || mat > int(mats.size())) {
    m_ed.say(model3d::kNoMaterialPaint);
    return;
  }
  const model3d::Material& mt = mats[size_t(mat - 1)];
  app::Document* td = mt.sprite.empty() ? nullptr : m3dtex::current(m_doc, mt.sprite);
  if (!td) {
    m_ed.say("The material " + mt.name + " has no texture sprite");
    return;
  }
  doc::Sprite* spr = td->sprite();
  if (spr->pixelFormat() != doc::IMAGE_RGB) {
    m_ed.say("Texture Dilation works on RGB texture sprites");
    return;
  }
  UIContext* ctx = UIContext::instance();
  if (!is3dContextActive()) {
    m_ed.say("Texture Dilation: select the 3D view tab first");
    return;
  }
  const int w = spr->width(), h = spr->height();
  // the layer and the frame selected where the sprite is edited (UV Editing's Paint mode or its tab)
  DocumentView* dv = nullptr;
  if (m3dtex::openDoc(m_doc, mt.sprite) == td)
    dv = m_uvView && m_uvView->paintDocView() && m_uvView->paintDocView()->document() == td
           ? m_uvView->paintDocView()
           : ctx->getFirstDocumentView(td);
  const int last = std::max(0, int(spr->totalFrames()) - 1);
  const int frame = dv && dv->editor() ? std::min(last, int(dv->editor()->frame()))
                                       : std::max(0, std::min(last, m_ed.materialArtFrameNow(mat) - 1));
  std::vector<uint32_t> px(size_t(w) * h, 0);
  doc::Layer* layer = nullptr;
  std::unique_ptr<doc::Image> work;
  if (!whole) {
    layer = dv && dv->editor() ? dv->editor()->layer() : nullptr;
    if (!layer || !layer->isImage()) {
      m_ed.say("Select the layer to dilate in the texture sprite of " + mt.name +
               " (Material tab > Edit Texture Sprite)");
      return;
    }
    if (!layer->isEditable()) {
      m_ed.say("The layer " + layer->name() + " is locked");
      return;
    }
    work.reset(doc::Image::create(doc::IMAGE_RGB, w, h));
    doc::clear_image(work.get(), 0);
    if (auto cel = layer->cel(doc::frame_t(frame))) doc::copy_image(work.get(), cel->image(), cel->x(), cel->y());
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) px[size_t(y) * w + x] = doc::get_pixel(work.get(), x, y);
  }
  else
    spritePixels(spr, frame, px);
  const std::vector<uint32_t> before = px;
  const int n = model3d::dilateTexels(px, w, h, radius, crop);
  if (n <= 0) {
    m_ed.say("Texture Dilation: nothing to fill (no transparent texels near the art)");
    return;
  }
  const std::string label = "Texture Dilation";
  if (!whole) {
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) doc::put_pixel(work.get(), x, y, px[size_t(y) * w + x]);
    auto s = std::make_unique<Stroke>();
    s->layer = layer;
    s->spr = spr;
    s->frame = frame;
    s->texDoc = td;
    s->texKey = mt.sprite;
    s->work = std::move(work);
    s->touched = true;
    m_stroke = std::move(s);
    commitPaint(label);
    m_ed.say("Texture Dilation: " + std::to_string(n) + " texels of " + layer->name() + ", frame " +
             std::to_string(frame + 1));
    return;
  }
  // the whole texture: the texels it filled, on a new layer under the others
  try {
    const bool open = m3dtex::openDoc(m_doc, mt.sprite) == td;
    {
      Transaction transaction(&textureContext(td, nullptr, frame), app::m3d::tr(label), ModifyDocument);
      DocumentApi api = td->getApi(transaction);
      doc::LayerImage* made = api.newLayer(spr, "Dilation");
      doc::Layer* bottom = spr->folder()->getFirstLayer();
      if (bottom && bottom != made && !bottom->isBackground()) api.restackLayerBefore(made, bottom);
      doc::ImageRef img(doc::Image::create(doc::IMAGE_RGB, w, h));
      doc::clear_image(img.get(), 0);
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          const size_t i = size_t(y) * w + x;
          if ((before[i] >> 24) == 0 && (px[i] >> 24) != 0) doc::put_pixel(img.get(), x, y, px[i]);
        }
      api.addCel(made, std::make_shared<doc::Cel>(doc::frame_t(frame), img));
      transaction.commit();
    }
    if (open) {
      td->notifyGeneralUpdate();
      m_doc->impossibleToBackToSavedState();
    }
    else {
      const std::string bytes = m3dtex::encode(td);
      if (bytes.empty()) throw std::runtime_error("the texture sprite could not be kept");
      ContextWriter writer(ctx, 500);
      Transaction transaction(writer.context(), app::m3d::tr(label), ModifyDocument);
      transaction.execute(new cmd::SetMaterialSprite(m_doc->sprite(), mt.sprite, bytes));
      transaction.commit();
    }
    m_ed.say("Texture Dilation: " + std::to_string(n) + " texels on a new layer (Dilation), frame " +
             std::to_string(frame + 1));
  }
  catch (const std::exception& e) {
    m_ed.say(std::string("Texture Dilation could not be saved: ") + e.what());
  }
  syncTexture(true);
}

void Model3dView::onPaintEvent(const model3d::PaintEvent& e)
{
  using K = model3d::PaintEvent;
  switch (e.kind) {
    case K::Pick: {
      Preferences& pref = Preferences::instance();
      const uint32_t c = e.color;
      const app::Color col = ((c >> 24) & 255) == 0
                               ? app::Color::fromMask()
                               : app::Color::fromRgb(c & 255, (c >> 8) & 255, (c >> 16) & 255, (c >> 24) & 255);
      if (e.secondary) pref.colorBar.bgColor(col);
      else pref.colorBar.fgColor(col);
      break;
    }
    case K::Begin:
      beginPaintTarget(e.secondary, m_ed.tool == model3d::ToolAction::Erase, e.atlas, e.mat);
      break;
    case K::Stamp: {
      Stroke* s = m_stroke.get();
      if (!s) break;
      const int w = s->work->width(), h = s->work->height();
      const doc::Palette* pal = s->spr->palette(doc::frame_t(s->frame));
      uint32_t pixel = s->pixel, rgba = s->rgba;
      // UV Editing showing this layer (or a group with it) shows the paint at once too
      // a material with its own art timeline may paint another frame than the one shown
      const bool sameFrame = s->frame == currentFrame() && !s->texDoc;
      bool onUv = false;
      for (const doc::Layer* l = s->layer; l && m_uvLayer && sameFrame; l = l->parent())
        if (l->id() == m_uvLayer) onUv = true;
      for (const model3d::Texel& t : e.texels)
        for (const auto& o : s->brush) {
          const int x = ((t.x + o.first) % w + w) % w, y = ((t.y + o.second) % h + h) % h;
          if (!s->texel(x, y, s->work.get(), pal, pixel, rgba)) continue;
          doc::put_pixel(s->work.get(), x, y, pixel);
          if (s->layer->isVisible() && sameFrame) m_ed.setTexel(x, y, rgba);   // the sprite seen through the layers
          for (int mi : s->mats) m_ed.setMatTexel(mi, x, y, rgba);
          if (onUv) m_ed.setUvTexel(x, y, rgba);
          s->touched = true;
        }
      invalidate();
      if (m_uvView) m_uvView->invalidate();
      if (m_camView) m_camView->invalidate();
      break;
    }
    case K::End:
      commitPaint("Paint on 3D Model");
      break;
    case K::Fill: {
      if (!beginPaintTarget(e.secondary, false, e.atlas, e.mat)) break;
      Stroke* s = m_stroke.get();
      doc::Image* img = s->work.get();
      auto get = [img](int x, int y) { return uint32_t(doc::get_pixel(img, x, y)); };
      std::vector<std::pair<int, int>> pts;
      for (const model3d::Texel& t : e.texels) {
        if (t.face == -1) pts.push_back({t.x, t.y});    // a texel of the selected faces
        else if (get(t.x, t.y) != s->pixel)
          for (const auto& p : m_ed.bleedFill(m_ed.fillTexels(get, t), {t.face})) pts.push_back(p);
      }
      // with a texture brush the fill is the tile, lined up with the texture origin
      const doc::Palette* pal = s->spr->palette(doc::frame_t(s->frame));
      uint32_t pixel = s->pixel, rgba = s->rgba;
      for (const auto& p : pts) {
        if (p.first < 0 || p.second < 0 || p.first >= img->width() || p.second >= img->height()) continue;
        if (!s->texel(p.first, p.second, img, pal, pixel, rgba)) continue;
        doc::put_pixel(img, p.first, p.second, pixel);
        s->touched = true;
      }
      commitPaint("Fill on 3D Model");
      break;
    }
    case K::Copy: {
      // an expression's drawing copied onto its other cells
      if (e.texels.size() < 2 || e.w < 1 || e.h < 1) break;
      if (!beginPaintTarget(false, false, true, e.mat)) break;
      Stroke* s = m_stroke.get();
      doc::Image* img = s->work.get();
      const int iw = img->width(), ih = img->height();
      auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < iw && y < ih; };
      const model3d::Texel src = e.texels[0];
      std::vector<std::pair<bool, uint32_t>> block(size_t(e.w) * e.h, {false, 0});
      for (int y = 0; y < e.h; ++y)
        for (int x = 0; x < e.w; ++x)
          if (in(src.x + x, src.y + y)) block[size_t(y) * e.w + x] = {true, uint32_t(doc::get_pixel(img, src.x + x, src.y + y))};
      for (size_t k = 1; k < e.texels.size(); ++k)
        for (int y = 0; y < e.h; ++y)
          for (int x = 0; x < e.w; ++x) {
            const auto& b = block[size_t(y) * e.w + x];
            const int dx = e.texels[k].x + x, dy = e.texels[k].y + y;
            if (!b.first || !in(dx, dy)) continue;
            doc::put_pixel(img, dx, dy, b.second);
            s->touched = true;
          }
      commitPaint("Copy Expression Drawing");
      break;
    }
  }
}

std::vector<model3d::HeaderItem> Model3dView::headerItems() const
{
  std::shared_ptr<she::Font> f = font();
  std::vector<model3d::HeaderItem> list = m_ed.headerItems([f](const std::string& s) {
    const std::string t = app::m3d::tr(s);
    return f ? f->textLength(t) : int(t.size()) * 6;
  });
  for (const model3d::HeaderItem& it : m_ed.timelineItems()) list.push_back(it);
  for (const model3d::HeaderItem& it : m_ed.audioItems()) list.push_back(it);
  // in the language of the program (the widths above were measured translated)
  for (model3d::HeaderItem& it : list) {
    it.text = app::m3d::tr(it.text);
    it.tip = app::m3d::tr(it.tip);
  }
  return list;
}

const model3d::HeaderItem* Model3dView::headerAt(const gfx::Point& p) const
{
  static std::vector<model3d::HeaderItem> items;
  items = headerItems();
  for (const model3d::HeaderItem& it : items)
    if (p.x >= it.x && p.y >= it.y && p.x < it.x + it.w && p.y < it.y + it.h)
      return &it;
  return nullptr;
}

void Model3dView::showMenu(const std::string& name, const gfx::Point& screenPos)
{
  const std::vector<model3d::MenuEntry> entries = m_ed.menuItems(name);
  if (entries.empty()) return;
  std::string chosen;
  {
    // an entry "sub:<menu>" opens that menu as a submenu (long menus stay on the screen)
    std::function<void(Menu&, const std::vector<model3d::MenuEntry>&, int)> fill =
      [&](Menu& menu, const std::vector<model3d::MenuEntry>& list, int depth) {
        for (const model3d::MenuEntry& e : list) {
          if (e.id.empty()) {
            menu.addChild(new MenuSeparator);
            continue;
          }
          const std::string text = app::m3d::tr(e.text);
          MenuItem* item = new MenuItem(e.shortcut.empty() ? text : text + "   (" + e.shortcut + ")");
          if (e.id.rfind("sub:", 0) == 0) {
            const std::vector<model3d::MenuEntry> sub = depth < 4 ? m_ed.menuItems(e.id.substr(4))
                                                                  : std::vector<model3d::MenuEntry>();
            if (sub.empty()) {
              delete item;
              continue;
            }
            Menu* submenu = new Menu;
            fill(*submenu, sub, depth + 1);
            item->setSubmenu(submenu);
            menu.addChild(item);
            continue;
          }
          item->setSelected(e.checked);
          item->setEnabled(e.enabled);
          const std::string id = e.id;
          item->Click.connect([&chosen, id] { chosen = id; });
          menu.addChild(item);
        }
      };
    Menu menu;
    fill(menu, entries, 0);
    menu.showPopup(screenPos);
  }
  requestFocus();
  if (chosen.rfind("ask:", 0) == 0) {
    const std::string id = chosen.substr(4);
    double v = m_ed.numberOf(id);
    const bool fps = id == "fps";
    if (askNumber(app::m3d::tr(fps ? "Frame rate" : "Grid size"),
                  app::m3d::tr(fps ? "Frames per second" : "Grid size (1 = 1/16 of a unit)"), v))
      m_ed.numberAction(id, v);
    requestFocus();
  }
  else if (!chosen.empty())
    m_ed.runAction(chosen);
  saveSettings();
  invalidate();
  openPendingMenu();
}

void Model3dView::openPendingMenu()
{
  if (m_ed.pendingMenu.empty()) return;
  const std::string name = m_ed.pendingMenu;
  m_ed.pendingMenu.clear();
  showMenu(name, ui::get_mouse_position());
  viewsChanged();
}

bool Model3dView::sideMouseDown(const gfx::Point& p)
{
  for (const model3d::SideItem& it : sideRows(m_ed)) {
    if (!(p.x >= it.x && p.y >= it.y && p.x < it.x + it.w && p.y < it.y + it.h)) continue;
    using K = model3d::SideItem;
    switch (it.kind) {
      case K::Tab: m_ed.runAction("sidetab:" + it.id); break;
      case K::Handle: m_ed.runAction(it.id == "close" ? "side:close" : "side:open"); break;
      case K::MatRow:
      case K::Toggle:
      case K::Button:
        if (it.id == "panel:outliner") toggleOutlinerView();
        else if (it.id == "panel:uv") toggleUvView();
        else if (it.id == "panel:campreview") toggleCameraView();
        else m_ed.runAction("side:" + it.id);
        break;
      case K::Choice: {
        // the arrows at the ends of the field pick the previous / next entry; the middle opens the list
        const int lw = sideLabelW(it);
        const int fx0 = it.x + lw, fx1 = it.x + it.w - 4;
        const int dir = p.x < fx0 + m_ed.ui(13) ? -1 : p.x >= fx1 - m_ed.ui(13) ? 1 : 0;
        if (dir == 0 || p.x < fx0) {
          showMenu("side:" + it.id, bounds().origin() + gfx::Point(fx0, it.y + it.h + 1));
          break;
        }
        const std::vector<model3d::MenuEntry> entries = m_ed.menuItems("side:" + it.id);
        std::vector<int> ok;
        int cur = -1;
        for (int i = 0; i < int(entries.size()); ++i) {
          if (entries[i].id.empty() || !entries[i].enabled) continue;
          if (entries[i].checked) cur = int(ok.size());
          ok.push_back(i);
        }
        if (ok.empty()) break;
        const int n = int(ok.size());
        const int next = cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
        const std::string chosen = entries[ok[next]].id;
        if (chosen.rfind("ask:", 0) != 0) m_ed.runAction(chosen);
        break;
      }
      case K::Cells:
        if (const int c = m_ed.cellAt(it, p.x, p.y)) m_ed.runAction("side:an.pickCell:" + std::to_string(c));
        break;
      case K::Text: {
        std::string s = m_ed.sideText(it.id);
        if (askText(it.label, it.label, s)) m_ed.sideSetText(it.id, s);
        requestFocus();
        break;
      }
      case K::Slider: {
        // a click on the bar sets the value there; dragging keeps setting it
        const int lw = sideLabelW(it);
        if (p.x < it.x + lw) break;
        auto s = std::make_unique<Scrub>();
        s->id = it.id;
        s->index = it.index;
        s->label = it.label;
        s->slider = s->moved = true;
        s->fx = it.x + lw;
        s->fw = it.w - lw - 4;
        s->lo = it.lo;
        s->hi = it.hi;
        m_ed.sideBeginEdit();
        m_ed.sideSet(it.id, it.index, s->at(p.x));
        m_scrub = std::move(s);
        viewsChanged();
        return true;
      }
      case K::Number: {
        // the field is the right part of the row; the label part does nothing
        if (p.x < it.x + sideLabelW(it)) break;
        auto s = std::make_unique<Scrub>();
        s->id = it.id;
        s->index = it.index;
        s->label = it.label;
        if (it.index >= 0) s->label = app::m3d::tr(it.id == "loc" ? "Location" : it.id == "rot" ? "Rotation" :
                                                   it.id == "scale" ? "Scale" : it.id == "dim" ? "Dimensions" :
                                                   it.id == "cur" ? "Cursor" : "Cursor Rotation") + " " + it.label;
        s->x0 = p.x;
        s->v0 = m_ed.sideValue(it.id, it.index);
        s->step = scrubStep(it.id);
        m_scrub = std::move(s);
        m_ed.sideBeginEdit();
        return true;
      }
      default: break;
    }
    saveSettings();
    return false;
  }
  return false;
}

int Model3dView::sideLabelW(const model3d::SideItem& it) const
{
  // as the reference: a column of 78 for the names, 16 for a single letter (X / Y / Z)
  if (it.kind == model3d::SideItem::Number && it.label.size() <= 1) return m_ed.ui(10);
  return std::min(m_ed.ui(52), it.w * 45 / 100);
}

void Model3dView::drawPrimPanel(Graphics* g, const gfx::Rect& rc)
{
  m_primRows.clear();
  m_primPanelRc = gfx::Rect();
  m_primCloseRc = gfx::Rect();
  if (!m_ed.primAdjustActive()) return;
  const model3d::Primitive kind = m_ed.primKind();
  const model3d::PrimitiveParams pr = m_ed.primParams();
  const std::vector<PrimField> fields = primFields(kind, pr);
  const int scale = std::max(1, m_ed.uiScale);
  const int pad = 6 * scale, rowH = 19 * scale, titleH = 21 * scale;
  const int pw = 176 * scale;
  const int ph = titleH + int(fields.size()) * rowH + pad;
  const int x = rc.x + m_ed.ui(40);
  const int bottom = rc.y + m_ed.height() - m_ed.timelineH() - m_ed.ui(8);
  const int y = bottom - ph;
  m_primPanelRc = gfx::Rect(x, y, pw, ph);
  const gfx::Color bg = gfx::rgba(40, 40, 46, 240), border = gfx::rgba(130, 130, 145),
                   text = gfx::rgba(232, 232, 238), dim = gfx::rgba(165, 165, 175);
  g->fillRect(border, m_primPanelRc);
  g->fillRect(bg, gfx::Rect(x + scale, y + scale, pw - 2 * scale, ph - 2 * scale));
  const int fh = font() ? font()->height() : 10;
  auto drawStr = [&](const std::string& t, const gfx::Color c, int tx, int ty, int th) {
    g->drawString(t, c, gfx::ColorNone, gfx::Point(tx, ty + (th - fh) / 2));
  };
  const std::string title = app::m3d::tr("Add") + " " + app::m3d::tr(model3d::primitiveName(kind));
  drawStr(title, text, x + pad, y, titleH);
  m_primCloseRc = gfx::Rect(x + pw - titleH, y, titleH, titleH);
  drawStr("x", dim, m_primCloseRc.x + (titleH - 8 * scale) / 2, y, titleH);
  const gfx::Color field = gfx::rgba(80, 80, 90), on = gfx::rgba(71, 114, 179);
  int ry = y + titleH;
  for (const PrimField& f : fields) {
    const gfx::Rect row(x + pad / 2, ry, pw - pad, rowH);
    drawStr(app::m3d::tr(f.label), dim, row.x + pad / 2, ry, rowH);
    // the value in a field box, like the sidebar numbers; the edited one is highlighted
    const int fw = std::max(56 * scale, pw / 3);
    const gfx::Rect fr(row.x + row.w - fw, ry + 2 * scale, fw - pad / 2, rowH - 4 * scale);
    const bool editing = (f.id == m_primEditId);
    g->fillRect(editing ? on : field, fr);
    if (editing) {
      const std::string shown = m_primEditText + "_";
      const int vw = font() ? font()->textLength(shown) : int(shown.size()) * 6;
      drawStr(shown, text, fr.x + std::max(2 * scale, fr.w - pad / 2 - vw), fr.y, fr.h);
    }
    else {
      const std::string val = primValueText(f.value, f.integer);
      const int vw = font() ? font()->textLength(val) : int(val.size()) * 6;
      drawStr(val, text, fr.x + std::max(2 * scale, fr.w - pad / 2 - vw), fr.y, fr.h);
    }
    m_primRows.push_back({f.id, row, fr});
    ry += rowH;
  }
}

bool Model3dView::primPanelMouseDown(const gfx::Point& p)
{
  if (!m_primPanelRc.contains(p)) return false;
  if (m_primCloseRc.contains(p)) {
    m_primEditId.clear();
    m_primEditText.clear();
    m_ed.deactivatePrimAdjust();
    invalidate();
    return true;
  }
  for (const PrimRow& row : m_primRows) {
    if (!row.rc.contains(p)) continue;
    // edit the value right here in the panel (no secondary dialog)
    const model3d::PrimitiveParams pr = m_ed.primParams();
    const std::vector<PrimField> fields = primFields(m_ed.primKind(), pr);
    for (const PrimField& f : fields)
      if (f.id == row.id) {
        m_primEditId = f.id;
        m_primEditText = primValueText(f.value, f.integer);
        m_primEditFresh = true;
      }
    requestFocus();
    invalidate();
    return true;
  }
  return true;   // clicks on the panel body do not fall through to the canvas
}

void Model3dView::drawSidebar(Graphics* g, const gfx::Rect& rc)
{
  const std::vector<model3d::SideItem> items = sideRows(m_ed);
  const gfx::Color bg = gfx::rgba(40, 40, 46), strip = gfx::rgba(30, 30, 35),
                   head = gfx::rgba(58, 58, 66), field = gfx::rgba(80, 80, 90), hot = gfx::rgba(104, 104, 116),
                   on = gfx::rgba(71, 114, 179), text = gfx::rgba(232, 232, 238), dim = gfx::rgba(165, 165, 175);
  auto fh = font() ? font()->height() : 10;
  auto tw = [this](const std::string& s) { return font() ? font()->textLength(s) : int(s.size()) * 6; };
  // text cut to fit
  auto fit = [&](std::string s, int w) {
    if (tw(s) <= w) return s;
    while (s.size() > 1 && tw(s + "..") > w) s.pop_back();
    return s + "..";
  };
  auto str = [&](const std::string& s, gfx::Color c, int x, int y, int h) {
    g->drawString(s, c, gfx::ColorNone, gfx::Point(x, y + (h - fh) / 2));
  };
  // a small filled triangle pointing left (-1) or right (1)
  auto tri = [&](int cx, int cy, int dir, gfx::Color c) {
    for (int i = 0; i < 4; ++i) {
      const int x = dir > 0 ? cx - 2 + i : cx + 1 - i;
      g->drawVLine(c, x, cy - 3 + i, 7 - 2 * i);
    }
  };
  const int x1 = rc.x + m_ed.width() - 2;
  const int top = rc.y + 6 + m_ed.headerH() + 4;
  const int bottom = rc.y + m_ed.height() - model3d::Editor::kFootH - m_ed.timelineH();   // never over the timeline
  if (m_ed.sideOpen && bottom > top) {
    const int x0 = rc.x + std::max(2, m_ed.width() - 2 - m_ed.ui(model3d::Editor::kSideW));
    const int tabX = x1 - m_ed.ui(model3d::Editor::kSideTabW);
    g->fillRect(bg, gfx::Rect(x0, top, tabX - x0, bottom - top));
    g->fillRect(strip, gfx::Rect(tabX, top, x1 - tabX, bottom - top));
  }
  // the rows are clipped to the panel
  const gfx::Rect clip(rc.x, top, rc.w, std::max(0, bottom - top));
  for (const model3d::SideItem& it : items) {
    const gfx::Rect b(rc.x + it.x, rc.y + it.y, it.w, it.h);
    using K = model3d::SideItem;
    if (it.kind != K::Handle && it.kind != K::Tab && !clip.contains(b)) continue;
    const int lw = sideLabelW(it);
    const gfx::Rect fr(b.x + lw, b.y + 1, b.w - lw - 4, b.h - 2);
    switch (it.kind) {
      case K::Handle:
        g->fillRect(it.id == "open" ? strip : field, b);
        tri(b.x + b.w / 2, b.y + b.h / 2, it.id == "open" ? -1 : 1, text);
        break;
      case K::Tab:
        if (it.on) {
          g->fillRect(hot, b);
          g->fillRect(on, gfx::Rect(b.x, b.y, 2, b.h));
        }
        str(fit(it.label, b.w - 4), it.on ? text : dim, b.x + (b.w - std::min(b.w - 4, tw(it.label))) / 2, b.y, b.h);
        break;
      case K::Head:
        g->fillRect(head, b);
        str(it.label, text, b.x + 6, b.y, b.h);
        break;
      case K::Info:
        str(fit(it.label, it.value.empty() ? b.w - 12 : lw - 8), dim, b.x + 6, b.y, b.h);
        if (!it.value.empty()) str(fit(it.value, b.w - lw - 6), text, b.x + lw, b.y, b.h);
        break;
      case K::Number:
      case K::Choice:
      case K::Text: {
        str(fit(it.label, lw - 8), dim, b.x + 6, b.y, b.h);
        g->fillRect(field, fr);
        if (it.kind == K::Choice) {
          // < value >  as the reference's choice fields
          tri(fr.x + 6, fr.y + fr.h / 2, -1, dim);
          tri(fr.x + fr.w - 7, fr.y + fr.h / 2, 1, dim);
          const std::string v = fit(it.value, fr.w - 28);
          str(v, text, fr.x + (fr.w - tw(v)) / 2, fr.y, fr.h);
        }
        else {
          const std::string v = fit(it.value, fr.w - 8);
          if (it.kind == K::Number) str(v, text, fr.x + (fr.w - tw(v)) / 2, fr.y, fr.h);
          else str(v, text, fr.x + 5, fr.y, fr.h);
        }
        break;
      }
      case K::Slider: {
        // the bar filled up to the value, the value over it
        str(fit(it.label, lw - 8), dim, b.x + 6, b.y, b.h);
        g->fillRect(field, fr);
        const double t = it.hi > it.lo ? std::max(0.0, std::min(1.0, (it.val - it.lo) / (it.hi - it.lo))) : 0;
        const int fill = int(std::lround(t * fr.w));
        if (fill > 0) g->fillRect(on, gfx::Rect(fr.x, fr.y, fill, fr.h));
        const std::string v = fit(it.value, fr.w - 8);
        str(v, text, fr.x + (fr.w - tw(v)) / 2, fr.y, fr.h);
        break;
      }
      case K::Toggle: {
        const int k = m_ed.ui(1), cs = 8 * k;
        const gfx::Rect cb(b.x + 6, b.y + (b.h - cs) / 2, cs, cs);
        g->fillRect(it.on ? on : field, cb);
        if (it.on)
          for (int i = 0; i < k; ++i) {
            g->drawLine(text, gfx::Point(cb.x + 2 * k, cb.y + 5 * k + i), gfx::Point(cb.x + 4 * k, cb.y + 8 * k + i));
            g->drawLine(text, gfx::Point(cb.x + 4 * k, cb.y + 8 * k + i), gfx::Point(cb.x + 8 * k, cb.y + 2 * k + i));
          }
        str(fit(it.label, b.w - cs - 15), text, b.x + cs + 11, b.y, b.h);
        break;
      }
      case K::MatRow: {
        // a material: its picture, its name, what uses it and its layer; the active one lit
        if (it.on) {
          g->fillRect(hot, gfx::Rect(b.x + 2, b.y + 1, b.w - 4, b.h - 2));
          g->fillRect(on, gfx::Rect(b.x + 2, b.y + 1, 2, b.h - 2));
        }
        const int ts = b.h - 6;
        const gfx::Rect tb(b.x + 7, b.y + 3, ts, ts);
        std::vector<uint32_t> px;
        if (ts > 0 && m_ed.materialThumbnail(it.index, ts, ts, px)) {
          she::Surface* sf = she::instance()->createRgbaSurface(ts, ts);
          sf->lock();
          for (int y = 0; y < ts; ++y) std::memcpy(sf->getData(0, y), &px[size_t(y) * ts], size_t(ts) * 4);
          sf->unlock();
          g->drawRgbaSurface(sf, tb.x, tb.y);
          sf->dispose();
        }
        g->drawRect(it.on ? on : head, tb);
        const int tx = tb.x + ts + 6, avail = b.x + b.w - 6 - tx;
        const int lh = (b.h - 2) / 2;
        // the selection uses it: a dot at the right of the name
        const int dot = it.current ? m_ed.ui(6) : 0;
        str(fit(it.label, avail - dot - (dot ? 4 : 0)), text, tx, b.y + 1, lh);
        if (dot) g->fillRect(gfx::rgba(240, 160, 60), gfx::Rect(b.x + b.w - 8 - dot, b.y + 1 + (lh - dot) / 2, dot, dot));
        str(fit(it.value + "  |  " + it.sub, avail), dim, tx, b.y + 1 + lh, lh);
        break;
      }
      case K::Cells: {
        // the expression picker: a thumbnail of each cell, the one shown now framed
        const int slot = std::max(1, m_ed.activeSlot);
        for (int j = 0; j < it.count; ++j) {
          int cx, cy, cw, ch;
          m_ed.cellBox(it, j, cx, cy, cw, ch);
          cx += rc.x;
          cy += rc.y;
          const int cell = it.index + j;
          std::vector<uint32_t> px;
          if (m_ed.cellThumbnail(slot, cell, cw, ch, px)) {
            she::Surface* sf = she::instance()->createRgbaSurface(cw, ch);
            sf->lock();
            for (int y = 0; y < ch; ++y) std::memcpy(sf->getData(0, y), &px[size_t(y) * cw], size_t(cw) * 4);
            sf->unlock();
            g->drawRgbaSurface(sf, cx, cy);
            sf->dispose();
          }
          else
            g->fillRect(field, gfx::Rect(cx, cy, cw, ch));
          const bool cur = cell == it.current;
          g->drawRect(cur ? on : head, gfx::Rect(cx, cy, cw, ch));
          if (cur) g->drawRect(on, gfx::Rect(cx + 1, cy + 1, cw - 2, ch - 2));
          const std::string n = std::to_string(cell);
          g->fillRect(cur ? on : head, gfx::Rect(cx + 1, cy + 1, tw(n) + 4, fh + 1));
          g->drawString(n, text, gfx::ColorNone, gfx::Point(cx + 3, cy + 1));
        }
        break;
      }
      case K::Button: {
        const gfx::Rect br(b.x + 2, b.y + 1, b.w - 4, b.h - 2);
        g->fillRect(it.on ? on : field, br);
        const std::string v = fit(it.label, br.w - 8);
        str(v, text, br.x + (br.w - tw(v)) / 2, br.y, br.h);
        break;
      }
    }
  }
}

namespace {

// the icons of the bar buttons, drawn with lines in a 20x20 box
void drawIcon(Graphics* g, const std::string& id, const gfx::Rect& b, gfx::Color c)
{
  const int x = b.x, y = b.y;
  auto line = [&](int x0, int y0, int x1, int y1) { g->drawLine(c, gfx::Point(x + x0, y + y0), gfx::Point(x + x1, y + y1)); };
  auto box = [&](int x0, int y0, int w, int h) { g->drawRect(c, gfx::Rect(x + x0, y + y0, w, h)); };
  auto fill = [&](int x0, int y0, int w, int h) { g->fillRect(c, gfx::Rect(x + x0, y + y0, w, h)); };
  auto ring = [&](int cx, int cy, int r) {
    for (int i = 0; i < 24; ++i) {
      const double a0 = i * 6.2831853 / 24, a1 = (i + 1) * 6.2831853 / 24;
      line(int(cx + r * std::cos(a0)), int(cy + r * std::sin(a0)), int(cx + r * std::cos(a1)), int(cy + r * std::sin(a1)));
    }
  };
  if (id == "vertex") { box(5, 5, 10, 10); fill(4, 13, 4, 4); }
  else if (id == "edge") { box(5, 5, 10, 10); fill(5, 5, 10, 2); fill(5, 5, 2, 10); }
  else if (id == "face") { box(5, 5, 10, 10); fill(7, 7, 7, 7); }
  // the tools of the Audio panel
  else if (id == "side:au.toolSelect") {   // an arrow
    for (int i = 0; i < 9; ++i) line(6, 3 + i, 6 + i * 2 / 3, 3 + i);
    line(6, 12, 6, 14); line(9, 11, 12, 16); line(10, 11, 13, 16);
  }
  else if (id == "side:au.toolRazor") {   // scissors
    ring(6, 14, 2); ring(14, 14, 2);
    line(7, 12, 14, 3); line(13, 12, 6, 3);
  }
  else if (id == "side:au.toolSpacer") {   // two blocks pushed apart
    fill(3, 5, 3, 10); fill(14, 5, 3, 10);
    line(7, 10, 13, 10); line(7, 10, 9, 8); line(7, 10, 9, 12); line(13, 10, 11, 8); line(13, 10, 11, 12);
  }
  else if (id == "side:au.toolRipple") {   // [<->]
    line(3, 4, 3, 16); line(3, 4, 5, 4); line(3, 16, 5, 16);
    line(16, 4, 16, 16); line(16, 4, 14, 4); line(16, 16, 14, 16);
    line(6, 10, 13, 10); line(6, 10, 8, 8); line(6, 10, 8, 12); line(13, 10, 11, 8); line(13, 10, 11, 12);
  }
  else if (id == "side:au.toolSlip") {   // a bar with arrows out
    fill(9, 4, 2, 12);
    line(3, 10, 7, 10); line(3, 10, 5, 8); line(3, 10, 5, 12);
    line(12, 10, 16, 10); line(16, 10, 14, 8); line(16, 10, 14, 12);
  }
  else if (id == "snap" || id == "side:au.snap") {   // a magnet
    fill(5, 5, 3, 7); fill(12, 5, 3, 7); fill(5, 12, 10, 3);
  }
  else if (id == "xray") { box(4, 4, 9, 9); box(7, 7, 9, 9); }
  else if (id == "timeline") {   // a strip of frames with a key
    box(3, 11, 14, 6); line(7, 11, 7, 16); line(11, 11, 11, 16);
    line(10, 3, 13, 6); line(13, 6, 10, 9); line(10, 9, 7, 6); line(7, 6, 10, 3);
  }
  else if (id == "tl:hide") { for (int i = 0; i < 4; ++i) line(6 + i, 8 + i, 13 - i, 8 + i); }
  else if (id == "tl:first" || id == "tl:last" || id == "tl:prev" || id == "tl:next") {
    const int s = (id == "tl:first" || id == "tl:prev") ? -1 : 1;
    for (int i = 0; i < 4; ++i) line(10 - s * (2 - i), 6 + i, 10 - s * (2 - i), 14 - i);
    if (id == "tl:first" || id == "tl:last") line(10 + s * 3, 6, 10 + s * 3, 14);
  }
  else if (id == "tl:play") { for (int i = 0; i < 5; ++i) line(7 + i, 5 + i, 7 + i, 15 - i); }
  else if (id == "tl:pause") { fill(6, 5, 3, 10); fill(11, 5, 3, 10); }
  else if (id == "tl:key" || id == "tl:unkey") {
    for (int i = 0; i < 4; ++i) { line(10 - i, 6 + i, 10 + i, 6 + i); line(10 - i, 14 - i, 10 + i, 14 - i); }
    if (id == "tl:unkey") { line(4, 16, 16, 4); line(5, 16, 16, 5); }
  }
  else if (id == "tl:newframe" || id == "tl:delframe") {   // a frame with + / -
    box(3, 4, 10, 12);
    line(11, 14, 17, 14); line(11, 15, 17, 15);
    if (id == "tl:newframe") { line(14, 11, 14, 17); line(13, 11, 13, 17); }
  }
  else if (id == "tl:auto") ring(10, 10, 4);
  else if (id == "gz_move" || id == "gz_all") {
    line(10, 3, 10, 16); line(3, 10, 16, 10);
    line(10, 3, 8, 5); line(10, 3, 12, 5); line(10, 16, 8, 14); line(10, 16, 12, 14);
    line(3, 10, 5, 8); line(3, 10, 5, 12); line(16, 10, 14, 8); line(16, 10, 14, 12);
    if (id == "gz_all") ring(10, 10, 5);
  }
  else if (id == "gz_rotate") { ring(10, 10, 6); line(14, 4, 16, 6); }
  // the mesh tools (Edit Mode)
  else if (id == "mt:extrude") {   // a face pulled up from a box
    box(3, 10, 14, 7); box(6, 3, 8, 5);
    line(10, 9, 10, 13); line(8, 11, 10, 9); line(12, 11, 10, 9);
  }
  else if (id == "mt:inset") { box(3, 3, 14, 14); box(7, 7, 6, 6); line(3, 3, 7, 7); line(16, 3, 12, 7); line(3, 16, 7, 12); line(16, 16, 12, 12); }
  else if (id == "mt:bevel") { line(3, 16, 3, 8); line(3, 8, 8, 3); line(8, 3, 16, 3); line(3, 16, 16, 16); line(16, 16, 16, 3); }
  else if (id == "mt:bevelverts") { line(3, 16, 3, 9); line(3, 9, 9, 3); line(9, 3, 16, 3); fill(2, 15, 3, 3); fill(15, 2, 3, 3); fill(15, 15, 3, 3); }
  else if (id == "mt:loopcut") { box(3, 3, 14, 14); line(10, 3, 10, 16); line(9, 3, 9, 16); }
  else if (id == "mt:knife") { line(3, 16, 13, 6); line(4, 16, 14, 6); line(13, 6, 16, 3); line(14, 6, 16, 4); line(12, 5, 15, 8); }
  else if (id == "mt:polybuild") { line(3, 16, 8, 4); line(8, 4, 16, 9); line(16, 9, 3, 16); fill(2, 15, 3, 3); fill(7, 3, 3, 3); fill(15, 8, 3, 3); }
  else if (id == "mt:smooth") {   // a wave
    for (int i = 0; i < 14; ++i)
      line(3 + i, int(10 + 4 * std::sin(i * 0.45)), 4 + i, int(10 + 4 * std::sin((i + 1) * 0.45)));
  }
  else if (id == "mt:edgeslide") { line(3, 14, 16, 14); line(3, 6, 16, 6); line(10, 6, 10, 14); line(10, 10, 13, 10); line(13, 10, 11, 8); line(13, 10, 11, 12); }
  else if (id == "mt:vertexslide") { line(3, 14, 16, 6); fill(8, 10, 3, 3); line(12, 6, 16, 6); line(16, 6, 16, 10); }
  else if (id == "mt:shrink") { ring(10, 10, 4); line(10, 1, 10, 4); line(10, 16, 10, 19); line(1, 10, 4, 10); line(16, 10, 19, 10); }
  else if (id == "mt:rip" || id == "mt:ripfill") {   // a torn edge
    line(3, 3, 7, 8); line(7, 8, 3, 13); line(3, 13, 7, 17);
    line(16, 3, 12, 8); line(12, 8, 16, 13); line(16, 13, 12, 17);
    if (id == "mt:ripfill") fill(9, 6, 2, 9);
  }
  else if (id == "gz_scale") { box(4, 8, 8, 8); box(10, 4, 6, 6); line(9, 11, 13, 7); }
}

} // namespace

void Model3dView::drawHeader(Graphics* g, const gfx::Rect& rc)
{
  const gfx::Color bg = gfx::rgba(46, 46, 54), bgHot = gfx::rgba(70, 70, 82),
                   bgOn = gfx::rgba(66, 104, 168), border = gfx::rgba(18, 18, 22, 255),
                   fg = gfx::rgba(230, 228, 236);
  const int th = font() ? font()->height() : 10;
  for (const model3d::HeaderItem& it : headerItems()) {
    const gfx::Rect b(rc.x + it.x, rc.y + it.y, it.w, it.h);
    g->fillRect(it.on ? bgOn : it.id == m_hotButton ? bgHot : bg, b);
    g->drawRect(border, b);
    auto arrow = [&](int cx, int cy, int dir) {
      for (int i = 0; i < 4; ++i) g->drawVLine(fg, dir > 0 ? cx - 2 + i : cx + 1 - i, cy - 3 + i, 7 - 2 * i);
    };
    if (!it.text.empty()) {
      const int tw = font() ? font()->textLength(it.text) : 0;
      const int tx = it.stepper ? b.x + (b.w - tw) / 2 : b.x + (it.menu ? 6 : (b.w - tw) / 2);
      g->drawString(it.text, fg, gfx::ColorNone, gfx::Point(tx, b.y + (b.h - th) / 2));
    }
    else {
      const gfx::Rect ib(b.x + (b.w - 20) / 2, b.y + (b.h - 20) / 2, 20, 20);
      // Play turns into Pause while the animation plays
      drawIcon(g, it.id == "tl:play" && it.on ? "tl:pause" : it.id, ib, fg);
    }
    if (it.stepper) {   // < value >
      arrow(b.x + 6, b.y + b.h / 2, -1);
      arrow(b.x + b.w - 7, b.y + b.h / 2, 1);
    }
    else if (it.menu) {   // a small arrow at the right
      const int ax = b.x + b.w - 11, ay = b.y + b.h / 2 - 1;
      for (int i = 0; i < 3; ++i)
        g->drawHLine(fg, ax + i, ay + i, 5 - 2 * i);
    }
  }
}

} // namespace app
