#include "Mesh/YRMallMesh.h"

#include "YRFurniture.h"
#include "YRPlants.h"
#include "YRShopWindow.h"
#include "YRVending.h"

namespace yr {
namespace mesh {

using namespace parts;
using mall::Closed;
using mall::Level;
using mall::Thing;
using mall::Trade;
using plan::P2;
using plan::Poly;

namespace {

// ------------------------------------------------------------------ colours
constexpr Tint kPaint{.88f, .86f, .80f}, kPaper{.90f, .87f, .78f}, kIron{.090f, .095f, .10f}, kSteel{.52f, .53f, .52f}, kRust{.30f, .16f, .085f}, kLeaf{.90f, .98f, .84f}, kDry{1, .94f, .84f}, kMould{.17f, .19f, .13f};
constexpr float kOne[4] = {1, 1, 1, 1};
constexpr double kLetIn = .04; // m of wall behind a window that are worth letting it in

/** What a quarter was fitted out in: floor, the band along it, walls, what frames things, and the shade its frames have. */
struct Decor { Tint floor, edge, wall, trim, frame; };
const Decor& DecorOf(const Level& L, int zone) {
  static const Decor all[] = {
      {{.95f, .86f, .74f}, {.30f, .46f, .45f}, {.91f, .84f, .72f}, {.28f, .41f, .40f}, {.62f, .60f, .54f}},  // apricot and teal
      {{.91f, .88f, .78f}, {.30f, .41f, .30f}, {.90f, .87f, .76f}, {.27f, .36f, .27f}, {.60f, .46f, .20f}},  // cream, green and brass
      {{.92f, .82f, .79f}, {.52f, .33f, .35f}, {.91f, .84f, .81f}, {.44f, .29f, .31f}, {.66f, .62f, .60f}},  // rose
      {{.87f, .78f, .65f}, {.37f, .26f, .34f}, {.88f, .81f, .69f}, {.33f, .24f, .31f}, {.52f, .42f, .30f}},  // sand and plum
      {{.84f, .86f, .85f}, {.64f, .47f, .22f}, {.85f, .85f, .81f}, {.27f, .33f, .39f}, {.56f, .58f, .60f}}}; // grey and ochre
  return all[zone >= 0 ? L.zones[static_cast<size_t>(zone)].look % 5 : 4];
}

// ------------------------------------------------------------------ what grows
double Field(double x, double z, double cell, uint32_t salt) {
  const double u = x / cell, v = z / cell, i = std::floor(u), j = std::floor(v), a = (u - i) * (u - i) * (3 - 2 * (u - i)), b = (v - j) * (v - j) * (3 - 2 * (v - j));
  const double p = Hash01(i, j, salt), q = Hash01(i + 1, j, salt), r = Hash01(i, j + 1, salt), s = Hash01(i + 1, j + 1, salt);
  return (p + (q - p) * a) * (1 - b) + (r + (s - r) * a) * b;
}
struct Site {
  const Level& L;
  int age;
  std::vector<const mall::Sky*> skies; // that let the day in hereabouts
  Site(const Level& level, int when) : L(level), age(when) {}
  /** 0 to 1: how thick it lies on the floor. */
  double Moss(P2 q) const {
    if (age < 2) return 0;
    const double grown = .60 * Field(q.x, q.z, 6.3, 71) + .40 * Field(q.x, q.z, 1.9, 72), wall = std::max(0.0, 1 - L.map.Clear(q, .9) / .9);
    if (age == 2) return std::clamp((grown - .60) * 1.3 + .30 * wall, 0.0, .42);
    double day = 0;
    for (const mall::Sky* s : skies) { const P2 d = q - s->at; day = std::max(day, std::exp(-(d.x * d.x + d.z * d.z) / (s->hole ? 5.0 : 12.0))); }
    return std::clamp((grown - .47) * 2.4 + .42 * wall + .85 * day, 0.0, 1.0);
  }
};
void Gather(Site& s, P2 lo, P2 hi) {
  if (s.age == 3) for (const mall::Sky& o : s.L.skies) if (o.at.x > lo.x - 9 && o.at.x < hi.x + 9 && o.at.z > lo.z - 9 && o.at.z < hi.z + 9) s.skies.push_back(&o);
}
Tint MossTint(int age, double h) { return age == 2 ? kMould : Blend({.50f, .56f, .30f}, {.30f, .41f, .22f}, h); }

bool Grows(int kind) { return kind != mall::Folded && kind != mall::WayOut; }
void MossFloor(Piece& p, const Site& s, int shape) {
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(shape)];
  if (s.age < 2 || !Grows(o.kind)) return;
  const P2 u = plan::Unit(o.p[1] - o.p[0]), v = plan::Left(u);
  std::vector<Poly> parts = s.L.map.Showing(shape);
  constexpr double step = 1.1;
  for (int k = 0; k < 2; ++k) {
    const P2 across = k ? v : u, dir = k ? u : v * -1;
    std::vector<Poly> next;
    for (const Poly& q : parts) {
      double lo = 1e9, hi = -1e9;
      for (P2 c : q) { lo = std::min(lo, plan::Dot(c, across)); hi = std::max(hi, plan::Dot(c, across)); }
      Poly rest = q;
      for (double at = (std::floor(lo / step) + 1) * step; at < hi - 1e-6 && rest.size() > 2; at += step) {
        Poly a = plan::LeftOf(rest, across * at, dir), b = plan::LeftOf(rest, across * at, dir * -1);
        // the near side goes out, the far one is cut on
        const bool first = a.size() > 2 && plan::Dot(a[0] + a[1] + a[2], across) / 3 < at;
        Poly& nearer = first ? a : b;
        if (nearer.size() > 2 && plan::Area(nearer) > 1e-5) next.push_back(nearer);
        rest = first ? b : a;
      }
      if (rest.size() > 2 && plan::Area(rest) > 1e-5) next.push_back(rest);
    }
    parts = std::move(next);
  }
  Writer w = W(p, Surface::Moss);
  for (const Poly& q : parts) {
    double a[16], most = 0;
    const size_t n = std::min<size_t>(q.size(), 16);
    for (size_t k = 0; k < n; ++k) { a[k] = s.Moss(q[k]); most = std::max(most, a[k]); }
    if (most < .04) continue;
    Paint(w, MossTint(s.age, Field(q[0].x, q[0].z, 3.1, 73)));
    const uint32_t base = static_cast<uint32_t>(w.b.Verts());
    for (size_t k = 0; k < n; ++k) { w.a = static_cast<float>(a[k]); w.Push({q[k].x, .004, q[k].z}, {0, 1, 0}, q[k].x, q[k].z); }
    for (uint32_t k = 1; k + 1 < n; ++k) w.b.idx.insert(w.b.idx.end(), {base, base + k + 1, base + k});
  }
}
/** What is let into a side of the wall: the windows of shops that are shut. */
std::vector<WallHole> HolesOf(const Level& L, const plan::Side& w, const mall::Dressing& d) {
  std::vector<WallHole> out;
  if (w.y0 > 0) return out;
  const P2 e = plan::Unit(w.b - w.a);
  const double l = plan::Length(w.b - w.a);
  for (int k : d.shuts) {
    const mall::Shut& o = L.shuts[static_cast<size_t>(k)];
    if (o.kind != Closed::Window || o.deep < kLetIn || o.shape != w.shape || plan::Dot(o.n, w.n) < .9999 || std::abs(plan::Dot(o.at - w.a, w.n)) > 1e-3) continue;
    const mall::Pane q = mall::PaneOf(o);
    const P2 right{o.n.z, -o.n.x};
    const double a = plan::Dot(o.at + right * q.x0 - w.a, e), b = plan::Dot(o.at + right * q.x1 - w.a, e);
    if (std::min(a, b) > -1e-6 && std::max(a, b) < l + 1e-6) out.push_back({std::max(0.0, std::min(a, b)), std::min(l, std::max(a, b)), mall::kPaneFoot, mall::kPaneHead});
  }
  std::sort(out.begin(), out.end(), [](const WallHole& a, const WallHole& b) { return a.t0 < b.t0; });
  return out;
}
/** Is there one between these two places along it, or closer to them than `room`? */
bool Crosses(const std::vector<WallHole>& holes, double t0, double t1, double room) {
  for (const WallHole& h : holes) if (h.t0 - room < t1 && h.t1 + room > t0) return true;
  return false;
}
void MossWall(Piece& p, const Site& s, const plan::Side& w, const std::vector<WallHole>& holes) {
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(w.shape)];
  const double l = plan::Length(w.b - w.a);
  if (s.age < 2 || w.y0 > 0 || l < .3 || !Grows(o.kind)) return;
  const P2 e = plan::Unit(w.b - w.a);
  const V3 n{w.n.x, 0, w.n.z};
  const int count = std::max(1, static_cast<int>(std::ceil(l / 1.2)));
  Writer m = W(p, Surface::Moss);
  Paint(m, MossTint(s.age, Field(w.a.x, w.a.z, 3.1, 73)), .92);
  const auto Climb = [&](double t, double& a, double& h) { const P2 q = w.a + e * t; a = std::min(1.0, s.Moss(q + w.n * .02) * 1.05); h = std::min(o.height - .05, .20 + a * (.4 + 2.2 * Field(q.x, q.z, 1.7, 74))); };
  double a0 = 0, h0 = 0;
  Climb(0, a0, h0);
  for (int k = 0; k < count; ++k) {
    const double t0 = l * k / count, t1 = l * (k + 1) / count;
    double a1 = 0, h1 = 0;
    Climb(t1, a1, h1);
    if (std::max(a0, a1) > .06) {
      const double most = Crosses(holes, t0, t1, .12) ? mall::kPaneFoot - .03 : 1e9, y0 = std::min(h0, most), y1 = std::min(h1, most); // no higher than the sill of a window
      const P2 p0 = w.a + e * t0 + w.n * .019, p1 = w.a + e * t1 + w.n * .019;
      const V3 c[4] = {{p0.x, .002, p0.z}, {p1.x, .002, p1.z}, {p1.x, y1, p1.z}, {p0.x, y0, p0.z}};
      const double uv[8] = {t0, 0, t1, 0, t1, -y1, t0, -y0};
      const float a[4] = {static_cast<float>(a0), static_cast<float>(a1), 0, 0};
      for (int i = 0; i < 4; ++i) { m.a = a[i]; m.Push(c[i], n, uv[i * 2] + w.a.x, uv[i * 2 + 1]); }
      m.Close(c[0], c[1], c[2], n);
    }
    a0 = a1;
    h0 = h1;
  }
}
/** What is drawn from a number the plan holds. */
uint32_t LookOf(double a, double b, uint32_t salt) { return static_cast<uint32_t>(Hash01(a, b, salt) * 4294967295.0); }
/** Hangs from something, flat against a wall or free. */
void Ivy(Piece& p, V3 top, P2 along, double half, double down, Tint t, bool free) {
  const V3 u{along.x, 0, along.z};
  Hanging(p, top, u, Cross(u, {0, 1, 0}), half, down, free, t, LookOf(top.x + top.y, top.z, 149));
}

// ------------------------------------------------------------------ what rooms are made of
struct Finish { WallLook wall; Coat under, over; bool tiles = false; };
bool Narrow(const plan::Shape& s) { return s.height < 2.5; } // a door for the staff
Finish FinishOf(const Level& L, int shape, int age) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const bool fold = s.kind == mall::Folded;
  const Decor& d = DecorOf(L, fold ? -1 : s.zone);
  const auto H = [&](uint32_t salt) { return fold ? .5 : Hash01(shape, s.zone, salt); };
  constexpr float damp[4] = {0, .12f, .5f, 1};
  Finish f;
  WallLook& w = f.wall;
  const auto Paper = [&](Tint t) { w.lowT = w.midT = Aged(t, age, .12 * H(31)); };
  Paper(d.wall);
  w.band = .5;
  w.skirt = .13;
  w.trim = Aged(d.trim, age);
  w.top = Aged(kPaint, age);
  f.under = {Surface::Terrazzo, Aged(d.floor, age)};
  f.over = {Surface::Panels, Aged(kPaint, age)};
  f.tiles = true;
  const auto Staff = [&] {
    static const Tint low[] = {{.36f, .45f, .40f}, {.42f, .44f, .46f}, {.50f, .42f, .32f}};
    w.low = w.mid = Surface::BlockWall;
    w.lowT = Aged(low[fold ? 1 : (s.zone + 3) % 3], age);
    w.midT = Aged({.80f, .78f, .70f}, age);
    w.band = 1.2;
    w.skirt = 0;
    f.under = {Surface::ConcreteFloor, Aged({.70f, .68f, .63f}, age), damp[age]};
    f.over = {Surface::ConcreteCeiling, Aged({.78f, .76f, .70f}, age), damp[age] * .8f};
    f.tiles = false;
  };
  switch (s.kind) {
    case mall::Walk: // each quarter had its own idea of what a wall can take
      w.cornice = .16;
      w.lowT = Aged(Near(d.wall, .93), age);
      switch (s.zone < 0 ? 0 : L.zones[static_cast<size_t>(s.zone)].look % 5) {
        case 0: w.low = Surface::Terrazzo; w.lowT = Aged(Near(d.edge, 1.5), age); w.band = .92; w.rail = .05; break;
        case 1: w.low = Surface::Tile; w.lowT = Aged(Near(d.edge, 1.9), age); w.band = 1.35; w.rail = .04; break;
        case 2: w.lowT = Aged(Near(d.edge, 1.55), age); w.band = 1.10; w.rail = .06; break;
        case 3: w.low = Surface::Panelling; w.lowT = Aged({.46f, .30f, .18f}, age); w.band = kPanelHigh; w.rail = .045; break;
        default: w.band = 2.86; break;
      }
      break;
    case mall::Ring: w.cornice = .22; f.over = {Surface::Plaster, Aged(kPaint, age)}; f.tiles = false; w.band = 2.86; break;
    case mall::Well: w.low = Surface::Terrazzo; w.lowT = Aged(Near(d.edge, 1.35), age); w.band = 1.15; w.cornice = .26; f.over = {Surface::Plaster, Aged(kPaint, age)}; f.tiles = false; break;
    case mall::Patio: w.low = Surface::Terrazzo; w.lowT = Aged(Near(d.edge, 1.3), age); w.band = .9; w.cornice = .22; f.over = {Surface::Plaster, Aged(kPaint, age)}; f.tiles = false; break;
    case mall::Gate: w.low = w.mid = Surface::Terrazzo; w.lowT = w.midT = Aged(Near(d.edge, 1.35), age); w.skirt = 0; f.under = {Surface::Terrazzo, Aged(d.edge, age)}; f.over = {Surface::Plaster, Aged(kPaint, age)}; f.tiles = false; break;
    case mall::Back: case mall::Stock: case mall::Folded: Staff(); break;
    case mall::WayOut:
      w.low = w.mid = Surface::Plaster; w.lowT = w.midT = {.26f, .27f, .26f}; w.skirt = 0; // the same at every age
      f.under = {Surface::Terrazzo, {.44f, .43f, .40f}}; f.over = {Surface::Plaster, {.30f, .30f, .29f}}; f.tiles = false;
      break;
    case mall::Doorway: case mall::Front:
      w.skirt = 0;
      if (Narrow(s)) { Staff(); w.lowT = w.midT; break; }
      w.lowT = w.midT = Aged(Near(d.wall, .9), age);
      f.under = {Surface::Terrazzo, Aged(d.edge, age)};
      f.over = {Surface::Plaster, Aged(kPaint, age)};
      f.tiles = false;
      break;
    case mall::Market: w.low = Surface::Tile; w.lowT = Aged({.86f, .88f, .84f}, age); w.band = 1.6; w.rail = .05; w.trim = Aged({.24f, .42f, .30f}, age); f.under = {Surface::Terrazzo, Aged({.92f, .92f, .88f}, age)}; break;
    case mall::Food: w.low = Surface::Tile; w.lowT = Aged(Near(d.edge, 1.5), age); w.band = 1.2; w.rail = .04; w.cornice = .16; f.under = {Surface::FloorTile, Aged(d.floor, age)}; break;
    case mall::Cinema: w.low = Surface::Panelling; w.lowT = Aged({.36f, .20f, .13f}, age); w.band = kPanelHigh; w.rail = .04; Paper({.46f, .16f, .17f}); w.lowT = Aged({.36f, .20f, .13f}, age); w.trim = Aged({.42f, .28f, .12f}, age); w.cornice = .2; f.under = {Surface::WovenCarpet, Aged({.50f, .14f, .16f}, age)}; f.over = {Surface::Plaster, Aged({.22f, .18f, .20f}, age)}; f.tiles = false; break;
    case mall::Shop: case mall::Odd: {
      static const Tint paint[] = {{.88f, .84f, .76f}, {.62f, .74f, .72f}, {.86f, .68f, .56f}, {.80f, .76f, .52f}, {.70f, .66f, .78f}, {.58f, .66f, .50f}, {.84f, .84f, .82f}};
      Paper(paint[static_cast<int>(H(32) * 7) % 7]);
      const int trade = L.tradeOf[static_cast<size_t>(shape)];
      const Tint rug[] = {{.46f, .52f, .56f}, {.24f, .34f, .28f}, {.50f, .26f, .26f}, {.56f, .48f, .36f}};
      const Tint cloth = Aged(rug[static_cast<int>(H(33) * 4) % 4], age), board = Aged(Near({.74f, .54f, .34f}, .8 + .4 * H(34)), age);
      switch (static_cast<Trade>(trade < 0 ? static_cast<int>(H(35) * 9) % 9 : trade)) {
        case Trade::Clothes: case Trade::Toys: f.under = {Surface::WovenCarpet, cloth}; break;
        case Trade::Books: case Trade::Sound: f.under = {Surface::WovenCarpet, cloth}; w.low = Surface::Panelling; w.lowT = Aged({.44f, .28f, .17f}, age); w.band = kPanelHigh; w.rail = .035; break;
        case Trade::Shoes: case Trade::Home: f.under = {Surface::Parquet, board}; w.cornice = .10; break;
        case Trade::Food: case Trade::Cafe: f.under = {Surface::FloorTile, Aged(d.floor, age)}; w.low = Surface::Tile; w.lowT = Aged({.84f, .86f, .80f}, age); w.band = 1.3; w.rail = .035; break;
        default: f.under = {Surface::ConcreteFloor, Aged({.72f, .70f, .66f}, age), damp[age]}; w.skirt = 0; break; // fitted out no more
      }
      break;
    }
    default: break;
  }
  return f;
}

