// Extracted game files and saved settings on disk.

#pragma once

#include <array>
#include <vector>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>

namespace piu::desktop {

// What the launcher chooses and the game uses. It stays on disk between runs.
struct Settings {
  std::string language = "en";
  // 0: Original (4:3). 1: Widescreen (16:9). 2: Adaptive, the whole screen whatever its
  // shape (port option). Saved as "wide", which older versions read as a yes or no.
  int aspect = 0;
  // Screen filter (port option). 0: none. 1: CRT Filter. 2: CRT Filter (Bezel), only with
  // widescreen; with the other shapes it is a plain CRT Filter.
  int crt_filter = 0;
  int effective_crt_filter() const { return crt_filter == 2 && aspect != 1 ? 1 : crt_filter; }
  bool fullscreen = false;
  // The key of each input, as KeyMap saves it. Empty means the default layout.
  std::string keys;
  // How late, in ms, the player hears the music.
  int audio_offset_ms = 0;
  // AUTO PLAY (port option): the machine steps every arrow, all of them PERFECT.
  bool auto_play = false;
  // Anti screen burn (port option): the life bar and DEMO do not flicker.
  bool steady_hud = false;
  // Family Festival date (port option): the machine's date is 27 December 2000.
  bool festival_date = false;
};

Settings load_settings();
bool save_settings(const Settings& settings);

// The folder next to the application that holds the extracted game and the settings.
std::filesystem::path data_folder();

struct LibraryState {
  bool ready = false;
  bool sounds_ready = false;
  std::string source;  // Name of the CHD it came from.
};
LibraryState read_library_state();

using Progress = std::function<void(int percent)>;
// Both return an empty string, or a short code the launcher turns into a message.
// Any CHD: its name does not matter, its contents are checked.
std::string extract_game(const std::filesystem::path& chd, const Progress& progress);
std::string extract_sounds(const std::filesystem::path& rom, const Progress& progress);

// The extracted files, by the keys the engine asks for ("png:arrow01", "wav:track02"...).
class Library {
 public:
  bool open();
  const std::filesystem::path* find(const std::string& key) const;
  const std::filesystem::path* find_chart(const std::string& stem) const;
  bool has(const std::string& key) const { return find(key) != nullptr; }

 private:
  std::unordered_map<std::string, std::filesystem::path> files_;
  std::unordered_map<std::string, std::filesystem::path> charts_;
};

std::optional<std::string> read_file(const std::filesystem::path& path);

}  // namespace piu::desktop
