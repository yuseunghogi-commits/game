// How the creatures move: feet that stand still while they stand, nothing that jolts, nobody who walks on the spot, hands
// outside of the clothes, a skin that lies where it fell; and that what the core works out about a body is true of it.
#include "BeastPlaces.h"
#include "PlanChecks.h"

#include "Mesh/YRBeastMesh.h"

#include <array>
#include <map>
#include <tuple>

using namespace yr;
using namespace yr::mesh;
using beast::Beast;
using beast::Kind;
using beast::Mood;
using beast::Pack;
using beast::Watcher;
using plan::P2;

namespace {
constexpr double kFps = 60;
const char* kNames[] = {"smiler", "hound", "skin-stealer", "faceling", "wretch", "duller", "partygoer", "drowner", "clump", "moth"};
const char* Name(Kind k) { return kNames[static_cast<int>(k)]; }

/** A body, roughly: enough for how it moves. */
const Body& Rough(Kind kind, uint32_t look, bool bare = false, double detail = 4) {
  static std::map<std::tuple<int, uint32_t, bool, double>, Body> made;
  const auto key = std::make_tuple(static_cast<int>(kind), look, bare, detail);
  auto it = made.find(key);
  if (it == made.end()) it = made.emplace(key, BuildBody(kind, look, bare, detail)).first;
  return it->second;
}
double Turning(const Turned& a, const Turned& b) {
  const double tr = Dot(a.x, b.x) + Dot(a.y, b.y) + Dot(a.z, b.z);
  return std::acos(std::max(-1.0, std::min(1.0, (tr - 1) / 2)));
}
double At(std::vector<double>& all, double part) {
  if (all.empty()) return 0;
  std::sort(all.begin(), all.end());
  return all[std::min(all.size() - 1, static_cast<size_t>(part * static_cast<double>(all.size())))];
}

/** Watches one creature from frame to frame: how its joints turn, and what the soles of its feet do on the floor. */
struct Ruler {
  std::vector<double> slid;      // m one went over the floor from being set down to being lifted, for each time
  std::vector<double> jolts;     // rad/s by which the turning of a joint changes from one frame to the next
  double deepest = 9, hover = 0; // m: the lowest point of a sole; the most a foot that stands is off the floor
  double worst = 0, when = 0;    // the hardest jolt, and at which moment
  int which = 0;                 // and in which joint
  long frames = 0;

