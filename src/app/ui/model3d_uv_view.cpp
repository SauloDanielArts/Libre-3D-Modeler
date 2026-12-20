// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_uv_view.h"
#include "app/ui/model3d_i18n.h"

#include "app/app.h"
#include "app/app_menus.h"
#include "app/document.h"
#include "app/ui/document_view.h"
#include "app/ui/editor/editor.h"
#include "app/ui/main_window.h"
#include "app/ui/preview_editor.h"
#include "app/script/api/storage_internal.h"
#include "app/ui_context.h"
#include "app/ini_file.h"
#include "app/modules/editors.h"
#include "doc/layer.h"
#include "doc/sprite.h"
#include "app/ui/model3d_view.h"
#include "app/ui/workspace.h"
#include "she/font.h"
#include "she/surface.h"
#include "she/system.h"
#include "ui/graphics.h"
#include "ui/manager.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/resize_event.h"
#include "ui/system.h"
#include "ui/view.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace app {

using namespace ui;

Model3dUvView::Model3dUvView(Model3dView* owner)
  : Widget(kGenericWidget)
  , m_owner(owner)
{
  setFocusStop(true);
  setExpansive(true);
  // the panel always opens in UV mode: Paint is entered only through the Mode button
}

Model3dUvView::~Model3dUvView()
{
  // deferred deletion runs outside any command: never let a failure here
  // escape to the top-level handler (fatal dialog + app exit)
  try {
  if (ui::Manager* man = ui::Manager::getDefault()) man->removeMessageFilterFor(this);
  dropDocView();
  if (m_owner) m_owner->uvViewClosed(this);
  if (m_surface) m_surface->dispose();
  }
  catch (...) {
  }
}

void Model3dUvView::ownerClosed()
{
  // the 2D editor goes now: the document may be closed before a deferred delete
  dropDocView();
  m_owner = nullptr;
  close();
}

void Model3dUvView::rebind(Model3dView* owner)
{
  if (!owner || m_owner == owner || m_closing) return;
  dropDocView();   // the old owner's 2D editor goes (still its fallback if active)
  m_owner = owner;
  if (m_paintOn)
    makeDocView(owner->uvDocument());
  invalidate();
}

int Model3dUvView::headerHeight() const
{
  return m_owner ? m_owner->editor().ui(model3d::Editor::kHeaderH) + 6 : 24;
}

void Model3dUvView::dropDocView()
{
  try {
    dropDocViewImpl();
  }
  catch (...) {
  }
}

// the sprite point at the middle of the 2D editor
gfx::Point Model3dUvView::viewCenter()
{
  Editor* ed = m_docView->editor();
  return ed->screenToEditor(View::getView(ed)->viewportBounds().center());
}

// true if the texture is where the editor puts it first (the user did not move it)
bool Model3dUvView::viewIsDefault()
{
  Editor* ed = m_docView->editor();
  View* v = View::getView(ed);
  const gfx::Point sc = v->viewScroll();
  ed->setDefaultScroll();
  const bool same = v->viewScroll() == sc;
  if (!same) v->setViewScroll(sc);
  return same;
}

void Model3dUvView::saveView()
{
  if (!m_docView || !m_docView->editor()) return;
  const gfx::Rect vp = View::getView(m_docView->editor())->viewportBounds();
  if (vp.w <= 16 || vp.h <= 16) return;   // never laid out
  m_views.erase(m_docView->document()->id());
  m_views.emplace(m_docView->document()->id(), SavedView{m_docView->editor()->zoom(), viewCenter(), viewIsDefault()});
}

void Model3dUvView::dropDocViewImpl()
{
  if (!m_docView) return;
  saveView();
  if (ui::Manager* man = ui::Manager::getDefault()) man->removeMessageFilter(kMouseUpMessage, this);
  DocumentView* dv = m_docView;
  UIContext* ctx = UIContext::instance();
  // the timeline and the program's commands may be on its editor
  const bool wasActive = ctx->activeView() == dv || current_editor == dv->editor();
  m_docView = nullptr;
  // the program goes back to the document's own editor
  if (wasActive) {
    DocumentView* first = m_owner && !m_closing ? m_owner->boundDocumentView() : nullptr;
    current_editor = first ? first->editor() : nullptr;
    ctx->setActiveView(first);
  }
  removeChild(dv);
  delete dv;
}

