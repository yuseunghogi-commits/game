// The cars left in Level 1's stalls, on the drives of Level 6 and in the mud of Level 9: ordinary ones of about thirty years ago,
// no make in particular, under years of dust, some under a cover.
//
// A body is one skin from its sills to the middle of its roof, drawn for its right half and mirrored. Seen from above every level of
// it is a rounded oblong; a column is a place round that, a row a level. What is let into it (lamps, grille, panes) leaves out the
// meshes it takes up and brings its own depth; what lies on it (seams, strips, plates) follows the same skin a hair above it.
// Local frame: x = s towards the nose, y up, z = l to the car's right hand side.
#include "Core/YRBays.h"
#include "YRPlanMeshParts.h"

#include <functional>
#include <memory>
#include <mutex>

namespace yr {
namespace mesh {

using namespace parts;

namespace {

using Pt = std::pair<double, double>;
using Curve = std::vector<Pt>;
constexpr double kHalfTurn = 3.14159265358979323846;

double Mix(double a, double b, double t) { return a + (b - a) * t; }
V3 Mix(V3 a, V3 b, double t) { return {Mix(a.x, b.x, t), Mix(a.y, b.y, t), Mix(a.z, b.z, t)}; }
double Unit(double x) { return std::min(1.0, std::max(0.0, x)); }
double Ease(double a, double b, double x) { const double t = Unit((x - a) / (b - a)); return t * t * (3 - 2 * t); }

/** A line through points (x ascending) without a corner and without a bump between two of them. */
double At(const Curve& c, double x) {
  if (x <= c.front().first) return c.front().second;
  if (x >= c.back().first) return c.back().second;
  size_t i = 0;
  while (x > c[i + 1].first) ++i;
  const auto slope = [&](size_t k) { return (c[k + 1].second - c[k].second) / (c[k + 1].first - c[k].first); };
  const auto lean = [&](size_t k) { // at a point: the mean of both sides, nothing at a crest
    if (k == 0) return slope(0);
    if (k + 1 == c.size()) return slope(k - 1);
    const double a = slope(k - 1), b = slope(k);
    return a * b <= 0 ? 0.0 : 2 * a * b / (a + b);
  };
  const double h = c[i + 1].first - c[i].first, t = (x - c[i].first) / h, u = 1 - t;
  return c[i].second * u * u * (1 + 2 * t) + c[i + 1].second * t * t * (3 - 2 * t) + h * t * u * (lean(i) * u - lean(i + 1) * t);
}

/** A place round a level: on an end (1 nose, -1 tail) the share `v` of its half width, on a side (0) of its half length. */
struct Col { int end; double v; };
double KeyOf(Col c) { return c.end > 0 ? c.v : c.end < 0 ? 4 - c.v : 2 - c.v; } // rises from the middle of the nose round to that of the tail

/** A level seen from above: a rounded oblong. */
struct Oval {
  double mid, half, wide, nose, tail; // its middle, half its length and width, how square its two ends are
  double Power(double v) const { return v >= 0 ? nose : tail; }
  plan::P2 At(Col c) const { // x = s, z = l, the right half
    if (c.end) { const double n = c.end > 0 ? nose : tail; return {mid + c.end * half * std::pow(std::max(0.0, 1 - std::pow(c.v, n)), 1 / n), wide * c.v}; }
    const double n = Power(c.v);
    return {mid + half * c.v, wide * std::pow(std::max(0.0, 1 - std::pow(std::abs(c.v), n)), 1 / n)};
  }
  plan::P2 Out(Col c) const {
    const plan::P2 p = At(c);
    const double x = (p.x - mid) / half, z = p.z / wide, n = Power(x), a = std::copysign(std::pow(std::abs(x), n - 1), x) / half, b = std::pow(z, n - 1) / wide, l = std::hypot(a, b);
    return {a / l, b / l};
  }
};

struct Shape {
  double half, wide;                // half the length; half the body's width without its mirrors
  double nose, tail;                // how square it is seen from above
  Curve belt;                       // the bonnet, the line under the windows, the boot
  Pt screen[2], back[2];            // windscreen and rear window in the middle: foot and head
  double roof, head;                // its highest point; half its width
  double front, rear;               // the axles
  double doors[3];                  // seams: ahead of the front door, behind it, behind the rear one
  double last;                      // where the rearmost side window ends: share of the cabin's half length
  Col lamp[2]; int lampRows[2];     // the tail lamps: from, to; and between which rows of the upper body
  bool panel;                       // no windows behind the front doors
};

Shape ShapeOf(CarKind k) {
  switch (k) {
    case CarKind::Hatchback:
      return {1.965, 0.83, 4.0, 5.4, {{-1.965, 0.925}, {-1.88, 0.962}, {-0.9, 0.955}, {0.6, 0.925}, {0.95, 0.912}, {1.35, 0.862}, {1.68, 0.788}, {1.85, 0.735}, {1.965, 0.685}},
              {{0.98, 0}, {0.26, 1.385}}, {{-1.78, 0}, {-1.33, 1.385}}, 1.452, 0.565, 1.22, -1.23, {0.74, -0.42, -1.02}, -0.70, {{0, -0.90}, {-1, 0.70}}, {3, 8}, false};
    case CarKind::Estate:
      return {2.290, 0.86, 4.2, 7.0, {{-2.290, 0.895}, {-2.20, 0.945}, {-1.2, 0.945}, {0.7, 0.908}, {1.06, 0.896}, {1.55, 0.848}, {1.95, 0.776}, {2.16, 0.718}, {2.290, 0.668}},
              {{1.12, 0}, {0.36, 1.375}}, {{-2.10, 0}, {-1.78, 1.385}}, 1.462, 0.60, 1.42, -1.24, {0.86, -0.18, -0.98}, -0.80, {{0, -0.945}, {-1, 0.66}}, {3, 8}, false};
    case CarKind::Van:
      return {2.320, 0.90, 4.4, 9.0, {{-2.320, 1.06}, {-2.27, 1.085}, {0.9, 1.085}, {1.42, 1.066}, {1.80, 0.995}, {2.05, 0.910}, {2.22, 0.830}, {2.320, 0.760}},
              {{1.52, 0}, {0.88, 1.83}}, {{-2.215, 0}, {-2.13, 1.85}}, 1.930, 0.76, 1.52, -1.35, {1.18, 0.12, -0.92}, -0.90, {{0, -0.925}, {-1, 0.85}}, {2, 8}, true};
    default: // a saloon
      return {2.250, 0.85, 4.2, 5.2, {{-2.250, 0.880}, {-2.14, 0.936}, {-1.90, 0.958}, {-1.50, 0.958}, {-0.6, 0.925}, {0.7, 0.895}, {1.05, 0.882}, {1.5, 0.836}, {1.9, 0.766}, {2.12, 0.706}, {2.250, 0.656}},
              {{1.08, 0}, {0.30, 1.340}}, {{-1.60, 0}, {-0.94, 1.340}}, 1.410, 0.575, 1.38, -1.26, {0.80, -0.22, -1.02}, -0.62, {{0, -0.875}, {-1, 0.54}}, {4, 7}, false};
  }
}

constexpr int kArchSteps = 20;
constexpr double kTyre = 0.305, kArch = 0.350, kSill = 0.19, kLedge = 0.47; // the top of the bumpers
constexpr double kEdge = 0.030, kGutter = 0.085;                            // the round edge of wings and bonnet; how far inside the body the windows stand

/** A level of the lower body: how far up it is between the sill and the bumpers' top or (`up`) from there to the edge, and how far in at either end. */
struct Row { double t; bool up; double nose, tail; };
constexpr int kLower = 6, kUpper = 10, kRound = 3, kDeck = 4;
constexpr Row kRows[kLower + kUpper] = {
    {0, false, .085, .075}, {.12, false, .045, .045}, {.36, false, .012, .012}, {.70, false, 0, 0}, {.94, false, .002, .002}, {1, false, .012, .010},
    {0, true, .042, .034}, {.05, true, .050, .038}, {.16, true, .052, .040}, {.30, true, .056, .042}, {.45, true, .060, .045}, {.60, true, .064, .048}, {.74, true, .069, .052}, {.87, true, .076, .057}, {.95, true, .084, .064}, {1, true, .092, .071}};
constexpr double kRounding[kRound][2] = {{.012, .005}, {.022, .014}, {kEdge, .032}}; // up, in
constexpr double kInward[kDeck] = {.16, .40, .70, 1};

/** A net of points on the right half: columns from the nose to the tail, rows upwards. */
struct Skin {
  int cols = 0, rows = 0;
  std::vector<V3> at, n;
  void Size(int c, int r) { cols = c; rows = r; at.assign(static_cast<size_t>(c * r), V3{0, 0, 0}); }
  V3& P(int i, int j) { return at[static_cast<size_t>(j * cols + i)]; }
  V3 P(int i, int j) const { return at[static_cast<size_t>(j * cols + i)]; }
  V3 N(int i, int j) const { return n[static_cast<size_t>(j * cols + i)]; }
  void Smooth() {
    n.assign(at.size(), V3{0, 0, 0});
    for (int j = 0; j + 1 < rows; ++j)
      for (int i = 0; i + 1 < cols; ++i) {
        const V3 c = Cross(Sub(P(i + 1, j + 1), P(i, j)), Sub(P(i + 1, j), P(i, j + 1)));
        for (const int k : {j * cols + i, j * cols + i + 1, (j + 1) * cols + i, (j + 1) * cols + i + 1}) n[static_cast<size_t>(k)] = Add(n[static_cast<size_t>(k)], c);
      }
    for (int j = 0; j < rows; ++j)
      for (int i = 0; i < cols; ++i) {
        V3& q = n[static_cast<size_t>(j * cols + i)];
        if (P(i, j).z < 1e-6) q.z = 0; // the other half goes on there
        q = Norm(q);
      }
  }
  /** Between its points, `out` above it. */
  V3 Spot(double i, double j, double out) const {
    const int a = std::min(cols - 2, std::max(0, static_cast<int>(i))), b = std::min(rows - 2, std::max(0, static_cast<int>(j)));
    const double u = i - a, v = j - b;
    const V3 p = Mix(Mix(P(a, b), P(a + 1, b), u), Mix(P(a, b + 1), P(a + 1, b + 1), u), v);
    return Add(p, Norm(Mix(Mix(N(a, b), N(a + 1, b), u), Mix(N(a, b + 1), N(a + 1, b + 1), u), v)), out);
  }
};
struct Hole { int i0, i1, j0, j1; bool Has(int i, int j) const { return i >= i0 && i < i1 && j >= j0 && j < j1; } };

using Tone = std::function<void(Writer&, V3, V3)>;
using Points = std::vector<std::vector<V3>>;

/** One car being built: its place, its paint and its body as nets. */
struct Builder {
  Piece& p;
  const Car& car;
  Shape b;
  Base o; // x towards the nose, y up, z to its right
  Tint paint{1, 1, 1};
  double dust = 0;
  bool darkBumpers = false;
  Oval plan0, base, eaves; // the lower body, the foot and the head of the windows
  Skin hull, cabin;
  std::vector<Col> cols;
  int lampIn = 0, lampMid = 0, lampOut = 0, grilleOut = 0, intakeOut = 0, plateOut = 0, tailIn = 0, tailOut = 0, tailPlate = 0, seam[3] = {0, 0, 0};
  int glass0 = 0, side0 = 0, side1 = 0, post = 0, side2 = 0, side3 = 0, side4 = 0, side5 = 0, glass1 = 0; // of the cabin
  static constexpr int kPanes = 10; // the rows of the cabin's sides; the roof's follow
  static constexpr double kUp[kPanes] = {0, .030, .078, .28, .48, .68, .865, .925, .965, 1}, kLining = .036;
  std::vector<Hole> hullHoles, cabinHoles;

  Builder(Piece& piece, const Car& c) : p(piece), car(c), b(ShapeOf(c.kind)) {}
  double Rand(uint32_t salt) const { return (Hash(car.look, salt, 131) & 0xFFFFFF) / 16777216.0; }
  V3 Place(V3 q, double sign = 1) const { return o.At(q.x, q.y, sign * q.z); }
  V3 Turn(V3 n, double sign = 1) const { return o.Dir(n.x, n.y, sign * n.z); }

