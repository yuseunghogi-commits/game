// Level 12, the museum of its own rooms (Core/YRMuseum.h): its shapes, its pictures, and the level itself as the game runs it.
#pragma once

#include "Core/YRMuseum.h"
#include "Mesh/YRStage.h"

namespace yr {
namespace mesh {

/** One 20 m part of the museum, and all that stays where it is: at the hooks the lamp and what a picture leaves on the wall. */
ChunkBuild BuildMuseumChunk(const museum::Level& level, int chunk);
void MuseumLight(const museum::Level& level, glow::Field& out);
/** What there is everywhere besides (Shining::more), and how bright the glass of the lamps is: painted as it is built. */
constexpr glow::V3 kMuseumMore{1.05, .95, .80};
constexpr double kMuseumLens = 62;
constexpr double kBeltEnd = -5.7; // along the store one begins in
/** Is the floor of a room wood? (For the ears.) */
bool MuseumWood(const museum::Level& level, int shape);

/** The parts of the map to be seen from a place, through the panes as well. */
class Outlook {
public:
  explicit Outlook(const museum::Level& level);
  /** Those within `near`, and those in sight within `far`. `yard`: does one look into it? */
  std::vector<int> From(plan::P2 q, double near, double far, bool* yard = nullptr) const;

private:
  const museum::Level& L;
  std::vector<int> beyond_;     // all that is seen from the yard
  std::vector<uint8_t> panes_;  // by part: has it any of the glass?
};

/** What hangs where, as a picture has to know it that shows more of them. */
struct Shot {
  std::vector<int> on;   // by hook: a picture, or -1
  museum::View canvas;
  bool painted = false;
  bool moved = false;    // before that no picture shows another
};
/** The hooks that can be seen in a view, through what is its canvas. */
std::vector<int> HooksIn(const museum::Level& level, const museum::View& view, const museum::Size& size);

/** Paints the rooms of a museum: what one sees through the canvas from half its width away, as it is lit there. */
class Painter {
public:
  Painter(const museum::Level& level, const glow::Field& field);
  ~Painter();
  /** All that hangs at a hook: the picture there with its frame. `fine`: for whoever comes near. */
  Piece At(int hook, const Shot& shot, bool fine) const;
  /** A picture by itself, for whoever carries it: the paint at z = 0 and looking along +z, its middle at the height of an eye. */
  Piece Face(int picture, const Shot& shot) const;
  /** The colours of a view, `w` x `h` of them from the top left, for the tests and to look at. */
  std::vector<glow::V3> Look(const museum::View& view, const museum::Size& size, int w, int h) const;

private:
  struct Inner;
  Inner* in_;
  Painter(const Painter&) = delete;
  Painter& operator=(const Painter&) = delete;
};
/** Which walls a room has, for whoever remembers it: one of the tones or, last, none of them; and their colour. */
constexpr int kWallsSeen = museum::kTones + 1;
int WallsSeen(const museum::Level& level, int room);
glow::V3 WallColour(int which);
/** The frame of a picture and its back, with nothing painted on it, as Painter::Face; 5: the canvas. */
constexpr int kFrames = 6;
Piece BuildFrame(int frame);

} // namespace mesh

namespace stage { std::unique_ptr<Stage> MakeMuseum(); }
} // namespace yr
