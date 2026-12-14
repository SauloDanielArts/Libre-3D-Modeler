// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Text format of a 3D model (one record per line, indices 1-based):
//
//   polyprite 1
//   o <id> <name>                     object
//   oh <id> <bits>                    object flags (1 hidden, 2 no render, 4 not selectable)
//   v <x> <y> <z>                     vertex
//   f <ds> <n> (<v> <u> <v>)*n [obj [mat]]
//                                     face: double sided, n corners (vertex, texture u, v),
//                                     object id, material (1-based)
//   m <r> <g> <b> <a> <alphaMode> <cutoff> <flags> <metallic> <roughness> <er> <eg> <eb>
//     <emissionStrength> <texW> <texH> <normalScale> <name>
//                                     material (flags: 1 backface culling, 2 unlit,
//                                     4 linear filter, 8 clamp, 16 mirror)
//   mt / mn / me <i> <layer>          base color / normal / emission texture of material i
//   e <a> <b>                         loose edge
//   cm <yaw> <pitch> <dist> <lens> <ortho> <clipStart> <clipEnd> <shiftX> <shiftY>
//      <size> <tx> <ty> <tz> <name>   camera (-1: clip of the view)
//   cx <roll>                         roll of the last camera
//   ck <f> <yaw> <pitch> <roll> <dist> <lens> <shiftX> <shiftY> <px> <py> <pz>
//                                     keyframe of the last camera
//   cr <w> <h> <activeCam> <flags> [x0 y0 x1 y1]
//                                     render output (flags: 1 region off, 2 crop)
//   a.. / bk ..                       animation (see anim.h)
//
// Numbers are written with 6 significant digits ("%.6g"), always with a '.'.

#include "model3d/mesh.h"

#include <string>

namespace model3d {

std::string serialize(const Mesh& m);

// false if the text is not a model or a face uses a vertex that does not exist
bool deserialize(const std::string& text, Mesh& out);

// "%.6g", independent of the C locale
std::string formatNumber(double x);

} // namespace model3d
