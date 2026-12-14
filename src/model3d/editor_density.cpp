// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The Pixel Density panel of the Tool tab: how many texture pixels one unit of the model
// gets (saved in the model, used by every new UV), the density the model's UVs have now,
// the pixel art unwrap that lays the faces flat at it, and the texture size it needs.

#include "model3d/editor.h"

#include "model3d/serialize.h"
#include "model3d/texture_ops.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace model3d {

namespace {

struct DensityPreset {
  const char* name;
  double density;
};
const DensityPreset kPresets[] = {
  {"Chunky", 8}, {"Standard", 16}, {"Fine", 32}, {"Detailed", 64}};

std::string num1(double x)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.1f", x);
  std::string s = buf;
  if (s.size() > 2 && s.compare(s.size() - 2, 2, ".0") == 0) s.resize(s.size() - 2);
  return s;
}

std::string sizeText(int w, int h) { return std::to_string(w) + " x " + std::to_string(h); }

} // anonymous namespace

std::vector<int> Editor::densityFaces() const
{
  const std::set<int> sel = materialTargetFaces();
  std::vector<int> out(sel.begin(), sel.end());
  if (out.empty())
    for (int fi = 0; fi < int(model().faces.size()); ++fi) out.push_back(fi);
  return out;
}

std::vector<Editor::DensityGroup> Editor::densityGroups(const std::vector<int>& faces) const
{
  // faces that share a texture share its space; a material without a texture needs none
  const Mesh& m = model();
  std::map<std::string, DensityGroup> by;
  for (int fi : faces) {
    if (fi < 0 || fi >= int(m.faces.size())) continue;
    const Material* mt = faceMaterial(m, m.faces[size_t(fi)]);
    // a material's own sprite, else the default material (gray: its UVs only)
    const bool own = mt && !mt->sprite.empty();
    const std::string key = own ? "S:" + mt->sprite : std::string();
    DensityGroup& g = by[key];
    if (g.faces.empty()) {
      g.mat = own ? m.faces[size_t(fi)].mat : 0;
      if (own) {
        // its own sprite: all of it
        g.sprite = mt->sprite;
        const std::pair<int, int> size = faceTexSize(fi);
        g.w = std::max(1, size.first);
        g.h = std::max(1, size.second);
      }
      else {
        g.w = std::max(1, m_tw);
        g.h = std::max(1, m_th);
      }
    }
    g.faces.push_back(fi);
  }
  std::vector<DensityGroup> out;
  for (auto& kv : by) out.push_back(std::move(kv.second));
  return out;
}

// the texture each group needs at the density (kept while the model and the density stay)
void Editor::densityNeeds(std::vector<DensityGroup>& groups) const
{
  const Mesh& m = model();
  unsigned long long hash = 1469598103934665603ull;
  auto mix = [&](unsigned long long x) { hash = (hash ^ x) * 1099511628211ull; };
  auto mixD = [&](double d) { mix((unsigned long long)std::llround(d * 4096.0)); };
  mixD(density());
  for (const Vertex& v : m.verts)
    for (double c : v.p) mixD(c);
  for (const DensityGroup& g : groups) {
    mix(g.faces.size());
    for (int fi : g.faces) {
      mix((unsigned long long)fi);
      for (int vi : m.faces[size_t(fi)].v) mix((unsigned long long)vi);
    }
  }
  if (hash != m_pdHash) {
    m_pdHash = hash;
    m_pdNeed.clear();
    for (const DensityGroup& g : groups) m_pdNeed.push_back(pixelUnwrapSize(m, g.faces, density()));
  }
  for (size_t i = 0; i < groups.size() && i < m_pdNeed.size(); ++i) {
    groups[i].needW = m_pdNeed[i].first;
    groups[i].needH = m_pdNeed[i].second;
  }
}

