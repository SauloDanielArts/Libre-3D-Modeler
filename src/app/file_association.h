// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

namespace app {

// Makes the system open .ase3d files with this copy of the program, for the
// current user (Windows: the user's registry; Linux: ~/.local/share). Does
// nothing when it is done already, or on other systems.
void register_ase3d_files();

} // namespace app
