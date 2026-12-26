// What the creatures look like: people in their clothes, with a face or without one; a hound; what is in a
// skin-stealer; and the smile in the dark. After the descriptions of the Backrooms Wiki (CREDITS.md), in our own shapes.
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
  static const int of[kJoints] = {-1, kPelvis, kSpine, kChest, kNeck, kHead, kChest, kArmL, kForeL, kHandL, kChest, kArmR, kForeR, kHandR, kPelvis, kThighL, kShinL, kPelvis, kThighR, kShinR, kHead};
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
/** A hand of the left side: palm, four fingers and a thumb, from the wrist to `far`. */
void Hand(std::vector<Lump>& to, V3 wrist, V3 knuckle, V3 far, V3 across, V3 palmward, double w, double r, double claw = 0) {
  const V3 along = Unit(knuckle - wrist);
  Pair(to, Cone(wrist, knuckle - across * (w * .30), w * .36, w * .30, .012));
  Pair(to, Cone(wrist, knuckle + across * (w * .30), w * .36, w * .30, .012));
  const double fingers = Length(far - knuckle);
  for (int f = 0; f < 4; ++f) {
    const double off = (f - 1.5) * .29, len = fingers * (f == 0 ? .86 : f == 3 ? .74 : f == 1 ? 1 : .96);
    const V3 a = knuckle + across * (off * w), m = a + along * (len * .48) + across * (off * w * .10) + palmward * (len * .05), e = m + along * (len * (.52 - .1 * claw)) + palmward * (len * (.20 + .4 * claw));
    Pair(to, Cone(a, m, r, r * .88, .005));
    Pair(to, Cone(m, e, r * .90, r * .66, .003));
    Pair(to, Egg(m, V3{r, r, r} * 1.06, .004)); // a knuckle
  }
  const V3 a = wrist + along * (Length(knuckle - wrist) * .35) - across * (w * .42), m = a + along * (fingers * .32) - across * (w * .28) + palmward * (r * 1.2), e = m + along * (fingers * .34) - across * (w * .06) + palmward * (r * .8);
  Pair(to, Cone(a, m, r * 1.35, r * 1.08, .010));
  Pair(to, Cone(m, e, r * 1.08, r * .78, .003));
}
double Limb(V3 p, V3 a, V3 b) { const V3 ab = b - a; return Dot(p - a, ab) / Dot(ab, ab); }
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
struct Comb { double length, width, sink, stand, hang, aim; int count, steps; V3 colour; std::function<V3(V3 root, V3 out)> way; std::function<bool(V3 dir)> grows; };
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
    const double len = c.length * r.Range(.72, 1.08), step = len / c.steps, lift = r.Range(.001, .011);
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
    h.colour = c.colour * r.Range(.65, 1.35);
    h.hang = c.hang;
    AddStrand(to, h, bones);
  }
}

// ------------------------------------------------------------------ somebody

