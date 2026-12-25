// Level 11: the airport's rooms (Core/YRPort.h), what stands in them, and the light. Its belts and what is outside: YRPortBelts.cpp.
#include "Mesh/YRPortMesh.h"

#include "Mesh/YRMetroMesh.h"
#include "YRDressing.h"
#include "YRPlantRoom.h"
#include "YRPlants.h"
#include "YRShelved.h"
#include "YRStationThing.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace port;
using plan::P2;

glow::V3 SkyOf(int tone) {
  // about noon, some time after it, evening, dusk, and a day that will not begin
  static const glow::V3 sky[kTones] = {{.88, .92, .95}, {.98, .82, .60}, {.80, .53, .50}, {.17, .24, .39}, {.45, .47, .49}};
  return sky[((tone % kTones) + kTones) % kTones];
}

namespace {

Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }
glow::V3 Tone(Tint t, double k = 1) { return {t.r * k, t.g * k, t.b * k}; }
P2 Mid(const plan::Shape& s) { P2 q{}; for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size())); return q; }

constexpr Tint kTeal{.10f, .34f, .34f}, kSignal{.86f, .62f, .06f}, kSteel{.56f, .57f, .57f}, kClean{.84f, .85f, .84f}, kInk{.07f, .07f, .07f};

struct Finish {
  Surface wall = Surface::Gloss, floor = Surface::Slab, over = Surface::Panels;
  Tint low = kClean, top = kClean, ground{.62f, .62f, .60f}, lid{.80f, .80f, .78f};
  double band = 0;      // `low` goes up to there; 0: all the way
  double joints = 0;    // m between those of its panels; 0: none
  double wet = .25;
};
int PierAt(const Level& L, P2 q) {
  int best = 0;
  double least = 1e9;
  for (size_t k = 0; k < L.piers.size(); ++k) { const P2 o = L.piers[k].Of(q); const double d = std::fabs(o.z) + std::max(0.0, -o.x); if (d < least) { least = d; best = static_cast<int>(k); } }
  return best;
}
Finish FinishOf(const Level& L, int storey, int kind, P2 at) {
  Finish f;
  const double own = Hash01(at.x, at.z, 1301), more = Hash01(at.z, at.x, 1302);
  switch (kind) {
    case Hall: f.joints = 1.8; f.ground = {.43f, .425f, .41f}; break;
    case Spine: f.joints = 1.6; f.ground = {.46f, .465f, .455f}; break;
    case port::Pier: {
      const int k = PierAt(L, at);
      f.joints = 1.6;
      if (!L.piers[static_cast<size_t>(k)].open) { static const Tint pile[] = {{.25f, .31f, .33f}, {.33f, .32f, .29f}, {.22f, .29f, .27f}}; f.floor = Surface::PileCarpet; f.ground = pile[k % 3]; }
      break;
    }
    case Security: f.floor = Surface::Slab; f.ground = {.56f, .57f, .56f}; f.joints = 1.6; break;
    case Lounge: {
      static const Tint pile[] = {{.20f, .33f, .33f}, {.40f, .30f, .16f}, {.34f, .19f, .15f}, {.28f, .30f, .33f}}, walls[] = {{.62f, .66f, .62f}, {.72f, .66f, .54f}, {.66f, .60f, .55f}, {.70f, .71f, .70f}};
      const int k = static_cast<int>(own * 4);
      f.wall = Surface::Plaster; f.low = walls[k]; f.top = {.80f, .79f, .74f}; f.band = more < .5 ? 2.2 : 0; f.floor = Surface::PileCarpet; f.ground = pile[k];
      if (more > .72) { f.wall = Surface::Wood; f.low = {.46f, .31f, .18f}; f.top = {.80f, .79f, .75f}; f.band = 2.1; }
      break;
    }
    case Shop: f.wall = Surface::Plaster; f.low = own < .4 ? Tint{.74f, .73f, .69f} : own < .7 ? Tint{.60f, .52f, .38f} : Tint{.42f, .50f, .48f}; f.top = {.80f, .79f, .74f}; f.band = 2.4; f.floor = Surface::Slab; f.ground = {.60f, .57f, .51f}; break;
    case Wash: f.wall = Surface::Tile; f.low = own < .5 ? Tint{.74f, .77f, .75f} : Tint{.52f, .62f, .60f}; f.top = {.80f, .80f, .76f}; f.band = 2.1; f.floor = Surface::Slab; f.ground = {.48f, .50f, .49f}; break;
    case Office: f.wall = Surface::Plaster; f.low = {.62f, .65f, .62f}; f.top = {.78f, .77f, .71f}; f.band = 1.1; f.floor = Surface::PileCarpet; f.ground = own < .5 ? Tint{.27f, .29f, .30f} : Tint{.34f, .30f, .24f}; break;
    case Crew: f.wall = Surface::PeelPaint; f.low = {.40f, .48f, .46f}; f.top = {.72f, .71f, .64f}; f.band = 1.3; f.floor = Surface::Slab; f.ground = {.46f, .46f, .42f}; break;
    case Store: case Plant: f.wall = own < .6 ? Surface::BlockWall : Surface::ConcreteWall; f.low = f.top = own < .6 ? Tint{.66f, .65f, .60f} : Tint{.48f, .47f, .43f}; f.floor = Surface::ConcreteFloor; f.ground = {.44f, .43f, .40f}; f.over = Surface::ConcreteCeiling; f.lid = {.50f, .49f, .45f}; break;
    case Rail: case Stub: f.low = {.84f, .85f, .84f}; f.ground = {.70f, .70f, .68f}; f.lid = {.84f, .84f, .83f}; f.joints = kind == Stub ? 0 : 2.4; break;
    case Sorting: f.wall = Surface::ConcreteWall; f.low = {.62f, .53f, .18f}; f.top = {.66f, .66f, .62f}; f.band = 1.2; f.floor = Surface::ConcreteFloor; f.ground = {.56f, .56f, .53f}; f.over = Surface::ConcreteCeiling; f.lid = {.56f, .55f, .52f}; f.wet = .3; break;
    case Claim: f.joints = 1.8; f.ground = {.48f, .48f, .455f}; f.low = {.80f, .81f, .79f}; break;
    case Duct: f.wall = Surface::Metal; f.low = f.top = {.34f, .35f, .35f}; f.floor = Surface::ConcreteFloor; f.ground = {.22f, .22f, .21f}; f.over = Surface::Metal; f.lid = {.26f, .27f, .27f}; break;
    default: { // passages: not one long one like the other
      const double part = Hash01(std::floor(at.x / 44), std::floor(at.z / 44) + storey * 40, 1303);
      if (storey) {
        f.joints = 1.5;
        if (part < .24) { f.wall = Surface::Plaster; f.low = {.40f, .55f, .53f}; f.top = {.80f, .80f, .75f}; f.band = 1.05; f.joints = 0; }
        else if (part < .42) { f.wall = Surface::Plaster; f.low = {.76f, .70f, .55f}; f.top = {.80f, .77f, .68f}; f.band = 1.05; f.joints = 0; f.ground = {.60f, .56f, .48f}; }
        else if (part < .56) { f.wall = Surface::Tile; f.low = {.76f, .78f, .76f}; f.band = 2.2; f.top = {.80f, .80f, .76f}; f.joints = 0; f.ground = {.56f, .57f, .55f}; }
        else if (part < .66) { f.floor = Surface::PileCarpet; f.ground = {.26f, .31f, .33f}; }
      } else {
        f.wall = Surface::BlockWall; f.floor = Surface::ConcreteFloor; f.ground = {.52f, .52f, .48f}; f.top = {.72f, .72f, .67f}; f.band = 1.2; f.over = Surface::Plaster; f.lid = {.60f, .60f, .56f};
        f.low = part < .3 ? Tint{.34f, .42f, .44f} : part < .6 ? Tint{.60f, .50f, .18f} : part < .8 ? Tint{.44f, .44f, .41f} : Tint{.36f, .44f, .36f};
      }
      break;
    }
  }
  return f;
}
WallLook LookOf(const Finish& f) {
  WallLook w;
  w.low = w.mid = f.wall;
  w.lowT = f.low;
  w.midT = f.top;
  const Surface up = f.wall == Surface::Tile || f.wall == Surface::Wood ? Surface::Plaster : f.wall;
  if (f.wall == Surface::BlockWall || f.wall == Surface::ConcreteWall || f.wall == Surface::Metal) {
    if (f.band > 0) w.courses = {{f.band, f.wall, f.low}, {99, f.wall, f.top}}; else w.courses = {{99, f.wall, f.low}};
  } else if (f.band > 0) w.courses = {{.12, Surface::Gloss, {.20f, .21f, .21f}}, {f.band, f.wall, f.low}, {f.band + .03, Surface::Gloss, {.40f, .41f, .40f}}, {99, up, f.top}};
  else w.courses = {{.14, Surface::Metal, {.42f, .43f, .43f}}, {99, f.wall, f.low}};
  return w;
}

// ---------------------------------------------------------------------------------------------------- things

