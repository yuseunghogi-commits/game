#include "Core/YRBeast.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace beast {

namespace {
constexpr double kPi = 3.14159265358979323846;
double Clamp(double v, double a, double b) { return v < a ? a : v > b ? b : v; }
double Toward(double v, double to, double by) { return v < to ? std::min(to, v + by) : std::max(to, v - by); }
double Apart(P2 a, P2 b) { return plan::Length(a - b); }
constexpr double kForget = 78;    // m: what is further off, and not seen, is no longer there
/** What hunts gets out of breath: its speed after so many seconds of a chase, as a part of its best. */
double Breath(double since) { return since < 9 ? 1 : std::max(.72, 1 - (since - 9) * .028); }
constexpr double kOneself = .62;  // m: no creature stands closer to the player, unless it seizes them
} // namespace

double AngleTo(double from, double to) {
  double d = std::fmod(to - from, 2 * kPi);
  if (d > kPi) d -= 2 * kPi;
  if (d < -kPi) d += 2 * kPi;
  return d;
}

bool LooksAt(const Watcher& who, P2 at, double within) {
  const P2 d = at - who.at;
  return plan::Length(d) < .05 || std::abs(AngleTo(who.yaw, plan::YawOf(plan::Unit(d)))) < within;
}

double RadiusOf(Kind k) { return k == Kind::Hound || k == Kind::Clump ? .42 : k == Kind::Moth ? .16 : .30; }

Herd HerdOf(int level) {
  Herd h;
  const auto Of = [&](Kind k) -> int& { return h.most[static_cast<int>(k)]; };
  switch (level) {
    case 1: Of(Kind::Hound) = 1; Of(Kind::Stealer) = 1; Of(Kind::Moth) = 5; break;
    case 2: Of(Kind::Smiler) = 2; Of(Kind::Wretch) = 2; Of(Kind::Clump) = 1; h.first = 60; h.rest0 = 30; h.rest1 = 95; break;
    case 3: Of(Kind::Stealer) = 2; Of(Kind::Duller) = 1; Of(Kind::Clump) = 1; break;
    case 4: Of(Kind::Faceling) = 4; Of(Kind::Duller) = 1; break;
    case 5: Of(Kind::Faceling) = 6; Of(Kind::Partygoer) = 1; break;
    case 6: Of(Kind::Faceling) = 4; Of(Kind::Wretch) = 2; break;
    case 7: Of(Kind::Drowner) = 3; break;
    case 13: Of(Kind::Duller) = 1; Of(Kind::Partygoer) = 1; break;
    default: break;
  }
  return h;
}

Pack::Pack(const Field& f, const Herd& herd, uint32_t seed) : field_(f), herd_(herd), rng_(Hash(seed, 0xBEA57u)), slim_(f, RadiusOf(Kind::Smiler)), broad_(f, RadiusOf(Kind::Hound)) {
  nextDanger_ = herd_.first;
  nextCalm_ = 4;
}

void Pack::Calm() {
  beasts_.clear();
  heard_.clear();
  caught_ = -1;
  push_ = {};
  nextDanger_ = t_ + std::max(40.0, herd_.first * .8);
  nextCalm_ = t_ + 12;
}

Beast& Pack::Put(Kind k, P2 at, double yaw, uint32_t look) {
  Beast b;
  b.id = ++ids_;
  b.kind = k;
  b.at = b.last = b.goal = at;
  b.yaw = yaw;
  b.look = look ? look : Hash(static_cast<uint32_t>(ids_), rng_.State());
  b.nerve = k == Kind::Moth ? 0 : kHoundNerve;
  b.shown = k == Kind::Smiler ? 0 : 1;
  b.hunger = k == Kind::Stealer ? rng_.Range(0, .45) : 0;
  b.voice = t_ + rng_.Range(2, 8);
  b.low = k == Kind::Drowner ? 1 : 0;
  b.height = field_.Floor(at);
  b.age = rng_.Range(0, 40);
  beasts_.push_back(b);
  return beasts_.back();
}

Beast* Pack::Find(int id) {
  for (Beast& b : beasts_) if (b.id == id) return &b;
  return nullptr;
}

void Pack::Say(Sound s, const Beast& b, double volume, double height) { heard_.push_back({s, b.at, height, volume}); }

