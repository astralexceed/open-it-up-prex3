// The Premiere 2's game: "run", the play with its scroll, judging, scoring and auto play,
// the ends of a stage, the results and the next stage.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

// Judging windows by LEVEL, in 1/60 of a beat (distance = row - position).
constexpr int kWindows[3][4][2] = {{{-12, 7}, {-17, 12}, {-22, 17}, {-27, 22}},
                                   {{-10, 5}, {-15, 10}, {-20, 15}, {-25, 20}},
                                   {{-8, 3}, {-13, 8}, {-18, 13}, {-23, 18}}};
// The gain by LEVEL: minimum, maximum, first.
constexpr int kGain[3][3] = {{200, 1000, 500}, {100, 900, 300}, {0, 800, 100}};
constexpr int kGainLoss = -700;
constexpr int kLife = 500;
// The panels in the order the judge reads them: DL, DR, C, UL, UR, and their cells.
constexpr std::uint32_t kButtons[5] = {input::kDownLeft, input::kDownRight, input::kCenter, input::kUpLeft,
                                       input::kUpRight};
constexpr int kButtonCell[5] = {0, 4, 2, 1, 3};
// The cells' x (DL, UL, C, UR, DR) and their sprites (arrow542, 541, 545, 543, 544).
constexpr int kCellX[5] = {0, 48, 96, 144, 192};
constexpr int kCellSprite[5] = {2, 1, 5, 3, 4};
// The fields' x (single, then DOUBLE and HALFDOUBLE).
constexpr float kFieldX[2] = {28, 348};
constexpr float kDoubleFieldX[2] = {65, 312};
constexpr float kReceptorY = 376;
// Receptor flash and the judgment's scale over its 25 frames.
// (PREX 2's table: a quick flash that fades; its 9th value, the count 16's, is 0.)
constexpr float kFlashAlpha[9] = {0.0f, 1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.4f, 0.2f, 0.0f};
constexpr float kJudgeScale[23] = {1.52f, 1.43f, 1.35f, 1.28f, 1.21f, 1.15f, 1.1f, 1.06f, 1.03f, 1.01f, 0.99f, 0.98f,
                                   0.97f, 0.98f, 0.99f, 1.35f, 1.3f, 1.25f, 1.2f, 1.15f, 1.1f, 1.05f, 1.0f};
constexpr int kJudgeX[3] = {160, 480, 320};

const Sp2& arrow_sheet(const Ui& ui, int cell) {
  switch (kCellSprite[cell % 5]) {
    case 1: return ui.arrow541;
    case 2: return ui.arrow542;
    case 3: return ui.arrow543;
    case 4: return ui.arrow544;
    default: return ui.arrow545;
  }
}

void sp2_piece(Gl2D& gl, const Sp2& sp2, int index) {
  if (index >= 0 && index < static_cast<int>(sp2.pieces.size())) draw_piece(gl, sp2.pieces[static_cast<std::size_t>(index)]);
}

int kind_of(std::uint32_t bits) {
  // The STX kinds: 1 -n, 2 -h, 3 -nm (PREX 3's NIGHTMARE), 4 -c, 5 -d, 6 -hd, 7 -dv.
  if ((bits & play::kNightmare) != 0) return 3;
  if ((bits & play::kDivision) != 0) return 7;
  if ((bits & play::kHalfDouble) != 0) return 6;
  if ((bits & play::kDouble) != 0) return 5;
  if ((bits & play::kCrazy) != 0) return 4;
  if ((bits & play::kHard) != 0) return 2;
  return 1;
}

}  // namespace

int Machine::column_player(int base) const {
  if (!doubles()) return base == 0 ? 0 : 1;
  return (players_ & play::kP1) != 0 ? 0 : 1;
}

int Machine::chart_rows() const {
  int n = 0;
  for (const auto& section : chart_.sections) {
    for (const StxPart& part : section) {
      for (const auto& row : part.rows) {
        for (const std::uint8_t c : row) {
          if (c != 0) {
            ++n;
            break;
          }
        }
      }
      break;  // the first part of each section
    }
  }
  return n;
}

// The modifiers change the whole chart before the song, one pass each over every row of
// every part (the parts of a section up to the first empty one; a part's count takes in its
// last, empty row), in the program's order. HALFDOUBLE: columns 0, 1, 8 and 9 cleared.
// COPY (of either player, not in the doubles): columns 0-4 copied over 5-9, whoever asked
// for it. MIRROR: in the doubles, of either player, 0<>8, 1<>9, 2<>7, 3<>5, 4<>6; otherwise
// P1 0<>3, 1<>4 and P2 5<>8, 6<>9. RANDOM (not in DIVISION): random_columns over the columns
// lo..hi, in the doubles once (DOUBLE and NIGHTMARE 0-9, HALFDOUBLE 2-7) if either asked for it, otherwise
// P1 0-4 and P2 5-9 in turn.
void Machine::for_each_mod_row(const std::function<void(std::uint8_t*)>& fn) {
  for (auto& section : chart_.sections) {
    for (StxPart& part : section) {
      if (part.count() == 0) break;
      for (auto& row : part.rows) fn(row.data());
    }
  }
}

void Machine::random_columns(int lo, int hi) {
  // PREX 3's RANDOM. Over every row of every part: a row with no hold cell (10, 11,
  // 12) in lo..hi gets five swaps of two columns drawn from lo..hi (two rand()s each);
  // a row with exactly one, a hold's start (10), moves that hold to a column drawn from
  // lo..hi, swapping the two columns in it and every row after while those rows have a hold
  // cell in lo..hi. Other rows with holds stay as they are.
  const int n = hi - lo + 1;
  for (auto& section : chart_.sections) {
    for (StxPart& part : section) {
      if (part.count() == 0) break;
      const int rows = static_cast<int>(part.rows.size());
      const auto holds = [&](int r) {  // hold cells in lo..hi
        int k = 0;
        for (int c = lo; c <= hi; ++c) {
          const std::uint8_t v = part.rows[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)];
          if (v == 10 || v == 11 || v == 12) ++k;
        }
        return k;
      };
      for (int r = 0; r < rows; ++r) {
        std::uint8_t* row = part.rows[static_cast<std::size_t>(r)].data();
        if (holds(r) == 0) {
          for (int k = 0; k < 5; ++k) {
            const int a = lo + random_.next() % n;
            const int b = lo + random_.next() % n;
            std::swap(row[b], row[a]);
          }
          continue;
        }
        for (int c = lo; c <= hi; ++c) {
          if (row[c] != 10 || holds(r) != 1) continue;
          const int to = lo + random_.next() % n;
          for (int rr = r; rr < rows && holds(rr) != 0; ++rr) {
            std::uint8_t* each = part.rows[static_cast<std::size_t>(rr)].data();
            std::swap(each[c], each[to]);
          }
        }
      }
    }
  }
}

void Machine::clear_half_double() {
  if ((players_ & play::kHalfDouble) == 0) return;
  for_each_mod_row([](std::uint8_t* row) { row[0] = row[1] = row[8] = row[9] = 0; });
}

void Machine::apply_mods() {
  const std::uint32_t m1 = mods_[0], m2 = mods_[1];
  if ((m1 | m2) >> 8 & 0x10) {
    if (!doubles()) {
      for_each_mod_row([](std::uint8_t* row) { std::memcpy(row + 5, row, 5); });
    }
  }
  if (((m1 | m2) & 0x20) != 0) {
    if (doubles()) {
      for_each_mod_row([](std::uint8_t* row) {
        std::swap(row[0], row[8]);
        std::swap(row[1], row[9]);
        std::swap(row[2], row[7]);
        std::swap(row[3], row[5]);
        std::swap(row[4], row[6]);
      });
    } else {
      if ((m1 & 0x20) != 0) {
        for_each_mod_row([](std::uint8_t* row) {
          std::swap(row[0], row[3]);
          std::swap(row[1], row[4]);
        });
      }
      if ((m2 & 0x20) != 0) {
        for_each_mod_row([](std::uint8_t* row) {
          std::swap(row[5], row[8]);
          std::swap(row[6], row[9]);
        });
      }
    }
  }
  if (((m1 | m2) & 0x40) != 0 && mode_ != kDivision) {
    if (doubles()) {
      if ((players_ & (play::kDouble | play::kNightmare)) != 0) {
        random_columns(0, 9);
      } else {
        random_columns(2, 7);
      }
    } else {
      if ((m1 & 0x40) != 0) random_columns(0, 4);
      if ((m2 & 0x40) != 0) random_columns(5, 9);
    }
  }
}

