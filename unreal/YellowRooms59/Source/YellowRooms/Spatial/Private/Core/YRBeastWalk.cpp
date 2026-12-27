// How the creatures get about: along a way with its corners rounded, from a stand and to a stand, and what their feet
// do meanwhile. Those on two feet move as recorded people do (YRMotion.h); a foot that stands on the floor stays where
// it is until it is lifted, whatever the recording says (YRBeast.h).
#include "Core/YRBeast.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace beast {

namespace {
constexpr double kPi = 3.14159265358979323846;
double Clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double Mix(double a, double b, double t) { return a + (b - a) * t; }
double Step01(double a, double b, double x) { const double t = Clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
double Toward(double v, double to, double by) { return v < to ? std::min(to, v + by) : std::max(to, v - by); }
double Apart(P2 a, P2 b) { return plan::Length(a - b); }
/** From how a creature sees it (x to its right, z behind it) to the level, and back. */
P2 Out(double yaw, double x, double z) { const double c = std::cos(yaw), s = std::sin(yaw); return {x * c + z * s, z * c - x * s}; }
P2 In(double yaw, P2 d) { const double c = std::cos(yaw), s = std::sin(yaw); return {d.x * c - d.z * s, d.x * s + d.z * c}; }
/** Goes there without going past, in about so many seconds. */
void Ease(double& x, double& v, double to, double secs, double dt) {
  const double y = 2 / secs, e = std::exp(-y * dt), a = x - to, j = v + a * y;
  x = to + e * (a + j * dt);
  v = e * (v - j * y * dt);
}
bool OnFour(Kind k) { return k == Kind::Hound || k == Kind::Clump; }
} // namespace

bool OnTwoFeet(Kind k) { return k != Kind::Smiler && k != Kind::Moth && !OnFour(k); }
int LimbsOf(Kind k) { return k == Kind::Hound ? 4 : k == Kind::Clump ? 6 : OnTwoFeet(k) ? 2 : 0; }

P2 StandOf(Kind k, uint32_t look, int limb) {
  if (k == Kind::Hound) return {(limb % 2 ? 1 : -1) * (limb < 2 ? .210 : .176), limb < 2 ? -.315 : .485}; // knuckles, and the balls of its feet
  // the same throws as in building it (YRBeastBody.cpp)
  static const double way[6] = {.20, -.95, -2.05, 2.25, 1.25, 3.05}; // from the front to its right
  Rng r(Hash(look, 0xC1A9u));
  double far = 0;
  for (int q = 0; q <= limb; ++q) { far = (q == 0 ? .66 : .56) + r.Range(-.03, .03); r.Range(-.04, .04); }
  return {std::sin(way[limb]) * far, -std::cos(way[limb]) * far};
}

// ------------------------------------------------------------------ how large they are, and how they move

Dress DressOf(Rng& r) {
  Dress d;
  d.stout = std::max(0.0, r.Range(-.8, 1.0));
  d.wear = r.Int(5);
  d.cut = d.wear == 3 ? 1 + r.Int(2) : r.Chance(.3) ? 1 + r.Int(2) : r.Chance(.2) ? 3 : 0;
  d.tall = d.wear == 3 ? r.Range(1.58, 1.72) : r.Range(1.64, 1.88);
  return d;
}

double TallOf(Kind k, uint32_t look) {
  switch (k) {
    case Kind::Wretch: { Rng r(Hash(look, 0x3E7Cu)); return r.Range(1.62, 1.80); }
    case Kind::Duller: { Rng r(Hash(look, 0xD011u)); return r.Range(2.02, 2.12); }
    case Kind::Partygoer: { Rng r(Hash(look, 0xFA47u)); return r.Range(1.92, 2.02); }
    case Kind::Drowner: { Rng r(Hash(look, 0xD20Au)); return r.Range(1.84, 1.97); }
    case Kind::Hound: case Kind::Clump: case Kind::Smiler: case Kind::Moth: return 1;
    default: break;
  }
  Rng r(Hash(look, kDressing));
  return DressOf(r).tall;
}

namespace {
/** In trousers with nothing over them: there are pockets to put one's hands into. */
bool HasPockets(uint32_t look) { Rng r(Hash(look, kDressing)); const int wear = DressOf(r).wear; return wear == 0 || wear == 4; }
} // namespace

double LegOf(const Beast& b) { return b.kind == Kind::Stealer && b.bare > kOpens ? 1.005 : TallOf(b.kind, b.look) * (.835 / 1.75); }

motion::Cast CastOf(const Beast& b) {
  using motion::Reel;
  switch (b.kind) {
    case Kind::Stealer:
      if (b.bare > .03) return Reel::kBentForwardStand | Reel::kBentForwardWalk | Reel::kBentForwardRun;
      return Reel::kStiffStand | Reel::kStiffWalk | Reel::kRushedWalk;
    case Kind::Wretch: return Reel::kDrunkStand | Reel::kLimpLeftWalk | Reel::kLimpLeftRun | Reel::kDrunkRun;
    case Kind::Duller: return Reel::kInTheDarkStand | Reel::kInTheDarkWalk | Reel::kRushedRun;
    case Kind::Partygoer: return Reel::kElatedStand | Reel::kElatedWalk | Reel::kElatedRun | Reel::kElatedChange;
    case Kind::Drowner: return Reel::kDragRightLegStand | Reel::kDragRightLegWalk | Reel::kDragRightLegRun | Reel::kDrunkRun;
    default: break;
  }
  if (b.mood == Mood::Chase) return Reel::kAngryStand | Reel::kAngryWalk | Reel::kAngryRun | Reel::kAngryChange;
  switch (b.look % 9) {
    case 0: if (HasPockets(b.look)) return Reel::kHandsInPocketsStand | Reel::kHandsInPocketsWalk; return Reel::kNeutralStand | Reel::kNeutralWalk;
    case 1: return Reel::kOnPhoneRightStand | Reel::kOnPhoneRightWalk;
    case 2: return Reel::kDepressedStand | Reel::kDepressedWalk;
    case 3: return Reel::kArmsFoldedStand | Reel::kArmsFoldedWalk;
    case 4: return Reel::kHeavysetStand | Reel::kHeavysetWalk;
    case 5: return Reel::kOldStand | Reel::kOldWalk;
    case 6: return Reel::kStruttingStand | Reel::kStruttingWalk;
    default: return Reel::kNeutralStand | Reel::kNeutralWalk;
  }
}

double PaceOf(const Beast& b) {
  double usual = 0;
  const motion::Cast c = CastOf(b);
  for (int r = 0; r < motion::kReels; ++r) if (c & (motion::Cast{1} << r)) { const double v = motion::Usual(static_cast<motion::Reel>(r)); if (v > .1 && (usual <= 0 || v < usual)) usual = v; }
  return std::min(b.kind == Kind::Stealer ? kStealerWalk : kFacelingWalk, usual * LegOf(b) * 1.12);
}

// ------------------------------------------------------------------ steering

namespace {
/** How somebody gets going, stops, holds a bend (m/s²) and turns (rad/s). */
struct Drive { double start, stop, aside, quick, sharp; };
Drive DriveOf(Kind k, double speed) {
  const double f = Step01(1.3, 2.6, speed);
  if (k == Kind::Smiler) return {3.2, 6, 5, 5, 25};
  if (OnFour(k)) return {Mix(2.0, 6, f), Mix(2.6, 7, f), Mix(2.0, 7, f), Mix(3.2, 5.5, f), Mix(12, 24, f)};
  return {Mix(1.5, 4.0, f), Mix(1.9, 5, f), Mix(1.6, 5, f), Mix(3.0, 4.8, f), Mix(11, 22, f)};
}

struct Going { P2 at; double yaw, speed, turning; };

/** One small step: towards `aim`, with `left` metres to go until it stands. */
void Steer(Going& g, Kind kind, const Want& w, P2 aim, double left, double aside, double dt) {
  const Drive d = DriveOf(kind, std::max(g.speed, w.go ? w.speed : 0));
  double speed = 0, turn = 0;
  if (w.go) {
    const P2 to = aim - g.at;
    const double far = std::max(.25, plan::Length(to)), off = AngleTo(g.yaw, plan::YawOf(plan::Unit(to)) + aside), much = std::abs(off);
    speed = w.speed;
    if (w.ends) speed = std::min(speed, std::sqrt(2 * d.stop * .62 * std::max(0.0, left)) + .08);
    const double bend = 2 * std::sin(std::min(much, kPi / 2)) / far;
    speed = std::min(speed, std::sqrt(d.aside / std::max(.05, bend)));
    // to go the other way it turns where it stands, and walks when it is nearly round
    speed *= 1 - Step01(.7, 1.9, much);
    turn = off * std::max(2.4, 2 * g.speed / far);
    turn = Clamp(turn, -std::sqrt(1.1 * d.sharp * much), std::sqrt(1.1 * d.sharp * much));
    const double most = std::min(d.quick, d.aside / std::max(.2, g.speed));
    turn = Clamp(turn, -most, most);
  } else if (w.face) {
    const double off = AngleTo(g.yaw, w.yaw), much = std::abs(off);
    // a little to the side is no matter: it looks there
    if (much > .27 || std::abs(g.turning) > .15) turn = Clamp(off * 3.4, -std::min(w.quick, std::sqrt(1.1 * d.sharp * much)), std::min(w.quick, std::sqrt(1.1 * d.sharp * much)));
  }
  g.speed = Toward(g.speed, speed, (speed > g.speed ? d.start : d.stop) * dt);
  g.turning = Toward(g.turning, turn, d.sharp * dt);
  g.yaw = AngleTo(0, g.yaw + g.turning * dt);
  g.at = g.at + plan::Facing(g.yaw - g.turning * dt / 2) * (g.speed * dt);
}

/** The place `far` ahead along the corners from `next` on. */
P2 Ahead(P2 from, const std::vector<P2>& path, size_t next, double far) {
  for (; next < path.size(); ++next) {
    const double d = Apart(from, path[next]);
    if (d >= far && d > 1e-9) return from + (path[next] - from) * (far / d);
    far -= d;
    from = path[next];
  }
  return from;
}
bool Behind(P2 at, const std::vector<P2>& path, size_t k) {
  const double d = Apart(at, path[k]);
  if (k + 1 >= path.size()) return d < .15;
  return d < .28 || (d < 1.3 && plan::Dot(at - path[k], plan::Unit(path[k + 1] - path[k])) > 0);
}
double Far(double speed) { return .55 + .42 * speed; }
} // namespace

void Pack::Passed(Beast& b) const { while (!b.path.empty() && Behind(b.at, b.path, 0)) b.path.erase(b.path.begin()); }

namespace {
bool Solid(Kind k) { return k != Kind::Moth && k != Kind::Smiler; }
/** Of two who cannot both go on: whoever is after somebody, or runs from somebody, goes first. */
bool GivesWay(const Beast& b, const Beast& o) {
  const auto pressed = [](const Beast& q) { return q.mood == Mood::Chase ? 3 : q.mood == Mood::Come || q.mood == Mood::Leave ? 2 : q.mood == Mood::Roam ? 0 : 1; };
  const int one = pressed(b), other = pressed(o);
  if (one > 1) return false;
  return one != other ? one < other : !o.want.go || b.id > o.id;
}
} // namespace

void Pack::StepAside(Beast& b, const Beast& o) {
  // to the nearest place where the other one gets by
  const Ways& ways = WaysOf(b.kind);
  const P2 theirs = plan::Facing(o.want.go && !o.path.empty() ? plan::YawOf(plan::Unit(o.path.front() - o.at + plan::Facing(o.yaw) * 1e-3)) : o.yaw);
  double best = 1e9;
  P2 to = b.at;
  for (int k = 0; k < 16; ++k) {
    for (double far : {.8, 1.3, 2.0, 3.0}) {
      const double a = 2 * kPi * k / 16;
      const P2 q = b.at + P2{std::cos(a), std::sin(a)} * far, d = q - o.at;
      if (!field_.Fits(q, RadiusOf(b.kind) + .05) || !ways.Straight(b.at, q)) continue;
      const double along = plan::Dot(d, theirs), beside = plan::Length(d - theirs * along);
      // out of their way, not past them, and not further than need be
      const double cost = far + 4 * std::max(0.0, .8 - beside) * (along > 0 ? 1 : .2) + 3 * std::max(0.0, .9 - plan::Length(d));
      bool past = false;
      for (double t = .2; t < far; t += .2) past = past || Apart(b.at + (q - b.at) * (t / far), o.at) < std::min(.5, Apart(b.at, o.at) - .02);
      if (!past && cost < best) { best = cost; to = q; }
    }
  }
  b.barred = 0;
  b.path.clear();
  b.asked = t_;
  b.goal = to;
  b.last = to;
  if (best < 1e9) b.path.push_back(to); else b.pause = std::max(b.pause, .6);
}

void Pack::Advance(Beast& b, Soon& soon, double dt) {
  const Ways& ways = WaysOf(b.kind);
  const double r = RadiusOf(b.kind) - .06;
  b.want.go = b.want.go && !b.path.empty();
  P2 aim = b.at;
  double left = 0, aside = 0;
  if (b.want.go) {
    // as far ahead along its way as it can go to in a straight line: so it cuts a corner without touching it
    const double most = Far(b.speed);
    aim = b.path.front();
    bool open = false;
    for (double part : {1.0, .8, .62, .46, .32}) { const P2 q = Ahead(b.at, b.path, 0, most * part); if (ways.Straight(b.at, q)) { aim = q; open = true; break; } }
    // it has got off its way, and something is between the two: another way is looked for from here
    if (!open && t_ - b.asked > .8) b.asked = std::min(b.asked, t_ - 6.5);
    P2 p = b.at;
    for (P2 q : b.path) { left += Apart(p, q); p = q; if (left > 12) break; }
    left -= b.want.near;
    // others are walked round: it sees in good time who will be in its way, and goes a little to one side
    for (const Beast& o : beasts_) {
      if (o.id == b.id || !Solid(o.kind)) continue;
      const P2 d = o.at - b.at, v = plan::Facing(b.yaw) * std::max(.5, b.speed) - plan::Facing(o.yaw) * o.speed;
      const double vv = plan::Dot(v, v), soonest = vv > 1e-6 ? Clamp(plan::Dot(d, v) / vv, 0, 2.6) : 0;
      if (soonest <= 0) continue;
      const P2 miss = In(b.yaw, d - v * soonest); // where the other one is when they are nearest to each other
      const double by = plan::Length(miss), room = .85;
      if (by >= room || plan::Length(d) > 6) continue;
      // more than 0: to its right, so it goes by on the left; those who meet head on both keep to their right
      const double much = std::atan2(room - by, std::max(.45, std::max(.5, b.speed) * soonest)) * (1 - .6 * soonest / 2.6);
      aside += miss.x > .02 ? much : -much;
    }
    aside = Clamp(aside, -.8, .8) + b.round;
    // not into a wall
    const double onward = plan::YawOf(plan::Unit(aim - b.at + plan::Facing(b.yaw) * 1e-3));
    for (double part : {1.0, .6, .3, .0}) if (part <= 0 || ways.Straight(b.at, b.at + plan::Facing(onward + aside * part) * .8)) { aside *= part; break; }
  }
  Going g{b.at, b.yaw, b.speed, b.turning};
  Steer(g, b.kind, b.want, aim, left, aside, dt);
  P2 next = g.at;
  // somebody is in its way all the same: round them if there is room, or one of the two lets the other by
  const double close = b.barred > 3 ? .30 : .55; // in the end they squeeze past each other
  const auto meets = [&](P2 q) -> const Beast* {
    for (const Beast& o : beasts_) if (o.id != b.id && Solid(o.kind) && Apart(o.at, q) < close && Apart(o.at, q) < Apart(o.at, b.at) - 1e-9) return &o;
    return nullptr;
  };
  if (const Beast* o = meets(next)) {
    // it stops, turns to where there is room, and goes on
    const double onward = plan::YawOf(plan::Unit(aim - b.at + plan::Facing(b.yaw) * 1e-3)), at = AngleTo(onward, plan::YawOf(plan::Unit(o->at - b.at)));
    const double side = b.round > .1 ? 1 : b.round < -.1 ? -1 : at < -.02 ? 1 : -1;
    bool room = false;
    for (double turn : {.5, .8, 1.1, 1.4, 1.7}) {
      const P2 q = b.at + plan::Facing(onward + side * turn) * .3;
      if (meets(q) || !field_.Fits(q, r)) continue;
      b.round = side * turn;
      room = true;
      break;
    }
    next = b.at;
    g.speed = Toward(g.speed, 0, 9 * dt);
    b.barred += room ? .5 * dt : dt;
    if (b.barred > .7 && b.want.go && GivesWay(b, *o)) StepAside(b, *o);
  } else {
    b.barred = std::max(0.0, b.barred - .5 * dt);
    b.round = Toward(b.round, 0, 1.4 * dt);
  }
  if (!field_.Fits(next, r) && field_.Fits(b.at, r)) {
    // along the wall, if that leads on
    const double by = Apart(next, b.at);
    bool on = false;
    for (double turn : {.35, -.35, .8, -.8, 1.25, -1.25}) {
      const P2 q = b.at + plan::Facing(g.yaw + turn) * (by * std::cos(turn));
      if (!field_.Fits(q, r) || (b.want.go && plan::Dot(q - b.at, aim - b.at) < 0)) continue;
      next = q;
      g.speed = Toward(g.speed, .7, 6 * dt);
      if (b.want.go) b.round = Toward(b.round, turn, 5 * dt); // and it turns that way
      on = true;
      break;
    }
    if (!on) { next = b.at; g.speed = Toward(g.speed, 0, 9 * dt); b.stuck += dt; if (b.stuck > .4) { b.stuck = 0; b.path.clear(); b.asked = std::min(b.asked, t_ - 2); } }
  } else b.stuck = std::max(0.0, b.stuck - dt);
  const double gone = Apart(next, b.at), was = b.speed;
  b.way += gone;
  b.at = next;
  b.yaw = g.yaw;
  b.speed = g.speed;
  b.turning = g.turning;
  // its weight: forwards when it gets going, back when it stops, and into a bend
  const double push = (b.speed - was) / dt, two = OnTwoFeet(b.kind) ? 1 : 0;
  Ease(b.lean, b.leans, Clamp(push * (two ? .032 : .03), -.16, .15), .26, dt);
  Ease(b.bank, b.banks, Clamp(std::atan(b.speed * b.turning / 9.81) * .6, -.16, .16), .28, dt);
  // the shoulders go first
  const double to = b.want.go ? AngleTo(b.yaw, plan::YawOf(plan::Unit(aim - b.at + plan::Facing(b.yaw) * 1e-3))) : b.want.face ? AngleTo(b.yaw, b.want.yaw) : 0;
  Ease(b.twist, b.twists, Clamp(to * .55, -.42, .42), .30, dt);

  // where it will be if it goes on like that
  Going s = g;
  s.at = b.at;
  size_t corner = 0;
  double rest = left;
  constexpr int kEach = 4;
  for (int k = 0; k < 3 * kEach; ++k) {
    const double h = motion::kSoon[2] / (3 * kEach);
    while (b.want.go && corner + 1 < b.path.size() && Behind(s.at, b.path, corner)) ++corner;
    const P2 to2 = b.want.go ? Ahead(s.at, b.path, corner, Far(s.speed)) : s.at, from = s.at;
    Steer(s, b.kind, b.want, to2, rest, k < kEach ? aside : 0, h);
    rest -= Apart(s.at, from);
    if (k % kEach == kEach - 1) { soon.at[k / kEach] = s.at; soon.yaw[k / kEach] = s.yaw; }
  }
}

void Pack::LookTo(Beast& b, double to, double down, double quick, double dt) {
  Ease(b.headYaw, b.headTurns, to, Clamp(1.1 / quick, .16, .8), dt);
  Ease(b.headDown, b.headDowns, down, Clamp(1.3 / quick, .2, .8), dt);
  b.gaze = Toward(b.gaze, 1, dt * 2.5);
}
void Pack::LookAt(Beast& b, const Watcher& who, bool minds, double most, double quick, double dt) {
  if (minds) {
    const P2 d = who.at - b.at;
    const double off = plan::Length(d), high = OnTwoFeet(b.kind) ? TallOf(b.kind, b.look) * .93 + (b.bare > .3 ? .2 : 0) : .55;
    LookTo(b, Clamp(AngleTo(b.yaw, plan::YawOf(plan::Unit(d))), -most, most), Clamp(std::atan2(high - 1.45, std::max(.6, off)), -.6, .6), quick, dt);
    return;
  }
  Ease(b.headYaw, b.headTurns, 0, .6, dt);
  Ease(b.headDown, b.headDowns, 0, .6, dt);
  b.gaze = Toward(b.gaze, 0, dt * 1.6);
}
void Pack::Glance(Beast& b, double most, double dt) {
  // somewhere, and it stays there for a moment, and somewhere else
  const uint32_t n = static_cast<uint32_t>(std::floor(b.age * .85 + .35 * std::sin(b.age * 1.3)));
  Rng r(Hash(static_cast<uint32_t>(b.id), n, 0x61A5u));
  LookTo(b, r.Range(-most, most), r.Range(-.15, .3), 2.6, dt);
}

// ------------------------------------------------------------------ feet

namespace {
/** Where a recorded foot is in the level, and which way it points. */
struct Place { P2 at; double yaw; };
Place PlaceOf(const Beast& b, int k, double leg, P2 at, double yaw) {
  const motion::Foot f = motion::FootOf(b.move.now, k == 0);
  const double under = b.move.now.shift[2];
  return {at + Out(yaw, f.x * leg, (under + (f.z - under) * b.move.longer) * leg), AngleTo(0, yaw + f.turn)};
}

void WalkOn(Beast& b, const Soon& soon, double dt) {
  const double leg = LegOf(b), size = leg / .835;
  motion::Wish w;
  for (int k = 0; k < 3; ++k) {
    const P2 d = In(b.yaw, soon.at[k] - b.at);
    w.x[k] = d.x / leg;
    w.z[k] = d.z / leg;
    w.turn[k] = AngleTo(b.yaw, soon.yaw[k]);
  }
  w.speed = b.speed / leg;
  const bool first = b.move.moment < 0;
  if (first) b.move.seed = Hash(static_cast<uint32_t>(b.id), b.look, 0x5EEDu);
  motion::Move(b.move, CastOf(b), w, dt);
  // it walks with the recording; whoever stands, or is pushed about, steps by itself
  const bool slow = b.speed < .25 || plan::Length(b.goes - plan::Facing(b.yaw) * b.speed) > .6;
  const double fast = std::min(plan::Length(b.goes), 3.0);
  const P2 goes = plan::Unit(b.goes) * fast;
  for (int k = 0; k < 2; ++k) {
    Sole &s = b.soles[k], &o = b.soles[1 - k];
    const Place p = PlaceOf(b, k, leg, b.at, b.yaw);
    if (first) { s = {}; s.at = p.at; s.yaw = p.yaw; continue; }
    const bool stands = b.move.stands[k];
    s.stood += dt;
    if (s.step >= 0) { // lifted over
      s.step = std::min(1.0, s.step + dt / s.takes);
      const double rest = (1 - s.step) * s.takes, u = Step01(.05, .95, s.step);
      const Place to = PlaceOf(b, k, leg, b.at + goes * (rest + (fast > .3 ? .5 * s.takes : 0)), AngleTo(0, b.yaw + b.turning * (rest + .10)));
      s.at = s.from + (to.at - s.from) * u;
      s.yaw = s.turned + AngleTo(s.turned, to.yaw) * u;
      s.lift = (.030 + .10 * std::min(.4, Apart(s.from, to.at)) + .022 * std::abs(AngleTo(s.turned, to.yaw))) * size * std::sin(kPi * std::pow(s.step, .85));
      if (s.step >= 1) { s.step = -1; s.down = true; s.stood = 0; s.lift = 0; ++b.steps; }
    } else if (s.down) {
      const double off = Apart(s.at, p.at), askew = std::abs(AngleTo(s.yaw, p.yaw)), behind = In(b.yaw, s.at - b.at).z;
      // off it goes with the recording, or a moment sooner when the leg would have to be longer than it is
      if (!slow && (!stands || (behind > .40 * leg && behind - In(b.yaw, p.at - b.at).z > .06 * size))) {
        s.down = false;
        s.stood = 0;
        s.off = s.at - p.at;
        s.goes = {};
        s.askew = AngleTo(p.yaw, s.yaw);
        s.askewGoes = 0;
      } else if (const double most = (slow ? .13 : .26) * size, turned = slow ? .46 : .95; (off > most || askew > turned) && o.step < 0 && (o.down || !slow) && o.stood > (slow ? .07 : 0) &&
                 off / most + askew / turned >= Apart(o.at, PlaceOf(b, 1 - k, leg, b.at, b.yaw).at) / most * (o.down ? .75 : 0)) {
        s.step = 0;
        s.takes = Clamp(.40 - .05 * std::abs(b.turning) - .09 * fast, .17, .40);
        s.from = s.at;
        s.turned = s.yaw;
        s.down = false;
      }
    } else { // in the air
      Ease(s.off.x, s.goes.x, 0, .20, dt);
      Ease(s.off.z, s.goes.z, 0, .20, dt);
      Ease(s.askew, s.askewGoes, 0, .20, dt);
      s.at = p.at + s.off;
      s.yaw = AngleTo(0, p.yaw + s.askew);
      if ((stands && s.stood > .07 && In(b.yaw, p.at - b.at).z < .30 * leg) || slow) {
        if (s.stood > .09) ++b.steps;
        s.down = true;
        s.stood = 0;
      }
    }
    s.grip = Toward(s.grip, s.down ? 1 : 0, dt / (s.down ? .07 : .09));
  }
}

/** How the limbs of one on four or six take turns. */
struct Turns {
  double after;  // when it comes down, in parts of a round
  double stands; // for how much of a round it stands
  double reach;  // m it may be from where it rests
  double high;   // m it is lifted
};
Turns TurnsOf(const Beast& b, int i, double v) {
  const double run = b.running;
  if (b.kind == Kind::Hound) {
    // a walk: a foot, then the hand on that side; faster, crosswise; a run: both feet, then both hands
    const bool foot = i >= 2, right = i % 2 == 1;
    const double trot = Step01(.9, 2.2, v), walk = (right ? .5 : 0) + (foot ? 0 : Mix(.25, .46, trot));
    return {Mix(walk, foot ? (right ? .13 : 0) : (right ? .57 : .42), run), Mix(Mix(.66, .49, trot), .38, run), .40, foot ? Mix(.06, .13, run) : Mix(.08, .17, run)};
  }
  static const double after[6] = {0, .50, .93, .09, .42, .57}, high[6] = {.13, .10, .09, .12, .08, .11};
  return {after[i], Mix(.66, .47, run), .33, high[i] + .06 * run};
}
/** m a round. */
double RoundOf(const Beast& b, double v) {
  if (b.kind == Kind::Hound) return Mix(Mix(.72, 1.30, Step01(.4, 2.5, v)), 1.62, b.running);
  return Mix(.60, 1.20, Step01(.4, 3, v));
}
double Part(double v) { return v - std::floor(v); }

void CrawlOn(Beast& b, const Soon& soon, double dt) {
  const int n = LimbsOf(b.kind);
  const double v = std::min(plan::Length(b.goes), 4.0), spin = std::abs(b.turning);
  P2 rest[6];
  for (int i = 0; i < n; ++i) { rest[i] = StandOf(b.kind, b.look, i); rest[i].x *= 1 + .22 * b.low; }
  if (b.move.moment < 0) {
    b.move.moment = 0;
    for (int i = 0; i < n; ++i) { b.soles[i] = {}; b.soles[i].at = b.at + Out(b.yaw, rest[i].x, rest[i].z); b.soles[i].yaw = b.yaw; }
  }
  b.running = Toward(b.running, Step01(2.45, 3.0, v), 3 * dt);
  const bool goes = v > (b.going ? .22 : .32);
  const P2 ahead = plan::Unit(b.goes);
  if (goes && !b.going) { // the one that has been left behind most goes first
    int k = 0;
    double most = -1e9;
    for (int i = 0; i < n; ++i) { const double behind = plan::Dot(b.at + Out(b.yaw, rest[i].x, rest[i].z) - b.soles[i].at, ahead) + (i < 2 ? .02 : 0); if (b.soles[i].down && behind > most) { most = behind; k = i; } }
    const Turns t = TurnsOf(b, k, v);
    b.gait = Part(t.after + t.stands);
  }
  b.going = goes;
  const double f = goes ? v / RoundOf(b, v) : 0;
  b.gait = Part(b.gait + f * dt);

  // where it is going to be, `secs` from now
  const P2 aside = b.goes - plan::Facing(b.yaw) * b.speed;
  const auto Later = [&](double secs) {
    const double u = Clamp(secs * 3, 0, 1.6), a = u * (2 - u), c = u * (u - 1) / 2;
    return Place{b.at + (soon.at[0] - b.at) * a + (soon.at[1] - b.at) * c + aside * std::min(secs, .3), b.yaw + AngleTo(b.yaw, soon.yaw[0]) * a + AngleTo(b.yaw, soon.yaw[1]) * c};
  };
  int up = 0, worst = -1;
  double need = 1;
  for (int i = 0; i < n; ++i) {
    const Sole& s = b.soles[i];
    if (!s.down) { ++up; continue; }
    const double much = plan::Length(In(b.yaw, s.at - b.at) - rest[i]) / .11 + std::abs(AngleTo(s.yaw, b.yaw)) / .45;
    if (much > need && s.stood > .08) { need = much; worst = i; }
  }
  const int may = n == 6 ? 2 + (spin > 1) : 1 + (spin > 1.2 || need > 2.5);
  for (int i = 0; i < n; ++i) {
    Sole& s = b.soles[i];
    const Turns t = TurnsOf(b, i, v);
    s.stood += dt;
    if (s.down) {
      const double off = plan::Length(In(b.yaw, s.at - b.at) - rest[i]);
      double takes = 0;
      if (goes) {
        const double turn = Part(b.gait - t.after), whole = (1 - t.stands) / f;
        if (turn >= t.stands && turn < t.stands + .6 * (1 - t.stands) && s.stood > .06) takes = std::max(.6 * whole, (1 - turn) / f);
        else if (off > t.reach && (b.soles[i ^ 1].down || off > 1.3 * t.reach)) takes = .75 * whole;
        if (takes > 0) takes = Clamp(takes, .12, .55);
      } else if (i == worst && up < may) takes = Clamp(.36 - .06 * spin - .03 * need, .17, .36);
      if (takes > 0) {
        s.down = false;
        s.step = 0;
        s.takes = takes;
        s.from = s.at;
        s.turned = s.yaw;
        s.stood = 0;
        ++up;
      }
    } else {
      const bool lifted = s.step <= 0;
      s.step = std::min(1.0, s.step + dt / s.takes);
      const auto Mm = [](double m) { return static_cast<uint32_t>(static_cast<int64_t>(m * 1000)); };
      Rng r(Hash(Hash(static_cast<uint32_t>(b.id), static_cast<uint32_t>(i)), Mm(s.from.x), Mm(s.from.z))); // no step like the last
      const double left = (1 - s.step) * s.takes, u = s.step, e = u * u * (3 - 2 * u), loose = n == 6 ? .045 : .022;
      // it comes down where it will be right half way through standing there
      const Place lands = Later(left), mid = Later(left + (goes ? std::min(.4, t.stands / f / 2) : .06));
      const P2 there = lands.at + Out(lands.yaw, rest[i].x, rest[i].z);
      P2 far = mid.at + Out(mid.yaw, rest[i].x + r.Range(-loose, loose) + (n == 4 && i >= 2 ? (i % 2 ? .04 : -.04) * b.running : 0), rest[i].z + r.Range(-loose, loose)) - there;
      const double much = plan::Length(far);
      if (much > .92 * t.reach) far = far * (.92 * t.reach / much);
      const P2 to = there + far;
      // when it thinks better of where it goes, what is in the air swings over and does not leap
      const double swings = lifted ? 1 : 1 - std::exp(-dt / .07);
      s.off = lifted ? to : s.off + (to - s.off) * swings;
      s.askew = lifted ? AngleTo(0, mid.yaw) : AngleTo(0, s.askew + AngleTo(s.askew, mid.yaw) * swings);
      s.at = s.from + (s.off - s.from) * e;
      s.yaw = s.turned + AngleTo(s.turned, s.askew) * e;
      s.lift = t.high * r.Range(.8, 1.2) * std::min(1.0, .35 + Apart(s.from, to) / .45) * std::sin(kPi * std::pow(u, .84));
      if (u >= 1) { s.down = true; s.step = -1; s.stood = 0; s.lift = 0; ++b.steps; }
    }
    s.grip = Toward(s.grip, s.down ? 1 : 0, dt / (s.down ? .05 : .06));
  }

  // what it weighs rests on the limbs that stand: it sinks and is pushed up, and sways to where they are
  for (double left = std::min(dt, .1); left > 1e-9;) {
    const double h = std::min(left, 1.0 / 120);
    left -= h;
    if (n == 4) {
      const double heavy = 9.8 * Mix(.80, .55, b.running), stiff = 140, damp = 7.5; // the back carries some of it
      for (int e = 0; e < 2; ++e) {
        Weight& w = b.weight[e];
        const Sole &l = b.soles[2 * e], &r = b.soles[2 * e + 1];
        const double on = l.grip + r.grip;
        w.ys += (-heavy + on * (stiff * (heavy / (2 * stiff) - w.y) - damp * w.ys) - 1.2 * w.ys) * h;
        w.y = Clamp(w.y + w.ys * h, -.13, .11);
        const P2 pl = In(b.yaw, l.at - b.at), pr = In(b.yaw, r.at - b.at);
        if (on > .2) Ease(w.x, w.xs, Clamp(.30 * (l.grip * pl.x + r.grip * pr.x) / on, -.07, .07), .20, h);
        Ease(w.z, w.zs, Clamp(.10 * (pl.z + pr.z - rest[2 * e].z - rest[2 * e + 1].z), -.07, .07), .12, h);
      }
    } else {
      Weight &w = b.weight[0], &tips = b.weight[1];
      double on = 0;
      P2 where;
      for (int i = 0; i < n; ++i) { on += b.soles[i].grip; where = where + In(b.yaw, b.soles[i].at - b.at) * b.soles[i].grip; }
      if (on > .5) where = where * (1 / on);
      const double heavy = 9.8 * .8, stiff = 46, damp = 2.5;
      w.ys += (-heavy + on * (stiff * (heavy / (6 * stiff) - w.y) - damp * w.ys)) * h;
      w.y = Clamp(w.y + w.ys * h, -.11, .10);
      Ease(w.x, w.xs, Clamp(.35 * where.x, -.08, .08), .24, h);
      Ease(w.z, w.zs, Clamp(.35 * where.z, -.08, .08), .24, h);
      Ease(tips.x, tips.xs, Clamp(1.1 * where.z, -.24, .24), .26, h);
      Ease(tips.z, tips.zs, Clamp(-1.1 * where.x, -.24, .24), .26, h);
    }
  }
}
} // namespace

void Carry(Beast& b, const Soon& soon, double dt) {
  b.steps = 0;
  b.age += dt;
  if (dt > 0) {
    const P2 v = b.age <= dt * 1.5 || b.move.moment < 0 ? P2{} : (b.at - b.was) * (1 / dt);
    b.goes = b.goes + (v - b.goes) * (1 - std::exp(-dt / .05));
  }
  b.was = b.at;
  b.stands = b.speed > .08 ? 0 : b.stands + dt;
  if (OnTwoFeet(b.kind)) WalkOn(b, soon, dt);
  else if (OnFour(b.kind)) CrawlOn(b, soon, dt);
  if (dt <= 0) return;
  const bool time = b.kind == Kind::Faceling && b.doing == 2 && b.look % 9 >= 7 && b.mood == Mood::Roam && b.pause > .7 && b.stands > .8 && b.stands < 3.2 && b.wave <= 0;
  Ease(b.wrist, b.wrists, time ? 1 : 0, .62, dt);
  Ease(b.tucked, b.tucks, b.kind == Kind::Faceling && (CastOf(b) & motion::Only(motion::Reel::kHandsInPocketsStand)) ? 1 : 0, .45, dt);
  // hair swings behind what the head does: it stays back when it is off, and comes after when it stops
  const double bob = OnTwoFeet(b.kind) ? b.move.shiftGoes[1] * .25 : b.weight[0].ys * .35;
  const P2 to{b.bank * .5 + .035 * b.turning + .05 * b.headTurns, -.05 * b.speed - 1.2 * b.lean - bob};
  const double h = std::min(dt, .05);
  b.hangs = b.hangs + ((to - b.hang) * 95.0 - b.hangs * 7.0) * h;
  b.hang = b.hang + b.hangs * h;
  b.hang = {Clamp(b.hang.x, -.5, .5), Clamp(b.hang.z, -.6, .5)};
}

void Along(Beast& b, double dt) {
  Soon soon;
  Going g{b.at, b.yaw, b.speed, b.turning};
  const auto On = [&](double secs) { for (int k = 0; k < 4; ++k) { const double h = secs / 4; g.yaw += g.turning * h; g.at = g.at + plan::Facing(g.yaw - g.turning * h / 2) * (g.speed * h); } };
  On(dt);
  b.at = g.at;
  b.yaw = AngleTo(0, g.yaw);
  b.way += b.speed * dt;
  g.yaw = b.yaw;
  for (int k = 0; k < 3; ++k) { On(motion::kSoon[0]); soon.at[k] = g.at; soon.yaw[k] = g.yaw; }
  Carry(b, soon, dt);
}

} // namespace beast
} // namespace yr
