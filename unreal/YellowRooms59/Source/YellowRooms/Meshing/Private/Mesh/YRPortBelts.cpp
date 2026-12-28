// Level 11: what carries baggage and people through the airport, the bridges behind its gates, and what is outside.
// Its rooms: YRPortMesh.cpp.
#include "Mesh/YRPortMesh.h"

#include "Mesh/YRMetroMesh.h"
#include "YRCloth.h"
#include "YRDressing.h"
#include "YRStationThing.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace port;
using plan::P2;

namespace {

Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }
constexpr Tint kTeal{.10f, .34f, .34f}, kSignal{.86f, .62f, .06f}, kSteel{.56f, .57f, .57f}, kInk{.07f, .07f, .07f}, kRubber{.10f, .10f, .105f}, kPlinth{.42f, .43f, .43f};
V3 Our(drift::V3 a) { return {a.x, a.y, a.z}; }
Base Along(V3 at, P2 way) { return Standing(at.x, at.z, std::atan2(way.z, way.x)).On(0, at.y, 0); }

// ---------------------------------------------------------------------------------------------------- belts at rest

/** What a straight belt lies in, `l` long from b on, its top at `high`. `sides`: 1 the one at -z, 2 at +z, as ledges to climb up by. */
void Bed(Piece& p, const Base& b, double l, double high, int sides, int frames = 3) {
  Writer s = Of(p, Surface::Metal, kSteel), g = Of(p, Surface::Metal, kPlinth), k = Of(p, Surface::CarTrim, kRubber), y = Of(p, Surface::Gloss, kSignal);
  Bar(k, b, 0, high - .10, -kBeltHalf, l, high - .012, kBeltHalf, false, 4);
  const double ledge = kLedgeHigh + (std::fabs(b.x.x) > .5 ? .001 : 0); // where two belts cross their ledges do
  for (int e = 0; e < 2; ++e) {
    const double w = e ? 1 : -1;
    const auto bar = [&](Writer& q, double z0, double z1, double y0, double y1, int hidden) { Bar(q, b, 0, y0, std::min(w * z0, w * z1), l, y1, std::max(w * z0, w * z1), false, hidden); };
    if (frames & (1 << e)) { bar(s, kBeltHalf, kBeltHalf + .07, high - .12, high + .05, 0); bar(g, kBeltHalf - .06, kBeltHalf + .02, 0, high - .10, 4 | 8); }
    if (sides & (1 << e)) { bar(g, kBeltHalf + .02, kBeltHalf + .07 + kLedge, 0, ledge, 4); bar(y, kBeltHalf + .07 + kLedge - .03, kBeltHalf + .075 + kLedge, ledge - .03, ledge + .003, 4); }
  }
}
/** Strips of rubber that hang in an opening `half` wide, from `top` down; b on the floor below, x across. */
void Flaps(Piece& p, const Base& b, double half, double foot, double top) {
  Writer k = Of(p, Surface::CarTrim, kRubber);
  const int n = static_cast<int>(half * 2 / .16);
  for (int q = 0; q < n; ++q) {
    const double x0 = -half + q * 2 * half / n + .004, x1 = -half + (q + 1) * 2 * half / n - .004, z = q % 2 ? .008 : -.008;
    const V3 v[4] = {b.At(x0, foot, z * 2.5), b.At(x1, foot, z * 2.5), b.At(x1, top, z), b.At(x0, top, z)};
    Sheet(k, v);
  }
}

void ChutePart(Piece& p, const Level& L, int which) {
  const Chute& c = L.chutes[static_cast<size_t>(which)];
  const Base b = Standing(c.at.x, c.at.z, c.turn);
  Writer m = Of(p, Surface::Metal, {.38f, .39f, .39f}), o = Of(p, Surface::Metal, {.30f, .31f, .31f}), k = Of(p, Surface::CarTrim, kRubber), s = Of(p, Surface::Metal, kSteel), y = Of(p, Surface::Gloss, kSignal);
  constexpr int n = 16;
  for (int q = 0; q < n; ++q) {
    const double a = kChuteLong * q / n, e = kChuteLong * (q + 1) / n, ya = ChuteAt(a), ye = ChuteAt(e);
    const float one[4] = {1, 1, 1, 1};
    for (double z : {-1.0, 1.0}) {
      const auto strip = [&](Writer& w, double v, double y0, double y1) { const V3 t[4] = {b.At(a, ya + y0, z * v), b.At(e, ye + y0, z * v), b.At(e, ye + y1, z * v), b.At(a, ya + y1, z * v)}; Face(w, t, b.Dir(0, 0, -z), {a, -ya - y0, e, -ye - y0, e, -ye - y1, a, -ya - y1}, one); };
      strip(m, kChuteHalf, -.1, kChuteLid);
      strip(s, kBeltHalf + .02, -.02, .07);
      const V3 t[4] = {b.At(a, ya + .07, z * (kBeltHalf + .02)), b.At(e, ye + .07, z * (kBeltHalf + .02)), b.At(e, ye + .07, z * kChuteHalf), b.At(a, ya + .07, z * kChuteHalf)};
      Face(s, t, b.Dir(0, 1, 0), {a, 0, e, 0, e, .25, a, .25}, one);
      if (q % 2) Bar(o, b.On((a + e) / 2, 0, z * (kChuteHalf - .02)), -.02, (ya + ye) / 2 + .07, -.02, .02, (ya + ye) / 2 + kChuteLid, .02, true, 0);
    }
    const V3 t[4] = {b.At(a, ya - .012, -kBeltHalf - .02), b.At(e, ye - .012, -kBeltHalf - .02), b.At(e, ye - .012, kBeltHalf + .02), b.At(a, ya - .012, kBeltHalf + .02)};
    Face(k, t, b.Dir(0, 1, 0), {a, 0, e, 0, e, 1.1, a, 1.1}, one);
    constexpr double lid = kChuteLid + .003; // just over the head of the opening it comes out of
    const V3 u[4] = {b.At(a, ya + lid, -kChuteHalf), b.At(e, ye + lid, -kChuteHalf), b.At(e, ye + lid, kChuteHalf), b.At(a, ya + lid, kChuteHalf)};
    Face(o, u, b.Dir(0, -1, 0), {a, 0, e, 0, e, 1.6, a, 1.6}, one);
  }
  for (double u : {3.4, 8.6}) { const Base q = b.On(u, ChuteAt(u) + 1.7, kChuteHalf - .02); Writer g = Of(p, Surface::WindowGlass, {1.f, .98f, .92f}), f = Of(p, Surface::Metal, kSteel); Bar(f, q, -.16, -.07, -.04, .16, .07, .0, false, 0); Bar(g, q, -.14, -.05, -.05, .14, .05, -.04, false, 32); }
  // below: out of the duct, over to the long belt
  const V3 foot{c.at.x, 0, c.at.z};
  const double in = L.sort[1] - c.at.z, end = L.belts.feed.p[0].z - kBeltHalf - .07 - c.at.z;
  Bed(p, Along(foot, {0, 1}), in, kBeltHigh, 0);
  Bed(p, Along({foot.x, 0, foot.z + in}, {0, 1}), end - in, kBeltHigh, 3);
  Flaps(p, Standing(c.at.x, L.sort[1] - .03, 0), kChuteHalf - .02, kBeltHigh + .10, kBeltHigh + kChuteLid);
  Bar(y, Standing(c.at.x, L.sort[1] + .01, 0), -kChuteHalf - .1, kBeltHigh + kChuteLid, -.02, kChuteHalf + .1, kBeltHigh + kChuteLid + .12, .03, false, 0);
}

void IslandPart(Piece& p, const Level& L, int which) {
  const Line& l = L.belts.in[which];
  const V3 a = Our(l.p[0]);
  const double end = L.hall[3] + .5 - a.z;
  const Base b = Along({a.x, kUp, a.z}, {0, 1}); // z of it is -x of the hall
  Bed(p, b, end - .5, kBeltHigh, 3);
  Bed(p, b.On(end - .5, 0, 0), .5, kBeltHigh, 0);
  Writer s = Of(p, Surface::Metal, kSteel), k = Of(p, Surface::CarTrim, kRubber), g = Of(p, Surface::Gloss, {.80f, .81f, .80f}), t = Of(p, Surface::Gloss, kTeal), y = Of(p, Surface::Gloss, kSignal);
  Soft(s, b, -.16, 0, -kBeltHalf - .07, 0, kBeltHigh + .05, kBeltHalf + .07, .04);
  // a box over it all the way, that says which it is by nothing but its colour
  for (double x = 1.5; x < end - 1; x += 6.6) for (double z : {-1.0, 1.0}) Tube(s, b.At(x, kBeltHigh, z * (kBeltHalf + .035)), b.At(x, 2.62, z * (kBeltHalf + .035)), .028, .028, 8);
  Bar(g, b, .6, 2.60, -kBeltHalf - .10, end - 1.2, 2.95, kBeltHalf + .10, false, 0);
  for (double z : {-1.0, 1.0}) { const double v = z * (kBeltHalf + .10); Bar(t, b, .6, 2.62, std::min(v, v + z * .004), end - 1.2, 2.70, std::max(v, v + z * .004), false, 0); }
  { Writer d = Of(p, Surface::Gloss, {.16f, .165f, .165f}); for (double x = .6 + 1.65; x < end - 1.3; x += 1.65) for (double z : {-1.0, 1.0}) { const double v = z * (kBeltHalf + .10); Bar(d, b, x - .003, 2.7005, std::min(v, v + z * .0008), x + .003, 2.9495, std::max(v, v + z * .0008), true, 1 | 2 | 4 | 8 | (z < 0 ? 32 : 16)); } }
  for (double x = 2; x < end - 3; x += 3.3) { Writer w = Of(p, Surface::WindowGlass, {.95f, .95f, .91f}); Bar(w, b, x, 2.592, -.09, x + 1.6, 2.60, .09, false, 8); }
  Flaps(p, Standing(a.x, L.hall[3] + .1, 0).On(0, kUp, 0), kChuteHalf - .02, kBeltHigh + .10, kBeltHigh + kChuteLid);
  for (const Desk& d : L.desks) {
    if (d.island != which) continue;
    const double e = d.at.x > a.x ? 1 : -1;
    const Base q = Standing(a.x, d.at.z, e > 0 ? 0 : kPi).On(0, kUp, 0); // x away from the belt
    const double x0 = kBeltHalf + .07 + kLedge, x1 = 2.62;
    Bar(s, q, x0, 0, -.42, x1, kLedgeHigh - .02, .42, false, 4);
    Bar(k, q, x0 + .03, kLedgeHigh - .02, -.36, x1 - .06, kLedgeHigh, .36, false, 4);
    Bar(y, q, x1 - .05, kLedgeHigh - .02, -.42, x1 + .003, kLedgeHigh + .003, .42, false, 4);
    for (double z : {-.42, .39}) Bar(s, q, x0 + .02, kLedgeHigh - .02, z, x1 - .25, kLedgeHigh + .14, z + .03, false, 4);
    for (double x = x0 + .3; x < x1 - .2; x += .3) Bar(s, q, x - .004, kLedgeHigh, -.36, x + .004, kLedgeHigh + .003, .36, false, 4);
    Tube(s, q.At(x0 + .12, kLedgeHigh, .50), q.At(x0 + .12, 1.32, .50), .016, .016, 7);
    Bar(k, q, x0 + .10, 1.26, .36, x0 + .14, 1.44, .64, false, 0);
    Writer w = Of(p, Surface::WindowGlass, {.16f, .22f, .20f});
    Bar(w, q, x0 + .14, 1.29, .39, x0 + .143, 1.41, .61, false, 1);
  }
}