void Model3dUvView::setPaintMode(bool on)
{
  if (on == paintMode() || !m_owner) return;
  m_paintOn = on;
  if (!on) {
    dropDocView();
    invalidate();
    return;
  }
  makeDocView(m_owner->uvDocument());
}

// Paint mode's 2D editor, on the active material's own texture sprite (none: no editor)
void Model3dUvView::makeDocView(Document* doc)
{
  MainWindow* win = App::instance()->mainWindow();
  if (!win || !win->getPreviewEditor() || !doc) {
    invalidate();
    return;
  }
  m_docView = new DocumentView(doc, DocumentView::Normal, win->getPreviewEditor());
  m_docView->setEmbedded(true);
  addChild(m_docView);
  Editor* ed = m_docView->editor();
  // the same layer and frame as the document's editor (a material's own sprite: its frame now)
  if (doc == m_owner->document()) {
    if (DocumentView* first = m_owner->boundDocumentView())
      if (Editor* e = first->editor()) {
        if (e->layer()) ed->setLayer(e->layer());
        ed->setFrame(e->frame());
      }
  }
  else
    ed->setFrame(doc::frame_t(std::max(0, std::min(int(doc->sprite()->totalFrames()) - 1,
                                                   m_owner->uvSpriteFrame()))));
  ed->setOverlay([this](ui::Graphics* g) { drawWire(g); });
  // a click on it makes this panel the active view: the timeline, the layers and the
  // program's commands (New Layer...) work on the sprite it shows
  if (ui::Manager* man = ui::Manager::getDefault()) man->addMessageFilter(kMouseUpMessage, this);
  // a material's own sprite: the layers with the eye off are hidden here too, as in the 3D view
  ed->setShowHiddenLayer(doc == m_owner->document());
  gfx::Rect rc = bounds();
  rc.y += headerHeight();
  rc.h = std::max(1, rc.h - headerHeight());
  m_docView->setBounds(rc);
  // a texture shown before keeps its zoom and position
  auto saved = m_views.find(doc->id());
  if (saved != m_views.end()) {
    ed->setZoom(saved->second.zoom);
    if (saved->second.centered) ed->setDefaultScroll();
    else ed->centerInSpritePoint(saved->second.center);
  }
  else
    ed->setDefaultScroll();
  invalidate();
}

void Model3dUvView::followFrame(int frame)
{
  if (!m_docView || !m_docView->editor() || !m_owner) return;
  // a material's own sprite follows the frame the material shows
  if (m_docView->document() != m_owner->document())
    frame = std::max(0, std::min(int(m_docView->document()->sprite()->totalFrames()) - 1, m_owner->uvSpriteFrame()));
  if (m_docView->editor()->frame() != frame) m_docView->editor()->setFrame(doc::frame_t(frame));
}

void Model3dUvView::followLayer(doc::Layer* layer)
{
  if (m_docView && m_docView->editor() && layer && layer->sprite() == m_docView->document()->sprite())
    m_docView->editor()->setLayer(layer);
}

Document* Model3dUvView::shownDocument() const
{
  return m_docView ? m_docView->document() : nullptr;
}

void Model3dUvView::showDocument(Document* doc)
{
  if (!m_paintOn || (m_docView ? m_docView->document() : nullptr) == doc) return;
  // the 2D editor is made again for the other document
  const bool active = isActiveView();
  dropDocView();
  makeDocView(doc);
  if (active) activateForPaint();
}

bool Model3dUvView::isActiveView() const
{
  MainWindow* win = App::instance() ? App::instance()->mainWindow() : nullptr;
  return win && win->getWorkspace()->activeView() == this;
}

InputChainElement* Model3dUvView::onGetInputChainElement()
{
  return m_paintOn && m_docView ? m_docView : nullptr;
}

