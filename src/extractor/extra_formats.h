// Formats The PREX takes from Pump It Up EXTRA (F2 System, 2001): F2's BGA container and the
// "pump 5.0" step charts, the only ones with held notes.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "extractor/formats.h"

namespace piu::extract {

// F2's container (the 3D BGAs and OPEN.DAT): a 0x34-byte name, a u32 count, the
// signature "fa!^`;_}<= ~..~" and, from 0x4C, 40-byte entries: name[32], offset, size.
// Not encrypted. Empty when it is not one. The PREX carries 22 of them, identical to EXTRA's.
std::optional<std::vector<ResEntry>> parse_f2(const Bytes& data);

// A "pump 5.0" chart as the JSON the engine reads (format 5). The file: 16 bytes
// ("pump 5.0", u16 at 0x0A = rows), 200 bytes the game copies whole into its chart
// header (f32 bpm[10], u32 start[10] and change[10] in 1/100 s, u32 rows per beat at
// 0x78, u32 cd track at 0x80), then three arrays of one u16 per row: taps, starts of a
// held note and ends of one. Column c (0 to 9) is bit 9 - c. Empty when damaged.
std::string not5_to_json(const Bytes& data, std::string_view source);

// True for a chart in the "pump 5.0" format.
bool is_not5(const Bytes& data);

// A .bmp of F2's container, read as the game's own loader reads it: the header's fields,
// then the pixels from byte 54 whatever the header says, rows of width x 3 bytes (no
// padding) from the bottom up, BGR. RGB out (black is transparent, as in an RGB PNG).
// Empty when it is not a 24-bit picture or is too short. None of The PREX's containers has one.
std::optional<Image> decode_f2_bmp(const std::uint8_t* data, std::size_t size);

}  // namespace piu::extract
