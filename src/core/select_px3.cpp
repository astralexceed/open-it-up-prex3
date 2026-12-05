// PREX 3's song selection (states 27 to 30 of PIU.EXE), on
// 099.DAT's layers: the modes' wheel at the top, five jackets of 90.DAT (two songs a card),
// the level's stars, the 60 s countdown and the codes.
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/machine.h"

namespace piu {

namespace {

// 90.DAT's CD01.TGA ... CD45.TGA: the songs of each card's top and bottom halves.
// CD43 to CD45 hold the jackets of the songs PREX 3 dropped (822, 824, 825), which have no
// chart nor audio on the disc.
constexpr int kCardSongs[45][2] = {
    {108, 109}, {112, 205}, {212, 301}, {312, 318}, {320, 321}, {401, 402}, {403, 404}, {405, 413}, {503, 505},
    {508, 516}, {701, 703}, {704, 705}, {707, 711}, {712, 714}, {719, 720}, {721, 722}, {730, 733}, {734, 735},
    {736, 801}, {802, 803}, {804, 805}, {806, 807}, {808, 809}, {810, 811}, {812, 813}, {814, 815}, {816, 817},
    {818, 819}, {820, 911}, {916, 921}, {101, 104}, {202, 203}, {204, 212}, {302, 303}, {305, 306}, {310, 311},
    {312, 414}, {501, 504}, {507, 517}, {902, 906}, {913, 915}, {922, 102}, {821, 822}, {823, 824}, {825, 826}};

// The modes' wheel (taken from the program, which spells every case out, with its slips):
// the layers of 099.DAT left, centre and right at frames 60, 120 and 180, by [two players][mode].
// Layers: 31 NORMAL, 32 HARD, 30 CRAZY, 27 HALFDOUBLE, 28 DOUBLE, 8 NIGHTMARE, 29 BATTLE.
constexpr int kWheelStatic[2][7][3] = {
    {{8, 31, 32}, {31, 32, 30}, {32, 30, 27}, {30, 27, 28}, {27, 28, 8}, {28, 8, 31}, {30, 29, 31}},
    {{29, 31, 32}, {31, 32, 30}, {32, 30, 29}, {30, 27, 28}, {27, 28, 8}, {28, 8, 31}, {30, 29, 31}},
};
// While it turns (60 frames): four layers and their first frames, by [two players][mode][the
// mode before]; layer 0 is none (a change that cannot happen draws nothing).
constexpr int kWheelMove[2][7][7][4][2] = {
    {
        {{}, {{8, 0}, {31, 60}, {32, 120}, {30, 180}}, {}, {}, {}, {{28, 420}, {8, 360}, {31, 300}, {32, 240}}, {{30, 420}, {29, 360}, {31, 300}, {32, 240}}},
        {{{8, 420}, {31, 360}, {32, 300}, {30, 240}}, {}, {{31, 0}, {32, 60}, {30, 120}, {27, 180}}, {}, {}, {}, {}},
        {{}, {{31, 420}, {32, 360}, {30, 300}, {27, 240}}, {}, {{32, 0}, {30, 60}, {27, 120}, {8, 180}}, {}, {}, {{32, 0}, {30, 60}, {29, 120}, {31, 180}}},
        {{}, {}, {{32, 420}, {30, 360}, {27, 300}, {28, 240}}, {}, {{30, 0}, {27, 60}, {28, 120}, {8, 180}}, {}, {}},
        {{}, {}, {}, {{30, 420}, {27, 360}, {28, 300}, {8, 240}}, {}, {{27, 0}, {28, 60}, {8, 120}, {31, 180}}, {}},
        {{{28, 0}, {8, 60}, {31, 120}, {32, 180}}, {}, {}, {}, {{27, 420}, {28, 360}, {8, 300}, {31, 240}}, {}, {}},
        {{{30, 0}, {29, 60}, {31, 120}, {32, 180}}, {}, {{32, 420}, {30, 360}, {29, 300}, {31, 240}}, {}, {}, {}, {}},
    },
    {
        {{}, {{29, 0}, {31, 60}, {32, 120}, {30, 180}}, {}, {}, {}, {{28, 420}, {8, 360}, {31, 300}, {32, 240}}, {{30, 420}, {29, 360}, {31, 300}, {32, 240}}},
        {{{29, 420}, {31, 360}, {32, 300}, {30, 240}}, {}, {{31, 0}, {32, 60}, {30, 120}, {29, 180}}, {}, {}, {}, {}},
        {{}, {{31, 420}, {32, 360}, {30, 300}, {29, 240}}, {}, {{32, 0}, {30, 60}, {27, 120}, {8, 180}}, {}, {}, {{32, 0}, {30, 60}, {29, 120}, {31, 180}}},
        {{}, {}, {{32, 420}, {30, 360}, {27, 300}, {28, 240}}, {}, {{30, 0}, {27, 60}, {28, 120}, {8, 180}}, {}, {}},
        {{}, {}, {}, {{30, 420}, {27, 360}, {28, 300}, {8, 240}}, {}, {{27, 0}, {28, 60}, {8, 120}, {31, 180}}, {}},
        {{{28, 0}, {8, 60}, {31, 120}, {32, 180}}, {}, {}, {}, {{27, 420}, {28, 360}, {8, 300}, {31, 240}}, {}, {}},
        {{{30, 0}, {29, 60}, {31, 120}, {32, 180}}, {}, {{32, 420}, {30, 360}, {29, 300}, {31, 240}}, {}, {}, {}, {}},
    },
};

// The codes: the last 9, 5 and 6 panels (1 DL, 2 DR, 4 C,
// 8 UL, 16 UR).
constexpr std::uint8_t kCodes9[5][9] = {{8, 16, 8, 16, 8, 16, 8, 16, 4},
                                        {2, 1, 16, 8, 2, 1, 16, 8, 4},
                                        {8, 16, 8, 16, 1, 2, 1, 2, 4},
                                        {8, 1, 16, 2, 2, 8, 16, 1, 4},
                                        {2, 1, 16, 8, 2, 16, 1, 8, 4}};
constexpr std::uint8_t kCodes5[2][5] = {{8, 16, 8, 16, 4}, {8, 16, 1, 2, 4}};
constexpr std::uint8_t kCode6[6] = {1, 2, 1, 2, 1, 2};

// The program's frames of the wheel: 0, 60, ..., 420.
constexpr int kWheelFrame[8] = {0, 60, 120, 180, 240, 300, 360, 420};

// The arrows' layers of 099.DAT (37 to 48): the four corners' marks, arrows and glows, and
// the highlight each corner gets (7 UL, 9 UR, 1 DL, 3 DR).
constexpr int kArrowLayers[4][3] = {{37, 41, 45}, {38, 42, 46}, {39, 43, 47}, {40, 44, 48}};
constexpr int kArrowLit[4] = {7, 9, 1, 3};

float f32(double v) { return static_cast<float>(v); }

}  // namespace

// ---- Helpers.

int Machine::sel_wrap(int i) const {
  // One turn at most each way (an index further out stays out).
  const int n = static_cast<int>(list_songs_.size());
  if (i < 0) i += n;
  if (i >= n) i -= n;
  return i;
}

int Machine::sel_song(int i) const {
  const int k = sel_wrap(i);
  if (k < 0 || k >= static_cast<int>(list_songs_.size())) return 0;
  return list_songs_[static_cast<std::size_t>(k)].id;
}

int Machine::sel_level(int i) const {
  const int k = sel_wrap(i);
  if (k < 0 || k >= static_cast<int>(list_songs_.size())) return 0;
  return list_songs_[static_cast<std::size_t>(k)].level;
}

int Machine::sel_current() const { return sel_idx_[list_ & 7]; }

void Machine::sel_layer(Gl2D& gl, int t, int layer) { draw_layer(gl, select_bga_, t, layer); }

void Machine::sel_sound(int a, int b) { host_.play_sound(a, b, false); }

void Machine::sel_stop_music() { host_.stop_track(); }

void Machine::sel_preview(int song) { host_.play_preview(song); }

void Machine::draw_card(Gl2D& gl, int song) {
  // The song's half of its card, 260x192 about the origin.
  for (int c = 0; c < 45; ++c) {
    for (int k = 0; k < 2; ++k) {
      if (kCardSongs[c][k] != song) continue;
      if (!cd_tex_[c].valid()) continue;
      const float v = f32(static_cast<float>(k * 128) * 0.00390625f);
      const float v1 = f32(static_cast<double>(v) + 0.5);
      gl.tile(cd_tex_[c].id, cd_tex_[c].width, cd_tex_[c].height, {-130, -96, 0, v1}, {130, -96, 1, v1}, {130, 96, 1, v},
              {-130, 96, 0, v});
    }
  }
}

void Machine::draw_sel_digit(Gl2D& gl, int x, int y, int d) {
  // A digit of font.tga (36x39; eight to a row from v = 0.285).
  if (!ui_.font.valid()) return;
  const float u0 = static_cast<float>(d % 8) * 0.125f;
  const float v0 = static_cast<float>(d / 8) * 0.12109375f + 0.28515625f;
  const float u1 = u0 + 0.125f, v1 = v0 + 0.12109375f;
  const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
  gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, fy + 39, u0, v0}, {fx, fy, u0, v1}, {fx + 36, fy, u1, v1},
          {fx + 36, fy + 39, u1, v0});
}

