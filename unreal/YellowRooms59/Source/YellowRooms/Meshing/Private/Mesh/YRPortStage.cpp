// Level 11 as it is played: the gates that lead back into the same airport, the cases one can carry about, and the belts,
// which begin to run when the first of them is put there and carry whoever stands on them as well.
#include "Mesh/YRPortMesh.h"
#include "Mesh/YRMetroMesh.h"

#include "YRPlantRoom.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace stage {

using namespace port;
using plan::P2;
using foot::Apart;
using mesh::Piece;
using mesh::parts::Hash01;

namespace {

constexpr double kPi = 3.14159265358979;
constexpr double kReach = 1.9;      // m, for cases and for tags
constexpr double kRising = 5.5;     // s until the shutters are up
constexpr double kNear = 34, kSight = 150; // m
constexpr double kAhead = 46;       // m round the gate one will come out of
constexpr int kCross = 50, kWalks = 60; // numbers of what one stands on: where the ways part, and floors that carry people
constexpr int kSlots = 72;          // bags at the same time
constexpr double kBaked = 30;       // the light that what moves is made with
constexpr double kSkyLight = 50;    // of a white sky
constexpr double kFlash = 2.6;      // s that the reader's lamps stay on
constexpr double kGone = 22;        // m along the way out: dark enough

double Smooth(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }
P2 Flat(V3 q) { return {q.x, q.z}; }
V3 Times(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }

class Port final : public Stage {
public:
  bool Build(uint32_t seed) override {
    if (!port::Build(L, seed, each)) return false;
    Lay();
    runners_ = mesh::Runners(L);
    for (int s = 0; s < 2; ++s) chunks_[s] = static_cast<int>(L.storeys[s].map.chunks.size());
    stairs_ = static_cast<int>(L.stairs.size());
    gates_ = static_cast<int>(L.gates.size());
    walks_ = static_cast<int>(L.walks.size());
    for (glow::Field& f : field_) f = glow::Field();
    for (auto& v : lit_) v.clear();
    each(kTones + 1, [&](int k) {
      if (k < kTones) { mesh::PortLight(L, k, field_[k]); return; }
      bridge_ = mesh::BuildBridge();
      glow::Field f;
      mesh::BridgeLight(f);
      mesh::Shining how;
      how.lens = kLens;
      how.more = {1.6, 1.6, 1.5};
      how.longest = 1.8;
      mesh::Shine(bridge_, f, how);
      mesh::Glow(bridge_, kLens * .9);
    });
    // how much light there is where cases stand and bags go by
    each(kLines + 6 + kTones, [&](int k) {
      if (k >= kLines + 6) {
        const int tone = k - kLines - 6;
        glow::Probes near(field_[tone]);
        std::vector<V3>& out = lit_[kLines + 6 + tone];
        for (const Case& c : L.cases) out.push_back(c.storey || !tone ? Fall(near, {c.at.x, c.storey * kUp + .4, c.at.z}) : V3{});
        for (const mesh::Runner& r : runners_) out.push_back(r.storey ? Fall(near, {r.mid.x, kUp + .9, r.mid.z}) : V3{});
        return;
      }
      glow::Probes near(field_[0]);
      const double l = LineLong(k);
      for (double s = 0; s <= l + kLitEach; s += kLitEach) lit_[k].push_back(Fall(near, On(k, std::min(s, l)) + V3{0, .35, 0}));
    });
    Restart();
    return true;
  }
  void Restart() override {
    sorter_ = Sorter();
    state_.assign(L.cases.size(), {});
    for (size_t k = 0; k < L.cases.size(); ++k) Home(k);
    carried_ = -1;
    tag_ = false;
    torn_ = -1;
    tone_ = 0;
    up_ = clock_ = 0;
    crossed_ = 0;
    out_ = false;
    const P2 q = L.rail.At(-kRailLong + 6.5, 0), f = L.rail.U();
    walker_.Put({q.x, 0, q.z}, std::atan2(-f.x, -f.z));
    walker_.lift = -.03;
    cues.clear();
    say.clear();
    Loose();
  }
  void Stand(V3 soles, double yaw, double lift) override { walker_.Put(soles, yaw); walker_.lift = lift; Loose(); }
  uint64_t Print() const override { return PrintOf(L); }

