// PNG decoder with its own inflate (RFC 1950/1951), so no library is needed.

#include "core/png.h"

#include <array>
#include <cstdlib>
#include <cstring>

namespace piu {
namespace {

using Bytes = std::vector<std::uint8_t>;

class BitReader {
 public:
  BitReader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}

  int bits(int count) {
    std::uint32_t value = buffer_;
    while (available_ < count) {
      if (position_ >= size_) {
        failed_ = true;
        return 0;
      }
      value |= static_cast<std::uint32_t>(data_[position_++]) << available_;
      available_ += 8;
    }
    buffer_ = value >> count;
    available_ -= count;
    return static_cast<int>(value & ((1u << count) - 1u));
  }

  // A stored block starts at the next whole byte.
  void align() {
    buffer_ = 0;
    available_ = 0;
  }
  bool byte(std::uint8_t& out) {
    if (position_ >= size_) return false;
    out = data_[position_++];
    return true;
  }
  bool failed() const { return failed_; }

 private:
  const std::uint8_t* data_;
  std::size_t size_;
  std::size_t position_ = 0;
  std::uint32_t buffer_ = 0;
  int available_ = 0;
  bool failed_ = false;
};

// Canonical Huffman code: how many codes of each length, and the symbols in code order.
struct Huffman {
  std::array<short, 16> count{};
  std::array<short, 288> symbol{};
};

bool build(Huffman& h, const short* lengths, int n) {
  h.count.fill(0);
  for (int i = 0; i < n; ++i) ++h.count[static_cast<std::size_t>(lengths[i])];
  if (h.count[0] == n) return true;  // No codes: only an error if one is used.
  int left = 1;
  for (int len = 1; len < 16; ++len) {
    left <<= 1;
    left -= h.count[static_cast<std::size_t>(len)];
    if (left < 0) return false;  // Over-subscribed.
  }
  std::array<short, 16> offsets{};
  for (int len = 1; len < 15; ++len) {
    offsets[static_cast<std::size_t>(len + 1)] =
        static_cast<short>(offsets[static_cast<std::size_t>(len)] + h.count[static_cast<std::size_t>(len)]);
  }
  for (int i = 0; i < n; ++i) {
    if (lengths[i] != 0) h.symbol[static_cast<std::size_t>(offsets[static_cast<std::size_t>(lengths[i])]++)] = static_cast<short>(i);
  }
  return true;
}

int decode(BitReader& in, const Huffman& h) {
  int code = 0;
  int first = 0;
  int index = 0;
  for (int len = 1; len < 16; ++len) {
    code |= in.bits(1);
    const int count = h.count[static_cast<std::size_t>(len)];
    if (code - count < first) return h.symbol[static_cast<std::size_t>(index + (code - first))];
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
    if (in.failed()) return -1;
  }
  return -1;
}

constexpr short kLengthBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                   31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr short kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr short kDistanceBase[30] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                     193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr short kDistanceExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool inflate_codes(BitReader& in, Bytes& out, const Huffman& lengths, const Huffman& distances) {
  for (;;) {
    int symbol = decode(in, lengths);
    if (symbol < 0) return false;
    if (symbol < 256) {
      out.push_back(static_cast<std::uint8_t>(symbol));
    } else if (symbol == 256) {
      return true;
    } else {
      symbol -= 257;
      if (symbol >= 29) return false;
      const int length = kLengthBase[symbol] + in.bits(kLengthExtra[symbol]);
      const int code = decode(in, distances);
      if (code < 0 || code >= 30) return false;
      const std::size_t distance = static_cast<std::size_t>(kDistanceBase[code] + in.bits(kDistanceExtra[code]));
      if (in.failed() || distance > out.size()) return false;
      const std::size_t from = out.size() - distance;
      for (int i = 0; i < length; ++i) out.push_back(out[from + static_cast<std::size_t>(i)]);
    }
  }
}

bool inflate_stored(BitReader& in, Bytes& out) {
  in.align();
  std::uint8_t b[4];
  for (auto& value : b) {
    if (!in.byte(value)) return false;
  }
  const unsigned length = b[0] | b[1] << 8;
  if ((length ^ 0xFFFFu) != static_cast<unsigned>(b[2] | b[3] << 8)) return false;
  for (unsigned i = 0; i < length; ++i) {
    std::uint8_t value = 0;
    if (!in.byte(value)) return false;
    out.push_back(value);
  }
  return true;
}

bool inflate_fixed(BitReader& in, Bytes& out) {
  static const auto tables = [] {
    std::pair<Huffman, Huffman> result;
    short lengths[288];
    int i = 0;
    for (; i < 144; ++i) lengths[i] = 8;
    for (; i < 256; ++i) lengths[i] = 9;
    for (; i < 280; ++i) lengths[i] = 7;
    for (; i < 288; ++i) lengths[i] = 8;
    build(result.first, lengths, 288);
    for (i = 0; i < 30; ++i) lengths[i] = 5;
    build(result.second, lengths, 30);
    return result;
  }();
  return inflate_codes(in, out, tables.first, tables.second);
}

bool inflate_dynamic(BitReader& in, Bytes& out) {
  static constexpr short kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  const int literal_count = in.bits(5) + 257;
  const int distance_count = in.bits(5) + 1;
  const int code_count = in.bits(4) + 4;
  if (literal_count > 286 || distance_count > 30 || in.failed()) return false;

  short lengths[320] = {};
  for (int i = 0; i < code_count; ++i) lengths[kOrder[i]] = static_cast<short>(in.bits(3));
  Huffman code_lengths;
  if (!build(code_lengths, lengths, 19)) return false;

  int index = 0;
  while (index < literal_count + distance_count) {
    int symbol = decode(in, code_lengths);
    if (symbol < 0) return false;
    if (symbol < 16) {
      lengths[index++] = static_cast<short>(symbol);
      continue;
    }
    short repeated = 0;
    int times = 0;
    if (symbol == 16) {
      if (index == 0) return false;
      repeated = lengths[index - 1];
      times = 3 + in.bits(2);
    } else if (symbol == 17) {
      times = 3 + in.bits(3);
    } else {
      times = 11 + in.bits(7);
    }
    if (index + times > literal_count + distance_count) return false;
    while (times-- > 0) lengths[index++] = repeated;
  }
  if (lengths[256] == 0) return false;  // A block always has its end code.

  Huffman literals;
  Huffman distances;
  if (!build(literals, lengths, literal_count)) return false;
  if (!build(distances, lengths + literal_count, distance_count)) return false;
  return inflate_codes(in, out, literals, distances);
}

// zlib stream: two header bytes, deflate blocks, and a checksum that is not checked.
bool inflate_zlib(const Bytes& stream, Bytes& out) {
  if (stream.size() < 2 || (stream[0] & 0x0F) != 8 || ((stream[0] << 8) | stream[1]) % 31 != 0) return false;
  if ((stream[1] & 0x20) != 0) return false;  // A preset dictionary never appears in PNG.
  BitReader in(stream.data() + 2, stream.size() - 2);
  for (;;) {
    const int last = in.bits(1);
    const int type = in.bits(2);
    if (in.failed()) return false;
    bool ok = false;
    if (type == 0) ok = inflate_stored(in, out);
    else if (type == 1) ok = inflate_fixed(in, out);
    else if (type == 2) ok = inflate_dynamic(in, out);
    if (!ok) return false;
    if (last != 0) return true;
  }
}

std::uint32_t be32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 |
         static_cast<std::uint32_t>(p[2]) << 8 | static_cast<std::uint32_t>(p[3]);
}

