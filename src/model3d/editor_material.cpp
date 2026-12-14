// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The Material tab of the sidebar: the model's materials (as Blender's material
// slots and Material Properties) and the faces that use them. A material's textures
// are layers of the sprite; the host lists them and makes new ones.

#include "model3d/editor.h"

#include "model3d/anim.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace model3d {

namespace {

// a stepped key at frame f (replaced when there is one)
void setStep(std::vector<StepKey>& keys, int f, int v)
{
  auto it = std::lower_bound(keys.begin(), keys.end(), f, [](const StepKey& k, int x) { return k.f < x; });
  if (it != keys.end() && it->f == f) it->v = v;
  else keys.insert(it, StepKey{f, double(v)});
}

std::string num2(double x)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f", x);
  return buf;
}

const char* const kAlphaNames[] = {"Opaque", "Alpha Clip", "Alpha Blend"};
const char* const kWrapNames[] = {"Repeat", "Clamp", "Mirror"};

} // anonymous namespace

int Editor::activeMaterial() const
{
  // 0 = no material active (the default gray context), even when materials exist:
  // following the selection sets it when the selection has no material
  const int n = int(model().materials.size());
  return std::max(0, std::min(n, m_activeMat));
}

int Editor::materialArtFrameNow(int mat) const
{
  const int f = materialArtFrame(model(), mat, m_frame, &m_ov);
  // its own sprite: its frames loop along the timeline, a key picks one
  const int n = materialOwnFrames(mat);
  if (n > 0) return f > 0 ? std::min(f, n) : (std::max(0, m_frame - 1) % n) + 1;
  return f > 0 ? f : m_frame;
}

int Editor::materialOwnFrames(int mat) const
{
  const std::vector<Material>& mats = model().materials;
  if (mat < 1 || mat > int(mats.size()) || mats[size_t(mat - 1)].sprite.empty() || !materialSpriteFrames) return 0;
  return std::max(1, materialSpriteFrames(mat));
}

// A frame picked in the material's own 2D timeline is stored in the 3D one as an
// art key at the current animation frame (the two timelines keep their own frames).
void Editor::keyArtFrameFromSprite(int mat, int spriteFrame)
{
  if (!autoArtKey || dragging() || mat < 1 || mat > int(model().materials.size())) return;
  Material& mt = editModelRef().materials[size_t(mat - 1)];
  const int own = materialOwnFrames(mat);
  const int v = std::max(1, std::min(own > 0 ? own : std::max(1, spriteFrames), spriteFrame));
  auto it = std::find_if(mt.artKeys.begin(), mt.artKeys.end(), [this](const StepKey& k) { return k.f == m_frame; });
  if (it != mt.artKeys.end()) {
    if (int(std::lround(it->v)) == v) return;
    it->v = double(v);
  }
  else
    mt.artKeys.push_back({m_frame, double(v)});
  std::sort(mt.artKeys.begin(), mt.artKeys.end(), [](const StepKey& a, const StepKey& b) { return a.f < b.f; });
  m_ov.art.erase(mat);
  materialsToPosed();
  animChanged("Sprite Frame Key");
}

bool Editor::materialThumbnail(int mat, int w, int h, std::vector<uint32_t>& out) const
{
  const std::vector<Material>& mats = model().materials;
  if (mat < 1 || mat > int(mats.size()) || w <= 0 || h <= 0) return false;
  const Material& mt = mats[size_t(mat - 1)];
  out.assign(size_t(w) * h, 0);
  const MaterialTexture* mtex = size_t(mat - 1) < m_matTex.size() ? &m_matTex[size_t(mat - 1)] : nullptr;
  if (mtex && (mtex->w <= 0 || mtex->h <= 0 || mtex->px.size() != size_t(mtex->w) * mtex->h)) mtex = nullptr;
  const std::vector<uint32_t>* tex = mtex ? &mtex->px : nullptr;
  const int stride = mtex ? mtex->w : 0;
  const int tw = mtex ? (mt.sprite.empty() && mt.texW > 0 ? std::min(mt.texW, mtex->w) : mtex->w) : 0;
  const int th = mtex ? (mt.sprite.empty() && mt.texH > 0 ? std::min(mt.texH, mtex->h) : mtex->h) : 0;
  auto ch = [](uint32_t c, int sh) { return int((c >> sh) & 255); };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      // the texture (nearest texel, the whole texture in the box) times the base color, over a checkerboard
      double r = mt.color[0] * 255, g = mt.color[1] * 255, b = mt.color[2] * 255, a = mt.color[3];
      if (tex && tw > 0 && th > 0) {
        const uint32_t t = (*tex)[size_t(std::min(th - 1, y * th / h)) * stride + size_t(std::min(tw - 1, x * tw / w))];
        r *= ch(t, 0) / 255.0;
        g *= ch(t, 8) / 255.0;
        b *= ch(t, 16) / 255.0;
        a *= ch(t, 24) / 255.0;
      }
      const int bg = ((x / 4 + y / 4) & 1) ? 120 : 80;
      auto mix = [&](double c) { return uint32_t(std::lround(c * a + bg * (1 - a))) & 255; };
      out[size_t(y) * w + x] = mix(r) | (mix(g) << 8) | (mix(b) << 16) | 0xff000000u;
    }
  return true;
}

