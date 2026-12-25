#include "YRShopWindow.h"

#include "Core/YRMall.h"
#include "YRCloth.h"
#include "YRDressing.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {
namespace parts {
namespace {

constexpr Tint kOak{.56f, .37f, .21f}, kPale{.82f, .68f, .47f}, kLacquer{.90f, .88f, .83f}, kGilt{.62f, .48f, .20f}, kChrome{.62f, .62f, .60f}, kInk{.06f, .055f, .05f}, kPot{.90f, .88f, .82f};
constexpr Tint kStuffs[10] = {{.56f, .24f, .13f}, {.68f, .50f, .16f}, {.15f, .34f, .35f}, {.34f, .16f, .26f}, {.84f, .79f, .66f}, {.14f, .18f, .30f}, {.34f, .35f, .18f}, {.68f, .40f, .40f}, {.42f, .43f, .44f}, {.10f, .095f, .10f}};
constexpr Tint kHides[6] = {{.40f, .20f, .10f}, {.09f, .080f, .075f}, {.58f, .36f, .17f}, {.44f, .11f, .10f}, {.80f, .74f, .62f}, {.17f, .22f, .30f}};
constexpr Tint kBindings[8] = {{.46f, .16f, .13f}, {.18f, .27f, .36f}, {.62f, .49f, .25f}, {.23f, .31f, .20f}, {.56f, .50f, .41f}, {.32f, .20f, .29f}, {.15f, .15f, .17f}, {.72f, .42f, .22f}};

/** Of each poster the part without its words: from the left, from above, to the right, to below, in shares of it. */
constexpr double kArtOf[kPosterCols * kPosterRows][4] = {{.02, .02, .98, .70}, {.01, .19, .99, .87}, {.02, .06, .98, .74}, {.02, .04, .98, .72}, {.01, .01, .99, .99}, {.02, .06, .98, .77}, {.01, .01, .99, .96}, {.02, .06, .98, .83}, {.02, .06, .98, .76}, {.02, .02, .98, .94}, {.19, .17, .81, .64}, {.03, .14, .97, .96}};
/** It, filling a cover: `u` and `v` go from its middle to its right edge and its foot. */
void ArtOn(Writer& w, V3 at, V3 u, V3 v, V3 n, int picture) {
  const int cell = picture % (kPosterCols * kPosterRows);
  const double* a = kArtOf[cell];
  const double shape = std::sqrt(Dot(u, u) / Dot(v, v)) * 4 / 3; // of the cover, counted in the sides of a cell, which is 3 to 4
  double cu = (a[2] - a[0]) / 2, cv = (a[3] - a[1]) / 2;
  const double mu = (a[0] + a[2]) / 2, mv = (a[1] + a[3]) / 2;
  if (cu / cv > shape) cu = cv * shape;
  else cv = cu / shape;
  const size_t first = w.b.Verts();
  Cell(w, at, u, v, n, cell, kPosterCols, kPosterRows);
  float* uv = &w.b.uv0[first * 2];
  const double us[4] = {mu - cu, mu + cu, mu + cu, mu - cu}, vs[4] = {mv + cv, mv + cv, mv - cv, mv - cv};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>((cell % kPosterCols + us[i]) / kPosterCols); uv[i * 2 + 1] = static_cast<float>((cell / kPosterCols + vs[i]) / kPosterRows); }
}
double Ease(double a, double b, double x) { const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a))); return t * t * (3 - 2 * t); }

// ------------------------------------------------------------------ a tailor's form and what it wears
struct Cut { double y, half, deep; };
constexpr Cut kForm[] = {{.745, .030, .020}, {.765, .120, .078}, {.81, .168, .106}, {.90, .180, .116}, {.98, .160, .105}, {1.08, .122, .086}, {1.18, .146, .100}, {1.28, .170, .112}, {1.36, .184, .090}, {1.41, .172, .072}, {1.445, .108, .062}, {1.475, .063, .058}, {1.54, .056, .055}};
constexpr int kCuts = static_cast<int>(sizeof(kForm) / sizeof(kForm[0]));
/** Smoothly from one cut to the next. */
double Along(double y, double Cut::*what) {
  if (y <= kForm[0].y) return kForm[0].*what;
  if (y >= kForm[kCuts - 1].y) return kForm[kCuts - 1].*what;
  int k = 0;
  while (k + 2 < kCuts && y > kForm[k + 1].y) ++k;
  const auto Slope = [&](int i) {
    if (i == 0 || i == kCuts - 1) return 0.0;
    const double a = (kForm[i].*what - kForm[i - 1].*what) / (kForm[i].y - kForm[i - 1].y), b = (kForm[i + 1].*what - kForm[i].*what) / (kForm[i + 1].y - kForm[i].y);
    return a * b <= 0 ? 0.0 : 2 * a * b / (a + b); // no bulge between them
  };
  const double h = kForm[k + 1].y - kForm[k].y, t = (y - kForm[k].y) / h, u = 1 - t;
  return kForm[k].*what * u * u * (1 + 2 * t) + kForm[k + 1].*what * t * t * (3 - 2 * t) + h * (Slope(k) * t * u * u - Slope(k + 1) * t * t * u);
}
/** On its skin, or `off` before it; its front is at a = 90 degrees. */
V3 OnForm(double a, double y, double off) {
  const double c = std::cos(a), s = std::sin(a), q = (y - 1.28) / .07, r = (y - .90) / .08;
  const double deep = Along(y, &Cut::deep) * (s > 0 ? 1 + .20 * std::exp(-q * q) * s : 1 + .10 * std::exp(-r * r));
  return {(Along(y, &Cut::half) + off) * c, y, (deep + off) * s};
}

struct Sewing {
  double neck = 1.475, dip = .04;      // its upper edge, and how much lower that is in front
  double hem = .60, loose = .010;      // how far it stands off the form
  double flare = .06, folds = .016;    // how much wider it is at its hem, and how deep its folds are there
  int count = 8;                       // of them
  double belt = 0;                     // where one is worn
  bool open = false;                   // buttoned down its front
  double free = .93;                   // below this it hangs
};
class Garment {
public:
  Garment(const Sewing& sewing, Rng& r, double most) : g(sewing), one_(r.Range(0, 6.2)), two_(r.Range(0, 6.2)), wide_(Along(g.free, &Cut::half) + g.loose), deep_(Along(g.free, &Cut::deep) * 1.05 + g.loose) {
    const double full = deep_ + g.flare * .8 + g.folds;
    slim_ = std::min(1.0, most / full);
  }
  V3 At(double a, double v, double off = 0) const {
    const double s = std::sin(a), top = g.neck - g.dip * std::pow(std::max(0.0, s), 5), y = top + (g.hem - top) * v, over = g.open ? .006 * Ease(-.02, .05, Turn(a)) * (1 - Ease(.5, 1.2, Turn(a))) : 0;
    if (y >= g.free) {
      const double waist = std::exp(-std::pow((y - 1.08) / .05, 2)), pull = .0035 * waist * std::sin(13 * a + one_) + .002 * std::sin(5 * a + 9 * y + two_);
      return OnForm(a, y, g.loose * (g.belt > 0 ? 1 - .6 * waist : 1) + pull + off + over);
    }
    const double t = (g.free - y) / std::max(.05, g.free - g.hem), f = g.folds * Ease(0, 1, t) * Fold(a, t);
    return {(wide_ + g.flare * std::pow(t, .8) + f + off + over) * std::cos(a), y, (deep_ + g.flare * .8 * std::pow(t, .8) + f + off + over) * s * (1 - (1 - slim_) * Ease(0, .5, t))};
  }
  double Shade(double a, double v) const {
    const double s = std::sin(a), top = g.neck - g.dip * std::pow(std::max(0.0, s), 5), y = top + (g.hem - top) * v, t = std::max(0.0, (g.free - y) / std::max(.05, g.free - g.hem));
    const double seam = g.open ? .30 * std::exp(-std::pow((Turn(a) + .02) / .035, 2)) : 0, under = .10 * std::exp(-std::pow((y - 1.19) / .05, 2)) * std::max(0.0, s);
    return (.86 + .14 * Fold(a, t) * Ease(0, .4, t)) * (1 - seam) * (1 - under);
  }
  void Put(Writer& w, const Base& b, int around, int down) const {
    std::vector<double> us, vs;
    for (int k = 0; k <= around; ++k) us.push_back(-kPi / 2 - 2 * kPi * k / around);
    for (int k = 0; k <= down; ++k) { const double t = static_cast<double>(k) / down; vs.push_back(t * (.55 + .45 * t)); } // closer where the shoulders are
    Drawn(w, b, us, vs, [&](double a, double v) { return At(a, v); }, [&](double a, double v) { return Shade(a, v); }, [&](double a, double v) { return plan::P2{a * .17, (g.neck - g.hem) * v}; });
  }
  void Belt(Writer& w, const Base& b, double y, double high, double out) const {
    std::vector<double> us;
    for (int k = 0; k <= 24; ++k) us.push_back(-kPi / 2 - 2 * kPi * k / 24);
    Drawn(w, b, us, {-1, -.8, .8, 1}, [&](double a, double v) { V3 q = OnForm(a, y, g.loose * .5 + .004 + (std::abs(v) > .9 ? 0 : out)); q.y -= v * high / 2; return q; }, [&](double, double v) { return std::abs(v) > .9 ? .7 : 1; }, [&](double a, double v) { return plan::P2{a * .13, v * high / 2}; });
  }
  const Sewing g;

private:
  static double Turn(double a) { return std::remainder(a - kPi / 2, 2 * kPi); } // from its front
  double Fold(double a, double t) const {
    const double p = std::sin(g.count * a + one_ + .7 * t), q = std::sin((g.count + 5) * a + two_ - .9 * t);
    return .68 * (p > 0 ? p * (1.25 - .25 * p) : p * (.75 - .25 * p)) + .32 * q;
  }
  double one_, two_, wide_, deep_, slim_ = 1;
};

/** Something round with three sizes of its own. */
void Egg(Writer& w, const Base& b, double rx, double ry, double rz, int around, int up) {
  for (int j = 0; j <= up; ++j) for (int i = 0; i <= around; ++i) {
    const double t = -kPi / 2 + kPi * j / up, a = 2 * kPi * i / around, c = j == 0 || j == up ? 0 : std::cos(t), s = j == 0 ? -1 : j == up ? 1 : std::sin(t);
    const V3 n = Norm({c * std::cos(a) / rx, s / ry, c * std::sin(a) / rz});
    w.Push(b.At(rx * c * std::cos(a), ry * s, rz * c * std::sin(a)), b.Dir(n.x, n.y, n.z), a * std::max(rx, rz), -t * ry, static_cast<float>(.86 + .14 * s));
  }
  w.Net(static_cast<size_t>(around) + 1, static_cast<size_t>(up) + 1);
}

