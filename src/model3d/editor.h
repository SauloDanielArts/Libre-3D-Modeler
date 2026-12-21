// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// The 3D editor without a user interface: the model being edited, the view,
// the selection, the modeling operations and the mouse / keyboard handling.
// The program's widget feeds it events and shows what paint() draws, so all
// of it can be tested without a screen.

#include "model3d/anim.h"
#include "model3d/light.h"
#include "model3d/audio.h"
#include "model3d/mesh.h"
#include "model3d/tools.h"
#include "model3d/ops.h"
#include "model3d/orientation.h"
#include "model3d/primitives.h"
#include "model3d/render.h"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace model3d {

class Canvas;

// ===== the orbit view =====

struct OrbitView {
  double yaw = 0.65, pitch = 0.5, dist = 4.2;
  double lens = 50, clipStart = 0.02, clipEnd = 1000;
  Vec3 target{{0, 0, 0}};
  bool ortho = false;
  bool autoOrtho = false;       // switched to orthographic by a numpad view
  std::string name;             // "Front", "Top"... while looking along an axis
  // Camera View: the camera's roll and shift, and its frame (camZoom of the view height)
  double roll = 0, shiftX = 0, shiftY = 0;
  bool hasCamZoom = false;
  double camZoom = 1, camAspect = 0;
  // smooth turn to a named view
  bool turning = false;
  double turnYaw0 = 0, turnPitch0 = 0, turnDYaw = 0, turnYaw = 0, turnPitch = 0;
  int turnStep = 0;

  ViewParams params() const;
};

// ===== input =====

enum class Button { None, Left, Middle, Right };

struct Mods {
  bool shift = false, ctrl = false, alt = false;
};

struct MouseEvent {
  double x = 0, y = 0;          // in view pixels
  Button button = Button::None;
  Mods mods;
  bool pen = false;             // a stylus: it hovers, so a grab moves only while it touches
};

// Keys by name: one lowercase character ("a", "1", "[", "+"...) or
// "escape", "enter", "tab", "delete", "backspace", "home", "left", "right",
// "up", "down". numpad is set for the keys of the numeric keypad.
struct KeyEvent {
  std::string key;
  bool numpad = false;
  Mods mods;
};

// What the left button does: the active tool of the program.
constexpr const char* kPoseOnlyKeys = "Keyframes are inserted only in Pose Mode (Ctrl+Tab)";

enum class ToolAction { Model, Paint, Erase, Fill, Pick, Pan, Zoom };

enum class SelectMode { Vertex, Edge, Face };
// the sizes of render the screens on the market use (menu "outres")
struct ResolutionPreset {
  const char* group;
  const char* name;
  int w, h;
};
const std::vector<ResolutionPreset>& resolutionPresets();
std::string resolutionName(int w, int h);   // "Full HD 1080p", or "" for a size of its own

// the Edit Mode tools that follow the mouse until a click (Esc / right click: cancel)
enum class MeshTool { None, Inset, Bevel, Smooth, Shrink, EdgeSlide, VertexSlide, Knife, ExtrudeNormals };
enum class GizmoMode { Move, Rotate, Scale, All, Off };
enum class PivotMode { Selection, Origin, Cursor };

// a button of the bar at the top of the view (and of the gizmo bar at the left)
struct HeaderItem {
  std::string id;               // "mode", "vertex", "add", "snap", "gz_move"...
  int x = 0, y = 0, w = 0, h = 0;
  std::string text;             // "" = drawn as an icon
  bool on = false;              // pressed
  bool menu = false;            // opens a menu (menuItems(id))
  bool entry = false;           // asks for a number (numberAction(id, value))
  bool stepper = false;         // arrows at both ends: runAction(id + ":prev" / ":next")
  std::string tip;              // shown when the mouse rests on it: "Name (shortcut)\nwhat it does"
};

// a pixel of the texture (and the face it was found on, -1 = none)
struct Texel {
  int x = 0, y = 0, face = -1;
};

// what the host has to paint (the editor finds the texels, the host owns the image)
struct PaintEvent {
  enum Kind { Begin, Stamp, End, Fill, Pick, Copy } kind = Stamp;
  bool secondary = false;           // right button: the background color
  bool atlas = false;               // Begin / Fill: on an expression's faces (its shared drawings)
  int mat = 0;                      // Begin / Fill: the material of the face painted (0: none)
  // Stamp: where to stamp the brush. Fill: where to start a flood fill inside
  // the UVs of the texel's face (face -2: no face, the whole texture), or the
  // texels to fill one by one (face -1: the selected faces)
  std::vector<Texel> texels;
  uint32_t color = 0;               // Pick: the color under the mouse (0 = transparent)
  // Copy: the w x h texels at texels[0] (top-left) go to the top-left of each other texel
  // (an expression's drawing copied to its other cells; never a texture key)
  int w = 0, h = 0;
};

// a row of the sidebar (N): the editor lays it out, the host draws it
struct SideItem {
  enum Kind { Tab, Head, Info, Number, Toggle, Choice, Button, Text, Handle, Cells, Slider, MatRow } kind = Head;
  std::string id;               // what it edits (sideValue / sideSet...)
  int index = -1;               // X / Y / Z of a vector (0, 1, 2)
  int x = 0, y = 0, w = 0, h = 0;
  std::string label, value;
  bool on = false;              // a toggle that is on, the current tab
  // Cells: a row of the expression picker, cells index .. index + count - 1 (current: shown now)
  int count = 0, current = 0;
  // Slider: a bar from lo to hi filled up to val (a click or a drag on it sets the value there)
  double lo = 0, hi = 1, val = 0;
  std::string tip;              // shown in a popup under the mouse: a title line, then help lines
  // MatRow: a material of the list (index: its number; on: the active one; current: 1 when the
  // selection uses it; value: what uses it; sub: its layer and art frames)
  std::string sub;
};

// an entry of a menu of the bar
struct MenuEntry {
  std::string id;               // the action (runAction); "" = a separator
  std::string text;
  std::string shortcut;
  bool checked = false;
  bool enabled = true;
};

// ===== the editor =====

class Editor {
public:
  Editor();

  // --- the model and its texture ---
  void setModelText(const std::string& text);    // replaces the model (keeps the view)
  std::string modelText() const;
  const Mesh& mesh() const { return m_mesh; }
  Mesh& mesh() { return m_mesh; }
  // the texture: the sprite flattened at the current frame (RGBA, red in the low byte)
  void setTexture(std::vector<uint32_t> pixels, int w, int h);
  // what UV Editing shows instead of the texture (one layer of it, same size); empty: the texture
  void setUvTexture(std::vector<uint32_t> pixels);
  // the base color texture of each material (index = material - 1): the pixels of its layer
  // (the sprite's size) or of its own sprite (its size); empty: the material has none
  struct MaterialTexture {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    bool operator==(const MaterialTexture& o) const { return w == o.w && h == o.h && px == o.px; }
    bool operator!=(const MaterialTexture& o) const { return !(*this == o); }
  };
  void setMaterialTextures(std::vector<MaterialTexture> textures);
  void setMaterialTextures(std::vector<std::vector<uint32_t>> textures);   // all the sprite's size
  void setMatTexel(int mat, int x, int y, uint32_t rgba);   // a painted texel of material mat (1-based)
  // the color of texel x, y of a face: its material's texture, else the sprite
  uint32_t texelColor(int face, int x, int y) const;
  // UV Editing's image: the active material's texture (nullptr: none, w x h the sprite's)
  const uint32_t* uvImage(int& w, int& h) const;
  // a face whose texture can be painted: it has a material with a texture (the default
  // material, of the faces without one, is a gray that is not painted)
  bool paintableFace(int face) const;
  // the size of the texture a face shows (its material's own sprite, else the sprite's)
  std::pair<int, int> faceTexSize(int face) const;
  // the textures for the renderer (one per material)
  std::vector<Texture> materialTextures(const std::vector<MaterialTexture>& textures) const;
  int textureWidth() const { return m_tw; }
  int textureHeight() const { return m_th; }

  // A finished change: the host stores text in the document as one undoable
  // step named label. When remap is set the UVs of all the faces changed
  // (Auto UV): the host also moves the texture pixels of each face from
  // oldUV[face] to its new UVs (see remapTexture) in the same step.
  struct Commit {
    std::string text, label;
    bool remap = false;
    std::vector<std::vector<UV>> oldUV;
    int canvasW = 0, canvasH = 0;   // the sprite grows to this size first (0: as it is)
    // materials' own texture sprites that grow first (key -> width, height)
    std::map<std::string, std::pair<int, int>> spriteSizes;
    // new materials' own texture sprites, made with the change (key -> "" for a new one
    // in the material's base color, or the key of the sprite it copies)
    std::map<std::string, std::string> newSprites;
    // the sound files of the audio timeline made or removed with the change (key -> bytes, "" removed)
    std::map<std::string, std::string> sounds;
  };
  std::function<void(const Commit&)> onCommit;

