// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// Objects as a whole: the list, selection, names, deletion and the
// visibility flags (the eye, camera and arrow of the Outliner).

#include "model3d/editor.h"
#include "model3d/anim.h"
#include "model3d/modifiers.h"

#include <algorithm>
#include <map>
#include <set>

namespace model3d {

std::vector<int> Editor::objectIds() const
{
  std::set<int> s;
  for (const Face& f : m_mesh.faces)
    if (f.obj) s.insert(f.obj);
  return std::vector<int>(s.begin(), s.end());
}

std::vector<int> Editor::deadObjectIds() const
{
  const std::vector<int> alive = objectIds();
  std::vector<int> out;
  for (const auto& kv : m_mesh.objNames)
    if (!std::binary_search(alive.begin(), alive.end(), kv.first)) out.push_back(kv.first);
  return out;
}

void Editor::selectObjects(const std::set<int>& objs, int active)
{
  if (dragging()) return;
  const std::vector<int> alive = objectIds();
  auto isAlive = [&](int id) { return std::binary_search(alive.begin(), alive.end(), id); };
  std::set<int> s;
  for (int id : objs)
    if (isAlive(id)) s.insert(id);
  if (m_objMode) {
    m_selF = facesOfObjects(s);
    m_selV.clear();
    updateSelectionForObjects();
  }
  else {
    if (s.empty() && isAlive(active)) s.insert(active);
    if (s.empty()) return;
    m_editObjs = s;
    m_selF.clear();
    m_selV.clear();
  }
  if (isAlive(active)) m_activeObj = active;
  m_dirty = true;
}

void Editor::renameObject(int id, const std::string& name)
{
  std::string s = name;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  while (!s.empty() && s.back() == ' ') s.pop_back();
  if (s.empty() || !id) return;
  auto it = editModelRef().objNames.find(id);
  const std::string old = it != editModelRef().objNames.end() ? it->second : std::string();
  if (s == old) return;
  if (it != editModelRef().objNames.end()) editModelRef().objNames.erase(it);
  editModelRef().objNames[id] = uniqueName(editModelRef(), s);
  if (editModelRef().objNames[id] == old) return;
  repose();
  changed("Rename Object");
}

void Editor::deleteObjects(const std::set<int>& objs)
{
  if (objs.empty() || dragging()) return;
  if (m_animMode != AnimMode::None) setAnimMode(AnimMode::None);
  if (!m_objMode) setObjectMode(true);
  const std::set<int> faces = facesOfObjects(objs);
  if (faces.empty()) return;
  removeFaces(m_mesh, faces);
  dropObjectData(m_mesh, objs);   // keys, visibility and flags go with the object
  m_selF.clear();
  m_selV.clear();
  m_selObj.clear();
  if (objs.count(m_activeObj)) m_activeObj = 0;
  say(std::to_string(objs.size()) + " object(s) deleted");
  changed("Delete Objects");
}

void Editor::setObjectsFlag(const std::vector<int>& ids, ObjFlag f, bool on)
{
  bool any = false;
  for (int id : ids)
    if (id && objFlag(editModelRef(), id, f) != on) {
      setObjFlag(editModelRef(), id, f, on);
      any = true;
    }
  if (!any) return;
  if (on && (f == kHidden || f == kNoSelect)) {
    // hidden or locked objects leave the selection
    std::set<int> objs = m_selObj;
    for (int id : ids) objs.erase(id);
    if (m_objMode) m_selF = facesOfObjects(objs);
  }
  repose();
  changed(f == kHidden ? (on ? "Hide Objects" : "Show Objects")
          : f == kNoRender ? "Render Visibility" : "Selectability");
}

void Editor::hideObjects(bool unselected)
{
  std::vector<int> ids;
  for (int id : objectIds()) {
    const bool sel = m_selObj.count(id) > 0;
    if (sel != unselected && !objFlag(m_mesh, id, kHidden)) ids.push_back(id);
  }
  if (ids.empty()) {
    say(unselected ? "Hide: nothing else to hide" : "Hide: select objects");
    return;
  }
  say(std::to_string(ids.size()) + " object(s) hidden");
  setObjectsFlag(ids, kHidden, true);
}

void Editor::revealObjects()
{
  const std::vector<int> ids = objectsHidden();
  if (ids.empty()) {
    say("Nothing is hidden");
    return;
  }
  for (int id : ids) setObjFlag(editModelRef(), id, kHidden, false);
  // as in other 3D editors, the revealed objects are selected
  if (m_objMode) {
    std::set<int> objs = m_selObj;
    objs.insert(ids.begin(), ids.end());
    m_selF = facesOfObjects(objs);
  }
  say(std::to_string(ids.size()) + " object(s) shown");
  repose();
  changed("Show Objects");
}

// Edit Mode: H hides the faces the selection touches (a selected vertex, a selected edge or
// a selected face); Shift+H the faces not all selected. Vertices and edges that are only on
// hidden faces go with them; Object Mode still shows everything
void Editor::hideElements(bool unselected)
{
  if (dragging() || m_objMode) return;
  std::vector<int> hide;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    if (!isEditable(fi)) continue;
    const std::vector<int>& fv = m_mesh.faces[size_t(fi)].v;
    const int n = int(fv.size());
    bool any = false, all = true;
    if (m_mode == SelectMode::Face)
      any = all = m_selF.count(fi) > 0;
    else
      for (int k = 0; k < n; ++k) {
        const bool s = m_selV.count(fv[size_t(k)]) > 0;
        all = all && s;
        if (m_mode == SelectMode::Vertex) any = any || s;
        else any = any || (s && m_selV.count(fv[size_t((k + 1) % n)]) > 0);   // a selected edge
      }
    if (unselected ? !all : any) hide.push_back(fi);
  }
  if (hide.empty()) {
    say(unselected ? "Hide: nothing else to hide" : "Hide: select something first");
    return;
  }
  for (int fi : hide) {
    m_mesh.faces[size_t(fi)].hide = true;
    editModelRef().faces[size_t(fi)].hide = true;
  }
  if (!unselected) {   // what was selected is hidden now
    m_selV.clear();
    m_selF.clear();
  }
  say(std::to_string(hide.size()) + " face(s) hidden (Alt+H shows them)");
  repose();
  changed(unselected ? "Hide Unselected" : "Hide");
}

