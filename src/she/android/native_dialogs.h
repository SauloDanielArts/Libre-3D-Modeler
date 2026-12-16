// SHE library
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#pragma once

#include "she/native_dialogs.h"

namespace she {

  // The Android system file picker (Storage Access Framework)
  class NativeDialogsAndroid : public NativeDialogs {
  public:
    FileDialog* createFileDialog() override;
  };

} // namespace she