  void See(const Body& body, const Beast& b, double t) {
    if (&body != of) Take(body, beast::LimbsOf(b.kind));
    const Limbs now = PoseOf(body, b, t);
    const double c = std::cos(b.yaw), s = std::sin(b.yaw);
    for (size_t i = 0; i < soles.size(); ++i) {
      double low = 9;
      fast.clear();
      for (Point& p : soles[i]) {
        V3 q{};
        for (size_t k = 0; k < 4; ++k) if (p.pull.share[k] > 0) { const size_t j = p.pull.joint[k]; q = q + (now.at[j] + now.turn[j] * (p.rest - body.bones.at[j])) * p.pull.share[k]; }
        const V3 at{b.at.x + q.x * c + q.z * s, q.y, b.at.z + q.z * c - q.x * s};
        if (p.known && at.y < kOn && p.was.y < kOn) fast.push_back(std::hypot(at.x - p.was.x, at.z - p.was.z));
        p.was = at;
        p.known = true;
        low = std::min(low, at.y);
      }
      if (fast.size() > 2) { slides[i] += std::max(0.0, At(fast, .5)); on[i] = true; }
      else if (on[i]) { slid.push_back(slides[i]); slides[i] = 0; on[i] = false; }
      deepest = std::min(deepest, low);
      const bool feels = b.kind == Kind::Clump && b.speed < .5; // now and then a limb feels about
      if (b.soles[i].down && b.soles[i].stood > .15 && b.low <= 0 && !feels) hover = std::max(hover, low);
    }
    for (size_t j = 0; j < kJoints; ++j) {
      if (j == kHang) continue; // hair
      const double goes = same ? Turning(last.turn[j], now.turn[j]) * kFps : 0, jolt = std::abs(goes - went[j]);
      if (same > 1) { jolts.push_back(jolt); if (jolt > worst) { worst = jolt; when = t; which = static_cast<int>(j); } }
      went[j] = goes;
    }
    last = now;
    ++frames;
    ++same;
  }
  double Slides() { double sum = 0; for (double v : slid) sum += v; return slid.empty() ? 9 : sum / static_cast<double>(slid.size()); }
  double Usual() { return At(jolts, .995); }

private:
  static constexpr double kOn = .008; // m: that near the floor it is on it
  struct Point { V3 rest; Hide::Pull pull; V3 was{}; bool known = false; };
  const Body* of = nullptr;
  std::vector<std::vector<Point>> soles;
  std::array<double, 6> slides{};
  std::array<bool, 6> on{};
  std::array<double, kJoints> went{};
  std::vector<double> fast;
  Limbs last;
  long same = 0; // frames of this body: who climbs out of a skin does not go on where the skin was
  void Take(const Body& body, int limbs) {
    of = &body;
    same = 0;
    soles.assign(static_cast<size_t>(limbs), {});
    static const int two[2] = {kFootL, kFootR}, four[4] = {kHandL, kHandR, kFootL, kFootR}, six[6] = {kHandR, kHandL, kFootL, kFootR, kNeck, kHang};
    for (size_t i = 0; i < soles.size(); ++i) {
      const int j = limbs == 2 ? two[i] : limbs == 4 ? four[i] : six[i], more = j == kFootL ? kToeL : j == kFootR ? kToeR : limbs == 4 ? j + 1 : j;
      for (const Hide& h : body.hides) for (size_t v = 0; v < h.rest.Verts(); ++v) {
        const Hide::Pull& q = h.pulls[v];
        float mine = 0;
        for (int k = 0; k < 4; ++k) mine += q.joint[k] == j || q.joint[k] == more ? q.share[k] : 0;
        if (mine > .6f && h.rest.pos[v * 3 + 1] < .05f) soles[i].push_back({V3{h.rest.pos[v * 3], h.rest.pos[v * 3 + 1], h.rest.pos[v * 3 + 2]}, q});
      }
    }
  }
};
const char* kJointNames[] = {"pelvis", "spine", "chest", "neck", "head", "jaw", "left arm", "left forearm", "left hand", "left fingers", "right arm", "right forearm", "right hand", "right fingers", "left thigh", "left shin", "left foot", "right thigh", "right shin", "right foot", "hair", "left toes", "right toes"};
} // namespace

TEST(recordings_are_whole) {
  using namespace yr::motion;
  const int all = Moments();
  CHECK(all > 600 * kRate && Stretches() > 60, "%d moments in %d pieces", all, Stretches());
  int bad = 0, covered = 0;
  double most = 0, least[3] = {}, far[3] = {};
  std::vector<int> pieces(static_cast<size_t>(kReels), 0);
  for (int k = 0; k < Stretches(); ++k) {
    const Stretch& s = StretchOf(k);
    CHECK(s.first == covered && s.count > 20, "piece %d begins at %d instead of %d, and has %d moments", k, s.first, covered, s.count);
    covered = s.first + s.count;
    ++pieces[static_cast<size_t>(s.reel)];
    Frame was;
    for (int i = 0; i < s.count; ++i) {
      const Frame now = At(s.first + i, 0, s.both && k % 2 == 1);
      for (int j = 0; j < kBones; ++j) {
        const Quat& q = now.turn[static_cast<size_t>(j)];
        bad += !std::isfinite(q.w + q.x + q.y + q.z) || std::abs(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z - 1) > .01;
        if (i) { const Spin d = SpinOf(q * Back(was.turn[static_cast<size_t>(j)])); most = std::max(most, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) * kRate); }
      }
      for (size_t a = 0; a < 3; ++a) { least[a] = std::min(least[a], now.shift[a]); far[a] = std::max(far[a], now.shift[a]); }
      bad += !(std::abs(now.shift[0]) < .65 && std::abs(now.shift[1]) < .45 && std::abs(now.shift[2]) < .25);
      was = now;
    }
  }
  std::printf("    hips from %.2f to %.2f sideways, %.2f to %.2f up, %.2f to %.2f on\n", least[0], far[0], least[1], far[1], least[2], far[2]);
  int missing = 0;
  for (int n : pieces) missing += n == 0;
  std::printf("    %d s of recordings in %d pieces; the fastest a bone turns in them is %.0f rad/s\n", all / kRate, Stretches(), most);
  CHECK(covered == all && missing == 0 && bad == 0, "%d of %d, %d kinds without any, %d broken", covered, all, missing, bad);
  CHECK(most < 32, "a bone turns at %.0f rad/s", most);
}

