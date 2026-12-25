// Level 9 as it is played: mud, prints, and the water that comes back.
#include "Mesh/YRSeaMesh.h"

#include "Core/YRRng.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <mutex>

namespace yr {
namespace stage {

using namespace sea;
using plan::P2;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kChunks = mesh::kSeaAcross * mesh::kSeaAcross;
constexpr int kBatch = 64, kBatches = 16;    // one's own prints are kept this long, and those beside them
constexpr double kTideFor = 95;              // s until it is high
constexpr double kNearShip = 8.5;            // m: near enough to see what happened there
constexpr size_t kShipsEnough = 5;           // whoever has looked at so many of the others has seen that they lead nowhere
constexpr double kChin = 1.12;               // m of a person under water while they are carried
constexpr int kTagBarge = 1000, kTagShip = 2000;

double Ease(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }
P2 Dir(double t) { return {std::cos(t), std::sin(t)}; }

/** Prints one after the other, the oldest forgotten. The workers read while the player writes. */
class Line {
public:
  void Clear() { const std::lock_guard<std::mutex> g(lock_); all_.clear(); first_ = 0; }
  void Add(const Print& p) {
    const std::lock_guard<std::mutex> g(lock_);
    all_.push_back(p);
    if (all_.size() > static_cast<size_t>(kBatch) * kBatches) { for (int k = 0; k < kBatch; ++k) all_.pop_front(); first_ += kBatch; }
  }
  int Count() const { return first_ + static_cast<int>(all_.size()); } // as many as there ever were
  int First() const { return first_; }
  const Print& At(int k) const { return all_[static_cast<size_t>(k - first_)]; }
  /** How the batch in a slot looks: its number, and how many are in it. 0: nothing there. */
  int Look(int slot) const {
    for (int b = first_ / kBatch; b * kBatch < Count(); ++b) if (b % kBatches == slot) return b * (kBatch + 1) + std::min(kBatch, Count() - b * kBatch);
    return 0;
  }
  std::vector<Print> Of(int look) const {
    const std::lock_guard<std::mutex> g(lock_);
    const int b = (look - 1) / (kBatch + 1), n = look - b * (kBatch + 1);
    std::vector<Print> out;
    for (int k = b * kBatch; k < b * kBatch + n; ++k) if (k >= first_ && k < first_ + static_cast<int>(all_.size())) out.push_back(all_[static_cast<size_t>(k - first_)]);
    return out;
  }
private:
  mutable std::mutex lock_;
  std::deque<Print> all_;
  int first_ = 0;
};

class SeaStage final : public Stage {
public:
  bool Build(uint32_t seed) override {
    if (!sea::Build(L, seed, each)) return false;
    day_.Take(L);
    std::vector<Upright> all;
    Solids(L, all);
    ground_.Clear();
    for (const Upright& u : all) // what stands at an edge of the map stands beyond the opposite one as well
      for (double dx : {-kSize, 0.0, kSize}) for (double dz : {-kSize, 0.0, kSize}) {
        Upright v = u;
        v.x += dx;
        v.z += dz;
        const double far = std::hypot(u.hx, u.hz) + 4;
        if (v.x > -far && v.x < kSize + far && v.z > -far && v.z < kSize + far) ground_.Add(v);
      }
    ground_.Finish();
    ground_.land = [this](double x, double z) { return L.InShaft(x, z) ? -1e9 : L.Fine(x, z); };
    walker_.steep = kSteep;
    for (int c = 0; c < kChunks; ++c) {
      bool wet = false;
      for (double x = 0; x <= mesh::kSeaChunk; x += 1) for (double z = 0; z <= mesh::kSeaChunk; z += 1) wet = wet || L.High(CornerOf(c).x + x, CornerOf(c).z + z) < kFlood;
      wet_[static_cast<size_t>(c)] = wet;
      printed_[static_cast<size_t>(c)] = mesh::AnySeaPrints(L, c);
    }
    // from where the breakwater can be reached on foot, without water
    const WalkMap low(L, false);
    good_ = low.Reached(WalkMap::Cell({Level::WallX(L.startZ), L.startZ}) + WalkMap::kCells, false);
    good_.resize(WalkMap::kCells);
    barges_.clear();
    for (size_t k = 0; k < L.crossings.size(); ++k) if (L.crossings[k].how == Over::Barge) barges_.push_back(static_cast<int>(k));
    floats_.clear();
    for (size_t k = 0; k < L.ships.size(); ++k) if (L.ships[k].floats) floats_.push_back(static_cast<int>(k));
    Restart();
    return true;
  }
  void Restart() override {
    tide_ = -1;
    water_ = kEbb;
    clock_ = 0;
    seen_.assign(L.ships.size(), 0);
    own_.Clear();
    other_.Clear();
    next_ = 0;
    out_ = false;
    way_.clear();
    adrift_ = false;
    laps_ = {0, 0};
    const double t = Level::WallTurn(L.startZ);
    const P2 q = P2{Level::WallX(L.startZ), L.startZ} + P2{std::sin(t), -std::cos(t)} * .55;
    Stand({q.x, kWallTop, q.z}, -kPi / 2, -.10);
    detail_.fill(2);
    Details();
    Loose();
    cues.clear();
    say.clear();
  }
  void Stand(V3 soles, double yaw, double lift) override {
    laps_ = {0, 0};
    walker_.Put(soles, yaw);
    walker_.lift = lift;
    adrift_ = false;
    printed_at_ = {soles.x, soles.z};
    Around();
    Details();
    Loose();
  }
  uint64_t Print() const override { return PrintOf(L); }

