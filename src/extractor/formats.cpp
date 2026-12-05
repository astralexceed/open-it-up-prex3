// Texture, sprite, chart, BGA, intro and sound decoders, plus PNG and WAV output.

#include "extractor/formats.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace piu::extract {
namespace {

std::uint32_t u32_at(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
         static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint16_t u16_at(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }
float f32_at(const std::uint8_t* p) {
  float value;
  const std::uint32_t bits = u32_at(p);
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

std::string fixed_name(const std::uint8_t* p, std::size_t size) {
  std::size_t length = 0;
  while (length < size && p[length] != 0) ++length;
  return std::string(reinterpret_cast<const char*>(p), length);
}

// Prints like Python's round(value, decimals), without trailing zeros.
void append_number(std::string& out, double value, int decimals) {
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
  std::string text = buffer;
  if (text.find('.') != std::string::npos) {
    while (text.back() == '0') text.pop_back();
    if (text.back() == '.') text.pop_back();
  }
  if (text == "-0") text = "0";
  out += text;
}

void append_string(std::string& out, std::string_view text) {
  out += '"';
  for (char c : text) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) >= 0x20) out += c;
  }
  out += '"';
}

// ---- PTX ------------------------------------------------------------------

constexpr std::array<int, 64> kZigzag = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
    41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
    30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

constexpr std::array<std::array<int, 64>, 2> kQuant = {{
    {16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,
     14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
     18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
     49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99},
    {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99,
     99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
     99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99},
}};

constexpr std::array<int, 64> kAan = {
    16384, 22725, 21407, 19266, 16384, 12873, 8867,  4520,  22725, 31521, 29692, 26722, 22725,
    17855, 12299, 6270,  21407, 29692, 27969, 25172, 21407, 16819, 11585, 5906,  19266, 26722,
    25172, 22654, 19266, 15137, 10426, 5315,  16384, 22725, 21407, 19266, 16384, 12873, 8867,
    4520,  12873, 17855, 16819, 15137, 12873, 10114, 6967,  3552,  8867,  12299, 11585, 10426,
    8867,  6967,  4799,  2446,  4520,  6270,  5906,  5315,  4520,  3552,  2446,  1247};

// ITU T.81 Annex K.
constexpr std::array<std::array<int, 16>, 2> kDcCounts = {
    {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}}};
constexpr std::array<std::array<int, 16>, 2> kAcCounts = {
    {{0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D}, {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77}}};
const char* const kAcSymbols[2] = {
    "01020300041105122131410613516107227114328191a1082342b1c11552d1f0"
    "2433627282090a161718191a25262728292a3435363738393a43444546474849"
    "4a535455565758595a636465666768696a737475767778797a83848586878889"
    "8a92939495969798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3c4c5"
    "c6c7c8c9cad2d3d4d5d6d7d8d9dae1e2e3e4e5e6e7e8e9eaf1f2f3f4f5f6f7f8"
    "f9fa",
    "0001020311040521310612415107617113223281081442"
    "91a1b1c109233352f0"
    "156272d10a162434e125f11718191a262728292a35363738393a434445464748"
    "494a535455565758595a636465666768696a737475767778797a828384858687"
    "88898a92939495969798999aa2a3a4a5a6a7a8a9aab2b3b4b5b6b7b8b9bac2c3"
    "c4c5c6c7c8c9cad2d3d4d5d6d7d8d9dae2e3e4e5e6e7e8e9eaf2f3f4f5f6f7f8"
    "f9fa"};

using Lookup = std::vector<std::uint16_t>;

Lookup build_lookup(const std::array<int, 16>& counts, const std::vector<int>& symbols) {
  Lookup table(0x10000, 0);
  int code = 0;
  std::size_t index = 0;
  for (int length = 1; length <= 16; ++length) {
    for (int i = 0; i < counts[static_cast<std::size_t>(length - 1)]; ++i) {
      const int shift = 16 - length;
      const int first = code << shift;
      const auto entry = static_cast<std::uint16_t>(length << 8 | symbols[index]);
      std::fill_n(table.begin() + first, 1 << shift, entry);
      ++index;
      ++code;
    }
    code <<= 1;
  }
  return table;
}

std::vector<int> hex_symbols(const char* text) {
  std::vector<int> out;
  const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
  for (const char* p = text; p[0] != 0 && p[1] != 0; p += 2) out.push_back(digit(p[0]) * 16 + digit(p[1]));
  return out;
}

struct Tables {
  std::array<Lookup, 2> dc;
  std::array<Lookup, 2> ac;
  std::array<int, 1024> range{};
  std::array<int, 256> cr_r{}, cb_b{}, cr_g{}, cb_g{};
  Tables() {
    std::vector<int> dc_symbols(12);
    for (int i = 0; i < 12; ++i) dc_symbols[static_cast<std::size_t>(i)] = i;
    for (std::size_t t = 0; t < 2; ++t) {
      dc[t] = build_lookup(kDcCounts[t], dc_symbols);
      ac[t] = build_lookup(kAcCounts[t], hex_symbols(kAcSymbols[t]));
    }
    for (int v = 0; v < 1024; ++v) {
      range[static_cast<std::size_t>(v)] = std::clamp((v >= 512 ? v - 1024 : v) + 128, 0, 255);
    }
    constexpr int kHalf = 1 << 15;
    for (int i = 0; i < 256; ++i) {
      const auto u = static_cast<std::size_t>(i);
      cr_r[u] = (91881 * (i - 128) + kHalf) >> 16;
      cb_b[u] = (116130 * (i - 128) + kHalf) >> 16;
      cr_g[u] = -46802 * (i - 128);
      cb_g[u] = -22554 * (i - 128) + kHalf;
    }
  }
};

