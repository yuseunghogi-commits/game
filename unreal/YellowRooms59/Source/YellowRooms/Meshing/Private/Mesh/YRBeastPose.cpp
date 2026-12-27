// How the creatures hold themselves. Those on two feet move as recorded people did (Core/YRMotion.h), and lean, look,
// reach and lie on top of that; the others are worked out. A foot stands where it was put down (Beast::soles) until it is
// lifted again, and knees and elbows follow from that.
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
  struct Wanted { V3 at, pole; Turned sole, toes; };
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
  /** A bone that bends in the plane with that normal: however far it is folded, it does not turn over. */
  static Turned Frame(V3 along, V3 normal) { const V3 y = Unit(along), z = Unit(Cross(normal, y)); return {Cross(y, z), y, z}; }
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
    const V3 out = Unit(pole - d * Dot(pole, d)), mid = a + d * (l1 * c) + out * h, tip = a + d * far, now = Cross(d, out), was = Cross(At(end) - At(upper), restPole);
    p.at[static_cast<size_t>(upper)] = a;
    p.at[static_cast<size_t>(lower)] = mid;
    p.at[static_cast<size_t>(end)] = tip;
    p.turn[static_cast<size_t>(upper)] = Frame(mid - a, now) * Back(Frame(At(lower) - At(upper), was));
    p.turn[static_cast<size_t>(lower)] = Frame(tip - mid, now) * Back(Frame(At(end) - At(lower), was));
    p.turn[static_cast<size_t>(end)] = p.turn[static_cast<size_t>(lower)];
    if (stretch != 1) for (int j : {upper, lower}) p.turn[static_cast<size_t>(j)] = p.turn[static_cast<size_t>(j)] * Longer(At(j + 1) - At(j), stretch);
  }
};

Turned TurnOf(const motion::Quat& q) {
  return {{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.w * q.z), 2 * (q.x * q.z - q.w * q.y)},
          {2 * (q.x * q.y - q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.w * q.x)},
          {2 * (q.x * q.z + q.w * q.y), 2 * (q.y * q.z - q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y)}};
}
motion::Quat QuatOf(const Turned& t) {
  const double w = std::sqrt(std::max(0.0, 1 + t.x.x + t.y.y + t.z.z)) / 2;
  if (w > .1) return {w, (t.y.z - t.z.y) / (4 * w), (t.z.x - t.x.z) / (4 * w), (t.x.y - t.y.x) / (4 * w)};
  const double x = std::sqrt(std::max(0.0, 1 + t.x.x - t.y.y - t.z.z)) / 2, y = std::sqrt(std::max(0.0, 1 - t.x.x + t.y.y - t.z.z)) / 2, z = std::sqrt(std::max(0.0, 1 - t.x.x - t.y.y + t.z.z)) / 2;
  const double sy = t.x.y + t.y.x < 0 ? -1 : 1, sz = t.x.z + t.z.x < 0 ? -1 : 1;
  return x >= y && x >= z ? motion::Quat{w * (t.y.z < t.z.y ? -1 : 1), x, y * sy, z * sz} : y >= z ? motion::Quat{w * (t.z.x < t.x.z ? -1 : 1), x * sy, y, z * (t.y.z + t.z.y < 0 ? -1 : 1)} : motion::Quat{w * (t.x.y < t.y.x ? -1 : 1), x * sz, y * (t.y.z + t.z.y < 0 ? -1 : 1), z};
}
/** So much of a turn. */
Turned Part(const Turned& t, double much) { return TurnOf(motion::Mixed(motion::Quat{}, QuatOf(t), much)); }
/** What of it is a turn about the upright. */
double RoundOf(const Turned& t) { const V3 f = t * V3{0, 0, -1}; return std::atan2(-f.x, -f.z); }

/** -1 to 1, wandering: never the same twice, about once a second for t in seconds. */
double Sway(uint32_t seed, double t) {
  const double f = std::floor(t), u = t - f, e = u * u * (3 - 2 * u);
  const auto At = [&](double k) { return Hash(seed, static_cast<uint32_t>(static_cast<int64_t>(k))) / 2147483648.0 - 1; };
  return Mix(At(f), At(f + 1), e);
}
/** Now and then a jerk, 0 to 1. */
double Jerk(uint32_t seed, double t, double each) {
  const double k = std::floor(t / each), u = t - k * each;
  Rng r(Hash(seed, static_cast<uint32_t>(static_cast<int64_t>(k)), 5));
  const double at = r.Range(0, each - .5), since = u - at;
  return since < 0 || r.Chance(.35) ? 0 : r.Range(.4, 1) * Step01(0, .06, since) * std::exp(-since * 7);
}

/** From a place inside of somebody's hips the way out, seen from the middle of them; nothing for one outside. */
V3 OutOf(const Girth& g, V3 p, double gap) {
  const double at = (p.y - g.low) / g.step;
  if (at <= -1 || at >= Girth::kMany) return {};
  const double all = Step01(-1, 0, at) * Step01(Girth::kMany, Girth::kMany - 2, at), u = std::clamp(at, 0.0, Girth::kMany - 1.001);
  const size_t k = static_cast<size_t>(u);
  const auto Of = [&](const std::array<double, Girth::kMany>& a) { return Mix(a[k], a[k + 1], u - static_cast<double>(k)) + gap; };
  const double x = p.x / Of(g.wide), z = p.z / Of(p.z < 0 ? g.fore : g.aft), in = std::hypot(x, z);
  if (in >= 1 || in < .2) return {};
  return V3{p.x, 0, p.z} * ((1 / in - 1) * all);
}
/** And the way out of a leg that goes from `from` to `to` now, and from `from0` to `to0` at rest. */
V3 OutOf(const Girth& g, V3 from, V3 to, V3 from0, V3 to0, V3 p, double gap) {
  const V3 d = to - from;
  const double t = std::clamp(Dot(p - from, d) / Dot(d, d), 0.0, 1.0);
  const V3 at = Blend(from0, to0, t), off = p - Blend(from, to, t);
  const double u = std::clamp((at.y - g.low) / g.step, 0.0, Girth::kMany - 1.001), in = Length(off);
  const size_t k = static_cast<size_t>(u);
  const double r = Mix(g.wide[k], g.wide[k + 1], u - static_cast<double>(k)) - std::abs(at.x) + gap;
  return in >= r || in < 1e-6 ? V3{} : off * (r / in - 1);
}

