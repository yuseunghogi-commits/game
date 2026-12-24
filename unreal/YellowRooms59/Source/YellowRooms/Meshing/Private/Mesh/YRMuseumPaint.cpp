// The pictures of Level 12. Each is painted from the museum's own meshes: what one sees through the canvas from half its
// width away is drawn small, lit as those rooms are, and laid down in patches of colour, small ones where something
// ends and large ones where nothing does. So whoever walks into a picture finds the room it showed, and a room that is
// changed is changed in its picture.
#include "Mesh/YRMuseumMesh.h"

#include "Core/YRRng.h"
#include "YRDressing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <mutex>

namespace yr {
namespace mesh {

using namespace parts;
using namespace museum;
using plan::P2;
using Light = glow::V3;

namespace {

constexpr double kFineEach = 1 / 160.0, kHeldEach = 1 / 80.0, kSmallEach = 1 / 40.0; // m of canvas between two samples
constexpr Light kOil{.748, .735, .701};                       // what the texture of the paint lets through

/** What a surface looks like from afar: the mean of its texture. Nothing: it is not painted. */
bool MeanOf(Surface s, Tint* t) {
  switch (s) {
  case Surface::ConcreteFloor: *t = {.255f, .247f, .227f}; return true;
  case Surface::ConcreteWall: *t = {.398f, .387f, .363f}; return true;
  case Surface::ConcreteCeiling: *t = {.387f, .377f, .347f}; return true;
  case Surface::Metal: *t = {.431f, .440f, .422f}; return true;
  case Surface::Timber: *t = {.306f, .220f, .128f}; return true;
  case Surface::BlockWall: *t = {.442f, .432f, .402f}; return true;
  case Surface::BellPaper: *t = {.568f, .539f, .474f}; return true;
  case Surface::Panelling: *t = {.412f, .332f, .258f}; return true;
  case Surface::Parquet: *t = {.413f, .263f, .132f}; return true;
  case Surface::Wood: *t = {.407f, .335f, .262f}; return true;
  case Surface::Plaster: *t = {.674f, .661f, .625f}; return true;
  case Surface::Cloth: *t = {.570f, .549f, .518f}; return true;
  case Surface::WovenCarpet: *t = {.150f, .133f, .101f}; return true;
  case Surface::Terrazzo: *t = {.471f, .434f, .379f}; return true;
  case Surface::LimeWall: *t = {.678f, .682f, .641f}; return true;
  case Surface::MossBed: *t = {.177f, .200f, .049f}; return true;
  case Surface::Slab: *t = {.742f, .735f, .695f}; return true;
  case Surface::Damask: *t = {.600f, .590f, .570f}; return true;
  case Surface::Gloss: case Surface::CarTrim: *t = {.9f, .9f, .9f}; return true;
  case Surface::ShadeGlass: *t = {.80f, .66f, .46f}; return true;
  case Surface::WindowGlass: *t = {.565f, .555f, .525f}; return true;
  case Surface::HoleDark: *t = {.01f, .01f, .01f}; return true;
  default: return false;
  }
}

struct Corner { V3 p, n; Tint c; };
struct Tri { Corner v[3]; bool glows = false; int hook = -1; /* a picture: c holds where on it */ };

double Smoothly(double t) { return t * t * (3 - 2 * t); }
double Noise(double x, double y, uint32_t salt) {
  const double i = std::floor(x), j = std::floor(y), u = Smoothly(x - i), v = Smoothly(y - j);
  const auto h = [&](double a, double b) { return Hash01(a, b, salt); };
  return (h(i, j) * (1 - u) + h(i + 1, j) * u) * (1 - v) + (h(i, j + 1) * (1 - u) + h(i + 1, j + 1) * u) * v;
}

/** The eye behind a canvas, and what it sees through it. */
struct Sight {
  V3 eye, f, r;
  double near, half, low, high;
  Sight(const View& v, const Size& z) : eye{v.at.x, kEye, v.at.z}, near(z.Near()), half(z.w / 2), low(z.y0 - kEye), high(z.y1 - kEye) {
    const P2 d = plan::Facing(v.yaw), a = plan::Left(d);
    f = {d.x, 0, d.z};
    r = {a.x, 0, a.z};
  }
  /** To the right, up, and ahead. */
  V3 Of(V3 p) const { const V3 e = Sub(p, eye); return {Dot(e, r), e.y, Dot(e, f)}; }
  V3 Way(double x, double y) const { return {f.x * near + r.x * x, y, f.z * near + r.z * x}; }
  /** Is all of it beside what can be seen? */
  bool Beside(const V3 (&q)[3]) const {
    const auto all = [&](auto out) { return out(q[0]) && out(q[1]) && out(q[2]); };
    return all([](V3 o) { return o.z < .05; }) || all([&](V3 o) { return o.x * near > half * o.z; }) || all([&](V3 o) { return -o.x * near > half * o.z; }) ||
           all([&](V3 o) { return o.y * near > high * o.z; }) || all([&](V3 o) { return o.y * near < low * o.z; });
  }
};

/** What is seen at each of (w + 1) x (h + 1) points of a canvas, from its upper left corner. */
struct Seen {
  int w = 0, h = 0;
  std::vector<Tri> tris;
  std::vector<int> what;      // by point: a triangle, -1 for the sky
  std::vector<float> depth;   // one over how far
  size_t At(int i, int j) const { return static_cast<size_t>(j * (w + 1) + i); }

