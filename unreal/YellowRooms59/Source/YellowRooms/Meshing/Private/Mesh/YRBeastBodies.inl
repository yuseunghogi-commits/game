// The bodies of the six that came later: a wretch, a duller, a partygoer, a drowner, a clump and a moth. Part of
// YRBeastBody.cpp. After the descriptions of the Backrooms Wiki (CREDITS.md), in our own shapes.

/** What somebody is like who wears nothing but their skin. */
struct Frame3 {
  double tall = 1.75, chest = 1, waist = 1, arm = 1, leg = 1; // how thick, against a lean body
  double longArm = 0;                                        // m that the arms are longer
  bool hands = true, bony = true;
  V3 tone{.4, .3, .25};
};

Skeleton Lengthened(double more) {
  Skeleton s = Upright();
  if (more <= 0) return s;
  for (int j : {kArmL, kArmR}) {
    const auto J = [&](int n) { return static_cast<size_t>(j + n); };
    const V3 u = Unit(s.at[J(1)] - s.at[J(0)]) * (more * .5), l = Unit(s.at[J(2)] - s.at[J(1)]) * (more * .5);
    s.tip[J(0)] = s.at[J(1)] = s.at[J(1)] + u;
    for (int n : {2, 3}) s.at[J(n)] = s.at[J(n)] + u + l;
    s.tip[J(1)] = s.at[J(2)];
    for (int n : {2, 3}) s.tip[J(n)] = s.tip[J(n)] + u + l;
  }
  return s;
}

/** Trunk, neck and limbs, without head, hands and feet. */
void Trunk3(std::vector<Lump>& b, const Skeleton& s, const Frame3& f) {
  const auto L = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto E = [&](int j) { return s.tip[static_cast<size_t>(j)]; };
  const double c = f.chest, w = f.waist, a = f.arm, l = f.leg;
  b.push_back(Cone({-.062 * c, 1.335, .024}, {.062 * c, 1.335, .024}, .080 * c, .080 * c, .05));
  b.push_back(Cone({-.050 * c, 1.235, .018}, {.050 * c, 1.235, .018}, .072 * c, .072 * c, .06));
  b.push_back(Cone({-.030 * w, 1.13, .018}, {.030 * w, 1.13, .018}, .064 * w, .064 * w, .07));
  b.push_back(Cone({-.052 * w, 1.00, .014}, {.052 * w, 1.00, .014}, .070 * w, .070 * w, .06));
  b.push_back(Cone({0, 1.27, .020}, {0, .99, .014}, .060 * w, .062 * w, .06));
  Pair(b, Egg({-.046, .925, .058}, {.052 * l, .058, .048}, .05));
  Pair(b, Cone({-.03, 1.452, .032}, {-.142, 1.428, .028}, .026 * a, .031 * a, .045));
  b.push_back(Cone({0, 1.42, .030}, {0, 1.575, .008}, .046 * std::sqrt(a), .042 * std::sqrt(a), .03));
  Pair(b, Egg(L(kArmL), {.040 * a, .042 * a, .041 * a}, .03));
  Pair(b, Cone(L(kArmL), E(kArmL), .035 * a, .027 * a, .03));
  Pair(b, Egg(Blend(L(kArmL), E(kArmL), .45) + V3{0, 0, -.010}, {.030 * a, .075, .030 * a}, .025));
  Pair(b, Egg(L(kForeL), {.029 * a, .031, .031 * a}, .02));
  Pair(b, Cone(L(kForeL), E(kForeL), .028 * a, .020 * a, .02));
  Pair(b, Egg(Blend(L(kForeL), E(kForeL), .25), {.032 * a, .068, .032 * a}, .03));
  Pair(b, Cone(L(kThighL), E(kThighL), .062 * l, .042 * l, .04));
  Pair(b, Egg(Blend(L(kThighL), E(kThighL), .33) + V3{-.008, 0, -.014}, {.054 * l, .135, .054 * l}, .04));
  Pair(b, Egg(L(kShinL) + V3{0, .004, -.010}, {.043 * l, .046, .044 * l}, .02));
  Pair(b, Cone(L(kShinL), E(kShinL), .038 * l, .026 * l, .03));
  Pair(b, Egg(Blend(L(kShinL), E(kShinL), .27) + V3{0, 0, .024}, {.038 * l, .090, .038 * l}, .03));
  if (!f.bony) return;
  Pair(b, Cone({-.018, 1.452, -.022}, {-.142, 1.456, .010}, .0095, .011, .016)); // collar bones
  Pair(b, Cone({-.088, 1.055, -.020}, {-.045, .965, -.050}, .016, .012, .025));  // hips
  Pair(b, Egg({-.080, 1.355, .098}, {.044, .070, .018}, .025));                  // shoulder blades
  for (double y = 1.00; y < 1.50; y += .040) b.push_back(Egg({0, y, y < 1.25 ? .078 + .10 * (y - 1.0) : .104 - .18 * (y - 1.25)}, {.009, .012, .011}, .012));
  for (int k = 0; k < 6; ++k) {
    const double y = 1.385 - k * .029, wide = (.112 - .0018 * std::abs(k - 3) * 3) * c;
    V3 last{-.018, y + .016, .112};
    for (int q = 1; q <= 5; ++q) {
      const double an = q / 5.0 * 2.72;
      const V3 p{-(.010 + wide * 1.16 * std::sin(an)), y + .016 - .052 * (an / 2.72), .022 + .088 * c * std::cos(an)};
      Pair(b, Cone(last, p, .0058, .0058, .011));
      last = p;
    }
  }
}
void Feet3(std::vector<Lump>& b, const Skeleton& s, double r) {
  const V3 a = s.at[kFootL], e = s.tip[kFootL];
  Pair(b, Egg(a + V3{0, 0, .010}, {.028 * r, .029, .034 * r}, .015));
  Pair(b, Cone(a + V3{0, -.040, .020}, e + V3{0, .008, .03}, .029 * r, .023 * r, .03));
  for (int t = 0; t < 5; ++t) { const double x = e.x + (t - 2) * .0150 * r + .005; Pair(b, Cone({x + .003, .029, e.z + .034}, {x, .013, e.z - .016 + std::abs(t - 3.4) * .010}, .0100 * r, .0078 * r, .006)); }
}
/** A head without a face; `round` 1 for one like ours, more for a rounder one. */
void Skull3(std::vector<Lump>& b, double round, double r) {
  b.push_back(Egg({0, 1.655, .010}, V3{.074 * round, .096, .096} * r, .03));
  b.push_back(Egg({0, 1.600, -.024}, V3{.058 * round, .080, .062} * r, .04));
}
/** All of a naked body's surface, finer where it is small. */
Hide Hull(const Shape& body, Skin skin, const Skeleton& s, double fine) {
  const double low = s.at[kHandL].y;
  Hide all = Wrap(body, skin, {-.36, std::min(.88, low + .02), -.16}, {.36, 1.550, .20}, s);
  Join(all, Wrap(body, skin, {-.222, .085, -.14}, {.222, std::min(.88, low + .02) + .015, .14}, s));
  if (low + .02 < .88) { // arms that reach further down than that
    Join(all, Wrap(body, skin, {-.40, low + .02, -.10}, {-.207, .895, .12}, s));
    Join(all, Wrap(body, skin, {.207, low + .02, -.10}, {.40, .895, .12}, s));
  }
  skin.cell = .0052 * fine;
  Join(all, Wrap(body, skin, {-.13, 1.535, -.15}, {.13, 1.80, .14}, s));
  Join(all, Wrap(body, skin, {-.20, -.01, -.21}, {-.04, .10, .08}, s));
  Join(all, Wrap(body, skin, {.04, -.01, -.21}, {.20, .10, .08}, s));
  return all;
}
void Hands3(Hide& to, const Skeleton& s, Skin skin, double w, double r, double claw, double fine) {
  Shape hands;
  Hand(hands.lumps, s.at[kHandL], s.tip[kHandL], s.tip[kFingerL], {0, .06, -1}, {.95, 0, .1}, w, r, claw);
  Pair(hands.lumps, Cone(Blend(s.at[kForeL], s.at[kHandL], .82), s.at[kHandL], r * 2.2, r * 2.1, .02));
  skin.cell = .0046 * fine;
  const double top = s.at[kHandL].y + .05, low = s.tip[kFingerL].y - .05, x = s.at[kHandL].x;
  Join(to, Wrap(hands, skin, {x - .10, low, -.14}, {x + .09, top, .09}, s));
  Join(to, Wrap(hands, skin, {-x - .09, low, -.14}, {-x + .10, top, .09}, s));
}

