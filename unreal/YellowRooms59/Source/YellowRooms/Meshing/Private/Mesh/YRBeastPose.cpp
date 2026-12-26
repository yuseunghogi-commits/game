// How the creatures hold themselves and move. Those on two feet move as recorded people did (Core/YRMotion.h), and lean,
// look, reach and lie on top of that; the others are worked out. Feet stand where they were put down until they are
// lifted again: a foot on the ground goes back exactly as fast as the body goes on (Beast::gait), and knees and elbows
// follow from that.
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

/** The shortest turn from one way to another. */
Turned Arc(V3 from, V3 to) {
  const V3 a = Unit(from), b = Unit(to), c = Cross(a, b);
  const double l = Length(c);
  return l < 1e-6 ? Turned{} : Around(c, std::atan2(l, Dot(a, b)));
}
/** Drawn out along one way. */
Turned Longer(V3 way, double by) { const V3 u = Unit(way); return {V3{1, 0, 0} + u * (u.x * (by - 1)), V3{0, 1, 0} + u * (u.y * (by - 1)), V3{0, 0, 1} + u * (u.z * (by - 1))}; }

struct Rig {
  const Skeleton& s;
  Limbs p;
  struct Wanted { V3 at, pole; Turned sole; };
  Wanted want[2] = {};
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
  void Bend(int upper, V3 to, V3 pole, V3 restPole, const V3* from = nullptr, double stretch = 1) {
    const int lower = upper + 1, end = upper + 2, parent = Skeleton::Parent(upper);
    const V3 a = from ? *from : Now(parent) + p.turn[static_cast<size_t>(parent)] * (At(upper) - At(parent));
    const double l1 = Length(At(lower) - At(upper)) * stretch, l2 = Length(At(end) - At(lower)) * stretch;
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
    if (stretch != 1) for (int j : {upper, lower}) p.turn[static_cast<size_t>(j)] = p.turn[static_cast<size_t>(j)] * Longer(At(j + 1) - At(j), stretch);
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

Turned TurnOf(const motion::Quat& q) {
  return {{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.w * q.z), 2 * (q.x * q.z - q.w * q.y)},
          {2 * (q.x * q.y - q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.w * q.x)},
          {2 * (q.x * q.z + q.w * q.y), 2 * (q.y * q.z - q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y)}};
}
/** Where a foot of a recorded movement is, seen from the evenly moving middle of the hips on the floor, in leg lengths. */
V3 AnkleOf(const motion::Frame& f, const Skeleton& s, double leg, int left) {
  const int thigh = left ? kThighL : kThighR, bone = left ? motion::kUpperLegL : motion::kUpperLegR;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const Turned hips = TurnOf(f.turn[motion::kHips]), up = hips * TurnOf(f.turn[static_cast<size_t>(bone)]), low = up * TurnOf(f.turn[static_cast<size_t>(bone + 1)]);
  const V3 a = Rest(thigh), k = Rest(thigh + 1), e = Rest(thigh + 2);
  const V3 at = V3{f.shift[0], std::min(.02, f.shift[1]), f.shift[2]} * leg + Rest(kPelvis) + hips * (a - Rest(kPelvis)) + (up * Arc(k - a, {0, -1, 0})) * (k - a) + (low * Arc(e - k, {0, -1, 0})) * (e - k);
  return (at - e) * (1 / leg);
}

/**
 * Nobody's feet stay quite still in a recording. For each movement: how far each foot has to be put right so that it does
 * while it stands, in leg lengths; it is taken back while the foot is in the air.
 */
struct Planted {
  std::vector<std::array<float, 3>> by[2]; // by the step of the recording
  V3 At(int left, double strides, double all) const {
    const auto& v = by[left];
    if (v.empty()) return {};
    double x = strides / all;
    x = (x - std::floor(x)) * static_cast<double>(v.size());
    const size_t i = static_cast<size_t>(x) % v.size(), j = (i + 1) % v.size();
    const double u = x - std::floor(x);
    return {Mix(v[i][0], v[j][0], u), Mix(v[i][1], v[j][1], u), Mix(v[i][2], v[j][2], u)};
  }
};
const Planted& PlantedOf(motion::Clip clip) {
  static const std::vector<Planted> all = [] {
    std::vector<Planted> out(static_cast<size_t>(motion::Clip::kCount));
    Skeleton s{}; // legs like everybody's
    const auto Put = [&s](int j, V3 at) { s.at[static_cast<size_t>(j)] = at; };
    Put(kPelvis, {0, .95, .01});
    for (int side : {-1, 1}) { const int j = side < 0 ? kThighL : kThighR; Put(j, {side * .088, .92, .005}); Put(j + 1, {side * .098, .50, -.005}); Put(j + 2, {side * .100, .085, .022}); }
    const double leg = .835;
    for (size_t c = 0; c < out.size(); ++c) {
      const motion::Track& t = motion::Of(static_cast<motion::Clip>(c));
      if (t.strides <= 0) continue;
      const int n = t.frames;
      const double step = static_cast<double>(t.strides) / n, on = t.stride * step; // the way of one frame
      for (int left = 0; left < 2; ++left) {
        std::vector<V3> at(static_cast<size_t>(n));
        for (int k = 0; k < n; ++k) at[static_cast<size_t>(k)] = AnkleOf(motion::At(static_cast<motion::Clip>(c), k * step), s, leg, left);
        // its lowest within a step either way: not every step of a recording comes down as far as the others
        const int half = std::max(1, static_cast<int>(.45 / step));
        std::vector<double> least(static_cast<size_t>(n), 9);
        for (int k = 0; k < n; ++k) for (int e = -half; e <= half; ++e) least[static_cast<size_t>(k)] = std::min(least[static_cast<size_t>(k)], at[static_cast<size_t>(((k + e) % n + n) % n)].y);
        auto& by = out[c].by[left];
        by.assign(static_cast<size_t>(n), {0, 0, 0});
        double x = 0, y = 0, z = 0;
        for (int round = 0; round < 3; ++round) for (int k = 0; k < n; ++k) {
          const V3 a = at[static_cast<size_t>(k)], b = at[static_cast<size_t>((k + 1) % n)];
          const double vx = b.x - a.x, vz = b.z - a.z - on; // over the floor
          const double stands = (1 - Step01(.020, .060, (a.y + b.y) / 2 - least[static_cast<size_t>(k)])) * (1 - Step01(.45, .95, std::hypot(vx, vz) / on));
          by[static_cast<size_t>(k)] = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
          const double back = (1 - stands) * std::min(1.0, 5.0 * step);
          x = (x - vx * stands) * (1 - back);
          z = (z - vz * stands) * (1 - back);
          y += (-std::clamp(b.y, -.05, .08) - y) * stands * std::min(1.0, 14 * step); // down to the floor
          y *= 1 - .4 * back;
        }
      }
    }
    return out;
  }();
  return all[static_cast<size_t>(clip)];
}

/** People, what was in one, and what once was one. */
Limbs OnTwo(const Body& body, const Beast& b, double t, bool bare) {
  using motion::Clip;
  using motion::Frame;
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const double k = s.tall / 1.75, id = b.id * 1.7, v = std::abs(b.speed);
  Beast how = b;
  how.bare = bare ? 1 : 0;
  const beast::Manner m = beast::MannerOf(how);
  const double run = beast::RunOf(how, m), go = std::max(Step01(0, .42, v), .38 * b.shuffle), leg = Rest(kThighL).y - Rest(kFootL).y;

  // the recordings, each of them at its own place: a stand goes on by itself, a walk and a run come down together
  const double gait = b.gait + b.look % 4;
  Frame f = motion::At(m.stand, t * (.93 + .012 * (b.look % 11)) + b.look % 97);
  if (go > 0) {
    Frame moving = motion::At(m.walk, gait);
    if (run > 0) moving = Mixed(moving, motion::At(m.run, gait), run);
    f = Mixed(f, moving, go);
  }
  const double stride = motion::Of(m.walk).stride * (1 - run) + motion::Of(m.run).stride * run;
  const double longer = Mix(1, std::clamp(beast::StrideOf(how) / (stride * leg), .5, 1.7), Step01(.1, .5, v));

  // a drowner on its back: it sits up, draws its feet in and stands
  const double up = 1 - b.low, awake = Step01(.45, 1, up), lying = 1 - Step01(0, .6, up);
  if (b.low > 0) { Frame still = f; for (motion::Quat& q : still.turn) q = {}; f = Mixed(still, f, awake); }

  std::array<Turned, motion::kBones> to; // of each bone from the figure with its arms held out
  for (int j = 0; j < motion::kBones; ++j) {
    const Turned own = TurnOf(f.turn[static_cast<size_t>(j)]);
    const int before = motion::Before(j);
    to[static_cast<size_t>(j)] = before < 0 ? own : to[static_cast<size_t>(before)] * own;
  }
  const auto Own = [&](int j) { return TurnOf(f.turn[static_cast<size_t>(j)]); };

  // hips, back and head
  const Turned lean = Tilt(-.16 * b.bank) * Nod(.13 * b.lean);
  r.p.at[kPelvis] = Rest(kPelvis) + V3{f.shift[0] * leg, std::min(.02, f.shift[1]) * leg, f.shift[2] * leg - .05 * b.lean * k};
  r.Turn(kPelvis) = lean * Own(motion::kHips);
  if (b.low > 0) {
    const double high = Mix(.135 * k, .40 * k, Step01(.25, .62, up));
    r.p.at[kPelvis] = Blend(V3{0, high, 0}, r.p.at[kPelvis], Step01(.55, 1, up));
    r.Turn(kPelvis) = Nod(-kPi / 2 * lying + .55 * Step01(.35, .62, up) * (1 - Step01(.7, 1, up))) * r.Turn(kPelvis);
  }
  const double hunch = bare ? .16 : 0;
  r.Follow(kSpine, Own(motion::kBelly) * Nod(hunch + .05 * b.lean));
  r.Follow(kChest, Own(motion::kRibs) * Nod(hunch * .8 + .03 * b.lean) * Heading(b.headYaw * .12));
  // it looks where headYaw says: the more of that, the less the head goes its own way
  const double look = b.headYaw, own = 1 - .8 * Step01(.1, .8, std::abs(look));
  const auto Less = [&](int j) { return TurnOf(motion::Mixed(motion::Quat{}, f.turn[static_cast<size_t>(j)], own)); };
  const double twitch = bare ? std::pow(std::max(0.0, std::sin(t * 1.9 + id) * std::sin(t * 4.7 + id)), 6) : 0;
  const double odd = b.kind == Kind::Stealer ? (bare ? .22 * std::sin(t * .7 + id) + .5 * twitch : .09 + .04 * std::sin(t * .31 + id)) : b.kind == Kind::Partygoer ? .16 * std::sin(t * .8 + id) : 0;
  r.Follow(kNeck, Heading(look * .36) * Less(motion::kNape) * Nod(-hunch * .7));
  r.Follow(kHead, Heading(look * .52) * Less(motion::kSkull) * Tilt(odd) * Nod(-hunch * .9));
  const double gape = b.kind == Kind::Wretch ? .16 + .08 * std::sin(t * 1.3 + id) + .16 * b.reach : bare ? .05 + .20 * b.reach : 0;
  r.Follow(kJaw, Nod(gape));

  for (int left = 0; left < 2; ++left) {
    const int thigh = left ? kThighL : kThighR, shin = thigh + 1, foot = thigh + 2, bone = left ? motion::kUpperLegL : motion::kUpperLegR;
    const auto G = [&](int n) { return to[static_cast<size_t>(bone + n)]; };
    const V3 hip = r.Now(kPelvis) + r.Turn(kPelvis) * (Rest(thigh) - Rest(kPelvis));
    // where the recorded leg has its foot, seen from hips that do not lean
    const V3 h0 = V3{f.shift[0] * leg, std::min(.02, f.shift[1]) * leg, f.shift[2] * leg} + Rest(kPelvis) + Own(motion::kHips) * (Rest(thigh) - Rest(kPelvis));
    const Turned g0 = G(0) * Arc(Rest(shin) - Rest(thigh), {0, -1, 0}), g1 = G(1) * Arc(Rest(foot) - Rest(shin), {0, -1, 0});
    const V3 knee = h0 + g0 * (Rest(shin) - Rest(thigh)), ankle = knee + g1 * (Rest(foot) - Rest(shin));
    V3 at = ankle;
    if (go > 0) {
      const V3 right = PlantedOf(m.walk).At(left, gait, motion::Of(m.walk).strides) * (1 - run) + (run > 0 ? PlantedOf(m.run).At(left, gait, motion::Of(m.run).strides) * run : V3{});
      at = at + right * (leg * go);
    }
    at.z = Rest(foot).z + (at.z - Rest(foot).z) * longer;
    at.y = std::max(at.y, Rest(foot).y - .012 * k);
    V3 pole = Unit(Blend(ankle, h0, .5) * -1.0 + knee) + V3{0, 0, -.35};
    Turned sole = G(2);
    if (b.low > 0) {
      const double in = Step01(.18, .58, up), stand = Step01(.55, .95, up);
      const V3 far{Rest(foot).x * 1.25, Mix(.10 * k, Rest(foot).y, in), Mix(-leg * .995, -.16 * k, in)};
      at = Blend(far, at, stand);
      pole = Blend(V3{(left ? -1 : 1) * .3, 1, -.6}, pole, stand);
      sole = Nod(-kPi / 2 * .42 * (1 - in)) * G(2);
    }
    // a leg is only so long: the hips come down to it
    const double most = (Length(Rest(shin) - Rest(thigh)) + Length(Rest(foot) - Rest(shin))) * .997, side = std::hypot(at.x - hip.x, at.z - hip.z);
    const double over = hip.y - (at.y + std::sqrt(std::max(.02, most * most - side * side)));
    if (over > 0) for (int j = kPelvis; j <= kJaw; ++j) r.p.at[static_cast<size_t>(j)].y -= over;
    r.want[left] = {at, pole, sole};
  }
  for (int left = 0; left < 2; ++left) { // now that the hips stay where they are
    const int thigh = left ? kThighL : kThighR;
    r.Bend(thigh, r.want[left].at, r.want[left].pole, V3{0, 0, -1});
    r.Turn(thigh + 2) = r.want[left].sole;
  }

  const V3 breast{0, 1.43 * k, .03 * k};
  const bool plain = b.look % 9 >= 7 && b.kind == Kind::Faceling;
  for (int left = 0; left < 2; ++left) {
    const int arm = left ? kArmL : kArmR, fore = arm + 1, hand = arm + 2, sign = left ? -1 : 1, bone = left ? motion::kCollarL : motion::kCollarR;
    const Turned chest = r.Turn(kChest), shift = chest * Back(to[motion::kRibs]); // what the back does besides the recording
    const V3 side{static_cast<double>(sign), 0, 0};
    const auto G = [&](int n) { return shift * to[static_cast<size_t>(bone + n)]; };
    const V3 shoulder = r.Now(kChest) + chest * (Rest(arm) - Rest(kChest)) + (G(0) * (Rest(arm) - breast) - chest * (Rest(arm) - breast)) * .8;
    const Turned g1 = G(1) * Arc(Rest(fore) - Rest(arm), side), g2 = G(2) * Arc(Rest(hand) - Rest(fore), side), g3 = G(3) * Arc(Rest(hand + 1) - Rest(hand), side);
    const V3 elbow = shoulder + g1 * (Rest(fore) - Rest(arm)), wrist = elbow + g2 * (Rest(hand) - Rest(fore));
    r.p.at[static_cast<size_t>(arm)] = shoulder;
    r.p.at[static_cast<size_t>(fore)] = elbow;
    r.p.at[static_cast<size_t>(hand)] = wrist;
    r.Turn(arm) = g1; r.Turn(fore) = g2; r.Turn(hand) = g3;

    const double reach = Length(Rest(fore) - Rest(arm)) + Length(Rest(hand) - Rest(fore));
    double curl = .12 + .30 * run, other = 0, stretch = 1, bent = 0; // how much of what follows
    V3 at = wrist, pole = elbow - Blend(shoulder, wrist, .5) + V3{0, 0, .04};
    const auto Then = [&](double u, V3 goal, V3 out, double fist) { at = Blend(at, goal, u); pole = Blend(Unit(pole), Unit(out), u); curl = Mix(curl, fist, u); other = std::max(other, u); };
    if (plain && b.doing == 2 && go < .1 && !left && b.reach < .05) // as if to look at a watch
      Then(Step01(0, 1, std::min(b.since, 1.0)) * Step01(-.1, .8, b.pause), shoulder + V3{-.16 * k, -.26 * k, -.27 * k}, {sign * .9, -.6, .3}, .1);
    if (b.low > 0) { // it pushes itself up
      const double push = Step01(.05, .3, up) * (1 - Step01(.5, .75, up)), lie = 1 - Step01(.05, .3, up);
      Then(lie, r.Now(kPelvis) + V3{sign * (.42 + .05 * std::sin(t * .8 + left * 2)) * k, .02, .16 * k}, {sign * 1.0, .12, 0}, .15);
      Then(push, {sign * .30 * k, .10 * k, .30 * k}, {sign * .4, .3, 1}, 0);
    }
    if (b.wave > 0 && !left) {
      const double u = Step01(0, .35, b.wave) * Step01(1.6, 1.25, b.wave), wide = b.kind == Kind::Partygoer ? 1.5 : 1;
      Then(u, shoulder + V3{(.20 + .08 * wide * std::sin(t * 7.3)) * k * wide, (.34 + .02 * std::cos(t * 7.3)) * k * wide, -.17 * k}, {.7, -1, .25}, 0);
    }
    if (b.reach > 0) {
      const double u = Step01(0, 1, b.reach), late = Step01(0, 1, b.reach * 1.4 - (left ? .4 : 0)), grab = std::sin(t * 6.3 + left * 2.6);
      if (b.kind == Kind::Duller) {
        if (!left) { stretch = Mix(1, (beast::kThrough + .25) / reach, u); Then(u, shoulder + V3{-.04 * k, (-.16 + .03 * grab) * k, -reach * stretch * .97}, {1, -.5, .2}, .15 + .3 * std::max(0.0, grab)); }
      } else {
        // for whoever is in front of it: one hand before the other, open, wide of its face
        Then(late, shoulder + V3{sign * (.10 + .04 * grab) * k, (-.10 + .05 * std::cos(t * 4.1 + left)) * k, -reach * (.80 + .10 * grab)}, {sign * 1.0, -.9, .25}, .10 + .25 * std::max(0.0, grab));
        bent = .55 * late;
      }
    }
    if (other > 0) {
      const Turned was = r.Turn(hand);
      r.Bend(arm, at, pole, V3{0, 0, 1}, &shoulder, stretch);
      if (stretch > 1) r.Turn(hand) = r.Turn(fore) * Longer(Rest(hand) - Rest(fore), 1 / stretch);
      r.Turn(hand) = r.Turn(hand) * Around({1, 0, 0}, bent);
      if (other < .5) r.Turn(hand) = was;
    }
    r.Follow(hand + 1, Around({0, 0, 1}, -sign * curl * 1.2));
  }
  r.p.at[kHang] = r.Now(kHead) + r.Turn(kHead) * (Rest(kHang) - Rest(kHead));
  // hair keeps hanging down, and lags behind what the head does
  r.Turn(kHang) = Heading(look * .9) * Tilt(.08 * b.bank) * Nod(-.10 * run - .10 * b.lean + .04 * std::sin(b.gait * 4 * kPi - .8) * go) * (b.low > 0 ? Nod(-kPi / 2 * lying) : Turned{});
  return r.p;
}

Limbs OnFours(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const double id = b.id * 1.3, v = std::abs(b.speed), backwards = b.mood == Mood::Cower ? 1 : 0, go = std::clamp(v / .8 + backwards * .35, 0.0, 1.0), run = std::clamp((v - 1.5) / 1.2, 0.0, 1.0), low = Step01(0, 1, b.low);
  const double stride = beast::StrideOf(b), on = Mix(.60, .36, run), half = stride * on / 2 * go;
  const double breath = std::sin(t * (2.6 + 3 * run) + id), a = b.gait * 2 * kPi;
  const double flex = (std::sin(a) + .28 * std::sin(2 * a + .9)) * run * go; // the back bends and stretches when it runs
  const double uneven = .5 * std::sin(b.gait * 2.3 + id) + .5 * std::sin(b.gait * 1.37 + 2 * id); // no two strides are the same
  const double down = .035 + .23 * low + .05 * run + (half > .3 ? (half - .3) * .35 : 0);
  r.p.at[kPelvis] = s.at[kPelvis] + V3{std::sin(a) * .015 * go * (1 - run), -down * (1 + .15 * low) + .055 * std::sin(a + .6) * run + .008 * std::sin(2 * a) * go, low * .06};
  r.Turn(kPelvis) = Tilt(-.22 * b.bank + .05 * std::cos(a) * go * (1 - run) + .03 * uneven * go) * Yaw(std::sin(a) * .11 * go * (1 - run)) * Nod(-.05 * low - .17 * flex + .10 * b.lean);
  r.Follow(kSpine, Nod(.20 * flex + .010 * breath + .03 * low));
  r.Follow(kChest, Nod(.16 * flex + .10 * low - .05 * run + .08 * b.lean) * Heading(.25 * b.bank) * Tilt(-.06 * std::cos(a) * go * (1 - run)) * Yaw(-std::sin(a) * .15 * go * (1 - run)));
  const bool threat = b.mood == Mood::Cower || b.mood == Mood::Come;
  r.Follow(kNeck, Heading(b.headYaw * .45) * Nod(-.12 - .22 * run - .24 * flex + .10 * low + .05 * std::sin(2 * a + .5) * go * (1 - run) + .03 * std::sin(t * 1.1 + id) - .08 * b.lean));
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
    const double lift = (.07 + .11 * run) * (1 + .22 * uneven * (left ? 1 : -1)) * st.y * go, heel = std::max(0.0, st.roll) * go;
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

/** A knot of limbs: six that reach the floor and go one after another, none quite like the next. */
Limbs Knotted(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const double id = b.id * 1.9, v = std::abs(b.speed), go = Step01(0, .5, v), run = Step01(1, 2.6, v), a = b.gait * 2 * kPi;
  const double breath = std::sin(t * 1.4 + id) * (1 - go);
  const V3 mid = Rest(kPelvis) + V3{.035 * std::sin(a + 1) * go, (.012 * breath - .05 * run) + (.030 + .035 * run) * std::sin(2 * a + .7) * go, -.03 * std::sin(2 * a) * go};
  const Turned roll = Tilt(.13 * std::sin(a + .4) * go + .05 * std::sin(t * .8 + id)) * Nod(.10 * std::sin(2 * a + 1.9) * go + .12 * b.lean + .10 * run - .25 * b.reach) * Heading(.12 * std::sin(a) * go);
  for (int j = 0; j < kJoints; ++j) { r.p.at[static_cast<size_t>(j)] = mid + roll * (Rest(j) - Rest(kPelvis)); r.Turn(j) = roll; }
  static const int limb[6][3] = {{kArmR, kForeR, kHandR}, {kArmL, kForeL, kHandL}, {kThighL, kShinL, kFootL}, {kThighR, kShinR, kFootR}, {kSpine, kChest, kNeck}, {kHead, kJaw, kHang}};
  static const double when[6] = {0, .52, .20, .73, .36, .86}, high[6] = {.13, .10, .09, .12, .08, .11};
  const double on = Mix(.66, .46, run), half = beast::StrideOf(b) * on / 2 * go;
  for (int q = 0; q < 6; ++q) {
    const int j0 = limb[q][0], j1 = limb[q][1], j2 = limb[q][2];
    const Step st = StepAt(b.gait + when[q], on);
    const V3 root = r.Now(j0), rest = Rest(j2), out = Unit(V3{rest.x, 0, rest.z});
    V3 to = rest + V3{0, (high[q] + .10 * run) * st.y * go, -st.x * half} - out * (.10 * std::abs(st.x) * half);
    V3 pole = out * .8 + V3{0, 1, 0};
    double stretch = 1;
    if (q == 0 && b.reach > 0) { // the longest
      const double u = Step01(0, 1, b.reach);
      stretch = Mix(1, 1.45, Step01(.6, 1, b.reach));
      to = Blend(to, V3{.05 + .08 * std::sin(t * 5), .62 + .10 * std::sin(t * 3.3), -.95 * stretch}, u);
      pole = Blend(pole, V3{.4, 1, .1}, u);
    } else if (go < .3) to = to + V3{0, .03 * std::pow(std::max(0.0, std::sin(t * 1.1 + q * 2.1 + id)), 12), 0}; // now and then one feels about
    const double l1 = Length(Rest(j1) - Rest(j0)) * stretch, l2 = Length(rest - Rest(j1)) * stretch;
    V3 d = to - root;
    const double far = std::clamp(Length(d), std::abs(l1 - l2) + .01, (l1 + l2) * .999);
    d = Unit(d);
    const double c = (l1 * l1 + far * far - l2 * l2) / (2 * l1 * far), h = l1 * std::sqrt(std::max(0.0, 1 - c * c));
    const V3 side = Unit(pole - d * Dot(pole, d)), knee = root + d * (l1 * c) + side * h, tip = root + d * far, restPole = Unit(V3{rest.x, 0, rest.z}) * .8 + V3{0, 1, 0};
    r.p.at[static_cast<size_t>(j1)] = knee;
    r.p.at[static_cast<size_t>(j2)] = tip;
    r.Turn(j0) = Rig::Frame(knee - root, side) * Back(Rig::Frame(Rest(j1) - Rest(j0), restPole)) * Longer(Rest(j1) - Rest(j0), stretch);
    r.Turn(j1) = Rig::Frame(tip - knee, side) * Back(Rig::Frame(rest - Rest(j1), restPole)) * Longer(rest - Rest(j1), stretch);
    r.Turn(j2) = q == 0 ? Around({1, 0, 0}, 1.2 * Step01(0, 1, b.reach)) : Turned{};
  }
  for (int left = 0; left < 2; ++left) r.Follow(left ? kFingerL : kFingerR, Nod(left ? 0 : .5 * b.reach * std::sin(t * 6)));
  return r.p;
}

/** A moth: its wings beat, its body hangs a little and jerks with them. */
Limbs Winged(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const double beat = b.gait * 2 * kPi, id = b.id * 1.1, flap = std::sin(beat), late = std::sin(beat - .55);
  r.p.at[kPelvis] = s.at[kPelvis] + V3{0, -.012 * flap, 0};
  r.Turn(kPelvis) = Tilt(.45 * b.bank) * Nod(-.35 + .06 * std::cos(beat) + .12 * std::sin(t * 2 + id));
  for (int j = 1; j < kJoints; ++j) r.Follow(j);
  for (int left = 0; left < 2; ++left) {
    const double sign = left ? 1 : -1;
    r.Follow(left ? kArmL : kArmR, Tilt(sign * (.28 + .92 * flap)) * Around({1, 0, 0}, .30 * std::cos(beat)));
    r.Follow(left ? kThighL : kThighR, Tilt(sign * (.16 + .78 * late)));
    for (int j : {left ? kForeL : kForeR, left ? kShinL : kShinR}) r.Follow(j, Tilt(sign * -.22 * std::cos(beat - .4)));
  }
  r.Follow(kSpine, Nod(.10 * std::sin(beat - 1)));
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
  Limbs l;
  switch (body.kind) {
    case Kind::Smiler: return Grinning(body, b, t);
    case Kind::Moth: return Winged(body, b, t);
    case Kind::Hound: l = OnFours(body, b, t); break;
    case Kind::Clump: l = Knotted(body, b, t); break;
    default: l = OnTwo(body, b, t, body.kind == Kind::Stealer && body.bones.tall > 2.1); break;
  }
  l.floor = 0; // soles and hems give way to it
  if (body.kind == Kind::Drowner) l.lying = Step01(.55, 1, b.low);
  return l;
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
  const float under = static_cast<float>(pose.floor);
  for (size_t v = 0; v < n; ++v, p += 3, m += 3, q += 3, w += 3) {
    const Hide::Pull& pull = h.pulls[v];
    float a[12];
    for (int c = 0; c < 12; ++c) a[c] = bone[pull.joint[0]][c] * pull.share[0];
    for (int k = 1; k < 4; ++k) if (pull.share[k] > .004f) for (int c = 0; c < 12; ++c) a[c] += bone[pull.joint[k]][c] * pull.share[k];
    for (int r = 0; r < 3; ++r) { q[r] = a[r * 4] * p[0] + a[r * 4 + 1] * p[1] + a[r * 4 + 2] * p[2] + a[r * 4 + 3]; w[r] = a[r * 4] * m[0] + a[r * 4 + 1] * m[1] + a[r * 4 + 2] * m[2]; }
    q[1] = std::max(q[1], under);
    if (pose.lying > 0 && q[1] > .2f) q[1] += static_cast<float>(pose.lying) * (.2f + .13f * (1 - std::exp(-(q[1] - .2f) / .13f)) - q[1]); // cloth falls flat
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
        now.pos[v * 3] = static_cast<float>(p.x + b.at.x); now.pos[v * 3 + 1] = static_cast<float>(p.y + floor + b.height); now.pos[v * 3 + 2] = static_cast<float>(p.z + b.at.z);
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
