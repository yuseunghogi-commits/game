#include "Core/YRBays.h"
#include "Core/YRExit.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>

namespace yr {

using namespace bays;

namespace {

using Iv = std::pair<double, double>;

std::vector<Iv> Merge(std::vector<Iv> ivs) {
  std::sort(ivs.begin(), ivs.end());
  std::vector<Iv> out;
  for (const Iv& iv : ivs) {
    if (!out.empty() && iv.first <= out.back().second + 1e-6) out.back().second = std::max(out.back().second, iv.second);
    else out.push_back(iv);
  }
  return out;
}
/** What is left of [a, b] between the gaps (sorted, disjoint). */
std::vector<Iv> Rest(double a, double b, const std::vector<Iv>& gaps) {
  std::vector<Iv> out;
  double at = a;
  for (const Iv& g : gaps) { if (g.first - at > 1e-6) out.emplace_back(at, g.first); at = std::max(at, g.second); }
  if (b - at > 1e-6) out.emplace_back(at, b);
  return out;
}

bool IsHall(const RegionState& r) { return r.home != "service"; }
double RowZ(const RegionState& r) { return r.rect.Cz(); }                // the row of columns
double DoorZ(const RegionState& r) { return RowZ(r) + kDoorOff; }        // doors beside the aisle, cross corridors
Iv DoorAt(double c, double width = kDoor) { return {c - width / 2, c + width / 2}; }

int AreaOf(const World& w, int region) { return region < 0 ? -1 : w.Region(region).area; }
/** Same area on both sides of the line, or the map edge: no wall between areas there. */
bool Between(const World& w, int a, int b) { return a >= 0 && b >= 0 && AreaOf(w, a) != AreaOf(w, b); }

/** Where a folded passage fills its region up to the edge: -1 the north side, 1 the south, 0 no passage. */
int PassageSide(const World& w, int region) {
  const RegionState& r = w.Region(region);
  if (IsHall(r) || AreaOf(w, w.Neighbour(region, -1, 0)) == r.area) return 0; // in the first column of its area
  const bool top = AreaOf(w, w.Neighbour(region, 0, -1)) != r.area, bottom = AreaOf(w, w.Neighbour(region, 0, 1)) != r.area;
  if (top == bottom) return 0; // the middle of an area, or an area too short to walk round the passage
  // against the map edge where there is one, so that no way out is lost
  int first = region, last = region;
  while (AreaOf(w, w.Neighbour(first, 0, -1)) == r.area) first = w.Neighbour(first, 0, -1);
  while (AreaOf(w, w.Neighbour(last, 0, 1)) == r.area) last = w.Neighbour(last, 0, 1);
  const bool atBottom = w.Neighbour(last, 0, 1) < 0 || (w.Neighbour(first, 0, -1) >= 0 && Hash(w.seed, static_cast<uint32_t>(r.area), 31) % 2 == 0);
  return atBottom ? (bottom ? 1 : 0) : (top ? -1 : 0);
}

/** The line on the north side of a region cannot be passed where a passage backs onto it. */
bool NorthBlocked(const World& w, int region) {
  const int up = w.Neighbour(region, 0, -1);
  return PassageSide(w, region) == -1 || (up >= 0 && PassageSide(w, up) == 1);
}

std::vector<Iv> WestOpenings(const World& w, int region) {
  const int left = w.Neighbour(region, -1, 0);
  if (!Between(w, left, region)) return {};
  const int al = AreaOf(w, left), ar = AreaOf(w, region);
  auto same = [&](int k) { return k >= 0 && AreaOf(w, k) == ar && AreaOf(w, w.Neighbour(k, -1, 0)) == al; };
  int first = region, len = 1, row = 0;
  while (same(w.Neighbour(first, 0, -1))) { first = w.Neighbour(first, 0, -1); ++len; ++row; }
  while (same(w.Neighbour(region, 0, len - row))) ++len;
  const RegionState& r = w.Region(region);
  Rng g(Hash(w.seed, static_cast<uint32_t>(first), 21));
  std::vector<Iv> out;
  if (!IsHall(r) || !IsHall(w.Region(left))) {
    const int sure = g.Int(len);
    for (int k = 0; k < len; ++k) { const bool has = g() < 0.6 || k == sure; if (has && k == row) out.push_back(DoorAt(DoorZ(r))); }
    return out;
  }
  // one or two ways through each stretch: a gate across the line between two bays, or a door
  const int n = len >= 3 ? 2 : 1;
  for (int q = 0; q < n; ++q) {
    const int at = std::min(len - 1, static_cast<int>((q + g()) * len / n));
    const bool gate = g() < 0.75 && at + 1 < len;
    if (gate && row == at) out.emplace_back(r.rect.z1 - kGate / 2, r.rect.z1);
    if (gate && row == at + 1) out.emplace_back(r.rect.z0, r.rect.z0 + kGate / 2);
    if (!gate && row == at) out.push_back(DoorAt(DoorZ(r)));
  }
  return Merge(out);
}

std::vector<Iv> NorthOpenings(const World& w, int region) {
  const int up = w.Neighbour(region, 0, -1);
  if (!Between(w, up, region)) return {};
  const int au = AreaOf(w, up), ad = AreaOf(w, region);
  auto same = [&](int k) { return k >= 0 && AreaOf(w, k) == ad && AreaOf(w, w.Neighbour(k, 0, -1)) == au; };
  int first = region;
  while (same(w.Neighbour(first, -1, 0))) first = w.Neighbour(first, -1, 0);
  std::vector<int> can;
  for (int k = first; same(k); k = w.Neighbour(k, 1, 0)) if (!NorthBlocked(w, k)) can.push_back(k);
  if (can.empty()) return {};
  Rng g(Hash(w.seed, static_cast<uint32_t>(first), 22));
  const int sure = g.Pick(can);
  std::vector<Iv> out;
  for (int k : can) {
    const bool has = g() < 0.45 || k == sure;
    const double kind = g();
    if (!has || k != region) continue;
    const double c = w.Region(region).rect.Cx();
    if (!IsHall(w.Region(region)) || !IsHall(w.Region(up))) out.push_back(DoorAt(c));
    else if (kind < 0.75) out.push_back(DoorAt(c, 5.8)); // the whole aisle
    else if (kind < 0.88) out.push_back(DoorAt(c));
    else out.push_back(DoorAt(c + 5.6, 2.4));            // out of the stalls
  }
  return out;
}

/** The wall pieces a region owns on one side. */
void LineWalls(const World& w, int region, int side, Rng& r, bool open, std::vector<Wall>& out) {
  const RegionState& reg = w.Region(region);
  const int other = side == 0 ? w.Neighbour(region, -1, 0) : w.Neighbour(region, 0, -1);
  if (other < 0) return; // the shell stands on the map edge
  const double a = side == 0 ? reg.rect.z0 : reg.rect.x0, b = side == 0 ? reg.rect.z1 : reg.rect.x1;
  const double chance = r();
  std::vector<Iv> gaps;
  if (!Between(w, other, region)) {
    // inside a hall: now and then a wall between the stalls that stand back to back
    if (side == 1 || !IsHall(reg) || open || chance >= 0.42) return;
  } else {
    gaps = side == 0 ? WestOpenings(w, region) : NorthOpenings(w, region);
    const bool canDoor = side == 0 || !NorthBlocked(w, region);
    const std::vector<Iv> door = canDoor ? std::vector<Iv>{DoorAt(side == 0 ? DoorZ(reg) : reg.rect.Cx())} : std::vector<Iv>{};
    const bool built = reg.archetype != "empty"; // the level starts with the openings the building has
    if (open) { if (gaps.empty()) gaps = door; }
    else if (built && chance < 0.2) gaps.clear();
    else if (built && chance < 0.4) gaps = door;
  }
  for (const Iv& iv : Rest(a, b, gaps))
    out.push_back(side == 0 ? Wall{reg.rect.x0, iv.first, reg.rect.x0, iv.second} : Wall{iv.first, reg.rect.z0, iv.second, reg.rect.z0});
}

/** Floor beside the walls of a hall that crates leave free: in front of every opening there is or can be. */
std::vector<Rect> KeepFree(const World& w, int region) {
  const RegionState& r = w.Region(region);
  const Rect& R = r.rect;
  const double deep = R.W() / 2 - kColumnOff + 0.2; // from the wall to the aisle
  std::vector<Rect> out;
  for (int side = 0; side < 2; ++side) { // west, east
    const int n = w.Neighbour(region, side == 0 ? -1 : 1, 0);
    if (!Between(w, n, region)) continue;
    std::vector<Iv> gaps = WestOpenings(w, side == 0 ? region : n);
    gaps.push_back(DoorAt(DoorZ(r)));
    for (const Iv& g : gaps) out.push_back(side == 0 ? Rect{R.x0, g.first - 0.1, R.x0 + deep, g.second + 0.1} : Rect{R.x1 - deep, g.first - 0.1, R.x1, g.second + 0.1});
  }
  for (int side = 0; side < 2; ++side) { // north, south
    const int n = w.Neighbour(region, 0, side == 0 ? -1 : 1);
    if (!Between(w, n, region)) continue;
    for (const Iv& g : NorthOpenings(w, side == 0 ? region : n)) out.push_back(side == 0 ? Rect{g.first - 0.1, R.z0, g.second + 0.1, R.z0 + 3} : Rect{g.first - 0.1, R.z1 - 3, g.second + 0.1, R.z1});
  }
  return out;
}

void PlaceCrates(const World& w, int region, const Recipe& rc, Rng& r, RegionContent& c) {
  const RegionState& reg = w.Region(region);
  const Rect& R = reg.rect;
  const std::vector<Rect> keep = KeepFree(w, region);
  auto put = [&](double x, double z, double wide, double deep, double h) {
    const Crate k{{x - wide / 2, z - deep / 2, x + wide / 2, z + deep / 2}, h};
    for (const Rect& f : keep) if (Overlaps(k.r, f)) return false;
    c.crates.push_back(k);
    return true;
  };
  if (rc.hasSource && !rc.source.pillars.empty()) { // a copy of a hall seen before
    for (const Crate& k : rc.source.crates) put(k.r.Cx() + R.x0 - rc.sourceRect.x0, k.r.Cz() + R.z0 - rc.sourceRect.z0, k.r.W(), k.r.D(), k.h);
    return;
  }
  if (rc.Has("empty")) return;
  if (rc.archetype != "storage") {
    // a crate left behind in a stall, here and there
    for (int s = -1; s <= 1; s += 2)
      for (double dz : {-2.3, 2.3}) { const double k = r(), off = r.Range(5.0, 6.4); if (k < 0.05) put(R.Cx() + s * off, RowZ(reg) + dz, 1.0, 0.8, 0.9); }
    return;
  }
  // two rows of stacks on each side, between the columns and the wall
  for (int s = -1; s <= 1; s += 2)
    for (double dz : {-3.4, -1.95, 1.2, 2.65, 3.4}) // the last one takes over where a doorway pushes out the two before it
      for (int row = 0; row < 2; ++row) {
        const double pick = r(), h = 0.55 + 0.6 * r.Int(3), jx = r.Range(0, 0.1), jz = r.Range(-0.06, 0.06);
        const double z = RowZ(reg) + dz + jz;
        if (dz > 3) { bool taken = false; for (const Crate& k : c.crates) taken = taken || (k.r.Cz() > RowZ(reg) + 1.9 && (k.r.Cx() - R.Cx()) * s > 0); if (taken) continue; }
        if (pick < 0.8) put(R.Cx() + s * (4.6 + 1.6 * row + jx), z, 1.12, 0.96, h);
      }
}

/** Cars left in the stalls of a parking hall: some halls nearly empty, some half full. */
void PlaceCars(const World& w, int region, const Recipe& rc, Rng& r, RegionContent& c) {
  const RegionState& reg = w.Region(region);
  if (reg.home != "parking" || rc.Has("empty")) return;
  const Rect& R = reg.rect;
  const int below = w.Neighbour(region, 0, 1);
  const bool shared = below >= 0 && AreaOf(w, below) == reg.area; // the stall on the line to the next bay
  std::vector<Rect> keep = KeepFree(w, region);
  if (shared) for (const Rect& f : KeepFree(w, below)) keep.push_back(f);
  for (const Crate& k : c.crates) keep.push_back(Grow(k.r, 0.15));
  if (shared) for (const Crate& k : w.Region(below).content.crates) keep.push_back(Grow(k.r, 0.15));
  auto put = [&](const Car& k) {
    const Rect f = CarRect(k);
    for (const Rect& q : keep) if (Overlaps(f, q)) return;
    c.cars.push_back(k);
  };
  if (rc.hasSource && !rc.source.pillars.empty()) { // a copy of a hall seen before, down to the cars
    for (Car k : rc.source.cars) {
      const bool line = std::abs(k.z - rc.sourceRect.z1) < 0.5;
      k.x += R.x0 - rc.sourceRect.x0; k.z += R.z0 - rc.sourceRect.z0;
      if (!line || shared) put(k);
    }
    return;
  }
  Rng hall(Hash(w.seed, static_cast<uint32_t>(reg.area), 42));
  const double full = 0.22 + 0.36 * hall();
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 3; ++k) {
      const double take = r(), kind = r(), in = r(), dx = r(), dz = r.Range(-0.10, 0.10);
      const uint32_t look = static_cast<uint32_t>(r() * 4294967295.0);
      if (take >= full || (k == 2 && !shared)) continue;
      Car car;
      car.kind = kind < 0.30 ? CarKind::Saloon : kind < 0.56 ? CarKind::Hatchback : kind < 0.72 ? CarKind::Estate : kind < 0.84 ? CarKind::Van : CarKind::Covered;
      car.nose = in < 0.7 ? s : -s; // most drove straight in
      car.look = look;
      const double half = SizeOf(car.kind).length / 2, far = kCarReach - 0.09 - half, near = kCarAisle + 0.09 + half;
      car.x = R.Cx() + s * std::max(near, far - 0.25 * dx);
      car.z = (k == 2 ? R.z1 : RowZ(reg) + (k == 0 ? -1 : 1) * kStallMid) + dz;
      put(car);
    }
}

Fixture Tube(double x, double z, bool alongX, double intensity, bool lit, Rng& r) {
  Fixture f;
  f.x = x; f.z = z; f.alongX = alongX;
  f.intensity = intensity * r.Range(0.9, 1.05);
  f.warmth = std::min(1.0, std::max(0.0, 0.3 + r.Range(-0.1, 0.1))); // cooler than Level 0
  const double k = r();
  const int slot = r.Int(4);
  f.off = !lit;
  // no tube here burns steadily (YRTube.h): most go out for a moment now and then, some for longer than they are on
  f.flicker = !lit ? -1 : k < 0.40 ? 0 : k < 0.72 ? 1 : k < 0.88 ? 2 : slot;
  return f;
}

void FillHall(const World& w, int region, const Recipe& rc, Rng& r, Rng& cars, RegionContent& c) {
  const RegionState& reg = w.Region(region);
  const Rect& R = reg.rect;
  c.rooms.push_back(R);
  for (int s = -1; s <= 1; s += 2) c.pillars.push_back({R.Cx() + s * kColumnOff, RowZ(reg), kColumn});
  PlaceCrates(w, region, rc, r, c);
  PlaceCars(w, region, rc, cars, c);
  // one tube in the aisle between every two beams; many are dead
  const bool ends = AreaOf(w, w.Neighbour(region, 0, 1)) != reg.area;
  Rng hall(Hash(w.seed, static_cast<uint32_t>(reg.area), 41));
  const double share = rc.archetype == "storage" ? 0.62 : 0.55 + 0.35 * hall();
  const double k = r();
  bool lit = k < share || (reg.i + reg.j) % 4 == 0; // never a whole hall by chance
  if (rc.hasSource && !rc.source.pillars.empty() && !rc.source.fixtures.empty()) lit = !rc.source.fixtures[0].off;
  c.fixtures.push_back(Tube(R.Cx(), ends ? R.z1 - 0.75 : R.z1, false, 1.0, lit, r));
}

void FillService(const World& w, int region, Rng& r, RegionContent& c) {
  const RegionState& reg = w.Region(region);
  const Rect& R = reg.rect;
  const double x = R.Cx(), z = DoorZ(reg), h = kCorridor / 2;
  const int side = PassageSide(w, region);
  if (side == 0) {
    // closed rooms around a corridor each way; blocks run on across the line to the next region
    for (int s = -1; s <= 1; s += 2) {
      const double x0 = s < 0 ? R.x0 : x + h, x1 = s < 0 ? x - h : R.x1;
      c.blocks.push_back({x0, R.z0, x1, z - h});
      c.blocks.push_back({x0, z + h, x1, R.z1});
    }
    c.rooms.push_back({x - h, R.z0, x + h, R.z1});
    c.rooms.push_back({R.x0, z - h, x - h, z + h});
    c.rooms.push_back({x + h, z - h, R.x1, z + h});
    c.fixtures.push_back(Tube(x, RowZ(reg) - 1.7, false, 0.45, r() < 0.8, r));
    for (int s = -1; s <= 1; s += 2) c.fixtures.push_back(Tube(x + s * 4.7, z, true, 0.45, r() < 0.45, r));
    return;
  }
  // a folded passage across the end of the corridor, with a way round it past two small lobbies
  const Rect foot = LocalFoot();
  const double len = foot.W(), deep = foot.D(), mid = side > 0 ? R.z0 + kStrip + deep / 2 : R.z1 - kStrip - deep / 2;
  Passage p;
  p.id = "b" + std::to_string(region);
  p.rot = Hash(w.seed, static_cast<uint32_t>(region), 51) % 2 ? 2 : 0; // some turn you round on the way
  p.x = x - (p.rot == 0 ? 1 : -1) * foot.Cx();
  p.z = mid;
  c.passages.push_back(p);
  const double x0 = x - len / 2, x1 = x + len / 2;
  c.blocks.push_back(side > 0 ? Rect{x0, mid + deep / 2, x1, R.z1} : Rect{x0, R.z0, x1, mid - deep / 2});
  c.rooms.push_back({R.x0, R.z0, x0, R.z1});
  c.rooms.push_back({x1, R.z0, R.x1, R.z1});
  c.rooms.push_back(side > 0 ? Rect{x0, R.z0, x1, R.z0 + kStrip} : Rect{x0, R.z1 - kStrip, x1, R.z1});
  c.fixtures.push_back(Tube((R.x0 + x0) / 2, RowZ(reg), false, 0.45, true, r));
  c.fixtures.push_back(Tube((x1 + R.x1) / 2, RowZ(reg), false, 0.45, r() < 0.6, r));
}

} // namespace

