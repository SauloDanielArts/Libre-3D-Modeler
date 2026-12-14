// LibreSprite | Copyright (C)      2024  LibreSprite contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#pragma once

#include <string>

namespace app {
  void setLanguage(const std::string& language);
  const std::string& getLanguage();
  std::string i18n(const std::string& key, const std::string& src);
  inline std::string i18n(const std::string& key){ return i18n(key, key); }

  // The translation as written in the language file (logical order), for
  // code that still assembles or wraps the text before showing it.
  std::string i18nText(const std::string& key, const std::string& src);

  // True for languages written right to left (Arabic).
  bool languageIsRtl();

  // Text ready to draw: in a right-to-left language each line gets the
  // joined letter forms and the visual order (the font renderer draws
  // code points left to right, one by one). Other text is returned as is.
  std::string visualText(const std::string& text);
}
