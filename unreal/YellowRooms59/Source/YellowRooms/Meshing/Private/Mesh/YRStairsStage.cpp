// Level 8 as it is played: who walks where, what a can does that is let go, and what happens when one is caught.
#include "Mesh/YRStairsMesh.h"

#include "YRPlantRoom.h"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace yr {
namespace stage {

using namespace stairs;
using plan::P2;

namespace {

constexpr double kReach = 1.9;       // m, for taking and putting down
constexpr double kFastest = 14.5;    // m/s: the air holds a falling can back
constexpr double kRestHigh = .095;   // the middle of a can above what it stands on
constexpr int kRounds = 7;           // so often it comes by before it strikes a landing and lies there
constexpr double kDark = 1.5;        // s without light when the ring breaks
constexpr int kTagLand = 1, kTagWall = 100; // + storey: beside the lowest landings of the well where a can is caught

int Floor(double y) { return static_cast<int>(std::floor((y + .12) / kHigh)); }

struct Can {
  V3 at;             // its middle; up and down it is there once every period
  double speed = 0, turn = 0, roll = 0, spin = 0;
  int well = -1;     // it is falling down this one
  double fallen = 0;
  P2 off;            // in the gap
  bool caught = false;
};

class Stairs final : public Stage {
public:
  bool Build(uint32_t seed) override {
    if (!stairs::Build(L, seed, each)) return false;
    // what one walks on and into
    std::vector<std::vector<Upright>> all(static_cast<size_t>(kStoreys));
    std::vector<Upright> walls(static_cast<size_t>(kStoreys));
    each(kStoreys, [&](int s) {
      std::vector<Upright>& out = all[static_cast<size_t>(s)];
      const plan::Plan& m = L.storeys[static_cast<size_t>(s)].map;
      mesh::ChunkBuild c;
      for (const plan::Side& w : m.sides) if (m.shapes[static_cast<size_t>(w.shape)].kind != Landing) mesh::parts::WallSolid(c, m, w, 0);
      for (const plan::Prop& o : m.props) mesh::parts::PlantThing(c, o);
      out = c.solid;
      for (const plan::Shape& o : m.shapes) {
        if (o.solid || o.kind == Landing || o.p.size() < 4) continue;
        const P2 a = o.p[0], b = o.p[1], d = o.p[3], mid = (b + d) * .5;
        out.push_back({mid.x, mid.z, std::atan2(b.z - a.z, b.x - a.x), plan::Length(b - a) / 2, plan::Length(d - a) / 2, -.2, 0});
      }
      for (const Well& w : L.wells) {
        std::vector<Upright> q = WellSolids(w, s);
        if (&w == &L.wells[L.right]) { walls[static_cast<size_t>(s)] = q[1]; q.erase(q.begin() + 1); }
        out.insert(out.end(), q.begin(), q.end());
      }
      for (Upright& u : out) { u.y0 += s * kHigh; u.y1 += s * kHigh; }
    });
    ground_.Clear();
    for (const auto& a : all) ground_.Add(a);
    for (int k = 0; k < kStoreys; ++k) { Upright u = walls[static_cast<size_t>(k)]; u.y0 += k * kHigh; u.y1 += k * kHigh; ground_.Add(u, kTagWall + k); }
    ground_.period = kPeriod;
    ground_.Finish();
    field_ = glow::Field();
    mesh::StairsLight(L, field_);
    Restart();
    return true;
  }
  void Restart() override {
    broken_ = false;
    bottom_ = 0;
    held_ = -1;
    dark_ = 0;
    clock_ = 0;
    out_ = false;
    cans_.clear();
    for (const CanAt& c : L.cans) { Can o; o.at = {c.at.x, c.storey * kHigh + kRestHigh, c.at.z}; o.turn = c.look * .37; cans_.push_back(o); }
    Limits();
    const Well& w = L.wells[L.startWell];
    const P2 q = w.At(-.95, -kHalfV + .42);
    const P2 look = w.V() + w.U() * .42; // over the rail, up and down the well
    walker_.Put({q.x, L.startStorey * kHigh, q.z}, std::atan2(-look.x, -look.z));
    walker_.lift = -.14;
    cues.clear();
    say.clear();
  }
  void Stand(V3 soles, double yaw, double lift) override { walker_.Put(soles, yaw); walker_.lift = lift; }
  uint64_t Print() const override { return PrintOf(L); }