bool Machine::run(int song, std::uint32_t bits, bool demo, int kind_override) {
  char name[16];
  std::snprintf(name, sizeof name, "%03d", song);
  const std::optional<std::string> json = host_.read_text(std::string("charts/") + name);
  if (!json) return false;
  players_ = bits;
  demo_ = demo;
  if (demo) players_ &= ~play::kDivision;
  std::optional<StxKind> kind = parse_stx(*json, kind_override > 0 ? kind_override : kind_of(players_));
  if (!kind) return false;
  chart_ = std::move(*kind);
  song_id_ = song;
  const int level = config_.level >= 0 && config_.level < 3 ? config_.level : 1;
  {
    // PREX 2 scales the windows with the first part's BPM over 120, so that they
    // keep their length in time: chopped, the first from the quotient as the FPU holds it,
    // the rest from it stored as a float (the same for every chart on the disc in double).
    const StxPart* first = chart_.part(0, 0);
    const double bpm = first != nullptr ? static_cast<double>(first->bpm()) : 120.0;
    const double ratio = bpm / 120.0;
    const double stored = static_cast<double>(static_cast<float>(ratio));
    for (int w = 0; w < 4; ++w) {
      for (int e = 0; e < 2; ++e) {
        const double k = (w == 0 && e == 0) ? ratio : stored;
        window_[w][e] = static_cast<int>(std::trunc(k * kWindows[level][w][e]));
      }
    }
  }
  gain_min_ = kGain[level][0];
  gain_max_ = kGain[level][1];
  gain_loss_ = kGainLoss;
  clear_half_double();
  load_bga(screen_, name);
  for (int k = 0; k < 2; ++k) {
    PlayerState& p = p_[k];
    // From the second stage on the totals stay (BATTLE starts every stage from nothing).
    const int total = stage_ != 0 && mode_ != kBattle ? p.total : 0;
    p = PlayerState{};
    p.total = total;
    // Only a player who plays starts with 500 of life; the other keeps 0.
    p.life = (players_ & (1u << k)) != 0 ? kLife : 0;
    p.gain = kGain[level][2];
    const StxPart* first = chart_.part(0, 0);
    p.factor = first != nullptr ? static_cast<double>(first->bpm()) * 60.0 / 14400.0 : 0.0;
    pos_[k] = 0;
    top_[k] = current_[k] = 0;
    found_section_[k] = 0;
    last_row48_[k] = -1;
    for (int& d : row_d_[k]) d = 200;  // a variable that is never written, plus 200
    speed_shown_[k] = 500;
    // Each player's speed from his modifiers (in DOUBLE both from the
    // player who plays); RANDOM speed changes them every 48 rows.
    const std::uint32_t m = mods_[doubles() ? column_player(0) : k];
    speed_random_[k] = (m & 8) != 0 ? 4000 : (m & 4) != 0 ? 3000 : (m & 2) != 0 ? 2000 : 1000;
  }
  // Every column's counters start at 0 (HALFDOUBLE: 24 for its unused columns).
  std::memset(hold_hit_, 0, sizeof hold_hit_);  // PREX 3's hold glow
  std::memset(flash_, 0, sizeof flash_);
  std::memset(press_, 0, sizeof press_);
  if ((players_ & play::kHalfDouble) != 0) {
    for (const int c : {0, 1, 8, 9}) flash_[c] = press_[c] = 24;
  }
  apply_mods();
  // The selection puts TITLE\\Txxx.PNZ on the screen, restarts the 240 Hz clock and loads
  // the song; PREX 3 then waits until the clock reaches 960 (4 s) before the music
  // starts from 0, so the title stays 960 ticks. The demo shows no title and starts at once.
  game_t_ = demo ? -4 : -960;
  game_frames_ = 0;
  music_on_ = false;
  song_had_music_ = false;
  clock_running_ = false;
  last_song_ms_ = 0;
  ended_ = false;
  host_.stop_track();
  state_ = 15;
  return true;
}


void Machine::choose_part(PlayerState& p) {
  // The part of the next section whose ranges (head 0x10 to 0x5C, pairs other than 0, 0)
  // hold the player's counts; the last one wins.
  const int next = p.section_index + 1;
  if (next >= 50) return;
  const int values[10] = {p.section[0], p.section[1], p.section[2], p.section[3], p.section[4],
                          p.special2,   p.special3,   p.extra[0],   p.extra[1],   p.extra[2]};
  const auto& parts = chart_.sections[static_cast<std::size_t>(next)];
  for (std::size_t k = 0; k < parts.size(); ++k) {
    bool ok = true;
    for (int i = 0; i < 10 && ok; ++i) {
      const int lo = parts[k].field(0x10 + 8 * i), hi = parts[k].field(0x14 + 8 * i);
      if (lo == 0 && hi == 0) continue;
      if (values[i] < lo || values[i] > hi) ok = false;
    }
    if (ok) p.next_part = static_cast<int>(k);
  }
}

// The cells of a row of the part a player plays, or null past its end.
std::uint8_t* Machine::cell_row(const PlayerState& p, int r) {
  StxPart* part = chart_.part(p.section_index, p.part);
  if (part == nullptr || r < 0 || r >= part->count()) return nullptr;
  return part->rows[static_cast<std::size_t>(r)].data();
}

int Machine::part_count(const PlayerState& p) const {
  const StxPart* part = chart_.part(p.section_index, p.part);
  return part != nullptr ? part->count() : 0;
}

void Machine::judge(int player) {
  // The judge of a player (in DOUBLE and HALFDOUBLE, of the one who plays, over both
  // halves). The panels are the new presses of the frame (pad_new_, P1 in the low byte, P2 in
  // the next); a panel held (pad_held_) on a hold arrow (cells 10 start, 11 body, 12 end)
  // counts as a new press. Rows top..top+19 with their distances row_d_ (distance = row -
  // position, in 1/60 of a beat).
  const int h = 0;  // top, current and the distances are one set for both players
  PlayerState& p = p_[doubles() ? column_player(0) : player];
  p.judge = 0;
  const int top = top_[h];
  const int count = part_count(p);
  const auto d_of = [&](int r) { return row_d_[h][r - top]; };
  const auto in = [&](int w, int d) { return d > window_[w][0] && d < window_[w][1]; };
  if (doubles()) {
    for (int half = 0; half < 2; ++half) {
      for (int b = 0; b < 5; ++b) {
        const std::uint32_t bit = kButtons[b] << (half * input::kPlayer2Shift);
        const int cell = half * 5 + kButtonCell[b];
        if ((pad_held_ & bit) != 0) {
          // A held panel presses a hold arrow inside the PERFECT window.
          for (int r = top; r < top + 20; ++r) {
            if (!in(0, d_of(r))) continue;
            if (r >= count) break;
            const std::uint8_t v = cell_row(p, r)[cell];
            if (v == 10 || v == 11 || v == 12) {
              pad_new_ |= bit;
              break;
            }
          }
        }
        if ((pad_new_ & bit) == 0) continue;
        for (int r = top; r < top + 20; ++r) {
          const int d = d_of(r);
          int w = 0;
          while (w < 4 && !in(w, d)) ++w;
          if (w < 4 && r < count) {
            std::uint8_t* row = cell_row(p, r);
            const std::uint8_t v = row[cell];
            if (v != 0 && v < 128) {
              row[cell] = static_cast<std::uint8_t>(v + 128);
              // The row is complete when its ten cells are 0 or judged; else the press goes on
              // to the next row.
              bool complete = true;
              for (int k = 0; k < 10; ++k) {
                if (!(row[k] > 128 || row[k] == 0)) complete = false;
              }
              if (complete) {
                const auto hold = [](std::uint8_t c) { return c == 138 || c == 139 || c == 140; };
                if (w < 2) {
                  // PERFECT and GREAT: the judged columns flash (a judged hold cell also
                  // glows) and the row is cleared.
                  for (int k = 0; k < 10; ++k) {
                    if (row[k] > 128) {
                      flash_[k] = 0;
                      if (hold(row[k])) hold_hit_[k] = 1;
                    }
                    row[k] = 0;
                  }
                } else {
                  // PREX 3: GOOD and BAD clear only the hold cells, which flash and glow.
                  for (int k = 0; k < 10; ++k) {
                    if (!hold(row[k])) continue;
                    flash_[k] = 0;
                    hold_hit_[k] = 1;
                    row[k] = 0;
                  }
                }
                p.judge = w + 1;
                break;
              }
            }
          }
          if (r >= count) break;
        }
      }
    }
    // MISS: the first of top..top+9 past the BAD window with a cell not judged.
    for (int r = top; r < top + 10 && r < count; ++r) {
      if (window_[3][0] <= d_of(r)) continue;
      std::uint8_t* row = cell_row(p, r);
      bool open = false;
      for (int k = 0; k < 10; ++k) {
        if (row[k] != 0 && row[k] < 128) open = true;
      }
      if (!open) continue;
      for (int k = 0; k < 10; ++k) {
        if (row[k] < 128) row[k] = static_cast<std::uint8_t>(row[k] + 128);
      }
      p.judge = 5;
      break;
    }
  } else if ((players_ & (play::kNormal | play::kHard | play::kDivision | play::kCrazy)) != 0) {
    const int base = player * 5;
    for (int b = 0; b < 5; ++b) {
      const std::uint32_t bit = kButtons[b] << (player * input::kPlayer2Shift);
      const int cell = base + kButtonCell[b];
      if ((pad_held_ & bit) != 0) {
        // A held panel presses a hold arrow that has reached the receptor (distance 0 or
        // less): unlike DOUBLE, not the PERFECT window.
        for (int r = top; r < top + 20; ++r) {
          if (d_of(r) > 0) continue;
          if (r >= count) break;
          const std::uint8_t v = cell_row(p, r)[cell];
          if (v == 10 || v == 11 || v == 12) {
            pad_new_ |= bit;
            break;
          }
        }
      }
      if ((pad_new_ & bit) == 0) continue;
      for (int r = top; r < top + 20; ++r) {
        const int d = d_of(r);
        int w = 0;
        while (w < 4 && !in(w, d)) ++w;
        if (w == 4) {
          if (r >= count) break;
          continue;
        }
        if (r >= count) break;
        std::uint8_t* row = cell_row(p, r);
        std::uint8_t& c = row[cell];
        if (c == 0 || c >= 128) continue;  // (the program reads the next row first)
        if (c == 2 || c == 3) {
          // DIVISION's special arrows: counted, the column flashes, the next section's part
          // is chosen and the cell is cleared.
          p.flag = 0;
          if (c == 2) ++p.special2;
          if (c == 3) ++p.special3;
          flash_[cell] = 0;
          p.next_part = 0;
          choose_part(p);
          c = 0;
        } else if (c == 10 || c == 11 || c == 12) {
          // PREX 3: a hold cell is cleared at once; its column flashes and glows.
          hold_hit_[cell] = 1;
          flash_[cell] = 0;
          c = 0;
        } else {
          c = static_cast<std::uint8_t>(c + 128);
        }
        bool complete = true;
        for (int k = base; k < base + 5; ++k) {
          const std::uint8_t v = row[k];
          if (!(v > 128 || v == 0 || v == 2 || v == 3 || v == 4)) complete = false;
        }
        const int j = w + 1;
        if (!complete) {
          p.pending = j;
          break;
        }
        p.judge = j;
        if (p.pending > p.judge) {
          p.judge = p.pending;
          p.pending = 0;
        }
        if (j <= 2 && (p.judge == 1 || p.judge == 2)) {
          for (int k = base; k < base + 5; ++k) {
            if (row[k] > 128) flash_[k] = 0;
          }
          // PERFECT clears every judged cell of the row, GREAT only the judged arrows (129).
          for (int k = base; k < base + 5; ++k) {
            if (j == 1 ? row[k] > 128 : row[k] == 129) row[k] = 0;
          }
        }
        break;
      }
    }
    // MISS: none while the row under the receptors is a section's first. The first of
    // top..top+8 past the BAD window with an arrow (1) or a hold cell not judged.
    for (int r = top; r < top + 9 && current_[h] != 0 && r < count; ++r) {
      if (window_[3][0] <= d_of(r)) continue;
      std::uint8_t* row = cell_row(p, r);
      bool open = false;
      for (int k = base; k < base + 5; ++k) {
        const std::uint8_t v = row[k];
        if (v == 1 || v == 10 || v == 11 || v == 12) open = true;
      }
      if (!open) continue;
      for (int k = base; k < base + 5; ++k) {
        if (row[k] < 128) row[k] = static_cast<std::uint8_t>(row[k] + 128);
      }
      p.judge = 5;
      p.pending = 0;
      break;
    }
  }
  if (p.seen2 != p.special2) p.judge = 6;
  if (p.seen3 != p.special3) p.judge = 7;
  p.seen2 = p.special2;
  p.seen3 = p.special3;
  score(p);
}

