// The bodies of the creatures: whole, on the ground, and looking where they go. How they move: BeastMotionTests.cpp.
#include "PlanChecks.h"

#include "Mesh/YRBeastMesh.h"

#include <chrono>
#include <map>

using namespace yr;
using namespace yr::mesh;
using beast::Beast;
using beast::Kind;
using beast::Mood;

namespace {
struct Who { Kind kind; uint32_t look; bool bare; const char* name; };
const std::vector<Who>& All() {
  static const std::vector<Who> all = [] {
    std::vector<Who> v = {{Kind::Smiler, 0, false, "smiler"}, {Kind::Smiler, 3, false, "smiler"}, {Kind::Hound, 1, false, "hound"}, {Kind::Hound, 2, false, "hound"}, {Kind::Stealer, 3, false, "seeming person"}, {Kind::Stealer, 5, true, "skin-stealer"}};
    for (uint32_t k = 0; k < 12; ++k) v.push_back({Kind::Faceling, k * 7 + 1, false, "faceling"});
    // from 18 on: the six that came later, two of each
    const char* later[] = {"wretch", "duller", "partygoer", "drowner", "clump", "moth"};
    for (int k = 0; k < 6; ++k) for (uint32_t look : {1u, 3u}) v.push_back({static_cast<Kind>(static_cast<int>(Kind::Wretch) + k), look, false, later[k]});
    return v;
  }();
  return all;
}
const Body& Of(size_t k) {
  static std::map<size_t, Body> made;
  auto it = made.find(k);
  if (it == made.end()) it = made.emplace(k, BuildBody(All()[k].kind, All()[k].look, All()[k].bare)).first;
  return it->second;
}
struct Room3 { double lo[3] = {9, 9, 9}, hi[3] = {-9, -9, -9}; };
Room3 BoxOf(const Piece& p) {
  Room3 b;
  for (const Buffer& s : p.surf) for (size_t v = 0; v < s.pos.size(); ++v) { b.lo[v % 3] = std::min(b.lo[v % 3], static_cast<double>(s.pos[v])); b.hi[v % 3] = std::max(b.hi[v % 3], static_cast<double>(s.pos[v])); }
  return b;
}
Beast At(const Who& w) { Beast b; b.kind = w.kind; b.look = w.look; b.bare = w.bare ? 1 : 0; return b; }
} // namespace

