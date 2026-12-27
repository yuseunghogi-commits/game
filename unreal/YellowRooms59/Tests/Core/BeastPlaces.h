// A plain place for creatures to be tested in.
#pragma once

#include "Core/YRBeast.h"

#include <cmath>

/** A hall with a corridor round a block, lit at one end; it may have a lamp of its own for a moth. */
struct Hall : yr::beast::Field {
  using P2 = yr::plan::P2;
  double lit = 1e9; // light where x is more than this
  bool lamp = false;
  P2 lampAt{8, 5};
  double lampHigh = 2.2;
  bool Fits(P2 q, double r) const override { return q.x > r && q.z > r && q.x < 60 - r && q.z < 40 - r && !(q.x > 20 - r && q.x < 40 + r && q.z > 10 - r && q.z < 30 + r); }
  bool Sees(P2 a, P2 b) const override { for (int k = 0; k <= 200; ++k) { const P2 q = a + (b - a) * (k / 200.0); if (q.x > 20 && q.x < 40 && q.z > 10 && q.z < 30) return false; } return true; }
  double Light(P2 q) const override { return q.x > lit ? 1 : 0; }
  void Extent(P2& low, P2& high) const override { low = {0, 0}; high = {60, 40}; }
  bool Lamp(P2 q, double r, P2& at, double& high) const override { at = lampAt; high = lampHigh; return lamp && yr::plan::Length(q - lampAt) < r; }
};
inline double YawTo(yr::plan::P2 from, yr::plan::P2 to) { return yr::plan::YawOf(yr::plan::Unit(to - from)); }