// ------------------------------------------------------------------ what faces the ways
Tint FrameOf(const Level& L, int shape, int look, int age) {
  const Decor& d = DecorOf(L, L.map.shapes[static_cast<size_t>(shape)].zone);
  return Aged(look % 3 == 0 ? d.trim : look % 3 == 1 ? d.frame : Tint{.60f, .61f, .60f}, age);
}
void SlatFace(Piece& p, const Base& b, double x0, double x1, double y0, double y1, double z, Tint t) {
  Writer s = W(p, Surface::Louvre);
  Paint(s, t);
  Face(s, {b.At(x0, y0, z), b.At(x1, y0, z), b.At(x1, y1, z), b.At(x0, y1, z)}, b.z, {b.off + x0, -y0, b.off + x1, -y0, b.off + x1, -y1, b.off + x0, -y1}, kOne);
}
void Dark(Piece& p, const Base& b, double x0, double y0, double x1, double y1, double z) {
  Writer h = W(p, Surface::HoleDark);
  Face(h, {b.At(x0, y0, z), b.At(x1, y0, z), b.At(x1, y1, z), b.At(x0, y1, z)}, b.z, {x0, -y0, x1, -y0, x1, -y1, x0, -y1}, kOne);
}
void PosterAt(Piece& p, const Base& b, double y, double z, int which, int age, double h) {
  constexpr double w = .42, half = .56;
  Writer m = W(p, Surface::Gloss), c = W(p, Surface::Poster);
  Paint(m, Aged(kSteel, age));
  if (age == 3 && h < .4) return; // it has rotted away
  Bar(m, b, -w - .035, y - half - .035, 0, w + .035, y + half + .035, z + .012, true, 16);
  Paint(c, Aged({.96f, .95f, .92f}, age, age > 1 ? .3 * h : 0));
  Cell(c, b.At(0, y, z + .0135), b.Dir(w, 0, 0), b.Dir(0, -half, 0), b.z, which % 12, kPosterCols, kPosterRows, .985, .985);
}
constexpr double kShutHigh = 2.74;
/** A window with what it shows, and the door beside it: they stand out from the wall in one frame, which has a pelmet before its tube. */
void WindowFront(Piece& p, const Site& s, const mall::Shut& o, const Base& b, int name, Tint frame) {
  constexpr double foot = mall::kPaneFoot, head = mall::kPaneHead, out = .150, glass = .110, low = 2.58, sill = foot + .025;
  const int age = s.age;
  const double h = (o.look % 97) / 97.0, g = (o.look % 61) / 61.0, in = o.w / 2 - mall::kPanePost;
  const mall::Pane pane = mall::PaneOf(o);
  const double x0 = pane.x0, x1 = pane.x1;
  Vitrine v;
  v.b = b;
  v.x0 = x0;
  v.x1 = x1;
  v.floor = foot + .02;
  v.head = low;
  v.back = o.deep < kLetIn ? .004 : -o.deep;
  v.glass = glass;
  v.age = age;
  v.look = Hash(static_cast<uint32_t>(o.look), 1, 587);
  v.frame = frame;
  FillWindow(p, v, WaresOf(name));
  Writer m = W(p, Surface::Gloss), t = W(p, Surface::Terrazzo), c = W(p, Surface::Gloss);
  Paint(m, frame);
  Paint(t, Aged(DecorOf(s.L, s.L.map.shapes[static_cast<size_t>(o.shape)].zone).edge, age));
  Paint(c, Near(frame, .55));
  Bar(t, b, x0, .085, 0, x1, foot - .015, .132, false, 1 | 2 | 4 | 8 | 16);
  Bar(c, b, x0, 0, 0, x1, .085, .112, false, 1 | 2 | 4 | 16);
  Bar(t, b, x0, .085, .112, x1, .086, .132, false, 63 & ~4); // the shadow gap over its foot
  Soft(m, b, x0, foot - .015, glass - .018, x1, sill, out + .008, .006);
  Bar(m, b, x0, foot - .0155, .132, x1, foot - .015, out + .008, false, 63 & ~4);
  Bar(m, b, x0, low, glass - .012, x1, head, glass + .016, false, 1 | 2 | 8);
  // bars, and a rail across them over some
  const int panes = std::max(1, static_cast<int>(std::lround((x1 - x0) / 1.2)));
  for (int k = 1; k < panes; ++k) { const double x = x0 + (x1 - x0) * k / panes; Bar(m, b, x - .017, sill, glass - .016, x + .017, low, glass + .018, true, 4 | 8); }
  const bool rail = o.look % 5 < 2;
  if (rail) Bar(m, b, x0, 2.16, glass - .013, x1, 2.192, glass + .015, false, 1 | 2);
  for (int k = 0; k < panes; ++k) {
    const double a = x0 + (x1 - x0) * k / panes + (k ? .017 : 0), e = x0 + (x1 - x0) * (k + 1) / panes - (k + 1 < panes ? .017 : 0);
    const bool broken = age == 3 && Hash01(o.look, k, 588) < .38;
    if (!broken) { if (rail) { Glazing(p, b, a, sill, e, 2.16, glass, false); Glazing(p, b, a, 2.192, e, low, glass, false); } else Glazing(p, b, a, sill, e, low, glass, false); continue; }
    // what is left of it stands in its frame like teeth
    Writer w = W(p, Surface::Glass);
    Rng r(Hash(static_cast<uint32_t>(o.look), static_cast<uint32_t>(k), 589));
    const double top = rail ? 2.16 : low;
    if (rail) Glazing(p, b, a, 2.192, e, low, glass, false);
    const auto Tooth = [&](V3 q0, V3 q1, V3 tip) {
      for (double z : {glass + .003, glass - .003}) {
        const double to = z > glass ? 1 : -1;
        const V3 n = b.Dir(0, 0, to), a0 = b.At(q0.x, q0.y, z), a1 = b.At(q1.x, q1.y, z), a2 = b.At(tip.x, tip.y, z);
        w.Push(a0, n, q0.x, -q0.y);
        w.Push(a1, n, q1.x, -q1.y);
        w.Push(a2, n, tip.x, -tip.y);
        w.Push(a2, n, tip.x, -tip.y);
        w.Close(a0, a1, a2, n);
      }
    };
    for (double x = a; x < e - .03;) { const double wide = std::min(e - x, r.Range(.05, .22)), up = r.Range(.02, .24), lean = r.Range(-.2, 1.2); if (r.Chance(.72)) Tooth({x, sill, 0}, {x + wide, sill, 0}, {std::min(e - .005, std::max(a + .005, x + wide * lean)), sill + up, 0}); x += wide; }
    for (double x = a; x < e - .03;) { const double wide = std::min(e - x, r.Range(.08, .30)), up = r.Range(.04, .42), lean = r.Range(-.1, 1.1); if (r.Chance(.60)) Tooth({x, top, 0}, {x + wide, top, 0}, {std::min(e - .005, std::max(a + .005, x + wide * lean)), top - up, 0}); x += wide; }
    for (int side = 0; side < 2; ++side) for (double y = sill + .25; y < top - .5;) { const double tall = r.Range(.15, .45), far = r.Range(.02, .16); if (r.Chance(.45)) Tooth({side ? e : a, y, 0}, {side ? e : a, y + tall, 0}, {side ? e - far : a + far, y + tall * .6, 0}); y += tall; }
  }
  if (pane.door) { // the post between them, and the way in
    const double a = pane.door > 0 ? x1 : x0 - mall::kPanePost, d0 = pane.door > 0 ? a + mall::kPanePost : -in, d1 = pane.door > 0 ? in : a;
    constexpr double high = 2.14;
    Bar(m, b, a, 0, 0, a + mall::kPanePost, head, out, true, 4 | 8 | 16);
    Bar(m, b, d0, high + .004, 0, d1, high + .064, out - .02, false, 1 | 2 | 16);
    ShopDoor(p, v, d0, d1, high);
    Dark(p, b, d0, high + .064, d1, head, .004);
    Glazing(p, b, d0, high + .064, d1, head, .070, false);
    Paint(c, Aged(kSteel, age));
    Bar(c, b, d0, 0, 0, d1, .011, out - .004, false, 1 | 2 | 4 | 16);
  }
  if (age == 3) { // what has blown in, and what came up through it
    Rng r(Hash(static_cast<uint32_t>(o.look), 7, 590));
    const double z0 = v.back + .02, z1 = glass - .03, wide = x1 - x0;
    Writer w = W(p, Surface::Moss);
    Paint(w, MossTint(3, h), .95);
    const int n = std::max(2, static_cast<int>(std::ceil(wide / .5)));
    std::vector<double> grown;
    for (int i = 0; i <= n; ++i) grown.push_back(std::max(0.0, r.Range(-.35, 1.0)));
    for (int i = 0; i < n; ++i) {
      const double a = x0 + wide * i / n, e = x0 + wide * (i + 1) / n, k0 = grown[static_cast<size_t>(i)], k1 = grown[static_cast<size_t>(i) + 1];
      if (std::max(k0, k1) < .05) continue;
      const V3 q[4] = {b.At(a, v.floor + .003, z1), b.At(e, v.floor + .003, z1), b.At(e, v.floor + .003, z0), b.At(a, v.floor + .003, z0)};
      const double thick[4] = {k0, k1, k1 * .8, k0 * .8};
      for (int j = 0; j < 4; ++j) { w.a = static_cast<float>(thick[j]); w.Push(q[j], {0, 1, 0}, j == 0 || j == 3 ? a + b.off : e + b.off, j < 2 ? z1 : z0); }
      w.Close(q[0], q[1], q[2], {0, 1, 0});
    }
    for (int i = 0; i < 1 + static_cast<int>(wide / .8); ++i) {
      const double x = r.Range(x0 + .12, x1 - .12), z = r.Range(z0 * .6, z1 * .4), high = r.Range(.14, .42), turn = r.Range(0, 6.28), half = r.Range(.08, .13), luck = r();
      if (luck < .55) Tuft(p, OfFoliage(luck < .3 ? kLeafWeeds : kLeafGrass), b.At(x, v.floor, z), high, 4, .30, Near(kLeaf, .85), r);
      else Fallen(p, b.At(x, v.floor + .006 + .002 * i, z), std::min(half, (z1 - z0) * .4), turn, Near(kDry, .8));
    }
    if (h < .6) Ivy(p, b.At((g - .5) * in, kShutHigh + .08, out + .03), {b.x.x, b.x.z}, .55 + .5 * h, 1.2 + g, Near(kLeaf, .9), false);
  }
  if (age >= 2 && h > .75) { Writer w = W(p, Surface::Timber); Paint(w, Aged({.72f, .58f, .40f}, age)); for (double y : {.8, 1.45, 2.0}) { const Base q = b.On(0, y, out + .001).Roll((Hash01(y, o.look, 92) - .5) * .16); Bar(w, q, -in - .04, -.09, 0, in + .04, .09, .022, false, 0); } }
}
void FrontPiece(Piece& p, const Site& s, const mall::Shut& o, const mall::Dressing& d) {
  const int age = s.age;
  const double h = (o.look % 97) / 97.0, g = (o.look % 61) / 61.0;
  const Base b = Hanging(o.at, 0, o.n, h * 5);
  const double half = o.w / 2, in = half - .10;
  const Tint frame = FrameOf(s.L, o.shape, o.look, age);
  Writer m = W(p, Surface::Gloss);
  Paint(m, frame);
  const bool window = o.kind == Closed::Window;
  for (double e : {-1.0, 1.0}) Bar(m, b, std::min(e * half, e * in), 0, window ? 0 : -.004, std::max(e * half, e * in), kShutHigh + .10, window ? .150 : .075, true, 4 | 16);
  Bar(m, b, -in, kShutHigh - .02, window ? 0 : -.004, in, kShutHigh + .10, window ? .150 : .065, false, 1 | 2 | 16);
  const auto Pictures = [&](double z) {
    const int n = std::max(1, static_cast<int>(std::lround(2 * in / 1.15)));
    for (int k = 0; k < n; ++k) PosterAt(p, b.On(-in + 2 * in * (k + .5) / n, 0, 0), 1.45, z, o.look / 3 + k * 5, age, Hash01(o.look, k, 91));
  };
  switch (o.kind) {
    case Closed::Roller: {
      static const Tint paint[] = {{.72f, .72f, .69f}, {.62f, .66f, .66f}, {.76f, .70f, .58f}, {.50f, .56f, .54f}};
      const double foot = age >= 2 && h < .26 ? .35 + 1.1 * g : 0;
      if (foot > 0) Dark(p, b, -in, 0, in, foot + .05, .010);
      SlatFace(p, b, -in, in, foot + .05, kShutHigh, .022, Aged(paint[o.look % 4], age, .2 * g));
      Paint(m, Near(frame, .8));
      Bar(m, b, -in, foot + .004, .004, in, foot + .065, .040, false, 1 | 2 | 16);
      Paint(m, Aged({.80f, .68f, .30f}, age));
      Bar(m, b, -.05, foot + .02, .040, .05, foot + .045, .052, false, 16);
      break;
    }
    case Closed::Window: {
      int name = o.look / 7;
      for (int k : d.signs) if (plan::Length(s.L.signs[static_cast<size_t>(k)].at - o.at) < 1e-6) name = s.L.signs[static_cast<size_t>(k)].name;
      WindowFront(p, s, o, b, name, frame);
      break;
    }
    case Closed::Boards: {
      if (age == 0) { // a hoarding, still in its first paint
        Writer w = W(p, Surface::Plaster);
        Paint(w, Near(DecorOf(s.L, s.L.map.shapes[static_cast<size_t>(o.shape)].zone).trim, 1.5));
        Bar(w, b, -in, 0, 0, in, kShutHigh, .030, false, 1 | 2 | 4 | 16);
        Pictures(.030);
        break;
      }
      Dark(p, b, -in, 0, in, kShutHigh, .006);
      Writer w = W(p, Surface::Timber);
      double x = -in;
      for (int k = 0; x < in - .02; ++k) {
        const double wide = std::min(.17 + .07 * Hash01(k, o.look, 93), in - x);
        Paint(w, Aged({.74f, .60f, .42f}, age, .3 * Hash01(k, o.look, 94)), .85 + .25 * Hash01(k, o.look, 95));
        const double gone = age == 3 && Hash01(k, o.look, 96) < .16 ? 1.2 : 0;
        if (gone == 0) Bar(w, b.On(0, 0, 0), x + .004, .02 + .03 * Hash01(k, o.look, 97), .012, x + wide - .004, kShutHigh - .02 - .05 * Hash01(k, o.look, 98), .034, true, 16);
        x += wide;
      }
      Paint(w, Aged({.64f, .50f, .34f}, age));
      for (double y : {.55, 1.95}) Bar(w, b, -in, y - .05, .034, in, y + .05, .056, false, 16);
      break;
    }
    default: {
      Writer w = W(p, Surface::Plaster);
      Paint(w, Aged(Near(DecorOf(s.L, s.L.map.shapes[static_cast<size_t>(o.shape)].zone).edge, 1.45), age));
      Bar(w, b, -in, 0, 0, in, kShutHigh, .028, false, 1 | 2 | 4 | 16);
      Pictures(.028);
      break;
    }
  }
}

