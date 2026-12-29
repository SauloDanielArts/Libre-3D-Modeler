// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/app.h"
#include "app/cmd/set_material_sprite.h"
#include "app/cmd/set_model3d.h"
#include "app/commands/command.h"
#include "app/context.h"
#include "app/console.h"
#include "app/context_access.h"
#include "app/file/file.h"
#include "app/file_selector.h"
#include "app/ui/status_bar.h"
#include "base/fs.h"
#include "base/path.h"
#include "base/string.h"
#include "app/document.h"
#include "app/document_api.h"
#include "app/modules/palettes.h"
#include "app/transaction.h"
#include "app/ui/model3d_i18n.h"
#include "app/ui/model3d_camera_view.h"
#include "app/ui/model3d_outliner_view.h"
#include "app/ui/model3d_uv_view.h"
#include "app/ui_context.h"
#include "app/script/api/storage_internal.h"
#include "app/ui/model3d_textures.h"
#include "app/ui/model3d_view.h"
#include "app/ui/workspace.h"
#include "doc/cel.h"
#include "doc/image.h"
#include "doc/layer.h"
#include "doc/palette.h"
#include "doc/primitives.h"
#include "doc/sprite.h"
#include "model3d/export.h"
#include "model3d/import.h"
#include "model3d/mesh.h"
#include "model3d/primitives.h"
#include "model3d/serialize.h"
#include "model3d/uv.h"
#include "render/render.h"
#include "ui/ui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace app {

// the 3D model the program works on: the active document, or the model whose material's
// texture sprite is the active document (UV Editing's Paint mode, its tab)
static Document* modelDocument(Context* context)
{
  Document* doc = context->activeDocument();
  if (doc && doc->textureOwner()) return doc->textureOwner();
  return doc;
}

namespace {

// a model with one primitive (nothing for "Empty"), UVs for a texture of w x h
std::string startingModel(const std::string& shape, int w, int h)
{
  model3d::Mesh mesh;
  model3d::Primitive kind;
  if (model3d::primitiveFromName(shape, kind)) {
    const std::vector<int> faces = model3d::addPrimitive(mesh, kind, 1, 8);
    model3d::autoUV(mesh, faces, 16, w, h);
    model3d::newObject(mesh, faces, shape);
  }
  return model3d::serialize(mesh);
}

int g_modelCounter = 0;

// what happened, in the status bar (and on the console for scripts)
void report(Context* context, const std::string& msg)
{
  if (context->isUIAvailable() && StatusBar::instance())
    StatusBar::instance()->setStatusText(6000, "%s", app::m3d::tr(msg).c_str());
  std::printf("%s\n", msg.c_str());
  std::fflush(stdout);
}

void reportError(Context* context, const std::string& msg)
{
  if (context->isUIAvailable()) {
    Console console(context);
    console.printf("%s\n", app::m3d::tr(msg).c_str());
  }
  else {
    std::printf("error: %s\n", msg.c_str());
    std::fflush(stdout);
  }
}

// the pixels of a sprite's frame (RGBA, r in the low byte)
void spritePixels(const doc::Sprite* sprite, int frame, std::vector<uint32_t>& px, int& w, int& h)
{
  w = sprite->width();
  h = sprite->height();
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  render.setBgType(render::BgType::NONE);
  render.renderSprite(img.get(), sprite, doc::frame_t(frame));
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
}

// a layer alone (a group: its visible layers), the top left w x h of it at a frame
void layerPixels(const doc::Sprite* sprite, const doc::Layer* layer, int frame, int w, int h, std::vector<uint32_t>& px)
{
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render render;
  const doc::Palette* pal = sprite->palette(doc::frame_t(frame));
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
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y) std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
}

doc::Layer* layerByName(const doc::Sprite* sprite, const std::string& name)
{
  if (name.empty()) return nullptr;
  std::vector<doc::Layer*> all;
  sprite->getLayersList(all);
  for (doc::Layer* l : all)
    if (l->name() == name) return l;
  return nullptr;
}

// the pixels of an image file
bool imagePixels(const std::string& path, std::vector<uint32_t>& px, int& w, int& h)
{
  std::unique_ptr<Document> d(load_document(nullptr, path.c_str()));
  if (!d || !d->sprite()) return false;
  spritePixels(d->sprite(), 0, px, w, h);
  return w > 0 && h > 0;
}

bool writeFile(const std::string& path, const std::string& data)
{
  std::ofstream out(path, std::ios::binary);
  out.write(data.data(), std::streamsize(data.size()));
  return bool(out);
}

std::string fileStem(const std::string& path)
{
  std::string t = base::get_file_title(path);
  return t.empty() ? std::string("Model") : t;
}

// the frames the longest action of an imported model needs
int longestAction(const model3d::Mesh& m)
{
  int n = 0;
  for (const model3d::Action& a : m.anim.actions) n = std::max(n, a.len);
  return n;
}

std::string skeletonText(const model3d::Mesh& m)
{
  std::string t = std::to_string(m.anim.bones.size()) + " bone(s)";
  if (!m.anim.actions.empty()) {
    t += " and " + std::to_string(m.anim.actions.size()) + " animation(s):";
    for (size_t i = 0; i < m.anim.actions.size() && i < 6; ++i) t += (i ? ", " : " ") + m.anim.actions[i].name;
    if (m.anim.actions.size() > 6) t += ", ...";
  }
  return t;
}

// an image of an imported model, read (w = 0: it could not be read)
struct Decoded {
  std::vector<uint32_t> px;
  int w = 0, h = 0;
  std::string name;
};

std::vector<Decoded> decodeImages(const model3d::ImportedModel& im, std::string& notes)
{
  std::vector<Decoded> out(im.images.size());
  for (size_t i = 0; i < im.images.size(); ++i) {
    const model3d::ImportedImage& img = im.images[i];
    Decoded& d = out[i];
    d.name = img.name.empty() ? std::string("Texture") : img.name;
    bool ok = false;
    if (!img.path.empty()) ok = imagePixels(img.path, d.px, d.w, d.h);
    else if (!img.data.empty()) {
      const std::string tmp = base::join_path(base::get_temp_path(), "l3d-import-texture-" + std::to_string(i) + "." +
                                              (img.ext.empty() ? std::string("png") : img.ext));
      if (writeFile(tmp, std::string(img.data.begin(), img.data.end()))) {
        ok = imagePixels(tmp, d.px, d.w, d.h);
        base::delete_file(tmp);
      }
    }
    if (!ok) {
      d.w = d.h = 0;
      d.px.clear();
      notes += "; the texture " + d.name + " could not be read";
    }
  }
  return out;
}

