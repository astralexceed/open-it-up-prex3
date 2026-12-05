// The Collection's 3D tunnel: the remixes of the 1st and of the 2nd fly through it.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/assets.h"

namespace piu {

struct ScenePart {
  std::string texture;
  // Interleaved x, y, z, u, v.
  std::vector<float> vertices;
  TextureId texture_id = 0;
};

struct SceneModel {
  std::vector<ScenePart> parts;
};

// T01 to T19 plus one camera key per two frames (model/tunnel.json).
struct Scene {
  std::vector<SceneModel> models;
  // Eye x, y, z and target x, y, z, already scaled.
  std::vector<std::array<float, 6>> camera;
};

std::optional<Scene> parse_scene(std::string_view json);
void request_scene_assets(const Scene& scene, Assets& assets);
void resolve_scene(Scene& scene, const Assets& assets);

// The first of the two consecutive models drawn at a camera key; -1 draws none.
int tunnel_base_model(int key);
// Column-major view and projection matrix for a camera key: gluPerspective(60, 4:3, 1, 500)
// and gluLookAt with Z up.
std::array<float, 16> tunnel_matrix(const std::array<float, 6>& camera);

}  // namespace piu
