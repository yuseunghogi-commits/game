#include "Core/YRDriftLight.h"

#include <algorithm>
#include <unordered_map>

namespace yr {
namespace drift {

namespace {
constexpr int kRays = 18, kBounces = 3;
constexpr double kPi = 3.14159265358979323846;
constexpr V3 kSeep{4.6, 5.8, 7.2}; // enough to tell a wall from a doorway where no lamp and no mist reaches
constexpr double kReach = 10;      // of a lamp
constexpr double kFar = 45;        // from here on there is only mist

/** Directions about +y, more of them the steeper they are. */
struct Fan {
  V3 dir[kDirs][kRays];
  Fan() {
    for (int d = 0; d < kDirs; ++d) {
      const V3 n = DirOf(d), u = DirOf((d / 2 * 2 + 2) % 6), v = Cross(n, u);
      for (int i = 0; i < kRays; ++i) {
        const double q = (i + 0.5) / kRays, a = 2.399963229728653 * i + 0.7 * d, s = std::sqrt(q), c = std::sqrt(1 - q);
        dir[d][i] = Unit(u * (std::cos(a) * s) + v * (std::sin(a) * s) + n * c);
      }
    }
  }
};

struct Place { V3 p; int dir; Look look; float shade; };
double Toned(V3 l) { return l.x * .3 + l.y * .6 + l.z * .1; } // how bright it looks
constexpr double kLow = .12; // light that only just grazes a surface would bring out more relief than there is

uint64_t Key(V3 p, int dir, double cell) {
  const auto q = [&](double v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / cell)) + 4096) & 0x1fff; };
  return q(p.x) | (q(p.y) << 13) | (q(p.z) << 26) | (static_cast<uint64_t>(dir) << 39);
}
V3 Times(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
} // namespace

V3 Glow(V3 d, double y) {
  // paler above, darker below, and never quite the same on two sides: blocks have to have a shape in it
  const double k = (1 + 0.34 * d.y + 0.13 * d.x - 0.09 * d.z) * (0.86 + 0.34 * std::min(1.0, std::max(-1.0, y / 60)));
  return V3{14.0, 19.4, 23.2} * k;
}
V3 MistColour(double y) { return Glow({0, 0, 0}, y) * 0.94; }

double LightAt(int i, int n, double w) {
  if (i <= 0) return 0;
  if (i >= n - 1) return w;
  if (n < 5) return w * i / (n - 1); // short: evenly
  const double e = 0.3;
  return e + (w - 2 * e) * (i - 1) / (n - 3);
}
int LightCount(double w, bool indoors) {
  if (w < 0.9) return 2;
  if (w < 1.8) return 3;
  if (w < 3.3) return 4;
  return 3 + static_cast<int>(std::ceil((w - 0.6) / (indoors ? 1.25 : 3.2)));
}

void Reserve(Map& m) {
  size_t n = 0;
  for (std::vector<Facet>* list : {&m.facets, &m.shardFacets})
    for (Facet& f : *list) {
      f.nu = static_cast<uint16_t>(LightCount(f.w, f.indoors));
      f.nv = static_cast<uint16_t>(LightCount(f.h, f.indoors));
      f.light = static_cast<uint32_t>(n);
      n += static_cast<size_t>(f.nu) * f.nv;
    }
  m.light.assign(n, V3{0, 0, 0});
  m.led.assign(n, V3{0, 0, 0});
}

V3 LightOn(const Map& m, const Facet& f, double a, double b) {
  auto Find = [](double x, int n, double w, int& i, double& t) {
    for (i = 0; i < n - 2 && LightAt(i + 1, n, w) < x; ++i) {}
    const double p = LightAt(i, n, w), q = LightAt(i + 1, n, w);
    t = q > p ? std::min(1.0, std::max(0.0, (x - p) / (q - p))) : 0;
  };
  int i = 0, j = 0; double s = 0, t = 0;
  Find(a, f.nu, f.w, i, s); Find(b, f.nv, f.h, j, t);
  auto L = [&](int x, int y) { return m.light[f.light + static_cast<size_t>(y) * f.nu + static_cast<size_t>(x)]; };
  return (L(i, j) * (1 - s) + L(i + 1, j) * s) * (1 - t) + (L(i, j + 1) * (1 - s) + L(i + 1, j + 1) * s) * t;
}

