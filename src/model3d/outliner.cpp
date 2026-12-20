// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/outliner.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>

namespace model3d {

namespace {

std::string lower(std::string s)
{
  for (char& c : s) c = char(std::tolower((unsigned char)c));
  return s;
}

int idOf(const std::string& key)
{
  const size_t p = key.find(':');
  if (p == std::string::npos) return 0;
  try {
    return std::stoi(key.substr(p + 1));
  }
  catch (...) {
    return 0;
  }
}

std::string kindOf(const std::string& key)
{
  const size_t p = key.find(':');
  return p == std::string::npos ? key : key.substr(0, p);
}

std::string uniqueAmong(const std::string& name, const std::set<std::string>& used)
{
  if (!used.count(name)) return name;
  std::string base = name;
  const size_t n = base.size();
  if (n >= 4 && base[n - 4] == '.' && std::isdigit((unsigned char)base[n - 3]) &&
      std::isdigit((unsigned char)base[n - 2]) && std::isdigit((unsigned char)base[n - 1]))
    base.resize(n - 4);
  for (int i = 1; i <= 999; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), ".%03d", i);
    if (!used.count(base + buf)) return base + buf;
  }
  return name;
}

ObjFlag flagOf(char k)
{
  return k == 's' ? kNoSelect : k == 'r' ? kNoRender : kHidden;
}

} // namespace

Outliner::Outliner(Editor& ed)
  : m_ed(ed)
{
}

const char* Outliner::modeId(Mode m)
{
  return m == Mode::ViewLayer ? "view_layer" : m == Mode::DataBlocks ? "data_blocks" : "orphan";
}

const char* Outliner::modeName(Mode m)
{
  return m == Mode::ViewLayer ? "View Layer" : m == Mode::DataBlocks ? "Data Blocks" : "Orphan Data";
}

bool Outliner::modeFromId(const std::string& id, Mode& m)
{
  for (Mode x : {Mode::ViewLayer, Mode::DataBlocks, Mode::Orphan})
    if (id == modeId(x)) {
      m = x;
      return true;
    }
  return false;
}

void Outliner::resize(int w, int h)
{
  m_w = std::max(1, w);
  m_h = std::max(1, h);
}

void Outliner::say(const std::string& s)
{
  m_msg = s;
  m_ed.say(s);
}

// ===== the tree =====

int Outliner::add(int parent, const std::string& key, const std::string& kind, const std::string& name)
{
  Node n;
  n.key = key;
  n.kind = kind;
  n.icon = kind;
  n.name = name;
  n.id = idOf(key);
  n.parent = parent;
  m_nodes.push_back(n);
  const int i = int(m_nodes.size()) - 1;
  if (parent >= 0) m_nodes[parent].kids.push_back(i);
  return i;
}

int Outliner::find(const std::string& key) const
{
  for (int i = 0; i < int(m_nodes.size()); ++i)
    if (m_nodes[i].key == key) return i;
  return -1;
}