/** The long belt, from the wall it comes out of to the parting; and the cage along the last of it. */
double LongFrom(const Level& L) { return L.belts.feed.p[0].x; }
double PartAt(const Level& L) { return L.belts.out.p[0].x; }
void Cage(Piece& p, double x0, double x1, double z, const std::vector<std::pair<double, double>>& gaps, double side) {
  Writer s = Of(p, Surface::Metal, {.46f, .47f, .47f}), y = Of(p, Surface::Gloss, kSignal);
  const double v = z + side * (kBeltHalf + .07 + kLedge + .03);
  double at = x0;
  std::vector<std::pair<double, double>> runs;
  for (const auto& g : gaps) { runs.push_back({at, g.first}); at = g.second; }
  runs.push_back({at, x1});
  for (const auto& r : runs) {
    const double l = r.second - r.first;
    if (l < .2) continue;
    const int n = std::max(1, static_cast<int>(std::lround(l / 1.6)));
    for (int k = 0; k <= n; ++k) { const double x = r.first + l * k / n; Bar(s, Standing(x, v, 0), -.03, 0, -.03, .03, 2.4, .03, true, 4); }
    for (double h : {.30, 1.30, 2.36}) Bar(h > .5 && h < 2 ? y : s, Standing(r.first, v, 0), 0, h - .02, -.015, l, h + .02, .015, false, 0);
    const int bars = static_cast<int>(l / .15);
    for (int k = 1; k < bars; ++k) { const double x = r.first + l * k / bars; Tube(s, {x, .30, v}, {x, 2.36, v}, .007, .007, 4); }
  }
}
void LongPart(Piece& p, const Level& L, int which) {
  const double z = L.belts.feed.p[0].z, from = LongFrom(L), to = PartAt(L) - kBeltHalf - .0, each = (to - from) / kLongParts, x0 = from + which * each, x1 = x0 + each;
  // where the belts from above come in there is no edge on that side
  std::vector<double> cuts{x0, x1, std::max(x0, std::min(x1, L.sort[0]))};
  for (const Chute& c : L.chutes) for (double e : {-1.0, 1.0}) cuts.push_back(std::max(x0, std::min(x1, c.at.x + e * (kBeltHalf + .07))));
  std::sort(cuts.begin(), cuts.end());
  for (size_t k = 1; k < cuts.size(); ++k) {
    const double a = cuts[k - 1], e = cuts[k], m = (a + e) / 2;
    if (e - a < .001) continue;
    bool open = false;
    for (const Chute& c : L.chutes) open = open || std::fabs(m - c.at.x) < kBeltHalf + .07;
    const bool duct = m < L.sort[0];
    Bed(p, Along({a, 0, z}, {1, 0}), e - a, kBeltHigh, duct ? 0 : open ? 2 : 3, open ? 2 : 3);
  }
  if (which == 0) Flaps(p, Standing(L.sort[0] - .03, z, kPi / 2), kChuteHalf - .02, kBeltHigh + .08, kBeltHigh + kChuteLid);
  if (which < kLongParts - 1) return;
  const double part = PartAt(L), read = part - kReader;
  for (double e : {-1.0, 1.0}) {
    std::vector<std::pair<double, double>> gaps;
    if (e < 0) for (const Chute& c : L.chutes) if (c.at.x > part - kCaged) gaps.push_back({c.at.x - 1, c.at.x + 1});
    Cage(p, part - kCaged, part - kBeltHalf - .36, z, gaps, e);
  }
  // what looks for tags
  Writer g = Of(p, Surface::Gloss, {.68f, .70f, .69f}), t = Of(p, Surface::Gloss, kTeal), k = Of(p, Surface::Gloss, kInk);
  const Base b = Standing(read, z, 0);
  for (double e : {-1.0, 1.0}) { Soft(g, b, -.35, kLedgeHigh, e < 0 ? -.86 : .66, .35, 2.62, e < 0 ? -.66 : .86, .03); Bar(t, b, -.353, 1.2, e < 0 ? -.84 : .68, .353, 1.3, e < 0 ? -.68 : .84, false, 0); Bar(k, b, -.10, .75, e < 0 ? -.662 : .655, .10, 1.05, e < 0 ? -.655 : .662, false, 0); }
  Soft(g, b, -.35, 2.58, -.86, .35, 2.92, .86, .03);
  { Writer w = Of(p, Surface::WindowGlass, {1.f, .16f, .08f}); Bar(w, b, -.01, .60, -.6635, .01, 1.2, -.655, true, 16); }
}
void PartingPart(Piece& p, const Level& L) {
  const double z = L.belts.feed.p[0].z, part = PartAt(L), wall = L.sort[2], end = L.belts.out.p.back().x;
  Writer s = Of(p, Surface::Metal, kSteel), g = Of(p, Surface::Metal, kPlinth);
  const Base m = Standing(part, z, 0);
  Bar(g, m, -kBeltHalf, 0, -kBeltHalf - .07, kBeltHalf, kBeltHigh - .06, kBeltHalf + .07, false, 4);
  Bar(s, m, -kBeltHalf, kBeltHigh - .06, -kBeltHalf, kBeltHalf, kBeltHigh - .004, kBeltHalf + .07, false, 4);
  Bar(s, m, -kBeltHalf, kBeltHigh - .10, -kBeltHalf - .07, kBeltHalf, kBeltHigh + .05, -kBeltHalf, false, 4);
  for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) { Writer k = Of(p, Surface::CarTrim, {.16f, .16f, .16f}); Disc(k, m.At(-.46 + i * .184, kBeltHigh - .002, -.46 + j * .184), {0, 1, 0}, .05, 10); }
  Bar(g, m, -kBeltHalf, 0, -kBeltHalf - .07 - kLedge, kBeltHalf, kLedgeHigh, -kBeltHalf - .07, false, 4);
  Bed(p, Along({part + kBeltHalf, 0, z}, {1, 0}), wall - part - kBeltHalf, kBeltHigh, 3);
  Bed(p, Along({wall, 0, z}, {1, 0}), end - wall, kBeltHigh, 0);
  Cage(p, part - kBeltHalf - .36, wall, z, {}, -1);
  Cage(p, part + kBeltHalf + .36, wall, z, {}, 1);
  Flaps(p, Standing(wall + .03, z, kPi / 2), kChuteHalf - .02, kBeltHigh + .10, kBeltHigh + kChuteLid);
  Writer y = Of(p, Surface::Gloss, kSignal), k = Of(p, Surface::Gloss, kInk);
  for (int q = 0; q < 14; ++q) Bar(q % 2 ? k : y, Standing(wall - .02, z, kPi / 2), -kChuteHalf - .1 + q * (2 * kChuteHalf + .2) / 14, kBeltHigh + kChuteLid, 0, -kChuteHalf - .1 + (q + 1) * (2 * kChuteHalf + .2) / 14, kBeltHigh + kChuteLid + .14, .03, false, 0);
  { Writer f = Of(p, Surface::Metal, kSteel), w = Of(p, Surface::WindowGlass, {1.f, .98f, .92f}); const Base q = Standing(wall + 5, z + kChuteHalf - .02, 0).On(0, 2.2, 0); Bar(f, q, -.16, -.06, -.04, .16, .06, 0, false, 0); Bar(w, q, -.14, -.045, -.05, .14, .045, -.04, false, 32); }
}
void BackPart(Piece& p, const Level& L) {
  const V3 a = Our(L.belts.back.p[0]), b = Our(L.belts.back.p.back());
  const double from = kBeltHalf + .07;
  Bed(p, Along({a.x, 0, a.z + from}, {0, 1}), b.z - a.z - from - kBeltHalf - .14, kBeltHigh, 3);
  Writer s = Of(p, Surface::Metal, kSteel);
  const Base e = Along({a.x, 0, b.z - kBeltHalf - .14}, {0, 1}); // down onto the round
  const V3 t[4] = {e.At(0, kBeltHigh - .01, -kBeltHalf), e.At(.42, kRoundHigh + .03, -kBeltHalf), e.At(.42, kRoundHigh + .03, kBeltHalf), e.At(0, kBeltHigh - .01, kBeltHalf)};
  Face(s, t, e.Dir(.3, 1, 0), {0, 0, .42, 0, .42, 1.1, 0, 1.1}, {1, 1, 1, 1});
  for (double z : {-kBeltHalf - .07, kBeltHalf}) Bar(s, e, 0, 0, z, .42, kBeltHigh + .05, z + .07, false, 4);
}

