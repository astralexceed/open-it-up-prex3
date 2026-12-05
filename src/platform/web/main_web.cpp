// The web version: the same Machine as the desktop, run by the page (web/shell.html).
//
// The library lives in the browser's private storage (OPFS), which can only be read
// asynchronously. The machine reads its files the moment it needs them, as the original
// did from its CD, so the build uses Asyncify: a read pauses the frame until the browser
// has the bytes. The page therefore calls piu_power_on and piu_frame with ccall's
// {async: true} and waits for each before calling again.

#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/png.h"
#include "core/calibration_screen.h"
#include "core/clock.h"
#include "core/frame_limiter.h"
#include "core/host.h"
#include "core/key_map.h"
#include "core/key_map_screen.h"
#include "core/machine.h"
#include "core/ui_atlas.h"
#include "extractor/formats.h"
#include "render/gl.h"
#include "render/gl_renderer.h"

// The page keeps the library index and the audio. Each of these is a function the page
// defines on window before the engine starts.

// A file of the library by its key ("png:81/pjs_b01", "chart:tasha_e1"...): a block of
// malloc'd memory, its length in the first 4 bytes, or 0 when it is missing.
EM_ASYNC_JS(void*, js_read_file, (const char* key), {
  const bytes = await window.piuReadFile(UTF8ToString(key));
  if (!bytes) return 0;
  const pointer = _malloc(bytes.length + 4);
  new DataView(HEAPU8.buffer).setUint32(pointer, bytes.length, true);
  HEAPU8.set(bytes, pointer + 4);
  return pointer;
});
EM_JS(void, js_play_track, (int track), { window.piuPlayTrack(track); });
EM_JS(void, js_stop_track, (), { window.piuStopTrack(); });
EM_JS(int, js_track_finished, (), { return window.piuTrackFinished ? (window.piuTrackFinished() ? 1 : 0) : 0; });
EM_JS(void, js_play_preview, (int track), { window.piuPlayPreview(track); });
EM_JS(void, js_play_sound, (int code), { window.piuPlaySound(code); });
EM_JS(void, js_stop_sounds, (), { window.piuStopSounds(); });
// The EEPROM, kept by the page in localStorage. Same block format as js_read_file.
EM_JS(void*, js_read_eeprom, (), {
  const bytes = window.piuReadEeprom();
  if (!bytes) return 0;
  const pointer = _malloc(bytes.length + 4);
  new DataView(HEAPU8.buffer).setUint32(pointer, bytes.length, true);
  HEAPU8.set(bytes, pointer + 4);
  return pointer;
});
EM_JS(void, js_write_eeprom, (const void* data, int size), {
  window.piuWriteEeprom(HEAPU8.slice(data, data + size));
});

namespace {

std::optional<std::string> take_block(void* block) {
  if (block == nullptr) return std::nullopt;
  std::uint32_t size = 0;
  std::memcpy(&size, block, 4);
  std::string bytes(static_cast<const char*>(block) + 4, size);
  std::free(block);
  return bytes;
}

// "png/81/pjs_b01" -> "png:81/pjs_b01"; "charts/x" -> "chart:x"; "stage.cfg" -> "cfg:stage".
std::string library_key(const std::string& path) {
  if (path == "stage.cfg") return "cfg:stage";
  if (path.compare(0, 7, "charts/") == 0) return "chart:" + path.substr(7);
  const std::size_t slash = path.find('/');
  if (slash == std::string::npos) return path;
  return path.substr(0, slash) + ":" + path.substr(slash + 1);
}

class WebHost : public piu::Host {
 public:
  explicit WebHost(piu::GlRenderer& renderer) : renderer_(renderer) {}

  std::optional<std::string> read_text(const std::string& path) override {
    return take_block(js_read_file(library_key(path).c_str()));
  }

  // Kept between launches: the textures stay in the page's WebGL context.
  piu::Texture texture(const std::string& path) override {
    const auto cached = textures_.find(path);
    if (cached != textures_.end()) return cached->second;
    piu::Texture texture;
    if (std::optional<piu::Pixels> image = pixels(path)) {
      // No light lines along the pictures' edges when scaled up (see bleed_transparent and
      // bleeds_transparent). Not in upload(): the 3D backgrounds' models upload there, and some
      // are drawn without blending.
      if (piu::bleeds_transparent(path)) piu::bleed_transparent(*image);
      texture = upload(0, *image);
    }
    textures_.emplace(path, texture);
    return texture;
  }

