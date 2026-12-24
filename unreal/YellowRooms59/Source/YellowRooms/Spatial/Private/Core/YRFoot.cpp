#include "Core/YRFoot.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace foot {

namespace {
constexpr double kNone = -1e9;
double Reach(const Upright& u) { return std::hypot(u.hx, u.hz); }
} // namespace

double Apart(const Upright& u, double x, double z, double* nx, double* nz) {
  const double c = std::cos(u.turn), s = std::sin(u.turn), dx = x - u.x, dz = z - u.z;
  const double a = dx * c + dz * s, b = -dx * s + dz * c; // along the box and across it
  const double pa = std::max(-u.hx, std::min(u.hx, a)), pb = std::max(-u.hz, std::min(u.hz, b));
  double ea = a - pa, eb = b - pb, d = std::hypot(ea, eb);
  if (d < 1e-9) { // inside: the nearest side
    const double la = u.hx - std::fabs(a), lb = u.hz - std::fabs(b);
    if (la < lb) { ea = a < 0 ? -1 : 1; eb = 0; d = -la; } else { ea = 0; eb = b < 0 ? -1 : 1; d = -lb; }
  } else { ea /= d; eb /= d; }
  if (nx) *nx = ea * c - eb * s;
  if (nz) *nz = ea * s + eb * c;
  return d;
}

void Ground::Clear() { solids_.clear(); tags_.clear(); first_.clear(); items_.clear(); loose.clear(); looseTag.clear(); nx_ = nz_ = 0; }
void Ground::Add(const Upright& u, int tag) { solids_.push_back(u); tags_.push_back(tag); }
void Ground::Add(const std::vector<Upright>& all, int tag, double up) {
  for (Upright u : all) { u.y0 += up; u.y1 += up; Add(u, tag); }
}

void Ground::Finish() {
  double x1 = -1e18, z1 = -1e18;
  x0_ = z0_ = 1e18;
  for (const Upright& u : solids_) { const double r = Reach(u); x0_ = std::min(x0_, u.x - r); z0_ = std::min(z0_, u.z - r); x1 = std::max(x1, u.x + r); z1 = std::max(z1, u.z + r); }
  if (solids_.empty()) { nx_ = nz_ = 0; return; }
  nx_ = static_cast<int>((x1 - x0_) / kCell) + 1;
  nz_ = static_cast<int>((z1 - z0_) / kCell) + 1;
  first_.assign(static_cast<size_t>(nx_) * static_cast<size_t>(nz_) + 1, 0);
  const auto cells = [&](const Upright& u, const std::function<void(size_t)>& fn) {
    const double c = std::fabs(std::cos(u.turn)), s = std::fabs(std::sin(u.turn)), ex = c * u.hx + s * u.hz, ez = s * u.hx + c * u.hz;
    const int i0 = static_cast<int>((u.x - ex - x0_) / kCell), i1 = std::min(nx_ - 1, static_cast<int>((u.x + ex - x0_) / kCell));
    const int j0 = static_cast<int>((u.z - ez - z0_) / kCell), j1 = std::min(nz_ - 1, static_cast<int>((u.z + ez - z0_) / kCell));
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) {
      if (std::hypot(ex, ez) > 2 * kCell && Apart(u, x0_ + (i + .5) * kCell, z0_ + (j + .5) * kCell) > kCell * .7072) continue;
      fn(static_cast<size_t>(j) * static_cast<size_t>(nx_) + static_cast<size_t>(i));
    }
  };
  for (const Upright& u : solids_) cells(u, [&](size_t c) { ++first_[c + 1]; });
  for (size_t k = 1; k < first_.size(); ++k) first_[k] += first_[k - 1];
  items_.resize(static_cast<size_t>(first_.back()));
  std::vector<int> at(first_.begin(), first_.end() - 1);
  for (size_t k = 0; k < solids_.size(); ++k) cells(solids_[k], [&](size_t c) { items_[static_cast<size_t>(at[c]++)] = static_cast<int>(k); });
}

