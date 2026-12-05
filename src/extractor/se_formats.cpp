// Formats of The PREX, the same as the Premiere's, Perfect Collection's and the SE's. See se_formats.h.

#include "extractor/se_formats.h"

#include <cstring>

namespace piu::extract {
namespace {

std::uint32_t le32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
         static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

std::uint32_t be32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 |
         static_cast<std::uint32_t>(p[2]) << 8 | static_cast<std::uint32_t>(p[3]);
}

std::uint32_t adler32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t a = 1, b = 0;
  for (std::size_t i = 0; i < size; ++i) {
    a = (a + data[i]) % 65521;
    b = (b + a) % 65521;
  }
  return b << 16 | a;
}

// --- inflate (RFC 1951), after zlib's puff.c -------------------------------------------

struct Bits {
  const std::uint8_t* data;
  std::size_t size;
  std::size_t pos = 0;
  std::uint32_t buffer = 0;
  int count = 0;
  bool error = false;

  int get(int need) {
    std::uint32_t value = buffer;
    while (count < need) {
      if (pos >= size) {
        error = true;
        return 0;
      }
      value |= static_cast<std::uint32_t>(data[pos++]) << count;
      count += 8;
    }
    buffer = need >= 32 ? 0 : value >> need;
    count -= need;
    return static_cast<int>(value & ((1u << need) - 1));
  }
};

struct Huffman {
  short count[16] = {};
  short symbol[320] = {};
};

bool build(Huffman& h, const short* length, int n) {
  std::memset(h.count, 0, sizeof(h.count));
  for (int s = 0; s < n; ++s) h.count[length[s]]++;
  if (h.count[0] == n) return true;
  int left = 1;
  for (int len = 1; len < 16; ++len) {
    left <<= 1;
    left -= h.count[len];
    if (left < 0) return false;  // over-subscribed
  }
  short offsets[16];
  offsets[1] = 0;
  for (int len = 1; len < 15; ++len) offsets[len + 1] = static_cast<short>(offsets[len] + h.count[len]);
  for (int s = 0; s < n; ++s) {
    if (length[s] != 0) h.symbol[offsets[length[s]]++] = static_cast<short>(s);
  }
  return true;
}

int decode(Bits& bits, const Huffman& h) {
  int code = 0, first = 0, index = 0;
  for (int len = 1; len < 16; ++len) {
    code |= bits.get(1);
    if (bits.error) return -1;
    const int count = h.count[len];
    if (code - count < first) return h.symbol[index + (code - first)];
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
  }
  return -1;
}

constexpr short kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr short kLengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr short kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr short kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool codes(Bits& bits, Bytes& out, const Huffman& lengths, const Huffman& distances) {
  for (;;) {
    int symbol = decode(bits, lengths);
    if (symbol < 0) return false;
    if (symbol < 256) {
      out.push_back(static_cast<std::uint8_t>(symbol));
    } else if (symbol == 256) {
      return true;
    } else {
      symbol -= 257;
      if (symbol >= 29) return false;
      const int length = kLengthBase[symbol] + bits.get(kLengthExtra[symbol]);
      const int d = decode(bits, distances);
      if (d < 0 || d >= 30) return false;
      const std::size_t distance = static_cast<std::size_t>(kDistBase[d] + bits.get(kDistExtra[d]));
      if (bits.error || distance > out.size()) return false;
      const std::size_t from = out.size() - distance;
      for (int i = 0; i < length; ++i) out.push_back(out[from + static_cast<std::size_t>(i)]);
    }
  }
}

bool fixed_block(Bits& bits, Bytes& out) {
  static Huffman lengths, distances;
  static bool ready = false;
  if (!ready) {
    short l[288];
    for (int s = 0; s < 144; ++s) l[s] = 8;
    for (int s = 144; s < 256; ++s) l[s] = 9;
    for (int s = 256; s < 280; ++s) l[s] = 7;
    for (int s = 280; s < 288; ++s) l[s] = 8;
    build(lengths, l, 288);
    for (int s = 0; s < 30; ++s) l[s] = 5;
    build(distances, l, 30);
    ready = true;
  }
  return codes(bits, out, lengths, distances);
}

bool dynamic_block(Bits& bits, Bytes& out) {
  static const short kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  const int nlen = bits.get(5) + 257, ndist = bits.get(5) + 1, ncode = bits.get(4) + 4;
  if (bits.error || nlen > 286 || ndist > 30) return false;
  short l[320] = {};
  for (int i = 0; i < ncode; ++i) l[kOrder[i]] = static_cast<short>(bits.get(3));
  Huffman lengths, distances;
  if (!build(lengths, l, 19)) return false;
  int index = 0;
  while (index < nlen + ndist) {
    int symbol = decode(bits, lengths);
    if (symbol < 0) return false;
    if (symbol < 16) {
      l[index++] = static_cast<short>(symbol);
      continue;
    }
    short value = 0;
    int repeat;
    if (symbol == 16) {
      if (index == 0) return false;
      value = l[index - 1];
      repeat = 3 + bits.get(2);
    } else if (symbol == 17) {
      repeat = 3 + bits.get(3);
    } else {
      repeat = 11 + bits.get(7);
    }
    if (index + repeat > nlen + ndist) return false;
    while (repeat-- > 0) l[index++] = value;
  }
  if (l[256] == 0) return false;
  if (!build(lengths, l, nlen) || !build(distances, l + nlen, ndist)) return false;
  return codes(bits, out, lengths, distances);
}

}  // namespace

