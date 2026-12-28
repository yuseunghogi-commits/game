#include "YRPlanMeshParts.h"

#include <array>

namespace yr {
namespace mesh {
namespace parts {

using plan::P2;
using plan::Poly;

void Across(V3 d, V3& a, V3& b, double spin) {
  a = std::abs(d.y) > 0.9 ? V3{std::cos(spin), 0, std::sin(spin)} : Norm(Cross(d, V3{0, 1, 0}));
  b = Cross(a, d);
}
void Tube(Writer& w, V3 a, V3 b, double r0, double r1, int sides, double along, double spin) {
  sides = RoundEnough(std::max(r0, r1), sides);
  const V3 d = Norm(Sub(b, a));
  const double l = std::sqrt(Dot(Sub(b, a), Sub(b, a)));
  if (l < 1e-6) return;
  V3 p, q;
  Across(d, p, q, spin);
  const double lean = (r0 - r1) / l, span = 2 * kPi * std::max(r0, r1) / sides;
  for (int end = 0; end < 2; ++end) for (int k = 0; k <= sides; ++k) {
    const double t = 2 * kPi * k / sides + kPi / sides;
    const V3 o = Add({p.x * std::cos(t), p.y * std::cos(t), p.z * std::cos(t)}, q, std::sin(t));
    w.Push(Add(end ? b : a, o, end ? r1 : r0), Norm(Add(o, d, lean)), (end ? l : 0) + along, k * span);
  }
  w.Net(static_cast<size_t>(sides) + 1, 2);
}
void Winding(Writer& w, const std::vector<V3>& way, const std::vector<double>& r, int sides) {
  const size_t n = way.size();
  if (n < 2) return;
  const double most = *std::max_element(r.begin(), r.end());
  sides = RoundEnough(most, sides);
  std::vector<double> at{0};
  for (size_t k = 1; k < n; ++k) { const V3 d = Sub(way[k], way[k - 1]); at.push_back(at.back() + std::sqrt(Dot(d, d))); }
  V3 p, q;
  for (size_t k = 0; k < n; ++k) {
    const V3 in = Norm(Sub(way[k], way[k ? k - 1 : 0])), on = Norm(Sub(way[std::min(n - 1, k + 1)], way[k])), d = Norm(Add(in, on));
    // each ring stands as the last one did, turned no more than the way is
    if (k) p = Norm(Sub(p, Add({0, 0, 0}, d, Dot(p, d)))), q = Cross(p, d);
    else Across(d, p, q);
    const size_t i = k ? k - 1 : 0, j = std::min(n - 1, k + 1);
    const double lean = (r[i] - r[j]) / std::max(1e-9, at[j] - at[i]);
    for (int s = 0; s <= sides; ++s) {
      const double t = 2 * kPi * s / sides;
      const V3 o = Add({p.x * std::cos(t), p.y * std::cos(t), p.z * std::cos(t)}, q, std::sin(t));
      w.Push(Add(way[k], o, r[k]), r[k] > 0 ? Norm(Add(o, d, lean)) : Add({0, 0, 0}, d, k ? 1 : -1), at[k], most * t);
    }
  }
  w.Net(static_cast<size_t>(sides) + 1, n);
}
void Disc(Writer& w, V3 m, V3 n, double r, int sides, double spin) {
  sides = RoundEnough(r, sides);
  V3 p, q;
  Across(n, p, q, spin);
  const auto At = [&](int k) { const double t = 2 * kPi * k / sides + kPi / sides; return Add(Add(m, p, r * std::cos(t)), q, r * std::sin(t)); };
  for (int k = 1; k + 1 < sides; k += 2) {
    const V3 c[4] = {At(0), At(k), At(k + 1), At(std::min(k + 2, sides - 1))};
    for (const V3& v : c) w.Push(v, n, Dot(Sub(v, m), p), Dot(Sub(v, m), q));
    w.Close(c[0], c[1], c[2], n);
  }
}
void Ball(Writer& w, V3 m, double r, int around, int up, double spin) {
  around = RoundEnough(r, around);
  up = std::max(up, around / 2);
  const auto Dir = [&](int i, int j) { const double t = 2 * kPi * i / around + spin, e = kPi * j / up - kPi / 2; return V3{std::cos(e) * std::cos(t), std::sin(e), std::cos(e) * std::sin(t)}; };
  for (int j = 0; j <= up; ++j) for (int i = 0; i <= around; ++i) { const V3 n = Dir(i, j); w.Push(Add(m, n, r), n, i * r, j * r); }
  w.Net(static_cast<size_t>(around) + 1, static_cast<size_t>(up) + 1);
}
void Into(Piece& to, const Piece& from, const Base& b) {
  for (size_t s = 0; s < from.surf.size(); ++s) {
    const Buffer& f = from.surf[s];
    if (f.Empty()) continue;
    Buffer& t = to.surf[s];
    const size_t first = t.Verts(), more = f.Verts();
    t.pos.resize((first + more) * 3);
    t.nrm.resize((first + more) * 3);
    for (size_t k = 0; k < more; ++k) {
      const V3 p = b.At(f.pos[k * 3], f.pos[k * 3 + 1], f.pos[k * 3 + 2]), n = b.Dir(f.nrm[k * 3], f.nrm[k * 3 + 1], f.nrm[k * 3 + 2]);
      float *at = &t.pos[(first + k) * 3], *way = &t.nrm[(first + k) * 3];
      at[0] = static_cast<float>(p.x); at[1] = static_cast<float>(p.y); at[2] = static_cast<float>(p.z);
      way[0] = static_cast<float>(n.x); way[1] = static_cast<float>(n.y); way[2] = static_cast<float>(n.z);
    }
    t.uv0.insert(t.uv0.end(), f.uv0.begin(), f.uv0.end());
    t.uv1.insert(t.uv1.end(), f.uv1.begin(), f.uv1.end());
    t.col.insert(t.col.end(), f.col.begin(), f.col.end());
    const size_t was = t.idx.size();
    t.idx.resize(was + f.idx.size());
    for (size_t k = 0; k < f.idx.size(); ++k) t.idx[was + k] = f.idx[k] + static_cast<uint32_t>(first);
  }
}
Base Standing(double x, double z, double turn, double off) {
  Base b;
  b.o = {x, 0, z};
  b.x = {std::cos(turn), 0, std::sin(turn)};
  b.z = {-std::sin(turn), 0, std::cos(turn)};
  b.off = off;
  return b;
}
Base Hanging(P2 at, double y, P2 n, double off) {
  Base b;
  b.o = {at.x, y, at.z};
  b.x = {n.z, 0, -n.x};
  b.z = {n.x, 0, n.z};
  b.off = off;
  return b;
}

void Bar(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, bool up, int hidden) {
  const float one[4] = {1, 1, 1, 1};
  const auto face = [&](V3 p0, V3 p1, V3 p2, V3 p3, V3 n, double a0, double c0, double a1, double c1) { // a along x (or z), c up
    const V3 p[4] = {b.At(p0.x, p0.y, p0.z), b.At(p1.x, p1.y, p1.z), b.At(p2.x, p2.y, p2.z), b.At(p3.x, p3.y, p3.z)};
    const double o = b.off, q = b.off * 1.7;
    if (up) Face(w, p, b.Dir(n.x, n.y, n.z), {c0 + o, a0 + q, c0 + o, a1 + q, c1 + o, a1 + q, c1 + o, a0 + q}, one);
    else Face(w, p, b.Dir(n.x, n.y, n.z), {a0 + o, q - c0, a1 + o, q - c0, a1 + o, q - c1, a0 + o, q - c1}, one);
  };
  if (!(hidden & 1)) face({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {-1, 0, 0}, z0, y0, z1, y1);
  if (!(hidden & 2)) face({x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, {1, 0, 0}, z0, y0, z1, y1);
  if (!(hidden & 4)) face({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {0, -1, 0}, x0, z0, x1, z1);
  if (!(hidden & 8)) face({x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, {0, 1, 0}, x0, z0, x1, z1);
  if (!(hidden & 16)) face({x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {0, 0, -1}, x0, y0, x1, y1);
  if (!(hidden & 32)) face({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {0, 0, 1}, x0, y0, x1, y1);
}

void Glazing(Piece& p, const Base& b, double x0, double y0, double x1, double y1, double z, bool back) {
  if (x1 - x0 < .01 || y1 - y0 < .01) return;
  Writer w = W(p, Surface::Glass);
  Bar(w, b, x0, y0, z + .003, x1, y1, z + .003, false, 63 & ~32);
  if (back) Bar(w, b, x0, y0, z - .003, x1, y1, z - .003, false, 63 & ~16);
}

void Soft(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r) {
  r = std::max(1e-4, std::min(r, std::min((x1 - x0) / 2, std::min((z1 - z0) / 2, y1 - y0))));
  int cuts = 1; // as many as it takes to look round
  while (cuts < 9 && r * (1 - std::cos(kPi / (4 * cuts))) > .0009) ++cuts;
  // one net round its sides and over its edges, up to the flat of its top
  const auto put = [&](V3 p, V3 n, double u, double v) { w.Push(b.At(p.x, p.y, p.z), b.Dir(n.x, n.y, n.z), u + b.off, v + b.off); };
  const double cx[4] = {x1 - r, x0 + r, x0 + r, x1 - r}, cz[4] = {z1 - r, z1 - r, z0 + r, z0 + r}, t = y1 - r;
  for (int j = -1; j <= cuts; ++j) {
    const double up = j < 0 ? 0 : kPi / 2 * j / cuts, out = j == cuts ? 0 : std::cos(up), y = j < 0 ? y0 : t + r * std::sin(up);
    double along = 0;
    for (int c = 0; c <= 4; ++c)
      for (int i = 0; i <= cuts; ++i) {
        if (c == 4 && i) break;
        const double turn = kPi / 2 * (c % 4 + static_cast<double>(i) / cuts), nx = std::cos(turn), nz = std::sin(turn);
        if (i) along += r * kPi / 2 / cuts;
        else if (c) along += c % 2 ? x1 - x0 - 2 * r : z1 - z0 - 2 * r;
        put({cx[c % 4] + r * out * nx, y, cz[c % 4] + r * out * nz}, {nx * out, std::sin(up), nz * out}, along, j < 0 ? -y0 : -t - r * up);
      }
  }
  w.Net(static_cast<size_t>(4 * (cuts + 1) + 1), static_cast<size_t>(cuts + 2));
  for (int c = 0; c < 4; ++c) put({cx[c], y1, cz[c]}, {0, 1, 0}, cx[c], cz[c]);
  w.Close(b.At(cx[0], y1, cz[0]), b.At(cx[1], y1, cz[1]), b.At(cx[2], y1, cz[2]), b.Dir(0, 1, 0));
}

void Puffed(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r, double crown, bool cord) {
  const double h[3] = {(x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2}, mid[3] = {(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2};
  r = std::max(1e-3, std::min(r, .98 * std::min(h[0], std::min(h[1], h[2]))));
  const int kBend = r > .03 ? 3 : 2, kFlat = crown > .02 ? 5 : 3; // steps over half an edge, and across what lies between
  // where the lines of a face run, from its middle: close together over the edges, at even angles
  const auto Lines = [&](int axis) {
    std::vector<double> at;
    const double in = h[axis] - r;
    for (int k = kBend; k > 0; --k) at.push_back(-in - r * std::tan(kPi / 4 * k / kBend));
    for (int k = 0; k <= kFlat; ++k) at.push_back(in * (2.0 * k / kFlat - 1));
    for (int k = 1; k <= kBend; ++k) at.push_back(in + r * std::tan(kPi / 4 * k / kBend));
    return at;
  };
  for (int face = 0; face < 5; ++face) { // up, then round its sides
    const int n = face == 0 ? 1 : face < 3 ? 0 : 2, s = n == 0 ? 2 : 0, t = n == 1 ? 2 : 1;
    const double way = face == 2 || face == 4 ? -1 : 1, swell = face ? crown * .3 : crown;
    const std::vector<double> ls = Lines(s), lt = Lines(t);
    for (double q : lt) for (double o : ls) {
      double c[3], in[3], d[3];
      c[n] = way * h[n]; c[s] = o; c[t] = q;
      double l = 0;
      for (int k = 0; k < 3; ++k) { in[k] = std::clamp(c[k], -(h[k] - r), h[k] - r); d[k] = c[k] - in[k]; l += d[k] * d[k]; }
      l = std::sqrt(l);
      for (int k = 0; k < 3; ++k) d[k] /= l;
      const double a = o / h[s], e = q / h[t], fa = 1 - a * a, fe = 1 - e * e;
      double at[3];
      for (int k = 0; k < 3; ++k) at[k] = mid[k] + in[k] + r * d[k];
      at[n] += way * swell * fa * fe;
      const double up = std::abs(d[n]);
      d[s] += up * swell * 2 * a / h[s] * fe;
      d[t] += up * swell * 2 * e / h[t] * fa;
      const V3 m = Norm(b.Dir(d[0], d[1], d[2]));
      w.Push(b.At(at[0], at[1], at[2]), m, (n == 0 ? at[2] : at[0]) + b.off, (n == 1 ? at[2] : -at[1]) + b.off);
    }
    w.Net(ls.size(), lt.size());
  }
  if (!cord) return;
  std::vector<V3> path; // along the middle of the edge
  const double lie = r * (1 - std::sqrt(.5)) - .002, y = y1 - lie, u = h[0] - lie, v = h[2] - lie, bend = r * .9;
  for (int c = 0; c < 4; ++c) for (int k = 0; k <= 3; ++k) {
    const double turn = kPi / 2 * (c + k / 3.0), cx = (c == 0 || c == 3 ? 1 : -1) * (u - bend), cz = (c < 2 ? 1 : -1) * (v - bend);
    path.push_back(b.At(mid[0] + cx + bend * std::cos(turn), y, mid[2] + cz + bend * std::sin(turn)));
  }
  path.push_back(path.front());
  Winding(w, path, std::vector<double>(path.size(), .0055), 6);
}

void Shaped(Writer& w, const Base& b, double x0, double x1, const std::vector<P2>& cut) {
  const size_t n = cut.size();
  const auto Dim = [](double y) { return y < .06 ? .72f : 1.f; }; // it stands in its own shade
  for (double s : {-1.0, 1.0}) {
    double along = 0;
    for (size_t k = 0; k < n; ++k) {
      const P2 way = cut[k + 1 < n ? k + 1 : k] - cut[k ? k - 1 : k];
      const V3 m = Norm(b.Dir(0, -way.x, s * way.z));
      if (k) along += plan::Length(cut[k] - cut[k - 1]);
      for (double x : {x0, x1}) w.Push(b.At(x, cut[k].z, s * cut[k].x), m, x + b.off, -along + b.off, Dim(cut[k].z));
    }
    w.Net(2, n);
  }
  for (double x : {x0, x1}) {
    const V3 m = b.Dir(x == x0 ? -1 : 1, 0, 0);
    for (size_t k = 0; k < n; ++k) for (double s : {-1.0, 1.0}) w.Push(b.At(x, cut[k].z, s * cut[k].x), m, s * cut[k].x + b.off, -cut[k].z + b.off, Dim(cut[k].z));
    w.Net(2, n);
  }
}

void Spread(Writer& w, const Base& b, double half, double y0, double y1, double z0, double z1, uint32_t look) {
  constexpr int kHang = 3, kTurn = 3, kTop = 9; // steps down a side, over its edge, and across the top
  constexpr double kRound = .045;
  const auto Luck = [&](int k) { return Hash01(look % 9973u, k, 151); };
  const auto Lumps = [&](double x, double z, double fine) { return std::sin(fine * (3.1 * x + 2.3 * z) + 6 * Luck(1)) * std::sin(fine * (1.7 * x - 3.7 * z) + 6 * Luck(2)); };
  const int rows = std::max(4, static_cast<int>(std::ceil((z1 - z0) / .075)) + 1);
  std::vector<V3> at;
  for (int j = 0; j < rows; ++j) {
    const double z = z0 + (z1 - z0) * j / (rows - 1), lip = j == 0 || j == rows - 1 ? .010 : 0; // its ends lie down on what is under it
    const auto Side = [&](double way) { // from the hem up to where the top begins
      std::vector<V3> q;
      for (int k = 0; k < kHang; ++k) {
        const double t = static_cast<double>(k) / kHang, down = 1 - t, y = y0 + (y1 - kRound - y0) * t + down * .012 * std::sin(5.1 * z + 6 * Luck(way > 0 ? 3 : 4));
        const double fold = std::sin(19 * z + 6 * Luck(way > 0 ? 5 : 6)) * .55 + std::sin(33 * z + 6 * Luck(way > 0 ? 7 : 8)) * .30;
        q.push_back({way * (half + .006 + down * (.010 + .013 * fold) - lip), y, z});
      }
      for (int k = 0; k < kTurn; ++k) { const double a = kPi / 2 * k / kTurn; q.push_back({way * (half - kRound + (kRound + .006) * std::cos(a) - lip), y1 - kRound + kRound * std::sin(a) - lip * std::sin(a), z}); }
      return q;
    };
    const std::vector<V3> right = Side(1), left = Side(-1);
    at.insert(at.end(), right.begin(), right.end());
    for (int k = 0; k <= kTop; ++k) {
      const double x = (half - kRound) * (1 - 2.0 * k / kTop), in = 1 - std::pow(std::abs(x) / half, 4);
      at.push_back({x, y1 - lip + in * (.010 + .007 * Lumps(x, z, 2.2) + .0045 * Lumps(x + .3, z, 5.3)), z});
    }
    at.insert(at.end(), left.rbegin(), left.rend());
  }
  Moulded(w, b, at, 2 * (kHang + kTurn) + kTop + 1, .008);
}

void Pillow(Writer& w, const Base& b, double wide, double deep, double high) {
  constexpr int n = 11;
  const auto At = [&](double s, double t, double way) {
    const double fs = std::max(0.0, 1 - s * s), ft = std::max(0.0, 1 - t * t);
    return V3{wide / 2 * s * (1 - .085 * ft), way * high / 2 * std::pow(fs * ft, .40) * (1 - .05 * std::cos(5 * s + 2 * t)), deep / 2 * t * (1 - .085 * fs)};
  };
  // its lines are closer together where it curves most
  const auto Line = [](int k) { return std::sin(kPi / 2 * (2.0 * k / (n - 1) - 1)); };
  for (double way : {1.0, -1.0}) {
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
      const double s = Line(i), t = Line(j), e = .02;
      const V3 q = At(s, t, way), ds = Sub(At(std::min(1.0, s + e), t, way), At(std::max(-1.0, s - e), t, way)), dt = Sub(At(s, std::min(1.0, t + e), way), At(s, std::max(-1.0, t - e), way));
      V3 m = Cross(dt, ds);
      if (m.y * way < 0) m = {-m.x, -m.y, -m.z};
      if (Dot(m, m) < 1e-16) m = {0, way, 0};
      m = Norm(m);
      w.Push(b.At(q.x, q.y, q.z), Norm(b.Dir(m.x, m.y, m.z)), q.x + b.off, q.z + b.off, static_cast<float>(1 - .16 * std::pow(std::max(std::abs(s), std::abs(t)), 6)));
    }
    w.Net(n, n);
  }
}

void Lathe(Writer& w, const Base& b, const std::vector<Ring>& o, int sides) {
  const size_t n = o.size();
  if (n < 2) return;
  double most = 0;
  bool wavy = false; // its corners are what it looks like
  for (const Ring& g : o) { most = std::max(most, g.r); wavy = wavy || g.wave != 0; }
  if (!wavy) sides = RoundEnough(most, sides);
  std::vector<P2> own; // of each length of the outline: outwards, up
  std::vector<double> long_;
  for (size_t j = 0; j + 1 < n; ++j) {
    long_.push_back(plan::Length(P2{o[j + 1].r - o[j].r, o[j + 1].y - o[j].y}));
    own.push_back(plan::Unit(P2{o[j + 1].y - o[j].y, o[j].r - o[j + 1].r}));
  }
  // where two lengths meet at a blunt angle one runs into the other, and the longer one gives way the less
  const auto Meets = [&](size_t i, size_t k) { return k < own.size() && plan::Dot(own[i], own[k]) > .55; };
  const auto Shared = [&](size_t i, size_t k) { return Meets(i, k) ? plan::Unit(own[i] * long_[i] + own[k] * long_[k]) : own[i]; };
  double along = b.off;
  for (size_t j = 0; j + 1 < n; ++j) {
    const double l = long_[j];
    if (l < 1e-9) continue;
    const P2 m[2] = {j ? Shared(j, j - 1) : own[j], Shared(j, j + 1)}, e{o[j + 1].r - o[j].r, o[j + 1].y - o[j].y};
    // between such joints it bends, but for a length far longer than its neighbour, which is straight
    const auto Way = [&](size_t end, size_t k) { const P2 q = !wavy && Meets(j, k) && l < 3 * long_[k] ? m[end] : own[j]; return P2{-q.z, q.x} * l; };
    const P2 t0 = Way(0, j ? j - 1 : own.size()), t1 = Way(1, j + 1);
    const double bend = .125 * plan::Length(t0 - t1);
    const int parts = std::max(1, std::min(6, static_cast<int>(std::ceil(std::sqrt(bend / .0008)))));
    const auto On = [&](double t, P2& at, P2& out) {
      const double u = 1 - t;
      at = P2{o[j].r, o[j].y} + e * (t * t * (3 - 2 * t)) + t0 * (t * u * u) - t1 * (t * t * u);
      const P2 d = e * (6 * t * u) + t0 * (u * (1 - 3 * t)) - t1 * (t * (2 - 3 * t));
      at.x = std::max(0.0, at.x);
      out = parts == 1 ? (t < .5 ? m[0] : m[1]) : t <= 0 ? m[0] : t >= 1 ? m[1] : plan::Unit(P2{d.z, -d.x});
    };
    for (int s = 0; s <= parts; ++s) {
      const double q = static_cast<double>(s) / parts, wave = o[j].wave + (o[j + 1].wave - o[j].wave) * q;
      P2 at, out;
      On(q, at, out);
      for (int k = 0; k <= sides; ++k) {
        const double t = 2 * kPi * k / sides, r = at.x * (1 + (k & 1 ? -wave : wave));
        w.Push(b.At(r * std::cos(t), at.z, r * std::sin(t)), b.Dir(out.x * std::cos(t), out.z, out.x * std::sin(t)), k * 2 * kPi * std::max(o[j].r, o[j + 1].r) / sides, along + l * q);
      }
    }
    w.Net(static_cast<size_t>(sides) + 1, static_cast<size_t>(parts) + 1); // it may shrink to a point at either end
    along += l;
  }
}

void Bolt(Writer& w, V3 at, V3 n, double r, double high, double spin) {
  V3 p, q, c[6];
  Across(n, p, q, spin);
  for (int k = 0; k < 6; ++k) c[k] = Add(Add(at, p, r * std::cos(kPi * k / 3)), q, r * std::sin(kPi * k / 3));
  for (int k = 0; k < 6; ++k) {
    const V3 a = c[k], b = c[(k + 1) % 6], out = Norm(Sub(Add(a, b), Add(at, at)));
    w.Push(a, out, k * r, 0); w.Push(b, out, (k + 1) * r, 0); w.Push(Add(b, n, high), out, (k + 1) * r, high); w.Push(Add(a, n, high), out, k * r, high);
    w.Close(a, b, Add(b, n, high), out);
  }
  for (int k : {0, 3}) {
    for (int i = 0; i < 4; ++i) { const int j = (k + i) % 6; w.Push(Add(c[j], n, high), n, r * std::cos(kPi * j / 3), r * std::sin(kPi * j / 3)); }
    w.Close(c[k], c[k + 1], c[(k + 2) % 6], n);
  }
}
void Bolts(Writer& w, const Base& b, double ring, int n, double r, double high, double start) {
  for (int k = 0; k < n; ++k) { const double t = start + 2 * kPi * (k + .5) / n; Bolt(w, b.At(ring * std::cos(t), 0, ring * std::sin(t)), b.y, r, high); }
}
void Rivet(Writer& w, V3 at, V3 n, double r) {
  V3 p, q;
  Across(n, p, q, 0);
  constexpr int around = 8;
  constexpr double shape[3][4] = {{1, 0, .88, .47}, {.70, .38, .55, .84}, {0, .55, 0, 1}}; // out, up; which way it faces
  for (const auto& s : shape) for (int k = 0; k <= around; ++k) {
    const double t = 2 * kPi * k / around;
    const V3 o = Add({p.x * std::cos(t), p.y * std::cos(t), p.z * std::cos(t)}, q, std::sin(t));
    w.Push(Add(Add(at, o, r * s[0]), n, r * s[1]), Norm(Add({o.x * s[2], o.y * s[2], o.z * s[2]}, n, s[3])), r * t, r * (1 - s[0]));
  }
  w.Net(around + 1, 3);
}
void Rivets(Writer& w, const Base& b, double ring, int n, double r, double start) {
  for (int k = 0; k < n; ++k) { const double t = start + 2 * kPi * (k + .5) / n; Rivet(w, b.At(ring * std::cos(t), 0, ring * std::sin(t)), b.Dir(std::cos(t), 0, std::sin(t)), r); }
}
void Hoop(Writer& w, const Base& b, double ring, double r, int round, int about) {
  round = RoundEnough(ring + r, round);
  about = RoundEnough(r, about);
  for (int i = 0; i <= round; ++i) for (int j = 0; j <= about; ++j) {
    const double t = 2 * kPi * i / round, q = 2 * kPi * j / about, at = ring + r * std::cos(q);
    w.Push(b.At(at * std::cos(t), r * std::sin(q), at * std::sin(t)), b.Dir(std::cos(q) * std::cos(t), std::sin(q), std::cos(q) * std::sin(t)), ring * t, r * q);
  }
  w.Net(static_cast<size_t>(about) + 1, static_cast<size_t>(round) + 1);
}
void Gauge(Piece& p, const Base& b, double r, double at, Tint rim) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, rim);
  Lathe(g, b.Tip(kPi / 2), {{r * .94, -.024}, {r, -.018}, {r, .010}, {r - .004, .016}, {r - .010, .016}, {r - .012, .009}}, 24);
  Paint(g, {.80f, .78f, .70f});
  Disc(g, b.At(0, 0, .009), b.z, r - .011, 24);
  Paint(g, {.05f, .05f, .05f});
  const double in = r - .014;
  const auto Stroke = [&](double t, double from, double to, double w0, double w1, double z) { // a flat stroke outwards
    const double c = std::cos(t), s = std::sin(t);
    const V3 q[4] = {b.At(c * from - s * w0, s * from + c * w0, z), b.At(c * from + s * w0, s * from - c * w0, z), b.At(c * to + s * w1, s * to - c * w1, z), b.At(c * to - s * w1, s * to + c * w1, z)};
    for (int k = 0; k < 4; ++k) g.Push(q[k], b.z, k > 1 ? to : from, k % 3 ? -w0 : w0); // measured on the dial, not in the world: it is the same wherever it hangs
    g.Close(q[0], q[1], q[2], b.z);
  };
  const auto Turn = [](double v) { return kPi * (1.25 - 1.5 * v); }; // from the lower left over the top to the lower right
  for (int k = 0; k <= 10; ++k) Stroke(Turn(k / 10.0), in * (k % 5 ? .84 : .74), in * .96, in * (k % 5 ? .012 : .022), in * (k % 5 ? .012 : .022), .0094);
  Stroke(Turn(at), -in * .20, in * .80, in * .030, in * .008, .0110);
  Disc(g, b.At(0, 0, .0114), b.z, in * .09, 10);
  Paint(g, {.45f, .05f, .03f});
  Stroke(Turn(.86), in * .74, in * .96, in * .020, in * .020, .0098); // as far as it may go
}

void Sheet(Writer& w, const V3 (&p)[4]) {
  const V3 n = Norm(Cross(Sub(p[1], p[0]), Sub(p[2], p[0])));
  const V3 u = Norm(Sub(p[1], p[0]));
  for (double s : {1.0, -1.0}) {
    const V3 m{n.x * s, n.y * s, n.z * s};
    for (const V3& q : p) { const V3 d = Sub(q, p[0]); const double a = Dot(d, u); w.Push(q, m, a, std::sqrt(std::max(0.0, Dot(d, d) - a * a))); }
    w.Close(p[0], p[1], p[2], m);
  }
}

void Cell(Writer& w, V3 at, V3 u, V3 v, V3 n, int cell, int cols, int rows, double cu, double cv) {
  const V3 c[4] = {Add(Add(at, u, -1), v), Add(Add(at, u), v), Add(Add(at, u), v, -1), Add(Add(at, u, -1), v, -1)};
  w.Quad(c[0], c[1], c[2], c[3], n);
  float* uv = &w.b.uv0[(w.b.Verts() - 4) * 2];
  const double mu = cell % cols + .5, mv = cell / cols + .5, us[4] = {mu - cu / 2, mu + cu / 2, mu + cu / 2, mu - cu / 2}, vs[4] = {mv + cv / 2, mv + cv / 2, mv - cv / 2, mv - cv / 2};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / cols); uv[i * 2 + 1] = static_cast<float>(vs[i] / rows); }
}

int FoldAt(const plan::Plan& m, P2 q) {
  for (size_t k = 0; k < m.folds.size(); ++k) { const plan::Fold& f = m.folds[k]; if (std::abs(f.x - q.x) < 5 && std::abs(f.z - q.z) < 5) return static_cast<int>(k); }
  return -1;
}

void Slice(std::vector<Poly>& parts, P2 u, double every) {
  for (int k = 0; k < 2; ++k) {
    const P2 across = k ? plan::Left(u) : u, dir = plan::Left(across) * -1;
    std::vector<Poly> next;
    for (const Poly& q : parts) {
      double lo = 1e9, hi = -1e9;
      for (P2 c : q) { lo = std::min(lo, plan::Dot(c, across)); hi = std::max(hi, plan::Dot(c, across)); }
      Poly left = q;
      for (double at = (std::floor(lo / every + .02) + 1) * every; at < hi - .02 * every && left.size() > 2; at += every) {
        // seen along `across`, what comes first lies to the left of a line that runs the other way over
        Poly a = plan::LeftOf(left, across * at, dir * -1);
        left = plan::LeftOf(left, across * at, dir);
        if (a.size() > 2 && plan::Area(a) > 1e-5) next.push_back(std::move(a));
      }
      if (left.size() > 2 && plan::Area(left) > 1e-5) next.push_back(std::move(left));
    }
    parts = std::move(next);
  }
}

void LayFlat(Piece& p, const plan::Plan& m, int shape, bool folded, const Coat& under, const Coat& over, double turn, const std::vector<Poly>* open, double level) {
  const plan::Shape& s = m.shapes[static_cast<size_t>(shape)];
  const P2 u = plan::Unit(s.p[1] - s.p[0]), v = plan::Left(u);
  const int fold = folded ? FoldAt(m, s.p[0]) : -1;
  // sliced so that the shade along the walls has corners to hang on
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : s.p) { const double c[2] = {plan::Dot(q, u), plan::Dot(q, v)}; for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], c[k]); hi[k] = std::max(hi[k], c[k]); } }
  std::vector<double> at[2];
  for (int k = 0; k < 2; ++k) {
    const double l = hi[k] - lo[k];
    if (l > 1.2) { at[k].push_back(lo[k] + .45); at[k].push_back(hi[k] - .45); }
    const int n = static_cast<int>(l / 2.2);
    for (int i = 1; i < n; ++i) at[k].push_back(lo[k] + .45 + (l - .9) * i / n);
    std::sort(at[k].begin(), at[k].end());
  }
  std::vector<Poly> parts = m.Showing(shape);
  for (int k = 0; k < 2; ++k)
    for (double c : at[k]) {
      std::vector<Poly> next;
      const P2 on = (k ? v : u) * c, dir = k ? u : v * -1;
      for (const Poly& q : parts) for (const Poly& h : {plan::LeftOf(q, on, dir), plan::LeftOf(q, on, dir * -1)}) if (h.size() > 2 && plan::Area(h) > 1e-5) next.push_back(h);
      parts = std::move(next);
    }
  Writer floor = W(p, under.s), slab = W(p, over.s);
  Paint(floor, under.t);
  floor.a = under.a;
  Paint(slab, over.t);
  slab.a = over.a;
  std::vector<Poly> above = parts;
  if (open) for (const Poly& hole : *open) {
    std::vector<Poly> next;
    for (const Poly& q : above) for (const Poly& h : plan::Without(q, hole)) if (h.size() > 2 && plan::Area(h) > 1e-6) next.push_back(h);
    above = std::move(next);
  }
  const double tc = std::cos(turn), ts = std::sin(turn);
  for (int e = level > kNoFloor ? 0 : 1; e < 2; ++e) {
    for (const Poly& q : e ? above : parts) {
      Writer& w = e ? slab : floor;
      const V3 n{0, e ? -1.0 : 1.0, 0};
      const double y = e ? s.height : level;
      const uint32_t base = static_cast<uint32_t>(w.b.Verts());
      for (P2 c : q) { const P2 t = fold >= 0 ? plan::ToFold(m.folds[static_cast<size_t>(fold)], c) : turn == 0 ? c : P2{c.x * tc + c.z * ts, c.z * tc - c.x * ts}; w.Push({c.x, y, c.z}, n, t.x, t.z, Contact(m.Clear(c, .55))); }
      for (uint32_t k = 1; k + 1 < q.size(); ++k) {
        // an outline keeps its inside on the left with z up the page: seen from above that is clockwise in (x, y, z)
        const uint32_t i1 = base + k + (e ? 0 : 1), i2 = base + k + (e ? 1 : 0);
        w.b.idx.insert(w.b.idx.end(), {base, i1, i2});
      }
    }
  }
}

void Mark(Piece& p, int cell, V3 at, V3 u, V3 v, V3 n, double strength) {
  Writer m = W(p, Surface::Stain);
  const V3 o = Add(at, n, 0.004);
  m.r = static_cast<float>(strength);
  m.g = m.bl = 1;
  const V3 c[4] = {Add(Add(o, u, -1), v), Add(Add(o, u), v), Add(Add(o, u), v, -1), Add(Add(o, u, -1), v, -1)};
  m.Quad(c[0], c[1], c[2], c[3], n);
  float* uv = &m.b.uv0[(m.b.Verts() - 4) * 2];
  const double cu = cell % kStainCols, cv = cell / kStainCols, us[4] = {cu, cu + 1, cu + 1, cu}, vs[4] = {cv + 1, cv + 1, cv, cv};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / kStainCols); uv[i * 2 + 1] = static_cast<float>(vs[i] / kStainRows); }
}