  void Draw(const Sight& s) {
    const size_t n = static_cast<size_t>((w + 1) * (h + 1));
    what.assign(n, -1);
    depth.assign(n, 0);
    const double ex = w / (2 * s.half), ey = h / (s.high - s.low);
    for (size_t t = 0; t < tris.size(); ++t) {
      V3 q[3];
      for (int k = 0; k < 3; ++k) q[k] = s.Of(tris[t].v[k].p);
      // what comes nearer than the eye is cut off
      std::vector<V3>& cut = cut_;
      cut.clear();
      for (int k = 0; k < 3; ++k) {
        const V3 a = q[k], b = q[(k + 1) % 3];
        constexpr double least = .06;
        if (a.z >= least) cut.push_back(a);
        if ((a.z >= least) != (b.z >= least)) { const double m = (least - a.z) / (b.z - a.z); cut.push_back({a.x + (b.x - a.x) * m, a.y + (b.y - a.y) * m, least}); }
      }
      if (cut.size() < 3) continue;
      for (V3& a : cut) a = {(a.x * s.near / a.z + s.half) * ex, (s.high - a.y * s.near / a.z) * ey, 1 / a.z};
      for (size_t k = 1; k + 1 < cut.size(); ++k) Fill(cut[0], cut[k], cut[k + 1], static_cast<int>(t));
    }
  }

private:
  std::vector<V3> cut_;
  void Fill(V3 a, V3 b, V3 c, int t) {
    const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::fabs(area) < 1e-9) return;
    const int y0 = std::max(0, static_cast<int>(std::ceil(std::min(a.y, std::min(b.y, c.y))))), y1 = std::min(h, static_cast<int>(std::floor(std::max(a.y, std::max(b.y, c.y)))));
    const int x0 = std::max(0, static_cast<int>(std::ceil(std::min(a.x, std::min(b.x, c.x))))), x1 = std::min(w, static_cast<int>(std::floor(std::max(a.x, std::max(b.x, c.x)))));
    for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i) {
      const double u = ((b.x - i) * (c.y - j) - (b.y - j) * (c.x - i)) / area, v = ((c.x - i) * (a.y - j) - (c.y - j) * (a.x - i)) / area, k = 1 - u - v;
      if (u < -1e-9 || v < -1e-9 || k < -1e-9) continue;
      const float z = static_cast<float>(a.z * u + b.z * v + c.z * k);
      const size_t at = At(i, j);
      if (z > depth[at]) { depth[at] = z; what[at] = t; }
    }
  }
};

/** A small picture, for others to show. */
struct Small {
  int w = 0, h = 0;
  std::vector<Light> c;
  Light At(double u, double v) const { // 0..1 from the upper left
    const double x = std::max(0.0, std::min(1.0, u)) * w, y = std::max(0.0, std::min(1.0, v)) * h;
    const int i = std::min(w - 1, static_cast<int>(x)), j = std::min(h - 1, static_cast<int>(y));
    const double a = x - i, b = y - j;
    const auto o = [&](int k, int l) { return c[static_cast<size_t>(l * (w + 1) + k)]; };
    return (o(i, j) * (1 - a) + o(i + 1, j) * a) * (1 - b) + (o(i, j + 1) * (1 - a) + o(i + 1, j + 1) * a) * b;
  }
};

/** The shape of a room on a plate: where one can go in and out it is open. */
void Plate(Piece& p, const Base& b, const Level& L, const View& v) {
  Writer g = W(p, Surface::Gloss), k = W(p, Surface::Gloss);
  Paint(g, {.66f, .50f, .22f});
  Paint(k, {.05f, .04f, .03f});
  Bar(g, b, -.085, -.045, 0, .085, .045, .004, false, 16);
  const int shape = v.room >= 0 ? L.rooms[static_cast<size_t>(v.room)].shape : L.map.FloorAt(v.at);
  if (shape < 0) return;
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  const P2 f = plan::Facing(v.yaw), r = plan::Left(f); // as one stands in it: ahead is up
  const auto on = [&](P2 q) { return P2{Dot(q, r), Dot(q, f)}; };
  for (P2 q : L.map.shapes[static_cast<size_t>(shape)].p) { const P2 o = on(q); x0 = std::min(x0, o.x); x1 = std::max(x1, o.x); y0 = std::min(y0, o.z); y1 = std::max(y1, o.z); }
  const double s = std::min(.150 / (x1 - x0), .076 / (y1 - y0));
  const auto At = [&](P2 q) { const P2 o = on(q); return b.At((o.x - (x0 + x1) / 2) * s, (o.z - (y0 + y1) / 2) * s, .0046); };
  for (const plan::Side& e : L.map.sides) {
    if (e.shape != shape || e.y0 > 0) continue;
    const V3 a = At(e.a), c = At(e.b), d = Norm(Sub(c, a)), n = Cross(b.z, d);
    if (Dot(Sub(c, a), Sub(c, a)) < 1e-10) continue;
    const V3 q[4] = {Add(Add(a, n, -.0011), d, -.0011), Add(Add(c, n, -.0011), d, .0011), Add(Add(c, n, .0011), d, .0011), Add(Add(a, n, .0011), d, -.0011)};
    Face(k, q, b.z, {0, 0, .01, 0, .01, .01, 0, .01}, {1, 1, 1, 1});
  }
}

} // namespace

