#include "Mesh/YRCourtMesh.h"

#include "YRCourtSet.h"
#include "YRCloth.h"
#include "YRPlants.h"

namespace yr {
namespace mesh {

using namespace parts;
using namespace scenes;
using court::Bay;
using court::Level;
using court::Pane;
using court::Scene;
using court::Thing;
using plan::P2;
using plan::Poly;

namespace {

// ------------------------------------------------------------------ colours
constexpr Tint kLime{.80f, .82f, .79f}, kStone{.70f, .69f, .64f}, kFrame{.20f, .25f, .22f}, kIron{.10f, .11f, .11f}, kMossy{.62f, .74f, .46f};
constexpr Tint kBlade{.66f, .74f, .50f}, kWeed{.68f, .78f, .56f}, kFern{.74f, .84f, .60f}, kIvy{.74f, .87f, .62f};

/** How a part of the building is fitted out. */
struct Decor {
  Surface low, mid, floor;
  Tint lowT, midT, floorT, wood, cloth;
  double band, skirt, rail;
};
const Decor& DecorOf(int look) {
  static const Decor all[] = {
      {Surface::Plaster, Surface::Plaster, Surface::Parquet, {.40f, .50f, .44f}, {.78f, .79f, .72f}, {.56f, .42f, .29f}, {.30f, .22f, .15f}, {.34f, .44f, .38f}, 1.05, .12, .05},
      {Surface::BellPaper, Surface::BellPaper, Surface::WovenCarpet, {.70f, .69f, .56f}, {.70f, .69f, .56f}, {.38f, .30f, .24f}, {.26f, .17f, .11f}, {.46f, .30f, .26f}, .5, .14, 0},
      {Surface::Tile, Surface::Plaster, Surface::FloorTile, {.66f, .76f, .70f}, {.80f, .82f, .78f}, {.74f, .76f, .74f}, {.42f, .46f, .42f}, {.40f, .48f, .50f}, 1.2, 0, 0},
      {Surface::PeelPaint, Surface::PeelPaint, Surface::ConcreteFloor, {.52f, .62f, .56f}, {.52f, .62f, .56f}, {.80f, .78f, .74f}, {.34f, .36f, .32f}, {.42f, .42f, .34f}, .5, 0, 0},
      {Surface::Panelling, Surface::Plaster, Surface::Parquet, {.44f, .38f, .30f}, {.76f, .70f, .58f}, {.48f, .33f, .22f}, {.28f, .19f, .12f}, {.52f, .44f, .28f}, .95, 0, .045},
      {Surface::LimeWall, Surface::LimeWall, Surface::Paving, {.78f, .78f, .74f}, {.78f, .78f, .74f}, {.72f, .70f, .66f}, {.40f, .38f, .33f}, {.44f, .46f, .42f}, .5, 0, 0}};
  return all[look % 6];
}
/** Rooms mostly go with what lies round them. */
int LookOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const int look = s.zone >= 0 ? L.zones[static_cast<size_t>(s.zone)].look : 0;
  if (s.kind != court::Cell && s.kind != court::Odd && s.kind != court::Front) return look;
  const double at = Hash01(s.p[0].x, s.p[0].z, 81);
  return at < .30 ? static_cast<int>(Hash01(s.p[0].z, s.p[0].x, 82) * 6) : look;
}
Tint Near(Tint t, double by) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * by)); }; return {c(t.r), c(t.g), c(t.b)}; }

struct Finish { Coat floor, ceiling; WallLook wall; };
Finish FinishOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const Decor& d = DecorOf(LookOf(L, shape));
  Finish f;
  f.floor = {d.floor, d.floorT, d.floor == Surface::ConcreteFloor || d.floor == Surface::Paving ? .18f : 1.0f};
  f.ceiling = {Surface::Plaster, {.60f, .61f, .57f}};
  f.wall.low = d.low;
  f.wall.mid = d.mid;
  f.wall.lowT = d.lowT;
  f.wall.midT = d.midT;
  f.wall.band = d.band;
  f.wall.skirt = d.skirt;
  f.wall.rail = d.rail;
  f.wall.trim = d.wood;
  f.wall.top = {.74f, .75f, .70f};
  switch (s.kind) {
    case court::Yard: case court::Stone:
      f.floor = s.kind == court::Yard ? Coat{Surface::MossBed, {.80f, .84f, .70f}} : Coat{Surface::Paving, {.92f, .90f, .82f}, .10f};
      f.ceiling = {Surface::Plaster, {.16f, .17f, .16f}};
      f.wall = WallLook{};
      f.wall.courses = {{.42, Surface::LimeWall, Near(kLime, .72)}, {court::kYardHigh, Surface::LimeWall, kLime}};
      break;
    case court::Sill:
      f.floor = {Surface::LimeWall, kStone};
      f.ceiling = {Surface::LimeWall, Near(kLime, .86)};
      f.wall = WallLook{};
      f.wall.courses = {{court::kHead, Surface::LimeWall, Near(kLime, .92)}};
      f.wall.foot = court::kSillHigh;
      break;
    case court::Gate:
      f.floor = {Surface::Paving, {.92f, .90f, .82f}, .10f};
      f.wall = WallLook{};
      f.wall.courses = {{9, Surface::LimeWall, Near(kLime, .90)}};
      break;
    case court::Doorway: f.wall.skirt = f.wall.rail = 0; break;
    case court::Folded: // all of them alike
      f.floor = {Surface::Parquet, {.56f, .42f, .29f}};
      f.wall.low = f.wall.mid = Surface::Plaster;
      f.wall.lowT = {.40f, .50f, .44f};
      f.wall.midT = {.78f, .79f, .72f};
      f.wall.band = 1.05;
      f.wall.skirt = f.wall.rail = 0;
      break;
    default: break;
  }
  return f;
}

// ------------------------------------------------------------------ windows
/** Cloth that hangs in folds from y1 to y0, seen from in front; `back` as well. `glow`: a light stands behind it. `far`: how many storeys up it hangs. */
void Hang(Writer w, const Base& b, double x0, double x1, double y0, double y1, int folds, double deep, double phase, float glow, bool back, int far = 0) {
  Pleats g;
  g.folds = folds;
  g.deep = deep;
  g.look = static_cast<uint32_t>(std::lround(std::abs(phase) * 1e6)) + static_cast<uint32_t>(folds);
  g.both = back;
  g.points = far ? far > 1 ? 6 : 8 : 10;
  g.rows = far ? far > 1 ? 2 : 4 : 6;
  g.glow = glow;
  Folds(w, b, x0, x1, y0, y1, g);
}
Tint CurtainOf(uint32_t look) {
  static const Tint all[] = {{.55f, .67f, .56f}, {.60f, .70f, .58f}, {.50f, .63f, .57f}, {.62f, .68f, .53f}, {.56f, .65f, .60f}, {.53f, .69f, .54f}, {.68f, .59f, .51f}, {.71f, .71f, .63f}};
  const uint32_t k = look % 23;
  return all[k < 21 ? k % 6 : k - 15];
}
/** A window's frame, `y` its foot, in a Base on the face of the wall; with its cross where it is shut. */
void FramePiece(Piece& p, const Base& b, double y, bool cross) {
  Writer w = W(p, Surface::Wood);
  Paint(w, kFrame);
  const double h = court::kPaneW / 2, y0 = y + court::kSillHigh, y1 = y + court::kHead, z0 = -.115, z1 = -.065, t = .055;
  Bar(w, b, -h, y0, z0, -h + t, y1, z1, true, 1 | 4 | 8);
  Bar(w, b, h - t, y0, z0, h, y1, z1, true, 2 | 4 | 8);
  Bar(w, b, -h + t, y1 - t, z0, h - t, y1, z1, false, 1 | 2 | 8);
  Bar(w, b, -h + t, y0, z0, h - t, y0 + t, z1 + .012, false, 1 | 2 | 4);
  if (!cross) return;
  Glazing(p, b, -h + t, y0 + t, h - t, y1 - t, -.092, false);
  Bar(w, b, -.028, y0 + t, z0 + .008, .028, y1 - t, z1 + .008, true, 4 | 8 | 16);
  const double q = y1 - .58;
  for (double s : {-1.0, 1.0}) Bar(w, b, s < 0 ? -h + t : .028, q - .018, z0 + .012, s < 0 ? -.028 : h - t, q + .018, z1 - .006, false, 1 | 2 | 16);
}
/** What closes a window: a cloth on each side of its middle, most of them drawn together. `lit`: how bright what is behind them. */
void Drawn(Piece& p, const Base& b, double y, uint32_t look, float lit, int far) {
  const double h = court::kPaneW / 2, y0 = y + court::kSillHigh, y1 = y + court::kHead, z = -.140;
  const uint32_t how = Hash(look, 5, 83) % 20;
  Writer d = W(p, Surface::HoleDark);
  Paint(d, {1, 1, 1});
  Face(d, {b.At(-h, y0, -.1595), b.At(h, y0, -.1595), b.At(h, y1, -.1595), b.At(-h, y1, -.1595)}, b.z, {-h, -y0, h, -y0, h, -y1, -h, -y1}, {1, 1, 1, 1});
  Writer w = W(p, Surface::Drape);
  Paint(w, CurtainOf(look));
  const double gap = lit > 0 ? 0 : how == 0 ? .10 : how == 1 ? .05 : how == 2 ? .22 : 0, mid = how == 3 ? .16 : how == 4 ? -.14 : 0, up = how == 5 ? .20 : .004;
  const double a = Hash01(look, y + 3, 84) * 6, c = Hash01(y + 5, look, 85) * 6;
  Hang(w, b.On(0, 0, z), -h + .01, mid - gap / 2 + .02, y0 + .004, y1 - .01, 5, .014, a, lit, false, far);
  Hang(w, b.On(0, 0, z + .001), mid + gap / 2 - .02, h - .01, y0 + up, y1 - .01, 5, .014, c, lit, false, far);
}
/** Curtains pushed aside, one on each side of an open window. */
void Aside(Piece& p, const Base& b, double y, uint32_t look, double z) {
  Writer w = W(p, Surface::Drape);
  Paint(w, CurtainOf(look));
  const double h = court::kPaneW / 2, y0 = y + court::kSillHigh + .004, y1 = y + court::kHead - .01, a = Hash01(look, y, 86) * 6;
  Hang(w, b.On(0, 0, z), -h + .005, -h + .17, y0, y1, 3, .022, a, 0, true);
  Hang(w, b.On(0, 0, z), h - .17, h - .005, y0, y1, 3, .022, a + 2, 0, true);
}
Base FaceOf(const Bay& b) { return Hanging(b.at, 0, b.n, Hash01(b.at.x, b.at.z, 87) * 5); }

