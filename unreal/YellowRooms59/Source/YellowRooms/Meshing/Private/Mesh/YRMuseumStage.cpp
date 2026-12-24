// Level 12 as it is played: rooms that are painted in pictures, pictures that are the way into those rooms, one of them at
// a time under one's arm, and a canvas that paints what it faces when nobody looks.
#include "Mesh/YRMetroMesh.h"
#include "Mesh/YRMuseumMesh.h"

#include "Core/YRRng.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace yr {
namespace stage {

using namespace museum;
using plan::P2;
using foot::Apart;
using mesh::Piece;

namespace {

constexpr double kPi = 3.14159265358979;
constexpr double kNear = 26, kSight = 96;  // m, rooms
constexpr double kAlways = 26, kSeen = 72; // m, pictures: all of them, and those in sight
constexpr double kFineIn = 13, kFineOut = 17; // m, where a picture is painted finely, and until where it stays so
constexpr double kReady = 5.5;             // m from a picture: what is behind it is made ready
constexpr double kBaked = 30;              // the light that frames are made with
constexpr double kFly = .38, kStay = 2.6;  // s from hand to hook, and until what hangs there has been made
constexpr int kFlown = 2;                  // pictures under way at the same time

double Smooth(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }
P2 Flat(V3 q) { return {q.x, q.z}; }
V3 Up3(P2 q, double y = 0) { return {q.x, y, q.z}; }

class Museum final : public Stage {
public:
  bool Build(uint32_t seed) override {
    painter_.reset();
    if (!museum::Build(L, seed)) return false;
    chunks_ = static_cast<int>(L.map.chunks.size());
    hooks_ = static_cast<int>(L.hooks.size());
    pictures_ = static_cast<int>(L.pictures.size());
    field_ = glow::Field();
    mesh::MuseumLight(L, field_);
    painter_.reset(new mesh::Painter(L, field_));
    outlook_.reset(new mesh::Outlook(L));
    Lay();
    sees_.assign(static_cast<size_t>(pictures_), {});
    each(pictures_ - 1, [&](int k) { const Picture& p = L.pictures[static_cast<size_t>(k)]; sees_[static_cast<size_t>(k)] = mesh::HooksIn(L, p.view, SizeOf(p.mural)); });
    canvases_.clear();
    first_ = mesh::Shot();
    hung_.Restart(L);
    first_.on = hung_.on;
    Restart();
    return true;
  }
  void Restart() override {
    hung_.Restart(L);
    const P2 q = L.start.At(mesh::kBeltEnd - .8, 0), f = L.start.U();
    walker_.Put({q.x, .5, q.z}, plan::YawOf(f));
    walker_.lift = -.04;
    clock_ = gone_ = 0;
    entered_ = 0;
    out_ = false;
    for (Flight& o : flight_) o = Flight();
    tight_ = 0;
    fine_.assign(static_cast<size_t>(hooks_), 0);
    cues.clear();
    say.clear();
    here_ = Around();
    Show(true);
  }
  void Stand(V3 soles, double yaw, double lift) override { walker_.Put(soles, yaw); walker_.lift = lift; here_ = Around(); Show(false); }
  uint64_t Print() const override { return PrintOf(L); }

