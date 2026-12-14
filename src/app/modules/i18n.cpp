// LibreSprite | Copyright (C)      2024  LibreSprite contributors
// Libre 3D Modeler | Copyright (C) 2026  Libre 3D Modeler contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#include "app/modules/i18n.h"
#include "app/pref/preferences.h"
#include "app/resource_finder.h"
#include "base/file_handle.h"
#include <cctype>
#include <iostream>
#include <vector>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace app {
    namespace {
        std::string language;
        bool languageLoaded = false;
        std::unordered_map<std::string, std::string> translations;
        std::unordered_set<std::string> languageMissing;
    }

void loadLanguage(const std::string& language) {
  languageLoaded = true;
  translations.clear();

  base::FileHandle file;

  app::ResourceFinder rf;
  rf.includeDataDir(("languages/" + language + ".json").c_str());
  if (rf.findFirst())
      file = base::open_file(rf.filename().c_str(), "rb");

  if (!file) {
      std::cout << "Could not load translations for language: " << language << std::endl;
      return;
  }

  enum class State {
      start,
      KeyOrClose,
      InString,
      AfterKey,
      BeforeValue,
      AfterValue,
  } state = State::start;
  State nextState;

  char ch;
  std::string acc, key;
  bool escape = false;

  while (fread(&ch, 1, 1, file.get())) {
    switch (state) {
    case State::start:
      if (ch <= ' ') continue;
      if (ch == '{') {
        state = State::KeyOrClose;
        continue;
      }
      std::cout << "Unexpected character: " << ch << std::endl;
      return;

    case State::KeyOrClose:
      if (ch <= ' ' || ch == ',') continue;
      if (ch == '"') {
        state = State::InString;
        nextState = State::AfterKey;
        continue;
      }
      if (ch == '}') return;
      std::cout << "Unexpected character: " << ch << std::endl;
      return;

    case State::InString:
      if (escape) {
        escape = false;
        switch (ch) {
        case 'n': acc += '\n'; break;
        case 't': acc += '\t'; break;
        case '"': acc += '"'; break;
        case '\\': acc += '\\'; break;
        default: acc += ch; break;
        }
        continue;
      }
      escape = ch == '\\';
      if (escape)
          continue;
      if (ch == '"') {
          state = nextState;
          continue;
      }
      acc += ch;
      continue;

    case State::AfterKey:
      if (ch <= ' ') continue;
      if (ch == ':') {
        key = acc;
        acc.clear();
        state = State::BeforeValue;
        continue;
      }
      std::cout << "Unexpected character: " << ch << std::endl;
      return;

    case State::BeforeValue:
      if (ch <= ' ') continue;
      if (ch == '"') {
          state = State::InString;
          nextState = State::AfterValue;
          continue;
      }
      std::cout << "Unexpected character: " << ch << std::endl;
      return;

    case State::AfterValue:
      translations[key] = acc;
      acc.clear();
      state = State::KeyOrClose;
      break;
    }
  }
}

namespace {

// ---- Right-to-left text (Arabic) --------------------------------------
// The font renderer draws code points one by one, left to right, with no
// shaping. Arabic text is therefore turned into presentation forms (the
// joined shape of each letter) and put in visual order here.

std::vector<int> decodeUtf8(const std::string& s)
{
  std::vector<int> out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int cp, n;
    if (c < 0x80)      { cp = c; n = 1; }
    else if (c < 0xE0) { cp = c & 0x1F; n = 2; }
    else if (c < 0xF0) { cp = c & 0x0F; n = 3; }
    else               { cp = c & 0x07; n = 4; }
    for (int k = 1; k < n && i + k < s.size(); ++k)
      cp = (cp << 6) | (s[i + k] & 0x3F);
    out.push_back(cp);
    i += n;
  }
  return out;
}

void encodeUtf8(int cp, std::string& out)
{
  if (cp < 0x80) out += char(cp);
  else if (cp < 0x800) {
    out += char(0xC0 | (cp >> 6));
    out += char(0x80 | (cp & 0x3F));
  }
  else if (cp < 0x10000) {
    out += char(0xE0 | (cp >> 12));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  }
  else {
    out += char(0xF0 | (cp >> 18));
    out += char(0x80 | ((cp >> 12) & 0x3F));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  }
}

// First presentation form (isolated) of the letters U+0621..U+064A, and
// whether the letter joins to the next one (dual) or only to the previous
// one (right). 0: not a joining letter.
struct ArabicLetter { int base; bool dual; };

