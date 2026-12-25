// What stands on shelves: every book, packet, jar, box and toy has a body of its own, its front taken from the pictures
// of books and of goods (T_YRBooks, T_YRGoods). Where things stand in those pictures is worked out here the same way
// as the painter does it (Art/YRAssetGenSchool.cpp, Books; Art/YRAssetGenMall.cpp, Goods); a test holds the two together.
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

#include <array>

namespace yr {
namespace mesh {
namespace parts {

/** A book in the picture: its spine from x0 to x1 in its row, and how high it is (m). */
struct BookSpine { double x0, x1, high; };
constexpr int kBooksInARow = 40, kBookRows = 4;
/** The books of one row of the picture, from the left; each row is .3 m high, 1.2 m long. */
const std::array<BookSpine, kBooksInARow>& SpinesOf(int row);

/** Something in the picture of goods. */
struct Good {
  enum Kind : uint8_t { Packet, Box, Turned, Globe, House };
  Kind kind = Packet;
  double x = 0, half = 0, y0 = 0, y1 = 0; // its middle and half its width, its foot and its top over the board (m)
  std::vector<plan::P2> line;             // of something turned: how far out and how high, from its foot to its top
  bool hollow = false;                    // and one looks into it
  int stand = 0;                          // what stands together: one on the other, or the blocks of one heap
};
const std::vector<Good>& GoodsOf(int row);

/** Books on a board from x0 to x1: `q` lies on it where their spines stand, x to the right as seen from there and z out of
    the shelf. `room` over the board, `deep` behind the spines; `there`: how much of it is filled. */
void BookRow(Piece& p, const Base& q, double x0, double x1, double room, double deep, double there, Rng& r, Tint tint = {1, 1, 1}, double tone = 1);
/** The same with goods of one row of their picture; `round`: people walk behind them, too. */
void GoodsRow(Piece& p, const Base& q, double x0, double x1, double room, double deep, int row, double there, Rng& r, Tint tint = {1, 1, 1}, double tone = 1, bool round = false);

} // namespace parts
} // namespace mesh
} // namespace yr
