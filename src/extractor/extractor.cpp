// The list of extraction tasks, run one file at a time.

#include "extractor/extractor.h"

#include "extractor/extra_formats.h"
#include "extractor/pr2_formats.h"
#include "extractor/se_formats.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace piu::extract {
namespace {

constexpr double kAudioWeightPerByte = 1.0 / 400000.0;

// Lower case, and safe as a file name everywhere: a byte that is not printable ASCII or that
// a file system refuses becomes %XX. Two notes in the 3D BGAs taken from EXTRA (908 and 919)
// have Korean names in EUC-KR, which macOS does not accept as a file name; nothing reads them.
std::string lower(const std::string& text) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if (c < 0x20 || c > 0x7e || std::strchr("\\/:*?\"<>|", c) != nullptr) {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 15];
    } else {
      out += static_cast<char>(std::tolower(c));
    }
  }
  return out;
}

std::string stem_of(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  return lower(dot == std::string::npos ? name : name.substr(0, dot));
}

bool has_suffix(const std::string& name, const char* suffix) {
  const std::string lowered = lower(name);
  const std::string wanted = suffix;
  return lowered.size() >= wanted.size() && lowered.compare(lowered.size() - wanted.size(), wanted.size(), wanted) == 0;
}

Bytes to_bytes(const std::string& text) { return Bytes(text.begin(), text.end()); }

}  // namespace

bool Extractor::fail(const std::string& message) {
  error_ = message;
  return false;
}

void Extractor::add_task(double weight, std::function<bool(OutputFile&)> run) {
  total_weight_ += weight;
  tasks_.push_back({weight, std::move(run)});
}

bool Extractor::open(std::unique_ptr<ByteSource> source) {
  if (!cd_.open(std::move(source), error_)) return false;
  return prepare();
}