/** One stretch of a yard's wall: its four windows, and what runs along it. */
void BayPiece(ChunkBuild& out, const Level& L, const Bay& o) {
  Piece& p = out.main;
  const Base b = FaceOf(o);
  const double h = court::kPaneW / 2, half = court::kPitch / 2;
  Writer s = W(p, Surface::LimeWall);
  for (int k = 0; k < court::kStoreys; ++k) {
    const double y = k * court::kStorey, y0 = y + court::kSillHigh, y1 = y + court::kHead;
    if (k > 0) { // its reveal: on the ground floor the map has it
      const float one[4] = {1, 1, 1, 1}, dim[4] = {.8f, .8f, .8f, .8f};
      const double d = court::kReveal;
      Paint(s, kLime, .92);
      Face(s, {b.At(-h, y0, 0), b.At(-h, y0, -d), b.At(-h, y1, -d), b.At(-h, y1, 0)}, b.x, {0, -y0, d, -y0, d, -y1, 0, -y1}, one);
      Face(s, {b.At(h, y0, 0), b.At(h, y0, -d), b.At(h, y1, -d), b.At(h, y1, 0)}, b.Dir(-1, 0, 0), {0, -y0, d, -y0, d, -y1, 0, -y1}, one);
      Face(s, {b.At(-h, y1, 0), b.At(h, y1, 0), b.At(h, y1, -d), b.At(-h, y1, -d)}, {0, -1, 0}, {-h, 0, h, 0, h, d, -h, d}, dim);
      Paint(s, kStone);
      Face(s, {b.At(-h, y0, 0), b.At(h, y0, 0), b.At(h, y0, -d), b.At(-h, y0, -d)}, {0, 1, 0}, {-h, 0, h, 0, h, d, -h, d}, one);
    }
    if (k > 0 || o.what != Pane::Gate) { // a stone to keep the rain off, though there is none
      Paint(s, kStone);
      Bar(s, b, -h - .09, y0 - .075, -.002, h + .09, y0, .062, false, 16);
    }
    if (k == 0 && o.what == Pane::Gate) { // a frame of stone round it
      const double g = court::kPaneW / 2, high = L.map.HeightAt(o.at - o.n * .5);
      Paint(s, kStone);
      for (double q : {-1.0, 1.0}) Bar(s, b, std::min(q * g, q * (g + .17)), 0, -.002, std::max(q * g, q * (g + .17)), high, .05, true, 4 | 8 | 16);
      Bar(s, b, -g - .21, high - .006, -.002, g + .21, high + .20, .07, false, 16);
      continue;
    }
    if (k == 0 && o.what == Pane::Stage) continue; // built with what it shows
    const bool open = k == 0 && o.what == Pane::Through;
    FramePiece(p, b, y, !open);
    const uint32_t look = Hash(o.look, static_cast<uint32_t>(k), 88);
    if (open) { Aside(p, b, y, look, -.20); continue; }
    Drawn(p, b, y, look, o.lit >> k & 1 ? .55f + .45f * static_cast<float>(Hash01(o.look, k, 89)) : 0, k);
  }
  // under the window, the foot of the wall; and nobody climbs in here
  if (o.what != Pane::Gate) {
    const double deep = o.what == Pane::Through || o.what == Pane::Stage ? court::kWall : court::kReveal, y1 = court::kSillHigh;
    const auto Under = [&](const Base& q, Tint t, Surface what) {
      Writer w = W(p, what);
      Paint(w, t);
      Face(w, {q.At(-h, 0, 0), q.At(h, 0, 0), q.At(h, y1, 0), q.At(-h, y1, 0)}, q.z, {-h, 0, h, 0, h, -y1, -h, -y1}, {.60f, .60f, .97f, .97f});
    };
    Under(b, Near(kLime, .80), Surface::LimeWall);
    if (o.what == Pane::Through) Under(Hanging(o.at - o.n * court::kWall, 0, o.n * -1), Near(kLime, .86), Surface::LimeWall);
    const P2 m = o.at - o.n * (deep / 2);
    out.solid.push_back({m.x, m.z, std::atan2(-o.n.x, o.n.z), h, deep / 2, 0, court::kHead});
    // from inside
    if (o.room >= 0) {
      const Base in = Hanging(o.at - o.n * court::kWall, 0, o.n * -1);
      Writer m2 = W(p, Surface::Gloss);
      Paint(m2, kBrass, .6);
      Tube(m2, in.At(-1.12, 2.53, .055), in.At(1.12, 2.53, .055), .011, .011, 6);
      for (double q : {-1.12, 1.12}) Ball(m2, in.At(q, 2.53, .055), .021, 8, 4);
      Writer w = W(p, Surface::Drape);
      Paint(w, CurtainOf(Hash(o.look, 7, 90)));
      const double a = Hash01(o.look, 3, 91) * 6;
      if (o.what == Pane::Through) { Hang(w, in.On(0, 0, .055), -1.08, -.74, .10, 2.515, 4, .026, a, 0, true); Hang(w, in.On(0, 0, .055), .74, 1.08, .10, 2.515, 4, .026, a + 1, 0, true); }
      else { Hang(w, in.On(0, 0, .055), -1.08, .02, .10, 2.515, 8, .022, a, 0, false); Hang(w, in.On(0, 0, .056), -.02, 1.08, .10, 2.515, 8, .022, a + 1, 0, false); }
    }
  }
  // between the storeys, and under the ceiling
  for (int k = 1; k <= court::kStoreys; ++k) {
    const double y = k * court::kStorey - (k == court::kStoreys ? .16 : .06), deep = k == court::kStoreys ? .12 : .045, high = k == court::kStoreys ? .16 : .12;
    const P2 e{b.x.x, b.x.z};
    const double a = TurnsAway(L.map, o.at - e * half, e * -1, o.n, y) ? deep : 0, c = TurnsAway(L.map, o.at + e * half, e, o.n, y) ? deep : 0;
    Paint(s, kStone, k == court::kStoreys ? .8 : 1);
    Bar(s, b, -half - a, y, -.002, half + c, y + high, deep, false, 16 | (a > 0 ? 0 : 1) | (c > 0 ? 0 : 2) | (k == court::kStoreys ? 8 : 0));
  }
  // moss has started up the wall
  Writer g = W(p, Surface::Moss);
  Paint(g, kMossy, .8);
  // how high, is a matter of the place along the wall alone: so it goes on past the next window
  const double from = o.at.x * b.x.x + o.at.z * b.x.z;
  const auto Up = [&](double x) {
    const double q = from + x, under = o.what == Pane::Gate ? 9 : court::kSillHigh - .078 + std::max(0.0, std::abs(x) - h - .09) * 1.3; // not over a window
    return std::min(under, .50 + .17 * std::sin(q * 1.13) + .13 * std::sin(q * .37 + 2) + .07 * std::sin(q * 3.1 + 1));
  };
  const auto Rise = [&](double x0, double x1) {
    const int n = static_cast<int>(std::ceil((x1 - x0) / .85));
    const uint32_t first = static_cast<uint32_t>(g.b.Verts());
    for (int k = 0; k < n; ++k) {
      const double e0 = x0 + (x1 - x0) * k / n, e1 = x0 + (x1 - x0) * (k + 1) / n, u0 = Up(e0), u1 = Up(e1);
      Face(g, {b.At(e0, .002, .004), b.At(e1, .002, .004), b.At(e1, u1, .004), b.At(e0, u0, .004)}, b.z, {from + e0, 0, from + e1, 0, from + e1, -u1, from + e0, -u0}, {.8f, .8f, 1, 1});
    }
    for (uint32_t k = 0, e = static_cast<uint32_t>(g.b.Verts()) - first; k < e; ++k) g.b.col[(first + k) * 4 + 3] = k % 4 < 2 ? .92f : 0;
  };
  if (o.what == Pane::Gate) { Rise(-half, -h - .17); Rise(h + .17, half); }
  else { const double at[6] = {-half, -h - .40, -h - .09, h + .09, h + .40, half}; for (int k = 0; k < 5; ++k) Rise(at[k], at[k + 1]); }
  // where the water ran down before there was a roof
  if (Hash01(o.at.z, o.at.x, 93) < .5) {
    const int k = 1 + static_cast<int>(Hash01(o.at.x, o.at.z, 94) * 3);
    const double y = k * court::kStorey + court::kSillHigh - .08, side = Hash01(o.at.x, o.at.z, 95) < .5 ? -1 : 1, x = side * (h + .02);
    Mark(p, kStainRun, b.At(x, y - .62, 0), b.Dir(.17, 0, 0), b.Dir(0, -.62, 0), b.z, .5 + .4 * Hash01(o.at.x, o.at.z, 96));
  }
}
/** The windows of the upper floors that are cut out of this wall. */
std::vector<WallHole> HolesOf(const Level& L, const plan::Side& s) {
  std::vector<WallHole> out;
  if (s.y0 < 1) return out;
  const P2 m = (s.a + s.b) * .5;
  for (const Bay& b : L.bays) { // the wall may belong to another chunk than its window
    if (plan::Dot(b.n, s.n) < .9 || std::abs(plan::Dot(m - b.at, b.n)) > .05 || std::abs(plan::Dot(m - b.at, plan::Left(b.n))) > court::kPaneW / 2) continue;
    for (int j = 1; j < court::kStoreys; ++j) out.push_back({0, plan::Length(s.b - s.a), j * court::kStorey + court::kSillHigh, j * court::kStorey + court::kHead});
    break;
  }
  return out;
}
/** Beams under the ceiling of a yard, all of them the same way. */
void YardBeams(Piece& p, const plan::Shape& s) {
  if (s.p.size() != 4) return;
  const P2 u = s.p[1] - s.p[0], v = s.p[3] - s.p[0], mid = s.p[0] + u * .5 + v * .5;
  const double lu = plan::Length(u), lv = plan::Length(v);
  const Base b = Standing(mid.x, mid.z, std::atan2(u.z, u.x), Hash01(mid.x, mid.z, 97) * 5);
  Writer w = W(p, Surface::LimeWall);
  Paint(w, {.26f, .27f, .26f});
  const int n = std::max(1, static_cast<int>(std::lround(lu / court::kPitch)));
  for (int k = 0; k < n; ++k) { const double x = -lu / 2 + lu * k / n; Bar(w, b, x + .001, court::kYardHigh - .42, -lv / 2, x + .24, court::kYardHigh, lv / 2, false, 8 | 16 | 32); }
}

// ------------------------------------------------------------------ the ground of a yard
/** Smooth noise, one hill or hollow to a unit, 0 to 1. */
double Swell(double x, double z, uint32_t salt) {
  const double i = std::floor(x), k = std::floor(z), a = x - i, b = z - k, u = a * a * (3 - 2 * a), v = b * b * (3 - 2 * b);
  return (Hash01(i, k, salt) * (1 - u) + Hash01(i + 1, k, salt) * u) * (1 - v) + (Hash01(i, k + 1, salt) * (1 - u) + Hash01(i + 1, k + 1, salt) * u) * v;
}
/** How far a point is from an outline; negative inside it. */
double Gap(const plan::Poly& p, P2 q) {
  double d = 1e9;
  for (size_t k = 0; k < p.size(); ++k) d = std::min(d, plan::SegmentDistance(q, p[k], p[(k + 1) % p.size()]));
  return plan::Inside(p, q) ? -d : d;
}
/** The moss lies in low swells. It has come over the edges of the paths, here more and there less, and thins out where a floor begins. */
void MossGround(Piece& p, const plan::Plan& m, int shape, const Coat& coat) {
  const plan::Shape& s = m.shapes[static_cast<size_t>(shape)];
  if (s.p.size() != 4) return;
  constexpr double kCell = .18, kNear = .30, kThin = .35; // m: a cell; how far from a path it is made in parts; from where it thins out before a floor
  constexpr int kFine = 5, kLap = kFine + 3; // parts of a cell where it meets a path, and the points of those with one row more all round
  const P2 o = s.p[0], u = plan::Unit(s.p[1] - o), v = plan::Unit(s.p[3] - o);
  const double lu = plan::Length(s.p[1] - o), lv = plan::Length(s.p[3] - o);
  std::vector<int> near;
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : s.p) { lo[0] = std::min(lo[0], q.x); hi[0] = std::max(hi[0], q.x); lo[1] = std::min(lo[1], q.z); hi[1] = std::max(hi[1], q.z); }
  m.Near(lo[0], lo[1], hi[0], hi[1], near);
  struct Other { const plan::Poly* p; P2 mid; double r; };
  std::vector<Other> paths, floors, byPath, byFloor; // all of them, and those that matter to the cell at hand
  for (int k : near) {
    const plan::Shape& other = m.shapes[static_cast<size_t>(k)];
    if (k == shape || other.solid || other.kind == court::Yard) continue;
    P2 mid{0, 0};
    for (P2 q : other.p) mid = mid + q * (1.0 / static_cast<double>(other.p.size()));
    double r = 0;
    for (P2 q : other.p) r = std::max(r, plan::Length(q - mid));
    (other.kind == court::Stone ? paths : floors).push_back({&other.p, mid, r});
  }
  /** The distance to the nearest of them; those further than `most` are not looked at, and `of` keeps the others. */
  const auto Reach = [](const std::vector<Other>& all, P2 q, double most, std::vector<Other>& of) {
    of.clear();
    double d = 1e9;
    for (const Other& k : all) if (plan::Length(k.mid - q) - k.r < most) { const double g = Gap(*k.p, q); d = std::min(d, g); if (g < most) of.push_back(k); }
    return d;
  };
  const auto To = [](const std::vector<Other>& of, P2 q) { double d = 1e9; for (const Other& k : of) d = std::min(d, Gap(*k.p, q)); return d; };
  const auto Soft01 = [](double a, double b, double x) { const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
  // how high it stands; under the stone's own height where it has not come so far
  const auto High = [&](P2 q) {
    const double full = .010 + .055 * Swell(q.x * .42, q.z * .42, 130) + .026 * Swell(q.x * .95, q.z * .95, 131) + .014 * Swell(q.x * 2.1, q.z * 2.1, 132);
    double h = full;
    if (!byPath.empty()) {
      const double e = To(byPath, q) + .010 + .13 * std::pow(Swell(q.x * 1.3, q.z * 1.3, 134), 2.2) * (.55 + .45 * Swell(q.x * 3.4, q.z * 3.4, 133)) + .030 * (Swell(q.x * 8, q.z * 8, 135) - .35) + .014 * (Swell(q.x * 21, q.z * 21, 136) - .5);
      h = e > 0 ? full * (1 - std::exp(-e / .045)) : std::max(-.02, e * .5);
    }
    if (!byFloor.empty()) { const double f = Soft01(0, kThin, To(byFloor, q)); h = h > .003 ? .003 + (h - .003) * f : h; }
    return h;
  };
  const int nu = std::max(1, static_cast<int>(std::ceil(lu / kCell))), nv = std::max(1, static_cast<int>(std::ceil(lv / kCell)));
  const auto At = [&](double i, double k) { return o + u * (lu * i / nu) + v * (lv * k / nv); };
  const double half = std::hypot(lu / nu, lv / nv) / 2; // from the middle of a cell to its corners
  std::vector<uint8_t> what(static_cast<size_t>(nu) * static_cast<size_t>(nv)); // 0: none, 1: whole, 2: in parts
  const auto What = [&](int i, int k) -> uint8_t { return i < 0 || k < 0 || i >= nu || k >= nv ? uint8_t(0) : what[static_cast<size_t>(k) * static_cast<size_t>(nu) + static_cast<size_t>(i)]; };
  for (int k = 0; k < nv; ++k) for (int i = 0; i < nu; ++i) {
    const P2 c = At(i + .5, k + .5);
    const int top = m.TopAt(c);
    if (top != shape && (top < 0 || m.shapes[static_cast<size_t>(top)].kind != court::Stone)) continue;
    const double g = Reach(paths, c, kNear, byPath);
    if (top != shape && g < -kNear) continue;
    what[static_cast<size_t>(k) * static_cast<size_t>(nu) + static_cast<size_t>(i)] = g < kNear ? 2 : 1;
  }
  Writer w = W(p, coat.s);
  w.a = coat.a;
  std::vector<float> shades(static_cast<size_t>(nu + 1) * static_cast<size_t>(nv + 1), -1);
  const auto Shade = [&](int i, int k) {
    float& is = shades[static_cast<size_t>(k) * static_cast<size_t>(nu + 1) + static_cast<size_t>(i)];
    if (is < 0) is = Contact(m.Clear(At(i, k), .6));
    return is;
  };
  const auto Tone = [](float t) { return std::min(1.f, t); };
  for (int k = 0; k < nv; ++k) for (int i = 0; i < nu; ++i) {
    const uint8_t is = What(i, k);
    if (!is) continue;
    const int n = is == 2 ? kFine : 1;
    const uint32_t first = static_cast<uint32_t>(w.b.Verts());
    const float shade[4] = {Shade(i, k), Shade(i + 1, k), Shade(i, k + 1), Shade(i + 1, k + 1)};
    const P2 mid = At(i + .5, k + .5);
    // a path further off than this no longer shows in the height: the moss stands as it would without it
    if (is == 2 || What(i - 1, k) == 2 || What(i + 1, k) == 2 || What(i, k - 1) == 2 || What(i, k + 1) == 2 || What(i - 1, k - 1) == 2 || What(i + 1, k - 1) == 2 || What(i - 1, k + 1) == 2 || What(i + 1, k + 1) == 2) Reach(paths, mid, kNear + 2 * half, byPath);
    else byPath.clear();
    Reach(floors, mid, kThin + 1.5 * half, byFloor);
    // its heights, with one row more all round for the way it slopes
    double high[kLap][kLap] = {};
    constexpr double kStep = 1.0 / kFine;
    const auto Is = [&](int a, int b) -> double& { return high[b + 1][a + 1]; };
    if (n > 1) for (int b = -1; b <= kFine + 1; ++b) for (int a = -1; a <= kFine + 1; ++a) Is(a, b) = High(At(i + a * kStep, k + b * kStep));
    for (int b = 0; b <= n; ++b) for (int a = 0; a <= n; ++a) {
      const double fa = static_cast<double>(a) / n, fb = static_cast<double>(b) / n;
      const P2 q = At(i + fa, k + fb);
      const auto By = [&](int da, int db) { return n > 1 ? Is(a + da, b + db) : High(At(i + a + da * kStep, k + b + db * kStep)); };
      // beside a cell that is whole the edge runs as straight as that one's
      const bool side = (a == 0 && What(i - 1, k) == 1) || (a == n && What(i + 1, k) == 1), end = (b == 0 && What(i, k - 1) == 1) || (b == n && What(i, k + 1) == 1);
      double h = By(0, 0);
      if (n > 1 && (side || end)) h = side ? Is(a, 0) * (1 - fb) + Is(a, n) * fb : Is(0, b) * (1 - fa) + Is(n, b) * fa;
      const double du = (By(1, 0) - By(-1, 0)) / (2 * kStep * lu / nu), dv = (By(0, 1) - By(0, -1)) / (2 * kStep * lv / nv);
      // it is drier in some places, and darker where it stays wet
      const float dry = static_cast<float>(Soft01(.52, .86, Swell(q.x * .42, q.z * .42, 136))), wet = static_cast<float>(Soft01(.50, .90, Swell(q.x * .63, q.z * .63, 137)) * (1 - .7 * dry));
      const float f = .92f + .14f * static_cast<float>(Swell(q.x * 1.4, q.z * 1.4, 138));
      w.r = Tone(coat.t.r * f * (1 + .30f * dry - .30f * wet));
      w.g = Tone(coat.t.g * f * (1 + .05f * dry - .16f * wet));
      w.bl = Tone(coat.t.b * f * (1 - .10f * dry - .06f * wet));
      const float fx = static_cast<float>(fa), fz = static_cast<float>(fb);
      const P2 slope = u * -du + v * -dv;
      w.Push({q.x, h, q.z}, Norm({slope.x, 1, slope.z}), q.x, q.z, (shade[0] * (1 - fx) + shade[1] * fx) * (1 - fz) + (shade[2] * (1 - fx) + shade[3] * fx) * fz);
    }
    for (int b = 0; b < n; ++b) for (int a = 0; a < n; ++a) {
      const uint32_t c = first + static_cast<uint32_t>(b * (n + 1) + a), d = c + static_cast<uint32_t>(n) + 1;
      if (plan::Cross(u, v) > 0) w.b.idx.insert(w.b.idx.end(), {c, d, c + 1, c + 1, d, d + 1});
      else w.b.idx.insert(w.b.idx.end(), {c, c + 1, d, c + 1, d + 1, d});
    }
  }
  // Grass has come up through it: most where nobody treads and the mower would not reach, along the paths, in patches elsewhere.
  Rng r(Hash(static_cast<uint32_t>(shape), 5, 141));
  constexpr double kApart = .46;
  for (double b = kApart / 2; b < lv; b += kApart) for (double a = kApart / 2; a < lu; a += kApart) {
    const double du = r.Range(-.5, .5) * kApart, dv = r.Range(-.5, .5) * kApart, luck = r(), size = r.Range(.75, 1.25), pale = r.Range(.86, 1.10), kind = r();
    const P2 q = o + u * (a + du) + v * (b + dv);
    if (m.TopAt(q) != shape) continue;
    const double path = Reach(paths, q, kNear, byPath), wall = m.Clear(q, .6), patch = Swell(q.x * .30, q.z * .30, 142) * (.5 + .5 * Swell(q.x * 1.2, q.z * 1.2, 143));
    const bool edge = path < .13;
    if (path < .03 || wall < .06 || luck > (edge ? .34 : wall < .5 ? .20 : patch > .52 ? .42 : patch > .40 ? .12 : .018)) continue;
    if (Reach(floors, q, kThin, byFloor) < .25) continue;
    const bool weeds = kind < (patch > .52 ? .30 : .14);
    Tuft(p, OfFoliage(weeds ? kLeafWeeds : kLeafGrass), {q.x, High(q) + .004, q.z}, (weeds ? .13 : edge ? .085 : .10 + .16 * std::max(0.0, patch - .35)) * size, 3, .42, Toned(weeds ? kWeed : kBlade, pale), r);
  }
}

