// The bodies of the six that came later: a wretch, a duller, a partygoer, a drowner, a clump and a moth. Part of
// YRBeastBody.cpp. After the descriptions of the Backrooms Wiki (CREDITS.md), in our own shapes.

/** Upright, with arms that much longer. */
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

// ------------------------------------------------------------------ a wretch: skin and bones in what is left of its clothes

Body Wretch(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0x3E7Cu));
  const uint32_t salt = Hash(look, 0x3E7Du);
  const double tall = r.Range(1.62, 1.80);
  const Skeleton s = out.bones = Lengthened(.03);
  figure::Figure figure = figure::Mixed({{figure::kStarved, .95}, {figure::kSouth, r.Range(0, .4)}, {figure::kLoose, .85}});
  figure.Open(r.Range(.16, .34));
  figure::Fit fit;
  for (int j : {kPelvis, kSpine, kChest}) fit.thick[static_cast<size_t>(j)] = .96;
  figure::Into(figure, s, fit);
  Set(out.bones, kJaw, figure.at[kJaw], figure.tip[kJaw]);
  figure::Cover skin;
  skin.relief = [salt](const figure::Spot& q) {
    if (q.part[figure::kTooth] > 0) return 0.0;
    const V3 p = q.p;
    const double calm = 1 - .75 * static_cast<double>(q.part[figure::kFace]);
    return calm * (.0022 * (Ridges(p * 21.0 + V3{salt * .001, 0, 0}, 2) - .55) - .0045 * std::max(0.0, Noise(p * 13.0 + V3{0, salt * .002, 0}) - .35)) + .0010 * Noise(p * 62.0);
  };
  skin.colour = [salt](const figure::Spot& q, V3) {
    const V3 p = q.p, h = q.home;
    if (q.part[figure::kTooth] > .5f) return V3{.12, .065, .04};
    const double m = Noise(p * 7.0 + V3{salt * .013, 0, 0}), n = Noise(p * 24.0 + V3{0, salt * .01, 0});
    V3 c = Blend(V3{.34, .25, .19}, V3{.24, .20, .16}, .5 + .5 * m) * (1 + .08 * Noise(p * 95.0));
    c = Blend(c, V3{.27, .115, .085}, Step01(.15, .75, m + .35 * n) * .75);                    // raw, where it itches
    c = Blend(c, V3{.42, .36, .29}, Step01(.35, .8, Noise(p * 40.0) + .3 * n) * .5);           // flaking
    c = Blend(c, V3{.13, .10, .10}, std::pow(Ridges(p * 13.0 + V3{2, 0, salt * .02}, 2), 13) * .6);
    c = Blend(c, V3{.075, .058, .045}, std::max(Step01(.95, .74, p.y) * (std::abs(p.x) > .2 ? 1 : 0), Step01(.10, .0, p.y)) * .7);
    c = Blend(c, V3{.20, .09, .07}, static_cast<double>(q.part[figure::kLips]) * .6);
    c = Blend(c, V3{.25, .08, .06}, static_cast<double>(q.part[figure::kLids]) * .55);
    c = c * (1 - .55 * std::exp(-std::pow(Length(V3{std::abs(h.x) - .029, h.y - 1.632, h.z + .135}) / .022, 2)));
    if (h.y < 1.56 && h.y > 1.40 && h.z < -.02) c = Blend(c, V3{.075, .05, .03}, .75 * Step01(.35, .75, Ridges({h.x * 34, h.y * 3.0, salt * .1}, 1)) * Step01(.045, .015, std::abs(h.x))); // something brown has run down
    return c;
  };
  out.hides.push_back(figure::Covered(fine <= 1 ? figure.Finer() : figure, skin));

  // what is left of a shirt and of trousers
  Shape shirt, trousers;
  const std::function<double(V3)> skinAt = figure::Around(figure.Cut([](const figure::Spot& q) { return q.home.y < 1.49 && q.home.y > .05; }));
  shirt.also = [skinAt](V3 p) { return skinAt(p) - .007 - .010 * Step01(1.30, 1.12, p.y); };
  shirt.clear = trousers.clear = figure::Clear(figure);
  const std::function<double(V3)> legsAt = figure::Around(figure.Cut([](const figure::Spot& q) { return q.home.y < 1.15 && q.home.y > .05 && q.share[kForeL] + q.share[kForeR] + q.share[kHandL] + q.share[kHandR] + q.share[kFingerL] + q.share[kFingerR] < .1f; }));
  trousers.also = [legsAt](V3 p) { return legsAt(p) - .009 - .006 * Step01(.70, .30, p.y); };
  shirt.lumps = {Cone({-.070, 1.27, -.050}, {.070, 1.27, -.050}, .045, .045, .04), Cone({-.085, 1.33, .022}, {.085, 1.33, .022}, .070, .070, .03), Cone({-.050, 1.10, .015}, {.050, 1.10, .015}, .080, .080, .06)};
  trousers.lumps = {Cone({-.055, .98, .014}, {.055, .98, .014}, .070, .070, .06)};
  shirt.melt = trousers.melt = .014;
  const double hem = r.Range(.98, 1.10), sleeveL = r.Range(1.08, 1.34), sleeveR = r.Range(1.02, 1.30), legL = r.Range(.18, .52), legR = r.Range(.14, .46);
  const auto Torn = [salt](V3 p, double off) { return .035 * Noise(p * 17.0 + V3{off, salt * .003, 0}) + .018 * Noise(p * 48.0 + V3{off, 0, 0}); };
  const auto Holes = [salt](V3 p) { return .010 - .05 * std::max(0.0, Noise(p * 8.5 + V3{salt * .02, 3, 0}) - .42); };
  shirt.relief = [salt](V3 p) { return .0090 * (Ridges({p.x * 8, p.y * 5 + 3 * p.x, p.z * 8 + salt * .01}, 2) - .5); };
  trousers.relief = shirt.relief;
  shirt.most = trousers.most = .009;
  shirt.cut = [=](V3 p, double d) {
    d = std::max({d, p.y - 1.485 + 2.0 * std::max(0.0, .05 - std::abs(p.x)) + .3 * std::max(0.0, -p.z), (hem - p.y) + Torn(p, 1)});
    if (std::abs(p.x) > .185) d = std::max(d, (p.x < 0 ? sleeveL : sleeveR) - p.y + Torn(p, 2));
    return std::max(d, -Holes(p));
  };
  trousers.cut = [=](V3 p, double d) { d = std::max({d, p.y - 1.035 + .3 * Torn(p, 3), (p.x < 0 ? legL : legR) - p.y + Torn(p, 4), std::abs(p.x) - .205}); return p.y > .76 ? d : std::max(d, -Holes(p + V3{1, 0, 0})); };
  static const std::vector<V3> shirts = {{.17, .16, .13}, {.10, .11, .12}, {.20, .15, .10}, {.12, .13, .10}}, legs = {{.050, .048, .046}, {.075, .062, .045}, {.045, .052, .070}};
  const V3 a = r.Pick(shirts), t = r.Pick(legs);
  const auto Dirt = [salt](V3 c) { return [c, salt](V3 p, V3) { return Blend(c * (1 + .16 * Noise(p * 6.0)), V3{.060, .046, .032}, .65 * Step01(-.1, .6, Noise(p * 4.0 + V3{salt * .01, 1, 0}))); }; };
  Skin worn;
  worn.cell = .0088 * fine;
  worn.colour = Dirt(a);
  Hide rags = Wrap(shirt, worn, {-.36, .92, -.18}, {.36, 1.52, .20}, s);
  worn.colour = Dirt(t);
  Join(rags, Wrap(trousers, worn, {-.24, .08, -.16}, {.24, 1.08, .20}, s));
  out.hides.push_back(std::move(rags));

  Hide wet;
  wet.surface = Surface::Gloss;
  // they do not look the same way
  EyesOf(wet, figure, {.20, .19, .14}, 1, salt, {V3{r.Range(-.35, .1), r.Range(-.2, .3), -1}, V3{r.Range(-.1, .35), r.Range(-.2, .3), -1}});
  TeethOf(wet, figure, .0080, .0032, {.34, .27, .15}, .30, .003, r); // where there were some, and where there were none
  out.hides.push_back(std::move(wet));

  Hide hair;
  hair.surface = Surface::Hair;
  const figure::Crown top = figure::CrownOf(figure);
  Shape head;
  head.also = [top](V3 p) { return Length(p - top.middle) < .20 ? top.At(p) : .05; };
  Comb c;
  c.length = r.Range(.07, .20); c.width = .0014; c.sink = .55; c.stand = .16; c.hang = .4; c.aim = 0; c.count = static_cast<int>(1500 / fine); c.steps = 7;
  c.colour = {.055, .046, .038};
  c.way = [](V3, V3 d) { return Unit(V3{d.x * .8, -.6, d.z * .4 + .3}); };
  c.grows = [salt](V3 d) { return d.y > .12 && (d.z > -.55 || d.y > .75) && Noise(d * 3.1 + V3{salt * .011, 0, 0}) > -.05; }; // in patches
  Grow(hair, head, top.middle, V3{.070, .088, .088}, c, s, r);
  out.hides.push_back(std::move(hair));
  Scale(out, tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a duller: there is nothing to tell it by

Body Duller(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0xD011u));
  const double tall = r.Range(2.02, 2.12);
  const Skeleton s = out.bones = Lengthened(.19);
  const uint32_t salt = Hash(look, 0xD012u);
  figure::Figure figure = figure::Mixed({{figure::kBlank, 1}, {figure::kLoose, .85}});
  figure::Fit fit;
  fit.thick.fill(.80);
  for (int j : {kPelvis, kSpine, kChest}) fit.thick[static_cast<size_t>(j)] = .84;
  for (int j : {kHead, kJaw}) fit.thick[static_cast<size_t>(j)] = .96;
  for (int j : {kHandL, kHandR, kFingerL, kFingerR}) fit.thick[static_cast<size_t>(j)] = .92;
  figure::Into(figure, s, fit);
  figure::Cover skin;
  skin.relief = [salt](const figure::Spot& q) { return .0013 * (Ridges({q.p.x * 30, q.p.y * 11, q.p.z * 30 + salt * .01}, 2) - .5) * (1 - .6 * static_cast<double>(q.part[figure::kFace])) + .0006 * Noise(q.p * 80.0); };
  skin.colour = [salt](const figure::Spot& q, V3) {
    const V3 p = q.p;
    const double m = Noise(p * 5.0 + V3{salt * .01, 0, 0});
    V3 c = V3{.066, .068, .072} * (1 + .22 * m + .12 * Noise(p * 31.0));
    c = Blend(c, V3{.12, .122, .126}, .5 * Step01(.2, .7, Noise(p * 13.0)));
    c = Blend(c, V3{.030, .031, .036}, .7 * std::pow(Ridges(p * 12.0 + V3{0, salt * .02, 0}, 2), 13));
    c = c * (1 + .25 * static_cast<double>(q.part[figure::kFace]));
    return Blend(c, V3{.022, .022, .024}, .8 * Step01(.86, .62, p.y) * (std::abs(p.x) > .2 ? 1 : 0));
  };
  out.hides.push_back(figure::Covered(fine <= 1 ? figure.Finer() : figure, skin));
  Scale(out, tall / 1.75);
  return out;
}

