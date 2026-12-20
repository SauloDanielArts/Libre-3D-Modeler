// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/serialize.h"

#include "model3d/anim.h"
#include "model3d/camera_fx.h"

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>

namespace model3d {

namespace {

const char kHeader[] = "polyprite";

char localeDecimalPoint()
{
  const std::lconv* lc = std::localeconv();
  return (lc && lc->decimal_point && lc->decimal_point[0]) ? lc->decimal_point[0] : '.';
}

std::string oneLine(std::string s)
{
  std::replace(s.begin(), s.end(), '\r', ' ');
  std::replace(s.begin(), s.end(), '\n', ' ');
  return s;
}

// A number token as the format reads them: a run of [0-9.eE+-]. Returns false if
// the token is not a whole number ("e", "-", "1-2"...).
bool parseNumber(const std::string& tok, double& out)
{
  if (tok.empty()) return false;
  std::string t = tok;
  const char dp = localeDecimalPoint();
  if (dp != '.') std::replace(t.begin(), t.end(), '.', dp);
  char* end = nullptr;
  out = std::strtod(t.c_str(), &end);
  return end == t.c_str() + t.size() && std::isfinite(out);   // "1e999": not a number
}

bool isNumChar(char c)
{
  return (c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-';
}

std::vector<double> numbersOf(const std::string& line)
{
  std::vector<double> nums;
  std::size_t i = 0;
  while (i < line.size()) {
    if (!isNumChar(line[i])) { ++i; continue; }
    std::size_t j = i;
    while (j < line.size() && isNumChar(line[j])) ++j;
    double x;
    if (parseNumber(line.substr(i, j - i), x)) nums.push_back(x);
    i = j;
  }
  return nums;
}

// the value as an integer, if it is one
bool toInteger(double x, int& out)
{
  if (!std::isfinite(x) || std::floor(x) != x || std::fabs(x) > 2147483647.0) return false;
  out = int(x);
  return true;
}

bool isSpace(char c)
{
  return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v';
}

// the text after `skip` whitespace-separated words (and the spaces after them);
// false if there is no text there
bool restAfterWords(const std::string& line, int skip, std::string& rest)
{
  std::size_t i = 0;
  for (int w = 0; w < skip; ++w) {
    while (i < line.size() && isSpace(line[i])) ++i;
    if (i >= line.size()) return false;
    while (i < line.size() && !isSpace(line[i])) ++i;
  }
  if (i >= line.size() || !isSpace(line[i])) return false;
  while (i < line.size() && isSpace(line[i])) ++i;
  rest = line.substr(i);
  return true;
}

std::string str(int x) { return std::to_string(x); }

} // anonymous namespace

std::string formatNumber(double x)
{
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.6g", x);
  std::string s(buf);
  const char dp = localeDecimalPoint();
  if (dp != '.') std::replace(s.begin(), s.end(), dp, '.');
  return s;
}

std::string serialize(const Mesh& m)
{
  const auto F = formatNumber;
  std::vector<std::string> out;
  out.push_back(std::string(kHeader) + " 1");

  std::set<int> ids;
  for (const Face& f : m.faces)
    if (f.obj) ids.insert(f.obj);
  for (int id : ids) out.push_back("o " + str(id) + " " + oneLine(objName(m, id)));
  for (int id : ids) {
    auto it = m.objFlags.find(id);
    const int bits = it != m.objFlags.end() ? (it->second & kObjFlagBits) : 0;
    if (bits > 0) out.push_back("oh " + str(id) + " " + str(bits));
  }
  for (int id : ids) {
    auto it = m.objAxes.find(id);
    if (it == m.objAxes.end()) continue;
    std::string s = "ox " + str(id);
    for (const Vec3& a : it->second)
      for (int i = 0; i < 3; ++i) s += " " + F(a[i]);
    out.push_back(s);
  }
  for (int id : ids) {
    auto it = m.autoSmooth.find(id);
    if (it != m.autoSmooth.end()) out.push_back("os " + str(id) + " " + F(it->second));
  }
  // md obj kind viewport render axis*3 bisect*3 flip*3 merge mergeDist clipping mirrorBones levels renderLevels
  //    op operand
  for (const auto& kv : m.modifiers)
    for (const Modifier& md : kv.second) {
      if (!ids.count(kv.first)) break;
      std::string s = "md " + str(kv.first) + " " + str(md.kind) + " " + str(md.viewport) + " " + str(md.render);
      for (const auto* a : {&md.axis, &md.bisect, &md.flip})
        for (bool b : *a) s += b ? " 1" : " 0";
      out.push_back(s + " " + str(md.merge) + " " + F(md.mergeDist) + " " + str(md.clipping) + " " +
                    str(md.mirrorBones) + " " + str(md.levels) + " " + str(md.renderLevels) + " " + str(md.op) +
                    " " + str(md.operand));
    }
  for (const Material& mt : m.materials) {
    const int flags = (mt.backfaceCulling ? 1 : 0) | (mt.unlit ? 2 : 0) | (mt.linear ? 4 : 0) |
                      (mt.wrap == kWrapClamp ? 8 : mt.wrap == kWrapMirror ? 16 : 0);
    out.push_back("m " + F(mt.color[0]) + " " + F(mt.color[1]) + " " + F(mt.color[2]) + " " + F(mt.color[3]) + " " +
                  str(mt.alphaMode) + " " + F(mt.alphaCutoff) + " " + str(flags) + " " + F(mt.metallic) + " " +
                  F(mt.roughness) + " " + F(mt.emission[0]) + " " + F(mt.emission[1]) + " " + F(mt.emission[2]) +
                  " " + F(mt.emissionStrength) + " " + str(mt.texW) + " " + str(mt.texH) + " " +
                  F(mt.normalScale) + " " + oneLine(mt.name));
  }
  for (std::size_t i = 0; i < m.materials.size(); ++i) {
    const Material& mt = m.materials[i];
    const std::string n = str(int(i) + 1);
    if (!mt.texture.empty()) out.push_back("mt " + n + " " + oneLine(mt.texture));
    if (!mt.normalTex.empty()) out.push_back("mn " + n + " " + oneLine(mt.normalTex));
    if (!mt.emissionTex.empty()) out.push_back("me " + n + " " + oneLine(mt.emissionTex));
    if (!mt.sprite.empty()) out.push_back("ms " + n + " " + oneLine(mt.sprite));
    for (const StepKey& k : mt.artKeys) out.push_back("mk " + n + " " + str(k.f) + " " + F(k.v));
    for (const auto& lk : mt.layerKeys)
      for (const StepKey& k : lk.second)
        out.push_back("ml " + n + " " + str(k.f) + " " + F(k.v) + " " + oneLine(lk.first));
  }
  for (const Vertex& v : m.verts)
    out.push_back("v " + F(v.p[0]) + " " + F(v.p[1]) + " " + F(v.p[2]));
  for (const Face& f : m.faces) {
    std::string s = std::string("f ") + str((f.doubleSided ? 1 : 0) | (f.hide ? 2 : 0) | (f.smooth ? 4 : 0)) + " " + str(int(f.v.size()));
    for (std::size_t k = 0; k < f.v.size(); ++k) {
      const UV uv = k < f.uv.size() ? f.uv[k] : UV();
      s += " " + str(f.v[k] + 1) + " " + F(uv.u) + " " + F(uv.v);
    }
    if (f.obj || f.mat) s += " " + str(f.obj);
    if (f.mat) s += " " + str(f.mat);
    out.push_back(s);
  }
  for (const Edge& e : m.edges) out.push_back("e " + str(e.a + 1) + " " + str(e.b + 1));
  // stacked and joined UV groups: one line per group with its faces
  for (int kind = 0; kind < 2; ++kind) {
    std::map<int, std::string> groups;
    for (std::size_t fi = 0; fi < m.faces.size(); ++fi) {
      const int g = kind ? m.faces[fi].join : m.faces[fi].stack;
      if (g > 0) groups[g] += " " + str(int(fi) + 1);
    }
    for (const auto& kv : groups) out.push_back((kind ? "uj" : "us") + kv.second);
  }

  for (const Camera& c : m.cameras) {
    out.push_back("cm " + F(c.yaw) + " " + F(c.pitch) + " " + F(c.dist) + " " + F(c.lens) + " " +
                  (c.ortho ? "1" : "0") + " " + F(c.clipStart >= 0 ? c.clipStart : -1) + " " +
                  F(c.clipEnd >= 0 ? c.clipEnd : -1) + " " + F(c.shiftX) + " " + F(c.shiftY) + " " +
                  F(c.size) + " " + F(c.target[0]) + " " + F(c.target[1]) + " " + F(c.target[2]) + " " +
                  oneLine(c.name));
    if (c.roll != 0) out.push_back("cx " + F(c.roll));
    if (c.flags & kObjFlagBits) out.push_back("cf " + str(c.flags & kObjFlagBits));
    if (!sameFx(c.fx, CameraFx())) {
      // ce on pixel snap affine threePoint texBits drawDist fog fogColor fogStart fogEnd
      //    saturation tint colorBits dither scanlines palMode tones [palette]
      const CameraFx& x = c.fx;
      out.push_back("ce " + str(x.on) + " " + str(x.pixel) + " " + F(x.snap) + " " + F(x.affine) + " " +
                    str(x.threePoint) + " " + str(x.texBits) + " " + F(x.drawDist) + " " + str(x.fog) + " " +
                    std::to_string(x.fogColor) + " " + F(x.fogStart) + " " + F(x.fogEnd) + " " + F(x.saturation) +
                    " " + std::to_string(x.tint) + " " + str(x.colorBits) + " " + str(x.dither) + " " +
                    F(x.scanlines) + " " + str(x.palMode) + " " + str(x.tones) +
                    (x.palette.empty() ? std::string() : " " + oneLine(x.palette)));
      // cl outline outlineColor width edges angle position lens lensAmount chroma vignette
      const CameraFx d;
      if (x.outline != d.outline || x.outlineColor != d.outlineColor || x.outlineWidth != d.outlineWidth ||
          x.outlineEdges != d.outlineEdges || x.outlineAngle != d.outlineAngle || x.outlinePos != d.outlinePos ||
          x.lens != d.lens || x.lensAmount != d.lensAmount || x.chroma != d.chroma || x.vignette != d.vignette)
        out.push_back("cl " + str(x.outline) + " " + std::to_string(x.outlineColor) + " " + str(x.outlineWidth) +
                      " " + str(x.outlineEdges) + " " + F(x.outlineAngle) + " " + str(x.outlinePos) + " " +
                      str(x.lens) + " " + F(x.lensAmount) + " " + F(x.chroma) + " " + F(x.vignette));
      // cp celBands ao aoRadius silhouette silhouetteColor dofBlur dofFocus dofRange bloom
      //    bloomThreshold bloomRadius brightness contrast gamma grain vhs motionBlur ink inkSize
      //    heightFog heightFogLevel heightFogFade letterbox border borderColor
      auto cp = [&](const CameraFx& e) {
        return str(e.celBands) + " " + F(e.ao) + " " + str(e.aoRadius) + " " + str(e.silhouette) + " " +
               std::to_string(e.silhouetteColor) + " " + str(e.dofBlur) + " " + F(e.dofFocus) + " " + F(e.dofRange) +
               " " + F(e.bloom) + " " + F(e.bloomThreshold) + " " + str(e.bloomRadius) + " " + F(e.brightness) + " " +
               F(e.contrast) + " " + F(e.gamma) + " " + F(e.grain) + " " + F(e.vhs) + " " + str(e.motionBlur) + " " +
               str(e.ink) + " " + str(e.inkSize) + " " + F(e.heightFog) + " " + F(e.heightFogLevel) + " " +
               F(e.heightFogFade) + " " + F(e.letterbox) + " " + str(e.border) + " " + std::to_string(e.borderColor);
      };
      if (cp(x) != cp(d)) out.push_back("cp " + cp(x));
    }
    for (const CameraKey& k : c.keys)
      out.push_back("ck " + str(k.frame) + " " + F(k.yaw) + " " + F(k.pitch) + " " + F(k.roll) + " " +
                    F(k.dist) + " " + F(k.lens) + " " + F(k.shiftX) + " " + F(k.shiftY) + " " +
                    F(k.pos[0]) + " " + F(k.pos[1]) + " " + F(k.pos[2]) + " " + (k.ortho ? "1" : "0") + " " +
                    F(k.clipStart) + " " + F(k.clipEnd));
  }
  if (m.hasRender || !m.cameras.empty()) {
    const RenderOutput& r = m.render;
    std::string s = "cr " + str(r.w) + " " + str(r.h) + " " + str(m.activeCam) + " " +
                    str((r.useRegion ? 0 : 1) + (r.crop ? 2 : 0));
    if (r.hasRegion)
      s += " " + F(r.region[0]) + " " + F(r.region[1]) + " " + F(r.region[2]) + " " + F(r.region[3]);
    out.push_back(s);
  }
  // cb background color color2
  {
    const RenderOutput& r = m.render;
    const RenderOutput d;
    if (r.bg != d.bg || r.bgColor != d.bgColor || r.bgColor2 != d.bgColor2)
      out.push_back("cb " + str(r.bg) + " " + std::to_string(r.bgColor) + " " + std::to_string(r.bgColor2));
  }
  // lt type x y z yaw pitch color power spotSize spotBlend shadow flags size name
  // lk frame x y z yaw pitch color power spotSize spotBlend shadow
  for (const Light& l : m.lights) {
    out.push_back("lt " + str(l.type) + " " + F(l.pos[0]) + " " + F(l.pos[1]) + " " + F(l.pos[2]) + " " + F(l.yaw) +
                  " " + F(l.pitch) + " " + std::to_string(l.color) + " " + F(l.power) + " " + F(l.spotSize) + " " +
                  F(l.spotBlend) + " " + str(l.shadow) + " " + str(l.flags & kObjFlagBits) + " " + F(l.size) + " " +
                  oneLine(l.name));
    for (const LightKey& k : l.keys)
      out.push_back("lk " + str(k.frame) + " " + F(k.pos[0]) + " " + F(k.pos[1]) + " " + F(k.pos[2]) + " " +
                    F(k.yaw) + " " + F(k.pitch) + " " + std::to_string(k.color) + " " + F(k.power) + " " +
                    F(k.spotSize) + " " + F(k.spotBlend) + " " + str(k.shadow));
  }
  // lw ambient strength; wk frame ambient strength
  if (m.world.ambient != World().ambient || m.world.strength != World().strength || !m.world.keys.empty())
    out.push_back("lw " + std::to_string(m.world.ambient) + " " + F(m.world.strength));
  for (const WorldKey& k : m.world.keys)
    out.push_back("wk " + str(k.frame) + " " + std::to_string(k.ambient) + " " + F(k.strength));
  // sd seconds key name; st volume mute solo name; sc track start offset length volume fadeIn fadeOut key
  for (const SoundInfo& s : m.audio.sounds) out.push_back("sd " + F(s.seconds) + " " + oneLine(s.key) + " " + oneLine(s.name));
  for (const AudioTrack& t : m.audio.tracks)
    out.push_back("st " + F(t.volume) + " " + str(t.mute) + " " + str(t.solo) + " " + oneLine(t.name));
  for (const AudioClip& c : m.audio.clips)
    out.push_back("sc " + str(c.track) + " " + str(c.start) + " " + F(c.offset) + " " + F(c.length) + " " + F(c.volume) +
                  " " + F(c.fadeIn) + " " + F(c.fadeOut) + " " + oneLine(c.sound));
  if (m.density > 0) out.push_back("pd " + F(m.density));
  serializeAnim(m, out);

  std::string text;
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (i) text += '\n';
    text += out[i];
  }
  return text;
}

bool deserialize(const std::string& text, Mesh& out)
{
  if (text.compare(0, sizeof(kHeader) - 1, kHeader) != 0) return false;
  Mesh m;
  bool badFace = false;
  std::vector<std::string> animLines;   // read after the faces and vertices they refer to
  std::vector<std::pair<int, std::vector<double>>> groupLines;   // us / uj: read after the faces

  std::size_t pos = 0;
  while (pos < text.size()) {
    std::size_t nl = text.find('\n', pos);
    if (nl == std::string::npos) nl = text.size();
    const std::string line = text.substr(pos, nl - pos);
    pos = nl + 1;
    if (line.empty()) continue;
    if (line[0] == 'a' || line.compare(0, 2, "bk") == 0) {
      animLines.push_back(line);
      continue;
    }
    const std::vector<double> nums = numbersOf(line);
    const std::string tag = line.substr(0, 2);
    const std::size_t nn = nums.size();
    int ia = 0, ib = 0;

    if (tag == "o ") {
      // o <digits> <name>   (as the pattern "^o%s+(%d+)%s*(.*)$")
      std::size_t i = 1;
      while (i < line.size() && isSpace(line[i])) ++i;
      const std::size_t d0 = i;
      while (i < line.size() && line[i] >= '0' && line[i] <= '9') ++i;
      if (i == d0) continue;
      const int id = std::atoi(line.substr(d0, i - d0).c_str());
      while (i < line.size() && isSpace(line[i])) ++i;
      const std::string name = line.substr(i);
      m.objNames[id] = name.empty() ? std::string("Object") : name;
    }
    else if (tag == "oh") {
      if (nn >= 1 && toInteger(nums[0], ia)) {
        int bits = 0;
        if (nn >= 2 && toInteger(nums[1], ib)) bits = ib;
        if (bits > 0 && (bits & kObjFlagBits)) m.objFlags[ia] = bits & kObjFlagBits;
      }
    }
    else if (tag == "md" && nn >= 19) {
      Modifier md;
      int id = 0, k = 0;
      if (!toInteger(nums[0], id) || id <= 0 || !toInteger(nums[1], k) || (k != kModMirror && k != kModSubdiv && k != kModBoolean)) continue;
      md.kind = k;
      md.viewport = nums[2] != 0;
      md.render = nums[3] != 0;
      for (int i = 0; i < 3; ++i) {
        md.axis[size_t(i)] = nums[size_t(4 + i)] != 0;
        md.bisect[size_t(i)] = nums[size_t(7 + i)] != 0;
        md.flip[size_t(i)] = nums[size_t(10 + i)] != 0;
      }
      md.merge = nums[13] != 0;
      md.mergeDist = std::max(0.0, std::min(10.0, nums[14]));
      md.clipping = nums[15] != 0;
      md.mirrorBones = nums[16] != 0;
      md.levels = int(std::max(0.0, std::min(4.0, nums[17])));
      md.renderLevels = int(std::max(0.0, std::min(6.0, nums[18])));
      if (nn >= 21) {
        md.op = int(std::max(0.0, std::min(2.0, nums[19])));
        if (!toInteger(nums[20], md.operand) || md.operand < 0) md.operand = 0;
      }
      m.modifiers[id].push_back(md);
    }
    else if (tag == "os" && nn >= 2) {
      if (toInteger(nums[0], ia) && ia > 0) m.autoSmooth[ia] = std::max(0.0, std::min(180.0, nums[1]));
    }
    else if (tag == "ox" && nn >= 10) {
      if (toInteger(nums[0], ia)) {
        std::array<Vec3, 3> ax;
        for (int k = 0; k < 3; ++k) ax[k] = Vec3{{nums[1 + k * 3], nums[2 + k * 3], nums[3 + k * 3]}};
        m.objAxes[ia] = ax;
      }
    }
    else if (tag == "cm" && nn >= 13) {
      Camera c;
      c.yaw = nums[0]; c.pitch = nums[1]; c.dist = nums[2]; c.lens = std::max(1.0, std::min(500.0, nums[3]));
      c.ortho = nums[4] == 1;
      c.clipStart = nums[5] >= 0 ? nums[5] : -1;
      c.clipEnd = nums[6] >= 0 ? nums[6] : -1;
      c.shiftX = nums[7]; c.shiftY = nums[8]; c.size = nums[9];
      c.target = Vec3{{nums[10], nums[11], nums[12]}};
      std::string name;
      if (restAfterWords(line, 14, name) && !name.empty()) c.name = name;
      m.cameras.push_back(c);
    }
    else if (tag == "cx" && nn >= 1 && !m.cameras.empty()) {
      m.cameras.back().roll = nums[0];
    }
    else if (tag == "cf" && nn >= 1 && !m.cameras.empty()) {
      if (toInteger(nums[0], ia) && ia > 0) m.cameras.back().flags = ia & (kHidden | kNoRender | kNoSelect);
    }
    else if (tag == "ce" && nn >= 18 && !m.cameras.empty()) {
      CameraFx& x = m.cameras.back().fx;
      auto whole = [&](int k, int lo, int hi) {
        return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, int(std::lround(nums[k])))) : lo;
      };
      auto real = [&](int k, double lo, double hi) { return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, nums[k])) : lo; };
      auto color = [&](int k) {
        return std::isfinite(nums[k]) && nums[k] >= 0 && nums[k] <= 4294967295.0 ? uint32_t(nums[k]) : 0xff000000u;
      };
      x.on = nums[0] == 1;
      x.pixel = whole(1, 1, 16);
      x.snap = real(2, 0, 16);
      x.affine = real(3, 0, 1);
      x.threePoint = nums[4] == 1;
      x.texBits = whole(5, 1, 8);
      x.drawDist = real(6, 0, 100000);
      x.fog = nums[7] == 1;
      x.fogColor = color(8);
      x.fogStart = real(9, 0, 100000);
      x.fogEnd = real(10, 0, 100000);
      x.saturation = real(11, 0, 2);
      x.tint = color(12);
      x.colorBits = whole(13, 1, 8);
      x.dither = whole(14, 0, 2);
      x.scanlines = real(15, 0, 1);
      x.palMode = whole(16, 0, 2);
      x.tones = whole(17, 2, 8);
      std::string pal;
      if (restAfterWords(line, 19, pal)) x.palette = pal;
    }
    else if (tag == "cl" && nn >= 10 && !m.cameras.empty()) {
      CameraFx& x = m.cameras.back().fx;
      auto whole = [&](int k, int lo, int hi) {
        return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, int(std::lround(nums[k])))) : lo;
      };
      auto real = [&](int k, double lo, double hi) { return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, nums[k])) : lo; };
      x.outline = nums[0] == 1;
      x.outlineColor = std::isfinite(nums[1]) && nums[1] >= 0 && nums[1] <= 4294967295.0 ? uint32_t(nums[1]) : 0xff000000u;
      x.outlineWidth = whole(2, 1, 8);
      x.outlineEdges = whole(3, 0, 2);
      x.outlineAngle = real(4, 1, 179);
      x.outlinePos = whole(5, 0, 1);
      x.lens = whole(6, 0, 3);
      x.lensAmount = real(7, 0, 1);
      x.chroma = real(8, 0, 8);
      x.vignette = real(9, 0, 1);
    }
    else if (tag == "cp" && nn >= 25 && !m.cameras.empty()) {
      CameraFx& x = m.cameras.back().fx;
      auto whole = [&](int k, int lo, int hi) {
        return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, int(std::lround(nums[k])))) : lo;
      };
      auto real = [&](int k, double lo, double hi) { return std::isfinite(nums[k]) ? std::max(lo, std::min(hi, nums[k])) : lo; };
      auto color = [&](int k) {
        return std::isfinite(nums[k]) && nums[k] >= 0 && nums[k] <= 4294967295.0 ? uint32_t(nums[k]) : 0xff000000u;
      };
      x.celBands = whole(0, 0, 8);
      x.ao = real(1, 0, 1);
      x.aoRadius = whole(2, 1, 8);
      x.silhouette = nums[3] == 1;
      x.silhouetteColor = color(4);
      x.dofBlur = whole(5, 0, 8);
      x.dofFocus = real(6, 0, 100000);
      x.dofRange = real(7, 0.01, 100000);
      x.bloom = real(8, 0, 2);
      x.bloomThreshold = real(9, 0, 1);
      x.bloomRadius = whole(10, 1, 8);
      x.brightness = real(11, -1, 1);
      x.contrast = real(12, 0, 3);
      x.gamma = real(13, 0.2, 5);
      x.grain = real(14, 0, 1);
      x.vhs = real(15, 0, 1);
      x.motionBlur = whole(16, 0, 8);
      x.ink = whole(17, 0, 2);
      x.inkSize = whole(18, 2, 16);
      x.heightFog = real(19, 0, 1);
      x.heightFogLevel = real(20, -100000, 100000);
      x.heightFogFade = real(21, 0.01, 100000);
      x.letterbox = real(22, 0, 10);
      x.border = whole(23, 0, 64);
      x.borderColor = color(24);
    }
    else if (tag == "ck" && nn >= 11 && !m.cameras.empty()) {
      CameraKey k;
      k.frame = toInteger(nums[0], ia) ? ia : 1;
      k.yaw = nums[1]; k.pitch = nums[2]; k.roll = nums[3]; k.dist = nums[4]; k.lens = std::max(1.0, std::min(500.0, nums[5]));
      k.shiftX = nums[6]; k.shiftY = nums[7];
      k.pos = Vec3{{nums[8], nums[9], nums[10]}};
      // type and clips: appended after pos; old files inherit the camera's own
      k.ortho = nn >= 12 ? nums[11] == 1 : m.cameras.back().ortho;
      k.clipStart = nn >= 13 ? nums[12] : m.cameras.back().clipStart;
      k.clipEnd = nn >= 14 ? nums[13] : m.cameras.back().clipEnd;
      m.cameras.back().keys.push_back(k);
    }
    else if (tag == "cb" && nn >= 3) {
      auto col = [&](size_t k, uint32_t d) {
        return std::isfinite(nums[k]) && nums[k] >= 0 && nums[k] <= 4294967295.0 ? uint32_t(nums[k]) : d;
      };
      m.render.bg = toInteger(nums[0], ia) && ia >= kBgTransparent && ia <= kBgRadial ? ia : kBgTransparent;
      m.render.bgColor = col(1, RenderOutput().bgColor);
      m.render.bgColor2 = col(2, RenderOutput().bgColor2);
    }
    else if (tag == "lt" && nn >= 13) {
      auto col = [&](size_t k) {
        return std::isfinite(nums[k]) && nums[k] >= 0 && nums[k] <= 4294967295.0 ? uint32_t(nums[k]) : 0xffffffffu;
      };
      Light l;
      l.type = toInteger(nums[0], ia) && ia >= kLightPoint && ia <= kLightSpot ? ia : kLightPoint;
      l.pos = Vec3{{nums[1], nums[2], nums[3]}};
      l.yaw = nums[4];
      l.pitch = nums[5];
      l.color = col(6);
      l.power = std::max(0.0, std::min(1e7, nums[7]));
      l.spotSize = std::max(1.0, std::min(180.0, nums[8]));
      l.spotBlend = std::max(0.0, std::min(1.0, nums[9]));
      l.shadow = nums[10] != 0;
      l.flags = toInteger(nums[11], ia) && ia > 0 ? ia & (kHidden | kNoRender | kNoSelect) : 0;
      l.size = std::max(0.01, std::min(100.0, nums[12]));
      std::string name;
      if (restAfterWords(line, 14, name) && !name.empty()) l.name = name;
      m.lights.push_back(l);
    }
    else if (tag == "lk" && nn >= 10 && !m.lights.empty()) {
      LightKey k;
      k.frame = toInteger(nums[0], ia) ? ia : 1;
      k.pos = Vec3{{nums[1], nums[2], nums[3]}};
      k.yaw = nums[4];
      k.pitch = nums[5];
      k.color = std::isfinite(nums[6]) && nums[6] >= 0 && nums[6] <= 4294967295.0 ? uint32_t(nums[6]) : 0xffffffffu;
      k.power = std::max(0.0, std::min(1e7, nums[7]));
      k.spotSize = std::max(1.0, std::min(180.0, nums[8]));
      k.spotBlend = std::max(0.0, std::min(1.0, nums[9]));
      k.shadow = nn < 11 || nums[10] != 0;
      m.lights.back().keys.push_back(k);
    }
    else if (tag == "lw" && nn >= 2) {
      m.world.ambient = std::isfinite(nums[0]) && nums[0] >= 0 && nums[0] <= 4294967295.0 ? uint32_t(nums[0]) : World().ambient;
      m.world.strength = std::isfinite(nums[1]) ? std::max(0.0, std::min(100.0, nums[1])) : World().strength;
    }
    else if (tag == "wk" && nn >= 3) {
      WorldKey k;
      k.frame = toInteger(nums[0], ia) ? ia : 1;
      k.ambient = std::isfinite(nums[1]) && nums[1] >= 0 && nums[1] <= 4294967295.0 ? uint32_t(nums[1]) : World().ambient;
      k.strength = std::isfinite(nums[2]) ? std::max(0.0, std::min(100.0, nums[2])) : World().strength;
      m.world.keys.push_back(k);
    }
    else if (tag == "sd" && nn >= 1) {
      SoundInfo s;
      s.seconds = std::isfinite(nums[0]) ? std::max(0.0, nums[0]) : 0;
      std::string rest;
      if (restAfterWords(line, 2, rest)) {
        const size_t sp = rest.find(' ');
        s.key = rest.substr(0, sp);
        s.name = sp == std::string::npos ? s.key : rest.substr(sp + 1);
        if (!s.key.empty()) m.audio.sounds.push_back(s);
      }
    }
    else if (tag == "st" && nn >= 3) {
      AudioTrack t;
      t.volume = std::isfinite(nums[0]) ? std::max(0.0, std::min(4.0, nums[0])) : 1;
      t.mute = nums[1] != 0;
      t.solo = nums[2] != 0;
      std::string name;
      if (restAfterWords(line, 4, name) && !name.empty()) t.name = name;
      m.audio.tracks.push_back(t);
    }
    else if (tag == "sc" && nn >= 7) {
      AudioClip c;
      c.track = toInteger(nums[0], ia) ? std::max(0, ia) : 0;
      c.start = toInteger(nums[1], ia) ? ia : 1;
      auto pos = [&](size_t k) { return std::isfinite(nums[k]) ? std::max(0.0, nums[k]) : 0.0; };
      c.offset = pos(2);
      c.length = pos(3);
      c.volume = std::min(4.0, pos(4));
      c.fadeIn = pos(5);
      c.fadeOut = pos(6);
      if (restAfterWords(line, 8, c.sound) && !c.sound.empty()) m.audio.clips.push_back(c);
    }
    else if (tag == "pd" && nn >= 1) {
      if (std::isfinite(nums[0]) && nums[0] > 0) m.density = std::min(4096.0, std::max(0.01, nums[0]));
    }
    else if (tag == "cr" && nn >= 4) {
      const int fl = toInteger(nums[3], ia) ? ia : 0;
      m.hasRender = true;
      // the same limits as the sidebar (a damaged file must not ask for a giant image)
      m.render.w = toInteger(nums[0], ib) ? std::max(4, std::min(4096, ib)) : 128;
      m.render.h = toInteger(nums[1], ib) ? std::max(4, std::min(4096, ib)) : 128;
      m.render.useRegion = (fl & 1) == 0;
      m.render.crop = (fl & 2) != 0;
      if (nn >= 8) {
        m.render.hasRegion = true;
        m.render.region = {{nums[4], nums[5], nums[6], nums[7]}};
      }
      if (toInteger(nums[2], ib) && ib > 0) m.activeCam = ib;
    }
    else if (tag == "m " && nn >= 16) {
      Material mt;
      auto unit = [](double x) { return std::max(0.0, std::min(1.0, x)); };
      for (int k = 0; k < 4; ++k) mt.color[size_t(k)] = unit(nums[size_t(k)]);
      mt.alphaMode = toInteger(nums[4], ia) && ia >= 0 && ia <= 2 ? ia : kAlphaOpaque;
      mt.alphaCutoff = unit(nums[5]);
      const int fl = toInteger(nums[6], ib) ? ib : 0;
      mt.backfaceCulling = (fl & 1) != 0;
      mt.unlit = (fl & 2) != 0;
      mt.linear = (fl & 4) != 0;
      mt.wrap = (fl & 8) ? kWrapClamp : (fl & 16) ? kWrapMirror : kWrapRepeat;
      mt.metallic = unit(nums[7]);
      mt.roughness = unit(nums[8]);
      for (int k = 0; k < 3; ++k) mt.emission[size_t(k)] = unit(nums[size_t(9 + k)]);
      mt.emissionStrength = std::max(0.0, std::min(1000.0, nums[12]));
      // the same limit as the sprite's size (a damaged file must not ask for giant images)
      mt.texW = toInteger(nums[13], ia) ? std::max(0, std::min(65535, ia)) : 0;
      mt.texH = toInteger(nums[14], ia) ? std::max(0, std::min(65535, ia)) : 0;
      mt.normalScale = std::max(-100.0, std::min(100.0, nums[15]));
      std::string name;
      if (restAfterWords(line, 17, name) && !name.empty()) mt.name = name;
      if (m.materials.size() < 10000) m.materials.push_back(mt);
    }
    else if ((tag == "mt" || tag == "mn" || tag == "me" || tag == "ms") && nn >= 1) {
      std::string name;
      if (toInteger(nums[0], ia) && ia >= 1 && ia <= int(m.materials.size()) && restAfterWords(line, 2, name)) {
        Material& mt = m.materials[size_t(ia - 1)];
        (tag == "mt" ? mt.texture : tag == "mn" ? mt.normalTex : tag == "me" ? mt.emissionTex : mt.sprite) = name;
      }
    }
    else if (tag == "ml" && nn >= 3) {
      // a layer of a material's texture sprite shown or hidden from a frame on
      std::string name;
      int f = 0;
      if (toInteger(nums[0], ia) && ia >= 1 && ia <= int(m.materials.size()) && toInteger(nums[1], f) &&
          f >= 1 && f <= 1000000 && restAfterWords(line, 4, name) && !name.empty()) {
        std::vector<StepKey>& keys = m.materials[size_t(ia - 1)].layerKeys[name];
        if (keys.size() < 100000) setStep(keys, f, nums[2] != 0 ? 1 : 0);
      }
    }
    else if (tag == "mk" && nn >= 3) {
      // an art frame of a material: its own timeline (frame -> sprite frame)
      int f = 0, v = 0;
      if (toInteger(nums[0], ia) && ia >= 1 && ia <= int(m.materials.size()) && toInteger(nums[1], f) &&
          toInteger(nums[2], v) && f >= 1 && f <= 1000000 && v >= 1 && v <= 1000000) {
        std::vector<StepKey>& keys = m.materials[size_t(ia - 1)].artKeys;
        if (keys.size() < 100000) {
          auto it = std::lower_bound(keys.begin(), keys.end(), f, [](const StepKey& k, int x) { return k.f < x; });
          if (it != keys.end() && it->f == f) it->v = v;
          else keys.insert(it, StepKey{f, double(v)});
        }
      }
    }
    else if (tag == "v " && nn >= 3) {
      Vertex v;
      v.p = Vec3{{nums[0], nums[1], nums[2]}};
      m.verts.push_back(v);
    }
    else if (tag == "f " && nn >= 2) {
      Face f;
      {   // 1: double sided, 2: hidden in Edit Mode, 4: Shade Smooth
        int bits = 0;
        if (toInteger(nums[0], bits)) {
          f.doubleSided = (bits & 1) != 0;
          f.hide = (bits & 2) != 0;
          f.smooth = (bits & 4) != 0;
        }
      }
      int n = 0;
      if (!toInteger(nums[1], n) || n < 0) n = 0;
      for (int k = 0; k < n; ++k) {
        const std::size_t b = 2 + std::size_t(k) * 3;
        int vi = 0;
        if (b >= nn || !toInteger(nums[b], vi)) { badFace = true; break; }
        f.v.push_back(vi - 1);
        UV uv;
        uv.u = b + 1 < nn ? nums[b + 1] : 0;
        uv.v = b + 2 < nn ? nums[b + 2] : 0;
        f.uv.push_back(uv);
      }
      const std::size_t ob = 2 + 3 * std::size_t(n);
      if (ob < nn && toInteger(nums[ob], ia)) f.obj = ia;
      if (ob + 1 < nn && toInteger(nums[ob + 1], ia) && ia > 0) f.mat = ia;
      if (f.v.size() >= 3) m.faces.push_back(std::move(f));
    }
    else if ((tag == "us" || tag == "uj") && nn >= 1) {
      groupLines.push_back({tag == "uj" ? 1 : 0, std::vector<double>(nums.begin(), nums.begin() + nn)});
    }
    else if (tag == "e " && nn >= 2) {
      if (toInteger(nums[0], ia) && toInteger(nums[1], ib)) m.edges.push_back(Edge{ia - 1, ib - 1});
    }
  }

  if (badFace) return false;
  {   // the UV groups, numbered from 1 in the order they were saved
    int next[2] = {0, 0};
    for (const auto& gl : groupLines) {
      const int id = ++next[gl.first];
      for (double x : gl.second) {
        int fi = 0;
        if (!toInteger(x, fi) || fi < 1 || fi > int(m.faces.size())) continue;
        (gl.first ? m.faces[size_t(fi - 1)].join : m.faces[size_t(fi - 1)].stack) = id;
      }
    }
  }
  for (Face& f : m.faces)
    if (f.mat > int(m.materials.size())) f.mat = 0;   // a material that is not there
  if (m.activeCam > int(m.cameras.size())) m.activeCam = m.cameras.empty() ? 0 : 1;
  // clips on a track that is not there get one
  for (const AudioClip& c : m.audio.clips)
    while (c.track >= int(m.audio.tracks.size())) m.audio.tracks.push_back(AudioTrack());
  const int nv = int(m.verts.size());
  for (const Face& f : m.faces)
    for (int vi : f.v)
      if (vi < 0 || vi >= nv) return false;
  cleanEdges(m);
  if (!animLines.empty()) {
    for (const std::string& line : animLines) parseAnimLine(m, line);
    fixAnim(m);
  }
  out = std::move(m);
  return true;
}

} // namespace model3d