TEST(what_the_core_says_about_a_body_is_true) {
  for (Kind kind : {Kind::Hound, Kind::Stealer, Kind::Faceling, Kind::Wretch, Kind::Duller, Kind::Partygoer, Kind::Drowner, Kind::Clump}) for (uint32_t look : {1u, 2u, 5u, 8u}) for (bool bare : {false, true}) {
    if (bare && kind != Kind::Stealer) continue;
    const Body& body = Rough(kind, look, bare);
    if (beast::OnTwoFeet(kind)) {
      Beast b;
      b.kind = kind; b.look = look; b.bare = bare;
      const double leg = body.bones.at[kThighL].y - body.bones.at[kFootL].y;
      CHECK(std::abs(beast::LegOf(b) - leg) < .012 * leg, "%s %u: its legs are %.3f m and not %.3f", Name(kind), look, leg, beast::LegOf(b));
      if (!bare) CHECK(std::abs(beast::TallOf(kind, look) - body.bones.tall) < 1e-6, "%s %u is %.3f m tall and not %.3f", Name(kind), look, body.bones.tall, beast::TallOf(kind, look));
    } else {
      static const int four[4] = {kFingerL, kFingerR, kToeL, kToeR}, six[6] = {kHandR, kHandL, kFootL, kFootR, kNeck, kHang}; // knuckles, and the balls of its feet
      for (int i = 0; i < beast::LimbsOf(kind); ++i) {
        const V3 at = body.bones.at[static_cast<size_t>(kind == Kind::Hound ? four[i] : six[i])];
        const P2 says = beast::StandOf(kind, look, i);
        CHECK(std::hypot(at.x - says.x, at.z - says.z) < .03, "%s %u, limb %d: it is at %.2f %.2f and not at %.2f %.2f", Name(kind), look, i, at.x, at.z, says.x, says.z);
      }
    }
  }
  // hands go into pockets only where there are some, and that is where nothing is worn over them
  int pockets = 0;
  for (uint32_t look = 0; look < 400; ++look) {
    Beast b;
    b.kind = Kind::Faceling; b.look = look;
    if (!(beast::CastOf(b) & motion::Only(motion::Reel::kHandsInPocketsStand))) continue;
    Rng r(Hash(look, beast::kDressing));
    const int wear = beast::DressOf(r).wear;
    ++pockets;
    CHECK(wear == 0 || wear == 4, "faceling %u has its hands in the pockets of a %s", look, wear == 3 ? "skirt" : "coat");
  }
  CHECK(pockets > 5, "%d of 400 have their hands in their pockets", pockets);
}

