// Level 12: the museum's rooms (Core/YRMuseum.h), what stands in them, and the light. Its pictures: YRMuseumPaint.cpp.
#include "Mesh/YRMuseumMesh.h"

#include "Core/YRMetro.h"
#include "Mesh/YRMetroMesh.h"
#include "YRDressing.h"
#include "YRStationThing.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace museum;
using plan::P2;

namespace {

Writer Of(Piece& p, Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; }
P2 Mid(const plan::Shape& s) { P2 q{}; for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size())); return q; }

constexpr Tint kOak{.40f, .25f, .13f}, kEbony{.16f, .10f, .07f}, kIvory{.84f, .81f, .72f}, kChalkWhite{.86f, .84f, .78f}, kBronze{.24f, .17f, .10f}, kIron{.20f, .20f, .20f};

struct Finish {
  WallLook wall;
  Coat floor, over;
  Tint mean;      // of the walls, for the light
};
const Tint kDamasks[kTones] = {{.50f, .13f, .11f}, {.15f, .32f, .23f}, {.15f, .22f, .38f}, {.66f, .46f, .19f}, {.52f, .51f, .47f}, {.31f, .20f, .27f}};
/** The first wing's part a way lies in counts for its walls, so that no way is the same all along. */
Finish FinishOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const int number = L.roomOf[static_cast<size_t>(shape)];
  static const Tint plank[] = {{1.f, .93f, .84f}, {.74f, .62f, .52f}, {1.f, 1.f, .96f}, {.86f, .70f, .58f}};
  Finish f;
  WallLook& w = f.wall;
  f.over = {Surface::Plaster, kIvory, .3f};
  w.top = {.80f, .77f, .68f};
  const auto dress = [&](Surface low, Tint lowT, double band, Surface mid, Tint midT, double frieze, Tint trim) {
    w.low = low; w.lowT = lowT; w.mid = mid; w.midT = midT; w.trim = trim;
    w.courses = {{band, low, lowT}, {frieze, mid, midT}, {99, Surface::Plaster, kIvory}};
    w.band = band;
    w.rail = .045;
    f.mean = midT;
  };
  const P2 at = Mid(s);
  const double own = Hash01(std::floor(at.x / 46), std::floor(at.z / 46), 1201);
  if (number >= 0) {
    const Room& o = L.rooms[static_cast<size_t>(number)];
    const Tint t = kDamasks[o.tone % kTones];
    const double high = s.height;
    f.floor = {Surface::Parquet, plank[(o.wing + 8 + o.tone) % 4], .4f};
    switch (o.kind) {
    case Hall: dress(Surface::Slab, {.30f, .28f, .25f}, .30, Surface::Damask, t, high - 1.1, {.60f, .56f, .47f}); w.cornice = .34; break;
    case Long: case Glass: dress(Surface::Wood, kOak, .30, Surface::Damask, o.kind == Glass ? Tint{.58f, .56f, .49f} : t, high - .8, kOak); w.cornice = .26; break;
    case museum::Round: dress(Surface::Slab, {.62f, .58f, .50f}, .30, Surface::Plaster, {t.r * .5f + .38f, t.g * .5f + .36f, t.b * .5f + .31f}, high - .9, {.76f, .72f, .62f}); w.cornice = .30; f.floor = {Surface::Slab, o.tone % 2 ? Tint{.56f, .54f, .49f} : Tint{.40f, .38f, .35f}, .3f}; break;
    case Casts: dress(Surface::Slab, {.50f, .47f, .41f}, .30, Surface::Plaster, {.60f, .57f, .49f}, high - .7, {.70f, .67f, .58f}); w.cornice = .24; f.floor = {Surface::Terrazzo, {.86f, .82f, .74f}, .3f}; break;
    case Cases: dress(Surface::Panelling, kOak, .95, Surface::BellPaper, {t.r * .7f + .16f, t.g * .7f + .15f, t.b * .7f + .12f}, high - .5, kOak); w.cornice = .18; break;
    case Cabinet: dress(Surface::Wood, kOak, .30, Surface::BellPaper, {t.r * .75f + .16f, t.g * .75f + .15f, t.b * .75f + .11f}, high - .45, kOak); w.cornice = .16; break;
    case Shut:
      if (L.shut.size() > 1 && number == L.shut[1]) { dress(Surface::Wood, {.36f, .34f, .29f}, .20, Surface::Plaster, {.66f, .63f, .55f}, high - .1, {.50f, .47f, .40f}); f.floor = {Surface::Timber, {.70f, .62f, .50f}, .5f}; }
      else { dress(Surface::Wood, kEbony, .30, Surface::Damask, t, high - .5, kEbony); w.cornice = .18; }
      break;
    case Store: case Start:
      w.low = w.mid = Surface::BlockWall; w.courses = {{1.2, Surface::BlockWall, {.38f, .43f, .38f}}, {99, Surface::BlockWall, {.70f, .68f, .60f}}}; w.band = 1.2; w.rail = 0; f.mean = {.60f, .58f, .50f};
      f.floor = {Surface::ConcreteFloor, {.72f, .70f, .64f}, .4f}; f.over = {Surface::ConcreteCeiling, {.80f, .79f, .74f}, .4f};
      break;
    case Staff: dress(Surface::Plaster, {.40f, .46f, .40f}, 1.15, Surface::Plaster, {.72f, .69f, .59f}, high - .02, {.36f, .28f, .18f}); f.floor = {Surface::Parquet, {.58f, .52f, .46f}, .6f}; break;
    default: { // galleries
      const double which = Hash01(o.at.x, o.at.z, 1202);
      dress(Surface::Wood, kOak, .30, which < .72 ? Surface::Damask : Surface::Plaster, which < .72 ? t : Tint{t.r * .8f + .05f, t.g * .8f + .05f, t.b * .8f + .05f}, high - .55, kOak);
      w.cornice = .20;
      break;
    }
    }
    return f;
  }
  switch (s.kind) {
  case Yard: w.courses = {{.5, Surface::LimeWall, {.34f, .37f, .29f}}, {99, Surface::LimeWall, {.60f, .64f, .60f}}}; w.band = .5; f.mean = {.46f, .49f, .46f}; f.floor = {Surface::MossBed, {.70f, .66f, .74f}, 1}; f.over = {Surface::Plaster, {.5f, .5f, .5f}, 0}; break;
  case Out: w.courses = {{1.3, Surface::LimeWall, {.40f, .46f, .41f}}, {99, Surface::LimeWall, {.72f, .74f, .68f}}}; w.band = 1.3; f.mean = {.5f, .52f, .48f}; f.floor = {Surface::Slab, {.46f, .47f, .44f}, .5f}; break;
  case Doorway: w.low = w.mid = Surface::Wood; w.courses = {{99, Surface::Wood, kOak}}; w.band = 99; f.mean = {.22f, .14f, .08f}; f.floor = {Surface::Slab, {.34f, .31f, .27f}, .2f}; f.over = {Surface::Wood, kOak, .2f}; break;
  default: { // ways
    static const Tint paint[] = {{.72f, .64f, .47f}, {.60f, .62f, .52f}, {.74f, .67f, .57f}, {.62f, .52f, .42f}};
    const int k = static_cast<int>(own * 4);
    dress(Surface::Panelling, k % 2 ? kOak : Tint{.62f, .56f, .45f}, .95, k == 3 ? Surface::BellPaper : Surface::Plaster, paint[k], s.height - .35, k % 2 ? kOak : Tint{.62f, .56f, .45f});
    w.cornice = .14;
    f.floor = k == 0 ? Coat{Surface::Terrazzo, {.92f, .84f, .72f}, .3f} : k == 1 ? Coat{Surface::Slab, {.62f, .57f, .48f}, .3f} : Coat{Surface::Parquet, plank[k], .4f};
    break;
  }
  }
  return f;
}

// ---------------------------------------------------------------------------------------------------- things

struct Maker {
  ChunkBuild& out;
  const plan::Prop& o;
  int kind;                 // of the room it stands in
  Piece& p;
  Rng r;
  Base b;                   // x along it, z towards what is behind
  double u, v;
  Maker(ChunkBuild& c, const plan::Prop& q, int room) : out(c), o(q), kind(room), p(c.main), r(q.look), b(Standing(q.x, q.z, q.turn, Hash01(q.x, q.z, 12) * 7)), u(q.w / 2), v(q.d / 2) {}
  Writer Of(Surface s, Tint t, double k = 1) { return mesh::Of(p, s, t, k); }

