// Level 6, Fennel Rise. All of it original: the names of its streets, what can be seen of its windows, its leaves and
// lawns, the night over it and the tune of a musical box somewhere in the house.
#include "YRAssetGenSheet.h"

namespace yrart {

using namespace parts;

namespace {
constexpr const char* kStreets[16] = {"FENNEL RISE", "YARROW END", "SPINDLE ROW", "LANTERN CLOSE", "OLD PLUM LANE", "THIMBLE WAY", "MILKWEED DRIVE", "SORREL BEND",
                                      "QUINCE COURT", "SLOW STREET", "WICKET HILL", "MOTHLIGHT ROAD", "BURDOCK GREEN", "LATCH LANE", "SUPPER LANE", "THE OTHER WAY"};
/** Whatever is strewn over a tile, `n` cells a side, one to a cell at most: `fn(x, y, i, j)` with x and y in cells from its middle. */
template <class Fn> void Strewn(double u, double v, int n, uint32_t seed, Fn fn) {
  for (int dj = -1; dj <= 1; ++dj) for (int di = -1; di <= 1; ++di) {
    const int i = static_cast<int>(std::floor(u * n)) + di, j = static_cast<int>(std::floor(v * n)) + dj, a = (i + n) % n, b = (j + n) % n;
    fn(u * n - i - .15 - .7 * Hash2(a, b, seed), v * n - j - .15 - .7 * Hash2(a, b, seed + 1), a, b);
  }
}
} // namespace

const char* StreetName(int k) { return kStreets[(k % 16 + 16) % 16]; }

Image Siding() {
  // eight boards, one lapped over the next; pale, for the colour of the house
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S, row = v * 8;
    const int j = static_cast<int>(row);
    const double f = row - j;                                             // 0 under the upper board, 1 at its own lower edge
    const Sawn w = SawnFace(u, (f - .5) * 150, 1000 * kSidingRepeat, 700, 830 + 13 * static_cast<uint32_t>(j), 1); // the wood shows through the paint
    double k = .872 - .040 * w.ring + .10 * w.fibre - .03 * w.knot + .05 * (Fbm(u, v, 6, 5, 812) - .5) + .03 * Grain(u, v, S, 813);
    k *= .97 + .05 * Hash2(j, 0, 814);
    k *= 1 - .50 * (1 - Smooth(0, .11, f)) - .06 * (1 - f);               // the shade of the board above it
    k *= 1 + .10 * Smooth(.93, .97, f) - .42 * Smooth(.975, .995, f);     // its own edge
    // one joint to a board
    const double at = Hash2(j, 1, 815), d = std::abs(u - at) * 1200;       // mm
    k *= 1 - .45 * (1 - Smooth(1.0, 2.6, d)) * (f < .97);
    for (double e : {-12.0, 12.0}) k *= 1 - .22 * (1 - Smooth(1.2, 2.6, std::hypot((u - at) * 1200 - e, (f - .86) * 150))); // nails
    // green and grey where the rain stays
    const double stay = Smooth(.52, .78, Fbm(u, v, 5, 5, 816)) * Smooth(.55, 1, f);
    Rgb c = Mix({250, 247, 240}, {198, 200, 176}, .5 * stay);
    // paint that has come off, along the grain and from the cracks in it
    const double loose = .66 * Fbm(u + .004 * (Fbm(u, v, 90, 2, 818) - .5), v, 19, 6, 817) + .22 * Fbm(u * 1, v, 110, 4, 819) + .12 * (.5 + 3 * w.fibre) + .05 * f, bare = Smooth(.704, .711, loose), lifts = Smooth(.680, .704, loose) * (1 - bare);
    c = Mix(c, {172, 160, 142}, .72 * bare);
    k = k * (1 - bare) + bare * (.70 - .22 * w.ring + .40 * w.fibre) * (1 - .50 * (1 - Smooth(0, .11, f))) + .05 * lifts;
    const double check = Scratched(u, v, 13, .40, .95, .0007, 827, 0, .05);
    k *= 1 - .40 * check * (.35 + .65 * bare);
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(9 * f * (1 - Smooth(.985, 1, f)) + .10 * w.ring + .5 * w.fibre + .06 * Grain(u, v, S, 813) - 1.2 * (1 - Smooth(.4, 1.6, d)) * (f < .97) - .25 * bare + .45 * lifts - .8 * check, .62 + .25 * bare);
  });
}