void Machine::score(PlayerState& p) {
  // PREX 2 dropped the Premiere 2's combo bonus (100 a step): a PERFECT
  // is 1,000 and a GREAT 500, each 1,000 more from a combo of 4. A GOOD keeps the combo.
  switch (p.judge) {
    case 1:
    case 2: {
      const int k = p.judge - 1;
      ++p.counts[k];
      ++p.section[k];
      ++p.combo;
      p.miss_combo = 0;
      if (p.combo >= 4) p.score += 1000;
      p.score += k == 0 ? 1000 : 500;
      p.life += p.gain * (k == 0 ? 12 : 10) / 1000;
      p.gain += k == 0 ? 20 : 16;
      break;
    }
    case 3:
      ++p.counts[2];
      ++p.section[2];
      p.miss_combo = 0;
      break;
    case 4:
      ++p.counts[3];
      ++p.section[3];
      p.combo = 0;
      p.miss_combo = 0;
      p.life -= 50;
      p.gain += gain_loss_ / 2;
      break;
    case 5:
      ++p.counts[4];
      ++p.section[4];
      p.combo = 0;
      ++p.miss_combo;
      p.life += -(p.life * 500 / 2000) - 20;
      p.gain += gain_loss_;  // the whole loss (a BAD takes half)
      break;
    default:
      break;
  }
  if (p.judge >= 1 && p.judge <= 7) {
    p.shown = p.judge;
    p.shown_timer = p.judge >= 6 ? 40 : 25;
  }
  if (p.combo > p.max_combo) p.max_combo = p.combo;
  if (p.gain < gain_min_) {
    p.gain = gain_min_;
  } else if (p.gain > gain_max_) {
    p.gain = gain_max_;
  }
  const int total = p.counts[0] + p.counts[1] + p.counts[2] + p.counts[3] + p.counts[4];
  if (total == 0) return;
  double sum = p.counts[0] + p.counts[1] * static_cast<double>(0.9f) + p.counts[2] * static_cast<double>(0.6f) +
               p.counts[3] * -0.5 + p.counts[4] * -1.0;
  if (config_.game_mode != 1) sum += p.max_combo * static_cast<double>(0.03f);
  p.ratio = static_cast<float>(sum / total);
}

void Machine::auto_play(int player) {
  // Every row of top..top+19 that has reached the receptor (distance 0 or less)
  // presses its arrows (1) and hold cells (10, 11, 12): in DOUBLE all ten columns, the
  // second half on P2's bits.
  const int h = 0;  // top, current and the distances are one set for both players
  const PlayerState& p = p_[doubles() ? column_player(0) : player];
  const int count = part_count(p);
  for (int r = top_[h]; r < top_[h] + 20 && r < count; ++r) {
    if (row_d_[h][r - top_[h]] > 0) continue;
    const std::uint8_t* row = cell_row(p, r);
    const int from = doubles() ? 0 : player * 5, to = doubles() ? 10 : from + 5;
    for (int k = from; k < to; ++k) {
      const std::uint8_t v = row[k];
      if (v != 1 && v != 10 && v != 11 && v != 12) continue;
      const int half = k / 5, cell = k % 5;
      for (int b = 0; b < 5; ++b) {
        if (kButtonCell[b] == cell) pad_new_ |= kButtons[b] << (half * input::kPlayer2Shift);
      }
    }
  }
}

void Machine::auto_hold(int player) {
  // The port's AUTO PLAY also holds the panels of the holds it is in, as a player would (the
  // program's own auto play, used by the demo, only presses, so its held notes are drawn as if
  // let go: the arrow jumps from row to row instead of staying on the receptor). A column is
  // held while its first arrow not judged in top..top+19 is a hold's body or end, or its head
  // once it reaches the receptor. Only the drawing sees it: the judge keeps AUTO PLAY's
  // presses, which are all PERFECT (a held panel in DOUBLE presses inside the PERFECT window,
  // before the row's other arrows, and could judge the next row early).
  const int h = 0;
  const PlayerState& p = p_[doubles() ? column_player(0) : player];
  const int count = part_count(p);
  const int from = doubles() ? 0 : player * 5, to = doubles() ? 10 : from + 5;
  for (int k = from; k < to; ++k) {
    for (int r = top_[h]; r < top_[h] + 20 && r < count; ++r) {
      const std::uint8_t v = cell_row(p, r)[k];
      if (v == 0 || v >= 128) continue;
      if (v == 11 || v == 12 || (v == 10 && row_d_[h][r - top_[h]] <= 0)) {
        const int half = k / 5, cell = k % 5;
        for (int b = 0; b < 5; ++b) {
          if (kButtonCell[b] == cell) auto_held_ |= kButtons[b] << (half * input::kPlayer2Shift);
        }
      }
      break;
    }
  }
}

void Machine::update_speed(int player) {
  // Each frame before the field: the factor of the part the player
  // plays (bpm * 60 / 14400, 1/60 of a beat a tick) and the speed the shown one goes to (the
  // part's speed per 1000 times the player's, chopped). In DOUBLE the other copies it.
  PlayerState& p = p_[player];
  const StxPart* part = chart_.part(p.section_index, p.part);
  if (part == nullptr) return;
  p.factor = static_cast<double>(part->bpm()) * 60.0 / 14400.0;
  const int speed = part->speed();
  speed_goal_[player] = speed == 0 ? speed_random_[player]
                                   : static_cast<int>(std::trunc(static_cast<double>(speed) / 1000.0 * speed_random_[player]));
  if (doubles()) speed_goal_[player ^ 1] = speed_goal_[player];
}

void Machine::draw_hold(Gl2D* gl, PlayerState& p, int sec, int at, int idx, int base, int k, float y, float d, int speed,
                        int rpb, std::uint8_t* row, const std::uint8_t* prev, const Sp2& sheet) {
  // PREX 3's holds (a copy of the code for each column). A hold is drawn from its first visible
  // cell: a head (10/138) or a body (11/139) whose row before is empty (0 or 128) or that is
  // below 520. The rows after it are walked down to the end (12/140) while they are above
  // y = -60 (the program takes the rows' 1/60 of a beat as pixels here); a hole (0 or 128)
  // before the end breaks the hold: its cells from this row to the hole are cleared and
  // nothing is drawn. Then: the head's strip, the body's strip and the arrow. While the panel
  // is held and the body's first row (11/139 after an empty row) is still above the receptor
  // (d > 0), the head's strip reaches the receptor and the arrow is drawn on it. An end
  // whose row before is empty (12 after 0 or 128, above the receptor) draws a short stump.
  struct Column {
    int head, body;   // arrowETC.sp2's pieces
    float dx, dx_end; // the head's strip is moved dx, the stump's dx_end
    float stump;      // the stump's length past the row: 46 or 56
    int top;          // the head's strip top when not held: 15 or 30
  };
  static constexpr Column kColumns[5] = {{12, 13, -4.2f, -4.0f, 46, 15}, {16, 17, -3.0f, -3.0f, 56, 30},
                                         {20, 21, 0.0f, 0.0f, 56, 30},     {18, 19, 3.0f, 3.0f, 56, 30},
                                         {14, 15, 4.2f, 4.2f, 46, 15}};
  const Column& col = kColumns[k];
  StxPart* part = chart_.part(sec, at);
  const int count = part != nullptr ? part->count() : 0;
  const auto cell_at = [&](int r) -> std::uint8_t {
    return part != nullptr && r >= 0 && r < count ? part->rows[static_cast<std::size_t>(r)][static_cast<std::size_t>(base + k)] : 0;
  };
  const std::uint8_t v = row[base + k];
  const std::uint8_t before = prev != nullptr ? prev[base + k] : 0;
  const bool open_before = before == 0 || before == 128 || y > 520.0f;
  if (v == 10 || v == 138 || ((v == 11 || v == 139) && open_before)) {
    std::uint32_t bit = 0;
    for (int b = 0; b < 5; ++b) {
      if (kButtonCell[b] == k) bit = kButtons[b] << (base == 0 ? 0 : input::kPlayer2Shift);
    }
    const bool held = ((pad_held_ | auto_held_) & bit) != 0;  // (AUTO PLAY's holds too)
    const double row_len = 60.0 / static_cast<double>(static_cast<float>(rpb));
    int n = 1;
    while (static_cast<double>(y) - row_len * n > -60.0) {
      const std::uint8_t c = cell_at(idx + n);
      if (c == 0 || c == 128) {
        for (int j = 0; j <= n; ++j) {
          if (idx + j < count) part->rows[static_cast<std::size_t>(idx + j)][static_cast<std::size_t>(base + k)] = 0;
        }
        n = 0;
        break;
      }
      if (c == 12 || c == 140) break;
      ++n;
    }
    if (n == 0) return;
    const auto len = static_cast<float>(row_len * -n * (static_cast<double>(speed) / 1000.0) + 56.0);
    const auto spd_f = static_cast<float>(speed);
    // The arrow's drop to the receptor (the center's is kept as a float first).
    const double drop_x87 = static_cast<double>(d) * static_cast<double>(spd_f) / 1000.0;
    const double drop = k == 2 ? static_cast<double>(static_cast<float>(drop_x87)) : drop_x87;
    const bool first_body = v == 11 ? before == 0 : (v == 139 && (k == 3 ? before != 0 : before == 0));
    const int low = static_cast<int>(std::trunc(static_cast<double>(len) - 5.0));
    if (d > 0.0f && held && first_body) {
      if (gl != nullptr && col.dx != 0) gl->translate(col.dx, 0);
      strip(gl, arrow_etc_, col.head, static_cast<int>(std::trunc(drop + 30.0)), low);
      if (gl != nullptr && col.dx != 0) gl->translate(-col.dx, 0);
      strip(gl, arrow_etc_, col.body, static_cast<int>(std::trunc(static_cast<double>(len) - 52.0)),
            static_cast<int>(std::trunc(static_cast<double>(len))));
      if (gl != nullptr) gl->translate(0, static_cast<float>(drop));
      piece(gl, sheet, phase_);
      if (gl != nullptr) gl->translate(0, static_cast<float>(-drop));
    } else {
      if (gl != nullptr && col.dx != 0) gl->translate(col.dx, 0);
      strip(gl, arrow_etc_, col.head, col.top, low);
      if (gl != nullptr && col.dx != 0) gl->translate(-col.dx, 0);
      strip(gl, arrow_etc_, col.body, static_cast<int>(std::trunc(static_cast<double>(len) - 52.0)),
            static_cast<int>(std::trunc(static_cast<double>(len))));
      piece(gl, sheet, phase_);
    }
  }
  if (v == 12 && (before == 0 || before == 128) && d > 0.0f) {
    const double drop = static_cast<double>(speed) * static_cast<double>(d) / 1000.0;
    if (gl != nullptr && col.dx_end != 0) gl->translate(col.dx_end, 0);
    strip(gl, arrow_etc_, col.head, static_cast<int>(std::trunc(drop + static_cast<double>(col.stump))), 55);
    if (gl != nullptr && col.dx_end != 0) gl->translate(-col.dx_end, 0);
    strip(gl, arrow_etc_, col.body, 4, 56);
  }
  (void)p;
}