// the panel (its 2D editor) becomes the view the program works on
void Model3dUvView::activateForPaint()
{
  MainWindow* win = App::instance() ? App::instance()->mainWindow() : nullptr;
  if (!win || !m_docView) return;
  if (win->getWorkspace()->activeView() != this) win->getWorkspace()->setActiveView(this);
  else UIContext::instance()->setActiveView(m_docView);
  // the keys go to the 2D editor, as in the sprite's own tab
  if (m_docView && m_docView->editor()) m_docView->editor()->requestFocus();
}

void Model3dUvView::probe()
{
  if (!m_docView || !m_docView->editor()) {
    std::printf("uvprobe none\n");
    std::fflush(stdout);
    script::setStorage(JSON::Value(std::string("none")), "uvprobe", script::defaultStorageDomain());
    return;
  }
  Editor* ed = m_docView->editor();
  const gfx::Point o = ed->editorToScreen(gfx::Point(0, 0));
  std::printf("uvprobe %d %d %g\n", o.x, o.y, ed->zoom().scale());
  std::fflush(stdout);
  // and for the script that asked: storage.get("uvprobe") = "x,y,scale"
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%d,%d,%g", o.x, o.y, ed->zoom().scale());
  script::setStorage(JSON::Value(std::string(buf)), "uvprobe", script::defaultStorageDomain());
}

void Model3dUvView::onResize(ui::ResizeEvent& ev)
{
  // measured before the layout, which gives the 2D editor the whole panel first
  const gfx::Size before = m_docView ? m_docView->bounds().size() : gfx::Size();
  const bool real = before.w > 16 && before.h > 16 && m_docView->editor();
  const gfx::Point center = real ? viewCenter() : gfx::Point();
  const bool centered = !real || viewIsDefault();
  Widget::onResize(ev);
  if (m_docView) {
    gfx::Rect rc = bounds();
    rc.y += headerHeight();
    rc.h = std::max(1, rc.h - headerHeight());
    m_docView->setBounds(rc);
    // the texture stays in the middle of the panel when it changes size, or, if the user moved
    // it, the point at the middle stays there (the zoom stays)
    if (before != rc.size() && m_docView->editor()) {
      if (centered) m_docView->editor()->setDefaultScroll();
      else m_docView->editor()->centerInSpritePoint(center);
    }
  }
}

// the UVs over the 2D editor (its pixels are the texture's)
void Model3dUvView::drawWire(ui::Graphics* g)
{
  if (!m_owner || !m_docView) return;
  Editor* ed = m_docView->editor();
  const gfx::Point o = ed->editorToScreen(gfx::Point(0, 0)) - ed->bounds().origin();
  const double s = ed->zoom().scale();
  const auto wire = m_owner->editor().uvWire();
  auto pt = [&](double u, double v) { return gfx::Point(o.x + int(std::floor(u * s)), o.y + int(std::floor(v * s))); };
  for (int pass = 0; pass < 2; ++pass)
    for (const auto& e : wire) {
      if (e.sel != (pass == 1)) continue;
      g->drawLine(e.sel ? gfx::rgba(255, 160, 40) : gfx::rgba(150, 150, 170), pt(e.ax, e.ay), pt(e.bx, e.by));
    }
}

std::string Model3dUvView::getTabText()
{
  return m_owner ? m_owner->document()->name() + " (UV)" : "UV";
}

TabIcon Model3dUvView::getTabIcon()
{
  return TabIcon::NONE;
}

void Model3dUvView::onWorkspaceViewSelected()
{
  requestFocus();
  invalidate();
}

bool Model3dUvView::onCloseView(Workspace* workspace, bool quitting)
{
  dropDocView();
  m_closing = true;
  if (m_owner) {
    m_owner->uvViewClosed(this);
    m_owner = nullptr;
  }
  workspace->removeView(this);
  deferDelete();
  return true;
}

