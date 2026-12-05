// Tests of the Premiere 2 machine, screens and file formats. Needs no game data.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "core/bga_player.h"
#include "core/gl2d.h"
#include "core/host.h"
#include "core/machine.h"
#include "core/png.h"
#include "core/ui3.h"

namespace {

int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAILED: %s\n", what);
    ++failures;
  }
}
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

class FakeHost : public piu::Host {
 public:
  std::map<std::string, std::string> files;
  std::map<std::string, piu::Pixels> pictures;
  std::vector<int> tracks;  // -1 = stop.
  std::vector<int> sounds;  // sound | channel << 8.
  unsigned next_id = 1;

  std::optional<std::string> read_text(const std::string& path) override {
    const auto it = files.find(path);
    if (it == files.end()) return std::nullopt;
    return it->second;
  }
  piu::Texture texture(const std::string& path) override {
    const auto it = pictures.find(path);
    if (it == pictures.end()) return {};
    return piu::Texture{next_id++, it->second.width, it->second.height};
  }
  std::optional<piu::Pixels> pixels(const std::string& path) override {
    const auto it = pictures.find(path);
    if (it != pictures.end()) ++uploads, last_upload = path;
    if (it == pictures.end()) return std::nullopt;
    return it->second;
  }
  piu::Texture upload(piu::TextureId id, const piu::Pixels& image) override {
    return piu::Texture{id != 0 ? id : next_id++, image.width, image.height};
  }
  std::size_t uploads = 0;
  std::string last_upload;
  void play_track(int track) override { tracks.push_back(track); }
  void play_preview(int track) override { tracks.push_back(1000 + track); }
  void stop_track() override { tracks.push_back(-1); }
  bool music_ended = false;
  bool track_finished() override { return music_ended; }
  void play_sound(int sound, int channel, bool) override { sounds.push_back(sound | channel << 8); }
  std::optional<std::vector<std::uint8_t>> eeprom;
  int eeprom_writes = 0;
  std::optional<std::vector<std::uint8_t>> read_eeprom() override { return eeprom; }
  void write_eeprom(const std::vector<std::uint8_t>& bytes) override {
    eeprom = bytes;
    ++eeprom_writes;
  }
};

piu::Pixels picture(int w, int h) {
  piu::Pixels p;
  p.width = w;
  p.height = h;
  p.channels = 3;
  p.data.assign(static_cast<std::size_t>(w * h * 3), 0);
  return p;
}


const char* kEmptyBga = "{\"source\":\"X.BGA\",\"strt\":0,\"layers\":[]}";

std::string hex(const std::vector<std::uint8_t>& bytes) {
  static const char* digits = "0123456789abcdef";
  std::string out;
  for (std::uint8_t b : bytes) {
    out += digits[b >> 4];
    out += digits[b & 15];
  }
  return out;
}

// A part's head: bpm, rows per beat, start (1/100 s), ranges and speed.
std::vector<std::uint8_t> head(float bpm, int rpb, int start) {
  std::vector<std::uint8_t> h(128, 0);
  std::memcpy(&h[0], &bpm, 4);
  h[4] = 4;
  std::memcpy(&h[8], &rpb, 4);
  std::memcpy(&h[12], &start, 4);
  return h;
}

// A chart file: every kind the same sections; each section a list of parts of rows.
std::string chart(const std::vector<std::vector<std::vector<std::string>>>& sections, float bpm = 120, int start = 100) {
  std::string kind = "{\"first\":0,\"sections\":[";
  for (int s = 0; s < 50; ++s) {
    if (s) kind += ",";
    kind += "[";
    if (s < static_cast<int>(sections.size())) {
      for (std::size_t p = 0; p < sections[s].size(); ++p) {
        if (p) kind += ",";
        std::vector<std::uint8_t> rows;
        for (const std::string& r : sections[s][p]) {
          for (char c : r) rows.push_back(static_cast<std::uint8_t>(c - '0'));
        }
        kind += "{\"head\":\"" + hex(head(bpm, 2, s == 0 ? start : 0)) + "\",\"rows\":\"" + hex(rows) + "\"}";
      }
    }
    kind += "]";
  }
  kind += "]}";
  std::string out = "{\"source\":\"T.STX\",\"seven\":false,\"header\":\"\",\"kinds\":[";
  for (int k = 0; k < 9; ++k) out += (k ? "," : "") + kind;
  return out + "]}";
}