  // --- the view on screen ---
  void resize(int w, int h);
  int width() const { return m_w; }
  int height() const { return m_h; }
  void setPixelSize(int px);                     // render scale (2 = chunky pixels)
  int pixelSize() const { return m_px; }
  OrbitView& view() { return m_view; }
  const OrbitView& view() const { return m_view; }
  RenderCamera camera() const;                   // the camera at full resolution
  bool toScreen(const Vec3& p, double& x, double& y, double* iz = nullptr) const;
  void rayAt(double x, double y, Vec3& origin, Vec3& dir) const;
  bool stepViewTurn();                           // one step of a numpad view turn; false when done
  void setNamedView(const std::string& name, double yaw, double pitch);
  void frameSelection();

  // --- drawing ---
  // Draws the view into pixels (w * h, RGBA with red in the low byte).
  void paint(std::vector<uint32_t>& pixels);
  int antsPhase = 0;                             // marching ants offset

  // --- state ---
  bool objectMode() const { return m_objMode; }
  void setObjectMode(bool on);
  SelectMode selectMode() const { return m_mode; }
  void setSelectMode(SelectMode mode);
  const std::set<int>& selectedVerts() const { return m_selV; }
  const std::set<int>& selectedFaces() const { return m_selF; }
  const std::set<int>& selectedObjects() const { return m_selObj; }
  int activeObject() const { return m_activeObj; }
  // ===== animation (editor_anim.cpp) =====
  enum class AnimMode { None, Pose, Bones, Weight };
  AnimMode animMode() const { return m_animMode; }
  void setAnimMode(AnimMode m);
  const Mesh& model() const { return m_posed ? m_rest : m_mesh; }   // the rest model (what is saved)
  int frame() const { return m_frame; }
  int frameCount() const;                        // the model's own frames, or the track's length
  void setFrame(int f);                          // the host shows frame f (1-based)
  // the active frame of a material's own sprite becomes its art key at this 3D frame
  void keyArtFrameFromSprite(int mat, int spriteFrame);
  void goFrame(int f);                           // asks the host (onFrame) to show frame f
  std::function<void(int)> onFrame;
  int spriteFrames = 1;                          // set by the host
  bool playing = false;                          // the host plays the frames while on
  void togglePlay();                             // Play / Pause; playing turns Pose Mode on
  bool autoKey = false;
  // keyframes are captured only in Pose Mode: elsewhere an edit must not change the animation
  bool keyingOn() const { return autoKey && m_animMode == AnimMode::Pose; }
  bool autoArtKey = true;                        // a sprite's active frame keys the 3D timeline
  bool timelineShown = true;
  int boneDisplay = 0;                           // 0 octahedral, 1 stick, 2 b-bone, 3 envelope, 4 wire
  bool boneNames = false, boneWire = false;
  double weightValue = 1, weightRadius = 24;
  static constexpr double kBrushMin = 2, kBrushMax = 300;   // the weight brush radius, in pixels
  int activeSlot = 1;                            // the expression shown in the Anim tab
  bool autoIK = true;                            // G on a bone moves its chain (Pose Mode)
  int autoIKLen = 0;                             // bones in the chain, 0 = the connected ones
  int autoIKPlane = 0;                           // 0 3D, 1 X, 2 Y, 3 Z (normal of the 2D plane)
  const std::set<int>& selectedBones() const { return m_selBones; }
  // the eye and the arrow of the Outliner (H in Pose Mode hides too)
  bool boneFlag(int i, ObjFlag f) const;
  bool boneHidden(int i) const { return boneFlag(i, kHidden); }
  bool bonePickable(int i) const { return !boneFlag(i, kHidden) && !boneFlag(i, kNoSelect); }
  void setBonesFlag(const std::vector<int>& bones, ObjFlag f, bool on);
  int activeBone() const { return m_activeBone; }
  void selectBones(const std::set<int>& bones, int active);
  const AnimOverrides& overrides() const { return m_ov; }
  void insertKeys();                             // I (in the Material tab with nothing selected: the art frame)
  void insertPoseKeys();                         // keyframes of the pose, never diverted to art keys
  void keyPaintedObject(int obj);                // Auto Keying: a keyframe once a paint ends
  // expressions (PS1 style): shows cell c of the active one from this frame on (a step key),
  // in Pose Mode, where the animation is seen
  void pickCell(int c);
  // copies the drawing of cell `from` of an expression onto the cells `to` (a Copy paint
  // event: the host changes the texture); onlyEmpty skips the cells that have a drawing.
  // Returns how many cells were copied
  int copyCellDrawing(int slot, int from, const std::vector<int>& to, bool onlyEmpty);
  const MaterialTexture* slotTexture(int slot, int* matOut) const;   // the texture its faces show
  // the keys of the timeline: a click selects the keys of a frame (Shift adds / removes), a drag
  // moves the selected ones, Ctrl+C / Ctrl+V copy them and paste them at the current frame,
  // Delete / X (over the timeline) deletes them; all the rows shown (objects, bones, IK,
  // expressions, visibility) go together
  const std::set<int>& selectedKeyFrames() const { return m_keySel; }
  void selectKeyFrames(const std::set<int>& frames);
  bool moveKeyFrames(const std::set<int>& frames, int delta);
  bool copyKeys();                               // the selected frames (or the current one)
  bool pasteKeys();                              // at the current frame
  bool deleteSelectedKeys();
  bool hasCopiedKeys() const { return !m_keyClip.a.empty() || !m_keyClip.s.empty(); }
  // the frames with a keyframe in the timeline: of the selection (everything when nothing is
  // selected), with its expressions and visibility
  std::vector<int> keyFramesShown() const;
  // the expressions and the objects whose visibility keys go with the keys shown: those of the
  // listed objects (all when nothing is selected) and the active expression in the Face tab
  void stepKeyOwners(std::set<int>& slots, std::set<int>& visObjs) const;

