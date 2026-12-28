// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/brush_manager_view.h"

#include "app/app.h"
#include "app/app_menus.h"
#include "app/color_utils.h"
#include "app/context.h"
#include "app/document.h"
#include "app/file/file.h"
#include "app/file_selector.h"
#include "app/launcher.h"
#include "app/modules/gui.h"
#include "app/modules/i18n.h"
#include "app/pref/preferences.h"
#include "app/resource_finder.h"
#include "app/tools/active_tool.h"
#include "app/tools/ink.h"
#include "app/tools/tool.h"
#include "app/tools/tool_box.h"
#include "app/ui/context_bar.h"
#include "app/ui/document_view.h"
#include "app/ui/main_window.h"
#include "app/ui/skin/skin_theme.h"
#include "app/ui/workspace.h"
#include "app/ui/workspace_tabs.h"
#include "app/ui_context.h"
#include "app/util/new_image_from_mask.h"
#include "base/connection.h"
#include "base/fs.h"
#include "base/path.h"
#include "doc/brush.h"
#include "doc/cel.h"
#include "doc/image.h"
#include "doc/layer.h"
#include "doc/mask.h"
#include "doc/palette.h"
#include "doc/primitives.h"
#include "doc/site.h"
#include "doc/sprite.h"
#include "render/render.h"
#include "she/font.h"
#include "she/surface.h"
#include "she/system.h"
#include "ui/alert.h"
#include "ui/button.h"
#include "ui/combobox.h"
#include "ui/entry.h"
#include "ui/graphics.h"
#include "ui/grid.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/size_hint_event.h"
#include "ui/separator.h"
#include "ui/slider.h"
#include "ui/splitter.h"
#include "ui/tooltips.h"
#include "ui/system.h"
#include "ui/theme.h"
#include "ui/view.h"
#include "ui/window.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <sstream>