void Outliner::build()
{
  m_nodes.clear();
  const Mesh& m = m_ed.mesh();
  const std::vector<int> alive = m_ed.objectIds();
  const std::vector<int> dead = m_ed.deadObjectIds();
  auto byName = [this](int a, int b) {
    const std::string x = lower(m_nodes[a].name), y = lower(m_nodes[b].name);
    return x != y ? x < y : m_nodes[a].key < m_nodes[b].key;
  };
  auto camName = [&](int i) { return m.cameras[i - 1].name.empty() ? std::string("Camera") : m.cameras[i - 1].name; };

  const Anim& an = m_ed.model().anim;
  auto trackName = [&](int j) {
    return an.actions.empty() ? std::string("Action") : an.actions[j - 1].name;
  };
  const int nTracks = std::max(1, int(an.actions.size()));
  // the expressions: the object of their faces
  std::map<int, int> slotObj;
  std::map<int, int> slotFaces;
  for (const Face& f : m.faces)
    if (f.slot >= 1) {
      ++slotFaces[f.slot];
      if (f.obj && !slotObj.count(f.slot)) slotObj[f.slot] = f.obj;
    }
  auto slotName = [&](int i) { return an.slots[i - 1].name.empty() ? std::string("Expression") : an.slots[i - 1].name; };

  if (mode == Mode::ViewLayer) {
    const int root = add(-1, "scene", "scene", "Scene");
    std::vector<int> tops;
    std::map<int, int> objNode;
    for (int id : alive) {
      const std::string name = m_ed.objectName(id);
      const int n = add(-1, "obj:" + std::to_string(id), "obj", name);
      m_nodes[n].obj = id;
      objNode[id] = n;
    }
    // children under their parent object, then the object's data (mesh, expressions);
    // the armature's children (Ctrl+P to it) go under the armature, after its bones
    std::vector<int> armKids;
    for (int id : alive) {
      const int n = objNode[id];
      const auto it = an.objs.find(id);
      const int par = it != an.objs.end() ? it->second.parent : 0;
      if (par && objNode.count(par) && par != id) {
        m_nodes[n].parent = objNode[par];
        m_nodes[objNode[par]].kids.push_back(n);
      }
      else if (!an.bones.empty() && objFlag(m, id, kArmChild))
        armKids.push_back(n);
      else
        tops.push_back(n);
    }
    for (int id : alive) {
      const int n = objNode[id];
      std::vector<int>& kids = m_nodes[n].kids;
      std::sort(kids.begin(), kids.end(), byName);
      const int d = add(-1, "mesh:" + std::to_string(id), "mesh", m_ed.objectName(id));
      m_nodes[d].obj = id;
      m_nodes[d].parent = n;
      m_nodes[n].kids.insert(m_nodes[n].kids.begin(), d);
      for (int i = 1; i <= int(an.slots.size()); ++i)
        if (slotObj.count(i) && slotObj[i] == id) {
          const int e = add(-1, "expr:" + std::to_string(i), "expr", slotName(i));
          m_nodes[e].parent = n;
          m_nodes[n].kids.push_back(e);
        }
    }
    for (int i = 1; i <= int(m.cameras.size()); ++i) {
      const int n = add(-1, "cam:" + std::to_string(i), "cam", camName(i));
      m_nodes[n].activeCam = m.activeCam == i;
      const int d = add(n, "camdata:" + std::to_string(i), "camdata", camName(i));
      m_nodes[d].obj = i;
      tops.push_back(n);
    }
    for (int i = 1; i <= int(m.lights.size()); ++i)
      tops.push_back(add(-1, "light:" + std::to_string(i), "light", m.lights[size_t(i - 1)].name));
    // the armature: its bones as a tree
    if (!an.bones.empty()) {
      const int arm = add(-1, "arm", "arm", "Armature");
      const int nb = int(an.bones.size());
      std::vector<int> boneNode(nb + 1, -1);
      for (int b = 1; b <= nb; ++b) {
        boneNode[b] = add(-1, "bone:" + std::to_string(b), "bone", an.bones[b - 1].name);
        m_nodes[boneNode[b]].id = b;
      }
      for (int b = 1; b <= nb; ++b) {
        const int par = an.bones[b - 1].parent;
        const int pn = par >= 1 && par <= nb && par != b ? boneNode[par] : arm;
        m_nodes[boneNode[b]].parent = pn;
        m_nodes[pn].kids.push_back(boneNode[b]);
      }
      for (int b = 0; b <= nb; ++b) {
        std::vector<int>& kids = m_nodes[b ? boneNode[b] : arm].kids;
        std::sort(kids.begin(), kids.end(), byName);
      }
      std::sort(armKids.begin(), armKids.end(), byName);
      for (int n : armKids) {
        m_nodes[n].parent = arm;
        m_nodes[arm].kids.push_back(n);
      }
      tops.push_back(arm);
    }
    // the active track (animation data)
    int track = -1;
    if (hasAnimData(m_ed.model()) || !an.actions.empty()) {
      const int act = std::max(1, std::min(nTracks, an.act));
      track = add(-1, "action:" + std::to_string(act), "action", trackName(act));
    }
    std::sort(tops.begin(), tops.end(), byName);
    if (track >= 0) tops.push_back(track);
    for (int n : tops) {
      m_nodes[n].parent = root;
      m_nodes[root].kids.push_back(n);
    }
    return;
  }

  const bool orphan = mode == Mode::Orphan;
  const int root = add(-1, "file", "file", orphan ? "Orphan Data" : "Current File");
  struct Cat {
    std::string id, name;
    std::vector<int> items;
  };
  std::vector<Cat> cats;
  auto item = [&](Cat& c, const std::string& key, const std::string& kind, const std::string& name, int users,
                  bool isDead = false) {
    if (orphan && users != 0) return;
    const int n = add(-1, key, kind, name);
    m_nodes[n].users = users;
    m_nodes[n].dead = isDead;
    c.items.push_back(n);
  };
  Cat acts{"action", "Actions", {}};
  for (int j = 1; j <= nTracks; ++j) {
    if (an.actions.empty() && !hasAnimData(m_ed.model())) break;
    const bool fake = !an.actions.empty() && an.actions[j - 1].fake;
    const int users = (j == an.act ? 1 : 0) + (fake ? 1 : 0);
    if (orphan && (users != 0 || fake)) continue;
    item(acts, "action:" + std::to_string(j), "action", trackName(j), users);
    m_nodes.back().fake = fake;
  }
  cats.push_back(acts);
  Cat arms{"arm", "Armatures", {}};
  if (!an.bones.empty()) item(arms, "arm", "arm", "Armature", 1);
  cats.push_back(arms);
  Cat cams{"camdata", "Cameras", {}};
  for (int i = 1; i <= int(m.cameras.size()); ++i) {
    item(cams, "camdata:" + std::to_string(i), "camdata", camName(i), 1);
    m_nodes.back().obj = i;
  }
  cats.push_back(cams);
  Cat exprs{"expr", "Expressions", {}};
  for (int i = 1; i <= int(an.slots.size()); ++i) item(exprs, "expr:" + std::to_string(i), "expr", slotName(i), slotFaces.count(i) ? 1 : 0);
  cats.push_back(exprs);
  Cat images{"image", "Images", {}};
  item(images, "image", "image", imageName, 1);
  cats.push_back(images);
  Cat meshes{"mesh", "Meshes", {}}, objs{"obj", "Objects", {}};
  for (int id : alive) {
    item(meshes, "mesh:" + std::to_string(id), "mesh", m_ed.objectName(id), 1);
    if (!orphan) m_nodes.back().obj = id;
    item(objs, "obj:" + std::to_string(id), "obj", m_ed.objectName(id), 1);
  }
  for (int id : dead) item(meshes, "dead:" + std::to_string(id), "mesh", m_ed.objectName(id), 0, true);
  for (int i = 1; i <= int(m.cameras.size()); ++i)
    item(objs, "cam:" + std::to_string(i), "cam", camName(i), 1);
  for (int i = 1; i <= int(m.lights.size()); ++i)
    item(objs, "light:" + std::to_string(i), "light", m.lights[size_t(i - 1)].name, 1);
  cats.push_back(meshes);
  cats.push_back(objs);
  Cat scenes{"scene", "Scenes", {}};
  item(scenes, "scene", "scene", "Scene", 1);
  cats.push_back(scenes);
  for (Cat& c : cats) {
    if (c.items.empty() && (orphan || c.id == "action" || c.id == "arm" || c.id == "expr")) continue;
    const int cn = add(root, "cat:" + c.id, "cat", c.name);
    m_nodes[cn].icon = c.id;
    std::sort(c.items.begin(), c.items.end(), byName);
    for (int n : c.items) {
      m_nodes[n].parent = cn;
      m_nodes[cn].kids.push_back(n);
    }
  }
}

// the rows shown: open items; with a search, the matches and the items above them
std::vector<int> Outliner::flatten()
{
  const std::string q = lower(search);
  const bool searching = !q.empty();
  std::vector<char> keep(m_nodes.size(), 0);
  std::function<bool(int)> k = [&](int n) {
    bool r = !searching || lower(m_nodes[n].name).find(q) != std::string::npos;
    for (int c : m_nodes[n].kids)
      if (k(c)) r = true;
    keep[n] = r;
    return r;
  };
  std::vector<int> out;
  std::function<void(int, int)> walk = [&](int n, int depth) {
    if (!keep[n]) return;
    out.push_back(n);
    m_depth[n] = depth;
    const bool open = !m_nodes[n].kids.empty() && (searching || m_open.count(m_nodes[n].key));
    if (open)
      for (int c : m_nodes[n].kids) walk(c, depth + 1);
  };
  m_depth.assign(m_nodes.size(), 0);
  for (int i = 0; i < int(m_nodes.size()); ++i)
    if (m_nodes[i].parent < 0) {
      k(i);
      walk(i, 0);
    }
  return out;
}