  // the expression picker: the box of thumbnail j (0..) of a Cells row, the cell under a point
  // (0: none) and a thumbnail of a cell (w x h RGBA, the texture region of the faces at that cell)
  void cellBox(const SideItem& it, int j, int& x, int& y, int& w, int& h) const;
  int cellAt(const SideItem& it, int x, int y) const;
  bool cellThumbnail(int slot, int cell, int w, int h, std::vector<uint32_t>& out) const;
  void deleteKeys();                             // Alt+I
  void clearPose(int which);                     // Alt+G / Alt+R / Alt+S: 0 loc, 1 rot, 2 scale
  void parentObjects(bool clear);                // Ctrl+P / Alt+P (objects)
  void parentBones(bool clear);                  // Ctrl+P / Alt+P (Bone Edit)
  int addBoneAtCursor();                         // a new armature: a root bone at the 3D cursor
  int addBoneToActive();                         // a bone on the tail of the active one (or at the cursor)
  void deleteSelectedBones();
  // every bone of the armature selected (not the hidden ones), and nothing else; from Object
  // or Edit Mode it goes to Pose Mode first. Returns how many
  int selectAllBones();
  void autoWeightsOfSelection();
  void parentRigid();                            // the selected objects follow the active bone, unblended
  void keyVisibility(bool show);                 // H / Alt+H in Pose Mode: from the current frame
  // layers of a texture sprite whose eye changed in its tab (name, shown): a key at the
  // current frame in each material that uses the sprite
  void keyMaterialLayers(const std::string& spriteKey, const std::vector<std::pair<std::string, bool>>& flips, int frame = -1);
  void clearWeightsOfSelection();
  bool startPose(int kind);                      // 0 grab, 1 rotate, 2 scale (Pose Mode)
  bool startJointMove(bool extrude, int op = 0); // G / E in Bone Edit (op: 0 move, 1 rotate, 2 scale)
  void parentBonesTo(bool connected);            // Ctrl+P in Bone Edit: keep offset / connected
  void parentObjectsToArmature(bool weights);    // Ctrl+P > Armature Deform (automatic weights / empty)
  // a menu the editor asks the host to open at the mouse (Ctrl+P...); the host clears it
  std::string pendingMenu;
  // the host adds ("new") or removes ("remove") a frame of the sprite at the current one;
  // true when it did: the keyframes after it move with the frames
  std::function<bool(const std::string&)> onFrameCommand;
  void shiftFrames(int at, int delta);
  // the frame rate of the animation (frames per second): the host reads it from the
  // sprite's frame durations and sets them (onFps)
  int fps = 12;
  std::function<void(int)> onFps;
  // "import" / "export": the program asks for the file
  std::function<void(const std::string&)> onFile;
  // adds the objects of another model (imported), selected, with its bones (after the
  // model's), weights and actions; returns how many objects (bonesAdded: how many bones)
  int appendModel(const Mesh& add, int* bonesAdded = nullptr);
  void setFps(int f);           // keys after frame at move by delta (-1: at's go)
  int tlScroll = 0;                              // the first frame shown on the timeline - 1
  int timelineFrameW() const;                    // the width of a frame on the timeline (fixed)
  static constexpr int kTimelineH = 36;
  static constexpr int kFootH = 0;      // below the timeline (the status is in the program's status bar)
  static constexpr int kTlFrameW = 11;  // a frame of the timeline (scaled)
  static constexpr int kTlTopH = 18; // the timeline's row of buttons
  int timelineH() const;                         // 0 when hidden (with the Graph Editor when shown)
  // the Audio panel: the tracks of the audio timeline, above the timeline (editor_audio.cpp)
  bool audioShown = false;
  double playPos = 0;                            // where the sound plays, in frames (the host sets it)
  static constexpr int kAudioHeadH = 22, kTrackH = 26, kAudioRows = 6;
  int audioH() const;                            // 0 when hidden
  std::function<const std::string*(const std::string& key)> soundBytes;   // the document's sound files
  std::function<void()> onImportSound;           // the host asks for a sound file, then calls importSound
  std::function<void()> onExportAudio;           // the host asks where to write audioMix
  bool importSound(const std::string& name, const std::string& bytes);
  std::shared_ptr<const Pcm> soundPcm(const std::string& key) const;
  PcmLookup pcmLookup() const;
  bool hasAudio() const;                         // a clip is heard
  std::vector<float> audioMix(double seconds) const;
  int selectedClip() const { return m_selClip; }
  void selectClip(int clip) { m_selClip = clip; }
  bool splitClip(int clip, int frame);
  void deleteClip(int clip);
  void duplicateClip(int clip);
  std::vector<HeaderItem> audioItems() const;    // the buttons of the Audio panel
  double frameX(double f) const;                 // the screen x of a (fractional) frame of the timeline
  // the Graph Editor: the curves of the active object / bone, above the timeline
  bool graphShown = false;
  std::array<bool, 9> graphChannels{{true, true, true, false, false, false, false, false, false}};
  int graphH() const;
  struct GraphKey { bool bone = false; int owner = 0, frame = 0, channel = -1; };
  const GraphKey& graphSelection() const { return m_gsel; }
  bool graphOwner(bool& bone, int& id) const;    // whose curves are shown
  void repose();                                 // the pose again (after a change of the rest model)

  // ===== cameras (editor_camera.cpp) =====
  int selectedCamera() const { return m_selCam; }
  void selectCamera(int i);                      // 1-based, 0 = none (clears the object selection)
  // the armature as an object (Object Mode): selected, it moves, turns and scales with G/R/S and the gizmo
  bool armatureSelected() const { return m_selArm; }
  void selectArmature(bool on);
  int cameraView() const { return m_camView; }   // the camera looked through, 0 = none
  bool lockCamera = false;                       // Lock Camera to View: navigating moves the camera
  double passepartout = 0.5;                     // darkness outside the camera frame
  void toggleCameraView();                       // Numpad 0

  // ===== lights (editor_light.cpp) =====
  bool renderedView = false;                     // the viewport shows the scene's lights (Shift+Z)
  int selectedLight() const { return m_selLight; }
  void selectLight(int i);                       // 1-based, 0 = none (clears the object selection)
  int addLight(int type);                        // LightType, at the 3D cursor; returns its number
  void deleteLight(int i);
  bool lightFlag(int i, ObjFlag f) const;
  void setLightFlag(int i, ObjFlag f, bool on);
  void enterCameraView(int i);
  void exitCameraView(bool restore);
  void setActiveCameraSelected();                // Ctrl+Numpad 0
  void alignCameraToView();                      // Ctrl+Alt+Numpad 0
  int addCamera(const std::string& name = "Camera");   // aligned to the view
  void deleteCamera(int i);
  void cameraInsertKey();                        // I with a camera selected
  void cameraDeleteKey();                        // Alt+I
  bool startCameraTransform(int kind);           // G / R / S: 0 move, 1 rotate, 2 display size
  void startRenderRegion();                      // Ctrl+B
  void clearRenderRegion();                      // Ctrl+Alt+B
  bool renderRegion(std::array<double, 4>& r) const;   // x0 y0 x1 y1 in 0..1, the one that applies now
  int renderCameraIndex() const;                 // Camera View, else the active camera, 0 = the view
  // what the render camera sees at frame f (current: as things are now) in w x h pixels
  // (RGBA, 0 = transparent); the region applies, cropped or not
  // maxW / maxH > 0: smaller, to fit (a preview); the shape stays
  // matTex: the materials' textures at frame f (nullptr: the ones the view shows)
  std::vector<uint32_t> renderFrame(int f, bool current, const Texture* tex, int& w, int& h, int maxW = 0,
                                    int maxH = 0, const std::vector<Texture>* matTex = nullptr) const;
  void cameraFrameRect(double& x, double& y, double& w, double& h) const;   // Camera View: the frame
  // the frames with a key of anything (objects, bones, visibility, expressions, the render camera)
  // Turntable: frame idx of count around the model (the view orbit, ignored render camera)
std::vector<uint32_t> renderTurntableFrame(int idx, int count, const Texture* tex, int& w, int& h,
                                           const std::vector<Texture>* matTex = nullptr) const;
std::vector<int> renderKeyFrames() const;
  // the camera that renders, its name ("" = the 3D view)
  std::string renderCameraName() const;
  // the host renders into a new sprite: "image", "animation" or "keyframes"
  std::function<void(const std::string& mode)> onRender;
  // how wide a text is in the host's font (the bars are laid out with it; empty: 6 px a letter)
  std::function<int(const std::string&)> textWidth;
  // the size of the interface (the host's gui scale): bars, buttons and rows grow with it
  int uiScale = 1;
  int ui(int v) const { return v * uiScale; }
  bool cameraPreviewShown = false;               // the host shows the Camera Preview panel

  // ===== objects (the Outliner) =====
  std::vector<int> objectIds() const;            // the objects with faces
  std::vector<int> deadObjectIds() const;        // names left by deleted objects
  std::vector<int> objectsHidden() const;
  std::string objectName(int id) const { return objName(id); }
  const std::set<int>& editObjects() const { return m_editObjs; }
  bool paintTarget(int face) const;              // painting may change this face (its object is selected)
  // Object Mode: the selected objects; Edit Mode: the objects being edited
  void selectObjects(const std::set<int>& objs, int active);
  void renameObject(int id, const std::string& name);   // made unique
  void deleteObjects(const std::set<int>& objs);
  bool objectFlag(int id, ObjFlag f) const { return objFlag(m_mesh, id, f); }
  void setObjectsFlag(const std::vector<int>& ids, ObjFlag f, bool on);
  // the eye, the camera and the arrow of a camera (1-based) in the Outliner
  bool cameraFlag(int i, ObjFlag f) const;
  void setCameraFlag(int i, ObjFlag f, bool on);
  void hideObjects(bool unselected);             // H / Shift+H in Object Mode
  void revealObjects();                          // Alt+H
  void hideElements(bool unselected);            // H / Shift+H in Edit Mode: faces, edges, vertices
  void revealElements();                         // Alt+H in Edit Mode (the revealed are selected)
  // any other change of the model, as one undo step
  void editModel(const std::function<void(Mesh&)>& fn, const std::string& label);
  void selectFaces(const std::set<int>& faces);
  void selectVerts(const std::set<int>& verts);
  std::set<int> selVerts() const;                // the vertices of the selection
  std::set<int> targetFaces() const;             // the faces of the selection
  bool dragging() const
  {
    return m_drag.type != DragType::None || m_ad.on || m_cd.on || m_aud.on || m_tool.kind != MeshTool::None;
  }
  MeshTool meshTool() const { return m_tool.kind; }
  bool startMeshTool(MeshTool kind, bool alt = false);   // alt: Bevel of vertices
  // one mesh tool at a time: ends Poly Build and a loop cut before another tool starts
  void endOtherTools();
  bool startRip(bool fill);                              // V / Alt+V
  bool extrudeVariant(const std::string& which);         // region, normals, individual, edges, verts
  bool polyBuild = false;   // Poly Build: a click by a border edge adds a face, Shift+click deletes one
  const std::string& message() const { return m_msg; }
  void say(const std::string& msg)
  {
    m_msg = msg;
    ++m_msgSerial;
  }
  int messageSerial() const { return m_msgSerial; }   // changes with each message (the host shows it)