// ------------------------------------------------------------------ cars
bays::CarSize bays::SizeOf(CarKind k) {
  switch (k) {
    case CarKind::Saloon: return {4.52, 1.84, 1.42};
    case CarKind::Hatchback: return {3.95, 1.80, 1.46};
    case CarKind::Estate: return {4.60, 1.86, 1.47};
    case CarKind::Van: return {4.66, 1.94, 1.94};
    default: return {4.56, 1.86, 1.45}; // under its cover it could be any
  }
}
double bays::CarTurn(const Car& c) { return (static_cast<double>(c.look >> 24) / 255 - 0.5) * 0.06; }

Rect CarRect(const Car& c) {
  const CarSize s = SizeOf(c.kind);
  const double a = std::abs(CarTurn(c)), hx = (s.length * std::cos(a) + s.width * std::sin(a)) / 2, hz = (s.width * std::cos(a) + s.length * std::sin(a)) / 2;
  return {c.x - hx, c.z - hz, c.x + hx, c.z + hz};
}

// ------------------------------------------------------------------ the building
std::vector<Area> bays::PlanAreas(uint32_t seed) {
  const char *P = "parking", *S = "storage", *V = "service";
  if (seed == World().seed) // the plan agreed for the game's own seed (Docs/preview/level1-plan.png)
    return {{0, 0, 3, 2, P}, {3, 0, 2, 3, S}, {5, 0, 1, 6, P}, {0, 2, 1, 4, P}, {1, 2, 1, 4, S}, {2, 2, 1, 4, S}, {3, 3, 2, 3, P}, {0, 6, 2, 3, P},
            {2, 6, 1, 3, V}, {3, 6, 2, 3, P}, {5, 6, 1, 3, V}, {0, 9, 1, 3, V}, {1, 9, 2, 3, P}, {3, 9, 1, 3, V}, {4, 9, 2, 3, P, true}};
  const Grid g = Level1().grid;
  Rng r(Hash(seed, 1, 61));
  // split the building in two again and again, across its longer side as a rule
  std::vector<Area> todo{{0, 0, g.cols, g.rows, P}}, out;
  while (!todo.empty()) {
    const Area a = todo.back();
    todo.pop_back();
    const int size = a.w * a.h;
    const bool across = a.w * 2 > a.h * r.Range(0.8, 1.3); // a region is twice as wide as it is deep
    const int n = across ? a.w : a.h;
    const double k = r(), at = r.Range(0.35, 0.65);
    if (size <= 6 || n < 2 || (size <= 8 && k < 0.35)) { out.push_back(a); continue; }
    const int c = std::max(1, std::min(n - 1, static_cast<int>(std::lround(n * at))));
    Area b = a, d = a;
    if (across) { b.w = c; d.i += c; d.w -= c; } else { b.h = c; d.j += c; d.h -= c; }
    todo.push_back(b);
    todo.push_back(d);
  }
  auto size = [&](size_t k) { return out[k].w * out[k].h; };
  // the hall one arrives in: the largest along the south side
  size_t start = 0;
  for (size_t k = 0; k < out.size(); ++k)
    if (out[k].j + out[k].h == g.rows && (out[start].j + out[start].h != g.rows || size(k) > size(start))) start = k;
  // service corridors: two to four narrow parts; if the split made too few, one is cut from a hall
  auto service = [&] { int n = 0; for (const Area& a : out) n += a.kind == V; return n; };
  for (size_t k = 0; k < out.size() && service() < 4; ++k)
    if (k != start && out[k].w == 1 && out[k].h >= 2 && out[k].h <= 4) out[k].kind = V;
  for (size_t k = 0; k < out.size() && service() < 2; ++k)
    if (k != start && out[k].w >= 2 && out[k].h >= 2) {
      Area cut = out[k];
      cut.w = 1; cut.h = std::min(cut.h, 3); cut.kind = V;
      Area below = out[k];
      below.w = 1; below.j += cut.h; below.h -= cut.h;
      out[k].i += 1; out[k].w -= 1;
      out.push_back(cut);
      if (below.h > 0) out.push_back(below);
    }
  std::vector<size_t> halls;
  for (size_t k = 0; k < out.size(); ++k) if (k != start && out[k].kind != V) halls.push_back(k);
  for (size_t k = halls.size(); k > 1; --k) std::swap(halls[k - 1], halls[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
  // one unlit hall, and storage in about a fifth of the building
  int stored = 0;
  bool dark = false;
  for (size_t k : halls) {
    if (!dark && size(k) >= 3 && size(k) <= 8) { out[k].unlit = true; dark = true; }
    else if (stored < 12) { out[k].kind = S; stored += size(k); }
  }
  return out;
}

std::vector<std::pair<double, double>> BayOpenings(const World& w, int region, int side) { return side == 0 ? WestOpenings(w, region) : NorthOpenings(w, region); }
bool HoldsPassage(const World& w, int region) { return PassageSide(w, region) != 0; }

RegionContent BuildBay(const World& w, int region, const Recipe& rc, uint32_t seed, bool open) {
  const RegionState& reg = w.Region(region);
  Rng lines(Hash(seed, static_cast<uint32_t>(region), 71)), inside(Hash(seed, static_cast<uint32_t>(region), 72)), cars(Hash(seed, static_cast<uint32_t>(region), 73));
  RegionContent c;
  if (rc.Has("keep-interior")) c = reg.content;
  else if (IsHall(reg)) FillHall(w, region, rc, inside, cars, c);
  else FillService(w, region, inside, c);
  c.walls.clear(); // all walls of a bay stand on its lines
  for (int side = 0; side < 2; ++side) LineWalls(w, region, side, lines, open, c.walls);
  const bool dead = w.blackout.count(region) != 0, dim = rc.Has("dim");
  for (Fixture& f : c.fixtures) {
    if (dim) { f.intensity *= 0.55; if (inside() < 0.3) f.off = true; }
    if (dead) f.off = true;
    if (f.off) f.flicker = -1;
  }
  LightExit(w, region, c);
  return c;
}

void LightExit(const World& w, int region, RegionContent& c) {
  if (region != w.exit.region || c.fixtures.empty()) return;
  Fixture& f = c.fixtures[0]; // the corridor's own tube
  f.off = false;
  f.flicker = 3; // it only winks
  f.intensity = std::max(f.intensity, 0.45);
}

void ShareStalls(const World& w, std::map<int, RegionContent>& contents) {
  for (auto& kv : contents) {
    const int above = w.Neighbour(kv.first, 0, -1);
    if (above < 0) continue;
    const auto fresh = contents.find(above);
    std::vector<Crate>& crates = kv.second.crates;
    const auto taken = [](const Car& c, const Crate& k) { return Overlaps(CarRect(c), Grow(k.r, 0.1)); };
    if (fresh != contents.end()) { // the car has only just been put there: it goes
      std::vector<Car>& cars = fresh->second.cars;
      cars.erase(std::remove_if(cars.begin(), cars.end(), [&](const Car& c) { return std::any_of(crates.begin(), crates.end(), [&](const Crate& k) { return taken(c, k); }); }), cars.end());
    } else {
      const std::vector<Car>& cars = w.Region(above).content.cars;
      crates.erase(std::remove_if(crates.begin(), crates.end(), [&](const Crate& k) { return std::any_of(cars.begin(), cars.end(), [&](const Car& c) { return taken(c, k); }); }), crates.end());
    }
  }
}

const char* BayDefect(const World& w, const std::map<int, RegionContent>& contents) {
  std::vector<Solid> fresh, others = w.ShellSolids();
  Rect win{};
  bool first = true;
  for (const auto& kv : contents) {
    ContentSolids(kv.second, kv.first, fresh);
    const Rect b = Grow(Union(w.Region(kv.first).bounds, ContentBounds(kv.second, w.Region(kv.first).rect)), 0.3);
    win = first ? b : Union(win, b);
    first = false;
  }
  for (const RegionState& r : w.regions) if (contents.count(r.index) == 0 && Overlaps(r.bounds, win, 2)) ContentSolids(r.content, r.index, others);
  const auto bad = FindDefects(fresh, others, [&](int o) -> const Rect* { return contents.count(o) ? &w.Region(o).rect : nullptr; }, true);
  if (!bad.empty()) return bad[0].reason;
  // everything stays within reach without going through a passage, wherever that leads
  std::vector<Solid> all = w.Solids(&contents);
  std::vector<Rect> filled;
  for (const RegionState& r : w.regions) {
    const auto it = contents.find(r.index);
    for (const Passage& p : (it == contents.end() ? r.content : it->second).passages) { filled.push_back(Footprint(p)); all.push_back(BlockSolid(filled.back(), r.index)); }
  }
  OccGrid occ = w.occ;
  occ.Refresh(win, all);
  for (const Rect& f : filled) occ.Refresh(Grow(f, 0.3), all);
  for (double area : SealedPockets(occ, Rect{-kHalf, -kHalf, kHalf, kHalf})) if (area > 1.0) return "cut off";
  return nullptr;
}

bool BuildBayWorld(World& world, uint32_t seed, StartInfo& start, const LevelProfile& level) {
  world = World(level.id, level.grid);
  world.seed = seed;
  const std::vector<Area> areas = PlanAreas(seed);
  int first = -1;
  for (size_t k = 0; k < areas.size(); ++k) {
    const Area& a = areas[k];
    for (int j = a.j; j < a.j + a.h; ++j)
      for (int i = a.i; i < a.i + a.w; ++i) {
        RegionState& r = world.Region(j * level.grid.cols + i);
        r.area = static_cast<int>(k);
        r.home = a.kind;
        if (a.unlit) world.blackout.insert(r.index);
      }
    if (first < 0 && a.j + a.h == level.grid.rows && !a.unlit && a.kind == std::string("parking")) first = (a.j + a.h - 1) * level.grid.cols + a.i;
  }
  if (first < 0) return false;
  for (RegionState& reg : world.regions) {
    Recipe rc;
    rc.archetype = reg.home;
    GenResult res;
    if (!GenerateTx(world, {{reg.index, rc}}, Hash(seed, static_cast<uint32_t>(reg.index), 81), res)) return false;
    world.Apply(reg.index, res.contents[reg.index]);
    reg.archetype = reg.home;
    reg.version = 0;
    reg.changeCount = 0;
    reg.changedAt = -1e9;
  }
  // every passage leads into the next one
  TopoOp op;
  op.kind = TopoOpKind::Cycle;
  op.ids = world.PassageIds();
  if (op.ids.size() > 1) world.topology.Apply(op, 0);
  world.topology.log.clear();
  ChooseExit(world, 0); // the game picks again for every new visit
  const RegionState& s = world.Region(first);
  start = {s.rect.Cx(), s.rect.z1 - 2.0, 0.0, first}; // at the end of an aisle, looking down it
  return true;
}

} // namespace yr
