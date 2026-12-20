// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// The 3D model: vertices, polygon faces with texture coordinates, loose edges,
// objects (groups of faces), cameras and the render output. Coordinates are
// model units: x right, y up, z toward the viewer. Texture coordinates are in
// texture pixels. Indices are 0-based (the text format, see serialize.h, is
// 1-based).

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace model3d {

using Vec3 = std::array<double, 3>;

struct UV {
  double u = 0;
  double v = 0;
};

struct Vertex {
  Vec3 p{{0, 0, 0}};
  std::map<int, double> weights;   // bone (1-based) -> weight
};

struct Face {
  std::vector<int> v;              // vertices, counterclockwise seen from the front
  std::vector<UV> uv;              // one per vertex
  bool doubleSided = false;
  int obj = 0;                     // object id, 0 = none
  int slot = 0;                    // expression slot (1-based), 0 = none
  int mat = 0;                     // material (1-based in Mesh::materials), 0 = none (the sprite)
  bool hidden = false;             // hidden in a pose (not saved)
  bool hide = false;               // hidden in Edit Mode (H / Alt+H); saved
  int stack = 0;                   // stacked UVs: faces of one group paint the same pixels (0 = none)
  int join = 0;                    // joined UVs: faces of one group are laid out as one island (0 = none)
  bool smooth = false;             // Shade Smooth: the light blends with the smooth faces around it
};

struct Edge {
  int a = 0;
  int b = 0;
};

// Per-object flags (the eye, the camera and the arrow of the Outliner)
enum ObjFlag {
  kHidden = 1,       // hidden in the viewport
  kNoRender = 2,     // left out of renders
  kNoSelect = 4,     // not selectable
  kArmChild = 8,     // a child of the armature (Ctrl+P): moves with it in Object Mode
};
constexpr int kObjFlagBits = 15;

struct CameraKey {
  int frame = 1;
  double yaw = 0, pitch = 0, roll = 0, dist = 5, lens = 50;
  double shiftX = 0, shiftY = 0;
  bool ortho = false;
  double clipStart = -1, clipEnd = -1;   // < 0: the ones of the view
  Vec3 pos{{0, 0, 0}};
};

// Effects on the picture of a camera: a PS1 / N64 look and palettes (see camera_fx.h).
// The default values change nothing.
struct CameraFx {
  bool on = false;
  int pixel = 1;                  // size of a picture pixel in output pixels (1: off)
  double snap = 0;                // vertices on a grid of this many picture pixels (0: off)
  double affine = 0;              // 0: perspective-correct textures, 1: affine (they warp)
  bool threePoint = false;        // the N64's three-point texture filter
  int texBits = 8;                // bits a channel the texels keep (8: off)
  double drawDist = 0;            // faces farther than this are not drawn (0: all)
  bool fog = false;
  uint32_t fogColor = 0xff000000u;
  double fogStart = 5, fogEnd = 30;
  double saturation = 1;
  uint32_t tint = 0xffffffffu;
  int colorBits = 8;              // bits a channel the picture keeps (8: off)
  int dither = 0;                 // 0 none, 1 PS1 4x4, 2 Bayer 2x2
  double scanlines = 0;           // darkness of the gaps between lines (0..1)
  int palMode = 0;                // 0 none, 1 nearest color, 2 tones by brightness
  std::string palette;            // a palette name (the host loads it)
  int tones = 4;                  // tones by brightness: 2..8
  bool outline = false;
  uint32_t outlineColor = 0xff000000u;
  int outlineWidth = 1;           // in picture pixels: 1..8
  int outlineEdges = 1;           // 0 silhouette, 1 objects, 2 all edges (creases, depth gaps)
  double outlineAngle = 40;       // degrees between faces that make a crease
  int outlinePos = 0;             // 0 outside (on the far side), 1 inside
  int lens = 0;                   // 0 none, 1 barrel, 2 pincushion, 3 fisheye
  double lensAmount = 0.3;        // 0..1
  double chroma = 0;              // chromatic aberration: picture pixels at the corners (0..8)
  double vignette = 0;            // darkness at the corners (0..1)
  int celBands = 0;               // cel shading: bands of light (0: off, 2..8)
  double ao = 0;                  // ambient occlusion: darkness in the corners (0..1)
  int aoRadius = 3;               // picture pixels: 1..8
  bool silhouette = false;        // the model in one color
  uint32_t silhouetteColor = 0xff000000u;
  int dofBlur = 0;                // depth of field: blur radius in picture pixels (0: off, ..8)
  double dofFocus = 5;            // distance in focus
  double dofRange = 1;            // depth around the focus that stays sharp
  double bloom = 0;               // glow of the light parts (0..2)
  double bloomThreshold = 0.75;   // brightness from which a part glows (0..1)
  int bloomRadius = 3;            // picture pixels: 1..8
  double brightness = 0;          // -1..1
  double contrast = 1;            // 0..3
  double gamma = 1;               // 0.2..5
  double grain = 0;               // film grain (0..1), new on each frame
  double vhs = 0;                 // VHS tape: lines that shake and smeared color (0..1)
  int motionBlur = 0;             // animation: earlier moments mixed in (0: off, 1..8)
  int ink = 0;                    // 0 none, 1 halftone, 2 hatching
  int inkSize = 4;                // cell of the pattern in picture pixels: 2..16
  double heightFog = 0;           // fog near the ground (0..1)
  double heightFogLevel = 0.5;    // height where the fog ends
  double heightFogFade = 1;       // height over which it fades out
  double letterbox = 0;           // shape of the picture between black bars (0: off, e.g. 2.35)
  int border = 0;                 // frame around the picture in picture pixels (0: off)
  uint32_t borderColor = 0xff000000u;
};

struct Camera {
  std::string name = "Camera";
  double yaw = 0, pitch = 0, roll = 0;   // radians
  double dist = 5;                       // from the target to the eye
  double lens = 50;                      // focal length in mm
  bool ortho = false;
  double clipStart = -1, clipEnd = -1;   // < 0: the ones of the view
  double shiftX = 0, shiftY = 0;
  double size = 0.5;                     // drawn size in the viewport
  int flags = 0;                         // ObjFlag bits: kHidden, kNoRender, kNoSelect (the Outliner)
  Vec3 target{{0, 0, 0}};
  std::vector<CameraKey> keys;
  CameraFx fx;
};

// the background of a rendered picture
enum BgMode { kBgTransparent = 0, kBgColor = 1, kBgLinear = 2, kBgRadial = 3 };

struct RenderOutput {
  int w = 128, h = 128;
  bool useRegion = true;
  bool crop = false;
  bool hasRegion = false;
  std::array<double, 4> region{{0, 0, 1, 1}};   // x0 y0 x1 y1, 0..1 of the frame
  int bg = kBgTransparent;
  uint32_t bgColor = 0xff808080u;    // the color, the top (linear) or the center (radial)
  uint32_t bgColor2 = 0xff404040u;   // the bottom (linear) or the border (radial)
};

// ===== lights =====
enum LightType { kLightPoint = 0, kLightSun = 1, kLightSpot = 2 };

struct LightKey {
  int frame = 1;
  Vec3 pos{{0, 0, 0}};
  double yaw = 0, pitch = 0;
  uint32_t color = 0xffffffffu;
  double power = 1000;
  double spotSize = 45, spotBlend = 0.15;
  bool shadow = true;   // changes at the key, not between keys
};

// A light points along -F of yaw / pitch (as a camera looks); pitch +90 degrees points down.
struct Light {
  std::string name = "Light";
  int type = kLightPoint;
  Vec3 pos{{0, 3, 0}};
  double yaw = 0, pitch = 1.5707963267948966;   // radians
  uint32_t color = 0xffffffffu;
  double power = 1000;          // watts (Point, Spot); strength (Sun)
  double spotSize = 45;         // cone angle in degrees (Spot)
  double spotBlend = 0.15;      // soft edge of the cone, 0..1 (Spot)
  bool shadow = true;           // hard shadows
  int flags = 0;                // ObjFlag bits: kHidden, kNoRender, kNoSelect (the Outliner)
  double size = 0.3;            // drawn size in the viewport
  std::vector<LightKey> keys;
};

// the light of the whole scene: added to every surface, also without lights
struct WorldKey {
  int frame = 1;
  uint32_t ambient = 0xffffffffu;
  double strength = 0.1;
};

struct World {
  uint32_t ambient = 0xffffffffu;
  double strength = 0.1;
  std::vector<WorldKey> keys;
};

// ===== the audio timeline (see audio.h) =====
// A sound of the bank; the document keeps the bytes of its file under key.
struct SoundInfo {
  std::string key;
  std::string name;
  double seconds = 0;   // its length
};

struct AudioTrack {
  std::string name = "Audio";
  double volume = 1;
  bool mute = false, solo = false;
};

// A part of a sound on a track, placed at a frame of the timeline.
struct AudioClip {
  int track = 0;          // index in Audio::tracks
  std::string sound;      // SoundInfo::key
  int start = 1;          // the frame where it starts
  double offset = 0;      // seconds cut from the start of the sound
  double length = 0;      // seconds heard
  double volume = 1;
  double fadeIn = 0, fadeOut = 0;   // seconds
};

struct Audio {
  std::vector<SoundInfo> sounds;
  std::vector<AudioTrack> tracks;
  std::vector<AudioClip> clips;
};

// ===== animation data (see anim.h) =====
// Values use the axes of the animation: X = model x, Y = model z (forward),
// Z = model y (up); rotations in degrees (Euler XYZ). Bones are 1-based.
using Pose9 = std::array<double, 9>;      // loc xyz, rot xyz, scale xyz
enum Interp { kConstant = 0, kLinear = 1, kBezier = 2 };

struct AnimKey {
  int f = 1;
  int ip = kBezier;
  Pose9 v{{0, 0, 0, 0, 0, 0, 1, 1, 1}};
};

struct StepKey {                          // one value, no blending (or linear, for IK influence)
  int f = 1;
  double v = 1;
};

struct AnimObj {
  int parent = 0;                         // object id, 0 = none
  Vec3 origin{{0, 0, 0}};
  std::vector<AnimKey> keys;
};

struct IKLimit {
  bool lock = false, on = false;
  double lo = -180, hi = 180;
};

struct BoneIK {
  int target = 0, chain = 0, pole = 0;    // bones, 0 = none (chain 0: up to the root)
  double poleAngle = 0, iter = 24, inf = 1, stretch = 0;
  int plane = 0;                          // 2D IK: 1 X, 2 Y, 3 Z (normal of the plane), 0 = 3D
};

struct Bone {
  std::string name = "Bone";
  Vec3 head{{0, 0, 0}}, tail{{0, 1, 0}};
  int parent = 0;
  bool connect = false, deform = true;
  int flags = 0;                          // ObjFlag bits: kHidden (H in Pose Mode), kNoSelect
  bool hasIK = false;
  BoneIK ik;
  std::array<IKLimit, 3> lim;             // rotation limits while IK moves the bone
  std::vector<AnimKey> keys;
  std::vector<StepKey> ikKeys;            // influence of the IK (IK / FK switch)
};

struct ExprSlot {                         // a PS1-style expression: UV cells of some faces
  std::string name = "Expression";
  double w = 8, h = 8;
  std::vector<std::array<double, 2>> cells;
  std::vector<StepKey> keys;
};

struct Action {                           // a track; the active one keeps its keys in Anim
  std::string name = "Action";
  int len = 0;
  bool fake = false;
  std::map<int, std::vector<AnimKey>> okeys, bkeys;
  std::map<int, std::vector<StepKey>> vkeys, skeys, ikeys;
  std::map<int, std::vector<StepKey>> mkeys;   // material (1-based) -> its art frames
  std::map<int, std::map<std::string, std::vector<StepKey>>> lkeys;   // material -> layer -> shown
};

struct Anim {
  std::map<int, AnimObj> objs;
  std::vector<Bone> bones;
  std::vector<ExprSlot> slots;
  std::map<int, std::vector<StepKey>> vis;
  std::vector<Action> actions;            // empty: one implicit "Action"
  int act = 1;
  int frames = 0;                         // the 3D timeline's own length (0: old files follow the sprite)
};

// A material (the glTF metallic-roughness model, as game engines read it). Its textures
// are layers of the sprite, by name; the UVs are in the sprite's pixels and a texture
// may use only the top left texW x texH of its layer (0: the whole sprite).
enum AlphaMode { kAlphaOpaque = 0, kAlphaClip = 1, kAlphaBlend = 2 };

// the default material of the faces without one: a fixed neutral gray, no texture,
// not editable and not painted (RGBA, red in the low byte)
constexpr uint32_t kDefaultMaterialColor = 0xffb0b0b0u;
constexpr const char* kNoMaterialPaint =
  "Faces without a material use the default material (gray), which is not painted: assign a material first";
enum TexWrap { kWrapRepeat = 0, kWrapClamp = 1, kWrapMirror = 2 };

struct Material {
  std::string name = "Material";
  std::array<double, 4> color{{1, 1, 1, 1}};        // base color (multiplies the texture)
  std::string texture;                              // base color layer ("" = none)
  std::string normalTex;                            // normal map layer (exported)
  std::string emissionTex;                          // emission layer (exported)
  // its own texture sprite, kept in the file (its key there): its frames are the material's
  // own 2D timeline; when set, texture is not used and texW x texH is the sprite's size
  std::string sprite;
  int texW = 0, texH = 0;                           // the texture's size in its layer (0: sprite)
  int alphaMode = kAlphaOpaque;
  double alphaCutoff = 0.5;                         // Alpha Clip
  bool backfaceCulling = false;                     // false: both sides are seen
  bool unlit = false;                               // no shading (KHR_materials_unlit)
  bool linear = false;                              // texture filter: false = Nearest (pixel art)
  int wrap = kWrapRepeat;
  double metallic = 0, roughness = 1;
  std::array<double, 3> emission{{0, 0, 0}};        // emission color
  double emissionStrength = 1;
  double normalScale = 1;
  // its own art timeline (the active track's keys): at each frame of the animation the
  // textures show this frame of the sprite (no keys: the frame the animation is at)
  std::vector<StepKey> artKeys;
  // the layers of its texture sprite shown (1) or hidden (0) along the animation (the active
  // track's keys), by layer name; a layer without keys is as its eye in the sprite says
  std::map<std::string, std::vector<StepKey>> layerKeys;
};

// A modifier of an object (modifiers.h): the model keeps the faces as they are edited,
// and the view, the renders and the exports show the result
enum ModifierKind { kModMirror = 1, kModSubdiv = 2, kModBoolean = 3 };
enum BooleanOp { kBoolDifference = 0, kBoolUnion = 1, kBoolIntersect = 2 };

struct Modifier {
  int kind = kModMirror;
  bool viewport = true;                       // used in the 3D view
  bool render = true;                         // used in renders and exports
  // Mirror: on the object's axes X, Y, Z, through its origin
  std::array<bool, 3> axis{{true, false, false}};
  std::array<bool, 3> bisect{{false, false, false}};   // cut away the half on the minus side first
  std::array<bool, 3> flip{{false, false, false}};     // bisect: cut away the plus side
  bool merge = true;                          // vertices on the plane join the copy
  double mergeDist = 0.001;
  bool clipping = false;                      // Edit Mode: vertices do not go past the plane
  bool mirrorBones = true;                    // the copy uses the other side's bones (.L / .R)
  // Subdivision Surface (Catmull-Clark)
  int levels = 1;                             // in the 3D view
  int renderLevels = 2;                       // in renders and exports
  // Boolean: the object cut with (or joined to) another closed object, the operand
  int op = kBoolDifference;
  int operand = 0;                            // object id, 0 = none
};

struct Mesh {
  std::vector<Vertex> verts;
  std::vector<Face> faces;
  std::vector<Edge> edges;                  // loose edges (not the side of a face)
  std::map<int, std::string> objNames;
  std::map<int, int> objFlags;              // object id -> ObjFlag bits
  // object id -> its own axes X, Y, Z (the Local orientation); they turn when the object
  // is rotated in Object Mode (the rotation itself goes into the vertices); none = the world's
  std::map<int, std::array<Vec3, 3>> objAxes;
  // object id -> Auto Smooth angle in degrees: smooth faces blend only below it (none = all blend)
  std::map<int, double> autoSmooth;
  std::map<int, std::vector<Modifier>> modifiers;   // object id -> its modifiers, first applied first
  std::vector<Camera> cameras;
  int activeCam = 0;                        // 1-based index in cameras, 0 = none
  std::vector<Light> lights;
  World world;
  Audio audio;
  bool hasRender = false;                   // the render output was set
  RenderOutput render;
  Anim anim;                                // hierarchy, keyframes, bones, tracks
  std::vector<Material> materials;          // Face::mat is 1-based in it
  double density = 0;                       // texture pixels per unit of new UVs (0: the default)
};

// the material of a face (nullptr: none, the sprite is its texture)
const Material* faceMaterial(const Mesh& m, const Face& f);
// a name no other material has (base, base.001...)
std::string uniqueMaterialName(const Mesh& m, std::string base);
// removes material i (1-based): its faces get none, the later ones move down
void removeMaterial(Mesh& m, int i);

// ===== numbers and vectors =====
double clean(double x);                    // rounded to 1e-5, no -0
double snap(double x, double grid);
double dot(const Vec3& a, const Vec3& b);
Vec3 cross(const Vec3& a, const Vec3& b);
Vec3 normalize(const Vec3& a);             // {0,0,0} when too short
Vec3 rotatePoint(const Vec3& p, const Vec3& center, const Vec3& axis, double angle);

// ===== faces and edges =====
Vec3 faceNormal(const Mesh& m, const Face& f);
Vec3 faceCenter(const Mesh& m, const Face& f);
// the normal of each corner of each face: the face normal on a flat face, the mean of the
// smooth faces around the vertex (Auto Smooth: those near enough in angle) on a smooth face
std::vector<std::vector<Vec3>> cornerNormals(const Mesh& m);
// the triangles of a face (corner numbers): a fan when it is convex, ear clipping when not
std::vector<std::array<int, 3>> triangulate(const Mesh& m, const Face& f);
// removes the vertices no face or edge uses; returns old index -> new index (-1 = removed)
std::vector<int> compact(Mesh& m);
// drops loose edges that are invalid, repeated or the side of a face
void cleanEdges(Mesh& m);
// returns the index of the new loose edge, or -1 if it was not added
int addEdge(Mesh& m, int a, int b);
int removeEdgesAt(Mesh& m, const std::set<int>& verts);
// removes repeated vertices of each face and faces with fewer than 3
void cleanFaces(Mesh& m);
std::vector<int> removeFaces(Mesh& m, const std::set<int>& faces);
bool bounds(const Mesh& m, Vec3& lo, Vec3& hi, const std::set<int>* only = nullptr);

// ===== objects =====
int nextObjId(const Mesh& m);
// base, or base.001, base.002... if another object uses it
std::string uniqueName(const Mesh& m, std::string base);
int newObject(Mesh& m, const std::vector<int>& faces, const std::string& name);
// puts the faces without an object into new objects (one per connected part)
bool ensureObjects(Mesh& m);
// moves the faces into a new object; shared vertices are copied. Returns its id (0 if none)
int separate(Mesh& m, const std::set<int>& faces, const std::string& name);
std::string objName(const Mesh& m, int id);
bool objFlag(const Mesh& m, int id, ObjFlag flag);
void setObjFlag(Mesh& m, int id, ObjFlag flag, bool on);

} // namespace model3d