/** How a skin hangs that has nobody in it. */
const motion::Frame& Hanging() {
  static const motion::Frame hanging = [] {
    motion::Frame f;
    for (int k = 0; k < motion::Stretches(); ++k) if (motion::StretchOf(k).reel == motion::Reel::kBentForwardStand) { f = motion::At(motion::StretchOf(k).first + 40); break; }
    return f;
  }();
  return hanging;
}

/** People, what was in one, and what once was one. */
Limbs OnTwo(const Body& body, const Beast& given, double t, bool bare) {
  Beast made;
  if (given.move.moment < 0) { made = given; beast::Along(made, 1e-4); } // one that has not taken a step yet
  // a skin with nobody in it any more: hangs as it hangs, whatever they do who were in it
  const double limp = given.kind == Kind::Stealer && !bare ? Step01(.04, beast::kOpens, given.bare) : 0, live = 1 - limp;
  if (limp > 0) {
    if (given.move.moment >= 0) made = given;
    for (double* q : {&made.headYaw, &made.headDown, &made.gaze, &made.speed, &made.lean, &made.bank, &made.twist, &made.reach, &made.hang.x, &made.hang.z}) *q *= live;
    made.move.now = Mixed(made.move.now, Hanging(), limp);
    made.at = {0, 0};
    made.yaw = 0;
    const double l = body.bones.at[kThighL].y - body.bones.at[kFootL].y;
    for (int i = 0; i < 2; ++i) {
      const motion::Foot down = motion::FootOf(Hanging(), i == 0);
      beast::Sole& sole = made.soles[i];
      const plan::P2 d = sole.at - given.at;
      const double c = std::cos(given.yaw), z0 = std::sin(given.yaw);
      const V3 now = Blend(V3{d.x * c - d.z * z0, 0, d.x * z0 + d.z * c}, V3{down.x * l, 0, down.z * l}, limp);
      sole.at = {now.x, now.z};
      sole.yaw = Mix(beast::AngleTo(given.yaw, sole.yaw), down.turn, limp);
      sole.lift *= live;
      sole.grip = Mix(sole.grip, 1, limp);
      if (limp > .5) sole.step = -1;
    }
  }
  const Beast& b = given.move.moment < 0 || limp > 0 ? made : given;
  // what comes out of it: bent as that was at first
  const double out = bare ? Step01(beast::kOpens, .97, b.bare) : 0, bent0 = bare ? 1 - out : limp, writhe = bare ? std::sin(kPi * std::min(1.0, out * 1.05)) : 0;
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const uint32_t own = Hash(static_cast<uint32_t>(b.id), b.look);
  const double k = s.tall / 1.75, leg = Rest(kThighL).y - Rest(kFootL).y, size = leg / .835, v = std::abs(b.speed);
  const double go = Step01(.1, .7, v), run = Step01(1.6, 2.6, v / size);
  motion::Frame f = b.move.now;

  // a drowner on its back: it sits up, draws its feet in and stands
  const double up = 1 - b.low, awake = Step01(.45, 1, up), lying = 1 - Step01(0, .6, up);
  if (b.low > 0) { motion::Frame still = f; for (motion::Quat& q : still.turn) q = {}; f = Mixed(still, f, awake); }

  std::array<Turned, motion::kBones> to; // of each bone from the figure with its arms held out
  for (int j = 0; j < motion::kBones; ++j) {
    const Turned one = TurnOf(f.turn[static_cast<size_t>(j)]);
    const int before = motion::Before(j);
    to[static_cast<size_t>(j)] = before < 0 ? one : to[static_cast<size_t>(before)] * one;
  }
  const auto Own = [&](int j) { return TurnOf(f.turn[static_cast<size_t>(j)]); };

  // its feet stay while it turns, and its hips stay with them for a while; the shoulders go first, and the head before those
  double lag = 0, askew[2];
  for (size_t i = 0; i < 2; ++i) {
    askew[i] = beast::AngleTo(b.yaw + motion::FootOf(f, i == 0).turn, b.soles[i].yaw);
    lag += .22 * askew[i] * (b.soles[i].down ? 1 : .5);
  }
  lag = std::clamp(lag, -.35, .35) * (1 - b.low);
  // all of it leans, from the floor up: into a bend, and when it starts and stops
  const Turned whole = Tilt(-b.bank) * Nod(b.lean);
  double aside = 0, dip = 0; // on one foot while the other steps over
  for (size_t i = 0; i < 2; ++i) if (b.soles[i].step >= 0) { const double u = std::sin(kPi * b.soles[i].step); aside += (i == 0 ? 1 : -1) * .028 * k * u; dip += .012 * k * u; }
  // out of its skin it goes bent, but it does not hang down altogether when it stands: it crouches a little instead
  const V3 upright = to[motion::kRibs] * V3{0, 1, 0};
  const double bends = bare ? .85 * std::max(0.0, std::atan2(-upright.z, upright.y) - .45) : 0, low = .075 * Step01(0, .5, bends);
  const V3 hips = Rest(kPelvis) + V3{0, -low, -.10 * bends} * leg + V3{f.shift[0], std::min(.02, f.shift[1]) - .10 * bent0, f.shift[2] + .05 * bent0} * leg + V3{aside, -dip, 0};
  r.p.at[kPelvis] = whole * hips;
  r.Turn(kPelvis) = whole * Heading(lag) * Tilt(-aside * 1.4) * Own(motion::kHips) * Nod(.20 * bent0 - .42 * bends) * Tilt(.10 * writhe * std::sin(out * 17));
  if (b.low > 0) {
    const double high = Mix(.135 * k, .40 * k, Step01(.25, .62, up));
    r.p.at[kPelvis] = Blend(V3{0, high, 0}, r.p.at[kPelvis], Step01(.55, 1, up));
    r.Turn(kPelvis) = Nod(-kPi / 2 * lying + .55 * Step01(.35, .62, up) * (1 - Step01(.7, 1, up))) * r.Turn(kPelvis);
  }

  // how it carries itself, besides what the recording does
  const double chase = b.mood == Mood::Chase ? go : 0;
  const bool glad = b.kind == Kind::Partygoer;
  const double waves = Step01(0, .5, b.wave) * Step01(1.6, 1.1, b.wave), beat = t * (glad ? 7.4 : 9.6);
  const double hunch = bare ? .20 + .10 * chase : b.kind == Kind::Wretch ? .10 : 0, fold = .16 * bent0;
  const double sees = std::max(b.gaze, Step01(.05, .4, std::abs(b.headYaw))) * awake * (1 - bent0);
  const double cries = bare ? (b.mood == Mood::Shed ? Step01(.72, .95, b.bare) : b.mood == Mood::Chase ? Step01(1.1, .6, b.since) : 0) : 0;
  r.Follow(kSpine, Own(motion::kBelly) * Nod(hunch + fold - .33 * bends) * Heading(-.45 * lag + .4 * b.twist + .24 * writhe * std::sin(out * 17 - 1)));
  r.Follow(kChest, Own(motion::kRibs) * Nod(hunch * .8 + fold - .25 * bends) * Tilt(.22 * writhe * std::sin(out * 17 - 2)) * Heading(-.55 * lag + .6 * b.twist + .14 * b.headYaw * sees) * Tilt(.5 * b.bank - waves * (.05 + .03 * std::sin(beat - .6))));
  const double jerk = bare ? Jerk(own, t, 2.3) : 0;
  const double odd = b.kind == Kind::Stealer ? (bare ? .20 * Sway(own, t * .45) + .55 * jerk * (own % 2 ? 1 : -1) : (.10 + .05 * Sway(own, t * .3)) * live) : b.kind == Kind::Partygoer ? .17 * Sway(own, t * .5) : 0;
  {
    // where its head goes by itself, and where it ought to look
    const Turned chest = r.Turn(kChest), neck = chest * Own(motion::kNape) * Nod(-hunch * .7 + .45 * bent0), head = neck * Own(motion::kSkull) * Nod(-hunch * .9 + .50 * bent0);
    const Turned there = Heading(b.headYaw) * Nod(b.headDown) * Tilt(-.35 * b.bank);
    const Turned more = there * Back(head);
    const Turned n = Part(more, .42 * sees) * neck, h = Part(more, sees) * head * Tilt(odd);
    r.Follow(kNeck, Back(chest) * n);
    r.Follow(kHead, Back(n) * h);
  }
  const double gape = b.kind == Kind::Wretch ? .17 + .07 * Sway(own + 1, t * 1.1) + .16 * b.reach + .10 * chase : bare ? .05 + .08 * chase + .20 * b.reach + .42 * cries : 0;
  r.Follow(kJaw, Nod(gape));

  double over = 0;
  for (int i = 0; i < 2; ++i) { // left, right
    const beast::Sole& on = b.soles[i];
    const int thigh = i == 0 ? kThighL : kThighR, shin = thigh + 1, foot = thigh + 2, bone = i == 0 ? motion::kUpperLegL : motion::kUpperLegR;
    const double sign = i == 0 ? -1 : 1;
    const auto G = [&](int n) { return to[static_cast<size_t>(bone + n)]; };
    // the recorded leg, seen from hips that do not lean
    const V3 h0 = hips + Own(motion::kHips) * (Rest(thigh) - Rest(kPelvis));
    const Turned g0 = G(0) * Arc(Rest(shin) - Rest(thigh), {0, -1, 0}), g1 = G(1) * Arc(Rest(foot) - Rest(shin), {0, -1, 0});
    const V3 knee = h0 + g0 * (Rest(shin) - Rest(thigh)), ankle = knee + g1 * (Rest(foot) - Rest(shin));
    const V3 heel{0, -Rest(foot).y, .050 * size};
    // its toes lie flat while it stands, however high the heel is, and are nearly straight again in the air
    const int toe = i == 0 ? kToeL : kToeR;
    const V3 toes = Rest(toe) - Rest(foot), front{0, -Rest(toe).y, .85 * (s.tip[static_cast<size_t>(toe)].z - Rest(toe).z)};
    const auto Bent = [&](const Turned& q) { return Nod(-std::clamp(std::asin(std::clamp(-(q * V3{0, 0, -1}).y, -1.0, 1.0)), 0.0, 1.0) * Mix(.35, 1, on.grip)); };
    const double own_ = on.step >= 0 ? std::sin(kPi * on.step) * (on.step < .5 ? .30 : -.12) : 0; // a foot that steps by itself hangs, and comes down with its heel
    Turned sole = Heading(askew[i]) * G(2) * Nod(own_);
    const plan::P2 d = on.at - b.at;
    const double c = std::cos(b.yaw), z0 = std::sin(b.yaw);
    const V3 here{d.x * c - d.z * z0, 0, d.x * z0 + d.z * c};
    const V3 hip = r.Now(kPelvis) + r.Turn(kPelvis) * (Rest(thigh) - Rest(kPelvis));
    const double most = (Length(Rest(shin) - Rest(thigh)) + Length(Rest(foot) - Rest(shin))) * .996;
    V3 at;
    for (int n = 0; n < 5; ++n) {
      const V3 q = sole * toes, e = sole * heel, f1 = sole * (toes + Bent(sole) * front); // what stays where it is are the joints of the toes
      const double flat = on.lift + std::max({Rest(toe).y - q.y, -e.y, -f1.y});
      at = {here.x - q.x, std::max(flat + .016 * size * Step01(1, .55, on.grip) * go, Mix(ankle.y + on.lift, flat, on.grip)), here.z - q.z}; // one in the air does not scrape along
      const double lacks = Length(at - hip) - most;
      if (lacks <= 0 || at.z < hip.z || n == 4) break;
      sole = sole * Nod(std::min(.25, lacks / (.10 * size))); // the heel comes up behind
    }
    V3 pole = Unit(Heading(askew[i] * .5) * (knee - Blend(ankle, h0, .5))) * std::min(1.0, Length(knee - Blend(ankle, h0, .5)) / (.06 * k)) + Unit(r.Turn(kPelvis) * V3{sign * .10, 0, -1} + sole * V3{0, 0, -1}) * .5;
    if (b.low > 0) {
      const double in = Step01(.18, .58, up), stand = Step01(.55, .95, up);
      const V3 far{Rest(foot).x * 1.25, Mix(.10 * k, Rest(foot).y, in), Mix(-leg * .995, -.16 * k, in)};
      at = Blend(far, at, stand);
      pole = Blend(V3{sign * .3, 1, -.6}, pole, stand);
      sole = Nod(-kPi / 2 * .42 * (1 - in)) * sole;
    }
    // a leg is only so long: the hips come down to it, softly
    const double side = std::hypot(at.x - hip.x, at.z - hip.z), lacks = hip.y - (at.y + std::sqrt(std::max(.02, most * most - side * side)));
    over = std::max(over, .5 * (lacks + std::sqrt(lacks * lacks + 1.5e-4 * k * k)));
    r.want[i] = {at, pole, sole, b.low > 0 ? Part(Bent(sole), Step01(.55, .95, up)) : Bent(sole)};
  }
  for (int j = kPelvis; j <= kJaw; ++j) r.p.at[static_cast<size_t>(j)].y -= over;
  for (int i = 0; i < 2; ++i) {
    const int thigh = i == 0 ? kThighL : kThighR;
    r.Bend(thigh, r.want[i].at, r.want[i].pole, V3{0, 0, -1});
    r.Turn(thigh + 2) = r.want[i].sole;
    r.Follow(i == 0 ? kToeL : kToeR, r.want[i].toes);
  }

  const V3 breast{0, 1.43 * k, .03 * k};
  const Turned chest = r.Turn(kChest), besides = chest * Back(to[motion::kRibs]); // what the back does besides the recording
  // arms hang down from a bent back all the same; those of what was in somebody hang before it
  const Turned hang = TurnOf(Mixed(QuatOf(besides), QuatOf(Heading(RoundOf(besides))), .7)) * (bare ? Nod(-.62 + .22 * go) : Turned{});
  for (int left = 0; left < 2; ++left) {
    const int arm = left ? kArmL : kArmR, fore = arm + 1, hand = arm + 2, sign = left ? -1 : 1, bone = left ? motion::kCollarL : motion::kCollarR;
    const uint32_t mine = Hash(own, static_cast<uint32_t>(left), 9);
    const V3 side{static_cast<double>(sign), 0, 0};
    const auto G = [&](int n) { return (n == 0 ? besides : hang) * to[static_cast<size_t>(bone + n)]; };
    const V3 shoulder = r.Now(kChest) + chest * (Rest(arm) - Rest(kChest)) + (G(0) * (Rest(arm) - breast) - chest * (Rest(arm) - breast)) * .8;
    Turned g1 = G(1) * Arc(Rest(fore) - Rest(arm), side), g2 = G(2) * Arc(Rest(hand) - Rest(fore), side), g3 = G(3) * Arc(Rest(hand + 1) - Rest(hand), side);
    V3 elbow = shoulder + g1 * (Rest(fore) - Rest(arm)), wrist = elbow + g2 * (Rest(hand) - Rest(fore));
    // whoever was recorded was slimmer, or wore less: a hand that would go into its clothes is held a little farther off
    if (b.low <= 0 && b.tucked < .5) for (int round = 0; round < 3; ++round) {
      const Turned back = Back(r.Turn(kPelvis));
      const int thigh = left ? kThighL : kThighR;
      const V3 palm = Rest(hand + 1) - Rest(hand), tip = palm + (s.tip[static_cast<size_t>(hand + 1)] - Rest(hand + 1)) * .7;
      V3 sum;
      double all = 1e-9;
      for (const V3 q : {V3{}, palm + V3{0, 0, -.036 * k}, palm + V3{0, 0, .036 * k}, tip}) {
        const V3 here = wrist + g3 * q;
        for (const V3 out2 : {r.Turn(kPelvis) * OutOf(body.girth, V3{0, Rest(kPelvis).y, 0} + back * (here - r.Now(kPelvis)), .016 * k), OutOf(body.girth, r.Now(thigh), r.Now(thigh + 1), Rest(thigh), Rest(thigh + 1), here, .012 * k)}) {
          const double much = Length(out2), w = much * much;
          sum = sum + out2 * w;
          all += w;
        }
      }
      const V3 off = sum * (1 / all);
      if (Length(off) < 1e-5) break;
      const Turned wide = Arc(wrist - shoulder, wrist + off - shoulder);
      g1 = wide * g1; g2 = wide * g2;
      elbow = shoulder + g1 * (Rest(fore) - Rest(arm));
      wrist = elbow + g2 * (Rest(hand) - Rest(fore));
    }
    r.p.at[static_cast<size_t>(arm)] = shoulder;
    r.p.at[static_cast<size_t>(fore)] = elbow;
    r.p.at[static_cast<size_t>(hand)] = wrist;
    r.Turn(arm) = g1; r.Turn(fore) = g2; r.Turn(hand) = g3;

    const double reach = Length(Rest(fore) - Rest(arm)) + Length(Rest(hand) - Rest(fore));
    double curl = .22 + .05 * Sway(mine, t * .4) * live + .25 * run, other = 0, stretch = 1, bent = 0; // how much of what follows
    V3 at = wrist, pole = elbow - Blend(shoulder, wrist, .5) + V3{0, 0, .04};
    const auto Then = [&](double u, V3 goal, V3 away, double fist) { at = Blend(at, goal, u); pole = Blend(Unit(pole), Unit(away), u); curl = Mix(curl, fist, u); other = std::max(other, u); };
    if (b.tucked > .001) { // in at the side of the front, and down along the thigh
      const V3 in{sign * .124 * k, .926 * k, -.026 * k};
      Then(b.tucked, r.Now(kPelvis) + r.Turn(kPelvis) * (in - Rest(kPelvis)), {sign * .8, -.1, .8}, .1);
    }
    if (b.wrist > .001 && !left && b.reach <= 0) // as if to look at a watch
      Then(b.wrist, shoulder + V3{-.17 * k, -.27 * k, -.27 * k}, {sign * .9, -.6, .3}, .1);
    if (writhe > 0) { // out of the sleeves, one arm after the other
      const double u = std::clamp((out - (left ? .30 : .12)) / .62, 0.0, 1.0), pull = std::sin(kPi * u);
      Then(.85 * pull, shoulder + r.Turn(kChest) * V3{sign * .62 * reach, .16 * reach * std::sin(kPi * 2 * u), .30 * reach * (1 - u)}, {sign * .2, .9, .6}, .5 * (1 - u));
    }
    if (b.low > 0) { // it pushes itself up
      const double push = Step01(.05, .3, up) * (1 - Step01(.5, .75, up)), lie = 1 - Step01(.05, .3, up);
      Then(lie, r.Now(kPelvis) + V3{sign * (.42 + .05 * Sway(mine, t * .3)) * k, .02, .16 * k}, {sign * 1.0, .12, 0}, .15);
      Then(push, {sign * .30 * k, .10 * k, .30 * k}, {sign * .4, .3, 1}, 0);
    }
    if (b.wave > 0 && !left) { // the forearm goes to and fro about the elbow, and the hand a little after it
      const V3 el = shoulder + Unit(glad ? V3{.80, .30, -.42} : V3{.60, -.60, -.48}) * Length(Rest(fore) - Rest(arm)), wr = el + Unit(V3{.16 + (glad ? .55 : .34) * std::sin(beat), 1, -.24}) * Length(Rest(hand) - Rest(fore));
      Then(waves, wr, el - Blend(shoulder, wr, .5), 0);
      bent = (glad ? .34 : .24) * waves * std::cos(beat - .35);
    }
    if (b.reach > 0) {
      const double u = Step01(0, 1, b.reach), late = Step01(0, 1, b.reach * 1.4 - (left ? .4 : 0)), grab = Sway(mine, t * 3.1);
      if (b.kind == Kind::Duller) {
        if (!left) { stretch = Mix(1, (beast::kThrough + .25) / reach, u); Then(u, shoulder + V3{(-.04 + .05 * Sway(mine + 1, t * 1.3)) * k, (-.16 + .04 * grab) * k, -reach * stretch * .97}, {1, -.5, .2}, .15 + .3 * std::max(0.0, grab)); }
      } else {
        // for whoever is in front of it: one hand before the other, open, wide of its face
        const V3 far = Heading(.7 * b.headYaw) * V3{sign * (.12 + .05 * grab) * k, (-.10 + .06 * Sway(mine + 1, t * 2.2)) * k, -reach * (.82 + .10 * grab)};
        Then(late, shoulder + far, {sign * 1.0, -.9, .25}, .10 + .25 * std::max(0.0, grab));
        bent = .55 * late;
      }
    }
    if (other > 0) {
      const Turned was[3] = {r.Turn(arm), r.Turn(fore), r.Turn(hand)};
      r.Bend(arm, at, pole, V3{0, 0, 1}, &shoulder);
      r.Turn(hand) = r.Turn(hand) * Around({1, 0, 0}, bent);
      for (int n = 0; n < 3; ++n) { // from the recorded arm to that without a jerk
        const V3 along = n < 2 ? Rest(arm + n + 1) - Rest(arm + n) : V3{};
        const Turned to2 = r.Turn(arm + n), from = n < 2 ? Arc(was[n] * along, to2 * along) * was[n] : was[n];
        r.Turn(arm + n) = TurnOf(Mixed(QuatOf(from), QuatOf(to2), Step01(0, .8, other)));
      }
      if (const double still = b.tucked * (1 - (left ? 0 : waves)) * (1 - b.reach); still > .001) { // the hand goes with the leg it lies on
        const Turned along = Heading(RoundOf(r.Turn(kPelvis))) * Part(Back(Heading(RoundOf(r.Turn(kPelvis)))) * r.Turn(left ? kThighL : kThighR), .9) * Heading(sign * .75) * Nod(-.04);
        r.Turn(hand) = TurnOf(Mixed(QuatOf(r.Turn(hand)), QuatOf(along), still));
        const double small = 1 - .42 * Step01(.5, 1, still); // nobody sees it in there, and a fist takes less room than an open hand
        for (V3* a : {&r.Turn(hand).x, &r.Turn(hand).y, &r.Turn(hand).z}) *a = *a * small;
      }
      if (stretch > 1) for (int n = 0; n < 2; ++n) {
        const V3 along = Rest(arm + n + 1) - Rest(arm + n);
        r.Turn(arm + n) = r.Turn(arm + n) * Longer(along, stretch);
        r.p.at[static_cast<size_t>(arm + n + 1)] = r.Now(arm + n) + r.Turn(arm + n) * along;
      }
    }
    r.Follow(hand + 1, Around({0, 0, 1}, -sign * curl * 1.2));
  }
  r.p.at[kHang] = r.Now(kHead) + r.Turn(kHead) * (Rest(kHang) - Rest(kHead));
  // hair keeps hanging down, and lags behind what the head does
  r.Turn(kHang) = Heading(RoundOf(r.Turn(kHead)) * .9) * Tilt(-b.hang.x) * Nod(b.hang.z) * (b.low > 0 ? Nod(-kPi / 2 * lying) : Turned{});
  return r.p;
}