  double grid = 0.25;                            // snapping and nudge step
  double pxPerUnit = 16;                         // texture pixels per model unit (new UVs) by default
  // the pixels per unit of new UVs: the model's own, or pxPerUnit
  double density() const { return model().density > 0 ? model().density : pxPerUnit; }
  // lays the selected faces (or all) flat at the density, keeping the painting; fit: the whole
  // model, the texture grown to the size it needs
  bool pixelArtUnwrap(bool fit);
  int sides = 8;                                 // of new round primitives
  double weldDist = 0.0001;                      // Merge by Distance threshold (model units)
  bool snap = true;                              // snap moves to the grid (Ctrl inverts)
  bool shading = true;
  bool xray = false;
  bool wireframe = false;
  bool faceOrientation = false;                  // overlay: normals' fronts blue, backs red
  bool checkerFloor = false;                     // the floor: a checkerboard instead of grid lines
  PivotMode pivot = PivotMode::Selection;
  Vec3 cursor3d{{0, 0, 0}};
  ToolAction tool = ToolAction::Model;
  // UV Editing's own canvas takes the painting tools (the program: false, it paints only in
  // UV Editing's Paint mode, with its 2D editor); the eyedropper always picks
  bool uvPaintAllowed = true;
  // the brush of the paint tools (set by the host): its pixels around the
  // stamped texel; drawn on the model under the mouse
  struct BrushShape {
    int x = 0, y = 0, w = 1, h = 1;
    bool round = false;
    bool operator==(const BrushShape& o) const
    {
      return x == o.x && y == o.y && w == o.w && h == o.h && round == o.round;
    }
  };
  BrushShape brushShape;
  GizmoMode gizmo = GizmoMode::Move;
  Orientation orientation = Orientation::Global;  // of the gizmo and the X / Y / Z keys
  Vec3 cursorRot{{0, 0, 0}};                      // of the 3D cursor (degrees, Euler X, Y, Z)
  void setOrientation(Orientation o);

  // mirror modeling: edits on one side are repeated on the other
  struct Mirror {
    int a = -1;                    // -1 off, 0 = X, 1 = Y (forward)
    bool z = false;                // Z (up)
    int last = 0;                  // the axis whose offset is shown: 0 X, 1 Y, 2 Z
    double off[3] = {0, 0, 0};     // where the planes are (model units)
    double merge = 0.01;           // snap mirrored pairs to the plane within this distance
    bool clip = false;             // vertices stop on the plane instead of crossing it
  } mirror;
  bool mirrorOn() const { return mirror.a >= 0 || mirror.z; }
  std::vector<MirrorPlane> mirrorPlanes() const;
  void mirrorClick(bool zButton);  // the X/Y button cycles X, Y, off; the Z button toggles
  void setMirrorOffset(double units);
  std::string mirrorOffsetText() const;
  Axes orientAxes(Orientation o) const;           // for the current selection
  void cycleGizmo();                             // T: move, rotate, scale, all, off
  void setGizmo(GizmoMode mode);
  // puts the 3D cursor on the surface under (x, y), or at its depth in the air
  void placeCursor(double x, double y, bool snapToGrid);
  const std::string& hotHandle() const { return m_gzHot; }

  // --- painting on the model (tool Paint / Erase / Fill / Pick) ---
  std::function<void(const PaintEvent&)> onPaint;
  // the Material tab: the sprite's layers (for textures), the program's foreground color
  // (abgr), a new texture layer for a material (1-based; false: not made) and the active
  // material changed (the host makes its texture layer the active layer)
  std::function<std::vector<std::string>()> layerNames;
  std::function<uint32_t()> fgColor;
  // the Effects tab: the names of the palettes the host has, and the colors (abgr) of one
  std::function<std::vector<std::string>()> paletteNames;
  std::function<std::vector<uint32_t>(const std::string&)> paletteColors;
  std::function<bool(int)> onNewTexture;
  std::function<void(int)> onMaterialPicked;
  // a material's own texture sprite (1-based material): "new", "edit" or "drop" it
  // (false: not done), and its number of frames (0: it has none)
  std::function<bool(int, const std::string&)> onMaterialSprite;
  std::function<int(int)> materialSpriteFrames;
  // a key for a new material's own texture sprite (none: new materials have no texture)
  std::function<std::string(const std::string& name)> newSpriteKey;
// asks the texture size for a new material (0x0 = the model's size); false = cancelled
std::function<bool(int& w, int& h)> onMaterialSize;
  // Texture Dilation of a material's texture sprite: its selected layer, or the whole texture on
  // a new layer at the bottom
  std::function<void(int mat, bool whole, int radius, int crop)> onDilate;
  int fillBleed = 0;        // texels a fill goes past the edge of its faces (0..16)
  int dilRadius = 64;       // how far the dilation reaches into the transparent texels
  int dilCrop = 0;          // painted texels this close to a transparent one are cleared first
  // a fill grown fillBleed texels past its faces, not over the other faces of the same texture
  std::vector<std::pair<int, int>> bleedFill(const std::vector<std::pair<int, int>>& pts,
                                             const std::set<int>& faces) const;
  int materialOwnFrames(int mat) const;          // the frames of its own sprite (0: none)
  int activeMaterial() const;                    // 1-based, 0 = the model has none
  // a picture of a material for its row: its texture (at the art frame shown) or its color
  bool materialThumbnail(int mat, int w, int h, std::vector<uint32_t>& out) const;
  // the sprite frame (1-based) a material's textures show at the frame the view is at
  int materialArtFrameNow(int mat) const;
  void setActiveMaterial(int mat);
  // the material most of the selection uses (Object Mode: the active object, else the selected
  // objects; Edit Mode: the selected faces), 0: none
  int selectionMaterial() const;
  // called often by the host: when the selection's material changes (another object or faces
  // selected, a material assigned) it becomes the active one, so the UV editor, the material's
  // sprite and the painting go to it. A material picked in the list stays until then. True: changed.
  bool followSelectionMaterial();
  std::optional<Texel> texelAt(double x, double y) const;      // the texel under the view pixel
  std::vector<Texel> mirrorTexels(double x, double y, const Texel& t) const;
  // the texels a fill started at t changes: the same color, inside the UV of its face
  std::vector<std::pair<int, int>> fillTexels(const std::function<uint32_t(int, int)>& get, const Texel& t) const;
  // every texel the UVs of the faces cover
  std::set<std::pair<int, int>> coverTexels(const std::set<int>& faces) const;
  void setTexel(int x, int y, uint32_t rgba);                  // a painted texel, shown at once
  void setUvTexel(int x, int y, uint32_t rgba);                // the same, on the layer UV Editing shows

  // --- the UV view: the same model shown over its texture (UV Editing) ---
  void uvResize(int w, int h);
  int uvWidth() const { return m_uv.w; }
  int uvHeight() const { return m_uv.h; }
  void uvPaint(std::vector<uint32_t>& pixels);
  // the UV edges in texture pixels (each once), for drawing them over a 2D editor;
  // sel: an edge of the selected faces
  struct UvWireEdge {
    double ax, ay, bx, by;
    bool sel;
  };
  std::vector<UvWireEdge> uvWire() const;
  bool uvMouseDown(const MouseEvent& ev);
  bool uvMouseMove(const MouseEvent& ev);
  bool uvMouseUp(const MouseEvent& ev);
  bool uvWheel(const MouseEvent& ev, double dx, double dy);
  bool uvKeyDown(const KeyEvent& ev);
  bool uvDragging() const { return m_uv.drag != UvDrag::None; }
  void uvFit();                                   // the whole texture in the view
  void uvToScreen(double u, double v, double& x, double& y) const;
  void screenToUV(double x, double y, double& u, double& v) const;
  double uvZoom() const { return m_uv.zoom; }
  // selected UV corners (face, corner) in vertex / edge mode
  const std::set<std::pair<int, int>>& uvSelection() const { return m_uv.sel; }