  // ---------------------------------------------------------------------------------------------- what is seen
  int Parts() const override { return kStoreys * L.chunks + kWells * kStoreys; }
  void Wanted(std::vector<Want>& out) const override {
    const V3 e = walker_.Eye();
    const int n = Floor(walker_.at.y);
    const P2 q{e.x, e.z};
    double near = 1e9; // to the nearest well: from there one sees into other storeys
    for (const Well& w : L.wells) {
      const P2 o = w.Of(q);
      const double d = std::hypot(std::max(0.0, std::fabs(o.x) - kHalfU), std::max(0.0, std::fabs(o.z) - kHalfV));
      near = std::min(near, d);
      if (d > 26) continue;
      const int far = d < .3 ? 15 : d < 5 ? 2 : 1, well = static_cast<int>(&w - L.wells);
      for (int s = n - far; s <= n + far; ++s) {
        if (!There(s)) continue;
        Want o1;
        o1.part = kStoreys * L.chunks + well * kStoreys + Mod(s);
        o1.copy = s;
        o1.shift = {0, (s - Mod(s)) * kHigh, 0};
        o1.gap = d + std::fabs(s * kHigh + 1.2 - e.y) * (s == n ? .1 : 1);
        out.push_back(o1);
      }
    }
    for (int s = n - 1; s <= n + 1; ++s) {
      if (!There(s) || (s != n && near > 3)) continue;
      const plan::Plan& m = L.storeys[static_cast<size_t>(Mod(s))].map;
      for (int k = 0; k < L.chunks; ++k) {
        const plan::Chunk& c = m.chunks[static_cast<size_t>(k)];
        if (c.Empty()) continue;
        const double d = std::hypot(std::max(0.0, std::max(c.x0 - e.x, e.x - c.x1)), std::max(0.0, std::max(c.z0 - e.z, e.z - c.z1)));
        if (d > (s == n ? 52 : 12)) continue;
        out.push_back({Mod(s) * L.chunks + k, s, {0, (s - Mod(s)) * kHigh, 0}, d + (s == n ? 0 : 6)});
      }
    }
  }
  int LookOf(const Want& w) const override {
    const int first = kStoreys * L.chunks;
    if (!broken_ || w.part < first) return 0;
    const int well = (w.part - first) / kStoreys;
    if (w.copy == bottom_) return mesh::kWellFloor | (well == L.right ? mesh::kWellOut : 0);
    return w.copy == bottom_ + kStoreys - 1 ? mesh::kWellTop : 0;
  }
  mesh::Piece Part(int part, int look) const override {
    const int first = kStoreys * L.chunks;
    mesh::Shining how;
    how.lens = kLens;
    how.more = {1.3, 1.4, 1.3}; // nowhere is it quite black
    if (part < first) {
      const int s = part / L.chunks;
      mesh::Piece p = std::move(mesh::BuildStairsChunk(L, s, part % L.chunks).main);
      mesh::Shine(p, field_, how, {0, -s * kHigh, 0});
      Lift(p, s * kHigh);
      return p;
    }
    const int well = (part - first) / kStoreys, s = (part - first) % kStoreys;
    mesh::Piece p = mesh::BuildWellStorey(L, well, s, look);
    how.longest = 1.8;
    if (look & mesh::kWellOut) {
      glow::Field f;
      mesh::StairsOutLight(L, s, f);
      mesh::Shine(p, f, how);
    } else mesh::Shine(p, field_, how, {0, -s * kHigh, 0});
    Lift(p, s * kHigh);
    return p;
  }
  // three of each can: falling, it is seen at every turn of the ring that is not too far away
  int Movers() const override { return static_cast<int>(cans_.size()) * 3; }
  Moved MoverAt(int i) const override {
    Moved m;
    const int k = i / 3, turn = i % 3 - 1;
    const Can& c = cans_[static_cast<size_t>(k)];
    if (k == held_) {
      if (turn) return m;
      const V3 f = walker_.Fore(), u = walker_.Up(), r = drift::Unit(drift::Cross(f, u));
      m.piece = k;
      m.at = walker_.Eye() + f * .52 + r * .24 - u * .27;
      m.x = r; m.y = drift::Unit(u + f * .15); m.z = drift::Cross(m.x, m.y);
      return m;
    }
    double y = c.at.y;
    if (!broken_) y += kPeriod * (std::round((walker_.at.y - y) / kPeriod) + turn);
    else if (turn) return m;
    const double far = std::hypot(c.at.x - walker_.at.x, c.at.z - walker_.at.z);
    if (far > 45 || std::fabs(y - walker_.at.y) > (c.well >= 0 || far < 5 ? 60 : 5)) return m;
    m.piece = k;
    m.at = {c.at.x, y, c.at.z};
    const double cs = std::cos(c.turn), sn = std::sin(c.turn), cr = std::cos(c.roll), sr = std::sin(c.roll);
    m.x = {cs, 0, sn};
    m.y = {-sn * sr, cr, cs * sr};
    m.z = drift::Cross(m.x, m.y);
    return m;
  }
  int Pieces() const override { return static_cast<int>(cans_.size()); }
  mesh::Piece PieceOf(int k) const override {
    mesh::Piece p = mesh::BuildCan(L.cans[static_cast<size_t>(k)].look);
    mesh::ShineEvenly(p, {12, 12.5, 11.5}, kLens);
    return p;
  }
  Air AirNow() const override {
    Air a;
    a.mist = {.30, .33, .30};
    a.per = .024;
    a.clear = 7;
    if (dark_ > 0) { // one breath of darkness, never a flicker
      const double t = 1 - dark_ / kDark;
      a.light = t < .12 ? 1 - t / .12 : t < .62 ? 0 : (t - .62) / .38;
    }
    return a;
  }
  View ViewNow() const override { return {walker_.Eye(), walker_.Fore(), walker_.Up()}; }