  // ---- the body as numbers
  /** Bonnet, boot and the line between: how high at a place. */
  double DeckY(double s, double l) const { return At(b.belt, s) + 0.024 * (1 - l * l / (b.wide * b.wide)); }
  /** How far in the side is at a height. */
  double SideIn(double y, double top) const {
    static const Curve low{{.16, .078}, {.19, .054}, {.24, .030}, {.33, .009}, {.44, 0}}, high{{0, 0}, {.25, .002}, {.50, .007}, {.72, .016}, {.88, .028}, {1, .042}};
    return y < .44 ? At(low, y) : At(high, (y - .44) / (top - .44));
  }
  /** The edge of the wheel arch over a place, 0 beside it. */
  double Arch(double s) const {
    for (double a : {b.front, b.rear}) { const double d = std::abs(s - a); if (d < kArch) return kTyre + std::sqrt(kArch * kArch - d * d); }
    return 0;
  }
  V3 HullAt(Col c, int row) const {
    const plan::P2 q = plan0.At(c), n = plan0.Out(c);
    const double e = Ease(.10, .62, n.x * n.x), low = kSill + e * (n.x > 0 ? .02 : .06);
    const int r = std::min(row, kLower + kUpper - 1);
    const Row& k = kRows[r];
    double in = 0, y = 0, s = q.x, l = q.z;
    for (int turn = 0; turn < 2; ++turn) { // the height depends on the place, which depends on the height
      const double top = DeckY(s, l) - kEdge;
      y = k.up ? Mix(kLedge, top, k.t) : Mix(low, kLedge, k.t);
      const double arch = c.end ? 0 : Arch(q.x);
      y = std::max(y, arch);
      in = SideIn(y, top) * (1 - e) + (n.x > 0 ? k.nose : k.tail) * e;
      if (!c.end)
        for (double a : {b.front, b.rear}) { // the arches' lips stand out a little
          const double d = (std::hypot(q.x - a, y - kTyre) - kArch) / .045;
          if (y > .28) in -= .013 * std::exp(-d * d);
        }
      s = q.x - n.x * in; l = q.z - n.z * in;
    }
    if (row >= kLower + kUpper) { // round the edge
      const double* t = kRounding[row - kLower - kUpper];
      s -= n.x * t[1]; l -= n.z * t[1];
      y += t[0] + (row == kLower + kUpper + kRound - 1 ? DeckY(s, l) - kEdge - y : 0);
    }
    return {s, y, l};
  }
  /** Where the windows stand on the lower body, for a column of that. */
  plan::P2 Foot(Col c) const {
    const double s = plan0.At(c).x, x = (s - base.mid) / base.half, edge = .80;
    if (std::abs(x) <= edge && !c.end) return base.At({0, x});
    const int end = s > base.mid ? 1 : -1;
    // from the last straight place of the side round the corner to the middle of the pane, by the way it takes
    const double from = std::abs(base.mid + end * edge * base.half) / plan0.half, outer = std::pow(.5, 1 / plan0.Power(end)), corner = std::pow(.5, 1 / base.Power(end)); // where a side turns into an end
    const double share = c.end ? 1 - .72 * std::min(1.0, c.v / outer) : .28 * Unit((std::abs(c.v) - from) / std::max(1e-6, outer - from));
    static constexpr int kSteps = 40;
    const auto at = [&](double t) { return base.At(t < .5 ? Col{0, end * Mix(edge, corner, 2 * t)} : Col{end, corner * (2 - 2 * t)}); };
    double all = 0;
    std::vector<double> run{0};
    for (int k = 1; k <= kSteps; ++k) { const plan::P2 a = at((k - 1.0) / kSteps), d = at(static_cast<double>(k) / kSteps); all += std::hypot(d.x - a.x, d.z - a.z); run.push_back(all); }
    int k = 0;
    while (k + 2 <= kSteps && run[static_cast<size_t>(k) + 1] < share * all) ++k;
    const double a = run[static_cast<size_t>(k)], d = run[static_cast<size_t>(k) + 1];
    return at((k + Unit((share * all - a) / std::max(1e-9, d - a))) / kSteps);
  }
  V3 DeckAt(Col c, int row) const { // rows after the round edge
    const V3 e = HullAt(c, kLower + kUpper + kRound - 1);
    const plan::P2 f = Foot(c);
    const double t = kInward[row], s = Mix(e.x, f.x, t), l = Mix(e.z, f.z, t);
    return {s, DeckY(s, l), l};
  }
  /** The edge of the roof. */
  double EavesY(plan::P2 q) const {
    const double x = (q.x - eaves.mid) / eaves.half, ends = Mix(b.back[1].second, b.screen[1].second, (x + 1) / 2);
    return ends + (b.roof - .046 - ends) * std::max(0.0, 1 - x * x);
  }
  /** A place of the cabin: `u` from the foot of the windows to the edge of the roof. A column may stand elsewhere at its head. */
  V3 PaneAt(Col c0, Col c1, double u) const {
    const Oval at{Mix(base.mid, eaves.mid, u), Mix(base.half, eaves.half, u), Mix(base.wide, eaves.wide, .72 * u + .28 * u * u), base.nose, base.tail};
    const plan::P2 q = at.At({c0.end, Mix(c0.v, c1.v, u)}), a = base.At(c0), d = eaves.At(c1);
    return {q.x, Mix(DeckY(a.x, a.z), EavesY(d), u), q.z};
  }
  V3 RoofAt(Col c1, double q) const {
    const plan::P2 e = eaves.At(c1);
    const double y = EavesY(e), spine = eaves.mid + .60 * (e.x - eaves.mid);
    return {Mix(e.x, spine, q), y + .026 * (1 - std::exp(-q * eaves.wide / .030)) + (b.roof - .026 - y) * (1 - (1 - q) * (1 - q)), e.z * (1 - q)};
  }

  /** Inside the cabin's skin: the same shape a little smaller, so that it does not fold at the corners. */
  V3 Lined(int i, int j) const {
    const V3 q = cabin.P(i, j);
    const double u = j < kPanes ? kUp[j] : 1, mid = Mix(base.mid, eaves.mid, u), half = Mix(base.half, eaves.half, u), wide = Mix(base.wide, eaves.wide, u);
    return {mid + (q.x - mid) * (1 - kLining / half), q.y - kLining * Ease(5, 9, j), q.z * (1 - kLining / wide)};
  }

  int Index(Col c) const {
    int best = 0;
    for (size_t k = 0; k < cols.size(); ++k) if (std::abs(KeyOf(cols[k]) - KeyOf(c)) < std::abs(KeyOf(cols[static_cast<size_t>(best)]) - KeyOf(c))) best = static_cast<int>(k);
    return best;
  }
  void Nets() {
    plan0 = {0, b.half, b.wide, b.nose, b.tail};
    base = {(b.screen[0].first + b.back[0].first) / 2, (b.screen[0].first - b.back[0].first) / 2, b.wide - kGutter, 4.6, b.panel ? 9.0 : 5.5};
    eaves = {(b.screen[1].first + b.back[1].first) / 2, (b.screen[1].first - b.back[1].first) / 2, b.head, 4.6, b.panel ? 9.0 : 5.5};
    // ---- the lower body: what is let into it needs its edges, so do the arches and the seams
    const Col must[] = {{1, 0}, {1, .306}, {1, .365}, {1, .43}, {1, .80}, {0, .815}, {0, b.doors[0] / b.half}, {0, b.doors[1] / b.half}, {0, b.doors[2] / b.half}, b.lamp[0], b.lamp[1], {-1, .33}, {-1, 0}};
    cols.assign(std::begin(must), std::end(must));
    const auto also = [&](Col c, double apart) { for (const Col& q : cols) if (std::abs(KeyOf(q) - KeyOf(c)) < apart) return; cols.push_back(c); };
    for (double a : {b.front, b.rear}) {
      for (int k = 0; k <= kArchSteps; ++k) also({0, (a + kArch * std::cos(kHalfTurn * k / kArchSteps) * .99999) / b.half}, .0045);
      for (double e : {-1.0, 1.0}) cols.push_back({0, (a + e * (kArch + .004)) / b.half});
    }
    for (double v : {.10, .20, .54, .63, .72}) also({1, v}, .03);
    for (double v : {.11, .22, .44, .62, .74, .84}) also({-1, v}, .04);
    for (double s = -b.half * .86; s < b.half * .86; s += .24) also({0, s / b.half}, .11 / b.half);
    std::sort(cols.begin(), cols.end(), [](Col x, Col y) { return KeyOf(x) < KeyOf(y); });
    lampIn = Index({1, .43}); lampMid = Index({1, .80}); lampOut = Index({0, .815}); grilleOut = Index({1, .365}); intakeOut = Index({1, .43}); plateOut = Index({1, .306});
    tailOut = Index(b.lamp[0]); tailIn = Index(b.lamp[1]); tailPlate = Index({-1, .33});
    for (int k = 0; k < 3; ++k) seam[k] = Index({0, b.doors[k] / b.half});
    hull.Size(static_cast<int>(cols.size()), kLower + kUpper + kRound + kDeck);
    for (int i = 0; i < hull.cols; ++i)
      for (int j = 0; j < hull.rows; ++j) hull.P(i, j) = j < kLower + kUpper + kRound ? HullAt(cols[static_cast<size_t>(i)], j) : DeckAt(cols[static_cast<size_t>(i)], j - kLower - kUpper - kRound);
    hull.Smooth();
    // ---- the cabin
    std::vector<std::pair<Col, Col>> up; // foot and head of every column
    const auto end = [&](int e, double v) { up.push_back({{e, v}, {e, v}}); };
    const auto side = [&](double x0, double x1) { up.push_back({{0, x0}, {0, x1}}); return static_cast<int>(up.size()) - 1; };
    const auto across = [&](double x0, double x1, int n) { const Pt a{up.back().first.v, up.back().second.v}; for (int k = 1; k <= n; ++k) side(Mix(a.first, x0, static_cast<double>(k) / n), Mix(a.second, x1, static_cast<double>(k) / n)); return static_cast<int>(up.size()) - 1; };
    const auto there = [&](double s, const Oval& of) { return (s - of.mid) / of.half; };
    for (double v : {0.0, .15, .30, .45, .60, .73, .835}) end(1, v);
    glass0 = static_cast<int>(up.size()) - 1;
    side(.845, .845);
    side0 = side(.815, .800);
    const double d = .034, s1 = b.doors[1];
    side1 = across(there(s1 + d, base), there(s1 + d, eaves), 4);
    post = side(there(s1, base), there(s1, eaves));
    side2 = side(there(s1 - d, base), there(s1 - d, eaves));
    if (car.kind == CarKind::Estate) {
      const double s2 = b.doors[2] - .10;
      side3 = across(there(s2 + d, base), there(s2 + d, eaves), 3);
      side4 = side(there(s2 - d, base), there(s2 - d, eaves));
      side5 = across(b.last, b.last, 3);
    } else side3 = across(b.last, b.last, b.panel ? 7 : 4);
    if (b.last > -.78) side(Mix(b.last, -.80, .5), Mix(b.last, -.80, .5));
    side(b.panel ? -.945 : -.845, b.panel ? -.945 : -.845);
    const double edge = b.panel ? .84 : .80;
    end(-1, edge);
    glass1 = static_cast<int>(up.size()) - 1;
    for (double v : {.62, .42, .21, 0.0}) end(-1, v);
    static const double rings[] = {.012, .040, .085, .16, .30, .50, .75, 1};
    constexpr int kRings = 8;
    cabin.Size(static_cast<int>(up.size()), kPanes + kRings);
    for (int i = 0; i < cabin.cols; ++i) {
      const auto& c = up[static_cast<size_t>(i)];
      for (int j = 0; j < cabin.rows; ++j) cabin.P(i, j) = j < kPanes ? PaneAt(c.first, c.second, kUp[j]) : RoofAt(c.second, rings[j - kPanes]);
    }
    cabin.Smooth();
  }