void Machine::draw_sel_timer(Gl2D& gl, int value) {
  // Two digits, the units at (345, 445) and the tens 24 to their left.
  int x = 0x159;
  for (int i = 0; i < 2; ++i) {
    draw_sel_digit(gl, x, 0x1bd, value % 10);
    value /= 10;
    x -= 24;
  }
}

void Machine::draw_sel_stars(Gl2D& gl, int level) {
  // At (320, -385): from 4 left of x, the level's marks alternately left (-15 a
  // step) and right; difflcul.spr, or in NIGHTMARE diffnigh.spr's two frames rocking about
  // (22, 460).
  const int x = 320, y = -385;
  gl.push();
  gl.translate(static_cast<float>(static_cast<double>(x) + -4.0), static_cast<float>(y));
  gl.translate(level % 2 != 0 ? -15.0f : -30.0f, 0);
  for (int i = 0; i < level; ++i) {
    gl.push();
    if (i % 2 == 0) {
      gl.translate(static_cast<float>(-i) * 15.0f, 0);
    } else {
      gl.translate(static_cast<float>(i) * 15.0f + 15.0f, 0);
    }
    if (mode_ == kNightmare) {
      const int w = sel_r_ % 30;
      const int swing = (w > 15 ? 30 - w : w) * 2;
      gl.translate(22, 460);
      gl.rotate(static_cast<float>(swing) + -30.0f);
      gl.translate(-22, -460);
      // An "ani" sprite of two frames: piece trunc(2 * t), t = the frame.
      const int frame = sel_r_ / 6 % 2;
      int piece = 2 * frame;
      if (piece >= static_cast<int>(diff_night_.pieces.size())) piece = static_cast<int>(diff_night_.pieces.size()) - 1;
      draw_spr(gl, diff_night_, piece);
    } else {
      draw_spr(gl, diff_level_, -1);
    }
    gl.pop();
  }
  gl.pop();
}

