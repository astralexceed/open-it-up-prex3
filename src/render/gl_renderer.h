// Draws a DrawList with OpenGL.

#pragma once

#include <unordered_map>

#include "core/draw_list.h"
#include "core/png.h"
#include "core/scene.h"
#include "render/gl.h"

namespace piu {

class GlRenderer {
 public:
  bool init();
  // Creates a texture and leaves it bound, ready for the platform to fill.
  GLuint begin_texture();
  // Scales the logical screen to fit, centered, in a framebuffer of any size.
  // 0: the original 4:3. 1: stretched to 16:9. 2: stretched to the whole framebuffer,
  // whatever its shape (port option).
  void set_aspect(int aspect) { aspect_ = aspect; }
  // Screen filter (port option). 0: none. 1: CRT. 2: CRT inside the bezel, in 16:9; it
  // needs widescreen, and with 4:3 it draws as 1.
  void set_crt_filter(int filter) { crt_filter_ = filter; }
  // The frame around the CRT, with its see-through window. Without one the CRT has black bars.
  void set_bezel(const RgbaImage& image, const BezelHole& hole);
  // How visible the 3D backgrounds (in the 2nd, the dancer and its stage) are: 0 is black, 1 is as drawn.
  void set_scene_opacity(float opacity);
  void render(const DrawList& list, int width, int height);
  // Turns a position in a framebuffer of that size into logical screen coordinates.
  void to_screen(float px, float py, int width, int height, float& x, float& y) const;

 private:
  // A box in the framebuffer, measured from its top left corner.
  struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
  };
  // Where the 640x480 picture goes, and where the bezel goes in the CRT mode.
  Rect screen_rect(int width, int height) const;
  Rect bezel_rect(int width, int height) const;
  bool crt_active() const;
  bool prepare_target(int width, int height);
  void draw_content(const DrawList& list);
  void draw_content_opaque(const DrawList& list);
  void draw_crt(const Rect& screen, int height);
  void draw_bezel(const Rect& box, int height);

  bool uses_bezel() const;

  int aspect_ = 0;
  int crt_filter_ = 0;
  float scene_opacity_ = 1.0f;
  GLuint program_ = 0;
  GLuint buffer_ = 0;
  GLint position_ = -1;
  GLint uv_ = -1;
  GLint color_ = -1;
  GLint clamp_ = -1;

  void draw_scene(const DrawList& list);
  void draw_meshes(const DrawList& list);

  GLuint mesh_program_ = 0;
  GLuint mesh_buffer_ = 0;
  GLint mesh_position_ = -1;
  GLint mesh_uv_ = -1;
  GLint mesh_matrix_ = -1;
  GLint mesh_opacity_ = -1;
  GLint mesh_color_ = -1;

  GLuint scene_program_ = 0;
  GLint scene_position_ = -1;
  GLint scene_uv_ = -1;
  GLint scene_matrix_ = -1;
  GLint scene_opacity_uniform_ = -1;
  GLint scene_dither_ = -1;
  float view_origin_x_ = 0, view_origin_y_ = 0, view_width_ = 640, view_height_ = 480;
  std::unordered_map<const ScenePart*, GLuint> scene_buffers_;

  // CRT mode: the picture is drawn into target_texture_, then onto the screen through the CRT shader.
  bool framebuffers_ = false;
  bool target_failed_ = false;
  GLuint crt_program_ = 0;
  GLint crt_position_ = -1;
  GLint crt_size_ = -1;
  GLuint quad_buffer_ = 0;
  GLuint target_framebuffer_ = 0;
  GLuint target_texture_ = 0;
  GLuint target_depth_ = 0;
  int target_width_ = 0;
  int target_height_ = 0;

  GLuint bezel_texture_ = 0;
  GLuint bezel_buffer_ = 0;
  BezelHole bezel_hole_;
};

}  // namespace piu
