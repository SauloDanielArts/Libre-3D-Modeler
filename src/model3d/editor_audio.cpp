// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
//
// The audio timeline: the sound bank, the tracks and their clips (the Audio
// tab and the Audio panel above the timeline).

#include "model3d/editor.h"

#include "model3d/audio.h"
#include "model3d/canvas.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>

namespace model3d {

namespace {

std::string seconds(double s)
{
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%.2f s", s);
  return buf;
}

std::string num(double x, int dec)
{
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.*f", dec, x);
  return buf;
}

std::string upper(std::string s)
{
  for (char& c : s)
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
  return s;
}

} // namespace

// ===== the sounds =====

std::shared_ptr<const Pcm> Editor::soundPcm(const std::string& key) const
{
  auto it = m_pcm.find(key);
  if (it != m_pcm.end()) return it->second;
  const std::string* bytes = nullptr;
  auto nw = m_newSounds.find(key);
  if (nw != m_newSounds.end() && !nw->second.empty()) bytes = &nw->second;
  else if (soundBytes) bytes = soundBytes(key);
  std::shared_ptr<const Pcm> p;
  if (bytes) {
    auto d = std::make_shared<Pcm>();
    std::string error;
    if (decodeSound(*bytes, *d, error)) p = d;
  }
  m_pcm[key] = p;   // a sound that cannot be decoded is not tried again
  return p;
}

PcmLookup Editor::pcmLookup() const
{
  return [this](const std::string& key) { return soundPcm(key); };
}

bool Editor::hasAudio() const
{
  const Audio& a = model().audio;
  for (const AudioClip& c : a.clips)
    if (trackHeard(a, c.track)) return true;
  return false;
}

std::vector<float> Editor::audioMix(double secs) const
{
  return mixRange(model().audio, pcmLookup(), std::max(1, fps), secs);
}

std::string Editor::newSoundKey() const
{
  for (int i = 1;; ++i) {
    const std::string k = "sound" + std::to_string(i);
    bool used = findSound(model().audio, k) != nullptr || m_newSounds.count(k) > 0;
    if (!used && soundBytes && soundBytes(k)) used = true;
    if (!used) return k;
  }
}

bool Editor::importSound(const std::string& name, const std::string& bytes)
{
  auto p = std::make_shared<Pcm>();
  std::string error;
  if (!decodeSound(bytes, *p, error)) {
    say("Import Sound: " + name + ": " + error);
    return false;
  }
  const std::string key = newSoundKey();
  m_newSounds[key] = bytes;
  m_pcm[key] = p;
  Audio& a = editModelRef().audio;
  SoundInfo s;
  s.key = key;
  s.name = name;
  s.seconds = p->seconds();
  a.sounds.push_back(s);
  m_selSound = int(a.sounds.size());
  // like Blender, the new sound goes on the timeline at the current frame
  addClipOf(m_selSound, false);
  say("Imported " + name + " (" + seconds(s.seconds) + ", " + soundFormat(bytes) + ") at frame " +
      std::to_string(m_frame));
  return true;
}

void Editor::addClipOf(int sound, bool commitNow)
{
  Audio& a = editModelRef().audio;
  if (sound < 1 || sound > int(a.sounds.size())) return;
  if (a.tracks.empty()) {
    AudioTrack t;
    t.name = "Audio 1";
    a.tracks.push_back(t);
  }
  int track = m_selTrack >= 1 && m_selTrack <= int(a.tracks.size()) ? m_selTrack - 1 : 0;
  const SoundInfo& s = a.sounds[size_t(sound - 1)];
  AudioClip c;
  c.sound = s.key;
  c.start = m_frame;
  c.length = s.seconds;
  // a clip already there: the next track that is free at this time
  const double f = std::max(1, fps);
  auto busy = [&](int t) {
    for (const AudioClip& o : a.clips)
      if (o.track == t && o.start < clipEndFrame(c, f) && clipEndFrame(o, f) > c.start) return true;
    return false;
  };
  while (busy(track)) ++track;
  while (track >= int(a.tracks.size())) {
    AudioTrack t;
    t.name = "Audio " + std::to_string(a.tracks.size() + 1);
    a.tracks.push_back(t);
  }
  c.track = track;
  a.clips.push_back(c);
  m_selClip = int(a.clips.size());
  m_selTrack = track + 1;
  audioShown = true;
  timelineShown = true;
  changed(commitNow ? "Add Sound Clip" : "Import Sound");
}

void Editor::removeSound(int sound)
{
  Audio& a = editModelRef().audio;
  if (sound < 1 || sound > int(a.sounds.size())) return;
  const std::string key = a.sounds[size_t(sound - 1)].key;
  const std::string name = a.sounds[size_t(sound - 1)].name;
  a.clips.erase(std::remove_if(a.clips.begin(), a.clips.end(), [&](const AudioClip& c) { return c.sound == key; }),
                a.clips.end());
  a.sounds.erase(a.sounds.begin() + (sound - 1));
  m_newSounds[key] = std::string();   // the document drops the file
  m_pcm.erase(key);
  m_selSound = std::min(m_selSound, int(a.sounds.size()));
  m_selClip = 0;
  changed("Remove Sound");
  say("Removed the sound " + name + " and its clips");
}

// ===== clips =====

bool Editor::clipSelected() const { return m_selClip >= 1 && m_selClip <= int(model().audio.clips.size()); }

bool Editor::splitClip(int clip, int frame)
{
  Audio& a = editModelRef().audio;
  if (clip < 1 || clip > int(a.clips.size())) return false;
  const double f = std::max(1, fps);
  AudioClip c = a.clips[size_t(clip - 1)];
  if (frame <= c.start || frame >= clipEndFrame(c, f)) {
    say("Split: the current frame must be inside the clip");
    return false;
  }
  const double cut = (frame - c.start) / f;
  AudioClip right = c;
  right.start = frame;
  right.offset = c.offset + cut;
  right.length = c.length - cut;
  right.fadeIn = 0;
  c.length = cut;
  c.fadeOut = 0;
  a.clips[size_t(clip - 1)] = c;
  a.clips.push_back(right);
  m_selClip = int(a.clips.size());
  changed("Split Clip");
  return true;
}

void Editor::deleteClip(int clip)
{
  Audio& a = editModelRef().audio;
  if (clip < 1 || clip > int(a.clips.size())) return;
  a.clips.erase(a.clips.begin() + (clip - 1));
  m_selClip = 0;
  changed("Delete Clip");
}

void Editor::duplicateClip(int clip)
{
  Audio& a = editModelRef().audio;
  if (clip < 1 || clip > int(a.clips.size())) {
    say("Duplicate Clip: select a clip first");
    return;
  }
  // the copy goes right after the clip, on its track
  AudioClip c = a.clips[size_t(clip - 1)];
  c.start = int(std::ceil(clipEndFrame(c, std::max(1, fps)) - 1e-6));
  a.clips.push_back(c);
  m_selClip = int(a.clips.size());
  changed("Duplicate Clip");
}

// the nearest edge of another clip, or the current frame, near fr (-1 = none)
double Editor::snapFrame(double fr, int skipClip) const
{
  if (!m_audioSnap) return -1;
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  double best = -1, bestD = ui(8) / std::max(0.01, fw);
  auto test = [&](double t) {
    if (std::abs(t - fr) < bestD) {
      bestD = std::abs(t - fr);
      best = t;
    }
  };
  test(m_frame);
  const Audio& a = model().audio;
  const double f = std::max(1, fps);
  for (int i = 1; i <= int(a.clips.size()); ++i)
    if (i != skipClip) {
      test(a.clips[size_t(i - 1)].start);
      test(clipEndFrame(a.clips[size_t(i - 1)], f));
    }
  return best;
}

void Editor::addTrack()
{
  Audio& a = editModelRef().audio;
  AudioTrack t;
  t.name = "Audio " + std::to_string(a.tracks.size() + 1);
  a.tracks.push_back(t);
  m_selTrack = int(a.tracks.size());
  audioShown = true;
  timelineShown = true;
  changed("Add Track");
}

void Editor::removeTrack(int track)
{
  Audio& a = editModelRef().audio;
  if (track < 1 || track > int(a.tracks.size())) return;
  a.clips.erase(std::remove_if(a.clips.begin(), a.clips.end(), [&](const AudioClip& c) { return c.track == track - 1; }),
                a.clips.end());
  for (AudioClip& c : a.clips)
    if (c.track > track - 1) --c.track;
  a.tracks.erase(a.tracks.begin() + (track - 1));
  m_selTrack = std::min(m_selTrack, int(a.tracks.size()));
  m_selClip = 0;
  changed("Remove Track");
}

// ===== the Audio tab =====

void Editor::audioSideRows(std::vector<SideItem>& rows) const
{
  auto add = [&](SideItem::Kind kind, const std::string& id, const std::string& label, const std::string& value = "",
                 int index = -1, bool on = false) {
    SideItem it;
    it.kind = kind;
    it.id = id.empty() ? id : "au." + id;
    it.label = label;
    it.value = value;
    it.index = index;
    it.on = on;
    rows.push_back(it);
  };
  const Audio& a = model().audio;
  add(SideItem::Toggle, "panel", "Audio Tracks on the Timeline", "", -1, audioShown);
  add(SideItem::Head, "", "Sounds");
  for (int i = 1; i <= int(a.sounds.size()); ++i) {
    const SoundInfo& s = a.sounds[size_t(i - 1)];
    add(SideItem::Toggle, "sound:" + std::to_string(i), s.name, seconds(s.seconds), -1, m_selSound == i);
  }
  if (a.sounds.empty()) add(SideItem::Info, "", "No sounds: WAV, OGG, MP3, FLAC, MIDI");
  add(SideItem::Button, "import", "Import Sound...");
  if (m_selSound >= 1 && m_selSound <= int(a.sounds.size())) {
    add(SideItem::Button, "place", "Add to the Timeline at this Frame");
    add(SideItem::Button, "removeSound", "Remove Sound");
  }
  add(SideItem::Head, "", "Tracks");
  for (int i = 1; i <= int(a.tracks.size()); ++i) {
    const AudioTrack& t = a.tracks[size_t(i - 1)];
    std::string v = t.mute ? "muted" : t.solo ? "solo" : "";
    add(SideItem::Toggle, "track:" + std::to_string(i), t.name, v, -1, m_selTrack == i);
  }
  add(SideItem::Button, "addTrack", "Add Track");
  if (m_selTrack >= 1 && m_selTrack <= int(a.tracks.size())) {
    const AudioTrack& t = a.tracks[size_t(m_selTrack - 1)];
    add(SideItem::Text, "trackName", "Name", t.name);
    add(SideItem::Number, "trackVolume", "Volume", num(t.volume, 2));
    add(SideItem::Toggle, "mute", "Mute", "", -1, t.mute);
    add(SideItem::Toggle, "solo", "Solo", "", -1, t.solo);
    add(SideItem::Button, "removeTrack", "Remove Track");
  }
  if (clipSelected()) {
    const AudioClip& c = a.clips[size_t(m_selClip - 1)];
    const SoundInfo* s = findSound(a, c.sound);
    add(SideItem::Head, "", "Clip");
    add(SideItem::Info, "", "Sound", s ? s->name : c.sound);
    add(SideItem::Number, "start", "Start Frame", std::to_string(c.start));
    add(SideItem::Number, "offset", "Cut at Start", seconds(c.offset));
    add(SideItem::Number, "length", "Length", seconds(c.length));
    add(SideItem::Number, "volume", "Volume", num(c.volume, 2));
    add(SideItem::Number, "fadeIn", "Fade In", seconds(c.fadeIn));
    add(SideItem::Number, "fadeOut", "Fade Out", seconds(c.fadeOut));
    add(SideItem::Button, "split", "Split at this Frame (K)");
    add(SideItem::Button, "deleteClip", "Delete Clip (X)");
  }
  add(SideItem::Head, "", "Output");
  add(SideItem::Button, "export", "Export Audio Mix (.wav)...");
  add(SideItem::Info, "", "Videos (Render Animation) take the mix too.");
}

double Editor::audioSideValue(const std::string& id, int) const
{
  const Audio& a = model().audio;
  if (id == "trackVolume" && m_selTrack >= 1 && m_selTrack <= int(a.tracks.size())) return a.tracks[size_t(m_selTrack - 1)].volume;
  if (!clipSelected()) return 0;
  const AudioClip& c = a.clips[size_t(m_selClip - 1)];
  if (id == "start") return c.start;
  if (id == "offset") return c.offset;
  if (id == "length") return c.length;
  if (id == "volume") return c.volume;
  if (id == "fadeIn") return c.fadeIn;
  if (id == "fadeOut") return c.fadeOut;
  return 0;
}

void Editor::audioSideSet(const std::string& id, int, double v)
{
  if (!(v == v)) return;
  Audio& a = editModelRef().audio;
  std::string label;
  if (id == "trackVolume") {
    if (m_selTrack < 1 || m_selTrack > int(a.tracks.size())) return;
    a.tracks[size_t(m_selTrack - 1)].volume = std::max(0.0, std::min(4.0, v));
    label = "Track Volume";
  }
  else {
    if (!clipSelected()) return;
    AudioClip& c = a.clips[size_t(m_selClip - 1)];
    const SoundInfo* s = findSound(a, c.sound);
    const double total = s ? s->seconds : c.offset + c.length;
    if (id == "start") c.start = std::max(1, int(std::lround(v)));
    else if (id == "offset") {
      const double end = c.offset + c.length;
      c.offset = std::max(0.0, std::min(end - 0.01, v));
      c.length = end - c.offset;
    }
    else if (id == "length") c.length = std::max(0.01, std::min(total - c.offset, v));
    else if (id == "volume") c.volume = std::max(0.0, std::min(4.0, v));
    else if (id == "fadeIn") c.fadeIn = std::max(0.0, std::min(c.length, v));
    else if (id == "fadeOut") c.fadeOut = std::max(0.0, std::min(c.length, v));
    else return;
    label = "Clip";
  }
  m_dirty = true;
  if (m_sideEditing) m_sideLabel = label;
  else changed(label);
}

std::string Editor::audioSideText(const std::string& id) const
{
  const Audio& a = model().audio;
  if (id == "trackName" && m_selTrack >= 1 && m_selTrack <= int(a.tracks.size())) return a.tracks[size_t(m_selTrack - 1)].name;
  return "";
}

void Editor::audioSideSetText(const std::string& id, const std::string& text)
{
  Audio& a = editModelRef().audio;
  if (id != "trackName" || m_selTrack < 1 || m_selTrack > int(a.tracks.size()) || text.empty()) return;
  std::string s = text;
  for (char& c : s)
    if (c == '\r' || c == '\n') c = ' ';
  a.tracks[size_t(m_selTrack - 1)].name = s;
  changed("Rename Track");
}

bool Editor::audioAction(const std::string& id)
{
  Audio& a = editModelRef().audio;
  if (id == "panel") {
    audioShown = !audioShown;
    if (audioShown) timelineShown = true;
  }
  else if (id == "import") {
    if (onImportSound) onImportSound();
    else say("Import Sound: not available here");
    return true;
  }
  else if (id == "export") {
    if (onExportAudio) onExportAudio();
    else say("Export Audio Mix: not available here");
    return true;
  }
  else if (id.rfind("sound:", 0) == 0) m_selSound = std::atoi(id.c_str() + 6);
  else if (id.rfind("track:", 0) == 0) {
    m_selTrack = std::atoi(id.c_str() + 6);
    audioShown = true;
    timelineShown = true;
  }
  else if (id == "place") addClipOf(m_selSound, true);
  else if (id == "removeSound") removeSound(m_selSound);
  else if (id == "addTrack") addTrack();
  else if (id == "removeTrack") removeTrack(m_selTrack);
  else if (id == "mute" || id == "solo") {
    if (m_selTrack < 1 || m_selTrack > int(a.tracks.size())) return false;
    AudioTrack& t = a.tracks[size_t(m_selTrack - 1)];
    if (id == "mute") t.mute = !t.mute;
    else t.solo = !t.solo;
    changed(id == "mute" ? "Mute Track" : "Solo Track");
  }
  else if (id == "split") {
    if (!clipSelected()) say("Split: select a clip first");
    else splitClip(m_selClip, m_frame);
  }
  else if (id == "deleteClip") {
    if (!clipSelected()) say("Delete Clip: select a clip first");
    else deleteClip(m_selClip);
  }
  else if (id == "duplicate") duplicateClip(m_selClip);
  else if (id.rfind("tool", 0) == 0) {
    static const char* names[] = {"toolSelect", "toolRazor", "toolSpacer", "toolRipple", "toolSlip"};
    static const char* help[] = {
      "Select: drag a clip to move it, drag an edge to trim it",
      "Razor: click a clip to cut it there",
      "Spacer: drag to move every clip after the point (Shift: only this track)",
      "Ripple: trim an edge and the next clips of the track follow",
      "Slip: drag a clip to slide its sound; its place and length stay"};
    for (int i = 0; i < 5; ++i)
      if (id == names[i]) {
        m_audioTool = i;
        say(help[i]);
      }
  }
  else if (id == "snap") m_audioSnap = !m_audioSnap;
  else if (id == "fadeInT" || id == "fadeOutT") {
    if (!clipSelected()) {
      say("Fade: select a clip first");
      return true;
    }
    // on: half a second (at most half the clip); off: no fade
    AudioClip& c = a.clips[size_t(m_selClip - 1)];
    double& fade = id == "fadeInT" ? c.fadeIn : c.fadeOut;
    fade = fade > 0 ? 0 : std::min(0.5, c.length / 2);
    changed(id == "fadeInT" ? "Fade In" : "Fade Out");
  }
  else if (id == "volDown" || id == "volUp" || id == "volReset") {
    // the selected track, else the track of the selected clip, else the first track
    int t = m_selTrack;
    if ((t < 1 || t > int(a.tracks.size())) && clipSelected()) t = a.clips[size_t(m_selClip - 1)].track + 1;
    if (t < 1 || t > int(a.tracks.size())) t = a.tracks.empty() ? 0 : 1;
    if (!t) return true;
    m_selTrack = t;
    double& v = a.tracks[size_t(t - 1)].volume;
    v = id == "volReset" ? 1.0 : std::max(0.0, std::min(4.0, std::lround((v + (id == "volUp" ? 0.1 : -0.1)) * 10) / 10.0));
    changed("Track Volume");
    say("Track Volume: " + std::to_string(int(std::lround(v * 100))) + "%");
  }
  else return false;
  m_dirty = true;
  return true;
}

std::vector<MenuEntry> Editor::audioMenu(const std::string& menu) const
{
  std::vector<MenuEntry> list;
  auto add = [&](const std::string& id, const std::string& text, const std::string& key = "", bool enabled = true) {
    MenuEntry e;
    e.id = id;
    e.text = text;
    e.shortcut = key;
    e.enabled = enabled;
    list.push_back(e);
  };
  if (menu == "panel") {
    const bool clip = clipSelected();
    add("side:au.split", "Split Clip at this Frame", "K", clip);
    add("side:au.deleteClip", "Delete Clip", "X", clip);
    add("side:au.duplicate", "Duplicate Clip", "", clip);
    add("side:au.fadeInT", "Fade In On / Off", "", clip);
    add("side:au.fadeOutT", "Fade Out On / Off", "", clip);
    add("", "");
    add("side:au.toolSelect", "Select Tool");
    add("side:au.toolRazor", "Razor Tool");
    add("side:au.toolSpacer", "Spacer Tool");
    add("side:au.toolRipple", "Ripple Tool");
    add("side:au.toolSlip", "Slip Tool");
    add("side:au.snap", m_audioSnap ? "Snap: On" : "Snap: Off");
    add("", "");
    add("side:au.import", "Import Sound...");
    add("side:au.addTrack", "Add Track");
    add("side:au.removeTrack", "Remove Track", "", m_selTrack >= 1 && m_selTrack <= int(model().audio.tracks.size()));
    add("", "");
    add("side:au.export", "Export Audio Mix (.wav)...");
  }
  return list;
}

// ===== the Audio panel (above the timeline) =====

// at most kAudioRows, and never so many that the view loses the sidebar tabs
int Editor::audioRows() const
{
  const int top = sideOpen ? sideTabsBottom() + ui(4) : ui(120);
  const int room = m_h - kFootH - ui(kTimelineH) - (graphShown ? graphH() : 0) - ui(kAudioHeadH) - 2 - top;
  return std::max(1, std::min({kAudioRows, int(model().audio.tracks.size()), room / ui(kTrackH)}));
}

int Editor::audioH() const
{
  if (!audioShown) return 0;
  return ui(kAudioHeadH) + audioRows() * ui(kTrackH) + 2;
}

void Editor::audioGeom(int& y0, int& y1, int& rows, int& first) const
{
  y1 = m_h - kFootH - ui(kTimelineH);
  y0 = y1 - audioH();
  const int n = int(model().audio.tracks.size());
  rows = audioRows();
  first = std::max(0, std::min(std::max(0, n - rows), m_audioScroll));
}

bool Editor::overAudio(double x, double y) const
{
  if (!timelineShown || !audioShown || sideContains(x, y)) return false;
  int y0, y1, rows, first;
  audioGeom(y0, y1, rows, first);
  return y >= y0 && y < y1;
}

// the screen x of a (fractional) frame of the timeline
double Editor::frameX(double f) const
{
  int x0, x1, y0, first, shown;
  double fw;
  timelineGeom(x0, x1, y0, first, shown, fw);
  return x0 + (f - first) * fw;
}

int Editor::clipAt(double x, double y, int& edge) const
{
  edge = 0;
  int y0, y1, rows, first;
  audioGeom(y0, y1, rows, first);
  const int ty = y0 + ui(kAudioHeadH);
  if (y < ty) return 0;
  const int row = int((y - ty) / ui(kTrackH)) + first;
  const Audio& a = model().audio;
  const double f = std::max(1, fps);
  // the selected clip first: it is drawn on top
  for (int pass = 0; pass < 2; ++pass)
    for (int i = int(a.clips.size()); i >= 1; --i) {
      if ((pass == 0) != (i == m_selClip)) continue;
      const AudioClip& c = a.clips[size_t(i - 1)];
      if (c.track != row) continue;
      const double cx0 = frameX(c.start), cx1 = frameX(clipEndFrame(c, f));
      if (x < cx0 || x >= std::max(cx0 + 3, cx1)) continue;
      const double e = std::min(double(ui(5)), (cx1 - cx0) / 3);
      if (x < cx0 + e) edge = -1;
      else if (x >= cx1 - e) edge = 1;
      return i;
    }
  return 0;
}

bool Editor::audioDown(const MouseEvent& ev)
{
  int y0, y1, rows, first;
  audioGeom(y0, y1, rows, first);
  const Audio& a = model().audio;
  // the header: Import, Add Track; the rest of it does nothing
  if (ev.y < y0 + ui(kAudioHeadH)) {
    for (const HeaderItem& b : audioItems())
      if (ev.x >= b.x && ev.x < b.x + b.w && ev.y >= b.y && ev.y < b.y + b.h) return runAction(b.id) || true;
    return true;
  }
  const int row = int((ev.y - y0 - ui(kAudioHeadH)) / ui(kTrackH)) + first;
  if (ev.button == Button::Right) {
    int edge;
    if (const int c = clipAt(ev.x, ev.y, edge)) m_selClip = c;
    if (row >= 0 && row < int(a.tracks.size())) m_selTrack = row + 1;
    pendingMenu = "audio";
    m_dirty = true;
    return true;
  }
  // the Mute and Solo buttons at the right end of the row, after the frames
  if (row >= 0 && row < int(a.tracks.size())) {
    const int bx = m_w - 6 - 2 * ui(14);
    if (ev.x >= bx) {
      m_selTrack = row + 1;
      return audioAction(ev.x < bx + ui(14) ? "mute" : "solo");
    }
  }
  int tx0, tx1, ty0, firstF, shown;
  double fw;
  timelineGeom(tx0, tx1, ty0, firstF, shown, fw);
  const int edgeFrame = int(std::lround((ev.x - tx0) / fw)) + firstF;   // the nearest frame edge
  int edge = 0;
  const int c = clipAt(ev.x, ev.y, edge);
  if (m_audioTool == kAudSpacer && !a.clips.empty()) {
    // the Spacer moves every clip from the point on (Shift: of this track only)
    m_aud = ClipDrag();
    m_aud.on = true;
    m_aud.kind = 4;
    m_aud.x0 = ev.x;
    m_aud.y0 = ev.y;
    m_aud.frame0 = edgeFrame;
    m_aud.track = ev.mods.shift && row >= 0 && row < int(a.tracks.size()) ? row : -1;
    m_aud.all = a.clips;
    m_selClip = c;
    m_dirty = true;
    return true;
  }
  if (!c) {
    m_selClip = 0;
    if (row >= 0 && row < int(a.tracks.size())) m_selTrack = row + 1;
    goFrame(timelineFrameAt(ev.x));
    // a drag goes on through the frames, as on a ruler
    m_aud = ClipDrag();
    m_aud.on = true;
    m_aud.kind = 6;
    m_aud.frame0 = timelineFrameAt(ev.x);
    m_dirty = true;
    return true;
  }
  m_selClip = c;
  m_selTrack = a.clips[size_t(c - 1)].track + 1;
  if (m_audioTool == kAudRazor) {
    // the Razor cuts the clip at the frame clicked (snapped like a drag)
    const double sn = snapFrame(edgeFrame, c);
    splitClip(c, sn >= 0 ? int(std::lround(sn)) : edgeFrame);
    m_dirty = true;
    return true;
  }
  m_aud = ClipDrag();
  m_aud.on = true;
  m_aud.kind = m_audioTool == kAudSlip ? 5 : edge < 0 ? 2 : edge > 0 ? 3 : 1;
  m_aud.ripple = m_audioTool == kAudRipple && edge != 0;
  m_aud.x0 = ev.x;
  m_aud.y0 = ev.y;
  m_aud.orig = a.clips[size_t(c - 1)];
  m_aud.all = a.clips;
  m_aud.frame0 = timelineFrameAt(ev.x);   // a click without a drag goes to this frame
  m_dirty = true;
  return true;
}

void Editor::audioDragTo(const MouseEvent& ev)
{
  if (!m_aud.on) return;
  int x0, x1, ty0, firstF, shown;
  double fw;
  timelineGeom(x0, x1, ty0, firstF, shown, fw);
  const int d = int(std::lround((ev.x - m_aud.x0) / fw));
  Audio& a = editModelRef().audio;
  const double fr = std::max(1, fps);
  if (m_aud.kind == 4) {
    // Spacer: the clips from frame0 on move by d, never over the clips before them
    a.clips = m_aud.all;
    auto moves = [&](const AudioClip& k) { return k.start >= m_aud.frame0 && (m_aud.track < 0 || k.track == m_aud.track); };
    int minD = INT_MIN;
    for (const AudioClip& m : a.clips) {
      if (!moves(m)) continue;
      minD = std::max(minD, 1 - m.start);
      for (const AudioClip& u : a.clips)
        if (!moves(u) && u.track == m.track && u.start < m.start)
          minD = std::max(minD, int(std::ceil(clipEndFrame(u, fr) - 1e-6)) - m.start);
    }
    const int dd = std::max(d, minD);
    for (AudioClip& m : a.clips)
      if (moves(m)) m.start += dd;
    if (dd != 0) m_aud.moved = true;
    m_dirty = true;
    return;
  }
  if (m_aud.kind == 6) {
    const int f = timelineFrameAt(ev.x);
    if (f != m_frame) goFrame(f);
    m_aud.frame0 = f;
    return;
  }
  if (!clipSelected()) return;
  a.clips = m_aud.all;
  AudioClip& c = a.clips[size_t(m_selClip - 1)];
  const AudioClip& o = m_aud.orig;
  const double f = std::max(1, fps);
  const SoundInfo* s = findSound(a, o.sound);
  const double total = s ? s->seconds : o.offset + o.length;
  // Ripple: the clips after the trimmed one, on its track, move by delta frames
  auto rippleAfter = [&](const AudioClip& from, int delta) {
    const double end = clipEndFrame(from, f);
    for (int i = 1; i <= int(a.clips.size()); ++i)
      if (i != m_selClip && a.clips[size_t(i - 1)].track == from.track && a.clips[size_t(i - 1)].start >= end - 1e-6)
        a.clips[size_t(i - 1)].start = std::max(1, a.clips[size_t(i - 1)].start + delta);
  };
  c = o;
  if (m_aud.kind == 1) {
    c.start = std::max(1, o.start + d);
    // Snap: the start or the end goes to a near edge
    const double len = o.length * f;
    const double s0 = snapFrame(c.start, m_selClip), s1 = snapFrame(c.start + len, m_selClip);
    if (s0 >= 0 && (s1 < 0 || std::abs(s0 - c.start) <= std::abs(s1 - c.start - len)))
      c.start = std::max(1, int(std::lround(s0)));
    else if (s1 >= 0)
      c.start = std::max(1, int(std::lround(s1 - len)));
    int y0, y1, rows, first;
    audioGeom(y0, y1, rows, first);
    const int row = int(std::floor((ev.y - y0 - ui(kAudioHeadH)) / ui(kTrackH))) + first;
    c.track = std::max(0, std::min(int(a.tracks.size()) - 1, row));
  }
  else if (m_aud.kind == 2) {
    // the start moves; what was before it is cut (or comes back)
    const double minLen = 1 / f;
    const double sn = snapFrame(o.start + d, m_selClip);
    double cut = (sn >= 0 ? std::lround(sn) - o.start : d) / f;
    cut = std::max(-o.offset, std::min(o.length - minLen, cut));
    const int df = std::max(1, o.start + int(std::lround(cut * f))) - o.start;
    c.offset = o.offset + df / f;
    c.length = o.length - df / f;
    if (m_aud.ripple) rippleAfter(o, -df);   // the clip stays; the next ones close the gap
    else c.start = o.start + df;
  }
  else if (m_aud.kind == 3) {
    const double sn = m_aud.ripple ? -1 : snapFrame(o.start + o.length * f + d, m_selClip);
    const double len = sn >= 0 ? (sn - o.start) / f : o.length + d / f;
    c.length = std::max(1 / f, std::min(total - o.offset, len));
    if (m_aud.ripple) rippleAfter(o, int(std::lround(clipEndFrame(c, f) - clipEndFrame(o, f))));
  }
  else if (m_aud.kind == 5)
    // Slip: the sound slides inside the clip
    c.offset = std::max(0.0, std::min(std::max(0.0, total - o.length), o.offset - d / f));
  if (c.start != o.start || c.length != o.length || c.track != o.track || c.offset != o.offset) m_aud.moved = true;
  m_dirty = true;
}

void Editor::audioDragEnd(bool cancel)
{
  if (!m_aud.on) return;
  if (cancel && m_aud.moved) editModelRef().audio.clips = m_aud.all;
  const bool moved = m_aud.moved && !cancel;
  const int kind = m_aud.kind, clicked = m_aud.frame0;
  m_aud = ClipDrag();
  m_dirty = true;
  if (!moved && !cancel && kind != 4 && clicked >= 1 && clicked != m_frame) goFrame(clicked);
  if (moved) changed(kind == 1 ? "Move Clip" : kind == 4 ? "Move Clips" : kind == 5 ? "Slip Clip" : "Trim Clip");
}

bool Editor::audioKeyDown(const KeyEvent& ev)
{
  if (!clipSelected() || ev.mods.ctrl || ev.mods.alt) return false;
  // only while the mouse is over the Audio panel, or the Audio tab is open
  if (!overAudio(m_mx, m_my) && !(sideOpen && sideTab == "audio")) return false;
  if (ev.key == "k" && !ev.mods.shift) return splitClip(m_selClip, m_frame) || true;
  if (ev.key == "x" || ev.key == "delete") {
    deleteClip(m_selClip);
    return true;
  }
  return false;
}

std::vector<HeaderItem> Editor::audioItems() const
{
  std::vector<HeaderItem> list;
  if (!timelineShown || !audioShown) return list;
  int y0, y1, rows, first;
  audioGeom(y0, y1, rows, first);
  auto textW = [&](const std::string& s) { return (textWidth ? textWidth(s) : int(s.size()) * 6) + 7 * uiScale; };
  // the right end: the time (current / total, as hh:mm:ss:ff) and Hide
  const int f = std::max(1, fps);
  auto tc = [&](int frames) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d:%02d", frames / f / 3600, frames / f / 60 % 60, frames / f % 60, frames % f);
    return std::string(buf);
  };
  const std::string time = tc(std::max(0, m_frame - 1)) + " / " + tc(frameCount());
  const int hideX = m_w - 8 - textW("Hide"), timeX = hideX - ui(6) - textW(time);
  int x = 8 + textW("Audio") + ui(6);
  bool full = false;
  auto add = [&](const std::string& id, const std::string& text, bool on, const std::string& tip, int gap = 2) {
    HeaderItem it;
    it.id = id;
    it.x = x;
    it.y = y0 + 1;
    it.w = text.empty() ? ui(18) : textW(text);
    it.h = ui(kAudioHeadH) - 2;
    it.text = text;
    it.on = on;
    it.tip = tip;
    if (full || it.x + it.w > timeX - ui(4)) {   // no room: the right click menu has them all
      full = true;
      return;
    }
    list.push_back(it);
    x += it.w + ui(gap);
  };
  add("side:au.import", "Import Sound", false, "Import Sound\nWAV, OGG, MP3, FLAC or MIDI, at the current frame");
  add("side:au.addTrack", "Add Track", false, "Add Track\na new row for sounds", 8);
  // the tools, as in video editors
  add("side:au.toolSelect", "", m_audioTool == kAudSelect, "Select Tool\ndrag a clip to move it, drag an edge to trim it");
  add("side:au.toolRazor", "", m_audioTool == kAudRazor, "Razor Tool\nclick a clip to cut it there");
  add("side:au.toolSpacer", "", m_audioTool == kAudSpacer, "Spacer Tool\ndrag to move every clip after the point\n(Shift: only the clips of this track)");
  add("side:au.toolRipple", "", m_audioTool == kAudRipple, "Ripple Tool\ntrim an edge and the next clips of the track follow");
  add("side:au.toolSlip", "", m_audioTool == kAudSlip, "Slip Tool\ndrag a clip to slide its sound; its place and length stay");
  add("side:au.snap", "", m_audioSnap, "Snap\nclip edges go to the edges of other clips and the current frame", 8);
  // the selected clip
  add("side:au.split", "Split", false, "Split Clip (K)\nat the current frame");
  add("side:au.deleteClip", "Delete", false, "Delete Clip (X)");
  add("side:au.duplicate", "Duplicate", false, "Duplicate Clip\na copy right after it");
  add("side:au.fadeInT", "Fade In", clipSelected() && model().audio.clips[size_t(m_selClip - 1)].fadeIn > 0, "Fade In\non: the clip starts silent and grows (0.5 s)");
  add("side:au.fadeOutT", "Fade Out", clipSelected() && model().audio.clips[size_t(m_selClip - 1)].fadeOut > 0, "Fade Out\non: the clip ends silent (0.5 s)", 8);
  // the volume of the selected track
  const Audio& a = model().audio;
  const int t = m_selTrack >= 1 && m_selTrack <= int(a.tracks.size()) ? m_selTrack : a.tracks.empty() ? 0 : 1;
  const std::string vol = t ? std::to_string(int(std::lround(a.tracks[size_t(t - 1)].volume * 100))) + "%" : "--";
  add("side:au.volDown", "-", false, "Track Volume Down\n10% less for the selected track");
  add("side:au.volReset", "Vol " + vol, false, "Track Volume\nof the selected track; click for 100%");
  add("side:au.volUp", "+", false, "Track Volume Up\n10% more for the selected track");
  HeaderItem tm;
  tm.id = "tl:frame";   // a click types the frame, as the frame box of the timeline
  tm.entry = true;
  tm.x = timeX;
  tm.y = y0 + 1;
  tm.w = textW(time);
  tm.h = ui(kAudioHeadH) - 2;
  tm.text = time;
  tm.tip = "Time\nthe current frame / the length of the animation (hours:minutes:seconds:frames)\nclick to type a frame";
  list.push_back(tm);
  tm.id = "side:au.panel";
  tm.entry = false;
  tm.x = hideX;
  tm.w = textW("Hide");
  tm.text = "Hide";
  tm.tip = "Hide the Audio Tracks\nthe Audio button of the timeline shows them again";
  list.push_back(tm);
  return list;
}

