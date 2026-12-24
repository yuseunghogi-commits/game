// The cars left in Level 1's stalls: ordinary ones of about thirty years ago, no make in particular,
// under years of dust, some under a cover.
//
// A body is lofted: stations along its length, each with a section from the sill over the shoulder to
// the middle of the bonnet, with the wheel arches cut out of the sill line. The cabin stands on that.
// Seams, panes, lamps and trim are strips laid a few millimetres over the same surfaces, so they
// follow every curve. Local frame: s towards the nose, y up, l to the car's right hand side.
#include "Core/YRBays.h"
#include "YRMeshParts.h"

#include <functional>

namespace yr {
namespace mesh {

using namespace parts;

namespace {

using Pt = std::pair<double, double>;
using Curve = std::vector<Pt>;

/** A polyline (x ascending), smooth enough at its corners for a car. */
double At(const Curve& c, double x) {
  if (x <= c.front().first) return c.front().second;
  for (size_t i = 0; i + 1 < c.size(); ++i)
    if (x <= c[i + 1].first) return c[i].second + (c[i + 1].second - c[i].second) * (x - c[i].first) / (c[i + 1].first - c[i].first);
  return c.back().second;
}
double Mix(double a, double b, double t) { return a + (b - a) * t; }
double Unit(double x) { return std::min(1.0, std::max(0.0, x)); }

struct Shape {
  double half, width;       // half the length; the body without its mirrors
  Curve belt;               // the bonnet, the line under the windows, the boot
  Pt screen[2], back[2];    // windscreen and rear window: foot and head
  double roof;              // its highest point
  double front, rear;       // the axles
  double doors[3];          // seams: ahead of the front door, behind it, behind the rear one
  bool panel;               // no windows behind the front doors
};

Shape ShapeOf(CarKind k) {
  switch (k) {
    case CarKind::Hatchback:
      return {1.975, 1.66, {{-1.975, 0.90}, {-1.88, 0.97}, {-0.9, 0.97}, {0.6, 0.94}, {0.92, 0.93}, {1.45, 0.84}, {1.80, 0.74}, {1.975, 0.62}},
              {{0.96, 0.925}, {0.28, 1.385}}, {{-1.86, 0.96}, {-1.42, 1.385}}, 1.455, 1.22, -1.23, {0.74, -0.42, -1.02}, false};
    case CarKind::Estate:
      return {2.30, 1.72, {{-2.30, 0.88}, {-2.20, 0.95}, {-1.2, 0.95}, {0.7, 0.92}, {1.06, 0.91}, {1.70, 0.82}, {2.12, 0.72}, {2.30, 0.60}},
              {{1.10, 0.905}, {0.36, 1.375}}, {{-2.16, 0.945}, {-1.78, 1.385}}, 1.465, 1.42, -1.24, {0.86, -0.18, -0.98}, false};
    case CarKind::Van:
      return {2.33, 1.80, {{-2.33, 1.06}, {-2.27, 1.10}, {0.9, 1.10}, {1.42, 1.08}, {1.90, 0.98}, {2.20, 0.84}, {2.33, 0.68}},
              {{1.46, 1.075}, {0.86, 1.83}}, {{-2.25, 1.10}, {-2.14, 1.86}}, 1.935, 1.52, -1.35, {1.18, 0.12, -0.98}, true};
    default: // a saloon
      return {2.26, 1.70, {{-2.26, 0.84}, {-2.14, 0.94}, {-1.50, 0.965}, {-0.6, 0.94}, {0.7, 0.91}, {1.02, 0.90}, {1.66, 0.81}, {2.08, 0.71}, {2.26, 0.59}},
              {{1.05, 0.895}, {0.32, 1.335}}, {{-1.56, 0.962}, {-0.92, 1.335}}, 1.412, 1.38, -1.26, {0.80, -0.22, -1.02}, false};
  }
}

constexpr double kLast = 0.15; // the sides end this far from the tips: from there the corners go round
constexpr double kRoofEdge = 0.045; // the edges of the roof lie this far below its middle
constexpr double kTyre = 0.305, kArch = 0.352, kSill = 0.19;

/** One car being built: its place, its paint and the surfaces of its body as functions. */
struct Builder {
  Piece& p;
  const Car& car;
  Shape b;
  double cosT, sinT, nose;
  float paint[3], dust = 0;
  Builder(Piece& piece, const Car& c) : p(piece), car(c), b(ShapeOf(c.kind)), nose(c.nose) {
    const double t = bays::CarTurn(c);
    cosT = std::cos(t) * nose; sinT = std::sin(t) * nose;
  }
  double Rand(uint32_t salt) const { return (Hash(car.look, salt, 131) & 0xFFFFFF) / 16777216.0; }

