// Bodies out of round shapes that run into one another, and the skin round them.
#pragma once

#include "Mesh/YRBeastMesh.h"

namespace yr {
namespace mesh {
namespace flesh {

/** A cone with round ends, or (rb < 0) an egg with three radii in `b`. `run`: how far it runs into what it touches. */
struct Lump { V3 a, b; double ra = .05, rb = .05, run = .03; bool out = false; /* taken away */ };
inline Lump Cone(V3 a, V3 b, double ra, double rb, double run = .03) { return {a, b, ra, rb, run, false}; }
inline Lump Egg(V3 at, V3 radii, double run = .03) { return {at, radii, 0, -1, run, false}; }
inline Lump Not(Lump l) { l.out = true; return l; }

double DistanceTo(const Lump& l, V3 p);

struct Shape {
  std::vector<Lump> lumps;
  std::function<double(V3)> relief;                 // m outwards (small)
  std::function<double(V3, double)> cut;            // the distance once more, after everything: hems, slits
  std::function<double(V3)> also;                   // something else that is in the way (hair and clothes lie on it)
  std::function<double(V3)> clear;                  // how far away that is at least: `also` itself need not know when it is far
  double melt = 0;                                       // how softly that and the lumps run together
  double most = .012;                               // the most the relief gives
  double At(V3 p) const;
  /** Without relief and cuts. */
  double Plain(V3 p) const;
  /** The lumps alone. */
  double Lumps(V3 p) const;
  /** The same shape as far as anything within r of a place goes. */
  Shape Around(V3 p, double r) const;
};

struct Skin { Surface surface = Surface::Cloth; double cell = .010; std::function<V3(V3 p, V3 n)> colour; };

/** The surface of a shape between two corners. */
Hide Wrap(const Shape& s, const Skin& skin, V3 low, V3 high, const Skeleton& bones);
/** A strip that follows a line, a little wider than it is thick, for hair. `hang`: how much its end follows kHang. */
struct Strand { std::vector<V3> line; V3 out; double width = .005; V3 colour; double hang = 0; bool tied = false; /* its end goes with the head, wherever it grows */ };
void AddStrand(Hide& to, const Strand& s, const Skeleton& bones);
/** Teeth, claws, eyes: closed shapes bound to one joint. */
void AddSpike(Hide& to, V3 root, V3 tip, double r, V3 colour, int joint, V3 bend = {0, 0, 0}, int sides = 7);
void AddBall(Hide& to, V3 at, V3 radii, int joint, const std::function<V3(V3 way)>& colour, int fine = 12);
/** The bones a place follows. `side`: 1 only those of an arm, 2 only the others, 0 whichever is near. */
Hide::Pull PullOf(V3 p, const Skeleton& bones, int side = 0);
inline Hide::Pull One(int joint) { return {{static_cast<uint8_t>(joint), 0, 0, 0}, {1, 0, 0, 0}}; }
void Push(Hide& h, V3 p, V3 n, double u, double v, V3 colour, const Hide::Pull& pull, double a = 1);
/** A triangle, turned so that it faces the way its corners' normals do. */
void Facing(Hide& h, uint32_t a, uint32_t b, uint32_t c);
void Join(Hide& to, const Hide& more);

double Noise(V3 p);               // -1 to 1, smooth, one hill a unit or so
double Ridges(V3 p, int octaves); // 0 to 1
double Mix(double a, double b, double t);
inline V3 Blend(V3 a, V3 b, double t) { return a + (b - a) * t; }
double Step01(double a, double b, double x); // 0 below a, 1 above b, smooth between

} // namespace flesh
} // namespace mesh
} // namespace yr