void Editor::setActiveMaterial(int mat)
{
  const int n = int(model().materials.size());
  m_activeMat = n ? std::max(1, std::min(n, mat)) : 0;
  if (m_activeMat && onMaterialPicked) onMaterialPicked(m_activeMat);
}

int Editor::selectionMaterial() const
{
  const Mesh& m = model();
  std::map<int, int> count;
  if (m_objMode) {
    std::set<int> objs = m_selObj;
    if (m_activeObj && m_selObj.count(m_activeObj)) objs = {m_activeObj};
    for (const Face& f : m.faces)
      if (f.mat > 0 && objs.count(f.obj)) ++count[f.mat];
  }
  else
    for (int fi : m_selF)
      if (fi >= 0 && fi < int(m.faces.size()) && m.faces[size_t(fi)].mat > 0) ++count[m.faces[size_t(fi)].mat];
  int best = 0, most = 0;
  for (const auto& kv : count)
    if (kv.second > most) {
      best = kv.first;
      most = kv.second;
    }
  return best <= int(m.materials.size()) ? best : 0;
}

bool Editor::followSelectionMaterial()
{
  const int want = selectionMaterial();
  // the selection itself: another object (or faces) with the same material counts too
  std::size_t sig = std::size_t(m_objMode) * 1000003u + std::size_t(m_activeObj + 1);
  for (int o : m_selObj) sig = sig * 31u + std::size_t(o + 7);
  if (!m_objMode)
    for (int fi : m_selF) sig = sig * 131u + std::size_t(fi + 3);
  if (want == m_selMat && sig == m_selSig) return false;
  m_selMat = want;
  m_selSig = sig;
  if (want == activeMaterial()) return false;
  // A selection without a material -> go back to the default (gray) context.
  // (setActiveMaterial clamps to 1 when materials exist, so set it directly.
  //  An empty selection keeps a manually picked material.)
  const bool hasSel = m_objMode ? !m_selObj.empty() : !m_selF.empty();
  if (want <= 0 && hasSel) {
    if (activeMaterial() == 0) return false;
    m_activeMat = 0;
    m_dirty = true;
    return true;
  }
  setActiveMaterial(want);
  m_dirty = true;
  return true;
}

// the faces a material button works on: Edit Mode, the selected faces; Object Mode,
// every face of the selected objects
std::set<int> Editor::materialTargetFaces() const
{
  std::set<int> out;
  if (!m_objMode) return targetFaces();
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
    if (m_mesh.faces[size_t(fi)].obj && m_selObj.count(m_mesh.faces[size_t(fi)].obj)) out.insert(fi);
  return out;
}