  /** Rings of an own width each way, one over the other: whatever a hand has shaped. */
  struct Slice { double y, rx, rz, x = 0, z = 0, wave = 0; };
  static void Shaped(Writer& w, const Base& q, const std::vector<Slice>& all, int sides, int folds = 0) {
    const auto at = [&](size_t j, int k) {
      const Slice& s = all[j];
      const double t = 2 * kPi * k / sides, wave = 1 + s.wave * std::cos(folds * t + s.y * 1.7);
      return q.At(s.x + s.rx * wave * std::cos(t), s.y, s.z + s.rz * wave * std::sin(t));
    };
    const auto normal = [&](size_t j, int k) {
      const V3 a = Sub(at(j, k + 1), at(j, k - 1)), c = Sub(at(std::min(j + 1, all.size() - 1), k), at(j ? j - 1 : 0, k));
      const V3 n = Cross(c, a), l = Sub(at(j, k), q.At(all[j].x, all[j].y, all[j].z));
      if (Dot(n, n) < 1e-14) return Norm(q.y);
      return Dot(n, l) < 0 && std::fabs(Dot(Norm(n), Norm(q.y))) < .9 ? Norm(V3{-n.x, -n.y, -n.z}) : Norm(n);
    };
    double along = 0;
    for (size_t j = 0; j + 1 < all.size(); ++j) {
      const double l = std::max(.004, std::hypot(all[j + 1].y - all[j].y, all[j + 1].rx - all[j].rx)), round = 2 * kPi * std::max(all[j].rx, all[j + 1].rx) / sides;
      for (int k = 0; k < sides; ++k) {
        const V3 c[4] = {at(j, k), at(j, k + 1), at(j + 1, k + 1), at(j + 1, k)}, n[4] = {normal(j, k), normal(j, k + 1), normal(j + 1, k + 1), normal(j + 1, k)};
        for (int i = 0; i < 4; ++i) w.Push(c[i], n[i], (k + (i == 1 || i == 2)) * round, along + (i > 1 ? l : 0));
        const V3 m = Norm(Add(Add(n[0], n[1]), Add(n[2], n[3])));
        if (all[j].rx > 1e-6) w.Close(c[0], c[1], c[2], m); else w.Close(c[0], c[2], c[3], m);
      }
      along += l;
    }
  }
  /** Shoulders, neck and a head without a face, their foot at `y`; `s`: how large. */
  void Head_(Writer& w, const Base& q, double y, double s, double bow) {
    Shaped(w, q, {{y, .10 * s, .07 * s}, {y + .05 * s, .17 * s, .095 * s}, {y + .16 * s, .215 * s, .115 * s}, {y + .27 * s, .20 * s, .11 * s, 0, 0}, {y + .325 * s, .12 * s, .085 * s, 0, 0}, {y + .36 * s, .062 * s, .064 * s, 0, -.005 * s}, {y + .43 * s, .056 * s, .060 * s, 0, -.012 * s},
                  {y + .455 * s, .060 * s, .078 * s, 0, -(.022 + bow) * s}, {y + .51 * s, .073 * s, .098 * s, 0, -(.026 + bow) * s}, {y + .58 * s, .080 * s, .104 * s, 0, -(.018 + bow) * s}, {y + .65 * s, .078 * s, .100 * s, 0, -(.010 + bow) * s}, {y + .70 * s, .058 * s, .076 * s, 0, -(.006 + bow) * s}, {y + .725 * s, 0, 0, 0, -(.006 + bow) * s}}, 20);
  }
  /** Somebody in a long cloth, from the ground to the shoulders and on. */
  void Robed(Writer& w, const Base& q, double s) {
    const double lean = r.Range(-.05, .05), bow = r.Range(0, .035);
    const int folds = 7 + r.Int(4);
    Shaped(w, q, {{0, .27 * s, .24 * s, 0, 0, .10}, {.06 * s, .255 * s, .225 * s, 0, 0, .10}, {.45 * s, .205 * s, .185 * s, lean * .3 * s, 0, .09}, {.85 * s, .185 * s, .155 * s, lean * .8 * s, 0, .07}, {1.02 * s, .165 * s, .13 * s, lean * s, 0, .05},
                  {1.20 * s, .195 * s, .135 * s, lean * .8 * s, 0, .035}, {1.34 * s, .215 * s, .13 * s, lean * .5 * s, 0, .02}, {1.42 * s, .20 * s, .115 * s, lean * .4 * s, 0, .01}, {1.47 * s, .11 * s, .085 * s, lean * .4 * s, 0, 0}, {1.50 * s, .062 * s, .064 * s, lean * .4 * s, 0, 0}}, 30, folds);
    Head_(w, q.On(lean * .4 * s, 0, 0), 1.10 * s, s * .98, bow);
    // the arms under it
    const int pose = r.Int(4);
    for (double e : {-1.0, 1.0}) {
      const V3 a = q.At((lean * .5 + e * .20) * s, 1.36 * s, 0);
      const bool up = pose == 1 && e > 0, over = pose == 2;
      const V3 c = up ? q.At((e * .30) * s, 1.16 * s, -.12 * s) : q.At(e * .26 * s, 1.08 * s, -.02 * s);
      const V3 d = up ? q.At(e * .20 * s, 1.46 * s, -.28 * s) : over ? q.At(-e * .06 * s, 1.04 * s, -.19 * s) : pose == 3 ? q.At(e * .10 * s, .98 * s, -.22 * s) : q.At(e * .25 * s, .82 * s, -.06 * s);
      Tube(w, a, c, .062 * s, .050 * s, 10);
      Ball(w, c, .050 * s, 10, 6);
      Tube(w, c, d, .048 * s, .028 * s, 10);
      Ball(w, d, .034 * s, 8, 6);
    }
  }
  void Vase(Writer& w, const Base& q, double y, double h, double belly) {
    Lathe(w, q, {{0, y}, {.34 * belly, y}, {.36 * belly, y + .04 * h}, {.20 * belly, y + .09 * h}, {.72 * belly, y + .30 * h}, {belly, y + .52 * h}, {.92 * belly, y + .68 * h}, {.48 * belly, y + .82 * h}, {.36 * belly, y + .90 * h}, {.50 * belly, y + h}, {.42 * belly, y + .985 * h}, {.30 * belly, y + .89 * h}}, 26);
  }
  void Pedestal_() {
    const double top = std::min(1.12, o.h - .5);
    static const Tint stones[] = {{.62f, .59f, .52f}, {.27f, .25f, .23f}, {.40f, .24f, .19f}, {.70f, .68f, .62f}};
    Writer s = Of(r.Chance(.6) ? Surface::Slab : Surface::Wood, stones[r.Int(4)]);
    Bar(s, b, -u, 0, -v, u, .12, v, false, 4);
    Bar(s, b, -u + .04, .12, -v + .04, u - .04, top - .07, v - .04, true, 4 | 8);
    Bar(s, b, -u + .005, top - .07, -v + .005, u - .005, top, v - .005, false, 0);
    const Base q = b.On(0, top, 0).Turned(r.Range(-.5, .5));
    const bool dark = r.Chance(.3);
    Writer w = Of(dark ? Surface::Gloss : Surface::Plaster, dark ? kBronze : kChalkWhite);
    switch (r.Int(8)) {
    case 0: case 1: case 2: Lathe(w, q, {{.10, 0}, {.10, .02}, {.07, .05}, {.055, .09}, {.075, .12}}, 18); Head_(w, q, .10, .86, r.Range(0, .03)); break;
    case 3: Robed(w, q, .42); break;
    case 4: { Writer c = Of(Surface::Gloss, r.Chance(.5) ? Tint{.17f, .28f, .34f} : Tint{.40f, .16f, .10f}); Vase(c, q, 0, r.Range(.42, .6), .16); break; }
    case 5: Shaped(w, q, {{0, .13, .11}, {.05, .15, .12}, {.22, .11, .10, .02, 0}, {.36, .145, .085, .05, 0}, {.5, .10, .07, .02, 0}, {.58, .05, .04, -.02, 0}, {.6, 0, 0, -.02, 0}}, 22); break; // nobody knows what it was
    case 6: { // a cover of glass over nothing
      Writer m = Of(Surface::Gloss, kBrass);
      for (double x : {-u + .04, u - .05}) for (double z : {-v + .04, v - .05}) Bar(m, b, x, top, z, x + .01, top + .45, z + .01, true, 4);
      for (double y : {top, top + .45}) { for (double z : {-v + .04, v - .05}) Bar(m, b, -u + .04, y, z, u - .04, y + .01, z + .01, false, 0); for (double x : {-u + .04, u - .05}) Bar(m, b, x, y, -v + .04, x + .01, y + .01, v - .04, false, 0); }
      Writer c = Of(Surface::Cloth, {.36f, .08f, .08f});
      Bar(c, b, -u + .08, top, -v + .08, u - .08, top + .03, v - .08, false, 4);
      Panes_(top, top + .46, true, true, .045);
      break;
    }
    default: Lathe(w, q, {{.10, 0}, {.10, .02}, {.05, .06}, {.05, .10}}, 16); break; // only its foot is left
    }
    Writer t = Of(Surface::Gloss, kBrass);
    Bar(t, b, -.07, top - .2, -v + .034, .07, top - .14, -v + .04, false, 32 | 0);
  }
  void Statue_() {
    const double foot = o.h > 2.8 ? .75 : .42;
    Writer s = Of(Surface::Slab, r.Chance(.5) ? Tint{.36f, .33f, .30f} : Tint{.60f, .57f, .50f});
    Bar(s, b, -u, 0, -v, u, .14, v, false, 4);
    Bar(s, b, -u + .08, .14, -v + .08, u - .08, foot - .05, v - .08, false, 4 | 8);
    Bar(s, b, -u + .04, foot - .05, -v + .04, u - .04, foot, v - .04, false, 0);
    const bool dark = r.Chance(.35);
    Writer w = Of(dark ? Surface::Gloss : Surface::Plaster, dark ? kBronze : kChalkWhite);
    const Base q = b.On(0, foot, 0);
    Shaped(w, q, {{0, .34, .32}, {.05, .35, .33}, {.09, .30, .28}, {.10, 0, 0}}, 20);
    Robed(w, q.On(0, .08, 0).Turned(r.Range(-.6, .6)), (o.h - foot - .1) / 1.83);
  }
  void Settee_() {
    static const Tint hide[] = {{.27f, .07f, .06f}, {.12f, .20f, .15f}, {.22f, .14f, .08f}};
    const Tint t = hide[static_cast<int>(Hash01(std::floor(o.x / 30), std::floor(o.z / 30), 1203) * 3)];
    Writer w = Of(Surface::Wood, kOak), c = Of(Surface::Cloth, t), d = Of(Surface::Gloss, kBrass, .7);
    if (o.w > 2 && o.d > 2) { // a round one, for a round room
      Lathe(w, b, {{u - .1, 0}, {u - .1, .12}, {u - .04, .14}}, 34);
      Lathe(c, b, {{u - .04, .14}, {u, .20}, {u, .38}, {u - .04, .44}, {u - .12, .46}, {.42, .46}, {.38, .52}, {.34, .92}, {.28, .98}, {0, .98}}, 34);
      return;
    }
    for (double x : {-u + .10, u - .10}) for (double z : {-v + .09, v - .09}) Lathe(w, b.On(x, 0, z), {{.022, 0}, {.030, .03}, {.018, .07}, {.034, .16}, {.034, .20}}, 10);
    Bar(w, b, -u + .02, .18, -v + .02, u - .02, .27, v - .02, false, 0);
    Soft(c, b, -u, .27, -v, u, o.h, v, .05);
    const int nx = std::max(2, static_cast<int>(o.w / .36)), nz = std::max(1, static_cast<int>(o.d / .36));
    for (int i = 0; i < nx; ++i) for (int j = 0; j < nz; ++j) Ball(d, b.At(-u + o.w * (i + .5) / nx, o.h - .002, -v + o.d * (j + .5) / nz), .013, 7, 4);
  }
  void Chair_() {
    Writer w = Of(Surface::Wood, kOak), c = Of(Surface::Cloth, {.30f, .08f, .07f});
    const double a = u - .03, z0 = -v + .04, z1 = v - .06;
    for (double x : {-a, a}) { Bar(w, b, x - .018, 0, z0 - .018, x + .018, .44, z0 + .018, true, 4); Tube(w, b.At(x, 0, z1), b.At(x, .46, z1), .018, .018, 6); Tube(w, b.At(x, .46, z1), b.At(x, o.h, z1 + .05), .018, .015, 6); }
    Bar(w, b, -a, .38, z0, a, .44, z1, false, 0);
    Soft(c, b, -a - .005, .43, z0 - .01, a + .005, .48, z1 - .01, .018);
    for (double y : {.60, .74, .88}) Bar(w, b.On(0, y, z1 + .018 + (y - .5) * .1), -a, -.03, -.008, a, .03, .008, false, 0);
    if (r.Chance(.12)) { Writer q = Of(Surface::Cloth, {.12f, .12f, .15f}); Soft(q, b, -.16, .48, z0 + .06, .16, .50, z0 + .22, .008); }
  }
  void What(const Base& q, double w, double d) { // in a case: small things in rows, each with nothing written beside it
    const int n = std::max(2, static_cast<int>(w / .19)), m = std::max(1, static_cast<int>(d / .2)), sort = r.Int(5);
    for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) {
      if (r.Chance(.14)) continue;
      const double x = -w / 2 + w * (i + .5) / n, z = -d / 2 + d * (j + .5) / m, s = r.Range(.75, 1.15);
      const Base e = q.On(x, 0, z).Turned(r.Range(-.4, .4));
      if (sort == 0) { Writer c = Of(Surface::Gloss, r.Chance(.5) ? Tint{.60f, .56f, .46f} : Tint{.20f, .30f, .34f}); Vase(c, e, 0, .15 * s, .045 * s); }
      else if (sort == 1) { Writer c = Of(Surface::Gloss, kBrass, r.Range(.5, 1)); Lathe(c, e, {{0, .004}, {.03 * s, .003}, {.032 * s, .006}, {.03 * s, .009}, {0, .008}}, 14); }
      else if (sort == 2) { Writer c = Of(Surface::Wood, kOak, r.Range(.6, 1.4)); Bar(c, e, -.05 * s, 0, -.06 * s, .05 * s, .012, .06 * s, false, 4); Writer k = Of(Surface::Gloss, {.06f, .05f, .04f}); Bar(k, e, -.006, .012, -.03, .006, .018, .03, false, 4); } // keys to somewhere
      else if (sort == 3) { Writer c = Of(Surface::Plaster, kChalkWhite, r.Range(.7, 1)); Shaped(c, e, {{0, .03 * s, .025 * s}, {.03, .036 * s, .03 * s}, {.06 * s + .01, .02 * s, .022 * s}, {.075 * s + .012, 0, 0}}, 10); }
      else { Writer c = Of(Surface::Timber, {.52f, .42f, .28f}, r.Range(.6, 1.2)); Bar(c, e, -.045 * s, 0, -.035 * s, .045 * s, .05 * s, .035 * s, false, 4); Writer k = Of(Surface::Gloss, {.05f, .045f, .04f}); Bar(k, e, -.02 * s, .012 * s, -.036 * s, .0, .036 * s, -.035 * s, false, 63 & ~16); } // rooms, very small ones, with a door each
      Writer l = Of(Surface::Plaster, {.80f, .76f, .64f});
      Bar(l, q.On(x, 0, z - .075), -.022, 0, -.012, .022, .003, .012, false, 4);
    }
  }
  void Frame_(Writer& m, double y0, double y1) { // the edges of a box of glass
    const double t = .012;
    for (double x : {-u, u - t}) for (double z : {-v, v - t}) Bar(m, b, x, y0, z, x + t, y1, z + t, true, 0);
    for (double y : {y0, y1 - t}) { for (double z : {-v, v - t}) Bar(m, b, -u, y, z, u, y + t, z + t, false, 0); for (double x : {-u, u - t}) Bar(m, b, x, y, -v, x + t, y + t, v, false, 0); }
  }
  /** The panes of it: all round but for a back of wood, and on top unless there is a lid. */
  void Panes_(double y0, double y1, bool lid, bool back, double in = .006) {
    const auto side = [&](V3 at, V3 x, V3 z, double half) { Base q = b; q.o = at; q.x = x; q.z = z; Glazing(p, q, -half, 0, half, y1 - y0, 0); };
    side(b.At(0, y0, -v + in), b.Dir(-1, 0, 0), b.Dir(0, 0, -1), u - in);
    if (back) side(b.At(0, y0, v - in), b.Dir(1, 0, 0), b.Dir(0, 0, 1), u - in);
    for (double e : {-1.0, 1.0}) side(b.At(e * (u - in), y0, 0), b.Dir(0, 0, e), b.Dir(e, 0, 0), v - in);
    if (lid) { Base q = b; q.o = b.At(0, y1 - in, 0); q.y = b.Dir(0, 0, -1); q.z = b.Dir(0, 1, 0); Glazing(p, q, -u + in, -v + in, u - in, v - in, 0); }
  }
  void TableCase_() {
    Writer w = Of(Surface::Wood, kOak), m = Of(Surface::Gloss, kBrass), c = Of(Surface::Cloth, r.Chance(.5) ? Tint{.24f, .07f, .07f} : Tint{.10f, .17f, .15f});
    for (double x : {-u + .07, u - .07}) for (double z : {-v + .07, v - .07}) Lathe(w, b.On(x, 0, z), {{.024, 0}, {.034, .04}, {.022, .10}, {.030, .4}, {.040, .62}, {.040, .70}}, 10);
    Bar(w, b, -u, .68, -v, u, .80, v, false, 0);
    Bar(c, b, -u + .02, .80, -v + .02, u - .02, .805, v - .02, false, 4);
    Frame_(m, .80, o.h);
    Panes_(.806, o.h, true, true);
    What(b.On(0, .805, 0), o.w - .14, o.d - .14);
  }
  void TallCase_() {
    Writer w = Of(Surface::Wood, kOak), m = Of(Surface::Gloss, kBrass);
    Bar(w, b, -u, 0, -v, u, .50, v, false, 4);
    for (double x : {-u / 2, u / 2}) Panel(w, [&] { Base q = b.On(x, .26, -v); q.x = b.Dir(-1, 0, 0); q.z = b.Dir(0, 0, -1); return q; }(), u / 2 - .06, .18, .012);
    Bar(w, b, -u - .02, o.h - .14, -v - .02, u + .02, o.h, v, false, 0);
    Bar(w, b, -u, .50, v - .03, u, o.h - .14, v, true, 0);
    Frame_(m, .50, o.h - .14);
    Panes_(.50, o.h - .14, false, false);
    for (int k = 0; k < 3; ++k) { const double y = .52 + k * (o.h - .72) / 3; Writer s = Of(Surface::Wood, kOak, .8); if (k) Bar(s, b, -u + .012, y - .018, -v + .03, u - .012, y, v - .03, false, 0); if (r.Chance(.85)) What(b.On(0, y, 0), o.w - .12, o.d - .16); }
  }
  void Easel_() {
    Writer w = Of(Surface::Wood, {.52f, .37f, .20f}), c = Of(Surface::Plaster, {.86f, .84f, .77f}), k = Of(Surface::Wood, {.60f, .48f, .30f});
    const V3 top = b.At(0, o.h, .02);
    for (double x : {-.34, .34}) Tube(w, b.At(x, 0, -.24), Add(top, b.Dir(x * .16, -.04, 0)), .017, .015, 6);
    Tube(w, b.At(0, 0, .36), top, .017, .015, 6);
    Bar(w, b.On(0, .74, -.15), -.38, -.02, -.05, .38, .02, .03, false, 0);
    if (r.Chance(.34)) return; // nothing on it
    const Base q = b.On(0, .77, -.13).Tip(.17);
    const double e = r.Range(.28, .37), h = r.Range(.55, .8);
    Bar(k, q, -e, 0, -.012, e, h, .010, false, 0);
    Bar(c, q, -e - .001, -.001, -.015, e + .001, h + .001, -.012, false, 32);
  }
  void Rack_() { // frames stood on their edges, in slots
    Writer w = Of(Surface::Timber, {.62f, .50f, .34f});
    for (double x = -u; x < u + .01; x += o.w / 2) for (double z : {-v, v - .05}) Bar(w, b, std::max(-u, x - .025), 0, z, std::min(u, x + .025), o.h, z + .05, true, 4);
    for (double y : {.08, 1.2}) { Bar(w, b, -u, y, -v, u, y + .035, v, false, 0); }
    Bar(w, b, -u, o.h - .04, -v, u, o.h, v, false, 0);
    for (double y0 : {.115, 1.235}) for (double x = -u + .09; x < u - .07; x += r.Range(.055, .16)) {
      if (r.Chance(.2)) continue;
      static const Tint gilt[] = {{.50f, .36f, .14f}, {.18f, .11f, .07f}, {.40f, .26f, .14f}, {.55f, .49f, .38f}};
      Writer f = Of(r.Chance(.5) ? Surface::Gloss : Surface::Wood, gilt[r.Int(4)]);
      const double h = r.Range(.5, .98), d = r.Range(.5, .88), z = -v + .02;
      Bar(f, b, x - .018, y0, z, x + .018, y0 + h, z + d, true, 0);
    }
  }
  void Crate_(double x0, double x1, double z0, double z1, double h) {
    Writer w = Of(Surface::Timber, {.66f, .53f, .35f}, r.Range(.8, 1.1)), d = Of(Surface::Timber, {.52f, .41f, .27f}), k = Of(Surface::Gloss, {.05f, .05f, .05f});
    Bar(d, b, x0 + .02, .06, z0 + .02, x1 - .02, h - .01, z1 - .02, true, 4);
    for (double y : {.03, h - .10}) { Bar(w, b, x0, y, z0, x1, y + .10, z0 + .02, false, 0); Bar(w, b, x0, y, z1 - .02, x1, y + .10, z1, false, 0); Bar(w, b, x0, y, z0 + .02, x0 + .02, y + .10, z1 - .02, false, 0); Bar(w, b, x1 - .02, y, z0 + .02, x1, y + .10, z1 - .02, false, 0); }
    for (double z : {z0, z1 - .02}) for (double x : {x0, x1 - .10}) Bar(w, b, x, .13, z, x + .10, h - .10, z + .02, true, 0);
    for (double x : {x0 + .1, x1 - .2}) Bar(w, b, x, 0, z0 + .02, x + .1, .03, z1 - .02, false, 0);
    const double m = (x0 + x1) / 2, y = h * .62; // which way is up
    for (double e : {-.09, .09}) { Bar(k, b, m + e - .008, y - .07, z0 + .017, m + e + .008, y + .05, z0 + .0195, true, 63 & ~16); for (double q : {-1.0, 1.0}) Bar(k, b.On(m + e, y + .055, z0 + .017).Roll(q * .8), -.007, -.05, 0, .007, .0, .0025, true, 63 & ~16); }
  }
  void Board_() { // the whole house on a board, not a word on it
    Writer w = Of(Surface::Wood, kOak), c = Of(Surface::Plaster, {.70f, .66f, .54f});
    for (double x : {-u + .06, u - .06}) { Bar(w, b, x - .03, 0, -.02, x + .03, o.h, .03, true, 4); Bar(w, b, x - .03, 0, -v, x + .03, .05, v, false, 4); }
    Bar(w, b, -u + .04, .50, -.012, u - .04, o.h - .04, .03, false, 0);
    Bar(c, b, -u + .09, .55, -.016, u - .09, o.h - .09, -.012, false, 63 & ~16);
    plate = true;
  }
  bool plate = false;
  void Steps_() {
    Writer w = Of(Surface::Timber, {.66f, .52f, .32f});
    const double h = o.h;
    for (double x : {-u + .02, u - .02}) { Tube(w, b.At(x, 0, -v + .03), b.At(x * .8, h, .02), .02, .018, 4); Tube(w, b.At(x, 0, v - .05), b.At(x * .8, h - .02, .05), .016, .016, 4); }
    for (int k = 1; k <= 6; ++k) { const double t = k / 6.6; Bar(w, b.On(0, h * t, (-v + .03) * (1 - t) + .02 * t), -u * (1 - .2 * t) + .02, -.012, -.05, u * (1 - .2 * t) - .02, .012, .06, false, 0); }
  }
  void Paints_() {
    Writer w = Of(Surface::Timber, {.55f, .42f, .27f}), s = Of(Surface::Cloth, {.62f, .58f, .48f});
    for (double x : {-u + .05, u - .05}) for (double z : {-v + .05, v - .05}) Bar(w, b, x - .03, 0, z - .03, x + .03, o.h - .04, z + .03, true, 4);
    Bar(w, b, -u, o.h - .04, -v, u, o.h, v, false, 0);
    Bar(w, b, -u + .04, .22, -v + .04, u - .04, .245, v - .04, false, 0);
    static const Tint pot[] = {{.50f, .12f, .09f}, {.12f, .24f, .40f}, {.62f, .46f, .10f}, {.14f, .30f, .18f}, {.80f, .78f, .70f}, {.10f, .08f, .07f}};
    for (int k = 0; k < 11; ++k) { const double x = r.Range(-u + .1, u - .1), z = r.Range(-v + .1, v - .1), h = r.Range(.06, .13), q = r.Range(.028, .045); Writer t = Of(Surface::Metal, {.52f, .51f, .48f}), c = Of(Surface::Gloss, pot[r.Int(6)]); const double y = r.Chance(.8) ? o.h : .245; Lathe(t, b.On(x, y, z), {{q, 0}, {q, h}}, 12); Disc(c, b.At(x, y + h - .01, z), {0, 1, 0}, q, 12); }
    Soft(s, b, -.2, o.h, -.12, .12, o.h + .018, .1, .008);
    Writer j = Of(Surface::Gloss, {.40f, .28f, .18f}), e = Of(Surface::Wood, {.55f, .42f, .24f});
    const Base q = b.On(u - .22, o.h, .1);
    Lathe(j, q, {{.045, 0}, {.05, .09}, {.045, .14}, {.04, .14}}, 14);
    for (int k = 0; k < 7; ++k) { const double a = r.Range(0, 6.2), t = r.Range(.05, .16); Tube(e, q.At(0, .08, 0), q.At(std::cos(a) * t, r.Range(.26, .34), std::sin(a) * t), .005, .004, 5); }
  }
  void Urn_() {
    if (o.w > 2) { // the yard's basin: dry
      Writer s = Of(Surface::LimeWall, {.62f, .63f, .57f}), g = Of(Surface::MossBed, {1, 1, 1});
      Lathe(s, b, {{u - .1, 0}, {u, .05}, {u, .42}, {u - .04, .48}, {u - .30, .48}, {u - .34, .44}, {u - .34, .12}}, 36);
      Disc(g, b.At(0, .13, 0), {0, 1, 0}, u - .34, 36);
      Lathe(s, b, {{.30, .12}, {.22, .2}, {.13, .5}, {.17, .8}, {.52, .92}, {.56, .98}, {.48, .96}, {0, .88}}, 24);
      return;
    }
    Writer s = Of(Surface::Slab, r.Chance(.5) ? Tint{.60f, .56f, .48f} : Tint{.24f, .30f, .27f});
    Bar(s, b, -u + .06, 0, -v + .06, u - .06, .16, v - .06, false, 4);
    Lathe(s, b, {{.16, .16}, {.17, .20}, {.08, .28}, {.09, .34}, {.24, .52}, {u - .03, .74}, {u - .02, .92}, {.20, 1.02}, {.17, 1.08}, {.25, o.h}, {.21, o.h - .015}, {.14, 1.06}}, 26);
  }
  void Frames_() { // turned to the wall
    static const Tint gilt[] = {{.50f, .36f, .14f}, {.18f, .11f, .07f}, {.40f, .26f, .14f}};
    double z = v - .06;
    for (int k = 0; k < 5 && z > -v + .06; ++k) {
      const double h = r.Range(.7, 1) * o.h, e = std::min(u, r.Range(.6, 1) * u), x = r.Range(-(u - e), u - e), tilt = std::min(.14, .2 / h);
      Writer f = Of(k % 2 ? Surface::Gloss : Surface::Wood, gilt[r.Int(3)]), c = Of(Surface::Cloth, {.56f, .49f, .37f}), t = Of(Surface::Timber, {.62f, .50f, .34f});
      const Base q = b.On(x, 0, z - .10).Tip(-tilt * -1);
      for (int i = 0; i < 2; ++i) { Bar(f, q, -e, i ? h - .08 : 0, 0, e, i ? h : .08, .05, false, 0); Bar(f, q, i ? e - .08 : -e, .08, 0, i ? e : -e + .08, h - .08, .05, true, 0); }
      Bar(c, q, -e + .08, .08, .012, e - .08, h - .08, .03, false, 63 & ~(16 | 32));
      Bar(t, q, -e + .08, h * .5 - .025, -.002, e - .08, h * .5 + .025, .012, false, 0);
      Bar(t, q, -.025, .08, -.001, .025, h - .08, .012, true, 0);
      z -= r.Range(.07, .11);
    }
  }
  void Trolley() {
    Writer s = Of(Surface::Metal, kIron, 1.4), w = Of(Surface::Timber, {.56f, .43f, .28f}), k = Of(Surface::CarTrim, {.07f, .07f, .07f});
    Bar(w, b, -u, .20, -v, u, .26, v, false, 0);
    for (double x : {-u + .15, u - .15}) for (double z : {-v + .08, v - .08}) { Tube(k, b.At(x, .09, z - .025), b.At(x, .09, z + .025), .09, .09, 12); Disc(k, b.At(x, .09, z + .025), b.Dir(0, 0, 1), .09, 12); Disc(k, b.At(x, .09, z - .025), b.Dir(0, 0, -1), .09, 12); }
    for (double z : {-v + .05, v - .05}) Tube(s, b.At(-u + .03, .26, z), b.At(-u - .02, 1.0, z), .014, .014, 7);
    Tube(s, b.At(-u - .02, 1.0, -v + .05), b.At(-u - .02, 1.0, v - .05), .014, .014, 7);
  }
  void Tree_() { // bare
    Writer w = Of(Surface::Timber, {.27f, .25f, .21f});
    const std::function<void(V3, V3, double, double, int)> grow = [&](V3 a, V3 d, double l, double thick, int left) {
      const V3 e = Add(a, d, l);
      Tube(w, a, e, thick, thick * .72, left > 2 ? 8 : left > 0 ? 5 : 4);
      if (!left) return;
      const int n = left > 3 ? 3 : 2 + (r.Chance(.35) ? 1 : 0);
      for (int k = 0; k < n; ++k) {
        const double t = k * 2 * kPi / n + r.Range(-.6, .6), s = r.Range(.42, .85);
        const V3 q = Norm(V3{d.x + std::cos(t) * s, d.y * .9 + .16, d.z + std::sin(t) * s});
        grow(e, q, l * r.Range(.60, .80), thick * .62, left - 1);
      }
    };
    grow(b.At(0, -.05, 0), Norm(V3{r.Range(-.08, .08), 1, r.Range(-.08, .08)}), o.h * .30, .10, 5);
  }
  void Make() {
    if (o.kind < Settee) { static const Tint line{.30f, .10f, .09f}; StationThing(out, o, line, &line); return; }
    bool round = false;
    switch (o.kind) {
    case Settee: Settee_(); round = o.w > 2 && o.d > 2; break;
    case Pedestal: Pedestal_(); break;
    case Statue: Statue_(); break;
    case TableCase: TableCase_(); break;
    case TallCase: TallCase_(); break;
    case Chair: Chair_(); break;
    case Easel: Easel_(); break;
    case Rack: Rack_(); break;
    case TallCrate: Crate_(-u, u, -v, v, o.h); break;
    case PlanBoard: Board_(); break;
    case Urn: Urn_(); round = true; break;
    case Radiator: { Stock s(p, o, kOak); s.Radiator(); break; }
    case Steps: Steps_(); break;
    case PaintTable: Paints_(); break;
    case museum::Dolly: Trolley(); break;
    case Frames: Frames_(); break;
    case Tree: Tree_(); out.solid.push_back({o.x, o.z, o.turn, .13, .13, 0, 3}); return;
    default: break;
    }
    parts::Mark(p, kStainShade, {o.x, .003, o.z}, b.Dir(u + .14, 0, 0), b.Dir(0, 0, v + .14), {0, 1, 0}, .42);
    ThingSolid(out, o, round);
  }
};