constexpr double kSignHigh = .40;
void SignPiece(Piece& p, const Site& s, const mall::Sign& o) {
  static const Tint colour[] = {{.74f, .20f, .14f}, {.12f, .34f, .30f}, {.16f, .22f, .42f}, {.80f, .52f, .16f}, {.46f, .18f, .30f}, {.24f, .36f, .18f}, {.90f, .84f, .68f}, {.26f, .24f, .22f}};
  const double h = Hash01(o.at.x, o.at.z, 101), g = Hash01(o.at.z, o.at.x, 102);
  Base b = Hanging(o.at, o.y, o.n, h);
  const int age = s.age;
  const double half = o.w / 2;
  Writer m = W(p, Surface::Gloss);
  if (age >= 2 && h < .16) { // gone: its brackets are left, and the wall is paler there
    Writer w = W(p, Surface::Plaster);
    Paint(w, Near(kPaint, .92));
    Face(w, {b.At(-half, -kSignHigh / 2, .003), b.At(half, -kSignHigh / 2, .003), b.At(half, kSignHigh / 2, .003), b.At(-half, kSignHigh / 2, .003)}, b.z, {0, 0, o.w, 0, o.w, -.4, 0, -.4}, kOne);
    Paint(m, kRust);
    for (double x : {-.7, .7}) Bar(m, b, x * half - .02, -.12, 0, x * half + .02, .12, .06, true, 16);
    return;
  }
  if (age >= 2 && g < .22) b = b.On(-half * .8, .05, 0).Roll(-.05 - .06 * h).On(half * .8, -.05, 0); // one bracket gave way
  const Tint t = Aged(colour[o.name % 8], age);
  Paint(m, Near(kIron, age > 1 ? 1.6 : 1.2));
  Bar(m, b, -half, -kSignHigh / 2 - .02, .01, half, kSignHigh / 2 + .02, .145, false, 16 | 32);
  constexpr double kLit[4] = {1, .72, .05, 0};
  Writer w = W(p, Surface::SignBox);
  Paint(w, t);
  w.a = g < kLit[age] ? (age == 0 ? 1.f : age == 1 ? .8f : .35f) : 0.f;
  // the name in the middle; the rest of the box is the blank margin of its picture
  const double wide = std::min(half, kSignHigh * kSignAspect / 2), z = .145, hh = kSignHigh / 2 + .02;
  const double cv = std::min(1.0, (2 * hh) / (2 * wide / kSignAspect)); // a narrow box shows less of the margin above and below
  Cell(w, b.At(0, 0, z), b.Dir(wide, 0, 0), b.Dir(0, -hh, 0), b.z, o.name % mall::kNames, kSignCols, kSignRows, .995, std::min(.98, cv));
  if (wide < half - .01) for (double e : {-1.0, 1.0}) {
    Cell(w, b.At(e * (wide + half) / 2, 0, z), b.Dir((half - wide) / 2, 0, 0), b.Dir(0, -hh, 0), b.z, o.name % mall::kNames, kSignCols, kSignRows, .004, .9);
    float* uv = &w.b.uv0[(w.b.Verts() - 4) * 2];
    for (int i = 0; i < 4; ++i) uv[i * 2] = static_cast<float>((o.name % kSignCols + .008) / kSignCols); // its blank left edge
  }
}

/** The frame of an opening, on both of its faces. */
void Casing(Piece& p, const Site& s, const mall::Opening& o) {
  const int mid = s.L.map.FloorAt((o.a + o.b) * .5);
  if (mid < 0) return;
  const bool staff = Narrow(s.L.map.shapes[static_cast<size_t>(mid)]);
  for (int k = 0; k < 2; ++k) {
    const P2 at = k ? o.b : o.a, n = k ? o.n : o.n * -1;
    const int room = s.L.map.FloorAt(at + n * .1);
    if (room < 0) continue;
    const plan::Shape& r = s.L.map.shapes[static_cast<size_t>(room)];
    if (r.kind == mall::Folded || r.kind == mall::Gate) continue;
    const Base b = Hanging(at, 0, n, Hash01(at.x, at.z, 7) * 3);
    const bool shop = !staff && (r.kind == mall::Walk || r.kind == mall::Ring || r.kind == mall::Food || r.kind == mall::Patio);
    Writer w = W(p, staff ? Surface::Metal : Surface::Gloss);
    Paint(w, staff ? Aged({.46f, .50f, .48f}, s.age) : FrameOf(s.L, room, static_cast<int>(Hash01(o.a.x, o.a.z, 9) * 97), s.age));
    const double in = o.w / 2 - .012, wide = staff ? .07 : shop ? .15 : .08, d = shop ? .075 : .035, top = std::min(o.h + (staff ? .07 : .12), r.height - .02);
    Bar(w, b, -in - wide, 0, -.004, -in, top, d, true, 4); // its back shows a little from the other side
    Bar(w, b, in, 0, -.004, in + wide, top, d, true, 4);
    if (top > o.h + .01) Bar(w, b, -in, o.h - .012, -.004, in, top, d, false, 1 | 2);
  }
}

// ------------------------------------------------------------------ overhead
void LampPiece(ChunkBuild& out, const Site& s, int index) {
  const plan::Lamp& l = s.L.map.lamps[static_cast<size_t>(index)];
  if (s.L.skyOf[static_cast<size_t>(index)] >= 0 || s.L.thingOf[static_cast<size_t>(index)] >= 0) return; // the day; a thing that shines by itself
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = l.y;
  const int shut = s.L.shutOf[static_cast<size_t>(index)];
  const double top = s.L.map.HeightAt({l.x, l.z}) - l.y;
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, l.warm ? Surface::ShadeGlass : Surface::TubeLens);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  Paint(m, Aged(l.warm ? Tint{.55f, .43f, .20f} : Tint{.80f, .80f, .77f}, s.age));
  if (shut >= 0) { // a tube behind the pelmet of a window
    const mall::Pane pane = mall::PaneOf(s.L.shuts[static_cast<size_t>(shut)]);
    const double half = (pane.x1 - pane.x0) / 2 - .05;
    Tube(g, b.At(-half, -.022, 0), b.At(half, -.022, 0), .013, .013, 10);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Paint(m, Aged({.80f, .80f, .77f}, s.age));
    Bar(m, b, -half - .03, .002, -.022, half + .03, .0195, .022, false, 8);
    for (double e : {-1.0, 1.0}) Bar(m, b, std::min(e * half, e * (half + .03)), -.038, -.016, std::max(e * half, e * (half + .03)), .002, .016, false, 8);
  } else if (l.warm && top < .5) { // a drum close under the ceiling
    const double r = l.power > 1 ? .30 : .22;
    Lathe(g, b, {{0, -.045}, {r * .86, -.045}, {r, -.020}, {r, .045}}, 16);
    Lathe(m, b, {{r + .015, .030}, {r + .015, top}}, 16);
  } else if (l.warm) { // a globe on a rod
    const double r = .19;
    std::vector<Ring> ball;
    for (int k = 0; k <= 8; ++k) { const double a = -kPi / 2 + kPi * k / 8; ball.push_back({k && k < 8 ? r * std::cos(a) : 0, r * std::sin(a)}); }
    Lathe(g, b, ball, 14);
    Lathe(m, b, {{r * .5, r * .86}, {r * .55, r * 1.05}, {.02, r * 1.2}}, 10);
    Tube(m, b.At(0, r * 1.15, 0), b.At(0, top - .02, 0), .012, .012, 6);
    Lathe(m, b, {{.05, top - .06}, {.07, top}}, 10);
  } else if (l.power > .7) { // a square of light in the grid
    Bar(g, b, -.28, -.012, -.28, .28, .012, .28, false, 1 | 2 | 8 | 16 | 32);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    for (double e : {-1.0, 1.0}) {
      Bar(m, b, std::min(e * .28, e * .315), -.022, -.315, std::max(e * .28, e * .315), top, .315, false, 8);
      Bar(m, b, -.28, -.022, std::min(e * .28, e * .315), .28, top, std::max(e * .28, e * .315), false, 1 | 2 | 8);
    }
  } else { // a tube in its batten
    Tube(g, b.At(-.55, 0, 0), b.At(.55, 0, 0), .016, .016, 7);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    const double up = std::min(top, .10);
    Bar(m, b, -.62, .032, -.045, .62, up, .045, false, 0);
    for (double e : {-1.0, 1.0}) Bar(m, b, std::min(e * .55, e * .59), -.026, -.022, std::max(e * .55, e * .59), .032, .022, false, 8);
    if (top > .12) for (double e : {-.45, .45}) Tube(m, b.At(e, up, 0), b.At(e, top, 0), .006, .006, 5);
  }
  if (ref.count == 0) ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  (l.warm ? out.warm : out.cold).push_back(ref);
}

/** The opening in the ceiling: square where there is glass, ragged where it was torn. */
Poly HoleOf(const mall::Sky& o) {
  Poly p = plan::Oblong(o.at, o.l, o.w, o.turn);
  if (!o.hole) return p;
  Poly q;
  for (size_t k = 0; k < p.size(); ++k) {
    const P2 a = p[k], b = p[(k + 1) % p.size()];
    q.push_back(a + (b - a) * (.10 + .22 * Hash01(a.x, a.z, 111)));
    q.push_back(a + (b - a) * (.70 + .20 * Hash01(b.x, b.z, 112)));
  }
  return q;
}
bool Shows(const mall::Sky& o, int age) { return !o.hole || age == 3; }
constexpr double kSkyDeep = .34;
void SkyPiece(Piece& p, const Site& s, const mall::Sky& o) {
  if (!Shows(o, s.age)) return;
  const double y = s.L.map.shapes[static_cast<size_t>(o.shape)].height, top = y + kSkyDeep;
  const Poly q = HoleOf(o);
  const bool day = s.age == 3;
  Writer c = W(p, o.hole ? Surface::ConcreteCeiling : Surface::Plaster), g = W(p, Surface::WindowGlass);
  Paint(c, Aged(o.hole ? Tint{.60f, .57f, .50f} : kPaint, s.age));
  for (size_t k = 0; k < q.size(); ++k) {
    const P2 a = q[k], b = q[(k + 1) % q.size()], e = plan::Unit(b - a), in = plan::Left(e);
    Face(c, {V3{a.x, y, a.z}, V3{b.x, y, b.z}, V3{b.x, top, b.z}, V3{a.x, top, a.z}}, {in.x, 0, in.z}, {0, -y, plan::Length(b - a), -y, plan::Length(b - a), -top, 0, -top}, {1, 1, .8f, .8f});
  }
  g.a = day ? 1.f : 0.f;
  Paint(g, day ? Tint{.86f, .95f, 1.f} : Tint{.035f, .045f, .075f}, day ? .85 + .15 * Hash01(o.at.x, o.at.z, 113) : 1);
  const uint32_t base = static_cast<uint32_t>(g.b.Verts());
  for (P2 v : q) g.Push({v.x, top, v.z}, {0, -1, 0}, v.x, v.z);
  for (uint32_t k = 1; k + 1 < q.size(); ++k) g.b.idx.insert(g.b.idx.end(), {base, base + k, base + k + 1});
  const Base b = Standing(o.at.x, o.at.z, o.turn, .3);
  if (!o.hole) {
    // bars under the glass, and a moulding round it
    Writer m = W(p, Surface::Gloss);
    Paint(m, Aged({.70f, .69f, .64f}, s.age));
    const int n = std::max(1, static_cast<int>(o.l / .9));
    for (int k = 1; k < n; ++k) { const double x = o.l * (static_cast<double>(k) / n - .5); Bar(m, b, x - .02, top - .05, -o.w / 2, x + .02, top - .004, o.w / 2, false, 8 | 16 | 32); }
    Bar(m, b, -o.l / 2, top - .044, -.018, o.l / 2, top - .006, .018, false, 1 | 2 | 8);
    for (double e : {-1.0, 1.0}) {
      Bar(m, b, -o.l / 2 - .08, y - .035, std::min(e * o.w / 2, e * (o.w / 2 + .08)), o.l / 2 + .08, y, std::max(e * o.w / 2, e * (o.w / 2 + .08)), false, 8);
      Bar(m, b, std::min(e * o.l / 2, e * (o.l / 2 + .08)), y - .035, -o.w / 2, std::max(e * o.l / 2, e * (o.l / 2 + .08)), y, o.w / 2, false, 8 | 16 | 32);
    }
  }
  if (!day) return;
  // what has found its way in, and what lies below it
  const auto H = [&](int k, uint32_t salt) { return Hash01(o.at.x + k * .37, o.at.z, salt); };
  for (size_t k = 0; k < q.size(); ++k) {
    const P2 a = q[k], e = q[(k + 1) % q.size()] - a;
    const double l = plan::Length(e);
    const int i = static_cast<int>(k);
    if (l < .5 || H(i, 114) < .34) continue;
    const double t = .25 + .5 * H(i, 115), half = std::min(l * .45, .28 + .3 * H(i, 116));
    const P2 at = a + e * t + plan::Left(plan::Unit(e)) * .03;
    Ivy(p, {at.x, y + .12, at.z}, plan::Unit(e), half, .5 + H(i, 117) * (y > 4 ? 1.7 : .7), Blend(kLeaf, kDry, .3 * H(i, 118)), true);
  }
  const double r = std::min(1.5, .5 * std::min(o.l, o.w) + .35 * H(1, 119));
  const P2 pool = o.at + P2{(H(2, 120) - .5) * .8, (H(3, 121) - .5) * .8};
  if (s.L.map.TopAt(pool) == o.shape && s.L.map.Clear(pool, r + .3) > r + .1 && H(4, 122) < .72) {
    Writer w = W(p, Surface::Water);
    Paint(w, {.17f, .22f, .18f});
    constexpr int n = 32;
    double wave[3], turn[3];
    for (int k = 0; k < 3; ++k) { wave[k] = (.16 - .04 * k) * H(k, 123); turn[k] = 2 * kPi * H(k, 124); }
    const uint32_t from = static_cast<uint32_t>(w.b.Verts());
    w.Push({pool.x, .009, pool.z}, {0, 1, 0}, pool.x, pool.z);
    for (int k = 0; k < n; ++k) {
      const double a = 2 * kPi * k / n;
      double d = .66;
      for (int i = 0; i < 3; ++i) d += wave[i] * std::sin((i + 2) * a + turn[i]);
      const P2 rim = pool + P2{std::cos(a), std::sin(a)} * (d * r);
      w.Push({rim.x, .009, rim.z}, {0, 1, 0}, rim.x, rim.z);
    }
    for (uint32_t k = 0; k < n; ++k) w.b.idx.insert(w.b.idx.end(), {from, from + 1 + (k + 1) % n, from + 1 + k});
  }
}
/** Ceiling panels that are gone, or hang by an edge. */
void MissingPanels(Piece& p, const Site& s, int shape, const std::vector<Poly>& open) {
  constexpr double kGone[4] = {0, .004, .030, .085};
  if (s.age == 0) return;
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(shape)];
  const double turn = s.L.zones[static_cast<size_t>(std::max(0, o.zone))].turn, c = std::cos(turn), n = std::sin(turn);
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : o.p) { const double a[2] = {q.x * c + q.z * n, q.z * c - q.x * n}; for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], a[k]); hi[k] = std::max(hi[k], a[k]); } }
  constexpr double t = .6;
  for (int j = static_cast<int>(std::floor(lo[1] / t)); j < hi[1] / t; ++j) for (int i = static_cast<int>(std::floor(lo[0] / t)); i < hi[0] / t; ++i) {
    // they go where the water comes through: in patches
    const double u = (i + .5) * t, v = (j + .5) * t, h = Hash01(i, j, 131);
    const P2 q{u * c - v * n, u * n + v * c};
    if (h > kGone[s.age] * 2.2 * Field(q.x, q.z, 4.1, 132)) continue;
    if (s.L.map.TopAt(q) != shape || s.L.map.Clear(q, .5) < .44) continue;
    bool free = true;
    for (const Poly& k : open) free = free && !plan::Meet(plan::Oblong(q, .62, .62, turn), k);
    for (int k : s.L.map.chunks[static_cast<size_t>(s.L.map.ChunkOf(shape))].lamps) { const plan::Lamp& l = s.L.map.lamps[static_cast<size_t>(k)]; free = free && (std::abs(l.x - q.x) > .7 || std::abs(l.z - q.z) > .7); }
    if (!free) continue;
    Base b = Standing(q.x, q.z, turn, h * 90);
    b.o.y = o.height;
    Writer d = W(p, Surface::HoleDark);
    d.Quad(b.At(-.288, -.004, -.288), b.At(.288, -.004, -.288), b.At(.288, -.004, .288), b.At(-.288, -.004, .288), {0, -1, 0});
    if (Hash01(i, j, 133) < .3) { // it hangs by one edge
      const double a = .9 + .6 * Hash01(i, j, 134), l = .57;
      Writer w = W(p, Surface::Panels);
      Paint(w, Aged(kPaint, s.age, .2));
      const Base e = b.On(0, -.01, -.285).Turned((Hash01(i, j, 135) - .5) * .1);
      Sheet(w, {e.At(-.285, 0, 0), e.At(.285, 0, 0), e.At(.285, -l * std::sin(a), l * std::cos(a)), e.At(-.285, -l * std::sin(a), l * std::cos(a))});
    }
    if (Hash01(i, j, 136) < .25) { Writer w = W(p, Surface::Gloss); Paint(w, kIron, .5); Tube(w, b.At(.1, 0, .1), b.At(.13, -.25 - .35 * Hash01(i, j, 137), .08), .006, .005, 5); }
  }
}

