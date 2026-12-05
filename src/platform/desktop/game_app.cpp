// Desktop game: window, keyboard, the machine and the setup screens.

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "core/calibration_screen.h"
#include "core/clock.h"
#include "core/frame_limiter.h"
#include "core/host.h"
#include "core/key_map.h"
#include "core/key_map_screen.h"
#include "core/machine.h"
#include "core/png.h"
#include "core/ui_atlas.h"
#include "extractor/formats.h"
#include "platform/desktop/audio.h"
#include "platform/desktop/bezel_data.h"
#include "platform/desktop/game_app.h"
#include "platform/desktop/library.h"
#include "render/gl.h"
#include "render/gl_renderer.h"

namespace piu::desktop {
namespace {

// The name of a key, the way the layout stores it. Empty for keys that cannot be assigned.
std::string key_code(SDL_Scancode code) {
  if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) return std::string("Key") + static_cast<char>('A' + (code - SDL_SCANCODE_A));
  if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) return std::string("Digit") + static_cast<char>('1' + (code - SDL_SCANCODE_1));
  if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9) return std::string("Numpad") + static_cast<char>('1' + (code - SDL_SCANCODE_KP_1));
  if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) return "F" + std::to_string(code - SDL_SCANCODE_F1 + 1);
  switch (code) {
    case SDL_SCANCODE_0: return "Digit0";
    case SDL_SCANCODE_KP_0: return "Numpad0";
    case SDL_SCANCODE_MINUS: return "Minus";
    case SDL_SCANCODE_EQUALS: return "Equal";
    case SDL_SCANCODE_LEFTBRACKET: return "BracketLeft";
    case SDL_SCANCODE_RIGHTBRACKET: return "BracketRight";
    case SDL_SCANCODE_BACKSLASH: return "Backslash";
    case SDL_SCANCODE_SEMICOLON: return "Semicolon";
    case SDL_SCANCODE_APOSTROPHE: return "Quote";
    case SDL_SCANCODE_GRAVE: return "Backquote";
    case SDL_SCANCODE_COMMA: return "Comma";
    case SDL_SCANCODE_PERIOD: return "Period";
    case SDL_SCANCODE_SLASH: return "Slash";
    case SDL_SCANCODE_SPACE: return "Space";
    case SDL_SCANCODE_RETURN: return "Enter";
    case SDL_SCANCODE_TAB: return "Tab";
    case SDL_SCANCODE_BACKSPACE: return "Backspace";
    case SDL_SCANCODE_LSHIFT: return "ShiftLeft";
    case SDL_SCANCODE_RSHIFT: return "ShiftRight";
    case SDL_SCANCODE_LCTRL: return "ControlLeft";
    case SDL_SCANCODE_RCTRL: return "ControlRight";
    case SDL_SCANCODE_LALT: return "AltLeft";
    case SDL_SCANCODE_RALT: return "AltRight";
    case SDL_SCANCODE_CAPSLOCK: return "CapsLock";
    case SDL_SCANCODE_UP: return "ArrowUp";
    case SDL_SCANCODE_DOWN: return "ArrowDown";
    case SDL_SCANCODE_LEFT: return "ArrowLeft";
    case SDL_SCANCODE_RIGHT: return "ArrowRight";
    case SDL_SCANCODE_INSERT: return "Insert";
    case SDL_SCANCODE_DELETE: return "Delete";
    case SDL_SCANCODE_HOME: return "Home";
    case SDL_SCANCODE_END: return "End";
    case SDL_SCANCODE_PAGEUP: return "PageUp";
    case SDL_SCANCODE_PAGEDOWN: return "PageDown";
    case SDL_SCANCODE_KP_ENTER: return "NumpadEnter";
    case SDL_SCANCODE_KP_PLUS: return "NumpadAdd";
    case SDL_SCANCODE_KP_MINUS: return "NumpadSubtract";
    case SDL_SCANCODE_KP_MULTIPLY: return "NumpadMultiply";
    case SDL_SCANCODE_KP_DIVIDE: return "NumpadDivide";
    case SDL_SCANCODE_KP_PERIOD: return "NumpadDecimal";
    default: return {};
  }
}