Image Shingle() {
  // eight courses of four; v runs down the roof
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S, row = v * 8;
    const int j = static_cast<int>(row);
    const double f = row - j, x = u * 4 + (j & 1) * .5 + .06 * (Hash2(j, 0, 821) - .5);
    const int i = (static_cast<int>(std::floor(x)) % 4 + 4) % 4;
    const double q = x - std::floor(x), slot = std::min(q, 1 - q) * 300;   // mm
    const double tone = Hash2(i, j, 822), part = Hash2(static_cast<int>(q * 3), i + j * 4, 823);
    // crushed slate pressed into tar: grain by grain, and in places washed off
    const Plate grit = Packed(u, v, 560, 828, .95);
    const Bit gone = Pores(u, v, 40, .40, .30, 829);
    const double bead = Smooth(0, .0006, grit.edge), own = Hash2(grit.a, grit.b, 827) - .5, bare = gone.in * Smooth(.42, .56, Fbm(u, v, 200, 2, 830) + .25 * gone.dome);
    double k = (.782 + .20 * (tone - .5) + .12 * (part - .5) + .14 * (Fbm(u, v, 5, 4, 825) - .5)) * (.80 + .27 * bead + (std::abs(own) > .45 ? .95 : .50) * own) * (1 - .34 * bare);
    k *= 1 - .55 * (1 - Smooth(0, .10, f));
    k *= 1 - .62 * (1 - Smooth(1.2, 3.4, slot)) * Smooth(.06, .16, f);
    k *= 1 - .35 * Smooth(.965, .995, f);
    const Rgb c = Mix({236, 226, 216}, {202, 210, 184}, .7 * Smooth(.55, .8, Fbm(u, v, 7, 5, 826)) * Smooth(.4, 1, f)); // moss at the edges
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(4.5 * f * (1 - Smooth(.985, 1, f)) + 1.0 * (part - .5) + (.8 * bead + .7 * own) * (1 - .8 * bare) - 3 * (1 - Smooth(1.0, 3.0, slot)) * Smooth(.06, .16, f), .96);
  });
}

Image Asphalt() {
  // broken stone in tar, rolled: where wheels went the stones are bare and polished, beside it the tar still covers them
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const double worn = Smooth(.34, .66, Fbm(u, v, 4, 5, 831)), grain = Grain(u, v, S, 832), fine = Fbm(u, v, 400, 2, 841) - .5;
    double k = .355 + .07 * (Fbm(u, v, 6, 5, 842) - .5) + .24 * grain + .12 * fine, high = 0;
    Rgb c{246, 245, 242};
    static const Rgb stone[] = {{250, 248, 242}, {238, 242, 248}, {250, 240, 224}, {248, 236, 228}};
    const auto Lies = [&](double t, double kind, double in, double dome, double mm) { // one stone, more or less covered
      if (in <= 0) return;
      const double bare = in * (.30 + .70 * worn) * (.55 + .45 * Smooth(.0, .35, dome));
      const double tone = (t < .10 ? .80 : t < .45 ? .58 : t < .80 ? .47 : .37) * (.92 + .16 * kind);
      k += (tone * (1 + .40 * grain + .12 * fine) - k) * bare;
      c = Mix(c, stone[static_cast<int>(kind * 4) % 4], bare);
      high = std::max(high, in * std::sqrt(std::min(1.0, dome)) * mm);
    };
    const Bit little = Stones(u, v, 520, .70, .52, 833);
    Lies(little.tone, little.kind, little.in, little.dome, .7);
    const Plate p = Packed(u, v, 270, 834, .92); // 9 mm from one to the next
    if (Hash2(p.a, p.b, 835) < .70) {
      const double in = p.edge - (.00012 + .00060 * Hash2(p.a, p.b, 836)); // the tar between them
      Lies(Hash2(p.a, p.b, 837), Hash2(p.a, p.b, 838), std::min(1.0, std::max(0.0, .5 + in / Texel())), in * 900, 1.7 * (.6 + .4 * Hash2(p.a, p.b, 843)));
    }
    // cracks where two fields meet, some of them sealed
    const double f = Fbm(u, v, 3, 7, 836), h = Fbm(u, v, 4, 6, 837), open = 1 - Smooth(.0010, .0036, std::abs(f - .52)), seal = 1 - Smooth(.0045, .0070, std::abs(h - .47));
    const double split = open * Smooth(.45, .55, Fbm(u, v, 4, 3, 838)), tar = seal * Smooth(.50, .56, Fbm(u, v, 3, 3, 839));
    k += (.21 + .05 * fine - k) * .85 * tar;
    k *= 1 - .72 * split;
    k *= 1 - .12 * Smooth(.58, .74, Fbm(u, v, 7, 5, 844)); // drips of oil
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(5 * (Fbm(u, v, 4, 3, 840) - .5) + (1 - tar) * (high + .35 * grain) + 1.5 * tar - 5 * split, .93 - .10 * worn * std::min(1.0, high) - .40 * tar);
  });
}

