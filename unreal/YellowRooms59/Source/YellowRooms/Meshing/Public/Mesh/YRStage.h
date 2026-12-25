// A level that runs by itself (Level 8 and later): it lays itself out, moves the player, knows its rule, and says what
// is to be seen and heard. The game shows its parts and plays its sounds (UYRStageLevel), and so does the program that
// draws the previews: what is tested and looked at here is what is played.
//
// Everything const may be asked from any thread, and says the same for the same numbers.
#pragma once

#include "Core/YRFoot.h"
#include "Core/YRGlow.h"
#include "Mesh/YRPlanMesh.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace yr {
namespace stage {

using drift::V3;
using foot::Wish;

struct View { V3 eye, fore, up; };
/** A part that should be up: number `part`, shown `shift` off where it is built. The same part may be wanted more than
    once at the same time; `copy` tells one from the other, and is not asked for how it looks. */
struct Want {
  int part = 0, copy = 0;
  V3 shift;
  double gap = 0; // m from the eye: the nearest first
  bool asleep = false; // kept ready, but not to be seen now
};
/** Something small that moves. */
struct Moved {
  int piece = 0;  // which mesh; -1: not there
  V3 at, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
  V3 light{1, 1, 1}; // how much of it falls there: the mesh is lit by this
};
/** Heard once. */
struct Cue { const char* name = ""; V3 at; bool here = false; float volume = 1, pitch = 1; };
/** Heard all the time, as loud as this at the moment; `here`: from no direction. */
struct Loop { const char* name = ""; V3 at; bool here = true; float volume = 0, pitch = 1; };
/** What lies between the eye and things, and how bright all is. */
struct Air {
  V3 mist;            // its colour
  double per = 0;     // share a metre lost in it
  double clear = 0;   // m without any
  double light = 1;   // everything's light, by this much
  double exposure = 5.6; // EV100 of the camera
  bool sky = false;      // out of doors the mist is `over` straight up, and brighter by `glare` where the sun is
  V3 over, glare, sunFrom{0, 1, 0};
  double time = 0;       // s: waves
};
/** The mist, or the sky, as it is seen along `d`. */
V3 MistAlong(const Air& a, V3 d);

/** Runs n jobs, at the same time if it can. */
using Each = std::function<void(int, const std::function<void(int)>&)>;

class Stage {
public:
  virtual ~Stage() = default;
  Each each = [](int n, const std::function<void(int)>& job) { for (int k = 0; k < n; ++k) job(k); };
  /** Lay it out; false when that cannot be done from this number. Then as at the start. */
  virtual bool Build(uint32_t seed) = 0;
  virtual void Restart() = 0;
  /** Put whoever plays somewhere: for the tests and the previews. */
  virtual void Stand(V3 soles, double yaw, double lift) = 0;
  virtual uint64_t Print() const = 0;

  // ---- what is seen
  virtual int Parts() const = 0;
  /** What should be up for whoever is here now. */
  virtual void Wanted(std::vector<Want>& out) const = 0;
  /** How a part looks at the moment: another number, another mesh. */
  virtual int LookOf(const Want&) const { return 0; }
  /** With its light in it. */
  virtual mesh::Piece Part(int part, int look) const = 0;
  virtual int Movers() const { return 0; }
  virtual Moved MoverAt(int) const { return {}; }
  /** The mesh of what moves, about its own middle; `look` as above. */
  virtual int Pieces() const { return 0; }
  virtual mesh::Piece PieceOf(int) const { return {}; }
  /** So many of them, the first, are made before one plays; the others when they are likely to be wanted soon. */
  virtual int Kept() const { return Pieces(); }
  virtual void Likely(std::vector<int>&) const {}
  virtual Air AirNow() const = 0;
  virtual View ViewNow() const = 0;

  // ---- what happens
  virtual void Step(const Wish& w, double dt) = 0;
  /** What could be done with what is looked at ("take the can"); empty for nothing. */
  virtual std::string Hint() const { return {}; }
  virtual void Use() {}
  virtual bool WayOutOpen() const { return false; }
  virtual bool PastWayOut() const { return false; }
  /** In which way it was done, for Level 13 to show it again (court::kHows). */
  virtual int Deed() const { return 0; }
  virtual void Hear(std::vector<Loop>& out) const { out.clear(); }
  std::vector<Cue> cues; // since it was last emptied
  std::string say;       // to be read once at the bottom of the screen; emptied by whoever shows it
  virtual std::string Doing() const { return {}; }

  // ---- kept
  virtual void Save(std::vector<double>& into) const = 0;
  virtual bool Load(const std::vector<double>& from) = 0;

  /** How fast one walks (m/s). */
  virtual void Pace(double walk, double run, double careful) = 0;
};

} // namespace stage

namespace mesh {

/** Cut every side longer than this in half, and again: light is only known at corners. Where `worth` is given, sides
    between `finest` and `longest` are cut only if it says so; it is asked by the numbers of the two corners. What is
    narrower than .05 m is then cut only a third as fine. `ends` says for any side over 2 cm at which share of it, from the
    first corner, something begins that hides the rest: there it is cut before anything else; 0: nowhere. */
void Refine(Buffer& b, double longest, double finest = 0, const std::function<bool(uint32_t, uint32_t)>& worth = {}, const std::function<double(uint32_t, uint32_t)>& ends = {});
/** `lens`: how bright a lamp's own glass is, against a white surface lit to 1. `longest`: no side is longer, and none is
    cut below `finest`, which the edges of shadows are (m). */
struct Shining { double lens = 60; double longest = 2.1; double finest = .22; glow::V3 more{}; };
/** Write the light into every surface of a piece that stands `off` its place in the field. */
void Shine(Piece& p, const glow::Field& f, const Shining& how = {}, glow::V3 off = {});
/** What goes into Buffer::way, from what glow::Field::Direct and glow::Probes::At say a surface facing `n` is led by, and all its light. */
drift::V3 WayOf(drift::V3 led, drift::V3 n, drift::V3 light);
/** The same light on all of it, but for its own shade: for what moves. */
void ShineEvenly(Piece& p, glow::V3 light, double lens = 60);
/** Surfaces that are lamps. */
bool IsLens(Surface s);

} // namespace mesh
} // namespace yr
