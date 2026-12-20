// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The Effects tab of the sidebar: the PS1 / N64 look and the palette of the
// picture of the camera that renders (camera_fx.h).

#include "model3d/editor.h"
#include "model3d/camera_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace model3d {

namespace {

std::string num(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

std::string hexColor(uint32_t c)
{
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", unsigned(c & 255), unsigned((c >> 8) & 255),
                unsigned((c >> 16) & 255));
  return buf;
}

const char* const kDitherNames[] = {"Off", "PS1 4x4", "Bayer 2x2"};
const char* const kPalModeNames[] = {"Off", "Nearest Color", "Tones by Brightness"};
const char* const kEdgeNames[] = {"Silhouette", "Objects", "All Edges"};
const char* const kPosNames[] = {"Outside", "Inside"};
const char* const kLensNames[] = {"Off", "Barrel", "Pincushion", "Fisheye"};
const char* const kInkNames[] = {"Off", "Halftone", "Hatching"};
struct Ratio {
  double value;
  const char* name;
};
const Ratio kRatios[] = {{0, "Off"}, {4.0 / 3, "4:3"}, {16.0 / 9, "16:9"}, {1.85, "1.85:1"}, {2.35, "2.35:1"}, {2.76, "2.76:1"}};

std::string ratioName(double v)
{
  for (const Ratio& r : kRatios)
    if (std::abs(r.value - v) < 1e-6) return r.name;
  return num(v, 2) + ":1";
}

} // anonymous namespace

int Editor::fxCamera() const
{
  return renderCameraIndex();
}

std::vector<uint32_t> Editor::fxPalette(const CameraFx* fx) const
{
  if (!fx || !fx->on || fx->palMode == 0 || fx->palette.empty() || !paletteColors) return {};
  return paletteColors(fx->palette);
}