ArabicLetter arabicLetter(int cp)
{
  switch (cp) {
    case 0x0621: return { 0xFE80, false };
    case 0x0622: return { 0xFE81, false };
    case 0x0623: return { 0xFE83, false };
    case 0x0624: return { 0xFE85, false };
    case 0x0625: return { 0xFE87, false };
    case 0x0626: return { 0xFE89, true };
    case 0x0627: return { 0xFE8D, false };
    case 0x0628: return { 0xFE8F, true };
    case 0x0629: return { 0xFE93, false };
    case 0x062A: return { 0xFE95, true };
    case 0x062B: return { 0xFE99, true };
    case 0x062C: return { 0xFE9D, true };
    case 0x062D: return { 0xFEA1, true };
    case 0x062E: return { 0xFEA5, true };
    case 0x062F: return { 0xFEA9, false };
    case 0x0630: return { 0xFEAB, false };
    case 0x0631: return { 0xFEAD, false };
    case 0x0632: return { 0xFEAF, false };
    case 0x0633: return { 0xFEB1, true };
    case 0x0634: return { 0xFEB5, true };
    case 0x0635: return { 0xFEB9, true };
    case 0x0636: return { 0xFEBD, true };
    case 0x0637: return { 0xFEC1, true };
    case 0x0638: return { 0xFEC5, true };
    case 0x0639: return { 0xFEC9, true };
    case 0x063A: return { 0xFECD, true };
    case 0x0641: return { 0xFED1, true };
    case 0x0642: return { 0xFED5, true };
    case 0x0643: return { 0xFED9, true };
    case 0x0644: return { 0xFEDD, true };
    case 0x0645: return { 0xFEE1, true };
    case 0x0646: return { 0xFEE5, true };
    case 0x0647: return { 0xFEE9, true };
    case 0x0648: return { 0xFEED, false };
    case 0x0649: return { 0xFEEF, true };
    case 0x064A: return { 0xFEF1, true };
  }
  return { 0, false };
}

bool isHaraka(int cp) { return (cp >= 0x064B && cp <= 0x0652) || cp == 0x0670; }
bool isTatweel(int cp) { return cp == 0x0640; }
bool isRtlChar(int cp)
{
  return (cp >= 0x0590 && cp <= 0x08FF) ||
         (cp >= 0xFB1D && cp <= 0xFDFF) ||
         (cp >= 0xFE70 && cp <= 0xFEFF);
}
bool isLtrChar(int cp)
{
  if (cp < 0x80) return std::isalnum(cp) != 0;
  return !isRtlChar(cp) && cp != 0x00A0 && !(cp >= 0x2000 && cp <= 0x206F);
}

// Joined letter forms; '&' (menu mnemonic) and vowel marks are skipped when
// looking for the neighbours, and the marks are dropped.
std::vector<int> shapeArabic(const std::vector<int>& in)
{
  std::vector<int> cps;
  for (int c : in)
    if (!isHaraka(c)) cps.push_back(c);

  auto neighbour = [&](int i, int step) -> int {
    for (int j = i + step; j >= 0 && j < int(cps.size()); j += step)
      if (cps[j] != '&') return j;
    return -1;
  };
  auto joinsNext = [&](int cp) {   // can join the letter after it
    return isTatweel(cp) || (arabicLetter(cp).base && arabicLetter(cp).dual);
  };
  auto joinsPrev = [&](int cp) {   // can join the letter before it
    return isTatweel(cp) || (arabicLetter(cp).base && cp != 0x0621);
  };

  std::vector<int> out;
  for (int i = 0; i < int(cps.size()); ++i) {
    int cp = cps[i];
    ArabicLetter L = arabicLetter(cp);
    if (!L.base) { out.push_back(cp); continue; }

    int p = neighbour(i, -1), n = neighbour(i, +1);
    bool prev = p >= 0 && joinsNext(cps[p]) && joinsPrev(cp);

    // Lam + alef: one ligature.
    if (cp == 0x0644 && n >= 0) {
      int lig = 0;
      switch (cps[n]) {
        case 0x0622: lig = 0xFEF5; break;
        case 0x0623: lig = 0xFEF7; break;
        case 0x0625: lig = 0xFEF9; break;
        case 0x0627: lig = 0xFEFB; break;
      }
      if (lig) {
        out.push_back(lig + (prev ? 1 : 0));
        // Keep a mnemonic between lam and alef on the ligature.
        for (int j = i + 1; j < n; ++j) out.insert(out.end() - 1, cps[j]);
        i = n;
        continue;
      }
    }

    bool next = L.dual && n >= 0 && joinsPrev(cps[n]);
    int form;
    if (cp == 0x0621) form = L.base;
    else if (!L.dual) form = L.base + (prev ? 1 : 0);
    else if (cp == 0x0649 && next) form = prev ? 0xFBE9 : 0xFBE8;
    else form = L.base + (prev ? (next ? 3 : 1) : (next ? 2 : 0));
    out.push_back(form);
  }
  return out;
}

int mirror(int cp)
{
  switch (cp) {
    case '(': return ')';  case ')': return '(';
    case '[': return ']';  case ']': return '[';
    case '{': return '}';  case '}': return '{';
    case '<': return '>';  case '>': return '<';
  }
  return cp;
}