Piece BuildFrame(int frame) {
  Piece p;
  Base b; // the paint lies at z = 0, the wall at -kDeep, and an eye at y = 0
  const double u = kPicture.w / 2, y0 = kPicture.y0 - kEye, y1 = kPicture.y1 - kEye, back = -kDeep + .004;
  const auto Of = [&](Surface s, Tint t, double k = 1) { Writer w = W(p, s); Paint(w, t, k); return w; };
  constexpr Tint gold{.72f, .50f, .19f}, old{.46f, .31f, .12f}, black{.055f, .045f, .04f}, oak{.42f, .27f, .15f};
  const auto Round4 = [&](Writer& w, double in, double out, double z0, double z1) { // a rail all the way round
    Bar(w, b, -u - out, y1 + in, z0, u + out, y1 + out, z1, false, 0);
    Bar(w, b, -u - out, y0 - out, z0, u + out, y0 - in, z1, false, 0);
    Bar(w, b, -u - out, y0 - in, z0, -u - in, y1 + in, z1, true, 4 | 8);
    Bar(w, b, u + in, y0 - in, z0, u + out, y1 + in, z1, true, 4 | 8);
  };
  const auto Beads = [&](Writer& w, double at, double each, double r, double z) { // let into the rail up to their middle
    constexpr int kRound = 9, kUp = 3;
    const auto Bead = [&](double x, double y) {
      for (int j = 0; j <= kUp; ++j) for (int i = 0; i <= kRound; ++i) {
        const double t = 2 * kPi * i / kRound, e = kPi / 2 * j / kUp, c = j < kUp ? std::cos(e) : 0, s = std::sin(e);
        const V3 n = b.Dir(c * std::cos(t), c * std::sin(t), s);
        w.Push(Add(b.At(x, y, z), n, r), n, r * t, r * e);
      }
      w.Net(kRound + 1, kUp + 1);
    };
    const double a = u + at, c0 = y0 - at, c1 = y1 + at;
    const int n = static_cast<int>(2 * a / each), m = static_cast<int>((c1 - c0) / each);
    for (int k = 0; k < n; ++k) for (double y : {c0, c1}) Bead(-a + 2 * a * (k + .5) / n, y);
    for (int k = 0; k < m; ++k) for (double x : {-a, a}) Bead(x, c0 + (c1 - c0) * (k + .5) / m);
  };
  // behind: a wedge frame with raw canvas on it, and a wire
  Writer t = Of(Surface::Timber, {.70f, .57f, .38f}), c = Of(Surface::Cloth, {.62f, .55f, .42f}), wire = Of(Surface::Metal, {.5f, .5f, .5f});
  Round4(t, -.06, 0, back, -.008);
  Bar(t, b, -u + .06, -.03 + (y0 + y1) / 2, back, u - .06, .03 + (y0 + y1) / 2, -.012, false, 0);
  Bar(c, b, -u, y0, -.007, u, y1, -.004, false, 63 & ~16);
  Tube(wire, b.At(-u + .05, y1 - .42, back - .002), b.At(0, y1 - .30, back - .004), .0018, .0018, 4);
  Tube(wire, b.At(0, y1 - .30, back - .004), b.At(u - .05, y1 - .42, back - .002), .0018, .0018, 4);
  switch (frame) {
  case 0: { Writer g = Of(Surface::Gloss, gold), d = Of(Surface::Gloss, old); Round4(d, 0, .012, back, .012); Round4(g, .012, .035, back, .022); Round4(d, .035, .085, back, .014); Round4(g, .085, .115, back, .045); Beads(g, .060, .05, .017, .014); break; }
  case 1: { Writer g = Of(Surface::Wood, black, 3), d = Of(Surface::Gloss, black); Round4(d, 0, .02, back, .010); Round4(g, .02, .07, back, .022); Round4(d, .07, .10, back, .036); break; }
  case 2: { Writer g = Of(Surface::Wood, oak), d = Of(Surface::Gloss, gold); Round4(d, 0, .014, back, .008); Round4(g, .014, .095, back, .026); break; }
  case 3: {
    Writer g = Of(Surface::Gloss, gold), d = Of(Surface::Gloss, old);
    Round4(g, 0, .016, back, .010); Round4(d, .016, .06, back, .024); Round4(g, .06, .105, back, .034);
    for (double x : {-1.0, 1.0}) for (double y : {y0 - .055, y1 + .055}) { const double m = x * (u + .055); Bar(g, b, m - .062, y - .062, back, m + .062, y + .062, .044, false, 0); Ball(d, b.At(m, y, .044), .030, 9, 5); }
    break;
  }
  case 4: { Writer g = Of(Surface::Gloss, black), d = Of(Surface::Gloss, gold); Round4(d, 0, .012, back, .010); Round4(g, .012, .085, back, .018); Round4(d, .085, .100, back, .030); break; }
  default: { Writer g = Of(Surface::Cloth, {.78f, .74f, .64f}); Round4(g, 0, .006, back, -.001); break; }
  }
  return p;
}

