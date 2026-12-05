// Reads PNG images: the bezel of the CRT mode, or one the player puts in its place.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace piu {

// Four bytes per pixel (RGBA), the top row first.
struct RgbaImage {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
};

// 8 bits per channel: gray, gray and alpha, RGB, RGBA or a palette; interlaced or not.
// Anything else, or a damaged file, gives nothing.
std::optional<RgbaImage> decode_png(const std::uint8_t* data, std::size_t size);

// Where the picture goes inside a bezel, as fractions of its width and height.
struct BezelHole {
  float left = 0.0f;
  float top = 0.0f;
  float right = 1.0f;
  float bottom = 1.0f;
};

// The see-through window in the middle of a bezel: from the center outward, up to the first
// fully opaque pixel. The frame's soft shadow is part of the window, so it falls on the picture.
// Nothing if the center is opaque or the window is tiny.
std::optional<BezelHole> find_bezel_hole(const RgbaImage& image);

}  // namespace piu