  V3 Place(V3 q) const { return {car.x + q.x * cosT - q.z * sinT, q.y, car.z + q.x * sinT + q.z * cosT}; }
  V3 Turn(V3 n) const { return {n.x * cosT - n.z * sinT, n.y, n.x * sinT + n.z * cosT}; }

  // ---- the body (x = s, z = l)
  double Half(double s) const { // half its width, drawn in towards both ends
    const double f = Unit((s - (b.half - 0.62)) / 0.62), r = Unit((-s - (b.half - 0.45)) / 0.45);
    return b.width / 2 * (1 - 0.17 * f * f * f - 0.11 * r * r * r);
  }
  double Sill(double s) const {
    double y = kSill + 0.05 * Unit((std::abs(s) - b.half + 0.5) / 0.5);
    for (double a : {b.front, b.rear}) { const double d = std::abs(s - a); if (d < kArch) y = std::max(y, kTyre + std::sqrt(kArch * kArch - d * d)); }
    return y;
  }
  static constexpr int kRowsUp = 6;
  /** The side at a station: rows from the sill to the top edge. */
  V3 Side(double s, int row, double sign) const {
    static const double inset[kRowsUp] = {0.040, 0.012, 0.0, 0.012, 0.040, 0.095};
    const double top = At(b.belt, s), low = Sill(s), bend = std::min(0.60, top - 0.18); // where the bonnet drops, the rows below give way
    const double at[kRowsUp] = {low, std::min(0.36, bend - 0.08), bend, top - 0.13, top - 0.035, top};
    const double y = std::min(top, std::max(at[row], low + 0.012 * row));
    return {s, y, sign * (Half(s) - inset[row])};
  }
  /** The side at a height, for what is laid on it. */
  V3 SideAt(double s, double y, double sign, double out) const {
    V3 a = Side(s, 0, sign);
    for (int r = 1; r < kRowsUp; ++r) {
      const V3 c = Side(s, r, sign);
      if (y <= c.y || r + 1 == kRowsUp) { const double t = c.y - a.y > 1e-6 ? Unit((y - a.y) / (c.y - a.y)) : 0; return {s, y, Mix(a.z, c.z, t) + sign * out}; }
      a = c;
    }
    return a;
  }
  /** Bumper and grille (end 1) or tail (end -1): bowed across, fullest at the bumper. */
  V3 End(double end, double l, double y, double out) const {
    const double s0 = b.half - 0.085, h = Half(b.half), across = l / h;
    const double full = y < 0.30 ? 0.050 : y < 0.52 ? 0.085 : 0.085 - 0.075 * Unit((y - 0.52) / 0.36);
    return {end * (s0 + full - 0.055 * across * across * across * across + out), y, l};
  }
  /** Outline of the cabin from the side: windscreen, roof, rear window. */
  double Cap(double s) const {
    if (s >= b.screen[1].first) return Mix(b.screen[1].second, b.screen[0].second, Unit((s - b.screen[1].first) / (b.screen[0].first - b.screen[1].first)));
    if (s <= b.back[1].first) return Mix(b.back[1].second, b.back[0].second, Unit((b.back[1].first - s) / (b.back[1].first - b.back[0].first)));
    const double t = (s - b.back[1].first) / (b.screen[1].first - b.back[1].first), base = Mix(b.back[1].second, b.screen[1].second, t);
    return base + (b.roof - base) * std::pow(std::sin(Unit(t) * 3.14159265358979), 0.6);
  }
  double CabinHalf(double s, double y) const { return Half(s) - 0.085 - std::max(0.0, y - At(b.belt, s)) * (b.panel ? 0.16 : 0.40); }
  /** Where the windscreen (end 1) or the rear window is at a height. */
  double GlassAt(double end, double y) const {
    const Pt *q = end > 0 ? b.screen : b.back;
    return Mix(q[0].first, q[1].first, Unit((y - q[0].second) / (q[1].second - q[0].second)));
  }
  /** The windscreen or rear window: `a` across from -1 to 1, `v` from foot to head. Bowed at its foot; its edges lie on the pillars. */
  V3 Pane(double end, double a, double v, double out) const {
    const Pt* q = end > 0 ? b.screen : b.back;
    const double s = Mix(q[0].first, q[1].first, v), y = Mix(q[0].second, q[1].second, v);
    return {s + end * (0.05 * (1 - a * a) * (1 - v) + out), y - kRoofEdge * a * a * a * a + 0.5 * out, a * CabinHalf(s, std::max(At(b.belt, s), y - kRoofEdge))};
  }