void Machine::draw_field(Gl2D* gl, int base) {
  // Called with the field's x already applied (28 / 348; DOUBLE 65): moves the
  // player's position, finds the row under the receptors (current) and keeps the
  // distances of 20 rows from top = current - 10 for the judge, drawing
  // every row down to y = -60. The rows of the next section follow the last one of this.
  // current, top and the distances are one set for both players, as in the program. With no
  // Gl2D it only moves (tests).
  static constexpr int kRowX[5] = {0, 49, 98, 147, 196};
  const int k_player = doubles() ? column_player(0) : base / 5;
  PlayerState& p = p_[k_player];
  double& pos = pos_[base / 5];
  const int speed = speed_shown_[base / 5];
  const auto spd_f = static_cast<double>(static_cast<float>(speed));
  if (gl != nullptr) gl->color(1, 1, 1, 1);
  int sec = p.section_index;
  int at = p.part;
  StxPart* cur = chart_.part(sec, at);
  pos += static_cast<double>(game_dt_) * p.factor;
  {
    const double from_start = cur != nullptr ? static_cast<double>(cur->start()) * 2.4 * p.factor : 0.0;
    int b = static_cast<int>(pos - from_start);
    while (b < 0) b += 60;
    b %= 60;
    const double rest = pos - from_start;
    beat_ = rest == 0.0 ? 0 : static_cast<int>(static_cast<float>(60.0 - static_cast<double>(b)));
  }
  // The arrows' frame: the position chopped, % 60 / 10 (negative positions would read before
  // the frames in the program; kept at 0..5).
  int phase = static_cast<int>(pos) % 60 / 10;
  if (phase < 0) phase += 6;
  phase_ = phase;
  if (cur == nullptr) return;
  int switched_start = 0;  // the start of the last section the rows went on into
  float found = 0;
  int idx = top_[0];
  float d = static_cast<float>(static_cast<double>(cur->start() + switched_start) * 2.4 * p.factor - pos +
                               static_cast<double>(idx) * 60.0 / static_cast<double>(cur->rows_per_beat()));
  const std::uint32_t mods = mods_[k_player];
  while (true) {
    if (d > -5.0f && d < 5.0f) {
      found = static_cast<float>(static_cast<double>(d) - 4.0);
      last_current_ = current_[0];
      current_[0] = idx;
      found_section_[0] = sec;
    }
    if (chart_.count(sec, at) == 0) break;
    if (chart_.count(sec + 1, 0) == 0 && chart_.count(sec, at) <= idx) break;
    top_[0] = current_[0] <= 10 ? 0 : current_[0] - 10;
    if (static_cast<unsigned>(current_[0] + 10) > static_cast<unsigned>(idx) &&
        static_cast<unsigned>(idx - top_[0]) < 20u) {
      row_d_[0][idx - top_[0]] = static_cast<int>(d);
    }
    const float y = static_cast<float>(376.0 - static_cast<double>(speed) * static_cast<double>(d) / 1000.0);
    StxPart* part = chart_.part(sec, at);
    const int rpb = part != nullptr ? part->rows_per_beat() : 1;
    std::uint8_t* row = part != nullptr && idx < part->count() ? part->rows[static_cast<std::size_t>(idx)].data() : nullptr;
    const std::uint8_t* prev = part != nullptr && idx >= 1 && idx - 1 < part->count() ? part->rows[static_cast<std::size_t>(idx - 1)].data() : nullptr;
    if (gl != nullptr) {
      gl->push();
      gl->translate(0, y);
      float alpha = 1.0f;
      if ((mods & 0x10) != 0 && y > 196.0f) alpha = static_cast<float>((256.0 - static_cast<double>(y)) / 60.0);  // VANISH
      gl->color(1, 1, 1, std::max(0.0f, std::min(1.0f, alpha)));
      if ((mods & 0x80) != 0) gl->color(1, 1, 1, 0);
    }
    if (row != nullptr && idx == current_[0]) {
      for (int k = 0; k < 5; ++k) {
        const std::uint8_t v = row[base + k];
        if (v == 2 || v == 130 || v == 3 || v == 131) p.flag = 0;
      }
    }
    for (int k = 0; k < 5 && row != nullptr; ++k) {
      if (gl != nullptr && k > 0) gl->translate(static_cast<float>(kRowX[k]), 0);
      std::uint8_t& v = row[base + k];
      if (v != 0) {
        const Sp2& sheet = arrow_sheet(ui_, k);
        if (v == 1 || v == 129) piece(gl, sheet, phase);
        if (v == 2 || v == 130) piece(gl, arrow_etc_, phase + 6);
        if (v == 3 || v == 131) piece(gl, arrow_etc_, phase);
        if (v == 4) {
          p.flag = 1;
          v = 0;
        }
        draw_hold(gl, p, sec, at, idx, base, k, y, d, speed, rpb, row, prev, sheet);
      }
      if (gl != nullptr && k > 0) gl->translate(-static_cast<float>(kRowX[k]), 0);
    }
    if (gl != nullptr) gl->pop();
    ++idx;
    if (y <= -60.0f) break;
    if (chart_.count(sec, 0) <= idx && chart_.count(sec + 1, 0) != 0) {
      // The rows of the next section, in the part the player will play (DIVISION's bug: the
      // end is the count of part 0).
      at = p.next_part;
      idx = 0;
      ++sec;
      const StxPart* np = chart_.part(sec, at);
      switched_start = np != nullptr ? np->start() : 0;
      d = static_cast<float>(static_cast<double>(switched_start) * 2.4 + static_cast<double>(d));
    } else {
      d = static_cast<float>(60.0 / static_cast<double>(rpb) + static_cast<double>(d));
    }
  }
  // Every 48 rows, RANDOM speed draws a new speed (both from either player in DOUBLE).
  if (current_[0] % 48 == 0 && current_[0] != last_current_) {
    const bool r1 = (mods_[0] >> 8 & 2) != 0, r2 = (mods_[1] >> 8 & 2) != 0;
    if (doubles()) {
      if (r1 || r2) speed_random_[0] = speed_random_[1] = (random_.next() % 4 + 1) * 1000;
    } else {
      if (r1) speed_random_[0] = (random_.next() % 4 + 1) * 1000;
      if (r2) speed_random_[1] = (random_.next() % 4 + 1) * 1000;
    }
  }
  // PREX 3's mod 0x800 (each new row): x2/x1 by halves of 90 ticks on parts over 180 BPM,
  // else x3/x2 by halves of 120, from the song's clock.
  if (current_[0] != last_current_) {
    const int t = game_t_;
    const StxPart* cp = chart_.part(sec, at);
    const bool fast = cp != nullptr && static_cast<double>(cp->bpm()) > 180.0;
    for (int k = 0; k < 2; ++k) {
      if ((mods_[k] & 0x800) == 0) continue;
      speed_random_[k] = fast ? (t % 90 <= 45 ? 2000 : 1000) : (t % 120 > 60 ? 2000 : 3000);
    }
  }
  // The next section starts when its first row is under the receptors.
  if (current_[0] == 0 && found_section_[0] != p.section_index && (!doubles() || base == 0)) {
    ++p.section_index;
    p.part = p.next_part;
    current_[0] = top_[0] = 0;
    const double restart = -3.0 - static_cast<double>(found) + static_cast<double>(switched_start) * 2.4;
    if (doubles()) pos_[0] = pos_[1] = restart;
    pos = restart;
    if ((players_ & play::kP1) != 0) update_speed(0);
    if ((players_ & play::kP2) != 0) update_speed(1);
    // PREX 3: 1, and in DIVISION 2 or 3 by the part's ranges (PREX 2: 0, 1 or 2).
    p.lead = 1;
    if ((players_ & play::kDivision) != 0) {
      if (const StxPart* np = chart_.part(p.section_index, p.part)) {
        if (np->field(0x38) > np->field(0x40)) p.lead = 2;
        if (np->field(0x38) < np->field(0x40)) p.lead = 3;
      }
    }
    // A variable plus 200, but the variable is never written, so 200.
    for (int& v : row_d_[0]) v = 200;
    top_[0] = current_[0] = 0;
    std::memset(p.section, 0, sizeof p.section);
    p.special2 = p.special3 = 0;
    p.extra[0] = p.extra[1] = p.extra[2] = 0;
    p.seen2 = p.seen3 = 0;
    p.next_part = 0;
    // PREX 3 scales the windows again with the new section's BPM (its part's) over 120, all
    // chopped from the quotient as the FPU holds it.
    if (const StxPart* np = chart_.part(p.section_index, p.part)) {
      const int level = config_.level >= 0 && config_.level < 3 ? config_.level : 1;
      const double ratio = static_cast<double>(np->bpm()) / 120.0;
      for (int w = 0; w < 4; ++w) {
        for (int e = 0; e < 2; ++e) window_[w][e] = static_cast<int>(std::trunc(ratio * kWindows[level][w][e]));
      }
    }
  }
}

