// The six that came later, and how each of them can be got away from (YRBeast.h).
#include "Core/YRBeast.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace beast {

namespace {
double Clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double Toward(double v, double to, double by) { return v < to ? std::min(to, v + by) : std::max(to, v - by); }
double Apart(P2 a, P2 b) { return plan::Length(a - b); }
/** From the level to how a creature sees it: x to its right, z behind it. */
P2 In(double yaw, P2 d) { const double c = std::cos(yaw), s = std::sin(yaw); return {d.x * c - d.z * s, d.x * s + d.z * c}; }
/** Goes there without going past, in about so many seconds. */
void Ease(double& x, double& v, double to, double secs, double dt) {
  const double y = 2 / secs, e = std::exp(-y * dt), a = x - to, j = v + a * y;
  x = to + e * (a + j * dt);
  v = e * (v - j * y * dt);
}
/** How far off somebody can be heard, m. */
double Noise(const Watcher& who) { return who.speed > 2.2 ? 17 : who.speed < .3 ? 1.2 : who.stooped ? 2.2 : 6.5; }
} // namespace

void Pack::Stroll(Beast& b, double from, double to, double speed, double rest0, double rest1, double dt) {
  if (b.pause > 0) { b.pause -= dt; Halt(b); return; }
  if (b.path.empty()) {
    P2 q;
    if (t_ - b.asked > 1 && SomewhereNear(b, from, to, q)) b.last = q;
    else if (t_ - b.asked <= 1) { Halt(b); return; }
    else if (Apart(b.last, b.at) < .5) { b.pause = .5; Halt(b); return; } // nowhere to go that it could think of: it soon thinks again, it does not rest once more
  }
  if (Go(b, b.last, speed)) { b.pause = rng_.Range(rest0, rest1); b.last = b.at; }
}

void Pack::Strike(Beast& b, const Watcher& who, int most) {
  push_ = plan::Unit(who.at - b.at);
  b.hits += 1;
  Say(Sound::Thump, b, .7, 1.4);
  double all = 0;
  for (const Beast& o : beasts_) if (o.kind == b.kind) all += o.hits;
  if (all >= most && caught_ < 0) { caught_ = b.id; caughtBy_ = b.kind; }
}

// ------------------------------------------------------------------ a wretch: it hears

void Pack::Shamble(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at)), at = AngleTo(b.yaw, toward);
  const bool sight = field_.Sees(b.at, who.at);
  // its eyes are good for a few metres straight ahead
  const bool sees = sight && off < 5.5 && std::abs(at) < .9, hears = off < Noise(who) * (sight ? 1 : .7);
  if (sees || hears) { b.last = who.at; b.lost = 0; } else b.lost += dt;
  if ((sees || hears) && std::abs(at) < 1.8) LookAt(b, who, true, 1, 2.2, dt); else if (b.mood == Mood::Search || b.speed < .1) Glance(b, .7, dt); else LookAt(b, who, false, 1, 1.5, dt);
  b.reach = Toward(b.reach, b.mood == Mood::Chase && off < 2.6 ? 1 : 0, 3 * dt);
  b.rested = std::min(1.0, b.rested + dt / kWretchRest);
  switch (b.mood) {
    case Mood::Roam:
      if (t_ > b.voice && off < 26) { b.voice = t_ + rng_.Range(7, 15); Say(Sound::Moan, b, .7, 1.4); }
      if (sees || hears) {
        Say(Sound::Moan, b, 1, 1.4);
        To(b, Mood::Come);
        // and the others come too
        for (Beast& o : beasts_) if (o.kind == Kind::Wretch && o.id != b.id && o.mood == Mood::Roam && Apart(o.at, b.at) < 22) { o.last = who.at; o.lost = 0; To(o, Mood::Come); }
        break;
      }
      Stroll(b, 3, 13, kWretchWalk, 1.5, 7, dt);
      break;
    case Mood::Come: // to where the noise was
      if (sees && off < 5 && b.since > .8 && b.rested >= 1) { b.nerve = kWretchWind; To(b, Mood::Chase); Say(Sound::Shriek, b, .8, 1.5); break; }
      if (Go(b, b.last, kWretchCome, .6) && b.lost > .5) To(b, Mood::Search);
      if (b.since > 40) To(b, Mood::Search);
      break;
    case Mood::Chase: // a few seconds as fast as one runs, and then its legs give way
      b.nerve -= dt;
      if (b.nerve < 0) { // it stands there, bent over, and cannot
        Halt(b);
        b.rested = 0; // and it is a while before it can run again
        if (b.nerve < -kWretchSpent) To(b, Mood::Search);
        break;
      }
      Go(b, b.last, kWretchChase * (b.nerve > 1 ? 1 : .55 + .45 * b.nerve), .5);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(1.6, 3.2); Say(Sound::Moan, b, .9, 1.4); }
      Seize(b, who);
      if (b.lost > 2.2) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (hears || sees) { To(b, Mood::Come); break; }
      Halt(b);
      if (b.since > 8) { b.last = b.at; To(b, Mood::Roam); }
      break;
    default:
      Away(b, who, kWretchCome);
      break;
  }
}

