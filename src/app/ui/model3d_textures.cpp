// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/ui/model3d_textures.h"

#include "app/document.h"
#include "app/file/file.h"
#include "app/modules/palettes.h"
#include "app/app.h"
#include "app/ui/document_view.h"
#include "app/ui/workspace.h"
#include "app/ui_context.h"
#include "base/file_handle.h"
#include "base/fs.h"
#include "base/path.h"
#include "doc/cel.h"
#include "doc/document.h"
#include "doc/image.h"
#include "doc/layer.h"
#include "doc/palette.h"
#include "doc/primitives.h"
#include "doc/sprite.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <map>
#include <vector>

namespace app {
namespace m3dtex {

namespace {

struct Kept {
  std::string bytes;                 // the bytes it was opened from
  std::unique_ptr<Document> doc;
};

std::map<std::pair<Document*, std::string>, Kept>& kept()
{
  static std::map<std::pair<Document*, std::string>, Kept> k;
  return k;
}

std::string tempName()
{
  static std::atomic<int> n{0};
  return base::join_path(base::get_temp_path(),
                         "l3d-texture-" + std::to_string(++n) + ".ase");
}

// The palette the program shows now (else its default one) for a texture sprite that has none:
// never a palette made from the colors of its art, which would take the place of the user's
// colors when its tab (or the UV editor) becomes the active sprite
void givePalette(doc::Sprite* spr)
{
  const doc::Palette* pal = get_current_palette();
  if (!pal || pal->isBlack()) pal = get_default_palette();
  if (!spr || !pal || pal->isBlack()) return;
  spr->resetPalettes();
  if (doc::Palette* own = spr->palette(doc::frame_t(0))) pal->copyColorsTo(*own);
}

} // namespace

std::unique_ptr<Document> decode(const std::string& bytes)
{
  if (bytes.empty()) return nullptr;
  const std::string fn = tempName();
  {
    base::FileHandle f(base::open_file(fn, "wb"));
    if (!f) return nullptr;
    if (std::fwrite(bytes.data(), 1, bytes.size(), f.get()) != bytes.size()) return nullptr;
  }
  std::unique_ptr<Document> doc;
  {
    std::unique_ptr<FileOp> fop(FileOp::createLoadDocumentOperation(nullptr, fn.c_str(), 0));
    if (fop && !fop->hasError()) {
      fop->operate();
      fop->done();
      // a sprite saved without a palette: the loader would make one from its art
      doc::Sprite* spr = fop->document() ? fop->document()->sprite() : nullptr;
      const bool none = spr && spr->getPalettes().size() <= 1 && spr->palette(doc::frame_t(0))->isBlack();
      fop->postLoad();
      if (!fop->hasError()) doc.reset(fop->releaseDocument());
      if (doc && none) givePalette(doc->sprite());
    }
  }
  if (base::is_file(fn)) base::delete_file(fn);
  if (doc) {
    doc->setFilename("");
    doc->markAsSaved();
  }
  return doc;
}

std::string encode(Document* doc)
{
  if (!doc || !doc->sprite()) return std::string();
  const std::string fn = tempName();
  std::string bytes;
  {
    std::unique_ptr<FileOp> fop(FileOp::createSaveDocumentOperation(nullptr, doc, fn.c_str(), ""));
    if (fop && !fop->hasError()) {
      fop->operate();
      fop->done();
      if (!fop->hasError()) {
        base::FileHandle f(base::open_file(fn, "rb"));
        if (f) {
          char buf[65536];
          size_t n;
          while ((n = std::fread(buf, 1, sizeof(buf), f.get())) > 0) bytes.append(buf, n);
        }
      }
    }
  }
  if (base::is_file(fn)) base::delete_file(fn);
  return bytes;
}

std::unique_ptr<Document> make(int w, int h, int frames, uint32_t rgba, const std::string& layerName)
{
  w = std::max(1, std::min(w, 8192));
  h = std::max(1, std::min(h, 8192));
  frames = std::max(1, std::min(frames, 9999));
  doc::Sprite* spr = doc::Sprite::createBasicSprite(doc::IMAGE_RGB, w, h, 256);
  givePalette(spr);
  spr->setTotalFrames(doc::frame_t(frames));
  auto* layer = static_cast<doc::LayerImage*>(spr->folder()->getFirstLayer());
  layer->setName(layerName.empty() ? std::string("Texture") : layerName);
  // one image for all the frames (linked): a frame gets its own when it is painted
  std::shared_ptr<doc::Cel> first = layer->cel(doc::frame_t(0));
  doc::clear_image(first->image(), rgba);
  for (int f = 1; f < frames; ++f) {
    std::shared_ptr<doc::Cel> link = doc::Cel::createLink(first);
    link->setFrame(doc::frame_t(f));
    layer->addCel(link);
  }
  auto doc = std::make_unique<Document>(spr);
  doc->markAsSaved();
  return doc;
}

std::string newKey(Document* owner, const std::string& name)
{
  std::string base;
  for (char c : name) base += (std::isalnum((unsigned char)c) ? c : '_');
  if (base.empty()) base = "texture";
  const auto& sprites = owner->sprite()->materialSprites();
  std::string key = base;
  for (int k = 2; sprites.count(key); ++k) key = base + "_" + std::to_string(k);
  return key;
}

Document* openDoc(Document* owner, const std::string& key)
{
  if (!owner) return nullptr;
  for (doc::Document* d : UIContext::instance()->documents()) {
    auto* ad = static_cast<Document*>(d);
    if (ad->textureOwner() == owner && ad->textureKey() == key) return ad;
  }
  return nullptr;
}

Document* current(Document* owner, const std::string& key)
{
  if (!owner || key.empty()) return nullptr;
  if (Document* open = openDoc(owner, key)) return open;
  const auto& sprites = owner->sprite()->materialSprites();
  auto it = sprites.find(key);
  auto& k = kept();
  if (it == sprites.end()) {
    k.erase({owner, key});
    return nullptr;
  }
  Kept& e = k[{owner, key}];
  if (!e.doc || e.bytes != it->second) {
    e.doc = decode(it->second);
    e.bytes = it->second;
  }
  return e.doc.get();
}

bool flush(Document* texDoc)
{
  Document* owner = texDoc ? texDoc->textureOwner() : nullptr;
  if (!owner || !texDoc->isModified()) return false;
  const std::string bytes = encode(texDoc);
  if (bytes.empty()) return false;
  texDoc->markAsSaved();
  const auto& sprites = owner->sprite()->materialSprites();
  auto it = sprites.find(texDoc->textureKey());
  if (it != sprites.end() && it->second == bytes) return false;
  owner->sprite()->setMaterialSprite(texDoc->textureKey(), bytes);
  owner->sprite()->incrementVersion();
  owner->impossibleToBackToSavedState();
  return true;
}

void flushAll(Document* owner)
{
  if (!owner) return;
  for (doc::Document* d : UIContext::instance()->documents()) {
    auto* ad = static_cast<Document*>(d);
    if (ad->textureOwner() == owner) flush(ad);
  }
}

Document* edit(Document* owner, const std::string& key, const std::string& title, bool activate)
{
  UIContext* ctx = UIContext::instance();
  if (Document* open = openDoc(owner, key)) {
    if (activate)
      if (DocumentView* view = ctx->getFirstDocumentView(open)) ctx->setActiveView(view);
    return open;
  }
  const auto& sprites = owner->sprite()->materialSprites();
  auto it = sprites.find(key);
  if (it == sprites.end()) return nullptr;
  std::unique_ptr<Document> doc = decode(it->second);
  if (!doc) return nullptr;
  doc->setTextureOwner(owner, key);
  doc->setFilename(title);
  doc->markAsSaved();
  kept().erase({owner, key});      // the tab is the texture now
  Workspace* ws = App::instance() ? App::instance()->workspace() : nullptr;
  WorkspaceView* before = ws ? ws->activeView() : nullptr;
  Document* made = doc.release();
  made->setContext(ctx);           // a tab opens for it
  if (!activate && ws && before) ws->setActiveView(before);
  return made;
}

void forget(Document* owner)
{
  auto& k = kept();
  for (auto it = k.begin(); it != k.end();) {
    if (it->first.first == owner) it = k.erase(it);
    else ++it;
  }
  if (!UIContext::instance()) return;
  for (doc::Document* d : UIContext::instance()->documents()) {
    auto* ad = static_cast<Document*>(d);
    if (ad->textureOwner() == owner) ad->setTextureOwner(nullptr, std::string());
  }
}

} // namespace m3dtex
} // namespace app
