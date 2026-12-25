// How the creatures hold themselves and move. Feet stand where they were put down until they are lifted again: a foot on
// the ground goes back exactly as fast as the body goes on (Beast::gait), and knees and elbows follow from that.
#include "YRFlesh.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace flesh;
using drift::Cross;
using drift::Dot;
using drift::Length;
using drift::Unit;
using beast::Beast;
using beast::Kind;
using beast::Mood;

namespace {
constexpr double kPi = 3.14159265358979323846;

Turned operator*(const Turned& a, const Turned& b) { return {a * b.x, a * b.y, a * b.z}; }
Turned Back(const Turned& t) { return {{t.x.x, t.y.x, t.z.x}, {t.x.y, t.y.y, t.z.y}, {t.x.z, t.y.z, t.z.z}}; }
Turned Around(V3 axis, double a) {
  const V3 u = Unit(axis);
  const auto R = [&](V3 v) { return v * std::cos(a) + Cross(u, v) * std::sin(a) + u * (Dot(u, v) * (1 - std::cos(a))); };
  return {R({1, 0, 0}), R({0, 1, 0}), R({0, 0, 1})};
}
/** Nod: down with the head (towards -z) for more than 0. Turn: to its right. Tilt: over its right shoulder. */
Turned Nod(double a) { return Around({1, 0, 0}, -a); }
Turned Yaw(double a) { return Around({0, 1, 0}, -a); }
// the way the plan counts it: at nought it faces -z, a quarter on -x
Turned Heading(double a) { return Around({0, 1, 0}, a); }
Turned Tilt(double a) { return Around({0, 0, 1}, -a); }

struct Rig {
  const Skeleton& s;
  Limbs p;
  V3 At(int j) const { return s.at[static_cast<size_t>(j)]; }
  V3 Now(int j) const { return p.at[static_cast<size_t>(j)]; }
  Turned& Turn(int j) { return p.turn[static_cast<size_t>(j)]; }
  /** A joint where its parent has it, turned a little more. */
  void Follow(int j, const Turned& more = {}) {
    const int up = Skeleton::Parent(j);
    p.turn[static_cast<size_t>(j)] = p.turn[static_cast<size_t>(up)] * more;
    p.at[static_cast<size_t>(j)] = Now(up) + p.turn[static_cast<size_t>(up)] * (At(j) - At(up));
  }
  static Turned Frame(V3 along, V3 pole) { const V3 y = Unit(along), x = Unit(Cross(y, pole)); return {x, y, Cross(x, y)}; }
  /**
   * Upper and lower bone from where the upper one hangs to `to`; the middle joint stands out towards `pole`. The rest pose
   * has its middle joint towards `restPole`.
   */
  void Bend(int upper, V3 to, V3 pole, V3 restPole) {
    const int lower = upper + 1, end = upper + 2, parent = Skeleton::Parent(upper);
    const V3 a = Now(parent) + p.turn[static_cast<size_t>(parent)] * (At(upper) - At(parent));
    const double l1 = Length(At(lower) - At(upper)), l2 = Length(At(end) - At(lower));
    V3 d = to - a;
    const double far = std::clamp(Length(d), std::abs(l1 - l2) + .01, (l1 + l2) * .999);
    d = Unit(d);
    const double c = (l1 * l1 + far * far - l2 * l2) / (2 * l1 * far), h = l1 * std::sqrt(std::max(0.0, 1 - c * c));
    const V3 out = Unit(pole - d * Dot(pole, d)), mid = a + d * (l1 * c) + out * h, tip = a + d * far;
    p.at[static_cast<size_t>(upper)] = a;
    p.at[static_cast<size_t>(lower)] = mid;
    p.at[static_cast<size_t>(end)] = tip;
    p.turn[static_cast<size_t>(upper)] = Frame(mid - a, out) * Back(Frame(At(lower) - At(upper), restPole));
    p.turn[static_cast<size_t>(lower)] = Frame(tip - mid, out) * Back(Frame(At(end) - At(lower), restPole));
    p.turn[static_cast<size_t>(end)] = p.turn[static_cast<size_t>(lower)];
  }
};

/** Where a foot is in its stride: `on` for the part of it that it stands, x back and forth in half steps (1 far ahead), y how high, 0 to 1, and how far its heel has come up. */
struct Step { double x, y, roll; };
Step StepAt(double phase, double on) {
  double f = phase - std::floor(phase);
  if (f < on) { const double t = f / on; return {1 - 2 * t, 0, t > .62 ? (t - .62) / .38 : t < .12 ? -(1 - t / .12) * .45 : 0}; }
  f = (f - on) / (1 - on);
  const double e = f * f * (3 - 2 * f);
  return {-1 + 2 * e, std::pow(std::sin(kPi * std::pow(f, .8)), 1.0), f < .35 ? 1 - f / .35 : -.45 * Step01(.7, 1, f)};
}

/** People, and what was in one. */
Limbs Upright(const Body& body, const Beast& b, double t, bool bare) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const double k = s.tall / 1.75, id = b.id * 1.7, v = std::abs(b.speed), go = std::clamp(v / .7, 0.0, 1.0), run = std::clamp((v - 1.5) / 1.2, 0.0, 1.0);
  const double stride = beast::StrideOf(b.kind, b.speed), on = Mix(.61, .40, run), half = stride * on / 2 * go;
  const double breath = std::sin(t * (1.5 + 2.6 * run) + id), sway = std::sin(t * .53 + id) * (1 - go);
  const double bob = std::cos(b.gait * 4 * kPi) * go, side = std::sin(b.gait * 2 * kPi) * go;
  const double hunch = bare ? .30 : b.kind == Kind::Stealer ? .05 : .035;
  // the pelvis: low enough for the longer step
  const double leg = s.at[kThighL].y - s.at[kFootL].y;
  const double drop = leg - std::sqrt(std::max(.01, leg * leg - half * half * .82)) + .010 * k + .035 * run * k + (bare ? .055 * k : 0);
  r.p.at[kPelvis] = s.at[kPelvis] + V3{side * .018 * k + sway * .012, -drop + bob * -.010 * k * (1 + run), 0};
  r.Turn(kPelvis) = Yaw(side * -.09) * Tilt(std::cos(b.gait * 2 * kPi) * .035 * go) * Nod(.03 + .10 * run);
  r.Follow(kSpine, Nod(hunch * .5 + .10 * run + .008 * breath) * Yaw(side * .07));
  r.Follow(kChest, Nod(hunch * .6 + .06 * run - .012 * breath) * Yaw(side * .11));
  // it looks where headYaw says: the chest turns a little with it, the neck and the head do the rest
  const double look = b.headYaw, twitch = bare ? std::pow(std::max(0.0, std::sin(t * 1.9 + id) * std::sin(t * 4.7 + id)), 6) : 0;
  const double odd = b.kind == Kind::Stealer ? (bare ? .20 * std::sin(t * .7 + id) + .5 * twitch : .10 + .05 * std::sin(t * .31 + id)) : .05 * std::sin(t * .23 + id);
  r.Follow(kNeck, Heading(look * .40) * Nod(-hunch * .45 + .10 * (b.doing == 2 && go < .1 ? 1 : 0)));
  r.Follow(kHead, Heading(look * .60) * Tilt(odd) * Nod(-hunch * .75 - .16 * run + (b.doing == 2 && go < .1 ? .32 : 0) + .02 * std::sin(t * .9 + id)));
  r.Follow(kJaw, Nod(bare ? .04 + .22 * b.reach : 0));