  // ---------------------------------------------------------------------------------------------- what happens
  void Step(const Wish& w, double dt) override {
    clock_ += dt;
    if (dark_ > 0) dark_ = std::max(0.0, dark_ - dt);
    walker_.Step(ground_, w, dt);
    if (walker_.stepped) Sound("StairStep", walker_.at, true, .42f + .25f * (w.run ? 1.f : 0.f), .94f + .03f * static_cast<float>(walker_.steps % 5));
    if (walker_.landed && walker_.landing > 1.5) Sound("StairStep", walker_.at, true, .8f, .8f);
    for (size_t k = 0; k < cans_.size(); ++k) if (cans_[k].well >= 0) Fall(static_cast<int>(k), dt);
    if (broken_) {
      const Well& o = L.wells[L.right];
      const P2 q = o.Of({walker_.at.x, walker_.at.z});
      if (Floor(walker_.at.y) == bottom_ && q.x > kHalfU + 6.1) out_ = true;
    }
  }
  std::string Hint() const override {
    if (held_ >= 0) return AimGap(nullptr, nullptr) ? "let go of the can" : PutWhere(nullptr) ? "put the can down" : "";
    return Seen() >= 0 ? "take the can" : "";
  }
  void Use() override {
    if (held_ < 0) {
      const int k = Seen();
      if (k < 0) return;
      held_ = k;
      cans_[static_cast<size_t>(k)].caught = false;
      Sound("CanTake", walker_.Eye(), true, .6f, 1);
      return;
    }
    Can& c = cans_[static_cast<size_t>(held_)];
    int well = 0;
    P2 off;
    if (AimGap(&well, &off)) {
      const Well& o = L.wells[well];
      const P2 q = o.At(off.x, off.z);
      c.at = {q.x, walker_.at.y + kRail + .16, q.z};
      c.well = well;
      c.off = off;
      c.speed = 0;
      c.fallen = 0;
      c.spin = 1.5 + 2.5 * parts01(static_cast<double>(held_), off.x);
      c.turn = walker_.yaw;
      c.roll = 0;
      held_ = -1;
      Sound("CanLetGo", walker_.Eye(), true, .35f, 1);
      return;
    }
    V3 at;
    if (!PutWhere(&at)) return;
    c.at = {at.x, at.y + kRestHigh, at.z};
    c.turn = walker_.yaw;
    c.roll = 0;
    held_ = -1;
    Sound("CanDown", c.at, false, .6f, 1);
  }
  bool WayOutOpen() const override { return broken_; }
  bool PastWayOut() const override { return out_; }
  int Deed() const override { for (size_t k = 0; k < cans_.size(); ++k) if (cans_[k].caught) return static_cast<int>(L.cans[k].look % mesh::kCanLooks); return 0; }
  void Hear(std::vector<Loop>& out) const override {
    out.clear();
    double near = 1e9;
    for (const Well& w : L.wells) near = std::min(near, plan::Length(w.at - P2{walker_.at.x, walker_.at.z}));
    const double in = std::max(0.0, std::min(1.0, (9 - near) / 6));
    const float up = static_cast<float>(1 - (dark_ > 0 ? .8 : 0));
    out.push_back({"StairLoop", {}, true, static_cast<float>(.12 + .5 * in) * up, 1});
    out.push_back({"HumLoop", {}, true, static_cast<float>(.34 - .22 * in) * up, .92f});
    // a falling can is heard coming: air, louder as it passes
    double best = 1e9;
    V3 at;
    float rate = 1;
    for (const Can& c : cans_) {
      if (c.well < 0) continue;
      const double y = Closest(c.at.y);
      const double d = std::hypot(std::hypot(c.at.x - walker_.at.x, c.at.z - walker_.at.z), y - walker_.at.y);
      if (d < best) { best = d; at = {c.at.x, y, c.at.z}; rate = static_cast<float>(.7 + .4 * c.speed / kFastest * (y > walker_.at.y ? 1.12 : .94)); }
    }
    out.push_back({"CanFallLoop", at, false, best > 60 ? 0.f : static_cast<float>(std::min(1.0, .15 + 6 / (best + 4))), rate});
    if (broken_) {
      const Well& o = L.wells[L.right];
      const P2 q = o.At(kHalfU + 7, -(kHalfV + kGapV) / 2);
      const V3 sea{q.x, bottom_ * kHigh + 1.2, q.z};
      const double d = drift::Length(sea - walker_.at);
      out.push_back({"WindLoop", sea, false, d > 45 ? 0.f : static_cast<float>(.9 / (1 + d * .12)), 1});
    }
  }
  std::string Doing() const override {
    return "storey " + std::to_string(Floor(walker_.at.y)) + (broken_ ? " of " + std::to_string(bottom_) + ".." + std::to_string(bottom_ + kStoreys - 1) : " (ring)") + (held_ >= 0 ? ", with can " + std::to_string(held_) : "");
  }