/** Once round a loop at `R` from its middle line, counted from the end behind the wall. */
std::vector<P2> Track(const Loop& o, double R) {
  std::vector<P2> out;
  constexpr int bend = 16, straight = 14;
  for (int k = 0; k < straight; ++k) out.push_back({o.mid.x + R, o.mid.z + Loop::l * k / straight});
  for (int k = 0; k < bend; ++k) out.push_back({o.mid.x + R * std::cos(kPi * k / bend), o.mid.z + Loop::l + R * std::sin(kPi * k / bend)});
  for (int k = 0; k < straight; ++k) out.push_back({o.mid.x - R, o.mid.z + Loop::l * (straight - k) / straight});
  for (int k = 0; k < bend; ++k) out.push_back({o.mid.x - R * std::cos(kPi * k / bend), o.mid.z - R * std::sin(kPi * k / bend)});
  return out;
}
void LoopPart(Piece& p, const Level& L, int which) {
  const Loop& o = L.belts.loops[which];
  Writer s = Of(p, Surface::Metal, {.60f, .61f, .60f}), k = Of(p, Surface::CarTrim, kRubber), g = Of(p, Surface::Metal, {.50f, .51f, .50f}), t = Of(p, Surface::Gloss, kTeal);
  const float one[4] = {1, 1, 1, 1};
  const auto wall = [&](Writer& w, double R, double y0, double y1, double out) {
    const std::vector<P2> q = Track(o, R);
    double l = 0;
    for (size_t i = 0; i < q.size(); ++i) {
      const P2 a = q[i], b = q[(i + 1) % q.size()], e = plan::Unit(b - a);
      const double n = plan::Length(b - a);
      const V3 v[4] = {{a.x, y0, a.z}, {b.x, y0, b.z}, {b.x, y1, b.z}, {a.x, y1, a.z}};
      Face(w, v, {e.z * out, 0, -e.x * out}, {l, -y0, l + n, -y0, l + n, -y1, l, -y1}, one);
      l += n;
    }
  };
  const auto top = [&](Writer& w, double r0, double r1, double y) {
    const std::vector<P2> q = Track(o, r0), u = Track(o, r1);
    double l = 0;
    for (size_t i = 0; i < q.size(); ++i) {
      const size_t j = (i + 1) % q.size();
      const double n = plan::Length(u[j] - u[i]);
      const V3 v[4] = {{q[i].x, y, q[i].z}, {q[j].x, y, q[j].z}, {u[j].x, y, u[j].z}, {u[i].x, y, u[i].z}};
      Face(w, v, {0, 1, 0}, {l, 0, l + n, 0, l + n, r1 - r0, l, r1 - r0}, one);
      l += n;
    }
  };
  const double in = Loop::r - kBeltHalf - .04, off = Loop::r + kBeltHalf + .04;
  wall(s, off + .10, 0, kRoundHigh + .02, 1); top(s, off, off + .10, kRoundHigh + .02); wall(k, off + .104, .06, .14, 1);
  top(k, in, off, kRoundHigh - .014);
  wall(t, in, kRoundHigh - .02, kRoundHigh + .10, 1);
  // the middle of it is lidded
  top(g, in - .4, in, kRoundHigh + .10);
  const double w = in - .4;
  for (int i = 0; i < 9; ++i) { const double a = o.mid.z + Loop::l * i / 9, e = o.mid.z + Loop::l * (i + 1) / 9; Paint(g, {.50f, .51f, .50f}, i % 2 ? 1 : .94); g.Quad({o.mid.x - w, kRoundHigh + .10, a}, {o.mid.x + w, kRoundHigh + .10, a}, {o.mid.x + w, kRoundHigh + .10, e}, {o.mid.x - w, kRoundHigh + .10, e}, {0, 1, 0}); }
  for (double z : {o.mid.z, o.mid.z + Loop::l}) Disc(g, {o.mid.x, kRoundHigh + .0995, z}, {0, 1, 0}, w, 32);
  for (double e : {-1.0, 1.0}) for (double z : {L.sort[3] - .02, L.claim[1] + .02}) Flaps(p, Standing(o.mid.x + e * Loop::r, z, 0), kChuteHalf, kRoundHigh + .10, kBeltHigh + kChuteLid);
  // what stands on it in the hall: a lamp with nothing on its glass
  const Base m = Standing(o.mid.x, L.claim[1] + 9.2, 0).On(0, kRoundHigh + .10, 0);
  Soft(s, m, -.5, 0, -.10, .5, 2.0, .10, .03);
  for (double z : {-1.0, 1.0}) { Writer q = Of(p, Surface::WindowGlass, {.88f, .60f, .05f}); Bar(q, m, -.44, 1.30, z < 0 ? -.106 : .10, .44, 1.92, z < 0 ? -.10 : .106, false, z < 0 ? 32 : 16); }
}

} // namespace

Piece BuildBeltPart(const Level& L, int part) {
  Piece p;
  if (part < kLines) ChutePart(p, L, part);
  else if (part < 2 * kLines) { IslandPart(p, L, part - kLines); Kept(p); }
  else if (part < 2 * kLines + kLongParts) LongPart(p, L, part - 2 * kLines);
  else if (part == 2 * kLines + kLongParts) PartingPart(p, L);
  else if (part == 2 * kLines + kLongParts + 1) BackPart(p, L);
  else { LoopPart(p, L, part - 2 * kLines - kLongParts - 2); Kept(p); }
  return p;
}
P2 BeltPartAt(const Level& L, int part, double* reach, int* storey) {
  *storey = part >= kLines && part < 2 * kLines ? 1 : 0;
  if (part < kLines) { *reach = 9; return {L.chutes[static_cast<size_t>(part)].at.x, 87}; }
  if (part < 2 * kLines) { *reach = 19; return {L.chutes[static_cast<size_t>(part - kLines)].at.x, (L.belts.in[0].p[0].z + L.hall[3]) / 2}; }
  const double z = L.belts.feed.p[0].z, from = LongFrom(L), each = (PartAt(L) - from) / kLongParts;
  if (part < 2 * kLines + kLongParts) { *reach = each / 2; return {from + (part - 2 * kLines + .5) * each, z}; }
  if (part == 2 * kLines + kLongParts) { *reach = 25; return {(PartAt(L) + L.belts.out.p.back().x) / 2, z}; }
  if (part == 2 * kLines + kLongParts + 1) { *reach = 17; return {PartAt(L), (z + L.belts.back.p.back().z) / 2}; }
  const Loop& o = L.belts.loops[part - 2 * kLines - kLongParts - 2];
  *reach = 17;
  return {o.mid.x, o.mid.z + Loop::l / 2};
}

Piece BuildWalk(const Level& L, int which) {
  Piece p;
  const Moving& m = L.walks[static_cast<size_t>(which)];
  const double l = plan::Length(m.b - m.a);
  const Base b = Along({m.a.x, kUp, m.a.z}, plan::Unit(m.b - m.a));
  Writer s = Of(p, Surface::Metal, kSteel), g = Of(p, Surface::Gloss, {.70f, .75f, .75f}), k = Of(p, Surface::CarTrim, kRubber), y = Of(p, Surface::Gloss, kSignal), d = Of(p, Surface::CarTrim, {.05f, .05f, .05f});
  const int n = std::max(1, static_cast<int>(std::lround((l + .7) / 1.9))), cuts = std::max(1, static_cast<int>(l / 7)); // in lengths: 16 bit floats do not keep a picture 40 m long
  for (int q = 0; q < cuts; ++q) Bar(d, b, l * q / cuts, .001, -kMovingHalf, l * (q + 1) / cuts, .006, kMovingHalf, false, 4);
  for (double e : {-1.0, 1.0}) {
    const double z0 = e < 0 ? -kMovingHalf - .15 : kMovingHalf, z1 = z0 + .15, c = (z0 + z1) / 2;
    for (int q = 0; q < cuts; ++q) Bar(s, b, q ? l * q / cuts : -.35, 0, z0, q < cuts - 1 ? l * (q + 1) / cuts : l + .35, .16, z1, false, 4);
    for (int q = 0; q < n; ++q) { const double x0 = -.35 + q * (l + .7) / n, x1 = x0 + (l + .7) / n; Bar(g, b, x0 + .006, .16, c - .012, x1 - .006, .86, c + .012, false, 4 | 8); }
    for (int q = 0; q < cuts; ++q) Soft(k, b, q ? l * q / cuts - .025 : -.35, .86, c - .045, q < cuts - 1 ? l * (q + 1) / cuts + .025 : l + .35, .93, c + .045, .025); // (one's round end lies in the next, and no more of it)
    for (double x : {-.35, l + .35}) { // where the band goes round
      const double w = x < 0 ? -1 : 1;
      V3 was = b.At(x, .895, c);
      for (int q = 1; q <= 8; ++q) { const double a = kPi * q / 8; const V3 is = b.At(x + w * std::sin(a) * .36, .535 + .36 * std::cos(a), c); Tube(k, was, is, .035, .035, 8); was = is; }
      const V3 v[4] = {b.At(x, .16, c), b.At(x + w * .30, .30, c), b.At(x + w * .30, .74, c), b.At(x, .86, c)};
      Sheet(g, v);
    }
  }
  for (double x : {-1.0, l}) { Bar(s, b, x, .0, -kMovingHalf, x + 1.0, .012, kMovingHalf, false, 4); const double q = x < 0 ? -.05 : l; Bar(y, b, q, .010, -kMovingHalf, q + .05, .015, kMovingHalf, false, 4); for (int j = 0; j < 9; ++j) Bar(k, b, x + .12, .011, -.52 + j * .125, x + .88, .0135, -.48 + j * .125, false, 4); }
  Kept(p);
  return p;
}