// ------------------------------------------------------------------ a wretch: skin and bones in what is left of its clothes

Body Wretch(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0x3E7Cu));
  const uint32_t salt = Hash(look, 0x3E7Du);
  Frame3 f;
  f.chest = .98; f.waist = .84; f.arm = .80; f.leg = .80;
  f.tall = r.Range(1.62, 1.80);
  const Skeleton s = out.bones = Lengthened(.03);
  Shape body;
  std::vector<Lump>& b = body.lumps;
  Trunk3(b, s, f);
  Feet3(b, s, .95);
  Skull3(b, 1, 1);
  b.push_back(Cone({-.020, 1.545, -.060}, {.020, 1.545, -.060}, .018, .018, .022)); // the chin, far down
  Pair(b, Cone({-.052, 1.600, .0}, {-.030, 1.550, -.045}, .012, .012, .018));
  Pair(b, Cone({-.020, 1.633, -.086}, {-.056, 1.612, -.048}, .010, .009, .014)); // cheekbones
  Pair(b, Cone({-.008, 1.648, -.092}, {-.048, 1.647, -.070}, .010, .009, .013)); // brows
  Pair(b, Not(Egg({-.030, 1.627, -.098}, {.021, .018, .028}, .010)));
  Pair(b, Not(Egg({-.040, 1.578, -.070}, {.012, .024, .014}, .016)));
  Pair(b, Not(Egg({-.006, 1.596, -.100}, {.0045, .010, .012}, .004))); // the nose has gone
  b.push_back(Not(Egg({0, 1.560, -.088}, {.026, .013, .024}, .005)));   // and the lips
  Pair(b, Egg({-.077, 1.612, .018}, {.008, .022, .013}, .008));
  body.relief = [salt](V3 p) { return .0026 * (Ridges(p * 21.0 + V3{salt * .001, 0, 0}, 2) - .55) + .0016 * Noise(p * 62.0) - .0022 * std::max(0.0, Noise(p * 13.0 + V3{0, salt * .002, 0}) - .35) * 3; };
  body.most = .006;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0076 * fine;
  skin.colour = [salt](V3 p, V3) {
    const double m = Noise(p * 7.0 + V3{salt * .013, 0, 0}), n = Noise(p * 24.0 + V3{0, salt * .01, 0});
    V3 c = Blend(V3{.33, .23, .17}, V3{.24, .19, .15}, .5 + .5 * m);
    c = Blend(c, V3{.30, .135, .095}, Step01(.15, .75, m + .35 * n) * .75);       // raw, where it itches
    c = Blend(c, V3{.42, .36, .29}, Step01(.35, .8, Noise(p * 40.0) + .3 * n) * .5); // flaking
    const double v = std::pow(Ridges(p * 13.0 + V3{2, 0, salt * .02}, 2), 12);
    c = Blend(c, V3{.13, .10, .10}, v * .6);
    c = Blend(c, V3{.075, .058, .045}, std::max(Step01(.95, .74, p.y) * (std::abs(p.x) > .2 ? 1 : 0), Step01(.10, .0, p.y)) * .7);
    c = c * (1 - .75 * Step01(.034, .012, Length({std::abs(p.x) - .030, p.y - 1.626, p.z + .080})));
    if (p.y < 1.575 && p.y > 1.42 && p.z < -.01) c = Blend(c, V3{.075, .05, .03}, .75 * Step01(.35, .75, Ridges({p.x * 34, p.y * 3.0, salt * .1}, 1)) * Step01(.045, .015, std::abs(p.x))); // something brown has run down
    return c;
  };
  Hide hide = Hull(body, skin, s, fine);
  Hands3(hide, s, skin, .080, .0090, .5, fine);
  out.hides.push_back(std::move(hide));

  // what is left of a shirt and of trousers
  std::vector<Lump> cloth;
  Frame3 wide = f;
  wide.bony = false; wide.chest = 1.06; wide.waist = 1.02; wide.arm = 1.12; wide.leg = 1.12;
  Trunk3(cloth, s, wide);
  Shape shirt, trousers;
  shirt.lumps = trousers.lumps = cloth;
  const double hem = r.Range(.98, 1.10), sleeveL = r.Range(1.08, 1.34), sleeveR = r.Range(1.02, 1.30), legL = r.Range(.18, .52), legR = r.Range(.14, .46);
  const auto Torn = [salt](V3 p, double off) { return .035 * Noise(p * 17.0 + V3{off, salt * .003, 0}) + .018 * Noise(p * 48.0 + V3{off, 0, 0}); };
  const auto Holes = [salt](V3 p) { return .010 - .05 * std::max(0.0, Noise(p * 8.5 + V3{salt * .02, 3, 0}) - .42); };
  shirt.relief = [salt](V3 p) { return .0040 * (Ridges({p.x * 9, p.y * 5 + 2 * p.x, p.z * 9 + salt * .01}, 2) - .5); };
  trousers.relief = shirt.relief;
  shirt.most = trousers.most = .006;
  shirt.cut = [=](V3 p, double d) {
    d = std::max({d, p.y - 1.462 + 2.0 * std::max(0.0, .05 - std::abs(p.x)) + .3 * std::max(0.0, -p.z), (hem - p.y) + Torn(p, 1)});
    if (std::abs(p.x) > .185) d = std::max(d, (p.x < 0 ? sleeveL : sleeveR) - p.y + Torn(p, 2));
    return std::max(d, -Holes(p));
  };
  trousers.cut = [=](V3 p, double d) { d = std::max({d, p.y - 1.045 + .3 * Torn(p, 3), (p.x < 0 ? legL : legR) - p.y + Torn(p, 4), std::abs(p.x) - .205}); return p.y > .76 ? d : std::max(d, -Holes(p + V3{1, 0, 0})); };
  static const std::vector<V3> shirts = {{.17, .16, .13}, {.10, .11, .12}, {.20, .15, .10}, {.12, .13, .10}}, legs = {{.050, .048, .046}, {.075, .062, .045}, {.045, .052, .070}};
  const V3 a = r.Pick(shirts), t = r.Pick(legs);
  const auto Dirt = [salt](V3 c) { return [c, salt](V3 p, V3) { return Blend(c * (1 + .16 * Noise(p * 6.0)), V3{.060, .046, .032}, .65 * Step01(-.1, .6, Noise(p * 4.0 + V3{salt * .01, 1, 0}))); }; };
  Skin worn;
  worn.cell = .0088 * fine;
  worn.colour = Dirt(a);
  Hide rags = Wrap(shirt, worn, {-.36, .92, -.16}, {.36, 1.50, .20}, s);
  worn.colour = Dirt(t);
  Join(rags, Wrap(trousers, worn, {-.24, .08, -.16}, {.24, 1.08, .20}, s));
  out.hides.push_back(std::move(rags));

  Hide wet;
  wet.surface = Surface::Gloss;
  for (int side : {-1, 1}) { // no lids: the whole of them shows, and they do not look the same way
    const V3 way = Unit(V3{side * r.Range(-.1, .5), r.Range(-.2, .5), -1});
    AddBall(wet, {side * .030, 1.626, -.0755}, {.0142, .0142, .0142}, kHead, [way](V3 w) { const double off = std::acos(std::clamp(Dot(w, way), -1.0, 1.0)); return off < .22 ? V3{.015, .013, .01} : off < .46 ? V3{.20, .19, .13} : Blend(V3{.52, .44, .33}, V3{.42, .16, .10}, Step01(.8, 1.7, off)); }, 18);
  }
  for (int up : {0, 1}) for (int k = 0; k < 11; ++k) { // teeth where there were some, and where there were none
    const double an = (k - 5) / 5.5 * 1.15, x = std::sin(an) * .025, z = -.064 - std::cos(an) * .018;
    if (r.Chance(.12)) continue;
    AddSpike(wet, {x, up ? 1.5715 : 1.5485, z}, {x + r.Range(-.003, .003), up ? 1.5600 - r.Range(0, .005) : 1.5575 + r.Range(0, .004), z - r.Range(0, .005)}, r.Range(.0026, .0038), V3{.36, .29, .17} * r.Range(.7, 1.1), up ? kHead : kJaw, {}, 5);
  }
  out.hides.push_back(std::move(wet));

  Hide hair;
  hair.surface = Surface::Hair;
  Shape head;
  Skull3(head.lumps, 1, 1);
  Comb c;
  c.length = r.Range(.07, .20); c.width = .0030; c.sink = .55; c.stand = .16; c.hang = .4; c.aim = 0; c.count = static_cast<int>(420 / fine); c.steps = 7;
  c.colour = {.055, .046, .038};
  c.way = [](V3, V3 d) { return Unit(V3{d.x * .8, -.6, d.z * .4 + .3}); };
  c.grows = [salt](V3 d) { return d.y > .12 && (d.z > -.55 || d.y > .75) && Noise(d * 3.1 + V3{salt * .011, 0, 0}) > -.05; }; // in patches
  Grow(hair, head, {0, 1.655, .010}, V3{.076, .098, .098}, c, s, r);
  out.hides.push_back(std::move(hair));
  Scale(out, f.tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a duller: there is nothing to tell it by

Body Duller(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0xD011u));
  Frame3 f;
  f.chest = .86; f.waist = .70; f.arm = .74; f.leg = .72; f.bony = false;
  f.tall = r.Range(2.02, 2.12);
  const Skeleton s = out.bones = Lengthened(.19);
  const uint32_t salt = Hash(look, 0xD012u);
  Shape body;
  std::vector<Lump>& b = body.lumps;
  Trunk3(b, s, f);
  Feet3(b, s, .9);
  Skull3(b, .92, .98);
  b.push_back(Egg({0, 1.608, -.046}, {.044, .066, .036}, .05)); // smooth where a face would be
  Pair(b, Not(Egg({-.030, 1.630, -.112}, {.026, .020, .020}, .045)));
  for (int k = 0; k < 6; ++k) Pair(b, Cone({-.024, 1.375 - k * .032, -.055}, {-.082, 1.360 - k * .034, -.026}, .0050, .0050, .024));
  for (double y = 1.02; y < 1.50; y += .042) b.push_back(Egg({0, y, y < 1.25 ? .070 + .07 * (y - 1.0) : .092 - .16 * (y - 1.25)}, {.008, .011, .010}, .013));
  body.relief = [salt](V3 p) { return .0013 * (Ridges({p.x * 30, p.y * 11, p.z * 30 + salt * .01}, 2) - .5) + .0007 * Noise(p * 80.0); };
  body.most = .003;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0076 * fine;
  skin.colour = [salt](V3 p, V3) {
    const double m = Noise(p * 5.0 + V3{salt * .01, 0, 0});
    V3 c = V3{.066, .068, .072} * (1 + .22 * m + .12 * Noise(p * 31.0));
    c = Blend(c, V3{.12, .122, .126}, .5 * Step01(.2, .7, Noise(p * 13.0)));
    if (p.y > 1.55 && p.z < -.02) c = c * 1.25;
    return Blend(c, V3{.022, .022, .024}, .8 * Step01(.86, .62, p.y) * (std::abs(p.x) > .2 ? 1 : 0));
  };
  Hide hide = Hull(body, skin, s, fine);
  Hands3(hide, s, skin, .078, .0086, .25, fine);
  out.hides.push_back(std::move(hide));
  Scale(out, f.tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a partygoer =)

