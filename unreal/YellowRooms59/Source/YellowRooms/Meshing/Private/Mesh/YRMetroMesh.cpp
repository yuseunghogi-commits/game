#include "Mesh/YRMetroMesh.h"

#include "YRDressing.h"
#include "YRFurniture.h"
#include "YRPlantRoom.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace metro;
using plan::P2;

namespace {

glow::V3 G(V3 v) { return {v.x, v.y, v.z}; }
glow::V3 Tone(Tint t, double k = 1) { return {t.r * k, t.g * k, t.b * k}; }
constexpr glow::V3 kWhiteLight{1.0, .98, .90}, kColdLight{.90, 1.0, .96}, kAmber{1.0, .62, .28};

Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }

struct Hole { double x0, x1, y0, y1; };
/** All of a flat wall at z = `z` in a frame but for its holes, seen from the side of `n` (1 or -1). */
void Pane(Writer& w, const Base& b, double z, double n, double x0, double x1, double y0, double y1, const std::vector<Hole>& holes = {}) {
  if (x1 - x0 < 1e-6 || y1 - y0 < 1e-6) return;
  std::vector<double> ys{y0, y1};
  for (const Hole& h : holes) for (double y : {h.y0, h.y1}) if (y > y0 + 1e-6 && y < y1 - 1e-6) ys.push_back(y);
  std::sort(ys.begin(), ys.end());
  const float one[4] = {1, 1, 1, 1};
  const auto rect = [&](double a, double c, double e, double f) {
    if (c - a < 1e-6) return;
    const V3 q[4] = {b.At(a, e, z), b.At(c, e, z), b.At(c, f, z), b.At(a, f, z)};
    const double o = b.off;
    Face(w, q, b.Dir(0, 0, n), {a + o, -e, c + o, -e, c + o, -f, a + o, -f}, one);
  };
  for (size_t k = 0; k + 1 < ys.size(); ++k) {
    const double e = ys[k], f = ys[k + 1];
    if (f - e < 1e-6) continue;
    std::vector<Hole> cut;
    for (const Hole& h : holes) if (h.y0 < e + 1e-6 && h.y1 > f - 1e-6 && h.x1 > x0 && h.x0 < x1) cut.push_back(h);
    std::sort(cut.begin(), cut.end(), [](const Hole& p, const Hole& q) { return p.x0 < q.x0; });
    double at = x0;
    for (const Hole& h : cut) { rect(at, std::min(x1, h.x0), e, f); at = std::max(at, h.x1); }
    rect(at, x1, e, f);
  }
}
/** The four sides of a hole through something from z0 to z1, seen from inside the hole. `sides`: 1 left, 2 right, 4 foot, 8 head. */
void Reveal(Writer& w, const Base& b, const Hole& h, double z0, double z1, int sides = 15) {
  const float one[4] = {1, 1, 1, 1};
  const auto face = [&](V3 p, V3 q, V3 n, double l) {
    const V3 c[4] = {b.At(p.x, p.y, z0), b.At(q.x, q.y, z0), b.At(q.x, q.y, z1), b.At(p.x, p.y, z1)};
    Face(w, c, b.Dir(n.x, n.y, n.z), {0, z0, l, z0, l, z1, 0, z1}, one);
  };
  if (sides & 1) face({h.x0, h.y0, 0}, {h.x0, h.y1, 0}, {1, 0, 0}, h.y1 - h.y0);
  if (sides & 2) face({h.x1, h.y0, 0}, {h.x1, h.y1, 0}, {-1, 0, 0}, h.y1 - h.y0);
  if (sides & 4) face({h.x0, h.y0, 0}, {h.x1, h.y0, 0}, {0, 1, 0}, h.x1 - h.x0);
  if (sides & 8) face({h.x0, h.y1, 0}, {h.x1, h.y1, 0}, {0, -1, 0}, h.x1 - h.x0);
}
void Level4(Writer& w, const Base& b, double x0, double z0, double x1, double z1, double y, bool up) {
  const V3 q[4] = {b.At(x0, y, z0), b.At(x1, y, z0), b.At(x1, y, z1), b.At(x0, y, z1)};
  Face(w, q, b.Dir(0, up ? 1 : -1, 0), {x0, z0, x1, z0, x1, z1, x0, z1}, {1, 1, 1, 1});
}

// ==================================================================================================== the train

const Tint kCream{.80f, .78f, .68f}, kLid{.86f, .85f, .79f}, kSteel{.52f, .53f, .52f};
constexpr double kSill = .98, kHead = 1.80; // the windows
constexpr double kStripAt[4][2] = {{.9, 3.5}, {3.8, 6.35}, {6.65, 9.2}, {9.5, 12.1}};

const Tint kCloths[kSeatCloths] = {{.13f, .30f, .30f}, {.34f, .13f, .11f}, {.18f, .22f, .34f}, {.30f, .25f, .12f}};
struct Coach { Tint cloth, body, band; int left = 0; bool deadLamp = false; };
int ClothOf(const Level& L, int car) {
  Rng all(Hash(L.seed, 7, 1202));
  const int own = all.Int(kSeatCloths), other = (own + 1 + all.Int(kSeatCloths - 1)) % kSeatCloths;
  return car % 5 == 3 ? other : own; // a car from another train
}
Coach CoachOf(const Level& L, int car) {
  Rng r(Hash(L.seed, static_cast<uint32_t>(car), 1201));
  static const Tint bands[] = {{.12f, .32f, .30f}, {.42f, .10f, .08f}, {.12f, .20f, .38f}, {.50f, .33f, .08f}};
  Coach c;
  c.cloth = kCloths[ClothOf(L, car)];
  c.body = {.70f, .69f, .62f};
  c.band = bands[ClothOf(L, 0)];
  c.left = car;
  c.deadLamp = r.Chance(.4);
  return c;
}

/** What somebody has left behind: something else in every car. */
void LeftBehind(Piece& p, int car, Rng& r) {
  const double m = kCarLong / 2;
  const double side = car % 2 ? 1 : -1, z = side * (kCarHalf - kSeatDeep / 2);
  const double seat = kSeatHigh + .012;
  const Base on = Standing(m + r.Range(-1.6, 1.6), z, side > 0 ? 0 : kPi).On(0, seat, 0); // on the long seat
  const double along = r.Range(-1.4, 1.4), aslant = r.Range(-.5, .5);
  const Base under = Standing(m + along, side * .55, aslant);
  switch (car % 14) {
    case 0: Leaflet(p, Lying(on.o.x, seat + .002, z, r.Range(-.4, .4)), kSheetSpread, .52); break;
    case 1: Umbrellas(p, Standing(kEndDeep + .28, side * (kCarHalf - .20), 0), r); break;
    case 2: Suitcase(p, Standing(m + .5, side * .62, side > 0 ? kPi : 0), {.30f, .19f, .12f}, r); break;
    case 3: Boots(p, Standing(m - .9, side * .66, side > 0 ? kPi : 0), {.20f, .13f, .09f}); break;
    case 4: { Writer w = Of(p, Surface::Gloss, {.62f, .10f, .07f}); Ball(w, {m + 1.1, .11, side * .4}, .11, 14, 9); break; }
    case 5: Folded(p, on, .44, .34, .10, {.44f, .40f, .30f}); break;
    case 6: Bottles(p, Standing(m + 1.9, side * .66, 0), 2, r); break;
    case 7: { Writer w = Of(p, Surface::Cloth, {.09f, .08f, .08f}); Soft(w, on.Turned(.1), -.36, 0, -.11, .36, .12, .11, .04); Soft(w, on.Turned(.1), .30, .01, -.06, .52, .09, .06, .03); break; } // a violin's case
    case 8: Carton(p, on.On(0, 0, -.13), .30, .24, .22, r); break;
    case 9: for (int k = 0; k < 5; ++k) { const double x = m + r.Range(-3.6, 3.6), q = r.Range(-.7, .7), t = r.Range(0, 6); Leaflet(p, Lying(x, .004, q, t), k % 2 ? kSheetNews : kSheetCrumpled, 0, {.80f, .77f, .68f}); } break;
    case 10: Broom(p, Standing(kCarLong - kEndDeep - .16, side * (kCarHalf - .14), 0), {.45f, .34f, .20f}); break; // a cane
    case 11: { Writer w = Of(p, Surface::Cloth, {.24f, .26f, .32f}); Soft(w, on.Turned(-.2), -.28, 0, -.2, .28, .07, .2, .03); Soft(w, on.Turned(.3), -.12, .06, -.14, .24, .12, .1, .03); break; } // a coat
    case 12: PaperPile(p, on.On(0, 0, -.1), .10, r); break;
    default: { Writer w = Of(p, Surface::Gloss, {.80f, .80f, .74f}); Lathe(w, on, {{0, 0}, {.032, 0}, {.041, .10}, {.043, .103}, {.040, .10}, {.030, .012}}, 14); break; } // a cup
  }
  (void)under;
}

