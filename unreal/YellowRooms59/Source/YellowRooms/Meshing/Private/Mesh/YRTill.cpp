#include "YRTill.h"

#include "YRShelved.h"
#include "YRShopWindow.h"

namespace yr {
namespace mesh {
namespace parts {
namespace {
using plan::P2;

constexpr Tint kPlastic{.46f, .435f, .375f}, kSteel{.42f, .43f, .43f}, kDark{.060f, .060f, .065f}, kKey{.66f, .64f, .57f};

/** A block with the same four corners all along it from x0 to x1: (z, y), going up at the front and back down behind.
    `hidden`: 1 its front, 2 its top, 4 its back, 8 its underside. */
void Wedge(Writer& w, const Base& b, double x0, double x1, const P2 (&c)[4], int hidden) {
  const float one[4] = {1, 1, 1, 1};
  double along = 0;
  for (int k = 0; k < 4; ++k) {
    const P2 a = c[k], e = c[(k + 1) % 4];
    const double l = plan::Length(e - a);
    if (!(hidden >> k & 1)) Face(w, {b.At(x0, a.z, a.x), b.At(x1, a.z, a.x), b.At(x1, e.z, e.x), b.At(x0, e.z, e.x)}, Norm(b.Dir(0, e.x - a.x, a.z - e.z)), {x0 + b.off, -along, x1 + b.off, -along, x1 + b.off, -along - l, x0 + b.off, -along - l}, one);
    along += l;
  }
  for (double x : {x0, x1}) Face(w, {b.At(x, c[0].z, c[0].x), b.At(x, c[1].z, c[1].x), b.At(x, c[2].z, c[2].x), b.At(x, c[3].z, c[3].x)}, b.Dir(x == x0 ? -1 : 1, 0, 0),
                                 {c[0].x + b.off, -c[0].z, c[1].x + b.off, -c[1].z, c[2].x + b.off, -c[2].z, c[3].x + b.off, -c[3].z}, one);
}

/** Keys in rows on a board: `q` in the middle of its near edge, y out of it, z away from the hand. */
void Keys(Piece& p, const Base& q, double wide, double deep, int cols, int rows, int age) {
  Writer k = W(p, Surface::Gloss);
  Paint(k, Aged(kDark, age));
  Bar(k, q, -wide / 2, 0, 0, wide / 2, .0018, deep, false, 4);
  const double a = (wide - .010) / cols, c = (deep - .010) / rows;
  for (int j = 0; j < rows; ++j) for (int i = 0; i < cols; ++i) {
    const bool digits = i >= 3 && i < 6 && j < 4, last = i == cols - 1;
    if (last && j == 1) continue; // its neighbour is as long as two
    const Tint t = digits ? kKey : last ? (j ? Tint{.62f, .17f, .13f} : Tint{.24f, .46f, .27f}) : i < 3 ? Tint{.34f, .37f, .41f} : Tint{.48f, .46f, .41f};
    Paint(k, Aged(t, age), (i * 7 + j * 3) % 5 == 0 ? .92 : 1);
    const double x = -wide / 2 + .005 + a * i, z = .005 + c * j, far = last && j == 0 ? 2 : 1;
    Bar(k, q, x + .0025, .0018, z + .0025, x + a - .0025, .0085, z + c * far - .0025, false, 4);
  }
}

/** The end of a strip of paper out of its slot, rolling back: `q` at the slot, x along it. */
void Slip(Piece& p, const Base& q, double wide, double l, int age) {
  Writer w = W(p, Surface::Plaster);
  Paint(w, Aged({.90f, .89f, .84f}, age));
  Base a = q;
  for (int k = 0; k < 4; ++k) {
    Bar(w, a, -wide / 2, 0, -.0004, wide / 2, l / 4, .0004, true, 4 | 8);
    a = a.On(0, l / 4, 0).Tip(.12 + .22 * k);
  }
}

/** A number cut out of black film: `q` in the middle of its foot, read from its +z. */
void LaneNumber(Piece& p, const Base& q, int number, double high) {
  static constexpr uint16_t kCut[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111, 0b101101111001001,
                                        0b111100111001111, 0b111100111101111, 0b111001001001001, 0b111101111101111, 0b111101111001111}; // five rows of three, from the top
  Writer k = W(p, Surface::Gloss);
  Paint(k, {.035f, .035f, .035f});
  const int digits = number > 9 ? 2 : 1;
  const double t = high * .18, w = high * .58, step = w + t * .8;
  for (int i = 0; i < digits; ++i) {
    const int d = i + 1 < digits ? number / 10 % 10 : number % 10;
    const double x0 = (i - (digits - 1) * .5) * step - w / 2, xs[4] = {x0, x0 + t, x0 + w - t, x0 + w}, ys[6] = {high, high - t, (high + t) / 2, (high - t) / 2, t, 0};
    for (int row = 0; row < 5; ++row) for (int col = 0; col < 3; ++col)
      if (kCut[d] >> (14 - row * 3 - col) & 1) Bar(k, q, xs[col], ys[row + 1], 0, xs[col + 1], ys[row], .001, false, 63 & ~32);
  }
}

/** A pane one looks at from its -z side, dark as nothing is on, in a frame that stands .008 out: x0 to x1, y0 to y1. */
void Screen(Writer& frame, Writer& dark, const Base& q, double x0, double y0, double x1, double y1, double z, double rim, double deep) {
  Bar(dark, q, x0 + rim, y0 + rim, z, x1 - rim, y1 - rim, z + .002, false, 63 & ~16);
  for (double e : {0.0, 1.0}) {
    const double x = x0 + e * (x1 - x0 - rim), y = y0 + e * (y1 - y0 - rim);
    Bar(frame, q, x, y0, z - .008, x + rim, y1, z + deep, true, 0);
    Bar(frame, q, x0 + rim, y, z - .008, x1 - rim, y + rim, z + deep, false, 1 | 2);
  }
}
} // namespace

void CashRegister(Piece& p, const Base& q, int age) {
  Writer g = W(p, Surface::Gloss), k = g, st = g;
  Paint(g, Aged(kPlastic, age));
  Paint(k, Aged(kDark, age));
  Paint(st, Aged(kSteel, age));
  // the drawer, its front a little proud of it, with a lock
  Bar(k, q, -.18, 0, -.17, .18, .008, .18, false, 4 | 8);
  Bar(g, q, -.20, .008, -.19, .20, .095, .19, false, 0);
  Paint(g, Aged(kPlastic, age), .86);
  Bar(g, q, -.192, .018, -.196, .192, .084, -.19, false, 32);
  Bolt(st, q.At(.150, .051, -.196), q.Dir(0, 0, -1), .009, .004);
  // the keys on their slope, and what stands behind them
  Paint(g, Aged(kPlastic, age), 1.04);
  Wedge(g, q, -.19, .19, {{-.17, .095}, {-.17, .120}, {-.02, .195}, {-.02, .095}}, 4 | 8);
  Wedge(g, q, -.19, .19, {{-.02, .095}, {-.02, .195}, {.17, .195}, {.17, .095}}, 1 | 2 | 8);
  Wedge(g, q, -.19, .19, {{-.02, .195}, {.03, .275}, {.17, .275}, {.17, .195}}, 8);
  const double slope = std::atan2(.075, .15), steep = std::atan2(.080, .05);
  Keys(p, q.On(0, .120, -.17).Tip(-slope).On(0, 0, .010), .35, .146, 9, 4, age);
  const Base w = q.On(0, .195, -.02).Tip(-steep);
  Bar(k, w, -.165, 0, .016, .045, .0015, .078, false, 4);
  // the strip of paper it prints on
  Bar(k, q, .070, .275, .055, .165, .2765, .080, false, 4);
  Slip(p, q.On(.1175, .2765, .066), .072, .11, age);
  // and what is to pay, turned to who pays it
  Tube(g, q.At(-.09, .275, .11), q.At(-.09, .375, .11), .013, .013, 10);
  Bar(g, q, -.185, .375, .088, .005, .440, .128, false, 0);
  Bar(k, q, -.176, .384, .128, -.004, .431, .1292, false, 16);
}

void CheckoutLane(Piece& p, const Checkout& s) {
  const Base& b = s.b;
  const int age = s.age;
  const double u = s.u, v = s.v, h = s.h, e = u * .35, deck = h - .066;
  Rng r(s.look);
  Writer c = W(p, Surface::Gloss), st = c, k = c, m = c, rub = W(p, Surface::Cloth);
  Paint(c, Aged({.60f, .565f, .48f}, age));
  Paint(st, Aged(kSteel, age));
  Paint(k, Aged(kDark, age));
  Paint(m, Aged(Near(s.trim, 1.15), age));
  Paint(rub, Aged({.080f, .080f, .084f}, age));

  // its case on a dark foot, with a stripe, the joints of its panels, and rubber where the trolleys knock
  const double z0 = -v + .20;
  Bar(k, b, -u + .05, 0, z0 + .04, e - .03, .09, v - .04, false, 4 | 8);
  Bar(c, b, -u + .015, .09, z0, e, h - .13, v - .01, false, 4 | 8);
  Bar(m, b, -u + .0125, .52, z0 + .002, -u + .015, .56, v - .012, false, 63 & ~1);
  for (double z : {-.28, .16}) Bar(k, b, -u + .0138, .10, z - .002, -u + .015, h - .131, z + .002, true, 63 & ~1);
  Soft(rub, b, -u, .34, z0 + .002, -u + .022, .42, v, .008);

  // the belt between two rails of steel, round its roller at the near end
  const double x0 = -u + .055, x1 = e - .035;
  Bar(st, b, -u + .05, h - .13, -v + .078, e - .03, h - .075, .125, false, 1 | 2 | 32);
  Soft(st, b, -u, h - .13, -v, -u + .05, h - .03, v, .010);
  Soft(st, b, e - .03, h - .13, -v, e + .012, h - .03, v, .010);
  Bar(rub, b, x0, deck - .010, -v + .036, x1, deck, .110, false, 4 | 16);
  Tube(rub, b.At(x0, deck - .0365, -v + .036), b.At(x1, deck - .0365, -v + .036), .035, .035, 18);
  // a pane to draw things over, let into steel
  Bar(st, b, -u + .05, h - .13, .125, e - .03, deck, .43, false, 1 | 2 | 4);
  const Base pane = b.On(-.155, deck, .275);
  Bar(k, pane, -.13, 0, -.095, .13, .0006, .095, false, 63 & ~8);
  for (double q : {-1.0, 1.0}) { Bar(st, pane, q * .137 - .007, 0, -.109, q * .137 + .007, .004, .109, false, 4); Bar(st, pane, -.13, 0, q * .102 - .007, .13, .004, q * .102 + .007, false, 1 | 2 | 4); }
  Glazing(p, pane.On(0, .0016, 0).Tip(-kPi / 2), -.13, -.095, .13, .095, 0, false);
  // and the slope where one packs, parted down its middle
  const Base low = b.On(0, deck, .43).Tip(.09);
  Bar(st, low, -u + .05, -.010, 0, e - .03, 0, .412, false, 1 | 2 | 4 | 16);
  Bar(st, b, -u + .05, h - .13, v - .012, e - .03, h - .035, v, false, 1 | 2 | 4);
  { const double to = r.Range(-.05, .06); Tube(rub, low.At(-.12, .022, .012), low.At(-.12 + to, .022, .36), .011, .011, 8); Ball(rub, low.At(-.12 + to, .022, .36), .0115, 8, 4); }
  if (age < 2) { // some flat bags of brown paper
    Writer w = W(p, Surface::Plaster);
    const int n = 3 + r.Int(4);
    for (int i = 0; i < n; ++i) { const double turn = r.Range(-.10, .10), tone = r.Range(.90, 1.06); Paint(w, Aged({.60f, .45f, .29f}, age), tone); Bar(w, low.On(-.27, .0012 + .0042 * i, .30).Turned(turn), -.055, 0, -.085, .055, .0040, .085, false, 4); }
  }

  // what is sold to those who wait: two trays under the end of the belt
  for (double x : {-u + .015, e - .012}) Bar(c, b, x, .09, -v + .02, x + .012, .76, z0, true, 32);
  constexpr double kFull[4] = {.92, .70, .16, .03};
  for (int i = 0; i < 2; ++i) {
    const double y = .15 + .315 * i;
    Bar(st, b, -u + .027, y - .010, -v + .022, e - .012, y, z0, false, 1 | 2 | 32);
    Bar(st, b, -u + .027, y, -v + .022, e - .012, y + .022, -v + .0245, false, 1 | 2 | 4);
    Base f = b.On(0, y + .0005, -v + .030);
    f.x = b.Dir(-1, 0, 0); f.z = b.Dir(0, 0, -1); // seen from in front of it
    Rng own(s.look + 7919u * static_cast<uint32_t>(i + 1));
    GoodsRow(p, f, -e + .020, u - .036, .28, .15, i ? 0 : 2, kFull[age] * s.there, own, Aged({.98f, .96f, .93f}, age));
  }
  // now and then something still lies on the belt
  Rng own(s.look ^ 0x5bd1e995u);
  const double lies = own(), bar = own();
  if (age < 2 && lies < .30) GoodsRow(p, b.On(-.13, deck + .0008, -.30).Turned(own.Range(-.5, .5)), -.13, .13, .24, .12, 0, .8, own, Aged({.98f, .96f, .93f}, age), 1, true);
  if (age < 3) { const double z = lies < .30 ? -.02 : bar * .5 - .55; const Base q = b.On((x0 + x1) / 2, deck + .0008, z).Turned(own.Range(-.12, .12)); Wedge(m, q, -.17, .17, {{-.021, 0}, {-.004, .034}, {.004, .034}, {.021, 0}}, 8); }

  // the place of who takes the money: a board on a cupboard, the drawer, the keys and a screen on its stalk
  Writer g = W(p, Surface::Gloss);
  Paint(g, Aged(kPlastic, age));
  Bar(k, b, e, 0, 0, u - .05, .09, v - .12, false, 1 | 4 | 8);
  Bar(c, b, e, .09, -.02, u - .015, .68, v - .10, false, 1 | 4 | 8);
  Soft(k, b, e, .68, -.03, u, .70, v - .09, .006);
  Bar(g, b, u - .015, .555, .05, u - .004, .660, .47, false, 1);
  Bolt(st, b.At(u - .004, .610, .41), b.Dir(1, 0, 0), .010, .004);
  const Base hand = b.On(u - .025, .70, .25).Turned(kPi / 2); // z away from the hand
  Wedge(g, hand, -.17, .17, {{0, 0}, {0, .012}, {.165, .040}, {.165, 0}}, 8);
  Keys(p, hand.On(0, .012, 0).Tip(-std::atan2(.028, .165)).On(0, 0, .008), .32, .148, 10, 4, age);
  Tube(st, b.At(e + .045, .70, .52), b.At(e + .045, 1.08, .52), .015, .015, 12);
  Tube(k, b.At(e + .045, .70, .52), b.At(e + .045, .712, .52), .040, .036, 14);
  Disc(k, b.At(e + .045, .712, .52), {0, 1, 0}, .036, 14);
  const Base head = b.On(e + .045, 1.07, .52).Turned(kPi / 2).Tip(.12);
  Screen(g, k, head, -.145, 0, .145, .235, -.060, .018, .055);
  Wedge(g, head, -.115, .115, {{-.005, .022}, {-.005, .215}, {.125, .180}, {.125, .045}}, 1);
  Bar(g, head, -.127, .018, -.006, .127, .217, -.005, false, 63 & ~32);
  // what is to pay, on a stalk of its own
  Tube(st, b.At(e - .009, h - .031, .345), b.At(e - .009, 1.27, .345), .009, .009, 10);
  Screen(g, k, b.On(e - .009, 1.27, .345).Turned(-kPi / 2), -.105, 0, .105, .072, -.016, .010, .034);
  Bar(g, b.On(e - .009, 1.27, .345).Turned(-kPi / 2), -.095, .010, .010, .095, .062, .012, false, 63 & ~32);
  // the strip of paper
  Bar(g, b, e + .035, .70, -.022, u - .075, .815, .060, false, 4);
  Bar(k, b, e + .050, .815, .008, u - .090, .8165, .028, false, 4);
  Slip(p, b.On((e + u - .040) / 2, .8165, .018).Turned(kPi), .075, .13, age);

  // the lamp with the number of the lane
  const double lx = u * .6, lz = v - .16;
  Tube(st, b.At(lx, .70, lz), b.At(lx, 2.044, lz), .018, .018, 12);
  Tube(k, b.At(lx, .70, lz), b.At(lx, .715, lz), .038, .034, 14);
  Writer l = W(p, Surface::SignBox);
  Paint(l, Aged({.86f, .74f, .40f}, age));
  l.a = age == 0 ? 1.f : 0.f;
  const Base box = b.On(lx, 2.05, lz);
  Bar(l, box, -.11, 0, -.11, .11, .22, .11, true, 4 | 8);
  for (size_t i = (l.b.Verts() - 16) * 2; i < l.b.uv0.size(); i += 2) { l.b.uv0[i] = .004f; l.b.uv0[i + 1] = .04f; } // plain light
  for (double y : {-.006, .22}) Bar(k, box, -.113, y, -.113, .113, y + .006, .113, false, 0);
  LaneNumber(p, box.On(0, .042, .1112), s.number, .136);
  Base back = box.On(0, .042, -.1112);
  back.x = b.Dir(-1, 0, 0); back.z = b.Dir(0, 0, -1);
  LaneNumber(p, back, s.number, .136);
}

} // namespace parts
} // namespace mesh
} // namespace yr
