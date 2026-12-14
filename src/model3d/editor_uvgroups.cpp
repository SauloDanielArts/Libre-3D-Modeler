// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// UV groups: stacked faces (one UV spot, so they paint the same pixels) and joined faces
// (laid out as one island, unfolded across the edges they share). Both are saved with the
// model and the pixel art unwrap keeps them; the Pixel Density panel lists them.

#include "model3d/editor.h"

#include "model3d/serialize.h"
#include "model3d/uv.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace model3d {

namespace {

int groupOf(const Face& f, bool join) { return join ? f.join : f.stack; }
int& groupRef(Face& f, bool join) { return join ? f.join : f.stack; }

// the groups of one kind: id -> faces
std::map<int, std::vector<int>> groupsOf(const Mesh& m, bool join)
{
  std::map<int, std::vector<int>> out;
  for (int fi = 0; fi < int(m.faces.size()); ++fi)
    if (groupOf(m.faces[size_t(fi)], join) > 0) out[groupOf(m.faces[size_t(fi)], join)].push_back(fi);
  return out;
}

// numbers the groups again from 1; a stack of one face is no stack
void tidyGroups(Mesh& m)
{
  for (int kind = 0; kind < 2; ++kind) {
    const bool join = kind == 1;
    std::map<int, std::vector<int>> groups = groupsOf(m, join);
    int next = 0;
    for (auto& kv : groups) {
      const bool keep = join || kv.second.size() >= 2;
      const int id = keep ? ++next : 0;
      for (int fi : kv.second) groupRef(m.faces[size_t(fi)], join) = id;
    }
  }
}

int nextGroup(const Mesh& m, bool join)
{
  int n = 0;
  for (const Face& f : m.faces) n = std::max(n, groupOf(f, join));
  return n + 1;
}

} // anonymous namespace

int Editor::uvGroupCount(bool join) const
{
  return int(groupsOf(model(), join).size());
}

void Editor::uvGroupRows(std::vector<SideItem>& rows) const
{
  for (int kind = 0; kind < 2; ++kind) {
    const bool join = kind == 1;
    const std::map<int, std::vector<int>> groups = groupsOf(model(), join);
    SideItem head;
    head.kind = SideItem::Head;
    head.label = join ? "Joined Faces" : "Stacked Faces";
    rows.push_back(head);
    if (groups.empty()) {
      SideItem info;
      info.kind = SideItem::Info;
      info.label = join ? "None: Keep UVs Together (UV menu)" : "None: Stack UVs (UV menu)";
      rows.push_back(info);
      continue;
    }
    for (const auto& kv : groups) {
      SideItem it;
      it.kind = SideItem::Choice;
      it.id = std::string(join ? "pd.jg:" : "pd.sg:") + std::to_string(kv.first);
      it.label = std::string(join ? "Joined " : "Stacked ") + std::to_string(kv.first);
      it.value = std::to_string(kv.second.size()) + " faces";
      rows.push_back(it);
    }
    SideItem all;
    all.kind = SideItem::Button;
    all.id = join ? "pd.jgclear" : "pd.sgclear";
    all.label = join ? "Release All Joined Faces" : "Unstack All Faces";
    rows.push_back(all);
  }
}

std::vector<MenuEntry> Editor::uvGroupMenu(const std::string& menu) const
{
  // sg:<n> / jg:<n>: what to do with one group of the list
  std::vector<MenuEntry> list;
  const bool join = menu.compare(0, 3, "jg:") == 0;
  const std::string n = menu.substr(3);
  auto add = [&](const std::string& id, const std::string& text) {
    MenuEntry e;
    e.id = "side:pd." + id + ":" + n;
    e.text = text;
    e.enabled = !m_posed;
    list.push_back(e);
  };
  add(join ? "jgsel" : "sgsel", "Select Its Faces");
  add(join ? "jgadd" : "sgadd", "Add Its Faces to the Selection");
  add(join ? "jgdel" : "sgdel", join ? "Release (UVs Stay)" : "Unstack (UVs Stay)");
  return list;
}