std::vector<int> HooksIn(const Level& L, const View& v, const Size& size) {
  std::vector<int> out;
  const Sight s(v, size);
  for (size_t k = 0; k < L.hooks.size(); ++k) {
    const Hook& h = L.hooks[k];
    const P2 e = h.at - v.at;
    const double l = plan::Length(e);
    if (l > 34 || l < .3 || Dot(e, h.n) > -.04 * l) continue;
    const P2 a = plan::Left(h.n) * (SizeOf(h.mural).w / 2);
    const V3 q[3] = {s.Of({h.at.x + a.x, 1.4, h.at.z + a.z}), s.Of({h.at.x, 1.45, h.at.z}), s.Of({h.at.x - a.x, 1.5, h.at.z - a.z})};
    if (s.Beside(q)) continue;
    bool any = false;
    for (double t : {0.0, -.9, .9}) any = any || L.map.Sees(v.at, h.at + h.n * .12 + a * t);
    if (any) out.push_back(static_cast<int>(k));
  }
  return out;
}

struct Painter::Inner {
  const Level& L;
  const glow::Field& field;
  Outlook outlook;
  std::array<Piece, kFrames> frames;
  mutable std::mutex lock;
  mutable std::vector<std::shared_ptr<const Small>> small; // by picture; the canvas as it was seen last
  mutable View canvas;

  Inner(const Level& l, const glow::Field& f) : L(l), field(f), outlook(l), small(l.pictures.size()) { for (int k = 0; k < kFrames; ++k) frames[static_cast<size_t>(k)] = BuildFrame(k); }

  const View& ViewOf(const Shot& s, int picture) const { return picture == L.Canvas() ? s.canvas : L.pictures[static_cast<size_t>(picture)].view; }

