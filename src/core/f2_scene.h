// F2 System's 3D BGAs (EXTRA's "sgl" engine, which the PREX carries for the 22 songs it takes
// from EXTRA): BGA\NNN.DAT holds a scene, main.vsl, that names
// up to 99 models (.tc) and gives, per frame of the song, up to three of them with their own
// frame. A model has materials (colors per frame, a picture or an .ifl list of pictures, an
// optional alpha picture) and objects (triangles and a matrix per frame).

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/draw_list.h"
#include "core/host.h"

namespace piu {

class F2Scene {
 public:
  using ReadBytes = std::function<std::optional<std::string>(const std::string&)>;
  using LoadPixels = std::function<std::optional<Pixels>(const std::string&)>;
  // Uploads a picture into a texture of the scene (reusing `id` when it is not 0).
  using Upload = std::function<Texture(TextureId id, const Pixels&)>;

  // f2/<res>/main.vsl and its models, pictures from png/<res>/. False when main.vsl or
  // one of its models is missing or damaged.
  bool load(const std::string& res, const ReadBytes& read, const LoadPixels& pixels, const Upload& upload);
  bool loaded() const { return !timeline_.empty(); }
  int frames() const { return static_cast<int>(timeline_.size()); }
  // The scene's frame into the list's 3D part (drawn before the 2D one).
  void draw(DrawList& out, int frame);
  // The textures it uploaded, for the next scene to reuse.
  std::vector<TextureId> release_textures();
  void reuse_textures(std::vector<TextureId> ids) { spare_ = std::move(ids); }

  struct Material {
    std::string name;
    int flags = 0;
    std::vector<std::array<float, 4>> diffuse;  // per key
    bool textured = false;
    std::vector<TextureId> pictures;            // per frame of the .ifl (or one)
    std::vector<bool> alpha;                    // per picture: an alpha map was given
  };
  struct Object {
    std::vector<int> material;  // per part: an index of materials_ (-1 none)
    std::vector<int> count;     // per part: vertices (three a triangle)
    std::vector<MeshVertex> vertices;
    std::vector<std::array<float, 16>> matrices;  // per frame, column major
  };
  struct Model {
    std::vector<Object> objects;
  };

 private:
  int material_index(const std::string& name) const;
  int load_material(const std::string& data, std::size_t& at, const std::string& res, const LoadPixels& pixels,
                    const Upload& upload, const ReadBytes& read);
  Texture upload_picture(const Pixels& image, const Upload& upload);

  std::vector<Material> materials_;
  std::vector<Model> models_;
  std::vector<std::array<std::int16_t, 6>> timeline_;
  std::vector<TextureId> uploaded_;
  std::vector<TextureId> spare_;
  TextureId bound_ = 0;  // OpenGL keeps the last texture bound for parts without one.
};

}  // namespace piu