// ------------------------------------------------------------------ underfoot
/** A darker band along the foot of the walls of the ways. */
void Edging(Piece& p, const Site& s, const plan::Side& w) {
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(w.shape)];
  const double l = plan::Length(w.b - w.a);
  if (w.y0 > 0 || l < .6 || (o.kind != mall::Walk && o.kind != mall::Ring && o.kind != mall::Well && o.kind != mall::Patio)) return;
  const Decor& d = DecorOf(s.L, o.zone);
  const double turn = s.L.zones[static_cast<size_t>(std::max(0, o.zone))].turn, c = std::cos(turn), n = std::sin(turn), deep = .30;
  if (s.L.map.TopAt((w.a + w.b) * .5 + w.n * (deep + .1)) != w.shape) return;
  Writer f = W(p, Surface::Terrazzo);
  Paint(f, Aged(d.edge, s.age));
  const P2 q[4] = {w.a, w.b, w.b + w.n * deep, w.a + w.n * deep};
  V3 v[4];
  double uv[8];
  for (int k = 0; k < 4; ++k) { v[k] = {q[k].x, .0015, q[k].z}; uv[k * 2] = q[k].x * c + q[k].z * n; uv[k * 2 + 1] = q[k].z * c - q[k].x * n; }
  Face(f, v, {0, 1, 0}, uv, {.55f, .55f, .82f, .82f});
}
void InlayAt(Piece& p, V3 at, V3 u, V3 v, V3 n, int cell, Tint t, double cu = .98, double cv = .98) {
  Writer w = W(p, Surface::Inlay);
  Paint(w, t);
  Cell(w, at, u, v, n, cell, kInlayCols, kInlayRows, cu, cv);
}
void MedalPiece(Piece& p, const Site& s, const mall::Medal& m) {
  // its top points the way one walks to grow older
  const P2 e{std::cos(m.turn), std::sin(m.turn)}, right = plan::Left(e);
  const double half = m.stage < 4 ? 1.05 : .16;
  const Tint t = Aged(m.stage < 4 ? Tint{.72f, .52f, .22f} : Tint{.62f, .45f, .19f}, s.age);
  if (m.stage < 4) {
    Writer d = W(p, Surface::Terrazzo);
    Paint(d, Aged({.26f, .30f, .25f}, s.age));
    const uint32_t from = static_cast<uint32_t>(d.b.Verts());
    constexpr uint32_t n = 28;
    d.Push({m.at.x, .0025, m.at.z}, {0, 1, 0}, m.at.x, m.at.z);
    for (uint32_t k = 0; k < n; ++k) { const double a = 2 * kPi * k / n, x = m.at.x + 1.18 * std::cos(a), z = m.at.z + 1.18 * std::sin(a); d.Push({x, .0025, z}, {0, 1, 0}, x, z); }
    for (uint32_t k = 0; k < n; ++k) d.b.idx.insert(d.b.idx.end(), {from, from + 1 + (k + 1) % n, from + 1 + k});
    InlayAt(p, {m.at.x, .0035, m.at.z}, {right.x * 1.16, 0, right.z * 1.16}, {-e.x * 1.16, 0, -e.z * 1.16}, {0, 1, 0}, kInlayRing, t);
  }
  InlayAt(p, {m.at.x, .0042, m.at.z}, {right.x * half, 0, right.z * half}, {-e.x * half, 0, -e.z * half}, {0, 1, 0}, m.stage < 4 ? m.stage : kInlayLeaf, t);
}
void LinePiece(Piece& p, const Site& s, const mall::Line& o) {
  const P2 d = o.b - o.a, e = plan::Unit(d), side = plan::Left(e) * .045, mid = (o.a + o.b) * .5;
  const double l = plan::Length(d);
  constexpr double most = .8; // m one picture of the stripe covers
  const int n = std::max(1, static_cast<int>(std::ceil(l / most)));
  const Tint t = Aged(o.which ? Tint{.24f, .42f, .56f} : Tint{.80f, .56f, .16f}, s.age);
  for (int k = 0; k < n; ++k) {
    const P2 at = mid + e * (l * ((k + .5) / n - .5));
    InlayAt(p, {at.x, .0032, at.z}, {e.x * l / n / 2, 0, e.z * l / n / 2}, {side.x, 0, side.z}, {0, 1, 0}, kInlayStripe, t, .96, .5);
  }
}
/** Paper and rubbish in the third age, leaves in the last; stains from the second on. */
void Litter(Piece& p, const Site& s, int shape) {
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(shape)];
  if (!Grows(o.kind) || o.kind == mall::Gate) return;
  P2 lo{1e9, 1e9}, hi{-1e9, -1e9};
  for (P2 q : o.p) { lo.x = std::min(lo.x, q.x); lo.z = std::min(lo.z, q.z); hi.x = std::max(hi.x, q.x); hi.z = std::max(hi.z, q.z); }
  const double area = plan::Area(o.p);
  Rng r(Hash(static_cast<uint32_t>(shape), 6, 542));
  constexpr double kPapers[4] = {0, .010, .10, .03}, kStains[4] = {.004, .016, .05, .04}, kLeaves[4] = {0, 0, .015, .22}, kTufts[4] = {0, 0, 0, .55};
  const auto Some = [&](double each, const auto& put) {
    const double want = each * area;
    const double luck = r();
    for (int k = static_cast<int>(std::min(60.0, want) + luck); k > 0; --k) {
      const double x = r.Range(lo.x, hi.x), z = r.Range(lo.z, hi.z), a = r.Range(0, 2 * kPi), h = r();
      if (s.L.map.TopAt({x, z}) == shape && s.L.map.Clear({x, z}, .4) > .22) put(P2{x, z}, a, h);
    }
  };
  Some(kStains[s.age], [&](P2 q, double a, double h) {
    static const int cell[] = {kStainOil, kStainPatch, kStainRing, kStainScuff, kStainPatch};
    const double k = .35 + .9 * h;
    if (s.L.map.Clear(q, k) < k * .7) return;
    Mark(p, cell[static_cast<int>(a * 7) % 5], {q.x, .001, q.z}, {k * std::cos(a), 0, k * std::sin(a)}, {-k * std::sin(a), 0, k * std::cos(a)}, {0, 1, 0}, .25 + .4 * h);
  });
  Writer c = W(p, Surface::Plaster);
  Some(kPapers[s.age], [&](P2 q, double a, double h) {
    static const Tint sheet[] = {kPaper, {.78f, .70f, .52f}, {.70f, .34f, .26f}, {.52f, .62f, .66f}};
    Paint(c, Aged(sheet[static_cast<int>(h * 11) % 4], s.age), .85 + .3 * h);
    const double w = .07 + .07 * h;
    Bar(c, Standing(q.x, q.z, a), -w, .0045, -w * 1.4, w, .0075, w * 1.4, false);
  });
  Some(kLeaves[s.age], [&](P2 q, double a, double h) {
    static const Tint dry[3] = {{.94f, .86f, .76f}, {.80f, .74f, .64f}, {.90f, .94f, .78f}};
    const Tint t = dry[static_cast<int>(a * 7) % 3];
    const double clear = s.L.map.Clear(q, .8), k = .16 + .14 * h;
    if (clear < .46 && h > .35) Drift(p, {q.x, .004 + .002 * h, q.z}, std::min(.32, clear * .74), .03 + .04 * h, a, t); // along the walls they gather
    else Fallen(p, {q.x, .010 + .004 * h, q.z}, std::min(k, clear * .74), a, t);
  });
  Some(kTufts[s.age], [&](P2 q, double a, double h) {
    if (s.Moss(q) < .74) return;
    if (h > .74) { HousePlant(p, {q.x, 0, q.z}, .22 + .30 * h, Potted::Fern, Health::Fresh, Near(kLeaf, .8 + .2 * h), LookOf(q.x, q.z, 150)); return; }
    Rng own(LookOf(q.x, q.z, 151));
    Tuft(p, OfFoliage(h < .16 ? kLeafWeeds : kLeafGrass), {q.x, 0, q.z}, .18 + .34 * h, 3, .32, Near(kLeaf, .80 + .2 * std::sin(a)), own);
  });
}
void Stains(Piece& p, const Site& s, int side, const std::vector<WallHole>& holes) {
  const plan::Side& w = s.L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = s.L.map.shapes[static_cast<size_t>(w.shape)];
  const double l = plan::Length(w.b - w.a);
  if (s.age == 0 || w.y0 > 0 || l < 1.4 || o.kind == mall::Doorway || o.kind == mall::Front || o.kind == mall::Folded || o.kind == mall::WayOut) return;
  Rng r(Hash(static_cast<uint32_t>(side), 5, 541));
  const P2 e = plan::Unit(w.b - w.a);
  const V3 n{w.n.x, 0, w.n.z}, x{e.x, 0, e.z};
  const auto On = [&](int cell, double t, double y, double wide, double h, double k) { Mark(p, cell, {w.a.x + e.x * t + n.x * .002, y, w.a.z + e.z * t + n.z * .002}, {x.x * wide / 2, 0, x.z * wide / 2}, {0, -h / 2, 0}, n, k); };
  constexpr double kRuns[4] = {0, .14, .60, .80};
  for (int k = 0; k < 1 + static_cast<int>(l / 5); ++k) {
    if (r.Chance(kRuns[s.age])) {
      const double wide = r.Range(.7, 1.3), h = std::min(o.height * .6, r.Range(.8, 2.0)), t = r.Range(wide / 2, l - wide / 2), strong = r.Range(.25, .4 + .2 * s.age);
      const bool patch = r.Chance(.4);
      const double tall = Crosses(holes, t - wide / 2, t + wide / 2, .12) ? std::min(h, o.height - .24 - kShutHigh - .12) : h; // none across the glass
      if (l > wide && tall > .3) On(patch ? kStainPatch : kStainRun, t, o.height - .24 - tall / 2, wide, tall, std::min(.9, strong));
    }
  }
  if (r.Chance(.20 * s.age)) { const double wide = r.Range(.6, 1.2), t = r.Range(wide / 2, l - wide / 2), k = r.Range(.2, .5); if (!Crosses(holes, t - wide / 2, t + wide / 2, .12)) On(kStainScuff, t, .45, wide, .6, k); }
  // ivy down the walls
  if (s.age < 3 || o.kind == mall::Back || o.kind == mall::Stock) return;
  for (int k = static_cast<int>(l / 1.7); k >= 0; --k) {
    const double half = r.Range(.35, .75), down = r.Range(.7, 2.1), t = r.Range(half, std::max(half, l - half)), luck = r(), tone = r.Range(.8, 1.15);
    const P2 q = w.a + e * t;
    if (l < half * 2 || luck > .16 + .75 * s.Moss(q + w.n * .3)) continue;
    const double off = Crosses(holes, t - half, t + half, .20) ? .19 : .10; // before what stands out there
    Ivy(p, {q.x + n.x * off, o.height - .20, q.z + n.z * off}, e, half, std::min(down, o.height - .5), Near(kLeaf, tone), false);
  }
}

/** Goods on a shelf, their fronts at `z` and `deep` behind it; `row` of their picture, -1 for any of them, -2 for books, -3 for what a grocer has. */
void Goods(Piece& p, const Base& q, double x0, double x1, double y, double high, double z, double deep, int row, int age, Rng& r, bool round = false) {
  constexpr double kFull[4] = {.94, .74, .22, .06};
  const double tone = r.Range(.92, 1.05), seed = r();
  const double pick = r();
  Rng own(static_cast<uint32_t>(seed * 4294967295.0)); // the same things stand there in every age, as long as they do
  const Tint t = Aged({.98f, .96f, .93f}, age);
  if (row == -2) BookRow(p, q.On(0, y, z), x0, x1, high, deep, kFull[age], own, t, tone);
  else GoodsRow(p, q.On(0, y, z), x0, x1, high, deep, row == -1 ? static_cast<int>(pick * kGoodsRows) : row == -3 ? (pick < .55 ? 0 : pick < .80 ? 1 : pick < .95 ? 2 : 3) : row, kFull[age], own, t, tone, round);
}

