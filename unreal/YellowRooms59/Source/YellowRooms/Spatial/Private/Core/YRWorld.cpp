#include "Core/YRWorld.h"
#include "Core/YRBays.h"
#include "Core/YRExit.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace yr {

Rect Grid::RectOf(int i, int j) const {
  const double w = 2 * kHalf / cols, d = 2 * kHalf / rows;
  auto edge = [](int k, int n, double step) { return k == n ? kHalf : -kHalf + k * step; }; // the last one exactly on the map edge
  return {edge(i, cols, w), edge(j, rows, d), edge(i + 1, cols, w), edge(j + 1, rows, d)};
}
int Grid::At(double x, double z) const {
  if (x < -kHalf || z < -kHalf || x > kHalf || z > kHalf) return -1;
  const int i = std::min(cols - 1, static_cast<int>((x + kHalf) / (2 * kHalf / cols)));
  const int j = std::min(rows - 1, static_cast<int>((z + kHalf) / (2 * kHalf / rows)));
  return j * cols + i;
}
Rect RegionRect(int i, int j) { return Grid().RectOf(i, j); }
int RegionIndexAt(double x, double z) { return Grid().At(x, z); }

Rect ContentBounds(const RegionContent& c, const Rect& rect) {
  Rect b = rect;
  std::vector<Solid> s;
  ContentSolids(c, -1, s);
  for (const Solid& x : s) b = Union(b, RectOf(x));
  for (const Car& k : c.cars) b = Union(b, CarRect(k)); // one may stand on the line between two bays
  return b;
}

std::vector<Fixture> AllFixtures(const RegionContent& c) {
  std::vector<Fixture> out = c.fixtures;
  for (const Passage& p : c.passages) for (const Fixture& f : PassageFixtures(p)) out.push_back(f);
  return out;
}

World::World(const std::string& levelId, const Grid& regionGrid) : level(levelId), grid(regionGrid) {
  for (int j = 0; j < grid.rows; ++j)
    for (int i = 0; i < grid.cols; ++i) {
      RegionState r;
      r.index = j * grid.cols + i;
      r.i = i; r.j = j;
      r.id = "r" + std::to_string(i) + "-" + std::to_string(j);
      r.rect = grid.RectOf(i, j);
      r.bounds = r.rect;
      r.archetype = "empty";
      regions.push_back(r);
    }
  RebuildOcc();
}

int World::Neighbour(int index, int di, int dj) const {
  const int i = index % grid.cols + di, j = index / grid.cols + dj;
  return i < 0 || j < 0 || i >= grid.cols || j >= grid.rows ? -1 : j * grid.cols + i;
}

const RegionState* World::RegionById(const std::string& id) const {
  for (const RegionState& r : regions) if (r.id == id) return &r;
  return nullptr;
}

std::vector<Solid> World::ShellSolids() const {
  const double h = kHalf;
  std::vector<Solid> out = {WallSolid({-h, -h, h, -h}, -1), WallSolid({-h, h, h, h}, -1), WallSolid({-h, -h, -h, h}, -1), WallSolid({h, -h, h, h}, -1)};
  return out;
}

std::vector<Solid> World::Solids(const std::map<int, RegionContent>* override) const {
  std::vector<Solid> out = ShellSolids();
  for (const RegionState& r : regions) {
    const RegionContent* c = &r.content;
    if (override) { auto it = override->find(r.index); if (it != override->end()) c = &it->second; }
    ContentSolids(*c, r.index, out);
  }
  return out;
}

void World::RebuildOcc() { occ.Build(Solids()); }

void World::Apply(int index, RegionContent content) {
  std::map<int, RegionContent> m;
  m.emplace(index, std::move(content));
  ApplyAll(m);
}

void World::ApplyAll(const std::map<int, RegionContent>& contents) {
  std::vector<Rect> windows;
  for (const auto& kv : contents) {
    RegionState& r = Region(kv.first);
    windows.push_back(Grow(r.bounds, 0.3));
    r.content = kv.second;
    r.bounds = ContentBounds(r.content, r.rect);
    windows.push_back(Grow(r.bounds, 0.3));
    ++r.version;
    r.changedAt = time;
    ++r.changeCount;
  }
  const std::vector<Solid> all = Solids();
  for (const Rect& w : windows) occ.Refresh(w, all);
  topology.Sync(PassageIds());
}