/** Where a limb that is walked on is, as the body sees it (x to the right, z behind), and how far from where it rests. */
struct Under { V3 at; double x, z, askew, step; };
Under UnderOf(const Beast& b, int limb) {
  const beast::Sole& s = b.soles[limb];
  const plan::P2 d = s.at - b.at, rest = beast::StandOf(b.kind, b.look, limb);
  const double c = std::cos(b.yaw), n = std::sin(b.yaw), x = d.x * c - d.z * n, z = d.x * n + d.z * c;
  return {{x, s.lift, z}, x - rest.x, z - rest.z, beast::AngleTo(b.yaw, s.yaw), s.step};
}

/** Somebody on hands and feet. Shoulders and hips each ride over their own two limbs, the back bends between them, the head stays level. */
Limbs OnFours(const Body& body, const Beast& given, double t) {
  Beast made;
  if (given.move.moment < 0) { made = given; beast::Along(made, 1e-4); }
  const Beast& b = given.move.moment < 0 ? made : given;
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const uint32_t own = Hash(static_cast<uint32_t>(b.id), b.look);
  const double v = std::abs(b.speed), run = b.running, go = Step01(.1, .8, v), low = Step01(0, 1, b.low);
  const bool threat = b.mood == Mood::Cower || b.mood == Mood::Come, after = b.mood == Mood::Chase;
  Under u[4];
  for (int i = 0; i < 4; ++i) u[i] = UnderOf(b, i);
  const double front = std::clamp((u[0].z + u[1].z) / 2, -.45, .45), hind = std::clamp((u[2].z + u[3].z) / 2, -.45, .45);
  const double flex = std::clamp(.70 * (front - hind), -.40, .55) * Mix(.4, 1, run); // rounded with the feet under it, stretched with the hands ahead
  const double breath = std::sin(t * 2.3 + b.id * 1.3) * (1 - go), shiver = low * .0035 * Sway(own + 3, t * 17);
  const double down = .030 + .23 * low + .045 * run;
  const auto Rides = [&](int e) { const beast::Weight& w = b.weight[e]; return V3{w.x, w.y, w.z}; };
  const V3 hips = Rest(kPelvis) + Rides(1) + V3{shiver, -down * (1 + .10 * low) - .012 * go * (1 - run), .05 * low};
  const V3 chest = Rest(kChest) + Rides(0) + V3{-shiver, -down + .004 * breath, .02 * low};
  // the forward hand takes its shoulder along, the forward foot its hip
  const double chestYaw = .30 * (u[0].z - u[1].z) + .25 * b.twist, hipYaw = .26 * (u[2].z - u[3].z), chestRoll = .9 * b.weight[0].x, hipRoll = 1.1 * b.weight[1].x;
  const Turned line = Arc(Rest(kChest) - Rest(kPelvis), chest - hips) * Nod(-.35 * b.lean) * Tilt(-.7 * b.bank);
  r.p.at[kPelvis] = hips;
  r.Turn(kPelvis) = line * Heading(hipYaw) * Tilt(hipRoll) * Nod(-.55 * flex - .04 * low);
  r.Follow(kSpine, Heading(.4 * (chestYaw - hipYaw)) * Nod(.55 * flex + .03 * low + .008 * breath) * Tilt(.5 * (chestRoll - hipRoll)));
  r.Follow(kChest, Heading(.6 * (chestYaw - hipYaw) + .10 * b.headYaw) * Nod(.45 * flex + .07 * low) * Tilt(.5 * (chestRoll - hipRoll)));
  const V3 off = (chest - r.Now(kChest)) * .5;
  for (int j : {kPelvis, kSpine, kChest}) r.p.at[static_cast<size_t>(j)] = r.p.at[static_cast<size_t>(j)] + off;

  // its face: level, whatever the back does; it looks about in jerks
  const double about = (1 - b.gaze) * (1 - run);
  const Turned there = Heading(b.headYaw + about * .22 * Sway(own + 5, t * .7)) * Tilt(about * .16 * Sway(own + 6, t * .5) + (threat ? .13 * Sway(own + 7, t * .35) : 0) - .4 * b.bank) *
                       Nod(-.05 + .8 * b.headDown + about * .10 * Sway(own + 8, t * .6) - .10 * low + .10 * b.weight[0].ys);
  const Turned trunk = r.Turn(kChest);
  const Turned neck = Part(there * Back(trunk), .55) * trunk * Nod(-.06 - .10 * run + .16 * low);
  r.Follow(kNeck, Back(trunk) * neck);
  r.Follow(kHead, Back(neck) * (there * Nod(.03 * std::sin(b.gait * 2 * kPi) * run)));
  const double pants = .5 + .5 * std::cos((b.gait - .30) * 2 * kPi); // it breathes in time with its running
  r.Follow(kJaw, Nod(after ? .34 + .17 * pants * Mix(.5, 1, run) + .06 * Sway(own + 9, t * 5) : threat ? .19 + .05 * Sway(own + 9, t * 9) : .04 + .02 * breath));

  for (int i = 0; i < 4; ++i) {
    const bool foot = i >= 2, left = i % 2 == 0;
    const int upper = foot ? (left ? kThighL : kThighR) : (left ? kArmL : kArmR), end = upper + 2, sign = left ? -1 : 1;
    // seen from the ankle or the wrist; it goes on its toes, which lie flat while it stands
    const int fore = !foot ? end + 1 : left ? kToeL : kToeR; // fingers or toes
    const V3 rest = Rest(end), ball = foot ? Rest(fore) - rest : V3{sign * .005, -rest.y, -.090}, over{0, foot ? .030 : 0, 0};
    const V3 joint = Rest(fore) - rest, beyond = s.tip[static_cast<size_t>(fore)] - Rest(fore);
    const double swing = u[i].step >= 0 ? u[i].step : 0, air = u[i].step >= 0 ? std::sin(kPi * swing) : 0, w = b.soles[i].grip;
    double tips = (foot ? .30 : 0) + .50 * Step01(.04, .34, u[i].z); // the heel comes up before it is lifted
    if (u[i].step >= 0) tips = tips * (1 - Step01(.3, 1, swing)) + (foot ? .40 + .30 * run : .65 + .45 * run) * air - (foot ? .10 : .20) * Step01(.6, .88, swing) * (1 - Step01(.94, 1, swing));
    // the shoulder blade goes with the hand, and is pushed up by what rests on it
    V3 root = r.Now(foot ? kPelvis : kChest) + r.Turn(foot ? kPelvis : kChest) * (Rest(upper) - Rest(foot ? kPelvis : kChest));
    if (!foot) root = root + V3{0, .030 * (w - .6), std::clamp(.16 * u[i].z, -.055, .045)};
    const double most = Length(Rest(upper + 1) - Rest(upper)) + Length(rest - Rest(upper + 1));
    Turned sole, bent;
    V3 to;
    for (int n = 0; n < 6; ++n) {
      sole = Heading(u[i].askew) * Nod(tips);
      to = u[i].at + over - sole * ball;
      // fingers and toes lie flat as long as it stands, and are not drawn over the floor when it does not
      bent = Nod(foot ? Mix(-.35, -tips - .8 * std::asin(-Unit(beyond).y), w) : u[i].step >= 0 ? .25 * air - .6 * tips * (1 - air) : -tips);
      to.y = std::max(to.y, .012 + .010 * (1 - w) - (sole * (joint + bent * beyond)).y);
      const double lacks = Length(to - root) - most * .985;
      if (lacks <= 0 || to.z < root.z - .02) break;
      tips += std::min(.22, lacks / .09); // or because the limb is not that long
    }
    // a knee bends forwards and an elbow backwards, however the limb is held; both a little outwards
    const auto Bows = [&](V3 along, double wide) { return Cross({foot ? 1.0 : -1.0, 0, 0}, Unit(along)) + V3{sign * wide, 0, 0}; };
    r.Bend(upper, to, Bows(to - root, foot ? .35 + .55 * low + .20 * air : .45 + .80 * low + .30 * air), Bows(rest - Rest(upper), foot ? .25 : .45), &root);
    r.Turn(end) = sole;
    r.Follow(fore, bent);
  }
  r.p.at[kHang] = r.Now(kHead) + r.Turn(kHead) * (Rest(kHang) - Rest(kHead));
  r.Turn(kHang) = Heading(RoundOf(r.Turn(kHead)) * .85) * Tilt(-b.hang.x) * Nod(b.hang.z);
  return r.p;
}

