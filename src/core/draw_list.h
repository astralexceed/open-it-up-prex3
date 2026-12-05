// What a screen wants drawn this frame, independent of the graphics API.

#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace piu {

// Sprites are tiles packed edge to edge in one texture. Scaled with bilinear
// filtering, an edge would blend with the next tile and show as a line. The
// texture coordinates stay exact, so a tile lines up with the one beside it, and
// the sampling is held inside the centers of the tile's own texels (Vertex's
// u_min..v_max). At 640x480 this is what the original drew: every pixel lands on
// a texel center.
inline void texel_centers(float first, float last, float size, float& low, float& high) {
  low = (first < last ? first : last) + 0.5f;
  high = (first < last ? last : first) - 0.5f;
  if (low > high) low = high = (first + last) * 0.5f;
  low /= size;
  high /= size;
}

// Logical screen used by the original game. Renderers scale it to any size.
inline constexpr float kScreenWidth = 640.0f;
inline constexpr float kScreenHeight = 480.0f;

using TextureId = unsigned int;

struct Scene;

struct Color {
  float r, g, b, a;
};

struct Vertex {
  float x, y, u, v;
  Color color;
  // Where the sampling is held (texture units); the default holds nothing.
  float u_min = -1000.0f, v_min = -1000.0f, u_max = 1000.0f, v_max = 1000.0f;
};

// 2nd: the dancer and its stage lights, in world space.
struct MeshVertex {
  float x, y, z, u, v;
};

// How a batch of triangles blends: none, SRC_ALPHA / ONE_MINUS_SRC_ALPHA, or SRC_ALPHA / ONE.
enum class MeshBlend { kOpaque, kAlpha, kAdd };

struct MeshBatch {
  TextureId texture;
  std::size_t first;
  std::size_t count;
  Color color{1, 1, 1, 1};  // What the texture is multiplied by.
  MeshBlend blend = MeshBlend::kAlpha;
};

struct Batch {
  TextureId texture;
  std::size_t first;
  std::size_t count;
  // The blend of the Premiere 2's BGA engine: 0 SRC_ALPHA / ONE_MINUS_SRC_ALPHA,
  // 1 SRC_ALPHA / ONE (added), 2 SRC_ALPHA_SATURATE / SRC_COLOR, 3 DST_COLOR / SRC_ALPHA,
  // 4 ONE_MINUS_DST_COLOR / ONE_MINUS_SRC_COLOR.
  int blend = 0;
};

// Renderer-neutral textured geometry in logical coordinates, y pointing down.
class DrawList {
 public:
  void clear() {
    vertices_.clear();
    batches_.clear();
    scene_ = nullptr;
    mesh_vertices_.clear();
    mesh_batches_.clear();
    mesh_depth_test_ = true;
  }

  // 3D triangles drawn before the 2D geometry, with depth test and back faces culled
  // (front faces counter-clockwise), through one projection and view matrix.
  void set_mesh_matrix(const std::array<float, 16>& matrix) { mesh_matrix_ = matrix; }
  void mesh_triangle(TextureId texture, const MeshVertex& a, const MeshVertex& b, const MeshVertex& c,
                     const Color& color = {1, 1, 1, 1}, MeshBlend blend = MeshBlend::kAlpha) {
    if (mesh_batches_.empty() || mesh_batches_.back().texture != texture || !same(mesh_batches_.back().color, color) ||
        mesh_batches_.back().blend != blend) {
      mesh_batches_.push_back({texture, mesh_vertices_.size(), 0, color, blend});
    }
    mesh_vertices_.insert(mesh_vertices_.end(), {a, b, c});
    mesh_batches_.back().count += 3;
  }
  const std::vector<MeshVertex>& mesh_vertices() const { return mesh_vertices_; }
  const std::vector<MeshBatch>& mesh_batches() const { return mesh_batches_; }
  const std::array<float, 16>& mesh_matrix() const { return mesh_matrix_; }
  // F2's 3D BGAs (the songs taken from EXTRA) draw with the depth test off, in their own order.
  void set_mesh_depth_test(bool on) { mesh_depth_test_ = on; }
  bool mesh_depth_test() const { return mesh_depth_test_; }

  // A 3D background, drawn before all the 2D geometry.
  void set_scene(const Scene* scene, const std::array<float, 16>& matrix, int base_model) {
    scene_ = scene;
    scene_matrix_ = matrix;
    scene_base_model_ = base_model;
  }

  const Scene* scene() const { return scene_; }
  const std::array<float, 16>& scene_matrix() const { return scene_matrix_; }
  int scene_base_model() const { return scene_base_model_; }

  // Corners in order around the quad.
  void quad(TextureId texture, const Vertex& a, const Vertex& b, const Vertex& c, const Vertex& d, int blend = 0) {
    if (batches_.empty() || batches_.back().texture != texture || batches_.back().blend != blend) {
      batches_.push_back({texture, vertices_.size(), 0, blend});
    }
    vertices_.insert(vertices_.end(), {a, b, c, a, c, d});
    batches_.back().count += 6;
  }

  const std::vector<Vertex>& vertices() const { return vertices_; }
  const std::vector<Batch>& batches() const { return batches_; }

 private:
  std::vector<Vertex> vertices_;
  std::vector<Batch> batches_;
  const Scene* scene_ = nullptr;
  std::array<float, 16> scene_matrix_{};
  int scene_base_model_ = 0;
  std::vector<MeshVertex> mesh_vertices_;
  std::vector<MeshBatch> mesh_batches_;
  std::array<float, 16> mesh_matrix_{};
  bool mesh_depth_test_ = true;
  static bool same(const Color& a, const Color& b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }
};

}  // namespace piu
