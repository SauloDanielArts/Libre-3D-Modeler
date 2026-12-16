// SHE library
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "she/android/native_dialogs.h"

#include "base/path.h"
#include "she/android/android_system.h"

#include <vector>

namespace she {

class FileDialogAndroid : public FileDialog {
public:
  void dispose() override { delete this; }
  void toOpenFile() override { m_save = false; }
  void toSaveFile() override { m_save = true; }
  void setTitle(const std::string& title) override { m_title = title; }
  void setDefaultExtension(const std::string& extension) override { m_defExt = extension; }
  void addFilter(const std::string& extension, const std::string&) override { m_exts.push_back(extension); }
  std::string fileName() override { return m_filename; }
  void setFileName(const std::string& filename) override { m_filename = filename; }

  bool show(Display*) override {
    // the picker gets the name only: the folder is the user's choice
    std::string name = base::get_file_name(m_filename);
    if (m_save && !name.empty() && base::get_file_extension(name).empty() && !m_defExt.empty())
      name += "." + m_defExt;
    const std::string path = android::pickFile(m_save, m_title, name, m_exts);
    if (path.empty())
      return false;
    m_filename = path;
    return true;
  }

private:
  bool m_save = false;
  std::string m_title, m_defExt, m_filename;
  std::vector<std::string> m_exts;
};

FileDialog* NativeDialogsAndroid::createFileDialog()
{
  return new FileDialogAndroid;
}

} // namespace she