// ------------------------------------------------------------------ on the walls
constexpr Tint kWares[] = {{.52f, .20f, .20f}, {.20f, .28f, .42f}, {.66f, .60f, .46f}, {.24f, .36f, .28f}, {.72f, .70f, .66f}, {.16f, .15f, .17f}, {.62f, .42f, .22f}};
/** A board on the wall of a shop with grooves for hooks and shelves, and what is sold on it. `b` in the middle of its foot, on the floor. */
void ShopWall(Piece& p, const Base& b, double w, double y0, double y1, Trade trade, Tint t, int age, Rng& r) {
  Writer g = W(p, Surface::Gloss), k = W(p, Surface::HoleDark), m = W(p, Surface::Gloss);
  const double u = w / 2;
  Paint(g, Aged(t, age), r.Range(.92, 1.05));
  Bar(g, b, -u, y0, 0, u, y1, .022, true, 16);
  for (double y = y0 + .14; y < y1 - .05; y += .16) Face(k, {b.At(-u + .004, y, .0226), b.At(u - .004, y, .0226), b.At(u - .004, y + .010, .0226), b.At(-u + .004, y + .010, .0226)}, b.z, {-u, -y, u, -y, u, -y - .01, -u, -y - .01}, {1, 1, 1, 1});
  const auto Ledge = [&](double y, double deep) {
    Paint(m, Aged({.80f, .79f, .74f}, age));
    Bar(m, b, -u + .02, y - .018, .022, u - .02, y, .022 + deep, false, 16);
    for (double e : {-1.0, 1.0}) Bar(m, b, e * (u - .12) - .006, y - .09, .022, e * (u - .12) + .006, y - .018, .022 + deep * .7, true, 8 | 16);
  };
  if (trade == Trade::Clothes) {
    constexpr double kHung[4] = {.95, .8, .35, .12};
    const int n = static_cast<int>((w - .2) / .46);
    for (int row = 0; row < 2; ++row) for (int i = 0; i < n; ++i) {
      const double x = -u + .10 + (w - .2) * (i + .5) / n, y = y1 - .10 - row * .98, luck = r(), l = r.Range(.56, .74);
      const int what = r.Int(7);
      if (luck > kHung[age] || y - l - .1 < y0) continue;
      Paint(m, kSteel);
      Tube(m, b.At(x, y + .062, .022), b.At(x, y + .070, .070), .0032, .0032, 5);
      Ball(m, b.At(x, y + .070, .070), .0048, 6, 4);
      Rng own(static_cast<uint32_t>(l * 1e7) + static_cast<uint32_t>(what));
      const double kind = own();
      Hangs(p, b.On(x, y, .042).Roll(age > 1 ? own.Range(-.09, .09) : 0), kind < .42 ? Worn::Shirt : kind < .74 ? Worn::Top : Worn::Dress, kind < .74 ? l : l + .10, .92, -.018, Aged(kWares[what], age), own);
    }
    return;
  }
  const int n = 4;
  for (int i = 0; i < n; ++i) {
    const double y = y0 + .10 + (y1 - y0 - .14) * i / n, luck = r();
    if (age == 3 && luck < .4) continue; // it has come down
    const double deep = y > 1.0 ? .20 : .26;
    Ledge(y, deep);
    switch (trade) {
      case Trade::Books: case Trade::Sound: Goods(p, b, -u + .04, u - .04, y + .001, .3, deep - .005, deep - .04, -2, age, r); break;
      case Trade::Food: Goods(p, b, -u + .04, u - .04, y + .001, .3, deep - .005, deep - .04, i % 2, age, r); break;
      case Trade::Toys: Goods(p, b, -u + .04, u - .04, y + .001, .3, deep - .005, deep - .04, i % 2 ? 3 : 2, age, r); break;
      case Trade::Shoes: {
        constexpr double kPairs[4] = {.95, .75, .25, .08};
        for (double x = -u + .20; x < u - .16; x += .33) { // pairs, all turned the same way
          const double gone = r();
          const int what = r.Int(7);
          if (gone > kPairs[age]) continue;
          Rng own(static_cast<uint32_t>(gone * 4294967295.0));
          const double way = own.Range(-.06, .06), kicked = age > 1 ? own.Range(-.5, .5) : 0, turn = .95 + way + kicked, l = own.Range(.225, .255), tone = own.Range(.75, 1);
          Shoes(p, b.On(x, y, .022 + deep * .5).Turned(turn), l, what % 2 == 0, Aged(kWares[what], age), tone, own);
        }
        break;
      }
      default: if (age < 3) Clutter(p, b.On(0, y + .001, .022 + deep / 2), -u + .10, u - .10, deep * .7, age < 2 ? .85 : .3, r); break;
    }
  }
}
/** What a wall that is not a shop front carries. The places are the same in every age; what is still there is not. */
void OnTheWall(Piece& p, const Site& s, int side, const mall::Dressing& d, const std::vector<int>& props) {
  const Level& L = s.L;
  const plan::Side& w0 = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(w0.shape)];
  if (w0.y0 > 0) return;
  switch (o.kind) { case mall::Walk: case mall::Shop: case mall::Back: case mall::Stock: case mall::Odd: case mall::Market: case mall::Food: break; default: return; }
  WallSpace w(L.map, side);
  if (w.l < .9) return;
  w.Rails(FinishOf(L, w0.shape, s.age).wall);
  Rng r(Hash(static_cast<uint32_t>(side), 5, 547));
  for (int k : d.shuts) { const mall::Shut& i = L.shuts[static_cast<size_t>(k)]; w.Take(i.at, i.w / 2 + .22, 0, 3.0, .1); }
  for (int k : d.signs) { const mall::Sign& i = L.signs[static_cast<size_t>(k)]; w.Take(i.at, i.w / 2 + .1, i.y - .4, i.y + .4, .1); }
  for (int k = 0; k < 2; ++k) w.Take({L.handle[k].x, L.handle[k].z}, 1.3, 0, 3, .4);
  w.TakeThings(props);
  const int age = s.age;
  const Trade trade = o.kind == mall::Shop ? static_cast<Trade>(L.tradeOf[static_cast<size_t>(w0.shape)]) : Trade::Empty;
  constexpr double kKept[4] = {1, .96, .62, .34};
  const Tint metal = Aged({.62f, .62f, .58f}, age), wood = Aged({.46f, .31f, .19f}, age), cork = Aged({.52f, .38f, .22f}, age), red = Aged({.52f, .13f, .10f}, age);
  double t = 0;
  // the boards with the goods first: they need the most room
  if (o.kind == mall::Shop && trade != Trade::Empty && trade != Trade::Cafe && trade != Trade::Home) {
    static const Tint paint[] = {{.84f, .82f, .76f}, {.60f, .46f, .30f}, {.72f, .72f, .70f}, {.50f, .56f, .52f}};
    const Tint board = paint[Hash(static_cast<uint32_t>(w0.shape), 3, 548) % 4];
    for (int k = static_cast<int>(w.l / 2.0); k > 0; --k) {
      const double wide = r.Chance(.5) ? 2.3 : 1.5, skip = r();
      if (skip < .22 || !w.Find(r, wide, .30, 2.42, &t, .25)) continue;
      Rng own(Hash(static_cast<uint32_t>(side), static_cast<uint32_t>(k), 549));
      ShopWall(p, w.Foot(t, 0), wide - .06, .34, 2.36, trade, board, age, own);
    }
  }
  const double each = o.kind == mall::Walk ? 1.9 : o.kind == mall::Back ? 2.2 : 1.7;
  for (int k = std::max(1, static_cast<int>(w.l / each)); k > 0; --k) {
    const double pass = r(), x = r(), luck = r(), a = r(), roll = r.Range(-.03, .03) * (1 + 2 * age);
    if (pass < .18) continue;
    Rng own(Hash(static_cast<uint32_t>(side), static_cast<uint32_t>(k), 550));
    const bool kept = luck < kKept[age];
    const int poster = static_cast<int>(a * 12);
    const auto Poster = [&](int n) {
      const double low = w.Above(1.12, 2.38), y = low + .63;
      if (!w.Find(r, n * 1.02, low, low + 1.26, &t)) return;
      for (int j = 0; j < n; ++j) if (own.Chance(kKept[age])) PosterAt(p, w.At(t + (j - (n - 1) / 2.0) * 1.0, y).Roll(roll).On(0, -y, 0), y, 0, poster + j * 5, age, own());
    };
    switch (o.kind) {
      case mall::Walk: case mall::Food: case mall::Market:
        if (x < .40) Poster(a < .5 ? 1 : a < .8 ? 2 : 3);
        else if (x < .52) { if (w.Find(r, .32, .85, 1.55, &t) && kept) Extinguisher(p, w.Hang(t, 1.15)); }
        else if (x < .60) { if (w.Find(r, .70, .95, 1.75, &t) && kept) HoseReel(p, w.Hang(t, 1.35), red); }
        else if (x < .74) { const double vw = .4 + .4 * a; if (w.Find(r, vw + .06, w.high - .85, w.high - .42, &t)) Vent(p, w.Hang(t, w.high - .62), vw, .30, metal); }
        else if (x < .82) { if (w.Find(r, .12, .26, .40, &t)) Outlet(p, w.At(t, .33), metal); }
        else if (x < .93) { if (w.Find(r, 1.3, 1.10, 1.98, &t) && kept) NoticeBoard(p, w.Hang(t, 1.54), 1.2, .80, metal, cork, own, {kSheetNotice, kSheetNews, kSheetMap, kSheetCard, kSheetPostcard, kSheetRules, kSheetMenu}); }
        else if (w.Find(r, .72, .72, 2.28, &t)) LookingGlass(p, w.Hang(t, 1.50), .60, 1.46, metal);
        break;
      case mall::Back:
        if (x < .26) { if (w.Find(r, .14, 0, w.high - .02, &t)) { const double rad = .02 + .03 * a; Riser(p, w.Foot(t, 0), w.high, rad, Aged({.56f, .54f, .48f}, age)); } }
        else if (x < .38) { if (w.Find(r, .32, .85, 1.55, &t) && kept) Extinguisher(p, w.Hang(t, 1.15)); }
        else if (x < .50) { const double vw = .3 + .3 * a; if (w.Find(r, vw + .06, w.high - .55, w.high - .15, &t)) Vent(p, w.Hang(t, w.high - .35), vw, .24, metal); }
        else if (x < .60) { if (w.Find(r, .92, 1.10, 1.86, &t) && kept) NoticeBoard(p, w.Hang(t, 1.48), .82, .60, metal, cork, own, {kSheetNotice, kSheetRules, kSheetCalendar, kSheetNote, kSheetHours}); }
        else if (x < .70) { if (w.Find(r, .12, 1.16, 1.32, &t, .08)) Switch(p, w.Hang(t, 1.24), metal); }
        else if (x < .80) { if (w.Find(r, .30, 0, 1.5, &t) && kept) Broom(p, w.Foot(t, 0), Aged({.52f, .42f, .28f}, age)); }
        else if (x < .90) { if (w.Find(r, .32, 0, .34, &t) && kept) Bucket(p, w.Foot(t, .02), Aged({.40f, .46f, .50f}, age)); }
        else if (w.Find(r, .5, 0, .4, &t)) PaperPile(p, w.Foot(t, .03), .10 + .2 * a, own);
        break;
      case mall::Stock:
        if (x < .34) { const double bw = .8 + .8 * a; if (w.Find(r, bw + .1, 1.40, 1.98, &t) && kept) WallShelf(p, w.Hang(t, 1.58), bw, .24, metal, age < 2 ? .85 : .3, own); }
        else if (x < .5) { if (w.Find(r, .30, 0, 1.5, &t) && kept) Broom(p, w.Foot(t, 0), Aged({.52f, .42f, .28f}, age)); }
        else if (x < .64) { if (w.Find(r, .5, 0, .4, &t)) PaperPile(p, w.Foot(t, .03), .10 + .3 * a, own); }
        else if (x < .78) { if (w.Find(r, .9, .74, 1.76, &t) && kept) Hooks(p, w.Hang(t, 1.62), .8, wood, .6, own); }
        else if (x < .90) { if (w.Find(r, .14, 0, w.high - .02, &t)) Riser(p, w.Foot(t, 0), w.high, .03, metal); }
        else if (w.Find(r, .12, 1.16, 1.32, &t, .08)) Switch(p, w.Hang(t, 1.24), metal);
        break;
      default: // shops
        if (trade == Trade::Cafe || trade == Trade::Home) {
          if (x < .22) Poster(1);
          else if (x < .44) { const double bw = 1.0 + .7 * a; if (w.Find(r, bw + .1, 1.44, 2.02, &t) && kept) WallShelf(p, w.Hang(t, 1.60), bw, .22, wood, age < 2 ? .9 : .3, own); }
          else if (x < .62) { if (w.Find(r, .72, 1.20, 2.10, &t) && kept) FramedSheet(p, w.Hang(t, 1.66).Roll(roll), trade == Trade::Cafe ? kSheetMenu : a < .5 ? kSheetPlant : kSheetPostcard, trade == Trade::Cafe || a < .5 ? .52 : .66, trade == Trade::Cafe || a < .5 ? .74 : .46, wood); }
          else if (x < .74) { if (w.Find(r, .5, 1.72, 2.16, &t) && kept) WallClock(p, w.Hang(t, 1.94), .18, wood, own); }
          else if (x < .86) { if (w.Find(r, .92, .95, 2.05, &t)) LookingGlass(p, w.Hang(t, 1.50), .80, 1.00, wood); }
          else if (w.Find(r, 1.0, .74, 1.76, &t) && kept) Hooks(p, w.Hang(t, 1.62), .9, wood, .3, own);
          break;
        }
        if (x < .30) Poster(a < .6 ? 1 : 2);
        else if (x < .44) { if (w.Find(r, .72, .60, 2.12, &t)) LookingGlass(p, w.Hang(t, 1.36), .60, 1.42, metal); }
        else if (x < .58) { const double vw = .4 + .3 * a; if (w.Find(r, vw + .06, w.high - .60, w.high - .20, &t)) Vent(p, w.Hang(t, w.high - .40), vw, .28, metal); }
        else if (x < .70) { if (w.Find(r, .12, .26, .40, &t)) Outlet(p, w.At(t, .33), metal); }
        else if (x < .80) { if (w.Find(r, .12, 1.16, 1.32, &t, .08)) Switch(p, w.Hang(t, 1.24), metal); }
        else if (trade == Trade::Empty) { // what is left where shelves were
          const double sw = 1.2 + a, sh = 1.7;
          if (w.Find(r, sw, .25, .25 + sh, &t)) { const V3 at{w.Spot(t, .002).x, .25 + sh / 2, w.Spot(t, .002).z}; Mark(p, kStainPatch, at, {w.x.x * sw / 2, 0, w.x.z * sw / 2}, {0, -sh / 2, 0}, w.n, .5); }
        }
        else if (w.Find(r, .42, 1.42, 1.96, &t) && kept) FramedSheet(p, w.Hang(t, 1.70).Roll(roll), kSheetDiploma, .34, .46, metal);
        break;
    }
  }
}

/** Turned like Lathe, but pressed flat: the frame's z is shorter than 1. */
void Flat(Writer& w, const Base& b, const std::vector<Ring>& outline, int sides) {
  const size_t from = w.b.nrm.size();
  Lathe(w, b, outline, sides);
  for (size_t k = from; k < w.b.nrm.size(); k += 3) {
    const V3 n = Norm({w.b.nrm[k], w.b.nrm[k + 1], w.b.nrm[k + 2]});
    w.b.nrm[k] = static_cast<float>(n.x); w.b.nrm[k + 1] = static_cast<float>(n.y); w.b.nrm[k + 2] = static_cast<float>(n.z);
  }
}

// ------------------------------------------------------------------ what stands about: +z is towards the wall behind it
struct Maker : Stock {
  const Site& s;
  const Decor& d;
  int kind; // of the room
  int age;
  Maker(Piece& piece, const plan::Prop& prop, const Site& site) : Stock(piece, prop, Aged({.60f, .40f, .24f}, site.age)), s(site), d(DecorOf(site.L, site.L.map.shapes[static_cast<size_t>(prop.shape)].zone)),
      kind(site.L.map.shapes[static_cast<size_t>(prop.shape)].kind), age(site.age) {}