struct Show {
  Piece& p;
  const Vitrine& s;
  const Base& b;
  const double wide, deep, mid, xm; // how wide and deep it is, z and x of its middle
  const int pick;                   // its luck as a small number
  Show(Piece& piece, const Vitrine& v) : p(piece), s(v), b(v.b), wide(v.x1 - v.x0), deep(v.glass - v.back - .012), mid((v.glass + v.back) / 2), xm((v.x0 + v.x1) / 2), pick(static_cast<int>(v.look % 9973u)) {}

  /** The luck of one thing alone, whatever has become of the others. */
  Rng Own(int item) const { return Rng(Hash(s.look, static_cast<uint32_t>(item), 581)); }
  bool Gone(int item) const { constexpr double kLeft[4] = {1, .88, .44, .26}; return Hash(s.look, static_cast<uint32_t>(item), 582) / 4294967296.0 > kLeft[s.age]; }
  Writer Of(Surface k, Tint t, double by = 1) { Writer w = W(p, k); Paint(w, Aged(t, s.age), by); return w; }
  int Fits(double each) const { return std::max(1, static_cast<int>(std::lround(wide / each))); }
  double Place(int k, int n) const { return s.x0 + wide * (k + .5) / n; }
  /** As near to where it was meant to stand as the sides, or the back and the pane, let something that reaches so far either way. */
  static double Between(double at, double lo, double hi) { return lo > hi ? (lo + hi) / 2 : std::min(hi, std::max(lo, at)); }
  double Across(double x, double left, double right) const { return Between(x, s.x0 + left + .006, s.x1 - right - .006); }
  double Back(double z, double behind, double before) const { return Between(z, s.back + behind + .004, s.glass - before - .008); }
  double board = 1e9, edge = 1e9; // the last shelf that was put up: how high it is, and where it ends towards the glass
  /** What stands there darkens what it stands on, as far as that goes: neither beyond a shelf nor into the wall. */
  void Shaded(const Base& q, double w, double d) {
    const V3 at = Sub(q.o, b.o);
    const double x = Dot(at, b.x), z = Dot(at, b.z), front = at.y > board - .001 ? edge : s.glass - .010;
    const double u = std::min(w / 2 + .08, std::min(x - s.x0, s.x1 - x) - .002), v = std::min(d / 2 + .08, std::min(z - s.back, front - z) - .002);
    if (u > .01 && v > .01) Under(p, b.On(x, at.y, z), 2 * u - .16, 2 * v - .16);
  }

  // ---------------------------------------------------------------- the box
  void Box(Surface wall, Tint wallT, Surface ground, Tint groundT, bool up = false) {
    Writer w = Of(wall, wallT), c = Of(Surface::Plaster, kLacquer, .92), f = Of(ground, groundT);
    const double y0 = s.floor - .02, y1 = mall::kPaneHead, o = b.off, foot = y0 + .5;
    const auto Upright = [&](V3 a, V3 e, V3 n, double u0, double u1) {
      for (int k = 0; k < 2; ++k) {
        const double lo = k ? foot : y0, hi = k ? y1 : foot;
        const V3 q[4] = {b.At(a.x, lo, a.z), b.At(e.x, lo, e.z), b.At(e.x, hi, e.z), b.At(a.x, hi, a.z)};
        const float k0 = k ? .97f : .74f, k1 = k ? .90f : .97f;
        if (up) Face(w, q, b.Dir(n.x, n.y, n.z), {o - lo, u0, o - lo, u1, o - hi, u1, o - hi, u0}, {k0, k0, k1, k1});
        else Face(w, q, b.Dir(n.x, n.y, n.z), {u0, o - lo, u1, o - lo, u1, o - hi, u0, o - hi}, {k0, k0, k1, k1});
      }
    };
    Upright({s.x0, 0, s.back}, {s.x1, 0, s.back}, {0, 0, 1}, s.x0 + o, s.x1 + o);
    if (s.back < 0) {
      Upright({s.x0, 0, s.back}, {s.x0, 0, 0}, {1, 0, 0}, o + s.back, o);
      Upright({s.x1, 0, s.back}, {s.x1, 0, 0}, {-1, 0, 0}, o + s.back + 1.7, o + 1.7);
      Face(c, {b.At(s.x0, y1, s.back), b.At(s.x1, y1, s.back), b.At(s.x1, y1, 0), b.At(s.x0, y1, 0)}, b.Dir(0, -1, 0), {s.x0, s.back, s.x1, s.back, s.x1, 0, s.x0, 0}, {.8f, .8f, 1, 1});
    }
    Bar(f, b, s.x0, s.floor - .02, s.back, s.x1, s.floor, s.glass - .018, false, 1 | 2 | 4 | 16);
  }
  void Drape(Tint t, double least = .10) {
    if (deep < .2) return;
    Pleats g;
    g.folds = std::max(4, static_cast<int>(wide / .155));
    g.deep = std::min(.026, deep * .08);
    g.points = 8;
    g.rows = 5;
    g.look = s.look + 11;
    g.dark = .55f;
    Folds(Of(Surface::Cloth, t), b.On(0, 0, s.back + g.deep + .004), s.x0 + .002, s.x1 - .002, s.floor + (s.age > 1 ? .04 : .002), mall::kPaneHead - least, g);
  }
  /** On little legs or straight on the floor, painted: something to put things on. */
  void Plinth(double x, double z, double half, double half2, double high, Tint t) {
    Writer w = Of(Surface::Gloss, t);
    Shaded(b.On(x, s.floor, z), half * 2, half2 * 2);
    Soft(w, b, x - half, s.floor + .001, z - half2, x + half, s.floor + high, z + half2, .004);
  }
  void Shelf(double y, double out, Surface what, Tint t, double thick = .020) {
    board = y;
    edge = s.back + out;
    Writer w = Of(what, t), m = Of(Surface::Gloss, kGilt);
    Bar(w, b, s.x0 + .02, y - thick, s.back + .001, s.x1 - .02, y, s.back + out, false, 16);
    const int n = std::max(2, static_cast<int>(std::lround(wide / 1.1)) + 1);
    for (int k = 0; k < n; ++k) { const double x = s.x0 + .14 + (wide - .28) * k / (n - 1); Bar(m, b, x - .006, y - thick - .10, s.back + .001, x + .006, y - thick, s.back + .010, true, 8 | 16); Bar(m, b, x - .006, y - thick - .012, s.back + .010, x + .006, y - thick, s.back + out * .8, false, 8 | 16); }
  }
  /** What it costs. */
  void Price(double x, double y, double z, int item) {
    if (Gone(item + 900)) return;
    Rng r = Own(item + 900);
    const Base q = b.On(x, y + .001, z).Turned(r.Range(-.25, .25)).Tip(-.28);
    Writer c = Of(Surface::Plaster, {.94f, .92f, .86f});
    Bar(c, q, -.030, 0, -.0016, .030, .044, 0, false, 4);
    Leaflet(p, q.On(0, .022, .0007), kSheetCard, .050, Aged(kWhite, s.age));
  }

