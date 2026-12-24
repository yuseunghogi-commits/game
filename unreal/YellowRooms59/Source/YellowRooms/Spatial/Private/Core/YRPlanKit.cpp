#include "YRPlanKit.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace yr {
namespace kit {

P2 Lot::U() const { return {std::cos(turn), std::sin(turn)}; }
P2 Lot::At(double u, double v) const { const P2 e = U(); return o + e * u + plan::Left(e) * v; }
Poly Lot::Shape(double by) const { return {At(u0 + by, v0 + by), At(u1 - by, v0 + by), At(u1 - by, v1 - by), At(u0 + by, v1 - by)}; }

Kit::Kit(plan::Plan& plan, Rng& rng) : M(plan), r(rng), nx(static_cast<int>(plan.w / kCell)), nz(static_cast<int>(plan.d / kCell)), top(static_cast<size_t>(nx) * nz, -1) {}

int Kit::CellOf(P2 q) const {
  const int i = static_cast<int>(std::floor(q.x / kCell)), j = static_cast<int>(std::floor(q.z / kCell));
  return i < 0 || j < 0 || i >= nx || j >= nz ? -1 : j * nx + i;
}

int Kit::Lay(Poly p, int kind, int zone, double height) {
  plan::Shape s;
  s.p = std::move(p);
  s.kind = kind;
  s.zone = zone;
  s.height = height;
  const int id = static_cast<int>(M.shapes.size());
  Over(s.p, [&](int c) { top[static_cast<size_t>(c)] = id; });
  return M.Add(std::move(s));
}

void Kit::Fill(Poly p, int zone) {
  plan::Shape s;
  s.p = std::move(p);
  s.zone = zone;
  s.height = 0;
  s.solid = true;
  const int id = static_cast<int>(M.shapes.size());
  Over(s.p, [&](int c) { top[static_cast<size_t>(c)] = id; });
  M.Add(std::move(s));
}

int Kit::AddRoom(const Lot& lot, int kind, int zone, double height, int within) {
  Room o;
  o.lot = lot.Inset(kHalfWall);
  o.kind = kind;
  o.zone = zone;
  o.within = within;
  o.shape = Lay(o.lot.Shape(), kind, zone, height);
  rooms.push_back(o);
  return static_cast<int>(rooms.size()) - 1;
}

void Kit::AddWay(P2 a, P2 b, double w, int kind, int zone, double height) {
  Lay(plan::Strip(a, b, w), kind, zone, height);
  ways.push_back({a, b, w, kind, zone});
}

// ------------------------------------------------------------------ dividing a block
void Kit::Split(const Lot& l, double most, double least, double stop, const std::function<void(const Lot&)>& piece) {
  const double w = l.W(), d = l.D();
  const bool fits = w <= most && d <= most;
  if (fits || (w <= most * 1.5 && d <= most * 1.5 && r.Chance(stop)) || (w < 2 * least && d < 2 * least)) { piece(l); return; }
  const bool across = w >= 2 * least && (d < 2 * least || (w > d ? r.Chance(.85) : r.Chance(.15)));
  const double t = r.Range(.3, .7);
  if (across) {
    const double c = l.u0 + std::min(w - least, std::max(least, w * t));
    Split(l.Part(l.u0, l.v0, c, l.v1), most, least, stop, piece);
    Split(l.Part(c, l.v0, l.u1, l.v1), most, least, stop, piece);
  } else {
    const double c = l.v0 + std::min(d - least, std::max(least, d * t));
    Split(l.Part(l.u0, l.v0, l.u1, c), most, least, stop, piece);
    Split(l.Part(l.u0, c, l.u1, l.v1), most, least, stop, piece);
  }
}

void Kit::Divide(const Lot& lot, const Bands& how, int zone, const std::function<void(const Lot&)>& fill) {
  // worked out along a and across b; turned back when it is laid
  const bool along = lot.W() >= lot.D() ? r.Chance(.72) : r.Chance(.28);
  const double A0 = along ? lot.u0 : lot.v0, A1 = along ? lot.u1 : lot.v1, B0 = along ? lot.v0 : lot.u0, B1 = along ? lot.v1 : lot.u1;
  const auto Piece = [&](double a0, double b0, double a1, double b1) { return along ? lot.Part(a0, b0, a1, b1) : lot.Part(b0, a0, b1, a1); };
  const auto Lane = [&](double a0, double b0, double a1, double b1) { // a corridor; its walls are inside its share
    const Lot l = Piece(a0, b0, a1, b1).Inset(kHalfWall);
    const bool lengthwise = l.W() >= l.D();
    const double um = (l.u0 + l.u1) / 2, vm = (l.v0 + l.v1) / 2;
    if (lengthwise) AddWay(l.At(l.u0, vm), l.At(l.u1, vm), l.D(), how.kind, zone, how.height);
    else AddWay(l.At(um, l.v0), l.At(um, l.v1), l.W(), how.kind, zone, how.height);
  };
  struct Span { double from, to, gap; }; // `gap`: the corridor after it
  const auto Runs = [&](double from, double to, double least, double most, double chance, double g0, double g1) {
    std::vector<Span> out;
    double t = from;
    while (to - t > .01) {
      double l = r.Range(least, most), g = r.Chance(chance) ? r.Range(g0, g1) : 0;
      if (to - t - l - g < least * .8) { l = to - t; g = 0; }
      out.push_back({t, t + l, g});
      t += l + g;
    }
    return out;
  };
  std::vector<Span> rows = Runs(B0, B1, how.band0, how.band1, 1, how.cor0, how.cor1);
  const std::vector<Span> cols = Runs(A0, A1, how.block0, how.block1, how.cross, how.cor0, how.cor1);
  if (rows.size() == 1 && rows[0].to - rows[0].from > how.band0 + how.cor0) { rows[0].to -= how.cor1; rows[0].gap = how.cor1; } // at least one
  std::vector<uint8_t> before(rows.size(), 0);
  for (size_t i = 0; i < cols.size(); ++i) {
    const Span& c = cols[i];
    const double next = c.to + c.gap;
    std::vector<uint8_t> now(rows.size(), 0);
    double b = rows[0].from;
    for (size_t k = 0; k < rows.size(); ++k) {
      const bool last = k + 1 == rows.size();
      now[k] = rows[k].gap > 0 && !r.Chance(how.drop);
      if (rows.size() < 3 && rows[k].gap > 0) now[k] = 1;
      if (!last && !now[k]) continue; // these rooms go on over where it would have been
      const double e = now[k] ? rows[k].to : rows[k].to + rows[k].gap;
      // the corridor across at the end of this run stands beside it, or is given to it
      const bool cross = c.gap > 0 && !r.Chance(how.drop * .8);
      fill(Piece(c.from, b, cross ? c.to : next, e));
      if (cross) Lane(c.to, b - (k > 0 && b > B0 + .01 ? kHalfWall * 2 + .2 : 0), next, std::min(B1, e + (now[k] ? kHalfWall * 2 + .2 : 0)));
      if (now[k]) Lane(before[k] ? c.from - kHalfWall * 2 - .2 : c.from, rows[k].to, next, rows[k].to + rows[k].gap);
      b = rows[k].to + rows[k].gap;
    }
    before = now;
  }
}

Lot Kit::Rings(const Lot& lot, int count, double wide, double wall, int kind, int zone, double height) {
  Lot l = lot;
  for (int k = 0; k < count; ++k) {
    Lay(l.Shape(), kind, zone, height);
    const Lot in = l.Inset(wide);
    Fill(in.Shape(), zone);
    const double c = wide / 2;
    const P2 q[4] = {l.At(l.u0 + c, l.v0 + c), l.At(l.u1 - c, l.v0 + c), l.At(l.u1 - c, l.v1 - c), l.At(l.u0 + c, l.v1 - c)};
    for (int s = 0; s < 4; ++s) ways.push_back({q[s], q[(s + 1) % 4], wide, kind, zone});
    l = in.Inset(wall);
  }
  return l;
}

void Kit::Avenue(P2 at, double turn, double length, double wide, int kind, int zone, double height) {
  std::vector<P2> line{at};
  P2 q = at;
  for (double gone = 0; gone < length;) {
    const double l = r.Range(16, 38);
    const P2 to = q + P2{std::cos(turn), std::sin(turn)} * l;
    if (to.x < 12 || to.z < 12 || to.x > M.w - 12 || to.z > M.d - 12) break;
    line.push_back(to);
    q = to;
    gone += l;
    const double bend = r.Range(.12, .42);
    turn += r.Chance(.5) ? bend : -bend;
  }
  if (line.size() < 2) return;
  for (size_t k = 0; k + 1 < line.size(); ++k) Fill(plan::Strip(line[k], line[k + 1], wide + 4 * kHalfWall, 2 * kHalfWall), zone);
  for (size_t k = 0; k + 1 < line.size(); ++k) AddWay(line[k], line[k + 1], wide, kind, zone, height);
  for (size_t k = 1; k + 1 < line.size(); ++k) { const P2 e = line[k + 1] - line[k]; Lay(plan::Regular(line[k], wide / 2, 10, std::atan2(e.z, e.x)), kind, zone, height); }
}

// ------------------------------------------------------------------ folded passages
void Kit::Folds(int count, int kind, int foldKind, double height, const std::function<bool(const Poly&)>& free) {
  std::vector<plan::Fold> found;
  if (ways.empty()) return;
  for (int t = 0; t < 30000 && static_cast<int>(found.size()) < count; ++t) {
    // beside a corridor, its mouths towards it or on past it
    const Way& w = ways[static_cast<size_t>(r.Int(static_cast<int>(ways.size())))];
    if (w.kind != kind) continue;
    const P2 e = plan::Unit(w.b - w.a), n = plan::Left(e) * (r.Chance(.5) ? 1 : -1), m = w.a + (w.b - w.a) * r();
    plan::Fold f;
    const double off = w.w / 2 + r.Range(4.2, 7);
    f.x = m.x + n.x * off;
    f.z = m.z + n.z * off;
    f.turn = std::atan2(n.z, n.x) + (r.Chance(.5) ? kPi : 0);
    if (f.x < 16 || f.z < 16 || f.x > M.w - 16 || f.z > M.d - 16) continue;
    bool ok = true;
    for (const plan::Fold& o : found) ok = ok && std::hypot(f.x - o.x, f.z - o.z) > 46;
    if (!ok || !free(plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU + 3, 2 * plan::kFoldHalfV + 2, f.turn))) continue;
    double reach[2] = {0, 0};
    for (int k = 0; k < 2; ++k) {
      const double s = k ? 1 : -1;
      for (double g = .4; g < 9 && reach[k] == 0; g += .25) {
        bool in = true;
        for (double c : {-.55, 0.0, .55}) { const int o = Open(plan::FromFold(f, {s * (plan::kFoldMouth + g), s * plan::kFoldPitch + c})); in = in && o >= 0 && M.shapes[static_cast<size_t>(o)].kind == kind; }
        if (in) reach[k] = g + .3;
      }
    }
    if (reach[0] == 0 || reach[1] == 0) continue;
    const int o = Open(m), zone = o >= 0 ? M.shapes[static_cast<size_t>(o)].zone : 0;
    Fill(plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU, 2 * plan::kFoldHalfV + 4 * kHalfWall, f.turn), zone);
    P2 mouth[2][2];
    for (int k = 0; k < 2; ++k) {
      const double s = k ? 1 : -1;
      mouth[k][0] = plan::FromFold(f, {s * plan::kFoldMouth, s * plan::kFoldPitch});
      mouth[k][1] = plan::FromFold(f, {s * (plan::kFoldMouth + reach[k]), s * plan::kFoldPitch});
      if (reach[k] > .9) Fill(plan::Strip(mouth[k][0], plan::FromFold(f, {s * (plan::kFoldMouth + reach[k] - .55), s * plan::kFoldPitch}), plan::kFoldWidth + 4 * kHalfWall), zone);
    }
    for (Poly& p : plan::FoldShapes(f)) Lay(std::move(p), foldKind, zone, height);
    for (int k = 0; k < 2; ++k) AddWay(mouth[k][0], mouth[k][1], plan::kFoldWidth, kind, zone, height);
    kept.push_back(plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU + 1.2, 2 * plan::kFoldHalfV + 1, f.turn));
    found.push_back(f);
  }
  std::vector<int> left;
  for (size_t k = 0; k < found.size(); ++k) left.push_back(static_cast<int>(k));
  while (left.size() > 1) {
    const int a = left.front();
    left.erase(left.begin());
    size_t pick = 0;
    double most = -1;
    for (size_t k = 0; k < left.size(); ++k) {
      const plan::Fold& p = found[static_cast<size_t>(a)];
      const plan::Fold& q = found[static_cast<size_t>(left[k])];
      const double d = std::min(std::hypot(p.x - q.x, p.z - q.z), 260.0) + r.Range(0, 40);
      if (d > most) { most = d; pick = k; }
    }
    const int b = left[pick];
    left.erase(left.begin() + static_cast<std::ptrdiff_t>(pick));
    if (std::hypot(found[static_cast<size_t>(a)].x - found[static_cast<size_t>(b)].x, found[static_cast<size_t>(a)].z - found[static_cast<size_t>(b)].z) < 70) continue;
    found[static_cast<size_t>(a)].to = b;
    found[static_cast<size_t>(b)].to = a;
  }
  M.folds.clear(); // one without a partner stays an ordinary bend
  std::vector<int> now(found.size(), -1);
  for (size_t k = 0; k < found.size(); ++k) if (found[k].to >= 0) { now[k] = static_cast<int>(M.folds.size()); M.folds.push_back(found[k]); }
  for (plan::Fold& f : M.folds) f.to = now[static_cast<size_t>(f.to)];
}

