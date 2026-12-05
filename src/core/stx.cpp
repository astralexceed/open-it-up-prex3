// See stx.h.
#include "core/stx.h"

#include <cstring>

#include "core/json.h"

namespace piu {
namespace {

int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool from_hex(const std::string& text, std::vector<std::uint8_t>& out) {
  if (text.size() % 2 != 0) return false;
  out.resize(text.size() / 2);
  for (std::size_t i = 0; i < out.size(); ++i) {
    const int hi = hex_value(text[2 * i]), lo = hex_value(text[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = static_cast<std::uint8_t>(hi << 4 | lo);
  }
  return true;
}

}  // namespace

float StxPart::bpm() const {
  float v = 0;
  std::memcpy(&v, head.data(), 4);
  return v;
}

int StxPart::field(int offset) const {
  std::uint32_t v = 0;
  std::memcpy(&v, head.data() + offset, 4);
  return static_cast<int>(v);
}

int StxKind::count(int section, int index) const {
  const StxPart* p = part(section, index);
  return p != nullptr ? p->count() : 0;
}

StxPart* StxKind::part(int section, int index) {
  if (section < 0 || section >= 50 || index < 0) return nullptr;
  auto& parts = sections[static_cast<std::size_t>(section)];
  return index < static_cast<int>(parts.size()) ? &parts[static_cast<std::size_t>(index)] : nullptr;
}

const StxPart* StxKind::part(int section, int index) const {
  return const_cast<StxKind*>(this)->part(section, index);
}

std::optional<StxKind> parse_stx(const std::string& json, int kind) {
  const std::optional<Json> root = Json::parse(json);
  if (!root) return std::nullopt;
  const Json* kinds = root->find("kinds");
  if (kinds == nullptr || kind < 0 || kind >= static_cast<int>(kinds->items().size())) return std::nullopt;
  const Json* sections = kinds->items()[static_cast<std::size_t>(kind)].find("sections");
  if (sections == nullptr) return std::nullopt;
  StxKind out;
  std::vector<std::uint8_t> bytes;
  for (std::size_t s = 0; s < sections->items().size() && s < 50; ++s) {
    for (const Json& p : sections->items()[s].items()) {
      StxPart part;
      const Json* head = p.find("head");
      const Json* rows = p.find("rows");
      if (head == nullptr || rows == nullptr || !from_hex(head->string(), bytes) || bytes.size() != 128) return std::nullopt;
      std::memcpy(part.head.data(), bytes.data(), 128);
      if (!from_hex(rows->string(), bytes) || bytes.size() % 10 != 0) return std::nullopt;
      part.rows.resize(bytes.size() / 10 + 1);
      for (std::size_t r = 0; r < bytes.size() / 10; ++r) std::memcpy(part.rows[r].data(), &bytes[r * 10], 10);
      part.rows.back().fill(0);
      out.sections[s].push_back(std::move(part));
    }
  }
  return out;
}

}  // namespace piu