void Editor::fxSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() || id.find(':') != std::string::npos || id.rfind("cam.", 0) == 0 ? id : "fx." + id;
    it.label = label;
    it.value = value;
    it.on = on;
    rows.push_back(it);
  };
  add(SideItem::Head, "", "Camera Effects");
  const int ci = fxCamera();
  if (!ci) {
    add(SideItem::Info, "", "No camera in the scene");
    add(SideItem::Button, "cam.addCam", "Add Camera from View");
    return;
  }
  const CameraFx& fx = model().cameras[ci - 1].fx;
  add(SideItem::Choice, "camera", "Camera", model().cameras[ci - 1].name);
  add(SideItem::Toggle, "on", "Enabled", "", fx.on);
  add(SideItem::Choice, "preset", "Preset", fxPresetName(fx));
  add(SideItem::Head, "", "Screen");
  add(SideItem::Number, "pixel", "Pixel Size", std::to_string(fx.pixel));
  add(SideItem::Number, "colorBits", "Color Bits", fx.colorBits >= 8 ? "Off" : std::to_string(fx.colorBits));
  add(SideItem::Choice, "dither", "Dither", kDitherNames[std::max(0, std::min(2, fx.dither))]);
  add(SideItem::Number, "saturation", "Saturation", num(fx.saturation, 2));
  add(SideItem::Info, "", "Tint", hexColor(fx.tint));
  add(SideItem::Button, "tintFg", "Tint from Foreground");
  add(SideItem::Button, "tintReset", "Reset Tint");
  add(SideItem::Number, "scanlines", "Scanlines", num(fx.scanlines, 2));
  add(SideItem::Head, "", "Color");
  add(SideItem::Number, "brightness", "Brightness", num(fx.brightness, 2));
  add(SideItem::Number, "contrast", "Contrast", num(fx.contrast, 2));
  add(SideItem::Number, "gamma", "Gamma", num(fx.gamma, 2));
  add(SideItem::Head, "", "Shading");
  add(SideItem::Number, "celBands", "Cel Bands", fx.celBands >= 2 ? std::to_string(fx.celBands) : "Off");
  add(SideItem::Number, "ao", "Ambient Occlusion", num(fx.ao, 2));
  if (fx.ao > 0) add(SideItem::Number, "aoRadius", "AO Radius", std::to_string(fx.aoRadius));
  add(SideItem::Toggle, "silhouette", "Silhouette", "", fx.silhouette);
  if (fx.silhouette) {
    add(SideItem::Info, "", "Silhouette Color", hexColor(fx.silhouetteColor));
    add(SideItem::Button, "silhouetteFg", "Silhouette Color from Foreground");
  }
  add(SideItem::Head, "", "Geometry");
  add(SideItem::Number, "snap", "Vertex Snap", fx.snap > 0 ? num(fx.snap, 1) : "Off");
  add(SideItem::Number, "affine", "Affine Textures", num(fx.affine, 2));
  add(SideItem::Choice, "filter", "Texture Filter", fx.threePoint ? "3-Point (N64)" : "Nearest");
  add(SideItem::Number, "texBits", "Texture Bits", fx.texBits >= 8 ? "Off" : std::to_string(fx.texBits));
  add(SideItem::Number, "drawDist", "Draw Distance", fx.drawDist > 0 ? num(fx.drawDist, 1) : "Off");
  add(SideItem::Head, "", "Fog");
  add(SideItem::Toggle, "fog", "Fog", "", fx.fog);
  add(SideItem::Info, "", "Fog Color", hexColor(fx.fogColor));
  add(SideItem::Button, "fogFg", "Fog Color from Foreground");
  add(SideItem::Number, "fogStart", "Fog Start", num(fx.fogStart, 2));
  add(SideItem::Number, "fogEnd", "Fog End", num(fx.fogEnd, 2));
  add(SideItem::Number, "heightFog", "Height Fog", num(fx.heightFog, 2));
  if (fx.heightFog > 0) {
    add(SideItem::Number, "heightFogLevel", "Height Fog Top", num(fx.heightFogLevel, 2));
    add(SideItem::Number, "heightFogFade", "Height Fog Fade", num(fx.heightFogFade, 2));
  }
  add(SideItem::Head, "", "Palette");
  add(SideItem::Choice, "palMode", "Mode", kPalModeNames[std::max(0, std::min(2, fx.palMode))]);
  add(SideItem::Choice, "palette", "Palette", fx.palette.empty() ? "(none)" : fx.palette);
  add(SideItem::Number, "tones", "Tones", std::to_string(fx.tones));
  add(SideItem::Head, "", "Depth of Field");
  add(SideItem::Number, "dofBlur", "Blur", fx.dofBlur > 0 ? std::to_string(fx.dofBlur) : "Off");
  add(SideItem::Number, "dofFocus", "Focus Distance", num(fx.dofFocus, 2));
  add(SideItem::Number, "dofRange", "Sharp Range", num(fx.dofRange, 2));
  add(SideItem::Head, "", "Bloom");
  add(SideItem::Number, "bloom", "Bloom", num(fx.bloom, 2));
  if (fx.bloom > 0) {
    add(SideItem::Number, "bloomThreshold", "Threshold", num(fx.bloomThreshold, 2));
    add(SideItem::Number, "bloomRadius", "Radius", std::to_string(fx.bloomRadius));
  }
  add(SideItem::Head, "", "Film");
  add(SideItem::Number, "grain", "Grain", num(fx.grain, 2));
  add(SideItem::Number, "vhs", "VHS", num(fx.vhs, 2));
  add(SideItem::Number, "motionBlur", "Motion Blur", fx.motionBlur > 0 ? std::to_string(fx.motionBlur) : "Off");
  add(SideItem::Head, "", "Ink");
  add(SideItem::Choice, "ink", "Pattern", kInkNames[std::max(0, std::min(2, fx.ink))]);
  if (fx.ink) add(SideItem::Number, "inkSize", "Cell Size", std::to_string(fx.inkSize));
  add(SideItem::Head, "", "Frame");
  add(SideItem::Choice, "letterbox", "Letterbox", ratioName(fx.letterbox));
  add(SideItem::Number, "border", "Border", fx.border > 0 ? std::to_string(fx.border) : "Off");
  if (fx.border > 0) {
    add(SideItem::Info, "", "Border Color", hexColor(fx.borderColor));
    add(SideItem::Button, "borderFg", "Border Color from Foreground");
  }
  add(SideItem::Head, "", "Outline");
  add(SideItem::Toggle, "outline", "Outline", "", fx.outline);
  add(SideItem::Info, "", "Line Color", hexColor(fx.outlineColor));
  add(SideItem::Button, "outlineFg", "Line Color from Foreground");
  add(SideItem::Number, "outlineWidth", "Thickness", std::to_string(fx.outlineWidth));
  add(SideItem::Choice, "outlineEdges", "Lines On", kEdgeNames[std::max(0, std::min(2, fx.outlineEdges))]);
  add(SideItem::Choice, "outlinePos", "Position", kPosNames[std::max(0, std::min(1, fx.outlinePos))]);
  if (fx.outlineEdges == 2) add(SideItem::Number, "outlineAngle", "Crease Angle", num(fx.outlineAngle, 0));
  add(SideItem::Head, "", "Lens");
  add(SideItem::Choice, "lens", "Distortion", kLensNames[std::max(0, std::min(3, fx.lens))]);
  add(SideItem::Number, "lensAmount", "Amount", num(fx.lensAmount, 2));
  add(SideItem::Number, "chroma", "Chromatic Aberration", num(fx.chroma, 1));
  add(SideItem::Number, "vignette", "Vignette", num(fx.vignette, 2));
  add(SideItem::Head, "", "Output");
  add(SideItem::Toggle, "panel:campreview", "Camera Preview", "", cameraPreviewShown);
  add(SideItem::Button, "cam.renderImage", "Render Image");
}

