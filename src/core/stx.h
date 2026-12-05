// The Premiere 2's charts (.STX), as the extractor writes them (charts/<song>.json) and as the
// game holds one kind of them in memory (the program's loader).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace piu {

// One part of a section: its 128-byte head and its rows of 10 cells. The game keeps one row
// more than the file has, all zeros, and counts it.
struct StxPart {
  std::array<std::uint8_t, 128> head{};
  std::vector<std::array<std::uint8_t, 10>> rows;  // rows + 1, the last one empty
  float bpm() const;
  int field(int offset) const;  // u32 of the head at an offset
  int rows_per_beat() const { return field(0x08); }
  int start() const { return field(0x0c); }  // 1/100 s
  int speed() const { return field(0x60); }  // per 1000; 0: the player's
  int count() const { return static_cast<int>(rows.size()); }
};

// One kind of chart (the game's "run" argument): 50 sections, each with up to 10 parts.
struct StxKind {
  std::array<std::vector<StxPart>, 50> sections;
  // The game's tests on its arrays: the count of a part that does not exist is 0.
  int count(int section, int part) const;
  StxPart* part(int section, int part);
  const StxPart* part(int section, int part) const;
};

// The kind of a chart file. Empty when the file or the kind is damaged.
std::optional<StxKind> parse_stx(const std::string& json, int kind);

}  // namespace piu