  // ---- drawing
  /** A smooth sheet of points of the local frame, seen from the side `out` lies on; `sign` -1 draws it on the left. */
  void Sheet(Surface surface, const Points& g, V3 out, const Tone& tone, double sign = 1) {
    Writer w = W(p, surface);
    const size_t nu = g.size(), nv = g[0].size();
    std::vector<V3> n(nu * nv, V3{0, 0, 0}), cell((nu - 1) * (nv - 1));
    double face = 0; // a sheet has one front, whichever way it bends: the one that on the whole faces `out`
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j) face += Dot(cell[i * (nv - 1) + j] = Cross(Sub(g[i + 1][j + 1], g[i][j]), Sub(g[i][j + 1], g[i + 1][j])), out);
    const double way = face < 0 ? -1 : 1;
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j)
        for (const size_t q : {i * nv + j, i * nv + j + 1, (i + 1) * nv + j, (i + 1) * nv + j + 1}) n[q] = Add(n[q], cell[i * (nv - 1) + j], way);
    const auto closed = [](V3 a, V3 c) { const V3 d = Sub(a, c); return Dot(d, d) < 1e-12; };
    if (nu > 3 && closed(g[0][nv - 1], g[nu - 1][nv - 1]) && closed(g[0][0], g[nu - 1][0])) // it closes on itself
      for (size_t j = 0; j < nv; ++j) n[j] = n[(nu - 1) * nv + j] = Add(n[j], n[(nu - 1) * nv + j]);
    const uint32_t first = static_cast<uint32_t>(w.b.Verts());
    double along = 0;
    for (size_t i = 0; i < nu; ++i) {
      double run = 0;
      if (i) { const V3 d = Sub(g[i][nv / 2], g[i - 1][nv / 2]); along += std::sqrt(Dot(d, d)); }
      for (size_t j = 0; j < nv; ++j) {
        if (j) { const V3 d = Sub(g[i][j], g[i][j - 1]); run += std::sqrt(Dot(d, d)); }
        const V3 nn = Norm(n[i * nv + j]);
        tone(w, g[i][j], nn);
        w.Push(Place(g[i][j], sign), Turn(nn, sign), along + 3 * Rand(1), run + 3 * Rand(2));
      }
    }
    for (size_t i = 0; i + 1 < nu; ++i)
      for (size_t j = 0; j + 1 < nv; ++j) {
        const uint32_t a = first + static_cast<uint32_t>(i * nv + j), c = a + static_cast<uint32_t>(nv);
        const V3 f = cell[i * (nv - 1) + j];
        const auto tri = [&](uint32_t i0, uint32_t i1, uint32_t i2, V3 p0, V3 p1, V3 p2) { // each on its own: a sheet may narrow to a point on one side
          const V3 t = Cross(Sub(p1, p0), Sub(p2, p0));
          if (Thin(p0, p1, p2)) return;
          if (Dot(t, f) * way * sign > 0) w.b.idx.insert(w.b.idx.end(), {i0, i1, i2});
          else w.b.idx.insert(w.b.idx.end(), {i0, i2, i1});
        };
        tri(a, c, c + 1, g[i][j], g[i + 1][j], g[i + 1][j + 1]);
        tri(a, c + 1, a + 1, g[i][j], g[i + 1][j + 1], g[i][j + 1]);
      }
  }
  /** Points of a sheet from a function of two parameters, each from 0 to 1. */
  static Points Grid(int nu, int nv, const std::function<V3(double, double)>& f) {
    Points g(static_cast<size_t>(nu) + 1);
    for (int i = 0; i <= nu; ++i) for (int j = 0; j <= nv; ++j) g[static_cast<size_t>(i)].push_back(f(static_cast<double>(i) / nu, static_cast<double>(j) / nv));
    return g;
  }
  static Tone Plain(double r, double g, double bl, double a = 1) {
    return [=](Writer& w, V3, V3) { w.r = static_cast<float>(r); w.g = static_cast<float>(g); w.bl = static_cast<float>(bl); w.a = static_cast<float>(a); };
  }
  /** The same with dust where it can lie. */
  Tone Dusty(double r, double g, double bl) const {
    return [=, this_ = this](Writer& w, V3, V3 n) {
      const double k = this_->dust * (.10 + .62 * Unit(n.y));
      w.r = static_cast<float>(Mix(r, .225, k)); w.g = static_cast<float>(Mix(g, .205, k)); w.bl = static_cast<float>(Mix(bl, .175, k)); w.a = 1;
    };
  }
  Tone Black() const { return Dusty(.018, .018, .019); }
  /** Paint: dusty wherever dust can lie, dirty along the sills. */
  void Painted(Writer& w, V3 q, V3 n) const {
    const double lies = dust * (.16 + .74 * Unit(n.y * 1.25)), dirt = Mix(.42, 1, Ease(.17, .52, q.y));
    w.r = static_cast<float>(Mix(paint.r, .235, lies) * dirt); w.g = static_cast<float>(Mix(paint.g, .215, lies) * dirt); w.bl = static_cast<float>(Mix(paint.b, .185, lies) * dirt);
    w.a = 1;
  }
  Tone Body() const { return [this](Writer& w, V3 q, V3 n) { Painted(w, q, n); }; }
  /** A pane: how much dust lies on it. */
  Tone Pane() const {
    return [this](Writer& w, V3 q, V3 n) {
      w.r = .235f; w.g = .220f; w.bl = .190f;
      w.a = static_cast<float>(Unit(dust * (.20 + .62 * Unit(n.y)) + .10 * Ease(.30, 0, q.y - At(b.belt, q.x)) * dust));
    };
  }

  /** A net on one side, but for its holes. `of`: what a mesh is made of; the roof's and bonnet's pictures lie flat, the rest hang. */
  void Lay(const Skin& g, const std::vector<Hole>& holes, int flat, double sign, const std::function<Surface(int, int)>& of, const Tone& paintIt, const Tone& plastic) {
    std::vector<double> round(static_cast<size_t>(g.cols), 0); // the way round
    for (int i = 1; i < g.cols; ++i) { const V3 d = Sub(g.P(i, std::min(flat, g.rows - 1)), g.P(i - 1, std::min(flat, g.rows - 1))); round[static_cast<size_t>(i)] = round[static_cast<size_t>(i) - 1] + std::hypot(d.x, d.z); }
    for (const Surface s : {Surface::CarPaint, Surface::CarTrim})
      for (const bool lying : {false, true}) {
        Writer w = W(p, s);
        const Tone& tone = s == Surface::CarPaint ? paintIt : plastic;
        std::vector<int64_t> have(g.at.size(), -1);
        const auto vert = [&](int i, int j) {
          int64_t& k = have[static_cast<size_t>(j * g.cols + i)];
          if (k < 0) {
            k = static_cast<int64_t>(w.b.Verts());
            const V3 q = g.P(i, j), n = g.N(i, j);
            tone(w, q, n);
            if (lying) w.Push(Place(q, sign), Turn(n, sign), q.x + 3 * Rand(1), sign * q.z + 3 * Rand(2));
            else w.Push(Place(q, sign), Turn(n, sign), sign * round[static_cast<size_t>(i)] + 3 * Rand(1), -q.y + 3 * Rand(2));
          }
          return static_cast<uint32_t>(k);
        };
        for (int j = 0; j + 1 < g.rows; ++j)
          for (int i = 0; i + 1 < g.cols; ++i) {
            if ((j >= flat) != lying || of(i, j) != s) continue;
            bool open = false;
            for (const Hole& h : holes) open = open || h.Has(i, j);
            if (open) continue;
            const int c[4][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}};
            // the shorter way across, so that a bent mesh stays round
            const V3 d0 = Sub(g.P(i, j), g.P(i + 1, j + 1)), d1 = Sub(g.P(i + 1, j), g.P(i, j + 1));
            const int from = Dot(d0, d0) <= Dot(d1, d1) ? 0 : 1;
            for (const int k : {0, 1}) {
              const int t[3] = {from, (from + 1 + k) % 4, (from + 2 + k) % 4};
              const V3 a = g.P(c[t[0]][0], c[t[0]][1]), e = g.P(c[t[1]][0], c[t[1]][1]), f = g.P(c[t[2]][0], c[t[2]][1]), way = Cross(Sub(e, a), Sub(f, a));
              if (Thin(a, e, f)) continue;
              const V3 n = Add(Add(g.N(c[t[0]][0], c[t[0]][1]), g.N(c[t[1]][0], c[t[1]][1])), g.N(c[t[2]][0], c[t[2]][1]));
              const uint32_t x = vert(c[t[0]][0], c[t[0]][1]), y = vert(c[t[1]][0], c[t[1]][1]), z = vert(c[t[2]][0], c[t[2]][1]);
              if (Dot(way, n) * sign > 0) w.b.idx.insert(w.b.idx.end(), {x, y, z});
              else w.b.idx.insert(w.b.idx.end(), {x, z, y});
            }
          }
      }
  }
  /** The outline of a hole, corner by corner; open where it goes on in the other half. */
  static std::vector<std::pair<double, double>> Rim(const Skin& g, const Hole& h) {
    std::vector<std::pair<double, double>> r;
    const bool nose = h.i0 == 0, tail = h.i1 == g.cols - 1;
    if (nose) { for (int i = h.i0; i <= h.i1; ++i) r.push_back({i, h.j0}); for (int j = h.j0 + 1; j <= h.j1; ++j) r.push_back({h.i1, j}); for (int i = h.i1 - 1; i >= h.i0; --i) r.push_back({i, h.j1}); return r; }
    if (tail) { for (int i = h.i1; i >= h.i0; --i) r.push_back({i, h.j0}); for (int j = h.j0 + 1; j <= h.j1; ++j) r.push_back({h.i0, j}); for (int i = h.i0 + 1; i <= h.i1; ++i) r.push_back({i, h.j1}); return r; }
    for (int i = h.i0; i < h.i1; ++i) r.push_back({i, h.j0});
    for (int j = h.j0; j < h.j1; ++j) r.push_back({h.i1, j});
    for (int i = h.i1; i > h.i0; --i) r.push_back({i, h.j1});
    for (int j = h.j1; j > h.j0; --j) r.push_back({h.i0, j});
    r.push_back(r.front());
    return r;
  }
  /** The sides of a hole, `deep` into it, and round it on the skin a border `wide` across. */
  void Reveal(const Skin& g, const Hole& h, double deep, double wide, Surface s, const Tone& tone, double sign) { // `deep` 0: only the border
    const auto rim = Rim(g, h);
    const double mi = (h.i0 + h.i1) / 2.0, mj = (h.j0 + h.j1) / 2.0;
    const V3 mid = g.Spot(mi, mj, -deep / 2);
    for (size_t k = 0; deep > 0 && k + 1 < rim.size(); ++k) {
      const auto a = rim[k], c = rim[k + 1];
      const V3 a0 = g.Spot(a.first, a.second, 0), c0 = g.Spot(c.first, c.second, 0), a1 = g.Spot(a.first, a.second, -deep), c1 = g.Spot(c.first, c.second, -deep);
      V3 n = Norm(Cross(Sub(c0, a0), Sub(a1, a0)));
      if (Dot(n, Sub(mid, Mix(a0, c1, .5))) < 0) n = {-n.x, -n.y, -n.z};
      Writer w = W(p, s);
      tone(w, a0, n);
      w.Quad(Place(a0, sign), Place(c0, sign), Place(c1, sign), Place(a1, sign), Turn(n, sign));
    }
    if (wide <= 0) return;
    Points band(rim.size());
    const bool whole = rim.front() == rim.back();
    for (size_t k = 0; k < rim.size(); ++k) {
      const V3 at = g.Spot(rim[k].first, rim[k].second, 0);
      // away from the hole along the skin, square to its edge: at a corner both edges move
      const auto away = [&](size_t x, size_t y) {
        const V3 e = Sub(g.Spot(rim[y].first, rim[y].second, 0), g.Spot(rim[x].first, rim[x].second, 0)), n = Sub(g.Spot(rim[k].first, rim[k].second, 1), at);
        V3 q = Norm(Cross(e, n));
        const V3 far = Sub(Mix(g.Spot(rim[x].first, rim[x].second, 0), g.Spot(rim[y].first, rim[y].second, 0), .5), mid);
        if (Dot(q, far) < 0) q = {-q.x, -q.y, -q.z};
        return q;
      };
      const size_t last = rim.size() - 1;
      const bool first = k == 0, end = k == last;
      V3 q = first && !whole ? away(0, 1) : end && !whole ? away(last - 1, last) : [&] {
        const V3 x = away(first || end ? last - 1 : k - 1, first || end ? last : k), y = away(first || end ? 0 : k, first || end ? 1 : k + 1);
        const V3 m = Norm(Add(x, y));
        const double t = std::max(.6, Dot(m, x));
        return V3{m.x / t, m.y / t, m.z / t};
      }();
      const V3 n = Sub(g.Spot(rim[k].first, rim[k].second, 1), at);
      band[k] = {Add(at, n, .0018), Add(Add(at, q, wide), n, .0018)};
      if (at.z < 1e-6) for (V3& t : band[k]) t.z = 0;
    }
    Sheet(s, band, Sub(g.Spot(mi, mj, 1), g.Spot(mi, mj, 0)), tone, sign);
  }
  /** What closes a hole: a sheet over the same points, `out` above or below the skin; `both` sides of it are seen. */
  void Fill(const Skin& g, const Hole& h, double out, Surface s, const Tone& tone, double sign, bool both = false) {
    Points q;
    for (int i = h.i0; i <= h.i1; ++i) { q.emplace_back(); for (int j = h.j0; j <= h.j1; ++j) q.back().push_back(g.Spot(i, j, out)); }
    const V3 to = Sub(g.Spot((h.i0 + h.i1) / 2.0, (h.j0 + h.j1) / 2.0, 1), g.Spot((h.i0 + h.i1) / 2.0, (h.j0 + h.j1) / 2.0, 0));
    Sheet(s, q, to, tone, sign);
    if (!both) return;
    for (auto& c : q) for (V3& t : c) t = Add(t, to, -.004);
    Sheet(s, q, {-to.x, -to.y, -to.z}, tone, sign);
  }
  /** From one place of a skin to another, with every column or row of it between them: a line on it bends where it bends. */
  static std::vector<double> Stops(double from, double to) {
    std::vector<double> t{from};
    for (double k = std::floor(from + 1.02); k < to - .02; k += 1) t.push_back(k);
    t.push_back(to);
    return t;
  }
  /** A dark line down a column or along a row of a skin, `wide` across. */
  void SeamUp(const Skin& g, double i, double j0, double j1, double sign, double wide = .006, double out = .0016) {
    Points q(2);
    for (const double j : Stops(j0, j1)) {
      const V3 a = g.Spot(i, j, out), t = Norm(Sub(g.Spot(std::min(g.cols - 1.0, i + .5), j, out), g.Spot(std::max(0.0, i - .5), j, out)));
      q[0].push_back(Add(a, t, -wide / 2)); q[1].push_back(Add(a, t, wide / 2));
    }
    Sheet(Surface::CarTrim, q, Sub(g.Spot(i, (j0 + j1) / 2, 1), g.Spot(i, (j0 + j1) / 2, 0)), Plain(.010, .010, .010), sign);
  }
  void SeamAlong(const Skin& g, double j, double i0, double i1, double sign, double wide = .006, double out = .0016, const Tone& tone = Plain(.010, .010, .010)) {
    Points q;
    for (const double i : Stops(i0, i1)) {
      const V3 a = g.Spot(i, j, out);
      V3 t = Norm(Sub(g.Spot(i, std::min(g.rows - 1.0, j + .5), out), g.Spot(i, std::max(0.0, j - .5), out)));
      q.push_back({Add(a, t, -wide / 2), Add(a, t, wide / 2)});
      if (a.z < 1e-6) for (V3& e : q.back()) e.z = 0;
    }
    Sheet(Surface::CarTrim, q, Sub(g.Spot((i0 + i1) / 2, j, 1), g.Spot((i0 + i1) / 2, j, 0)), tone, sign);
  }
  /** Where on the side of the lower body a place is, as columns and rows. */
  Pt OnSide(double s, double y) const {
    double i = 0, j = 0;
    for (int k = 0; k + 1 < hull.cols; ++k) { const double a = hull.P(k, kLower).x, c = hull.P(k + 1, kLower).x; if (!cols[static_cast<size_t>(k)].end && a >= s && c < s) i = k + (a - s) / (a - c); }
    for (int k = 0; k + 1 < kLower + kUpper; ++k) { const double a = hull.Spot(i, k, 0).y, c = hull.Spot(i, k + 1, 0).y; if (a <= y && c > y) j = k + (y - a) / (c - a); }
    return {i, j};
  }
  /** Something with rounded edges lying on the side, `l` long and `h` high, standing `out`. */
  void Pad(double s, double y, double l, double h, double out, Surface surface, const Tone& tone, double sign, int nu = 6, int nv = 4) {
    Sheet(surface, Grid(nu, nv, [&](double u, double v) {
      const double a = 2 * u - 1, c = 2 * v - 1, x = std::copysign(std::pow(std::abs(a), .55), a), z = std::copysign(std::pow(std::abs(c), .6), c);
      const Pt q = OnSide(s + x * l / 2, y + z * h / 2);
      const double edge = std::max(std::abs(x), std::abs(z));
      return hull.Spot(q.first, q.second, edge > .999 ? -.002 : out * std::sqrt(std::max(0.0, 1 - std::pow(edge, 8))));
    }), {0, 0, 1}, tone, sign);
  }