void Editor::materialSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 int index = -1, bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id;
    it.label = label;
    it.value = value;
    it.index = index;
    it.on = on;
    rows.push_back(it);
  };
  auto slider = [&](const std::string& id, const std::string& label, double v, double lo, double hi, int index = -1) {
    add(SideItem::Slider, id, label, num2(v), index);
    rows.back().lo = lo;
    rows.back().hi = hi;
    rows.back().val = v;
  };
  const std::vector<Material>& mats = model().materials;
  // the materials the selection uses (marked in the list)
  std::set<int> used;
  for (int fi : materialTargetFaces()) used.insert(m_mesh.faces[size_t(fi)].mat);

  add(SideItem::Head, "", "Materials");
  if (mats.empty()) add(SideItem::Info, "", "No materials: the default material (gray, not painted)");
  const int act = activeMaterial();
  // what uses each material: its faces and their objects
  std::map<int, int> faces;
  std::map<int, std::set<int>> objs;
  for (const Face& f : model().faces)
    if (f.mat >= 1) {
      ++faces[f.mat];
      if (f.obj) objs[f.mat].insert(f.obj);
    }
  for (int i = 1; i <= int(mats.size()); ++i) {
    const Material& mi = mats[size_t(i - 1)];
    std::string use;
    if (!faces[i])
      use = "not used";
    else {
      use = std::to_string(faces[i]) + " faces";
      std::string names;
      int n = 0;
      for (int o : objs[i]) {
        if (++n > 3) {
          names += ", ...";
          break;
        }
        names += (names.empty() ? "" : ", ") + objName(o);
      }
      if (!names.empty()) use += ": " + names;
    }
    std::string sub = !mi.sprite.empty() ? std::string("own texture sprite") : std::string("no texture");
    if (!mi.artKeys.empty()) {
      int lo = 1 << 30, hi = 0;
      for (const StepKey& k : mi.artKeys) {
        lo = std::min(lo, int(std::lround(k.v)));
        hi = std::max(hi, int(std::lround(k.v)));
      }
      sub += "\nart " + (lo == hi ? std::to_string(lo) : std::to_string(lo) + "-" + std::to_string(hi)) + " (" +
             std::to_string(mi.artKeys.size()) + " keys)";
    }
    add(SideItem::MatRow, "mat.pick:" + std::to_string(i), mi.name, use, i, i == act);
    rows.back().sub = sub;
    rows.back().current = used.count(i) ? 1 : 0;
    rows.back().tip = mi.name + "\n" + use + "\nTexture: " + sub +
                      "\nClick: makes it the active material (UV Editing shows its texture)."
                      "\nThe dot: the selection uses it.";
  }
  add(SideItem::Button, "mat.new", "New Material");
  if (act) {
    add(SideItem::Button, "mat.dup", "Duplicate Material");
    add(SideItem::Button, "mat.del", "Delete Material");
  }
  if (!mats.empty()) add(SideItem::Button, "mat.unused", "Remove Unused Materials");
  if (act) {
    add(SideItem::Head, "", m_objMode ? "Selected Objects" : "Selected Faces");
    add(SideItem::Button, "mat.assign", m_objMode ? "Assign to Objects" : "Assign");
    if (!m_objMode) {
      add(SideItem::Button, "mat.select", "Select");
      add(SideItem::Button, "mat.deselect", "Deselect");
    }
  }
  if (!used.empty() && !(used.size() == 1 && *used.begin() == 0) && act)
    add(SideItem::Button, "mat.clear", "Remove Material from Selection");
  if (!act) return;

  const Material& mt = mats[size_t(act - 1)];
  add(SideItem::Head, "", "Surface");
  add(SideItem::Text, "mat.name", "Name", mt.name);
  add(SideItem::Info, "", "Base Color");
  const char* rgba[] = {"R", "G", "B", "A"};
  for (int k = 0; k < 4; ++k) slider("mat.color", rgba[k], mt.color[size_t(k)], 0, 1, k);
  add(SideItem::Button, "mat.fg", "Base Color from Foreground");
  if (!mt.sprite.empty()) {
    // its own texture sprite: its own size and frames, edited in a tab of its own
    const MaterialTexture* t = size_t(act - 1) < m_matTex.size() ? &m_matTex[size_t(act - 1)] : nullptr;
    const int n = materialOwnFrames(act);
    add(SideItem::Info, "", "Texture Sprite",
        (t && t->w > 0 ? std::to_string(t->w) + " x " + std::to_string(t->h) + " px, " : std::string()) +
          std::to_string(n) + (n == 1 ? " frame" : " frames"));
    add(SideItem::Button, "mat.editSprite", "Edit Texture Sprite");
  }
  else {
    // made before every material had one
    add(SideItem::Info, "", "Texture Sprite", "none");
    add(SideItem::Button, "mat.newSprite", "New Texture Sprite");
  }
  slider("mat.metallic", "Metallic", mt.metallic, 0, 1);
  slider("mat.roughness", "Roughness", mt.roughness, 0, 1);
  add(SideItem::Choice, "mat.normal", "Normal Map", mt.normalTex.empty() ? "(none)" : mt.normalTex);
  if (!mt.normalTex.empty()) slider("mat.normalScale", "Normal Strength", mt.normalScale, 0, 2);

  add(SideItem::Head, "", "Art Timeline");
  add(SideItem::Toggle, "mat.autoArtKey", "Key Sprite Frames", "", -1, autoArtKey);
  {
    const int artNow = materialArtFrameNow(act);
    add(SideItem::Number, "mat.art", "Art Frame",
        std::to_string(artNow) + (mt.artKeys.empty() ? " (timeline)" : ""));
    add(SideItem::Info, "", "Art Keys", mt.artKeys.empty() ? std::string("none: follows the timeline")
                                                            : std::to_string(mt.artKeys.size()));
    add(SideItem::Button, "mat.artKey", "Key Art Frame (I)");
    if (!mt.artKeys.empty()) {
      add(SideItem::Button, "mat.artUnkey", "Delete Art Key (Alt+I)");
      add(SideItem::Button, "mat.artClear", "Follow the Timeline");
    }
    // the eyes of its sprite's layers, keyed along the animation
    size_t layerKeys = 0;
    for (const auto& kv : mt.layerKeys) layerKeys += kv.second.size();
    add(SideItem::Info, "", "Layer Keys", layerKeys ? std::to_string(layerKeys) + " (" +
                                                        std::to_string(mt.layerKeys.size()) + " layers)"
                                                    : std::string("none: the eyes in its sprite"));
    if (layerKeys) add(SideItem::Button, "mat.layerClear", "Clear Layer Keys");
  }

  add(SideItem::Head, "", "Emission");
  for (int k = 0; k < 3; ++k) slider("mat.emission", rgba[k], mt.emission[size_t(k)], 0, 1, k);
  add(SideItem::Number, "mat.emStrength", "Strength", num2(mt.emissionStrength));
  add(SideItem::Choice, "mat.emTex", "Emission Map", mt.emissionTex.empty() ? "(none)" : mt.emissionTex);

  add(SideItem::Head, "", "Settings");
  add(SideItem::Choice, "mat.alpha", "Blend Mode", kAlphaNames[std::max(0, std::min(2, mt.alphaMode))]);
  if (mt.alphaMode == kAlphaClip) slider("mat.cutoff", "Alpha Clip Threshold", mt.alphaCutoff, 0, 1);
  add(SideItem::Toggle, "mat.cull", "Backface Culling", "", -1, mt.backfaceCulling);
  add(SideItem::Toggle, "mat.unlit", "Unlit (no shading)", "", -1, mt.unlit);
  add(SideItem::Choice, "mat.filter", "Texture Filter", mt.linear ? "Linear" : "Nearest (pixel art)");
  add(SideItem::Choice, "mat.wrap", "Extension", kWrapNames[std::max(0, std::min(2, mt.wrap))]);
}

