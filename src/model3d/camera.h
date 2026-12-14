// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Camera objects without a user interface: where a camera is and where it
// looks, its keyframes (position, rotation, lens) and the view it renders.
// A camera orbits its target like the 3D view: yaw, pitch and dist place the
// eye; roll turns it around its view axis.

#include "model3d/mesh.h"
#include "model3d/render.h"

#include <string>

namespace model3d {

// P: the eye; F: from the target to the eye (the camera looks along -F);
// R: its right; U: its up
void cameraBasis(const Camera& c, Vec3& P, Vec3& F, Vec3& R, Vec3& U);
Vec3 cameraPosition(const Camera& c);
// yaw / pitch / roll of a camera with these F and R (yawRef when looking straight up / down)
void cameraOrient(const Vec3& F, const Vec3& R, double yawRef, double& yaw, double& pitch, double& roll);
// moves the eye to P keeping where it looks
void setCameraPosition(Camera& c, const Vec3& P);

// ===== keyframes =====
CameraKey cameraState(const Camera& c);              // what a key stores (frame not set)
void setCameraState(Camera& c, const CameraKey& k);
// the state at frame f, eased between keys; false when the camera has no keys
bool evalCameraKeys(const Camera& c, double f, CameraKey& out);
void putCameraKey(Camera& c, int f);
bool deleteCameraKey(Camera& c, int f);
// animated cameras take their state at frame f; true if one changed
bool syncCameras(Mesh& m, int f);

// ===== rendering =====
// the view of a camera (no Camera View framing)
ViewParams cameraView(const Camera& c);
// the camera at frame f (its keys), as it is when it has none
ViewParams cameraViewAt(const Camera& c, double f);
// the camera rendering an image of w x h pixels
RenderCamera cameraRender(const ViewParams& v, int w, int h);
std::string uniqueCameraName(const Mesh& m, const std::string& base);
// the active camera (1-based), 0 when there is none
int activeCamera(const Mesh& m);

} // namespace model3d