// ---------------------------------------------------------------------------------------------------- what runs

namespace {
constexpr double kRib = .75, kPallet = .40;
constexpr int kStraight = 50, kBend = 14; // plates of a round
constexpr double kPlate = Loop::l / kStraight;
/** One plate of a round, its middle at b: x where it goes. They lie one over the other like scales. */
void Plate(Writer& w, const Base& b) {
  constexpr int n = 6;
  constexpr double back = .32, fore = .36, bow = .10;
  for (int k = 0; k < n; ++k) {
    const double z0 = -kBeltHalf + 2 * kBeltHalf * k / n, z1 = z0 + 2 * kBeltHalf / n;
    const auto bend = [&](double z) { return bow * (1 - (z / kBeltHalf) * (z / kBeltHalf)); };
    const V3 v[4] = {b.At(-back + bend(z0), 0, z0), b.At(fore + bend(z0), .016, z0), b.At(fore + bend(z1), .016, z1), b.At(-back + bend(z1), 0, z1)};
    Face(w, v, b.Dir(0, 1, 0), {-back, z0, fore, z0, fore, z1, -back, z1}, {.78f, 1.f, 1.f, .78f});
    const V3 u[4] = {v[1], v[2], b.At(fore + bend(z1), .002, z1), b.At(fore + bend(z0), .002, z0)};
    Face(w, u, b.Dir(1, 0, 0), {z0, 0, z1, 0, z1, .014, z0, .014}, {1.4f, 1.4f, 1.2f, 1.2f});
  }
}
/** A belt with ribs, `l` long; or people's, in plates of steel. */
void Ribbed(Piece& p, const Base& b, double l, bool people) {
  if (people) {
    Writer s = Of(p, Surface::Metal, {.34f, .35f, .35f}), d = Of(p, Surface::Metal, {.20f, .21f, .21f}), y = Of(p, Surface::Gloss, kSignal, .8);
    const int n = static_cast<int>(l / kPallet + .001);
    for (int k = 0; k < n; ++k) {
      const double x = k * kPallet;
      Bar(d, b, x + .004, .008, -kMovingHalf + .01, x + kPallet - .004, .012, kMovingHalf - .01, false, 4);
      for (int j = 0; j < 8; ++j) { const double z = -.52 + j * .1375; Bar(s, b, x + .008, .012, z, x + kPallet - .008, .020, z + .075, false, 4); }
      for (double z : {-kMovingHalf + .01, kMovingHalf - .05}) Bar(y, b, x + .006, .012, z, x + kPallet - .006, .021, z + .04, false, 4);
    }
    return;
  }
  Writer k = Of(p, Surface::CarTrim, {.15f, .15f, .155f}), r = Of(p, Surface::CarTrim, {.23f, .23f, .23f});
  const int n = static_cast<int>(l / kRib + .001);
  for (int q = 0; q < n; ++q) { Bar(k, b, q * kRib, -.008, -kBeltHalf + .01, (q + 1) * kRib, 0, kBeltHalf - .01, false, 1 | 2 | 4); Bar(r, b, q * kRib + .35, 0, -kBeltHalf + .03, q * kRib + .372, .008, kBeltHalf - .03, false, 4); }
}
struct Run { V3 at, way; double l; int storey; P2 mid; };
/** The straight belts, from where each begins. */
std::vector<Run> RunsOf(const Level& L) {
  std::vector<Run> out;
  const Belts& b = L.belts;
  for (int k = 0; k < kLines; ++k) {
    const std::vector<drift::V3>& q = b.in[k].p;
    const auto add = [&](drift::V3 a, drift::V3 e, int storey) { const drift::V3 d = drift::Unit(e - a); out.push_back({{a.x, a.y, a.z}, {d.x, d.y, d.z}, drift::Length(e - a), storey, {(a.x + e.x) / 2, (a.z + e.z) / 2}}); };
    add(q[0], q[1], 1); add(q[1], q[2], 0); add(q[2], {q[3].x, q[3].y, q[3].z - kBeltHalf}, 0);
  }
  const drift::V3 f = b.feed.p[0], e = b.out.p.back(), z = b.back.p.back();
  const double part = PartAt(L), to = part - kBeltHalf, each = std::floor((to - f.x) / kLongParts / kRib) * kRib;
  for (int k = 0; k < kLongParts; ++k) { const double x0 = f.x + k * each, x1 = k == kLongParts - 1 ? to : x0 + each; out.push_back({{x0, f.y, f.z}, {1, 0, 0}, x1 - x0 + (k < kLongParts - 1 ? kRib : 0), 0, {(x0 + x1) / 2, f.z}}); }
  out.push_back({{part + kBeltHalf, e.y, e.z}, {1, 0, 0}, e.x - part - kBeltHalf, 0, {(part + e.x) / 2, e.z}});
  out.push_back({{z.x, kBeltHigh, f.z + kBeltHalf + .07}, {0, 0, 1}, z.z - f.z - 2 * kBeltHalf - .21, 0, {z.x, (f.z + z.z) / 2}});
  return out;
}
} // namespace

std::vector<Runner> Runners(const Level& L) {
  std::vector<Runner> out;
  for (size_t k = 0; k < L.walks.size(); ++k) {
    const Moving& m = L.walks[k];
    const P2 e = plan::Unit(m.b - m.a);
    Runner r;
    r.at = {m.a.x, kUp, m.a.z}; r.way = {e.x, 0, e.z}; r.pitch = r.step = kPallet; r.mid = (m.a + m.b) * .5; r.reach = plan::Length(m.b - m.a) / 2; r.storey = 1; r.walk = static_cast<int>(k);
    out.push_back(r);
  }
  for (const Run& q : RunsOf(L)) { Runner r; r.at = {q.at.x, q.at.y, q.at.z}; r.way = {q.way.x, q.way.y, q.way.z}; r.pitch = r.step = kRib; r.mid = q.mid; r.reach = q.l / 2; r.storey = q.storey; out.push_back(r); }
  for (int k = 0; k < 3; ++k) {
    const Loop& o = L.belts.loops[k];
    const double bend = kPi * Loop::r / 2;
    for (int e = 0; e < 8; ++e) {
      Runner r;
      r.step = kPlate;
      r.mid = {o.mid.x, o.mid.z + Loop::l / 2};
      r.reach = 17;
      if (e < 2) { r.at = {o.mid.x + (e ? -1 : 1) * Loop::r, kRoundHigh, o.mid.z + (e ? Loop::l : 0)}; r.way = {0, 0, e ? -1.0 : 1.0}; r.pitch = kPlate; }
      else if (e < 4) { r.at = {o.mid.x, kRoundHigh, o.mid.z + (e == 2 ? Loop::l : 0)}; r.round = true; r.pitch = kPi / kBend; }
      else { r.loop = k; r.joint = bend * (e < 5 ? 1 : e < 7 ? 1 : 3) + (e == 4 ? 0 : e == 5 ? Loop::l : e == 6 ? Loop::l + 2 * bend : 2 * Loop::l) ; }
      out.push_back(r);
    }
  }
  return out;
}

Piece BuildRunner(const Level& L, int which) {
  Piece p;
  const int walks = static_cast<int>(L.walks.size());
  if (which < walks) { const Moving& m = L.walks[static_cast<size_t>(which)]; Ribbed(p, Along({0, 0, 0}, plan::Unit(m.b - m.a)), plan::Length(m.b - m.a) - kPallet, true); Kept(p); return p; }
  which -= walks;
  const std::vector<Run> runs = RunsOf(L);
  if (which < static_cast<int>(runs.size())) {
    const Run& q = runs[static_cast<size_t>(which)];
    Base b;
    b.x = q.way;
    b.z = parts::Norm(parts::Cross(q.way, {0, 1, 0}));
    b.y = parts::Cross(b.z, b.x);
    Ribbed(p, b, q.l - kRib, false);
    return p;
  }
  which -= static_cast<int>(runs.size());
  const int e = which % 8;
  Writer k = Of(p, Surface::CarTrim, {.20f, .20f, .205f});
  if (e < 2) { const Base b = Standing(0, 0, e ? -kPi / 2 : kPi / 2); for (int q = 0; q < kStraight - 1; ++q) Plate(k, b.On((q + .5) * kPlate, 0, 0)); }
  else if (e < 4) for (int q = 0; q < kBend - 1; ++q) { const double a = (e == 2 ? 0 : kPi) + (q + .5) * kPi / kBend; Plate(k, Standing(Loop::r * std::cos(a), Loop::r * std::sin(a), a + kPi / 2)); }
  else Plate(k, Base());
  return p;
}

// ---------------------------------------------------------------------------------------------------- baggage

