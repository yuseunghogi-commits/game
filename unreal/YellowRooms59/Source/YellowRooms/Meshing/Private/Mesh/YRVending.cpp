#include "YRVending.h"

#include "YRCloth.h"
#include "YRDressing.h"
#include "YRShopWindow.h"

namespace yr {
namespace mesh {
namespace parts {

namespace {
constexpr Tint kPlain{1, 1, 1}, kBlack{.045f, .045f, .048f}, kSteel{.60f, .60f, .58f}, kLining{.60f, .61f, .60f};

/** Things with something printed on them, and beside them things of one colour, all of the sheet of wrappers: only it shines of itself. */
struct Wrapped {
  Writer w;
  const Base& f;
  size_t from = 0; // where what is of one colour began
  Wrapped(Piece& p, const Base& f_) : w(W(p, Surface::Display)), f(f_) {}

  /** From here on: of one colour. */
  Writer& One(Tint t, double k = 1) { Paint(w, t, k); from = w.b.Verts(); return w; }
  /** Its picture is the blank place, on which it is laid so small that it does not leave it. */
  void Done() {
    const SheetPlace o = PrintedAt(Printed::Blank);
    for (size_t i = from; i < w.b.Verts(); ++i) {
      const V3 q = Sub({w.b.pos[i * 3], w.b.pos[i * 3 + 1], w.b.pos[i * 3 + 2]}, f.o);
      const double a = Dot(q, f.x) + .31 * Dot(q, f.z), e = Dot(q, f.y) + .37 * Dot(q, f.z);
      w.b.uv0[i * 2] = static_cast<float>(o.x0 + (o.x1 - o.x0) * (.5 + .10 * a));
      w.b.uv0[i * 2 + 1] = static_cast<float>(o.y0 + (o.y1 - o.y0) * (.3 + .10 * e));
    }
  }
  /** A flat picture: its middle, half of it to the right and half of it down. */
  void Sheet_(V3 m, V3 right, V3 down, V3 n, SheetPlace o) {
    const V3 p[4] = {Add(Add(m, right, -1), down, -1), Add(Add(m, right), down, -1), Add(Add(m, right), down), Add(Add(m, right, -1), down)};
    Face(w, p, n, {o.x0, o.y0, o.x1, o.y0, o.x1, o.y1, o.x0, o.y1}, {1, 1, 1, 1});
  }
  /** One ring of something turned, round about b's y: from (r0, y0) up to (r1, y1), a wrapper round it or none. */
  void Ring(const Base& b, double r0, double y0, double r1, double y1, int n, const SheetPlace* o = nullptr, double v0 = 0, double v1 = 1) {
    const double l = std::hypot(r1 - r0, y1 - y0), out = (y1 - y0) / l, up = (r0 - r1) / l;
    for (int j = 0; j < 2; ++j) for (int i = 0; i <= n; ++i) {
      const double a = 2 * kPi * i / n - kPi, s = std::sin(a), c = std::cos(a), r = j ? r1 : r0;
      w.Push(b.At(r * s, j ? y1 : y0, r * c), b.Dir(out * s, up, out * c), o ? o->x0 + (o->x1 - o->x0) * i / n : 0, o ? o->y0 + (o->y1 - o->y0) * (j ? v1 : v0) : 0);
    }
    w.Net(n + 1, 2);
  }