  static void Take(std::vector<Tri>& out, const Piece& p, const Sight& s, double least, const Base* at = nullptr) {
    for (int k = 0; k < kSurfaces; ++k) {
      const Buffer& b = p.surf[static_cast<size_t>(k)];
      Tint mean;
      if (b.Empty() || !MeanOf(static_cast<Surface>(k), &mean)) continue;
      const Surface what = static_cast<Surface>(k);
      const bool lens = IsLens(what), glows = lens || what == Surface::WindowGlass;
      for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
        Tri o;
        V3 q[3];
        for (size_t i = 0; i < 3; ++i) {
          const size_t v = b.idx[t + i];
          V3 a{b.pos[v * 3], b.pos[v * 3 + 1], b.pos[v * 3 + 2]}, n{b.nrm[v * 3], b.nrm[v * 3 + 1], b.nrm[v * 3 + 2]};
          if (at) { a = at->At(a.x, a.y, a.z); n = at->Dir(n.x, n.y, n.z); }
          o.v[i].p = a;
          q[i] = s.Of(a);
          o.v[i].n = n;
          const float red = b.col[v * 4];
          o.v[i].c = lens ? Tint{red * mean.r, red * mean.g, red * mean.b} : Tint{red * mean.r, b.col[v * 4 + 1] * mean.g, b.col[v * 4 + 2] * mean.b};
        }
        if (s.Beside(q)) continue;
        // turned away, or too small to be painted
        const V3 e = Sub(q[1], q[0]), g = Sub(q[2], q[0]), n = Cross(e, g);
        const V3 mean3{(o.v[0].n.x + o.v[1].n.x + o.v[2].n.x), (o.v[0].n.y + o.v[1].n.y + o.v[2].n.y), (o.v[0].n.z + o.v[1].n.z + o.v[2].n.z)};
        if (Dot(mean3, Sub(o.v[0].p, s.eye)) > 0 && Dot(mean3, Sub(o.v[1].p, s.eye)) > 0 && Dot(mean3, Sub(o.v[2].p, s.eye)) > 0) continue;
        const double far = std::max(.1, std::min(q[0].z, std::min(q[1].z, q[2].z)));
        if (Dot(n, n) < std::pow(least * far / s.near, 4) * .25) continue;
        o.glows = glows;
        out.push_back(o);
      }
    }
  }
  /** All that is seen from there; with pictures on the walls, if a `shot` says which. */
  void Look(const View& v, const Sight& s, double each, const Shot* shot, Seen& out) const {
    out.w = std::max(8, static_cast<int>(std::lround(2 * s.half / each / 8)) * 8);
    out.h = std::max(8, static_cast<int>(std::lround((s.high - s.low) / each / 8)) * 8);
    for (int k : outlook.From(v.at, 2, 60)) {
      const plan::Chunk& c = L.map.chunks[static_cast<size_t>(k)];
      const V3 q[4] = {s.Of({c.x0, 0, c.z0}), s.Of({c.x1, 0, c.z0}), s.Of({c.x1, 0, c.z1}), s.Of({c.x0, 0, c.z1})};
      bool behind = true, left = true, right = true;
      for (const V3& e : q) { behind = behind && e.z < 0; left = left && -e.x * s.near > s.half * e.z; right = right && e.x * s.near > s.half * e.z; }
      if (behind || left || right) continue;
      const ChunkBuild all = BuildMuseumChunk(L, k);
      Take(out.tris, all.main, s, each * .6);
    }
    if (shot) for (int k : HooksIn(L, v, {2 * s.half, s.low + kEye, s.high + kEye})) {
      const int picture = shot->on[static_cast<size_t>(k)];
      if (picture < 0) continue;
      const Hook& h = L.hooks[static_cast<size_t>(k)];
      const Size& z = SizeOf(h.mural);
      const Base b = parts::Hanging(h.at + h.n * kDeep, kEye, h.n);
      if (!h.mural) Take(out.tris, frames[static_cast<size_t>(L.pictures[static_cast<size_t>(picture)].frame)], s, each * .6, &b);
      const V3 c[4] = {b.At(-z.w / 2, z.y1 - kEye, .002), b.At(z.w / 2, z.y1 - kEye, .002), b.At(z.w / 2, z.y0 - kEye, .002), b.At(-z.w / 2, z.y0 - kEye, .002)};
      static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
      const bool blank = picture == L.Canvas() && !shot->painted;
      for (int t = 0; t < 2; ++t) {
        Tri o;
        o.hook = blank ? -1 : k;
        for (int i = 0; i < 3; ++i) { const int j = i ? t + i : 0; o.v[i] = {c[j], b.z, blank ? Tint{.80f, .78f, .72f} : Tint{uv[j][0], uv[j][1], 0}}; }
        out.tris.push_back(o);
      }
    }
    out.Draw(s);
  }
  /** What a triangle is like where a ray meets it. */
  static Corner Meet(const Tri& t, V3 eye, V3 d) {
    const V3 e = Sub(t.v[1].p, t.v[0].p), g = Sub(t.v[2].p, t.v[0].p), n = Cross(e, g), o = Sub(eye, t.v[0].p);
    const double by = Dot(n, d);
    double u = 0, v = 0, k = 0;
    if (std::fabs(by) > 1e-15) { k = -Dot(n, o) / by; const V3 q = Add(o, d, k); const double a = Dot(n, n); u = Dot(Cross(q, g), n) / a; v = Dot(Cross(e, q), n) / a; }
    u = std::max(0.0, std::min(1.0, u));
    v = std::max(0.0, std::min(1.0 - u, v));
    const double w = 1 - u - v;
    Corner c;
    const auto mix = [&](double a, double b, double f) { return a * w + b * u + f * v; };
    c.p = {mix(t.v[0].p.x, t.v[1].p.x, t.v[2].p.x), mix(t.v[0].p.y, t.v[1].p.y, t.v[2].p.y), mix(t.v[0].p.z, t.v[1].p.z, t.v[2].p.z)};
    c.n = Norm({mix(t.v[0].n.x, t.v[1].n.x, t.v[2].n.x), mix(t.v[0].n.y, t.v[1].n.y, t.v[2].n.y), mix(t.v[0].n.z, t.v[1].n.z, t.v[2].n.z)});
    c.c = {static_cast<float>(mix(t.v[0].c.r, t.v[1].c.r, t.v[2].c.r)), static_cast<float>(mix(t.v[0].c.g, t.v[1].c.g, t.v[2].c.g)), static_cast<float>(mix(t.v[0].c.b, t.v[1].c.b, t.v[2].c.b))};
    return c;
  }
  /** As bright as it is there. */
  Light Colour(const Seen& g, const Sight& s, int i, int j, glow::Probes& air, const std::map<int, std::shared_ptr<const Small>>& other) const {
    const V3 d = s.Way(-s.half + 2 * s.half * i / g.w, s.high - (s.high - s.low) * j / g.h);
    const int t = g.what[g.At(i, j)];
    if (t < 0) { const V3 e = Norm(d); return field.sky * (.7 + .3 * std::max(0.0, e.y)); }
    const Tri& o = g.tris[static_cast<size_t>(t)];
    const Corner c = Meet(o, s.eye, d);
    if (o.hook >= 0) { const auto it = other.find(o.hook); return it == other.end() ? Light{3, 3, 3} : it->second->At(c.c.r, c.c.g); }
    if (o.glows) return {c.c.r * kMuseumLens, c.c.g * kMuseumLens, c.c.b * kMuseumLens};
    const glow::V3 p{c.p.x + c.n.x * .004, c.p.y + c.n.y * .004, c.p.z + c.n.z * .004}, n{c.n.x, c.n.y, c.n.z};
    const Light l = air.All(p, n, kMuseumMore);
    return {l.x * c.c.r, l.y * c.c.g, l.z * c.c.b};
  }
  std::shared_ptr<const Small> Tiny(const View& v, const Size& z) const {
    const Sight s(v, z);
    Seen g;
    Look(v, s, kSmallEach, nullptr, g);
    auto out = std::make_shared<Small>();
    out->w = g.w;
    out->h = g.h;
    glow::Probes air(field);
    for (int j = 0; j <= g.h; ++j) for (int i = 0; i <= g.w; ++i) out->c.push_back(Colour(g, s, i, j, air, {}));
    return out;
  }
  /** What hangs at a hook, small. */
  std::shared_ptr<const Small> Known(int picture, const Shot& shot, const Size& z) const {
    const View v = ViewOf(shot, picture);
    const bool own = picture == L.Canvas();
    {
      const std::lock_guard<std::mutex> guard(lock);
      const auto& have = small[static_cast<size_t>(picture)];
      if (have && (!own || (plan::Length(canvas.at - v.at) < 1e-9 && std::fabs(canvas.yaw - v.yaw) < 1e-12))) return have;
    }
    const std::shared_ptr<const Small> made = Tiny(v, z);
    const std::lock_guard<std::mutex> guard(lock);
    small[static_cast<size_t>(picture)] = made;
    if (own) canvas = v;
    return made;
  }

  /** The paint, on a plane of `b`: x to the right, y up from the height of an eye. */
  void Paint_(Piece& p, const Base& b, const View& v, const Size& z, const Shot* shot, double each, bool ragged) const {
    const Sight s(v, z);
    Seen g;
    Look(v, s, each, shot, g);
    std::map<int, std::shared_ptr<const Small>> other;
    if (shot) for (const Tri& t : g.tris) if (t.hook >= 0 && !other.count(t.hook)) other[t.hook] = nullptr;
    for (auto& o : other) { const int picture = shot->on[static_cast<size_t>(o.first)]; o.second = Known(picture, *shot, SizeOf(L.pictures[static_cast<size_t>(picture)].mural)); }
    const int w = g.w, h = g.h;
    // the hand is not quite steady
    const double shake = std::min(1.3, .008 / each);
    const auto from = [&](int i, int j) {
      const double x = i * each, y = j * each;
      const int a = i + static_cast<int>(std::lround((Noise(x * 11, y * 11, 71) - .5) * 2 * shake)), c = j + static_cast<int>(std::lround((Noise(x * 11 + 9, y * 11, 72) - .5) * 2 * shake));
      return P2{static_cast<double>(std::max(0, std::min(w, a))), static_cast<double>(std::max(0, std::min(h, c)))};
    };
    // how much changes within each patch: by what lies there and how it stands, before any light is worked out
    std::vector<std::array<float, 3>> tone(static_cast<size_t>((w + 1) * (h + 1)));
    for (int j = 0; j <= h; ++j) for (int i = 0; i <= w; ++i) {
      const P2 q = from(i, j);
      const int a = static_cast<int>(q.x), c = static_cast<int>(q.z), t = g.what[g.At(a, c)];
      std::array<float, 3>& o = tone[g.At(i, j)];
      if (t < 0) { o = {.8f, .85f, .9f}; continue; }
      const Tri& r = g.tris[static_cast<size_t>(t)];
      const Corner m = Meet(r, s.eye, s.Way(-s.half + 2 * s.half * a / w, s.high - (s.high - s.low) * c / h));
      const auto eye = [](double x) { return static_cast<float>(std::pow(std::max(0.0, std::min(1.4, x)), .45)); };
      if (r.hook >= 0) { const Light l = other[r.hook]->At(m.c.r, m.c.g); o = {eye(l.x / 58), eye(l.y / 58), eye(l.z / 58)}; continue; }
      const double k = r.glows ? 1.2 : .50 + .16 * m.n.y + .10 * (m.n.x * s.r.x + m.n.z * s.r.z) - .06 * (m.n.x * s.f.x + m.n.z * s.f.z);
      o = {eye(m.c.r * k), eye(m.c.g * k), eye(m.c.b * k)};
    }
    constexpr int kLevels = 4; // 8, 4, 2 and 1 samples wide
    std::vector<float> spread[kLevels]; // by patch of that width
    {
      std::vector<std::array<float, 6>> last;
      for (int l = 0; l < kLevels; ++l) {
        const int e = 1 << l, nw = w / e, nh = h / e;
        std::vector<std::array<float, 6>> now(static_cast<size_t>(nw * nh));
        for (int j = 0; j < nh; ++j) for (int i = 0; i < nw; ++i) {
          std::array<float, 6> r{9, 9, 9, -9, -9, -9};
          for (int q = 0; q < 4; ++q) {
            const int x = i * (l ? 2 : 1) + (q & 1), y = j * (l ? 2 : 1) + (q >> 1);
            if (l) { const auto& o = last[static_cast<size_t>(y * (nw * 2) + x)]; for (size_t a = 0; a < 3; ++a) { r[a] = std::min(r[a], o[a]); r[a + 3] = std::max(r[a + 3], o[a + 3]); } }
            else { const auto& o = tone[g.At(x, y)]; for (size_t a = 0; a < 3; ++a) { r[a] = std::min(r[a], o[a]); r[a + 3] = std::max(r[a + 3], o[a]); } }
          }
          now[static_cast<size_t>(j * nw + i)] = r;
          spread[l].push_back(std::max(r[3] - r[0], std::max(r[4] - r[1], r[5] - r[2])));
        }
        last.swap(now);
      }
    }
    struct Patch { int i, j, e; };
    std::vector<Patch> all;
    const auto Edge = [&](double x, double y) { return .012 + .075 * Noise(x * 7, y * 7, 73) * Noise(x * 23, y * 23, 74); }; // a mural ends where the paint has come off
    const auto In = [&](double i, double j) { const double x = i * each, y = j * each; return std::min(std::min(x, w * each - x), std::min(y, h * each - y)) - Edge(x, y); };
    double much = 1;
    for (int round = 0; round < 7; ++round, much *= 1.3) {
      all.clear();
      const double least[kLevels] = {1e9, .17 * much, .055 * much, .032 * much};
      const std::function<void(int, int, int)> cut = [&](int i, int j, int l) {
        const int e = 1 << l;
        const double middle = ragged ? In((i + .5) * e, (j + .5) * e) : 1;
        const bool frayed = l > 1 && std::fabs(middle) < e * each * 1.2 + .01;
        if (l && (frayed || static_cast<double>(spread[l][static_cast<size_t>(j * (w / e) + i)]) > least[l])) { for (int q = 0; q < 4; ++q) cut(i * 2 + (q & 1), j * 2 + (q >> 1), l - 1); return; }
        if (middle > 0) all.push_back({i * e, j * e, e});
      };
      for (int j = 0; j < h / 8; ++j) for (int i = 0; i < w / 8; ++i) cut(i, j, 3);
      if (all.size() < (ragged ? 7500u : 5200u)) break;
    }
    // corners are shared, so that nothing shows between two patches
    std::vector<int> corner(static_cast<size_t>((w + 1) * (h + 1)), -1);
    for (const Patch& o : all) for (int q = 0; q < 4; ++q) corner[g.At(o.i + (q & 1) * o.e, o.j + (q >> 1) * o.e)] = -2;
    Writer paint = W(p, Surface::Oil);
    Buffer& out = paint.b;
    glow::Probes air(field);
    const auto At = [&](int i, int j) {
      int& k = corner[g.At(i, j)];
      if (k >= 0) return static_cast<uint32_t>(k);
      k = static_cast<int>(out.Verts());
      const P2 q = from(i, j);
      const double x = i * each, y = j * each;
      Light l = Colour(g, s, static_cast<int>(q.x), static_cast<int>(q.z), air, other) * (1 + .11 * (Noise(x * 34, y * 90, 75) - .5) + .07 * (Noise(x * 9, y * 9, 76) - .5));
      l = {l.x / kOil.x, l.y / kOil.y, l.z / kOil.z};
      paint.Push(b.At(-s.half + 2 * s.half * i / w, s.high - (s.high - s.low) * j / h, 0), b.z, x, y);
      out.sun.insert(out.sun.end(), {static_cast<float>(l.x), static_cast<float>(l.y), static_cast<float>(l.z), 0.f});
      out.way.insert(out.way.end(), {static_cast<float>(b.y.x * .3), static_cast<float>(b.y.y * .3), static_cast<float>(b.y.z * .3)}); // the lamp over it brings out its brush strokes
      return static_cast<uint32_t>(k);
    };
    std::vector<uint32_t> ring;
    for (const Patch& o : all) {
      ring.clear();
      const auto maybe = [&](int i, int j) { if (corner[g.At(i, j)] != -1) ring.push_back(At(i, j)); };
      for (int k = 0; k < o.e; ++k) maybe(o.i + k, o.j);
      for (int k = 0; k < o.e; ++k) maybe(o.i + o.e, o.j + k);
      for (int k = 0; k < o.e; ++k) maybe(o.i + o.e - k, o.j + o.e);
      for (int k = 0; k < o.e; ++k) maybe(o.i, o.j + o.e - k);
      // from the upper left and on round to the right: seen from in front that is the wrong way about
      if (ring.size() == 4) { out.idx.insert(out.idx.end(), {ring[0], ring[2], ring[1], ring[0], ring[3], ring[2]}); continue; }
      const uint32_t m = At(o.i + o.e / 2, o.j + o.e / 2);
      for (size_t k = 0; k < ring.size(); ++k) out.idx.insert(out.idx.end(), {m, ring[(k + 1) % ring.size()], ring[k]});
    }
  }
  void Blank_(Piece& p, const Base& b, const Size& z) const { Writer w = W(p, Surface::Cloth); parts::Paint(w, {1.f, .99f, .93f}); Bar(w, b, -z.w / 2, z.y0 - kEye, -.004, z.w / 2, z.y1 - kEye, 0, false, 63 & ~32); }
};

