// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_outliner_view.h"

#include "app/app.h"
#include "app/app_menus.h"
#include "app/document.h"
#include "app/ui/main_window.h"
#include "app/ui/model3d_view.h"
#include "app/ui/model3d_i18n.h"
#include "app/ui/workspace.h"
#include "she/font.h"
#include "ui/button.h"
#include "ui/combobox.h"
#include "ui/entry.h"
#include "ui/graphics.h"
#include "ui/label.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/system.h"
#include "ui/tooltips.h"

#include <algorithm>
#include <cmath>

namespace app {

using namespace ui;

namespace {

const gfx::Color kBg = gfx::rgba(40, 40, 46), kAlt = gfx::rgba(44, 44, 51), kSel = gfx::rgba(51, 77, 128),
                 kAct = gfx::rgba(71, 114, 179), kActOnly = gfx::rgba(60, 60, 72), kText = gfx::rgba(225, 225, 232),
                 kDim = gfx::rgba(130, 130, 140), kBox = gfx::rgba(120, 160, 230, 50),
                 kBoxLine = gfx::rgba(140, 180, 255), kOrange = gfx::rgba(240, 160, 70),
                 kGreen = gfx::rgba(110, 200, 120), kBlue = gfx::rgba(120, 170, 240), kRed = gfx::rgba(230, 110, 110);

void line(Graphics* g, gfx::Color c, int x0, int y0, int x1, int y1)
{
  g->drawLine(c, gfx::Point(x0, y0), gfx::Point(x1, y1));
}

// small icons of the items, drawn with lines around (cx, cy)
void drawIcon(Graphics* g, const std::string& kind, int cx, int cy, bool dim)
{
  auto col = [dim](gfx::Color c) { return dim ? kDim : c; };
  if (kind == "obj" || kind == "cat_obj") {
    const gfx::Color c = col(kOrange);
    line(g, c, cx - 5, cy + 4, cx + 5, cy + 4);
    line(g, c, cx - 5, cy + 4, cx, cy - 5);
    line(g, c, cx + 5, cy + 4, cx, cy - 5);
    g->fillRect(c, gfx::Rect(cx - 1, cy, 3, 3));
  }
  else if (kind == "mesh") {
    const gfx::Color c = col(kGreen);
    line(g, c, cx - 5, cy + 4, cx + 5, cy + 4);
    line(g, c, cx - 5, cy + 4, cx - 1, cy - 5);
    line(g, c, cx - 1, cy - 5, cx + 5, cy + 4);
    line(g, c, cx - 1, cy - 5, cx + 1, cy + 4);
  }
  else if (kind == "cam" || kind == "camdata") {
    const gfx::Color c = col(kind == "cam" ? kOrange : kGreen);
    g->drawRect(c, gfx::Rect(cx - 6, cy - 3, 8, 7));
    for (int i = 0; i < 4; ++i) g->drawVLine(c, cx + 2 + i, cy - i, 1 + 2 * i);
  }
  else if (kind == "light") {
    // a bulb: a round glass and its base
    const gfx::Color c = col(kOrange);
    g->drawRect(c, gfx::Rect(cx - 3, cy - 5, 7, 6));
    g->drawHLine(c, cx - 2, cy + 2, 5);
    g->drawHLine(c, cx - 1, cy + 4, 3);
  }
  else if (kind == "scene") {
    const gfx::Color c = col(kText);
    g->drawRect(c, gfx::Rect(cx - 5, cy - 4, 11, 9));
    line(g, c, cx - 5, cy - 1, cx + 5, cy - 1);
  }
  else if (kind == "image") {
    const gfx::Color c = col(kRed);
    g->drawRect(c, gfx::Rect(cx - 5, cy - 4, 11, 9));
    line(g, c, cx - 4, cy + 3, cx - 1, cy);
    line(g, c, cx - 1, cy, cx + 4, cy + 3);
  }
  else if (kind == "arm" || kind == "bone") {
    // a bone: a long diamond (the armature: with a dot at the root)
    const gfx::Color c = col(kind == "arm" ? kOrange : kText);
    line(g, c, cx - 5, cy + 4, cx - 2, cy - 1);
    line(g, c, cx - 5, cy + 4, cx + 1, cy + 2);
    line(g, c, cx - 2, cy - 1, cx + 5, cy - 4);
    line(g, c, cx + 1, cy + 2, cx + 5, cy - 4);
    if (kind == "arm") g->fillRect(c, gfx::Rect(cx - 6, cy + 3, 3, 3));
  }
  else if (kind == "action") {
    // a keyframe diamond
    const gfx::Color c = col(gfx::rgba(240, 200, 60));
    for (int i = 0; i <= 4; ++i) g->drawHLine(c, cx - i, cy - 4 + i, 2 * i + 1);
    for (int i = 0; i < 4; ++i) g->drawHLine(c, cx - 3 + i, cy + 1 + i, 7 - 2 * i);
  }
  else if (kind == "expr") {
    // a face: two eyes and a mouth
    const gfx::Color c = col(kGreen);
    g->drawRect(c, gfx::Rect(cx - 5, cy - 5, 11, 11));
    g->fillRect(c, gfx::Rect(cx - 3, cy - 2, 2, 2));
    g->fillRect(c, gfx::Rect(cx + 2, cy - 2, 2, 2));
    line(g, c, cx - 2, cy + 2, cx + 2, cy + 2);
  }
  else if (kind == "file") {
    const gfx::Color c = col(kText);
    g->drawRect(c, gfx::Rect(cx - 4, cy - 5, 9, 11));
  }
  else
    g->fillRect(col(kDim), gfx::Rect(cx - 2, cy - 2, 5, 5));
}

void drawEye(Graphics* g, int cx, int cy, bool open, gfx::Color c)
{
  const double pi = 3.14159265358979;
  if (open) {
    int px = cx - 6, py = cy;
    for (int i = 1; i <= 16; ++i) {
      const double a = pi * i / 8;
      const int x = int(std::lround(cx - 6 * std::cos(a))), y = int(std::lround(cy - 4 * std::sin(a)));
      line(g, c, px, py, x, y);
      px = x;
      py = y;
    }
    g->fillRect(c, gfx::Rect(cx - 1, cy - 1, 3, 3));
  }
  else {
    int px = cx - 6, py = cy + 1;
    for (int i = 1; i <= 8; ++i) {
      const double a = pi * i / 8;
      const int x = int(std::lround(cx - 6 * std::cos(a))), y = int(std::lround(cy + 1 + 3 * std::sin(a)));
      line(g, c, px, py, x, y);
      px = x;
      py = y;
    }
    for (int dx : {-4, 0, 4}) line(g, c, cx + dx, cy + 3, cx + int(dx * 1.3), cy + 6);
  }
}

void drawCameraToggle(Graphics* g, int cx, int cy, gfx::Color c)
{
  g->drawRect(c, gfx::Rect(cx - 6, cy - 3, 8, 7));
  for (int i = 0; i < 4; ++i) g->drawVLine(c, cx + 2 + i, cy - i, 1 + 2 * i);
}

void drawPointer(Graphics* g, int cx, int cy, gfx::Color c)
{
  for (int i = 0; i < 8; ++i) g->drawHLine(c, cx - 3, cy - 6 + i, i + 1);
  line(g, c, cx, cy + 1, cx + 2, cy + 6);
}

void drawArrow(Graphics* g, int cx, int cy, bool open, gfx::Color c)
{
  if (open)
    for (int i = 0; i < 4; ++i) g->drawHLine(c, cx - 3 + i, cy - 2 + i, 7 - 2 * i);
  else
    for (int i = 0; i < 4; ++i) g->drawVLine(c, cx - 2 + i, cy - 3 + i, 7 - 2 * i);
}

model3d::MouseEvent eventOf(Widget* w, MouseMessage* mm)
{
  model3d::MouseEvent e;
  const gfx::Point p = mm->position() - w->bounds().origin();
  e.x = p.x;
  e.y = p.y;
  e.button = mm->left() ? model3d::Button::Left : mm->right() ? model3d::Button::Right
           : mm->middle() ? model3d::Button::Middle : model3d::Button::None;
  e.mods.shift = mm->shiftPressed();
  e.mods.ctrl = mm->ctrlPressed();
  e.mods.alt = mm->altPressed();
  return e;
}

} // namespace

// the tree of the Outliner
class Model3dOutlinerTree : public Widget {
public:
  explicit Model3dOutlinerTree(Model3dOutlinerView* view)
    : Widget(kGenericWidget)
    , m_view(view)
  {
    setFocusStop(true);
    setExpansive(true);
  }

protected:
  bool onProcessMessage(Message* msg) override
  {
    Model3dView* owner = m_view->owner();
    model3d::Outliner* ol = m_view->outliner();
    if (!owner || !ol) return Widget::onProcessMessage(msg);
    switch (msg->type()) {
      case kMouseDownMessage:
      case kDoubleClickMessage: {
        requestFocus();
        auto* mm = static_cast<MouseMessage*>(msg);
        std::string renameKey, renameName;
        bool menu = false;
        ol->onRenameRequest = [&](const std::string& k, const std::string& n) {
          renameKey = k;
          renameName = n;
        };
        ol->onContextMenu = [&](double, double) { menu = true; };
        ol->resize(bounds().w, bounds().h);
        ol->mouseDown(eventOf(this, mm), msg->type() == kDoubleClickMessage);
        ol->onRenameRequest = nullptr;
        ol->onContextMenu = nullptr;
        if (!renameKey.empty())
          rename(renameKey, renameName);
        else if (menu)
          showContextMenu(mm->position());
        else
          captureMouse();
        owner->viewsChanged();
        return true;
      }
      case kMouseMoveMessage: {
        auto* mm = static_cast<MouseMessage*>(msg);
        if (ol->mouseMove(eventOf(this, mm))) invalidate();
        // the popup of a row's toggle (eye, camera, arrow)
        const gfx::Point p = mm->position() - bounds().origin();
        const std::string hot = toggleAt(p);
        if (hot != m_hotToggle) {
          m_hotToggle = hot;
          m_hotPos = p;
          invalidate();
        }
        return true;
      }
      case kMouseLeaveMessage:
        if (!m_hotToggle.empty()) {
          m_hotToggle.clear();
          invalidate();
        }
        break;
      case kMouseUpMessage:
        if (hasCapture()) releaseMouse();
        ol->mouseUp(eventOf(this, static_cast<MouseMessage*>(msg)));
        owner->viewsChanged();
        return true;
      case kMouseWheelMessage: {
        auto* mm = static_cast<MouseMessage*>(msg);
        ol->resize(bounds().w, bounds().h);
        ol->wheel(mm->wheelDelta().y);
        invalidate();
        return true;
      }
      case kKeyDownMessage: {
        if (!hasFocus()) break;
        auto* km = static_cast<KeyMessage*>(msg);
        model3d::KeyEvent e = Model3dView::keyEventOf(km);
        if (km->scancode() == kKeyF2) e.key = "f2";
        if (e.key.empty()) break;
        std::string renameKey, renameName;
        ol->onRenameRequest = [&](const std::string& k, const std::string& n) {
          renameKey = k;
          renameName = n;
        };
        ol->resize(bounds().w, bounds().h);
        const bool used = ol->keyDown(e);
        ol->onRenameRequest = nullptr;
        if (!renameKey.empty()) rename(renameKey, renameName);
        if (used) {
          owner->viewsChanged();
          return true;
        }
        break;
      }
      default:
        break;
    }
    return Widget::onProcessMessage(msg);
  }