Image Paving() {
  // two by two slabs, with what grows between them
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    const int i = static_cast<int>(u * 2), j = static_cast<int>(v * 2);
    const Bit nick = Stones(u, v, 22, .42, .34, 854);
    const double x = u * 2 - i, y = v * 2 - j, wob = 6 * (Fbm(u, v, 11, 5, 841) - .5), raw = std::min({x, 1 - x, y, 1 - y}) * 600;
    const double edge = raw + wob - 13 * nick.dome * (1 - Smooth(8, 26, raw)); // mm
    const double grain = Grain(u, v, S, 844), fine = Fbm(u, v, 240, 2, 855) - .5, washed = Smooth(.38, .66, Fbm(u, v, 5, 5, 856)); // where rain has laid the stones in it bare
    double k = .775 + .10 * (Hash2(i, j, 842) - .5) + .14 * (Fbm(u, v, 6, 6, 843) - .5) + .12 * grain + .10 * fine;
    const Bit sand = Stones(u, v, 200, .62, .46, 857), pore = Pores(u, v, 90, .34, .28, 845);
    k *= 1 + sand.in * (.12 + .88 * washed) * .40 * (sand.tone - .46);
    k *= 1 - .34 * pore.in * (.5 + .5 * pore.dome);
    // one of them is broken across
    const double across = std::abs((x - .5) * .8 + (y - .5) * .5 + .12 * (Fbm(u, v, 6, 7, 846) - .5));
    if (i == 1 && j == 0) k *= 1 - .55 * (1 - Smooth(.0010, .0042, across));
    k *= 1 - .20 * (1 - Smooth(3, 26, edge));
    Rgb c = Mix({240, 234, 222}, {214, 214, 196}, Smooth(.5, .75, Fbm(u, v, 5, 4, 847)));
    if (sand.in > 0) c = Mix(c, sand.kind < .5 ? Rgb{236, 222, 200} : Rgb{222, 226, 228}, .5 * sand.in * washed);
    // lichen: pale crusts, older and greyer in the middle
    const Bit crust = Pores(u + .010 * (Fbm(u, v, 40, 4, 858) - .5), v + .010 * (Fbm(u, v, 40, 4, 859) - .5), 11, .60, .34, 860);
    const double grows = crust.in * Smooth(.50, .56, Fbm(u, v, 150, 3, 861) + .30 * std::min(crust.dome, .5) - .06 + .10 * (.5 - crust.dome));
    c = Mix(c, crust.kind < .8 ? Rgb{226, 228, 208} : Rgb{224, 210, 164}, .60 * grows);
    k += (.90 - .14 * crust.dome - k) * .50 * grows;
    const double joint = 1 - Smooth(4, 6.5, edge);
    const Shoot moss = Shoots(u, v, 150, .84, 862);
    const double green = Smooth(.42, .58, Fbm(u, v, 14, 4, 848));
    c = Mix(c, Mix({120, 104, 78}, {112, 132, 66}, green), joint);
    k = k * (1 - joint) + joint * (.34 + .30 * (1 - green) + green * .62 * moss.high + .40 * Grain(u, v, S, 849) + .30 * (Fbm(u, v, 70, 2, 850) - .5));
    r = c.r * k; g = c.g * k; b = c.b * k;
    const double broken = i == 1 && j == 0 ? 1 - Smooth(.0008, .0036, across) : 0;
    Lay((1 - joint) * (7 + 2.4 * ((Hash2(i, j, 851) - .5) * (x - .5) + (Hash2(i, j, 852) - .5) * (y - .5)) + 1.4 * (Fbm(u, v, 12, 5, 853) - .5) + .20 * grain + .9 * sand.dome * washed * sand.tone - 1.8 * std::sqrt(pore.dome) * std::min(1.0, pore.size * 400) + .35 * grows) - 3 * broken + joint * (1.4 + 3.0 * green * moss.high + 1.2 * Fbm(u, v, 70, 2, 850)), .90);
  });
}

Image Lawn() {
  // three layers of blades from above, each in the shade of the next
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S, field = Fbm(u, v, 5, 5, 861);
    double k = .22 + .5 * Grain(u, v, S, 862), high = 0;
    Rgb c{170, 150, 104};
    for (int l = 0; l < 3; ++l) {
      const int n = 62 + 16 * l;
      double best = 1, tone = 0, along = 0;
      Strewn(u, v, n, 863 + static_cast<uint32_t>(l) * 9, [&](double x, double y, int i, int j) {
        const double a = 6.28 * Hash2(i, j, 870 + static_cast<uint32_t>(l)), len = .62 + .5 * Hash2(i, j, 875 + static_cast<uint32_t>(l)), s = x * std::cos(a) + y * std::sin(a), t = -x * std::sin(a) + y * std::cos(a) + .25 * s * s;
        const double d = std::abs(s) > len ? 1 : std::abs(t) / (.115 * (1 - .6 * std::abs(s) / len));
        if (d < best) { best = d; tone = Hash2(i, j, 880 + static_cast<uint32_t>(l)); along = s / len; }
      });
      if (best >= 1) { k *= .90; continue; }
      const Rgb blade = tone < .20 + .35 * Smooth(.5, .72, field) ? Rgb{214, 194, 128} : Mix({150, 178, 92}, {186, 200, 116}, tone);
      const double q = (.48 + .21 * l) * (.82 + .30 * tone) * (1 + .22 * along) * (1 - .22 * best);
      const double in = 1 - Smooth(.72, 1, best);
      high = high * (1 - in) + in * (5 * (l + 1) + 3 * along + 2.2 * (1 - best * best));
      c = Mix(c, blade, in);
      k = k * (1 - in) + q * in;
    }
    k *= .86 + .34 * field;
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(.45 * high, .82);
  });
}