void WallSolid(ChunkBuild& out, const plan::Plan& m, const plan::Side& s, double foot) {
  if (s.y0 > 0) return;
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  // its collision reaches into the wall, but not out of the far side of a sharp corner
  constexpr double thick = .2, thin = .02;
  const auto Deep = [&](double t) { for (double d : {.05, .1, .15, .2}) if (m.HeightAt(s.a + e * t - s.n * d) > 0) return false; return true; };
  double t0 = 0, t1 = l;
  while (t0 < l && !Deep(std::min(l, t0 + .01))) t0 += .06;
  while (t1 > t0 && !Deep(std::max(0.0, t1 - .01))) t1 -= .06;
  const auto box = [&](double from_, double to, double deep) {
    if (to - from_ < 1e-4) return;
    const P2 c = s.a + e * ((from_ + to) / 2) - s.n * (deep / 2);
    out.solid.push_back({c.x, c.z, std::atan2(e.z, e.x), (to - from_) / 2, deep / 2, foot, s.y1});
  };
  t0 = std::min(t0, l);
  t1 = std::max(t1, t0);
  double deep = thick; // some walls are thinner than that
  for (double t = t0 + .01; t < t1; t += .4) while (deep > .06 && m.HeightAt(s.a + e * t - s.n * deep) > 0) deep -= .03;
  box(0, t0, thin);
  box(t0, t1, deep);
  box(t1, l, thin);
}