// with Sync Selection, the active item follows the 3D view
void Outliner::syncActive()
{
  if (!sync) return;
  const int a = m_ed.activeObject();
  if (a && (m_active.empty() || kindOf(m_active) == "obj")) m_active = "obj:" + std::to_string(a);
}

std::vector<OutlinerRow> Outliner::rows()
{
  build();
  syncActive();
  const std::vector<int> list = flatten();
  m_scroll = std::max(0, std::min(m_scroll, int(list.size()) * kRowH - m_h));
  const bool searching = !search.empty();
  std::vector<OutlinerRow> out;
  out.reserve(list.size());
  for (size_t i = 0; i < list.size(); ++i) {
    const Node& n = m_nodes[list[i]];
    OutlinerRow r;
    r.key = n.key;
    r.kind = n.kind;
    r.icon = n.icon;
    r.name = n.kind == "cat" ? n.name + " (" + std::to_string(n.kids.size()) + ")" : n.name;
    r.id = n.id;
    r.depth = m_depth[list[i]];
    r.y = int(i) * kRowH - m_scroll;
    r.hasKids = !n.kids.empty();
    r.open = r.hasKids && (searching || m_open.count(n.key));
    r.selected = nodeSel(list[i]);
    r.active = n.key == m_active;
    r.users = n.users;
    r.activeCamera = n.activeCam;
    const bool objLike = (n.kind == "obj" || n.kind == "mesh") && !n.dead;
    if (objLike) {
      const int id = n.kind == "obj" ? n.id : n.obj ? n.obj : n.id;
      r.hidden = m_ed.objectFlag(id, kHidden);
      r.noRender = m_ed.objectFlag(id, kNoRender);
      r.noSelect = m_ed.objectFlag(id, kNoSelect);
    }
    if (n.kind == "cam") {
      r.hidden = m_ed.cameraFlag(n.id, kHidden);
      r.noRender = m_ed.cameraFlag(n.id, kNoRender);
      r.noSelect = m_ed.cameraFlag(n.id, kNoSelect);
    }
    else if (n.kind == "light") {
      r.hidden = m_ed.lightFlag(n.id, kHidden);
      r.noRender = m_ed.lightFlag(n.id, kNoRender);
      r.noSelect = m_ed.lightFlag(n.id, kNoSelect);
    }
    else if (n.kind == "bone") {
      r.hidden = m_ed.boneHidden(n.id);
      r.noSelect = m_ed.boneFlag(n.id, kNoSelect);
      r.renderToggle = false;
    }
    r.dim = n.dead || r.hidden;
    r.toggles = mode == Mode::ViewLayer && (n.kind == "obj" || n.kind == "cam" || n.kind == "light" || n.kind == "bone");
    r.fakeable = n.kind == "action" && n.users >= 0;
    r.fake = n.fake;
    r.drop = m_drag.on && m_drag.moved && n.key == m_drag.target;
    out.push_back(r);
  }
  return out;
}

void Outliner::setScroll(int y)
{
  m_scroll = std::max(0, y);
}

int Outliner::contentHeight()
{
  build();
  return int(flatten().size()) * kRowH;
}

std::vector<char> Outliner::toggleKinds() const
{
  if (m_w >= kTogAllW) return {'s', 'h', 'r'};
  return {'h'};
}

int Outliner::toggleCenter(char k) const
{
  const std::vector<char> ks = toggleKinds();
  for (size_t i = 0; i < ks.size(); ++i)
    if (ks[i] == k) return m_w - int(ks.size() - i) * kTogW - 2 + kTogW / 2;
  return -1;
}

int Outliner::nameX(const OutlinerRow& r) const
{
  return 4 + r.depth * kIndent + kArrowW + kIconW;
}

// ===== selection =====

bool Outliner::nodeSel(int i)
{
  const Node& n = m_nodes[i];
  if (sync) {
    if (n.kind == "obj") {
      return m_ed.objectMode() ? m_ed.selectedObjects().count(n.id) > 0 : m_ed.editObjects().count(n.id) > 0;
    }
    if (n.kind == "cam") return m_s.cam == n.id;
    if (n.kind == "light") return m_s.light == n.id;
    if (n.kind == "bone") return m_ed.selectedBones().count(n.id) > 0;
    if (n.kind == "arm") return m_s.arm;
  }
  return m_sel.count(n.key) > 0;
}

bool Outliner::isSelected(const std::string& key)
{
  build();
  const int i = find(key);
  return i >= 0 && nodeSel(i);
}

void Outliner::begin()
{
  m_s.objs = m_ed.objectMode() ? m_ed.selectedObjects() : m_ed.editObjects();
  m_s.activeObj = m_ed.activeObject();
  m_s.changed = false;
  m_s.bones = m_ed.selectedBones();
  m_s.activeBone = m_ed.activeBone();
  m_s.bonesChanged = false;
  m_s.cam = m_ed.selectedCamera();
  m_s.camChanged = false;
  m_s.light = m_ed.selectedLight();
  m_s.lightChanged = false;
  m_s.arm = m_ed.armatureSelected();
  m_s.armChanged = false;
}

void Outliner::setSel(int i, bool on)
{
  const Node& n = m_nodes[i];
  if (on)
    m_sel.insert(n.key);
  else
    m_sel.erase(n.key);
  if (!sync) return;
  if (n.kind == "obj" || (n.kind == "mesh" && n.obj && on)) {
    const int id = n.kind == "obj" ? n.id : n.obj;
    if (on) {
      m_s.objs.insert(id);
      if (m_s.cam) {
        m_s.cam = 0;
        m_s.camChanged = true;
      }
      if (m_s.light) {
        m_s.light = 0;
        m_s.lightChanged = true;
      }
    }
    else
      m_s.objs.erase(id);
    m_s.changed = true;
  }
  else if (n.kind == "cam" || n.kind == "camdata") {
    const int id = n.kind == "cam" ? n.id : n.obj;
    if (on) {
      m_s.cam = id;
      m_s.objs.clear();
      m_s.changed = true;
    }
    else if (m_s.cam == id)
      m_s.cam = 0;
    m_s.camChanged = true;
    if (on && m_s.light) {
      m_s.light = 0;
      m_s.lightChanged = true;
    }
  }
  else if (n.kind == "light") {
    if (on) {
      m_s.light = n.id;
      m_s.objs.clear();
      m_s.changed = true;
      if (m_s.cam) {
        m_s.cam = 0;
        m_s.camChanged = true;
      }
    }
    else if (m_s.light == n.id)
      m_s.light = 0;
    m_s.lightChanged = true;
  }
  else if (n.kind == "bone") {
    if (on)
      m_s.bones.insert(n.id);
    else
      m_s.bones.erase(n.id);
    m_s.bonesChanged = true;
  }
  else if (n.kind == "arm") {
    m_s.arm = on;
    m_s.armChanged = true;
    if (on && m_s.cam) {
      m_s.cam = 0;
      m_s.camChanged = true;
    }
  }
}