TEST(feet_stay_where_they_are_set_down) {
  struct Go { Kind kind; uint32_t look; bool bare; double speed; Mood mood; };
  const std::vector<Go> all = {{Kind::Faceling, 8, false, beast::kFacelingWalk, Mood::Roam}, {Kind::Faceling, 5, false, .8, Mood::Roam}, {Kind::Faceling, 8, false, beast::kFacelingAngry, Mood::Chase}, {Kind::Stealer, 3, false, beast::kStealerWalk, Mood::Roam},
                               {Kind::Stealer, 5, true, beast::kStealerChase, Mood::Chase}, {Kind::Hound, 1, false, 1.1, Mood::Roam}, {Kind::Hound, 1, false, beast::kHoundCome, Mood::Come}, {Kind::Hound, 1, false, beast::kHoundChase, Mood::Chase},
                               {Kind::Wretch, 1, false, beast::kWretchWalk, Mood::Roam}, {Kind::Wretch, 1, false, beast::kWretchChase, Mood::Chase}, {Kind::Duller, 1, false, beast::kDullerWalk, Mood::Roam}, {Kind::Duller, 1, false, beast::kDullerFlee, Mood::Leave},
                               {Kind::Partygoer, 1, false, beast::kPartyWalk, Mood::Roam}, {Kind::Partygoer, 1, false, beast::kPartyChase, Mood::Chase}, {Kind::Drowner, 1, false, beast::kDrownerDry, Mood::Chase}, {Kind::Drowner, 1, false, beast::kDrownerWet, Mood::Chase},
                               {Kind::Clump, 1, false, beast::kClumpWalk, Mood::Roam}, {Kind::Clump, 1, false, beast::kClumpChase, Mood::Chase}};
  for (const Go& g : all) {
    const Body& body = Rough(g.kind, g.look, g.bare);
    Beast b;
    b.id = 3; b.kind = g.kind; b.look = g.look; b.bare = g.bare; b.mood = g.mood; b.since = 5;
    Ruler r;
    int walking = 0, late = 0;
    // it stands, gets going, goes in bends to either side, stops and stands
    for (int i = 0; i < 12 * static_cast<int>(kFps); ++i) {
      const double t = i / kFps, to = t > .5 && t < 9.5 ? g.speed : 0;
      b.speed = b.speed < to ? std::min(to, b.speed + 2.6 / kFps) : std::max(to, b.speed - 3.4 / kFps);
      b.turning = b.speed > .3 ? .9 * std::sin(t * 1.3) : 0;
      for (int h = 0; h < 2; ++h) { beast::Along(b, .5 / kFps); (t > 2 && t < 9 ? walking : t > 11 ? late : h) += t > 2 && (t < 9 || t > 11) ? b.steps : 0; }
      r.See(body, b, t);
    }
    const double slides = r.Slides(), most = At(r.slid, 1), jolt = r.Usual();
    std::printf("    %-12s at %.2f m/s: a foot slides %.3f m a step, %.3f at most; %2d steps in 7 s, %d while it stands; turns change by %.0f rad/s a frame at most (%s, %.1f s), usually under %.0f; off the floor by %.3f, under it by %.3f\n", Name(g.kind), g.speed, slides, most, walking, late, r.worst, kJointNames[r.which], r.when, jolt, r.hover, -r.deepest);
    CHECK(slides < (g.kind == Kind::Wretch ? .03 : .02) && most < .08, "a foot slides %.3f m a step, %.3f at most", slides, most); // a wretch drags them a little
    CHECK(jolt < 22 && r.worst < 60, "a joint jolts by %.0f rad/s from one frame to the next, %.0f at most", jolt, r.worst);
    CHECK(r.hover < .02 && r.deepest > -.045, "a foot that stands is %.3f off the floor, one %.3f under it", r.hover, -r.deepest);
    CHECK(walking >= 5 * beast::LimbsOf(g.kind) / 2 && walking < 7 * 9 * beast::LimbsOf(g.kind) / 2 && late <= beast::LimbsOf(g.kind), "%d steps while it walks and %d while it stands", walking, late);
  }
}

namespace {
/** A creature and the player in the hall. The player's part is played by `Plays`, once a frame. */
template <class Fn> Beast Scene(Ruler& r, Kind kind, uint32_t look, P2 at, double yaw, Watcher who, double secs, Fn plays, bool lamp = false, int* walks = nullptr) {
  Hall hall;
  hall.lamp = lamp;
  Pack pack(hall, {}, 5);
  pack.closed = true;
  pack.Put(kind, at, yaw, look);
  const bool sheds = kind == Kind::Stealer;
  const Body &body = Rough(kind, look), &in = sheds ? Rough(kind, look, true) : body;
  Beast now;
  double still = 0;
  for (int i = 0; i < static_cast<int>(secs * kFps); ++i) {
    if (pack.All().empty()) break;
    plays(pack, pack.All()[0], who, i / kFps);
    int steps = 0;
    for (int h = 0; h < 2 && !pack.All().empty(); ++h) { pack.Step(who, .5 / kFps); if (!pack.All().empty()) steps += pack.All()[0].steps; }
    if (pack.All().empty()) break;
    now = pack.All()[0];
    still = now.speed < .06 && plan::Length(now.goes) < .1 && std::abs(now.turning) < .15 ? still + 1 / kFps : 0;
    if (walks && still > 1) *walks += steps;
    r.See(sheds && now.bare > .5 ? in : body, now, i / kFps);
  }
  return now;
}
} // namespace