// ------------------------------------------------------------------ a duller: seen, it runs; unseen, it is behind the wall

void Pack::Hide(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at);
  LookAt(b, who, !sight && off < 12, 1.2, 1.6, dt); // through the wall
  if (b.mood != Mood::Watch) b.reach = Toward(b.reach, 0, 1.8 * dt);
  if (sight && b.mood != Mood::Leave && (off < 14 || LooksAt(who, b.at, .5))) { b.seen = true; b.turned = b.turned + dt; if (b.turned > .45) { To(b, Mood::Leave); b.last = b.at; return; } }
  else if (!sight) b.turned = 0;
  switch (b.mood) {
    case Mood::Roam: {
      if (!sight && off < kThrough && std::abs(AngleTo(b.yaw, toward)) < 3.2) { To(b, Mood::Watch); break; }
      if (b.pause > 0) { b.pause -= dt; Halt(b); break; }
      // it goes where the player is, but on the other side
      if (b.path.empty() && t_ - b.asked > .8) {
        double best = 1e9;
        P2 to = b.at;
        std::vector<P2> way;
        for (int k = 0; k < 3; ++k) {
          P2 q;
          if (!SomewhereNear(b, 2, 14, q)) { b.asked = -1e9; continue; }
          const double cost = Apart(q, who.at) + (field_.Sees(q, who.at) ? 30 : 0);
          if (cost < best) { best = cost; to = q; way = b.path; }
          routes_ = 0;
        }
        routes_ = 1;
        b.path = way;
        b.goal = to;
        b.last = to;
        b.asked = t_;
      }
      if (b.path.empty()) { Halt(b); break; }
      if (Go(b, b.last, off > 9 ? kDullerWalk * 1.5 : kDullerWalk, .2)) b.pause = rng_.Range(.4, 1.8);
      if (b.since > 170) To(b, Mood::Leave);
      break;
    }
    case Mood::Watch: // it puts an arm through the wall
      Halt(b);
      Turn(b, toward, 5);
      if (off > kThrough + .5) { b.pause = .3; b.last = b.at; To(b, Mood::Roam); break; }
      if (b.since < .1 && b.voice < t_) { b.voice = t_ + 2.5; Say(Sound::Scratch, b, 1, 1.3); }
      b.reach = Toward(b.reach, off < kThrough ? 1 : 0, dt / 1.7);
      if (b.reach >= 1 && off < kThrough - .15 && caught_ < 0) { caught_ = b.id; caughtBy_ = b.kind; }
      if (b.since > 7) { b.pause = 3; b.last = b.at; To(b, Mood::Roam); }
      break;
    default: // away, quicker than anybody
      if (b.path.empty() && !sight && b.since > 1.5 && off > 10) { b.turned = 0; b.pause = rng_.Range(5, 14); b.last = b.at; To(b, Mood::Roam); break; }
      Away(b, who, kDullerFlee);
      break;
  }
}