// The launcher closes as this window opens, and the system may then bring another application
// forward. For this long the window insists on being in front.
constexpr double kFocusClaimMs = 2000.0;
constexpr double kFocusRetryMs = 150.0;

// KeyMap's panels (0 down-left, 1 up-left, 2 center, 3 up-right, 4 down-right; 5-9 the
// right pad) in the 3rd's bits.
constexpr std::uint32_t kPanelBits[5] = {input::kDownLeft, input::kUpLeft, input::kCenter, input::kUpRight,
                                         input::kDownRight};

std::uint32_t panel_bit(int panel) {
  const std::uint32_t bit = kPanelBits[panel % 5];
  return panel < 5 ? bit : bit << input::kPlayer2Shift;
}

// The extracted library, as the engine asks for it ("png/81/pjs_b01", "bga/81"...).
class DesktopHost : public Host {
 public:
  DesktopHost(Library& library, GlRenderer& renderer, Audio& audio) : library_(library), renderer_(renderer), audio_(audio) {}

  std::optional<std::string> read_text(const std::string& path) override {
    // The charts live in their own table of the library, by stem.
    if (path.compare(0, 7, "charts/") == 0) {
      const std::filesystem::path* chart = library_.find_chart(path.substr(7));
      return chart != nullptr ? read_file(*chart) : std::nullopt;
    }
    const std::filesystem::path* file = library_.find(key(path));
    return file != nullptr ? read_file(*file) : std::nullopt;
  }

  Texture texture(const std::string& path) override {
    const auto cached = textures_.find(path);
    if (cached != textures_.end()) return cached->second;
    Texture texture;
    if (std::optional<Pixels> image = pixels(path)) {
      // No light lines along the pictures' edges when scaled up (see bleed_transparent and
      // bleeds_transparent). Not in upload(): the 3D backgrounds' models upload there, and some
      // are drawn without blending.
      if (bleeds_transparent(path)) bleed_transparent(*image);
      texture = upload(0, *image);
    }
    textures_.emplace(path, texture);
    return texture;
  }

  std::optional<Pixels> pixels(const std::string& path) override {
    const std::filesystem::path* file = library_.find(key(path));
    const std::optional<std::string> bytes = file != nullptr ? read_file(*file) : std::nullopt;
    if (!bytes) return std::nullopt;
    std::optional<extract::Image> image =
        extract::decode_stored_png(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size());
    if (!image) return std::nullopt;
    return Pixels{image->width, image->height, image->channels, std::move(image->pixels)};
  }

  Texture upload(TextureId id, const Pixels& image) override {
    if (id == 0) {
      id = renderer_.begin_texture();
    } else {
      glBindTexture(GL_TEXTURE_2D, id);
    }
    const GLenum format = image.channels == 4 ? GL_RGBA : GL_RGB;
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(format), image.width, image.height, 0, format, GL_UNSIGNED_BYTE,
                 image.data.data());
    return Texture{id, image.width, image.height};
  }

  // mp3/NNN.mp3 (AUDIO\NNN.AUD, the song's number) and mp3/dNNN.mp3 for the previews.
  // -1: select.AUD; -2: PREX 3's 83.AUD.
  void play_track(int track) override {
    play_mp3(track == kTrackResults ? std::string("83") : track < 0 ? std::string("select") : three_digits(track));
  }
  bool track_finished() override { return audio_.music_finished(); }
  void play_preview(int track) override { play_mp3("d" + three_digits(track)); }
  static std::string three_digits(int n) {
    std::string number = std::to_string(n);
    while (number.size() < 3) number.insert(0, 1, '0');
    return number;
  }
  void play_mp3(const std::string& stem) {
    const std::filesystem::path* file = library_.find("mp3:" + stem);
    if (file == nullptr || !audio_.play_music(*file, false)) audio_.stop_music();
  }

  void stop_track() override { audio_.stop_music(); }
  void stop_sounds() override { audio_.stop_sounds(); }

  // The EEPROM is a file of 0x80 bytes beside the library.
  std::optional<std::vector<std::uint8_t>> read_eeprom() override {
    const std::optional<std::string> bytes = read_file(eeprom_path());
    if (!bytes) return std::nullopt;
    return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
  }
  void write_eeprom(const std::vector<std::uint8_t>& bytes) override {
    std::FILE* file = std::fopen(eeprom_path().string().c_str(), "wb");
    if (file == nullptr) return;
    std::fwrite(bytes.data(), 1, bytes.size(), file);
    std::fclose(file);
  }

  void play_sound(int sound, int channel, bool loop) override {
    audio_.play_sound(sound | channel << 8 | (loop ? 1 : 0) << 16);
  }

 private:
  static std::filesystem::path eeprom_path() { return data_folder() / "eeprom.bin"; }

  // "png/81/pjs_b01" -> "png:81/pjs_b01"; "stage.cfg" -> "cfg:stage".
  static std::string key(const std::string& path) {
    if (path == "stage.cfg") return "cfg:stage";
    const std::size_t slash = path.find('/');
    if (slash == std::string::npos) return path;
    return path.substr(0, slash) + ":" + path.substr(slash + 1);
  }

  Library& library_;
  GlRenderer& renderer_;
  Audio& audio_;
  std::map<std::string, Texture> textures_;
};