  // ---------------------------------------------------------------------------------------------- what is seen
  // parts: the rooms, then what hangs at each hook
  int Parts() const override { return chunks_ + hooks_; }
  void Wanted(std::vector<Want>& out) const override {
    const P2 q = Flat(walker_.at);
    bool yard = false; // does one look into it?
    const auto rooms = [&](P2 from, double near, double far, double more, bool asleep, double yaw, bool ahead) {
      const P2 f = plan::Facing(yaw);
      for (int k : outlook_->From(from, near, far, asleep ? nullptr : &yard)) {
        const plan::Chunk& c = L.map.chunks[static_cast<size_t>(k)];
        const double d = std::hypot(std::max(0.0, std::max(c.x0 - from.x, from.x - c.x1)), std::max(0.0, std::max(c.z0 - from.z, from.z - c.z1)));
        if (ahead) { const P2 m{(c.x0 + c.x1) / 2, (c.z0 + c.z1) / 2}; if (d > 4 && Dot(plan::Unit(m - from), f) < .1) continue; }
        out.push_back({k, 0, {}, d + more, asleep});
      }
    };
    const auto pictures = [&](P2 from, double always, double seen, double more, bool asleep) {
      for (int k = 0; k < hooks_; ++k) {
        if (hung_.on[static_cast<size_t>(k)] < 0) continue;
        const Hook& h = L.hooks[static_cast<size_t>(k)];
        const P2 e = h.at - from;
        const double d = plan::Length(e);
        const bool pane = yard && !asleep && h.room == L.glass;
        if (d > seen || (d > always && (Dot(e, h.n) > 0 || (!pane && !Sees(from, h))))) continue;
        out.push_back({chunks_ + k, 0, {}, d + more, asleep});
      }
    };
    rooms(q, kNear, kSight, 0, false, 0, false);
    pictures(q, kAlways, kSeen, .5, false);
    // what the nearest pictures lead to
    int to[2];
    Next(to);
    for (int k : to) {
      if (k < 0) continue;
      const museum::View& v = hung_.ViewOf(L, hung_.on[static_cast<size_t>(k)]);
      const double d = plan::Length(L.hooks[static_cast<size_t>(k)].at - q);
      rooms(v.at, 16, 60, 10 + d, true, v.yaw, true);
      pictures(v.at, 11, 24, 14 + d, true);
    }
    std::sort(out.begin(), out.end(), [](const Want& a, const Want& b) { return a.part != b.part ? a.part < b.part : a.asleep != b.asleep ? b.asleep : a.gap < b.gap; });
    out.erase(std::unique(out.begin(), out.end(), [](const Want& a, const Want& b) { return a.part == b.part; }), out.end());
  }
  /** What hangs there, and how finely it has to be painted. */
  int LookOf(const Want& w) const override {
    const int k = w.part - chunks_;
    if (k < 0) return 0;
    return shown_[static_cast<size_t>(k)] * 2 + (w.asleep || fine_[static_cast<size_t>(k)] ? 1 : 0);
  }
  Piece Part(int part, int look) const override {
    if (part < chunks_) {
      Piece p = std::move(mesh::BuildMuseumChunk(L, part).main);
      Lit(p, {});
      for (mesh::Buffer& b : p.surf) mesh::CutUv(b);
      return p;
    }
    std::shared_ptr<const mesh::Shot> shot;
    {
      const std::lock_guard<std::mutex> guard(lock_);
      const auto it = shots_.find(look / 2);
      if (it == shots_.end()) return {};
      shot = it->second;
    }
    Piece p = painter_->At(part - chunks_, *shot, look % 2 > 0);
    return p;
  }