  // ---------------------------------------------------------------- clothes
  /** Skirts and sleeves reach further than one would think: each figure is measured first, moved to where it fits, and where the
      window is too shallow for it, turned less and dressed more closely. */
  void Form(double x, double z, double lift, int item) {
    double share = 1, close = 1;
    for (int go = 0; go < 6; ++go) {
      Piece trial;
      Show(trial, s).Figure(x, z, lift, item, share, close);
      double lo[2] = {9, 9}, hi[2] = {-9, -9};
      for (int k = 0; k < kSurfaces; ++k) {
        if (k == static_cast<int>(Surface::Stain)) continue;
        const std::vector<float>& at = trial.surf[static_cast<size_t>(k)].pos;
        for (size_t i = 0; i + 2 < at.size(); i += 3) {
          const V3 d = Sub({at[i], at[i + 1], at[i + 2]}, b.o);
          const double e[2] = {Dot(d, b.x), Dot(d, b.z)};
          for (int j = 0; j < 2; ++j) { lo[j] = std::min(lo[j], e[j]); hi[j] = std::max(hi[j], e[j]); }
        }
      }
      const double from[2] = {s.x0 + .004, s.back + .003}, to[2] = {s.x1 - .004, s.glass - .007};
      const auto Move = [&](int j) { return hi[j] - lo[j] > to[j] - from[j] ? (from[j] + to[j] - lo[j] - hi[j]) / 2 : std::max(0.0, from[j] - lo[j]) - std::max(0.0, hi[j] - to[j]); };
      if (hi[1] - lo[1] <= to[1] - from[1] || go == 5) { x += Move(0); z += Move(1); break; }
      share *= .5;
      if (go > 1) close *= .9;
    }
    Figure(x, z, lift, item, share, close);
  }
  void Figure(double x, double z, double lift, int item, double share, double close) {
    Rng r = Own(item);
    const double lean = s.age > 1 ? r.Range(-.05, .05) : 0, turn = share * r.Range(-.35, .35);
    const Base q = b.On(x, s.floor + lift - .02, z).Turned(turn).Roll(lean);
    Writer m = Of(Surface::Gloss, r.Chance(.5) ? kInk : kGilt), t = Of(Surface::Wood, kOak), c = Of(Surface::Cloth, {.78f, .72f, .60f});
    Shaded(b.On(x, s.floor + lift, z), .34, .34);
    Lathe(m, q, {{.128, .022}, {.130, .030}, {.120, .036}, {.040, .052}, {.018, .075}, {.014, .10}, {.014, .77}}, 20);
    Lathe(t, q, {{.050, 1.538}, {.054, 1.545}, {.050, 1.556}, {.020, 1.566}, {.014, 1.580}, {.020, 1.594}, {.017, 1.608}, {0, 1.614}}, 16);
    const bool bare = Gone(item);
    { // itself, or what shows of it
      std::vector<double> us, vs;
      const int around = 24, down = bare ? 20 : 6;
      const double low = bare ? .745 : 1.36;
      for (int k = 0; k <= around; ++k) us.push_back(-kPi / 2 - 2 * kPi * k / around);
      for (int k = 0; k <= down; ++k) vs.push_back(static_cast<double>(k) / down);
      Drawn(c, q, us, vs, [&](double a, double v) { return OnForm(a, 1.54 + (low - 1.54) * v, 0); }, [&](double, double) { return .95; }, [&](double a, double v) { return plan::P2{a * .15, .8 * v}; });
      if (bare) Disc(c, q.At(0, .745, 0), q.Dir(0, -1, 0), .030, 12);
    }
    if (bare) return;
    const double most = close * std::min(.30, deep / 2 - .014) / std::max(.8, std::cos(turn));
    const Tint one = kStuffs[r.Int(10)], two = kStuffs[r.Int(10)];
    const int what = r.Int(4);
    Sewing g;
    Writer w = Of(Surface::Cloth, one), v = Of(Surface::Cloth, two), l = Of(Surface::Gloss, kHides[r.Int(6)]);
    if (what < 2) { // a dress
      g.dip = what ? .10 : .035;
      g.hem = r.Range(.46, .66);
      g.flare = r.Range(.07, .13);
      g.folds = r.Range(.014, .024);
      g.count = 7 + r.Int(3);
      g.belt = 1.08;
      const Garment d(g, r, most);
      d.Put(w, q, 66, 20);
      if (r.Chance(.7)) { d.Belt(l, q, 1.08, .034, .004); Writer e = Of(Surface::Gloss, kGilt); const V3 at = OnForm(kPi / 2, 1.08, .012); Bar(e, q.On(at.x, at.y, at.z), -.019, -.020, 0, .019, .020, .004, false, 16); }
      if (what == 0) Arms(w, q, r, .34);
    } else if (what == 2) { // a blouse tucked into a skirt
      g.hem = 1.05;
      g.loose = .012;
      g.dip = .07;
      g.free = 1.0;
      const Garment top(g, r, most);
      top.Put(w, q, 32, 11);
      Arms(w, q, r, r.Chance(.5) ? .52 : .24);
      Sewing k;
      k.neck = 1.095;
      k.dip = 0;
      k.hem = r.Range(.44, .62);
      k.flare = r.Range(.06, .15);
      k.folds = r.Range(.016, .028);
      k.count = 8 + r.Int(4);
      k.loose = .013;
      const Garment skirt(k, r, most);
      skirt.Put(v, q, 72, 13);
      skirt.Belt(l, q, 1.085, .028, .005);
    } else { // a coat
      g.neck = 1.485;
      g.dip = .02;
      g.hem = r.Range(.50, .70);
      g.loose = .020;
      g.flare = .045;
      g.folds = .010;
      g.count = 5;
      g.open = true;
      const Garment coat(g, r, most);
      coat.Put(w, q, 54, 18);
      Arms(w, q, r, .58, 1.18);
      // its collar turned down, and four buttons
      std::vector<double> us;
      for (int k = 0; k <= 20; ++k) us.push_back(kPi / 2 - .16 - (2 * kPi - .32) * k / 20);
      Drawn(w, q, us, {0, .3, 1}, [&](double a, double d) { const double e = .072 + .010 * d + .040 * d * d; return V3{e * std::cos(a), 1.515 - .070 * d * d + .010 * d, e * .92 * std::sin(a)}; }, [&](double, double d) { return .8 + .2 * d; }, [&](double a, double d) { return plan::P2{a * .10, d * .08}; });
      Writer h = Of(Surface::Gloss, kInk);
      for (double y : {1.30, 1.17, 1.04, .91}) { const V3 at = coat.At(kPi / 2 + .20, (1.465 - y) / (1.465 - g.hem), .001); Base f = q.On(at.x, at.y, at.z).Tip(kPi / 2); Lathe(h, f, {{.013, -.002}, {.013, .004}, {.009, .005}, {0, .004}}, 10); }
    }
  }
  void Arms(Writer& w, const Base& q, Rng& r, double l, double full = 1) { for (double e : {-1.0, 1.0}) { const double out = r.Range(.205, .235), ahead = r.Range(.0, .035); Sleeve(w, q, {e * .150, 1.418, 0}, {e * out, 1.418 - l, ahead}, .058 * full, .056 * full, .02, r, 12); } }
  void Bag(double x, double y, double z, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    const Tint t = kHides[r.Int(6)];
    const double aim = r.Range(-.5, .5), u = r.Range(.11, .15), h = u * 1.35, most = std::asin(std::min(.5, std::max(0.0, (deep / 2 - .068) / u))), turn = std::max(-most, std::min(most, aim));
    const double hx = u * std::cos(turn) + .05 * std::abs(std::sin(turn)), hz = u * std::abs(std::sin(turn)) + .058 * std::cos(turn);
    x = Across(x, hx, hx);
    z = Back(z, hz, hz);
    const Base q = b.On(x, y, z).Turned(turn);
    Writer w = Of(Surface::Gloss, t), m = Of(Surface::Gloss, kGilt);
    Shaded(b.On(x, y, z), .30, .14);
    Shaped(w, q, -u, u, {{.045, .004}, {.048, .02}, {.040, h * .7}, {.018, h}, {.010, h + .004}});
    Paint(w, Aged(Near(t, .82), s.age));
    Bar(w, q.On(0, h * .72, .034).Tip(-.16), -u * .97, -h * .26, 0, u * .97, h * .26, .006, false, 16);
    Lathe(m, q.On(0, h * .52, .046).Tip(kPi / 2), {{.012, 0}, {.012, .005}, {.007, .008}, {0, .008}}, 10);
    std::vector<V3> way;
    std::vector<double> thick;
    for (int k = 0; k <= 8; ++k) { const double a = kPi * k / 8; way.push_back(q.At(-std::cos(a) * u * .55, h - .01 + std::sin(a) * .11, 0)); thick.push_back(.0055); }
    Winding(w, way, thick, 7);
  }
  void Fashion() {
    Rng r = Own(1);
    const Tint back = kStuffs[r.Int(10)];
    Box(Surface::Plaster, Near(back, 1.3), Surface::WovenCarpet, {.80f, .74f, .62f});
    if (deep > .30) {
      Drape(Blend(back, {.5f, .45f, .38f}, .25));
      const int n = Fits(.78);
      for (int k = 0; k < n; ++k) {
        Rng o = Own(20 + k);
        const double x = Place(k, n) + o.Range(-.05, .05), z = mid + .012, lift = (k + pick) % 3 == 1 ? .12 : 0;
        if (lift > 0) Plinth(x, z, .20, std::min(.17, deep / 2 - .012), lift, kLacquer);
        Form(x, z, lift, 40 + k);
        if (k + 1 < n) { const double at = x + wide / n / 2; if (o.Chance(.55)) Bag(at, s.floor, mid + .03, 60 + k); else if (!Gone(70 + k)) { Rng e = Own(70 + k); const int hide = e.Int(6); Shoes(p, b.On(at, s.floor, mid + .02).Turned(.8), .24, true, Aged(kHides[hide], s.age), .95, e); } }
      }
      return;
    }
    // too shallow for that: they hang from a rail
    Writer m = Of(Surface::Gloss, kGilt);
    const bool flat = deep < .16; // hardly more than a pane before a wall
    const double y = 2.30, z = s.back + (flat ? .035 : std::max(.05, deep * .42));
    Tube(m, b.At(s.x0, y, z), b.At(s.x1, y, z), .012, .012, 10);
    const int n = Fits(.62);
    for (int k = 0; k < n; ++k) {
      if (Gone(40 + k)) continue;
      Rng o = Own(40 + k);
      const Tint t = kStuffs[o.Int(10)];
      const bool dress = o.Chance(.55) && !flat;
      const double l = dress ? o.Range(1.0, 1.2) : o.Range(.66, .76), aside = o.Range(-.04, .04), low = o.Range(.02, .22), tilt = s.age > 1 ? o.Range(-.12, .12) : 0;
      const double half = (dress ? .30 : .285) + std::abs(tilt) * l, x = Across(Place(k, n) + aside, half, half);
      Tube(m, b.At(x, y - low, z), b.At(x, y, z), .0016, .0016, 4);
      Hangs(p, b.On(x, y - low - .062, z - .015).Roll(tilt), dress ? Worn::Dress : o.Chance(.5) ? Worn::Shirt : Worn::Top, l, 1, -std::min(.03, z - s.back - .012), Aged(t, s.age), o);
    }
    for (int k = 0; k < n; ++k) if (k % 2 == 0 && deep > .19) Bag(Place(k, n) + .22, s.floor, mid, 60 + k);
  }

  // ---------------------------------------------------------------- shoes
  void Pair(double x, double y, double z, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    const int hide = r.Int(6);
    const double l = r.Range(.235, .262), room = deep < .31 ? 1.38 : 1.02, side = r.Chance(.7) ? 1 : -1, slip = r.Range(-.08, .08), kicked = s.age > 1 ? r.Range(-.3, .3) * (deep < .31 ? .4 : 1) : 0, turn = side * room + slip + kicked;
    const double c = std::abs(std::cos(turn)), e = std::abs(std::sin(turn)), hx = .112 * c + (l / 2 + .014) * e, hz = .112 * e + (l / 2 + .014) * c;
    x = Across(x, hx, hx);
    z = Back(z, hz, hz);
    Shaded(b.On(x, y, z), .30, .22);
    Shoes(p, b.On(x, y, z).Turned(turn), l, hide != 4, Aged(kHides[hide], s.age), r.Range(.85, 1.1), r);
  }
  void ShoeShop() {
    Rng r = Own(1);
    static const Tint wall[] = {{.62f, .70f, .66f}, {.78f, .66f, .54f}, {.70f, .66f, .74f}, {.76f, .72f, .60f}};
    Box(Surface::Plaster, wall[r.Int(4)], Surface::WovenCarpet, {.62f, .56f, .47f});
    const double out = std::min(.24, deep - .03);
    if (deep > .22) {
      for (int row = 0; row < 3; ++row) {
        const double y = 1.12 + .40 * row;
        Shelf(y, out, Surface::Wood, kPale);
        const int n = Fits(.38);
        for (int k = 0; k < n; ++k) Pair(Place(k, n), y + .001, s.back + out / 2 + .004, 100 + row * 20 + k);
      }
      const int n = Fits(.44);
      for (int k = 0; k < n; ++k) {
        static const double high[] = {.10, .30, .18, .38, .14, .26};
        const double h = high[(k + pick) % 6], half2 = std::min(.14, deep / 2 - .016), x = Place(k, n);
        Plinth(x, mid + .004, .17, half2, h, kLacquer);
        Pair(x, s.floor + h + .001, mid, 160 + k);
        Price(x + .11, s.floor + h + .001, mid + half2 - .02, 180 + k);
      }
    } else for (int k = 0; k < Fits(.9); ++k) Print(Place(k, Fits(.9)), 1.5, .62, .84, pick + k * 5); // no room but for pictures
  }
  /** A picture on card, propped or hung at the back. */
  void Print(double x, double y, double w, double h, int which) {
    Writer c = Of(Surface::Poster, {.96f, .95f, .92f}), m = Of(Surface::Gloss, kLacquer);
    const double tilt = s.age > 1 ? (Hash01(which, 3, 583) - .5) * .12 : 0, half = w / 2 + .02 + (h / 2 + .02) * std::abs(tilt);
    const Base q = b.On(Across(x, half, half), y, s.back + .012).Roll(tilt);
    Bar(m, q, -w / 2 - .02, -h / 2 - .02, -.010, w / 2 + .02, h / 2 + .02, 0, false, 16);
    Cell(c, q.At(0, 0, .0012), q.Dir(w / 2, 0, 0), q.Dir(0, -h / 2, 0), q.z, which % (kPosterCols * kPosterRows), kPosterCols, kPosterRows, .985, .985);
  }

