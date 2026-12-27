// What the creatures look like: people in their clothes, with a face or without one; a hound; what is in a
// skin-stealer; and the smile in the dark. After the descriptions of the Backrooms Wiki (CREDITS.md), in our own shapes.
#include "YRFigure.h"
#include "YRFlesh.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace flesh;
using drift::Cross;
using drift::Dot;
using drift::Length;
using drift::Unit;

int Skeleton::Parent(int j) {
  static const int of[kJoints] = {-1, kPelvis, kSpine, kChest, kNeck, kHead, kChest, kArmL, kForeL, kHandL, kChest, kArmR, kForeR, kHandR, kPelvis, kThighL, kShinL, kPelvis, kThighR, kShinR, kHead, kFootL, kFootR};
  return of[j];
}

namespace {
V3 Flip(V3 p, int side) { return {side < 0 ? p.x : -p.x, p.y, p.z}; }
void Set(Skeleton& s, int j, V3 at, V3 tip) { s.at[static_cast<size_t>(j)] = at; s.tip[static_cast<size_t>(j)] = tip; }
/** A limb of the left side (x < 0), and its mirror image. */
void Both(Skeleton& s, int left, V3 at, V3 tip) {
  Set(s, left, at, tip);
  Set(s, left <= kFingerL ? left + 4 : left + 3, Flip(at, 1), Flip(tip, 1));
}
void Pair(std::vector<Lump>& to, Lump l) {
  to.push_back(l);
  l.a.x = -l.a.x;
  if (l.rb >= 0) l.b.x = -l.b.x;
  to.push_back(l);
}
double Limb(V3 p, V3 a, V3 b) { const V3 ab = b - a; return Dot(p - a, ab) / Dot(ab, ab); }
/** A vertex follows that joint so much more, and whichever it followed least a little less. */
void Lend(Hide::Pull& q, int joint, float much) {
  size_t to = 0;
  for (size_t k = 1; k < 4; ++k) if (q.share[k] < q.share[to]) to = k;
  for (size_t k = 0; k < 4; ++k) if (q.joint[k] == joint) to = k;
  if (q.joint[to] != joint) { q.joint[to] = static_cast<uint8_t>(joint); q.share[to] = 0; }
  q.share[to] += much;
  float sum = 0;
  for (float f : q.share) sum += f;
  for (float& f : q.share) f /= sum;
}
/** A shoe goes with the foot, its heel as well: only its top gives way to the shin. */
void Firm(Hide& shoes, const Skeleton& s) {
  for (size_t v = 0; v < shoes.rest.Verts(); ++v) {
    const int foot = shoes.rest.pos[v * 3] < 0 ? kFootL : kFootR;
    const double high = s.at[static_cast<size_t>(foot)].y;
    const float on = static_cast<float>(Step01(high + .030, high - .010, static_cast<double>(shoes.rest.pos[v * 3 + 1])));
    if (on <= 0) continue;
    for (float& f : shoes.pulls[v].share) f *= 1 - on;
    Lend(shoes.pulls[v], foot, on);
  }
}
double Gap(V3 p, V3 a, V3 b) { const double t = std::clamp(Limb(p, a, b), 0.0, 1.0); return Length(p - a - (b - a) * t); }

/** Cloth over a limb or a trunk: creases across it, deep where it bends. */
struct Crease { V3 at, along; double deep, reach; };
double Creases(V3 p, const std::vector<Crease>& all, uint32_t salt) {
  double sum = .0016 * Noise(p * 23.0 + V3{salt * .37, 0, 0});
  for (const Crease& c : all) {
    const V3 d = p - c.at;
    const double near = Length(d) / c.reach;
    if (near > 1) continue;
    const double t = Dot(d, c.along);
    const V3 q = p * 6.0 + c.along * (t * 26 + 2.2 * Noise(p * 9.0 + V3{0, salt * .71, 0})) + V3{salt * .19, 0, 0};
    sum += c.deep * .62 * Step01(1, .15, near) * (std::pow(Ridges(q, 1), 3) * 1.7 - .65);
  }
  return sum;
}

/** Hair that grows out of an egg, follows a direction, sinks and lies on whatever is under it. */
struct Comb { double length, width, sink, stand, hang, aim; int count, steps; V3 colour; std::function<V3(V3 root, V3 out)> way; std::function<bool(V3 dir)> grows; bool tied = false; };
void Grow(Hide& to, const Shape& over, V3 at, V3 radii, const Comb& c, const Skeleton& bones, Rng& r) {
  for (int k = 0, tries = 0; k < c.count && tries < c.count * 20; ++tries) {
    const double z = r.Range(-1, 1), a = r.Range(0, 6.283185307), s = std::sqrt(1 - z * z);
    const V3 d{s * std::cos(a), z, s * std::sin(a)};
    if (!c.grows(d)) continue;
    ++k;
    Strand h;
    V3 p = at + V3{d.x * radii.x, d.y * radii.y, d.z * radii.z}, go = c.way(p, d);
    go = Unit(Unit(go - d * Dot(go, d)) + d * c.stand);
    h.out = d;
    const double len = c.length * r.Range(.72, 1.08), step = len / c.steps, lift = r.Range(.001, .0065);
    const double wild = r.Range(.05, .16), pa = r.Range(0, 99);
    for (int j = 0; j <= c.steps; ++j) {
      for (int q = 0; q < 3; ++q) {
        const double e = over.Plain(p);
        if (e > lift) break;
        const double g = .003;
        const V3 n = Unit(V3{over.Plain(p + V3{g, 0, 0}) - e, over.Plain(p + V3{0, g, 0}) - e, over.Plain(p + V3{0, 0, g}) - e});
        p = p + n * (lift - e);
        go = Unit(go - n * std::min(0.0, Dot(go, n)));
      }
      h.line.push_back(p);
      go = Unit(go + V3{0, -c.sink, 0} + V3{Noise({pa, j * .6, 0}), Noise({pa, j * .6, 7}) * .4, Noise({pa, j * .6, 14})} * wild);
      if (c.aim > 0) go = Unit(go + c.way(p, d) * c.aim);
      p = p + go * step;
    }
    h.width = c.width * r.Range(.7, 1.3);
    h.colour = c.colour * r.Range(.90, 1.10);
    h.hang = c.hang;
    h.tied = c.tied;
    AddStrand(to, h, bones);
  }
}

// ------------------------------------------------------------------ somebody

constexpr size_t kLipsOf = figure::kLips, kLidsOf = figure::kLids, kEarsOf = figure::kEars, kNailsOf = figure::kNails;

struct Person {
  double tall = 1.75, stout = 0, broad = 1;
  V3 skin{.60, .42, .32}, hair{.05, .035, .025}, top{.3, .3, .3}, legs{.1, .1, .12}, shoes{.04, .03, .03}, under{.75, .74, .70};
  int cut = 0;      // of the hair: short, long, tied up, thin
  int wear = 0;     // shirt and trousers; jacket over a shirt; long coat; skirt; woollen jumper; raincoat, shut
  bool face = false, man = true;
  std::vector<figure::Share> shape; // of the body
};

Skeleton Upright() {
  Skeleton s;
  Set(s, kPelvis, {0, .95, .01}, {0, 1.08, .01});
  Set(s, kSpine, {0, 1.09, .01}, {0, 1.24, .02});
  Set(s, kChest, {0, 1.25, .02}, {0, 1.45, .025});
  Set(s, kNeck, {0, 1.47, .025}, {0, 1.565, .010});
  Set(s, kHead, {0, 1.575, .008}, {0, 1.72, .0});
  Set(s, kJaw, {0, 1.585, -.01}, {0, 1.535, -.07});
  Both(s, kArmL, {-.170, 1.425, .025}, {-.232, 1.150, .035});
  Both(s, kForeL, {-.232, 1.150, .035}, {-.268, .905, .0});
  Both(s, kHandL, {-.268, .905, .0}, {-.280, .815, -.016});
  Both(s, kFingerL, {-.280, .815, -.016}, {-.280, .725, -.030});
  Both(s, kThighL, {-.088, .92, .005}, {-.098, .500, -.005});
  Both(s, kShinL, {-.098, .500, -.005}, {-.100, .085, .025});
  Both(s, kFootL, {-.100, .085, .025}, {-.112, .025, -.150});
  Set(s, kHang, {0, 1.60, .02}, {0, 1.3, .02});
  s.tall = 1.75;
  return s;
}

void Scale(Body& b, double k) {
  for (V3& p : b.bones.at) p = p * k;
  for (V3& p : b.bones.tip) p = p * k;
  b.bones.tall *= k;
  for (Hide& h : b.hides) for (float& f : h.rest.pos) f = static_cast<float>(f * k);
}

/** Living skin: thinner and redder where the blood is near, darker round the eyes, with spots and, on men, the shadow of a beard. */
std::function<V3(const figure::Spot&, V3)> Complexion(V3 tone, uint32_t salt, bool face, bool man) {
  return [tone, salt, face, man](const figure::Spot& s, V3 n) {
    const V3 h = s.home;
    if (s.part[figure::kTooth] > .5f) return V3{.46, .42, .33};
    const double m = Noise(h * 38.0 + V3{0, salt * .3, 0}), b = Noise(h * 9.0 + V3{salt * .7, 0, 0}), f = Noise(h * 120.0 + V3{salt * .2, 5, 0});
    V3 c = tone * (1 + .045 * m + .06 * b + .035 * f);
    const auto Near = [&h](V3 at, double r) { return std::exp(-std::pow(Length(V3{std::abs(h.x), h.y, h.z} - at) / r, 2)); };
    const double light = std::clamp((tone.x - .15) / .4, .25, 1.0);
    // blood
    double warm = .55 * static_cast<double>(s.part[kEarsOf]) + (h.y < .93 && std::abs(h.x) > .18 ? .28 + .22 * m : 0);
    if (face) warm += .70 * Near({.043, 1.598, -.118}, .022) + .75 * Near({0, 1.592, -.170}, .014) + .30 * Near({0, 1.545, -.140}, .016);
    warm = std::min(1.0, warm * (1 + .4 * m)) * .42;
    c = {c.x * (1 + .06 * warm), c.y * (1 - .36 * warm), c.z * (1 - .34 * warm)};
    if (face) {
      const double under = Near({.030, 1.624, -.136}, .013) + .8 * Near({.014, 1.640, -.135}, .010);
      c = Blend(c, V3{c.x * .72, c.y * .62, c.z * .68}, std::min(1.0, under) * .55);
      const double lip = static_cast<double>(s.part[kLipsOf]);
      c = Blend(c, V3{tone.x * .84, tone.y * .58, tone.z * .57} * (1 + .08 * f), lip * (man ? .45 : .7));
      if (man && h.y < 1.592 && h.y > 1.49 && h.z < -.03) { // shaved this morning, or yesterday
        const double beard = Step01(1.592, 1.570, h.y) * Step01(1.49, 1.52, h.y) * Step01(-.035, -.075, h.z) * (1 - lip) * (1 - .8 * Near({0, 1.600, -.170}, .018));
        c = Blend(c, V3{tone.x * .70, tone.y * .76, tone.z * .86}, beard * .45 * (.75 + .25 * f));
      }
      c = Blend(c, V3{.30, .11, .095}, static_cast<double>(s.part[kLidsOf]) * .10);
    } else if (h.y > 1.52 && h.z < -.06) { // veins under skin that is too thin
      const double v = std::pow(Ridges(h * 24.0 + V3{salt * .11, 3, 0}, 2), 16);
      c = Blend(c, V3{c.x * .80, c.y * .84, c.z * 1.0}, v * .65);
      c = c * (1 + .05 * Noise(h * 17.0));
    }
    // spots
    const double spot = Step01(.62, .80, Noise(h * 210.0 + V3{salt * .5, 0, 0})) * Step01(-.1, .5, b);
    c = Blend(c, V3{tone.x * .62, tone.y * .50, tone.z * .45}, spot * .45 * light);
    c = Blend(c, V3{std::min(.9, tone.x * 1.12), tone.y * 1.02, tone.z * 1.0}, static_cast<double>(s.part[kNailsOf]) * .7);
    (void)n;
    return c;
  };
}

/** Eyes with an iris and small veins, lashes and brows, on the face as it is. */
void EyesOf(Hide& eyes, const figure::Figure& f, V3 iris, double bloodshot, uint32_t salt, const std::array<V3, 2>& look) {
  for (int side = 0; side < 2; ++side) {
    const V3 way = Unit(look[static_cast<size_t>(side)]);
    const double r = f.eyeball * .985;
    AddBall(eyes, f.eye[side], {r, r, r * 1.05}, kHead, [=](V3 w) {
      const double off = std::acos(std::clamp(Dot(w, way), -1.0, 1.0)), a = std::atan2(w.y - way.y, w.x - way.x);
      if (off < .165) return V3{.006, .006, .006};
      if (off < .43) { const double t = (off - .165) / .265, ray = .5 + .5 * Noise({a * 9, t * 1.5, salt * .1 + side}); return iris * ((.55 + .9 * ray) * (1 - .75 * Step01(.80, 1, t)) * (1 - .35 * Step01(.35, .0, t))); }
      const double vein = std::pow(Ridges(w * 5.5 + V3{salt * .3, side * 3.0, 0}, 2), 14) * Step01(.55, 1.2, off);
      V3 white = Blend(V3{.46, .42, .37}, V3{.40, .28, .23}, Step01(.8, 1.5, off) * (.5 + .5 * bloodshot));
      white = Blend(white, V3{.45, .10, .07}, std::min(1.0, vein * (.6 + 1.6 * bloodshot)));
      return white * (.62 + .38 * Step01(.43, .50, off)) * (1 - .35 * Step01(.35, .85, w.y)); // the lid's shadow
    }, 40);
  }
}
void FaceOf(Body& out, Hide& hair, const figure::Figure& f, V3 colour, bool man, uint32_t salt, const Skeleton& s) {
  Rng q(salt + 5);
  static const std::vector<V3> irises = {{.075, .042, .022}, {.10, .06, .03}, {.075, .10, .115}, {.09, .10, .06}, {.055, .032, .02}};
  Hide eyes;
  eyes.surface = Surface::Gloss;
  EyesOf(eyes, f, colour.x > .09 ? q.Pick(irises) : irises[q.Chance(.7) ? 4 : 0], .15, salt, {V3{0, 0, -1}, V3{0, 0, -1}});
  out.hides.push_back(std::move(eyes));
  const double k = f.eyeball / .0140;
  for (int side = 0; side < 2; ++side) {
    const V3 e = f.eye[side];
    const double o = side ? 1 : -1; // outwards
    for (int n = 0; n < (man ? 200 : 130); ++n) { // brows
      const double t = q(), x = e.x + o * (-.0165 + .040 * t) * k, y = e.y + (.0215 + .0050 * std::sin(t * 2.7) - .0045 * t * t + q.Range(-1, 1) * (man ? .0030 : .0018) * (1 - .75 * t)) * k;
      Strand b;
      V3 go = Unit(V3{o * (.35 + 1.3 * t), .75 - 1.35 * t + q.Range(-.25, .25), 0}), p, m;
      for (int j = 0; j < 4; ++j) {
        const V3 at = V3{x, y, 0} + go * ((man ? .0022 : .0018) * j);
        if (!figure::Front(f, at.x, at.y, p, m)) break;
        b.line.push_back(p + m * (.0004 + .0005 * j));
        b.out = m;
      }
      b.width = .00042; b.colour = colour * q.Range(1.0, 1.5) + V3{.03, .02, .014};
      if (b.line.size() == 4) AddStrand(hair, b, s);
    }
    for (int low = 0; low < 2; ++low) for (int n = 0; n < (low ? 16 : 34); ++n) { // lashes
      const double t = (n + q()) / (low ? 16 : 34) * 2 - 1, x = e.x + t * .0128 * k;
      V3 p, m, edge;
      bool there = false;
      for (double y = 0; y < .012; y += .0004) {
        if (!figure::Front(f, x, e.y + (low ? -y : y), p, m)) continue;
        const double dx = x - e.x, dy = y, r2 = f.eyeball * f.eyeball - dx * dx - dy * dy;
        if (r2 > 0 && p.z > e.z - std::sqrt(r2) + .0002) continue;
        edge = p;
        there = true;
        break;
      }
      if (!there) continue;
      Strand b;
      const double len = (low ? .0028 : .0060) * q.Range(.75, 1.1);
      V3 go = Unit(V3{o * (.15 + .45 * t * o) + q.Range(-.12, .12), low ? -.55 : .05, -1});
      for (int j = 0; j < 4; ++j) { b.line.push_back(edge); edge = edge + go * (len / 3); go = Unit(go + V3{0, low ? -.12 : .45, 0}); }
      b.out = {0, low ? -1. : 1., 0}; b.width = .00036; b.colour = colour * .6;
      AddStrand(hair, b, s);
    }
  }
}

/** A row of teeth above and one below, each a little different, standing where a mouth has them. `long_`: m. */
void TeethOf(Hide& to, const figure::Figure& f, double long_, double thick, V3 colour, double missing, double crooked, Rng& r) {
  const figure::Bite b = figure::BiteOf(f);
  for (bool up : {true, false}) for (size_t k = 0; k < 14; ++k) {
    if (r.Chance(missing) || k < (up ? 2 : 4) || k > (up ? 11 : 9)) continue;
    const V3 root = (up ? b.up : b.low)[k], out = Unit(V3{root.x - b.middle.x, 0, root.z - f.at[kHead].z}), side = Unit(Cross(out, {0, 1, 0}));
    const double l = long_ * r.Range(.7, 1.15) * (k == 4 || k == 9 ? 1.3 : k < 4 || k > 9 ? .55 : 1) * (up ? 1 : .75), y = up ? -1 : 1;
    AddSpike(to, root - V3{0, y * .004, 0}, root + V3{0, y * l, 0} + side * (r.Range(-1, 1) * crooked) - out * (.10 * l + r.Range(0, .8) * crooked), thick * r.Range(.8, 1.15), colour * r.Range(.72, 1.1), up ? kHead : kJaw, {}, 6);
  }
}

Body Someone(const Person& who, uint32_t salt, double fine) {
  Body out;
  const Skeleton s = out.bones = Upright();
  Rng r(Hash(salt, 77));
  const double st = who.stout, br = who.broad;
  const auto At = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto Tip = [&](int j) { return s.tip[static_cast<size_t>(j)]; };

  // head and neck, hands, and shins if they show: a human body, brought into this skeleton
  std::vector<figure::Share> shape = who.shape;
  shape.push_back({figure::kLoose, 1}); // hands that hang down
  figure::Figure whole = figure::Mixed(shape);
  figure::Into(whole, s);
  Set(out.bones, kJaw, whole.at[kJaw], whole.tip[kJaw]);
  const auto Shows = [&who](const figure::Spot& q) {
    const V3 h = q.home;
    const float hand = q.share[kHandL] + q.share[kFingerL] + q.share[kHandR] + q.share[kFingerR], shin = q.share[kShinL] + q.share[kShinR];
    return (h.y > 1.400 && std::abs(h.x) < .090 && q.share[kArmL] + q.share[kArmR] < .01f) || hand > .02f || (h.y < 1.02 && h.y > .60 && std::abs(h.x) > .22) || (who.wear == 3 && shin > .3f && h.y < .60 && h.y > .06);
  };
  figure::Figure worn = whole.Cut([](const figure::Spot& q) { return q.home.y < 1.475 && q.home.y > .06 && q.share[kHandL] + q.share[kFingerL] + q.share[kHandR] + q.share[kFingerR] < .5f; });
  whole.Move([](const figure::Spot& q) { // what is under the shirt stays under it
    const double in = Step01(1.500, 1.440, q.home.y) * static_cast<double>(q.share[kChest] + q.share[kNeck] + q.share[kSpine]);
    return q.p + (V3{0, q.p.y, .022} - q.p) * (.36 * in);
  });
  figure::Figure skinOf = whole.Cut(Shows);
  const figure::Figure front = whole.Cut([](const figure::Spot& q) { return q.home.y > 1.50 && q.home.z < -.02; });
  if (fine <= 1) skinOf = skinOf.Finer();
  figure::Cover cover;
  cover.colour = Complexion(who.skin, salt, who.face, who.man);
  cover.relief = [salt](const figure::Spot& q) { return .00030 * Noise(q.home * 150.0 + V3{salt * .13, 0, 0}) + .0005 * Noise(q.home * 52.0); };
  Hide flesh = figure::Covered(skinOf, cover);
  worn.Move([man = who.man](const figure::Spot& q) { // bound flatter by what is worn
    const double chest = Step01(1.10, 1.20, q.home.y) * Step01(1.42, 1.36, q.home.y) * static_cast<double>(q.share[kChest] + q.share[kSpine]);
    return V3{q.p.x, q.p.y, q.p.z < -.070 ? Mix(q.p.z, -.070, (man ? .85 : .60) * chest) : q.p.z};
  });
  const std::function<double(V3)> skinAt = figure::Around(worn), clear = figure::Clear(worn);
  const std::function<double(V3)> legsAt = figure::Around(worn.Cut([](const figure::Spot& q) { return q.home.y < 1.15 && std::abs(q.home.x) < .30 && q.share[kArmL] + q.share[kArmR] + q.share[kForeL] + q.share[kForeR] < .1f; }));
  const bool coated = who.wear == 1 || who.wear == 2 || who.wear >= 4;
  const auto Legs = [legsAt, coated](double off) { return [legsAt, off, coated](V3 p) { return legsAt(p) - off - (coated ? 0 : .008) * Step01(.96, 1.02, p.y); }; };
  const auto Off = [skinAt](double off) { return [skinAt, off](V3 p) { return skinAt(p) - off; }; };
  const figure::Crown crown = figure::CrownOf(whole.Cut([](const figure::Spot& q) { return q.home.y > 1.45; }));
  out.hides.push_back(std::move(flesh));

  // clothes: the trunk and arms, a hand's breadth fuller than the body in some places and hardly at all in others
  const V3 shoulder = At(kArmL), elbow = At(kForeL), wrist = At(kHandL);
  const double loose = who.wear == 1 ? .010 : who.wear == 2 ? .022 : who.wear == 4 ? .013 : who.wear == 5 ? .020 : .006, hem = who.wear == 2 || who.wear == 5 ? .52 : who.wear == 1 ? .82 : who.wear == 4 ? .90 : .93;
  // cloth does not sink in between the breasts: it goes straight across
  std::vector<Lump> across;
  double fall = 0;
  for (double y = 1.37; y > 1.04; y -= .030) { // nor in again below them, not at once
    double z = -.03;
    for (double x : {.050, .078}) while (z > -.25 && skinAt({-x, y, z}) < 0) z -= .002;
    fall = std::min(z, fall + .009);
    across.push_back(Cone({-.074, y, fall + .034}, {.074, y, fall + .034}, .032, .032, .03));
  }
  const auto Cuff = [=](V3 p, double d) { const int side = p.x < 0 ? 1 : -1; const V3 w = Flip(wrist, side), on = Unit(w - Flip(elbow, side)); return std::abs(p.x) > .19 && p.y < 1.02 && Gap(p, w - on * .1, w + on * .2) < .072 ? std::max(d, Dot(p - w, on) + .014) : d; };
  const auto Trunk = [&](std::vector<Lump>& t, double off, double low) {
    t.push_back(Cone({-.070 * br, 1.335, .022}, {.070 * br, 1.335, .022}, .078 + off, .078 + off, .05));
    t.push_back(Cone({-.058, 1.17, .012 - st * .02}, {.058, 1.17, .012 - st * .02}, .076 + st * .040 + off, .076 + st * .040 + off, .07));
    for (Lump l : across) { l.ra += off; l.rb += off; t.push_back(l); }
    const double seat = .080 + st * .034 + off + (off > .005 ? .012 : 0); // over the trousers, or into them
    t.push_back(Cone({-.066, 1.02, .014}, {.066, 1.02, .014}, seat, seat, .06));
    if (low < .9) t.push_back(Cone({-.066, .96, .014}, {-.075, low, .012}, .108 + off, .115 + off * 1.4, .06));
    if (low < .9) t.push_back(Cone({.066, .96, .014}, {.075, low, .012}, .108 + off, .115 + off * 1.4, .06));
    if (low < .9) t.push_back(Cone({0, .96, .014}, {0, low, .012}, .108 + off, .115 + off * 1.4, .06));
    Pair(t, Cone({-.045, 1.448, .034}, {-.142 * br, 1.413, .030}, .022 + off, .024 + off * .8, .045));
    t.push_back(Cone({0, 1.43, .030}, {0, 1.468, .026}, .062 + off * .8, .055 + off * .6, .03));
  };
  const auto Sleeves = [&](std::vector<Lump>& t, double off) {
    Pair(t, Cone(shoulder + V3{.004, -.012, 0}, elbow, .036 + off * 1.2, .036 + off, .030));
    Pair(t, Cone(elbow, wrist, .040 + off, .032 + off, .025));
  };
  // Below the armpit a sleeve and what it hangs beside are two things: they neither grow together nor follow each other's bones.
  const auto Arm = [](const figure::Spot& q) { float w = 0; for (int j = kArmL; j <= kFingerR; ++j) w += q.share[static_cast<size_t>(j)]; return w > .5f; };
  const std::function<double(V3)> armAt = figure::Around(worn.Cut(Arm)), trunkAt = figure::Around(worn.Cut([Arm](const figure::Spot& q) { return !Arm(q); }));
  const auto Beside = [&](double off, double low) { // less than 0: nearer to the arm; m, half the way across
    std::vector<Lump> trunk, sleeve;
    Trunk(trunk, off, low);
    Sleeves(sleeve, off);
    sleeve.push_back(Cone(wrist, Tip(kFingerL), .030 + off, .012 + off));
    return [trunk, sleeve, armAt, trunkAt, off](V3 p) {
      double a = armAt(p) - off, t = trunkAt(p) - off;
      const V3 q{-std::abs(p.x), p.y, p.z}; // all of it is made in pairs
      for (const Lump& l : sleeve) if (l.a.x < 0) a = std::min(a, DistanceTo(l, q));
      for (const Lump& l : trunk) t = std::min(t, DistanceTo(l, p));
      return (a - t) / 2;
    };
  };
  const auto Apart = [wide = .0072 * fine](double y) { return wide * Step01(1.325, 1.265, y); }; // more than the net's cells let slip through
  /** `d` once more, with a slit between sleeve and trunk. */
  const auto Slit = [Apart](const std::function<double(V3)>& beside, V3 p, double d) {
    const double gap = Apart(p.y);
    return gap > 0 && d < gap && std::abs(p.x) > .10 ? std::max(d, gap - std::abs(beside(p))) : d;
  };
  const auto Settle = [&s, hem](Hide& h, const std::function<double(V3)>& beside) {
    for (size_t v = 0; v < h.pulls.size(); ++v) {
      const V3 p{h.rest.pos[v * 3], h.rest.pos[v * 3 + 1], h.rest.pos[v * 3 + 2]};
      const bool arm = p.y < 1.325 && std::abs(p.x) > .06 && beside(p) < 0;
      if (p.y < 1.325 && std::abs(p.x) > .06) h.pulls[v] = PullOf(p, s, arm ? 1 : 2);
      if (hem < .6 && !arm && p.y < 1.0) { // one piece of cloth round both legs: its front goes with whichever is there
        const double low = Step01(1.0, .74, p.y), left = Step01(.075, -.075, p.x);
        h.pulls[v] = {{static_cast<uint8_t>(kPelvis), static_cast<uint8_t>(kThighL), static_cast<uint8_t>(kThighR), 0}, {static_cast<float>(1 - low), static_cast<float>(low * left), static_cast<float>(low * (1 - left)), 0}};
      }
    }
  };
  std::vector<Crease> folds;
  for (int side : {-1, 1}) {
    folds.push_back({Flip(elbow, side), Unit(Flip(wrist - shoulder, side)), .0045, .15});
    folds.push_back({Flip(shoulder + V3{.02, -.06, 0}, side), Unit(V3{side * .4, -1, 0}), .004, .13});
  }
  folds.push_back({{0, 1.07, 0}, {0, 1, 0}, .007, .20});
  const auto Reliefs = [&](std::vector<Crease> list, uint32_t more, double knit) {
    return [list, seed = salt * 7 + more, knit](V3 p) { return Creases(p, list, seed) + (knit > 0 ? knit * std::sin(p.y * 330) : 0); };
  };
  if (who.wear < 4) { // a shirt or blouse, under a jacket or by itself
    Shape shirt;
    Trunk(shirt.lumps, .002, .95);
    Sleeves(shirt.lumps, .002);
    const std::function<double(V3)> beside = Beside(.004, .95);
    shirt.also = Off(.004);
    shirt.clear = clear;
    shirt.melt = .012;
    shirt.lumps.push_back(Cone({0, 1.455, .026}, {0, 1.485, .018}, .061, .059, .006)); // its collar
    shirt.relief = Reliefs(folds, 1, 0);
    shirt.cut = [Cuff, Slit, beside, tail = .990](V3 p, double d) { // tucked in: nothing of it below the belt
      d = std::max(d, tail - p.y);
      // the placket down the front
      if (p.z < 0 && std::abs(p.x) < .014 && p.y < 1.45) d -= .0016;
      // open at the neck
      if (p.z < .012 && p.y > 1.415) d = std::max(d, (p.y - 1.425) * .42 - std::abs(p.x));
      return Slit(beside, p, std::max(Cuff(p, d), p.y - (1.494 - .3 * std::max(0.0, -p.z - .02))));
    };
    Skin cloth;
    cloth.cell = .0088 * fine;
    const V3 c = who.wear == 1 || who.wear == 2 ? who.under : who.top;
    cloth.colour = [c, salt](V3 p, V3) { return c * (1 + .06 * Noise(p * 7.0 + V3{salt * 1.0, 0, 0}) - .12 * Step01(.98, .92, p.y)); };
    const bool hidden = who.wear == 1 || who.wear == 2; // only its front and collar can be seen
    Hide made = Wrap(shirt, cloth, hidden ? V3{-.10, .90, -.20} : V3{-.36, .88, -.21}, hidden ? V3{.10, 1.52, .11} : V3{.36, 1.52, .20}, s);
    Settle(made, beside);
    out.hides.push_back(std::move(made));
    // buttons
    Hide buttons;
    buttons.surface = Surface::Gloss;
    for (double y = 1.40; y > 1.0; y -= .083) { double z = -.05; while (z > -.25 && shirt.At({0, y, z}) < .0004) z -= .002; AddBall(buttons, {0, y, z}, {.0055, .0055, .0018}, y > 1.25 ? kChest : y > 1.08 ? kSpine : kPelvis, [&](V3) { return V3{.62, .60, .55}; }, 5); }
    if (!hidden) out.hides.push_back(std::move(buttons));
    if (who.wear == 1) { // a tie
      Shape tie;
      const auto Front = [&shirt](double y) { double z = -.02; for (double x : {0.0, .022, -.022}) while (z > -.25 && shirt.Plain({x, y, z}) < 0) z -= .002; return z; };
      tie.lumps.push_back(Egg({0, 1.432, Front(1.432) - .006}, {.0145, .017, .010}, .004));
      std::array<double, 18> lies{};
      for (size_t q = 0; q < lies.size(); ++q) lies[q] = Front(1.44 - .025 * static_cast<double>(q));
      tie.also = [lies](V3 p) { // a flat band that widens, and ends in a point
        const double t = std::clamp((1.44 - p.y) / .025, 0.0, lies.size() - 1.001), w = .009 + .055 * std::max(0.0, 1.42 - p.y) - 1.1 * std::max(0.0, 1.085 - p.y);
        const size_t at = static_cast<size_t>(t);
        const double z = Mix(lies[at], lies[at + 1], t - static_cast<double>(at)) - .0065 + .0040 * std::pow(p.x / .02, 2);
        const double a = std::abs(p.x) - w, flat = std::abs(p.z - z) - .0030;
        return std::max({a, flat, p.y - 1.434}) - .0008;
      };
      Skin silk;
      silk.cell = .0050 * fine;
      Rng pick(Hash(salt, 0x71E));
      const V3 a = pick.Chance(.5) ? V3{.16, .022, .025} : V3{.025, .035, .075}, stripe = a * 2.2 + V3{.03, .03, .03};
      silk.colour = [a, stripe](V3 p, V3) { return std::fmod(p.x * .8 + p.y + 9, .032) < .008 ? stripe : a; };
      out.hides.push_back(Wrap(tie, silk, {-.06, 1.02, -.20}, {.06, 1.47, .0}, s));
    }
  }
  if (who.wear == 1 || who.wear == 2 || who.wear >= 4) { // a jacket, a coat, a jumper, a raincoat
    Shape coat;
    Trunk(coat.lumps, loose, hem < .9 ? hem : .95);
    Sleeves(coat.lumps, loose);
    const std::function<double(V3)> beside = Beside(loose * .8 + .003, hem < .9 ? hem : .95);
    const bool wool = who.wear >= 4;
    coat.also = Off(loose * .8 + .003);
    coat.clear = clear;
    coat.melt = .016;
    if (!wool) {
      // lapels: two flat lengths that run into the front, and a collar behind the neck
      Pair(coat.lumps, Cone({-.030, 1.17, -.098 - loose}, {-.062, 1.46, -.046 - loose * .4}, .008, .019, .006));
      Pair(coat.lumps, Cone({-.066, 1.455, -.040}, {-.060, 1.490, .050}, .014, .017, .008));
      coat.lumps.push_back(Cone({-.055, 1.488, .068}, {.055, 1.488, .068}, .017, .017, .010));
      std::vector<Crease> more = folds;
      more.push_back({{0, .80, 0}, {0, 0, 1}, .004, .3});
      coat.relief = Reliefs(more, 2, 0);
    } else coat.relief = Reliefs(folds, 3, who.wear == 4 ? .0010 : 0);
    coat.cut = [hem, wool, Cuff, Slit, beside](V3 p, double d) {
      d = Slit(beside, p, Cuff(p, d));
      d = std::max(d, hem - p.y + (wool ? 0 : .02 * std::sin(p.x * 9)));
      if (wool) return std::max(d, p.y - (1.488 - .35 * std::max(0.0, -p.z - .02)));
      if (p.z < .01) { // open in front: a V above the button, a gap under it
        const double open = p.y > 1.17 ? .010 + (p.y - 1.17) * .20 : .004 + (1.17 - p.y) * .055;
        d = std::max(d, open - std::abs(p.x + (p.y > 1.17 ? 0 : .006)));
      }
      return p.y > 1.44 ? std::max(d, .060 - Gap(p, {0, 1.40, .034}, {0, 1.60, .010})) : d;
    };
    Skin cloth;
    cloth.cell = .0088 * fine;
    const V3 c = who.top;
    cloth.colour = [c, salt](V3 p, V3) { return c * (1 + .07 * Noise(p * 6.0 + V3{0, salt * 1.0, 0}) + .10 * std::max(0.0, Noise(p * 2.3)) ); };
    Hide made = Wrap(coat, cloth, {-.38, hem - .03, -.24}, {.38, 1.53, .24}, s);
    Settle(made, beside);
    out.hides.push_back(std::move(made));
  }

  // legs
  const V3 hip = At(kThighL), knee = At(kShinL), ankle = At(kFootL);
  if (who.wear == 3) {
    Shape skirt;
    skirt.lumps = {Cone({-.050, 1.03, .012}, {.050, 1.03, .012}, .104 + st * .036, .104 + st * .036, .05), Cone({-.066, .94, .014}, {-.085, .52, .010}, .112, .125, .06), Cone({.066, .94, .014}, {.085, .52, .010}, .112, .125, .06), Cone({0, .94, .014}, {0, .52, .010}, .118, .140, .06)};
    skirt.also = Legs(.012);
    skirt.clear = clear;
    skirt.melt = .02;
    skirt.relief = [salt](V3 p) { const double a = std::atan2(p.z, p.x), low = Step01(1.0, .55, p.y); return low * .014 * std::sin(a * 13 + 1.5 * Noise(p * 5.0 + V3{salt * .3, 0, 0})) + .002 * Noise(p * 21.0); };
    skirt.most = .018;
    skirt.cut = [](V3 p, double d) { return std::max({d, .505 + .006 * std::sin(p.x * 40) - p.y, p.y - 1.075}); };
    Skin cloth;
    cloth.cell = .0092 * fine;
    const V3 c = who.legs;
    cloth.colour = [c](V3 p, V3) { return c * (1 + .08 * Noise(p * 8.0)); };
    Hide made = Wrap(skirt, cloth, {-.26, .48, -.20}, {.26, 1.09, .20}, s);
    // one piece of cloth round both legs: its front goes with whichever is there
    for (size_t v = 0; v < made.pulls.size(); ++v) {
      const double x = made.rest.pos[v * 3], y = made.rest.pos[v * 3 + 1], low = Step01(1.0, .60, y) * .88, left = Step01(.10, -.10, x);
      made.pulls[v] = {{static_cast<uint8_t>(kPelvis), static_cast<uint8_t>(kThighL), static_cast<uint8_t>(kThighR), 0}, {static_cast<float>(1 - low), static_cast<float>(low * left), static_cast<float>(low * (1 - left)), 0}};
    }
    out.hides.push_back(std::move(made));
  } else {
    Shape legs;
    legs.lumps.push_back(Cone({-.066, 1.010, .014}, {.066, 1.010, .014}, .079 + (coated ? 0 : .012) + st * .034, .079 + (coated ? 0 : .012) + st * .034, .05));
    Pair(legs.lumps, Egg({-.052, .925, .065}, {.072, .075, .062}, .05));
    Pair(legs.lumps, Cone(hip + V3{.004, -.02, 0}, knee, .080 + st * .012, .058, .045));
    Pair(legs.lumps, Cone(knee, ankle + V3{0, -.02, 0}, .063, .055, .04));
    std::vector<Crease> bends;
    for (int side : {-1, 1}) {
      bends.push_back({Flip(knee, side), {0, 1, 0}, .008, .15});
      bends.push_back({Flip(ankle + V3{0, .03, 0}, side), {0, 1, 0}, .010, .13});
      bends.push_back({Flip(hip + V3{.02, -.03, -.05}, side), Unit(V3{side * -.5, 1, 0}), .007, .14});
    }
    legs.also = Legs(.006);
    legs.clear = clear;
    legs.melt = .012;
    legs.relief = Reliefs(bends, 5, 0);
    legs.cut = [top = who.wear == 5 ? .60 : 1.055](V3 p, double d) { if (p.y > 1.022) d -= .002; if (p.z < -.02 && p.y > .25 && p.y < 1.0) d -= .0025 * std::exp(-std::pow((std::abs(p.x) - .098) / .004, 2)); return std::max({d, .052 - (p.z > .03 ? .012 : 0) - p.y, p.y - top}); };
    Skin cloth;
    cloth.cell = .0092 * fine;
    const V3 c = who.legs;
    cloth.colour = [c, salt](V3 p, V3) { if (p.y > 1.022) return V3{.045, .030, .022}; return c * (1 + .09 * Noise(p * 7.0 + V3{salt * .5, 0, 0}) - .22 * Step01(.16, .05, p.y)) + V3{.02, .017, .012} * Step01(.14, .05, p.y); };
    out.hides.push_back(Wrap(legs, cloth, {-.24, .04, -.17}, {.24, 1.07, .20}, s));
  }
  Shape shoes;
  Pair(shoes.lumps, Cone(ankle + V3{0, -.030, .012}, ankle + V3{0, .015, .004}, .042, .038, .02));
  Pair(shoes.lumps, Cone(ankle + V3{0, -.042, .022}, Tip(kFootL) + V3{.002, .016, .015}, .040, .036, .03));
  Pair(shoes.lumps, Egg(Tip(kFootL) + V3{.004, .012, -.012}, {.041, .030, .052}, .02));
  shoes.cut = [](V3 p, double d) { if (p.y < .016) d -= .0035; return std::max(d, .001 - p.y); };
  Skin leather;
  leather.cell = .0066 * fine;
  const V3 boot = who.shoes;
  leather.colour = [boot](V3 p, V3) { return p.y < .016 ? V3{.03, .028, .026} : boot * (1 + .15 * Noise(p * 30.0)); };
  leather.surface = Surface::Skin;
  out.hides.push_back(Wrap(shoes, leather, {-.18, -.008, -.25}, {.18, .125, .09}, s));
  Firm(out.hides.back(), s);

  // hair
  Hide hair;
  hair.surface = Surface::Hair;
  const V3 skull = crown.middle, round{.070, .088, .088};
  const auto Line = [&who](V3 d) { return d.y > .50 - .95 * std::max(0.0, d.z) - (std::abs(d.x) > .72 && d.z > -.40 ? .34 : 0) - .10 * std::abs(d.x) - (who.cut == 2 ? 2.2 * std::max(0.0, d.z - .35) : 0) && !(who.cut == 3 && (d.y > .55 || d.z < -.30)) && !(who.wear == 5 && (d.z > -.70 || std::abs(d.x) > .45)); };
  Comb c{.042, .0026, .10, .16, 0, .10, static_cast<int>(5200 / fine), 3, who.hair, [](V3, V3 d) { return d.z < -.35 || d.y > .75 ? V3{.85, -.05, -.30} : V3{d.x * .3, -.9, .45}; }, Line};
  if (who.cut == 1) { c.length = .33; c.width = .0038; c.sink = .95; c.stand = .05; c.steps = 9; c.count = static_cast<int>(3000 / fine); c.aim = 0; c.way = [](V3, V3 d) { return Unit(V3{d.x > 0 ? 1.0 : -1.0, -.35, .60}); }; }
  if (who.cut == 2) { c.length = .135; c.width = .0028; c.sink = 0; c.stand = .04; c.steps = 6; c.count = static_cast<int>(3400 / fine); c.aim = 1.2; c.tied = true; c.way = [skull](V3 p, V3) { return Unit(V3{0, skull.y + .035, skull.z + .12} - p); }; }
  if (who.cut == 3) { c.length = .024; c.count = static_cast<int>(3600 / fine); }
  Shape lying;
  lying.also = [crown](V3 p) { return Length(p - crown.middle) < .20 ? crown.At(p) : .05; };
  if (who.cut == 1) { Trunk(lying.lumps, loose + .004, .95); Sleeves(lying.lumps, loose + .004); }
  Grow(hair, lying, skull, round, c, s, r);
  if (who.cut == 2) { // the knot
    Comb k = c;
    const V3 at = skull + V3{0, .030, .108};
    k.length = .085; k.count = static_cast<int>(800 / fine); k.steps = 8; k.stand = .02; k.aim = 1.8;
    // wound round it, and back to it where they stand off
    k.way = [at](V3 p, V3) { const V3 o = Unit(p - at); return Unit(Cross(o, Unit(V3{.3, .2, 1})) - o * std::clamp((Length(p - at) - .031) * 60, 0.0, 1.2)); };
    k.grows = [](V3) { return true; };
    Shape knot;
    knot.lumps = {Egg(at, {.030, .032, .026})};
    Grow(hair, knot, at, {.030, .032, .026}, k, s, r);
  }
  // under the hair the scalp is dark
  for (Hide& hd : out.hides) if (hd.surface == Surface::Skin) for (size_t v = 0; v < hd.rest.Verts(); ++v) {
    const V3 p{hd.rest.pos[v * 3], hd.rest.pos[v * 3 + 1], hd.rest.pos[v * 3 + 2]}, d = Unit(p - skull);
    if (Length(p - skull) < .16 && p.y > 1.56 && crown.At(p) < .004 && Line(d)) for (size_t q = 0; q < 3; ++q) hd.rest.col[v * 4 + q] = static_cast<float>(Mix(hd.rest.col[v * 4 + q], who.hair[static_cast<int>(q)] * .8, who.cut == 3 ? .45 : .90));
  }
  if (who.face) FaceOf(out, hair, front, who.hair, who.man, salt, s);
  out.hides.push_back(std::move(hair));
  Scale(out, who.tall / 1.75);
  return out;
}

Person PersonOf(uint32_t look, bool face) {
  Rng r(Hash(look, beast::kDressing));
  const beast::Dress d = beast::DressOf(r);
  Person p;
  p.face = face;
  p.stout = d.stout;
  p.wear = d.wear;
  p.cut = d.cut;
  p.tall = d.tall;
  p.broad = p.wear == 3 ? .88 : r.Range(.94, 1.1);
  static const std::vector<V3> skins = {{.62, .43, .33}, {.55, .37, .27}, {.44, .28, .19}, {.30, .18, .12}, {.64, .47, .38}, {.50, .34, .24}};
  static const std::vector<V3> hairs = {{.020, .015, .012}, {.045, .028, .018}, {.10, .06, .033}, {.24, .22, .20}, {.17, .10, .05}, {.028, .022, .02}};
  static const std::vector<V3> tops = {{.42, .47, .52}, {.55, .52, .44}, {.20, .10, .09}, {.12, .16, .13}, {.30, .25, .18}, {.13, .15, .21}, {.48, .40, .36}};
  static const std::vector<V3> suits = {{.055, .058, .068}, {.10, .085, .065}, {.075, .080, .070}, {.13, .12, .11}};
  static const std::vector<V3> trousers = {{.045, .048, .058}, {.10, .088, .068}, {.16, .14, .11}, {.055, .065, .095}, {.07, .06, .055}};
  const int pale = r.Int(static_cast<int>(skins.size()));
  p.skin = skins[static_cast<size_t>(pale)];
  p.man = p.wear != 3 && p.cut != 1 && p.cut != 2;
  static const double east[] = {0, .25, .45, 0, .1, .85}, south[] = {0, .1, .45, .95, 0, .1};
  if (face) p.shape = {{figure::kWoman, p.man ? r.Range(0, .15) : r.Range(.75, 1.0)}, {figure::kEast, east[pale]}, {figure::kSouth, south[pale]}, {figure::kOld, p.man ? r.Range(0, .7) : 0}};
  else p.shape = {{figure::kBlank, 1}};
  if (!face) { const double grey = (p.skin.x + p.skin.y + p.skin.z) / 3; p.skin = Blend(p.skin, V3{grey * 1.18, grey * 1.05, grey * .98}, .45); } // nobody whose blood runs as it should
  p.hair = r.Pick(hairs);
  p.top = p.wear == 1 || p.wear == 2 ? r.Pick(suits) : r.Pick(tops);
  p.legs = p.wear == 1 ? p.top : r.Pick(trousers);
  p.shoes = r.Chance(.5) ? V3{.035, .028, .024} : V3{.085, .048, .028};
  return p;
}

// ------------------------------------------------------------------ what is in a skin-stealer

Body Stealer(uint32_t look, double fine) {
  Body out;
  Skeleton& s = out.bones;
  Set(s, kPelvis, {0, 1.13, .02}, {0, 1.27, .03});
  Set(s, kSpine, {0, 1.28, .03}, {0, 1.52, .06});
  Set(s, kChest, {0, 1.53, .06}, {0, 1.80, .05});
  Set(s, kNeck, {0, 1.82, .04}, {0, 1.985, -.03});
  Set(s, kHead, {0, 1.995, -.035}, {0, 2.19, -.045});
  Set(s, kJaw, {0, 2.01, -.045}, {0, 1.955, -.125});
  Both(s, kArmL, {-.185, 1.775, .045}, {-.265, 1.375, .075});
  Both(s, kForeL, {-.265, 1.375, .075}, {-.300, .985, .015});
  Both(s, kHandL, {-.300, .985, .015}, {-.310, .865, -.010});
  Both(s, kFingerL, {-.310, .865, -.010}, {-.310, .680, -.040});
  Both(s, kThighL, {-.095, 1.10, .015}, {-.115, .600, -.015});
  Both(s, kShinL, {-.115, .600, -.015}, {-.115, .095, .035});
  Both(s, kFootL, {-.115, .095, .035}, {-.130, .022, -.195});
  Set(s, kHang, {0, 2.0, 0}, {0, 1.7, 0});
  s.tall = 2.24;
  const uint32_t salt = Hash(look, 0x57EA1u);
  // bumps like the suckers of an octopus, close together on the back and shoulders and outside of the limbs
  const auto Cup = [salt](V3 p, double cell, double& rim) {
    const V3 q = p * (1 / cell);
    const int i0 = static_cast<int>(std::floor(q.x)), j0 = static_cast<int>(std::floor(q.y)), k0 = static_cast<int>(std::floor(q.z));
    double best = 9, size = .3;
    for (int k = -1; k <= 1; ++k) for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
      const uint32_t h = Hash(static_cast<uint32_t>(i0 + i), static_cast<uint32_t>(j0 + j), Hash(static_cast<uint32_t>(k0 + k), salt));
      const V3 c{i0 + i + (h & 255) / 255.0, j0 + j + ((h >> 8) & 255) / 255.0, k0 + k + ((h >> 16) & 255) / 255.0};
      const double r = .24 + .26 * ((h >> 24) / 255.0), d = Length(q - c) / r;
      if (d < best) { best = d; size = r; }
    }
    rim = std::exp(-std::pow((best - .78) / .34, 2)) - .80 * std::exp(-std::pow(best / .50, 2));
    return size;
  };
  const auto Where = [salt](V3 p) { return Step01(-.15, .35, Noise(p * 5.0 + V3{salt * .01, 0, 0}) + (p.z > .06 ? .35 : 0) + (p.y > 1.5 ? .05 : 0) - (p.y > 1.93 && p.z < -.09 ? .9 : 0)); };
  // somebody, starved and drawn out: the skin has gone hard over what is left
  figure::Figure f = figure::Mixed({{figure::kStarved, .78}, {figure::kLoose, .80}});
  f.Open(.20);
  const V3 crown = f.at[kHead], mouth = figure::BiteOf(f).middle;
  f.Move([crown, mouth](const figure::Spot& q) {
    V3 p = q.p;
    const double head = static_cast<double>(q.share[kHead] + q.share[kJaw]);
    if (head > 0) {
      const V3 d = p - crown;
      p = Blend(p, crown + V3{d.x * .90, d.y * (d.y > .05 ? 1.22 : 1.12), d.z * (d.z > 0 ? 1.12 : .98)}, head);
      const double lip = std::exp(-(std::pow((q.p.y - mouth.y) / .020, 2) + std::pow((q.p.z - mouth.z + .02) / .05, 2)));
      p.x += .012 * lip * std::clamp(q.p.x / .022, -1.0, 1.0); // and the mouth reaches too far
    }
    return p;
  });
  for (V3& e : f.eye) e = crown + V3{(e - crown).x * .90, (e - crown).y * 1.12, (e - crown).z * .98};
  figure::Fit fit;
  for (int j : {kArmL, kArmR, kForeL, kForeR, kThighL, kThighR, kShinL, kShinR}) fit.thick[static_cast<size_t>(j)] = 1.02;
  for (int j : {kHandL, kHandR, kFingerL, kFingerR}) fit.thick[static_cast<size_t>(j)] = 1.08;
  for (int j : {kPelvis, kSpine, kChest}) fit.thick[static_cast<size_t>(j)] = 1.08;
  fit.thick[kNeck] = .92;
  fit.thick[kHead] = fit.thick[kJaw] = 1.08;
  figure::Into(f, s, fit);
  Set(s, kJaw, f.at[kJaw], f.tip[kJaw]);
  figure::Cover skin;
  skin.relief = [Cup, Where](const figure::Spot& q) {
    if (q.part[figure::kTooth] > 0) return 0.0;
    double a = 0;
    Cup(q.p, .050, a);
    const double calm = 1 - .85 * static_cast<double>(q.part[figure::kFace]);
    return Where(q.p) * .0042 * a * calm + .0012 * (Ridges({q.p.x * 26, q.p.y * 60, q.p.z * 26}, 2) - .6) * calm + .0007 * Noise(q.p * 70.0);
  };
  skin.colour = [Cup, Where, salt](const figure::Spot& q, V3) {
    const V3 p = q.p;
    if (q.part[figure::kTooth] > .5f) return V3{.13, .08, .05};
    double a = 0;
    Cup(p, .050, a);
    const double w = Where(p) * (1 - .8 * static_cast<double>(q.part[figure::kFace])), blot = Noise(p * 6.5 + V3{0, salt * .013, 0});
    V3 c = Blend(V3{.50, .43, .29}, V3{.38, .31, .20}, .5 + .5 * blot);
    c = Blend(c, V3{.56, .50, .36}, std::max(0.0, a) * w * .6);
    c = Blend(c, V3{.21, .12, .080}, std::max(0.0, -a) * w * .85);
    const double v = std::pow(Ridges(p * 11.0 + V3{4, 0, salt * .02}, 2), 14);
    c = Blend(c, V3{.25, .22, .20}, v * .6);
    c = c * (1 + .08 * Noise(p * 90.0));
    const double far = std::max(Step01(.98, .70, p.y) * (std::abs(p.x) > .24 ? 1 : 0), Step01(.12, .0, p.y));
    c = Blend(c, V3{.13, .085, .055}, far * .7); // fingers and feet
    c = Blend(c, V3{.20, .085, .065}, static_cast<double>(q.part[figure::kLips]) * .6);
    c = Blend(c, V3{.12, .06, .045}, static_cast<double>(q.part[figure::kLids]) * .55);
    const V3 h = q.home;
    return c * (1 - .50 * std::exp(-std::pow(Length(V3{std::abs(h.x) - .029, h.y - 1.636, h.z + .135}) / .024, 2)));
  };
  out.hides.push_back(figure::Covered(fine <= 1 ? f.Finer() : f, skin));
  Hide wet;
  wet.surface = Surface::Gloss;
  for (int side = 0; side < 2; ++side) AddBall(wet, f.eye[side] + V3{0, 0, .0010}, V3{1, 1, 1} * (f.eyeball * .98), kHead, [salt](V3 w) { // white, sunken, a little clouded
    const double off = std::acos(std::clamp(-w.z, -1.0, 1.0));
    const V3 c = off < .17 ? V3{.20, .20, .18} : off < .44 ? V3{.33, .33, .29} : off < .50 ? V3{.25, .24, .20} : V3{.40, .37, .29};
    return Blend(c, V3{.30, .10, .06}, std::pow(Ridges(w * 5.0 + V3{salt * .1, 0, 0}, 2), 12) * Step01(.5, 1.1, off)) * (1 - .35 * Step01(.3, .8, w.y));
  }, 36);
  Rng r(salt);
  TeethOf(wet, f, .0105, .0030, {.42, .35, .21}, .05, .0015, r);
  out.hides.push_back(std::move(wet));
  return out;
}

