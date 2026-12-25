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

void Refine(Buffer& b, double longest, double finest, const std::function<bool(uint32_t, uint32_t)>& worth, const std::function<double(uint32_t, uint32_t)>& ends) {
  const double most = longest * longest, least = finest * finest, thin = 9 * least;
  const auto far = [&](uint32_t i, uint32_t j) {
    double d = 0;
    for (size_t a = 0; a < 3; ++a) { const double e = static_cast<double>(b.pos[i * 3 + a]) - static_cast<double>(b.pos[j * 3 + a]); d += e * e; }
    return d;
  };
  // how wide the widest face at each corner is: nobody sees where a shadow ends on a bar thinner than three fingers
  std::vector<float> wide(worth ? b.Verts() : 0, 0.f);
  if (worth) for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const uint32_t v[3] = {b.idx[t], b.idx[t + 1], b.idx[t + 2]};
    const auto at = [&](uint32_t k) { return drift::V3{b.pos[k * size_t{3}], b.pos[k * size_t{3} + 1], b.pos[k * size_t{3} + 2]}; };
    const drift::V3 c = drift::Cross(at(v[1]) - at(v[0]), at(v[2]) - at(v[0]));
    const double high = std::sqrt(drift::Dot(c, c) / std::max({far(v[0], v[1]), far(v[1], v[2]), far(v[2], v[0]), 1e-12}));
    for (const uint32_t k : v) wide[k] = std::max(wide[k], static_cast<float>(high));
  }
  for (int round = 0; round < 12; ++round) {
    std::unordered_map<uint64_t, uint32_t> cut;
    std::unordered_map<uint64_t, double> asked; // at which share of it, from the corner with the lower number; 0: not at all
    // every other part that has this side asks about the same two ends, so they are cut alike
    const auto split = [&](uint32_t i, uint32_t j) {
      const double d = far(i, j);
      const bool light = worth && d > least * 1.0001 && (d > thin * 1.0001 || std::max(wide[i], wide[j]) >= .05f), sight = ends && d > 4e-4;
      if (!light && !sight) return d > most;
      const uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
      const auto known = asked.find(key);
      if (known != asked.end()) return known->second > 0;
      double at = sight ? ends(std::min(i, j), std::max(i, j)) : 0;
      if (at <= 0 && (d > most || (light && worth(std::min(i, j), std::max(i, j))))) at = .5;
      asked[key] = at;
      return at > 0;
    };
    std::vector<uint32_t> next;
    next.reserve(b.idx.size());
    bool any = false;
    const auto middle = [&](uint32_t i, uint32_t j) {
      const uint64_t key = (static_cast<uint64_t>(std::min(i, j)) << 32) | std::max(i, j);
      const auto found = cut.find(key);
      if (found != cut.end()) return found->second;
      const uint32_t at = static_cast<uint32_t>(b.Verts());
      const auto known = asked.find(key);
      const float t = known == asked.end() ? .5f : static_cast<float>(i < j ? known->second : 1 - known->second);
      const auto half = [&](std::vector<float>& v, size_t n) { if (v.empty()) return; for (size_t a = 0; a < n; ++a) { const float m = v[i * n + a] * (1 - t) + v[j * n + a] * t; v.push_back(m); } };
      half(b.pos, 3); half(b.nrm, 3); half(b.uv0, 2); half(b.uv1, 2); half(b.col, 4);
      if (worth) wide.push_back(std::max(wide[i], wide[j]));
      float* n = &b.nrm[static_cast<size_t>(at) * 3]; // half way round a bend it would come out short
      const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
      if (l > 1e-6f) for (int a = 0; a < 3; ++a) n[a] /= l;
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
  // of a wire some parts are now thinner than the numbers are fine, 500 m from the start, and might lie the wrong way round: nobody misses them
  size_t kept = 0;
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const uint32_t v[3] = {b.idx[t], b.idx[t + 1], b.idx[t + 2]};
    const auto at = [&](uint32_t k) { return drift::V3{b.pos[k * size_t{3}], b.pos[k * size_t{3} + 1], b.pos[k * size_t{3} + 2]}; };
    const drift::V3 c = drift::Cross(at(v[1]) - at(v[0]), at(v[2]) - at(v[0]));
    if (drift::Dot(c, c) < 4e-8 * std::max({far(v[0], v[1]), far(v[1], v[2]), far(v[2], v[0])})) continue; // a fifth of a millimetre
    for (const uint32_t k : v) b.idx[kept++] = k;
  }
  b.idx.resize(kept);
}