  // --- the sidebar (N): Item, Tool and View ---
  static constexpr int kSideW = 150;              // the sidebar with its tab strip
  static constexpr int kSideTabW = 30;           // the strip of tabs at its right
  static constexpr int kCellsPerRow = 3;         // thumbnails a row in the expression picker
  bool sideOpen = false;
  std::string sideTab = "item";
  int sideScroll = 0;
  std::vector<SideItem> sideItems() const;       // empty rows when closed (only the handle)
  bool sideContains(double x, double y) const;   // over the sidebar (or its handle)
  double sideValue(const std::string& id, int index) const;
  void sideSet(const std::string& id, int index, double value);
  std::string sideText(const std::string& id) const;
  void sideSetText(const std::string& id, const std::string& text);
  // dragging a number: the changes are one undo step
  void sideBeginEdit();
  void sideEndEdit();
  bool sidePoseSet(const std::string& id, int index, double value);   // Item loc/rot/scale in Pose Mode
  void keyCurrentState();   // Auto Keying: key the pose/camera beside a committed edit

  // --- the bar at the top of the view and its menus ---
  static constexpr int kHeaderH = 15;
  bool uvShown = false;                          // the host shows the UV view (its button is on)
  bool outlinerShown = false;                    // the host shows the Outliner
  std::vector<HeaderItem> headerItems(const std::function<int(const std::string&)>& textWidth) const;
  int headerBottom() const;   // where the bar ends (it has more rows in a narrow view)
  int headerH() const;        // the height of its rows
  // the buttons of the timeline's top row (empty when it is hidden): fold, play..., key, auto,
  // the frame, the track and the Graph Editor; drawn by the host like the bar's
  std::vector<HeaderItem> timelineItems() const;
  void timelineRange(int& first, int& shown) const;   // the frames the timeline shows
  // the gizmo where it is drawn: its center on screen and its axes (false: no gizmo)
  bool gizmoAt(double& x, double& y, Axes& axes) const;
  bool timelineAction(const std::string& id);
  std::vector<MenuEntry> menuItems(const std::string& menu) const;
  bool runAction(const std::string& id);         // a button or a menu entry; false if unknown
  double numberOf(const std::string& id) const;  // the value an entry button edits
  // the view options kept between sessions (grid, snap, gizmo, orientation...)
  std::map<std::string, std::string> settings() const;
  void applySettings(const std::map<std::string, std::string>& s);
  void numberAction(const std::string& id, double value);

  // --- input; each returns true when it was used ---
  bool mouseDown(const MouseEvent& ev);
  bool mouseMove(const MouseEvent& ev);
  bool mouseUp(const MouseEvent& ev);
  bool wheel(const MouseEvent& ev, double dx, double dy);
  // Touch: a pinch zooms by f, a slide of the fingers turns (orbit) or moves (pan) the view
  void touchZoom(double f);
  void touchSlide(double dx, double dy, bool pan);
  bool keyDown(const KeyEvent& ev);
  // Ctrl (without Alt) + a letter the 3D view has no use for: left to the program (Ctrl+S...)
  static bool isProgramShortcut(const KeyEvent& ev);

  // --- operations (as the keys run them) ---
  void addPrimitive(const std::string& kind);
  // the floating adjust panel after adding a primitive (Blender's operator panel):
  // active from the add until the model changes some other way
  bool primAdjustActive() const { return m_lastPrim.active; }
  Primitive primKind() const { return m_lastPrim.kind; }
  PrimitiveParams primParams() const { return m_lastPrim.params; }
  bool adjustPrimitive(const PrimitiveParams& params);
  void deactivatePrimAdjust() { m_lastPrim.active = false; }
  void opSelectAll();
  void opDeselect();
  void opDelete();
  void opExtrude();                              // extrude by one grid step
  void opDuplicate(bool inPlace);
  void opMerge();
  enum class MergeTarget { Center, Cursor, First, Last };
  void opMergeAt(MergeTarget target);
  void opCollapse();   // Blender's Collapse Edges and Faces
  void opFill();                                 // F: edge from 2 vertices, face from 3+
  void opFlip();
  void opRecalcNormals(bool outside);   // all faces point out of (or into) their part
  void opDoubleSided();
  void opShade(int how);   // 0 flat, 1 smooth, 2 Auto Smooth (objects)
  // adds a modifier to the active object; levels >= 0: a Subdivision with that level (Ctrl+1..3)
  bool addModifier(int kind, int levels = -1);
  void opWeld();
  void opRotate90(int sign);
  void opMirror();
  void opBisectMirror();   // cut at the mirror plane, remove the far side, fill the opening
  void opJoin();
  void opSeparate();
  void opLinked();
  // Alt+click: the edge loop (ring: the edge ring) at x, y; in Face select mode the face loop
  void selectLoopAt(double x, double y, bool ring, bool toggle);
  // the loops (rings) through the selected edges
  void opSelectLoops(bool ring);
  void opNudge(int dx, int dy);
  void opAutoUV(int gap = 1);                    // whole model over the whole texture (UVs only)
  void opUnwrap();
  void opProject();
  void opUV(int kind, double factor = 2);        // 0 rotate, 1 flip U, 2 flip V, 3 scale
  bool startGrab();
  bool startRotate();
  bool startScale();
  bool startExtrude();
  bool startLoopCut();
  void finishGrab(bool cancel);

  // last rendered buffer (picking)
  const RenderBuffer& buffer() const { return m_buf; }
  int pickFace(double x, double y) const;

private:
  enum class DragType { None, Orbit, Pan, Box, Move, Rotate, Scale, LoopCut, Paint };
  struct Moved { int v; Vec3 p; };
  struct Drag {
    DragType type = DragType::None;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool moved = false, started = false, grab = false, extrude = false, shift = false;
    double yaw = 0, pitch = 0;
    Vec3 target{{0, 0, 0}};
    Vec3 P0{{0, 0, 0}}, N{{0, 0, 0}}, center{{0, 0, 0}};
    std::optional<Vec3> axis;
    std::string axisKey;
    double px = 0, py = 0;           // pivot on screen
    std::vector<Moved> list;
    std::vector<std::pair<int, Vec3>> joints;   // the armature's joints moved with it: (bone-1)*2 + tail
    std::vector<std::pair<int, Vec3>> origins;  // the origins of the objects moved (object id)
    Mesh snap;                        // the model before the drag (cancel)
    std::set<int> selV, selF;         // the selection before the drag
    // click without moving: select just this
    std::set<int> clickOnlyV, clickOnlyF;
    bool clickOnly = false;
    bool cursorClick = false;         // Shift+right click: place the 3D cursor
    bool gizmo = false;               // dragging a gizmo handle
    std::string gizmoKey;
    std::optional<Vec3> gizmoCenter;  // rotate / scale keep their pivot
    std::optional<Axes> frame;        // the axes of the gizmo when the drag started
    std::string lockKey;              // X / Y / Z: the key and how many times it was pressed
    int lockStep = 0;
    bool secondary = false;           // painting with the right button
    std::optional<Texel> lastTexel;
    int paintObj = 0;                 // the object a paint stroke started on
    bool mirInit = false;             // the mirrored vertices of the moved ones
    std::vector<MirrorPair> mirPairs;
    std::vector<MirrorLock> mirLock;
    std::string opLabel;              // the step a move finishes (Rip, Extrude Edges...)
  };
  struct ToolState {
    MeshTool kind = MeshTool::None;
    Mesh base, work;                  // before the tool; what it works on (an extrusion)
    std::set<int> selV, selF;         // the selection before
    std::set<int> verts, faces;       // what it works on
    std::set<std::pair<int, int>> edges;
    std::vector<SlideRail> rails;
    std::vector<std::pair<int, Vec3>> dirs;      // extrude along normals: each vertex's way
    std::vector<std::array<double, 2>> points;   // the knife's line
    double x0 = 0, y0 = 0, px = 0, py = 0, r0 = 0, wpp = 1, amount = 0;
    int segments = 1;                 // bevel segments, smooth repeats
    bool individual = false, vertsMode = false, cutThrough = false;
    std::string label;
  };
  ToolState m_tool;
  bool m_penHold = false;           // a stylus touches during a grab or a mesh tool
  bool penGrab() const;
  void penGrabStart(double x, double y);
  void meshToolUpdate();
  void meshToolFinish(bool cancel);
  bool meshToolKey(const KeyEvent& ev);
  bool meshToolMouseDown(const MouseEvent& ev);
  bool meshToolWheel(double dy);
  void drawMeshTool(Canvas& cv) const;
  bool polyBuildClick(const MouseEvent& ev);
  void toolSelection(const ToolResult& r);
  struct GizmoAxis {
    Vec3 a{{1, 0, 0}};
    uint32_t col = 0;
    double dx = 0, dy = 0, vis = 0;
  };
  struct GizmoFrame {
    Vec3 c{{0, 0, 0}}, toCam{{0, 0, 1}};
    double x = 0, y = 0, wpp = 1;
    GizmoAxis axes[3];
  };
  enum class Handle { Free, UScale, Move, Scale, Plane, Rot, RotView };
  struct GizmoElement {
    Handle kind = Handle::Free;
    std::string key;
    int axis = -1;
    double len = 0, x = 0, y = 0;
    std::vector<std::array<double, 3>> pts;   // ring points: x, y, front (1/0)
  };
  struct NavBall {
    std::string name;
    int axis = 0, sign = 1;
    uint32_t col = 0;
    double x = 0, y = 0, depth = 0;
  };
  struct LoopCutState {
    bool active = false;
    bool sliding = false;
    int cuts = 1;
    std::optional<Ring> ring;
    std::vector<std::pair<Ring, int>> mirrorRings;   // mirrored rings cut too (sign = slide direction)
    Mesh snap;
    double x0 = 0, y0 = 0, dx = 0, dy = 0, d = 0;
    std::vector<int> newVerts, newEdges;
  };