const Passage* World::FindPassage(const std::string& id, int* owner) const {
  for (const RegionState& r : regions)
    for (const Passage& p : r.content.passages)
      if (p.id == id) { if (owner) *owner = r.index; return &p; }
  return nullptr;
}

std::vector<std::string> World::PassageIds() const {
  std::vector<std::string> out;
  for (const RegionState& r : regions) for (const Passage& p : r.content.passages) out.push_back(p.id);
  return out;
}

// ------------------------------------------------------------------ digest & serialisation
namespace {
void Num(std::ostringstream& o, double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.17g,", v + 0.0); // exact round trip
  o << buf;
}
void WriteContent(std::ostringstream& o, const RegionContent& c) {
  o << "W" << c.walls.size() << ':';
  for (const Wall& w : c.walls) { Num(o, w.x0); Num(o, w.z0); Num(o, w.x1); Num(o, w.z1); }
  o << "A" << c.archWalls.size() << ':';
  for (const ArchWall& a : c.archWalls) {
    o << (a.alongX ? 'x' : 'z'); Num(o, a.at); Num(o, a.a); Num(o, a.b); Num(o, a.t); o << a.arches.size() << ',';
    for (const Arch& ar : a.arches) { Num(o, ar.c); Num(o, ar.w); Num(o, ar.spring); }
  }
  o << "P" << c.pillars.size() << ':';
  for (const Pillar& p : c.pillars) { Num(o, p.x); Num(o, p.z); Num(o, p.s); }
  o << "H" << c.holes.size() << ':';
  for (const Hole& h : c.holes) { Num(o, h.r.x0); Num(o, h.r.z0); Num(o, h.r.x1); Num(o, h.r.z1); }
  o << "F" << c.fixtures.size() << ':';
  for (const Fixture& f : c.fixtures) { Num(o, f.x); Num(o, f.z); o << (f.alongX ? 1 : 0) << ','; Num(o, f.intensity); o << (f.off ? 1 : 0) << ',' << f.flicker << ','; Num(o, f.warmth); o << f.group << ','; }
  o << "R" << c.rooms.size() << ':';
  for (const Rect& r : c.rooms) { Num(o, r.x0); Num(o, r.z0); Num(o, r.x1); Num(o, r.z1); }
  o << "S" << c.passages.size() << ':';
  for (const Passage& p : c.passages) { o << p.id << ','; Num(o, p.x); Num(o, p.z); o << p.rot << ',' << (p.mouthASide ? 1 : 0) << ',' << (p.mouthCSide ? 1 : 0) << ','; }
  // only written where there are any, so Level 0's text (and old saves) stay as they were
  if (!c.blocks.empty()) { o << "B" << c.blocks.size() << ':'; for (const Rect& b : c.blocks) { Num(o, b.x0); Num(o, b.z0); Num(o, b.x1); Num(o, b.z1); } }
  if (!c.crates.empty()) { o << "C" << c.crates.size() << ':'; for (const Crate& k : c.crates) { Num(o, k.r.x0); Num(o, k.r.z0); Num(o, k.r.x1); Num(o, k.r.z1); Num(o, k.h); } }
  if (!c.cars.empty()) { o << "K" << c.cars.size() << ':'; for (const Car& k : c.cars) { Num(o, k.x); Num(o, k.z); o << k.nose << ',' << static_cast<int>(k.kind) << ',' << k.look << ','; } }
  o << '|';
}

/** Tiny tokenizer for the format above. */
struct Reader {
  const std::string& s;
  size_t pos = 0;
  bool ok = true;
  explicit Reader(const std::string& str) : s(str) {}
  bool Expect(char c) { if (pos < s.size() && s[pos] == c) { ++pos; return true; } ok = false; return false; }
  std::string Until(char c) {
    const size_t e = s.find(c, pos);
    if (e == std::string::npos) { ok = false; return {}; }
    std::string out = s.substr(pos, e - pos);
    pos = e + 1;
    return out;
  }
  double D() { return std::atof(Until(',').c_str()); }
  long I() { return std::atol(Until(',').c_str()); }
  bool Next(char c) const { return pos < s.size() && s[pos] == c; }
  size_t Count(char tag) { Expect(tag); return static_cast<size_t>(std::atol(Until(':').c_str())); }
};

bool ReadContent(Reader& rd, RegionContent& c) {
  c = RegionContent();
  for (size_t n = rd.Count('W'); rd.ok && n--;) { Wall w; w.x0 = rd.D(); w.z0 = rd.D(); w.x1 = rd.D(); w.z1 = rd.D(); c.walls.push_back(w); }
  for (size_t n = rd.Count('A'); rd.ok && n--;) {
    ArchWall a;
    a.alongX = rd.s[rd.pos++] == 'x';
    a.at = rd.D(); a.a = rd.D(); a.b = rd.D(); a.t = rd.D();
    for (long k = rd.I(); rd.ok && k-- > 0;) { Arch ar; ar.c = rd.D(); ar.w = rd.D(); ar.spring = rd.D(); a.arches.push_back(ar); }
    c.archWalls.push_back(a);
  }
  for (size_t n = rd.Count('P'); rd.ok && n--;) { Pillar p; p.x = rd.D(); p.z = rd.D(); p.s = rd.D(); c.pillars.push_back(p); }
  for (size_t n = rd.Count('H'); rd.ok && n--;) { Hole h; h.r.x0 = rd.D(); h.r.z0 = rd.D(); h.r.x1 = rd.D(); h.r.z1 = rd.D(); c.holes.push_back(h); }
  for (size_t n = rd.Count('F'); rd.ok && n--;) {
    Fixture f; f.x = rd.D(); f.z = rd.D(); f.alongX = rd.I() != 0; f.intensity = rd.D(); f.off = rd.I() != 0; f.flicker = static_cast<int>(rd.I()); f.warmth = rd.D(); f.group = static_cast<int>(rd.I());
    c.fixtures.push_back(f);
  }
  for (size_t n = rd.Count('R'); rd.ok && n--;) { Rect r; r.x0 = rd.D(); r.z0 = rd.D(); r.x1 = rd.D(); r.z1 = rd.D(); c.rooms.push_back(r); }
  for (size_t n = rd.Count('S'); rd.ok && n--;) {
    Passage p; p.id = rd.Until(','); p.x = rd.D(); p.z = rd.D(); p.rot = static_cast<int>(rd.I()); p.mouthASide = rd.I() != 0; p.mouthCSide = rd.I() != 0;
    c.passages.push_back(p);
  }
  if (rd.Next('B')) for (size_t n = rd.Count('B'); rd.ok && n--;) { Rect b; b.x0 = rd.D(); b.z0 = rd.D(); b.x1 = rd.D(); b.z1 = rd.D(); c.blocks.push_back(b); }
  if (rd.Next('C')) for (size_t n = rd.Count('C'); rd.ok && n--;) { Crate k; k.r.x0 = rd.D(); k.r.z0 = rd.D(); k.r.x1 = rd.D(); k.r.z1 = rd.D(); k.h = rd.D(); c.crates.push_back(k); }
  if (rd.Next('K')) for (size_t n = rd.Count('K'); rd.ok && n--;) {
    Car k; k.x = rd.D(); k.z = rd.D(); k.nose = rd.I() < 0 ? -1 : 1;
    const long kind = rd.I();
    k.look = static_cast<uint32_t>(std::strtoul(rd.Until(',').c_str(), nullptr, 10));
    if (kind < 0 || kind >= static_cast<long>(CarKind::Count)) return false;
    k.kind = static_cast<CarKind>(kind);
    c.cars.push_back(k);
  }
  rd.Expect('|');
  return rd.ok;
}
} // namespace

