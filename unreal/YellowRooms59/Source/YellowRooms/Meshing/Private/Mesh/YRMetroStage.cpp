// Level 10 as it is played: how the train runs, its brake and its doors, and the station it can be left for.
//
// Two places, one after the other. On the train the floor of car 0's rear end is where everything is measured from: the
// cars stand still and the tunnel goes by, and with it the short platform and whatever is to be seen of the station
// behind it. Whoever has stepped onto that platform is in the station from then on, and it is the train that moves.
#include "Mesh/YRMetroMesh.h"

#include "YRPlantRoom.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace stage {

using namespace metro;
using plan::P2;

namespace {

constexpr double kReach = 1.7;     // m, for the brake
constexpr double kDark = 1.7;      // s, when the lights go out for good
constexpr double kCrawl = 4.8;     // m/s: in the station it goes by slowly enough that its windows do not flash
constexpr double kPi = 3.14159265358979;
constexpr int kAhead = 9;          // cars to each side that can be seen through the ways from one to the next
constexpr int kDoorCars = 4, kStrapCars = 3, kGoing = 11; // cars to each side with doors and straps; cars on one track of a hall
constexpr int kLeans = 8;          // degrees to each side that the straps can hang

int Mod(int a, int n) { return ((a % n) + n) % n; }

class Metro final : public Stage {
public:
  bool Build(uint32_t seed) override {
    if (!metro::Build(L, seed, each)) return false;
    train_.Clear();
    std::vector<Upright> all;
    for (int k = -2; k <= kCars + 1; ++k) CarSolids(Mod(k, kCars), k * kCarLong, all);
    train_.Add(all);
    train_.Finish();
    town_.Clear();
    std::vector<std::vector<Upright>> two(2);
    each(2, [&](int s) {
      std::vector<Upright>& out = two[static_cast<size_t>(s)];
      const plan::Plan& m = L.storeys[s].map;
      mesh::ChunkBuild c;
      for (const plan::Side& w : m.sides) { const int kind = m.shapes[static_cast<size_t>(w.shape)].kind; if (kind != Track && kind != Tunnel && !Open(L, s, w)) mesh::parts::WallSolid(c, m, w, 0); }
      for (const plan::Prop& o : m.props) if (o.kind != Rope) { if (o.kind < 20) { mesh::ChunkBuild one; mesh::parts::PlantThing(one, o); c.solid.insert(c.solid.end(), one.solid.begin(), one.solid.end()); } else c.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, o.h}); }
      out = c.solid;
      for (const plan::Shape& o : m.shapes) {
        if (o.solid || o.p.size() < 3) continue;
        if (o.p.size() == 4) {
          const P2 a = o.p[0], b = o.p[1], d = o.p[3], mid = (b + d) * .5;
          out.push_back({mid.x, mid.z, std::atan2(b.z - a.z, b.x - a.x), plan::Length(b - a) / 2 + .02, plan::Length(d - a) / 2 + .02, -.2, 0});
        }
      }
      for (Upright& u : out) { u.y0 += s * kUp; u.y1 += s * kUp; }
    });
    for (const auto& a : two) town_.Add(a);
    for (const Stairs& s : L.stairs) { std::vector<Upright> q; StairsSolids(s, q); town_.Add(q); }
    for (const metro::Platform& p : L.halls) for (int e = 0; e < (p.both ? 2 : 1); ++e) { const P2 q = p.At(0, (e ? 1 : -1) * (p.deep / 2 + .2)); town_.Add(Upright{q.x, q.z, p.turn, p.half + .3, .2, 0, 2.6}); }
    town_.Finish();
    field_ = glow::Field();
    mesh::MetroLight(L, field_);
    chunks_[0] = static_cast<int>(L.storeys[0].map.chunks.size());
    chunks_[1] = static_cast<int>(L.storeys[1].map.chunks.size());
    bores_ = static_cast<int>(L.cuts.size()) - 1;
    Restart();
    return true;
  }
  void Restart() override {
    drive_ = Drive();
    drive_.since = 1.1;
    drive_.at = Along(L.platform - DoorAt(kFirstDoor) - 1.5); // the platform is right behind the closing doors
    there_ = dim_ = out_ = false;
    dark_ = clock_ = lean_ = leaning_ = pull_ = going_ = 0;
    pulled_ = -1;
    walker_.Put({DoorAt(kFirstDoor), 0, .25}, kPi);
    walker_.lift = -.03;
    cues.clear();
    say.clear();
    Loose();
  }
  /** In the train's own measure as long as `soles` lies in the train, otherwise in the station's. */
  void Stand(V3 soles, double yaw, double lift) override {
    there_ = soles.z > 3;
    if (there_) { drive_.run = Run::Shutting; drive_.doors = 0; drive_.speed = kCrawl; dim_ = true; }
    walker_.Put(soles, yaw);
    walker_.lift = lift;
    Loose();
  }
  uint64_t Print() const override { return PrintOf(L); }

  // ---------------------------------------------------------------------------------------------- what is seen
  // parts: the cars, the pieces of the tunnel, the two storeys, the stairs
  int Parts() const override { return kCars + bores_ + chunks_[0] + chunks_[1] + static_cast<int>(L.stairs.size()); }
  void Wanted(std::vector<Want>& out) const override {
    const P2 q{walker_.at.x, walker_.at.z};
    const double tx = TrainX(), high = there_ ? walker_.at.y : 0;
    const V3 by = Shift(), town = there_ ? V3{} : V3{-Off(), 0, -kLine};
    const Platform& first = L.halls[0];
    const double away = there_ ? std::max(0.0, plan::Length(q - first.mid) - 6) : 0; // from the short platform
    if (!there_ || (away < 62 && high < 3.4)) {
      const int n = static_cast<int>(std::floor(tx / kCarLong));
      for (int k = n - kAhead; k <= n + kAhead; ++k) {
        const double gap = std::max(0.0, std::max(k * kCarLong - tx, tx - (k + 1) * kCarLong));
        out.push_back({Mod(k, kCars), k >= n - 6 && k <= n + 7 ? 0 : 1, by + V3{k * kCarLong, 0, 0}, away + gap, there_ && std::fabs((k + .5) * kCarLong + by.x - first.mid.x) > 42});
      }
      for (int k = 0; k < bores_; ++k) {
        const double x = BoreAt(k, tx), half = (L.cuts[static_cast<size_t>(k) + 1] - L.cuts[static_cast<size_t>(k)]) / 2;
        const double gap = std::max(0.0, std::fabs(x - tx) - half), off = std::fabs(x + by.x - first.mid.x);
        if (there_ && off > 60) continue;
        out.push_back({kCars + k, 0, by + V3{x, 0, 0}, away + (gap > 48 ? gap : gap * .8), gap > 48 && !there_});
      }
    }
    // the station: all that is near, on the train only what lies behind the short platform
    const double before = there_ ? 0 : std::fabs(AlongTo(drive_.at, L.platform) - tx);
    const P2 from = there_ ? q : first.mid;
    const int storey = high > kUp * .55 ? 1 : 0;
    std::vector<P2> ends[2]; // of stairs close by: there one sees into the other storey
    for (size_t k = 0; k < L.stairs.size(); ++k) {
      const Stairs& s = L.stairs[k];
      const P2 o = s.Of(from);
      const double d = std::hypot(std::max(0.0, std::max(-o.x, o.x - kStairsLong)), std::max(0.0, std::fabs(o.z) - s.wide / 2));
      if (d > (there_ ? 58 : 20)) continue;
      out.push_back({kCars + bores_ + chunks_[0] + chunks_[1] + static_cast<int>(k), 0, town, d + before * .5 + .1, !there_ && before > 42});
      if (d < 15) { ends[0].push_back(s.foot); ends[1].push_back(s.At(kStairsLong, 0)); }
    }
    for (int s = 0; s < 2; ++s) {
      const plan::Plan& m = L.storeys[s].map;
      for (int k = 0; k < chunks_[s]; ++k) {
        const plan::Chunk& c = m.chunks[static_cast<size_t>(k)];
        if (c.Empty()) continue;
        const auto far = [&](P2 p) { return std::hypot(std::max(0.0, std::max(c.x0 - p.x, p.x - c.x1)), std::max(0.0, std::max(c.z0 - p.z, p.z - c.z1))); };
        double d = far(from);
        if (s != storey) { double e = 1e9; for (P2 p : ends[s]) e = std::min(e, far(p)); if (e > 22) continue; d = std::max(d, e) + 6; }
        else if (d > (there_ ? 60 : 30)) continue;
        out.push_back({kCars + bores_ + (s ? chunks_[0] : 0) + k, 0, town, d + before * .5, !there_ && before > 42});
      }
    }
  }
  int LookOf(const Want& w) const override { return w.part < kCars + bores_ && dim_ ? mesh::kDim : 0; }
  mesh::Piece Part(int part, int look) const override {
    mesh::Shining how;
    how.lens = kLens;
    mesh::Piece p;
    if (part < kCars) {
      p = mesh::BuildCar(L, part, look);
      glow::Field f;
      mesh::CarLight(L, part, look, f);
      how.more = look ? glow::V3{.35, .28, .22} : glow::V3{1.6, 1.6, 1.5};
      how.longest = 1.5; how.finest = .16;
      mesh::Shine(p, f, how);
    } else if (part < kCars + bores_) {
      p = mesh::BuildBore(L, part - kCars);
      glow::Field f;
      mesh::BoreLight(L, part - kCars, look, f);
      how.more = {.10, .10, .09};
      how.longest = 3.3; how.finest = .4;
      mesh::Shine(p, f, how);
    } else if (part < kCars + bores_ + chunks_[0] + chunks_[1]) {
      int k = part - kCars - bores_;
      const int s = k >= chunks_[0] ? 1 : 0;
      if (s) k -= chunks_[0];
      p = std::move(mesh::BuildMetroChunk(L, s, k).main);
      how.more = {1.2, 1.2, 1.1};
      mesh::Shine(p, field_, how, {0, -s * kUp, 0});
      if (s) for (mesh::Buffer& b : p.surf) for (size_t j = 0; j < b.Verts(); ++j) b.pos[j * 3 + 1] += static_cast<float>(kUp);
    } else {
      p = mesh::BuildMetroStairs(L, part - kCars - bores_ - chunks_[0] - chunks_[1]);
      how.more = {1.2, 1.2, 1.1};
      mesh::Shine(p, field_, how);
    }
    mesh::Glow(p, kLens * .9);
    return p;
  }

  // what moves: door leaves, straps, the handles of the brake and their lamps, and the trains in the station's other halls
  static constexpr int kLeaves = (2 * kDoorCars + 1) * 4, kStrapRows = (2 * kStrapCars + 1) * 6, kHandles = 6;
  int Movers() const override { return kLeaves + kStrapRows + kHandles * 2 + kGoing * 2; }
  Moved MoverAt(int i) const override {
    Moved m;
    const Platform& first = L.halls[0];
    const V3 by = Shift();
    const int look = dim_ ? 1 : 0;
    const bool near = !there_ || (walker_.at.y < 3.4 && plan::Length(P2{walker_.at.x, walker_.at.z} - first.mid) < 60);
    const int n = static_cast<int>(std::floor(TrainX() / kCarLong));
    if (i < kLeaves) {
      if (!near) return m;
      const int car = n - kDoorCars + i / 4, door = i / 2 % 2, side = i % 2;
      m.at = by + V3{DoorAt(car, door) + (side ? 1 : -1) * kDoorHalf * (.5 + .97 * drive_.doors), 0, (kCarHalf + kCarHalf + kSkin) / 2};
      if (there_ && std::fabs(m.at.x - first.mid.x) > 42) return m;
      m.piece = side + 2 * look;
      return m;
    }
    i -= kLeaves;
    if (i < kStrapRows) {
      if (!near) return m;
      const int car = n - kStrapCars + i / 6, row = i % 6;
      m.at = by + V3{car * kCarLong + kCarLong / 2 + (row / 2 - 1) * 4.7, mesh::kStrapHigh, (row % 2 ? 1 : -1) * mesh::kStrapOut};
      if (there_ && std::fabs(m.at.x - first.mid.x) > 42) return m;
      const int lean = std::abs(car - n) > 1 ? 0 : std::max(-kLeans, std::min(kLeans, static_cast<int>(std::lround(lean_))));
      m.piece = kStrapPiece + (lean + kLeans) + look * (2 * kLeans + 1);
      const double a = .024 * drive_.speed / kFast * std::sin(clock_ * 6.9 + car * 1.7 + row * .4);
      m.y = {0, std::cos(a), std::sin(a)};
      m.z = {0, -std::sin(a), std::cos(a)};
      return m;
    }
    i -= kStrapRows;
    if (i < kHandles * 2) {
      if (there_) return m;
      const int which = (n - 1 + i / 2 % 3) * 2 + i / 6; // car by car, and either end of it
      V3 at, x, z;
      Handle(which, &at, &x, &z);
      if (i % 2) { // whether it can be pulled now
        m.piece = drive_.Ready() ? kReadyPiece : -1;
        m.at = at + x * .085 + V3{0, .07, 0} - z * .016;
        return m;
      }
      const double a = Mod(which, kCars * 2) == pulled_ ? pull_ : 0;
      m.piece = kHandlePiece + look;
      m.at = at;
      m.x = x;
      m.y = V3{0, std::cos(a), 0} - z * std::sin(a);
      m.z = z * std::cos(a) + V3{0, std::sin(a), 0};
      return m;
    }
    i -= kHandles * 2;
    const int h = there_ && walker_.at.y < 3.4 ? NearHall() : -1;
    if (h < 0) return m;
    const Platform& p = L.halls[static_cast<size_t>(h)];
    const int track = i / kGoing, k = i % kGoing;
    if (track && !p.both) return m;
    const double half = p.half + 9.9, way = track ? -1 : 1; // it comes out of one tunnel and goes into the other
    const int cars = std::min(kGoing, static_cast<int>(std::ceil(2 * half / kCarLong)) + 1);
    if (k >= cars) return m;
    double a = std::fmod(k * kCarLong + going_, cars * kCarLong) - half - kCarLong, b = a + kCarLong;
    if (b <= -half + .05 || a >= half - .05) return m;
    const double a0 = std::max(a, -half), b0 = std::min(b, half); // as much of a car as is out of the wall, in the dark of the tunnel
    const P2 at = p.At(way * a0, p.Track(track)), u = p.U() * way;
    m.piece = kPasserPiece + k % mesh::kPassers;
    m.at = {at.x, 0, at.z};
    m.x = V3{u.x, 0, u.z} * ((b0 - a0) / kCarLong);
    m.z = {-u.z, 0, u.x};
    return m;
  }
  static constexpr int kStrapPiece = 4, kHandlePiece = kStrapPiece + 2 * (2 * kLeans + 1), kReadyPiece = kHandlePiece + 2, kPasserPiece = kReadyPiece + 1;
  int Pieces() const override { return kPasserPiece + mesh::kPassers; }
  mesh::Piece PieceOf(int k) const override {
    if (k >= kPasserPiece) return mesh::BuildPasser(L, k - kPasserPiece);
    if (k == kReadyPiece) { mesh::Piece p = mesh::BuildReady(); mesh::ShineEvenly(p, {60, 60, 60}, kLens); return p; }
    // the rest is lit as it hangs in a car
    const bool strap = k >= kStrapPiece && k < kHandlePiece;
    const int look = strap ? (k - kStrapPiece) / (2 * kLeans + 1) : k < kStrapPiece ? k / 2 : k - kHandlePiece;
    constexpr int car = 3;
    glow::Field f;
    mesh::CarLight(L, car, look ? mesh::kDim : 0, f);
    mesh::Shining how;
    how.lens = kLens;
    how.more = look ? glow::V3{.35, .28, .22} : glow::V3{1.6, 1.6, 1.5};
    mesh::Piece p;
    V3 at;
    if (strap) { p = mesh::BuildStraps((k - kStrapPiece) % (2 * kLeans + 1) - kLeans); at = {kCarLong / 2, mesh::kStrapHigh, -mesh::kStrapOut}; }
    else if (k < kStrapPiece) { p = mesh::BuildLeaf(k % 2 > 0); at = {DoorAt(0, 0) + (k % 2 ? 1 : -1) * kDoorHalf / 2, 0, kCarHalf + kSkin / 2 - .03}; }
    else { p = mesh::BuildHandle(); mesh::ShineEvenly(p, look ? glow::V3{4, 3, 2.2} : glow::V3{34, 33, 30}, kLens); return p; }
    mesh::Shine(p, f, how, at * -1);
    return p;
  }
  Air AirNow() const override {
    Air a;
    if (there_) { a.mist = {.30, .31, .28}; a.per = .009; a.clear = 24; }
    else { a.mist = {.02, .02, .02}; a.per = .010; a.clear = 14; }
    if (dark_ > 0) { // all at once, and then little by little what is left
      const double t = 1 - dark_ / kDark;
      a.light = t < .06 ? 1 - t / .06 : t < .60 ? 0 : (t - .60) / .40;
    }
    return a;
  }
  View ViewNow() const override { return {walker_.Eye(), walker_.Fore(), walker_.Up()}; }

  // ---------------------------------------------------------------------------------------------- what happens
  void Step(const Wish& w, double dt) override {
    clock_ += dt;
    going_ = std::fmod(going_ + kCrawl * dt, kCarLong * kGoing * 60);
    if (dark_ > 0) dark_ = std::max(0.0, dark_ - dt);
    const double before = drive_.at, was = drive_.speed;
    if (there_) Leave(dt); else Run_(dt);
    // the straps hang as the train makes them
    const double push = dt > 0 ? (was - drive_.speed) / dt : 0, to = std::atan(push / 9.81) * 180 / kPi;
    for (int k = 0; k < 4; ++k) { const double h = dt / 4; leaning_ += (-70 * (lean_ - to) - 2.6 * leaning_) * h; lean_ += leaning_ * h; }
    const bool gone = !there_ && (drive_.run == Run::Riding);
    pull_ = std::max(0.0, std::min(1.15, pull_ + (gone ? -1.6 : pulled_ >= 0 ? 7 : -1.6) * dt));
    Beat(before);
    Loose();
    walker_.Step(there_ ? town_ : train_, w, dt);
    if (walker_.stepped) Sound("TileStep", walker_.at, true, .36f + .24f * (w.run ? 1.f : 0.f), (there_ ? .95f : .84f) + .03f * static_cast<float>(walker_.steps % 5));
    if (walker_.landed && walker_.landing > 1.5) Sound("TileStep", walker_.at, true, .7f, .8f);
    if (there_) {
      const P2 u{std::cos(L.lastTurn), std::sin(L.lastTurn)};
      if (walker_.at.y > kUp - .5 && plan::Dot(P2{walker_.at.x, walker_.at.z} - L.airport, u) > 0) out_ = true;
      return;
    }
    // after the last car comes the first
    if (walker_.at.x >= kTrain) { walker_.Shift({-kTrain, 0, 0}); drive_.at = Along(drive_.at + kTrain); }
    else if (walker_.at.x < 0) { walker_.Shift({kTrain, 0, 0}); drive_.at = Along(drive_.at - kTrain); }
    if (walker_.at.z > kEdge + .34) { // out
      const V3 by{Off(), 0, kLine};
      there_ = true;
      walker_.Shift(by);
      drive_.run = Run::Shutting;
      drive_.since = 0;
      Sound("TrainChime", {walker_.at.x, 2, kLine + kEdge}, true, .5f, 1);
      Loose();
    }
  }
  std::string Hint() const override { return Reached() >= 0 && drive_.Ready() ? "pull the emergency brake" : ""; }
  void Use() override {
    const int k = Reached();
    if (k < 0 || !drive_.Ready()) return;
    pulled_ = k;
    drive_.Pull();
    Sound("BrakeHandle", walker_.Eye(), true, .8f, 1);
  }
  bool WayOutOpen() const override { return there_; }
  bool PastWayOut() const override { return out_; }
  int Deed() const override { return pulled_ < 0 ? 0 : mesh::SeatsOf(L, pulled_ / 2) * 2 + pulled_ % 2; }
  void Hear(std::vector<Loop>& out) const override {
    out.clear();
    const float up = dark_ > 0 && !there_ ? .6f : 1.f;
    if (!there_) {
      const double v = drive_.speed / kFast;
      const bool slide = drive_.run == Run::Sliding;
      out.push_back({"TrainLoop", {}, true, static_cast<float>(.06 + .74 * std::sqrt(v)) * up, static_cast<float>(.62 + .38 * v)});
      out.push_back({"TrainBrake", {}, true, slide ? static_cast<float>(.18 + .5 * std::sqrt(std::max(0.0, v))) : 0.f, static_cast<float>(.72 + .30 * v)});
      out.push_back({"HumLoop", {}, true, (dim_ ? .05f : .22f) * up, dim_ ? .8f : 1.02f});
      out.push_back({"StationLoop", {}, true, 0, 1});
      return;
    }
    const bool above = walker_.at.y > 3.4;
    const double d = above ? 40 : TrackAway();
    out.push_back({"TrainLoop", {}, true, static_cast<float>(d > 70 ? 0 : .62 / (1 + d * .13)), .70f});
    out.push_back({"TrainBrake", {}, true, 0, 1});
    out.push_back({"HumLoop", {}, true, .16f, .96f});
    out.push_back({"StationLoop", {}, true, above ? .42f : .34f, above ? 1.06f : 1.f});
  }
  std::string Doing() const override {
    static const char* const names[] = {"boarding", "riding", "sliding", "standing", "doors closing"};
    if (there_) return walker_.at.y > 3.4 ? "station, above" : "station, below";
    const double d = AlongTo(drive_.at, L.platform) - walker_.at.x;
    return "car " + std::to_string(Mod(static_cast<int>(std::floor(walker_.at.x / kCarLong)), kCars) + 1) + ", " + names[static_cast<int>(drive_.run)] + ", platform " + std::to_string(static_cast<int>(std::lround(d))) + " m on";
  }

  void Save(std::vector<double>& to) const override {
    to = {1, walker_.at.x, walker_.at.y, walker_.at.z, walker_.yaw, walker_.lift, static_cast<double>(there_), static_cast<double>(dim_), drive_.at, static_cast<double>(static_cast<int>(drive_.run)), drive_.speed, drive_.since, drive_.doors, static_cast<double>(drive_.stops), static_cast<double>(pulled_)};
  }
  bool Load(const std::vector<double>& v) override {
    if (v.size() != 15 || v[0] != 1) return false;
    for (double x : v) if (!std::isfinite(x)) return false;
    const int run = static_cast<int>(v[9]), pulled = static_cast<int>(v[14]);
    if (run < 0 || run > static_cast<int>(Run::Shutting) || pulled < -1 || pulled >= kCars * 2 || v[10] < 0 || v[10] > kFast) return false;
    Restart();
    there_ = v[6] > .5;
    dim_ = v[7] > .5;
    drive_.at = Along(v[8]);
    drive_.run = static_cast<Run>(run);
    drive_.speed = v[10];
    drive_.since = std::max(0.0, v[11]);
    drive_.doors = std::max(0.0, std::min(1.0, v[12]));
    drive_.stops = std::max(0, static_cast<int>(v[13]));
    pulled_ = pulled;
    walker_.Put({v[1], v[2], v[3]}, v[4]);
    walker_.lift = v[5];
    Loose();
    if ((there_ ? town_ : train_).Under(v[1], v[3], .1, v[2] + .3, nullptr, .8) < -1e8) Restart(); // nowhere to stand: from the start
    return true;
  }
  void Pace(double walk, double run, double careful) override { walker_.walkSpeed = walk; walker_.runSpeed = run; walker_.carefulSpeed = careful; }