  // ---------------------------------------------------------------------------------------------- what is seen
  // parts: the two storeys, stairs, bridges, what stands still about the belts, the floors that carry, what is outside
  int Parts() const override { return chunks_[0] + chunks_[1] + stairs_ + gates_ + mesh::kBeltParts + walks_ + mesh::kOutdoors; }
  void Wanted(std::vector<Want>& out) const override {
    const P2 q = Flat(walker_.at);
    const double y = walker_.at.y;
    const int gate = y > kUp * .8 ? GateAt(L, q) : -1, storey = y > kUp * .55 ? 1 : 0;
    int base[7] = {0, chunks_[0], chunks_[0] + chunks_[1], stairs_, gates_, mesh::kBeltParts, walks_};
    for (int k = 3; k < 7; ++k) base[k] += base[k - 1];
    std::vector<P2> ends[2];
    for (int k = 0; k < stairs_; ++k) {
      const Stairs& s = L.stairs[static_cast<size_t>(k)];
      const P2 o = s.Of(q);
      const double d = std::hypot(std::max(0.0, std::max(-o.x, o.x - kStairsLong)), std::max(0.0, std::fabs(o.z) - s.wide / 2));
      if (d > 58) continue;
      out.push_back({base[2] + k, 0, {}, d + .1, false});
      if (d < 15) { ends[0].push_back(s.foot); ends[1].push_back(s.At(kStairsLong, 0)); }
    }
    const auto chunks = [&](int s, P2 from, double near, double far, double more, bool asleep) {
      const plan::Plan& m = L.storeys[s].map;
      for (int k : m.Around(from, near, far)) {
        const plan::Chunk& c = m.chunks[static_cast<size_t>(k)];
        const double d = std::hypot(std::max(0.0, std::max(c.x0 - from.x, from.x - c.x1)), std::max(0.0, std::max(c.z0 - from.z, from.z - c.z1)));
        out.push_back({base[s] + k, 0, {}, d + more, asleep});
      }
    };
    const bool shut = gate >= 0; // nothing but the bridge is seen from its middle; what lies before the gate stays up all the same
    chunks(storey, shut ? L.gates[static_cast<size_t>(gate)].At(-1, 0) : q, kNear, storey ? kSight : 90, shut ? 4 : 0, false);
    for (P2 p : ends[1 - storey]) chunks(1 - storey, p, 14, 30, 6, false);
    // on a belt, or beside one, what it leads to
    for (int k = 0; k < mesh::kBeltParts; ++k) {
      double reach = 0;
      int at = 0;
      const P2 p = mesh::BeltPartAt(L, k, &reach, &at);
      const double d = std::max(0.0, plan::Length(p - q) - reach);
      if (at != storey && d > 26) continue;
      if (d < (at ? 120 : 80)) out.push_back({base[4] + k, 0, {}, d + .2, false});
    }
    for (const Chute& c : L.chutes) {
      const double d = plan::Length(c.At(kChuteLong / 2, 0) - q);
      if (d > 24) continue;
      chunks(1 - storey, storey ? P2{c.at.x, L.sort[1] + 1} : P2{c.at.x, L.hall[3] - 1}, 12, 40, 8, false);
    }
    // what is behind the gate one is going to: ready, with its own light
    int to = -1;
    if (storey) {
      double least = 17;
      for (int k = 0; k < gates_; ++k) { const double d = k == gate ? 0 : plan::Length(L.gates[static_cast<size_t>(k)].at - q); if (d < least) { least = d; to = k; } }
      for (int k = 0; k < gates_; ++k) {
        const double d = plan::Length(L.gates[static_cast<size_t>(k)].at - q);
        if (d < 60) out.push_back({base[3] + k, 0, {}, k == gate ? 0 : d, false});
      }
    }
    if (to >= 0) {
      const int other = L.gates[static_cast<size_t>(to)].to;
      const P2 g = L.gates[static_cast<size_t>(other)].at;
      const double d = plan::Length(L.gates[static_cast<size_t>(to)].at - q);
      if (plan::Length(g - q) > 60) out.push_back({base[3] + other, 0, {}, 3 + d, true});
      if (plan::Length(g - q) > kSight - 10) chunks(1, L.gates[static_cast<size_t>(other)].At(-1, 0), 22, kAhead - 2, 12 + d, true);
    }
    for (int k = 0; k < walks_; ++k) { const Moving& m = L.walks[static_cast<size_t>(k)]; const double d = plan::SegmentDistance(q, m.a, m.b); if (storey && d < 110) out.push_back({base[5] + k, 0, {}, d + .2, false}); }
    if (storey && !shut) for (int k = 0; k < mesh::kOutdoors; ++k) {
      if (!mesh::OutAny(L, k)) continue;
      const P2 a = mesh::OutCorner(k);
      const double d = std::hypot(std::max(0.0, std::max(a.x - q.x, q.x - a.x - mesh::kOutEach)), std::max(0.0, std::max(a.z - q.z, q.z - a.z - mesh::kOutEach)));
      if (d < 115) out.push_back({base[6] + k, 0, {}, d + 14, false});
    }
    // the same thing once, and as near as it was asked for
    std::sort(out.begin(), out.end(), [](const Want& a, const Want& b) { return a.part != b.part ? a.part < b.part : a.asleep != b.asleep ? b.asleep : a.gap < b.gap; });
    out.erase(std::unique(out.begin(), out.end(), [](const Want& a, const Want& b) { return a.part == b.part; }), out.end());
  }
  int LookOf(const Want& w) const override {
    int k = w.part - chunks_[0];
    P2 mid;
    if (k < 0) return 0;
    if (k < chunks_[1]) { const plan::Chunk& c = L.storeys[1].map.chunks[static_cast<size_t>(k)]; mid = {(c.x0 + c.x1) / 2, (c.z0 + c.z1) / 2}; }
    else if ((k -= chunks_[1]) < stairs_) mid = L.stairs[static_cast<size_t>(k)].At(kStairsLong, 0);
    else if ((k -= stairs_) < gates_) return 0;
    else if ((k -= gates_) < mesh::kBeltParts) { if (k < kLines || k >= 2 * kLines) return 0; mid = {L.belts.in[k - kLines].p[0].x, L.hall[3]}; }
    else if ((k -= mesh::kBeltParts) < walks_) mid = (L.walks[static_cast<size_t>(k)].a + L.walks[static_cast<size_t>(k)].b) * .5;
    else return tone_;
    return ToneAt(mid);
  }
  Piece Part(int part, int look) const override {
    mesh::Shining how;
    how.lens = kLens;
    how.more = {1.5, 1.5, 1.45};
    int k = part;
    if (k < chunks_[0] + chunks_[1]) {
      const int s = k >= chunks_[0] ? 1 : 0;
      if (s) k -= chunks_[0];
      Piece p = std::move(mesh::BuildPortChunk(L, s, k).main);
      mesh::Shine(p, field_[s ? look : 0], how, {0, -s * kUp, 0});
      if (s) Lift(p, kUp);
      mesh::Glow(p, kLens * .9);
      return p;
    }
    k -= chunks_[0] + chunks_[1];
    Piece p;
    if (k < stairs_) p = mesh::BuildPortStairs(L, k);
    else if ((k -= stairs_) < gates_) { p = bridge_; const Gate& g = L.gates[static_cast<size_t>(k)]; Set(p, g.at, g.turn); Lift(p, kUp); return p; }
    else if ((k -= gates_) < mesh::kBeltParts) p = mesh::BuildBeltPart(L, k);
    else if ((k -= mesh::kBeltParts) < walks_) p = mesh::BuildWalk(L, k);
    else { p = mesh::BuildOutside(L, k - walks_, look); mesh::Glow(p, kSkyLight); return p; }
    mesh::Shine(p, field_[look], how);
    mesh::Glow(p, kLens * .9);
    return p;
  }