/** The holes in a car's side: windows, and the doors on the side of +z. */
std::vector<Hole> SideHoles(bool doors) {
  const double m = kCarLong / 2;
  std::vector<Hole> h;
  for (double s : {-1.0, 1.0}) {
    h.push_back({m + s * 1.17 - 1.08, m + s * 1.17 + 1.08, kSill, kHead});
    h.push_back({m + s * 5.0 - .86, m + s * 5.0 + .86, kSill, kHead});
    if (doors) h.push_back({m + s * kDoorAt - kDoorHalf, m + s * kDoorAt + kDoorHalf, 0, kDoorTop});
    else for (double e : {-1.0, 1.0}) h.push_back({m + s * kDoorAt + e * .35 - .23, m + s * kDoorAt + e * .35 + .23, kSill, kHead});
  }
  return h;
}

} // namespace

Piece BuildCar(const Level& L, int car, int look) {
  Piece p;
  const Coach c = CoachOf(L, car);
  Rng r(Hash(L.seed, static_cast<uint32_t>(car), 1203));
  const bool dim = look & kDim;
  constexpr double l = kCarLong, m = l / 2, a = kCarHalf, b = kCarHalf + kSkin, out = .34; // the bellows take up the ends of the body
  Base o;
  o.off = car * 3.1;
  Writer cream = Of(p, Surface::Gloss, kCream), lid = Of(p, Surface::Gloss, kLid), steel = Of(p, Surface::Metal, kSteel), black = Of(p, Surface::CarTrim, {.07f, .07f, .07f});
  // ---- floor and ceiling
  Writer floor = Of(p, Surface::Terrazzo, {.33f, .34f, .31f});
  Level4(floor, o, 0, -a, l, a, 0, true);
  for (double s : {-1.0, 1.0}) { Writer w = Of(p, Surface::Metal, {.40f, .40f, .38f}); Bar(w, o, m + s * kDoorAt - kDoorHalf, 0, a - .10, m + s * kDoorAt + kDoorHalf, .006, b, false, 4 | 16); }
  Level4(lid, o, 0, -a, l, a, kCarHigh, false);
  for (int k = 0; k < 4; ++k) for (double z : {-kStrapOut, kStrapOut}) {
    const bool dead = c.deadLamp && k == car % 4 && z > 0;
    Bar(lid, o, kStripAt[k][0] - .05, kCarHigh - .035, z - .12, kStripAt[k][1] + .05, kCarHigh, z + .12, false, 8);
    Writer t = W(p, Surface::TubeLens);
    t.r = dim || dead ? .012f : 1.f;
    Bar(t, o, kStripAt[k][0], kCarHigh - .045, z - .085, kStripAt[k][1], kCarHigh - .03, z + .085, false, 8);
  }
  Bar(steel, o, .5, kCarHigh - .02, -.10, l - .5, kCarHigh, .10, false, 8); // a duct down the middle
  for (double x = .9; x < l - .8; x += 1.0) Bar(black, o, x, kCarHigh - .024, -.07, x + .55, kCarHigh - .018, .07, false, 8);
  // ---- the sides, inside and outside
  for (double s : {-1.0, 1.0}) {
    const std::vector<Hole> holes = SideHoles(s > 0);
    Base q = o;
    if (s > 0) { q.z = {0, 0, 1}; }
    Writer dado = Of(p, Surface::Gloss, {.62f, .62f, .53f});
    Pane(dado, q, s * a, -s, 0, l, 0, .52, holes);
    Pane(cream, q, s * a, -s, 0, l, .52, kCarHigh, holes);
    Writer skin = Of(p, Surface::CarPaint, c.body), band = Of(p, Surface::CarPaint, c.band);
    Pane(skin, q, s * b, s, out, l - out, -.22, .62, holes);
    Pane(band, q, s * b, s, out, l - out, .62, .86, holes);
    Pane(skin, q, s * b, s, out, l - out, .86, kRoof - .32, holes);
    for (const Hole& h : holes) {
      const bool door = h.y0 < .01;
      Reveal(door ? steel : black, o, h, s > 0 ? a : -b, s > 0 ? b : -a, door ? 11 : 15);
      if (door) continue;
      // a frame of rubber inside, and dirt in the corners of the glass that nobody sees otherwise
      Bar(black, o, h.x0 - .03, h.y0 - .03, std::min(s * a, s * (a - .012)), h.x1 + .03, h.y0, std::max(s * a, s * (a - .012)), false, 0);
      Bar(black, o, h.x0 - .03, h.y1, std::min(s * a, s * (a - .012)), h.x1 + .03, h.y1 + .03, std::max(s * a, s * (a - .012)), false, 0);
      for (double x : {h.x0 - .03, h.x1}) Bar(black, o, x, h.y0, std::min(s * a, s * (a - .012)), x + .03, h.y1, std::max(s * a, s * (a - .012)), true, 4 | 8);
      Glazing(p, o, h.x0, h.y0, h.x1, h.y1, s * (a + .06));
      if (h.x1 - h.x0 > 1) Bar(steel, o, h.x0, h.y1 - .22, s * (a + .06) - .008, h.x1, h.y1 - .20, s * (a + .06) + .008, false, 0); // the part of it that tilts
    }
    // the doors that stay shut: a joint down the middle, a step at the edges
    if (s < 0) for (double e : {-1.0, 1.0}) {
      const double x = m + e * kDoorAt;
      Bar(black, o, x - .008, .01, -a, x + .008, kDoorTop, -a + .008, true, 4 | 8);
      for (double t : {-1.0, 1.0}) Bar(steel, o, x + t * (kDoorHalf + .02) - .02, 0, -a, x + t * (kDoorHalf + .02) + .02, kDoorTop + .03, -a + .02, true, 4 | 8);
      Bar(steel, o, x - kDoorHalf, kDoorTop, -a, x + kDoorHalf, kDoorTop + .03, -a + .02, false, 0);
    } else for (double e : {-1.0, 1.0}) {
      const double x = m + e * kDoorAt;
      for (double t : {-1.0, 1.0}) Bar(steel, o, x + t * (kDoorHalf + .02) - .02, 0, a - .02, x + t * (kDoorHalf + .02) + .02, kDoorTop + .03, a, true, 4 | 8);
      Bar(steel, o, x - kDoorHalf - .04, kDoorTop, a - .02, x + kDoorHalf + .04, kDoorTop + .03, a, false, 0);
    }
    // over the doors: a line with as many stops as there are cars, and no name at any of them
    for (double e : {-1.0, 1.0}) {
      const double x = m + e * kDoorAt, z = s * (a - .014), y = 2.10;
      Base f = o.On(x, y, z);
      if (s > 0) { f.x = {-1, 0, 0}; f.z = {0, 0, -1}; }
      Writer w = Of(p, Surface::Gloss, {.88f, .87f, .82f}), ln = Of(p, Surface::Gloss, c.band), rim = Of(p, Surface::Gloss, {.10f, .10f, .10f});
      Bar(w, f, -.92, -.075, -.013, .92, .075, 0, false, 16);
      Bar(ln, f, -.80, -.008, 0, .80, .008, .003, false, 16);
      for (int k = 0; k < kCars; ++k) { const double u = -.78 + k * 1.56 / (kCars - 1); Disc(rim, f.At(u, 0, .005), f.z, .021, 12); if (k != car) Disc(w, f.At(u, 0, .007), f.z, .013, 12); }
      // the lamps for when all others are out
      Writer box = Of(p, Surface::Gloss, {.30f, .30f, .28f}), glow = W(p, Surface::WarmTube);
      glow.r = dim ? 1.f : .015f;
      Bar(box, f, 1.02, -.06, -.013, 1.30, .06, .045, false, 16);
      Bar(glow, f, 1.04, -.045, .045, 1.28, .045, .05, false, 16);
    }
    // frames for what used to be shown there
    for (double x : {m - 1.75, m - .6, m + .6, m + 1.75, m - 5.0, m + 5.0}) {
      Base f = o.On(x, 2.02, s * (a - .01));
      if (s > 0) { f.x = {-1, 0, 0}; f.z = {0, 0, -1}; }
      f = f.Tip(.16);
      const double w2 = std::fabs(x - m) > 3 ? .72 : .52;
      Bar(steel, f, -w2, -.125, -.03, w2, .125, .012, false, 16);
      static const Tint sheets[] = {{.80f, .79f, .72f}, {.62f, .70f, .70f}, {.78f, .70f, .52f}, {.70f, .56f, .50f}, {.84f, .84f, .80f}};
      Writer sh = Of(p, Surface::Plaster, sheets[r.Int(5)]);
      if (!r.Chance(.25)) Bar(sh, f, -w2 + .02, -.105, .012, w2 - .02, .105, .014, false, 16);
    }
    // ---- seats
    const auto seat = [&](double x0, double x1) {
      const double z0 = s * (a - kSeatDeep), zb = s * (a - .02), lo = std::min(z0, zb), hi = std::max(z0, zb);
      Writer cl = Of(p, Surface::Cloth, c.cloth), kick = Of(p, Surface::Metal, {.36f, .36f, .34f});
      Bar(kick, o, x0, .10, std::min(s * (a - .40), zb), x1, kSeatHigh - .09, std::max(s * (a - .40), zb), false, 0);
      const int n = std::max(1, static_cast<int>(std::lround((x1 - x0) / .52)));
      for (int k = 0; k < n; ++k) {
        const double u0 = x0 + (x1 - x0) * k / n + .006, u1 = x0 + (x1 - x0) * (k + 1) / n - .006;
        Paint(cl, c.cloth, r.Range(.88, 1.08));
        Soft(cl, o, u0, kSeatHigh - .09, lo, u1, kSeatHigh + .01, hi, .025);
        Soft(cl, o, u0, kSeatHigh + .06, std::min(s * (a - .10), zb), u1, .93, std::max(s * (a - .10), zb), .025);
      }
    };
    const auto end = [&](double x) { // a screen of steel tube beside the door
      const double z0 = s * (a - .02), z1 = s * (a - kSeatDeep - .02);
      Writer t = Of(p, Surface::Metal, {.62f, .62f, .60f});
      Bar(steel, o, x - .012, .10, std::min(z0, z1), x + .012, .92, std::max(z0, z1), true, 0);
      Tube(t, {x, 0, z1}, {x, kCarHigh, z1}, .017, .017, 10);
      Tube(t, {x, .94, z0}, {x, .94, z1}, .014, .014, 8);
    };
    const double d0 = m - kDoorAt, d1 = m + kDoorAt, h = kDoorHalf + .12;
    seat(kEndDeep + .1, d0 - h); seat(d0 + h, d1 - h); seat(d1 + h, l - kEndDeep - .1);
    for (double x : {d0 - h + .02, d0 + h - .02, d1 - h + .02, d1 + h - .02}) end(x);
    // the rail the straps hang from
    Writer t = Of(p, Surface::Metal, {.62f, .62f, .60f});
    Tube(t, {kEndDeep + .06, kStrapHigh, s * kStrapOut}, {l - kEndDeep - .06, kStrapHigh, s * kStrapOut}, .014, .014, 8);
    for (double x : {kEndDeep + .5, m, l - kEndDeep - .5}) Tube(t, {x, kStrapHigh, s * kStrapOut}, {x, kCarHigh, s * kStrapOut}, .010, .010, 6);
  }
  // ---- the ends, with a way through, and the bellows between two cars
  for (double e : {-1.0, 1.0}) {
    Base q = o; // seen from inside: x across, z into the car
    q.o = {e < 0 ? kEndDeep : l - kEndDeep, 0, 0};
    q.x = {0, 0, e < 0 ? -1.0 : 1.0};
    q.z = {-e, 0, 0};
    const Hole way{-kEndHalf, kEndHalf, 0, kEndTop};
    Pane(cream, q, 0, 1, -a, a, 0, kCarHigh, {way});
    Reveal(steel, q, way, -kEndDeep + out, 0, 11);
    for (double x : {-1.0, 1.0}) Bar(steel, q, x * (kEndHalf + .015) - .015, 0, 0, x * (kEndHalf + .015) + .015, kEndTop + .03, .015, true, 4);
    Bar(steel, q, -kEndHalf, kEndTop, 0, kEndHalf, kEndTop + .03, .015, false, 0);
    Writer rub = Of(p, Surface::CarTrim, {.05f, .05f, .05f});
    for (int k = 0; k < 3; ++k) { // folds of rubber
      const double z0 = -kEndDeep + out * k / 3, z1 = z0 + out / 3, in = kEndHalf + .05, wide = k % 2 ? .05 : .0;
      const Hole f{-in - wide, in + wide, 0, kEndTop + .05 + wide};
      Reveal(rub, q, f, z0, z1, 11);
      Pane(rub, q, z1, -1, -in - .05, in + .05, 0, kEndTop + .10, {{-in, in, 0, kEndTop + .05}});
      Pane(rub, q, z0, 1, -in - .05, in + .05, 0, kEndTop + .10, {{-in, in, 0, kEndTop + .05}});
    }
    Writer plate = Of(p, Surface::Metal, {.36f, .36f, .34f});
    Bar(plate, q, -kEndHalf, 0, -kEndDeep, kEndHalf, .008, .10, false, 4 | 16);
    // outside: the end of the body, and rubber all round between it and the next
    Writer skin = Of(p, Surface::CarPaint, c.body, .8);
    Pane(skin, q, -kEndDeep + out, -1, -b, b, -.22, kRoof - .1, {{-kEndHalf - .25, kEndHalf + .25, -.22, kEndTop + .3}});
    Writer big = Of(p, Surface::CarTrim, {.06f, .06f, .06f});
    for (double x : {-1.0, 1.0}) { const V3 c0[4] = {q.At(x * (b - .12), -.1, -kEndDeep), q.At(x * (b - .12), -.1, -kEndDeep + out), q.At(x * (b - .12), kRoof - .2, -kEndDeep + out), q.At(x * (b - .12), kRoof - .2, -kEndDeep)}; Face(big, c0, q.Dir(x, 0, 0), {0, 0, .3, 0, .3, 2, 0, 2}, {1, 1, 1, 1}); }
    Level4(big, q, -b + .12, -kEndDeep, b - .12, -kEndDeep + out, kRoof - .2, true);
    // where one can stop it all: a box beside the way through, to the right of whoever looks at the end with the doors on their left or right
    const double side = e < 0 ? -1 : 1; // on the side of the doors that open
    const Base box = q.On(side * 1.04, 1.30, 0);
    Writer red = Of(p, Surface::Gloss, {.60f, .07f, .05f}), in = Of(p, Surface::Gloss, {.82f, .80f, .72f});
    Bar(in, box, -.13, -.17, 0, .13, .17, .012, false, 16);
    for (double x : {-1.0, 1.0}) Bar(red, box, x * .12 - .012, -.17, 0, x * .12 + .012, .17, .05, true, 16);
    for (double y : {-1.0, 1.0}) Bar(red, box, -.13, y * .16 - .012, 0, .13, y * .16 + .012, .05, false, 16);
  }
  // ---- roof, and what is under the floor
  Writer top = Of(p, Surface::CarPaint, {.42f, .42f, .39f});
  const double zs[] = {-b, -b + .10, -b + .45, b - .45, b - .10, b}, hs[] = {kRoof - .32, kRoof - .12, kRoof, kRoof, kRoof - .12, kRoof - .32};
  for (int k = 0; k < 5; ++k) {
    const V3 n = Norm(V3{0, zs[k + 1] - zs[k], -(hs[k + 1] - hs[k])});
    const V3 q[4] = {{out, hs[k], zs[k]}, {l - out, hs[k], zs[k]}, {l - out, hs[k + 1], zs[k + 1]}, {out, hs[k + 1], zs[k + 1]}};
    Face(top, q, n, {0, zs[k], l, zs[k], l, zs[k + 1], 0, zs[k + 1]}, {1, 1, 1, 1});
  }
  Writer dark = Of(p, Surface::RustMetal, {.20f, .18f, .16f});
  Bar(dark, o, .5, -.34, -1.2, l - .5, -.22, 1.2, false, 8);
  for (double x : {3.9, 5.6, 7.4}) { const double w = r.Range(.9, 1.3); Bar(dark, o, x, -.80, -1.25, x + w, -.34, 1.25, false, 8); }
  for (double x : {2.0, l - 2.0}) {
    for (double w : {-.85, .85}) for (double s : {-1.0, 1.0}) {
      Base q = o.On(x + w, kBed + .16 + .38, s * .80);
      q.y = {0, 0, s};
      q.z = drift::V3{}.x == 0 ? V3{0, 1, 0} : V3{0, 1, 0};
      q.x = {1, 0, 0};
      Lathe(dark, q, {{0, -.06}, {.38, -.06}, {.38, .05}, {.30, .06}, {.12, .10}, {0, .10}}, 18);
    }
    for (double s : {-1.0, 1.0}) Bar(dark, o, x - 1.2, -.72, s * .98 - .06, x + 1.2, -.52, s * .98 + .06, false, 0);
  }
  LeftBehind(p, car, r);
  return p;
}

