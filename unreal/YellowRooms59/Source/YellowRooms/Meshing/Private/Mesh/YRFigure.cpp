#include "YRFigure.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <unordered_map>

namespace yr {
namespace mesh {
namespace figure {

using namespace flesh;
using drift::Cross;
using drift::Dot;
using drift::Length;
using drift::Unit;

namespace {
#include "YRFigureData.inl"
static_assert(kFigShapes == kKinds, "one name for each shape");
static_assert(kFigShareJoints == 20, "kPelvis to kFootR");

/** The turn that brings a to b by the shortest way. */
Turned Arc(V3 a, V3 b) {
  a = Unit(a);
  b = Unit(b);
  const V3 c = Cross(a, b);
  const double k = Dot(a, b);
  if (k < -.99999) return {{-1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
  const double h = 1 / (1 + k);
  const auto Row = [&](V3 v) { return v + Cross(c, v) + Cross(c, Cross(c, v)) * h; };
  return {Row({1, 0, 0}), Row({0, 1, 0}), Row({0, 0, 1})};
}
/** x across, y along the bone, z to the back: what a bone's own directions are. */
Turned Frame(V3 along, V3 back) {
  along = Unit(along);
  const V3 x = Unit(Cross(along, back));
  return {x, along, Cross(x, along)};
}
V3 Back(const Turned& t, V3 v) { return {Dot(t.x, v), Dot(t.y, v), Dot(t.z, v)}; }
} // namespace

Figure Mixed(const std::vector<Share>& of) {
  Figure f;
  f.spots.resize(kFigVerts);
  std::array<V3, kFigJoints> at;
  const auto Add = [&](int shape, double much) {
    const int16_t* d = kFigShape[shape];
    for (int v = 0; v < kFigVerts; ++v) f.spots[static_cast<size_t>(v)].p = f.spots[static_cast<size_t>(v)].p + V3{static_cast<double>(d[v]), static_cast<double>(d[v + kFigVerts]), static_cast<double>(d[v + 2 * kFigVerts])} * (much * kFigUnit);
    for (int j = 0; j < kFigJoints; ++j) { const int16_t* q = &kFigAt[shape][j * 3]; at[static_cast<size_t>(j)] = at[static_cast<size_t>(j)] + V3{static_cast<double>(q[0]), static_cast<double>(q[1]), static_cast<double>(q[2])} * (much * kFigUnit); }
  };
  Add(kMan, 1);
  for (int v = 0; v < kFigVerts; ++v) {
    Spot& s = f.spots[static_cast<size_t>(v)];
    s.home = s.p;
    for (int k = 0; k < 4; ++k) s.share[kFigJoint[v * 4 + k]] += static_cast<float>(kFigShare[v * 4 + k]) / 255.f;
    for (int k = 0; k < kTooth; ++k) s.part[static_cast<size_t>(k)] = static_cast<float>(kFigMask[v * kTooth + k]) / 255.f;
    s.part[kTooth] = v >= kFigSkin ? 1.f : 0.f;
  }
  for (const Share& s : of) { if (s.of != kMan) Add(s.of, s.much); f.blank |= s.of == kBlank && s.much > .5; }
  f.quads.resize(kFigQuads);
  for (int q = 0; q < kFigQuads; ++q) for (int k = 0; k < 4; ++k) f.quads[static_cast<size_t>(q)][static_cast<size_t>(k)] = kFigQuad[q * 4 + k];
  const auto J = [&](int j) { return at[static_cast<size_t>(j)]; };
  const auto Set = [&](int j, V3 a, V3 b) { f.at[static_cast<size_t>(j)] = a; f.tip[static_cast<size_t>(j)] = b; };
  Set(kPelvis, J(fPelvis), J(fSpine));
  Set(kSpine, J(fSpine), J(fChest));
  Set(kChest, J(fChest), J(fNeck));
  Set(kNeck, J(fNeck), J(fHead));
  Set(kHead, J(fHead), J(fTop));
  Set(kJaw, J(fJaw), J(fJawTip));
  for (int side = 0; side < 2; ++side) {
    const int a = side * 5, l = side * 4, ka = side * 4, kl = side * 3;
    Set(kArmL + ka, J(fArmL + a), J(fForeL + a));
    Set(kForeL + ka, J(fForeL + a), J(fHandL + a));
    Set(kHandL + ka, J(fHandL + a), J(fFingerL + a));
    Set(kFingerL + ka, J(fFingerL + a), J(fTipL + a));
    Set(kThighL + kl, J(fThighL + l), J(fShinL + l));
    Set(kShinL + kl, J(fShinL + l), J(fFootL + l));
    Set(kFootL + kl, J(fFootL + l), J(fToeL + l));
    f.eye[side] = J(fEyeL + side);
  }
  Set(kHang, J(fHead), J(fNeck));
  return f;
}

void Figure::Open(double angle) {
  const V3 c = at[kJaw];
  const auto Turn = [&](V3 p) { const V3 d = p - c; return c + V3{d.x, d.y * std::cos(angle) + d.z * std::sin(angle), -d.y * std::sin(angle) + d.z * std::cos(angle)}; };
  for (Spot& s : spots) if (s.share[kJaw] > 0) s.p = Blend(s.p, Turn(s.p), s.share[kJaw]);
  tip[kJaw] = Turn(tip[kJaw]);
}

void Figure::Move(const std::function<V3(const Spot&)>& to) { for (Spot& s : spots) s.p = to(s); }

Figure Figure::Cut(const std::function<bool(const Spot&)>& keep) const {
  Figure out;
  out.at = at;
  out.tip = tip;
  out.eye[0] = eye[0];
  out.eye[1] = eye[1];
  out.eyeball = eyeball;
  out.blank = blank;
  std::vector<int> now(spots.size(), -1);
  std::vector<char> in(spots.size());
  for (size_t v = 0; v < spots.size(); ++v) in[v] = keep(spots[v]);
  for (const std::array<int, 4>& q : quads) {
    if (!in[static_cast<size_t>(q[0])] || !in[static_cast<size_t>(q[1])] || !in[static_cast<size_t>(q[2])] || !in[static_cast<size_t>(q[3])]) continue;
    std::array<int, 4> n{};
    for (size_t k = 0; k < 4; ++k) {
      int& to = now[static_cast<size_t>(q[k])];
      if (to < 0) { to = static_cast<int>(out.spots.size()); out.spots.push_back(spots[static_cast<size_t>(q[k])]); }
      n[k] = to;
    }
    out.quads.push_back(n);
  }
  return out;
}

namespace {
void Take(Spot& to, const Spot& s, double w) {
  to.p = to.p + s.p * w;
  to.home = to.home + s.home * w;
  for (size_t k = 0; k < to.share.size(); ++k) to.share[k] += s.share[k] * static_cast<float>(w);
  for (size_t k = 0; k < to.part.size(); ++k) to.part[k] += s.part[k] * static_cast<float>(w);
}
} // namespace

Figure Figure::Finer() const {
  Figure out;
  out.at = at;
  out.tip = tip;
  out.eye[0] = eye[0];
  out.eye[1] = eye[1];
  out.eyeball = eyeball;
  out.blank = blank;
  const size_t nv = spots.size(), nq = quads.size();
  struct Edge { int a, b, faces[2], count; };
  std::vector<Edge> edges;
  std::vector<std::array<int, 4>> edgeOf(nq);
  std::unordered_map<uint64_t, int> known;
  known.reserve(nq * 3);
  for (size_t q = 0; q < nq; ++q) for (size_t k = 0; k < 4; ++k) {
    const int a = quads[q][k], b = quads[q][(k + 1) % 4];
    const uint64_t key = (static_cast<uint64_t>(std::min(a, b)) << 32) | static_cast<uint64_t>(std::max(a, b));
    const auto it = known.emplace(key, static_cast<int>(edges.size()));
    if (it.second) edges.push_back({a, b, {static_cast<int>(q), -1}, 1});
    else { Edge& e = edges[static_cast<size_t>(it.first->second)]; if (e.count < 2) e.faces[1] = static_cast<int>(q); ++e.count; }
    edgeOf[q][k] = it.first->second;
  }
  std::vector<Spot> middle(nq), line(edges.size()), corner(nv);
  for (size_t q = 0; q < nq; ++q) for (int v : quads[q]) Take(middle[q], spots[static_cast<size_t>(v)], .25);
  std::vector<int> faces(nv), rim(nv), spokes(nv);
  std::vector<V3> sumFace(nv), sumEdge(nv), sumRim(nv);
  for (size_t q = 0; q < nq; ++q) for (int v : quads[q]) { ++faces[static_cast<size_t>(v)]; sumFace[static_cast<size_t>(v)] = sumFace[static_cast<size_t>(v)] + middle[q].p; }
  for (size_t e = 0; e < edges.size(); ++e) {
    const Edge& g = edges[e];
    const Spot &a = spots[static_cast<size_t>(g.a)], &b = spots[static_cast<size_t>(g.b)];
    Take(line[e], a, .5);
    Take(line[e], b, .5);
    const V3 half = line[e].p;
    if (g.count == 2) line[e].p = (a.p + b.p + middle[static_cast<size_t>(g.faces[0])].p + middle[static_cast<size_t>(g.faces[1])].p) * .25;
    for (int v : {g.a, g.b}) {
      ++spokes[static_cast<size_t>(v)];
      sumEdge[static_cast<size_t>(v)] = sumEdge[static_cast<size_t>(v)] + half;
      if (g.count != 2) { ++rim[static_cast<size_t>(v)]; sumRim[static_cast<size_t>(v)] = sumRim[static_cast<size_t>(v)] + half; }
    }
  }
  for (size_t v = 0; v < nv; ++v) {
    corner[v] = spots[v];
    if (!faces[v]) continue;
    if (rim[v] == 2) corner[v].p = spots[v].p * .5 + sumRim[v] * .25;
    else if (!rim[v]) { const double n = faces[v]; corner[v].p = (sumFace[v] * (1 / n) + sumEdge[v] * (2.0 / spokes[v]) + spots[v].p * (n - 3)) * (1 / n); }
  }
  out.spots = std::move(corner);
  out.spots.insert(out.spots.end(), line.begin(), line.end());
  out.spots.insert(out.spots.end(), middle.begin(), middle.end());
  const int e0 = static_cast<int>(nv), m0 = e0 + static_cast<int>(edges.size());
  for (size_t q = 0; q < nq; ++q) for (size_t k = 0; k < 4; ++k) out.quads.push_back({quads[q][k], e0 + edgeOf[q][k], m0 + static_cast<int>(q), e0 + edgeOf[q][(k + 3) % 4]});
  return out;
}

std::vector<V3> Figure::Normals() const {
  std::vector<V3> n(spots.size());
  for (const std::array<int, 4>& q : quads) {
    const auto P = [&](size_t k) { return spots[static_cast<size_t>(q[k])].p; };
    const V3 c = Cross(P(2) - P(0), P(3) - P(1));
    for (int v : q) n[static_cast<size_t>(v)] = n[static_cast<size_t>(v)] + c;
  }
  for (V3& v : n) v = Length(v) > 1e-14 ? Unit(v) : V3{0, 1, 0};
  return n;
}

void Into(Figure& f, const Skeleton& s, const Fit& fit) {
  std::array<Turned, kJoints> own, goal;  // a bone's own directions before and after
  std::array<V3, kJoints> from = f.at, to = s.at, grow; // across, along, through
  const Turned same;
  for (int j = 0; j < kHang; ++j) {
    const size_t q = static_cast<size_t>(j);
    const V3 a = f.tip[q] - f.at[q], b = s.tip[q] - s.at[q];
    const double k = fit.thick[q];
    own[q] = goal[q] = same;
    grow[q] = {k, k, k};
    if (fit.level[q]) continue;
    const bool foot = j == kFootL || j == kFootR, left = (j >= kArmL && j <= kFingerL) || (j >= kThighL && j <= kFootL);
    if (Length(fit.palm[q]) > 0) {
      own[q] = Frame(a, foot ? V3{0, -1, 0} : V3{left ? 1. : -1., 0, 0});
      goal[q] = Frame(b, fit.palm[q]);
      grow[q] = {k, Length(b) / Length(a), k};
      continue;
    }
    if (foot) { // stands on its sole
      const double yaw = std::atan2(b.x, -b.z) - std::atan2(a.x, -a.z), c = std::cos(yaw), n = std::sin(yaw);
      goal[q] = {{c, 0, n}, {0, 1, 0}, {-n, 0, c}};
      grow[q] = {k, s.at[q].y / f.at[q].y, std::hypot(b.x, b.z) / std::hypot(a.x, a.z)};
      continue;
    }
    const Turned turn = Arc(a, b);
    own[q] = Frame(a, std::abs(Unit(a).z) < .9 ? V3{0, 0, 1} : V3{0, 1, 0});
    goal[q] = {turn * own[q].x, turn * own[q].y, turn * own[q].z};
    grow[q] = {k, Length(b) / Length(a), k};
  }
  // the hips go from between the legs' joints, so that the legs fit on
  {
    const V3 a = (f.at[kThighL] + f.at[kThighR]) * .5, b = (s.at[kThighL] + s.at[kThighR]) * .5, up = f.tip[kPelvis] - a, to_ = s.tip[kPelvis] - b;
    const Turned turn = Arc(up, to_);
    own[kPelvis] = Frame(up, {0, 0, 1});
    goal[kPelvis] = {turn * own[kPelvis].x, turn * own[kPelvis].y, turn * own[kPelvis].z};
    from[kPelvis] = a;
    to[kPelvis] = b;
    grow[kPelvis] = {Length(s.at[kThighL] - s.at[kThighR]) / Length(f.at[kThighL] - f.at[kThighR]), Length(to_) / Length(up), fit.thick[kPelvis]};
  }
  // the jaw goes with the head
  own[kJaw] = own[kHead];
  goal[kJaw] = goal[kHead];
  from[kJaw] = from[kHead];
  to[kJaw] = to[kHead];
  grow[kJaw] = grow[kHead];
  const auto Bring = [&](V3 p, size_t j) { const V3 d = Back(own[j], p - from[j]); return to[j] + goal[j] * V3{d.x * grow[j].x, d.y * grow[j].y, d.z * grow[j].z}; };
  for (Spot& v : f.spots) {
    V3 sum;
    double w = 0;
    for (size_t j = 0; j < kHang; ++j) if (v.share[j] > 0) { sum = sum + Bring(v.p, j) * static_cast<double>(v.share[j]); w += static_cast<double>(v.share[j]); }
    v.p = sum * (1 / w);
  }
  // where two parts meet that were drawn out differently, the skin evens out
  const auto Seam = [](const Spot& v) { float most = 0; for (int j : {kPelvis, kSpine, kChest, kArmL, kArmR, kForeL, kForeR, kThighL, kThighR, kShinL, kShinR}) most = std::max(most, v.share[static_cast<size_t>(j)]); return most > 0 ? std::clamp(8.0 * static_cast<double>(1 - most), 0.0, 1.0) : 0; };
  std::vector<double> loose;
  for (const Spot& v : f.spots) loose.push_back(v.part[kTooth] > 0 || v.share[kHead] + v.share[kJaw] + v.share[kHandL] + v.share[kHandR] + v.share[kFootL] + v.share[kFootR] > 0 ? 0 : Seam(v));
  for (size_t v = 0; v < f.spots.size(); ++v) { const V3 h = f.spots[v].home; if (h.z < -.05 && std::abs(std::abs(h.x) - .095) < .05 && std::abs(h.y - 1.285) < .05 && loose[v] < 1 && f.spots[v].share[kChest] + f.spots[v].share[kSpine] > .5f) loose[v] = 1; }
  if (f.blank) for (size_t v = 0; v < f.spots.size(); ++v) { const V3 h = f.spots[v].home; if (h.z < -.07 && h.y > 1.535 && h.y < 1.665 && std::abs(h.x) < .055) loose[v] = 1; } // what is left of a mouth, nose and eyes
  for (int round = 0; round < 24; ++round) {
    std::vector<V3> sum(f.spots.size());
    std::vector<int> count(f.spots.size());
    for (const std::array<int, 4>& q : f.quads) for (size_t e = 0; e < 4; ++e) {
      const size_t a = static_cast<size_t>(q[e]), b = static_cast<size_t>(q[(e + 1) % 4]);
      sum[a] = sum[a] + f.spots[b].p; sum[b] = sum[b] + f.spots[a].p;
      ++count[a]; ++count[b];
    }
    for (size_t v = 0; v < f.spots.size(); ++v) if (loose[v] > 0 && count[v]) f.spots[v].p = Blend(f.spots[v].p, sum[v] * (1.0 / count[v]), .6 * loose[v]);
  }
  for (V3& e : f.eye) e = Bring(e, kHead);
  f.eyeball *= fit.thick[kHead];
  const V3 jaw = Bring(f.at[kJaw], kHead), chin = Bring(f.tip[kJaw], kHead);
  f.at = s.at;
  f.tip = s.tip;
  f.at[kJaw] = jaw;
  f.tip[kJaw] = chin;
}

void Follow(Figure& f, const std::function<int(int)>& to) {
  for (Spot& s : f.spots) {
    std::array<float, kJoints> now{};
    for (int j = 0; j < kJoints; ++j) if (s.share[static_cast<size_t>(j)] > 0) now[static_cast<size_t>(to(j))] += s.share[static_cast<size_t>(j)];
    s.share = now;
  }
}

Bite BiteOf(const Figure& f) {
  Bite b;
  double wide = 0, back = -9, front = 9;
  for (const Spot& s : f.spots) if (s.part[kTooth] > .99f) { wide = std::max(wide, std::abs(s.home.x)); back = std::max(back, s.home.z); front = std::min(front, s.home.z); }
  const auto Edge = [&](bool up, double want) { // the tooth that stands there: what of it reaches farthest
    double best = 9;
    V3 at;
    for (const Spot& s : f.spots) if (s.part[kTooth] > .99f && (s.share[kHead] > .5f) == up) {
      const double turn = std::atan2(s.home.x / wide, (back - s.home.z) / (back - front)), score = std::abs(turn - want) * .06 + (up ? s.home.y : -s.home.y);
      if (score < best) { best = score; at = s.p; }
    }
    return at;
  };
  for (size_t k = 0; k < 14; ++k) { const double turn = (static_cast<double>(k) - 6.5) / 6.5 * 1.15; b.up[k] = Edge(true, turn); b.low[k] = Edge(false, turn); }
  b.middle = (b.up[6] + b.up[7] + b.low[6] + b.low[7]) * .25;
  return b;
}

std::function<double(V3)> Around(const Figure& f) {
  constexpr double kCell = .040, kNear = .016;
  // the places on the skin, those of a cell one after another, and the cells of a row too
  struct Skin { std::vector<V3> p, n; std::vector<int> first; int low[3], many[3]; std::vector<bool> in; };
  const auto In = [](double v) { return static_cast<int>(std::floor(v / kCell)); };
  auto skin = std::make_shared<Skin>();
  int high[3] = {-999, -999, -999};
  for (int& v : skin->low) v = 999;
  for (const Spot& s : f.spots) { const int c[3] = {In(s.p.x), In(s.p.y), In(s.p.z)}; for (int a = 0; a < 3; ++a) { skin->low[a] = std::min(skin->low[a], c[a]); high[a] = std::max(high[a], c[a]); } }
  for (int a = 0; a < 3; ++a) skin->many[a] = std::max(0, high[a] - skin->low[a] + 1);
  const size_t cells = static_cast<size_t>(skin->many[0]) * static_cast<size_t>(skin->many[1]) * static_cast<size_t>(skin->many[2]);
  std::vector<size_t> where;
  skin->first.assign(cells + 1, 0);
  for (const Spot& s : f.spots) {
    where.push_back(static_cast<size_t>(((In(s.p.z) - skin->low[2]) * skin->many[1] + In(s.p.y) - skin->low[1]) * skin->many[0] + In(s.p.x) - skin->low[0]));
    ++skin->first[where.back() + 1];
  }
  for (size_t c = 1; c < skin->first.size(); ++c) skin->first[c] += skin->first[c - 1];
  std::vector<int> next = skin->first;
  const std::vector<V3> normals = f.Normals();
  skin->p.resize(where.size());
  skin->n.resize(where.size());
  for (size_t v = 0; v < where.size(); ++v) { const size_t to = static_cast<size_t>(next[where[v]]++); skin->p[to] = f.spots[v].p; skin->n[to] = normals[v]; }
  // farther from the skin than that it is enough to know on which side one is
  std::vector<std::pair<V3, V3>> rough; // a place and a direction for each cell with skin in it
  for (size_t c = 0; c < cells; ++c) if (skin->first[c + 1] > skin->first[c]) {
    V3 at, out;
    for (int q = skin->first[c]; q < skin->first[c + 1]; ++q) { at = at + skin->p[static_cast<size_t>(q)]; out = out + skin->n[static_cast<size_t>(q)]; }
    rough.push_back({at * (1.0 / (skin->first[c + 1] - skin->first[c])), out});
  }
  for (int k = 0; k < skin->many[2]; ++k) for (int j = 0; j < skin->many[1]; ++j) for (int i = 0; i < skin->many[0]; ++i) {
    const V3 mid{(skin->low[0] + i + .5) * kCell, (skin->low[1] + j + .5) * kCell, (skin->low[2] + k + .5) * kCell};
    double nearest = 1e9;
    bool in = false;
    for (const std::pair<V3, V3>& r : rough) { const V3 d = mid - r.first; const double far = Dot(d, d); if (far < nearest) { nearest = far; in = Dot(d, r.second) < -.6 * std::sqrt(far) * Length(r.second); } } // beside an opening is not inside
    skin->in.push_back(in);
  }
  return [skin, In](V3 p) {
    const int i0 = In(p.x) - skin->low[0], j0 = In(p.y) - skin->low[1], k0 = In(p.z) - skin->low[2];
    const int from = std::max(0, i0 - 1), to = std::min(skin->many[0], i0 + 2);
    int row[9][2], rows = 0;
    if (from < to) for (int k = std::max(0, k0 - 1); k < std::min(skin->many[2], k0 + 2); ++k) for (int j = std::max(0, j0 - 1); j < std::min(skin->many[1], j0 + 2); ++j) {
      const size_t c = static_cast<size_t>((k * skin->many[1] + j) * skin->many[0]);
      const int a = skin->first[c + static_cast<size_t>(from)], b = skin->first[c + static_cast<size_t>(to)];
      if (a < b) { row[rows][0] = a; row[rows++][1] = b; }
    }
    double least = 9;
    for (int r = 0; r < rows; ++r) for (int q = row[r][0]; q < row[r][1]; ++q) { const V3 d = p - skin->p[static_cast<size_t>(q)]; least = std::min(least, Dot(d, d)); }
    if (least > .0016) {
      const bool known = i0 >= 0 && j0 >= 0 && k0 >= 0 && i0 < skin->many[0] && j0 < skin->many[1] && k0 < skin->many[2];
      return known && skin->in[static_cast<size_t>((k0 * skin->many[1] + j0) * skin->many[0] + i0)] ? -.05 : .05;
    }
    double sum = 0, all = 0;
    for (int r = 0; r < rows; ++r) for (int q = row[r][0]; q < row[r][1]; ++q) {
      const V3 d = p - skin->p[static_cast<size_t>(q)];
      const double w = std::exp(-(Dot(d, d) - least) / (kNear * kNear));
      sum += w * Dot(d, skin->n[static_cast<size_t>(q)]);
      all += w;
    }
    return std::clamp(sum / all, -.05, .05);
  };
}

std::function<double(V3)> Clear(const Figure& f) {
  constexpr double kCell = .08;
  struct Heap { V3 middle; double reach = 0; std::vector<V3> of; };
  std::map<std::array<int, 3>, Heap> sorted;
  for (const Spot& s : f.spots) sorted[{static_cast<int>(std::floor(s.p.x / kCell)), static_cast<int>(std::floor(s.p.y / kCell)), static_cast<int>(std::floor(s.p.z / kCell))}].of.push_back(s.p);
  auto heaps = std::make_shared<std::vector<Heap>>();
  for (auto& [cell, heap] : sorted) {
    for (V3 p : heap.of) heap.middle = heap.middle + p * (1.0 / static_cast<double>(heap.of.size()));
    for (V3 p : heap.of) heap.reach = std::max(heap.reach, Length(p - heap.middle));
    heaps->push_back(std::move(heap));
  }
  return [heaps](V3 p) {
    double near = 1e9;
    for (const Heap& h : *heaps) near = std::min(near, Length(p - h.middle) + h.reach);
    for (const Heap& h : *heaps) if (Length(p - h.middle) - h.reach < near) for (V3 q : h.of) near = std::min(near, Length(p - q));
    return near;
  };
}

Figure Limb(const Figure& whole, bool arm, bool left, V3 root, V3 knee, V3 wrist, V3 tip, V3 palm, double thick) {
  const int j0 = arm ? (left ? kArmL : kArmR) : (left ? kThighL : kThighR), n = arm ? 4 : 3;
  Figure f = whole.Cut([&](const Spot& s) { float w = 0; for (int k = 0; k < n; ++k) w += s.share[static_cast<size_t>(j0 + k)]; return w > .5f; });
  const auto Q = [](int j) { return static_cast<size_t>(j); };
  std::array<V3, 5> a{}, b{};
  std::array<Turned, 4> own, turn;
  a = {f.at[Q(j0)], f.at[Q(j0 + 1)], f.at[Q(j0 + 2)], arm ? f.at[Q(j0 + 3)] : f.tip[Q(j0 + 2)], f.tip[Q(j0 + n - 1)]};
  b = {root, knee, wrist, arm ? Blend(wrist, tip, Length(a[3] - a[2]) / (Length(a[3] - a[2]) + Length(a[4] - a[3]))) : tip, tip};
  // the inside of a hand looks at the thigh; a sole looks down
  const V3 in = arm ? V3{left ? 1. : -1., 0, 0} : V3{0, -1, 0};
  const V3 bend = Unit(Cross(knee - root, wrist - knee)), was = arm ? V3{1, 0, 0} : V3{-1, 0, 0}; // an elbow bends forward, a knee back
  for (int k = 0; k < n; ++k) {
    const size_t q = Q(k);
    const bool end = k >= 2;
    own[q] = end ? Frame(a[q + 1] - a[q], in) : Frame(a[q + 1] - a[q], Cross(a[q + 1] - a[q], was));
    turn[q] = end ? Frame(b[q + 1] - b[q], palm) : Frame(b[q + 1] - b[q], Cross(b[q + 1] - b[q], bend));
  }
  for (Spot& v : f.spots) {
    V3 sum;
    double w = 0;
    for (int k = 0; k < n; ++k) {
      const double share = v.share[Q(j0 + k)];
      if (share <= 0) continue;
      const V3 d = Back(own[Q(k)], v.p - a[Q(k)]);
      const double along = Length(b[Q(k) + 1] - b[Q(k)]) / Length(a[Q(k) + 1] - a[Q(k)]);
      sum = sum + (b[Q(k)] + turn[Q(k)] * V3{d.x * thick, d.y * along, d.z * thick}) * share;
      w += share;
    }
    v.p = sum * (1 / w);
  }
  return f;
}

Hide Covered(Figure f, const Cover& c) {
  std::vector<V3> n = f.Normals();
  if (c.relief) {
    for (size_t v = 0; v < f.spots.size(); ++v) f.spots[v].p = f.spots[v].p + n[v] * c.relief(f.spots[v]);
    n = f.Normals();
  }
  if (f.blank) for (int r = 0; r < 24; ++r) { // where a mouth and nostrils were, much lies in little room: one even skin
    std::vector<V3> sum(n.size());
    std::vector<double> most(n.size());
    for (const std::array<int, 4>& q : f.quads) {
      const V3 all = n[static_cast<size_t>(q[0])] + n[static_cast<size_t>(q[1])] + n[static_cast<size_t>(q[2])] + n[static_cast<size_t>(q[3])];
      const double wide = Length(f.spots[static_cast<size_t>(q[0])].p - f.spots[static_cast<size_t>(q[2])].p);
      for (int v : q) { sum[static_cast<size_t>(v)] = sum[static_cast<size_t>(v)] + all; most[static_cast<size_t>(v)] = std::max(most[static_cast<size_t>(v)], wide); }
    }
    for (size_t v = 0; v < n.size(); ++v) if (most[v] < .0032 && f.spots[v].home.z < -.05 && f.spots[v].home.y > 1.5 && Length(sum[v]) > 1e-9) n[v] = Unit(sum[v]);
  }
  // folds and hollows see less of the air
  std::vector<V3> round(f.spots.size());
  std::vector<double> many(f.spots.size()), reach(f.spots.size());
  for (const std::array<int, 4>& q : f.quads) for (size_t k = 0; k < 4; ++k) for (size_t o : {(k + 1) % 4, (k + 3) % 4}) {
    const size_t a = static_cast<size_t>(q[k]), b = static_cast<size_t>(q[o]);
    round[a] = round[a] + f.spots[b].p;
    reach[a] += Length(f.spots[b].p - f.spots[a].p);
    ++many[a];
  }
  std::vector<double> hollow(f.spots.size());
  for (size_t v = 0; v < hollow.size(); ++v) if (many[v] > 0) hollow[v] = Dot(round[v] * (1 / many[v]) - f.spots[v].p, n[v]) / std::max(1e-6, reach[v] / many[v]);
  for (int r = 0; r < 3; ++r) { // spread a little
    std::vector<double> sum(hollow.size());
    for (const std::array<int, 4>& q : f.quads) { double m = 0; for (int v : q) m += hollow[static_cast<size_t>(v)] * .25; for (int v : q) sum[static_cast<size_t>(v)] += m; }
    for (size_t v = 0; v < sum.size(); ++v) if (many[v] > 0) hollow[v] = .4 * hollow[v] + .6 * sum[v] / (many[v] / 2);
  }
  Hide out;
  out.surface = c.surface;
  std::vector<V3> tint(f.spots.size());
  std::vector<Hide::Pull> pulls(f.spots.size());
  for (size_t v = 0; v < f.spots.size(); ++v) {
    const Spot& s = f.spots[v];
    tint[v] = c.colour(s, n[v]) * (1 - .55 * std::clamp(hollow[v] * 1.6, -.12, 1.0)) * (1 - .6 * static_cast<double>(s.part[kInside]));
    tint[v] = {std::clamp(tint[v].x, 0.0, 1.0), std::clamp(tint[v].y, 0.0, 1.0), std::clamp(tint[v].z, 0.0, 1.0)};
    std::array<float, kJoints> w = s.share;
    float sum = 0;
    for (size_t k = 0; k < 4; ++k) {
      size_t best = 0;
      for (size_t j = 1; j < w.size(); ++j) if (w[j] > w[best]) best = j;
      pulls[v].joint[k] = static_cast<uint8_t>(best);
      pulls[v].share[k] = w[best];
      sum += w[best];
      w[best] = 0;
    }
    for (float& x : pulls[v].share) x /= sum;
  }
  std::vector<int> made(f.spots.size() * 3, -1);
  const auto Corner = [&](int v, int side) {
    int& m = made[static_cast<size_t>(v) * 3 + static_cast<size_t>(side)];
    if (m < 0) {
      const V3 p = f.spots[static_cast<size_t>(v)].home;
      m = static_cast<int>(out.rest.Verts());
      Push(out, f.spots[static_cast<size_t>(v)].p, n[static_cast<size_t>(v)], side == 0 ? p.z : p.x, side == 1 ? p.z : -p.y, tint[static_cast<size_t>(v)], pulls[static_cast<size_t>(v)]);
    }
    return static_cast<uint32_t>(m);
  };
  for (const std::array<int, 4>& q : f.quads) {
    const auto H = [&](size_t k) { return f.spots[static_cast<size_t>(q[k])].home; };
    const auto P = [&](size_t k) { return f.spots[static_cast<size_t>(q[k])].p; };
    const V3 g = Cross(H(2) - H(0), H(3) - H(1));
    const int side = std::abs(g.x) > std::abs(g.y) && std::abs(g.x) > std::abs(g.z) ? 0 : std::abs(g.y) > std::abs(g.z) ? 1 : 2;
    const auto Three = [&](size_t a, size_t b, size_t d) {
      if (Length(Cross(P(b) - P(a), P(d) - P(a))) < 1e-11) return;
      out.rest.idx.push_back(Corner(q[a], side));
      out.rest.idx.push_back(Corner(q[b], side));
      out.rest.idx.push_back(Corner(q[d], side));
    };
    if (Length(P(0) - P(2)) <= Length(P(1) - P(3))) { Three(0, 1, 2); Three(0, 2, 3); } else { Three(0, 1, 3); Three(1, 2, 3); }
  }
  return out;
}

namespace {
constexpr int kAround = 96, kUpDown = 48;
void Way(V3 d, double& a, double& b) { a = (std::atan2(d.z, d.x) / 6.283185307 + .5) * kAround; b = std::acos(std::clamp(d.y, -1.0, 1.0)) / 3.14159265 * (kUpDown - 1); }
} // namespace

double Crown::At(V3 p) const {
  const V3 d = p - middle;
  const double r = Length(d);
  double a, b;
  Way(d * (1 / std::max(1e-9, r)), a, b);
  const int i = static_cast<int>(a), j = std::min(kUpDown - 2, static_cast<int>(b));
  const auto F = [&](int x, int y) { return static_cast<double>(far[static_cast<size_t>(y * kAround + (x % kAround))]); };
  return r - Mix(Mix(F(i, j), F(i + 1, j), a - i), Mix(F(i, j + 1), F(i + 1, j + 1), a - i), b - j);
}

Crown CrownOf(const Figure& f) {
  Crown c;
  c.middle = (f.eye[0] + f.eye[1]) * .5 + V3{0, .028, .085};
  const double most = .19;
  for (const std::array<int, 4>& q : f.quads) {
    const Spot* s[4];
    for (size_t k = 0; k < 4; ++k) s[k] = &f.spots[static_cast<size_t>(q[k])];
    if (s[0]->part[kEars] + s[1]->part[kEars] > .2f || s[0]->share[kHead] + s[0]->share[kJaw] + s[0]->share[kNeck] < .5f) continue;
    for (int u = 0; u <= 6; ++u) for (int v = 0; v <= 6; ++v) {
      const double x = u / 6.0, y = v / 6.0;
      const V3 p = Blend(Blend(s[0]->p, s[1]->p, x), Blend(s[3]->p, s[2]->p, x), y), d = p - c.middle;
      const double r = Length(d);
      if (r > most) continue;
      double a, b;
      Way(d * (1 / r), a, b);
      float& to = c.far[static_cast<size_t>(static_cast<int>(b + .5) * kAround + static_cast<int>(a + .5) % kAround)];
      to = std::max(to, static_cast<float>(r));
    }
  }
  for (int round = 0; round < 60; ++round) { // fill what was not met with
    const auto was = c.far;
    bool open = false;
    for (int j = 0; j < kUpDown; ++j) for (int i = 0; i < kAround; ++i) {
      float& to = c.far[static_cast<size_t>(j * kAround + i)];
      if (to > 0) continue;
      float sum = 0;
      int n = 0;
      for (int y = std::max(0, j - 1); y <= std::min(kUpDown - 1, j + 1); ++y) for (int x : {i + kAround - 1, i, i + 1}) { const float w = was[static_cast<size_t>(y * kAround + x % kAround)]; if (w > 0) { sum += w; ++n; } }
      if (n) to = sum / static_cast<float>(n); else open = true;
    }
    if (!open) break;
  }
  return c;
}

bool Front(const Figure& f, double x, double y, V3& p, V3& n) {
  bool found = false;
  for (const std::array<int, 4>& q : f.quads) for (int half = 0; half < 2; ++half) {
    const V3 a = f.spots[static_cast<size_t>(q[0])].p, b = f.spots[static_cast<size_t>(q[half ? 2 : 1])].p, c = f.spots[static_cast<size_t>(q[half ? 3 : 2])].p;
    if (std::min({a.x, b.x, c.x}) > x || std::max({a.x, b.x, c.x}) < x || std::min({a.y, b.y, c.y}) > y || std::max({a.y, b.y, c.y}) < y) continue;
    const double area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::abs(area) < 1e-14) continue;
    const double u = ((x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y)) / area, v = ((b.x - a.x) * (y - a.y) - (x - a.x) * (b.y - a.y)) / area;
    if (u < 0 || v < 0 || u + v > 1) continue;
    const V3 at = a + (b - a) * u + (c - a) * v;
    if (found && at.z >= p.z) continue;
    p = at;
    n = Unit(Cross(b - a, c - a));
    found = true;
  }
  return found;
}

} // namespace figure
} // namespace mesh
} // namespace yr