Image Hedge() {
  // small leaves, dark between them
  const int S = Px(1024);
  return Make(S, S, false, [&](int px, int py, double& r, double& g, double& b) {
    const double u = static_cast<double>(px) / S, v = static_cast<double>(py) / S;
    double k = .13 + .10 * Fbm(u, v, 20, 3, 891), high = -4;
    Rgb c{150, 168, 96};
    for (int l = 0; l < 4; ++l) {
      const int n = 34 + 5 * l;
      double best = 1, tone = 0, side = 0, rib = 1;
      Strewn(u, v, n, 892 + static_cast<uint32_t>(l) * 11, [&](double x, double y, int i, int j) {
        if (Hash2(i, j, 930 + static_cast<uint32_t>(l)) < .14) return;
        const double a = 6.28 * Hash2(i, j, 935 + static_cast<uint32_t>(l)), len = .52 + .22 * Hash2(i, j, 940 + static_cast<uint32_t>(l)), s = x * std::cos(a) + y * std::sin(a), t = -x * std::sin(a) + y * std::cos(a);
        const double half = .46 * len * std::pow(std::max(0.0, 1 - s * s / (len * len)), .7), d = half > .001 ? std::abs(t) / half : 9;
        if (d < best) { best = d; tone = Hash2(i, j, 945 + static_cast<uint32_t>(l)); side = t; rib = std::abs(t) / len; }
      });
      if (best >= 1) { k *= .80; continue; }
      const Rgb leaf = tone < .06 ? Rgb{206, 172, 96} : Mix({146, 172, 92}, {188, 202, 122}, tone);
      const double q = (.30 + .165 * l) * (.80 + .36 * tone) * (side < 0 ? .86 : 1.06) + .10 * (1 - Smooth(.015, .05, rib)), in = 1 - Smooth(.80, 1, best);
      high = high * (1 - in) + in * (5 * l + 26 * side * (tone - .5) + 3 * rib);
      c = Mix(c, leaf, in);
      k = k * (1 - in) + q * in;
    }
    k *= .84 + .32 * Fbm(u, v, 5, 4, 950);
    r = c.r * k; g = c.g * k; b = c.b * k;
    Lay(.6 * high, .62);
  });
}

Image Crown() {
  // 2 x 2 cut-outs: a mass of leaves, few of them, a hedge's upper edge, and wire netting
  Sheet s(1024, 1024, {120, 132, 78}, 0);
  const auto H = [](int a, int b, uint32_t q) { return Hash2(a, b, 960 + q); };
  const auto Tone = [&](int k, uint32_t q) { const double t = H(k, 3, q), l = .70 + .46 * H(k, 4, q); return Rgb{(168 + 44 * t) * l, (192 + 22 * t) * l, (112 + 20 * t) * l}; };
  for (int c0 = 0; c0 < 2; ++c0) {
    Cell c(s, c0, 0, 2, 2);
    Plant p{c};
    const int twigs = c0 ? 11 : 26, on = c0 ? 11 : 17;
    for (int k = 0; k < twigs; ++k) {
      const double a = 6.283 * k * .381966 + .5 * H(k, 1, static_cast<uint32_t>(c0)), l = (c0 ? .24 : .19 + .10 * (k & 1)) + .16 * H(k, 2, static_cast<uint32_t>(c0));
      const Pt from{.5 + .03 * std::cos(a + 2), .5 + .03 * std::sin(a + 2)}, to{.5 + l * std::cos(a), .5 + l * std::sin(a)}, mid{(from.x + to.x) / 2 + .05 * std::sin(a), (from.y + to.y) / 2 - .05 * std::cos(a)};
      p.Stem(from, mid, to, .0045, {112, 96, 74});
      for (int f = 0; f < on; ++f) {
        const double t = (f + 1.0) / on, w = std::atan2(to.x - from.x, -(to.y - from.y)) + (f == on - 1 ? 0 : f & 1 ? .95 : -.95) + .8 * (H(k, f, 5) - .5), size = .054 + .026 * H(k, f, 6);
        const Pt q = Bow(from, mid, to, t);
        if (std::max({std::abs(q.x + std::sin(w) * size - .5), std::abs(q.y - std::cos(w) * size - .5)}) > .47) continue;
        p.Leaf(q.x, q.y, w, size, size * .56, Tone(k * 40 + f, 7), .12 * (H(k, f, 8) - .5), 4);
      }
    }
  }
  { // shoots over the edge of a hedge: they rise from the middle of the cell
    Cell c(s, 0, 1, 2, 2);
    Plant p{c};
    for (int k = 0; k < 64; ++k) {
      const double x = .05 + .90 * (k + .5) / 64, lean = .5 * (H(k, 1, 11) - .5), high = .16 + .24 * H(k, 2, 11) * std::sin(kPi * x), foot = .60 + .12 * H(k, 7, 11);
      const Pt a{x, foot}, e{std::min(.93, std::max(.07, x + lean * high)), foot - high}, m{x, foot - high * .5};
      p.Stem(a, m, e, .0032, {120, 108, 76});
      const int n = 3 + static_cast<int>(high * 14);
      for (int f = 0; f < n; ++f) {
        const double t = (f + .6) / n, size = .058 + .022 * H(k, f, 12), w = lean + (f & 1 ? 1.0 : -1.0) * (.9 - .4 * t);
        const Pt q = Bow(a, m, e, t);
        if (std::abs(q.x + std::sin(w) * size - .5) > .47) continue;
        p.Leaf(q.x, q.y, w, size, size * .58, Tone(k * 40 + f, 13), 0, 4);
      }
      p.Leaf(e.x, e.y, lean, .05, .028, Tone(k, 14), 0, 4);
    }
    // dense below
    for (int k = 0; k < 190; ++k) { const double x = .06 + .88 * H(k, 1, 15), y = .62 + .26 * H(k, 2, 15), w = 6.28 * H(k, 3, 15), size = .056 + .024 * H(k, 5, 15); if (std::abs(x + std::sin(w) * size - .5) < .47 && y - std::cos(w) * size < .97) p.Leaf(x, y, w, size, size * .58, Tone(k, 16), 0, 4); }
  }
  { // netting: eighteen meshes a side, with a hole someone has mended
    const int S = 512;
    for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) {
      const double u = (x + .5) / S * 18, v = (y + .5) / S * 18, a = u + v, b = u - v + 100;
      const double da = std::abs(a - std::floor(a) - .5), db = std::abs(b - std::floor(b) - .5), d = std::min(.5 - da, .5 - db) / std::sqrt(2.0) * S / 18; // texels from a wire
      const double in = 1 - Smooth(.9, 1.9, d);
      float* p = &s.px[(static_cast<size_t>(y + 512) * 1024 + static_cast<size_t>(x + 512)) * 4];
      const double k = (.66 + .5 * Hash2(static_cast<int>(a), static_cast<int>(b), 990)) * (da < db ? 1.05 : .85);
      p[0] = static_cast<float>(206 * k); p[1] = static_cast<float>(208 * k); p[2] = static_cast<float>(204 * k); p[3] = static_cast<float>(in);
    }
  }
  return s.Done(4);
}

