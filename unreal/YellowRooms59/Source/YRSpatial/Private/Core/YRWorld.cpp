#include "Core/YRWorld.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace yr {

Rect RegionRect(int i, int j) { return {-kHalf + i * kRS, -kHalf + j * kRS, -kHalf + (i + 1) * kRS, -kHalf + (j + 1) * kRS}; }
int RegionIndexAt(double x, double z) {
  if (x < -kHalf || z < -kHalf || x > kHalf || z > kHalf) return -1;
  const int i = std::min(kRN - 1, static_cast<int>((x + kHalf) / kRS));
  const int j = std::min(kRN - 1, static_cast<int>((z + kHalf) / kRS));
  return j * kRN + i;
}

Rect ContentBounds(const RegionContent& c, const Rect& rect) {
  Rect b = rect;
  std::vector<Solid> s;
  ContentSolids(c, -1, s);
  for (const Solid& x : s) b = Union(b, RectOf(x));
  return b;
}

std::vector<Fixture> AllFixtures(const RegionContent& c) {
  std::vector<Fixture> out = c.fixtures;
  for (const Passage& p : c.passages) for (const Fixture& f : PassageFixtures(p)) out.push_back(f);
  return out;
}

World::World() {
  for (int j = 0; j < kRN; ++j)
    for (int i = 0; i < kRN; ++i) {
      RegionState r;
      r.index = j * kRN + i;
      r.i = i; r.j = j;
      r.id = "r" + std::to_string(i) + "-" + std::to_string(j);
      r.rect = RegionRect(i, j);
      r.bounds = r.rect;
      r.archetype = "empty";
      regions.push_back(r);
    }
  RebuildOcc();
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
  o << "YRW1;" << seed << ';';
  Num(o, time);
  o << blackout.size() << ',';
  for (int b : blackout) o << b << ',';
  for (const RegionState& r : regions) {
    o << r.archetype << ',' << static_cast<int>(r.persistence) << ',' << r.version << ',' << r.changeCount << ',';
    for (const std::string& t : r.tags) o << t << '+';
    o << ',';
    WriteContent(o, r.content);
  }
  o << topology.Serialize() << '#';
  return o.str();
}

bool World::Deserialize(const std::string& s) {
  Reader rd(s);
  if (rd.Until(';') != "YRW1") return false;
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
    if (!ReadContent(rd, r.content)) return false;
    r.bounds = ContentBounds(r.content, r.rect);
    r.pending.clear(); r.lock.clear(); r.hasMotion = false;
  }
  const std::string topo = rd.Until('#');
  if (!rd.ok) return false;
  RebuildOcc();
  topology.Deserialize(topo);
  topology.Sync(PassageIds());
  return true;
}

int EdgeOwner(int region, int side) {
  if (region < 0 || region >= kRN * kRN) return -1;
  const int i = region % kRN, j = region / kRN;
  if (side == 0) return i + 1 < kRN ? region + 1 : -1;
  if (side == 1) return j + 1 < kRN ? region + kRN : -1;
  return -1;
}

std::vector<Wall> EdgeWalls(const World& w, int region, int side) {
  std::vector<Wall> out;
  const int n = EdgeOwner(region, side);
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