  // ---- the parts
  void Shell() {
    const int r = kLower; // the rows of the upper body start there
    hullHoles = {{lampIn, lampOut, r + 2, r + 7}, {0, grilleOut, r + 2, r + 6}, {0, intakeOut, 1, 2}, {tailOut, tailIn, r + b.lampRows[0], r + b.lampRows[1]}};
    if (!b.panel) hullHoles.push_back({tailPlate, hull.cols - 1, r + 2, r + 5});
    const int bumper[2] = {Index({0, (b.front + kArch + .02) / b.half}), Index({0, (b.rear - kArch - .02) / b.half})};
    const Tone body = Body(), plastic = Dusty(.045, .045, .047);
    for (const double sign : {1.0, -1.0}) {
      Lay(hull, hullHoles, kLower + kUpper + 1, sign, [&](int i, int j) { return (j < kLower && darkBumpers && (i < bumper[0] || i >= bumper[1])) || j == 0 ? Surface::CarTrim : Surface::CarPaint; }, body, plastic);
      // the wheel arches: a lip turned in, and black behind it
      for (const double a : {b.front, b.rear}) {
        const auto lip = [&](double u) { const double t = kHalfTurn * u, s = a + kArch * std::cos(t); return std::pair<double, double>{s, kTyre + kArch * std::sin(t)}; };
        const auto edge = [&](double s, double y) { return hull.Spot(OnSide(s, y).first, 0, 0).z; };
        Points in;
        for (int k = 0; k <= kArchSteps; ++k) {
          const auto q = lip(static_cast<double>(k) / kArchSteps);
          const double y = q.second, l = edge(q.first, y);
          in.push_back({{q.first, y, l}, {q.first, y - .004, l - .030}, {q.first, y + .010, l - .034}, {q.first, y + .010, b.wide - .40}});
        }
        Sheet(Surface::CarTrim, in, {0, -1, 0}, Plain(.013, .013, .013), sign);
        for (const double e : {-1.0, 1.0}) { // below the arch its two ends go down along the edge of the skin: from inside, and seen from under a bumper their backs
          const int c = Index({0, (a + e * (kArch + .004)) / b.half});
          Points down(2);
          for (int j = 0; j <= 3; ++j) { const V3 q = hull.P(c, j); down[0].push_back({q.x, q.y - (j ? 0 : .004), q.z}); down[1].push_back({q.x, q.y - (j ? 0 : .004), b.wide - .40}); }
          Sheet(Surface::CarTrim, down, {-e, 0, 0}, Plain(.013, .013, .013), sign);
          for (auto& way : down) for (V3& q : way) q.x += e * .003;
          Sheet(Surface::CarTrim, down, {e, 0, 0}, Plain(.013, .013, .013), sign);
        }
        Points wall; // what one sees behind a wheel
        for (int k = 0; k <= kArchSteps; ++k) { const auto q = lip(static_cast<double>(k) / kArchSteps); wall.push_back({{q.first, q.second + .012, b.wide - .39}, {q.first, kSill - .02, b.wide - .39}}); }
        Sheet(Surface::CarTrim, wall, {0, 0, 1}, Plain(.008, .008, .008), sign);
      }
      Points under; // the floor pan
      for (int i = 0; i < hull.cols; ++i) if (Arch(hull.P(i, 0).x) <= 0 || cols[static_cast<size_t>(i)].end) { const V3 q = hull.P(i, 0); under.push_back({{q.x * .996, q.y + .004, q.z * .985}, {q.x * .996, q.y + .004, 0}}); }
      Sheet(Surface::CarTrim, under, {0, -1, 0}, Plain(.010, .010, .010), sign);
    }
  }

  void Cabin() {
    const Tone body = Body(), black = Black(), pane = Pane(), cloth = Plain(.155, .150, .140), dark = Plain(.020, .020, .020);
    const Hole screen{0, glass0, 1, 7}, rear{glass1, cabin.cols - 1, 2, 7};
    std::vector<Hole> side{{side0, side1, 2, 6}};
    if (!b.panel) side.push_back({side2, side3, 2, 6});
    if (car.kind == CarKind::Estate) side.push_back({side4, side5, 2, 6});
    cabinHoles = side;
    cabinHoles.push_back(screen);
    if (!b.panel) cabinHoles.push_back(rear); // a van's back doors are of sheet metal all the way up
    for (const double sign : {1.0, -1.0}) {
      Lay(cabin, cabinHoles, kPanes, sign, [&](int i, int j) {
        const bool posts = j >= 2 && j < 6 && ((i >= glass0 + 1 && i < side0) || (i >= side1 && i < side2) || (car.kind == CarKind::Estate && i >= side3 && i < side4));
        return posts || (j < 2 && i >= glass0 + 1 && i < (b.panel ? side1 : side3)) ? Surface::CarTrim : Surface::CarPaint; // black between the panes and under them
      }, body, black);
      for (const Hole& h : cabinHoles) {
        const bool big = h.i0 == 0 || h.i1 == cabin.cols - 1;
        Reveal(cabin, h, .034, big ? .016 : .009, Surface::CarTrim, black, sign);
        Fill(cabin, h, -.007, Surface::CarGlass, pane, sign, true);
      }
      // inside: the lining of the roof and what covers the posts
      Points roof;
      for (int i = 0; i < cabin.cols; ++i) { roof.emplace_back(); for (const int j : {7, 8, 9, kPanes + 1, kPanes + 2, kPanes + 3, kPanes + 5, kPanes + 7}) roof.back().push_back(Lined(i, j)); }
      Sheet(Surface::CarTrim, roof, {0, -1, 0}, cloth, sign);
      const auto lining = [&](int i0, int i1, int j0, int j1) {
        Points q;
        for (int i = i0; i <= i1; ++i) { q.emplace_back(); for (int j = j0; j <= j1; ++j) q.back().push_back(Lined(i, j)); }
        const V3 n = Sub(cabin.Spot((i0 + i1) / 2.0, (j0 + j1) / 2.0, 0), cabin.Spot((i0 + i1) / 2.0, (j0 + j1) / 2.0, 1));
        Sheet(Surface::CarTrim, q, n, cloth, sign);
      };
      lining(glass0, side0, 1, 7);
      lining(side1, side2, 1, 7);
      const int from = b.panel ? side2 : car.kind == CarKind::Estate ? side5 : side3;
      if (car.kind == CarKind::Estate) lining(side3, side4, 1, 7);
      lining(from, glass1, 1, 7);
      for (const Hole& h : side) lining(h.i0, h.i1, 6, 7);
      // seams: the doors' over their panes and down their post, the gutters of the roof
      const int back = b.panel ? post : car.kind == CarKind::Estate ? side4 - 1 : side3;
      SeamAlong(cabin, 7.6, glass0 + 1, back, sign);
      SeamUp(cabin, post, 0, 7.6, sign, .005);
      if (b.panel) { // its body is pressed into long fields
        const int i0 = side2 + 2, i1 = side3;
        Reveal(cabin, {i0, i1, 2, 6}, 0, .012, Surface::CarPaint, body, sign);
      }
      SeamAlong(cabin, kPanes + 1.8, glass0 + 1, cabin.cols - 6, sign, .013, .0022, black);
      if (!b.panel && car.kind == CarKind::Saloon) SeamUp(cabin, side3 + .35, 0, 7.6, sign, .005);
    }
  }