namespace app {

using namespace ui;
using namespace doc;

namespace {

BrushManagerView* g_view = nullptr;
base::ScopedConnection g_fgConn;

int scale() { return std::max(1, ui::guiscale()); }

color_t fgColor()
{
  return color_utils::color_for_image(Preferences::instance().colorBar.fgColor(), IMAGE_RGB);
}

// any image as RGBA (indexed images use the palette)
ImageRef toRgba(const Image* img, const Palette* pal)
{
  ImageRef out(Image::create(IMAGE_RGB, img->width(), img->height()));
  for (int y = 0; y < img->height(); ++y)
    for (int x = 0; x < img->width(); ++x) {
      const color_t c = get_pixel(img, x, y);
      color_t o = 0;
      switch (img->pixelFormat()) {
        case IMAGE_RGB: o = c; break;
        case IMAGE_GRAYSCALE:
          o = rgba(graya_getv(c), graya_getv(c), graya_getv(c), graya_geta(c));
          break;
        case IMAGE_INDEXED:
          o = (c == img->maskColor() || !pal) ? 0 : pal->getEntry(c);
          break;
        case IMAGE_BITMAP: o = c ? rgba(0, 0, 0, 255) : 0; break;
        default: break;
      }
      put_pixel(out.get(), x, y, o);
    }
  return out;
}

// the first frame of an image file, as RGBA
ImageRef loadPng(const std::string& path)
{
  std::unique_ptr<Document> doc(load_document(nullptr, path.c_str()));
  if (!doc) return ImageRef();
  const Sprite* spr = doc->sprite();
  ImageRef out(Image::create(IMAGE_RGB, spr->width(), spr->height()));
  clear_image(out.get(), 0);
  render::Render render;
  render.renderSprite(out.get(), spr, frame_t(0));
  return out;
}

bool savePng(const Image* rgba, const std::string& path)
{
  std::unique_ptr<Sprite> spr(Sprite::createBasicSprite(IMAGE_RGB, rgba->width(), rgba->height(), 256));
  if (Layer* layer = spr->folder()->getFirstLayer())
    if (layer->isImage())
      if (auto cel = layer->cel(frame_t(0)))
        copy_image(cel->image(), rgba);
  std::unique_ptr<Document> doc(new Document(spr.get()));
  spr.release();
  doc->setFilename(path);
  return save_document(UIContext::instance(), doc.get()) == 0 && base::is_file(path);
}

// a window with labelled text fields; false when cancelled
bool askFields(const std::string& title, std::vector<std::pair<std::string, std::string*>> fields)
{
  Window win(Window::WithTitleBar, title);
  auto* box = new Box(VERTICAL);
  auto* grid = new Grid(2, false);
  std::vector<Entry*> entries;
  for (auto& f : fields) {
    auto* entry = new Entry(256, "%s", f.second->c_str());
    entry->setExpansive(true);
    if (entries.empty()) entry->setFocusMagnet(true);
    grid->addChildInCell(new Label(f.first), 1, 1, LEFT | MIDDLE);
    grid->addChildInCell(entry, 1, 1, HORIZONTAL | MIDDLE);
    entries.push_back(entry);
  }
  auto* row = new Box(HORIZONTAL | HOMOGENEOUS);
  auto* ok = new Button("&OK");
  auto* cancel = new Button("&Cancel");
  ok->Click.connect([&win, ok](Event&) { win.closeWindow(ok); });
  cancel->Click.connect([&win, cancel](Event&) { win.closeWindow(cancel); });
  box->addChild(grid);
  row->addChild(ok);
  row->addChild(cancel);
  box->addChild(row);
  win.addChild(box);
  win.remapWindow();
  win.centerWindow();
  win.openWindowInForeground();
  if (win.closer() != ok) return false;
  for (size_t i = 0; i < fields.size(); ++i) *fields[i].second = entries[i]->text();
  return true;
}

// buttons as tall as the ones of the context bar (12 px at scale 1)
class MiniButton : public Button {
public:
  explicit MiniButton(const char* text) : Button(text) { setup_mini_look(this); }

protected:
  void onSizeHint(SizeHintEvent& ev) override
  {
    Button::onSizeHint(ev);
    const int k = scale();
    const int w = font()->textLength(text()) + 8 * k;
    ev.setSizeHint(gfx::Size(std::max(w, 12 * k), 12 * k));
  }
};

Button* miniButton(const char* text)
{
  return new MiniButton(text);
}

int toInt(const std::string& s, int def)
{
  try { return std::stoi(s); }
  catch (const std::exception&) { return def; }
}

void selectTool(const char* id)
{
  App* app = App::instance();
  if (tools::Tool* tool = app->toolBox()->getToolById(id))
    app->activeToolManager()->setSelectedTool(tool);
}

} // namespace

//////////////////////////////////////////////////////////////////////
// the library and its settings

BrushManager& BrushManager::instance()
{
  static BrushManager s;
  if (!s.m_loaded) {
    s.m_loaded = true;
    s.load();
    s.reload();
  }
  return s;
}

BrushManager::BrushManager() { }

std::string BrushManager::userFolder() const
{
  ResourceFinder rf(false);
  rf.includeUserDir("brushes");
  const std::string dir = rf.defaultFilename();
  if (!dir.empty() && !base::is_directory(dir)) {
    try { base::make_all_directories(dir); }
    catch (const std::exception&) { }
  }
  return dir;
}

void BrushManager::reload()
{
  std::string activeFile = active >= 0 && active < int(entries.size()) ? entries[active].file : "";
  entries.clear();
  active = -1;
  std::vector<std::pair<std::string, bool>> dirs;
  {
    ResourceFinder rf(false);
    rf.includeDataDir("brushes");
    // findFirst() only finds files: look for the folder by hand
    while (rf.next())
      if (base::is_directory(rf.filename())) {
        dirs.push_back({ rf.filename(), false });
        break;
      }
  }
  dirs.push_back({ userFolder(), true });
  for (const auto& d : dirs) {
    if (d.first.empty() || !base::is_directory(d.first)) continue;
    std::vector<std::string> files = base::list_files(d.first);
    std::sort(files.begin(), files.end());
    for (const auto& f : files) {
      brushlib::Entry e;
      if (!brushlib::parseFileName(f, e.number, e.name, e.tags)) continue;
      e.file = f;
      e.path = base::join_path(d.first, f);
      e.user = d.second;
      e.image = loadPng(e.path);
      if (!e.image) continue;
      entries.push_back(e);
    }
  }
  std::stable_sort(entries.begin(), entries.end(), [](const brushlib::Entry& a, const brushlib::Entry& b) {
    return a.number < b.number;
  });
  for (int i = 0; i < int(entries.size()); ++i)
    if (!activeFile.empty() && entries[i].file == activeFile) active = i;
}

void BrushManager::load()
{
  std::ifstream in(base::join_path(userFolder(), "config.txt"));
  std::string line;
  std::map<std::string, std::string> kv;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
  }
  auto num = [&](const char* k, int def) { return kv.count(k) ? toInt(kv[k], def) : def; };
  size = std::clamp(num("size", 16), 1, 64);
  round = num("round", 0) != 0;
  rot = (num("rot", 0) / 90 % 4) * 90;
  flipX = num("flipX", 0) != 0;
  flipY = num("flipY", 0) != 0;
  zoom = std::clamp(num("zoom", 1), 1, 3);
  jitterRot = num("jitterRot", 0) != 0;
  jitterFlipX = num("jitterFlipX", 0) != 0;
  jitterFlipY = num("jitterFlipY", 0) != 0;
  colorMode = std::clamp(num("colorMode", 0), 0, 2);
  tileGrid = num("tileGrid", 1) != 0;
}

void BrushManager::save() const
{
  std::ofstream out(base::join_path(userFolder(), "config.txt"));
  out << "size=" << size << "\nround=" << round << "\nrot=" << rot
      << "\nflipX=" << flipX << "\nflipY=" << flipY << "\nzoom=" << zoom
      << "\njitterRot=" << jitterRot << "\njitterFlipX=" << jitterFlipX
      << "\njitterFlipY=" << jitterFlipY << "\ncolorMode=" << colorMode
      << "\ntileGrid=" << tileGrid << "\n";
}

doc::ImageRef BrushManager::currentTile() const
{
  if (active < 0 || active >= int(entries.size())) return ImageRef();
  ImageRef t = brushlib::transformTile(entries[active].image.get(), flipX, flipY, rot);
  return zoom > 1 ? brushlib::zoomTile(t.get(), zoom) : t;
}

bool BrushManager::recolor(const Image* tile) const
{
  if (colorMode == 1) return false;
  if (colorMode == 2) return true;
  return tile && brushlib::isMonochrome(tile);
}

