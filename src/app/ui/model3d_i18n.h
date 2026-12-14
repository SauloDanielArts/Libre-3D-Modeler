// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// The texts of the 3D editor (header, sidebar, menus, popups, messages) in the
// language of the program: data/languages/<lang>.json, keyed by the English
// text, like the rest of the program (app::i18n). The editor builds many texts
// from pieces, so a text that is not a key is cut where the pieces meet:
//   "Move Gizmo (T cycles)"      -> "Move Gizmo" + the shortcut
//   "Pivot: Origin"              -> "Pivot" + ": " + "Origin"
//   "Grid 16 (1 = 1/16 unit)"    -> the numbers become "#": "Grid #"
//   "G move   (click: OK...)"    -> the parts between wide gaps
// A popup ("Title (key)\nhelp lines") is its title, then its help as one
// sentence (the lines joined by spaces), wrapped again in the new language.

#include "app/modules/i18n.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <vector>

namespace app {
namespace m3d {

// the translation of key, or "" when there is none
inline std::string lookup(const std::string& key)
{
  if (key.empty()) return std::string();
  std::string t = app::i18nText(key, std::string());
  if (t == key) return std::string();
  // the menus of the program mark their shortcut letter with "&": not here
  t.erase(std::remove(t.begin(), t.end(), '&'), t.end());
  return t;
}

inline bool isDigit(char c) { return c >= '0' && c <= '9'; }

// the numbers of s as "#" (they go back in order into the translation)
inline std::string lookupNumbers(const std::string& s)
{
  std::string key;
  std::vector<std::string> nums;
  for (size_t i = 0; i < s.size();) {
    const bool sign = s[i] == '-' && i + 1 < s.size() && isDigit(s[i + 1]) && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '(');
    if (isDigit(s[i]) || sign) {
      // a number inside a word ("3D", "x2", "1080p") stays as it is
      const bool wordBefore = i > 0 && (std::isalpha((unsigned char)s[i - 1]) != 0);
      size_t j = i + (sign ? 1 : 0);
      while (j < s.size() && (isDigit(s[j]) || (s[j] == '.' && j + 1 < s.size() && isDigit(s[j + 1])))) ++j;
      const bool wordAfter = j < s.size() && (std::isalpha((unsigned char)s[j]) != 0);
      if (wordBefore || wordAfter) {
        key.append(s, i, j - i);
      }
      else {
        nums.push_back(s.substr(i, j - i));
        key += '#';
      }
      i = j;
      continue;
    }
    key += s[i++];
  }
  if (nums.empty()) return std::string();
  const std::string t = lookup(key);
  if (t.empty()) return std::string();
  std::string out;
  size_t n = 0;
  for (char c : t) {
    if (c == '#' && n < nums.size()) out += nums[n++];
    else out += c;
  }
  return out;
}

inline std::string lookupAny(const std::string& s)
{
  std::string t = lookup(s);
  if (t.empty()) t = lookupNumbers(s);
  return t;
}

inline bool looksLikeShortcut(const std::string& s)
{
  if (s.empty() || s.size() > 24) return false;
  if (s.find('+') != std::string::npos) return true;
  const size_t sp = s.find(' ');
  const std::string first = s.substr(0, sp);
  if (first.size() <= 2) return true;
  static const char* kKeys[] = {"Tab", "Esc", "Enter", "Delete", "Del", "Home", "End", "Space",
                                "Backspace", "Numpad", "Left", "Right", "Up", "Down", "Wheel"};
  for (const char* k : kKeys)
    if (first == k) return true;
  return first.size() <= 3 && first[0] == 'F' && isDigit(first[1]);
}

inline std::string line(const std::string& s)
{
  if (s.empty()) return s;
  // spaces around the text stay
  const size_t a = s.find_first_not_of(' ');
  if (a == std::string::npos) return s;
  const size_t b = s.find_last_not_of(' ');
  if (a > 0 || b + 1 < s.size())
    return s.substr(0, a) + line(s.substr(a, b + 1 - a)) + s.substr(b + 1);

  std::string t = lookupAny(s);
  if (!t.empty()) return t;

  // parts between wide gaps: "G move   (click: OK, ...)"
  const size_t gap = s.find("   ");
  if (gap != std::string::npos) {
    size_t e = gap;
    while (e < s.size() && s[e] == ' ') ++e;
    return line(s.substr(0, gap)) + s.substr(gap, e - gap) + line(s.substr(e));
  }
  // a part in parentheses at the end: "Move Gizmo (T cycles)", "Meshes (2)"
  if (s.back() == ')') {
    int depth = 0;
    size_t open = std::string::npos;
    for (size_t i = s.size(); i-- > 0;) {
      if (s[i] == ')') ++depth;
      else if (s[i] == '(' && --depth == 0) { open = i; break; }
    }
    if (open != std::string::npos && open > 0 && s[open - 1] == ' ') {
      size_t h = open;
      while (h > 0 && s[h - 1] == ' ') --h;
      const std::string inner = s.substr(open + 1, s.size() - open - 2);
      return line(s.substr(0, h)) + s.substr(h, open - h) + "(" +
             (looksLikeShortcut(inner) ? inner : line(inner)) + ")";
    }
  }
  // "Name: value"
  const size_t colon = s.find(": ");
  if (colon != std::string::npos && colon > 0) {
    std::string head = lookupAny(s.substr(0, colon));
    if (head.empty()) head = s.substr(0, colon);
    return head + ": " + line(s.substr(colon + 2));
  }
  if (s.size() > 1 && s.back() == ':') {
    t = lookupAny(s.substr(0, s.size() - 1));
    if (!t.empty()) return t + ":";
  }
  return s;
}

// the number of characters of a UTF-8 text (wide ones, like CJK, count 2)
inline int width(const std::string& s)
{
  int n = 0;
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = (unsigned char)s[i];
    const int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    n += len >= 3 ? 2 : 1;
    i += len;
  }
  return n;
}

