// Texture coordinates as the engine keeps them (yr::mesh::NearUv): used by every level's mesh tests.
#pragma once

#include "Mesh/YRRegionMesh.h"

#include <cmath>

namespace uvchecks {

/** A number as a 16 bit float keeps it. */
inline double Half(double v) { if (std::abs(v) < 6.1e-5) return 0; int e; std::frexp(v, &e); const double step = std::ldexp(1.0, e - 11); return std::nearbyint(v / step) * step; }
/**
 * Texture coordinates brought near (NearUv): every triangle moved as one, by whole repeats; and kept as 16 bit
 * floats no edge of it is pulled by more than a hundredth of the texture (or of its own length).
 */
inline int UvMoved(const yr::mesh::Buffer& was) {
  yr::mesh::Buffer now = was;
  yr::mesh::NearUv(now);
  int bad = 0;
  for (size_t t = 0; t < was.Tris(); ++t) for (size_t c = 0; c < 4; ++c) {
    const auto At = [&](const yr::mesh::Buffer& b, size_t k) { const size_t v = b.idx[t * 3 + k]; return static_cast<double>(c < 2 ? b.uv0[v * 2 + c] : b.uv1[v * 2 + c - 2]); };
    const double step = c < 2 ? 1 : yr::mesh::kMacroSteps, by = (At(was, 0) - At(now, 0)) / step;
    bool ok = std::abs(by - std::round(by)) < 1e-3;
    for (size_t k = 1; k < 3; ++k) {
      const double d = At(was, k) - At(was, 0), e = At(now, k) - At(now, 0), h = Half(At(now, k)) - Half(At(now, 0));
      ok = ok && std::abs(d - e) < 2e-3 && std::abs(h - d) < .01 + .01 * std::abs(d);
    }
    bad += !ok;
  }
  return bad;
}

} // namespace uvchecks