Image Panes() {
  // 4 x 2: what is seen of a room from the street. Pale: the game gives the light its colour
  Sheet s(1024, 512, {20, 20, 22});
  const auto H = [](int a, int b, uint32_t q) { return Hash2(a, b, 1000 + q); };
  const auto Room = [&](Cell& c, double low) { c.Box(-.1, -.1, 1.1, 1.1, [=](double x, double y, double) { const double k = low + (1 - low) * std::exp(-2.6 * (std::pow(x - .5, 2) + std::pow(y - .28, 2))); return Rgb{224 * k, 220 * k, 208 * k}; }); };
  const auto Curtain = [&](Cell& c, double x0, double x1, double foot, int folds, double strong, uint32_t q) {
    c.Box(x0, -.1, x1, foot, [=](double x, double y, double) {
      const double t = (x - x0) / (x1 - x0) * folds + .22 * std::sin(5 * y + q), k = .50 + .40 * std::abs(t - std::floor(t) - .5) * 2 + .10 * std::sin(17 * t), l = k * strong * (1 - .25 * y);
      return Rgb{238 * l, 226 * l, 204 * l};
    });
  };
  { Cell c(s, 0, 0, 4, 2); Room(c, .5); // drawn, but for a hand's breadth
    Curtain(c, -.05, .46, 1.1, 6, .92, 1); Curtain(c, .54, 1.05, 1.1, 6, .90, 2); }
  { Cell c(s, 1, 0, 4, 2); Room(c, .42); // a lamp on a table by the window
    c.Box(.10, .22, .30, .48, Cell::Flat({120, 112, 100})); c.Box(.125, .245, .275, .455, Cell::Flat({168, 164, 150}));
    c.Fill(.36, .40, .70, .64, [](double x, double y) { return std::max({.40 - y, y - .64, std::abs(x - .53) - .08 - (y - .40) * .36}); }, Cell::Flat({255, 246, 222}));
    c.Box(.515, .64, .545, .86, Cell::Flat({70, 62, 54})); c.Box(.30, .86, .80, .89, Cell::Flat({64, 54, 46})); c.Box(.30, .89, .80, 1.1, Cell::Flat({48, 42, 38}));
    Curtain(c, -.05, .10, 1.1, 2, .70, 3); Curtain(c, .90, 1.05, 1.1, 2, .70, 4); }
  { Cell c(s, 2, 0, 4, 2); // a blind, not quite down
    Room(c, .7);
    c.Box(-.1, -.1, 1.1, .86, [&H](double x, double y, double) { const double t = y * 30, f = t - std::floor(t), k = (.60 + .36 * Smooth(.05, .5, f) - .30 * Smooth(.88, 1, f)) * (1 - .10 * std::abs(x - .5)) * (1 - .06 * H(static_cast<int>(std::floor(t)), 1, 5)); return Rgb{230 * k, 224 * k, 206 * k}; });
    for (double x : {.22, .78}) c.Box(x - .004, -.1, x + .004, .86, Cell::Flat({120, 116, 104})); }
  { Cell c(s, 3, 0, 4, 2); Room(c, .5); // a plant on the sill
    Curtain(c, -.05, .16, 1.1, 3, .74, 6); Curtain(c, .84, 1.05, 1.1, 3, .74, 7);
    Plant p{c};
    for (int k = 0; k < 13; ++k) { const double a = (k - 6) * .20 + .15 * (H(k, 1, 8) - .5); p.Leaf(.52, .82, a, .26 + .16 * H(k, 2, 8), .055, {52, 60, 40}, .5 * a, 2); }
    c.Fill(.42, .80, .62, 1.0, [](double x, double y) { return std::max({.80 - y, y - 1.0, std::abs(x - .52) - .09 + (y - .80) * .18}); }, Cell::Flat({92, 58, 42})); }
  { Cell c(s, 0, 1, 4, 2); Room(c, .55); // lace
    c.Box(-.1, -.1, 1.1, .98, [](double x, double y, double) {
      const double a = x * 13, b = y * 13, i = std::floor(a), j = std::floor(b), d = std::hypot(a - i - .5, b - j - .5), net = std::max(std::abs(std::sin(kPi * x * 60)), std::abs(std::sin(kPi * y * 60)));
      const double t = x * 7, fold = .82 + .18 * std::abs(t - std::floor(t) - .5) * 2, k = fold * (d < .30 && (static_cast<int>(i + j) % 2 == 0) ? .93 : .62 + .20 * Smooth(.80, 1, net));
      return Rgb{236 * k, 232 * k, 220 * k};
    }); }
  { Cell c(s, 1, 1, 4, 2); Room(c, .36); // the back of a wardrobe, and a bulb without a shade
    c.Box(.58, .20, .98, 1.1, Cell::Flat({74, 62, 50})); c.Box(.60, .22, .96, 1.1, Cell::Flat({104, 90, 72}));
    c.Box(.317, -.1, .323, .16, Cell::Flat({60, 56, 50})); c.Oval(.32, .20, .034, .042, Cell::Flat({255, 252, 240})); c.Oval(.32, .20, .16, .16, Cell::Flat({255, 246, 220}), .10, .30); }
  { Cell c(s, 2, 1, 4, 2); // boarded up from inside
    c.Box(-.1, -.1, 1.1, 1.1, Cell::Flat({24, 24, 26}));
    for (int k = 0; k < 5; ++k) { const double y = .02 + .20 * k, tilt = .05 * (H(k, 1, 9) - .5); c.Fill(-.1, y - .03, 1.1, y + .20, [=](double x, double q) { return std::abs(q - y - .085 - tilt * (x - .5)) - .078; }, [=, &H](double x, double q, double) { const double k2 = .62 + .20 * Fbm(x * .5 + k * .1, q, 40, 3, 1010) + .18 * H(k, 2, 9); return Rgb{128 * k2, 112 * k2, 92 * k2}; }); } }
  { Cell c(s, 3, 1, 4, 2); // nothing: the glass, and what little it gives back
    c.Box(-.1, -.1, 1.1, 1.1, [](double x, double y, double) { const double k = .30 + .22 * Smooth(.9, .0, y) + .10 * Smooth(.10, .0, std::abs(x * .8 + y * .5 - .55)); return Rgb{118 * k, 128 * k, 138 * k}; }); }
  return s.Done(3);
}