  // what moves: belts, shutters, the arm, the reader's lamps, cases, bags, and what one carries
  int Movers() const override { return static_cast<int>(runners_.size() + L.shutters.size() + 2 + L.cases.size()) + kSlots + 2; }
  Moved MoverAt(int i) const override {
    Moved m;
    m.piece = -1; // unless it is near enough
    const P2 q = Flat(walker_.at);
    const double y = walker_.at.y;
    const int storey = y > kUp * .55 ? 1 : 0;
    const auto far = [&](P2 p, double reach, int at) { const double d = plan::Length(p - q) - reach; return d > (at == storey ? 70 : 24); };
    const int runs = static_cast<int>(runners_.size());
    if (i < runs) {
      const mesh::Runner& r = runners_[static_cast<size_t>(i)];
      if (far(r.mid, r.reach, r.storey)) return m;
      m.piece = i;
      const double gone = r.walk >= 0 ? sorter_.turned * kWalkSpeed / kBeltSpeed : sorter_.turned, t = std::fmod(gone, r.step) / r.step;
      m.at = r.at;
      if (r.round) { const double a = t * r.pitch; m.x = {std::cos(a), 0, std::sin(a)}; m.z = {-std::sin(a), 0, std::cos(a)}; }
      else if (r.loop >= 0) {
        const port::Loop& o = L.belts.loops[r.loop];
        const double s = r.joint - r.step / 2 + t * r.step;
        m.at = o.On(s); // half way round the bend and half straight, as its neighbours are
        const V3 w = o.Way(s);
        m.at.y = kRoundHigh;
        m.x = {w.x, 0, w.z};
        m.z = {-w.z, 0, w.x};
      } else m.at = m.at + r.way * (t * r.pitch);
      if (r.storey && tone_) m.light = Ratio(L.cases.size() + static_cast<size_t>(i));
      return m;
    }
    i -= runs;
    if (i < static_cast<int>(L.shutters.size())) {
      const Shutter& s = L.shutters[static_cast<size_t>(i)];
      if (far(s.at, 0, s.storey) || up_ >= 1) return m;
      m.piece = runs + i;
      m.at = {s.at.x, s.storey * kUp + s.foot + (s.high - s.foot) * Raised(), s.at.z};
      return m;
    }
    i -= static_cast<int>(L.shutters.size());
    const double part = L.belts.feed.p.back().x, line = L.belts.feed.p.back().z;
    if (i < 2) {
      if (far({part, line}, 0, 0)) return m;
      if (!i) { const double a = Arm(); m.piece = kPaddle(); m.at = {part - .1, 0, line - .68}; m.x = {std::cos(a), 0, std::sin(a)}; m.z = {-std::sin(a), 0, std::cos(a)}; }
      else { m.piece = kPaddle() + 1 + (sorter_.lit < kFlash ? sorter_.light : 0); m.at = {part - kReader, 0, line}; }
      return m;
    }
    i -= 2;
    if (i < static_cast<int>(L.cases.size())) {
      const Own& c = state_[static_cast<size_t>(i)];
      if (c.where != Where::Home && c.where != Where::Put) return m;
      if (far(Flat(c.at), 0, c.at.y > 3 ? 1 : 0)) return m;
      m.piece = kBag() + L.cases[static_cast<size_t>(i)].look % mesh::kBagLooks * 2 + (c.tag ? 1 : 0);
      m.at = c.at;
      m.x = {std::cos(c.turn), 0, std::sin(c.turn)};
      m.z = {-std::sin(c.turn), 0, std::cos(c.turn)};
      m.light = c.light * (1 / kBaked);
      if (c.at.y > 3 && tone_) m.light = Times(m.light, Ratio(static_cast<size_t>(i)));
      return m;
    }
    i -= static_cast<int>(L.cases.size());
    if (i < kSlots) {
      if (i >= static_cast<int>(sorter_.bags.size())) return m;
      const Bag& b = sorter_.bags[static_cast<size_t>(i)];
      const V3 at = Sorter::Where(L.belts, b);
      if (far(Flat(at), 0, at.y > 3 ? 1 : 0)) return m;
      const int look = b.look % mesh::kBagLooks;
      m.piece = kBag() + look * 2 + (b.tag ? 1 : 0);
      V3 way = Sorter::Heading(L.belts, b);
      const V3 side = drift::Unit(drift::Cross({0, 1, 0}, way)), over = drift::Cross(way, side);
      const double lies = mesh::BagLies(look), more = b.line >= kRound ? .02 : 0;
      if (lies > 0) { m.x = over; m.y = way; m.z = drift::Cross(m.x, m.y); m.at = at + over * (lies + more) - way * .3; }
      else { const double off = Hash01(b.look, 3, 7) - .5; m.x = drift::Unit(way + side * off * .7); m.y = over; m.z = drift::Cross(m.x, m.y); m.at = at + over * more; }
      m.light = LightOn(b) * (1 / kBaked);
      return m;
    }
    i -= kSlots;
    const V3 f = walker_.Flat(), r{-f.z, 0, f.x};
    if (!i) { // what one carries hangs beside one
      if (carried_ < 0) return m;
      const Own& c = state_[static_cast<size_t>(carried_)];
      m.piece = kBag() + L.cases[static_cast<size_t>(carried_)].look % mesh::kBagLooks * 2 + (c.tag ? 1 : 0);
      const V3 e = walker_.Eye();
      m.at = V3{e.x, e.y - 1.30, e.z} + f * .74 + r * .47;
      m.z = f; m.x = r * -1; // its narrow side ahead
      m.light = here_ * (1 / kBaked);
      return m;
    }
    if (!tag_) return m;
    m.piece = kTagPiece();
    const V3 look = walker_.Fore(), over = walker_.Up(), right = drift::Cross(look, over);
    m.at = walker_.Eye() + look * .46 - right * .30 - over * .245;
    m.x = drift::Unit(right * .86 + look * .5);
    m.y = over;
    m.z = drift::Cross(m.x, m.y);
    m.light = here_ * (1 / kBaked);
    return m;
  }
  int Pieces() const override { return kTagPiece() + 1; }
  Piece PieceOf(int k) const override {
    const int runs = static_cast<int>(runners_.size()), shut = static_cast<int>(L.shutters.size());
    mesh::Shining how;
    how.lens = kLens;
    how.more = {1.5, 1.5, 1.45};
    Piece p;
    if (k < runs) {
      const mesh::Runner& r = runners_[static_cast<size_t>(k)];
      p = mesh::BuildRunner(L, k);
      if (r.loop >= 0) { mesh::ShineEvenly(p, lit_[kRound + r.loop][static_cast<size_t>(r.joint / kLitEach)], kLens); return p; }
      mesh::Shine(p, field_[0], how, r.at * -1);
      return p;
    }
    k -= runs;
    if (k < shut) {
      const Shutter& s = L.shutters[static_cast<size_t>(k)];
      p = mesh::BuildShutter(s.wide, s.high - s.foot);
      Set(p, {0, 0}, s.turn - kPi / 2);
      mesh::Shine(p, field_[0], how, V3{s.at.x, s.storey * kUp + s.foot, s.at.z} * -1);
      mesh::Glow(p, kLens * .9);
      return p;
    }
    k -= shut;
    if (k < 4) {
      p = k ? mesh::BuildReaderLamps(k - 1) : mesh::BuildPaddle();
      mesh::ShineEvenly(p, LightOn({kFeed, L.belts.feed.Long() - (k ? kReader : 0), false, 0, -1}), kLens);
      mesh::Glow(p, kLens * .9);
      return p;
    }
    k -= 4;
    if (k < mesh::kBagLooks * 2) p = mesh::BuildBag(k / 2, k % 2 > 0); else p = mesh::BuildTag();
    mesh::ShineEvenly(p, {kBaked, kBaked, kBaked}, kLens);
    return p;
  }
  Air AirNow() const override {
    Air a;
    const double t = Smooth((walker_.at.y - .6) / (kUp - 1.4));
    const glow::V3 s = mesh::SkyOf(tone_);
    a.mist = V3{4.6, 4.6, 4.4} * (1 - t) + V3{s.x, s.y, s.z} * (kSkyLight * t);
    a.per = .012 + .008 * t;
    a.clear = 26;
    a.exposure = 5.75; // white walls, and the day comes in by whole walls of glass
    return a;
  }
  View ViewNow() const override { return {walker_.Eye(), walker_.Fore(), walker_.Up()}; }