void CarLight(const Level& L, int car, int look, glow::Field& out) {
  const glow::V3 cream = Tone(kCream, .85);
  for (int k = -1; k <= 1; ++k) {
    const int n = ((car + k) % kCars + kCars) % kCars;
    const Coach c = CoachOf(L, n);
    const double x0 = k * kCarLong, m = x0 + kCarLong / 2, a = kCarHalf, b = kCarHalf + kSkin;
    const auto box = [&](double x, double z, double x2, double z2, double y, double y2, glow::V3 t) { out.Add(yr::Upright{(x + x2) / 2, (z + z2) / 2, 0, std::fabs(x2 - x) / 2, std::fabs(z2 - z) / 2, y, y2}, t); };
    box(x0, -b, x0 + kCarLong, b, -.2, 0, Tone({.33f, .34f, .31f}, .7));
    box(x0, -b, x0 + kCarLong, b, kCarHigh, kRoof, Tone(kLid, .85));
    for (double s : {-1.0, 1.0}) {
      std::vector<Hole> h = SideHoles(false);
      std::sort(h.begin(), h.end(), [](const Hole& p, const Hole& q) { return p.x0 < q.x0; });
      box(x0, s * a, x0 + kCarLong, s * b, 0, kSill, cream);
      box(x0, s * a, x0 + kCarLong, s * b, kHead, kCarHigh, cream);
      double at = 0;
      for (const Hole& q : h) { box(x0 + at, s * a, x0 + q.x0, s * b, kSill, kHead, cream); at = q.x1; }
      box(x0 + at, s * a, x0 + kCarLong, s * b, kSill, kHead, cream);
      const double d = kDoorAt, w = kDoorHalf + .12;
      for (const auto& q : {std::make_pair(x0 + kEndDeep + .1, m - d - w), std::make_pair(m - d + w, m + d - w), std::make_pair(m + d + w, x0 + kCarLong - kEndDeep - .1)}) {
        box(q.first, s * (a - kSeatDeep), q.second, s * a, .06, kSeatHigh, Tone(c.cloth, .7));
        box(q.first, s * (a - .10), q.second, s * a, kSeatHigh, .92, Tone(c.cloth, .7));
      }
      for (double e : {x0, x0 + kCarLong - kEndDeep}) box(e, s * kEndHalf, e + kEndDeep, s * a, 0, kCarHigh, cream);
    }
    for (double e : {x0, x0 + kCarLong - kEndDeep}) box(e, -kEndHalf, e + kEndDeep, kEndHalf, kEndTop, kCarHigh, cream);
    if (look & kDim) {
      for (double s : {-1.0, 1.0}) for (double e : {-1.0, 1.0}) {
        glow::Source q;
        q.at = {m + e * kDoorAt - s * 1.16, 2.07, s * (a - .09)};
        q.power = kAmber * 74.0;
        q.face = glow::V3{0, -.5, -s * .86};
        q.round = .35;
        q.reach = 7;
        out.lamps.push_back(q);
      }
    } else for (int j = 0; j < 4; ++j) for (double z : {-kStrapOut, kStrapOut}) {
      if (c.deadLamp && j == n % 4 && z > 0) continue;
      glow::Source q;
      q.at = {x0 + (kStripAt[j][0] + kStripAt[j][1]) / 2, kCarHigh - .06, z};
      q.along = {.95, 0, 0};
      q.power = kWhiteLight * 128.0;
      q.round = .35;
      q.reach = 9;
      out.lamps.push_back(q);
    }
  }
  out.Finish();
}