Image Waysigns() {
  // 2 x 9, four times as wide as high: sixteen names in white, and two boards with a picture and an arrow to the right
  Sheet s(1024, 1152, {0, 0, 0});
  for (int k = 0; k < 18; ++k) {
    Cell c(s, k % 2, k / 2, 2, 9);
    const bool name = k < 16;
    const Rgb ground = name ? Rgb{44, 82, 62} : Rgb{206, 200, 178}, ink = name ? Rgb{236, 234, 222} : Rgb{34, 34, 32};
    const auto Worn = [ground, k](double x, double y, double) { const double q = 1 - .16 * Smooth(.55, .8, Fbm(x * .5, y + k * .31, 9, 4, 1021)) - .10 * Smooth(.62, .7, Fbm(x, y * .5 + k * .17, 40, 3, 1022)); return Rgb{ground.r * q, ground.g * q, ground.b * q}; };
    c.Box(-.1, -.1, 1.1, .35, Worn);
    // a line round it
    c.Fill(0, 0, 1, .25, [](double x, double y) { const double u = std::abs(x - .5) - .478, v = std::abs(y - .125) - .103, d = std::max(u, v); return std::abs(d + .004) - .0035; }, Cell::Flat(ink));
    if (name) {
      const Lettering t(kStreets[k]);
      const double unit = std::min(.108 / 8, .86 / t.wide), x0 = .5 - t.wide * unit / 2, y0 = .125 - 4 * unit;
      c.Fill(.03, .03, .97, .22, [&](double x, double y) { return (t.To({(x - x0) / unit, (y - y0) / unit}) - .62) * unit; }, Cell::Flat(ink));
      continue;
    }
    // the arrow
    c.Fill(.60, .03, .96, .22, [](double x, double y) { const double dy = std::abs(y - .125); return std::min(std::max(std::abs(x - .74) - .10, dy - .017), std::max(.80 - x, (dy - (.925 - x) * .56) * .87)); }, Cell::Flat(ink));
    if (k == 16) { // two houses, one like the other
      for (double x0 : {.075, .275}) {
        c.Fill(x0 - .01, .03, x0 + .17, .21, [=](double x, double y) { const double u = std::abs(x - x0 - .08); return std::min(std::max({u - .062, y - .205, .115 - y}), std::max({(u - (y - .043) * 1.05) * .69, y - .122})); }, Cell::Flat(ink));
        c.Box(x0 + .068, .160, x0 + .094, .206, Worn); c.Box(x0 + .030, .135, x0 + .052, .158, Worn); c.Box(x0 + .110, .135, x0 + .132, .158, Worn);
      }
    } else { // swings
      for (double e : {-1.0, 1.0}) { c.Stroke(.27 + e * .125, .045, .27 + e * .165, .205, .0065, Cell::Flat(ink)); c.Stroke(.27 + e * .125, .045, .27 + e * .095, .205, .0065, Cell::Flat(ink)); }
      c.Stroke(.135, .047, .405, .047, .0065, Cell::Flat(ink));
      for (double e : {-.045, .045}) { for (double q : {-.018, .018}) c.Stroke(.27 + e + q, .05, .27 + e * 1.35 + q, .155, .0032, Cell::Flat(ink)); c.Stroke(.27 + e * 1.35 - .024, .157, .27 + e * 1.35 + .024, .157, .0055, Cell::Flat(ink)); }
    }
  }
  return s.Done(3);
}