/** A knot of limbs: six that reach the floor and go one after another, none quite like the next; what is between them hangs in them. */
Limbs Knotted(const Body& body, const Beast& given, double t) {
  Beast made;
  if (given.move.moment < 0) { made = given; beast::Along(made, 1e-4); }
  const Beast& b = given.move.moment < 0 ? made : given;
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const auto Rest = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const uint32_t own = Hash(static_cast<uint32_t>(b.id), b.look);
  const double v = std::abs(b.speed), go = Step01(0, .5, v), run = b.running, still = 1 - go, reach = Step01(0, 1, b.reach);
  const beast::Weight &rides = b.weight[0], &tips = b.weight[1];
  const double breath = std::sin(t * 1.4 + b.id * 1.9) * still;
  const V3 mid = Rest(kPelvis) + V3{rides.x, rides.y + .011 * breath - .035 * run, rides.z};
  const Turned roll = Heading(.10 * Sway(own + 1, t * .5) + .5 * b.twist) * Nod(tips.x - .5 * b.lean - .24 * reach + .03 * Sway(own + 2, t * .45)) * Tilt(tips.z - .6 * b.bank + .03 * Sway(own + 3, t * .4));
  for (int j = 0; j < kJoints; ++j) { r.p.at[static_cast<size_t>(j)] = mid + roll * (Rest(j) - Rest(kPelvis)); r.Turn(j) = roll; }
  static const int limb[6][3] = {{kArmR, kForeR, kHandR}, {kArmL, kForeL, kHandL}, {kThighL, kShinL, kFootL}, {kThighR, kShinR, kFootR}, {kSpine, kChest, kNeck}, {kHead, kJaw, kHang}};
  for (int q = 0; q < 6; ++q) {
    const int j0 = limb[q][0], j1 = limb[q][1], j2 = limb[q][2];
    const Under u = UnderOf(b, q);
    const uint32_t mine = Hash(own, static_cast<uint32_t>(q), 77);
    const V3 root = r.Now(j0), rest = Rest(j2), out = Unit(V3{rest.x, 0, rest.z}), away = Unit(V3{u.at.x, 0, u.at.z} * .6 + out * .4);
    const double air = u.step >= 0 ? std::sin(kPi * u.step) : 0;
    V3 to = V3{u.at.x, rest.y - body.under[static_cast<size_t>(q)] + u.at.y + .05 * air, u.at.z} - away * (.05 * air); // the wrist comes up first
    V3 pole = away * .8 + V3{0, 1, 0};
    double stretch = 1, hangs = .55 * air;
    if (q == 0 && b.reach > 0) { // the longest
      stretch = Mix(1, 1.45, Step01(.6, 1, b.reach));
      to = Blend(to, V3{.05 + .10 * Sway(mine, t * 1.9), .62 + .12 * Sway(mine + 1, t * 1.4), -.95 * stretch}, reach);
      pole = Blend(pole, V3{.4, 1, .1}, reach);
    } else if (q == static_cast<int>(static_cast<int64_t>(t * .23 + b.id * .37) % 6)) { // now and then one feels about
      const double k = t * .23 + b.id * .37, f = k - std::floor(k), up = Step01(.15, .4, f) * Step01(.95, .7, f) * still * (u.step < 0 ? 1 : 0);
      to = to + (V3{0, .10 + .05 * Sway(mine, t * 1.6), 0} + away * (.05 + .06 * Sway(mine + 1, t * 1.3)) + Cross({0, 1, 0}, away) * (.09 * Sway(mine + 2, t * 1.1))) * up;
      hangs += .5 * up;
    }
    const double whole = Length(Rest(j1) - Rest(j0)) + Length(rest - Rest(j1));
    stretch = std::max(stretch, std::min(1.16, Length(to - root) / (.985 * whole))); // it gives a little sooner than let go
    const double l1 = Length(Rest(j1) - Rest(j0)) * stretch, l2 = Length(rest - Rest(j1)) * stretch;
    V3 d = to - root;
    const double far = std::clamp(Length(d), std::abs(l1 - l2) + .01, (l1 + l2) * .999);
    d = Unit(d);
    const double c = (l1 * l1 + far * far - l2 * l2) / (2 * l1 * far), h = l1 * std::sqrt(std::max(0.0, 1 - c * c));
    const V3 side = Unit(pole - d * Dot(pole, d)), knee = root + d * (l1 * c) + side * h, tip = root + d * far, now = Cross(d, side), was = Cross(rest - Rest(j0), out * .8 + V3{0, 1, 0});
    r.p.at[static_cast<size_t>(j1)] = knee;
    r.p.at[static_cast<size_t>(j2)] = tip;
    r.Turn(j0) = Rig::Frame(knee - root, now) * Back(Rig::Frame(Rest(j1) - Rest(j0), was)) * Longer(Rest(j1) - Rest(j0), stretch);
    r.Turn(j1) = Rig::Frame(tip - knee, now) * Back(Rig::Frame(rest - Rest(j1), was)) * Longer(rest - Rest(j1), stretch);
    const V3 across = Unit(Cross({0, 1, 0}, away)); // the hand hangs from the wrist while it is up
    r.Turn(j2) = Around(across, hangs) * Heading(u.askew) * (q == 0 ? Around({1, 0, 0}, 1.2 * reach) : Turned{});
  }
  for (int left = 0; left < 2; ++left) r.Follow(left ? kFingerL : kFingerR, Nod(left ? 0 : reach * (.25 + .35 * Sway(own + 4, t * 2.7))));
  return r.p;
}

