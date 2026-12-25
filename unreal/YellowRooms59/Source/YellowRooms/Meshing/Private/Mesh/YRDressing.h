// What hangs on walls and lies about in the later levels, and what age does to them: shared by their meshers.
// Nothing here can be bumped into: it lies flat, or keeps within what whoever walks along the wall leaves free (0.34 m).
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

constexpr Tint kWhite{1, 1, 1};
constexpr double kReach = .34; // m that may stand out from a wall without being in the way

/** Flat on the floor at a height, its foot towards `turn` + 90 degrees: x along `turn`, z up. */
Base Lying(double x, double y, double z, double turn);
/** One cell of the Paper sheet, `size` m across (0: as large as it is), in the plane of `b`. */
void Leaflet(Piece& p, const Base& b, int cell, double size = 0, Tint t = kWhite, double k = 1);

/** What is still free along a wall. Things are put there one after the other, each with room about it. */
class WallSpace {
public:
  const plan::Plan& m;
  const plan::Side& s;
  double l, high; // m: how long the wall is, how high the room
  plan::P2 e;     // along it
  V3 n, x;
  WallSpace(const plan::Plan& plan, int side);
  /** Something else is on the wall, or stands before it. `half`: how far it goes each way along it. */
  void Take(plan::P2 at, double half, double y0, double y1, double before = .5);
  /** What stands before it, of these things. `more`: how far one of them reaches above its box, such as a mirror on a chest. */
  void TakeThings(const std::vector<int>& props, double (*more)(const plan::Prop&) = nullptr);
  /** A rail runs along it at this height, so far out. */
  void Rail(double y0, double y1, double deep) { rails_.push_back({y0, y1, deep}); }
  void Rails(const WallLook& f) { if (f.rail > 0) Rail(f.band - .012, f.band - .012 + f.rail, .020); }
  /** A free place for something `w` wide between two heights, at least `end` from the corners; it is taken from then on. */
  bool Find(Rng& r, double w, double y0, double y1, double* t, double end = .15);
  /** The place right above something whose back is against this wall, if that is free; it is taken from then on. */
  bool Over(const plan::Prop& o, double w, double y0, double y1, double* t);
  /** Where paper that would reach from y0 to y1 has to start instead, so that no rail runs behind it. */
  double Above(double y0, double y1) const {
    for (const Moulding& o : rails_) if (y0 < o.y1 && y1 > o.y0) { y1 += o.y1 + .02 - y0; y0 = o.y1 + .02; }
    return y0;
  }
  plan::P2 Spot(double t, double off = 0) const { return s.a + e * t + s.n * off; }
  /** Seen from the room: z out of the wall, x to the right. */
  Base At(double t, double y, double off = 0, double grain = 0) const;
  /** For what Find has just found room for: on battens before the rail, if one runs behind it. */
  Base Hang(double t, double y) const { return At(t, y, out_); }
  /** At its foot, z into the room and x to the right. */
  Base Foot(double t, double off) const;

private:
  struct Busy { double t0, t1, y0, y1; };
  struct Moulding { double y0, y1, deep; };
  std::vector<Busy> busy_;
  std::vector<Moulding> rails_;
  double out_ = 0;
  /** How far out something between two heights has to hang for the rails. */
  double Before(double y0, double y1) const;
};

// ------------------------------------------------------------------ age
/** How likely each is on every 4 m of wall, and how strong. */
struct Wear {
  double damp = 0, cracks = 0, scuffs = 0, gaps = 0; // gaps: where the wall has let go of what covers it
  double strong = .4;
  int gap[2] = {kSheetTorn, kSheetTornTall};
  Tint bare = kWhite; // what shows there
  double from = .9, to = 2.4; // the heights gaps are found between
};
/** Marks on a wall, wherever; things may hang over them. */
void AgeWall(Piece& p, const WallSpace& w, Rng& r, const Wear& o);
/** Places where the wall has let go of its paper, its plaster, its tiles; nothing is hung over them. */
void Gaps(Piece& p, WallSpace& w, Rng& r, const Wear& o);
/** Stains in the ceiling and on the floor of a shape, `each` m2 of it. */
void AgeCeiling(Piece& p, const plan::Plan& m, int shape, double each, double strong);
void AgeFloor(Piece& p, const plan::Plan& m, int shape, double each, double strong);
/** Loose sheets on the floor, one of `cells` every `each` m2. */
void Litter(Piece& p, const plan::Plan& m, int shape, double each, const std::vector<int>& cells, uint32_t salt, Tint t = {.78f, .74f, .66f});

