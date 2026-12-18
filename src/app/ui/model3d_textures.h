// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

#include "model3d/editor.h"

#include <cstdint>
#include <memory>
#include <string>

namespace doc { class Sprite; }

namespace app {
  class Document;
  class Transaction;

  // The materials' own texture sprites. Each one lives inside the 3D model's
  // document (doc::Sprite::materialSprites, saved in its .ase file) as the
  // bytes of a sprite; here they are opened to be seen, painted and edited in
  // a tab of their own, with their own frames.
  namespace m3dtex {

    // A sprite from its bytes (nullptr when they are not a sprite) and back.
    std::unique_ptr<Document> decode(const std::string& bytes);
    std::string encode(Document* doc);

    // A new texture sprite: one layer filled with a color (RGBA, red low).
    std::unique_ptr<Document> make(int w, int h, int frames, uint32_t rgba, const std::string& layerName);

    // A key not used yet in the owner, made from a name.
    std::string newKey(Document* owner, const std::string& name);

    // The tab where a texture is being edited (nullptr: none).
    Document* openDoc(Document* owner, const std::string& key);

    // The texture as it is now: its tab's sprite, or the one kept in the owner
    // (opened once and kept while its bytes don't change). nullptr: none.
    Document* current(Document* owner, const std::string& key);

    // The changes of a texture tab go into its owner (true: there were some).
    bool flush(Document* texDoc);
    // ... of every texture tab of an owner.
    void flushAll(Document* owner);

    // Opens the texture in a tab of its own (or shows the tab it has); activate false
    // opens it behind the tab that is active now. Returns its document (nullptr: none).
    Document* edit(Document* owner, const std::string& key, const std::string& title, bool activate = true);

    // The owner is gone: its kept sprites are dropped and its tabs become
    // ordinary sprites.
    void forget(Document* owner);

    // Parts of a model change (Editor::Commit) in the owner's transaction:
    // the sprite grows and its layers' pixels move to the new UVs...
    void commitModelLayers(Transaction& transaction, Document* owner, const model3d::Editor::Commit& c);
    // ... and the new materials' texture sprites come, the unused ones go (not one open in a tab).
    void commitSprites(Transaction& transaction, Document* owner, const model3d::Editor::Commit& c);

  } // namespace m3dtex
} // namespace app
