// See pr2_formats.h.

#include "extractor/pr2_formats.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "extractor/se_formats.h"

namespace piu::extract {
namespace {

std::uint32_t le32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8 |
         static_cast<std::uint32_t>(p[2]) << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}

std::uint32_t adler32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t a = 1, b = 0;
  for (std::size_t i = 0; i < size; ++i) {
    a = (a + data[i]) % 65521;
    b = (b + a) % 65521;
  }
  return b << 16 | a;
}

std::uint8_t reverse_bits(std::uint8_t v) {
  v = static_cast<std::uint8_t>((v & 0xF0) >> 4 | (v & 0x0F) << 4);
  v = static_cast<std::uint8_t>((v & 0xCC) >> 2 | (v & 0x33) << 2);
  return static_cast<std::uint8_t>((v & 0xAA) >> 1 | (v & 0x55) << 1);
}

constexpr std::uint8_t kInitial[8] = {0xFF, 0xFE, 0xFC, 0xF8, 0xF0, 0xE0, 0xC0, 0x7F};
// The PREX 3's lock (see the header). The Premiere 2's was FC 03 E1 20 38 78 70 F0 and the
// PREX 2's E0 38 78 81 03 FE 0C F0: each disc of the engine ships with its own chip.
constexpr std::array<std::uint8_t, 8> kTransform = {0xF0, 0xE1, 0xF9, 0x78, 0x7C, 0xFE, 0xC2, 0xC0};

std::uint8_t mul(std::uint8_t state, const std::uint8_t* columns) {
  std::uint8_t r = 0;
  for (int i = 0; i < 8; ++i) {
    if ((state >> i) & 1) r ^= columns[i];
  }
  return r;
}

// A byte at a virtual address of a DOS/4GW LE program, or -1.
int le_byte(const Bytes& exe, std::uint32_t address) {
  if (exe.size() < 0x40 || exe[0] != 'M' || exe[1] != 'Z') return -1;
  const std::size_t le = le32(&exe[0x3C]);
  if (le + 0x88 > exe.size() || exe[le] != 'L' || exe[le + 1] != 'E') return -1;
  const auto h = [&](std::size_t offset) { return le32(&exe[le + offset]); };
  const std::uint32_t page_size = h(0x28), objects = h(0x44), object_table = h(0x40), page_table = h(0x48), data_pages = h(0x80);
  if (page_size == 0) return -1;
  for (std::uint32_t o = 0; o < objects; ++o) {
    const std::size_t entry = le + object_table + o * 24;
    if (entry + 24 > exe.size()) return -1;
    const std::uint32_t vsize = le32(&exe[entry]), base = le32(&exe[entry + 4]), first_page = le32(&exe[entry + 12]), pages = le32(&exe[entry + 16]);
    if (address < base || address >= base + vsize) continue;
    const std::uint32_t k = (address - base) / page_size;
    if (k >= pages) return -1;
    const std::size_t map = le + page_table + (first_page - 1 + k) * 4;
    if (map + 4 > exe.size()) return -1;
    const std::uint32_t number = static_cast<std::uint32_t>(exe[map]) << 16 | static_cast<std::uint32_t>(exe[map + 1]) << 8 | exe[map + 2];
    if (number == 0) return -1;
    const std::size_t at = data_pages + static_cast<std::size_t>(number - 1) * page_size + (address - base) % page_size;
    return at < exe.size() ? exe[at] : -1;
  }
  return -1;
}

void hex(std::string& out, const std::uint8_t* p, std::size_t n) {
  static constexpr char kHex[] = "0123456789abcdef";
  for (std::size_t i = 0; i < n; ++i) {
    out += kHex[p[i] >> 4];
    out += kHex[p[i] & 15];
  }
}

}  // namespace