void Model3dUvView::onTabPopup(Workspace* workspace)
{
  Menu* menu = AppMenus::instance()->getTabPopupMenu();
  if (menu) menu->showPopup(ui::get_mouse_position());
}

DocumentView* Model3dUvView::boundDocumentView()
{
  if (!m_owner || m_closing) return nullptr;
  // Paint mode: its own editor is the one the program's tools, timeline and commands use
  return m_docView ? m_docView : m_owner->boundDocumentView();
}

void Model3dUvView::close()
{
  if (m_closing) return;
  dropDocView();
  m_closing = true;
  if (MainWindow* win = App::instance()->mainWindow())
    win->getWorkspace()->removeView(this);
  deferDelete();
}

bool Model3dUvView::onProcessMessage(Message* msg)
{
  if (!m_owner || m_closing) return Widget::onProcessMessage(msg);
  // Paint mode: a click on the 2D editor (seen first, as a filter) makes this panel active
  // once the editor has taken it (activating on the press would break the stroke)
  // The filter sees every button release of the program: one this panel did not capture
  // is another widget's, and goes on to it (taking it left the program's mouse stuck)
  if (msg->type() == kMouseUpMessage && !hasCapture()) {
    if (m_docView && m_docView->bounds().contains(static_cast<MouseMessage*>(msg)->position()))
      activateForPaint();
    return false;
  }
  model3d::Editor& ed = m_owner->editor();
  auto eventOf = [this](MouseMessage* mm) {
    model3d::MouseEvent e;
    const gfx::Point p = mm->position() - bounds().origin();
    e.x = p.x;
    e.y = p.y;
    e.button = mm->left() ? model3d::Button::Left : mm->right() ? model3d::Button::Right
             : mm->middle() ? model3d::Button::Middle : model3d::Button::None;
    e.mods.shift = mm->shiftPressed();
    e.mods.ctrl = mm->ctrlPressed();
    e.mods.alt = mm->altPressed();
    return e;
  };
  switch (msg->type()) {
    case kMouseDownMessage: {
      requestFocus();
      // the layer picker of the header
      const gfx::Point p = static_cast<MouseMessage*>(msg)->position() - bounds().origin();
      if (m_modeBtn.contains(p)) {
        setPaintMode(!paintMode());
        m_owner->viewsChanged();
        return true;
      }
      if (m_layerBtn.contains(p)) {
        m_owner->showUvLayerMenu(gfx::Point(bounds().x + m_layerBtn.x, bounds().y + m_layerBtn.y2()));
        invalidate();
        return true;
      }
      if (paintMode()) return true;
      captureMouse();
      m_owner->prepareInput();
      ed.uvMouseDown(eventOf(static_cast<MouseMessage*>(msg)));
      m_owner->viewsChanged();
      return true;
    }
    case kMouseMoveMessage: {
      const gfx::Point mp = static_cast<MouseMessage*>(msg)->position() - bounds().origin();
      const bool hot = m_layerBtn.contains(mp), mhot = m_modeBtn.contains(mp);
      if (hot != m_layerHot || mhot != m_modeHot) {
        m_layerHot = hot;
        m_modeHot = mhot;
        invalidate();
      }
      if (paintMode()) return true;
    }
      if (ed.uvMouseMove(eventOf(static_cast<MouseMessage*>(msg)))) {
        if (ed.uvDragging()) m_owner->dragChanged();
        else m_owner->viewsChanged();
      }
      return true;
    case kMouseUpMessage:
      if (hasCapture()) releaseMouse();
      ed.uvMouseUp(eventOf(static_cast<MouseMessage*>(msg)));
      m_owner->viewsChanged();
      return true;
    case kMouseWheelMessage: {
      auto* mm = static_cast<MouseMessage*>(msg);
      const gfx::Point d = mm->wheelDelta();
      if (ed.uvWheel(eventOf(mm), d.x, d.y)) invalidate();
      return true;
    }
    case kKeyDownMessage: {
      if (!hasFocus() || paintMode()) break;
      const model3d::KeyEvent e = Model3dView::keyEventOf(static_cast<KeyMessage*>(msg));
      if (!e.key.empty() && ed.uvKeyDown(e)) {
        m_owner->viewsChanged();
        return true;
      }
      break;
    }
    case kSetCursorMessage:
      ui::set_mouse_cursor(ed.uvDragging() ? kMoveCursor : kArrowCursor);
      return true;
    default:
      break;
  }
  return Widget::onProcessMessage(msg);
}

