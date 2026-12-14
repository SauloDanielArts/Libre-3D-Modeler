// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#pragma once

// Test helpers: the files of src/model3d/testdata. They were written by the
// first (Lua) version of the 3D editor; the C++ code must give the same results.

#include <fstream>
#include <sstream>
#include <string>

namespace model3d {
namespace testdata {

inline std::string testDataDir()
{
  std::string f = __FILE__;
  const std::size_t s = f.find_last_of("/\\");
  return (s == std::string::npos ? std::string(".") : f.substr(0, s)) + "/testdata/";
}

inline std::string readTestFile(const std::string& name)
{
  std::ifstream in(testDataDir() + name, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

} // namespace testdata
} // namespace model3d