  void Save(std::vector<double>& to) const override {
    to = {1, walker_.at.x, walker_.at.y, walker_.at.z, walker_.yaw, walker_.lift, static_cast<double>(broken_), static_cast<double>(bottom_), static_cast<double>(held_)};
    for (const Can& c : cans_) { // one that is falling is found on a landing
      V3 at = c.at;
      double roll = c.roll;
      if (c.well >= 0) { at = Beside(c); roll = 0; }
      to.insert(to.end(), {at.x, at.y, at.z, c.turn, roll, static_cast<double>(c.caught)});
    }
  }
  bool Load(const std::vector<double>& v) override {
    if (v.size() != 9 + 6 * L.cans.size() || v[0] != 1) return false;
    for (double x : v) if (!std::isfinite(x)) return false;
    const int bottom = static_cast<int>(v[7]), held = static_cast<int>(v[8]);
    if (held < -1 || held >= static_cast<int>(L.cans.size())) return false;
    Restart();
    broken_ = v[6] > .5;
    bottom_ = bottom;
    Limits();
    walker_.Put({v[1], v[2], v[3]}, v[4]);
    walker_.lift = v[5];
    held_ = held;
    for (size_t k = 0; k < cans_.size(); ++k) { const double* c = &v[9 + 6 * k]; cans_[k].at = {c[0], c[1], c[2]}; cans_[k].turn = c[3]; cans_[k].roll = c[4]; cans_[k].caught = c[5] > .5; }
    // nowhere to stand: back to the start
    if (ground_.Under(v[1], v[3], .1, v[2] + .3, nullptr, .8) < -1e8) { const std::vector<Can> keep = cans_; const bool b = broken_; if (!b) { Restart(); cans_ = keep; } }
    return true;
  }
  void Pace(double walk, double run, double careful) override { walker_.walkSpeed = walk; walker_.runSpeed = run; walker_.carefulSpeed = careful; }

  // for the tests
  const Level& Map() const { return L; }

private:
  static constexpr double kLens = 90;
  Level L;
  foot::Ground ground_;
  glow::Field field_;
  foot::Walker walker_;
  std::vector<Can> cans_;
  int held_ = -1, bottom_ = 0;
  bool broken_ = false, out_ = false;
  double dark_ = 0, clock_ = 0;

  static double parts01(double a, double b) { return mesh::parts::Hash01(a, b, 840); }
  bool There(int s) const { return !broken_ || (s >= bottom_ && s < bottom_ + kStoreys); }
  double Closest(double y) const { return broken_ ? y : y + kPeriod * std::round((walker_.at.y - y) / kPeriod); }
  void Sound(const char* name, V3 at, bool here, float volume, float pitch) { cues.push_back({name, at, here, volume, pitch}); }
  static void Lift(mesh::Piece& p, double up) {
    for (mesh::Buffer& b : p.surf) for (size_t k = 0; k < b.Verts(); ++k) b.pos[k * 3 + 1] += static_cast<float>(up);
  }