const Tables& tables() {
  static const Tables instance;
  return instance;
}

void butterfly(const int* a, int* out) {
  // One pass of the AAN fast integer IDCT.
  const int even0 = a[0] + a[4];
  const int even1 = a[0] - a[4];
  const int even3 = a[2] + a[6];
  const int even2 = ((a[2] - a[6]) * 362 >> 8) - even3;
  const int t0 = even0 + even3;
  const int t3 = even0 - even3;
  const int t1 = even1 + even2;
  const int t2 = even1 - even2;
  const int z13 = a[5] + a[3];
  const int z10 = a[5] - a[3];
  const int z11 = a[1] + a[7];
  const int z12 = a[1] - a[7];
  const int t7 = z13 + z11;
  const int odd = (z11 - z13) * 362 >> 8;
  const int z5 = (z12 + z10) * 473 >> 8;
  const int t6 = ((z10 * -669 >> 8) + z5) - t7;
  const int t5 = odd - t6;
  const int t4 = ((z12 * 277 >> 8) - z5) + t5;
  out[0] = t0 + t7;
  out[1] = t1 + t6;
  out[2] = t2 + t5;
  out[3] = t3 - t4;
  out[4] = t3 + t4;
  out[5] = t2 - t5;
  out[6] = t1 - t6;
  out[7] = t0 - t7;
}

void idct_block(const std::array<int, 64>& c, const std::array<int, 64>& q, std::uint8_t* out, const Tables& t) {
  std::array<int, 64> work{};
  for (std::size_t x = 0; x < 8; ++x) {
    if ((c[x + 8] | c[x + 16] | c[x + 24] | c[x + 32] | c[x + 40] | c[x + 48] | c[x + 56]) == 0) {
      const int dc = c[x] * q[x];
      for (std::size_t r = 0; r < 64; r += 8) work[x + r] = dc;
      continue;
    }
    int column[8];
    for (std::size_t r = 0; r < 8; ++r) column[r] = c[x + r * 8] * q[x + r * 8];
    int result[8];
    butterfly(column, result);
    for (std::size_t r = 0; r < 8; ++r) work[x + r * 8] = result[r];
  }
  for (std::size_t r = 0; r < 64; r += 8) {
    int row[8];
    butterfly(&work[r], row);
    for (std::size_t x = 0; x < 8; ++x) {
      out[r + x] = static_cast<std::uint8_t>(t.range[static_cast<std::size_t>((row[x] >> 5) & 0x3FF)]);
    }
  }
}

constexpr std::size_t kPadding = 512;

// Returns the bits consumed, or 0 if the stream is damaged.
std::size_t decode_plane(const std::uint8_t* data, std::size_t size, std::size_t start, std::uint8_t* plane,
                         std::size_t pixels, std::size_t table, const std::array<int, 64>& q, const Tables& t) {
  const Lookup& dc = t.dc[table];
  const Lookup& ac = t.ac[table];
  std::size_t position = start * 8;
  int predictor = 0;
  const auto peek16 = [&]() -> int {
    const std::size_t byte = position >> 3;
    const unsigned word = static_cast<unsigned>(data[byte]) << 16 | static_cast<unsigned>(data[byte + 1]) << 8 | data[byte + 2];
    return static_cast<int>((word >> (8 - (position & 7))) & 0xFFFF);
  };
  for (std::size_t offset = 0; offset < pixels; offset += 64) {
    std::array<int, 64> coefficients{};
    int entry = dc[static_cast<std::size_t>(peek16())];
    if (entry == 0) return 0;
    position += static_cast<std::size_t>(entry >> 8);
    int bits = entry & 0xFF;
    if (bits != 0) {
      int value = peek16() >> (16 - bits);
      position += static_cast<std::size_t>(bits);
      if ((value & (1 << (bits - 1))) == 0) value -= (1 << bits) - 1;
      predictor += value;
    }
    coefficients[0] = predictor;

    for (int k = 1; k < 64;) {
      entry = ac[static_cast<std::size_t>(peek16())];
      if (entry == 0) return 0;
      position += static_cast<std::size_t>(entry >> 8);
      const int run = (entry & 0xFF) >> 4;
      bits = entry & 0x0F;
      int value = 0;
      if (bits != 0) {
        value = peek16() >> (16 - bits);
        position += static_cast<std::size_t>(bits);
        if ((value & (1 << (bits - 1))) == 0) value -= (1 << bits) - 1;
      } else if (run == 0) {
        break;
      }
      k += run;
      if (k >= 64) return 0;
      coefficients[static_cast<std::size_t>(kZigzag[static_cast<std::size_t>(k)])] = value;
      ++k;
    }
    idct_block(coefficients, q, plane + offset, t);
    if ((position >> 3) > size - kPadding) return 0;
  }
  return position - start * 8;
}