uint64_t World::Digest() const {
  std::ostringstream o;
  for (const RegionState& r : regions) WriteContent(o, r.content);
  o << topology.Serialize();
  for (int b : blackout) o << b << ',';
  uint64_t h = 1469598103934665603ull; // FNV-1a
  for (unsigned char ch : o.str()) { h ^= ch; h *= 1099511628211ull; }
  return h;
}

std::string World::Serialize() const {
  std::ostringstream o;
  const bool first = level == "level0"; // its format is the one saves have always had
  if (first) o << "YRW1;" << seed << ';';
  else o << "YRW2;" << level << ';' << grid.cols << ';' << grid.rows << ';' << seed << ';';
  Num(o, time);
  o << blackout.size() << ',';
  for (int b : blackout) o << b << ',';
  for (const RegionState& r : regions) {
    o << r.archetype << ',' << static_cast<int>(r.persistence) << ',' << r.version << ',' << r.changeCount << ',';
    for (const std::string& t : r.tags) o << t << '+';
    o << ',';
    if (!first) o << r.area << ',' << r.home << ',';
    WriteContent(o, r.content);
  }
  o << topology.Serialize() << '#';
  if (exit.region >= 0) o << exit.region << ',' << exit.side << ',' << exit.tries << ',' << exit.open << ',';
  if (seam.region >= 0) { o << "seam," << seam.region << ',' << seam.side << ','; Num(o, seam.at); }
  return o.str();
}