double Editor::fxSideValue(const std::string& id) const
{
  const int ci = fxCamera();
  if (!ci) return 0;
  const CameraFx& fx = model().cameras[ci - 1].fx;
  if (id == "pixel") return fx.pixel;
  if (id == "colorBits") return fx.colorBits;
  if (id == "saturation") return fx.saturation;
  if (id == "scanlines") return fx.scanlines;
  if (id == "snap") return fx.snap;
  if (id == "affine") return fx.affine;
  if (id == "texBits") return fx.texBits;
  if (id == "drawDist") return fx.drawDist;
  if (id == "fogStart") return fx.fogStart;
  if (id == "fogEnd") return fx.fogEnd;
  if (id == "tones") return fx.tones;
  if (id == "outlineWidth") return fx.outlineWidth;
  if (id == "outlineAngle") return fx.outlineAngle;
  if (id == "lensAmount") return fx.lensAmount;
  if (id == "chroma") return fx.chroma;
  if (id == "vignette") return fx.vignette;
  if (id == "brightness") return fx.brightness;
  if (id == "contrast") return fx.contrast;
  if (id == "gamma") return fx.gamma;
  if (id == "celBands") return fx.celBands;
  if (id == "ao") return fx.ao;
  if (id == "aoRadius") return fx.aoRadius;
  if (id == "heightFog") return fx.heightFog;
  if (id == "heightFogLevel") return fx.heightFogLevel;
  if (id == "heightFogFade") return fx.heightFogFade;
  if (id == "dofBlur") return fx.dofBlur;
  if (id == "dofFocus") return fx.dofFocus;
  if (id == "dofRange") return fx.dofRange;
  if (id == "bloom") return fx.bloom;
  if (id == "bloomThreshold") return fx.bloomThreshold;
  if (id == "bloomRadius") return fx.bloomRadius;
  if (id == "grain") return fx.grain;
  if (id == "vhs") return fx.vhs;
  if (id == "motionBlur") return fx.motionBlur;
  if (id == "inkSize") return fx.inkSize;
  if (id == "border") return fx.border;
  return 0;
}

void Editor::editFx(const std::function<void(CameraFx&)>& fn, const std::string& label)
{
  const int ci = fxCamera();
  if (!ci) return;
  CameraFx& fx = camModel().cameras[ci - 1].fx;
  const CameraFx before = fx;
  fn(fx);
  if (sameFx(before, fx)) return;
  m_dirty = true;
  if (m_sideEditing) {
    m_sideLabel = label;
    m_sideNoKey = true;
    return;
  }
  // the effects are not animated: no Auto Keying of the camera
  const bool was = m_keyingNow;
  m_keyingNow = true;
  changed(label);
  m_keyingNow = was;
}