std::optional<Bytes> inflate_zlib(const std::uint8_t* data, std::size_t size) {
  if (size < 6 || (data[0] & 0x0F) != 8 || ((data[0] << 8) | data[1]) % 31 != 0 || (data[1] & 0x20) != 0) return std::nullopt;
  Bits bits{data + 2, size - 2};
  Bytes out;
  int last = 0;
  do {
    last = bits.get(1);
    const int type = bits.get(2);
    if (bits.error) return std::nullopt;
    bool ok = false;
    if (type == 0) {
      bits.buffer = 0;
      bits.count = 0;
      if (bits.pos + 4 > bits.size) return std::nullopt;
      const unsigned length = bits.data[bits.pos] | bits.data[bits.pos + 1] << 8;
      const unsigned inverse = bits.data[bits.pos + 2] | bits.data[bits.pos + 3] << 8;
      bits.pos += 4;
      if (length != (~inverse & 0xFFFF) || bits.pos + length > bits.size) return std::nullopt;
      out.insert(out.end(), bits.data + bits.pos, bits.data + bits.pos + length);
      bits.pos += length;
      ok = true;
    } else if (type == 1) {
      ok = fixed_block(bits, out);
    } else if (type == 2) {
      ok = dynamic_block(bits, out);
    }
    if (!ok) return std::nullopt;
  } while (!last);
  return out;
}

std::optional<Image> decode_png(const std::uint8_t* data, std::size_t size) {
  static const std::uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (size < 8 || std::memcmp(data, kSignature, 8) != 0) return std::nullopt;
  int width = 0, height = 0, depth = 0, color = -1, interlace = 0;
  Bytes idat, palette, alpha;
  for (std::size_t at = 8; at + 12 <= size;) {
    const std::uint32_t length = be32(data + at);
    const std::uint8_t* type = data + at + 4;
    const std::uint8_t* body = data + at + 8;
    if (length > size - at - 12) return std::nullopt;
    if (std::memcmp(type, "IHDR", 4) == 0 && length >= 13) {
      width = static_cast<int>(be32(body));
      height = static_cast<int>(be32(body + 4));
      depth = body[8];
      color = body[9];
      interlace = body[12];
    } else if (std::memcmp(type, "PLTE", 4) == 0) {
      palette.assign(body, body + length);
    } else if (std::memcmp(type, "tRNS", 4) == 0) {
      alpha.assign(body, body + length);
    } else if (std::memcmp(type, "IDAT", 4) == 0) {
      idat.insert(idat.end(), body, body + length);
    } else if (std::memcmp(type, "IEND", 4) == 0) {
      break;
    }
    at += 12 + length;
  }
  int in_channels = 0;
  switch (color) {
    case 0: in_channels = 1; break;
    case 2: in_channels = 3; break;
    case 3: in_channels = 1; break;
    case 4: in_channels = 2; break;
    case 6: in_channels = 4; break;
    default: return std::nullopt;
  }
  if (depth != 8 || interlace != 0 || width <= 0 || height <= 0 || width > 8192 || height > 8192) return std::nullopt;
  if (color == 3 && palette.size() < 3) return std::nullopt;
  const auto raw = inflate_zlib(idat.data(), idat.size());
  const std::size_t stride = static_cast<std::size_t>(width) * static_cast<std::size_t>(in_channels);
  if (!raw || raw->size() < (stride + 1) * static_cast<std::size_t>(height)) return std::nullopt;

  Bytes rows(stride * static_cast<std::size_t>(height));
  const int bpp = in_channels;
  for (int y = 0; y < height; ++y) {
    const std::uint8_t* src = raw->data() + static_cast<std::size_t>(y) * (stride + 1);
    const int filter = src[0];
    ++src;
    std::uint8_t* row = rows.data() + static_cast<std::size_t>(y) * stride;
    const std::uint8_t* up = y > 0 ? row - stride : nullptr;
    for (std::size_t x = 0; x < stride; ++x) {
      const int a = x >= static_cast<std::size_t>(bpp) ? row[x - static_cast<std::size_t>(bpp)] : 0;
      const int b = up ? up[x] : 0;
      const int c = (up && x >= static_cast<std::size_t>(bpp)) ? up[x - static_cast<std::size_t>(bpp)] : 0;
      int predictor = 0;
      switch (filter) {
        case 0: predictor = 0; break;
        case 1: predictor = a; break;
        case 2: predictor = b; break;
        case 3: predictor = (a + b) / 2; break;
        case 4: {
          const int p = a + b - c, pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
          predictor = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
          break;
        }
        default: return std::nullopt;
      }
      row[x] = static_cast<std::uint8_t>(src[x] + predictor);
    }
  }

  Image image;
  image.width = width;
  image.height = height;
  const bool has_alpha = color == 4 || color == 6 || (color == 3 && !alpha.empty());
  image.channels = has_alpha ? 4 : 3;
  image.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * static_cast<std::size_t>(image.channels));
  std::uint8_t* out = image.pixels.data();
  for (std::size_t i = 0, n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height); i < n; ++i) {
    const std::uint8_t* p = rows.data() + i * static_cast<std::size_t>(in_channels);
    std::uint8_t r, g, b, a = 255;
    switch (color) {
      case 0: r = g = b = p[0]; break;
      case 2: r = p[0]; g = p[1]; b = p[2]; break;
      case 3: {
        const std::size_t k = p[0];
        // The 3D BGAs taken from EXTRA have palettes of 255 colors whose images use index
        // 255: libpng reads past the palette into a zeroed table of 256, so it is black.
        const bool known = k * 3 + 2 < palette.size();
        r = known ? palette[k * 3] : 0; g = known ? palette[k * 3 + 1] : 0; b = known ? palette[k * 3 + 2] : 0;
        if (k < alpha.size()) a = alpha[k];
        break;
      }
      case 4: r = g = b = p[0]; a = p[1]; break;
      default: r = p[0]; g = p[1]; b = p[2]; a = p[3]; break;
    }
    *out++ = r; *out++ = g; *out++ = b;
    if (has_alpha) *out++ = a;
  }
  return image;
}