struct Person {
  double tall = 1.75, stout = 0, broad = 1;
  V3 skin{.60, .42, .32}, hair{.05, .035, .025}, top{.3, .3, .3}, legs{.1, .1, .12}, shoes{.04, .03, .03}, under{.75, .74, .70};
  int cut = 0;      // of the hair: short, long, tied up, thin
  int wear = 0;     // shirt and trousers; jacket over a shirt; long coat; skirt; woollen jumper; raincoat, shut
  bool face = false;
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

Body Someone(const Person& who, uint32_t salt, double fine) {
  Body out;
  const Skeleton s = out.bones = Upright();
  Rng r(Hash(salt, 77));
  const double st = who.stout, br = who.broad;
  const auto At = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto Tip = [&](int j) { return s.tip[static_cast<size_t>(j)]; };

  // the head and neck
  Shape head;
  std::vector<Lump>& h = head.lumps;
  h.push_back(Egg({0, 1.655, .012}, {.076, .098, .098}, .03));
  h.push_back(Egg({0, 1.602, -.022}, {.062, .082, .066}, .04));
  h.push_back(Cone({-.030, 1.553, -.040}, {.030, 1.553, -.040}, .030, .030, .03));
  h.push_back(Egg({0, 1.545, -.066}, {.022, .019, .018}, .025)); // the chin
  Pair(h, Cone({-.050, 1.585, .010}, {-.030, 1.548, -.045}, .020, .018, .02)); // the jaw
  h.push_back(Cone({0, 1.400, .036}, {0, 1.570, .012}, .054, .051, .03));
  Pair(h, Cone({-.014, 1.445, -.010}, {-.050, 1.585, .022}, .012, .013, .025)); // the cords of the neck
  Pair(h, Egg({-.078, 1.612, .018}, {.011, .031, .019}, .008)); // ears
  Pair(h, Not(Egg({-.092, 1.614, .008}, {.010, .019, .009}, .006)));
  if (who.face) {
    Pair(h, Cone({-.012, 1.640, -.088}, {-.050, 1.640, -.068}, .010, .010, .018)); // brows
    Pair(h, Not(Egg({-.031, 1.617, -.092}, {.019, .013, .016}, .012)));
    h.push_back(Cone({0, 1.628, -.088}, {0, 1.586, -.103}, .007, .0105, .010)); // the nose
    Pair(h, Egg({-.012, 1.582, -.094}, {.0085, .007, .010}, .006));
    Pair(h, Not(Egg({-.007, 1.576, -.100}, {.0035, .004, .005}, .003)));
    Pair(h, Egg({-.040, 1.590, -.062}, {.020, .018, .018}, .02)); // cheeks
    h.push_back(Cone({-.021, 1.5615, -.080}, {.021, 1.5615, -.080}, .0058, .0058, .007)); // lips
    h.push_back(Cone({-.017, 1.5525, -.080}, {.017, 1.5525, -.080}, .0070, .0070, .007));
    h.push_back(Not(Cone({-.022, 1.5572, -.090}, {.022, 1.5572, -.090}, .0016, .0016, .003)));
    Pair(h, Egg({-.031, 1.6225, -.0815}, {.0165, .0065, .0125}, .004)); // lids
    Pair(h, Egg({-.031, 1.6095, -.0800}, {.0150, .0045, .0120}, .004));
  } else {
    // where a face would be the skin is drawn smooth; only a little of what should lie under it can be made out
    h.push_back(Egg({0, 1.612, -.058}, {.054, .072, .036}, .05));
    Pair(h, Not(Egg({-.030, 1.622, -.112}, {.024, .020, .020}, .035)));
    h.push_back(Cone({0, 1.625, -.090}, {0, 1.590, -.0935}, .004, .006, .022));
  }
  head.relief = [salt](V3 p) { return .0006 * Noise(p * 90.0 + V3{salt * .13, 0, 0}); };
  head.most = .002;
  const V3 tone = who.skin;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0052 * fine;
  skin.colour = [tone, salt, who](V3 p, V3) {
    const double m = Noise(p * 38.0 + V3{0, salt * .3, 0}), n = Noise(p * 9.0 + V3{salt * .7, 0, 0});
    V3 c = tone * (1 + .06 * m + .07 * n);
    const double cheek = std::exp(-(std::pow((std::abs(p.x) - .040) / .020, 2) + std::pow((p.y - 1.590) / .022, 2))) * (p.z < -.03 ? 1 : 0);
    const double ear = std::abs(p.x) > .074 && p.y > 1.57 ? 1 : 0, hand = p.y < .92 ? .55 : 0;
    const double warm = std::min(1.0, cheek * .5 + ear * .5 + hand * (.5 + .5 * m)) * .35;
    c = {c.x * (1 + .10 * warm), c.y * (1 - .28 * warm), c.z * (1 - .25 * warm)};
    if (who.face && p.z < -.06 && std::abs(p.x) < .024) { const double lip = Step01(.011, .006, std::abs(p.y - 1.557)); c = Blend(c, V3{tone.x * .82, tone.y * .56, tone.z * .55}, lip * .75); }
    if (!who.face && p.z < -.03 && p.y > 1.55 && p.y < 1.68) { // veins under skin that is too thin
      const double v = std::pow(Ridges(p * 26.0 + V3{salt * .11, 3, 0}, 2), 14);
      c = Blend(c, V3{c.x * .86, c.y * .88, c.z * 1.0}, v * .7);
    }
    return c;
  };
  Hide flesh = Wrap(head, skin, {-.12, 1.405, -.125}, {.12, 1.775, .125}, s);

  // hands
  Shape hands;
  Hand(hands.lumps, At(kHandL), Tip(kHandL), Tip(kFingerL), {0, .06, -1}, {.95, 0, .1}, .082, .0098);
  Pair(hands.lumps, Cone(Blend(At(kForeL), At(kHandL), .5), At(kHandL) + V3{0, .01, 0}, .036, .026, .02));
  skin.cell = .0044 * fine;
  Join(flesh, Wrap(hands, skin, {-.36, .66, -.11}, {-.19, 1.02, .08}, s));
  Join(flesh, Wrap(hands, skin, {.19, .66, -.11}, {.36, 1.02, .08}, s));
  if (who.wear == 3) { // bare shins
    Shape shins;
    Pair(shins.lumps, Cone(At(kShinL), Tip(kShinL), .050, .034, .03));
    Pair(shins.lumps, Cone(At(kShinL) + V3{0, -.07, .022}, At(kShinL) + V3{0, -.22, .022}, .040, .022, .04));
    skin.cell = .008 * fine;
    Join(flesh, Wrap(shins, skin, {-.18, .07, -.09}, {.18, .56, .12}, s));
  }
  out.hides.push_back(std::move(flesh));

  // clothes: the trunk and arms, a hand's breadth fuller than the body in some places and hardly at all in others
  const V3 shoulder = At(kArmL), elbow = At(kForeL), wrist = At(kHandL);
  const double loose = who.wear == 1 ? .010 : who.wear == 2 ? .022 : who.wear == 4 ? .013 : who.wear == 5 ? .020 : .006, hem = who.wear == 2 || who.wear == 5 ? .52 : who.wear == 1 ? .82 : who.wear == 4 ? .90 : .93;
  const auto Trunk = [&](std::vector<Lump>& t, double off, double low) {
    t.push_back(Cone({-.076 * br, 1.335, .022}, {.076 * br, 1.335, .022}, .083 + off, .083 + off, .05));
    t.push_back(Cone({-.058, 1.17, .012 - st * .02}, {.058, 1.17, .012 - st * .02}, .076 + st * .040 + off, .076 + st * .040 + off, .07));
    t.push_back(Cone({-.066, 1.02, .014}, {.066, 1.02, .014}, .080 + st * .03 + off, .080 + st * .03 + off, .06));
    if (low < .9) t.push_back(Cone({-.066, .96, .014}, {-.075, low, .012}, .108 + off, .115 + off * 1.4, .06));
    if (low < .9) t.push_back(Cone({.066, .96, .014}, {.075, low, .012}, .108 + off, .115 + off * 1.4, .06));
    if (low < .9) t.push_back(Cone({0, .96, .014}, {0, low, .012}, .108 + off, .115 + off * 1.4, .06));
    Pair(t, Cone({-.045, 1.448, .034}, {-.142 * br, 1.413, .030}, .034 + off, .037 + off * .8, .045));
    t.push_back(Cone({0, 1.43, .030}, {0, 1.468, .026}, .062 + off * .8, .055 + off * .6, .03));
    Pair(t, Cone(shoulder + V3{.004, -.012, 0}, elbow, .045 + off * .8, .040 + off, .030));
    Pair(t, Cone(elbow, wrist, .040 + off, .032 + off, .025));
  };
  std::vector<Crease> folds;
  for (int side : {-1, 1}) {
    folds.push_back({Flip(elbow, side), Unit(Flip(wrist - shoulder, side)), .009, .13});
    folds.push_back({Flip(shoulder + V3{.02, -.06, 0}, side), Unit(V3{side * .4, -1, 0}), .004, .13});
    folds.push_back({Flip(wrist + V3{0, .05, 0}, side), {0, -1, 0}, .005, .09});
  }
  folds.push_back({{0, 1.07, 0}, {0, 1, 0}, .007, .20});
  const auto Reliefs = [&](std::vector<Crease> list, uint32_t more, double knit) {
    return [list, seed = salt * 7 + more, knit](V3 p) { return Creases(p, list, seed) + (knit > 0 ? knit * std::sin(p.y * 330) : 0); };
  };
  if (who.wear < 4) { // a shirt or blouse, under a jacket or by itself
    Shape shirt;
    Trunk(shirt.lumps, .002, .95);
    shirt.lumps.push_back(Cone({0, 1.455, .026}, {0, 1.485, .018}, .061, .059, .006)); // its collar
    shirt.relief = Reliefs(folds, 1, 0);
    shirt.cut = [](V3 p, double d) {
      d = std::max(d, .915 - p.y);
      // the placket down the front
      if (p.z < 0 && std::abs(p.x) < .014 && p.y < 1.45) d -= .0016;
      // open at the neck
      if (p.z < .012 && p.y > 1.415) d = std::max(d, (p.y - 1.425) * .42 - std::abs(p.x));
      return std::max(d, p.y - (1.494 - .3 * std::max(0.0, -p.z - .02)));
    };
    Skin cloth;
    cloth.cell = .0088 * fine;
    const V3 c = who.wear == 1 || who.wear == 2 ? who.under : who.top;
    cloth.colour = [c, salt](V3 p, V3) { return c * (1 + .06 * Noise(p * 7.0 + V3{salt * 1.0, 0, 0}) - .12 * Step01(.98, .92, p.y)); };
    const bool hidden = who.wear == 1 || who.wear == 2; // only its front and collar can be seen
    Hide made = Wrap(shirt, cloth, hidden ? V3{-.10, .90, -.20} : V3{-.36, .88, -.21}, hidden ? V3{.10, 1.52, .11} : V3{.36, 1.52, .20}, s);
    out.hides.push_back(std::move(made));
    // buttons
    Hide buttons;
    buttons.surface = Surface::Gloss;
    for (double y = 1.40; y > 1.0; y -= .083) { double z = -.05; while (z > -.25 && shirt.At({0, y, z}) < .0004) z -= .002; AddBall(buttons, {0, y, z}, {.0055, .0055, .0018}, y > 1.25 ? kChest : y > 1.08 ? kSpine : kPelvis, [&](V3) { return V3{.62, .60, .55}; }, 5); }
    if (!hidden) out.hides.push_back(std::move(buttons));
    if (who.wear == 1) { // a tie
      Shape tie;
      const auto Front = [&shirt](double y) { double z = -.02; while (z > -.25 && shirt.Plain({0, y, z}) < 0) z -= .002; return z; };
      tie.lumps.push_back(Egg({0, 1.432, Front(1.432) - .006}, {.0145, .017, .010}, .004));
      for (int q = 0; q < 8; ++q) {
        const double y = 1.420 - q * .046, w = .010 + q * .0021;
        for (double x : {-1.0, 1.0}) tie.lumps.push_back(Cone({x * w, y, Front(y) - .005}, {x * (w + .002), y - .046, Front(y - .046) - .005}, .0055, .0055, .010));
        tie.lumps.push_back(Cone({0, y, Front(y) - .007}, {0, y - .046, Front(y - .046) - .007}, .0065, .0065, .012));
      }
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
    const bool wool = who.wear >= 4;
    if (!wool) {
      // lapels: two flat lengths that run into the front, and a collar behind the neck
      Pair(coat.lumps, Cone({-.030, 1.17, -.098 - loose}, {-.062, 1.46, -.046 - loose * .4}, .008, .019, .006));
      Pair(coat.lumps, Cone({-.066, 1.455, -.040}, {-.060, 1.490, .050}, .014, .017, .008));
      coat.lumps.push_back(Cone({-.055, 1.488, .068}, {.055, 1.488, .068}, .017, .017, .010));
      std::vector<Crease> more = folds;
      more.push_back({{0, .80, 0}, {0, 0, 1}, .004, .3});
      coat.relief = Reliefs(more, 2, 0);
    } else coat.relief = Reliefs(folds, 3, who.wear == 4 ? .0010 : 0);
    coat.cut = [hem, wool](V3 p, double d) {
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
    out.hides.push_back(Wrap(coat, cloth, {-.38, hem - .03, -.24}, {.38, 1.53, .24}, s));
  }

  // legs
  const V3 hip = At(kThighL), knee = At(kShinL), ankle = At(kFootL);
  if (who.wear == 3) {
    Shape skirt;
    skirt.lumps = {Cone({-.050, 1.03, .012}, {.050, 1.03, .012}, .096 + st * .032, .096 + st * .032, .05), Cone({-.066, .94, .014}, {-.085, .52, .010}, .112, .125, .06), Cone({.066, .94, .014}, {.085, .52, .010}, .112, .125, .06), Cone({0, .94, .014}, {0, .52, .010}, .118, .140, .06)};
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
    legs.lumps.push_back(Cone({-.060, 1.000, .014}, {.060, 1.000, .014}, .090 + st * .034, .090 + st * .034, .05));
    Pair(legs.lumps, Egg({-.052, .925, .065}, {.072, .075, .062}, .05));
    Pair(legs.lumps, Cone(hip + V3{.004, -.02, 0}, knee, .091 + st * .012, .063, .045));
    Pair(legs.lumps, Cone(knee, ankle + V3{0, -.02, 0}, .063, .055, .04));
    std::vector<Crease> bends;
    for (int side : {-1, 1}) {
      bends.push_back({Flip(knee, side), {0, 1, 0}, .008, .15});
      bends.push_back({Flip(ankle + V3{0, .03, 0}, side), {0, 1, 0}, .010, .13});
      bends.push_back({Flip(hip + V3{.02, -.03, -.05}, side), Unit(V3{side * -.5, 1, 0}), .007, .14});
    }
    legs.relief = Reliefs(bends, 5, 0);
    legs.cut = [](V3 p, double d) { if (p.y > 1.022) d -= .002; if (p.z < -.02 && p.y > .25 && p.y < 1.0) d -= .0025 * std::exp(-std::pow((std::abs(p.x) - .098) / .004, 2)); return std::max({d, .052 - (p.z > .03 ? .012 : 0) - p.y, p.y - 1.055}); };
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
  out.hides.push_back(Wrap(shoes, leather, {-.18, -.008, -.23}, {.18, .125, .09}, s));

  // hair
  Hide hair;
  hair.surface = Surface::Hair;
  const V3 skull{0, 1.657, .014}, round{.078, .100, .100};
  const auto Line = [&who](V3 d) { return d.y > .42 - .95 * std::max(0.0, d.z) - (std::abs(d.x) > .75 && d.z > -.35 ? .30 : 0) && !(who.cut == 3 && d.y > .55) && !(who.wear == 5 && (d.z > -.70 || std::abs(d.x) > .45)); };
  Comb c{.050, .0052, .10, .10, 0, .15, static_cast<int>(1500 / fine), 4, who.hair, [](V3, V3 d) { return d.z < -.35 || d.y > .75 ? V3{.85, -.05, -.30} : V3{d.x * .3, -.9, .45}; }, Line};
  if (who.cut == 1) { c.length = .31; c.width = .0052; c.sink = .95; c.stand = .10; c.steps = 10; c.count = static_cast<int>(1900 / fine); c.aim = 0; c.way = [](V3, V3 d) { return Unit(V3{d.x > 0 ? 1.0 : -1.0, -.35, .60}); }; }
  if (who.cut == 2) { c.length = .135; c.sink = 0; c.stand = .04; c.steps = 7; c.aim = 1.2; c.way = [skull](V3 p, V3) { return Unit(V3{0, skull.y + .035, skull.z + .12} - p); }; }
  if (who.cut == 3) { c.length = .035; c.count = static_cast<int>(900 / fine); }
  Shape lying = head;
  if (who.cut == 1) { Trunk(lying.lumps, loose + .004, .95); }
  lying.lumps.push_back(Egg(skull, round, .01));
  Grow(hair, lying, skull, round, c, s, r);
  if (who.cut == 2) { // the knot
    Comb k = c;
    k.length = .07; k.count = static_cast<int>(420 / fine); k.steps = 6; k.stand = .1; k.aim = .5;
    k.way = [](V3, V3 d) { return Unit(Cross(d, V3{.3, .2, 1})); };
    k.grows = [](V3) { return true; };
    Shape knot;
    knot.lumps = {Egg({0, 1.695, .128}, {.030, .032, .026})};
    Grow(hair, knot, {0, 1.695, .128}, {.030, .032, .026}, k, s, r);
  }
  // under the hair the scalp is dark
  for (Hide& hd : out.hides) if (hd.surface == Surface::Skin) for (size_t v = 0; v < hd.rest.Verts(); ++v) {
    const V3 p{hd.rest.pos[v * 3], hd.rest.pos[v * 3 + 1], hd.rest.pos[v * 3 + 2]}, d = Unit(V3{(p.x - skull.x) / round.x, (p.y - skull.y) / round.y, (p.z - skull.z) / round.z});
    if (p.y > 1.56 && std::abs(p.x) < .083 && Line(d)) for (size_t q = 0; q < 3; ++q) hd.rest.col[v * 4 + q] = static_cast<float>(Mix(hd.rest.col[v * 4 + q], who.hair[static_cast<int>(q)] * .8, who.cut == 3 ? .5 : .92));
  }
  if (who.face) { // brows, lashes, eyes
    Rng q(salt + 5);
    for (int side : {-1, 1}) for (int k = 0; k < 46; ++k) {
      const double t = q();
      Strand b;
      V3 p{side * (.014 + .036 * t), 1.6395 + .005 * std::sin(t * 2.6) + q.Range(-.0026, .0026), -.092 + .022 * t * t};
      for (int j = 0; j < 4; ++j) { for (int n = 0; n < 2; ++n) { const double e = head.Plain(p); p.z -= .0008 - std::max(-.004, std::min(.004, e)); } b.line.push_back(p); p = p + V3{side * .0026, .0006, .0004}; }
      b.out = {0, 0, -1}; b.width = .0011; b.colour = who.hair;
      AddStrand(hair, b, s);
    }
    Hide eyes;
    eyes.surface = Surface::Gloss;
    for (int side : {-1, 1}) AddBall(eyes, {side * .031, 1.6160, -.0800}, {.0112, .0112, .0112}, kHead, [](V3 w) {
      const double off = std::acos(std::clamp(-w.z, -1.0, 1.0));
      return off < .20 ? V3{.01, .01, .01} : off < .50 ? V3{.10, .075, .05} * (1 + .6 * (off - .2)) : off < .56 ? V3{.09, .075, .06} : V3{.70, .66, .60};
    }, 24);
    out.hides.push_back(std::move(eyes));
  }
  out.hides.push_back(std::move(hair));
  Scale(out, who.tall / 1.75);
  return out;
}

Person PersonOf(uint32_t look, bool face) {
  Rng r(Hash(look, 0xFACEu));
  Person p;
  p.face = face;
  p.stout = std::max(0.0, r.Range(-.8, 1.0));
  p.wear = r.Int(5);
  p.cut = p.wear == 3 ? 1 + r.Int(2) : r.Chance(.3) ? 1 + r.Int(2) : r.Chance(.2) ? 3 : 0;
  p.tall = p.wear == 3 ? r.Range(1.58, 1.72) : r.Range(1.64, 1.88);
  p.broad = p.wear == 3 ? .88 : r.Range(.94, 1.1);
  static const std::vector<V3> skins = {{.62, .43, .33}, {.55, .37, .27}, {.44, .28, .19}, {.30, .18, .12}, {.64, .47, .38}, {.50, .34, .24}};
  static const std::vector<V3> hairs = {{.020, .015, .012}, {.045, .028, .018}, {.10, .06, .033}, {.24, .22, .20}, {.17, .10, .05}, {.028, .022, .02}};
  static const std::vector<V3> tops = {{.42, .47, .52}, {.55, .52, .44}, {.20, .10, .09}, {.12, .16, .13}, {.30, .25, .18}, {.13, .15, .21}, {.48, .40, .36}};
  static const std::vector<V3> suits = {{.055, .058, .068}, {.10, .085, .065}, {.075, .080, .070}, {.13, .12, .11}};
  static const std::vector<V3> trousers = {{.045, .048, .058}, {.10, .088, .068}, {.16, .14, .11}, {.055, .065, .095}, {.07, .06, .055}};
  p.skin = r.Pick(skins);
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
  Shape body;
  std::vector<Lump>& b = body.lumps;
  // a trunk of ribs over a belly that has fallen in
  b.push_back(Cone({-.070, 1.70, .050}, {.070, 1.70, .050}, .098, .098, .05));
  b.push_back(Cone({-.050, 1.56, .045}, {.050, 1.56, .045}, .092, .092, .06));
  b.push_back(Cone({0, 1.42, .055}, {0, 1.26, .035}, .066, .070, .07));
  b.push_back(Cone({-.070, 1.17, .020}, {.070, 1.17, .020}, .058, .058, .05));
  Pair(b, Cone({-.105, 1.215, -.010}, {-.050, 1.110, -.035}, .020, .016, .03)); // the hips stand out
  Pair(b, Cone({-.03, 1.815, .045}, {-.165, 1.790, .045}, .030, .030, .05));
  Pair(b, Cone({-.020, 1.815, -.020}, {-.170, 1.818, .015}, .011, .013, .018)); // collar bones
  Pair(b, Egg({-.090, 1.70, .125}, {.052, .085, .022}, .03)); // shoulder blades
  for (double y = 1.20; y < 1.95; y += .046) b.push_back(Egg({0, y, y < 1.55 ? .105 + .06 * (y - 1.2) : .130 - .22 * (y - 1.55)}, {.011, .015, .013}, .014)); // the spine
  for (int k = 0; k < 6; ++k) { // ribs, from the back round to the front and down
    const double y = 1.745 - k * .034, w = .118 - .0022 * std::abs(k - 3) * 3;
    V3 last{-.02, y + .02, .135};
    for (int q = 1; q <= 5; ++q) {
      const double a = q / 5.0 * 2.75;
      const V3 p{-(.012 + w * 1.14 * std::sin(std::min(a, 2.75))), y + .02 - .060 * (a / 2.75), .045 + .096 * std::cos(a)};
      Pair(b, Cone(last, p, .0068, .0068, .013));
      last = p;
    }
  }
  b.push_back(Cone({0, 1.80, .035}, {0, 1.99, -.030}, .040, .036, .03));
  Pair(b, Cone({-.024, 1.815, -.012}, {-.045, 2.00, -.025}, .011, .010, .016));
  // the head: long, narrow, the skin drawn back over it
  b.push_back(Egg({0, 2.105, -.035}, {.074, .118, .102}, .03));
  b.push_back(Egg({0, 2.030, -.085}, {.052, .088, .056}, .04));
  b.push_back(Cone({-.022, 1.965, -.110}, {.022, 1.965, -.110}, .021, .021, .025));
  Pair(b, Cone({-.052, 2.060, -.100}, {-.062, 2.040, -.035}, .012, .010, .018)); // cheekbones
  Pair(b, Cone({-.010, 2.100, -.132}, {-.050, 2.105, -.112}, .010, .010, .014));
  Pair(b, Not(Egg({-.030, 2.076, -.142}, {.023, .021, .034}, .012)));
  Pair(b, Cone({-.016, 2.089, -.128}, {-.046, 2.086, -.114}, .0050, .0050, .006)); // lids, half down
  Pair(b, Cone({-.018, 2.061, -.124}, {-.044, 2.063, -.114}, .0040, .0040, .006));
  Pair(b, Not(Egg({-.036, 2.000, -.122}, {.013, .026, .012}, .018))); // hollow cheeks
  Pair(b, Not(Egg({-.006, 2.030, -.147}, {.0045, .012, .010}, .004)));  // what is left of a nose
  b.push_back(Not(Cone({-.034, 1.987, -.128}, {.034, 1.987, -.128}, .0052, .0052, .006)));
  b.push_back(Not(Egg({0, 1.985, -.120}, {.036, .010, .030}, .005)));
  // limbs, all bone and cord
  const auto L = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto E = [&](int j) { return s.tip[static_cast<size_t>(j)]; };
  Pair(b, Egg(L(kArmL), {.044, .046, .044}, .03));
  Pair(b, Cone(L(kArmL), E(kArmL), .034, .024, .03));
  Pair(b, Egg(Blend(L(kArmL), E(kArmL), .42) + V3{0, 0, -.014}, {.026, .085, .026}, .025));
  Pair(b, Egg(L(kForeL) + V3{0, 0, .010}, {.030, .032, .031}, .02));
  Pair(b, Cone(L(kForeL), E(kForeL), .028, .019, .02));
  Pair(b, Egg(Blend(L(kForeL), E(kForeL), .22), {.032, .080, .031}, .03));
  Pair(b, Cone(L(kForeL) + V3{.012, 0, 0}, E(kForeL) + V3{.012, 0, 0}, .010, .010, .016));
  Pair(b, Cone(L(kThighL), E(kThighL), .056, .036, .04));
  Pair(b, Egg(Blend(L(kThighL), E(kThighL), .35) + V3{-.012, 0, -.018}, {.046, .160, .044}, .04));
  Pair(b, Egg(L(kShinL) + V3{0, .005, -.012}, {.041, .046, .040}, .02));
  Pair(b, Cone(L(kShinL), E(kShinL), .034, .023, .03));
  Pair(b, Egg(Blend(L(kShinL), E(kShinL), .25) + V3{0, 0, .030}, {.032, .105, .032}, .03));
  Pair(b, Egg(L(kFootL) + V3{0, 0, .014}, {.029, .030, .036}, .015));
  Pair(b, Cone(L(kFootL) + V3{0, -.045, .025}, E(kFootL) + V3{0, .006, .03}, .030, .024, .03));
  for (int t = 0; t < 5; ++t) { const double x = -.130 + (t - 2) * .0165 + .006; Pair(b, Cone({x + .004, .030, -.150}, {x, .013, -.215 + std::abs(t - 3.4) * .012}, .0110, .0082, .006)); }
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
  body.relief = [Cup, Where](V3 p) {
    double a = 0, c = 0;
    Cup(p, .043, a);
    Cup(p + V3{.3, .1, .7}, .021, c);
    const double w = Where(p);
    return w * (.0036 * a + .0012 * c) + .0018 * (Ridges({p.x * 26, p.y * 60, p.z * 26}, 2) - .6) + .0010 * Noise(p * 70.0);
  };
  body.most = .008;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0078 * fine;
  skin.colour = [Cup, Where, salt](V3 p, V3) {
    double a = 0;
    Cup(p, .043, a);
    const double w = Where(p), blot = Noise(p * 6.5 + V3{0, salt * .013, 0});
    V3 c = Blend(V3{.60, .50, .27}, V3{.50, .39, .20}, .5 + .5 * blot);
    c = Blend(c, V3{.66, .58, .36}, std::max(0.0, a) * w * .7);
    c = Blend(c, V3{.24, .13, .075}, std::max(0.0, -a) * w * .9);
    const double v = std::pow(Ridges(p * 11.0 + V3{4, 0, salt * .02}, 2), 12);
    c = Blend(c, V3{.34, .30, .24}, v * .55);
    const double far = std::max(Step01(.98, .70, p.y) * (std::abs(p.x) > .24 ? 1 : 0), Step01(.12, .0, p.y));
    c = Blend(c, V3{.20, .12, .07}, far * .65); // fingers and feet
    if (p.y > 1.97 && p.y < 2.003 && p.z < -.10 && std::abs(p.x) < .04) c = Blend(c, V3{.10, .035, .03}, .85);
    c = c * (1 - .72 * Step01(.040, .018, Length({std::abs(p.x) - .030, p.y - 2.075, p.z + .125})));
    return c;
  };
  Hide hide = Wrap(body, skin, {-.40, .90, -.13}, {.40, 1.90, .20}, s);
  const auto Add = [&hide](const Hide& more) { Join(hide, more); };
  Add(Wrap(body, skin, {-.24, .10, -.12}, {.24, .915, .12}, s));
  Skin finer = skin;
  finer.cell = .0052 * fine;
  Add(Wrap(body, finer, {-.12, 1.885, -.18}, {.12, 2.25, .10}, s));
  Add(Wrap(body, finer, {-.21, -.01, -.25}, {-.06, .115, .10}, s));
  Add(Wrap(body, finer, {.06, -.01, -.25}, {.21, .115, .10}, s));
  Shape hands;
  Hand(hands.lumps, L(kHandL), E(kHandL), E(kFingerL), {0, .08, -1}, {.95, 0, .1}, .088, .0098, .6);
  Pair(hands.lumps, Cone(Blend(L(kForeL), L(kHandL), .8), L(kHandL), .022, .021, .02));
  Add(Wrap(hands, finer, {-.42, .60, -.16}, {-.22, 1.03, .10}, s));
  Add(Wrap(hands, finer, {.22, .60, -.16}, {.42, 1.03, .10}, s));
  out.hides.push_back(std::move(hide));
  Hide wet;
  wet.surface = Surface::Gloss;
  for (int side : {-1, 1}) AddBall(wet, {side * .030, 2.074, -.1085}, {.0142, .0142, .0142}, kHead, [](V3 w) { // white, sunken, a little clouded
    const double off = std::acos(std::clamp(-w.z, -1.0, 1.0));
    return (off < .30 ? V3{.40, .40, .35} : off < .36 ? V3{.34, .33, .28} : V3{.50, .47, .38}) * (.75 + .25 * -w.z);
  }, 18);
  Rng r(salt);
  for (int up : {0, 1}) for (int k = 0; k < 13; ++k) {
    const double a = (k - 6) / 6.5 * 1.15, x = std::sin(a) * .032, z = -.098 - std::cos(a) * .022;
    AddSpike(wet, {x, up ? 1.9945 : 1.9765, z}, {x + r.Range(-.001, .001), up ? 1.9855 - r.Range(0, .003) : 1.9850 + r.Range(0, .002), z - .001}, .0030, {.50, .43, .27}, kHead, {}, 5);
  }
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
  const auto L = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto E = [&](int j) { return s.tip[static_cast<size_t>(j)]; };
  Shape body;
  std::vector<Lump>& b = body.lumps;
  b.push_back(Cone({-.055, .760, -.140}, {.055, .760, -.140}, .098, .098, .05)); // a chest deeper than wide
  b.push_back(Cone({0, .700, -.120}, {0, .730, .010}, .078, .076, .06));
  b.push_back(Cone({0, .775, .020}, {0, .775, .280}, .082, .060, .07));
  b.push_back(Cone({-.055, .735, .400}, {.055, .735, .400}, .060, .060, .05));
  Pair(b, Cone({-.050, .800, .330}, {-.100, .765, .430}, .017, .016, .025)); // hip bones
  Pair(b, Egg({-.070, .855, -.130}, {.045, .018, .090}, .025)); // shoulder blades
  for (double t = 0; t <= 1; t += .040) { const double z = .46 - .86 * t; b.push_back(Egg({0, .795 + .060 * std::sin(t * 3.0) - .028 * Step01(.75, 1, t), z}, {.010, .015, .014}, .013)); }
  for (int k = 0; k < 8; ++k) {
    const double z = -.215 + k * .034, deep = k < 5 ? 1 : 1 - (k - 4) * .12;
    V3 last{-.016, .862, z - .01};
    for (int q = 1; q <= 5; ++q) {
      const double a = q / 5.0 * 2.55;
      const V3 p{-(.010 + .142 * std::sin(a) * (.9 + .1 * deep)), .755 + .104 * std::cos(a) - (1 - deep) * .0, z - .01 + .052 * a / 2.55};
      Pair(b, Cone(last, p, .0066, .0066, .012));
      last = p;
    }
  }
  b.push_back(Cone(L(kNeck) + V3{0, .005, .04}, E(kNeck), .052, .046, .04));
  Pair(b, Egg(L(kArmL), {.045, .055, .050}, .035));
  Pair(b, Cone(L(kArmL), E(kArmL), .042, .027, .035));
  Pair(b, Egg(Blend(L(kArmL), E(kArmL), .35) + V3{-.008, 0, .012}, {.034, .085, .036}, .03));
  Pair(b, Egg(L(kForeL) + V3{0, 0, .010}, {.030, .032, .033}, .018));
  Pair(b, Cone(L(kForeL), E(kForeL), .030, .020, .02));
  Pair(b, Egg(Blend(L(kForeL), E(kForeL), .25), {.034, .080, .034}, .03));
  Pair(b, Cone(L(kForeL) + V3{.010, 0, .010}, E(kForeL) + V3{.008, .01, .010}, .009, .009, .014));
  Pair(b, Cone(L(kThighL), E(kThighL), .062, .036, .045));
  Pair(b, Egg(Blend(L(kThighL), E(kThighL), .45) + V3{0, -.012, .02}, {.044, .100, .075}, .04));
  Pair(b, Egg(L(kShinL), {.038, .040, .040}, .02));
  Pair(b, Cone(L(kShinL), E(kShinL), .034, .020, .03));
  Pair(b, Egg(Blend(L(kShinL), E(kShinL), .30) + V3{0, -.020, 0}, {.030, .055, .080}, .03));
  Pair(b, Cone(Blend(L(kShinL), E(kShinL), .6) + V3{0, .012, .012}, L(kFootL) + V3{0, .012, .012}, .007, .010, .012)); // the heel's cord
  Pair(b, Egg(L(kFootL), {.026, .028, .030}, .015));
  Pair(b, Cone(L(kFootL), E(kFootL) + V3{0, .010, .025}, .025, .027, .02));
  for (int t = 0; t < 5; ++t) { const double x = -.180 + (t - 2) * .0165; Pair(b, Cone({x, .030, .450}, {x - .001, .013, .385 + std::abs(t - 3) * .008}, .0112, .0086, .006)); }
  const uint32_t salt = Hash(look, 0x40BBDu);
  body.relief = [](V3 p) { return .0016 * (Ridges({p.x * 30, p.y * 30, p.z * 14}, 2) - .6) + .0010 * Noise(p * 80.0); };
  body.most = .004;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0092 * fine;
  skin.colour = [salt, s](V3 p, V3) {
    const double blot = Noise(p * 7.0 + V3{salt * .01, 0, 0}), v = std::pow(Ridges(p * 12.0 + V3{0, salt * .02, 0}, 2), 12);
    V3 c = Blend(V3{.47, .40, .35}, V3{.35, .30, .28}, .5 + .5 * blot);
    c = Blend(c, V3{.24, .23, .26}, v * .7);
    double sore = 0;
    for (int j : {kForeL, kForeR, kShinL, kShinR}) sore = std::max(sore, Step01(.09, .02, Length(p - s.at[static_cast<size_t>(j)])));
    c = Blend(c, V3{.33, .15, .12}, sore * .55 * (.6 + .4 * blot));
    return Blend(c, V3{.085, .065, .055}, Step01(.15, .0, p.y) * .85); // hands and feet black from the floors
  };
  Hide hide = Wrap(body, skin, {-.32, .09, -.46}, {.32, .93, .66}, s);
  const auto Add = [&hide](const Hide& more) { Join(hide, more); };
  Skin finer = skin;
  finer.cell = .0056 * fine;
  for (int side : {-1, 1}) Add(Wrap(body, finer, side < 0 ? V3{-.24, -.01, .35} : V3{.12, -.01, .35}, side < 0 ? V3{-.12, .105, .62} : V3{.24, .105, .62}, s));
  Shape hands;
  Hand(hands.lumps, L(kHandL), E(kHandL), E(kFingerL) + V3{0, .012, 0}, {-1, 0, 0}, {0, -.55, 0}, .092, .0108, .3);
  Pair(hands.lumps, Cone(Blend(L(kForeL), L(kHandL), .85), L(kHandL), .022, .023, .02));
  Add(Wrap(hands, finer, {-.31, -.02, -.46}, {-.11, .125, -.15}, s));
  Add(Wrap(hands, finer, {.11, -.02, -.46}, {.31, .125, -.15}, s));

  // the head: a skull, and under it a mouth that opens to the ears
  Shape skull;
  std::vector<Lump>& h = skull.lumps;
  h.push_back(Egg({0, .800, -.500}, {.076, .082, .104}, .03));
  h.push_back(Egg({0, .755, -.565}, {.056, .052, .070}, .03));
  h.push_back(Cone({-.036, .735, -.600}, {.036, .735, -.600}, .020, .020, .02)); // the upper jaw
  Pair(h, Cone({-.040, .740, -.590}, {-.062, .745, -.485}, .017, .016, .015));
  h.push_back(Cone(L(kNeck), E(kNeck), .050, .045, .03));
  Pair(h, Not(Egg({-.030, .795, -.618}, {.020, .016, .020}, .012)));
  Pair(h, Not(Egg({-.007, .757, -.632}, {.005, .009, .010}, .004)));
  h.push_back(Not(Egg({0, .705, -.550}, {.052, .036, .078}, .010))); // the roof of the mouth
  skull.relief = body.relief;
  Skin face = finer;
  face.colour = [base = skin.colour](V3 p, V3 n) {
    V3 c = base(p, n);
    if (n.y < -.2 && p.y < .745 && p.z < -.47 && std::abs(p.x) < .056) c = Blend(c, V3{.17, .035, .03}, .9);
    if (Length({std::abs(p.x) - .030, p.y - .795, p.z + .612}) < .024) c = c * .45;
    return c;
  };
  Add(Wrap(skull, face, {-.11, .66, -.67}, {.11, .90, -.36}, s));
  Shape jaw;
  std::vector<Lump>& j = jaw.lumps;
  j.push_back(Cone({-.032, .6420, -.590}, {.032, .6420, -.590}, .017, .017, .02));
  Pair(j, Cone({-.034, .6430, -.588}, {-.060, .7300, -.462}, .016, .017, .015));
  j.push_back(Egg({0, .655, -.525}, {.040, .015, .060}, .02));
  j.push_back(Egg({0, .672, -.545}, {.022, .012, .055}, .008)); // its tongue
  jaw.relief = body.relief;
  Skin low = finer;
  low.colour = [base = skin.colour](V3 p, V3 n) {
    V3 c = base(p, n);
    if (n.y > .1 && std::abs(p.x) < .045 && p.z > -.60) c = Blend(c, std::abs(p.x) < .022 ? V3{.28, .08, .07} : V3{.17, .035, .03}, .92);
    return c;
  };
  Hide lower = Wrap(jaw, low, {-.10, .60, -.64}, {.10, .77, -.42}, s);
  for (Hide::Pull& p : lower.pulls) p = {{static_cast<uint8_t>(kJaw), 0, 0, 0}, {1, 0, 0, 0}};
  Add(lower);
  out.hides.push_back(std::move(hide));

  Hide teeth;
  teeth.surface = Surface::Gloss;
  Rng r(salt);
  for (int k = 0; k < 21; ++k) { // sharp, too many, no two the same
    const double t = (k - 10) / 10.5, a = std::abs(t), x = (t < 0 ? -1 : 1) * Mix(0, .055, std::pow(a, .7)), z = Mix(-.610, -.490, std::pow(a, 1.8));
    const double up = k % 5 == 2 ? .034 : r.Range(.016, .026);
    AddSpike(teeth, {x, .728 + .008 * a, z}, {x * .95 + r.Range(-.003, .003), .728 - up, z - .004}, .0052, {.55, .47, .33}, kHead, {0, 0, -.003}, 6);
    const double x2 = x * .90, z2 = z + .013, y2 = Mix(.656, .706, std::pow(a, 2.2));
    AddSpike(teeth, {x2, y2, z2}, {x2 + r.Range(-.003, .003), y2 + (k % 4 == 1 ? .030 : r.Range(.014, .023)), z2 - .003}, .0050, {.52, .44, .30}, kJaw, {0, 0, -.003}, 6);
  }
  for (int side : {-1, 1}) {
    for (int f = 0; f < 4; ++f) { const double x = side * .210 - side * (f - 1.5) * .0275; AddSpike(teeth, {x, .016, -.405 + (f == 0 || f == 3 ? .014 : 0)}, {x * 1.01, .003, -.450 + (f == 0 || f == 3 ? .014 : 0)}, .0062, {.10, .085, .07}, side < 0 ? kFingerL : kFingerR, {0, .006, 0}, 6); }
    for (int t = 0; t < 5; ++t) { const double x = side * (.180 - (t - 2) * .0165); AddSpike(teeth, {x, .016, .390 + std::abs(t - 3) * .008}, {x, .004, .366 + std::abs(t - 3) * .008}, .0056, {.10, .085, .07}, side < 0 ? kFootL : kFootR, {0, .004, 0}, 6); }
    AddBall(teeth, {side * .030, .795, -.602}, {.0125, .0125, .0125}, kHead, [](V3 w) { const double off = std::acos(std::clamp(-w.z, -1.0, 1.0)); return off < .35 ? V3{.02, .015, .01} : off < .6 ? V3{.24, .17, .06} : V3{.42, .36, .28}; }, 14);
  }
  out.hides.push_back(std::move(teeth));

  Hide hair;
  hair.surface = Surface::Hair;
  Shape lying = skull;
  lying.lumps.insert(lying.lumps.end(), b.begin(), b.begin() + 2);
  lying.lumps.erase(std::remove_if(lying.lumps.begin(), lying.lumps.end(), [](const Lump& l) { return l.out; }), lying.lumps.end());
  lying.lumps.push_back(Egg({0, .735, -.560}, {.062, .075, .085}, .02));
  Comb c{.50, .0078, .75, .30, .85, 0, static_cast<int>(1700 / fine), 10, {.011, .010, .010},
         [](V3, V3 d) { return Unit(V3{d.x * 1.6 + (d.x > 0 ? .25 : -.25), .02, -.35 + d.z * .8}); }, [](V3 d) { return d.y > .10 && d.z > -.80; }};
  Grow(hair, lying, {0, .802, -.498}, {.079, .085, .106}, c, s, r);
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
  return b;
}

} // namespace mesh
} // namespace yr