namespace {
struct Make { double half, high, thick; Tint t; int kind; }; // half as wide, how high, half as thick; 0 hard, 1 soft, 2 a bag, 3 a box, 4 something long
constexpr Make kMakes[kBagLooks] = {
  {.23, .66, .135, {.13f, .17f, .24f}, 1}, {.21, .58, .125, {.36f, .09f, .08f}, 0}, {.25, .72, .145, {.16f, .16f, .15f}, 1}, {.20, .54, .115, {.44f, .42f, .36f}, 0},
  {.23, .62, .130, {.10f, .30f, .28f}, 0}, {.22, .48, .110, {.33f, .20f, .11f}, 1}, {.31, .30, .160, {.20f, .24f, .16f}, 2}, {.27, .26, .150, {.38f, .28f, .14f}, 2},
  {.24, .32, .200, {.52f, .40f, .25f}, 3}, {.20, .44, .130, {.34f, .30f, .36f}, 1}, {.46, .24, .150, {.11f, .11f, .11f}, 4}, {.25, .68, .140, {.50f, .50f, .47f}, 0}};
}
namespace {
/** Over the round of an edge, a little off it: how high, how far out. */
void Falls(std::vector<P2>& to, double top, double thick, double r) { for (int k = 0; k <= 4; ++k) { const double a = kPi / 8 * k; to.push_back({top - r + (r + .0035) * std::cos(a), thick - r + (r + .0035) * std::sin(a)}); } }
/** A band sewn round a case, up its front, over its top and down its back. */
void Band(Writer& w, const Base& b, double x, double half, double foot, double top, double thick, double r) {
  std::vector<P2> up;
  Falls(up, top, thick, r);
  std::vector<V3> path{{x, foot, thick + .0035}}, out{{0, 0, 1}};
  for (size_t k = up.size(); k-- > 0;) { path.push_back({x, up[k].x, up[k].z}); const double a = kPi / 8 * static_cast<double>(k); out.push_back({0, std::cos(a), std::sin(a)}); }
  for (size_t n = path.size(); n-- > 0;) { path.push_back({x, path[n].y, -path[n].z}); out.push_back({0, out[n].y, -out[n].z}); }
  Strip(w, b, path, out, half, .003);
}
} // namespace
double BagLies(int look) { const Make& m = kMakes[look]; return m.kind < 2 ? m.thick : 0; }
Piece BuildBag(int look) {
  Piece p;
  const Make& m = kMakes[look];
  Base q; // x to its side, y up, z where it goes
  q.x = {0, 0, 1}; q.z = {1, 0, 0};
  const Tint t = m.t;
  Writer c = Of(p, m.kind == 0 ? Surface::Gloss : m.kind == 3 ? Surface::Timber : Surface::Cloth, t), d = Of(p, Surface::Cloth, t, .55), s = Of(p, Surface::Metal, kSteel), k = Of(p, Surface::CarTrim, kInk);
  s.a = 0; // its handle does not rust
  if (m.kind < 2) {
    const Base b = q.On(0, .045, 0);
    Soft(c, b, -m.half, 0, -m.thick, m.half, m.high, m.thick, m.kind ? .035 : .06);
    if (m.kind == 0) for (int e = 0; e < 5; ++e) { const double x = -m.half + .07 + e * (2 * m.half - .14) / 4; for (double z : {-1.0, 1.0}) Bar(c, b, x - .012, .07, z < 0 ? -m.thick - .007 : m.thick - .001, x + .012, m.high - .07, z < 0 ? -m.thick + .001 : m.thick + .007, true, 0); }
    else { for (double x : {-m.half * .6, m.half * .6}) Band(d, b, x, .016, .01, m.high, m.thick, .035); Soft(d, b, -m.half * .75, m.high * .12, m.thick - .01, m.half * .75, m.high * .5, m.thick + .03, .02); }
    Bar(k, b, -m.half - .003, .03, -.006, m.half + .003, m.high + .003, .006, true, 0);
    for (double x : {-m.half + .05, m.half - .05}) for (double z : {-m.thick + .04, m.thick - .04}) Ball(k, q.At(x, .028, z), .028, 8, 5);
    for (double x : {-.075, .075}) Tube(s, b.At(x, m.high - .02, -m.thick + .03), b.At(x, m.high + .06, -m.thick + .03), .007, .007, 6);
    Tube(k, b.At(-.085, m.high + .06, -m.thick + .03), b.At(.085, m.high + .06, -m.thick + .03), .013, .013, 8);
    for (double x : {-.085, .085}) Ball(k, b.At(x, m.high + .06, -m.thick + .03), .0135, 8, 5);
    for (double x : {-.09, .09}) Tube(d, b.At(x, m.high - .004, .03), b.At(x * .8, m.high + .03, .03), .009, .009, 6);
    Tube(d, b.At(-.072, m.high + .03, .03), b.At(.072, m.high + .03, .03), .012, .012, 7);
    for (double x : {-.072, .072}) Ball(d, b.At(x, m.high + .03, .03), .0125, 8, 5);
  } else if (m.kind == 2) {
    Holdall{m.half, m.high, m.thick, look * 1.7}.Put(p, q, t, {t.r * .5f, t.g * .5f, t.b * .5f}, false);
    return p;
  } else if (m.kind == 3) {
    Bar(c, q, -m.half, 0, -m.thick, m.half, m.high, m.thick, false, 0);
    Writer e = Of(p, Surface::Cloth, {.62f, .56f, .42f});
    for (double x : {-.09, .09}) Bar(e, q, x - .008, -.001, -m.thick - .003, x + .008, m.high + .003, m.thick + .003, true, 0);
    Bar(e, q, -m.half - .003, -.001, -.008, m.half + .003, m.high + .003, .008, true, 0);
  } else {
    Soft(c, q, -m.half, 0, -m.thick, m.half, m.high, m.thick, .05);
    for (double x : {-.28, .28}) Band(d, q, x, .02, .002, m.high, m.thick, .05);
    Tube(d, q.At(-.09, m.high + .035, 0), q.At(.09, m.high + .035, 0), .013, .013, 7);
    for (double x : {-.09, .09}) Ball(d, q.At(x, m.high + .035, 0), .0135, 8, 5);
    for (double x : {-.10, .10}) Tube(d, q.At(x, m.high - .004, 0), q.At(x * .9, m.high + .035, 0), .009, .009, 6);
  }
  return p;
}

Piece BuildShutter(double wide, double high) {
  Piece p;
  const Base b;
  Writer s = Of(p, Surface::Louvre, {.52f, .53f, .52f}), k = Of(p, Surface::Metal, {.36f, .37f, .37f}), y = Of(p, Surface::Gloss, kSignal);
  Bar(s, b, -wide / 2, .10, -.02, wide / 2, high, .02, false, 4 | 8);
  Bar(k, b, -wide / 2, .02, -.03, wide / 2, .12, .03, false, 0);
  Bar(y, b, -wide / 2, 0, -.032, wide / 2, .03, .032, false, 0);
  return p;
}
Piece BuildPaddle() {
  Piece p;
  const Base b;
  Writer y = Of(p, Surface::Gloss, kSignal), k = Of(p, Surface::Gloss, kInk), s = Of(p, Surface::Metal, kSteel);
  Tube(s, {0, 0, 0}, {0, 2.1, 0}, .045, .045, 12);
  const int n = 7;
  for (int q = 0; q < n; ++q) { // slanting stripes
    const double x0 = .05 + q * (kPaddleLong - .05) / n, x1 = .05 + (q + 1) * (kPaddleLong - .05) / n;
    for (int j = 0; j < 6; ++j) { const double y0 = .56 + j * .24, y1 = y0 + .24; Bar((q + j) % 2 ? k : y, b, x0, y0, -.035, x1, y1, .035, false, 1 | 2 | 4 | 8); }
  }
  for (double h : {.53, 2.0}) Bar(s, b, .04, h, -.045, kPaddleLong + .01, h + .035, .045, false, 0);
  Bar(s, b, kPaddleLong, .53, -.045, kPaddleLong + .02, 2.035, .045, true, 0);
  return p;
}
Piece BuildReaderLamps() {
  Piece p;
  const Base b;
  Writer k = Of(p, Surface::Gloss, kInk);
  for (double e : {-1.0, 1.0}) {
    Bar(k, b, e < 0 ? -.40 : .35, 2.62, -.42, e < 0 ? -.35 : .40, 2.88, .42, false, 0);
    for (int q = 0; q < 2; ++q) {
      Writer w = Of(p, Surface::WindowGlass, q ? Tint{.10f, .015f, .01f} : Tint{.01f, .06f, .02f});
      Disc(w, {e * .403, 2.75, q ? .20 : -.20}, {e, 0, 0}, .10, 20);
    }
  }
  return p;
}

// ---------------------------------------------------------------------------------------------------- behind a gate

namespace {
constexpr double kWay = 2 * kBridgeHalf;
constexpr double kFar = kBridgeOver;
/** The walls of a bridge, each seen from inside with the room on its left; the last leg `to` as far out as this. */
std::vector<std::pair<P2, P2>> BridgeWalls(double to) {
  const P2 a{0, -kBridgeHalf}, b{kBridgeOut, -kBridgeHalf}, c{kBridgeOut, kFar - kWay}, d{to, kFar - kWay}, e{to, kFar}, f{kBridgeOut - kWay, kFar}, g{kBridgeOut - kWay, kBridgeHalf}, h{0, kBridgeHalf};
  return {{a, b}, {b, c}, {c, d}, {d, e}, {e, f}, {f, g}, {g, h}};
}
constexpr double kBridgeHigh = 2.5;
const P2 kBridgeLamps[] = {{kMidU - 7.2, 0}, {kMidU - 3.4, 0}, {kMidU, kMidV}, {kMidU + 3.4, 2 * kMidV}, {kMidU + 7.2, 2 * kMidV}};
} // namespace