double Editor::materialSideValue(const std::string& id, int i) const
{
  const int act = activeMaterial();
  if (!act) return 0;
  const Material& mt = model().materials[size_t(act - 1)];
  if (id == "color") return mt.color[size_t(std::max(0, std::min(3, i)))];
  if (id == "emission") return mt.emission[size_t(std::max(0, std::min(2, i)))];
  if (id == "metallic") return mt.metallic;
  if (id == "roughness") return mt.roughness;
  if (id == "normalScale") return mt.normalScale;
  if (id == "emStrength") return mt.emissionStrength;
  if (id == "cutoff") return mt.alphaCutoff;
  if (id == "texW") return mt.texW;
  if (id == "texH") return mt.texH;
  if (id == "art") return materialArtFrameNow(act);
  return 0;
}

void Editor::materialSideSet(const std::string& id, int i, double x)
{
  const int act = activeMaterial();
  if (!act || !(x == x)) return;
  Material& mt = editModelRef().materials[size_t(act - 1)];
  auto unit = [](double v) { return std::max(0.0, std::min(1.0, v)); };
  std::string label = "Material";
  if (id == "color") {
    mt.color[size_t(std::max(0, std::min(3, i)))] = unit(x);
    label = "Material Base Color";
  }
  else if (id == "emission") {
    mt.emission[size_t(std::max(0, std::min(2, i)))] = unit(x);
    label = "Material Emission";
  }
  else if (id == "metallic") mt.metallic = unit(x);
  else if (id == "roughness") mt.roughness = unit(x);
  else if (id == "normalScale") mt.normalScale = std::max(0.0, std::min(2.0, x));
  else if (id == "emStrength") mt.emissionStrength = std::max(0.0, std::min(1000.0, x));
  else if (id == "cutoff") mt.alphaCutoff = unit(x);
  else if (id == "art") {
    // a key of the material's own art timeline at this frame
    const int own = materialOwnFrames(act);
    const int v = std::max(1, std::min(own > 0 ? own : std::max(1, spriteFrames), int(std::lround(x))));
    setStep(mt.artKeys, m_frame, v);
    m_ov.art.erase(act);
    label = "Art Frame Key";
  }
  else if (id == "texW" || id == "texH") {
    const int v = std::max(0, std::min(m_tw > 0 ? (id == "texW" ? m_tw : m_th) : 65535, int(std::lround(x))));
    (id == "texW" ? mt.texW : mt.texH) = v;
    label = "Material Texture Size";
  }
  else
    return;
  m_dirty = true;
  materialsToPosed();
  if (m_sideEditing) m_sideLabel = label;
  else changed(label);
}

