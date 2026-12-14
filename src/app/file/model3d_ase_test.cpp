// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

// The 3D model inside .ase files: our own chunk, and the models saved by the
// script version as sprite properties.

#include "tests/test.h"

#include "app/context.h"
#include "app/document.h"
#include "app/file/file.h"
#include "app/file/file_formats_manager.h"
#include "doc/doc.h"
#include "model3d/testdata_path.h"

#include <cstdio>
#include <string>

using namespace app;
using model3d::testdata::readTestFile;
using model3d::testdata::testDataDir;

namespace {

void checkPixels(doc::Sprite* sprite)
{
  ASSERT_EQ(24, sprite->width());
  ASSERT_EQ(16, sprite->height());
  doc::Layer* layer = sprite->folder()->getFirstLayer();
  ASSERT_TRUE(layer != nullptr);
  doc::Image* image = layer->cel(doc::frame_t(0))->image();
  EXPECT_EQ(doc::rgba(30, 30, 90, 255), doc::get_pixel(image, 3, 2));
  EXPECT_EQ(doc::rgba(230, 225, 90, 255), doc::get_pixel(image, 23, 15));
}

} // anonymous namespace

TEST(Model3dFile, ImportsTheModelOfTheScriptVersion)
{
  app::Context ctx;
  const std::string model = readTestFile("full.p3d");
  for (const char* name : { "old_model.ase", "old_model_split.ase" }) {
    app::Document* doc = load_document(&ctx, (testDataDir() + name).c_str());
    ASSERT_TRUE(doc != nullptr);
    EXPECT_EQ(model, doc->sprite()->model3d());
    checkPixels(doc->sprite());
    doc->close();
    delete doc;
  }
}

TEST(Model3dFile, SavesAndLoadsTheModel)
{
  app::Context ctx;
  // a model bigger than a 16-bit string
  std::string model = readTestFile("primitives.p3d");
  while (model.size() < 200000) model += model.substr(model.find('\n') + 1);
  const char* fn = "model3d_test.ase";
  {
    app::Document* doc = load_document(&ctx, (testDataDir() + "old_model.ase").c_str());
    ASSERT_TRUE(doc != nullptr);
    doc->sprite()->setModel3d(model);
    doc->setFilename(fn);
    save_document(&ctx, doc);
    doc->close();
    delete doc;
  }
  {
    app::Document* doc = load_document(&ctx, fn);
    ASSERT_TRUE(doc != nullptr);
    EXPECT_EQ(model, doc->sprite()->model3d());
    checkPixels(doc->sprite());
    // without a model, no chunk: the model stays empty
    doc->sprite()->setModel3d(std::string());
    save_document(&ctx, doc);
    doc->close();
    delete doc;
  }
  {
    app::Document* doc = load_document(&ctx, fn);
    ASSERT_TRUE(doc != nullptr);
    EXPECT_TRUE(doc->sprite()->model3d().empty());
    doc->close();
    delete doc;
  }
  std::remove(fn);
}