// ------------------------------------------------------------------ a hound

Body Hound(uint32_t look, double fine) {
  Body out;
  Skeleton& s = out.bones;
  Set(s, kPelvis, {0, .74, .44}, {0, .78, .30});
  Set(s, kSpine, {0, .785, .29}, {0, .845, .03});
  Set(s, kChest, {0, .845, .02}, {0, .815, -.27});
  Set(s, kNeck, {0, .81, -.29}, {0, .770, -.43});
  Set(s, kHead, {0, .765, -.44}, {0, .735, -.60});
  Set(s, kJaw, {0, .735, -.455}, {0, .640, -.600});
  Both(s, kArmL, {-.150, .775, -.190}, {-.235, .440, -.085});
  Both(s, kForeL, {-.235, .440, -.085}, {-.205, .085, -.225});
  Both(s, kHandL, {-.205, .085, -.225}, {-.210, .030, -.315});
  Both(s, kFingerL, {-.210, .030, -.315}, {-.215, .010, -.425});
  Both(s, kThighL, {-.095, .720, .440}, {-.190, .440, .210});
  Both(s, kShinL, {-.190, .440, .210}, {-.170, .150, .580});
  Both(s, kFootL, {-.170, .150, .580}, {-.180, .025, .430});
  Set(s, kHang, {0, .775, -.50}, {0, .4, -.50});
  s.tall = 1.0;
  const uint32_t salt = Hash(look, 0x40BBDu);
  // somebody on all fours, starved, whose jaw no longer shuts
  figure::Figure f = figure::Mixed({{figure::kStarved, .80}});
  f.Open(.50);
  const V3 mouth = figure::BiteOf(f).middle, crown0 = f.at[kHead];
  f.Move([mouth, crown0](const figure::Spot& q) {
    V3 p = q.p;
    const double head = static_cast<double>(q.share[kHead] + q.share[kJaw]), lip = head * std::exp(-(std::pow((q.p.y - mouth.y) / .030, 2) + std::pow((q.p.z - mouth.z + .03) / .06, 2)));
    p.x += .020 * lip * std::clamp(q.p.x / .022, -1.0, 1.0); // torn open towards the ears
    p.z -= .016 * head * std::exp(-std::pow((q.p.y - mouth.y) / .040, 2)) * Step01(crown0.z, crown0.z - .09, q.p.z); // and pushed forward
    return p;
  });
  figure::Fit fit;
  for (int j : {kArmL, kArmR, kForeL, kForeR}) fit.thick[static_cast<size_t>(j)] = 1.10;
  for (int j : {kPelvis, kSpine, kChest}) fit.thick[static_cast<size_t>(j)] = 1.06;
  for (int j : {kHandL, kHandR, kFingerL, kFingerR}) { fit.thick[static_cast<size_t>(j)] = 1.12; fit.palm[static_cast<size_t>(j)] = {0, -1, 0}; }
  for (int j : {kFootL, kFootR}) fit.palm[static_cast<size_t>(j)] = {0, -1, 0};
  fit.palm[kForeL] = Unit(V3{1, -.4, -1});
  fit.palm[kForeR] = Unit(V3{-1, -.4, -1});
  figure::Into(f, s, fit);
  f.Move([](const figure::Spot& q) { return V3{q.p.x, std::max(q.p.y, .001), q.p.z}; });
  Set(s, kJaw, f.at[kJaw], f.tip[kJaw]);
  figure::Cover skin;
  skin.relief = [](const figure::Spot& q) { return q.part[figure::kTooth] > 0 ? 0 : (1 - .8 * static_cast<double>(q.part[figure::kFace])) * .0016 * (Ridges({q.p.x * 30, q.p.y * 30, q.p.z * 14}, 2) - .6) + .0008 * Noise(q.p * 80.0); };
  skin.colour = [salt, s](const figure::Spot& q, V3) {
    const V3 p = q.p;
    if (q.part[figure::kTooth] > .5f) return V3{.16, .07, .05};
    const double blot = Noise(p * 7.0 + V3{salt * .01, 0, 0}), v = std::pow(Ridges(p * 12.0 + V3{0, salt * .02, 0}, 2), 13);
    V3 c = Blend(V3{.42, .36, .32}, V3{.29, .25, .235}, .5 + .5 * blot) * (1 + .07 * Noise(p * 95.0));
    c = Blend(c, V3{.20, .19, .22}, v * .7);
    double sore = 0;
    for (int j : {kForeL, kForeR, kShinL, kShinR}) sore = std::max(sore, Step01(.09, .02, Length(p - s.at[static_cast<size_t>(j)])));
    c = Blend(c, V3{.30, .13, .105}, sore * .55 * (.6 + .4 * blot));
    c = Blend(c, V3{.24, .075, .065}, static_cast<double>(q.part[figure::kLips]) * .75);
    const V3 h = q.home;
    c = c * (1 - .62 * std::exp(-std::pow(Length(V3{std::abs(h.x) - .029, h.y - 1.636, h.z + .135}) / .026, 2)));
    return Blend(c, V3{.085, .065, .055}, Step01(.15, .0, p.y) * .85); // hands and feet black from the floors
  };
  out.hides.push_back(figure::Covered(fine <= 1 ? f.Finer() : f, skin));

  Hide teeth;
  teeth.surface = Surface::Gloss;
  Rng r(salt);
  TeethOf(teeth, f, .0145, .0036, {.46, .39, .26}, 0, .003, r); // sharp, too many, no two the same
  EyesOf(teeth, f, {.16, .115, .045}, 1, salt, {V3{.05, -.05, -1}, V3{-.05, -.05, -1}});
  out.hides.push_back(std::move(teeth));

  Hide hair;
  hair.surface = Surface::Hair;
  const figure::Crown top = figure::CrownOf(f);
  Shape lying;
  lying.lumps = {Cone({-.055, .760, -.140}, {.055, .760, -.140}, .112, .112, .05), Cone({0, .775, .020}, {0, .775, .280}, .092, .070, .07)};
  lying.also = [top](V3 p) { return Length(p - top.middle) < .20 ? top.At(p) : .05; };
  Comb c{.50, .0042, .75, .22, .85, 0, static_cast<int>(3000 / fine), 9, {.011, .010, .010},
         [](V3, V3 d) { return Unit(V3{d.x * 1.6 + (d.x > 0 ? .25 : -.25), .02, -.35 + d.z * .8}); }, [](V3 d) { return d.y > .10 && d.z > -.80; }};
  Grow(hair, lying, top.middle, {.070, .088, .088}, c, s, r);
  out.hides.push_back(std::move(hair));
  return out;
}