void Outliner::deselectAll()
{
  m_sel.clear();
  if (!sync) return;
  if (m_s.cam) {
    m_s.cam = 0;
    m_s.camChanged = true;
  }
  if (m_s.light) {
    m_s.light = 0;
    m_s.lightChanged = true;
  }
  m_s.objs.clear();
  m_s.changed = true;
  if (!m_s.bones.empty()) {
    m_s.bones.clear();
    m_s.bonesChanged = true;
  }
  if (m_s.arm) {
    m_s.arm = false;
    m_s.armChanged = true;
  }
}

void Outliner::setActive(int i)
{
  const Node& n = m_nodes[i];
  m_active = n.key;
  if (!sync) return;
  if (n.kind == "obj")
    m_s.activeObj = n.id;
  else if (n.kind == "mesh" && n.obj)
    m_s.activeObj = n.obj;
  else if (n.kind == "bone") {
    m_s.activeBone = n.id;
    m_s.bonesChanged = true;
    return;
  }
  else if (n.kind == "expr")
    m_ed.activeSlot = idOf(n.key);
  m_s.changed = true;
}

// the 3D view follows the selection of the outliner
void Outliner::flush()
{
  if (sync && m_s.changed) m_ed.selectObjects(m_s.objs, m_s.activeObj);
  if (sync && m_s.bonesChanged) m_ed.selectBones(m_s.bones, m_s.activeBone);
  if (sync && m_s.camChanged) m_ed.selectCamera(m_s.cam);
  if (sync && m_s.armChanged) m_ed.selectArmature(m_s.arm);
  if (sync && m_s.lightChanged) m_ed.selectLight(m_s.light);
  m_s.changed = m_s.bonesChanged = m_s.camChanged = m_s.armChanged = m_s.lightChanged = false;
}

void Outliner::reveal(int index)
{
  const int y = index * kRowH;
  if (y < m_scroll)
    m_scroll = y;
  else if (y + kRowH > m_scroll + m_h)
    m_scroll = y + kRowH - m_h;
}

// click on an item: Ctrl adds or removes it, Shift selects a range
void Outliner::click(const std::string& key, bool ctrl, bool shift)
{
  build();
  begin();
  const int n = find(key);
  if (n < 0) {
    if (!ctrl && !shift) deselectAll();
    flush();
    return;
  }
  if (shift) {
    const std::vector<int> list = flatten();
    auto indexOf = [&](const std::string& k) {
      for (int i = 0; i < int(list.size()); ++i)
        if (m_nodes[list[i]].key == k) return i;
      return -1;
    };
    const int ib = indexOf(key);
    int ia = indexOf(m_active);
    if (ia < 0) ia = ib;
    if (!ctrl) deselectAll();
    if (ia >= 0 && ib >= 0)
      for (int i = std::min(ia, ib); i <= std::max(ia, ib); ++i) setSel(list[i], true);
    if (m_active.empty()) setActive(n);
  }
  else if (ctrl) {
    const bool on = !nodeSel(n);
    setSel(n, on);
    if (on) setActive(n);
  }
  else {
    deselectAll();
    setSel(n, true);
    setActive(n);
  }
  flush();
}

void Outliner::selectAll(bool on)
{
  const std::vector<OutlinerRow> rs = rows();
  begin();
  if (on) {
    for (const OutlinerRow& r : rs) setSel(find(r.key), true);
  }
  else
    deselectAll();
  flush();
}

// rows between y0 and y1 (panel pixels)
void Outliner::boxSelect(int y0, int y1, bool add, bool sub)
{
  const std::vector<OutlinerRow> rs = rows();
  begin();
  const int a = std::min(y0, y1), b = std::max(y0, y1);
  if (!add && !sub) deselectAll();
  for (const OutlinerRow& r : rs)
    if (r.y + kRowH > a && r.y < b) setSel(find(r.key), !sub);
  flush();
}

// Up / Down: the next item becomes the active one (Shift: added to the selection)
void Outliner::walk(int d, bool extend)
{
  const std::vector<OutlinerRow> rs = rows();
  if (rs.empty()) return;
  int i = -1;
  for (int k = 0; k < int(rs.size()); ++k)
    if (rs[k].key == m_active) i = k;
  if (i < 0) i = d > 0 ? -1 : int(rs.size());
  i = std::max(0, std::min(int(rs.size()) - 1, i + d));
  begin();
  if (!extend) deselectAll();
  const int n = find(rs[i].key);
  setSel(n, true);
  setActive(n);
  reveal(i);
  flush();
}

void Outliner::setOpen(const std::string& key, bool on, bool recursive)
{
  build();
  const int n = find(key);
  if (n < 0) return;
  std::function<void(int)> f = [&](int i) {
    if (!m_nodes[i].kids.empty()) {
      if (on)
        m_open.insert(m_nodes[i].key);
      else
        m_open.erase(m_nodes[i].key);
    }
    if (recursive)
      for (int c : m_nodes[i].kids) f(c);
  };
  f(n);
}

void Outliner::toggleOpen(const std::string& key, bool recursive)
{
  setOpen(key, !m_open.count(key), recursive);
}

// Left / Right: close / open the active item, or go to its parent / first child
void Outliner::walkSide(bool right, bool recursive)
{
  build();
  const int n = find(m_active);
  if (n < 0) return walk(1, false);
  const bool open = !m_nodes[n].kids.empty() && m_open.count(m_active);
  int next = -1;
  if (right) {
    if (m_nodes[n].kids.empty()) return;
    if (!open || recursive)
      setOpen(m_active, true, recursive);
    else
      next = m_nodes[n].kids[0];
  }
  else {
    if (open)
      setOpen(m_active, false, recursive);
    else
      next = m_nodes[n].parent;
  }
  if (next < 0) return;
  const std::string key = m_nodes[next].key;
  begin();
  deselectAll();
  setSel(next, true);
  setActive(next);
  flush();
  const std::vector<OutlinerRow> rs = rows();
  for (int i = 0; i < int(rs.size()); ++i)
    if (rs[i].key == key) reveal(i);
}