void Machine::piece(Gl2D* gl, const Sp2& sheet, int index) {
  if (gl != nullptr) sp2_piece(*gl, sheet, index);
}

void Machine::strip(Gl2D* gl, const Sp2& sheet, int index, int a, int b) {
  // The piece's columns stretched from y = b (its top texture row) to y = a.
  if (gl != nullptr && index >= 0 && index < static_cast<int>(sheet.pieces.size())) {
    draw_strip(*gl, sheet.pieces[static_cast<std::size_t>(index)], a, b);
  }
}

void Machine::draw_receptors(Gl2D& gl, int base) {
  // Called with the field's receptors already at (x, 376). For 16 frames after a press,
  // the column's piece 6 grown from 0.8 by 0.01875 a frame about its centre, alpha
  // kFlashAlpha[count / 2]; the blend is the caller's (normal). Then, for 24 frames after a
  // PERFECT or GREAT, added to the screen at alpha 1 - n/24 and grown by 1 + n/100, arrowf's
  // ring of the column (about (32, 32)) and the column's arrow in its current frame (about
  // (27, 27)), both from (2, 5). The program counts the stars up first, then draws them.
  static constexpr int kPressX[5] = {3, 51, 101, 145, 194};
  static constexpr int kPressY[5] = {3, 3, 2, 3, 3};
  static constexpr int kPressCentre[5][2] = {{25, 25}, {22, 25}, {25, 25}, {25, 25}, {25, 30}};
  static constexpr int kStarDraw[5] = {0, 2, 4, 3, 1};
  static constexpr int kArrowNudge[5][2] = {{-1, -1}, {-2, -3}, {-2, -3}, {-4, -4}, {-2, -2}};
  static constexpr int kRowX[5] = {0, 49, 98, 147, 196};
  gl.push();
  for (const int k : {0, 2, 4, 3, 1}) {
    if (press_[base + k] >= 16) continue;
    const int c = ++press_[base + k];
    gl.color(1, 1, 1, kFlashAlpha[c / 2]);
    gl.push();
    gl.translate(static_cast<float>(kPressX[k]), static_cast<float>(kPressY[k]));
    const auto s = static_cast<float>(static_cast<double>(c) * 0.01875 + 0.8);
    gl.translate(static_cast<float>(kPressCentre[k][0]), static_cast<float>(kPressCentre[k][1]));
    gl.scale(s, s);
    gl.translate(-static_cast<float>(kPressCentre[k][0]), -static_cast<float>(kPressCentre[k][1]));
    sp2_piece(gl, arrow_sheet(ui_, k), 6);
    gl.pop();
  }
  gl.color(1, 1, 1, 1);
  gl.pop();
  for (const int k : {0, 2, 4, 3, 1}) {
    if (flash_[base + k] < 24) ++flash_[base + k];
  }
  gl.push();
  gl.translate(2, 5);
  gl.set_additive(true);
  for (const int k : kStarDraw) {
    const int n = flash_[base + k];
    if (n >= 24) continue;
    gl.push();
    gl.translate(static_cast<float>(kRowX[k]), 0);
    gl.color(1, 1, 1, static_cast<float>(1.0 - static_cast<double>(n) / 24.0));
    const auto s = static_cast<float>(static_cast<double>(n) / 100.0 + 1.0);
    gl.push();
    gl.translate(32, 32);
    gl.scale(s, s);
    gl.translate(-32, -32);
    if (k < static_cast<int>(arrowf_.pieces.size())) draw_spr_piece_up(gl, arrowf_.pieces[static_cast<std::size_t>(k)]);
    gl.pop();
    gl.push();
    gl.translate(static_cast<float>(kArrowNudge[k][0]), static_cast<float>(kArrowNudge[k][1]));
    gl.translate(27, 27);
    gl.scale(s, s);
    gl.translate(-27, -27);
    sp2_piece(gl, arrow_sheet(ui_, k), phase_);
    gl.pop();
    gl.pop();
  }
  gl.set_additive(false);
  gl.color(1, 1, 1, 1);
  gl.pop();
}

void Machine::draw_battle(Gl2D& gl) {
  // BATTLE's board under the fields. BT_MC01 (its first piece's size, w x h) at
  // (320 - w/2, -340), stretched 1.2 tall about its centre; then, with its texture
  // (BT_MC.tga), three numbers under it, bobbing with the beat: P1's max combo at
  // (256, 70 + beat % 60 / 10), the sign of who leads at (337, 70 + (60 - beat) % 60 / 10)
  // (0 behind, 1 even, 2 ahead) and P2's max combo at (408, 70 + beat % 60 / 10).
  // Digits: 40x48, 6 a row from v = 0.63672, three of them 34 apart to the left.
  const Spr& board = battle_[1];
  if (board.pieces.empty()) return;
  const SprPiece& first = board.pieces[0];
  const float w = std::floor(first.w / 2), h = std::floor(first.h / 2);
  gl.color(1, 1, 1, 1);
  gl.push();
  gl.translate(320 - w, -340);
  gl.translate(w, h);
  gl.scale(1, 1.2f);
  gl.translate(-w, -h);
  draw_spr(gl, board);
  gl.pop();
  const TextureId tex = first.texture.id;
  if (!first.texture.valid()) return;
  const auto cell = [&](float u0, float v0, float u1, float v1) {
    gl.tile(tex, first.texture.width, first.texture.height, {0, 48, u0, v0}, {0, 0, u0, v1}, {40, 0, u1, v1},
            {40, 48, u1, v0});
  };
  const auto number = [&](int value) {
    gl.push();
    for (int i = 0; i < 3; ++i) {
      const int d = value % 10;
      const float u0 = static_cast<float>(d % 6) * 0.15625f, v0 = static_cast<float>(d / 6) * 0.1875f + 0.63672f;
      cell(u0, v0, u0 + 0.15625f, v0 + 0.1875f);
      value /= 10;
      gl.translate(-34, 0);
    }
    gl.pop();
  };
  const int a = p_[0].max_combo, b = p_[1].max_combo;
  gl.push();
  gl.translate(256, 70.0f + static_cast<float>(beat_ % 60 / 10));
  number(a);
  gl.pop();
  gl.push();
  gl.translate(337, 70.0f + static_cast<float>((60 - beat_) % 60 / 10));
  gl.translate(-34, 0);
  const int sign = a < b ? 0 : a == b ? 1 : 2;
  const float u0 = sign == 0 ? 0.625f : 0.78125f;
  const float u1 = sign == 2 ? u0 - 0.15625f : u0 + 0.15625f;
  cell(u0, 0.82421875f, u1, 0.82421875f + 0.1875f);
  gl.pop();
  gl.push();
  gl.translate(408, 70.0f + static_cast<float>(beat_ % 60 / 10));
  number(b);
  gl.pop();
}

void Machine::draw_stage(Gl2D& gl) {
  // In the game: the stage's sign at the top, m01.spr on the 1st stage (m05 in EVENT),
  // m02 on the 2nd, m04 on the 3rd (m03 is never shown) and m05 on the extra one; PREX 3
  // (only in the game's state 15) moves it 190 to the left in HALFDOUBLE and 279 in
  // DOUBLE and NIGHTMARE. In the demo, arrow542's DEMO PLAY at (120, 20) and (520, 20), blinking.
  const Spr* sign = nullptr;
  switch (stage_) {
    case 0: sign = config_.game_mode == 1 ? &stage_sign_[5] : &stage_sign_[1]; break;
    case 1: sign = &stage_sign_[2]; break;
    case 2: sign = &stage_sign_[4]; break;
    case 3: sign = &stage_sign_[5]; break;
    default: break;
  }
  if (sign != nullptr && state_ == 15) {
    gl.push();
    if ((players_ & play::kHalfDouble) != 0) {
      gl.translate(-190, 0);
    } else if ((players_ & play::kDoubles) != 0) {
      gl.translate(-279, 0);
    }
    draw_spr(gl, *sign);
    gl.pop();
  }
  if (demo_ && 21 < static_cast<int>(ui_.arrow542.pieces.size())) {
    if (steady_hud_) {
      // Anti screen burn: blends like the two frames together (0.5 * yellow + 0.5 * half black).
      gl.color(0.6667f, 0.6667f, 0.1333f, 0.75f);
    } else if ((game_frames_ & 1) != 0) {
      gl.color(1, 1, 0.2f, 1);
    } else {
      gl.color(0, 0, 0, 0.5f);
    }
    gl.push();
    gl.translate(120, 20);
    draw_piece(gl, ui_.arrow542.pieces[21]);
    gl.translate(400, 0);
    draw_piece(gl, ui_.arrow542.pieces[21]);
    gl.pop();
  }
}

void Machine::draw_frame(Gl2D& gl, int base) {
  // The receptors' frame. Single: 01.spr (P2's moved 320 to the right) and, while the
  // beat has more than 40 of its 60 to go, 02.spr added on top. DOUBLE and NIGHTMARE:
  // w01.spr and w02.spr, HALFDOUBLE: HD01 and HD02.SPR, the whole of both halves; the program
  // draws them once for each half (twice, kept).
  gl.color(1, 1, 1, 1);
  gl.push();
  if (doubles()) {
    // PREX 3's HALFDOUBLE has its own, HD01 and HD02.SPR; NIGHTMARE takes DOUBLE's.
    const Spr* frame = (players_ & (play::kDouble | play::kNightmare)) != 0 ? hud_w_ : hud_hd_;
    draw_spr(gl, frame[1]);
    if (beat_ > 40) draw_spr(gl, frame[2], -1, true);
  } else {
    if (base >= 5) gl.translate(320, 0);
    draw_spr(gl, hud_[1]);
    if (beat_ > 40) draw_spr(gl, hud_[2], -1, true);
  }
  gl.pop();
}

