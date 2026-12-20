// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The Modifiers tab of the sidebar: the Mirror and the Subdivision Surface of the
// active object (modifiers.h), and its shading.

#include "model3d/editor.h"
#include "model3d/modifiers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace model3d {

namespace {

std::string num(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

// "levels.2" -> "levels", 2
bool splitIndex(const std::string& id, std::string& key, int& index)
{
  const size_t dot = id.rfind('.');
  if (dot == std::string::npos) return false;
  key = id.substr(0, dot);
  index = std::atoi(id.c_str() + dot + 1);
  return true;
}

const char* const kAxisNames[] = {"X", "Y", "Z"};
const char* const kOpNames[] = {"Difference", "Union", "Intersect"};

// the objects of the model, by id
std::vector<int> objectIds(const Mesh& m)
{
  std::set<int> ids;
  for (const Face& f : m.faces)
    if (f.obj) ids.insert(f.obj);
  return std::vector<int>(ids.begin(), ids.end());
}

} // anonymous namespace

// the object the tab works on: the active one, or the only one there is
int Editor::modObject() const
{
  const Mesh& m = model();
  if (m_activeObj) {
    for (const Face& f : m.faces)
      if (f.obj == m_activeObj) return m_activeObj;
  }
  int only = 0;
  for (const Face& f : m.faces) {
    if (!f.obj || f.obj == only) continue;
    if (only) return 0;
    only = f.obj;
  }
  return only;
}

void Editor::modSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() ? id : "mod." + id;
    it.label = label;
    it.value = value;
    it.on = on;
    rows.push_back(it);
  };
  add(SideItem::Head, "", "Modifiers");
  const int obj = modObject();
  if (!obj) {
    add(SideItem::Info, "", "Select an object");
    return;
  }
  add(SideItem::Info, "", "Object", objName(obj));
  add(SideItem::Choice, "add", "Add Modifier", "Mirror / Subdivision");
  auto it = model().modifiers.find(obj);
  const int n = it != model().modifiers.end() ? int(it->second.size()) : 0;
  for (int i = 0; i < n; ++i) {
    const Modifier& md = it->second[size_t(i)];
    const std::string s = "." + std::to_string(i);
    add(SideItem::Head, "", std::to_string(i + 1) + ". " + modifierName(md.kind));
    add(SideItem::Toggle, "viewport" + s, "Show in View", "", md.viewport);
    add(SideItem::Toggle, "render" + s, "Show in Render", "", md.render);
    if (md.kind == kModMirror) {
      for (int a = 0; a < 3; ++a)
        add(SideItem::Toggle, "axis" + std::to_string(a) + s, std::string("Axis ") + kAxisNames[a], "",
            md.axis[size_t(a)]);
      for (int a = 0; a < 3; ++a) {
        if (!md.axis[size_t(a)]) continue;
        add(SideItem::Toggle, "bisect" + std::to_string(a) + s, std::string("Bisect ") + kAxisNames[a], "",
            md.bisect[size_t(a)]);
        if (md.bisect[size_t(a)])
          add(SideItem::Toggle, "flip" + std::to_string(a) + s, std::string("Flip ") + kAxisNames[a], "",
              md.flip[size_t(a)]);
      }
      add(SideItem::Toggle, "merge" + s, "Merge", "", md.merge);
      add(SideItem::Number, "mergeDist" + s, "Merge Distance", num(md.mergeDist, 4));
      add(SideItem::Toggle, "clipping" + s, "Clipping", "", md.clipping);
      add(SideItem::Toggle, "mirrorBones" + s, "Mirror Bones (.L / .R)", "", md.mirrorBones);
      const Vec3 o = objectOrigin(model(), obj);
      add(SideItem::Info, "", "Center", num(o[0], 2) + ", " + num(o[2], 2) + ", " + num(o[1], 2));
      add(SideItem::Button, "center" + s, "Center to 3D Cursor");
    }
    else if (md.kind == kModBoolean) {
      add(SideItem::Choice, "op" + s, "Operation", kOpNames[std::max(0, std::min(2, md.op))]);
      const std::vector<int> ids = objectIds(model());
      const bool there = md.operand && std::find(ids.begin(), ids.end(), md.operand) != ids.end();
      add(SideItem::Choice, "operand" + s, "Object", there ? objName(md.operand) : "(none)");
      if (there)
        add(SideItem::Button, "hideOperand" + s,
            objFlag(model(), md.operand, kHidden) ? "Show Operand" : "Hide Operand");
    }
    else {
      add(SideItem::Number, "levels" + s, "Levels Viewport", std::to_string(md.levels));
      add(SideItem::Number, "renderLevels" + s, "Render", std::to_string(md.renderLevels));
    }
    if (i > 0) add(SideItem::Button, "up" + s, "Move Up");
    if (i + 1 < n) add(SideItem::Button, "down" + s, "Move Down");
    add(SideItem::Button, "apply" + s, "Apply");
    add(SideItem::Button, "remove" + s, "Remove");
  }
  add(SideItem::Head, "", "Shading");
  add(SideItem::Button, "smooth", "Shade Smooth");
  add(SideItem::Button, "autoSmooth", "Shade Auto Smooth");
  add(SideItem::Button, "flat", "Shade Flat");
  auto as = model().autoSmooth.find(obj);
  if (as != model().autoSmooth.end()) add(SideItem::Number, "angle", "Auto Smooth Angle", num(as->second, 0) + "\xC2\xB0");
}