  void changed(const std::string& label = "3D Model Edit");
  void commit(const std::string& label);
  std::map<std::string, std::string> m_newSprites;   // made with the next commit (see Commit)
  std::map<std::string, std::string> m_newSounds;    // made or removed with the next commit (see Commit)
  mutable std::map<std::string, std::shared_ptr<const Pcm>> m_pcm;   // decoded sounds
  int m_selClip = 0, m_selTrack = 0, m_selSound = 0;   // 1-based, 0 = none
  int m_audioScroll = 0;                             // the first track shown
  enum AudioTool { kAudSelect, kAudRazor, kAudSpacer, kAudRipple, kAudSlip };
  int m_audioTool = kAudSelect;                      // the tool of the Audio panel
  bool m_audioSnap = true;                           // clip edges snap to other clips and the current frame
  struct ClipDrag {
    bool on = false, moved = false;
    int kind = 0;                                    // 1 move, 2 the start, 3 the end, 4 spacer, 5 slip, 6 frames
    double x0 = 0, y0 = 0;
    int frame0 = 0, track = -1;                      // spacer: the frame clicked, the only track (-1 = all)
    bool ripple = false;                             // a trim moves the next clips of the track
    AudioClip orig;
    std::vector<AudioClip> all;                      // every clip before the drag
  } m_aud;
  void ensureRender();
  void updateSelectionForObjects();
  bool isEditable(int fi) const;
  std::set<int> editableVerts() const;
  // Edit Mode with some objects not edited or some faces hidden: only editableVerts() count
  bool limitVerts() const;
  std::set<int> facesOfObjects(const std::set<int>& objs) const;
  std::string objName(int id) const;
  Vec3 pivotOf(const std::set<int>& verts) const;
  bool armXform() const;                         // G/R/S also take the selected armature
  // Ctrl+P to the armature: the selected objects become its children (false: they stop being)
  int setArmatureChildren(bool on);
  // Edit Mode, Ctrl+G: "assign:<bone>" (100%), "remove:<bone>", "clear" for the selected vertices
  bool boneWeightAction(const std::string& what);
  // Object Mode: the selected objects' own axes turned (from `from`) with their rotation
  void turnObjectAxes(const std::map<int, std::array<Vec3, 3>>& from, const Vec3& axis, double angle);
  std::optional<Axes> objectAxes(int obj) const;   // an object's own axes (none: the world's)
  Vec3 xformPivot(const std::set<int>& verts) const;   // pivotOf, with the armature's joints
  void addArmJoints(Drag& d) const;
  // Object Mode, as in Blender: the children (and their children) of the selected objects
  // go with them; moveChildren does it at once (the origins of the selected too)
  std::set<int> childObjects() const;
  void moveChildren(const std::function<Vec3(const Vec3&)>& f, const std::set<int>& done);
  // the Item tab of a child: its parent (0: none), the parent's centre and axes
  int sideParent(Vec3* center = nullptr, Axes* axes = nullptr) const;
  void placeArmJoints(const Drag& d, const std::function<Vec3(const Vec3&)>& f);
  void axesOfView(Vec3& R, Vec3& U, Vec3& F) const;
  bool vertexVisible(const Vec3& p) const;
  std::set<int> hitTest(double x, double y, bool frontOnly) const;
  std::optional<int> pickVertex(double x, double y) const;
  bool pickEdge(double x, double y, int& a, int& b) const;
  void applyClickSelection(const std::set<int>& hit, bool shift);
  void boxSelect(double x0, double y0, double x1, double y1, bool shift);
  void startMove(double x, double y, bool grab, bool fromDepth);
  bool startXform(bool rotate);
  bool gizmoFrame(GizmoFrame& g) const;
  std::vector<GizmoElement> gizmoElements(const GizmoFrame& g) const;
  bool gizmoHit(double x, double y, GizmoElement& e, GizmoFrame& g) const;
  bool gizmoBegin(const MouseEvent& ev);
  void gizmoCancel();
  void drawGizmo(Canvas& cv) const;
  void drawCursor(Canvas& cv) const;
  void drawBrushCursor(Canvas& cv) const;   // the brush on the surface and a cross at the point
  std::vector<NavBall> navBalls(double& cx, double& cy) const;
  const NavBall* navHit(const std::vector<NavBall>& balls, double x, double y) const;
  void drawNav(Canvas& cv) const;
  std::string hotAt(double x, double y) const;
  Axes orientAxesOf(Orientation o, const Mesh& m) const;
  std::vector<Reflection> mirrorRefls() const;
  std::vector<std::pair<Reflection, std::set<int>>> mirrorFacesBy(const std::set<int>& fset) const;
  std::set<int> mirrorFacesOf(const std::set<int>& fset) const;
  void mirrorFollow(const std::vector<MovedVert>& moved, const std::set<int>* cands = nullptr);
  void mirrorDrag(Drag& d);
  void drawMirror(Canvas& cv) const;
  bool paintDown(const MouseEvent& ev);
  void paintTo(double x, double y);
  void stampAt(double x, double y, std::vector<Texel>& out);
  std::set<int> m_mirCands;      // after a duplicate in place: the mirrored copies
  bool m_sideEditing = false;
  bool m_keyingNow = false;        // inside a keyframe insert/delete: no Auto Keying hook
  bool m_sideNoKey = false;        // the number dragged is not animated: no Auto Keying at its end
  double m_sidePoseLastAng = 0;    // sidebar Pose rotation scrub: last field value
  double m_sidePoseLastScale = 1;  // sidebar Pose scale scrub: last field value
  std::vector<Vertex> m_sideSnap;  // the vertices when a number drag started
  std::map<int, std::array<Vec3, 3>> m_sideAxesSnap;   // and the objects' own axes
  std::map<int, AnimObj> m_sideObjSnap;                // and their origins
  std::string m_sideLabel;
  std::set<int> sideVerts() const;
  std::optional<Vec3> sideCenter(const std::set<int>& vs) const;
  void sideXform(const std::function<Vec3(const Vec3&)>& fn, const std::string& label);