// ------------------------------------------------------------------ joining up
// A space is what a body can walk about in: two rooms with only a crack between them are two.
void Kit::Label(bool shut) {
  if (finished_ != M.shapes.size()) Finish();
  std::vector<uint8_t> can = Passable();
  if (shut) for (const Gap& g : gaps) if (g.shut) Over(M.shapes[static_cast<size_t>(g.shape)].p, [&](int c) { can[static_cast<size_t>(c)] = 0; });
  spaceOf.assign(top.size(), -1);
  spaces.clear();
  struct Brief { int kind, zone, room; bool solid; };
  std::vector<Brief> brief(M.shapes.size()); // what is asked for of a shape, side by side
  for (size_t k = 0; k < brief.size(); ++k) brief[k] = {M.shapes[k].kind, M.shapes[k].zone, -1, M.shapes[k].solid};
  for (size_t k = 0; k < rooms.size(); ++k) brief[static_cast<size_t>(rooms[k].shape)].room = static_cast<int>(k);
  const auto IsOpen = [&](int c) { const int s = top[static_cast<size_t>(c)]; return s >= 0 && !brief[static_cast<size_t>(s)].solid; };
  constexpr int kKinds = 32;
  std::vector<int> count, todo;
  const int about[8] = {-1, 1, -nx, nx, -nx - 1, -nx + 1, nx - 1, nx + 1};
  for (size_t s = 0; s < top.size(); ++s) {
    if (!can[s]) continue; // or already belongs to one
    const int id = static_cast<int>(spaces.size());
    count.assign(kKinds, 0);
    Space sp;
    todo.assign(1, static_cast<int>(s));
    can[s] = 0;
    while (!todo.empty()) {
      const int c = todo.back();
      todo.pop_back();
      spaceOf[static_cast<size_t>(c)] = id;
      ++sp.cells;
      const Brief& o = brief[static_cast<size_t>(top[static_cast<size_t>(c)])];
      if (++count[static_cast<size_t>(o.kind & (kKinds - 1))] > (sp.kind < 0 ? 0 : count[static_cast<size_t>(sp.kind)])) { sp.kind = o.kind; sp.zone = o.zone; }
      if (sp.room < 0) sp.room = o.room;
      for (int q : {c - 1, c + 1, c - nx, c + nx}) { // passable cells keep clear of the edge of the map
        if (!can[static_cast<size_t>(q)]) continue;
        can[static_cast<size_t>(q)] = 0;
        todo.push_back(q);
      }
    }
    spaces.push_back(sp);
  }
  // the floor along the walls goes with what is beside it
  std::vector<std::pair<int, int>> add;
  std::vector<int> bare;
  for (int c = nx + 1; c + nx + 1 < static_cast<int>(top.size()); ++c) if (spaceOf[static_cast<size_t>(c)] < 0 && IsOpen(c)) bare.push_back(c);
  for (int ring = 0; ring < 3; ++ring) {
    add.clear();
    for (int c : bare) {
      if (spaceOf[static_cast<size_t>(c)] >= 0) continue;
      for (int k : about) if (const int o = spaceOf[static_cast<size_t>(c + k)]; o >= 0) { add.push_back({c, o}); break; }
    }
    for (const auto& e : add) spaceOf[static_cast<size_t>(e.first)] = e.second;
  }
}