  // ---------------------------------------------------------------------------------------------- what happens
  void Step(const Wish& w, double dt) override {
    clock_ += dt;
    if (sorter_.on && up_ < 1) up_ = std::min(1.0, up_ + dt / kRising);
    const double rider = Rider();
    const Sorter::Seen seen = sorter_.Step(L.belts, dt, rider, tag_);
    const V3 gate{L.belts.feed.p.back().x - kReader, 2.6, L.belts.feed.p.back().z};
    if (seen.good) Sound("ReaderGood", gate, false, .7f, 1);
    if (seen.bad) Sound("ReaderBad", gate, false, .7f, 1);
    for (int k : seen.gone) state_[static_cast<size_t>(k)].where = Where::Away;
    for (int k : seen.off) state_[static_cast<size_t>(k)].where = Where::Away;
    for (size_t k = 0; k < state_.size(); ++k) if (state_[k].where == Where::Away && Unseen(L.cases[k])) Home(k); // it stands there again
    Flaps_();
    Loose();
    const int was = walker_.on;
    walker_.Step(town_, w, dt, [&](int tag) { return Carry(tag); });
    if (walker_.stepped || (walker_.landed && walker_.landing > 1.5)) Tread();
    if (walker_.on != was && walker_.on >= 0 && walker_.on < kCross && was < 0 && sorter_.on) Sound("CaseDown", walker_.at, true, .35f, .7f);
    // half way over a bridge one is in the other gate's
    const P2 q = Flat(walker_.at);
    const int at = walker_.at.y > kUp * .8 ? GateAt(L, q) : -1;
    if (at >= 0) {
      const Gate& g = L.gates[static_cast<size_t>(at)];
      const P2 o = g.Of(q);
      if (o.z > kMidV || (o.x > kBridgeOut + .02 && o.z > kBridgeHalf)) {
        double turn = 0;
        const P2 to = Across(L, at, q, &turn);
        walker_.at.x = to.x;
        walker_.at.z = to.z;
        walker_.yaw -= turn;
        const double c = std::cos(turn), n = std::sin(turn);
        walker_.vel = {walker_.vel.x * c - walker_.vel.z * n, walker_.vel.y, walker_.vel.x * n + walker_.vel.z * c};
        tone_ = (tone_ + (g.first ? 1 : kTones - 1)) % kTones;
        ++crossed_;
        Loose();
      }
    }
    // the light on what one carries follows a little behind
    const V3 now = Around();
    here_ = here_ + (now - here_) * std::min(1.0, dt * 4);
    if (walker_.on == kOut) {
      const double s = L.belts.out.Near(q, nullptr);
      if (tag_ && s > kGone) out_ = true;
      else if (!tag_ && s > L.belts.out.Long() - 1.2) { // it slipped by, and comes round again
        const V3 to = L.belts.loops[0].On(.6);
        walker_.Put({to.x, kRoundHigh, to.z}, kPi);
        Loose();
      }
    }
  }
  std::string Hint() const override {
    if (carried_ >= 0) { double s, aside; return NearBelt(&s, &aside) >= 0 ? "put it on the belt" : Room(nullptr) ? "set it down" : ""; }
    if (!tag_ && TagAt() != -1) return "tear off the tag";
    return CaseAt() >= 0 ? "take the case" : "";
  }
  void Use() override {
    if (carried_ >= 0) { PutDown(); return; }
    if (!tag_) {
      const int k = TagAt();
      if (k != -1) {
        if (k >= 0) state_[static_cast<size_t>(k)].tag = false; else { Bag& b = sorter_.bags[static_cast<size_t>(-2 - k)]; b.tag = false; if (b.own >= 0) state_[static_cast<size_t>(b.own)].tag = false; }
        torn_ = (k >= 0 ? L.cases[static_cast<size_t>(k)].look : sorter_.bags[static_cast<size_t>(-2 - k)].look) % mesh::kBagLooks;
        tag_ = true;
        Sound("TagTear", walker_.Eye(), true, .7f, 1);
        say = "There is nothing on it. It sticks to your sleeve.";
        return;
      }
    }
    const int k = CaseAt();
    if (k < 0) return;
    state_[static_cast<size_t>(k)].where = Where::Carried;
    carried_ = k;
    Sound("CaseUp", walker_.at, true, .6f, 1);
    Loose();
  }
  bool WayOutOpen() const override { return tag_ && sorter_.on; }
  bool PastWayOut() const override { return out_; }
  int Deed() const override { return std::max(0, torn_); }
  void Hear(std::vector<Loop>& out) const override {
    out.clear();
    const bool above = walker_.at.y > 3;
    const P2 q = Flat(walker_.at);
    out.push_back({"AirportLoop", {}, true, above ? .46f : .20f, above ? 1.f : .84f});
    out.push_back({"HumLoop", {}, true, above ? .05f : .17f, .98f});
    double belt = 1e9, walk = 1e9;
    if (sorter_.on) {
      for (int k = 0; k < kRound + 3; ++k) { double off = 0; const double s = Near(k, q, &off); if (std::fabs(On(k, s).y - walker_.at.y) < 3.2) belt = std::min(belt, off); }
      if (above) for (const Moving& m : L.walks) walk = std::min(walk, plan::SegmentDistance(q, m.a, m.b));
    }
    const double start = Smooth(up_ * kRising / 1.8);
    out.push_back({"BeltLoop", {}, true, static_cast<float>(belt > 60 ? 0 : .62 * start / (1 + belt * .16)), static_cast<float>(.70 + .30 * start)});
    out.push_back({"WalkLoop", {}, true, static_cast<float>(walk > 50 ? 0 : .42 * start / (1 + walk * .2)), 1.f});
  }
  std::string Doing() const override {
    static const char* const places[] = {"passage", "check-in hall", "long hall", "pier", "security", "lounge", "shop", "office", "staff", "store", "washroom", "plant", "doorway", "stairs", "bridge", "duct", "railway hall", "lift lobby", "sorting", "baggage claim"};
    const int s = walker_.at.y > 3 ? 1 : 0, k = L.storeys[s].map.TopAt(Flat(walker_.at));
    std::string out = k < 0 ? "?" : places[std::min(static_cast<int>(sizeof places / sizeof *places) - 1, L.storeys[s].map.shapes[static_cast<size_t>(k)].kind)];
    out += ", light " + std::to_string(tone_) + (sorter_.on ? ", belts on, " + std::to_string(sorter_.bags.size()) + " bags" : ", belts off");
    if (tag_) out += ", tagged";
    if (carried_ >= 0) out += ", carrying " + std::to_string(carried_);
    return out;
  }

