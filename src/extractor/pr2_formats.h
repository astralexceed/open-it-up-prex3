// Formats new in The Premiere 2 (Andamiro's "Rebirth" engine, March 2002): the lock chip's
// encryption of .AUD, .PNZ and the RES version 3 .DATs, and the .STX step charts.
//
// The game no longer keeps an XOR table in its program. Each .AUD / .PNZ carries a 1,024-byte
// key and each file inside a RES v3 a 16-byte one; the game sends the key, 16 bytes at a time,
// to the CAT702 lock chip on the MK3's I/O board and XORs with what the chip answers. The
// CAT702 (also on Sony's and Namco's ZN boards) is emulated here as MAME and rePIU do; what
// makes each chip its own is an 8-byte transform. The Premiere 2's was solved from the 100
// challenges and answers its program keeps to test the chip: it is the only one that answers
// all of them. pr2_lock() checks it against the program of the user's disc.

#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "extractor/formats.h"

namespace piu::extract {

class Pr2Lock {
 public:
  explicit Pr2Lock(const std::array<std::uint8_t, 8>& transform);
  // The chip's answer to `size` bytes, as the game asks for it (one transaction: select,
  // the bits from the lowest, two more clocks; the answer lags two bits behind).
  void answer(const std::uint8_t* in, std::size_t size, std::uint8_t* out) const;

 private:
  std::uint8_t coeff_[8][8];
};

// The lock of the Premiere 2, if it answers the 100 challenges of this program (PIU.EXE).
std::optional<Pr2Lock> pr2_lock(const Bytes& exe);

// An .AUD (MP3) or .PNZ (PNG): u32 Adler-32 of the plain data, the 1,024-byte key, then each
// byte bit-reversed and XORed with table[(adler + i) & 0x3ff], the table being the chip's
// answer to the key. Empty when the Adler-32 does not match.
std::optional<Bytes> pr2_decrypt(const Bytes& file, const Pr2Lock& lock);

// A version 3 RES container: a 24-byte header ("RES\0", 3, count, payload size, ?, Adler-32
// of the payload), entries of 44 bytes XORed with 0x5C rising by 0xC1 a byte (name[16], size,
// offset from the end of the entries, Adler-32 of the plain file, 16-byte key), then the
// files, each byte i XORed with table[i % 16] (the chip's answer to the key), which then rises
// by 0x54. Decrypts the buffer in place; offsets point into it. Empty when it is not one or
// an entry's Adler-32 fails.
std::optional<std::vector<ResEntry>> parse_res3(Bytes& data, const Pr2Lock& lock);

// A .STX chart ("STF4", "STEPMerger generated file") as the JSON the engine reads, holding
// the memory the game builds from it for each of the 9 kinds the program asks for (0 to 8;
// "run" uses 1 -n, 2 -h, 4 -c, 5 -d, 6 -hd, 7 -dv): per kind, 50 sections of parts, each a
// 128-byte head (f32 bpm, u32 4, rows per beat, start, ..., speed per 1000 at 0x60) and rows
// of 10 cells. The songs before 701 store 13 bytes a row (3 of lamps, which are dropped);
// for kinds 0 to 4 and 7 the game copies cells 0 to 4 into 5 to 9. Empty when damaged.
std::string stx_to_json(const Bytes& data, std::string_view name);

}  // namespace piu::extract