class GameApp {
 public:
  GameExit run();
  GameExit run_calibration();
  GameExit run_key_map();

 private:
  bool start_video();
  bool create_window(const Settings& settings, int width, int height);
  double now() const;
  void claim_focus();
  void handle_key(const SDL_KeyboardEvent& key, bool down);
  bool wait_for_frame();
  void load_bezel();
  void after_swap(Uint64 before);

  SDL_Window* window_ = nullptr;
  Settings settings_;
  KeyMap keys_;
  Library library_;
  Audio audio_;
  GlRenderer renderer_;
  FrameLimiter limiter_;
  DrawList list_;
  std::set<int> held_;
  std::set<int> tapped_;  // panels pressed since the last frame
  Uint64 clock_base_ = 0;
  double clock_scale_ = 0.0;
  double focus_deadline_ = 0.0;
  double next_focus_try_ = 0.0;
  // The swap waits for the display, which refreshes at a multiple of 60 Hz: draw at once
  // and let it pace the frames (see wait_for_frame).
  bool vsync_display_ = false;
  bool display_paced_ = false;
  int fast_swaps_ = 0;
  // When the last swap returned, to measure how long each frame lasts on screen.
  Uint64 last_swap_ = 0;
  bool running_ = true;
  GameExit exit_ = GameExit::kQuit;
  int coins_waiting_ = 0;
  bool coin_held_ = false;
  // Keys are only seen when the loop looks, and waiting for the display can take a whole
  // frame: a key read now was pressed since the last look, so its time is the midpoint (as
  // in the 1st and 2nd). press_time_ is the first panel pressed since the last frame.
  double input_time_ = 0.0;
  double press_time_ = -1.0;
};

double GameApp::now() const { return static_cast<double>(SDL_GetPerformanceCounter() - clock_base_) * clock_scale_; }

bool GameApp::start_video() {
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
  SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) return false;
  clock_base_ = SDL_GetPerformanceCounter();
  clock_scale_ = 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
  return true;
}

// The frame of the CRT mode lives in Data/crt/bezel.png. The game writes the one it carries
// there the first time; if the player puts another PNG there, that one is used.
void GameApp::load_bezel() {
  namespace fs = std::filesystem;
  const auto apply = [&](const std::string& bytes) {
    const std::optional<RgbaImage> image =
        decode_png(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
    if (!image) return false;
    const std::optional<BezelHole> hole = find_bezel_hole(*image);
    if (!hole) return false;
    renderer_.set_bezel(*image, *hole);
    return true;
  };
  const fs::path path = data_folder() / "crt" / "bezel.png";
  std::error_code error;
  if (!fs::exists(path, error)) {
    fs::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(desktop::kBezelPng), static_cast<std::streamsize>(desktop::kBezelPngSize));
  }
  if (const std::optional<std::string> bytes = read_file(path)) {
    if (apply(*bytes)) return;
    std::fprintf(stderr, "%s has no see-through window; using the bezel that comes with the game.\n", path.string().c_str());
  }
  apply(std::string(reinterpret_cast<const char*>(desktop::kBezelPng), desktop::kBezelPngSize));
}