/** On the stones beside it the moss is on its way: a green film, and the first small cushions. */
void PathEdges(Piece& p, const plan::Plan& m, int shape) {
  const plan::Shape& s = m.shapes[static_cast<size_t>(shape)];
  Rng r(Hash(static_cast<uint32_t>(shape), 6, 153));
  for (size_t k = 0; k < s.p.size(); ++k) {
    const P2 a = s.p[k], e = s.p[(k + 1) % s.p.size()] - a, x = plan::Unit(e), out{x.z, -x.x};
    const double l = plan::Length(e);
    for (double t = r.Range(.05, .3); t < l - .05; t += r.Range(.30, .48)) {
      const double deep = r.Range(.24, .42), half = r.Range(.30, .46), much = r.Range(.75, 1);
      const double side = r.Chance(.5) ? 1 : -1;
      const P2 q = a + x * t - out * (deep / 2 - .01), beside = a + x * t + out * .12;
      const int next = m.TopAt(beside);
      if (next < 0 || m.shapes[static_cast<size_t>(next)].kind != court::Yard) continue;
      Mark(p, kStainMoss, {q.x, 0, q.z}, {x.x * half * side, 0, x.z * half * side}, {out.x * deep / 2, 0, out.z * deep / 2}, {0, 1, 0}, much);
    }
  }
}

// ------------------------------------------------------------------ what else grows
/** Ferns at the foot of one stretch of wall, and ivy that has climbed it between the windows. Before a window nothing stands
    higher than its sill: there may be something to see in it. */
void BayGreens(Piece& p, const Level& L, const Bay& o) {
  if (o.what == Pane::Gate) return;
  const Base b = FaceOf(o);
  const P2 e{b.x.x, b.x.z};
  const double half = court::kPitch / 2, pane = court::kPaneW / 2;
  Rng r(Hash(o.look, 11, 144));
  const double damp = Swell(o.at.x * .13, o.at.z * .13, 145); // some corners of a yard have more of it than others
  const auto Moss = [&](double x, double z) { const int k = L.map.TopAt(o.at + e * x + o.n * z); return k >= 0 && L.map.shapes[static_cast<size_t>(k)].kind == court::Yard; };
  for (int k = 0; k < 6; ++k) {
    const double luck = r(), x = -half + court::kPitch * (k + r.Range(.15, .85)) / 6, z = r.Range(.24, .52), tall = r.Range(.8, 1.15), look = r();
    if (luck > .10 + .62 * std::max(0.0, damp - .30) || !Moss(x, z)) continue;
    const bool before = std::abs(x) < pane + .22;
    HousePlant(p, b.At(x, .02, z), (before ? .36 : .52) * tall, Potted::Fern, Health::Wild, Toned(kFern, .9 + .2 * look), static_cast<uint32_t>(look * 4294967295.0));
  }
  if (Swell(o.at.x * .09, o.at.z * .09, 146) < .56 || r.Chance(.30)) return;
  // is it still this wall, so far along? the ivy has its roots between this window and the next
  const auto Wall = [&](double x) { return L.map.FloorAt(o.at + e * x + o.n * .10) >= 0 && L.map.FloorAt(o.at + e * x - o.n * .10) < 0; };
  const bool goes = Wall(half + .25) && Wall(half + .55) && Wall(half + .85);
  const double root = goes ? half : half - .42;
  if (!Moss(root, .15)) return;
  const double most = goes ? half + .9 : half - .02, wide = r.Range(1.3, 2.3), high = r.Range(2.6, 4.2) + 5.5 * std::max(0.0, damp - .35);
  const Tint own = Toned(kIvy, r.Range(.9, 1.1));
  Climbing(p, b.On(root, 0, 0), wide, std::min(high, court::kYardHigh - 1), own, Hash(o.look, 12, 147), [&](double u, double y) {
    const double x = root + u;
    if (x > most - .24 || x < -half - .9) return false;
    double beside = std::min(std::abs(x), std::abs(x - court::kPitch));
    beside = std::min(beside, std::abs(x + court::kPitch));
    if (beside > pane + .30) return true;
    const double in = std::fmod(std::max(0.0, y), court::kStorey);
    return in < court::kSillHigh - .34 || in > court::kHead + .34;
  });
}
/** Grass where the feet of a thing keep everybody off it. */
void Ruff(Piece& p, const plan::Plan& m, const plan::Prop& o, Rng& r, double share) {
  const int own = m.TopAt({o.x, o.z});
  if (own < 0 || m.shapes[static_cast<size_t>(own)].kind != court::Yard) return;
  const Base b = Standing(o.x, o.z, o.turn, 0);
  const double u = o.w / 2 + .03, v = o.d / 2 + .03, all = 4 * (u + v);
  for (double t = 0; t < all; t += .15) {
    const double at = t + r.Range(0, .13), luck = r(), out = r.Range(0, .07), size = r.Range(.09, .20), pale = r.Range(.86, 1.08), kind = r();
    if (luck > share) continue;
    const double q = std::fmod(at, all);
    const double x = q < 2 * u ? q - u : q < 2 * u + 2 * v ? u + out : q < 4 * u + 2 * v ? u - (q - 2 * u - 2 * v) : -u - out;
    const double z = q < 2 * u ? -v - out : q < 2 * u + 2 * v ? q - 2 * u - v : q < 4 * u + 2 * v ? v + out : v - (q - 4 * u - 2 * v);
    const V3 foot = b.At(x, .02, z);
    if (m.TopAt({foot.x, foot.z}) != own || m.Clear({foot.x, foot.z}, .2) < .05) continue;
    Tuft(p, OfFoliage(kind < .2 ? kLeafWeeds : kLeafGrass), foot, size, 3, .36, Toned(kind < .2 ? kWeed : kBlade, pale), r);
  }
}

// ------------------------------------------------------------------ doorways, lamps
void Casing(Piece& p, const Level& L, const court::Opening& o) {
  for (int k = 0; k < 2; ++k) {
    const P2 at = k ? o.b : o.a, n = k ? o.n : o.n * -1;
    const int room = L.map.FloorAt(at + n * .1);
    if (room < 0) continue;
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(room)];
    if (s.kind == court::Folded || s.kind == court::Gate || s.kind == court::Doorway) continue;
    Writer w = W(p, Surface::Wood);
    Paint(w, DecorOf(LookOf(L, room)).wood, 1.05);
    const Base b = Hanging(at, 0, n, Hash01(at.x, at.z, 98) * 3);
    const double in = o.w / 2 - .010, wide = .075, d = .024;
    Bar(w, b, -in - wide, 0, -.004, -in, o.h + wide, d, true, 4); // its back shows a little from the other side
    Bar(w, b, in, 0, -.004, in + wide, o.h + wide, d, true, 4);
    Bar(w, b, -in, o.h - .010, -.004, in, o.h + wide, d, false, 1 | 2);
  }
}
void LampPiece(ChunkBuild& out, const Level& L, int index) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  if (l.side || l.zone == 3) return; // behind a curtain; or part of what a window shows
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = l.y;
  const double top = L.map.HeightAt({l.x, l.z}) - l.y;
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, Surface::ShadeGlass);
  Paint(m, kIron, 1.6);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  if (L.map.shapes[static_cast<size_t>(std::max(0, L.map.FloorAt({l.x, l.z})))].kind == court::Hall) { // a bowl under the ceiling
    Lathe(g, b, {{0, -.050}, {.070, -.042}, {.115, -.012}, {.128, .030}}, 14);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Lathe(m, b, {{.128, .028}, {.140, .030}, {.140, .052}, {.050, .070}, {.050, top}}, 14);
  } else { // a bulb under a shade of tin
    Lathe(g, b, {{0, -.052}, {.026, -.044}, {.036, -.018}, {.028, .010}, {.015, .034}}, 10);
    ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
    Lathe(m, b, {{.022, .030}, {.150, .004}, {.156, .006}, {.050, .062}, {.022, .074}, {.0045, .080}, {.0045, top}}, 14);
  }
  (l.warm ? out.warm : out.cold).push_back(ref);
}