  void Lamps() {
    int rib = 0;
    const Tone lens = [this, &rib](Writer& w, V3, V3 n) { w.r = .235f; w.g = .220f; w.bl = .190f; w.a = static_cast<float>(dust * (.13 + .5 * Unit(n.y)) + (rib++ / 7 & 1 ? .13 : 0)); }; // seven to a column of it
    const Tone black = Plain(.014, .014, .014), chrome = Plain(.56, .56, .54);
    for (const double sign : {1.0, -1.0}) {
      const Hole front = hullHoles[0], tail = hullHoles[3];
      // headlamps: a silvered dish with its bulb in a housing behind fluted glass, the turn signal beside it
      Reveal(hull, front, .030, .006, Surface::CarTrim, black, sign);
      const double i0 = front.i0, i1 = lampMid, i2 = front.i1, j0 = front.j0, j1 = front.j1;
      const auto bowl = [&](double from, double to, double deep, const Tone& tone, int n, double ribs) {
        Sheet(Surface::Gloss, Grid(n, 6, [&](double u, double v) {
          const double a = 2 * u - 1, c = 2 * v - 1, hollow = (1 - a * a * a * a) * (1 - c * c);
          return hull.Spot(Mix(from, to, u), Mix(j0, j1, v), -.022 - deep * hollow + (static_cast<int>(std::lround(u * n)) & 1 ? ribs : 0));
        }), {1, 0, .25}, tone, sign);
      };
      bowl(i0, i1 - .04, .016, Plain(.30, .30, .295), 5, 0);
      bowl(i1 + .04, i2, .022, Plain(.60, .24, .030), 8, .0018);
      { // between the two
        const V3 a = hull.Spot(i1, j0, -.003), c = hull.Spot(i1, j1, -.003), d = hull.Spot(i1, j1, -.034), e = hull.Spot(i1, j0, -.034);
        Writer w = W(p, Surface::CarTrim);
        black(w, a, {0, 0, 1});
        const V3 n = Norm(Cross(Sub(c, a), Sub(e, a)));
        for (const double f : {1.0, -1.0}) w.Quad(Place(Add(a, n, f * .003), sign), Place(Add(c, n, f * .003), sign), Place(Add(d, n, f * .003), sign), Place(Add(e, n, f * .003), sign), Turn({n.x * f, n.y * f, n.z * f}, sign));
      }
      {
        const double im = Mix(i0, i1, .52), jm = Mix(j0, j1, .5);
        const V3 m = hull.Spot(im, jm, -.026), out = Norm(Sub(hull.Spot(im, jm, 1), hull.Spot(im, jm, 0))), top = hull.Spot(im, j1, 0), low = hull.Spot(im, j0, 0), h = Sub(top, low);
        const double r = .46 * std::sqrt(Dot(h, h));
        Base dish;
        dish.o = Place(m, sign); dish.y = Turn(out, sign); dish.x = Norm(Sub(o.y, {dish.y.x * Dot(o.y, dish.y), dish.y.y * Dot(o.y, dish.y), dish.y.z * Dot(o.y, dish.y)})); dish.z = Cross(dish.x, dish.y);
        Writer g = W(p, Surface::Gloss);
        Paint(g, {.60f, .60f, .59f});
        Lathe(g, dish, {{r, -.004}, {r, .004}, {.93 * r, .003}, {.88 * r, -.006}, {.62 * r, -.026}, {.34 * r, -.036}, {.17 * r, -.038}}, 22);
        Paint(g, {.05f, .05f, .05f});
        Lathe(g, dish, {{.18 * r, -.0385}, {.16 * r, -.030}, {.10 * r, -.029}}, 12);
        Paint(g, {.70f, .70f, .66f});
        Lathe(g, dish, {{.095 * r, -.034}, {.095 * r, -.010}, {.06 * r, -.003}, {0, -.001}}, 10); // the bulb
      }
      rib = 0;
      Sheet(Surface::CarGlass, Grid(26, 6, [&](double u, double v) { return hull.Spot(Mix(i0, i2, u), Mix(j0, j1, v), -.0015 - .0014 * static_cast<double>(std::lround(u * 26) & 1)); }), {1, 0, .25}, lens, sign);
      // tail lamps: moulded, ribbed, in fields of red, amber and white
      Reveal(hull, tail, .012, .005, Surface::CarTrim, black, sign);
      Fill(hull, tail, -.011, Surface::CarTrim, black, sign);
      const int fields = b.panel ? 3 : 4, up = b.panel || car.kind != CarKind::Saloon ? 1 : 0;
      static const double hue[4][3] = {{.30, .010, .012}, {.42, .13, .012}, {.42, .41, .38}, {.24, .008, .010}};
      for (int f = 0; f < fields; ++f) {
        const double t0 = static_cast<double>(f) / fields + .012, t1 = static_cast<double>(f + 1) / fields - .012;
        const int ribs = up ? 6 : 10, over = up ? 10 : 5;
        const double* q = hue[up ? (f == 0 ? 3 : f == 1 && fields == 4 ? 2 : f + 1 == fields ? 0 : 1) : (f == 0 ? 0 : f == 1 ? 1 : f == 2 ? 2 : 3)];
        const double k = 1 - .35 * dust;
        Sheet(Surface::Gloss, Grid(over, ribs, [&](double u, double v) {
          const double x = up ? u : Mix(t0, t1, u), y = up ? Mix(t0, t1, v) : v, rim = std::min(std::min(x, 1 - x), std::min(y, 1 - y));
          const int step = static_cast<int>(std::lround(up ? v * ribs : u * over));
          return hull.Spot(Mix(tail.i0, tail.i1, x), Mix(tail.j0, tail.j1, y), -.004 + .010 * std::sqrt(Unit(rim / .10)) + (step & 1 ? .0016 : 0));
        }), {-1, 0, .4}, Plain(q[0] * k, q[1] * k, q[2] * k), sign);
      }
      // the small lamp behind the front wheel
      Pad(b.front - kArch - .10, .62, .062, .026, .010, Surface::Gloss, Plain(.46, .17, .02), sign, 5, 3);
    }
  }

  void Face() {
    const Tone black = Plain(.012, .012, .012), slat = Black();
    const bool bright = Rand(21) < .35, framed = Rand(22) < .4;
    const Tone chrome = Dusty(.50, .50, .48);
    const Hole grille = hullHoles[1], intake = hullHoles[2];
    for (const double sign : {1.0, -1.0}) {
      for (const Hole& h : {grille, intake}) {
        Reveal(hull, h, .050, &h == &grille || h.j0 != grille.j0 ? 0 : framed ? .010 : 0, bright ? Surface::Gloss : Surface::CarTrim, h.j0 == grille.j0 && framed ? chrome : black, sign);
        Fill(hull, h, -.050, Surface::CarTrim, black, sign);
        const int bars = h.j0 == grille.j0 ? 5 : 2;
        for (int k = 0; k < bars; ++k) {
          const double j = Mix(h.j0, h.j1, (k + .5) / bars), half = (h.j1 - h.j0) * (h.j0 == grille.j0 ? .13 : .10) / bars * 2.2;
          Points q;
          for (int i = h.i0; i <= h.i1; ++i) q.push_back({hull.Spot(i, j - half * .7, -.034), hull.Spot(i, j - half, -.008), hull.Spot(i, j - half * .4, -.003), hull.Spot(i, j + half * .4, -.005), hull.Spot(i, j + half, -.034)});
          for (V3& t : q.front()) t.z = 0;
          Sheet(h.j0 == grille.j0 && bright ? Surface::Gloss : Surface::CarTrim, q, {1, .4, 0}, h.j0 == grille.j0 && bright ? chrome : slat, sign);
        }
      }
      // the edge of the bonnet
      SeamAlong(hull, kLower + kUpper - 1 + .5, 0, lampMid, sign);
    }
    // a plain ring where a badge would be
    Writer g = W(p, Surface::Gloss);
    chrome(g, {0, 0, 0}, {1, 0, 0});
    const V3 m = hull.Spot(0, Mix(grille.j0, grille.j1, .52), .003);
    Base ring = o; // its axis out of the grille
    ring.o = Place(m); ring.y = o.x; ring.x = {-o.y.x, -o.y.y, -o.y.z};
    Hoop(g, ring, .030, .0045, 20, 6);
  }

  /** A blank plate in its frame, on the skin of an end. */
  void NumberPlate(int end, double y, double out, double lean) {
    const double s = end * out;
    Base q = o.On(s, y, 0);
    q.z = o.Dir(end, 0, 0); q.x = o.Dir(0, 0, -end);
    q = q.Tip(-lean);
    Writer w = W(p, Surface::CarTrim), g = W(p, Surface::Gloss);
    Dusty(.020, .020, .020)(w, {0, 0, 0}, {1, 0, 0});
    Soft(w, q, -.270, -.064, -.010, .270, .064, .008, .004);
    const double k = 1 - .45 * dust;
    Paint(g, {static_cast<float>(.62 * k + .02), static_cast<float>(.60 * k + .02), static_cast<float>(.52 * k + .02)});
    Bar(g, q, -.258, -.053, .006, .258, .053, .0098, false, 16);
    Paint(w, {.10f, .10f, .10f});
    for (const double x : {-.20, .20}) Rivet(w, q.At(x, 0, .0098), q.z, .005);
  }