void Editor::densitySideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "") {
    SideItem it;
    it.kind = kind;
    it.id = id;
    it.label = label;
    it.value = value;
    rows.push_back(it);
  };
  const double d = density();
  add(SideItem::Head, "", "Pixel Density");
  add(SideItem::Number, "pd.density", "Pixels per Unit", num1(d) + " px");
  std::string preset = "Custom";
  for (const DensityPreset& p : kPresets)
    if (std::fabs(p.density - d) < 1e-6) preset = std::string(p.name) + " (" + num1(p.density) + ")";
  add(SideItem::Choice, "pd.preset", "Preset", preset);
  const std::vector<int> faces = densityFaces();
  const double now = measureDensity(model(), faces);
  add(SideItem::Info, "", "UVs Now", now > 0 ? num1(now) + " px" : std::string("no UVs"));
  if (now > 0 && std::fabs(now - d) >= 0.05) add(SideItem::Button, "pd.useMeasured", "Use the Density of the UVs");
  std::vector<DensityGroup> groups = densityGroups(faces);
  if (!groups.empty() && !m_posed) {
    densityNeeds(groups);
    for (const DensityGroup& g : groups) {
      const std::string label = !g.sprite.empty() ? "Needed: " + model().materials[size_t(g.mat - 1)].name
                                : std::string("Default Material (UVs only)");
      if (g.needW <= 0) add(SideItem::Info, "", label, "too big (over 4096)");
      else add(SideItem::Info, "", label, sizeText(g.needW, g.needH) + (g.needW <= g.w && g.needH <= g.h ? " (fits)" : ""));
    }
  }
  add(SideItem::Button, "pd.unwrap", "Pixel Art Unwrap");
  add(SideItem::Button, "pd.fit", "Fit Texture and Unwrap");
  // the edges of the UV islands: no seam where the texture ends
  add(SideItem::Head, "", "Texture Edges");
  add(SideItem::Number, "pd.bleed", "Fill Bleed", std::to_string(fillBleed) + " px");
  add(SideItem::Number, "pd.dilRadius", "Dilation Radius", std::to_string(dilRadius) + " px");
  add(SideItem::Number, "pd.dilCrop", "Dilation Crop", std::to_string(dilCrop) + " px");
  add(SideItem::Button, "pd.dilateLayer", "Dilate Selected Layer");
  add(SideItem::Button, "pd.dilateTexture", "Dilate Whole Texture");
  uvGroupRows(rows);
}

double Editor::densitySideValue(const std::string& id) const
{
  if (id == "density") return density();
  if (id == "bleed") return fillBleed;
  if (id == "dilRadius") return dilRadius;
  if (id == "dilCrop") return dilCrop;
  return 0;
}

void Editor::densitySideSet(const std::string& id, double x)
{
  if (!(x == x)) return;
  if (id == "bleed" || id == "dilRadius" || id == "dilCrop") {
    const int v = int(std::lround(x));
    if (id == "bleed") fillBleed = std::max(0, std::min(16, v));
    else if (id == "dilRadius") dilRadius = std::max(1, std::min(4096, v));
    else dilCrop = std::max(0, std::min(256, v));
    m_dirty = true;
    return;
  }
  if (id != "density") return;
  setDensity(x);
}

void Editor::setDensity(double x)
{
  if (!(x == x)) return;
  const double v = std::max(0.25, std::min(1024.0, std::round(x * 4) / 4));
  editModelRef().density = v;
  if (m_posed) m_mesh.density = v;
  m_dirty = true;
  if (m_sideEditing) m_sideLabel = "Pixel Density";
  else {
    say("Pixel density: " + num1(v) + " px per unit");
    changed("Pixel Density");
  }
}

std::vector<MenuEntry> Editor::densityMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  if (menu.rfind("sg:", 0) == 0 || menu.rfind("jg:", 0) == 0) return uvGroupMenu(menu);
  if (menu != "preset") return list;
  for (const DensityPreset& p : kPresets) {
    MenuEntry e;
    e.id = "side:pd.setpreset:" + num1(p.density);
    e.text = std::string(p.name) + " (" + num1(p.density) + ")";
    e.checked = std::fabs(p.density - density()) < 1e-6;
    list.push_back(e);
  }
  return list;
}

bool Editor::densityAction(const std::string& id)
{
  if (id.size() > 2 && (id[0] == 's' || id[0] == 'j') && id[1] == 'g') return uvGroupAction(id);
  if (id.rfind("setpreset:", 0) == 0) {
    setDensity(std::atof(id.c_str() + 10));
    return true;
  }
  if (id == "dilateLayer" || id == "dilateTexture") {
    const int mat = activeMaterial();
    if (mat < 1 || model().materials[size_t(mat - 1)].sprite.empty()) {
      say(kNoMaterialPaint);
      return true;
    }
    if (onDilate) onDilate(mat, id == "dilateTexture", dilRadius, dilCrop);
    return true;
  }
  if (id == "useMeasured") {
    const double now = measureDensity(model(), densityFaces());
    if (now <= 0) {
      say("These faces have no UVs to measure");
      return true;
    }
    setDensity(now);
    return true;
  }
  if (id == "unwrap" || id == "fit") {
    if (m_posed) {
      say("Leave Pose Mode to unwrap");
      return true;
    }
    pixelArtUnwrap(id == "fit");
    return true;
  }
  return false;
}

