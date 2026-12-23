#include "Core/YRDriftWalk.h"

#include <algorithm>

namespace yr {
namespace drift {

using namespace walk;

namespace {
constexpr double kGap = 1e-3;
constexpr double kMiddle = kBody / 2;
constexpr double kDeg = 3.14159265358979323846 / 180;

/** The body on its feet: what is lower than a step does not hold it up. */
Box3 Upright(V3 at, int down) {
  Box3 b{at - V3{kHalf, kHalf, kHalf}, at + V3{kHalf, kHalf, kHalf}};
  const int a = AxisOf(down);
  if (down & 1) { b.lo[a] = at[a] - kMiddle + kStep; b.hi[a] = at[a] + kMiddle; }
  else { b.lo[a] = at[a] - kMiddle; b.hi[a] = at[a] + kMiddle - kStep; }
  return b;
}
/** Drawn up, in the air. */
Box3 Curled(V3 at) { return {at - V3{kHalf, kHalf, kHalf}, at + V3{kHalf, kHalf, kHalf}}; }

struct Hit { bool any = false, ground = false; Box3 on; };
/** Move a box along one axis as far as it goes. What it is already in does not hold it. */
double Slide(const Map& m, const Box3& b, int a, double d, Hit& hit) {
  Box3 all = b;
  if (d > 0) all.hi[a] += d + kGap; else all.lo[a] += d - kGap;
  double best = d;
  m.Near(all, [&](const Box3& q, bool ground) {
    const double gap = d > 0 ? q.lo[a] - b.hi[a] : b.lo[a] - q.hi[a];
    if (gap < -0.02) return true;
    const double go = std::max(0.0, gap - kGap);
    if (go < std::fabs(best) || (hit.any && !hit.ground && ground && go <= std::fabs(best))) { best = d > 0 ? go : -go; hit = {true, ground, q}; }
    return true;
  });
  return best;
}
Quat Conj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
Quat Normal(Quat q) {
  const double l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return {q.x / l, q.y / l, q.z / l, q.w / l};
}
/** The turn that takes the axes of the world to these (right-handed: x, y, z). */
Quat FromAxes(V3 x, V3 y, V3 z) {
  const double t = x.x + y.y + z.z;
  Quat q;
  if (t > 0) { const double s = std::sqrt(t + 1) * 2; q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4}; }
  else if (x.x > y.y && x.x > z.z) { const double s = std::sqrt(1 + x.x - y.y - z.z) * 2; q = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; }
  else if (y.y > z.z) { const double s = std::sqrt(1 + y.y - x.x - z.z) * 2; q = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; }
  else { const double s = std::sqrt(1 + z.z - x.x - y.y) * 2; q = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
  return Normal(q);
}
Quat ViewOf(V3 heading, double lift, int down) {
  const V3 up = DirOf(Opposite(down));
  const V3 f = heading * std::cos(lift) + up * std::sin(lift), u = up * std::cos(lift) - heading * std::sin(lift);
  return FromAxes(Cross(f, u), u, f * -1.0);
}
} // namespace

Quat operator*(const Quat& a, const Quat& b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
V3 Turned(const Quat& q, V3 v) {
  const V3 u{q.x, q.y, q.z}, t = Cross(u, v) * 2;
  return v + t * q.w + Cross(u, t);
}

double FloorBelow(const Map& m, V3 at, int down, double most) {
  // a slim column, not a line: one does not fall into a crack
  const int a = AxisOf(down);
  Box3 b{at - V3{0.07, 0.07, 0.07}, at + V3{0.07, 0.07, 0.07}};
  if (down & 1) { b.hi[a] = at[a] - 0.3; b.lo[a] = at[a] - most; } else { b.lo[a] = at[a] + 0.3; b.hi[a] = at[a] + most; }
  double best = -1;
  m.Near(b, [&](const Box3& q, bool) {
    const double t = (down & 1) ? at[a] - q.hi[a] : q.lo[a] - at[a];
    if (t > 0.3 && t <= most && (best < 0 || t < best)) best = t;
    return true;
  });
  return best;
}

void Walker::Put(const Pose3& p) {
  down = p.down;
  at = p.feet - DirOf(down) * kMiddle;
  vel = {}; mode = Mode::Standing; lift = 0; held = still = aloft = 0;
  const Frame f = StandingOn(p.feet, Opposite(down));
  heading = DirOf(f.x) * std::cos(p.yaw) + DirOf(f.z) * std::sin(p.yaw);
  lag_ = Quat(); eyeLag_ = {}; tall_ = kEye - kMiddle; was_ = false;
  hopped = leapt = landed = turned = false;
}
Pose3 Walker::Where() const {
  Pose3 p;
  p.down = down;
  p.feet = at + DirOf(down) * kMiddle;
  const Frame f = StandingOn(p.feet, Opposite(down));
  p.yaw = std::atan2(Dot(heading, DirOf(f.z)), Dot(heading, DirOf(f.x)));
  return p;
}
V3 Walker::LookAtRest() const { return heading * std::cos(lift) + DirOf(Opposite(down)) * std::sin(lift); }
V3 Walker::Forward() const { return yr::drift::Turned(lag_, LookAtRest()); }
V3 Walker::Up() const { return yr::drift::Turned(lag_, DirOf(Opposite(down)) * std::cos(lift) - heading * std::sin(lift)); }
V3 Walker::Eye() const { return at + yr::drift::Turned(lag_, DirOf(Opposite(down))) * tall_ + eyeLag_; }
bool Walker::Settled() const { return mode == Mode::Standing && std::fabs(lag_.w) > 0.99995 && Length(eyeLag_) < 0.05; }

void Walker::Turn(int newDown, bool with) {
  const V3 eye = Eye();
  const Quat view = lag_ * ViewOf(heading, lift, down);
  const V3 oldUp = DirOf(Opposite(down)), up = DirOf(Opposite(newDown));
  if (with) {
    // round the edge the two floors share (or over, when they are back to back)
    const V3 axis = AxisOf(newDown) == AxisOf(down) ? Unit(Cross(oldUp, heading)) : Cross(oldUp, up);
    const auto Go = [&](V3 v) { return AxisOf(newDown) == AxisOf(down) ? axis * (2 * Dot(axis, v)) - v : Cross(axis, v) + axis * Dot(axis, v); };
    heading = Unit(Go(heading)); vel = Go(vel);
  } else {
    const V3 look = Forward();
    const double s = Dot(look, up);
    V3 flat = look - up * s;
    const double l = Length(flat);
    if (l < 0.35) { // straight at it, or away: what was over one's head lies ahead
      V3 h = AxisOf(newDown) == AxisOf(down) ? heading : oldUp * (s < 0 ? 1.0 : -1.0);
      h = h - up * Dot(h, up);
      flat = flat + Unit(h) * (0.35 - l);
    }
    heading = Unit(flat);
    lift = std::max(-28 * kDeg, std::min(28 * kDeg, std::asin(std::max(-1.0, std::min(1.0, s)))));
  }
  down = newDown;
  lag_ = Normal(view * Conj(ViewOf(heading, lift, down)));
  eyeLag_ = eyeLag_ + (eye - Eye());
  turned = true;
}

V3 Walker::Along(const Wish& w) const {
  const V3 right = Cross(heading, DirOf(Opposite(down)));
  const V3 v = heading * w.ahead + right * w.side;
  const double l = Length(v);
  return l > 1 ? v * (1 / l) : v;
}

void Walker::Step(const Map& m, const Wish& w, double dt) {
  hopped = leapt = landed = turned = false;
  // looking: at once
  const V3 up = DirOf(Opposite(down));
  heading = Unit(heading * std::cos(w.turn) + Cross(heading, up) * std::sin(w.turn));
  lift = std::max(-88 * kDeg, std::min(88 * kDeg, lift + w.lift));
  double left = std::min(dt, 0.25);
  while (left > 1e-9) {
    const double s = std::min(left, 1.0 / 90);
    Small(m, w, s);
    left -= s;
  }
  was_ = w.jump;
  // while it catches up, the camera stays on this side of every wall
  const V3 way = Eye() - at;
  const double far = Length(way);
  double t = 0;
  if (far > 1e-3 && m.Ray(at, way * (1 / far), far + 0.08, &t) >= 0) eyeLag_ = eyeLag_ - way * (1 / far) * (far + 0.08 - t);
}

void Walker::Small(const Map& m, const Wish& w, double dt) {
  switch (mode) {
    case Mode::Standing: Stand(m, w, dt); break;
    case Mode::Falling: Fall(m, w, dt); break;
    default: Fly(m, w, dt); break;
  }
  if (w.jump) held += dt; else held = 0;
  still = mode == Mode::Standing && Length(vel) < 0.12 ? still + dt : 0;
  aloft = mode == Mode::Standing ? 0 : aloft + dt;
  // the camera catches up
  const double angle = 2 * std::acos(std::min(1.0, std::fabs(lag_.w)));
  if (angle > 1e-6) {
    const double to = std::max(0.0, angle * std::exp(-3.6 * dt) - 0.25 * dt), k = std::sin(to / 2) / std::sin(angle / 2), g = lag_.w < 0 ? -1 : 1;
    lag_ = Normal({lag_.x * k * g, lag_.y * k * g, lag_.z * k * g, std::cos(to / 2)});
  } else lag_ = Quat();
  eyeLag_ = eyeLag_ * std::exp(-5.5 * dt);
  const double want = mode == Mode::Leaping || mode == Mode::Adrift ? 0.12 : (w.careful && mode == Mode::Standing ? 0.95 : kEye) - kMiddle;
  tall_ += (want - tall_) * (1 - std::exp(-6 * dt));
}

void Walker::Stand(const Map& m, const Wish& w, double dt) {
  const V3 up = DirOf(Opposite(down));
  if (!w.jump && was_ && held > 0) {
    // let go of
    if (held < kLeapAfter) { vel = vel - up * Dot(vel, up) + up * kHop; mode = Mode::Falling; hopped = true; held = 0; return; }
    V3 d = LookAtRest();
    const double s = Dot(d, up);
    if (s < 0.14) d = Unit(d - up * s) * std::sqrt(1 - 0.14 * 0.14) + up * 0.14;
    // the body draws up: the camera must not jump
    vel = d * kLeapFast;
    mode = Mode::Leaping; leapt = true; aloft = 0; held = 0;
    return;
  }
  const V3 want = Along(w) * (w.careful ? carefulSpeed : w.run ? runSpeed : walkSpeed);
  const V3 flat = vel - up * Dot(vel, up);
  const V3 more = want - flat;
  const double l = Length(more), most = 8.5 * dt;
  vel = l > most ? flat + more * (most / l) : want;
  const V3 before = at;
  Box3 b = Upright(at, down);
  for (int a = 0; a < 3; ++a) {
    if (a == AxisOf(down) || std::fabs(vel[a]) < 1e-9) continue;
    Hit hit;
    const double d = Slide(m, b, a, vel[a] * dt, hit);
    if (hit.any) vel[a] = 0;
    at[a] += d; b.lo[a] += d; b.hi[a] += d;
  }
  const double t = FloorBelow(m, at, down, kMiddle + kStep + 0.02);
  if (t > 0) {
    if (std::fabs(t - kMiddle) > 1e-6) {
      const V3 to = at + DirOf(down) * (t - kMiddle);
      if (t < kMiddle && !m.Free(Upright(to, down))) { at = before; vel = {}; return; } // no headroom up there
      const V3 eye = Eye();
      at = to;
      eyeLag_ = eyeLag_ + (eye - Eye());
    }
    return;
  }
  if (w.careful) { at = before; vel = {}; return; }
  if (FloorBelow(m, at, down, kMiddle + kHold + 0.4) > 0) { mode = Mode::Falling; return; }
  if (!Round(m, before)) mode = Mode::Adrift;
}

bool Walker::Round(const Map& m, V3 before) {
  const V3 feet = at + DirOf(down) * kMiddle, back = before + DirOf(down) * kMiddle;
  int ways[2]; int n = 0;
  for (int k = 0; k < 2; ++k) {
    // the way one was going, the stronger one first
    V3 v = vel;
    v[AxisOf(down)] = 0;
    if (k) v[AxisOf(ways[0])] = 0;
    if (Length(v) > 1e-6) ways[n++] = NearestDir(v);
  }
  for (int k = 0; k < n; ++k) {
    const int d = ways[k];
    const V3 out = DirOf(d);
    // the side of what one stood on
    V3 q = feet + DirOf(down) * (kHalf + 0.08) + out * 0.02;
    double t = 0;
    int s = m.Ray(q, out * -1.0, 0.6, &t);
    if (s >= 0 && m.solids[static_cast<size_t>(s)].ground) {
      const V3 to = q - out * t + out * kMiddle;
      if (FloorBelow(m, to, Opposite(d), kMiddle + 0.05) > 0 && m.Free(Upright(to, Opposite(d)))) {
        const V3 eye = Eye();
        at = to;
        eyeLag_ = eyeLag_ + (eye - Eye());
        Turn(Opposite(d), true);
        return true;
      }
    }
    // it is thin: over to its other side
    q = back - out * (kHalf + 0.05) + DirOf(down) * 1.3;
    s = m.Ray(q, DirOf(Opposite(down)), 1.29, &t);
    if (s >= 0 && t > 0.05 && m.solids[static_cast<size_t>(s)].ground) {
      const V3 to = q + DirOf(Opposite(down)) * t + DirOf(down) * kMiddle;
      if (m.Free(Upright(to, Opposite(down)))) {
        const V3 eye = Eye();
        at = to;
        eyeLag_ = eyeLag_ + (eye - Eye());
        Turn(Opposite(down), true);
        return true;
      }
    }
  }
  return false;
}

void Walker::Fall(const Map& m, const Wish& w, double dt) {
  const V3 up = DirOf(Opposite(down));
  const int a = AxisOf(down);
  const double under = FloorBelow(m, at, down, kMiddle + kHold + 0.45);
  if (under < 0) { mode = Mode::Adrift; return; }
  const V3 want = Along(w) * (w.run ? runSpeed : walkSpeed);
  V3 flat = vel - up * Dot(vel, up);
  if (Length(Along(w)) > 0.05) { const V3 more = want - flat; const double l = Length(more), most = 2.6 * dt; flat = l > most ? flat + more * (most / l) : want; }
  vel = flat + up * (Dot(vel, up) - kPull * dt);
  Box3 b = Upright(at, down);
  for (int k = 0; k < 3; ++k) {
    if (k == a || std::fabs(vel[k]) < 1e-9) continue;
    Hit hit;
    const double d = Slide(m, b, k, vel[k] * dt, hit);
    if (hit.any) vel[k] = 0;
    at[k] += d; b.lo[k] += d; b.hi[k] += d;
  }
  const double fall = -Dot(vel, up);
  if (fall > 0) {
    const double t = FloorBelow(m, at, down, kMiddle + fall * dt + 0.01);
    if (t > 0 && t > kMiddle - 0.35) {
      const V3 eye = Eye();
      at = at + DirOf(down) * (t - kMiddle);
      eyeLag_ = eyeLag_ + (eye - Eye());
      landed = true; landing = fall;
      vel = flat; mode = Mode::Standing;
      return;
    }
  }
  Hit hit;
  const double d = Slide(m, b, a, vel[a] * dt, hit);
  at[a] += d;
  if (hit.any) {
    vel[a] = 0;
    if (fall > 0) {
      // caught on a rim that one is not over: off it, to the side
      const int u = (a + 1) % 3, v = (a + 2) % 3;
      const double pu = at[u] > hit.on.Mid()[u] ? hit.on.hi[u] - at[u] : at[u] - hit.on.lo[u], pv = at[v] > hit.on.Mid()[v] ? hit.on.hi[v] - at[v] : at[v] - hit.on.lo[v];
      const int s = pu < pv ? u : v;
      vel[s] += (at[s] > hit.on.Mid()[s] ? 1 : -1) * 6 * dt;
    }
  }
}

bool Walker::Land(const Map& m, int to, const Box3& on, double speed) {
  // the feet come down where the body touched, over what it touched
  V3 p = at;
  const int a = AxisOf(to), u = (a + 1) % 3, v = (a + 2) % 3;
  p[a] = ((to & 1) ? on.hi[a] : on.lo[a]) - SignOf(to) * kMiddle;
  for (int k : {u, v}) {
    const double e = std::min(0.12, (on.hi[k] - on.lo[k]) * 0.4);
    p[k] = std::min(on.hi[k] - e, std::max(on.lo[k] + e, p[k]));
  }
  for (int k = 0; k < 13; ++k) {
    static constexpr double off[13][2] = {{0, 0}, {.3, 0}, {-.3, 0}, {0, .3}, {0, -.3}, {.3, .3}, {-.3, .3}, {.3, -.3}, {-.3, -.3}, {.7, 0}, {-.7, 0}, {0, .7}, {0, -.7}};
    V3 q = p;
    q[u] += off[k][0]; q[v] += off[k][1];
    if (!m.Free(Upright(q, to))) continue;
    const double t = FloorBelow(m, q, to, kMiddle + 0.05);
    if (t < 0 || std::fabs(t - kMiddle) > 0.32) continue;
    if (k > 8 && m.Ray(at, Unit(q - at), Length(q - at)) >= 0) continue;
    const V3 eye = Eye();
    at = q + DirOf(to) * (t - kMiddle);
    eyeLag_ = eyeLag_ + (eye - Eye());
    if (to != down) Turn(to, false);
    vel[a] = 0;
    vel = vel * 0.35;
    mode = Mode::Standing; landed = true; landing = speed; still = 0;
    return true;
  }
  return false;
}

void Walker::Fly(const Map& m, const Wish& w, double dt) {
  const Box3 b = Curled(at);
  double speed = Length(vel);
  if (mode == Mode::Leaping) {
    // on, straight ahead, while there is something to come down on
    double t = 0;
    const V3 d = Unit(vel);
    const int s = m.Ray(at, d, 90, &t);
    if ((s < 0 || !m.solids[static_cast<size_t>(s)].ground) && aloft > 0.7) mode = Mode::Adrift;
    const double fast = kLeapSlow + (kLeapFast - kLeapSlow) * std::exp(-aloft / 0.55);
    if (speed > 0.5) vel = d * std::max(speed - 6 * dt, fast);
    else mode = Mode::Adrift;
  }
  if (mode == Mode::Adrift) {
    // the nearest face within reach pulls
    double best = kHold, all = 1e9;
    V3 to, any;
    const auto See = [&](double r) {
      m.Near(Grown(Curled(at), r), [&](const Box3& q, bool ground) {
        if (!ground) return true;
        V3 c;
        for (int a = 0; a < 3; ++a) c[a] = std::min(q.hi[a], std::max(q.lo[a], at[a])) - at[a];
        const double l = Length(c);
        if (l < best && l > 1e-6) { best = l; to = c * (1 / l); }
        if (l < all && l > 1e-6) { all = l; any = c * (1 / l); }
        return true;
      });
    };
    See(kHold);
    if (best < kHold) vel = vel + to * (kPull * dt);
    else if (aloft > kLost || Length(vel) < 0.4 || std::max(std::fabs(at.x), std::fabs(at.z)) > m.size.half || std::fabs(at.y) > m.size.halfHigh) {
      for (double r : {12.0, 40.0, 140.0, 500.0}) { all = 1e9; See(r); if (all < r) break; }
      if (all < 1e8) {
        const V3 want = any * 4.6, more = want - vel;
        const double l = Length(more);
        vel = l > 2.2 * dt ? vel + more * (2.2 * dt / l) : want;
      }
    }
    speed = Length(vel);
    if (speed > 6) vel = vel * (6 / speed);
  }
  // a little of a say in it
  const V3 look = LookAtRest(), right = Cross(heading, DirOf(Opposite(down)));
  vel = vel + (look * w.ahead * (mode == Mode::Adrift ? 1.0 : 0.0) + right * w.side) * (1.3 * dt);
  Box3 k = b;
  for (int a = 0; a < 3; ++a) {
    if (std::fabs(vel[a]) < 1e-9) continue;
    Hit hit;
    const double d = Slide(m, k, a, vel[a] * dt, hit);
    at[a] += d; k.lo[a] += d; k.hi[a] += d;
    if (!hit.any) continue;
    const int to = a * 2 + (vel[a] < 0 ? 1 : 0);
    // brushing past the floor one has just left does not count
    const bool leaving = mode == Mode::Leaping && aloft < 0.35 && to == down;
    if (hit.ground && !leaving && Land(m, to, hit.on, std::fabs(vel[a]))) return;
    vel[a] = hit.ground && !leaving ? -0.35 * vel[a] : 0;
    if (mode == Mode::Leaping && !leaving) mode = Mode::Adrift;
  }
}

// ------------------------------------------------------------------ pictures in pieces
bool Whole(const Picture& p, const Walker& w) {
  if (w.mode != Mode::Standing || Opposite(w.down) != p.eye.y) return false;
  return Length(w.EyeAtRest() - p.eye.o) < kSeenWithin && Dot(w.LookAtRest(), p.Forward()) > std::cos(kSeenAngle);
}
void Gaze::Step(Map& m, const Walker& w, double dt) {
  set = -1;
  int now = -1;
  for (size_t i = 0; i < m.pictures.size(); ++i) {
    Picture& p = m.pictures[i];
    if (p.set > 0) { p.set = std::min(1.0, p.set + dt / kSetSeconds); continue; }
    if (p.kind != PictureKind::Arrival && w.still > 0.25 && w.Settled() && Whole(p, w)) now = static_cast<int>(i);
  }
  held = now >= 0 && now == at ? held + dt : 0;
  at = now;
  if (now >= 0 && held >= kSeenFor) { m.pictures[static_cast<size_t>(now)].set = 1e-6; set = now; held = 0; at = -1; }
}
bool IsPast(const Picture& p, V3 eye) {
  if (p.set < 1) return false;
  const V3 d = eye - p.eye.o;
  return Dot(d, DirOf(p.eye.z)) < kGoneAt && std::fabs(Dot(d, DirOf(p.eye.x))) < 1.3 && std::fabs(Dot(d, DirOf(p.eye.y))) < 2.2;
}
Leaf LeafAt(const Sheet& s, double time) {
  double t = time / s.period + s.phase;
  t -= std::floor(t);
  Leaf l;
  const double a = 6.283185307179586 * (s.phase * 7 + time * 0.031), b = 6.283185307179586 * (s.phase * 3 + time * 0.019);
  l.at = s.from + (s.to - s.from) * t + V3{0.12 * std::sin(b * 2), 0.16 * std::sin(a), 0.12 * std::cos(b)};
  l.u = Unit({std::cos(a), 0.5 * std::sin(b), std::sin(a)});
  l.v = Unit(Cross(l.u, Unit({std::sin(b), std::cos(b), 0.35 * std::sin(a)})));
  l.size = std::min(1.0, std::min(t, 1 - t) * 12);
  return l;
}

} // namespace drift
} // namespace yr