  void onPaint(PaintEvent& ev) override
  {
    Graphics* g = ev.graphics();
    const gfx::Rect rc = clientBounds();
    g->fillRect(kBg, rc);
    model3d::Outliner* ol = m_view->outliner();
    if (!m_view->owner() || !ol) return;
    ol->resize(rc.w, rc.h);
    const std::vector<model3d::OutlinerRow> rows = ol->rows();
    const int rh = model3d::Outliner::kRowH;
    const int fh = font() ? font()->height() : 10;
    auto tw = [this](const std::string& s) { return font() ? font()->textLength(s) : int(s.size()) * 6; };
    auto fit = [&](std::string s, int w) {
      if (w <= 0) return std::string();
      if (tw(s) <= w) return s;
      while (s.size() > 1 && tw(s + "..") > w) s.pop_back();
      return s + "..";
    };
    const std::vector<char> toggles = ol->toggleKinds();
    int i = 0;
    for (const model3d::OutlinerRow& r : rows) {
      ++i;
      if (r.y + rh < 0 || r.y > rc.h) continue;
      const int y = rc.y + r.y;
      if (i % 2 == 0) g->fillRect(kAlt, gfx::Rect(rc.x, y, rc.w, rh));
      if (r.selected || r.active)
        g->fillRect(r.active ? (r.selected ? kAct : kActOnly) : kSel, gfx::Rect(rc.x, y, rc.w, rh));
      int x = rc.x + 4 + r.depth * model3d::Outliner::kIndent;
      if (r.hasKids) drawArrow(g, x + 5, y + rh / 2, r.open, kText);
      x += model3d::Outliner::kArrowW;
      drawIcon(g, r.kind == "cat" ? r.icon : r.kind, x + 7, y + rh / 2, r.dim);
      x += model3d::Outliner::kIconW;
      const bool users = r.users >= 0;
      const int right = users ? model3d::Outliner::kUsersW
                      : r.toggles ? int(toggles.size()) * model3d::Outliner::kTogW + 6 : 6;
      // the names of the categories are translated, the names of things are not
      std::string name = r.kind == "cat" || r.kind == "scene" || r.kind == "file" ? app::m3d::tr(r.name) : r.name;
      if (r.activeCamera) name += "  " + app::m3d::tr("(active)");
      g->drawString(fit(name, rc.x + rc.w - right - x), r.dim ? kDim : kText, gfx::ColorNone,
                    gfx::Point(x, y + (rh - fh) / 2));
      if (r.toggles)
        for (char k : toggles) {
          if (k == 'r' && !r.renderToggle) continue;
          const int cx = rc.x + ol->toggleCenter(k), cy = y + rh / 2;
          const bool off = k == 'h' ? r.hidden : k == 'r' ? r.noRender : r.noSelect;
          const gfx::Color c = off ? kDim : kText;
          if (k == 'h')
            drawEye(g, cx, cy, !off, c);
          else if (k == 'r')
            drawCameraToggle(g, cx, cy, c);
          else
            drawPointer(g, cx, cy, c);
        }
      if (r.drop) g->drawRect(kText, gfx::Rect(rc.x + 1, y, rc.w - 2, rh));
      if (r.fakeable) {
        // the fake user shield: an F, lit when on
        const int fx = rc.x + rc.w - model3d::Outliner::kUsersW - 12;
        g->drawString("F", r.fake ? kText : kDim, gfx::ColorNone, gfx::Point(fx, y + (rh - fh) / 2));
        if (r.fake) g->drawRect(kText, gfx::Rect(fx - 3, y + 2, tw("F") + 6, rh - 4));
      }
      if (users) {
        const std::string u = std::to_string(r.users);
        g->drawString(u, r.users == 0 ? kRed : kDim, gfx::ColorNone,
                      gfx::Point(rc.x + rc.w - 14 - tw(u), y + (rh - fh) / 2));
      }
    }
    if (!m_hotToggle.empty() && font()) {
      const char k = m_hotToggle[0];
      const std::string t1 = app::m3d::tr(k == 'h' ? "Hide in Viewport" : k == 'r' ? "Disable in Renders" : "Disable Selection");
      const std::string t2 = app::m3d::tr(k == 'h' ? "Shows or hides it in the 3D view."
                                 : k == 'r' ? "Leaves it out of the rendered images." : "It cannot be clicked in the 3D view.");
      const int bw = std::max(tw(t1), tw(t2)) + 12, bh = 2 * (fh + 2) + 8;
      int bx = rc.x + m_hotPos.x - bw - 8, by = rc.y + m_hotPos.y + 14;
      bx = std::max(rc.x + 2, bx);
      if (by + bh > rc.y + rc.h) by = rc.y + m_hotPos.y - bh - 6;
      g->fillRect(gfx::rgba(24, 24, 30), gfx::Rect(bx, by, bw, bh));
      g->drawRect(gfx::rgba(110, 110, 125), gfx::Rect(bx, by, bw, bh));
      g->drawString(t1, gfx::rgba(240, 238, 246), gfx::ColorNone, gfx::Point(bx + 6, by + 4));
      g->drawString(t2, gfx::rgba(170, 168, 180), gfx::ColorNone, gfx::Point(bx + 6, by + 4 + fh + 2));
    }
    if (rows.size() <= 1 && ol->mode == model3d::Outliner::Mode::Orphan)
      g->drawString(app::m3d::tr("No orphan data"), kDim, gfx::ColorNone, gfx::Point(rc.x + 10, rc.y + int(rows.size()) * rh + 8));
    else if (rows.empty())
      g->drawString(app::m3d::tr("Nothing found"), kDim, gfx::ColorNone, gfx::Point(rc.x + 10, rc.y + 8));
    int x0, y0, x1, y1;
    if (ol->boxing(x0, y0, x1, y1)) {
      const gfx::Rect b(rc.x + x0, rc.y + y0, x1 - x0 + 1, y1 - y0 + 1);
      g->fillRect(kBox, b);
      g->drawRect(kBoxLine, b);
    }
    // the scroll bar
    const int total = int(rows.size()) * rh;
    if (total > rc.h) {
      const int bh = std::max(16, rc.h * rc.h / total);
      const int by = (rc.h - bh) * ol->scroll() / std::max(1, total - rc.h);
      g->fillRect(gfx::rgba(255, 255, 255, 60), gfx::Rect(rc.x + rc.w - 4, rc.y + by, 3, bh));
    }
  }

private:
  void rename(const std::string& key, const std::string& name)
  {
    if (hasCapture()) releaseMouse();
    std::string s = name;
    if (Model3dView::askTextDialog(app::m3d::tr("Rename"), app::m3d::tr("Name"), s)) m_view->outliner()->rename(key, s);
    requestFocus();
  }