  enum class UvDrag { None, Move, Box, Pan, Paint };
  struct UvMoved { int face, corner; UV uv; };
  struct UvState {
    int w = 0, h = 0;
    double zoom = 1, panX = 0, panY = 0;
    bool fitted = false;
    std::set<std::pair<int, int>> sel;
    UvDrag drag = UvDrag::None;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, lx = 0, ly = 0;
    double panX0 = 0, panY0 = 0;
    bool shift = false, started = false, secondary = false;
    std::vector<UvMoved> pts;
    Mesh snap;
    int clickOnlyFace = -1;
    std::optional<std::pair<int, int>> lastTexel;
  } m_uv;
  bool uvVisible(int fi) const;
  std::optional<Texel> uvTexelAt(double x, double y) const;
  bool uvPaintDown(const MouseEvent& ev);
  void dragTo(const MouseEvent& ev);
  bool snapping(const Mods& mods) const { return snap != mods.ctrl; }
  void setGrid(double g);
  void zoomBy(double f);
  void orbitBy(double dx, double dy);
  void panBy(double dx, double dy);
  void loopCutHover();
  void loopCutApply();
  void applyLoopCuts(double d);
  std::vector<std::pair<Ring, int>> mirrorLoopRings(const Ring& ring) const;
  void loopCutSlide(double x, double y);
  void loopCutFinish(bool keep);
  bool edgeAt(double x, double y, int& face, int& side) const;
  std::set<int> selSet() const { return m_mode == SelectMode::Face ? m_selF : m_selV; }
  bool needSelection();
  void drawStage(Canvas& cv) const;
  void drawStageFront(Canvas& cv) const;   // the floor again where it is in front of the model
  void drawOverlay(Canvas& cv) const;
  // a segment on screen, cut at the near plane; false when behind the eye
  bool clipToView(double& x1, double& y1, double& iz1, double& x2, double& y2, double& iz2) const;
  bool segment(const Vec3& a, const Vec3& b, double& x1, double& y1, double& iz1,
               double& x2, double& y2, double& iz2) const;
  void depthLine(Canvas& cv, const Vec3& a, const Vec3& b, uint32_t front, uint32_t behind) const;
  void depthAnts(Canvas& cv, const Vec3& a, const Vec3& b) const;
  bool depthVisible(int x, int y, double iz) const;
  RenderCamera bufferCamera() const;

  Mesh m_mesh;
  std::string m_saved;                 // the text last committed
  std::vector<uint32_t> m_tex;
  std::vector<MaterialTexture> m_matTex;   // the materials' textures (see setMaterialTextures)
  std::vector<uint32_t> m_uvTex;   // UV Editing: one layer (empty: m_tex)
  int m_tw = 0, m_th = 0;
  int m_w = 1, m_h = 1, m_px = 2;
  OrbitView m_view;
  RenderBuffer m_buf;                  // the model at 1 / m_px resolution
  RenderBuffer m_selBuf;               // the selected faces only
  bool m_dirty = true;
  bool m_bufShading = true;            // the shading m_buf was drawn with
  bool m_bufOrient = false;            // and the face orientation overlay
  bool m_bufRendered = false;          // and the scene's lights (Rendered view)
  LightRig m_rig;                      // the lights of the Rendered view
  RenderCamera m_bufCam;               // and the camera
  bool m_objMode = true;
  SelectMode m_mode = SelectMode::Face, m_editSelMode = SelectMode::Face;
  std::set<int> m_selV, m_selF, m_selObj, m_editObjs;
  int m_activeObj = 0;
  Drag m_drag;
  LoopCutState m_loop;
  PrimitiveParams m_primParams[8];   // last properties used per primitive kind
  struct LastPrimitive {
    bool active = false;
    Primitive kind = Primitive::Cube;
    PrimitiveParams params;
    Mesh snap;            // the mesh before the add (adjusting restores it and re-adds)
    std::string text;     // the model text right after the add (expiry check)
  } m_lastPrim;
  void addPrimitiveWith(Primitive kind, const PrimitiveParams& params);
  std::string m_msg;
  int m_msgSerial = 0;