void Ground::Near(double x, double z, double r, double y0, double y1, const std::function<bool(const Upright&, int)>& fn) const {
  for (size_t k = 0; k < loose.size(); ++k) {
    const Upright& u = loose[k];
    if (u.y1 < y0 || u.y0 > y1 || Apart(u, x, z) > r) continue;
    if (!fn(u, looseTag[k])) return;
  }
  if (!nx_) return;
  const int i0 = std::max(0, static_cast<int>(std::floor((x - r - x0_) / kCell))), i1 = std::min(nx_ - 1, static_cast<int>(std::floor((x + r - x0_) / kCell)));
  const int j0 = std::max(0, static_cast<int>(std::floor((z - r - z0_) / kCell))), j1 = std::min(nz_ - 1, static_cast<int>(std::floor((z + r - z0_) / kCell)));
  for (int j = j0; j <= j1; ++j)
    for (int i = i0; i <= i1; ++i) {
      const size_t c = static_cast<size_t>(j) * static_cast<size_t>(nx_) + static_cast<size_t>(i);
      for (int k = first_[c]; k < first_[c + 1]; ++k) {
        const size_t at = static_cast<size_t>(items_[static_cast<size_t>(k)]);
        const Upright& u = solids_[at];
        if (tags_[at] == gone) continue;
        const double lo = std::max(y0, low), hi = std::min(y1, high);
        int a = 0, b = 0;
        if (period > 0) { a = static_cast<int>(std::ceil((lo - u.y1) / period)); b = static_cast<int>(std::floor((hi - u.y0) / period)); }
        for (int n = a; n <= b; ++n) {
          const double up = n * period;
          if (u.y1 + up < lo || u.y0 + up > hi || u.y0 + up < low - 1e-6 || u.y1 + up > high + 1e-6) continue;
          if (Apart(u, x, z) > r) continue;
          Upright q = u;
          q.y0 += up;
          q.y1 += up;
          if (!fn(q, tags_[at])) return;
        }
      }
    }
}

double Ground::Ray(V3 o, V3 d, double far, int* tag) const {
  if (tag) *tag = -1;
  double best = far;
  const auto meet = [&](const Upright& u, int t) {
    const double c = std::cos(u.turn), s = std::sin(u.turn), dx = o.x - u.x, dz = o.z - u.z;
    const Box3 b{{-u.hx, u.y0, -u.hz}, {u.hx, u.y1, u.hz}};
    const V3 p{dx * c + dz * s, o.y, -dx * s + dz * c}, q{d.x * c + d.z * s, d.y, -d.x * s + d.z * c};
    const V3 inv{1 / drift::Tree::Nudge(q.x), 1 / drift::Tree::Nudge(q.y), 1 / drift::Tree::Nudge(q.z)};
    const double at = drift::Tree::Enter(b, p, inv, best);
    if (at >= 0 && at < best) { best = at; if (tag) *tag = t; }
    return true;
  };
  // along the ray in short pieces, each with what lies round it
  constexpr double kPiece = 1.6;
  for (double t = 0; t < best; t += kPiece) {
    const V3 a = o + d * t, b = o + d * std::min(far, t + kPiece), m = (a + b) * .5;
    Near(m.x, m.z, kPiece / 2 + .01, std::min(a.y, b.y) - .01, std::max(a.y, b.y) + .01, meet);
  }
  if (land) {
    double before = 0;
    for (double t = 0; t < best; t += .4) {
      const V3 p = o + d * t;
      if (p.y < land(p.x, p.z)) { if (t < best) { best = before; if (tag) *tag = -1; } break; }
      before = t;
    }
  }
  return best;
}

double Ground::Under(double x, double z, double r, double y, int* tag, double deep) const {
  double best = land ? land(x, z) : kNone;
  if (best < -1e8 || best > y) best = kNone;
  if (tag) *tag = -1;
  Near(x, z, r, y - deep, y, [&](const Upright& u, int t) {
    if (u.y1 <= y && u.y1 > best) { best = u.y1; if (tag) *tag = t; }
    return true;
  });
  return best;
}

// ---------------------------------------------------------------------------------------------------- walking

void Walker::Put(V3 soles, double facing) {
  at = soles;
  yaw = facing;
  lift = 0;
  vel = {};
  standing = true;
  aloft = lag_ = stride_ = caught_ = 0;
  stooped = false;
  tall_ = kEyeHigh;
}

V3 Walker::Fore() const { const double c = std::cos(lift); return {-std::sin(yaw) * c, std::sin(lift), -std::cos(yaw) * c}; }
V3 Walker::Up() const { const double s = std::sin(lift); return {std::sin(yaw) * s, std::cos(lift), std::cos(yaw) * s}; }

void Walker::Step(const Ground& g, const Wish& w, double dt, const std::function<V3(int)>& carry) {
  stepped = landed = false;
  landing = 0;
  yaw += w.turn;
  if (yaw > 3.14159265358979) yaw -= 2 * 3.14159265358979;
  if (yaw < -3.14159265358979) yaw += 2 * 3.14159265358979;
  lift = std::max(-1.48, std::min(1.48, lift + w.lift));
  Wish one = w;
  one.turn = one.lift = 0;
  while (dt > 1e-9) { const double h = std::min(dt, 1.0 / 90); Small(g, one, h, carry); dt -= h; }
}

