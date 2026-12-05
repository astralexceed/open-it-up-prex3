// Charts and background animations as the engine reads them.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace piu {

struct ChartRow {
  int index = 0;
  double time = 0.0;
  // One bit per column, for the left and right pad.
  std::array<std::uint16_t, 2> mask{};
};

struct Chart {
  std::string source;  // The chart's file name on the disc.
  double first_row_s = 0.0;
  double row_seconds = 0.0;
  // 2nd: the clock runs on the header values themselves.
  float bpm = 0.0f;
  int rows_per_beat = 2;
  int strt = 0;
  // 2nd: the CD track to play is the chart's own (0x110 of the .stf).
  int cd_track = 0;
  std::vector<ChartRow> rows;
  // 2nd: stage cues by row number, also on rows with no steps.
  // Bit 0: column 10 is '1' (side walls and a camera cut); bit 1: column 12 (front and
  // back walls).
  std::vector<std::uint8_t> cues;
};

std::optional<Chart> parse_chart(std::string_view json);

// Judgment window the original assigns to a chart.
int chart_margin(std::string_view chart_name);

struct BgaKey {
  float tick, x, y, pivot_x, pivot_y, scale, rotation, red, green, blue, alpha;
  bool visible;
  // The PREX's events: a scale per axis (scale is x's) and their blend, 0 normal (SRC_ALPHA,
  // ONE_MINUS_SRC_ALPHA) or 1 added (SRC_ALPHA, ONE). An old file has one scale and blend 0.
  float scale_y = 1.0f;
  int blend = 0;
};

struct BgaLayer {
  // Slot among the 50 of the file, which the screens address directly.
  int index = 0;
  std::string name;
  std::vector<BgaKey> keys;
};

struct Bga {
  // .RES the BGA came from, lowercase: its sprites and textures live there.
  std::string container;
  int strt = 0;
  std::vector<BgaLayer> layers;
};

std::optional<Bga> parse_bga(std::string_view json);

// Segment of a layer active at time t, in BGA ticks.
struct BgaPose {
  const BgaKey* from;
  const BgaKey* to;
  float fraction;
};

std::optional<BgaPose> bga_pose(const std::vector<BgaKey>& keys, float t);

}  // namespace piu