void Editor::revealElements()
{
  if (dragging() || m_objMode) return;
  std::vector<int> shown;
  for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi) {
    Face& f = m_mesh.faces[size_t(fi)];
    if (!f.hide) continue;
    f.hide = false;
    if (isEditable(fi)) shown.push_back(fi);
    else f.hide = true;   // in an object not being edited: stays hidden
  }
  if (shown.empty()) {
    say("Nothing is hidden");
    return;
  }
  for (int fi : shown) editModelRef().faces[size_t(fi)].hide = false;
  // as in other 3D editors, what comes back is selected
  for (int fi : shown) {
    m_selF.insert(fi);
    for (int vi : m_mesh.faces[size_t(fi)].v) m_selV.insert(vi);
  }
  say(std::to_string(shown.size()) + " face(s) shown");
  repose();
  changed("Reveal");
}

void Editor::editModel(const std::function<void(Mesh&)>& fn, const std::string& label)
{
  if (dragging()) return;
  fn(editModelRef());
  repose();
  changed(label);
}

int Editor::appendModel(const Mesh& add, int* bonesAdded)
{
  if (bonesAdded) *bonesAdded = 0;
  if (dragging() || (add.faces.empty() && add.anim.bones.empty())) return 0;
  setAnimMode(AnimMode::None);
  if (!m_objMode) runAction("objmode");
  // the bones go after the model's own (their numbers move by boneBase)
  const int boneBase = int(m_mesh.anim.bones.size());
  auto boneNo = [&](int b) { return b > 0 ? b + boneBase : 0; };
  const int base = int(m_mesh.verts.size());
  for (const Vertex& v : add.verts) {
    Vertex c;
    c.p = v.p;
    for (const auto& w : v.weights)
      if (w.first >= 1 && w.first <= int(add.anim.bones.size())) c.weights[boneNo(w.first)] = w.second;
    m_mesh.verts.push_back(c);
  }
  // the materials go after the model's own (names made unique)
  const int matBase = int(m_mesh.materials.size());
  for (const Material& mt : add.materials) {
    Material c = mt;
    c.name = uniqueMaterialName(m_mesh, mt.name);
    m_mesh.materials.push_back(c);
  }
  std::map<int, int> ids;
  std::set<int> faces;
  for (const Face& f : add.faces) {
    Face g = f;
    g.mat = f.mat >= 1 && f.mat <= int(add.materials.size()) ? f.mat + matBase : 0;
    for (int& v : g.v) v += base;
    g.slot = 0;
    g.hidden = false;
    auto it = ids.find(f.obj);
    if (it == ids.end()) {
      const int id = nextObjId(m_mesh);
      m_mesh.objNames[id] = uniqueName(m_mesh, model3d::objName(add, f.obj));
      auto ax = add.objAxes.find(f.obj);
      if (ax != add.objAxes.end()) m_mesh.objAxes[id] = ax->second;
      copyObjectModifiers(m_mesh, add, f.obj, id, Vec3{{0, 0, 0}});
      it = ids.emplace(f.obj, id).first;
    }
    g.obj = it->second;
    m_mesh.faces.push_back(g);
    faces.insert(int(m_mesh.faces.size()) - 1);
  }

  // the skeleton and its actions: an action of the same name gets the new bones' keys,
  // the others are added; the first one of the file becomes the active action
  if (!add.anim.bones.empty()) {
    stashAction(m_mesh);
    std::vector<Action>& acts = actions(m_mesh);
    for (const Bone& b : add.anim.bones) {
      Bone c = b;
      c.parent = boneNo(b.parent);
      c.ik.target = boneNo(b.ik.target);
      c.ik.pole = boneNo(b.ik.pole);
      c.keys.clear();
      c.ikKeys.clear();
      m_mesh.anim.bones.push_back(c);
    }
    // the model's only action, still empty (nothing animated yet): the first one of the file takes it
    auto empty = [](const Action& a) {
      return a.okeys.empty() && a.bkeys.empty() && a.vkeys.empty() && a.skeys.empty() && a.ikeys.empty() &&
             a.mkeys.empty() && a.lkeys.empty();
    };
    bool reuse = acts.size() == 1 && empty(acts[0]);
    int show = 0;
    std::vector<Action> from = add.anim.actions;
    if (from.empty()) {   // no tracks: the bones' own keys
      Action a;
      for (int i = 1; i <= int(add.anim.bones.size()); ++i)
        if (!add.anim.bones[size_t(i - 1)].keys.empty()) a.bkeys[i] = add.anim.bones[size_t(i - 1)].keys;
      if (!a.bkeys.empty()) from.push_back(a);
    }
    for (const Action& a : from) {
      int j = 0;
      if (reuse) {
        j = 1;
        acts[0].name = a.name;
        acts[0].len = a.len;
        reuse = false;
      }
      else
        for (int k = 0; k < int(acts.size()) && !j; ++k)
          if (acts[size_t(k)].name == a.name) j = k + 1;
      if (!j) {
        Action n;
        n.name = a.name;
        n.len = a.len;
        acts.push_back(n);
        j = int(acts.size());
      }
      Action& to = acts[size_t(j - 1)];
      to.len = std::max(to.len, a.len);
      for (const auto& kv : a.bkeys) to.bkeys[boneNo(kv.first)] = kv.second;
      for (const auto& kv : a.ikeys) to.ikeys[boneNo(kv.first)] = kv.second;
      if (!show) show = j;
    }
    // the active action's keys back into the bones (setAction would store them over the track)
    const int act = show ? show : m_mesh.anim.act;
    m_mesh.anim.act = act;
    const Action& a = acts[size_t(act - 1)];
    for (const auto& kv : a.okeys)
      if (!m_mesh.anim.objs.count(kv.first)) m_mesh.anim.objs[kv.first] = AnimObj();
    for (auto& kv : m_mesh.anim.objs) {
      auto it = a.okeys.find(kv.first);
      kv.second.keys = it != a.okeys.end() ? it->second : std::vector<AnimKey>();
    }
    for (int i = 1; i <= int(m_mesh.anim.bones.size()); ++i) {
      auto it = a.bkeys.find(i);
      m_mesh.anim.bones[size_t(i - 1)].keys = it != a.bkeys.end() ? it->second : std::vector<AnimKey>();
      auto ik = a.ikeys.find(i);
      m_mesh.anim.bones[size_t(i - 1)].ikKeys = ik != a.ikeys.end() ? ik->second : std::vector<StepKey>();
    }
    m_mesh.anim.vis = a.vkeys;
    for (int i = 1; i <= int(m_mesh.anim.slots.size()); ++i) {
      auto it = a.skeys.find(i);
      m_mesh.anim.slots[size_t(i - 1)].keys = it != a.skeys.end() ? it->second : std::vector<StepKey>();
    }
    if (bonesAdded) *bonesAdded = int(add.anim.bones.size());
  }

  if (!ids.empty()) {
    m_activeObj = ids.begin()->second;
    selectFaces(faces);
  }
  changed("Import");
  return int(ids.size());
}

} // namespace model3d
