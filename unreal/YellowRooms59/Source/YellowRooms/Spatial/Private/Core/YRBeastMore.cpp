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
/** How far off somebody can be heard, m. */
double Noise(const Watcher& who) { return who.speed > 2.2 ? 17 : who.speed < .3 ? 1.2 : who.stooped ? 2.2 : 6.5; }
} // namespace

void Pack::Stroll(Beast& b, double from, double to, double speed, double rest0, double rest1, double dt) {
  if (b.pause > 0) { b.pause -= dt; Halt(b, dt); return; }
  if (b.path.empty()) {
    P2 q;
    if (t_ - b.asked > 1 && SomewhereNear(b, from, to, q)) b.last = q;
    else if (t_ - b.asked <= 1) { Halt(b, dt); return; }
  }
  if (Go(b, b.last, speed, dt)) { b.pause = rng_.Range(rest0, rest1); b.last = b.at; }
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
  b.headYaw = Toward(b.headYaw, (sees || hears) && std::abs(at) < 1.8 ? Clamp(at, -1, 1) : .5 * std::sin(b.since * .9 + b.id), 2.2 * dt);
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
      if (Go(b, b.last, kWretchCome, dt, .6) && b.lost > .5) To(b, Mood::Search);
      if (b.since > 40) To(b, Mood::Search);
      break;
    case Mood::Chase: // a few seconds as fast as one runs, and then its legs give way
      b.nerve -= dt;
      if (b.nerve < 0) { // it stands there, bent over, and cannot
        Halt(b, dt);
        b.rested = 0; // and it is a while before it can run again
        if (b.nerve < -kWretchSpent) To(b, Mood::Search);
        break;
      }
      Go(b, b.last, kWretchChase * (b.nerve > 1 ? 1 : .55 + .45 * b.nerve), dt, .5);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(1.6, 3.2); Say(Sound::Moan, b, .9, 1.4); }
      Seize(b, who);
      if (b.lost > 2.2) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (hears || sees) { To(b, Mood::Come); break; }
      Halt(b, dt);
      if (b.since > 8) { b.last = b.at; To(b, Mood::Roam); }
      break;
    default:
      Away(b, who, kWretchCome, dt);
      break;
  }
}

// ------------------------------------------------------------------ a duller: seen, it runs; unseen, it is behind the wall

void Pack::Hide(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at);
  b.headYaw = Toward(b.headYaw, sight ? 0 : Clamp(AngleTo(b.yaw, toward), -1.2, 1.2), 1.6 * dt);
  if (b.mood != Mood::Watch) b.reach = Toward(b.reach, 0, 1.8 * dt);
  if (sight && b.mood != Mood::Leave && (off < 14 || LooksAt(who, b.at, .5))) { b.seen = true; b.turned = b.turned + dt; if (b.turned > .45) { To(b, Mood::Leave); b.last = b.at; return; } }
  else if (!sight) b.turned = 0;
  switch (b.mood) {
    case Mood::Roam: {
      if (!sight && off < kThrough && std::abs(AngleTo(b.yaw, toward)) < 3.2) { To(b, Mood::Watch); break; }
      if (b.pause > 0) { b.pause -= dt; Halt(b, dt); break; }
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
      if (b.path.empty()) { Halt(b, dt); break; }
      if (Go(b, b.last, off > 9 ? kDullerWalk * 1.5 : kDullerWalk, dt, .2)) b.pause = rng_.Range(.4, 1.8);
      if (b.since > 170) To(b, Mood::Leave);
      break;
    }
    case Mood::Watch: // it puts an arm through the wall
      Halt(b, dt);
      Turn(b, toward, dt, 5);
      if (off > kThrough + .5) { b.pause = .3; b.last = b.at; To(b, Mood::Roam); break; }
      if (b.since < .1 && b.voice < t_) { b.voice = t_ + 2.5; Say(Sound::Scratch, b, 1, 1.3); }
      b.reach = Toward(b.reach, off < kThrough ? 1 : 0, dt / 1.7);
      if (b.reach >= 1 && off < kThrough - .15 && caught_ < 0) { caught_ = b.id; caughtBy_ = b.kind; }
      if (b.since > 7) { b.pause = 3; b.last = b.at; To(b, Mood::Roam); }
      break;
    default: // away, quicker than anybody
      if (b.path.empty() && !sight && b.since > 1.5 && off > 10) { b.turned = 0; b.pause = rng_.Range(5, 14); b.last = b.at; To(b, Mood::Roam); break; }
      Away(b, who, kDullerFlee, dt);
      break;
  }
}

// ------------------------------------------------------------------ a partygoer: it is so glad to see one

