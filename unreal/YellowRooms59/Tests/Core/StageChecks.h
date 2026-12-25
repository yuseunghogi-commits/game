// What holds for every level that runs by itself (yr::stage::Stage, Levels 8 to 12), whatever its rule is.
#pragma once

#include "DoubledChecks.h"
#include "PlanChecks.h"
#include "UvChecks.h"

#include "Core/YRTypes.h"
#include "Core/YRCourt.h"
#include "Mesh/YRStage.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace stagechecks {

using yr::drift::V3;
using yr::mesh::Buffer;
using yr::mesh::Piece;
using yr::mesh::Surface;
using yr::stage::Stage;

inline void OnThreads(int n, const std::function<void(int)>& job) {
  std::atomic<int> next{0};
  std::vector<std::thread> t;
  for (int k = 0; k < 4; ++k) t.emplace_back([&] { for (int i; (i = next++) < n;) job(i); });
  for (std::thread& x : t) x.join();
}
inline V3 Pos(const Buffer& b, uint32_t v) { return {b.pos[v * 3], b.pos[v * 3 + 1], b.pos[v * 3 + 2]}; }
inline V3 Nrm(const Buffer& b, uint32_t v) { return {b.nrm[v * 3], b.nrm[v * 3 + 1], b.nrm[v * 3 + 2]}; }

/** What is wrong with a mesh that brings its own light; empty: nothing. */
inline std::string Wrong(const Piece& p, yr::Layout layout, size_t* tris = nullptr, double* brightest = nullptr) {
  for (int s = 0; s < yr::mesh::kSurfaces; ++s) {
    const Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    const std::string name = yr::mesh::SurfaceName(static_cast<Surface>(s));
    const size_t n = b.Verts();
    if (!yr::mesh::Used(static_cast<Surface>(s), layout)) return name + " is not on the level's list";
    if (b.nrm.size() != n * 3 || b.uv0.size() != n * 2 || b.uv1.size() != n * 2 || b.col.size() != n * 4 || b.idx.size() % 3) return name + ": not as much of everything";
    if (b.sun.size() != n * 4) return name + ": without light";
    for (const std::vector<float>* f : {&b.pos, &b.nrm, &b.uv0, &b.uv1, &b.col, &b.sun}) for (float v : *f) if (!std::isfinite(v)) return name + ": a number that is none";
    for (float v : b.sun) if (v < 0 || v > 60000) return name + ": light of " + std::to_string(v);
    for (float v : b.col) if (v < 0 || v > 1) return name + ": a colour of " + std::to_string(v); // it travels as 8 bits
    for (size_t k = 3; k < b.sun.size(); k += 4) if (b.sun[k] > 1.0001f) return name + ": " + std::to_string(b.sun[k]) + " of its light comes straight from lamps";
    // lamps and what is seen through a window glow by themselves; mud and water find their own slopes
    const bool alone = yr::mesh::IsLens(static_cast<Surface>(s)) || s == static_cast<int>(Surface::WindowGlass) || s == static_cast<int>(Surface::Mud) || s == static_cast<int>(Surface::Sea);
    if (!b.way.empty() || !alone) {
      if (b.way.size() != n * 3) return name + ": without where its light comes from";
      for (size_t k = 0; k < n; ++k) {
        const V3 w{b.way[k * 3], b.way[k * 3 + 1], b.way[k * 3 + 2]};
        if (!(Length(w) < 1.001) || !(std::abs(Dot(w, Nrm(b, static_cast<uint32_t>(k)))) < .02)) return name + ": its light comes from " + std::to_string(w.x) + " " + std::to_string(w.y) + " " + std::to_string(w.z);
      }
    }
    if (brightest) for (size_t k = 0; k < n; ++k) *brightest = std::max(*brightest, static_cast<double>(b.sun[k * 4 + 1]));
    int turned = 0;
    for (size_t t = 0; t < b.idx.size(); t += 3) {
      for (size_t k = 0; k < 3; ++k) if (b.idx[t + k] >= n) return name + ": a corner that is not there";
      const V3 c = Cross(Pos(b, b.idx[t + 1]) - Pos(b, b.idx[t]), Pos(b, b.idx[t + 2]) - Pos(b, b.idx[t]));
      turned += Length(c) > 1e-6 && Dot(c, Nrm(b, b.idx[t])) <= 0;
    }
    if (turned) return name + ": " + std::to_string(turned) + " faces turned away from their normal";
    if (const int bad = uvchecks::UvMoved(b)) return name + ": " + std::to_string(bad) + " faces whose picture is pulled";
    if (tris) *tris += b.Tris();
  }
  if (const int bad = uvchecks::CoatsUnclear(p)) return std::to_string(bad) + " painted corners that do not say how whole their coat is";
  for (const auto& o : doubled::Faces(p)) if (o.second.area > .004)
    return std::string(yr::mesh::SurfaceName(static_cast<Surface>(o.first.first))) + " and " + yr::mesh::SurfaceName(static_cast<Surface>(o.first.second)) + ": " + std::to_string(o.second.area) + " m2 in one place, near " + std::to_string(o.second.x) + " " + std::to_string(o.second.y) + " " + std::to_string(o.second.z);
  return {};
}

