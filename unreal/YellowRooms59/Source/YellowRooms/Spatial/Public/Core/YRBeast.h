// What lives in the levels: ten creatures of the Backrooms Wiki, and how they behave.
//
//   Smilers (Level 2)             eyes and teeth in the dark. They let one go who looks at them and backs away slowly.
//   Hounds (Level 1)              on all fours, quick. Looked in the eye they cower, for a while.
//   Skin-Stealers (Levels 1, 3)   seem to be people. Harmless until they are hungry.
//   Facelings (Levels 4 to 6)     people without faces going about something like a day. Easily angered, not strong.
//   Wretches (Levels 2, 6)        people once, in rags. They go by what they hear; one that hears calls the others.
//   Dullers (Levels 3, 4, 13)     tall, grey, no face. They run when seen, and reach through the wall one walks along.
//   Partygoers (Levels 5, 13)     they wave. They walk while one keeps calm, and run as soon as one does.
//   Drowners (Level 7)            lie under the water in yellow raincoats until somebody wades past. Slow on land.
//   Clumps (Levels 2, 3)          a knot of limbs that lets one pass, as long as one leaves it room.
//   Deathmoths (Level 1)          round the lamps. Whoever stays under theirs is bitten; in the dark they lose one.
//
// Based on "Entity 3", "4", "5", "6", "8", "9", "10", "15", "67" and "232" of the Backrooms Wiki, CC BY-SA 3.0; authors,
// links and what was changed: CREDITS.md. None of the wiki's text or pictures is used.
//
// All of it runs, and is tested, without Unreal: a Field answers what a place is like, a Pack keeps a few creatures
// round the player and moves them, and says what is to be heard and whether one has got hold of the player.
#pragma once