/** A sign shows what it means, not in words. `q`: its middle, x to the right, z out of it; `s`: half its height. */
void Sign_(Piece& p, const Base& q, double s, int what, double turn) {
  Writer k = Of(p, Surface::WindowGlass, {.03f, .03f, .02f});
  const auto poly = [&](std::vector<std::pair<double, double>> v) {
    P2 m{};
    for (const auto& c : v) { m.x += c.first / static_cast<double>(v.size()); m.z += c.second / static_cast<double>(v.size()); }
    for (size_t i = 0; i < v.size(); ++i) { const auto& a = v[i]; const auto& c = v[(i + 1) % v.size()]; const V3 t[4] = {q.At(m.x * s, m.z * s, .002), q.At(a.first * s, a.second * s, .002), q.At((a.first + c.first) / 2 * s, (a.second + c.second) / 2 * s, .002), q.At(c.first * s, c.second * s, .002)}; k.Quad(t[0], t[1], t[2], t[3], q.z); }
  };
  if (what == 0) { // an arrow; `turn` 0 points up
    const double c = std::cos(turn), n = std::sin(turn);
    const auto at = [&](double x, double y) { return std::pair<double, double>{x * c + y * n, -x * n + y * c}; };
    poly({at(-.11, -.62), at(.11, -.62), at(.11, .16), at(-.11, .16)});
    poly({at(-.46, .10), at(0, .64), at(0, .38), at(-.30, .02)}); poly({at(.46, .10), at(0, .64), at(0, .38), at(.30, .02)});
  } else if (what == 1) { // what flies
    const double c = std::cos(.7), n = std::sin(.7);
    const auto at = [&](double x, double y) { return std::pair<double, double>{x * c + y * n, -x * n + y * c}; };
    poly({at(-.09, -.60), at(.09, -.60), at(.10, .46), at(0, .70), at(-.10, .46)});
    poly({at(0, .20), at(0, -.06), at(.66, -.26), at(.66, -.12)}); poly({at(0, .20), at(0, -.06), at(-.66, -.26), at(-.66, -.12)});
    poly({at(0, -.40), at(0, -.54), at(.26, -.64), at(.26, -.56)}); poly({at(0, -.40), at(0, -.54), at(-.26, -.64), at(-.26, -.56)});
  } else { // what one carries
    poly({{-.52, -.52}, {.52, -.52}, {.52, .28}, {-.52, .28}});
    poly({{-.24, .28}, {-.14, .28}, {-.14, .56}, {-.24, .56}}); poly({{.14, .28}, {.24, .28}, {.24, .56}, {.14, .56}}); poly({{-.24, .48}, {.24, .48}, {.24, .60}, {-.24, .60}});
  }
}

struct Maker {
  ChunkBuild& out;
  const plan::Prop& o;
  int kind;                 // of the room it stands in
  Piece& p;
  Rng r;
  Base b, f;                // f: seen from its front
  double u, v;
  Maker(ChunkBuild& c, const plan::Prop& q, int room) : out(c), o(q), kind(room), p(c.main), r(q.look), b(Standing(q.x, q.z, q.turn, Hash01(q.x, q.z, 12) * 7)), f(b), u(q.w / 2), v(q.d / 2) {
    f.x = b.Dir(-1, 0, 0);
    f.z = b.Dir(0, 0, -1);
  }
  Writer Of(Surface s, Tint t, double k = 1) { return mesh::Of(p, s, t, k); }
  Base Fore(double x, double y, double z) const { Base q = f; q.o = f.At(x, y, z); return q; }