bool GameApp::create_window(const Settings& settings, int width, int height) {
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  // A depth buffer, as The Collection's port asked for its 3D tunnel (Perfect Collection
  // has none; nothing else uses it).
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
  const Uint32 mode = settings.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE;
  const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | mode;
  window_ = SDL_CreateWindow("Open It UP: The PREX 3 Reimplementation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
  if (window_ == nullptr) {
    // Some systems have no multisampling; the game looks the same otherwise.
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    window_ = SDL_CreateWindow("Open It UP: The PREX 3 Reimplementation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
  }
  if (window_ == nullptr || SDL_GL_CreateContext(window_) == nullptr) return false;
#if defined(_WIN32)
  if (!load_gl_functions()) return false;
#endif
  SDL_DisplayMode display{};
  const bool known_display = SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(window_), &display) == 0;
  const bool swap_set = SDL_GL_SetSwapInterval(known_display ? display_swap_interval(display.refresh_rate) : 1) == 0;
  vsync_display_ = swap_set && known_display && display_paces_60(display.refresh_rate);
  display_paced_ = vsync_display_;
  if (settings.fullscreen) SDL_ShowCursor(SDL_DISABLE);
  focus_deadline_ = now() + kFocusClaimMs;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  return true;
}

void GameApp::claim_focus() {
  const double time = now();
  if (time > focus_deadline_ || time < next_focus_try_) return;
  next_focus_try_ = time + kFocusRetryMs;
  if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0) return;
  bring_application_to_front();
  SDL_RaiseWindow(window_);
}

void GameApp::handle_key(const SDL_KeyboardEvent& key, bool down) {
  if (key.keysym.scancode == SDL_SCANCODE_ESCAPE && down) {
    exit_ = GameExit::kBackToLauncher;
    running_ = false;
    return;
  }
  if (key.repeat != 0) return;
  const int action = keys_.action_for(key_code(key.keysym.scancode));
  if (action == kKeyCoin1 || action == kKeyCoin2) {
    // The slot counts the coin once; the I/O TEST shows the switch while the key is held.
    if (down) ++coins_waiting_;
    coin_held_ = down;
    return;
  }
  if (action < 0) return;
  if (down && action < 10 && press_time_ < 0.0) press_time_ = input_time_;
  if (down) {
    held_.insert(action);
    // A tap shorter than a frame still reaches the game as one frame held.
    tapped_.insert(action);
  } else {
    held_.erase(action);
  }
}

bool GameApp::wait_for_frame() {
  // On a 60 Hz (or 120 Hz) display the swap already waits for the right refresh.
  if (display_paced_) return true;
  if (limiter_.due(now())) return true;
  SDL_Delay(1);
  return false;
}

void GameApp::after_swap(Uint64 before) {
  const Uint64 after = SDL_GetPerformanceCounter();
  const double ms = static_cast<double>(after - before) * clock_scale_;
  const double frame_ms = last_swap_ != 0 ? static_cast<double>(after - last_swap_) * clock_scale_ : 1000.0;
  last_swap_ = after;
  if (display_paced_) {
    // A display that keeps the game at 60 returns from each swap about 16.7 ms after the
    // last one. Sooner means the game is running above 60: a hidden window, vsync turned off
    // by the system, or a 120 Hz display whose driver waits for one refresh instead of two.
    // Go back to the limiter until the display waits again.
    fast_swaps_ = frame_ms < 14.0 ? fast_swaps_ + 1 : 0;
    if (fast_swaps_ >= 10) display_paced_ = false;
    return;
  }
  if (ms < 2.0) SDL_Delay(1);
}