Painter::Painter(const Level& level, const glow::Field& field) : in_(new Inner(level, field)) {}
Painter::~Painter() { delete in_; }

Piece Painter::At(int hook, const Shot& shot, bool fine) const {
  Piece p;
  const Level& L = in_->L;
  const Hook& h = L.hooks[static_cast<size_t>(hook)];
  const int picture = shot.on[static_cast<size_t>(hook)];
  if (picture < 0) return p;
  const Size& z = SizeOf(h.mural);
  const Base b = parts::Hanging(h.at + h.n * kDeep, kEye, h.n);
  const bool own = picture == L.Canvas(), away = own && hook == L.pictures.back().home && !shot.painted; // it stood with its face to the wall
  if (h.mural) { // on a bed of plaster that is a little smaller than it
    Writer w = W(p, Surface::Plaster);
    parts::Paint(w, {.72f, .67f, .56f});
    Bar(w, b, -z.w / 2 + .05, z.y0 - kEye + .05, -kDeep, z.w / 2 - .05, z.y1 - kEye - .05, -.003, false, 16);
  } else {
    const auto add = [&](const Piece& from, const Base& at) {
      for (size_t k = 0; k < from.surf.size(); ++k) {
        const Buffer& f = from.surf[k];
        if (f.Empty()) continue;
        Buffer& to = p.surf[k];
        const uint32_t first = static_cast<uint32_t>(to.Verts());
        for (size_t v = 0; v < f.Verts(); ++v) {
          const V3 q = at.At(f.pos[v * 3], f.pos[v * 3 + 1], f.pos[v * 3 + 2]), n = at.Dir(f.nrm[v * 3], f.nrm[v * 3 + 1], f.nrm[v * 3 + 2]);
          to.pos.insert(to.pos.end(), {static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z)});
          to.nrm.insert(to.nrm.end(), {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
        }
        to.uv0.insert(to.uv0.end(), f.uv0.begin(), f.uv0.end());
        to.uv1.insert(to.uv1.end(), f.uv1.begin(), f.uv1.end());
        to.col.insert(to.col.end(), f.col.begin(), f.col.end());
        for (uint32_t i : f.idx) to.idx.push_back(first + i);
      }
    };
    Base at = b;
    if (away) { at.o = b.At(0, 0, -kDeep + .004); at.x = b.Dir(-1, 0, 0); at.z = b.Dir(0, 0, -1); }
    add(in_->frames[static_cast<size_t>(L.pictures[static_cast<size_t>(picture)].frame)], at);
    if (!own) Plate(p, b.On(0, z.y0 - kEye - .058, .030), L, in_->ViewOf(shot, picture));
    else if (!shot.painted && !away) in_->Blank_(p, b, z);
  }
  Shining how;
  how.lens = kMuseumLens;
  how.more = kMuseumMore;
  Shine(p, in_->field, how);
  if (!own || shot.painted) in_->Paint_(p, b, in_->ViewOf(shot, picture), z, shot.moved ? &shot : nullptr, fine ? kFineEach : kSmallEach, h.mural);
  return p;
}

Piece Painter::Face(int picture, const Shot& shot) const {
  Piece p;
  Base b;
  if (picture == in_->L.Canvas() && !shot.painted) { in_->Blank_(p, b, kPicture); ShineEvenly(p, {30, 28, 24}); return p; }
  in_->Paint_(p, b, in_->ViewOf(shot, picture), kPicture, nullptr, kHeldEach, false);
  return p;
}

std::vector<glow::V3> Painter::Look(const View& view, const Size& size, int w, int h) const {
  const std::shared_ptr<const Small> s = in_->Tiny(view, size);
  std::vector<glow::V3> out;
  for (int j = 0; j < h; ++j) for (int i = 0; i < w; ++i) out.push_back(s->At((i + .5) / w, (j + .5) / h));
  return out;
}

} // namespace mesh
} // namespace yr