void Editor::fxSideSet(const std::string& id, double v)
{
  if (!(v == v)) return;
  auto whole = [&](int lo, int hi) { return std::max(lo, std::min(hi, int(std::lround(v)))); };
  auto real = [&](double lo, double hi) { return std::max(lo, std::min(hi, v)); };
  editFx([&](CameraFx& fx) {
    if (id == "pixel") fx.pixel = whole(1, 16);
    else if (id == "colorBits") fx.colorBits = whole(1, 8);
    else if (id == "saturation") fx.saturation = real(0, 2);
    else if (id == "scanlines") fx.scanlines = real(0, 1);
    else if (id == "snap") fx.snap = real(0, 16);
    else if (id == "affine") fx.affine = real(0, 1);
    else if (id == "texBits") fx.texBits = whole(1, 8);
    else if (id == "drawDist") fx.drawDist = real(0, 100000);
    else if (id == "fogStart") fx.fogStart = real(0, 100000);
    else if (id == "fogEnd") fx.fogEnd = real(0, 100000);
    else if (id == "tones") fx.tones = whole(2, 8);
    else if (id == "outlineWidth") fx.outlineWidth = whole(1, 8), fx.outline = true;
    else if (id == "outlineAngle") fx.outlineAngle = real(1, 179);
    else if (id == "lensAmount") fx.lensAmount = real(0, 1);
    else if (id == "chroma") fx.chroma = real(0, 8);
    else if (id == "vignette") fx.vignette = real(0, 1);
    else if (id == "brightness") fx.brightness = real(-1, 1);
    else if (id == "contrast") fx.contrast = real(0, 3);
    else if (id == "gamma") fx.gamma = real(0.2, 5);
    else if (id == "celBands") fx.celBands = v < 1.5 ? 0 : whole(2, 8);
    else if (id == "ao") fx.ao = real(0, 1);
    else if (id == "aoRadius") fx.aoRadius = whole(1, 8);
    else if (id == "heightFog") fx.heightFog = real(0, 1);
    else if (id == "heightFogLevel") fx.heightFogLevel = real(-100000, 100000);
    else if (id == "heightFogFade") fx.heightFogFade = real(0.01, 100000);
    else if (id == "dofBlur") fx.dofBlur = whole(0, 8);
    else if (id == "dofFocus") fx.dofFocus = real(0, 100000);
    else if (id == "dofRange") fx.dofRange = real(0.01, 100000);
    else if (id == "bloom") fx.bloom = real(0, 2);
    else if (id == "bloomThreshold") fx.bloomThreshold = real(0, 1);
    else if (id == "bloomRadius") fx.bloomRadius = whole(1, 8);
    else if (id == "grain") fx.grain = real(0, 1);
    else if (id == "vhs") fx.vhs = real(0, 1);
    else if (id == "motionBlur") fx.motionBlur = whole(0, 8);
    else if (id == "inkSize") fx.inkSize = whole(2, 16);
    else if (id == "border") fx.border = whole(0, 64);
    else return;
    fx.on = true;   // a value changed: the effects show
  }, "Camera Effects");
}

std::vector<MenuEntry> Editor::fxMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, bool checked) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.checked = checked;
    list.push_back(e);
  };
  const int ci = fxCamera();
  if (!ci) return list;
  const CameraFx& fx = model().cameras[ci - 1].fx;
  if (menu == "camera") {
    for (int i = 1; i <= int(model().cameras.size()); ++i)
      add("camactive:" + std::to_string(i), model().cameras[i - 1].name, i == ci);
  }
  else if (menu == "preset") {
    const std::string cur = fxPresetName(fx);
    const auto& presets = fxPresets();
    for (int i = 0; i < int(presets.size()); ++i)
      add("fxset:preset=" + std::to_string(i), presets[size_t(i)].name, presets[size_t(i)].name == cur);
  }
  else if (menu == "dither") {
    for (int i = 0; i < 3; ++i) add("fxset:dither=" + std::to_string(i), kDitherNames[i], fx.dither == i);
  }
  else if (menu == "filter") {
    add("fxset:filter=0", "Nearest", !fx.threePoint);
    add("fxset:filter=1", "3-Point (N64)", fx.threePoint);
  }
  else if (menu == "palMode") {
    for (int i = 0; i < 3; ++i) add("fxset:palMode=" + std::to_string(i), kPalModeNames[i], fx.palMode == i);
  }
  else if (menu == "outlineEdges") {
    for (int i = 0; i < 3; ++i) add("fxset:outlineEdges=" + std::to_string(i), kEdgeNames[i], fx.outlineEdges == i);
  }
  else if (menu == "outlinePos") {
    for (int i = 0; i < 2; ++i) add("fxset:outlinePos=" + std::to_string(i), kPosNames[i], fx.outlinePos == i);
  }
  else if (menu == "ink") {
    for (int i = 0; i < 3; ++i) add("fxset:ink=" + std::to_string(i), kInkNames[i], fx.ink == i);
  }
  else if (menu == "letterbox") {
    for (int i = 0; i < int(sizeof(kRatios) / sizeof(kRatios[0])); ++i)
      add("fxset:letterbox=" + std::to_string(i), kRatios[i].name, std::abs(kRatios[i].value - fx.letterbox) < 1e-6);
  }
  else if (menu == "lens") {
    for (int i = 0; i < 4; ++i) add("fxset:lens=" + std::to_string(i), kLensNames[i], fx.lens == i);
  }
  else if (menu == "palette") {
    if (paletteNames)
      for (const std::string& n : paletteNames()) add("fxset:palette=" + n, n, n == fx.palette);
  }
  return list;
}