void Pack::To(Beast& b, Mood m) {
  if (b.mood == m) return;
  b.mood = m;
  b.since = 0;
  b.path.clear();
  b.asked = -1e9;
}

bool Pack::PlaceFor(Kind k, const Watcher& who, P2& at) {
  P2 low, high;
  field_.Extent(low, high);
  const bool smiler = k == Kind::Smiler;
  if (routes_ > 0) return false;
  // no part of it is to be seen: a shoulder round a corner would be there from one moment to the next
  const auto seen = [&](P2 q) { const P2 d = plan::Unit(q - who.at), beside = P2{-d.z, d.x} * .45; return field_.Sees(who.at, q) || field_.Sees(who.at, q + beside) || field_.Sees(who.at, q - beside); };
  for (int tries = 0; tries < 12; ++tries) { // the rest of them in the next steps
    const double a = rng_.Range(0, 2 * kPi), r = smiler ? rng_.Range(8, 22) : rng_.Range(16, 46);
    P2 q = who.at + P2{std::cos(a), std::sin(a)} * r;
    if (q.x < low.x + 1 || q.z < low.z + 1 || q.x > high.x - 1 || q.z > high.z - 1) continue;
    if (k == Kind::Moth) { // under a lamp, if not under one that has its own
      double over = 0;
      if (!field_.Lamp(q, 6, q, over) || Apart(q, who.at) < 10) continue;
      int there = 0;
      for (const Beast& b : beasts_) there += b.kind == k && Apart(b.at, q) < 3;
      if (there > 2) continue;
      q = q + P2{rng_.Range(-.4, .4), rng_.Range(-.4, .4)};
      if (!field_.Fits(q, RadiusOf(k)) || seen(q)) continue;
      at = q;
      return true;
    }
    if (!field_.Fits(q, RadiusOf(k)) || !WaysOf(k).Snap(q, q)) continue;
    if (k == Kind::Drowner && (!field_.Wet(q) || !field_.Fits(q, 1.0))) continue;
    const bool sight = seen(q);
    if (smiler ? field_.Light(q) > kDark || (sight && r < 11) : sight) continue;
    bool near = false;
    for (const Beast& b : beasts_) near = near || Apart(b.at, q) < 5;
    if (near) continue;
    ++routes_;
    if (WaysOf(k).Find(q, who.at, smiler ? 45 : 90).empty()) return false; // the other side of a wall without a way round
    at = q;
    return true;
  }
  return false;
}

void Pack::Populate(const Watcher& who) {
  if (closed || !herd_.Any()) return;
  int have[kKinds] = {};
  for (const Beast& b : beasts_) ++have[static_cast<int>(b.kind)];
  // people of a kind come one by one; what hunts, after some quiet
  if (t_ >= nextCalm_) {
    nextCalm_ = t_ + .2;
    for (Kind k : {Kind::Faceling, Kind::Stealer, Kind::Drowner, Kind::Moth}) {
      P2 at;
      if (have[static_cast<int>(k)] < herd_.most[static_cast<int>(k)] && PlaceFor(k, who, at)) { Put(k, at, rng_.Range(-kPi, kPi)); nextCalm_ = t_ + rng_.Range(5, 11); return; }
    }
  }
  if (t_ >= nextDanger_) {
    nextDanger_ = t_ + .2;
    for (const Beast& b : beasts_) if (b.mood == Mood::Chase || b.mood == Mood::Shed) return; // one at a time
    constexpr Kind kinds[] = {Kind::Hound, Kind::Smiler, Kind::Wretch, Kind::Duller, Kind::Partygoer, Kind::Clump};
    const int first = rng_.Int(6);
    for (int n = 0; n < 6; ++n) {
      const Kind k = kinds[(first + n) % 6];
      P2 at;
      if (have[static_cast<int>(k)] < herd_.most[static_cast<int>(k)] && PlaceFor(k, who, at)) {
        Put(k, at, plan::YawOf(plan::Unit(who.at - at)));
        nextDanger_ = t_ + rng_.Range(herd_.rest0, herd_.rest1);
        return;
      }
    }
  }
}

