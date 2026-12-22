#include "Core/YRGenerate.h"
#include "Core/YRBays.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>

namespace yr {

bool Recipe::Has(const char* mod) const { return std::find(mods.begin(), mods.end(), mod) != mods.end(); }

namespace {

double Snap(double v) { return std::round(v / kSnap) * kSnap; }

// ------------------------------------------------------------------ intervals
using Iv = std::pair<double, double>;
std::vector<Iv> Subtract(std::vector<Iv> ivs, const std::vector<Iv>& cut) {
  for (const Iv& c : cut) {
    std::vector<Iv> next;
    for (const Iv& iv : ivs) {
      if (c.second <= iv.first || c.first >= iv.second) { next.push_back(iv); continue; }
      if (c.first > iv.first) next.emplace_back(iv.first, c.first);
      if (c.second < iv.second) next.emplace_back(c.second, iv.second);
    }
    ivs.swap(next);
  }
  return ivs;
}
std::vector<Iv> Unite(std::vector<Iv> ivs) {
  std::sort(ivs.begin(), ivs.end());
  std::vector<Iv> out;
  for (const Iv& iv : ivs) {
    if (!out.empty() && iv.first <= out.back().second + 1e-6) out.back().second = std::max(out.back().second, iv.second);
    else out.push_back(iv);
  }
  return out;
}
std::vector<Iv> Clip(const std::vector<Iv>& ivs, double a, double b) {
  std::vector<Iv> out;
  for (const Iv& iv : ivs) { const Iv c{std::max(a, iv.first), std::min(b, iv.second)}; if (c.second - c.first > 1e-6) out.push_back(c); }
  return out;
}
std::vector<Iv> MinLen(std::vector<Iv> ivs, double m = 0.45) {
  ivs.erase(std::remove_if(ivs.begin(), ivs.end(), [m](const Iv& iv) { return iv.second - iv.first < m; }), ivs.end());
  return ivs;
}
Wall Along(bool alongX, double line, const Iv& iv) { return alongX ? Wall{iv.first, line, iv.second, line} : Wall{line, iv.first, line, iv.second}; }

/**
 * Openings along the wall line [a, b]: mostly door-sized, now and then a wide gap. `pins` are the
 * places where other walls meet this line: no opening is made there (a wall that ends in a doorway
 * would have to be cut back), and what stays between two openings is a real length of wall.
 */
std::vector<Iv> Openings(Rng& r, double a, double b, const std::vector<double>& pins, double wideShare, double minWide, double maxWide) {
  const double L = b - a;
  std::vector<Iv> gaps;
  auto fits = [&](double g0, double g1, double endKeep) {
    if (g0 < a + endKeep - 1e-9 || g1 > b - endKeep + 1e-9) return false;
    for (double p : pins) if (p > g0 - 0.2 && p < g1 + 0.2) return false;
    for (const Iv& g : gaps) {
      const double q0 = std::min(g.second, g1), q1 = std::max(g.first, g0); // the wall left between the two
      bool pinned = false;
      for (double p : pins) pinned = pinned || (p > q0 && p < q1);
      if (q1 - q0 < (pinned ? 1.2 : 2.1)) return false;
    }
    return true;
  };
  const int n = std::max(1, static_cast<int>(std::round(L / r.Range(5, 9))));
  for (int i = 0; i < n; ++i) {
    const double k = r();
    const double w = k < wideShare ? r.Range(minWide, maxWide) : k < 0.6 ? r.Range(0.95, 1.2) : r.Range(1.2, 1.6);
    if (L < w + 2.4) continue; // no room for an opening with a real wall on both sides
    for (int t = 0; t < 8; ++t) {
      const double c = r.Range(a + 1.2 + w / 2, b - 1.2 - w / 2);
      const double g0 = Snap(c - w / 2), g1 = Snap(c + w / 2);
      if (fits(g0, g1, 1.2)) { gaps.emplace_back(g0, g1); break; }
    }
  }
  // every wall line has a way through: take any place left for a doorway, beside a corner if need be
  if (gaps.empty()) {
    const double w = 0.95;
    const int steps = static_cast<int>(L / 0.15), from = r.Int(std::max(1, steps));
    for (double endKeep : {0.9, 0.5})
      for (int k = 0; k < steps && gaps.empty(); ++k) {
        const double g0 = Snap(a + 0.15 * ((from + k) % steps));
        if (fits(g0, Snap(g0 + w), endKeep)) gaps.emplace_back(g0, Snap(g0 + w));
      }
  }
  return Subtract({{a, b}}, gaps);
}

/** An ordinary partition: openings, or occasionally a wall that stops part of the way across. */
std::vector<Iv> Carve(Rng& r, double a, double b, const std::vector<double>& pins = {}, double narrowBias = 0) {
  const double L = b - a;
  if (r() < 0.06 && L > 4.5) {
    const double keep = L * r.Range(0.5, 0.8);
    const Iv iv = r() < 0.5 ? Iv{a, Snap(a + keep)} : Iv{Snap(b - keep), b};
    bool free = true; // nothing may rest on the part left out, or close to the end of the wall
    for (double p : pins) free = free && p > iv.first + 0.2 - (iv.first == a ? 1 : 0) && p < iv.second - 0.2 + (iv.second == b ? 1 : 0);
    if (free) return {iv};
  }
  return Openings(r, a, b, pins, 0.14 - narrowBias * 0.5, 2.0, 3.0);
}

// ------------------------------------------------------------------ interiors
struct Interior {
  std::vector<Wall> walls;
  std::vector<ArchWall> archWalls;
  std::vector<Pillar> pillars;
  std::vector<Rect> rooms;
  std::vector<Hole> holes;
  std::vector<Passage> passages;
  std::vector<Fixture> fixtures;
  bool keptFixtures = false;
};

/** Add these walls as a group if every one keeps clear of (or joins) the walls already there. */
bool AddClear(Interior& out, const std::vector<Wall>& group) {
  for (const Wall& g : group)
    for (const Wall& w : out.walls)
      if (PairDefect(WallSolid(g, 0), WallSolid(w, 0))) return false;
  out.walls.insert(out.walls.end(), group.begin(), group.end());
  return true;
}

void FreePartition(Interior& out, const Rect& rm, Rng& r) {
  const double w = rm.W(), d = rm.D();
  for (int t = 0; t < 6; ++t) {
    const double len = Snap(r.Range(2.1, std::min(5.0, std::max(w, d) - 3)));
    const bool alongX = w > len + 3.6 && (d <= len + 3.6 || r() < 0.5);
    if (alongX ? (w < len + 3.6 || d < 3.6) : (d < len + 3.6 || w < 3.6)) continue;
    const double cx = Snap(r.Range(rm.x0 + 1.8 + (alongX ? len / 2 : 0), rm.x1 - 1.8 - (alongX ? len / 2 : 0)));
    const double cz = Snap(r.Range(rm.z0 + 1.8 + (alongX ? 0 : len / 2), rm.z1 - 1.8 - (alongX ? 0 : len / 2)));
    const Wall wl = alongX ? Wall{Snap(cx - len / 2), cz, Snap(cx + len / 2), cz} : Wall{cx, Snap(cz - len / 2), cx, Snap(cz + len / 2)};
    std::vector<Wall> group{wl};
    if (r() < 0.3) { // an L return
      const double rl = Snap(r.Range(1.2, 2.2)) * (r() < 0.5 ? 1 : -1);
      if (alongX) group.push_back(rl > 0 ? Wall{wl.x1, cz, wl.x1, cz + rl} : Wall{wl.x1, cz + rl, wl.x1, cz});
      else group.push_back(rl > 0 ? Wall{cx, wl.z1, cx + rl, wl.z1} : Wall{cx + rl, wl.z1, cx, wl.z1});
    }
    if (AddClear(out, group)) return;
  }
}

void EnclosedRoom(Interior& out, const Rect& R, Rng& r) {
  const double ew = Snap(r.Range(2.7, 4.4)), ed = Snap(r.Range(2.7, 3.9));
  if (R.W() < ew + 4 || R.D() < ed + 4) return;
  for (int t = 0; t < 6; ++t) {
    const double ex = Snap(r.Range(R.x0 + 2, R.x1 - 2 - ew)), ez = Snap(r.Range(R.z0 + 2, R.z1 - 2 - ed));
    const double door = Snap(r.Range(0.95, 1.25));
    const int which = r.Int(4);
    std::vector<Wall> group;
    auto mk = [&](bool alongX, double line, double a, double b, bool has, double f) {
      const double p = Snap(a + (b - a) * f);
      const std::vector<Iv> ivs = has ? Subtract({{a, b}}, {{p, p + door}}) : std::vector<Iv>{{a, b}};
      for (const Iv& iv : MinLen(ivs)) group.push_back(Along(alongX, line, iv));
    };
    mk(true, ez, ex, ex + ew, which == 0, 0.3);
    mk(true, ez + ed, ex, ex + ew, which == 1, 0.55);
    mk(false, ex, ez, ez + ed, which == 2, 0.35);
    mk(false, ex + ew, ez, ez + ed, which == 3, 0.5);
    if (!AddClear(out, group)) continue;
    out.rooms.push_back({ex, ez, ex + ew, ez + ed});
    return;
  }
}

/** Interior walls that run to the edge of their region stop half a thickness (and a hair) short of it:
 *  the block then ends at the edge, inside the region, resting on the boundary wall centred there. */
void EndAtEdges(std::vector<Wall>& walls, const Rect& R) {
  const double h = kWallT / 2 + 1e-5;
  for (Wall& w : walls) {
    if (w.Horizontal()) { w.x0 = std::max(w.x0, R.x0 + h); w.x1 = std::min(w.x1, R.x1 - h); }
    else { w.z0 = std::max(w.z0, R.z0 + h); w.z1 = std::min(w.z1, R.z1 - h); }
  }
}

/** Rooms and corridors from repeated splits. The wall lines are laid out whole first, each clear of
 *  or joined to the lines already there and to the walls around the region (`around`); then the
 *  openings are made, away from every place where two lines meet. */
Interior Office(const Rect& R, Rng& r, bool dense, const std::vector<Solid>& around) {
  Interior out;
  struct Line { bool alongX; double at, a, b, bias; };
  struct Splitter {
    Interior& out; Rng& r; bool dense; const Rect& R; const std::vector<Solid>& around;
    std::vector<Line> lines;
    std::vector<Solid> placed;
    Solid Block(const Line& l) const {
      std::vector<Wall> w{Along(l.alongX, l.at, {l.a, l.b})};
      EndAtEdges(w, R);
      return WallSolid(w[0], 0);
    }
    bool Clear(const Line& l) const {
      const Solid s = Block(l);
      for (const Solid& o : placed) if (PairDefect(s, o)) return false;
      for (const Solid& o : around) if (PairDefect(s, o)) return false;
      return true;
    }
    void Place(const Line& l) { lines.push_back(l); placed.push_back(Block(l)); }
    void Split(const Rect& rc, int depth) {
      const double w = rc.W(), d = rc.D(), big = std::max(w, d);
      const double least = 3.3; // the shortest side of a room (corridors are narrower)
      const double leaf = dense ? r.Range(5.2, 6.8) : r.Range(6.0, 7.8); // rooms about 4-6 m a side
      if (big < leaf || (depth >= 1 && r() < 0.05)) { out.rooms.push_back(rc); return; }
      bool vertical = w > d;
      if (std::abs(w - d) < 2 && r() < 0.4) vertical = !vertical;
      const double lo = vertical ? rc.x0 : rc.z0, len = vertical ? w : d;
      const double a = vertical ? rc.z0 : rc.x0, b = vertical ? rc.z1 : rc.x1;
      // too small to split, or a passage too narrow for a wall with a doorway across it
      if (len < 2 * least || b - a < 2.7) { out.rooms.push_back(rc); return; }
      double pos = Snap(lo + len * r.Range(0.32, 0.68));
      pos = std::max(lo + least, std::min(lo + len - least, pos));
      const double bias = dense ? 0.1 : 0;
      // the nearest place to `from` where lines at from + each offset are clear or joined
      auto settle = [&](double from, double first, double last, std::initializer_list<double> offsets) {
        for (int k = 0; k <= 32; ++k) {
          const double p = Snap(from + (k % 2 ? 0.15 : -0.15) * ((k + 1) / 2));
          if (p < first - 1e-9 || p > last + 1e-9) continue;
          bool ok = true;
          for (double o : offsets) ok = ok && Clear({!vertical, Snap(p + o), a, b, bias});
          if (ok) return p;
        }
        return from;
      };
      // sometimes the split is a corridor: two parallel walls 2-3 m apart, each with doors
      if (len > 2 * least + 2.9 && r() < (dense ? 0.6 : 0.5)) {
        const double cw = Snap(r.Range(2.0, 2.9));
        const double p0 = settle(Snap(std::max(lo + least, std::min(lo + len - least - cw, pos - cw / 2))), lo + least, lo + len - least - cw, {0.0, cw});
        const double p1 = Snap(p0 + cw);
        Place({!vertical, p0, a, b, 0.1});
        Place({!vertical, p1, a, b, 0.1});
        Rect left = rc, mid = rc, right = rc;
        if (vertical) { left.x1 = p0; mid.x0 = p0; mid.x1 = p1; right.x0 = p1; } else { left.z1 = p0; mid.z0 = p0; mid.z1 = p1; right.z0 = p1; }
        out.rooms.push_back(mid);
        Split(left, depth + 1);
        Split(right, depth + 1);
        return;
      }
      pos = settle(pos, lo + least, lo + len - least, {0.0});
      if (!(depth >= 1 && r() < 0.1)) Place({!vertical, pos, a, b, bias});
      Rect left = rc, right = rc;
      if (vertical) { left.x1 = pos; right.x0 = pos; } else { left.z1 = pos; right.z0 = pos; }
      Split(left, depth + 1);
      Split(right, depth + 1);
    }
  } s{out, r, dense, R, around, {}, {}};
  s.Split(R, 0);
  for (const Line& l : s.lines) {
    std::vector<double> pins; // where other lines end on this one
    for (const Line& o : s.lines)
      if (o.alongX != l.alongX && o.at > l.a - kEps && o.at < l.b + kEps && (std::abs(o.a - l.at) < kEps || std::abs(o.b - l.at) < kEps)) pins.push_back(o.at);
    const std::vector<Iv> ivs = Carve(r, l.a, l.b, pins, l.bias);
    if (ivs.size() == 1 && ivs[0].second - ivs[0].first > l.b - l.a - 0.5) continue; // no place for a doorway: leave it open
    for (const Iv& iv : ivs) out.walls.push_back(Along(l.alongX, l.at, iv));
  }
  const std::vector<Rect> rooms = out.rooms;
  for (const Rect& rm : rooms) if (rm.W() * rm.D() > 30 && r() < 0.3) FreePartition(out, rm, r);
  return out;
}

Interior Hall(const Rect& R, Rng& r, int islands) {
  Interior out;
  out.rooms.push_back(R);
  const int n = 2 + r.Int(3); // a hall is still the largest space, but never an empty one
  for (int k = 0; k < islands; ++k) EnclosedRoom(out, R, r);
  for (int k = 0; k < n; ++k) FreePartition(out, R, r);
  return out;
}

Interior PillarField(const Rect& R, Rng& r, const Recipe& rc, bool sparse) {
  Interior out;
  out.rooms.push_back(R);
  const double sp = rc.P("sp", 3.6) * (sparse ? 1.55 : 1.0), ph = rc.P("lp", 0.0);
  for (double x = std::ceil((R.x0 + 1.1 - ph) / sp) * sp + ph; x < R.x1 - 1.1; x += sp)
    for (double z = std::ceil((R.z0 + 1.1 - ph) / sp) * sp + ph; z < R.z1 - 1.1; z += sp) {
      if (r() < (sparse ? 0.25 : 0.08)) continue;
      const double j = sparse ? 0.35 : 0.05;
      out.pillars.push_back({x + r.Range(-j, j), z + r.Range(-j, j), 0.58 + r.Range(-0.03, 0.03)});
    }
  return out;
}

std::vector<Arch> ArchesFor(double a, double b, Rng& r) {
  const double L = b - a, bay = 2.35, open = 1.6, pier = 0.75;
  const int n = static_cast<int>(std::floor((L - pier) / bay));
  const double m = (L - (n * bay + pier)) / 2;
  std::vector<Arch> out;
  for (int k = 0; k < n; ++k) out.push_back({a + m + pier + open / 2 + k * bay + r.Range(-0.015, 0.015), open + r.Range(-0.015, 0.015), 1.5 + r.Range(-0.015, 0.015)});
  return out;
}

Interior Arcade(const Rect& R, Rng& r, const Recipe& rc, bool two) {
  Interior out;
  const bool ax = rc.P("ax", 0) < 0.5;
  const double a0 = ax ? R.x0 : R.z0, a1 = ax ? R.x1 : R.z1, c0 = ax ? R.z0 : R.x0, c1 = ax ? R.z1 : R.x1;
  const double mid = Snap((c0 + c1) / 2 + r.Range(-1, 1));
  std::vector<double> lines = two ? std::vector<double>{Snap(mid - 2.55), Snap(mid + 2.55)} : std::vector<double>{mid};
  const double s0 = a0 + 1.2, s1 = a1 - 1.2;
  for (double at : lines) {
    ArchWall w;
    w.alongX = ax; w.at = at; w.a = s0; w.b = s1; w.t = 0.45; w.arches = ArchesFor(s0, s1, r);
    out.archWalls.push_back(w);
  }
  out.rooms.push_back(R);
  return out;
}

Interior Nave(const Rect& R, Rng& r, const Recipe& rc) {
  Interior out;
  const bool ax = rc.P("ax", 0) < 0.5;
  const double a0 = ax ? R.x0 : R.z0, a1 = ax ? R.x1 : R.z1, c0 = ax ? R.z0 : R.x0, c1 = ax ? R.z1 : R.x1;
  const double mid = Snap((c0 + c1) / 2), step = rc.P("sp", 3.6), lp = rc.P("lp", 0);
  for (double off : {-2.2, 2.2})
    for (double s = std::ceil((a0 + 0.9 - lp) / step) * step + lp; s < a1 - 0.9; s += step)
      out.pillars.push_back({ax ? s : mid + off, ax ? mid + off : s, 0.6});
  for (double off : {-4.6, 4.6}) {
    const double c = mid + off;
    if (c < c0 + 1 || c > c1 - 1) continue;
    for (const Iv& iv : Carve(r, a0, a1)) out.walls.push_back(Along(ax, c, iv));
  }
  out.rooms.push_back(R);
  return out;
}

/** The opening composition: a near wall framing a wide opening, a large carpeted room beyond, a
 *  partition interrupting the middle distance, and further openings past it. Faces -z. */
Interior Opening(const Rect& R, Rng& r) {
  Interior out;
  const double zNear = Snap(R.z1 - 3.0), zMid = Snap(R.z0 + 4.2);
  // near framing wall with a wide opening left of centre
  const double gap0 = Snap(R.Cx() - 2.4), gap1 = Snap(R.Cx() + 0.6);
  out.walls.push_back({R.x0 + 1.5, zNear, gap0, zNear});
  out.walls.push_back({gap1, zNear, R.x1 - 1.2, zNear});
  // middle-distance partition (free-standing, offset right), with an L return
  const double m0 = Snap(R.Cx() - 0.9), m1 = Snap(R.Cx() + 3.3);
  out.walls.push_back({m0, zMid, m1, zMid});
  out.walls.push_back({m1, zMid, m1, Snap(zMid + 1.5)});
  out.rooms.push_back({R.x0, zNear, R.x1, R.z1});
  out.rooms.push_back({R.x0, R.z0, R.x1, zNear});
  (void)r;
  return out;
}

Interior Echo(const Rect& R, const Recipe& rc) {
  Interior out;
  const double dx = R.x0 - rc.sourceRect.x0, dz = R.z0 - rc.sourceRect.z0;
  for (Wall w : rc.source.walls) {
    // drop the source's boundary lines (ours are generated fresh)
    if ((w.x0 == w.x1 && std::abs(w.x0 - rc.sourceRect.x0) < kEps) || (w.z0 == w.z1 && std::abs(w.z0 - rc.sourceRect.z0) < kEps)) continue;
    w.x0 += dx; w.x1 += dx; w.z0 += dz; w.z1 += dz;
    out.walls.push_back(w);
  }
  for (ArchWall a : rc.source.archWalls) {
    const double s = a.alongX ? dx : dz, t = a.alongX ? dz : dx;
    a.at += t; a.a += s; a.b += s;
    for (Arch& ar : a.arches) ar.c += s;
    out.archWalls.push_back(a);
  }
  for (Pillar p : rc.source.pillars) { p.x += dx; p.z += dz; out.pillars.push_back(p); }
  for (Rect m : rc.source.rooms) { m.x0 += dx; m.x1 += dx; m.z0 += dz; m.z1 += dz; out.rooms.push_back(m); }
  for (Fixture f : rc.source.fixtures) { f.x += dx; f.z += dz; out.fixtures.push_back(f); }
  out.keptFixtures = true;
  return out;
}

Interior MakeInterior(const Rect& R, const Recipe& rc, Rng& r, const std::vector<Solid>& around) {
  Interior in;
  const std::string& a = rc.archetype;
  if (a == "dense") in = Office(R, r, true, around);
  else if (a == "hall") in = Hall(R, r, 0);
  else if (a == "islands") in = Hall(R, r, 1 + r.Int(2));
  else if (a == "hypostyle") in = PillarField(R, r, rc, false);
  else if (a == "colonnade") in = PillarField(R, r, rc, true);
  else if (a == "arcade") in = Arcade(R, r, rc, false);
  else if (a == "arcade2") in = Arcade(R, r, rc, true);
  else if (a == "nave") in = Nave(R, r, rc);
  else if (a == "opening") in = Opening(R, r);
  else if (a == "echo" && rc.hasSource) in = Echo(R, rc);
  else in = Office(R, r, rc.Has("dense"), around);
  if (rc.Has("holes") || (a == "hall" && r() < 0.08)) {
    // an occasional hole in the floor, in open floor; dropped later if anything comes close
    const double w = Snap(r.Range(0.9, 1.6)), d = Snap(r.Range(0.9, 1.5));
    const double cx = Snap(r.Range(R.x0 + 2.5, R.x1 - 2.5)), cz = Snap(r.Range(R.z0 + 2.5, R.z1 - 2.5));
    in.holes.push_back({{cx - w / 2, cz - d / 2, cx + w / 2, cz + d / 2}});
  }
  EndAtEdges(in.walls, R);
  return in;
}

// ------------------------------------------------------------------ lines
const char* LineStyle(const Recipe& rc, bool lineAlongX, Rng& r) {
  const std::string& a = rc.archetype;
  auto pick = [&](std::initializer_list<const char*> l) { const int k = r.Int(static_cast<int>(l.size())); return *(l.begin() + k); };
  // borders between regions always stand (with openings): fully open borders made wide empty spans
  if (rc.Has("keep-interior")) return pick({"doors", "doors", "wide", "partial"});
  if (a == "nave" || a == "arcade" || a == "arcade2") return (lineAlongX == (rc.P("ax", 0) < 0.5)) ? "doors" : "wide";
  if (a == "hypostyle" || a == "colonnade" || a == "opening") return pick({"open", "wide", "partial", "doors"});
  if (a == "hall" || a == "islands") return pick({"doors", "doors", "wide", "partial"});
  return pick({"doors", "doors", "doors", "doors", "wide", "partial"});
}

std::vector<Iv> LineIntervals(const char* style, double a, double b, Rng& r, const std::vector<double>& pins) {
  const std::string s = style;
  std::vector<Iv> ivs;
  if (s == "partial") { const double k = (b - a) * r.Range(0.5, 0.8); ivs = r() < 0.5 ? std::vector<Iv>{{a, Snap(a + k)}} : std::vector<Iv>{{Snap(b - k), b}}; }
  else if (s == "wide") ivs = Openings(r, a, b, pins, 0.5, 2.0, 3.2);
  else if (s != "open") ivs = Carve(r, a, b, pins);
  // a wall that ends on this line either meets it or stands well clear of where it stops
  for (double p : pins)
    for (Iv& iv : ivs) {
      if (p < iv.first + 0.1 && p > iv.first - kClear - 0.15) iv.first = std::max(a, p - 0.15);
      if (p > iv.second - 0.1 && p < iv.second + kClear + 0.15) iv.second = std::min(b, p + 0.15);
    }
  // no slits: an opening is at least a doorway
  ivs = Unite(ivs);
  std::vector<Iv> out;
  for (const Iv& iv : ivs) { if (!out.empty() && iv.first - out.back().second < kClear) out.back().second = iv.second; else out.push_back(iv); }
  return out;
}

/** Shorten a wall so it keeps clear of rect o (keeps the longer remaining side). */
bool TrimAway(const Wall& w, const Rect& o, Wall& out) {
  const bool hx = w.z0 == w.z1;
  const double a = hx ? w.x0 : w.z0, b = hx ? w.x1 : w.z1;
  const double p = (hx ? o.x0 : o.z0) - kClear - 0.05, q = (hx ? o.x1 : o.z1) + kClear + 0.05;
  // snapped away from o, so that one trim is enough
  auto down = [](double v) { return std::floor(v / kSnap + 1e-6) * kSnap; };
  auto up = [](double v) { return std::ceil(v / kSnap - 1e-6) * kSnap; };
  const double left = (p >= b ? b : down(p)) - a, right = b - (q <= a ? a : up(q));
  out = w;
  if (left >= right && left > 0) { if (hx) out.x1 = a + left; else out.z1 = a + left; return true; }
  if (right > 0) { if (hx) out.x0 = b - right; else out.z0 = b - right; return true; }
  return false;
}

void CarveFor(Interior& in, const Passage& p) {
  const Rect fp = Footprint(p);
  Rect ap[2];
  Approaches(p, ap);
  const Rect zone = Grow(fp, kClear);
  std::vector<Wall> keep;
  for (const Wall& w : in.walls) {
    const Rect wr = RectOf(WallSolid(w, 0));
    if (!Overlaps(wr, zone) && !Overlaps(wr, ap[0], 0.3) && !Overlaps(wr, ap[1], 0.3)) { keep.push_back(w); continue; }
    Wall t;
    if (TrimAway(w, Union(fp, Union(ap[0], ap[1])), t) && t.Length() >= 0.9) keep.push_back(t);
  }
  in.walls.swap(keep);
  auto clear = [&](const Rect& r) { return RectGap(r, fp) >= kClear && RectGap(r, ap[0]) >= 0.3 && RectGap(r, ap[1]) >= 0.3; };
  in.archWalls.erase(std::remove_if(in.archWalls.begin(), in.archWalls.end(), [&](const ArchWall& a) { return !clear(RectOf(ArchSolid(a, 0))); }), in.archWalls.end());
  in.pillars.erase(std::remove_if(in.pillars.begin(), in.pillars.end(), [&](const Pillar& q) { return !clear(RectOf(PillarSolid(q, 0))); }), in.pillars.end());
  in.holes.erase(std::remove_if(in.holes.begin(), in.holes.end(), [&](const Hole& h) { return RectGap(h.r, fp) < 1.2; }), in.holes.end());
}

// ------------------------------------------------------------------ fixtures
void PlaceRoomFixtures(RegionContent& c, const Rect& region, const std::vector<Rect>& blockers, const std::vector<Fixture>& placed, Rng& r, bool dead) {
  // troffers sit on the 0.6 m ceiling grid, in each room's own rhythm (4-6 tiles), slightly
  // irregular: the occasional gap, one or two aged tubes, small differences in output and colour
  std::vector<Fixture> out;
  int group = 0;
  for (const Rect& rm0 : c.rooms) {
    Rect rm{std::max(rm0.x0, region.x0), std::max(rm0.z0, region.z0), std::min(rm0.x1, region.x1), std::min(rm0.z1, region.z1)};
    if (rm.W() < 1.6 || rm.D() < 1.6) continue;
    // along the longer side as a rule, and always in a corridor (across it, a troffer does not fit)
    const bool narrow = std::min(rm.W(), rm.D()) < 3.0;
    const bool alongX = rm.W() >= rm.D() ? narrow || r() < 0.75 : !narrow && r() < 0.25;
    const double sx = kTile * (4 + r.Int(3)), sz = kTile * (4 + r.Int(3));
    // a row centred in the room; one troffer down the middle where the room is narrower than the spacing
    const double ox = rm.W() < sx ? rm.Cx() : rm.x0 + std::fmod(rm.W(), sx) / 2 + sx / 2;
    const double oz = rm.D() < sz ? rm.Cz() : rm.z0 + std::fmod(rm.D(), sz) / 2 + sz / 2;
    const double mood = r.Range(0.86, 1.04);
    const size_t before = out.size();
    // put a troffer on the ceiling grid at (x, z) if it is clear of walls, passages and other troffers
    auto put = [&](double x, double z) {
      Fixture f;
      auto line = [](double v) { return std::round(v / kTile) * kTile; };                      // nearest grid line
      auto tile = [](double v) { return (std::round(v / kTile - 0.5) + 0.5) * kTile; };        // nearest tile centre
      f.x = alongX ? line(x) : tile(x);
      f.z = alongX ? tile(z) : line(z);
      f.alongX = alongX;
      if (!region.Contains(f.x, f.z, -0.4)) return;
      const double hx = alongX ? 0.72 : 0.42, hz = alongX ? 0.42 : 0.72;
      for (const Rect& b : blockers) if (f.x + hx > b.x0 && f.x - hx < b.x1 && f.z + hz > b.z0 && f.z - hz < b.z1) return;
      for (const Fixture& q : placed) if (std::abs(q.x - f.x) < 1.3 && std::abs(q.z - f.z) < 1.3) return;
      for (const Fixture& q : out) if (std::abs(q.x - f.x) < 1.3 && std::abs(q.z - f.z) < 1.3) return;
      f.intensity = mood * r.Range(0.9, 1.06) * (r() < 0.08 ? 0.62 : 1.0); // aged tube
      f.warmth = std::min(1.0, std::max(0.0, 0.5 + r.Range(-0.12, 0.12)));
      f.off = dead || r() < 0.025;
      f.flicker = !f.off && r() < 0.03 ? r.Int(4) : -1;
      f.group = group;
      out.push_back(f);
    };
    for (double x = ox; x < rm.x1 - 0.5; x += sx)
      for (double z = oz; z < rm.z1 - 0.5; z += sz)
        if (r() >= 0.06) put(x, z); // now and then a missing fixture
    // no room without a troffer: the nearest clear place to its middle
    for (int ring = 0; ring <= 3 && out.size() == before; ++ring)
      for (int k = -ring; k <= ring && out.size() == before; ++k)
        for (int q = -ring; q <= ring && out.size() == before; ++q) {
          if (std::max(std::abs(k), std::abs(q)) != ring) continue;
          const double x = rm.Cx() + k * kTile, z = rm.Cz() + q * kTile;
          if (x > rm.x0 + 0.5 && x < rm.x1 - 0.5 && z > rm.z0 + 0.5 && z < rm.z1 - 0.5) put(x, z);
        }
    ++group;
  }
  c.fixtures = out;
}

} // namespace

std::map<std::string, double> SharedParams(Rng& r) {
  return {{"sp", Snap(r.Range(3.3, 4.2))}, {"lp", Snap(r.Range(0, 1.5))}, {"ax", r() < 0.5 ? 0.0 : 1.0}};
}

// ------------------------------------------------------------------ the attempt state machine
struct Generation::Attempt {
  enum class Stage { Interiors, Passages, Lines, Repair, Assemble, Fixtures, Done };
  Stage stage = Stage::Interiors;
  uint32_t seed;
  std::vector<int> ids;
  size_t cursor = 0;
  std::map<int, Interior> interiors;
  std::map<int, std::vector<Wall>> lineWalls;
  std::vector<Solid> foreign;
  int repairIt = 0, repairs = 0;
  std::map<int, RegionContent> contents;
  bool failed = false;
  bool built = false; // Bays: the contents stand and are being checked
};

Generation::Generation(const World& world, std::map<int, Recipe> recipes, uint32_t seed, bool keepInterior)
    : world_(world), recipes_(std::move(recipes)), seed_(seed), keepInterior_(keepInterior) {}
Generation::~Generation() = default;

/** One slice of a Bays level: put the regions together, then (next slice) check them. */
bool Generation::StepBays() {
  if (!cur_) cur_.reset(new Attempt());
  Attempt& A = *cur_;
  if (!A.built) {
    // from the third attempt on every line keeps an opening, which cannot cut anything off
    for (const auto& kv : recipes_) A.contents[kv.first] = BuildBay(world_, kv.first, kv.second, seed_ + static_cast<uint32_t>(attempt_) * 7919u, attempt_ >= 2);
    ShareStalls(world_, A.contents);
    A.built = true;
    return false;
  }
  const char* why = BayDefect(world_, A.contents);
  if (!why) {
    result_.contents = std::move(A.contents);
    result_.attempts = attempt_ + 1;
    ok_ = done_ = true;
  } else {
    failure_ = why;
    if (++attempt_ >= 5) done_ = true;
  }
  cur_.reset();
  return done_;
}

bool Generation::Step() {
  if (done_) return true;
  ++steps_;
  if (LevelOf(world_).layout == Layout::Bays) return StepBays();
  if (!cur_) {
    cur_.reset(new Attempt());
    cur_->seed = seed_ + static_cast<uint32_t>(attempt_) * 7919u;
    for (const auto& kv : recipes_) cur_->ids.push_back(kv.first);
  }
  Attempt& A = *cur_;
  const uint32_t seed = A.seed;
  auto keeps = [&](int idx) { return keepInterior_ || recipes_.at(idx).Has("keep-interior"); };
  auto inTx = [&](int idx) { return recipes_.count(idx) != 0; };

  switch (A.stage) {
    case Attempt::Stage::Interiors: {
      // one region per step
      const int idx = A.ids[A.cursor];
      const RegionState& reg = world_.Region(idx);
      Rng r(seed ^ (static_cast<uint32_t>(idx + 1) * 0x9E3779B1u));
      Interior in;
      if (keeps(idx)) {
        const RegionContent& c = reg.content;
        for (const Wall& w : c.walls) {
          const bool line = (reg.i > 0 && w.x0 == w.x1 && std::abs(w.x0 - reg.rect.x0) < kEps) || (reg.j > 0 && w.z0 == w.z1 && std::abs(w.z0 - reg.rect.z0) < kEps);
          if (!line) in.walls.push_back(w);
        }
        in.archWalls = c.archWalls; in.pillars = c.pillars; in.rooms = c.rooms; in.holes = c.holes; in.passages = c.passages; in.fixtures = c.fixtures;
        in.keptFixtures = true;
      } else {
        // the walls next to the region that it has to join or keep clear of
        std::vector<Solid> all = world_.ShellSolids(), around;
        for (const RegionState& o : world_.regions) if (!inTx(o.index) && Overlaps(o.bounds, reg.rect, 1.5)) ContentSolids(o.content, o.index, all);
        for (const auto& kv : A.interiors) if (Overlaps(world_.Region(kv.first).rect, reg.rect, 1.5)) for (const Wall& w : kv.second.walls) all.push_back(WallSolid(w, kv.first));
        for (const Solid& s : all) if (Overlaps(RectOf(s), reg.rect, kClear + 0.1)) around.push_back(s);
        in = MakeInterior(reg.rect, recipes_.at(idx), r, around);
      }
      A.interiors[idx] = std::move(in);
      if (++A.cursor >= A.ids.size()) { A.cursor = 0; A.stage = Attempt::Stage::Passages; }
      break;
    }
    case Attempt::Stage::Passages: {
      A.foreign = world_.ShellSolids();
      int total = 0;
      for (const RegionState& reg : world_.regions)
        if (!inTx(reg.index)) { ContentSolids(reg.content, reg.index, A.foreign); total += static_cast<int>(reg.content.passages.size()); }
      for (int idx : A.ids) {
        const RegionState& reg = world_.Region(idx);
        const Recipe& rc = recipes_.at(idx);
        Interior& in = A.interiors[idx];
        if (keeps(idx)) {
          for (const Passage& p : in.passages) for (const Wall& w : PassageWalls(p)) A.foreign.push_back(WallSolid(w, idx));
          total += static_cast<int>(in.passages.size());
          continue;
        }
        const std::string want = !rc.passage.empty() ? rc.passage : (!reg.content.passages.empty() ? "keep" : "none");
        Rng r(seed ^ (static_cast<uint32_t>(idx + 5) * 0x2545F491u));
        FitOptions o;
        o.solids = &A.foreign;
        for (const Hole& h : in.holes) o.avoid.push_back(h.r);
        o.tries = 80;
        Passage p;
        bool have = false;
        if (want == "keep" && !reg.content.passages.empty()) {
          const Passage* old = &reg.content.passages[0];
          for (const Passage& q : reg.content.passages) if (q.id == rc.passageId) old = &q;
          if (PassageFits(*old, reg.rect, o)) { p = *old; have = true; }
          else have = FitPassage(old->id, reg.rect, r, o, p);
        } else if (want == "new" && total < kMaxPassages) {
          const std::string id = !rc.passageId.empty() ? rc.passageId : "p" + std::to_string(idx) + "-" + std::to_string(seed % 46656u);
          have = FitPassage(id, reg.rect, r, o, p);
        }
        in.passages.clear();
        if (have) {
          in.passages.push_back(p);
          CarveFor(in, p);
          for (const Wall& w : PassageWalls(p)) A.foreign.push_back(WallSolid(w, idx));
          ++total;
        }
      }
      A.stage = Attempt::Stage::Lines;
      break;
    }
    case Attempt::Stage::Lines: {
      std::vector<Solid> others = A.foreign;
      for (int idx : A.ids) {
        const Interior& in = A.interiors[idx];
        for (const Wall& w : in.walls) others.push_back(WallSolid(w, idx));
        for (const ArchWall& a : in.archWalls) others.push_back(ArchSolid(a, idx));
        for (const Pillar& p : in.pillars) others.push_back(PillarSolid(p, idx));
      }
      for (int idx : A.ids) {
        const RegionState& reg = world_.Region(idx);
        const Recipe& rc = recipes_.at(idx);
        Rng r(seed ^ (static_cast<uint32_t>(idx + 77) * 0x85EBCA6Bu));
        std::vector<Wall> walls;
        for (int side = 0; side < 2; ++side) {
          const bool west = side == 0;
          if (west ? reg.i == 0 : reg.j == 0) continue; // the shell replaces lines on the map edge
          const bool lineAlongX = !west;
          const double at = west ? reg.rect.x0 : reg.rect.z0;
          const double a = west ? reg.rect.z0 : reg.rect.x0, b = west ? reg.rect.z1 : reg.rect.x1;
          std::vector<double> pins; // where walls of either side meet this line
          std::vector<Iv> cuts;
          for (const Solid& s : others) {
            bool anchored = false;
            if (s.kind != SolidKind::Pillar) {
              // where the end of the wall's block would rest on this line, or its centreline end lies on it
              const double hx = s.kind == SolidKind::Wall && s.z0 == s.z1 ? s.t / 2 : 0, hz = s.kind == SolidKind::Wall && s.x0 == s.x1 ? s.t / 2 : 0;
              const double pts[4][2] = {{s.x0, s.z0}, {s.x1, s.z1}, {s.x0 - hx, s.z0 - hz}, {s.x1 + hx, s.z1 + hz}};
              for (const auto& pt : pts) {
                const bool on = west ? (std::abs(pt[0] - at) < kEps && pt[1] > a - kEps && pt[1] < b + kEps)
                                     : (std::abs(pt[1] - at) < kEps && pt[0] > a - kEps && pt[0] < b + kEps);
                if (on) { pins.push_back(west ? pt[1] : pt[0]); anchored = true; }
              }
              const bool crosses = west ? (s.z0 == s.z1 && s.x0 < at - kEps && s.x1 > at + kEps && s.z0 > a && s.z0 < b)
                                        : (s.x0 == s.x1 && s.z0 < at - kEps && s.z1 > at + kEps && s.x0 > a && s.x0 < b);
              if (crosses) { pins.push_back(west ? s.z0 : s.x0); anchored = true; }
              const bool coll = west ? (s.x0 == s.x1 && std::abs(s.x0 - at) < kEps) : (s.z0 == s.z1 && std::abs(s.z0 - at) < kEps);
              if (coll) { cuts.emplace_back((west ? s.z0 : s.x0) - 0.8, (west ? s.z1 : s.x1) + 0.8); anchored = true; }
            }
            if (anchored) continue;
            const Rect rr = RectOf(s);
            const bool near = west ? (rr.x0 < at + 0.075 + kClear && rr.x1 > at - 0.075 - kClear) : (rr.z0 < at + 0.075 + kClear && rr.z1 > at - 0.075 - kClear);
            if (!near) continue;
            const double m = kClear + 0.08;
            cuts.emplace_back((west ? rr.z0 : rr.x0) - m, (west ? rr.z1 : rr.x1) + m);
          }
          const std::vector<Iv> ivs = Subtract(Clip(LineIntervals(LineStyle(rc, lineAlongX, r), a, b, r, pins), a, b), cuts);
          for (const Iv& iv : ivs) {
            // a short piece stays only where another wall meets it (alone it reads as a stray pillar)
            bool met = false;
            for (double p : pins) met = met || (p > iv.first - kEps && p < iv.second + kEps);
            if (iv.second - iv.first >= (met ? 0.45 : 1.2)) walls.push_back(Along(lineAlongX, at, iv));
          }
        }
        A.lineWalls[idx] = walls;
      }
      A.stage = Attempt::Stage::Repair;
      break;
    }
    case Attempt::Stage::Repair: {
      // up to four repair iterations per step
      for (int k = 0; k < 4; ++k, ++A.repairIt) {
        if (A.repairIt >= 60 * static_cast<int>(A.ids.size())) { A.failed = true; failure_ = "repair limit"; break; }
        struct Ref { int idx; char kind; size_t k; };
        std::vector<Solid> fresh;
        std::vector<Ref> ref;
        for (int idx : A.ids) {
          const Interior& in = A.interiors[idx];
          for (size_t q = 0; q < in.walls.size(); ++q) { fresh.push_back(WallSolid(in.walls[q], idx)); ref.push_back({idx, 'i', q}); }
          const auto& lw = A.lineWalls[idx];
          for (size_t q = 0; q < lw.size(); ++q) { fresh.push_back(WallSolid(lw[q], idx)); ref.push_back({idx, 'l', q}); }
          for (size_t q = 0; q < in.archWalls.size(); ++q) { fresh.push_back(ArchSolid(in.archWalls[q], idx)); ref.push_back({idx, 'a', q}); }
          for (size_t q = 0; q < in.pillars.size(); ++q) { fresh.push_back(PillarSolid(in.pillars[q], idx)); ref.push_back({idx, 'p', q}); }
        }
        const auto defects = FindDefects(fresh, A.foreign, [&](int o) -> const Rect* { return o >= 0 && inTx(o) ? &world_.Region(o).rect : nullptr; }, true);
        if (defects.empty()) { A.stage = Attempt::Stage::Assemble; break; }
        ++A.repairs;
        const Defect& d = defects[0];
        const int ia = d.a, ib = d.b >= 0 && d.b < static_cast<int>(fresh.size()) ? d.b : -1;
        const int pick = ib >= 0 && ref[static_cast<size_t>(ib)].kind == 'i' && ref[static_cast<size_t>(ia)].kind != 'i' ? ib : ia;
        const Ref t = ref[static_cast<size_t>(pick)];
        const Solid* other = nullptr;
        if (pick == ia && d.b >= 0) other = d.b < static_cast<int>(fresh.size()) ? &fresh[static_cast<size_t>(d.b)] : &A.foreign[static_cast<size_t>(d.b) - fresh.size()];
        else if (pick != ia) other = &fresh[static_cast<size_t>(ia)];
        Interior& in = A.interiors[t.idx];
        if (t.kind == 'i') {
          Wall tw;
          // trimming can cascade (a trimmed wall may leave the joint it ended on); past half the
          // budget, offending interior walls are dropped instead
          const bool aggressive = A.repairIt > 30 * static_cast<int>(A.ids.size());
          if (!aggressive && other && TrimAway(in.walls[t.k], RectOf(*other), tw) && tw.Length() >= 0.9) in.walls[t.k] = tw;
          else in.walls.erase(in.walls.begin() + static_cast<long>(t.k));
        } else if (t.kind == 'l') {
          std::vector<Wall>& lw = A.lineWalls[t.idx];
          Wall tw;
          const bool aggressive = A.repairIt > 30 * static_cast<int>(A.ids.size());
          if (!aggressive && other && TrimAway(lw[t.k], RectOf(*other), tw) && tw.Length() >= 1.2) lw[t.k] = tw;
          else lw.erase(lw.begin() + static_cast<long>(t.k));
        }
        else if (t.kind == 'a') in.archWalls.erase(in.archWalls.begin() + static_cast<long>(t.k));
        else in.pillars.erase(in.pillars.begin() + static_cast<long>(t.k));
      }
      break;
    }
    case Attempt::Stage::Assemble: {
      for (int idx : A.ids) {
        const RegionState& reg = world_.Region(idx);
        Interior& in = A.interiors[idx];
        RegionContent c;
        c.walls = A.lineWalls[idx];
        c.walls.insert(c.walls.end(), in.walls.begin(), in.walls.end());
        c.passages = in.passages; c.archWalls = in.archWalls; c.pillars = in.pillars;
        c.rooms = in.rooms.empty() ? std::vector<Rect>{reg.rect} : in.rooms;
        // holes keep clear of every solid (no wall stands at the edge of a drop)
        std::vector<Solid> own;
        ContentSolids(c, idx, own);
        for (const Hole& h : in.holes) {
          bool ok = true;
          for (const Solid& s : own) if (RectGap(RectOf(s), h.r) < 0.8) { ok = false; break; }
          if (ok) c.holes.push_back(h);
        }
        A.contents[idx] = std::move(c);
      }
      OccGrid occ = world_.occ;
      const std::vector<Solid> all = world_.Solids(&A.contents);
      Rect win{};
      bool first = true;
      for (int idx : A.ids) {
        const Rect b = Grow(ContentBounds(A.contents[idx], world_.Region(idx).rect), 0.3);
        occ.Refresh(Grow(world_.Region(idx).bounds, 0.3), all);
        occ.Refresh(b, all);
        win = first ? b : Union(win, b);
        first = false;
      }
      for (double area : SealedPockets(occ, win)) if (area > 1.0) { A.failed = true; failure_ = "sealed pocket"; break; }
      if (!A.failed) A.stage = Attempt::Stage::Fixtures;
      break;
    }
    case Attempt::Stage::Fixtures: {
      const std::vector<Solid> all = world_.Solids(&A.contents);
      std::vector<Rect> blockers;
      for (const Solid& s : all) BlockRects(s, blockers);
      for (int idx : A.ids) for (const Passage& p : A.contents[idx].passages) blockers.push_back(Grow(Footprint(p), 0.2));
      std::vector<Fixture> placed;
      for (const RegionState& reg : world_.regions) if (!inTx(reg.index)) placed.insert(placed.end(), reg.content.fixtures.begin(), reg.content.fixtures.end());
      for (int idx : A.ids) {
        const RegionState& reg = world_.Region(idx);
        const Recipe& rc = recipes_.at(idx);
        RegionContent& c = A.contents[idx];
        const Interior& in = A.interiors[idx];
        Rng r(seed ^ (static_cast<uint32_t>(idx + 31) * 0xC2B2AE35u));
        const bool dead = world_.blackout.count(idx) != 0;
        if (in.keptFixtures) {
          for (const Fixture& f : in.fixtures) {
            bool blocked = false;
            for (const Rect& s : blockers) if (f.x + 0.72 > s.x0 && f.x - 0.72 < s.x1 && f.z + 0.72 > s.z0 && f.z - 0.72 < s.z1) { blocked = true; break; }
            if (!blocked && reg.rect.Contains(f.x, f.z)) c.fixtures.push_back(f);
          }
        } else {
          PlaceRoomFixtures(c, reg.rect, blockers, placed, r, dead);
        }
        const double gain = rc.Has("dim") ? 0.55 : rc.Has("bright") ? 1.12 : 1.0;
        const double kill = rc.Has("dim") ? 0.3 : 0.0;
        for (Fixture& f : c.fixtures) { f.intensity *= gain; if (r() < kill) f.off = true; if (dead) f.off = true; }
        placed.insert(placed.end(), c.fixtures.begin(), c.fixtures.end());
      }
      A.stage = Attempt::Stage::Done;
      break;
    }
    case Attempt::Stage::Done: break;
  }

  if (A.stage == Attempt::Stage::Done) {
    result_.contents = std::move(A.contents);
    result_.attempts = attempt_ + 1;
    result_.repairs = A.repairs;
    ok_ = true;
    done_ = true;
    cur_.reset();
  } else if (A.failed) {
    cur_.reset();
    if (++attempt_ >= 5) done_ = true;
  }
  return done_;
}

bool GenerateTx(const World& world, const std::map<int, Recipe>& recipes, uint32_t seed, GenResult& out, bool keepInterior) {
  Generation g(world, recipes, seed, keepInterior);
  if (!g.Run()) return false;
  out = g.Result();
  return true;
}

const LevelProfile& Level0() { static const LevelProfile p; return p; }
const LevelProfile& Level1() {
  static const LevelProfile level = [] {
    LevelProfile p;
    p.id = "level1";
    p.layout = Layout::Bays;
    p.height = bays::kHeight;
    p.passageLight = 0.5; // as the other narrow corridors
    p.grid = {6, 12}; // one region is one structural bay: 16.7 x 8.3 m
    p.classes = {"concrete:garage,warehouse", "variations:service,unlit"};
    p.archetypes = {{"parking", 5.0}, {"storage", 1.5}, {"service", 1.5}};
    p.passages = 4;
    p.blackoutRegions = 6;
    p.restBetweenJobs = 3; // a bay is worked out at once; this keeps the level about as restless as Level 0
    p.without = {"colonnade", "elongate", "arcade", "drift"}; // the columns never move, and no wall stands loose
    return p;
  }();
  return level;
}
const LevelProfile& LevelOf(const World& world) { return world.level == Level1().id ? Level1() : Level0(); }

std::string PickArchetype(Rng& r, const RegionState& reg, const LevelProfile& level) {
  // the ordinary office fabric dominates; variations stay occasional; the same again is less likely
  double sum = 0;
  for (const auto& w : level.archetypes) sum += (reg.archetype == w.first ? 0.5 : 1.0) * w.second;
  double x = r() * sum;
  for (const auto& w : level.archetypes) { x -= (reg.archetype == w.first ? 0.5 : 1.0) * w.second; if (x <= 0) return w.first; }
  return level.archetypes.empty() ? "office" : level.archetypes[0].first;
}

bool BuildStartingWorld(World& world, uint32_t seed, StartInfo& start, const LevelProfile& level) {
  if (level.layout == Layout::Bays) return BuildBayWorld(world, seed, start, level);
  world = World();
  world.seed = seed;
  Rng r(seed);
  const int startI = 3, startJ = 4, startIdx = startJ * kRN + startI;
  // a limited unlit section: two neighbouring regions, away from the start
  const int bi = 6, bj = 1;
  world.blackout = {bj * kRN + bi, bj * kRN + bi + 1 < kRN * kRN ? bj * kRN + bi + 1 : bj * kRN + bi};
  // passages: a handful of regions, not near the start
  std::vector<int> passageRegions;
  for (int idx : {9, 14, 22, 41, 46, 52, 58, 61, 19}) passageRegions.push_back(idx);
  // scan order: every region is generated against the ones already built
  for (int idx = 0; idx < kRN * kRN; ++idx) {
    RegionState& reg = world.Region(idx);
    Recipe rc;
    Rng pr(Hash(seed, static_cast<uint32_t>(idx), 11));
    rc.params = SharedParams(pr);
    if (idx == startIdx) rc.archetype = "opening";
    else if (std::abs(reg.i - startI) + std::abs(reg.j - startJ) == 1) rc.archetype = (reg.j == startJ - 1) ? "islands" : "office";
    else if (idx == 2 * kRN + 1) rc.archetype = "arcade";
    else if (idx == 5 * kRN + 6) rc.archetype = "hypostyle";
    else if (idx == 6 * kRN + 2) rc.archetype = "dense";
    else if (idx == 1 * kRN + 3) rc.archetype = "office";
    else if (idx == 3 * kRN + 6) { rc.archetype = "hall"; rc.mods.push_back("holes"); }
    else rc.archetype = PickArchetype(r, reg);
    if (std::find(passageRegions.begin(), passageRegions.end(), idx) != passageRegions.end()) { rc.passage = "new"; rc.passageId = "p" + std::to_string(idx); }
    std::map<int, Recipe> one;
    one[idx] = rc;
    GenResult res;
    if (!GenerateTx(world, one, Hash(seed, static_cast<uint32_t>(idx)), res)) {
      // fall back to a plain hall (always fits)
      one[idx].archetype = "hall";
      one[idx].passage = "none";
      if (!GenerateTx(world, one, Hash(seed, static_cast<uint32_t>(idx), 3), res)) return false;
    }
    world.Apply(idx, res.contents[idx]);
    reg.archetype = one[idx].archetype;
    reg.version = 0;
    reg.changeCount = 0;
    reg.changedAt = -1e9;
  }
  // link the passages into non-Euclidean loops
  std::vector<std::string> ids = world.PassageIds();
  for (size_t k = 0; k + 2 < ids.size(); k += 3) {
    TopoOp op;
    op.kind = TopoOpKind::Cycle;
    op.ids = {ids[k], ids[k + 1], ids[k + 2]};
    world.topology.Apply(op, 0);
  }
  world.topology.log.clear();
  const RegionState& s = world.Region(startIdx);
  start = {s.rect.Cx() - 0.6, s.rect.z1 - 1.2, 0.0, startIdx}; // facing -z, through the framed opening
  return true;
}

} // namespace yr
