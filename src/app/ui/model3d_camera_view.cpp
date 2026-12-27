// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_camera_view.h"
#include "app/ui/model3d_i18n.h"

#include "app/app.h"
#include "app/app_menus.h"
#include "app/document.h"
#include "app/ui/main_window.h"
#include "app/ui/model3d_view.h"
#include "app/ui/workspace.h"
#include "she/surface.h"
#include "she/system.h"
#include "she/font.h"
#include "ui/graphics.h"
#include "ui/menu.h"
#include "ui/message.h"
#include "ui/paint_event.h"
#include "ui/system.h"

#include <algorithm>
#include <cstring>

namespace app {

using namespace ui;

namespace {
const int kMaxCameraRows = 6;
}

Model3dCameraView::Model3dCameraView(Model3dView* owner)
  : Widget(kGenericWidget)
  , m_owner(owner)
{
  setFocusStop(true);
  setExpansive(true);
}

Model3dCameraView::~Model3dCameraView()
{
  if (m_owner) m_owner->cameraViewClosed(this);
  if (m_surface) m_surface->dispose();
}

void Model3dCameraView::ownerClosed()
{
  m_owner = nullptr;
  close();
}

void Model3dCameraView::rebind(Model3dView* owner)
{
  if (!owner || m_owner == owner || m_closing) return;
  m_owner = owner;   // buttons and preview read the owner on every paint
  invalidate();
}

std::string Model3dCameraView::getTabText()
{
  return m_owner ? m_owner->document()->name() + " (" + app::m3d::tr("Camera") + ")" : app::m3d::tr("Camera");
}

TabIcon Model3dCameraView::getTabIcon()
{
  return TabIcon::NONE;
}

void Model3dCameraView::onWorkspaceViewSelected()
{
  invalidate();
}

bool Model3dCameraView::onCloseView(Workspace* workspace, bool quitting)
{
  m_closing = true;
  if (m_owner) {
    m_owner->cameraViewClosed(this);
    m_owner = nullptr;
  }
  workspace->removeView(this);
  deferDelete();
  return true;
}

void Model3dCameraView::onTabPopup(Workspace* workspace)
{
  Menu* menu = AppMenus::instance()->getTabPopupMenu();
  if (menu) menu->showPopup(ui::get_mouse_position());
}

DocumentView* Model3dCameraView::boundDocumentView()
{
  return m_owner && !m_closing ? m_owner->boundDocumentView() : nullptr;
}

void Model3dCameraView::close()
{
  if (m_closing) return;
  m_closing = true;
  if (MainWindow* win = App::instance()->mainWindow())
    win->getWorkspace()->removeView(this);
  deferDelete();
}

int Model3dCameraView::rowHeight() const
{
  return (font() ? font()->height() : 12) + 6 * ui::guiscale();
}

// the buttons and the list of cameras, top to bottom; the preview takes the rest
std::vector<Model3dCameraView::Button> Model3dCameraView::buttons() const
{
  std::vector<Button> out;
  if (!m_owner) return out;
  const gfx::Rect rc = clientBounds();
  const int s = ui::guiscale(), pad = 2 * s, rh = rowHeight();
  const int w = rc.w - 2 * pad;
  auto fits = [&](const std::string& t, int width) { return !font() || font()->textLength(t) + 8 * s <= width; };
  int y = rc.y + pad;
  // capture: the current frame or the whole animation
  const int half = (w - pad) / 2;
  const std::string capImage = app::m3d::tr("Capture Image"), renderAnim = app::m3d::tr("Render Animation");
  out.push_back({"capture", fits(capImage, half) ? capImage : app::m3d::tr("Capture"),
                 gfx::Rect(rc.x + pad, y, half, rh)});
  out.push_back({"animation", fits(renderAnim, w - pad - half) ? renderAnim : app::m3d::tr("Animation"),
                 gfx::Rect(rc.x + 2 * pad + half, y, w - pad - half, rh)});
  y += rh + pad;
  // every frame into a new sprite (a 2D animation)
  const std::string toSprite = app::m3d::tr("Render Frames to Sprite");
  out.push_back({"frames", fits(toSprite, w) ? toSprite : app::m3d::tr("Frames to Sprite"), gfx::Rect(rc.x + pad, y, w, rh)});
  y += rh + pad;
  // the size of the render
  const model3d::RenderOutput& o = m_owner->editor().model().render;
  const std::string name = app::m3d::tr(model3d::resolutionName(o.w, o.h));
  const std::string sizeLabel = app::m3d::tr("Size") + ": ";
  std::string size = std::to_string(o.w) + " x " + std::to_string(o.h);
  if (!name.empty() && fits(sizeLabel + size + "  " + name + "  v", w)) size += "  " + name;
  out.push_back({"outres", (fits(sizeLabel + size + "  v", w) ? sizeLabel : "") + size + "  v", gfx::Rect(rc.x + pad, y, w, rh)});
  y += rh + pad;
  // the cameras of the scene: a click picks the one that renders
  const model3d::Mesh& m = m_owner->editor().model();
  const std::string add = "+ " + app::m3d::tr("Add");
  const int addW = font() ? font()->textLength(add) + 12 * s : 50;
  out.push_back({"", app::m3d::tr("Cameras"), gfx::Rect(rc.x + pad, y, w - addW - pad, rh), true});
  out.push_back({"addcam", add, gfx::Rect(rc.x + w + pad - addW, y, addW, rh)});
  y += rh;
  const int n = int(m.cameras.size());
  const int renderCam = m_owner->editor().renderCameraIndex();
  if (n == 0) {
    out.push_back({"", app::m3d::tr("(none: the 3D view is captured)"), gfx::Rect(rc.x + pad, y, w, rh), true});
    y += rh;
  }
  else {
    const int first = std::max(0, std::min(m_scroll, n - kMaxCameraRows));
    for (int i = first; i < n && i < first + kMaxCameraRows; ++i) {
      Button b{"cam:" + std::to_string(i + 1), m.cameras[size_t(i)].name, gfx::Rect(rc.x + pad, y, w, rh)};
      b.on = renderCam == i + 1;
      out.push_back(b);
      y += rh;
    }
    if (n > kMaxCameraRows) {
      out.push_back({"", std::to_string(n) + " " + app::m3d::tr("cameras (wheel: scroll)"), gfx::Rect(rc.x + pad, y, w, rh), true});
      y += rh;
    }
  }
  return out;
}

gfx::Rect Model3dCameraView::previewArea() const
{
  const gfx::Rect rc = clientBounds();
  const int s = ui::guiscale(), pad = 2 * s;
  int top = rc.y + pad;
  for (const Button& b : buttons()) top = std::max(top, b.rc.y2());
  top += 2 * pad;
  return gfx::Rect(rc.x + pad, top, rc.w - 2 * pad, rc.y2() - rowHeight() - pad - top);
}

void Model3dCameraView::press(const Button& b)
{
  Model3dView* owner = m_owner;
  if (!owner || b.label || b.id.empty()) return;
  model3d::Editor& ed = owner->editor();
  if (b.id == "capture")
    owner->renderTo("image");
  else if (b.id == "animation")
    owner->renderTo("animation");
  else if (b.id == "frames")
    owner->renderTo("frames");
  else if (b.id == "outres")
    owner->showMenu("outres", bounds().origin() + gfx::Point(b.rc.x, b.rc.y2()));
  else if (b.id == "addcam") {
    ed.runAction("add:Camera");
    owner->viewsChanged();
  }
  else if (b.id.rfind("cam:", 0) == 0) {
    ed.runAction("camactive:" + b.id.substr(4));
    owner->viewsChanged();
  }
}

bool Model3dCameraView::onProcessMessage(Message* msg)
{
  if (!m_owner || m_closing) return Widget::onProcessMessage(msg);
  switch (msg->type()) {
    case kMouseDownMessage: {
      // the mouse comes in screen coordinates; the buttons are in the panel's
      const gfx::Point p = static_cast<MouseMessage*>(msg)->position() - bounds().origin();
      for (const Button& b : buttons())
        if (b.rc.contains(p)) {
          press(b);
          if (m_owner) invalidate();
          return true;
        }
      return true;
    }
    case kMouseMoveMessage: {
      const gfx::Point p = static_cast<MouseMessage*>(msg)->position() - bounds().origin();
      std::string hot;
      for (const Button& b : buttons())
        if (!b.label && b.rc.contains(p)) hot = b.id;
      if (hot != m_hot) {
        m_hot = hot;
        invalidate();
      }
      return true;
    }
    case kMouseWheelMessage: {
      const int n = int(m_owner->editor().model().cameras.size());
      const int dy = static_cast<MouseMessage*>(msg)->wheelDelta().y;
      const int to = std::max(0, std::min(std::max(0, n - kMaxCameraRows), m_scroll + (dy > 0 ? 1 : dy < 0 ? -1 : 0)));
      if (to != m_scroll) {
        m_scroll = to;
        invalidate();
      }
      return true;
    }
    case kMouseLeaveMessage:
      if (!m_hot.empty()) {
        m_hot.clear();
        invalidate();
      }
      break;
    case kSetCursorMessage:
      ui::set_mouse_cursor(kArrowCursor);
      return true;
    default:
      break;
  }
  return Widget::onProcessMessage(msg);
}

void Model3dCameraView::onPaint(PaintEvent& ev)
{
  Graphics* g = ev.graphics();
  const gfx::Rect rc = clientBounds();
  g->fillRect(gfx::rgba(0x3a, 0x36, 0x3e), rc);
  if (!m_owner) return;
  model3d::Editor& ed = m_owner->editor();
  const int s = ui::guiscale();
  const int textH = font() ? font()->height() : 12;

  for (const Button& b : buttons()) {
    const int ty = b.rc.y + (b.rc.h - textH) / 2;
    if (b.label) {
      g->drawString(b.text, gfx::rgba(200, 198, 206), gfx::ColorNone, gfx::Point(b.rc.x + 2 * s, ty));
      continue;
    }
    const bool hot = b.id == m_hot;
    const bool cam = b.id.rfind("cam:", 0) == 0;
    gfx::Color bg = hot ? gfx::rgba(86, 92, 112) : gfx::rgba(64, 66, 78);
    if (cam) bg = b.on ? gfx::rgba(70, 104, 160) : hot ? gfx::rgba(80, 84, 100) : gfx::rgba(52, 52, 62);
    g->fillRect(bg, b.rc);
    g->drawRect(gfx::rgba(24, 24, 30), b.rc);
    const std::string text = cam ? (b.on ? "> " : "   ") + b.text : b.text;
    g->drawString(text, gfx::rgba(232, 230, 238), gfx::ColorNone, gfx::Point(b.rc.x + 4 * s, ty));
  }

  // what the camera sees now, at the render size, scaled without smoothing
  int w = 0, h = 0;
  const model3d::Texture tex = m_owner->texture();
  const gfx::Rect area = previewArea();
  m_px = ed.renderFrame(ed.frame(), true, tex.data ? &tex : nullptr, w, h, std::max(4, area.w), std::max(4, area.h));
  const model3d::RenderOutput& out = ed.model().render;
  if (w > 0 && h > 0 && area.w >= 4 && area.h >= 4) {
    // a big render size is drawn from a smaller copy (the preview needs no more pixels than it shows)
    const double k = std::min(double(area.w) / w, double(area.h) / h);
    const int dw = std::max(1, int(w * k)), dh = std::max(1, int(h * k));
    if (!m_surface || m_surface->width() != dw || m_surface->height() != dh) {
      if (m_surface) m_surface->dispose();
      m_surface = she::instance()->createRgbaSurface(dw, dh);
    }
    std::vector<uint32_t> row(static_cast<size_t>(dw));
    m_surface->lock();
    for (int y = 0; y < dh; ++y) {
      const int sy = std::min(h - 1, int(y / k));
      for (int x = 0; x < dw; ++x) {
        const uint32_t c = m_px[size_t(sy) * size_t(w) + size_t(std::min(w - 1, int(x / k)))];
        // transparent: a checkerboard
        row[size_t(x)] = c >> 24 ? c : (((x / 8 + y / 8) & 1) ? 0xff5a5a5au : 0xff6e6e6eu);
      }
      std::memcpy(m_surface->getData(0, y), row.data(), size_t(dw) * 4);
    }
    m_surface->unlock();
    const int ox = area.x + (area.w - dw) / 2, oy = area.y + (area.h - dh) / 2;
    g->drawRgbaSurface(m_surface, ox, oy);
    g->drawRect(gfx::rgba(20, 20, 24), gfx::Rect(ox - 1, oy - 1, dw + 2, dh + 2));
  }
  const std::string cam = ed.renderCameraName();
  const std::string info = (cam.empty() ? std::string("3D view") : cam) + ", " + std::to_string(out.w) + " x " +
                           std::to_string(out.h) + " px, frame " + std::to_string(ed.frame());
  g->drawString(info, gfx::rgba(200, 198, 206), gfx::ColorNone,
                gfx::Point(rc.x + 2 * s, rc.y2() - rowHeight() + (rowHeight() - textH) / 2));
}

} // namespace app