// ------------------------------------------------------------------ on a wall: `b` at its middle, z out of the wall
/** A frame round a picture `w` x `h`, a sheet or a glass. */
void Framed(Piece& p, const Base& b, double w, double h, double bar, Tint wood);
/** A sheet of paper in a frame, behind nothing. */
void FramedSheet(Piece& p, const Base& b, int cell, double w, double h, Tint wood);
/** Cork in a frame, with papers pinned to it one over the other. */
void NoticeBoard(Piece& p, const Base& b, double w, double h, Tint wood, Tint cork, Rng& r, const std::vector<int>& cells);
void Switch(Piece& p, const Base& b, Tint t);
void Outlet(Piece& p, const Base& b, Tint t);
/** A grating over a duct. */
void Vent(Piece& p, const Base& b, double w, double h, Tint t);
/** A board with hooks; on some of them a coat, a hat, a bag. */
void Hooks(Piece& p, const Base& b, double w, Tint wood, double worn, Rng& r);
/** A plank on brackets, `w` wide; what stands on it is up to `fill`. */
void WallShelf(Piece& p, const Base& b, double w, double deep, Tint wood, double fill, Rng& r);
/** What gathers on shelves and mantels: x0..x1 along b, on top of y = 0, `deep` from front to back. */
void Clutter(Piece& p, const Base& b, double x0, double x1, double deep, double fill, Rng& r);
/** A clock that has stopped. */
void WallClock(Piece& p, const Base& b, double radius, Tint rim, Rng& r);
/** A rail with a towel or two over it, `w` wide. */
void Towels(Piece& p, const Base& b, double w, Rng& r);
/** A mirror in a frame. The silver behind its glass has begun to go, from the edges. */
void LookingGlass(Piece& p, const Base& b, double w, double h, Tint rim);
void Extinguisher(Piece& p, const Base& b);
/** A hose on its drum. */
void HoseReel(Piece& p, const Base& b, Tint t);
/** How cloth is gathered: `deep` m to each side of its middle; `points` corners a fold, `rows` pieces one below another; `both`: it has a
    back as well; `glow`: how bright what stands behind it (its alpha); `dark`: how much light is left at the bottom of a fold. */
struct Pleats { int folds = 5; double deep = .02; uint32_t look = 1; bool both = false; int points = 10, rows = 6; float glow = 0, dark = .60f; };
/** Cloth that hangs in folds from y1 down to y0, seen from in front. It is sewn into even gathers at its upper edge; further down every fold is as
    wide and as full as it likes. It keeps between x0 and x1, and within `deep` of z = 0. */
void Folds(Writer w, const Base& b, double x0, double x1, double y0, double y1, const Pleats& g);
/** Curtains before a wall with no window in it, `h` high from the floor or a sill. */
void Curtains(Piece& p, const Base& b, double w, double h, Tint cloth, Tint rod, double open);
/** A mantel with a cold grate. `b` at its foot. */
void Fireplace(Piece& p, const Base& b, double w, double h, Tint stone, Tint wood, Rng& r);
/** A pipe up the wall from the floor to the ceiling, with its collars. `b` at its foot. */
void Riser(Piece& p, const Base& b, double high, double radius, Tint t);

// ------------------------------------------------------------------ at the foot of a wall: `b` on the floor, z into the room
/** The shade under something `w` x `d` that stands at b. */
void Under(Piece& p, const Base& b, double w, double d, double strong = .6);
void Suitcase(Piece& p, const Base& b, Tint hide, Rng& r);
void Bucket(Piece& p, const Base& b, Tint t);
/** Something long that leans: a broom, a rolled carpet. */
void Broom(Piece& p, const Base& b, Tint t);
void RolledRug(Piece& p, const Base& b, Tint t);
/** Frames turned to the wall. */
void LeaningFrames(Piece& p, const Base& b, Tint wood, Rng& r);
void PaperPile(Piece& p, const Base& b, double h, Rng& r);
void Carton(Piece& p, const Base& b, double w, double d, double h, Rng& r);
void Bottles(Piece& p, const Base& b, int n, Rng& r);
void Boots(Piece& p, const Base& b, Tint hide);
void Umbrellas(Piece& p, const Base& b, Rng& r);

} // namespace parts
} // namespace mesh
} // namespace yr