/** Some of its meshes, and those round where one is now; `share`: one in so many. */
inline void Meshes(Stage& st, yr::Layout layout, int some, uint32_t seed, size_t most) {
  std::vector<std::pair<int, int>> keys;
  std::vector<yr::stage::Want> want;
  st.Wanted(want);
  std::sort(want.begin(), want.end(), [](const auto& a, const auto& b) { return a.gap < b.gap; });
  for (size_t k = 0; k < want.size() && k < 8; ++k) keys.push_back({want[k].part, st.LookOf(want[k])});
  yr::Rng r(seed);
  for (int k = 0; k < some; ++k) keys.push_back({r.Int(st.Parts()), 0});
  std::vector<std::string> bad(keys.size());
  std::vector<size_t> tris(keys.size());
  std::vector<double> light(keys.size());
  OnThreads(static_cast<int>(keys.size()), [&](int k) { const size_t i = static_cast<size_t>(k); bad[i] = Wrong(st.Part(keys[i].first, keys[i].second), layout, &tris[i], &light[i]); });
  size_t top = 0, all = 0;
  double bright = 0;
  for (size_t k = 0; k < keys.size(); ++k) { CHECK(bad[k].empty(), "part %d as %d: %s", keys[k].first, keys[k].second, bad[k].c_str()); top = std::max(top, tris[k]); all += tris[k]; bright = std::max(bright, light[k]); }
  std::printf("    %zu meshes: %zu triangles, the largest %zu, the brightest spot %.0f\n", keys.size(), all, top, bright);
  CHECK(top < most, "none is too large (%zu)", top);
  CHECK(bright > 20, "there is light (%.1f)", bright);
  for (int k = 0; k < st.Pieces(); ++k) { const std::string w = Wrong(st.PieceOf(k), layout); CHECK(w.empty(), "piece %d: %s", k, w.c_str()); }
}

/** What is wanted is asked for once, exists, and is near; what is nearest is there at all. */
inline void Wants(const Stage& st, const char* where, size_t most) {
  std::vector<yr::stage::Want> want;
  st.Wanted(want);
  std::set<std::pair<int, int>> once;
  double near = 1e9;
  for (const yr::stage::Want& w : want) {
    CHECK(w.part >= 0 && w.part < st.Parts() && w.gap >= 0 && std::isfinite(w.shift.x + w.shift.y + w.shift.z), "%s: part %d of %d", where, w.part, st.Parts());
    CHECK(once.insert({w.part, w.copy}).second, "%s: part %d, copy %d is wanted twice", where, w.part, w.copy);
    near = std::min(near, w.gap);
  }
  CHECK(!want.empty() && want.size() < most, "%s: %zu parts wanted", where, want.size());
  CHECK(near < 3, "%s: the nearest is %.1f m away", where, near);
}

/** Kept, taken back into another of the same map, it is the same again; and nonsense is turned down. */
inline void Kept(Stage& st, Stage& other, const char* where) {
  std::vector<double> a, b;
  st.Save(a);
  CHECK(st.Print() == other.Print(), "%s: the same map", where);
  const bool taken = other.Load(a);
  CHECK(taken, "%s: a save is taken", where);
  if (!taken) return;
  other.Save(b);
  CHECK(a == b, "%s: and says the same afterwards", where);
  const yr::stage::View v = st.ViewNow(), w = other.ViewNow();
  CHECK(Length(v.eye - w.eye) < .25 && Dot(v.fore, w.fore) > .999, "%s: one stands where one stood (%.2f m)", where, Length(v.eye - w.eye));
  CHECK(st.WayOutOpen() == other.WayOutOpen() && st.Deed() == other.Deed(), "%s: and the way out is as it was, and what was done (%d, %d)", where, st.Deed(), other.Deed());
  std::vector<double> bad = a;
  bad.pop_back();
  CHECK(!other.Load(bad) && !other.Load({}), "%s: one that is too short is not", where);
  bad = a;
  bad[bad.size() / 2] = std::nan("");
  CHECK(!other.Load(bad), "%s: nor one with a number that is none", where);
  CHECK(other.Load(a), "%s: a good one still is", where);
}

/** In which way a level was left, for Level 13 to show: one of those there are, and the one meant. */
inline void LeftAs(const Stage& st, yr::court::Scene level, int want) {
  const int how = st.Deed(), k = static_cast<int>(level);
  CHECK(how >= 0 && how < yr::court::kHows[k] && how == want, "level %d: left in way %d of %d, and that is %d", k, how, yr::court::kHows[k], want);
}

/** Walks by itself: turns towards a point and goes there. True once within `near` of it. */
struct Guide {
  Stage& st;
  double dt = .02, spent = 0;
  std::vector<yr::stage::Cue> heard; // all that was heard, with the footsteps left out
  explicit Guide(Stage& s) : st(s) {}
  void Listen() { for (const yr::stage::Cue& c : st.cues) if (std::string(c.name).find("Step") == std::string::npos) heard.push_back(c); st.cues.clear(); }
  int Heard(const std::string& name) const { int n = 0; for (const auto& c : heard) n += name == c.name; return n; }
  void Wait(double s) { for (double t = 0; t < s; t += dt) { st.Step({}, dt); spent += dt; Listen(); } }
  /** One step towards (x, z). */
  void Towards(double x, double z, bool run = false) {
    const yr::stage::View v = st.ViewNow();
    const double yaw = std::atan2(-(x - v.eye.x), -(z - v.eye.z)), now = std::atan2(-v.fore.x, -v.fore.z);
    yr::foot::Wish w;
    w.turn = std::remainder(yaw - now, 2 * 3.14159265358979323846);
    w.ahead = 1;
    w.run = run;
    st.Step(w, dt);
    spent += dt;
    Listen();
  }
  bool Go(double x, double z, double near = .3, double seconds = 40, bool run = false) {
    for (double t = 0; t < seconds; t += dt) {
      const V3 e = st.ViewNow().eye;
      if (std::hypot(e.x - x, e.z - z) < near) return true;
      Towards(x, z, run);
    }
    return false;
  }
};

} // namespace stagechecks