void BrushManager::apply()
{
  App* app = App::instance();
  ContextBar* bar = app ? app->contextBar() : nullptr;
  if (!bar) return;
  ImageRef tile = currentTile();
  if (!tile) {
    // the normal brush of the tool, with the size and shape chosen here
    if (tools::Tool* tool = app->activeTool()) {
      auto& pref = Preferences::instance().tool(tool).brush;
      pref.size(size);
      pref.type(round ? gen::BrushType::CIRCLE : gen::BrushType::SQUARE);
    }
    bar->setActiveBrush(ContextBar::createBrushFromPreferences());
    return;
  }
  const bool rc = recolor(tile.get());
  ImageRef tip = brushlib::buildTip(tile.get(), size, round, rc, fgColor());
  BrushRef brush(new Brush());
  brush->setImage(tip.get());
  brush->setTile(tile, rc);
  brush->setPatternOrigin(gfx::Point(0, 0));
  // painting tools only: other tools (selection, move...) switch to the pencil
  if (tools::Tool* tool = app->activeTool())
    if (!tool->getInk(0)->isPaint() && !tool->getInk(0)->isEraser())
      selectTool(tools::WellKnownTools::Pencil);
  bar->setActiveBrush(brush);
}

void BrushManager::release()
{
  active = -1;
  apply();
}

void BrushManager::strokeEnded()
{
  if (active < 0 || !(jitterRot || jitterFlipX || jitterFlipY)) return;
  static std::mt19937 rng{ std::random_device{}() };
  const int oldRot = rot;
  const bool oldX = flipX, oldY = flipY;
  for (int i = 0; i < 10; ++i) {
    if (jitterRot) rot = int(rng() % 4) * 90;
    if (jitterFlipX) flipX = rng() % 2;
    if (jitterFlipY) flipY = rng() % 2;
    if (rot != oldRot || flipX != oldX || flipY != oldY) break;
  }
  apply();
}

int BrushManager::nextNumber() const
{
  int n = 0;
  for (const auto& e : entries) n = std::max(n, e.number);
  return n + 1;
}

bool BrushManager::addImage(const Image* rgba, const std::string& name,
                            const std::vector<std::string>& tags, std::string& error, int number)
{
  const gfx::Rect vis = brushlib::visibleBounds(rgba);
  if (vis.isEmpty()) {
    error = "The image is empty.";
    return false;
  }
  const std::string dir = userFolder();
  if (dir.empty()) {
    error = "The brush folder could not be created.";
    return false;
  }
  std::string path = base::join_path(dir, brushlib::makeFileName(number > 0 ? number : nextNumber(), name, tags));
  if (!savePng(rgba, path)) {
    error = "The brush could not be saved:\n" + path;
    return false;
  }
  return true;
}

bool BrushManager::remove(int index, std::string& error)
{
  if (index < 0 || index >= int(entries.size())) return false;
  if (!entries[index].user) {
    error = "Bundled brushes cannot be removed.";
    return false;
  }
  try {
    base::delete_file(entries[index].path);
  }
  catch (const std::exception& ex) {
    error = ex.what();
    return false;
  }
  if (active == index) active = -1;
  else if (active > index) --active;
  entries.erase(entries.begin() + index);
  return true;
}

//////////////////////////////////////////////////////////////////////
// the grid of thumbnails

class BrushGrid : public Widget {
public:
  BrushGrid() : Widget(kGenericWidget) { }
  ~BrushGrid() { clearThumbs(); }

  std::vector<int> shown;        // entry indexes that pass the filter
  std::function<void(int)> Pick;  // entry index

  void rebuild()
  {
    BrushManager& bm = BrushManager::instance();
    shown.clear();
    for (int i = 0; i < int(bm.entries.size()); ++i)
      if (brushlib::matches(bm.entries[i], bm.search, bm.tag)) shown.push_back(i);
    clearThumbs();
    m_hot = -1;
    invalidate();
  }

  int cell() const { return 30 * scale(); }
  int columns() const { return std::max(1, (bounds().w - 4 * scale()) / cell()); }

protected:
  void onSizeHint(SizeHintEvent& ev) override
  {
    const int cols = std::max(1, (bounds().w > 0 ? bounds().w : 200) / cell());
    const int rows = std::max(1, (int(shown.size()) + cols - 1) / cols);
    ev.setSizeHint(gfx::Size(cell(), rows * cell() + 4 * scale()));
  }

  bool onProcessMessage(Message* msg) override
  {
    switch (msg->type()) {
      case kMouseMoveMessage: {
        const int hot = hitTest(static_cast<MouseMessage*>(msg)->position());
        if (hot != m_hot) { m_hot = hot; invalidate(); }
        break;
      }
      case kMouseLeaveMessage:
        if (m_hot != -1) { m_hot = -1; invalidate(); }
        break;
      case kMouseDownMessage: {
        const int i = hitTest(static_cast<MouseMessage*>(msg)->position());
        if (i >= 0 && Pick) Pick(shown[i]);
        return true;
      }
      default: break;
    }
    return Widget::onProcessMessage(msg);
  }