/** All rooms and ways as the plan has them, small, on a board. */
void Chart(Piece& p, const Level& L, const plan::Prop& o) {
  Base b = Standing(o.x, o.z, o.turn, 0);
  const V3 x = b.Dir(-1, 0, 0), z = b.Dir(0, 0, -1);
  b.x = x; b.z = z; // seen from its front
  const double w = o.w - .26, h = o.h - .80, k = std::min(w, h) / 350;
  const Base q = b.On(0, .55 + (o.h - .64) / 2, .0162);
  Writer way = Of(p, Surface::Plaster, {.50f, .45f, .35f}), room = Of(p, Surface::Plaster, {.34f, .13f, .10f}), shut = Of(p, Surface::Plaster, {.17f, .14f, .11f}), yard = Of(p, Surface::Plaster, {.24f, .33f, .20f}), here = Of(p, Surface::Gloss, {.90f, .74f, .20f});
  for (size_t i = 0; i < L.map.shapes.size(); ++i) {
    const plan::Shape& s = L.map.shapes[i];
    if (s.solid || s.kind == Out) continue;
    const int n = L.roomOf[i];
    Writer& c = s.kind == Yard ? yard : n < 0 ? way : L.rooms[static_cast<size_t>(n)].kind == Shut ? shut : room;
    const double up = n < 0 ? 0 : .0004;
    // a room is drawn a little smaller, so that its walls show
    const P2 m = Mid(s);
    std::vector<V3> v;
    for (P2 e : s.p) { const P2 d = e - m; const P2 a = m + d * (n < 0 ? 1.0 : std::max(.5, 1 - 1.1 / std::max(1.2, plan::Length(d)))); v.push_back(q.At((a.x - kWide / 2) * k, -(a.z - kLong / 2) * k, up)); }
    for (size_t j = 1; j + 1 < v.size(); j += 2) { const V3 e = j + 2 < v.size() ? v[j + 2] : v[j + 1]; const V3 c4[4] = {v[0], v[j], v[j + 1], e}; Face(c, c4, q.z, {0, 0, 1, 0, 1, 1, 0, 1}, {1, 1, 1, 1}); }
  }
  Disc(here, q.At((o.x - kWide / 2) * k, -(o.z - kLong / 2) * k, .001), q.z, .008, 12);
}