  // ---------------------------------------------------------------- books
  /** Standing, its front towards z, leaning back: x across it, y up from its foot. */
  void Volume(const Base& q, double w, double h, double t, Tint cover, int picture) {
    Writer c = Of(Surface::Gloss, cover), l = Of(Surface::Plaster, {.88f, .82f, .66f});
    const double u = w / 2;
    Bar(c, q, -u, 0, -.0026, u, h, 0, true, 16);
    Bar(c, q, -u, 0, -t, u, h, -t + .0026, true, 32);
    Bar(c, q, -u, 0, -t + .0026, -u + .003, h, -.0026, true, 2 | 16 | 32);
    Bar(l, q, -u + .003, .003, -t + .0026, u - .004, h - .003, -.0026, true, 1 | 16 | 32);
    if (picture >= 0) {
      Writer a = Of(Surface::Poster, {.96f, .95f, .92f});
      ArtOn(a, q.At(0, h * .40, .0008), q.Dir(u * .84, 0, 0), q.Dir(0, -h * .32, 0), q.z, picture);
    }
    Writer g = Of(Surface::Gloss, picture % 3 ? kPot : kGilt);
    Bar(g, q, -u * .72, h * .80, 0, u * .72, h * .835, .0008, false, 16);
    Bar(g, q, -u * .5, h * .87, 0, u * .5, h * .885, .0008, false, 16);
  }
  /** Lying, its spine towards whoever looks, half as deep as `most` at most. Returns how thick it is. */
  double Laid(const Base& q, double most, Rng& r) {
    const double u = r.Range(.090, .125), v = std::min(most, r.Range(.065, .085)), t = r.Range(.016, .042);
    const Tint k = kBindings[r.Int(8)];
    const double gold = r.Range(.3, .7);
    Writer c = Of(Surface::Gloss, k), l = Of(Surface::Plaster, {.88f, .82f, .66f});
    Bar(c, q, -u, 0, -v, u, .0024, v, false, 4);
    Bar(c, q, -u, t - .0024, -v, u, t, v, false);
    Bar(c, q, -u, .0024, v - .003, u, t - .0024, v, false, 4 | 8 | 16);
    Bar(l, q, -u + .003, .0024, -v + .003, u - .003, t - .0024, v - .003, false, 4 | 8 | 32);
    Writer g = Of(Surface::Gloss, kGilt);
    if (t > .02) for (double x : {-u * .84, u * .80}) Bar(g, q, x, .003, v, x + .003, t - .003, v + .0006, true, 1 | 2 | 4 | 8 | 16);
    if (t > .02) Bar(g, q, -u * gold, t * .40, v, u * gold, t * .60, v + .0006, false, 1 | 2 | 4 | 8 | 16);
    return t;
  }
  void Bookshop() {
    Box(Surface::Panelling, {.52f, .36f, .24f}, Surface::Parquet, {.72f, .60f, .46f}, true);
    const double out = std::min(.166, deep - .02);
    for (int row = 0; row < 3 && deep > .12; ++row) { // their fronts towards the way, each new one in a row of its own
      const double y = 1.16 + .40 * row;
      Shelf(y, out, Surface::Wood, kOak, .018);
      { Writer m = Of(Surface::Wood, kOak, 1.05); Bar(m, b, s.x0 + .02, y, s.back + out - .008, s.x1 - .02, y + .016, s.back + out, false, 4 | 1 | 2); }
      const int n = Fits(.235);
      Rng o = Own(30 + row);
      int same = 0;
      double w = .16, h = .22;
      Tint k = kBindings[0];
      int picture = 0;
      for (int i = 0; i < n; ++i) {
        if (same-- <= 0) { same = 1 + o.Int(3); w = o.Range(.135, .175); h = o.Range(.20, .265); k = kBindings[o.Int(8)]; picture = o.Int(24); }
        const double t = o.Range(.018, .034), slip = o.Range(-.008, .008);
        if (Gone(200 + row * 40 + i)) continue;
        const double fall = s.age > 1 && Hash01(s.look % 997u, i + row * 40, 584) < .3 ? .22 : 0;
        Volume(b.On(Across(Place(i, n) + slip, w / 2 + h * fall, w / 2), y + .001, s.back + out - .012).Tip(-.20).Roll(fall), w, h, t, k, picture < 16 ? picture : -1);
      }
    }
    if (deep < .2) return;
    const int n = Fits(.42);
    for (int k = 0; k < n; ++k) { // piles below
      Rng o = Own(300 + k);
      const double aside = o.Range(-.05, .05), ahead = o.Range(-.02, .02), h = (k + pick) % 3 == 0 ? .16 : 0, half = std::min(.13, deep / 2 - .008);
      const double x = Across(Place(k, n) + aside, .17, .17), z = Back(mid + ahead, half, half);
      if (h > 0) Plinth(x, z, .17, half, h, kLacquer);
      double y = s.floor + h + .001;
      Shaded(b.On(x, y, z), .30, .22);
      const int most = 4 + o.Int(11), count = s.age == 0 ? most : std::max(0, static_cast<int>(most * (s.age == 1 ? .9 : s.age == 2 ? .5 : .3)));
      for (int i = 0; i < count; ++i) { const double turn = o.Range(-.16, .16), dx = o.Range(-.012, .012); y += Laid(b.On(x + dx, y, z).Turned(turn), half - .024, o) + .0004; }
      if (count > 2 && o.Chance(.5)) { const double w = o.Range(.14, .17), hh = o.Range(.20, .24); const int picture = o.Int(12), kind = o.Int(8); Volume(b.On(x, y, z + .03).Tip(-.24), w, hh, .026, kBindings[kind], picture); }
      else if (count > 0) Price(x, y, z + .03, 320 + k);
    }
  }