  // ---- what stands on a desk: the frame lies on it, z towards whoever would sit there
  /** It has gone dark. */
  void Screen(const Base& q, double w, double h) {
    Writer k = Of(Surface::Gloss, {.050f, .052f, .054f}), g = Of(Surface::Gloss, {.016f, .018f, .020f}), d = Of(Surface::Gloss, {.11f, .115f, .12f});
    Soft(k, q, -.115, 0, -.085, .115, .013, .085, .006);
    Soft(k, q, -.024, .010, -.056, .024, .135 + h * .55, -.041, .006);
    const Base s = q.On(0, .135 + h / 2, -.008).Tip(-.10); // it leans back a little
    Bar(k, s, -.036, -.045, -.040, .036, .045, -.0255, false, 32);
    Soft(k, s, -w / 2, -h / 2, -.026, w / 2, h / 2, 0, .007);
    Bar(k, s, -w / 2 + .007, -h / 2 + .0004, -.019, w / 2 - .007, -h / 2 + .002, -.007, false, 63 & ~4);
    Bar(g, s, -w / 2 + .011, -h / 2 + .022, 0, w / 2 - .011, h / 2 - .011, .0014, false, 16);
    for (int i = 0; i < 5; ++i) Bar(d, s, -w * .3, h * .22 + i * .012, -.0275, w * .3, h * .22 + i * .012 + .004, -.026, false, 32);
  }
  void Keyboard(const Base& at) {
    Writer k = Of(Surface::Gloss, {.060f, .062f, .065f}), c = Of(Surface::Gloss, {.15f, .155f, .16f});
    const Base q = at.Tip(.07);
    Soft(k, q, -.216, -.006, -.060, .216, .013, .060, .006);
    const auto key = [&](double x, double z, double half) { Bar(c, q, x - half, .013, z - .0082, x + half, .0185, z + .0082, false, 4); };
    for (int j = 0; j < 5; ++j) {
      const double z = -.041 + j * .0205;
      for (int i = 0; i < 15; ++i) if (j < 4 || i < 3 || i > 10) key(-.195 + i * .020, z, .0084);
      if (j == 4) key(-.065, z, .069);
      for (int i = 0; i < 4; ++i) key(.129 + i * .020, z, .0084);
    }
    const Base m = at.On(.268, 0, .012).Turned(r.Range(-.25, .25));
    Soft(k, m, -.029, 0, -.050, .029, .032, .050, .015);
  }
  void Telephone(const Base& at) {
    Writer k = Of(Surface::Gloss, {.052f, .054f, .056f}), c = Of(Surface::Gloss, {.19f, .195f, .20f}), g = Of(Surface::Gloss, {.12f, .14f, .12f});
    const Base q = at.Tip(.20);
    Soft(k, q, -.092, -.030, -.100, .092, .030, .100, .010);
    Soft(k, q, -.082, .040, -.085, -.040, .058, .085, .008); // the receiver lies on it
    for (double z : {-.095, .050}) Soft(k, q, -.084, .026, z, -.038, .0565, z + .045, .008);
    for (int i = 0; i < 12; ++i) { const double x = .008 + .025 * (i % 3), z = -.012 + .023 * (i / 3); Bar(c, q, x - .009, .030, z - .0075, x + .009, .034, z + .0075, false, 4); }
    Bar(g, q, -.014, .030, -.082, .078, .0315, -.040, false, 4);
    Winding(k, {q.At(-.061, .040, .092), at.At(-.074, .008, .135), at.At(-.040, .004, .160), at.At(.010, .004, .150), q.At(.030, .004, .098)}, {.0032, .0032, .0032, .0032, .0032}, 6);
  }
  /** One that prints what goes round the handle of a bag, or (`small`) what one holds in the hand. */
  void Printer(const Base& q, bool small) {
    const double u0 = small ? .080 : .102, h = small ? .110 : .152, z1 = small ? .105 : .115;
    Writer g = Of(Surface::Gloss, small ? Tint{.13f, .135f, .14f} : Tint{.46f, .47f, .47f}), k = Of(Surface::Gloss, kInk), t = Of(Surface::Plaster, {.88f, .87f, .82f});
    Soft(g, q, -u0, 0, -.145, u0, h, z1, .012);
    Bar(k, q, -u0 + .018, h * .42, z1, u0 - .018, h * .42 + .008, z1 + .0008, false, 16);
    Bar(k, q, -u0 + .012, h * .70, z1, u0 - .012, h * .70 + .0015, z1 + .0006, false, 16);
    const double w = small ? .040 : .027, hang = small ? .045 : h * .42 + .001; // the last one still sticks out of it
    const V3 a[4] = {q.At(-w, h * .42 + .004, z1), q.At(w, h * .42 + .004, z1), q.At(w, h * .42 - hang * .35, z1 + .022), q.At(-w, h * .42 - hang * .35, z1 + .022)}, e[4] = {a[3], a[2], q.At(w, h * .42 - hang, z1 + (small ? .060 : .030)), q.At(-w, h * .42 - hang, z1 + (small ? .060 : .030))};
    Sheet(t, a);
    Sheet(t, e);
  }
  void Pens(const Base& q) {
    Writer c = Of(Surface::Gloss, {.10f, .105f, .11f});
    Lathe(c, q, {{.036, 0}, {.036, .095}, {.033, .095}, {.033, .006}, {0, .006}}, 14);
    static const Tint ink[] = {{.05f, .07f, .20f}, {.40f, .05f, .04f}, {.60f, .60f, .58f}};
    for (int i = 0; i < 3; ++i) { const double a = 2.1 * i + r.Range(0, .8); Writer w = Of(Surface::Gloss, ink[i]); Tube(w, q.At(-.018 * std::cos(a), .010, -.018 * std::sin(a)), q.At(.034 * std::cos(a), .148, .034 * std::sin(a)), .0040, .0036, 7); }
  }
  /** Leaflets on a stand that nobody has taken. */
  void Leaflets(const Base& q) {
    Writer k = Of(Surface::Gloss, {.10f, .105f, .11f}), c = Of(Surface::Plaster, {.80f, .79f, .74f});
    Soft(k, q, -.062, 0, -.050, .062, .012, .050, .004);
    const Base s = q.On(0, .012, -.012).Tip(-.24);
    Bar(k, s, -.058, 0, -.006, .058, .170, -.002, false, 4);
    const double thick = r.Range(.004, .014);
    Bar(c, s, -.050, .003, -.002, .050, .150, thick, false, 4 | 16);
    Bar(k, s, -.058, 0, .016, .058, .050, .019, false, 4);
    static const int cells[] = {kSheetMagazine, kSheetNotice, kSheetPlan};
    const int which = cells[r.Int(3)];
    Leaflet(p, s.On(0, .076, thick + .0008), which, which == kSheetPlan ? .108 : .150, {.92f, .90f, .84f});
  }
  /** Not here: a red disc with a bar across, on a foot. */
  void Closed(const Base& q) {
    Writer s = Of(Surface::Metal, kSteel), c = Of(Surface::Gloss, {.56f, .045f, .035f}), w = Of(Surface::Gloss, {.84f, .84f, .82f});
    Lathe(s, q, {{.060, 0}, {.060, .006}, {.012, .012}, {.008, .016}, {.008, .090}}, 20);
    const Base m = q.On(0, .160, 0);
    for (double e : {-1.0, 1.0}) {
      Disc(w, m.At(0, 0, e * .005), m.Dir(0, 0, e), .080, 36);
      Disc(c, m.At(0, 0, e * .0056), m.Dir(0, 0, e), .074, 36);
      Bar(w, m, -.050, -.012, e < 0 ? -.0064 : .0056, .050, .012, e < 0 ? -.0056 : .0064, false, e < 0 ? 63 & ~16 : 63 & ~32);
    }
    Tube(s, m.At(0, 0, -.005), m.At(0, 0, .005), .080, .080, 36);
  }
  /**
   * A counter, `half` wide to each side and `deep`; +z of the frame towards those it keeps waiting, -z towards whoever would sit behind it,
   * and nobody does: boards of wood over a foot of steel, a band above them, a shelf of stone, and behind that a desk with all that belongs on it.
   */
  void Served(const Base& q, double half, double deep, double high, int screens) {
    static const Tint woods[] = {{.62f, .43f, .27f}, {.50f, .33f, .20f}, {.70f, .55f, .38f}};
    const Tint wood = woods[static_cast<int>(Hash01(std::floor(o.x / 60), std::floor(o.z / 60), 1343) * 3)]; // one kind in every part of the building
    Writer w = Of(Surface::Wood, wood), g = Of(Surface::Gloss, {.74f, .75f, .74f}), k = Of(Surface::Gloss, {.030f, .031f, .032f}), s = Of(Surface::Metal, kSteel), st = Of(Surface::Gloss, {.105f, .110f, .115f}), t = Of(Surface::Gloss, kTeal), c = Of(Surface::Gloss, {.44f, .45f, .45f});
    const double front = deep - .012, top = high - .046, desk = .742;
    // what carries it: to be seen between the boards, and from behind
    Bar(k, q, -half + .006, .104, deep - .10, half - .006, top - .010, front - .018, false, 4 | 8 | 16);
    Bar(g, q, -half + .030, .104, deep - .112, half - .030, top - .010, deep - .10, false, 1 | 2 | 8 | 32);
    Bar(s, q, -half + .03, 0, deep - .10, half - .03, .104, deep - .062, false, 4 | 8);
    constexpr double gap = .008;
    const double wide = (2 * half - .012 - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) { const double x0 = -half + .006 + i * (wide + gap); Bar(w, q, x0, .112, front - .018, x0 + wide, .736, front, true, 16); }
    Bar(s, q, -half + .006, .738, front - .018, half - .006, .756, front - .010, false, 4 | 8 | 16);
    Bar(g, q, -half + .006, .758, front - .018, half - .006, top - .010, front, false, 8 | 16);
    Bar(t, q, -half + .006, .800, front, half - .006, .830, front + .0025, false, 16);
    for (double e : {-1.0, 1.0}) { const double x0 = e < 0 ? -half : half - .030; Bar(g, q, x0, 0, -deep, x0 + .030, top - .010, front - .020, true, 4 | 8); }
    // shoes and trolleys have been at it
    if (r.Chance(.7)) { const double x = r.Range(-.6, .6) * half, y = r.Range(.20, .34), w1 = r.Range(.24, .40), much = r.Range(.3, .6); parts::Mark(p, kStainScuff, q.At(x, y, front - .002), q.Dir(w1, 0, 0), q.Dir(0, -.14, 0), q.z, much); }
    // the shelf one would put one's papers on
    Bar(s, q, -half - .010, top - .008, deep - .345, half + .010, high - .040, deep + .040, false, 8);
    Soft(st, q, -half - .025, high - .040, deep - .360, half + .025, high, deep + .055, .010);
    // the desk behind it
    Bar(c, q, -half + .030, desk - .030, -deep + .006, half - .030, desk, deep - .112, false, 1 | 2 | 32 | 16);
    Bar(k, q, -half + .030, desk - .030, -deep, half - .030, desk, -deep + .006, false, 1 | 2 | 32);
    const double d0 = half - .50, d1 = half - .045;
    Bar(c, q, d0, .06, -deep + .055, d1, desk - .032, deep - .125, true, 8);
    for (int i = 0; i < 3; ++i) {
      const double y = .066 + i * .213;
      Bar(c, q, d0 + .003, y, -deep + .037, d1 - .003, y + .208, -deep + .054, false, 32);
      Bar(s, q, (d0 + d1) / 2 - .060, y + .166, -deep + .012, (d0 + d1) / 2 + .060, y + .176, -deep + .018, false, 0);
      for (double e : {-1.0, 1.0}) Bar(s, q, (d0 + d1) / 2 + e * .052 - .004, y + .167, -deep + .018, (d0 + d1) / 2 + e * .052 + .004, y + .175, -deep + .037, false, 16 | 32);
    }
    if (r.Chance(.6)) { const double x = r.Range(.22, .5), z = r.Range(-.12, .02); Lathe(k, q.On(-half + x, 0, z), {{.10, 0}, {.13, .29}, {.124, .29}, {.096, .012}, {0, .012}}, 20); }
    // and on it
    const auto at = [&](double x, double z, double turn) { Base a = q.On(x, desk, z); a.x = q.Dir(-1, 0, 0); a.z = q.Dir(0, 0, -1); return a.Turned(turn); };
    for (int i = 0; i < screens; ++i) {
      const double x = (screens > 1 ? (i ? .44 : -.44) : -.10) * half + r.Range(-.05, .05), a = r.Range(-.16, .16), by = r.Range(-.04, .04), askew = r.Range(-.07, .07);
      Screen(at(x, deep - .46, a), .50, .30);
      Keyboard(at(x + by, -deep + .080, askew));
      const V3 from = q.At(x, desk + .16, deep - .41);
      Winding(k, {from, q.At(x + .03, desk + .06, deep - .30), q.At(x + .06, desk + .004, deep - .22), q.At(x + .10, desk + .004, deep - .115)}, {.0035, .0035, .0035, .0035}, 6);
    }
    Printer(at(half - .24, deep - .27, r.Range(-.08, .08)), false);
    if (screens == 1 && r.Chance(.7)) Printer(at(-half + .22, deep - .27, r.Range(-.08, .08)), true);
    if (screens == 1 || r.Chance(.5)) Telephone(at(-half + (screens == 1 ? .46 : .20), -deep + .17, r.Range(-.2, .3)));
    if (r.Chance(.6)) Pens(q.On(half * .52 - .06, desk, deep - .20));
    if (r.Chance(.45)) PaperPile(p, q.On(half * .45, desk, -deep + .02), .05, r);
    const double luck = r(), x = r.Range(-.7, .3) * half;
    if (luck < .34) Closed(q.On(x, high, deep - .12).Turned(r.Range(-.1, .1)));
    else if (luck < .66) Leaflets(q.On(x, high, deep - .14).Turned(r.Range(-.2, .2)));
  }
  void Desk_() { Served(f, u, v, o.h, 2); } // at a gate
  void Lane_() { // x along the belt, through the box that looks into bags
    Writer g = Of(Surface::Gloss, {.62f, .64f, .63f}), s = Of(Surface::Metal, kSteel), k = Of(Surface::CarTrim, kInk), t = Of(Surface::Gloss, kTeal);
    for (double x = -u + .3; x < u; x += (o.w - .6) / 4) for (double z : {-v + .12, v - .12}) Bar(s, b, x - .025, 0, z - .025, x + .025, .62, z + .025, true, 0);
    Bar(s, b, -u, .62, -v + .06, u, .72, v - .06, false, 0);
    Bar(k, b, -u + .02, .72, -v + .20, u - .02, .735, v - .20, false, 4);
    for (double x = -u + .08; x < u; x += .12) if (std::fabs(x) > .75) Tube(s, b.At(x, .735, -v + .21), b.At(x, .735, v - .21), .02, .02, 7);
    // the box
    Soft(g, b, -.72, .10, -v, .72, .74, v, .04);
    for (double z : {-v, v - .14}) Bar(g, b, -.72, .74, z, .72, 1.22, z + .14, false, 0);
    Soft(g, b, -.72, 1.20, -v, .72, o.h, v, .05);
    Bar(t, b, -.725, 1.24, -v - .004, .725, 1.30, v + .004, false, 0);
    for (double x : {-.70, .70}) for (int q = 0; q < 6; ++q) Bar(k, b, x - .004, .76, -v + .15 + q * (o.d - .30) / 6 + .006, x + .004, 1.21, -v + .15 + (q + 1) * (o.d - .30) / 6 - .006, true, 0);
    for (int q = 0; q < 3; ++q) if (r.Chance(.6)) { // trays, empty
      Writer w = Of(Surface::Gloss, {.36f, .40f, .42f});
      const double x = (q < 2 ? -1 : 1) * r.Range(1.1, u - .4), h = .755 + .001 * q, z0 = r.Range(-.04, .04), askew = r.Range(-.1, .1);
      const Base e = b.On(x, h, z0).Turned(askew);
      Bar(w, e, -.27, 0, -.2, .27, .012, .2, false, 0);
      for (double z : {-.2, .188}) Bar(w, e, -.27, .012, z, .27, .10, z + .012, false, 0);
      for (double c : {-.27, .258}) Bar(w, e, c, .012, -.188, c + .012, .10, .188, false, 0);
    }
  }
  void Arch_() {
    Writer g = Of(Surface::Gloss, {.70f, .72f, .71f}), t = Of(Surface::Gloss, kTeal);
    for (double e : {-1.0, 1.0}) { Soft(g, b, e * u - .09 + (e < 0 ? .09 : -.09), 0, -v, e * u + .09 + (e < 0 ? .09 : -.09), o.h, v, .03); Bar(t, b, e * u + (e < 0 ? .181 : -.184), .3, -v + .06, e * u + (e < 0 ? .184 : -.181), 1.9, v - .06, true, 0); }
    Soft(g, b, -u, o.h - .22, -v, u, o.h, v, .03);
    for (double z : {-1.0, 1.0}) { const Base q = z < 0 ? Fore(0, o.h - .11, v) : b.On(0, o.h - .11, v); Writer w = Of(Surface::WindowGlass, r.Chance(.6) ? Tint{.30f, .95f, .45f} : Tint{.05f, .06f, .05f}); Bar(w, q, -.10, -.03, 0, .10, .03, .006, false, 16); }
  }
  void ArchSolid() { for (double e : {-1.0, 1.0}) { const V3 q = b.At(e * (u - .09), 0, 0); out.solid.push_back({q.x, q.z, o.turn, .09, v, 0, o.h}); } }
  void Planter_() {
    Writer g = Of(Surface::Gloss, r.Chance(.5) ? Tint{.80f, .80f, .77f} : Tint{.20f, .22f, .22f}), e = Of(Surface::Ground, {.34f, .27f, .20f});
    Soft(g, b, -u, 0, -v, u, o.h - .05, v, .03);
    for (double z : {-v, v - .05}) Bar(g, b, -u, o.h - .05, z, u, o.h, z + .05, false, 4);
    for (double x : {-u, u - .05}) Bar(g, b, x, o.h - .05, -v + .05, x + .05, o.h, v - .05, false, 4);
    Bar(e, b, -u + .05, o.h - .09, -v + .05, u - .05, o.h - .045, v - .05, false, 4);
    // what grows in it has not been watered for a while, and has mostly not minded
    static const Potted kinds[5] = {Potted::Sword, Potted::Broad, Potted::Strap, Potted::Palm, Potted::Fig};
    const bool dead = r.Chance(.18);
    const int one = r.Int(5), n = std::max(1, static_cast<int>(std::lround(o.w * (one == 0 ? 2.6 : 1.5))));
    for (int k = 0; k < n; ++k) {
      const double x = -u + .16 + (k + .5) * (o.w - .32) / n, z = r.Range(-.35, .35) * (v - .15), h = r.Range(.82, 1.15) * (one == 0 ? .62 : one == 4 ? 1.35 : .95), shade = r.Range(.86, 1.0), luck = r();
      HousePlant(p, b.At(x, o.h - .047, z), h, kinds[one], dead ? Health::Dead : luck < .3 ? Health::Tired : Health::Fresh, Toned(dead ? Tint{1, .94f, .84f} : Tint{.88f, .96f, .84f}, shade), static_cast<uint32_t>(luck * 4294967295.0), Faces::One);
    }
  }
  void Sofa_() { // its back is behind it, +z
    static const Tint c[] = {{.12f, .30f, .30f}, {.44f, .30f, .12f}, {.36f, .13f, .10f}, {.30f, .31f, .31f}};
    const Tint t = c[static_cast<int>(Hash01(std::floor(o.x / 14), std::floor(o.z / 14), 1304) * 4)];
    Writer w = Of(Surface::Cloth, t), d = Of(Surface::Cloth, t, .8), s = Of(Surface::Metal, kSteel);
    for (double x : {-u + .08, u - .08}) for (double z : {-v + .08, v - .08}) Tube(s, b.At(x, 0, z), b.At(x, .16, z), .014, .014, 6);
    Soft(d, b, -u, .14, -v, u, .30, v, .03);
    Soft(d, b, -u, .30, v - .20, u, o.h, v, .05);
    for (double e : {-1.0, 1.0}) Soft(d, b, e < 0 ? -u : u - .14, .30, -v + .02, e < 0 ? -u + .14 : u, .56, v - .16, .04);
    const int n = 2;
    for (int k = 0; k < n; ++k) { const double x0 = -u + .15 + k * (o.w - .30) / n, x1 = x0 + (o.w - .30) / n - .01; Soft(w, b, x0, .30, -v - .01, x1, .44, v - .20, .035); Soft(w, b.On(0, .44, v - .20).Tip(.10), x0, 0, -.12, x1, .32, .0, .04); }
  }
  void Low_() {
    Writer t = Of(Surface::Gloss, {.72f, .72f, .69f}), s = Of(Surface::Metal, kSteel);
    Lathe(s, b, {{.24, 0}, {.24, .015}, {.03, .03}, {.03, o.h - .03}, {.16, o.h - .03}}, 18);
    Lathe(t, b, {{u - .01, o.h - .03}, {u, o.h - .02}, {u, o.h - .005}, {u - .01, o.h}}, 28);
    Disc(t, b.At(0, o.h, 0), {0, 1, 0}, u - .01, 28);
    if (r.Chance(.5)) { const double x = o.x + r.Range(-.1, .1), z = o.z + r.Range(-.1, .1), a = r.Range(0, 6); const int which = r.Chance(.5) ? kSheetMagazine : kSheetNews; Leaflet(p, Lying(x, o.h + .002, z, a), which, 0, {.80f, .78f, .72f}); }
    if (r.Chance(.35)) { Writer c = Of(Surface::Gloss, {.80f, .78f, .70f}); Lathe(c, b.On(.2, o.h, -.1), {{0, 0}, {.034, 0}, {.042, .10}, {.038, .10}, {.030, .01}}, 12); }
  }
  void Post_() { // two posts and the band between them
    Writer s = Of(Surface::Metal, {.66f, .66f, .65f}), t = Of(Surface::Cloth, kTeal);
    for (double x : {-u, u}) { Lathe(s, b.On(x, 0, 0), {{.14, 0}, {.14, .012}, {.05, .03}, {.022, .05}, {.022, .92}, {.030, .925}, {.030, .99}, {.0, 1.0}}, 14); }
    const int n = 6;
    for (int k = 0; k < n; ++k) { const auto sag = [&](double q) { return .95 - .035 * (1 - (2 * q - 1) * (2 * q - 1)); }; const double a = static_cast<double>(k) / n, e = static_cast<double>(k + 1) / n; const V3 q[4] = {b.At(-u + a * o.w, sag(a) - .025, 0), b.At(-u + e * o.w, sag(e) - .025, 0), b.At(-u + e * o.w, sag(e) + .025, 0), b.At(-u + a * o.w, sag(a) + .025, 0)}; Sheet(t, q); }
  }
  void Trolleys_() { // pushed into one another
    Writer s = Of(Surface::Metal, {.62f, .63f, .62f}), k = Of(Surface::CarTrim, kInk), t = Of(Surface::Gloss, kTeal);
    const int n = std::max(1, static_cast<int>((o.w - .8) / .26) + 1);
    for (int i = 0; i < n; ++i) {
      const Base q = b.On(-u + .45 + i * .26, 0, 0);
      for (double z : {-v + .05, v - .05}) { Tube(s, q.At(-.42, .14, z), q.At(.40, .14, z), .014, .014, 6); Tube(s, q.At(.34, .14, z), q.At(.42, .98, z), .014, .014, 6); Ball(k, q.At(-.36, .055, z), .055, 8, 5); Ball(k, q.At(.34, .055, z), .055, 8, 5); }
      for (double x : {-.42, -.14, .14, .40}) Tube(s, q.At(x, .14, -v + .05), q.At(x, .14, v - .05), .010, .010, 5);
      Tube(k, q.At(.42, .98, -v + .03), q.At(.42, .98, v - .03), .018, .018, 8);
      for (double y : {.42, .66}) Tube(s, q.At(.365 + (y - .4) * .09, y, -v + .05), q.At(.365 + (y - .4) * .09, y, v - .05), .009, .009, 5);
      if (i % 3 == 0) Bar(t, q, .385, .74, -v + .10, .40, .90, v - .10, false, 0);
    }
  }
  void Dolly_() { // for the baggage: a flat wagon, and another
    Writer s = Of(Surface::RustMetal, {.44f, .43f, .40f}), y = Of(Surface::Gloss, kSignal, .8), k = Of(Surface::CarTrim, kInk);
    const int n = 2;
    for (int i = 0; i < n; ++i) {
      const double x0 = -u + i * o.w / n + .06, x1 = x0 + o.w / n - .12;
      Bar(s, b, x0, .34, -v, x1, .42, v, false, 0);
      Bar(y, b, x0 - .005, .345, -v - .005, x1 + .005, .385, v + .005, false, 0);
      for (double x : {x0 + .2, x1 - .2}) for (double z : {-v + .12, v - .12}) { Tube(k, b.At(x, .15, z - .05), b.At(x, .15, z + .05), .15, .15, 12); Disc(k, b.At(x, .15, z + .05), b.Dir(0, 0, 1), .15, 12); Disc(k, b.At(x, .15, z - .05), b.Dir(0, 0, -1), .15, 12); }
      if (r.Chance(.5)) { Writer c = Of(Surface::Timber, {.52f, .42f, .28f}); const double a = r.Range(.2, .4), h = r.Range(.2, .4); const double x = (x0 + x1) / 2 + r.Range(-.2, .2), z = r.Range(-.2, .2); const Base q = b.On(x, .42, z).Turned(r.Range(-.4, .4)); Bar(c, q, -a, 0, -a * .8, a, h, a * .8, false, 0); }
    }
    Tube(s, b.At(u - .06, .36, 0), b.At(u + .0, .30, 0), .02, .02, 6);
  }
  void Pillar_() {
    const double h = o.h;
    if (kind == Sorting) {
      Writer c = Of(Surface::ConcreteWall, {.52f, .51f, .47f}), y = Of(Surface::Gloss, kSignal), k = Of(Surface::Gloss, kInk);
      Bar(c, b, -u, 0, -v, u, h, v, true, 4 | 8);
      for (int q = 0; q < 6; ++q) Bar(q % 2 ? k : y, b, -u - .006, .1 + q * .16, -v - .006, u + .006, .26 + q * .16, v + .006, false, 4 | 8);
      return;
    }
    if (o.w > o.d + .05) { // along the windows of a pier: steel
      Writer s = Of(Surface::Gloss, {.78f, .79f, .78f}), m = Of(Surface::Metal, kSteel);
      Soft(m, b, -u - .008, 0, -v - .008, u + .008, .20, v + .008, .064);
      Soft(s, b, -u, .19, -v, u, h, v, .06);
      Writer d = Of(Surface::Gloss, {.16f, .165f, .165f});
      for (double y = 2.4; y < h - .3; y += 2.4) for (double e : {-1.0, 1.0}) { Bar(d, b, -u + .06, y - .0035, std::min(e * v, e * (v + .0008)), u - .06, y + .0035, std::max(e * v, e * (v + .0008)), false, 1 | 2 | 4 | 8 | (e < 0 ? 32 : 16)); Bar(d, b, std::min(e * u, e * (u + .0008)), y - .0035, -v + .06, std::max(e * u, e * (u + .0008)), y + .0035, v - .06, false, 4 | 8 | 16 | 32 | (e < 0 ? 2 : 1)); }
      if (r.Chance(.4)) Outlet(p, r.Chance(.5) ? Fore(0, .42, v) : b.On(0, .42, v), {.70f, .71f, .70f});
      return;
    }
    // two shells of sheet on a sleeve of steel, and what has been put on some of them
    Writer s = Of(Surface::Gloss, {.78f, .79f, .78f}), m = Of(Surface::Metal, kSteel), t = Of(Surface::Gloss, kTeal), d = Of(Surface::Gloss, {.16f, .165f, .165f});
    const double skin = u - .010, own = Hash01(o.x, o.z, 1344);
    Lathe(m, b, {{u + .008, 0}, {u + .008, .240}, {u + .002, .250}, {skin, .252}}, 40);
    Lathe(s, b, {{skin, .252}, {skin, h}}, 40);
    for (double e : {0.0, kPi}) Bar(d, b.Turned(.7 + own * 6 + e), -.0035, .252, skin - .004, .0035, h, skin + .0008, true, 4 | 8 | 16);
    for (double y = 2.2; y < h - .3; y += 2.2) Lathe(d, b, {{skin + .0006, y - .0035}, {skin + .0006, y + .0035}}, 40);
    if (h > 5) Lathe(t, b, {{skin + .0012, 2.6}, {skin + .0012, 2.95}}, 40);
    if (own < .34) Bent(b.Turned(own * 47), skin + .004, .82, 2.10, r.Chance(.6) ? r.Int(kPosterCols * kPosterRows) : -1);
    if (own > .62) Outlet(p, b.Turned(own * 53).On(0, .42, skin - .003), {.70f, .71f, .70f});
  }
  /** A picture bent round a column, in a rail of steel; -1: there is none in it any more. */
  void Bent(const Base& q, double rad, double y0, double y1, int cell) {
    const double half = (y1 - y0) * .376 / rad;
    constexpr int n = 16;
    Writer w = Of(cell < 0 ? Surface::Gloss : Surface::Poster, cell < 0 ? Tint{.60f, .62f, .60f} : Tint{.82f, .80f, .74f}), m = Of(Surface::Metal, kSteel);
    const auto on = [&](double a, double y, double by) { return q.At(std::sin(a) * by, y, std::cos(a) * by); };
    std::vector<V3> rail[2];
    for (int k = 0; k <= n; ++k) { const double a = -half + 2 * half * k / n; for (int e = 0; e < 2; ++e) rail[e].push_back(on(a, e ? y1 : y0, rad)); }
    for (int e = 0; e < 2; ++e) { Winding(m, rail[e], std::vector<double>(rail[e].size(), .009), 8); Tube(m, on(e ? half : -half, y0, rad), on(e ? half : -half, y1, rad), .009, .009, 8); }
    for (int k = 0; k < n; ++k) {
      const double a[2] = {-half + 2 * half * k / n, -half + 2 * half * (k + 1) / n};
      const V3 c[4] = {on(a[0], y0, rad), on(a[1], y0, rad), on(a[1], y1, rad), on(a[0], y1, rad)};
      for (int i = 0; i < 4; ++i) { const double e = a[i == 1 || i == 2]; w.Push(c[i], q.Dir(std::sin(e), 0, std::cos(e)), e * rad, -(i > 1 ? y1 : y0)); }
      w.Close(c[0], c[1], c[2], q.Dir(std::sin((a[0] + a[1]) / 2), 0, std::cos((a[0] + a[1]) / 2)));
      if (cell < 0) continue;
      float* uv = &w.b.uv0[(w.b.Verts() - 4) * 2];
      for (int i = 0; i < 4; ++i) {
        const double x = (k + (i == 1 || i == 2)) / static_cast<double>(n), y = i > 1 ? 0 : 1;
        uv[i * 2] = static_cast<float>((cell % kPosterCols + .01 + .98 * x) / kPosterCols);
        uv[i * 2 + 1] = static_cast<float>((cell / kPosterCols + .03 + .94 * y) / kPosterRows);
      }
    }
  }
  void Counter_() { // people would stand at +z, and somebody at -z
    Served(b, u, v, o.h, 1);
    // over it on two posts: a panel that lights up with nothing on it but what this place is for
    Writer s = Of(Surface::Metal, kSteel), k = Of(Surface::Gloss, {.055f, .057f, .060f});
    const double z = v - .165;
    for (double e : {-1.0, 1.0}) {
      const double x = e * (u - .14);
      Lathe(s, b.On(x, o.h, z), {{.042, 0}, {.042, .006}, {.018, .010}, {.0155, .012}, {.0155, 2.03 - o.h}}, 18);
    }
    Soft(k, b, -u + .05, 2.02, z - .045, u - .05, 2.44, z + .045, .010);
    Bar(k, b, -u + .060, 2.0205, z - .035, u - .060, 2.022, z + .035, false, 63 & ~4);
    const bool on = r.Chance(.55);
    Writer w = Of(Surface::WindowGlass, on ? Tint{.80f, .56f, .08f} : Tint{.055f, .050f, .040f});
    Bar(w, b, -u + .085, 2.055, z + .045, u - .085, 2.405, z + .0465, false, 16);
    if (on) { Sign_(p, b.On(-u + .36, 2.225, z + .0465), .17, 2, 0); Sign_(p, b.On(u - .36, 2.24, z + .0465), .17, 0, kPi); }
    for (int i = 0; i < 7; ++i) Bar(k, b, -.30, 2.13 + i * .030, z - .0475, .30, 2.14 + i * .030, z - .045, false, 32);
  }
  void Rack_() {
    const bool shop = kind != Sorting && kind != Store && kind != Plant && o.h < 1.7;
    Writer s = Of(Surface::Metal, shop ? Tint{.66f, .66f, .64f} : Tint{.36f, .38f, .40f});
    const int rows = shop ? 3 : 3;
    for (double x : {-u + .02, u - .02}) for (double z : {-v + .02, v - .02}) Bar(s, b, x - .02, 0, z - .02, x + .02, o.h, z + .02, true, 0);
    for (int k = 0; k < rows; ++k) {
      const double y = .16 + k * (o.h - .3) / rows;
      Bar(s, b, -u, y - .03, -v, u, y, v, false, 0);
      if (shop) {
        const double x0 = -u + .04, x1 = u - .04, high = (o.h - .3) / rows - .10;
        if (r.Chance(.16)) continue;
        const bool book = r.Chance(.35);
        const int what = r.Int(kGoodsRows);
        for (double z : {-1.0, 1.0}) { // from both sides
          const Base q = z < 0 ? Fore(0, y, v - .02) : b.On(0, y, v - .02);
          if (book) BookRow(p, q, x0, x1, high, v - .03, .85, r, {.94f, .92f, .88f});
          else GoodsRow(p, q, x0, x1, high, v - .03, what, .9, r, {.94f, .92f, .88f});
        }
      } else for (double x = -u + .1; x < u - .4;) {
        if (r.Chance(.45)) { x += r.Range(.3, .7); continue; }
        const double w = r.Range(.35, .6), h = r.Range(.18, .38);
        static const Tint hides[] = {{.30f, .20f, .12f}, {.12f, .16f, .22f}, {.34f, .10f, .09f}, {.17f, .17f, .16f}, {.46f, .38f, .25f}};
        const bool cloth = r.Chance(.7);
        Writer c = Of(cloth ? Surface::Cloth : Surface::Timber, hides[r.Int(5)]);
        if (x + w > u - .05) break;
        Soft(c, b, x, y, -v * .7, x + w, y + h, v * .7, .03);
        x += w + r.Range(.04, .2);
      }
    }
  }
  void Make() {
    if (o.kind < GateDesk) { StationThing(out, o, kTeal, &kTeal); return; }
    bool solid = true, round = false;
    switch (o.kind) {
      case GateDesk: Desk_(); break;
      case Lane: Lane_(); break;
      case port::Arch: Arch_(); ArchSolid(); solid = false; break;
      case Planter: Planter_(); break;
      case Sofa: Sofa_(); break;
      case LowTable: Low_(); round = true; break;
      case Post: Post_(); break;
      case Carts: if (o.h < .8) Dolly_(); else Trolleys_(); break;
      case port::Pillar: Pillar_(); round = std::fabs(o.w - o.d) < .05 && kind != Sorting; break;
      case Counter: Counter_(); break;
      case Rack: Rack_(); break;
      default: solid = false; break;
    }
    parts::Mark(p, kStainShade, {o.x, .002, o.z}, b.Dir(u + .14, 0, 0), b.Dir(0, 0, v + .14), {0, 1, 0}, .42);
    if (solid) ThingSolid(out, o, round);
  }
};

