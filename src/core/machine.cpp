// The Premiere 2's power on, attract loop, logo, title and help (as PIU.EXE
// does them).

#include "core/machine.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "core/gl2d.h"

namespace piu {
namespace {

constexpr int kSoundStart = 3, kChannelStart = 2;
constexpr int kSoundCredit = 0x15, kSoundCoin = 0, kChannelCoin = 0;
constexpr int kTitleTrack = 82, kHelpTrack = 3;  // PREX 2: 082.AUD, 003.AUD
// arrow541.sp2 and arrow542.sp2 pieces of the counters.
constexpr int kPieceCredit = 18, kPieceLeft = 20, kPieceRight = 21, kPieceSlash = 22, kPieceWait = 17;
constexpr int kPieceEvent = 22, kPieceFreePlay = 23;  // arrow542

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

}  // namespace

Machine::Machine(Host& host) : host_(host) {}

bool Machine::power_on() {
  eeprom_load();
  return start();
}

bool Machine::power_on(const MachineConfig& config) {
  config_ = config;
  return start();
}

bool Machine::start() {
  white_ = host_.upload(0, Pixels{1, 1, 4, {255, 255, 255, 255}});
  if (!ui_.load(host_)) {
    error_ = "missing-ui";
    return false;
  }
  // What is loaded now stays for good, and the program's texture manager finds a texture
  // by its file name alone: any later BGA that names one of these (the help's
  // game-256.tga, say) gets this copy, not its own.
  loading_resident_ = true;
  load_bga(bga00_, "00");
  // The objects of 00.dat.
  if (const std::optional<std::string> text = host_.read_text("spr/00/arrowetc")) {
    arrow_etc_ = load_sp2(host_, "00", *text);
  }
  // The arrows' .SP2 are loaded at power on too (arrow01, arrow02 and arrow03.tga): the
  // help's 03.dat names arrow01 and arrow02 and gets these, not its own older ones.
  for (const Sp2* sp2 : {&ui_.arrow541, &ui_.arrow542, &ui_.arrow543, &ui_.arrow544, &ui_.arrow545, &arrow_etc_}) {
    for (const Sp2Piece& piece : sp2->pieces) {
      if (piece.texture.valid()) resident_textures_.emplace(piece.texture_name, piece.texture);
    }
  }
  load_hud();
  // PREX 2 loads 83.DAT with the song's end, among the textures it frees again: it is
  // not resident (its pictures do not stand in for later BGAs' of the same name).
  loading_resident_ = false;
  if (!load_bga(bga83_, "83")) {
    error_ = "missing-83";
    return false;
  }
  random_.seed(static_cast<std::uint32_t>(std::time(nullptr)));
  if (const std::optional<std::string> cfg = host_.read_text("stage.cfg")) stage_cfg_ = parse_stage_cfg(*cfg);
  // Every song of the table is available.
  available_.assign(stage_cfg_.songs.size(), 1);
  state_ = 1;  // PREX 3 starts with the warning
  return true;
}

Matrix list_matrix(const Gl2D& gl) {
  const std::array<float, 6> m = gl.list_matrix();
  return {m[0], m[1], m[2], m[3], m[4], m[5]};
}

bool Machine::load_bga(LoadedBga& into, const std::string& res) {
  into = LoadedBga{};
  // The screen's BGA: the 3D scene of the one before is freed first. BGA\NNN.DAT is a 3D
  // scene when it is one of F2's containers (holding main.vsl: 901 to 922), else a 2D BGA.
  if (&into == &screen_) {
    std::vector<TextureId> ids = scene_.release_textures();
    scene_ = F2Scene{};
    scene_.reuse_textures(std::move(ids));
  }
  const std::optional<std::string> json = host_.read_text("bga/" + res);
  if (!json) {
    if (&into != &screen_) return false;
    return scene_.load(
        res, [this](const std::string& path) { return host_.read_text(path); },
        [this](const std::string& path) { return host_.pixels(path); },
        [this](TextureId id, const Pixels& image) { return host_.upload(id, image); });
  }
  std::optional<Bga> bga = parse_bga(*json);
  if (!bga) return false;
  bga->container = asset_key(res);
  into.bga = std::make_unique<Bga>(std::move(*bga));
  request_bga_assets(*into.bga, into.assets);
  while (const std::optional<std::string> request = into.assets.next_request()) {
    const std::string key = request->substr(4);
    if (request->compare(0, 4, "tex:") == 0) {
      const std::string stem = key.substr(key.rfind('/') + 1);
      const auto resident = resident_textures_.find(stem);
      const Texture texture = resident != resident_textures_.end() ? resident->second : host_.texture("png/" + key);
      if (texture.valid() && loading_resident_) resident_textures_.emplace(stem, texture);
      if (texture.valid()) {
        into.assets.set_texture(key, texture);
      } else {
        into.assets.mark_texture_missing(key);
      }
    } else if (const std::optional<std::string> text = host_.read_text("spr/" + key)) {
      into.assets.set_sprite(key, *text);
    } else {
      into.assets.mark_sprite_missing(key);
    }
  }
  std::vector<std::string> missing;
  into.player = std::make_unique<BgaPlayer>(*into.bga, into.assets, missing);
  return true;
}

void Machine::load_hud() {
  // The HUD of 00.dat: 01-05.spr (single), w01-w05.spr (DOUBLE and NIGHTMARE),
  // HD01-03 and HD05.SPR (HALFDOUBLE), m01-m05.spr (the stage's sign), arrowf.spr (the
  // receptors' rings) and BATTLE's board.
  char name[32];
  for (int i = 1; i <= 5; ++i) {
    std::snprintf(name, sizeof name, "%02d", i);
    load_spr(hud_[i], name);
    std::snprintf(name, sizeof name, "w%02d", i);
    load_spr(hud_w_[i], name);
    std::snprintf(name, sizeof name, "m%02d", i);
    load_spr(stage_sign_[i], name);
    if (i != 4) {
      std::snprintf(name, sizeof name, "hd%02d", i);
      load_spr(hud_hd_[i], name);
    }
  }
  load_spr(arrowf_, "arrowf");
  combo_texture_ = host_.texture("png/00/dec00");
  if (combo_texture_.valid()) resident_textures_.emplace("dec00", combo_texture_);
  load_spr(battle_[1], "bt_mc01");
  load_spr(battle_[2], "bt_mc02");
}

void Machine::draw_bga(Gl2D& gl, const LoadedBga& bga, int t, float alpha) {
  // The whole BGA at frame t.
  if (trace_ != nullptr) {
    trace_->push_back(std::string("B ") + bga_name(bga) + " " + std::to_string(t < 0 ? 0 : t) + " @" + std::to_string(gl.list().vertices().size()));
    if (trace_layers_only_) return;
  }
  // The song's 3D scene: its frame is the time / 4 (60 a second).
  if (&bga == &screen_ && scene_.loaded()) {
    scene_.draw(gl.list(), t < 0 ? 0 : t);
    return;
  }
  if (!bga.player) return;
  // The brightness and alpha of the BGA fade apply to every BGA drawn.
  if (const std::optional<Color> last =
          bga.player->draw(gl.list(), static_cast<float>(t < 0 ? 0 : t), bga_bright_, alpha * bga_alpha_, list_matrix(gl))) {
    gl.color(*last);
  }
}

const char* Machine::bga_name(const LoadedBga& bga) const {
  return &bga == &picture_ ? "picture" : &bga == &select_bga_ ? "select" : &bga == &bga83_ ? "83" : &bga == &screen_ ? "screen" : "other";
}

void Machine::draw_layer(Gl2D& gl, const LoadedBga& bga, int t, int layer, float alpha) {
  // One layer of a BGA at frame t.
  if (trace_ != nullptr) {
    trace_->push_back(std::string("L ") + bga_name(bga) + " " + std::to_string(t < 0 ? 0 : t) + " " + std::to_string(layer) + " @" +
                      std::to_string(gl.list().vertices().size()));
    if (trace_layers_only_) return;
  }
  if (!bga.player) return;
  // Like the whole BGA, with the fade's brightness and alpha.
  bga.player->draw_layer(gl.list(), layer, static_cast<float>(t < 0 ? 0 : t), bga_bright_, 0, 0, alpha * bga_alpha_,
                         list_matrix(gl));
}

bool Machine::load_spr(Spr& into, const std::string& name, const std::string& res) {
  into = Spr{};
  const std::optional<std::string> text = host_.read_text("spr/" + res + "/" + name);
  if (!text) return false;
  std::size_t at = 0;
  while (at < text->size()) {
    std::size_t end = text->find('\n', at);
    if (end == std::string::npos) end = text->size();
    const std::string line = text->substr(at, end - at);
    at = end + 1;
    char tex[64] = {};
    SprPiece p;
    if (std::sscanf(line.c_str(), " T %63s %f %f %f %f %f %f %f %f", tex, &p.x, &p.y, &p.w, &p.h, &p.u0, &p.v0, &p.u1,
                    &p.v1) != 9) {
      continue;
    }
    std::string stem = lower(tex);
    if (const std::size_t dot = stem.rfind('.'); dot != std::string::npos) stem.resize(dot);
    const auto resident = resident_textures_.find(stem);
    p.texture = resident != resident_textures_.end() ? resident->second : host_.texture("png/" + res + "/" + stem);
    if (p.texture.valid() && loading_resident_) resident_textures_.emplace(stem, p.texture);
    into.pieces.push_back(p);
  }
  return true;
}

void Machine::draw_spr(Gl2D& gl, const Spr& spr, int piece, bool additive) {
  // One piece, or the whole tile (from its last piece to its first): screen pixels with
  // y down, texture pixels of 256.
  gl.set_additive(additive);
  for (std::size_t j = spr.pieces.size(); j-- > 0;) {
    if (piece >= 0 && static_cast<int>(j) != piece) continue;
    const SprPiece& p = spr.pieces[j];
    if (!p.texture.valid()) continue;
    const float x0 = p.x, x1 = p.x + p.w, y0 = 480.0f - p.y, y1 = 480.0f - (p.y + p.h);
    const float u0 = p.u0 / 256.0f, u1 = p.u1 / 256.0f, v0 = p.v0 / 256.0f, v1 = p.v1 / 256.0f;
    gl.tile(p.texture.id, p.texture.width, p.texture.height, {x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1},
            {x0, y1, u0, v1});
  }
  gl.set_additive(false);
}

void Machine::draw_spr_piece_up(Gl2D& gl, const SprPiece& p) {
  // A piece of a .spr drawn by the .sp2 routine: its y taken up, not down the screen.
  if (!p.texture.valid()) return;
  const float x0 = p.x, x1 = p.x + p.w, y0 = p.y, y1 = p.y + p.h;
  const float u0 = p.u0 / 256.0f, u1 = p.u1 / 256.0f, v0 = p.v0 / 256.0f, v1 = p.v1 / 256.0f;
  gl.tile(p.texture.id, p.texture.width, p.texture.height, {x0, y1, u0, v0}, {x1, y1, u1, v0}, {x1, y0, u1, v1},
          {x0, y0, u0, v1});
}

// ---- Coins: credits, coins and spending them.

int Machine::credits() const {
  if (config_.coins_per_credit == 0 || config_.game_mode == 1) return 99;
  return coins_ / config_.coins_per_credit;
}

bool Machine::has_credit() const { return credits() != 0; }

int Machine::coin_count() const {
  if (config_.coins_per_credit == 0 || config_.game_mode == 1) return 99;
  return coins_;
}

void Machine::spend_credit() {
  if (config_.game_mode == 1 || config_.coins_per_credit == 0) return;
  coins_ -= config_.coins_per_credit;
  if (coins_ < 0) coins_ = 0;
}

void Machine::coin() {
  if (config_.coins_per_credit == 0) return;
  coin_slot(1);
}

void Machine::coin_slot(int slot) {
  if (config_.game_mode == 1) return;
  const int price = config_.coins_per_credit;
  if (price == 0) {
    host_.play_sound(kSoundCredit, kChannelCoin, false);
    return;
  }
  if (slot == 1) {
    ++coin1_count_;
    ++coins_;
  } else if (slot == 2) {
    ++coin2_count_;
    coins_ += price * config_.coin2;
  } else if (slot == 3) {
    ++service_count_;
    ++coins_;
  }
  if (coins_ / price >= 9) coins_ = price * 9;
  host_.play_sound(coins_ % price == 0 ? kSoundCredit : kSoundCoin, kChannelCoin, false);
}

// ---- The main loop.

void Machine::frame(DrawList& out) {
  out.clear();
  ticks_ += 4;
  sel_clock_ += 4;
  since_reset_ += 4;
  pressed_ = held_ & ~previous_;
  previous_ = held_;
  // The arrows held 22 frames repeat every frame after.
  repeat_ = 0;
  for (int p = 0; p < 2; ++p) {
    for (int b = 0; b < 5; ++b) {
      const std::uint32_t bit = 1u << (b + p * input::kPlayer2Shift);
      held_frames_[p][b] = (held_ & bit) != 0 ? held_frames_[p][b] + 1 : 0;
      if (held_frames_[p][b] > 22) repeat_ |= bit;
    }
  }
  if (state_ != 18 && (pressed_ & input::kService) != 0) coin_slot(3);
  // In the demo the panels' new presses are wiped (the held ones stay).
  if ((players_ & play::kDemo) != 0) pressed_ &= ~0x1f1fu;
  if ((pressed_ & input::kClear) != 0) coins_ = 0;

  Gl2D gl(out);
  gl.color(gl_color_);
  dispatch(gl);
  gl_color_ = gl.color();
}

void Machine::dispatch(Gl2D& gl) {
  // PREX 3's table of 31 states (the program starts in 1).
  switch (state_) {
    case 0: attract(); break;
    case 1: warning_load(); break;
    case 2: warning_play(gl); break;
    case 3: warning_exit(); break;
    case 4: logo_load(); break;
    case 5: logo_play(gl); break;
    case 6: logo_exit(); break;
    case 7: help_load(); break;
    case 8: help_play(gl); break;
    case 9: help_exit(gl); break;
    case 10: title_load(); break;
    case 11: title_play(gl); break;
    case 12: title_exit(); break;  // the title gave up waiting
    case 13: stage_picture(gl); break;
    case 14: break;  // "run" loads at once: run() goes on to 15
    case 15: game_play(gl); break;
    case 16: game_stop(); break;
    case 17: service_enter(); break;
    case 18: service_play(gl); break;
    case 19: state_ = 4; break;
    case 20:
    case 21:
    case 22:
    case 23: end_play(gl); break;
    case 24: song_end(gl); break;
    case 25: results_play(gl); break;
    case 26:
      stage_end();
      gl.color(1, 1, 1);
      break;
    case 27: select_load(gl); break;
    case 28: select_intro(gl); break;
    case 29: select_play(gl); break;
    case 30: select_run(); break;
    default: break;  // A state the table does not have does nothing (see run_start).
  }
}

void Machine::attract() {
  // Three turns. 0: the logo; 1: the title; 2: a demo (PREX 3 has no help here).
  const int turn = attract_turn_ % 3;
  if (turn == 0) {
    state_ = 4;
  } else if (turn == 1) {
    state_ = 10;
  } else {
    demo_start();
  }
  ++attract_turn_;
}

void Machine::warning_load() {
  // R_WARN.DAT, the warning shown when the machine starts.
  host_.stop_track();
  frame_count_ = 0;
  load_bga(screen_, "r_warn");
  set_bga_fade(1, 1);
  state_ = 2;
}

void Machine::warning_play(Gl2D& gl) {
  // 900 frames (no TEST nor coins here).
  draw_bga(gl, screen_, frame_count_);
  if (++frame_count_ >= 900) state_ = 3;
}

void Machine::warning_exit() {
  set_bga_fade(1, 1);
  state_ = 0;
}

void Machine::logo_load() {
  // 81.dat; with a coin in, straight back to the attract.
  host_.stop_track();
  frame_count_ = 0;
  if (coin_count() != 0) {
    state_ = 0;
    return;
  }
  load_bga(screen_, "81");
  set_bga_fade(1, 1);
  state_ = 5;
}

void Machine::logo_play(Gl2D& gl) {
  // 480 frames, one draw each (PREX 2 drew t and t + 1); a coin cuts it.
  if ((pressed_ & input::kTest) != 0) {
    logo_exit();
    state_ = 17;
    return;
  }
  if (frame_count_ < 480 && coin_count() == 0) {
    set_bga_fade(1, 1);
    draw_bga(gl, screen_, frame_count_++);
  } else {
    logo_exit();
  }
  gl.color(1, 1, 1, 1);
}

void Machine::logo_exit() {
  // Back to the attract, like the warning's end.
  state_ = 0;
}

void Machine::help_load() {
  // 03.dat, and 003.AUD with a player in or DEMO SOUND.
  host_.stop_track();
  load_bga(screen_, "03");
  set_bga_fade(1, 1);
  if ((players_ & 3) != 0 || config_.demo_sound != 0) host_.play_track(kHelpTrack);
  state_ = 8;
  frame_count_ = 0;
}

void Machine::help_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    help_exit(gl);
    state_ = 17;
    return;
  }
  if (frame_count_ < 1800) {
    draw_bga(gl, screen_, frame_count_++);
  } else {
    help_exit(gl);
  }
  if ((players_ & 3) == 0) {
    if (coin_count() != 0) help_exit(gl);
  } else if ((pressed_ & (input::kCenter | input::kCenter << input::kPlayer2Shift)) != 0) {
    host_.play_sound(kSoundStart, kChannelStart, false);
    help_exit(gl);
  }
}