  void Details() {
    const Tone black = Black(), body = Body();
    const int top = kLower + kUpper + kRound - 1;
    const bool strips = Rand(23) < .75;
    for (const double sign : {1.0, -1.0}) {
      // doors
      for (int k = 0; k < 3; ++k) {
        if (b.panel && k == 2) { SeamUp(hull, seam[2], 2, top, sign); SeamUp(cabin, side2 + 1.2, 0, 7.5, sign); continue; }
        int j = 1;
        while (j + 1 < top && hull.P(seam[k], j + 1).y - hull.P(seam[k], j).y < 1e-5) ++j;
        SeamUp(hull, seam[k], j, top, sign);
      }
      if (b.panel) { SeamAlong(cabin, 7.4, side2, side2 + 1.2, sign); Pad(b.doors[2] + .55, .86, 1.3, .030, .008, Surface::CarTrim, black, sign, 10, 3); }
      SeamAlong(hull, 1.6, seam[0], Index({0, (b.rear + kArch + .01) / b.half}), sign, .006);
      // a rubbing strip between the wheels
      if (strips) {
        const double s0 = b.rear + kArch + .05, s1 = b.front - kArch - .05;
        const Tone strip = darkBumpers ? Dusty(.045, .045, .047) : black;
        Sheet(Surface::CarTrim, Grid(12, 4, [&](double u, double v) {
          const Pt q = OnSide(Mix(s0, s1, u), .505 + .050 * (v - .5));
          return hull.Spot(q.first, q.second, v < .01 || v > .99 || u < .01 || u > .99 ? -.001 : v > .3 && v < .7 ? .012 : .010);
        }), {0, 0, 1}, strip, sign);
      }
      // handles over their hollows
      for (int k = 1; k < (b.panel ? 2 : 3); ++k) {
        const double s = b.doors[k] + (k == 2 ? .13 : .135), y = DeckY(s, b.wide) - .155;
        Pad(s, y - .006, .150, .046, .0012, Surface::CarTrim, Plain(.010, .010, .010), sign, 5, 3);
        Pad(s, y + .004, .132, .022, .020, Surface::CarTrim, black, sign, 6, 4);
        if (k == 1) Pad(s - .105, y + .002, .022, .022, .003, Surface::Gloss, Dusty(.36, .36, .35), sign, 4, 4);
      }
      // mirrors: a shell with its glass looking back
      {
        const double s = Mix(base.mid + .80 * base.half, eaves.mid + .80 * eaves.half, .16), y = DeckY(s, b.wide) + .115, l0 = cabin.Spot(side0, 2.6, 0).z - .01, l1 = bays::SizeOf(car.kind).width / 2 - .003, lm = (l0 + .035 + l1) / 2, hw = (l1 - l0 - .035) / 2;
        const auto ring = [&](double ds, double k, double x) { return [=](double u) { const double t = 2 * kHalfTurn * u, c = std::cos(t), q = std::sin(t); return V3{s + ds, y + .058 * k * std::copysign(std::pow(std::abs(q), .62), q) + x, lm + hw * k * std::copysign(std::pow(std::abs(c), .55), c)}; }; };
        static const double shell[7][3] = {{-.034, .93, 0}, {-.040, .99, 0}, {-.030, 1, 0}, {.004, .97, 0}, {.034, .82, 0}, {.052, .52, 0}, {.058, 0, 0}};
        const bool painted = !darkBumpers && Rand(24) < .5;
        Sheet(painted ? Surface::CarPaint : Surface::CarTrim, Grid(20, 6, [&](double u, double v) { const double* q = shell[static_cast<int>(std::lround(v * 6))]; return ring(q[0], q[1], q[2])(u >= 1 ? 0 : u); }), {1, 0, 0}, painted ? body : black, sign);
        Sheet(Surface::Gloss, Grid(20, 1, [&](double u, double v) { return ring(-.033, v > .5 ? 0 : .935, 0)(u >= 1 ? 0 : u); }), {-1, 0, 0}, Dusty(.20, .215, .22), sign);
        Writer w = W(p, Surface::CarTrim);
        black(w, {0, 0, 0}, {0, 0, 1});
        const Base q = o.On(s, y - .030, sign * (l0 + .012));
        Soft(w, q, -.036, -.030, -.040, .042, .034, .040, .010);
      }
      // the panel over the fuel
      if (sign > 0) {
        const double s = b.rear - .02, y = std::min(.80, DeckY(s, b.wide) - .12);
        std::vector<V3> way;
        for (int k = 0; k <= 24; ++k) { const double t = 2 * kHalfTurn * k / 24, c = std::cos(t), q = std::sin(t); const Pt at = OnSide(s + .078 * std::copysign(std::pow(std::abs(c), .4), c), y + .070 * std::copysign(std::pow(std::abs(q), .4), q)); way.push_back(hull.Spot(at.first, at.second, .0016)); }
        Points q(way.size());
        V3 m{0, 0, 0};
        for (size_t k = 0; k + 1 < way.size(); ++k) m = Add(m, way[k], 1.0 / static_cast<double>(way.size() - 1));
        for (size_t k = 0; k < way.size(); ++k) q[k] = {way[k], Add(way[k], Norm(Sub(way[k], m)), -.004)};
        Sheet(Surface::CarTrim, q, {0, 0, 1}, Plain(.010, .010, .010), sign);
      }
      // the edges of the bonnet
      const auto line = [&](double s0, double s1, double share, int n) {
        Points q(static_cast<size_t>(n) + 1);
        for (int k = 0; k <= n; ++k) { const double s = Mix(s0, s1, static_cast<double>(k) / n), l = share * plan0.At({0, std::min(.86, s / b.half)}).z; q[static_cast<size_t>(k)] = {{s, DeckY(s, l) + .0022, l - .003}, {s, DeckY(s, l) + .0022, l + .003}}; }
        Sheet(Surface::CarTrim, q, {0, 1, 0}, Plain(.010, .010, .010), sign);
      };
      line(b.screen[0].first - .10, b.half * .885, .835, 10);
      if (car.kind == CarKind::Saloon) { // the boot's lid
        SeamUp(hull, tailIn + .30, kLower + 1, hull.rows - 1.6, sign);
        SeamAlong(hull, hull.rows - 1.6, tailIn + .30, hull.cols - 1, sign);
      } else { // a tailgate, or two doors
        SeamUp(hull, tailIn + .20, kLower + 1, hull.rows - 1, sign);
        SeamUp(cabin, glass1 - .45, 0, 7.8, sign);
        SeamAlong(cabin, 7.8, glass1 - .45, cabin.cols - 1, sign);
      }
      SeamAlong(hull, kLower + .5, 0, Index({0, (b.front + kArch + .02) / b.half}), sign, .007); // under the bodywork, over the bumpers
      SeamAlong(hull, kLower + .5, Index({0, (b.rear - kArch - .02) / b.half}), hull.cols - 1, sign, .007);
      if (car.kind == CarKind::Estate) { // rails on its roof
        const Tone rail = Dusty(.09, .09, .09);
        Writer w = W(p, Surface::CarTrim);
        rail(w, {0, 0, 0}, {0, .5, .5});
        const auto at = [&](double s, double up) { const double l = b.head * .86; return Place({s, RoofY(s, l) + up, l}, sign); };
        const double s0 = eaves.mid - .74 * eaves.half, s1 = eaves.mid + .70 * eaves.half;
        std::vector<V3> way{at(s0 - .05, .002)};
        for (int k = 0; k <= 6; ++k) way.push_back(at(Mix(s0, s1, k / 6.0), .020));
        way.push_back(at(s1 + .05, .002));
        Winding(w, way, std::vector<double>(way.size(), .009), 7);
        for (const double t : {.03, .5, .97}) Tube(w, at(Mix(s0, s1, t), .0), at(Mix(s0, s1, t), .020), .010, .010, 6);
      }
    }
    if (b.panel) { // between the two back doors, their handle and their hinges
      SeamUp(hull, hull.cols - 1, kLower + 1, hull.rows - 1, 1, .008);
      SeamUp(cabin, cabin.cols - 1, 0, 7.8, 1, .008);
      Writer h = W(p, Surface::CarTrim);
      black(h, {0, 0, 0}, {-1, 0, 0});
      const V3 m = hull.Spot(hull.cols - 1, kLower + 6.4, 0);
      Soft(h, o.On(m.x, m.y, .11), -.020, -.020, -.075, .010, .020, .075, .009);
      Soft(h, o.On(m.x, m.y, .165), -.008, -.034, -.022, .010, .034, .022, .006);
      Writer c = W(p, Surface::CarPaint);
      for (const double sign : {1.0, -1.0})
        for (const double at : {kLower + 3.0, kLower + 8.0, 100.0}) {
          const V3 q = at < 90 ? hull.Spot(tailIn + .20, at, 0) : cabin.Spot(glass1 - .45, 5, 0);
          Painted(c, q, {-1, 0, 0});
          Tube(c, Place({q.x - .004, q.y - .035, q.z}, sign), Place({q.x - .004, q.y + .035, q.z}, sign), .011, .011, 8);
        }
    }
    // wipers: an arm and its blade, lying at the foot of the screen
    const auto screen = [&](double v, double u, double out) { // -1 to 1 across, 0 to 1 up
      double i = 0;
      const double l = std::abs(v) * cabin.P(glass0, 1).z;
      for (int k = 0; k < glass0; ++k) if (cabin.P(k, 1).z <= l && cabin.P(k + 1, 1).z > l) i = k + (l - cabin.P(k, 1).z) / (cabin.P(k + 1, 1).z - cabin.P(k, 1).z);
      if (std::abs(v) >= 1) i = glass0;
      V3 q = cabin.Spot(i, 1 + 6 * u, out - .007);
      return Place(q, v < 0 ? -1 : 1);
    };
    Writer w = W(p, Surface::CarTrim);
    Paint(w, {.016f, .016f, .016f});
    for (int k = 0; k < 2; ++k) {
      const double from = k ? -.02 : -.86, to = from + .80, foot = from + .62;
      std::vector<V3> blade, arm;
      for (int i = 0; i <= 8; ++i) blade.push_back(screen(Mix(from, to, i / 8.0), .030 + .012 * i / 8.0, .008));
      Winding(w, blade, std::vector<double>(9, .0045), 5);
      for (int i = 0; i <= 3; ++i) arm.push_back(screen(Mix(foot, (from + to) / 2, i / 3.0), Mix(-.08, .040, i / 3.0), .018));
      Winding(w, arm, {.008, .007, .005, .004}, 5);
      Ball(w, arm.front(), .013, 7, 5);
    }
    if (!b.panel && car.kind != CarKind::Saloon) { // and one behind
      std::vector<V3> blade;
      for (int i = 0; i <= 5; ++i) blade.push_back(Place(cabin.Spot(cabin.cols - 1 - 1.9 * i / 5.0, 2.35 + .05 * i, .003)));
      Winding(w, blade, std::vector<double>(6, .0045), 5);
      Ball(w, Place(cabin.Spot(cabin.cols - 1, 1.6, .004)), .013, 7, 5);
      Tube(w, Place(cabin.Spot(cabin.cols - 1, 1.6, .008)), Place(cabin.Spot(cabin.cols - 2.2, 2.45, .010)), .007, .004, 5);
    }
    // plates: the front one on the bumper, the rear one in its hollow, with the lamp over it
    NumberPlate(1, .375, b.half + .001, .04);
    if (!b.panel) {
      const Hole h = hullHoles.back();
      for (const double sign : {1.0, -1.0}) { Reveal(hull, h, .026, 0, Surface::CarPaint, body, sign); Fill(hull, h, -.026, Surface::CarPaint, body, sign); }
      const V3 low = hull.Spot(h.i1, h.j0, -.026), high = hull.Spot(h.i1, h.j1, -.026);
      NumberPlate(-1, Mix(low.y, high.y, .48), -Mix(low.x, high.x, .48) + .010, std::atan2(high.x - low.x, high.y - low.y));
      const double wide = hull.P(h.i0, h.j1).z - .01;
      Base q = o.On(hull.Spot(h.i1, h.j1, 0).x - .004, high.y - .003, 0);
      Writer lid = W(p, darkBumpers ? Surface::CarTrim : Surface::CarPaint);
      if (darkBumpers) Dusty(.045, .045, .047)(lid, {0, 0, 0}, {-1, 0, 0}); else Painted(lid, {0, high.y, 0}, {-1, 0, 0});
      Soft(lid, q, -.012, -.012, -wide, .020, .016, wide, .006);
      Bar(lid, q, -.010, -.0125, -wide + .004, .018, -.0118, wide - .004, false, 8);
      Writer g = W(p, Surface::Gloss);
      Paint(g, {.44f, .43f, .40f});
      for (const double x : {-.10, .10}) Bar(g, q, -.006, -.018, x - .030, .012, -.012, x + .030, false, 8);
      Paint(g, {.30f, .30f, .29f});
      Lathe(g, [&] { Base c = o; c.o = Place(hull.Spot(h.i1, h.j1 + 1.2, -.001)); c.y = o.Dir(-1, 0, 0); c.x = o.Dir(0, 1, 0); return c; }(), {{.013, 0}, {.013, .004}, {.006, .005}, {.004, .002}, {0, .002}}, 12); // its lock
    } else NumberPlate(-1, .375, b.half + .001, .04);
    // the end of the exhaust
    Writer r = W(p, Surface::Gloss);
    const double l = -.44 * b.wide, s = -b.half + .02;
    Paint(r, {.10f, .085f, .070f});
    Tube(r, Place({s + .34, .215, l}), Place({s, .205, l}), .023, .023, 12);
    Paint(r, {.012f, .012f, .012f});
    Disc(r, Place({s + .0008, .205, l}), o.Dir(-1, 0, 0), .0225, 12);
    if (Rand(25) < .55) { // its aerial
      const bool wing = Rand(26) < .5;
      const V3 a = wing ? V3{b.screen[0].first + .22, DeckY(b.screen[0].first + .22, .62) - .002, .62} : V3{eaves.mid + eaves.half * .80, RoofY(eaves.mid + eaves.half * .80, 0) - .002, 0};
      Writer t = W(p, Surface::CarTrim);
      Paint(t, {.03f, .03f, .03f});
      const double high = std::min(wing ? .34 : .06, bays::SizeOf(car.kind).height + .012 - a.y);
      Lathe(t, o.On(a.x, a.y, a.z), {{.016, 0}, {.014, .010}, {.006, .018}, {0, .019}}, 10);
      if (high > .03) Tube(t, Place({a.x, a.y + .016, a.z}), Place({a.x - (wing ? .05 : .12), a.y + high, a.z}), .0026, .0016, 5);
    }
  }
  /** The roof over a place. */
  double RoofY(double s, double l) const {
    double best = 1e9, y = b.roof;
    for (int i = 0; i + 1 < cabin.cols; ++i)
      for (int j = kPanes; j + 1 < cabin.rows; ++j) { const V3 q = cabin.Spot(i + .5, j + .5, 0); const double d = std::hypot(q.x - s, q.z - l); if (d < best) { best = d; const V3 n = Sub(cabin.Spot(i + .5, j + .5, 1), q); y = q.y - (n.x * (s - q.x) + n.z * (l - q.z)) / std::max(.2, n.y); } }
    return y;
  }