/** A moth: its wings beat, its body hangs a little and jerks with them. */
Limbs Winged(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  const Skeleton& s = body.bones;
  const double glide = b.running, beats = 1 - glide, beat = b.gait * 2 * kPi, id = b.id * 1.1;
  const double flap = Mix(std::sin(beat), .30, glide), late = Mix(std::sin(beat - .55), .20, glide), turns = std::cos(beat) * beats;
  r.p.at[kPelvis] = s.at[kPelvis] + V3{0, -.034 * std::sin(beat - .3) * beats, .010 * turns};
  r.Turn(kPelvis) = Tilt(-.85 * b.bank) * Nod(-.35 + b.lean + .09 * turns + .06 * std::sin(t * 2 + id));
  for (int j = 1; j < kJoints; ++j) r.Follow(j);
  for (int left = 0; left < 2; ++left) {
    const double sign = left ? 1 : -1;
    r.Follow(left ? kArmL : kArmR, Tilt(sign * (.28 + .92 * flap)) * Around({1, 0, 0}, .30 * turns));
    r.Follow(left ? kThighL : kThighR, Tilt(sign * (.16 + .78 * late)));
    for (int j : {left ? kForeL : kForeR, left ? kShinL : kShinR}) r.Follow(j, Tilt(sign * -.22 * std::cos(beat - .4) * beats));
  }
  r.Follow(kSpine, Nod(.10 * std::sin(beat - 1) * beats - .3 * b.lean));
  return r.p;
}