namespace {
/** The side of an aircraft across the end of a bridge, its door swung in and away: `b` stands on the floor in the middle, z
    towards whoever comes. Behind the door the place where one is greeted, and a bulkhead. */
void Aircraft(Piece& p, const Base& b, double half) {
  constexpr double wide = .46, high = 1.92, deep = 1.75, round = .16;
  Writer hull = Of(p, Surface::Gloss, {.86f, .87f, .87f}), rim = Of(p, Surface::Metal, {.60f, .61f, .62f}), dark = Of(p, Surface::CarTrim, {.05f, .05f, .055f}), in = Of(p, Surface::Plaster, {.80f, .77f, .70f}), wood = Of(p, Surface::Gloss, {.34f, .33f, .31f}), floor = Of(p, Surface::CarTrim, {.16f, .17f, .20f});
  // the skin about the opening, rows of rivets on it
  Bar(hull, b, -half, 0, -.10, -wide, kBridgeHigh, 0, false, 16 | 1 | 2);
  Bar(hull, b, wide, 0, -.10, half, kBridgeHigh, 0, false, 16 | 1 | 2);
  Bar(hull, b, -wide, high, -.10, wide, kBridgeHigh, 0, false, 16 | 4 | 8);
  for (double e : {-1.0, 1.0}) for (int i = 0; i < 4; ++i) { // the corners of the opening are round: four steps
    const double a0 = kPi / 2 * i / 4, a1 = kPi / 2 * (i + 1) / 4, x0 = round * (1 - std::cos(a0)), x1 = round * (1 - std::cos(a1)), y = round * std::sin((a0 + a1) / 2);
    Bar(hull, b, e > 0 ? wide - x1 : -wide + x0, high - round + y, -.10, e > 0 ? wide - x0 : -wide + x1, high, 0, false, 63);
  }
  for (double e : {-1.0, 1.0}) {
    Bar(rim, b, e < 0 ? -wide - .05 : wide + .005, .02, 0, e < 0 ? -wide - .005 : wide + .05, high + .05, .014, false, 0);
    for (int i = 0; i < 14; ++i) Bar(rim, b, e * (wide + .11) - .006, .14 + i * .15, 0, e * (wide + .11) + .006, .152 + i * .15, .003, false, 16);
  }
  Bar(rim, b, -wide - .05, high + .005, 0, wide + .05, high + .05, .014, false, 0);
  Bar(dark, b, -half, -.01, .001, half, .035, .10, false, 4 | 16);              // the lip of rubber against the hull
  Bar(rim, b, -wide, -.01, -.14, wide, .040, .06, false, 4 | 16);                // the sill
  // inside
  const double side = 1.02;
  Bar(floor, b, -side, -.02, -deep, side, .02, -.10, false, 4);
  Bar(in, b, -side - .02, 0, -deep, -side, 2.12, -.10, false, 2);
  Bar(in, b, side, 0, -deep, side + .02, 2.12, -.10, false, 1);
  Bar(in, b, -side, 2.10, -deep, side, 2.12, -.10, false, 8);
  Bar(in, b, -side, 0, -deep - .02, side, 2.12, -deep, false, 16);
  for (double x : {-.62, .62}) { // lockers to both sides, and a curtain between them, drawn
    Bar(wood, b, x - .36, .04, -deep, x + .36, .96, -deep + .16, false, 16 | 1 | 2 | 4);
    Bar(wood, b, x - .36, 1.22, -deep, x + .36, 1.98, -deep + .10, false, 16 | 1 | 2 | 8);
    for (int i = 0; i < 2; ++i) { Bar(rim, b, x - .10 + i * .0, .34 + i * .36, -deep + .16, x + .10, .37 + i * .36, -deep + .175, false, 0); }
  }
  Writer drape = Of(p, Surface::Cloth, {.17f, .22f, .30f});
  for (int i = 0; i < 9; ++i) { const double x = -.25 + i * .056; Bar(drape, b, x, .05, -deep + .01, x + .050, 2.02, -deep + .035 + .022 * (i % 2), true, 0); }
  Writer glow = W(p, Surface::TubeLens);
  Bar(glow, b, -.70, 2.085, -.96, .70, 2.10, -.84, false, 8);
}
} // namespace

Piece BuildCallLight(bool sign) {
  Piece p;
  const Base b;
  Writer y = Of(p, Surface::WindowGlass, {1.f, .80f, .30f});
  if (sign) for (double e : {-1.0, 1.0}) Bar(y, b, -1.05, e < 0 ? -.27 : .195, -.05, 1.05, e < 0 ? -.195 : .27, .05, false, 0); // a tube along its upper edge and its lower
  else Bar(y, b, -.58, -.19, .125, .58, .19, .137, false, 0);
  return p;
}

Piece BuildBridge(bool called) {
  Piece p;
  Writer w = Of(p, Surface::Gloss, {.70f, .72f, .71f}), r = Of(p, Surface::Metal, {.52f, .53f, .53f}), k = Of(p, Surface::CarTrim, kRubber), f = Of(p, Surface::CarTrim, {.24f, .25f, .26f}), c = Of(p, Surface::Panels, {.72f, .73f, .72f}), t = Of(p, Surface::Gloss, kTeal), s = Of(p, Surface::Metal, kSteel);
  for (const auto& q : BridgeWalls(kBridgeEnd)) {
    const P2 a = q.first, e = q.second, d = plan::Unit(e - a), n = plan::Left(d);
    const double l = plan::Length(e - a);
    const Base b = parts::Hanging((a + e) * .5, 0, n);
    if (std::fabs(a.x - kBridgeEnd) < .01 && std::fabs(e.x - kBridgeEnd) < .01) {
      if (called) { Aircraft(p, b, l / 2); continue; }
      Writer h = Of(p, Surface::HoleDark, {1, 1, 1}); Bar(h, b, -l / 2, 0, -.02, l / 2, kBridgeHigh, 0, false, 1 | 2 | 4 | 8 | 16); continue; }
    Bar(w, b, -l / 2, 0, -.02, l / 2, kBridgeHigh, .003, false, 1 | 2 | 4 | 8 | 16); // before the wall it comes out of
    Bar(r, b, -l / 2, 0, 0, l / 2, .16, .02, false, 16 | 4);
    Bar(t, b, -l / 2, .98, 0, l / 2, 1.06, .008, false, 16);
    // ribs, counted from the middle of the bridge, so that it is the same from either end
    const bool over = std::fabs(d.z) > .5;
    const double mid = over ? kMidV : kMidU, from = over ? std::min(a.z, e.z) : std::min(a.x, e.x), to = over ? std::max(a.z, e.z) : std::max(a.x, e.x);
    for (int i = -30; i <= 30; ++i) {
      const double at = mid + (i + .5) * .62;
      if (at < from + .08 || at > to - .08) continue;
      const P2 g = over ? P2{a.x, at} : P2{at, a.z};
      const Base h = parts::Hanging(g, 0, n);
      Bar(r, h, -.035, .16, 0, .035, kBridgeHigh, .035, true, 16 | 4 | 8);
    }
    Tube(s, b.At(-l / 2 + .1, .92, .09), b.At(l / 2 - .1, .92, .09), .020, .020, 8);
  }
  for (const Oblong& o : kBridge) {
    const double u0 = std::max(0.0, o.u0), v0 = o.v0 < kBridgeHalf - .001 && o.v0 > 0 ? kBridgeHalf : o.v0;
    const double x0 = u0 > kBridgeOut - .1 ? kBridgeOut : u0;
    f.Up(x0, v0, o.u1, o.v1, 0);
    c.Down(x0, v0, o.u1, o.v1, kBridgeHigh);
  }
  // strips across the floor, at the same places from either end; where the legs meet, folds of rubber
  for (int i = -14; i <= 14; ++i) { const double u = kMidU + (i + .5) * .62; for (int e = 0; e < 2; ++e) { const double v = e ? 2 * kMidV : 0, a = e ? kBridgeOut : 0, z = e ? kBridgeEnd : kBridgeOut - kWay; if (u > a + .05 && u < z - .05) Bar(k, Standing(u, v, 0), -.02, 0, -kBridgeHalf + .05, .02, .008, kBridgeHalf - .05, false, 4); } }
  for (int i = -4; i <= 4; ++i) { const double v = kMidV + i * .62; if (std::fabs(v - kMidV) < 1.9) Bar(k, Standing(kMidU, v, 0), -kBridgeHalf + .05, 0, -.02, kBridgeHalf - .05, .008, .02, false, 4); }
  for (double e : {-1.0, 1.0}) for (int i = 0; i < 4; ++i) { // the bellows at each corner
    const double v = kMidV + e * (1.98 + i * .11), h = .05 + .03 * (i % 2);
    for (double x : {-1.0, 1.0}) Bar(k, Standing(kMidU + x * kBridgeHalf, v, 0), x < 0 ? -.01 : -h, .0, -.05, x < 0 ? h : .01, kBridgeHigh, .05, true, 4 | 8);
    Bar(k, Standing(kMidU, v, 0), -kBridgeHalf, kBridgeHigh - h, -.05, kBridgeHalf, kBridgeHigh + .01, .05, false, 8);
  }
  for (const P2& q : kBridgeLamps) {
    if (q.x > kBridgeEnd - .3) continue;
    const Base b = Standing(q.x, q.z, std::fabs(q.x - kMidU) < .1 ? kPi / 2 : 0).On(0, kBridgeHigh, 0);
    Writer g = Of(p, Surface::Gloss, {.74f, .75f, .74f}), l = W(p, Surface::TubeLens);
    Bar(g, b, -.64, -.05, -.14, .64, 0, .14, false, 8);
    Bar(l, b, -.60, -.065, -.11, .60, -.05, .11, false, 8);
  }
  // the opening in the wall of the pier, and over it a light that names nothing
  const Base o = Standing(0, 0, kPi / 2);
  for (double e : {-1.0, 1.0}) Bar(s, o, e < 0 ? -kBridgeHalf - .14 : kBridgeHalf - .01, 0, -.02, e < 0 ? -kBridgeHalf + .01 : kBridgeHalf + .14, kBridgeHigh + .14, .09, true, 4);
  Bar(s, o, -kBridgeHalf - .14, kBridgeHigh - .01, -.02, kBridgeHalf + .14, kBridgeHigh + .14, .09, false, 0);
  Writer y = Of(p, Surface::WindowGlass, {.88f, .60f, .05f}), i = Of(p, Surface::Gloss, {.14f, .14f, .13f});
  Bar(i, o, -.62, kBridgeHigh + .22, .0, .62, kBridgeHigh + .68, .12, false, 0);
  Bar(y, o, -.58, kBridgeHigh + .26, .12, .58, kBridgeHigh + .64, .124, false, 16);
  Kept(p);
  return p;
}
void BridgeLight(glow::Field& out) {
  const glow::V3 white{1.0, .995, .95};
  const double end = 2 * kMidU;
  for (const auto& q : BridgeWalls(end)) { if (std::fabs(q.first.x - end) < .01 && std::fabs(q.second.x - end) < .01) continue; const P2 n = plan::Left(plan::Unit(q.second - q.first)); out.Add(plan::Poly{q.first, q.second, q.second - n * .1, q.first - n * .1}, 0, kBridgeHigh, {.58, .59, .58}); }
  for (Oblong o : kBridge) { if (o.u1 > kBridgeOut + .1) o.u1 = end; const plan::Poly q{{o.u0, o.v0}, {o.u1, o.v0}, {o.u1, o.v1}, {o.u0, o.v1}}; out.Add(q, -.1, 0, {.18, .19, .19}); out.Add(q, kBridgeHigh, kBridgeHigh + .1, {.58, .58, .57}); }
  for (const P2& q : kBridgeLamps) { glow::Source s; s.at = {q.x, kBridgeHigh - .10, q.z}; s.along = std::fabs(q.x - kMidU) < .1 ? glow::V3{0, 0, .55} : glow::V3{.55, 0, 0}; s.power = white * 430.0; s.round = .4; s.reach = 9; out.lamps.push_back(s); }
  out.Finish();
}

