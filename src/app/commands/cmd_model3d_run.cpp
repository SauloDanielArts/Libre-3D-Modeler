// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Model3DRun: text commands for the 3D editor, for scripts and AI agents
// (--model3d on the command line). Each command prints one line of JSON.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/app.h"
#include "app/cmd/set_model3d.h"
#include "app/commands/command.h"
#include "app/commands/commands.h"
#include "app/commands/params.h"
#include "app/context.h"
#include "app/context_access.h"
#include "app/document.h"
#include "app/script/api/storage_internal.h"
#include "app/transaction.h"
#include "app/ui/model3d_textures.h"
#include "app/ui/model3d_view.h"
#include "app/ui_context.h"
#include "model3d/light.h"
#include "doc/document.h"
#include "doc/documents.h"
#include "doc/image.h"
#include "doc/layer.h"
#include "doc/primitives.h"
#include "doc/sprite.h"
#include "model3d/editor.h"
#include "model3d/export.h"
#include "model3d/serialize.h"
#include "render/render.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace app {

namespace {

// ===== JSON output =====

std::string quote(const std::string& s)
{
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
    else if (c == '\n') o += "\\n";
    else if (c == '\t') o += "\\t";
    else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += char(c);
  }
  return o + "\"";
}

std::string num(double v) { return model3d::formatNumber(v); }

std::string vec(const model3d::Vec3& v) { return "[" + num(v[0]) + "," + num(v[1]) + "," + num(v[2]) + "]"; }

// ===== the sprite's pixels =====

void renderPixels(const doc::Sprite* spr, int frame, std::vector<uint32_t>& px)
{
  const int w = spr->width(), h = spr->height();
  frame = std::max(0, std::min(frame, int(spr->totalFrames()) - 1));
  std::unique_ptr<doc::Image> img(doc::Image::create(doc::IMAGE_RGB, w, h));
  doc::clear_image(img.get(), 0);
  render::Render r;
  r.setBgType(render::BgType::NONE);
  r.renderSprite(img.get(), spr, doc::frame_t(frame));
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; ++y)
    std::memcpy(&px[size_t(y) * w], img->getPixelAddress(0, y), size_t(w) * 4);
}

// one layer of the sprite alone (the others hidden for a moment)
void layerOnly(doc::Sprite* spr, const std::string& name, int frame, std::vector<uint32_t>& px)
{
  std::vector<doc::Layer*> layers;
  spr->getLayersList(layers);
  std::vector<std::pair<doc::Layer*, bool>> was;
  for (doc::Layer* l : layers) {
    was.push_back({l, l->isVisible()});
    l->setVisible(l->name() == name);
  }
  renderPixels(spr, frame, px);
  for (const auto& w : was) w.first->setVisible(w.second);
}

// ===== a session: the editor of a model while commands run =====

struct Session {
  std::unique_ptr<model3d::Editor> own;   // a model without a 3D view (the program gives each one a view)
  std::string known;                      // the model text the editor has
  std::vector<std::string> notes;         // what a change could not do here
};

std::map<Document*, Session> g_sessions;

void activate(Context* ctx, Document* doc)
{
  if (auto* ui = dynamic_cast<UIContext*>(ctx))
    if (ui->activeDocument() != doc) ui->setActiveDocument(doc);
}

// the textures of the model and its materials at a frame (0-based), into the editor
void loadTextures(Document* doc, model3d::Editor& ed, int frame)
{
  doc::Sprite* spr = doc->sprite();
  std::vector<uint32_t> px;
  renderPixels(spr, frame, px);
  ed.setTexture(px, spr->width(), spr->height());
  std::vector<model3d::Editor::MaterialTexture> mats(ed.model().materials.size());
  for (size_t i = 0; i < mats.size(); ++i) {
    const model3d::Material& mt = ed.model().materials[i];
    if (!mt.sprite.empty()) {
      if (Document* td = m3dtex::current(doc, mt.sprite)) {
        renderPixels(td->sprite(), 0, mats[i].px);
        mats[i].w = td->sprite()->width();
        mats[i].h = td->sprite()->height();
      }
    }
    else if (!mt.texture.empty()) {
      layerOnly(spr, mt.texture, frame, mats[i].px);
      mats[i].w = spr->width();
      mats[i].h = spr->height();
    }
  }
  ed.setMaterialTextures(mats);
}