void Machine::draw_spr_up(Gl2D& gl, const Spr& spr, int piece) {
  // A .spr in the program's own coordinates (y up), its pieces from the last.
  for (std::size_t j = spr.pieces.size(); j-- > 0;) {
    if (piece >= 0 && static_cast<int>(j) != piece) continue;
    draw_spr_piece_up(gl, spr.pieces[j]);
  }
}

void Machine::sel_build_list() {
  // The available songs of the list.
  build_list();
}

int Machine::battle_list() const {
  // BATTLE plays HARD's list on the first two stages and CRAZY's after.
  switch (stage_) {
    case 0:
    case 1: return kListHard;
    case 2:
    case 3: return kListCrazy;
    default: return kListNormal;
  }
}

void Machine::sel_set_mode(int mode, int list) {
  // The mode, its bit in the players' word (0xf00f keeps the players and the flags) and its
  // list.
  mode_ = mode;
  players_ &= 0xfffff00fu;
  switch (mode) {
    case kNormal: players_ |= play::kNormal; break;
    case kHard: players_ |= play::kHard; break;
    case kCrazy: players_ |= play::kCrazy; break;
    case kHalfDouble: players_ |= play::kHalfDouble; break;
    case kDouble: players_ |= play::kDouble; break;
    case kNightmare: players_ |= play::kNightmare; break;
    case kBattle: players_ |= play::kBattle; break;
    default: break;
  }
  list_ = list;
}

// ---- The wheel and the cards.

void Machine::draw_sel_wheel(Gl2D& gl, int t) {
  // The modes' wheel: still (t >= 60) or turning from the mode before (t < 60).
  if (mode_ < 0 || mode_ > 6) return;
  const int both = (players_ & 3) == 3 ? 1 : 0;
  if (t >= 60) {
    for (int k = 0; k < 3; ++k) sel_layer(gl, kWheelFrame[k + 1], kWheelStatic[both][mode_][k]);
    return;
  }
  if (sel_prev_mode_ < 0 || sel_prev_mode_ > 6) return;
  for (const auto& e : kWheelMove[both][mode_][sel_prev_mode_]) {
    if (e[0] != 0) sel_layer(gl, e[1] + t, e[0]);
  }
}