TEST(bodies_are_whole) {
  for (size_t k = 0; k < All().size(); ++k) {
    const auto from = std::chrono::steady_clock::now();
    const Body& b = Of(k);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    size_t bad = 0, loose = 0, turned = 0, tris = 0;
    for (const Hide& h : b.hides) {
      const Buffer& r = h.rest;
      const size_t n = r.Verts();
      if (!n || r.nrm.size() != n * 3 || r.uv0.size() != n * 2 || r.uv1.size() != n * 2 || r.col.size() != n * 4 || h.pulls.size() != n || r.idx.size() % 3) { ++bad; continue; }
      for (float f : r.pos) bad += !std::isfinite(f);
      for (float f : r.uv0) bad += !std::isfinite(f);
      for (float f : r.col) bad += !(f >= 0 && f <= 1.001f);
      for (uint32_t i : r.idx) bad += i >= n;
      for (size_t v = 0; v < n; ++v) {
        const float* m = &r.nrm[v * 3];
        bad += std::abs(m[0] * m[0] + m[1] * m[1] + m[2] * m[2] - 1) > .01f;
        float sum = 0;
        for (int q = 0; q < 4; ++q) { sum += h.pulls[v].share[q]; loose += h.pulls[v].joint[q] >= kJoints || h.pulls[v].share[q] < 0; }
        loose += std::abs(sum - 1) > .002f;
      }
      for (size_t t = 0; t < r.Tris(); ++t) {
        double c[3][3], g[3] = {0, 0, 0};
        for (size_t q = 0; q < 3; ++q) for (size_t a = 0; a < 3; ++a) { c[q][a] = r.pos[r.idx[t * 3 + q] * 3 + a]; g[a] += r.nrm[r.idx[t * 3 + q] * 3 + a]; }
        const double u[3] = {c[1][0] - c[0][0], c[1][1] - c[0][1], c[1][2] - c[0][2]}, w[3] = {c[2][0] - c[0][0], c[2][1] - c[0][1], c[2][2] - c[0][2]};
        turned += (u[1] * w[2] - u[2] * w[1]) * g[0] + (u[2] * w[0] - u[0] * w[2]) * g[1] + (u[0] * w[1] - u[1] * w[0]) * g[2] < -1e-9;
      }
      tris += r.Tris();
    }
    Beast s = At(All()[k]);
    if (s.kind == Kind::Moth) s.height = 1;
    const Room3 at = BoxOf(BeastPiece(b, &b, s, 0));
    std::printf("    %s %u: %zu vertices, %zu triangles, %.0f ms; %.2f m high, %.2f wide, lowest %.3f; %zu triangles seen from behind\n", All()[k].name, All()[k].look, b.Verts(), tris, ms, at.hi[1], at.hi[0] - at.lo[0], at.lo[1], turned);
    CHECK(!bad && !loose, "%s: %zu bad, %zu loose", All()[k].name, bad, loose);
    CHECK(turned < tris / 100 + 1, "%zu of %zu triangles face the wrong way", turned, tris);
    CHECK(b.Verts() < 180000, "too heavy");
    CHECK(at.lo[1] > -.03, "%s: under the floor by %.3f", All()[k].name, at.lo[1]);
    static const std::map<Kind, std::pair<double, double>> tall = {{Kind::Hound, {.7, 1.5}}, {Kind::Wretch, {1.45, 1.9}}, {Kind::Duller, {1.9, 2.3}}, {Kind::Partygoer, {1.8, 2.2}}, {Kind::Drowner, {1.7, 2.15}}, {Kind::Clump, {.55, 1.0}}, {Kind::Moth, {1.0, 1.4}}};
    const auto it = tall.find(All()[k].kind);
    const double low = it != tall.end() ? it->second.first : All()[k].bare ? 1.55 : 1.3, high = it != tall.end() ? it->second.second : All()[k].bare ? 2.1 : 2.05;
    CHECK(at.hi[1] > low && at.hi[1] < high, "%s is %.2f m high", All()[k].name, at.hi[1]);
    if (All()[k].bare) CHECK(b.bones.tall > 2.1 && b.bones.tall < 2.4, "it would be %.2f m if it stood upright", b.bones.tall); // but it crouches
  }
}

TEST(the_same_one_is_built_again) {
  const Body a = BuildBody(Kind::Faceling, 8, false), b = BuildBody(Kind::Faceling, 8, false), c = BuildBody(Kind::Faceling, 8, false, 2);
  CHECK(a.hides.size() == b.hides.size() && a.Verts() == b.Verts() && a.hides[0].rest.pos == b.hides[0].rest.pos, "the same dice, the same body");
  CHECK(c.Verts() * 5 < a.Verts() * 3, "half as fine: %zu of %zu", c.Verts(), a.Verts());
}

TEST(every_mood_can_be_drawn) {
  int bad = 0, drawn = 0;
  double low = 9;
  for (size_t k : {size_t{0}, size_t{2}, size_t{4}, size_t{5}, size_t{7}, size_t{18}, size_t{20}, size_t{22}, size_t{24}, size_t{26}, size_t{28}}) for (int m = 0; m <= static_cast<int>(Mood::Leave); ++m) for (int d = 0; d < 6; ++d) {
    Beast b = At(All()[k]);
    b.mood = static_cast<Mood>(m); b.doing = d; b.since = .4 * d; b.wave = d == 2 ? 1 : 0; b.reach = m == 4 || m == 5 ? 1 : 0; b.low = m == 3 ? .2 * d : 0; b.headYaw = .25 * (d - 2.5); b.shown = .2 * d;
    if (b.kind == Kind::Moth) b.height = 1;
    if (b.kind == Kind::Stealer) b.bare = .2 * d;
    const Piece p = BeastPiece(Of(k), &Of(5), b, 1.7 * d);
    for (const Buffer& s : p.surf) for (float f : s.pos) bad += !std::isfinite(f) || std::abs(f) > 4;
    for (const Buffer& s : p.surf) for (float f : s.nrm) bad += !std::isfinite(f);
    if (!(b.kind == Kind::Stealer && b.bare > 0 && b.bare < 1)) low = std::min(low, BoxOf(p).lo[1]);
    ++drawn;
  }
  std::printf("    %d poses, lowest %.3f\n", drawn, low);
  CHECK(!bad && low > -.08, "%d bad, lowest %.3f", bad, low);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "bodies"); }