// Numpad + / -: open one more level / close the deepest open level
void Outliner::level(int d)
{
  const std::vector<OutlinerRow> rs = rows();
  if (d > 0) {
    for (const OutlinerRow& r : rs)
      if (r.hasKids && !r.open) m_open.insert(r.key);
    return;
  }
  int deep = -1;
  for (const OutlinerRow& r : rs)
    if (r.open && r.depth > deep) deep = r.depth;
  for (const OutlinerRow& r : rs)
    if (r.open && r.depth == deep && r.depth > 0) m_open.erase(r.key);
}

// Period: opens the items above the active one and scrolls to it
void Outliner::showActive()
{
  build();
  syncActive();
  int n = find(m_active);
  if (n < 0) return;
  for (int p = m_nodes[n].parent; p >= 0; p = m_nodes[p].parent) m_open.insert(m_nodes[p].key);
  const std::vector<OutlinerRow> rs = rows();
  for (int i = 0; i < int(rs.size()); ++i)
    if (rs[i].key == m_active) reveal(i);
}

// Home: the scene open, everything else closed
void Outliner::showHierarchy()
{
  m_open = {"scene", "file"};
  m_scroll = 0;
}

// ===== data-blocks =====

bool Outliner::canRename(const std::string& key)
{
  const std::string k = kindOf(key);
  if (k != "obj" && k != "mesh" && k != "cam" && k != "camdata" && k != "light" && k != "dead" && k != "bone" &&
      k != "action" && k != "expr")
    return false;
  build();
  return find(key) >= 0;
}

void Outliner::rename(const std::string& key, const std::string& name)
{
  if (!canRename(key)) {
    say("This item can't be renamed");
    return;
  }
  std::string s = name;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  while (!s.empty() && s.front() == ' ') s.erase(s.begin());
  while (!s.empty() && s.back() == ' ') s.pop_back();
  if (s.empty()) return;
  const std::string k = kindOf(key);
  const int id = idOf(key);
  if (k == "obj" || k == "mesh" || k == "dead") {
    if (k == "dead") {
      m_ed.editModel([&](Mesh& m) { m.objNames[id] = s; }, "Rename Mesh");
      return;
    }
    m_ed.renameObject(id, s);
  }
  else if (k == "bone" || k == "action" || k == "expr") {
    const Anim& an = m_ed.model().anim;
    std::set<std::string> used;
    if (k == "bone") {
      if (id < 1 || id > int(an.bones.size()) || an.bones[id - 1].name == s) return;
      for (int i = 0; i < int(an.bones.size()); ++i)
        if (i != id - 1) used.insert(an.bones[i].name);
    }
    else if (k == "expr") {
      if (id < 1 || id > int(an.slots.size()) || an.slots[id - 1].name == s) return;
      for (int i = 0; i < int(an.slots.size()); ++i)
        if (i != id - 1) used.insert(an.slots[i].name);
    }
    else {
      for (int i = 0; i < int(an.actions.size()); ++i)
        if (i != id - 1) used.insert(an.actions[i].name);
    }
    const std::string u = uniqueAmong(s, used);
    m_ed.editModel([&](Mesh& mm) {
      if (k == "bone") mm.anim.bones[id - 1].name = u;
      else if (k == "expr") mm.anim.slots[id - 1].name = u;
      else {
        std::vector<Action>& acts = actions(mm);
        if (id >= 1 && id <= int(acts.size())) acts[id - 1].name = u;
      }
    }, k == "bone" ? "Rename Bone" : k == "expr" ? "Rename Expression" : "Rename Track");
  }
  else if (k == "light") {
    const Mesh& m = m_ed.mesh();
    if (id < 1 || id > int(m.lights.size()) || m.lights[size_t(id - 1)].name == s) return;
    std::set<std::string> used;
    for (int i = 0; i < int(m.lights.size()); ++i)
      if (i != id - 1) used.insert(m.lights[size_t(i)].name);
    const std::string u = uniqueAmong(s, used);
    m_ed.editModel([&](Mesh& mm) { mm.lights[size_t(id - 1)].name = u; }, "Rename Light");
  }
  else {
    const Mesh& m = m_ed.mesh();
    if (id < 1 || id > int(m.cameras.size()) || m.cameras[id - 1].name == s) return;
    std::set<std::string> used;
    for (int i = 0; i < int(m.cameras.size()); ++i)
      if (i != id - 1) used.insert(m.cameras[i].name);
    const std::string u = uniqueAmong(s, used);
    m_ed.editModel([&](Mesh& mm) { mm.cameras[id - 1].name = u; }, "Rename Camera");
  }
}