// ------------------------------------------------------------------ doors
void Panel(Writer& w, const Base& b, double half, double high, double raise) {
  const double in = raise * 1.8, a = b.off, l = std::hypot(raise, in);
  const float one[4] = {1, 1, 1, 1};
  const V3 lo[4] = {b.At(-half, -high, 0), b.At(half, -high, 0), b.At(half, high, 0), b.At(-half, high, 0)};
  const V3 up[4] = {b.At(-half + in, -high + in, raise), b.At(half - in, -high + in, raise), b.At(half - in, high - in, raise), b.At(-half + in, high - in, raise)};
  Face(w, up, b.z, {a - high, 0, a - high, half * 2, a + high, half * 2, a + high, 0}, one);
  for (int k = 0; k < 4; ++k) {
    const int n = (k + 1) & 3;
    const double e = k & 1 ? high : half, x = k == 1 ? 1 : k == 3 ? -1 : 0, y = k == 0 ? -1 : k == 2 ? 1 : 0;
    Face(w, {lo[k], lo[n], up[n], up[k]}, b.Dir(x * raise / l, y * raise / l, in / l), {a - e, 0, a + e, 0, a + e - in, l, a - e + in, l}, one);
  }
}

void Leaf(Writer& w, const Base& b, double half, double high, double z, double raise) {
  for (int k = 0; k < 4; ++k) {
    const bool right = k & 1, up = k & 2;
    const double x0 = right ? .045 : -half + .11, x1 = right ? half - .11 : -.045, y0 = up ? high * .50 : .20, y1 = up ? high - .15 : high * .50 - .13;
    Panel(w, b.On((x0 + x1) / 2, (y0 + y1) / 2, z), (x1 - x0) / 2, (y1 - y0) / 2, raise);
  }
}