double Editor::modSideValue(const std::string& id) const
{
  const int obj = modObject();
  if (id == "angle") {
    auto as = model().autoSmooth.find(obj);
    return as != model().autoSmooth.end() ? as->second : 30;
  }
  std::string k;
  int i = 0;
  auto it = model().modifiers.find(obj);
  if (!splitIndex(id, k, i) || it == model().modifiers.end() || i < 0 || i >= int(it->second.size())) return 0;
  const Modifier& md = it->second[size_t(i)];
  if (k == "mergeDist") return md.mergeDist;
  if (k == "levels") return md.levels;
  if (k == "renderLevels") return md.renderLevels;
  return 0;
}

void Editor::editModifiers(const std::function<void(Mesh&, int)>& fn, const std::string& label)
{
  const int obj = modObject();
  if (!obj) return;
  fn(camModel(), obj);
  repose();
  m_dirty = true;
  if (m_sideEditing) {
    m_sideLabel = label;
    m_sideNoKey = true;
    return;
  }
  // the modifiers are not animated: no Auto Keying
  const bool was = m_keyingNow;
  m_keyingNow = true;
  changed(label);
  m_keyingNow = was;
}

void Editor::modSideSet(const std::string& id, double v)
{
  if (!(v == v)) return;
  if (id == "angle") {
    editModifiers([&](Mesh& m, int obj) { m.autoSmooth[obj] = std::max(0.0, std::min(180.0, v)); }, "Auto Smooth Angle");
    return;
  }
  std::string k;
  int i = 0;
  if (!splitIndex(id, k, i)) return;
  editModifiers([&](Mesh& m, int obj) {
    auto it = m.modifiers.find(obj);
    if (it == m.modifiers.end() || i < 0 || i >= int(it->second.size())) return;
    Modifier& md = it->second[size_t(i)];
    if (k == "mergeDist") md.mergeDist = std::max(0.0, std::min(10.0, v));
    else if (k == "levels") md.levels = std::max(0, std::min(4, int(std::lround(v))));
    else if (k == "renderLevels") md.renderLevels = std::max(0, std::min(6, int(std::lround(v))));
  }, "Modifier");
}

std::vector<MenuEntry> Editor::modMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, bool checked) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  if (menu == "add") {
    add("modadd:" + std::to_string(kModMirror), "Mirror", false);
    add("modadd:" + std::to_string(kModSubdiv), "Subdivision Surface", false);
    add("modadd:" + std::to_string(kModBoolean), "Boolean", false);
    return list;
  }
  std::string k;
  int i = 0;
  const int obj = modObject();
  auto it = model().modifiers.find(obj);
  if (!splitIndex(menu, k, i) || it == model().modifiers.end() || i < 0 || i >= int(it->second.size())) return list;
  const Modifier& md = it->second[size_t(i)];
  const std::string pre = "modset:" + k + "." + std::to_string(i) + "=";
  if (k == "op")
    for (int o = 0; o < 3; ++o) add(pre + std::to_string(o), kOpNames[o], md.op == o);
  else if (k == "operand")
    for (int id : objectIds(model()))
      if (id != obj) add(pre + std::to_string(id), objName(id), md.operand == id);
  return list;
}

bool Editor::addModifier(int kind, int levels)
{
  const int obj = modObject();
  if (!obj) {
    say("Modifiers: select an object");
    return false;
  }
  // Ctrl+1..3: the Subdivision there is gets the level (as in Blender)
  if (kind == kModSubdiv && levels >= 0) {
    auto it = model().modifiers.find(obj);
    if (it != model().modifiers.end())
      for (int i = 0; i < int(it->second.size()); ++i)
        if (it->second[size_t(i)].kind == kModSubdiv) {
          editModifiers([&](Mesh& m, int o) {
            Modifier& md = m.modifiers[o][size_t(i)];
            md.levels = levels;
            md.renderLevels = std::max(md.renderLevels, levels);
          }, "Subdivision Levels");
          say("Subdivision: level " + std::to_string(levels));
          return true;
        }
  }
  editModifiers([&](Mesh& m, int o) {
    Modifier md;
    md.kind = kind;
    if (kind == kModSubdiv && levels >= 0) {
      md.levels = levels;
      md.renderLevels = std::max(2, levels);
    }
    // the Mirror goes through the object's origin: one at the world's origin when it has none
    if (kind == kModMirror && !m.anim.objs.count(o)) m.anim.objs[o].origin = Vec3{{0, 0, 0}};
    // the Boolean cuts with another selected object, else with the first other one
    if (kind == kModBoolean) {
      for (int s : m_selObj)
        if (s != o && !md.operand) md.operand = s;
      for (int id : objectIds(m))
        if (id != o && !md.operand) md.operand = id;
    }
    m.modifiers[o].push_back(md);
  }, std::string("Add ") + modifierName(kind));
  say(std::string("Added ") + modifierName(kind) + " to " + objName(obj));
  return true;
}