  /** What is there of the building: all of it in a ring, or twenty storeys with a floor, a roof and a door. */
  void Limits() {
    ground_.loose.clear();
    ground_.looseTag.clear();
    ground_.low = -1e18;
    ground_.high = 1e18;
    ground_.gone = -1000;
    if (!broken_) return;
    const double foot = bottom_ * kHigh, top = (bottom_ + kStoreys) * kHigh;
    ground_.low = foot - .21;
    ground_.high = top - .19;
    const auto put = [&](const Upright& u) { ground_.loose.push_back(u); ground_.looseTag.push_back(kTagLand); };
    for (int k = 0; k < kWells; ++k) {
      const Well& w = L.wells[k];
      put({w.at.x, w.at.z, w.turn, kHalfU, kHalfV, foot - .2, foot});
      put({w.at.x, w.at.z, w.turn, kHalfU, kHalfV, top - .3, top});
    }
    ground_.gone = kTagWall + Mod(bottom_); // the whole wall; what is left of it beside the door is put here
    const Well& w = L.wells[L.right];
    const double m = -(kHalfV + kGapV) / 2, u0 = kHalfU, u1 = kHalfU + 7.2;
    const auto box = [&](double a0, double b0, double a1, double b1, double y0, double y1) { const P2 q = w.At((a0 + a1) / 2, (b0 + b1) / 2); put({q.x, q.z, w.turn, (a1 - a0) / 2, (b1 - b0) / 2, foot + y0, foot + y1}); };
    box(u0, m - .5, u1, m + .5, -.2, 0);
    box(u0, m + .5, u1, m + .7, 0, 2.3);
    box(u0, m - .7, u1, m - .5, 0, 2.3);
    box(u1, m - .5, u1 + .2, m + .5, 0, 2.3);
    box(u0, m - .5, u1, m + .5, 2.1, 2.3);
    box(u0, m + .5, u0 + .3, kHalfV + .3, 0, kHigh);
    box(u0, -kHalfV - .3, u0 + .3, m - .5, 0, kHigh);
    box(u0, m - .5, u0 + .3, m + .5, 2.1, kHigh);
  }