// the layers an imported model brings: one per image read, and one filled with the color of each
// material that has no texture (so it can be painted; the material's color becomes white)
struct NewLayer {
  std::string name;
  std::vector<uint32_t> px;
  int w = 0, h = 0;
};

std::vector<NewLayer> materialLayers(model3d::ImportedModel& im, std::vector<Decoded>& dec, int sw, int sh,
                                     const std::function<bool(const std::string&)>& taken)
{
  std::vector<NewLayer> out;
  std::set<std::string> used;
  auto unique = [&](const std::string& base) {
    std::string n = base.empty() ? std::string("Texture") : base;
    for (int k = 2; taken(n) || used.count(n); ++k) n = base + " " + std::to_string(k);
    used.insert(n);
    return n;
  };
  std::vector<std::string> layerOf(dec.size());
  for (size_t i = 0; i < dec.size(); ++i) {
    if (dec[i].w <= 0) continue;
    NewLayer l;
    l.name = layerOf[i] = unique(dec[i].name);
    l.w = dec[i].w;
    l.h = dec[i].h;
    l.px = std::move(dec[i].px);
    out.push_back(std::move(l));
  }
  auto ch = [](double v) { return std::clamp(int(std::lround(v * 255)), 0, 255); };
  for (size_t m = 0; m < im.mesh.materials.size() && m < im.maps.size(); ++m) {
    model3d::Material& mt = im.mesh.materials[m];
    const model3d::ImportedMaps& maps = im.maps[m];
    auto layer = [&](int k) { return k >= 0 && size_t(k) < layerOf.size() ? layerOf[size_t(k)] : std::string(); };
    mt.texture = layer(maps.base);
    mt.normalTex = layer(maps.normal);
    mt.emissionTex = layer(maps.emission);
    if (!mt.texture.empty()) {
      const Decoded& d = dec[size_t(maps.base)];
      mt.texW = d.w == sw ? 0 : d.w;
      mt.texH = d.h == sh ? 0 : d.h;
      continue;
    }
    NewLayer l;
    l.name = mt.texture = unique(mt.name);
    l.w = sw;
    l.h = sh;
    l.px.assign(size_t(sw) * sh, doc::rgba(ch(mt.color[0]), ch(mt.color[1]), ch(mt.color[2]), ch(mt.color[3])));
    mt.color = {{1, 1, 1, 1}};
    out.push_back(std::move(l));
  }
  return out;
}

doc::ImageRef layerImage(const NewLayer& l)
{
  doc::ImageRef img(doc::Image::create(doc::IMAGE_RGB, l.w, l.h));
  for (int y = 0; y < l.h; ++y) std::memcpy(img->getPixelAddress(0, y), &l.px[size_t(y) * l.w], size_t(l.w) * 4);
  return img;
}

// the textures of an imported model become its materials' own texture sprites (one frame
// each, its texture size: tw x th when it has none of its own), after finishImport (which
// gave the UVs that size). Returns key -> bytes; the layers left are the normal and emission
// maps only.
std::map<std::string, std::string> materialSprites(model3d::Mesh& mesh, std::vector<NewLayer>& layers, int tw, int th,
                                                   const std::function<bool(const std::string&)>& taken)
{
  std::map<std::string, std::string> out;
  std::map<std::string, std::string> keyOf;   // a layer and size -> its sprite
  for (model3d::Material& mt : mesh.materials) {
    if (!mt.sprite.empty() || mt.texture.empty()) continue;
    const NewLayer* l = nullptr;
    for (const NewLayer& x : layers)
      if (x.name == mt.texture) l = &x;
    const int w = std::max(1, mt.texW > 0 ? mt.texW : tw), h = std::max(1, mt.texH > 0 ? mt.texH : th);
    const std::string id = mt.texture + "\x01" + std::to_string(w) + "x" + std::to_string(h);
    auto known = keyOf.find(id);
    if (known != keyOf.end())
      mt.sprite = known->second;
    else if (l) {
      std::unique_ptr<Document> td = m3dtex::make(w, h, 1, 0, mt.texture);
      if (auto cel = td->sprite()->folder()->getFirstLayer()->cel(doc::frame_t(0)))
        for (int y = 0; y < h && y < l->h; ++y)
          std::memcpy(cel->image()->getPixelAddress(0, y), &l->px[size_t(y) * l->w], size_t(std::min(w, l->w)) * 4);
      const std::string bytes = m3dtex::encode(td.get());
      if (!bytes.empty()) {
        std::string base;
        for (char c : mt.name) base += (std::isalnum((unsigned char)c) ? c : '_');
        if (base.empty()) base = "texture";
        std::string key = base;
        for (int k = 2; taken(key) || out.count(key); ++k) key = base + "_" + std::to_string(k);
        out[key] = bytes;
        keyOf[id] = key;
        mt.sprite = key;
      }
    }
    mt.texture.clear();
    mt.texW = mt.texH = 0;
  }
  // the layers no normal or emission map uses are not added
  layers.erase(std::remove_if(layers.begin(), layers.end(),
                              [&](const NewLayer& l) {
                                for (const model3d::Material& mt : mesh.materials)
                                  if (mt.normalTex == l.name || mt.emissionTex == l.name) return false;
                                return true;
                              }),
               layers.end());
  return out;
}

bool isOn(const std::string& v, bool def)
{
  if (v.empty()) return def;
  return v != "0" && v != "false" && v != "no";
}

// The 3D animation keeps its own frame count in the model, apart from the sprite's.
static std::string modelWithFrames(const std::string& text, int frames)
{
  model3d::Mesh m;
  if (!model3d::deserialize(text, m)) return text;
  m.anim.frames = std::max(1, frames);
  return model3d::serialize(m);
}

} // namespace