void BakeLight(Map& m, const ForEach& given) {
  const ForEach each = given ? given : ForEach([](int n, const std::function<void(int)>& job) { for (int i = 0; i < n; ++i) job(i); });
  static const Fan fan;
  if (m.light.empty()) Reserve(m);
  const size_t n = m.light.size();
  std::vector<Place> places(n);
  std::vector<const Facet*> facets;
  for (const std::vector<Facet>* list : {&m.facets, &m.shardFacets})
    for (const Facet& f : *list) {
      facets.push_back(&f);
      for (int j = 0; j < f.nv; ++j)
        for (int i = 0; i < f.nu; ++i) {
          // a little inwards from the rim, where the next wall begins
          const double e = std::min(0.05, 0.2 * std::min(f.w, f.h));
          const double a = std::min(f.w - e, std::max(e, LightAt(i, f.nu, f.w))), b = std::min(f.h - e, std::max(e, LightAt(j, f.nv, f.h)));
          places[f.light + static_cast<size_t>(j) * f.nu + static_cast<size_t>(i)] = {f.At(a, b) + DirOf(f.dir) * 0.015, f.dir, f.look, f.shade};
        }
    }
  std::vector<Box3> reach;
  for (const Lamp& l : m.lamps) reach.push_back(Grown(Round(l.at, l.at), kReach));
  Tree lamps;
  lamps.Build(reach);

  std::vector<V3> direct(n), all(n), next(n), led(n);
  std::vector<uint32_t> hits(n * kRays);
  constexpr uint32_t kSky = 0xffffffffu, kNone = 0xfffffffeu;
  // cells of space, for finding the light where a ray ends
  std::unordered_map<uint64_t, uint32_t> fine, coarse;
  fine.reserve(n); coarse.reserve(n / 4);
  std::vector<uint32_t> fineOf(n), coarseOf(n);
  for (size_t i = 0; i < n; ++i) {
    fineOf[i] = fine.emplace(Key(places[i].p, places[i].dir, 1.0), static_cast<uint32_t>(fine.size())).first->second;
    coarseOf[i] = coarse.emplace(Key(places[i].p, places[i].dir, 3.0), static_cast<uint32_t>(coarse.size())).first->second;
  }
  const uint32_t split = static_cast<uint32_t>(fine.size());

  constexpr int kBatch = 512;
  const int batches = static_cast<int>((n + kBatch - 1) / kBatch);
  each(batches, [&](int batch) {
    for (size_t i = static_cast<size_t>(batch) * kBatch; i < std::min(n, static_cast<size_t>(batch + 1) * kBatch); ++i) {
      const Place& q = places[i];
      const V3 normal = DirOf(q.dir);
      V3 sum;
      // the lamps
      lamps.Near(Round(q.p, q.p), [&](int k) {
        const Lamp& l = m.lamps[static_cast<size_t>(k)];
        const V3 to = l.at - q.p;
        const double d2 = Dot(to, to);
        if (d2 > kReach * kReach) return true;
        const V3 shine = DirOf(l.dir);
        if (Dot(to, normal) <= -0.4 || -Dot(to, shine) <= -0.4) return true;
        const int ways = d2 < 36 ? 2 : 1;
        const int along = l.w >= l.d ? 0 : 1;
        // which way the panel is long: across its direction
        const V3 u = DirOf((AxisOf(l.dir) + 1) % 3 * 2), v = Cross(shine, u);
        for (int s = 0; s < ways; ++s) {
          const double o = ways == 1 ? 0 : (s ? 0.28 : -0.28);
          const V3 from = l.at + (along ? v : u) * o * std::max(l.w, l.d);
          const V3 t = from - q.p;
          const double r2 = std::max(0.12, Dot(t, t)), r = std::sqrt(Dot(t, t));
          if (r < 1e-3) continue;
          const double c = Dot(t, normal) / r, e = -Dot(t, shine) / r;
          if (c <= 0 || e <= 0) continue;
          if (m.Ray(q.p, t * (1 / r), r - 0.03) >= 0) continue;
          const double fade = 1 - r2 / (kReach * kReach);
          if (fade <= 0) continue;
          const double g = l.lumens / (kPi * kPi) * c * e / r2 * fade / ways;
          sum = sum + V3{1.0, 0.93, 0.78} * g;
          led[i] = led[i] + t * (Toned({1.0, 0.93, 0.78}) * g / (r * std::max(c, kLow)));
        }
        return true;
      });
      // what comes from all sides
      V3 sky;
      for (int k = 0; k < kRays; ++k) {
        const V3 d = fan.dir[q.dir][k];
        double at = 0;
        const int s = m.Ray(q.p, d, kFar, &at);
        uint32_t& hit = hits[i * kRays + static_cast<size_t>(k)];
        if (s < 0) {
          hit = kSky;
          const V3 g = Glow(d, q.p.y);
          sky = sky + g;
          led[i] = led[i] + d * (Toned(g) / (kRays * std::max(Dot(d, normal), kLow)));
          continue;
        }
        // light from far off comes through mist
        const V3 p = q.p + d * at;
        const Box3& b = m.solids[static_cast<size_t>(s)].b;
        int face = 0; double best = 1e9;
        for (int a = 0; a < 3; ++a) {
          if (std::fabs(p[a] - b.lo[a]) < best && d[a] > 0) { best = std::fabs(p[a] - b.lo[a]); face = a * 2 + 1; }
          if (std::fabs(p[a] - b.hi[a]) < best && d[a] < 0) { best = std::fabs(p[a] - b.hi[a]); face = a * 2; }
        }
        const V3 g = p + DirOf(face) * 0.015;
        auto c = fine.find(Key(g, face, 1.0));
        if (c != fine.end()) hit = c->second;
        else {
          auto w = coarse.find(Key(g, face, 3.0));
          hit = w != coarse.end() ? split + w->second : kNone;
        }
      }
      direct[i] = sum + sky * (1.0 / kRays) + kSeep; // and a little gets in everywhere
    }
  });
  all = direct;
  std::vector<V3> cell(split + coarse.size());
  std::vector<float> weight(cell.size());
  for (int bounce = 0; bounce < kBounces; ++bounce) {
    std::fill(cell.begin(), cell.end(), V3{});
    std::fill(weight.begin(), weight.end(), 0.f);
    for (size_t i = 0; i < n; ++i) {
      const V3 out = Times(all[i], Albedo(places[i].look)) * static_cast<double>(places[i].shade);
      cell[fineOf[i]] = cell[fineOf[i]] + out; weight[fineOf[i]] += 1;
      cell[split + coarseOf[i]] = cell[split + coarseOf[i]] + out; weight[split + coarseOf[i]] += 1;
    }
    for (size_t i = 0; i < cell.size(); ++i) if (weight[i] > 0) cell[i] = cell[i] * (1.0 / static_cast<double>(weight[i]));
    each(batches, [&](int batch) {
      for (size_t i = static_cast<size_t>(batch) * kBatch; i < std::min(n, static_cast<size_t>(batch + 1) * kBatch); ++i) {
        V3 sum;
        for (int k = 0; k < kRays; ++k) {
          const uint32_t h = hits[i * kRays + static_cast<size_t>(k)];
          if (h >= kNone) continue;
          sum = sum + cell[h];
          if (bounce < kBounces - 1) continue;
          const int dir = places[i].dir;
          const V3 d = fan.dir[dir][k];
          led[i] = led[i] + d * (Toned(cell[h]) / (kRays * std::max(Dot(d, DirOf(dir)), kLow)));
        }
        next[i] = direct[i] + sum * (1.0 / kRays);
      }
    });
    all.swap(next);
  }
  // even out what the few rays leave uneven: not the lamps' own light, which has true edges
  each(static_cast<int>(facets.size()), [&](int k) {
    const Facet& f = *facets[static_cast<size_t>(k)];
    for (int j = 0; j < f.nv; ++j)
      for (int i = 0; i < f.nu; ++i) {
        V3 sum, way; double w = 0;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
          const int a = i + x, b = j + y;
          if (a < 0 || b < 0 || a >= f.nu || b >= f.nv) continue;
          const double q = (x ? 1 : 2) * (y ? 1 : 2);
          sum = sum + all[f.light + static_cast<size_t>(b) * f.nu + static_cast<size_t>(a)] * q; w += q;
          way = way + led[f.light + static_cast<size_t>(b) * f.nu + static_cast<size_t>(a)] * q;
        }
        const size_t at = f.light + static_cast<size_t>(j) * f.nu + static_cast<size_t>(i);
        m.light[at] = all[at] * 0.35 + sum * (0.65 / w);
        m.led[at] = led[at] * 0.35 + way * (0.65 / w);
      }
  });
}

} // namespace drift
} // namespace yr