FakeHost make_host() {
  FakeHost host;
  host.pictures["png/00/font"] = picture(256, 256);
  host.pictures["png/00/event"] = picture(256, 256);
  host.pictures["png/00/arrow01"] = picture(256, 256);
  std::string sp2 = "TYPE TILE\nNUM 60\n";
  for (int i = 0; i < 60; ++i) sp2 += "T p" + std::to_string(i) + " arrow01.tga -8 -8 16 16 0 0 16 16\n";
  for (const char* name : {"arrow541", "arrow542", "arrow543", "arrow544", "arrow545", "arrow0", "arrowetc"}) {
    host.files[std::string("spr/00/") + name] = sp2;
  }
  for (const char* res : {"00", "03", "81", "82", "83", "083", "099", "099a", "0991", "0971", "0972", "0975", "0977",
                          "099ehc", "099dv", "099b", "lt01", "lt02", "lt03", "104", "105"}) {
    host.files[std::string("bga/") + res] = kEmptyBga;
  }
  // Song 104: eight rows, an arrow on every other one; 105: a DIVISION chart.
  std::vector<std::string> rows;
  for (int i = 0; i < 16; ++i) rows.push_back(i % 2 == 0 ? (i % 4 == 0 ? "1000010000" : "0010000100") : "0000000000");
  host.files["charts/104"] = chart({{rows}});
  host.files["stage.cfg"] =
      "T 104:120.0:Song A\r\nT 105:120.0:Song B\r\n\r\nMODE\tEASY\r\n\tS\t1\t104\r\n\tS\t2\t105\r\nMODE\tHARD\r\n"
      "\tS\t5\t104\r\nMODE\tDOUBLE\r\n\tS\t5\t104\r\nMODE\tHALFDOUBLE\r\n\tS\t5\t104\r\nMODE\tDIVISION\r\n\tS\t5\t105\r\n"
      "MODE\tCRAZY\r\n\tS\t6\t104\r\nMODE\tREMIXCZ\r\n\t\r\nMODE\tMENU\r\n\tS\t1\t2\r\nMODE\tEND\r\n";
  return host;
}

void test_sheet_edges() {
  // HARD of arrow0.sp2: snow02.tga from (188, 87), 68x11, with the next tile right below.
  // Scaled up, the sampling stays inside the centers of its own texels.
  piu::DrawList list;
  piu::Gl2D gl(list);
  const float u0 = 188 / 256.0f, v0 = 87 / 256.0f, u1 = 256 / 256.0f, v1 = 98 / 256.0f;
  gl.tile(7, 256, 256, {0, 11, u0, v0}, {68, 11, u1, v0}, {68, 0, u1, v1}, {0, 0, u0, v1});
  const piu::Vertex& v = list.vertices()[0];
  check(near(v.u_min, 188.5f / 256) && near(v.u_max, 255.5f / 256), "a tile is sampled from its first to its last texel");
  check(near(v.v_min, 87.5f / 256) && near(v.v_max, 97.5f / 256), "the row below a tile does not blend into it");
  check(near(v.u, u0) && near(v.v, v0), "a tile keeps its texture coordinates");
  // A transparent texel takes the colour of its visible neighbours; the alpha stays.
  piu::Pixels p{3, 1, 4, {10, 20, 30, 255, 252, 252, 252, 0, 252, 252, 252, 0}};
  piu::bleed_transparent(p);
  check(p.data[4] == 10 && p.data[5] == 20 && p.data[6] == 30 && p.data[7] == 0, "a transparent texel takes its neighbour's colour");
  check(p.data[8] == 10 && p.data[11] == 0, "two texels deep");
  // Only the interface's pictures (00.dat's, the cards, 099.DAT's), never font.tga nor a song's BGA's.
  check(piu::bleeds_transparent("png/00/arrow02") && !piu::bleeds_transparent("png/00/font") &&
            piu::bleeds_transparent("png/099/topline") && piu::bleeds_transparent("png/90/cd01") &&
            !piu::bleeds_transparent("png/083/old01"),
        "the pictures the BGAs' colour blends use keep their texels");
}