  void showContextMenu(const gfx::Point& pos)
  {
    if (hasCapture()) releaseMouse();
    model3d::Outliner* ol = m_view->outliner();
    const std::vector<model3d::MenuEntry> entries = ol->contextMenu();
    std::string chosen;
    {
      Menu menu;
      for (const model3d::MenuEntry& e : entries) {
        if (e.id.empty()) {
          menu.addChild(new MenuSeparator);
          continue;
        }
        const std::string text = app::m3d::tr(e.text);
        MenuItem* item = new MenuItem(e.shortcut.empty() ? text : text + "   (" + e.shortcut + ")");
        item->setEnabled(e.enabled);
        const std::string id = e.id;
        item->Click.connect([&chosen, id] { chosen = id; });
        menu.addChild(item);
      }
      menu.showPopup(pos);
    }
    requestFocus();
    if (chosen.empty()) return;
    std::string renameKey, renameName;
    ol->onRenameRequest = [&](const std::string& k, const std::string& n) {
      renameKey = k;
      renameName = n;
    };
    ol->runAction(chosen);
    ol->onRenameRequest = nullptr;
    if (!renameKey.empty()) rename(renameKey, renameName);
  }

  // the toggle of a row under p (widget coordinates): "<kind>#<row key>", or ""
  std::string toggleAt(const gfx::Point& p) const
  {
    model3d::Outliner* ol = m_view->outliner();
    if (!ol || !m_view->owner()) return "";
    const int rh = model3d::Outliner::kRowH;
    for (const model3d::OutlinerRow& r : ol->rows()) {
      if (!r.toggles || p.y < r.y || p.y >= r.y + rh) continue;
      for (char k : ol->toggleKinds())
        if ((k != 'r' || r.renderToggle) && std::abs(p.x - ol->toggleCenter(k)) <= model3d::Outliner::kTogW / 2) return std::string(1, k) + "#" + r.key;
    }
    return "";
  }