// ---------------------------------------------------------------------------------------------------- walls

void OnTheWall(Piece& p, const Level& L, int storey, int side, const plan::Chunk& c) {
  const plan::Plan& m = L.storeys[storey].map;
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == Doorway || o.kind == port::Tube || o.kind == Duct || o.kind == Rail) return;
  WallSpace w(m, side);
  if (w.l < .5) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side * 4 + storey), 1331));
  const Finish f = FinishOf(L, storey, o.kind, Mid(o));
  if (f.joints > 0) { // the panels it is made of
    Writer j = Of(p, Surface::Metal, {.60f, .61f, .60f});
    const Base b = w.At(w.l / 2, 0);
    const int n = static_cast<int>(w.l / f.joints);
    for (int k = 0; k <= n; ++k) { const double x = (k - n / 2.0) * f.joints; if (std::fabs(x) < w.l / 2 - .06) Bar(j, b, x - .006, .14, 0, x + .006, o.height, .004, true, 16 | 4 | 8); }
    for (double y = 2.4; y < o.height - .3; y += 2.0) Bar(j, b, -w.l / 2, y - .006, 0, w.l / 2, y + .006, .004, false, 16);
  }
  if (w.l < .7) return;
  w.TakeThings(c.props);
  const bool ways = o.kind == port::Passage, large = o.kind == Hall || o.kind == Spine || o.kind == port::Pier || o.kind == Claim, back = !storey || o.kind == Store || o.kind == Plant || o.kind == Office || o.kind == Crew;
  Wear age;
  age.damp = storey ? .07 : .2; age.cracks = storey ? .04 : .16; age.scuffs = storey ? .16 : .3; age.strong = storey ? .28 : .46;
  AgeWall(p, w, r, age);
  if (o.kind == Stub) return;
  if (ways || o.kind == Sorting) { // what trolleys would hit
    const double y = storey ? .86 : .32;
    Writer t = Of(p, storey ? Surface::Metal : Surface::Timber, storey ? Tint{.60f, .61f, .60f} : Tint{.40f, .32f, .22f});
    const Base b = w.At(w.l / 2, y);
    if (storey) { if (f.joints > 0 && w.l > 2) { Tube(t, b.At(-w.l / 2 + .12, 0, .07), b.At(w.l / 2 - .12, 0, .07), .019, .019, 8); for (double x = -w.l / 2 + .3; x < w.l / 2; x += 1.6) Tube(t, b.At(x, 0, .07), b.At(x, -.05, 0), .008, .008, 5); } }
    else if (w.l > 1.2) Bar(t, b, -w.l / 2 + .05, -.09, 0, w.l / 2 - .05, .09, .045, false, 16);
  }
  double t = 0;
  bool reel = false, bottle = false;
  if (large) {
    for (int k = std::max(1, static_cast<int>(w.l / 7)); k > 0; --k) {
      const int what = r.Int(8);
      if (what < 3) { if (w.Find(r, 2.5, .7, 2.5, &t, .5)) { const Base b = w.At(t, 1.6); Framed(p, b, 2.3, 1.6, .05, {.50f, .51f, .51f}); Writer g = Of(p, Surface::WindowGlass, r.Chance(.75) ? Tint{.80f, .82f, .80f} : Tint{.10f, .10f, .10f}); Bar(g, b, -1.15, -.8, 0, 1.15, .8, .012, false, 16); } } // it was made to sell something
      else if (what == 3) { if (!bottle && w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
      else if (what == 4) { if (w.Find(r, .9, 2.4, 3.2, &t, .4)) WallClock(p, w.At(t, 2.8), .32, {.20f, .20f, .19f}, r); }
      else if (what == 5) { if (!reel && w.Find(r, .74, .80, 1.56, &t)) { reel = true; HoseReel(p, w.At(t, 1.18), {.46f, .08f, .06f}); } }
      else { const double vw = r.Range(.6, 1.2), y = o.height - .6; if (w.Find(r, vw + .06, y - .2, y + .2, &t)) Vent(p, w.At(t, y), vw, .34, {.62f, .63f, .62f}); }
    }
    return;
  }
  if (ways && storey) {
    for (int k = std::max(1, static_cast<int>(w.l / 3.6)); k > 0; --k) {
      if (r.Chance(.24)) continue;
      const int what = r.Int(12);
      if (what < 4) { if (w.Find(r, 1.36, .62, 2.36, &t, .4)) { const Base b = w.At(t, 1.5); Framed(p, b, 1.16, 1.62, .04, {.50f, .51f, .51f}); const double luck = r(); if (luck < .24) { Writer q = Of(p, Surface::Poster, {.84f, .82f, .74f}); Cell(q, b.At(0, 0, .012), b.Dir(.58, 0, 0), b.Dir(0, -.81, 0), b.z, r.Int(kPosterCols * kPosterRows), kPosterCols, kPosterRows, .98, .94); } else { Writer g = Of(p, Surface::WindowGlass, luck < .8 ? Tint{.72f, .74f, .72f} : Tint{.08f, .08f, .08f}); Bar(g, b, -.58, -.81, 0, .58, .81, .012, false, 16); } } }
      else if (what < 7) { if (w.Find(r, .56, 1.7, 2.3, &t, .3)) { const Base b = w.At(t, 2.0); Writer y = Of(p, Surface::WindowGlass, {.86f, .60f, .06f}), e = Of(p, Surface::Gloss, {.16f, .16f, .15f}); Bar(e, b, -.25, -.25, 0, .25, .25, .05, false, 16); Bar(y, b, -.235, -.235, .05, .235, .235, .052, false, 16); const int which = r.Int(3); Sign_(p, b.On(0, 0, .052), .21, which, r.Int(4) * kPi / 2); } }
      else if (what == 7) { if (!bottle && w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
      else if (what == 8) { if (w.Find(r, .5, 2.0, 2.5, &t, .4)) WallClock(p, w.At(t, 2.26), .19, {.20f, .20f, .19f}, r); }
      else if (what == 9) { const double vw = r.Range(.4, .8); if (w.Find(r, vw + .06, 2.3, 2.7, &t)) Vent(p, w.At(t, 2.5), vw, .26, {.60f, .61f, .60f}); }
      else if (w.Find(r, .36, 1.25, 1.75, &t)) { const double a = r.Range(-.05, .05); const int which = r.Chance(.5) ? kSheetNotice : kSheetPlan; Leaflet(p, w.At(t, 1.5, .004).Roll(a), which, 0, {.88f, .87f, .80f}); }
    }
    return;
  }
  for (int k = std::max(1, static_cast<int>(w.l / (ways ? 2.8 : 2.0))); k > 0; --k) {
    if (r.Chance(.28)) continue;
    const int what = r.Int(11);
    if (what <= 1) { const bool big = r.Chance(.4); const double bw = big ? .30 : .16, bh = big ? .40 : .20; if (back && w.Find(r, bw + .04, 1.55 - bh / 2, w.high - .03, &t)) JunctionBoxOn(p, w.At(t, 1.55), bw, bh, w.high - 1.55, r); }
    else if (what == 2) { if (!bottle && r.Chance(.5) && w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
    else if (what == 3) { const double vw = r.Range(.3, .7), y = w.high - .4; if (w.Find(r, vw + .06, y - .17, y + .17, &t)) Vent(p, w.At(t, y), vw, .26, {.56f, .57f, .55f}); }
    else if (what == 4) { if (w.Find(r, .36, 1.25, 1.75, &t)) { const double a = r.Range(-.05, .05); const int which = r.Chance(.5) ? kSheetHours : kSheetNotice; Leaflet(p, w.At(t, 1.5, .004).Roll(a), which, 0, {.86f, .84f, .76f}); } }
    else if (what == 5) { const double bw = r.Range(.6, 1.0); if (!ways && back && w.Find(r, bw + .1, .72, 1.72, &t)) Hooks(p, w.At(t, 1.64), bw, {.42f, .30f, .18f}, .5, r); }
    else if (what == 6) { if (w.Find(r, .5, 1.75, 2.25, &t, .3)) WallClock(p, w.At(t, 2.0), .17, {.20f, .20f, .19f}, r); }
    else if (what == 7) { if (o.kind == Lounge || o.kind == Shop) { if (w.Find(r, 1.7, .9, 2.0, &t, .4)) { const Base b = w.At(t, 1.45); Framed(p, b, 1.5, .95, .04, {.40f, .30f, .18f}); Writer q = Of(p, Surface::Plaster, r.Chance(.5) ? Tint{.60f, .64f, .60f} : Tint{.70f, .60f, .42f}); Bar(q, b, -.75, -.475, 0, .75, .475, .010, false, 16); } } }
    else if (what == 8 && storey && o.kind != Wash) { const double cw = r.Range(1.2, 2.0); if (w.Find(r, cw, .3, 2.3, &t, .4) && r.Chance(.4)) Curtains(p, w.Foot(t, .02), cw, 2.2, {.50f, .52f, .46f}, kSteel, 0); }
    else if (w.Find(r, .80, 1.12, 1.84, &t)) NoticeBoard(p, w.At(t, 1.48), .72, .56, {.42f, .30f, .18f}, {.46f, .33f, .19f}, r, {kSheetNotice, kSheetNote, kSheetPlan, kSheetHours, kSheetRules});
  }
}

/** A wall of panes: only what holds them. */
void Pane(ChunkBuild& out, const plan::Side& s, double high, bool blind) {
  Piece& p = out.main;
  const double l = plan::Length(s.b - s.a);
  if (l < .02) return;
  const Base b = parts::Hanging((s.a + s.b) * .5, 0, s.n);
  Writer m = Of(p, Surface::Metal, {.58f, .59f, .59f}), g = Of(p, Surface::Gloss, kClean);
  const double sill = .34, head = high - .55;
  Bar(g, b, -l / 2, 0, -.02, l / 2, sill, .03, false, 1 | 2 | 4);
  Bar(m, b, -l / 2, sill, -.10, l / 2, sill + .05, .07, false, 1 | 2);
  Bar(g, b, -l / 2, head, -.02, l / 2, high, .03, false, 1 | 2 | 8);
  Bar(m, b, -l / 2, head - .05, -.08, l / 2, head, .05, false, 1 | 2);
  const int n = std::max(1, static_cast<int>(std::lround(l / 2.4)));
  for (int k = 0; k <= n; ++k) { const double x = -l / 2 + l * k / n; Bar(m, b, std::max(-l / 2, x - .035), sill + .05, -.10, std::min(l / 2, x + .035), head - .05, .06, true, 4 | 8); }
  if (high > 5) for (double y = 2.5; y < head - .6; y += 2.1) Bar(m, b, -l / 2, y - .03, -.08, l / 2, y + .03, .04, false, 1 | 2);
  if (!blind) Glazing(p, b, -l / 2, sill + .05, l / 2, head - .05, -.03, false);
  if (blind) { Writer w = Of(p, Surface::WindowGlass, {1.f, 1.f, .99f}); Bar(w, b, -l / 2, sill, -.14, l / 2, head, -.12, false, 1 | 2 | 4 | 8 | 16); }
}

/** What a large ceiling carries besides its lamps, each in the middle of one of its panels: round outlets for the air, loudspeakers, eyes behind
    dark glass, and what would smell smoke. */
void Overhead(Piece& p, const plan::Plan& m, int shape, double turn) {
  constexpr double kPanel = .6;
  constexpr int kStep = 7; // panels from one to the next
  const plan::Shape& s = m.shapes[static_cast<size_t>(shape)];
  const double tc = std::cos(turn), ts = std::sin(turn);
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : s.p) { const double t[2] = {q.x * tc + q.z * ts, q.z * tc - q.x * ts}; for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], t[k]); hi[k] = std::max(hi[k], t[k]); } }
  const auto Of_ = [&](double v) { return static_cast<int>(std::floor(v / (kPanel * kStep))); };
  Writer w = Of(p, Surface::Gloss, {.80f, .80f, .77f}), d = Of(p, Surface::Gloss, {.035f, .036f, .038f}), g = Of(p, Surface::Gloss, {.30f, .30f, .29f});
  for (int i = Of_(lo[0]); i <= Of_(hi[0]); ++i) for (int k = Of_(lo[1]); k <= Of_(hi[1]); ++k) {
    const double luck = Hash01(i * 3.1, k * 3.1, 1341);
    if (luck > .82) continue;
    const double a = (i * kStep + static_cast<int>(kStep * Hash01(k, i, 1342)) + .5) * kPanel, e = (k * kStep + static_cast<int>(kStep * Hash01(i, k, 1345)) + .5) * kPanel;
    const P2 q{a * tc - e * ts, a * ts + e * tc};
    if (m.TopAt(q) != shape || m.Clear(q, .9) < .9) continue;
    bool bare = true;
    for (const plan::Lamp& l : m.lamps) bare = bare && (std::fabs(l.x - q.x) > 1.1 || std::fabs(l.z - q.z) > 1.1);
    for (const plan::Prop& o : m.props) bare = bare && (o.h < s.height - .5 || std::hypot(o.x - q.x, o.z - q.z) > .5 * std::hypot(o.w, o.d) + .4);
    if (!bare) continue;
    const Base b = Standing(q.x, q.z, turn).On(0, s.height, 0);
    if (luck < .46) {
      Disc(d, b.At(0, -.0015, 0), {0, -1, 0}, .285, 32);
      Lathe(w, b, {{0, -.038}, {.055, -.024}}, 24);
      for (double r0 : {.080, .150, .220}) Lathe(w, b, {{r0, -.036 + (r0 - .08) * .05}, {r0 + .055, -.010}, {r0 + .055, -.008}}, 32);
      Lathe(w, b, {{.280, -.012}, {.300, -.009}, {.304, .0005}}, 32);
    } else if (luck < .64) {
      Disc(g, b.At(0, -.0045, 0), {0, -1, 0}, .088, 24);
      for (double r0 : {.028, .056}) Hoop(d, b.On(0, -.0045, 0), r0, .0022, 5, 24);
      Lathe(w, b, {{.086, -.007}, {.104, -.006}, {.109, .0005}}, 28);
    } else if (luck < .74) {
      Lathe(d, b, {{0, -.088}, {.024, -.084}, {.045, -.072}, {.060, -.052}, {.066, -.018}}, 28);
      Lathe(w, b, {{.064, -.020}, {.082, -.015}, {.086, .0005}}, 28);
    } else Lathe(w, b, {{0, -.046}, {.022, -.045}, {.038, -.040}, {.043, -.032}, {.043, -.023}, {.053, -.017}, {.056, -.010}, {.056, .0005}}, 22);
  }
}
/** Strips of steel between the fields a floor as large as this is laid in. They run where its joints do. */
void Fields(Piece& p, const plan::Shape& s) {
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : s.p) { lo[0] = std::min(lo[0], q.x); hi[0] = std::max(hi[0], q.x); lo[1] = std::min(lo[1], q.z); hi[1] = std::max(hi[1], q.z); }
  for (P2 q : s.p) if ((q.x > lo[0] + 1e-3 && q.x < hi[0] - 1e-3) || (q.z > lo[1] + 1e-3 && q.z < hi[1] - 1e-3)) return; // it lies askew
  if (s.p.size() != 4) return;
  constexpr double each = 9.6, half = .007, high = .0016;
  Writer w = Of(p, Surface::Metal, {.40f, .40f, .385f});
  w.a = 0;
  for (int k = 0; k < 2; ++k) for (double at = std::ceil(lo[k] / each) * each; at < hi[k] - .02; at += each) {
    const double from = lo[1 - k], to = hi[1 - k];
    const int n = std::max(1, static_cast<int>(std::ceil((to - from) / 8)));
    for (int i = 0; i < n; ++i) {
      const double a = from + (to - from) * i / n, e = from + (to - from) * (i + 1) / n;
      const Base b = Standing(k ? (a + e) / 2 : at, k ? at : (a + e) / 2, k ? 0 : kPi / 2);
      Bar(w, b, -(e - a) / 2, 0, -half, (e - a) / 2, high + k * .0004, half, false, 63 & ~8);
    }
  }
}