  // ---------------------------------------------------------------- toys
  void Bear(double x, double y, double z, double l, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    static const Tint fur[] = {{.60f, .40f, .23f}, {.78f, .66f, .46f}, {.36f, .23f, .15f}, {.70f, .66f, .60f}};
    const Tint t = fur[r.Int(4)], bow = kStuffs[r.Int(8)];
    const double turn = r.Range(-.4, .4), lean = s.age > 1 ? r.Range(-.3, .3) : r.Range(-.05, .05);
    x = Across(x, l * (.36 + .7 * std::abs(lean)), l * (.36 + .7 * std::abs(lean)));
    z = Back(z, l * .24, l * .42);
    const Base q = b.On(x, y, z).Turned(turn).Roll(lean);
    Writer w = Of(Surface::Cloth, t), k = Of(Surface::Cloth, Blend(t, {.92f, .82f, .66f}, .55)), i = Of(Surface::Gloss, {.03f, .025f, .02f}), c = Of(Surface::Cloth, bow);
    Shaded(b.On(x, y, z), l * .8, l * .7);
    Egg(w, q.On(0, l * .26, 0), l * .19, l * .25, l * .165, 16, 11);
    Egg(k, q.On(0, l * .25, l * .035), l * .135, l * .19, l * .145, 14, 9);
    const double nod = r.Range(-.05, .15), side = r.Range(-.12, .12);
    const Base h = q.On(0, l * .62, l * .02).Tip(nod).Roll(side);
    Egg(w, h, l * .185, l * .165, l * .160, 16, 11);
    Egg(k, h.On(0, -l * .035, l * .125), l * .080, l * .062, l * .075, 12, 8);
    Egg(i, h.On(0, -l * .012, l * .196), l * .026, l * .019, l * .014, 8, 6);
    for (double e : {-1.0, 1.0}) {
      Egg(i, h.On(e * l * .068, l * .035, l * .143), l * .015, l * .017, l * .012, 8, 6);
      Egg(w, h.On(e * l * .140, l * .130, -l * .01), l * .062, l * .062, l * .030, 11, 8);
      Egg(k, h.On(e * l * .140, l * .128, l * .012), l * .040, l * .040, l * .018, 9, 6);
      Egg(w, q.On(e * l * .205, l * .33, l * .045).Roll(e * .45).Tip(-.55), l * .062, l * .160, l * .060, 11, 9); // an arm
      Egg(w, q.On(e * l * .125, l * .075, l * .19).Turned(-e * .28).Tip(kPi / 2), l * .076, l * .175, l * .074, 11, 9); // a leg
      Egg(k, q.On(e * (l * .125 + l * .043), l * .078, l * .350).Turned(-e * .28), l * .058, l * .068, l * .014, 11, 7);
      Egg(c, q.On(e * l * .062, l * .475, l * .150).Roll(e * .25), l * .055, l * .034, l * .018, 10, 6); // its bow
    }
    Egg(c, q.On(0, l * .475, l * .160), l * .018, l * .020, l * .016, 8, 6);
  }
  void Wheel(double x, double y, double z, double r0, Tint t) {
    Writer w = Of(Surface::Gloss, t), m = Of(Surface::Gloss, kGilt);
    Lathe(w, b.On(x, y, z).Tip(kPi / 2), {{r0 * .9, -.012}, {r0, -.009}, {r0, .001}, {r0 * .9, .004}, {r0 * .5, .002}, {0, .002}}, 20);
    Lathe(m, b.On(x, y, z).Tip(kPi / 2), {{r0 * .22, 0}, {r0 * .22, .008}, {0, .009}}, 10);
  }
  void Train(double x0, double y, double z, int item) {
    Rng r = Own(item);
    const int paint = r.Int(3), cars = std::max(1, std::min(3, static_cast<int>((wide - .5) / .55)));
    static const Tint coat[] = {{.16f, .34f, .24f}, {.52f, .12f, .10f}, {.15f, .24f, .42f}};
    Writer t = Of(Surface::Wood, kPale, .9), w = Of(Surface::Gloss, coat[paint]), k = Of(Surface::Gloss, kInk), g = Of(Surface::Gloss, kGilt), c = Of(Surface::Gloss, {.80f, .66f, .34f});
    const double end = x0 + .34 + cars * .27;
    for (double e : {-1.0, 1.0}) Bar(t, b, x0 - .05, y, z + e * .045 - .008, end, y + .010, z + e * .045 + .008, false); // its track
    for (double x = x0; x < end - .03; x += .085) Bar(t, b, x, y, z - .075, x + .024, y + .006, z + .075, true);
    if (Gone(item)) return;
    const double f = y + .010, half = .050;
    // the engine: boiler, cab, chimney, dome
    Bar(w, b, x0, f + .030, z - half, x0 + .25, f + .052, z + half, false, 0);
    const Base h = b.On(x0 + .165, f + .095, z).Roll(-kPi / 2);
    Lathe(w, h, {{0, -.075}, {.040, -.075}, {.043, -.070}, {.043, .070}}, 24);
    Lathe(k, h, {{.043, .070}, {.043, .082}, {.036, .086}, {0, .086}}, 24);
    Hoop(g, h, .043, .0022, 22, 6);
    Bar(w, b, x0 + .002, f + .052, z - half, x0 + .092, f + .168, z + half, false, 4);
    Bar(k, b, x0 - .010, f + .168, z - half - .010, x0 + .104, f + .178, z + half + .010, false, 0);
    for (double e : {-1.0, 1.0}) Bar(c, b, x0 + .022, f + .112, z + e * (half + .0005) - .0005, x0 + .070, f + .152, z + e * (half + .0005) + .0005, false, 4 | 8 | 1 | 2 | (e > 0 ? 16 : 32));
    Lathe(k, b.On(x0 + .222, f + .132, z), {{.013, 0}, {.012, .030}, {.020, .056}, {.022, .062}, {.018, .062}, {.012, .040}, {0, .040}}, 16);
    Lathe(g, b.On(x0 + .150, f + .134, z), {{.017, 0}, {.016, .016}, {.009, .025}, {0, .027}}, 14);
    for (double x : {.045, .125, .205}) for (double e : {-1.0, 1.0}) if (e > 0) Wheel(x0 + x, f + .026, z + half + .008, .026, kInk);
    for (int i = 0; i < cars; ++i) {
      const double a = x0 + .285 + i * .27;
      const Tint own = kStuffs[r.Int(8)];
      const int load = r.Int(3);
      Writer q = Of(Surface::Gloss, own);
      Bar(k, b, a - .040, f + .036, z - .004, a, f + .044, z + .004, false, 0);
      Bar(q, b, a, f + .030, z - half, a + .225, f + .042, z + half, false, 0);
      for (double e : {-1.0, 1.0}) Bar(q, b, a, f + .042, e < 0 ? z - half : z + half - .006, a + .225, f + .090, e < 0 ? z - half + .006 : z + half, false, 4);
      for (double e : {0.0, .219}) Bar(q, b, a + e, f + .042, z - half + .006, a + e + .006, f + .090, z + half - .006, true, 4 | 16 | 32);
      if (load == 0) { Writer o = Of(Surface::Timber, {.70f, .52f, .34f}); for (int j = 0; j < 3; ++j) Tube(o, b.At(a + .012, f + .058 + (j == 1 ? .026 : 0), z - .026 + .026 * j), b.At(a + .213, f + .058 + (j == 1 ? .026 : 0), z - .026 + .026 * j), .015, .015, 12); }
      else for (int j = 0; j < 5; ++j) { Writer o = Of(Surface::Gloss, kStuffs[(j * 3 + pick) % 8]); if (load == 1) Ball(o, b.At(a + .028 + .042 * j, f + .078, z + (j % 2 ? .016 : -.014)), .024, 14, 9); else Soft(o, b.On(a + .030 + .041 * j, f + .042, z + (j % 2 ? .012 : -.010)).Turned(.3 * j), -.018, 0, -.018, .018, .052, .018, .003); }
      for (double x : {.045, .180}) Wheel(a + x, f + .024, z + half + .008, .024, kInk);
    }
  }
  void Blocks(double x, double y, double z, int item) {
    Rng r = Own(item);
    constexpr double a = .058;
    int n = 4;
    for (int row = 0; row < 4; ++row, --n) for (int i = 0; i < n; ++i) {
      const int paint = r.Int(8);
      const double turn = r.Range(-.10, .10), dx = r.Range(-.003, .003);
      if (s.age > 1 && row > 0) continue;
      Writer w = Of(Surface::Gloss, kStuffs[paint], 1.15);
      Soft(w, b.On(x + (i - (n - 1) / 2.0) * (a + .006) + dx, y + row * a, z).Turned(turn), -a / 2, .0004, -a / 2, a / 2, a, a / 2, .003);
    }
  }
  void Toy(double x, double y, double z, int item) { // a ball, a top, a drum, or a house
    if (Gone(item)) return;
    Rng r = Own(item);
    const int what = r.Int(4), one = r.Int(8), two = (one + 1 + r.Int(6)) % 8;
    Writer w = Of(Surface::Gloss, kStuffs[one], 1.1), v = Of(Surface::Gloss, kStuffs[two], 1.1), g = Of(Surface::Gloss, kGilt);
    const double room = std::min(.10, deep * .27), look = r.Range(-.3, .3) * std::min(1.0, std::max(0.0, (deep - .16) / .14)); // of a house
    const double hx = what == 0 ? .106 : what == 1 ? .155 : what == 2 ? .138 : .15 * std::cos(look) + (room + .022) * std::abs(std::sin(look)), hz = what < 3 ? .106 : .15 * std::abs(std::sin(look)) + (room + .022) * std::cos(look);
    x = Across(x, hx, hx);
    z = Back(z, hz, hz);
    Shaded(b.On(x, y, z), .22, .22);
    if (what == 0) {
      const double q = r.Range(.075, .105), lean = r.Range(-.6, .6);
      const Base c = b.On(x, y + q, z).Roll(lean);
      std::vector<Ring> low, band, high;
      for (int k = 0; k <= 8; ++k) { const double t = -kPi / 2 + (kPi / 2 - .22) * k / 8; low.push_back({k ? q * std::cos(t) : 0, q * std::sin(t)}); high.insert(high.begin(), {k ? q * std::cos(t) : 0, -q * std::sin(t)}); }
      for (int k = 0; k <= 4; ++k) { const double t = -.22 + .11 * k; band.push_back({q * std::cos(t), q * std::sin(t)}); }
      Lathe(w, c, low, 28); Lathe(w, c, high, 28); Lathe(v, c, band, 28);
    } else if (what == 1) {
      const Base c = b.On(x, y + .004, z).Roll(.30);
      Lathe(g, c, {{0, 0}, {.004, .004}, {.007, .024}}, 10);
      Lathe(w, c, {{.007, .024}, {.050, .046}, {.090, .078}, {.094, .090}}, 28);
      Lathe(v, c, {{.094, .090}, {.084, .104}, {.046, .124}, {.014, .134}}, 28);
      Lathe(g, c, {{.007, .134}, {.006, .172}, {.013, .178}, {.013, .188}, {0, .194}}, 12);
    } else if (what == 2) {
      const Base c = b.On(x, y, z);
      Writer skin = Of(Surface::Plaster, {.92f, .88f, .78f});
      Lathe(w, c, {{.098, .012}, {.098, .128}}, 28);
      for (double h : {0.0, .124}) Lathe(v, c, {{.102, h}, {.104, h + .003}, {.104, h + .013}, {.100, h + .016}, {.095, h + .014}}, 28);
      Disc(skin, c.At(0, .1365, 0), {0, 1, 0}, .097, 28);
      for (int k = 0; k < 12; ++k) { const double a0 = 2 * kPi * k / 12, a1 = a0 + kPi / 12; Tube(g, c.At(.1005 * std::cos(a0), .016, .1005 * std::sin(a0)), c.At(.1005 * std::cos(a1), .124, .1005 * std::sin(a1)), .0016, .0016, 5); Tube(g, c.At(.1005 * std::cos(a1), .124, .1005 * std::sin(a1)), c.At(.1005 * std::cos(a1 + kPi / 12), .016, .1005 * std::sin(a1 + kPi / 12)), .0016, .0016, 5); }
      Writer t = Of(Surface::Wood, kPale);
      for (double e : {-1.0, 1.0}) { const V3 a = c.At(-.06, .143, e * .02 + .01), d = c.At(.13, .150, e * .035 + .01); Tube(t, a, d, .0042, .0042, 8); Ball(t, a, .0085, 10, 7); }
    } else {
      const Base c = b.On(x, y, z).Turned(look);
      const double q = room;
      Writer roof = Of(Surface::Gloss, {.44f, .17f, .12f}), pane = Of(Surface::HoleDark, kWhite), t = Of(Surface::Gloss, kLacquer);
      Bar(w, c, -.13, 0, -q, .13, .22, q, false);
      for (double e : {-1.0, 1.0}) { const Base f = c.On(0, .322, 0); Sheet(roof, {f.At(-.15, 0, 0), f.At(.15, 0, 0), f.At(.15, -.118, e * (q + .022)), f.At(-.15, -.118, e * (q + .022))}); }
      for (double e : {-1.0, 1.0}) { const V3 k0 = c.At(e * .13, .22, -q), k1 = c.At(e * .13, .22, q), k2 = c.At(e * .13, .318, 0), n = c.Dir(e, 0, 0); w.Push(k0, n, 0, 0); w.Push(k1, n, 2 * q, 0); w.Push(k2, n, q, -.1); w.Push(k2, n, q, -.1); w.Close(k0, k1, k2, n); }
      for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) { const double wx = -.075 + .15 * i, wy = .035 + .10 * j; if (i == 0 && j == 0) continue; Bar(t, c, wx - .030, wy - .004, q, wx + .030, wy + .062, q + .003, false, 16); Bar(pane, c, wx - .024, wy + .002, q + .003, wx + .024, wy + .056, q + .0036, false, 63 & ~32); Bar(t, c, wx - .0016, wy + .002, q + .0036, wx + .0016, wy + .056, q + .0052, true, 16); }
      Bar(v, c, -.100, 0, q, -.050, .092, q + .004, true, 4 | 16);
    }
  }
  void Toyshop() {
    Rng r = Own(1);
    static const Tint wall[] = {{.40f, .55f, .66f}, {.74f, .60f, .36f}, {.52f, .62f, .46f}};
    Box(Surface::Plaster, wall[r.Int(3)], Surface::Wood, kPale);
    const double out = std::min(.24, deep - .03);
    if (deep < .20) { for (int k = 0; k < Fits(.9); ++k) Print(Place(k, Fits(.9)), 1.5, .62, .84, pick + 3 + k * 5); return; }
    for (int row = 0; row < 2; ++row) {
      const double y = 1.30 + .50 * row;
      Shelf(y, out, Surface::Gloss, kLacquer);
      const int n = Fits(.42);
      for (int k = 0; k < n; ++k) { const double x = Place(k, n), z = s.back + out / 2; if ((k + row) % 3 == 1) Bear(x, y + .001, z - .02, .27, 400 + row * 20 + k); else Toy(x, y + .001, z, 400 + row * 20 + k); }
    }
    if (deep > .44) Train(s.x0 + .16, s.floor + .001, s.glass - .13, 460);
    const int n = Fits(.62);
    for (int k = 0; k < n; ++k) {
      const double x = Place(k, n), z = s.back + std::min(.13, deep * .32);
      if (k % 2 == 0) { Plinth(x, z, .19, std::min(.12, deep * .29), .30, kLacquer); if (deep > .3) Bear(x, s.floor + .301, z - .03, .36, 470 + k); else Toy(x, s.floor + .301, z, 470 + k); }
      else Blocks(x, s.floor + .001, z, 470 + k);
    }
  }

  // ---------------------------------------------------------------- cakes
  void Stand(double x, double y, double z, double high, double r0) {
    Writer w = Of(Surface::Gloss, kPot);
    Shaded(b.On(x, y, z), r0 * 1.3, r0 * 1.3);
    Lathe(w, b.On(x, y, z), {{r0 * .55, 0}, {r0 * .56, .006}, {r0 * .20, .020}, {.013, high * .4}, {.012, high * .7}, {r0 * .24, high - .014}, {r0 * .96, high - .008}, {r0, high - .002}, {r0 * .985, high + .006}, {r0 * .95, high}, {0, high}}, 32);
  }
  void Cake(double x, double y, double z, double r0, int item) {
    if (Gone(item) || s.age > 1) { // what was left of it by then
      if (s.age == 2 && Gone(item) == false) { Writer w = Of(Surface::Cloth, {.16f, .15f, .10f}); Egg(w, b.On(x, y + .010, z), r0 * .7, .016, r0 * .6, 14, 6); }
      return;
    }
    Rng r = Own(item);
    static const Tint icing[] = {{.92f, .86f, .74f}, {.30f, .16f, .09f}, {.88f, .62f, .60f}, {.80f, .68f, .34f}, {.72f, .80f, .66f}};
    const int one = r.Int(5), two = (one + 1 + r.Int(4)) % 5, tiers = r.Chance(.25) ? 2 : 1, n = 10 + r.Int(5);
    double at = y, q = r0;
    for (int k = 0; k < tiers; ++k) {
      const double h = r.Range(.075, .10) * (k ? .8 : 1);
      Writer w = Of(Surface::Gloss, icing[one]), d = Of(Surface::Gloss, icing[two]), c = Of(Surface::Gloss, {.62f, .06f, .07f});
      const Base f = b.On(x, at, z);
      Lathe(w, f, {{q, 0}, {q, h * .30}, {q, h - .012}, {q - .004, h - .003}, {q - .014, h}, {0, h}}, 36);
      Lathe(d, f, {{q + .0004, h * .42}, {q + .004, h * .45}, {q + .004, h * .55}, {q + .0004, h * .58}}, 36);
      for (int i = 0; i < n; ++i) { // piped round its foot and its top
        const double a = 2 * kPi * i / n, a2 = a + kPi / n;
        Lathe(d, f.On((q - .016) * std::cos(a), h, (q - .016) * std::sin(a)), {{.0125, 0}, {.013, .005}, {.008, .012}, {0, .019}}, 9);
        Egg(d, f.On((q + .003) * std::cos(a2), .008, (q + .003) * std::sin(a2)), .013, .009, .013, 9, 6);
        if (k == tiers - 1 && i % 2 == 0) Ball(c, f.At((q - .016) * std::cos(a), h + .024, (q - .016) * std::sin(a)), .0095, 10, 7);
      }
      at += h;
      q *= .66;
    }
  }
  void Loaf(double x, double y, double z, double room, int item) {
    if (Gone(item) || s.age > 1) return;
    Rng r = Own(item);
    const int make = static_cast<int>(static_cast<unsigned>(item) % 3);
    const double turn = r.Range(-.15, .15), brown = r.Range(.85, 1.15);
    const Base q = b.On(x, y, z).Turned(turn);
    Writer w = Of(Surface::Plaster, {.62f, .38f, .17f}, brown), c = Of(Surface::Plaster, {.86f, .70f, .44f}), f = Of(Surface::Plaster, {.74f, .52f, .28f}, brown);
    Shaded(b.On(x, y, z), .30, .16);
    if (make == 0) { // long, cut across
      const double u = r.Range(.115, .15);
      Egg(w, q.On(0, .040, 0), u, .046, .058, 22, 10);
      for (int k = -1; k <= 1; ++k) Egg(c, q.On(k * u * .48, .0795, 0).Turned(.5), .011, .0065, .036, 10, 5); // where it burst open in the oven
    } else if (make == 1) { // round, with a cross, dusted
      const double u = std::min(r.Range(.095, .115), room / 2 - .01);
      Egg(f, q.On(0, .052, 0), u, .062, u, 24, 11);
      for (double a : {.4, .4 + kPi / 2}) Egg(c, q.On(0, .1085, 0).Turned(a), .058, .0075, .010, 14, 5);
    } else { // a tin loaf, and rolls before it
      Shaped(w, q, -.105, .105, {{.040, 0}, {.044, .055}, {.050, .085}, {.040, .108}, {.018, .118}, {.002, .120}});
      for (int k = 0; k < 3; ++k) { const double dx = r.Range(-.006, .006); if (room > .19) Egg(k % 2 ? w : f, q.On(-.074 + .074 * k + dx, .022, .082), .034, .025, .030, 14, 7); }
    }
  }
  void Bakery() {
    Rng r = Own(1);
    static const Tint wall[] = {{.92f, .92f, .86f}, {.74f, .82f, .78f}, {.92f, .84f, .74f}};
    Box(Surface::Tile, wall[r.Int(3)], Surface::Terrazzo, {.86f, .82f, .74f});
    const double out = std::min(.246, deep - .03);
    for (int row = 0; row < 2 && deep > .2; ++row) {
      const double y = 1.34 + .42 * row;
      Shelf(y, out, Surface::Wood, kPale);
      const int n = Fits(.36);
      for (int k = 0; k < n; ++k) Loaf(Place(k, n), y + .001, s.back + out / 2, out, 500 + row * 20 + k);
    }
    if (deep < .2) { for (int k = 0; k < Fits(.9); ++k) Print(Place(k, Fits(.9)), 1.5, .62, .84, pick + 7 + k * 5); return; }
    const int n = Fits(.40);
    for (int k = 0; k < n; ++k) {
      static const double high[] = {.16, .34, .22, .44, .12, .28};
      const double h = high[(k + pick) % 6], x = Place(k, n), q = std::min(.135, deep / 2 - .02), z = Back(mid + (k % 2 ? .012 : -.008), q + .016, q + .016);
      Stand(x, s.floor + .001, z, h, q + .014);
      Cake(x, s.floor + h + .002, z, q - .012, 540 + k);
      if (k + 1 < n) Price(x + wide / n / 2, s.floor + .001, s.glass - .07, 560 + k);
    }
  }

  // ---------------------------------------------------------------- crockery
  void Kettle(const Base& q, double l, Tint t, bool tea) {
    Writer w = Of(Surface::Gloss, t), k = Of(Surface::Gloss, tea ? t : kInk);
    Lathe(w, q, {{l * .40, 0}, {l * .42, .006}, {l * .56, l * .16}, {l * .60, l * .34}, {l * .54, l * .54}, {l * .36, l * .70}, {l * .33, l * .73}}, 28);
    Lathe(w, q, {{l * .35, l * .73}, {l * .33, l * .765}, {l * .12, l * .84}, {l * .045, l * .86}, {l * .05, l * .90}, {l * .075, l * .94}, {l * .05, l * .985}, {0, l * .99}}, 24);
    Winding(w, {q.At(l * .50, l * .24, 0), q.At(l * .70, l * .32, 0), q.At(l * .80, l * .50, 0), q.At(l * .92, l * .66, 0), q.At(l * .985, l * .69, 0)}, {l * .115, l * .095, l * .068, l * .050, l * .046}, 12);
    std::vector<V3> way;
    std::vector<double> thick;
    for (int i = 0; i <= 8; ++i) {
      const double a = tea ? -1.15 + 2.3 * i / 8 : kPi * i / 8;
      way.push_back(tea ? q.At(-l * .50 - std::cos(a) * l * .28, l * .38 + std::sin(a) * l * .25, 0) : q.At(std::cos(a) * l * .42, l * .66 + std::sin(a) * l * .48, 0));
      thick.push_back(l * (tea ? .042 : .036));
    }
    Winding(k, way, thick, 9);
  }
  void Cup(const Base& q, Tint t) {
    Writer w = Of(Surface::Gloss, t);
    Lathe(w, q, {{.032, 0}, {.034, .003}, {.066, .012}, {.076, .018}, {.074, .021}, {.034, .008}, {0, .007}}, 26);
    const Base c = q.On(0, .008, 0);
    Lathe(w, c, {{.018, 0}, {.020, .004}, {.032, .022}, {.038, .046}, {.040, .060}, {.0375, .060}, {.030, .024}, {0, .010}}, 24);
    std::vector<V3> way;
    std::vector<double> thick;
    for (int i = 0; i <= 6; ++i) { const double a = -1.25 + 2.5 * i / 6; way.push_back(c.At(.036 + std::cos(a) * .019, .034 + std::sin(a) * .018, 0)); thick.push_back(.0036); }
    Winding(w, way, thick, 7);
  }
  void Dish(const Base& q, double r0, Tint t, Tint rim) { // y out of it
    Writer w = Of(Surface::Gloss, t), e = Of(Surface::Gloss, rim);
    Lathe(w, q, {{r0 * .50, 0}, {r0 * .56, .003}, {r0 * .90, .012}, {r0, .019}, {r0 * .985, .0215}, {r0 * .93, .0195}}, 32);
    Lathe(e, q, {{r0 * .93, .0195}, {r0 * .84, .0165}}, 32);
    Lathe(w, q, {{r0 * .84, .0165}, {r0 * .62, .0085}, {r0 * .52, .0070}, {0, .0070}}, 32);
  }
  void China() {
    Rng r = Own(1);
    static const Tint rims[] = {{.14f, .26f, .46f}, {.52f, .16f, .14f}, {.20f, .38f, .28f}, {.66f, .48f, .16f}};
    const Tint rim = rims[r.Int(4)], ware = r.Chance(.6) ? kPot : Tint{.70f, .78f, .74f};
    Box(Surface::Wood, Near(kOak, 1.15), Surface::Cloth, {.86f, .83f, .74f}, true);
    const double out = std::min(.226, deep - .03);
    if (deep < .16) { for (int k = 0; k < Fits(.9); ++k) Print(Place(k, Fits(.9)), 1.5, .62, .84, pick + 1 + k * 5); return; }
    for (int row = 0; row < 3; ++row) {
      const double y = 1.02 + .42 * row;
      Shelf(y, out, Surface::Wood, kOak);
      const int n = Fits(.27);
      for (int k = 0; k < n; ++k) {
        const double x = Place(k, n);
        const int item = 600 + row * 30 + k;
        if (Gone(item)) continue;
        Rng o = Own(item);
        const double big = o.Range(.098, .118);
        const Tint shade = o.Chance(.8) ? ware : Near(rim, 1.3);
        const bool plate = (k + row) % 2 == 0;
        if (plate) Dish(b.On(x, y + big * .98 + .001, s.back + .045).Tip(kPi / 2 - .18), big, shade, rim); // propped against the back
        else if (row == 1 && deep > .24) { Shaded(b.On(x, y, s.back + out / 2), .22, .16); Kettle(b.On(Across(x, .13, .167), y + .001, s.back + out / 2).Turned(o.Range(-.5, .5)), .16, shade, true); }
        else { const int cups = o.Chance(.5) ? 2 : 1; for (int i = 0; i < cups; ++i) Cup(b.On(x, y + .001 + i * .062, s.back + out * .55).Turned(o.Range(-.9, .3)), i ? Near(shade, .97) : shade); }
      }
    }
    // the largest pieces below, and spoons on a string
    const int n = Fits(.40);
    for (int k = 0; k < n; ++k) {
      if (Gone(700 + k)) continue;
      Rng o = Own(700 + k);
      static const Tint enamel[] = {{.12f, .28f, .50f}, {.60f, .14f, .10f}, {.16f, .36f, .30f}, {.88f, .84f, .74f}, {.72f, .54f, .18f}};
      const double aside = o.Range(-.03, .03), l = std::min(deep * .72, o.Range(.20, .25)), turn = o.Range(-.6, .6), wide0 = std::min(.125, deep / 2 - .008);
      const Tint t = enamel[o.Int(5)];
      const bool bowls = k % 3 == 1, tea = !bowls && o.Chance(.35);
      const double x = Across(Place(k, n) + aside, bowls ? wide0 : l * (tea ? .82 : .62), bowls ? wide0 : l * 1.04), z = bowls ? Back(mid + .005, wide0, wide0) : Back(mid + .005, l * .62, l * .62);
      if (bowls) { // in one another
        const Base q = b.On(x, s.floor + .001, z);
        Shaded(q, .26, .24);
        for (int i = 0; i < 4; ++i) { Writer w = Of(Surface::Gloss, i % 2 ? t : ware); const double u = wide0 - .012 * i, y = .020 * i; Lathe(w, q.On(0, y, 0), {{u * .42, 0}, {u * .46, .004}, {u * .80, .035}, {u, .082}, {u * .97, .083}, {u * .76, .040}, {0, .016}}, 32); }
      } else { Shaded(b.On(x, s.floor, z), .30, .24); Kettle(b.On(x, s.floor + .001, z).Turned(turn), l, t, tea); }
    }
  }

  // ---------------------------------------------------------------- records
  void Recordshop() {
    Box(Surface::Panels, {.40f, .22f, .16f}, Surface::WovenCarpet, {.34f, .24f, .20f});
    const double out = std::min(.12, deep - .02);
    constexpr double a = .315;
    for (int row = 0; row < 3 && deep > .10; ++row) {
      const double y = row == 0 ? .74 : row == 1 ? 1.24 : 1.74;
      Shelf(y, out, Surface::Wood, kOak, .016);
      { Writer m = Of(Surface::Wood, kOak, 1.05); Bar(m, b, s.x0 + .02, y, s.back + out - .008, s.x1 - .02, y + .022, s.back + out, false, 4 | 1 | 2); }
      const int n = Fits(.41);
      for (int k = 0; k < n; ++k) {
        const int item = 800 + row * 20 + k;
        if (Gone(item)) continue;
        Rng o = Own(item);
        const int paint = o.Int(10), picture = o.Int(12);
        const double tilt = s.age > 1 ? o.Range(-.10, .10) : o.Range(-.008, .008), half = a / 2 + a * std::abs(tilt), x = Across(Place(k, n), half, half), dx = o.Range(.02, .09);
        const Base q = b.On(x, y + .001, s.back + out - .016).Tip(-.17).Roll(tilt);
        if (o.Chance(.35) && x + dx + .184 + .16 * std::abs(tilt) < s.x1 - .004) { // the disc half out of it
          Writer v = Of(Surface::Gloss, {.022f, .021f, .022f}), l = Of(Surface::Gloss, kStuffs[(paint + 3) % 10]);
          const Base d = q.On(dx + .03, a / 2, -.004).Tip(kPi / 2);
          Lathe(v, d, {{.151, 0}, {.152, .0008}, {.151, .0016}, {.052, .0014}}, 44);
          Lathe(l, d, {{.052, .0014}, {.050, .0019}, {.0035, .0019}}, 24);
        }
        Writer w = Of(Surface::Gloss, kStuffs[paint], 1.1), c = Of(Surface::Poster, {.96f, .95f, .92f});
        Bar(w, q, -a / 2, 0, 0, a / 2, a, .0038, false, 0);
        if (o.Chance(.75)) ArtOn(c, q.At(0, a / 2, .0046), q.Dir(a / 2 - .006, 0, 0), q.Dir(0, -a / 2 + .006, 0), q.z, picture);
        else { Writer g = Of(Surface::Gloss, kStuffs[(paint + 4) % 10]); Lathe(g, q.On(0, a * .46, .0038).Tip(kPi / 2), {{.100, 0}, {.100, .0008}, {.060, .0008}}, 36); Bar(g, q, -.12, a * .90, .0038, .12, a * .925, .0046, false, 16); }
      }
    }
    if (deep < .34 || Gone(880)) return;
    // what plays them
    const double x = xm + (s.look % 2 ? .25 : -.25) * wide;
    const Base q = b.On(x, s.floor + .001, mid);
    Writer w = Of(Surface::Wood, kOak), m = Of(Surface::Gloss, kChrome), k = Of(Surface::Gloss, {.022f, .021f, .022f}), l = Of(Surface::Gloss, kStuffs[s.look % 8]);
    Shaded(q, .48, .36);
    Soft(w, q, -.21, .012, -.155, .21, .105, .155, .006);
    for (double e : {-1.0, 1.0}) for (double f : {-1.0, 1.0}) Lathe(k, q.On(e * .18, 0, f * .125), {{.014, 0}, {.014, .013}}, 12);
    Lathe(m, q.On(-.045, .105, 0), {{.140, 0}, {.142, .004}, {.142, .014}, {.136, .017}}, 44);
    Lathe(k, q.On(-.045, .105, 0), {{.150, .0172}, {.151, .0180}, {.150, .0188}, {.052, .0186}}, 44);
    Lathe(l, q.On(-.045, .105, 0), {{.052, .0186}, {.050, .0192}, {.004, .0192}}, 24);
    Lathe(m, q.On(.160, .105, -.105), {{.020, 0}, {.020, .022}, {.012, .030}, {0, .031}}, 18);
    Winding(m, {q.At(.160, .131, -.105), q.At(.158, .132, .02), q.At(.120, .130, .075), q.At(.075, .127, .090)}, {.0042, .0042, .0042, .0040}, 8);
    Bar(k, q.On(.068, .121, .093).Turned(.32), -.014, 0, -.007, .014, .012, .007, false, 0);
    for (int i = 0; i < 2; ++i) Lathe(m, q.On(.15, .105, .07 + .045 * i), {{.012, 0}, {.012, .010}, {0, .011}}, 14);
  }

  // ---------------------------------------------------------------- a room for somebody
  void TableLamp(double x, double y, double z, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    static const Tint glaze[] = {{.16f, .34f, .33f}, {.56f, .24f, .13f}, {.84f, .80f, .70f}, {.24f, .26f, .16f}};
    const double h = r.Range(.22, .30), q = std::min(.135, deep / 2 - .03), lean = s.age > 1 ? r.Range(-.12, .12) : 0;
    const Tint t = glaze[r.Int(4)], cloth = r.Chance(.6) ? Tint{.88f, .80f, .62f} : Tint{.66f, .36f, .22f};
    Writer w = Of(Surface::Gloss, t), g = Of(Surface::Gloss, kGilt), c = Of(Surface::Cloth, cloth);
    const Base f = b.On(x, y, z), o = f.On(0, h, 0).Roll(lean);
    Shaded(f, .24, .20);
    Lathe(g, f, {{.062, 0}, {.062, .010}, {.040, .016}}, 24);
    Lathe(w, f, {{.036, .014}, {.068, h * .26}, {.084, h * .46}, {.070, h * .68}, {.030, h * .88}, {.024, h * .95}}, 28);
    Tube(g, f.At(0, h * .94, 0), f.At(0, h + .16, 0), .006, .006, 8);
    Lathe(c, o, {{q, -.012}, {q * .62, .165}}, 40);
    Lathe(c, o, {{q * .60, .165}, {q * .98, -.012}}, 40); // its lining
    Hoop(g, o.On(0, -.012, 0), q * .995, .0022, 40, 5);
    Hoop(g, o.On(0, .165, 0), q * .615, .0022, 32, 5);
  }
  void Clock(double x, double y, double q, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    const int make = r.Int(4), hour = r.Int(12);
    const double minute = r.Range(0, 60);
    static const Tint rims[] = {{.44f, .27f, .14f}, {.62f, .48f, .20f}, {.10f, .10f, .10f}, {.62f, .16f, .10f}};
    const Base f = b.On(x, y, s.back + .002).Tip(kPi / 2); // y out of the wall
    Writer w = Of(make == 0 ? Surface::Wood : Surface::Gloss, rims[make]), c = Of(Surface::Plaster, {.94f, .91f, .82f}), k = Of(Surface::Gloss, kInk);
    Lathe(w, f, {{q, 0}, {q * 1.02, .010}, {q * .98, .034}, {q * .90, .040}, {q * .86, .034}, {q * .86, .014}}, 40);
    Lathe(c, f, {{q * .865, .014}, {0, .014}}, 40);
    const Base d = b.On(x, y, s.back + .0162);
    for (int i = 0; i < 12; ++i) Bar(k, d.Roll(-kPi / 6 * i), -q * (i % 3 ? .010 : .020), q * .70, 0, q * (i % 3 ? .010 : .020), q * .81, .0008, true, 16);
    Bar(k, d.Roll(-kPi / 6 * (hour + minute / 60)), -q * .028, -q * .10, .003, q * .028, q * .46, .0045, true, 0);
    Bar(k, d.Roll(-kPi / 30 * minute), -q * .018, -q * .12, .006, q * .018, q * .70, .0072, true, 0);
    Lathe(k, f.On(0, .014, 0), {{q * .05, 0}, {q * .05, .009}, {0, .010}}, 14);
  }
  void Stool(double x, double y, double z, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    const double q = std::min(.165, deep / 2 - .02), h = .44, a0 = r.Range(0, 1.5);
    const Tint t = r.Chance(.5) ? kOak : Near(kStuffs[r.Int(8)], 1.1);
    Writer w = Of(r.Chance(.5) ? Surface::Wood : Surface::Gloss, t);
    Shaded(b.On(x, y, z), .32, .30);
    Lathe(w, b.On(x, y + h - .035, z), {{q * .80, 0}, {q * .97, .006}, {q, .018}, {q * .97, .030}, {q * .88, .035}, {q * .5, .031}, {0, .029}}, 36);
    for (int k = 0; k < 4; ++k) { const double a = a0 + kPi / 2 * k, c = std::cos(a), e = std::sin(a); Tube(w, b.At(x + c * q * .92, y, z + e * q * .92), b.At(x + c * q * .60, y + h - .034, z + e * q * .60), .010, .015, 10); }
    for (int k = 0; k < 4; ++k) { const double a = a0 + kPi / 2 * k, e = a + kPi / 2, t0 = q * .79; Tube(w, b.At(x + std::cos(a) * t0, y + .17, z + std::sin(a) * t0), b.At(x + std::cos(e) * t0, y + .17, z + std::sin(e) * t0), .007, .007, 8); }
  }
  void Vase(double x, double y, double z, int item) {
    if (Gone(item)) return;
    Rng r = Own(item);
    static const Tint glaze[] = {{.62f, .30f, .16f}, {.20f, .30f, .34f}, {.80f, .74f, .60f}, {.30f, .34f, .20f}, {.46f, .14f, .14f}};
    const double h = r.Range(.16, .28), q = h * r.Range(.22, .34);
    Writer w = Of(Surface::Gloss, glaze[r.Int(5)]), t = Of(Surface::Wood, {.40f, .28f, .17f});
    Shaded(b.On(x, y, z), q * 2.4, q * 2.4);
    Lathe(w, b.On(x, y, z), {{q * .52, 0}, {q * .60, .006}, {q * .96, h * .32}, {q, h * .48}, {q * .74, h * .74}, {q * .38, h * .90}, {q * .46, h}, {q * .38, h * .995}, {q * .28, h * .88}}, 30);
    if (r.Chance(.6)) for (int k = 0; k < 7; ++k) { const double a = r.Range(0, 6.28), l = r.Range(.22, .42), out = r.Range(.03, .10), bend = r.Range(-.04, .04); Winding(t, {b.At(x, y + h * .8, z), b.At(x + std::cos(a) * out * .4, y + h + l * .5, z + std::sin(a) * out * .3), b.At(x + std::cos(a) * out + bend, y + h + l, z + std::sin(a) * out * .5)}, {.0022, .0018, .0008}, 5); }
  }
  void Furnished() {
    Rng r = Own(1);
    static const Tint wall[] = {{.72f, .64f, .48f}, {.52f, .58f, .50f}, {.70f, .52f, .44f}, {.48f, .54f, .60f}};
    Box(Surface::Plaster, wall[r.Int(4)], Surface::Parquet, {.78f, .62f, .44f});
    // pictures and clocks behind
    const int n = Fits(.50);
    for (int k = 0; k < n; ++k) {
      Rng o = Own(900 + k);
      const double x = Place(k, n) + o.Range(-.04, .04), y = 1.62 + o.Range(-.10, .22);
      if ((k + pick) % 2 == 0) { const double q = o.Range(.10, .165); Clock(Across(x, q * 1.02, q * 1.02), y, q, 920 + k); }
      else if (!Gone(940 + k)) {
        static const int cells[] = {kSheetPlant, kSheetMap, kSheetPhoto, kSheetGroup, kSheetPostcard};
        const double w = o.Range(.24, .32), h = w * o.Range(1.0, 1.3), tilt = s.age > 1 ? o.Range(-.2, .2) : o.Range(-.015, .015);
        const Tint wood = o.Chance(.5) ? kOak : kGilt;
        const double half = w / 2 + .034 + (h / 2 + .034) * std::abs(tilt);
        FramedSheet(p, b.On(Across(x, half, half), y, s.back + .001).Roll(tilt), cells[o.Int(5)], w, h, Aged(wood, s.age));
      }
    }
    if (deep < .2) return;
    // a long low cupboard with lamps on it, and stools
    const double half2 = std::min(.15, deep / 2 - .02), z = mid - .008, x0 = s.x0 + .12, x1 = std::min(s.x1 - .12, x0 + std::max(1.0, wide * .56)), h = .46;
    Writer w = Of(Surface::Wood, kOak), g = Of(Surface::Gloss, kGilt);
    Shaded(b.On((x0 + x1) / 2, s.floor, z), x1 - x0 + .1, half2 * 2 + .06);
    Bar(w, b, x0, s.floor + .10, z - half2, x1, s.floor + h - .022, z + half2 - .012, false, 8);
    Soft(w, b, x0 - .015, s.floor + h - .022, z - half2 - .004, x1 + .015, s.floor + h, z + half2 + .006, .005);
    for (double x : {x0 + .05, x1 - .05}) for (double e : {-1.0, 1.0}) Tube(w, b.At(x, s.floor, z + e * (half2 - .035)), b.At(x, s.floor + .10, z + e * (half2 - .045)), .011, .017, 10);
    const int doors = std::max(2, static_cast<int>(std::lround((x1 - x0) / .44)));
    for (int k = 0; k < doors; ++k) {
      const double a = x0 + .012 + (x1 - x0 - .024) * k / doors, c = x0 + .012 + (x1 - x0 - .024) * (k + 1) / doors;
      Paint(w, Aged(kOak, s.age), .92 + .16 * Hash01(k, s.look % 997u, 585));
      Bar(w, b, a + .003, s.floor + .113, z + half2 - .012, c - .003, s.floor + h - .032, z + half2, false, 16);
      Lathe(g, b.On(k % 2 ? a + .045 : c - .045, s.floor + h - .10, z + half2).Tip(kPi / 2), {{.007, 0}, {.007, .010}, {.013, .016}, {.010, .025}, {0, .027}}, 12);
    }
    const int on = std::max(2, static_cast<int>(std::lround((x1 - x0) / .38)));
    for (int k = 0; k < on; ++k) { const double x = x0 + (x1 - x0) * (k + .5) / on; if (k % 3 == 0) TableLamp(x, s.floor + h + .001, z, 960 + k); else Vase(x, s.floor + h + .001, z, 960 + k); }
    const int stools = std::max(0, static_cast<int>((s.x1 - x1 - .10) / .42));
    for (int k = 0; k < stools; ++k) { const double x = x1 + .10 + (s.x1 - x1 - .14) * (k + .5) / stools; Stool(x, s.floor + .001, mid, 980 + k); if (k % 2 == 1) Vase(x, s.floor + .443, mid, 990 + k); }
  }
};

} // namespace

