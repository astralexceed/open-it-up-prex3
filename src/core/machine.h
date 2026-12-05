// The Premiere 2 ("Rebirth" engine): its states, its selection, its game and its service
// menu, read in PIU.EXE. Everything is driven by frame(), once per 60 Hz frame.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <map>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/bga_player.h"
#include "core/clock.h"
#include "core/draw_list.h"
#include "core/f2_scene.h"
#include "core/gl2d.h"
#include "core/host.h"
#include "core/song_data.h"
#include "core/stx.h"
#include "core/ui3.h"

namespace piu {

struct MachineConfig {
  int game_mode = 0;         // 0 NORMAL, 1 EVENT.
  int level = 1;             // 0 1.EASY, 1 2.NORMAL, 2 3.HARD: the judging windows and the life.
  int stage_break = 2;       // STAGE BREAK: 0 OFF, 1 to 4.
  int language = 1;          // 0 KOREAN, 1 ENGLISH (both the English menus), 2 PORTUGUESE, 3 SPANISH.
  int demo_sound = 0;        // DEMO SOUND: 0 OFF, 1 ON.
  int show_help = 0;         // SHOW HELP: 0 OFF, 1 ON.
  int coins_per_credit = 5;  // COIN1 SETTING: coins a credit, 0 FREE PLAY, 1 to 10.
  int coin2 = 1;             // COIN2 SETTING: credits a COIN2 coin, 1 to 9.
};

// PREX 3's EEPROM image: 0x80 bytes, with "X3.1" at 0x60, the settings'
// checksum at 0x64, the settings at 0x68 and the counters at 0x70.
inline constexpr std::size_t kEepromSize = 0x80;
inline constexpr std::size_t kEepromSettings = 0x60;
std::uint32_t settings_checksum(const std::uint8_t* bytes, std::size_t size);

namespace input {
inline constexpr std::uint32_t kDownLeft = 0x01;
inline constexpr std::uint32_t kDownRight = 0x02;
inline constexpr std::uint32_t kCenter = 0x04;
inline constexpr std::uint32_t kUpLeft = 0x08;
inline constexpr std::uint32_t kUpRight = 0x10;
inline constexpr int kPlayer2Shift = 8;
inline constexpr std::uint32_t kTest = 0x10000;
inline constexpr std::uint32_t kService = 0x20000;
inline constexpr std::uint32_t kClear = 0x40000;
inline constexpr std::uint32_t kCoin = 0x100000;
}  // namespace input

// The game's modes.
enum Mode : int { kNormal = 0, kHard = 1, kCrazy = 2, kHalfDouble = 3, kDouble = 4, kNightmare = 5, kBattle = 6, kDivision = 7 };

// The bits of the players' word: 1 P1, 2 P2, then the mode's bits of "run".
namespace play {
inline constexpr std::uint32_t kP1 = 0x1, kP2 = 0x2;
inline constexpr std::uint32_t kNormal = 0x10, kHard = 0x20, kBattle = 0x40, kHalfDouble = 0x80, kDivision = 0x100,
                               kDouble = 0x200, kCrazy = 0x400, kNightmare = 0x800, kDemo = 0x100000;
// PREX 3: NIGHTMARE (-nm) plays both pads like DOUBLE; the program tests 0xa80 where PREX 2
// tested 0x280.
inline constexpr std::uint32_t kDoubles = kDouble | kHalfDouble | kNightmare;  // 0xa80
}  // namespace play

struct StageSong {     // 4 bytes each: available, level, song.
  int flag = 0;
  int level = 0;
  int id = 0;
};
struct StageTitle {
  int id = 0;
  float bpm = 0;
  std::string name;
};
inline constexpr int kListNormal = 0, kListHard = 1, kListDouble = 2, kListHalfDouble = 3, kListDivision = 4,
                     kListCrazy = 5, kListNightmare = 6, kLists = 8;
struct StageCfg {
  std::vector<StageTitle> titles;
  std::vector<StageSong> songs;
  int first[kLists] = {};
  int count[kLists] = {};
};
StageCfg parse_stage_cfg(const std::string& text);

// A player of the game (0x90 bytes in the program).
struct PlayerState {  // PREX 2: 0x94 bytes, the Premiere 2's with the total at +4
  int score = 0;            // +0
  int total = 0;            // +4: the scores of the stages so far (added when a song ends)
  float ratio = 0;          // +8 (the Premiere 2's offsets below, all 4 further on)
  int section[5] = {};      // +8: PERFECT, GREAT, GOOD, BAD, MISS of the section (DIVISION)
  int seen3 = 0, seen2 = 0; // +0x1c, +0x20: the last counts of the special arrows shown
  int special3 = 0;         // +0x24
  int special2 = 0;         // +0x28
  int extra[3] = {};        // +0x2c ... +0x34
  int counts[5] = {};       // +0x38: PERFECT, GREAT, GOOD, BAD, MISS
  int combo = 0;            // +0x4c
  int miss_combo = 0;       // +0x50
  int max_combo = 0;        // +0x54
  int life = 0;             // +0x58
  int gain = 0;             // +0x5c
  int pending = 0;          // +0x60
  int judge = 0;            // +0x64: 1 PERFECT ... 5 MISS, 6/7 the special arrows
  int shown = 0;            // +0x68
  int shown_timer = 0;      // +0x6c
  int flag = 0;             // +0x70: the cell 4 of a row passed
  int lead = 0;             // +0x74
  int part = 0;             // +0x78
  int section_index = 0;    // +0x7c
  int next_part = 0;        // +0x80
  double factor = 0;        // +0x84: bpm * 60 / 14400, units of 1/60 beat a tick
};

class WatcomRandom {
 public:
  void seed(std::uint32_t value) { seed_ = value; }
  int next() {
    seed_ = seed_ * 0x41c64e6du + 0x3039u;
    return static_cast<int>(seed_ >> 16 & 0x7fff);
  }