// ---------------------------------------------------------------------------------------------------- outside

namespace {

/** How far a place outside is from the building. */
double WallAway(const Level& L, P2 q) {
  const auto box = [&](P2 o, double x0, double z0, double x1, double z1) { return std::hypot(std::max(0.0, std::max(x0 - o.x, o.x - x1)), std::max(0.0, std::max(z0 - o.z, o.z - z1))); };
  double d = std::min(box(q, L.hall[0], L.hall[1], L.hall[2], L.hall[3]), box(q, L.spine[0], L.spine[1], L.spine[2], L.spine[3]));
  for (const PierOf& p : L.piers) d = std::min(d, box(p.Of(q), 0, -p.wide / 2, p.length, p.wide / 2));
  return d;
}
/** All that is outside: its colour is the light there on it, and less and less of it the farther it is from the building. */
struct Haze {
  const Level& L;
  glow::V3 sky;
  Writer w;
  Haze(const Level& l, Piece& p, int tone) : L(l), sky(SkyOf(tone)), w(W(p, Surface::WindowGlass)) {}
  static double Lost(double d) { const double t = std::max(0.0, std::min(1.0, (d - 3) / 38)); return t * t * (3 - 2 * t); }
  void Corner(V3 at, V3 n, Tint t, double lost, bool lit) {
    const double k = lit ? 1 : .60 + .40 * (n.y * .5 + .5) + .06 * n.x;
    const auto c = [&](double own, double air) { const double l = lit ? own : own * air * k / .92; return static_cast<float>(std::min(1.0, l * (1 - lost) + air * lost)); };
    w.r = c(t.r, sky.x); w.g = c(t.g, sky.y); w.bl = c(t.b, sky.z);
    w.Push(at, n, at.x, at.z);
  }
  /** `more`: at least this share of it is lost. */
  void Quad(const V3 (&v)[4], V3 n, Tint t, double more = 0, bool lit = false) {
    for (V3 q : v) Corner(q, n, t, std::max(more, Lost(WallAway(L, {q.x, q.z}))), lit);
    w.Close(v[0], v[1], v[2], n);
  }
  void Box(const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, Tint t, double more = 0) {
    const V3 c[8] = {b.At(x0, y0, z0), b.At(x1, y0, z0), b.At(x1, y0, z1), b.At(x0, y0, z1), b.At(x0, y1, z0), b.At(x1, y1, z0), b.At(x1, y1, z1), b.At(x0, y1, z1)};
    const int f[6][4] = {{0, 1, 5, 4}, {3, 2, 6, 7}, {0, 3, 7, 4}, {1, 2, 6, 5}, {4, 5, 6, 7}, {0, 1, 2, 3}};
    const V3 n[6] = {b.Dir(0, 0, -1), b.Dir(0, 0, 1), b.Dir(-1, 0, 0), b.Dir(1, 0, 0), b.Dir(0, 1, 0), b.Dir(0, -1, 0)};
    for (int k = 0; k < 6; ++k) { const V3 v[4] = {c[f[k][0]], c[f[k][1]], c[f[k][2]], c[f[k][3]]}; Quad(v, n[k], t, more); }
  }
};
/** One that nobody gets into: it has no doors, and no windows either. Its nose at b, x towards its tail, on the ground. */
void Craft(Haze& h, const Base& b) {
  const Tint white{.96f, .96f, .96f}, grey{.62f, .62f, .62f}, dark{.20f, .20f, .20f};
  constexpr double y = 3.6, R = 1.9;
  const double at[] = {0, .5, 1.5, 3.2, 5.2, 24, 28, 31, 33.4}, r[] = {.02, .62, 1.16, 1.66, R, R, 1.45, .8, .22}, up[] = {-.5, -.44, -.28, -.08, 0, 0, .40, .85, 1.25};
  constexpr int n = 18;
  for (int k = 0; k + 1 < 9; ++k) for (int i = 0; i < n; ++i) {
    const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n, m = (a + e) / 2;
    const auto q = [&](int j, double t) { return b.At(at[j], y + up[j] + r[j] * std::sin(t), r[j] * std::cos(t)); };
    const V3 v[4] = {q(k, a), q(k + 1, a), q(k + 1, e), q(k, e)};
    h.Quad(v, b.Dir(0, std::sin(m), std::cos(m)), white);
  }
  const auto plate = [&](V3 a, V3 c, V3 d, V3 e, double thick, Tint t) { // a, c the root from front to back; d, e the tip
    const V3 lift = b.Dir(0, thick / 2, 0);
    const V3 over[4] = {parts::Add(a, lift), parts::Add(c, lift), parts::Add(e, lift, .3), parts::Add(d, lift, .3)}, below[4] = {parts::Add(a, lift, -1), parts::Add(c, lift, -1), parts::Add(e, lift, -.3), parts::Add(d, lift, -.3)};
    h.Quad(over, {0, 1, 0}, t); h.Quad(below, {0, -1, 0}, t);
    const V3 fore[4] = {over[0], over[3], below[3], below[0]}, aft[4] = {over[1], over[2], below[2], below[1]};
    h.Quad(fore, b.Dir(-1, 0, 0), t); h.Quad(aft, b.Dir(1, 0, 0), t);
  };
  for (double e : {-1.0, 1.0}) {
    plate(b.At(12.0, y - .9, e * 1.5), b.At(18.4, y - .9, e * 1.5), b.At(18.8, y + .1, e * 15.4), b.At(20.4, y + .1, e * 15.4), .5, white);
    plate(b.At(28.6, y + 1.0, e * .7), b.At(31.6, y + 1.0, e * .5), b.At(31.4, y + 1.3, e * 5.4), b.At(32.8, y + 1.3, e * 5.4), .22, white);
    for (int i = 0; i < 12; ++i) { // what drives it
      const double a = 2 * kPi * i / 12, c = 2 * kPi * (i + 1) / 12;
      const auto q = [&](double x, double t, double k) { return b.At(x, y - 1.9 + k * std::sin(t), e * 5.2 + k * std::cos(t)); };
      const V3 v[4] = {q(11.4, a, .92), q(14.6, a, .62), q(14.6, c, .62), q(11.4, c, .92)};
      h.Quad(v, b.Dir(0, std::sin((a + c) / 2), std::cos((a + c) / 2)), grey);
      const V3 u[4] = {q(11.5, a, .90), q(11.5, c, .90), q(11.5, c, 0), q(11.5, a, 0)};
      h.Quad(u, b.Dir(-1, 0, 0), dark);
    }
    h.Box(b, 16.0, 0, e * 2.4 - .28, 17.0, 1.0, e * 2.4 + .28, dark); h.Box(b, 16.4, 1.0, e * 2.4 - .08, 16.6, y - 1.0, e * 2.4 + .08, grey);
  }
  h.Box(b, 3.6, 0, -.2, 4.2, .6, .2, dark); h.Box(b, 3.85, .6, -.06, 3.97, y - R + .1, .06, grey);
  for (double e : {-1.0, 1.0}) { const V3 v[4] = {b.At(26.8, y + 1.7, e * .12), b.At(32.6, y + 1.9, e * .12), b.At(33.8, y + 7.0, e * .06), b.At(31.4, y + 7.0, e * .06)}; h.Quad(v, b.Dir(0, 0, e), white); }
}
struct Parked { Base b; P2 mid; };
std::vector<Parked> CraftsOf(const Level& L) {
  std::vector<Parked> out;
  Rng r(Hash(L.seed, 1351));
  for (const Gate& g : L.gates) {
    if (!r.Chance(.5)) continue;
    const double v = 26 + r.Range(-2, 2), u = r.Range(9, 13);
    const P2 nose = g.At(u, v), mid = g.At(u + 16, v);
    bool ok = true;
    for (P2 q : {P2{u, v}, P2{u + 34, v}, P2{u + 19, v - 16}, P2{u + 19, v + 16}, P2{u + 32, v - 6}, P2{u + 32, v + 6}}) ok = ok && WallAway(L, g.At(q.x, q.z)) > 4;
    for (const Gate& o : L.gates) { const P2 q = o.At(kBridgeEnd, kBridgeOver); ok = ok && plan::Length(q - g.At(u + 19, v - 16)) > 7 && plan::Length(q - g.At(u + 19, v + 16)) > 7 && plan::SegmentDistance(q, nose, g.At(u + 34, v)) > 6; }
    for (const Parked& o : out) ok = ok && plan::Length(o.mid - mid) > 40;
    if (ok) out.push_back({Standing(nose.x, nose.z, g.turn), mid});
  }
  return out;
}
} // namespace