bool Editor::modAction(const std::string& id)
{
  if (id.rfind("modadd:", 0) == 0) return addModifier(std::atoi(id.c_str() + 7));
  if (id.rfind("modset:", 0) == 0) {
    // modset:<key>.<index>=<value> (the menus of a Boolean)
    const std::string kv = id.substr(7);
    const size_t eq = kv.find('=');
    std::string k;
    int i = 0;
    if (eq == std::string::npos || !splitIndex(kv.substr(0, eq), k, i)) return false;
    const int v = std::atoi(kv.c_str() + eq + 1);
    editModifiers([&](Mesh& m, int o) {
      auto it = m.modifiers.find(o);
      if (it == m.modifiers.end() || i < 0 || i >= int(it->second.size())) return;
      if (k == "op") it->second[size_t(i)].op = std::max(0, std::min(2, v));
      else if (k == "operand" && v != o) it->second[size_t(i)].operand = std::max(0, v);
    }, "Boolean");
    return true;
  }
  if (id.rfind("side:mod.", 0) != 0) return false;
  const std::string rest = id.substr(9);
  if (rest == "smooth" || rest == "autoSmooth" || rest == "flat") {
    // the shading of the whole object the tab shows
    const int how = rest == "flat" ? 0 : rest == "smooth" ? 1 : 2;
    const char* name = how == 0 ? "Shade Flat" : how == 1 ? "Shade Smooth" : "Shade Auto Smooth";
    editModifiers([&](Mesh& m, int o) {
      for (Face& f : m.faces)
        if (f.obj == o) f.smooth = how != 0;
      if (how == 2) m.autoSmooth[o] = 30;
      else m.autoSmooth.erase(o);
    }, name);
    say(name);
    return true;
  }
  std::string k;
  int i = 0;
  const int obj = modObject();
  auto it = model().modifiers.find(obj);
  if (!splitIndex(rest, k, i) || it == model().modifiers.end() || i < 0 || i >= int(it->second.size())) return false;
  if (k == "apply") {
    if (m_posed) {
      say("Apply: leave Pose Mode first");
      return true;
    }
    const std::string name = modifierName(it->second[size_t(i)].kind);
    applyModifiers(m_mesh, obj, i);
    m_selV.clear();
    m_selF.clear();
    m_dirty = true;
    say("Applied " + name);
    changed("Apply " + name);
    return true;
  }
  if (k == "hideOperand") {
    const int op = it->second[size_t(i)].operand;
    if (!op) return true;
    const bool hide = !objFlag(model(), op, kHidden);
    editModifiers([&](Mesh& m, int) {
      setObjFlag(m, op, kHidden, hide);
      setObjFlag(m, op, kNoRender, hide);
    }, hide ? "Hide Operand" : "Show Operand");
    return true;
  }
  if (k == "center") {
    const Vec3 c = cursor3d;
    editModifiers([&](Mesh& m, int o) { m.anim.objs[o].origin = c; }, "Mirror Center");
    return true;
  }
  editModifiers([&](Mesh& m, int o) {
    std::vector<Modifier>& list = m.modifiers[o];
    Modifier& md = list[size_t(i)];
    if (k == "viewport") md.viewport = !md.viewport;
    else if (k == "render") md.render = !md.render;
    else if (k == "merge") md.merge = !md.merge;
    else if (k == "clipping") md.clipping = !md.clipping;
    else if (k == "mirrorBones") md.mirrorBones = !md.mirrorBones;
    else if (k.size() == 5 && k.rfind("axis", 0) == 0) {
      bool& b = md.axis[size_t((k[4] - '0') % 3)];
      b = !b;
    }
    else if (k.size() == 7 && k.rfind("bisect", 0) == 0) {
      bool& b = md.bisect[size_t((k[6] - '0') % 3)];
      b = !b;
    }
    else if (k.size() == 5 && k.rfind("flip", 0) == 0) {
      bool& b = md.flip[size_t((k[4] - '0') % 3)];
      b = !b;
    }
    else if (k == "up" && i > 0) std::swap(list[size_t(i)], list[size_t(i - 1)]);
    else if (k == "down" && i + 1 < int(list.size())) std::swap(list[size_t(i)], list[size_t(i + 1)]);
    else if (k == "remove") {
      list.erase(list.begin() + i);
      if (list.empty()) m.modifiers.erase(o);
    }
  }, k == "remove" ? "Remove Modifier" : "Modifier");
  return true;
}

} // namespace model3d