// The coefficients of each bit position, from the transform (MAME's cat702.cpp): coeff(s, b)
// needs coeff(s - 1, b - 1) and, for b = 7, coeff(s, 0); filled by rising s, b = 0 first.
Pr2Lock::Pr2Lock(const std::array<std::uint8_t, 8>& transform) {
  for (int s = 0; s < 8; ++s) {
    for (int b = 0; b < 8; ++b) {
      std::uint8_t r;
      if (s == 0) {
        r = transform[static_cast<std::size_t>(b)];
      } else {
        r = coeff_[s - 1][(b + 7) & 7];
        r = static_cast<std::uint8_t>(r << 1 | (((r >> 7) ^ (r >> 6)) & 1));
        if (b == 7) r ^= coeff_[s][0];
      }
      coeff_[s][b] = r;
    }
  }
}

void Pr2Lock::answer(const std::uint8_t* in, std::size_t size, std::uint8_t* out) const {
  std::uint8_t state = mul(0xFC, kInitial);
  int bit = 0;
  std::vector<std::uint8_t> stream(size * 8 + 2);
  for (std::size_t i = 0; i < stream.size(); ++i) {
    // The game sends each bit inverted: a 1 (line low) moves the state, as do the two closing clocks.
    const bool one = i < size * 8 ? ((in[i / 8] >> (i % 8)) & 1) != 0 : true;
    if (one) state = mul(state, coeff_[bit]);
    bit = (bit + 1) & 7;
    if (bit == 0) state = mul(state, kInitial);
    stream[i] = static_cast<std::uint8_t>((state >> bit) & 1);
  }
  for (std::size_t i = 0; i < size; ++i) {
    std::uint8_t v = 0;
    for (int k = 0; k < 8; ++k) v = static_cast<std::uint8_t>(v | stream[8 * i + 2 + k] << k);
    out[i] = v;
  }
}

std::optional<Pr2Lock> pr2_lock(const Bytes& exe) {
  // The program's own test: the lengths, the challenges and the answers it
  // expects, 17 bytes apart.
  constexpr std::uint32_t kLengths = 0x142AEC, kChallenges = 0x141DA4, kAnswers = 0x142448;
  Pr2Lock lock(kTransform);
  for (std::uint32_t n = 0; n < 100; ++n) {
    const int length = le_byte(exe, kLengths + n);
    if (length <= 0 || length > 17) return std::nullopt;
    std::uint8_t in[17], want[17], got[17];
    for (int i = 0; i < length; ++i) {
      const int c = le_byte(exe, kChallenges + n * 17 + static_cast<std::uint32_t>(i));
      const int a = le_byte(exe, kAnswers + n * 17 + static_cast<std::uint32_t>(i));
      if (c < 0 || a < 0) return std::nullopt;
      in[i] = static_cast<std::uint8_t>(c);
      want[i] = static_cast<std::uint8_t>(a);
    }
    lock.answer(in, static_cast<std::size_t>(length), got);
    if (std::memcmp(got, want, static_cast<std::size_t>(length)) != 0) return std::nullopt;
  }
  return lock;
}

std::optional<Bytes> pr2_decrypt(const Bytes& file, const Pr2Lock& lock) {
  if (file.size() < 1028) return std::nullopt;
  std::uint8_t table[1024];
  for (std::size_t i = 0; i < 1024; i += 16) lock.answer(file.data() + 4 + i, 16, table + i);
  const std::uint32_t check = le32(file.data());
  Bytes out(file.begin() + 1028, file.end());
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = reverse_bits(out[i]) ^ table[(check + i) & 0x3ff];
  if (adler32(out.data(), out.size()) != check) return std::nullopt;
  return out;
}