// X / Delete: the objects and cameras of the selection (or the given item)
void Outliner::remove(const std::string& key)
{
  const std::vector<OutlinerRow> rs = rows();
  std::vector<std::string> list;
  const int kn = key.empty() ? -1 : find(key);
  if (kn >= 0 && !nodeSel(kn))
    list.push_back(key);
  else {
    for (const OutlinerRow& r : rs)
      if (r.selected) list.push_back(r.key);
    if (list.empty() && kn >= 0) list.push_back(key);
  }
  std::set<int> objs, cams, lights, bones, tracks, exprs;
  for (const std::string& k : list) {
    const int n = find(k);
    if (n < 0) continue;
    const Node& nd = m_nodes[n];
    if (nd.kind == "obj")
      objs.insert(nd.id);
    else if (nd.kind == "cam")
      cams.insert(nd.id);
    else if (nd.kind == "camdata")
      cams.insert(nd.obj ? nd.obj : nd.id);
    else if (nd.kind == "light")
      lights.insert(nd.id);
    else if (nd.kind == "bone")
      bones.insert(nd.id);
    else if (nd.kind == "action")
      tracks.insert(idOf(nd.key));
    else if (nd.kind == "expr")
      exprs.insert(idOf(nd.key));
  }
  if (objs.empty() && cams.empty() && lights.empty() && bones.empty() && tracks.empty() && exprs.empty()) {
    say("Delete: select objects, cameras, lights, bones, tracks or expressions");
    return;
  }
  size_t n = 0;
  if (!bones.empty() || !tracks.empty() || !exprs.empty()) {
    m_ed.editModel([&](Mesh& m) {
      if (!bones.empty()) deleteBones(m, bones);
      for (auto it = exprs.rbegin(); it != exprs.rend(); ++it) deleteSlot(m, *it);
      for (auto it = tracks.rbegin(); it != tracks.rend(); ++it)
        if (deleteAction(m, *it)) ++n;
    }, "Delete");
    m_ed.selectBones({}, 0);
    n += bones.size() + exprs.size();
    if (objs.empty() && cams.empty() && lights.empty()) {
      m_sel.clear();
      m_active.clear();
      say(std::to_string(n) + " item(s) deleted");
      return;
    }
  }
  if (!cams.empty()) {
    m_ed.editModel([&](Mesh& m) {
      for (auto it = cams.rbegin(); it != cams.rend(); ++it) {
        const int i = *it;
        if (i < 1 || i > int(m.cameras.size())) continue;
        m.cameras.erase(m.cameras.begin() + (i - 1));
        if (m.activeCam == i)
          m.activeCam = m.cameras.empty() ? 0 : 1;
        else if (m.activeCam > i)
          --m.activeCam;
      }
    }, "Delete Cameras");
    m_ed.selectCamera(0);
  }
  if (!lights.empty()) {
    m_ed.editModel([&](Mesh& m) {
      for (auto it = lights.rbegin(); it != lights.rend(); ++it)
        if (*it >= 1 && *it <= int(m.lights.size())) m.lights.erase(m.lights.begin() + (*it - 1));
    }, "Delete Lights");
    m_ed.selectLight(0);
  }
  if (!objs.empty()) m_ed.deleteObjects(objs);
  m_sel.clear();
  m_active.clear();
  say(std::to_string(n + objs.size() + cams.size() + lights.size()) + " item(s) deleted");
}

// the eye / camera / arrow of an object, a camera or a bone: Shift also its children,
// Ctrl+click on the eye of an object shows only this object
void Outliner::toggleFlag(const std::string& key, char k, bool ctrl, bool shift)
{
  build();
  const int n = find(key);
  if (n < 0) return;
  const int id = m_nodes[n].id;
  const ObjFlag f = flagOf(k);
  if (m_nodes[n].kind == "cam") {
    m_ed.setCameraFlag(id, f, !m_ed.cameraFlag(id, f));
    return;
  }
  if (m_nodes[n].kind == "light") {
    m_ed.setLightFlag(id, f, !m_ed.lightFlag(id, f));
    return;
  }
  if (m_nodes[n].kind == "bone") {
    if (k == 'r') return;
    std::vector<int> bones{id};
    if (shift) {
      std::function<void(int)> f2 = [&](int i) {
        for (int c : m_nodes[i].kids) {
          if (m_nodes[c].kind == "bone") bones.push_back(m_nodes[c].id);
          f2(c);
        }
      };
      f2(n);
    }
    m_ed.setBonesFlag(bones, f, !m_ed.boneFlag(id, f));
    return;
  }
  if (m_nodes[n].kind != "obj") return;
  if (ctrl && k == 'h') {
    std::vector<int> others;
    for (int o : m_ed.objectIds())
      if (o != id && !m_ed.objectFlag(o, kHidden)) others.push_back(o);
    if (m_ed.objectFlag(id, kHidden)) m_ed.setObjectsFlag({id}, kHidden, false);
    if (!others.empty()) m_ed.setObjectsFlag(others, kHidden, true);
    say("Isolated: " + m_nodes[n].name);
    return;
  }
  std::vector<int> ids{id};
  if (shift) {
    std::function<void(int)> f2 = [&](int i) {
      for (int c : m_nodes[i].kids) {
        if (m_nodes[c].kind == "obj") ids.push_back(m_nodes[c].id);
        f2(c);
      }
    };
    f2(n);
  }
  m_ed.setObjectsFlag(ids, f, !m_ed.objectFlag(id, f));
}

// H: hides the selected objects of the outliner; Alt+H shows all
void Outliner::hide()
{
  const std::vector<OutlinerRow> rs = rows();
  std::vector<int> ids;
  for (const OutlinerRow& r : rs)
    if (r.kind == "obj" && r.selected && !r.hidden) ids.push_back(r.id);
  if (ids.empty()) {
    say("Hide: select objects");
    return;
  }
  m_ed.setObjectsFlag(ids, kHidden, true);
}

void Outliner::unhideAll()
{
  m_ed.revealObjects();
}

void Outliner::setActiveCamera(const std::string& key)
{
  build();
  const int n = find(key);
  if (n < 0) return;
  const int id = m_nodes[n].kind == "cam" ? m_nodes[n].id : m_nodes[n].kind == "camdata" ? m_nodes[n].obj : 0;
  if (id < 1 || id > int(m_ed.mesh().cameras.size()) || m_ed.mesh().activeCam == id) return;
  m_ed.editModel([&](Mesh& m) { m.activeCam = id; }, "Set Active Camera");
  say("Active camera: " + m_ed.mesh().cameras[id - 1].name);
}

// what Purge removes: the names (and flags) of deleted objects
int Outliner::orphanCount()
{
  const Mode keep = mode;
  mode = Mode::Orphan;
  build();
  int n = 0;
  for (const Node& nd : m_nodes)
    if (nd.users == 0) ++n;
  mode = keep;
  build();
  return n;
}

void Outliner::purge()
{
  const std::vector<int> dead = m_ed.deadObjectIds();
  // unused tracks (not active, no fake user) and expressions without faces
  const Anim& an = m_ed.model().anim;
  std::vector<int> tracks, exprs;
  for (int j = 1; j <= int(an.actions.size()); ++j)
    if (j != an.act && !an.actions[j - 1].fake) tracks.push_back(j);
  std::set<int> used;
  for (const Face& f : m_ed.model().faces)
    if (f.slot >= 1) used.insert(f.slot);
  for (int i = 1; i <= int(an.slots.size()); ++i)
    if (!used.count(i)) exprs.push_back(i);
  const size_t n = dead.size() + tracks.size() + exprs.size();
  if (!n) {
    say("Purge: no unused data-blocks");
    return;
  }
  m_ed.editModel([&](Mesh& m) {
    for (int id : dead) {
      m.objNames.erase(id);
      m.objFlags.erase(id);
    }
    dropObjectData(m, std::set<int>(dead.begin(), dead.end()));
    for (auto it = exprs.rbegin(); it != exprs.rend(); ++it) deleteSlot(m, *it);
    for (auto it = tracks.rbegin(); it != tracks.rend(); ++it) deleteAction(m, *it);
  }, "Purge");
  m_sel.clear();
  say("Purged " + std::to_string(n) + " unused data-block(s)");
}

