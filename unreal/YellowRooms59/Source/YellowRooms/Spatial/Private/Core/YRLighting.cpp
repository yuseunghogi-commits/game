#include "Core/YRLighting.h"

#include <algorithm>
#include <map>

namespace yr {

std::vector<LightSlot> AssignLights(std::vector<LightCandidate> cands, int shadowed, int total, double fullR, double minPlainR, const std::vector<uint64_t>& prev) {
  shadowed = std::max(0, std::min(shadowed, total));
  const int plain = total - shadowed;
  std::stable_sort(cands.begin(), cands.end(), [](const LightCandidate& a, const LightCandidate& b) { return a.rank < b.rank; });
  struct Pick { uint64_t key; double radius; };
  std::vector<Pick> shadowPicks, plainPicks;
  for (const LightCandidate& c : cands) {
    if (c.key == kNoFixture) continue;
    if (static_cast<int>(shadowPicks.size()) >= shadowed && static_cast<int>(plainPicks.size()) >= plain) break;
    const bool leakFree = c.leakR >= fullR;
    if (leakFree) {
      if (static_cast<int>(plainPicks.size()) < plain) plainPicks.push_back({c.key, fullR});
      else if (static_cast<int>(shadowPicks.size()) < shadowed) shadowPicks.push_back({c.key, fullR});
    } else if (static_cast<int>(shadowPicks.size()) < shadowed) {
      shadowPicks.push_back({c.key, fullR});
    } else if (c.leakR >= minPlainR && static_cast<int>(plainPicks.size()) < plain) {
      plainPicks.push_back({c.key, c.leakR});
    }
  }
  std::vector<LightSlot> out(static_cast<size_t>(total));
  for (int k = 0; k < total; ++k) out[static_cast<size_t>(k)].shadowed = k < shadowed;
  // stable placement: a troffer keeps its light when it is still picked for the same kind of light
  auto place = [&](const std::vector<Pick>& picks, int from, int to) {
    std::map<uint64_t, int> where;
    for (int k = from; k < to; ++k)
      if (static_cast<size_t>(k) < prev.size() && prev[static_cast<size_t>(k)] != kNoFixture) where[prev[static_cast<size_t>(k)]] = k;
    std::vector<const Pick*> rest;
    for (const Pick& p : picks) {
      auto it = where.find(p.key);
      if (it != where.end() && out[static_cast<size_t>(it->second)].key == kNoFixture) {
        out[static_cast<size_t>(it->second)].key = p.key;
        out[static_cast<size_t>(it->second)].radius = p.radius;
      } else rest.push_back(&p);
    }
    int k = from;
    for (const Pick* p : rest) {
      while (k < to && out[static_cast<size_t>(k)].key != kNoFixture) ++k;
      if (k >= to) break;
      out[static_cast<size_t>(k)].key = p->key;
      out[static_cast<size_t>(k)].radius = p->radius;
    }
  };
  place(shadowPicks, 0, shadowed);
  place(plainPicks, shadowed, total);
  return out;
}

} // namespace yr
