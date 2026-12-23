// How the floating level is put together: bricks, and what is painted on them. Private to the core.
#pragma once

#include "Core/YRDrift.h"

namespace yr {
namespace drift {

/** A box of the level. What can be seen of it is worked out once all of them are there. */
struct Brick {
  Box3 b;
  Look look[kDirs] = {Look::Blue, Look::Blue, Look::Blue, Look::Blue, Look::Blue, Look::Blue};
  int up = kUp;        // the way its textures stand
  float shade = 1;
  bool body = true;    // stops one, and light
  bool ground = true;
  bool indoors = false;
};
/** Part of the faces that look in direction `dir` inside a region, covered with something else. The latest wins. */
struct Paint { Box3 region; int dir = 0; Look look = Look::Blue; int up = kUp; float shade = 1; bool indoors = true; };

struct Rect2 { double u0 = 0, v0 = 0, u1 = 0, v1 = 0; };

class Kit {
public:
  explicit Kit(Map& m) : map(m) {}
  Map& map;
  std::vector<Brick> bricks;
  std::vector<Paint> paints;

  Brick& Add(const Box3& b, Look look, int up = kUp);
  /** In the axes of a frame: from one corner to another. */
  Brick& Add(const Frame& f, V3 a, V3 b, Look look);
  void Cover(const Frame& f, V3 a, V3 b, int dir, Look look, float shade = 1);
  /** A lit panel on a surface that faces `dir`: its middle on the surface, `along` the way it is long. */
  void Panel(V3 at, int dir, int along, double w, double d, double lumens);
  /** Bricks to solids and facets. */
  void Finish();
};

/** Join boxes that have a whole face in common. */
void Merge(std::vector<Box3>& boxes);
/** The direction in the level of a direction of a frame. */
int Along(const Frame& f, int dir);
/** Set the directions a facet's texture runs in, for a surface facing `dir` in something that stands up along `up`. */
void Lay(Facet& f, int dir, int up);
/** The six faces of a box as facets. */
Facet FaceOf(const Box3& b, int dir, int up, Look look);

} // namespace drift
} // namespace yr