Piece BuildPasser(const Level& L, int kind) {
  Piece p;
  const Coach c = CoachOf(L, kind * 5 + 2);
  constexpr double l = kCarLong, m = l / 2, a = kCarHalf, b = kCarHalf + kSkin, out = .34;
  Base o;
  o.off = kind * 4.7;
  Writer skin = Of(p, Surface::CarPaint, c.body), band = Of(p, Surface::CarPaint, c.band), cream = Of(p, Surface::Gloss, kCream), black = Of(p, Surface::CarTrim, {.07f, .07f, .07f}), floor = Of(p, Surface::Terrazzo, {.33f, .34f, .31f}), lid = Of(p, Surface::Gloss, kLid), cl = Of(p, Surface::Cloth, c.cloth), dark = Of(p, Surface::RustMetal, {.20f, .18f, .16f}), top = Of(p, Surface::CarPaint, {.42f, .42f, .39f});
  for (double s : {-1.0, 1.0}) {
    const std::vector<Hole> holes = SideHoles(false); // its doors stay shut, all of them
    Pane(skin, o, s * b, s, out, l - out, -.22, .62, holes);
    Pane(band, o, s * b, s, out, l - out, .62, .86, holes);
    Pane(skin, o, s * b, s, out, l - out, .86, kRoof - .32, holes);
    Pane(cream, o, s * a, -s, out, l - out, 0, kCarHigh, holes);
    for (const Hole& h : holes) { Reveal(black, o, h, s > 0 ? a : -b, s > 0 ? b : -a); Glazing(p, o, h.x0, h.y0, h.x1, h.y1, s * (a + .06)); }
    for (double e : {-1.0, 1.0}) for (double t : {-kDoorHalf, 0.0, kDoorHalf}) Bar(black, o, m + e * kDoorAt + t - .012, 0, std::min(s * b, s * (b + .004)), m + e * kDoorAt + t + .012, kDoorTop, std::max(s * b, s * (b + .004)), true, 4 | 8);
    Bar(cl, o, kEndDeep, .30, std::min(s * a, s * (a - kSeatDeep)), l - kEndDeep, kSeatHigh, std::max(s * a, s * (a - kSeatDeep)), false, 4);
    Bar(cl, o, kEndDeep, kSeatHigh, std::min(s * a, s * (a - .1)), l - kEndDeep, .92, std::max(s * a, s * (a - .1)), false, 4);
  }
  Level4(floor, o, out, -a, l - out, a, 0, true);
  Level4(lid, o, out, -a, l - out, a, kCarHigh, false);
  Writer t = W(p, Surface::TubeLens);
  for (int k = 0; k < 4; ++k) for (double z : {-kStrapOut, kStrapOut}) Bar(t, o, kStripAt[k][0], kCarHigh - .045, z - .085, kStripAt[k][1], kCarHigh - .03, z + .085, false, 8);
  for (double e : {out, l - out}) { const double n = e < m ? 1 : -1; const V3 q[4] = {{e, 0, -a}, {e, 0, a}, {e, kCarHigh, a}, {e, kCarHigh, -a}}; Face(cream, q, {n, 0, 0}, {0, 0, 2, 0, 2, 2, 0, 2}, {1, 1, 1, 1}); const V3 r[4] = {{e, -.22, -b}, {e, -.22, b}, {e, kRoof - .1, b}, {e, kRoof - .1, -b}}; Face(skin, r, {-n, 0, 0}, {0, 0, 2, 0, 2, 2, 0, 2}, {.6f, .6f, .6f, .6f}); }
  Bar(black, o, 0, -.1, -b + .12, out, kRoof - .2, b - .12, false, 1 | 2);
  Bar(black, o, l - out, -.1, -b + .12, l, kRoof - .2, b - .12, false, 1 | 2);
  Bar(top, o, out, kRoof - .32, -b + .06, l - out, kRoof - .08, b - .06, false, 4);
  Bar(dark, o, .5, -.8, -1.1, l - .5, -.22, 1.1, false, 8);
  // within it is bright, outside there is what the platform's lamps give
  ShineEvenly(p, {30, 29, 26}, 62);
  for (const Surface s : {Surface::Gloss, Surface::Terrazzo, Surface::Cloth}) { Buffer& q = p.surf[static_cast<size_t>(s)]; for (float& v : q.sun) v *= 1.5f; }
  return p;
}

// ==================================================================================================== the tunnel