void Kit::Finish() {
  M.Finish();
  finished_ = M.shapes.size();
}

std::vector<Slit> Slits(const plan::Plan& m, const std::function<bool(int)>& stays) {
  const auto Bin = [](double v) { return static_cast<int64_t>(std::floor(v * 2)); };
  std::map<std::pair<int64_t, int64_t>, std::vector<P2>> ends;
  for (const plan::Side& s : m.sides) if (s.y0 <= 0) for (P2 q : {s.a, s.b}) ends[{Bin(q.x), Bin(q.z)}].push_back(q);
  std::vector<Slit> out;
  for (const auto& own : ends)
    for (P2 a : own.second)
      for (int64_t i = -1; i <= 1; ++i) for (int64_t j = -1; j <= 1; ++j) {
        const auto near = ends.find({own.first.first + i, own.first.second + j});
        if (near == ends.end()) continue;
        for (P2 b : near->second) {
          const double d = plan::Length(b - a);
          if (d < .003 || d > .36 || a.x > b.x || (a.x == b.x && a.z >= b.z)) continue; // each once
          const P2 u = plan::Unit(b - a), v = plan::Left(u);
          bool open = true;
          for (double t : {.15, .5, .85}) for (double k : {-.12, -.03, .03, .12}) open = open && m.FloorAt(a + u * (d * t) + v * k) >= 0;
          if (!open) continue;
          const plan::Shape& s = m.shapes[static_cast<size_t>(m.FloorAt(a + u * (d / 2) + v * .05))];
          if (!stays || !stays(s.kind)) out.push_back({plan::Strip(a - u * .02, b + u * .02, .14), s.zone});
        }
      }
  return out;
}
void Kit::Mend() {
  Finish();
  for (Slit& c : Slits(M, stays)) Fill(std::move(c.piece), c.zone);
}