  void onPaint(PaintEvent& ev) override
  {
    Graphics* g = ev.graphics();
    auto theme = static_cast<skin::SkinTheme*>(this->theme());
    const gfx::Rect rc = clientBounds();
    g->fillRect(theme->colors.editorFace(), rc);
    BrushManager& bm = BrushManager::instance();
    const int k = scale(), c = cell(), cols = columns();
    if (shown.empty()) {
      g->drawString(app::i18n(bm.entries.empty() ? "No brushes" : "No brush matches"), theme->colors.text(),
                    gfx::ColorNone, gfx::Point(rc.x + 6 * k, rc.y + 6 * k));
      return;
    }
    if (m_thumbs.size() != shown.size()) m_thumbs.assign(shown.size(), nullptr);
    for (int n = 0; n < int(shown.size()); ++n) {
      const brushlib::Entry& e = bm.entries[shown[n]];
      gfx::Rect cellRc(rc.x + 2 * k + (n % cols) * c, rc.y + 2 * k + (n / cols) * c, c, c);
      gfx::Rect box = cellRc.shrink(2 * k);
      g->fillRect(gfx::rgba(40, 40, 46), box);
      if (!m_thumbs[n]) m_thumbs[n] = makeThumb(e.image.get(), box.w - 2 * k, box.h - 2 * k);
      if (m_thumbs[n]) g->drawRgbaSurface(m_thumbs[n], box.x + k, box.y + k);
      const bool on = shown[n] == bm.active;
      if (on) {
        g->drawRect(gfx::rgba(255, 196, 40), box);
        g->drawRect(gfx::rgba(255, 196, 40), gfx::Rect(box).shrink(1));
      }
      else if (n == m_hot) {
        g->drawRect(gfx::rgba(64, 220, 255), box);
      }
      else {
        g->drawRect(gfx::rgba(20, 20, 24), box);
      }
      // the brush number in the corner
      char num[16];
      std::snprintf(num, sizeof(num), "%d", e.number);
      g->fillRect(gfx::rgba(0, 0, 0, 160), gfx::Rect(box.x + 1, box.y + 1, font()->textLength(num) + 2 * k, 8 * k + 2));
      g->drawString(num, gfx::rgba(255, 255, 255), gfx::ColorNone, gfx::Point(box.x + 1 + k, box.y + 1));
    }
  }

private:
  int hitTest(const gfx::Point& p) const
  {
    const gfx::Rect rc = bounds();
    const int k = scale(), c = cell(), cols = columns();
    const int x = p.x - rc.x - 2 * k, y = p.y - rc.y - 2 * k;
    if (x < 0 || y < 0) return -1;
    const int col = x / c, row = y / c;
    if (col >= cols) return -1;
    const int i = row * cols + col;
    return i < int(shown.size()) ? i : -1;
  }

  // the tile repeated over a checkerboard, nearest-neighbour scaled
  she::Surface* makeThumb(const Image* tile, int w, int h)
  {
    if (!tile || w < 1 || h < 1) return nullptr;
    she::Surface* s = she::instance()->createRgbaSurface(w, h);
    const int z = std::max(1, std::min(w, h) / std::max(1, std::max(tile->width(), tile->height())));
    const int k = scale();
    s->lock();
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const bool dark = ((x / (4 * k)) + (y / (4 * k))) % 2;
        int r = dark ? 150 : 190, gg = r, b = r;
        const color_t t = get_pixel(tile, (x / z) % tile->width(), (y / z) % tile->height());
        const int a = rgba_geta(t);
        r = (rgba_getr(t) * a + r * (255 - a)) / 255;
        gg = (rgba_getg(t) * a + gg * (255 - a)) / 255;
        b = (rgba_getb(t) * a + b * (255 - a)) / 255;
        s->putPixel(gfx::rgba(r, gg, b), x, y);
      }
    s->unlock();
    return s;
  }

  void clearThumbs()
  {
    for (auto* s : m_thumbs) if (s) s->dispose();
    m_thumbs.clear();
  }

  std::vector<she::Surface*> m_thumbs;
  int m_hot = -1;
};

//////////////////////////////////////////////////////////////////////
// the tiling preview: the brush texture repeated, as it paints

class TilingPreview : public Widget {
public:
  TilingPreview() : Widget(kGenericWidget) { }

protected:
  void onSizeHint(SizeHintEvent& ev) override
  {
    ev.setSizeHint(gfx::Size(64 * scale(), 96 * scale()));
  }

  void onPaint(PaintEvent& ev) override
  {
    Graphics* g = ev.graphics();
    auto theme = static_cast<skin::SkinTheme*>(this->theme());
    const gfx::Rect rc = clientBounds();
    g->fillRect(gfx::rgba(40, 40, 46), rc);
    BrushManager& bm = BrushManager::instance();
    ImageRef tile = bm.currentTile();
    const int k = scale();
    if (!tile) {
      g->drawString(app::i18n("Choose a texture brush"), theme->colors.text(), gfx::ColorNone,
                    gfx::Point(rc.x + 6 * k, rc.y + 6 * k));
      return;
    }
    const bool rc2 = bm.recolor(tile.get());
    const color_t fg = fgColor();
    const int tw = tile->width(), th = tile->height();
    // big enough pixels to see the pattern, at least 3 repeats across
    const int z = std::max(1, std::min(8 * k, rc.w / std::max(1, tw * 3)));
    for (int y = 0; y < rc.h; y += z)
      for (int x = 0; x < rc.w; x += z) {
        color_t t = get_pixel(tile.get(), (x / z) % tw, (y / z) % th);
        const int a = rgba_geta(t);
        if (a == 0) {
          const bool dark = ((x / (8 * k)) + (y / (8 * k))) % 2;
          g->fillRect(dark ? gfx::rgba(150, 150, 150) : gfx::rgba(190, 190, 190), gfx::Rect(rc.x + x, rc.y + y, z, z));
          continue;
        }
        if (rc2) t = rgba(rgba_getr(fg), rgba_getg(fg), rgba_getb(fg), a);
        g->fillRect(gfx::rgba(rgba_getr(t), rgba_getg(t), rgba_getb(t)), gfx::Rect(rc.x + x, rc.y + y, z, z));
      }
    if (bm.tileGrid) {
      const gfx::Color line = gfx::rgba(255, 64, 160);
      for (int x = 0; x < rc.w; x += tw * z) g->drawVLine(line, rc.x + x, rc.y, rc.h);
      for (int y = 0; y < rc.h; y += th * z) g->drawHLine(line, rc.x, rc.y + y, rc.w);
    }
  }
};