Wares WaresOf(int name) {
  // TANSY, OTHER BREAD, MOTH & MILK, HALF PAST, PLUM LINE, SOFT SHOES, NEARLY NEW, THE BUTTON TREE, LAMP & LATHE, SALT WINDOW, ODD SOCKS, QUIET TOYS,
  // PARASOL, BLUE KETTLE, MR. PENNY, HERON, ELEVEN CHAIRS, LITTLE THUNDER, VELVET HOUR, CORNER MOON, SEVEN SPOONS, GOOD MORNING, TOMORROW'S, WREN RECORDS
  static const Wares all[mall::kNames] = {Wares::Fashion, Wares::Cakes, Wares::Fashion, Wares::Room, Wares::Fashion, Wares::Shoes, Wares::Crockery, Wares::Fashion, Wares::Room, Wares::Crockery, Wares::Shoes, Wares::Toys,
                                          Wares::Fashion, Wares::Crockery, Wares::Books, Wares::Shoes, Wares::Room, Wares::Toys, Wares::Fashion, Wares::Books, Wares::Crockery, Wares::Cakes, Wares::Books, Wares::Records};
  return all[((name % mall::kNames) + mall::kNames) % mall::kNames];
}

void FillWindow(Piece& p, const Vitrine& s, Wares what) {
  Show o(p, s);
  switch (what) {
    case Wares::Fashion: o.Fashion(); break;
    case Wares::Shoes: o.ShoeShop(); break;
    case Wares::Room: o.Furnished(); break;
    case Wares::Books: o.Bookshop(); break;
    case Wares::Toys: o.Toyshop(); break;
    case Wares::Cakes: o.Bakery(); break;
    case Wares::Crockery: o.China(); break;
    default: o.Recordshop(); break;
  }
}