Body Partygoer(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0xFA47u));
  Frame3 f;
  f.chest = 1.12; f.waist = 1.02; f.arm = .92; f.leg = 1.42; f.bony = false;
  f.tall = r.Range(1.92, 2.02);
  const Skeleton s = out.bones = Lengthened(.26);
  const uint32_t salt = Hash(look, 0xFA48u);
  Shape body;
  std::vector<Lump>& b = body.lumps;
  const auto L = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto E = [&](int j) { return s.tip[static_cast<size_t>(j)]; };
  // trunk and thick, blocky legs; the arms are hoses
  b.push_back(Cone({-.064, 1.335, .022}, {.064, 1.335, .022}, .092, .092, .06));
  b.push_back(Cone({-.056, 1.18, .016}, {.056, 1.18, .016}, .086, .086, .07));
  b.push_back(Cone({-.062, 1.01, .014}, {.062, 1.01, .014}, .088, .088, .06));
  Pair(b, Cone({-.03, 1.450, .032}, {-.150, 1.425, .028}, .034, .036, .06));
  b.push_back(Cone({0, 1.42, .030}, {0, 1.58, .006}, .056, .052, .05));
  Pair(b, Cone(L(kArmL), E(kArmL), .034, .029, .03));
  Pair(b, Cone(L(kForeL), E(kForeL), .029, .030, .02));
  Pair(b, Cone(L(kHandL), Blend(L(kFingerL), E(kFingerL), .25), .030, .050, .02)); // and open out at their ends
  Pair(b, Not(Cone(Blend(L(kFingerL), E(kFingerL), .12), Blend(L(kFingerL), E(kFingerL), .75), .030, .043, .010)));
  Pair(b, Cone(L(kThighL), E(kThighL), .086, .070, .05));
  Pair(b, Cone(L(kShinL), E(kShinL) + V3{0, -.03, 0}, .070, .064, .04));
  Pair(b, Cone(L(kFootL) + V3{0, -.040, .025}, E(kFootL) + V3{0, .018, .02}, .050, .046, .04));
  // the shell over its chest, shut down the middle
  b.push_back(Egg({0, 1.295, -.026}, {.128, .130, .082}, .008));
  b.push_back(Not(Cone({0, 1.42, -.106}, {0, 1.17, -.106}, .0050, .0050, .005)));
  // the head: round, smooth, and a smile cut into it
  b.push_back(Egg({0, 1.660, .004}, {.100, .116, .104}, .03));
  Pair(b, Not(Egg({-.034, 1.696, -.106}, {.0125, .024, .030}, .004)));
  const int bits = 12;
  for (int k = 0; k < bits; ++k) {
    const auto At = [](double u) { const double x = (u - .5) * .128; return V3{x, 1.604 + 9.4 * x * x, -std::sqrt(std::max(.0, 1 - x * x / .0100 - std::pow((1.604 + 9.4 * x * x - 1.660) / .116, 2))) * .104 - .001}; };
    b.push_back(Not(Cone(At(k / static_cast<double>(bits)), At((k + 1.0) / bits), .0082, .0082, .003)));
  }
  body.relief = [salt](V3 p) {
    const double fold = std::abs(p.x) > .2 ? .0030 * std::sin((p.y + .3 * p.x) * 210) : 0; // rings round the hoses
    return fold + .0016 * (Ridges(p * 17.0 + V3{salt * .01, 0, 0}, 2) - .5) + .0008 * Noise(p * 75.0);
  };
  body.most = .005;
  static const std::vector<V3> tones = {{.72, .47, .035}, {.72, .47, .035}, {.72, .47, .035}, {.70, .44, .05}, {.50, .055, .040}, {.060, .16, .42}};
  const V3 tone = r.Pick(tones);
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0076 * fine;
  skin.colour = [tone, salt](V3 p, V3 n) {
    V3 c = tone * (1 + .14 * Noise(p * 6.0 + V3{salt * .01, 0, 0}) + .06 * Noise(p * 33.0));
    c = Blend(c, V3{.16, .10, .03}, .55 * Step01(.35, .85, Ridges(p * 7.0 + V3{0, salt * .01, 0}, 3) * Ridges(p * 2.2, 1) * 1.5));
    c = Blend(c, V3{.12, .085, .035}, .6 * Step01(.16, .0, p.y));
    if (p.y > 1.55 && p.z < -.055) { // what was cut is dark inside, and has run a little
      const double u = p.x / .128, line = 1.604 + 9.4 * p.x * p.x, in = std::abs(u) < .54 ? Step01(.0125, .0080, std::abs(p.y - line)) : 0, eye = Step01(1.25, .95, Length({(std::abs(p.x) - .034) / .0125, (p.y - 1.696) / .024, 0}));
      c = Blend(c, V3{.020, .010, .006}, std::max(in, eye) * (.88 + .1 * n.z));
      const double run = Step01(.62, .85, Ridges({p.x * 60, 3, salt * .1}, 1)) * Step01(.050, .0, std::min(line, 1.68) - p.y) * (p.y < line && std::abs(u) < .5 ? 1 : 0);
      c = Blend(c, V3{.06, .028, .010}, run * .7);
    }
    const double mouth = std::abs(p.x) > .22 ? Step01(.030, .018, std::abs(p.x - (p.x < 0 ? -1 : 1) * .287)) * Step01(.66, .60, p.y) : 0;
    return Blend(c, V3{.09, .018, .015}, mouth * .85);
  };
  Hide hide = Wrap(body, skin, {-.40, .89, -.17}, {.40, 1.560, .19}, s);
  Join(hide, Wrap(body, skin, {-.23, .095, -.16}, {.23, .905, .16}, s));
  skin.cell = .0050 * fine;
  Join(hide, Wrap(body, skin, {-.14, 1.545, -.15}, {.14, 1.80, .14}, s));
  Join(hide, Wrap(body, skin, {-.24, -.02, -.24}, {-.02, .11, .12}, s));
  Join(hide, Wrap(body, skin, {.02, -.02, -.24}, {.24, .11, .12}, s));
  Join(hide, Wrap(body, skin, {-.42, .42, -.14}, {-.216, .905, .14}, s));
  Join(hide, Wrap(body, skin, {.216, .42, -.14}, {.42, .905, .14}, s));
  out.hides.push_back(std::move(hide));
  Hide teeth;
  teeth.surface = Surface::Gloss;
  for (int side = 0; side < 2; ++side) { // hooks round the mouths at the ends of its arms, in two rows
    const int j = side ? kFingerR : kFingerL;
    const V3 a = L(j), e = E(j), along = Unit(e - a), u = Unit(Cross(along, {0, 0, 1})), w = Cross(along, u);
    for (int row = 0; row < 2; ++row) for (int k = 0; k < 11; ++k) {
      const double an = (k + .5 * row) / 11.0 * 2 * 3.14159265, rad = row ? .031 : .039;
      const V3 out3 = u * std::cos(an) + w * std::sin(an), from = Blend(a, e, row ? .22 : .34) + out3 * rad;
      AddSpike(teeth, from, from - out3 * .017 + along * .012, .0034, {.50, .42, .26}, j, along * .006, 5);
    }
  }
  out.hides.push_back(std::move(teeth));
  Scale(out, f.tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a drowner, in its raincoat

Body Drowner(uint32_t look, double fine) {
  Rng r(Hash(look, 0xD20Au));
  Person p;
  p.face = true;
  p.wear = 5;
  p.cut = 3;
  p.tall = r.Range(1.84, 1.97);
  p.broad = .96;
  p.stout = 0;
  p.skin = {.115, .122, .118};
  p.hair = {.030, .032, .028};
  p.top = V3{.36, .235, .035} * r.Range(.8, 1);
  p.legs = {.050, .056, .060};
  p.shoes = {.018, .018, .019};
  Body out = Someone(p, look, fine);
  Scale(out, 1.75 / p.tall); // to add to it in the measure it was made in
  const Skeleton s = out.bones;
  // the hood, always up; long boots
  Shape hood;
  hood.lumps = {Egg({0, 1.657, .012}, {.113, .136, .124}, .03), Cone({-.045, 1.505, .030}, {.045, 1.505, .030}, .078, .078, .05), Not(Egg({0, 1.650, .012}, {.099, .120, .109}, .01)), Not(Egg({0, 1.608, -.125}, {.068, .090, .092}, .012))};
  hood.relief = [look](V3 q) { return .0030 * (Ridges({q.x * 11, q.y * 7, q.z * 11 + look * .3}, 2) - .5); };
  hood.cut = [](V3 q, double d) { return std::max(d, 1.462 - q.y); };
  const V3 coat = p.top;
  Skin rubber;
  rubber.cell = .0070 * fine;
  rubber.colour = [coat, look](V3 q, V3) { return Blend(coat * (1 + .10 * Noise(q * 7.0)), V3{.09, .085, .045}, .75 * Step01(-.05, .7, Noise(q * 4.4 + V3{look * .7, 0, 0}) + .25 * Noise(q * 19.0))); };
  Hide more = Wrap(hood, rubber, {-.17, 1.44, -.16}, {.17, 1.83, .19}, s);
  Shape boots;
  Pair(boots.lumps, Cone(s.at[kShinL] + V3{0, -.08, .004}, s.at[kFootL] + V3{0, -.01, .006}, .079, .061, .03));
  Pair(boots.lumps, Cone(s.at[kFootL] + V3{0, -.030, .022}, s.tip[kFootL] + V3{0, .022, .02}, .050, .047, .04));
  boots.cut = [](V3 q, double d) { return std::max(d, q.y - .405); };
  rubber.colour = [](V3 q, V3) { return V3{.016, .017, .018} * (1 + .5 * std::max(0.0, Noise(q * 9.0))); };
  Join(more, Wrap(boots, rubber, {-.23, -.02, -.24}, {.23, .43, .14}, s));
  out.hides.push_back(std::move(more));
  Scale(out, p.tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a clump: arms and legs, and somewhere among them a mouth

Body Clump(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0xC1A9u));
  const uint32_t salt = Hash(look, 0xC1AAu);
  Skeleton& s = out.bones;
  const V3 mid{0, .37, 0};
  s.at.fill(mid);
  s.tip.fill(mid + V3{0, .02, 0});
  Set(s, kPelvis, mid - V3{0, .03, 0}, mid + V3{0, .06, 0});
  s.tall = .75;
  static const int limb[6][4] = {{kArmR, kForeR, kHandR, kFingerR}, {kArmL, kForeL, kHandL, kFingerL}, {kThighL, kShinL, kFootL, -1}, {kThighR, kShinR, kFootR, -1}, {kSpine, kChest, kNeck, -1}, {kHead, kJaw, kHang, -1}};
  static const double way[6] = {.20, -.95, -2.05, 2.25, 1.25, 3.05}; // from the front to its right
  static const double thick[6] = {.80, 1, 1.35, 1.25, .92, 1.1};
  Shape body, ends;
  std::vector<Lump>& b = body.lumps;
  b = {Egg(mid, {.165, .125, .175}, .05), Egg(mid + V3{.07, .06, .06}, {.10, .085, .10}, .05), Egg(mid + V3{-.08, .03, -.03}, {.11, .10, .10}, .05), Egg(mid + V3{-.02, -.05, .09}, {.10, .08, .10}, .05)};
  std::vector<V3> knees;
  for (int q = 0; q < 6; ++q) {
    const V3 o{std::sin(way[q]), 0, -std::cos(way[q])};
    const double far = (q == 0 ? .66 : .56) + r.Range(-.03, .03), k = thick[q];
    const V3 root = mid + o * .115 + V3{0, .02, 0}, knee = o * (far * .60) + V3{0, .56 + r.Range(-.04, .04), 0}, wrist = o * far + V3{0, .055, 0}, tip = o * (far + .13) + V3{0, .014, 0};
    Set(s, limb[q][0], root, knee);
    Set(s, limb[q][1], knee, wrist);
    Set(s, limb[q][2], wrist, limb[q][3] >= 0 ? Blend(wrist, tip, .5) : tip);
    if (limb[q][3] >= 0) Set(s, limb[q][3], Blend(wrist, tip, .5), tip);
    knees.push_back(knee);
    b.push_back(Cone(mid + o * .06, root, .070, .052 * k, .06));
    b.push_back(Cone(root, knee, .044 * k, .031 * k, .03));
    b.push_back(Egg(Blend(root, knee, .45) + V3{0, .008, 0}, {.044 * k, .042 * k, .044 * k}, .05));
    b.push_back(Egg(knee, V3{.036, .034, .036} * k, .02));
    b.push_back(Cone(knee, wrist, .031 * k, .021 * k, .02));
    b.push_back(Egg(Blend(knee, wrist, .25), V3{.036, .050, .036} * k, .03));
    // a hand put down flat, or a foot
    const V3 side = Unit(Cross(o, {0, 1, 0}));
    const V3 knuckle = o * (far + .070) + V3{0, .030, 0};
    ends.lumps.push_back(Cone(Blend(knee, wrist, .85), wrist, .023 * k, .022 * k, .02));
    ends.lumps.push_back(Cone(wrist, knuckle - side * .020, .024, .018, .014));
    ends.lumps.push_back(Cone(wrist, knuckle + side * .020, .024, .018, .014));
    for (int f = 0; f < 5; ++f) {
      const double off = (f - 2) / 2.0, len = (f == 0 ? .055 : .082 - .012 * std::abs(off - .1));
      const V3 from = f == 0 ? Blend(wrist, knuckle, .4) - side * .026 : knuckle + side * (off * .034), d = Unit(o + side * (off * (f == 0 ? 1.3 : .42))), m = from + d * (len * .5) + V3{0, .012, 0}, e = from + d * len + V3{0, .010 - from.y, 0};
      ends.lumps.push_back(Cone(from, m, .0098, .0088, .006));
      ends.lumps.push_back(Cone(m, e, .0088, .0064, .004));
    }
  }
  // others that reach nothing, folded over one another
  for (int k = 0; k < 13; ++k) {
    const double a = k * 2.4 + r.Range(-.5, .5), up = r.Range(.05, 1.25);
    const V3 o{std::sin(a) * std::cos(up), std::sin(up), -std::cos(a) * std::cos(up)}, from = mid + o * .11, el = from + Unit(o + V3{r.Range(-.6, .6), r.Range(-.2, .8), r.Range(-.6, .6)}) * r.Range(.10, .16), end = el + Unit(mid - el + V3{r.Range(-.25, .25), r.Range(-.05, .2), r.Range(-.25, .25)}) * r.Range(.09, .15);
    const double t = r.Range(.6, .95);
    b.push_back(Cone(from, el, .036 * t, .027 * t, .03));
    b.push_back(Egg(el, V3{.030, .030, .030} * t, .015));
    b.push_back(Cone(el, end, .027 * t, .019 * t, .015));
    const V3 d = Unit(end - el), side = Unit(Cross(d, {.3, 1, .2}));
    for (int f = 0; f < 4; ++f) b.push_back(Cone(end + side * ((f - 1.5) * .011), end + d * .055 + side * ((f - 1.5) * .017) - o * .02, .0082, .0060, .006));
  }
  const V3 mouth = mid + V3{0, -.015, -.185};
  b.push_back(Egg(mouth + V3{0, 0, .04}, {.085, .070, .060}, .04));
  b.push_back(Not(Egg(mouth, {.056, .036, .070}, .012)));
  body.relief = [salt](V3 p) { return .0040 * (Ridges(p * 15.0 + V3{salt * .001, 0, 0}, 2) - .5) + .0020 * (Ridges(p * 48.0, 1) - .5) + .0009 * Noise(p * 90.0); };
  body.most = .008;
  ends.relief = [](V3 p) { return .0016 * (Ridges(p * 55.0, 1) - .5); };
  ends.most = .003;
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0066 * fine;
  skin.colour = [salt, mouth](V3 p, V3) {
    const double m = Noise(p * 5.5 + V3{salt * .01, 0, 0});
    V3 c = Blend(V3{.42, .31, .24}, V3{.30, .24, .205}, .5 + .5 * m); // not all from one body
    c = Blend(c, V3{.20, .115, .078}, .8 * Step01(.25, .6, Noise(p * 3.3 + V3{0, salt * .02, 4})));
    c = Blend(c, V3{.50, .45, .39}, .55 * Step01(.62, .9, Ridges(p * 26.0, 2)));    // dry, cracked
    c = Blend(c, V3{.10, .065, .050}, .55 * Step01(.70, .95, Ridges(p * 9.0 + V3{1, 2, 3}, 2)));
    c = Blend(c, V3{.13, .10, .075}, .6 * Step01(.10, .0, p.y));
    return Blend(c, V3{.050, .014, .012}, Step01(.075, .040, Length(p - mouth)));
  };
  Hide hide = Wrap(body, skin, {-.62, .07, -.75}, {.62, .72, .68}, s);
  skin.cell = .0050 * fine;
  for (int q = 0; q < 6; ++q) { const V3 c = Blend(s.at[static_cast<size_t>(limb[q][2])], V3{std::sin(way[q]), 0, -std::cos(way[q])} * .72, .4); Join(hide, Wrap(ends, skin, {c.x - .13, -.01, c.z - .13}, {c.x + .13, .16, c.z + .13}, s)); }
  out.hides.push_back(std::move(hide));
  Hide wet;
  wet.surface = Surface::Gloss;
  for (int row = 0; row < 2; ++row) for (int k = 0; k < 16; ++k) {
    const double a = (k + .5 * row) / 16.0 * 6.2831853;
    const V3 o{std::cos(a) * .050, std::sin(a) * .033, 0}, from = mouth + o + V3{0, 0, row ? .012 : -.018};
    AddSpike(wet, from, from - o * r.Range(.42, .68) + V3{0, 0, -.014}, r.Range(.0034, .0050), V3{.52, .45, .32} * r.Range(.75, 1.05), kPelvis, {0, 0, -.004}, 5);
  }
  for (int k = 0; k < 3; ++k) { // eyes, where nobody would look for them
    const double a = r.Range(-1.1, 1.1);
    const V3 o = Unit(V3{std::sin(a), r.Range(.45, .8), -std::cos(a)});
    double d = .05;
    while (d < .4 && body.Plain(mid + o * d) < -.004) d += .003;
    AddBall(wet, mid + o * (d - .002), {.0135, .0135, .0135}, kPelvis, [o](V3 w) { const double off = std::acos(std::clamp(Dot(w, o), -1.0, 1.0)); return off < .25 ? V3{.01, .01, .01} : off < .55 ? V3{.10, .12, .10} : V3{.55, .47, .40}; }, 14);
  }
  out.hides.push_back(std::move(wet));
  return out;
}

// ------------------------------------------------------------------ a moth as big as a dinner plate

Body Moth(uint32_t look, double) {
  Body out;
  const bool female = look % 5 < 2;
  Rng r(Hash(look, 0x307Au));
  Skeleton& s = out.bones;
  s.at.fill({0, 0, 0});
  s.tip.fill({0, .005, 0});
  Set(s, kPelvis, {0, 0, .0}, {0, 0, -.03});
  Set(s, kSpine, {0, -.002, .02}, {0, -.010, .10});
  Set(s, kChest, {0, 0, -.004}, {0, 0, -.034});
  Set(s, kNeck, {0, 0, -.036}, {0, 0, -.040});
  Set(s, kHead, {0, 0, -.042}, {0, 0, -.060});
  Both(s, kArmL, {-.014, .012, -.018}, {-.115, .012, -.035});
  Both(s, kForeL, {-.115, .012, -.035}, {-.225, .012, -.030});
  Both(s, kThighL, {-.013, .009, .006}, {-.075, .009, .050});
  Both(s, kShinL, {-.075, .009, .050}, {-.135, .009, .095});
  s.tall = .30;
  const uint32_t salt = Hash(look, 0x307Bu);
  const V3 dark = female ? V3{.085, .060, .040} : V3{.13, .10, .072}, pale = female ? V3{.30, .23, .15} : V3{.36, .30, .22};
  Shape body;
  const double big = female ? 1.25 : 1;
  body.lumps = {Egg({0, .002, -.016}, V3{.017, .017, .024} * big, .01), Cone({0, -.002, .008}, {0, -.010, .070 * big}, .0130 * big, .0100 * big, .01), Cone({0, -.010, .070 * big}, {0, -.013, .088 * big}, .0095 * big, .003, .008), Egg({0, .001, -.046}, {.0105, .0100, .0100}, .006)};
  body.relief = [](V3 p) { return p.z > .012 ? .0010 * std::sin(p.z * 620) : .0008 * Noise(p * 300.0); };
  body.most = .002;
  Skin fur;
  fur.surface = Surface::Hair;
  fur.cell = .0032;
  fur.colour = [dark, pale](V3 p, V3) { return p.z > .012 ? Blend(dark, pale, .5 + .5 * std::sin(p.z * 620)) : Blend(dark, pale, .35 + .3 * Noise(p * 160.0)); };
  Hide thorax = Wrap(body, fur, {-.035, -.035, -.07}, {.035, .035, .13}, s);
  Comb c;
  c.length = .017; c.width = .0016; c.sink = 0; c.stand = .8; c.hang = 0; c.aim = 0; c.count = 520; c.steps = 3;
  c.colour = pale * .8;
  c.way = [](V3, V3 d) { return Unit(d + V3{0, 0, .8}); };
  c.grows = [](V3) { return true; };
  Grow(thorax, body, {0, .002, -.016}, V3{.019, .019, .026} * big, c, s, r);
  for (int side : {-1, 1}) { // antennae like feathers
    V3 p{side * .005, .008, -.052};
    Strand stem;
    stem.out = {0, 1, 0}; stem.width = .0011; stem.colour = dark;
    for (int k = 0; k < 9; ++k) {
      stem.line.push_back(p);
      if (k > 1) for (double e : {-1.0, 1.0}) { Strand barb; barb.out = {0, 1, 0}; barb.width = .0008; barb.colour = pale * .8; barb.line = {p, p + V3{side * .004 + e * .006, .001, -e * .006}, p + V3{side * .006 + e * (.013 - k * .0009), .002, -e * .010}}; AddStrand(thorax, barb, s); }
      p = p + V3{side * .0052, .0014, -.0052 + k * .0005};
    }
    AddStrand(thorax, stem, s);
  }
  out.hides.push_back(std::move(thorax));

  Hide wings;
  wings.surface = Surface::Cloth;
  const double span = female ? .245 : .185;
  for (int pair = 0; pair < 2; ++pair) for (int side : {-1, 1}) for (int face : {-1, 1}) {
    constexpr int kU = 22, kV = 12;
    const int j0 = pair ? (side < 0 ? kThighL : kThighR) : (side < 0 ? kArmL : kArmR), j1 = j0 + 1;
    const uint32_t first = static_cast<uint32_t>(wings.rest.Verts());
    for (int u = 0; u <= kU; ++u) for (int v = 0; v <= kV; ++v) {
      const double a = u / static_cast<double>(kU), e = v / static_cast<double>(kV);
      double x, z;
      if (!pair) { // the front one: a long leading edge, a scalloped end
        const double front = -.018 - .075 * std::sin(a * 1.9) * (1 - .35 * a), back = .012 + .055 * std::sin(a * 2.6) - .030 * a;
        x = .012 + a * span * (1 - .20 * e * a); z = (front + (back - front) * e) * (span / .22);
      } else {
        const double front = .000 + .030 * a, back = .030 + .115 * std::sin(.35 + a * 2.2);
        x = .010 + a * span * .68; z = (front + (back - front) * e) * (span / .22);
      }
      z += .0035 * std::sin(a * 40 + pair) * (e > .9 ? 1 : 0);
      const double vein = std::pow(.5 + .5 * std::cos(e * 34 + a * 4), 10), edge = std::max(Step01(.82, 1, a), Step01(.80, 1, e)), band = std::pow(.5 + .5 * std::sin(a * 15 + 2.2 * std::sin(e * 5) + (pair ? 1 : 0)), 3);
      const double spot = Length({(a - .58) / .11, (e - .45) / .17, 0}); // an eye on each
      const double n = Noise({x * 60 + salt * .01, z * 60, 0});
      V3 col = Blend(pale * (.92 + .16 * n), dark, .55 * band + .25 * vein);
      col = Blend(col, dark * .6, edge * .7);
      if (spot < 1.3) col = Blend(col, spot < .42 ? V3{.015, .012, .010} : spot < .72 ? V3{.46, .30, .10} : dark * .5, Step01(1.3, 1.05, spot));
      const V3 p{side * x, .012 - .003 * pair + .010 * std::sin(a * 2.4) * (1 - e * .6) + face * .0004, z};
      const float far = static_cast<float>(Step01(.32, .72, a));
      Hide::Pull pull{{static_cast<uint8_t>(j0), static_cast<uint8_t>(j1), 0, 0}, {1 - far, far, 0, 0}};
      Push(wings, p, {0, static_cast<double>(face), 0}, x * 6, z * 6, col, pull);
    }
    for (int u = 0; u < kU; ++u) for (int v = 0; v < kV; ++v) {
      const uint32_t i = first + static_cast<uint32_t>(u * (kV + 1) + v), n = kV + 1;
      mesh::flesh::Facing(wings, i, i + 1, i + n);
      mesh::flesh::Facing(wings, i + 1, i + n + 1, i + n);
    }
  }
  out.hides.push_back(std::move(wings));

  Hide hard;
  hard.surface = Surface::Gloss;
  for (int side : {-1, 1}) {
    AddBall(hard, {side * .0085, .003, -.0505}, {.0058, .0064, .0058}, kHead, [](V3) { return V3{.020, .012, .010}; }, 12);
    for (int k = 0; k < 3; ++k) { // legs, hanging
      const V3 a{side * .010, -.010, -.028 + k * .013}, m = a + V3{side * .022, -.012, (k - 1) * .012}, e = m + V3{side * .006, -.028, (k - 1) * .010};
      AddSpike(hard, a, m, .0017, dark * .8, kChest, {}, 5);
      AddSpike(hard, m, e, .0013, dark * .7, kChest, {}, 5);
    }
    if (female) AddSpike(hard, {side * .004, -.004, -.054}, {side * .0012, -.010, -.069}, .0022, {.07, .035, .02}, kHead, {side * .003, 0, 0}, 5);
  }
  if (!female) AddSpike(hard, {0, -.004, -.054}, {0, -.026, -.070}, .0012, {.05, .035, .025}, kHead, {0, .004, -.006}, 5);
  out.hides.push_back(std::move(hard));
  Scale(out, 1.12); // these are large ones
  return out;
}