  // what moves: the picture one carries, and those between the hand and a wall; each its frame and its paint
  int Movers() const override { return 2 + 2 * kFlown; }
  Moved MoverAt(int i) const override {
    Moved m;
    m.piece = -1;
    int picture = hung_.hand;
    Pose at = InHand();
    if (i < 2) { for (const Flight& f : flight_) if (f.picture == hung_.hand && f.hook < 0 && f.t < kFly) picture = -1; }
    else {
      const Flight& f = flight_[(i - 2) / 2];
      picture = f.picture;
      if (picture >= 0) {
        const double t = Smooth(f.t / kFly);
        const Pose b = f.hook >= 0 ? OnWall(f.hook) : at;
        at.o = f.from.o * (1 - t) + b.o * t;
        at.x = drift::Unit(f.from.x * (1 - t) + b.x * t);
        at.z = drift::Unit(f.from.z * (1 - t) + b.z * t);
        at.y = drift::Unit(drift::Cross(at.z, at.x));
        at.x = drift::Cross(at.y, at.z);
      }
    }
    if (picture < 0) return m;
    const bool paint = i % 2 > 0;
    m.piece = paint ? PaintOf(picture) : L.pictures[static_cast<size_t>(picture)].frame;
    m.at = at.o;
    m.x = at.x;
    m.y = at.y;
    m.z = at.z;
    if (!paint || (picture == L.Canvas() && !hung_.painted)) m.light = here_ * (1 / kBaked);
    return m;
  }
  int Kept() const override { return mesh::kFrames; }
  void Likely(std::vector<int>& out) const override {
    out.clear();
    if (hung_.hand >= 0) out.push_back(PaintOf(hung_.hand));
    const P2 q = Flat(walker_.at);
    for (int k = 0; k < hooks_; ++k) { const int p = hung_.on[static_cast<size_t>(k)]; if (p >= 0 && !L.pictures[static_cast<size_t>(p)].mural && plan::Length(L.hooks[static_cast<size_t>(k)].at - q) < 6) out.push_back(PaintOf(p)); }
  }
  int Pieces() const override { return mesh::kFrames + pictures_ + static_cast<int>(canvases_.size()); }
  Piece PieceOf(int k) const override {
    if (k < mesh::kFrames) { Piece p = mesh::BuildFrame(k); mesh::ShineEvenly(p, {kBaked, kBaked, kBaked}, mesh::kMuseumLens); return p; }
    k -= mesh::kFrames;
    if (k < pictures_) return L.pictures[static_cast<size_t>(k)].mural ? Piece() : painter_->Face(k, first_);
    std::shared_ptr<const mesh::Shot> shot;
    {
      const std::lock_guard<std::mutex> guard(lock_);
      if (static_cast<size_t>(k - pictures_) >= canvases_.size()) return {};
      shot = canvases_[static_cast<size_t>(k - pictures_)];
    }
    return painter_->Face(L.Canvas(), *shot);
  }
  Air AirNow() const override {
    Air a;
    a.mist = {5.2, 4.6, 3.8};
    a.per = .006;
    a.clear = 30;
    return a;
  }
  yr::stage::View ViewNow() const override { return {walker_.Eye(), walker_.Fore(), walker_.Up()}; }