void Machine::draw_judgment(Gl2D& gl, int player) {
  // Arrow542's PERFECT ... MISS (pieces 7 to 11) at (160 | 480 | 320, 240), at 0.8. For
  // 25 frames (40 for the special arrows' 6 and 7) it shrinks in through kJudgeScale; from
  // 10 frames left it stands still, and in the last 8 it fades (alpha t / 8) added to the
  // screen and stretched by its own table (0 at 8: one frame unseen). COMBO (piece 12)
  // comes with a combo or a run of MISSes of 4 or more, then their numbers 70 pixels lower,
  // the MISSes in red. The numbers are drawn in the same matrix: they shrink in, stretch
  // and fade with the word. DIVISION's special arrows (6, 7) keep their 40 frames but show
  // nothing: PREX 2 has no DVM signs.
  static constexpr float kStretch[9] = {1.35f, 1.3f, 1.25f, 1.2f, 1.15f, 1.1f, 1.05f, 1.0f, 0.0f};
  PlayerState& p = p_[player];
  if (p.shown_timer <= 0) return;
  const int t = --p.shown_timer;
  const bool special = p.shown == 6 || p.shown == 7;
  const int x = doubles() ? kJudgeX[2] : kJudgeX[player];
  gl.push();
  gl.translate(static_cast<float>(x), 240);
  float sc = 1.0f;
  if (t > 10) sc = special ? (t > 25 ? kJudgeScale[40 - t] : kJudgeScale[14]) : kJudgeScale[25 - t];
  gl.scale(sc, sc);
  // Above 8 the alpha (t / 8) is over 1: full.
  const float alpha = std::min(1.0f, static_cast<float>(t) * 0.125f);
  if (t <= 8) {
    gl.color(1, 1, 1, alpha);
    gl.scale(kStretch[t], 1);
    gl.set_additive(true);
  } else {
    gl.color(1, 1, 1, 1);
  }
  gl.push();
  gl.scale(0.8f, 0.8f);
  if (!special) {
    sp2_piece(gl, ui_.arrow542, 6 + p.shown);
    if (p.combo >= 4 || p.miss_combo >= 4) sp2_piece(gl, ui_.arrow542, 12);
  }
  gl.pop();
  if (!special && combo_texture_.valid()) {
    // Three digits of dec00.tga (44x45 cells, 5 a row from v = 0.65625), from (24, -70)
    // scaled 1.1, 40 pixels apart to the left.
    gl.translate(0, -70);
    const auto digits = [&](int value) {
      gl.translate(24, 0);
      gl.scale(1.1f, 1.1f);
      for (int i = 0; i < 3; ++i) {
        const int d = value % 10;
        const float u0 = static_cast<float>(d % 5) * 0.171875f, v0 = static_cast<float>(d / 5) * 0.17578125f + 0.65625f;
        const float u1 = u0 + 0.171875f, v1 = v0 + 0.17578125f;
        gl.tile(combo_texture_.id, combo_texture_.width, combo_texture_.height, {0, 45, u0, v0}, {0, 0, u0, v1}, {44, 0, u1, v1}, {44, 45, u1, v0});
        value /= 10;
        gl.translate(-40, 0);
      }
    };
    if (p.combo >= 4) {
      gl.color(1, 1, 1, alpha);
      digits(p.combo);
    }
    if (p.miss_combo >= 4) {
      gl.color(1, 0.2f, 0.2f, alpha);
      digits(p.miss_combo);
    }
  }
  gl.set_additive(false);
  gl.pop();
  gl.color(1, 1, 1, 1);
}

void Machine::draw_life(Gl2D& gl, int player) {
  // The life bar at the top. Its length is life / 1000 less (1 - wave) / 10 (DOUBLE
  // and HALFDOUBLE: / 20), the wave falling over each beat (kWave[60 - beat]), clamped to
  // 0..1 and snapped to 6 pixels of 256. Single: 04.spr's strip, P1's growing to the left
  // from (22 + 256, 443), P2's to the right from (365, 443); full (the last 6 pixels), 05.spr
  // flashes every third frame; below 180 of life it blinks in red every other frame (P2's
  // moved 320 to the right). DOUBLE: w03.spr's two strips one after the other from
  // (67, 438), with w05.spr; HALFDOUBLE: font.tga's at 0.59 of the length from (175, 445),
  // with no flashes. In DOUBLE and HALFDOUBLE the life is the player's who plays.
  // On a beat's exact start (beat 0: also the very first frame after power on, before any
  // field has moved) the wave reads one past the table, a NaN: the length's integer is then
  // 0x80000000 and the strip runs off the screen to the left (kept; clipped to the screen).
  static constexpr float kWave[60] = {1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   0.6f, 0.6f, 0.6f, 0.6f, 0.6f,
                                      0.6f, 0.6f, 0.6f, 0.6f, 0.6f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f,
                                      0.3f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0.1f, 0,    0,    0,
                                      0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
                                      0,    0,    0};
  const bool wide = (players_ & play::kDoubles) != 0;
  const bool full_double = (players_ & (play::kDouble | play::kNightmare)) != 0;
  const PlayerState& p = p_[wide ? ((players_ & play::kP1) != 0 ? 0 : 1) : player];
  const int k = 60 - beat_;
  const double wave = k >= 0 && k < 60 ? static_cast<double>(kWave[k]) : std::numeric_limits<double>::quiet_NaN();
  auto f = static_cast<float>(static_cast<double>(p.life) / 1000.0 - (1.0 - wave) / (wide ? 20.0 : 10.0));
  if (f < 0.0f) f = 0.0f;
  if (f > 1.0f) f = 1.0f;  // a NaN stays (its sign bit is set: the program's integer test keeps it)
  double scaled = static_cast<double>(f);
  if (wide && !full_double) {
    scaled *= static_cast<double>(0.59f);
  }
  scaled *= 256.0;
  std::int32_t t = std::isnan(scaled) ? INT32_MIN : static_cast<std::int32_t>(std::trunc(scaled));
  const std::int32_t six = static_cast<std::int32_t>(static_cast<std::uint32_t>(t / 6) * 6u);
  const auto low = static_cast<std::int32_t>(253u - static_cast<std::uint32_t>(six));
  const float u0 = static_cast<float>(low) * 0.00390625f;
  const auto high = static_cast<std::int32_t>(static_cast<std::uint32_t>(six) + 2u);
  // A strip from x to the left edge of the screen at most (the NaN frame).
  const auto strip = [&](const Texture& tex, double xa, double ua, double xb, double ub, float va, float vb, float left) {
    if (xa < left && xb > xa) {
      ua += (left - xa) * (ub - ua) / (xb - xa);
      xa = left;
    } else if (xb < left && xa > xb) {
      ub += (left - xb) * (ua - ub) / (xa - xb);
      xb = left;
    }
    const auto x0 = static_cast<float>(xa), x1 = static_cast<float>(xb);
    const auto u0f = static_cast<float>(ua), u1f = static_cast<float>(ub);
    gl.tile(tex.id, tex.width, tex.height, {x0, 22, u0f, va}, {x0, 6, u0f, vb}, {x1, 6, u1f, vb}, {x1, 22, u1f, va});
  };
  const bool blink = steady_hud_ || (game_frames_ & 1) == 0;
  const bool flash = steady_hud_ || game_frames_ % 3 == 0;
  // Anti screen burn: every frame, at the alpha the eye sees of the blinking.
  const float flash_alpha = steady_hud_ ? 1.0f / 3.0f : 1.0f, blink_alpha = steady_hud_ ? 0.5f : 1.0f;
  gl.color(1, 1, 1, 1);
  gl.push();
  if (wide) {
    const auto width = static_cast<std::int32_t>(static_cast<std::uint32_t>(high) * 2u);
    const auto u = static_cast<float>((1.0 - static_cast<double>(u0)) * 2.0);
    const float u_first = u < 1.0f ? u : 1.0f;
    const std::int32_t x_first = width < 255 ? width : 255;
    if (full_double) {
      gl.push();
      gl.translate(67, 438);
      const SprPiece* bar = hud_w_[3].pieces.empty() ? nullptr : &hud_w_[3].pieces[0];
      if (bar != nullptr && bar->texture.valid()) {
        strip(bar->texture, -1, 0, x_first, u_first, 0.71484375f, 0.7734375f, -67);
        if (width >= 255) {
          gl.translate(244, 0);
          strip(bar->texture, -2, 0, static_cast<double>(width) - 256.0, static_cast<double>(u) - 1.0, 0.78125f,
                0.83984375f, -311);
        }
      }
      gl.pop();
      if (width > 507 && flash) {
        gl.color(1, 1, 1, flash_alpha);
        draw_spr(gl, hud_w_[5]);
      }
      if (p.life < 180 && blink) {
        gl.color(1, 0, 0, blink_alpha);
        draw_spr(gl, hud_w_[5]);
      }
      gl.color(1, 1, 1, 1);
    } else {
      // PREX 3's HALFDOUBLE, HD03.SPR's two strips from (171.3, 441), the first up to
      // 155 pixels (u to 0.613), the rest from 152 further; HD05.SPR flashes past 300 and
      // blinks in red under 180 of life.
      const SprPiece* bar = hud_hd_[3].pieces.empty() ? nullptr : &hud_hd_[3].pieces[0];
      gl.push();
      gl.translate(171.3f, 441);
      if (bar != nullptr && bar->texture.valid()) {
        const float u_cut = u < 0.613f ? u : 0.613f;
        strip(bar->texture, -1, 0, width < 155 ? width : 155, u_cut, 0.5625f, 0.625f, -171.3f);
        if (width >= 155) {
          gl.translate(152, 0);
          strip(bar->texture, -1, 0, static_cast<double>(width) - 155.0, static_cast<double>(static_cast<float>(u + -0.613f)),
                0.62890625f, 0.6875f, -323.3f);
        }
      }
      gl.pop();
      if (width > 300 && flash) {
        gl.color(1, 1, 1, flash_alpha);
        draw_spr(gl, hud_hd_[5]);
      }
      if (p.life < 180 && blink) {
        gl.color(1, 0, 0, blink_alpha);
        draw_spr(gl, hud_hd_[5]);
      }
      gl.color(1, 1, 1, 1);
    }
  } else {
    const SprPiece* bar = hud_[4].pieces.empty() ? nullptr : &hud_[4].pieces[0];
    gl.push();
    gl.translate(player == 0 ? 22.0f : 365.0f, 443);
    if (bar != nullptr && bar->texture.valid()) {
      if (player == 0) {
        strip(bar->texture, low, u0, 256, 1, 0.56640625f, 0.625f, -22);
      } else {
        strip(bar->texture, high, u0, -1, 1, 0.56640625f, 0.625f, -365);
      }
    }
    gl.pop();
    if (player == 1) {
      gl.push();
      gl.translate(320, 0);
    }
    if ((player == 0 ? low < 2 : high > 253) && flash) {
      gl.color(1, 1, 1, flash_alpha);
      draw_spr(gl, hud_[5]);
    }
    if (p.life < 180 && blink) {
      gl.color(1, 0, 0, blink_alpha);
      draw_spr(gl, hud_[5]);
    }
    gl.color(1, 1, 1, 1);
    if (player == 1) gl.pop();
  }
  gl.pop();
}