namespace {

/** The hole a mark makes in the wall of the tunnel. */
struct Recess { double x0 = 0, x1 = 0, y0 = 0, y1 = 0, deep = 0; bool Any() const { return deep > 0; } };
Recess RecessOf(Sight s) {
  switch (s) {
    case Sight::Chair: return {-1.0, 1.0, .5, 2.45, 1.3};
    case Sight::Arch: return {-2.2, 2.2, kBed + .1, 2.35, .16};
    case Sight::Mouth: return {-2.6, 2.6, kBed, 2.85, 9};
    case Sight::Columns: return {-9.6, 9.6, kBed, 2.8, 5.0};
    case Sight::Boards: return {-1.9, 1.9, -.35, 2.15, .8};
    case Sight::Door: return {-.56, .56, 0, 2.08, .18};
    case Sight::Rubble: return {-3.2, 3.2, kBed, 2.2, 2.2};
    default: return {};
  }
}
/** Marks of one piece of the tunnel, and how far each is from the piece's middle. */
struct Bore {
  const Level& L;
  double c0, c1, mid, half;
  bool platform;
  std::vector<std::pair<const Spot*, double>> marks;
  Bore(const Level& l, int piece) : L(l), c0(l.cuts[static_cast<size_t>(piece)]), c1(l.cuts[static_cast<size_t>(piece) + 1]), mid((c0 + c1) / 2), half((c1 - c0) / 2), platform(piece == 0) {
    for (const Spot& m : l.marks) { const double d = AlongTo(mid, m.at); if (std::fabs(d) < half) marks.push_back({&m, d}); }
  }
  /** Seen from the train: x to the right along its wall, z out of it. */
  static Base Wall(double x, bool left, double y = 0, double off = 0) { Base b; b.o = {x, y, left ? -kNear : kNear}; b.x = {left ? 1.0 : -1.0, 0, 0}; b.z = {0, 0, left ? 1.0 : -1.0}; b.off = off; return b; }
  std::vector<double> Lamps() const { // its own, one about every 26 m
    if (platform) return {};
    for (double x : {half - 2.5, -half + 2.5}) { bool ok = true; for (const auto& m : marks) ok = ok && std::fabs(m.second - x) > m.first->half + 1.2; if (ok) return {x}; }
    return {};
  }
};
const Tint kSoot{.40f, .38f, .34f};

/** A chair somebody has set down where nobody can sit. */
void PlainChair(Piece& p, const Base& b, Tint t) {
  Writer w = Of(p, Surface::Wood, t);
  for (double x : {-.19, .19}) { Tube(w, b.At(x, 0, .19), b.At(x, .45, .18), .018, .020, 6); Tube(w, b.At(x, 0, -.20), b.At(x, .92, -.23), .018, .016, 6); }
  Bar(w, b, -.22, .44, -.21, .22, .475, .22, false, 0);
  for (double y : {.62, .76, .88}) Bar(w, b, -.18, y - .03, -.235, .18, y + .03, -.215, false, 0);
}

void Show(Piece& p, const Spot& m, double x, Rng& r) {
  const Base b = Bore::Wall(x, m.left, 0, x);
  const Recess h = RecessOf(m.what);
  const Hole hole{h.x0, h.x1, h.y0, h.y1};
  const auto lined = [&](Surface s, Tint t, Surface back, Tint tb) {
    Writer w = Of(p, s, t), k = Of(p, back, tb);
    Reveal(w, b, hole, -h.deep, 0);
    Pane(k, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1);
  };
  const auto lamp = [&](double u, double y, Tint t, double size = .07) { // a bulkhead light
    Writer g = Of(p, Surface::WindowGlass, t), i = Of(p, Surface::Metal, {.20f, .20f, .19f});
    Bar(i, b, u - size * 1.7, y - size * 1.1, 0, u + size * 1.7, y + size * 1.1, .03, false, 16);
    Soft(g, b, u - size * 1.3, y - size * .8, .03, u + size * 1.3, y + size * .8, .03 + size * .8, .02);
  };
  switch (m.what) {
    case Sight::Chair: {
      lined(Surface::Tile, {.62f, .63f, .57f}, Surface::Tile, {.60f, .62f, .56f});
      PlainChair(p, b.On(0, h.y0, -.75), {.50f, .33f, .18f});
      Writer i = Of(p, Surface::Metal, {.13f, .14f, .13f});
      for (int k = 0; k <= 13; ++k) Tube(i, b.At(-.98 + k * 1.96 / 13, h.y0, -.06), b.At(-.98 + k * 1.96 / 13, h.y1, -.06), .011, .011, 6);
      for (double y : {.62, 1.62, 2.33}) Bar(i, b, -1, y - .02, -.08, 1, y + .02, -.04, false, 0);
      Writer g = Of(p, Surface::WindowGlass, {1.f, .84f, .56f});
      Tube(i, b.At(0, h.y1, -.7), b.At(0, 2.24, -.7), .006, .006, 5);
      Ball(g, b.At(0, 2.18, -.7), .05, 10, 7);
      break;
    }
    case Sight::Arch: {
      Writer w = Of(p, Surface::BrickWall, {.62f, .52f, .44f}), s = Of(p, Surface::ConcreteWall, {.62f, .60f, .53f});
      Reveal(s, b, hole, -h.deep, 0);
      Pane(w, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1);
      const int n = 13;
      for (int k = 0; k < n; ++k) { // its stones
        const double t = kPi * (k + .5) / n, u = std::cos(t) * 2.15, y = 1.05 + std::sin(t) * 1.15;
        const Base q = b.On(u, y, 0).Roll(t - kPi / 2);
        Paint(s, {.62f, .60f, .53f}, r.Range(.85, 1.1));
        Bar(s, q, -.25, -.13, -.1, .25, k == n / 2 ? .30 : .16, .06, false, 16);
      }
      for (double e : {-1.0, 1.0}) for (double y = kBed + .1; y < 1.0; y += .42) { Paint(s, {.62f, .60f, .53f}, r.Range(.85, 1.1)); Bar(s, b, e * 2.15 - .16, y, -.1, e * 2.15 + .16, y + .41, .06, false, 16); }
      break;
    }
    case Sight::RedLamps: for (double u : {-8.25, -2.75, 2.75, 8.25}) lamp(u, 1.45, {1.f, .10f, .06f}, .10); break;
    case Sight::Tiles: {
      Writer t = Of(p, Surface::Tile, {.16f, .33f, .27f}), e = Of(p, Surface::Tile, {.78f, .74f, .60f}), f = Of(p, Surface::Gloss, {.80f, .78f, .70f}), k = Of(p, Surface::Gloss, {.10f, .16f, .14f});
      Bar(t, b, -6.8, -.2, -.02, 6.8, 2.5, .03, false, 16);
      for (double y : {.55, 2.25}) Bar(e, b, -6.8, y, .03, 6.8, y + .1, .036, false, 16);
      Bar(k, b, -1.3, 1.12, .03, 1.3, 1.62, .05, false, 16); // a name plate that says nothing
      Bar(f, b, -1.22, 1.20, .05, 1.22, 1.54, .056, false, 16);
      for (double u : {-4.6, 4.6}) { FramedSheet(p, b.On(u, 1.40, .031), kSheetMap, .62, .62, {.16f, .15f, .13f}); }
      for (double u : {-3.0, 3.0}) lamp(u, 2.0, {1.f, .92f, .74f}, .06);
      break;
    }
    case Sight::Ladder: {
      Writer i = Of(p, Surface::Metal, {.44f, .34f, .12f}), g = Of(p, Surface::Metal, {.30f, .32f, .30f}), d = Of(p, Surface::HoleDark, {1, 1, 1});
      for (double u : {-.22, .22}) Tube(i, b.At(u, kBed, .14), b.At(u, 2.95, .14), .020, .020, 6);
      for (double y = kBed + .2; y < 2.9; y += .30) Tube(i, b.At(-.22, y, .14), b.At(.22, y, .14), .013, .013, 6);
      for (double y : {-.6, .9, 2.3}) for (double u : {-.22, .22}) Tube(i, b.At(u, y, 0), b.At(u, y, .14), .012, .012, 6);
      for (int k = 0; k < 3; ++k) { const double y = .1 + k * .74; Bar(g, b, .55, y, 0, 1.10, y + .62, .15, true, 16); Bar(d, b, .62, y + .08, .15, .64, y + .5, .152, true, 16); lamp(.96, y + .5, k == 1 ? Tint{1.f, .2f, .1f} : Tint{.3f, 1.f, .4f}, .018); }
      lamp(-.75, 2.0, {1.f, .92f, .74f}, .06);
      break;
    }
    case Sight::Pipes: {
      for (int k = 0; k < 4; ++k) {
        Writer w = Of(p, k % 2 ? Surface::RustMetal : Surface::Metal, k % 2 ? Tint{.55f, .40f, .30f} : k ? Tint{.52f, .50f, .40f} : Tint{.24f, .36f, .33f});
        const double y = .15 + k * .52, rad = .10 + .035 * (k % 3), z = .02 + rad * .6;
        for (double u = -8 + .3 * k; u < 7.6; u += 2.6) { Tube(w, b.At(u, y, z), b.At(u + 2.5, y, z), rad, rad, 12); Tube(w, b.At(u + 2.46, y, z), b.At(u + 2.62, y, z), rad + .03, rad + .03, 12); }
      }
      Writer v = Of(p, Surface::Gloss, {.62f, .08f, .06f});
      for (double u : {-3.1, 2.4}) { Tube(v, b.At(u, .67, .1), b.At(u, .67, .32), .014, .014, 6); for (int k = 0; k < 12; ++k) { const double t0 = k * kPi / 6, t1 = t0 + kPi / 6; Tube(v, b.At(u + .15 * std::cos(t0), .67 + .15 * std::sin(t0), .32), b.At(u + .15 * std::cos(t1), .67 + .15 * std::sin(t1), .32), .013, .013, 5); } }
      lamp(-.4, 2.45, {1.f, .92f, .74f}, .06);
      break;
    }
    case Sight::Mouth: {
      Writer w = Of(p, Surface::ConcreteWall, kSoot), g = Of(p, Surface::ConcreteFloor, {.22f, .21f, .19f}), c = Of(p, Surface::ConcreteWall, {.60f, .58f, .50f}), i = Of(p, Surface::RustMetal, {.36f, .30f, .26f});
      Reveal(w, b, hole, -h.deep, 0, 11);
      Level4(g, b, h.x0, -h.deep, h.x1, 0, kBed, true);
      Pane(w, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1, {{-1.0, 1.0, kBed, 2.0}});
      Writer d = Of(p, Surface::HoleDark, {1, 1, 1});
      Pane(d, b, -h.deep - .3, 1, -1.1, 1.1, kBed, 2.1);
      for (double e : {-1.0, 1.0}) { Bar(c, b, e * 2.75 - .15, kBed, -.05, e * 2.75 + .15, 2.95, .08, true, 16); Bar(i, b, e * .72 - .035, kBed, -h.deep, e * .72 + .035, kBed + .15, -.05, false, 16); }
      Bar(c, b, -2.9, 2.85, -.05, 2.9, 3.03, .08, false, 16);
      Writer gl = Of(p, Surface::WindowGlass, {1.f, .10f, .06f});
      Ball(gl, b.At(1.6, 1.5, -h.deep + .15), .07, 10, 7);
      break;
    }
    case Sight::Columns: {
      Writer g = Of(p, Surface::ConcreteFloor, {.22f, .21f, .19f}), w = Of(p, Surface::ConcreteWall, kSoot), c = Of(p, Surface::RustMetal, {.42f, .30f, .24f});
      Reveal(w, b, hole, -h.deep, 0, 11);
      Level4(g, b, h.x0, -h.deep, h.x1, 0, kBed, true);
      Pane(w, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1);
      for (int k = -2; k <= 2; ++k) { // riveted posts
        const double u = k * 3.7;
        Bar(c, b, u - .02, kBed, -.30, u + .02, 2.8, .0, true, 4 | 8);
        for (double z : {-.30, .0}) Bar(c, b, u - .13, kBed, z - .015, u + .13, 2.8, z + .015, true, 4 | 8);
      }
      // another one like it, that did stop; no light in it
      Writer s = Of(p, Surface::CarPaint, {.36f, .35f, .30f}), k1 = Of(p, Surface::CarPaint, {.22f, .14f, .11f}), d = Of(p, Surface::Gloss, {.030f, .034f, .034f});
      const double z = -1.7;
      std::vector<Hole> win;
      for (double u = -8.9; u < 8; u += 2.05) win.push_back({u, u + 1.45, .95, 1.75});
      Pane(s, b, z, 1, h.x0, h.x1, -.25, 2.45, win);
      Bar(k1, b, h.x0, .62, z, h.x1, .82, z + .006, false, 16);
      for (const Hole& q : win) Pane(d, b, z - .05, 1, q.x0, q.x1, q.y0, q.y1);
      Bar(s, b, h.x0, 2.45, z - 1.5, h.x1, 2.5, z - .1, false, 0);
      break;
    }
    case Sight::Posters: {
      for (int k = -3; k <= 3; ++k) {
        const double u = k * 1.75, roll = r.Range(-.03, .03);
        Writer f = Of(p, Surface::Metal, {.20f, .19f, .17f}), q = Of(p, Surface::Poster, {.74f, .70f, .60f}), s = Of(p, Surface::Plaster, {.66f, .62f, .52f});
        Bar(f, b, u - .60, .28, 0, u + .60, 1.92, .03, false, 16);
        const int cell = r.Int(kPosterCols * kPosterRows);
        const bool torn = r.Chance(.35);
        Bar(s, b, u - .55, .33, .03, u + .55, 1.87, .033, false, 16);
        if (!torn) { const Base o = b.On(u, 1.10, .036).Roll(roll); Cell(q, o.o, o.Dir(.52, 0, 0), o.Dir(0, -.74, 0), o.z, cell, kPosterCols, kPosterRows, .98, .98); }
        else Leaflet(p, b.On(u + .1, 1.2, .036).Roll(roll), kSheetTorn, 0, {.60f, .56f, .47f});
      }
      for (double u : {-3.5, 3.5}) lamp(u, 2.25, {1.f, .92f, .74f}, .07);
      break;
    }
    case Sight::Boards: {
      Writer w = Of(p, Surface::ConcreteWall, {.50f, .47f, .40f}), t = Of(p, Surface::Timber, {.62f, .48f, .32f});
      Reveal(w, b, hole, -h.deep, 0);
      Writer g = Of(p, Surface::WindowGlass, {1.f, .72f, .36f}); // somebody has left a light on behind them
      Pane(g, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1);
      double y = h.y0 + .05;
      while (y < h.y1 - .14) {
        const double high = r.Range(.16, .24), lean = r.Range(-.03, .03), over = r.Range(.1, .3), k = r.Range(.75, 1.1);
        Paint(t, {.62f, .48f, .32f}, k);
        Bar(t, b.On(0, y + high / 2, .02).Roll(lean), h.x0 - over, -high / 2, -.02, h.x1 + over, high / 2, .02, false, 0);
        y += high + r.Range(.015, .07);
      }
      for (double u : {-1.1, .9}) Bar(t, b.On(u, .9, .055).Roll(kPi / 2 + r.Range(-.05, .05)), -1.35, -.09, -.02, 1.35, .09, .02, false, 0);
      break;
    }
    case Sight::Stripes: {
      Writer y = Of(p, Surface::PeelPaint, {.70f, .50f, .08f}), k = Of(p, Surface::PeelPaint, {.08f, .08f, .07f});
      y.a = k.a = 0; // painted on last, there is no older coat under it to show
      for (int i = 0; i < 26; ++i) { // slanting
        const double u = -7.8 + i * .6;
        const V3 q[4] = {b.At(u, .2, .006), b.At(u + .6, .2, .006), b.At(u + .6 + .5, 1.1, .006), b.At(u + .5, 1.1, .006)};
        Face(i % 2 ? k : y, q, b.z, {u, -.2, u + .6, -.2, u + .6, -1.1, u, -1.1}, {1, 1, 1, 1});
      }
      for (double u : {-7.2, 0.0, 7.2}) lamp(u, 1.7, {1.f, .66f, .14f}, .08);
      break;
    }
    case Sight::Cabinets: {
      for (int k = 0; k < 6; ++k) {
        const double u = -3.6 + k * 1.2, y1 = 1.55 + .35 * r.Int(2);
        Writer g = Of(p, Surface::Metal, k % 3 == 2 ? Tint{.46f, .45f, .40f} : Tint{.28f, .36f, .34f}, r.Range(.85, 1.1)), d = Of(p, Surface::HoleDark, {1, 1, 1});
        Bar(g, b, u + .02, -.55, 0, u + 1.16, y1, .24, true, 16);
        Bar(d, b, u + .585, -.45, .24, u + .595, y1 - .1, .243, true, 16);
        for (int j = 0; j < 4; ++j) Bar(d, b, u + .16, y1 - .30 - j * .05, .24, u + .46, y1 - .285 - j * .05, .243, false, 16);
        const Tint c = r.Chance(.7) ? Tint{.25f, 1.f, .35f} : Tint{1.f, .62f, .15f};
        for (int j = 0; j < 3; ++j) { Writer q = Of(p, Surface::WindowGlass, c); Bar(q, b, u + .72 + j * .12, y1 - .30, .24, u + .76 + j * .12, y1 - .26, .25, false, 16); }
      }
      Writer t = Of(p, Surface::Metal, {.30f, .30f, .28f});
      for (int k = 0; k < 5; ++k) Tube(t, b.At(-3.0 + k * 1.3, 1.5, .08), b.At(-3.0 + k * 1.3, 3.0, .08), .03, .03, 7);
      lamp(0, 2.35, {.82f, 1.f, .92f}, .07);
      break;
    }
    case Sight::Door: {
      Writer w = Of(p, Surface::ConcreteWall, {.52f, .50f, .44f}), d = Of(p, Surface::Metal, {.44f, .15f, .10f}), i = Of(p, Surface::Metal, {.55f, .55f, .52f}), s = Of(p, Surface::ConcreteWall, {.44f, .42f, .37f});
      Reveal(w, b, hole, -h.deep, 0);
      Bar(d, b, h.x0, 0, -h.deep, h.x1, 2.08, -h.deep + .05, true, 16 | 4);
      for (double y : {.35, 1.15}) Bar(d, b, -.40, y, -h.deep + .05, .40, y + .62, -h.deep + .065, true, 16);
      Bar(i, b, .34, .98, -h.deep + .05, .46, 1.02, -h.deep + .11, false, 16);
      Bar(s, b, -.9, kBed, 0, .9, -.55, .20, false, 16);
      Bar(s, b, -.75, -.55, 0, .75, -.02, .12, false, 16);
      lamp(0, 2.35, {.55f, 1.f, .60f}, .09);
      break;
    }
    case Sight::Rubble: {
      Writer e = Of(p, Surface::Ground, {.50f, .42f, .33f}), s = Of(p, Surface::BrickWall, {.55f, .45f, .38f}), c = Of(p, Surface::ConcreteWall, {.50f, .47f, .41f}), t = Of(p, Surface::Timber, {.48f, .38f, .26f});
      Reveal(e, b, hole, -h.deep, 0);
      Pane(e, b, -h.deep, 1, h.x0, h.x1, h.y0, h.y1);
      for (int k = 0; k < 46; ++k) { // it has come down; the edges of the hole are hidden by what hangs there and lies there
        const double q = r(), u = r.Range(-3.4, 3.4), rim = r();
        const bool low = q < .72;
        const double y = low ? kBed + (2.75 - .55 * std::fabs(u)) * r() * .95 : 2.2 - .2 * rim, z = low ? -r.Range(.15, 1.7) : -r.Range(0, .25), a = r.Range(.12, .42), h1 = r.Range(.10, .28), t1 = r.Range(-1.2, 1.2), t2 = r.Range(-.7, .7);
        Writer& w = k % 3 ? c : s;
        Paint(w, k % 3 ? Tint{.50f, .47f, .41f} : Tint{.55f, .45f, .38f}, r.Range(.7, 1.1));
        Soft(w, b.On(u, y, z).Turned(t1).Roll(t2), -a, -h1, -a * .7, a, h1, a * .7, .05);
      }
      for (double u : {-2.2, .1, 2.3}) { const double lean = r.Range(-.12, .12); Bar(t, b.On(u, kBed, -.2).Roll(lean), -.09, 0, -.09, .09, 3.3, .09, true, 0); }
      Bar(t, b, -3.3, 2.12, -.32, 3.3, 2.32, -.08, false, 0);
      lamp(3.75, 1.5, {1.f, .84f, .56f}, .07);
      { Writer w = Of(p, Surface::CarTrim, {.07f, .07f, .07f}), l = Of(p, Surface::WindowGlass, {1.f, .84f, .56f}); Tube(w, b.At(-1.0, 2.2, -.5), b.At(-1.0, 1.98, -.5), .008, .008, 5); Ball(l, b.At(-1.0, 1.92, -.5), .045, 9, 6); } // a bulb on its wire, still on
      break;
    }
    default: break;
  }
}

} // namespace