P2 OutCorner(int square) {
  const int i = square % kOutWide, j = square / kOutWide;
  return {-60 + i * kOutEach, j < 2 ? -96 + j * kOutEach : 200 + (j - 2) * kOutEach};
}
bool OutAny(const Level& L, int square) {
  const P2 a = OutCorner(square), e = a + P2{kOutEach, kOutEach};
  if (a.z < 24) return e.x > L.hall[0] - 70 && a.x < L.hall[2] + 70;
  return true;
}
Piece BuildOutside(const Level& L, int square, int tone) {
  Piece p;
  if (!OutAny(L, square)) return p;
  Haze h(L, p, tone);
  const P2 a = OutCorner(square), e = a + P2{kOutEach, kOutEach};
  const auto mine = [&](P2 q) { return q.x >= a.x && q.x < e.x && q.z >= a.z && q.z < e.z; };
  constexpr double step = 5, low = -.04; // a little below the floors of the rooms on the ground
  const V3 up{0, 1, 0};
  for (double x = a.x; x < e.x - .1; x += step) for (double z = a.z; z < e.z - .1; z += step) {
    if (a.z >= 200 && z + step > 500 + 60) continue;
    const V3 v[4] = {{x, low, z}, {x + step, low, z}, {x + step, low, z + step}, {x, low, z + step}};
    const double own = Hash01(x, z, 1352);
    const float t = static_cast<float>(.43 + .035 * own);
    h.Quad(v, up, {t, t, t});
  }
  // the building, as one sees it from the pier across
  const plan::Plan& m = L.storeys[1].map;
  for (const plan::Side& s : m.sides) {
    const P2 mid = (s.a + s.b) * .5;
    if (!mine(mid) || !Glazed(L, 1, s)) continue;
    const double l = plan::Length(s.b - s.a), high = m.shapes[static_cast<size_t>(s.shape)].height;
    const Base b = parts::Hanging(mid - s.n * .12, kUp, s.n * -1);
    const auto band = [&](double y0, double y1, double z, Tint t, bool lit) { const V3 v[4] = {b.At(-l / 2, y0, z), b.At(l / 2, y0, z), b.At(l / 2, y1, z), b.At(-l / 2, y1, z)}; h.Quad(v, b.z, t, .42, lit); };
    band(-kUp, -.5, 0, {.52f, .53f, .53f}, false); band(-.5, .34, .02, {.80f, .81f, .81f}, false); band(.34, high - .55, 0, {.90f, .91f, .88f}, true); band(high - .55, high + .8, .02, {.80f, .81f, .81f}, false);
    const int n = std::max(1, static_cast<int>(std::lround(l / 2.4)));
    for (int k = 0; k <= n; ++k) { const double x = -l / 2 + l * k / n; const V3 v[4] = {b.At(x - .05, .34, .03), b.At(x + .05, .34, .03), b.At(x + .05, high - .55, .03), b.At(x - .05, high - .55, .03)}; h.Quad(v, b.z, {.50f, .51f, .51f}, .42); }
  }
  // the bridges from outside: they end in the air
  for (size_t k = 0; k < L.gates.size(); ++k) {
    const Gate& g = L.gates[k];
    if (!mine(g.at)) continue;
    const Base b = Standing(g.at.x, g.at.z, g.turn).On(0, kUp, 0);
    for (const auto& q : BridgeWalls(kBridgeEnd)) {
      const P2 d = plan::Unit(q.second - q.first), n = plan::Left(d) * -1, f = q.first + n * .16, t = q.second + n * .16;
      const V3 v[4] = {b.At(f.x, -.35, f.z), b.At(t.x, -.35, t.z), b.At(t.x, 2.85, t.z), b.At(f.x, 2.85, f.z)};
      h.Quad(v, b.Dir(n.x, 0, n.z), {.72f, .73f, .73f}, .10);
      const int ribs = static_cast<int>(plan::Length(t - f) / .9);
      for (int i = 1; i < ribs; ++i) { const P2 c = f + (t - f) * (static_cast<double>(i) / ribs); const V3 w[4] = {b.At(c.x - d.x * .04 + n.x * .02, -.3, c.z - d.z * .04 + n.z * .02), b.At(c.x + d.x * .04 + n.x * .02, -.3, c.z + d.z * .04 + n.z * .02), b.At(c.x + d.x * .04 + n.x * .02, 2.8, c.z + d.z * .04 + n.z * .02), b.At(c.x - d.x * .04 + n.x * .02, 2.8, c.z - d.z * .04 + n.z * .02)}; h.Quad(w, b.Dir(n.x, 0, n.z), {.52f, .53f, .53f}, .10); }
    }
    for (const Oblong& o : kBridge) for (double y : {-.35, 2.85}) { const V3 v[4] = {b.At(o.u0, y, o.v0 - .16), b.At(o.u1 + .1, y, o.v0 - .16), b.At(o.u1 + .1, y, o.v1 + .16), b.At(o.u0, y, o.v1 + .16)}; h.Quad(v, {0, y > 0 ? 1.0 : -1.0, 0}, {.70f, .71f, .71f}, .10); }
    h.Box(b, 7.9, -kUp, 5.9, 8.4, -.35, 6.4, {.56f, .57f, .57f}); h.Box(b, 7.2, -kUp, 4.9, 9.1, -kUp + .9, 7.4, {.40f, .41f, .41f});
    // a line on the ground that leads up to it, and what else has been left there
    Rng r(Hash(L.seed, static_cast<uint32_t>(k), 1353));
    const Base f = b.On(0, -kUp + .02, 0);
    V3 was = f.At(12, 0, 22);
    for (int i = 1; i <= 12; ++i) { const double t = i / 12.0; const V3 is = f.At(12 + 30 * t, 0, 22 + 14 * t * t); const V3 d = parts::Norm(parts::Sub(is, was)), n = parts::Cross(d, {0, 1, 0}); const V3 v[4] = {parts::Add(was, n, .12), parts::Add(is, n, .12), parts::Add(is, n, -.12), parts::Add(was, n, -.12)}; h.Quad(v, up, {.80f, .62f, .12f}); was = is; }
    if (r.Chance(.6)) { // a tractor and what it draws
      const double x = r.Range(4, 15), z = -r.Range(6, 16);
      const Base c = f.On(x, 0, z).Turned(r.Range(-3, 3));
      h.Box(c, 0, .3, -.8, 2.4, 1.2, .8, {.70f, .56f, .20f}); h.Box(c, .3, 1.2, -.7, 1.4, 1.95, .7, {.60f, .61f, .62f});
      const int n = 1 + r.Int(3);
      for (int i = 0; i < n; ++i) { h.Box(c, 3.0 + i * 3.1, .5, -.75, 5.6 + i * 3.1, .7, .75, {.45f, .46f, .46f}); if (r.Chance(.5)) h.Box(c, 3.1 + i * 3.1, .7, -.7, 5.5 + i * 3.1, 1.9, .7, {.74f, .75f, .75f}); }
    }
    if (r.Chance(.4)) { const double x = r.Range(5, 18), z = r.Range(11, 17); const Base c = f.On(x, 0, z).Turned(r.Range(-3, 3)); for (int i = 0; i < 9; ++i) h.Box(c, i * .45, i * .34, -.7, (i + 1) * .45, (i + 1) * .34, .7, {.66f, .67f, .67f}); h.Box(c, -.4, .2, -.9, 5.2, .7, .9, {.40f, .41f, .41f}); }
  }
  for (const Parked& o : CraftsOf(L)) if (mine(o.mid)) Craft(h, o.b);
  if (a.z < 0) { // before the hall: the kerb, and where cars would stop
    const V3 k[4] = {{a.x, .16, 14}, {e.x, .16, 14}, {e.x, .16, 14.4}, {a.x, .16, 14.4}};
    if (a.z < 14 && e.z > 14) { h.Quad(k, up, {.62f, .62f, .60f}); for (double x = a.x; x < e.x; x += 5) { const V3 v[4] = {{x, .02, 6.9}, {x + 2.4, .02, 6.9}, {x + 2.4, .02, 7.05}, {x, .02, 7.05}}; h.Quad(v, up, {.80f, .80f, .78f}); } }
    for (double x = a.x + 7; x < e.x; x += 15) if (mine({x, 12})) { const Base q = Standing(x, 12, 0); h.Box(q, -.07, 0, -.07, .07, 8.4, .07, {.40f, .41f, .41f}); h.Box(q, -.12, 8.3, -2.2, .12, 8.45, .1, {.50f, .51f, .51f}); }
  }
  Settle(p);
  return p;
}

} // namespace mesh
} // namespace yr
