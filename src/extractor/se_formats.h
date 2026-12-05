// Formats new in The O.B.G. Season Evolution (SE): PNG textures, encrypted .AUD / .PNZ.

#pragma once

#include <array>
#include <optional>

#include "extractor/formats.h"

namespace piu::extract {

// The key of .AUD and .PNZ: 1,024 bytes of the game program's data.
using SeKey = std::array<std::uint8_t, 1024>;

// Reads the key from the user's own copy of the game program (a DOS/4GW LE executable).
std::optional<SeKey> se_key(const Bytes& exe);

// Decrypts an .AUD (MP3) or .PNZ (PNG): a u32 Adler-32 of the
// plain data, then each byte bit-reversed and XORed with key[(adler + i) & 0x3ff].
// Empty when the Adler-32 does not match (wrong file or wrong key).
std::optional<Bytes> se_decrypt(const Bytes& file, const SeKey& key);

// zlib stream (RFC 1950/1951). Empty when damaged.
std::optional<Bytes> inflate_zlib(const std::uint8_t* data, std::size_t size);

// A PNG with 8 bits per channel, not interlaced (gray, RGB, palette, gray+alpha, RGBA).
// Gray and palette come back as RGB or RGBA.
std::optional<Image> decode_png(const std::uint8_t* data, std::size_t size);

}  // namespace piu::extract
