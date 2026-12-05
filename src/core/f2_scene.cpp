// F2 System's 3D BGAs.

#include "core/f2_scene.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace piu {
namespace {

std::string lower_name(const std::string& name) {
  std::string s = name;
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string lower_stem(const std::string& name) {
  std::string s = name;
  const std::size_t slash = s.find_last_of("/\\");
  if (slash != std::string::npos) s = s.substr(slash + 1);
  const std::size_t dot = s.rfind('.');
  if (dot != std::string::npos) s = s.substr(0, dot);
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

bool ends_with_ifl(const std::string& name) {
  if (name.size() < 4) return false;
  std::string e = name.substr(name.size() - 4);
  std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return e == ".ifl";
}

struct Reader {
  const std::string& d;
  std::size_t& at;
  bool ok = true;
  std::int32_t i32() {
    if (at + 4 > d.size()) {
      ok = false;
      return 0;
    }
    std::int32_t v;
    std::memcpy(&v, d.data() + at, 4);
    at += 4;
    return v;
  }
  float f32() {
    if (at + 4 > d.size()) {
      ok = false;
      return 0;
    }
    float v;
    std::memcpy(&v, d.data() + at, 4);
    at += 4;
    return v;
  }
  std::string name32() {
    if (at + 32 > d.size()) {
      ok = false;
      return {};
    }
    const char* p = d.data() + at;
    at += 32;
    return std::string(p, strnlen(p, 32));
  }
  void skip(std::size_t n) {
    if (at + n > d.size()) ok = false;
    at += n;
  }
};

// The names of an .ifl, one a line (the first word; ';' starts a comment), or the
// name itself.
std::vector<std::string> picture_list(const std::string& name, const F2Scene::ReadBytes& read, const std::string& res) {
  std::vector<std::string> out;
  if (!ends_with_ifl(name)) {
    out.push_back(name);
    return out;
  }
  const std::optional<std::string> text = read("f2/" + res + "/" + lower_name(name));
  if (!text) return out;
  std::size_t i = 0;
  while (i < text->size()) {
    std::size_t end = text->find('\n', i);
    if (end == std::string::npos) end = text->size();
    const std::string line = text->substr(i, end - i);
    i = end + 1;
    if (line.empty() || line[0] == ';') continue;
    std::size_t a = 0;
    while (a < line.size() && std::isspace(static_cast<unsigned char>(line[a]))) ++a;
    std::size_t b = a;
    while (b < line.size() && !std::isspace(static_cast<unsigned char>(line[b]))) ++b;
    if (b > a) out.push_back(line.substr(a, b - a));
  }
  return out;
}

std::array<float, 16> multiply(const std::array<float, 16>& a, const std::array<float, 16>& b) {
  std::array<float, 16> r{};
  for (int c = 0; c < 4; ++c) {
    for (int row = 0; row < 4; ++row) {
      float s = 0;
      for (int k = 0; k < 4; ++k) s += a[static_cast<std::size_t>(k * 4 + row)] * b[static_cast<std::size_t>(c * 4 + k)];
      r[static_cast<std::size_t>(c * 4 + row)] = s;
    }
  }
  return r;
}

}  // namespace

int F2Scene::material_index(const std::string& name) const {
  // By name, without case; the first loaded wins.
  for (std::size_t i = 0; i < materials_.size(); ++i) {
    if (lower_stem(materials_[i].name + ".x") == lower_stem(name + ".x")) return static_cast<int>(i);
  }
  return -1;
}

Texture F2Scene::upload_picture(const Pixels& image, const Upload& upload) {
  TextureId id = 0;
  if (!spare_.empty()) {
    id = spare_.back();
    spare_.pop_back();
  }
  const Texture t = upload(id, image);
  if (t.valid()) uploaded_.push_back(t.id);
  return t;
}

int F2Scene::load_material(const std::string& data, std::size_t& at, const std::string& res, const LoadPixels& pixels,
                           const Upload& upload, const ReadBytes& read) {
  Reader r{data, at};
  Material m;
  m.name = r.name32();
  const int textured = r.i32();
  r.i32();  // 1 when an alpha picture is named
  std::string image, alpha;
  if (textured != 0) {
    const int n = r.i32();
    for (int k = 0; k < n && r.ok; ++k) {
      if (k == 0) {
        image = r.name32();
        alpha = r.name32();
      } else {
        r.skip(64);
      }
    }
  }
  const int keys = r.i32();
  if (!r.ok || keys <= 0) return -1;
  // The colors: diffuse (what glColor4fv takes), ambient, specular, emission (4 floats a
  // key each; no lighting is on) and the shininess (one).
  m.diffuse.resize(static_cast<std::size_t>(keys));
  for (auto& c : m.diffuse) {
    for (float& v : c) v = r.f32();
  }
  r.skip(static_cast<std::size_t>(keys) * (16 * 3 + 4));
  m.flags = r.i32();
  r.i32();
  r.skip(8);
  if (!r.ok) return -1;
  if (material_index(m.name) >= 0) return 0;  // The name's first material stays.
  if (textured != 0) {
    // The pictures (an .ifl or one) and their alpha pictures, matched in count.
    std::vector<std::string> images = picture_list(image, read, res);
    std::vector<std::string> alphas = alpha.empty() ? std::vector<std::string>{std::string()} : picture_list(alpha, read, res);
    if (images.size() > 1 && alphas.size() == 1) {
      alphas.assign(images.size(), alphas[0]);
    } else if (images.size() == 1 && alphas.size() > 1) {
      images.assign(alphas.size(), images[0]);
    } else {
      const std::size_t n = std::min(images.size(), alphas.size());
      images.resize(n);
      alphas.resize(n);
    }
    m.textured = !images.empty();
    for (std::size_t k = 0; k < images.size(); ++k) {
      // An RGB picture's black is transparent; an alpha picture of the same
      // size gives the alpha instead, (r + g + b) / 3.
      TextureId id = 0;
      if (std::optional<Pixels> p = pixels("png/" + res + "/" + lower_stem(images[k]))) {
        Pixels rgba{p->width, p->height, 4, {}};
        rgba.data.resize(static_cast<std::size_t>(p->width) * static_cast<std::size_t>(p->height) * 4);
        const auto c = static_cast<std::size_t>(p->channels);
        bool ok = c >= 3;
        for (std::size_t i = 0; ok && i < rgba.data.size() / 4; ++i) {
          const std::uint8_t* s = &p->data[i * c];
          rgba.data[i * 4 + 0] = s[0];
          rgba.data[i * 4 + 1] = s[1];
          rgba.data[i * 4 + 2] = s[2];
          rgba.data[i * 4 + 3] = c == 4 ? s[3] : (s[0] + s[1] + s[2] == 0 ? 0 : 255);
        }
        if (ok && alphas[k].size() >= 2) {
          const std::optional<Pixels> a = pixels("png/" + res + "/" + lower_stem(alphas[k]));
          ok = a && a->width == p->width && a->height == p->height && a->channels >= 3;
          for (std::size_t i = 0; ok && i < rgba.data.size() / 4; ++i) {
            const std::uint8_t* s = &a->data[i * static_cast<std::size_t>(a->channels)];
            const auto sum = static_cast<float>(s[0] + s[1] + s[2]);
            rgba.data[i * 4 + 3] = static_cast<std::uint8_t>(static_cast<int>(sum * 0.33333334f));
          }
        }
        if (ok) id = upload_picture(rgba, upload).id;
      }
      m.pictures.push_back(id);
      m.alpha.push_back(alphas[k].size() > 2);
    }
  }
  materials_.push_back(std::move(m));
  return 0;
}

bool F2Scene::load(const std::string& res, const ReadBytes& read, const LoadPixels& pixels, const Upload& upload) {
  materials_.clear();
  models_.clear();
  timeline_.clear();
  bound_ = 0;
  const std::optional<std::string> vsl = read("f2/" + res + "/main.vsl");
  if (!vsl) return false;
  std::size_t at = 0;
  Reader r{*vsl, at};
  int count = r.i32();
  if (count >= 100) count = 99;
  std::vector<std::string> names;
  for (int i = 0; i < count && r.ok; ++i) names.push_back(r.name32());
  for (const std::string& name : names) {
    // Materials, two numbers, then the objects.
    const std::optional<std::string> tc = read("f2/" + res + "/" + lower_name(name));
    if (!tc) return false;
    std::size_t p = 0;
    Reader m{*tc, p};
    const int materials = m.i32();
    for (int i = 0; i < materials && m.ok; ++i) {
      if (load_material(*tc, p, res, pixels, upload, read) < 0) return false;
    }
    m.i32();
    m.i32();
    Model model;
    const int objects = m.i32();
    for (int j = 0; j < objects && m.ok; ++j) {
      Object o;
      const int parts = m.i32();
      if (parts < 0) return false;
      for (int k = 0; k < parts; ++k) o.material.push_back(material_index(m.name32()));
      int total = 0;
      for (int k = 0; k < parts; ++k) {
        o.count.push_back(m.i32());
        total += o.count.back();
      }
      if (total < 0 || !m.ok) return false;
      o.vertices.resize(static_cast<std::size_t>(total));
      for (MeshVertex& v : o.vertices) {
        v.x = m.f32(), v.y = m.f32(), v.z = m.f32(), v.u = m.f32(), v.v = m.f32();
      }
      const int frames = m.i32();
      if (frames < 0 || !m.ok) return false;
      o.matrices.resize(static_cast<std::size_t>(frames));
      for (auto& mat : o.matrices) {
        // Three columns and the translation; the 4th row is 0, 0, 0, 1.
        float f[12];
        for (float& v : f) v = m.f32();
        mat = {f[0], f[1], f[2], 0, f[3], f[4], f[5], 0, f[6], f[7], f[8], 0, f[9], f[10], f[11], 1};
      }
      model.objects.push_back(std::move(o));
    }
    if (!m.ok) return false;
    models_.push_back(std::move(model));
  }
  const int frames = r.i32();
  for (int i = 0; i < frames && r.ok; ++i) {
    std::array<std::int16_t, 6> e{};
    if (at + 12 > vsl->size()) break;
    std::memcpy(e.data(), vsl->data() + at, 12);
    at += 12;
    timeline_.push_back(e);
  }
  return !timeline_.empty();
}

std::vector<TextureId> F2Scene::release_textures() {
  std::vector<TextureId> out = std::move(uploaded_);
  out.insert(out.end(), spare_.begin(), spare_.end());
  uploaded_.clear();
  spare_.clear();
  return out;
}

void F2Scene::draw(DrawList& out, int frame) {
  // gluPerspective(73.74, 4 / 3, 0.01, 15) and gluLookAt from (0, 0, 3.2) to (0, 0, -1); no
  // depth test, back faces culled.
  constexpr double kPi = 3.14159265358979323846;
  const double f = 1.0 / std::tan(73.74 * kPi / 360.0);
  const double n = 0.01, far = 15.0, aspect = 1.3333333333333333;
  std::array<float, 16> projection{};
  projection[0] = static_cast<float>(f / aspect);
  projection[5] = static_cast<float>(f);
  projection[10] = static_cast<float>((far + n) / (n - far));
  projection[11] = -1;
  projection[14] = static_cast<float>(2 * far * n / (n - far));
  std::array<float, 16> view{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -3.2f, 1};
  out.set_mesh_matrix(multiply(projection, view));
  out.set_mesh_depth_test(false);
  if (frame < 0 || frame >= static_cast<int>(timeline_.size())) return;
  const auto& e = timeline_[static_cast<std::size_t>(frame)];
  for (int k = 0; k < 3; ++k) {
    const int index = e[static_cast<std::size_t>(k)];
    if (index < 0 || index >= static_cast<int>(models_.size())) continue;
    const int mf = e[static_cast<std::size_t>(k + 3)];
    for (const Object& o : models_[static_cast<std::size_t>(index)].objects) {
      if (mf < 0 || mf >= static_cast<int>(o.matrices.size())) continue;
      const std::array<float, 16>& m = o.matrices[static_cast<std::size_t>(mf)];
      std::size_t v = 0;
      for (std::size_t part = 0; part < o.material.size(); ++part) {
        const int count = o.count[part];
        // The material's key, its picture, its blending, then its color.
        Color color{1, 1, 1, 1};
        MeshBlend blend = MeshBlend::kAlpha;
        if (o.material[part] >= 0) {
          const Material& mat = materials_[static_cast<std::size_t>(o.material[part])];
          const auto& c = mat.diffuse[static_cast<std::size_t>(mf) % mat.diffuse.size()];
          color = {std::clamp(c[0], 0.0f, 1.0f), std::clamp(c[1], 0.0f, 1.0f), std::clamp(c[2], 0.0f, 1.0f),
                   std::clamp(c[3], 0.0f, 1.0f)};
          bool alpha_map = false;
          if (mat.textured && !mat.pictures.empty()) {
            const std::size_t t = static_cast<std::size_t>(mf) % mat.pictures.size();
            alpha_map = mat.alpha[t];
            if (mat.pictures[t] != 0) bound_ = mat.pictures[t];
          }
          std::int32_t bits;
          std::memcpy(&bits, &c[3], 4);
          if ((mat.flags & 0x10) != 0) blend = MeshBlend::kAdd;
          else if ((mat.flags & 0x20) != 0 || bits < 0x3f7d70a4 || alpha_map) blend = MeshBlend::kAlpha;
          else blend = MeshBlend::kOpaque;
        }
        for (int i = 0; i + 2 < count && v + static_cast<std::size_t>(i) + 2 < o.vertices.size(); i += 3) {
          MeshVertex t[3];
          for (int j = 0; j < 3; ++j) {
            const MeshVertex& s = o.vertices[v + static_cast<std::size_t>(i + j)];
            t[j] = {m[0] * s.x + m[4] * s.y + m[8] * s.z + m[12], m[1] * s.x + m[5] * s.y + m[9] * s.z + m[13],
                    m[2] * s.x + m[6] * s.y + m[10] * s.z + m[14], s.u, s.v};
          }
          out.mesh_triangle(bound_, t[0], t[1], t[2], color, blend);
        }
        v += static_cast<std::size_t>(count);
      }
    }
  }
}

}  // namespace piu