  // ---- cans
  /** The can that is looked at, or -1. */
  int Seen() const {
    const V3 e = walker_.Eye(), f = walker_.Fore();
    int best = -1;
    double most = .93;
    for (size_t k = 0; k < cans_.size(); ++k) {
      const Can& c = cans_[k];
      if (c.well >= 0 || static_cast<int>(k) == held_) continue;
      const V3 d = V3{c.at.x, Closest(c.at.y), c.at.z} - e;
      const double l = drift::Length(d);
      if (l > kReach + (c.caught ? .3 : 0)) continue;
      const double q = drift::Dot(d, f) / l;
      if (q > most && ground_.Ray(e, d * (1 / l), l - .12) > l - .14) { most = q; best = static_cast<int>(k); }
    }
    return best;
  }
  /** Is it over the gap of a well that one looks, near enough to hold something out over it? */
  bool AimGap(int* well, P2* off) const {
    const V3 e = walker_.Eye(), f = walker_.Fore();
    if (f.y > -.12) return false;
    for (int k = 0; k < kWells; ++k) {
      const Well& w = L.wells[k];
      const P2 o = w.Of({e.x, e.z});
      if (std::fabs(o.x) > kHalfU || std::fabs(o.z) > kHalfV) continue;
      // where the look goes through the height of the rail, no further than an arm
      const double t = (e.y - walker_.at.y - kRail - .1) / -f.y;
      const P2 q = w.Of({e.x + f.x * t, e.z + f.z * t});
      P2 d = q - o;
      const double l = plan::Length(d);
      if (l > 1.05) d = d * (1.05 / l);
      P2 at = o + d;
      constexpr double in = .13; // the can clears the rails
      if (std::fabs(at.x) > kGapU + .22 || std::fabs(at.z) > kGapV + .22) return false;
      at = {std::max(-kGapU + in, std::min(kGapU - in, at.x)), std::max(-kGapV + in, std::min(kGapV - in, at.z))};
      if (plan::Length(at - o) > 1.35) return false;
      if (well) *well = k;
      if (off) *off = at;
      return true;
    }
    return false;
  }
  bool PutWhere(V3* at) const {
    const V3 e = walker_.Eye(), f = walker_.Fore();
    const double far = std::min(kReach, ground_.Ray(e, f, kReach));
    const V3 p = e + f * std::max(.3, far - .16);
    int tag = -1;
    const double y = ground_.Under(p.x, p.z, .07, p.y + .02, &tag, 2.0);
    if (y < walker_.at.y - .5 || y > walker_.at.y + 1.3) return false;
    bool free = true;
    ground_.Near(p.x, p.z, .08, y + .03, y + .18, [&](const Upright&, int) { free = false; return false; });
    if (free && at) *at = {p.x, y, p.z};
    return free;
  }
  /** Where a can comes to lie that has struck the stairs. */
  V3 Beside(const Can& c) const {
    const Well& w = L.wells[c.well];
    int s = Floor(c.at.y);
    if (broken_) s = std::max(bottom_, std::min(bottom_ + kStoreys - 1, s));
    const P2 q = w.At(c.off.x * 2.2, -(kHalfV + kGapV) / 2 - .1);
    return {q.x, s * kHigh + kRestHigh, q.z};
  }
  void Fall(int k, double dt) {
    Can& c = cans_[static_cast<size_t>(k)];
    const double before = c.at.y;
    c.speed += (foot::kPull * (1 - c.speed * c.speed / (kFastest * kFastest))) * dt;
    c.at.y -= c.speed * dt;
    c.fallen += c.speed * dt;
    c.roll += c.spin * dt;
    c.turn += .6 * dt;
    const auto passes = [&](double y) { // a height that is there on every round, or once
      if (broken_) return before > y && c.at.y <= y;
      return std::floor((before - y) / kPeriod) != std::floor((c.at.y - y) / kPeriod);
    };
    if (c.well == L.right && passes((broken_ ? Crook() : L.crook) * kHigh + .34)) {
      if (c.off.z < -kGapV + kCrook - .10) { Catch(c); return; }
      Sound("CanTing", V3{c.at.x, Closest(L.crook * kHigh + .4), c.at.z}, false, .8f, 1);
    }
    if (broken_ && c.at.y < bottom_ * kHigh + .12) { // there is a floor now
      Sound("CanLand", {c.at.x, bottom_ * kHigh, c.at.z}, false, 1, 1);
      c.at.y = bottom_ * kHigh + .085;
      c.roll = 1.67;
      c.well = -1;
      return;
    }
    if (!broken_ && c.fallen > kRounds * kPeriod) {
      const double y = Closest(c.at.y);
      if (y < walker_.at.y - 1 && y > walker_.at.y - 14) { // where it can be found again
        const V3 to = Beside(c);
        Sound("CanLand", {to.x, Closest(to.y), to.z}, false, .9f, 1.06f);
        c.at = to;
        c.roll = 0;
        c.well = -1;
      }
    }
  }
  void Catch(Can& c) {
    const Well& w = L.wells[L.right];
    const bool first = !broken_;
    const int here = Floor(walker_.at.y);
    int at = L.crook + kStoreys * static_cast<int>(std::floor(static_cast<double>(here - L.crook) / kStoreys));
    if (!first) at = Crook();
    const P2 q = w.At(c.off.x * .5, -kGapV + kCrook * .52);
    c.at = {q.x, at * kHigh + .27, q.z};
    c.roll = .9;
    c.turn = w.turn + .4;
    c.well = -1;
    c.caught = true;
    c.speed = 0;
    Sound("CanClang", c.at, false, 1, 1);
    if (!first) return;
    broken_ = true;
    dark_ = kDark;
    bottom_ = at - BelowCrook(here - at);
    // where all the other things are once there is only one of each
    for (Can& o : cans_) {
      if (&o == &c || static_cast<int>(&o - cans_.data()) == held_) continue;
      while (o.at.y < bottom_ * kHigh) o.at.y += kPeriod;
      while (o.at.y >= (bottom_ + kStoreys) * kHigh) o.at.y -= kPeriod;
    }
    Limits();
    Sound("RingBreak", {}, true, 1, 1);
  }
  int Crook() const { return bottom_ + Mod(L.crook - bottom_); }
};

} // namespace

std::unique_ptr<Stage> MakeStairs() { return std::unique_ptr<Stage>(new Stairs()); }

} // namespace stage
} // namespace yr