// ---- PNG ------------------------------------------------------------------

std::uint32_t crc_update(std::uint32_t crc, const std::uint8_t* p, std::size_t n) {
  static const std::array<std::uint32_t, 256> table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  for (std::size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
  return crc;
}

void put_be32(Bytes& out, std::uint32_t v) {
  out.push_back(static_cast<std::uint8_t>(v >> 24));
  out.push_back(static_cast<std::uint8_t>(v >> 16));
  out.push_back(static_cast<std::uint8_t>(v >> 8));
  out.push_back(static_cast<std::uint8_t>(v));
}

void put_chunk(Bytes& out, const char* tag, const Bytes& body) {
  put_be32(out, static_cast<std::uint32_t>(body.size()));
  const std::size_t start = out.size();
  out.insert(out.end(), tag, tag + 4);
  out.insert(out.end(), body.begin(), body.end());
  const std::uint32_t crc = crc_update(0xFFFFFFFFu, out.data() + start, out.size() - start) ^ 0xFFFFFFFFu;
  put_be32(out, crc);
}

void res_xor(std::uint8_t* p, std::size_t n) {
  std::uint8_t key = 0xD2;
  for (std::size_t i = 0; i < n; ++i) {
    p[i] ^= key;
    key = static_cast<std::uint8_t>(key + 0x95);
  }
}

}  // namespace

std::optional<std::vector<ResEntry>> parse_res(Bytes& data) {
  // Version 2 (res_load). The 3rd has a 20-byte header; the SE a 24-byte one whose
  // last u32 is the Adler-32 of the payload. Then 28-byte entries; the directory and
  // every file are XORed with a key that starts at 0xD2 and adds 0x95 per byte,
  // restarting for the directory and for each file. Decrypted here, in place.
  constexpr std::size_t kEntry = 28;
  if (data.size() < 24 || std::memcmp(data.data(), "RES\0", 4) != 0 || u32_at(&data[4]) != 2) return std::nullopt;
  const std::uint32_t count = u32_at(&data[8]);
  const std::uint32_t payload_size = u32_at(&data[12]);
  std::size_t header_size = 0;
  for (const std::size_t header : {std::size_t{20}, std::size_t{24}}) {
    if (header + std::size_t{count} * kEntry + payload_size == data.size()) header_size = header;
  }
  if (header_size == 0) return std::nullopt;
  const std::size_t payload = header_size + std::size_t{count} * kEntry;
  res_xor(&data[header_size], payload - header_size);
  std::vector<ResEntry> entries;
  entries.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint8_t* p = &data[header_size + std::size_t{i} * kEntry];
    const std::uint32_t size = u32_at(p + 16);
    const std::uint32_t offset = u32_at(p + 20);
    if (std::size_t{offset} + size > payload_size) return std::nullopt;
    entries.push_back({fixed_name(p, 16), payload + offset, size});
  }
  for (const ResEntry& entry : entries) res_xor(&data[entry.offset], entry.size);
  return entries;
}

std::optional<Image> decode_ptx(const std::uint8_t* source, std::size_t source_size) {
  if (source_size < 16 || std::memcmp(source, "PTX\0", 4) != 0) return std::nullopt;
  const int blocks_w = u16_at(source + 6);
  const int blocks_h = u16_at(source + 8);
  const int format = u16_at(source + 10);
  const int quality = u16_at(source + 12);
  if (u16_at(source + 4) != 0x100 || blocks_w == 0 || blocks_h == 0 || quality <= 0) return std::nullopt;
  if (format != 0x81 && format != 0x82) return std::nullopt;
  const int channels = format == 0x81 ? 3 : 4;
  const int width = blocks_w * 8;
  const int height = blocks_h * 8;
  const auto pixels = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

  Bytes data(source, source + source_size);
  data.resize(source_size + kPadding, 0);
  const Tables& t = tables();
  std::array<std::array<int, 64>, 2> quant{};
  for (std::size_t table = 0; table < 2; ++table) {
    for (std::size_t i = 0; i < 64; ++i) {
      quant[table][i] = (kAan[i] * kQuant[table][i] * 100 / quality + 0x800) >> 12;
    }
  }
  constexpr std::array<std::size_t, 4> kTableForPlane = {0, 1, 1, 0};
  std::array<Bytes, 4> planes;
  std::size_t used = 0;
  for (std::size_t i = 0; i < static_cast<std::size_t>(channels); ++i) {
    planes[i].resize(pixels);
    const std::size_t table = kTableForPlane[i];
    const std::size_t bits = decode_plane(data.data(), data.size(), 16 + used, planes[i].data(), pixels, table, quant[table], t);
    if (bits == 0) return std::nullopt;
    used += (bits + 7) / 8;
  }

  Image image{width, height, channels, Bytes(pixels * static_cast<std::size_t>(channels))};
  const auto clamp8 = [](int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); };
  std::size_t cursor = 0;
  for (int block_y = 0; block_y < height; block_y += 8) {
    for (int block_x = 0; block_x < width; block_x += 8) {
      for (int row = 0; row < 8; ++row) {
        std::size_t target = (static_cast<std::size_t>(block_y + row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(block_x)) * static_cast<std::size_t>(channels);
        for (int x = 0; x < 8; ++x) {
          const int y = planes[0][cursor];
          const auto cb = planes[1][cursor];
          const auto cr = planes[2][cursor];
          image.pixels[target] = clamp8(y + t.cr_r[cr]);
          image.pixels[target + 1] = clamp8(y + ((t.cb_g[cb] + t.cr_g[cr]) >> 16));
          image.pixels[target + 2] = clamp8(y + t.cb_b[cb]);
          if (channels == 4) image.pixels[target + 3] = planes[3][cursor];
          target += static_cast<std::size_t>(channels);
          ++cursor;
        }
      }
    }
  }
  return image;
}

