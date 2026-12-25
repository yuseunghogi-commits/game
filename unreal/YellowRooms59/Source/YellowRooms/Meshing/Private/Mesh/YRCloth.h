// Clothes nobody is in: on a hook by the loop in their collar, or on a hanger. They fall in folds, open in front, and
// their sleeves hang beside them.
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

/** A surface over lines `us` and `vs`, smooth all over: `at` gives its place in b, `shade` how light it is, `uv` its texture (m).
    The way out is that of dv x du, or the other one; at a corner it is the mean of the meshes round it, so that it never
    points into one of them however steep the folds are. */
template <class A, class K, class T> void Drawn(Writer& w, const Base& b, const std::vector<double>& us, const std::vector<double>& vs, A at, K shade, T uv, bool other = false) {
  const size_t n = us.size(), m = vs.size();
  std::vector<V3> q(n * m), out(n * m, V3{0, 0, 0});
  for (size_t j = 0; j < m; ++j) for (size_t i = 0; i < n; ++i) q[j * n + i] = at(us[i], vs[j]);
  for (size_t j = 0; j + 1 < m; ++j) for (size_t i = 0; i + 1 < n; ++i) {
    const size_t k = j * n + i;
    const V3 c = Cross(Sub(q[k + n + 1], q[k]), Sub(q[k + 1], q[k + n]));
    const double size = std::sqrt(Dot(c, c));
    if (size < 1e-10) continue;
    for (size_t to : {k, k + 1, k + n, k + n + 1}) out[to] = Add(out[to], c, (other ? -1 : 1) / size); // each says as much as the next, large or small
  }
  // where it closes on itself or runs together
  const auto Meet = [&](size_t a, size_t c) {
    const V3 d = Sub(q[a], q[c]);
    return Dot(d, d) < 1e-14;
  };
  for (size_t j = 1; j + 1 < m; ++j) if (Meet(j * n, j * n + n - 1)) out[j * n] = out[j * n + n - 1] = Add(out[j * n], out[j * n + n - 1]);
  for (size_t j : {size_t{0}, m - 1}) {
    const std::vector<V3> own(out.begin() + static_cast<std::ptrdiff_t>(j * n), out.begin() + static_cast<std::ptrdiff_t>(j * n + n));
    for (size_t i = 0; i < n; ++i) for (size_t k = 0; k < n; ++k) if (k != i && Meet(j * n + i, j * n + k)) out[j * n + i] = Add(out[j * n + i], own[k]);
  }
  for (size_t j = 0; j < m; ++j) for (size_t i = 0; i < n; ++i) {
    const V3 p = q[j * n + i], c = Dot(out[j * n + i], out[j * n + i]) > 1e-24 ? Norm(out[j * n + i]) : V3{0, 1, 0};
    const plan::P2 t = uv(us[i], vs[j]);
    w.Push(b.At(p.x, p.y, p.z), b.Dir(c.x, c.y, c.z), t.x, t.z, static_cast<float>(shade(us[i], vs[j])));
  }
  w.Net(n, m, true);
}

enum class Worn : uint8_t { Coat, Jacket, Shirt, Top, Dress };
/** What hangs from `b` (the end of a hook, or the middle of a hanger), z out towards whoever looks at it: `l` long, `size` 1 for
    a grown person, its back `back` behind that (a wall, a board). Coats and jackets hang by their loop, the others on a hanger. */
void Hangs(Piece& p, const Base& b, Worn what, double l, double size, double back, Tint t, Rng& r);
/** One of a row on a rail, seen from its side and its front: `b` in the middle of the rail, x along it. */
void OnRail(Piece& p, const Base& b, double l, bool sleeves, Tint t, double tone, Rng& r);
/** One sleeve from its shoulder to its cuff. */
void Sleeve(Writer& w, const Base& b, V3 from, V3 to, double wide, double deep, double bend, Rng& r, int sides = 8);
/** A pair of shoes side by side, `l` long: `b` on the floor between them, their toes towards z. */
void Shoes(Piece& p, const Base& b, double l, bool leather, Tint t, double tone, Rng& r);

/** A full sack lying on its side, half a metre long and `high`, its sewn end towards z and its tied neck towards -z. */
void Sack(Writer& w, const Base& b, double high, Rng& r);
/** Somebody of stone or bronze under a thin cloth that falls over head and shoulders to the ground, so that nobody can say who:
    y up from the soles, looking towards -z, `s` 1 for a grown person of 1.84 m. `from` above 0: only from there up, a bust, closed below by a round foot up to .05 lower. */
void Veiled(Writer& w, const Base& b, double s, double from, Rng& r);

/** A strip `half` wide to each side of a path in the frame, its good side towards `out`: webbing, a paper tag. */
void Strip(Writer& w, const Base& b, const std::vector<V3>& path, const std::vector<V3>& out, double half, double thick);
/** A soft bag with a zip and two straps, lying on the floor: x along it, y up. */
struct Holdall {
  double half, high, thick; // half its length, its height, half its width
  double turn = 0;          // which creases it has
  void Put(Piece& p, const Base& b, Tint t, Tint trim, bool tag) const;
  /** On its skin or `lift` above it: `a` round it from its top, `along` from its middle. */
  V3 Skin(double a, double along, double lift) const;
};

} // namespace parts
} // namespace mesh
} // namespace yr