// ------------------------------------------------------------------ walls
bool TurnsAway(const plan::Plan& m, P2 corner, P2 out, P2 n, double y) {
  constexpr double e = .03;
  return m.HeightAt(corner + out * e - n * e) > y && m.HeightAt(corner + out * e + n * e) > y;
}

void DressWall(ChunkBuild& out, const plan::Plan& m, int side, const WallLook& f, const std::vector<WallHole>& holes, bool folded) {
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const double high = m.shapes[static_cast<size_t>(s.shape)].height, l = plan::Length(s.b - s.a);
  const P2 e = plan::Unit(s.b - s.a);
  double from = plan::Dot(s.a, e);
  const int fold = folded ? FoldAt(m, s.a) : -1;
  if (fold >= 0) { const plan::Fold& o = m.folds[static_cast<size_t>(fold)]; const P2 a = plan::ToFold(o, s.a), b = plan::ToFold(o, s.b); from = plan::Dot(a, plan::Unit(b - a)); }
  const V3 n{s.n.x, 0, s.n.z};
  const auto At = [&](double t, double y) { const P2 q = t <= 0 ? s.a : t >= l ? s.b : s.a + e * t; return V3{q.x, y, q.z}; };
  const auto rect = [&](Writer& w, bool up, double t0, double t1, double y0, double y1, float k0, float k1) {
    const V3 c[4] = {At(t0, y0), At(t1, y0), At(t1, y1), At(t0, y1)};
    if (up) Face(w, c, n, {-y0, from + t0, -y0, from + t1, -y1, from + t1, -y1, from + t0}, {k0, k0, k1, k1});
    else Face(w, c, n, {from + t0, -y0, from + t1, -y0, from + t1, -y1, from + t0, -y1}, {k0, k0, k1, k1});
  };
  const auto part = [&](Surface what, Tint t, bool up, double y0, double y1, float k0, float k1) {
    y0 = std::max(y0, s.y0 > 0 ? s.y0 : f.foot);
    y1 = std::min(y1, s.y1);
    if (y1 - y0 < 1e-6) return;
    Writer w = W(out.main, what);
    Paint(w, t);
    std::vector<double> cut{y0, y1};
    for (const WallHole& h : holes) for (double y : {h.y0, h.y1}) if (y > y0 + 1e-6 && y < y1 - 1e-6) cut.push_back(y);
    std::sort(cut.begin(), cut.end());
    for (size_t k = 0; k + 1 < cut.size(); ++k) {
      const double a = cut[k], b = cut[k + 1];
      if (b - a < 1e-6) continue;
      const float ka = static_cast<float>(k0 + (k1 - k0) * (a - y0) / (y1 - y0)), kb = static_cast<float>(k0 + (k1 - k0) * (b - y0) / (y1 - y0));
      double at = 0;
      for (const WallHole& h : holes) {
        if (h.y0 > a + 1e-6 || h.y1 < b - 1e-6) continue;
        if (h.t0 > at) rect(w, up, at, h.t0, a, b, ka, kb);
        at = h.t1;
      }
      if (at < l) rect(w, up, at, l, a, b, ka, kb);
    }
  };
  constexpr double foot = .34;
  if (f.courses.empty()) {
    const double head = std::max(high - .55, f.band + .02);
    part(f.low, f.lowT, f.upright, 0, foot, .60f, .96f);
    part(f.low, f.lowT, f.upright, foot, f.band, .96f, 1);
    part(f.mid, f.midT, false, f.band, head, 1, 1);
    part(f.mid, f.midT, false, head, high, 1, .74f);
  } else {
    const double low = f.foot + foot, head = std::max(high - .55, low + .02);
    const auto Shade = [&](double y) { return static_cast<float>(y < low ? .60 + .36 * (y - f.foot) / foot : y < head ? .96 + .04 * (y - low) / (head - low) : 1 - .26 * (y - head) / std::max(.01, high - head)); };
    double from_ = f.foot;
    for (const WallLook::Course& c : f.courses) {
      const double to = std::min(c.to, high);
      std::vector<double> at{from_};
      for (double y : {low, head}) if (y > from_ + 1e-6 && y < to - 1e-6) at.push_back(y);
      at.push_back(to);
      for (size_t k = 0; k + 1 < at.size(); ++k) part(c.s, c.t, false, at[k], at[k + 1], Shade(at[k]), Shade(at[k + 1]));
      from_ = std::max(from_, to);
    }
  }
  // what runs along it
  const V3 x{e.x, 0, e.z};
  const float one[4] = {1, 1, 1, 1};
  const auto Run = [&](Tint t, double y0, double y1, double deep, float shade) {
    if (y0 < s.y0 || y1 > s.y1) return;
    const bool ea = TurnsAway(m, s.a, e * -1, s.n, (y0 + y1) / 2), eb = TurnsAway(m, s.b, e, s.n, (y0 + y1) / 2);
    Writer w = W(out.main, Surface::Wood);
    Paint(w, t, shade);
    const auto P = [&](double u, double y, double z) { return V3{s.a.x + e.x * u + n.x * z, y, s.a.z + e.z * u + n.z * z}; };
    const auto Length = [&](double a, double b) { // of it, from one end or hole to the next
      const bool ca = a > 0 || ea, cb = b < l || eb;
      const double t0 = a > 0 ? a : ea ? -deep : 0, t1 = b < l ? b : l + (eb ? deep : 0);
      Face(w, {P(t0, y0, deep), P(t1, y0, deep), P(t1, y1, deep), P(t0, y1, deep)}, n, {from + t0, -y0, from + t1, -y0, from + t1, -y1, from + t0, -y1}, one);
      Face(w, {P(t0, y1, 0), P(t1, y1, 0), P(t1, y1, deep), P(t0, y1, deep)}, {0, 1, 0}, {from + t0, 0, from + t1, 0, from + t1, deep, from + t0, deep}, one);
      if (ca) Face(w, {P(t0, y0, 0), P(t0, y0, deep), P(t0, y1, deep), P(t0, y1, 0)}, {-x.x, 0, -x.z}, {0, -y0, deep, -y0, deep, -y1, 0, -y1}, one);
      if (cb) Face(w, {P(t1, y0, 0), P(t1, y0, deep), P(t1, y1, deep), P(t1, y1, 0)}, x, {0, -y0, deep, -y0, deep, -y1, 0, -y1}, one);
    };
    double at = 0;
    for (const WallHole& h : holes) {
      if (h.y0 > y1 || h.y1 < y0) continue;
      if (h.t0 > at + .01) Length(at, h.t0);
      at = std::max(at, h.t1);
    }
    if (at < l - .01) Length(at, l);
  };
  if (f.skirt > 0) Run(f.trim, 0, f.skirt, .016, .8f);
  if (f.rail > 0) Run(f.trim, f.band - .012, f.band - .012 + f.rail, .020, 1.1f);
  if (f.cornice > 0 && s.y1 >= high - 1e-6 && high - f.cornice > s.y0) {
    const double drop = f.cornice, deep = drop * .8, y0 = high - drop;
    const double u0 = TurnsAway(m, s.a, e * -1, s.n, high - .02) ? -deep : 0, u1 = l + (TurnsAway(m, s.b, e, s.n, high - .02) ? deep : 0);
    Writer w = W(out.main, Surface::Plaster);
    Paint(w, f.top);
    const V3 p[4] = {{s.a.x, y0, s.a.z}, {s.b.x, y0, s.b.z}, Add({s.a.x + e.x * u1, high, s.a.z + e.z * u1}, n, deep), Add({s.a.x + e.x * u0, high, s.a.z + e.z * u0}, n, deep)};
    Face(w, p, Norm({n.x * drop, -deep, n.z * drop}), {from, 0, from + l, 0, from + u1, .2, from + u0, .2}, {.72f, .72f, .9f, .9f});
  }
  WallSolid(out, m, s, f.solid);
}