// ------------------------------------------------------------------ things: +z is towards the wall behind them
struct Maker : Household {
  Maker(Piece& piece, const plan::Prop& prop, const Decor& d) : Household(piece, prop, d.wood, d.cloth) {}
  void MossOn(double x0, double x1, double z0, double z1, double y, float most) {
    Writer g = Of(Surface::Moss, kMossy, .9);
    const uint32_t first = static_cast<uint32_t>(g.b.Verts());
    Face(g, {b.At(x0, y, z0), b.At(x1, y, z0), b.At(x1, y, z1), b.At(x0, y, z1)}, {0, 1, 0}, {x0, z0, x1, z0, x1, z1, x0, z1}, {1, 1, 1, 1});
    for (uint32_t k = 0; k < 4; ++k) g.b.col[(first + k) * 4 + 3] = most * static_cast<float>(r.Range(.45, 1));
  }
  void BenchPiece() { // cast stone: a seat on two feet with a waist, a back that rises to its middle
    Writer s = Of(Surface::LimeWall, kStone);
    const double foot = v - .035, waist = v * .58, neck = v - .05;
    std::vector<P2> cut{{foot, 0}, {foot, .055}, {foot - .012, .068}};
    for (int k = 0; k <= 6; ++k) { const double t = k / 6.0; cut.push_back({waist + (foot - .03 - waist) * (1 - t) * (1 - t) * (1 - t) + (neck - .012 - waist) * t * t * t, .080 + .245 * t}); }
    for (P2 q : {P2{neck, .345}, P2{neck, .405}}) cut.push_back(q);
    for (double q : {-1.0, 1.0}) Shaped(s, b, q * (u - .30) - .075, q * (u - .30) + .075, cut);
    Soft(s, b, -u, .400, -v, u, .480, v, .026);
    // the back
    constexpr int n = 14;
    const double z0 = v - .135, z1 = v - .035, y0 = .478;
    const auto Top = [&](double x) { const double t = x / u, q = t * t; return o.h - .085 * q * (1.7 - .7 * q); };
    const auto Lean = [&](double y) { return .055 * (y - y0) / std::max(.1, o.h - y0); };
    for (int k = 0; k <= n; ++k) {
      const double x = -u + .02 + (2 * u - .04) * k / n, y = Top(x), slope = (Top(x + .01) - Top(x - .01)) / .02;
      const V3 fore = Norm(b.Dir(0, .12, -1)), up = Norm(b.Dir(-slope, 1, 0)), back = Norm(b.Dir(0, -.12, 1));
      s.Push(b.At(x, y0, z0), fore, x, -y0, .84f);
      s.Push(b.At(x, y - .024, z0 + Lean(y - .024)), fore, x, -y + .024);
      s.Push(b.At(x, y, z0 + .022 + Lean(y)), up, x, -y);
      s.Push(b.At(x, y, z1 - .022 + Lean(y)), up, x, -y - (z1 - z0));
      s.Push(b.At(x, y - .024, z1 + Lean(y - .024)), back, x, -y - (z1 - z0) - .024);
      s.Push(b.At(x, y0, z1), back, x, -2 * y - (z1 - z0) + y0, .84f);
    }
    s.Net(6, n + 1);
    for (double q : {-1.0, 1.0}) {
      const double x = q * (u - .02), y = Top(x);
      const V3 m = b.Dir(q, 0, 0);
      for (double z : {z0, z1}) { const double in = z == z0 ? .022 : -.022; s.Push(b.At(x, y0, z), m, z, -y0, .84f); s.Push(b.At(x, y - .024, z + Lean(y - .024)), m, z, -y + .024); s.Push(b.At(x, y, z + in + Lean(y)), m, z + in, -y); }
      s.Net(3, 2);
    }
    if (r.Chance(.5)) MossOn(-u + .03, u - .03, -v + .03, v - .15, .484, .6f);
  }
  void UrnPiece() {
    Writer s = Of(Surface::LimeWall, kStone, r.Range(.8, 1));
    Soft(s, b, -.26, 0, -.26, .26, .16, .26, .015);
    Lathe(s, b, {{.15, .16}, {.11, .22}, {.12, .27}, {.22, .42}, {.27, .62}, {.24, .78}, {.29, .86}, {.31, .92}, {.29, .95}, {.24, .93}, {.22, .82}, {0, .80}}, 16);
    Writer g = Of(Surface::MossBed, {.80f, .84f, .70f});
    Lathe(g, b, {{.235, .80}, {.20, .88}, {.11, .93}, {0, .945}}, 16);
    const double luck = r(), size = r.Range(.40, .62), pale = r.Range(.9, 1.1);
    const uint32_t look = static_cast<uint32_t>(r() * 4294967295.0);
    if (luck < .45) HousePlant(p, b.At(0, .92, 0), size, Potted::Fern, Health::Wild, Toned(kFern, pale), look);
    else if (luck < .80) for (int k = 0; k < 5; ++k) { // ivy hangs over its rim
      const double a = 2 * kPi * (k + .3 * luck) / 5, c = std::cos(a), q = std::sin(a);
      Hanging(p, b.At(.285 * c, .955, .285 * q), b.Dir(-q, 0, c), b.Dir(c, 0, q), .17, .30 + .5 * Hash01(k, luck, 148), true, Toned(kIvy, .85 * pale), look + static_cast<uint32_t>(k));
    }
  }
  void FountainPiece() { // dry
    Writer s = Of(Surface::LimeWall, kStone);
    Lathe(s, b, {{1.10, 0}, {1.10, .10}, {1.02, .13}, {1.02, .36}, {1.13, .42}, {1.13, .50}, {.90, .50}, {.88, .20}, {0, .16}}, 24);
    Lathe(s, b, {{.24, .16}, {.18, .24}, {.13, .55}, {.17, .74}, {.42, .88}, {.46, .95}, {.40, .955}, {.10, .90}, {.07, 1.02}, {.09, 1.08}, {0, 1.12}}, 16);
    Writer g = Of(Surface::MossBed, {.80f, .84f, .70f}, .9);
    Lathe(g, b, {{.885, .21}, {.70, .235}, {.45, .215}, {.22, .24}}, 20);
  }
  void PostPiece() { // a street lamp, and there is no street
    Writer m = Of(Surface::Gloss, kIron, 1.3), g = Of(Surface::Gloss, {.44f, .46f, .42f});
    Lathe(m, b, {{.14, 0}, {.14, .05}, {.10, .10}, {.085, .42}, {.055, .50}, {.045, .56}, {.036, 2.62}, {.055, 2.66}, {.030, 2.72}, {.09, 2.76}, {.10, 2.79}}, 12);
    Lathe(g, b, {{.10, 2.79}, {.155, 2.88}, {.165, 2.97}, {.11, 3.05}}, 12);
    Lathe(m, b, {{.12, 3.045}, {.06, 3.085}, {0, 3.10}}, 12);
  }
  void StatuePiece() { // somebody put a cloth over it
    Writer s = Of(Surface::LimeWall, kStone), c = Of(Surface::Cloth, {.66f, .68f, .62f});
    Soft(s, b, -.46, 0, -.46, .46, .14, .46, .02);
    Bar(s, b, -.38, .14, -.38, .38, .62, .38, true, 4);
    const double lean = r.Range(-.05, .05);
    Base q = b.Tip(lean * .3);
    Lathe(c, q, {{.47, .50, .10}, {.43, .72, .08}, {.36, .95, .05}, {.30, 1.25, .05}, {.27, 1.48, .03}, {.30, 1.66, .02}, {.22, 1.80, .02}, {.13, 1.88}, {.135, 2.00}, {.11, 2.10}, {0, 2.155}}, 26);
  }
  void TablePiece() {
    Writer w = Of(Surface::Wood, wood);
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Bar(w, b, x * (u - .05) - .025, 0, z * (v - .05) - .025, x * (u - .05) + .025, o.h - .03, z * (v - .05) + .025, true, 4 | 8);
    Bar(w, b, -u + .04, o.h - .12, -v + .045, u - .04, o.h - .03, v - .045, false, 4 | 8);
    Paint(w, wood, 1.1);
    Bar(w, b, -u, o.h - .03, -v, u, o.h, v, false, 0);
    if (r.Chance(.4)) { Writer g = Of(Surface::Gloss, kChina, .9); const double x = r.Range(-.3, .3); Lathe(g, b.On(x, o.h, 0), {{.045, 0}, {.05, .01}, {.13, .035}, {.125, .038}, {.045, .014}, {0, .012}}, 14); }
    else if (r.Chance(.4)) { Writer c = Of(Surface::Cloth, cloth); Sheet(c, {b.At(-u * .5, o.h + .003, -v), b.At(u * .5, o.h + .003, -v), b.At(u * .5, o.h + .003, v), b.At(-u * .5, o.h + .003, v)}); }
  }
  void ShelfPiece() {
    Writer w = Of(Surface::Wood, wood, .9);
    for (double x : {-1.0, 1.0}) Bar(w, b, std::min(x * u, x * (u - .025)), 0, -v, std::max(x * u, x * (u - .025)), o.h, v, true, 4);
    Bar(w, b, -u + .025, 0, v - .015, u - .025, o.h, v, true, 1 | 2 | 4 | 32);
    for (int k = 0; k < 5; ++k) Bar(w, b, -u + .025, .06 + k * (o.h - .09) / 4, -v + .01, u - .025, .08 + k * (o.h - .09) / 4, v - .015, false, 1 | 2 | 32);
    for (int k = 0; k < 4; ++k) {
      const double y = .08 + k * (o.h - .09) / 4, x = r.Range(-.25, .2);
      const int what = r.Int(5);
      if (what == 0) { Writer c = Of(Surface::Cloth, kLinen, .8); Pile(c, x - .17, x + .17, y, y + .16, -v + .05, v - .03, 4, kLinen); }
      else if (what == 1) { Writer g = Of(Surface::Gloss, {.52f, .56f, .50f}); Lathe(g, b.On(x, y, 0), {{.05, 0}, {.07, .05}, {.06, .12}, {.03, .17}, {.035, .20}, {0, .20}}, 12); }
      else if (what == 2) { Writer t = Of(Surface::Timber, {.8f, .74f, .62f}); Bar(t, b, x - .12, y, -v + .05, x + .12, y + .14, v - .04, false, 4); }
    }
  }
  void StovePiece() {
    Writer m = Of(Surface::Gloss, kIron, 1.2), k = Of(Surface::Metal, {.16f, .16f, .15f});
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Leg(m, x * (u - .08), z * (v - .08), .16, .018, .028);
    Soft(m, b, -u + .02, .15, -v + .02, u - .02, .86, v - .02, .03);
    Bar(m, b, -u, .86, -v, u, .90, v, false, 0);
    Panel(m, Fore(0, .60, -v + .02), .17, .13, .014);
    Panel(m, Fore(0, .30, -v + .02), .17, .08, .012);
    Tube(k, b.At(0, .90, v - .14), b.At(0, o.h - .06, v - .14), .055, .055, 10);
    Ball(k, b.At(0, o.h - .06, v - .14), .058, 10, 5);
    Tube(k, b.At(0, o.h - .06, v - .14), b.At(0, o.h - .06, v), .055, .055, 10);
  }
  void SinkPiece() { // the glass over it has gone blind
    const plan::Prop low = [&] { plan::Prop q = o; q.h = .80; return q; }();
    Maker(p, low, DecorOf(0)).Basin();
    Writer w = Of(Surface::Wood, wood), g = Of(Surface::Gloss, {.30f, .33f, .32f});
    const Base q = Fore(0, 1.12, v);
    Bar(w, q, -.17, -.21, -.002, .17, .21, .018, true, 16);
    Bar(g, q, -.145, -.185, .017, .145, .185, .0195, false, 16);
  }
  void StoolPiece() {
    Writer w = Of(Surface::Wood, wood);
    for (int k = 0; k < 3; ++k) { const double a = 2 * kPi * k / 3 + .4; Tube(w, b.At(.15 * std::cos(a), 0, .15 * std::sin(a)), b.At(.09 * std::cos(a), .42, .09 * std::sin(a)), .013, .016, 6); }
    Lathe(w, b, {{.15, .42}, {.168, .425}, {.168, .45}, {.15, .458}, {0, .455}}, 14);
  }
  void CratePiece() {
    Writer t = Of(Surface::Timber, {.86f, .80f, .68f}, r.Range(.7, 1));
    Bar(t, b, -u + .012, .02, -v + .012, u - .012, o.h - .012, v - .012, false, 0);
    for (double z : {-1.0, 1.0}) for (int k = 0; k < 3; ++k) { const double y = .02 + k * (o.h - .02) / 3; Bar(t, b, -u, y + .008, z < 0 ? -v : v - .013, u, y + (o.h - .02) / 3 - .006, z < 0 ? -v + .013 : v, false, 0); }
    for (double x : {-1.0, 1.0}) for (double z : {-1.0, 1.0}) Bar(t, b, x * (u - .03) - .025, 0, z * (v - .03) - .025, x * (u - .03) + .025, o.h, z * (v - .03) + .025, true, 4);
  }
  void LinePiece() { // sheets, dry for a long time
    Writer w = Of(Surface::Wood, {.42f, .37f, .30f}), k = Of(Surface::Gloss, {.62f, .60f, .54f});
    for (double x : {-1.0, 1.0}) { Bar(w, b, x * (u - .04) - .035, 0, -.035, x * (u - .04) + .035, o.h - .06, .035, true, 4); Bar(w, b, x * (u - .04) - .03, o.h - .10, -v, x * (u - .04) + .03, o.h - .05, v, false, 0); }
    for (double z : {-v + .03, v - .03}) for (int i = 0; i < 6; ++i) { // the cords hang through
      const auto At = [&](int j) { const double t = j / 6.0; return b.At((-u + .04) * (1 - t) + (u - .04) * t, o.h - .04 - .10 * 4 * t * (1 - t), z); };
      Tube(k, At(i), At(i + 1), .004, .004, 5);
    }
    for (int side = 0; side < 2; ++side) {
      double x = -u + r.Range(.15, .45);
      while (x < u - .6) {
        const double wide = std::min(r.Range(.5, 1.3), u - .12 - x), high = r.Range(.55, 1.45), t = (x + wide / 2 + u) / (2 * u), top = o.h - .045 - .10 * 4 * t * (1 - t), phase = r() * 6;
        static const Tint all[] = {{.78f, .77f, .70f}, {.80f, .80f, .76f}, {.66f, .72f, .66f}, {.76f, .68f, .58f}};
        Writer c = Of(Surface::Drape, all[r.Int(4)]);
        Hang(c, b.On(0, 0, side ? v - .03 : -v + .03), x, x + wide, top - high, top, std::max(2, static_cast<int>(wide / .28)), .012, phase, 0, true);
        x += wide + r.Range(.12, .7);
      }
    }
  }
  void RugPiece() {
    Writer c = Of(Surface::WovenCarpet, Fabric());
    Bar(c, b, -u, 0, -v, u, .009, v, false, 4);
  }
  void HeapPiece() { // where the moss has made itself a cushion
    Writer g = Of(Surface::MossBed, {.80f, .84f, .70f}, r.Range(.95, 1.12));
    const int n = 14, rings = 4;
    const double a0 = r() * 6;
    const auto At = [&](int j, int k) {
      const double t = static_cast<double>(j) / rings, a = 2 * kPi * k / n, wob = 1 + .13 * std::sin(3 * a + a0) + .08 * std::sin(5 * a + 2 * a0);
      return V3{u * wob * t * std::cos(a), o.h * std::pow(std::cos(t * kPi / 2), .8) + .0005, v * wob * t * std::sin(a)};
    };
    for (int j = 0; j < rings; ++j) for (int k = 0; k < n; ++k) {
      const V3 q[4] = {At(j, k), At(j, k + 1), At(j + 1, k + 1), At(j + 1, k)};
      const uint32_t base = static_cast<uint32_t>(g.b.Verts());
      for (const V3& c : q) {
        const double e = std::max(1e-3, std::hypot(c.x / u, c.z / v)), up = std::max(.35, 1.0 - .55 * e);
        const V3 m = Norm(b.Dir(c.x / (u * u) * o.h * (e > .01), up / .8, c.z / (v * v) * o.h * (e > .01)));
        const V3 w = b.At(c.x, c.y, c.z);
        g.Push(w, m, w.x, w.z, static_cast<float>(1.05 - .25 * e));
      }
      if (j > 0) g.b.idx.insert(g.b.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
      else g.b.idx.insert(g.b.idx.end(), {base, base + 2, base + 3});
    }
  }
};
/** What hangs on the walls of the rooms and stands at their feet, and what age has done to them. */
void OnTheWall(Piece& p, const Level& L, int side, const Finish& f, const std::vector<int>& props) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || (o.kind != court::Hall && o.kind != court::Cell && o.kind != court::Odd && o.kind != court::Front)) return;
  WallSpace w(L.map, side);
  if (w.l < .6) return;
  w.Rails(f.wall);
  Rng r(Hash(static_cast<uint32_t>(side), 9, 811));
  const int look = LookOf(L, s.shape) % 6; // painted, papered, tiled, peeling, panelled, bare
  const Decor& c = DecorOf(look);
  if (o.kind == court::Front) for (const Bay& b : L.bays) if (b.room == s.shape && plan::Dot(b.n, s.n) < -.9) w.Take(b.at, 1.3, 0, 2.7, .7); // the window, and its curtains
  w.TakeThings(props, [](const plan::Prop& q) { return static_cast<court::Thing>(q.kind) == court::Thing::Dresser ? GlassHigh(q) : 0.0; });
  const bool hall = o.kind == court::Hall, paper = look == 1, good = look == 1 || look == 4, tiled = look == 2, rough = look == 3 || look == 5;
  Wear age;
  age.damp = rough ? .30 : .36;
  age.cracks = paper || tiled ? .06 : .30;
  age.scuffs = hall ? .42 : .22;
  age.strong = .40;
  age.gaps = paper ? .15 : tiled ? .10 : look == 3 ? 0 : .06;
  if (tiled) { age.gap[0] = age.gap[1] = kSheetTiles; age.from = .35; age.to = 1.05; }
  else {
    if (!paper) { age.gap[0] = age.gap[1] = kSheetBricks; age.bare = {.84f, .80f, .76f}; }
    age.from = std::max(.45, f.wall.band + .4);
    age.to = w.high - .5;
  }
  AgeWall(p, w, r, age);
  double t = 0;
  if (!hall && !tiled && w.l > 2.2 && r.Chance(.16)) { // curtains, and no window behind them
    const double cw = r.Range(1.2, 1.7);
    if (w.Find(r, cw + .4, .5, 2.46, &t, .3)) { const double open = r.Range(0, .35); Curtains(p, w.At(t, .55, .002), cw, 1.80, CurtainOf(Hash(static_cast<uint32_t>(side), 4, 812)), kBrass, open); }
  }
  if (!hall && good && w.l > 2.4 && r.Chance(.10)) { const double fw = r.Range(1.2, 1.5); if (w.Find(r, fw + .3, 0, 1.75, &t, .3)) { Fireplace(p, w.Foot(t, 0), fw, 1.08, {.62f, .60f, .54f}, c.wood, r); if (r.Chance(.6)) LookingGlass(p, w.Hang(t, 1.62), .62, .70, c.wood); } }
  Gaps(p, w, r, age);
  static const Tint cork{.46f, .33f, .19f};
  static const int kViews[] = {kSheetGroup, kSheetPostcard, kSheetPlant, kSheetMap, kSheetPhoto, kSheetDiploma, kSheetPlan};
  bool glass = false; // one to a wall
  for (int k = std::max(1, static_cast<int>(w.l / (hall ? 2.6 : 1.6))); k > 0; --k) {
    if (r.Chance(hall ? .42 : .30)) continue;
    const double x = r();
    if (x < .10) { if (w.Find(r, .10, 1.16, 1.30, &t, .08)) Switch(p, w.Hang(t, 1.23), {.66f, .64f, .56f}); }
    else if (x < .16) { if (w.Find(r, .12, .24, .38, &t)) Outlet(p, w.At(t, .31, look == 4 ? .004 : 0), {.66f, .64f, .56f}); }
    else if (x < .26) { if (w.Find(r, .12, 0, w.high - .02, &t)) { const double rad = r.Range(.016, .034); Riser(p, w.Foot(t, 0), w.high, rad, Near(f.wall.midT, .85)); } }
    else if (x < .42) {
      if (rough) { if (w.Find(r, .30, 0, 1.5, &t)) Broom(p, w.Foot(t, 0), {.52f, .42f, .28f}); }
      else if (tiled) { if (!glass && w.Find(r, .56, 1.24, 1.98, &t)) { LookingGlass(p, w.Hang(t, 1.62), .42, .56, {.56f, .56f, .50f}); glass = true; } }
      else {
        const int cell = kViews[r.Int(7)];
        const double fw = r.Range(.30, .56), fh = fw * r.Range(.72, 1.3), y = std::max(1.62, f.wall.band + .14 + fh / 2);
        if (y + fh / 2 < w.high - .15 && w.Find(r, fw + .12, y - fh / 2 - .06, y + fh / 2 + .06, &t)) { const double roll = r.Chance(.2) ? r.Range(-.12, .12) : 0; FramedSheet(p, w.Hang(t, y).Roll(roll), cell, fw, fh, c.wood); }
      }
    }
    else if (x < .54) { const double bw = r.Range(.6, 1.2); if (w.Find(r, bw + .1, .72, 1.76, &t)) Hooks(p, w.Hang(t, 1.66), bw, c.wood, hall ? .30 : .5, r); }
    else if (x < .66) { const double bw = r.Range(.6, 1.1); if (!hall && w.Find(r, bw + .1, 1.42, 1.98, &t)) WallShelf(p, w.Hang(t, 1.58), bw, .21, c.wood, rough ? .5 : .8, r); }
    else if (x < .74) { if (!good && w.Find(r, .90, 1.24, 1.94, &t)) NoticeBoard(p, w.Hang(t, 1.60), .80, .58, c.wood, cork, r, {kSheetNotice, kSheetNote, kSheetHours, kSheetCalendar, kSheetRules, kSheetPostcard, kSheetCard}); }
    else if (x < .80) { const double vw = r.Range(.3, .5); if (w.Find(r, vw + .06, w.high - .52, w.high - .2, &t)) Vent(p, w.Hang(t, w.high - .36), vw, .20, {.56f, .56f, .50f}); }
    else if (x < .84) { if (w.Find(r, .42, 1.92, 2.36, &t)) WallClock(p, w.Hang(t, 2.14), .17, c.wood, r); }
    else if (hall) { if (x < .92 && w.Find(r, .5, 0, .62, &t)) Umbrellas(p, w.Foot(t, .02), r); }
    else if (x < .88) { if (w.Find(r, .72, 0, .55, &t)) Suitcase(p, w.Foot(t, .01), r.Chance(.5) ? Tint{.30f, .18f, .11f} : Tint{.22f, .26f, .22f}, r); }
    else if (x < .92) { if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.44f, .46f, .44f}); }
    else if (x < .96) { if (w.Find(r, .7, 0, .8, &t)) LeaningFrames(p, w.Foot(t, .01), c.wood, r); }
    else if (w.Find(r, .5, 0, .4, &t)) PaperPile(p, w.Foot(t, .03), r.Range(.08, .30), r);
  }
}
void Furnish(ChunkBuild& out, const Level& L, const plan::Prop& o) {
  if (static_cast<Thing>(o.kind) == Thing::Bed) { // it stands with its side to the wall
    plan::Prop q = o;
    std::swap(q.w, q.d);
    q.turn += o.look & 1 ? kPi / 2 : -kPi / 2;
    Maker(out.main, q, DecorOf(LookOf(L, o.shape))).Bed();
    ThingSolid(out, o);
    return;
  }
  Maker m(out.main, o, DecorOf(LookOf(L, o.shape)));
  bool round = false, solid = true;
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Bench: m.BenchPiece(); break;
    case Thing::Urn: m.UrnPiece(); round = true; break;
    case Thing::Basin: m.FountainPiece(); round = true; break;
    case Thing::Post: m.PostPiece(); break;
    case Thing::Statue: m.StatuePiece(); break;
    case Thing::Chair: m.Chair(); break;
    case Thing::Table: m.TablePiece(); break;
    case Thing::Wardrobe: m.Wardrobe(); break;
    case Thing::Shelf: if (o.look % 5 < 2) Bookcase(m, .7); else m.ShelfPiece(); break;
    case Thing::Armchair: m.Seat(1); break;
    case Thing::Sofa: m.Seat(2); break;
    case Thing::Dresser: Dresser(m, HasGlass(o)); break;
    case Thing::Nightstand: m.Nightstand(); break;
    case Thing::Trunk: Trunk(m); break;
    case Thing::Cartons: Cartons(m); break;
    case Thing::SideTable: SideTable(m); round = true; break;
    case Thing::Screen: Screen(m); break;
    case Thing::Basket: Basket(m); round = true; break;
    case Thing::Tub: m.Tub(); break;
    case Thing::Toilet: m.Toilet(); break;
    case Thing::Floorlamp: Floorlamp(m); round = true; break;
    case Thing::Sideboard: Sideboard(m); break;
    case Thing::Line: m.LinePiece(); break;
    case Thing::Stove: m.StovePiece(); break;
    case Thing::Sink: m.SinkPiece(); break;
    case Thing::Crate: m.CratePiece(); break;
    case Thing::Stool: m.StoolPiece(); break;
    case Thing::Bed: break;
    case Thing::Rug: m.RugPiece(); solid = false; break;
    case Thing::Heap: m.HeapPiece(); solid = false; break;
  }
  if (solid) ThingSolid(out, o, round);
  if (solid) { Rng g(Hash(o.look, 13, 149)); Ruff(out.main, L.map, o, g, .62); }
}