void Machine::help_exit(Gl2D& gl) {
  // With a player in, the selection at once.
  host_.stop_track();
  if ((players_ & 3) == 0) {
    state_ = 0;
  } else {
    select_load(gl);
  }
}

void Machine::game_reset() {
  mods_[0] = mods_[1] = 0;
  players_ = 0;
  stage_ = 0;
  speed_shown_[0] = speed_shown_[1] = 1000;
  speed_random_[0] = speed_random_[1] = 1000;
}

void Machine::title_load() {
  // 82.dat and its track (082.AUD, played from the first coin or with DEMO SOUND);
  // the modifiers, the players and the stage cleared.
  title_music_ = false;
  title_music_started_ = false;
  host_.stop_track();
  frame_count_ = 0;
  title_fade_ = 0;
  select_t_ = 0;
  load_bga(screen_, "82");
  set_bga_fade(1, 1);
  mods_[0] = mods_[1] = 0;
  players_ = 0;
  stage_ = 0;
  state_ = 11;
}

void Machine::title_exit() {
  // Then the attract.
  set_bga_fade(1, 1);
  frame_count_ = 0;
  host_.stop_track();
  state_ = 0;
}

void Machine::title_join(int player) {
  attract_turn_ = 0;
  spend_credit();
  players_ |= 1u << player;
  host_.play_sound(2, 1, false);
}