drift::V3 WayOf(drift::V3 led, drift::V3 n, drift::V3 light) {
  const double all = glow::Tone(light);
  if (!(all > 1e-6)) return {};
  drift::V3 v = (led - n * drift::Dot(led, n)) * (1 / (all * kWayMost));
  const double l = std::sqrt(drift::Dot(v, v));
  return l > 1 ? v * (1 / l) : v;
}

void Shine(Piece& p, const glow::Field& f, const Shining& how, glow::V3 off) {
  Settle(p);
  glow::Probes air(f);
  using glow::V3;
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    if (IsLens(static_cast<Surface>(s))) {
      b.sun.resize(b.Verts() * 4);
      for (size_t k = 0; k < b.sun.size(); ++k) b.sun[k] = k % 4 == 3 ? 0.f : static_cast<float>(how.lens);
      continue;
    }
    // wrappers and signs with a light behind them shine by themselves, as far as their corners say; and what crowds behind a
    // machine's pane need not be asked for one by one what else falls on it
    constexpr double kOwn = 55;
    const bool printed = static_cast<Surface>(s) == Surface::Display;
    const double places = printed ? 8 : 40; // to the metre
    // many corners lie in the same place and look the same way
    struct Falls { V3 light, way; double lamps = 0; };
    std::unordered_map<uint64_t, Falls> known;
    const auto light = [&](V3 at, V3 n) {
      uint64_t key = 1469598103934665603ull;
      const auto mix = [&](double v) { key = (key ^ static_cast<uint64_t>(static_cast<int64_t>(std::floor(v)))) * 1099511628211ull; key ^= key >> 29; };
      mix(at.x * places); mix(at.y * places); mix(at.z * places); mix(n.x * 5 + .5); mix(n.y * 5 + .5); mix(n.z * 5 + .5);
      const auto found = known.find(key);
      if (found != known.end()) return found->second;
      Falls& l = known[key];
      l.light = air.All(at, n, how.more, &l.way, &l.lamps);
      l.way = WayOf(l.way, n, l.light);
      return l;
    };
    const auto place = [&](uint32_t k) { return V3{b.pos[k * 3] - off.x, b.pos[k * 3 + 1] - off.y, b.pos[k * 3 + 2] - off.z}; };
    const auto way = [&](uint32_t k) { return V3{b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]}; };
    // A corner may lie inside something solid that stands against this surface: nobody sees it, and it is dark in there. Were
    // the light drawn out from it to the corners one does see, the wall would have black teeth along every flight and cupboard.
    constexpr double kOff = .012, kSkin = .003, kNear = .01;
    const auto beside = [&](V3 n, int k) { // three millimetres along the surface, in one of four directions
      const V3 t = drift::Unit(std::fabs(n.y) < .9 ? drift::Cross(V3{0, 1, 0}, n) : drift::Cross(V3{0, 0, 1}, n)) * kSkin;
      return (k < 2 ? t : drift::Cross(n, t)) * (k % 2 ? -1.0 : 1.0);
    };
    const auto inside = [&](V3 at, V3 n) -> int8_t { // 0: no; 1: yes; 2 and up: only just, and beside(n, that - 2) of it one is outside
      const V3 q = at + n * kOff;
      if (!f.Within(q, false)) return 0;
      for (int k = 0; k < 4; ++k) if (!f.Within(q + beside(n, k), false)) return static_cast<int8_t>(2 + k);
      return 1;
    };
    std::vector<int8_t> hid; // the same of every corner; -1: not yet asked
    const auto inOf = [&](uint32_t k) {
      if (hid.size() < b.Verts()) hid.resize(b.Verts(), -1);
      if (hid[k] < 0) hid[k] = inside(place(k), way(k));
      return hid[k];
    };
    const auto hidden = [&](uint32_t k) { return inOf(k) == 1; };
    const auto stand = [&](uint32_t k) { const int8_t is = inOf(k); return is > 1 ? place(k) + beside(way(k), is - 2) : place(k); }; // where its light is asked for
    // how much of the side from an open corner to such a one can be seen
    const auto seen = [&](uint32_t open, uint32_t shut) { return f.Until(place(open) + way(open) * kOff, place(shut) + way(shut) * kOff); };
    // a side is cut where the light between its ends is not simply what lies between theirs
    Refine(b, how.longest, how.finest, [&](uint32_t i, uint32_t j) {
      if (hidden(i) || hidden(j)) return false;
      const V3 n = way(i), mid = (place(i) + place(j)) * .5;
      const int8_t is = inside(mid, n);
      if (is == 1) return true;
      const V3 a = light(stand(i), n).light, c = light(stand(j), n).light, m = light(is ? mid + beside(n, is - 2) : mid, n).light;
      const auto tone = [](V3 l) { return std::max(l.x * .3 + l.y * .6 + l.z * .1, .7 * std::max(l.x, std::max(l.y, l.z))); }; // a red lamp's light must be as smooth as a white one's
      const double ta = tone(a), tc = tone(c), tm = tone(m);
      return std::fabs(tm - (ta + tc) * .5) > .3 + .045 * std::min(ta, tc) || std::fabs(ta - tc) > 2 + .7 * std::min(ta, tc);
    }, [&](uint32_t i, uint32_t j) {
      if (hidden(i) == hidden(j)) return 0.0;
      const double l = drift::Length(place(j) - place(i)), t = hidden(i) ? seen(j, i) : seen(i, j);
      if (t * l < kNear || (1 - t) * l < kNear) return 0.0;
      const double at = t - .001 / l;
      return hidden(i) ? 1 - at : at;
    });
    // such a corner goes on as what one sees beside it does
    struct Edge { double left = 1e9; V3 at; };
    std::unordered_map<uint32_t, Edge> edges;
    for (size_t t = 0; t < b.idx.size(); ++t) {
      const uint32_t k = b.idx[t];
      if (!hidden(k)) continue;
      for (size_t o = t / 3 * 3; o < t / 3 * 3 + 3; ++o) {
        const uint32_t j = b.idx[o];
        if (hidden(j)) continue;
        const V3 to = place(k) - place(j);
        const double l = drift::Length(to), at = seen(j, k) * l;
        Edge& e = edges[k];
        if (l - at < e.left) e = {l - at, place(j) + to * (std::max(0.0, at - .002) / std::max(l, 1e-9))};
      }
    }
    b.sun.resize(b.Verts() * 4);
    b.way.resize(b.Verts() * 3);
    for (uint32_t k = 0; k < b.Verts(); ++k) {
      const auto edge = hidden(k) ? edges.find(k) : edges.end();
      if (edge == edges.end() && hidden(k)) { // all round it is out of sight
        for (int c = 0; c < 4; ++c) b.sun[k * 4 + static_cast<size_t>(c)] = c == 3 ? 0.f : static_cast<float>(how.more[c] * .5);
        for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] = 0;
        continue;
      }
      const Falls& is = light(edge == edges.end() ? stand(k) : edge->second.at, way(k));
      const V3 l = is.light, n = way(k), w = is.way - n * drift::Dot(is.way, n); // known for a corner that looks nearly the same way: laid into this one's surface
      for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] = static_cast<float>(w[c]);
      float* out = &b.sun[k * 4];
      out[0] = static_cast<float>(l.x);
      out[1] = static_cast<float>(l.y);
      out[2] = static_cast<float>(l.z);
      out[3] = static_cast<float>(is.lamps);
      if (const double own = printed ? kOwn * static_cast<double>(b.col[k * size_t{4} + 3]) : 0; own > 0) {
        const double all = l.x + l.y + l.z, less = all / (all + 3 * own);
        for (int c = 0; c < 3; ++c) out[c] += static_cast<float>(own);
        out[3] *= static_cast<float>(less);
        for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] *= static_cast<float>(less);
      }
    }
  }
}

void ShineEvenly(Piece& p, glow::V3 light, double lens) {
  Settle(p);
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    b.sun.resize(b.Verts() * 4);
    const bool lamp = IsLens(static_cast<Surface>(s));
    if (!lamp) b.way.resize(b.Verts() * 3);
    for (size_t k = 0; k < b.Verts(); ++k) {
      const glow::V3 n{b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]};
      const double much = .72 + .28 * n.y; // more on what looks up
      b.sun[k * 4] = static_cast<float>(lamp ? lens : light.x * much);
      b.sun[k * 4 + 1] = static_cast<float>(lamp ? lens : light.y * much);
      b.sun[k * 4 + 2] = static_cast<float>(lamp ? lens : light.z * much);
      b.sun[k * 4 + 3] = lamp ? 0.f : .5f;
      if (lamp) continue;
      const glow::V3 way = (glow::V3{0, 1, 0} - n * n.y) * (.28 / (much * kWayMost));
      for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] = static_cast<float>(way[c]);
    }
  }
}

} // namespace mesh
} // namespace yr