// ---------------------------------------------------------------------------------------------------- walls

/** Is there glass in this wall of the yard, about there? */
bool Paned(const Level& L, const plan::Side& s, P2 q) {
  for (const plan::Side& o : L.map.sides) {
    if (o.shape == s.shape || !Glazed(L, o) || std::fabs(Dot(o.a - s.a, s.n)) > .5 || Dot(o.n, s.n) > -.99) continue;
    if (plan::SegmentDistance(q, o.a, o.b) < 1.3) return true;
  }
  return false;
}

void OnTheWall(Piece& p, const Level& L, int side, const plan::Chunk& c) {
  const plan::Plan& m = L.map;
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == Doorway || o.kind == Out) return;
  WallSpace w(m, side);
  if (w.l < .7) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side), 1211));
  const int number = L.roomOf[static_cast<size_t>(s.shape)];
  if (o.kind == Yard) { // windows of rooms that nobody has been in
    if (w.l < 2) return;
    const int n = static_cast<int>(w.l / 3.1);
    for (int f = 0; f < 4; ++f) for (int k = 0; k < n; ++k) {
      const double y = 1.0 + f * 3.0, t = w.l * (k + .5) / n;
      const P2 q = w.Spot(t);
      if (y < 5.2 && ((Glazed(L, s) && Paned(L, s, q)) || plan::Length(q - L.gate) < 2.6)) continue;
      const Base b = w.At(t, y);
      Writer a = Of(p, Surface::LimeWall, {.70f, .72f, .68f}), d = Of(p, Surface::Wood, {.40f, .43f, .38f}), g = Of(p, Surface::Gloss, {.05f, .07f, .07f});
      const bool lit = r.Chance(.13);
      Bar(a, b, -.62, -.10, 0, .62, 0, .12, false, 16);
      if (lit) { Writer e = Of(p, Surface::WindowGlass, {.86f, .62f, .30f}, .5); Bar(e, b, -.5, 0, 0, .5, 1.5, .012, false, 63 & ~32); } else Bar(g, b, -.5, 0, 0, .5, 1.5, .012, false, 63 & ~32);
      for (int i = 0; i < 2; ++i) { Bar(d, b, i ? .47 : -.55, 0, 0, i ? .55 : -.47, 1.5, .05, true, 16); Bar(d, b, -.55, i ? 1.47 : 0, 0, .55, i ? 1.55 : .06, .05, false, 16); }
      Bar(d, b, -.025, .06, 0, .025, 1.47, .04, true, 16);
      Bar(d, b, -.47, .94, 0, .47, .98, .04, false, 16);
    }
    return;
  }
  if (Glazed(L, s)) return;
  const int kind = number >= 0 ? L.rooms[static_cast<size_t>(number)].kind : static_cast<int>(museum::Passage);
  // what a picture has left there, its hooks and its lamp
  for (const Hook& h : L.hooks) {
    if (plan::SegmentDistance(h.at, s.a, s.b) > .02 || Dot(h.n, s.n) < .99) continue;
    const Base b = parts::Hanging(h.at, 0, h.n);
    w.Take(h.at, 1.28, .2, 2.95);
    if (h.mural) continue;
    const Finish f = FinishOf(L, s.shape);
    Writer g = Of(p, Surface::Gloss, kBrass);
    const Tint pale{std::min(1.f, f.mean.r * 1.30f + .09f), std::min(1.f, f.mean.g * 1.30f + .09f), std::min(1.f, f.mean.b * 1.30f + .08f)};
    Writer a = Of(p, f.wall.mid, pale);
    const double u = kPicture.w / 2 + .06, y0 = kPicture.y0 - .06, y1 = kPicture.y1 + .06;
    const V3 c4[4] = {b.At(-u, y0, .003), b.At(u, y0, .003), b.At(u, y1, .003), b.At(-u, y1, .003)};
    Face(a, c4, b.z, {-u, -y0, u, -y0, u, -y1, -u, -y1}, {1, 1, 1, 1});
    for (double x : {-.42, .42}) { Tube(g, b.At(x, y1 - .10, 0), b.At(x, y1 - .10, .035), .006, .006, 6); Tube(g, b.At(x, y1 - .10, .035), b.At(x, y1 - .07, .040), .006, .004, 6); }
    // the lamp: an arm out of the wall, a half round shade along the picture
    const double y = kPicture.y1 + .34;
    Lathe(g, [&] { Base q = b.On(0, y, 0); q.y = b.z; q.z = Cross(q.x, q.y); return q; }(), {{.045, 0}, {.045, .012}, {.012, .018}, {.010, .16}}, 12);
    Tube(g, b.At(0, y, .16), b.At(0, y - .05, .27), .010, .010, 7);
    Tube(g, b.At(-.36, y - .06, .28), b.At(.36, y - .06, .28), .032, .032, 12);
    for (double x : {-.36, .36}) Disc(g, b.At(x, y - .06, .28), b.Dir(x < 0 ? -1 : 1, 0, 0), .032, 12);
    Writer l = Of(p, Surface::ShadeGlass, {.9f, 0, 0});
    const V3 e[4] = {b.At(-.34, y - .094, .262), b.At(.34, y - .094, .262), b.At(.34, y - .088, .296), b.At(-.34, y - .088, .296)};
    const V3 n = Norm(b.Dir(0, -1, .1));
    Face(l, e, n, {0, 0, .6, 0, .6, .04, 0, .04}, {1, 1, 1, 1});
  }
  w.TakeThings(c.props);
  Wear age;
  const bool back = kind == Store || kind == Staff || kind == Start;
  age.damp = back ? .3 : .05; age.cracks = back ? .3 : .08; age.scuffs = back ? .35 : .06; age.strong = back ? .5 : .26;
  AgeWall(p, w, r, age);
  double t = 0;
  bool bottle = false;
  for (int k = std::max(1, static_cast<int>(w.l / (back ? 2.2 : 3.4))); k > 0; --k) {
    if (r.Chance(.3)) continue;
    const int what = r.Int(10);
    if (what == 0 && !bottle) { if (w.Find(r, .32, .85, 1.55, &t)) { bottle = true; Extinguisher(p, w.At(t, 1.15)); } }
    else if (what == 1) { const double vw = r.Range(.4, .8), y = w.high - .75; if (w.Find(r, vw + .06, y - .17, y + .17, &t)) Vent(p, w.At(t, y), vw, .28, back ? Tint{.44f, .45f, .42f} : kBrass); }
    else if (what == 2 && back) { if (w.Find(r, .36, 1.25, 1.75, &t)) { const double a = r.Range(-.05, .05); Leaflet(p, w.At(t, 1.5, .004).Roll(a), r.Chance(.5) ? kSheetPlan : kSheetNote, 0, {.82f, .78f, .66f}); } }
    else if (what == 3) { if (w.Find(r, .16, 1.3, 1.7, &t, .3)) { // it keeps watch over how damp it is
      const Base b = w.At(t, 1.5);
      Writer g = Of(p, Surface::Gloss, kBrass), f = Of(p, Surface::Plaster, {.80f, .78f, .68f}), i = Of(p, Surface::Gloss, {.05f, .05f, .05f});
      Lathe(g, [&] { Base q = b; q.y = b.z; q.z = Cross(q.x, q.y); return q; }(), {{.075, 0}, {.075, .03}, {.062, .034}, {.062, .024}}, 22);
      Disc(f, b.At(0, 0, .024), b.z, .063, 22);
      Bar(i, b.On(0, 0, .025).Roll(r.Range(-1, 1)), -.002, -.01, 0, .002, .052, .003, true, 16);
    } }
    else if (what == 4 && back) { if (w.Find(r, .5, 1.8, 2.3, &t, .3)) WallClock(p, w.At(t, 2.05), .17, {.20f, .15f, .10f}, r); }
    else if (what == 5 && !back && kind != museum::Passage && w.l > 4) { const double cw = r.Range(1.3, 2.2), ch = std::min(3.0, w.high - .7); if (w.Find(r, cw, .1, ch, &t, .5)) Curtains(p, w.Foot(t, .02), cw, ch, {.30f, .07f, .07f}, kBrass, 0); }
    else if (what == 6 && kind == museum::Passage) { if (w.Find(r, .5, 1.75, 2.45, &t, .4)) { // an arm with two candles that were never lit
      const Base b = w.At(t, 1.98);
      Writer g = Of(p, Surface::Gloss, kBrass), wax = Of(p, Surface::Plaster, {.84f, .80f, .68f});
      Bar(g, b, -.04, -.14, 0, .04, .12, .014, true, 16);
      for (double e : {-1.0, 1.0}) { Tube(g, b.At(0, -.04, .01), b.At(e * .09, -.07, .08), .008, .007, 6); Tube(g, b.At(e * .09, -.07, .08), b.At(e * .13, .0, .10), .007, .007, 6); Lathe(g, b.On(e * .13, 0, .10), {{.0, 0}, {.032, .006}, {.034, .014}, {.014, .016}}, 12); Tube(wax, b.At(e * .13, .014, .10), b.At(e * .13, .15, .10), .011, .010, 8); Disc(wax, b.At(e * .13, .15, .10), {0, 1, 0}, .010, 8); }
    } }
    else if (what == 7 && !back && kind != museum::Passage) { if (w.Find(r, .5, .1, .9, &t, .2)) { const double vw = .44; Vent(p, w.At(t, .17), vw, .16, {.30f, .20f, .11f}); } }
    else if (what == 8 && back) { if (w.Find(r, .9, 1.1, 1.9, &t)) NoticeBoard(p, w.At(t, 1.5), .8, .6, {.42f, .30f, .18f}, {.46f, .33f, .19f}, r, {kSheetNotice, kSheetNote, kSheetPlan, kSheetHours}); }
  }
}