  // ---- drawing
  /** A smooth sheet of points, seen from the side `out` lies on. `tone` shades a point in the local frame. */
  void Sheet(Surface surface, const std::vector<std::vector<V3>>& g, V3 out, const std::function<void(Writer&, V3, V3)>& tone) {
    Writer w = W(p, surface);
    const size_t nu = g.size(), nv = g[0].size();
    std::vector<V3> n(nu * nv, V3{0, 0, 0}), cell((nu - 1) * (nv - 1));
    // a sheet has one front, whichever way it bends: the one that on the whole faces `out`
    double face = 0;
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j) {
        const V3 c = Cross(Sub(g[i + 1][j + 1], g[i][j]), Sub(g[i][j + 1], g[i + 1][j]));
        cell[i * (nv - 1) + j] = c;
        face += Dot(c, out);
      }
    const double way = face < 0 ? -1 : 1;
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j) {
        const V3 c = cell[i * (nv - 1) + j];
        for (size_t q : {i * nv + j, i * nv + j + 1, (i + 1) * nv + j, (i + 1) * nv + j + 1}) n[q] = {n[q].x + way * c.x, n[q].y + way * c.y, n[q].z + way * c.z};
      }
    const V3 ends = Sub(g[0][nv - 1], g[nu - 1][nv - 1]);
    if (nu > 3 && Dot(ends, ends) < 1e-12) // it closes on itself
      for (size_t j = 0; j < nv; ++j) { V3 &a = n[j], &b2 = n[(nu - 1) * nv + j]; a = b2 = {a.x + b2.x, a.y + b2.y, a.z + b2.z}; }
    const uint32_t base = static_cast<uint32_t>(w.b.Verts());
    for (size_t i = 0; i < nu; ++i) {
      double run = 0;
      for (size_t j = 0; j < nv; ++j) {
        if (j) { const V3 d = Sub(g[i][j], g[i][j - 1]); run += std::sqrt(Dot(d, d)); }
        const V3 nn = Norm(n[i * nv + j]);
        tone(w, g[i][j], nn);
        w.Push(Place(g[i][j]), Turn(nn), g[i][j].x + 3 * Rand(1), run + 3 * Rand(2));
      }
    }
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j) {
        const uint32_t a = base + static_cast<uint32_t>(i * nv + j), c = a + static_cast<uint32_t>(nv);
        const V3 f = cell[i * (nv - 1) + j];
        if (Dot(f, f) < 1e-14) continue; // closed up to nothing, as at the corners of the cabin
        const V3 A = g[i][j], C = g[i + 1][j + 1];
        // each triangle on its own: a sheet may narrow to a point on one side
        const auto tri = [&](uint32_t i0, uint32_t i1, uint32_t i2, V3 p0, V3 p1, V3 p2) {
          const V3 t = Cross(Sub(p1, p0), Sub(p2, p0));
          if (Dot(t, t) < 1e-14) return;
          if (Dot(t, f) * way > 0) w.b.idx.insert(w.b.idx.end(), {i0, i1, i2});
          else w.b.idx.insert(w.b.idx.end(), {i0, i2, i1});
        };
        tri(a, c, c + 1, A, g[i + 1][j], C);
        tri(a, c + 1, a + 1, A, C, g[i][j + 1]);
      }
  }
  /** Points of a sheet from a function of two parameters, each from 0 to 1. */
  static std::vector<std::vector<V3>> Grid(int nu, int nv, const std::function<V3(double, double)>& f) {
    std::vector<std::vector<V3>> g(static_cast<size_t>(nu) + 1);
    for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) g[static_cast<size_t>(i)].push_back(f(static_cast<double>(i) / nu, static_cast<double>(j) / nv));
    return g;
  }
  /** Paint: dusty wherever dust can lie, dirty along the sills. */
  void Painted(Writer& w, V3 q, V3 n) const {
    const double lies = dust * (0.30 + 0.70 * Unit(n.y * 1.3)), dirt = Mix(0.45, 1.0, Unit((q.y - 0.18) / 0.34));
    w.r = static_cast<float>(Mix(paint[0], 0.235, lies) * dirt);
    w.g = static_cast<float>(Mix(paint[1], 0.215, lies) * dirt);
    w.bl = static_cast<float>(Mix(paint[2], 0.185, lies) * dirt);
  }
  static std::function<void(Writer&, V3, V3)> Plain(double r, double g, double bl) {
    return [=](Writer& w, V3, V3) { w.r = static_cast<float>(r); w.g = static_cast<float>(g); w.bl = static_cast<float>(bl); };
  }
  /** Panes: nearly black inside, dust on what faces up. */
  std::function<void(Writer&, V3, V3)> Glazed() const {
    return [this](Writer& w, V3, V3 n) {
      const double k = dust * (0.16 + 0.55 * Unit(n.y));
      w.r = static_cast<float>(Mix(0.020, 0.21, k)); w.g = static_cast<float>(Mix(0.024, 0.20, k)); w.bl = static_cast<float>(Mix(0.026, 0.175, k));
    };
  }
  std::function<void(Writer&, V3, V3)> Body() const { return [this](Writer& w, V3 q, V3 n) { Painted(w, q, n); }; }

  void Shell() {
    std::vector<double> at;
    for (double s = -b.half + kLast; s < b.half - kLast; s += 0.36) at.push_back(s);
    at.push_back(b.half - kLast);
    for (double a : {b.front, b.rear}) {
      for (int k = 0; k <= 8; ++k) at.push_back(a + kArch * std::cos(3.14159265358979 * k / 8));
      at.push_back(a - kArch - 0.004); at.push_back(a + kArch + 0.004);
    }
    for (const Pt& q : b.belt) if (std::abs(q.first) < b.half - kLast) at.push_back(q.first);
    std::sort(at.begin(), at.end());
    // stations close together add nothing, except the two that make an arch's edge
    std::vector<double> use;
    const double last = b.half - kLast;
    for (double s : at) if (use.empty() || s - use.back() > 0.035 || std::abs(std::abs(s - (std::abs(s - b.front) < 1 ? b.front : b.rear)) - kArch) < 0.005) if (use.empty() || s - use.back() > 0.002) if (last - s > 0.035) use.push_back(s);
    use.push_back(last);
    for (double sign : {-1.0, 1.0}) {
      std::vector<std::vector<V3>> g;
      for (double s : use) { g.emplace_back(); for (int r = 0; r < kRowsUp; ++r) g.back().push_back(Side(s, r, sign)); }
      Sheet(Surface::CarPaint, g, {0, 0.05, sign}, Body());
      // the arches, black inside
      for (double a : {b.front, b.rear})
        Sheet(Surface::CarTrim, Grid(10, 1, [&](double u, double v) { // and down to the sill at either end
          const double t = 3.14159265358979 * std::min(1.0, std::max(0.0, (u * 10 - 1) / 8)), s = a + kArch * std::cos(t);
          return V3{s, u < 0.05 || u > 0.95 ? kSill - 0.004 : kTyre + kArch * std::sin(t), sign * (Half(s) - 0.035 - 0.32 * v)};
        }), {0, -1, 0}, Plain(0.012, 0.012, 0.012));
    }
    // bonnet, scuttle and boot in one, from edge to edge
    std::vector<std::vector<V3>> g;
    for (double s : use) {
      if (std::abs(std::abs(s - (std::abs(s - b.front) < 1 ? b.front : b.rear)) - kArch) < 0.005) continue;
      g.emplace_back();
      const double top = At(b.belt, s), h = Half(s) - 0.095;
      for (int k = -3; k <= 3; ++k) g.back().push_back({s, top + 0.026 * (1 - (k / 3.0) * (k / 3.0)), h * k / 3});
    }
    Sheet(Surface::CarPaint, g, {0, 1, 0}, Body());
    // both ends
    for (double end : {1.0, -1.0}) {
      const double top = At(b.belt, end * b.half), h = Half(b.half * end);
      Sheet(Surface::CarPaint, Grid(8, 6, [&](double u, double v) { return End(end, Mix(-h, h, u) * 0.985, Mix(0.235, top + 0.02 * (1 - std::pow(2 * u - 1, 2)), v), 0); }), {end, 0, 0}, Body());
      // round the corners, from the sides' last station
      for (double sign : {-1.0, 1.0}) {
        const double s1 = end * (b.half - kLast), low = Side(s1, 0, sign).y, high = Side(s1, kRowsUp - 1, sign).y;
        std::vector<std::vector<V3>> g2(4);
        for (int k = 0; k < 4; ++k)
          for (int r = 0; r < kRowsUp; ++r) {
            const V3 a = Side(s1, r, sign), c = End(end, sign * h * 0.985, Mix(0.235, top, (a.y - low) / (high - low)), 0);
            const double u = k / 3.0, round = r + 1 < kRowsUp ? 0.028 * std::sin(3.14159265358979 * u) : 0.0;
            g2[static_cast<size_t>(k)].push_back({Mix(a.x, c.x, u) + end * round, Mix(a.y, c.y, u), Mix(a.z, c.z, u) + sign * round * 0.5});
          }
        Sheet(Surface::CarPaint, g2, {end * 0.6, 0, sign}, Body());
      }
      Sheet(Surface::CarPaint, Grid(8, 1, [&](double u, double v) {
        const double l = Mix(-h, h, u) * 0.985, s1 = end * (b.half - kLast), k = 1 - std::pow(2 * u - 1, 2);
        const V3 a{s1, At(b.belt, s1) + 0.026 * k, l * (Half(s1) - 0.095) / (h * 0.985)}, c = End(end, l, top + 0.02 * k, 0);
        return V3{Mix(a.x, c.x, v), Mix(a.y, c.y, v), Mix(a.z, c.z, v)};
      }), {0, 1, 0}, Body());
    }
  }

  void Cabin() {
    const double front = b.screen[0].first, rear = b.back[0].first;
    std::vector<double> at;
    for (int k = 0; k <= 4; ++k) { at.push_back(Mix(front, b.screen[1].first, k / 4.0)); at.push_back(Mix(rear, b.back[1].first, k / 4.0)); }
    for (int k = 1; k < 6; ++k) at.push_back(Mix(b.back[1].first, b.screen[1].first, k / 6.0));
    std::sort(at.begin(), at.end());
    const auto top = [&](double s) { return std::max(At(b.belt, s), Cap(s) - kRoofEdge); };
    for (double sign : {-1.0, 1.0}) {
      std::vector<std::vector<V3>> g;
      for (double s : at) { g.emplace_back(); for (int r = 0; r <= 2; ++r) { const double y = Mix(At(b.belt, s) - 0.01, top(s), r / 2.0); g.back().push_back({s, y, sign * CabinHalf(s, y)}); } }
      Sheet(Surface::CarPaint, g, {0, 0.1, sign}, Body());
      // side windows, between the pillars
      const auto window = [&](double from, double to) {
        const double y0 = At(b.belt, (from + to) / 2) + 0.035, y1 = std::min(b.screen[1].second, b.back[1].second) - kRoofEdge - 0.02;
        Sheet(Surface::CarGlass, Grid(3, 3, [&](double u, double v) {
          const double y = Mix(y0, y1, v), lo = std::max(from, GlassAt(-1, y) + 0.13), hi = std::min(to, GlassAt(1, y) - 0.10);
          const double s = Mix(lo, std::max(lo, hi), u);
          return V3{s, y, sign * (CabinHalf(s, y) + 0.005)};
        }), {0, 0.1, sign}, Glazed());
      };
      window(b.doors[1] + 0.04, front);
      if (!b.panel) {
        window(b.doors[2] - 0.10, b.doors[1] - 0.04);
        if (car.kind == CarKind::Estate) window(rear, b.doors[2] - 0.17);
      }
    }
    Sheet(Surface::CarPaint, Grid(6, 6, [&](double u, double v) {
      const double s = Mix(b.back[1].first, b.screen[1].first, u), l = 2 * v - 1, h = CabinHalf(s, top(s));
      return V3{s, Cap(s) - kRoofEdge * l * l * l * l, l * h};
    }), {0, 1, 0}, Body());
    for (double end : {1.0, -1.0}) {
      const auto pane = [&](double in, double low, double high, double out) {
        return Grid(6, 4, [&, in, low, high, out](double u, double v) { return Pane(end, (2 * u - 1) * in, Mix(low, high, v), out); });
      };
      Sheet(Surface::CarPaint, pane(1, 0, 1, 0), {end, 0.6, 0}, Body());
      Sheet(Surface::CarGlass, pane(0.89, 0.09, 0.90, 0.006), {end, 0.6, 0}, Glazed());
    }
  }

  /** A strip over the side, from one height to another at one place. */
  void Seam(double s, double y0, double y1, double sign, double wide = 0.007) {
    std::vector<double> ys{y0}; // it bends where the side does
    for (int r = 1; r + 1 < kRowsUp; ++r) if (const double y = Side(s, r, 1).y; y > ys.back() + 0.01 && y < y1 - 0.01) ys.push_back(y);
    ys.push_back(y1);
    std::vector<std::vector<V3>> g(2);
    for (int k = 0; k < 2; ++k) for (double y : ys) g[static_cast<size_t>(k)].push_back(SideAt(s + (k - 0.5) * wide, y, sign, 0.003));
    Sheet(Surface::CarTrim, g, {0, 0, sign}, Plain(0.010, 0.010, 0.010));
  }
  /** A panel on an end: from a to b across (shares of its half width), y0 to y1. */
  void OnEnd(Surface surface, double end, double a, double c, double y0, double y1, double out, const std::function<void(Writer&, V3, V3)>& tone) {
    const double h = Half(end * b.half) * 0.985;
    Sheet(surface, Grid(3, 2, [&](double u, double v) { return End(end, Mix(a, c, u) * h, Mix(y0, y1, v), out); }), {end, 0, 0}, tone);
  }

  void Details() {
    const auto black = Plain(0.016, 0.016, 0.016);
    const double noseTop = At(b.belt, b.half), tailTop = At(b.belt, -b.half);
    for (double sign : {-1.0, 1.0}) {
      for (int k = 0; k < (b.panel ? 2 : 3); ++k) {
        const double s = b.doors[k], low = std::max(0.27, Sill(s) + 0.01);
        Seam(s, low, At(b.belt, s) - 0.008, sign);
      }
      if (b.panel) Seam(b.doors[2], std::max(0.27, Sill(b.doors[2]) + 0.01), At(b.belt, b.doors[2]) - 0.008, sign);
      // a rubbing strip between the wheels, and door handles
      Sheet(Surface::CarTrim, Grid(10, 1, [&](double u, double v) { return SideAt(Mix(b.rear + kArch + 0.04, b.front - kArch - 0.04, u), 0.475 + 0.045 * v, sign, 0.007); }), {0, 0, sign}, black);
      for (int k = 1; k < (b.panel ? 2 : 3); ++k)
        Sheet(Surface::CarTrim, Grid(1, 1, [&](double u, double v) { return SideAt(b.doors[k] + 0.06 + 0.15 * u, At(b.belt, b.doors[k]) - 0.15 + 0.028 * v, sign, 0.014); }), {0, 0, sign}, black);
      // lamps
      OnEnd(Surface::CarGlass, 1, sign * 0.50, sign * 0.93, noseTop - 0.135, noseTop - 0.022, 0.006, Plain(0.26, 0.26, 0.24));
      OnEnd(Surface::CarGlass, 1, sign * 0.935, sign * 0.99, noseTop - 0.13, noseTop - 0.03, 0.006, Plain(0.24, 0.10, 0.02));
      if (b.panel) OnEnd(Surface::CarGlass, -1, sign * 0.84, sign * 0.98, 0.62, tailTop - 0.04, 0.006, Plain(0.11, 0.008, 0.008));
      else {
        OnEnd(Surface::CarGlass, -1, sign * 0.56, sign * 0.97, tailTop - 0.20, tailTop - 0.075, 0.006, Plain(0.11, 0.008, 0.008));
        OnEnd(Surface::CarGlass, -1, sign * 0.56, sign * 0.72, tailTop - 0.235, tailTop - 0.20, 0.006, Plain(0.20, 0.19, 0.17));
      }
      // mirrors
      const double s = b.screen[0].first - 0.26, y = At(b.belt, s) + 0.10, l0 = CabinHalf(s, y), l1 = bays::SizeOf(car.kind).width / 2 - 0.004;
      const auto box = [&](double x0, double x1, double y0, double y1, double z0, double z1) {
        const V3 c[8] = {{x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
        const int f[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {3, 2, 6, 7}, {0, 3, 7, 4}, {1, 2, 6, 5}};
        const V3 n[6] = {{0, 0, -1}, {0, 0, 1}, {0, -1, 0}, {0, 1, 0}, {-1, 0, 0}, {1, 0, 0}};
        Writer w = W(p, Surface::CarTrim);
        for (int q = 0; q < 6; ++q) {
          const V3 nn = n[q];
          w.r = w.g = w.bl = static_cast<float>(0.016 + 0.10 * dust * Unit(nn.y));
          w.Quad(Place(c[f[q][0]]), Place(c[f[q][1]]), Place(c[f[q][2]]), Place(c[f[q][3]]), Turn(nn));
        }
      };
      box(s - 0.045, s + 0.045, y - 0.055, y + 0.055, std::min(sign * (l0 + 0.03), sign * l1), std::max(sign * (l0 + 0.03), sign * l1));
      box(s - 0.02, s + 0.02, y - 0.05, y - 0.01, std::min(sign * (l0 - 0.02), sign * (l0 + 0.03)), std::max(sign * (l0 - 0.02), sign * (l0 + 0.03)));
    }
    OnEnd(Surface::CarTrim, 1, -0.44, 0.44, noseTop - 0.125, noseTop - 0.035, 0.006, black);
    OnEnd(Surface::CarTrim, 1, -0.62, 0.62, 0.262, 0.335, 0.006, black);
    // bumpers: black plastic along their middles; blank plates
    for (double end : {1.0, -1.0}) {
      OnEnd(Surface::CarTrim, end, -0.99, -0.34, 0.395, 0.465, 0.008, black);
      OnEnd(Surface::CarTrim, end, 0.34, 0.99, 0.395, 0.465, 0.008, black);
      OnEnd(Surface::CarTrim, end, -0.32, 0.32, 0.365, 0.485, 0.008, black);
      OnEnd(Surface::CarTrim, end, -0.30, 0.30, 0.375, 0.475, 0.011, Plain(0.30, 0.30, 0.27));
    }
    if (b.panel) { // the seam between the back doors
      const double h = Half(-b.half) * 0.985;
      Sheet(Surface::CarTrim, Grid(1, 3, [&](double u, double v) { return End(-1, (u - 0.5) * 0.008, Mix(0.50, tailTop, v), 0.003); }), {-1, 0, 0}, black);
      (void)h;
    } else { // the edges of bonnet and boot
      for (double sign : {-1.0, 1.0})
        Sheet(Surface::CarTrim, Grid(5, 1, [&](double u, double v) {
          const double s = Mix(b.screen[0].first + 0.12, b.half - 0.06, u), h = Half(s) - 0.095, l = h * 0.90 + 0.006 * (v - 0.5);
          return V3{s, At(b.belt, s) + 0.026 * (1 - 0.81) + 0.003, sign * l};
        }), {0, 1, 0}, Plain(0.012, 0.012, 0.012));
    }
  }

  void Wheels() {
    const int n = (RoundEnough(kTyre, 16) + 15) / 16 * 16;
    static const double tyre[7][2] = {{0.20, -0.09}, {kTyre - 0.02, -0.088}, {kTyre, -0.062}, {kTyre, 0.062}, {kTyre - 0.02, 0.086}, {0.225, 0.093}, {0.203, 0.082}};
    static const double rim[5][2] = {{0.203, 0.082}, {0.192, 0.056}, {0.100, 0.052}, {0.055, 0.064}, {0.0, 0.066}};
    const bool bare = Rand(3) < 0.25; // no covers: rusty steel
    const double steer = Rand(4) < 0.35 ? (Rand(5) - 0.5) * 0.9 : 0;
    for (double axle : {b.front, b.rear})
      for (double sign : {-1.0, 1.0}) {
        const double turn = axle > 0 ? steer : 0, l0 = Half(axle) - 0.115;
        const auto at = [&](double r, double out, double t) {
          const double s = r * std::cos(t);
          return V3{axle + s * std::cos(turn) - sign * out * std::sin(turn), std::max(0.0, kTyre + r * std::sin(t)), sign * l0 + s * std::sin(turn) + sign * out * std::cos(turn)};
        };
        const auto ring = [&](Surface surface, const double (*q)[2], int rows, bool face) {
          Writer w = W(p, surface);
          for (int j = 0; j + 1 < rows; ++j)
            for (int i = 0; i < n; ++i) {
              const double t0 = 2 * 3.14159265358979 * i / n, t1 = 2 * 3.14159265358979 * (i + 1) / n;
              const V3 a = at(q[j][0], q[j][1], t0), c = at(q[j][0], q[j][1], t1), d = at(q[j + 1][0], q[j + 1][1], t1), e = at(q[j + 1][0], q[j + 1][1], t0);
              const V3 hub = at(0, face ? -0.4 : j == 5 ? -0.1 : 0, 0); // the last ring of the tyre turns in, to the rim
              if (face) {
                const bool slot = j == 1 && i * 16 / n % 2 == 0;
                const double k = slot ? 0.02 : bare ? 0.10 : 0.30 - 0.10 * dust;
                w.r = static_cast<float>(k); w.g = static_cast<float>(k * (bare ? 0.62 : 0.98)); w.bl = static_cast<float>(k * (bare ? 0.42 : 0.94));
              } else w.r = w.g = w.bl = static_cast<float>(0.022 + 0.035 * dust);
              // smooth round the wheel, an edge between two rings
              V3 mid{(a.x + c.x + d.x + e.x) / 4, (a.y + c.y + d.y + e.y) / 4, (a.z + c.z + d.z + e.z) / 4};
              V3 f = Cross(Sub(d, a), Sub(e, c));
              if (Dot(f, f) < 1e-16) f = Cross(Sub(c, a), Sub(e, a));
              if (Dot(f, f) < 1e-16) continue;
              f = Norm(f);
              if (Dot(f, Sub(mid, hub)) < 0) f = {-f.x, -f.y, -f.z};
              if (Dot(Cross(Sub(c, a), Sub(d, a)), Cross(Sub(c, a), Sub(d, a))) < 1e-16) { w.Quad(Place(a), Place(d), Place(e), Place(e), Turn(f)); w.b.idx.resize(w.b.idx.size() - 3); }
              else if (j + 2 == rows && face) { w.Quad(Place(a), Place(c), Place(d), Place(d), Turn(f)); w.b.idx.resize(w.b.idx.size() - 3); }
              else {
                const uint32_t first = static_cast<uint32_t>(w.b.Verts());
                w.Quad(Place(a), Place(c), Place(d), Place(e), Turn(f));
                // round the wheel its tread and its rim are smooth: each corner faces along its own spoke
                const auto spoke = [&](double t) { return Norm(Sub(at(1, 0, t), at(0, 0, t))); };
                const V3 m = spoke((t0 + t1) / 2);
                const double k = Dot(f, m);
                for (uint32_t v = 0; v < 4; ++v) {
                  const V3 r = spoke(v == 1 || v == 2 ? t1 : t0), g = Turn(Norm({f.x + (r.x - m.x) * k, f.y + (r.y - m.y) * k, f.z + (r.z - m.z) * k}));
                  float* to = &w.b.nrm[(first + v) * 3];
                  to[0] = static_cast<float>(g.x); to[1] = static_cast<float>(g.y); to[2] = static_cast<float>(g.z);
                }
              }
            }
        };
        ring(Surface::CarTrim, tyre, 7, false);
        ring(Surface::CarTrim, rim, 5, true);
      }
  }

  /** A cloth over a saloon, down to just above the floor, in folds along its hem. */
  void Cover() {
    static const float cloth[4][3] = {{0.20f, 0.22f, 0.24f}, {0.27f, 0.245f, 0.19f}, {0.085f, 0.115f, 0.095f}, {0.12f, 0.135f, 0.17f}};
    const float* dye = cloth[static_cast<int>(Rand(6) * 4) % 4];
    constexpr int round = 64, rows = 12;
    static const double part[rows + 1] = {0, 0.22, 0.42, 0.58, 0.70, 0.80, 0.88, 0.94, 0.98, 1, 1, 1, 1};
    static const double drop[rows + 1] = {1, 1, 1, 1, 1, 1, 1, 0.985, 0.95, 0.87, 0.60, 0.30, 0.0};
    const double a = bays::SizeOf(car.kind).length / 2 - 0.065, c = bays::SizeOf(car.kind).width / 2 - 0.065, shift = 6 * Rand(7);
    // its hem: a box with round corners, in even steps
    std::vector<V3> hem;
    std::vector<double> run{0};
    for (int k = 0; k <= 720; ++k) {
      const double t = 2 * 3.14159265358979 * k / 720, ct = std::cos(t), st = std::sin(t);
      hem.push_back({a * std::copysign(std::pow(std::abs(ct), 0.4), ct), 0, c * std::copysign(std::pow(std::abs(st), 0.4), st)});
      if (k) { const V3 d = Sub(hem[static_cast<size_t>(k)], hem[static_cast<size_t>(k) - 1]); run.push_back(run.back() + std::sqrt(Dot(d, d))); }
    }
    std::vector<std::vector<V3>> g;
    size_t k0 = 0;
    for (int i = 0; i <= round; ++i) {
      const double want = run.back() * (i % round) / round, turn = 2 * 3.14159265358979 * (i % round) / round;
      if (i == round) k0 = 0;
      while (k0 + 2 < run.size() && run[k0 + 1] < want) ++k0;
      const double t = (want - run[k0]) / (run[k0 + 1] - run[k0]), hs = Mix(hem[k0].x, hem[k0 + 1].x, t), hl = Mix(hem[k0].z, hem[k0 + 1].z, t);
      g.emplace_back();
      for (int j = 0; j <= rows; ++j) {
        const double fall = 1 - drop[j], fold = std::max(0.0, fall - 0.1) * (0.022 * std::sin(17 * turn + shift) + 0.013 * std::sin(29 * turn + 2 * shift));
        const double q = std::hypot(hs, hl), s = hs * part[j] + hs / q * fold, l = hl * part[j] + hl / q * fold;
        // the car under it, its corners softened by the cloth
        const double cabin = Unit((c - 0.05 - std::abs(l)) / 0.34), hump = Unit((s - b.back[0].first + 0.10) / 0.75) * Unit((b.screen[0].first + 0.12 - s) / 0.85);
        const double soft = hump * hump * (3 - 2 * hump) * std::min(1.0, 1.25 * cabin * (2 - cabin));
        const double under = Mix(At(b.belt, std::max(-b.half + 0.2, std::min(b.half - 0.2, s))) + 0.02, b.roof + 0.025, Unit(soft));
        g.back().push_back({s, Mix(0.055 + 0.025 * std::sin(5 * turn + shift), under, drop[j]), l});
      }
    }
    Sheet(Surface::CarTrim, g, {0, 1, 0}, [&](Writer& w, V3 q, V3 n) {
      const double lies = dust * 0.8 * Unit(n.y), dirt = Mix(0.55, 1.0, Unit((q.y - 0.05) / 0.4));
      w.r = static_cast<float>(Mix(dye[0], 0.23, lies) * dirt); w.g = static_cast<float>(Mix(dye[1], 0.21, lies) * dirt); w.bl = static_cast<float>(Mix(dye[2], 0.18, lies) * dirt);
    });
  }

  void Build() {
    static const float colours[11][3] = {{0.47f, 0.46f, 0.43f}, {0.47f, 0.46f, 0.43f}, {0.27f, 0.28f, 0.28f}, {0.27f, 0.28f, 0.28f}, {0.11f, 0.115f, 0.12f}, {0.022f, 0.022f, 0.024f},
                                         {0.022f, 0.040f, 0.105f}, {0.150f, 0.020f, 0.020f}, {0.024f, 0.075f, 0.048f}, {0.31f, 0.265f, 0.18f}, {0.12f, 0.20f, 0.26f}};
    const float* k = colours[static_cast<int>(Rand(8) * 11) % 11];
    for (int i = 0; i < 3; ++i) paint[i] = k[i];
    dust = static_cast<float>(0.35 + 0.55 * Rand(9));
    if (car.kind == CarKind::Covered) { Cover(); return; }
    Shell();
    Cabin();
    Details();
    Wheels();
  }
};

} // namespace

void CarPiece(Piece& p, const Car& c) {
  Collide(p, CarRect(c), 0, bays::SizeOf(c.kind).height);
  Builder(p, c).Build();
}

} // namespace mesh
} // namespace yr
