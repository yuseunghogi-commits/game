// What the windows of Level 13 show, room by room (Core/YRCourt.h): the frame such a room is built in, and its makers.
// Private to the meshing module.
#pragma once

#include "Mesh/YRCourtMesh.h"
#include "YRFurniture.h"

namespace yr {
namespace mesh {
namespace scenes {

using namespace parts;

constexpr double kPull = (kSceneDeep - court::kNicheDeep + .2) / (kSceneEye * kSceneDeep + (court::kNicheDeep - .2) * kSceneDeep); // see PressScene
constexpr double kPullOut = .23; // for a view into the open: pressed so hard, all there is up to the horizon has room
constexpr double kNear = 1.42; // half as wide as a scene may be right at the window
constexpr float kOne[4] = {1, 1, 1, 1};

/** A room built at its true size in a frame of its own: x to the right, y up, z towards the window, which is at z = 0. */
struct Set {
  Piece t;
  Base b;
  Rng r;
  double pull = kPull;
  Set(plan::P2 at, plan::P2 n, uint32_t look) : b(Hanging(at, 0, n, Hash01(look, 1, 101) * 3)), r(look) {}
  Writer Of(Surface s, Tint c, double k = 1) { Writer w = W(t, s); Paint(w, c, k); return w; }
  Base Left(double half, double y, double deep) const { Base q = b.On(-half, y, -deep); q.x = b.Dir(0, 0, -1); q.z = b.Dir(1, 0, 0); return q; }
  Base Right(double half, double y, double deep) const { Base q = b.On(half, y, -deep); q.x = b.Dir(0, 0, 1); q.z = b.Dir(-1, 0, 0); return q; }
  Base Back(double x, double y, double deep) const { return b.On(x, y, -deep); }
  /** Into how many pieces something so long is cut where it runs into the depth: pressing bends the lines of a picture at the
      edges of each, by less the shorter they are. */
  static int Parts(double l) { return std::max(1, static_cast<int>(std::ceil(l / .30))); }
  /** A flat face in pieces short enough to be pressed: `u` across from `o`, `v` away from there. */
  void Lay(Writer w, V3 o, V3 u, V3 v, V3 n, double u0, double v0, int cols, int rows, float dark0 = 1, float dark1 = 1) {
    const double lu = std::sqrt(Dot(u, u)), lv = std::sqrt(Dot(v, v));
    for (int i = 0; i < cols; ++i) for (int j = 0; j < rows; ++j) {
      const double a = static_cast<double>(i) / cols, c = static_cast<double>(i + 1) / cols, e = static_cast<double>(j) / rows, f = static_cast<double>(j + 1) / rows;
      const float k0 = dark0 + (dark1 - dark0) * static_cast<float>(e), k1 = dark0 + (dark1 - dark0) * static_cast<float>(f);
      Face(w, {Add(Add(o, u, a), v, e), Add(Add(o, u, c), v, e), Add(Add(o, u, c), v, f), Add(Add(o, u, a), v, f)}, n, {u0 + lu * a, v0 + lv * e, u0 + lu * c, v0 + lv * e, u0 + lu * c, v0 + lv * f, u0 + lu * a, v0 + lv * f}, {k0, k0, k1, k1});
    }
  }
  /** A stretch of all three walls from y0 to y1. */
  void Walls(Surface s, Tint c, double half, double deep, double y0, double y1, float alpha = 1) {
    Writer w = Of(s, c);
    w.a = alpha;
    const V3 up = b.Dir(0, y1 - y0, 0), along = b.Dir(0, 0, -deep);
    const float k0 = y0 < .01 ? .72f : 1;
    // v = -height, as everywhere
    const auto One = [&](V3 o, V3 u, V3 nn, double u0, bool away) {
      const double lu = std::sqrt(Dot(u, u)), high = y1 - y0;
      const int cols = away ? Parts(lu) : 1, rows = away ? Parts(high / 1.6) : 1;
      for (int i = 0; i < cols; ++i) for (int j = 0; j < rows; ++j) {
        const double a = static_cast<double>(i) / cols, e = static_cast<double>(i + 1) / cols, lo = static_cast<double>(j) / rows, hi = static_cast<double>(j + 1) / rows, v0 = -y0 - high * lo, v1 = -y0 - high * hi;
        const float s0 = k0 + (1 - k0) * static_cast<float>(lo), s1 = k0 + (1 - k0) * static_cast<float>(hi);
        Face(w, {Add(Add(o, u, a), up, lo), Add(Add(o, u, e), up, lo), Add(Add(o, u, e), up, hi), Add(Add(o, u, a), up, hi)}, nn, {u0 + lu * a, v0, u0 + lu * e, v0, u0 + lu * e, v1, u0 + lu * a, v1}, {s0, s0, s1, s1});
      }
    };
    One(b.At(-half, y0, 0), along, b.x, b.off, true);
    One(b.At(half, y0, 0), along, b.Dir(-1, 0, 0), b.off + 1.3, true);
    One(b.At(-half, y0, -deep), b.Dir(2 * half, 0, 0), b.z, b.off + deep, false);
  }
  void Flats(const Coat& under, const Coat& over, double half, double deep, double high) {
    Writer f = Of(under.s, under.t), c = Of(over.s, over.t);
    f.a = under.a;
    c.a = over.a;
    const int m = Parts(2 * half), n = Parts(deep);
    Lay(f, b.At(-half, 0, 0), b.Dir(2 * half, 0, 0), b.Dir(0, 0, -deep), {0, 1, 0}, b.off, b.off, m, n, 1, .8f);
    Lay(c, b.At(-half, high, 0), b.Dir(2 * half, 0, 0), b.Dir(0, 0, -deep), {0, -1, 0}, b.off, b.off, m, n, 1, .85f);
  }
  /** A board along the foot of all three walls, or higher up. */
  void Run(Surface s, Tint c, double half, double deep, double y0, double y1, double out) {
    Writer w = Of(s, c);
    const int n = static_cast<int>(std::ceil(deep));
    for (int k = 0; k < n; ++k) {
      const double a = -deep * k / n, e = -deep * (k + 1) / n;
      Bar(w, Left(half, 0, 0), -a, y0, -.002, -e, y1, out, false, 1 | 2 | 16);
      Bar(w, Right(half, 0, 0), e, y0, -.002, a, y1, out, false, 1 | 2 | 16);
    }
    Bar(w, Back(0, 0, deep), -half + out, y0, -.002, half - out, y1, out, false, 1 | 2 | 16);
  }
  void Black(const Base& q, double x0, double y0, double x1, double y1, double z) {
    Writer d = Of(Surface::HoleDark, {1, 1, 1});
    Face(d, {q.At(x0, y0, z), q.At(x1, y0, z), q.At(x1, y1, z), q.At(x0, y1, z)}, q.z, {x0, -y0, x1, -y0, x1, -y1, x0, -y1}, kOne);
  }
  /** Something that glows: the solid cell of the keypad's sheet. */
  void Glow(const Base& q, double half, double high, Tint c, double k) {
    Writer g = Of(Surface::KeyGlow, c, k);
    Cell(g, q.o, q.Dir(half, 0, 0), q.Dir(0, -high, 0), q.z, kMarkSolid, kMarkCols, kMarkRows, .3, .3);
  }
  /** On the wall at x = `side` * half, from `d0` to `d1` into the room; seen from inside. */
  void Side(Writer w, double side, double half, double d0, double d1, double y0, double y1) {
    const int n = Parts(d1 - d0), m = Parts((y1 - y0) / 1.6);
    for (int i = 0; i < n; ++i) for (int j = 0; j < m; ++j) {
      const double p = d0 + (d1 - d0) * i / n, q = d0 + (d1 - d0) * (i + 1) / n, lo = y0 + (y1 - y0) * j / m, hi = y0 + (y1 - y0) * (j + 1) / m;
      Face(w, {b.At(side * half, lo, -p), b.At(side * half, lo, -q), b.At(side * half, hi, -q), b.At(side * half, hi, -p)}, b.Dir(-side, 0, 0), {p + b.off, -lo, q + b.off, -lo, q + b.off, -hi, p + b.off, -hi}, kOne);
    }
  }
  /** Something flat across the room, facing the window. */
  void Over(Writer w, double x0, double x1, double y0, double y1, double d) {
    const int n = std::max(1, static_cast<int>(std::ceil((x1 - x0) / 1.5)));
    for (int i = 0; i < n; ++i) { const double p = x0 + (x1 - x0) * i / n, q = x0 + (x1 - x0) * (i + 1) / n; Face(w, {b.At(p, y0, -d), b.At(q, y0, -d), b.At(q, y1, -d), b.At(p, y1, -d)}, b.z, {p + b.off, -y0, q + b.off, -y0, q + b.off, -y1, p + b.off, -y1}, kOne); }
  }
  /** Something flat that lies: its upper side, or its underside. */
  void Level(Writer w, double x0, double x1, double d0, double d1, double y, bool up = true) {
    Lay(w, b.At(x0, y, -d0), b.Dir(x1 - x0, 0, 0), b.Dir(0, 0, d0 - d1), {0, up ? 1.0 : -1.0, 0}, b.off, b.off + d0, Parts(x1 - x0), Parts(d1 - d0));
  }
  /** A ring that lies, `wide` from its inner edge to its outer one. */
  void Round(Writer w, double x, double d, double y, double r0, double r1, int sides, double long_ = 1) {
    sides = RoundEnough(r1, sides);
    for (int k = 0; k < sides; ++k) {
      const double a = 2 * kPi * k / sides, e = 2 * kPi * (k + 1) / sides;
      const V3 q[4] = {b.At(x + r0 * std::cos(a), y, -d - r0 * long_ * std::sin(a)), b.At(x + r1 * std::cos(a), y, -d - r1 * long_ * std::sin(a)), b.At(x + r1 * std::cos(e), y, -d - r1 * long_ * std::sin(e)), b.At(x + r0 * std::cos(e), y, -d - r0 * long_ * std::sin(e))};
      Face(w, q, {0, 1, 0}, {a, r0, a, r1, e, r1, e, r0}, kOne);
    }
  }
  /** A thing made elsewhere, put here. */
  void Put(const Piece& q, const Base& at) {
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& from = q.surf[static_cast<size_t>(k)];
      if (from.Empty()) continue;
      Buffer& to = t.surf[static_cast<size_t>(k)];
      const uint32_t base = static_cast<uint32_t>(to.Verts());
      for (size_t v = 0; v < from.Verts(); ++v) {
        const V3 p = at.At(from.pos[v * 3], from.pos[v * 3 + 1], from.pos[v * 3 + 2]), n = at.Dir(from.nrm[v * 3], from.nrm[v * 3 + 1], from.nrm[v * 3 + 2]);
        to.pos.insert(to.pos.end(), {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
        to.nrm.insert(to.nrm.end(), {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
      }
      to.uv0.insert(to.uv0.end(), from.uv0.begin(), from.uv0.end());
      to.uv1.insert(to.uv1.end(), from.uv1.begin(), from.uv1.end());
      to.col.insert(to.col.end(), from.col.begin(), from.col.end());
      for (uint32_t i : from.idx) to.idx.push_back(base + i);
    }
  }
  /** Pressed into the niche behind its window, and handed over. */
  void Into(Piece& out) {
    struct Corner { V3 at, n; std::array<float, 8> rest; }; // where it ends up in the frame of the window; textures and colour
    const bool cut = pull != kPull; // what is out in the open goes on beyond what the window shows
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& from = t.surf[static_cast<size_t>(k)];
      if (from.Empty()) continue;
      Buffer& to = out.surf[static_cast<size_t>(k)];
      const auto Push = [&](const Corner& c, V3 n) {
        const V3 w = b.At(c.at.x, c.at.y, c.at.z), m = Norm(b.Dir(n.x, n.y, n.z));
        to.pos.insert(to.pos.end(), {static_cast<float>(w.x), static_cast<float>(w.y), static_cast<float>(w.z)});
        to.nrm.insert(to.nrm.end(), {static_cast<float>(m.x), static_cast<float>(m.y), static_cast<float>(m.z)});
        to.uv0.insert(to.uv0.end(), c.rest.begin(), c.rest.begin() + 2);
        to.uv1.insert(to.uv1.end(), c.rest.begin() + 2, c.rest.begin() + 4);
        to.col.insert(to.col.end(), c.rest.begin() + 4, c.rest.end());
        return static_cast<uint32_t>(to.Verts() - 1);
      };
      std::vector<Corner> all(from.Verts());
      for (size_t v = 0; v < all.size(); ++v) {
        const V3 l = Sub({from.pos[v * 3], from.pos[v * 3 + 1], from.pos[v * 3 + 2]}, b.o), n{from.nrm[v * 3], from.nrm[v * 3 + 1], from.nrm[v * 3 + 2]};
        const double x = Dot(l, b.x), y = l.y - kSceneEyeHigh, d = -Dot(l, b.z), g = 1 / (1 + pull * d), q = 1 - pull * kSceneEye;
        const double nx = Dot(n, b.x) / g, ny = n.y / g, nd = (-Dot(n, b.z) + pull * g * g * (x * nx + y * ny)) / (q * g * g);
        all[v] = {{x * g, kSceneEyeHigh + y * g, -d * q * g}, Norm({nx, ny, -nd}), {from.uv0[v * 2], from.uv0[v * 2 + 1], from.uv1[v * 2], from.uv1[v * 2 + 1], from.col[v * 4], from.col[v * 4 + 1], from.col[v * 4 + 2], from.col[v * 4 + 3]}};
      }
      std::vector<uint32_t> as(all.size(), ~0u);
      for (size_t f = 0; f + 2 < from.idx.size(); f += 3) {
        const uint32_t* c = &from.idx[f];
        const V3 a = all[c[0]].at, n = Cross(Sub(all[c[1]].at, a), Sub(all[c[2]].at, a)), m = Add(Add(all[c[0]].n, all[c[1]].n), all[c[2]].n);
        const double area = std::sqrt(Dot(n, n));
        if (area < 1e-9) continue;
        const bool own = Dot(n, m) < .3 * area; // pressed flat, a rounded edge may turn away from what its corners say
        std::vector<Corner> shape;
        bool beyond = false;
        for (int e = 0; e < 3; ++e) { shape.push_back(all[c[e]]); if (own) shape.back().n = n; beyond |= Past(shape.back().at, 0) > 0 || Past(shape.back().at, 1) > 0 || Past(shape.back().at, 2) > 0; }
        if (!(cut && beyond)) {
          for (size_t e = 0; e < 3; ++e) {
            if (own) { to.idx.push_back(Push(shape[e], n)); continue; }
            uint32_t& have = as[c[e]];
            if (have == ~0u) have = Push(shape[e], shape[e].n);
            to.idx.push_back(have);
          }
          Drop(to);
          continue;
        }
        for (int side = 0; side < 3; ++side) {
          std::vector<Corner> left;
          for (size_t e = 0; e < shape.size(); ++e) {
            const Corner &p = shape[e], &q = shape[(e + 1) % shape.size()];
            const double u = Past(p.at, side), v = Past(q.at, side);
            if (u <= 0) left.push_back(p);
            if ((u <= 0) == (v <= 0)) continue;
            const double h = u / (u - v);
            Corner w{Add(p.at, Sub(q.at, p.at), h), Add(p.n, Sub(q.n, p.n), h), {}};
            for (size_t o = 0; o < 8; ++o) w.rest[o] = p.rest[o] + (q.rest[o] - p.rest[o]) * static_cast<float>(h);
            left.push_back(w);
          }
          shape.swap(left);
        }
        if (shape.size() < 3) continue;
        std::vector<uint32_t> at;
        for (const Corner& w : shape) at.push_back(Push(w, w.n));
        for (size_t e = 1; e + 1 < at.size(); ++e) { to.idx.insert(to.idx.end(), {at[0], at[e], at[e + 1]}); Drop(to); }
      }
    }
  }
  /** Takes the last triangle out again if so little is left of it that its corners, as they are kept, turn it over. */
  static void Drop(Buffer& to) {
    const uint32_t* i = &to.idx[to.idx.size() - 3];
    V3 p[3], m{0, 0, 0};
    for (size_t e = 0; e < 3; ++e) { const float *a = &to.pos[i[e] * 3], *n = &to.nrm[i[e] * 3]; p[e] = {a[0], a[1], a[2]}; m = Add(m, V3{n[0], n[1], n[2]}); }
    const V3 n = Cross(Sub(p[1], p[0]), Sub(p[2], p[0]));
    if (Dot(n, m) < .2 * std::sqrt(Dot(n, n))) to.idx.resize(to.idx.size() - 3);
  }
  /** How far a pressed point is beyond the left or the right of what can be seen, or its top. */
  static double Past(V3 at, int side) { return side == 2 ? at.y - kSceneEyeHigh - 1.275 : (side ? at.x : -at.x) - kNear - .001; }
};
/** Where the light of a stage hangs in its room. */
constexpr double kLampDeep = 1.98, kLampHigh = 2.24;

/** A leaf hinged at (x, deep) and opened towards the window by `angle`; `way` 1: from there to the right. */
inline Base Hinged(const Set& s, double x, double deep, double angle, double way) { Base q = s.Back(x, 0, deep).Turned(way * -angle); q.z = Norm(Cross(q.x, q.y)); if (way < 0) q.x = q.Dir(-1, 0, 0), q.z = q.Dir(0, 0, -1); return q; }

// ------------------------------------------------------------------ YRCourtScenes.cpp: `marks` as court::Show has them, and `how`
void YellowScene(Set& s, int marks);
void GarageScene(Set& s, int marks);
void PoolsScene(Set& s, int marks);
void StairsScene(Set& s, int marks, int how);
void SeaScene(Set& s, int marks, int how);
void TrainScene(Set& s, int marks, int how);
void AirportScene(Set& s, int marks, int how);
void MuseumScene(Set& s, int marks, int how);

} // namespace scenes
} // namespace mesh
} // namespace yr