model3d::Editor& sessionEditor(Context* ctx, Document* doc, Session*& out)
{
  // drop the sessions of closed documents
  for (auto it = g_sessions.begin(); it != g_sessions.end();) {
    const auto& docs = ctx->documents();
    if (std::find(docs.begin(), docs.end(), it->first) == docs.end()) it = g_sessions.erase(it);
    else ++it;
  }
  Session& s = g_sessions[doc];
  out = &s;
  if (Model3dView* view = Model3dView::find(doc)) {
    // without a window (--batch) the view is never laid out: give it a size
    if (!App::instance()->isGui() && view->editor().width() < 16) view->editor().resize(960, 540);
    view->syncModel();
    return view->editor();
  }
  if (!s.own) {
    s.own = std::make_unique<model3d::Editor>();
    model3d::Editor& ed = *s.own;
    ed.resize(960, 540);
    ed.spriteFrames = std::max(1, int(doc->sprite()->totalFrames()));
    ed.fps = std::max(1, int(std::lround(1000.0 / std::max(1, int(doc->sprite()->frameDuration(doc::frame_t(0)))))));
    ed.layerNames = [doc] {
      std::vector<std::string> names;
      std::vector<doc::Layer*> layers;
      doc->sprite()->getLayersList(layers);
      for (doc::Layer* l : layers) if (l->isImage()) names.push_back(l->name());
      return names;
    };
    ed.newSpriteKey = [doc](const std::string& name) { return m3dtex::newKey(doc, name); };
    ed.onCommit = [ctx, doc, &s](const model3d::Editor::Commit& c) {
      try {
        ContextWriter writer(ctx, 500);
        Transaction transaction(writer.context(), c.label, ModifyDocument);
        m3dtex::commitModelLayers(transaction, doc, c);
        m3dtex::commitSprites(transaction, doc, c);
        transaction.execute(new cmd::SetModel3d(doc->sprite(), c.text));
        transaction.commit();
        s.known = c.text;
        if (!c.spriteSizes.empty() || (c.remap && !doc->sprite()->materialSprites().empty()))
          s.notes.push_back("the materials' own texture sprites were not resized or remapped (open the model in the program for that)");
      }
      catch (const std::exception& e) {
        s.notes.push_back(std::string("the change was not saved: ") + e.what());
      }
    };
  }
  model3d::Editor& ed = *s.own;
  if (s.known != doc->sprite()->model3d()) {
    // a new session, or the document changed (undo, another command)
    s.known = doc->sprite()->model3d();
    ed.setModelText(s.known);
    loadTextures(doc, ed, std::max(0, ed.frame() - 1));
  }
  return ed;
}

// ===== input =====

bool parseKey(std::string tok, model3d::KeyEvent& e)
{
  for (char& c : tok) c = char(std::tolower((unsigned char)c));
  for (;;) {
    const size_t plus = tok.find('+');
    if (plus == std::string::npos || plus + 1 >= tok.size()) break;
    const std::string m = tok.substr(0, plus);
    if (m == "ctrl") e.mods.ctrl = true;
    else if (m == "shift") e.mods.shift = true;
    else if (m == "alt") e.mods.alt = true;
    else return false;
    tok = tok.substr(plus + 1);
  }
  if (tok.size() == 4 && tok.rfind("num", 0) == 0) {
    e.numpad = true;
    tok = tok.substr(3);
  }
  if (tok == "esc") tok = "escape";
  else if (tok == "return") tok = "enter";
  else if (tok == "del") tok = "delete";
  else if (tok == "space") tok = " ";
  e.key = tok;
  return !tok.empty();
}

bool parseMouse(const std::vector<std::string>& args, size_t from, model3d::MouseEvent& e)
{
  e.button = model3d::Button::Left;
  for (size_t i = from; i < args.size(); ++i) {
    const std::string& a = args[i];
    if (a == "left") e.button = model3d::Button::Left;
    else if (a == "right") e.button = model3d::Button::Right;
    else if (a == "middle") e.button = model3d::Button::Middle;
    else if (a == "shift") e.mods.shift = true;
    else if (a == "ctrl") e.mods.ctrl = true;
    else if (a == "alt") e.mods.alt = true;
    else return false;
  }
  return true;
}