  for (int left = 0; left < 2; ++left) {
    const int thigh = left ? kThighL : kThighR, foot = thigh + 2, sign = left ? -1 : 1;
    const Step st = StepAt(b.gait + (left ? 0 : .5), on);
    const V3 rest = s.at[static_cast<size_t>(foot)];
    const double lift = (.075 + .13 * run) * k * st.y * go, heel = st.roll * go;
    // rolling over the ball of the foot raises the ankle
    const double len = Length(s.tip[static_cast<size_t>(foot)] - rest), up = heel > 0 ? std::sin(heel * .75) * len * .9 : 0;
    const V3 to{rest.x * Mix(1, .72, go) + sign * .004, rest.y + lift + up, rest.z - st.x * half - (heel > 0 ? up * .35 : 0)};
    r.Bend(thigh, to, V3{sign * (.16 - .06 * go), 0, -1}, V3{0, 0, -1});
    r.Turn(foot) = Yaw(sign * .12) * Nod(heel > 0 ? heel * .75 : heel * .55);
  }

  for (int left = 0; left < 2; ++left) {
    const int arm = left ? kArmL : kArmR, hand = arm + 2, sign = left ? -1 : 1;
    // it hangs, and swings against the leg of its side
    const double swing = std::sin(b.gait * 2 * kPi + (left ? 0 : kPi) + .35) * go * -1;
    const Turned chest = r.Turn(kChest);
    const V3 shoulder = r.Now(kChest) + chest * (s.at[static_cast<size_t>(arm)] - s.at[kChest]);
    const double reach = Length(s.at[static_cast<size_t>(arm)] - s.at[static_cast<size_t>(arm + 1)]) + Length(s.at[static_cast<size_t>(arm + 1)] - s.at[static_cast<size_t>(hand)]);
    V3 to = shoulder + V3{sign * (.085 + .03 * run) * k, -reach * Mix(.970, .80, run * .8), -.030 * k - swing * (.17 + .13 * run) * k - .10 * run * k + (bare ? -.10 : 0)};
    V3 pole{sign * .35, -.15, 1};
    double curl = .10 + .35 * run;
    if (b.doing == 2 && go < .1 && !left && !bare && b.reach < .05) { // as if to look at a watch
      const double u = Step01(0, 1, std::min(b.since, 1.0)) * Step01(-.1, .8, b.pause);
      to = Blend(to, shoulder + V3{-.16 * k, -.26 * k, -.27 * k}, u);
      pole = {sign * .9, -.6, .3};
    }
    if (b.doing == 3 && go < .1 && !bare && b.reach < .05) { // hands folded before it
      const double u = Step01(-.1, .8, b.pause);
      to = Blend(to, r.Now(kPelvis) + V3{sign * .035 * k, (.06 + (left ? .02 : 0)) * k, -.175 * k}, u);
      pole = {sign * 1.0, -.2, .5};
      curl = Mix(curl, .55, u);
    }
    if (b.wave > 0 && !left) {
      const double u = Step01(0, .35, b.wave) * Step01(1.6, 1.25, b.wave);
      to = Blend(to, shoulder + V3{(.20 + .07 * std::sin(t * 8)) * k, .30 * k, -.17 * k}, u);
      pole = Blend(pole, V3{.7, -1, .25}, u);
      curl = Mix(curl, 0, u);
    }
    if (b.reach > 0) { // for whoever is in front of it
      const double u = Step01(0, 1, b.reach), shake = .02 * std::sin(t * 9 + left * 2);
      to = Blend(to, shoulder + V3{-sign * (.05 + shake) * k, (.02 + .05 * std::sin(t * 5 + left * 3)) * k, -reach * (.82 + .08 * std::sin(t * 6 + left * 2.5))}, u);
      pole = Blend(pole, V3{sign * 1.0, -.8, .2}, u);
      curl = Mix(curl, .25 + .25 * std::sin(t * 7 + left), u);
    }
    r.Bend(arm, to, pole, V3{0, 0, 1});
    const Turned fore = r.Turn(arm + 1);
    const double bent = b.reach > 0 ? -.75 * b.reach : 0;
    r.Turn(hand) = fore * Around({1, 0, 0}, -bent) * Around({0, 0, 1}, sign * .06);
    r.Follow(hand + 1, Around({0, 0, 1}, -sign * curl * 1.3));
    if (b.reach > 0) r.Follow(hand + 1, Around({1, 0, 0}, -.5 * b.reach) * Around({0, 0, 1}, -sign * curl));
  }
  r.p.at[kHang] = r.Now(kHead) + r.Turn(kHead) * (s.at[kHang] - s.at[kHead]);
  r.Turn(kHang) = Heading(look) * Nod(-.10 * run);
  return r.p;
}