// ------------------------------------------------------------------ a smile

Body Smiler(uint32_t look, double) {
  Body out;
  Skeleton& s = out.bones;
  for (int j = 0; j < kJoints; ++j) Set(s, j, {0, 1.62, 0}, {0, 1.70, 0});
  s.tall = 1.8;
  Rng r(Hash(look, 0x5311Eu));
  Hide grin;
  grin.surface = Surface::Grin;
  // eyes: slits that taper towards their corners, brightest in the middle
  for (int side : {-1, 1}) {
    const double x0 = side * .088, y0 = 1.722;
    const uint32_t first = static_cast<uint32_t>(grin.rest.Verts());
    constexpr int kAcross = 48, kUp = 18;
    for (int j = 0; j <= kUp; ++j) for (int i = 0; i <= kAcross; ++i) {
      const double u = 2.0 * i / kAcross - 1, v = 2.0 * j / kUp - 1, w = .050 * u, high = .0205 * std::pow(1 - u * u, .62) * (v > 0 ? 1.12 : .82);
      const V3 p{x0 + w, y0 + v * high + side * u * .013, -.060 + 1.3 * (x0 + w) * (x0 + w)};
      const double pupil = Step01(.24, .36, std::hypot(u * .95, v * high / .026)), rim = 1 - .55 * std::pow(std::abs(v), 5) - .30 * u * u;
      Push(grin, p, {0, 0, -1}, w, v * high, V3{.97, 1.0, .93} * std::max(.0, rim * (.02 + .98 * pupil)), One(kHead));
    }
    for (uint32_t j = 0; j < kUp; ++j) for (uint32_t i = 0; i < kAcross; ++i) { const uint32_t a = first + j * (kAcross + 1) + i; Facing(grin, a, a + 1, a + kAcross + 1); Facing(grin, a + 1, a + kAcross + 2, a + kAcross + 1); }
  }
  // teeth in a smile that is much too wide
  constexpr int kTeeth = 19;
  for (int up : {1, 0}) for (int k = 0; k < kTeeth; ++k) {
    const double t = (k + .5 + r.Range(-.12, .12)) / kTeeth * 2 - 1, a = t * 1.02, x = std::sin(a) * .190, z = -.075 + .105 * (1 - std::cos(a)) * 1.7;
    const double line = 1.545 + .150 * std::pow(std::abs(t), 2.1), open = .046 * std::pow(1 - t * t, .55) + .004;
    const double wide = .190 * 1.02 * 2 / kTeeth * (.47 - .10 * std::abs(t)), long_ = open * (up ? 1.12 : .98) * r.Range(.82, 1.12);
    const double y0 = up ? line + open : line - open;
    const uint32_t first = static_cast<uint32_t>(grin.rest.Verts());
    constexpr int kDown = 6, kSide = 4;
    const V3 along = Unit(V3{std::cos(a), .3 * t, .105 * 1.7 / .19 * std::sin(a)});
    const double lean = r.Range(-.12, .12) * wide;
    for (int j = 0; j <= kDown; ++j) for (int i = 0; i <= kSide; ++i) {
      const double v = static_cast<double>(j) / kDown, u = 2.0 * i / kSide - 1, w = wide * (1 - std::pow(v, 1.7)) + .0004;
      const V3 p = V3{x, y0 + (up ? -1 : 1) * v * long_, z} + along * (u * w + lean * v) + V3{0, 0, -.004 * (1 - u * u)};
      const double lit = (.16 + .84 * Step01(0, .34, v)) * (1 - .55 * u * u) * (.82 + .18 * Noise({k * 3.1 + up, v * 3, u})) * (1 - .35 * t * t);
      Push(grin, p, {0, 0, -1}, u * w, v * long_, V3{.95, .97, .84} * lit, One(up ? kHead : kJaw));
    }
    for (uint32_t j = 0; j < kDown; ++j) for (uint32_t i = 0; i < kSide; ++i) { const uint32_t q = first + j * (kSide + 1) + i; Facing(grin, q, q + 1, q + kSide + 1); Facing(grin, q + 1, q + kSide + 2, q + kSide + 1); }
  }
  // larger than any face: it has to be made out from the far end of a dark passage
  constexpr double kLarge = 1.45;
  for (size_t v = 0; v < grin.rest.pos.size(); v += 3) {
    grin.rest.pos[v] = static_cast<float>(grin.rest.pos[v] * kLarge);
    grin.rest.pos[v + 1] = static_cast<float>(1.62 + (grin.rest.pos[v + 1] - 1.62) * kLarge);
    grin.rest.pos[v + 2] = static_cast<float>(grin.rest.pos[v + 2] * kLarge);
  }
  out.hides.push_back(std::move(grin));
  return out;
}