void Machine::game_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    game_stop();
    state_ = 17;
    return;
  }
  // The ticks since the last frame (the 240 Hz clock): with a platform clock, a
  // fixed 240 Hz clock kept in step with the music; else 4 a frame.
  int dt = 4;
  if (music_on_ && timed_) {
    if (!clock_running_) {
      song_clock_.start(now_ms_, has_music_ ? song_ms_ : 0.0);
      clock_running_ = true;
    } else if (has_music_) {
      song_clock_.resync(now_ms_, song_ms_);
    }
    dt = song_clock_.advance(now_ms_, has_music_ ? FixedClock::kNoCatchUpLimit : FixedClock::kMaxCatchUp);
  }
  if (game_t_ < 0) {
    if (title_ready_ && !demo_) {
      gl.color(1, 1, 1, 1);
      gl.quad(title_texture_.id, {0, 480, 0, 0}, {640, 480, 1, 0}, {640, 0, 1, 1}, {0, 0, 0, 1});
    }
    game_t_ += 4;
    if (game_t_ >= 0) {
      game_t_ = 0;
      music_on_ = true;
      if (!demo_ || config_.demo_sound != 0) host_.play_track(song_id_);
    }
    return;
  }
  game_t_ += dt;
  const bool p1 = (players_ & play::kP1) != 0, p2 = (players_ & play::kP2) != 0;
  // Each player's factor and speed goal from the part he plays, the ticks of the
  // frame (the fields move the positions by them) and the speeds shown 50 nearer the goals.
  if (p1) update_speed(0);
  if (p2) update_speed(1);
  game_dt_ = dt;
  for (int h = 0; h < 2; ++h) {
    const int diff = speed_goal_[h] - speed_shown_[h];
    speed_shown_[h] += diff > 50 ? 50 : diff < -50 ? -50 : diff;
  }
  // Before anything is drawn, the end of the song: it goes on while, for each player who
  // plays, the row under the receptors is before the end of his section (part 0's count) or
  // the next section has rows.
  const auto playing = [&](int k) {
    const PlayerState& p = p_[doubles() ? column_player(0) : k];
    return chart_.count(p.section_index, 0) > current_[0] || chart_.count(p.section_index + 1, 0) != 0;
  };
  // PREX 3 also ends it when the music has stopped (not in the demo).
  const bool on1 = !p1 || playing(0), on2 = !p2 || playing(1);
  // (has_music_ goes false once it has ended: whether it played at all is kept apart.)
  if (music_on_ && has_music_) song_had_music_ = true;
  const bool music_over = !demo_ && song_had_music_ && host_.track_finished();
  if (!(on1 && on2) || music_over) {
    frame_count_ = 0;
    const bool demo = demo_;
    game_stop();
    if (demo) return;
    state_ = 24;
    return;
  }
  // The demo ends with a coin (at once in FREE PLAY and EVENT) or after 8,400 ticks.
  if (demo_ && (coin_count() != 0 || game_t_ >= 8400)) {
    game_stop();
    return;
  }
  // PREX 3 stops the music and goes to 22, which makes the sound on its first frame.
  const auto give_up = [&]() {
    host_.stop_track();
    state_ = 22;
    frame_count_ = 0;
  };
  // STAGE BREAK: in DOUBLE and HALFDOUBLE the life of the player who plays; else both
  // lives (a player who does not play has 0).
  const int sb = config_.stage_break;
  if (sb != 0 && stage_ >= sb - 1 && (mode_ != 0 || stage_ != 0)) {
    bool broken = false;
    if (doubles()) {
      broken = p_[p1 ? 0 : 1].life < 1;
    } else {
      broken = p_[0].life < 1 && p_[1].life < 1;
    }
    if (broken) {
      give_up();
      return;
    }
  }
  // More than 50 MISSes in a row (with two players, both).
  if (p1 && p2 ? p_[0].miss_combo > 50 && p_[1].miss_combo > 50 : p_[p1 ? 0 : 1].miss_combo > 50) {
    give_up();
    return;
  }
  // The game draws the BGA, then each field with its HUD: DOUBLE and HALFDOUBLE the life of the
  // player who plays, w03.spr (DOUBLE), the receptors' frame and both halves; single, BATTLE's
  // board, then for P1 and P2 in turn the life, 03.spr (P2's 320 to the right), the
  // receptors' frame and the field.
  draw_bga(gl, screen_, game_t_ / 4);
  draw_game_back(gl);
  // Judging: the new panels of the frame and the panels held; AUTO PLAY (and the demo) adds
  // its presses to the player's, then each player who plays is judged.
  pad_new_ = pressed_ & 0x1f1f;
  pad_held_ = held_ & 0x1f1f;
  if (auto_play_ || demo_) {
    if (p1) auto_play(0);
    if (p2) auto_play(1);
  }
  auto_held_ = 0;
  if (auto_play_ && !demo_) {
    if (p1) auto_hold(0);
    if (p2) auto_hold(1);
  }
  if (p1) judge(0);
  if (p2) judge(1);
  draw_game_front(gl);
}

void Machine::draw_game_back(Gl2D& gl) {
  const bool wide = doubles();
  const auto field = [&](int h) {
    gl.push();
    gl.translate(wide ? kDoubleFieldX[h] : kFieldX[h], 0);
    if (!hud_only_) draw_field(&gl, h * 5);
    gl.pop();
  };
  if (wide) {
    // The life, then its frame: w03.spr in DOUBLE and NIGHTMARE, HD03.SPR in
    // HALFDOUBLE.
    draw_life(gl, column_player(0));
    gl.color(1, 1, 1, 1);
    draw_spr(gl, (players_ & (play::kDouble | play::kNightmare)) != 0 ? hud_w_[3] : hud_hd_[3]);
    // FREEDOM (the code that hides the fixed arrows) leaves the frame out: it is drawn when P1
    // plays without it, or else P2 does.
    const auto shown = [&](int k) { return (players_ & (1u << k)) != 0 && (mods_[k] & 0x400) == 0; };
    if (shown(0) || shown(1)) {
      draw_frame(gl, 0);
      draw_frame(gl, 5);
    }
    field(0);
    field(1);
  } else {
    if (mode_ == kBattle && !demo_) draw_battle(gl);
    for (int h = 0; h < 2; ++h) {
      if ((players_ & (1u << h)) == 0) continue;
      draw_life(gl, h);
      gl.push();
      if (h == 1) gl.translate(320, 0);
      draw_spr(gl, hud_[3]);
      gl.pop();
      if ((mods_[h] & 0x400) == 0) draw_frame(gl, h * 5);  // Not with FREEDOM
      field(h);
    }
  }
}

void Machine::draw_game_front(Gl2D& gl) {
  // After the judge: each player's judgment, the modifiers and the stage's sign, the credits,
  // then each field's presses and stars (DOUBLE both halves).
  const bool wide = doubles();
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) != 0) draw_judgment(gl, k);
  }
  gl.color(1, 1, 1, 1);
  draw_mods(gl);
  draw_stage(gl);
  gl.color(1, 1, 1);
  draw_hud(gl);
  gl.color(1, 1, 1, 1);
  for (int h = 0; h < 2; ++h) {
    if (!wide && (players_ & (1u << h)) == 0) continue;
    gl.push();
    gl.translate(wide ? kDoubleFieldX[h] : kFieldX[h], kReceptorY);
    draw_receptors(gl, h * 5);
    gl.pop();
  }
  // At the end of the frame, every new panel (holds and AUTO PLAY included) starts its
  // column's press over; HALFDOUBLE's unused columns (P1's DL and UL, P2's UR and DR) never
  // do. Then the frame is counted.
  const bool half = (players_ & play::kHalfDouble) != 0;
  for (int b = 0; b < 5; ++b) {
    for (int half_pad = 0; half_pad < 2; ++half_pad) {
      if ((pad_new_ & kButtons[b] << (half_pad * input::kPlayer2Shift)) == 0) continue;
      const int cell = half_pad * 5 + kButtonCell[b];
      if (half && (cell <= 1 || cell >= 8)) continue;
      press_[cell] = 0;
    }
  }
  ++game_frames_;
}

void Machine::game_stop() {
  // The textures freed, the lamps off, back to 0. PREX 3's leaves the music to its
  // callers (the next screen's load stops it).
  demo_ = false;
  state_ = 0;
}