  /** What one sees through the panes: seats, the wheel, the shelf behind; and what somebody left. */
  void Inside() {
    static const float cloth[5][3] = {{.095f, .100f, .110f}, {.060f, .060f, .063f}, {.130f, .105f, .080f}, {.055f, .070f, .095f}, {.115f, .060f, .050f}};
    const float* k = cloth[static_cast<int>(Rand(11) * 5) % 5];
    const Tone trim = Dusty(.042, .042, .044), plush = [this, k](Writer& w, V3, V3 n) { const double d = dust * .30 * Unit(n.y); w.r = static_cast<float>(Mix(k[0], .20, d)); w.g = static_cast<float>(Mix(k[1], .185, d)); w.bl = static_cast<float>(Mix(k[2], .16, d)); w.a = 1; };
    const double fore = b.screen[0].first - .16, hip = b.doors[1] - .02, in = b.wide - .115, belt = At(b.belt, 0);
    const double behind = b.panel ? hip - .16 : car.kind == CarKind::Saloon ? b.back[0].first + .10 : b.back[0].first + .06;
    for (const double sign : {1.0, -1.0}) // the doors from inside
      Sheet(Surface::CarTrim, Grid(5, 3, [&](double u, double v) { const double s = Mix(behind, fore, u); return V3{s, Mix(.25, DeckY(s, b.wide) - .012, v), std::min(in, plan0.At({0, s / b.half}).z - .10) - (v > .2 && v < .5 ? .02 : 0)}; }), {0, 0, -1}, Dusty(.060, .058, .056), sign);
    Sheet(Surface::CarTrim, Grid(3, 2, [&](double u, double v) { return V3{Mix(behind, fore + .1, u), .245, Mix(-in, in, v)}; }), {0, 1, 0}, Dusty(.030, .030, .032));
    // the dashboard
    static const double board[8][2] = {{.17, .000}, {.06, .012}, {-.12, .010}, {-.26, -.004}, {-.300, -.035}, {-.285, -.10}, {-.250, -.20}, {-.16, -.46}};
    Sheet(Surface::CarTrim, Grid(8, 7, [&](double u, double v) { const double* q = board[static_cast<int>(std::lround(v * 7))]; const double l = Mix(-in, in, u); return V3{fore + q[0] - .10 * std::pow(std::abs(l / in), 4), DeckY(fore, l) - .010 + q[1], l}; }), {-.5, 1, 0}, trim);
    const double wheel = -.36, dash = fore - .30;
    {
      Writer w = W(p, Surface::CarTrim);
      trim(w, {0, 0, 0}, {-.5, .6, 0});
      Soft(w, o.On(dash + .12, belt - .035, wheel), -.16, 0, -.19, .10, .075, .19, .030); // over the instruments
      Paint(w, {.020f, .020f, .021f});
      Base q = o.On(dash - .13, belt - .075, wheel); // the steering wheel, tilted towards the driver
      q = q.Roll(1.12); // its axis from the driver's chest forward and down
      Hoop(w, q, .182, .0145, 26, 7);
      Soft(w, q, -.055, -.022, -.075, .055, .020, .075, .014);
      for (const double t : {0.0, 2.0, -2.0}) Tube(w, q.At(-.040 * std::cos(t), 0, .060 * std::sin(t)), q.At(-.176 * std::cos(t), .004, .176 * std::sin(t)), .015, .011, 6);
      Tube(w, q.At(0, -.02, 0), q.At(0, -.26, 0), .026, .030, 8);
    }
    /** A cushion: a rounded block, its corners in the frame. */
    const auto cushion = [&](const Base& q, double wide, double high, double deep, double soft) {
      Points g = Grid(12, 6, [&](double u, double v) {
        const double t = 2 * kHalfTurn * (u >= 1 ? 0 : u), f = kHalfTurn * (v - .5), c = std::cos(f), x = std::cos(t), z = std::sin(t);
        const auto pw = [soft](double a) { return std::copysign(std::pow(std::abs(a), soft), a); };
        return V3{wide / 2 * pw(c) * pw(x), high / 2 * pw(std::sin(f)), deep / 2 * pw(c) * pw(z)};
      });
      Writer w = W(p, Surface::Cloth);
      for (const auto& col : g) for (const V3& e : col) {
        const auto sg = [](double a, double h, double s) { return std::copysign(std::pow(std::abs(a / h), 2 / s - 1), a) / h; };
        const V3 n = Norm(V3{sg(e.x, wide / 2, soft), sg(e.y, high / 2, soft), sg(e.z, deep / 2, soft)}), to = q.Dir(n.x, n.y, n.z);
        plush(w, e, to);
        w.Push(q.At(e.x, e.y, e.z), to, e.x + e.z * .5, e.y + e.z * .5);
      }
      w.Net(7, 13);
    };
    const auto frontSeat = [&](double l, double back) {
      cushion(o.On(back + .27, .40, l), .54, .17, .50, .42);
      const Base r = o.On(back + .02, .42, l).Roll(.36); // leaning back
      cushion(r.On(-.02, .30, 0), .15, .66, .48, .40);
      cushion(r.On(-.02, .745, 0), .10, .17, .26, .50);
      Writer w = W(p, Surface::Gloss);
      Paint(w, {.26f, .26f, .25f});
      for (const double z : {-.05, .05}) Tube(w, r.At(-.02, .60, z), r.At(-.02, .68, z), .006, .006, 6);
    };
    const double back = hip + .02;
    for (const double l : {-.36, .36}) frontSeat(l, back - .04 * Rand(l > 0 ? 12 : 13));
    if (b.panel) { // a wall behind the seats
      Sheet(Surface::CarTrim, Grid(1, 4, [&](double u, double v) { const double y = Mix(.25, b.roof - .06, v), l = Mix(b.wide - .10, b.head - .03, Ease(1.05, b.roof, y)); return V3{behind, y, Mix(-l, l, u)}; }), {1, 0, 0}, Dusty(.12, .12, .12));
      return;
    }
    const double bench = b.doors[2] + .16;
    cushion(o.On(bench + .22, .40, 0), .50, .18, 2 * in - .16, .38);
    const Base r = o.On(bench - .02, .43, 0).Roll(.42);
    cushion(r.On(-.02, .29, 0), .15, .62, 2 * in - .16, .36);
    if (car.kind == CarKind::Saloon || Rand(14) < .6) // the shelf, or the cover over the load
      Sheet(Surface::CarTrim, Grid(2, 4, [&](double u, double v) { const double s = Mix(behind - .06, bench - .20, u); return V3{s, DeckY(s, 0) - .035, Mix(-in + .02, in - .02, v)}; }), {0, 1, 0}, Dusty(.050, .050, .052));
    const double left = Rand(15);
    if (left < .22) { // a box on the back seat
      Writer w = W(p, Surface::CarTrim);
      Paint(w, {.25f, .165f, .095f});
      const Base q = o.On(bench + .20, .49, .30).Turned(.3 * Rand(16));
      Bar(w, q, -.17, 0, -.13, .17, .24, .13);
      Paint(w, {.33f, .25f, .16f});
      Bar(w, q, -.171, .2405, -.025, .171, .2412, .025);
    } else if (left < .42) { // papers under the windscreen
      Writer w = W(p, Surface::CarTrim);
      Paint(w, {.40f, .385f, .34f});
      const double s = fore - .02;
      for (int n = 0; n < 2; ++n) Bar(w, o.On(s - .02 * n, DeckY(fore, .3) + .004 + .0025 * n, .30 + .05 * n).Turned(.25 + .4 * n), -.105, 0, -.15, .105, .0022, .15);
    }
  }