#include "YRBeastBodies.inl"
/** Feet bend at their balls: what is ahead of those goes with the toes. */
void Toes(Body& b) {
  Skeleton& s = b.bones;
  const auto At = [&s](int j) { return s.at[static_cast<size_t>(j)]; };
  const bool hound = b.kind == beast::Kind::Hound; // goes on its toes
  const double size = hound ? 1 : (At(kThighL).y - At(kFootL).y) / .835;
  for (int left = 0; left < 2; ++left) {
    const int foot = left ? kFootL : kFootR, toe = left ? kToeL : kToeR;
    const V3 a = At(foot), d = s.tip[static_cast<size_t>(foot)] - a, along = Unit(hound ? d : V3{d.x, 0, d.z});
    const double ball = hound ? .62 * Length(d) : .125 * size;
    double end = ball;
    const auto Each = [&](auto fn) {
      for (Hide& h : b.hides) for (size_t v = 0; v < h.rest.Verts(); ++v) {
        Hide::Pull& q = h.pulls[v];
        for (size_t k = 0; k < 4; ++k) if (q.joint[k] == foot && q.share[k] > 0) fn(q, k, Dot(V3{h.rest.pos[v * 3], h.rest.pos[v * 3 + 1], h.rest.pos[v * 3 + 2]} - a, along));
      }
    };
    Each([&](const Hide::Pull& q, size_t k, double far) { if (q.share[k] > .6f) end = std::max(end, far); });
    V3 joint = a + along * ball, tip = a + along * end;
    if (!hound) { joint.y = .022 * size; tip.y = .012 * size; }
    Set(s, toe, joint, tip);
    Each([&](Hide::Pull& q, size_t k, double far) {
      const float much = q.share[k] * static_cast<float>(Step01(ball - .022 * size, ball + .022 * size, far));
      if (much <= 0) return;
      q.share[k] -= much;
      Lend(q, toe, much);
    });
  }
}