Piece BuildBore(const Level& L, int piece) {
  Piece p;
  const Bore o(L, piece);
  Rng r(Hash(L.seed, static_cast<uint32_t>(piece), 1211));
  Base b;
  b.off = o.mid;
  const double h = o.half;
  // ---- the ground, its rails and sleepers
  Writer g = Of(p, Surface::ConcreteFloor, {.20f, .19f, .17f});
  g.a = .7f;
  Level4(g, b, -h, -kNear, h, kNear, kBed, true);
  Writer t = Of(p, Surface::Timber, {.24f, .21f, .18f}), i = Of(p, Surface::RustMetal, {.46f, .40f, .36f});
  for (double x = -h + .2; x < h - .1; x += .72) Bar(t, b, x, kBed, -1.1, x + .24, kBed + .05, 1.1, false, 4);
  for (double z : {-.72, .72}) { Bar(i, b, -h, kBed + .05, z - .05, h, kBed + .06, z + .05, false, 1 | 2 | 4); Bar(i, b, -h, kBed + .06, z - .02, h, kBed + .16, z + .02, false, 1 | 2 | 4); }
  // ---- walls and vault, in rings of 2 m
  std::vector<Hole> holes[2]; // in x of the piece
  for (const auto& m : o.marks) { const Recess q = RecessOf(m.first->what); if (q.Any()) holes[m.first->left ? 0 : 1].push_back({m.second + q.x0, m.second + q.x1, q.y0, q.y1}); }
  if (o.platform) holes[1].push_back({-kPlatform / 2, kPlatform / 2, kBed, kVault});
  Writer w = Of(p, Surface::ConcreteWall, kSoot), v = Of(p, Surface::ConcreteWall, kSoot, .8), low = Of(p, Surface::ConcreteWall, kSoot, .72);
  for (int s = 0; s < 2; ++s) {
    const double z = s ? kNear : -kNear, n = s ? -1 : 1;
    Pane(low, b, z, n, -h, h, kBed, -.45, holes[s]);
    Pane(w, b, z, n, -h, h, -.45, 2.55, holes[s]);
    // a slanting piece leads over to the vault
    const V3 q[4] = {b.At(-h, 2.55, z), b.At(h, 2.55, z), b.At(h, kVault, z - (s ? .45 : -.45)), b.At(-h, kVault, z - (s ? .45 : -.45))};
    if (!(o.platform && s)) Face(w, q, Norm(V3{0, -.45, n * .5}), {-h + o.mid, -2.55, h + o.mid, -2.55, h + o.mid, -3.2, -h + o.mid, -3.2}, {1, 1, .9f, .9f});
    else { // before the platform the vault is level as far as its hall
      for (double e : {-1.0, 1.0}) { const double x0 = e < 0 ? -h : kPlatform / 2, x1 = e < 0 ? -kPlatform / 2 : h; const V3 q2[4] = {b.At(x0, 2.55, z), b.At(x1, 2.55, z), b.At(x1, kVault, z - .45), b.At(x0, kVault, z - .45)}; Face(w, q2, Norm(V3{0, -.45, n * .5}), {x0, -2.55, x1, -2.55, x1, -3.2, x0, -3.2}, {1, 1, 1, 1}); }
      Level4(v, b, -kPlatform / 2, kNear - .45, kPlatform / 2, kEdge, kVault, false);
    }
    const auto free = [&](double x) { if (o.platform && s) return std::fabs(x) > kPlatform / 2 + .1; for (const auto& m : o.marks) if ((m.first->left ? 0 : 1) == s && std::fabs(m.second - x) < m.first->half + .15) return false; return true; };
    for (double x = std::ceil((o.c0) / 2.0) * 2 - o.mid; x < h - .1; x += 2) if (x > -h + .1 && free(x)) Bar(w, b, x - .07, kBed, std::min(z, z + n * .05), x + .07, 2.55, std::max(z, z + n * .05), true, 4 | 8 | (s ? 32 : 16));
    // cables on one side, a pipe on the other: not before what is to be seen
    double at = -h;
    std::vector<Hole> gaps = holes[s];
    for (const auto& m : o.marks) if ((m.first->left ? 0 : 1) == s) gaps.push_back({m.second - m.first->half, m.second + m.first->half, 0, 0});
    std::sort(gaps.begin(), gaps.end(), [](const Hole& a, const Hole& c) { return a.x0 < c.x0; });
    gaps.push_back({h, h, 0, 0});
    for (const Hole& e : gaps) {
      if (e.x0 - at > .3) {
        if (s == 0) for (int k = 0; k < 4; ++k) { Writer c = Of(p, Surface::CarTrim, k == 2 ? Tint{.22f, .09f, .07f} : Tint{.09f, .09f, .09f}); const double y = 1.94 + k * .10; Tube(c, b.At(at, y, z + .07), b.At(e.x0, y, z + .07), .026, .026, 6); }
        else { Writer c = Of(p, Surface::RustMetal, {.40f, .33f, .28f}); Tube(c, b.At(at, -.72, z - .10), b.At(e.x0, -.72, z - .10), .06, .06, 9); }
      }
      at = std::max(at, e.x1);
    }
    if (s == 0) for (double x = std::ceil(o.c0 / 2.0) * 2 - o.mid + 1; x < h; x += 2) if (free(x)) { Writer c = Of(p, Surface::RustMetal, {.34f, .30f, .27f}); Bar(c, b, x - .02, 1.86, z, x + .02, 2.32, z + .10, true, 16); }
  }
  Level4(v, b, -h, -kNear + .45, h, kNear - .45, kVault, false);
  if (o.platform) for (double e : {-1.0, 1.0}) { const double x = e * kPlatform / 2; Bar(low, b, std::min(x, x + e * .3), kBed, kEdge, std::max(x, x + e * .3), kVault, kNear + .02, true, 32 | (e < 0 ? 2 : 1)); /* the hall's own wall is on its inner side */ }
  for (const auto& m : o.marks) Show(p, *m.first, m.second, r);
  for (double x : o.Lamps()) {
    const Base q = Bore::Wall(x, true, 2.62);
    Writer m = Of(p, Surface::Metal, {.18f, .18f, .17f}), l = Of(p, Surface::WindowGlass, {1.f, .80f, .50f});
    Bar(m, q, -.13, -.09, 0, .13, .09, .05, false, 16);
    Soft(l, q, -.09, -.06, .05, .09, .06, .12, .02);
  }
  return p;
}