void Machine::title_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    title_exit();
    state_ = 17;
    return;
  }
  // The frames since a player joined: after 60, or with both in, the help (SHOW HELP, only
  // in the first mode) or the selection, at once (PREX 3 no longer draws the title then).
  if ((players_ & 3) != 0) {
    ++title_fade_;
    ++select_t_;
  }
  if (select_t_ > 60 || (players_ & 3) == 3) {
    set_bga_fade(1, 1);
    if (config_.show_help != 0 && config_.game_mode == 0) {
      help_load();
    } else {
      select_load(gl);
    }
    return;
  }
  // From frame 1920 with no coin the title fades to black (from 30 frames on, over 30);
  // a coin with nobody in brings it back. The version text goes with it.
  if (frame_count_ >= 1920 && coin_count() == 0) ++title_fade_;
  if ((players_ & 3) == 0 && coin_count() != 0) title_fade_ = 0;
  float text_alpha = 1.0f;
  if (title_fade_ > 30) {
    const float f = static_cast<float>(60 - title_fade_) / 30.0f;
    set_bga_fade(f, 1);
    text_alpha = static_cast<float>(static_cast<int>(std::trunc(static_cast<double>(60 - title_fade_) / 30.0)));
  } else {
    set_bga_fade(1, 1);
  }
  // (Every 20 frames the program sets the cabinet's lamps: not ported.)
  draw_bga(gl, screen_, frame_count_ % 415);
  ++frame_count_;
  draw_hud(gl);
  if ((coin_count() != 0 || config_.demo_sound != 0) && !title_music_started_) {
    host_.play_track(kTitleTrack);  // (the program only sets the track playing)
    title_music_ = true;
    title_music_started_ = true;
  }
  // PRESS START (480 and 510, 26 frames a loop) with a credit, else INSERT COIN (540 and 600:
  // 25 frames in, then a loop of 26) over the side of each player who is not in. The program
  // reads them from a table by LANGUAGE, the same for every language.
  const int f = frame_count_;
  if (has_credit()) {
    if ((players_ & 1) == 0) draw_bga(gl, screen_, f % 26 + 480);
    if ((players_ & 2) == 0) draw_bga(gl, screen_, f % 26 + 510);
  } else {
    const auto coin = [&](int base) { return f < 25 ? base + f : base + 25 + (f - 25) % 26; };
    if ((players_ & 1) == 0) draw_bga(gl, screen_, coin(540));
    if ((players_ & 2) == 0) draw_bga(gl, screen_, coin(600));
  }
  // The program's version, "X3.1.MK3", at (560, 458) in black and (560, 459) in white.
  gl.color(0, 0, 0, text_alpha);
  ui_.text(gl, 560, 458, "X3.1.MK3");
  gl.color(1, 1, 1, text_alpha);
  ui_.text(gl, 560, 459, "X3.1.MK3");
  if (f >= 1980 && coin_count() == 0 && (players_ & 3) == 0) state_ = 12;
  // The track (loaded by title_load) starts whenever it is not playing: on the first frame,
  // whatever the coins or DEMO SOUND, and again each time it ends.
  if (!title_music_ || host_.track_finished()) {
    host_.stop_track();
    host_.play_track(kTitleTrack);
    title_music_ = true;
  }
  if (has_credit()) {
    if ((players_ & 1) == 0 && (pressed_ & input::kCenter) != 0) {
      title_join(0);
    } else if ((players_ & 2) == 0 && (pressed_ & (input::kCenter << input::kPlayer2Shift)) != 0) {
      title_join(1);
    }
  }
}

