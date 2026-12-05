// Formats new in Pump It Up EXTRA. See extra_formats.h.

#include "extractor/extra_formats.h"

#include <cstdio>
#include <cstring>

namespace piu::extract {
namespace {

constexpr char kF2Signature[] = "fa!^`;_}<= ~..~";

std::uint32_t le32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
         static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint16_t le16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }

float f32(const std::uint8_t* p) {
  const std::uint32_t bits = le32(p);
  float value;
  std::memcpy(&value, &bits, sizeof value);
  return value;
}

std::string number(double value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.4f", value);
  std::string out = text;
  while (!out.empty() && out.back() == '0') out.pop_back();
  if (!out.empty() && out.back() == '.') out.pop_back();
  return out;
}

}  // namespace

std::optional<std::vector<ResEntry>> parse_f2(const Bytes& data) {
  constexpr std::size_t kEntries = 0x4C, kEntry = 40;
  if (data.size() < kEntries || std::memcmp(&data[0x38], kF2Signature, sizeof kF2Signature - 1) != 0) return std::nullopt;
  const std::uint32_t count = le32(&data[0x34]);
  if (kEntries + std::size_t{count} * kEntry > data.size()) return std::nullopt;
  std::vector<ResEntry> entries;
  entries.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint8_t* p = &data[kEntries + std::size_t{i} * kEntry];
    std::size_t length = 0;
    while (length < 32 && p[length] != 0) ++length;
    const std::uint32_t offset = le32(p + 32), size = le32(p + 36);
    if (std::size_t{offset} + size > data.size()) return std::nullopt;
    entries.push_back({std::string(reinterpret_cast<const char*>(p), length), offset, size});
  }
  return entries;
}

bool is_not5(const Bytes& data) { return data.size() >= 16 && std::memcmp(data.data(), "pump 5.0", 8) == 0; }

std::string not5_to_json(const Bytes& data, std::string_view source) {
  constexpr std::size_t kHead = 16, kInfo = 200;
  if (!is_not5(data)) return {};
  const std::size_t rows = le16(&data[0x0A]);
  if (kHead + kInfo + rows * 6 != data.size()) return {};
  const std::uint8_t* info = &data[kHead];
  if (!(f32(info) > 0.0f) || le32(info + 0x78) == 0) return {};
  const std::uint8_t* taps = info + kInfo;
  const std::uint8_t* starts = taps + rows * 2;
  const std::uint8_t* ends = starts + rows * 2;

  std::string out = "{\"source\":\"";
  for (const char c : source) {
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  out += "\",\"format\":5,\"bpm\":[";
  for (int i = 0; i < 10; ++i) out += (i ? "," : "") + number(f32(info + i * 4));
  out += "],\"start\":[";
  for (int i = 0; i < 10; ++i) out += (i ? "," : "") + std::to_string(le32(info + 0x28 + i * 4));
  out += "],\"change\":[";
  for (int i = 0; i < 10; ++i) out += (i ? "," : "") + std::to_string(le32(info + 0x50 + i * 4));
  out += "],\"rows_per_beat\":" + std::to_string(le32(info + 0x78)) + ",\"cd_track\":" + std::to_string(le32(info + 0x80)) +
         ",\"rows\":" + std::to_string(rows) + ",\"steps\":[";
  // Each row that holds anything, as the file has it: the taps, the starts of held notes
  // and their ends, a bit per column (0x200 column 0 ... 1 column 9). The game's loader
  // turns them into its cells; the port runs the same steps on load.
  bool first = true;
  for (std::size_t row = 0; row < rows; ++row) {
    const unsigned tap = le16(taps + row * 2), start = le16(starts + row * 2), end = le16(ends + row * 2);
    if ((tap | start | end) == 0) continue;
    if (!first) out += ',';
    first = false;
    out += "{\"row\":" + std::to_string(row) + ",\"a\":" + std::to_string(tap) + ",\"b\":" + std::to_string(start) +
           ",\"c\":" + std::to_string(end) + "}";
  }
  out += "]}";
  return out;
}

std::optional<Image> decode_f2_bmp(const std::uint8_t* data, std::size_t size) {
  // The 14 and 40 bytes of the headers field by field; width at 18, height at 22,
  // bits per pixel at 28. Every pixel is written with alpha 0 when r + g + b is 0 and 255
  // otherwise, the same rule the port applies to an RGB picture.
  constexpr std::size_t kPixels = 54;
  if (size < kPixels || data[0] != 'B' || data[1] != 'M') return std::nullopt;
  const auto u32 = [&](std::size_t at) {
    return static_cast<std::uint32_t>(data[at] | data[at + 1] << 8 | data[at + 2] << 16 | static_cast<std::uint32_t>(data[at + 3]) << 24);
  };
  const std::uint32_t width = u32(18), height = u32(22);
  const unsigned bits = static_cast<unsigned>(data[28] | data[29] << 8);
  if (bits != 24 || width == 0 || height == 0 || width > 4096 || height > 4096) return std::nullopt;
  const std::size_t row = static_cast<std::size_t>(width) * 3;
  if (size < kPixels + row * height) return std::nullopt;
  Image image;
  image.width = static_cast<int>(width);
  image.height = static_cast<int>(height);
  image.channels = 3;
  image.pixels.resize(row * height);
  for (std::uint32_t y = 0; y < height; ++y) {
    const std::uint8_t* in = data + kPixels + row * y;
    std::uint8_t* out = image.pixels.data() + row * (height - 1 - y);
    for (std::uint32_t x = 0; x < width; ++x) {
      out[x * 3] = in[x * 3 + 2];
      out[x * 3 + 1] = in[x * 3 + 1];
      out[x * 3 + 2] = in[x * 3];
    }
  }
  return image;
}

}  // namespace piu::extract