std::vector<MenuEntry> Editor::materialMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  const int act = activeMaterial();
  if (!act) return list;
  const Material& mt = model().materials[size_t(act - 1)];
  auto add = [&](const std::string& id, const std::string& text, bool checked) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  if (menu == "texture" || menu == "normal" || menu == "emTex") {
    const std::string& cur = menu == "texture" ? mt.texture : menu == "normal" ? mt.normalTex : mt.emissionTex;
    const std::string pre = "side:mat.set" + menu + ":";
    add(pre, "(none)", cur.empty());
    for (const std::string& l : layerNames ? layerNames() : std::vector<std::string>()) add(pre + l, l, l == cur);
  }
  else if (menu == "alpha") {
    for (int k = 0; k < 3; ++k) add("side:mat.setalpha:" + std::to_string(k), kAlphaNames[k], mt.alphaMode == k);
  }
  else if (menu == "filter") {
    add("side:mat.setfilter:0", "Nearest (pixel art)", !mt.linear);
    add("side:mat.setfilter:1", "Linear", mt.linear);
  }
  else if (menu == "wrap") {
    for (int k = 0; k < 3; ++k) add("side:mat.setwrap:" + std::to_string(k), kWrapNames[k], mt.wrap == k);
  }
  return list;
}

// Pose Mode draws a posed copy of the model: it gets the materials and the faces' ones too
void Editor::materialsToPosed()
{
  if (!m_posed) return;
  m_mesh.materials = m_rest.materials;
  for (size_t i = 0; i < m_mesh.faces.size() && i < m_rest.faces.size(); ++i) m_mesh.faces[i].mat = m_rest.faces[i].mat;
  m_dirty = true;
}

bool Editor::materialAction(const std::string& id)
{
  const bool done = materialActionImpl(id);
  materialsToPosed();
  return done;
}