bool Editor::fxAction(const std::string& id)
{
  if (id.rfind("fxset:", 0) == 0) {
    const std::string kv = id.substr(6);
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) return false;
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    const int n = std::atoi(v.c_str());
    if (k == "preset") {
      const auto& presets = fxPresets();
      if (n < 0 || n >= int(presets.size())) return false;
      editFx([&](CameraFx& fx) { fx = presets[size_t(n)].fx; }, "Camera Effects Preset");
      say("Camera effects: " + presets[size_t(n)].name);
      return true;
    }
    if (k != "dither" && k != "filter" && k != "palMode" && k != "palette" && k != "outlineEdges" &&
        k != "outlinePos" && k != "lens" && k != "ink" && k != "letterbox")
      return false;
    editFx([&](CameraFx& fx) {
      if (k == "ink") fx.ink = std::max(0, std::min(2, n));
      else if (k == "letterbox") fx.letterbox = kRatios[std::max(0, std::min(int(sizeof(kRatios) / sizeof(kRatios[0])) - 1, n))].value;
      else if (k == "dither") fx.dither = std::max(0, std::min(2, n));
      else if (k == "outlineEdges") fx.outlineEdges = std::max(0, std::min(2, n)), fx.outline = true;
      else if (k == "outlinePos") fx.outlinePos = std::max(0, std::min(1, n)), fx.outline = true;
      else if (k == "lens") fx.lens = std::max(0, std::min(3, n));
      else if (k == "filter") fx.threePoint = n == 1;
      else if (k == "palMode") fx.palMode = std::max(0, std::min(2, n));
      else fx.palette = v;
      fx.on = true;
    }, "Camera Effects");
    return true;
  }
  const std::string k = id.rfind("side:fx.", 0) == 0 ? id.substr(8) : id;
  if (!fxCamera()) return false;
  if (k == "on") editFx([](CameraFx& fx) { fx.on = !fx.on; }, "Camera Effects");
  else if (k == "fog") editFx([](CameraFx& fx) { fx.fog = !fx.fog; fx.on = fx.on || fx.fog; }, "Camera Effects");
  else if (k == "outline")
    editFx([](CameraFx& fx) { fx.outline = !fx.outline; fx.on = fx.on || fx.outline; }, "Camera Effects");
  else if (k == "tintReset") editFx([](CameraFx& fx) { fx.tint = 0xffffffffu; }, "Camera Effects");
  else if (k == "silhouette")
    editFx([](CameraFx& fx) { fx.silhouette = !fx.silhouette; fx.on = fx.on || fx.silhouette; }, "Camera Effects");
  else if (k == "silhouetteFg" || k == "borderFg") {
    if (!fgColor) return false;
    const uint32_t c = fgColor() | 0xff000000u;
    editFx([&](CameraFx& fx) {
      (k == "silhouetteFg" ? fx.silhouetteColor : fx.borderColor) = c;
      fx.on = true;
    }, "Camera Effects");
  }
  else if (k == "tintFg" || k == "fogFg" || k == "outlineFg") {
    if (!fgColor) return false;
    const uint32_t c = fgColor() | 0xff000000u;
    editFx([&](CameraFx& fx) {
      (k == "tintFg" ? fx.tint : k == "fogFg" ? fx.fogColor : fx.outlineColor) = c;
      fx.on = true;
    }, "Camera Effects");
  }
  else return false;
  return true;
}

} // namespace model3d