  // ---------------------------------------------------------------------------------------------- what happens
  void Step(const Wish& w, double dt) override {
    clock_ += dt;
    gone_ += dt;
    walker_.Step(town_, w, dt);
    if (walker_.stepped || (walker_.landed && walker_.landing > 1.5)) Tread();
    for (Flight& f : flight_) if (f.picture >= 0 && (f.t += dt) > (f.hook >= 0 ? kFly + kStay : kFly)) f = Flight();
    // through a picture, as through a door
    const V3 eye = walker_.Eye(), look = walker_.Fore();
    P2 right;
    const double beside = hung_.Beside(L, eye, look, walker_.vel, &right);
    if (std::fabs(beside) > .02) { const P2 by = right * (-beside * std::min(1.0, dt * 3.2)); walker_.Shift(Up3(by)); }
    P2 to;
    double turn = 0;
    const int in = hung_.Enter(L, walker_.Eye(), look, walker_.vel, &to, &turn);
    if (in >= 0) {
      walker_.at.x = to.x;
      walker_.at.z = to.z;
      walker_.yaw += turn;
      const double c = std::cos(turn), n = std::sin(turn);
      walker_.vel = {walker_.vel.x * c + walker_.vel.z * n, walker_.vel.y, -walker_.vel.x * n + walker_.vel.z * c};
      for (Flight& f : flight_) if (f.hook < 0) f = Flight();
      ++entered_;
      gone_ = 0;
      here_ = Around();
      Sound("PaintThrough", walker_.at, true, .55f, .95f + .1f * static_cast<float>(entered_ % 2));
    }
    // the canvas
    const int canvas = hung_.HookOf(L.Canvas());
    if (hung_.Step(L, dt, canvas < 0 || Looked(canvas, 60))) {
      Canvas();
      const Hook& h = L.hooks[static_cast<size_t>(canvas)];
      Sound("CanvasPaint", Up3(h.at, 1.4), false, .8f, 1);
    }
    Show(false);
    const V3 now = Around();
    here_ = here_ + (now - here_) * std::min(1.0, dt * 4);
    // how much room there is on that side
    const P2 f = plan::Facing(walker_.yaw), r = plan::Left(f);
    double room = 3;
    for (double a : {0.0, .6, 1.2}) room = std::min(room, town_.Ray(walker_.at + Up3(f * a, 1.2), Up3(r), 3));
    const double want = Smooth((1.35 - room) / .7);
    tight_ += (want - tight_) * std::min(1.0, dt * 7);
    if (plan::Length(Flat(walker_.at) - L.end) < 1.3) out_ = true;
  }
  std::string Hint() const override {
    const int k = hung_.Reach(L, walker_.Eye(), walker_.Fore());
    if (k < 0) return {};
    const int there = hung_.on[static_cast<size_t>(k)];
    if (hung_.hand < 0) return hung_.Blank(L, there) ? "take the canvas" : "take the picture down";
    return there < 0 ? "hang it here" : "change them";
  }
  void Use() override {
    const int k = hung_.Reach(L, walker_.Eye(), walker_.Fore());
    if (k < 0) return;
    const Pose wall = OnWall(k), hand = InHand();
    const bool first = !hung_.moved;
    if (!hung_.Use(L, k)) return;
    const int up = hung_.on[static_cast<size_t>(k)], down = hung_.hand;
    for (Flight& f : flight_) if (f.picture == up || f.picture == down || f.hook == k) f = Flight();
    const V3 at = Up3(L.hooks[static_cast<size_t>(k)].at, 1.5);
    if (up >= 0) { Fly(up, hand, k); Sound("PictureHang", at, false, .7f, 1); }
    if (down >= 0) { Fly(down, wall, -1); if (up < 0) Sound("PictureTake", at, false, .7f, 1); }
    if (first && hung_.moved) Sound("FarShift", walker_.at, true, .5f, 1);
    Show(false);
  }
  bool WayOutOpen() const override { return hung_.painted && hung_.canvas.room == kYardRoom; }
  bool PastWayOut() const override { return out_; }
  int Deed() const override { // what hung where the canvas hangs now
    const int at = hung_.HookOf(L.Canvas());
    for (const museum::Picture& p : L.pictures) if (at >= 0 && p.home == at && &p != &L.pictures[static_cast<size_t>(L.Canvas())]) return mesh::WallsSeen(L, p.view.room);
    return mesh::kWallsSeen - 1;
  }
  void Hear(std::vector<Loop>& out) const override {
    out.clear();
    const P2 q = Flat(walker_.at);
    const int in = RoomAt(L, q);
    const P2 o = L.yard.Of(q);
    const double off = std::hypot(std::max(0.0, std::fabs(o.x) - L.yardU), std::max(0.0, std::fabs(o.z) - L.yardV));
    const bool open = in == kYardRoom;
    out.push_back({"MuseumLoop", {}, true, open ? .10f : .46f, 1.f});
    out.push_back({"WindLoop", Up3(L.yard.at, 6), open, static_cast<float>(open ? .30 : off < 26 ? .11 * (1 - off / 26) : 0), .8f});
    out.push_back({"HumLoop", {}, true, in >= 0 && Bare(in) ? .15f : .03f, .96f});
  }
  std::string Doing() const override {
    static const char* const kinds[] = {"passage", "gallery", "cabinet", "hall", "long gallery", "round room", "casts", "cases", "store", "staff", "glass gallery", "shut room", "first store", "doorway", "yard", "way out"};
    const int in = RoomAt(L, Flat(walker_.at)), s = L.map.FloorAt(Flat(walker_.at));
    std::string out = in >= 0 ? kinds[L.rooms[static_cast<size_t>(in)].kind] + std::string(" ") + std::to_string(in) : s < 0 ? "?" : kinds[L.map.shapes[static_cast<size_t>(s)].kind];
    out += ", entered " + std::to_string(entered_);
    if (hung_.hand >= 0) out += hung_.hand == L.Canvas() ? ", carrying the canvas" : ", carrying " + std::to_string(hung_.hand);
    out += !hung_.moved ? ", nothing moved" : !hung_.painted ? ", canvas blank" : ", canvas shows " + std::to_string(hung_.canvas.room);
    return out;
  }

