#include "Core/YRMotion.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace motion {

namespace {
#include "YRMotionData.inl"
static_assert(sizeof(kTracks) / sizeof(kTracks[0]) == static_cast<size_t>(kClips), "one track a clip");
constexpr int kNumbers = 60;

Frame Kept(const Track& t, int k) {
  const int16_t* d = t.data + static_cast<size_t>(k) * kNumbers;
  Frame f;
  for (size_t b = 0; b < static_cast<size_t>(kBones); ++b, d += 3) {
    Quat& q = f.turn[b];
    q.x = d[0] / 32767.0; q.y = d[1] / 32767.0; q.z = d[2] / 32767.0;
    q.w = std::sqrt(std::max(0.0, 1 - q.x * q.x - q.y * q.y - q.z * q.z));
  }
  for (int a = 0; a < 3; ++a) f.shift[a] = d[a] / 8192.0;
  return f;
}
} // namespace

int Before(int bone) {
  static const int of[kBones] = {-1, kHips, kBelly, kRibs, kNape, kRibs, kCollarL, kUpperArmL, kLowerArmL, kRibs, kCollarR, kUpperArmR, kLowerArmR, kHips, kUpperLegL, kLowerLegL, kHips, kUpperLegR, kLowerLegR};
  return of[bone];
}

Quat operator*(const Quat& a, const Quat& b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}

Quat Mixed(const Quat& a, const Quat& b, double t) {
  const double s = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0 ? -t : t, r = 1 - t;
  Quat q{a.w * r + b.w * s, a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s};
  const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  if (l < 1e-9) return a;
  return {q.w / l, q.x / l, q.y / l, q.z / l};
}

const Track& Of(Clip c) { return kTracks[static_cast<size_t>(c)]; }

Frame At(Clip c, double at) {
  const Track& t = Of(c);
  double f = at / (t.strides ? t.strides : t.secs);
  f = (f - std::floor(f)) * t.frames;
  const int k = static_cast<int>(f) % t.frames;
  return Mixed(Kept(t, k), Kept(t, (k + 1) % t.frames), f - std::floor(f));
}

Frame Mixed(const Frame& a, const Frame& b, double t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  Frame f;
  for (size_t k = 0; k < f.turn.size(); ++k) f.turn[k] = Mixed(a.turn[k], b.turn[k], t);
  for (int k = 0; k < 3; ++k) f.shift[k] = a.shift[k] * (1 - t) + b.shift[k] * t;
  return f;
}

} // namespace motion
} // namespace yr
