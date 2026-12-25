#include "YRRelief.h"
#include "YRAssetGenParts.h"

namespace yrart {

using namespace parts;

const std::vector<SurfaceArt>& Surfaces() {
  static const std::vector<SurfaceArt> all = {
      {"Wallpaper", Wallpaper, kWallpaperRepeat, 1.0}, {"Carpet", Carpet, kCarpetRepeat, .7}, {"CeilingTile", CeilingTile, kCeilingRepeat, .8},
      {"ConcreteFloor", ConcreteFloor, kFloorRepeat, 1.0}, {"RoadPaint", RoadPaint, kFloorRepeat, 1.0}, {"ConcreteWall", ConcreteWall, kConcreteRepeat, 1.0},
      {"ConcreteCeiling", ConcreteCeiling, kConcreteRepeat, 1.0}, {"Metal", Metal, kMetalRepeat, 1.0}, {"Timber", Timber, kTimberRepeat, .9},
      {"BlockWall", BlockWall, kBlockRepeat, 1.0}, {"CarDust", CarDust, kDustRepeat, 1.0},
      {"PeelPaint", PeelPaint, kPeelRepeat, 1.0}, {"BarePlaster", BarePlaster, kBareRepeat, 1.0}, {"BrickWall", BrickWall, kBrickRepeat, .9}, {"PipeWrap", PipeWrap, kWrapRepeat, .9}, {"RustMetal", RustMetal, kRustRepeat, .9},
      {"BellPaper", BellPaper, kBellRepeat, 1.0}, {"WovenCarpet", WovenCarpet, kWovenRepeat, .6}, {"Panelling", Panelling, kPanelRepeat, 1.0}, {"Wood", Wood, kWoodRepeat, 1.0},
      {"Parquet", Parquet, kParquetRepeat, 1.0}, {"Plaster", Plaster, kPlasterRepeat, 1.0}, {"Tile", Tile, kTileRepeat, 1.0}, {"Cloth", Cloth, kClothRepeat, .8},
      {"FloorTile", FloorTile, kFloorTileRepeat, 1.0}, {"Louvre", Louvre, kLouvreRepeat, .9}, {"Books", Books, kBooksRepeat, .8}, {"Ground", Ground, kGroundRepeat, .8},
      {"Terrazzo", Terrazzo, kTerrazzoRepeat, 1.0}, {"Panels", Panels, kPanelsRepeat, .8}, {"Moss", Moss, kMossRepeat, .7},
      {"Siding", Siding, kSidingRepeat, 1.0}, {"Shingle", Shingle, kShingleRepeat, .9}, {"Asphalt", Asphalt, kAsphaltRepeat, .8}, {"Paving", Paving, kPavingRepeat, .9},
      {"Lawn", Lawn, kLawnRepeat, .45}, {"Hedge", Hedge, kHedgeRepeat, .6}, {"Bark", Bark, kBarkRepeat, 1.0},
      {"PoolTile", PoolTile, kPoolTileRepeat, 1.0}, {"Mosaic", Mosaic, kMosaicRepeat, 1.0},
      {"PileCarpet", PileCarpet, kPileRepeat, .6}, {"Mud", Mud, kMudRepeat, .8}, {"MudBank", MudBank, kMudBankRepeat, .8}, {"Rock", Rock, kRockRepeat, 1.0}, {"Slab", Slab, kSlabRepeat, 1.0},
      {"Damask", Damask, kDamaskRepeat, 1.0}, {"Oil", Oil, kOilRepeat, 1.0}, {"Skin", Skin, kSkinRepeat, 1.0}, {"Hair", Mane, kHairRepeat, .8},
      {"MossBed", MossBed, kMossBedRepeat, .7}, {"LimeWall", LimeWall, kLimeRepeat, 1.0}, {"Drape", Drape, kDrapeRepeat, .8}};
  return all;
}

const std::vector<SurfaceArt>& Sheets() {
  static const std::vector<SurfaceArt> all = {{"Foliage", Foliage, 0, 1.0}, {"Crown", Crown, 0, 1.0}};
  return all;
}
const std::vector<SurfaceArt>& Fine() {
  static const std::vector<SurfaceArt> all = [] {
    std::vector<SurfaceArt> v = Surfaces();
    v.insert(v.end(), Sheets().begin(), Sheets().end());
    return v;
  }();
  return all;
}

int SurfaceSize(const SurfaceArt& s, int most) { return std::min(most, s.metres <= 0 || s.metres >= 2.0 ? 4096 : 2048); }

namespace {

/** A tile blurred over 2r + 1 texels each way, wrapped round. */
std::vector<float> Blurred(const std::vector<float>& a, int n, int r) {
  std::vector<float> b(a.size()), c(a.size());
  const double w = 1.0 / (2 * r + 1);
  const auto At = [n](int k) { return static_cast<size_t>((k % n + n) % n); };
  for (int y = 0; y < n; ++y) {
    const float* row = &a[static_cast<size_t>(y) * n];
    double sum = 0;
    for (int i = -r; i <= r; ++i) sum += row[At(i)];
    for (int x = 0; x < n; ++x) { b[static_cast<size_t>(y) * n + x] = static_cast<float>(sum * w); sum += row[At(x + r + 1)] - row[At(x - r)]; }
  }
  std::vector<double> col(static_cast<size_t>(n), 0.0);
  for (int j = -r; j <= r; ++j) for (int x = 0; x < n; ++x) col[static_cast<size_t>(x)] += b[At(j) * n + x];
  for (int y = 0; y < n; ++y) {
    const size_t in = At(y + r + 1) * n, out = At(y - r) * n;
    for (int x = 0; x < n; ++x) { c[static_cast<size_t>(y) * n + x] = static_cast<float>(col[static_cast<size_t>(x)] * w); col[static_cast<size_t>(x)] += b[in + x] - b[out + x]; }
  }
  return c;
}

Image Blank(int n) {
  Image i;
  i.w = i.h = n; i.channels = 3; i.linear = true;
  i.px.resize(static_cast<size_t>(n) * n * 3);
  return i;
}
Image One(uint8_t r, uint8_t g, uint8_t b) {
  Image i = Blank(8);
  for (size_t k = 0; k < i.px.size(); k += 3) { i.px[k] = r; i.px[k + 1] = g; i.px[k + 2] = b; }
  return i;
}

} // namespace

Image FlatNormal() { return One(128, 128, 255); }
Image FlatLie() { return One(255, 180, 128); }

SurfaceMaps DrawSurface(const SurfaceArt& s, int size) {
  SurfaceMaps m;
  if (s.metres <= 0) { // four cells across
    Side() = size / 4;
    m.colour = s.draw();
    Side() = 0;
    for (Image* i : {&m.normal, &m.lie}) { i->w = m.colour.w; i->h = m.colour.h; i->channels = 3; i->linear = true; }
    m.normal.px.swap(m.colour.nrm);
    m.lie.px.swap(m.colour.lie);
    return m;
  }
  Side() = size;
  m.colour = s.draw();
  Side() = 0;
  const int n = m.colour.w;
  std::vector<float> high, rough;
  high.swap(m.colour.mm);
  rough.swap(m.colour.rough);
  if (high.empty()) { m.normal = FlatNormal(); m.lie = FlatLie(); return m; }
  const double texel = s.metres * 1000 / n; // mm
  const auto At = [&](int x, int y) { return static_cast<size_t>((y % n + n) % n) * n + static_cast<size_t>((x % n + n) % n); };
  // from the differences over three rows: less nervous than from one
  m.normal = Blank(n);
  for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
    const double dx = (high[At(x + 1, y - 1)] - high[At(x - 1, y - 1)] + 2 * (high[At(x + 1, y)] - high[At(x - 1, y)]) + high[At(x + 1, y + 1)] - high[At(x - 1, y + 1)]) / (8 * texel) * s.bend;
    const double dy = (high[At(x - 1, y + 1)] - high[At(x - 1, y - 1)] + 2 * (high[At(x, y + 1)] - high[At(x, y - 1)]) + high[At(x + 1, y + 1)] - high[At(x + 1, y - 1)]) / (8 * texel) * s.bend;
    const double l = 1 / std::sqrt(1 + dx * dx + dy * dy);
    uint8_t* p = &m.normal.px[(static_cast<size_t>(y) * n + x) * 3];
    p[0] = To8(127.5 - 127.5 * dx * l + .5); p[1] = To8(127.5 - 127.5 * dy * l + .5); p[2] = To8(127.5 + 127.5 * l + .5);
  }
  // how much of the sky the neighbourhood hides, near and further off
  std::vector<float> shut(high.size(), 0.f);
  for (double reach : {1.5, 4.0, 10.0, 24.0}) { // mm
    const int r = std::max(1, static_cast<int>(std::lround(reach / texel)));
    if (r > n / 8) break;
    const std::vector<float> mean = Blurred(Blurred(high, n, r), n, r);
    const double by = .62 / (r * texel) * s.bend;
    for (size_t k = 0; k < high.size(); ++k) shut[k] += static_cast<float>(std::max(0.f, mean[k] - high[k]) * by);
  }
  float low = high[0], top = high[0];
  for (float h : high) { low = std::min(low, h); top = std::max(top, h); }
  const double span = std::max(1e-6, static_cast<double>(top) - low);
  m.lie = Blank(n);
  for (size_t k = 0; k < high.size(); ++k) {
    m.lie.px[k * 3] = To8(255 * (.30 + .70 * std::exp(-1.1 * shut[k])) + .5);
    m.lie.px[k * 3 + 1] = To8(255 * rough[k] + .5);
    m.lie.px[k * 3 + 2] = To8(255 * (high[k] - low) / span + .5);
  }
  return m;
}

std::vector<SurfaceFile> SurfaceFiles(int k, int most) {
  const std::vector<SurfaceArt>& all = Fine();
  std::vector<SurfaceFile> out;
  if (k < 0 || k >= static_cast<int>(all.size())) return out;
  const SurfaceArt& s = all[static_cast<size_t>(k)];
  const SurfaceMaps m = DrawSurface(s, SurfaceSize(s, most));
  const std::string at = std::string("T_YR") + s.name;
  out.push_back({at + ".png", EncodePng(m.colour)});
  out.push_back({at + "_N.png", EncodePng(m.normal)});
  out.push_back({at + "_S.png", EncodePng(m.lie)});
  return out;
}

} // namespace yrart