//////////////////////////////////////////////////////////////////////
// the tab

BrushManagerView::BrushManagerView()
  : Box(VERTICAL)
{
  g_view = this;
  setExpansive(true);
  BrushManager& bm = BrushManager::instance();
  const int k = scale();
  setChildSpacing(2 * k);
  setBorder(gfx::Border(4 * k));

  // top: status, filter and the grid; bottom: the controls, scrolling
  // when the tab is short. A splitter divides them.
  auto* split = new Splitter(Splitter::ByPercentage, VERTICAL);
  split->setExpansive(true);
  split->setPosition(55);
  auto* top = new Box(VERTICAL);
  top->setChildSpacing(2 * k);
  auto* lower = new Box(VERTICAL);
  lower->setChildSpacing(2 * k);
  lower->setBorder(gfx::Border(0, 2 * k, 2 * k, 0));
  auto* lowerView = new View();
  lowerView->attachToView(lower);
  lowerView->setExpansive(true);
  split->addChild(top);
  split->addChild(lowerView);
  addChild(split);
  auto* tips = new TooltipManager();
  addChild(tips);

  m_status = new Label("");
  top->addChild(m_status);

  m_search = new Entry(128, "");
  tips->addTooltipFor(m_search, "Search by name or tag", BOTTOM);
  m_tags = new ComboBox();
  top->addChild(m_search);
  top->addChild(m_tags);

  m_grid = new BrushGrid();
  m_gridView = new View();
  m_gridView->attachToView(m_grid);
  m_gridView->setExpansive(true);
  top->addChild(m_gridView);

  // size, tip shape, color and quick actions
  auto* sizeRow = new Box(HORIZONTAL);
  auto* minus = miniButton("-");
  m_size = new Slider(1, 64, bm.size);
  m_size->setExpansive(true);
  m_size->setMinSize(gfx::Size(20 * k, 0));
  auto* plus = miniButton("+");
  tips->addTooltipFor(m_size, "Tip size (+ / -)", BOTTOM);
  sizeRow->addChild(minus);
  sizeRow->addChild(m_size);
  sizeRow->addChild(plus);
  lower->addChild(sizeRow);

  m_round = new CheckBox("Round tip");
  m_color = new ComboBox();
  m_color->addItem("Auto color");
  m_color->addItem("Original");
  m_color->addItem("Main color");
  tips->addTooltipFor(m_color, "Auto: one-color brushes paint with the main color", BOTTOM);
  lower->addChild(m_round);
  lower->addChild(m_color);

  auto* quick = new Box(HORIZONTAL | HOMOGENEOUS);
  auto* quick2 = new Box(HORIZONTAL | HOMOGENEOUS);
  // short labels: the tab is often narrow; tooltips say what they do
  auto* rotate = miniButton("R");
  auto* fx = miniButton("H");
  auto* fy = miniButton("V");
  auto* eraser = miniButton("E");
  auto* pencil = miniButton("B");
  auto* normal = miniButton("X");
  for (Button* b : { rotate, fx, fy }) quick->addChild(b);
  for (Button* b : { eraser, pencil, normal }) quick2->addChild(b);
  lower->addChild(quick);
  lower->addChild(quick2);
  tips->addTooltipFor(rotate, "Rotate 90\xc2\xb0", BOTTOM);
  tips->addTooltipFor(fx, "Flip horizontally", BOTTOM);
  tips->addTooltipFor(fy, "Flip vertically", BOTTOM);
  tips->addTooltipFor(eraser, "Eraser tool", BOTTOM);
  tips->addTooltipFor(pencil, "Pencil tool with this brush", BOTTOM);
  tips->addTooltipFor(normal, "Back to the normal brush", BOTTOM);

  // dynamics
  auto* dyn = new Box(VERTICAL);
  {
    auto* reset = miniButton("Reset");
    tips->addTooltipFor(reset, "No rotation, flips or zoom", BOTTOM);
    dyn->addChild(reset);
    auto* zr = new Box(HORIZONTAL);
    m_zoom = new ComboBox();
    m_zoom->addItem("1x");
    m_zoom->addItem("2x");
    m_zoom->addItem("3x");
    m_zoom->setExpansive(true);
    zr->addChild(new Label("Zoom"));
    zr->addChild(m_zoom);
    dyn->addChild(zr);
    dyn->addChild(new Label("Jitter per stroke:"));
    m_jRot = new CheckBox("Rotation");
    m_jFlipX = new CheckBox("Flip H");
    m_jFlipY = new CheckBox("Flip V");
    dyn->addChild(m_jRot);
    dyn->addChild(m_jFlipX);
    dyn->addChild(m_jFlipY);
    reset->Click.connect([this](Event&) {
      BrushManager& b = BrushManager::instance();
      b.rot = 0; b.flipX = b.flipY = false; b.zoom = 1;
      b.apply(); refresh();
    });
  }
  // tiling
  auto* til = new Box(VERTICAL);
  {
    m_preview = new TilingPreview();
    m_gridLines = new CheckBox("Tile edges");
    til->addChild(m_preview);
    til->addChild(m_gridLines);
    m_gridLines->Click.connect([this](Event&) {
      BrushManager::instance().tileGrid = m_gridLines->isSelected();
      refresh();
    });
  }
  // library
  auto* lib = new Box(VERTICAL);
  {
    auto* fromSel = miniButton("From Selection");
    auto* slice = miniButton("Slice Tileset");
    auto* import = miniButton("Import Image");
    auto* rm = miniButton("Remove");
    auto* row = new Box(HORIZONTAL | HOMOGENEOUS);
    auto* folder = miniButton("Folder");
    tips->addTooltipFor(fromSel, "New brush from the selected area", BOTTOM);
    tips->addTooltipFor(slice, "Cut the sprite into tiles, one brush each", BOTTOM);
    tips->addTooltipFor(rm, "Remove the chosen brush (only your own)", BOTTOM);
    tips->addTooltipFor(folder, "Open the folder of your brushes", BOTTOM);
    auto* reload = miniButton("Reload");
    row->addChild(folder);
    row->addChild(reload);
    for (Widget* w : { (Widget*)fromSel, (Widget*)slice, (Widget*)import, (Widget*)rm, (Widget*)row }) lib->addChild(w);
    fromSel->Click.connect([this](Event&) { newFromSelection(); });
    slice->Click.connect([this](Event&) { sliceSheet(); });
    import->Click.connect([this](Event&) { importImage(); });
    rm->Click.connect([this](Event&) { removeActive(); });
    folder->Click.connect([](Event&) { launcher::open_folder(BrushManager::instance().userFolder()); });
    reload->Click.connect([this](Event&) {
      BrushManager::instance().reload();
      refresh();
    });
  }
  // the modules, one below the other
  lower->addChild(new Separator("Dynamics", HORIZONTAL));
  lower->addChild(dyn);
  lower->addChild(new Separator("Tiling", HORIZONTAL));
  lower->addChild(til);
  lower->addChild(new Separator("Library", HORIZONTAL));
  lower->addChild(lib);

  // events
  m_grid->Pick = [this](int index) { choose(index); };
  m_search->Change.connect([this] {
    BrushManager::instance().search = m_search->text();
    m_grid->rebuild();
    m_gridView->updateView();
  });
  m_tags->Change.connect([this] {
    if (m_syncing) return;
    const int i = m_tags->getSelectedItemIndex();
    BrushManager::instance().tag = i <= 0 ? "" : m_tags->getItemText(i);
    m_grid->rebuild();
    m_gridView->updateView();
  });
  m_size->Change.connect([this] {
    if (m_syncing) return;
    BrushManager::instance().size = m_size->getValue();
    BrushManager::instance().apply();
    updateStatus();
    m_preview->invalidate();
  });
  minus->Click.connect([this](Event&) { changeSize(-1); });
  plus->Click.connect([this](Event&) { changeSize(1); });
  m_round->Click.connect([this](Event&) {
    BrushManager::instance().round = m_round->isSelected();
    BrushManager::instance().apply();
    refresh();
  });
  m_color->Change.connect([this] {
    if (m_syncing) return;
    BrushManager::instance().colorMode = m_color->getSelectedItemIndex();
    BrushManager::instance().apply();
    refresh();
  });
  m_zoom->Change.connect([this] {
    if (m_syncing) return;
    BrushManager::instance().zoom = m_zoom->getSelectedItemIndex() + 1;
    BrushManager::instance().apply();
    refresh();
  });
  auto jitter = [this](CheckBox* cb, bool BrushManager::*field) {
    cb->Click.connect([this, cb, field](Event&) {
      BrushManager::instance().*field = cb->isSelected();
      refresh();
    });
  };
  jitter(m_jRot, &BrushManager::jitterRot);
  jitter(m_jFlipX, &BrushManager::jitterFlipX);
  jitter(m_jFlipY, &BrushManager::jitterFlipY);
  rotate->Click.connect([this](Event&) {
    BrushManager& b = BrushManager::instance();
    b.rot = (b.rot + 90) % 360;
    b.apply(); refresh();
  });
  fx->Click.connect([this](Event&) {
    BrushManager& b = BrushManager::instance();
    b.flipX = !b.flipX;
    b.apply(); refresh();
  });
  fy->Click.connect([this](Event&) {
    BrushManager& b = BrushManager::instance();
    b.flipY = !b.flipY;
    b.apply(); refresh();
  });
  eraser->Click.connect([](Event&) { selectTool(tools::WellKnownTools::Eraser); });
  pencil->Click.connect([](Event&) {
    selectTool(tools::WellKnownTools::Pencil);
    BrushManager::instance().apply();
  });
  normal->Click.connect([this](Event&) {
    BrushManager::instance().release();
    refresh();
  });

  // one-color brushes follow the main color
  g_fgConn = Preferences::instance().colorBar.fgColor.AfterChange.connect([] {
    BrushManager& b = BrushManager::instance();
    if (b.active >= 0) b.apply();
    if (g_view) g_view->m_preview->invalidate();
  });

  refresh();
}