int paeth(int a, int b, int c) {
  const int p = a + b - c;
  const int pa = std::abs(p - a);
  const int pb = std::abs(p - b);
  const int pc = std::abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  return pb <= pc ? b : c;
}

// Undoes the filters of one image (or one interlace pass) in place. Returns false if a filter is unknown.
bool unfilter(std::uint8_t* data, std::size_t stride, std::size_t rows, std::size_t bpp) {
  const std::uint8_t* previous = nullptr;
  for (std::size_t y = 0; y < rows; ++y) {
    std::uint8_t* row = data + y * (stride + 1);
    const int filter = row[0];
    std::uint8_t* line = row + 1;
    for (std::size_t x = 0; x < stride; ++x) {
      const int a = x >= bpp ? line[x - bpp] : 0;
      const int b = previous != nullptr ? previous[x] : 0;
      const int c = previous != nullptr && x >= bpp ? previous[x - bpp] : 0;
      int add = 0;
      switch (filter) {
        case 0: break;
        case 1: add = a; break;
        case 2: add = b; break;
        case 3: add = (a + b) / 2; break;
        case 4: add = paeth(a, b, c); break;
        default: return false;
      }
      line[x] = static_cast<std::uint8_t>(line[x] + add);
    }
    previous = line;
  }
  return true;
}

}  // namespace