  // ---------------------------------------------------------------------------------------------- what is seen
  static constexpr int kGround = 0, kThings = kChunks, kPrints = 2 * kChunks, kWaterPart = 3 * kChunks, kSky = kWaterPart + 1, kOwn = kSky + 1, kOther = kOwn + kBatches, kAll = kOther + kBatches;
  int Parts() const override { return kAll; }
  void Wanted(std::vector<Want>& out) const override {
    const V3 e = Eye();
    for (int c = 0; c < kChunks; ++c) {
      double d;
      const V3 off = Nearest(c, &d);
      if (d > mesh::kSeaEye) continue;
      out.push_back({kGround + c, 0, off, d});
      if (d < 172) out.push_back({kThings + c, 0, off, d + 2});
      if (printed_[static_cast<size_t>(c)] && d < 62) out.push_back({kPrints + c, 0, off, d + 3});
      if (wet_[static_cast<size_t>(c)]) { const P2 q = CornerOf(c); out.push_back({kWaterPart, c, off + V3{q.x, water_, q.z}, d + 1}); }
    }
    out.push_back({kSky, 0, e, 0});
    for (int k = 0; k < kBatches; ++k)
      for (int which = 0; which < 2; ++which) {
        const Line& l = which ? other_ : own_;
        const int look = l.Look(k);
        if (!look) continue;
        const P2 q = l.At(std::max(l.First(), (look - 1) / (kBatch + 1) * kBatch)).at; // the first of them: the mesh is built about the map, near it
        const V3 off = Beside(q);
        const double d = plan::Length(To(q, {walker_.at.x, walker_.at.z}));
        if (d < 110) out.push_back({(which ? kOther : kOwn) + k, 0, off, d * .2 + 3});
      }
  }
  int LookOf(const Want& w) const override {
    if (w.part < kThings) return detail_[static_cast<size_t>(w.part)];
    if (w.part >= kPrints && w.part < kWaterPart) return tide_ > kTideFor * .8;
    if (w.part >= kOther) return other_.Look(w.part - kOther);
    if (w.part >= kOwn) return own_.Look(w.part - kOwn);
    return 0;
  }
  mesh::Piece Part(int part, int look) const override {
    if (part < kThings) return mesh::BuildSeaGround(L, day_, part, look);
    if (part < kPrints) return mesh::BuildSeaThings(L, day_, part - kThings);
    if (part < kWaterPart) return mesh::BuildSeaPrints(L, day_, part - kPrints, look != 0);
    if (part == kWaterPart) return mesh::BuildSeaWater();
    if (part == kSky) return mesh::BuildSeaSky();
    std::vector<sea::Print> all = (part < kOther ? own_ : other_).Of(look);
    for (sea::Print& p : all) p.at = all[0].at + To(all[0].at, p.at); // in one piece, over an edge as well
    return mesh::BuildPrints(L, day_, all, 0, all.size());
  }
  int Movers() const override { return static_cast<int>(barges_.size() + floats_.size()); }
  Moved MoverAt(int i) const override {
    Moved m;
    const bool barge = i < static_cast<int>(barges_.size());
    const int k = barge ? barges_[static_cast<size_t>(i)] : floats_[static_cast<size_t>(i) - barges_.size()];
    const P2 at = barge ? L.crossings[static_cast<size_t>(k)].at : L.ships[static_cast<size_t>(k)].at;
    if (Apart(at, {walker_.at.x, walker_.at.z}) > 172) return m;
    m.piece = i;
    const double turn = barge ? L.crossings[static_cast<size_t>(k)].turn : L.ships[static_cast<size_t>(k)].turn;
    const double up = Afloat(i), y = Under(i), roll = barge ? L.crossings[static_cast<size_t>(k)].lean * (1 - up) + up * .004 * std::sin(clock_ * .7 + i) : L.ships[static_cast<size_t>(k)].roll * (1 - up) + up * .025 * std::sin(clock_ * .5 + i * 1.7);
    const V3 off = Beside(at);
    m.at = {at.x + off.x, y, at.z + off.z};
    const double c = std::cos(turn), s = std::sin(turn), cr = std::cos(roll), sr = std::sin(roll);
    m.x = {c, 0, s};
    m.y = {-s * sr, cr, c * sr};
    m.z = {-s * cr, -sr, c * cr};
    return m;
  }
  int Pieces() const override { return Movers(); }
  mesh::Piece PieceOf(int i) const override {
    return i < static_cast<int>(barges_.size()) ? mesh::BuildSeaBarge(L.crossings[static_cast<size_t>(barges_[static_cast<size_t>(i)])], day_)
                                                : mesh::BuildSeaShip(L.ships[static_cast<size_t>(floats_[static_cast<size_t>(i) - barges_.size()])], day_);
  }
  Air AirNow() const override {
    Air a;
    a.mist = {43, 45, 46};
    a.per = .0145;
    a.clear = 12;
    a.sky = true;
    a.over = {38, 42, 47};
    a.glare = {17, 15, 11};
    a.sunFrom = day_.from;
    a.time = clock_;
    return a;
  }
  View ViewNow() const override { return {Eye(), walker_.Fore(), walker_.Up()}; }