  // -------------------------------------------------------------- what is sold; b under its middle, its face towards z
  void Can(const Base& b, int k, int n) {
    const SheetPlace o = PrintedAt(Printed::Can, k);
    Paint(w, kPlain);
    Ring(b, .0330, .007, .0330, .101, n, &o, 1, 0);
    One(kSteel, 1.25);
    Ring(b, .0240, 0, .0330, .007, n);
    Ring(b, .0330, .101, .0272, .1115, n);
    Ring(b, .0272, .1115, .0262, .1145, n);
    Ring(b, .0262, .1145, .0250, .1115, n);
    Ring(b, .0250, .1115, 0, .1115, n);
    Done();
  }
  void Bottle(const Base& b, int k, int n) {
    static const Tint drink[8] = {{.62f, .72f, .78f}, {.66f, .46f, .12f}, {.76f, .50f, .30f}, {.060f, .034f, .026f}, {.42f, .030f, .055f}, {.50f, .34f, .20f}, {.70f, .74f, .70f}, {.36f, .19f, .06f}};
    static const Tint cap[8] = {{.10f, .26f, .60f}, {.24f, .46f, .14f}, {.80f, .36f, .22f}, {.56f, .05f, .05f}, {.86f, .84f, .80f}, {.42f, .24f, .13f}, {.80f, .66f, .10f}, {.24f, .13f, .06f}};
    const SheetPlace o = PrintedAt(Printed::Bottle, k);
    const Tint t = drink[k & 7];
    Paint(w, kPlain);
    Ring(b, .0326, .078, .0326, .150, n, &o, .90, .10);
    One(t);
    Ring(b, .0250, 0, .0322, .008, n);
    Ring(b, .0322, .008, .0322, .074, n);
    Ring(b, .0322, .074, .0326, .078, n);
    Ring(b, .0326, .150, .0300, .166, n);
    Ring(b, .0300, .166, .0190, .192, n);
    Ring(b, .0190, .192, .0128, .206, n);
    Done();
    One(cap[k & 7]);
    Ring(b, .0128, .206, .0150, .207, n);
    Ring(b, .0150, .207, .0146, .222, n);
    Ring(b, .0146, .222, 0, .2235, n);
    Done();
  }
  /** Puffed up, creased towards its welds. */
  void Bag(const Base& b, int k, uint32_t look, bool rough) {
    const SheetPlace o = PrintedAt(Printed::Bag, k);
    const double half = .0615, high = .172, thick = .024, turn = Hash01(static_cast<int>(look % 7919u), 1, 611) * 7;
    const auto At = [&](double u, double v) -> V3 {
      const double a = 2 * u - 1, e = std::min(1.0, std::max(0.0, (v - .055) / .89)), swell = std::pow(std::max(0.0, 1 - std::pow(std::fabs(a), 2.4)), .60) * std::pow(std::sin(kPi * e), .48);
      const double crease = .0030 * std::sin(a * 17 + 3.1 * std::sin(v * 5 + turn) + turn) * std::pow(std::fabs(2 * v - 1), 2.5) + .0022 * std::sin(a * 5.3 + v * 9.1 + turn * 1.7) * std::sin(v * 13 - a * 3 + turn);
      const double in = 1 - .055 * std::pow(std::sin(kPi * e), .8);
      return {half * a * in, high * (1 - v), thick * swell + crease * std::min(1.0, swell * 3) + .0012};
    };
    const int nu = rough ? 7 : 12, nv = rough ? 8 : 15;
    std::vector<double> us, vs;
    for (int i = 0; i <= nu; ++i) us.push_back(.5 - .5 * std::cos(kPi * (.12 + .76 * i / nu)) / std::cos(kPi * .12)); // closer together towards its sides
    vs = {0, .05};
    for (int i = 1; i < nv; ++i) vs.push_back(.05 + .90 * (.5 - .5 * std::cos(kPi * i / nv)));
    vs.push_back(.95);
    vs.push_back(1);
    us.front() = 0;
    us.back() = 1;
    Paint(w, kPlain);
    Drawn(w, b, us, vs, At, [](double, double) { return 1.0; }, [&](double u, double v) { return plan::P2{o.x0 + (o.x1 - o.x0) * u, o.y0 + (o.y1 - o.y0) * v}; });
  }
  /** A bar standing on its end: one reads it upwards. */
  void Stick(const Base& b, int k, bool rough) {
    const SheetPlace o = PrintedAt(Printed::Bar, k);
    const double half = .0205, high = .150, thick = .0105;
    const auto At = [&](double u, double v) -> V3 {
      const double a = std::fabs(2 * u - 1), e = std::fabs(2 * v - 1), flat = std::pow(std::max(0.0, 1 - std::pow(a, 5)), .5) * std::pow(std::max(0.0, 1 - std::pow(std::min(1.0, e / .90), 9)), .5);
      return {half * (2 * u - 1), high * (1 - v), thick * flat + .0010 + .0004 * std::sin(v * 61) * (1 - a) * flat};
    };
    const std::vector<double> us = rough ? std::vector<double>{0, .12, .5, .88, 1} : std::vector<double>{0, .05, .14, .32, .68, .86, .95, 1}, vs = rough ? std::vector<double>{0, .06, .12, .88, .94, 1} : std::vector<double>{0, .045, .055, .08, .13, .30, .5, .70, .87, .92, .945, .955, 1};
    Paint(w, kPlain);
    Drawn(w, b, us, vs, At, [](double, double) { return 1.0; }, [&](double u, double v) { return plan::P2{o.x0 + (o.x1 - o.x0) * (1 - v), o.y0 + (o.y1 - o.y0) * u}; });
  }
  void Carton(const Base& b, int k) {
    const SheetPlace o = PrintedAt(Printed::Carton, k);
    const double u = .032, h = .118, d = .021, e = (o.x1 - o.x0) * .04;
    Paint(w, kPlain);
    Sheet_(b.At(0, h / 2, d), b.Dir(u, 0, 0), b.Dir(0, -h / 2, 0), b.z, o);
    for (double s : {-1.0, 1.0}) Sheet_(b.At(s * u, h / 2, 0), b.Dir(0, 0, -s * d), b.Dir(0, -h / 2, 0), b.Dir(s, 0, 0), {o.x0 + e, o.y0, o.x0 + 2 * e, o.y1});
    Sheet_(b.At(0, h, 0), b.Dir(u, 0, 0), b.Dir(0, 0, d), b.y, {o.x0 + e, o.y0 + (o.y1 - o.y0) * .015, o.x1 - e, o.y0 + (o.y1 - o.y0) * .03});
  }
  /** The wire that pushes them forward when it turns, seen from its front end: `turns` of it, towards the back. */
  void Coil(const Base& b, double r, double pitch, double turns) {
    constexpr int kRound = 14;
    constexpr double kWire = .0017;
    const int n = static_cast<int>(std::lround(turns * kRound));
    One(kSteel, .85);
    for (int i = 0; i <= n; ++i) {
      const double a = 2 * kPi * i / kRound + .6, s = std::sin(a), c = std::cos(a), z = -pitch * i / kRound;
      for (int k = 0; k <= 4; ++k) {
        const double q = kPi / 2 * k, out = std::cos(q), on = std::sin(q);
        w.Push(b.At((r + kWire * out) * c, r + (r + kWire * out) * s, z + kWire * on), b.Dir(out * c, out * s, on), 0, 0);
      }
    }
    w.Net(5, n + 1);
    Done();
  }
};

/** Light and shade within a box that is open to the front and lit along both sides of its opening. */
void Inside(Buffer& b, size_t from, const Base& f, double x0, double x1, double deep) {
  for (size_t i = from; i < b.Verts(); ++i) {
    const V3 q = Sub({b.pos[i * 3], b.pos[i * 3 + 1], b.pos[i * 3 + 2]}, f.o), n{b.nrm[i * 3], b.nrm[i * 3 + 1], b.nrm[i * 3 + 2]};
    const double x = Dot(q, f.x), z = Dot(q, f.z), side = std::min(x - x0, x1 - x);
    const double falls = std::max(0.0, .40 * Dot(n, f.y) + .90 * Dot(n, f.z)), to = std::max(0.0, x < (x0 + x1) / 2 ? -Dot(n, f.x) : Dot(n, f.x));
    const double k = (.40 + .60 * falls + .30 * to * std::exp(-std::max(0.0, side) / .12)) * std::exp(std::min(0.0, z + .07) / deep);
    for (size_t c = 0; c < 3; ++c) b.col[i * 4 + c] = static_cast<float>(std::min(1.0, b.col[i * 4 + c] * k));
  }
}

enum class Kind : uint8_t { Bags, Bars, Boxes, Cans, Bottles };
struct Tray { Kind kind; double high; int across; double r, pitch, deep; }; // its height, how many side by side, its coils, half a thing's depth
Tray TrayOf(Kind k) {
  switch (k) {
    case Kind::Bags: return {k, .212, 5, .050, .058, .026};
    case Kind::Bars: return {k, .184, 9, .027, .032, .011};
    case Kind::Boxes: return {k, .150, 8, .032, .052, .022};
    case Kind::Cans: return {k, .152, 8, .036, .074, .033};
    default: return {k, .260, 8, .036, .074, .033};
  }
}
} // namespace

void VendingMachine(Piece& p, const Vendor& v) {
  const Base& f = v.f;
  const int age = std::clamp(v.age, 0, 3);
  constexpr double kDoor = .050, kIn = .014, kFoot = .075;
  const double u = v.w / 2, x0 = -u + .050, x1 = u - .235, y0 = .585, y1 = v.h - .165, back = -v.d + .02;
  Rng r(Hash(v.look, 17, 610));
  Writer c = W(p, Surface::Gloss), k = W(p, Surface::Gloss), m = W(p, Surface::Gloss);
  Paint(c, Aged(v.body, age), .94 + .10 * Hash01(static_cast<int>(v.look % 997u), 3, 612));
  Paint(k, kBlack);
  Paint(m, Aged(kSteel, age));
  const float shine = static_cast<float>(std::min(1.0, std::max(0.0, v.lit)));
  Wrapped g(p, f);

  // ---- the cabinet, a step back from its door, on a dark foot
  Bar(c, f, -u, kFoot, back, u, v.h, -kDoor - .010, true, 32);
  Bar(k, f, -u + .012, kFoot + .010, -kDoor - .010, u - .012, v.h - .012, -kDoor, true, 32 | 16);
  Bar(k, f, -u + .04, 0, back + .04, u - .04, kFoot, -kDoor - .03, false, 8 | 4);
  for (double x : {-u + .07, u - .07}) Bar(m, f, x - .02, 0, -kDoor - .03, x + .02, kFoot, -kDoor - .012, true, 8 | 4);
  // vents low down on its sides
  for (double e : {-1.0, 1.0}) {
    Base q = f.On(e * u, 0, 0);
    q.x = f.Dir(0, 0, -e);
    q.z = f.Dir(e, 0, 0);
    const double mid = -e * (back + .22);
    for (int j = 0; j < 7; ++j) Bar(k, q, mid - .13, .20 + .030 * j, 0, mid + .13, .210 + .030 * j, .0012, false, 16);
  }

  // ---- its door: a frame round the pane, everything else beside and below it
  const int whole = 16;
  Bar(c, f, -u, kFoot, -kDoor, x0, v.h, 0, true, whole);
  Bar(c, f, x1, kFoot, -kDoor, u, v.h, 0, true, whole);
  Bar(c, f, x0, kFoot, -kDoor, x1, y0, 0, false, whole | 1 | 2);
  Bar(c, f, x0, y1, -kDoor, x1, v.h, 0, false, whole | 1 | 2);
  for (double e : {0.0, 1.0}) { // rubber round the pane
    const double x = e > 0 ? x1 : x0, y = e > 0 ? y1 : y0, s = e > 0 ? -1 : 1;
    Bar(k, f, std::min(x, x + s * .012), y0, -kIn - .006, std::max(x, x + s * .012), y1, .003, true, 16);
    Bar(k, f, x0 + .012, std::min(y, y + s * .012), -kIn - .006, x1 - .012, std::max(y, y + s * .012), .003, false, 16 | 1 | 2);
  }
  const bool smashed = age == 3 && r.Chance(.45);
  if (!smashed) Glazing(p, f, x0 + .012, y0 + .012, x1 - .012, y1 - .012, -kIn, false);

  // ---- what is behind it
  const size_t inside = g.w.b.Verts();
  g.w.a = shine * .46f;
  const double zb = -.47, zf = -kDoor;
  {
    Writer& w = g.One(Aged(kLining, age));
    const auto Wall = [&](V3 a, V3 b, V3 d, V3 e, V3 n) { Face(w, {a, b, d, e}, n, {0, 0, 0, 0, 0, 0, 0, 0}, {1, 1, 1, 1}); };
    Wall(f.At(x0, y0, zb), f.At(x1, y0, zb), f.At(x1, y1, zb), f.At(x0, y1, zb), f.z);
    for (double e : {0.0, 1.0}) {
      const double x = e > 0 ? x1 : x0;
      constexpr double kCut[] = {0, .10, .24, 1};
      for (int j = 0; j < 3; ++j) { const double za = zf + (zb - zf) * kCut[j], ze = zf + (zb - zf) * kCut[j + 1]; Wall(f.At(x, y0, ze), f.At(x, y0, za), f.At(x, y1, za), f.At(x, y1, ze), f.Dir(e > 0 ? -1 : 1, 0, 0)); }
    }
    Wall(f.At(x0, y1, zb), f.At(x1, y1, zb), f.At(x1, y1, zf), f.At(x0, y1, zf), f.Dir(0, -1, 0));
    Wall(f.At(x0, y0, zb), f.At(x1, y0, zb), f.At(x1, y0, zf), f.At(x0, y0, zf), f.y);
    g.Done();
  }
  static const std::vector<Kind> sells[3] = {{Kind::Bags, Kind::Bags, Kind::Bars, Kind::Boxes, Kind::Bottles}, {Kind::Bottles, Kind::Bottles, Kind::Cans, Kind::Cans, Kind::Bottles}, {Kind::Bags, Kind::Bars, Kind::Bags, Kind::Boxes, Kind::Boxes, Kind::Cans}};
  const std::vector<Kind>& trays = sells[v.look % 3];
  double all = 0;
  for (Kind t : trays) all += TrayOf(t).high;
  const double more = (y1 - y0 - .035 - all) / static_cast<double>(trays.size());
  constexpr double kThere[4] = {.95, .74, .20, .05};
  double top = y1 - .012;
  for (size_t row = 0; row < trays.size(); ++row) {
    const Tray t = TrayOf(trays[row]);
    const double y = top - t.high - more;
    top = y;
    Writer& s = g.One(Aged({.36f, .37f, .37f}, age));
    Bar(s, f, x0 + .003, y - .010, zb + .002, x1 - .003, y, zf - .004, false, 1 | 2 | 16);
    g.Done();
    Writer& rail = g.One(Aged({.74f, .74f, .71f}, age));
    Bar(rail, f, x0 + .003, y - .030, zf - .004, x1 - .003, y + .004, zf + .002, false, 16);
    g.Done();
    const double one = (x1 - x0 - .012) / t.across;
    int last = -1;
    for (int i = 0; i < t.across; ++i) {
      Rng own(Hash(v.look, static_cast<uint32_t>(row) * 16 + static_cast<uint32_t>(i), 613));
      const double x = x0 + .006 + one * (i + .5), luck = own();
      const int again = own.Int(3), other = own.Int(64);
      int what = again == 0 && last >= 0 && age < 2 ? last : other; // now and then two columns of the same
      last = what;
      Paint(g.w, Aged(kPlain, age));
      g.Sheet_(f.At(x, y - .0135, zf + .0032), f.Dir(std::min(.020, one * .42), 0, 0), f.Dir(0, -.0105, 0), f.z, PrintedAt(Printed::Card, static_cast<int>(row) * 8 + i));
      if (i) { Writer& w = g.One(kSteel, .8); Bar(w, f, x - one / 2 - .0008, y, zb + .03, x - one / 2 + .0008, y + .022, zf - .010, false, 4 | 16); g.Done(); }
      const bool there = luck < kThere[age];
      g.Coil(f.On(x, y + .004, zf - .012), std::min(t.r, one / 2 - .005), t.pitch, there ? 2.2 : 4.2);
      if (!there) continue;
      const int deep = t.kind == Kind::Bars ? 3 : 2;
      for (int n = 0; n < deep; ++n) {
        const double lean = own.Range(-.05, .05), turn = own.Range(-.5, .5), z = zf - .014 - t.pitch * (n + .5) - t.deep * .1;
        const Base at = f.On(x + lean * .02, y + .0045, z).Roll(lean * (t.kind == Kind::Bags || t.kind == Kind::Bars ? 1 : 0));
        const int round = n ? 12 : 18;
        switch (t.kind) {
          case Kind::Bags: g.Bag(at, what, v.look + static_cast<uint32_t>(row * 64) + static_cast<uint32_t>(i * 4 + n), n > 0); break;
          case Kind::Bars: g.Stick(at, what, n > 0); break;
          case Kind::Boxes: g.Carton(at, what); break;
          case Kind::Cans: g.Can(at.Turned(turn), what, round); break;
          default: g.Bottle(at.Turned(turn), what, round); break;
        }
      }
    }
  }
  Inside(g.w.b, inside, f, x0, x1, .20);
  // the tubes that light it, behind the frame on both sides
  g.w.a = shine;
  for (double e : {0.0, 1.0}) {
    const double x = e > 0 ? x1 - .009 : x0 + .009;
    Writer& w = g.One(shine > 0 ? Tint{.98f, 1.0f, .97f} : Tint{.60f, .61f, .58f});
    Tube(w, f.At(x, y0 + .03, zf + .010), f.At(x, y1 - .03, zf + .010), .006, .006, 7);
    g.Done();
  }

  // ---- the sign over the pane, lit from behind, and the wave below it
  g.w.a = shine * .55f;
  Paint(g.w, Aged(kPlain, age));
  g.Sheet_(f.At((x0 + x1) / 2, (y1 + v.h) / 2 + .006, .0025), f.Dir((x1 - x0) / 2 - .012, 0, 0), f.Dir(0, -(v.h - y1) / 2 + .022, 0), f.z, PrintedAt(Printed::Header, v.look % 3 == 1 ? 0 : 2));
  g.w.a = 0;
  const SheetPlace wave = PrintedAt(Printed::Decal);
  g.Sheet_(f.At((x0 + x1) / 2, (kFoot + y0) / 2 - .004, .0015), f.Dir((x1 - x0) / 2 - .010, 0, 0), f.Dir(0, -(y0 - kFoot) / 2 + .022, 0), f.z, wave);

  // ---- where it lets things fall
  const double ax = x0 + .055, ex = x1 - .055, ay = .205, ey = .410;
  Bar(m, f, ax - .014, ay - .014, .0015, ex + .014, ey + .014, .010, false, 16);
  Writer dark = W(p, Surface::HoleDark);
  Face(dark, {f.At(ax, ay, .0104), f.At(ex, ay, .0104), f.At(ex, ey, .0104), f.At(ax, ey, .0104)}, f.z, {ax, -ay, ex, -ay, ex, -ey, ax, -ey}, {1, 1, 1, 1});
  { // its flap, pushed in a little, or hanging where it was left
    const Base q = f.On(0, ey - .004, .012).Tip(age == 3 ? -.42 : -.035);
    Bar(k, q, ax + .004, -(ey - ay) + .012, -.004, ex - .004, 0, 0, false, 16 | 8);
    Bar(m, q, (ax + ex) / 2 - .09, -.115, 0, (ax + ex) / 2 + .09, -.100, .0025, false, 16);
  }

  // ---- the side where one pays
  const double a = x1 + .030, e = u - .028, mid = (a + e) / 2;
  Bar(k, f, a, .985, 0, e, 1.545, .0035, true, 16);
  Bar(m, f, a + .012, 1.452, .0035, e - .012, 1.520, .0055, false, 16);
  g.w.a = shine;
  Paint(g.w, kPlain, shine > 0 ? 1 : .22);
  g.Sheet_(f.At(mid, 1.486, .0060), f.Dir((e - a) / 2 - .020, 0, 0), f.Dir(0, -.026, 0), f.z, PrintedAt(Printed::Screen, static_cast<int>(v.look >> 4) & 1));
  g.w.a = 0;
  { // sixteen keys
    constexpr double kStep = .0335, kKey = .0137;
    Writer& w = g.w;
    for (int j = 0; j < 16; ++j) {
      const double x = mid + (j % 4 - 1.5) * kStep, y = 1.405 - (j / 4) * kStep;
      const double worn = 1 - .18 * Hash01(static_cast<int>(v.look % 997u), j, 614) * age;
      g.One(Aged({.52f, .52f, .50f}, age));
      Bar(w, f, x - kKey, y - kKey, .0035, x + kKey, y + kKey, .0085, false, 16 | 32);
      g.Done();
      Paint(w, Aged(kPlain, age), worn);
      g.Sheet_(f.At(x, y, .0085), f.Dir(kKey, 0, 0), f.Dir(0, -kKey, 0), f.z, PrintedAt(Printed::Key, j));
    }
  }
  { // where it takes a note, with a green eye; where it takes a coin; the button that gives it back
    Shaped(m, f.On(0, 1.172, .0035), a + .022, e - .022, {{.004, 0}, {.018, .010}, {.024, .030}, {.018, .050}, {.004, .060}});
    Bar(k, f, a + .034, 1.200, .0030, e - .034, 1.2045, .0295, false, 16);
    g.w.a = shine;
    Writer& w = g.One(shine > 0 ? Tint{.10f, .95f, .40f} : Tint{.05f, .16f, .09f});
    Bar(w, f, a + .034, 1.240, .0035, e - .034, 1.2445, .0050, false, 16);
    g.Done();
    g.w.a = 0;
    Bar(m, f, mid - .058, 1.045, .0035, mid - .006, 1.130, .0060, true, 16);
    Bar(k, f, mid - .034, 1.066, .0060, mid - .030, 1.108, .0064, true, 16);
    const Base knob = f.On(mid + .036, 1.088, .0035).Tip(kPi / 2);
    Lathe(m, knob, {{.0170, 0}, {.0170, .004}, {.0125, .006}, {.0125, .014}, {.0105, .016}, {0, .016}}, 20);
  }
  { // the lock of its door, and the cup where change falls
    const Base lock = f.On(a + .012, .870, 0).Tip(kPi / 2);
    Lathe(m, lock, {{.0170, 0}, {.0165, .004}, {.0120, .005}, {.0115, .009}, {0, .009}}, 20);
    Bar(k, f, a + .012 - .0012, .863, .009, a + .012 + .0012, .877, .0093, true, 16);
    Bar(m, f, mid - .050, .560, 0, mid + .050, .665, .007, false, 16);
    Face(dark, {f.At(mid - .038, .572, .0074), f.At(mid + .038, .572, .0074), f.At(mid + .038, .648, .0074), f.At(mid - .038, .648, .0074)}, f.z, {-.038, -.572, .038, -.572, .038, -.648, -.038, -.648}, {1, 1, 1, 1});
    const Base lid = f.On(mid, .646, .009).Tip(-.22);
    Bar(m, lid, -.036, -.062, -.002, .036, 0, 0, false, 16);
  }
  const double told = r();
  if (age > 0 && (shine <= 0 || told < .2)) { // somebody has stuck a note on it
    const double lean = r.Range(-.09, .09);
    Base q = f.On(told < .5 ? mid : (x0 + x1) / 2 + .08, told < .5 ? .775 : 1.22, told < .5 ? .0015 : .0010).Roll(lean);
    if (told >= .5 && smashed) q = f.On(mid, .775, .0015).Roll(lean);
    Paint(g.w, Aged(kPlain, age));
    g.Sheet_(q.At(0, 0, 0), q.Dir(.066, 0, 0), q.Dir(0, -.066, 0), f.z, PrintedAt(Printed::Notice));
  }
  // what runs down it once nobody wipes it any more
  if (age >= 2) for (int j = 0; j < 3; ++j) {
    const double x = r.Range(-u + .08, u - .08), l = r.Range(.10, .22), wide = r.Range(.03, .07), strong = r.Range(.25, .55);
    Mark(p, j == 0 ? kStainRustRun : kStainRun, f.At(x, y0 - .02 - l, .0020), f.Dir(wide, 0, 0), f.Dir(0, -l, 0), f.z, strong);
  }
  Under(p, f.On(0, 0, (back) / 2), v.w - .06, v.d - .06);
}

void TicketBooth(Piece& p, const Kiosk& v) {
  const Base& b = v.b;
  const int age = std::clamp(v.age, 0, 3);
  constexpr double kLedge = 1.02, kPost = .045, kTop = 2.08, kWood = .028;
  const double u = v.w / 2, d = v.d / 2;
  Rng r(Hash(v.look, 23, 620));
  Writer w = W(p, Surface::Panelling), m = W(p, Surface::Gloss), k = W(p, Surface::Gloss), o = W(p, Surface::Wood);
  Paint(w, Aged(v.wood, age));
  Paint(m, Aged(v.metal, age));
  Paint(k, kBlack);
  Paint(o, Aged({.34f, .20f, .12f}, age));
  const float shine = static_cast<float>(std::min(1.0, std::max(0.0, v.lit)));

  // ---- walls to the elbow, from without and from within; its door at the back stands ajar, and later wide open
  const double door = .33;
  Bar(m, b, -u - .006, 0, -d - .006, u + .006, .09, d + .006, false, 4 | 8);
  Bar(w, b, -u, .09, d - kWood, u, kLedge - .03, d, true, 4 | 8);
  for (double e : {-1.0, 1.0}) {
    Bar(w, b, e > 0 ? u - kWood : -u, .09, -d, e > 0 ? u : -u + kWood, kLedge - .03, d - kWood, true, 4 | 8 | 32);
    Bar(w, b, e > 0 ? door : -u + kWood, .09, -d, e > 0 ? u - kWood : -door, kLedge - .03, -d + kWood, true, 4 | 8 | (e > 0 ? 2 : 1));
  }
  { const Base q = b.On(-door, 0, -d + .002).Turned(age >= 2 ? 1.1 : -.10); // into the booth, where nobody bumps into it
    Bar(w, q, 0, .06, 0, 2 * door - .008, 1.98, kWood, true, 0); Tube(m, q.At(2 * door - .06, 1.0, -.03), q.At(2 * door - .06, 1.12, -.03), .008, .008, 9); for (double y : {1.0, 1.12}) Tube(m, q.At(2 * door - .06, y, 0), q.At(2 * door - .06, y, -.03), .008, .008, 9); }
  Bar(o, b, -u + kWood, 0, -d + kWood, u - kWood, .028, d - kWood, false, 4);
  // ---- the ledge one leans on: brass-edged wood, worn in the middle
  Shaped(o, b.On(0, kLedge - .03, d - .07), -u - .05, u + .05, {{.150, 0}, {.160, .006}, {.160, .024}, {.152, .030}});
  Bar(m, b, -u - .052, kLedge - .022, d + .088, u + .052, kLedge - .008, d + .093, false, 0);
  Bar(o, b, -u + kWood, .80, d - .46, u - kWood, .83, d - kWood, false, 0); // and the one behind it
  // ---- posts, the pane between them, and the round hole to speak through
  for (double e : {-1.0, 1.0}) for (double z : {-d + kPost / 2, d - kPost / 2}) {
    const double x = e * (u - kPost / 2);
    Bar(m, b, x - kPost / 2, z > 0 ? kLedge : kLedge - .03, z - kPost / 2, x + kPost / 2, kTop, z + kPost / 2, true, 4 | 8);
  }
  const double zg = d - kPost / 2, xg = u - kPost, high = kTop - .02;
  constexpr double kSay = 1.50, kRound = .105, kSlot = .06;
  Bar(m, b, -xg, high - .02, zg - .012, xg, high + .02, zg + .012, false, 1 | 2);
  for (double x : {-xg, .30}) { // the front: a pane on either side of a middle one with a gap at its foot
    const double to = x < 0 ? -.30 : xg;
    Glazing(p, b, x + (x < 0 ? 0 : .012), kLedge, to - (x < 0 ? .012 : 0), high - .02, zg, true);
  }
  for (double x : {-.30, .30}) Bar(m, b, x - .012, kLedge, zg - .012, x + .012, high - .02, zg + .012, true, 4 | 8);
  Bar(m, b, -.288, kLedge + kSlot, zg - .008, .288, kLedge + kSlot + .016, zg + .008, false, 1 | 2);
  const bool gone = age == 3 && r.Chance(.5);
  if (!gone) Glazing(p, b, -.288, kLedge + kSlot + .016, .288, high - .02, zg, true);
  for (double e : {-1.0, 1.0}) { Base q = b.On(e * (u - kPost / 2), 0, 0); q.x = b.Dir(0, 0, -e); q.z = b.Dir(e, 0, 0); Glazing(p, q, -d + kPost, kLedge - .03, d - kPost, high, 0, true); Bar(m, q, -d + kPost, high, -.012, d - kPost, high + .02, .012, false, 1 | 2); }
  if (!gone) {
    const SheetPlace o1 = PrintedAt(Printed::Speaker);
    for (double s : {1.0, -1.0}) {
      Base q = b.On(0, kSay, zg + s * .004);
      if (s < 0) { q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); }
      Lathe(m, q.Tip(kPi / 2), {{kRound + .012, 0}, {kRound + .012, .006}, {kRound + .004, .012}, {kRound - .004, .012}, {kRound - .006, .004}}, 36);
      Writer g = W(p, Surface::Display);
      Paint(g, Aged({.86f, .80f, .62f}, age));
      g.a = 0;
      constexpr int kSides = 32;
      const double cx = (o1.x0 + o1.x1) / 2, cy = (o1.y0 + o1.y1) / 2, ru = (o1.x1 - o1.x0) * .47, rv = (o1.y1 - o1.y0) * .47;
      for (int j = 0; j < 2; ++j) for (int i = 0; i <= kSides; ++i) { const double t = 2 * kPi * i / kSides, l = j; g.Push(q.At(l * (kRound - .005) * std::sin(t), l * (kRound - .005) * std::cos(t), .004), q.z, cx + ru * l * std::sin(t), cy - rv * l * std::cos(t)); }
      g.Net(kSides + 1, 2);
    }
  }
  // ---- its roof, and under it a lamp that somebody left on
  Bar(m, b, -u - .02, kTop, -d - .02, u + .02, kTop + .035, d + .02, false, 0);
  Bar(w, b, -u, kTop + .035, -d, u, v.h - .03, d, false, 4 | 8);
  Shaped(m, b.On(0, v.h - .03, 0), -u - .03, u + .03, {{d + .03, 0}, {d + .03, .018}, {d + .012, .030}, {0, .030}});
  {
    Writer s = W(p, Surface::ShadeGlass), dull = W(p, Surface::Plaster);
    Paint(dull, {.62f, .58f, .48f});
    Writer& shade = shine > 0 ? s : dull;
    if (shine > 0) Paint(s, {1, 1, 1}, shine);
    Lathe(m, b.On(0, kTop - .030, -.10), {{.060, 0}, {.060, .010}, {.045, .030}}, 24);
    Lathe(shade, b.On(0, kTop - .118, -.10), {{0, 0}, {.050, .006}, {.076, .030}, {.080, .055}, {.066, .080}, {.050, .088}}, 28);
  }
  // ---- what it costs, over the ledge at the side; a curtain that shuts off its back
  {
    Wrapped on(p, b);
    const double x = -u + .36;
    const Base q = b.On(x, 1.70, zg - .030);
    Bar(o, q, -.165, -.165, -.014, .165, .165, .004, false, 0);
    Paint(on.w, Aged(kPlain, age));
    on.w.a = shine * .16f;
    on.Sheet_(q.At(0, 0, .0045), q.Dir(.150, 0, 0), q.Dir(0, -.150, 0), q.z, PrintedAt(Printed::Prices));
  }
  if (age < 3) {
    Writer s = W(p, Surface::Cloth);
    Paint(s, Aged({.40f, .055f, .070f}, age));
    Pleats g;
    g.folds = std::max(5, static_cast<int>((v.w - .1) / .085));
    g.deep = .030;
    g.look = v.look;
    g.both = true;
    g.points = 6;
    g.rows = 5;
    const double from = age == 2 ? .10 : -u + .06;
    Folds(s, b.On(0, 0, -d + .10), from, u - .06, .86, kTop - .06, g);
    Tube(m, b.At(-u + kPost, kTop - .05, -d + .10), b.At(u - kPost, kTop - .05, -d + .10), .007, .007, 9);
  }
  // ---- on the ledge behind: the plate the tickets come out of, a roll of them, a tray for coins, a stool to wait on
  const double desk = .83;
  {
    const Base q = b.On(.02, desk, d - .24);
    Soft(m, q, -.13, 0, -.09, .13, .040, .09, .012);
    Writer t = W(p, Surface::Paper);
    Paint(t, Aged({.94f, .80f, .70f}, age));
    for (int j = 0; j < 3; ++j) {
      Bar(k, q, -.090 + .075 * j - .024, .040, .035, -.090 + .075 * j + .024, .0405, .041, false, 4);
      if (j != 1 || age == 0) { // the next one looks out
        const Base s = q.On(-.090 + .075 * j, .041, .038).Tip(.35);
        Writer c = W(p, Surface::Plaster);
        Paint(c, Aged(j ? Tint{.78f, .52f, .42f} : Tint{.84f, .76f, .56f}, age));
        Bar(c, s, -.019, 0, -.0006, .019, .030, .0006, true, 4);
      }
    }
    Writer c = W(p, Surface::Plaster);
    Paint(c, Aged({.80f, .54f, .44f}, age));
    const Base roll = b.On(.34, desk, d - .26).Tip(kPi / 2);
    Lathe(c, roll.On(0, 0, -.055), {{.052, 0}, {.054, .004}, {.054, .034}, {.052, .038}, {.014, .038}, {.014, .030}, {0, .030}}, 26);
    const Base dish = b.On(-.34, desk, d - .24);
    Lathe(m, dish, {{.070, 0}, {.086, .016}, {.088, .020}, {.082, .020}, {.066, .005}, {0, .005}}, 28);
    if (age < 2) for (int j = 0; j < 5; ++j) { const double at = r.Range(0, 6.2), l = r.Range(.008, .046); Writer s = W(p, Surface::Gloss); Paint(s, j % 2 ? Tint{.56f, .38f, .18f} : Tint{.62f, .62f, .60f}); Lathe(s, dish.On(l * std::cos(at), .0055 + .0018 * j, l * std::sin(at)), {{.0105, 0}, {.0105, .0016}, {0, .0016}}, 14); }
  }
  {
    const double any = r.Range(-.25, .25), x = age >= 2 ? .26 + .3 * any : any; // out of the way of the door
    const Base q = b.On(x, .028, -.04).Turned(r.Range(0, 3));
    Lathe(m, q, {{.17, 0}, {.17, .010}, {.030, .024}, {.020, .040}, {.020, .52}}, 24);
    Writer s = W(p, Surface::Cloth);
    Paint(s, Aged({.36f, .06f, .07f}, age));
    Lathe(s, q, {{.150, .52}, {.172, .535}, {.176, .555}, {.165, .578}, {.120, .590}, {0, .594}}, 26);
  }
  // ---- what one gets here, over the front and the back, which shines
  Wrapped over(p, b);
  Paint(over.w, Aged({1, 1, 1}, age));
  over.w.a = shine;
  for (double z : {-1.0, 1.0}) {
    Base f = b.On(0, (kTop + .035 + v.h - .03) / 2, z * (d + .0015));
    if (z < 0) { f.x = b.Dir(-1, 0, 0); f.z = b.Dir(0, 0, -1); }
    over.Sheet_(f.o, f.Dir(u - .05, 0, 0), f.Dir(0, -.095, 0), f.z, PrintedAt(Printed::Header, 1));
  }
  Under(p, b, v.w - .04, v.d - .04);
}

} // namespace parts
} // namespace mesh
} // namespace yr