  Model3dOutlinerView* m_view;
  std::string m_hotToggle;
  gfx::Point m_hotPos;
};

Model3dOutlinerView::Model3dOutlinerView(Model3dView* owner)
  : Box(VERTICAL)
  , m_owner(owner)
  , m_ol(new model3d::Outliner(owner->editor()))
  , m_mode(new ComboBox)
  , m_search(new Entry(256, ""))
  , m_sync(new CheckBox(app::m3d::tr("Sync")))
  , m_tree(new Model3dOutlinerTree(this))
{
  setExpansive(true);
  auto* bar = new Box(HORIZONTAL);
  auto* bar2 = new Box(HORIZONTAL);
  for (auto m : {model3d::Outliner::Mode::ViewLayer, model3d::Outliner::Mode::DataBlocks,
                 model3d::Outliner::Mode::Orphan})
    m_mode->addItem(app::m3d::tr(model3d::Outliner::modeName(m)));
  m_mode->setSelectedItemIndex(0);
  m_search->setExpansive(true);
  m_mode->setExpansive(true);
  m_sync->setSelected(true);
  auto* purge = new Button(app::m3d::tr("Purge"));
  // row 1: what is shown and the selection sync; row 2: the search and Purge
  bar->addChild(m_mode);
  bar->addChild(m_sync);
  bar2->addChild(new Label(app::m3d::tr("Find")));
  bar2->addChild(m_search);
  bar2->addChild(purge);
  addChild(bar);
  addChild(bar2);
  addChild(m_tree);
  // what the controls do, when the mouse rests on them
  auto* tips = new TooltipManager();
  addChild(tips);
  tips->addTooltipFor(m_mode, app::m3d::tr("Display Mode\nView Layer: the scene; Data Blocks: all the data;\nOrphan Data: data nothing uses"), BOTTOM);
  tips->addTooltipFor(m_sync, app::m3d::tr("Sync Selection\nselecting here selects in the 3D view, and back"), BOTTOM);
  tips->addTooltipFor(m_search, app::m3d::tr("Find\nshows only the items whose name has this text"), BOTTOM);
  tips->addTooltipFor(purge, app::m3d::tr("Purge\ndeletes the data nothing uses (Orphan Data)"), BOTTOM);
  m_ol->imageName = owner->document()->name();

  // the choice is applied after the list closes (changing widgets inside
  // the combobox's own signal is not safe)
  m_mode->Change.connect([this] {
    const int i = m_mode->getSelectedItemIndex();
    m_ol->mode = i == 1 ? model3d::Outliner::Mode::DataBlocks
               : i == 2 ? model3d::Outliner::Mode::Orphan : model3d::Outliner::Mode::ViewLayer;
    m_tree->invalidate();
  });
  m_search->Change.connect([this] {
    m_ol->search = m_search->text();
    m_tree->invalidate();
  });
  m_sync->Click.connect([this](Event&) {
    m_ol->sync = m_sync->isSelected();
    m_tree->invalidate();
  });
  purge->Click.connect([this](Event&) {
    m_ol->purge();
    if (m_owner) m_owner->viewsChanged();
  });
}

Model3dOutlinerView::~Model3dOutlinerView()
{
  if (m_owner) m_owner->outlinerViewClosed(this);
}

void Model3dOutlinerView::refresh()
{
  m_tree->invalidate();
}

void Model3dOutlinerView::ownerClosed()
{
  m_owner = nullptr;
  close();
}

void Model3dOutlinerView::rebind(Model3dView* owner)
{
  if (!owner || m_owner == owner || m_closing) return;
  // the Outliner holds its editor by reference: remake it on the new owner's
  // editor, keeping the display mode, search and sync choice
  std::unique_ptr<model3d::Outliner> ol(new model3d::Outliner(owner->editor()));
  if (m_ol) {
    ol->mode = m_ol->mode;
    ol->search = m_ol->search;
    ol->sync = m_ol->sync;
    ol->resize(m_ol->width(), m_ol->height());
    ol->setScroll(m_ol->scroll());
  }
  m_ol = std::move(ol);
  m_owner = owner;
  m_ol->imageName = owner->document()->name();
  refresh();
}

std::string Model3dOutlinerView::getTabText()
{
  return m_owner ? m_owner->document()->name() + " (" + app::m3d::tr("Outliner") + ")" : app::m3d::tr("Outliner");
}

TabIcon Model3dOutlinerView::getTabIcon()
{
  return TabIcon::NONE;
}

void Model3dOutlinerView::onWorkspaceViewSelected()
{
  m_tree->requestFocus();
  m_tree->invalidate();
}

bool Model3dOutlinerView::onCloseView(Workspace* workspace, bool quitting)
{
  m_closing = true;
  if (m_owner) {
    m_owner->outlinerViewClosed(this);
    m_owner = nullptr;
  }
  workspace->removeView(this);
  deferDelete();
  return true;
}

void Model3dOutlinerView::onTabPopup(Workspace* workspace)
{
  Menu* menu = AppMenus::instance()->getTabPopupMenu();
  if (menu) menu->showPopup(ui::get_mouse_position());
}

DocumentView* Model3dOutlinerView::boundDocumentView()
{
  return m_owner && !m_closing ? m_owner->boundDocumentView() : nullptr;
}

void Model3dOutlinerView::close()
{
  if (m_closing) return;
  m_closing = true;
  if (MainWindow* win = App::instance()->mainWindow())
    win->getWorkspace()->removeView(this);
  deferDelete();
}

} // namespace app