void Kit::Abut() {
  constexpr double kMost = .2;
  struct Bounds { double x0, z0, x1, z1; };
  std::vector<Bounds> at;
  for (const plan::Shape& s : M.shapes) {
    Bounds b{1e9, 1e9, -1e9, -1e9};
    for (P2 q : s.p) b = {std::min(b.x0, q.x), std::min(b.z0, q.z), std::max(b.x1, q.x), std::max(b.z1, q.z)};
    at.push_back(b);
  }
  for (size_t s = 0; s < M.shapes.size(); ++s) {
    plan::Shape& o = M.shapes[s];
    if (o.solid || o.p.size() != 4) continue;
    double deep[4] = {}, over[4] = {}; // of each of its sides: how far inside, along how much of it (a hall can be laid in pieces)
    for (size_t j = 0; j < s; ++j) {
      const plan::Shape& room = M.shapes[j];
      if (room.solid || room.height < o.height + 1e-6 || at[j].x0 > at[s].x1 || at[j].x1 < at[s].x0 || at[j].z0 > at[s].z1 || at[j].z1 < at[s].z0) continue;
      for (size_t k = 0; k < 4; ++k)
        for (size_t i = 0; i < room.p.size(); ++i) {
          const P2 a = o.p[k], b = o.p[(k + 1) % 4], c = room.p[i], wall = room.p[(i + 1) % room.p.size()] - c, u = plan::Unit(wall);
          if (Dot(plan::Unit(b - a), u) > -.999999) continue;
          const double in = Dot(a - c, plan::Left(u)), l = std::min(Dot(a - c, u), plan::Length(wall)) - std::max(Dot(b - c, u), 0.0);
          if (in < 1e-6 || in > kMost || l < 1e-6 || (over[k] > 0 && std::fabs(in - deep[k]) > 1e-6)) continue;
          deep[k] = in;
          over[k] += l;
        }
    }
    for (size_t k = 0; k < 4; ++k) {
      P2 &a = o.p[k], &b = o.p[(k + 1) % 4];
      const P2 back = plan::Left(plan::Unit(b - a)) * deep[k];
      if (deep[k] <= 0 || over[k] < plan::Length(b - a) - .03) continue;
      a = a + back;
      b = b + back;
    }
  }
  finished_ = 0;
}