BrushManagerView::~BrushManagerView()
{
  if (g_view == this) g_view = nullptr;
  g_fgConn.disconnect();
  BrushManager::instance().save();
}

BrushManagerView* BrushManagerView::current()
{
  return g_view;
}

void BrushManagerView::show()
{
  MainWindow* win = App::instance()->mainWindow();
  if (!win) return;
  Workspace* ws = win->getWorkspace();
  // the tab whose document is painted (none: the Home tab)
  WorkspaceView* source = UIContext::instance()->activeView() ? ws->activeView() : nullptr;
  if (!g_view) {
    auto* view = new BrushManagerView();
    if (WorkspaceView* active = ws->activeView()) {
      ws->addViewBeside(view, active, ui::RIGHT);
      // the docked side starts at 30%: give the grid a bit more room
      for (Widget* w = view->parent(); w; w = w->parent())
        if (auto* sp = dynamic_cast<Splitter*>(w)) {
          sp->setPosition(60);
          break;
        }
    }
    else
      ws->addView(view);
  }
  if (source && source != g_view) g_view->m_source = source;
  ws->setActiveView(g_view);
  win->getTabsBar()->selectTab(g_view);
}

DocumentView* BrushManagerView::boundDocumentView()
{
  MainWindow* win = App::instance()->mainWindow();
  if (!win) return nullptr;
  Workspace* ws = win->getWorkspace();
  // the source can be closed: use it only if it is still in the workspace
  DocumentView* first = nullptr;
  bool found = false;
  for (WorkspaceView* v : *ws) {
    if (v == m_source) { found = true; break; }
    if (!first) first = dynamic_cast<DocumentView*>(v);
  }
  if (!found) m_source = first;
  if (!m_source) return nullptr;
  // a 3D view gives its hidden 2D editor (outside the loop: it can change the workspace)
  auto* doc = dynamic_cast<DocumentView*>(m_source);
  return doc ? doc : m_source->boundDocumentView();
}