TEST(whatever_they_do_nothing_jolts) {
  struct One { Kind kind; uint32_t look; };
  for (const One& o : {One{Kind::Hound, 2}, One{Kind::Stealer, 1}, One{Kind::Faceling, 7}, One{Kind::Faceling, 2}, One{Kind::Wretch, 3}, One{Kind::Duller, 1}, One{Kind::Partygoer, 2}, One{Kind::Drowner, 1}, One{Kind::Clump, 1}}) {
    // it comes for somebody who backs off, runs a little and stands again; and one that minds its own business
    for (bool comes : {true, false}) {
      Ruler r;
      Watcher who;
      who.at = comes ? P2{8, 13} : P2{50, 35};
      Scene(r, o.kind, o.look, {8, 5}, YawTo({8, 5}, {8, 13}), who, comes ? 14 : 22, [&](Pack& pack, const Beast& b, Watcher& w, double t) {
        if (!comes) { w.speed = 0; w.stooped = true; return; }
        if (t < .02) { Beast& q = *pack.Find(b.id); q.hunger = 1; q.temper = 1; q.low = 0; if (q.kind != Kind::Hound) q.mood = q.kind == Kind::Stealer ? Mood::Shed : Mood::Chase; }
        const double off = plan::Length(w.at - b.at), v = t < 1.2 ? 0 : t < 5 ? 1.0 : t < 9 ? 2.4 : 0;
        const P2 to = w.at + plan::Facing(YawTo(b.at, w.at) + .5 * std::sin(t * .8)) * (v / kFps);
        w.speed = off < 6 ? v : 0;
        if (w.speed > 0) { for (double turn : {0.0, .9, -.9, 1.6, -1.6}) { const P2 q = w.at + plan::Facing(plan::YawOf(plan::Unit(to - w.at)) + turn) * (v / kFps); if (Hall().Fits(q, .4)) { w.at = q; break; } } }
        w.yaw = o.kind == Kind::Hound ? YawTo(b.at, w.at) : YawTo(w.at, b.at);
      });
      const double slides = r.Slides(), most = At(r.slid, .97), jolt = r.Usual();
      std::printf("    %-12s %u, %s: %.0f s; a foot slides %.3f m a step, %.3f at the worst of thirty; turns change by %.0f rad/s a frame at most (%s, %.1f s), usually under %.0f\n", Name(o.kind), o.look, comes ? "after somebody" : "by itself     ", static_cast<double>(r.frames) / kFps, slides, most, r.worst, kJointNames[r.which], r.when, jolt);
      CHECK(r.frames > (comes ? 5 : 15) * kFps, "it was there for %.1f s only", static_cast<double>(r.frames) / kFps);
      if (o.kind != Kind::Drowner || comes) CHECK(slides < .03, "a foot slides %.3f m a step", slides);
      CHECK(jolt < 26 && r.worst < 60, "a joint jolts by %.0f rad/s from one frame to the next, %.0f at most", jolt, r.worst);
    }
  }
}