  // ---------------------------------------------------------------------------------------------- what happens
  void Step(const Wish& w, double dt) override {
    clock_ += dt;
    if (tide_ >= 0) {
      tide_ += dt;
      water_ = kEbb + (kFlood - kEbb) * Ease(tide_ / kTideFor);
    }
    Loose();
    const P2 here{walker_.at.x, walker_.at.z};
    const double land = L.InShaft(here.x, here.z) ? 10 : L.Fine(here.x, here.z), deep = water_ - land;
    const bool onLand = walker_.standing && std::fabs(walker_.at.y - land) < .08;
    if (!adrift_ && deep > kWade && (onLand || walker_.at.y < water_ - kWade)) { adrift_ = true; way_.clear(); Sound("Splash", walker_.at, true, .7f, 1); }
    if (adrift_) Carried(w, dt);
    else {
      walker_.slow = !onLand ? 1 : deep > .08 ? .62 : land < -1.8 ? .74 : .92;
      walker_.Step(ground_, w, dt);
      if (walker_.stepped || (walker_.landed && walker_.landing > 1.5)) Trod(onLand, deep, w.run);
    }
    Around();
    Details();
    Look();
    Follower();
    if (tide_ > 8 && std::fmod(clock_, 11.0) < dt) { // iron that has not moved for a long time
      double best = 60;
      V3 at;
      for (int i = 0; i < Movers(); ++i) { const Moved m = MoverAt(i); if (m.piece < 0) continue; const double d = std::hypot(m.at.x - Eye().x, m.at.z - Eye().z); if (d < best) { best = d; at = m.at; } }
      if (best < 60) Sound("HullCreak", at, false, .55f, .85f + .3f * static_cast<float>(Hash(static_cast<uint32_t>(clock_), 1, 961) / 4294967296.0));
    }
    const P2 q = To(L.out.at, {walker_.at.x, walker_.at.z}), e = Dir(L.out.turn);
    if (plan::Dot(q, e) > .6 + kDownSteps * kDownRun + 5.6 && std::fabs(plan::Cross(e, q)) < kDownHalf && walker_.at.y < -1) out_ = true;
  }
  bool WayOutOpen() const override { return tide_ >= 0; }
  bool PastWayOut() const override { return out_; }
  int Deed() const override { for (size_t k = 0; k < seen_.size(); ++k) if (seen_[k] > 1) return static_cast<int>(L.ships[k].look % mesh::kHulls); return 0; }
  void Hear(std::vector<Loop>& out) const override {
    out.clear();
    const P2 here{walker_.at.x, walker_.at.z};
    const V3 off = Beside(L.out.at);
    const V3 metro{L.out.at.x + off.x + 5 * std::cos(L.out.turn), -2.2, L.out.at.z + off.z + 5 * std::sin(L.out.turn)};
    const double to = drift::Length(metro - Eye()), under = walker_.at.y < -1 && L.InShaft(here.x, here.z, 12) ? 1 : 0;
    out.push_back({"SeaLoop", {}, true, static_cast<float>(.40 * (1 - .8 * under)), 1});
    out.push_back({"WindLoop", {}, true, static_cast<float>((walker_.at.y > 1 ? .34 : .20) * (1 - .9 * under)), .9f});
    // water: how near is a channel that has some
    double near = 40;
    if (tide_ >= 0) for (double r : {2.0, 6.0, 12.0, 20.0, 30.0}) for (int k = 0; k < 8 && near > r; ++k) if (L.High(here.x + r * std::cos(k * kPi / 4), here.z + r * std::sin(k * kPi / 4)) < water_ - .3) near = r;
    const double rush = tide_ < 0 ? 0 : tide_ < kTideFor ? .25 + .75 * Ease(tide_ / 12) : .35;
    out.push_back({"TideLoop", {}, true, static_cast<float>(rush * .8 / (1 + near * .09) * (1 - .8 * under)), 1});
    out.push_back({"UnderLoop", metro, false, to > 55 ? 0.f : static_cast<float>(.95 / (1 + to * .10)), 1});
  }
  std::string Doing() const override {
    return "flats " + std::to_string(L.islands) + ", water " + std::to_string(water_) + (adrift_ ? ", carried" : "") + ", prints " + std::to_string(own_.Count()) + "+" + std::to_string(other_.Count());
  }