  Writer Old(Surface what, Tint t, double k = 1) const { return Of(what, Aged(t, age), k); }
  void Row(const Base& q, double x0, double x1, double y, double high, double z, double deep, int row, bool round = false) { Goods(p, q, x0, x1, y, high, z, deep, row, age, r, round); }
  int Sells() const {
    const int t = s.L.tradeOf[static_cast<size_t>(o.shape)];
    if (kind == mall::Stock) return 2;
    if (kind == mall::Market) return -3;
    switch (static_cast<Trade>(t)) { case Trade::Books: case Trade::Sound: return -2; case Trade::Food: return -3; case Trade::Shoes: case Trade::Clothes: return 2; case Trade::Toys: case Trade::Home: return 3; default: return -1; }
  }
  void ShelfPiece() {
    const bool store = kind == mall::Stock, both = o.d > .46 && o.h < 1.8;
    const int sells = Sells(), n = std::max(2, static_cast<int>(o.h / .40));
    Writer w = store ? Old(Surface::Metal, {.46f, .50f, .54f}) : sells == -2 ? Of(Surface::Wood, wood) : Old(Surface::Gloss, {.80f, .79f, .74f});
    for (double e : {-1.0, 1.0}) Bar(w, b, e < 0 ? -u : u - .03, 0, -v, e < 0 ? -u + .03 : u, o.h, v, true, 0);
    const double back = both ? 0 : v - .02;
    if (!store) { Paint(w, sells == -2 ? wood : Aged({.70f, .69f, .64f}, age), .75); Bar(w, b, -u + .03, .08, back - .012, u - .03, o.h, back + .012, false, 1 | 2 | 4); }
    Paint(w, sells == -2 ? wood : store ? Aged({.46f, .50f, .54f}, age) : Aged({.80f, .79f, .74f}, age));
    Bar(w, b, -u + .03, 0, -v + .02, u - .03, .10, v - .02, false, 1 | 2 | 4);
    for (int k = 0; k < n; ++k) {
      const double y = .10 + (o.h - .12) * k / n, high = (o.h - .12) / n - .035;
      if (k) Bar(w, b, -u + .03, y - .022, -v + .01, u - .03, y, both ? v - .01 : v, false, 1 | 2);
      for (double e : {-1.0, 1.0}) {
        if (e > 0 && !both) continue;
        const Base q = e < 0 ? Fore(0, 0, 0) : b;
        Row(q, -u + .035, u - .035, y + .001, high, v - (store ? .06 : .02), both ? v - .04 : o.d - .06, sells);
      }
    }
    if (!store && sells != -2 && o.h > 1.1) { // its ends: a frame round a pressed panel, a strip for prices, sometimes a bill
      const double wide = o.d - .10, y0 = .16, y1 = o.h - .10;
      const uint32_t bill = r.Int(5);
      Writer f = Old(Surface::Gloss, Near(d.trim, 1.0)), in = Old(Surface::Gloss, {.80f, .79f, .74f}, .80);
      for (double e : {-1.0, 1.0}) {
        const Base q = b.On(e * u, 0, 0).Turned(e > 0 ? kPi / 2 : -kPi / 2); // -z looks away from the shelf
        for (double x : {-1.0, 1.0}) Bar(f, q, x * wide / 2 - .018, y0 - .06, -.012, x * wide / 2 + .018, y1 + .05, 0, true, 32);
        for (double y : {y0 - .05, o.h * .52, y1 + .04}) Bar(f, q, -wide / 2 + .018, y - .018, -.010, wide / 2 - .018, y + .018, 0, false, 1 | 2 | 32);
        const int ribs = std::max(2, static_cast<int>(wide / .16));
        for (int k = 1; k < ribs; ++k) { const double x = -wide / 2 + wide * k / ribs; Bar(in, q, x - .006, y0, -.006, x + .006, o.h * .52 - .03, 0, false, 32); }
        const int cell = bill == 0 ? kSheetMenu : bill == 1 ? kSheetNotice : kSheetCard;
        if (bill < 3 && wide > .34) Leaflet(p, q.On(0, o.h * .76, -.004).Turned(kPi), cell, std::min(wide * .94, SheetMetres(cell)), {.90f, .86f, .74f});
      }
    }
    if (kind == mall::Market && both && r.Chance(.5)) { Writer t = Old(Surface::Gloss, {.80f, .28f, .20f}); Bar(t, b, -u, o.h, -v + .1, u, o.h + .02, v - .1, false, 0); }
    if (age == 3 && r.Chance(.35)) { const double x = r.Range(-.5, .5) * u, h = r.Range(.4, .8); Ivy(p, b.At(x, o.h + .02, -v - .015), {b.x.x, b.x.z}, .3, std::min(h, o.h), kLeaf, true); }
  }
  void RackPiece() { // clothes on a rail
    Writer m = Old(Surface::Gloss, {.66f, .66f, .64f});
    for (double e : {-1.0, 1.0}) { Tube(m, b.At(e * (u - .06), .03, 0), b.At(e * (u - .06), o.h, 0), .014, .014, 6); Tube(m, b.At(e * (u - .06), .03, -v + .03), b.At(e * (u - .06), .03, v - .03), .014, .014, 6); }
    Tube(m, b.At(-u + .06, o.h, 0), b.At(u - .06, o.h, 0), .013, .013, 6);
    for (double e : {-1.0, 1.0}) { Ball(m, b.At(e * (u - .06), o.h, 0), .0155, 8, 4); for (double z : {-1.0, 1.0}) Ball(m, b.At(e * (u - .06), .03, z * (v - .03)), .0155, 8, 4); }
    static const Tint cloth[] = {{.52f, .20f, .20f}, {.20f, .28f, .42f}, {.66f, .60f, .46f}, {.24f, .36f, .28f}, {.72f, .70f, .66f}, {.16f, .15f, .17f}, {.62f, .42f, .22f}};
    constexpr double kFull[4] = {.92, .72, .28, .10};
    const int first = r.Int(7), n = static_cast<int>((o.w - .3) / .085);
    for (int k = 0; k < n; ++k) {
      const double luck = r(), lean = r.Range(-.05, .05), l = r.Range(.62, .95), tone = r.Range(.8, 1.1);
      if (luck > kFull[age]) continue;
      Rng own(static_cast<uint32_t>(luck * 4294967295.0));
      OnRail(p, b.On(-u + .16 + .085 * k, o.h, 0).Turned(lean), l, (first + k / 4) % 3 > 0, Aged(cloth[(first + k / 4) % 7], age), tone, own);
    }
  }
  void PlanterPiece() {
    const bool small = o.w < .8;
    Writer t = Old(small ? Surface::Gloss : Surface::Terrazzo, small ? Tint{.66f, .42f, .30f} : Near(d.edge, 1.4)), e = Old(Surface::Ground, {.50f, .40f, .32f});
    const double lip = small ? .04 : .09;
    Bar(t, b, -u, 0, -v, u, o.h, -v + lip, false); Bar(t, b, -u, 0, v - lip, u, o.h, v, false);
    Bar(t, b, -u, 0, -v + lip, -u + lip, o.h, v - lip, false, 4 | 16 | 32); Bar(t, b, u - lip, 0, -v + lip, u, o.h, v - lip, false, 4 | 16 | 32);
    e.Quad(b.At(-u + lip, o.h - .07, -v + lip), b.At(u - lip, o.h - .07, -v + lip), b.At(u - lip, o.h - .07, v - lip), b.At(-u + lip, o.h - .07, v - lip), {0, 1, 0});
    // the same ones in every age, watered and not
    static const Potted kinds[6] = {Potted::Broad, Potted::Palm, Potted::Fig, Potted::Strap, Potted::Fern, Potted::Sword};
    const Health health = age == 0 ? Health::Fresh : age == 1 ? Health::Tired : age == 2 ? Health::Dead : Health::Wild;
    const Tint green = age == 2 ? kDry : age == 1 ? Tint{.92f, .94f, .78f} : kLeaf;
    const int first = r.Int(4), low = 3 + r.Int(3), n = small ? 1 : 2 + static_cast<int>(o.w * 1.1);
    for (int k = 0; k < n; ++k) { // the tall ones in a row, not quite
      const double across = (k + .5) / n, x = small ? 0 : (2 * across - 1) * (u - .30) + r.Range(-.12, .12), z = small ? 0 : r.Range(-.3, .3) * (v - .28), h = r.Range(.85, 1.25), luck = r();
      if (luck < (age == 1 ? .10 : age == 2 ? .25 : 0)) continue; // this one has gone altogether
      const int one = small ? static_cast<int>(luck * 6) % 6 : k % 2 ? (first + 1) % 4 : first;
      HousePlant(p, b.At(x, o.h - .072, z), (small ? one == 5 ? .5 : .62 : one == 2 ? 1.55 : 1) * h * (age == 3 ? 1.25 : 1), kinds[one], health, green, LookOf(luck, h, 152));
    }
    if (!small) for (int k = 0; k < 2 * n; ++k) { // the low ones round the edge
      const double x = (2 * (k / 2 + .5) / n - 1) * (u - .24) + r.Range(-.16, .16), z = (k % 2 ? 1 : -1) * (v - .24), h = r.Range(.8, 1.2), luck = r();
      if (luck < (age == 0 ? .10 : age == 1 ? .30 : age == 2 ? .40 : 0)) continue;
      HousePlant(p, b.At(x, o.h - .072, z), .42 * h * (age == 3 ? 1.3 : 1), kinds[low], health, green, LookOf(luck, h, 153));
    }
    if (age > 0) for (int k = 0; k < 3; ++k) { const double x = r.Range(-1, 1) * (u - .34), z = r.Range(-1, 1) * (v - .34), a = r.Range(0, 6); if (!small && age > 1) Fallen(p, b.At(x, o.h - .064 + .001 * k, z), .20, a, kDry); }
    if (age == 3 && !small) for (int k = 0; k < 3 * n; ++k) { // and what nobody planted
      const double x = r.Range(-1, 1) * (u - .16), z = r.Range(-1, 1) * (v - .16), h = r.Range(.22, .48), luck = r();
      Rng own(LookOf(luck, h, 154));
      Tuft(p, OfFoliage(luck < .3 ? kLeafWeeds : kLeafGrass), b.At(x, o.h - .07, z), h, 3, .35, green, own);
    }
    if (age == 3 && !small) for (double q : {-1.0, 1.0}) { const double x = r.Range(-.5, .5) * u, h = r.Range(.35, .55); Ivy(p, b.At(x, o.h + .03, q * (v + .02)), {b.x.x, b.x.z}, .45, h, kLeaf, true); }
  }
  void BenchPiece() {
    if (kind == mall::Cinema || kind == mall::Shop) { // upholstered
      Writer c = Old(Surface::Cloth, kind == mall::Cinema ? Tint{.46f, .12f, .14f} : Tint{.36f, .34f, .32f}), w = Of(Surface::Wood, wood, .7);
      Bar(w, b, -u + .04, .02, -v + .05, u - .04, .14, v - .05, false);
      Soft(c, b, -u, .14, -v, u, o.h, v, .05);
      return;
    }
    Writer w = Of(Surface::Wood, wood, 1.15), m = Old(Surface::Gloss, {.20f, .22f, .22f});
    for (int k = 0; k < 5; ++k) { const double z = -v + o.d * (k + .5) / 5, slip = age > 1 && r.Chance(.2) ? r.Range(.1, .4) : 0; Bar(w, b, -u + slip, o.h - .035, z - .042, u, o.h, z + .042, false, 0); }
    for (double e : {-1.0, 1.0}) { const double x = e * (u - .28); Bar(m, b, x - .03, .02, -v + .03, x + .03, .05, v - .03, false, 0); Bar(m, b, x - .025, .05, -.04, x + .025, o.h - .06, .04, true, 4 | 8); Bar(m, b, x - .03, o.h - .06, -v + .03, x + .03, o.h - .036, v - .03, false, 0); }
  }
  void BinPiece() {
    Writer m = Old(Surface::Gloss, Near(d.trim, 1.1)), h = Of(Surface::HoleDark, {1, 1, 1});
    const double k = u - .01;
    Lathe(m, b, {{k * .92, 0}, {k, .03}, {k, .74}, {k * .96, .76}}, 14);
    Lathe(m, b, {{k * .96, .84}, {k, .86}, {k, .92}, {k * .7, o.h - .02}, {0, o.h}}, 14);
    Lathe(h, b, {{k * .90, .75}, {k * .90, .85}}, 14);
    for (int i = 0; i < 4; ++i) { const double a = i * kPi / 2 + .4; Tube(m, b.At(k * .94 * std::cos(a), .75, k * .94 * std::sin(a)), b.At(k * .94 * std::cos(a), .85, k * .94 * std::sin(a)), .012, .012, 5); }
  }
  void TillOn(double x, double y, double z) {
    Writer g = Old(Surface::Gloss, {.62f, .60f, .54f}), k = Old(Surface::Gloss, {.16f, .16f, .16f});
    const Base q = b.On(x, y, z);
    Bar(g, q, -.18, 0, -.20, .18, .10, .18, false);
    Bar(g, q, -.17, .10, -.02, .17, .22, .16, false);
    Bar(k, q.On(0, .10, -.12).Tip(-.25), -.14, 0, -.09, .14, .02, .09, false);
    Bar(g, q, -.05, .22, .05, .05, .34, .09, true); Bar(k, q, -.10, .34, .03, .10, .43, .10, false);
  }
  void CounterPiece() {
    const bool bar = kind == mall::Food || kind == mall::Cinema;
    Writer t = Old(bar ? Surface::Tile : Surface::Wood, bar ? Near(d.edge, 1.5) : Tint{.62f, .44f, .28f}), c = Old(Surface::Gloss, bar ? Tint{.70f, .68f, .62f} : Tint{.34f, .30f, .27f});
    Bar(c, b, -u + .04, 0, -v + .07, u - .04, .09, v - .02, false, 4 | 8);
    Bar(t, b, -u + .02, .09, -v + .04, u - .02, o.h - .04, v, false, 4 | 8);
    Bar(c, b, -u, o.h - .04, -v, u, o.h, v, false, 0);
    if (bar) {
      // a hood of glass over nothing, and a board of what there was
      Writer m = Old(Surface::Gloss, kSteel);
      const int n = std::max(1, static_cast<int>(o.w / 1.3));
      for (int k = 0; k < n; ++k) { const double x = -u + o.w * (k + .5) / n; Bar(m, b, x - .45, o.h, .02, x + .45, o.h + .015, v - .10, false); Tube(m, b.At(x - .45, o.h, v - .12), b.At(x - .45, o.h + .30, v - .12), .010, .010, 5); Tube(m, b.At(x + .45, o.h, v - .12), b.At(x + .45, o.h + .30, v - .12), .010, .010, 5); Bar(m, b, x - .47, o.h + .30, .06, x + .47, o.h + .315, v - .08, false, 0); }
      Row(Fore(0, 0, 0), -u + .1, -u + std::min(1.3, o.w * .45), o.h + .016, .26, -.06, .12, 1, true);
    }
    TillOn(u - .30, o.h, -.02);
    if (age < 2 && r.Chance(.5)) { Writer g = Old(Surface::Gloss, {.72f, .24f, .18f}); Lathe(g, b.On(-u + .25, o.h, -.05), {{.05, 0}, {.06, .10}, {.05, .10}, {.045, .02}, {0, .02}}, 10); }
  }
  /** A shop that sells tables has square ones. */
  bool Square() const { return kind == mall::Shop && s.L.tradeOf[static_cast<size_t>(o.shape)] == static_cast<int>(Trade::Home); }
  void TablePiece() {
    Writer t = Old(Surface::Gloss, kind == mall::Food ? Tint{.84f, .80f, .70f} : Tint{.60f, .42f, .28f}), m = Old(Surface::Gloss, {.24f, .24f, .24f});
    if (Square()) {
      Writer w = Of(Surface::Wood, wood);
      Bar(w, b, -u, o.h - .035, -v, u, o.h, v, false, 0);
      for (double e : {-1.0, 1.0}) for (double f : {-1.0, 1.0}) Bar(w, b, e * (u - .05) - .025, 0, f * (v - .05) - .025, e * (u - .05) + .025, o.h - .035, f * (v - .05) + .025, true, 4 | 8);
    } else {
      Lathe(t, b, {{0, o.h - .03}, {u * .98, o.h - .03}, {u, o.h - .015}, {u * .98, o.h}, {0, o.h}}, 16);
      Lathe(m, b, {{u * .55, 0}, {u * .55, .015}, {.035, .05}, {.03, .10}, {.03, o.h - .06}, {.12, o.h - .03}}, 10);
    }
    if (age == 0 && r.Chance(.35)) { Writer c = Of(Surface::Gloss, {.88f, .86f, .80f}); const double x = r.Range(-.15, .15), z = r.Range(-.15, .15); Lathe(c, b.On(x, o.h, z), {{.028, 0}, {.038, .08}, {.034, .08}, {.026, .01}, {0, .01}}, 9); }
  }
  void ChairPiece() {
    static const Tint seat[] = {{.70f, .36f, .20f}, {.30f, .46f, .44f}, {.72f, .60f, .28f}, {.42f, .24f, .26f}};
    Writer c = Old(Surface::Gloss, seat[(s.L.map.shapes[static_cast<size_t>(o.shape)].zone + 7) % 4], r.Range(.85, 1.05)), m = Old(Surface::Gloss, {.58f, .58f, .56f});
    Base q = b;
    constexpr double y = .44;
    if (age >= 1) q = b.Turned(r.Range(-.14, .14) * age); // pushed about
    for (double e : {-1.0, 1.0}) {
      Tube(m, q.At(e * (u - .03), 0, -v + .03), q.At(e * (u - .06), y, -v + .06), .010, .010, 5);
      Tube(m, q.At(e * (u - .03), 0, v - .03), q.At(e * (u - .05), y, v - .07), .010, .010, 5);
      Tube(m, q.At(e * (u - .05), y, v - .07), q.At(e * (u - .06), o.h - .06, v - .02), .010, .010, 5);
    }
    Soft(c, q, -u + .02, y - .01, -v + .03, u - .02, y + .02, v - .04, .012);
    Bar(c, q.On(0, y + .16, v - .045).Tip(.10), -u + .03, 0, -.008, u - .03, o.h - y - .17, .008, false, 0);
  }
  void BustPiece() { // a figure without a head
    Writer c = kind == mall::Odd ? Old(Surface::Gloss, {.80f, .76f, .70f}) : Old(Surface::Cloth, {.70f, .64f, .54f}), m = Old(Surface::Gloss, {.22f, .20f, .18f});
    Lathe(m, b, {{.19, 0}, {.19, .012}, {.05, .035}, {.016, .05}, {.016, .86}}, 12);
    Base q = b.On(0, .86, 0);
    q.z = b.Dir(0, 0, .66); // flatter than it is wide
    Flat(c, q, {{0, -.03}, {.13, 0}, {.175, .08}, {.165, .16}, {.125, .30}, {.15, .44}, {.19, .56}, {.185, .64}, {.10, .70}, {.055, .74}, {.052, .80}, {0, .81}}, 14);
    if (kind != mall::Odd && age < 2) {
      static const Tint wear[] = {{.40f, .16f, .20f}, {.18f, .26f, .38f}, {.62f, .54f, .38f}, {.26f, .34f, .26f}};
      Writer g = Old(Surface::Cloth, wear[r.Int(4)]);
      Flat(g, q, {{.24, -.36}, {.20, -.05}, {.185, .08}, {.175, .16}, {.135, .30}, {.16, .44}, {.20, .56}, {.195, .645}, {.11, .705}}, 14);
    }
  }
  void PhonePiece() {
    Writer m = Old(Surface::Gloss, {.62f, .64f, .62f}), c = Old(Surface::Gloss, Near(d.trim, 1.3)), k = Of(Surface::Gloss, {.05f, .05f, .05f});
    Bar(c, b, -u, .30, v - .05, u, o.h, v, true, 0);
    for (double e : {-1.0, 1.0}) Bar(c, b, e < 0 ? -u : u - .03, .75, -v, e < 0 ? -u + .03 : u, o.h, v - .05, true, 32);
    Bar(c, b, -u + .03, o.h - .16, -v, u - .03, o.h, v - .05, false, 1 | 2 | 32);
    Bar(m, b, -u + .03, .75, -v + .10, u - .03, .78, v - .05, false, 32 | 1 | 2);
    for (double e : {-1.0, 1.0}) Bar(m, b, e * (u - .10) - .03, 0, v - .05, e * (u - .10) + .03, .30, v, true, 4 | 8);
    const Base f = Fore(0, 1.0, v - .05);
    Bar(m, f, -.15, 0, 0, .15, .52, .15, true, 16);
    Bar(k, f, -.06, .30, .15, .10, .36, .154, false, 16); // a slot of a window
    for (int i = 0; i < 12; ++i) { const double x = -.03 + .042 * (i % 3), y = .24 - .045 * (i / 3); Bar(k, f, x - .014, y - .014, .15, x + .014, y + .014, .158, false, 16); }
    // the receiver: on its hook, or hanging by its cord
    const bool off = age >= 1 && r.Chance(.4);
    const Base h = off ? f.On(-.22, -.42, .10) : f.On(-.105, .10, .165);
    Tube(k, h.At(0, .02, 0), h.At(0, .22, 0), .016, .016, 6);
    for (double y : {.02, .22}) Tube(k, h.At(0, y, -.01), h.At(0, y, .035), .026, .024, 8);
    Tube(k, h.At(0, .02, 0), f.At(-.02, off ? -.02 : .02, .15), .006, .006, 5);
  }
  void VendingPiece() {
    static const Tint paint[] = {{.50f, .055f, .050f}, {.060f, .13f, .30f}, {.070f, .20f, .14f}, {.66f, .62f, .52f}};
    const Tint t = paint[r.Int(4)];
    Vendor m;
    m.f = Fore(0, 0, -v + .004);
    m.w = o.w; m.d = o.d - .02; m.h = o.h;
    m.body = t;
    m.age = age;
    m.lit = mall::Shines(o.look, age) ? 1 : 0;
    m.look = o.look;
    VendingMachine(p, m);
  }
  void TrolleyPiece() { // front towards +z
    Writer m = age >= 2 ? Of(Surface::Gloss, kRust, r.Range(.9, 1.5)) : Old(Surface::Gloss, {.62f, .63f, .63f}), h = Old(Surface::Gloss, {.66f, .16f, .14f}), k = Of(Surface::Gloss, {.07f, .07f, .07f});
    const double y0 = .48, y1 = .94, a = u - .03, z0 = -v + .13, z1 = v - .04, in = .05;
    const auto Wire = [&](V3 p0, V3 p1, double t = .005) { Tube(m, p0, p1, t, t, 4); };
    for (double e : {-1.0, 1.0}) {
      Wire(b.At(e * a, y1, z0), b.At(e * (a - in), y1 - .08, z1), .008);
      Wire(b.At(e * (a - in), y0, z0 + .03), b.At(e * (a - in * 2), y0 + .06, z1 - .05), .008);
      for (int i = 0; i <= 5; ++i) { const double t = i / 5.0; Wire(b.At(e * (a - in * t), y1 - .08 * t, z0 + (z1 - z0) * t), b.At(e * (a - in - in * t), y0 + .06 * t, z0 + .03 + (z1 - z0 - .08) * t)); }
      Wire(b.At(e * (a - .025), .70, z0 + .015), b.At(e * (a - in * 1.5), .70, z1 - .025));
      Wire(b.At(e * (a - .03), .14, z0), b.At(e * (a - .06), .14, z1 - .06), .010);
      Wire(b.At(e * (a - .03), .14, z0), b.At(e * a, y1 + .04, z0 - .05), .010);
      Wire(b.At(e * (a - .05), .14, z1 - .22), b.At(e * (a - in), y0, z0 + .30), .008);
      for (double z : {z0 + .04, z1 - .10}) { Tube(k, b.At(e * (a - .05) - .014, .055, z), b.At(e * (a - .05) + .014, .055, z), .052, .052, 8); for (double q : {-1.0, 1.0}) Disc(k, b.At(e * (a - .05) + q * .014, .055, z), b.Dir(q, 0, 0), .052, 8); Wire(b.At(e * (a - .05), .06, z), b.At(e * (a - .05), .14, z), .009); }
    }
    for (int i = 0; i < 5; ++i) { const double x = (i / 2.0 - 1) * (a - in * 2); Wire(b.At(x, y0 + .06, z1 - .05), b.At(x * 1.05, y1 - .08, z1)); Wire(b.At(x, y0, z0 + .03), b.At(x, y0 + .06, z1 - .05)); Wire(b.At(x, y0, z0 + .03), b.At(x * 1.1, y1, z0)); }
    Wire(b.At(-a + in, y1 - .08, z1), b.At(a - in, y1 - .08, z1), .008);
    Wire(b.At(-a, y1, z0), b.At(a, y1, z0), .008);
    Tube(h, b.At(-a, o.h - .02, z0 - .06), b.At(a, o.h - .02, z0 - .06), .015, .015, 7);
  }
  void TillPiece() { // a checkout: the belt runs along z
    Writer c = Old(Surface::Gloss, {.80f, .78f, .72f}), k = Old(Surface::Cloth, {.10f, .10f, .10f}), m = Old(Surface::Gloss, {.62f, .20f, .16f});
    Bar(c, b, -u, .06, -v, u * .35, o.h - .10, v, false);
    Bar(k, b, -u + .06, o.h - .10, -v + .10, u * .35 - .06, o.h - .085, v - .70, false);
    Bar(c, b, -u, o.h - .10, v - .68, u * .35, o.h - .06, v, false);
    for (double x : {-u, u * .35 - .05}) Bar(c, b, x, o.h - .10, -v, x + .05, o.h - .06, v - .68, false, 4 | 32);
    Bar(m, b, -u, .30, -v - .002, u * .35, .40, -v, false, 1 | 2 | 4 | 8 | 32);
    Bar(c, b, u * .35, 0, -v + .85, u, .72, v - .10, false);
    const Base old = b;
    b = b.Turned(-kPi / 2);
    TillOn(.10, .72, -u * .72);
    b = old;
    Tube(c, b.At(u * .6, .72, v - .16), b.At(u * .6, 2.05, v - .16), .018, .018, 7);
    Writer g = W(p, Surface::SignBox);
    Paint(g, Aged({.86f, .74f, .40f}, age));
    g.a = age == 0 ? 1.f : 0.f;
    Bar(g, b, u * .6 - .11, 2.05, v - .27, u * .6 + .11, 2.27, v - .05, true, 0);
    for (size_t k0 = (g.b.Verts() - 24) * 2; k0 < g.b.uv0.size(); k0 += 2) { g.b.uv0[k0] = .004f; g.b.uv0[k0 + 1] = .04f; } // plain light
  }
  void CratePiece() {
    if (kind == mall::Stock || kind == mall::Shop) { // cardboard, some of it crushed by now
      Writer c = Old(Surface::Plaster, {.62f, .47f, .30f}, r.Range(.85, 1.1)), t = Old(Surface::Gloss, {.72f, .62f, .42f});
      const double h = o.h * (age >= 2 ? r.Range(.7, 1) : 1), n = o.h > .8 ? 2 : 1;
      for (int k = 0; k < n; ++k) {
        const double y0 = h * k / n, y1 = h * (k + 1) / n, in = k ? r.Range(.02, .08) : 0, lean = k ? r.Range(-.07, .07) : 0;
        const Base q = k ? b.Turned(lean * .5) : b;
        Bar(c, q, -u + in, y0 + .002, -v + in, u - in, y1, v - in, false);
        Bar(t, q, -u + in - .001, y1 - .001, -.03, u - in + .001, y1 + .001, .03, false);
        Bar(t, q, -.05, y1 - .10, -v + in - .001, .05, y1, -v + in, true, 1 | 2 | 4 | 8 | 32);
      }
      return;
    }
    Writer w = Old(Surface::Timber, {.74f, .60f, .42f});
    for (double e : {-1.0, 1.0}) for (int k = 0; k < 3; ++k) { const double y = .03 + (o.h - .05) * k / 3; Bar(w, b, -u, y, e < 0 ? -v : v - .018, u, y + (o.h - .05) / 3 - .03, e < 0 ? -v + .018 : v, false, 0); Bar(w, b, e < 0 ? -u : u - .018, y, -v + .018, e < 0 ? -u + .018 : u, y + (o.h - .05) / 3 - .03, v - .018, false, 0); }
    Bar(w, b, -u + .018, .02, -v + .018, u - .018, .04, v - .018, false);
  }
  void StallPiece() {
    if (kind == mall::Cinema) {
      Kiosk c;
      c.b = Fore(0, 0, 0); // it looks into the hall
      c.w = o.w; c.d = o.d; c.h = o.h;
      c.age = age;
      c.lit = mall::Shines(o.look, age) ? 1 : 0;
      c.look = o.look;
      TicketBooth(p, c);
      return;
    }
    static const Tint stripe[] = {{.70f, .22f, .16f}, {.20f, .42f, .40f}, {.74f, .54f, .18f}, {.30f, .34f, .50f}};
    const Tint t = stripe[r.Int(4)];
    Writer w = Old(Surface::Wood, Near(d.trim, 1.5)), m = Old(Surface::Gloss, d.frame), c = Old(Surface::Cloth, t), e = Old(Surface::Cloth, {.86f, .82f, .72f});
    Bar(w, b, -u, 0, -v, u, .95, v);
    Bar(m, b, -u, .95, -v, u, .985, v, false, 4);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Bar(m, b, x * (u - .03) - .022, .985, z * (v - .03) - .022, x * (u - .03) + .022, 2.08, z * (v - .03) + .022, true, 4 | 8);
    // an awning of eight strips
    const Base top = b;
    for (int k = 0; k < 8; ++k) for (double z : {-1.0, 1.0}) {
      if (age == 3 && r.Chance(.4)) continue;
      Writer& a = k & 1 ? e : c;
      const double x0 = -u - .06 + (o.w + .12) * k / 8, x1 = x0 + (o.w + .12) / 8, sag = age >= 2 ? r.Range(0, .10) : 0;
      Sheet(a, {top.At(x0, 2.08 - sag, z * (v + .12)), top.At(x1, 2.08 - sag, z * (v + .12)), top.At(x1, o.h, 0), top.At(x0, o.h, 0)});
      Sheet(a, {top.At(x0, 1.97 - sag, z * (v + .12)), top.At(x1, 1.97 - sag, z * (v + .12)), top.At(x1, 2.08 - sag, z * (v + .12)), top.At(x0, 2.08 - sag, z * (v + .12))});
    }
    for (double z : {-1.0, 1.0}) Row(z < 0 ? Fore(0, 0, 0) : b, -u + .12, u - .12, .986, .28, v - .10, v - .13, 3, true);
  }
  void FountainPiece() {
    Writer t = Old(Surface::Terrazzo, Near(d.edge, 1.4)), l = Old(Surface::Tile, {.46f, .66f, .66f}), g = Old(Surface::Gloss, {.52f, .40f, .20f});
    Lathe(t, b, {{u - .02, 0}, {u - .02, .56}, {u, .60}, {u, o.h - .02}, {u - .02, o.h}, {u - .38, o.h}, {u - .40, o.h - .03}}, 24);
    Lathe(l, b, {{u - .40, o.h - .03}, {u - .40, .20}, {0, .20}}, 24);
    if (age != 2) { // no water in the third age
      Writer w = W(p, Surface::Water);
      Paint(w, age == 3 ? Tint{.24f, .30f, .14f} : Tint{.30f, .46f, .46f});
      Disc(w, b.At(0, age == 3 ? .52 : .56, 0), {0, 1, 0}, u - .401, 24);
    }
    Lathe(t, b, {{.34, .20}, {.24, .55}, {.13, .70}, {.12, 1.05}, {.50, 1.22}, {.78, 1.36}, {.80, 1.40}, {.74, 1.40}, {.44, 1.28}, {0, 1.24}}, 20);
    Lathe(g, b, {{.10, 1.24}, {.06, 1.34}, {.05, 1.62}, {.15, 1.68}, {.17, 1.74}, {.08, 1.80}, {.10, 1.88}, {.05, 1.98}, {0, 2.0}}, 12);
    const int n = age == 3 ? 9 : age == 2 ? 2 : 0;
    for (int k = 0; k < n; ++k) {
      const double a = r.Range(0, 2 * kPi), h = r.Range(.4, .9), q = r.Range(.55, u - .55), f = r.Range(0, 3);
      const V3 at = b.At(q * std::cos(a), age == 3 ? .5 : .2, q * std::sin(a));
      Rng own(LookOf(a, h, 155));
      if (age == 2 || k % 3 == 0) HousePlant(p, at, h, Potted::Fern, age == 2 ? Health::Dead : Health::Wild, age == 2 ? kDry : kLeaf, LookOf(f, h, 156));
      else Tuft(p, OfFoliage(kLeafGrass), at, h, 4, .3, kLeaf, own);
    }
    if (age == 3) for (int k = 0; k < 5; ++k) { const double a = 1.256 * k + r.Range(0, .6); const V3 c = b.At(.80 * std::cos(a), 1.41, .80 * std::sin(a)), t0 = b.Dir(-std::sin(a), 0, std::cos(a)); Ivy(p, c, {t0.x, t0.z}, .28, .7, kLeaf, true); }
  }
  void BoardPiece() { // where one would look for a plan of the place
    Writer m = Old(Surface::Gloss, d.frame);
    for (double e : {-1.0, 1.0}) Bar(m, b, e * (u - .04) - .04, 0, -.05, e * (u - .04) + .04, o.h, .05, true);
    Bar(m, b, -u + .08, .62, -.05, u - .08, .70, .05, false, 1 | 2); Bar(m, b, -u + .08, o.h - .10, -.05, u - .08, o.h, .05, false, 1 | 2);
    Bar(m, b, -u + .08, .70, -.02, u - .08, o.h - .10, .02, false, 1 | 2 | 4 | 8);
    for (int k = 0; k < 2; ++k) {
      const Base f = k ? b : Fore(0, 0, 0);
      Writer c = Old(Surface::Poster, {.96f, .95f, .92f});
      Cell(c, f.At(0, (.70 + o.h - .10) / 2, .022), f.Dir(u - .08, 0, 0), f.Dir(0, -(o.h - .80) / 2, 0), f.z, 11, kPosterCols, kPosterRows, .985, .985);
    }
  }
  void RidePiece() { // a small whale for a coin
    Writer c = Old(Surface::Gloss, {.24f, .40f, .54f}), w = Old(Surface::Gloss, {.82f, .80f, .74f}), k = Of(Surface::Gloss, {.04f, .04f, .04f}), s0 = Old(Surface::Gloss, {.70f, .26f, .18f});
    Soft(s0, b, -u, 0, -v, u, .26, v, .03);
    Tube(k, b.At(0, .26, 0), b.At(0, .42, 0), .06, .05, 10);
    Base q = b.On(-u + .16, .66, 0);
    q.y = b.Dir(1, 0, 0); q.x = b.Dir(0, 1, 0); q.z = b.Dir(0, 0, -.86); // lying along x: its nose at +x
    Flat(c, q, {{.02, 0}, {.07, .05}, {.15, .22}, {.225, .42}, {.25, .60}, {.235, .74}, {.17, .85}, {0, .92}}, 14);
    for (double e : {-1.0, 1.0}) {
      Soft(c, b.On(-u + .13, .70, e * .10).Turned(e * .5), -.10, 0, -.07, .06, .05, .07, .02);   // tail
      Soft(c, b.On(.10, .50, e * .22).Turned(e * .3), -.10, 0, -.06, .06, .04, .08, .015);          // fins
      Tube(k, b.At(.36, .74, e * .165), b.At(.36, .74, e * .19), .022, .018, 8);
      Disc(k, b.At(.36, .74, e * .19), b.Dir(0, 0, e), .018, 8);
    }
    Soft(w, b, -.18, .86, -.12, .12, .93, .12, .03); // where one sat
    Tube(w, b.At(.14, .92, -.13), b.At(.14, 1.06, -.13), .012, .012, 6); Tube(w, b.At(.14, .92, .13), b.At(.14, 1.06, .13), .012, .012, 6); Tube(w, b.At(.14, 1.06, -.14), b.At(.14, 1.06, .14), .014, .014, 6);
    Bar(w, b, u - .16, .26, v - .20, u - .04, .62, v - .08, true); Bar(k, b, u - .13, .50, v - .204, u - .07, .515, v - .20, false, 32);
  }
  void LadderPiece() { // leaning on the wall behind it
    Writer m = Old(Surface::Metal, {.62f, .60f, .52f});
    for (double e : {-1.0, 1.0}) Tube(m, b.At(e * (u - .03), .01, -v + .04), b.At(e * (u - .06), o.h, v - .03), .018, .018, 6);
    for (int k = 1; k < 7; ++k) { const double t = k / 7.0; Tube(m, b.At(-u + .03, o.h * t, -v + .04 + (o.d - .07) * t), b.At(u - .03, o.h * t, -v + .04 + (o.d - .07) * t), .012, .012, 6); }
  }
};