bool Pack::Go(Beast& b, P2 to, double speed, double near) {
  if (Apart(b.at, to) < near) { b.path.clear(); return true; } // what is left of the way is not needed: the next one can be looked for
  const double again = speed > 1.8 ? .35 : 2.5;
  const bool moved = Apart(b.goal, to) > (speed > 1.8 ? .5 : .2);
  const Ways& ways = WaysOf(b.kind);
  // one way a step at most: the others keep to theirs a little longer
  if (routes_ < 1 && (b.path.empty() || moved || t_ - b.asked > 6) && t_ - b.asked > again) {
    ++routes_;
    b.asked = t_;
    b.goal = to;
    b.path = ways.Find(b.at, to, 110);
    ways.Ease(b.at, b.path);
  }
  Passed(b);
  if (b.path.empty()) return false;
  b.want.go = true;
  b.want.speed = speed;
  b.want.ends = b.mood != Mood::Chase;
  b.want.near = near;
  return false;
}

bool Pack::SomewhereNear(Beast& b, double from, double to, P2& at) {
  if (routes_ >= 1) return false;
  for (int tries = 0; tries < 12; ++tries) {
    const double a = rng_.Range(0, 2 * kPi), r = rng_.Range(from, to);
    P2 q = b.at + P2{std::cos(a), std::sin(a)} * r;
    if (!field_.Fits(q, RadiusOf(b.kind) + .15) || !WaysOf(b.kind).Snap(q, q)) continue;
    ++routes_;
    std::vector<P2> way = WaysOf(b.kind).Find(b.at, q, r * 2.6 + 4);
    if (way.empty()) return false;
    WaysOf(b.kind).Ease(b.at, way);
    // the way is kept: there may be no other to be had in this step
    b.path = std::move(way);
    b.goal = q;
    b.asked = t_;
    at = q;
    return true;
  }
  return false;
}

void Pack::Away(Beast& b, const Watcher& who, double speed) {
  if (b.path.empty() && t_ - b.asked > .7) {
    // of a few places, the one the player is furthest from
    double best = -1;
    P2 to = b.at;
    for (int k = 0; k < 5; ++k) { P2 q; if (SomewhereNear(b, 8, 26, q) && Apart(q, who.at) + (field_.Sees(q, who.at) ? 0 : 12) > best) { best = Apart(q, who.at) + (field_.Sees(q, who.at) ? 0 : 12); to = q; } }
    if (best >= 0) b.last = to;
  }
  Go(b, b.last, speed);
}

void Pack::Seize(Beast& b, const Watcher& who, double reach) {
  if (caught_ >= 0 || Apart(b.at, who.at) > reach || !field_.Sees(b.at, who.at)) return;
  caught_ = b.id;
  caughtBy_ = b.kind;
}

// ------------------------------------------------------------------ a smiler

void Pack::Smile(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at);
  const bool sight = field_.Sees(b.at, who.at), eyes = sight && LooksAt(who, b.at, .55);
  const double toward = plan::YawOf(plan::Unit(who.at - b.at));
  b.seen = b.seen || (eyes && b.shown > .4 && off < 24);
  switch (b.mood) {
    case Mood::Roam: // nothing is to be seen of it
      Halt(b);
      b.shown = Toward(b.shown, 0, dt);
      if (sight && off < 17) { To(b, Mood::Watch); b.sawAt = 0; Say(Sound::Grin, b, .55, 1.6); }
      else if (b.since > 100) b.lost = 1e9;
      break;
    case Mood::Watch: {
      Turn(b, toward, 3);
      b.shown = Toward(b.shown, sight ? 1 : .0, dt / (sight ? 1.6 : 2.5));
      b.lost = sight ? 0 : b.lost + dt;
      if (b.shown < .5) { Halt(b); if (b.lost > 6) To(b, Mood::Leave); break; }
      // looked at, it stays where it is; behind one's back it comes closer, as long as it is dark
      const bool back = !LooksAt(who, b.at, 1.35);
      b.turned = back ? b.turned + dt : std::max(0.0, b.turned - 2 * dt);
      if (!eyes && off > 3 && field_.Light(b.at + plan::Facing(b.yaw) * .5) < kBright) Go(b, who.at, .55, 3);
      else Halt(b);
      const bool loud = who.speed > 2.2 && off < 14, close = off < 2.4, fled = b.turned > 1.1 && who.speed > 1.1 && off < 9;
      if (sight && b.since > 1.2 && (loud || close || fled)) { To(b, Mood::Chase); b.lost = 0; b.last = who.at; Say(Sound::Shriek, b, 1, 1.6); break; }
      if (off > 17 || b.lost > 6) To(b, Mood::Leave);
      break;
    }
    case Mood::Chase: {
      b.shown = Toward(b.shown, 1, 2 * dt);
      if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt;
      // it does not come out into the light
      if (field_.Light(b.at + plan::Facing(b.yaw) * .7) > kBright) { b.speed = 0; Turn(b, toward, 5); b.pause += dt; if (b.pause > 2.2) To(b, Mood::Leave); }
      else { b.pause = std::max(0.0, b.pause - dt); if (Go(b, b.lost > 1.2 ? b.last : who.at, kSmilerChase, .5) && !sight) b.lost += 3 * dt; }
      if (b.lost > 4.5 || b.since > 40) To(b, Mood::Leave);
      Seize(b, who);
      break;
    }
    default: // it goes out like a lamp
      Halt(b);
      Turn(b, toward, 2);
      b.shown = Toward(b.shown, 0, dt / 1.8);
      if (b.shown <= 0) b.lost = 1e9;
      break;
  }
}