bool Editor::pixelArtUnwrap(bool fit)
{
  if (m_mesh.faces.empty()) return false;
  // stacked and joined faces go with the ones selected
  const std::vector<int> faces = fit ? std::vector<int>() : linkedUVFaces(m_mesh, densityFaces());
  std::vector<int> target = faces;
  if (fit)
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) target.push_back(fi);
  std::vector<DensityGroup> groups = densityGroups(target);
  if (groups.empty()) {
    say("Pixel Art Unwrap: these faces use materials without a texture");
    return false;
  }
  const double d = density();
  int canvasW = std::max(1, m_tw), canvasH = std::max(1, m_th);
  std::map<std::string, std::pair<int, int>> spriteSizes;
  if (fit) {
    // the sprite grows to hold the largest texture needed (it never shrinks)
    for (DensityGroup& g : groups) {
      const std::pair<int, int> need = pixelUnwrapSize(m_mesh, g.faces, d);
      if (need.first <= 0) {
        say("Fit Texture: the model needs a texture over 4096 x 4096 at this density");
        return false;
      }
      if (!g.sprite.empty()) {
        // a material's own sprite grows by itself (never shrinks)
        if (need.first > g.w || need.second > g.h) {
          g.w = std::max(g.w, need.first);
          g.h = std::max(g.h, need.second);
          spriteSizes[g.sprite] = {g.w, g.h};
        }
        continue;
      }
      // the default material (gray): only its UVs, the model's sprite is not a texture
      g.w = std::max(need.first, canvasW);
      g.h = std::max(need.second, canvasH);
    }
  }
  std::vector<std::vector<UV>> oldUV;
  for (const Face& f : m_mesh.faces) oldUV.push_back(f.uv);
  Mesh work = m_mesh;
  for (const DensityGroup& g : groups) {
    // the other faces on the same texture keep their place
    const std::set<int> mine(g.faces.begin(), g.faces.end());
    std::vector<Rect> occupied;
    for (int fi = 0; fi < int(work.faces.size()); ++fi) {
      if (mine.count(fi)) continue;
      const Material* mt = faceMaterial(work, work.faces[size_t(fi)]);
      if (!g.sprite.empty()) {
        if (!mt || mt->sprite != g.sprite) continue;
      }
      else if (mt && !mt->sprite.empty())
        continue;
      const Rect r = uvBounds({&work.faces[size_t(fi)]});
      if (r[2] > r[0] && r[3] > r[1] && r[0] < g.w && r[1] < g.h && r[2] > 0 && r[3] > 0) occupied.push_back(r);
    }
    if (!pixelUnwrap(work, g.faces, d, g.w, g.h, occupied)) {
      const std::pair<int, int> need = pixelUnwrapSize(m_mesh, g.faces, d);
      say("Pixel Art Unwrap: does not fit in " + sizeText(g.w, g.h) +
          (need.first > 0 ? " (needs " + sizeText(need.first, need.second) + "): use Fit Texture and Unwrap"
                          : std::string(": lower the density")));
      return false;
    }
    if (fit && !g.texture.empty() && g.sprite.empty())
      for (int fi : g.faces)
        if (Material* mt = work.faces[size_t(fi)].mat > 0 && work.faces[size_t(fi)].mat <= int(work.materials.size())
                             ? &work.materials[size_t(work.faces[size_t(fi)].mat - 1)]
                             : nullptr) {
          mt->texW = g.w;
          mt->texH = g.h;
        }
  }
  m_mesh = std::move(work);
  m_dirty = true;
  std::string text = serialize(m_mesh);
  m_saved = text;
  const bool grew = canvasW != std::max(1, m_tw) || canvasH != std::max(1, m_th);
  say("Pixel Art Unwrap: " + std::to_string(target.size()) + " faces at " + num1(d) + " px per unit" +
      (grew ? ", texture " + sizeText(canvasW, canvasH) : std::string()) +
      (spriteSizes.empty() ? std::string() : ", " + std::to_string(spriteSizes.size()) + " texture sprite(s) grew"));
  if (onCommit) {
    Commit c;
    c.text = std::move(text);
    c.label = fit ? "Fit Texture and Unwrap" : "Pixel Art Unwrap";
    c.remap = true;
    c.oldUV = std::move(oldUV);
    if (grew) {
      c.canvasW = canvasW;
      c.canvasH = canvasH;
    }
    c.spriteSizes = std::move(spriteSizes);
    onCommit(c);
  }
  return true;
}

std::vector<std::pair<int, int>> Editor::bleedFill(const std::vector<std::pair<int, int>>& pts,
                                                   const std::set<int>& faces) const
{
  if (fillBleed <= 0 || pts.empty() || faces.empty()) return pts;
  const int f0 = *faces.begin();
  if (f0 < 0 || f0 >= int(m_mesh.faces.size())) return pts;
  const std::pair<int, int> ts = faceTexSize(f0);
  const Material* mt = faceMaterial(m_mesh, m_mesh.faces[size_t(f0)]);
  const std::string sprite = mt ? mt->sprite : std::string();
  // the other faces on the same texture keep their texels
  std::set<int> others;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    if (faces.count(fi)) continue;
    const Material* o = faceMaterial(m_mesh, m_mesh.faces[size_t(fi)]);
    if ((o ? o->sprite : std::string()) == sprite) others.insert(fi);
  }
  return growTexels(pts, ts.first, ts.second, fillBleed, coverTexels(others));
}

} // namespace model3d