void BrushManagerView::closeView()
{
  MainWindow* win = App::instance()->mainWindow();
  if (!win || !g_view) return;
  BrushManagerView* v = g_view;
  win->getWorkspace()->removeView(v);
  g_view = nullptr;
  v->deferDelete();
}

void BrushManagerView::onStrokeEnd()
{
  BrushManager& bm = BrushManager::instance();
  if (bm.active < 0) return;
  bm.strokeEnded();
  if (g_view) g_view->refresh();
}

std::string BrushManagerView::getTabText()
{
  return "Brushes";
}

TabIcon BrushManagerView::getTabIcon()
{
  return TabIcon::NONE;
}

void BrushManagerView::onWorkspaceViewSelected()
{
  refresh();
}

bool BrushManagerView::onCloseView(Workspace* workspace, bool quitting)
{
  workspace->removeView(this);
  deferDelete();
  if (g_view == this) g_view = nullptr;
  return true;
}

void BrushManagerView::onTabPopup(Workspace* workspace)
{
  Menu* menu = AppMenus::instance()->getTabPopupMenu();
  if (menu) menu->showPopup(ui::get_mouse_position());
}

bool BrushManagerView::onProcessMessage(Message* msg)
{
  if (msg->type() == kKeyDownMessage && !m_search->hasFocus()) {
    const auto* km = static_cast<KeyMessage*>(msg);
    const int ch = km->unicodeChar();
    if (ch == '+' || ch == '=' || ch == ']') { changeSize(1); return true; }
    if (ch == '-' || ch == '_' || ch == '[') { changeSize(-1); return true; }
  }
  return Box::onProcessMessage(msg);
}

void BrushManagerView::changeSize(int delta)
{
  BrushManager& bm = BrushManager::instance();
  bm.size = std::clamp(bm.size + delta, 1, 64);
  bm.apply();
  refresh();
}

void BrushManagerView::choose(int index)
{
  BrushManager& bm = BrushManager::instance();
  // clicking the brush in use goes back to the normal brush
  if (index == bm.active) bm.release();
  else {
    bm.active = index;
    bm.apply();
  }
  refresh();
}

void BrushManagerView::syncControls()
{
  BrushManager& bm = BrushManager::instance();
  m_syncing = true;
  m_size->setValue(bm.size);
  m_round->setSelected(bm.round);
  m_color->setSelectedItemIndex(bm.colorMode);
  m_zoom->setSelectedItemIndex(bm.zoom - 1);
  m_jRot->setSelected(bm.jitterRot);
  m_jFlipX->setSelected(bm.jitterFlipX);
  m_jFlipY->setSelected(bm.jitterFlipY);
  m_gridLines->setSelected(bm.tileGrid);
  // the tag list
  const std::vector<std::string> tags = brushlib::allTags(bm.entries);
  m_tags->removeAllItems();
  m_tags->addItem("All tags");
  int sel = 0;
  for (int i = 0; i < int(tags.size()); ++i) {
    m_tags->addItem("#" + tags[i]);
    if (tags[i] == bm.tag) sel = i + 1;
  }
  if (sel == 0) bm.tag.clear();
  m_tags->setSelectedItemIndex(sel);
  m_syncing = false;
}

void BrushManagerView::updateStatus()
{
  BrushManager& bm = BrushManager::instance();
  std::string s = std::to_string(bm.size) + " px  " + (bm.round ? "round" : "square");
  if (bm.active >= 0 && bm.active < int(bm.entries.size())) {
    const brushlib::Entry& e = bm.entries[bm.active];
    s += "  |  " + e.name;
    for (const auto& t : e.tags) s += " #" + t;
    if (bm.rot) s += "  " + std::to_string(bm.rot) + "\xc2\xb0";
    if (bm.flipX) s += "  \xe2\x87\x84";
    if (bm.flipY) s += "  \xe2\x87\x85";
  }
  else {
    s += "  |  normal brush";
  }
  m_status->setText(s);
}