std::optional<SeKey> se_key(const Bytes& exe) {
  constexpr std::uint32_t kKeyAddress = 0x12C29C;  // The PREX.
  if (exe.size() < 0x40 || exe[0] != 'M' || exe[1] != 'Z') return std::nullopt;
  const std::size_t le = le32(&exe[0x3C]);
  if (le + 0x88 > exe.size() || exe[le] != 'L' || exe[le + 1] != 'E') return std::nullopt;
  const auto h = [&](std::size_t offset) { return le32(&exe[le + offset]); };
  const std::uint32_t page_size = h(0x28), objects = h(0x44), object_table = h(0x40), page_table = h(0x48), data_pages = h(0x80);
  if (page_size == 0) return std::nullopt;
  SeKey key{};
  for (std::size_t i = 0; i < key.size(); ++i) {
    const std::uint32_t address = kKeyAddress + static_cast<std::uint32_t>(i);
    bool found = false;
    for (std::uint32_t o = 0; o < objects && !found; ++o) {
      const std::size_t entry = le + object_table + o * 24;
      if (entry + 24 > exe.size()) return std::nullopt;
      const std::uint32_t vsize = le32(&exe[entry]), base = le32(&exe[entry + 4]), first_page = le32(&exe[entry + 12]), pages = le32(&exe[entry + 16]);
      if (address < base || address >= base + vsize) continue;
      const std::uint32_t k = (address - base) / page_size;
      if (k >= pages) return std::nullopt;
      const std::size_t map = le + page_table + (first_page - 1 + k) * 4;
      if (map + 4 > exe.size()) return std::nullopt;
      const std::uint32_t number = static_cast<std::uint32_t>(exe[map]) << 16 | static_cast<std::uint32_t>(exe[map + 1]) << 8 | exe[map + 2];
      if (number == 0) return std::nullopt;
      const std::size_t at = data_pages + static_cast<std::size_t>(number - 1) * page_size + (address - base) % page_size;
      if (at >= exe.size()) return std::nullopt;
      key[i] = exe[at];
      found = true;
    }
    if (!found) return std::nullopt;
  }
  return key;
}

std::optional<Bytes> se_decrypt(const Bytes& file, const SeKey& key) {
  if (file.size() < 4) return std::nullopt;
  const std::uint32_t check = le32(file.data());
  Bytes out(file.size() - 4);
  for (std::size_t i = 0; i < out.size(); ++i) {
    std::uint8_t v = file[4 + i], r = 0;
    for (int bit = 0; bit < 8; ++bit) r = static_cast<std::uint8_t>(r | (((v >> bit) & 1) << (7 - bit)));
    out[i] = static_cast<std::uint8_t>(r ^ key[(check + static_cast<std::uint32_t>(i)) & 0x3FF]);
  }
  if (adler32(out.data(), out.size()) != check) return std::nullopt;
  return out;
}

}  // namespace piu::extract