  std::optional<piu::Pixels> pixels(const std::string& path) override {
    const std::optional<std::string> bytes = take_block(js_read_file(library_key(path).c_str()));
    if (!bytes) return std::nullopt;
    std::optional<piu::extract::Image> image =
        piu::extract::decode_stored_png(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size());
    if (!image) return std::nullopt;
    return piu::Pixels{image->width, image->height, image->channels, std::move(image->pixels)};
  }

  piu::Texture upload(piu::TextureId id, const piu::Pixels& image) override {
    if (id == 0) {
      id = renderer_.begin_texture();
    } else {
      glBindTexture(GL_TEXTURE_2D, id);
    }
    const GLenum format = image.channels == 4 ? GL_RGBA : GL_RGB;
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(format), image.width, image.height, 0, format, GL_UNSIGNED_BYTE,
                 image.data.data());
    return piu::Texture{id, image.width, image.height};
  }

  void play_track(int track) override { js_play_track(track); }
  bool track_finished() override { return js_track_finished() != 0; }
  void play_preview(int track) override { js_play_preview(track); }
  void stop_track() override { js_stop_track(); }
  void play_sound(int sound, int channel, bool loop) override {
    js_play_sound(sound | channel << 8 | (loop ? 1 : 0) << 16);
  }
  void stop_sounds() override { js_stop_sounds(); }

  std::optional<std::vector<std::uint8_t>> read_eeprom() override {
    const std::optional<std::string> bytes = take_block(js_read_eeprom());
    if (!bytes) return std::nullopt;
    return std::vector<std::uint8_t>(bytes->begin(), bytes->end());
  }
  void write_eeprom(const std::vector<std::uint8_t>& bytes) override {
    js_write_eeprom(bytes.data(), static_cast<int>(bytes.size()));
  }

 private:
  piu::GlRenderer& renderer_;
  std::map<std::string, piu::Texture> textures_;
};

// KeyMap's panels (0 down-left, 1 up-left, 2 center, 3 up-right, 4 down-right; 5-9 the
// right pad) in the 3rd's bits.
constexpr std::uint32_t kPanelBits[5] = {piu::input::kDownLeft, piu::input::kUpLeft, piu::input::kCenter,
                                         piu::input::kUpRight, piu::input::kDownRight};

std::uint32_t panel_bit(int panel) {
  const std::uint32_t bit = kPanelBits[panel % 5];
  return panel < 5 ? bit : bit << piu::input::kPlayer2Shift;
}

struct Engine {
  piu::GlRenderer renderer;
  piu::DrawList list;
  piu::FrameLimiter limiter;
  WebHost host{renderer};
  std::unique_ptr<piu::Machine> machine;
  std::string error;
  int audio_offset_ms = 0;
  bool auto_play = false;
  bool steady_hud = false;
  bool festival_date = false;
  // The inputs held, as the desktop counts them (actions of KeyMap).
  std::set<int> held;
  int coins_waiting = 0;
  bool coin_held = false;
  double press_time = -1.0;

  piu::Texture atlas;
  std::optional<piu::KeyMapScreen> key_map;
  std::string key_text;
  std::optional<piu::CalibrationScreen> calibration;
  std::string calibration_track;
  piu::FixedClock calibration_clock;
  bool calibration_clock_running = false;
};

Engine* engine = nullptr;

void make_atlas() {
  if (engine->atlas.valid()) return;
  const piu::UiAtlas atlas = piu::make_ui_atlas();
  engine->atlas = {engine->renderer.begin_texture(), atlas.width, atlas.height};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, atlas.width, atlas.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.rgba.data());
}

void to_screen(double px, double py, int width, int height, float& x, float& y) {
  engine->renderer.to_screen(static_cast<float>(px), static_cast<float>(py), width, height, x, y);
}

}  // namespace

extern "C" {

// Creates the WebGL 2 context on #canvas. 0 when the browser cannot.
EMSCRIPTEN_KEEPALIVE int piu_start() {
  EmscriptenWebGLContextAttributes attributes;
  emscripten_webgl_init_context_attributes(&attributes);
  attributes.majorVersion = 2;
  attributes.minorVersion = 0;
  attributes.alpha = 0;
  attributes.depth = 1;
  attributes.stencil = 0;
  attributes.antialias = 1;
  const EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_create_context("#canvas", &attributes);
  if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS) return 0;
  engine = new Engine();
  if (!engine->renderer.init()) return 0;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  return 1;
}