 private:
  std::uint32_t seed_ = 1;
};

// A .SPR of 00.dat: TYPE, NUM and lines "T texture x y w h u0 v0 u1 v1" (screen pixels, y
// down; texture pixels).
struct SprPiece {
  Texture texture;
  float x = 0, y = 0, w = 0, h = 0, u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};
struct Spr {
  std::vector<SprPiece> pieces;
};

class Machine {
 public:
  explicit Machine(Host& host);

  bool power_on();
  bool power_on(const MachineConfig& config);
  const std::string& error() const { return error_; }

  void set_time(double now_ms, bool has_music, double song_ms, double input_ms) {
    timed_ = true;
    now_ms_ = now_ms;
    has_music_ = has_music;
    song_ms_ = song_ms;
    input_ms_ = input_ms;
  }
  void coin();
  void set_held(std::uint32_t bits) { held_ = bits; }
  void set_auto_play(bool on) { auto_play_ = on; }
  void set_steady_hud(bool on) { steady_hud_ = on; }
  void set_festival_date(bool on) { (void)on; }

  void frame(DrawList& out);

  int state() const { return state_; }
  const MachineConfig& config() const { return config_; }
  const PlayerState& player(int k) const { return p_[k & 1]; }
  int stage() const { return stage_; }
  int coins() const { return coins_; }
  int mode() const { return mode_; }
  int song() const { return song_id_; }
  std::uint32_t players() const { return players_; }
  std::uint32_t modifiers(int player) const { return mods_[player & 1]; }
  int chart_rows() const;  // Rows with arrows in the chart being played (tests).
  // Starts a song as "run" does (tests and tools): the players' word with its mode's bits.
  bool play_song(int song, std::uint32_t bits, int mode) {
    mode_ = mode;
    return run(song, bits, false);
  }

 private:
  struct LoadedBga {
    std::unique_ptr<Bga> bga;
    Assets assets;
    std::unique_ptr<BgaPlayer> player;
  };
  bool start();
  bool load_bga(LoadedBga& into, const std::string& res);
  void draw_bga(Gl2D& gl, const LoadedBga& bga, int t, float alpha = 1.0f);
  void draw_layer(Gl2D& gl, const LoadedBga& bga, int t, int layer, float alpha = 1.0f);
  bool load_spr(Spr& into, const std::string& name, const std::string& res = "00");
  void draw_spr(Gl2D& gl, const Spr& spr, int piece = -1, bool additive = false);
  void draw_spr_piece_up(Gl2D& gl, const SprPiece& p);