// ------------------------------------------------------------------ what the windows show
void TunnelScene(Set& s, int marks) {
  constexpr double half = 1.30, high = 2.50, deep = 4.7, band = 1.18;
  const Tint low{.19f, .29f, .22f}, top{.70f, .68f, .56f};
  s.Walls(Surface::PeelPaint, low, half, deep, 0, band, .5f);
  s.Walls(Surface::PeelPaint, {.10f, .09f, .08f}, half, deep, band, band + .035);
  s.Walls(Surface::PeelPaint, top, half, deep, band + .035, high);
  s.Flats({Surface::ConcreteFloor, {.46f, .44f, .40f}, .8f}, {Surface::ConcreteCeiling, {.52f, .50f, .46f}}, half, deep, high);
  const auto Long = [&](Surface what, Tint t, double x, double y, double r, int sides) {
    Writer w = s.Of(what, t);
    for (int k = 0; k < 8; ++k) Tube(w, s.b.At(x, y, -deep * k / 8), s.b.At(x, y, -deep * (k + 1) / 8), r, r, sides);
    Writer m = s.Of(Surface::Metal, {.22f, .22f, .21f});
    for (double d = .9; d < deep; d += 1.7) { Tube(m, s.b.At(x, y, -d), s.b.At(x, y, -d - .05), r + .022, r + .022, sides); for (double e : {0.0, .05}) Disc(m, s.b.At(x, y, -d - e), s.b.Dir(0, 0, e > 0 ? -1 : 1), r + .022, sides); }
  };
  Long(Surface::PipeWrap, {.74f, .70f, .60f}, half - .17, 2.02, .12, 14);
  Long(Surface::RustMetal, {.62f, .52f, .46f}, half - .13, 1.68, .075, 12);
  Long(Surface::Metal, {.42f, .24f, .14f}, half - .09, 1.46, .045, 10);
  Long(Surface::RustMetal, {.56f, .50f, .46f}, -half + .13, 2.26, .085, 12);
  { // one across, and what turns it off
    Writer w = s.Of(Surface::RustMetal, {.60f, .52f, .46f}), g = s.Of(Surface::Gloss, {.44f, .07f, .05f});
    Tube(w, s.b.At(-half, 2.36, -2.9), s.b.At(half, 2.36, -2.9), .07, .07, 12);
    Tube(w, s.b.At(half - .17, 1.30, -3.3), s.b.At(half - .17, .02, -3.3), .06, .06, 10);
    const Base v = s.b.On(half - .17, 1.02, -3.3 + .10);
    Tube(w, s.b.At(half - .17, 1.02, -3.3), v.o, .020, .020, 8);
    for (int k = 0; k < 12; ++k) { const double a = 2 * kPi * k / 12, c = a + 2 * kPi / 12; Tube(g, v.At(.12 * std::cos(a), .12 * std::sin(a), 0), v.At(.12 * std::cos(c), .12 * std::sin(c), 0), .011, .011, 6); }
    for (int k = 0; k < 4; ++k) { const double a = kPi * k / 2 + .4; Tube(g, v.o, v.At(.12 * std::cos(a), .12 * std::sin(a), 0), .008, .008, 5); }
  }
  // the lamp overhead, and the one on the wall
  const auto Holder = [&](const Base& q, bool tube) { // along x, its tube on +z
    Writer m = s.Of(Surface::Metal, {.30f, .31f, .29f});
    Bar(m, q, -.66, -.045, 0, .66, .045, .055, false, 0);
    for (double e : {-1.0, 1.0}) Bar(m, q, std::min(e * .635, e * .61), -.022, .05, std::max(e * .635, e * .61), .022, .125, true, 0);
    if (!tube) return;
    Writer g = s.Of(Surface::WarmTube, {1, 1, 1});
    Tube(g, q.At(-.61, 0, .10), q.At(.61, 0, .10), .019, .019, 8);
  };
  Base over = s.b.On(0, high, -kLampDeep - .6);
  over.y = s.b.Dir(0, 0, 1);
  over.z = {0, -1, 0};
  Holder(over, true);
  Base across = s.b.On(-.10, 2.27, -3.75);
  Holder(across, !(marks & 1));
  { Writer m = s.Of(Surface::Metal, {.30f, .31f, .29f}); for (double x : {-.45, .45}) Tube(m, across.At(x, .045, .03), across.At(x, high - 2.27, .03), .008, .008, 5); }
  // the iron door at the end
  const Base e = s.Back(.05, 0, deep);
  Writer m = s.Of(Surface::Metal, {.16f, .155f, .15f}), i = s.Of(Surface::RustMetal, {.50f, .46f, .42f});
  constexpr double w = 1.0, h = 2.05;
  for (double q : {-1.0, 1.0}) Bar(m, e, std::min(q * w / 2, q * (w / 2 + .10)), 0, 0, std::max(q * w / 2, q * (w / 2 + .10)), h + .10, .09, true, 4 | 16);
  Bar(m, e, -w / 2, h, 0, w / 2, h + .10, .09, false, 1 | 2 | 16);
  const bool open = marks & 2;
  if (open) s.Black(e, -w / 2, 0, w / 2, h, .004);
  const Base leaf = open ? Hinged(s, .05 - w / 2, deep - .07, 1.32, 1) : e.On(-w / 2, 0, .035);
  Bar(i, leaf, .01, .01, -.025, w - .01, h - .01, .025, true, 0);
  for (double y : {.34, 1.02, 1.70}) Bar(m, leaf, .05, y - .035, .025, w - .05, y + .035, .040, false, 16);
  for (double y : {.18, .68, 1.36, 1.88}) for (double x : {.07, w / 2, w - .07}) Ball(i, leaf.At(x, y, .026), .016, 6, 3);
  Tube(m, leaf.At(w - .13, .92, .06), leaf.At(w - .13, 1.16, .06), .014, .014, 7);
  // its lock's lamp
  const Base l = e.On(0, h + .20, 0);
  Bar(m, l, -.24, -.07, 0, .24, .11, .07, false, 16);
  s.Glow(l.On(0, .02, .0712), .19, .055, {1.0f, .05f, .03f}, marks & 4 ? .012 : 1.0);
  for (int k = 0; k < 3; ++k) { const double x = s.r.Range(-.7, .5), d = s.r.Range(1.2, 5); Mark(s.t, k ? kStainOil : kStainPatch, s.b.At(x, 0, -d), s.b.Dir(.42, 0, 0), s.b.Dir(0, 0, .42), {0, 1, 0}, .6); }
}