TEST(they_face_where_they_are_going) {
  // the middle of the face, or the grin, seen from the middle of the head
  const auto Front = [](const Body& body, const Beast& b, Surface what) {
    const Piece p = BeastPiece(body, nullptr, b, 0);
    const Buffer& s = p.surf[static_cast<size_t>(what)];
    beast::P2 sum{0, 0};
    for (size_t v = 0; v < s.Verts(); ++v) sum = sum + beast::P2{s.nrm[v * 3], s.nrm[v * 3 + 2]};
    return plan::Unit(sum);
  };
  const Body smiler = BuildBody(Kind::Smiler, 3, false, 1);
  double worst = 1;
  for (int k = 0; k < 12; ++k) {
    Beast b;
    b.kind = Kind::Smiler;
    b.shown = 1;
    b.yaw = k * .5236;
    worst = std::min(worst, plan::Dot(Front(smiler, b, Surface::Grin), plan::Facing(b.yaw)));
    b.headYaw = .7;
    worst = std::min(worst, plan::Dot(Front(smiler, b, Surface::Grin), plan::Facing(b.yaw + .7)));
  }
  CHECK(worst > .97, "off by %.0f degrees", std::acos(worst) * 57.3);
  // heads: the joint of a turned one looks the same way
  for (Kind kind : {Kind::Hound, Kind::Stealer, Kind::Faceling, Kind::Wretch, Kind::Duller, Kind::Partygoer, Kind::Drowner}) {
    const Body body = BuildBody(kind, 1, false, 1);
    for (double look : {-.9, .9}) {
      Beast b;
      b.kind = kind;
      b.headYaw = look;
      const Limbs pose = PoseOf(body, b, 0);
      const V3 to = pose.turn[kHead] * V3{0, 0, -1};
      const double to2 = plan::YawOf(plan::Unit({to.x, to.z}));
      CHECK(std::abs(beast::AngleTo(look, to2)) < .35, "kind %d looks %.2f instead of %.2f", static_cast<int>(kind), to2, look);
    }
  }
}

TEST(an_arm_comes_through_the_wall) {
  const Body body = BuildBody(Kind::Duller, 1, false, 2);
  Beast b;
  b.kind = Kind::Duller;
  b.mood = Mood::Watch;
  b.reach = 1;
  const double before = -BoxOf(BeastPiece(body, nullptr, Beast{b}, 1)).lo[2];
  CHECK(before > beast::kThrough, "it reaches %.2f m, and has to reach %.2f", before, beast::kThrough);
}

TEST(a_drowner_lies_flat_and_gets_up) {
  const Body body = BuildBody(Kind::Drowner, 1, false, 2);
  double was = 0;
  for (double low = 1; low > -.001; low -= .05) {
    Beast b;
    b.kind = Kind::Drowner;
    b.low = std::max(0.0, low);
    const Room3 r = BoxOf(BeastPiece(body, nullptr, b, 3));
    if (low > .99) CHECK(r.hi[1] < .34, "lying down it is %.2f m high: the water is .34 deep", r.hi[1]);
    CHECK(r.lo[1] > -.08, "at %.2f it is %.2f under the floor", low, r.lo[1]);
    was = r.hi[1];
  }
  CHECK(was > 1.7, "in the end it stands %.2f m high", was);
}