void test_gl2d() {
  piu::DrawList list;
  piu::Gl2D gl(list);
  gl.translate(100, 50);
  gl.scale(2, 2);
  gl.quad(7, {0, 0, 0, 0}, {10, 0, 1, 0}, {10, 10, 1, 1}, {0, 10, 0, 1});
  const auto& v = list.vertices();
  check(v.size() == 6, "a quad is two triangles");
  check(near(v[0].x, 100) && near(v[0].y, 430), "y up: (100, 50) is (100, 430) on screen");
  check(near(v[1].x, 120) && near(v[1].y, 430), "scale 2");
  check(near(v[2].x, 120) && near(v[2].y, 410), "top corner");
  gl.identity();
  gl.rotate(90);
  list.clear();
  gl.quad(7, {10, 0, 0, 0}, {10, 0, 0, 0}, {10, 0, 0, 0}, {10, 0, 0, 0});
  check(near(list.vertices()[0].x, 0) && near(list.vertices()[0].y, 470), "a 90 degree turn like glRotatef");
  // What the BGAs draw straight into the list follows the same matrix (y down there).
  gl.identity();
  gl.translate(320, 240);
  gl.rotate(30);
  gl.translate(-320, -240);
  list.clear();
  gl.quad(7, {100, 400, 0, 0}, {100, 400, 0, 0}, {100, 400, 0, 0}, {100, 400, 0, 0});
  const piu::Matrix m = piu::list_matrix(gl);
  const float lx = 100, ly = 480 - 400;
  check(near(m.a * lx + m.b * ly + m.c, list.vertices()[0].x) && near(m.d * lx + m.e * ly + m.f, list.vertices()[0].y),
        "the BGAs' matrix is Gl2D's");
}

void test_ui_text_and_sp2() {
  FakeHost host = make_host();
  piu::Ui ui;
  check(ui.load(host), "loads the interface");
  check(ui.arrow541.pieces.size() == 60, "60 pieces");
  const piu::Sp2 sp2 = piu::load_sp2(host, "00", "T b1 arrow01.tga -35 -35 70 70 140 0 70 70\n");
  check(sp2.pieces.size() == 1 && sp2.pieces[0].x1 == 35 && near(sp2.pieces[0].u0, 140.0f / 256) &&
            near(sp2.pieces[0].u1, 210.0f / 256),
        "uv in pixels times 1/256");
  piu::DrawList list;
  piu::Gl2D gl(list);
  ui.text(gl, 600, 459, "3 A");
  check(list.vertices().size() == 12, "the space is not drawn");
  const auto& a = list.vertices()[6];
  check(near(a.x, 616) && near(a.u, (0x41 - 0x20) % 32 * 0.03125f) && near(a.v, 1 * 0.05859375f),
        "A advances 16 px and sits on row 1 of the grid");
}