// ------------------------------------------------------------------ a partygoer: it is so glad to see one

void Pack::Greet(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at)), at = AngleTo(b.yaw, toward);
  const bool sight = field_.Sees(b.at, who.at), eyes = sight && LooksAt(who, b.at, .6);
  if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt;
  if (b.mood != Mood::Search || b.speed > .3) LookAt(b, who, sight && std::abs(at) < 1.7, 1.1, 3, dt);
  b.reach = Toward(b.reach, b.mood == Mood::Chase && off < 2.8 ? 1 : 0, 3 * dt);
  b.wave = Toward(b.wave, 0, dt * .6);
  switch (b.mood) {
    case Mood::Roam:
      if (sight && off < 24) { To(b, Mood::Watch); b.wave = 1.6; Say(Sound::Horn, b, .9, 1.6); break; }
      Stroll(b, 5, 20, kPartyWalk, .8, 4, dt);
      if (b.since > 160) To(b, Mood::Leave);
      break;
    case Mood::Watch: // it stands there and waves
      Halt(b);
      Turn(b, toward, 3.5);
      if (b.wave <= 0 && b.since < 4) b.wave = 1.6;
      if (sight && who.speed > 2.2) { To(b, Mood::Chase); break; }
      if (b.since > 5 || off < 4.5) To(b, Mood::Come);
      break;
    case Mood::Come: // looked at, it walks; not looked at, it hurries
      if (sight && b.since > 1 && (who.speed > 2.2 || off < 2.3)) { To(b, Mood::Chase); Say(Sound::Horn, b, 1, 1.6); break; }
      Go(b, b.last, eyes ? kPartyWalk * .75 : kPartyCome, 1.0);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(6, 12); Say(Sound::Horn, b, .5, 1.6); }
      if (b.lost > 6) To(b, Mood::Search);
      break;
    case Mood::Chase:
      Go(b, b.lost > 1.2 ? b.last : who.at, kPartyChase * (b.since < 10 ? 1 : std::max(.7, 1 - (b.since - 10) * .03)), .5);
      Seize(b, who);
      if (b.lost > 3 || b.since > 30) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (sight && off < 14 && std::abs(at) < 1.6) { To(b, who.speed > 2.2 ? Mood::Chase : Mood::Come); break; }
      if (Go(b, b.last, kPartyWalk)) Glance(b, 1.1, dt);
      if (b.since > 9) To(b, Mood::Leave);
      break;
    default:
      Away(b, who, kPartyWalk);
      break;
  }
}

// ------------------------------------------------------------------ a drowner: under the water

void Pack::Lurk(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at), wet = field_.Wet(b.at), wading = field_.Wet(who.at);
  if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt;
  LookAt(b, who, b.low < .3 && sight, .9, 2, dt);
  b.reach = Toward(b.reach, (b.mood == Mood::Chase && off < 2.4) ? 1 : 0, 2.6 * dt);
  switch (b.mood) {
    case Mood::Roam: // it lies there, and nothing moves
      b.speed = 0;
      b.low = Toward(b.low, 1, dt / 2.4);
      if (b.low >= 1 && sight && off < (wading ? 3.4 : 1.6)) { To(b, Mood::Come); Say(Sound::Splash, b, 1, .2); }
      break;
    case Mood::Come: // up it gets
      b.speed = 0;
      b.low = Toward(b.low, 0, dt / 1.5);
      if (b.low < .1) Turn(b, toward, 2.6); // not before it stands
      if (b.low <= 0 && std::abs(AngleTo(b.yaw, toward)) < 1.2) { To(b, Mood::Chase); b.lost = 0; Say(Sound::Moan, b, .8, 1.6); }
      break;
    case Mood::Chase:
      Go(b, b.lost > 1.5 ? b.last : who.at, (wet ? kDrownerWet : kDrownerDry) * (b.since < 12 ? 1 : .8), .5);
      Seize(b, who);
      if (b.lost > 5 || b.since > 45) { b.last = b.at; To(b, Mood::Leave); }
      break;
    default: { // back to the water, and under
      if (sight && off < 5 && b.since > 3) { To(b, Mood::Chase); break; }
      if (wet && field_.Fits(b.at, 1.0) && b.since > 2.5) {
        Halt(b);
        if (b.speed < .05) { b.turned = 0; To(b, Mood::Roam); }
        break;
      }
      if (b.path.empty() && t_ - b.asked > .5) { P2 q; if (SomewhereNear(b, 1.5, 16, q)) { if (field_.Wet(q) && field_.Fits(q, 1.0)) b.last = q; else b.path.clear(); } }
      if (b.path.empty()) Halt(b); else Go(b, b.last, 1.0, .3);
      break;
    }
  }
}