// ------------------------------------------------------------------ a hound

void Pack::Hunt(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at), stared = sight && off < 17 && LooksAt(who, b.at, kEyeContact);
  const bool front = std::abs(AngleTo(b.yaw, toward)) < 1.9;
  const bool heard = off < (who.speed > 2.2 ? 17 : who.stooped ? 2.5 : who.speed > .3 ? 7 : 1.5);
  if (b.mood == Mood::Come || b.mood == Mood::Chase || b.mood == Mood::Cower) { if (sight) { b.last = who.at; b.lost = 0; } else b.lost += dt; }
  b.low = Toward(b.low, b.mood == Mood::Cower ? 1 : 0, 3 * dt);
  switch (b.mood) {
    case Mood::Roam: {
      if (t_ > b.voice && off < 30) { b.voice = t_ + rng_.Range(5, 11); Say(Sound::Growl, b, .8, .6); }
      if ((sight && front && off < 22) || (heard && (sight || who.speed > 2.2))) {
        b.last = who.at;
        Say(Sound::Bark, b, .9, .7);
        To(b, who.speed > 2.2 && sight ? Mood::Chase : Mood::Come);
        break;
      }
      if (b.pause > 0) { b.pause -= dt; Halt(b); Glance(b, .8, dt); break; }
      if (b.path.empty()) {
        // it has got wind of the player, more or less
        P2 q;
        if (t_ - b.asked > 1 && SomewhereNear(b, 4, 14, q)) {
          if (Apart(q, who.at) >= off + 3) { b.path.clear(); Halt(b); Glance(b, .8, dt); break; } // that way it smells of nobody
          b.last = q;
        }
        else if (t_ - b.asked <= 1) { Halt(b); break; }
      }
      if (Go(b, b.last, 1.25)) { b.pause = rng_.Range(.8, 3.5); b.last = b.at; }
      if (b.since > 150) To(b, Mood::Leave);
      break;
    }
    case Mood::Come: // quick, but it still minds being looked at
      if (stared && b.nerve > 0) { To(b, Mood::Cower); Say(Sound::Growl, b, 1, .6); break; }
      if (sight && (b.nerve <= 0 || who.speed > 2.2 || off < 4)) { To(b, Mood::Chase); Say(Sound::Bark, b, 1, .7); break; }
      Go(b, b.last, kHoundCome, .5);
      if (b.lost > 2.5) To(b, Mood::Search);
      break;
    case Mood::Cower: {
      Turn(b, toward, 4);
      if (stared) b.nerve -= dt;
      if (off < 2.2) b.nerve = 0;
      // looked at from close by it backs away, as far as there is room
      const P2 back = b.at - plan::Facing(b.yaw) * (.5 * dt);
      if (stared && off < 6 && field_.Fits(back, RadiusOf(b.kind))) { b.at = back; b.way -= .5 * dt; }
      b.speed = 0;
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(1.6, 2.6); Say(Sound::Growl, b, 1, .5); }
      if (b.nerve <= 0 || (sight && who.speed > 2.2)) { To(b, Mood::Chase); Say(Sound::Bark, b, 1, .7); }
      else if (sight && !stared && b.since > .9) To(b, Mood::Come);
      else if (b.lost > 2.2) To(b, Mood::Search);
      break;
    }
    case Mood::Chase:
      Go(b, b.lost > 1.4 ? b.last : who.at, kHoundChase * Breath(b.since), .5);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(.9, 1.8); Say(rng_.Chance(.35) ? Sound::Bark : Sound::Pant, b, .9, .6); }
      Seize(b, who);
      if (b.lost > 3.2 || b.since > 32) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (sight && off < 15 && front) { b.last = who.at; To(b, b.nerve <= 0 ? Mood::Chase : Mood::Come); break; }
      if (Go(b, b.last, 1.9)) Glance(b, 1.0, dt);
      if (b.since > 9) { To(b, Mood::Leave); }
      break;
    default:
      Away(b, who, 1.9);
      break;
  }
  if (b.mood != Mood::Roam && b.mood != Mood::Search) LookAt(b, who, sight, .8, 4, dt);
  else if (b.speed > .3) LookAt(b, who, false, .8, 2, dt);
}