  void Wheels() {
    constexpr int kSides = 34;
    static const double tyre[][2] = {{.200, -.090}, {.262, -.098}, {.293, -.086}, {kTyre, -.062}, {kTyre, -.024}, {.2975, -.022}, {.2975, -.012}, {kTyre, -.010}, {kTyre, .010}, {.2975, .012}, {.2975, .022}, {kTyre, .024}, {kTyre, .062}, {.293, .085}, {.262, .0965}, {.254, .0955}, {.250, .0945}, {.214, .089}, {.196, .074}};
    constexpr int kRings = static_cast<int>(sizeof(tyre) / sizeof(tyre[0]));
    const int style = static_cast<int>(Rand(3) * 3) % 3; // covers with slots, painted steel, spokes
    const double steer = Rand(4) < .35 ? (Rand(5) - .5) * .8 : 0;
    int which = 0;
    for (const double axle : {b.front, b.rear})
      for (const double sign : {-1.0, 1.0}) {
        ++which;
        const double turn = axle > 0 ? steer * sign : 0, l0 = plan0.At({0, axle / b.half}).z - .118, spin = 2 * kHalfTurn * Rand(static_cast<uint32_t>(30 + which));
        const bool lost = style == 0 && Rand(static_cast<uint32_t>(40 + which)) < .12;
        const int kind = lost ? 1 : style;
        // the wheel's own frame: out of the car, up, along it; the ground flattens the tyre a little
        const auto at = [&](double r, double out, double t) {
          double y = r * std::sin(t);
          const double low = std::max(0.0, -y - kTyre + .030) / .030, belly = r > .22 ? .010 * low * low * (r < .30 ? 1 : .3) : 0;
          y = std::max(y, -kTyre + .004 * (1 - std::min(1.0, low)));
          const double s = r * std::cos(t), z = out + std::copysign(belly, out);
          return V3{axle + s * std::cos(turn) - z * std::sin(turn), kTyre + y, l0 + s * std::sin(turn) + z * std::cos(turn)};
        };
        const Tone rubber = [this](Writer& w, V3, V3 n) { const double k = .020 + dust * (.022 + .05 * Unit(n.y)); w.r = static_cast<float>(k); w.g = static_cast<float>(k * .97); w.bl = static_cast<float>(k * .92); w.a = 1; };
        Points g(kSides + 1);
        for (int i = 0; i <= kSides; ++i) for (int j = 0; j < kRings; ++j) g[static_cast<size_t>(i)].push_back(at(tyre[j][0], tyre[j][1], spin + 2 * kHalfTurn * (i % kSides) / kSides));
        Rolled(Surface::CarTrim, g, rubber, sign, at(0, 0, 0));
        Rim(at, kind, spin, sign);
      }
  }
  /** A ring drawn round a middle: its front faces away from that. */
  void Rolled(Surface surface, const Points& g, const Tone& tone, double sign, V3 mid) {
    const V3 a = g[0][g[0].size() / 2];
    // the sign of the sheet is judged by one of its meshes, for as a whole a ring faces nowhere
    const V3 c = Cross(Sub(g[1][g[0].size() / 2 + 1], a), Sub(g[0][g[0].size() / 2 + 1], g[1][g[0].size() / 2])), away = Sub(a, mid);
    Points q = g;
    if (Dot(c, away) < 0) std::reverse(q.begin(), q.end());
    Sheet(surface, q, {0, 0, 0}, tone, sign);
  }
  /** What fills a tyre: a cover, painted steel or spokes, with real openings and the brake behind them. */
  void Rim(const std::function<V3(double, double, double)>& at, int kind, double spin, double sign) {
    const double fade = 1 - .45 * dust;
    const Tone silver = Dusty(.40 * fade, .40 * fade, .395 * fade), steel = Rand(27) < .5 ? Dusty(.020, .020, .021) : Dusty(.20, .20, .20), nut = Dusty(.17, .15, .13), black = Plain(.008, .008, .008), disc = Plain(.16, .125, .095);
    const Tone& own = kind == 1 ? steel : silver;
    const Surface skin = kind == 1 ? Surface::CarTrim : Surface::Gloss;
    const int n = kind == 0 ? 9 : kind == 1 ? 10 : 6;
    // radius, how far out; the openings lie between rings kFrom and kTo
    static const double profile[3][9][2] = {
        {{.200, .070}, {.204, .081}, {.194, .085}, {.180, .080}, {.166, .077}, {.108, .078}, {.086, .076}, {.050, .083}, {0, .085}},
        {{.200, .070}, {.204, .080}, {.196, .083}, {.186, .060}, {.150, .048}, {.112, .052}, {.092, .064}, {.055, .066}, {0, .060}},
        {{.200, .070}, {.204, .081}, {.194, .085}, {.181, .074}, {.164, .070}, {.082, .062}, {.062, .066}, {.036, .074}, {0, .076}}};
    constexpr int kFrom = 4, kTo = 5;
    const double open = kind == 0 ? .52 : kind == 1 ? .42 : .66; // of a turn's share of each
    const double narrow = kind == 2 ? .52 : .80;                 // what is left of that at its inner end
    for (int f = 0; f < n; ++f) {
      const double t0 = spin + 2 * kHalfTurn * f / n, step = 2 * kHalfTurn / n;
      constexpr int kAcross = 6;
      const auto angle = [&](int i, int j) { // the openings' edges run towards the middle
        const double w0 = open * (j <= kFrom ? 1 : j >= kTo ? narrow : 1) / 2, k = i <= 1 ? Mix(0, .5 - w0, i) : i >= kAcross - 1 ? Mix(.5 + w0, 1, i - kAcross + 1) : Mix(.5 - w0, .5 + w0, (i - 1) / static_cast<double>(kAcross - 2));
        return t0 + step * k;
      };
      Points g(kAcross + 1);
      for (int i = 0; i <= kAcross; ++i) for (int j = 0; j < 9; ++j) g[static_cast<size_t>(i)].push_back(at(profile[kind][j][0], profile[kind][j][1], angle(i, j)));
      const V3 out = Sub(at(0, 1, 0), at(0, 0, 0));
      const auto part = [&](int i0, int i1, int j0, int j1) {
        Points q;
        for (int i = i0; i <= i1; ++i) q.push_back({g[static_cast<size_t>(i)].begin() + j0, g[static_cast<size_t>(i)].begin() + j1 + 1});
        Sheet(skin, q, out, own, sign);
      };
      part(0, kAcross, 0, kFrom);
      part(0, 1, kFrom, kTo);
      part(kAcross - 1, kAcross, kFrom, kTo);
      part(0, kAcross, kTo, 8);
      // the thickness of the openings' edges
      std::vector<V3> rim;
      for (int i = 1; i < kAcross; ++i) rim.push_back(g[static_cast<size_t>(i)][kFrom]);
      for (int i = kAcross - 1; i >= 1; --i) rim.push_back(g[static_cast<size_t>(i)][kTo]);
      rim.push_back(rim.front());
      const V3 mid = at((profile[kind][kFrom][0] + profile[kind][kTo][0]) / 2, .065, angle(kAcross / 2, 0));
      Writer w = W(p, skin);
      for (size_t k = 0; k + 1 < rim.size(); ++k) {
        const V3 a = rim[k], c = rim[k + 1], d = Add(c, out, -.016), e = Add(a, out, -.016);
        V3 m = Norm(Cross(Sub(c, a), out));
        if (Dot(m, Sub(mid, Mix(a, c, .5))) < 0) m = {-m.x, -m.y, -m.z};
        own(w, a, m);
        w.r *= .55f; w.g *= .55f; w.bl *= .55f;
        w.Quad(Place(a, sign), Place(c, sign), Place(d, sign), Place(e, sign), Turn(m, sign));
      }
      if (kind != 0 && f < 5) { // its nuts
        Writer q = W(p, Surface::Gloss);
        const double t = spin + 2 * kHalfTurn * f / 5;
        nut(q, {0, 0, 0}, out);
        Bolt(q, Place(at(.050, kind == 1 ? .0655 : .069, t), sign), Turn(out, sign), .010, .010, t);
      }
    }
    // behind: the dark of the wheel, a brake disc
    const V3 out = Sub(at(0, 1, 0), at(0, 0, 0));
    const auto plate = [&](double r0, double r1, double z0, double z1, Surface s, const Tone& tone) { Sheet(s, Grid(18, 1, [&](double u, double v) { return at(Mix(r0, r1, v), Mix(z0, z1, v), 2 * kHalfTurn * (u >= 1 ? 0 : u)); }), out, tone, sign); };
    plate(.198, .186, .070, .010, Surface::CarTrim, Plain(.020, .020, .020)); // the rim's inside
    plate(.190, 0, .012, .012, Surface::CarTrim, black);
    plate(.128, .070, .022, .022, Surface::Gloss, disc);
    plate(.070, .060, .022, .045, Surface::CarTrim, black);
  }

  /** A cloth over a saloon, down to just above the floor, in folds along its hem. */
  void Cover() {
    static const float cloths[4][3] = {{.20f, .22f, .24f}, {.27f, .245f, .19f}, {.085f, .115f, .095f}, {.12f, .135f, .17f}};
    const float* dye = cloths[static_cast<int>(Rand(6) * 4) % 4];
    constexpr int round = 112, rows = 22;
    static const double part[rows + 1] = {0, .12, .24, .35, .45, .54, .62, .69, .755, .81, .86, .90, .935, .963, .985, .998, 1, 1, 1, 1, 1, 1, 1};
    static const double drop[rows + 1] = {1, 1, 1, 1, 1, 1, 1, 1, 1, .998, .995, .990, .978, .955, .915, .855, .77, .66, .54, .41, .28, .14, 0};
    const double a = bays::SizeOf(car.kind).length / 2 - .065, c = bays::SizeOf(car.kind).width / 2 - .065, shift = 6 * Rand(7);
    // its hem: a box with round corners, in even steps
    std::vector<V3> hem;
    std::vector<double> run{0};
    for (int k = 0; k <= 720; ++k) {
      const double t = 2 * kHalfTurn * k / 720, ct = std::cos(t), st = std::sin(t);
      hem.push_back({a * std::copysign(std::pow(std::abs(ct), .4), ct), 0, c * std::copysign(std::pow(std::abs(st), .4), st)});
      if (k) { const V3 d = Sub(hem[static_cast<size_t>(k)], hem[static_cast<size_t>(k) - 1]); run.push_back(run.back() + std::sqrt(Dot(d, d))); }
    }
    const double foot0 = b.back[0].first, foot1 = b.screen[0].first;
    Points g;
    size_t k0 = 0;
    for (int i = 0; i <= round; ++i) {
      const double want = run.back() * (i % round) / round, turn = 2 * kHalfTurn * (i % round) / round;
      if (i == round) k0 = 0;
      while (k0 + 2 < run.size() && run[k0 + 1] < want) ++k0;
      const double t = (want - run[k0]) / (run[k0 + 1] - run[k0]), hs = Mix(hem[k0].x, hem[k0 + 1].x, t), hl = Mix(hem[k0].z, hem[k0 + 1].z, t);
      g.emplace_back();
      for (int j = 0; j <= rows; ++j) {
        const double fall = 1 - drop[j], x = 19 * turn + shift + 1.3 * std::sin(3 * turn), waves = .034 * (std::pow(std::abs(std::sin(x / 2)), .6) - .62) + .012 * std::sin(31 * turn + 2 * shift + 2 * fall) + .005 * std::sin(43 * turn + 3 * shift);
        const double fold = std::max(0.0, fall - .06) * waves, q = std::hypot(hs, hl), s = hs * part[j] + hs / q * fold, l = hl * part[j] + hl / q * fold;
        // the car under it, its corners softened by the cloth
        const double cab = Unit((c - .05 - std::abs(l)) / .34), hump = Unit((s - foot0 + .10) / .75) * Unit((foot1 + .12 - s) / .85);
        const double soft = hump * hump * (3 - 2 * hump) * std::min(1.0, 1.25 * cab * (2 - cab));
        const double sag = -.012 * std::sin(6.3 * s + shift) * std::sin(5.1 * l + 2 * shift) * (1 - soft); // slack over the bonnet and the boot
        const double under = Mix(DeckY(std::max(-b.half + .2, std::min(b.half - .2, s)), l) + .006 + sag, b.roof + .025, Unit(soft));
        g.back().push_back({s, Mix(.055 + .025 * std::sin(5 * turn + shift), under, drop[j]), l});
      }
    }
    Sheet(Surface::Cloth, g, {0, 1, 0}, [&](Writer& w, V3 q, V3 n) {
      const double lies = dust * .8 * Unit(n.y), dirt = Mix(.55, 1.0, Unit((q.y - .05) / .4));
      w.r = static_cast<float>(Mix(dye[0], .23, lies) * dirt); w.g = static_cast<float>(Mix(dye[1], .21, lies) * dirt); w.bl = static_cast<float>(Mix(dye[2], .18, lies) * dirt); w.a = 1;
    });
  }

  void Build() {
    static const Tint colours[11] = {{.47f, .46f, .43f}, {.47f, .46f, .43f}, {.27f, .28f, .28f}, {.27f, .28f, .28f}, {.11f, .115f, .12f}, {.022f, .022f, .024f},
                                     {.022f, .040f, .105f}, {.150f, .020f, .020f}, {.024f, .075f, .048f}, {.31f, .265f, .18f}, {.12f, .20f, .26f}};
    paint = colours[static_cast<int>(Rand(8) * 11) % 11];
    dust = .35 + .55 * Rand(9);
    darkBumpers = b.panel ? Rand(28) < .7 : Rand(28) < .45;
    if (car.kind == CarKind::Covered) { Cover(); return; }
    Nets();
    Shell();
    Cabin();
    Lamps();
    Face();
    Inside();
    Details();
    Wheels();
  }
};

/** A car in its own frame, its nose towards x. Made once and kept: a hall with four of them has to be there within a frame, and to make one takes some 6 ms. */
std::shared_ptr<const Piece> Model(CarKind kind, uint32_t look) {
  struct Kept { CarKind kind; uint32_t look; std::shared_ptr<const Piece> piece; };
  constexpr size_t kMost = 48; // of some 1.5 MB each
  static std::mutex lock; // several levels build theirs on worker threads
  static std::vector<Kept> kept; // the one used last stands last
  {
    const std::lock_guard<std::mutex> hold(lock);
    for (size_t k = 0; k < kept.size(); ++k)
      if (kept[k].kind == kind && kept[k].look == look) {
        std::swap(kept[k], kept.back());
        return kept.back().piece;
      }
  }
  const std::shared_ptr<Piece> made = std::make_shared<Piece>();
  Car c;
  c.kind = kind;
  c.look = look;
  Builder(*made, c).Build();
  Settle(*made);
  for (Buffer& b : made->surf) {
    for (std::vector<float>* v : {&b.pos, &b.nrm, &b.uv0, &b.uv1, &b.col}) v->shrink_to_fit();
    b.idx.shrink_to_fit();
  }
  const std::lock_guard<std::mutex> hold(lock);
  if (kept.size() >= kMost) kept.erase(kept.begin());
  kept.push_back({kind, look, made});
  return made;
}

} // namespace

void CarPiece(Piece& p, const Car& c) {
  Collide(p, CarRect(c), 0, bays::SizeOf(c.kind).height);
  const double t = bays::CarTurn(c), ct = std::cos(t) * c.nose, st = std::sin(t) * c.nose;
  Base o;
  o.o = {c.x, 0, c.z}; o.x = {ct, 0, st}; o.z = {-st, 0, ct};
  Into(p, *Model(c.kind, c.look), o);
}

} // namespace mesh
} // namespace yr