GameExit GameApp::run() {
  if (!start_video()) return GameExit::kFailed;
  const auto fail = [&](const std::string& reason) {
    std::fprintf(stderr, "%s %s\n", reason.c_str(), SDL_GetError());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Open It UP PREX 3", reason.c_str(), window_);
    audio_.close();
    SDL_Quit();
    return GameExit::kFailed;
  };
  settings_ = load_settings();
  if (!read_library_state().ready || !library_.open()) return fail("The game has not been extracted yet.");
  // Adaptive opens the window with the shape of the screen.
  int window_width = settings_.aspect == 1 ? 1280 : 960;
  SDL_DisplayMode desktop{};
  if (settings_.aspect == 2 && SDL_GetDesktopDisplayMode(0, &desktop) == 0 && desktop.h > 0) {
    window_width = static_cast<int>(720.0 * desktop.w / desktop.h + 0.5);
  }
  if (!create_window(settings_, window_width, 720)) return fail("The game window could not be opened.");
  if (!renderer_.init()) return fail("OpenGL could not be started.");
  renderer_.set_aspect(settings_.aspect);
  renderer_.set_crt_filter(settings_.effective_crt_filter());
  if (settings_.effective_crt_filter() == 2) load_bezel();
  audio_.open();
  for (int i = 0; i < 256; ++i) {
    if (const auto* path = library_.find("sfx:" + std::to_string(i))) audio_.load_sound(i, *path);
  }
  keys_ = KeyMap::parse(settings_.keys).value_or(KeyMap());

  DesktopHost host(library_, renderer_, audio_);
  Machine machine(host);
  machine.set_auto_play(settings_.auto_play);
  machine.set_festival_date(settings_.festival_date);
  machine.set_steady_hud(settings_.steady_hud);
  if (!machine.power_on()) return fail("The game could not start: " + machine.error() + ".");

  double last_poll = now();
  while (running_) {
    claim_focus();
    const double polled_at = now();
    input_time_ = (last_poll + polled_at) / 2.0;
    last_poll = polled_at;
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        running_ = false;
      } else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
        handle_key(event.key, event.type == SDL_KEYDOWN);
      } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        held_.clear();
        coin_held_ = false;
      } else if (event.type == SDL_WINDOWEVENT &&
                 (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || event.window.event == SDL_WINDOWEVENT_SHOWN ||
                  event.window.event == SDL_WINDOWEVENT_RESTORED)) {
        display_paced_ = vsync_display_;
        fast_swaps_ = 0;
      }
    }
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    for (; coins_waiting_ > 0; --coins_waiting_) machine.coin();
    std::uint32_t bits = 0;
    for (const int action : tapped_) {
      if (action >= 0 && action < 10) bits |= panel_bit(action);
    }
    tapped_.clear();
    for (const int action : held_) {
      if (action >= 0 && action < 10) bits |= panel_bit(action);
      else if (action == kKeyTest) bits |= input::kTest;
      else if (action == kKeyService) bits |= input::kService;
      else if (action == kKeyClear) bits |= input::kClear;
    }
    if (coin_held_) bits |= input::kCoin;
    machine.set_held(bits);
    // The song's clock follows the music less the player's calibration (audioOffset).
    const double time = now();
    const double music = audio_.music_ms(time);
    machine.set_time(time, music >= 0.0, music - static_cast<double>(settings_.audio_offset_ms),
                     press_time_ >= 0.0 ? press_time_ : time);
    press_time_ = -1.0;
    machine.frame(list_);
    int width = 1;
    int height = 1;
    SDL_GL_GetDrawableSize(window_, &width, &height);
    renderer_.render(list_, std::max(1, width), std::max(1, height));
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }
  audio_.close();
  SDL_Quit();
  return exit_;
}