void BoreLight(const Level& L, int piece, int look, glow::Field& out) {
  const Bore o(L, piece);
  const double h = o.half + 3;
  const glow::V3 soot = Tone(kSoot, .6);
  const auto box = [&](double x0, double z0, double x1, double z1, double y0, double y1, glow::V3 t) { if (x1 - x0 > .001) out.Add(yr::Upright{(x0 + x1) / 2, (z0 + z1) / 2, 0, (x1 - x0) / 2, std::fabs(z1 - z0) / 2, y0, y1}, t); };
  box(-h, -kNear - 9, h, kNear + 3, kBed - .2, kBed, {.10, .10, .09});
  box(-h, -kNear, h, kNear, kVault, kVault + .3, soot);
  for (int s = 0; s < 2; ++s) {
    const double z = s ? kNear : -kNear, e = s ? 1 : -1;
    std::vector<std::pair<double, double>> gaps;
    if (o.platform && s) gaps.push_back({-kPlatform / 2, kPlatform / 2});
    for (const auto& m : o.marks) {
      if ((m.first->left ? 0 : 1) != s) continue;
      const Recess q = RecessOf(m.first->what);
      if (!q.Any()) continue;
      const double a = m.second + (s ? -q.x1 : q.x0), c = m.second + (s ? -q.x0 : q.x1); // as wide to either side
      gaps.push_back({a, c});
      box(a, z, c, z + e * .3, kBed, q.y0, soot);
      box(a, z, c, z + e * .3, q.y1, kVault, soot);
      const glow::V3 in = m.first->what == Sight::Chair ? glow::V3{.52, .53, .47} : glow::V3{.3, .28, .24};
      box(a, z + e * q.deep, c, z + e * (q.deep + .3), kBed, q.y1, in);
      box(a - .3, z, a, z + e * q.deep, kBed, q.y1, in);
      box(c, z, c + .3, z + e * q.deep, kBed, q.y1, in);
      box(a, z, c, z + e * q.deep, q.y1, q.y1 + .2, in);
      if (q.y0 > kBed) box(a, z, c, z + e * q.deep, q.y0 - .2, q.y0, in);
    }
    std::sort(gaps.begin(), gaps.end());
    double at = -h;
    for (const auto& q : gaps) { box(at, z, q.first, z + e * .3, kBed, kVault, soot); at = q.second; }
    box(at, z, h, z + e * .3, kBed, kVault, soot);
  }
  if (o.platform) { box(-kPlatform / 2, kEdge, kPlatform / 2, kEdge + kPlatformDeep, -.3, 0, {.4, .4, .37}); box(-kPlatform / 2, kEdge + kPlatformDeep, kPlatform / 2, kEdge + kPlatformDeep + .2, 0, kVault, {.5, .5, .45}); }
  // the train itself, and what falls out of its windows: a light band that never leaves the wall beside it
  box(-h, -kCarHalf - .1, h, kCarHalf + .1, -.7, kRoof - .1, {.4, .4, .36});
  const double k = look & kDim ? .16 : 1;
  for (double z : {-1.0, 1.0}) for (double x = -h + 1; x < h; x += 1.7) {
    glow::Source q;
    q.at = {x, 1.40, z * (kCarHalf + .16)};
    q.along = {.8, 0, 0};
    q.power = (look & kDim ? kAmber : kWhiteLight) * (15 * k);
    q.face = {0, -.1, z};
    q.round = .12;
    q.reach = 5;
    out.lamps.push_back(q);
  }
  for (double x : o.Lamps()) { glow::Source q; q.at = {x, 2.60, -kNear + .20}; q.power = glow::V3{1.0, .78, .48} * 85.0; q.face = {0, -.4, .9}; q.round = .5; q.reach = 11; out.lamps.push_back(q); }
  if (o.platform) for (double x = -9; x < 10; x += 6) { glow::Source q; q.at = {x, 2.9, kEdge + 1.6}; q.along = {.5, 0, 0}; q.power = kColdLight * 420.0; q.round = .4; q.reach = 11; out.lamps.push_back(q); }
  // each mark's own
  for (const auto& m : o.marks) {
    const Base b = Bore::Wall(m.second, m.first->left);
    const auto lamp = [&](double u, double y, double z, glow::V3 c, double power, double reach = 7) { glow::Source q; q.at = G(b.At(u, y, z > 0 ? std::max(z, .44) : z)); q.power = c * (power * 2.1); q.face = {0, 0, 0}; q.reach = reach; out.lamps.push_back(q); };
    const glow::V3 warm{1.0, .84, .58}, red{1.0, .09, .05};
    switch (m.first->what) {
      case Sight::Chair: lamp(0, 2.14, -.66, warm, 48); break;
      case Sight::Arch: for (double u : {-2.75, 2.75}) lamp(u, 2.3, .26, warm, 40); break;
      case Sight::RedLamps: for (double u : {-8.25, -2.75, 2.75, 8.25}) lamp(u, 1.45, .2, red, 34, 6); break;
      case Sight::Tiles: for (double u : {-3.0, 3.0}) lamp(u, 2.0, .2, warm, 32); break;
      case Sight::Ladder: lamp(-.75, 2.0, .2, warm, 30); break;
      case Sight::Pipes: lamp(-.4, 2.4, .3, warm, 42); break;
      case Sight::Mouth: lamp(1.5, 1.5, -8.6, red, 90, 12); lamp(-2.2, 2.5, -1.2, warm, 34, 9); break;
      case Sight::Columns: for (double u : {-7.0, 0.0, 7.0}) lamp(u, 2.6, -.8, {.75, .92, 1.0}, 44, 9); break;
      case Sight::Posters: for (double u : {-3.5, 3.5}) lamp(u, 2.25, .24, warm, 34); break;
      case Sight::Boards: for (double u : {-1.0, 1.0}) lamp(u, .9, -.62, {1.0, .70, .34}, 40); break;
      case Sight::Stripes: for (double u : {-7.2, 0.0, 7.2}) lamp(u, 1.7, .22, {1.0, .62, .14}, 22); break;
      case Sight::Cabinets: lamp(0, 2.35, .34, {.82, 1.0, .92}, 44); break;
      case Sight::Door: lamp(0, 2.35, .24, {.50, 1.0, .58}, 36); break;
      case Sight::Rubble: lamp(3.75, 1.5, .24, warm, 40); lamp(-1.0, 1.9, -.5, warm, 46); break;
      default: break;
    }
  }
  out.Finish();
}