  int credits() const;
  int coin_count() const;  // The coins, or 99 in FREE PLAY and EVENT.
  bool has_credit() const;
  void spend_credit();
  void coin_slot(int slot);

  // Attract loop, logo, title and help (machine.cpp).
  void attract();               // 0
  void warning_load();          // 1
  void warning_play(Gl2D& gl);  // 2
  void warning_exit();          // 3
  void logo_load();             // 4
  void logo_play(Gl2D& gl);     // 5
  void logo_exit();             // 6
  void help_load();             // 7
  void help_play(Gl2D& gl);     // 8
  void help_exit(Gl2D& gl);     // 9
  void title_load();            // 10
  void title_play(Gl2D& gl);    // 11
  void title_exit();            // 12
  void set_bga_fade(float brightness, float alpha);
  void title_join(int player);
  void demo_start();
  void draw_hud(Gl2D& gl);
  void draw_join_texts(Gl2D& gl);
  void draw_number(Gl2D& gl, int value, int x, int y);
  void draw_mods(Gl2D& gl);
  void game_reset();            // What state 28 clears for the next game.

  // stage.cfg's lists and the stage's picture (select.cpp).
  void stage_picture(Gl2D& gl);   // 13
  // PREX 3's selection (select_px3.cpp): states 27 to 30.
  void dispatch(Gl2D& gl);
  const char* bga_name(const LoadedBga& bga) const;  // the state's routine
  void select_load(Gl2D& gl);
  void select_intro(Gl2D& gl);
  void select_play(Gl2D& gl);
  void select_run();
  int sel_wrap(int i) const;
  int sel_song(int i) const;
  int sel_level(int i) const;
  int sel_current() const;
  void sel_layer(Gl2D& gl, int t, int layer);
  void sel_sound(int a, int b);
  void sel_stop_music();
  void sel_preview(int song);
  void draw_card(Gl2D& gl, int song);
  void draw_sel_digit(Gl2D& gl, int x, int y, int d);
  void draw_sel_timer(Gl2D& gl, int value);
  void draw_sel_stars(Gl2D& gl, int level);
  void draw_spr_up(Gl2D& gl, const Spr& spr, int piece);
  void sel_build_list();
  void sel_set_mode(int mode, int list);
  int battle_list() const;
  void draw_sel_wheel(Gl2D& gl, int t);
  void draw_sel_intro_cards(Gl2D& gl, int s);
  void draw_sel_cards(Gl2D& gl, int dir);
  void draw_sel_arrows(Gl2D& gl);
  void sel_join();
  void sel_codes();
  void build_list();
  int list_wrap(int i) const;
  int list_song(int i) const;
  int list_level(int i) const;

  // The game (game.cpp).
  bool run(int song, std::uint32_t bits, bool demo, int kind = 0);  // 19
  void game_play(Gl2D& gl);                            // 20
  void game_stop();                                    // 21
  void judge(int player);
  void choose_part(PlayerState& p);
  void score(PlayerState& p);
  void auto_play(int player);
  void auto_hold(int player);
  std::uint8_t* cell_row(const PlayerState& p, int r);
  int part_count(const PlayerState& p) const;
  void draw_field(Gl2D* gl, int base);
  void load_hud();
  void draw_hold(Gl2D* gl, PlayerState& p, int sec, int at, int idx, int base, int k, float y, float d, int speed, int rpb,
                 std::uint8_t* row, const std::uint8_t* prev, const Sp2& sheet);
  void update_speed(int player);
  void piece(Gl2D* gl, const Sp2& sheet, int index);
  void strip(Gl2D* gl, const Sp2& sheet, int index, int a, int b);
  void draw_receptors(Gl2D& gl, int base);
  void draw_frame(Gl2D& gl, int player);
  void draw_stage(Gl2D& gl);
  void draw_battle(Gl2D& gl);
  void draw_judgment(Gl2D& gl, int player);
  void draw_life(Gl2D& gl, int player);
  void draw_game_back(Gl2D& gl);
  void song_end(Gl2D& gl);
  void draw_game_front(Gl2D& gl);
  void apply_mods();
  void clear_half_double();
  void random_columns(int lo, int hi);
  void for_each_mod_row(const std::function<void(std::uint8_t*)>& fn);
  void end_play(Gl2D& gl);         // 25 to 28
  void results_play(Gl2D& gl);     // 29, 30
  void draw_big_digit(Gl2D& gl, int x, int y, int d);
  void draw_counting(Gl2D& gl, int x, int y, int value, int digits, int t, bool from_left);
  void stage_end();                // 31
  bool doubles() const { return (players_ & play::kDoubles) != 0; }
  int column_player(int base) const;  // The player that plays the columns from base (0 or 5).