  void Save(std::vector<double>& to) const override {
    to = {1, walker_.at.x, walker_.at.y, walker_.at.z, walker_.yaw, walker_.lift, tide_, static_cast<double>(seen_.size())};
    for (uint8_t s : seen_) to.push_back(s);
    for (const Line* l : {&own_, &other_}) {
      const int from = std::max(l->First(), l->Count() - 4 * kBatch);
      to.push_back(l->Count() - from);
      for (int k = from; k < l->Count(); ++k) { const sea::Print& p = l->At(k); to.insert(to.end(), {p.at.x, p.at.z, p.turn, p.left ? 1.0 : 0.0}); }
    }
  }
  bool Load(const std::vector<double>& v) override {
    if (v.size() < 10 || v[0] != 1 || v[7] != static_cast<double>(L.ships.size())) return false;
    for (double x : v) if (!std::isfinite(x)) return false;
    size_t at = 8 + L.ships.size();
    size_t counts[2], starts[2];
    for (int k = 0; k < 2; ++k) {
      if (at >= v.size() || v[at] < 0 || v[at] > 4 * kBatch) return false;
      counts[k] = static_cast<size_t>(v[at]);
      starts[k] = at + 1;
      at += 1 + 4 * counts[k];
    }
    if (at != v.size() || std::fabs(v[1]) > 1e4 || std::fabs(v[3]) > 1e4) return false;
    Restart();
    tide_ = v[6];
    water_ = tide_ < 0 ? kEbb : kEbb + (kFlood - kEbb) * Ease(tide_ / kTideFor);
    for (size_t k = 0; k < seen_.size(); ++k) seen_[k] = v[8 + k] > 1.5 ? 2 : v[8 + k] > .5;
    for (int k = 0; k < 2; ++k)
      for (size_t i = 0; i < counts[k]; ++i) {
        const double* q = &v[starts[k] + 4 * i];
        (k ? other_ : own_).Add(PrintAt({q[0], q[1]}, q[2], q[3] > .5, k == 1));
      }
    next_ = own_.Count();
    Stand({v[1], v[2], v[3]}, v[4], v[5]);
    if (ground_.Under(walker_.at.x, walker_.at.z, .1, v[2] + .3, nullptr, .8) < -1e8) { const P2 q{Level::WallX(L.startZ), L.startZ}; Stand({q.x + .55, kWallTop, q.z}, -kPi / 2, 0); }
    return true;
  }
  void Pace(double walk, double run, double careful) override { walker_.walkSpeed = walk; walker_.runSpeed = run; walker_.carefulSpeed = careful; }