TEST(nobody_walks_on_the_spot) {
  // it reaches somebody who stands there, and stands before them then
  for (Kind kind : {Kind::Faceling, Kind::Wretch, Kind::Partygoer, Kind::Stealer, Kind::Drowner, Kind::Hound, Kind::Clump}) {
    Ruler r;
    int walks = 0;
    double close = 9;
    Watcher who;
    who.at = {8, 14};
    who.yaw = YawTo({8, 5}, {8, 14}); // with their back to it
    const Beast b = Scene(r, kind, 1, {8, 5}, YawTo({8, 5}, {8, 14}), who, 13, [&](Pack& pack, const Beast& q, Watcher& w, double t) {
      if (t < .02) { Beast& p = *pack.Find(q.id); p.hunger = 1; p.temper = 1; p.low = 0; p.nerve = kind == Kind::Wretch ? beast::kWretchWind : 0; p.mood = kind == Kind::Stealer ? Mood::Shed : Mood::Chase; }
      w.speed = kind == Kind::Wretch && t < 6 ? 3 : 0; // it goes by what it hears
      close = std::min(close, plan::Length(q.at - w.at));
    }, false, &walks);
    std::printf("    %-12s comes as near as %.2f m, and takes %d steps while it stands there\n", Name(kind), close, walks);
    CHECK(close < 1.3, "%s only comes as near as %.2f m", Name(kind), close);
    CHECK(walks <= (kind == Kind::Wretch ? 14 : 2 * beast::LimbsOf(kind)), "%s takes %d steps on the spot", Name(kind), walks); // a wretch is not steady on its legs
    CHECK(plan::Length(b.at - who.at) > .4, "%s stands in somebody", Name(kind));
  }
}

TEST(a_skin_is_left_behind) {
  double was = -1;
  for (double b = 0; b <= 1.0001; b += .02) { const double now = SizeOut(b, true); CHECK(now >= was - 1e-9 && now <= 1.0001, "what comes out is %.2f and then %.2f", was, now); was = now; }
  CHECK(SizeOut(0, true) == 0 && std::abs(SizeOut(1, true) - 1) < 1e-9 && SizeOut(.5, false) == 1, "from the one to the other");
  const uint32_t look = 3;
  const Body& skin = Rough(Kind::Stealer, look, false, 2);
  Beast b;
  b.id = 2; b.kind = Kind::Stealer; b.look = look; b.height = .3; b.at = {4, 7}; b.yaw = 1.1;
  for (int k = 0; k < 60; ++k) beast::Along(b, 1 / kFps);
  b.shed = b.at; b.shedYaw = b.yaw; b.shedHigh = b.height;
  // what the game does with it: moved, dropped, and put where it came off
  const auto Lies = [&](double t) {
    std::vector<V3> out;
    const Spot at = SpotOf(b, false);
    const Limbs pose = PoseOf(skin, b, t);
    for (const Hide& h : skin.hides) {
      Buffer now;
      Move(h, pose, skin.bones, now);
      Drop(now, b.bare);
      const double c = std::cos(at.yaw), s = std::sin(at.yaw);
      for (size_t v = 0; v < now.Verts(); ++v) { const V3 p{now.pos[v * 3], now.pos[v * 3 + 1], now.pos[v * 3 + 2]}; out.push_back({at.at.x + p.x * c + p.z * s, at.height + p.y, at.at.z + p.z * c - p.x * s}); }
    }
    return out;
  };
  const auto Most = [](const std::vector<V3>& p, const std::vector<V3>& q) { double most = 0; for (size_t v = 0; v < p.size(); ++v) most = std::max(most, Length(p[v] - q[v])); return most; };
  std::vector<V3> last = Lies(0), lies;
  double jump = 0, under = 9;
  for (int k = 1; k <= static_cast<int>(beast::kShedding * kFps) + 1; ++k) {
    b.mood = Mood::Shed;
    b.bare = std::min(1.0, k / kFps / beast::kShedding);
    beast::Along(b, 1 / kFps);
    const std::vector<V3> now = Lies(k / kFps);
    jump = std::max(jump, Most(last, now) * kFps);
    for (const V3& p : now) under = std::min(under, p.y - b.shedHigh);
    if (b.bare >= kLies && lies.empty()) lies = now;
    last = now;
  }
  double high = -9;
  size_t above = 0;
  for (const V3& p : last) { high = std::max(high, p.y - b.shedHigh); above += p.y - b.shedHigh > .12; }
  std::printf("    it comes down at up to %.1f m/s and lies %.2f m high, %.0f %% of it under .12 m\n", jump, high, 100 - 100.0 * static_cast<double>(above) / static_cast<double>(last.size()));
  CHECK(jump < 14, "it jumps at %.1f m/s", jump);
  CHECK(under > -.03 && high < .30, "it lies between %.2f and %.2f m", under, high);
  // and stays there, whatever they do who were in it, and wherever they go
  b.mood = Mood::Chase; b.speed = beast::kStealerChase; b.turning = .8; b.height = 0;
  double moved = Most(lies, last);
  for (int k = 0; k < 120; ++k) { beast::Along(b, 1 / kFps); b.headYaw = std::sin(k * .1); b.reach = std::min(1.0, k * .02); if (k % 10 == 0) moved = std::max(moved, Most(lies, Lies(3 + k / kFps))); }
  CHECK(moved < 1e-4, "it moves by %.4f m after it has come to lie", moved);
}