  // Service menu (service.cpp).
  void eeprom_load();
  void eeprom_save();
  void factory_game();
  void factory_coin();
  void service_enter();
  void service_play(Gl2D& gl);
  void service_main(Gl2D& gl);
  void service_io(Gl2D& gl);
  void service_eeprom(Gl2D& gl);
  void service_screen(Gl2D& gl);
  void service_game(Gl2D& gl);
  void service_game_select();
  void service_coin(Gl2D& gl);
  void service_sound(Gl2D& gl);
  void service_bookkeeping(Gl2D& gl);
  void service_clear(Gl2D& gl);
  void service_footer(Gl2D& gl);
  void draw_pad(Gl2D& gl, int x, int y, std::uint32_t sensors);

  Host& host_;
  MachineConfig config_;
  std::string error_;
  Ui ui_;
  Sp2 arrow_etc_;
  Spr hud_[6];        // 01.spr to 05.spr (0 unused): the single HUD
  Spr hud_w_[6];      // w01.spr to w05.spr: DOUBLE's (and NIGHTMARE's)
  Spr hud_hd_[6];     // HD01, HD02, HD03 and HD05.SPR (PREX 3): HALFDOUBLE's
  Spr stage_sign_[6]; // m01.spr to m05.spr: the stage's sign
  Spr arrowf_;        // arrowf.spr: the receptors' rings
  Spr battle_[3];     // BT_MC01, BT_MC02
  Texture white_;
  std::uint8_t eeprom_[kEepromSize]{};
  Color gl_color_{1, 1, 1, 1};
  StageCfg stage_cfg_;
  WatcomRandom random_;

  LoadedBga bga00_;     // The join texts.
  LoadedBga bga83_;     // Stage cleared / failed and the results.
  LoadedBga screen_;    // The BGA of the screen of the moment.
  F2Scene scene_;       // ... or the song's 3D scene (901 to 922)
  LoadedBga picture_;   // The stage's pictures (0971 to 0977, LT01 to LT03).
  LoadedBga menu_;      // 0991 to 0993.
  LoadedBga list_bga_;  // 099EHC, 099FD, 099HD, 099DV or 099B.
  LoadedBga mode_bga_;  // 099A.
  Texture digits_;      // 02.TGA of 099.dat.
  Texture mode_cards_[7];
  Texture jackets_[37];
  Texture title_texture_;
  bool title_ready_ = false;