// File > New 3D Model: a new sprite (the texture) with a cube
class NewModel3dCommand : public Command {
public:
  NewModel3dCommand() : Command("NewModel3D", "New 3D Model", CmdRecordableFlag) { }

protected:
  void onExecute(Context* context) override
  {
    const int w = 128, h = 128;
    std::unique_ptr<doc::Sprite> sprite(doc::Sprite::createBasicSprite(doc::IMAGE_RGB, w, h, 256));
    get_default_palette()->copyColorsTo(*sprite->palette(doc::frame_t(0)));
    // the texture starts painted in one color, so the model is seen
    if (doc::Layer* layer = sprite->folder()->getFirstLayer()) {
      layer->setName("Texture");
      if (layer->isImage())
        if (auto cel = layer->cel(doc::frame_t(0)))
          doc::clear_image(cel->image(), doc::rgba(150, 150, 158, 255));
    }
    sprite->setModel3d(modelWithFrames(startingModel("Cube", w, h), 1));
    sprite->setFrameDuration(doc::frame_t(0), 83);   // the animation starts at 12 fps

    std::unique_ptr<Document> doc(new Document(sprite.get()));
    sprite.release();
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Model-%04d", ++g_modelCounter);
    doc->setFilename(buf);
    doc->setContext(context);
    Document* d = doc.release();
    if (context->isUIAvailable())
      if (Model3dView* view = Model3dView::show(d))
        view->hideDocumentView();   // no 2D tab for the default gray material
  }
};

// File > Import 3D Model: OBJ, glTF / GLB, FBX, DAE, STL or PLY as a new 3D model (with its
// texture when it has one), or into the active model (into=1)
class ImportModel3dCommand : public Command {
public:
  ImportModel3dCommand() : Command("ImportModel3D", "Import 3D Model", CmdRecordableFlag) { }

protected:
  void onLoadParams(const Params& params) override
  {
    m_filename = params.get("filename");
    m_into = isOn(params.get("into"), false);
  }

  std::vector<CommandParamInfo> onDescribeParams() const override
  {
    return {{"filename", "The model file (obj, gltf, glb, fbx, dae, stl, ply). Empty opens the file dialog.", false, ""},
            {"into", "1: add its objects to the active file (its 3D model, or a new one on its sprite) instead of making a new file.", false, "0"}};
  }

