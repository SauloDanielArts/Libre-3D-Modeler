// Document Library
// Aseprite    | Copyright (C) 2001-2016 David Capello
// LibreSprite | Copyright (C) 2026      LibreSprite contributors 
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#pragma once

#include "doc/brush_pattern.h"
#include "doc/brush_type.h"
#include "doc/color.h"
#include "doc/image_ref.h"
#include "gfx/point.h"
#include "gfx/rect.h"

#include <vector>

namespace doc {

  class Brush {
  public:
    static const int kMinBrushSize = 1;
    static const int kMaxBrushSize = 256;

    enum class ImageColor { MainColor, BackgroundColor };

    Brush();
    Brush(BrushType type, int size, int angle);
    Brush(const Brush& brush);
    ~Brush();

    BrushType type() const { return m_type; }
    int size() const { return m_size; }
    int angle() const { return m_angle; }
    Image* image();
    int gen() const { return m_gen; }
    Image* image(float scale);

    BrushPattern pattern() const { return m_pattern; }
    gfx::Point patternOrigin() const { return m_patternOrigin; }

    const gfx::Rect& bounds() const { return m_bounds; }
    const gfx::Rect& scaledBounds() const { return m_scaledBounds; }

    void setType(BrushType type);
    void setSize(int size);
    void setAngle(int angle);
    void setImage(const Image* image);
    void setImageColor(ImageColor imageColor, color_t color);
    void setPattern(BrushPattern pattern) {
      m_pattern = pattern;
    }
    void setPatternOrigin(const gfx::Point& patternOrigin) {
      m_patternOrigin = patternOrigin;
    }

    // Texture brush: the brush image only gives the tip shape, and the
    // painted colors come from this tile, repeated from the canvas origin
    // (0, 0) so strokes of any size line up. With recolor, the tile's
    // alpha is used with the main color.
    const Image* tile() const { return m_tile.get(); }
    bool tileRecolor() const { return m_tileRecolor; }
    void setTile(const ImageRef& tile, bool recolor) {
      m_tile = tile;
      m_tileRecolor = recolor;
    }

    // Animated brush: an image for each frame; image() is the one of frameIndex()
    bool isAnimated() const { return m_frames.size() > 1; }
    int frameCount() const { return int(m_frames.size()); }
    int frameIndex() const { return m_frameIndex; }
    void setFrames(const std::vector<ImageRef>& frames);
    // The index wraps around the frames
    void setFrameIndex(int index);

  private:
    void clean();
    void regenerate();

    BrushType m_type;                     // Type of brush
    int m_size;                           // Size (diameter)
    int m_angle;                          // Angle in degrees 0-360
    ImageRef m_image;                     // Image of the brush
    gfx::Rect m_bounds;
    gfx::Rect m_scaledBounds;
    BrushPattern m_pattern;               // How the image should be replicated
    gfx::Point m_patternOrigin;           // From what position the brush was taken
    int m_gen;
    int m_genSize{};
    ImageRef m_tile;                      // Texture tile (nullptr if none)
    bool m_tileRecolor = false;
    std::vector<ImageRef> m_frames;       // Animated brush (empty if none)
    int m_frameIndex = 0;

    // Extra data used for setImageColor()
    std::shared_ptr<Image> m_backupImage; // Backup image to avoid losing original brush colors/pattern
    std::unique_ptr<color_t> m_mainColor; // Main image brush color (nullptr if it wasn't specified)
    std::unique_ptr<color_t> m_bgColor;   // Background color (nullptr if it wasn't specified)
  };

  typedef base::SharedPtr<Brush> BrushRef;

} // namespace doc