std::optional<RgbaImage> decode_png(const std::uint8_t* data, std::size_t size) {
  static constexpr std::uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (data == nullptr || size < 8 || std::memcmp(data, kSignature, 8) != 0) return std::nullopt;

  int width = 0;
  int height = 0;
  int color_type = -1;
  bool interlaced = false;
  Bytes stream;
  Bytes palette;
  Bytes palette_alpha;
  for (std::size_t offset = 8; offset + 12 <= size;) {
    const std::uint32_t length = be32(&data[offset]);
    if (length > size - offset - 12) return std::nullopt;
    const std::uint8_t* type = &data[offset + 4];
    const std::uint8_t* body = &data[offset + 8];
    if (std::memcmp(type, "IHDR", 4) == 0 && length == 13) {
      width = static_cast<int>(be32(body));
      height = static_cast<int>(be32(body + 4));
      if (body[8] != 8 || body[10] != 0 || body[11] != 0 || body[12] > 1) return std::nullopt;
      color_type = body[9];
      interlaced = body[12] == 1;
    } else if (std::memcmp(type, "PLTE", 4) == 0) {
      palette.assign(body, body + length);
    } else if (std::memcmp(type, "tRNS", 4) == 0) {
      palette_alpha.assign(body, body + length);
    } else if (std::memcmp(type, "IDAT", 4) == 0) {
      stream.insert(stream.end(), body, body + length);
    } else if (std::memcmp(type, "IEND", 4) == 0) {
      break;
    }
    offset += std::size_t{length} + 12;
  }

  std::size_t channels = 0;
  switch (color_type) {
    case 0: channels = 1; break;
    case 2: channels = 3; break;
    case 3: channels = 1; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: return std::nullopt;
  }
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) return std::nullopt;
  if (color_type == 3 && palette.size() < 3) return std::nullopt;

  Bytes raw;
  raw.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * channels + static_cast<std::size_t>(height) * 2);
  if (!inflate_zlib(stream, raw)) return std::nullopt;

  RgbaImage image;
  image.width = width;
  image.height = height;
  image.pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);
  const auto put = [&](std::size_t x, std::size_t y, const std::uint8_t* source) {
    std::uint8_t* out = &image.pixels[(y * static_cast<std::size_t>(width) + x) * 4];
    switch (color_type) {
      case 0: out[0] = out[1] = out[2] = source[0]; out[3] = 255; break;
      case 2: out[0] = source[0]; out[1] = source[1]; out[2] = source[2]; out[3] = 255; break;
      case 3: {
        const std::size_t index = source[0];
        if (index * 3 + 2 < palette.size()) {
          out[0] = palette[index * 3];
          out[1] = palette[index * 3 + 1];
          out[2] = palette[index * 3 + 2];
        }
        out[3] = index < palette_alpha.size() ? palette_alpha[index] : 255;
        break;
      }
      case 4: out[0] = out[1] = out[2] = source[0]; out[3] = source[1]; break;
      default: std::memcpy(out, source, 4); break;
    }
  };

  // Adam7 passes: start and step in x and y. Without interlacing, one pass over everything.
  static constexpr int kPasses[7][4] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4},
                                        {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
  static constexpr int kWhole[1][4] = {{0, 0, 1, 1}};
  const int (*passes)[4] = interlaced ? kPasses : kWhole;
  const int pass_count = interlaced ? 7 : 1;
  std::size_t at = 0;
  for (int p = 0; p < pass_count; ++p) {
    const int x0 = passes[p][0];
    const int y0 = passes[p][1];
    const int dx = passes[p][2];
    const int dy = passes[p][3];
    const std::size_t columns = width > x0 ? static_cast<std::size_t>((width - x0 + dx - 1) / dx) : 0;
    const std::size_t rows = height > y0 ? static_cast<std::size_t>((height - y0 + dy - 1) / dy) : 0;
    if (columns == 0 || rows == 0) continue;
    const std::size_t stride = columns * channels;
    if (at + rows * (stride + 1) > raw.size()) return std::nullopt;
    std::uint8_t* pass = raw.data() + at;
    if (!unfilter(pass, stride, rows, channels)) return std::nullopt;
    for (std::size_t y = 0; y < rows; ++y) {
      const std::uint8_t* line = pass + y * (stride + 1) + 1;
      for (std::size_t x = 0; x < columns; ++x) {
        put(static_cast<std::size_t>(x0) + x * static_cast<std::size_t>(dx), static_cast<std::size_t>(y0) + y * static_cast<std::size_t>(dy),
            line + x * channels);
      }
    }
    at += rows * (stride + 1);
  }
  return image;
}

std::optional<BezelHole> find_bezel_hole(const RgbaImage& image) {
  constexpr int kOpaque = 250;
  const int w = image.width;
  const int h = image.height;
  if (w < 16 || h < 16 || image.pixels.size() < static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4) return std::nullopt;
  const auto alpha = [&](int x, int y) {
    return image.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4 + 3];
  };
  const int cx = w / 2;
  const int cy = h / 2;
  if (alpha(cx, cy) >= kOpaque) return std::nullopt;
  int left = cx;
  while (left > 0 && alpha(left - 1, cy) < kOpaque) --left;
  int right = cx + 1;
  while (right < w && alpha(right, cy) < kOpaque) ++right;
  int top = cy;
  while (top > 0 && alpha(cx, top - 1) < kOpaque) --top;
  int bottom = cy + 1;
  while (bottom < h && alpha(cx, bottom) < kOpaque) ++bottom;
  if (right - left < 16 || bottom - top < 16) return std::nullopt;
  return BezelHole{static_cast<float>(left) / static_cast<float>(w), static_cast<float>(top) / static_cast<float>(h),
                   static_cast<float>(right) / static_cast<float>(w), static_cast<float>(bottom) / static_cast<float>(h)};
}

}  // namespace piu