// ------------------------------------------------------------------ a skin-stealer

void Pack::Steal(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at);
  if (sight) { b.lost = 0; if (b.mood == Mood::Come || b.mood == Mood::Chase) b.last = who.at; } else b.lost += dt;
  const bool facing = std::abs(AngleTo(b.yaw, toward)) < 1.3;
  if (b.mood != Mood::Search || b.speed > .3) LookAt(b, who, sight && off < 9 && facing, 1.1, b.mood == Mood::Chase ? 5 : 1.3, dt);
  b.reach = Toward(b.reach, b.mood == Mood::Chase && off < 2.4 ? 1 : 0, 3 * dt);
  switch (b.mood) {
    case Mood::Roam: {
      b.hunger += dt / 210;
      // words it has heard somewhere, in no order
      if (t_ > b.voice && off < 26) { b.voice = t_ + rng_.Range(8, 22); Say(Sound::Mumble, b, .6, 1.6); }
      b.crowded = sight && off < 1.7 ? b.crowded + dt : std::max(0.0, b.crowded - dt);
      if (b.crowded > 1.6) { To(b, Mood::Shed); Say(Sound::Rip, b, 1, 1.4); break; }
      if (b.hunger >= 1 && off < 45) {
        bool busy = false; // only one hunts at a time
        for (const Beast& o : beasts_) busy = busy || (o.id != b.id && (o.mood == Mood::Chase || o.mood == Mood::Come || o.mood == Mood::Shed));
        if (!busy) { b.last = who.at; To(b, Mood::Come); break; }
      }
      if (b.pause > 0) { b.pause -= dt; Halt(b); break; }
      if (b.path.empty()) { P2 q; if (t_ - b.asked > 1 && SomewhereNear(b, 5, 18, q)) b.last = q; else if (t_ - b.asked <= 1) { Halt(b); break; } }
      if (Go(b, b.last, PaceOf(b))) { b.pause = rng_.Range(2, 9); b.last = b.at; }
      break;
    }
    case Mood::Come: // still in its skin, straight up to the player, a little too quickly
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(4, 8); Say(Sound::Mumble, b, .8, 1.6); }
      Go(b, sight || b.since < 8 || off < 12 ? who.at : b.last, 1.75, 1);
      if (sight && (off < 5.5 || (off < 14 && who.speed > 2.2))) { To(b, Mood::Shed); Say(Sound::Rip, b, 1, 1.4); }
      else if (b.since > 60 && !sight) { b.hunger = .5; To(b, Mood::Roam); b.last = b.at; }
      break;
    case Mood::Shed: // it stands still for as long as that takes
      Halt(b);
      if (b.bare < kOpens) { Turn(b, toward, 2.5); b.shed = b.at; b.shedYaw = b.yaw; b.shedHigh = b.height; }
      b.bare = std::min(1.0, b.bare + dt / kShedding);
      if (b.bare >= 1) { b.last = who.at; b.lost = 0; To(b, Mood::Chase); Say(Sound::Shriek, b, 1, 1.8); }
      break;
    case Mood::Chase:
      Go(b, b.lost > 1.4 ? b.last : who.at, kStealerChase * Breath(b.since), .5);
      if (t_ > b.voice) { b.voice = t_ + rng_.Range(2, 4); Say(Sound::Pant, b, .7, 1.7); }
      Seize(b, who);
      if (b.lost > 4 || b.since > 32) To(b, Mood::Search);
      break;
    case Mood::Search:
      if (sight && off < 16 && facing) { b.last = who.at; To(b, Mood::Chase); break; }
      if (Go(b, b.last, 1.7)) Glance(b, 1.1, dt);
      if (b.since > 11) To(b, Mood::Leave);
      break;
    default:
      Away(b, who, 1.7);
      break;
  }
}