// 0: Original (4:3). 1: Widescreen (16:9). 2: Adaptive, the whole canvas (port option).
EMSCRIPTEN_KEEPALIVE void piu_set_wide(int aspect) { engine->renderer.set_aspect(aspect); }
// Screen filter (port option). 0: none. 1: CRT. 2: CRT inside the bezel (with widescreen).
EMSCRIPTEN_KEEPALIVE void piu_set_crt_filter(int filter) { engine->renderer.set_crt_filter(filter); }
// The bezel, a PNG with a see-through window. 1 if it can be used.
EMSCRIPTEN_KEEPALIVE int piu_set_bezel(const char* png, int size) {
  if (png == nullptr || size <= 0) return 0;
  const std::optional<piu::RgbaImage> image =
      piu::decode_png(reinterpret_cast<const std::uint8_t*>(png), static_cast<std::size_t>(size));
  if (!image) return 0;
  const std::optional<piu::BezelHole> hole = piu::find_bezel_hole(*image);
  if (!hole) return 0;
  engine->renderer.set_bezel(*image, *hole);
  return 1;
}
// How late, in ms, the player hears the music (the calibration).
EMSCRIPTEN_KEEPALIVE void piu_set_audio_offset(int ms) { engine->audio_offset_ms = ms; }
// AUTO PLAY (port option): every arrow PERFECT. Takes effect at the next power-on.
EMSCRIPTEN_KEEPALIVE void piu_set_auto_play(int on) { engine->auto_play = on != 0; }
// Anti screen burn (port option): no flickering life bar or DEMO. Takes effect at once.
EMSCRIPTEN_KEEPALIVE void piu_set_steady_hud(int on) {
  engine->steady_hud = on != 0;
  if (engine->machine) engine->machine->set_steady_hud(engine->steady_hud);
}

// Family Festival date (port option): the machine's date is 27 December 2000. Takes effect at
// the next power-on.
EMSCRIPTEN_KEEPALIVE void piu_set_festival_date(int on) { engine->festival_date = on != 0; }

// Turns the machine on: reads the EEPROM and the files of the first screens. Async.
EMSCRIPTEN_KEEPALIVE int piu_power_on() {
  engine->machine = std::make_unique<piu::Machine>(engine->host);
  engine->machine->set_auto_play(engine->auto_play);
  engine->machine->set_steady_hud(engine->steady_hud);
  engine->machine->set_festival_date(engine->festival_date);
  engine->held.clear();
  engine->coins_waiting = 0;
  engine->coin_held = false;
  engine->press_time = -1.0;
  if (!engine->machine->power_on()) {
    engine->error = engine->machine->error();
    engine->machine.reset();
    return 0;
  }
  return 1;
}
EMSCRIPTEN_KEEPALIVE const char* piu_error() { return engine->error.c_str(); }
// Back to the launcher: the machine is turned off (its credits were only in RAM).
EMSCRIPTEN_KEEPALIVE void piu_power_off() { engine->machine.reset(); }

// A key of the layout went down or up: action of KeyMap (panels 0-9, then the buttons).
// time_ms is the event's own time, on the clock of piu_frame.
EMSCRIPTEN_KEEPALIVE void piu_input(int action, int down, double time_ms) {
  if (action == piu::kKeyCoin1 || action == piu::kKeyCoin2) {
    // The slot counts the coin once; the I/O TEST shows the switch while the key is held.
    if (down != 0) ++engine->coins_waiting;
    engine->coin_held = down != 0;
    return;
  }
  if (action < 0 || action >= static_cast<int>(piu::kKeyActions)) return;
  if (down != 0 && action < 10 && engine->press_time < 0.0) engine->press_time = time_ms;
  if (down != 0) engine->held.insert(action);
  else engine->held.erase(action);
}
// The page lost the keyboard: nothing stays held.
EMSCRIPTEN_KEEPALIVE void piu_release_all() {
  engine->held.clear();
  engine->coin_held = false;
}

// Returns the layout if the saved text is valid, or the default one.
EMSCRIPTEN_KEEPALIVE const char* piu_keymap_normalize(const char* text) {
  engine->key_text = piu::KeyMap::parse(text).value_or(piu::KeyMap()).serialize();
  return engine->key_text.c_str();
}
EMSCRIPTEN_KEEPALIVE void piu_keymap_open(const char* text, int spanish) {
  make_atlas();
  engine->key_map.emplace(piu::KeyMap::parse(text).value_or(piu::KeyMap()), spanish != 0, engine->atlas);
}
EMSCRIPTEN_KEEPALIVE void piu_keymap_key(const char* code) {
  if (engine->key_map) engine->key_map->press_key(code);
}
EMSCRIPTEN_KEEPALIVE void piu_keymap_click(double px, double py, int width, int height) {
  if (!engine->key_map) return;
  float x = 0.0f;
  float y = 0.0f;
  to_screen(px, py, width, height, x, y);
  engine->key_map->click(x, y);
}
// 0 still open, 1 saved, 2 cancelled.
EMSCRIPTEN_KEEPALIVE int piu_keymap_finished() {
  return engine->key_map ? static_cast<int>(engine->key_map->result()) : 0;
}
EMSCRIPTEN_KEEPALIVE const char* piu_keymap_result() {
  engine->key_text = engine->key_map ? engine->key_map->keys().serialize() : "";
  return engine->key_text.c_str();
}
EMSCRIPTEN_KEEPALIVE void piu_keymap_close() { engine->key_map.reset(); }