Limbs OnFours(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const double id = b.id * 1.3, v = std::abs(b.speed), backwards = b.mood == Mood::Cower ? 1 : 0, go = std::clamp(v / .8 + backwards * .35, 0.0, 1.0), run = std::clamp((v - 1.5) / 1.2, 0.0, 1.0), low = Step01(0, 1, b.low);
  const double stride = beast::StrideOf(Kind::Hound, b.speed), on = Mix(.60, .36, run), half = stride * on / 2 * go;
  const double breath = std::sin(t * (2.6 + 3 * run) + id), a = b.gait * 2 * kPi;
  const double flex = std::sin(a) * run * go; // the back bends and stretches when it runs
  const double down = .035 + .23 * low + .05 * run + (half > .3 ? (half - .3) * .35 : 0);
  r.p.at[kPelvis] = s.at[kPelvis] + V3{std::sin(a) * .015 * go * (1 - run), -down * (1 + .15 * low) + .055 * std::sin(a + .6) * run + .008 * std::sin(2 * a) * go, low * .06};
  r.Turn(kPelvis) = Yaw(std::sin(a) * .08 * go * (1 - run)) * Nod(-.05 * low - .16 * flex);
  r.Follow(kSpine, Nod(.20 * flex + .010 * breath + .03 * low));
  r.Follow(kChest, Nod(.16 * flex + .10 * low - .05 * run) * Yaw(-std::sin(a) * .10 * go * (1 - run)));
  const bool threat = b.mood == Mood::Cower || b.mood == Mood::Come;
  r.Follow(kNeck, Heading(b.headYaw * .45) * Nod(-.12 - .22 * run - .16 * flex + .10 * low + .03 * std::sin(t * 1.1 + id)));
  r.Follow(kHead, Heading(b.headYaw * .55) * Tilt(.12 * std::sin(t * .8 + id) * (1 - run)) * Nod(-.10 - .12 * run - .22 * low));
  const double gape = b.mood == Mood::Chase ? .42 + .14 * std::sin(t * 7) : threat ? .20 + .05 * std::sin(t * 23) : .03 + .02 * breath;
  r.Follow(kJaw, Nod(gape));

  // walking and trotting: crosswise; running: both hands, then both feet
  const double lag[4] = {0, Mix(.5, .10, run), Mix(.5, .52, run), Mix(0, .62, run)}; // left hand, right hand, left foot, right foot
  for (int q = 0; q < 4; ++q) {
    const bool hind = q >= 2, left = q % 2 == 0;
    const int upper = hind ? (left ? kThighL : kThighR) : (left ? kArmL : kArmR), end = upper + 2, sign = left ? -1 : 1;
    const Step st = StepAt(b.gait + lag[q], on);
    const V3 rest = s.at[static_cast<size_t>(end)];
    const double lift = (.07 + .11 * run) * st.y * go, heel = std::max(0.0, st.roll) * go;
    const V3 to{rest.x * (1 + .22 * low - .10 * run), rest.y + lift + (hind ? .055 * heel : .105 * heel), rest.z - st.x * half - (hind ? .05 * run : -.02 * low)};
    if (hind) r.Bend(upper, to, V3{sign * (.75 + .5 * low), .25, -1}, V3{sign * .45, 0, -1});
    else r.Bend(upper, to, V3{sign * (.9 + .8 * low), .1, .85}, V3{sign * .55, 0, 1});
    r.Turn(end) = Nod(hind ? heel * .45 - .10 * st.y * go : heel * Mix(.62, .9, run) + Mix(.18, .5, run) * st.y * go);
    if (!hind) r.Follow(end + 1, Nod(heel * Mix(-.8, -.6, run) + st.y * go * Mix(.1, .5, run)));
  }
  r.p.at[kHang] = r.Now(kHead) + r.Turn(kHead) * (s.at[kHang] - s.at[kHead]);
  // the hair hangs, and trails when it runs
  r.Turn(kHang) = Heading(b.headYaw * .8) * Tilt(.05 * std::sin(t * 1.7 + id) + .10 * std::sin(a) * go) * Around({1, 0, 0}, -.55 * run - .10 * go + .05 * std::sin(2 * a + 1) * go);
  return r.p;
}

