// The interface loaded at power on: the arrow pieces and the game's own font.

#pragma once

#include <string>
#include <functional>
#include <string_view>
#include <vector>

#include "core/gl2d.h"
#include "core/host.h"

namespace piu {

// One piece of a .SP2: "T name texture x y w h u v uw vh". Positions are in
// OpenGL's y-up pixels; u and v are pixels times 1/256 whatever the texture's size.
struct Sp2Piece {
  std::string name;
  Texture texture;
  std::string texture_name;  // its texture's file name, without the extension
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};

struct Sp2 {
  std::vector<Sp2Piece> pieces;
};

// Reads a .SP2 whose textures live in png/<res>/. Pieces whose texture is missing stay
// in place (the game keeps the slot) but draw nothing.
Sp2 load_sp2(Host& host, std::string_view res, std::string_view text);

// The piece as one GL_QUADS at its own position.
void draw_piece(Gl2D& gl, const Sp2Piece& piece);

// The piece's columns stretched between two heights: its top texture row at y = b and its
// bottom one at y = a (the PREX's held notes).
void draw_strip(Gl2D& gl, const Sp2Piece& piece, int a, int b);

// The interface loaded at power on: 00.dat's font, event picture, the five arrow54n.sp2
// and arrow0.sp2.
struct Ui {
  Texture font;
  Texture event;
  Sp2 arrow541, arrow542, arrow543, arrow544, arrow545;
  // The PREX also loads arrow0.sp2: its pieces 0 to 8 are the held notes' strips, three per
  // kind of column (start, last stretch, body).
  Sp2 arrow0;

  bool load(Host& host);
  // A piece of arrow541.sp2 moved by (x, y).
  void piece(Gl2D& gl, int x, int y, int index) const;
  // Text in font.tga, 8 pixels per character, cells of 8x15 on a grid of
  // 32 columns, from ' ' + 1 to 0x7F. (x, y) is the bottom left corner, y up.
  void text(Gl2D& gl, int x, int y, std::string_view s) const;
  // Tests: when set, gets the texts in place of drawing them.
  std::function<void(Gl2D&, int, int, std::string_view)> text_hook;
};

}  // namespace piu