  void Save(std::vector<double>& to) const override {
    to = {1, walker_.at.x, walker_.at.y, walker_.at.z, walker_.yaw, walker_.lift, static_cast<double>(hung_.hand), static_cast<double>(hung_.moved), static_cast<double>(hung_.painted),
          hung_.canvas.at.x, hung_.canvas.at.z, hung_.canvas.yaw, static_cast<double>(hung_.canvas.room), std::min(kAlone, hung_.alone), static_cast<double>(hung_.turns), static_cast<double>(entered_), static_cast<double>(hooks_)};
    for (int k : hung_.on) to.push_back(static_cast<double>(k));
  }
  bool Load(const std::vector<double>& v) override {
    constexpr size_t kHead = 17;
    if (v.size() < kHead || v[0] != 1) return false;
    for (double x : v) if (!std::isfinite(x) || std::fabs(x) > 1e9) return false;
    if (v[16] != static_cast<double>(hooks_) || v.size() != kHead + static_cast<size_t>(hooks_)) return false;
    Hung h;
    h.hand = static_cast<int>(v[6]);
    h.moved = v[7] > .5;
    h.painted = v[8] > .5;
    h.canvas = {{v[9], v[10]}, v[11], static_cast<int>(v[12])};
    h.alone = std::max(0.0, std::min(kAlone, v[13]));
    h.turns = std::max(0, static_cast<int>(v[14]));
    // every picture is somewhere, and once
    std::vector<int> times(static_cast<size_t>(pictures_), 0);
    const auto count = [&](int k) { if (k < 0 || k >= pictures_) return k == -1; return ++times[static_cast<size_t>(k)] == 1; };
    if (!count(h.hand)) return false;
    for (int k = 0; k < hooks_; ++k) {
      const int p = static_cast<int>(v[kHead + static_cast<size_t>(k)]);
      if (!count(p)) return false;
      const bool mural = p >= 0 && L.pictures[static_cast<size_t>(p)].mural;
      if (mural != L.hooks[static_cast<size_t>(k)].mural || (mural && L.pictures[static_cast<size_t>(p)].home != k)) return false;
      h.on.push_back(p);
    }
    for (int t : times) if (t != 1) return false;
    if (h.hand >= 0 && (L.pictures[static_cast<size_t>(h.hand)].mural || !h.moved)) return false;
    if (h.painted && L.map.FloorAt(h.canvas.at) < 0) return false;
    Restart();
    hung_ = h;
    entered_ = std::max(0, static_cast<int>(v[15]));
    if (h.painted) Canvas();
    walker_.Put({v[1], v[2], v[3]}, v[4]);
    walker_.lift = v[5];
    here_ = Around();
    if (town_.Under(v[1], v[3], .1, v[2] + .3, nullptr, .8) < -1e8 || L.map.FloorAt({v[1], v[3]}) < 0) { const P2 q = L.start.At(mesh::kBeltEnd + 1, 0); walker_.Put(Up3(q), plan::YawOf(L.start.U())); } // nowhere to stand
    Show(true);
    return true;
  }
  void Pace(double walk, double run, double careful) override { walker_.walkSpeed = walk; walker_.runSpeed = run; walker_.carefulSpeed = careful; }

private:
  struct Pose { V3 o, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}; };
  struct Flight { int picture = -1, hook = -1; double t = 0; Pose from; };
  Level L;
  glow::Field field_;
  std::unique_ptr<mesh::Painter> painter_;
  std::unique_ptr<mesh::Outlook> outlook_;
  foot::Ground town_;
  foot::Walker walker_;
  Hung hung_;
  std::vector<std::vector<int>> sees_;  // by picture: the hooks to be seen in it
  mesh::Shot first_;                    // as everything hangs before anything is moved
  std::vector<std::shared_ptr<const mesh::Shot>> canvases_; // whatever has been on the canvas
  std::vector<int> shown_, meant_;      // by hook: the number of what is to be seen there, and of what should be
  std::vector<uint8_t> fine_;
  mutable std::mutex lock_;
  std::map<int, std::shared_ptr<const mesh::Shot>> shots_; // by that number
  Flight flight_[kFlown];
  double clock_ = 0, gone_ = 0, tight_ = 0;
  int chunks_ = 0, hooks_ = 0, pictures_ = 0, entered_ = 0, turns_ = -1;
  bool out_ = false;
  V3 here_{20, 18, 15};

