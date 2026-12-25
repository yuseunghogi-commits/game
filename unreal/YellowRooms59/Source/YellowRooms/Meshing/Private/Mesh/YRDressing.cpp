#include "YRDressing.h"

#include "YRHousehold.h"
#include "YRCloth.h"

namespace yr {
namespace mesh {
namespace parts {

using plan::P2;

Base Lying(double x, double y, double z, double turn) {
  Base b;
  b.o = {x, y, z};
  b.x = {std::cos(turn), 0, std::sin(turn)};
  b.y = {std::sin(turn), 0, -std::cos(turn)};
  b.z = {0, 1, 0};
  return b;
}

void Leaflet(Piece& p, const Base& b, int cell, double size, Tint t, double k) {
  const double h = (size > 0 ? size : SheetMetres(cell)) / 2;
  Writer w = W(p, Surface::Paper);
  Paint(w, t, k);
  Cell(w, b.o, b.Dir(h, 0, 0), b.Dir(0, -h, 0), b.z, cell, kSheetCols, kSheetRows, .992, .992);
}

// ------------------------------------------------------------------ room on a wall
WallSpace::WallSpace(const plan::Plan& plan, int side) : m(plan), s(plan.sides[static_cast<size_t>(side)]), l(plan::Length(s.b - s.a)), high(plan.shapes[static_cast<size_t>(s.shape)].height), e(plan::Unit(s.b - s.a)), n{s.n.x, 0, s.n.z}, x{s.n.z, 0, -s.n.x} {}

void WallSpace::Take(P2 at, double half, double y0, double y1, double before) {
  const double t = plan::Dot(at - s.a, e), off = plan::Dot(at - s.a, s.n);
  if (off < -.12 || off > before || t + half < 0 || t - half > l) return;
  busy_.push_back({t - half, t + half, y0, y1});
}
void WallSpace::TakeThings(const std::vector<int>& props, double (*more)(const plan::Prop&)) {
  for (int k : props) {
    const plan::Prop& o = m.props[static_cast<size_t>(k)];
    if (std::abs(o.x - s.a.x) > l + 4 || std::abs(o.z - s.a.z) > l + 4) continue;
    double t0 = 1e9, t1 = -1e9, near = 1e9;
    for (P2 q : o.Foot()) { const double t = plan::Dot(q - s.a, e); t0 = std::min(t0, t); t1 = std::max(t1, t); near = std::min(near, plan::Dot(q - s.a, s.n)); }
    if (near < -.3 || near > .75 || t1 < 0 || t0 > l) continue;
    busy_.push_back({t0, t1, 0, o.h + .06 + (more ? more(o) : 0)});
  }
}
double WallSpace::Before(double y0, double y1) const {
  double out = 0;
  for (const Moulding& o : rails_) if (y0 < o.y1 && y1 > o.y0) out = std::max(out, o.deep + .002);
  return out;
}
bool WallSpace::Find(Rng& r, double w, double y0, double y1, double* t, double end) {
  if (y1 > high - .02 || y1 > s.y1 || s.y0 > 0 || l < w + 2 * end) return false;
  for (int k = 0; k < 7; ++k) {
    const double c = r.Range(end + w / 2, l - end - w / 2);
    bool free = true;
    for (const Busy& b : busy_) free = free && (c + w / 2 + .06 < b.t0 || c - w / 2 - .06 > b.t1 || y1 + .04 < b.y0 || y0 - .04 > b.y1);
    if (!free) continue;
    busy_.push_back({c - w / 2, c + w / 2, y0, y1});
    out_ = Before(y0, y1);
    *t = c;
    return true;
  }
  return false;
}
bool WallSpace::Over(const plan::Prop& o, double w, double y0, double y1, double* t) {
  if (y1 > high - .02 || y1 > s.y1 || s.y0 > 0) return false;
  double t0 = 1e9, t1 = -1e9, near = 1e9;
  for (P2 q : o.Foot()) { const double k = plan::Dot(q - s.a, e); t0 = std::min(t0, k); t1 = std::max(t1, k); near = std::min(near, plan::Dot(q - s.a, s.n)); }
  const double c = (t0 + t1) / 2;
  if (std::abs(near) > .15 || std::abs(t1 - t0 - o.w) > .02 || c - w / 2 < .05 || c + w / 2 > l - .05) return false;
  for (const Busy& b : busy_) if (c + w / 2 > b.t0 && c - w / 2 < b.t1 && y1 + .04 > b.y0 && y0 - .04 < b.y1) return false;
  busy_.push_back({c - w / 2, c + w / 2, y0, y1});
  out_ = Before(y0, y1);
  *t = c;
  return true;
}
Base WallSpace::At(double t, double y, double off, double grain) const { return Hanging(Spot(t, off), y, s.n, grain); }
Base WallSpace::Foot(double t, double off) const { return Hanging(Spot(t, off), 0, s.n, t); }

// ------------------------------------------------------------------ age
void AgeWall(Piece& p, const WallSpace& w, Rng& r, const Wear& o) {
  if (w.s.y0 > 0 || w.l < .8) return;
  const auto On = [&](int cell, double t, double y, double wide, double h, double k) { const Base b = w.At(t, y, .002); Mark(p, cell, b.o, b.Dir(wide / 2, 0, 0), b.Dir(0, -h / 2, 0), b.z, k); };
  const int n = std::max(1, static_cast<int>(w.l / 4));
  const double room = std::min(w.l, w.high);
  for (int k = 0; k < n; ++k) {
    const double from = w.l * k / n, to = w.l * (k + 1) / n;
    const auto Place = [&](double wide) { return to - from > wide ? r.Range(from + wide / 2, to - wide / 2) : (from + to) / 2; };
    if (r.Chance(o.damp)) { // from above, where the wall meets the ceiling
      const double wide = std::min(to - from, r.Range(.6, 1.6)), h = std::min(w.high * .5, r.Range(.5, 1.5)), t = Place(wide), strong = o.strong * r.Range(.6, 1.4);
      On(r.Chance(.45) ? kStainPatch : r.Chance(.8) ? kStainRun : kStainRustRun, t, w.high - .02 - h / 2, wide, h, std::min(.95, strong));
    }
    if (r.Chance(o.cracks)) {
      const double wide = std::min(room * .6, r.Range(.5, 1.3)), t = Place(wide), y = r.Range(std::min(1.5, w.high - wide / 2 - .1), w.high - wide / 2 - .05), strong = o.strong * r.Range(.6, 1.3);
      On(r.Chance(.5) ? kStainCrack : kStainCrack + 1, t, y, wide, wide, std::min(.9, strong));
    }
    if (r.Chance(o.scuffs)) {
      const double wide = std::min(to - from, r.Range(.6, 1.4)), t = Place(wide), y = r.Range(.34, .75), strong = o.strong * r.Range(.6, 1.3);
      On(kStainScuff, t, y, wide, .5, std::min(.9, strong));
    }
  }
}
void Gaps(Piece& p, WallSpace& w, Rng& r, const Wear& o) {
  if (w.s.y0 > 0 || w.l < .8) return;
  for (int k = std::max(1, static_cast<int>(w.l / 4)); k > 0; --k) {
    if (!r.Chance(o.gaps)) continue;
    const int cell = o.gap[r.Int(2)];
    const double size = SheetMetres(cell) * r.Range(.75, 1.2), y = r.Range(o.from, o.to), dim = r.Range(.8, 1);
    double t = 0;
    if (w.Above(y - size * .5, y + size * .5) > y - size * .5) continue;
    if (w.Find(r, size * .8, y - size * .5, y + size * .5, &t, .2)) Leaflet(p, w.At(t, y, .003), cell, size, o.bare, dim);
  }
}
namespace {
/** Places on a shape's floor, one every `each` m2, each at least `clear` from a wall. */
template <class Fn> void Strewn(const plan::Plan& m, int shape, double each, double clear, uint32_t salt, Fn put) {
  if (each <= 0) return;
  const plan::Shape& o = m.shapes[static_cast<size_t>(shape)];
  P2 lo{1e9, 1e9}, hi{-1e9, -1e9};
  for (P2 q : o.p) { lo.x = std::min(lo.x, q.x); lo.z = std::min(lo.z, q.z); hi.x = std::max(hi.x, q.x); hi.z = std::max(hi.z, q.z); }
  Rng r(Hash(static_cast<uint32_t>(shape), 6, salt));
  const double want = plan::Area(o.p) / each, luck = r();
  for (int k = static_cast<int>(std::min(40.0, want) + luck); k > 0; --k) {
    const double x = r.Range(lo.x, hi.x), z = r.Range(lo.z, hi.z), a = r.Range(0, 2 * kPi), h = r(), q = r();
    if (m.TopAt({x, z}) == shape && m.Clear({x, z}, clear + .1) > clear) put(P2{x, z}, a, h, q);
  }
}
} // namespace
void AgeCeiling(Piece& p, const plan::Plan& m, int shape, double each, double strong) {
  const double y = m.shapes[static_cast<size_t>(shape)].height;
  Strewn(m, shape, each, .35, 611, [&](P2 q, double a, double h, double c) {
    const double k = std::min(.35 + .9 * h, m.Clear(q, 1.3) * .95);
    static const int cell[] = {kStainRing, kStainPatch, kStainRing, kStainCrack, kStainRust};
    Mark(p, cell[static_cast<int>(c * 5)], {q.x, y - .001, q.z}, {k * std::cos(a), 0, k * std::sin(a)}, {-k * std::sin(a), 0, k * std::cos(a)}, {0, -1, 0}, std::min(.95, strong * (.6 + .7 * h)));
  });
}
void AgeFloor(Piece& p, const plan::Plan& m, int shape, double each, double strong) {
  Strewn(m, shape, each, .3, 612, [&](P2 q, double a, double h, double c) {
    const double k = std::min(.25 + .8 * h, m.Clear(q, 1.1) * .95);
    static const int cell[] = {kStainPatch, kStainRing, kStainScuff, kStainPatch, 1, 2};
    Mark(p, cell[static_cast<int>(c * 6)], {q.x, .001, q.z}, {k * std::cos(a), 0, k * std::sin(a)}, {-k * std::sin(a), 0, k * std::cos(a)}, {0, 1, 0}, std::min(.95, strong * (.6 + .7 * h)));
  });
}
void Litter(Piece& p, const plan::Plan& m, int shape, double each, const std::vector<int>& cells, uint32_t salt, Tint t) {
  Strewn(m, shape, each, .32, salt, [&](P2 q, double a, double h, double c) {
    const int cell = cells[static_cast<size_t>(c * static_cast<double>(cells.size()))];
    Leaflet(p, Lying(q.x, .0065 + .002 * h, q.z, a), cell, 0, t, .82 + .18 * h);
  });
}

// ------------------------------------------------------------------ on a wall
namespace {
Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }
/** The darker wall behind and below something that stands out from it. */
void Shade(Piece& p, const Base& b, double w, double h, double strong = .5) { const Base q = b.On(0, 0, -.001); Mark(p, kStainShade, q.o, q.Dir(w / 2, 0, 0), q.Dir(0, -h / 2, 0), q.z, strong); }
} // namespace

void Framed(Piece& p, const Base& b, double w, double h, double bar, Tint wood) {
  const double u = w / 2, v = h / 2;
  Shade(p, b.On(.01, -.03, 0), w + bar * 2 + .16, h + bar * 2 + .16);
  Writer f = Of(p, Surface::Wood, wood);
  for (int e = 0; e < 2; ++e) {
    Bar(f, b, -u - bar, e ? v : -v - bar, 0, u + bar, e ? v + bar : -v, .026, false, 16);
    Bar(f, b, e ? u : -u - bar, -v, 0, e ? u + bar : -u, v, .026, true, 16 | 4 | 8);
  }
}
void FramedSheet(Piece& p, const Base& b, int cell, double w, double h, Tint wood) {
  Framed(p, b, w, h, .022, wood);
  Writer c = Of(p, Surface::Plaster, {.80f, .75f, .62f});
  Bar(c, b, -w / 2, -h / 2, .002, w / 2, h / 2, .008, false, 63 & ~32);
  Leaflet(p, b.On(0, 0, .0105), cell, std::min(w, h) * (cell == kSheetGroup || cell == kSheetDiploma || cell == kSheetPlan || cell == kSheetMap ? 1.25 : 1.0));
}
void NoticeBoard(Piece& p, const Base& b, double w, double h, Tint wood, Tint cork, Rng& r, const std::vector<int>& cells) {
  Framed(p, b, w, h, .030, wood);
  Writer c = Of(p, Surface::Cloth, cork), g = Of(p, Surface::Gloss, {.62f, .16f, .12f});
  Bar(c, b, -w / 2, -h / 2, .001, w / 2, h / 2, .014, false, 63 & ~32);
  const int n = static_cast<int>(w * h * 5.5) + 1;
  double z = .0165;
  for (int k = 0; k < n; ++k) {
    const int cell = cells[static_cast<size_t>(r.Int(static_cast<int>(cells.size())))];
    const double size = std::min(SheetMetres(cell), std::min(w, h) * .9), x0 = std::max(0.0, w / 2 - size / 2), y0 = std::max(0.0, h / 2 - size / 2), x = r.Range(-x0, x0), y = r.Range(-y0, y0), roll = r.Range(-.07, .07);
    if (r.Chance(.22)) continue;
    const Base q = b.On(x, y, z).Roll(roll);
    Leaflet(p, q, cell, size, kWhite, r.Range(.85, 1));
    Disc(g, q.At(0, size * .40, .003), b.z, .006, 6);
    z += .0011;
  }
}
void Switch(Piece& p, const Base& b, Tint t) {
  Writer w = Of(p, Surface::Gloss, t);
  Bar(w, b, -.042, -.042, 0, .042, .042, .008, true, 16);
  Bar(w, b, -.012, -.020, .008, .012, .020, .016, true, 16);
}
void Outlet(Piece& p, const Base& b, Tint t) {
  Writer w = Of(p, Surface::Gloss, t), d = Of(p, Surface::Gloss, kBlack);
  Bar(w, b, -.045, -.045, 0, .045, .045, .008, true, 16);
  Disc(w, b.At(0, 0, .0095), b.z, .028, 12);
  for (double x : {-.010, .010}) Disc(d, b.At(x, 0, .0105), b.z, .0035, 6);
}
void Vent(Piece& p, const Base& b, double w, double h, Tint t) {
  Writer g = Of(p, Surface::Gloss, t), d = Of(p, Surface::Gloss, kBlack);
  const double u = w / 2, v = h / 2;
  Bar(d, b, -u, -v, 0, u, v, .003, false, 63 & ~32);
  for (int e = 0; e < 2; ++e) { Bar(g, b, -u - .02, e ? v : -v - .02, 0, u + .02, e ? v + .02 : -v, .012, false, 16); Bar(g, b, e ? u : -u - .02, -v, 0, e ? u + .02 : -u, v, .012, true, 16 | 4 | 8); }
  const int n = std::max(3, static_cast<int>(h / .035));
  for (int k = 0; k < n; ++k) { const double y = -v + h * (k + .5) / n; Bar(g, b.On(0, y, .004).Tip(-.5), -u, -.011, 0, u, .011, .003, false, 1 | 2 | 16); }
}
void Hooks(Piece& p, const Base& b, double w, Tint wood, double worn, Rng& r) {
  Writer f = Of(p, Surface::Wood, wood), g = Of(p, Surface::Gloss, kBrass, .9);
  Shade(p, b, w + .1, .2);
  Bar(f, b, -w / 2, -.045, 0, w / 2, .045, .022, false, 16);
  const int n = std::max(2, static_cast<int>(w / .24));
  static const Tint stuff[] = {{.16f, .18f, .20f}, {.36f, .24f, .15f}, {.34f, .10f, .11f}, {.28f, .30f, .22f}, {.50f, .44f, .34f}};
  for (int k = 0; k < n; ++k) {
    const double x = w * ((k + .5) / n - .5);
    Tube(g, b.At(x, .015, .022), b.At(x, .035, .085), .006, .006, 6);
    Tube(g, b.At(x, -.020, .022), b.At(x, -.030, .060), .006, .005, 6);
    Tube(g, b.At(x, -.030, .058), b.At(x, -.005, .075), .005, .007, 6);
    Ball(g, b.At(x, .035, .085), .0085, 6, 4);
    Ball(g, b.At(x, -.030, .059), .0056, 6, 4);
    Ball(g, b.At(x, -.005, .075), .0085, 6, 4);
    const double luck = r();
    const Tint t = stuff[r.Int(5)];
    const double sway = r.Range(-.03, .03), long_ = r.Range(.75, 1.05);
    if (luck > worn) continue;
    Writer c = Of(p, Surface::Cloth, t);
    if (luck < worn * .62) { // a coat, by its loop
      Rng own(static_cast<uint32_t>(sway * 1e6 + long_ * 1e7));
      const Worn what = own.Chance(.6) ? Worn::Coat : Worn::Jacket;
      const double l = own.Chance(.6) ? long_ : .74, size = own.Range(.92, 1.04);
      Hangs(p, b.On(x, -.03, .055).Roll(sway * .6), what, l, size, -.053, t, own);
    } else if (luck < worn * .8) { // a hat
      Lathe(c, b.On(x, .025, .095).Tip(1.15), {{.15, 0}, {.155, .008}, {.095, .012}, {.088, .085}, {.060, .105}, {0, .108}}, 12);
    } else { // a bag
      Tube(c, b.At(x - .01, .01, .066), b.At(x - .09, -.34, .055), .008, .008, 5);
      Tube(c, b.At(x + .01, .01, .066), b.At(x + .09, -.34, .055), .008, .008, 5);
      Soft(c, b, x - .14, -.58, .012, x + .14, -.32, .105, .02);
      Bar(c, b, x - .13, -.582, .014, x + .13, -.578, .10, false, 63 & ~4);
    }
  }
}
void Towels(Piece& p, const Base& b, double w, Rng& r) {
  Writer g = Of(p, Surface::Gloss, kBrass, .95), c = Of(p, Surface::Cloth, {1, 1, 1});
  constexpr double rail = .0085, thick = .0055, out = .070, turn = rail + thick, bend = turn * kPi / 2;
  Tube(g, b.At(-w / 2, 0, out), b.At(w / 2, 0, out), rail, rail, 10);
  for (double e : {-1.0, 1.0}) {
    Lathe(g, b.On(e * w / 2, 0, 0).Tip(kPi / 2), {{.026, 0}, {.026, .005}, {.012, .010}, {.0075, .016}, {.0075, out}}, 14);
    Ball(g, b.At(e * w / 2, 0, out), .0125, 10, 6);
  }
  static const Tint stuff[] = {{.80f, .78f, .70f}, {.62f, .70f, .62f}, {.74f, .58f, .54f}, {.55f, .62f, .68f}, {.78f, .70f, .50f}};
  const int n = w > .62 && r.Chance(.6) ? 2 : 1;
  for (int k = 0; k < n; ++k) {
    const Tint t = stuff[r.Int(5)];
    const double wide = std::min(w / n - .05, r.Range(.30, .42)), slack = (w / n - wide) / 2 - .02, x0 = w * ((k + .5) / n - .5) + r.Range(-slack, slack);
    const double front = r.Range(.36, .54), back = front - r.Range(.03, .16), wave = r.Range(.004, .008), phase = r.Range(0, 6), skew = r.Range(-.012, .012);
    // `s`: how far along it from the top of the rail, to the front; `u`: across it, -1 to 1; `in`: 0 outside, 1 inside
    const auto On = [&](double s, double u, double in) {
      const double q = turn - in * thick, over = std::abs(s) < bend ? s / turn : s < 0 ? -kPi / 2 : kPi / 2, down = std::max(0.0, std::abs(s) - bend), far = down / front;
      const double sag = wave * far * std::sin(u * 3.4 + phase) + (s > 0 ? .010 * far : 0);
      return b.At(x0 + u * wide / 2 * (1 - .035 * far) + (s > 0 ? skew : -skew) * far, q * std::cos(over) - down, out + q * std::sin(over) + (s > 0 ? sag : .35 * sag));
    };
    const auto Facing = [&](double s, double u, double in) {
      const V3 a = Sub(On(s + .002, u, in), On(s - .002, u, in)), e = Sub(On(s, std::min(1.0, u + .05), in), On(s, std::max(-1.0, u - .05), in));
      const V3 o = Norm(Cross(e, a)); // outwards: across it and then forward over the rail
      return in > .5 ? o : V3{-o.x, -o.y, -o.z};
    };
    constexpr int across = 9;
    const auto Length_ = [&](double s0, double s1, int rows, double in, Tint tone) {
      Paint(c, tone, in > .5 ? .55 : 1);
      for (int j = 0; j < rows; ++j) for (int i = 0; i < across; ++i) {
        const double s = s0 + (s1 - s0) * j / (rows - 1), u = 2.0 * i / (across - 1) - 1;
        c.Push(On(s, u, in), Facing(s, u, in), x0 + u * wide / 2, -s);
      }
      c.Net(across, static_cast<size_t>(rows));
    };
    const Tint band{t.r * .55f, t.g * .52f, t.b * .50f};
    const double s0 = -(back + bend), s1 = front + bend;
    Length_(s0, -bend, 4, 0, t); Length_(-bend, bend, 9, 0, t); Length_(bend, s1 - .110, 5, 0, t);
    Length_(s1 - .110, s1 - .095, 2, 0, band); Length_(s1 - .095, s1 - .080, 2, 0, t); Length_(s1 - .080, s1 - .050, 2, 0, band); Length_(s1 - .050, s1, 2, 0, t);
    Length_(s0, -bend, 3, 1, t); Length_(bend, s1, 4, 1, t); // the insides, seen from beside it
    Paint(c, t, .86);
    for (double u : {-1.0, 1.0}) { // its two selvedges
      const int rows = 22;
      for (int j = 0; j < rows; ++j) for (double in : {0.0, 1.0}) c.Push(On(s0 + (s1 - s0) * j / (rows - 1), u, in), b.Dir(u, 0, 0), in * thick, -(s0 + (s1 - s0) * j / (rows - 1)));
      c.Net(2, static_cast<size_t>(rows));
    }
    for (double s : {s0, s1}) { // and hems
      for (double in : {0.0, 1.0}) for (int i = 0; i < across; ++i) { const double u = 2.0 * i / (across - 1) - 1; c.Push(On(s, u, in), b.Dir(0, -1, 0), x0 + u * wide / 2, in * thick); }
      c.Net(across, 2);
    }
    Shade(p, b.On(x0, -front * .55, 0), wide + .10, front * 1.1, .30);
  }
}
void Clutter(Piece& p, const Base& b, double x0, double x1, double deep, double fill, Rng& r) {
  static const Tint glaze[] = {{.66f, .72f, .68f}, {.42f, .20f, .13f}, {.78f, .70f, .52f}, {.22f, .30f, .34f}, {.86f, .84f, .78f}, {.34f, .40f, .24f}};
  static const Tint spine[] = {{.34f, .11f, .10f}, {.15f, .23f, .19f}, {.17f, .19f, .29f}, {.46f, .34f, .18f}, {.52f, .48f, .40f}, {.24f, .15f, .11f}};
  for (double x = x0 + .04; x < x1 - .08;) {
    const double luck = r();
    const int what = r.Int(6);
    const Tint t = glaze[r.Int(6)];
    const double z = r.Range(-.12, .12) * deep;
    if (luck > fill) { x += .16; continue; }
    if (what < 2) { // books, some of them leaning
      const int n = 2 + r.Int(7);
      double at = x;
      for (int k = 0; k < n; ++k) {
        const double w = r.Range(.018, .042), h = r.Range(.17, .25), d = std::min(deep * .8, r.Range(.12, .17)), dark = r.Range(.8, 1.15);
        const Tint c = spine[r.Int(6)];
        if (at + w > x1) break;
        Writer q = Of(p, Surface::Cloth, c, dark);
        const bool leans = k == n - 1 && r.Chance(.5);
        const Base o = b.On(at + (leans ? .03 : 0), 0, 0).Roll(leans ? .17 : 0);
        Bar(q, o, 0, 0, -d / 2, w, h, d / 2, true, leans ? 0 : 4);
        at += w + .001;
      }
      x = at + .08;
    } else if (what == 2) { // a vase, or a jug
      const double k = r.Range(.8, 1.25);
      Writer g = Of(p, Surface::Gloss, t);
      Lathe(g, b.On(x + .06, 0, z), {{.030 * k, 0}, {.055 * k, .05 * k}, {.058 * k, .10 * k}, {.030 * k, .17 * k}, {.026 * k, .20 * k}, {.036 * k, .22 * k}, {.026 * k, .222 * k}, {.018 * k, .17 * k}, {0, .16 * k}}, 12);
      x += .19;
    } else if (what == 3) { // a box
      const double w = r.Range(.12, .22), h = r.Range(.06, .13);
      if (x + w < x1) { Writer q = Of(p, Surface::Wood, {t.r * .6f, t.g * .5f, t.b * .45f}); Bar(q, b, x, 0, -deep * .3, x + w, h, deep * .3, false, 4); }
      x += w + .09;
    } else if (what == 4) { // a photograph on its stand
      Writer q = Of(p, Surface::Wood, {.30f, .18f, .10f});
      const Base o = b.On(x + .08, .092, .02).Tip(.16);
      Bar(q, o, -.070, -.090, -.006, .070, .090, .006, true, 0);
      Leaflet(p, o.On(0, 0, .008), r.Chance(.5) ? kSheetPhoto : kSheetPostcard, .150);
      x += .22;
    } else { // a candlestick
      Writer g = Of(p, Surface::Gloss, kBrass, .85), c = Of(p, Surface::Plaster, {.90f, .86f, .72f});
      Lathe(g, b.On(x + .05, 0, z), {{.045, 0}, {.042, .012}, {.012, .026}, {.009, .12}, {.020, .135}, {.020, .145}, {0, .146}}, 10);
      Tube(c, b.At(x + .05, .14, z), b.At(x + .05, .14 + .10 * r(), z), .010, .009, 7);
      x += .15;
    }
  }
}
void WallShelf(Piece& p, const Base& b, double w, double deep, Tint wood, double fill, Rng& r) {
  Writer f = Of(p, Surface::Wood, wood), g = Of(p, Surface::Gloss, {.22f, .20f, .18f});
  Shade(p, b.On(0, -.08, 0), w + .12, .34);
  Bar(f, b, -w / 2, -.012, 0, w / 2, .012, deep, false, 16);
  for (double x : {-w / 2 + .12, w / 2 - .12}) { Bar(g, b, x - .010, -.17, 0, x + .010, -.012, .010, true, 16); Tube(g, b.At(x, -.16, .008), b.At(x, -.016, deep - .04), .007, .007, 5); }
  Clutter(p, b.On(0, .012, deep / 2), -w / 2, w / 2, deep, fill, r);
}
void WallClock(Piece& p, const Base& b, double radius, Tint rim, Rng& r) {
  Shade(p, b.On(0, -.02, 0), radius * 2.5, radius * 2.5);
  const Base q = b.Tip(kPi / 2); // its axis out of the wall
  Writer f = Of(p, Surface::Wood, rim), c = Of(p, Surface::Gloss, {.88f, .85f, .74f}), k = Of(p, Surface::Gloss, kBlack);
  Lathe(f, q, {{radius, 0}, {radius * 1.03, .03}, {radius * .97, .045}, {radius * .88, .042}, {radius * .87, .030}}, 24);
  Disc(c, b.At(0, 0, .031), b.z, radius * .89, 24);
  for (int i = 0; i < 12; ++i) { const Base o = b.On(0, 0, .0325).Roll(i * kPi / 6); Bar(k, o, -.004, radius * (i % 3 ? .74 : .66), 0, .004, radius * .82, .0012, true, 63 & ~32); }
  const double at = r.Range(0, 12);
  for (int e = 0; e < 2; ++e) { const Base o = b.On(0, 0, .035 + .002 * e).Roll(-(e ? at * 2 * kPi : at * kPi / 6)); Bar(k, o, -.006 + .002 * e, -.03, 0, .006 - .002 * e, radius * (e ? .72 : .46), .0012, true, 63 & ~32); }
}
void LookingGlass(Piece& p, const Base& b, double w, double h, Tint rim) {
  Framed(p, b, w, h, .035, rim);
  Writer g = Of(p, Surface::Mirror, {1, 1, 1});
  const double ground = .013, sound = std::min(.075, std::min(w, h) * .2), z = .010; // its edge is ground at a slant; so far in the silver may have gone
  const auto Holds = [&](double x, double y) { return static_cast<float>(std::clamp(std::min(w / 2 - std::abs(x), h / 2 - std::abs(y)) / sound, 0.0, 1.0)); };
  const auto Put = [&](double x, double y, V3 n) { g.a = Holds(x, y); g.Vert(b.At(x, y, z), n); };
  const double xs[4] = {-w / 2 + ground, -w / 2 + sound, w / 2 - sound, w / 2 - ground}, ys[4] = {-h / 2 + ground, -h / 2 + sound, h / 2 - sound, h / 2 - ground};
  for (double y : ys) for (double x : xs) Put(x, y, b.z);
  g.Net(4, 4);
  const double u = w / 2, v = h / 2;
  const struct { double x, y; } outer[4] = {{-u, -v}, {u, -v}, {u, v}, {-u, v}}, inner[4] = {{xs[0], ys[0]}, {xs[3], ys[0]}, {xs[3], ys[3]}, {xs[0], ys[3]}};
  for (int e = 0; e < 4; ++e) {
    const int f = (e + 1) % 4;
    const V3 n = Norm(b.Dir(e == 1 ? .09 : e == 3 ? -.09 : 0, e == 2 ? .09 : e == 0 ? -.09 : 0, 1));
    Put(outer[e].x, outer[e].y, n); Put(outer[f].x, outer[f].y, n); Put(inner[f].x, inner[f].y, n); Put(inner[e].x, inner[e].y, n);
    g.Close(b.At(outer[e].x, outer[e].y, z), b.At(outer[f].x, outer[f].y, z), b.At(inner[f].x, inner[f].y, z), n);
  }
  const Base q = b.On(0, 0, z + .0012); // what splashed on it, and was never wiped off
  Mark(p, kStainSoot, q.On(0, -h * .30, 0).o, q.Dir(w / 2, 0, 0), q.Dir(0, -h * .20, 0), q.z, .35);
}
void Extinguisher(Piece& p, const Base& b) {
  Writer m = Of(p, Surface::Gloss, {.52f, .07f, .05f}), g = Of(p, Surface::Gloss, {.08f, .08f, .08f}), y = Of(p, Surface::Gloss, {.80f, .72f, .52f});
  Shade(p, b, .30, .66, .4);
  Lathe(m, b.On(0, -.26, .085), {{.070, 0}, {.076, .015}, {.076, .38}, {.058, .435}, {.024, .455}, {.024, .48}, {0, .482}}, 14);
  Bar(g, b, -.02, .215, .06, .02, .245, .165, false, 0);
  Tube(g, b.At(.03, .215, .09), b.At(.085, .10, .10), .010, .010, 6);
  Tube(g, b.At(.085, .10, .10), b.At(.082, -.12, .10), .010, .014, 6);
  Lathe(y, b.On(0, -.12, .085), {{.0775, 0}, {.0775, .16}}, 14);
  for (double h : {-.18, .12}) Bar(g, b, -.082, h, 0, .082, h + .02, .05, false, 16);
}
void HoseReel(Piece& p, const Base& b, Tint t) {
  Writer m = Of(p, Surface::Gloss, t), h = Of(p, Surface::Cloth, {.42f, .36f, .27f}), g = Of(p, Surface::Gloss, kBrass);
  Shade(p, b, .75, .75);
  const Base q = b.On(0, 0, .05).Tip(kPi / 2);
  Lathe(m, q, {{.29, 0}, {.30, .008}, {.29, .016}, {0, .017}}, 24);
  for (int k = 0; k < 4; ++k) Lathe(h, q.On(0, .02 + .024 * k, 0), {{.21, 0}, {.226, .006}, {.226, .018}, {.21, .024}}, 20);
  for (int k = 0; k < 5; ++k) Lathe(h, q.On(0, .104, 0), {{.222 - .03 * k, 0}, {.216 - .03 * k, .011}, {.202 - .03 * k, .011}, {.192 - .03 * k, 0}}, 20); // its turns, seen from the front
  // an open wheel before it
  Lathe(m, q.On(0, .118, 0), {{.262, .002}, {.270, -.008}, {.292, -.008}, {.300, .002}, {.292, .012}, {.270, .012}, {.262, .002}}, 28);
  for (int k = 0; k < 5; ++k) { const double a = kPi * 2 * k / 5 + .4; Tube(m, q.At(.04 * std::cos(a), .124, .04 * std::sin(a)), q.At(.272 * std::cos(a), .120, .272 * std::sin(a)), .010, .008, 6); }
  Lathe(m, q.On(0, .112, 0), {{.052, 0}, {.050, .022}, {.030, .034}, {0, .036}}, 14);
  Bar(m, b, -.05, -.05, 0, .05, .05, .05, true, 16);
  Tube(h, b.At(.20, -.04, .11), b.At(.215, -.42, .10), .013, .013, 7);
  Lathe(g, b.On(.216, -.42, .10).Tip(kPi), {{.016, 0}, {.018, .03}, {.010, .11}, {.012, .13}, {0, .131}}, 8);
}
void Folds(Writer w, const Base& b, double x0, double x1, double y0, double y1, const Pleats& g) {
  Rng r(g.look * 2654435761u + 733u);
  struct Fold { double top, foot, full0, full1; }; // where it ends above and below, and how full it is there
  std::vector<Fold> f;
  double top = 0, foot = 0;
  for (int k = 0; k < g.folds; ++k) {
    const double a = r.Range(.90, 1.10), c = r.Range(.55, 1.45), d = r.Range(.58, .78), e = r.Range(.55, .98);
    top += a;
    foot += c;
    f.push_back({top, foot, d, e});
  }
  const double sway = r.Range(0, 6), all = x1 - x0;
  const int n = g.folds * g.points;
  const size_t wide = static_cast<size_t>(n) + 1, rows = static_cast<size_t>(g.rows) + 1;
  struct At { double x, y, z; };
  std::vector<At> at(wide * rows);
  for (size_t j = 0; j < rows; ++j) {
    const double v = static_cast<double>(j) / g.rows, y = y1 + (y0 - y1) * v, mix = std::pow(v, .55);
    for (int i = 0; i <= n; ++i) {
      const int k = std::min(i / g.points, g.folds - 1);
      const Fold& to = f[static_cast<size_t>(k)];
      const Fold from = k ? f[static_cast<size_t>(k) - 1] : Fold{0, 0, 0, 0};
      const double q = static_cast<double>(i - k * g.points) / g.points, a = 2 * kPi * q;
      const double s0 = (from.top + (to.top - from.top) * q) / top, s1 = (from.foot + (to.foot - from.foot) * q) / foot;
      const double full = to.full0 + (to.full1 - to.full0) * mix, own = (to.top - from.top) / top * (1 - mix) + (to.foot - from.foot) / foot * mix;
      // fuller in front and behind than between
      const double x = x0 + all * (s0 + (s1 - s0) * mix - own * .085 * full * std::sin(2 * a));
      const double lift = j + 1 == rows ? .005 * (1 + std::sin(sway + 7 * s1)) : 0;
      at[j * wide + static_cast<size_t>(i)] = {x, y + lift, g.deep * full * std::sin(a)};
    }
  }
  // the weave goes along with the cloth: as far as it is half way down
  std::vector<double> along(wide, Hash01(g.look, 3, 734) * 3);
  const At* mid = &at[(rows / 2) * wide];
  for (size_t i = 1; i < wide; ++i) along[i] = along[i - 1] + std::hypot(mid[i].x - mid[i - 1].x, mid[i].z - mid[i - 1].z);
  w.a = g.glow;
  for (int side = 0; side < (g.both ? 2 : 1); ++side) {
    const double way = side ? -1 : 1;
    for (size_t j = 0; j < rows; ++j) for (size_t i = 0; i < wide; ++i) {
      const At& o = at[j * wide + i];
      const At &l = at[j * wide + (i ? i - 1 : 0)], &m = at[j * wide + std::min(i + 1, wide - 1)], &u = at[(j ? j - 1 : 0) * wide + i], &d = at[std::min(j + 1, rows - 1) * wide + i];
      const double dx = m.x - l.x, dz = m.z - l.z, slope = (u.z - d.z) / std::max(1e-6, u.y - d.y);
      const V3 out = Norm(b.Dir(-dz * way, -dx * slope * way, dx * way));
      const double lies = .5 + .5 * way * o.z / g.deep, v = static_cast<double>(j) / g.rows;
      w.Push(b.At(o.x, o.y, o.z), out, along[i], -o.y, static_cast<float>((g.dark + (1 - g.dark) * lies) * (.84 + .12 * v)));
    }
    w.Net(wide, rows);
  }
}
void Curtains(Piece& p, const Base& b, double w, double h, Tint cloth, Tint rod, double open) {
  Writer g = Of(p, Surface::Wood, rod), c = Of(p, Surface::Cloth, cloth);
  Tube(g, b.At(-w / 2 - .10, h + .02, .09), b.At(w / 2 + .10, h + .02, .09), .014, .014, 12);
  for (double e : {-1.0, 1.0}) { Ball(g, b.At(e * (w / 2 + .11), h + .02, .09), .026, 12, 7); Bar(g, b, e * (w / 2 + .05) - .012, h + .005, 0, e * (w / 2 + .05) + .012, h + .035, .10, false, 16); }
  for (int side = 0; side < 2; ++side) { // two lengths that hang in folds and leave `open` of the width between them
    const double x0 = side ? w * open / 2 : -w / 2, x1 = side ? w / 2 : -w * open / 2;
    Pleats q;
    q.folds = std::max(2, static_cast<int>((x1 - x0) / .13));
    q.deep = .040;
    q.look = Hash(static_cast<uint32_t>(std::lround(b.o.x * 100)), static_cast<uint32_t>(std::lround(b.o.z * 100)), static_cast<uint32_t>(side));
    q.both = true; // the other side shows from beside it, or through the window behind it
    Folds(c, b.On(0, 0, .085), x0, x1, .015, h, q);
    // rings on the rod, one to a fold
    for (int k = 0; k < q.folds; ++k) { const double x = x0 + (x1 - x0) * (k + .5) / q.folds; Lathe(g, b.On(x, h + .02, .09).Roll(kPi / 2), {{.019, -.004}, {.023, 0}, {.019, .004}}, 14); }
  }
}
void Fireplace(Piece& p, const Base& b, double w, double h, Tint stone, Tint wood, Rng& r) {
  Writer s = Of(p, Surface::Plaster, stone), f = Of(p, Surface::Wood, wood), k = Of(p, Surface::Plaster, {.030f, .026f, .024f}), g = Of(p, Surface::Gloss, {.05f, .048f, .045f}), t = Of(p, Surface::Tile, {.34f, .44f, .40f});
  const double u = w / 2, in = u * .56, top = h * .66, deep = .24;
  for (double e : {-1.0, 1.0}) {
    Bar(f, b, std::min(e * u, e * (in + .13)), 0, 0, std::max(e * u, e * (in + .13)), h - .10, deep - .03, true, 16);
    Bar(f, b, std::min(e * (u + .02), e * (in + .11)), 0, 0, std::max(e * (u + .02), e * (in + .11)), .12, deep - .01, true, 16);
    Bar(t, b, std::min(e * (in + .13), e * in), 0, 0, std::max(e * (in + .13), e * in), top + .12, deep - .05, true, 16);
  }
  Bar(f, b, -in - .13, top + .12, 0, in + .13, h - .10, deep - .03, false, 16);
  Bar(t, b, -in, top, 0, in, top + .12, deep - .05, false, 16);
  Bar(f, b, -u - .06, h - .10, 0, u + .06, h - .06, deep + .02, false, 16);
  Bar(f, b, -u - .10, h - .06, 0, u + .10, h, deep + .08, false, 16);
  // the hollow: its back lies on the wall
  Bar(k, b, -in, 0, 0, in, top, .004, false, 63 & ~32);
  Bar(k, b, -in, 0, .004, -in + .002, top, deep - .05, true, 63 & ~2);
  Bar(k, b, in - .002, 0, .004, in, top, deep - .05, true, 63 & ~1);
  Bar(s, b, -u - .02, 0, deep - .05, u + .02, .035, kReach - .01, false, 16);
  for (int i = 0; i < 7; ++i) { const double x = in * .8 * (i / 3.0 - 1); Tube(g, b.At(x, .04, deep - .09), b.At(x, .20, deep - .09), .007, .007, 5); }
  for (double y : {.05, .19}) Tube(g, b.At(-in * .85, y, deep - .09), b.At(in * .85, y, deep - .09), .009, .009, 6);
  Writer c = Of(p, Surface::Wood, {.05f, .042f, .038f});
  for (int i = 0; i < 4; ++i) { const double x = r.Range(-.5, .5) * in, y = .06 + .035 * i, a = r.Range(-.05, .05); Tube(c, b.At(x - in * .35, y, .06 + .02 * (i & 1)), b.At(x + in * .35, y + a, .10), .026, .022, 6); }
  Mark(p, kStainSoot, b.On(0, top + .20, deep - .028).o, b.Dir(in, 0, 0), b.Dir(0, -.16, 0), b.z, .9);
  Clutter(p, b.On(0, h, .15), -u, u, .22, .55, r);
}
void Riser(Piece& p, const Base& b, double high, double radius, Tint t) {
  Writer g = Of(p, Surface::Gloss, t);
  Tube(g, b.At(0, 0, radius + .02), b.At(0, high, radius + .02), radius, radius, 9);
  for (double y : {.0, high - .012}) Lathe(g, b.On(0, y, radius + .02), {{radius * 1.9, 0}, {radius * 1.9, .006}, {radius * 1.05, .012}}, 12);
  for (double y = .8; y < high - .3; y += 1.1) { Lathe(g, b.On(0, y, radius + .02), {{radius * .98, 0}, {radius * 1.3, 0}, {radius * 1.3, .025}, {radius * .98, .025}}, 10); Tube(g, b.At(0, y + .012, 0), b.At(0, y + .012, radius), .007, .007, 5); }
}

// ------------------------------------------------------------------ at the foot of a wall
void Under(Piece& p, const Base& b, double w, double d, double strong) { const V3 o = b.At(0, .002, 0); Mark(p, kStainShade, o, b.Dir(w / 2 + .08, 0, 0), b.Dir(0, 0, d / 2 + .08), {0, 1, 0}, strong); }

void Suitcase(Piece& p, const Base& b, Tint hide, Rng& r) {
  const double w = r.Range(.46, .66), h = w * .68, d = .17;
  const Base q = b.On(0, 0, d / 2 + .02);
  Under(p, q, w, d);
  Writer c = Of(p, Surface::Cloth, hide), e = Of(p, Surface::Cloth, hide, .6), g = Of(p, Surface::Gloss, kBrass, .85);
  Soft(c, q, -w / 2, .005, -d / 2, w / 2, h, d / 2, .025);
  for (double x : {-w * .28, w * .28}) Bar(e, q, x - .018, .004, -d / 2 - .004, x + .018, h + .004, d / 2 + .004, true, 4);
  for (double s : {-1.0, 1.0}) Tube(e, q.At(s * .07, h, 0), q.At(s * .055, h + .035, 0), .009, .009, 6);
  Tube(e, q.At(-.06, h + .035, 0), q.At(.06, h + .035, 0), .011, .011, 6);
  for (double s : {-1.0, 1.0}) Ball(e, q.At(s * .06, h + .035, 0), .0115, 6, 4);
  for (double x : {-w * .16, w * .16}) Bar(g, q, x - .015, h * .82, d / 2, x + .015, h * .92, d / 2 + .008, true, 16);
  if (r.Chance(.6)) Leaflet(p, q.On(w * .06, h * .36, d / 2 + .0065).Roll(.2), kSheetPostcard, .13);
}
void Bucket(Piece& p, const Base& b, Tint t) {
  const Base q = b.On(0, 0, .17);
  Under(p, q, .24, .24);
  Writer g = Of(p, Surface::Gloss, t), d = Of(p, Surface::Gloss, {.05f, .06f, .06f});
  Lathe(g, q, {{.100, 0}, {.135, .27}, {.142, .275}, {.140, .285}, {.130, .283}, {.122, .20}}, 14);
  Disc(d, q.At(0, .205, 0), {0, 1, 0}, .122, 14);
  Tube(g, q.At(-.137, .27, 0), q.At(-.09, .24, .125), .004, .004, 5);
  Tube(g, q.At(-.09, .24, .125), q.At(.09, .24, .125), .004, .004, 5);
  Tube(g, q.At(.09, .24, .125), q.At(.137, .27, 0), .004, .004, 5);
}
void Broom(Piece& p, const Base& b, Tint t) {
  Writer w = Of(p, Surface::Wood, t), c = Of(p, Surface::Cloth, {.52f, .40f, .20f});
  Tube(w, b.At(0, .12, .24), b.At(.05, 1.42, .025), .013, .012, 7);
  Bar(w, b, -.13, .09, .21, .13, .13, .27, false, 0);
  Soft(c, b, -.13, .004, .20, .13, .095, .28, .012);
}
void RolledRug(Piece& p, const Base& b, Tint t) {
  Writer c = Of(p, Surface::WovenCarpet, t), e = Of(p, Surface::Cloth, t, .5);
  const V3 lo = b.At(0, .03, .20), hi = b.At(.10, 1.75, .10);
  Tube(c, lo, hi, .085, .080, 12);
  const V3 d = Norm(Sub(hi, lo));
  Disc(e, hi, d, .080, 12);
  Disc(e, lo, {-d.x, -d.y, -d.z}, .085, 12);
}
void LeaningFrames(Piece& p, const Base& b, Tint wood, Rng& r) {
  const int n = 1 + r.Int(3);
  for (int k = 0; k < n; ++k) {
    const double w = r.Range(.40, .75), h = r.Range(.42, .80), x = r.Range(-.08, .08), dark = r.Range(.7, 1.1), tilt = .13 + .03 * k;
    const Base q = b.On(x, 0, .11 + .045 * k).Tip(-tilt);
    Writer f = Of(p, Surface::Wood, wood, dark), c = Of(p, Surface::Cloth, {.62f, .54f, .40f}, dark);
    for (int e = 0; e < 2; ++e) { Bar(f, q, -w / 2, e ? h - .035 : .004, 0, w / 2, e ? h : .039, .02, false, 0); Bar(f, q, e ? w / 2 - .035 : -w / 2, .039, 0, e ? w / 2 : -w / 2 + .035, h - .035, .02, true, 4 | 8); }
    Bar(c, q, -w / 2 + .035, .039, .002, w / 2 - .035, h - .035, .010, false, 63 & ~(32 | 16));
    if (k == n - 1) { Bar(f, q, -w / 2 + .035, h * .5 - .012, .010, w / 2 - .035, h * .5 + .012, .016, false, 16); }
  }
}
void PaperPile(Piece& p, const Base& b, double h, Rng& r) {
  const Base o = b.On(0, 0, .155);
  Under(p, o, .32, .26);
  double y = 0;
  while (y < h) {
    const double t = r.Range(.03, .07), a = r.Range(-.12, .12), x = r.Range(-.012, .012), dark = r.Range(.72, 1.0);
    const Base q = o.On(x, y, 0).Turned(a);
    Writer c = Of(p, Surface::Plaster, {.74f, .67f, .50f}, dark);
    Bar(c, q, -.150, 0, -.115, .150, t, .115, false, 4);
    y += t;
    if (y >= h) { const Base f = q.On(0, t + .002, 0); Base lie = f; lie.y = q.Dir(0, 0, -1); lie.z = {0, 1, 0}; Leaflet(p, lie, kSheetNews, .27); }
  }
}
void Carton(Piece& p, const Base& b, double w, double d, double h, Rng& r) {
  const Base q = b.On(0, 0, d / 2 + .02).Turned(r.Range(-.05, .05));
  Under(p, q, w, d);
  const double dark = r.Range(.75, 1.05);
  Writer c = Of(p, Surface::Plaster, {.56f, .42f, .26f}, dark), t = Of(p, Surface::Gloss, {.62f, .50f, .30f}, dark);
  Bar(c, q, -w / 2, 0, -d / 2, w / 2, h, d / 2, false, 4);
  Bar(t, q, -.024, h, -d / 2, .024, h + .001, d / 2, false, 63 & ~8);
  Bar(t, q, -.024, h - .09, d / 2, .024, h, d / 2 + .001, true, 63 & ~32);
  if (r.Chance(.5)) Leaflet(p, q.On(w * .22, h * .55, d / 2 + .004).Roll(.06), kSheetTag, .11);
}
void Bottles(Piece& p, const Base& b, int n, Rng& r) {
  static const Tint glass[] = {{.10f, .20f, .10f}, {.24f, .13f, .05f}, {.40f, .46f, .42f}};
  for (int k = 0; k < n; ++k) {
    const double x = .11 * (k - (n - 1) / 2.0) + r.Range(-.015, .015), z = .10 + r.Range(0, .10), h = r.Range(.85, 1.15);
    const Tint t = glass[r.Int(3)];
    Writer g = Of(p, Surface::Gloss, t);
    if (r.Chance(.12)) { Lathe(g, b.On(x, .036, z).Turned(r.Range(0, 6)).Tip(kPi / 2), {{0, 0}, {.034, .001}, {.036, .02}, {.036, .16}, {.013, .22}, {.013, .28}, {0, .281}}, 9); continue; }
    Lathe(g, b.On(x, 0, z), {{.036, 0}, {.036, .16 * h}, {.013, .22 * h}, {.013, .28 * h}, {.016, .282 * h}, {.016, .295 * h}, {0, .296 * h}}, 9);
  }
}
void Boots(Piece& p, const Base& b, Tint hide) {
  Writer c = Of(p, Surface::Gloss, hide);
  for (double x : {-.075, .075}) {
    const Base q = b.On(x, 0, .15).Turned(x);
    Soft(c, q, -.045, .012, -.09, .045, .095, .17, .03);
    Bar(c, q, -.046, 0, -.09, .046, .014, .168, false, 4);
    Lathe(c, q.On(0, .06, -.045), {{.046, 0}, {.044, .12}, {.056, .30}, {.050, .302}, {.036, .20}, {0, .19}}, 10);
  }
}
void Umbrellas(Piece& p, const Base& b, Rng& r) {
  const Base q = b.On(0, 0, .16);
  Under(p, q, .24, .24);
  Writer g = Of(p, Surface::Gloss, {.36f, .22f, .12f}), w = Of(p, Surface::Wood, {.30f, .17f, .09f});
  Lathe(g, q, {{.115, 0}, {.120, .02}, {.108, .25}, {.122, .48}, {.112, .485}, {.100, .30}, {0, .20}}, 14);
  static const Tint cloth[] = {{.05f, .05f, .06f}, {.30f, .07f, .08f}, {.10f, .16f, .12f}};
  for (int k = 0, n = 1 + r.Int(3); k < n; ++k) {
    const double a = r.Range(0, 2 * kPi), lean = r.Range(.03, .07);
    const Tint t = cloth[r.Int(3)];
    Writer c = Of(p, Surface::Cloth, t);
    const V3 lo = q.At(-.05 * std::cos(a), .06, -.05 * std::sin(a)), mid = q.At(lean * std::cos(a), .62, lean * std::sin(a)), hi = q.At(1.3 * lean * std::cos(a), .84, 1.3 * lean * std::sin(a));
    Tube(c, lo, mid, .010, .030, 7);
    Disc(c, mid, Norm(Sub(mid, lo)), .030, 7);
    Tube(w, mid, hi, .009, .011, 6);
    Ball(w, hi, .020, 7, 4);
  }
}

} // namespace parts
} // namespace mesh
} // namespace yr