/** What goes round an opening, on the wall over it. */
void Trim(Piece& p, const Level& L, const plan::Side& s) {
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
  const double l = plan::Length(s.b - s.a), h = s.y0;
  if (o.kind == Doorway || l < .8 || h > 4) return;
  const int n = L.roomOf[static_cast<size_t>(s.shape)];
  const int kind = n < 0 ? static_cast<int>(museum::Passage) : L.rooms[static_cast<size_t>(n)].kind;
  const bool stone = kind == Hall || kind == museum::Round || kind == Casts, plain = kind == Store || kind == Staff || kind == Start || o.kind == Yard || o.kind == Out;
  const Base b = parts::Hanging((s.a + s.b) * .5, 0, s.n);
  Writer w = Of(p, stone ? Surface::Slab : Surface::Wood, stone ? Tint{.66f, .62f, .53f} : plain ? Tint{.42f, .40f, .33f} : kOak);
  const double u = l / 2, t = plain ? .08 : .14;
  for (double e : {-1.0, 1.0}) {
    const double x0 = e < 0 ? -u - t : u, x1 = x0 + t;
    Bar(w, b, x0, 0, 0, x1, h, plain ? .02 : .035, true, 4 | 8 | 16);
    if (!plain) { Bar(w, b, x0 - .012, 0, 0, x1 + .012, .32, .05, true, 4 | 16); Bar(w, b, x0 + .03, .34, .035, x1 - .03, h - .02, .048, true, 16 | 4 | 8); }
  }
  Bar(w, b, -u - t, h, 0, u + t, h + t, plain ? .02 : .035, false, 16);
  if (!plain && s.y1 - h > .42) { Bar(w, b, -u - t - .02, h + t, 0, u + t + .02, h + t + .05, .055, false, 16); Bar(w, b, -u - t - .06, h + t + .05, 0, u + t + .06, h + t + .09, .09, false, 16); }
}