// ===== hierarchy and tracks =====

bool Outliner::canParent(const std::string& key, const std::string& target)
{
  const std::string k = kindOf(key), t = kindOf(target);
  const Mesh& m = m_ed.model();
  if (k == "obj") {
    if (t == "scene") return true;
    if (t == "arm") return !m.anim.bones.empty();   // a child of the armature (moves with it)
    if (t != "obj" || key == target) return false;
    // not under one of its own children
    int p = idOf(target);
    for (int guard = 0; p && guard < 256; ++guard) {
      if (p == idOf(key)) return false;
      const auto it = m.anim.objs.find(p);
      p = it != m.anim.objs.end() ? it->second.parent : 0;
    }
    return true;
  }
  if (k == "bone") {
    if (t == "arm") return true;
    if (t != "bone" || key == target) return false;
    const int nb = int(m.anim.bones.size());
    int p = idOf(target);
    for (int guard = 0; p >= 1 && p <= nb && guard < 256; ++guard) {
      if (p == idOf(key)) return false;
      p = m.anim.bones[p - 1].parent;
    }
    return true;
  }
  return false;
}

bool Outliner::parentTo(const std::string& key, const std::string& target)
{
  if (!canParent(key, target)) return false;
  const std::string k = kindOf(key);
  const int id = idOf(key), to = kindOf(target) == k ? idOf(target) : 0;
  bool done = false;
  if (k == "obj") {
    const auto it = m_ed.model().anim.objs.find(id);
    const int was = it != m_ed.model().anim.objs.end() ? it->second.parent : 0;
    const bool armWas = objFlag(m_ed.model(), id, kArmChild);
    const bool toArm = kindOf(target) == "arm";
    if (was == to && armWas == toArm) return false;
    m_ed.editModel([&](Mesh& m) {
      if (to) animObj(m, to);
      if (was != to) setObjParent(m, id, to);
      setObjFlag(m, id, kArmChild, toArm);   // the armature's child, or not any more
      done = true;
    }, to || toArm ? "Parent" : "Clear Parent");
  }
  else {
    if (m_ed.model().anim.bones[id - 1].parent == to) return false;
    m_ed.editModel([&](Mesh& m) {
      done = setBoneParent(m, id, to);
      if (done) m.anim.bones[id - 1].connect = false;
    }, to ? "Parent Bone" : "Clear Bone Parent");
  }
  if (done) {
    build();
    const int n = find(target);
    say(to ? m_nodes[find(key)].name + " is now a child of " + (n >= 0 ? m_nodes[n].name : target)
           : m_nodes[find(key)].name + " has no parent");
    if (to) m_open.insert(target);
  }
  return done;
}

void Outliner::toggleFake(const std::string& key)
{
  const int j = idOf(key);
  if (kindOf(key) != "action" || j < 1) return;
  bool fake = false;
  m_ed.editModel([&](Mesh& m) {
    std::vector<Action>& acts = actions(m);
    if (j > int(acts.size())) return;
    acts[j - 1].fake = !acts[j - 1].fake;
    fake = acts[j - 1].fake;
  }, "Fake User");
  say(fake ? "Fake user: the track is kept when unused" : "Fake user off");
}

void Outliner::setTrack(const std::string& key)
{
  const int j = idOf(key);
  if (kindOf(key) != "action" || j < 1 || j == m_ed.model().anim.act) return;
  bool ok = false;
  m_ed.editModel([&](Mesh& m) { ok = setAction(m, j); }, "Set Track");
  if (ok) say("Active track: " + m_ed.model().anim.actions[j - 1].name);
}

// ===== input =====

std::string Outliner::partAt(const OutlinerRow& r, double x) const
{
  const int ax = 4 + r.depth * kIndent;
  if (r.hasKids && x >= ax - 2 && x < ax + kArrowW) return "arrow";
  if (r.fakeable && x >= m_w - kUsersW - 16 && x < m_w - kUsersW + 4) return "fake";
  if (r.toggles)
    for (char k : toggleKinds()) {
      if (k == 'r' && !r.renderToggle) continue;
      const int c = toggleCenter(k);
      if (x >= c - kTogW / 2 && x < c + kTogW / 2) return std::string("toggle:") + k;
    }
  return "name";
}

void Outliner::mouseDown(const MouseEvent& e, bool doubleClick)
{
  m_drag = ItemDrag();
  const std::vector<OutlinerRow> rs = rows();
  const OutlinerRow* hit = nullptr;
  for (const OutlinerRow& r : rs)
    if (e.y >= r.y && e.y < r.y + kRowH) hit = &r;
  if (e.button == Button::Right) {
    m_ctxKey.clear();
    if (hit) {
      m_ctxKey = hit->key;
      // as other outliners: a right click on an unselected item selects it
      if (!hit->selected) click(hit->key, false, false);
    }
    if (onContextMenu) onContextMenu(e.x, e.y);
    return;
  }
  if (e.button != Button::Left) return;
  if (!hit) {
    // empty space: deselect and start a box
    m_box = Box();
    m_box.on = true;
    m_box.add = e.mods.shift || e.mods.ctrl;
    m_box.x0 = m_box.x1 = e.x;
    m_box.y0 = m_box.y1 = e.y;
    return;
  }
  const std::string part = partAt(*hit, e.x);
  if (part == "arrow") {
    toggleOpen(hit->key, e.mods.shift);
    return;
  }
  if (part.rfind("toggle:", 0) == 0) {
    toggleFlag(hit->key, part[7], e.mods.ctrl, e.mods.shift);
    return;
  }
  if (part == "fake") {
    toggleFake(hit->key);
    return;
  }
  if (doubleClick && canRename(hit->key)) {
    if (onRenameRequest) {
      const std::string key = hit->key;
      std::string name = hit->name;
      onRenameRequest(key, name);
    }
    return;
  }
  click(hit->key, e.mods.ctrl, e.mods.shift);
  // objects and bones can be dragged onto another item to parent them
  if (mode == Mode::ViewLayer && (hit->kind == "obj" || hit->kind == "bone") && !e.mods.ctrl && !e.mods.shift) {
    m_drag = ItemDrag();
    m_drag.on = true;
    m_drag.key = hit->key;
    m_drag.x0 = e.x;
    m_drag.y0 = e.y;
  }
}