std::vector<plan::Side> Blanks(const plan::Plan& m, P2 mid, P2 n, double w) {
  std::vector<plan::Side> out;
  const P2 e = plan::Left(n);
  for (const plan::Side& s : m.sides) {
    if (s.y0 <= 0 || plan::Dot(s.n, n) < .999) continue;
    bool in = true;
    for (P2 q : {s.a, s.b}) in = in && std::fabs(plan::Dot(q - mid, n)) < .02 && std::fabs(plan::Dot(q - mid, e)) < w / 2 + .02;
    if (!in) continue;
    out.push_back(s);
    out.back().y1 = s.y0;
    out.back().y0 = 0;
  }
  return out;
}

void BlankSolid(ChunkBuild& out, const plan::Side& s) {
  constexpr double deep = .2; // a wall's own would be thin here, with an opening behind it
  const P2 e = plan::Unit(s.b - s.a), c = (s.a + s.b) * .5 - s.n * (deep / 2);
  out.solid.assign(1, {c.x, c.z, std::atan2(e.z, e.x), plan::Length(s.b - s.a) / 2, deep / 2, 0, s.y1});
}

void Beams(Piece& p, const plan::Shape& s, Tint wood) {
  if (s.p.size() != 4) return;
  P2 u = s.p[1] - s.p[0], v = s.p[3] - s.p[0];
  if (plan::Length(u) < plan::Length(v)) std::swap(u, v);
  const double lu = plan::Length(u), lv = plan::Length(v), deep = s.height > 5 ? .34 : .22, half = s.height > 5 ? .15 : .10;
  const P2 mid = s.p[0] + u * .5 + v * .5;
  const Base b = Standing(mid.x, mid.z, std::atan2(u.z, u.x));
  const int n = std::max(2, static_cast<int>(std::lround(lu / 3.2)));
  Writer w = W(p, Surface::Wood);
  Paint(w, wood, .95);
  const double up = s.height - deep;
  for (int k = 1; k < n; ++k) { const double x = lu * (static_cast<double>(k) / n - .5); Bar(w, b.On(0, 0, 0), x - half, up, -lv / 2, x + half, s.height, lv / 2, false, 8 | 16 | 32); }
}