void Walker::Small(const Ground& g, const Wish& w, double dt, const std::function<V3(int)>& carry) {
  // stooping; standing up needs room
  bool low = w.careful;
  if (!low && stooped) g.Near(at.x, at.z, radius * .8, at.y + kEyeLow + .2, at.y + kEyeHigh + .12, [&](const Upright&, int) { low = true; return false; });
  stooped = low;
  const double want = low ? kEyeLow : kEyeHigh;
  tall_ += (want - tall_) * std::min(1.0, dt * 9);
  const double head = (low ? kEyeLow : kEyeHigh) + .14;

  // where to
  const V3 f = Flat(), r{-f.z, 0, f.x};
  V3 to = f * w.ahead + r * w.side;
  const double l = Length(to);
  const double fast = (low ? carefulSpeed : w.run ? runSpeed : walkSpeed) * slow;
  to = l > 1 ? to * (fast / l) : to * fast;
  const double grip = standing ? 12 : 1.2;
  vel.x += (to.x - vel.x) * std::min(1.0, dt * grip);
  vel.z += (to.z - vel.z) * std::min(1.0, dt * grip);
  V3 with{};
  if (standing && on >= 0 && carry) with = carry(on);
  bool bank = false;
  if (steep > 0 && standing && g.land && std::fabs(g.land(at.x, at.z) - at.y) < .06) { // a bank: no way up, and no standing on it
    constexpr double e = .2;
    const double gx = (g.land(at.x + e, at.z) - g.land(at.x - e, at.z)) / (2 * e), gz = (g.land(at.x, at.z + e) - g.land(at.x, at.z - e)) / (2 * e), rise = std::hypot(gx, gz);
    bank = rise > steep && rise < 1e6;
    if (bank && caught_ < .6) {
      const double up = (vel.x * gx + vel.z * gz) / rise, want_ = -std::min(2.8, (rise - steep) * 2.4);
      const double by = up > 0 ? -up : up > want_ ? (want_ - up) * std::min(1.0, dt * 8) : 0;
      vel.x += gx / rise * by;
      vel.z += gz / rise * by;
    }
  }
  const V3 before = at;
  at.x += (vel.x + with.x) * dt;
  at.z += (vel.z + with.z) * dt;
  at.y += with.y * dt;

  // out of whatever is in the way
  bool against = false;
  for (int k = 0; k < 4; ++k) {
    double deepest = 1e-6, nx = 0, nz = 0;
    g.Near(at.x, at.z, radius, at.y + kStepUp, at.y + head, [&](const Upright& u, int) {
      if (u.y1 <= at.y + kStepUp + 1e-6 || u.y0 >= at.y + head) return true;
      double ax, az;
      const double d = radius - Apart(u, at.x, at.z, &ax, &az);
      if (d > deepest) { deepest = d; nx = ax; nz = az; }
      return true;
    });
    if (deepest <= 1e-6) break;
    against = true;
    at.x += nx * deepest;
    at.z += nz * deepest;
    const double into = vel.x * nx + vel.z * nz;
    if (into < 0) { vel.x -= nx * into; vel.z -= nz * into; }
    if (k == 3) { // wedged between two: stay where one was
      bool stuck = false;
      g.Near(at.x, at.z, radius - .02, at.y + kStepUp + .001, at.y + head, [&](const Upright& u, int) { stuck = stuck || (u.y1 > at.y + kStepUp + 1e-6 && u.y0 < at.y + head); return !stuck; });
      if (stuck) { at.x = before.x; at.z = before.z; vel.x = vel.z = 0; }
    }
  }

  if (!bank || (caught_ >= .6 && l < .05)) caught_ = 0;
  else if (caught_ < .6) caught_ = against && std::hypot(at.x - before.x, at.z - before.z) < .35 * dt ? caught_ + dt : 0;

  // what is under one's feet
  int tag = -1;
  const double floor = g.Under(at.x, at.z, radius * .62, at.y + (standing ? kStepUp : .12) + 1e-6, &tag, standing ? 1.0 : 3.0);
  if (standing) {
    if (floor > at.y - kStepUp - .02) {
      lag_ += at.y - floor;
      lag_ = std::max(-.5, std::min(.5, lag_));
      at.y = floor;
      vel.y = 0;
      on = tag;
      aloft = 0;
    } else { standing = false; on = -1; vel.y = 0; }
  }
  if (!standing) {
    aloft += dt;
    vel.y = std::max(-30.0, vel.y - kPull * dt);
    const double y = at.y + vel.y * dt;
    if (floor > -1e8 && y <= floor) {
      at.y = floor;
      standing = true;
      on = tag;
      landed = aloft > .18;
      landing = -vel.y;
      if (landed) lag_ = -std::min(.35, landing * .035);
      vel.y = 0;
      aloft = 0;
    } else at.y = y;
  }
  lag_ -= lag_ * std::min(1.0, dt * 11);

  if (standing) {
    stride_ += std::hypot(vel.x, vel.z) * dt;
    const double long_ = low ? .58 : w.run ? 1.05 : .74;
    if (stride_ > long_) { stride_ -= long_; stepped = true; ++steps; }
    if (std::hypot(vel.x, vel.z) < .1) stride_ = std::min(stride_, long_ * .6);
  }
}

} // namespace foot
} // namespace yr
