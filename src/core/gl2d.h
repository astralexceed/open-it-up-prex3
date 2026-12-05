// The SE's OpenGL calls replayed into a DrawList: matrix stack, current color and y up.

#pragma once

#include <array>
#include <cmath>
#include <vector>

#include "core/draw_list.h"

namespace piu {

// The 3rd draws with Mesa's OpenGL: glOrtho(0, 640, 0, 480) with y up, a
// modelview stack of translate, rotate and scale, glColor4f, and textured GL_QUADS in
// MODULATE mode with SRC_ALPHA / ONE_MINUS_SRC_ALPHA blending. This replays those calls
// into a DrawList, whose y points down.
class Gl2D {
 public:
  explicit Gl2D(DrawList& out) : out_(out) {}

  void push() { stack_.push_back(m_); }
  void pop() {
    if (stack_.empty()) return;
    m_ = stack_.back();
    stack_.pop_back();
  }
  void identity() { m_ = {}; }
  void translate(float x, float y) {
    m_.c += m_.a * x + m_.b * y;
    m_.f += m_.d * x + m_.e * y;
  }
  // glRotatef(degrees, 0, 0, 1).
  void rotate(float degrees) {
    const double r = static_cast<double>(degrees) * 3.14159265358979323846 / 180.0;
    const auto c = static_cast<float>(std::cos(r));
    const auto s = static_cast<float>(std::sin(r));
    const M n = m_;
    m_.a = n.a * c + n.b * s;
    m_.b = -n.a * s + n.b * c;
    m_.d = n.d * c + n.e * s;
    m_.e = -n.d * s + n.e * c;
  }
  void scale(float x, float y) {
    m_.a *= x;
    m_.d *= x;
    m_.b *= y;
    m_.e *= y;
  }
  void color(float r, float g, float b, float a) { color_ = {r, g, b, a}; }
  void color(float r, float g, float b) { color_ = {r, g, b, 1.0f}; }  // glColor3f
  // glBlendFunc(GL_SRC_ALPHA, GL_ONE) while on; GL_ONE_MINUS_SRC_ALPHA otherwise.
  void set_additive(bool on) { blend_ = on ? 1 : 0; }
  void set_blend(int blend) { blend_ = blend; }
  void color(const Color& c) { color_ = c; }
  DrawList& list() { return out_; }
  // The current matrix for what is drawn straight into the list (the BGAs), whose y grows
  // downward: {a, b, c, d, e, f} with x' = a x + b y + c and y' = d x + e y + f.
  std::array<float, 6> list_matrix() const {
    return {m_.a, -m_.b, kScreenHeight * m_.b + m_.c, -m_.d, m_.e, kScreenHeight - kScreenHeight * m_.e - m_.f};
  }
  const Color& color() const { return color_; }

  struct Corner {
    float x, y, u, v;
  };
  // One GL_QUADS primitive with the current matrix and color. u and v are as glTexCoord
  // gives them (0 to 1 across the texture, v = 0 on its first row).
  void quad(TextureId texture, const Corner& a, const Corner& b, const Corner& c, const Corner& d) {
    out_.quad(texture, vertex(a), vertex(b), vertex(c), vertex(d), blend_);
  }

  // As quad, for a tile of a sprite sheet or a cell of a sheet of digits in a texture of
  // width x height texels: the sampling is held inside the centers of the texels the
  // corners span (see texel_centers), so the next tile does not blend into its edges.
  void tile(TextureId texture, int width, int height, const Corner& a, const Corner& b, const Corner& c,
            const Corner& d) {
    if (width <= 0 || height <= 0) {
      quad(texture, a, b, c, d);
      return;
    }
    const auto low = [](float p, float q, float r, float s) { return std::fmin(std::fmin(p, q), std::fmin(r, s)); };
    const auto high = [](float p, float q, float r, float s) { return std::fmax(std::fmax(p, q), std::fmax(r, s)); };
    const auto w = static_cast<float>(width), h = static_cast<float>(height);
    float u_min = 0, u_max = 0, v_min = 0, v_max = 0;
    texel_centers(low(a.u, b.u, c.u, d.u) * w, high(a.u, b.u, c.u, d.u) * w, w, u_min, u_max);
    texel_centers(low(a.v, b.v, c.v, d.v) * h, high(a.v, b.v, c.v, d.v) * h, h, v_min, v_max);
    const auto held = [&](const Corner& p) {
      Vertex v = vertex(p);
      v.u_min = u_min;
      v.v_min = v_min;
      v.u_max = u_max;
      v.v_max = v_max;
      return v;
    };
    out_.quad(texture, held(a), held(b), held(c), held(d), blend_);
  }

  // With GL_TEXTURE_2D turned off, through a white texture of one pixel.
  struct Point {
    float x, y;
    Color color;
  };
  // A GL_QUADS with a color per corner (glShadeModel(GL_SMOOTH)).
  void shaded(TextureId white, const Point& a, const Point& b, const Point& c, const Point& d) {
    out_.quad(white, vertex(a), vertex(b), vertex(c), vertex(d));
  }
  // A GL_QUADS of (x, y) to (x + w, y + h) in the current color.
  void fill(TextureId white, float x, float y, float w, float h) {
    shaded(white, {x, y, color_}, {x + w, y, color_}, {x + w, y + h, color_}, {x, y + h, color_});
  }
  // A GL_LINES segment, upright or level, one pixel wide on the side of growing x or y.
  void line(TextureId white, float x0, float y0, float x1, float y1) {
    if (x0 == x1) {
      fill(white, x0, y0, 1, y1 - y0);
    } else {
      fill(white, x0, y0, x1 - x0, 1);
    }
  }

 private:
  struct M {
    float a = 1, b = 0, c = 0, d = 0, e = 1, f = 0;
  };
  Vertex vertex(const Corner& p) const {
    const float x = m_.a * p.x + m_.b * p.y + m_.c;
    const float y = m_.d * p.x + m_.e * p.y + m_.f;
    return Vertex{x, kScreenHeight - y, p.u, p.v, color_};
  }
  Vertex vertex(const Point& p) const {
    const float x = m_.a * p.x + m_.b * p.y + m_.c;
    const float y = m_.d * p.x + m_.e * p.y + m_.f;
    return Vertex{x, kScreenHeight - y, 0.5f, 0.5f, p.color};
  }

  DrawList& out_;
  M m_;
  std::vector<M> stack_;
  Color color_{1, 1, 1, 1};
  int blend_ = 0;
};

}  // namespace piu