void Kit::Join(int doorKind, double doorHigh, const std::function<Rule(const Space&, const Space&, const Kit&)>& rule) {
  Finish(); // the walls as they stand without a doorway
  Label(true);
  const auto SpaceAt = [&](P2 q) { const int c = CellOf(q); return c < 0 ? -1 : spaceOf[static_cast<size_t>(c)]; };
  // ground that must stay whole, by 8 m bins
  constexpr double kBin = 8;
  const int bx = static_cast<int>(M.w / kBin) + 1, bz = static_cast<int>(M.d / kBin) + 1;
  std::vector<std::vector<Poly>> taken(static_cast<size_t>(bx) * bz);
  const auto Bins = [&](const Poly& p, auto fn) {
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
    for (int j = std::max(0, static_cast<int>(z0 / kBin)); j <= std::min(bz - 1, static_cast<int>(z1 / kBin)); ++j)
      for (int i = std::max(0, static_cast<int>(x0 / kBin)); i <= std::min(bx - 1, static_cast<int>(x1 / kBin)); ++i) fn(taken[static_cast<size_t>(j) * bx + i]);
  };
  const auto Take = [&](const Poly& p) { Bins(p, [&](std::vector<Poly>& b) { b.push_back(p); }); };
  const auto Taken = [&](const Poly& p) { bool hit = false; Bins(p, [&](std::vector<Poly>& b) { for (const Poly& o : b) hit = hit || plan::Meet(p, o); }); return hit; };
  for (const Poly& p : kept) Take(p);

  // where only a wall parts two of them
  struct Pair { int a, b; std::vector<Gap> can; int met = 0; Rule rule; double key = 0; };
  std::map<std::pair<int, int>, size_t> index;
  std::vector<Pair> pairs;
  const std::vector<plan::Side> bare = M.sides;
  const auto Probe = [&](double most, const std::function<bool(int)>& of) {
    for (const plan::Side& s : bare) {
      const double l = plan::Length(s.b - s.a);
      if (s.y0 > 0 || l < 1.25) continue;
      const P2 e = plan::Unit(s.b - s.a), n = s.n * -1;
      const int a = SpaceAt((s.a + s.b) * .5 + s.n * .3);
      if (a < 0 || !of(a)) continue;
      const int tries = 1 + static_cast<int>(l / 2.5);
      for (int t = 0; t < tries; ++t) {
        const double least = std::abs(n.x * n.z) > .01 ? 1.16 : 1.1;
        double w = least;
        const double at = r.Range(w / 2 + .1, l - w / 2 - .1);
        const P2 p = s.a + e * at;
        const auto Clear = [&](double g) { // all across, or the end of a wall would stand in the doorway
          const P2 o = p + n * g;
          if (M.FloorAt(o) < 0) return false;
          for (double x = w / 2 + .02; x > .05; x -= .12) if (M.FloorAt(o + e * x) < 0 || M.FloorAt(o - e * x) < 0) return false;
          return true;
        };
        double g = .1;
        while (g < most && !Clear(g)) g += .1;
        if (g >= most) continue;
        const int b = SpaceAt(p + n * (g + .35));
        if (b < 0 || b == a || SpaceAt(p + n * (g + .8)) != b || SpaceAt(p - n * .8) != a) continue;
        const auto key = std::make_pair(std::min(a, b), std::max(a, b));
        auto it = index.find(key);
        if (it == index.end()) {
          Pair np;
          np.a = key.first;
          np.b = key.second;
          np.rule = rule(spaces[static_cast<size_t>(np.a)], spaces[static_cast<size_t>(np.b)], *this);
          it = index.emplace(key, pairs.size()).first;
          pairs.push_back(std::move(np));
        }
        Pair& pr = pairs[it->second];
        if (pr.rule.cost < 0) break;
        // as wide as was asked for, where that fits
        const double want = r.Range(pr.rule.wide, pr.rule.wider);
        if (want > w && at > want / 2 + .1 && at < l - want / 2 - .1) { w = std::max(least, want); if (!Clear(g)) w = least; }
        Gap c;
        double lo = g - .1, hi = g; // the far face exactly: the doorway ends on it
        for (int k = 0; k < 34; ++k) { const double m = (lo + hi) / 2; if (Clear(m)) hi = m; else lo = m; }
        if (!Clear(hi + .12)) continue;
        c.a = p;
        c.b = p + n * hi;
        c.n = n;
        c.w = w;
        c.from = a;
        c.to = b;
        if (Taken(plan::Strip(c.a, c.b, w + .5, .5))) continue;
        ++pr.met;
        if (pr.can.size() < 5) pr.can.push_back(c);
        else if (r.Int(pr.met) < 5) pr.can[static_cast<size_t>(r.Int(5))] = c;
      }
    }
  };
  std::vector<int> up(spaces.size());
  for (size_t k = 0; k < up.size(); ++k) up[k] = static_cast<int>(k);
  const auto Top = [&](int a) { while (up[static_cast<size_t>(a)] != a) a = up[static_cast<size_t>(a)] = up[static_cast<size_t>(up[static_cast<size_t>(a)])]; return a; };
  const auto Cut = [&](Pair& p) {
    for (size_t k = p.can.size(); k-- > 0;) {
      Gap c = p.can[k];
      p.can.pop_back();
      if (Taken(plan::Strip(c.a, c.b, c.w + .5, .5))) continue;
      const plan::Shape& s = M.shapes[static_cast<size_t>(std::max(0, Open(c.a - c.n * .3)))];
      c.shape = Lay(plan::Strip(c.a, c.b, c.w), doorKind, s.zone, doorHigh);
      Take(plan::Strip(c.a, c.b, c.w + .3, .7));
      gaps.push_back(c);
      return true;
    }
    return false;
  };
  const auto Tree = [&] {
    std::vector<size_t> order;
    for (size_t k = 0; k < pairs.size(); ++k) if (!pairs[k].can.empty()) { pairs[k].key = pairs[k].rule.cost * r.Range(.3, 1.3); order.push_back(k); }
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return pairs[a].key < pairs[b].key || (pairs[a].key == pairs[b].key && a < b); });
    for (size_t k : order) {
      Pair& p = pairs[k];
      if (Top(p.a) == Top(p.b) || !Cut(p)) continue;
      up[static_cast<size_t>(Top(p.a))] = Top(p.b);
      p.can.clear();
    }
  };
  Probe(1.35, [](int) { return true; });
  Tree();
  // what no thin wall parts from anything: through a thicker one
  const auto Main = [&] {
    std::vector<int> size(spaces.size(), 0);
    int best = 0;
    for (size_t k = 0; k < spaces.size(); ++k) { int& s = size[static_cast<size_t>(Top(static_cast<int>(k)))]; s += spaces[k].cells; if (s > size[static_cast<size_t>(best)]) best = Top(static_cast<int>(k)); }
    return best;
  };
  int main = Main();
  for (int round = 0; round < 2; ++round) {
    Probe(round ? 5.0 : 3.0, [&](int a) { return Top(a) != main && spaces[static_cast<size_t>(a)].cells * kCell * kCell > 3.5; });
    Tree();
    main = Main();
  }
  // Where a doorway turned out too tight, or two halves of a room hung together by a crack only: once more,
  // by what a body can really get to.
  const auto Largest = [&] { int b = 0; for (size_t k = 0; k < spaces.size(); ++k) if (spaces[k].cells > spaces[static_cast<size_t>(b)].cells) b = static_cast<int>(k); return b; };
  std::vector<Pair> spare = std::move(pairs); // the doorways that are not needed come last
  for (int round = 0; round < 3; ++round) {
    Label(true);
    pairs.clear();
    index.clear();
    up.resize(spaces.size());
    for (size_t k = 0; k < up.size(); ++k) up[k] = static_cast<int>(k);
    const int big = Largest();
    const size_t had = gaps.size();
    Probe(round ? 3.0 : 1.35, [&](int a) { return a != big && spaces[static_cast<size_t>(a)].cells > 5; });
    Tree();
    if (gaps.size() == had && round) break;
  }
  pairs = std::move(spare);
  // some more than are needed
  for (Pair& p : pairs) if (!p.can.empty() && r.Chance(p.rule.more)) Cut(p);

  // What nobody can get to is solid from now on, and so are cracks no body fits into. A doorway shut by that
  // may have been the only one to something else, so again until nothing changes.
  for (int round = 0; round < 6; ++round) {
    Label();
    main = Largest();
    std::vector<uint8_t> good(M.shapes.size(), 0), mixed(M.shapes.size(), 0);
    for (size_t c = 0; c < top.size(); ++c) { const int k = OpenCell(static_cast<int>(c)); if (k >= 0) (spaceOf[c] == main ? good : mixed)[static_cast<size_t>(k)] = 1; }
    std::vector<Gap> keep;
    for (const Gap& g : gaps) {
      const auto In = [&](P2 q) { const int c = CellOf(q); return c >= 0 && spaceOf[static_cast<size_t>(c)] == main; };
      // (a doorway thinner than a cell may lie between their middles: it is judged by its two sides)
      if (In(g.a - g.n * .45) && In((g.a + g.b) * .5) && In(g.b + g.n * .45)) { keep.push_back(g); good[static_cast<size_t>(g.shape)] = 1; }
      else { good[static_cast<size_t>(g.shape)] = 0; mixed[static_cast<size_t>(g.shape)] = 1; }
    }
    gaps = keep;
    std::vector<std::pair<Poly, int>> fill;
    bool changed = false;
    for (size_t k = 0; k < mixed.size(); ++k) {
      if (!mixed[k] || !good[k] || (stays && stays(M.shapes[k].kind))) continue;
      for (const Poly& p : M.Showing(static_cast<int>(k))) {
        bool in = false, out = false;
        Over(p, [&](int c) { (spaceOf[static_cast<size_t>(c)] == main ? in : out) = true; });
        if (out && !in) fill.push_back({p, M.shapes[k].zone});
      }
    }
    for (size_t k = 0; k < good.size(); ++k) if (!good[k] && !M.shapes[k].solid && !(stays && stays(M.shapes[k].kind))) { M.shapes[k].solid = true; M.shapes[k].height = 0; changed = changed || mixed[k]; }
    for (auto& f : fill) { Fill(std::move(f.first), f.second); changed = true; }
    if (changed) finished_ = 0; else break;
  }
  Mend();
  Finish();
  // a folded passage with a half nobody can walk into is an ordinary bend from now on, and so is its partner
  std::vector<uint8_t> bad(M.folds.size(), 0);
  for (size_t k = 0; k < M.folds.size(); ++k)
    for (double e : {-1.0, 1.0})
      for (P2 q : {P2{e * (.4 - plan::kFoldMouth), -e * plan::kFoldPitch}, P2{e * .8, 0}}) {
        const int c = CellOf(plan::FromFold(M.folds[k], q));
        if (c < 0 || spaceOf[static_cast<size_t>(c)] != main) bad[k] = bad[static_cast<size_t>(M.folds[k].to)] = 1;
      }
  std::vector<int> now(M.folds.size(), -1);
  std::vector<plan::Fold> whole;
  for (size_t k = 0; k < M.folds.size(); ++k) if (!bad[k]) { now[k] = static_cast<int>(whole.size()); whole.push_back(M.folds[k]); }
  for (plan::Fold& f : whole) f.to = now[static_cast<size_t>(f.to)];
  M.folds = whole;
}