GameExit GameApp::run_calibration() {
  // The 1st's and 2nd's screen: a click track of the engine's own, 20 taps, the offset saved
  // in settings.json. Not part of the original game.
  if (!start_video()) return GameExit::kFailed;
  settings_ = load_settings();
  Settings windowed = settings_;
  windowed.fullscreen = false;
  if (!create_window(windowed, 640, 480) || !renderer_.init()) {
    SDL_Quit();
    return GameExit::kFailed;
  }
  audio_.open();
  const UiAtlas atlas = make_ui_atlas();
  const Texture atlas_texture{renderer_.begin_texture(), atlas.width, atlas.height};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlas.width, atlas.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.rgba.data());
  CalibrationScreen screen(settings_.audio_offset_ms, settings_.language == "es", atlas_texture);
  const std::string track = make_click_track();
  FixedClock clock;
  bool clock_running = false;
  bool beating = false;
  double last_poll = now();
  while (screen.result() == CalibrationScreen::Result::kRunning) {
    claim_focus();
    const double polled_at = now();
    const double pressed_at = (last_poll + polled_at) / 2.0;
    last_poll = polled_at;
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        audio_.close();
        SDL_Quit();
        return GameExit::kQuit;
      }
      if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
        if (event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
          screen.cancel();
        } else if (clock_running) {
          screen.tap(clock.song_ms_at(pressed_at));
        }
      } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        int width = 1;
        int height = 1;
        SDL_GetWindowSize(window_, &width, &height);
        float x = 0.0f;
        float y = 0.0f;
        renderer_.to_screen(static_cast<float>(event.button.x), static_cast<float>(event.button.y), width, height, x, y);
        screen.click(x, y);
      }
    }
    const bool wanted = screen.wants_audio();
    if (wanted && !beating) audio_.play_music_data(track, true);
    if (!wanted && beating) audio_.stop_music();
    beating = wanted;
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    const double time = now();
    const double music = beating ? audio_.music_ms(time) : -1.0;
    // The same clock as a song, so what it measures is what a song needs.
    if (music < 0.0) {
      clock_running = false;
    } else if (clock_running) {
      clock.resync(time, music);
    } else {
      clock.start(time, music);
      clock_running = true;
    }
    list_.clear();
    screen.draw(list_);
    int width = 1;
    int height = 1;
    SDL_GL_GetDrawableSize(window_, &width, &height);
    renderer_.render(list_, std::max(1, width), std::max(1, height));
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }
  if (screen.result() == CalibrationScreen::Result::kSaved) {
    settings_.audio_offset_ms = screen.offset_ms();
    save_settings(settings_);
  }
  audio_.close();
  SDL_Quit();
  return GameExit::kBackToLauncher;
}

GameExit GameApp::run_key_map() {
  // The 1st's and 2nd's screen: the two pads drawn, a click on an input and then its key.
  // Saved in settings.json as "keys". Not part of the original game.
  if (!start_video()) return GameExit::kFailed;
  settings_ = load_settings();
  Settings windowed = settings_;
  windowed.fullscreen = false;
  if (!create_window(windowed, 640, 480) || !renderer_.init()) {
    SDL_Quit();
    return GameExit::kFailed;
  }
  const UiAtlas atlas = make_ui_atlas();
  const Texture atlas_texture{renderer_.begin_texture(), atlas.width, atlas.height};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlas.width, atlas.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.rgba.data());
  KeyMapScreen screen(KeyMap::parse(settings_.keys).value_or(KeyMap()), settings_.language == "es", atlas_texture);
  while (screen.result() == KeyMapScreen::Result::kRunning) {
    claim_focus();
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        SDL_Quit();
        return GameExit::kQuit;
      }
      if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
        const std::string code =
            event.key.keysym.scancode == SDL_SCANCODE_ESCAPE ? "Escape" : key_code(event.key.keysym.scancode);
        if (!code.empty()) screen.press_key(code);
      } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        int width = 1;
        int height = 1;
        SDL_GetWindowSize(window_, &width, &height);
        float x = 0.0f;
        float y = 0.0f;
        renderer_.to_screen(static_cast<float>(event.button.x), static_cast<float>(event.button.y), width, height, x, y);
        screen.click(x, y);
      }
    }
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    list_.clear();
    screen.draw(list_);
    int width = 1;
    int height = 1;
    SDL_GL_GetDrawableSize(window_, &width, &height);
    renderer_.render(list_, std::max(1, width), std::max(1, height));
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }
  if (screen.result() == KeyMapScreen::Result::kSaved) {
    settings_.keys = screen.keys().serialize();
    save_settings(settings_);
  }
  SDL_Quit();
  return GameExit::kBackToLauncher;
}

}  // namespace

GameExit run_key_map() {
  GameApp app;
  return app.run_key_map();
}

GameExit run_calibration() {
  GameApp app;
  return app.run_calibration();
}

GameExit run_game() {
  GameApp app;
  return app.run();
}

}  // namespace piu::desktop