// The audio calibration of the 1st and 2nd. The first two give the WAV with its beat.
EMSCRIPTEN_KEEPALIVE const char* piu_calibration_track() {
  if (engine->calibration_track.empty()) engine->calibration_track = piu::make_click_track();
  return engine->calibration_track.data();
}
EMSCRIPTEN_KEEPALIVE int piu_calibration_track_size() {
  piu_calibration_track();
  return static_cast<int>(engine->calibration_track.size());
}
EMSCRIPTEN_KEEPALIVE void piu_calibration_open(int current_ms, int spanish) {
  make_atlas();
  engine->calibration.emplace(current_ms, spanish != 0, engine->atlas);
  engine->calibration_clock_running = false;
}
EMSCRIPTEN_KEEPALIVE void piu_calibration_tap(double time_ms) {
  if (engine->calibration && engine->calibration_clock_running) {
    engine->calibration->tap(engine->calibration_clock.song_ms_at(time_ms));
  }
}
EMSCRIPTEN_KEEPALIVE void piu_calibration_cancel() {
  if (engine->calibration) engine->calibration->cancel();
}
EMSCRIPTEN_KEEPALIVE void piu_calibration_click(double px, double py, int width, int height) {
  if (!engine->calibration) return;
  float x = 0.0f;
  float y = 0.0f;
  to_screen(px, py, width, height, x, y);
  engine->calibration->click(x, y);
}
EMSCRIPTEN_KEEPALIVE int piu_calibration_wants_audio() {
  return engine->calibration && engine->calibration->wants_audio() ? 1 : 0;
}
// 0 running, 1 saved, 2 cancelled.
EMSCRIPTEN_KEEPALIVE int piu_calibration_finished() {
  return engine->calibration ? static_cast<int>(engine->calibration->result()) : 0;
}
EMSCRIPTEN_KEEPALIVE int piu_calibration_result() {
  return engine->calibration ? engine->calibration->offset_ms() : 0;
}
EMSCRIPTEN_KEEPALIVE void piu_calibration_close() {
  engine->calibration.reset();
  engine->calibration_track.clear();
  engine->calibration_track.shrink_to_fit();
}

// 1 when the next frame may be drawn (60 per second on any display).
EMSCRIPTEN_KEEPALIVE int piu_frame_due(double now_ms) { return engine->limiter.due(now_ms) ? 1 : 0; }

// One frame of whatever is open. music_ms is the position of the music, or negative when
// none is playing. Async: the machine may pause it to read a file.
EMSCRIPTEN_KEEPALIVE void piu_frame(double now_ms, double music_ms, int width, int height) {
  engine->list.clear();
  if (engine->calibration) {
    // The same clock as a song, so what it measures is what a song needs.
    if (music_ms < 0.0) {
      engine->calibration_clock_running = false;
    } else if (engine->calibration_clock_running) {
      engine->calibration_clock.resync(now_ms, music_ms);
    } else {
      engine->calibration_clock.start(now_ms, music_ms);
      engine->calibration_clock_running = true;
    }
    engine->calibration->draw(engine->list);
  } else if (engine->key_map) {
    engine->key_map->draw(engine->list);
  } else if (engine->machine) {
    piu::Machine& machine = *engine->machine;
    for (; engine->coins_waiting > 0; --engine->coins_waiting) machine.coin();
    std::uint32_t bits = 0;
    for (const int action : engine->held) {
      if (action >= 0 && action < 10) bits |= panel_bit(action);
      else if (action == piu::kKeyTest) bits |= piu::input::kTest;
      else if (action == piu::kKeyService) bits |= piu::input::kService;
      else if (action == piu::kKeyClear) bits |= piu::input::kClear;
    }
    if (engine->coin_held) bits |= piu::input::kCoin;
    machine.set_held(bits);
    // The song's clock follows the music less the player's calibration (audioOffset).
    machine.set_time(now_ms, music_ms >= 0.0, music_ms - static_cast<double>(engine->audio_offset_ms),
                     engine->press_time >= 0.0 ? engine->press_time : now_ms);
    engine->press_time = -1.0;
    machine.frame(engine->list);
  }
  engine->renderer.render(engine->list, std::max(1, width), std::max(1, height));
}

}  // extern "C"

int main() { return 0; }