bool Outliner::mouseMove(const MouseEvent& e)
{
  if (m_drag.on) {
    if (std::abs(e.y - m_drag.y0) > 4 || std::abs(e.x - m_drag.x0) > 4) m_drag.moved = true;
    std::string target;
    if (m_drag.moved)
      for (const OutlinerRow& r : rows())
        if (e.y >= r.y && e.y < r.y + kRowH && r.key != m_drag.key && canParent(m_drag.key, r.key)) target = r.key;
    const bool redraw = target != m_drag.target || m_drag.moved;
    m_drag.target = target;
    return redraw;
  }
  if (!m_box.on) return false;
  m_box.x1 = e.x;
  m_box.y1 = e.y;
  if (std::abs(m_box.y1 - m_box.y0) > 3 || std::abs(m_box.x1 - m_box.x0) > 3) m_box.moved = true;
  return true;
}

void Outliner::mouseUp(const MouseEvent& e)
{
  if (m_drag.on) {
    const ItemDrag d = m_drag;
    m_drag = ItemDrag();
    if (d.moved && !d.target.empty()) parentTo(d.key, d.target);
    return;
  }
  if (!m_box.on) return;
  m_box.x1 = e.x;
  m_box.y1 = e.y;
  const Box b = m_box;
  m_box = Box();
  if (b.moved)
    boxSelect(int(b.y0), int(b.y1), b.add, false);
  else if (!b.add)
    click("", false, false);
}

bool Outliner::boxing(int& x0, int& y0, int& x1, int& y1) const
{
  if (!m_box.on || !m_box.moved) return false;
  x0 = int(std::min(m_box.x0, m_box.x1));
  y0 = int(std::min(m_box.y0, m_box.y1));
  x1 = int(std::max(m_box.x0, m_box.x1));
  y1 = int(std::max(m_box.y0, m_box.y1));
  return true;
}

void Outliner::wheel(double dy)
{
  const int total = contentHeight();
  m_scroll = std::max(0, std::min(std::max(0, total - m_h), m_scroll + int(std::lround(dy * kRowH * 3))));
}

bool Outliner::keyDown(const KeyEvent& e)
{
  const std::string& k = e.key;
  const bool ctrl = e.mods.ctrl, shift = e.mods.shift, alt = e.mods.alt;
  if (k == "escape" && m_box.on) m_box = Box();
  else if (k == "a" && alt) selectAll(false);
  else if (k == "a" && !ctrl) selectAll(true);
  else if (k == "up") walk(-1, shift);
  else if (k == "down") walk(1, shift);
  else if (k == "left") walkSide(false, shift);
  else if (k == "right") walkSide(true, shift);
  else if (k == "+" || (k == "=" && !e.numpad)) level(1);
  else if (k == "-") level(-1);
  else if (k == ".") showActive();
  else if (k == "home") showHierarchy();
  else if (k == "f2") {
    if (canRename(m_active) && onRenameRequest) {
      build();
      const int n = find(m_active);
      onRenameRequest(m_active, n >= 0 ? m_nodes[n].name : "");
    }
  }
  else if (k == "x" || k == "delete") remove("");
  else if (k == "h" && alt) unhideAll();
  else if (k == "h") hide();
  else
    return false;
  return true;
}

// ===== the context menu =====

std::vector<MenuEntry> Outliner::contextMenu() const
{
  std::vector<MenuEntry> out;
  auto e = [&](const std::string& id, const std::string& text, const std::string& sc = "", bool on = true) {
    MenuEntry m;
    m.id = id;
    m.text = text;
    m.shortcut = sc;
    m.enabled = on;
    out.push_back(m);
  };
  auto sep = [&] { out.push_back(MenuEntry()); };
  const std::string k = kindOf(m_ctxKey);
  if (k == "obj" || k == "mesh") {
    e("ol:rename", "Rename", "F2");
    e("ol:delete", "Delete", "X");
    sep();
    e("ol:hide", "Hide", "H");
    e("ol:unhide", "Show All", "Alt+H");
  }
  else if (k == "cam" || k == "camdata") {
    e("ol:activecam", "Set Active Camera");
    e("ol:rename", "Rename", "F2");
    e("ol:delete", "Delete", "X");
  }
  else if (k == "dead") {
    e("ol:rename", "Rename", "F2");
    e("ol:purge", "Purge Unused Data", "");
  }
  else if (k == "bone" || k == "expr") {
    e("ol:rename", "Rename", "F2");
    e("ol:delete", "Delete", "X");
    if (k == "bone") e("ol:clearparent", "Clear Parent");
  }
  else if (k == "action") {
    e("ol:settrack", "Set Active Track");
    e("ol:fake", "Fake User (keep when unused)");
    e("ol:rename", "Rename", "F2");
    e("ol:delete", "Delete", "X");
  }
  if (k == "obj") e("ol:clearparent", "Clear Parent");
  if (!out.empty()) sep();
  e("ol:expand", "Expand One Level", "Numpad +");
  e("ol:collapse", "Collapse One Level", "Numpad -");
  e("ol:hierarchy", "Show Hierarchy", "Home");
  e("ol:showactive", "Show Active", ".");
  if (mode == Mode::Orphan) {
    sep();
    e("ol:purge", "Purge Unused Data");
  }
  return out;
}

void Outliner::runAction(const std::string& id)
{
  const std::string key = m_ctxKey;
  if (id == "ol:rename") {
    if (canRename(key) && onRenameRequest) {
      build();
      const int n = find(key);
      onRenameRequest(key, n >= 0 ? m_nodes[n].name : "");
    }
  }
  else if (id == "ol:delete") remove(key);
  else if (id == "ol:hide") hide();
  else if (id == "ol:unhide") unhideAll();
  else if (id == "ol:activecam") setActiveCamera(key);
  else if (id == "ol:clearparent") parentTo(key, kindOf(key) == "bone" ? "arm" : "scene");
  else if (id == "ol:settrack") setTrack(key);
  else if (id == "ol:fake") toggleFake(key);
  else if (id == "ol:purge") purge();
  else if (id == "ol:expand") level(1);
  else if (id == "ol:collapse") level(-1);
  else if (id == "ol:hierarchy") showHierarchy();
  else if (id == "ol:showactive") showActive();
  else if (id.rfind("ol:mode:", 0) == 0) {
    Mode m;
    if (modeFromId(id.substr(8), m)) mode = m;
  }
}

} // namespace model3d