// ------------------------------------------------------------------ sounds
namespace {
void Level(std::vector<double>& v, double by = .004) { double under = 0; for (double& x : v) { under += by * (x - under); x -= under; } }
} // namespace

Sound NightLoop() {
  // wind that hardly moves the leaves, a road that is not there, crickets, and once in a while a drop from a gutter
  const int rate = 24000;
  const size_t n = static_cast<size_t>(rate) * 16, fade = static_cast<size_t>(rate) * 2;
  Whiten w{61006};
  std::vector<double> raw(n + fade), v(n, 0.0);
  double a = 0, b = 0, c = 0, d = 0;
  for (size_t i = 0; i < raw.size(); ++i) { const double q = w(), t = static_cast<double>(i % n) / n; a += .009 * (q - a); b += .009 * (a - b); c += .30 * (q - c); d += .10 * (c - d); raw[i] = 8 * b + (c - d) * (.10 + .09 * std::sin(2 * kPi * 2 * t + 1) * std::sin(2 * kPi * t)); }
  for (size_t i = 0; i < n; ++i) { double q = raw[i]; if (i < fade) { const double t = static_cast<double>(i) / fade; q = q * std::sqrt(t) + raw[n + i] * std::sqrt(1 - t); } v[i] = q * .5; }
  // five of them, each at its own pitch and pace; whole numbers of chirps in the loop
  static const struct { double hz, chirps, pulses, loud, from; } all[] = {{4310, 26, 4, .050, .1}, {3980, 21, 3, .034, .37}, {4620, 29, 4, .022, .72}, {3720, 17, 5, .018, .55}, {4480, 23, 3, .012, .2}};
  for (const auto& q : all) for (int k = 0; k < static_cast<int>(q.chirps); ++k) {
    if (Hash2(k, static_cast<int>(q.hz), 1031) < .12) continue; // it listens
    const double at = 16 * (k + q.from + .06 * Hash2(k, static_cast<int>(q.hz), 1032)) / q.chirps;
    for (int p = 0; p < static_cast<int>(q.pulses); ++p) for (size_t j = 0, m = static_cast<size_t>(.022 * rate); j < m; ++j) {
      const double t = static_cast<double>(j) / rate, e = std::sin(kPi * j / m);
      v[(static_cast<size_t>((at + p * .034) * rate) + j) % n] += q.loud * e * e * std::sin(2 * kPi * q.hz * (1 - .012 * t / .022) * t);
    }
  }
  std::vector<double> wet(n, 0.0);
  for (double at : {3.1, 7.9, 8.6, 13.4}) for (size_t j = 0; j < static_cast<size_t>(rate / 6); ++j) { const double t = static_cast<double>(j) / rate; wet[static_cast<size_t>(at * rate) + j] += .10 * std::sin(2 * kPi * (620 + 60 * at) * (1 + 1.3 * t) * t) * std::exp(-t * 52) * std::min(1.0, t / .002); }
  Far(wet, rate, .45, .40);
  double mean = 0;
  for (size_t i = 0; i < n; ++i) { v[i] += wet[i]; mean += v[i] / static_cast<double>(n); }
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .40 / Peak(v));
  s.loop = true;
  return s;
}

Sound MusicBox() {
  // a small tune in three, written for this game: it goes round, never quite home, and three of its teeth are broken
  struct Note { double at; int note; };
  static const Note tune[] = {{0, 81}, {1, 85}, {2, 88}, {3, 86}, {4.5, 85}, {5, 83}, {6, 85}, {7, 81}, {8, 78}, {9, 80}, {11, 76},
                              {12, 81}, {13, 83}, {14, 85}, {15, 86}, {16, 90}, {17, 88}, {18, 85}, {19.5, 83}, {20, 81}, {21, 83},
                              {24, 88}, {25, 86}, {26, 85}, {27, 83}, {28.5, 85}, {29, 86}, {30, 85}, {31, 81}, {32, 78}, {33, 76}, {35, 80},
                              {36, 81}, {37, 85}, {38, 84}, {39, 83}, {40, 78}, {41, 80}};
  static const int under[14][3] = {{57, 64, 69}, {62, 66, 69}, {54, 61, 66}, {52, 59, 68}, {57, 64, 69}, {62, 66, 71}, {57, 61, 64}, {52, 59, 64}, {57, 64, 69}, {59, 62, 68}, {54, 61, 69}, {52, 56, 62}, {53, 57, 64}, {52, 59, 62}};
  const int rate = 24000;
  const double beat = 60 / 84.0;
  const size_t n = static_cast<size_t>(std::lround(42 * beat * rate));
  std::vector<double> v(n, 0.0);
  const auto Tooth = [&](double at, double hz, double loud) {
    const size_t from = static_cast<size_t>(at * rate), m = static_cast<size_t>(2.6 * rate);
    for (size_t j = 0; j < m; ++j) {
      const double t = static_cast<double>(j) / rate, end = std::min(1.0, (m - j) / (.05 * rate));
      double x = std::sin(2 * kPi * hz * t) * std::exp(-t * 2.1) + .36 * std::sin(2 * kPi * hz * 2.003 * t) * std::exp(-t * 3.6);
      if (hz * 5.4 < 10000) x += .20 * std::sin(2 * kPi * hz * 5.41 * t) * std::exp(-t * 15);
      v[(from + j) % n] += loud * end * std::min(1.0, t / .0012) * x;
    }
  };
  int k = 0;
  for (const Note& q : tune) if (++k % 13 != 9) Tooth(q.at * beat + .012 * Hash2(k, 1, 1041), Hz(q.note) * (1 + .0016 * (Hash2(q.note, 2, 1042) - .5)), .30 - .06 * Hash2(k, 3, 1043));
  for (int m = 0; m < 14; ++m) for (int c = 0; c < 3; ++c) Tooth((m * 3 + c) * beat + .010 * Hash2(m, c, 1044), Hz(under[m][c] + 12), c ? .10 : .15);
  // the little drum under it
  Whiten w{8801};
  for (int t = 0; t < 84; ++t) { double a = 0; for (size_t j = 0; j < static_cast<size_t>(rate / 60); ++j) { const double q = w(); a += .35 * (q - a); v[(static_cast<size_t>(t * beat / 2 * rate) + j) % n] += .035 * a * std::exp(-static_cast<double>(j) / rate * 260); } }
  Far(v, rate, .40, .22);
  double mean = 0;
  for (double x : v) mean += x / static_cast<double>(n);
  for (double& x : v) x -= mean;
  Sound s = Shut(v, rate, .55 / Peak(v));
  s.loop = true;
  return s;
}