void Model3dUvView::onPaint(PaintEvent& ev)
{
  Graphics* g = ev.graphics();
  const gfx::Rect rc = clientBounds();
  const int w = std::max(1, rc.w), h = std::max(1, rc.h);
  if (!m_owner) {
    g->fillRect(gfx::rgba(0x62, 0x56, 0x60), rc);
    return;
  }
  model3d::Editor& ed = m_owner->editor();
  m_owner->prepareInput();
  if (!paintMode()) {
    ed.uvResize(w, h);
    ed.uvPaint(m_px);
    if (!m_surface || m_surface->width() != w || m_surface->height() != h) {
      if (m_surface) m_surface->dispose();
      m_surface = she::instance()->createRgbaSurface(w, h);
    }
    m_surface->lock();
    for (int y = 0; y < h; ++y)
      std::memcpy(m_surface->getData(0, y), &m_px[size_t(y) * w], size_t(w) * 4);
    m_surface->unlock();
    g->drawRgbaSurface(m_surface, rc.x, rc.y);
  }

  int tw = 0, th = 0;
  const bool hasTex = ed.uvImage(tw, th) != nullptr;
  const int hh = ed.ui(model3d::Editor::kHeaderH) + 6;
  if (paintMode() && !m_docView) {
    // no active material with a texture: the default material is not painted
    g->fillRect(gfx::rgba(0x3a, 0x37, 0x42), gfx::Rect(rc.x, rc.y + hh, rc.w, rc.h - hh));
    const std::string msg = app::m3d::tr("Assign a material to paint its texture (the default material is not painted)");
    g->drawString(msg, gfx::rgba(220, 218, 228), gfx::ColorNone,
                  gfx::Point(rc.x + std::max(4, (rc.w - font()->textLength(msg)) / 2), rc.y + hh + (rc.h - hh) / 2));
  }
  g->fillRect(gfx::rgba(46, 46, 54), gfx::Rect(rc.x, rc.y, rc.w, hh));
  // the textures are the materials' own sprites: no layer picker of the model's sprite
  m_layerBtn = gfx::Rect();
  // the mode: UV (select and move UVs) or Paint (the program's 2D tools)
  const std::string mode = app::m3d::tr("Mode") + ": " + app::m3d::tr(paintMode() ? "Paint" : "UV");
  m_modeBtn = gfx::Rect(4, 2, font()->textLength(mode) + 12, hh - 4);
  const gfx::Rect mb(rc.x + m_modeBtn.x, rc.y + m_modeBtn.y, m_modeBtn.w, m_modeBtn.h);
  g->fillRect(m_modeHot ? gfx::rgba(84, 80, 100) : gfx::rgba(64, 62, 76), mb);
  g->drawRect(paintMode() ? gfx::rgba(250, 190, 70) : gfx::rgba(110, 106, 124), mb);
  g->drawString(mode, gfx::rgba(240, 238, 246), gfx::ColorNone,
                gfx::Point(mb.x + 6, mb.y + (mb.h - font()->height()) / 2));
  const std::string title = app::m3d::tr("UV Editing") + "  " +
                            (hasTex ? std::to_string(tw) + " x " + std::to_string(th) + "   "
                                    : app::m3d::tr("(default material)") + "   ") +
                            app::m3d::tr(paintMode() ? "(the program's tools paint the texture; Mode: UV to move UVs)"
                                                     : "(Home: fit, wheel: zoom, middle or right button: pan)");
  g->drawString(title, gfx::rgba(230, 228, 236), gfx::ColorNone, gfx::Point(mb.x2() + 8, rc.y + 7));
  // the messages are in the program's status bar
}

} // namespace app