// text cut into lines of at most cols characters, at the spaces (or anywhere, in CJK)
inline std::string wrap(const std::string& text, int cols)
{
  std::string out, cur;
  int curW = 0;
  auto flush = [&] {
    if (!out.empty()) out += '\n';
    out += cur;
    cur.clear();
    curW = 0;
  };
  size_t i = 0;
  while (i < text.size()) {
    // the next word: up to a space, or one wide character
    size_t j = i;
    const unsigned char c = (unsigned char)text[i];
    if (c >= 0xE0) {
      j += c < 0xF0 ? 3 : 4;
      // punctuation after it stays on its line
      while (j < text.size() && (text[j] == ',' || text[j] == '.' || text[j] == ')')) ++j;
    }
    else {
      while (j < text.size() && text[j] != ' ' && (unsigned char)text[j] < 0xE0) ++j;
    }
    const std::string word = text.substr(i, j - i);
    const int w = width(word);
    if (curW > 0 && curW + w > cols) {
      while (!cur.empty() && cur.back() == ' ') cur.pop_back();
      flush();
    }
    cur += word;
    curW += w;
    i = j;
    while (i < text.size() && text[i] == ' ') {
      if (curW > 0) {
        cur += ' ';
        ++curW;
      }
      ++i;
    }
  }
  while (!cur.empty() && cur.back() == ' ') cur.pop_back();
  if (!cur.empty()) flush();
  return out;
}

inline std::string translateNow(const std::string& s)
{
  const size_t nl = s.find('\n');
  if (nl == std::string::npos) return line(s);
  std::vector<std::string> lines;
  size_t a = 0;
  while (a <= s.size()) {
    const size_t b = s.find('\n', a);
    lines.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
    if (b == std::string::npos) break;
    a = b + 1;
  }
  std::string out = line(lines[0]);
  // the help as one sentence
  std::string body;
  int cols = 0;
  for (size_t i = 1; i < lines.size(); ++i) {
    if (lines[i].empty()) continue;
    if (!body.empty()) body += ' ';
    body += lines[i];
    cols = std::max(cols, width(lines[i]));
  }
  if (body.empty()) return out + "\n";
  const std::string t = lookupAny(body);
  if (!t.empty())
    return out + "\n" + wrap(t, std::max(cols, 36));
  for (size_t i = 1; i < lines.size(); ++i)
    out += "\n" + line(lines[i]);
  return out;
}

// s in the language of the program (the English text when it has no translation)
inline std::string tr(const std::string& s)
{
  if (s.empty()) return s;
  static std::unordered_map<std::string, std::string> cache;
  static std::string cacheLang;
  if (cacheLang != app::getLanguage()) {
    cache.clear();
    cacheLang = app::getLanguage();
  }
  const auto it = cache.find(s);
  if (it != cache.end()) return it->second;
  if (cache.size() > 20000) cache.clear();   // messages with numbers never repeat
  return cache[s] = app::visualText(translateNow(s));
}

} // namespace m3d
} // namespace app