bool Editor::uvGroupAction(const std::string& id)
{
  if (m_posed) {
    say("Leave Pose Mode to change the UVs");
    return true;
  }
  // a group of the list
  if (id == "sgclear" || id == "jgclear") {
    const bool join = id[0] == 'j';
    if (!uvGroupCount(join)) return true;
    for (Face& f : m_mesh.faces) groupRef(f, join) = 0;
    say(join ? "Released every group of joined faces (the UVs stay)" : "Unstacked every face (the UVs stay)");
    changed(join ? "Release All Joined Faces" : "Unstack All Faces");
    return true;
  }
  const std::size_t colon = id.find(':');
  if (colon != std::string::npos) {
    const std::string what = id.substr(0, colon);
    const int g = std::atoi(id.c_str() + colon + 1);
    const bool join = what[0] == 'j';
    std::set<int> faces;
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
      if (groupOf(m_mesh.faces[size_t(fi)], join) == g) faces.insert(fi);
    if (faces.empty()) return false;
    if (what == "sgdel" || what == "jgdel") {
      for (int fi : faces) groupRef(m_mesh.faces[size_t(fi)], join) = 0;
      tidyGroups(m_mesh);
      say(join ? "Released the joined faces (the UVs stay)" : "Unstacked the faces (the UVs stay)");
      changed(join ? "Release" : "Unstack UVs");
      return true;
    }
    if (what == "sgsel" || what == "jgsel" || what == "sgadd" || what == "jgadd") {
      if (m_objMode) {
        say("Select the faces in Edit Mode (Tab)");
        return true;
      }
      std::set<int> sel;
      if (what.size() == 5 && what.compare(2, 3, "add") == 0) sel = targetFaces();
      for (int fi : faces)
        if (isEditable(fi)) sel.insert(fi);
      if (m_mode != SelectMode::Face) m_mode = SelectMode::Face;
      selectFaces(sel);
      say("Selected " + std::to_string(sel.size()) + " face(s)");
      m_dirty = true;
      return true;
    }
    return false;
  }

  const std::set<int> sel = m_objMode ? std::set<int>() : targetFaces();
  const std::vector<int> faces(sel.begin(), sel.end());
  if (id == "uvstack") {
    if (faces.size() < 2) {
      say("Stack UVs: select two faces or more (Edit Mode)");
      return true;
    }
    // one group: the lowest of the groups they are in, or a new one
    int g = 0;
    std::set<int> old;
    for (int fi : faces)
      if (m_mesh.faces[size_t(fi)].stack > 0) old.insert(m_mesh.faces[size_t(fi)].stack);
    g = old.empty() ? nextGroup(m_mesh, false) : *old.begin();
    for (Face& f : m_mesh.faces)
      if (old.count(f.stack)) f.stack = g;
    for (int fi : faces) m_mesh.faces[size_t(fi)].stack = g;
    // the others go on the place of the first face of the group, at its density
    const int lead = stackLeader(m_mesh, faces[0]);
    double d = measureDensity(m_mesh, {lead});
    if (d <= 0) d = density();
    const Rect r = uvBounds({&m_mesh.faces[size_t(lead)]});
    int n = 0;
    for (int fi = 0; fi < int(m_mesh.faces.size()); ++fi)
      if (fi != lead && m_mesh.faces[size_t(fi)].stack == g) {
        layFlat(m_mesh, {fi}, d, r[0], r[1]);
        ++n;
      }
    tidyGroups(m_mesh);
    say("Stacked " + std::to_string(n + 1) + " faces: they paint the same pixels");
    changed("Stack UVs");
    return true;
  }
  if (id == "uvunstack" || id == "uvrelease") {
    const bool join = id == "uvrelease";
    int n = 0;
    for (int fi : faces)
      if (groupOf(m_mesh.faces[size_t(fi)], join) > 0) {
        groupRef(m_mesh.faces[size_t(fi)], join) = 0;
        ++n;
      }
    if (!n) {
      say(join ? "Release: the selected faces are not joined" : "Unstack UVs: the selected faces are not stacked");
      return true;
    }
    tidyGroups(m_mesh);
    say(std::string(join ? "Released " : "Unstacked ") + std::to_string(n) + " face(s) (the UVs stay)");
    changed(join ? "Release" : "Unstack UVs");
    return true;
  }
  if (id == "uvjoin") {
    if (faces.empty()) {
      say("Keep UVs Together: select faces (Edit Mode)");
      return true;
    }
    // one group per connected piece; with more faces, a face touching none of them is left out
    std::vector<std::vector<int>> pieces = facePieces(m_mesh, faces);
    if (faces.size() > 1)
      pieces.erase(std::remove_if(pieces.begin(), pieces.end(),
                                  [](const std::vector<int>& p) { return p.size() < 2; }),
                   pieces.end());
    if (pieces.empty()) {
      say("Keep UVs Together: the selected faces do not touch each other");
      return true;
    }
    std::vector<std::vector<UV>> oldUV;
    for (const Face& f : m_mesh.faces) oldUV.push_back(f.uv);
    int g = nextGroup(m_mesh, true), n = 0;
    for (const std::vector<int>& p : pieces) {
      std::vector<const Face*> fs;
      for (int fi : p) {
        m_mesh.faces[size_t(fi)].join = g;
        fs.push_back(&m_mesh.faces[size_t(fi)]);
      }
      // laid out where the piece was, at the density its UVs have (else the model's)
      const Rect r = uvBounds(fs);
      double d = measureDensity(m_mesh, p);
      if (d <= 0) d = density();
      layFlat(m_mesh, p, d, std::max(0.0, r[0]), std::max(0.0, r[1]));
      ++g;
      n += int(p.size());
    }
    tidyGroups(m_mesh);
    m_dirty = true;
    std::string text = serialize(m_mesh);
    m_saved = text;
    const int left = int(faces.size()) - n;
    say("Joined " + std::to_string(n) + " face(s) in " + std::to_string(pieces.size()) + " group(s)" +
        (left > 0 ? ", " + std::to_string(left) + " touching none left out" : std::string()));
    if (onCommit) {
      Commit c;
      c.text = std::move(text);
      c.label = "Keep UVs Together";
      c.remap = true;
      c.oldUV = std::move(oldUV);
      onCommit(c);
    }
    return true;
  }
  if (id == "uvsellinked") {
    if (faces.empty()) {
      say("Select Linked UV Faces: select faces (Edit Mode)");
      return true;
    }
    std::set<int> out;
    for (int fi : linkedUVFaces(m_mesh, faces))
      if (isEditable(fi)) out.insert(fi);
    const int added = int(out.size()) - int(faces.size());
    if (m_mode != SelectMode::Face) m_mode = SelectMode::Face;
    selectFaces(out);
    say("Selected " + std::to_string(std::max(0, added)) + " linked face(s)");
    m_dirty = true;
    return true;
  }
  return false;
}

} // namespace model3d