/** A wall of panes: only what holds them. */
void PaneWall(ChunkBuild& out, const Level& L, plan::Side s, double high, bool inside) {
  Piece& p = out.main;
  if (!inside) { // from the yard there is glass only where a gallery lies behind it
    const P2 d = plan::Unit(s.b - s.a);
    double lo = 1e9, hi = -1e9;
    for (const plan::Side& o : L.map.sides) {
      if (o.shape == s.shape || !Glazed(L, o) || std::fabs(Dot(o.a - s.a, s.n)) > .5 || Dot(o.n, s.n) > -.99) continue;
      for (P2 q : {o.a, o.b}) { lo = std::min(lo, Dot(q - s.a, d)); hi = std::max(hi, Dot(q - s.a, d)); }
    }
    const double all = plan::Length(s.b - s.a);
    lo = std::max(0.0, lo); hi = std::min(all, hi);
    if (lo > hi) return;
    for (int e = 0; e < 2; ++e) {
      const double x0 = e ? hi : 0, x1 = e ? all : lo;
      if (x1 - x0 < .02) continue;
      const Base b = parts::Hanging(s.a + d * ((x0 + x1) / 2), 0, s.n);
      Writer a = Of(p, Surface::LimeWall, {.66f, .70f, .66f}), g = Of(p, Surface::LimeWall, {.42f, .48f, .44f});
      Bar(g, b, -(x1 - x0) / 2, 0, -.05, (x1 - x0) / 2, .8, .012, false, 4);
      Bar(a, b, -(x1 - x0) / 2, .8, -.05, (x1 - x0) / 2, HighOf(Glass) - .45, 0, false, 4 | 8);
    }
    // what is over the glass goes all the way
    const P2 a0 = s.a;
    Writer a = Of(p, Surface::LimeWall, {.66f, .70f, .66f});
    Bar(a, parts::Hanging((s.a + s.b) * .5, 0, s.n), -all / 2, HighOf(Glass) - .45, -.05, all / 2, high, 0, false, 1 | 2 | 8);
    s.a = a0 + d * lo;
    s.b = a0 + d * hi;
  }
  const double l = plan::Length(s.b - s.a);
  if (l < .02) return;
  const Base b = parts::Hanging((s.a + s.b) * .5, 0, s.n);
  Writer w = Of(p, Surface::Wood, inside ? Tint{.20f, .22f, .19f} : Tint{.34f, .38f, .33f}), a = Of(p, Surface::Plaster, kIvory);
  const double sill = .12, head = HighOf(Glass) - .45;
  Bar(w, b, -l / 2, 0, -.05, l / 2, sill, .03, false, 1 | 2 | 4);
  if (inside) Bar(a, b, -l / 2, head, -.05, l / 2, high, 0, false, 1 | 2 | 8);
  Bar(w, b, -l / 2, head - .09, -.08, l / 2, head, .03, false, 1 | 2);
  const int n = std::max(1, static_cast<int>(std::lround(l / 1.5)));
  for (int k = 0; k <= n; ++k) { const double x = -l / 2 + l * k / n, e = k % 3 ? .028 : .055; Bar(w, b, std::max(-l / 2, x - e), sill, -.08, std::min(l / 2, x + e), head - .09, .03, true, 4 | 8); }
  for (double y : {1.0, 2.7}) Bar(w, b, -l / 2, y - .022, -.06, l / 2, y + .022, .01, false, 1 | 2);
  Glazing(p, b, -l / 2, sill, l / 2, head - .09, -.025, false); // the other side of it is another wall's
}

/** Where one came out: the belt goes no farther. */
void BeltEnd(ChunkBuild& out, const Level& L) {
  Piece& p = out.main;
  const Base b = [&] { Base q = Standing(L.start.at.x, L.start.at.z, L.start.turn); return q; }();
  const double u0 = -8.5, u1 = kBeltEnd;
  Writer s = Of(p, Surface::Metal, {.50f, .51f, .50f}), r = Of(p, Surface::CarTrim, {.075f, .072f, .07f}), d = Of(p, Surface::HoleDark, {1, 1, 1}), y = Of(p, Surface::Metal, {.62f, .48f, .16f});
  for (double e : {-1.0, 1.0}) { Bar(s, b, u0, .10, e > 0 ? .55 : -.63, u1 + .06, .56, e > 0 ? .63 : -.55, false, 0); for (double x : {-7.6, u1 - .3}) Bar(s, b, x - .04, 0, e * .59 - .03, x + .04, .12, e * .59 + .03, false, 4 | 8); }
  Bar(r, b, u0, .44, -.55, u1, .50, .55, false, 0);
  Tube(r, b.At(u1, .44, -.55), b.At(u1, .44, .55), .06, .06, 12);
  Bar(s, b, u1 + .055, .10, -.55, u1 + .08, .40, .55, false, 0);
  for (double x = u0 + .5; x < u1 - .2; x += .62) Bar(r, b, x, .50, -.54, x + .03, .506, .54, false, 4);
  // the opening
  const V3 c[4] = {b.At(u0 + .012, .50, -.72), b.At(u0 + .012, .50, .72), b.At(u0 + .012, 1.42, .72), b.At(u0 + .012, 1.42, -.72)};
  Face(d, c, b.x, {0, 0, 1, 0, 1, 1, 0, 1}, {1, 1, 1, 1});
  for (double e : {-1.0, 1.0}) Bar(y, b, u0, .36, e > 0 ? .72 : -.80, u0 + .06, 1.50, e > 0 ? .80 : -.72, true, 1);
  Bar(y, b, u0, 1.42, -.72, u0 + .06, 1.50, .72, false, 1);
  for (int k = 0; k < 10; ++k) { const double z = -.70 + k * .14, a = .03 + .05 * Hash01(k, 3, 1231); const V3 q[4] = {b.At(u0 + .03, 1.42, z), b.At(u0 + .03, 1.42, z + .132), b.At(u0 + .03 + a, .52, z + .132), b.At(u0 + .03 + a, .52, z)}; Face(r, q, b.x, {0, 0, .13, 0, .13, .9, 0, .9}, {.9f, .9f, .9f, .9f}); }
  out.solid.push_back({b.At((u0 + u1) / 2, 0, 0).x, b.At((u0 + u1) / 2, 0, 0).z, L.start.turn, (u1 - u0) / 2 + .06, .63, 0, .5});
}