Limbs Grinning(const Body& body, const Beast& b, double t) {
  Rig r{body.bones, {}};
  // whatever it is that carries this face, it walks: the face rises and sinks with steps nobody sees
  const double id = b.id * 2.1, chase = b.mood == Mood::Chase ? Step01(0, .35, b.since) : 0, on = Step01(.15, 1.2, b.speed), step = b.gait * kPi;
  const uint32_t own = Hash(static_cast<uint32_t>(b.id), 0x5311u);
  const V3 at = body.bones.at[kHead];
  const V3 now = at + V3{.014 * Sway(own, t * .31) + .022 * on * std::sin(step), .022 * Sway(own + 1, t * .27) + on * (.018 + .026 * chase) * std::cos(2 * step), .020 * on * std::sin(2 * step + .6)};
  for (int j = 0; j < kJoints; ++j) r.p.at[static_cast<size_t>(j)] = now;
  const Turned head = Heading(b.headYaw + .04 * on * std::sin(step)) * Nod(b.headDown + .035 * on * std::cos(2 * step + .8)) * Tilt(.15 * Sway(own + 2, t * .19) + .05 * on * std::sin(step + .5) + .5 * b.bank);
  for (Turned& q : r.p.turn) q = head;
  // open wider for a scream
  r.p.at[kJaw] = r.p.at[kJaw] + head * V3{0, -.055 * chase - .010 * (.5 + .5 * std::sin(t * .8 + id)), 0};
  return r.p;
}
} // namespace