void BrushManagerView::refresh()
{
  syncControls();
  // the tag combobox sets the filter: rebuild after it
  m_grid->rebuild();
  m_gridView->updateView();
  updateStatus();
  m_preview->invalidate();
  layout();
  invalidate();
}

void BrushManagerView::newFromSelection()
{
  Context* ctx = UIContext::instance();
  Document* doc = ctx->activeDocument();
  if (!doc || !doc->isMaskVisible()) {
    Alert::show("Brushes<<Select an area of the sprite first.||&OK");
    return;
  }
  Site site = ctx->activeSite();
  ImageRef img(new_image_from_mask(site, doc->mask()));
  if (!img) return;
  ImageRef rgba = toRgba(img.get(), doc->sprite()->palette(site.frame()));
  std::string name = "Brush", tags = "";
  if (!askFields("New Brush", { { "Name:", &name }, { "Tags (#a #b):", &tags } })) return;
  BrushManager& bm = BrushManager::instance();
  std::string error;
  if (!bm.addImage(rgba.get(), name, brushlib::parseTags(tags), error)) {
    Alert::show("%s", ("Brushes<<" + error + "||&OK").c_str());
    return;
  }
  bm.reload();
  bm.active = int(bm.entries.size()) - 1;
  for (int i = 0; i < int(bm.entries.size()); ++i)
    if (bm.entries[i].number == bm.nextNumber() - 1) bm.active = i;
  bm.apply();
  refresh();
}

void BrushManagerView::sliceSheet()
{
  Context* ctx = UIContext::instance();
  Document* doc = ctx->activeDocument();
  if (!doc) {
    Alert::show("Brushes<<Open the tileset sprite first.||&OK");
    return;
  }
  const Sprite* spr = doc->sprite();
  std::string group = base::get_file_title(doc->filename());
  if (group.empty()) group = "Tile";
  std::string tw = "16", th = "16", border = "0", spacing = "0", ox = "0", oy = "0";
  if (!askFields("Slice Tileset into Brushes", {
        { "Name:", &group }, { "Tile width:", &tw }, { "Tile height:", &th },
        { "Border:", &border }, { "Spacing:", &spacing },
        { "Offset X:", &ox }, { "Offset Y:", &oy } }))
    return;
  ImageRef sheet(Image::create(IMAGE_RGB, spr->width(), spr->height()));
  clear_image(sheet.get(), 0);
  render::Render().renderSprite(sheet.get(), spr, ctx->activeSite().frame());
  const std::vector<gfx::Rect> parts = brushlib::gridSlices(sheet.get(), toInt(tw, 16), toInt(th, 16),
                                                            toInt(border, 0), toInt(spacing, 0),
                                                            toInt(ox, 0), toInt(oy, 0));
  if (parts.empty()) {
    Alert::show("Brushes<<No tiles with pixels were found.||&OK");
    return;
  }
  BrushManager& bm = BrushManager::instance();
  int n = 0;
  std::string error;
  // numbered in a row from the first free number: the library is read again once, at the end
  const int first = bm.nextNumber();
  for (const gfx::Rect& rc : parts) {
    ImageRef part = brushlib::crop(sheet.get(), rc);
    if (!bm.addImage(part.get(), group + " " + std::to_string(n + 1), { "tileset" }, error, first + n)) break;
    ++n;
  }
  if (!error.empty()) Alert::show("%s", ("Brushes<<" + error + "||&OK").c_str());
  bm.reload();
  refresh();
  char msg[128];
  std::snprintf(msg, sizeof(msg), "Brushes<<%d brushes were added.||&OK", n);
  Alert::show("%s", msg);
}

void BrushManagerView::importImage()
{
  const std::string path = show_file_selector("Import Brush Image", "", "png,bmp,gif,jpg,jpeg,ase,aseprite",
                                              FileSelectorType::Open);
  if (path.empty()) return;
  ImageRef img = loadPng(path);
  if (!img) {
    Alert::show("Brushes<<The image could not be loaded.||&OK");
    return;
  }
  int number;
  std::string name;
  std::vector<std::string> tags;
  if (!brushlib::parseFileName(base::replace_extension(base::get_file_name(path), "png"), number, name, tags)) {
    name = base::get_file_title(path);
  }
  std::string tagText;
  for (const auto& t : tags) tagText += "#" + t + " ";
  if (!askFields("Import Brush Image", { { "Name:", &name }, { "Tags (#a #b):", &tagText } })) return;
  BrushManager& bm = BrushManager::instance();
  std::string error;
  if (!bm.addImage(img.get(), name, brushlib::parseTags(tagText), error)) {
    Alert::show("%s", ("Brushes<<" + error + "||&OK").c_str());
    return;
  }
  bm.reload();
  refresh();
}

void BrushManagerView::removeActive()
{
  BrushManager& bm = BrushManager::instance();
  if (bm.active < 0) {
    Alert::show("Brushes<<Choose the brush to remove first.||&OK");
    return;
  }
  const std::string name = bm.entries[bm.active].name;
  if (Alert::show("%s", ("Brushes<<Remove the brush \"" + name + "\"?||&Yes||&No").c_str()) != 1) return;
  std::string error;
  const int index = bm.active;
  bm.release();
  if (!bm.remove(index, error)) Alert::show("%s", ("Brushes<<" + error + "||&OK").c_str());
  refresh();
}

} // namespace app
