// Ways along a turned lattice, over what is free of a map: mouths joined up, more ways that come back to them somewhere
// else, so that it is a maze and nowhere in it a dead end, and rooms between them. Private to the core; what Level 8 does
// for its storeys by itself (YRStairs.cpp), for the levels after it.
#pragma once

#include "YRPlanKit.h"

#include <functional>
#include <vector>

namespace yr {
namespace kit {

class Net {
public:
  struct Run { P2 a, b; };
  Rng& r;
  P2 mid;
  double turn, step, half; // half: half the width of a way
  int nu, nv;
  std::vector<Poly> taken; // ground no way may touch

  Net(Rng& rng, double w, double d, double angle, double apart, double wide, double margin, std::vector<Poly> held);

  size_t N(int i, int j) const { return static_cast<size_t>(j) * static_cast<size_t>(nu) + static_cast<size_t>(i); }
  P2 Node(double i, double j) const;
  P2 NodeOf(int n) const { return Node(n % nu, n / nu); }
  /** Clear of all that is taken? */
  bool Through(P2 a, P2 b, double grow = .35) const;
  /** The node one comes to from an opening that looks along `out`; -1 for none. */
  int Mouth(P2 from, P2 out, double most = 16) const;
  /** Along the lattice, where it is cheap, with few turns, and gladly along what is there already; or, shy, by a way of its own. */
  bool Link(int from, int to, bool shy = false);
  /** Every mouth with its nearest that is joined already. */
  bool JoinAll(const std::vector<int>& mouths);
  /** A second way from every mouth, to another that is near and has none to it yet, so that no way is the only one. */
  void Rings(const std::vector<int>& mouths, double most);
  /** Ways off the ways that come back to them; how many were found. */
  int Loops(int count, int longest = 13);
  /** The ways as straight pieces, past their ends by half their width. */
  std::vector<Run> Runs() const;
  /** Lots beside the ways, none over another: `sizes` in cells, the largest first; `want` may refuse one, or say what it is. */
  void Rooms(double skip, const std::vector<std::pair<int, int>>& sizes, const std::function<void(const Lot&)>& put);
  bool Used(int i, int j, bool v) const { return i >= 0 && j >= 0 && i < nu && j < nv && (v ? along_[N(i, j)] : across_[N(i, j)]); }

private:
  std::vector<uint8_t> open_, okU_, okV_, across_, along_;
  std::vector<float> dearU_, dearV_;
};

} // namespace kit
} // namespace yr