bool Editor::materialActionImpl(const std::string& id)
{
  Mesh& m = editModelRef();
  const int act = activeMaterial();
  if (id == "autoArtKey") {
    autoArtKey = !autoArtKey;
    say(autoArtKey ? "Changing a sprite's frame keys the 3D timeline"
                   : "Sprite frames no longer key the 3D timeline");
    return true;
  }
  if (id.rfind("pick:", 0) == 0) {
    const int i = std::atoi(id.c_str() + 5);
    if (i < 1 || i > int(m.materials.size())) return false;
    setActiveMaterial(i);
    say("Active material: " + m.materials[size_t(i - 1)].name);
    m_dirty = true;
    return true;
  }
  if (id == "new" || id == "dup") {
    int customW = 0, customH = 0;
    if (id == "new" && onMaterialSize && !onMaterialSize(customW, customH)) {
      say("New material cancelled");
      return true;
    }
    Material mt = id == "dup" && act ? m.materials[size_t(act - 1)] : Material();
    mt.name = uniqueMaterialName(m, id == "dup" && act ? mt.name : "Material");
    // a new material shows the transparency of its texture (erased pixels are holes)
    if (id == "new" || !act) mt.alphaMode = kAlphaBlend;
    // every material has its own texture sprite: a new one, or a copy of the one duplicated
    if (newSpriteKey) {
      const std::string from = mt.sprite;
      mt.sprite = newSpriteKey(mt.name);
      if (!mt.sprite.empty()) {
        m_newSprites[mt.sprite] = id == "dup" ? from : std::string();
        mt.texture.clear();
        mt.texW = customW;
        mt.texH = customH;
      }
    }
    if (id == "new") {
      mt.texW = customW;
      mt.texH = customH;
    }
    m.materials.push_back(mt);
    m_activeMat = int(m.materials.size());
    // a new material goes to the selection at once, as in Blender's New button
    int n = 0;
    if (id == "new")
      for (int fi : materialTargetFaces())
        if (m.faces[size_t(fi)].mat == 0) {
          m.faces[size_t(fi)].mat = m_activeMat;
          ++n;
        }
    say("New material: " + mt.name + (n ? " (" + std::to_string(n) + " face(s) without a material)" : ""));
    changed(id == "dup" ? "Duplicate Material" : "New Material");
    if (onMaterialPicked) onMaterialPicked(m_activeMat);
    return true;
  }
  if (!act) return false;
  Material& mt = m.materials[size_t(act - 1)];
  if (id == "del") {
    const std::string name = mt.name;
    removeMaterial(m, act);
    m_activeMat = std::min(act, int(m.materials.size()));
    say("Deleted the material " + name);
    changed("Delete Material");
    return true;
  }
  if (id == "unused") {
    std::set<int> used;
    for (const Face& f : m.faces) used.insert(f.mat);
    int removed = 0;
    for (int i = int(m.materials.size()); i >= 1; --i)
      if (!used.count(i)) {
        removeMaterial(m, i);
        ++removed;
      }
    m_activeMat = std::min(std::max(1, m_activeMat), int(m.materials.size()));
    say(removed ? "Removed " + std::to_string(removed) + " unused material(s)" : std::string("Every material is used"));
    if (removed) changed("Remove Unused Materials");
    return true;
  }
  if (id == "assign" || id == "clear") {
    const std::set<int> faces = materialTargetFaces();
    if (faces.empty()) {
      say(m_objMode ? "Select objects first" : "Select faces first");
      return true;
    }
    for (int fi : faces) m.faces[size_t(fi)].mat = id == "assign" ? act : 0;
    say(id == "assign" ? "Assigned " + mt.name + " to " + std::to_string(faces.size()) + " face(s)"
                       : "Removed the material of " + std::to_string(faces.size()) + " face(s)");
    if (id == "assign" && onMaterialPicked) onMaterialPicked(act);
    changed(id == "assign" ? "Assign Material" : "Remove Material");
    return true;
  }
  if (id == "select" || id == "deselect") {
    if (m_objMode) return false;
    std::set<int> sel = targetFaces();
    int n = 0;
    for (int fi = 0; fi < int(m.faces.size()); ++fi) {
      if (m.faces[size_t(fi)].mat != act || !isEditable(fi)) continue;
      ++n;
      if (id == "select") sel.insert(fi);
      else sel.erase(fi);
    }
    if (m_mode != SelectMode::Face) m_mode = SelectMode::Face;
    selectFaces(sel);
    say((id == "select" ? "Selected " : "Deselected ") + std::to_string(n) + " face(s) of " + mt.name);
    m_dirty = true;
    return true;
  }
  if (id == "fg") {
    if (!fgColor) return false;
    const uint32_t c = fgColor();
    for (int k = 0; k < 4; ++k) mt.color[size_t(k)] = ((c >> (8 * k)) & 255) / 255.0;
    changed("Material Base Color");
    return true;
  }
  if (id == "newTex") {
    if (!onNewTexture || !onNewTexture(act)) say("A new texture layer needs the program");
    return true;
  }
  if (id == "newSprite" || id == "editSprite" || id == "dropSprite") {
    const std::string what = id == "newSprite" ? "new" : id == "editSprite" ? "edit" : "drop";
    if (!onMaterialSprite || !onMaterialSprite(act, what)) say("A texture sprite needs the program");
    return true;
  }
  if (id == "artKey") {
    setStep(mt.artKeys, m_frame, materialArtFrameNow(act));
    m_ov.art.erase(act);
    say("Art frame " + std::to_string(materialArtFrameNow(act)) + " keyed at frame " + std::to_string(m_frame) +
        ": " + mt.name);
    changed("Art Frame Key");
    return true;
  }
  if (id == "layerClear") {
    if (mt.layerKeys.empty()) return true;
    mt.layerKeys.clear();
    say("Layer keys cleared: the eyes in the sprite of " + mt.name + " decide again");
    changed("Clear Layer Keys");
    return true;
  }
  if (id == "artUnkey" || id == "artClear") {
    const size_t before = mt.artKeys.size();
    if (id == "artClear") mt.artKeys.clear();
    else
      mt.artKeys.erase(std::remove_if(mt.artKeys.begin(), mt.artKeys.end(), [&](const StepKey& k) { return k.f == m_frame; }),
                       mt.artKeys.end());
    m_ov.art.erase(act);
    if (mt.artKeys.size() == before) {
      say("No art key at frame " + std::to_string(m_frame));
      return true;
    }
    say(id == "artClear" ? "Follows the timeline again: " + mt.name : "Art key deleted at frame " + std::to_string(m_frame));
    changed(id == "artClear" ? "Follow the Timeline" : "Delete Art Key");
    return true;
  }
  if (id == "cull" || id == "unlit") {
    bool& b = id == "cull" ? mt.backfaceCulling : mt.unlit;
    b = !b;
    changed(id == "cull" ? "Backface Culling" : "Unlit");
    return true;
  }
  const struct {
    const char* pre;
    int which;
  } sets[] = {{"settexture:", 0}, {"setnormal:", 1}, {"setemTex:", 2}};
  for (const auto& s : sets)
    if (id.rfind(s.pre, 0) == 0) {
      const std::string layer = id.substr(std::string(s.pre).size());
      (s.which == 0 ? mt.texture : s.which == 1 ? mt.normalTex : mt.emissionTex) = layer;
      changed(s.which == 0 ? "Material Texture" : s.which == 1 ? "Material Normal Map" : "Material Emission Map");
      if (s.which == 0 && onMaterialPicked) onMaterialPicked(act);
      return true;
    }
  if (id.rfind("setalpha:", 0) == 0) {
    mt.alphaMode = std::max(0, std::min(2, std::atoi(id.c_str() + 9)));
    changed("Material Blend Mode");
    return true;
  }
  if (id.rfind("setfilter:", 0) == 0) {
    mt.linear = id.back() == '1';
    changed("Material Texture Filter");
    return true;
  }
  if (id.rfind("setwrap:", 0) == 0) {
    mt.wrap = std::max(0, std::min(2, std::atoi(id.c_str() + 8)));
    changed("Material Extension");
    return true;
  }
  return false;
}