  void Sound(const char* name, V3 at, bool here, float volume, float pitch) { cues.push_back({name, at, here, volume, pitch}); }
  bool Bare(int room) const { const int k = L.rooms[static_cast<size_t>(room)].kind; return k == Store || k == Staff || k == Start; }
  static void Lit(Piece& p, V3 off, const glow::Field& f) {
    mesh::Shining how;
    how.lens = mesh::kMuseumLens;
    how.more = mesh::kMuseumMore;
    mesh::Shine(p, f, how, off);
    mesh::Glow(p, mesh::kMuseumLens);
  }
  void Lit(Piece& p, V3 off) const { Lit(p, off, field_); }
  /** Can any of it be seen from there? */
  bool Sees(P2 from, const Hook& h) const {
    const P2 a = plan::Left(h.n) * (SizeOf(h.mural).w * .45), at = h.at + h.n * .12;
    return L.map.Sees(from, at) || L.map.Sees(from, at + a) || L.map.Sees(from, at - a);
  }
  /** Does whoever plays look at it? */
  bool Looked(int hook, double far) const {
    const Hook& h = L.hooks[static_cast<size_t>(hook)];
    const P2 q = Flat(walker_.at), e = h.at - q, f = plan::Facing(walker_.yaw);
    const double d = plan::Length(e);
    if (d > far || Dot(e, h.n) > .1) return false;
    if (Dot(e, f) < d * .58 - 1) return false; // behind, or beside what one sees
    return Sees(q, h);
  }
  /** The nearest pictures one could step into, the nearest first. */
  void Next(int (&out)[2]) const {
    out[0] = out[1] = -1;
    double d[2] = {kReady, kReady};
    const P2 q = Flat(walker_.at);
    for (int k = 0; k < hooks_; ++k) {
      const int p = hung_.on[static_cast<size_t>(k)];
      if (p < 0 || hung_.Blank(L, p)) continue;
      const Hook& h = L.hooks[static_cast<size_t>(k)];
      const P2 e = h.at - q;
      const double l = plan::Length(e);
      if (l >= d[1] || Dot(e, h.n) > 0) continue;
      if (l < d[0]) { d[1] = d[0]; out[1] = out[0]; d[0] = l; out[0] = k; } else { d[1] = l; out[1] = k; }
    }
  }

  // ---- what is to be seen at the hooks
  void Canvas() {
    sees_[static_cast<size_t>(L.Canvas())] = mesh::HooksIn(L, hung_.canvas, kPicture);
    auto shot = std::make_shared<mesh::Shot>();
    shot->on = hung_.on;
    shot->canvas = hung_.canvas;
    shot->painted = true;
    const std::lock_guard<std::mutex> guard(lock_);
    canvases_.push_back(shot);
    turns_ = -1;
  }
  /** The number of the mesh of a picture that is carried. */
  int PaintOf(int picture) const { return mesh::kFrames + (picture == L.Canvas() && hung_.painted && !canvases_.empty() ? pictures_ + static_cast<int>(canvases_.size()) - 1 : picture); }
  int Number(int hook) const {
    const int picture = hung_.on[static_cast<size_t>(hook)];
    if (picture < 0) return 0;
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
    const auto one = [&](int p) { mix(p); if (p != L.Canvas()) return; mix(hung_.painted); if (hung_.painted) { mix(hung_.canvas.at.x); mix(hung_.canvas.at.z); mix(hung_.canvas.yaw); } };
    one(picture);
    if (hung_.moved && !hung_.Blank(L, picture)) { mix(7); for (int k : sees_[static_cast<size_t>(picture)]) one(hung_.on[static_cast<size_t>(k)]); }
    return 1 + static_cast<int>((h ^ (h >> 31)) % 1000000007ull);
  }
  /** What has been changed is to be seen at once; what is changed in other pictures only when one looks again. */
  void Show(bool all) {
    if (turns_ != hung_.turns || all) {
      turns_ = hung_.turns;
      meant_.resize(static_cast<size_t>(hooks_));
      auto shot = std::make_shared<mesh::Shot>();
      shot->on = hung_.on;
      shot->canvas = hung_.canvas;
      shot->painted = hung_.painted;
      shot->moved = hung_.moved;
      const std::lock_guard<std::mutex> guard(lock_);
      for (int k = 0; k < hooks_; ++k) { const int n = Number(k); meant_[static_cast<size_t>(k)] = n; if (n && !shots_.count(n)) shots_[n] = shot; }
      if (all) shown_ = meant_;
      if (was_.size() != meant_.size()) was_.assign(meant_.size(), -1);
      for (size_t k = 0; k < was_.size(); ++k) if (was_[k] != hung_.on[k]) { was_[k] = hung_.on[k]; shown_[k] = meant_[k]; }
    }
    const P2 q = Flat(walker_.at);
    for (size_t k = 0; k < shown_.size(); ++k) {
      if (shown_[k] != meant_[k] && !Looked(static_cast<int>(k), 90)) shown_[k] = meant_[k];
      const double d = plan::Length(L.hooks[k].at - q);
      fine_[k] = d < (fine_[k] ? kFineOut : kFineIn);
    }
  }
  std::vector<int> was_; // by hook: the picture that was there