void Machine::draw_sel_intro_cards(Gl2D& gl, int s) {
  // The five cards slide in from the right, 106 a frame, one after the other (the
  // outer ones half seen and at 0.65, the next ones at 0.8), each with its frame of 099.DAT.
  const int c = s > 40 ? 40 : s;
  const int at = sel_current();
  struct Card {
    int from;       // the frame it starts on (c - from)
    int done;       // after which it stays
    float x, y, k;  // where it ends, its scale (0 for none)
    float alpha;
    int offset;     // its song from the marked one
    int layer;
    bool int_x;     // the program adds the end's x as an integer
  };
  static constexpr Card kCards[5] = {{0, 6, -175, 10, 0.65f, 0.5f, -2, 11, false},
                                     {24, 30, 175, 10, 0.65f, 0.5f, 2, 14, true},
                                     {6, 12, -110, 5, 0.8f, 1.0f, -1, 17, false},
                                     {18, 24, 110, 5, 0.8f, 1.0f, 1, 20, false},
                                     {12, 18, 0, 0, 0.0f, 1.0f, 0, 23, false}};
  for (const Card& card : kCards) {
    const bool still = c > card.done;
    const int slide = 640 - (c - card.from) * 106;
    gl.push();
    gl.color(1, 1, 1, card.alpha);
    gl.push();
    gl.translate(321, 217);
    if (card.k == 0.0f) {
      gl.translate(still ? 0.0f : static_cast<float>(slide), 0);
    } else if (still) {
      gl.translate(card.x, card.y);
    } else if (card.int_x) {
      gl.translate(static_cast<float>(slide + static_cast<int>(card.x)), card.y);
    } else {
      gl.translate(f32(static_cast<double>(static_cast<float>(slide)) + static_cast<double>(card.x)), card.y);
    }
    if (card.k != 0.0f) gl.scale(card.k, card.k);
    draw_card(gl, sel_song(at + card.offset));
    gl.pop();
    gl.translate(still ? 0.0f : static_cast<float>(slide), 0);
    sel_layer(gl, 0, card.layer);
    gl.pop();
  }
}

void Machine::draw_sel_cards(Gl2D& gl, int dir) {
  // The cards in place, sliding for 20 frames after a move (dir 1 to the next song, 2
  // to the previous; a = the slide's 1.2 a frame up to 20, s = its frames up to 16), with the
  // frames of 099.DAT's layer 11 and the marked card's (layer 24) once still. Picked, the
  // marked card is 1.1 about the screen's centre.
  float s = 0, a = 0;
  int k = 0;
  if (sel_r_ <= 20) {
    if (dir == 1 || dir == 2) {
      s = static_cast<float>(sel_r_);
      a = f32(static_cast<double>(sel_r_) * 1.2);
      k = dir == 1 ? -1 : 1;
    }
    if (sel_chosen_ != 0) {
      a = 0;
      k = 0;
    }
    if (a > 20.0f) a = 20.0f;
    if (s > 16.0f) s = 16.0f;
  }
  const int at = sel_current();
  const double ad = a;
  const auto card = [&](float alpha, float x, float y, float scale, int song, int frame) {
    gl.push();
    gl.push();
    gl.translate(321, 217);
    gl.color(1, 1, 1, alpha);
    gl.translate(x, y);
    gl.scale(scale, scale);
    draw_card(gl, sel_song(song));
    gl.pop();
    sel_layer(gl, frame, 11);
    gl.pop();
  };
  const auto frame_of = [&](float base) {
    return static_cast<int>(std::trunc(static_cast<double>(static_cast<float>(k) * s) + static_cast<double>(base)));
  };
  gl.push();
  gl.identity();
  if (dir == 2) {
    card(f32(ad * 0.025), f32(ad * 3.0 + -235.0), 10, f32(ad * 0.0075 + 0.5), at + k - 3,
         static_cast<int>(std::trunc(static_cast<double>(s) + 540.0)));
  }
  if (dir == 1) {
    card(f32(ad * 0.025), f32(235.0 - ad * 3.0), 10, f32(ad * 0.0075 + 0.5), at + k + 3,
         static_cast<int>(std::trunc(636.0 - static_cast<double>(s))));
  }
  if (dir == 1) {
    card(f32(0.5 - ad * 0.025), f32(-175.0 - ad * 3.0), 10, f32(0.65 - ad * 0.0075), at + k - 2, frame_of(556));
  } else {
    card(f32(ad * 0.025 + 0.5), f32(ad * 3.25 + -175.0), f32(10.0 - ad * 0.25), f32(ad * 0.0075 + 0.65), at + k - 2,
         frame_of(556));
  }
  if (dir == 1) {
    card(f32(ad * 0.025 + 0.5), f32(175.0 - ad * 3.25), f32(10.0 - ad * 0.25), f32(ad * 0.0075 + 0.65), at + k + 2,
         frame_of(620));
  } else {
    card(f32(0.5 - ad * 0.025), f32(ad * 3.0 + 175.0), 10, f32(0.65 - ad * 0.0075), at + k + 2, frame_of(620));
  }
  if (dir == 1) {
    card(f32(1.0 - ad * 0.025), f32(-110.0 - ad * 3.25), f32(ad * 0.25 + 5.0), f32(0.8 - ad * 0.0075), at + k - 1,
         frame_of(572));
  } else {
    card(1.0f, f32(ad * 5.5 + -110.0), f32(5.0 - ad * 0.25), f32(ad * 0.01 + 0.8), at + k - 1, frame_of(572));
  }
  if (dir == 1) {
    card(1.0f, f32(110.0 - ad * 5.5), f32(5.0 - ad * 0.25), f32(ad * 0.01 + 0.8), at + k + 1, frame_of(604));
  } else {
    card(f32(1.0 - ad * 0.025), f32(ad * 3.25 + 110.0), f32(ad * 0.25 + 5.0), f32(0.8 - ad * 0.0075), at + k + 1,
         frame_of(604));
  }
  // The marked card.
  gl.color(1, 1, 1, 1);
  gl.push();
  gl.push();
  gl.translate(321, 217);
  gl.translate(f32(ad * 5.5 * static_cast<double>(k)), f32(ad * 0.25));
  if (sel_chosen_ != 0) {
    gl.scale(1.1f, 1.1f);
  } else {
    const float sc = f32(1.0 - ad * 0.01);
    gl.scale(sc, sc);
  }
  draw_card(gl, sel_song(at + k));
  gl.pop();
  if (sel_chosen_ != 0) {
    gl.translate(320, 240);
    gl.scale(1.1f, 1.1f);
    gl.translate(-320, -240);
  }
  const float ks = static_cast<float>(k) * s;
  sel_layer(gl, static_cast<int>(std::trunc(static_cast<double>(ks) + 588.0)), 11);
  gl.pop();
  // Past half the slide, the card coming in from the side.
  if (a > 10.0f) {
    gl.push();
    gl.push();
    gl.translate(321, 217);
    gl.color(1, 1, 1, f32((static_cast<double>(a) + -10.0) / 10.0));
    if (dir == 1) {
      gl.translate(f32(110.0 - ad * 5.5), f32(5.0 - ad * 0.25));
    } else {
      gl.translate(f32(ad * 5.5 + -110.0), f32(5.0 - ad * 0.25));
    }
    const float sc = f32(ad * 0.01 + 0.8);
    gl.scale(sc, sc);
    draw_card(gl, sel_song(dir == 1 ? at + k + dir : at + k - 1));
    gl.pop();
    sel_layer(gl, static_cast<int>(std::trunc(static_cast<double>(ks) + (dir == 1 ? 604.0 : 572.0))), 11);
    gl.pop();
  }
  gl.pop();
  if (a == 0.0f) {
    gl.push();
    if (sel_chosen_ != 0) {
      gl.translate(320, 240);
      gl.scale(1.1f, 1.1f);
      gl.translate(-320, -240);
    }
    sel_layer(gl, sel_r_ % 55, 24);
    gl.pop();
  }
  if (sel_r_ > 20) {
    gl.color(1, 1, 1, 1);
    draw_sel_stars(gl, sel_level(at + k));
  }
}

