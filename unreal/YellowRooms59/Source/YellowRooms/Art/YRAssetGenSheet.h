// Sheets of pictures painted one thing over the other, leaves, and letters. Private to the generator.
#pragma once

#include "YRAssetGenParts.h"

#include <initializer_list>

namespace yrart {
namespace parts {

// ------------------------------------------------------------------ a sheet to paint on, one thing over the other
struct Sheet {
  int w, h;
  std::vector<float> px; // r, g, b, cover
  Sheet(int w_, int h_, Rgb ground, float cover = 1) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_ * 4) { for (size_t k = 0; k < px.size(); k += 4) { px[k] = static_cast<float>(ground.r); px[k + 1] = static_cast<float>(ground.g); px[k + 2] = static_cast<float>(ground.b); px[k + 3] = cover; } }
  /** `fn(x, y, colour)` gives how much of the texel is covered; x0..y1 in texels. */
  void Paint(double x0, double y0, double x1, double y1, const std::function<double(double, double, Rgb&)>& fn) {
    for (int y = std::max(0, static_cast<int>(y0)); y < std::min<double>(h, y1 + 1); ++y) for (int x = std::max(0, static_cast<int>(x0)); x < std::min<double>(w, x1 + 1); ++x) {
      Rgb c{0, 0, 0};
      const double a = std::min(1.0, fn(x + .5, y + .5, c));
      if (a <= 0) continue;
      float* p = &px[(static_cast<size_t>(y) * w + x) * 4];
      p[0] += static_cast<float>((c.r - p[0]) * a); p[1] += static_cast<float>((c.g - p[1]) * a); p[2] += static_cast<float>((c.b - p[2]) * a); p[3] += static_cast<float>((1 - p[3]) * a);
    }
  }
  Image Done(int channels, bool linear = false) const {
    Image i;
    i.w = w; i.h = h; i.channels = channels; i.linear = linear;
    i.px.resize(static_cast<size_t>(w) * h * channels);
    for (size_t k = 0, n = static_cast<size_t>(w) * h; k < n; ++k) for (int c = 0; c < channels; ++c) i.px[k * channels + c] = To8(px[k * 4 + c] * (c == 3 ? 255 : 1));
    return i;
  }
};
/** One cell of a sheet, 0 to 1 across and `tall` down; nothing leaves it. */
struct Cell {
  Sheet& s;
  double x0, y0, k, tall; // texels; k texels for 1
  int xe, ye;
  Cell(Sheet& sheet, int col, int row, int cols, int rows) : s(sheet), x0(static_cast<double>(sheet.w) * col / cols), y0(static_cast<double>(sheet.h) * row / rows), k(static_cast<double>(sheet.w) / cols), tall(static_cast<double>(sheet.h) / rows / k), xe(sheet.w * (col + 1) / cols), ye(sheet.h * (row + 1) / rows) {}
  using Skin = std::function<Rgb(double, double, double)>; // colour at a place, and how deep inside
  /** Everything where `d` (a distance, in cells) is below 0. */
  void Fill(double ax, double ay, double bx, double by, const std::function<double(double, double)>& d, const Skin& c, double soft = 0, double strong = 1) {
    const double e = std::max(soft, .7 / k);
    s.Paint(std::max(x0, x0 + (ax - e) * k), std::max(y0, y0 + (ay - e) * k), std::min<double>(xe - 1, x0 + (bx + e) * k), std::min<double>(ye - 1, y0 + (by + e) * k), [&](double px, double py, Rgb& out) {
      const double x = (px - x0) / k, y = (py - y0) / k, q = d(x, y), a = strong * (1 - Smooth(-e, e, q));
      if (a > 0) out = c(x, y, -q);
      return a;
    });
  }
  static Skin Flat(Rgb c) { return [c](double, double, double) { return c; }; }
  void Box(double ax, double ay, double bx, double by, const Skin& c, double round = 0) { Fill(ax, ay, bx, by, [=](double x, double y) { const double u = std::abs(x - (ax + bx) / 2) - (bx - ax) / 2 + round, v = std::abs(y - (ay + by) / 2) - (by - ay) / 2 + round; return std::hypot(std::max(u, 0.0), std::max(v, 0.0)) + std::min(std::max(u, v), 0.0) - round; }, c); }
  void Oval(double cx, double cy, double rx, double ry, const Skin& c, double soft = 0, double strong = 1) { const double out = 1 + soft / std::min(rx, ry); Fill(cx - rx * out, cy - ry * out, cx + rx * out, cy + ry * out, [=](double x, double y) { return (std::hypot((x - cx) / rx, (y - cy) / ry) - 1) * std::min(rx, ry); }, c, soft, strong); }
  void Stroke(double ax, double ay, double bx, double by, double r, const Skin& c) { Fill(std::min(ax, bx) - r, std::min(ay, by) - r, std::max(ax, bx) + r, std::max(ay, by) + r, [=](double x, double y) { return Segment(x, y, ax, ay, bx, by) - r; }, c); }
  void BowStroke(Pt a, Pt b, Pt c, double r, const Skin& q) { Fill(std::min({a.x, b.x, c.x}) - r, std::min({a.y, b.y, c.y}) - r, std::max({a.x, b.x, c.x}) + r, std::max({a.y, b.y, c.y}) + r, [=](double x, double y) { return ToBow({x, y}, a, b, c) - r; }, q); }
  /** A body of revolution seen from the side: half widths at heights from top to foot, lit from the left. */
  void Body(double cx, double top, double foot, std::vector<double> half, Rgb c, double gloss = 0) {
    const double most = *std::max_element(half.begin(), half.end());
    const auto At = [half](double t) { const double q = std::min(std::max(t, 0.0), 1.0) * (half.size() - 1); const size_t i = std::min(half.size() - 2, static_cast<size_t>(q)); const double f = q - i, e = f * f * (3 - 2 * f); return half[i] + (half[i + 1] - half[i]) * e; };
    Fill(cx - most, top, cx + most, foot, [=](double x, double y) { return std::max(std::abs(x - cx) - At((y - top) / (foot - top)), std::max(top - y, y - foot)); }, [=](double x, double y, double) {
      const double r = std::max(1e-4, At((y - top) / (foot - top))), t = std::min(1.0, std::max(-1.0, (x - cx) / r));
      const double l = .50 + .58 * std::max(0.0, std::sqrt(std::max(0.0, 1 - t * t)) * .72 - t * .52), g = gloss * std::exp(-std::pow((t + .45) / .13, 2));
      return Rgb{c.r * l + 200 * g, c.g * l + 200 * g, c.b * l + 195 * g};
    });
  }
};

// ------------------------------------------------------------------ leaves
struct Plant {
  Cell& c;
  /** A leaf from its foot, `a` its way (0 up, clockwise), `l` long and `w` wide; `droop` bends it over. */
  void Leaf(double x, double y, double a, double l, double w, Rgb t, double droop = 0, int veins = 6) {
    const double dx = std::sin(a), dy = -std::cos(a), reach = l + w + std::abs(droop) * l;
    c.Fill(x - reach, y - reach, x + reach, y + reach, [=](double px, double py) {
      const double u = ((px - x) * dx + (py - y) * dy) / l, v = (-(px - x) * dy + (py - y) * dx) / l - droop * u * u;
      if (u < 0 || u > 1) return .01 + std::abs(u - (u > 1)) * l;
      return (std::abs(v) - w / l * .5 * std::pow(std::sin(kPi * std::pow(u, .72)), .9)) * l;
    }, [=](double px, double py, double in) {
      const double u = ((px - x) * dx + (py - y) * dy) / l, v = (-(px - x) * dy + (py - y) * dx) / l - droop * u * u;
      double k = v < 0 ? .84 : 1.06;
      k *= .80 + .30 * u;
      k += .30 * (1 - Smooth(.004, .012, std::abs(v)));
      const double q = (u - std::abs(v) * 1.1) * veins;
      k += .10 * (1 - Smooth(.04, .16, std::abs(q - std::floor(q) - .5)));
      k *= 1 - .25 * (1 - Smooth(0, .004, in));
      return Rgb{t.r * k, t.g * k, t.b * k};
    });
  }
  void Stem(Pt a, Pt b, Pt e, double r, Rgb t) { c.BowStroke(a, b, e, r, Cell::Flat(t)); }
};

// ------------------------------------------------------------------ letters: strokes on a grid 8 high, x and y a digit each
struct Glyph { char ch; double w; const char* strokes; }; // "l" a line through its points, "b" bows: a, over b, to c, over d, to e
inline const Glyph kGlyphs[] = {
    {'A', 6, "l083068 l1555"}, {'B', 5, "l30000838 l0434 b3050525434 b3454565838"}, {'C', 6, "b615030000408385867"}, {'D', 6, "l30000838 b3060646838"}, {'E', 5, "l50000858 l0444"},
    {'F', 5, "l500008 l0444"}, {'G', 6, "b6150300004083868 65 l6535"}, {'H', 6, "l0008 l6068 l0464"}, {'I', 0, "l0008"}, {'J', 4, "l4046 b4648280806"}, {'K', 5, "l0008 l5005 l2358"},
    {'L', 4, "l000848"}, {'M', 6, "l0800356068"}, {'N', 6, "l08006860"}, {'O', 6, "b300004083868646030"}, {'P', 5, "l0800 l0030 b3050525434 l3404"}, {'Q', 6, "b300004083868646030 l4668"},
    {'R', 5, "l0800 l0030 b3050525434 l3404 l3458"}, {'S', 5, "b51402000020434545658381807"}, {'T', 6, "l0060 l3038"}, {'U', 6, "l0005 b0508386865 l6560"}, {'V', 6, "l003860"}, {'W', 8, "l0028416880"},
    {'X', 6, "l0068 l6008"}, {'Y', 6, "l003460 l3438"}, {'Z', 5, "l00500858"}, {'&', 6, "l6812 b1210305042 b423314050608285865"}, {'\'', 0, "l0002"}, {'.', 0, "l0808"},
    {'0', 4, "b200004082848444020"}, {'1', 2, "l022028"}, {'2', 4, "b0200204042 l420848"}, {'3', 4, "b0100204042444424 b24444648280807"}, {'4', 4, "l300646 l3338"},
    {'5', 4, "l400003 b03434648280807"}, {'6', 4, "b4000050828484644240406"}, {'7', 4, "l004018"}, {'8', 4, "b200002042444424020 b240406082848464424"}, {'9', 4, "b0848434020000204244442"}};
struct Lettering {
  struct Bit { bool bow; Pt a, b, c; };
  std::vector<Bit> bits;
  double wide = 0;
  explicit Lettering(const char* text, double gap = 2.2) {
    double x = 0;
    for (const char* p = text; *p; ++p) {
      if (*p == ' ') { x += 2.6; continue; }
      for (const Glyph& g : kGlyphs) if (g.ch == *p) {
        std::vector<Pt> at;
        char kind = 0;
        const auto End = [&] { if (kind == 'l') for (size_t k = 0; k + 1 < at.size(); ++k) bits.push_back({false, at[k], at[k], at[k + 1]}); if (kind == 'b') for (size_t k = 0; k + 2 < at.size(); k += 2) bits.push_back({true, at[k], at[k + 1], at[k + 2]}); at.clear(); };
        double first = -1;
        for (const char* q = g.strokes; *q; ++q) {
          if (*q == ' ') continue;
          if (*q == 'l' || *q == 'b') { End(); kind = *q; continue; }
          if (first < 0) first = *q - '0'; else { at.push_back({x + first, static_cast<double>(*q - '0')}); first = -1; }
        }
        End();
        x += g.w + gap;
        break;
      }
    }
    wide = x - gap;
  }
  double To(Pt q, double* along = nullptr) const {
    double best = 1e9;
    for (const Bit& b : bits) {
      if (q.x < std::min({b.a.x, b.b.x, b.c.x}) - 2 || q.x > std::max({b.a.x, b.b.x, b.c.x}) + 2) continue;
      double t = 0;
      const double d = b.bow ? ToBow(q, b.a, b.b, b.c, &t) : Segment(q.x, q.y, b.a.x, b.a.y, b.c.x, b.c.y);
      if (d < best) { best = d; if (along) *along = b.bow ? t : 0; }
    }
    return best;
  }
};

} // namespace parts
} // namespace yrart