/** What is over the yard: a sky without anything in it. */
void Overcast(Piece& p, const Level& L) {
  Writer w = Of(p, Surface::WindowGlass, {1, 1, 1});
  const double y = HighOf(Yard) + .02;
  constexpr int n = 6;
  const double u = L.yardU + .6, v = L.yardV + .6;
  for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
    V3 c[4];
    float k[4] = {};
    for (int q = 0; q < 4; ++q) {
      const int a = i + (q == 1 || q == 2), e = j + (q > 1);
      const P2 at = L.yard.At(-u + 2 * u * a / n, -v + 2 * v * e / n);
      c[q] = {at.x, y, at.z};
      k[q] = static_cast<float>(.86 + .14 * Hash01(a, e, 1232));
    }
    Face(w, c, {0, -1, 0}, {.5f, .5f, .5f, .5f, .5f, .5f, .5f, .5f}, k);
  }
}

void LampPiece(Piece& p, const Level& L, const plan::Lamp& l) {
  const int in = L.map.FloorAt({l.x, l.z});
  const double top = in < 0 ? l.y + .4 : L.map.shapes[static_cast<size_t>(in)].height;
  const Base b = Standing(l.x, l.z, l.turn);
  const float on = l.power > 0 ? static_cast<float>(std::min(1.0, .42 + .30 * l.power)) : .05f;
  Writer s = Of(p, Surface::ShadeGlass, {on, 0, 0}), g = Of(p, Surface::Gloss, kBrass);
  if (l.style == 1) { // a pane of the ceiling
    Writer f = Of(p, Surface::Wood, {.62f, .58f, .48f});
    const double a = .95, y = top;
    for (int e = 0; e < 2; ++e) { Bar(f, b, -a - .09, y - .06, e ? a : -a - .09, a + .09, y, e ? a + .09 : -a, false, 8); Bar(f, b, e ? a : -a - .09, y - .06, -a, e ? a + .09 : -a, y, a, false, 8); }
    for (double x : {-a / 3, a / 3}) { Bar(f, b, x - .018, y - .04, -a, x + .018, y, a, false, 8); Bar(f, b, -a, y - .04, x - .018, a, y, x + .018, false, 8); }
    const V3 q[4] = {b.At(-a, y - .012, -a), b.At(a, y - .012, -a), b.At(a, y - .012, a), b.At(-a, y - .012, a)};
    Face(s, q, {0, -1, 0}, {0, 0, 1.9, 0, 1.9, 1.9, 0, 1.9}, {1, 1, 1, 1});
  } else if (l.style == 2) { // a bulb under tin
    Writer t = Of(p, Surface::Metal, {.30f, .36f, .31f}), k = Of(p, Surface::CarTrim, {.05f, .05f, .05f});
    Tube(k, b.At(0, l.y + .16, 0), b.At(0, top, 0), .005, .005, 5);
    Lathe(t, b.On(0, l.y - .02, 0), {{.21, 0}, {.20, .02}, {.05, .13}, {.035, .19}, {0, .19}}, 20);
    Lathe(t, b.On(0, l.y - .02, 0), {{.045, .125}, {.195, .018}, {.21, 0}}, 20);
    Ball(s, b.At(0, l.y - .02, 0), .042, 10, 7);
  } else if (l.style == 3) { // a lantern
    Writer k = Of(p, Surface::Metal, kIron);
    Bar(k, b, -.015, .02, -.42, .015, .05, 0, false, 0);
    for (double x : {-.10, .10}) for (double z : {-.10, .10}) Bar(k, b, x - .008, l.y - .18, z - .008, x + .008, l.y + .16, z + .008, true, 0);
    Lathe(k, b.On(0, l.y + .16, 0), {{.17, 0}, {.16, .02}, {.04, .10}, {.02, .16}, {0, .18}}, 4);
    Bar(k, b, -.11, l.y - .20, -.11, .11, l.y - .18, .11, false, 0);
    Bar(s, b, -.085, l.y - .17, -.085, .085, l.y + .15, .085, true, 0);
  } else { // a bowl of milk glass on a rod
    Tube(g, b.At(0, l.y + .16, 0), b.At(0, top, 0), .011, .011, 8);
    Lathe(g, b.On(0, top - .05, 0), {{.02, 0}, {.07, .03}, {.08, .05}}, 16);
    Lathe(g, b.On(0, l.y + .07, 0), {{.10, .0}, {.105, .02}, {.05, .06}, {.018, .10}}, 18);
    Lathe(s, b.On(0, l.y, 0), {{0, -.15}, {.08, -.142}, {.15, -.105}, {.19, -.045}, {.19, .02}, {.15, .06}, {.10, .075}}, 22);
  }
}

} // namespace

ChunkBuild BuildMuseumChunk(const Level& L, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  const plan::Plan& m = L.map;
  const plan::Chunk& c = m.chunks[static_cast<size_t>(chunk)];
  for (int k : c.shapes) {
    const plan::Shape& s = m.shapes[static_cast<size_t>(k)];
    if (s.solid) continue;
    const Finish f = FinishOf(L, k);
    double turn = L.yard.turn;
    if (s.p.size() == 4) { P2 e = s.p[1] - s.p[0]; if (plan::Length(s.p[3] - s.p[0]) > plan::Length(e)) e = s.p[3] - s.p[0]; turn = std::atan2(e.z, e.x); }
    if (s.kind == Yard) { // nothing over it
      Coat over = f.over;
      const std::vector<plan::Poly> all{plan::Oblong(L.yard.at, 90, 90, L.yard.turn)};
      LayFlat(out.main, m, k, false, f.floor, over, turn, &all, 0);
      continue;
    }
    LayFlat(out.main, m, k, false, f.floor, f.over, turn, nullptr, 0);
    if (s.kind == Doorway || s.kind == Out) continue;
    const int n = L.roomOf[static_cast<size_t>(k)];
    const int kind = n < 0 ? static_cast<int>(museum::Passage) : L.rooms[static_cast<size_t>(n)].kind;
    const bool back = kind == Store || kind == Staff || kind == Start || (L.shut.size() > 1 && n == L.shut[1]);
    if (kind == Hall) Beams(out.main, s, {.66f, .62f, .52f});
    AgeFloor(out.main, m, k, back ? 12 : 40, back ? .5 : .28);
    AgeCeiling(out.main, m, k, back ? 24 : 46, back ? .5 : .32);
    Litter(out.main, m, k, back ? 16 : 90, {kSheetNote, kSheetCrumpled, kSheetPlan, kSheetTag, kSheetCard}, 1222);
  }
  for (int k : c.sides) {
    const plan::Side& s = m.sides[static_cast<size_t>(k)];
    const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
    if (Glazed(L, s)) { PaneWall(out, L, s, o.height, o.kind != Yard); WallSolid(out, m, s); if (o.kind == Yard) OnTheWall(out.main, L, k, c); continue; }
    DressWall(out, m, k, FinishOf(L, s.shape).wall, {}, false);
    if (s.y0 > 0) Trim(out.main, L, s); else OnTheWall(out.main, L, k, c);
  }
  for (int k : c.props) {
    const plan::Prop& o = m.props[static_cast<size_t>(k)];
    const int in = m.TopAt({o.x, o.z}), n = in < 0 ? -1 : L.roomOf[static_cast<size_t>(in)];
    Maker a(out, o, n < 0 ? static_cast<int>(museum::Passage) : L.rooms[static_cast<size_t>(n)].kind);
    a.Make();
    if (a.plate) Chart(out.main, L, o);
  }
  for (int k : c.lamps) LampPiece(out.main, L, m.lamps[static_cast<size_t>(k)]);
  const int first = m.FloorAt(L.start.at);
  if (first >= 0 && m.ChunkOf(first) == chunk) BeltEnd(out, L);
  if (m.FloorAt(L.yard.at) >= 0 && m.ChunkOf(m.FloorAt(L.yard.at)) == chunk) Overcast(out.main, L);
  // a runner along some of the ways
  for (size_t k = 0; k < L.ways.size(); ++k) {
    const Walk& w = L.ways[k];
    if (Hash01(w.a.x, w.a.z, 1204) > .45) continue;
    const double l = plan::Length(w.b - w.a), half = std::min(.75, w.w / 2 - .5);
    if (half < .4) continue;
    const P2 e = plan::Unit(w.b - w.a), a = plan::Left(e);
    static const Tint pile[] = {{1.f, .42f, .34f}, {.62f, .80f, .62f}, {.62f, .70f, 1.f}};
    Writer q = Of(out.main, Surface::WovenCarpet, pile[k % 3]), g = Of(out.main, Surface::WovenCarpet, {1.f, .80f, .42f});
    const int n = std::max(1, static_cast<int>(l));
    const auto on = [&](double t) { for (double v : {-1.0, 1.0}) { const int s = m.FloorAt(w.a + e * t + a * (v * (half + .05))); if (s < 0 || m.shapes[static_cast<size_t>(s)].kind != museum::Passage) return false; } return true; };
    for (int i = 0; i < n; ++i) {
      const double t0 = l * i / n, t1 = l * (i + 1) / n;
      const P2 mid = w.a + e * ((t0 + t1) / 2);
      if (mid.x < c.x0 || mid.x >= c.x1 || mid.z < c.z0 || mid.z >= c.z1 || !on(t0) || !on(t1)) continue;
      const int s = m.FloorAt(mid);
      if (s < 0 || m.ChunkOf(s) != chunk) continue;
      const double y = .006 + .0006 * w.lies;
      const auto lay = [&](Writer& z, double v0, double v1, double up) { const P2 c4[4] = {w.a + e * t0 + a * v0, w.a + e * t1 + a * v0, w.a + e * t1 + a * v1, w.a + e * t0 + a * v1}; const V3 v[4] = {{c4[0].x, up, c4[0].z}, {c4[1].x, up, c4[1].z}, {c4[2].x, up, c4[2].z}, {c4[3].x, up, c4[3].z}}; Face(z, v, {0, 1, 0}, {t0, v0, t1, v0, t1, v1, t0, v1}, {1, 1, 1, 1}); };
      lay(q, -half, half, y);
      for (double v : {-half + .05, half - .09}) lay(g, v, v + .04, y + .0003);
    }
  }
  return out;
}