void Furnish(ChunkBuild& out, const Site& s, const plan::Prop& o) {
  Maker k(out.main, o, s);
  bool round = false;
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Planter: k.PlanterPiece(); break;
    case Thing::Bench: k.BenchPiece(); break;
    case Thing::Bin: k.BinPiece(); round = true; break;
    case Thing::Rack: k.RackPiece(); break;
    case Thing::Shelf: k.ShelfPiece(); break;
    case Thing::Counter: k.CounterPiece(); break;
    case Thing::Table: k.TablePiece(); round = !k.Square(); break;
    case Thing::Chair: k.ChairPiece(); break;
    case Thing::Bust: k.BustPiece(); round = true; break;
    case Thing::Phone: k.PhonePiece(); break;
    case Thing::Vending: k.VendingPiece(); break;
    case Thing::Trolley: k.TrolleyPiece(); break;
    case Thing::Till: k.TillPiece(); break;
    case Thing::Crate: k.CratePiece(); break;
    case Thing::Stall: k.StallPiece(); break;
    case Thing::Fountain: k.FountainPiece(); round = true; break;
    case Thing::Board: k.BoardPiece(); break;
    case Thing::Ride: k.RidePiece(); break;
    case Thing::Ladder: k.LadderPiece(); break;
  }
  Mark(out.main, kStainShade, {o.x, .002, o.z}, k.b.Dir(o.w / 2 + .16, 0, 0), k.b.Dir(0, 0, o.d / 2 + .16), {0, 1, 0}, .6);
  ThingSolid(out, o, round);
}

// ------------------------------------------------------------------ the Well
/** An upper floor that is only a front: a gallery with a rail along the walls, and shut shops behind it. */
void Gallery(Piece& p, const Site& s, const plan::Side& w) {
  const double l = plan::Length(w.b - w.a), high = mall::HighOf(mall::Well);
  if (w.y1 < high - .1 || w.y0 > 3.6 || l < 3) return;
  const Decor& d = DecorOf(s.L, s.L.map.shapes[static_cast<size_t>(w.shape)].zone);
  const Base b = Hanging((w.a + w.b) * .5, 0, w.n, 2);
  const double half = l / 2, y = 3.82, deep = .55;
  Writer c = W(p, Surface::Plaster), m = W(p, Surface::Gloss);
  Paint(c, Aged(kPaint, s.age));
  Bar(c, b, -half, y, 0, half, y + .36, deep, false, 1 | 2 | 16);
  Paint(m, Aged(d.frame, s.age));
  Bar(m, b, -half, y + .02, deep, half, y + .09, deep + .012, false, 1 | 2 | 16);
  Tube(m, b.At(-half, y + 1.38, deep - .06), b.At(half, y + 1.38, deep - .06), .028, .028, 8);
  const int n = std::max(2, static_cast<int>(l / .16)), posts = std::max(2, static_cast<int>(std::lround(l / 1.5)));
  for (int k = 0; k <= posts; ++k) { const double x = -half + .03 + (l - .06) * k / posts; Bar(m, b, x - .02, y + .36, deep - .08, x + .02, y + 1.38, deep - .04, true, 4 | 8); }
  for (double h : {.52, 1.24}) Bar(m, b, -half, y + h, deep - .068, half, y + h + .02, deep - .052, false, 1 | 2 | 16);
  for (int k = 1; k < n; ++k) { const double x = -half + l * k / n; Bar(m, b, x - .006, y + .54, deep - .066, x + .006, y + 1.24, deep - .054, true, 4 | 8 | 16); }
  const int shops = std::max(1, static_cast<int>(std::lround(l / 3.4)));
  for (int k = 0; k < shops; ++k) {
    const double x0 = -half + l * k / shops + .16, x1 = -half + l * (k + 1) / shops - .16;
    Bar(m, b, x0 - .08, y + .36, 0, x0, high - .62, .06, true, 4 | 16); Bar(m, b, x1, y + .36, 0, x1 + .08, high - .62, .06, true, 4 | 16); Bar(m, b, x0, high - .72, 0, x1, high - .62, .06, false, 1 | 2 | 16);
    SlatFace(p, b, x0, x1, y + .36, high - .72, .018, Aged({.66f, .67f, .64f}, s.age, .2 * Hash01(k, l, 141)));
  }
  if (s.age == 3) for (int k = static_cast<int>(l / 1.1); k >= 0; --k) { const double x = (Hash01(k, l, 142) - .5) * (l - 1.6), h = Hash01(k, l, 143); if (h < .72) Ivy(p, b.At(x, y + .38, deep + .03), {b.x.x, b.x.z}, .3 + .4 * h, .7 + 1.5 * Hash01(k, l, 144), Near(kLeaf, .8 + .4 * h), true); }
}
/** The dead escalator behind the gate, and what frames the gate. */
void Escalator(ChunkBuild& out, const Site& s) {
  const mall::DoorOut& d = s.L.door;
  Piece& p = out.main;
  const P2 in{std::cos(d.turn), std::sin(d.turn)};
  // frame: seen from the Well
  const P2 face = P2{d.x, d.z} - in * .36;
  const Base f = Hanging(face, 0, in * -1, 1.1);
  Writer m = W(p, Surface::Gloss);
  const Tint brass = Aged({.62f, .46f, .20f}, s.age);
  Paint(m, brass);
  for (double e : {-1.0, 1.0}) Bar(m, f, std::min(e * 1.33, e * 1.50), 0, -.004, std::max(e * 1.33, e * 1.50), 3.24, .09, true, 4 | 16);
  Bar(m, f, -1.33, 3.08, -.004, 1.33, 3.24, .09, false, 1 | 2 | 16);
  const Base side = Standing(d.x, d.z, d.turn); // x: into it
  const Base up = [&] { Base q = side; q.z = {-in.z, 0, in.x}; return q; }();
  Writer w = W(p, Surface::Metal), r = W(p, Surface::Cloth);
  constexpr double from = 2.6, tread = .30, rise = .205, half = .56;
  constexpr int steps = 12;
  for (int k = 0; k < steps; ++k) {
    const double x = from + tread * k, y = rise * (k + 1);
    Paint(w, {.34f, .34f, .33f}, k % 2 ? 1 : .94);
    Bar(w, up, x, y - rise - (k ? .02 : 0), -half, x + tread + .01, y, half, false, 2 | 4 | 16 | 32);
    Paint(w, {.60f, .48f, .16f}); // the yellow edge
    Bar(w, up, x - .003, y - .035, -half, x + .02, y + .002, half, false, 2 | 4 | 16 | 32);
    const P2 c = P2{d.x, d.z} + in * (x + tread / 2);
    out.solid.push_back({c.x, c.z, d.turn, tread / 2, 1.08, 0, y});
  }
  const double x1 = from + tread * steps, y1 = rise * steps;
  for (double e : {-1.0, 1.0}) {
    Paint(w, {.40f, .40f, .38f});
    const double z0 = e < 0 ? -1.09 : half, z1 = e < 0 ? -half : 1.09;
    // the sloping side beside the steps, and the rail on it
    const V3 a[4] = {up.At(from - .4, .30, z0), up.At(x1, y1 + .42, z0), up.At(x1, y1 + .42, z1), up.At(from - .4, .30, z1)};
    const double lean = std::hypot(x1 - from + .4, y1 + .12);
    const V3 n = Norm(up.Dir(-(y1 + .12), x1 - from + .4, 0));
    Face(w, a, n, {0, 0, lean, 0, lean, .5, 0, .5}, kOne);
    const double z = e < 0 ? z1 : z0;
    Face(w, {up.At(from - .4, 0, z), up.At(x1, 0, z), up.At(x1, y1 + .42, z), up.At(from - .4, .30, z)}, up.Dir(0, 0, -e), {0, 0, lean, 0, lean, -y1, 0, -.3}, kOne);
    Face(w, {up.At(from - .4, 0, z0), up.At(from - .4, 0, z1), up.At(from - .4, .30, z1), up.At(from - .4, .30, z0)}, up.Dir(-1, 0, 0), {0, 0, .5, 0, .5, -.3, 0, -.3}, kOne);
    Paint(r, {.05f, .05f, .05f});
    const double zr = e * .74;
    Tube(r, up.At(from - .35, .95, zr), up.At(x1, y1 + 1.10, zr), .038, .038, 8);
    Tube(r, up.At(from - .35, .95, zr), up.At(from - .52, .80, zr), .038, .038, 8);
    Tube(r, up.At(from - .52, .80, zr), up.At(from - .50, .45, zr), .038, .034, 8);
    Paint(m, {.44f, .45f, .44f});
    Bar(m, up, from - .50, .05, zr - .02, from - .36, .90, zr + .02, true, 4);
    for (int k = 0; k <= steps; k += 2) { const double x = from + tread * k, y = rise * k + .30; Bar(m, up, x - .02, y, zr - .015, x + .02, y + .72, zr + .015, true, 4 | 8); }
    const P2 c = P2{d.x, d.z} + in * (from - .2) + plan::Left(in) * (e * .83);
    out.solid.push_back({c.x, c.z, d.turn, .33, .25, 0, 1.0});
  }
}

} // namespace