bool World::Deserialize(const std::string& s) {
  Reader rd(s);
  const std::string format = rd.Until(';');
  if (format != "YRW1" && format != "YRW2") return false;
  std::string id = "level0";
  Grid g;
  if (format == "YRW2") {
    id = rd.Until(';');
    g.cols = std::atoi(rd.Until(';').c_str());
    g.rows = std::atoi(rd.Until(';').c_str());
    if (!rd.ok || g.cols < 1 || g.rows < 1 || g.cols > 32 || g.rows > 32) return false;
  }
  if (id != level || g.cols != grid.cols || g.rows != grid.rows) *this = World(id, g);
  seed = static_cast<uint32_t>(std::strtoul(rd.Until(';').c_str(), nullptr, 10));
  time = rd.D();
  blackout.clear();
  for (long n = rd.I(); rd.ok && n-- > 0;) blackout.insert(static_cast<int>(rd.I()));
  for (RegionState& r : regions) {
    r.archetype = rd.Until(',');
    r.persistence = static_cast<Persistence>(rd.I());
    r.version = static_cast<uint32_t>(rd.I());
    r.changeCount = static_cast<int>(rd.I());
    r.tags.clear();
    std::stringstream tags(rd.Until(','));
    for (std::string t; std::getline(tags, t, '+');) if (!t.empty()) r.tags.push_back(t);
    if (format == "YRW2") { r.area = static_cast<int>(rd.I()); r.home = rd.Until(','); }
    if (!ReadContent(rd, r.content)) return false;
    r.bounds = ContentBounds(r.content, r.rect);
    r.pending.clear(); r.lock.clear(); r.hasMotion = false;
  }
  const std::string topo = rd.Until('#');
  if (!rd.ok) return false;
  RebuildOcc();
  topology.Deserialize(topo);
  topology.Sync(PassageIds());
  exit = ExitLock();
  seam = SeamPlace();
  if (rd.pos == s.size()) { ChooseExit(*this, 0); return true; } // no way out in this level, or saved before there was one
  if (s.compare(rd.pos, 5, "seam,") == 0) {
    rd.pos += 5;
    seam.region = static_cast<int>(rd.I()); seam.side = static_cast<int>(rd.I()); seam.at = rd.D();
    return rd.ok && seam.region >= 0 && seam.region < grid.Count() && seam.side >= 0 && seam.side < 4;
  }
  exit.region = static_cast<int>(rd.I()); exit.side = static_cast<int>(rd.I());
  exit.tries = static_cast<int>(rd.I()); exit.open = rd.I() != 0;
  return rd.ok && exit.region >= 0 && exit.region < grid.Count();
}

namespace {
int OwnerOf(const Grid& g, int region, int side) {
  if (region < 0 || region >= g.Count()) return -1;
  if (side == 0) return region % g.cols + 1 < g.cols ? region + 1 : -1;
  if (side == 1) return region / g.cols + 1 < g.rows ? region + g.cols : -1;
  return -1;
}
} // namespace
int EdgeOwner(const World& w, int region, int side) { return OwnerOf(w.grid, region, side); }
int EdgeOwner(int region, int side) { return OwnerOf(Grid(), region, side); }

std::vector<Wall> EdgeWalls(const World& w, int region, int side) {
  std::vector<Wall> out;
  const int n = EdgeOwner(w, region, side);
  if (n < 0) return out;
  const RegionState& nb = w.Region(n);
  for (const Wall& wl : nb.content.walls) {
    const bool onLine = side == 0 ? (wl.x0 == wl.x1 && std::abs(wl.x0 - nb.rect.x0) < kEps)
                                  : (wl.z0 == wl.z1 && std::abs(wl.z0 - nb.rect.z0) < kEps);
    if (onLine) out.push_back(wl);
  }
  return out;
}

} // namespace yr