std::string Editor::materialSideText(const std::string& id) const
{
  const int act = activeMaterial();
  if (id == "name" && act) return model().materials[size_t(act - 1)].name;
  return "";
}

void Editor::materialSideSetText(const std::string& id, const std::string& text)
{
  const int act = activeMaterial();
  if (id != "name" || !act || text.empty()) return;
  std::string s = text;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  Material& mt = editModelRef().materials[size_t(act - 1)];
  if (mt.name == s) return;
  mt.name.clear();
  mt.name = uniqueMaterialName(editModelRef(), s);
  materialsToPosed();
  changed("Rename Material");
}

void Editor::keyMaterialLayers(const std::string& spriteKey,
                               const std::vector<std::pair<std::string, bool>>& flips, int frame)
{
  const int at = frame >= 1 ? frame : m_frame;
  if (spriteKey.empty() || flips.empty()) return;
  Mesh& m = editModelRef();
  int n = 0;
  for (Material& mt : m.materials) {
    if (mt.sprite != spriteKey) continue;
    for (const auto& fl : flips) {
      std::vector<StepKey>& keys = mt.layerKeys[fl.first];
      // the first key: as it was until then
      if (keys.empty() && at > 1) setStep(keys, 1, fl.second ? 0 : 1);
      setStep(keys, at, fl.second ? 1 : 0);
      ++n;
    }
  }
  if (!n) return;
  if (m_posed)
    for (size_t i = 0; i < m.materials.size() && i < m_mesh.materials.size(); ++i)
      m_mesh.materials[i].layerKeys = m.materials[i].layerKeys;
  say(std::string(flips.size() == 1 ? "Layer " + flips[0].first + (flips[0].second ? " shown" : " hidden")
                                    : std::to_string(flips.size()) + " layers changed") +
      " from frame " + std::to_string(at) + " (keyed)");
  changed("Layer Visibility Key");
}

} // namespace model3d