  const Level& Map() const { return L; }

private:
  Level L;
  mesh::Daylight day_;
  foot::Ground ground_;
  foot::Walker walker_;
  P2 laps_;                       // how often round, either way
  double tide_ = -1, water_ = kEbb, clock_ = 0;
  std::vector<uint8_t> seen_ /* by ship; 2: the one at which the water turned */, good_;
  std::vector<int> barges_, floats_;
  std::array<int, kChunks> detail_{};
  std::array<bool, kChunks> wet_{}, printed_{};
  Line own_, other_;
  int next_ = 0;                  // the first of one's own prints that has none beside it
  bool out_ = false, adrift_ = false;
  std::vector<P2> way_;           // to the bank
  double asked_ = 0;
  P2 printed_at_;

  void Sound(const char* name, V3 at, bool here, float volume, float pitch) { cues.push_back({name, at, here, volume, pitch}); }
  static P2 CornerOf(int c) { return {(c % mesh::kSeaAcross) * mesh::kSeaChunk, (c / mesh::kSeaAcross) * mesh::kSeaChunk}; }
  V3 Eye() const { const V3 e = walker_.Eye(); return {e.x + laps_.x * kSize, e.y, e.z + laps_.z * kSize}; }
  /** How far to shift what is built at `q` in the map, so that it is where it is nearest. */
  V3 Beside(P2 q) const {
    const V3 e = Eye();
    return {kSize * std::floor((e.x - q.x) / kSize + .5), 0, kSize * std::floor((e.z - q.z) / kSize + .5)};
  }
  V3 Nearest(int c, double* gap) const {
    const P2 o = CornerOf(c);
    const double half = mesh::kSeaChunk / 2;
    const V3 off = Beside(o + P2{half, half}), e = Eye();
    *gap = std::hypot(std::max(0.0, std::fabs(o.x + half + off.x - e.x) - half), std::max(0.0, std::fabs(o.z + half + off.z - e.z) - half));
    return off;
  }
  void Around() {
    const P2 q = In({walker_.at.x, walker_.at.z});
    const V3 by{q.x - walker_.at.x, 0, q.z - walker_.at.z};
    if (by.x == 0 && by.z == 0) return;
    laps_ = laps_ - P2{std::floor(by.x / kSize + .5), std::floor(by.z / kSize + .5)};
    walker_.Shift(by);
  }
  void Details() {
    for (int c = 0; c < kChunks; ++c) {
      double d;
      Nearest(c, &d);
      int& at = detail_[static_cast<size_t>(c)];
      const double slack = 4;
      const int fine = d < 15 ? 0 : d < 72 ? 1 : 2, coarse = d < 15 + slack ? 0 : d < 72 + slack ? 1 : 2;
      if (at > coarse || at < fine) at = at > coarse ? coarse : fine;
    }
  }
  double Lie(int i) const { return i < static_cast<int>(barges_.size()) ? L.crossings[static_cast<size_t>(barges_[static_cast<size_t>(i)])].lie : L.ships[static_cast<size_t>(floats_[static_cast<size_t>(i) - barges_.size()])].lie; }
  double Draws(int i) const { return i < static_cast<int>(barges_.size()) ? kHullDraws : .9; }
  double Afloat(int i) const { return Ease((water_ - Draws(i) - Lie(i)) / .35 + .3); }
  double Under(int i) const { return Lies(Lie(i), water_, Draws(i)) + .012 * Afloat(i) * std::sin(clock_ * .9 + i * 2.1); }
  /** What floats, near enough to touch, where it is now. */
  void Loose() {
    ground_.loose.clear();
    ground_.looseTag.clear();
    const P2 here{walker_.at.x, walker_.at.z};
    std::vector<Upright> put;
    for (int i = 0; i < Movers(); ++i) {
      const bool barge = i < static_cast<int>(barges_.size());
      put.clear();
      P2 at;
      if (barge) {
        const Crossing& c = L.crossings[static_cast<size_t>(barges_[static_cast<size_t>(i)])];
        at = c.at;
        if (Apart(at, here) > 20) continue;
        BargeSolids(c, Under(i), put);
      } else {
        const Ship& s = L.ships[static_cast<size_t>(floats_[static_cast<size_t>(i) - barges_.size()])];
        at = s.at;
        if (Apart(at, here) > 20) continue;
        ShipSolids(s, Under(i), put);
      }
      const P2 off = here + To(here, at) - at;
      for (Upright& u : put) { u.x += off.x; u.z += off.z; ground_.loose.push_back(u); ground_.looseTag.push_back((barge ? kTagBarge : kTagShip) + i); }
    }
  }
  sea::Print PrintAt(P2 q, double turn, bool left, bool strange) const {
    sea::Print p;
    p.at = q;
    p.turn = turn;
    p.left = left;
    p.y = L.Fine(q.x, q.z);
    p.heel = strange ? .9f : .8f;
    p.toe = strange ? .8f : .75f;
    p.size = strange ? .94f : 1.f;
    return p;
  }
  void Trod(bool onLand, double deep, bool run) {
    const float loud = run ? 1.25f : 1, odd = static_cast<float>(walker_.steps % 5);
    if (onLand && deep > .08) { Sound("Splash", walker_.at, true, .30f * loud, 1.1f + .04f * odd); return; }
    if (!onLand) {
      const bool planks = walker_.on >= kTagBarge || std::fabs(walker_.at.y - kDeck) < .03;
      Sound(walker_.on >= kTagBarge ? "HullStep" : planks ? "PlankStep" : "StairStep", walker_.at, true, .45f * loud, .94f + .03f * odd);
      return;
    }
    Sound(walker_.steps % 2 ? "MudStepA" : "MudStepB", walker_.at, true, .5f * loud, .92f + .035f * odd);
    const bool left = walker_.steps % 2 != 0;
    const P2 v{walker_.vel.x, walker_.vel.z};
    const double fast = plan::Length(v);
    if (fast < .2) return;
    const P2 f{-std::sin(walker_.yaw), -std::cos(walker_.yaw)}, side = plan::Left(f) * (left ? -.10 : .10); // Left() is to one's right here: x runs right, z towards one
    sea::Print p = PrintAt(In(P2{walker_.at.x, walker_.at.z} + side), walker_.yaw + (left ? .10 : -.10), left, false);
    if (run) p.toe = 1.3f;
    own_.Add(p);
  }
  /** Which ships one has been at, and whether that is enough for the sea. */
  void Look() {
    if (tide_ >= 0) return;
    const P2 here{walker_.at.x, walker_.at.z};
    size_t others = 0;
    bool right = false;
    size_t last = L.ships.size();
    for (size_t k = 0; k < L.ships.size(); ++k) {
      if (L.ships[k].floats) continue;
      if (!seen_[k] && Apart(L.ships[k].at, here) < kNearShip) { seen_[k] = 1; last = k; }
      if (!seen_[k]) continue;
      if (static_cast<int>(k) == L.trails[0].ship) right = true; else ++others;
    }
    if (!right && others < kShipsEnough) return;
    tide_ = 0;
    if (last < seen_.size()) seen_[last] = 2;
    const V3 e = Eye();
    Sound("HornFar", {e.x + 120, 20, e.z - 90}, true, .85f, 1);
  }
  /** Beside one's own prints, once one has gone on and does not look, there are others. */
  void Follower() {
    next_ = std::max(next_, own_.First());
    if (clock_ < 45) { next_ = std::max(next_, own_.Count() - 20); return; }
    for (int many = 0; many < 3 && next_ < own_.Count() - 17; ++many) {
      const sea::Print& p = own_.At(next_);
      const P2 here{walker_.at.x, walker_.at.z}, d = To(here, p.at);
      const double far = plan::Length(d);
      if (far < 9) return;
      const V3 f = walker_.Fore();
      if (far < 70 && (d.x * f.x + d.z * f.z) / far > .05) return; // it might be seen to happen
      const P2 toes{-std::sin(p.turn), -std::cos(p.turn)}, side = plan::Left(toes) * -1.05;
      const double odd = Hash(static_cast<uint32_t>(next_), L.seed, 962) / 4294967296.0;
      const P2 q = In(p.at + side + toes * (.3 * odd - .1));
      const P2 g = L.Rise(q.x, q.z);
      if (std::hypot(g.x, g.z) < .3 && !L.InShaft(q.x, q.z, 2) && L.High(q.x, q.z) > water_ + .03) other_.Add(PrintAt(q, p.turn + .14 * (odd - .5), p.left, true));
      ++next_;
    }
  }
  /** Deep water takes one along, to the nearest place where one can stand and from where one can walk on. */
  void Carried(const Wish& w, double dt) {
    walker_.yaw += w.turn;
    walker_.lift = std::max(-1.4, std::min(1.4, walker_.lift + w.lift));
    const auto stands = [&](P2 q) { const size_t c = WalkMap::Cell(q); return good_[c] && L.High(q.x, q.z) > water_ - .22; };
    P2 here{walker_.at.x, walker_.at.z};
    asked_ -= dt;
    if (way_.empty() || asked_ <= 0) { // the way there, through water
      asked_ = 3;
      way_.clear();
      std::vector<uint32_t> all{static_cast<uint32_t>(WalkMap::Cell(here))};
      std::vector<int32_t> from(WalkMap::kCells, -1);
      from[all[0]] = static_cast<int32_t>(all[0]);
      for (size_t k = 0; k < all.size(); ++k) {
        const P2 m = WalkMap::Middle(all[k]);
        if (k && stands(m)) { for (int32_t c = static_cast<int32_t>(all[k]); from[static_cast<size_t>(c)] != c; c = from[static_cast<size_t>(c)]) way_.push_back(WalkMap::Middle(static_cast<size_t>(c))); break; }
        for (const P2& d : {P2{1, 0}, P2{-1, 0}, P2{0, 1}, P2{0, -1}}) {
          const P2 q = In(m + d);
          const uint32_t c = static_cast<uint32_t>(WalkMap::Cell(q));
          if (from[c] >= 0 || (!stands(q) && L.High(q.x, q.z) > water_ - .3)) continue;
          from[c] = static_cast<int32_t>(all[k]);
          all.push_back(c);
        }
      }
      std::reverse(way_.begin(), way_.end());
    }
    while (way_.size() > 1 && plan::Length(To(here, way_[0])) < .7) way_.erase(way_.begin());
    P2 go{};
    if (!way_.empty()) { const P2 d = To(here, way_[0]); go = plan::Unit(d) * std::min(1.5, plan::Length(d) * 4); }
    const V3 f = walker_.Flat();
    go = go + P2{f.x, f.z} * (.35 * w.ahead) + P2{-f.z, f.x} * (.35 * w.side);
    const double grip = std::min(1.0, dt * 2.5);
    walker_.vel.x += (go.x - walker_.vel.x) * grip;
    walker_.vel.z += (go.z - walker_.vel.z) * grip;
    P2 to = here + P2{walker_.vel.x, walker_.vel.z} * dt;
    if (L.High(to.x, to.z) > water_ + .05) { to = here; walker_.vel.x *= .5; walker_.vel.z *= .5; } // against the bank
    const double bed = L.Fine(to.x, to.z), y = std::max(bed, water_ - kChin + .03 * std::sin(clock_ * 1.7));
    walker_.at = {to.x, walker_.at.y + (y - walker_.at.y) * std::min(1.0, dt * 3), to.z};
    walker_.vel.y = 0;
    here = to;
    if (water_ - bed < .24 || (stands(here) && water_ - bed < kWade)) {
      const V3 at{here.x, bed, here.z};
      const double yaw = walker_.yaw, lift = walker_.lift;
      walker_.Put(at, yaw);
      walker_.lift = lift;
      adrift_ = false;
      Sound("Splash", at, true, .4f, .9f);
    }
  }
};

} // namespace

std::unique_ptr<Stage> MakeSea() { return std::unique_ptr<Stage>(new SeaStage()); }

} // namespace stage
} // namespace yr
