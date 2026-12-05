// The SE's interface pieces (.SP2) and the text of font.tga.

#include "core/ui3.h"

#include <cctype>
#include <sstream>

namespace piu {
namespace {

constexpr float kUv = 0.00390625f;  // 1/256.

std::string stem(std::string_view name) {
  std::string out(name);
  const std::size_t slash = out.find_last_of("/\\");
  if (slash != std::string::npos) out = out.substr(slash + 1);
  const std::size_t dot = out.rfind('.');
  if (dot != std::string::npos) out = out.substr(0, dot);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

}  // namespace

Sp2 load_sp2(Host& host, std::string_view res, std::string_view text) {
  Sp2 out;
  std::istringstream in{std::string(text)};
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    std::string tag;
    if (!(words >> tag) || tag != "T") continue;
    Sp2Piece p;
    std::string texture;
    int x = 0, y = 0, w = 0, h = 0, u = 0, v = 0, uw = 0, vh = 0;
    if (!(words >> p.name >> texture >> x >> y >> w >> h >> u >> v >> uw >> vh)) continue;
    p.texture_name = stem(texture);
    p.texture = host.texture("png/" + std::string(res) + "/" + p.texture_name);
    p.x0 = x;
    p.y0 = y;
    p.x1 = x + w;
    p.y1 = y + h;
    p.u0 = static_cast<float>(u) * kUv;
    p.v0 = static_cast<float>(v) * kUv;
    p.u1 = static_cast<float>(uw) * kUv + p.u0;
    p.v1 = static_cast<float>(vh) * kUv + p.v0;
    out.pieces.push_back(std::move(p));
  }
  return out;
}

void draw_piece(Gl2D& gl, const Sp2Piece& p) {
  if (!p.texture.valid()) return;
  const auto x0 = static_cast<float>(p.x0), x1 = static_cast<float>(p.x1);
  const auto y0 = static_cast<float>(p.y0), y1 = static_cast<float>(p.y1);
  gl.tile(p.texture.id, p.texture.width, p.texture.height, {x0, y1, p.u0, p.v0}, {x1, y1, p.u1, p.v0},
          {x1, y0, p.u1, p.v1}, {x0, y0, p.u0, p.v1});
}

void draw_strip(Gl2D& gl, const Sp2Piece& p, int a, int b) {
  if (!p.texture.valid()) return;
  const auto x0 = static_cast<float>(p.x0), x1 = static_cast<float>(p.x1);
  const auto ya = static_cast<float>(a), yb = static_cast<float>(b);
  gl.tile(p.texture.id, p.texture.width, p.texture.height, {x0, yb, p.u0, p.v0}, {x1, yb, p.u1, p.v0},
          {x1, ya, p.u1, p.v1}, {x0, ya, p.u0, p.v1});
}

bool Ui::load(Host& host) {
  // The original draws font.tga one texel to one pixel of its 640x480 screen, so its strokes
  // (2 texels) come out solid. Stretched to a bigger window with linear filtering they would
  // thin out at the edges: the port uploads it 4 times bigger, each texel a block of 4x4, so
  // the strokes keep their weight at any size. Port detail, not in the original.
  font = Texture{};
  if (const std::optional<Pixels> small = host.pixels("png/00/font")) {
    constexpr int kScale = 4;
    const auto c = static_cast<std::size_t>(small->channels);
    Pixels big{small->width * kScale, small->height * kScale, small->channels, {}};
    big.data.resize(static_cast<std::size_t>(big.width) * static_cast<std::size_t>(big.height) * c);
    for (int y = 0; y < big.height; ++y) {
      for (int x = 0; x < big.width; ++x) {
        const std::size_t from = (static_cast<std::size_t>(y / kScale) * static_cast<std::size_t>(small->width) +
                                  static_cast<std::size_t>(x / kScale)) * c;
        const std::size_t to = (static_cast<std::size_t>(y) * static_cast<std::size_t>(big.width) + static_cast<std::size_t>(x)) * c;
        for (std::size_t k = 0; k < c; ++k) big.data[to + k] = small->data[from + k];
      }
    }
    bleed_transparent(big);
    if (!big.data.empty()) font = host.upload(0, big);
  }
  if (!font.valid()) font = host.texture("png/00/font");
  event = host.texture("png/00/event");
  const auto sp2 = [&host](const char* name, Sp2& into) {
    const std::optional<std::string> text = host.read_text(std::string("spr/00/") + name);
    if (!text) return false;
    into = load_sp2(host, "00", *text);
    return true;
  };
  bool ok = font.valid();
  ok = sp2("arrow541", arrow541) && ok;
  ok = sp2("arrow542", arrow542) && ok;
  ok = sp2("arrow543", arrow543) && ok;
  ok = sp2("arrow544", arrow544) && ok;
  ok = sp2("arrow545", arrow545) && ok;
  // PREX 2 loads no arrow0.sp2: its holds are drawn from arrowETC.sp2.
  return ok;
}

void Ui::piece(Gl2D& gl, int x, int y, int index) const {
  gl.translate(static_cast<float>(x), static_cast<float>(y));
  if (index >= 0 && index < static_cast<int>(arrow541.pieces.size())) {
    draw_piece(gl, arrow541.pieces[static_cast<std::size_t>(index)]);
  }
  gl.translate(static_cast<float>(-x), static_cast<float>(-y));
}

void Ui::text(Gl2D& gl, int x, int y, std::string_view s) const {
  constexpr float kCellU = 0.03125f;
  constexpr float kCellV = 0.05859375f;  // 15/256
  if (text_hook) {
    text_hook(gl, x, y, s);
    return;
  }
  if (!font.valid()) {
    return;
  }
  for (const char ch : s) {
    const int c = static_cast<unsigned char>(ch);
    if (c > 0x20 && c <= 0x7f) {
      const int k = c - 0x20;
      const float u = static_cast<float>(k % 32) * kCellU;
      const float v = static_cast<float>(k / 32) * kCellV;
      const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
      gl.quad(font.id, {fx, fy + 15, u, v}, {fx, fy, u, v + kCellV}, {fx + 8, fy, u + kCellU, v + kCellV},
              {fx + 8, fy + 15, u + kCellU, v});
    }
    x += 8;
  }
}

}  // namespace piu