  // ---- carrying
  Pose OnWall(int hook) const {
    const Hook& h = L.hooks[static_cast<size_t>(hook)];
    const P2 r = plan::Left(h.n) * -1;
    return {Up3(h.at + h.n * (kDeep + .005), kEye), Up3(r), {0, 1, 0}, Up3(h.n)};
  }
  /** Held upright on the right, its paint towards whoever carries it. */
  Pose InHand() const {
    const V3 e = walker_.Eye(), f = walker_.Flat(), r{-f.z, 0, f.x};
    const double side = 1.04 - .54 * tight_, ahead = .70 - .50 * tight_, turn = .16 * (1 - tight_), sway = .012 * std::sin(walker_.steps * kPi);
    Pose p;
    p.z = drift::Unit(r * -std::cos(turn) - f * std::sin(turn)); // out of the paint
    p.y = {0, 1, 0};
    p.x = drift::Cross(p.y, p.z);
    p.o = V3{e.x, e.y - .26 + sway, e.z} + r * side + f * ahead;
    return p;
  }
  void Fly(int picture, const Pose& from, int hook) {
    Flight* f = &flight_[0];
    for (Flight& o : flight_) if (o.picture < 0) f = &o;
    *f = {picture, hook, 0, from};
  }

  // ---- light
  V3 Around() const {
    const V3 p = walker_.at + V3{0, 1.1, 0};
    V3 sum;
    for (V3 n : {V3{0, 1, 0}, V3{1, 0, 0}, V3{-1, 0, 0}, V3{0, 0, 1}, V3{0, 0, -1}}) sum = sum + field_.Direct(p, n) * .22;
    return sum * 1.25 + V3{4, 3.4, 2.7};
  }

  void Tread() {
    const float loud = .30f + .10f * static_cast<float>(std::min(2.0, drift::Length(V3{walker_.vel.x, 0, walker_.vel.z}) / 2)), pitch = .95f + .04f * static_cast<float>(walker_.steps % 4);
    const int s = L.map.FloorAt(Flat(walker_.at)), kind = s < 0 ? static_cast<int>(museum::Passage) : L.map.shapes[static_cast<size_t>(s)].kind;
    if (kind == Yard) { Sound("CarpetStep", walker_.at, true, loud * .7f, pitch * .8f); return; }
    if (walker_.at.y > .3) { Sound("HullStep", walker_.at, true, loud * .7f, pitch * .8f); return; }
    if (!mesh::MuseumWood(L, s)) { Sound("TileStep", walker_.at, true, loud * .9f, pitch * .96f); return; }
    Sound("PlankStep", walker_.at, true, loud, pitch);
    if (Hash(static_cast<uint32_t>(walker_.at.x * 2), static_cast<uint32_t>(walker_.at.z * 2), 1241) % 9 == 0) Sound("BoardCreak", walker_.at, true, .32f, pitch); // the same board every time
  }

  void Lay() {
    town_.Clear();
    std::vector<std::vector<Upright>> all(static_cast<size_t>(chunks_));
    each(chunks_, [&](int k) { all[static_cast<size_t>(k)] = std::move(mesh::BuildMuseumChunk(L, k).solid); });
    for (const auto& a : all) town_.Add(a);
    town_.Add(Upright{kWide / 2, kLong / 2, 0, kWide / 2 + 4, kLong / 2 + 4, -.3, 0});
    town_.Finish();
  }
};

} // namespace

std::unique_ptr<Stage> MakeMuseum() { return std::unique_ptr<Stage>(new Museum()); }

} // namespace stage
} // namespace yr