private:
  static constexpr double kLens = 62;
  static constexpr int kFirstDoor = 15;
  Level L;
  foot::Ground train_, town_;
  glow::Field field_;
  foot::Walker walker_;
  Drive drive_;
  bool there_ = false, dim_ = false, out_ = false;
  double dark_ = 0, clock_ = 0, going_ = 0;
  double lean_ = 0, leaning_ = 0; // the straps, in degrees
  double pull_ = 0;               // how far the handle is down
  int pulled_ = -1;               // which one: car * 2, + 1 for its front end
  int chunks_[2] = {0, 0}, bores_ = 0;

  static double DoorAt(int door) { return metro::DoorAt(door); }
  static double DoorAt(int car, int door) { return (car + .5) * kCarLong + (door ? kDoorAt : -kDoorAt); }
  void Sound(const char* name, V3 at, bool here, float volume, float pitch) { cues.push_back({name, at, here, volume, pitch}); }
  /** Where the train's zero is in the station, along the first line. */
  double Off() const { return L.halls[0].mid.x - AlongTo(drive_.at, L.platform); }
  V3 Shift() const { return there_ ? V3{Off(), 0, kLine} : V3{}; }
  double TrainX() const { return there_ ? walker_.at.x - Off() : walker_.at.x; }
  /** The middle of a piece of the tunnel along the train, as near to x as it comes. */
  double BoreAt(int k, double x) const {
    const double at = (L.cuts[static_cast<size_t>(k)] + L.cuts[static_cast<size_t>(k) + 1]) / 2, d = at - drive_.at;
    return d + kRing * std::round((x - d) / kRing);
  }
  void Run_(double dt) {
    const Run was = drive_.run;
    // the doors wait for whoever stands between them
    if (was == Run::Shutting && drive_.stops > 0 && drive_.doors > .02 && walker_.at.z > kCarHalf - .32) { drive_.run = Run::Standing; drive_.since = kStand - .6; }
    const int seen = drive_.Step(dt);
    if (drive_.run == Run::Shutting && was != Run::Shutting) Sound("TrainChime", {walker_.at.x, 2, kCarHalf}, true, .5f, 1);
    if (seen & (Drive::Shut | Drive::Opened)) Sound("TrainDoors", {walker_.at.x, 1, kCarHalf}, true, .8f, seen & Drive::Shut ? 1.f : .94f);
    if (seen & Drive::Left) pulled_ = -1;
    if (seen & Drive::Stood && !dim_) { dim_ = true; dark_ = kDark; Sound("LightsOut", {}, true, .9f, 1); }
  }
  /** Behind whoever has got out: the doors shut, it goes, and it will not stop again. */
  void Leave(double dt) {
    drive_.since += dt;
    if (drive_.doors > 0) {
      if (drive_.since > .9) { if (drive_.since - dt <= .9) Sound("TrainDoors", {L.halls[0].mid.x, 1, kLine + kEdge}, false, .9f, 1); drive_.doors = std::max(0.0, drive_.doors - dt / kShutting); }
    } else if (drive_.since > kShutting + 2) drive_.speed = std::min(kCrawl, drive_.speed + .5 * dt);
    drive_.at = Along(drive_.at + drive_.speed * dt);
  }
  /** Over the joints of the rails: two and two. */
  void Beat(double before) {
    double at = before, to = before + AlongTo(before, drive_.at), v = drive_.speed / kFast, loud = 1;
    if (there_) {
      if (walker_.at.y > 3.4) return;
      const double d = TrackAway();
      if (d > 45) return;
      at = going_ - kCrawl / 60; to = going_; v = .3; loud = 1 / (1 + d * .12);
    }
    for (double off : {0.0, 2.3}) if (std::floor((at + off) / kCarLong) != std::floor((to + off) / kCarLong)) Sound("RailBeat", {}, true, static_cast<float>((.16 + .34 * v) * loud), static_cast<float>(.86 + .16 * v + (off > 0 ? .03 : 0)));
  }
  double TrackAway() const {
    const P2 q{walker_.at.x, walker_.at.z};
    double d = 1e9;
    for (const Platform& p : L.halls) for (int e = 0; e < (p.both ? 2 : 1); ++e) { const P2 o = p.Of(q); d = std::min(d, std::hypot(std::max(0.0, std::fabs(o.x) - p.half), o.z - p.Track(e))); }
    return d;
  }
  int NearHall() const {
    const P2 q{walker_.at.x, walker_.at.z};
    int best = -1;
    double least = 55;
    for (size_t k = 1; k < L.halls.size(); ++k) { const Platform& p = L.halls[k]; const P2 o = p.Of(q); const double d = std::hypot(std::max(0.0, std::fabs(o.x) - p.half), std::max(0.0, std::fabs(o.z) - p.deep / 2)); if (d < least) { least = d; best = static_cast<int>(k); } }
    return best;
  }
  /** Where a handle hangs, and which way it faces. */
  static void Handle(int which, V3* at, V3* x, V3* z) {
    const int car = static_cast<int>(std::floor(which / 2.0));
    const bool front = Mod(which, 2) > 0;
    *z = {front ? -1.0 : 1.0, 0, 0};
    *x = {0, 0, front ? 1.0 : -1.0};
    *at = V3{car * kCarLong + (front ? kCarLong - kEndDeep : kEndDeep), 1.37, 1.04} + *z * .022;
  }
  int Reached() const {
    if (there_) return -1;
    const V3 e = walker_.Eye(), f = walker_.Fore();
    const int n = static_cast<int>(std::floor(walker_.at.x / kCarLong));
    int best = -1;
    double most = .90;
    for (int k = (n - 1) * 2; k <= (n + 1) * 2 + 1; ++k) {
      V3 at, x, z;
      Handle(k, &at, &x, &z);
      const V3 d = at - V3{0, .08, 0} - e;
      const double l = drift::Length(d);
      if (l > kReach || drift::Dot(d, z) > 0) continue;
      const double q = drift::Dot(d, f) / l;
      if (q > most) { most = q; best = Mod(k, kCars * 2); }
    }
    return best;
  }
  /** Doors, and what the train has come to stand beside. */
  void Loose() {
    train_.loose.clear();
    train_.looseTag.clear();
    if (there_) return;
    const auto put = [&](double x0, double z0, double x1, double z1, double y0, double y1) { if (x1 > x0) { train_.loose.push_back({(x0 + x1) / 2, (z0 + z1) / 2, 0, (x1 - x0) / 2, (z1 - z0) / 2, y0, y1}); train_.looseTag.push_back(-1); } };
    const int n = static_cast<int>(std::floor(walker_.at.x / kCarLong));
    const bool held = drive_.stops == 0; // nobody gets off before it has gone
    for (int car = n - 1; car <= n + 1; ++car) for (int d = 0; d < 2; ++d) {
      const double x = DoorAt(car, d), open = held ? 0 : kDoorHalf * drive_.doors;
      put(x - kDoorHalf - open, kCarHalf, x - open, kCarHalf + kSkin, 0, kDoorTop);
      put(x + open, kCarHalf, x + kDoorHalf + open, kCarHalf + kSkin, 0, kDoorTop);
    }
    const double p = AlongTo(drive_.at, L.platform), half = kPlatform / 2, x0 = walker_.at.x - 30, x1 = walker_.at.x + 30;
    double mid = p;
    for (double q : {p - kRing, p + kRing}) if (std::fabs(q - walker_.at.x) < std::fabs(mid - walker_.at.x)) mid = q;
    if (drive_.run != Run::Standing && drive_.run != Run::Shutting && drive_.run != Run::Boarding) { put(x0, 1.62, x1, 1.9, -1, 3); return; }
    put(x0, 1.62, std::max(x0, std::min(x1, mid - half)), 1.9, -1, 3);
    put(std::min(x1, std::max(x0, mid + half)), 1.62, x1, 1.9, -1, 3);
    put(mid - half, kEdge - .08, mid + half, kEdge + kPlatformDeep, -.3, 0);
  }
};

} // namespace

std::unique_ptr<Stage> MakeMetro() { return std::unique_ptr<Stage>(new Metro()); }

} // namespace stage
} // namespace yr