void InnScene(Set& s, int marks) {
  constexpr double half = 1.40, high = 2.62, deep = 4.4;
  const int look = s.r.Int(4);
  static const Tint papers[] = {{.58f, .235f, .27f}, {.50f, .64f, .46f}, {1.0f, .80f, .50f}, {.54f, .68f, .78f}}, carpets[] = {{.56f, .66f, .42f}, {.88f, .33f, .30f}, {.58f, .46f, .72f}, {.92f, .60f, .38f}};
  const Tint wood{.42f, .22f, .13f}, dark{.17f, .075f, .048f};
  s.Walls(Surface::Panelling, wood, half, deep, 0, kPanelHigh);
  s.Walls(Surface::BellPaper, papers[look], half, deep, kPanelHigh, high);
  s.Flats({Surface::WovenCarpet, carpets[look]}, {Surface::Plaster, {.88f, .80f, .64f}}, half, deep, high);
  s.Run(Surface::Wood, wood, half, deep, kPanelHigh - .01, kPanelHigh + .045, .035);
  s.Run(Surface::Wood, wood, half, deep, high - .10, high, .06);
  const auto Door = [&](const Base& q, double w, double h, Tint t, bool body) {
    Writer c = s.Of(Surface::Wood, t, 1.08), g = s.Of(Surface::Gloss, kBrass);
    for (double e : {-1.0, 1.0}) Bar(c, q, std::min(e * w, e * (w + .09)), 0, 0, std::max(e * w, e * (w + .09)), h + .09, .045, true, 4 | 16);
    Bar(c, q, -w, h, 0, w, h + .09, .045, false, 1 | 2 | 16);
    if (!body) return;
    Paint(c, t, .9);
    Bar(c, q, -w, .005, 0, w, h, .020, true, 1 | 2 | 4 | 8 | 16);
    Leaf(c, q, w, h, .020, .012);
    Ball(g, q.At(w - .07, 1.0, .055), .030, 9, 5);
  };
  Door(s.Left(half, 0, 2.2), .43, 2.03, wood, true);
  Door(s.Right(half, 0, 1.4), .43, 2.03, wood, true);
  Door(s.Right(half, 0, 3.3), .43, 2.03, wood, true);
  // at the end: a picture, a lamp, and a door unlike the others, or only wall
  const Base e = s.Back(0, 0, deep);
  constexpr double w = .50, h = 2.08;
  Writer d = s.Of(Surface::Wood, dark), g = s.Of(Surface::Gloss, kBrass);
  if (marks & 4) {
    Door(e, w, h, dark, false);
    s.Black(e, -w, 0, w, h, .004);
    const Base leaf = Hinged(s, -w, deep - .05, 1.25, 1);
    Bar(d, leaf, .006, .006, -.02, 2 * w - .006, h - .006, .02, true, 0);
    Leaf(d, leaf.On(w, 0, 0), w, h, .020, .012);
  }
  { // it hung askew
    const Base q = e.On(-1.0, 1.62, 0).Roll(marks & 1 ? 0 : .24);
    constexpr double x = .27, y = .34, f = .045;
    Writer m = s.Of(Surface::Gloss, {.50f, .35f, .15f}), c = s.Of(Surface::Picture, {1, 1, 1});
    for (double t : {-1.0, 1.0}) { Bar(m, q, std::min(t * x, t * (x - f)), -y, .002, std::max(t * x, t * (x - f)), y, .040, true, 16); Bar(m, q, -x + f, std::min(t * y, t * (y - f)), .002, x - f, std::max(t * y, t * (y - f)), .038, false, 1 | 2 | 16); }
    Cell(c, q.At(0, 0, .012), q.Dir(x - f, 0, 0), q.Dir(0, -(y - f), 0), q.z, s.r.Int(12), kPictureCols, kPictureRows, .84, .985);
  }
  { // the lamp on the wall beside it burns, or somebody has put it out
    const Base q = e.On(1.0, 1.62, 0);
    const bool out = marks & 2;
    Paint(g, kBrass);
    Lathe(g, q.Tip(kPi / 2), {{.075, 0}, {.075, .012}, {.030, .022}, {0, .024}}, 16);
    Tube(g, q.At(0, 0, .02), q.At(0, 0, .12), .012, .012, 8);
    Tube(g, q.At(0, -.03, .12), q.At(0, .05, .12), .030, .034, 10);
    Writer c = s.Of(Surface::ShadeGlass, out ? Tint{.20f, .19f, .17f} : Tint{1, 1, 1});
    Lathe(c, q.On(0, .13, .12), {{.030, -.085}, {.062, -.050}, {.074, .010}, {.092, .070, .03}, {.112, .092, .05}, {.080, .066, .03}, {.050, 0}}, 14);
    if (!out) s.Glow(q.On(0, .10, .004), .20, .26, {1.f, .72f, .38f}, .30);
  }
  // the lamp
  Writer sh = s.Of(Surface::ShadeGlass, {1, 1, 1});
  Paint(g, kBrass);
  const Base l = s.b.On(0, kLampHigh, -kLampDeep);
  Lathe(sh, l, {{.012, .086}, {.060, .040}, {.070, -.034}, {.087, -.074, .03}, {.122, -.100, .06}, {.128, -.102, .06}, {.098, -.072, .03}, {.079, -.022}, {.058, .074}, {.026, .100}}, 12);
  Tube(g, l.At(0, .10, 0), l.At(0, high - kLampHigh, 0), .008, .008, 6);
}

