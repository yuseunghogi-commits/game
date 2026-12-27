#include "YRFlesh.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace yr {
namespace mesh {
namespace flesh {

using drift::Cross;
using drift::Dot;
using drift::Length;
using drift::Unit;

double Mix(double a, double b, double t) { return a + (b - a) * t; }
double Step01(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }

namespace {
double Lattice(int i, int j, int k) { return Hash(static_cast<uint32_t>(i), static_cast<uint32_t>(j), static_cast<uint32_t>(k)) / 2147483648.0 - 1; }
} // namespace

double Noise(V3 p) {
  const double fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
  const int i = static_cast<int>(fx), j = static_cast<int>(fy), k = static_cast<int>(fz);
  const auto S = [](double t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  const double x = S(p.x - fx), y = S(p.y - fy), z = S(p.z - fz);
  const auto Row = [&](int b, int c) { return Mix(Lattice(i, j + b, k + c), Lattice(i + 1, j + b, k + c), x); };
  return Mix(Mix(Row(0, 0), Row(1, 0), y), Mix(Row(0, 1), Row(1, 1), y), z);
}

double Ridges(V3 p, int octaves) {
  double sum = 0, w = .5, all = 0;
  for (int k = 0; k < octaves; ++k) { sum += w * (1 - std::abs(Noise(p))); all += w; w *= .5; p = p * 2.07 + V3{17.3, 5.1, 9.7}; }
  return sum / all;
}

double DistanceTo(const Lump& l, V3 p) {
  if (l.rb < 0) {
    const V3 d = p - l.a, q{d.x / l.b.x, d.y / l.b.y, d.z / l.b.z}, g{q.x / l.b.x, q.y / l.b.y, q.z / l.b.z};
    const double k = Length(q), m = Length(g);
    return m > 1e-9 ? k * (k - 1) / m : -std::min({l.b.x, l.b.y, l.b.z});
  }
  const V3 ab = l.b - l.a;
  const double t = std::clamp(Dot(p - l.a, ab) / std::max(1e-12, Dot(ab, ab)), 0.0, 1.0);
  return Length(p - l.a - ab * t) - Mix(l.ra, l.rb, t);
}

double Shape::Lumps(V3 p) const {
  double d = 1e9;
  for (const Lump& l : lumps) {
    const double e = DistanceTo(l, p);
    if (l.out) { const double h = std::clamp(.5 - .5 * (d + e) / l.run, 0.0, 1.0); d = Mix(d, -e, h) + l.run * h * (1 - h); }
    else { const double h = std::clamp(.5 + .5 * (d - e) / l.run, 0.0, 1.0); d = d > 1e8 ? e : Mix(d, e, h) - l.run * h * (1 - h); }
  }
  return d;
}

double Shape::Plain(V3 p) const {
  double d = Lumps(p);
  if (also) { const double o = also(p), h = std::max(0.0, melt - std::abs(d - o)); d = std::min(d, o) - (melt > 0 ? h * h / (4 * melt) : 0); }
  return d;
}

Shape Shape::Around(V3 p, double r) const {
  Shape few = *this;
  few.lumps.clear();
  const double d = Plain(p);
  for (const Lump& l : lumps) {
    const double e = DistanceTo(l, p);
    if (l.out ? e < std::max(-d, 0.0) + 2 * r + l.run * 1.5 : e < std::max(d, 0.0) + 2 * r + l.run * 1.5) few.lumps.push_back(l);
  }
  if (few.lumps.empty()) return *this;
  return few;
}

double Shape::At(V3 p) const {
  double d = Plain(p);
  if (relief && std::abs(d) < .05) d -= relief(p);
  if (cut) d = cut(p, d);
  return d;
}

Hide::Pull PullOf(V3 p, const Skeleton& s, int side) {
  const auto Out = [side](int j) { return side != 0 && (j >= kArmL && j <= kFingerR) != (side == 1); };
  double away[kJoints];
  int near = side == 1 ? kArmL : 0;
  for (int j = 0; j < kHang; ++j) {
    const V3 ab = s.tip[static_cast<size_t>(j)] - s.at[static_cast<size_t>(j)];
    const double t = std::clamp(Dot(p - s.at[static_cast<size_t>(j)], ab) / std::max(1e-12, Dot(ab, ab)), 0.0, 1.0);
    // the trunk is thick: what lies on it is nearer to it than to the arm beside it
    const double thick = j == kChest ? .125 : j <= kSpine ? .10 : j == kHead ? .05 : j == kThighL || j == kThighR ? .035 : .015;
    away[j] = std::max(0.0, Length(p - s.at[static_cast<size_t>(j)] - ab * t) - thick);
    if (Out(j)) away[j] = 1e3;
    if (away[j] < away[near]) near = j;
  }
  // it follows the nearest bone and those joined to that
  double share[kJoints] = {};
  for (int j = 0; j < kHang; ++j) {
    const bool kin = j == near || Skeleton::Parent(j) == near || Skeleton::Parent(near) == j || (Skeleton::Parent(j) == Skeleton::Parent(near) && Skeleton::Parent(j) >= 0 && j != kJaw && near != kJaw);
    if (kin && !Out(j)) share[j] = std::exp(-(away[j] - away[near]) / .016);
  }
  Hide::Pull out{};
  double sum = 0;
  for (int k = 0; k < 4; ++k) {
    int best = 0;
    for (int j = 1; j < kHang; ++j) if (share[j] > share[best]) best = j;
    out.joint[k] = static_cast<uint8_t>(best);
    out.share[k] = static_cast<float>(share[best]);
    sum += share[best];
    share[best] = 0;
  }
  for (float& f : out.share) f = static_cast<float>(f / sum);
  return out;
}

void Push(Hide& h, V3 p, V3 n, double u, double v, V3 c, const Hide::Pull& pull, double a) {
  Buffer& b = h.rest;
  const double r = RepeatMetres(h.surface) * (h.surface == Surface::Cloth ? .16 : 1); // a finer weave than that of the levels' cloth
  for (double q : {p.x, p.y, p.z}) b.pos.push_back(static_cast<float>(q));
  for (double q : {n.x, n.y, n.z}) b.nrm.push_back(static_cast<float>(q));
  b.uv0.push_back(static_cast<float>(u / r)); b.uv0.push_back(static_cast<float>(v / r));
  b.uv1.push_back(static_cast<float>(u / kMacroRepeat)); b.uv1.push_back(static_cast<float>(v / kMacroRepeat));
  for (double q : {c.x, c.y, c.z, a}) b.col.push_back(static_cast<float>(std::clamp(q, 0.0, 1.0)));
  h.pulls.push_back(pull);
}

void Join(Hide& to, const Hide& more) {
  const uint32_t first = static_cast<uint32_t>(to.rest.Verts());
  const auto Add = [](std::vector<float>& a, const std::vector<float>& b) { a.insert(a.end(), b.begin(), b.end()); };
  Add(to.rest.pos, more.rest.pos);
  Add(to.rest.nrm, more.rest.nrm);
  Add(to.rest.uv0, more.rest.uv0);
  Add(to.rest.uv1, more.rest.uv1);
  Add(to.rest.col, more.rest.col);
  for (uint32_t i : more.rest.idx) to.rest.idx.push_back(first + i);
  to.pulls.insert(to.pulls.end(), more.pulls.begin(), more.pulls.end());
}

Hide Wrap(const Shape& s, const Skin& skin, V3 low, V3 high, const Skeleton& bones) {
  Hide out;
  out.surface = skin.surface;
  const double c = skin.cell;
  const int nx = static_cast<int>(std::ceil((high.x - low.x) / c)) + 1, ny = static_cast<int>(std::ceil((high.y - low.y) / c)) + 1, nz = static_cast<int>(std::ceil((high.z - low.z) / c)) + 1;
  const auto Id = [&](int i, int j, int k) { return static_cast<size_t>(k) * static_cast<size_t>(ny) * static_cast<size_t>(nx) + static_cast<size_t>(j) * static_cast<size_t>(nx) + static_cast<size_t>(i); };
  const auto Place = [&](int i, int j, int k) { return low + V3{i * c, j * c, k * c}; };
  std::vector<float> d(static_cast<size_t>(nx) * static_cast<size_t>(ny) * static_cast<size_t>(nz), 1.f);
  // block by block: one that lies well inside or outside needs no closer look
  constexpr int kBlock = 6;
  for (int k0 = 0; k0 < nz; k0 += kBlock) for (int j0 = 0; j0 < ny; j0 += kBlock) for (int i0 = 0; i0 < nx; i0 += kBlock) {
    const V3 middle = Place(i0, j0, k0) + V3{kBlock * c / 2, kBlock * c / 2, kBlock * c / 2};
    const double half = kBlock * c / 2, mid = s.Plain(middle), most = half * 1.75 * 1.6 + s.most + .006;
    bool close = std::abs(mid) < most || (s.cut && mid < .06);
    if (close && mid > 0 && s.clear && s.Lumps(middle) > std::max(most, .06)) close = s.clear(middle) < half * 1.75 + .06; // in the open air
    const Shape few = close ? s.Around(middle, half * 1.75 + .03) : Shape();
    for (int k = k0; k < std::min(nz, k0 + kBlock); ++k) for (int j = j0; j < std::min(ny, j0 + kBlock); ++j) for (int i = i0; i < std::min(nx, i0 + kBlock); ++i)
      d[Id(i, j, k)] = static_cast<float>(close ? few.At(Place(i, j, k)) : mid);
  }
  const auto Normal = [c](const Shape& of, V3 p) {
    const double e = std::max(.0016, c * .35);
    const V3 n = V3{of.At(p + V3{e, 0, 0}) - of.At(p - V3{e, 0, 0}), of.At(p + V3{0, e, 0}) - of.At(p - V3{0, e, 0}), of.At(p + V3{0, 0, e}) - of.At(p - V3{0, 0, e})};
    return Length(n) > 1e-12 ? Unit(n) : V3{0, 1, 0}; // deep inside there is no telling
  };
  // a net with one knot in every cell the surface goes through
  std::vector<int> knot(d.size(), -1);
  std::vector<V3> at, nrm, tint;
  std::vector<Hide::Pull> pulls;
  for (int k = 0; k + 1 < nz; ++k) for (int j = 0; j + 1 < ny; ++j) for (int i = 0; i + 1 < nx; ++i) {
    double v[8];
    int in = 0;
    for (int q = 0; q < 8; ++q) { v[q] = d[Id(i + (q & 1), j + ((q >> 1) & 1), k + ((q >> 2) & 1))]; in += v[q] < 0; }
    if (in == 0 || in == 8) continue;
    V3 sum;
    int n = 0;
    for (int a = 0; a < 8; ++a) for (int axis = 0; axis < 3; ++axis) {
      const int b = a | (1 << axis);
      if (b == a || (v[a] < 0) == (v[b] < 0)) continue;
      const double t = v[a] / (v[a] - v[b]);
      V3 q{static_cast<double>(a & 1), static_cast<double>((a >> 1) & 1), static_cast<double>((a >> 2) & 1)};
      q[axis] += t;
      sum = sum + q;
      ++n;
    }
    V3 p = Place(i, j, k) + sum * (c / n);
    const V3 from = p;
    const Shape few = s.Around(p, .075);
    for (int r = 0; r < 3; ++r) { const double e = few.At(p); if (std::abs(e) < 1e-5) break; p = p - Normal(few, p) * std::clamp(e, -c * .4, c * .4); }
    if (Length(p - from) > c * .8) p = from;
    knot[Id(i, j, k)] = static_cast<int>(at.size());
    at.push_back(p);
    nrm.push_back(Normal(few, p));
    // how much of the open air it sees, roughly: folds and hollows lie darker
    double shut = 0;
    for (double r : {.012, .03, .07}) shut += std::clamp((r - few.At(p + nrm.back() * r)) / r, 0.0, 1.0);
    tint.push_back(skin.colour(p, nrm.back()) * (1 - .20 * shut));
    pulls.push_back(PullOf(p, bones));
  }
  // the texture is laid on from the three sides; where the side changes, a knot stands twice
  std::vector<int> made(at.size() * 3, -1);
  const auto Corner = [&](int v, int side) {
    int& m = made[static_cast<size_t>(v) * 3 + static_cast<size_t>(side)];
    if (m < 0) {
      const V3 p = at[static_cast<size_t>(v)];
      m = static_cast<int>(out.rest.Verts());
      Push(out, p, nrm[static_cast<size_t>(v)], side == 0 ? p.z : p.x, side == 1 ? p.z : -p.y, tint[static_cast<size_t>(v)], pulls[static_cast<size_t>(v)]);
    }
    return static_cast<uint32_t>(m);
  };
  const auto Face = [&](int a, int b, int e) {
    const V3 way = Cross(at[static_cast<size_t>(b)] - at[static_cast<size_t>(a)], at[static_cast<size_t>(e)] - at[static_cast<size_t>(a)]);
    if (Length(way) < 1e-10) return;
    const V3 n = nrm[static_cast<size_t>(a)] + nrm[static_cast<size_t>(b)] + nrm[static_cast<size_t>(e)];
    const int side = std::abs(n.x) > std::abs(n.y) && std::abs(n.x) > std::abs(n.z) ? 0 : std::abs(n.y) > std::abs(n.z) ? 1 : 2;
    for (int v : {a, b, e}) out.rest.idx.push_back(Corner(v, side));
  };
  for (int k = 1; k + 1 < nz; ++k) for (int j = 1; j + 1 < ny; ++j) for (int i = 1; i + 1 < nx; ++i) {
    const bool in = d[Id(i, j, k)] < 0;
    for (int axis = 0; axis < 3; ++axis) {
      const int step[3] = {axis == 0, axis == 1, axis == 2};
      if (in == (d[Id(i + step[0], j + step[1], k + step[2])] < 0)) continue;
      const int u = (axis + 1) % 3, w = (axis + 2) % 3;
      int q[4], n = 0;
      for (int r = 0; r < 4; ++r) {
        int cell[3] = {i, j, k};
        if (r == 1 || r == 2) cell[u] -= 1;
        if (r >= 2) cell[w] -= 1;
        q[n] = knot[Id(cell[0], cell[1], cell[2])];
        if (q[n] >= 0) ++n;
      }
      if (n < 4) continue;
      if (!in) std::swap(q[1], q[3]);
      // along the shorter way across
      const auto Far = [&](int a, int b) { return Length(at[static_cast<size_t>(q[a])] - at[static_cast<size_t>(q[b])]); };
      if (Far(0, 2) <= Far(1, 3)) { Face(q[0], q[1], q[2]); Face(q[0], q[2], q[3]); } else { Face(q[0], q[1], q[3]); Face(q[1], q[2], q[3]); }
    }
  }
  return out;
}

void AddStrand(Hide& to, const Strand& s, const Skeleton& bones) {
  const size_t n = s.line.size();
  if (n < 2) return;
  const uint32_t first = static_cast<uint32_t>(to.rest.Verts());
  double gone = 0;
  for (size_t k = 0; k < n; ++k) {
    const V3 along = Unit(s.line[std::min(n - 1, k + 1)] - s.line[k ? k - 1 : 0]), side = Unit(Cross(along, s.out)), up = Unit(Cross(side, along));
    const double t = static_cast<double>(k) / static_cast<double>(n - 1), w = s.width * (1 - .75 * t * t);
    if (k) gone += Length(s.line[k] - s.line[k - 1]);
    Hide::Pull pull = PullOf(s.line[0], bones);
    if (s.hang > 0) {
      const float h = static_cast<float>(s.hang * Step01(.05, .75, t));
      pull = {{static_cast<uint8_t>(kHead), static_cast<uint8_t>(kHang), 0, 0}, {1 - h, h, 0, 0}};
    } else if (s.tied) {
      const float h = static_cast<float>(Step01(0, .5, t));
      size_t to2 = 0;
      for (size_t q = 1; q < 4; ++q) if (pull.share[q] < pull.share[to2]) to2 = q;
      for (size_t q = 0; q < 4; ++q) if (pull.joint[q] == kHead && pull.share[q] > 0) to2 = q;
      if (pull.joint[to2] != kHead) { pull.joint[to2] = static_cast<uint8_t>(kHead); pull.share[to2] = 0; }
      float sum = 0;
      for (float& f : pull.share) sum += f;
      for (float& f : pull.share) f *= (1 - h) / sum;
      pull.share[to2] += h;
    }
    // it takes the light as if it were a little round
    const V3 c = s.colour * (.86 + .16 * t);
    const double other = s.line[0].x * 7.3 + s.line[0].y * 3.1; // no two show the same hairs
    Push(to, s.line[k] - side * (w / 2), Unit(up - side * .20), gone, other, c, pull);
    Push(to, s.line[k] + side * (w / 2), Unit(up + side * .20), gone, other + w, c, pull);
  }
  for (size_t k = 0; k + 1 < n; ++k) {
    const uint32_t a = first + static_cast<uint32_t>(k) * 2, b = a + 1, c = a + 2, d = a + 3;
    for (uint32_t i : {a, b, c, b, d, c}) to.rest.idx.push_back(i);
  }
}

void Facing(Hide& h, uint32_t a, uint32_t b, uint32_t c) {
  const auto P = [&](uint32_t i) { return V3{h.rest.pos[i * 3], h.rest.pos[i * 3 + 1], h.rest.pos[i * 3 + 2]}; };
  const auto N = [&](uint32_t i) { return V3{h.rest.nrm[i * 3], h.rest.nrm[i * 3 + 1], h.rest.nrm[i * 3 + 2]}; };
  if (Dot(Cross(P(b) - P(a), P(c) - P(a)), N(a) + N(b) + N(c)) < 0) std::swap(b, c);
  if (Length(Cross(P(b) - P(a), P(c) - P(a))) < 1e-11) return;
  for (uint32_t i : {a, b, c}) h.rest.idx.push_back(i);
}

void AddSpike(Hide& to, V3 root, V3 tip, double r, V3 colour, int joint, V3 bend, int sides) {
  const V3 way = Unit(tip - root), side = Unit(Cross(way, std::abs(way.y) < .9 ? V3{0, 1, 0} : V3{1, 0, 0})), other = Cross(way, side);
  const uint32_t first = static_cast<uint32_t>(to.rest.Verts());
  constexpr int kRings = 5;
  const double far = Length(tip - root);
  for (int k = 0; k <= kRings; ++k) {
    const double t = static_cast<double>(k) / kRings, w = r * std::pow(1 - t, .75) + r * .04;
    const V3 mid = root + (tip - root) * t + bend * (4 * t * (1 - t));
    for (int s = 0; s < sides; ++s) {
      const double a = 6.283185307 * s / sides;
      const V3 n = side * std::cos(a) + other * std::sin(a);
      Push(to, mid + n * w, Unit(n + way * (r / far)), a * r, t * far, colour * (.55 + .45 * Step01(0, .5, t)), One(joint));
    }
  }
  for (uint32_t k = 0; k < kRings; ++k) for (uint32_t s = 0; s < static_cast<uint32_t>(sides); ++s) {
    const uint32_t a = first + k * static_cast<uint32_t>(sides) + s, b = first + k * static_cast<uint32_t>(sides) + (s + 1) % static_cast<uint32_t>(sides), c = a + static_cast<uint32_t>(sides), d = b + static_cast<uint32_t>(sides);
    Facing(to, a, b, c);
    Facing(to, b, d, c);
  }
}

void AddBall(Hide& to, V3 at, V3 radii, int joint, const std::function<V3(V3)>& colour, int fine) {
  const uint32_t first = static_cast<uint32_t>(to.rest.Verts()), across = static_cast<uint32_t>(fine) * 2;
  for (int j = 0; j <= fine; ++j) for (uint32_t i = 0; i <= across; ++i) {
    const double a = 3.14159265 * j / fine, b = 6.283185307 * i / across;
    const V3 w{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)};
    Push(to, at + V3{w.x * radii.x, w.y * radii.y, w.z * radii.z}, Unit(V3{w.x / radii.x, w.y / radii.y, w.z / radii.z}), b * radii.x, a * radii.x, colour(w), One(joint));
  }
  for (uint32_t j = 0; j < static_cast<uint32_t>(fine); ++j) for (uint32_t i = 0; i < across; ++i) {
    const uint32_t a = first + j * (across + 1) + i, b = a + 1, c = a + across + 1, d = c + 1;
    Facing(to, a, b, c);
    Facing(to, b, d, c);
  }
}

} // namespace flesh
} // namespace mesh
} // namespace yr