// ------------------------------------------------------------------ a clump: leave it be

void Pack::Scuttle(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at);
  if (sight) { b.lost = 0; if (b.mood != Mood::Roam) b.last = who.at; } else b.lost += dt;
  b.reach = Toward(b.reach, b.mood == Mood::Watch ? .55 : b.mood == Mood::Chase && off < 3 ? 1 : 0, 2.4 * dt);
  const bool close = sight && (off < kClumpRoom || (off < 5.5 && who.speed > 2.2));
  switch (b.mood) {
    case Mood::Roam:
      if (close) { To(b, Mood::Watch); Say(Sound::Skitter, b, 1, .4); break; }
      if (t_ > b.voice && off < 18) { b.voice = t_ + rng_.Range(5, 12); Say(Sound::Skitter, b, .5, .3); }
      Stroll(b, 3, 12, kClumpWalk, 1, 8, dt);
      break;
    case Mood::Watch: // a limb goes up: it says so once
      Halt(b);
      Turn(b, toward, 4);
      if (!close && b.since > .5) { b.last = b.at; b.pause = 1.5; To(b, Mood::Roam); break; }
      if (b.since > 1.3) { To(b, Mood::Chase); Say(Sound::Shriek, b, .6, .4); }
      break;
    case Mood::Chase:
      Go(b, b.lost > 1 ? b.last : who.at, kClumpChase, .6);
      if (b.reach > .7) Seize(b, who, kClumpReach);
      if (b.lost > 1.8 || b.since > 4.5) { b.last = b.at; To(b, Mood::Leave); }
      break;
    default:
      if (b.since > 12) { b.last = b.at; To(b, Mood::Roam); break; }
      Away(b, who, 1.8);
      break;
  }
}

// ------------------------------------------------------------------ a moth: where the light is