// ---- Join and codes.

void Machine::sel_join() {
  // A player who is not in joins with his centre (paying a credit); in HALFDOUBLE,
  // DOUBLE or NIGHTMARE that makes it BATTLE, from its first song. In EVENT the word gets
  // 0x1000.
  if (!has_credit()) return;
  for (int p = 0; p < 2; ++p) {
    const std::uint32_t bit = 1u << p;
    if ((players_ & bit) != 0) continue;
    if ((pressed_ & (input::kCenter << (p * input::kPlayer2Shift))) == 0) continue;
    if (mode_ == kDouble || mode_ == kHalfDouble || mode_ == kNightmare) {
      players_ = (players_ & 0xfffff00fu) | play::kBattle;
      sel_prev_mode_ = kCrazy;
      mode_ = kBattle;
      list_ = battle_list();
      sel_build_list();
      sel_idx_[list_ & 7] = 0;
      sel_s_ = 0;
    }
    sel_sound(3, 2);
    spend_credit();
    players_ |= bit;
    if (config_.game_mode == 1) players_ |= 0x1000;
  }
}

void Machine::sel_codes() {
  // Each panel goes into the player's last 9, 5 and 6, then the program looks for the
  // codes (sound 2/1 if anything changed); every frame with a press sounds 3/2.
  static constexpr std::uint32_t kOrder[5] = {1, 2, 4, 8, 16};
  for (int p = 0; p < 2; ++p) {
    if ((players_ & (1u << p)) == 0) continue;
    const std::uint32_t pad = pressed_ >> (p * input::kPlayer2Shift) & 0x1f;
    for (const std::uint32_t b : kOrder) {
      if ((pad & b) == 0) continue;
      std::memmove(code9_[p], code9_[p] + 1, 8);
      code9_[p][8] = static_cast<std::uint8_t>(b);
      std::memmove(code5_[p], code5_[p] + 1, 4);
      code5_[p][4] = static_cast<std::uint8_t>(b);
      std::memmove(code6_[p], code6_[p] + 1, 5);
      code6_[p][5] = static_cast<std::uint8_t>(b);
    }
  }
  for (int p = 0; p < 2; ++p) {
    if ((pressed_ >> (p * input::kPlayer2Shift) & 0x1f) == 0) continue;
    const std::uint32_t players_before = players_, mods_before = mods_[p];
    std::uint32_t& m = mods_[p];
    const auto clear = [&]() {
      std::memset(code9_[p], 0, sizeof code9_[p]);
      std::memset(code5_[p], 0, sizeof code5_[p]);
      std::memset(code6_[p], 0, sizeof code6_[p]);
    };
    for (int c = 0; c < 5; ++c) {
      if (std::memcmp(code9_[p], kCodes9[c], 9) != 0) continue;
      switch (c) {
        case 0: m = (m & ~0xeu) ^ 0x200u; break;               // random speed
        case 1: m ^= 0x20u; break;                             // mirror
        case 2:                                                // random (not in DIVISION)
          if (mode_ != kDivision) m = (m & ~0x100u) ^ 0x40u;
          break;
        case 3: m ^= 0x400u; break;                            // PREX 3: no HUD
        case 4: m = (m & 0xfffffdf1u) ^ 0x800u; break;          // PREX 3: changing speed
        default: break;
      }
      clear();
      break;
    }
    for (int c = 0; c < 2; ++c) {
      if (std::memcmp(code5_[p], kCodes5[c], 5) != 0) continue;
      if (c == 0) {
        // x1 -> x2 -> x3 -> x4 -> random speed -> x1.
        const std::uint32_t was = m;
        std::uint32_t n = m & 0xfffffdf1u;
        if ((was & 0x200u) == 0) {
          if ((was & 8) != 0) {
            n ^= 0x200u;
          } else if ((was & 4) != 0) {
            n ^= 8u;
          } else if ((was & 2) != 0) {
            n ^= 4u;
          } else {
            n ^= 2u;
          }
        }
        m = n;
      } else if ((m & 0x10u) != 0) {
        m = (m & 0xfffffeefu) ^ 0x80u;  // VANISH -> hidden
      } else {
        m = (m & ~0x100u) ^ 0x10u;
      }
      clear();
    }
    if (std::memcmp(code6_[p], kCode6, 6) == 0) {
      players_ &= 0xfffu;
      m = 0;
      clear();
    }
    if (players_ != players_before || m != mods_before) sel_sound(2, 1);
    sel_sound(3, 2);
  }
}