// ------------------------------------------------------------------ a faceling

void Pack::Pretend(Beast& b, const Watcher& who, double dt) {
  const double off = Apart(b.at, who.at), toward = plan::YawOf(plan::Unit(who.at - b.at));
  const bool sight = field_.Sees(b.at, who.at);
  const double at = AngleTo(b.yaw, toward);
  // it has no eyes, and turns its face to one all the same
  const bool minds = sight && off < 6.5 && std::abs(at) < 2.2;
  if (!minds && b.wrist > .2) LookTo(b, .10, .52, 2, dt);
  else if (!minds && b.mood == Mood::Roam && b.doing == 3 && b.pause > 1 && b.stands > .5) Glance(b, .75, dt);
  else LookAt(b, who, minds, 1.25, b.mood == Mood::Chase ? 5 : 1.4, dt);
  b.reach = Toward(b.reach, b.mood == Mood::Chase && off < 2.6 ? 1 : 0, 3.5 * dt);
  b.wave = Toward(b.wave, 0, dt * .6);
  if (b.mood == Mood::Chase) {
    b.temper = Toward(b.temper, 0, dt / 14);
    b.lost = sight ? 0 : b.lost + dt;
    if (sight) b.last = who.at;
    b.pause = std::max(0.0, b.pause - dt);
    if (b.pause > 0) { Halt(b); Turn(b, toward, 6); }
    else Go(b, sight ? who.at : b.last, kFacelingAngry, .7);
    if (sight && off < 1.0 && b.pause <= 0) {
      // it has little strength: a push; three of them, soon after one another, are too many
      b.pause = 1.15;
      push_ = plan::Unit(who.at - b.at);
      b.hits += 1;
      Say(Sound::Thump, b, .9, 1.2);
      double all = 0;
      for (const Beast& o : beasts_) if (o.kind == b.kind) all += o.hits;
      if (all >= 3 && caught_ < 0) { caught_ = b.id; caughtBy_ = b.kind; }
    }
    if (b.temper <= 0 || b.lost > 3.5) { b.temper = 0; b.hits = 0; b.last = b.at; b.pause = 2; To(b, Mood::Roam); }
    return;
  }
  // stood close to it wears its patience; being run into ends it
  const bool pushed = sight && off < .95 && who.speed > 2.2;
  b.crowded = sight && off < 1.15 ? b.crowded + dt : std::max(0.0, b.crowded - .5 * dt);
  b.temper = Clamp(b.crowded / 3.2, 0, .95);
  if (pushed || b.crowded > 3.2) {
    for (Beast& o : beasts_) if (o.kind == Kind::Faceling && o.mood != Mood::Chase && (o.id == b.id || (Apart(o.at, b.at) < 11 && field_.Sees(o.at, b.at)))) { // they stand up for each other
      o.temper = 1;
      o.hits = 0;
      o.crowded = 0;
      o.last = who.at;
      o.pause = o.id == b.id ? .5 : rng_.Range(.6, 1.6);
      To(o, Mood::Chase);
    }
    Say(Sound::Steps, b, .8, .1);
    return;
  }
  if (b.pause > 0) {
    b.pause -= dt;
    Halt(b);
    if (b.crowded > .8) Turn(b, toward, 1.5);
    // it knows somebody over there
    if (b.wave <= 0 && b.doing == 1) for (const Beast& o : beasts_) if (o.id != b.id && o.kind == Kind::Faceling && Apart(o.at, b.at) < 12 && field_.Sees(o.at, b.at)) {
      Turn(b, plan::YawOf(plan::Unit(o.at - b.at)), 2.5);
      if (std::abs(AngleTo(b.yaw, plan::YawOf(plan::Unit(o.at - b.at)))) < .3) { b.wave = 1.6; b.doing = 0; }
      break;
    }
    return;
  }
  if (b.path.empty()) { P2 q; if (t_ - b.asked > 1 && SomewhereNear(b, 4, 20, q)) b.last = q; else if (t_ - b.asked <= 1) { Halt(b); return; } }
  if (off < 1.0 && sight && std::abs(at) < .8) { Halt(b); return; } // it waits for one to step aside
  if (Go(b, b.last, PaceOf(b))) { b.pause = rng_.Range(3, 14); b.doing = rng_.Int(4); b.last = b.at; }
}