void Machine::set_bga_fade(float brightness, float alpha) {
  bga_bright_ = brightness;
  bga_alpha_ = alpha;
}

void Machine::draw_number(Gl2D& gl, int value, int x, int y) {
  // Font.tga's small digits (14x14, u = 0.3047 + d x 0.0547, v = 0.1797),
  // from the right, 12 pixels apart.
  if (!ui_.font.valid()) return;
  if (value > 99999999) value = 9;
  do {
    const int d = value % 10;
    const float u0 = static_cast<float>(d) * 0.0546875f + 0.3046875f, v0 = 0.1796875f;
    const float u1 = u0 + 0.0546875f, v1 = v0 + 0.0546875f;
    const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
    gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx, fy + 14, u0, v0}, {fx, fy, u0, v1}, {fx + 14, fy, u1, v1}, {fx + 14, fy + 14, u1, v0});
    value /= 10;
    x -= 12;
  } while (value != 0);
}

void Machine::draw_hud(Gl2D& gl) {
  // FREE PLAY (arrow542's piece 23) at (320, -16) in the selection (28, 29), else
  // (320, 16); EVENT (piece 22) at (320, 5) (21 on the title); else "CREDIT(S) n [coins /
  // price]" with arrow541's pieces, 34 pixels higher on the title. No colour of its own: it
  // draws with whatever the caller left.
  const int price = config_.coins_per_credit;
  const auto big = [&](int piece, float x, float y) {
    if (piece >= static_cast<int>(ui_.arrow542.pieces.size())) return;
    gl.push();
    gl.translate(x, y);
    draw_piece(gl, ui_.arrow542.pieces[static_cast<std::size_t>(piece)]);
    gl.pop();
  };
  if (price == 0) {
    const bool selection = state_ == 28 || state_ == 29;
    big(kPieceFreePlay, 320, selection ? -16.0f : 16.0f);
  } else if (config_.game_mode == 1) {
    big(kPieceEvent, 320, state_ == 11 ? 21.0f : 5.0f);
  } else {
    const int up = state_ == 11 ? 34 : 0;
    ui_.piece(gl, 0xeb, 3 + up, kPieceCredit);
    draw_number(gl, coins_ / price, 0x146, 5 + up);
    ui_.piece(gl, 0x156, 5 + up, kPieceLeft);
    draw_number(gl, coins_ % price, 0x160, 5 + up);
    ui_.piece(gl, 0x16c, 5 + up, kPieceSlash);
    draw_number(gl, price, price < 10 ? 0x17c : 0x187, 5 + up);
    ui_.piece(gl, price < 10 ? 0x188 : 0x192, 5 + up, kPieceRight);
  }
  draw_join_texts(gl);
}

