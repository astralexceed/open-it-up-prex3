// Resolves BGA layers against the loaded assets and draws them at a given time.

#include "core/bga_player.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>

namespace piu {
namespace {

constexpr double kPi = 3.14159265358979323846;

float lerp(float a, float b, float f) { return a + (b - a) * f; }

}  // namespace

static void corner_uv(int turn, float px, float py, float u0, float v0, float u1, float v1, float& u, float& v) {
  const float du = u1 - u0;
  const float dv = v1 - v0;
  switch (turn) {
    case 1: u = u1 - du * py; v = v0 + dv * px; break;
    case 2: u = u1 - du * px; v = v1 - dv * py; break;
    case 3: u = u0 + du * py; v = v1 - dv * px; break;
    default: u = u0 + du * px; v = v0 + dv * py; break;
  }
}

void emit_quad(DrawList& out, const Texture& texture, float x, float y, float w, float h, float u0,
               float v0, float u1, float v1, const Matrix& m, Color color, int turn, int blend) {
  const auto tw = static_cast<float>(texture.width);
  const auto th = static_cast<float>(texture.height);
  float u_min = 0, u_max = 0, v_min = 0, v_max = 0;
  texel_centers(u0, u1, tw, u_min, u_max);
  texel_centers(v0, v1, th, v_min, v_max);
  const auto vertex = [&](float px, float py) {
    const float lx = x + w * px;
    const float ly = y + h * py;
    Vertex result{m.a * lx + m.b * ly + m.c, m.d * lx + m.e * ly + m.f, 0.0f, 0.0f, color,
                  u_min, v_min, u_max, v_max};
    corner_uv(turn, px, py, u0 / tw, v0 / th, u1 / tw, v1 / th, result.u, result.v);
    return result;
  };
  out.quad(texture.id, vertex(0, 0), vertex(1, 0), vertex(1, 1), vertex(0, 1), blend);
}

void request_bga_assets(const Bga& bga, Assets& assets) {
  for (const BgaLayer& layer : bga.layers) {
    if (layer.name.empty() || layer.keys.empty()) continue;
    switch (layer_kind(layer.name)) {
      case LayerKind::kSprite: assets.request_sprite(bga.container, layer.name); break;
      case LayerKind::kTexture: assets.request_texture(bga.container, layer.name); break;
      case LayerKind::kNeverFound: break;
    }
  }
}

BgaPlayer::BgaPlayer(const Bga& bga, const Assets& assets, std::vector<std::string>& missing_out) {
  std::set<std::string> missing;
  for (const BgaLayer& layer : bga.layers) {
    if (layer.name.empty() || layer.keys.empty()) continue;
    Layer resolved;
    resolved.slot = layer.index;
    resolved.keys = &layer.keys;
    const LayerKind kind = layer_kind(layer.name);
    // The game reads it with an empty slot: no quads, nothing drawn.
    if (kind == LayerKind::kNeverFound) continue;
    if (kind == LayerKind::kSprite) {
      const Sprite* sprite = assets.sprite(bga.container, layer.name);
      if (sprite == nullptr) {
        missing.insert(scoped_key(bga.container, layer.name));
        continue;
      }
      resolved.type = sprite->type;
      resolved.pattern_step = sprite->pattern_step;
      resolved.columns = sprite->columns;
      resolved.rows = sprite->rows;
      for (const SpriteQuad& quad : sprite->quads) {
        const Texture* texture = assets.texture(bga.container, quad.texture);
        // The game's sprite loader does not count a piece whose picture is not found: the
        // next one takes its place. 099.dat's BB.SPR (Battle's background) lists Bb06.tga,
        // but the disc has BB067.TGA, so it plays six frames, not six and a blank one.
        if (texture == nullptr) {
          missing.insert(scoped_key(bga.container, quad.texture));
          continue;
        }
        resolved.quads.push_back({*texture, quad.x, quad.y, quad.w, quad.h, quad.u0, quad.v0, quad.u1, quad.v1});
      }
    } else {
      const Texture* texture = assets.texture(bga.container, layer.name);
      if (texture == nullptr) {
        missing.insert(scoped_key(bga.container, layer.name));
        continue;
      }
      const auto w = static_cast<float>(texture->width);
      const auto h = static_cast<float>(texture->height);
      resolved.quads.push_back({*texture, 0, 0, w, h, 0, 0, w, h});
    }
    layers_.push_back(std::move(resolved));
  }
  missing_out.insert(missing_out.end(), missing.begin(), missing.end());
}

std::optional<Color> BgaPlayer::draw(DrawList& out, float t, float brightness, float alpha, const Matrix& outer) const {
  std::optional<Color> last;
  for (const Layer& layer : layers_) {
    if (const std::optional<Color> set = draw_one(out, layer, t, brightness, alpha, 0.0f, 0.0f, outer)) last = set;
  }
  return last;
}

void BgaPlayer::draw_layer(DrawList& out, int slot, float t, float brightness, float dx, float dy, float alpha,
                           const Matrix& outer) const {
  for (const Layer& layer : layers_) {
    if (layer.slot == slot) (void)draw_one(out, layer, t, brightness, alpha, dx, dy, outer);
  }
}

std::optional<Color> BgaPlayer::draw_one(DrawList& out, const Layer& layer, float t, float brightness, float alpha,
                                         float dx, float dy, const Matrix& outer) const {
  {
    const std::optional<BgaPose> pose = bga_pose(*layer.keys, t);
    if (!pose) return std::nullopt;
    const BgaKey& a = *pose->from;
    const BgaKey& b = *pose->to;
    const float f = pose->fraction;

    // The PREX: translate to (x, y) and the pivot (the earlier event's, not
    // interpolated), rotate, scale each axis on its own, back from the pivot.
    const float x = lerp(a.x, b.x, f) + a.pivot_x + dx;
    const float y = lerp(a.y, b.y, f) + a.pivot_y + dy;
    const float sx = lerp(a.scale, b.scale, f);
    const float sy = lerp(a.scale_y, b.scale_y, f);
    const auto angle = static_cast<double>(lerp(a.rotation, b.rotation, f)) * kPi / 180.0;
    const auto cs = static_cast<float>(std::cos(angle));
    const auto sn = static_cast<float>(std::sin(angle));
    const float ma = cs * sx, mb = sn * sy, md = -sn * sx, me = cs * sy;
    const Matrix m = compose(outer, {ma, mb, x - ma * a.pivot_x - mb * a.pivot_y,
                                     md, me, y - md * a.pivot_x - me * a.pivot_y});
    // The earlier event's blend (the five modes, see Batch).
    const int additive = a.blend >= 0 && a.blend <= 4 ? a.blend : 0;
    // glColor4fv: OpenGL clamps each part to 0..1 (a fade can go below zero).
    const auto clamp = [](float v) { return std::min(1.0f, std::max(0.0f, v)); };
    const Color color = {clamp(lerp(a.red, b.red, f) * brightness), clamp(lerp(a.green, b.green, f) * brightness),
                         clamp(lerp(a.blue, b.blue, f) * brightness), clamp(lerp(a.alpha, b.alpha, f) * alpha)};
    if (layer.quads.empty()) return color;

    const auto draw = [&](const Quad& q, float qx, float qy) {
      if (q.texture.valid()) {
        emit_quad(out, q.texture, qx, qy, q.w, q.h, q.u0, q.v0, q.u1, q.v1, m, color, 0, additive);
      }
    };

    const int n = static_cast<int>(layer.quads.size());
    if (layer.type == SpriteType::kAnimation) {
      // 3rd: the frame is n * f cut toward zero.
      const int frame = std::min(static_cast<int>(static_cast<float>(n) * f), n - 1);
      const Quad& q = layer.quads[static_cast<std::size_t>(frame)];
      draw(q, q.x, q.y);
    } else if (layer.type == SpriteType::kPattern) {
      const int start = static_cast<int>(static_cast<float>(n) * (1.0f - f));
      const bool use_step = layer.pattern_step != 0;
      const int outer = use_step ? layer.columns : layer.rows;
      const int inner = use_step ? layer.rows : layer.columns;
      int base = 0;
      for (int i = 0; i < outer; ++i) {
        for (int j = 0; j < inner; ++j) {
          const int index = (((start + base + j) % n) + n) % n;
          const Quad& q = layer.quads[static_cast<std::size_t>(index)];
          const int column = use_step ? i : j;
          const int row = use_step ? j : i;
          draw(q, q.x + q.w * static_cast<float>(column), q.y + q.h * static_cast<float>(row));
        }
        base += layer.pattern_step;
      }
    } else {
      // TILE draws its pieces from the last to the first.
      for (auto q = layer.quads.rbegin(); q != layer.quads.rend(); ++q) draw(*q, q->x, q->y);
    }
    return color;
  }
}

}  // namespace piu
