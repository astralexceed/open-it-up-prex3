// PREX 3's service menu (state 17 enters, 18 is the menu) and its EEPROM, read in its own
// program: SETUP MENU (I/O TEST, EEPROM TEST, SCREEN TEST,
// GAME OPTION, COIN OPTION, SOUND TEST, BOOKEEPING, EXIT), the "PUMP IT UP (PREX 3 / 2003)"
// and copyright footer and the "Lock OK = %d Err = %d" line of the sound board's check.
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

constexpr int kStateService = 18;  // PREX 3: 17 enters, 18 the service, 19 -> 4

constexpr std::uint32_t kSignature = 0x312e3358;  // "X3.1" (PREX 2: "PIUR")

// glColor3fv tables, three floats apiece.
constexpr Color kRed{1, 0, 0, 1};      // The item under the cursor, a held button.
constexpr Color kYellow{1, 1, 0, 1};
constexpr Color kGreen{0, 1, 0, 1};    // A value at its factory setting.
constexpr Color kCyan{0, 1, 1, 1};
constexpr Color kBlue{0, 0, 1, 1};
constexpr Color kMagenta{1, 0, 1, 1};
constexpr Color kWhite{1, 1, 1, 1};
constexpr Color kBlack{0, 0, 0, 1};

// Text positions of the pages, in OpenGL's y-up pixels. PREX 3 draws its titles at 0x1b0
// and the items of GAME OPTION and COIN OPTION at 0xc4.
constexpr int kTitleX = 0x114, kTitleY = 0x1b0;  // (PREX 2's SOUND TEST title stood at 0x1c2)
constexpr int kListY = 0x160, kListStep = 0x14;
constexpr int kItemX = 0xb4, kOptionX = 0xc4, kValueX = 0x194, kCoinValueX = 0x174;

// The PREX puts BOOKKEEPING where The Collection to the Premiere had DATE.
constexpr int kMainItemCount = 8;
constexpr const char* kMainItems[kMainItemCount] = {"I/O TEST",    "EEPROM TEST", "SCREEN TEST", "GAME OPTION",
                                                    "COIN OPTION", "SOUND TEST",  "BOOKEEPING", "EXIT"};  // sic
// The service pages, as the main list numbers them (EXIT and the question of RESET after).
constexpr int kPageBookkeeping = 7, kPageExit = 8, kPageClear = 9;
// The bookkeeping's counters after the settings: COIN 1, COIN 2, four bytes the
// factory settings clear and SERVICE, u32 each.
constexpr std::size_t kEepromCounters = 0x70;
constexpr std::size_t kCoin1 = 0, kCoin2 = 4, kZero = 8, kServiceCount = 12;
// SE: nine items, CD CORRECT is gone.
constexpr int kGameItemCount = 9;
constexpr const char* kGameItems[kGameItemCount] = {"GAME MODE", "LEVEL",           "STAGE BREAK",   "LANGUAGE", "DEMO SOUND",
                                                    "SHOW HELP", "DEFAULT SETTING", "SAVE AND EXIT", "EXIT"};
constexpr const char* kCoinItems[5] = {"COIN1 SETTING", "COIN2 SETTING", "DEFAULT SETTING", "SAVE AND EXIT", "EXIT"};
constexpr const char* kSoundItems[3] = {"AUDIO", "EFFECT SOUND", "EXIT"};  // SE
constexpr const char* kLevels[3] = {"1. EASY", "2. NORMAL", "3. HARD"};
constexpr const char* kLanguages[4] = {"KOREAN", "ENGLISH", "PORTUGUESE", "SPANISH"};  // the menus' pictures
constexpr const char* kSwitch[2] = {"OFF", "ON"};