void ShopDoor(Piece& p, const Vitrine& s, double x0, double x1, double high) {
  const Base& b = s.b;
  Rng r(Hash(s.look, 3, 586));
  const double z0 = .050, z1 = .094, stile = .085, foot = .26, lock = .98;
  Writer m = W(p, Surface::Gloss), g = W(p, Surface::Gloss), c = W(p, Surface::Cloth), k = W(p, Surface::HoleDark);
  Paint(m, s.frame);
  for (int e = 0; e < 2; ++e) Bar(m, b, e ? x1 - stile : x0, .012, z0, e ? x1 : x0 + stile, high, z1, true, 0);
  Bar(m, b, x0 + stile, .012, z0, x1 - stile, foot, z1, false, 1 | 2);
  Bar(m, b, x0 + stile, high - .10, z0, x1 - stile, high, z1, false, 1 | 2);
  Panel(m, b.On((x0 + x1) / 2, (foot + .012) / 2 + .006, z1), (x1 - x0) / 2 - stile - .03, foot / 2 - .055, .006);
  Paint(g, Aged(kGilt, s.age));
  Bar(g, b, x0 + stile + .02, .030, z1, x1 - stile - .02, .040, z1 + .002, false, 16);
  // what one sees through it: a blind down to a hand's breadth, and the dark below that
  const double low = foot + (s.age > 1 ? r.Range(.1, .9) : r.Range(.10, .22)), slant = s.age > 1 ? r.Range(-.05, .05) : 0;
  Face(k, {b.At(x0 + stile, foot, .004), b.At(x1 - stile, foot, .004), b.At(x1 - stile, high - .10, .004), b.At(x0 + stile, high - .10, .004)}, b.z, {x0, -foot, x1, -foot, x1, -high, x0, -high}, {1, 1, 1, 1});
  static const Tint blinds[] = {{.86f, .80f, .64f}, {.42f, .50f, .40f}, {.80f, .74f, .66f}, {.36f, .42f, .50f}};
  Paint(c, Aged(blinds[r.Int(4)], s.age));
  const double u0 = x0 + stile + .012, u1 = x1 - stile - .012, d = slant * (u1 - u0);
  { // a little fuller in its middle than at its hem and its roller
    constexpr int rows = 6;
    for (int j = 0; j <= rows; ++j) for (int i = 0; i < 2; ++i) {
      const double t = static_cast<double>(j) / rows, y = high - .10 + (low - high + .10) * t + (i ? d : -d) / 2 * t, z = .024 + .006 * std::sin(kPi * t);
      c.Push(b.At(i ? u1 : u0, y, z), b.Dir(0, -.05 * std::cos(kPi * t), 1), i ? u1 : u0, -y, static_cast<float>(.92 + .08 * std::sin(kPi * t)));
    }
    c.Net(2, rows + 1);
  }
  const Base hem = b.On((u0 + u1) / 2, low, .024).Roll(std::atan2(d, u1 - u0));
  Bar(c, hem, (u0 - u1) / 2, -.012, -.004, (u1 - u0) / 2, .012, .006, false, 0);
  Tube(c, hem.At(0, -.010, .002), hem.At(0, -.075, .002), .0014, .0014, 5);
  Hoop(g, hem.On(0, -.086, .002).Tip(kPi / 2), .011, .0018, 14, 5);
  Glazing(p, b, x0 + stile, foot, x1 - stile, high - .10, (z0 + z1) / 2, false);
  // on the glass: when they were open; and a card on a string
  Leaflet(p, b.On((x0 + x1) / 2 + .09, 1.60, (z0 + z1) / 2 - .004), kSheetHours, .24, Aged(kWhite, s.age));
  // a bar to pull, on the side where it opens
  const double side = r.Chance(.5) ? 1 : -1, hx = side > 0 ? x1 - stile / 2 : x0 + stile / 2;
  Paint(g, Aged(kGilt, s.age));
  Winding(g, {b.At(hx, lock - .14, z1), b.At(hx, lock - .14, z1 + .034), b.At(hx, lock - .12, z1 + .044), b.At(hx, lock + .12, z1 + .044), b.At(hx, lock + .14, z1 + .034), b.At(hx, lock + .14, z1)}, {.009, .009, .009, .009, .009, .009}, 10);
  for (double e : {-1.0, 1.0}) Lathe(g, b.On(hx, lock + e * .14, z1).Tip(kPi / 2), {{.018, 0}, {.018, .003}, {.010, .006}}, 16);
  Lathe(g, b.On(hx, lock - .24, z1).Tip(kPi / 2), {{.014, 0}, {.014, .005}, {.006, .007}, {0, .005}}, 14); // the lock
}

} // namespace parts
} // namespace mesh
} // namespace yr
