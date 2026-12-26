// The bodies of the creatures (Core/YRBeast.h): grown from round shapes round a skeleton that run into one another like
// flesh, once for each creature, and then moved by their joints.
//
// Lengths in metres; a body stands at the origin with its feet at height 0 and looks along -z, as yaw 0 does.
#pragma once

#include "Core/YRBeast.h"
#include "Core/YRDrift.h"
#include "Mesh/YRRegionMesh.h"

#include <array>
#include <functional>

namespace yr {
namespace mesh {

using drift::V3;

enum Joint : int {
  kPelvis, kSpine, kChest, kNeck, kHead, kJaw,
  kArmL, kForeL, kHandL, kFingerL, kArmR, kForeR, kHandR, kFingerR,
  kThighL, kShinL, kFootL, kThighR, kShinR, kFootR,
  kHang, // hair: hangs from the head, whichever way that is held
  kJoints
};

/** 1 / the mean of T_YRSkin, T_YRHair and T_YRCloth, linear. */
constexpr V3 kSkinGain{1.24, 1.38, 1.46}, kHairGain{1.51, 1.57, 1.66}, kClothGain{1.74, 1.81, 1.92};

struct Turned { V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; }; // where the three axes point
inline V3 operator*(const Turned& t, V3 v) { return t.x * v.x + t.y * v.y + t.z * v.z; }

struct Skeleton {
  std::array<V3, kJoints> at;   // at rest
  std::array<V3, kJoints> tip;  // the other end of the bone
  double tall = 1.75;
  static int Parent(int joint);
};

struct Limbs { std::array<V3, kJoints> at; std::array<Turned, kJoints> turn; double floor = -1e9, lying = 0; }; // a pose; nothing goes below `floor`; `lying` 1: what is loose falls flat

/** One surface of a body, at rest, and which joints each of its vertices follows. */
struct Hide {
  Surface surface = Surface::Cloth;
  Buffer rest;                          // UV0 in repeats of the surface
  struct Pull { uint8_t joint[4]; float share[4]; };
  std::vector<Pull> pulls;              // one a vertex
};

struct Body {
  beast::Kind kind = beast::Kind::Faceling;
  Skeleton bones;
  std::vector<Hide> hides;
  size_t Verts() const { size_t n = 0; for (const Hide& h : hides) n += h.rest.Verts(); return n; }
};

/**
 * What one creature looks like. A skin-stealer has two bodies: `bare` false for the person it seems to be, true for what
 * is inside. `detail`: 1 as it is meant, 2 for half as fine.
 */
Body BuildBody(beast::Kind kind, uint32_t look, bool bare, double detail = 1);

/** How it holds itself now, at (0, 0, 0); the game puts it where it is. `t`: s, for breath and the like. */
Limbs PoseOf(const Body& body, const beast::Beast& b, double t);

/** One surface in that pose. Only places and normals change (and, on a smiler, how much of it is to be seen). */
void Move(const Hide& hide, const Limbs& pose, const Skeleton& bones, Buffer& out);

/** A skin-stealer coming out: how much of the person is left standing (1 to 0), and how far what was in it has come up (0 to 1). */
double PersonLeft(double bare);
double RisenOut(double bare);
/** The same as how a body is drawn out: `high` along its height and `wide` across, and moved up by `up` m. Not there at all: `high` 0. */
struct Drawn { double high = 1, wide = 1, up = 0; };
Drawn DrawnOut(double bare, bool inside);

/** The creature as it is now, where it is, all of it (pictures, tests). */
Piece BeastPiece(const Body& body, const Body* inside, const beast::Beast& b, double t, double floor = 0);

} // namespace mesh
} // namespace yr
