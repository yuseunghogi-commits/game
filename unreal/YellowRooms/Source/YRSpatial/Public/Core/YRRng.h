// Deterministic random numbers: mulberry32, the same generator the browser prototype uses, so a
// seed means the same stream in both. Never seeded from the clock inside the core.
#pragma once

#include <cstdint>
#include <vector>

namespace yr {

class Rng {
public:
  explicit Rng(uint32_t seed = 1) : s_(seed) {}
  /** uniform in [0, 1) */
  double operator()() {
    s_ += 0x6D2B79F5u;
    uint32_t t = s_;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
  }
  double Range(double a, double b) { return a + (b - a) * (*this)(); }
  int Int(int n) { int k = static_cast<int>((*this)() * n); return k < n ? k : n - 1; }
  bool Chance(double p) { return (*this)() < p; }
  template <class T> const T& Pick(const std::vector<T>& v) { return v[static_cast<size_t>(Int(static_cast<int>(v.size())))]; }
  uint32_t State() const { return s_; }

private:
  uint32_t s_;
};

/** Mix integers into a seed (order-sensitive). */
inline uint32_t Hash(uint32_t a, uint32_t b, uint32_t c = 0) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu ^ (c + 0x165667B1u) * 0xC2B2AE35u;
  h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
  return h;
}

} // namespace yr