std::optional<std::vector<ResEntry>> parse_res3(Bytes& data, const Pr2Lock& lock) {
  if (data.size() < 24 || std::memcmp(data.data(), "RES\0", 4) != 0 || le32(data.data() + 4) != 3) return std::nullopt;
  const std::uint32_t count = le32(data.data() + 8);
  const std::size_t base = 24 + static_cast<std::size_t>(count) * 44;
  if (base > data.size()) return std::nullopt;
  std::uint8_t k = 0x5C;
  for (std::size_t i = 24; i < base; ++i) {
    data[i] ^= k;
    k = static_cast<std::uint8_t>(k + 0xC1);
  }
  std::vector<ResEntry> entries;
  for (std::uint32_t e = 0; e < count; ++e) {
    const std::uint8_t* p = data.data() + 24 + e * 44;
    char name[17] = {};
    std::memcpy(name, p, 16);
    const std::size_t size = le32(p + 16), offset = base + le32(p + 20);
    const std::uint32_t check = le32(p + 24);
    if (offset > data.size() || size > data.size() - offset) return std::nullopt;
    std::uint8_t t[16];
    lock.answer(p + 28, 16, t);
    std::uint8_t* f = data.data() + offset;
    for (std::size_t i = 0; i < size; ++i) {
      f[i] ^= t[i & 15];
      t[i & 15] = static_cast<std::uint8_t>(t[i & 15] + 0x54);
    }
    if (adler32(f, size) != check) return std::nullopt;
    entries.push_back({name, offset, size});
  }
  return entries;
}

std::string stx_to_json(const Bytes& data, std::string_view name) {
  // The kinds the program's loader copies from P1's half to P2's: PREX 3's kind 3 is
  // NIGHTMARE, on both pads (PREX 2 copied it).
  static constexpr bool kSingle[9] = {true, true, true, false, true, false, false, true, false};
  if (data.size() < 0x120 || std::memcmp(data.data(), "STF4", 4) != 0) return {};
  // The game notes whether the song is from 701 on ("seven"); the rows are 13 bytes in all.
  const bool seven = !name.empty() && name[0] >= '7';
  std::string out = "{\"source\":\"";
  out += name;
  out += "\",\"seven\":";
  out += seven ? "true" : "false";
  out += ",\"header\":\"";
  hex(out, data.data(), 0x120);
  out += "\",\"kinds\":[";
  for (int kind = 0; kind < 9; ++kind) {
    std::size_t q = le32(data.data() + 0xfc + 4 * kind);
    if (q + 204 > data.size()) return {};
    std::uint32_t counts[50];
    const std::uint32_t first = le32(data.data() + q);
    q += 4;
    for (int s = 0; s < 50; ++s, q += 4) counts[s] = le32(data.data() + q);
    out += kind ? ",{" : "{";
    char buf[64];
    std::snprintf(buf, sizeof buf, "\"first\":%u,\"sections\":[", first);
    out += buf;
    for (int s = 0; s < 50; ++s) {
      out += s ? ",[" : "[";
      if (counts[s] > 10) return {};
      for (std::uint32_t part = 0; part < counts[s]; ++part) {
        if (q + 4 > data.size()) return {};
        const std::size_t packed = le32(data.data() + q);
        q += 4;
        if (packed > data.size() - q) return {};
        const auto raw = inflate_zlib(data.data() + q, packed);
        q += packed;
        if (!raw || raw->size() < 0x84) return {};
        const std::uint32_t rows = le32(raw->data() + 0x80);
        // Every song's rows are 13 bytes on the disc: 10 cells and 3 of lamps (the songs
        // from 701 on too; the game's "seven" flag only changes how it keeps the lamps).
        const std::size_t stride = 13;
        if (rows > (raw->size() - 0x84) / stride) return {};
        out += part ? ",{\"head\":\"" : "{\"head\":\"";
        hex(out, raw->data(), 0x80);
        out += "\",\"rows\":\"";
        for (std::uint32_t r = 0; r < rows; ++r) {
          std::uint8_t cells[10];
          std::memcpy(cells, raw->data() + 0x84 + r * stride, 10);
          if (kSingle[kind]) std::memcpy(cells + 5, cells, 5);
          hex(out, cells, 10);
        }
        out += "\"}";
      }
      out += "]";
    }
    out += "]}";
  }
  out += "]}";
  return out;
}

}  // namespace piu::extract