// ---- States 27 to 30.

void Machine::select_load(Gl2D& gl) {
  // On the first stage every list starts at its first song, the mode is NORMAL and
  // every song is available again.
  sel_t_ = sel_r_ = sel_s_ = sel_c_ = 0;
  sel_arrow_ = 0;
  sel_chosen_ = 0;
  sel_preview_ = 0;
  sel_timer_ = 0;
  sel_last_timer_ = 0;
  sel_dir_ = 0;
  if (stage_ == 0) {
    for (int i = 0; i < 7; ++i) sel_idx_[i] = 0;
    mode_ = kNormal;
    available_.assign(stage_cfg_.songs.size(), 1);
  }
  sel_stop_music();
  if (!select_bga_.bga) load_bga(select_bga_, "099");
  if (diff_level_.pieces.empty()) load_spr(diff_level_, "difflcul", "099");
  if (diff_night_.pieces.empty()) load_spr(diff_night_, "diffnigh", "099");
  players_ = (players_ & 0xfffff00fu) | play::kNormal;
  for (int p = 0; p < 2; ++p) {
    std::memset(code9_[p], 0, sizeof code9_[p]);
    std::memset(code5_[p], 0, sizeof code5_[p]);
    std::memset(code6_[p], 0, sizeof code6_[p]);
  }
  for (int c = 0; c < 45; ++c) {
    if (cd_tex_[c].valid()) continue;
    char name[24];
    std::snprintf(name, sizeof name, "png/90/cd%02d", c + 1);
    cd_tex_[c] = host_.texture(name);
  }
  switch (mode_) {
    case kNormal: list_ = kListNormal; break;
    case kHard: list_ = kListHard; break;
    case kDouble: list_ = kListDouble; break;
    case kHalfDouble: list_ = kListHalfDouble; break;
    case kDivision: list_ = kListDivision; break;
    case kCrazy: list_ = kListCrazy; break;
    case kNightmare: list_ = kListNightmare; break;
    case kBattle: list_ = battle_list(); break;
    default: break;
  }
  sel_build_list();
  state_ = 28;
  select_intro(gl);
}

void Machine::draw_sel_arrows(Gl2D& gl) {
  // The four corners: lit (frame r % 17 + 495) the one just pressed, else frame
  // t % 55 + 60.
  const int idle = sel_t_ % 55 + 60, lit = sel_r_ % 17 + 495;
  for (int c = 0; c < 4; ++c) {
    const int t = sel_arrow_ == kArrowLit[c] ? lit : idle;
    for (const int layer : kArrowLayers[c]) sel_layer(gl, t, layer);
  }
}