Bytes encode_png(int width, int height, int channels, const Bytes& pixels) {
  // Stored deflate blocks: no compression, so the browser opens them quickly.
  const auto stride = static_cast<std::size_t>(width) * static_cast<std::size_t>(channels);
  Bytes raw;
  raw.reserve((stride + 1) * static_cast<std::size_t>(height));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    const auto start = static_cast<std::size_t>(y) * stride;
    raw.insert(raw.end(), pixels.begin() + static_cast<std::ptrdiff_t>(start), pixels.begin() + static_cast<std::ptrdiff_t>(start + stride));
  }

  Bytes idat = {0x78, 0x01};
  std::uint32_t a = 1;
  std::uint32_t b = 0;
  for (std::size_t offset = 0; offset < raw.size();) {
    const std::size_t count = std::min<std::size_t>(0xFFFF, raw.size() - offset);
    idat.push_back(offset + count == raw.size() ? 1 : 0);
    idat.push_back(static_cast<std::uint8_t>(count));
    idat.push_back(static_cast<std::uint8_t>(count >> 8));
    idat.push_back(static_cast<std::uint8_t>(~count));
    idat.push_back(static_cast<std::uint8_t>(~count >> 8));
    idat.insert(idat.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset), raw.begin() + static_cast<std::ptrdiff_t>(offset + count));
    offset += count;
  }
  for (std::uint8_t byte : raw) {
    a = (a + byte) % 65521;
    b = (b + a) % 65521;
  }
  put_be32(idat, b << 16 | a);

  Bytes out = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  Bytes header;
  put_be32(header, static_cast<std::uint32_t>(width));
  put_be32(header, static_cast<std::uint32_t>(height));
  header.insert(header.end(), {8, static_cast<std::uint8_t>(channels == 4 ? 6 : 2), 0, 0, 0});
  put_chunk(out, "IHDR", header);
  put_chunk(out, "IDAT", idat);
  put_chunk(out, "IEND", {});
  return out;
}

std::optional<Image> decode_stored_png(const std::uint8_t* data, std::size_t size) {
  static constexpr std::uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (size < 8 || std::memcmp(data, kSignature, 8) != 0) return std::nullopt;
  const auto be32 = [](const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 |
           static_cast<std::uint32_t>(p[2]) << 8 | static_cast<std::uint32_t>(p[3]);
  };

  Image image{0, 0, 0, {}};
  Bytes stream;
  for (std::size_t offset = 8; offset + 12 <= size;) {
    const std::uint32_t length = be32(&data[offset]);
    if (length > size - offset - 12) return std::nullopt;
    const std::uint8_t* body = &data[offset + 8];
    if (std::memcmp(&data[offset + 4], "IHDR", 4) == 0 && length == 13) {
      if (body[8] != 8 || (body[9] != 2 && body[9] != 6)) return std::nullopt;
      image.width = static_cast<int>(be32(body));
      image.height = static_cast<int>(be32(body + 4));
      image.channels = body[9] == 6 ? 4 : 3;
    } else if (std::memcmp(&data[offset + 4], "IDAT", 4) == 0) {
      stream.insert(stream.end(), body, body + length);
    }
    offset += std::size_t{length} + 12;
  }
  if (image.width <= 0 || image.height <= 0 || stream.size() < 2) return std::nullopt;

  const auto stride = static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.channels);
  const std::size_t rows = static_cast<std::size_t>(image.height) * (stride + 1);
  Bytes raw;
  raw.reserve(rows);
  for (std::size_t at = 2; raw.size() < rows;) {
    if (at + 5 > stream.size() || (stream[at] & 0x06) != 0) return std::nullopt;
    const std::size_t count = stream[at + 1] | std::size_t{stream[at + 2]} << 8;
    if (at + 5 + count > stream.size()) return std::nullopt;
    raw.insert(raw.end(), stream.begin() + static_cast<std::ptrdiff_t>(at + 5),
               stream.begin() + static_cast<std::ptrdiff_t>(at + 5 + count));
    at += 5 + count;
  }

  image.pixels.resize(stride * static_cast<std::size_t>(image.height));
  for (std::size_t y = 0; y < static_cast<std::size_t>(image.height); ++y) {
    const std::size_t row = y * (stride + 1);
    if (raw[row] != 0) return std::nullopt;
    std::memcpy(&image.pixels[y * stride], &raw[row + 1], stride);
  }
  return image;
}