// ------------------------------------------------------------------ all of them

void Pack::Step(const Watcher& who, double dt) {
  heard_.clear();
  caught_ = -1;
  push_ = {};
  routes_ = 0;
  dt = std::min(dt, .1);
  t_ += dt;
  Populate(who);
  for (size_t k = 0; k < beasts_.size(); ++k) {
    Beast& b = beasts_[k];
    b.since += dt;
    b.want = {};
    switch (b.kind) {
      case Kind::Smiler: Smile(b, who, dt); break;
      case Kind::Hound: Hunt(b, who, dt); break;
      case Kind::Stealer: Steal(b, who, dt); break;
      case Kind::Wretch: Shamble(b, who, dt); break;
      case Kind::Duller: Hide(b, who, dt); break;
      case Kind::Partygoer: Greet(b, who, dt); break;
      case Kind::Drowner: Lurk(b, who, dt); break;
      case Kind::Clump: Scuttle(b, who, dt); break;
      case Kind::Moth: Flutter(b, who, dt); break;
      default: Pretend(b, who, dt); break;
    }
    if (b.kind == Kind::Moth || dt <= 0) continue;
    Soon soon;
    Advance(b, soon, dt);
    // it stands before the player, not in them
    if (const double off = Apart(b.at, who.at); off < kOneself && off > 1e-6 && field_.Sees(b.at, who.at)) {
      const P2 back = b.at + (b.at - who.at) * (std::min(kOneself - off, 5 * dt) / off);
      if (field_.Fits(back, RadiusOf(b.kind) - .06)) b.at = back;
    }
    // whoever has come up against them does not go on running where it is
    if (const P2 to = who.at - b.at; plan::Length(to) < kOneself + .06 && plan::Dot(plan::Unit(to), plan::Facing(b.yaw)) > .5) b.speed = Toward(b.speed, 0, 15 * dt);
    // and its legs know beforehand that it will stop there
    for (P2& s : soon.at) {
      const P2 way = s - b.at, to = who.at - b.at;
      const double far = plan::Length(way), along = far > 1e-6 ? plan::Dot(to, way) / far : 0, by2 = plan::Dot(to, to) - along * along;
      if (along <= 0 || by2 >= kOneself * kOneself) continue;
      const double till = std::max(0.0, along - std::sqrt(kOneself * kOneself - by2));
      if (till < far) s = b.at + way * (till / far);
    }
    b.height = Toward(b.height, field_.Floor(b.at), 1.7 * dt);
    if (b.kind == Kind::Smiler) { b.gait += b.speed * dt / (.50 + .21 * Clamp(b.speed - .8, 0, 2)); continue; } // m a step
    Carry(b, soon, dt);
    // a foot, or a claw, comes down
    if (b.steps > 0 && Apart(b.at, who.at) < 24)
      Say(b.kind == Kind::Hound ? Sound::Claws : b.kind == Kind::Clump ? Sound::Skitter : field_.Wet(b.at) ? Sound::Splash : Sound::Steps, b, Clamp(.18 + b.speed * .2, 0, 1), .05);
  }
  beasts_.erase(std::remove_if(beasts_.begin(), beasts_.end(), [&](const Beast& b) {
    if (b.kind == Kind::Smiler) return b.lost > 1e8 || Apart(b.at, who.at) > kForget;
    const double off = Apart(b.at, who.at);
    if (off < 9 || field_.Sees(b.at, who.at)) return false;
    if (b.kind == Kind::Stealer && b.bare >= kOpens && (Apart(b.shed, who.at) < 9 || field_.Sees(b.shed, who.at))) return false; // nor does its skin go before one's eyes
    return off > kForget || (b.mood == Mood::Leave && b.since > 3);
  }), beasts_.end());
  for (const Beast& b : beasts_) if (b.mood == Mood::Chase && b.kind != Kind::Faceling) nextDanger_ = std::max(nextDanger_, t_ + herd_.rest0);
}

} // namespace beast
} // namespace yr