  void onExecute(Context* context) override
  {
    std::string filename = m_filename;
    if (m_into && !modelDocument(context)) {
      reportError(context, "Import into this file: open or select a file first");
      return;
    }
    if (filename.empty() && context->isUIAvailable())
      filename = app::show_file_selector(app::m3d::tr(m_into ? "Import Model into the Scene" : "Import 3D Model"), "",
                                         model3d::importExtensions(), FileSelectorType::Open);
    if (filename.empty()) return;

    model3d::ImportedModel im;
    std::string error;
    if (!model3d::importModelFile(filename, im, error)) {
      reportError(context, "Import 3D Model: " + error);
      return;
    }
    std::string notes;
    for (const std::string& n : im.notes) notes += "; " + n;
    std::vector<Decoded> dec = decodeImages(im, notes);

    if (m_into) {
      Document* doc = modelDocument(context);
      if (!doc) {
        reportError(context, "Import into this file: open or select a file first");
        return;
      }
      doc::Sprite* spr = doc->sprite();
      const bool hadModel = !spr->model3d().empty();
      // Faces without a material would show the whole sprite: the art of the scene's own
      // materials (and their art frames). Into a scene they get a material and a layer of
      // their own.
      if (hadModel) {
        bool bare = false;
        for (const model3d::Face& f : im.mesh.faces)
          if (f.mat < 1 || f.mat > int(im.mesh.materials.size())) bare = true;
        if (bare) {
          model3d::Material mt;
          mt.name = fileStem(filename);
          if (mt.name.empty()) mt.name = "Material";
          mt.color = {{0.8, 0.8, 0.8, 1}};
          im.mesh.materials.push_back(mt);
          im.maps.resize(im.mesh.materials.size());
          for (model3d::Face& f : im.mesh.faces)
            if (f.mat < 1 || f.mat > int(im.mesh.materials.size()) - 1) f.mat = int(im.mesh.materials.size());
        }
      }
      // the materials' textures become new layers (the canvas grows when one is bigger)
      int layersAdded = 0, spritesAdded = 0;
      std::vector<NewLayer> layers;
      if (!im.mesh.materials.empty() && spr->pixelFormat() != doc::IMAGE_RGB) {
        notes += "; the textures need an RGB sprite (Sprite > Color Mode > RGB): they were not added";
        for (model3d::Material& mt : im.mesh.materials) mt.texture.clear();
      }
      else if (!im.mesh.materials.empty()) {
        int nw = spr->width(), nh = spr->height();
        for (const Decoded& d : dec) {
          nw = std::max(nw, d.w);
          nh = std::max(nh, d.h);
        }
        layers = materialLayers(im, dec, nw, nh, [&](const std::string& n) {
          std::vector<doc::Layer*> all;
          spr->getLayersList(all);
          for (doc::Layer* l : all)
            if (l->name() == n) return true;
          return false;
        });
        // the textures go into the materials' own sprites (the UVs in their size)
        model3d::finishImport(im, nw, nh);
        const std::map<std::string, std::string> sprites =
          materialSprites(im.mesh, layers, nw, nh, [&](const std::string& k) { return spr->materialSprites().count(k) > 0; });
        try {
          ContextWriter writer(context);
          Transaction transaction(writer.context(), "Import Textures");
          DocumentApi api = doc->getApi(transaction);
          if (!layers.empty() && (nw != spr->width() || nh != spr->height())) {
            api.cropSprite(spr, gfx::Rect(0, 0, nw, nh));
            notes += "; the canvas grew to " + std::to_string(nw) + "x" + std::to_string(nh) + " for the maps";
          }
          for (const NewLayer& l : layers) {
            doc::LayerImage* layer = api.newLayer(spr, l.name);
            api.addCel(layer, doc::frame_t(0), layerImage(l));
            for (doc::frame_t f(1); f < spr->totalFrames(); ++f) api.copyCel(layer, doc::frame_t(0), layer, f, true);
            ++layersAdded;
          }
          for (const auto& kv : sprites) {
            transaction.execute(new cmd::SetMaterialSprite(spr, kv.first, kv.second));
            ++spritesAdded;
          }
          // a file without a 3D model: the imported one becomes its model (in the same step)
          if (!hadModel) transaction.execute(new cmd::SetModel3d(spr, model3d::serialize(im.mesh)));
          transaction.commit();
        }
        catch (const std::exception& e) {
          reportError(context, std::string("Import 3D Model: ") + e.what());
          return;
        }
      }
      if (im.mesh.materials.empty() || spr->pixelFormat() != doc::IMAGE_RGB)
        model3d::finishImport(im, spr->width(), spr->height());
      const std::string withTex =
        (spritesAdded ? ", " + std::to_string(spritesAdded) + " texture sprite(s)" : std::string()) +
        (layersAdded ? ", " + std::to_string(layersAdded) + " map layer(s)" : std::string());
      if (!hadModel) {
        if (im.mesh.materials.empty() || spr->pixelFormat() != doc::IMAGE_RGB) {
          ContextWriter writer(context);
          Transaction transaction(writer.context(), "Import 3D Model");
          im.mesh.anim.frames = std::max(1, int(spr->totalFrames()));
          transaction.execute(new cmd::SetModel3d(spr, model3d::serialize(im.mesh)));
          transaction.commit();
        }
        Model3dView* view = context->isUIAvailable() ? Model3dView::show(doc) : nullptr;
        const int added = view ? view->ensureFrames(longestAction(im.mesh)) : 0;
        if (view) {
          view->hideDocumentView();   // the imported model's gray material has no 2D tab
          view->editor().frameSelection();
          view->viewsChanged();
        }
        std::string what = std::to_string(im.mesh.objNames.size()) + " object(s), " + std::to_string(im.mesh.faces.size()) + " faces";
        if (!im.mesh.materials.empty()) what += ", " + std::to_string(im.mesh.materials.size()) + " material(s)";
        if (!im.mesh.anim.bones.empty()) what += ", " + skeletonText(im.mesh);
        if (added) what += ", " + std::to_string(added) + " new frame(s)";
        report(context, "Imported " + what + withTex + " from " + base::get_file_name(filename) + notes);
        return;
      }
      if (Model3dView* view = Model3dView::show(doc)) {
        view->hideDocumentView();
        int bones = 0;
        const int n = view->editor().appendModel(im.mesh, &bones);
        // the sprite's frames must reach the end of the longest action
        const int added = view->ensureFrames(longestAction(im.mesh));
        if (!im.mesh.faces.empty()) view->editor().frameSelection();   // the new objects are selected
        view->viewsChanged();
        std::string what = std::to_string(n) + " object(s)";
        if (!im.mesh.materials.empty()) what += ", " + std::to_string(im.mesh.materials.size()) + " material(s)";
        if (bones) what += ", " + skeletonText(im.mesh);
        if (added) what += ", " + std::to_string(added) + " new frame(s)";
        if (bones && im.mesh.faces.empty())
          notes += "; give the meshes weights for the new bones (Weight Paint > Automatic Weights)";
        report(context, "Imported " + what + withTex + " from " + base::get_file_name(filename) + notes);
      }
      return;
    }

    // a new file: a layer per texture (the sprite as big as the biggest), or a plain one
    int w = 0, h = 0;
    for (const Decoded& d : dec) {
      w = std::max(w, d.w);
      h = std::max(h, d.h);
    }
    if (w <= 0 || h <= 0) w = h = 128;
    std::vector<NewLayer> layers;
    if (!im.mesh.materials.empty()) layers = materialLayers(im, dec, w, h, [](const std::string&) { return false; });
    const int textures = int(std::count_if(dec.begin(), dec.end(), [](const Decoded& d) { return d.w > 0; }));
    model3d::finishImport(im, w, h);
    // the textures go into the materials' own sprites; layers only for the normal and emission maps
    const std::map<std::string, std::string> sprites =
      materialSprites(im.mesh, layers, w, h, [](const std::string&) { return false; });

    std::unique_ptr<doc::Sprite> sprite(doc::Sprite::createBasicSprite(doc::IMAGE_RGB, w, h, 256));
    get_default_palette()->copyColorsTo(*sprite->palette(doc::frame_t(0)));
    if (doc::Layer* layer = sprite->folder()->getFirstLayer()) {
      layer->setName(layers.empty() ? "Texture" : layers[0].name);
      if (layer->isImage())
        if (auto cel = layer->cel(doc::frame_t(0))) {
          if (layers.empty())
            doc::clear_image(cel->image(), doc::rgba(150, 150, 158, 255));
          else {
            doc::clear_image(cel->image(), 0);
            const NewLayer& l = layers[0];
            for (int y = 0; y < l.h; ++y)
              std::memcpy(cel->image()->getPixelAddress(0, y), &l.px[size_t(y) * l.w], size_t(l.w) * 4);
          }
        }
    }
    for (size_t i = 1; i < layers.size(); ++i) {
      doc::LayerImage* layer = new doc::LayerImage(sprite.get());
      layer->setName(layers[i].name);
      sprite->folder()->addLayer(layer);
      layer->addCel(std::make_shared<doc::Cel>(doc::frame_t(0), layerImage(layers[i])));
    }
    // the frames of the animation (the textures repeat: linked cels), at its frame rate
    const int fps = im.fps > 0 ? int(std::lround(im.fps)) : 12;
    const int frames = std::max(1, longestAction(im.mesh));
    im.mesh.anim.frames = frames;
    sprite->setModel3d(model3d::serialize(im.mesh));
    for (const auto& kv : sprites) sprite->setMaterialSprite(kv.first, kv.second);
    sprite->setTotalFrames(doc::frame_t(frames));
    for (doc::Layer* l : sprite->folder()->getLayersList())
      if (l->isImage())
        if (auto cel0 = static_cast<doc::LayerImage*>(l)->cel(doc::frame_t(0)))
          for (int f = 1; f < frames; ++f)
            static_cast<doc::LayerImage*>(l)->addCel(std::make_shared<doc::Cel>(doc::frame_t(f), cel0->dataRef()));
    sprite->setFrameRangeDuration(doc::frame_t(0), doc::frame_t(frames - 1), int(std::lround(1000.0 / std::max(1, fps))));
    const bool textured = textures > 0;

    std::unique_ptr<Document> doc(new Document(sprite.get()));
    sprite.release();
    doc->setFilename(fileStem(filename));
    doc->setContext(context);
    Document* d = doc.release();
    if (context->isUIAvailable())
      if (Model3dView* view = Model3dView::show(d)) {
        view->hideDocumentView();   // no 2D tab for the default gray material
        view->editor().frameSelection();   // nothing selected: the whole model
        view->viewsChanged();
      }
    std::string what = std::to_string(im.mesh.objNames.size()) + " object(s), " + std::to_string(im.mesh.faces.size()) + " faces";
    if (!im.mesh.anim.bones.empty()) what += ", " + skeletonText(im.mesh);
    if (im.mesh.faces.empty())
      notes += "; import it into a model (Into the Scene) or add meshes and give them weights (Weight Paint > Automatic Weights)";
    if (!im.mesh.materials.empty()) what += ", " + std::to_string(im.mesh.materials.size()) + " material(s)";
    if (textured) what += ", " + std::to_string(textures) + " texture(s)";
    report(context, "Imported " + what + " from " + base::get_file_name(filename) + notes);
  }

private:
  std::string m_filename;
  bool m_into = false;
};