void Pack::Greet(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at)), at = AngleTo(b.yaw, toward);
  const bool sight = field_.Sees(b.at, who.at), eyes = sight && LooksAt(who, b.at, .6);
  if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt;
  b.headYaw = Toward(b.headYaw, sight && std::abs(at) < 1.7 ? Clamp(at, -1.1, 1.1) : 0, 3 * dt);
  b.reach = Toward(b.reach, b.mood == Mood::Chase && off < 2.8 ? 1 : 0, 3 * dt);
  b.wave = Toward(b.wave, 0, dt * .6);
  switch (b.mood) {
    case Mood::Roam:
      if (sight && off < 24) { To(b, Mood::Watch); b.wave = 1.6; Say(Sound::Horn, b, .9, 1.6); break; }
      Stroll(b, 5, 20, kPartyWalk, .8, 4, dt);
      if (b.since > 160) To(b, Mood::Leave);
      break;
    case Mood::Watch: // it stands there and waves
      Halt(b, dt);
      Turn(b, toward, dt, 3.5);
      if (b.wave <= 0 && b.since < 4) b.wave = 1.6;
      if (sight && who.speed > 2.2) { To(b, Mood::Chase); break; }
      if (b.since > 5 || off < 4.5) To(b, Mood::Come);
      break;
    case Mood::Come: // looked at, it walks; not looked at, it hurries
      if (sight && b.since > 1 && (who.speed > 2.2 || off < 2.3)) { To(b, Mood::Chase); Say(Sound::Horn, b, 1, 1.6); break; }
      Go(b, b.last, eyes ? kPartyWalk * .75 : kPartyCome, dt, 1.0);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(6, 12); Say(Sound::Horn, b, .5, 1.6); }
      if (b.lost > 6) To(b, Mood::Search);
      break;
    case Mood::Chase:
      Go(b, b.lost > 1.2 ? b.last : who.at, kPartyChase * (b.since < 10 ? 1 : std::max(.7, 1 - (b.since - 10) * .03)), dt, .5);
      Seize(b, who);
      if (b.lost > 3 || b.since > 30) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (sight && off < 14 && std::abs(at) < 1.6) { To(b, who.speed > 2.2 ? Mood::Chase : Mood::Come); break; }
      if (Go(b, b.last, kPartyWalk, dt)) b.headYaw = std::sin(b.since * 2.0);
      if (b.since > 9) To(b, Mood::Leave);
      break;
    default:
      Away(b, who, kPartyWalk, dt);
      break;
  }
}

// ------------------------------------------------------------------ a drowner: under the water

void Pack::Lurk(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at), wet = field_.Wet(b.at), wading = field_.Wet(who.at);
  if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt;
  b.headYaw = Toward(b.headYaw, b.low < .3 && sight ? Clamp(AngleTo(b.yaw, toward), -.9, .9) : 0, 2 * dt);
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
      if (b.low < .5) Turn(b, toward, dt, 2.2);
      if (b.low <= 0) { To(b, Mood::Chase); b.lost = 0; Say(Sound::Moan, b, .8, 1.6); }
      break;
    case Mood::Chase:
      Go(b, b.lost > 1.5 ? b.last : who.at, (wet ? kDrownerWet : kDrownerDry) * (b.since < 12 ? 1 : .8), dt, .5);
      Seize(b, who);
      if (b.lost > 5 || b.since > 45) { b.last = b.at; To(b, Mood::Leave); }
      break;
    default: { // back to the water, and under
      if (sight && off < 5 && b.since > 3) { To(b, Mood::Chase); break; }
      if (wet && field_.Fits(b.at, 1.0) && b.since > 2.5) {
        Halt(b, dt);
        if (b.speed < .05) { b.turned = 0; To(b, Mood::Roam); }
        break;
      }
      if (b.path.empty() && t_ - b.asked > .5) { P2 q; if (SomewhereNear(b, 1.5, 16, q)) { if (field_.Wet(q) && field_.Fits(q, 1.0)) b.last = q; else b.path.clear(); } }
      if (b.path.empty()) Halt(b, dt); else Go(b, b.last, 1.0, dt, .3);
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
      Halt(b, dt);
      Turn(b, toward, dt, 4);
      if (!close && b.since > .5) { b.last = b.at; b.pause = 1.5; To(b, Mood::Roam); break; }
      if (b.since > 1.3) { To(b, Mood::Chase); Say(Sound::Shriek, b, .6, .4); }
      break;
    case Mood::Chase:
      Go(b, b.lost > 1 ? b.last : who.at, kClumpChase, dt, .6);
      if (b.reach > .7) Seize(b, who, kClumpReach);
      if (b.lost > 1.8 || b.since > 4.5) { b.last = b.at; To(b, Mood::Leave); }
      break;
    default:
      if (b.since > 12) { b.last = b.at; To(b, Mood::Roam); break; }
      Away(b, who, 1.8, dt);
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
    const double w = 1.7 + .5 * std::sin(id * 3), r = .42 + .22 * std::sin(t_ * .9 + id);
    to = b.goal + P2{std::cos(t_ * w + id), std::sin(t_ * w * 1.13 + id)} * r;
    up = b.turned - .22 + .16 * std::sin(t_ * 2.3 + id);
    // somebody under its lamp
    b.crowded = female && sight && Apart(who.at, b.goal) < 2.2 ? b.crowded + dt * (who.speed > 2.2 ? 2 : 1) : std::max(0.0, b.crowded - .5 * dt);
    if (b.crowded > 4) { b.crowded = 0; b.lost = 0; b.hits = 0; b.pause = 0; To(b, Mood::Chase); }
  }
  const P2 d = to - b.at;
  const double far = plan::Length(d), most = b.mood == Mood::Chase ? kMothFly : 1.7;
  if (far > 1e-4) {
    const P2 u = d * (1 / far);
    b.speed = Toward(b.speed, std::min(most, far * 3.4), 9 * dt);
    const P2 next = b.at + u * std::min(b.speed * dt, far), slide = b.at + P2{u.x, 0} * (b.speed * dt), other = b.at + P2{0, u.z} * (b.speed * dt);
    const double r0 = RadiusOf(b.kind);
    const P2 was = b.at;
    if (field_.Fits(next, r0)) b.at = next; else if (field_.Fits(slide, r0)) b.at = slide; else if (field_.Fits(other, r0)) b.at = other;
    b.way += Apart(was, b.at);
    Turn(b, plan::YawOf(u), dt, 9);
  }
  b.bank += (Clamp(std::sin(t_ * 2.9 + id) * .5, -1, 1) - b.bank) * std::min(1.0, dt * 6);
  b.height += Clamp(up - b.height, -1.6 * dt, 1.6 * dt);
  b.gait += dt * (9 + 3 * std::sin(id)); // beats of its wings
}

} // namespace beast
} // namespace yr