/** A box of yellow light over the way. */
void HangingSign(Piece& p, const Level& L, const metro::Hanging& s) {
  const plan::Plan& m = L.storeys[s.storey].map;
  const double top = m.HeightAt(s.at), y = std::min(top - .36, top > 5 ? 3.5 : 2.86);
  const Base b = Standing(s.at.x, s.at.z, s.turn).On(0, y, 0);
  Writer c = Of(p, Surface::Gloss, {.14f, .14f, .13f}), r = Of(p, Surface::Metal, {.44f, .45f, .45f});
  Bar(c, b, -1.05, -.19, -.08, 1.05, .19, .08, false, 0);
  for (double x : {-.8, .8}) Tube(r, b.At(x, .19, 0), b.At(x, top - y, 0), .012, .012, 6);
  // where it wants one to go
  P2 to{0, 1};
  int what = 2;
  if (s.storey && s.at.z > L.spine[1]) {
    what = 1;
    if (s.at.z > L.spine[3]) { const PierOf& q = L.piers[static_cast<size_t>(PierAt(L, s.at))]; to = q.V() * (q.Of(s.at).z > 0 ? 1.0 : -1.0); }
  }
  for (double z : {-1.0, 1.0}) {
    Base q = b.On(0, 0, z * .08);
    if (z < 0) { q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); }
    Writer g = Of(p, Surface::WindowGlass, {.88f, .60f, .05f});
    Bar(g, q, -1.02, -.16, 0, 1.02, .16, .005, false, 16);
    const double right = to.x * q.x.x + to.z * q.x.z, on = -(to.x * q.z.x + to.z * q.z.z);
    Sign_(p, q.On(-.78, 0, .005), .15, what, 0);
    Sign_(p, q.On(.78, 0, .005), .15, 0, std::fabs(right) > .7 ? (right > 0 ? kPi / 2 : -kPi / 2) : on > 0 ? 0 : kPi);
  }
}

} // namespace

