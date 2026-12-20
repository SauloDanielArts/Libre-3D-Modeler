// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifndef MODEL3D_OUTLINER_H_INCLUDED
#define MODEL3D_OUTLINER_H_INCLUDED
#pragma once

// The Outliner: a tree of the scene (View Layer), of every data-block of the
// file (Data Blocks) or of the unused ones (Orphan Data). It selects, renames,
// deletes and hides the objects of an Editor. The host draws the rows with
// its own font and asks for names and menus; the layout and the input are
// here, so they are tested without a screen.

#include "model3d/editor.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace model3d {

struct OutlinerRow {
  std::string key;             // "obj:3", "mesh:3", "cam:1", "bone:2", "action:1", "expr:1", "cat:mesh"...
  std::string kind;            // scene obj mesh cam camdata arm bone action expr file cat image
  std::string icon;            // the icon to draw (the kind, or a category's)
  std::string name;            // categories: "Meshes (2)"
  int id = 0;
  int depth = 0;
  int y = 0;                   // top of the row, after the scroll
  bool hasKids = false, open = false;
  bool selected = false, active = false;
  bool dim = false;            // deleted or hidden
  int users = -1;              // Data Blocks / Orphan Data: the users (-1: none shown)
  bool toggles = false;        // objects, cameras and bones in View Layer: the eye, camera and arrow
  bool renderToggle = true;    // bones never render: no camera toggle
  bool hidden = false, noRender = false, noSelect = false;
  bool activeCamera = false;
  bool fakeable = false, fake = false;   // tracks: the fake user shield (kept when unused)
  bool drop = false;           // where a dragged item would be parented
};

class Outliner {
public:
  enum class Mode { ViewLayer, DataBlocks, Orphan };
  static constexpr int kRowH = 20, kIndent = 14, kArrowW = 12, kIconW = 18;
  static constexpr int kTogW = 20, kTogAllW = 180, kUsersW = 40;

  explicit Outliner(Editor& ed);

  Mode mode = Mode::ViewLayer;
  std::string search;          // only the matching items (and the ones above them)
  bool sync = true;            // the selection is the one of the 3D view
  std::string imageName = "Texture";   // the sprite (the Images data-block)

  static const char* modeId(Mode m);
  static const char* modeName(Mode m);
  static bool modeFromId(const std::string& id, Mode& m);

  void resize(int w, int h);
  int width() const { return m_w; }
  int height() const { return m_h; }

  // the rows shown (open items), with their place after the scroll
  std::vector<OutlinerRow> rows();
  int scroll() const { return m_scroll; }
  void setScroll(int y);
  int contentHeight();
  // the toggle columns shown at this width: 's' selectable, 'h' viewport, 'r' render
  std::vector<char> toggleKinds() const;
  int toggleCenter(char k) const;           // x of the column's centre, -1 if not shown
  int nameX(const OutlinerRow& r) const;    // where the name starts

  // ===== input (panel pixels) =====
  void mouseDown(const MouseEvent& e, bool doubleClick = false);
  bool mouseMove(const MouseEvent& e);      // true: draw again
  void mouseUp(const MouseEvent& e);
  void wheel(double dy);
  bool keyDown(const KeyEvent& e);
  bool boxing(int& x0, int& y0, int& x1, int& y1) const;   // the box being dragged

  // the host asks for the new name and calls rename()
  std::function<void(const std::string& key, const std::string& name)> onRenameRequest;
  // the host shows contextMenu() at (x, y) and calls runAction() with the choice
  std::function<void(double x, double y)> onContextMenu;
  std::vector<MenuEntry> contextMenu() const;
  void runAction(const std::string& id);

  // ===== operations =====
  void click(const std::string& key, bool ctrl, bool shift);   // "": empty space
  void selectAll(bool on);
  void boxSelect(int y0, int y1, bool add, bool sub);
  void walk(int d, bool extend);
  void walkSide(bool right, bool recursive);
  void setOpen(const std::string& key, bool on, bool recursive);
  void toggleOpen(const std::string& key, bool recursive);
  void level(int d);
  void showActive();
  void showHierarchy();
  bool canRename(const std::string& key);
  void rename(const std::string& key, const std::string& name);
  void remove(const std::string& key);                  // "": the selection
  void toggleFlag(const std::string& key, char k, bool ctrl, bool shift);
  void hide();
  void unhideAll();
  void setActiveCamera(const std::string& key);
  // makes the object / bone of key a child of target ("scene": no parent; "arm": a bone with
  // no parent bone, or an object child of the armature, which moves with it)
  bool parentTo(const std::string& key, const std::string& target);
  bool canParent(const std::string& key, const std::string& target);
  void toggleFake(const std::string& key);
  void setTrack(const std::string& key);
  int orphanCount();
  void purge();

  bool isSelected(const std::string& key);
  const std::string& activeKey() const { return m_active; }
  const std::string& message() const { return m_msg; }

private:
  struct Node {
    std::string key, kind, icon, name;
    int id = 0, obj = 0, users = -1;
    bool dead = false, activeCam = false, fake = false;
    int parent = -1;
    std::vector<int> kids;
  };
  // the selection being changed, applied by flush()
  struct Sel {
    std::set<int> objs;
    int activeObj = 0;
    bool changed = false;
    std::set<int> bones;
    int activeBone = 0;
    bool bonesChanged = false;
    int cam = 0;                    // the selected camera (it and objects exclude each other)
    bool camChanged = false;
    int light = 0;                  // the selected light (as the camera)
    bool lightChanged = false;
    bool arm = false;               // the armature (Object Mode)
    bool armChanged = false;
  };

  void build();
  int add(int parent, const std::string& key, const std::string& kind, const std::string& name);
  int find(const std::string& key) const;
  std::vector<int> flatten();
  void syncActive();
  bool nodeSel(int n);
  void setSel(int n, bool on);
  void deselectAll();
  void setActive(int n);
  void begin();
  void flush();
  void reveal(int index);
  void say(const std::string& s);
  std::string partAt(const OutlinerRow& r, double x) const;

  Editor& m_ed;
  int m_w = 240, m_h = 300;
  int m_scroll = 0;
  std::vector<Node> m_nodes;
  std::vector<int> m_depth;
  std::set<std::string> m_open{"scene", "file"};
  std::set<std::string> m_sel;      // items not kept by the 3D view
  std::string m_active;
  Sel m_s;
  std::string m_ctxKey;
  std::string m_msg;
  struct Box {
    bool on = false, moved = false, add = false, sub = false;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  } m_box;
  struct ItemDrag {
    bool on = false, moved = false;
    std::string key, target;
    double x0 = 0, y0 = 0;
  } m_drag;
};

} // namespace model3d

#endif