  void Save(std::vector<double>& to) const override {
    to = {1, walker_.at.x, walker_.at.y, walker_.at.z, walker_.yaw, walker_.lift, static_cast<double>(tone_), static_cast<double>(torn_ + 1), static_cast<double>(carried_), static_cast<double>(sorter_.on), up_, sorter_.arm, sorter_.wait, static_cast<double>(sorter_.come), static_cast<double>(crossed_), static_cast<double>(state_.size()), static_cast<double>(sorter_.bags.size())};
    for (const Own& c : state_) { to.push_back(static_cast<double>(static_cast<int>(c.where))); to.push_back(static_cast<double>(c.tag)); for (double x : {c.at.x, c.at.y, c.at.z, c.turn}) to.push_back(x); }
    for (const Bag& b : sorter_.bags) for (double x : {static_cast<double>(b.line), b.s, static_cast<double>(b.tag), static_cast<double>(b.look), static_cast<double>(b.own), b.aside}) to.push_back(x);
  }
  bool Load(const std::vector<double>& v) override {
    constexpr size_t kHead = 17, kOwn = 6, kEach = 6;
    if (v.size() < kHead || v[0] != 1) return false;
    for (double x : v) if (!std::isfinite(x) || std::fabs(x) > 1e9) return false;
    const size_t cases = L.cases.size(), bags = static_cast<size_t>(std::max(0.0, v[16]));
    if (v[15] != static_cast<double>(cases) || bags > static_cast<size_t>(kSlots) || v.size() != kHead + cases * kOwn + bags * kEach) return false;
    const int carried = static_cast<int>(v[8]);
    if (carried < -1 || carried >= static_cast<int>(cases) || v[6] < 0 || v[6] >= kTones) return false;
    std::vector<Own> own(cases);
    for (size_t k = 0; k < cases; ++k) {
      const double* a = &v[kHead + k * kOwn];
      if (a[0] < 0 || a[0] > static_cast<double>(static_cast<int>(Where::Away))) return false;
      own[k] = {static_cast<Where>(static_cast<int>(a[0])), a[1] > .5, {a[2], a[3], a[4]}, a[5], {}};
      if ((own[k].where == Where::Carried) != (static_cast<int>(k) == carried)) return false;
    }
    std::vector<Bag> on(bags);
    std::vector<uint8_t> has(cases, 0);
    for (size_t k = 0; k < bags; ++k) {
      const double* a = &v[kHead + cases * kOwn + k * kEach];
      Bag& b = on[k];
      b.line = static_cast<int>(a[0]);
      if (b.line < 0 || b.line >= kRound + 3) return false;
      b.s = std::max(0.0, std::min(LineLong(b.line), a[1]));
      b.tag = a[2] > .5;
      b.look = static_cast<int>(a[3]);
      b.own = static_cast<int>(a[4]);
      b.aside = b.line < kLines ? std::max(-2.5, std::min(2.5, a[5])) : 0;
      if (b.look < 0 || b.own < -1 || b.own >= static_cast<int>(cases)) return false;
      if (b.own >= 0) { if (own[static_cast<size_t>(b.own)].where != Where::Belt || has[static_cast<size_t>(b.own)]++) return false; }
    }
    for (size_t k = 0; k < cases; ++k) if (own[k].where == Where::Belt && !has[k]) return false;
    Restart();
    state_ = own;
    for (size_t k = 0; k < cases; ++k) { if (state_[k].where == Where::Home) { const bool tag = state_[k].tag; Home(k); state_[k].tag = tag; } else state_[k].light = LightAt(state_[k].at); }
    carried_ = carried;
    tone_ = static_cast<int>(v[6]);
    tag_ = v[7] > .5;
    torn_ = std::max(-1, std::min(mesh::kBagLooks, static_cast<int>(v[7])) - 1);
    sorter_.on = v[9] > .5;
    sorter_.bags = on;
    sorter_.arm = std::max(0.0, std::min(1.0, v[11]));
    sorter_.wait = std::max(0.0, std::min(kFeedEvery, v[12]));
    sorter_.come = std::max(0, static_cast<int>(v[13]));
    up_ = std::max(0.0, std::min(1.0, v[10]));
    crossed_ = static_cast<int>(v[14]);
    walker_.Put({v[1], v[2], v[3]}, v[4]);
    walker_.lift = v[5];
    here_ = Around();
    Loose();
    if (town_.Under(v[1], v[3], .1, v[2] + .3, nullptr, .8) < -1e8) Restart(); // nowhere to stand: from the start
    return true;
  }
  void Pace(double walk, double run, double careful) override { walker_.walkSpeed = walk; walker_.runSpeed = run; walker_.carefulSpeed = careful; }

private:
  static constexpr double kLens = 62, kLitEach = 1.5;
  enum class Where : int { Home, Put, Carried, Belt, Away };
  struct Own { Where where = Where::Home; bool tag = false; V3 at; double turn = 0; V3 light; };
  Level L;
  foot::Ground town_;
  glow::Field field_[kTones];
  std::vector<V3> lit_[kLines + 6 + kTones]; // every kLitEach m of each belt; then for each light outside: at the cases and at the runners
  std::vector<mesh::Runner> runners_;
  Piece bridge_;
  foot::Walker walker_;
  Sorter sorter_;
  std::vector<Own> state_;
  int carried_ = -1, tone_ = 0, crossed_ = 0;
  int torn_ = -1; // the look of the case it was on
  bool tag_ = false, out_ = false;
  double up_ = 0, clock_ = 0;
  V3 here_{20, 20, 19};
  int chunks_[2] = {0, 0}, stairs_ = 0, gates_ = 0, walks_ = 0;

  int kPaddle() const { return static_cast<int>(runners_.size() + L.shutters.size()); }
  int kBag() const { return kPaddle() + 4; }
  int kTagPiece() const { return kBag() + mesh::kBagLooks * 2; }
  void Sound(const char* name, V3 at, bool here, float volume, float pitch) { cues.push_back({name, at, here, volume, pitch}); }
  double Raised() const { return Smooth(up_); }
  double Arm() const { return 1.03 * Smooth(sorter_.arm); }

  // ---- the belts by their numbers
  const Line& LineOf(int k) const { return k == kBack ? L.belts.back : k == kOut ? L.belts.out : k == kFeed ? L.belts.feed : L.belts.in[k]; }
  double LineLong(int k) const { return k >= kRound ? port::Loop::kAround : LineOf(k).Long(); }
  V3 On(int k, double s) const { return k >= kRound ? L.belts.loops[k - kRound].On(s) : LineOf(k).On(s); }
  double Near(int k, P2 q, double* off) const { return k >= kRound ? L.belts.loops[k - kRound].Near(q, off) : LineOf(k).Near(q, off); }
  V3 Carry(int tag) const {
    if (!sorter_.on || tag < 0) return {};
    if (tag >= kWalks) { const Moving& m = L.walks[static_cast<size_t>(tag - kWalks)]; const P2 e = plan::Unit(m.b - m.a); return {e.x * kWalkSpeed, 0, e.z * kWalkSpeed}; }
    if (tag == kCross) return sorter_.arm > .5 ? V3{.12, 0, kBeltSpeed} : V3{kBeltSpeed, 0, 0};
    const double s = Near(tag, Flat(walker_.at), nullptr);
    const V3 w = tag >= kRound ? L.belts.loops[tag - kRound].Way(s) : LineOf(tag).Way(s), off = On(tag, s) - walker_.at;
    // it dips a little in its middle: whoever stands still is not carried against the side of an opening
    const double in = std::hypot(off.x, off.z), back = in > .12 ? std::min(.45, in * 1.3) / in : 0;
    return {w.x * kBeltSpeed + off.x * back, 0, w.z * kBeltSpeed + off.z * back};
  }
  /** m before the parting, for whoever stands on the way there. */
  double Rider() const {
    if (walker_.on < 0 || walker_.on > kFeed) return 1e9;
    const Line& l = LineOf(walker_.on);
    return l.Long() - l.Near(Flat(walker_.at), nullptr);
  }