Girth GirthOf(const Body& b) {
  Girth g;
  const double hip = b.bones.at[kThighL].y;
  g.low = .62 * hip;
  g.step = .62 * hip / (Girth::kMany - 1);
  for (const Hide& h : b.hides) {
    if (h.surface == Surface::Hair) continue;
    for (size_t v = 0; v < h.rest.Verts(); ++v) {
      float arm = 0;
      for (size_t k = 0; k < 4; ++k) if (h.pulls[v].joint[k] >= kArmL && h.pulls[v].joint[k] <= kFingerR) arm += h.pulls[v].share[k];
      if (arm > .4f) continue;
      const double x = std::abs(static_cast<double>(h.rest.pos[v * 3])), z = static_cast<double>(h.rest.pos[v * 3 + 2]) - b.bones.at[kPelvis].z, at = (static_cast<double>(h.rest.pos[v * 3 + 1]) - g.low) / g.step;
      if (at < -.5 || at > Girth::kMany - .5) continue;
      const size_t k = static_cast<size_t>(at + .5);
      g.wide[k] = std::max(g.wide[k], x);
      g.fore[k] = std::max(g.fore[k], -z);
      g.aft[k] = std::max(g.aft[k], z);
    }
  }
  return g;
}
} // namespace

Body BuildBody(beast::Kind kind, uint32_t look, bool bare, double detail) {
  Body b;
  switch (kind) {
    case beast::Kind::Smiler: b = Smiler(look, detail); break;
    case beast::Kind::Hound: b = Hound(look, detail); break;
    case beast::Kind::Wretch: b = Wretch(look, detail); break;
    case beast::Kind::Duller: b = Duller(look, detail); break;
    case beast::Kind::Partygoer: b = Partygoer(look, detail); break;
    case beast::Kind::Drowner: b = Drowner(look, detail); break;
    case beast::Kind::Clump: b = Clump(look, detail); break;
    case beast::Kind::Moth: b = Moth(look, detail); break;
    case beast::Kind::Stealer: b = bare ? Stealer(look, detail) : Someone(PersonOf(look, true), look, detail); break;
    default: b = Someone(PersonOf(look, false), look, detail); break;
  }
  b.kind = kind;
  // the pictures laid over them are not quite white: what they take is given beforehand (measured, AssetTests)
  for (Hide& h : b.hides) {
    const V3 more = h.surface == Surface::Skin ? kSkinGain : h.surface == Surface::Hair ? kHairGain : h.surface == Surface::Cloth ? kClothGain : V3{1, 1, 1};
    for (size_t v = 0; v < h.rest.Verts(); ++v) {
      float* c = &h.rest.col[v * 4];
      c[0] = static_cast<float>(std::min(1.0, c[0] * more.x)); c[1] = static_cast<float>(std::min(1.0, c[1] * more.y)); c[2] = static_cast<float>(std::min(1.0, c[2] * more.z));
    }
  }
  // what of a hide is one surface, is one
  std::vector<Hide> one;
  for (Hide& h : b.hides) {
    auto it = std::find_if(one.begin(), one.end(), [&](const Hide& o) { return o.surface == h.surface; });
    if (it == one.end()) { one.push_back(std::move(h)); continue; }
    Join(*it, h);
  }
  b.hides = std::move(one);
  if (beast::OnTwoFeet(kind) || kind == beast::Kind::Hound) Toes(b);
  if (beast::OnTwoFeet(kind)) b.girth = GirthOf(b);
  if (kind == beast::Kind::Clump) {
    static const int ends[6] = {kHandR, kHandL, kFootL, kFootR, kNeck, kHang};
    for (size_t i = 0; i < 6; ++i) {
      double low = 1;
      for (const Hide& h : b.hides) for (size_t v = 0; v < h.rest.Verts(); ++v) {
        float mine = 0;
        for (size_t k = 0; k < 4; ++k) if (h.pulls[v].joint[k] == ends[i]) mine += h.pulls[v].share[k];
        if (mine > .6f) low = std::min(low, static_cast<double>(h.rest.pos[v * 3 + 1]));
      }
      b.under[i] = low < 1 ? low : 0;
    }
  }
  return b;
}

} // namespace mesh
} // namespace yr