TEST(sleeves_hang_free) {
  // no cloth goes across from a sleeve to what it hangs beside
  const auto Arm = [](const Hide& h, size_t v) { float sum = 0; for (int q = 0; q < 4; ++q) if (h.pulls[v].joint[q] >= kArmL && h.pulls[v].joint[q] <= kFingerR) sum += h.pulls[v].share[q]; return sum; };
  struct One { Kind kind; uint32_t look; };
  std::vector<One> all = {{Kind::Stealer, 3}, {Kind::Partygoer, 1}, {Kind::Drowner, 1}, {Kind::Wretch, 1}};
  std::vector<int> worn(5, 0);
  for (uint32_t look = 0; look < 60; ++look) { Rng r(Hash(look, beast::kDressing)); const int wear = beast::DressOf(r).wear; if (worn[static_cast<size_t>(wear)]++ < 1) all.push_back({Kind::Faceling, look}); }
  for (const One& o : all) {
    const Body& body = Rough(o.kind, o.look, false, 2);
    const double k = body.bones.tall / 1.75;
    int across = 0;
    for (const Hide& h : body.hides) for (size_t t = 0; t < h.rest.Tris(); ++t) {
      float low = 9, high = -9, y = 9;
      for (size_t e = 0; e < 3; ++e) { const size_t v = h.rest.idx[t * 3 + e]; const float a = Arm(h, v); low = std::min(low, a); high = std::max(high, a); y = std::min(y, h.rest.pos[v * 3 + 1]); }
      across += high - low > .35f && y < 1.25 * k;
    }
    CHECK(across == 0, "%s %u: %d pieces of cloth are stretched between an arm and the body", Name(o.kind), o.look, across);
  }
}

TEST(hands_keep_out_of_the_clothes) {
  // the middle of the hand, while they walk: outside of what is worn round the hips at that height
  for (uint32_t look : {0u, 1u, 2u, 5u, 6u, 7u, 8u, 11u}) {
    const Body& body = Rough(Kind::Faceling, look, false, 2);
    const Girth& g = body.girth;
    CHECK(g.step > 0 && g.wide[4] > .10 && g.wide[4] < .40, "faceling %u is %.2f m wide", look, g.wide[4]);
    Beast b;
    b.id = 1; b.kind = Kind::Faceling; b.look = look;
    int in = 0, all = 0;
    double deep = 0;
    for (int i = 0; i < 8 * static_cast<int>(kFps); ++i) {
      const double t = i / kFps;
      b.speed = std::min(1.0, t);
      b.turning = .5 * std::sin(t);
      beast::Along(b, 1 / kFps);
      if (t < 1.5 || b.tucked > .5) continue;
      const Limbs l = PoseOf(body, b, t);
      const Turned& hips = l.turn[kPelvis];
      for (int hand : {kHandL, kHandR}) {
        const size_t h = static_cast<size_t>(hand);
        const V3 d = (l.at[h] + l.at[h + 1]) * .5 - l.at[kPelvis], p{Dot(d, hips.x), Dot(d, hips.y) + body.bones.at[kPelvis].y, Dot(d, hips.z)};
        const double u = (p.y - g.low) / g.step;
        if (u < 0 || u > Girth::kMany - 1.001) continue;
        const size_t k = static_cast<size_t>(u);
        const double wide = g.wide[k], far = p.z < 0 ? g.fore[k] : g.aft[k], how = std::hypot(p.x / wide, p.z / far);
        ++all;
        in += how < .97;
        deep = std::max(deep, (1 - how) * wide);
      }
    }
    CHECK(all == 0 || in * 50 < all, "faceling %u: a hand is in its clothes %d times of %d, by up to %.3f m", look, in, all, deep);
  }
}

