// stage.cfg, the song lists and the stage's picture (state 13). PREX 3's selection is in
// select_px3.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {

StageCfg parse_stage_cfg(const std::string& text) {
  // strtok on " \n\r\t" for the first word of each line; a T line goes on with ":\n\r",
  // an S line with " \n\r\t". MODE keeps where each list starts (up to nine) and END closes them.
  StageCfg cfg;
  int modes = 0;
  int first[9] = {};
  std::size_t at = 0;
  const auto token = [](const std::string& line, std::size_t& i, const char* separators) {
    while (i < line.size() && std::strchr(separators, line[i]) != nullptr) ++i;
    std::size_t j = i;
    while (j < line.size() && std::strchr(separators, line[j]) == nullptr) ++j;
    std::string word = line.substr(i, j - i);
    i = j < line.size() ? j + 1 : j;
    return word;
  };
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    std::size_t i = 0;
    const std::string head = token(line, i, " \n\r\t");
    if (head == "S") {
      StageSong song;
      song.level = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xff;
      // PREX 3 keeps the level as written (PREX 2 took 10 off those over 11) and marks
      // every entry with one.
      if (song.level != 0) {
        song.flag = 1;
        song.id = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xffff;
      }
      cfg.songs.push_back(song);
    } else if (head == "T") {
      StageTitle title;
      title.id = std::atoi(token(line, i, ":\n\r").c_str());
      title.bpm = static_cast<float>(std::atof(token(line, i, ":\n\r").c_str()));
      title.name = token(line, i, ":\n\r");
      cfg.titles.push_back(title);
    } else if (head == "MODE") {
      if (modes <= 8) first[modes++] = static_cast<int>(cfg.songs.size());
    }
  }
  for (int k = 0; k < kLists; ++k) {
    if (k + 1 < modes) {
      cfg.first[k] = first[k];
      cfg.count[k] = first[k + 1] - first[k];
    }
  }
  return cfg;
}


// ---- State 13: the stage's picture, 40 frames.

void Machine::stage_picture(Gl2D& gl) {
  // PREX 3 shows it 40 frames (PREX 2: 90).
  draw_bga(gl, picture_, frame_count_++);
  if (frame_count_ < 40) return;
  frame_count_ = 0;
  state_ = 27;
}

// ---- The song list.

int Machine::list_wrap(int i) const {
  const int n = static_cast<int>(list_songs_.size());
  if (n == 0) return 0;
  if (i < 0) i += n;
  if (i >= n) i -= n;
  return ((i % n) + n) % n;
}

int Machine::list_song(int i) const {
  return list_songs_.empty() ? 0 : list_songs_[static_cast<std::size_t>(list_wrap(i))].id;
}

int Machine::list_level(int i) const {
  return list_songs_.empty() ? 0 : list_songs_[static_cast<std::size_t>(list_wrap(i))].level;
}

void Machine::build_list() {
  // The available songs of the list.
  list_songs_.clear();
  const int first = stage_cfg_.first[list_], count = stage_cfg_.count[list_];
  for (int i = 0; i < count; ++i) {
    const auto k = static_cast<std::size_t>(first + i);
    if (k < stage_cfg_.songs.size() && k < available_.size() && available_[k] != 0) {
      list_songs_.push_back(stage_cfg_.songs[k]);
    }
  }
}

}  // namespace piu