void Machine::draw_mods(Gl2D& gl) {
  // Each player's modifiers down the side (P1 at x = 14, P2 at 594) with arrow541's
  // pieces: the mode (31-33 for NORMAL, HARD and CRAZY, not in the selection's 28-30), the
  // dim icons (36 speed, 34 random (red in DIVISION), 35 mirror, 37 vanish, 38 unseen), then
  // the lit ones (7-9 speed, 12 random speed, 10, 11, 13, 14), PREX 3's all 20 pixels higher.
  // The lit ones are drawn for both sides but the other half of DOUBLE, HALFDOUBLE and
  // NIGHTMARE, played or not. PREX 3's modifier 0x400 hides a player's icons in the game.
  gl.color(1, 1, 1);
  const bool selection = state_ == 28 || state_ == 29 || state_ == 30;
  for (int p = 0; p < 2; ++p) {
    if ((players_ & (1u << p)) == 0) continue;
    const int x = p == 0 ? 14 : 0x252;
    const bool hidden = (mods_[p] & 0x400) != 0;
    if (!selection && !hidden && mode_ <= kCrazy) ui_.piece(gl, x, 0x129, 31 + mode_);
    if (hidden && state_ == 15) continue;
    ui_.piece(gl, x, 0x109, 36);
    if (mode_ == kDivision) {
      gl.color(1, 0, 0);
    } else {
      gl.color(1, 1, 1);
    }
    ui_.piece(gl, x, 0xe9, 34);
    gl.color(1, 1, 1);
    ui_.piece(gl, x, 0xc9, 35);
    ui_.piece(gl, x, 0xa9, 37);
    ui_.piece(gl, x, 0x89, 38);
  }
  for (int p = 0; p < 2; ++p) {
    if (doubles() && (players_ & (1u << (1 - p))) != 0) continue;
    const std::uint32_t m = mods_[p];
    if ((m & 0x400) != 0 && state_ == 15) continue;
    const int x = p == 0 ? 14 : 0x252;
    if ((m & 2) != 0) ui_.piece(gl, x, 0x109, 7);
    if ((m & 4) != 0) ui_.piece(gl, x, 0x109, 8);
    if ((m & 8) != 0) ui_.piece(gl, x, 0x109, 9);
    if ((m & 0x200) != 0) ui_.piece(gl, x, 0x109, 12);
    if ((m & 0x40) != 0) ui_.piece(gl, x, 0xe9, 10);
    if ((m & 0x20) != 0) ui_.piece(gl, x, 0xc9, 11);
    if ((m & 0x10) != 0) ui_.piece(gl, x, 0xa9, 13);
    if ((m & 0x80) != 0) ui_.piece(gl, x, 0x89, 14);
  }
}