// ------------------------------------------------------------------ getting about
std::vector<uint8_t> Kit::Passable() const {
  std::vector<uint8_t> out(top.size(), 0);
  for (int j = 2; j < nz - 2; ++j) for (int i = 2; i < nx - 2; ++i) out[static_cast<size_t>(j) * nx + i] = OpenCell(j * nx + i) >= 0;
  for (const plan::Side& s : M.sides) {
    if (s.y0 > 0) continue;
    const int i0 = std::max(0, static_cast<int>((std::min(s.a.x, s.b.x) - kFit) / kCell)), i1 = std::min(nx - 1, static_cast<int>((std::max(s.a.x, s.b.x) + kFit) / kCell));
    const int j0 = std::max(0, static_cast<int>((std::min(s.a.z, s.b.z) - kFit) / kCell)), j1 = std::min(nz - 1, static_cast<int>((std::max(s.a.z, s.b.z) + kFit) / kCell));
    for (int j = j0; j <= j1; ++j)
      for (int i = i0; i <= i1; ++i) {
        uint8_t& o = out[static_cast<size_t>(j) * nx + i];
        if (o && plan::SegmentDistance({(i + .5) * kCell, (j + .5) * kCell}, s.a, s.b) < kFit) o = 0;
      }
  }
  // whoever passes the middle of a folded passage comes out elsewhere: it is no way on
  for (const plan::Fold& f : M.folds) Over(plan::Oblong({f.x, f.z}, .8, 2.2, f.turn), [&](int c) { out[static_cast<size_t>(c)] = 0; });
  return out;
}