void Moulded(Writer& w, const Base& b, const std::vector<V3>& at, int across, double thick) {
  const int rows = across > 1 ? static_cast<int>(at.size()) / across : 0;
  if (rows < 2) return;
  const auto unit = [](V3 a) { const double l = std::sqrt(Dot(a, a)); return l > 1e-12 ? V3{a.x / l, a.y / l, a.z / l} : V3{0, 1, 0}; };
  const auto P = [&](int i, int j) { return at[static_cast<size_t>(j) * static_cast<size_t>(across) + static_cast<size_t>(i)]; };
  const auto put = [&](V3 p, V3 n, double s, double t) { w.Push(b.At(p.x, p.y, p.z), b.Dir(n.x, n.y, n.z), s, t); };
  std::vector<V3> out(at.size());
  std::vector<double> s(static_cast<size_t>(across), 0), t(static_cast<size_t>(rows), 0);
  for (int i = 1; i < across; ++i) { const V3 d = Sub(P(i, rows / 2), P(i - 1, rows / 2)); s[static_cast<size_t>(i)] = s[static_cast<size_t>(i - 1)] + std::sqrt(Dot(d, d)); }
  for (int j = 1; j < rows; ++j) { const V3 d = Sub(P(across / 2, j), P(across / 2, j - 1)); t[static_cast<size_t>(j)] = t[static_cast<size_t>(j - 1)] + std::sqrt(Dot(d, d)); }
  for (int j = 0; j < rows; ++j)
    for (int i = 0; i < across; ++i)
      out[static_cast<size_t>(j * across + i)] = unit(Cross(Sub(P(std::min(i + 1, across - 1), j), P(std::max(i - 1, 0), j)), Sub(P(i, std::min(j + 1, rows - 1)), P(i, std::max(j - 1, 0)))));
  for (double side : {0.0, 1.0}) {
    for (int j = 0; j < rows; ++j)
      for (int i = 0; i < across; ++i) {
        const V3 n = out[static_cast<size_t>(j * across + i)], q = P(i, j);
        put(Add(q, n, -side * thick), side > 0 ? V3{-n.x, -n.y, -n.z} : n, s[static_cast<size_t>(i)], -t[static_cast<size_t>(j)]);
      }
    w.Net(static_cast<size_t>(across), static_cast<size_t>(rows), true);
  }
  // the rim, once round
  std::vector<std::array<int, 4>> rim; // a point of it, and its neighbour further in
  for (int i = 0; i < across; ++i) rim.push_back({i, 0, i, 1});
  for (int j = 1; j < rows; ++j) rim.push_back({across - 1, j, across - 2, j});
  for (int i = across - 2; i >= 0; --i) rim.push_back({i, rows - 1, i, rows - 2});
  for (int j = rows - 2; j >= 0; --j) rim.push_back({0, j, 1, j});
  double along = 0;
  V3 last = P(0, 0);
  for (const auto& k : rim) {
    const V3 q = P(k[0], k[1]), n = out[static_cast<size_t>(k[1] * across + k[0])];
    V3 e = Sub(q, P(k[2], k[3]));
    const bool corner = (k[0] == 0 || k[0] == across - 1) && (k[1] == 0 || k[1] == rows - 1);
    if (corner) e = Add(unit(Sub(q, P(k[0] == 0 ? 1 : across - 2, k[1]))), unit(Sub(q, P(k[0], k[1] == 0 ? 1 : rows - 2))), 1);
    e = unit(Add(e, n, -Dot(e, n)));
    const V3 d = Sub(q, last);
    along += std::sqrt(Dot(d, d));
    last = q;
    put(q, unit(Add(e, n, 1)), along, 0);
    put(Add(Add(q, n, -thick / 2), e, thick * .35), e, along, thick * .6);
    put(Add(q, n, -thick), unit(Add(e, n, -1)), along, thick * 1.2);
  }
  w.Net(3, rim.size());
}