std::vector<std::string> splitWords(const std::string& line)
{
  // words split by spaces; "quoted words" stay one
  std::vector<std::string> out;
  std::string cur;
  bool q = false, any = false;
  for (char c : line) {
    if (c == '"') { q = !q; any = true; }
    else if (!q && (c == ' ' || c == '\t')) {
      if (any) out.push_back(cur);
      cur.clear();
      any = false;
    }
    else { cur += c; any = true; }
  }
  if (any) out.push_back(cur);
  return out;
}

const char* kHelp =
  "help                         this list\n"
  "new                          a new model (a cube) becomes the active document\n"
  "info                         the model: objects, selection, materials, cameras, lights, bones, actions\n"
  "actions [menu]               the buttons of the bar and their menus (ids for run)\n"
  "run <id>...                  runs actions by id (as the bar and the menus do)\n"
  "number <id> <value>          sets a number button of the bar\n"
  "key <key>...                 presses keys: g, tab, ctrl+z, shift+d, num7, enter, esc\n"
  "select <name>... | all | none  selects objects by name (Object Mode)\n"
  "side [tab]                   the sidebar rows (N): item, tool, view...\n"
  "set <id> <index> <value>     sets a number of the sidebar (index: 0 X, 1 Y, 2 Z)\n"
  "settext <id> <text>          sets a text of the sidebar\n"
  "move <x> <y>                 moves the mouse over the view (the tools follow it)\n"
  "click <x> <y> [right|middle] [shift] [ctrl] [alt]\n"
  "drag <x0> <y0> <x1> <y1> [right|middle] [shift] [ctrl] [alt]\n"
  "view <w> <h>                 the size of the view (batch mode)\n"
  "frame <n>                    goes to frame n of the timeline\n"
  "screenshot <file.png>        the view as it is now, with its overlays\n"
  "render <file.png>            what the render camera sees at the current frame\n"
  "import <file>                adds a model file (OBJ, glTF, GLB, FBX, DAE, STL, PLY)\n"
  "sound <file>                 adds a sound (WAV, OGG, MP3, FLAC, MIDI) at the current frame\n"
  "exportaudio <file.wav>       the mix of the audio tracks over the whole timeline\n"
  "export <file> [anim=0] [materials=0] [armature=0]\n"
  "save [file]                  saves the document (.ase3d), or a copy to file\n"
  "undo / redo                  the document's history\n";

} // namespace

class Model3dRunCommand : public Command {
public:
  Model3dRunCommand() : Command("Model3DRun", "Run 3D Commands", CmdRecordableFlag) { }

protected:
  void onLoadParams(const Params& params) override { m_do = params.get("do"); }

  std::vector<CommandParamInfo> onDescribeParams() const override
  {
    return {{"do", "Commands, one a line or separated by ';' (\"help\" lists them). Each prints a line of JSON.", true, ""}};
  }

  bool onEnabled(Context*) override { return true; }