ChunkBuild BuildPortChunk(const Level& L, int storey, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  const Storey& st = L.storeys[storey];
  const plan::Plan& m = st.map;
  const plan::Chunk& c = m.chunks[static_cast<size_t>(chunk)];
  for (int k : c.shapes) {
    const plan::Shape& s = m.shapes[static_cast<size_t>(k)];
    if (s.solid || s.kind == Bridge) continue;
    const P2 at = Mid(s);
    const Finish f = FinishOf(L, storey, s.kind, at);
    double turn = st.turn;
    if (s.p.size() == 4) { P2 e = s.p[1] - s.p[0]; if (plan::Length(s.p[3] - s.p[0]) > plan::Length(e)) e = s.p[3] - s.p[0]; turn = std::atan2(e.z, e.x); }
    if (s.kind == Duct && storey) continue; // the belt is all there is to stand on
    LayFlat(out.main, m, k, false, {f.floor, f.ground, static_cast<float>(f.wet)}, {f.over, f.lid, f.over == Surface::Metal ? 1.f : .25f}, turn, nullptr, 0); // of concrete: how wet; a duct's sheet may rust
    if (s.kind == Doorway || s.kind == Duct || s.kind == Rail || s.kind == Stub || s.kind == port::Tube) continue;
    const bool ways = s.kind == port::Passage, large = s.kind == Hall || s.kind == Spine || s.kind == port::Pier || s.kind == Claim;
    if (large) { Overhead(out.main, m, k, turn); if (f.floor == Surface::Slab) Fields(out.main, s); AgeFloor(out.main, m, k, 60, .3); Litter(out.main, m, k, 120, {kSheetReceipt, kSheetCard, kSheetNews, kSheetTag}, 1333); continue; }
    AgeFloor(out.main, m, k, storey ? 30 : 15, storey ? .35 : .6);
    AgeCeiling(out.main, m, k, storey ? 60 : 28, storey ? .3 : .5);
    Litter(out.main, m, k, ways ? 60 : 30, {kSheetNews, kSheetCrumpled, kSheetReceipt, kSheetCard, kSheetNote}, 1333);
  }
  // where people come to, somebody looks after the metal
  const auto clean = [&](int kind) { return storey ? kind != Crew && kind != Store && kind != Plant : kind == Claim || kind == Rail || kind == Stub; };
  const std::vector<float>& metal = out.main.surf[static_cast<size_t>(Surface::Metal)].pos;
  for (int k : c.sides) {
    const plan::Side& s = m.sides[static_cast<size_t>(k)];
    const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
    if (o.kind == Bridge) { WallSolid(out, m, s); continue; }
    const size_t was = metal.size() / 3;
    if (port::Open(L, storey, s)) continue;
    if (Glazed(L, storey, s)) { Pane(out, s, o.height, storey == 0); Kept(out.main, was); WallSolid(out, m, s); continue; }
    DressWall(out, m, k, LookOf(FinishOf(L, storey, o.kind, Mid(o))), {}, false);
    if (s.y0 <= 0) OnTheWall(out.main, L, storey, k, c);
    if (clean(o.kind)) Kept(out.main, was);
  }
  for (int k : c.props) {
    const plan::Prop& o = m.props[static_cast<size_t>(k)];
    if (o.kind == metro::Rope) continue;
    const int in = m.TopAt({o.x, o.z});
    const int kind = in < 0 ? static_cast<int>(port::Passage) : m.shapes[static_cast<size_t>(in)].kind;
    const size_t was = metal.size() / 3;
    Maker(out, o, kind).Make();
    if (clean(kind)) Kept(out.main, was);
  }
  for (int k : c.lamps) { const plan::Lamp& l = m.lamps[static_cast<size_t>(k)]; const int in = m.TopAt({l.x, l.z}); const int kind = in < 0 ? static_cast<int>(port::Passage) : m.shapes[static_cast<size_t>(in)].kind; TubeFitting(out.main, l, m.HeightAt({l.x, l.z}), kind == Hall || kind == Spine || kind == Rail || kind == Claim || kind == port::Pier || kind == Security || (kind == port::Passage && storey)); }
  for (const metro::Hanging& s : L.signs) if (s.storey == storey && s.at.x >= c.x0 && s.at.x < c.x1 && s.at.z >= c.z0 && s.at.z < c.z1) HangingSign(out.main, L, s);
  return out;
}