  int state_ = 1;  // PREX 3 starts with the warning (R_WARN.DAT)
  std::uint32_t held_ = 0;
  std::uint32_t previous_ = 0;
  std::uint32_t pressed_ = 0;
  std::uint32_t repeat_ = 0;  // Held arrows that repeat
  std::uint32_t pad_new_ = 0;   // The game's new panels: P1 low byte, P2 next
  std::uint32_t pad_held_ = 0;  // The panels held
  std::uint32_t auto_held_ = 0;  // Panels AUTO PLAY holds, for drawing the holds
  int held_frames_[2][5] = {};
  int coins_ = 0;
  std::uint32_t players_ = 0;
  int stage_ = 0;
  int attract_turn_ = 0;
  int demo_turn_ = 0;
  int demo_kind_ = 0;
  int frame_count_ = 0;
  int results_t_ = 0;  // The results' second count
  int title_fade_ = 0;
  float bga_bright_ = 1.0f, bga_alpha_ = 1.0f;  // the BGAs' brightness and alpha
  int hud_frame_ = 0;
  unsigned ticks_ = 0;         // the 240 Hz clock
  unsigned since_reset_ = 0;
  int mode_ = 0;
  int select_t_ = 0;
  int select_move_ = 0;
  int select_dir_ = 0;         // 1 left, 2 right
  int select_place_ = 0;
  bool select_marked_ = false;
  bool preview_on_ = false;
  // PREX 3's selection.
  LoadedBga select_bga_;           // 099.DAT
  Spr diff_level_;                 // difflcul.spr: a mark of the level
  Spr diff_night_;                 // diffnigh.spr: NIGHTMARE's
  Texture cd_tex_[45];             // 90.DAT's CD01-CD45
  bool stage_clear_ = false;
  bool title_music_ = false;
  bool title_music_started_ = false;
  int sel_t_ = 0, sel_s_ = 0, sel_r_ = 0, sel_c_ = 0;  // the selection's counters
  int sel_last_timer_ = 0;
  int sel_dir_ = 0;                // 1 to the next song, 2 to the previous
  int sel_arrow_ = 0;              // The arrow just pressed (1, 3, 7, 9)
  int sel_prev_mode_ = 0;
  int sel_chosen_ = 0;
  int sel_preview_ = 0;
  int sel_timer_ = 0;
  int sel_idx_[8] = {};            // The marked song of each list
  unsigned sel_clock_ = 0;         // The 240 Hz clock of the selection
  std::uint8_t code9_[2][9] = {};  // The last 9 panels
  std::vector<std::string>* trace_ = nullptr;  // tests: the layers, sounds and music asked
  bool trace_layers_only_ = false;
  const DrawList* trace_list_ = nullptr;
  int list_ = 0;
  std::vector<StageSong> list_songs_;
  std::vector<std::uint8_t> available_;
  std::uint32_t mods_[2] = {0, 0};
  std::uint8_t code5_[2][5] = {};  // The last 5 panels
  std::uint8_t code3_[2][3] = {};  // The last 3
  std::uint8_t code6_[2][6] = {};  // The last 6
  float stage_ratio_[4][2] = {};

  // The game.
  StxKind chart_;
  int song_id_ = 0;
  bool demo_ = false;
  PlayerState p_[2];
  double pos_[2] = {0, 0};
  int row_d_[2][20] = {};
  int top_[2] = {0, 0};
  int current_[2] = {0, 0};
  int found_section_[2] = {0, 0};
  int last_row48_[2] = {-1, -1};
  int last_current_ = 0;
  int speed_goal_[2] = {1000, 1000};
  int game_dt_ = 0;                // The ticks of this frame
  int phase_ = 0;
  int beat_ = 0;
  Texture combo_texture_;              // dec00.tga: the combo's digits
  int speed_shown_[2] = {500, 500};
  int speed_random_[2] = {1000, 1000};
  int window_[4][2] = {};              // PERFECT, GREAT, GOOD, BAD
  int gain_min_ = 0, gain_max_ = 0, gain_loss_ = 0;
  int flash_[10] = {};
  std::uint8_t hold_hit_[10] = {};     // A hold cell was judged (the stars' hold glow)
  int press_[10] = {};
  int game_t_ = 0;                     // ticks of the song
  int game_frames_ = 0;
  bool music_on_ = false;
  bool ended_ = false;
  int end_t_ = 0;
  bool auto_play_ = false;
  bool steady_hud_ = false;
  bool hud_only_ = false;  // tests: the game's HUD without the fields
  bool timed_ = false;
  double now_ms_ = 0, song_ms_ = 0, input_ms_ = 0;
  bool has_music_ = false;
  bool song_had_music_ = false;  // the song's music was heard (its end then ends the song)
  double last_song_ms_ = 0;
  FixedClock song_clock_;
  bool clock_running_ = false;

  // Service menu.
  int service_page_ = 0;
  int service_choice_ = 0;
  int service_item_ = 0;
  bool eeprom_tested_ = false;
  bool eeprom_ok_ = false;
  std::string eeprom_read_;
  unsigned lamp_count_ = 0;
  int sound_track_ = -1;   // SOUND TEST's song and effect (PREX 3: -1, "#--", until the first;
  int sound_effect_ = -1;  // kept from visit to visit)
  int clear_item_ = 0;
  int coin1_count_ = 0, coin2_count_ = 0, service_count_ = 0;
  int lock_ok_ = 0, lock_err_ = 0;
  // The textures loaded at power on, by file name: the program's texture manager gives
  // them to any later load of the same name.
  std::map<std::string, Texture> resident_textures_;
  bool loading_resident_ = false;
};

Matrix list_matrix(const Gl2D& gl);

}  // namespace piu