void Pack::Flutter(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), id = b.id * 2.39996;
  const bool female = b.look % 5 < 2;
  const bool sight = off < 14 && field_.Sees(b.at, who.at);
  // its lamp, looked for now and then
  if (t_ > b.sawAt) {
    b.sawAt = t_ + rng_.Range(1.2, 2);
    P2 at;
    double high = 0;
    if (field_.Lamp(b.at, 7, at, high) && field_.Sees(b.at, at)) { b.goal = at; b.turned = high; } else if (b.turned <= 0) { b.goal = b.at; b.turned = 1.9; }
  }
  if (t_ > b.voice && off < 9) { b.voice = t_ + rng_.Range(.7, 1.3); Say(Sound::Flutter, b, .5, b.height); }
  P2 to;
  double up;
  if (b.mood == Mood::Chase) {
    to = who.at + P2{std::cos(t_ * 3.1 + id), std::sin(t_ * 2.7 + id)} * .30;
    up = 1.42 + .16 * std::sin(t_ * 5 + id);
    b.pause = std::max(0.0, b.pause - dt);
    if (b.pause > 0) { to = to + plan::Unit(b.at - who.at) * 1.4; up += .4; }
    // in the dark, or far from its lamp, it gives up
    const bool dark = field_.Light(who.at) < .16;
    b.lost = dark || !sight ? b.lost + dt : std::max(0.0, b.lost - dt);
    if (b.lost > 1.6 || Apart(b.at, b.goal) > 11 || b.since > 25) { b.hits = 0; b.crowded = 0; To(b, Mood::Roam); }
    if (off < .62 && b.pause <= 0) { b.pause = 1.5; Strike(b, who, 4); }
  } else {
    // round and round, but never twice the same way: every now and then it is drawn to another place beside the lamp
    if (t_ > b.nerve) {
      b.nerve = t_ + rng_.Range(.22, .62);
      const double round = plan::YawOf(plan::Unit(b.at - b.goal + P2{1e-3, 0})) + (b.id % 2 ? 1 : -1) * rng_.Range(.5, 2.3);
      b.last = b.goal + plan::Facing(round) * rng_.Range(.15, .80);
      b.rested = rng_.Range(-.50, -.12);
      b.hunger = rng_.Chance(.22) ? t_ + rng_.Range(.14, .34) : 0; // for a moment it only glides
    }
    to = b.last;
    up = b.turned + b.rested;
    // somebody under its lamp
    b.crowded = female && sight && Apart(who.at, b.goal) < 2.2 ? b.crowded + dt * (who.speed > 2.2 ? 2 : 1) : std::max(0.0, b.crowded - .5 * dt);
    if (b.crowded > 4) { b.crowded = 0; b.lost = 0; b.hits = 0; b.pause = 0; To(b, Mood::Chase); }
  }
  // it has weight: it swings past where it wants to be, and lies over in its bends
  const bool chase = b.mood == Mood::Chase, glides = !chase && t_ < b.hunger;
  const double most = chase ? kMothFly : 1.7;
  P2 pull = (to - b.at) * (chase ? 26 : 17) - b.goes * (chase ? 6.4 : 4.4);
  if (const double much = plan::Length(pull), can = glides ? 2 : chase ? 17 : 11; much > can) pull = pull * (can / much);
  b.goes = b.goes + pull * dt;
  if (const double fast = plan::Length(b.goes); fast > most) b.goes = b.goes * (most / fast);
  const double r0 = RadiusOf(b.kind);
  const P2 was = b.at, go = b.goes * dt;
  if (field_.Fits(b.at + go, r0)) b.at = b.at + go;
  else if (field_.Fits(b.at + P2{go.x, 0}, r0)) { b.at.x += go.x; b.goes.z *= -.3; }
  else if (field_.Fits(b.at + P2{0, go.z}, r0)) { b.at.z += go.z; b.goes.x *= -.3; }
  else b.goes = b.goes * -.3;
  b.way += Apart(was, b.at);
  b.speed = plan::Length(b.goes);
  const double off2 = AngleTo(b.yaw, b.speed > .15 ? plan::YawOf(plan::Unit(b.goes)) : b.yaw);
  Ease(b.turning, b.twists, Clamp(off2 * 7, -7.5, 7.5), .14, dt);
  b.yaw = AngleTo(0, b.yaw + b.turning * dt);
  Ease(b.bank, b.banks, Clamp(std::atan(b.speed * b.turning / 9.81) * 1.3 - In(b.yaw, pull).x * .035, -1, 1), .16, dt);
  // up and down as well, and the harder it has to work the faster it beats
  beast::Weight& lift = b.weight[0];
  const double climb = Clamp((up - b.height) * 30 - lift.ys * 7, -7, 9) * (glides ? .25 : 1) - (glides ? 1.6 : 0);
  lift.ys = Clamp(lift.ys + climb * dt, -1.7, 1.7);
  b.height += lift.ys * dt;
  if (const double top = b.turned - .05; !chase && b.height > top) { b.height = top; lift.ys = std::min(lift.ys, 0.0); } // the lamp itself
  Ease(b.lean, b.leans, Clamp(.22 * b.speed - .30 * lift.ys, -.5, .5), .18, dt);
  b.running = Toward(b.running, glides ? 1 : 0, 9 * dt);
  b.gait += dt * (8.2 + 1.5 * std::sin(id) + .28 * std::max(0.0, climb) + .10 * plan::Length(pull)) * (1 - .85 * b.running); // beats of its wings
}

} // namespace beast
} // namespace yr