double SizeOut(double bare, bool inside) { return !inside ? 1 : bare < beast::kOpens ? 0 : Mix(.80, 1, Step01(beast::kOpens, .97, bare)); }

Spot SpotOf(const Beast& b, bool inside) {
  if (b.kind == Kind::Stealer && !inside && b.bare >= beast::kOpens) return {b.shed, b.shedYaw, b.shedHigh};
  return {b.at, b.yaw, b.height};
}

void Drop(Buffer& skin, double bare) {
  const double t = std::max(0.0, std::min(bare, kLies) - beast::kOpens) * beast::kShedding;
  if (t <= 0) return;
  float high = 0;
  for (size_t v = 0; v < skin.Verts(); ++v) high = std::max(high, skin.pos[v * 3 + 1]);
  if (high < .2f) return; // its shoes are left standing
  const double fell = .5 * 6.4 * t * t; // it slides off somebody, so not quite as fast as it would fall
  for (size_t v = 0; v < skin.Verts(); ++v) {
    float *p = &skin.pos[v * 3], *n = &skin.nrm[v * 3];
    const V3 was{p[0], p[1], p[2]};
    // a heap: what was above lies on what was below, and folds go through all of it
    const auto Folds = [](double x, double z) { return .034 * Ridges({x * 6.5, 3, z * 6.5}, 2) + .010 * Noise({x * 21, 9, z * 21}); };
    const double x = was.x * 1.12 + .055 * Noise({was.x * 4, 1, was.z * 4}), z = was.z * 1.05 + .055 * Noise({was.x * 4, 5, was.z * 4});
    const double on = .055 * (1 - std::exp(-was.y / .5)), heap = std::max(.004, Folds(x, z) - .012) + on, low = was.y - fell, lies = Step01(.25, -.03, low - heap);
    p[0] = static_cast<float>(Mix(was.x, x, lies));
    p[1] = static_cast<float>(std::max(low, heap));
    p[2] = static_cast<float>(Mix(was.z, z, lies));
    constexpr double e = .012;
    const V3 up = Unit(V3{(Folds(x - e, z) - Folds(x + e, z)) / (2 * e), 1, (Folds(x, z - e) - Folds(x, z + e)) / (2 * e)});
    const V3 m = Unit(Blend(V3{n[0], n[1], n[2]}, n[1] < 0 ? up * -1.0 : up, .85 * lies));
    n[0] = static_cast<float>(m.x); n[1] = static_cast<float>(m.y); n[2] = static_cast<float>(m.z);
  }
}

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

