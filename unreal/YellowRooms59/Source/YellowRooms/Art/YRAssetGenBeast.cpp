// What the creatures are covered with. Their voices are recordings: Tools/Sounds.
#include "YRAssetGenParts.h"

namespace yrart {
using namespace parts;

/** Skin, close to: small plates between fine lines, pores in the corners where they meet, blotches. Pale, for it takes the colour it is given. */
Image Skin() {
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, grain = Grain(u, v, S, 11001), tone = Fbm(u, v, 4, 5, 11002), blood = Fbm(u, v, 9, 4, 11003);
    const double wu = u + .010 * (Fbm(u, v, 12, 3, 11004) - .5), wv = v + .010 * (Fbm(u, v, 12, 3, 11005) - .5);
    const Plate big = Packed(wu, wv, 74, 11006, .85), small = Packed(wu, wv, 190, 11007, .95);
    const double line = 1 - Smooth(.0002, .0024, big.edge), fine = 1 - Smooth(.0001, .0011, small.edge);
    const Bit pore = Pores(u, v, 66, .60, .19, 11008), mole = Drops(u, v, 7, .16, .10, 11009);
    double k = .955 + .07 * (tone - .5) - .050 * line - .022 * fine + .05 * grain - .20 * pore.in * pore.dome;
    Rgb c = Mix({250, 240, 234}, {250, 231, 223}, Smooth(.40, .66, blood));
    c = Mix(c, {238, 228, 200}, .22 * Smooth(.52, .72, Fbm(u, v, 6, 4, 11010)));
    c = Mix(c, {150, 108, 88}, .55 * mole.in * Smooth(0, .4, mole.dome));
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(.10 * (1 - line) + .035 * (1 - fine) - .11 * std::sqrt(pore.dome) + .16 * (Fbm(u, v, 20, 3, 11011) - .5) + .10 * std::sqrt(mole.dome), .50 + .10 * (tone - .5) + .08 * line + .10 * pore.in - .06 * Smooth(.5, .7, blood));
  });
}

/** Hair: single hairs lying along v, in locks, greasy in places. Pale, for it takes the colour it is given. */
Image Mane() {
  const int S = Px(512);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = (px + .5) / S, v = (py + .5) / S, wu = u + .018 * (Fbm(u, v, 3, 3, 11021) - .5);
    // where one strand passes into the next lies at another height in each layer
    const double lock = Streak(wu, v + .13, 13, 2, 11022), hair = Streak(wu, v + .29, 88, 3, 11023), thin = Streak(wu, v + .08, 230, 4, 11024);
    const double k = .86 + .16 * (lock - .5) + .26 * (hair - .5) + .16 * (thin - .5);
    r = 246 * k; g = 242 * k; b = 236 * k;
    Lay(.30 * (lock - .5) + .16 * (hair - .5) + .05 * (thin - .5), .46 + .14 * (hair - .5) + .12 * (lock - .5));
  });
}

} // namespace yrart