Limbs Grinning(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const double id = b.id * 2.1, chase = b.mood == Mood::Chase ? 1 : 0;
  const V3 at = body.bones.at[kHead];
  for (int j = 0; j < kJoints; ++j) r.p.at[static_cast<size_t>(j)] = at + V3{.012 * std::sin(t * .7 + id), .020 * std::sin(t * .9 + id) + .03 * std::sin(t * 11) * chase, 0};
  const Turned head = Heading(b.headYaw) * Tilt(.13 * std::sin(t * .37 + id) + .05 * std::sin(t * 13) * chase);
  for (Turned& q : r.p.turn) q = head;
  // open wider for a scream
  r.p.at[kJaw] = r.p.at[kJaw] + head * V3{0, -.055 * chase - .010 * (.5 + .5 * std::sin(t * .8 + id)), 0};
  return r.p;
}
} // namespace

double PersonLeft(double bare) { return 1 - Step01(.28, .85, bare); }
double RisenOut(double bare) { return Step01(.12, 1, bare); }

Limbs PoseOf(const Body& body, const Beast& b, double t) {
  switch (body.kind) {
    case Kind::Smiler: return Grinning(body, b, t);
    case Kind::Hound: return OnFours(body, b, t);
    default: return Upright(body, b, t, body.kind == Kind::Stealer && body.bones.tall > 2.1);
  }
}