void SchoolScene(Set& s, int marks) {
  constexpr double half = 1.41, high = 2.70, deep = 4.4, band = 1.12;
  static const Tint lows[] = {{.44f, .55f, .44f}, {.40f, .52f, .60f}, {.80f, .62f, .36f}};
  const int look = s.r.Int(3);
  const Tint cream{.90f, .87f, .79f}, leafT{.24f, .36f, .29f}, iron{.085f, .095f, .09f};
  s.Walls(Surface::Plaster, lows[look], half, deep, 0, band);
  s.Walls(Surface::Plaster, cream, half, deep, band, high);
  s.Flats({Surface::FloorTile, {.95f, .90f, .80f}}, {Surface::Plaster, {.84f, .82f, .76f}}, half, deep, high);
  s.Run(Surface::Wood, {.34f, .22f, .13f}, half, deep, band - .02, band + .03, .022);
  s.Run(Surface::Wood, {.34f, .22f, .13f}, half, deep, 0, .13, .02);
  { // hooks along one side, and a bench under them
    const Base q = s.Left(half, 0, 2.3);
    Writer w = s.Of(Surface::Wood, {.46f, .29f, .16f}), g = s.Of(Surface::Gloss, iron, 1.4);
    Bar(w, q, -1.1, 1.42, 0, 1.1, 1.52, .022, false, 16);
    for (int k = 0; k < 8; ++k) { const double x = -.98 + k * .28; Tube(g, q.At(x, 1.47, .02), q.At(x, 1.44, .09), .008, .008, 5); Tube(g, q.At(x, 1.44, .09), q.At(x, 1.48, .11), .008, .008, 5); for (double top : {0.0, 1.0}) Ball(g, q.At(x, 1.44 + .04 * top, .09 + .02 * top), .0095, 6, 4); }
    Bar(w, q, -1.1, .36, .02, 1.1, .40, .30, false, 0);
    for (double x : {-1.0, 0.0, 1.0}) Bar(w, q, x - .02, 0, .04, x + .02, .36, .28, true, 4 | 8);
    static const Tint coats[] = {{.40f, .12f, .10f}, {.16f, .24f, .34f}, {.44f, .36f, .20f}};
    const Tint t = coats[s.r.Int(3)];
    Hangs(s.t, q.On(-.98 + s.r.Int(8) * .28, 1.47, .10), Worn::Coat, .70, .72, -.098, t, s.r);
  }
  const Base e = s.Back(0, 0, deep);
  Writer w = s.Of(Surface::Wood, leafT), v = s.Of(Surface::Louvre, leafT), g = s.Of(Surface::Gloss, iron, 1.3);
  if (marks & 4) { // stairs that go down, where else there is only wall
    constexpr double x = .62, wide = .60, h = 2.08;
    const Base q = e.On(x, 0, 0);
    for (double t : {-1.0, 1.0}) Bar(w, q, std::min(t * wide, t * (wide + .10)), 0, 0, std::max(t * wide, t * (wide + .10)), h + .10, .05, true, 4 | 16);
    Bar(w, q, -wide, h, 0, wide, h + .10, .05, false, 1 | 2 | 16);
    s.Black(q, -wide, 0, wide, h, .004);
  }
  if (marks & 1) { // the bell that was rung, on the floor
    const Base q = s.b.On(-.42, 0, -2.3).Turned(.5);
    Writer c = s.Of(Surface::Gloss, {.62f, .45f, .17f});
    Lathe(c, q, {{.105, .004}, {.100, .030}, {.080, .075}, {.066, .130}, {.052, .165}, {.020, .182}, {0, .184}}, 20);
    Paint(w, {.26f, .15f, .08f});
    Tube(w, q.At(0, .18, 0), q.At(0, .36, 0), .016, .022, 10);
    Ball(w, q.At(0, .365, 0), .027, 10, 6);
    Paint(w, leafT);
  }
  { // the clock, which stands still
    const Base q = e.On(-.40, 2.22, 0);
    constexpr double r = .40;
    Writer f = s.Of(Surface::Plaster, {.93f, .90f, .80f}), k = s.Of(Surface::Gloss, {.05f, .045f, .05f});
    Lathe(g, q.Tip(kPi / 2), {{r, 0}, {r, .035}, {r * .97, .046}, {r * .90, .039}, {r * .89, .018}}, 28);
    Disc(f, q.At(0, 0, .019), q.z, r * .90, 28);
    for (int i = 0; i < 12; ++i) { const double t = i % 3 ? .006 : .012; Bar(k, q.Roll(-i * kPi / 6), -t, r * .68, .017, t, r * .84, .022, true, 1 | 2 | 4 | 8 | 16); }
    constexpr double minutes = 17 * 60 + 40;
    const auto Hand = [&](double a, double l, double t, double z) { Bar(k, q.Roll(-a), -t, -l * .22, z, t, l, z + .005, true, 16); };
    Hand(std::fmod(minutes, 720) / 720 * 2 * kPi, r * .52, r * .085, .024);
    Hand(std::fmod(minutes, 60) / 60 * 2 * kPi, r * .80, r * .055, .032);
  }
  { // a window: closed up, or with the evening in it
    const Base q = e.On(-.82, 1.22, 0);
    constexpr double x = .36, y = .46;
    Writer f = s.Of(Surface::Wood, cream);
    for (double t : {-1.0, 1.0}) { Bar(f, q, std::min(t * x, t * (x + .07)), -y - .07, 0, std::max(t * x, t * (x + .07)), y + .04, .05, true, 16); Bar(f, q, -x, t > 0 ? y - .03 : -y - .07, 0, x, t > 0 ? y + .04 : -y, t > 0 ? .05 : .09, false, 1 | 2 | 16); }
    if (marks & 2) {
      Writer l = s.Of(Surface::WindowGlass, {1.0f, .62f, .30f});
      Cell(l, q.At(0, -.015, .006), q.Dir(x, 0, 0), q.Dir(0, -y + .015, 0), q.z, 0, 1, 1, .98, .98);
      for (double a : {-.012, .28}) Bar(f, q, -x, a - .012, .004, x, a + .012, .022, false, 1 | 2 | 16);
      Bar(f, q, -.012, -y, .004, .012, y - .03, .024, true, 4 | 8 | 16);
      for (double t : {-1.0, 1.0}) Bar(w, q, std::min(t * (x + .07), t * (x + .25)), -y, .01, std::max(t * (x + .07), t * (x + .25)), y - .03, .045, true, 16);
    } else {
      for (double t : {-1.0, 1.0}) {
        const double x0 = t < 0 ? -x : .003, x1 = t < 0 ? -.003 : x;
        for (double a : {x0, x1 - .04}) Bar(w, q, a, -y, .008, a + .04, y - .03, .036, true, 4 | 8 | 16);
        for (double a : {-y, -.03, y - .07}) Bar(w, q, x0 + .04, a, .008, x1 - .04, a + .04, .034, false, 1 | 2 | 16);
        for (int k = 0; k < 2; ++k) { const double a = k ? .01 : -y + .04, c = k ? y - .07 : -.03; Face(v, {q.At(x0 + .04, a, .02), q.At(x1 - .04, a, .02), q.At(x1 - .04, c, .02), q.At(x0 + .04, c, .02)}, q.z, {x0, -a, x1, -a, x1, -c, x0, -c}, kOne); }
      }
    }
  }
  Writer sh = s.Of(Surface::ShadeGlass, {1, 1, 1});
  const Base l = s.b.On(0, kLampHigh, -kLampDeep);
  Lathe(sh, l, {{0, -.13}, {.07, -.112}, {.115, -.065}, {.13, 0}, {.115, .065}, {.05, .12}}, 16);
  Lathe(g, l, {{.055, .10}, {.055, .13}, {.012, .15}, {.012, high - kLampHigh}}, 10);
}

void MallScene(Set& s, int marks) {
  constexpr double half = 1.41, high = 2.68, deep = 4.8;
  static const Tint walls[] = {{.91f, .84f, .72f}, {.90f, .87f, .76f}, {.91f, .84f, .81f}}, trims[] = {{.28f, .41f, .40f}, {.27f, .36f, .27f}, {.44f, .29f, .31f}}, floors[] = {{.95f, .86f, .74f}, {.91f, .88f, .78f}, {.92f, .82f, .79f}};
  const int look = s.r.Int(3);
  s.Walls(Surface::Plaster, walls[look], half, deep, 0, high);
  s.Flats({Surface::Terrazzo, floors[look]}, {Surface::Panels, {.86f, .85f, .80f}}, half, deep, high);
  s.Run(Surface::Terrazzo, trims[look], half, deep, 0, .16, .015);
  const auto Front = [&](const Base& q, double w, int name) { // a shop with its shutter down
    Writer m = s.Of(Surface::Gloss, trims[look]), l = s.Of(Surface::Louvre, {.60f, .60f, .56f}), b = s.Of(Surface::SignBox, {1, 1, 1});
    for (double t : {-1.0, 1.0}) Bar(m, q, std::min(t * w, t * (w + .08)), 0, 0, std::max(t * w, t * (w + .08)), 2.52, .06, true, 4 | 16);
    Bar(m, q, -w, 1.98, 0, w, 2.52, .06, false, 1 | 2 | 16);
    const int n = 3;
    for (int k = 0; k < n; ++k) { const double a = -w + 2 * w * k / n, c = -w + 2 * w * (k + 1) / n; Face(l, {q.At(a, 0, .012), q.At(c, 0, .012), q.At(c, 1.98, .012), q.At(a, 1.98, .012)}, q.z, {a, 0, c, 0, c, -1.98, a, -1.98}, {.7f, .7f, 1, 1}); }
    b.a = marks & 4 ? 0 : .5f; // burnt out by now
    if (marks & 4) Paint(b, {.42f, .41f, .38f});
    const double u = std::min(w - .06, 1.1);
    Cell(b, q.At(0, 2.25, .0615), q.Dir(u, 0, 0), q.Dir(0, -u / kSignAspect, 0), q.z, name, kSignCols, kSignRows, .99, .96);
  };
  const int name = s.r.Int(20);
  Front(s.Left(half, 0, 2.3), 1.25, name);
  Front(s.Right(half, 0, 2.3), 1.25, name + 2);
  // the gate
  const Base e = s.Back(0, 0, deep);
  constexpr double wide = .84, h = 2.26, r = .055;
  Writer m = s.Of(Surface::Metal, {.26f, .33f, .28f}), g = s.Of(Surface::Gloss, {.62f, .46f, .20f});
  s.Black(e, -wide, 0, wide, h, .004);
  Paint(m, {.17f, .20f, .18f});
  for (double t : {-1.0, 1.0}) Bar(m, e, std::min(t * wide, t * (wide + .09)), 0, 0, std::max(t * wide, t * (wide + .09)), h + .09, .08, true, 4 | 16);
  Bar(m, e, -wide, h, 0, wide, h + .09, .08, false, 1 | 2 | 16);
  Paint(m, {.26f, .33f, .28f});
  for (double t : {-1.0, 1.0}) {
    const Base leaf = marks & 1 ? Hinged(s, t * wide, deep - .06, 1.22, -t) : e.On(t * wide, 0, .04);
    const double x0 = t < 0 ? .004 : -wide + .004, x1 = t < 0 ? wide - .004 : -.004;
    for (double a : {x0, x1 - r}) Bar(m, leaf, a, .008, -.02, a + r, h - .006, .02, true, 0);
    for (double y : {.008, 1.0, h - .006 - r}) Bar(m, leaf, x0 + r, y, -.02, x1 - r, y + r, .02, false, 1 | 2);
    Bar(m, leaf, x0 + r, .06, -.006, x1 - r, 1.0, .006, true, 1 | 2 | 4 | 8);
    for (int k = 1; k < 6; ++k) { const double x = x0 + r + (x1 - x0 - 2 * r) * k / 6; Tube(m, leaf.At(x, 1.05, 0), leaf.At(x, h - .06, 0), .011, .011, 6); }
    Lathe(g, leaf.On((x0 + x1) / 2, .54, .006).Tip(kPi / 2), {{.24, 0}, {.24, .010}, {.20, .010}, {.20, .002}}, 20);
  }
  if (marks & 4) { // and damp has come through the wall on both sides of the gate
    Writer b = s.Of(Surface::MossBed, {.66f, .70f, .56f}, .9);
    for (double t : {-1.0, 1.0}) {
      constexpr int n = 14;
      const Base q = e.On(t * 1.165, .95 + .22 * t, .006);
      double out[2 * n];
      for (double& o : out) o = s.r.Range(.78, 1.0);
      const auto Y = [&](int i) { return out[i % (2 * n)] * .64 * std::sin(kPi * i / n); };
      const auto X = [&](int i) { return out[i % (2 * n)] * .21 * std::cos(kPi * i / n); };
      for (int k = 0; k < n; ++k) Face(b, {q.o, q.At(X(2 * k), Y(2 * k), 0), q.At(X(2 * k + 1), Y(2 * k + 1), 0), q.At(X(2 * k + 2), Y(2 * k + 2), 0)}, q.z,
                                       {0, 0, X(2 * k), Y(2 * k), X(2 * k + 1), Y(2 * k + 1), X(2 * k + 2), Y(2 * k + 2)}, {1, 1, 1, 1});
    }
  }
  if (marks & 2) { // moss has come in over the floor
    Writer b = s.Of(Surface::MossBed, {.80f, .84f, .70f}, .9);
    const struct { double x, d, r; } beds[] = {{-.72, 2.9, .66}, {.66, 4.0, .72}, {.30, 1.9, .42}};
    int rise = 0;
    for (const auto& a : beds) {
      constexpr int n = 18;
      const Base q = s.b.On(a.x, .006 + .003 * rise++, -a.d);
      double out[2 * n];
      for (double& o : out) o = a.r * s.r.Range(.80, 1.0);
      const auto At = [&](int i) { const double t = kPi * i / n; return q.At(out[i % (2 * n)] * std::cos(t), 0, -out[i % (2 * n)] * std::sin(t)); };
      const auto U = [&](int i) { return out[i % (2 * n)] * std::cos(kPi * i / n); };
      const auto V = [&](int i) { return out[i % (2 * n)] * std::sin(kPi * i / n); };
      for (int k = 0; k < n; ++k) Face(b, {q.o, At(2 * k), At(2 * k + 1), At(2 * k + 2)}, {0, 1, 0}, {0, 0, U(2 * k), V(2 * k), U(2 * k + 1), V(2 * k + 1), U(2 * k + 2), V(2 * k + 2)}, {1, 1, 1, 1});
    }
  }
  // a panel of light
  Writer t = s.Of(Surface::TubeLens, {1, 1, 1});
  Paint(m, {.70f, .70f, .66f});
  const Base l = s.b.On(0, high, -kLampDeep - .35);
  Bar(m, l, -.32, -.05, -.62, .32, 0, .62, false, 8);
  for (double x : {-.15, .15}) Tube(t, l.At(x, -.075, -.58), l.At(x, -.075, .58), .018, .018, 8);
}

