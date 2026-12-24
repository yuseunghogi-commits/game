#include "Mesh/YRStage.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace yr {
namespace stage {
V3 MistAlong(const Air& a, V3 d) {
  if (!a.sky) return a.mist;
  const double up = std::pow(std::max(0.0, d.y), .7), to = std::pow(std::max(0.0, drift::Dot(d, a.sunFrom)), 10.0);
  return a.mist + (a.over - a.mist) * up + a.glare * to;
}
} // namespace stage

namespace mesh {

bool IsLens(Surface s) { return s == Surface::TubeLens || s == Surface::WarmTube || s == Surface::TrofferLens || s == Surface::ShadeGlass; }

void Refine(Buffer& b, double longest, const std::function<bool(uint32_t, uint32_t)>& worth) {
  const double most = longest * longest;
  const auto far = [&](uint32_t i, uint32_t j) {
    double d = 0;
    for (size_t a = 0; a < 3; ++a) { const double e = static_cast<double>(b.pos[i * 3 + a]) - static_cast<double>(b.pos[j * 3 + a]); d += e * e; }
    return d;
  };
  for (int round = 0; round < 9; ++round) {
    std::unordered_map<uint64_t, uint32_t> cut;
    std::unordered_map<uint64_t, bool> asked;
    // every other part that has this side asks about the same two ends, so they are cut alike
    const auto split = [&](uint32_t i, uint32_t j) {
      const double d = far(i, j);
      if (d <= most) return false;
      if (!worth || d > most * 9) return true;
      const uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
      const auto known = asked.find(key);
      if (known != asked.end()) return known->second;
      return asked[key] = worth(std::min(i, j), std::max(i, j));
    };
    std::vector<uint32_t> next;
    next.reserve(b.idx.size());
    bool any = false;
    const auto middle = [&](uint32_t i, uint32_t j) {
      const uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
      const auto found = cut.find(key);
      if (found != cut.end()) return found->second;
      const uint32_t at = static_cast<uint32_t>(b.Verts());
      const auto half = [&](std::vector<float>& v, size_t n) { if (v.empty()) return; for (size_t a = 0; a < n; ++a) { const float m = (v[i * n + a] + v[j * n + a]) * .5f; v.push_back(m); } };
      half(b.pos, 3); half(b.nrm, 3); half(b.uv0, 2); half(b.uv1, 2); half(b.col, 4);
      cut[key] = at;
      return at;
    };
    for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
      const uint32_t v[3] = {b.idx[t], b.idx[t + 1], b.idx[t + 2]};
      const bool e[3] = {split(v[0], v[1]), split(v[1], v[2]), split(v[2], v[0])};
      const int n = e[0] + e[1] + e[2];
      if (!n) { next.insert(next.end(), {v[0], v[1], v[2]}); continue; }
      any = true;
      if (n == 3) {
        const uint32_t p = middle(v[0], v[1]), q = middle(v[1], v[2]), r = middle(v[2], v[0]);
        next.insert(next.end(), {v[0], p, r, p, v[1], q, r, q, v[2], p, q, r});
      } else if (n == 1) {
        const int k = e[0] ? 0 : e[1] ? 1 : 2;
        const uint32_t i = v[k], j = v[(k + 1) % 3], o = v[(k + 2) % 3], m = middle(i, j);
        next.insert(next.end(), {i, m, o, m, j, o});
      } else { // the one short side stays whole
        const int k = !e[0] ? 0 : !e[1] ? 1 : 2;
        const uint32_t i = v[k], j = v[(k + 1) % 3], o = v[(k + 2) % 3], p = middle(j, o), q = middle(o, i);
        next.insert(next.end(), {o, q, p});
        if (far(i, p) < far(j, q)) next.insert(next.end(), {i, j, p, i, p, q});
        else next.insert(next.end(), {i, j, q, j, p, q});
      }
    }
    b.idx.swap(next);
    if (!any) break;
  }
}

void Shine(Piece& p, const glow::Field& f, const Shining& how, glow::V3 off) {
  glow::Probes air(f);
  using glow::V3;
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    if (IsLens(static_cast<Surface>(s))) {
      b.sun.resize(b.Verts() * 4);
      for (size_t k = 0; k < b.sun.size(); ++k) b.sun[k] = k % 4 == 3 ? 1.f : static_cast<float>(how.lens);
      continue;
    }
    // many corners lie in the same place and look the same way
    std::unordered_map<uint64_t, V3> known;
    const auto light = [&](V3 at, V3 n) {
      uint64_t key = 1469598103934665603ull;
      const auto mix = [&](double v) { key = (key ^ static_cast<uint64_t>(static_cast<int64_t>(std::floor(v)))) * 1099511628211ull; key ^= key >> 29; };
      mix(at.x * 40); mix(at.y * 40); mix(at.z * 40); mix(n.x * 5 + .5); mix(n.y * 5 + .5); mix(n.z * 5 + .5);
      const auto found = known.find(key);
      if (found != known.end()) return found->second;
      return known[key] = f.Direct(at, n) + air.At(at, n) + how.more;
    };
    const auto place = [&](uint32_t k) { return V3{b.pos[k * 3] - off.x, b.pos[k * 3 + 1] - off.y, b.pos[k * 3 + 2] - off.z}; };
    const auto way = [&](uint32_t k) { return V3{b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]}; };
    // a side is cut where the light between its ends is not simply what lies between theirs
    Refine(b, how.longest, [&](uint32_t i, uint32_t j) {
      const V3 n = way(i), a = light(place(i), n), c = light(place(j), n), m = light((place(i) + place(j)) * .5, n);
      const auto tone = [](V3 l) { return std::max(l.x * .3 + l.y * .6 + l.z * .1, .7 * std::max(l.x, std::max(l.y, l.z))); }; // a red lamp's light must be as smooth as a white one's
      const double ta = tone(a), tc = tone(c), tm = tone(m);
      return std::fabs(tm - (ta + tc) * .5) > .6 + .06 * std::min(ta, tc) || std::fabs(ta - tc) > 2.5 + .9 * std::min(ta, tc);
    });
    b.sun.resize(b.Verts() * 4);
    for (uint32_t k = 0; k < b.Verts(); ++k) {
      const V3 l = light(place(k), way(k));
      float* out = &b.sun[k * 4];
      out[0] = static_cast<float>(l.x);
      out[1] = static_cast<float>(l.y);
      out[2] = static_cast<float>(l.z);
      out[3] = 1;
    }
  }
}

void ShineEvenly(Piece& p, glow::V3 light, double lens) {
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    b.sun.resize(b.Verts() * 4);
    const bool lamp = IsLens(static_cast<Surface>(s));
    for (size_t k = 0; k < b.Verts(); ++k) {
      const double way = lamp ? lens : .72 + .28 * static_cast<double>(b.nrm[k * 3 + 1]);
      b.sun[k * 4] = static_cast<float>(lamp ? lens : light.x * way);
      b.sun[k * 4 + 1] = static_cast<float>(lamp ? lens : light.y * way);
      b.sun[k * 4 + 2] = static_cast<float>(lamp ? lens : light.z * way);
      b.sun[k * 4 + 3] = 1;
    }
  }
}

} // namespace mesh
} // namespace yr