std::optional<Image> intro_sheet(const Bytes& data) {
  // 3rd: BGA/INTRO.DAT, the INTRO.ANI layout of the 2nd with 359 frames of 160x120,
  // in rows of 16. The game hands the decoder only where a frame starts, so a frame
  // whose offset equals the next one's (frame 0) shows that same picture.
  constexpr std::uint32_t kColumns = 16;
  if (data.size() < 12 || std::memcmp(data.data(), "PTX\0", 4) != 0) return std::nullopt;
  const std::uint32_t frames = u32_at(&data[4]);
  const std::uint32_t size = u32_at(&data[8]);
  if (frames == 0 || frames > 4096) return std::nullopt;
  const std::size_t base = 12 + std::size_t{frames} * 4;
  if (base > data.size() || base + size != data.size()) return std::nullopt;

  Image sheet;
  std::size_t stride = 0;
  int frame_w = 0, frame_h = 0;
  for (std::uint32_t i = 0; i < frames; ++i) {
    const std::uint32_t start = u32_at(&data[12 + std::size_t{i} * 4]);
    std::uint32_t end = size;
    for (std::uint32_t j = i + 1; j < frames; ++j) {
      const std::uint32_t next = u32_at(&data[12 + std::size_t{j} * 4]);
      if (next > start) {
        end = next;
        break;
      }
    }
    if (start >= end || end > size) return std::nullopt;
    std::optional<Image> frame = decode_ptx(&data[base + start], end - start);
    if (!frame || frame->channels != 3) return std::nullopt;
    if (i == 0) {
      frame_w = frame->width;
      frame_h = frame->height;
      const std::uint32_t rows = (frames + kColumns - 1) / kColumns;
      sheet = Image{frame_w * static_cast<int>(kColumns), frame_h * static_cast<int>(rows), 3, {}};
      stride = static_cast<std::size_t>(sheet.width) * 3;
      sheet.pixels.assign(stride * static_cast<std::size_t>(sheet.height), 0);
    } else if (frame->width != frame_w || frame->height != frame_h) {
      return std::nullopt;
    }
    const auto cell_x = static_cast<std::size_t>(i % kColumns) * static_cast<std::size_t>(frame_w);
    const auto cell_y = static_cast<std::size_t>(i / kColumns) * static_cast<std::size_t>(frame_h);
    // Packs the first byte into the low bits of an RGB565 pixel, as the 2nd
    // did: red and blue trade places on screen and keep 5, 6 and 5 bits.
    for (std::size_t y = 0; y < static_cast<std::size_t>(frame_h); ++y) {
      std::uint8_t* out = &sheet.pixels[(cell_y + y) * stride + cell_x * 3];
      const std::uint8_t* in = &frame->pixels[y * static_cast<std::size_t>(frame_w) * 3];
      for (int x = 0; x < frame_w; ++x, in += 3, out += 3) {
        out[0] = static_cast<std::uint8_t>((in[2] >> 3) << 3 | in[2] >> 5);
        out[1] = static_cast<std::uint8_t>((in[1] >> 2) << 2 | in[1] >> 6);
        out[2] = static_cast<std::uint8_t>((in[0] >> 3) << 3 | in[0] >> 5);
      }
    }
  }
  return sheet;
}