// File > Export 3D Model: glTF / GLB, FBX, DAE, OBJ, STL or PLY, all the objects or the
// selected ones, with or without the bones and actions, with or without the texture
class ExportModel3dCommand : public Command {
public:
  ExportModel3dCommand() : Command("ExportModel3D", "Export 3D Model", CmdRecordableFlag) { }

protected:
  bool onEnabled(Context* context) override
  {
    Document* doc = modelDocument(context);
    return doc && !doc->sprite()->model3d().empty();
  }

  void onLoadParams(const Params& params) override
  {
    m_filename = params.get("filename");
    m_selected = isOn(params.get("selected"), false);
    m_noObjects = isOn(params.get("noObjects"), false);
    m_armature = isOn(params.get("armature"), true);
    m_animation = isOn(params.get("animation"), true);
    m_materials = isOn(params.get("materials"), true);
  }

  std::vector<CommandParamInfo> onDescribeParams() const override
  {
    return {{"filename", "Where to write it (gltf, glb, fbx, dae, obj, stl, ply). Empty opens the dialogs.", false, ""},
            {"selected", "1: only the selected objects of the 3D view.", false, "0"},
            {"noObjects", "1: no object at all: the armature alone (gltf, glb, fbx).", false, "0"},
            {"armature", "0: the meshes alone, without bones or skinning.", false, "1"},
            {"animation", "0: without the bones and the actions.", false, "1"},
            {"materials", "0: without the material and the texture.", false, "1"}};
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc || doc->sprite()->model3d().empty()) return;
    doc::Sprite* sprite = doc->sprite();
    Model3dView* view = Model3dView::find(doc);
    std::set<int> selection;
    if (view) selection = view->editor().selectedObjects();

    std::string filename = m_filename;
    bool selected = m_selected, noObjects = m_noObjects, armature = m_armature;
    bool animation = m_animation, materials = m_materials;
    if (filename.empty()) {
      if (!context->isUIAvailable()) return;
      filename = app::show_file_selector(app::m3d::tr("Export 3D Model"), fileStem(doc->filename()) + ".glb",
                                         model3d::exportExtensions(), FileSelectorType::Save);
      if (filename.empty()) return;
      if (base::get_file_extension(filename).empty()) filename += ".glb";
      if (!askOptions(filename, !selection.empty(), selected, animation, materials)) return;
    }
    if (!model3d::canExport(filename)) {
      reportError(context, "Export 3D Model: unknown format: " + base::get_file_name(filename));
      return;
    }