#include "Core/YRMotion.h"
#include "Core/YRPlan.h"
#include "Core/YRRng.h"
#include "Core/YRWorld.h"

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace yr {
namespace beast {

using plan::P2;

enum class Kind : uint8_t { Smiler, Hound, Stealer, Faceling, Wretch, Duller, Partygoer, Drowner, Clump, Moth, Count };
constexpr int kKinds = static_cast<int>(Kind::Count);

/** What a level is like to whoever walks in it. */
class Field {
public:
  virtual ~Field() = default;
  /** May something `r` m round stand here? */
  virtual bool Fits(P2 q, double r) const = 0;
  /** Nothing as high as a man between the two. */
  virtual bool Sees(P2 a, P2 b) const = 0;
  /** How light it is on the floor there: about 1 under a lamp that burns. */
  virtual double Light(P2 q) const = 0;
  /** The map, for choosing places. */
  virtual void Extent(P2& low, P2& high) const = 0;
  /** Goes up when walls or furniture have changed. */
  virtual uint64_t Edition() const { return 0; }
  /** m, how high the floor is. */
  virtual double Floor(P2) const { return 0; }
  /** Does water stand on it? */
  virtual bool Wet(P2) const { return false; }
  /** The nearest lamp that burns within `r` m: under which point of the floor, and how high. */
  virtual bool Lamp(P2, double /*r*/, P2& /*at*/, double& /*high*/) const { return false; }
};

/** A level laid out once (YRPlan.h). `flat`: things one walks over; `power`: what a lamp gives, 0 to 1. */
class PlanField : public Field {
public:
  PlanField(const plan::Plan& map, std::function<bool(const plan::Prop&)> flat, std::function<double(int)> power);
  bool Fits(P2 q, double r) const override;
  bool Sees(P2 a, P2 b) const override { return map_.Sees(a, b); }
  double Light(P2 q) const override;
  void Extent(P2& low, P2& high) const override { low = {0, 0}; high = {map_.w, map_.d}; }
  double Floor(P2 q) const override { return floor ? floor(q) : 0; }
  bool Wet(P2 q) const override { return wet && wet(q); }
  bool Lamp(P2 q, double r, P2& at, double& high) const override;

  /** For levels that are not all at one height, or not all dry. */
  std::function<double(P2)> floor;
  std::function<bool(P2)> wet;

private:
  static constexpr double kCell = 4.0;
  const plan::Plan& map_;
  std::function<double(int)> power_;
  int nx_ = 0, nz_ = 0;
  std::vector<std::vector<int>> things_, lamps_; // by cell
  template <class Fn> void Cells(P2 q, double r, Fn fn) const;
};

/** Level 0 or 1, which change (YRWorld.h). */
class WorldField : public Field {
public:
  explicit WorldField(const World& w) : world_(w) {}
  bool Fits(P2 q, double r) const override;
  bool Sees(P2 a, P2 b) const override;
  double Light(P2 q) const override;
  void Extent(P2& low, P2& high) const override { low = {-kHalf, -kHalf}; high = {kHalf, kHalf}; }
  uint64_t Edition() const override;
  bool Lamp(P2 q, double r, P2& at, double& high) const override;

private:
  const World& world_;
};

/** The shortest way on foot, as corners to be walked to in turn; empty when there is none of at most `most` m. */
class Ways {
public:
  explicit Ways(const Field& f, double radius) : field_(f), radius_(radius) {}
  std::vector<P2> Find(P2 from, P2 to, double most) const;
  /** Can it be walked in a straight line? */
  bool Straight(P2 a, P2 b) const;
  /** The nearest place to a point that is on the net; false for none within a metre or so. */
  bool Snap(P2 q, P2& on) const;

private:
  static constexpr double kStep = 0.25;
  const Field& field_;
  double radius_;
  mutable uint64_t edition_ = 0;
  mutable std::unordered_map<int64_t, bool> free_;
  bool Free(int i, int j) const;
};

/** The player, as the creatures notice them. */
struct Watcher {
  P2 at;
  double yaw = 0;      // where they look, as plan::Pose
  double speed = 0;    // m/s
  bool stooped = false;
};

enum class Mood : uint8_t {
  Roam,    // about its own business
  Watch,   // it has noticed the player: a smiler shows itself, a partygoer waves, a duller stands at the other side of the wall
  Come,    // on its way to the player, not yet for good
  Cower,   // a hound looked in the eye
  Shed,    // a skin-stealer stands and comes out of its skin
  Chase,
  Search,  // it has lost the player, and goes where they were last
  Leave,   // it wants no more, and goes out of sight
};

struct Beast {
  int id = 0;
  Kind kind = Kind::Smiler;
  uint32_t look = 0;       // which one of its kind: size, hair, clothes
  P2 at;
  double yaw = 0;
  double headYaw = 0;      // where its face points, from its chest
  double speed = 0;
  double way = 0;          // m walked in all
  double gait = 0;         // the same in strides (StrideOf): its feet come down at 0 and .5
  Mood mood = Mood::Roam;
  double since = 0;        // s in this mood
  double shown = 1;        // a smiler: how much of it can be seen, 0 to 1
  double bare = 0;         // a skin-stealer: how far it is out of its skin
  double low = 0;          // a hound: how flat it cowers; a drowner: 1 while it lies on its back
  double height = 0;       // m, of the floor it is on; a moth: of itself
  double lean = 0;         // forwards, as it gets going (more than 0) or stops, -1 to 1
  double bank = 0;         // into a turn: more than 0 to its left, -1 to 1
  double shuffle = 0;      // it turns where it stands, 0 to 1
  double temper = 0;       // a faceling: 0 calm, 1 beside itself
  double reach = 0;        // its arms come up, 0 to 1
  double wave = 0;         // it greets somebody: s that are left of that
  int doing = 0;           // a faceling that stands still: what it makes as if to do

  // its own affairs
  double hunger = 0, nerve = 0, rested = 1, pause = 0, lost = 0, crowded = 0, voice = 0, turned = 0, hits = 0, sawAt = 0;
  P2 goal, last;           // where it goes; where it saw the player last
  std::vector<P2> path;
  double asked = 0;        // when it last looked for a way
  bool seen = false;       // by the player, at any time
};

enum class Sound : uint8_t { Growl, Bark, Pant, Claws, Mumble, Rip, Shriek, Steps, Grin, Thump, Moan, Scratch, Horn, Splash, Skitter, Flutter, Count };
struct Heard { Sound what = Sound::Growl; P2 at; double height = 1; double volume = 1; };

/** Where a creature can hurt nobody: how many of each kind there may be at once in a level, and how often the dangerous ones come. */
struct Herd {
  int most[kKinds] = {};
  double first = 75;        // s before the first dangerous one
  double rest0 = 50, rest1 = 130; // s between two
  bool Any() const { for (int m : most) if (m) return true; return false; }
};
/** The creatures of a level by its number; none for most. */
Herd HerdOf(int level);

/** m/s; the player walks at 1.5 and runs at 3.4 */
constexpr double kSmilerChase = 3.05, kHoundChase = 3.2, kHoundCome = 2.4, kStealerChase = 2.85, kStealerWalk = 1.15, kFacelingWalk = 1.0, kFacelingAngry = 2.3;
constexpr double kWretchWalk = .62, kWretchCome = 1.25, kWretchChase = 2.85, kDullerWalk = .9, kDullerFlee = 3.5, kPartyWalk = 1.15, kPartyCome = 1.9, kPartyChase = 3.05;
constexpr double kDrownerWet = 2.9, kDrownerDry = 1.7, kClumpWalk = .7, kClumpChase = 3.1, kMothFly = 2.7;
constexpr double kWretchWind = 4.5;  // s a wretch can run
constexpr double kWretchRest = 30;   // s until it can run once more
constexpr double kWretchSpent = 9;   // s it then stands bent over and can do nothing
constexpr double kThrough = 1.75;    // m a duller reaches through a wall
constexpr double kClumpRoom = 2.1;   // m a clump wants for itself
constexpr double kClumpReach = 1.55; // m its longest limb gets hold at
/** Light below which a smiler is at home, and above which it does not follow. */
constexpr double kDark = 0.10, kBright = 0.34;
constexpr double kGrab = 0.85;       // m
constexpr double kHoundNerve = 6.0;  // s it can be stared down
constexpr double kEyeContact = 0.32; // radians between the player's look and the creature
double RadiusOf(Kind k);
/** m a creature gets on with two steps, as fast as it goes now. */
double StrideOf(const Beast& b);
/** Those that go on two feet move as recorded people do (YRMotion.h): which ones, by kind and look, and in or out of its skin. */
bool OnTwoFeet(Kind k);
struct Manner { motion::Clip stand, walk, run; double leg; /* m, hip to ankle */ };
Manner MannerOf(const Beast& b);
/** How much of its walk is a run, 0 to 1. */
double RunOf(const Beast& b, const Manner& m);
/** How fast it goes when nothing hurries it. */
double PaceOf(const Beast& b);

class Pack {
public:
  Pack(const Field& f, const Herd& herd, uint32_t seed);
  /** Move everything on by `dt` seconds. `t`: the level's time. */
  void Step(const Watcher& who, double dt);
  const std::vector<Beast>& All() const { return beasts_; }
  /** What has begun to sound in the latest step. */
  const std::vector<Heard>& Sounds() const { return heard_; }
  /** One has got hold of the player in the latest step. */
  bool Caught() const { return caught_ >= 0; }
  Kind CaughtBy() const { return caughtBy_; }
  /** A faceling struck the player in the latest step: the way they are pushed; {0, 0} for no. */
  P2 Push() const { return push_; }
  /** Everything goes away, and there is quiet for a while (after a capture, a load or a step into another level). */
  void Calm();
  /** Put one there (tests and pictures). */
  Beast& Put(Kind k, P2 at, double yaw, uint32_t look = 0);
  Beast* Find(int id);
  /** No new ones come by themselves. */
  bool closed = false;
  double Time() const { return t_; }

private:
  const Field& field_;
  Herd herd_;
  Rng rng_;
  Ways slim_, broad_;
  std::vector<Beast> beasts_;
  std::vector<Heard> heard_;
  double t_ = 0, nextDanger_ = 0, nextCalm_ = 0;
  int ids_ = 0, caught_ = -1;
  Kind caughtBy_ = Kind::Smiler;
  P2 push_;
  int routes_ = 0; // looked for in this step

  const Ways& WaysOf(Kind k) const { return k == Kind::Hound ? broad_ : slim_; }
  void Populate(const Watcher& who);
  bool PlaceFor(Kind k, const Watcher& who, P2& at);
  void Say(Sound s, const Beast& b, double volume, double height = 1.2);
  void To(Beast& b, Mood m);
  /** Towards a point at up to `speed`: true when it is there. */
  bool Go(Beast& b, P2 to, double speed, double dt, double near = .3);
  void Halt(Beast& b, double dt);
  void Turn(Beast& b, double to, double dt, double rate);
  bool SomewhereNear(Beast& b, double from, double to, P2& at);
  void Away(Beast& b, const Watcher& who, double speed, double dt);
  void Smile(Beast& b, const Watcher& who, double dt);
  void Hunt(Beast& b, const Watcher& who, double dt);
  void Steal(Beast& b, const Watcher& who, double dt);
  void Pretend(Beast& b, const Watcher& who, double dt);
  void Seize(Beast& b, const Watcher& who, double reach = kGrab);
  void Shamble(Beast& b, const Watcher& who, double dt);  // a wretch
  void Hide(Beast& b, const Watcher& who, double dt);     // a duller
  void Greet(Beast& b, const Watcher& who, double dt);    // a partygoer
  void Lurk(Beast& b, const Watcher& who, double dt);     // a drowner
  void Scuttle(Beast& b, const Watcher& who, double dt);  // a clump
  void Flutter(Beast& b, const Watcher& who, double dt);  // a moth
  void Stroll(Beast& b, double from, double to, double speed, double rest0, double rest1, double dt);
  /** One more blow or bite; `most` of them from its kind, soon after one another, are too many. */
  void Strike(Beast& b, const Watcher& who, int most);
};

/** Is the player looking at that point, more or less? */
bool LooksAt(const Watcher& who, P2 at, double within);
double AngleTo(double from, double to);

/**
 * Where the player has been, so that somebody who was caught wakes up at a place they know. Forgets what lies more
 * than two hundred metres back.
 */
class Trail {
public:
  void Clear() { marks_.clear(); }
  void Walk(P2 at, double yaw);
  /** Some `back` metres back, where one can stand and out of sight of `from`; false when one has not come that far. */
  bool Wake(const Field& f, P2 from, double back, plan::Pose& at) const;
  size_t Count() const { return marks_.size(); }

private:
  std::vector<plan::Pose> marks_; // about 2 m apart
};

} // namespace beast
} // namespace yr