int Kit::NearCell(P2 q, const std::vector<uint8_t>& passable) const {
  int best = -1;
  double least = 1e9;
  for (int j = -4; j <= 4; ++j)
    for (int i = -4; i <= 4; ++i) {
      const int c = CellOf(q + P2{i * kCell, j * kCell});
      const double d = std::hypot(i, j);
      if (c >= 0 && passable[static_cast<size_t>(c)] && d < least) { least = d; best = c; }
    }
  return best;
}

std::vector<float> Kit::Walk(P2 from, const std::vector<uint8_t>& passable, double most) const {
  std::vector<float> d(passable.size(), 1e9f);
  const int s = NearCell(from, passable);
  if (s < 0) return d;
  // buckets of a step's tenth
  const int last = static_cast<int>(most / kCell * 10) + 15;
  std::vector<std::vector<int>> ring(16);
  std::vector<int> best(passable.size(), 1 << 30);
  best[static_cast<size_t>(s)] = 0;
  ring[0].push_back(s);
  int left = 1;
  for (int t = 0; t <= last && left > 0; ++t) {
    std::vector<int>& now = ring[static_cast<size_t>(t & 15)];
    for (size_t k = 0; k < now.size(); ++k) {
      const int c = now[k];
      --left;
      if (best[static_cast<size_t>(c)] != t) continue;
      d[static_cast<size_t>(c)] = static_cast<float>(t * kCell / 10);
      for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
          if (!i && !j) continue;
          const int o = c + j * nx + i, cost = t + (i && j ? 14 : 10);
          if (o < 0 || o >= static_cast<int>(passable.size()) || !passable[static_cast<size_t>(o)] || (i && j && !(passable[static_cast<size_t>(c + i)] && passable[static_cast<size_t>(c + j * nx)])) || cost >= best[static_cast<size_t>(o)]) continue;
          best[static_cast<size_t>(o)] = cost;
          ring[static_cast<size_t>(cost & 15)].push_back(o);
          ++left;
        }
    }
    now.clear();
  }
  return d;
}

} // namespace kit
} // namespace yr