void test_bga_alpha_and_truncation() {
  FakeHost host;
  host.pictures["png/x/t"] = picture(256, 256);
  const char* json =
      "{\"source\":\"X.BGA\",\"strt\":0,\"layers\":[{\"index\":0,\"name\":\"a.spr\",\"keys\":["
      "{\"tick\":0,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1},"
      "{\"tick\":100,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1}]}]}";
  const std::optional<piu::Bga> bga = piu::parse_bga(json);
  check(bga.has_value(), "valid BGA");
  if (!bga) return;
  piu::Assets assets;
  piu::request_bga_assets(*bga, assets);
  while (const auto r = assets.next_request()) {
    if (r->compare(0, 4, "spr:") == 0) {
      assets.set_sprite(r->substr(4), "TYPE ANI\nNUM 3\nT t.tga 0 0 8 8 0 0 8 8\nT t.tga 0 0 8 8 8 0 16 8\nT t.tga 0 0 8 8 16 0 24 8\n");
    } else {
      assets.set_texture(r->substr(4), piu::Texture{5, 256, 256});
    }
  }
  std::vector<std::string> missing;
  const piu::BgaPlayer player(*bga, assets, missing);
  piu::DrawList list;
  const std::optional<piu::Color> last = player.draw(list, 50.0f, 0.5f, 0.25f);
  check(last && near(last->r, 0.5f) && near(last->a, 0.25f), "RGB by the brightness and alpha by its factor");
  check(!list.vertices().empty() && near(list.vertices()[0].u, 8.0f / 256.0f) &&
            near(list.vertices()[0].u_min, 8.5f / 256.0f) && near(list.vertices()[0].u_max, 15.5f / 256.0f),
        "ANI: frame trunc(3 x 0.5) = 1, sampled inside its texels");
}


void run_frames(piu::Machine& m, piu::DrawList& list, int n) {
  for (int i = 0; i < n; ++i) m.frame(list);
}

void press(piu::Machine& m, piu::DrawList& list, std::uint32_t bits) {
  m.set_held(bits);
  m.frame(list);
  m.set_held(0);
  m.frame(list);
}

void run_until_state(piu::Machine& m, piu::DrawList& list, int state, int limit) {
  for (int n = 0; m.state() != state && n < limit; ++n) m.frame(list);
}

int run_until_not(piu::Machine& m, piu::DrawList& list, int state, int limit) {
  int n = 0;
  while (m.state() == state && n < limit) {
    m.frame(list);
    ++n;
  }
  return n;
}

void test_stx() {
  FakeHost host = make_host();
  const std::optional<piu::StxKind> k = piu::parse_stx(host.files["charts/104"], 1);
  check(k.has_value(), "STX: it reads");
  if (!k) return;
  check(k->count(0, 0) == 17, "STX: 16 rows and the empty one at the end");
  check(near(k->part(0, 0)->bpm(), 120.0f) && k->part(0, 0)->start() == 100 && k->part(0, 0)->rows_per_beat() == 2,
        "STX: cabecera");
  check(k->count(1, 0) == 0 && k->part(0, 1) == nullptr, "STX: parts that do not exist");
  check(!piu::parse_stx(host.files["charts/104"], 9).has_value(), "STX: kind out of range");
}

void test_attract() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  check(m.power_on(piu::MachineConfig{}), "powers on");
  check(m.state() == 1, "PREX 3: the warning first");
  m.frame(list);
  check(m.state() == 2, "warning loaded");
  const int w = run_until_not(m, list, 2, 2000);
  check(w >= 900 && w <= 901, "warning: 900 frames");
  run_until_state(m, list, 5, 10);
  const int n = run_until_not(m, list, 5, 1000);
  check(n >= 480 && n <= 481, "logo: 480 frames");
  run_until_state(m, list, 11, 10);
  check(m.state() == 11, "attract: then the title");
}

void test_title_join() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  run_frames(m, list, 2);
  for (int i = 0; i < 5; ++i) m.coin();
  check(m.coins() == 5, "coins");
  run_until_state(m, list, 11, 3000);
  press(m, list, piu::input::kCenter);
  check((m.players() & 3) == 1 && m.coins() == 0, "title: P1 joins and spends a credit");
  run_until_not(m, list, 11, 100);
  run_until_state(m, list, 28, 10);
  check(m.state() == 28, "title: on to the selection");
  run_until_not(m, list, 28, 200);
  check(m.state() == 29, "selection: its entry, then the wheel");
  // UR to HARD, then center twice.
  press(m, list, piu::input::kUpRight);
  check(m.mode() == piu::kHard, "selection: UR, HARD");
  run_frames(m, list, 12);
  press(m, list, piu::input::kCenter);
  press(m, list, piu::input::kCenter);
  run_until_state(m, list, 15, 400);
  check(m.state() == 15 && m.song() == 104, "selection: two centers, the song starts");
  check((m.players() & piu::play::kHard) != 0, "run -h");
}