TEST(a_face_in_the_dark_does_not_shake) {
  // after a long way, faster and slower: it rises and sinks with its steps, and never leaps
  const Body& body = Rough(Kind::Smiler, 3, false, 1);
  Beast b;
  b.kind = Kind::Smiler; b.shown = 1; b.way = 700; b.gait = 1234.5;
  V3 last{}, went{};
  double fast = 0, jolt = 0, low = 9, high = -9;
  Hall hall;
  Pack pack(hall, {}, 1);
  pack.closed = true;
  const int id = pack.Put(Kind::Smiler, {3, 3}, YawTo({3, 3}, {3, 30})).id;
  { Beast& p = *pack.Find(id); p.way = b.way; p.gait = b.gait; p.shown = 1; p.mood = Mood::Chase; }
  Watcher who;
  who.at = {3, 14};
  who.yaw = YawTo({3, 3}, {3, 30});
  int frames = 0;
  for (int i = 0; i < 6 * static_cast<int>(kFps); ++i) {
    const double t = i / kFps;
    who.speed = t < 2 || t > 4 ? 3.0 : .6;
    if (who.at.z < 38) who.at.z += who.speed / kFps;
    pack.Step(who, 1 / kFps);
    const Beast* p = pack.Find(id);
    if (!p || pack.Caught()) break;
    const V3 at = PoseOf(body, *p, t).at[kHead];
    if (frames > 1) { const V3 v = (at - last) * kFps; fast = std::max(fast, Length(v)); if (frames > 2) jolt = std::max(jolt, Length(v - went)); went = v; }
    last = at;
    low = std::min(low, at.y); high = std::max(high, at.y);
    ++frames;
  }
  std::printf("    for %.1f s it rises and sinks by %.3f m, at up to %.2f m/s\n", frames / kFps, high - low, fast);
  CHECK(frames > 2 * kFps && high - low > .02 && high - low < .20 && fast < 1.6 && jolt < .35, "%d frames, by %.3f m, at %.2f m/s, jolts of %.2f", frames, high - low, fast, jolt);
}

TEST(it_does_not_take_long) {
  // eight that walk about: how long the core takes for a step of all of them, and for a pose
  Hall hall;
  Pack pack(hall, {}, 3);
  pack.closed = true;
  int n = 0;
  for (Kind k : {Kind::Faceling, Kind::Faceling, Kind::Faceling, Kind::Stealer, Kind::Wretch, Kind::Partygoer, Kind::Hound, Kind::Clump}) { pack.Put(k, {5 + 6.0 * n, n % 2 ? 5.0 : 35.0}, n * 1.3, static_cast<uint32_t>(n + 1)); ++n; }
  Watcher who;
  who.at = {50, 20};
  who.stooped = true;
  const Body& body = Rough(Kind::Faceling, 8);
  std::vector<double> steps, poses;
  for (int i = 0; i < 20 * static_cast<int>(kFps); ++i) {
    const auto t0 = std::chrono::steady_clock::now();
    pack.Step(who, 1 / kFps);
    const auto t1 = std::chrono::steady_clock::now();
    PoseOf(body, pack.All()[0], i / kFps);
    const auto t2 = std::chrono::steady_clock::now();
    steps.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    poses.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
  }
  double sum = 0;
  for (double v : steps) sum += v;
  std::printf("    a step of eight takes %.3f ms, %.2f ms at most; a pose %.3f ms\n", sum / static_cast<double>(steps.size()), At(steps, .999), At(poses, .5));
  CHECK(sum / static_cast<double>(steps.size()) < 1.5 && At(poses, .5) < 1, "too slow");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "movement"); }