  void onExecute(Context* ctx) override
  {
    std::string all;
    std::stringstream lines(m_do);
    std::string line;
    while (std::getline(lines, line)) {
      size_t start = 0;
      for (;;) {
        const size_t semi = line.find(';', start);
        const std::string one = line.substr(start, semi == std::string::npos ? std::string::npos : semi - start);
        const std::vector<std::string> w = splitWords(one);
        if (!w.empty()) {
          const std::string out = runOne(ctx, w);
          std::printf("%s\n", out.c_str());
          std::fflush(stdout);
          all += out + "\n";
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
      }
    }
    script::setStorage(JSON::Value(all), "model3drun", script::defaultStorageDomain());
  }

private:
  std::string runOne(Context* ctx, const std::vector<std::string>& w)
  {
    const std::string& c = w[0];
    auto fail = [&](const std::string& why) { return "{\"cmd\":" + quote(c) + ",\"ok\":false,\"error\":" + quote(why) + "}"; };
    if (c == "help") return "{\"cmd\":\"help\",\"ok\":true,\"text\":" + quote(kHelp) + "}";
    if (c == "new") {
      const size_t before = ctx->documents().size();
      ctx->executeCommand(CommandsModule::instance()->getCommandByName(CommandId::NewModel3D));
      if (ctx->documents().size() == before) return fail("no model was made");
      activate(ctx, static_cast<Document*>(ctx->documents().lastAdded()));
      return "{\"cmd\":\"new\",\"ok\":true}";
    }

    Document* doc = ctx->activeDocument();
    if (doc && doc->textureOwner()) doc = doc->textureOwner();
    if (!doc || doc->sprite()->model3d().empty()) return fail("no 3D model is open (open a .ase3d file or use new)");
    activate(ctx, doc);
    Session* s = nullptr;
    model3d::Editor& ed = sessionEditor(ctx, doc, s);
    Model3dView* view = Model3dView::find(doc);
    s->notes.clear();
    const int serial = ed.messageSerial();

    // the result of a command that changes something: what the editor says
    auto done = [&](bool ok, const std::string& extra = "") {
      if (view) view->viewsChanged();
      std::string o = "{\"cmd\":" + quote(c) + ",\"ok\":" + (ok ? "true" : "false");
      if (ed.messageSerial() != serial && !ed.message().empty()) o += ",\"message\":" + quote(ed.message());
      if (!s->notes.empty()) {
        o += ",\"notes\":[";
        for (size_t i = 0; i < s->notes.size(); ++i) o += (i ? "," : "") + quote(s->notes[i]);
        o += "]";
      }
      return o + extra + "}";
    };
    auto argNum = [&](size_t i, double& v) {
      if (i >= w.size()) return false;
      char* end = nullptr;
      v = std::strtod(w[i].c_str(), &end);
      return end && *end == 0;
    };

    if (c == "info") return info(doc, ed, view != nullptr);
    if (c == "actions") return actions(ed, w.size() > 1 ? w[1] : "");
    if (c == "run") {
      if (w.size() < 2) return fail("run needs an action id (see actions)");
      std::string bad;
      for (size_t i = 1; i < w.size(); ++i)
        if (!ed.runAction(w[i])) bad += (bad.empty() ? "" : " ") + w[i];
      if (!bad.empty()) return done(false, ",\"unknown\":" + quote(bad));
      return done(true);
    }
    if (c == "number") {
      double v = 0;
      if (w.size() < 3 || !argNum(2, v)) return fail("number needs an id and a value");
      ed.numberAction(w[1], v);
      return done(true);
    }
    if (c == "key") {
      if (w.size() < 2) return fail("key needs keys");
      for (size_t i = 1; i < w.size(); ++i) {
        model3d::KeyEvent e;
        if (!parseKey(w[i], e)) return fail("unknown key: " + w[i]);
        ed.keyDown(e);
      }
      return done(true);
    }
    if (c == "select") {
      if (w.size() < 2) return fail("select needs names, all or none");
      std::set<int> objs;
      int active = 0;
      if (w[1] == "all") {
        for (int id : ed.objectIds())
          if (!ed.objectFlag(id, model3d::kHidden)) objs.insert(id);
      }
      else if (w[1] != "none") {
        for (size_t i = 1; i < w.size(); ++i) {
          int found = 0;
          for (int id : ed.objectIds())
            if (ed.objectName(id) == w[i]) found = id;
          if (!found) return fail("no object named " + w[i]);
          objs.insert(found);
          if (!active) active = found;
        }
      }
      if (!active && !objs.empty()) active = *objs.begin();
      ed.selectObjects(objs, active);
      return done(true);
    }
    if (c == "side") {
      ed.sideOpen = true;
      if (w.size() > 1) ed.sideTab = w[1];
      return side(ed);
    }
    if (c == "set") {
      double index = 0, v = 0;
      if (w.size() < 4 || !argNum(2, index) || !argNum(3, v)) return fail("set needs an id, an index and a value");
      ed.sideSet(w[1], int(index), v);
      return done(true);
    }
    if (c == "settext") {
      if (w.size() < 3) return fail("settext needs an id and a text");
      ed.sideSetText(w[1], w[2]);
      return done(true);
    }
    if (c == "move" || c == "click" || c == "drag") {
      double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
      const bool drag = c == "drag";
      if (!argNum(1, x0) || !argNum(2, y0) || (drag && (!argNum(3, x1) || !argNum(4, y1))))
        return fail(c + " needs view coordinates (pixels)");
      model3d::MouseEvent e;
      if (!parseMouse(w, drag ? 5 : 3, e)) return fail("unknown mouse option");
      e.x = x0;
      e.y = y0;
      if (c == "move") {
        e.button = model3d::Button::None;
        ed.mouseMove(e);
        return done(true);
      }
      ed.mouseMove(e);
      ed.mouseDown(e);
      if (drag) {
        for (int i = 1; i <= 8; ++i) {
          e.x = x0 + (x1 - x0) * i / 8;
          e.y = y0 + (y1 - y0) * i / 8;
          ed.mouseMove(e);
        }
      }
      ed.mouseUp(e);
      return done(true);
    }
    if (c == "view") {
      double vw = 0, vh = 0;
      if (!argNum(1, vw) || !argNum(2, vh) || vw < 16 || vh < 16) return fail("view needs a width and a height");
      if (App::instance()->isGui()) return fail("the 3D view of the program has its own size");
      ed.resize(int(vw), int(vh));
      return done(true);
    }
    if (c == "frame") {
      double f = 0;
      if (!argNum(1, f)) return fail("frame needs a number");
      if (view) ed.goFrame(int(f));
      else {
        ed.setFrame(int(f));
        loadTextures(doc, ed, std::max(0, int(f) - 1));
      }
      return done(true);
    }
    if (c == "screenshot" || c == "render") {
      if (w.size() < 2) return fail(c + " needs a .png file");
      std::vector<uint32_t> px;
      int pw = 0, ph = 0;
      if (c == "screenshot") {
        ed.paint(px);
        pw = ed.width();
        ph = ed.height();
      }
      else {
        std::vector<uint32_t> tex;
        renderPixels(doc->sprite(), std::max(0, ed.frame() - 1), tex);
        const model3d::Texture t{tex.data(), doc->sprite()->width(), doc->sprite()->height()};
        px = ed.renderFrame(ed.frame(), true, &t, pw, ph);
      }
      if (px.empty() || pw <= 0 || ph <= 0) return fail("nothing was drawn");
      const std::vector<unsigned char> png = model3d::encodePNG(px, pw, ph);
      std::ofstream f(w[1], std::ios::binary);
      f.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
      if (!f) return fail("cannot write " + w[1]);
      return done(true, ",\"file\":" + quote(w[1]) + ",\"size\":[" + std::to_string(pw) + "," + std::to_string(ph) + "]");
    }
    if (c == "sound" || c == "exportaudio") {
      if (w.size() < 2) return fail(c + " needs a file");
      if (!view) return fail("the model has no 3D view");
      if (c == "sound") {
        const size_t before = ed.model().audio.sounds.size();
        view->importSound(w[1]);
        if (ed.model().audio.sounds.size() == before) return fail("the sound could not be read: WAV, OGG, MP3, FLAC or MIDI");
        const model3d::SoundInfo& s = ed.model().audio.sounds.back();
        return done(true, ",\"sound\":" + quote(s.name) + ",\"seconds\":" + num(s.seconds));
      }
      const std::string out = view->exportAudio(w[1]);
      if (out.empty()) return fail("cannot write " + w[1]);
      return done(true, ",\"file\":" + quote(out));
    }
    if (c == "import" || c == "export" || c == "save" || c == "undo" || c == "redo") {
      Params p;
      const char* id = CommandId::Undo;
      if (c == "import" || c == "export") {
        if (w.size() < 2) return fail(c + " needs a file");
        id = c == "import" ? CommandId::ImportModel3D : CommandId::ExportModel3D;
        p.set("filename", w[1].c_str());
        if (c == "import") p.set("into", "1");
        for (size_t i = 2; i < w.size(); ++i) {
          const size_t eq = w[i].find('=');
          if (eq == std::string::npos) return fail("unknown option: " + w[i]);
          const std::string k = w[i].substr(0, eq) == "anim" ? "animation" : w[i].substr(0, eq);
          p.set(k.c_str(), w[i].substr(eq + 1).c_str());
        }
      }
      else if (c == "save") {
        id = CommandId::SaveFileCopyAs;
        const std::string file = w.size() > 1 ? w[1] : doc->filename();
        p.set("filename", file.c_str());
      }
      else if (c == "redo")
        id = CommandId::Redo;
      Command* cmd = CommandsModule::instance()->getCommandByName(id);
      if (!cmd) return fail("unknown command");
      ctx->executeCommand(cmd, p);
      // the editor follows the document (import, undo, redo)
      sessionEditor(ctx, doc, s);
      return done(true);
    }
    return fail("unknown command (help lists them)");
  }

  static std::string info(Document* doc, const model3d::Editor& ed, bool window)
  {
    const model3d::Mesh& m = ed.model();
    std::string o = "{\"cmd\":\"info\",\"ok\":true,\"document\":" + quote(doc->filename());
    const char* anim[] = {"none", "pose", "bones", "weight"};
    const char* sel[] = {"vertex", "edge", "face"};
    o += ",\"mode\":" + quote(ed.objectMode() ? "object" : "edit");
    o += ",\"animMode\":" + quote(anim[int(ed.animMode())]);
    o += ",\"selectMode\":" + quote(sel[int(ed.selectMode())]);
    o += ",\"frame\":" + std::to_string(ed.frame()) + ",\"frames\":" + std::to_string(ed.frameCount());
    o += ",\"fps\":" + std::to_string(ed.fps);
    o += ",\"texture\":[" + std::to_string(doc->sprite()->width()) + "," + std::to_string(doc->sprite()->height()) + "]";
    o += std::string(",\"window\":") + (window ? "true" : "false");
    o += ",\"view\":[" + std::to_string(ed.width()) + "," + std::to_string(ed.height()) + "]";
    o += ",\"objects\":[";
    bool first = true;
    for (int id : ed.objectIds()) {
      std::set<int> vs;
      int faces = 0;
      for (const model3d::Face& f : m.faces)
        if (f.obj == id) {
          ++faces;
          vs.insert(f.v.begin(), f.v.end());
        }
      model3d::Vec3 lo{{0, 0, 0}}, hi{{0, 0, 0}};
      bool any = false;
      for (int v : vs) {
        const model3d::Vec3& p = m.verts[v].p;
        for (int k = 0; k < 3; ++k) {
          lo[k] = any ? std::min(lo[k], p[k]) : p[k];
          hi[k] = any ? std::max(hi[k], p[k]) : p[k];
        }
        any = true;
      }
      o += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(id) + ",\"name\":" + quote(ed.objectName(id)) +
           ",\"faces\":" + std::to_string(faces) + ",\"verts\":" + std::to_string(vs.size()) +
           ",\"min\":" + vec(lo) + ",\"max\":" + vec(hi) +
           ",\"selected\":" + (ed.selectedObjects().count(id) ? "true" : "false") +
           ",\"active\":" + (ed.activeObject() == id ? "true" : "false") +
           ",\"hidden\":" + (ed.objectFlag(id, model3d::kHidden) ? "true" : "false") + "}";
      first = false;
    }
    o += "],\"selection\":{\"verts\":" + std::to_string(ed.selectedVerts().size()) +
         ",\"faces\":" + std::to_string(ed.selectedFaces().size()) + "}";
    o += ",\"materials\":[";
    for (size_t i = 0; i < m.materials.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.materials[i].name) +
           ",\"texture\":" + quote(m.materials[i].texture) + ",\"ownSprite\":" + (m.materials[i].sprite.empty() ? "false" : "true") + "}";
    o += "],\"cameras\":[";
    for (size_t i = 0; i < m.cameras.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.cameras[i].name) +
           ",\"active\":" + (m.activeCam == int(i) + 1 ? "true" : "false") + ",\"target\":" + vec(m.cameras[i].target) +
           ",\"keys\":" + std::to_string(m.cameras[i].keys.size()) + "}";
    o += "],\"lights\":[";
    for (size_t i = 0; i < m.lights.size(); ++i) {
      const model3d::Light& l = m.lights[i];
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(l.name) +
           ",\"type\":" + quote(model3d::lightTypeName(l.type)) + ",\"location\":" + vec(l.pos) +
           ",\"power\":" + num(l.power) + ",\"shadow\":" + (l.shadow ? "true" : "false") +
           ",\"keys\":" + std::to_string(l.keys.size()) + "}";
    }
    o += "],\"world\":{\"strength\":" + num(m.world.strength) + ",\"keys\":" + std::to_string(m.world.keys.size()) + "}";
    o += ",\"audio\":{\"sounds\":[";
    for (size_t i = 0; i < m.audio.sounds.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.audio.sounds[i].name) +
           ",\"seconds\":" + num(m.audio.sounds[i].seconds) + "}";
    o += "],\"tracks\":[";
    for (size_t i = 0; i < m.audio.tracks.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.audio.tracks[i].name) +
           ",\"mute\":" + (m.audio.tracks[i].mute ? "true" : "false") + ",\"solo\":" + (m.audio.tracks[i].solo ? "true" : "false") + "}";
    o += "],\"clips\":[";
    for (size_t i = 0; i < m.audio.clips.size(); ++i) {
      const model3d::AudioClip& k = m.audio.clips[i];
      const model3d::SoundInfo* s = model3d::findSound(m.audio, k.sound);
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"track\":" + std::to_string(k.track + 1) +
           ",\"sound\":" + quote(s ? s->name : k.sound) + ",\"start\":" + std::to_string(k.start) +
           ",\"length\":" + num(k.length) + "}";
    }
    o += "]}";
    o += ",\"bones\":[";
    for (size_t i = 0; i < m.anim.bones.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.anim.bones[i].name) +
           ",\"parent\":" + std::to_string(m.anim.bones[i].parent) + ",\"head\":" + vec(m.anim.bones[i].head) +
           ",\"tail\":" + vec(m.anim.bones[i].tail) + "}";
    o += "],\"actions\":[";
    for (size_t i = 0; i < m.anim.actions.size(); ++i)
      o += std::string(i ? "," : "") + "{\"index\":" + std::to_string(i + 1) + ",\"name\":" + quote(m.anim.actions[i].name) +
           ",\"active\":" + (m.anim.act == int(i) + 1 ? "true" : "false") + "}";
    o += "]";
    if (!ed.message().empty()) o += ",\"message\":" + quote(ed.message());
    return o + "}";
  }

  static std::string menuJson(const model3d::Editor& ed, const std::string& menu, int depth)
  {
    std::string o = "[";
    bool first = true;
    for (const model3d::MenuEntry& e : ed.menuItems(menu)) {
      if (e.id.empty()) continue;
      o += std::string(first ? "" : ",") + "{\"id\":" + quote(e.id) + ",\"text\":" + quote(e.text);
      if (!e.shortcut.empty()) o += ",\"shortcut\":" + quote(e.shortcut);
      if (e.checked) o += ",\"checked\":true";
      if (!e.enabled) o += ",\"enabled\":false";
      if (e.id.rfind("sub:", 0) == 0 && depth < 3) o += ",\"items\":" + menuJson(ed, e.id.substr(4), depth + 1);
      o += "}";
      first = false;
    }
    return o + "]";
  }

  static std::string actions(model3d::Editor& ed, const std::string& menu)
  {
    if (!menu.empty()) return "{\"cmd\":\"actions\",\"ok\":true,\"menu\":" + quote(menu) + ",\"items\":" + menuJson(ed, menu, 0) + "}";
    std::string o = "{\"cmd\":\"actions\",\"ok\":true,\"bar\":[";
    bool first = true;
    auto width = [](const std::string& t) { return int(t.size()) * 6; };
    auto add = [&](const std::vector<model3d::HeaderItem>& items) {
      for (const model3d::HeaderItem& it : items) {
        if (it.id.empty()) continue;
        o += std::string(first ? "" : ",") + "{\"id\":" + quote(it.id);
        if (!it.text.empty()) o += ",\"text\":" + quote(it.text);
        if (!it.tip.empty()) o += ",\"tip\":" + quote(it.tip);
        if (it.on) o += ",\"on\":true";
        if (it.entry) o += ",\"number\":" + num(ed.numberOf(it.id));
        if (it.stepper) o += ",\"stepper\":true";
        if (it.menu) o += ",\"items\":" + menuJson(ed, it.id, 0);
        o += "}";
        first = false;
      }
    };
    add(ed.headerItems(width));
    add(ed.timelineItems());
    return o + "]}";
  }

  static std::string side(const model3d::Editor& ed)
  {
    const char* kinds[] = {"tab", "head", "info", "number", "toggle", "choice", "button", "text", "handle", "cells", "slider", "material"};
    std::string o = "{\"cmd\":\"side\",\"ok\":true,\"tab\":" + quote(ed.sideTab) + ",\"rows\":[";
    bool first = true;
    for (const model3d::SideItem& it : ed.sideItems()) {
      if (it.kind == model3d::SideItem::Handle) continue;
      o += std::string(first ? "" : ",") + "{\"kind\":" + quote(kinds[int(it.kind)]);
      if (!it.id.empty()) o += ",\"id\":" + quote(it.id);
      if (it.index >= 0) o += ",\"index\":" + std::to_string(it.index);
      if (!it.label.empty()) o += ",\"label\":" + quote(it.label);
      if (!it.value.empty()) o += ",\"value\":" + quote(it.value);
      if (it.on) o += ",\"on\":true";
      o += ",\"at\":[" + std::to_string(it.x + it.w / 2) + "," + std::to_string(it.y + it.h / 2) + "]}";
      first = false;
    }
    return o + "]}";
  }

  std::string m_do;
};

Command* CommandFactory::createModel3DRunCommand()
{
  return new Model3dRunCommand;
}

} // namespace app