void Move(const Hide& h, const Limbs& pose, const Skeleton& bones, Buffer& out) {
  const size_t n = h.rest.Verts();
  if (out.Verts() != n) out = h.rest;
  // each joint as a turn and a shift: three rows of four
  float bone[kJoints][12];
  for (size_t j = 0; j < kJoints; ++j) {
    const Turned& u = pose.turn[j];
    const V3 shift = pose.at[j] - u * bones.at[j];
    for (int r = 0; r < 3; ++r) { bone[j][r * 4] = static_cast<float>(u.x[r]); bone[j][r * 4 + 1] = static_cast<float>(u.y[r]); bone[j][r * 4 + 2] = static_cast<float>(u.z[r]); bone[j][r * 4 + 3] = static_cast<float>(shift[r]); }
  }
  const float* p = h.rest.pos.data();
  const float* m = h.rest.nrm.data();
  float *q = out.pos.data(), *w = out.nrm.data();
  for (size_t v = 0; v < n; ++v, p += 3, m += 3, q += 3, w += 3) {
    const Hide::Pull& pull = h.pulls[v];
    float a[12];
    for (int c = 0; c < 12; ++c) a[c] = bone[pull.joint[0]][c] * pull.share[0];
    for (int k = 1; k < 4; ++k) if (pull.share[k] > .004f) for (int c = 0; c < 12; ++c) a[c] += bone[pull.joint[k]][c] * pull.share[k];
    for (int r = 0; r < 3; ++r) { q[r] = a[r * 4] * p[0] + a[r * 4 + 1] * p[1] + a[r * 4 + 2] * p[2] + a[r * 4 + 3]; w[r] = a[r * 4] * m[0] + a[r * 4 + 1] * m[1] + a[r * 4 + 2] * m[2]; }
    const float l = 1 / std::sqrt(std::max(1e-12f, w[0] * w[0] + w[1] * w[1] + w[2] * w[2]));
    for (int r = 0; r < 3; ++r) w[r] *= l;
  }
}

Drawn DrawnOut(double bare, bool inside) {
  const double share = inside ? RisenOut(bare) : PersonLeft(bare);
  if (share <= .02) return {0, 1, 0};
  Drawn d;
  d.high = inside ? Mix(.62, 1, share) : Mix(.035, 1, share);
  d.wide = 1 + .25 * (1 - d.high);
  if (inside) d.up = -.9 * (1 - share);
  return d;
}

Piece BeastPiece(const Body& body, const Body* inside, const Beast& b, double t, double floor) {
  Piece out;
  const Turned way = Heading(b.yaw);
  const auto Add = [&](const Body& of, double high, double from, double glow) {
    const Limbs pose = PoseOf(of, b, t);
    for (const Hide& h : of.hides) {
      Buffer now;
      Move(h, pose, of.bones, now);
      for (size_t v = 0; v < now.Verts(); ++v) {
        const V3 p = way * V3{now.pos[v * 3] * (1 + .25 * (1 - high)), now.pos[v * 3 + 1] * high + from, now.pos[v * 3 + 2] * (1 + .25 * (1 - high))}, m = Unit(way * V3{now.nrm[v * 3] * high, now.nrm[v * 3 + 1], now.nrm[v * 3 + 2] * high});
        now.pos[v * 3] = static_cast<float>(p.x + b.at.x); now.pos[v * 3 + 1] = static_cast<float>(p.y + floor); now.pos[v * 3 + 2] = static_cast<float>(p.z + b.at.z);
        now.nrm[v * 3] = static_cast<float>(m.x); now.nrm[v * 3 + 1] = static_cast<float>(m.y); now.nrm[v * 3 + 2] = static_cast<float>(m.z);
        if (h.surface == Surface::Grin) for (size_t c = 0; c < 3; ++c) now.col[v * 4 + c] *= static_cast<float>(glow);
      }
      Buffer& to = out.surf[static_cast<size_t>(h.surface)];
      const uint32_t first = static_cast<uint32_t>(to.Verts());
      const auto Join2 = [](std::vector<float>& x, const std::vector<float>& y) { x.insert(x.end(), y.begin(), y.end()); };
      Join2(to.pos, now.pos); Join2(to.nrm, now.nrm); Join2(to.uv0, now.uv0); Join2(to.uv1, now.uv1); Join2(to.col, now.col);
      for (uint32_t i : now.idx) to.idx.push_back(first + i);
    }
  };
  if (b.kind == Kind::Stealer && inside && b.bare > 0) {
    for (const bool in : {false, true}) {
      const Drawn d = DrawnOut(b.bare, in);
      if (d.high > 0) Add(in ? *inside : body, d.high, d.up, 1);
    }
  } else Add(body, 1, 0, b.kind == Kind::Smiler ? b.shown : 1);
  return out;
}

} // namespace mesh
} // namespace yr