    model3d::Mesh mesh;
    if (!model3d::deserialize(sprite->model3d(), mesh)) {
      reportError(context, "Export 3D Model: the model could not be read");
      return;
    }
    model3d::ExportOptions o;
    if (noObjects) {
      o.noObjects = true;
      o.objects.clear();
    }
    else if (selected) {
      if (selection.empty()) {
        reportError(context, "Export 3D Model: no object is selected in the 3D view");
        return;
      }
      o.objects = selection;
    }
    o.armature = armature;
    o.animation = animation;
    o.materials = materials;
    o.tw = sprite->width();
    o.th = sprite->height();
    o.fps = std::max(1.0, double(std::lround(1000.0 / std::max(1, int(sprite->frameDuration(doc::frame_t(0)))))));
    std::vector<unsigned char> png;
    if (materials) {
      // the faces without a material: the default material, its fixed gray (a plain image
      // of the UVs' size)
      const int w = std::max(1, sprite->width()), h = std::max(1, sprite->height());
      const std::vector<uint32_t> px(size_t(w) * h, model3d::kDefaultMaterialColor);
      png = model3d::encodePNG(px, w, h);
      o.texturePNG = png;
      if (model3d::exportUsesTextureFile(filename)) o.textureFile = fileStem(filename) + ".png";
    }
    // the materials' textures: each layer (at its size) once, a PNG next to the model or inside it
    std::vector<model3d::ExportFile> texFiles;
    if (materials) {
      std::map<std::string, int> done;
      const bool sideFiles = model3d::exportUsesTextureFile(filename);
      for (const model3d::Material& mt : mesh.materials) {
        model3d::ExportMaps maps;
        auto image = [&](const std::string& layerName) -> int {
          doc::Layer* layer = layerByName(sprite, layerName);
          if (!layer) return -1;
          const int w = mt.texW > 0 ? std::min(mt.texW, sprite->width()) : sprite->width();
          const int h = mt.texH > 0 ? std::min(mt.texH, sprite->height()) : sprite->height();
          const std::string key = layerName + "|" + std::to_string(w) + "x" + std::to_string(h);
          auto it = done.find(key);
          if (it != done.end()) return it->second;
          std::vector<uint32_t> px;
          layerPixels(sprite, layer, 0, w, h, px);
          model3d::ExportImage img;
          img.png = model3d::encodePNG(px, w, h);
          if (sideFiles) {
            std::string n = layerName;
            for (char& c : n)
              if (!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
            img.file = fileStem(filename) + "_" + n + ".png";
            for (int k = 2; std::any_of(o.images.begin(), o.images.end(),
                                        [&](const model3d::ExportImage& e) { return e.file == img.file; }); ++k)
              img.file = fileStem(filename) + "_" + n + "_" + std::to_string(k) + ".png";
            texFiles.push_back({base::join_path(base::get_file_path(filename), img.file),
                                std::string(img.png.begin(), img.png.end())});
          }
          o.images.push_back(std::move(img));
          return done[key] = int(o.images.size()) - 1;
        };
        // a material's own texture sprite: its first frame, all its size
        auto ownSprite = [&](const std::string& key) -> int {
          app::Document* td = m3dtex::current(doc, key);
          if (!td) return -1;
          auto it = done.find("\x01" + key);
          if (it != done.end()) return it->second;
          std::vector<uint32_t> px;
          int w = 0, h = 0;
          spritePixels(td->sprite(), 0, px, w, h);
          model3d::ExportImage img;
          img.png = model3d::encodePNG(px, w, h);
          if (sideFiles) {
            std::string n = mt.name;
            for (char& c : n)
              if (!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
            img.file = fileStem(filename) + "_" + n + ".png";
            for (int k = 2; std::any_of(o.images.begin(), o.images.end(),
                                        [&](const model3d::ExportImage& e) { return e.file == img.file; }); ++k)
              img.file = fileStem(filename) + "_" + n + "_" + std::to_string(k) + ".png";
            texFiles.push_back({base::join_path(base::get_file_path(filename), img.file),
                                std::string(img.png.begin(), img.png.end())});
          }
          o.images.push_back(std::move(img));
          return done["\x01" + key] = int(o.images.size()) - 1;
        };
        // one layer of the material's own texture sprite (its frame 0, its size)
        auto ownLayer = [&](const std::string& key, const std::string& layerName) -> int {
          app::Document* td = m3dtex::current(doc, key);
          if (!td) return -1;
          doc::Layer* layer = layerByName(td->sprite(), layerName);
          if (!layer) return -1;
          const std::string ck = "\x02" + key + "|" + layerName;
          auto it = done.find(ck);
          if (it != done.end()) return it->second;
          std::vector<uint32_t> px;
          const int w = td->sprite()->width(), h = td->sprite()->height();
          layerPixels(td->sprite(), layer, 0, w, h, px);
          model3d::ExportImage img;
          img.png = model3d::encodePNG(px, w, h);
          if (sideFiles) {
            std::string n = layerName;
            for (char& c : n)
              if (!std::isalnum((unsigned char)c) && c != '-' && c != '_') c = '_';
            img.file = fileStem(filename) + "_" + n + ".png";
            for (int k = 2; std::any_of(o.images.begin(), o.images.end(),
                                        [&](const model3d::ExportImage& e) { return e.file == img.file; }); ++k)
              img.file = fileStem(filename) + "_" + n + "_" + std::to_string(k) + ".png";
            texFiles.push_back({base::join_path(base::get_file_path(filename), img.file),
                                std::string(img.png.begin(), img.png.end())});
          }
          o.images.push_back(std::move(img));
          return done[ck] = int(o.images.size()) - 1;
        };
        // normal/emission maps: a layer of the material's own sprite when it has one
        // there, else a layer of the model's sprite (imported maps stayed there)
        auto ownOrModel = [&](const std::string& layerName) -> int {
          if (layerName.empty()) return -1;
          if (!mt.sprite.empty()) {
            const int v = ownLayer(mt.sprite, layerName);
            if (v >= 0) return v;
          }
          return image(layerName);
        };
        maps.base = mt.sprite.empty() ? image(mt.texture) : ownSprite(mt.sprite);
        maps.normal = ownOrModel(mt.normalTex);
        maps.emission = ownOrModel(mt.emissionTex);
        o.maps.push_back(maps);
      }
    }
    std::vector<model3d::ExportFile> files;
    std::string error;
    if (!model3d::exportModel(mesh, filename, o, files, error)) {
      reportError(context, "Export 3D Model: " + error);
      return;
    }
    if (!o.textureFile.empty())
      texFiles.insert(texFiles.begin(), {base::join_path(base::get_file_path(filename), o.textureFile), std::string(png.begin(), png.end())});
    // only the textures the written model names
    for (model3d::ExportFile& f : texFiles) {
      const std::string name = base::get_file_name(f.path);
      if (std::any_of(files.begin(), files.end(), [&](const model3d::ExportFile& g) { return g.data.find(name) != std::string::npos; }))
        files.push_back(std::move(f));
    }
    for (const model3d::ExportFile& f : files)
      if (!writeFile(f.path, f.data)) {
        reportError(context, "Export 3D Model: cannot write " + f.path);
        return;
      }
    std::string what = noObjects ? std::string("the armature alone")
                                 : selected ? std::to_string(o.objects.size()) + " selected object(s)"
                                            : std::string("the model");
    if (!armature) what += " (without the armature)";
    if (animation && model3d::exportKeepsAnimation(filename) && !mesh.anim.bones.empty()) what += " with bones and actions";
    else if (animation && model3d::exportKeepsAnimation(filename) && !mesh.anim.objs.empty()) what += " with its actions";
    report(context, "Exported " + what + " to " + base::get_file_name(filename) +
                      (files.size() > 1 ? " (+" + std::to_string(files.size() - 1) + " file(s))" : ""));
  }

private:
  // the options of the export; false when cancelled
  static bool askOptions(const std::string& filename, bool hasSelection, bool& selected, bool& animation, bool& materials)
  {
    using namespace ui;
    Window win(Window::WithTitleBar, app::m3d::tr("Export 3D Model"));
    auto* box = new Box(VERTICAL);
    box->addChild(new Label(base::get_file_name(filename)));
    auto* sel = new CheckBox(app::m3d::tr("Only the selected objects"));
    sel->setSelected(hasSelection && selected);
    sel->setEnabled(hasSelection);
    auto* anim = new CheckBox(app::m3d::tr("Bones and animations"));
    const bool canAnim = model3d::exportKeepsAnimation(filename);
    anim->setSelected(canAnim && animation);
    anim->setEnabled(canAnim);
    auto* mat = new CheckBox(app::m3d::tr("Texture and materials"));
    const bool canMat = base::string_to_lower(base::get_file_extension(filename)) != "stl";
    mat->setSelected(canMat && materials);
    mat->setEnabled(canMat);
    box->addChild(sel);
    box->addChild(anim);
    box->addChild(mat);
    if (!canAnim) box->addChild(new Label(app::m3d::tr("(this format keeps no animation: use glTF, GLB or FBX)")));
    auto* row = new Box(HORIZONTAL | HOMOGENEOUS);
    auto* ok = new Button(app::m3d::tr("Export"));
    auto* cancel = new Button(app::m3d::tr("Cancel"));
    ok->Click.connect([&win, ok](Event&) { win.closeWindow(ok); });
    cancel->Click.connect([&win, cancel](Event&) { win.closeWindow(cancel); });
    row->addChild(ok);
    row->addChild(cancel);
    box->addChild(row);
    win.addChild(box);
    win.remapWindow();
    win.centerWindow();
    win.openWindowInForeground();
    if (win.closer() != ok) return false;
    selected = sel->isSelected();
    animation = anim->isSelected();
    materials = mat->isSelected();
    return true;
  }

  std::string m_filename;
  bool m_selected = false, m_noObjects = false, m_armature = true;
  bool m_animation = true, m_materials = true;
};

// View > 3D View: the 3D view of the active sprite (a sprite without a
// model gets a cube first)
class Model3dViewCommand : public Command {
public:
  Model3dViewCommand() : Command("Model3DView", "3D View", CmdUIOnlyFlag) { }

protected:
  bool onEnabled(Context* context) override
  {
    return context->checkFlags(ContextFlags::ActiveDocumentIsWritable);
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc) return;
    doc::Sprite* sprite = doc->sprite();
    if (sprite->model3d().empty()) {
      ContextWriter writer(context);
      Transaction transaction(writer.context(), "Make 3D Model");
      transaction.execute(
        new cmd::SetModel3d(sprite, modelWithFrames(startingModel("Cube", sprite->width(), sprite->height()),
                                                    int(sprite->totalFrames()))));
      transaction.commit();
    }
    Model3dView::show(doc);
  }
};