double MossAt(const Level& L, P2 at, int age) {
  Site s(L, age);
  Gather(s, at, at);
  return s.Moss(at);
}

ChunkBuild BuildMallChunk(const Level& L, int chunk, int age) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const mall::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  Site s(L, std::clamp(age, 0, mall::kAges - 1));
  P2 lo{1e9, 1e9}, hi{-1e9, -1e9};
  for (int k : c.shapes) for (P2 q : L.map.shapes[static_cast<size_t>(k)].p) { lo.x = std::min(lo.x, q.x); lo.z = std::min(lo.z, q.z); hi.x = std::max(hi.x, q.x); hi.z = std::max(hi.z, q.z); }
  Gather(s, lo, hi);
  std::vector<std::pair<double, Poly>> open; // by the height of the ceiling they are in: they may reach over the seam between two parts of a way
  for (const mall::Sky& o : L.skies) if (Shows(o, s.age) && o.at.x > lo.x - 4 && o.at.x < hi.x + 4 && o.at.z > lo.z - 4 && o.at.z < hi.z + 4) open.push_back({L.map.shapes[static_cast<size_t>(o.shape)].height, HoleOf(o)});
  const int beyond = L.map.FloorAt(P2{L.door.x, L.door.z} + P2{std::cos(L.door.turn), std::sin(L.door.turn)} * 2);
  for (int k : c.shapes) {
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(k)];
    if (o.solid) continue;
    const Finish f = FinishOf(L, k, s.age);
    std::vector<Poly> above;
    for (const auto& h : open) if (std::abs(h.first - o.height) < 1e-6 && plan::Meet(h.second, o.p)) above.push_back(h.second);
    LayFlat(out.main, L.map, k, o.kind == mall::Folded, f.under, f.over, o.kind == mall::Folded || o.zone < 0 ? 0 : L.zones[static_cast<size_t>(o.zone)].turn, above.empty() ? nullptr : &above);
    if (f.tiles) MissingPanels(out.main, s, k, above);
    MossFloor(out.main, s, k);
    Litter(out.main, s, k);
    if (k == beyond) Escalator(out, s);
    if (o.kind == mall::Gate && s.age == 3) { // the grille has come down
      const Base b = Standing((L.grille.a.x + L.grille.b.x) / 2 + L.grille.n.x * 1.5, (L.grille.a.z + L.grille.b.z) / 2 + L.grille.n.z * 1.5, L.turn + .06);
      Writer m = W(out.main, Surface::Gloss);
      Paint(m, kRust, 1.2);
      for (int i = 0; i < 22; ++i) if (i % 7 != 5) Tube(m, b.At(-1.2 + .115 * i, .022, -2.3), b.At(-1.2 + .115 * i, .020, 2.3), .010, .010, 5);
      for (int i = 0; i < 9; ++i) Bar(m, b, -1.25, .030, -2.2 + .55 * i - .012, 1.3, .038, -2.2 + .55 * i + .012, false);
    }
  }
  for (int k : c.sides) {
    const plan::Side& w = L.map.sides[static_cast<size_t>(k)];
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(w.shape)];
    const std::vector<WallHole> holes = HolesOf(L, w, d);
    DressWall(out, L.map, k, FinishOf(L, w.shape, s.age).wall, holes, o.kind == mall::Folded);
    Stains(out.main, s, k, holes);
    OnTheWall(out.main, s, k, d, c.props);
    MossWall(out.main, s, w, holes);
    Edging(out.main, s, w);
    if (o.kind == mall::Well) Gallery(out.main, s, w);
    const double l = plan::Length(w.b - w.a);
    if (o.kind == mall::Cinema && w.y0 <= 0 && l > 2) { // what is on
      const int n = static_cast<int>(l / 2.2);
      for (int i = 0; i < n; ++i) PosterAt(out.main, Hanging(w.a + (w.b - w.a) * ((i + .5) / n), 0, w.n), 1.85, 0, k + i * 5, s.age, Hash01(k, i, 145));
    }
  }
  for (int k : c.props) Furnish(out, s, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, s, k);
  for (int k : d.openings) Casing(out.main, s, L.openings[static_cast<size_t>(k)]);
  for (int k : d.shuts) FrontPiece(out.main, s, L.shuts[static_cast<size_t>(k)], d);
  for (int k : d.signs) SignPiece(out.main, s, L.signs[static_cast<size_t>(k)]);
  for (int k : d.skies) SkyPiece(out.main, s, L.skies[static_cast<size_t>(k)]);
  for (int k : d.lines) LinePiece(out.main, s, L.lines[static_cast<size_t>(k)]);
  for (int k : d.medals) MedalPiece(out.main, s, L.medals[static_cast<size_t>(k)]);
  Settle(out.main);
  return out;
}

BarBuild BuildMallBar(const Level& L, mall::Bar what) {
  BarBuild out;
  const mall::Opening& o = what == mall::Bar::Grille ? L.grille : L.shutOff[what == mall::Bar::Boards ? 1 : 0];
  const P2 mid = (o.a + o.b) * .5;
  const double half = o.w / 2, turn = std::atan2(o.n.z, o.n.x);
  out.solid = {mid.x, mid.z, turn, .06, half, 0, o.h};
  const Base b = Hanging(mid, 0, o.n * -1, .7);
  Writer m = W(out.piece, Surface::Gloss);
  if (what == mall::Bar::Grille) {
    Paint(m, {.50f, .42f, .26f});
    const int rods = static_cast<int>(o.h / .115), links = static_cast<int>(o.w / .40);
    for (int k = 0; k < rods; ++k) Tube(m, b.At(-half, .07 + .115 * k, 0), b.At(half, .07 + .115 * k, 0), .009, .009, 5);
    for (int k = 0; k <= links; ++k) { const double x = -half + .02 + (o.w - .04) * k / links; for (double z : {-.014, .010}) Bar(m, b, x - .012, .03, z, x + .012, o.h, z + .004, true, 0); }
    Paint(m, {.34f, .30f, .22f});
    Bar(m, b, -half, .004, -.03, half, .06, .03, false, 0);
    Bar(m, b, -.10, .02, .03, .10, .16, .05, false, 0);
  } else if (what == mall::Bar::Roller) {
    for (double e : {-1.0, 1.0}) { const Base q = e > 0 ? b : Hanging(mid, 0, o.n, .7); SlatFace(out.piece, q, -half, half, .06, o.h, .012, {.54f, .56f, .54f}); }
    Paint(m, {.36f, .38f, .37f});
    Bar(m, b, -half, .004, -.024, half, .07, .024, false, 0);
    Bar(m, b, -.06, .08, .012, .06, .15, .030, false, 16);
  } else {
    Writer w = W(out.piece, Surface::Timber);
    for (int side = 0; side < 2; ++side) {
      const Base q = side ? b : Hanging(mid, 0, o.n, .7);
      double x = -half + .005;
      for (int k = 0; x < half - .03; ++k) { const double wide = std::min(.15 + .05 * Hash01(k, side, 151), half - x); Paint(w, {.72f, .58f, .40f}, .8 + .3 * Hash01(k, side, 152)); Bar(w, q, x, .01, .004, x + wide - .006, o.h - .01 - .05 * Hash01(k, side, 153), .026, true, 16); x += wide; }
      Paint(w, {.62f, .48f, .32f});
      for (double y : {.5, 1.6}) Bar(w, q.On(0, y, .026).Roll(.03 * (side ? 1 : -1)), -half + .01, -.05, 0, half - .01, .05, .024, false, 16);
      Paint(m, kIron);
      for (double y : {.5, 1.6}) for (double e : {-.36, 0.0, .36}) Lathe(m, q.On(e, y, .050).Tip(kPi / 2), {{.008, -.002}, {.008, .003}, {0, .004}}, 6);
    }
  }
  Settle(out.piece);
  return out;
}

DoorLeaf BuildMallGate(const Level& L, int leaf) {
  const mall::DoorOut& d = L.door;
  DoorLeaf out;
  const P2 in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in), at{d.x, d.z};
  const double s = leaf ? 1 : -1, wide = d.w / 2;
  const P2 hinge = at - in * .04 + across * (s * wide), mid = at - in * .04 + across * (s * wide / 2);
  out.x = hinge.x;
  out.z = hinge.z;
  out.swing = s;
  out.shut = {mid.x, mid.z, d.turn, .05, wide / 2, 0, d.h};
  Base b; // seen from the Well: x to the right, that is against `across`
  b.x = {-across.x, 0, -across.z};
  b.z = {-in.x, 0, -in.z};
  b.off = .6 + leaf;
  const double x0 = leaf ? .004 : -wide + .004, x1 = leaf ? wide - .004 : -.004;
  Writer m = W(out.piece, Surface::Metal), g = W(out.piece, Surface::Gloss);
  Paint(m, {.26f, .33f, .28f});
  constexpr double r = .06, z = .022;
  for (double a : {x0, x1 - r}) Bar(m, b, a, .008, -z, a + r, d.h - .006, z, true, 0);
  for (double y : {.008, 1.02, d.h - .006 - r}) Bar(m, b, x0 + r, y, -z, x1 - r, y + r, z, false, 1 | 2);
  Bar(m, b, x0 + r, .068, -.006, x1 - r, 1.02, .006, true, 1 | 2 | 4 | 8);
  const int n = static_cast<int>((x1 - x0 - 2 * r) / .11);
  for (int k = 1; k < n; ++k) { const double x = x0 + r + (x1 - x0 - 2 * r) * k / n; Tube(m, b.At(x, 1.08, 0), b.At(x, d.h - .066, 0), .010, .010, 6); }
  // half a tree on each leaf
  Paint(g, {.62f, .46f, .20f});
  for (double e : {-1.0, 1.0}) { const double x = (x0 + x1) / 2; Lathe(g, b.On(x, .55, e * .006).Tip(e > 0 ? kPi / 2 : -kPi / 2), {{.26, 0}, {.26, .008}, {.225, .008}, {.225, .002}}, 20); }
  Settle(out.piece);
  return out;
}

Piece BuildMallBolts(const Level& L, double first, double second) {
  Piece out;
  const mall::DoorOut& d = L.door;
  const P2 in{std::cos(d.turn), std::sin(d.turn)};
  const Base b = Hanging(P2{d.x, d.z} - in * .075, 0, in * -1, .2);
  Writer m = W(out, Surface::Gloss);
  for (int k = 0; k < 2; ++k) {
    const double x = k ? .10 : -.10, up = .58 * std::clamp(k ? second : first, 0.0, 1.0);
    Paint(m, {.70f, .58f, .34f});
    Tube(m, b.At(x, .012 + up, .035), b.At(x, 1.62 + up, .035), .022, .022, 10);
    Disc(m, b.At(x, 1.62 + up, .035), {0, 1, 0}, .022, 10);
    Disc(m, b.At(x, .012 + up, .035), {0, -1, 0}, .022, 10);
    Tube(m, b.At(x, 1.36 + up, .035), b.At(x, 1.36 + up, .12), .014, .014, 8);
    Ball(m, b.At(x, 1.36 + up, .125), .024, 10, 6);
    Paint(m, {.20f, .21f, .20f});
    for (double y : {.16, .72, 1.18}) { Bar(m, b, x - .055, y - .035, 0, x + .055, y + .035, .012, false, 16); Bar(m, b, x - .036, y - .025, .012, x - .024, y + .025, .064, true, 16); Bar(m, b, x + .024, y - .025, .012, x + .036, y + .025, .064, true, 16); Bar(m, b, x - .036, y - .025, .058, x + .036, y + .025, .068, false, 0); }
    Bar(m, b, x - .05, .0, .010, x + .05, .010, .080, false); // where it goes into the floor
  }
  Settle(out);
  return out;
}

Piece BuildMallHandle(const Level& L, int which, double turned, int age) {
  Piece out;
  const mall::Fixture& h = L.handle[which];
  const Base b = Hanging({h.x, h.z}, 1.15, h.n, .4 + which);
  Writer m = W(out, Surface::Gloss), r = W(out, Surface::Metal);
  const bool stuck = !mall::Turns(age);
  const Tint paint = which ? Tint{.24f, .42f, .56f} : Tint{.80f, .56f, .16f};
  Paint(r, stuck ? kRust : Tint{.44f, .46f, .45f}, stuck ? 1.3 : 1);
  Bar(r, b, -.20, -.30, -.004, .20, .34, .05, true, 16);
  Bar(r, b, -.055, .34, 0, .055, L.map.shapes[static_cast<size_t>(h.shape)].height - 1.15, .045, true, 4 | 8 | 16); // the rod's housing goes up into the ceiling
  Paint(m, stuck ? Tint{.24f, .13f, .07f} : Tint{.60f, .46f, .22f});
  for (double x : {-.16, .16}) for (double y : {-.26, .30}) Lathe(m, b.On(x, y, .05).Tip(kPi / 2), {{.014, -.002}, {.014, .006}, {.006, .010}, {0, .010}}, 6);
  const double a = std::clamp(turned, 0.0, 1.0) * 1.9;
  Tube(m, b.At(0, 0, .05), b.At(0, 0, .17), .045, .038, 12);
  Disc(m, b.At(0, 0, .17), b.z, .038, 12);
  // the lever: straight up when the bolt is down, pulled over to the right
  const Base l = b.On(0, 0, .14).Roll(-a);
  Tube(m, l.At(0, -.05, 0), l.At(0, .27, .015), .020, .016, 8);
  Paint(m, stuck ? Near(kRust, 1.25) : paint);
  Tube(m, l.At(0, .19, .011), l.At(0, .36, .02), .024, .024, 10);
  Disc(m, l.At(0, .36, .02), l.y, .024, 10);
  Disc(m, l.At(0, .19, .011), l.Dir(0, -1, 0), .024, 10);
  // what it moves
  InlayAt(out, b.At(0, .22, .0525), b.Dir(.075, 0, 0), b.Dir(0, -.075, 0), b.z, kInlayBolt, stuck ? Tint{.30f, .20f, .12f} : Tint{.86f, .80f, .64f});
  Settle(out);
  return out;
}

} // namespace mesh
} // namespace yr
