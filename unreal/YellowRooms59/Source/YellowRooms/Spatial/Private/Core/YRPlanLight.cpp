#include "Core/YRPlanLight.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace plan {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kLampRays = 72, kEyeRays = 720;
constexpr double kStepMargin = 0.7;  // how far the eye may move between two looks (m)
constexpr double kTurnMargin = 0.45; // and how far it may turn (rad)
} // namespace

const LampReach* LampField::Find(int lamp) const {
  const auto it = known_.find(lamp);
  return it == known_.end() ? nullptr : &it->second;
}

const LampReach& LampField::Get(const Plan& plan, int lamp) {
  const auto it = known_.find(lamp);
  if (it != known_.end()) return it->second;
  LampReach& r = known_[lamp];
  const Lamp& l = plan.lamps[static_cast<size_t>(lamp)];
  const P2 at{l.x, l.z};
  r.leakR = reach_;
  const P2 front{std::cos(l.turn), std::sin(l.turn)};
  r.clearR = plan.Clear(l.side ? FootOf(l) : at, reach_);
  for (int k = 0; k < kLampRays; ++k) {
    const double a = 2 * kPi * k / kLampRays;
    const P2 dir{std::cos(a), std::sin(a)};
    if (l.side && Dot(dir, front) < .02) continue; // nothing goes out at its back
    const double to = plan.Ray(at, dir, reach_);
    for (double t = 0.8; t < to; t += 1.6) r.lit.push_back(at + dir * t);
    r.lit.push_back(at + dir * std::max(0.0, to - 0.15));
    // the first open floor behind what the ray met
    for (double t = to + 0.05; t < r.leakR; t += 0.15) if (plan.FloorAt(at + dir * t) >= 0) { r.leakR = t; break; }
  }
  return r;
}

void LampField::Look(const Plan& plan, P2 eye, double yaw, double hfov, double far) {
  far_ = far;
  yaw_ = yaw;
  half_ = std::min(kPi, hfov / 2 + kTurnMargin);
  eye_.at = eye;
  eye_.d.assign(kEyeRays, 0.f);
  for (P2 o : {P2{0, 0}, P2{kStepMargin, 0}, P2{-kStepMargin, 0}, P2{0, kStepMargin}, P2{0, -kStepMargin}}) {
    const P2 from = eye + o;
    if (plan.FloorAt(from) < 0 || !plan.Sees(eye, from)) continue;
    for (int k = 0; k < kEyeRays; ++k) {
      const double a = 2 * kPi * k / kEyeRays;
      const P2 dir{std::cos(a), std::sin(a)};
      if (std::acos(std::clamp(Dot(dir, Facing(yaw)), -1.0, 1.0)) > half_ + 0.1) continue;
      // as seen from the eye itself: how far this ray's end lies, and in which direction
      const P2 end = from + dir * plan.Ray(from, dir, far) - eye;
      const double an = std::atan2(end.z, end.x);
      const int i = (static_cast<int>(std::lround(an / (2 * kPi) * kEyeRays)) + kEyeRays) % kEyeRays;
      eye_.d[static_cast<size_t>(i)] = std::max(eye_.d[static_cast<size_t>(i)], static_cast<float>(Length(end)));
    }
  }
}

bool LampField::NeedsLook(P2 eye, double yaw) const {
  return eye_.d.empty() || Length(eye - eye_.at) > 0.8 * kStepMargin || std::abs(std::remainder(yaw - yaw_, 2 * kPi)) > 0.8 * kTurnMargin;
}

bool LampField::Seen(P2 q, double slack) const {
  if (eye_.d.empty()) return true;
  const P2 v = q - eye_.at;
  const double l = Length(v);
  if (l < 1.2) return true;
  if (l > far_ + slack) return false;
  const int i = static_cast<int>(std::lround(std::atan2(v.z, v.x) / (2 * kPi) * kEyeRays)) + kEyeRays;
  // neighbours too: rays fan out, and those from a step aside do not fall on every direction
  for (int k = -1; k <= 1; ++k) if (l <= eye_.d[static_cast<size_t>((i + k) % kEyeRays)] + slack) return true;
  return false;
}

bool LampField::Lights(const LampReach& r) const {
  for (P2 q : r.lit) if (Seen(q)) return true;
  return false;
}

BounceCone BounceOf(const LampReach& r, double radius, double rise) {
  TrofferReach t;
  t.leakR = r.leakR;
  t.clearR = r.clearR;
  return BounceFor(t, radius, rise);
}

} // namespace plan
} // namespace yr