// UV Editing: opens or closes the UV panel of the 3D view of the sprite
class Model3dUvViewCommand : public Command {
public:
  Model3dUvViewCommand() : Command("Model3DUVView", "3D UV Editing", CmdUIOnlyFlag) { }

protected:
  bool onEnabled(Context* context) override
  {
    Document* doc = modelDocument(context);
    return doc && !doc->sprite()->model3d().empty();
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc) return;
    if (Model3dView* view = Model3dView::show(doc)) view->toggleUvView();
  }
};

// Outliner: opens or closes the Outliner of the 3D view of the sprite
class Model3dOutlinerCommand : public Command {
public:
  Model3dOutlinerCommand() : Command("Model3DOutliner", "3D Outliner", CmdUIOnlyFlag) { }

protected:
  bool onEnabled(Context* context) override
  {
    Document* doc = modelDocument(context);
    return doc && !doc->sprite()->model3d().empty();
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc) return;
    if (Model3dView* view = Model3dView::show(doc)) view->toggleOutlinerView();
  }
};

// Camera Preview: opens or closes what the active camera sees
class Model3dCameraPreviewCommand : public Command {
public:
  Model3dCameraPreviewCommand() : Command("Model3DCameraPreview", "3D Camera Preview", CmdUIOnlyFlag) { }

protected:
  bool onEnabled(Context* context) override
  {
    Document* doc = modelDocument(context);
    return doc && !doc->sprite()->model3d().empty();
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc) return;
    if (Model3dView* view = Model3dView::show(doc)) view->toggleCameraView();
  }
};

// runs an action of the 3D view by its id (e.g. "add:Camera", "side:cam.renderImage"),
// for scripts and keyboard shortcuts
class Model3dActionCommand : public Command {
public:
  Model3dActionCommand() : Command("Model3DAction", "3D View Action", CmdUIOnlyFlag) { }

protected:
  void onLoadParams(const Params& params) override { m_action = params.get("action"); }

  std::vector<CommandParamInfo> onDescribeParams() const override
  {
    return {{"action", "The id of the action (e.g. add:Camera, side:cam.view, side:cam.renderImage).", true, ""}};
  }

  // the params are loaded after this check: it only needs a 3D model
  bool onEnabled(Context* context) override
  {
    Document* doc = modelDocument(context);
    return doc && !doc->sprite()->model3d().empty();
  }

