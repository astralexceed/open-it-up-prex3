// Plays a background animation (BGA): a set of sprite layers with keyframes.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/draw_list.h"
#include "core/song_data.h"

namespace piu {

struct Matrix {
  float a, b, c, d, e, f;
};

inline constexpr Matrix kIdentity = {1, 0, 0, 0, 1, 0};

// outer after inner: the point goes through inner first.
inline Matrix compose(const Matrix& outer, const Matrix& inner) {
  return {outer.a * inner.a + outer.b * inner.d, outer.a * inner.b + outer.b * inner.e,
          outer.a * inner.c + outer.b * inner.f + outer.c, outer.d * inner.a + outer.e * inner.d,
          outer.d * inner.b + outer.e * inner.e, outer.d * inner.c + outer.e * inner.f + outer.f};
}

// Textured quad in logical coordinates; u and v are in texture pixels.
void emit_quad(DrawList& out, const Texture& texture, float x, float y, float w, float h, float u0, float v0, float u1,
               float v1, const Matrix& m, Color color, int turn, int blend = 0);

// Registers the sprites and textures of a BGA, from its own .RES.
void request_bga_assets(const Bga& bga, Assets& assets);

// One .bga resolved against the loaded assets.
class BgaPlayer {
 public:
  BgaPlayer() = default;
  // The Bga must outlive the player. Names it could not find go to missing.
  BgaPlayer(const Bga& bga, const Assets& assets, std::vector<std::string>& missing);

  // 3rd: t is in frames of 1/60 s; red, green and blue are multiplied by
  // brightness and alpha by alpha, both set by the screen that draws it.
  // Returns the color the last drawn layer set with glColor4fv, if any: the drawings that
  // follow keep it.
  // outer: the matrix of the screen that draws it (glTranslatef, glRotatef), in the draw
  // list's coordinates.
  std::optional<Color> draw(DrawList& out, float t, float brightness, float alpha = 1.0f,
                            const Matrix& outer = kIdentity) const;
  // One layer alone, moved by an offset.
  void draw_layer(DrawList& out, int slot, float t, float brightness, float dx = 0.0f, float dy = 0.0f,
                  float alpha = 1.0f, const Matrix& outer = kIdentity) const;

 private:
  struct Quad {
    Texture texture;
    float x, y, w, h, u0, v0, u1, v1;
  };

  struct Layer {
    int slot = 0;
    const std::vector<BgaKey>* keys = nullptr;
    SpriteType type = SpriteType::kTile;
    int pattern_step = 0;
    int columns = 0;
    int rows = 0;
    std::vector<Quad> quads;
  };

  std::optional<Color> draw_one(DrawList& out, const Layer& layer, float t, float brightness, float alpha, float dx,
                               float dy, const Matrix& outer) const;

  std::vector<Layer> layers_;
};

}  // namespace piu