  // ---- light
  static V3 Fall(glow::Probes& near, V3 p) {
    V3 sum;
    static const V3 way[] = {{0, 1, 0}, {0, 1, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    for (V3 n : way) sum = sum + (near.field.Direct(p, n) + near.At(p, n)) * (1 / 6.0);
    return sum + V3{1.5, 1.5, 1.45};
  }
  V3 LightAt(V3 p) const { glow::Probes near(field_[0]); near.rays = 24; return Fall(near, p + V3{0, .4, 0}); }
  V3 LightOn(const Bag& b) const {
    const std::vector<V3>& a = lit_[b.line];
    const double t = b.s / kLitEach;
    const size_t k = std::min(a.size() - 2, static_cast<size_t>(std::max(0.0, t)));
    const double f = std::max(0.0, std::min(1.0, t - static_cast<double>(k)));
    return a[k] * (1 - f) + a[k + 1] * f;
  }
  /** What the light outside does to something, against how it is at first. */
  V3 Ratio(size_t k) const {
    const V3 a = lit_[kLines + 6][k], b = lit_[kLines + 6 + tone_][k];
    return {b.x / std::max(1.0, a.x), b.y / std::max(1.0, a.y), b.z / std::max(1.0, a.z)};
  }
  /** Roughly, where one stands: by the lamps that can be seen from there. */
  V3 Around() const {
    const glow::Field& f = field_[walker_.at.y > 3 ? tone_ : 0];
    const V3 p = walker_.at + V3{0, 1, 0};
    V3 sum;
    for (V3 n : {V3{0, 1, 0}, V3{1, 0, 0}, V3{-1, 0, 0}, V3{0, 0, 1}, V3{0, 0, -1}}) sum = sum + f.Direct(p, n) * .22;
    return sum * 1.25 + V3{3, 3, 2.9};
  }
  /** Which of the lights is outside there now: the one that is here, but round the gate that one is about to come out of. */
  int ToneAt(P2 p) const {
    if (walker_.at.y < kUp * .8) return tone_;
    const P2 q = Flat(walker_.at);
    if (plan::Length(p - q) < kSight - 30) return tone_;
    const int in = GateAt(L, q);
    double least = 17;
    int to = in;
    if (in < 0) for (int k = 0; k < gates_; ++k) { const double d = plan::Length(L.gates[static_cast<size_t>(k)].at - q); if (d < least) { least = d; to = k; } }
    if (to < 0) return tone_;
    const Gate& g = L.gates[static_cast<size_t>(to)];
    if (plan::Length(L.gates[static_cast<size_t>(g.to)].at - p) > kAhead + 20) return tone_;
    return (tone_ + (g.first ? 1 : kTones - 1)) % kTones;
  }
  static void Lift(Piece& p, double up) { for (mesh::Buffer& b : p.surf) for (size_t j = 0; j < b.Verts(); ++j) b.pos[j * 3 + 1] += static_cast<float>(up); }
  /** Turn it from +x towards +z, and put it there. */
  static void Set(Piece& p, P2 at, double turn) {
    const double c = std::cos(turn), n = std::sin(turn);
    for (mesh::Buffer& b : p.surf) for (size_t j = 0; j < b.Verts(); ++j) {
      const double x = b.pos[j * 3], z = b.pos[j * 3 + 2], u = b.nrm[j * 3], w = b.nrm[j * 3 + 2];
      b.pos[j * 3] = static_cast<float>(at.x + x * c - z * n);
      b.pos[j * 3 + 2] = static_cast<float>(at.z + x * n + z * c);
      b.nrm[j * 3] = static_cast<float>(u * c - w * n);
      b.nrm[j * 3 + 2] = static_cast<float>(u * n + w * c);
      if (b.way.empty()) continue;
      const double p2 = b.way[j * 3], q = b.way[j * 3 + 2]; // once lit, the light turns with it
      b.way[j * 3] = static_cast<float>(p2 * c - q * n);
      b.way[j * 3 + 2] = static_cast<float>(p2 * n + q * c);
    }
  }

  // ---- cases
  void Home(size_t k) { const Case& c = L.cases[k]; state_[k] = {Where::Home, c.tag, {c.at.x, c.storey * kUp, c.at.z}, c.turn, k < lit_[kLines + 6].size() ? lit_[kLines + 6][k] : V3{20, 20, 20}}; }
  bool Unseen(const Case& c) const {
    const V3 d = V3{c.at.x, c.storey * kUp + .3, c.at.z} - walker_.Eye();
    const double l = drift::Length(d);
    if (l > 60 || std::fabs(d.y) > 3) return true;
    return l > 9 && drift::Dot(d, walker_.Fore()) < 0;
  }
  /** Is it in reach, and looked at? How well, 0 for not. */
  double Looked(V3 at) const {
    const V3 d = at - walker_.Eye();
    const double l = drift::Length(d);
    if (l > kReach + .5 || std::hypot(d.x, d.z) > kReach) return 0;
    const double k = drift::Dot(d, walker_.Fore()) / l;
    return k > .80 ? k : 0;
  }
  int CaseAt() const {
    int best = -1;
    double most = 0;
    for (size_t k = 0; k < state_.size(); ++k) {
      if (state_[k].where != Where::Home && state_[k].where != Where::Put) continue;
      const double g = Looked(state_[k].at + V3{0, .45, 0});
      if (g > most && town_.Ray(walker_.Eye(), drift::Unit(state_[k].at + V3{0, .5, 0} - walker_.Eye()), 3, nullptr) > drift::Length(state_[k].at + V3{0, .5, 0} - walker_.Eye()) - .4) { most = g; best = static_cast<int>(k); }
    }
    return best;
  }
  /** What has a tag within reach: a case, or -2 - the number of a bag on a belt; -1 for nothing. */
  int TagAt() const {
    const int k = CaseAt();
    if (k >= 0 && state_[static_cast<size_t>(k)].tag) return k;
    int best = -1;
    double most = 0;
    for (size_t j = 0; j < sorter_.bags.size(); ++j) {
      if (!sorter_.bags[j].tag) continue;
      const double g = Looked(Sorter::Where(L.belts, sorter_.bags[j]) + V3{0, .15, 0});
      if (g > most) { most = g; best = -2 - static_cast<int>(j); }
    }
    return best;
  }
  /** The belt one could put something on from here: where on it. */
  int NearBelt(double* s, double* aside) const {
    const V3 e = walker_.at + walker_.Flat() * .7;
    *aside = 0;
    if (walker_.at.y > kUp - .5) for (const Desk& d : L.desks) { // from before a desk it goes on to the plate there
      const double x = L.belts.in[d.island].p[0].x, side = d.at.x > x ? 1 : -1, off = (walker_.at.x - x) * side;
      if (std::fabs(e.z - d.at.z) > .75 || off < 1.7 || off > 3.9 || (e.x - x) * side > off + .1) continue;
      *s = L.belts.in[d.island].Near({x, d.at.z}, nullptr);
      *aside = side * 1.95;
      return d.island;
    }
    int best = -1;
    double least = kReach - .5;
    for (int k = 0; k < kRound + 3; ++k) {
      if (k == kOut || k == kBack) continue;
      double off = 0;
      const double at = Near(k, Flat(e), &off);
      const V3 p = On(k, at);
      if (off >= least || std::fabs(p.y - walker_.at.y) > .9) continue;
      if (k < kLines && (at > LineOf(k).at[1] - .4 || at < .3)) continue;                  // not down the chute
      if (k == kFeed && (at > LineOf(k).Long() - kCaged - .5 || p.x < L.sort[0] + .5)) continue;
      if (k >= kRound && L.belts.loops[k - kRound].Behind(at)) continue;
      least = off;
      best = k;
      *s = at;
    }
    return best;
  }
  /** Somewhere before one to set it down. */
  bool Room(V3* to) const {
    const V3 f = walker_.Flat();
    for (double d : {.75, .6, .9}) {
      const V3 p = walker_.at + f * d;
      const double y = town_.Under(p.x, p.z, .12, walker_.at.y + .4, nullptr, 1);
      if (std::fabs(y - walker_.at.y) > .35) continue;
      bool clear = true;
      town_.Near(p.x, p.z, .24, y + .08, y + .7, [&](const Upright&, int) { clear = false; return false; });
      if (!clear) continue;
      if (to) *to = {p.x, y, p.z};
      return true;
    }
    return false;
  }
  void PutDown() {
    Own& c = state_[static_cast<size_t>(carried_)];
    double s = 0, aside = 0;
    const int belt = NearBelt(&s, &aside);
    if (belt >= 0 && sorter_.bags.size() + 4 < static_cast<size_t>(kSlots)) {
      Bag b;
      b.line = belt;
      b.s = s;
      b.tag = c.tag;
      b.look = L.cases[static_cast<size_t>(carried_)].look;
      b.own = carried_;
      b.aside = aside;
      sorter_.bags.push_back(b);
      c.where = Where::Belt;
      carried_ = -1;
      Sound("CaseDown", Sorter::Where(L.belts, b), false, .7f, .86f);
      if (!sorter_.on) { // everything begins to run, and what was shut goes up
        sorter_.on = true;
        Sound("BeltStart", walker_.at, true, .9f, 1);
        for (const Shutter& o : L.shutters) if (o.way) Sound("ShutterUp", {o.at.x, o.storey * kUp + 1.5, o.at.z}, false, 1, 1);
      }
      return;
    }
    V3 to;
    if (belt >= 0 || !Room(&to)) return;
    c.where = Where::Put;
    c.at = to;
    c.turn = std::atan2(-walker_.Flat().x, walker_.Flat().z);
    c.light = LightAt(to);
    carried_ = -1;
    Sound("CaseDown", to, true, .6f, 1);
    Loose();
  }

  // ---- sounds
  void Tread() {
    const float loud = .30f + .10f * static_cast<float>(std::min(2.0, drift::Length(V3{walker_.vel.x, 0, walker_.vel.z}) / 2)), pitch = .97f + .03f * static_cast<float>(walker_.steps % 4);
    if (walker_.on >= 0) { Sound("HullStep", walker_.at, true, loud * .7f, pitch * (walker_.on >= kWalks ? 1.3f : .8f)); return; }
    const int s = walker_.at.y > 3 ? 1 : 0, k = L.storeys[s].map.TopAt(Flat(walker_.at));
    const int kind = k < 0 ? static_cast<int>(Hall) : L.storeys[s].map.shapes[static_cast<size_t>(k)].kind;
    if (mesh::PortSoft(L, s, k)) Sound("CarpetStep", walker_.at, true, loud * .8f, pitch);
    else Sound("TileStep", walker_.at, true, loud, pitch * (kind == Bridge ? .78f : s ? 1.04f : .92f));
  }
  /** Rubber strips, when something goes through them close by. */
  void Flaps_() {
    if (!sorter_.on) return;
    for (const Bag& b : sorter_.bags) {
      if (b.line < kRound) continue;
      const V3 at = Sorter::Where(L.belts, b), way = Sorter::Heading(L.belts, b);
      for (double z : {L.sort[3], L.claim[1]}) if ((at.z - z) * (at.z - way.z * kBeltSpeed / 60 - z) <= 0 && std::fabs(way.z) > .5 && drift::Length(at - walker_.at) < 22) Sound("FlapBrush", at, false, .5f, .92f + .16f * static_cast<float>(Hash01(b.look, 1, 2)));
    }
  }

  // ---- what there is to stand on
  void Lay() {
    town_.Clear();
    std::vector<std::vector<Upright>> two(2);
    each(2, [&](int s) {
      std::vector<Upright>& out = two[static_cast<size_t>(s)];
      const plan::Plan& m = L.storeys[s].map;
      mesh::ChunkBuild c;
      for (const plan::Side& w : m.sides) if (!Open(L, s, w)) mesh::parts::WallSolid(c, m, w, 0);
      for (const plan::Prop& o : m.props) {
        if (o.kind == metro::Rope) continue;
        if (o.kind < 20) { mesh::ChunkBuild one; mesh::parts::PlantThing(one, o); c.solid.insert(c.solid.end(), one.solid.begin(), one.solid.end()); }
        else if (o.kind == port::Arch) for (double e : {-1.0, 1.0}) c.solid.push_back({o.x + std::cos(o.turn) * e * (o.w / 2 - .09), o.z + std::sin(o.turn) * e * (o.w / 2 - .09), o.turn, .09, o.d / 2, 0, o.h});
        else c.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, o.h});
      }
      out = c.solid;
      for (const plan::Shape& o : m.shapes) {
        if (o.solid || o.p.size() != 4 || (s && o.kind == Duct)) continue;
        const P2 a = o.p[0], b = o.p[1], d = o.p[3], mid = (b + d) * .5;
        out.push_back({mid.x, mid.z, std::atan2(b.z - a.z, b.x - a.x), plan::Length(b - a) / 2 + .02, plan::Length(d - a) / 2 + .02, -.2, 0});
      }
      for (Upright& u : out) { u.y0 += s * kUp; u.y1 += s * kUp; }
    });
    for (const auto& a : two) town_.Add(a);
    for (const Stairs& s : L.stairs) { std::vector<Upright> q; StairsSolids(s, q); town_.Add(q); }
    const auto box = [&](double x0, double z0, double x1, double z1, double y0, double y1, int tag) { if (x1 > x0 && z1 > z0) town_.Add(Upright{(x0 + x1) / 2, (z0 + z1) / 2, 0, (x1 - x0) / 2, (z1 - z0) / 2, y0, y1}, tag); };
    constexpr double kSide = kBeltHalf + .07, kOutTo = kSide + kLedge, kCageAt = kOutTo + .03;
    for (int k = 0; k < kLines; ++k) {
      const Line& l = L.belts.in[k];
      const double x = l.p[0].x, z0 = l.p[0].z, end = l.p[1].z + .02;
      box(x - kSide, z0 - .16, x + kSide, end, kUp, kUp + kBeltHigh, k);
      for (double e : {-1.0, 1.0}) box(std::min(x + e * kSide, x + e * kOutTo), z0, std::max(x + e * kSide, x + e * kOutTo), L.hall[3], kUp, kUp + kLedgeHigh, -1);
      std::vector<Upright> q;
      ChuteSolids(L.chutes[static_cast<size_t>(k)], q);
      town_.Add(q, k);
      const double foot = L.chutes[static_cast<size_t>(k)].at.z, to = L.belts.feed.p[0].z - kSide;
      box(x - kSide, foot - .02, x + kSide, to + .02, 0, kBeltHigh, k);
      for (double e : {-1.0, 1.0}) box(std::min(x + e * kSide, x + e * kOutTo), L.sort[1], std::max(x + e * kSide, x + e * kOutTo), to, 0, kLedgeHigh, -1);
    }
    for (const Desk& d : L.desks) {
      const double x = L.belts.in[d.island].p[0].x, e = d.at.x > x ? 1 : -1, a = x + e * kOutTo, b = x + e * 2.62;
      box(std::min(a, b), d.at.z - .42, std::max(a, b), d.at.z + .42, kUp, kUp + kLedgeHigh, -1);
    }
    const double z = L.belts.feed.p[0].z, part = L.belts.feed.p.back().x, from = L.belts.feed.p[0].x, wall = L.sort[2];
    box(from - .1, z - kSide, part - kBeltHalf, z + kSide, 0, kBeltHigh, kFeed);
    for (double e : {-1.0, 1.0}) {
      const auto strip = [&](double x0, double x1, double v0, double v1, double y0, double y1) { box(x0, std::min(z + e * v0, z + e * v1), x1, std::max(z + e * v0, z + e * v1), y0, y1, -1); };
      strip(L.sort[0], part - kBeltHalf, kSide, kOutTo, 0, kLedgeHigh);
      strip(part + kBeltHalf, wall, kSide, kOutTo, 0, kLedgeHigh);
      strip(part + kBeltHalf + .36, wall, kCageAt - .03, kCageAt + .03, .2, 2.4);
      double at = part - kCaged;
      std::vector<double> xs;
      if (e < 0) for (const Chute& c : L.chutes) if (c.at.x > part - kCaged) xs.push_back(c.at.x);
      std::sort(xs.begin(), xs.end());
      for (double x : xs) { strip(at, x - 1, kCageAt - .03, kCageAt + .03, .2, 2.4); at = x + 1; }
      strip(at, e < 0 ? wall : part - kBeltHalf - .36, kCageAt - .03, kCageAt + .03, .2, 2.4);
      strip(part - kReader - .35, part - kReader + .35, .66, .86, 0, 2.9);
    }
    box(part - kBeltHalf, z - kOutTo, part + kBeltHalf, z - kSide, 0, kLedgeHigh, -1);
    box(part - kBeltHalf, z - kSide, part + kBeltHalf, z + kSide, 0, kBeltHigh, kCross);
    box(part + kBeltHalf, z - kSide, L.belts.out.p.back().x + 1, z + kSide, 0, kBeltHigh, kOut);
    const double back = L.belts.back.p.back().z;
    box(part - kSide, z + kSide, part + kSide, back - kBeltHalf - .14, 0, kBeltHigh, kBack);
    box(part - kSide, back - kBeltHalf - .14, part + kSide, back - kBeltHalf + .12, 0, kRoundHigh + .05, kBack);
    for (double e : {-1.0, 1.0}) box(std::min(part + e * kSide, part + e * kOutTo), z + kOutTo, std::max(part + e * kSide, part + e * kOutTo), back - kBeltHalf - .14, 0, kLedgeHigh, -1);
    for (int k = 0; k < 3; ++k) {
      const port::Loop& o = L.belts.loops[k];
      constexpr double in = port::Loop::r - kBeltHalf - .04, off = port::Loop::r + kBeltHalf + .14;
      for (double e : {-1.0, 1.0}) box(o.mid.x + std::min(e * in, e * off), o.mid.z, o.mid.x + std::max(e * in, e * off), o.mid.z + port::Loop::l, 0, kRoundHigh, kRound + k);
      box(o.mid.x - in, o.mid.z, o.mid.x + in, o.mid.z + port::Loop::l, 0, kRoundHigh + .10, -1);
      for (double e : {0.0, 1.0}) for (int j = 0; j < 12; ++j) { // both ends, in wedges
        const double a = e ? kPi * (j + .5) / 12 : kPi + kPi * (j + .5) / 12, m = (in + off) / 2;
        const P2 c{o.mid.x, o.mid.z + e * port::Loop::l}, d{std::cos(a), std::sin(a)};
        town_.Add(Upright{c.x + d.x * m, c.z + d.z * m, a, (off - in) / 2, off * .1316, 0, kRoundHigh}, kRound + k);
        town_.Add(Upright{c.x + d.x * in / 2, c.z + d.z * in / 2, a, in / 2, in * .1316, 0, kRoundHigh + .10}, -1);
      }
      box(o.mid.x - .5, L.claim[1] + 9.1, o.mid.x + .5, L.claim[1] + 9.3, 0, 2.4, -1);
    }
    for (size_t k = 0; k < L.walks.size(); ++k) {
      const Moving& m = L.walks[k];
      const P2 e = plan::Unit(m.b - m.a), n = plan::Left(e), c = (m.a + m.b) * .5;
      const double l = plan::Length(m.b - m.a), t = std::atan2(e.z, e.x);
      town_.Add(Upright{c.x, c.z, t, l / 2, kMovingHalf, kUp - .1, kUp + .02}, kWalks + static_cast<int>(k));
      for (double s : {-1.0, 1.0}) { const P2 q = c + n * (s * (kMovingHalf + .075)); town_.Add(Upright{q.x, q.z, t, l / 2 + .7, .075, kUp, kUp + .93}, -1); }
    }
    town_.Finish();
  }
  /** Shutters, the arm, cases, and the bags close by. */
  void Loose() {
    town_.loose.clear();
    town_.looseTag.clear();
    const P2 q = Flat(walker_.at);
    const auto put = [&](const Upright& u, int tag) { town_.loose.push_back(u); town_.looseTag.push_back(tag); };
    if (up_ < 1) for (const Shutter& s : L.shutters) {
      if (plan::Length(s.at - q) > 6) continue;
      const double y = s.storey * kUp + s.foot + (s.high - s.foot) * Raised();
      put({s.at.x, s.at.z, s.turn, .05, s.wide / 2, y, y + 2.6}, -1);
    }
    const double part = L.belts.feed.p.back().x, line = L.belts.feed.p.back().z;
    if (std::hypot(q.x - part, q.z - line) < 6) { const double a = Arm(), m = mesh::kPaddleLong / 2; put({part - .1 + std::cos(a) * m, line - .68 + std::sin(a) * m, a, m, .04, .5, 2.1}, -1); }
    for (size_t k = 0; k < state_.size(); ++k) {
      const Own& c = state_[k];
      if ((c.where != Where::Home && c.where != Where::Put) || plan::Length(Flat(c.at) - q) > 5) continue;
      const Upright u{c.at.x, c.at.z, c.turn, .15, .25, c.at.y, c.at.y + .5};
      if (c.where == Where::Put && Apart(u, q.x, q.z) < walker_.radius + .02) continue;
      put(u, -1);
    }
    for (const Bag& b : sorter_.bags) {
      const V3 at = Sorter::Where(L.belts, b);
      if (std::fabs(at.y - walker_.at.y) > 2.5 || plan::Length(Flat(at) - q) > 4) continue;
      const V3 w = Sorter::Heading(L.belts, b);
      const Upright u{at.x, at.z, std::atan2(w.z, w.x), .30, .24, at.y, at.y + .27};
      if (Apart(u, q.x, q.z) < walker_.radius + .03) continue;
      put(u, b.line);
    }
  }
};

} // namespace

std::unique_ptr<Stage> MakePort() { return std::unique_ptr<Stage>(new Port()); }

} // namespace stage
} // namespace yr