void Machine::select_intro(Gl2D& gl) {
  // 80 frames.
  if ((pressed_ & input::kTest) != 0) {
    select_run();
    state_ = 17;
    return;
  }
  sel_layer(gl, sel_t_ % 60, 0);
  sel_layer(gl, 0, 26);
  sel_layer(gl, 0, 36);
  if (sel_t_ > 0 || stage_ == 0) {
    gl.set_blend(0);
    set_bga_fade(1, 1);
    gl.color(1, 1, 1, 1);
    if (mode_ >= 0 && mode_ <= 6) {
      const int both = (players_ & 3) == 3 ? 1 : 0;
      for (int k = 0; k < 3; ++k) sel_layer(gl, kWheelFrame[k + 1], kWheelStatic[both][mode_][k]);
    }
    draw_sel_intro_cards(gl, sel_s_);
    static constexpr int kIntroArrows[12] = {37, 41, 45, 38, 42, 46, 39, 43, 47, 40, 44, 48};
    for (const int layer : kIntroArrows) sel_layer(gl, sel_t_, layer);
    draw_mods(gl);
    gl.color(1, 1, 1, 1);
    draw_hud(gl);
    sel_join();
    sel_codes();
    // The countdown shows 60 after 20 frames, numbers at random before.
    draw_sel_timer(gl, sel_t_ > 20 ? 60 : static_cast<int>(random_.next() % 60));
  }
  if (sel_t_ >= 80) {
    sel_s_ = 80;
    sel_clock_ = 0;
    sel_r_ = 80;
    state_ = 29;
    return;
  }
  ++sel_t_;
  ++sel_s_;
  ++sel_c_;
}

void Machine::select_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    select_run();
    state_ = 17;
    return;
  }
  sel_timer_ = 60 - static_cast<int>(sel_clock_ / 240u);
  if (sel_timer_ != sel_last_timer_ && sel_timer_ <= 10) {
    sel_sound(15, 4);
    sel_last_timer_ = sel_timer_;
  }
  sel_layer(gl, sel_t_ % 60, 0);
  sel_layer(gl, 0, 26);
  sel_layer(gl, 0, 36);
  if (sel_s_ < 60) {
    draw_sel_intro_cards(gl, sel_s_);
    draw_sel_wheel(gl, sel_s_);
  } else {
    draw_sel_wheel(gl, sel_s_);
    draw_sel_cards(gl, sel_dir_);
  }
  if (sel_r_ >= 18) sel_arrow_ = 0;
  if (sel_r_ > 21) sel_dir_ = 0;
  draw_sel_arrows(gl);
  gl.color(1, 1, 1, 1);
  const std::uint32_t p1 = (players_ & 1) != 0 ? 0xffu : 0u, p2 = (players_ & 2) != 0 ? 0xff00u : 0u;
  const std::uint32_t mine_new = pressed_ & (p1 | p2), mine_held = held_ & (p1 | p2);
  const auto pressed_any = [&](std::uint32_t b) { return (mine_new & (b | b << input::kPlayer2Shift)) != 0; };
  const auto held_any = [&](std::uint32_t b) { return (mine_held & (b | b << input::kPlayer2Shift)) != 0; };
  const auto stop_preview = [&]() {
    if (sel_preview_ != 0) sel_stop_music();
    sel_chosen_ = 0;
    sel_preview_ = 0;
  };
  const auto changed_mode = [&](int arrow) {
    sel_arrow_ = arrow;
    sel_s_ = 0;
    sel_r_ = 0;
    sel_dir_ = 0;
    sel_build_list();
  };
  const bool both = (players_ & 3) == 3;
  // UR: the next mode.
  if (pressed_any(input::kUpRight) || (held_any(input::kUpRight) && sel_r_ > 40)) {
    stop_preview();
    sel_sound(3, 2);
    sel_prev_mode_ = mode_;
    switch (mode_) {
      case kNormal: sel_set_mode(kHard, kListHard); break;
      case kHard: sel_set_mode(kCrazy, kListCrazy); break;
      case kCrazy:
        if (both) {
          sel_set_mode(kBattle, 0);
          list_ = battle_list();
        } else {
          sel_set_mode(kHalfDouble, kListHalfDouble);
        }
        break;
      case kHalfDouble: sel_set_mode(kDouble, kListDouble); break;
      case kDouble: sel_set_mode(kNightmare, kListNightmare); break;
      case kNightmare:
      case kBattle: sel_set_mode(kNormal, kListNormal); break;
      default: break;
    }
    changed_mode(9);
  }
  // UL: the mode before.
  if (pressed_any(input::kUpLeft) || (held_any(input::kUpLeft) && sel_r_ > 40)) {
    stop_preview();
    sel_sound(3, 2);
    sel_prev_mode_ = mode_;
    switch (mode_) {
      case kNormal:
        if (both) {
          sel_set_mode(kBattle, 0);
          list_ = battle_list();
        } else {
          sel_set_mode(kNightmare, kListNightmare);
        }
        break;
      case kHard: sel_set_mode(kNormal, kListNormal); break;
      case kCrazy: sel_set_mode(kHard, kListHard); break;
      case kNightmare: sel_set_mode(kDouble, kListDouble); break;
      case kDouble: sel_set_mode(kHalfDouble, kListHalfDouble); break;
      case kHalfDouble:
      case kBattle: sel_set_mode(kCrazy, kListCrazy); break;
      default: break;
    }
    changed_mode(7);
  }
  const int song = sel_song(sel_current());
  // The preview: with the centre, or by itself once still for 40 frames.
  if (sel_preview_ == 0 && (pressed_any(input::kCenter) || (sel_r_ > 40 && sel_s_ > 80))) {
    sel_preview_ = 1;
    sel_stop_music();
    sel_preview(song);
  }
  if (pressed_any(input::kCenter)) {
    if (sel_chosen_ != 0) {
      sel_timer_ = 0;  // a second centre starts the song
    } else {
      if (sel_preview_ == 0) {
        sel_stop_music();
        sel_preview(song);
      }
      sel_chosen_ = 1;
      sel_sound(3, 2);
    }
  }
  // DL / DR: the song before / after (held, it repeats).
  for (int side = 0; side < 2; ++side) {
    const std::uint32_t b = side == 0 ? input::kDownLeft : input::kDownRight;
    if (!pressed_any(b) && !held_any(b)) continue;
    if (sel_s_ < 60) sel_s_ = 60;
    if (!(sel_r_ > 20 || (sel_s_ > 80 && sel_r_ > 16))) continue;
    if (sel_dir_ == 0) sel_s_ = 60;
    sel_arrow_ = side == 0 ? 1 : 3;
    sel_r_ = 0;
    sel_dir_ = side == 0 ? 2 : 1;
    stop_preview();
    int& i = sel_idx_[list_ & 7];
    const int n = static_cast<int>(list_songs_.size());
    if (side == 0) {
      i = i == 0 ? n - 1 : i - 1;
    } else if (++i >= n) {
      i = 0;
    }
    if ((pressed_ & (b | b << input::kPlayer2Shift)) != 0) {
      sel_sound(3, 2);
    } else {
      sel_sound(16, 4);
    }
  }
  draw_mods(gl);
  gl.color(1, 1, 1, 1);
  draw_hud(gl);
  sel_join();
  sel_codes();
  draw_sel_timer(gl, sel_timer_);
  if (sel_timer_ <= 0) {
    sel_clock_ = 0;
    sel_t_ = 0;
    sel_r_ = 0;
    sel_stop_music();
    sel_sound(4, 3);
    state_ = 30;
    return;
  }
  sel_r_ += sel_s_ >= 180 && sel_arrow_ != 0 ? 2 : 1;
  ++sel_t_;
  ++sel_s_;
}