// What the EEPROM TEST writes, with its terminator and the byte after it.
constexpr char kEepromPattern[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
constexpr std::size_t kEepromPatternBytes = sizeof(kEepromPattern) + 1;

constexpr int kEffects = 0x23;  // SOUND TEST: effects 0 to 34.

void put_u32(std::uint8_t* at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) at[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

std::uint32_t get_u32(const std::uint8_t* at) {
  std::uint32_t value = 0;
  for (int i = 3; i >= 0; --i) value = value << 8 | at[i];
  return value;
}

void write_settings(std::uint8_t* at, const MachineConfig& c) {
  const int values[8] = {c.game_mode, c.level,      c.stage_break,      c.language,
                         c.demo_sound, c.show_help, c.coins_per_credit, c.coin2};
  for (int i = 0; i < 8; ++i) at[i] = static_cast<std::uint8_t>(values[i]);
}

MachineConfig read_settings(const std::uint8_t* at) {
  MachineConfig c;
  c.game_mode = at[0];
  c.level = at[1];
  c.stage_break = at[2];
  c.language = at[3];
  c.demo_sound = at[4];
  c.show_help = at[5];
  c.coins_per_credit = at[6];
  c.coin2 = at[7];
  return c;
}

}  // namespace

std::uint32_t settings_checksum(const std::uint8_t* bytes, std::size_t size) {
  // Adler-32, with a start of 1.
  std::uint32_t a = 1, b = 0;
  for (std::size_t i = 0; i < size; ++i) {
    a = (bytes[i] + a) % 0xfff1;
    b = (b + a) % 0xfff1;
  }
  return b * 0x10000 + a;
}

void Machine::factory_game() {
  // Everything but the coins, and the four bytes after COIN 2's counter.
  const int coin1 = config_.coins_per_credit, coin2 = config_.coin2;
  put_u32(eeprom_ + kEepromCounters + kZero, 0);
  config_ = MachineConfig{};
  config_.coins_per_credit = coin1;
  config_.coin2 = coin2;
}

void Machine::factory_coin() {
  config_.coins_per_credit = MachineConfig{}.coins_per_credit;
  config_.coin2 = MachineConfig{}.coin2;
}

void Machine::eeprom_save() {
  // Signature, checksum and the 0x80 bytes from address 0.
  std::uint8_t* at = eeprom_ + kEepromSettings;
  put_u32(at, kSignature);
  write_settings(at + 8, config_);
  put_u32(at + 4, settings_checksum(at + 8, 8));
  // The counters follow the settings; the checksum leaves them out.
  put_u32(eeprom_ + kEepromCounters + kCoin1, static_cast<std::uint32_t>(coin1_count_));
  put_u32(eeprom_ + kEepromCounters + kCoin2, static_cast<std::uint32_t>(coin2_count_));
  put_u32(eeprom_ + kEepromCounters + kServiceCount, static_cast<std::uint32_t>(service_count_));
  host_.write_eeprom(std::vector<std::uint8_t>(eeprom_, eeprom_ + kEepromSize));
}

void Machine::eeprom_load() {
  // A part that was never written reads as 0xFF.
  std::memset(eeprom_, 0xff, kEepromSize);
  if (const std::optional<std::vector<std::uint8_t>> bytes = host_.read_eeprom()) {
    std::memcpy(eeprom_, bytes->data(), bytes->size() < kEepromSize ? bytes->size() : kEepromSize);
  }
  // Blank, factory settings and counters at 0.
  const auto clear = [this] {
    std::memset(eeprom_, 0xff, kEepromSize);
    config_ = MachineConfig{};
    coin1_count_ = coin2_count_ = service_count_ = 0;
    put_u32(eeprom_ + kEepromSettings, kSignature);
    write_settings(eeprom_ + kEepromSettings + 8, config_);
    put_u32(eeprom_ + kEepromSettings + 4, settings_checksum(eeprom_ + kEepromSettings + 8, 8));
    for (int i = 0; i < 4; ++i) put_u32(eeprom_ + kEepromCounters + 4 * i, 0);
  };
  const std::uint8_t* at = eeprom_ + kEepromSettings;
  config_ = read_settings(at + 8);
  coin1_count_ = static_cast<int>(get_u32(eeprom_ + kEepromCounters + kCoin1));
  coin2_count_ = static_cast<int>(get_u32(eeprom_ + kEepromCounters + kCoin2));
  service_count_ = static_cast<int>(get_u32(eeprom_ + kEepromCounters + kServiceCount));
  if (get_u32(at) != kSignature) {
    // "Warning - ident mismatch": cleared and written back.
    clear();
    eeprom_save();
  }
  if (settings_checksum(at + 8, 8) != get_u32(at + 4)) {
    // "Warning - EEPROM chksum err": cleared, not written.
    clear();
  }
}

void Machine::service_enter() {
  // The music stops.
  host_.stop_track();
  state_ = kStateService;
  service_choice_ = 0;
  service_item_ = 0;
  service_page_ = 0;
  // The lock's counts go on from the last visit (only the SE cleared them).
}

void Machine::service_play(Gl2D& gl) {
  gl.color(kWhite);
  switch (service_page_) {
    case 0: service_main(gl); break;
    case 1: service_io(gl); break;
    case 2: service_eeprom(gl); break;
    case 3: service_screen(gl); break;
    case 4: service_game(gl); break;
    case 5: service_coin(gl); break;
    case 6: service_sound(gl); break;
    case kPageBookkeeping: service_bookkeeping(gl); break;
    case kPageExit:
      // Straight to the logo (state 1); the attract loop then goes on from its turn.
      state_ = 4;
      break;
    case kPageClear: service_clear(gl); break;
    default: break;
  }
  service_footer(gl);
}

void Machine::service_footer(Gl2D& gl) {
  gl.color(kWhite);
  // "PUMP IT UP (PREX 3 / %d)": the number is always 2003.
  ui_.text(gl, 0, 16, "PUMP IT UP (PREX 3 / 2003)");
  // And the copyright under it.
  ui_.text(gl, 0, 0, "1999-2003 ANDAMIRO CO., LTD.");
  // The hints: none on EEPROM TEST (and EXIT), EXIT on I/O TEST and SCREEN TEST.
  if (service_page_ == 2 || service_page_ == kPageExit) {
  } else if (service_page_ == 1 || service_page_ == 3) {
    ui_.text(gl, 0xec, 0x10, "EXIT   - SERVICE BUTTON");
  } else {
    ui_.text(gl, 0xec, 0x24, "MOVE   - TEST    BUTTON");
    ui_.text(gl, 0xec, 0x10, "SELECT - SERVICE BUTTON");
  }
}

void Machine::service_main(Gl2D& gl) {
  gl.color(kWhite);
  ui_.text(gl, kTitleX, kTitleY, "SETUP MENU");
  for (int i = 0; i < kMainItemCount; ++i) {
    gl.color(i == service_choice_ ? kRed : kWhite);
    ui_.text(gl, kTitleX, kListY - kListStep * i, kMainItems[i]);
  }
  // TEST and SERVICE count while they are pressed, whatever else is.
  if ((pressed_ & input::kTest) != 0 && ++service_choice_ >= kMainItemCount) service_choice_ = 0;
  if ((pressed_ & input::kService) != 0) {
    eeprom_tested_ = false;
    service_item_ = 0;
    clear_item_ = 0;
    service_page_ = service_choice_ + 1;
  }
  // Every pass asks the sound board for its lock and counts the answers. The port has no
  // board: every answer is right.
  ++lock_ok_;
  gl.color(kWhite);
  char lock[40];
  std::snprintf(lock, sizeof lock, "Lock OK = %d Err = %d", lock_ok_, lock_err_);
  ui_.text(gl, kTitleX, 0x98, lock);
}

void Machine::draw_pad(Gl2D& gl, int x, int y, std::uint32_t sensors) {
  // A grey square and the five panels, each with its four sensors as bars.
  gl.push();
  gl.translate(static_cast<float>(x), static_cast<float>(y));
  gl.color(0.4f, 0.4f, 0.5f, 1);
  gl.fill(white_.id, -10, -10, 260, 260);
  // Nibble 0 is up-left, 1 up-right, 2 center, 3 down-left, 4 down-right.
  struct Panel {
    int x, y, shift;
  };
  constexpr Panel kPanels[5] = {{0, 0, 12}, {0xa0, 0, 16}, {0x50, 0x50, 8}, {0, 0xa0, 0}, {0xa0, 0xa0, 4}};
  for (const Panel& panel : kPanels) {
    const std::uint32_t bits = sensors >> panel.shift & 0xf;
    gl.push();
    gl.translate(static_cast<float>(panel.x), static_cast<float>(panel.y));
    gl.color((bits & 1) != 0 ? kYellow : kBlack);
    gl.fill(white_.id, 10, 0x46, 0x3c, 10);
    gl.color((bits & 2) != 0 ? kYellow : kBlack);
    gl.fill(white_.id, 0x46, 10, 10, 0x3c);
    gl.color((bits & 4) != 0 ? kYellow : kBlack);
    gl.fill(white_.id, 0, 10, 10, 0x3c);
    gl.color((bits & 8) != 0 ? kYellow : kBlack);
    gl.fill(white_.id, 10, 0, 0x3c, 10);
    gl.pop();
  }
  gl.pop();
}

void Machine::service_io(Gl2D& gl) {
  ui_.text(gl, kTitleX, kTitleY, "I/O TEST MENU");
  // Each button ON (red) while held or just pressed, else OFF (white). The PREX has two coin
  // slots; the port's coin is COIN1 (COIN2 has no key).
  const std::uint32_t buttons = (held_ | pressed_) >> 16;
  const auto line = [&](std::uint32_t bit, int y, const char* format) {
    const bool on = (buttons & bit) != 0;
    gl.color(on ? kRed : kWhite);
    char text[40];
    std::snprintf(text, sizeof text, format, on ? "ON" : "OFF");
    ui_.text(gl, 0x104, y, text);
  };
  line(1, 0x190, "1. TEST BUTTON : %s");
  line(2, 0x180, "2. SERVICE BUTTON : %s");
  line(4, 0x170, "3. CLEAR BUTTON : %s");
  line(0x10, 0x160, "4. COIN1  : %s");
  line(0x20, 0x150, "5. COIN2  : %s");
  // The lamps of the cabinet go round every 250 passes; there are none here.
  ++lamp_count_;
  // A key is one switch: each held panel shows its four sensors on.
  const auto sensors = [&](int shift) {
    constexpr int kNibble[5] = {12, 16, 8, 0, 4};  // bits 1 DL, 2 DR, 4 C, 8 UL, 0x10 UR.
    std::uint32_t out = 0;
    for (int panel = 0; panel < 5; ++panel) {
      if ((held_ >> shift & (1u << panel)) != 0) out |= 0xfu << kNibble[panel];
    }
    return out;
  };
  draw_pad(gl, 0x3c, 0x50, sensors(0));
  draw_pad(gl, 0x154, 0x50, sensors(input::kPlayer2Shift));
  if ((pressed_ & input::kService) != 0) {
    // Waits 100 ms and turns the lamps off.
    service_page_ = 0;
  }
}

void Machine::service_eeprom(Gl2D& gl) {
  ui_.text(gl, kTitleX, kTitleY, "EEPROM TEST");
  if (!eeprom_tested_) {
    // Writes the pattern at address 0 of the part and reads it back; the copy at
    // stays as it was, so a later SAVE puts the old bytes back.
    std::vector<std::uint8_t> part(kEepromSize, 0xff);
    if (const std::optional<std::vector<std::uint8_t>> bytes = host_.read_eeprom()) {
      std::memcpy(part.data(), bytes->data(), bytes->size() < kEepromSize ? bytes->size() : kEepromSize);
    }
    std::memcpy(part.data(), kEepromPattern, kEepromPatternBytes - 1);
    part[kEepromPatternBytes - 1] = 0;
    host_.write_eeprom(part);
    const std::optional<std::vector<std::uint8_t>> back = host_.read_eeprom();
    eeprom_ok_ = back && back->size() >= kEepromPatternBytes &&
                 std::memcmp(back->data(), kEepromPattern, kEepromPatternBytes - 1) == 0 &&
                 (*back)[kEepromPatternBytes - 1] == 0;
    eeprom_read_.clear();
    if (back) {
      for (std::size_t i = 0; i < back->size() && i < kEepromPatternBytes && (*back)[i] != 0; ++i) {
        eeprom_read_.push_back(static_cast<char>((*back)[i]));
      }
    }
    eeprom_tested_ = true;
  }
  ui_.text(gl, 0x78, 0x154, "WRITE  ...");
  ui_.text(gl, 0x78, 0x12c, "READ   ...");
  ui_.text(gl, 0x78, 0x104, "RESULT ...");
  gl.color(kYellow);
  ui_.text(gl, 0xdc, 0x154, kEepromPattern);
  ui_.text(gl, 0xdc, 0x12c, eeprom_read_);
  gl.color(eeprom_ok_ ? kGreen : kRed);
  ui_.text(gl, 0xdc, 0x104, eeprom_ok_ ? "SUCCESS" : "FAIL");
  if ((pressed_ & input::kService) != 0) service_page_ = 0;
}

void Machine::service_screen(Gl2D& gl) {
  // First a white grid of GL_LINES every 16 pixels, with a border two pixels thick, then
  // the title over it.
  gl.color(kWhite);
  for (int x = 0; x < 0x280; x += 0x10) gl.line(white_.id, static_cast<float>(x), 0, static_cast<float>(x), 0x1e0);
  for (int y = 0; y < 0x1e0; y += 0x10) gl.line(white_.id, 0, static_cast<float>(y), 0x280, static_cast<float>(y));
  gl.line(white_.id, 0, 0, 639, 0);
  gl.line(white_.id, 0, 1, 639, 1);
  gl.line(white_.id, 0, 478, 640, 478);
  gl.line(white_.id, 0, 479, 640, 479);
  gl.line(white_.id, 0, 0, 0, 479);
  gl.line(white_.id, 1, 0, 1, 479);
  gl.line(white_.id, 638, 0, 638, 479);
  gl.line(white_.id, 639, 0, 639, 479);
  ui_.text(gl, kTitleX, kTitleY, "SCREEN TEST");
  // Seven bars from black to a color, smooth shading.
  constexpr Color kBars[7] = {kRed, kYellow, kGreen, kCyan, kBlue, kMagenta, kWhite};
  gl.push();
  gl.translate(64, 384);
  for (const Color& color : kBars) {
    gl.shaded(white_.id, {0, 0, kBlack}, {0, 0x20, kBlack}, {0x100, 0x20, color}, {0x100, 0, color});
    gl.translate(0, -32);
  }
  gl.pop();
  // A GL_TRIANGLE_FAN around white, red at the top, smooth shading.
  gl.push();
  gl.translate(480, 304);
  const Gl2D::Point center{0, 0, kWhite};
  const Gl2D::Point ring[7] = {{0, 0x70, kRed},    {0x60, 0x30, kYellow},  {0x60, -0x30, kGreen}, {0, -0x70, kCyan},
                               {-0x60, -0x30, kBlue}, {-0x60, 0x30, kMagenta}, {0, 0x70, kRed}};
  for (int i = 0; i < 6; ++i) gl.shaded(white_.id, center, ring[i], ring[i + 1], ring[i + 1]);
  gl.pop();
  if ((pressed_ & input::kService) != 0) service_page_ = 0;
}

void Machine::service_game(Gl2D& gl) {
  ui_.text(gl, kTitleX, kTitleY, "GAME OPTION");
  const MachineConfig factory{};
  char line[32];
  for (int i = 0; i < kGameItemCount; ++i) {
    const int y = kListY - kListStep * i;
    gl.color(i == service_item_ ? kRed : kWhite);
    ui_.text(gl, kOptionX, y, kGameItems[i]);
    // The value takes the item's color, or green at its factory setting.
    const auto value = [&](bool factory_value, const char* text) {
      if (factory_value) gl.color(kGreen);
      ui_.text(gl, kValueX, y, text);
    };
    switch (i) {
      case 0: value(config_.game_mode == 0, config_.game_mode == 0 ? "NORMAL" : "EVENT"); break;
      case 1: value(config_.level == factory.level, kLevels[config_.level % 3]); break;
      case 2:
        if (config_.stage_break == 0) {
          ui_.text(gl, kValueX, y, "OFF");
        } else {
          std::snprintf(line, sizeof line, "%d STAGE", config_.stage_break);
          value(config_.stage_break == factory.stage_break, line);
        }
        break;
      case 3: value(config_.language == 1, kLanguages[config_.language % 4]); break;
      case 4: value(config_.demo_sound == 0, kSwitch[config_.demo_sound & 1]); break;
      case 5: value(config_.show_help == 0, kSwitch[config_.show_help & 1]); break;
      default: break;
    }
  }
  if ((pressed_ & input::kTest) != 0 && ++service_item_ >= kGameItemCount) service_item_ = 0;
  if ((pressed_ & input::kService) != 0) service_game_select();
  // After every pass KOREAN (the blank EEPROM's) becomes ENGLISH.
  if (config_.language == 0) config_.language = 1;
}

void Machine::service_game_select() {
  switch (service_item_) {
    case 0: config_.game_mode = config_.game_mode == 0 ? 1 : 0; break;
    case 1: if (++config_.level > 2) config_.level = 0; break;
    case 2: if (++config_.stage_break > 4) config_.stage_break = 0; break;
    case 3: if (++config_.language > 3) config_.language = 0; break;
    case 4: config_.demo_sound = config_.demo_sound == 0 ? 1 : 0; break;
    case 5: config_.show_help = config_.show_help == 0 ? 1 : 0; break;
    case 6: factory_game(); break;
    case 7:
      eeprom_save();
      service_page_ = 0;
      break;
    case 8:
      // EXIT keeps the changes until the power goes off, without writing them.
      service_page_ = 0;
      break;
    default: break;
  }
}

void Machine::service_coin(Gl2D& gl) {
  ui_.text(gl, kTitleX, kTitleY, "COIN OPTION");
  // COIN1: coins a credit (0 FREE PLAY to 10); COIN2: credits a coin (1 to 9). The values
  // take their item's color (no green for the factory setting, unlike GAME OPTION).
  char line[32];
  for (int i = 0; i < 5; ++i) {
    const int y = kListY - kListStep * i;
    gl.color(i == service_item_ ? kRed : kWhite);
    ui_.text(gl, kOptionX, y, kCoinItems[i]);
    if (i == 0) {
      if (config_.coins_per_credit == 0) {
        ui_.text(gl, kValueX, y, "FREE PLAY");
      } else {
        std::snprintf(line, sizeof line, "1 CREDITS / %d COIN", config_.coins_per_credit);
        ui_.text(gl, kValueX, y, line);
      }
    } else if (i == 1) {
      if (config_.coin2 == 0) {
        ui_.text(gl, kValueX, y, "FREE PLAY");
      } else {
        std::snprintf(line, sizeof line, "%d CREDITS / 1 COIN", config_.coin2);
        ui_.text(gl, kValueX, y, line);
      }
    }
  }
  if ((pressed_ & input::kTest) != 0 && ++service_item_ >= 5) service_item_ = 0;
  if ((pressed_ & input::kService) == 0) return;
  switch (service_item_) {
    case 0: if (++config_.coins_per_credit > 10) config_.coins_per_credit = 0; break;
    case 1: if (++config_.coin2 > 9) config_.coin2 = 1; break;
    case 2: factory_coin(); break;
    case 3:
      eeprom_save();
      service_page_ = 0;
      break;
    case 4: service_page_ = 0; break;
    default: break;
  }
}

void Machine::service_bookkeeping(Gl2D& gl) {
  // BOOKKEEPING MENU: the counters, then RESET (asks first) and EXIT. These two pages compare
  // the whole input: TEST or SERVICE alone.
  ui_.text(gl, kTitleX, kTitleY, "BOOKKEEPING MENU");
  char line[32];
  // SERVICE first, then the two coin slots.
  std::snprintf(line, sizeof line, "SERVICE : %d", service_count_);
  ui_.text(gl, kItemX, kListY, line);
  std::snprintf(line, sizeof line, "COIN 1  : %d", coin1_count_);
  ui_.text(gl, kItemX, kListY - kListStep, line);
  std::snprintf(line, sizeof line, "COIN 2  : %d", coin2_count_);
  ui_.text(gl, kItemX, kListY - kListStep * 2, line);
  constexpr const char* kItems[2] = {"RESET", "EXIT"};
  for (int i = 0; i < 2; ++i) {
    gl.color(i == service_item_ ? kRed : kWhite);
    ui_.text(gl, kItemX, 0x120 - kListStep * i, kItems[i]);
  }
  if (pressed_ == input::kTest && ++service_item_ >= 2) service_item_ = 0;
  if (pressed_ != input::kService) return;
  if (service_item_ == 0) {
    service_page_ = kPageClear;
    clear_item_ = 1;  // NO
  } else {
    service_page_ = 0;
  }
}

void Machine::service_clear(Gl2D& gl) {
  // CLEAR BOOKKEEPING DATA ? YES empties the counters (in memory: they are written with the
  // next save, at the first stage's selection or SAVE AND EXIT); either goes back.
  ui_.text(gl, kTitleX, kTitleY, "BOOKKEEPING MENU");
  ui_.text(gl, 0xc4, kListY, "CLEAR BOOKKEEPING DATA ?");
  constexpr const char* kItems[2] = {"YES", "NO"};
  for (int i = 0; i < 2; ++i) {
    gl.color(i == clear_item_ ? kRed : kWhite);
    ui_.text(gl, 0xe4 + 0x60 * i, 0x138, kItems[i]);
  }
  if (pressed_ == input::kTest && ++clear_item_ >= 2) clear_item_ = 0;
  if (pressed_ != input::kService) return;
  if (clear_item_ == 0) coin1_count_ = coin2_count_ = service_count_ = 0;
  service_page_ = kPageBookkeeping;
}

void Machine::service_sound(Gl2D& gl) {
  // PREX 3's AUDIO plays the songs of STAGE.CFG's titles one after another;
  // EFFECT SOUND the effects 0 to 34; "#--" before the first.
  ui_.text(gl, kTitleX, kTitleY, "SOUND TEST");
  char line[32];
  for (int i = 0; i < 3; ++i) {
    const int y = kListY - kListStep * i;
    gl.color(i == service_item_ ? kRed : kWhite);
    ui_.text(gl, kItemX, y, kSoundItems[i]);
    const int value = i == 0 ? sound_track_ : i == 1 ? sound_effect_ : 0;
    if (i < 2) {
      if (value == -1) {
        std::snprintf(line, sizeof line, "#--");
      } else {
        std::snprintf(line, sizeof line, "#%02d", value);
      }
      ui_.text(gl, kCoinValueX, y, line);
    }
  }
  if (pressed_ == input::kTest) {
    host_.stop_track();
    host_.stop_sounds();
    if (++service_item_ >= 3) service_item_ = 0;
  }
  if (pressed_ != input::kService) return;
  if (service_item_ == 0) {
    const int count = static_cast<int>(stage_cfg_.titles.size());
    if (++sound_track_ >= count) sound_track_ = 0;
    host_.stop_track();
    if (sound_track_ < count) host_.play_track(stage_cfg_.titles[static_cast<std::size_t>(sound_track_)].id);
  } else if (service_item_ == 1) {
    if (++sound_effect_ >= kEffects) sound_effect_ = 0;
    host_.play_sound(sound_effect_, 0, true);
  } else {
    host_.stop_sounds();
    service_page_ = 0;
  }
}

}  // namespace piu
