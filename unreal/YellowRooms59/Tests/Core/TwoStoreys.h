// On foot over the two storeys of a map, for the tests of Levels 10 and 11.
#pragma once

#include "StageChecks.h"

#include "Core/YRMetro.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace stagechecks {

using namespace yr;
using metro::Stairs;
using metro::kStairsLong;
using metro::kUp;
using plan::P2;

/** Both storeys on foot, stairs and all: how far it is to one place from anywhere. `flat`: what one walks over. */
template <class Level>
struct OnFoot {
  const Level& l;
  planchecks::Walk on[2];
  std::vector<int32_t> far[2]; // steps of 10 cm; -1: not from there
  OnFoot(const Level& level, const std::function<bool(const plan::Prop&)>& flat) : l(level), on{planchecks::Walk(level.storeys[0].map, flat), planchecks::Walk(level.storeys[1].map, flat)} {}
  int Near(int s, P2 q) const {
    const planchecks::Walk& w = on[s];
    for (int e = 0; e < 9; ++e) for (int j = -e; j <= e; ++j) for (int i = -e; i <= e; ++i) { const int c = w.At(q) + j * w.nx + i; if (std::max(std::abs(i), std::abs(j)) == e && c >= 0 && c < w.nx * w.nz && w.can[static_cast<size_t>(c)]) return c; }
    return -1;
  }
  /** One or two of the stairs may be shut (-1: none is). */
  void From(int storey, P2 start, int shut = -1) {
    std::vector<std::pair<int, int>> ring{{storey, Near(storey, start)}}, late; // over the stairs it takes 130 steps
    std::vector<std::vector<std::pair<int, int>>> due;
    for (int s = 0; s < 2; ++s) far[s].assign(on[s].can.size(), -1);
    if (ring[0].second < 0) return;
    int ends[2][64];
    for (size_t k = 0; k < l.stairs.size(); ++k) { ends[0][k] = Near(0, l.stairs[k].At(-.5, 0)); ends[1][k] = Near(1, l.stairs[k].At(kStairsLong + .5, 0)); }
    std::vector<std::pair<int, int>> next;
    far[storey][static_cast<size_t>(ring[0].second)] = 0;
    for (int d = 1; !ring.empty() || d < static_cast<int>(due.size()); ++d) {
      next.clear();
      for (const auto& c : ring) {
        const planchecks::Walk& w = on[c.first];
        for (int e : {-1, 1, -w.nx, w.nx}) { const int o = c.second + e; if (o < 0 || o >= w.nx * w.nz || !w.can[static_cast<size_t>(o)] || far[c.first][static_cast<size_t>(o)] >= 0) continue; far[c.first][static_cast<size_t>(o)] = d; next.push_back({c.first, o}); }
        for (size_t k = 0; k < l.stairs.size(); ++k) if (ends[c.first][k] == c.second && static_cast<int>(k) != shut) { if (due.size() < static_cast<size_t>(d) + 131) due.resize(static_cast<size_t>(d) + 131); due[static_cast<size_t>(d) + 130].push_back({1 - c.first, ends[1 - c.first][k]}); }
      }
      if (d < static_cast<int>(due.size())) for (const auto& c : due[static_cast<size_t>(d)]) if (c.second >= 0 && far[c.first][static_cast<size_t>(c.second)] < 0) { far[c.first][static_cast<size_t>(c.second)] = d; next.push_back(c); }
      ring.swap(next);
    }
  }
  double Share(int s) const { long all = 0, in = 0; for (size_t k = 0; k < far[s].size(); ++k) { all += on[s].can[k]; in += far[s][k] >= 0; } return static_cast<double>(in) / static_cast<double>(std::max(1L, all)); }
  /** Whether one gets as near to it as that. */
  bool Within(int s, P2 q, double near) const {
    const planchecks::Walk& w = on[s];
    const int e = static_cast<int>(near / planchecks::Walk::h);
    for (int j = -e; j <= e; ++j) for (int i = -e; i <= e; ++i) { const int c = w.At(q) + j * w.nx + i; if (i * i + j * j <= e * e && c >= 0 && c < w.nx * w.nz && far[s][static_cast<size_t>(c)] >= 0) return true; }
    return false;
  }
  double Metres(int s, P2 q) const { const int c = Near(s, q); return c < 0 || far[s][static_cast<size_t>(c)] < 0 ? -1 : far[s][static_cast<size_t>(c)] * planchecks::Walk::h; }
  /** Goes there: every step where it is nearer, looking a little ahead. `each` (leg, where, how high one's feet are) says
      whether to go on; it ends within `near` of the place too. How many legs it took. */
  int Lead(stagechecks::Guide& g, int most, int* stuck, const std::function<bool(int, P2, double)>& each, double near = 0) const {
    int legs = 0;
    for (*stuck = 0; legs < most && *stuck <= 30; ++legs) {
      const drift::V3 e = g.st.ViewNow().eye;
      const double feet = e.y - foot::kEyeHigh;
      const P2 q{e.x, e.z};
      if (each && !each(legs, q, feet)) break;
      P2 to = q;
      bool stairs = false;
      if (feet > .3 && feet < kUp - .3) for (const Stairs& s : l.stairs) {
        const P2 o = s.Of(q);
        if (o.x <= 0 || o.x >= kStairsLong || std::fabs(o.z) >= s.wide / 2) continue;
        const double up = Metres(1, s.At(kStairsLong + .5, 0)), down = Metres(0, s.At(-.5, 0));
        to = up >= 0 && (down < 0 || up < down) ? s.At(kStairsLong + .5, 0) : s.At(-.5, 0);
        stairs = true;
      }
      if (!stairs) {
        const int s = feet > kUp / 2 ? 1 : 0;
        int c = Near(s, q);
        if (c < 0) { *stuck = 99; break; }
        if (near > 0 && far[s][static_cast<size_t>(c)] >= 0 && far[s][static_cast<size_t>(c)] * planchecks::Walk::h < near) break;
        const int nx = on[s].nx;
        for (int k = 0; k < 9; ++k) for (int d : {-1, 1, -nx, nx}) { const int o = c + d; if (o >= 0 && static_cast<size_t>(o) < far[s].size() && far[s][static_cast<size_t>(o)] >= 0 && far[s][static_cast<size_t>(o)] < far[s][static_cast<size_t>(c)]) { c = o; break; } }
        to = {(c % nx + .5) * planchecks::Walk::h, (c / nx + .5) * planchecks::Walk::h};
        for (const Stairs& o : l.stairs) {
          const P2 u = o.Of(q);
          if (std::fabs(u.z) >= o.wide / 2 + .3) continue;
          const double up = Metres(1, o.At(kStairsLong + .5, 0)), down = Metres(0, o.At(-.5, 0));
          if (s == 0 && u.x > -1.1 && u.x < .6 && up >= 0 && up + 12.5 < down + .3) to = o.At(1.4, 0);
          if (s == 1 && u.x > kStairsLong - .6 && u.x < kStairsLong + 1.1 && down >= 0 && down + 12.5 < up + .3) to = o.At(kStairsLong - 1.4, 0);
        }
      }
      if (!g.Go(to.x, to.z, .25, 3, true)) { ++*stuck; if (*stuck < 4) std::printf("    stuck at %.2f %.2f %.2f on the way to %.2f %.2f: %s\n", g.st.ViewNow().eye.x, g.st.ViewNow().eye.y, g.st.ViewNow().eye.z, to.x, to.z, g.st.Doing().c_str()); }
    }
    return legs;
  }
};

} // namespace stagechecks