void Machine::select_run() {
  // "run %d" with the mode's switch (BATTLE: -h on stages 1-2, -c on 3-4) and the
  // song's title card. With TEST the program leaves the state at 0x10000 (kept).
  if ((pressed_ & input::kTest) != 0) {
    state_ = 0x10000;
    return;
  }
  const int song = sel_song(sel_current());
  // run's switches OR their bit into the players' word (which keeps the selection's).
  std::uint32_t bits = players_;
  int kind = 1;
  switch (mode_) {
    case kHard: bits |= play::kHard; kind = 2; break;
    case kCrazy: bits |= play::kCrazy; kind = 4; break;
    case kHalfDouble: bits |= play::kHalfDouble; kind = 6; break;
    case kDouble: bits |= play::kDouble; kind = 5; break;
    case kNightmare: bits |= play::kNightmare; kind = 3; break;
    case kBattle:
      if (stage_ <= 1) {
        bits |= play::kHard;
        kind = 2;
      } else {
        bits |= play::kCrazy;
        kind = 4;
      }
      break;
    case kDivision: bits |= play::kDivision; kind = 7; break;
    default: bits |= play::kNormal; break;
  }
  if (trace_ != nullptr) {
    static const char* const kFlags[8] = {"-n", "-h", "-c", "-hd", "-d", "-nm", "-h", "-dv"};
    const char* flag = mode_ >= 0 && mode_ < 8 ? kFlags[mode_] : "-n";
    if (mode_ == kBattle) flag = stage_ <= 1 ? "-h" : "-c";
    trace_->push_back("RUN run " + std::to_string(song) + " " + flag);
    if (trace_layers_only_) return;
  }
  char name[16];
  std::snprintf(name, sizeof name, "t%03d", song);
  title_texture_ = host_.texture(std::string("png/title/") + name);
  title_ready_ = title_texture_.valid();
  sel_clock_ = 0;
  if (!run(song, bits, false, kind)) state_ = 0;
}

}  // namespace piu