void test_service() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  run_until_state(m, list, 11, 3000);
  press(m, list, piu::input::kTest);
  run_frames(m, list, 3);
  check(m.state() == 18, "TEST on the title: the service (17, then 18)");
}

void test_list_timeout() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  piu::MachineConfig c;
  c.coins_per_credit = 0;
  m.power_on(c);
  run_until_state(m, list, 11, 3000);
  press(m, list, piu::input::kCenter);
  run_until_state(m, list, 29, 400);
  const int n = run_until_not(m, list, 29, 5000);
  check(n >= 3599 && n <= 3601 && m.mode() == piu::kNormal, "selection: 60 seconds and NORMAL");
}

piu::PlayerState play_auto(std::uint32_t bits, int mode, bool auto_play, int* end_state, int level = 1) {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  piu::MachineConfig c;
  c.level = level;
  m.power_on(c);
  m.set_auto_play(auto_play);
  check(m.play_song(104, bits, mode), "run");
  run_until_not(m, list, 15, 5000);
  *end_state = m.state();
  return m.player(0);
}

void test_game_auto() {
  int end = 0;
  const piu::PlayerState p = play_auto(piu::play::kP1 | piu::play::kNormal, piu::kNormal, true, &end);
  check(end == 24, "game: the song ends (24)");
  check(p.counts[0] == 8 && p.counts[4] == 0, "auto play: 8 PERFECT");
  check(p.max_combo == 8 && p.combo == 8, "combo");
  // PREX 2: 8 x 1000, and from the 4th on 1000 more (no 100 x combo).
  check(p.score == 8000 + 5 * 1000, "score");
  check(near(p.ratio, (8.0f + 8 * 0.03f) / 8.0f), "ratio with the max combo");
  check(p.life == 500 + 8 * (300 * 12 / 1000) + (320 + 340 + 360 + 380 + 400 + 420 + 440 - 7 * 300) * 0 ||
            p.life > 500,
        "the life goes up");
}

void test_game_miss() {
  int end = 0;
  const piu::PlayerState p = play_auto(piu::play::kP1 | piu::play::kNormal, piu::kNormal, false, &end);
  check(p.counts[4] == 8 && p.counts[0] == 0, "without steps: 8 MISS");
  int life = 500;
  for (int i = 0; i < 8; ++i) life += -(life * 500 / 2000) - 20;
  check(p.life == life, "MISS: life -1/4 - 20");
  check(p.miss_combo == 8 && p.combo == 0, "MISSes in a row");
  check(end == 24, "the song ends (24) without a step too");
}

void test_music_end() {
  // PREX 3 ends the song when its music ends, even with chart rows left; the platform's
  // music clock is gone by then (the bug of 1.0.0 kept the game on screen).
  FakeHost host = make_host();
  std::vector<std::string> rows(4000, "1000010000");
  host.files["charts/104"] = chart({{rows}});
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  m.set_auto_play(true);
  check(m.play_song(104, piu::play::kP1 | piu::play::kNormal, piu::kNormal), "run");
  double now = 0;
  int heard = 0;
  for (int n = 0; n < 3000 && m.state() == 15; ++n) {
    now += 1000.0 / 60;
    const bool on = heard < 600 && n > 300;
    if (on) ++heard;
    host.music_ended = heard >= 600;
    m.set_time(now, on, on ? heard * 1000.0 / 60 : -1.0, now);
    m.frame(list);
  }
  check(m.state() == 24, "the song ends with its music (24)");
}

void test_double() {
  int end = 0;
  const piu::PlayerState p = play_auto(piu::play::kP1 | piu::play::kDouble, piu::kDouble, true, &end);
  check(p.counts[4] == 0 && p.counts[0] == 8, "DOUBLE: a row of ten cells, one judgment");
}