  // ===== animation state =====
  AnimMode m_animMode = AnimMode::None;
  bool m_posed = false;                // m_mesh is the pose of m_rest
  Mesh m_rest;
  AnimOverrides m_ov;
  std::vector<Mat34> m_bm;
  std::map<int, Mat34> m_om;
  int m_frame = 1;
  std::set<int> m_selBones;
  int m_activeBone = 0;
  // a row of keys of the timeline: 0 object, 1 bone, 2 bone IK, 3 expression, 4 visibility,
  // 5 material art frames
  struct KeyChan {
    int kind = 0, id = 0;
    bool operator<(const KeyChan& o) const { return kind != o.kind ? kind < o.kind : id < o.id; }
  };
  std::vector<KeyChan> keyChannels() const;
  std::vector<AnimKey>* animKeysOf(Mesh& m, const KeyChan& c, bool create) const;
  std::vector<StepKey>* stepKeysOf(Mesh& m, const KeyChan& c, bool create) const;
  struct KeyClip {
    std::vector<std::pair<KeyChan, std::vector<AnimKey>>> a;
    std::vector<std::pair<KeyChan, std::vector<StepKey>>> s;
    int base = 1;                      // the first frame copied
  } m_keyClip;
  std::set<int> m_keySel;              // the frames whose keys are selected on the timeline
  bool overTimelineFrames(double x, double y) const;
  std::set<std::pair<int, int>> m_joints;   // Bone Edit: (bone, 0 head / 1 tail)
  struct AnimDrag {
    bool on = false, grab = false;
    int kind = 0;                      // 0 move, 1 rotate, 2 scale, 3 joints, 4 timeline, 5 key move, 6 weights
    int axis = -1;                     // locked axis (0 X, 1 Y, 2 Z)
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    Vec3 pivot{{0, 0, 0}};
    double psx = 0, psy = 0;           // the pivot on screen
    std::map<int, std::pair<bool, Pose9>> objs, bones;   // before: (had an override, values)
    std::map<int, Mat34> objW, boneW, objParent, boneParent;
    std::map<std::pair<int, int>, Vec3> joints;
    std::vector<Bone> bonesBefore;
    int keyFrame = 0, toFrame = 0;
    int ikBone = 0;                    // Auto IK: the bone dragged, its chain and the pose before
    std::vector<int> chain;
    std::vector<Mat34> W0;
    std::vector<Pose9> fk;
    Vec3 tail0{{0, 0, 0}};
    int gChannel = -1, gFrame0 = 0;    // Graph Editor: the key dragged
    double gVal0 = 0, gLo = 0, gHi = 1;
    std::vector<AnimKey> keysBefore;
    bool moved = false, sub = false;
    std::string label;
    int jointOp = 0;                   // Bone Edit: 0 move, 1 rotate, 2 scale the joints
    std::optional<Vec3> axisV, planeN; // a gizmo axis / plane (any orientation)
    bool gizmo = false;                // dragged from the gizmo (released: confirmed)
    std::string gizmoKey;
    std::optional<Axes> frame;         // the gizmo axes when the drag started
    int lockStep = 0;                  // X / Y / Z pressed again: 1 the orientation, 2 Global / Local
  } m_ad;
  bool animGizmoCenter(Vec3& c) const;
  bool animGizmoBegin(const GizmoElement& e, const GizmoFrame& g, const MouseEvent& ev);
  std::optional<Axes> animOrientAxes(Orientation o) const;
  void animLockAxis(int a);
  Mesh& editModelRef() { return m_posed ? m_rest : m_mesh; }
  bool animMouseDown(const MouseEvent& ev);
  void animDragTo(const MouseEvent& ev);
  void animDragEnd(bool cancel);
  bool animKeyDown(const KeyEvent& ev);
  void drawAnim(Canvas& cv) const;
  void drawBones(Canvas& cv) const;
  void drawTimeline(Canvas& cv) const;
  void drawGraph(Canvas& cv) const;
  bool graphDown(const MouseEvent& ev);
  void graphGeom(int& x0, int& x1, int& y0, int& y1, int& px0, int& px1, int& py0, int& py1) const;
  void graphRange(const std::vector<AnimKey>& keys, double& lo, double& hi) const;
  const std::vector<AnimKey>* graphKeys() const;
  std::vector<AnimKey>* graphKeysRef();
  GraphKey m_gsel;
  bool timelineDown(const MouseEvent& ev);
  int timelineFrameAt(double x) const;
  void timelineGeom(int& x0, int& x1, int& y0, int& first, int& shown, double& fw) const;
  void weightFaceColors(std::map<int, uint32_t>& out) const;
  void paintWeights(double x, double y);
  int pickBone(double x, double y) const;
  bool pickJoint(double x, double y, std::pair<int, int>& out) const;
  Vec3 jointPos(int b, int which) const;
  Pose9 ownerValues(bool bone, int id) const;
  std::vector<std::pair<bool, int>> owners() const;      // (is bone, id) being animated
  Vec3 viewPlaneHit(double x, double y, const Vec3& p) const;
  // part: "anim" (animation, track, object), "rig" (armature, bone, weights) or "face"
  void animSideRows(std::vector<SideItem>& rows, const std::string& part) const;
  double animSideValue(const std::string& id, int i) const;
  void animSideSet(const std::string& id, int i, double v);
  std::string animSideText(const std::string& id) const;
  void animSideSetText(const std::string& id, const std::string& text);
  std::vector<MenuEntry> animMenu(const std::string& menu) const;
  bool animAction(const std::string& id);
  void animChanged(const std::string& label);
  // ===== camera state =====
  int m_selCam = 0, m_camView = 0;
  bool m_selArm = false;               // the armature is selected (Object Mode)
  OrbitView m_savedView;
  bool m_camFit = false;
  std::string m_camSnap;               // the view when the camera was applied
  bool m_regionNext = false;
  bool m_camDirty = false;             // Lock Camera to View moved the camera (commit when the drag ends)
  bool m_hasViewRegion = false;
  std::array<double, 4> m_viewRegion{{0, 0, 1, 1}};
  struct CamDrag {
    bool on = false, modal = false, region = false;
    int kind = 0, i = 0;               // 0 move, 1 rotate, 2 size
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, px = 0, py = 0, wpp = 1;
    Vec3 P0{{0, 0, 0}}, F0{{0, 0, 1}}, R0{{1, 0, 0}}, toCam{{0, 0, 1}}, gzC{{0, 0, 0}};
    std::optional<Vec3> axis, planeN;
    std::string lockKey;
    int lockStep = 0;                  // X / Y / Z pressed again: 1 the orientation, 2 Global / Local
    std::optional<Axes> frame;         // the gizmo axes when the drag started
    Camera before;
  } m_cd;
  // the axes of the selected camera for an orientation (Local / Gimbal / Normal: its own,
  // Parent: the world's); nullopt when no camera is being moved or selected
  std::optional<Axes> cameraAxesFor(Orientation o) const;
  Mesh& camModel() { return editModelRef(); }
  void keyCameraEdit(Camera& c);
  void applyCameraToView(const Camera& c);
  std::string viewSnapshot() const;
  void cameraAfterEvent();
  void prepareCameraView();
  bool cameraMouseDown(const MouseEvent& ev);
  void cameraDragTo(const MouseEvent& ev);
  void cameraDragEnd(bool cancel);
  bool cameraKeyDown(const KeyEvent& ev);
  bool keyDownImpl(const KeyEvent& ev);
  bool mouseMoveImpl(const MouseEvent& ev);
  bool mouseUpImpl(const MouseEvent& ev);
  bool wheelImpl(const MouseEvent& ev, double dx, double dy);
  int pickCamera(double x, double y) const;
  bool cameraShape(const Camera& c, std::vector<std::array<double, 2>>& corners,
                   std::vector<std::array<double, 2>>& apex, std::vector<std::array<double, 2>>& tri) const;
  void drawCameras(Canvas& cv) const;
  bool cameraGizmoCenter(Vec3& c) const;
  bool cameraGizmoBegin(int handleKind, const std::optional<Vec3>& axis, double x, double y);
  void cameraSideRows(std::vector<SideItem>& rows) const;
  // ===== light state (editor_light.cpp) =====
  int m_selLight = 0;
  struct LightDrag {
    bool on = false;
    int kind = 0, i = 0;               // 0 move, 1 rotate
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, px = 0, py = 0, wpp = 1;
    Vec3 toCam{{0, 0, 1}};
    std::optional<Vec3> axis;
    std::string lockKey;
    Light before;
  } m_ld;
  bool lightSelected() const;
  void keyLightEdit(Light& l);
  void lightInsertKey();
  void lightDeleteKey();
  int pickLight(double x, double y) const;
  bool lightMouseDown(const MouseEvent& ev);
  bool startLightTransform(int kind);
  void lightDragTo(const MouseEvent& ev);
  void lightDragEnd(bool cancel);
  bool lightKeyDown(const KeyEvent& ev);
  void drawLights(Canvas& cv) const;
  void lightSideRows(std::vector<SideItem>& rows) const;
  // the audio timeline (editor_audio.cpp)
  std::string newSoundKey() const;
  void addClipOf(int sound, bool commitNow);
  void removeSound(int sound);
  bool clipSelected() const;
  void addTrack();
  void removeTrack(int track);
  void audioSideRows(std::vector<SideItem>& rows) const;
  double audioSideValue(const std::string& id, int i) const;
  void audioSideSet(const std::string& id, int i, double v);
  std::string audioSideText(const std::string& id) const;
  void audioSideSetText(const std::string& id, const std::string& text);
  bool audioAction(const std::string& id);
  std::vector<MenuEntry> audioMenu(const std::string& menu) const;
  void audioGeom(int& y0, int& y1, int& rows, int& first) const;
  bool overAudio(double x, double y) const;
  int audioRows() const;                         // the tracks shown at once
  int sideTabsBottom() const;
  int clipAt(double x, double y, int& edge) const;
  double snapFrame(double fr, int skipClip) const;
  bool audioDown(const MouseEvent& ev);
  void audioDragTo(const MouseEvent& ev);
  void audioDragEnd(bool cancel);
  bool audioKeyDown(const KeyEvent& ev);
  void drawAudio(Canvas& cv) const;
  double lightSideValue(const std::string& id, int i) const;
  void lightSideSet(const std::string& id, int i, double v);
  bool lightAction(const std::string& id);
  std::vector<MenuEntry> lightMenu(const std::string& menu) const;
  void backgroundSideRows(std::vector<SideItem>& rows) const;
  std::vector<MenuEntry> backgroundMenu(const std::string& menu) const;
  bool backgroundAction(const std::string& id);
  // the Material tab (editor_material.cpp)
  int m_activeMat = 1;
  int m_selMat = -1;                 // the material of the selection last seen (followSelectionMaterial)
  std::size_t m_selSig = 0;          // and that selection
  // the Pixel Density panel (editor_density.cpp)
  struct DensityGroup {
    std::vector<int> faces;
    std::string texture;   // the layer ("": the sprite, or the material's own sprite)
    std::string sprite;    // a material's own texture sprite (its key)
    int mat = 0;
    int w = 0, h = 0;      // the texture's size now
    int needW = 0, needH = 0;
  };
  std::vector<int> densityFaces() const;
  std::vector<DensityGroup> densityGroups(const std::vector<int>& faces) const;
  void densityNeeds(std::vector<DensityGroup>& groups) const;
  void densitySideRows(std::vector<SideItem>& rows) const;
  double densitySideValue(const std::string& id) const;
  void densitySideSet(const std::string& id, double x);
  std::vector<MenuEntry> densityMenu(const std::string& menu) const;
  bool densityAction(const std::string& id);
  // UV groups: stacked and joined faces (editor_uvgroups.cpp)
  int uvGroupCount(bool join) const;
  void uvGroupRows(std::vector<SideItem>& rows) const;
  std::vector<MenuEntry> uvGroupMenu(const std::string& menu) const;
  bool uvGroupAction(const std::string& id);
  void setDensity(double x);
  mutable unsigned long long m_pdHash = 0;
  mutable std::vector<std::pair<int, int>> m_pdNeed;
  std::set<int> materialTargetFaces() const;
  void materialSideRows(std::vector<SideItem>& rows) const;
  double materialSideValue(const std::string& id, int i) const;
  void materialSideSet(const std::string& id, int i, double v);
  std::vector<MenuEntry> materialMenu(const std::string& menu) const;
  bool materialAction(const std::string& id);
  bool materialActionImpl(const std::string& id);
  void materialsToPosed();
  std::string materialSideText(const std::string& id) const;
  void materialSideSetText(const std::string& id, const std::string& text);
  double cameraSideValue(const std::string& id, int i) const;
  void cameraSideSet(const std::string& id, int i, double v);
  // the Effects tab (editor_fx.cpp): the effects of the camera that renders
  int fxCamera() const;
  std::vector<uint32_t> fxPalette(const CameraFx* fx) const;
  void fxSideRows(std::vector<SideItem>& rows) const;
  double fxSideValue(const std::string& id) const;
  void fxSideSet(const std::string& id, double v);
  void editFx(const std::function<void(CameraFx&)>& fn, const std::string& label);
  std::vector<MenuEntry> fxMenu(const std::string& menu) const;
  bool fxAction(const std::string& id);
  // the Modifiers tab (editor_mod.cpp): the modifiers and the shading of the active object
  int modObject() const;
  void modSideRows(std::vector<SideItem>& rows) const;
  double modSideValue(const std::string& id) const;
  void modSideSet(const std::string& id, double v);
  void editModifiers(const std::function<void(Mesh&, int)>& fn, const std::string& label);
  std::vector<MenuEntry> modMenu(const std::string& menu) const;
  bool modAction(const std::string& id);
  double m_mx = -1, m_my = -1;         // last mouse position
  std::string m_gzHot;                 // the handle under the mouse
};

} // namespace model3d