Piece BeastPiece(const Body& body, const Body* inside, const Beast& b, double t, double floor) {
  Piece out;
  const auto Add = [&](const Body& of, bool in, double size, double glow) {
    const Spot spot = SpotOf(b, in);
    const Turned way = Heading(spot.yaw);
    const Limbs pose = PoseOf(of, b, t);
    for (const Hide& h : of.hides) {
      Buffer now;
      Move(h, pose, of.bones, now);
      if (b.kind == Kind::Stealer && !in) Drop(now, b.bare);
      for (size_t v = 0; v < now.Verts(); ++v) {
        const V3 p = way * V3{now.pos[v * 3], now.pos[v * 3 + 1], now.pos[v * 3 + 2]} * size, m = way * V3{now.nrm[v * 3], now.nrm[v * 3 + 1], now.nrm[v * 3 + 2]};
        now.pos[v * 3] = static_cast<float>(p.x + spot.at.x); now.pos[v * 3 + 1] = static_cast<float>(p.y + floor + spot.height); now.pos[v * 3 + 2] = static_cast<float>(p.z + spot.at.z);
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
    for (const bool in : {false, true}) if (const double size = SizeOut(b.bare, in); size > 0) Add(in ? *inside : body, in, size, 1);
  } else Add(body, b.kind == Kind::Stealer && body.bones.tall > 2.1, 1, b.kind == Kind::Smiler ? b.shown : 1);
  return out;
}

} // namespace mesh
} // namespace yr