// One line in visual order: right-to-left paragraph, left-to-right runs
// (Latin words, numbers, shortcuts) kept as they are.
std::string visualLine(const std::string& line)
{
  std::vector<int> cps = shapeArabic(decodeUtf8(line));
  std::vector<std::vector<int>> tokens;
  const int n = int(cps.size());

  auto nextStrongIsLtr = [&](int i) {
    for (; i < n; ++i) {
      if (isRtlChar(cps[i])) return false;
      if (isLtrChar(cps[i])) return true;
    }
    return false;
  };

  for (int i = 0; i < n;) {
    int cp = cps[i];
    bool mnemonic = (cp == '&' && i + 1 < n);
    if (isLtrChar(cp) || (mnemonic && isLtrChar(cps[i + 1]))) {
      // Left-to-right run; neutrals inside it stay when it goes on.
      int j = i + 1;
      while (j < n) {
        if (isRtlChar(cps[j])) break;
        if (!isLtrChar(cps[j]) && !nextStrongIsLtr(j)) break;
        ++j;
      }
      tokens.emplace_back(cps.begin() + i, cps.begin() + j);
      i = j;
    }
    else if (mnemonic) {
      tokens.push_back({ '&', cps[i + 1] });
      i += 2;
    }
    else {
      tokens.push_back({ isRtlChar(cp) ? cp : mirror(cp) });
      ++i;
    }
  }

  std::string out;
  for (auto t = tokens.rbegin(); t != tokens.rend(); ++t)
    for (int cp : *t) encodeUtf8(cp, out);
  return out;
}

// Devanagari (Hindi): the short i vowel sign is written after its
// consonant cluster but drawn before it.
bool isDevanagariConsonant(int cp)
{
  return (cp >= 0x0915 && cp <= 0x0939) || (cp >= 0x0958 && cp <= 0x095F);
}

std::string visualDevanagari(const std::string& text)
{
  std::vector<int> cps = decodeUtf8(text);
  bool changed = false;
  for (int i = 1; i < int(cps.size()); ++i) {
    if (cps[i] != 0x093F) continue;
    int j = i - 1;
    if (cps[j] == 0x093C && j > 0) --j;              // nukta
    if (!isDevanagariConsonant(cps[j])) continue;
    // back over "consonant + virama" (conjuncts)
    while (j >= 2 && cps[j - 1] == 0x094D && isDevanagariConsonant(cps[j - 2]))
      j -= 2;
    cps.erase(cps.begin() + i);
    cps.insert(cps.begin() + j, 0x093F);
    changed = true;
  }
  if (!changed)
    return text;
  std::string out;
  for (int cp : cps) encodeUtf8(cp, out);
  return out;
}

std::unordered_map<std::string, std::string> visualCache;
std::unordered_set<std::string> visualDone;   // results, left as they are

}

bool languageIsRtl()
{
  if (!languageLoaded) {
    language = app::Preferences::instance().general.language();
    loadLanguage(language);
  }
  return language == "ar";
}

std::string visualText(const std::string& text)
{
  if (!languageLoaded) {
    language = app::Preferences::instance().general.language();
    loadLanguage(language);
  }
  const bool rtl = (language == "ar");
  const bool deva = (language == "hi");
  if (!rtl && !deva)
    return text;
  if (visualDone.count(text))
    return text;

  // Only text that needs it: Arabic letters (text already in visual order
  // has presentation forms only) or the Devanagari short i sign.
  bool needs = false;
  for (int cp : decodeUtf8(text))
    if ((rtl && cp >= 0x0621 && cp <= 0x064A) || (deva && cp == 0x093F)) {
      needs = true;
      break;
    }
  if (!needs)
    return text;

  auto it = visualCache.find(text);
  if (it != visualCache.end())
    return it->second;
  if (visualCache.size() > 20000) {
    visualCache.clear();
    visualDone.clear();
  }

  std::string out;
  if (deva)
    out = visualDevanagari(text);
  else {
    size_t start = 0;
    while (true) {
      size_t nl = text.find('\n', start);
      out += visualLine(text.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
      if (nl == std::string::npos) break;
      out += '\n';
      start = nl + 1;
    }
  }
  visualDone.insert(out);
  return visualCache[text] = out;
}

std::string i18n(const std::string& key, const std::string& src)
{
  if (key.empty())
    return src;
  return visualText(i18nText(key, src));
}

std::string i18nText(const std::string& key, const std::string& src)
{
  if (key.empty())
    return src;
  if (!languageLoaded) {
    language = app::Preferences::instance().general.language();
    loadLanguage(language);
  }
  auto it = translations.find(key);
  if (it != translations.end())
      return it->second;
  #ifdef _DEBUG
  if (!languageMissing.contains(key)) {
      std::cout << "\"" << key << "\" : \"" << src << "\"," << std::endl;
      languageMissing.insert(key);
  }
  #endif
  return src;
}

void setLanguage(const std::string& language)
{
    app::language = language;
    languageLoaded = false;
    languageMissing.clear();
    visualCache.clear();
    visualDone.clear();
}

const std::string& getLanguage()
{
    return language;
}
}
