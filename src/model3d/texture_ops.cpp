// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#include "model3d/texture_ops.h"

#include <algorithm>

namespace model3d {

namespace {

inline bool painted(uint32_t c) { return (c >> 24) != 0; }

const int kSteps[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};

} // anonymous namespace

int dilateTexels(std::vector<uint32_t>& px, int w, int h, int radius, int crop)
{
  if (w <= 0 || h <= 0 || px.size() != size_t(w) * h || radius <= 0) return 0;
  const std::vector<uint32_t> start = px;
  // crop: the painted texels up to crop steps from a transparent one are cleared first
  if (crop > 0) {
    std::vector<int> dist(px.size(), -1);
    std::vector<size_t> front;
    for (size_t i = 0; i < px.size(); ++i)
      if (!painted(px[i])) {
        dist[i] = 0;
        front.push_back(i);
      }
    if (front.empty()) return 0;   // nothing transparent: nothing to fill
    for (size_t qi = 0; qi < front.size(); ++qi) {
      const size_t i = front[qi];
      if (dist[i] >= crop) continue;
      const int x = int(i % size_t(w)), y = int(i / size_t(w));
      for (const auto& s : kSteps) {
        const int nx = x + s[0], ny = y + s[1];
        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
        const size_t j = size_t(ny) * w + nx;
        if (dist[j] >= 0) continue;
        dist[j] = dist[i] + 1;
        front.push_back(j);
      }
    }
    for (size_t i = 0; i < px.size(); ++i)
      if (dist[i] > 0) px[i] = 0;
  }
  // from every painted texel at once: each transparent texel takes the color that reaches it
  // first (the nearest painted texel)
  std::vector<int> dist(px.size(), -1);
  std::vector<size_t> front;
  for (size_t i = 0; i < px.size(); ++i)
    if (painted(px[i])) {
      dist[i] = 0;
      front.push_back(i);
    }
  if (front.empty()) {
    px = start;   // no art left to grow from: as it was
    return 0;
  }
  for (size_t qi = 0; qi < front.size(); ++qi) {
    const size_t i = front[qi];
    if (dist[i] >= radius) continue;
    const int x = int(i % size_t(w)), y = int(i / size_t(w));
    for (const auto& s : kSteps) {
      const int nx = x + s[0], ny = y + s[1];
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      const size_t j = size_t(ny) * w + nx;
      if (dist[j] >= 0) continue;
      dist[j] = dist[i] + 1;
      px[j] = px[i];
      front.push_back(j);
    }
  }
  int n = 0;
  for (size_t i = 0; i < px.size(); ++i)
    if (px[i] != start[i]) ++n;
  return n;
}

std::vector<std::pair<int, int>> growTexels(const std::vector<std::pair<int, int>>& pts, int w, int h, int n,
                                            const std::set<std::pair<int, int>>& blocked)
{
  std::vector<std::pair<int, int>> out;
  if (w <= 0 || h <= 0) return out;
  std::vector<int> dist(size_t(w) * h, -1);
  for (const auto& p : pts) {
    if (p.first < 0 || p.second < 0 || p.first >= w || p.second >= h) continue;
    const size_t i = size_t(p.second) * w + p.first;
    if (dist[i] >= 0) continue;
    dist[i] = 0;
    out.push_back(p);
  }
  for (size_t qi = 0; qi < out.size(); ++qi) {
    const auto [x, y] = out[qi];
    const int d = dist[size_t(y) * w + x];
    if (d >= n) continue;
    for (const auto& s : kSteps) {
      const int nx = x + s[0], ny = y + s[1];
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      const size_t j = size_t(ny) * w + nx;
      if (dist[j] >= 0 || blocked.count({nx, ny})) continue;
      dist[j] = d + 1;
      out.push_back({nx, ny});
    }
  }
  return out;
}

} // namespace model3d