void Machine::draw_join_texts(Gl2D& gl) {
  // The end of the HUD. Not in the selection (27-30); elsewhere the colour becomes white with
  // the blink |(t % 200 - 100) / 100| + 0.2 of the 240 Hz clock, and PLEASE WAIT (arrow541's
  // 17; Portuguese 29, Spanish 30) goes over the side of each player who is not in: in the
  // game (not in the demo), and on the title only in DOUBLE, HALFDOUBLE or NIGHTMARE (the
  // players' word has no such bit there).
  if (state_ >= 27 && state_ <= 30) return;
  const float blink = std::fabs(static_cast<float>(static_cast<int>(ticks_ % 200) - 100) * 0.01f) + 0.2f;
  gl.color(1, 1, 1, blink);
  bool show = false;
  if (state_ == 15) {
    show = !demo_;
  } else if (state_ == 11) {
    show = (players_ & play::kDoubles) != 0;
  }
  if (!show) return;
  const int piece = config_.language == 2 ? 29 : config_.language == 3 ? 30 : kPieceWait;
  if ((players_ & 1) == 0) ui_.piece(gl, 0x30, 0x16, piece);
  if ((players_ & 2) == 0) ui_.piece(gl, 0x1a8, 0x16, piece);
}

void Machine::demo_start() {
  // NORMAL and HARD in turn; the song is the turn's entry of the table, counted in
  // the list's size but from the table's first entry (the HARD demo plays NORMAL songs).
  const int list = demo_kind_ == 1 ? kListHard : kListNormal;
  mode_ = demo_kind_ == 1 ? kHard : kNormal;
  demo_kind_ = demo_kind_ == 0 ? 1 : 0;
  const int count = stage_cfg_.count[list];
  const int turn = demo_turn_++;
  if (count <= 0 || stage_cfg_.songs.empty()) return;
  const int song = stage_cfg_.songs[static_cast<std::size_t>(turn % count)].id;
  // "run %d -n|-h -demo": the players' word becomes that of the demo (DIVISION taken off).
  if (trace_ != nullptr) {
    const std::string id = std::to_string(song);
    trace_->push_back("RUN run " + id + (mode_ == kHard ? " -h -demo " : " -n -demo ") + id);
    if (trace_layers_only_) return;
  }
  if (!run(song, 0x100433u, true, mode_ == kHard ? 2 : 1)) {
    state_ = 0;
  }
}

}  // namespace piu