void StreetScene(Set& s, int marks) {
  constexpr double deep = 4.7, wide = 2.50, top = 2.95;
  static const Tint walls[] = {{.80f, .77f, .66f}, {.50f, .57f, .60f}, {.55f, .60f, .49f}, {.80f, .72f, .48f}}, doors[] = {{.42f, .10f, .085f}, {.09f, .20f, .155f}, {.10f, .15f, .27f}, {.56f, .40f, .12f}};
  const int look = s.r.Int(4), own = s.r.Int(4);
  const Tint trim{.84f, .83f, .78f};
  // night all round, as far as there is room for it
  const auto Out = [&](double d) { return kNear * (1 + kPull * d); };
  const auto Up = [&](double d) { return kSceneEyeHigh + 1.27 * (1 + kPull * d); };
  Writer d = s.Of(Surface::HoleDark, {1, 1, 1});
  constexpr double far = 6.2;
  for (double e : {-1.0, 1.0}) Face(d, {s.b.At(e * Out(0), 0, 0), s.b.At(e * Out(far), 0, -far), s.b.At(e * Out(far), Up(far), -far), s.b.At(e * Out(0), Up(0), 0)}, Norm(s.b.Dir(-e, 0, kNear * kPull)), {0, 0, far, 0, far, -4, 0, -2}, kOne);
  Face(d, {s.b.At(-Out(0), Up(0), 0), s.b.At(Out(0), Up(0), 0), s.b.At(Out(far), Up(far), -far), s.b.At(-Out(far), Up(far), -far)}, Norm({0, -1, 0}), {0, 0, 2, 0, 4, 7, 0, 7}, kOne);
  Face(d, {s.b.At(-Out(far), 0, -far), s.b.At(Out(far), 0, -far), s.b.At(Out(far), Up(far), -far), s.b.At(-Out(far), Up(far), -far)}, s.b.z, {0, 0, 6, 0, 6, -4, 0, -4}, kOne);
  // pavement, grass, and the way to the door
  constexpr double path = .52, px = .42;
  Writer g = s.Of(Surface::Lawn, {.86f, .90f, .74f}), v = s.Of(Surface::Paving, {.86f, .84f, .78f});
  v.a = .1f;
  s.Lay(v, s.b.At(-Out(0), 0, 0), s.b.Dir(2 * Out(0), 0, 0), s.b.Dir(0, 0, -.9), {0, 1, 0}, 0, 0, 3, 1);
  const int n = 6;
  for (int k = 0; k < n; ++k) {
    const double a = .9 + (deep - .9) * k / n, c = .9 + (deep - .9) * (k + 1) / n;
    for (double e : {-1.0, 1.0}) {
      const double in = px + e * path;
      const V3 q[4] = {s.b.At(in, 0, -a), s.b.At(e * Out(a), 0, -a), s.b.At(e * Out(c), 0, -c), s.b.At(in, 0, -c)};
      Face(g, q, {0, 1, 0}, {in, a, e * Out(a), a, e * Out(c), c, in, c}, kOne);
    }
    s.Lay(v, s.b.At(px - path, 0, -a), s.b.Dir(2 * path, 0, 0), s.b.Dir(0, 0, a - c), {0, 1, 0}, 0, a, 1, 1);
  }
  for (double e : {-1.0, 1.0}) { // the corners beside the pavement
    const V3 q[3] = {s.b.At(e * Out(0), 0, 0), s.b.At(e * Out(.9), 0, -.9), s.b.At(e * Out(0), 0, -.9)};
    const uint32_t base = static_cast<uint32_t>(v.b.Verts());
    for (const V3& o : q) v.Push(o, {0, 1, 0}, o.x, o.z);
    if (Dot(Cross(Sub(q[1], q[0]), Sub(q[2], q[0])), {0, 1, 0}) >= 0) v.b.idx.insert(v.b.idx.end(), {base, base + 1, base + 2});
    else v.b.idx.insert(v.b.idx.end(), {base, base + 2, base + 1});
  }
  { // hedges on both sides
    Writer h = s.Of(Surface::Hedge, {.74f, .84f, .62f});
    for (double e : {-1.0, 1.0}) for (int k = 0; k < 3; ++k) { const double a = 1.3 + k * 1.3, x = Out(a) - .40; Bar(h, s.b, std::min(e * x, e * (x + .36)), 0, -a - 1.31, std::max(e * x, e * (x + .36)), .92, -a, false, 4); }
  }
  // the house
  const Base e = s.Back(0, 0, deep);
  Writer w = s.Of(Surface::Siding, walls[look]), t = s.Of(Surface::Wood, trim), c = s.Of(Surface::ConcreteWall, {.60f, .58f, .54f});
  constexpr double dx = px, dw = .47, dh = 2.18, step = .16;
  Bar(c, e, -wide, 0, 0, wide, step + .05, .03, false, 1 | 2 | 4 | 16);
  for (int k = 0; k < 4; ++k) { const double a = -wide + 2 * wide * k / 4, z = -wide + 2 * wide * (k + 1) / 4; Face(w, {e.At(a, .2, 0), e.At(z, .2, 0), e.At(z, top, 0), e.At(a, top, 0)}, e.z, {a, -.2, z, -.2, z, -top, a, -top}, kOne); }
  { // its eaves and the slope over them
    Writer r = s.Of(Surface::Shingle, {.34f, .33f, .33f});
    Bar(t, e, -wide + .10, top - .22, 0, wide - .10, top - .04, .34, false, 1 | 2 | 16);
    const V3 slope = Norm(s.b.Dir(0, 1.2, .78));
    Face(r, {e.At(-wide + .12, top - .06, .42), e.At(wide - .12, top - .06, .42), e.At(wide + .06, top + .80, -.90), e.At(-wide - .06, top + .80, -.90)}, slope, {0, 1.58, 2 * wide, 1.58, 2 * wide, 0, 0, 0}, kOne);
  }
  { // the front door, up one step
    const Base q = e.On(dx, step, 0);
    Bar(c, s.b, dx - .72, 0, -deep, dx + .72, step, -deep + .62, false, 4 | 16);
    for (double k : {-1.0, 1.0}) Bar(t, q, std::min(k * dw, k * (dw + .10)), 0, 0, std::max(k * dw, k * (dw + .10)), dh + .10 - step, .06, true, 4 | 16);
    Bar(t, q, -dw, dh - step, 0, dw, dh + .10 - step, .06, false, 1 | 2 | 16);
    const bool open = marks & 2;
    const double h = dh - step;
    if (open) s.Black(q, -dw, 0, dw, h, .004);
    Base leaf = open ? Hinged(s, dx + dw, deep - .06, 1.30, -1) : q.On(dw, 0, .025);
    if (open) leaf.o.y = step;
    Writer p = s.Of(Surface::Wood, doors[own], .95), o = s.Of(Surface::Gloss, kBrass);
    Bar(p, leaf, -2 * dw + .006, .006, -.02, -.006, h - .006, .02, true, 0);
    Paint(p, doors[own], 1.05);
    for (double x : {-1.5 * dw + .02, -.5 * dw - .02}) for (double y : {.46, 1.22}) Panel(p, leaf.On(x, y, .020), .15, .29, .012);
    Ball(o, leaf.At(-2 * dw + .09, .98, .055), .032, 9, 5);
  }
  { // a window beside it
    const Base q = e.On(-1.22, 1.50, 0);
    constexpr double u = .56, y = .56;
    Writer p = s.Of(Surface::Panes, marks & 4 ? Tint{1.0f, .74f, .40f} : Tint{.62f, .64f, .66f});
    p.a = marks & 4 ? .95f : 0.f;
    Cell(p, q.At(0, 0, .020), q.Dir(u, 0, 0), q.Dir(0, -y, 0), q.z, s.r.Int(6), kPaneCols, kPaneRows, .97, .97);
    for (double k : {-1.0, 1.0}) Bar(t, q, std::min(k * u, k * (u + .09)), -y, 0, std::max(k * u, k * (u + .09)), y, .06, true, 4 | 8 | 16);
    Bar(t, q, -u - .10, y - .01, 0, u + .10, y + .10, .075, false, 16);
    Bar(t, q, -u - .12, -y - .07, 0, u + .12, -y + .01, .10, false, 16);
    Bar(t, q, -u, -.018, .018, u, .018, .045, false, 1 | 2 | 16);
    Bar(t, q, -.014, .018, .018, .014, y - .01, .040, true, 4 | 8 | 16);
  }
  { // the letterbox by the pavement: its side to the window, its flag on it
    const Base q = s.b.On(-.62, 0, -1.55);
    Writer p = s.Of(Surface::Timber, {.60f, .54f, .46f}), o = s.Of(Surface::Gloss, {.50f, .51f, .50f});
    Bar(p, q, -.045, 0, -.045, .045, .96, .045, true, 4 | 8);
    constexpr double u = .105, x = .24, y0 = .96, y1 = 1.11;
    Bar(o, q, -x, y0, -u, x, y1, u, false, 8);
    constexpr int sides = 8;
    for (int k = 0; k < sides; ++k) {
      const double a = kPi * k / sides, z = kPi * (k + 1) / sides;
      const V3 na = q.Dir(0, std::sin(a), std::cos(a)), nz = q.Dir(0, std::sin(z), std::cos(z));
      const V3 l[4] = {q.At(-x, y1 + u * std::sin(a), u * std::cos(a)), q.At(x, y1 + u * std::sin(a), u * std::cos(a)), q.At(x, y1 + u * std::sin(z), u * std::cos(z)), q.At(-x, y1 + u * std::sin(z), u * std::cos(z))};
      const V3 m[4] = {na, na, nz, nz};
      for (int i = 0; i < 4; ++i) o.Push(l[i], m[i], i == 1 || i == 2 ? x : -x, (i > 1 ? z : a) * u);
      o.Close(l[0], l[1], l[2], Norm(Add(na, nz)));
    }
    for (double k : {-1.0, 1.0}) Lathe(o, q.On(k * x, y1, 0).Roll(-k * kPi / 2), {{u, 0}, {0, .001}}, 16);
    Paint(o, {.70f, .085f, .060f});
    // it lies along the box, or stands
    const Base f = q.On(.02, y1 - .02, u + .006).Roll(marks & 1 ? 0 : -kPi / 2);
    Bar(o, f, -.013, -.012, -.003, .013, .27, .004, true, 0);
    Bar(o, f, .013, .16, -.003, .10, .27, .004, false, 1);
  }
}

} // namespace

void PressScene(double& x, double& y, double& deep) {
  const double g = 1 / (1 + kPull * deep);
  x *= g;
  y = kSceneEyeHigh + (y - kSceneEyeHigh) * g;
  deep *= (1 - kPull * kSceneEye) * g;
}

Piece BuildCourtScene(const Level& L, int stage, const court::Show& show) {
  Piece out;
  const Bay& o = L.bays[static_cast<size_t>(L.stages[static_cast<size_t>(stage)])];
  const Base b = FaceOf(o);
  if (show.scene < 0) {
    FramePiece(out, b, 0, true);
    Drawn(out, b, 0, Hash(o.look, static_cast<uint32_t>(show.marks), 103), 0, 0);
    return out;
  }
  FramePiece(out, b, 0, false); // no glass in it: it can be climbed through
  Aside(out, b, 0, Hash(o.look, 1, 104), -.24);
  Set s(o.at - o.n * court::kWall, o.n, Hash(o.look, static_cast<uint32_t>(show.scene), 105));
  switch (static_cast<Scene>(show.scene)) {
    case Scene::Tunnel: TunnelScene(s, show.marks); break;
    case Scene::Inn: InnScene(s, show.marks); break;
    case Scene::School: SchoolScene(s, show.marks); break;
    case Scene::Mall: MallScene(s, show.marks); break;
    case Scene::Street: StreetScene(s, show.marks); break;
    case Scene::Yellow: YellowScene(s, show.marks); break;
    case Scene::Garage: GarageScene(s, show.marks); break;
    case Scene::Pools: PoolsScene(s, show.marks); break;
    case Scene::Stairs: StairsScene(s, show.marks, show.how); break;
    case Scene::Sea: SeaScene(s, show.marks, show.how); break;
    case Scene::Train: TrainScene(s, show.marks, show.how); break;
    case Scene::Airport: AirportScene(s, show.marks, show.how); break;
    case Scene::Museum: MuseumScene(s, show.marks, show.how); break;
  }
  s.Into(out);
  Settle(out);
  return out;
}
Piece BuildCourtScenes(const Level& L, const court::State& state, int yard) {
  Piece out;
  for (int k : L.yards[static_cast<size_t>(yard)].stages) {
    const Piece one = BuildCourtScene(L, k, state.shows[static_cast<size_t>(k)]);
    for (int j = 0; j < kSurfaces; ++j) {
      const Buffer& from = one.surf[static_cast<size_t>(j)];
      Buffer& to = out.surf[static_cast<size_t>(j)];
      const uint32_t base = static_cast<uint32_t>(to.Verts());
      to.pos.insert(to.pos.end(), from.pos.begin(), from.pos.end());
      to.nrm.insert(to.nrm.end(), from.nrm.begin(), from.nrm.end());
      to.uv0.insert(to.uv0.end(), from.uv0.begin(), from.uv0.end());
      to.uv1.insert(to.uv1.end(), from.uv1.begin(), from.uv1.end());
      to.col.insert(to.col.end(), from.col.begin(), from.col.end());
      for (uint32_t i : from.idx) to.idx.push_back(base + i);
    }
  }
  Settle(out);
  return out;
}

ChunkBuild BuildCourtChunk(const Level& L, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[0] = out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const court::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.solid || s.kind == court::Niche) continue;
    const Finish f = FinishOf(L, k);
    const double turn = s.kind == court::Folded ? 0 : s.p.size() == 4 ? std::atan2(s.p[1].z - s.p[0].z, s.p[1].x - s.p[0].x) : 0;
    LayFlat(out.main, L.map, k, s.kind == court::Folded, f.floor, f.ceiling, turn, nullptr, L.floor[static_cast<size_t>(k)]);
    if (s.kind == court::Yard) { YardBeams(out.main, s); MossGround(out.main, L.map, k, f.floor); }
    if (s.kind == court::Stone) PathEdges(out.main, L.map, k);
    if (s.kind == court::Hall || s.kind == court::Cell || s.kind == court::Odd || s.kind == court::Front) {
      const bool hall = s.kind == court::Hall;
      AgeCeiling(out.main, L.map, k, 26, .42);
      AgeFloor(out.main, L.map, k, 20, .36);
      Litter(out.main, L.map, k, hall ? 26 : 15, {kSheetNote, kSheetLetter, kSheetPostcard, kSheetCard, kSheetCrumpled, kSheetNews, kSheetPhoto, kSheetReceipt}, 813);
    }
  }
  for (int k : c.sides) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
    const int kind = L.map.shapes[static_cast<size_t>(s.shape)].kind;
    if (kind == court::Niche) continue;
    const Finish f = FinishOf(L, s.shape);
    DressWall(out, L.map, k, f.wall, HolesOf(L, s), kind == court::Folded);
    OnTheWall(out.main, L, k, f, c.props);
  }
  for (int k : d.bays) { BayPiece(out, L, L.bays[static_cast<size_t>(k)]); BayGreens(out.main, L, L.bays[static_cast<size_t>(k)]); }
  for (int k : d.openings) Casing(out.main, L, L.openings[static_cast<size_t>(k)]);
  for (int k : c.props) Furnish(out, L, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, L, k);
  Settle(out.main);
  return out;
}

} // namespace mesh
} // namespace yr