// ==================================================================================================== what moves on the train

Piece BuildStraps(int lean) {
  Piece p;
  for (int k = 0; k < 5; ++k) {
    Base b;
    b.o = {(k - 2) * .44, 0, 0};
    b = b.Roll(lean * kPi / 180); // its foot goes towards +x
    Writer s = Of(p, Surface::Cloth, {.16f, .15f, .14f}), g = Of(p, Surface::Gloss, {.80f, .78f, .70f});
    Bar(s, b, -.012, -.20, -.017, .012, .018, .017, true, 0);
    const V3 q[3] = {b.At(0, -.19, 0), b.At(0, -.32, -.075), b.At(0, -.32, .075)};
    for (int i = 0; i < 3; ++i) Tube(g, q[i], q[(i + 1) % 3], .0095, .0095, 7);
    for (const V3& c : q) Ball(g, c, .0095, 7, 4);
  }
  return p;
}

Piece BuildLeaf(bool second) {
  Piece p;
  Base b;
  constexpr double h = kDoorHalf / 2, z0 = -.028, z1 = .028;
  const Hole win{-.23, .23, kSill + .003, kHead - .003}; // (open, it stands behind the window beside it)
  Writer in = Of(p, Surface::Gloss, kCream), out = Of(p, Surface::CarPaint, {.70f, .69f, .62f}), rub = Of(p, Surface::CarTrim, {.06f, .06f, .06f}), st = Of(p, Surface::Metal, kSteel);
  Pane(in, b, z0, -1, -h, h, .01, kDoorTop - .01, {win});
  Pane(out, b, z1, 1, -h, h, .01, kDoorTop - .01, {win});
  Reveal(rub, b, win, z0, z1);
  Glazing(p, b, win.x0, win.y0, win.x1, win.y1, 0);
  for (const auto& e : {std::make_pair(-1.0, 1), std::make_pair(1.0, 2)}) { // its edges: rubber where the two meet
    const bool meet = (e.first > 0) != second;
    const V3 q[4] = {b.At(e.first * h, .01, z0), b.At(e.first * h, .01, z1), b.At(e.first * h, kDoorTop - .01, z1), b.At(e.first * h, kDoorTop - .01, z0)};
    Face(meet ? rub : st, q, {e.first, 0, 0}, {0, 0, .05, 0, .05, 2, 0, 2}, {1, 1, 1, 1});
  }
  Bar(rub, b, -.25, kSill - .02, z0 - .006, .25, kSill, z0, false, 0);
  Bar(rub, b, -.25, kHead, z0 - .006, .25, kHead + .02, z0, false, 0);
  return p;
}

int SeatsOf(const Level& L, int car) { return ClothOf(L, car); }
glow::V3 SeatCloth(int which) { const Tint t = kCloths[which % kSeatCloths]; return {t.r, t.g, t.b}; }
Piece BuildHandle() {
  Piece p;
  Base b; // it hangs down from where it turns
  Writer r = Of(p, Surface::Gloss, {.74f, .07f, .05f}), s = Of(p, Surface::Metal, {.60f, .60f, .58f});
  Tube(s, b.At(-.05, 0, 0), b.At(.05, 0, 0), .012, .012, 8);
  for (double x : {-.042, .042}) Tube(r, b.At(x, 0, .012), b.At(x * .9, -.13, .03), .009, .009, 7);
  Tube(r, b.At(-.062, -.135, .031), b.At(.062, -.135, .031), .015, .015, 9);
  return p;
}

Piece BuildReady() {
  Piece p;
  Writer g = Of(p, Surface::Gloss, {.30f, 1.f, .42f});
  Ball(g, {0, 0, 0}, .013, 10, 7);
  return p;
}

void Glow(Piece& p, double light) {
  Buffer& b = p.surf[static_cast<size_t>(Surface::WindowGlass)];
  b.sun.resize(b.Verts() * 4);
  for (size_t k = 0; k < b.sun.size(); ++k) b.sun[k] = k % 4 == 3 ? 0.f : static_cast<float>(light);
}

} // namespace mesh
} // namespace yr