// ------------------------------------------------------------------ furniture
void Stock::Drawers(Writer& w, double x0, double x1, double y0, double y1, int n) const {
  Writer g = Of(Surface::Gloss, kBrass);
  for (int k = 0; k < n; ++k) {
    const double a = y0 + (y1 - y0) * k / n + .012, c = y0 + (y1 - y0) * (k + 1) / n - .012;
    Bar(w, b, x0 + .012, a, -v - .012, x1 - .012, c, -v, false, 32);
    Lathe(g, b.On((x0 + x1) / 2, (a + c) / 2, -v - .012).Tip(-kPi / 2), {{.006, 0}, {.006, .012}, {.013, .018}, {.010, .027}, {0, .029}}, 7);
  }
}
void Stock::Radiator() {
  Writer m = Of(Surface::Gloss, {.74f, .70f, .58f}), g = Of(Surface::Gloss, kBrass, .8);
  const int n = std::max(4, static_cast<int>(o.w / .062));
  for (int k = 0; k < n; ++k) { const double x = -u + o.w * (k + .5) / n; Soft(m, b, x - .024, .07, -v, x + .024, o.h, v - .015, .02); }
  for (double y : {.13, o.h - .09}) Tube(m, b.At(-u + .02, y, 0), b.At(u - .02, y, 0), .022, .022, 6);
  for (double x : {-1.0, 1.0}) Bar(m, b, x * (u - .05) - .018, 0, -.04, x * (u - .05) + .018, .08, .04, true);
  Tube(g, b.At(u - .03, .13, 0), b.At(u + .045, .13, 0), .012, .012, 6);
  Tube(g, b.At(u + .045, 0, 0), b.At(u + .045, .17, 0), .010, .010, 6);
}
void ThingSolid(ChunkBuild& out, const plan::Prop& o, bool round) {
  if (!round) { out.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, o.h}); return; }
  const int n = o.w > 2 ? 8 : 4; // half as many boxes as corners
  for (int i = 0; i < n; ++i) out.solid.push_back({o.x, o.z, o.turn + (i + .5) * kPi / n, o.w * .5 * std::cos(kPi / (2 * n)), o.w * .5 * std::sin(kPi / (2 * n)), 0, o.h});
}

} // namespace parts
} // namespace mesh
} // namespace yr