void Machine::end_play(Gl2D& gl) {
  // The end screens, the frame counted before it is drawn.
  switch (state_) {
    case 20: {  // 83.dat from frame 180, then the song's end.
      const int t = frame_count_++;
      draw_bga(gl, bga83_, t + 180);
      if (frame_count_ > 162) {
        frame_count_ = 0;
        state_ = 24;
      }
      break;
    }
    case 21: {  // 83.dat 0 to 118, then the game over.
      const int t = frame_count_++;
      draw_bga(gl, bga83_, t);
      if (frame_count_ > 118) {
        frame_count_ = 0;
        state_ = 23;
      }
      break;
    }
    case 22: {  // STAGE BREAK and 50 MISSes: 083.dat (loaded now) 0 to 250.
      if (frame_count_ == 0) {
        game_stop();
        load_bga(screen_, "083");
        state_ = 22;
        host_.play_sound(7, 7, false);
      }
      const int t = frame_count_++;
      draw_bga(gl, screen_, t);
      if (frame_count_ > 250) {
        frame_count_ = 0;
        state_ = 23;
      }
      break;
    }
    default: {  // The game over, PREX 3's 84.dat, 242 frames (EVENT: one).
      if (frame_count_ == 0) {
        game_stop();
        load_bga(screen_, "84");
        state_ = 23;
      }
      const int t = frame_count_++;
      draw_bga(gl, screen_, t);
      if (frame_count_ <= 241 && config_.game_mode == 0) return;
      eeprom_save();  // The bookkeeping
      frame_count_ = 0;
      game_reset();
      state_ = 0;
      break;
    }
  }
}

void Machine::song_end(Gl2D& gl) {
  // 83.dat, the totals of the stages, the stage's clear (0.6 of either player), the
  // results' music (PREX 3's AUDIO\83.AUD, the lamps lit) and the results at once.
  frame_count_ = 0;
  results_t_ = 0;
  p_[0].total += p_[0].score;
  p_[1].total += p_[1].score;
  state_ = 25;
  stage_clear_ = p_[0].ratio >= 0.6f || p_[1].ratio >= 0.6f;
  host_.stop_track();
  host_.play_track(kTrackResults);
  results_play(gl);
}

void Machine::draw_big_digit(Gl2D& gl, int x, int y, int d) {
  // One of font.tga's big digits, 36x39 (8 a row from v = 0.2852, 0.1211 high).
  if (!ui_.font.valid()) return;
  const float u0 = static_cast<float>(d % 8) * 0.125f;
  const float v0 = static_cast<float>(static_cast<double>(d / 8) * static_cast<double>(0.12109375f) + 0.28515625);
  const float u1 = u0 + 0.125f, v1 = v0 + 0.12109375f;
  const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
  gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, fy + 39, u0, v0}, {fx, fy, u0, v1}, {fx + 36, fy, u1, v1},
          {fx + 36, fy + 39, u1, v0});
}

void Machine::draw_counting(Gl2D& gl, int x, int y, int value, int digits, int t, bool from_left) {
  // P1's from the left and P2's from the right: a number of fixed digits ending
  // at x, 22 pixels apart, shown one digit every 10 frames of t; the one coming spins 0 to 9
  // (t's ones) before it settles.
  int shown = 0, at = 0;
  for (int k = 0; k < digits; ++k) {
    // The k-th digit drawn: from the left, the (digits - 1 - k)-th power; from the right, k.
    const int power = from_left ? digits - 1 - k : k;
    int scale = 1;
    for (int i = 0; i < power; ++i) scale *= 10;
    const int digit = value / scale % 10;
    const int dx = from_left ? x - (digits - 1 - k) * 22 : x - k * 22;
    at += 10;
    if (k < shown) {
      draw_big_digit(gl, dx, y, digit);
    } else if (k == shown) {
      if (t < at) draw_big_digit(gl, dx, y, (10 - (at - t)) % 10);
      if (t >= at) {
        draw_big_digit(gl, dx, y, digit);
        ++shown;
      }
    } else {
      break;
    }
  }
}

void Machine::results_play(Gl2D& gl) {
  // PREX 3's results: 83.dat's layers 1 and 3 on the first count, 31, 32, 34, 36, 37,
  // 40 and 41 on the second; each player's counts (PERFECT to MISS and the max combo from
  // 60, every 10 frames, then the total of the stages), sliding out between 405 and 415; his
  // grade from 211 to 415 (layers 42/43 BATTLE's win and loss, 44 all PERFECT/GREAT with no
  // MISS, 45-49 from 0.9 down to under 0.6); from 420 CLEAR (29) or FAILED (27). The ticking
  // sound every 5 frames from 60 to 180, the lamps flashing; at 218 a sound, at 223 the
  // voice of the best ratio (not in BATTLE); at 601 the stage's end. In EVENT the second count
  // stops at 360 until 6000 frames have gone, each player's centre pushing it on.
  if ((pressed_ & input::kTest) != 0) {
    stage_end();
    gl.color(1, 1, 1);
    state_ = 17;
    return;
  }
  set_bga_fade(1, 1);
  const int a = frame_count_, t = results_t_;
  draw_layer(gl, bga83_, a, 1);
  draw_layer(gl, bga83_, a, 3);
  for (const int layer : {31, 32, 34, 36, 37, 40, 41}) draw_layer(gl, bga83_, t, layer);
  const auto player = [&](int k) {
    const PlayerState& p = p_[k];
    const PlayerState& o = p_[k ^ 1];
    gl.push();
    if (t >= 405 && t < 416) gl.translate(static_cast<float>(static_cast<double>(t - 405) * (k == 0 ? -22.72f : 23.11f)), 0);
    gl.color(1, 1, 1, 1);
    if (t < 416) {
      const int x = k == 0 ? 0x34 : 0x25b;
      static constexpr int kY[6] = {0x136, 0x108, 0xda, 0xac, 0x7e, 0x50};
      const int values[6] = {p.counts[0], p.counts[1], p.counts[2], p.counts[3], p.counts[4], p.max_combo};
      for (int i = 0; i < 6; ++i) {
        if (t >= 60 + 10 * i) draw_counting(gl, x, kY[i], values[i], 3, t - 60 - 10 * i, k == 0);
      }
      if (t >= 120) draw_counting(gl, k == 0 ? 0x8c : 0x25b, 0x22, p.total, 7, t - 120, k == 0);
    }
    gl.pop();
    if (t > 210 && t < 416) {
      gl.push();
      gl.color(1, 1, 1, 0.5f);
      int layer;
      if (mode_ == kBattle) {
        const auto ps = static_cast<unsigned>(p.score), os = static_cast<unsigned>(o.score);
        const bool win = k == 0 ? (p.max_combo > o.max_combo || (p.max_combo == o.max_combo && ps >= os))
                                : (o.max_combo < p.max_combo || (o.max_combo == p.max_combo && os < ps));
        layer = win ? 42 : 43;
      } else if (p.ratio >= 1.0f && p.counts[4] == 0) {
        layer = 44;
      } else if (p.ratio >= 0.9f) {
        layer = 45;
      } else if (p.ratio >= 0.8f) {
        layer = 46;
      } else if (p.ratio >= 0.7f) {
        layer = 47;
      } else if (p.ratio >= 0.6f) {
        layer = 48;
      } else {
        layer = 49;
      }
      draw_layer(gl, bga83_, t - 210 + (k == 0 ? 0x41a : 0x50a), layer);
      gl.pop();
    }
  };
  if ((players_ & 1) != 0) player(0);
  if ((players_ & 2) != 0) player(1);
  if (t >= 420) draw_layer(gl, bga83_, stage_clear_ ? t + 0xc1 : t + 0x175, stage_clear_ ? 29 : 27);
  if (t >= 60 && t <= 180 && t % 5 == 0) host_.play_sound(8, 1, false);
  if (t == 218) host_.play_sound(9, 2, false);
  ++frame_count_;
  if (config_.game_mode == 1) {
    if (frame_count_ <= 360 || frame_count_ >= 6000 || results_t_ > 360) ++results_t_;
    if ((players_ & 1) != 0 && (pressed_ & input::kCenter) != 0) ++results_t_;
    if ((players_ & 2) != 0 && (pressed_ & (input::kCenter << input::kPlayer2Shift)) != 0) ++results_t_;
  } else {
    ++results_t_;
  }
  if (results_t_ == 223 && (players_ & play::kBattle) == 0) {
    const auto over = [&](float r) { return p_[0].ratio >= r || p_[1].ratio >= r; };
    const int voice = over(0.9f) ? 23 : over(0.8f) ? 24 : over(0.7f) ? 25 : over(0.6f) ? 26 : 27;
    host_.play_sound(voice, 6, false);
  }
  if (results_t_ > 600) {
    state_ = 26;
    stage_end();
    gl.color(1, 1, 1);
  }
}

void Machine::stage_end() {
  // The stage's ratios kept, the stop; without the clear, the game over; with it, the
  // next stage's picture (EVENT: one song a credit). PREX 3 names LT01.DAT for the 2nd stage
  // too (kept: its LT02.DAT is never shown); the extra stage needs 0.9 in the three stages
  // from either player (compared as doubles: a ratio of exactly 0.9f, a hair under, misses).
  host_.stop_track();
  if ((players_ & 1) != 0 && stage_ < 4) stage_ratio_[stage_][0] = p_[0].ratio;
  if ((players_ & 2) != 0 && stage_ < 4) stage_ratio_[stage_][1] = p_[1].ratio;
  frame_count_ = 0;
  game_stop();
  set_bga_fade(1, 1);  // (and the colour white: its callers)
  if (!stage_clear_) {
    state_ = 23;
    return;
  }
  const auto next = [&](const char* picture) {
    load_bga(picture_, picture);
    state_ = 13;
    ++stage_;
  };
  switch (stage_) {
    case 0:
      if (config_.game_mode == 1) {
        state_ = 0;
      } else {
        next("lt01");
      }
      break;
    case 1: next("lt01"); break;
    case 2: {
      const auto all = [&](int k) {
        return static_cast<double>(stage_ratio_[0][k]) >= 0.9 && static_cast<double>(stage_ratio_[1][k]) >= 0.9 &&
               static_cast<double>(stage_ratio_[2][k]) >= 0.9;
      };
      if (all(0) || all(1)) {
        next("lt03");
      } else {
        state_ = 23;
      }
      break;
    }
    case 3: state_ = 23; break;
    default: break;  // (stays: the program has no case for it)
  }
}

}  // namespace piu