  void onExecute(Context* context) override
  {
    Document* doc = modelDocument(context);
    if (!doc || m_action.empty()) return;
    if (Model3dView* view = Model3dView::show(doc)) {
      // uvmode:paint / uvmode:uv: the mode of UV Editing (opened if needed)
      if (m_action.rfind("uvmode:", 0) == 0) {
        if (!view->uvView()) view->toggleUvView();
        if (view->uvView()) view->uvView()->setPaintMode(m_action == "uvmode:paint");
        view->viewsChanged();
        return;
      }
      // uvprobe: prints where the sprite's pixel 0,0 is on the screen in UV Editing's
      // Paint mode, and its zoom ("uvprobe <x> <y> <scale>", and storage.get("uvprobe") =
      // "x,y,scale" for the script; for tests)
      if (m_action == "uvprobe") {
        if (view->uvView()) view->uvView()->probe();
        return;
      }
      // closeview: closes the 3D view of the active model like Exit does (for tests;
      // CloseAllFiles is not exposed to scripts because it can invalidate wrappers)
      if (m_action == "closeview") {
        if (view)
          App::instance()->workspace()->closeView(view, true);
        return;
      }
      // texprobe: the materials' texture sprites kept in the document, for tests:
      // storage.get("texprobe") = "<count>,<w>x<h>,<frames>,<rgba of pixel 0,0>,<frame shown>,<2D tab>,<model frames>,<model layers>,<pose keys>,<model w>x<h>" (of the first)
      if (m_action == "texprobe") {
        const auto& kept = doc->sprite()->materialSprites();
        std::string out = std::to_string(kept.size());
        if (!kept.empty())
          if (app::Document* td = m3dtex::current(doc, kept.begin()->first)) {
            std::vector<uint32_t> px;
            int w = 0, h = 0;
            spritePixels(td->sprite(), 0, px, w, h);
            char buf[96];
            std::snprintf(buf, sizeof(buf), ",%dx%d,%d,%08x", w, h, int(td->sprite()->totalFrames()),
                          px.empty() ? 0u : unsigned(px[0]));
            out += buf;
            // and the frame of it the first material using it shows now (1-based)
            const auto& mats = view->editor().model().materials;
            for (size_t i = 0; i < mats.size(); ++i)
              if (mats[i].sprite == kept.begin()->first) {
                out += "," + std::to_string(view->editor().materialArtFrameNow(int(i) + 1));
                break;
              }
          }
        if (kept.empty()) out += ",,,,";   // keep the field positions stable
        // the default gray material's sprite stays in memory: no 2D tab for it
        out += "," + std::to_string(UIContext::instance()->getFirstDocumentView(doc) ? 1 : 0);
        // and the model sprite's own frame count (the 2D timeline of the model itself)
        out += "," + std::to_string(int(doc->sprite()->totalFrames()));
        std::vector<doc::Layer*> layers;
        doc->sprite()->getLayersList(layers);
        out += "," + std::to_string(layers.size());
        // and how many pose keyframes the animation has (objects + bones), for tests
        int poseKeys = 0;
        if (view) {
          const auto& anim = view->editor().model().anim;
          for (const auto& kv : anim.objs) poseKeys += int(kv.second.keys.size());
          for (const auto& b : anim.bones) poseKeys += int(b.keys.size());
        }
        out += "," + std::to_string(poseKeys);
        // and the size of the model sprite's canvas
        out += "," + std::to_string(doc->sprite()->width()) + "x" + std::to_string(doc->sprite()->height());
        std::printf("texprobe %s\n", out.c_str());
        std::fflush(stdout);
        script::setStorage(JSON::Value(out), "texprobe", script::defaultStorageDomain());
        return;
      }
      // panelprobe: the panels the active model view owns, for tests:
      // storage.get("panelprobe") = "<uv>,<outliner>,<camera>" (1: open, owned by this view)
      if (m_action == "panelprobe") {
        std::string out = "0,0,0";
        if (view) {
          auto own = [](auto* panel, Model3dView* v) { return panel && panel->owner() == v ? 1 : 0; };
          out = std::to_string(own(view->uvView(), view)) + "," +
                std::to_string(own(view->outlinerView(), view)) + "," +
                std::to_string(own(view->cameraView(), view));
        }
        std::printf("panelprobe %s\n", out.c_str());
        std::fflush(stdout);
        script::setStorage(JSON::Value(out), "panelprobe", script::defaultStorageDomain());
        return;
      }
      // renderanim|<path>: Render Animation to a video file (for tests; the button asks)
      if (m_action.rfind("renderanim|", 0) == 0) {
        const std::string out = view ? view->renderAnimationVideo(m_action.substr(11))
                                     : "Render Animation: no 3D view";
        std::printf("renderanim %s\n", out.c_str());
        std::fflush(stdout);
        script::setStorage(JSON::Value(out), "renderanim", script::defaultStorageDomain());
        return;
      }
      // rendersheet|<cols>|<rows>: Render Frames to Sprite with this grid (for tests; the button asks)
      if (m_action.rfind("rendersheet|", 0) == 0) {
        int cols = 0, rows = 0;
        std::sscanf(m_action.c_str() + 12, "%d|%d", &cols, &rows);
        if (view) view->renderTo("frames", cols, rows);
        return;
      }
      // uvlayer:<name>: the layer UV Editing shows (uvlayer: alone, all of them)
      if (m_action.rfind("uvlayer:", 0) == 0) {
        const std::string name = m_action.substr(8);
        doc::ObjectId id = 0;
        std::function<void(doc::LayerFolder*)> find = [&](doc::LayerFolder* folder) {
          for (doc::Layer* l : folder->getLayersList()) {
            if (!id && l->name() == name) id = l->id();
            if (l->isFolder()) find(static_cast<doc::LayerFolder*>(l));
          }
        };
        if (!name.empty()) find(doc->sprite()->folder());
        view->setUvLayer(id);
        view->viewsChanged();
        return;
      }
      view->editor().runAction(m_action);
      view->viewsChanged();
    }
  }

private:
  std::string m_action;
};

Command* CommandFactory::createImportModel3DCommand()
{
  return new ImportModel3dCommand;
}

Command* CommandFactory::createExportModel3DCommand()
{
  return new ExportModel3dCommand;
}

Command* CommandFactory::createModel3DCameraPreviewCommand()
{
  return new Model3dCameraPreviewCommand;
}

Command* CommandFactory::createModel3DActionCommand()
{
  return new Model3dActionCommand;
}

Command* CommandFactory::createModel3DOutlinerCommand()
{
  return new Model3dOutlinerCommand;
}

Command* CommandFactory::createNewModel3DCommand()
{
  return new NewModel3dCommand;
}

Command* CommandFactory::createModel3DViewCommand()
{
  return new Model3dViewCommand;
}

Command* CommandFactory::createModel3DUVViewCommand()
{
  return new Model3dUvViewCommand;
}

} // namespace app