Sound BoxFlag() {
  // a little tin flag on a dry rivet, and where it stops
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 8 / 10), 0.0);
  Knock(v, rate, 0, .30, 900, .02, .2, 231);
  Whiten w{2310};
  Band f;
  for (size_t i = 0; i < static_cast<size_t>(.26 * rate); ++i) { const double t = static_cast<double>(i) / rate, p = t / .26; v[i] += .34 * std::sin(kPi * p) * f(w() * std::pow(.5 + .5 * std::sin(2 * kPi * (62 + 30 * p) * t), 3), 1900 + 900 * p, .06, rate); }
  Knock(v, rate, .27, .80, 1240, .06, .35, 232);
  Level(v);
  return InHall(v, rate, .25, .46);
}

Sound DoorRattle() {
  // a handle that turns, and a door that does not
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 13 / 10), 0.0);
  const double at[] = {0, .11, .24, .36, .47}, loud[] = {.5, .95, .8, .9, .55};
  for (int k = 0; k < 5; ++k) { Knock(v, rate, at[k], loud[k], 230 + 40 * (k % 2), .02, 1.9, 241 + static_cast<uint32_t>(k)); Knock(v, rate, at[k] + .018, loud[k] * .5, 1450 + 160 * k, .02, .1, 251 + static_cast<uint32_t>(k)); }
  Level(v);
  return InHall(v, rate, .30, .42);
}

Sound DoorKnock() {
  // the same, from inside another house: three knocks through wood
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 16 / 10), 0.0);
  for (int k = 0; k < 3; ++k) { Knock(v, rate, .27 * k, .9 - .12 * k, 150 + 9 * k, .025, 2.3, 261 + static_cast<uint32_t>(k)); Knock(v, rate, .27 * k + .004, .3, 410, .02, .4, 265 + static_cast<uint32_t>(k)); }
  double lp = 0;
  for (double& x : v) { lp += .16 * (x - lp); x = lp; }
  Level(v);
  return InHall(v, rate, .8, .40);
}

Sound HouseLatch() {
  // the snib goes back, the lock turns over: twice, a moment apart
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 15 / 10), 0.0);
  Knock(v, rate, 0, .55, 1700, .02, .3, 271);
  Knock(v, rate, .14, 1.0, 620, .05, 1.3, 272);
  Knock(v, rate, .17, .5, 1900, .03, .2, 273);
  Knock(v, rate, .56, .38, 600, .05, 1.0, 274);
  Knock(v, rate, .59, .18, 1840, .03, .1, 275);
  Level(v);
  return InHall(v, rate, .55, .44);
}

Sound HouseDoor() {
  // it comes away from its frame, the hinges speak, and it stops against something soft
  const int rate = Sound().rate;
  std::vector<double> v(static_cast<size_t>(rate * 24 / 10), 0.0);
  Knock(v, rate, 0, .8, 170, .03, 2.2, 281);
  Whiten w{2811};
  Band f, g;
  for (size_t i = 0; i < static_cast<size_t>(1.25 * rate); ++i) {
    const double t = static_cast<double>(i) / rate, p = t / 1.25, grip = std::pow(.5 + .5 * std::sin(2 * kPi * (21 + 16 * std::sin(3 * p)) * t), 4), e = std::sin(kPi * std::pow(p, .8));
    v[static_cast<size_t>(.05 * rate) + i] += .42 * e * f(w() * grip, 610 + 260 * std::sin(2.4 * p), .05, rate) + .05 * e * g(w(), 260, .5, rate);
  }
  Knock(v, rate, 1.33, .5, 120, .02, 1.9, 282);
  Level(v);
  return InHall(v, rate, .45, .44);
}

} // namespace yrart