bool PortSoft(const Level& L, int storey, int shape) {
  if (shape < 0) return false;
  const plan::Shape& o = L.storeys[storey].map.shapes[static_cast<size_t>(shape)];
  return FinishOf(L, storey, o.kind, Mid(o)).floor == Surface::PileCarpet;
}

Piece BuildPortStairs(const Level& L, int index) {
  StairsLook look;
  look.wall = Surface::Gloss;
  look.glaze = {.80f, .81f, .79f};
  look.band = kTeal;
  look.lid = {.78f, .78f, .74f};
  look.step = {.62f, .62f, .59f};
  Piece p = StairsPiece(L.stairs[static_cast<size_t>(index)], look, Hash(L.seed, static_cast<uint32_t>(index), 1334));
  Kept(p);
  return p;
}

// ---------------------------------------------------------------------------------------------------- light

void PortLight(const Level& L, int tone, glow::Field& out) {
  constexpr double kCandela = 500, kDay = 270;
  const glow::V3 white{1.0, .995, .95}, cold{.88, .98, 1.0}, sky = SkyOf(tone);
  out.sky = sky * 46.0;
  for (int s = 0; s < 2; ++s) {
    const plan::Plan& m = L.storeys[s].map;
    const double up = s * kUp;
    const glow::Walls walls(m, [&](const plan::Side& w) { return !port::Open(L, s, w); });
    for (size_t side = 0; side < m.sides.size(); ++side) {
      const plan::Side& w = m.sides[side];
      if (port::Open(L, s, w)) continue;
      const plan::Shape& o = m.shapes[static_cast<size_t>(w.shape)];
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      const glow::V3 t{(f.low.r * 2 + f.top.r) * .28, (f.low.g * 2 + f.top.g) * .28, (f.low.b * 2 + f.top.b) * .28};
      const plan::Poly wall = walls.Of(side, Glazed(L, s, w) ? .075 : 0); // the frame of a window stands back from the line of the wall
      if (Glazed(L, s, w)) {
        const double head = o.height - .55, l = plan::Length(w.b - w.a);
        out.Add(wall, up - .1, up + .34, t);
        out.Add(wall, up + head, up + o.height + .1, t);
        const glow::V3 in = s ? sky : glow::V3{1.0, 1.0, .99};
        if (!s) { out.Add(wall, up + .34, up + head, {.8, .8, .8}); out.blocks.back().shine = in * 52.0; }
        const int n = std::max(1, static_cast<int>(std::lround(l / 4.2)));
        const double each = l / n * (head - .34) / 10.4;
        for (int k = 0; k < n; ++k) {
          const P2 q = w.a + (w.b - w.a) * ((k + .5) / n) + w.n * .12;
          glow::Source z;
          z.at = {q.x, up + (.34 + head) / 2, q.z};
          const P2 e = plan::Unit(w.b - w.a) * std::min(1.4, l / n * .35);
          z.along = {e.x, 0, e.z};
          z.over = {0, (head - .34) * .42, 0};
          z.power = in * (kDay * each);
          z.face = {w.n.x, 0, w.n.z};
          z.round = .12;
          z.reach = 18;
          out.lamps.push_back(z);
        }
        continue;
      }
      out.Add(wall, up + (w.y0 > 0 ? w.y0 : -.1), up + w.y1 + .1, t);
    }
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      const plan::Shape& o = m.shapes[k];
      if (o.solid) continue;
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      for (const plan::Poly& q : m.Showing(static_cast<int>(k))) { out.Add(q, up + o.height, up + o.height + .1, Tone(f.lid, .85)); if (!(s && o.kind == Duct)) out.Add(q, up - .1, up, Tone(f.ground, .8)); }
    }
    for (const plan::Prop& o : m.props) if (o.kind != metro::Rope && o.kind != Post && o.kind != port::Arch && o.kind != metro::Seats && !(o.kind == Carts && o.h > .8)) { const double legs = o.kind == LowTable || o.kind == metro::Table ? .84 : o.kind == Sofa ? .3 : 0; const double thin = o.kind == metro::Bin || (o.kind == port::Pillar && m.shapes[static_cast<size_t>(std::max(0, m.TopAt({o.x, o.z})))].kind != Sorting) ? .34 : .43; /* what is round stays round */ out.Add({o.x, o.z, o.turn, o.w * thin, o.d * thin, up + o.h * legs, up + o.h * .94}, {.42, .42, .39}, true); }
    for (const plan::Prop& o : m.props) VendingLight(o, up, out);
    for (const plan::Lamp& l : m.lamps) {
      if (l.power <= 0) continue;
      const int kind = m.shapes[static_cast<size_t>(m.TopAt({l.x, l.z}))].kind;
      glow::Source q;
      q.at = {l.x, up + l.y - .05, l.z};
      q.along = {std::cos(l.turn) * .58, 0, std::sin(l.turn) * .58};
      q.power = (kind == Rail || kind == Stub ? cold : white) * (kCandela * l.power * (kind == Rail ? .36 : kind == Sorting ? .8 : 1));
      q.round = .4;
      q.reach = 10 + 3 * std::max(0.0, l.power - 1);
      out.lamps.push_back(q);
    }
  }
  for (const Stairs& s : L.stairs) StairsLight(s, out, kCandela * 1.1, white);
  for (const Chute& c : L.chutes) { // the slope with its two walls, and a lamp half way
    std::vector<yr::Upright> all;
    ChuteSolids(c, all);
    for (const yr::Upright& u : all) out.Add(u, {.24, .24, .23});
    for (int k = 0; k < 10; ++k) { const double a = kChuteLong * k / 10, e = kChuteLong * (k + 1) / 10, y = std::max(ChuteAt(a), ChuteAt(e)) + kChuteLid; const P2 q = c.At((a + e) / 2, 0); out.Add({q.x, q.z, c.turn, (e - a) / 2, kChuteHalf, y, y + .3}, {.24, .24, .23}); }
    for (double u : {3.4, 8.6}) { glow::Source q; const P2 at = c.At(u, .55); q.at = {at.x, ChuteAt(u) + 1.7, at.z}; q.power = white * 90.0; q.round = .5; q.reach = 7; out.lamps.push_back(q); }
  }
  for (const Line& l : L.belts.in) { const double z = (l.p[0].z + L.hall[3]) / 2; out.Add({l.p[0].x, z, 0, kBeltHalf + .2, L.hall[3] / 2 - l.p[0].z / 2, kUp, kUp + kBeltHigh - .05}, {.3, .3, .3}); }
  { // the way out: one lamp on this side of the dark
    const V3 a = {L.sort[2] + 5, 2.2, L.belts.out.p.back().z};
    glow::Source q; q.at = {a.x, a.y, a.z + .5}; q.power = white * 60.0; q.round = .5; q.reach = 8; out.lamps.push_back(q);
  }
  out.Finish();
}

} // namespace mesh
} // namespace yr