void Editor::drawAudio(Canvas& cv) const
{
  int y0, y1, rows, first;
  audioGeom(y0, y1, rows, first);
  int x0, x1, ty0, firstF, shown;
  double fw;
  timelineGeom(x0, x1, ty0, firstF, shown, fw);
  const uint32_t bg = rgba(30, 30, 36, 240), text = rgba(225, 225, 232), dim = rgba(130, 130, 140),
                 btn = rgba(70, 70, 80), cur = rgba(71, 114, 179);
  cv.fillRect(0, y0, m_w, y1 - y0, bg);
  cv.text(10, y0 + 4, "AUDIO", text);
  for (const HeaderItem& b : audioItems()) {
    cv.fillRect(b.x, b.y, b.w, b.h, b.on ? cur : btn);
    cv.text(b.x + 4, b.y + (b.h - 7) / 2, upper(b.text).c_str(), text);
  }
  const Audio& a = model().audio;
  const double f = std::max(1, fps);
  const int ty = y0 + ui(kAudioHeadH);
  const int th = ui(kTrackH);
  if (a.tracks.empty()) cv.text(x0 + 4, ty + th / 2 - 3, "IMPORT A SOUND: WAV, OGG, MP3, FLAC, MIDI", dim);
  cv.clip(x0, ty, x1, y1);
  for (int r = 0; r < rows && first + r < int(a.tracks.size()); ++r) {
    const int ry = ty + r * th;
    const AudioTrack& t = a.tracks[size_t(first + r)];
    const bool active = m_selTrack == first + r + 1;
    cv.fillRect(x0, ry, x1 - x0, th - 1, active ? rgba(48, 50, 60) : rgba(40, 40, 47));
    const bool heard = trackHeard(a, first + r);
    for (int i = 1; i <= int(a.clips.size()); ++i) {
      const AudioClip& c = a.clips[size_t(i - 1)];
      if (c.track != first + r) continue;
      const double cx0 = frameX(c.start), cx1 = frameX(clipEndFrame(c, f));
      if (cx1 < x0 || cx0 > x1) continue;
      const bool sel = i == m_selClip;
      const int ix0 = int(std::floor(cx0)), ix1 = std::max(ix0 + 3, int(std::ceil(cx1)));
      cv.fillRect(ix0, ry + 1, ix1 - ix0, th - 3, heard ? rgba(46, 110, 92) : rgba(70, 70, 76));
      // the waveform of the part of the sound that is heard
      if (const std::shared_ptr<const Pcm> p = soundPcm(c.sound)) {
        const int vx0 = std::max(ix0, x0), vx1 = std::min(ix1, x1);
        if (vx1 > vx0) {
          const double t0 = c.offset + (vx0 - cx0) / fw / f, t1 = c.offset + (vx1 - cx0) / fw / f;
          std::vector<float> lo, hi;
          soundPeaks(*p, t0, t1, vx1 - vx0, lo, hi);
          const double mid = ry + th / 2.0, amp = (th - 6) / 2.0 * c.volume;
          for (int k = 0; k < vx1 - vx0; ++k)
            cv.line(vx0 + k, mid - std::min(1.0f, hi[size_t(k)]) * amp, vx0 + k, mid - std::max(-1.0f, lo[size_t(k)]) * amp,
                    heard ? rgba(150, 230, 200) : rgba(150, 150, 156));
        }
      }
      // the fades
      if (c.fadeIn > 0) cv.line(cx0, ry + th - 3, cx0 + c.fadeIn * f * fw, ry + 2, rgba(255, 255, 255, 150));
      if (c.fadeOut > 0) cv.line(cx1 - c.fadeOut * f * fw, ry + 2, cx1, ry + th - 3, rgba(255, 255, 255, 150));
      const SoundInfo* s = findSound(a, c.sound);
      if (s) cv.text(ix0 + 3, ry + 3, upper(s->name).c_str(), text);
      cv.strokeRect(ix0, ry + 1, ix1 - ix0, th - 3, sel ? rgba(255, 140, 40) : rgba(20, 60, 50));
    }
    cv.text(x0 + 3, ry + th - 10, upper(t.name).c_str(), dim);
  }
  // the current frame, and a red line where the sound is (while it plays, between frames too)
  const double cx = frameX(m_frame);
  cv.fillRect(int(cx), ty, std::max(1, int(fw)), y1 - ty, rgba(71, 114, 179, 70));
  const double px = frameX(playing && playPos >= 1 ? playPos : m_frame);
  cv.fillRect(int(px) - 1, ty, 2, y1 - ty, rgba(230, 50, 50));
  cv.clip(0, 0, m_w, m_h);
  // the Mute / Solo buttons of each track, in their column after the frames
  for (int r = 0; r < rows && first + r < int(a.tracks.size()); ++r) {
    const int ry = ty + r * th;
    const AudioTrack& t = a.tracks[size_t(first + r)];
    const int bx = m_w - 6 - 2 * ui(14);
    cv.fillRect(bx, ry + 3, ui(14) - 2, th - 7, t.mute ? rgba(200, 80, 60) : btn);
    cv.text(bx + 4, ry + th / 2 - 3, "M", text);
    cv.fillRect(bx + ui(14), ry + 3, ui(14) - 2, th - 7, t.solo ? rgba(210, 170, 50) : btn);
    cv.text(bx + ui(14) + 4, ry + th / 2 - 3, "S", text);
  }
  // more tracks than rows: a scroll bar at the right
  const int n = int(a.tracks.size());
  if (n > rows) {
    const int bh = (y1 - ty) * rows / n, by = ty + (y1 - ty) * first / n;
    cv.fillRect(m_w - 5, ty, 3, y1 - ty, rgba(50, 50, 58));
    cv.fillRect(m_w - 5, by, 3, std::max(6, bh), rgba(150, 150, 165));
  }
}

} // namespace model3d