// Library layout (The PREX 2):
//   stage.cfg, piu.bin
//   png/<res>/<stem>.png      textures inside Piu/BGA/<res>.DAT (RES v3 or F2's container)
//   png/title/<stem>.png      Piu/TITLE/*.PNZ (encrypted 640x480 PNGs)
//   spr/<res>/<name>          .SPR and .SP2 inside each RES .DAT, as they are
//   bga/<res>.json            the 2D BGA inside each RES .DAT
//   f2/<res>/<name>.f2        F2's containers (the 3D BGAs of the songs taken from EXTRA, 901
//                             to 922, byte for byte The PREX's), every file but the PNGs as it is
//   charts/<stem>.json        Piu/STEP/*.STX, each kind of chart as the game holds it
//   mp3/<stem>.mp3            Piu/AUDIO/*.AUD (encrypted MP3): nnn = song, dnnn = preview
// The program's version string tells the PREX 2 from the other discs of its engine.
bool Extractor::prepare() {
  const auto copy_file = [this](const std::string& path, const std::string& name, double weight) {
    add_task(weight, [this, path, name](OutputFile& out) {
      auto file = cd_.read_file(path);
      if (!file) return fail("wrong-disc");
      out = {name, std::move(*file)};
      return true;
    });
  };
  const std::string data = "Piu";
  if (cd_.list(data + "/BGA").empty() || !cd_.read_file(data + "/BGA/R_WARN.DAT")) return fail("wrong-disc");
  auto exe = cd_.read_file("Piu/PIU.EXE");
  if (!exe) return fail("wrong-disc");
  static constexpr char kVersion[] = "PUMP IT UP (PREX 3 / %d)";
  if (std::search(exe->begin(), exe->end(), kVersion, kVersion + sizeof kVersion - 1) == exe->end()) return fail("wrong-disc");
  // The lock chip is emulated; its transform must answer this program's own test.
  auto lock = pr2_lock(*exe);
  if (!lock) return fail("wrong-disc");
  lock_ = *lock;

  copy_file("Piu/STAGE.CFG", "stage.cfg", 1.0);
  copy_file("Piu/PIU.BIN", "piu.bin", 1.0);

  for (const IsoEntry& container : cd_.list(data + "/BGA")) {
    if (!has_suffix(container.name, ".dat")) continue;
    auto bytes = cd_.read_file(data + "/BGA/" + container.name);
    if (!bytes) return fail("read-failed");
    auto shared = std::make_shared<Bytes>(std::move(*bytes));
    const std::string res = stem_of(container.name);
    if (const auto f2 = parse_f2(*shared)) {
      // F2's container (not encrypted): the PNGs decoded like the others, the rest kept as is.
      containers_.push_back(shared);
      for (const ResEntry& entry : *f2) {
        if (has_suffix(entry.name, ".png")) {
          add_task(1.0, [this, shared, entry, res](OutputFile& out) {
            const auto image = decode_png(shared->data() + entry.offset, entry.size);
            if (!image) return fail("damaged");
            out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
            return true;
          });
        } else {
          add_task(0.1, [shared, entry, res](OutputFile& out) {
            const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
            // Named <name>.f2: the library finds files by stem, and tea00.tc and tea00.ifl share one.
            out = {"f2/" + res + "/" + lower(entry.name) + ".f2", Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
            return true;
          });
        }
      }
      continue;
    }
    const auto entries = parse_res3(*shared, *lock_);
    if (!entries) return fail("damaged");
    containers_.push_back(shared);
    for (const ResEntry& entry : *entries) {
      if (has_suffix(entry.name, ".bga")) {
        add_task(0.3, [this, shared, entry, res](OutputFile& out) {
          const Bytes file(shared->begin() + static_cast<std::ptrdiff_t>(entry.offset),
                           shared->begin() + static_cast<std::ptrdiff_t>(entry.offset + entry.size));
          const std::string json = bga_to_json(file, entry.name);
          if (json.empty()) return fail("damaged");
          out = {"bga/" + res + ".json", to_bytes(json)};
          return true;
        });
      } else if (has_suffix(entry.name, ".spr") || has_suffix(entry.name, ".sp2")) {
        add_task(0.1, [shared, entry, res](OutputFile& out) {
          const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
          out = {"spr/" + res + "/" + lower(entry.name), Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
          return true;
        });
      } else if (has_suffix(entry.name, ".png")) {
        // 702.DAT's ZAREM_01.PNG is empty on the disc (0 bytes): the game gets no texture for
        // it, and the library has no file.
        if (entry.size == 0) continue;
        add_task(1.0, [this, shared, entry, res](OutputFile& out) {
          const auto image = decode_png(shared->data() + entry.offset, entry.size);
          if (!image) return fail("damaged");
          out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
          return true;
        });
      }
    }
  }

  for (const IsoEntry& entry : cd_.list(data + "/TITLE")) {
    if (!has_suffix(entry.name, ".pnz")) continue;
    add_task(1.0, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/TITLE/" + entry.name);
      if (!file) return fail("read-failed");
      const auto plain = pr2_decrypt(*file, *lock_);
      if (!plain) return fail("damaged");
      const auto image = decode_png(plain->data(), plain->size());
      if (!image) return fail("damaged");
      out = {"png/title/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
      return true;
    });
  }

  bool any_chart = false;
  for (const IsoEntry& entry : cd_.list(data + "/STEP")) {
    if (!has_suffix(entry.name, ".stx")) continue;
    any_chart = true;
    add_task(0.3, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/STEP/" + entry.name);
      if (!file) return fail("read-failed");
      const std::string json = stx_to_json(*file, entry.name);
      if (json.empty()) return fail("damaged");
      out = {"charts/" + stem_of(entry.name) + ".json", to_bytes(json)};
      return true;
    });
  }
  if (!any_chart) return fail("wrong-disc");

  bool any_audio = false;
  for (const IsoEntry& entry : cd_.list(data + "/AUDIO")) {
    if (!has_suffix(entry.name, ".aud")) continue;
    any_audio = true;
    add_task(entry.size * kAudioWeightPerByte, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/AUDIO/" + entry.name);
      if (!file) return fail("read-failed");
      auto plain = pr2_decrypt(*file, *lock_);
      if (!plain) return fail("damaged");
      out = {"mp3/" + stem_of(entry.name) + ".mp3", std::move(*plain)};
      return true;
    });
  }
  if (!any_audio) return fail("wrong-disc");

  return true;
}

bool Extractor::next(OutputFile& out) {
  if (!error_.empty() || index_ >= tasks_.size()) return false;
  Task& task = tasks_[index_];
  if (!task.run(out)) return false;
  done_weight_ += task.weight;
  ++index_;
  return true;
}

}  // namespace piu::extract