Outlook::Outlook(const Level& level) : L(level), panes_(level.map.chunks.size(), 0) {
  for (const plan::Side& s : L.map.sides) if (Glazed(L, s)) panes_[static_cast<size_t>(L.map.ChunkOf(s.shape))] = 1;
  for (double u : {-.9, 0.0, .9}) for (double v : {-.9, 0.0, .9}) { const std::vector<int> a = L.map.Around(L.yard.At(L.yardU * u, L.yardV * v), 12, 60); beyond_.insert(beyond_.end(), a.begin(), a.end()); }
  for (const plan::Side& s : L.map.sides) { // and what lies right behind the glass
    if (!Glazed(L, s)) continue;
    const P2 q = (s.a + s.b) * .5 - s.n * -1.0;
    const std::vector<int> a = L.map.Around(q, 9, 26);
    beyond_.insert(beyond_.end(), a.begin(), a.end());
  }
  std::sort(beyond_.begin(), beyond_.end());
  beyond_.erase(std::unique(beyond_.begin(), beyond_.end()), beyond_.end());
}
std::vector<int> Outlook::From(P2 q, double near, double far, bool* yard) const {
  std::vector<int> a = L.map.Around(q, near, far);
  bool any = false;
  for (int k : a) any = any || panes_[static_cast<size_t>(k)];
  if (yard) *yard = any;
  if (!any) return a;
  a.insert(a.end(), beyond_.begin(), beyond_.end());
  std::sort(a.begin(), a.end());
  a.erase(std::unique(a.begin(), a.end()), a.end());
  return a;
}

int WallsSeen(const Level& L, int room) {
  if (room < 0 || room >= static_cast<int>(L.rooms.size())) return kWallsSeen - 1;
  const Room& o = L.rooms[static_cast<size_t>(room)];
  return o.kind == Store || o.kind == Staff || o.kind == Start || o.kind == Glass ? kWallsSeen - 1 : o.tone % kTones;
}
glow::V3 WallColour(int which) {
  const Tint t = which >= 0 && which < kTones ? kDamasks[which] : Tint{.72f, .69f, .59f};
  return {t.r, t.g, t.b};
}
bool MuseumWood(const Level& L, int shape) {
  if (shape < 0) return false;
  const Surface s = FinishOf(L, shape).floor.s;
  return s == Surface::Parquet || s == Surface::Timber;
}

// ---------------------------------------------------------------------------------------------------- light

void MuseumLight(const Level& L, glow::Field& out) {
  constexpr double kCandela = 500;
  const glow::V3 warm{1.0, .86, .64}, bare{1.0, .90, .72}, day{.80, .92, 1.0};
  const plan::Plan& m = L.map;
  out.sky = day * 34.0;
  std::vector<Finish> of(m.shapes.size());
  for (size_t k = 0; k < m.shapes.size(); ++k) if (!m.shapes[k].solid) of[k] = FinishOf(L, static_cast<int>(k));
  const auto mean = [](Tint t) { return glow::V3{t.r * .62 + .03, t.g * .60 + .03, t.b * .55 + .03}; };
  const glow::Walls walls(m);
  for (size_t side = 0; side < m.sides.size(); ++side) {
    const plan::Side& w = m.sides[side];
    const plan::Shape& o = m.shapes[static_cast<size_t>(w.shape)];
    const glow::V3 t = mean(of[static_cast<size_t>(w.shape)].mean);
    const plan::Poly wall = walls.Of(side);
    if (Glazed(L, w)) {
      const double head = HighOf(Glass) - .45, l = plan::Length(w.b - w.a);
      out.Add(wall, -.1, .12, t);
      out.Add(wall, head, o.height + .1, t);
      if (o.kind != Glass || l < .5) continue;
      const int n = std::max(1, static_cast<int>(std::lround(l / 3.2)));
      for (int k = 0; k < n; ++k) { // the day that comes in
        const P2 q = w.a + (w.b - w.a) * ((k + .5) / n) + w.n * .12, e = plan::Unit(w.b - w.a) * std::min(1.2, l / n * .35);
        glow::Source z;
        z.at = {q.x, 2.3, q.z};
        z.along = {e.x, 0, e.z};
        z.over = {0, std::min(2.1, head - 2.4), 0};
        z.power = day * (170 * l / n / 3.2);
        z.face = {w.n.x, 0, w.n.z};
        z.round = .1;
        z.reach = 13;
        out.lamps.push_back(z);
      }
      continue;
    }
    out.Add(wall, w.y0 > 0 ? w.y0 : -.1, w.y1 + .1, t);
  }
  const auto flat = [](const Coat& c) {
    const glow::V3 t = c.s == Surface::Parquet ? glow::V3{.42, .27, .14} : c.s == Surface::MossBed ? glow::V3{.18, .20, .06} : c.s == Surface::Timber || c.s == Surface::Wood ? glow::V3{.36, .28, .19} : c.s == Surface::ConcreteFloor ? glow::V3{.26, .25, .23} : glow::V3{.6, .58, .53};
    return glow::V3{t.x * c.t.r, t.y * c.t.g, t.z * c.t.b};
  };
  for (size_t k = 0; k < m.shapes.size(); ++k) {
    const plan::Shape& o = m.shapes[k];
    if (o.solid) continue;
    for (const plan::Poly& q : m.Showing(static_cast<int>(k))) { if (o.kind != Yard) out.Add(q, o.height, o.height + .1, flat(of[k].over)); out.Add(q, -.1, 0, flat(of[k].floor)); }
  }
  for (const plan::Prop& o : m.props) {
    const bool open = o.kind == Easel || o.kind == Steps || o.kind == Tree || o.kind == museum::Dolly || o.kind == Chair || o.kind == PlanBoard;
    if (open) continue;
    const glow::V3 wood{.20, .14, .09};
    const auto box = [&](double w, double d, double y0, double y1, glow::V3 t, double back = 0) { out.Add({o.x - std::sin(o.turn) * back, o.z + std::cos(o.turn) * back, o.turn, w / 2, d / 2, y0, y1}, t, true); };
    if (o.kind == Statue) { // the block it stands on, and the inside of what stands on it: a box round that would shade its own folds
      const double foot = o.h > 2.8 ? .75 : .42, k = (o.h - foot) / 1.9;
      box(o.w * .86, o.d * .86, 0, foot - .02, {.40, .38, .34});
      box(.24 * k, .20 * k, foot, foot + 1.0 * k, {.5, .48, .43}); box(.17 * k, .13 * k, foot + 1.0 * k, foot + 1.7 * k, {.5, .48, .43});
      continue;
    }
    if (o.kind == TallCase) { box(o.w * .92, o.d * .92, 0, .48, wood); box(o.w * .96, o.d * .96, o.h - .13, o.h - .01, wood); box(o.w, .02, .5, o.h - .14, wood, o.d / 2 - .012); continue; }
    if (o.kind == TableCase) { box(o.w * .94, o.d * .94, .69, .79, wood); continue; }
    const bool round = o.kind == Urn || o.kind == museum::Column || (o.kind == Settee && o.w > 2 && o.d > 2);
    const double thin = round ? .34 : o.kind == Pedestal ? .40 : .44;
    const double legs = o.kind == Settee && !round ? .4 : o.kind == PaintTable || o.kind == metro::Table ? .84 : o.kind == metro::Bench ? .7 : 0; // light goes by under it
    out.Add({o.x, o.z, o.turn, o.w * thin, o.d * thin, o.h * legs, o.h * (o.kind == Pedestal ? .64 : round && o.kind != museum::Column ? .44 : .94)}, wood, true);
  }
  for (const plan::Lamp& l : m.lamps) {
    if (l.power <= 0) continue;
    glow::Source q;
    q.at = {l.x, l.y - (l.style == 1 ? .1 : .16), l.z};
    if (l.style == 1) q.along = {std::cos(l.turn) * .8, 0, std::sin(l.turn) * .8};
    q.wide = l.style == 3 ? .08 : .16;
    q.power = (l.style == 2 ? bare : l.style == 1 ? glow::V3{1.0, .92, .76} : warm) * (kCandela * l.power * (l.style == 3 ? .5 : 1));
    q.round = l.style == 1 ? .2 : .6;
    if (l.style == 3) q.face = {};
    q.reach = l.style == 1 ? 12 : 9.5;
    out.lamps.push_back(q);
  }
  for (const Hook& h : L.hooks) if (!h.mural) { // over every picture
    glow::Source q;
    const P2 e = h.at + h.n * .30, a = plan::Left(h.n) * .3;
    q.at = {e.x, kPicture.y1 + .24, e.z};
    q.along = {a.x, 0, a.z};
    const V3 f = Norm(V3{-h.n.x * .62, -.78, -h.n.z * .62});
    q.face = {f.x, f.y, f.z};
    q.power = warm * 34.0;
    q.round = .06;
    q.reach = 4;
    out.lamps.push_back(q);
  }
  for (double u = -L.yardU + 3; u < L.yardU; u += 6) for (double v = -L.yardV + 3; v < L.yardV; v += 6) { // the day over the yard
    glow::Source q;
    const P2 at = L.yard.At(u, v);
    q.at = {at.x, HighOf(Yard) + .5, at.z};
    q.power = day * 1500.0;
    q.wide = 2;
    q.round = .35;
    q.reach = 24;
    out.lamps.push_back(q);
  }
  out.Finish();
}

} // namespace mesh
} // namespace yr