// ------------------------------------------------------------------ a partygoer =)

/** The end of one of its arms: a lamprey's mouth, a funnel that opens along `way`. */
struct Sucker {
  V3 at, way;
  static constexpr double kDeep = .050, kWide = .043, kThroat = .009;
  double Along(V3 p) const { return Dot(p - at, way); }                                  // 0 at the rim, less inside
  double Off(V3 p) const { return Length(p - at - way * Along(p)); }
  static double Radius(double h) { return Mix(kThroat, kWide, std::sqrt(std::clamp(1 + h / kDeep, 0.0, 1.0))); }
};

Body Partygoer(uint32_t look, double fine) {
  Body out;
  Rng r(Hash(look, 0xFA47u));
  const double tall = r.Range(1.92, 2.02);
  const Skeleton s = out.bones = Lengthened(.26);
  const uint32_t salt = Hash(look, 0xFA48u);
  Shape body;
  std::vector<Lump>& b = body.lumps;
  const auto L = [&](int j) { return s.at[static_cast<size_t>(j)]; };
  const auto E = [&](int j) { return s.tip[static_cast<size_t>(j)]; };
  // somebody is in there: trunk, legs and arms as far as the wrists are a person's
  figure::Figure man = figure::Mixed({{figure::kBroad, .25}, {figure::kBlank, .75}});
  figure::Fit fit;
  for (int j : {kArmL, kArmR}) fit.thick[static_cast<size_t>(j)] = .84;
  for (int j : {kForeL, kForeR}) fit.thick[static_cast<size_t>(j)] = .80;
  figure::Into(man, s, fit);
  const double wrist = E(kForeL).y;
  // its head and hands sink into what follows: most of them need not be looked at
  const figure::Figure most = man.Cut([wrist](const figure::Spot& q) { return q.home.y > .12 && q.home.y < 1.64 && (q.p.y > wrist - .06 || q.share[kHandL] + q.share[kHandR] + q.share[kFingerL] + q.share[kFingerR] < .5f); });
  body.also = [wrist, at = figure::Around(most)](V3 p) {
    const double arm = Step01(.20, .22, std::abs(p.x)), sunk = std::max(Step01(1.45, 1.535, p.y), arm * Step01(wrist + .10, wrist - .02, p.y));
    double d = at(p);
    if (std::abs(p.x) > .185 && p.y < wrist + .10 && d <= -.05) d = .05; // beyond the edge, not within: no wrist is that thick
    return d - .010 * Step01(.165, .135, std::abs(p.x)) * Step01(1.48, 1.44, p.y) - .010 * Step01(.9, .5, p.y) * (1 - arm) + .06 * sunk;
  };
  body.clear = figure::Clear(most);
  body.melt = .020;
  b.push_back(Cone({0, 1.42, .030}, {0, 1.56, .012}, .064, .057, .05));
  b.push_back(Cone({-.055, .915, -.034}, {.055, .915, -.034}, .092, .092, .06)); // plain in front
  b.push_back(Cone({0, .88, -.030}, {0, .80, -.022}, .080, .060, .06));
  // from the elbows on they are less and less an arm
  Pair(b, Cone(Blend(L(kForeL), E(kForeL), .25), E(kForeL), .024, .031, .05));
  Pair(b, Cone(E(kForeL), L(kFingerL), .031, .034, .03));
  Pair(b, Cone(L(kFingerL), Blend(L(kFingerL), E(kFingerL), .45), .034, .051, .03));
  std::array<Sucker, 2> ends;
  for (int side = 0; side < 2; ++side) { const V3 a = L(side ? kFingerR : kFingerL), e = E(side ? kFingerR : kFingerL); ends[static_cast<size_t>(side)] = {Blend(a, e, .58), Unit(e - a)}; }
  for (int side = 0; side < 2; ++side) for (int k = 0; k < 7; ++k) { // the seven holes a lamprey has behind its head
    const V3 a = L(side ? kForeR : kForeL), e = L(side ? kFingerR : kFingerL), way = Unit(e - a), away = Unit(V3{side ? 1.0 : -1.0, 0, -.45} - way * Dot(V3{side ? 1.0 : -1.0, 0, -.45}, way));
    b.push_back(Not(Egg(e - way * (.030 + .0165 * k) + away * .032, {.0042, .0055, .0042}, .004)));
  }
  Pair(b, Cone(L(kThighL) + V3{0, -.1, 0}, E(kThighL), .070, .064, .05));
  Pair(b, Cone(L(kShinL), E(kShinL) + V3{0, -.03, 0}, .070, .064, .04));
  Pair(b, Cone(L(kFootL) + V3{0, -.040, .025}, E(kFootL) + V3{0, .018, .02}, .050, .046, .04));
  // the shell over its chest, shut down the middle
  b.push_back(Egg({0, 1.290, -.034}, {.128, .135, .082}, .012));
  b.push_back(Not(Cone({0, 1.42, -.106}, {0, 1.17, -.106}, .0050, .0050, .005)));
  // the head: a skull, with hide drawn so tightly over it that hardly anything of a face is left
  b.push_back(Egg({0, 1.682, .010}, {.087, .101, .103}, .03));
  b.push_back(Egg({0, 1.632, -.030}, {.074, .092, .068}, .04));
  b.push_back(Egg({0, 1.562, -.052}, {.040, .026, .036}, .035));        // chin
  Pair(b, Cone({-.052, 1.655, -.062}, {-.074, 1.665, -.010}, .020, .018, .035)); // cheekbones
  Pair(b, Cone({-.012, 1.722, -.082}, {-.050, 1.720, -.066}, .015, .015, .03));  // brows
  b.push_back(Cone({0, 1.690, -.090}, {0, 1.655, -.097}, .0075, .0100, .022));   // where a nose is pressed flat
  Shape whole;
  for (const Lump& l : b) if (!l.out && l.a.y > 1.5) whole.lumps.push_back(l);
  // a smile: a slit that somebody made, and two holes above it
  const auto Slit = [](V3 p) { // less than 0 in the slit, seen from in front
    const double line = 1.592 + 8.2 * p.x * p.x, u = p.x / .060, slope = 16.4 * p.x;
    const double half = .0080 * std::sqrt(std::max(0.0, 1 - u * u)) + .0008 * Noise({p.x * 130, 2, 0});
    return std::max(std::abs(p.y - line) / std::sqrt(1 + slope * slope) - half, (std::abs(p.x) - .060) * .8);
  };
  const auto Hole = [](V3 p) { const double x = (std::abs(p.x) - .0325) / .0135, y = (p.y - 1.690) / .0205; const double q = std::sqrt(x * x + y * y); return (q - 1) * .0155 + .0008 * Noise({p.x * 90, p.y * 90, 5}); };
  body.cut = [=](V3 p, double d) {
    if (p.y > 1.5) {
      if (p.z > -.035) return d;
      const double a = std::min(Slit(p), Hole(p));
      if (a > .03) return d;
      const double skin = d - .0034 * std::exp(-std::pow((a - .0035) / .0050, 2)); // the edges have healed thick
      return std::max(skin, -std::max(a, -(d + .024)));
    }
    if (std::abs(p.x) > .2 && p.y < .9) {
      const Sucker& q = ends[p.x < 0 ? 0 : 1];
      const double h = q.Along(p), o = q.Off(p);
      if (h < -.08 || o > .10) return d;
      const double rim = std::sqrt(std::pow(std::max(0.0, o - .040), 2) + h * h); // soft lip round it
      d = std::max(d, h) - .0022 * std::exp(-std::pow(rim / .008, 2));
      return h < -Sucker::kDeep ? d : std::max(d, -(o - Sucker::Radius(h)) * .8);
    }
    return d;
  };
  body.relief = [=](V3 p) {
    double e = .0016 * (Ridges(p * 17.0 + V3{salt * .01, 0, 0}, 2) - .5) + .0007 * Noise(p * 75.0);
    if (std::abs(p.x) > .2 && p.y < 1.2) {
      const double low = Step01(1.12, .92, p.y);
      e = e * (1 - .7 * low) - low * .0012 * std::pow(.5 + .5 * std::sin((p.y + .6 * std::abs(p.z - .02) + .016 * Noise(p * 17.0)) * 330), 5) * Step01(-.3, .4, Noise(p * 11.0)); // folds across it, as on an eel
    }
    if (p.y > 1.53 && p.z < .02) { // drawn towards the corners of the smile, and in round the holes
      const V3 c{std::abs(p.x) - .060, p.y - 1.6215, 0};
      const double far = Length(c), an = std::atan2(c.y, c.x);
      e -= .0016 * Step01(.050, .010, far) * std::pow(.5 + .5 * std::sin(an * 13 + 2 * Noise(p * 40.0)), 3);
      const V3 h{std::abs(p.x) - .0325, (p.y - 1.690) * .7, 0};
      e -= .0011 * Step01(.036, .016, Length(h)) * std::pow(.5 + .5 * std::sin(std::atan2(h.y, h.x) * 17 + 2 * Noise(p * 33.0)), 3);
    }
    return e;
  };
  body.most = .005;
  static const std::vector<V3> tones = {{.64, .43, .050}, {.64, .43, .050}, {.64, .43, .050}, {.62, .40, .06}, {.46, .060, .045}, {.065, .15, .38}};
  const V3 tone = r.Pick(tones);
  Skin skin;
  skin.surface = Surface::Skin;
  skin.cell = .0070 * fine;
  skin.colour = [=](V3 p, V3 n) {
    V3 c = tone * (1 + .16 * Noise(p * 6.0 + V3{salt * .01, 0, 0}) + .07 * Noise(p * 33.0) + .05 * Noise(p * 110.0));
    c = Blend(c, V3{tone.x * .62, tone.y * .42, tone.z * .55}, .45 * Step01(.1, .7, Noise(p * 9.0 + V3{0, 0, salt * .02}))); // blood under it, here and there
    c = Blend(c, V3{.16, .10, .03}, .55 * Step01(.35, .85, Ridges(p * 7.0 + V3{0, salt * .01, 0}, 3) * Ridges(p * 2.2, 1) * 1.5));
    c = Blend(c, V3{.12, .085, .035}, .6 * Step01(.16, .0, p.y));
    if (p.y > 1.53 && p.z < -.03) {
      const double slit = Slit(p), hole = Hole(p), a = std::min(slit, hole);
      c = Blend(c, V3{.23, .085, .035}, .65 * Step01(.011, .001, a));
      c = Blend(c, V3{.030, .011, .008}, std::max(Step01(.0006, -.0022, a), a < .003 ? Step01(.0025, .0080, -whole.Plain(p)) : 0) * (.92 + .06 * n.z));
      const double line = 1.592 + 8.2 * p.x * p.x, under = std::abs(p.x) < .056 ? line - p.y : -1;
      c = Blend(c, V3{.09, .042, .014}, .55 * Step01(.62, .85, Ridges({p.x * 60, 3, salt * .1}, 1)) * Step01(.055, .008, under) * (under > .006 ? 1 : 0)); // it has run a little
    }
    if (std::abs(p.x) > .2 && p.y < 1.2) {
      const Sucker& q = ends[p.x < 0 ? 0 : 1];
      const double low = Step01(1.12, .86, p.y), out_ = p.x < 0 ? -n.x : n.x, h = q.Along(p), o = q.Off(p);
      c = Blend(c, V3{.15, .115, .035}, low * .62 * Step01(-.35, .75, out_ + .5 * n.z + .55 * Noise(p * 26.0)));   // dark and mottled on the outside, as eels are
      if (h > -.03) c = Blend(c, V3{.33, .15, .085}, .75 * Step01(-.022, -.002, h));                               // the lip is raw
      if (h > -Sucker::kDeep - .02 && o < Sucker::Radius(h) + .0035) c = Blend(V3{.030, .007, .007}, V3{.27, .085, .060}, Step01(.012, .040, o)) * (1 + .2 * Noise(p * 120.0));
    }
    return c;
  };
  Hide hide = Wrap(body, skin, {-.40, .89, -.22}, {.40, 1.540, .24}, s);
  Join(hide, Wrap(body, skin, {-.27, .095, -.20}, {.27, .905, .22}, s));
  skin.cell = .0036 * fine;
  Join(hide, Wrap(body, skin, {-.13, 1.525, -.15}, {.13, 1.81, .14}, s));
  skin.cell = .0050 * fine;
  Join(hide, Wrap(body, skin, {-.24, -.02, -.24}, {-.02, .11, .12}, s));
  Join(hide, Wrap(body, skin, {.02, -.02, -.24}, {.24, .11, .12}, s));
  skin.cell = .0040 * fine;
  Join(hide, Wrap(body, skin, {-.44, .42, -.16}, {-.216, .905, .14}, s));
  Join(hide, Wrap(body, skin, {.216, .42, -.16}, {.44, .905, .14}, s));

  Hide wet;
  wet.surface = Surface::Gloss;
  for (int side = 0; side < 2; ++side) {
    const int j = side ? kFingerR : kFingerL;
    const Sucker& q = ends[static_cast<size_t>(side)];
    const V3 u = Unit(Cross(q.way, {0, 0, 1})), w = Cross(q.way, u);
    for (int k = 0; k < 34; ++k) { // a fringe round the lip
      const double an = (k + r.Range(-.2, .2)) / 34 * 2 * 3.14159265;
      const V3 away = u * std::cos(an) + w * std::sin(an);
      AddSpike(hide, q.at + away * .0455 - q.way * .003, q.at + away * r.Range(.048, .052) + q.way * r.Range(.004, .008), .0030, tone * .45 + V3{.10, .035, .02}, j, away * .001, 5);
    }
    const int counts[] = {23, 19, 15, 10, 6};
    for (int row = 0; row < 5; ++row) for (int k = 0; k < counts[row]; ++k) { // hooks in rings, larger towards the throat, all bent inwards
      const double h = -.004 - .0095 * row, an = (k + .5 * (row % 2) + r.Range(-.14, .14)) / counts[row] * 2 * 3.14159265, big = .0058 + .0013 * row;
      const V3 away = u * std::cos(an) + w * std::sin(an), from = q.at + q.way * h + away * (Sucker::Radius(h) + .001);
      AddSpike(wet, from, from - away * (big * .85) + q.way * (big * .45), .0017 + .00022 * row, V3{.47, .33, .13} * r.Range(.75, 1.1), j, q.way * (big * .25), 5);
    }
  }
  for (size_t v = 0; v < hide.pulls.size(); ++v) { // it has no jaw that moves: chest, neck and head run into each other
    const V3 p{hide.rest.pos[v * 3], hide.rest.pos[v * 3 + 1], hide.rest.pos[v * 3 + 2]};
    if (p.y < 1.40 || std::abs(p.x) > .14 || (p.y < 1.50 && std::abs(p.x) > .085)) continue;
    const double head = Step01(1.500, 1.595, p.y + .9 * std::max(0.0, -p.z - .045)), chest = (1 - head) * Step01(1.500, 1.415, p.y);
    hide.pulls[v] = {{kHead, kNeck, kChest, 0}, {static_cast<float>(head), static_cast<float>(1 - head - chest), static_cast<float>(chest), 0}};
  }
  out.hides.push_back(std::move(hide));
  // whoever is behind it still looks out, and still has teeth
  for (int side = 0; side < 2; ++side) {
    const V3 at{side ? .0320 : -.0320, 1.688, -.0610};
    const V3 gaze = Unit(V3{side ? -.05 : .05, -.03, -1});
    AddBall(wet, at, {.0128, .0128, .0128}, kHead, [gaze](V3 way) {
      const double an = std::acos(std::clamp(Dot(Unit(way), gaze), -1.0, 1.0));
      return an < .20 ? V3{.004, .004, .004} : an < .44 ? V3{.040, .032, .020} * (1 + .3 * Noise(way * 30.0)) : Blend(V3{.135, .115, .085}, V3{.075, .028, .018}, Step01(.5, 1.2, an));
    }, 14);
  }
  for (int k = 0; k < 12; ++k) {
    const double x = (k - 5.5) * .0083;
    const double z = -.098 * std::sqrt(std::max(.05, 1 - x * x / (.080 * .080))) + .023;
    AddBall(wet, {x, 1.5985 + 8.2 * x * x, z}, {.0040, .0068, .0032}, kHead, [](V3 way) { return Blend(V3{.120, .095, .055}, V3{.045, .022, .014}, Step01(.1, .9, way.y)); }, 7);
  }
  out.hides.push_back(std::move(wet));
  Scale(out, tall / 1.75);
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
  Hide rubbers = Wrap(boots, rubber, {-.23, -.02, -.24}, {.23, .43, .14}, s);
  Firm(rubbers, s);
  Join(more, rubbers);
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
  Shape body;
  std::vector<Lump>& b = body.lumps;
  b = {Egg(mid, {.165, .125, .175}, .05), Egg(mid + V3{.07, .06, .06}, {.10, .085, .10}, .05), Egg(mid + V3{-.08, .03, -.03}, {.11, .10, .10}, .05), Egg(mid + V3{-.02, -.05, .09}, {.10, .08, .10}, .05)};
  std::vector<figure::Figure> arms;
  const figure::Figure thin = figure::Mixed({{figure::kStarved, .8}}), stout = figure::Mixed({{figure::kOld, .8}, {figure::kStarved, .2}});
  for (int q = 0; q < 6; ++q) {
    const V3 o{std::sin(way[q]), 0, -std::cos(way[q])};
    const double far = (q == 0 ? .66 : .56) + r.Range(-.03, .03), k = thick[q];
    const V3 root = mid + o * .115 + V3{0, .02, 0}, knee = o * (far * .60) + V3{0, .56 + r.Range(-.04, .04), 0}, wrist = o * far + V3{0, .055, 0}, tip = o * (far + .13) + V3{0, .014, 0};
    Set(s, limb[q][0], root, knee);
    Set(s, limb[q][1], knee, wrist);
    Set(s, limb[q][2], wrist, limb[q][3] >= 0 ? Blend(wrist, tip, .5) : tip);
    if (limb[q][3] >= 0) Set(s, limb[q][3], Blend(wrist, tip, .5), tip);
    b.push_back(Cone(mid + o * .06, Blend(root, knee, .22), .070, .040 * k, .06)); // what it grows out of
    const bool arm = q != 2 && q != 3;
    figure::Figure one = figure::Limb(q % 2 ? thin : stout, arm, q % 2 == 0, root, knee, wrist, tip, {0, -1, 0}, arm ? .95 * k : .62 * k);
    figure::Follow(one, [&](int j) { const int at = arm ? (j - kArmL) % 4 : (j - kThighL) % 3; return limb[q][at == 3 && limb[q][3] < 0 ? 2 : at]; });
    arms.push_back(std::move(one));
  }
  // others that reach nothing, folded over one another
  for (int k = 0; k < 13; ++k) {
    const double a = k * 2.4 + r.Range(-.5, .5), up = r.Range(.05, 1.25);
    const V3 o{std::sin(a) * std::cos(up), std::sin(up), -std::cos(a) * std::cos(up)}, from = mid + o * .11, el = from + Unit(o + V3{r.Range(-.6, .6), r.Range(-.2, .8), r.Range(-.6, .6)}) * r.Range(.10, .16), end = el + Unit(mid - el + V3{r.Range(-.25, .25), r.Range(-.05, .2), r.Range(-.25, .25)}) * r.Range(.09, .15);
    const V3 last = end + Unit(end - el) * .10;
    figure::Figure one = figure::Limb(k % 3 ? thin : stout, true, k % 2 == 0, from, el, end, last, Unit(mid - end), r.Range(.62, .86));
    figure::Follow(one, [](int) { return static_cast<int>(kPelvis); });
    arms.push_back(std::move(one));
  }
  const V3 mouth = mid + V3{0, -.015, -.185};
  b.push_back(Egg(mouth + V3{0, 0, .04}, {.085, .070, .060}, .04));
  b.push_back(Not(Egg(mouth, {.056, .036, .070}, .012)));
  body.relief = [salt](V3 p) { return .0040 * (Ridges(p * 15.0 + V3{salt * .001, 0, 0}, 2) - .5) + .0020 * (Ridges(p * 48.0, 1) - .5) + .0009 * Noise(p * 90.0); };
  body.most = .008;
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
  Hide hide = Wrap(body, skin, {-.40, .07, -.45}, {.40, .72, .45}, s);
  figure::Cover cover;
  cover.relief = [salt](const figure::Spot& q) { return .0018 * (Ridges(q.p * 48.0, 1) - .5) + .0009 * Noise(q.p * 90.0 + V3{salt * .01, 0, 0}); };
  int which = 0;
  for (const figure::Figure& one : arms) {
    const V3 own = V3{1, 1, 1} * r.Range(.72, 1.18) + V3{.06, -.03, -.05} * r.Range(-1, 1); // not all from one body
    cover.colour = [base = skin.colour, own](const figure::Spot& q, V3 n) { const V3 c = base(q.p, n); return Blend(V3{c.x * own.x, c.y * own.y, c.z * own.z}, V3{.20, .16, .10}, static_cast<double>(q.part[figure::kNails]) * .7); };
    Join(hide, figure::Covered(which++ < 6 && fine <= 1 ? one.Finer() : one, cover));
  }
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