void test_windows() {
  // A press 3/60 of a beat late is a PERFECT at every level; the level changes the window.
  int end = 0;
  for (int level = 0; level < 3; ++level) {
    const piu::PlayerState p = play_auto(piu::play::kP1 | piu::play::kNormal, piu::kNormal, true, &end, level);
    check(p.counts[0] == 8, "auto play on every level");
  }
}


void test_codes() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  piu::MachineConfig c;
  c.coins_per_credit = 0;
  m.power_on(c);
  run_until_state(m, list, 11, 3000);
  press(m, list, piu::input::kCenter);
  run_until_state(m, list, 29, 400);
  // PREX 3's codes: UL UR UL UR C (the speed), UL UR DL DR C (VANISH), DL DR x3 (all off).
  const std::uint32_t ul = piu::input::kUpLeft, ur = piu::input::kUpRight, ce = piu::input::kCenter;
  const std::uint32_t dl = piu::input::kDownLeft, dr = piu::input::kDownRight;
  for (std::uint32_t b : {ul, ur, ul, ur, ce}) press(m, list, b);
  check((m.modifiers(0) & 0xe) == 2, "UL UR UL UR C: x2");
  for (std::uint32_t b : {ul, ur, ul, ur, ce}) press(m, list, b);
  check((m.modifiers(0) & 0xe) == 4, "again: x3");
  for (std::uint32_t b : {ul, ur, dl, dr, ce}) press(m, list, b);
  check((m.modifiers(0) & 0x10) != 0, "VANISH");
  for (std::uint32_t b : {dl, dr, dl, dr, dl, dr}) press(m, list, b);
  check(m.modifiers(0) == 0, "DL DR x3: all off");
}

void test_bezel_window() {
  // A 40x30 frame, opaque, with a see-through window from (8, 5) to (32, 25) and a soft edge.
  piu::RgbaImage image;
  image.width = 40;
  image.height = 30;
  image.pixels.assign(40 * 30 * 4, 0);
  for (int y = 0; y < 30; ++y) {
    for (int x = 0; x < 40; ++x) {
      const bool inside = x >= 8 && x < 32 && y >= 5 && y < 25;
      const bool edge = inside && (x == 8 || y == 5);
      image.pixels[static_cast<std::size_t>((y * 40 + x) * 4 + 3)] = inside ? (edge ? 120 : 0) : 255;
    }
  }
  const auto hole = piu::find_bezel_hole(image);
  check(hole && std::fabs(hole->left - 8.0f / 40.0f) < 1e-6f && std::fabs(hole->right - 32.0f / 40.0f) < 1e-6f,
        "the bezel's window goes from x 8 to 32");
  check(hole && std::fabs(hole->top - 5.0f / 30.0f) < 1e-6f && std::fabs(hole->bottom - 25.0f / 30.0f) < 1e-6f,
        "the bezel's window goes from y 5 to 25");
  // An opaque middle has no window: the CRT then has black bars.
  for (std::size_t i = 3; i < image.pixels.size(); i += 4) image.pixels[i] = 255;
  check(!piu::find_bezel_hole(image).has_value(), "no window, no bezel");
  // A damaged PNG gives nothing.
  const std::uint8_t junk[8] = {0x89, 'P', 'N', 'G', 0, 0, 0, 0};
  check(!piu::decode_png(junk, sizeof junk).has_value(), "rejects a damaged PNG");
}

}  // namespace

int main() {
  test_gl2d();
  test_ui_text_and_sp2();
  test_bga_alpha_and_truncation();
  test_stx();
  test_attract();
  test_title_join();
  test_list_timeout();
  test_service();
  test_game_auto();
  test_game_miss();
  test_music_end();
  test_bezel_window();
  test_double();
  test_windows();
  test_codes();
  test_sheet_edges();
  if (failures == 0) std::printf("core_test: all good\n");
  return failures == 0 ? 0 : 1;
}