std::vector<Bytes> decode_sounds(const Bytes& table, const Bytes& rom) {
  // The YMZ280B's 4-bit ADPCM: signal and step, with one nibble per sample.
  constexpr std::size_t kRecord = 16;
  constexpr int kDiff[16] = {1, 3, 5, 7, 9, 11, 13, 15, -1, -3, -5, -7, -9, -11, -13, -15};
  constexpr int kScale[8] = {0xE6, 0xE6, 0xE6, 0xE6, 0x133, 0x199, 0x200, 0x266};
  constexpr int kMinStep = 0x7F;
  constexpr int kMaxStep = 0x6000;
  constexpr int kChipRate = 44100;
  // A wrong file clips constantly; the real samples almost never do.
  constexpr std::size_t kMaxClipDivisor = 100;

  if (table.empty() || table.size() % kRecord != 0) return {};
  std::vector<Bytes> sounds;
  std::size_t nibbles_total = 0;
  std::size_t clipped_total = 0;
  for (std::size_t record = 0; record < table.size(); record += kRecord) {
    const std::uint8_t* r = &table[record];
    const auto address = [r](std::size_t index) {
      return static_cast<std::size_t>(r[4 + index]) << 16 | static_cast<std::size_t>(r[8 + index]) << 8 | r[12 + index];
    };
    const std::size_t start = address(0);
    const std::size_t end = address(3);
    if (end < start || end >= rom.size()) return {};
    const std::size_t nibbles = (end - start + 1) * 2;
    const auto pcm_bytes = static_cast<std::uint32_t>(nibbles * 2);
    const int rate = kChipRate * (r[0] + 1) / 256;

    Bytes wav(44 + std::size_t{pcm_bytes});
    const auto put32 = [&wav](std::size_t at, std::uint32_t v) {
      for (std::size_t i = 0; i < 4; ++i) wav[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    std::memcpy(&wav[0], "RIFF", 4);
    put32(4, 36 + pcm_bytes);
    std::memcpy(&wav[8], "WAVEfmt ", 8);
    put32(16, 16);
    put32(20, 0x00010001);  // PCM, mono.
    put32(24, static_cast<std::uint32_t>(rate));
    put32(28, static_cast<std::uint32_t>(rate) * 2);
    put32(32, 0x00100002);  // 2 bytes per sample, 16 bits.
    std::memcpy(&wav[36], "data", 4);
    put32(40, pcm_bytes);

    int signal = 0;
    int step = kMinStep;
    for (std::size_t i = 0; i < nibbles; ++i) {
      const std::size_t position = start * 2 + i;
      const int value = (rom[position / 2] >> ((position & 1) != 0 ? 0 : 4)) & 0x0F;
      signal += step * kDiff[value] / 8;
      if (signal > 32767 || signal < -32768) ++clipped_total;
      signal = std::clamp(signal, -32768, 32767);
      step = std::clamp(step * kScale[value & 7] >> 8, kMinStep, kMaxStep);
      wav[44 + i * 2] = static_cast<std::uint8_t>(signal);
      wav[45 + i * 2] = static_cast<std::uint8_t>(signal >> 8);
    }
    nibbles_total += nibbles;
    sounds.push_back(std::move(wav));
  }
  if (clipped_total > nibbles_total / kMaxClipDivisor) return {};
  return sounds;
}

std::string bga_to_json(const Bytes& data, std::string_view source) {
  // 50 layers, as in the 2nd (the 3rd's loader reads the same layout: the
  // 38 BGAs on the disc match it exactly). Older files may stop after 40.
  // time_s uses the 2nd's rule (ticks of 1/60 s); not yet checked on the 3rd.
  //
  // The PREX adds a second format, "BGA2": the same header (its three numbers are not used)
  // and 50 layers, but 64-byte events: f32 x, y, pivot x, pivot y, scale x, scale y,
  // rotation, red, green, blue, alpha, then i16 time (1/60 s), u16 visible, u16 blend
  // (0 normal, 1 additive) and 14 unused bytes. They are written as "format":2, with
  // "scale_y" and "blend"; an old file is "format":1 (one scale, normal blend).
  constexpr std::size_t kHeader = 16, kName = 64;
  constexpr int kLayers = 50;
  if (data.size() < kHeader) return {};
  const bool v2 = std::memcmp(data.data(), "BGA2", 4) == 0;
  if (!v2 && std::memcmp(data.data(), "BGA\0", 4) != 0) return {};
  const std::size_t kKey = v2 ? 64 : 44;
  const int bpm = static_cast<int>(u32_at(&data[4]));
  const int track = static_cast<int>(u32_at(&data[8]));
  const auto strt = static_cast<std::int32_t>(u32_at(&data[12]));

  std::string out = "{\"source\":";
  append_string(out, source);
  out += std::string(",\"format\":") + (v2 ? "2" : "1") + ",\"bpm\":" + std::to_string(bpm) + ",\"track\":" + std::to_string(track) + ",\"strt\":" + std::to_string(strt) + ",\"layers\":[";
  std::size_t offset = kHeader;
  bool first_layer = true;
  for (int index = 0; index < kLayers; ++index) {
    if (offset == data.size() && index >= 40) break;
    if (offset + kName + 4 > data.size()) return {};
    const std::string name = fixed_name(&data[offset], kName);
    const std::uint32_t count = u32_at(&data[offset + kName]);
    offset += kName + 4;
    if (offset + std::size_t{count} * kKey > data.size()) return {};
    if (!name.empty() || count != 0) {
      if (!first_layer) out += ',';
      first_layer = false;
      out += "{\"index\":" + std::to_string(index) + ",\"name\":";
      append_string(out, name);
      out += ",\"keys\":[";
      for (std::uint32_t k = 0; k < count; ++k) {
        const std::uint8_t* p = &data[offset + std::size_t{k} * kKey];
        if (k != 0) out += ',';
        if (v2) {
          const int tick = static_cast<std::int16_t>(u16_at(p + 0x2c));
          out += "{\"tick\":" + std::to_string(tick) + ",\"time_s\":";
          append_number(out, tick / 60.0, 6);
          out += ",\"visible\":" + std::to_string(u16_at(p + 0x2e)) + ",\"blend\":" + std::to_string(u16_at(p + 0x30));
          static constexpr std::array<const char*, 11> kFields2 = {"x", "y", "pivot_x", "pivot_y", "scale", "scale_y", "rotation", "red", "green", "blue", "alpha"};
          for (std::size_t f = 0; f < kFields2.size(); ++f) {
            out += ",\"";
            out += kFields2[f];
            out += "\":";
            append_number(out, f32_at(p + f * 4), 5);
          }
          out += '}';
          continue;
        }
        const int tick = u16_at(p);
        out += "{\"tick\":" + std::to_string(tick) + ",\"time_s\":";
        append_number(out, strt / 100.0 + tick / 60.0, 6);
        out += ",\"visible\":" + std::to_string(u16_at(p + 2));
        static constexpr std::array<const char*, 10> kFields = {"x", "y", "pivot_x", "pivot_y", "scale", "rotation", "red", "green", "blue", "alpha"};
        for (std::size_t f = 0; f < kFields.size(); ++f) {
          out += ",\"";
          out += kFields[f];
          out += "\":";
          append_number(out, f32_at(p + 4 + f * 4), 5);
        }
        out += '}';
      }
      out += "]}";
    }
    offset += std::size_t{count} * kKey;
  }
  if (offset != data.size()) return {};
  out += "]}";
  return out;
}

std::string not_to_json(const Bytes& data, std::string_view source) {
  // 3rd: STEP/*.NOT. u32 record count, u32 (0 on the disc), a 128-byte
  // header and 4-byte records XORed like RES: u16 row, u16 mask, where bit 15 - c
  // marks column c (0 to 12). The game rebuilds the 2nd's table of 2048 rows of 14
  // characters from them; cells start as '0' and a marked one is '1'. The header
  // (as the game reads it):
  //   +0x00 f32 bpm[4]          The PREX copies the four into its 10-entry header
  //   +0x10 u32 start[4]        1/100 s, one per bpm section
  //   +0x20 u32 change[4]       1/100 s; section k + 1 from change[k] (no change when
  //                             change[0] is 0)
  //   +0x30 u32 rows per beat   2 or 4
  //   +0x34 u32                 4 in all 112 charts
  //   +0x38 u32 cd track        CD_ID + 3 in 102 of 112 (dream and eyes differ)
  //   +0x3C char title[64]      EUC-KR, often empty
  //   +0x7C u16 last row[2]     last row with an arrow, per player
  constexpr std::size_t kHead = 8, kInfo = 128, kRecord = 4;
  constexpr std::uint32_t kRows = 2048;
  if (data.size() < kHead + kInfo) return {};
  const std::uint32_t count = u32_at(&data[0]);
  if (kHead + kInfo + std::size_t{count} * kRecord != data.size()) return {};
  const std::uint8_t* info = &data[kHead];
  const std::uint32_t rows_per_beat = u32_at(info + 0x30);
  if (rows_per_beat == 0) return {};
  // The first bpm is always set; a segment's bpm only when its change time is (some SE
  // charts leave the unused ones at 0, like clon_*: bpm 142.9, 142.75, 0 with no changes).
  if (!(f32_at(info) > 0.0f)) return {};
  for (int i = 1; i < 3; ++i) {
    const float bpm = f32_at(info + i * 4);
    if (bpm < 0.0f || (u32_at(info + 0x20 + (i - 1) * 4) != 0 && !(bpm > 0.0f))) return {};
  }

  Bytes records(data.begin() + static_cast<std::ptrdiff_t>(kHead + kInfo), data.end());
  res_xor(records.data(), records.size());
  std::vector<std::string> cells(kRows);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint16_t row = u16_at(&records[std::size_t{i} * kRecord]);
    const std::uint16_t mask = u16_at(&records[std::size_t{i} * kRecord + 2]);
    if (row >= kRows || (mask & 0x7) != 0) return {};
    std::string& line = cells[row];
    if (line.empty()) line.assign(13, '0');
    for (int c = 0; c < 13; ++c) {
      if ((mask & (0x8000u >> c)) != 0) line[static_cast<std::size_t>(c)] = '1';
    }
  }

  std::string out = "{\"source\":";
  append_string(out, source);
  // The PREX's loader copies four of each (bpm, start, change) into its 10-entry header.
  out += ",\"bpm\":[";
  for (int i = 0; i < 4; ++i) {
    if (i != 0) out += ',';
    append_number(out, f32_at(info + i * 4), 4);
  }
  out += "],\"start\":[";
  for (int i = 0; i < 4; ++i) out += (i != 0 ? "," : "") + std::to_string(u32_at(info + 0x10 + i * 4));
  out += "],\"change\":[";
  for (int i = 0; i < 4; ++i) out += (i != 0 ? "," : "") + std::to_string(u32_at(info + 0x20 + i * 4));
  out += "]";
  out += ",\"rows_per_beat\":" + std::to_string(rows_per_beat) + ",\"unknown_34\":" + std::to_string(u32_at(info + 0x34)) +
         ",\"cd_track\":" + std::to_string(u32_at(info + 0x38)) + ",\"last_row\":[" + std::to_string(u16_at(info + 0x7C)) + "," +
         std::to_string(u16_at(info + 0x7E)) + "],\"steps\":[";
  bool first = true;
  for (std::uint32_t row = 0; row < kRows; ++row) {
    if (cells[row].empty()) continue;
    if (!first) out += ',';
    first = false;
    out += "{\"row\":" + std::to_string(row) + ",\"cells\":\"" + cells[row] + "\"}";
  }
  out += "]}";
  return out;
}

namespace {

// The textures the game program gives each model's parts, in order (3D\TEX1.DAT). The
// files name other ones in T02, T06 and the 3rd part of T10: the program wins.
constexpr const char* kTunnelTextures[19][4] = {
    {"wav02", "b_w"},           {"wav02", "b_w"},           {"strip_o", "b_w"},
    {"t_g", "b_w", "p_t01"},    {"b_w", "t_y", "p_t01"},    {"light02", "b_w", "p_t01"},
    {"light04", "b_w", "p_t01"}, {"b_w", "t_b", "p_t01"},   {"t_y", "b_w", "p_t01"},
    {"t_g", "b_w", "p_t02", "p_t02"}, {"light04", "b_w", "p_t01"}, {"wav02", "b_w", "p_t01"},
    {"t_b", "b_w", "p_t01", "p_t02"}, {"light02", "b_w", "p_t01", "p_t02"}, {"wav02", "b_w", "p_t01"},
    {"t_b", "b_w"},             {"light02", "b_w"},         {"strip_o", "b_w"},
    {"light04"}};

bool append_tunnel_model(std::string& out, const Bytes& data, int index) {
  if (data.size() < 60) return false;
  const auto get = [&](std::size_t at) { return u32_at(&data[at]); };
  const std::uint32_t vertices = get(0), texcoords = get(4), normals = get(8), groups = get(12), polygons = get(16), elements = get(20);
  std::size_t offset = 60;
  const std::size_t v_start = offset;
  offset += std::size_t{vertices} * 12;
  const std::size_t t_start = offset;
  offset += std::size_t{texcoords} * 12 + std::size_t{normals} * 12 + std::size_t{groups} * 40;
  const std::size_t f_start = offset;
  offset += std::size_t{polygons} * 36;
  if (offset > data.size() || elements > 4) return false;
  out += "{\"positions\":[";
  for (std::uint32_t i = 0; i < vertices * 3; ++i) {
    if (i != 0) out += ',';
    append_number(out, f32_at(&data[v_start + std::size_t{i} * 4]), 4);
  }
  out += "],\"uvs\":[";
  for (std::uint32_t i = 0; i < texcoords; ++i) {
    if (i != 0) out += ',';
    append_number(out, f32_at(&data[t_start + std::size_t{i} * 12]), 5);
    out += ',';
    append_number(out, f32_at(&data[t_start + std::size_t{i} * 12 + 4]), 5);
  }
  out += "],\"parts\":[";
  for (std::uint32_t e = 0; e < elements; ++e) {
    if (offset + 88 > data.size()) return false;
    const std::uint32_t n = get(offset);
    offset += 88;
    const char* texture = kTunnelTextures[index][e];
    if (texture == nullptr) return false;
    if (e != 0) out += ',';
    out += "{\"material\":";
    append_string(out, texture);
    out += ",\"faces\":[";
    bool first_face = true;
    for (std::uint32_t i = 0; i < n; ++i) {
      if (offset + 72 > data.size()) return false;
      const std::uint32_t first = get(offset + 64);
      const std::uint32_t count = get(offset + 68);
      offset += 72;
      if (std::size_t{first} + count > polygons) return false;
      for (std::uint32_t f = first; f < first + count; ++f) {
        if (!first_face) out += ',';
        first_face = false;
        out += '[';
        for (std::size_t v = 0; v < 6; ++v) {
          if (v != 0) out += ',';
          const std::uint32_t at = get(f_start + std::size_t{f} * 36 + v * 4);
          if ((v < 3 && at >= vertices) || (v >= 3 && at >= texcoords)) return false;
          out += std::to_string(at);
        }
        out += ']';
      }
    }
    out += "]}";
  }
  out += "]}";
  return offset == data.size();
}

}  // namespace

std::string tunnel_to_json(const std::vector<Bytes>& models, const Bytes& camera) {
  constexpr double kCameraScale = 0.1;  // The game multiplies every key by this.
  if (models.size() != 19 || camera.size() < 2) return {};
  const std::size_t keys = u16_at(camera.data());
  if (camera.size() != 2 + keys * 24) return {};
  std::string out = "{\"camera\":[";
  for (std::size_t i = 0; i < keys; ++i) {
    if (i != 0) out += ',';
    out += '[';
    for (std::size_t v = 0; v < 6; ++v) {
      if (v != 0) out += ',';
      append_number(out, static_cast<double>(f32_at(&camera[2 + i * 24 + v * 4])) * kCameraScale, 4);
    }
    out += ']';
  }
  out += "],\"materials\":{";
  constexpr const char* kTextures[10] = {"b_w", "light02", "light04", "p_t01", "p_t02", "strip_o", "t_g", "t_b", "t_y", "wav02"};
  for (int i = 0; i < 10; ++i) {
    if (i != 0) out += ',';
    append_string(out, kTextures[i]);
    out += ':';
    append_string(out, std::string("tex1/") + kTextures[i]);
  }
  out += "},\"models\":[";
  for (std::size_t i = 0; i < models.size(); ++i) {
    if (i != 0) out += ',';
    if (!append_tunnel_model(out, models[i], static_cast<int>(i))) return {};
  }
  out += "]}";
  return out;
}

}  // namespace piu::extract
