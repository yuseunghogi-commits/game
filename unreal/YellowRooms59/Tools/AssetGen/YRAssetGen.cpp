#include "YRAssetGen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace yrart {

namespace {

constexpr double kPi = 3.14159265358979323846;

double Hash2(int x, int y, uint32_t seed) {
  uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return h / 4294967296.0;
}

/** Tileable value noise on an integer period. */
double TileNoise(double x, double y, int period, uint32_t seed) {
  const int xi = static_cast<int>(std::floor(x)), yi = static_cast<int>(std::floor(y));
  const double xf = x - xi, yf = y - yi;
  const double u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
  auto M = [&](int n) { return ((n % period) + period) % period; };
  const double a = Hash2(M(xi), M(yi), seed), b = Hash2(M(xi + 1), M(yi), seed);
  const double c = Hash2(M(xi), M(yi + 1), seed), d = Hash2(M(xi + 1), M(yi + 1), seed);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

/** Tileable fractal noise; x, y in [0, 1) tile space. */
double Fbm(double x, double y, int basePeriod, int octaves, uint32_t seed) {
  double sum = 0, amp = 1, norm = 0;
  int p = basePeriod;
  for (int o = 0; o < octaves; ++o) {
    sum += amp * TileNoise(x * p, y * p, p, seed + static_cast<uint32_t>(o) * 17u);
    norm += amp;
    amp *= 0.5;
    p *= 2;
  }
  return sum / norm;
}

double Smooth(double a, double b, double x) {
  const double t = std::min(1.0, std::max(0.0, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

uint8_t To8(double v) { return static_cast<uint8_t>(std::min(255.0, std::max(0.0, v))); }

Image Make(int w, int h, bool linear, const std::function<void(int, int, double&, double&, double&)>& fn) {
  Image img;
  img.w = w; img.h = h; img.channels = 3; img.linear = linear;
  img.px.resize(static_cast<size_t>(w) * h * 3);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      double r = 0, g = 0, b = 0;
      fn(x, y, r, g, b);
      uint8_t* p = &img.px[(static_cast<size_t>(y) * w + x) * 3];
      p[0] = To8(r); p[1] = To8(g); p[2] = To8(b);
    }
  return img;
}

void Put32(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v >> 24); o.push_back((v >> 16) & 255); o.push_back((v >> 8) & 255); o.push_back(v & 255); }
void Put32le(std::vector<uint8_t>& o, uint32_t v) { o.push_back(v & 255); o.push_back((v >> 8) & 255); o.push_back((v >> 16) & 255); o.push_back(v >> 24); }
void Put16le(std::vector<uint8_t>& o, uint16_t v) { o.push_back(v & 255); o.push_back(v >> 8); }
uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

void Chunk(std::vector<uint8_t>& o, const char* type, const std::vector<uint8_t>& data) {
  Put32(o, static_cast<uint32_t>(data.size()));
  std::vector<uint8_t> td(type, type + 4);
  td.insert(td.end(), data.begin(), data.end());
  o.insert(o.end(), td.begin(), td.end());
  Put32(o, Crc32(td.data(), td.size()));
}

} // namespace

// ------------------------------------------------------------------ textures
Image Wallpaper() {
  // the prototype's 0.5 m tile, twice in each direction per 1.0 m texture
  const int S = 1024, bands = 12;
  const double bw = static_cast<double>(S) / bands;
  const double base[3] = {200, 186, 136};
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const int band = static_cast<int>(x / bw);
    const double bx = std::fmod(x, bw) / bw;
    double k = band % 2 == 0 ? 1.0 : 0.975;
    const double edge = std::min(bx, 1 - bx) * bw;
    k *= 1 - 0.05 * (1 - Smooth(0.6, 2.2, edge));
    if (band % 2 == 0) {
      const double rep = S / 24.0; // ~4 cm per motif
      const double cy = std::fmod(y + (band % 4 == 0 ? 0 : rep / 2), rep) / rep - 0.5;
      const double cx = bx - 0.5;
      const double halfH = 0.36, t = std::abs(cy) / halfH;
      if (t < 1) {
        const double wv = 0.12 * std::sqrt(1 - t * t) * (1 - 0.35 * t);
        const double dd = std::abs(cx) - wv;
        const double outline = 1 - Smooth(0.0, 0.035, std::abs(dd));
        k *= 1 - 0.045 * outline - 0.015 * (dd < 0 ? 1 : 0);
      }
      const double dy = std::abs(std::abs(cy) - 0.5) * rep, dx = std::abs(cx) * bw;
      k *= 1 - 0.05 * (1 - Smooth(1.2, 2.6, std::hypot(dx, dy)));
    } else {
      const double s1 = 1 - Smooth(0.4, 1.4, std::abs(bx - 0.3) * bw);
      const double s2 = 1 - Smooth(0.4, 1.4, std::abs(bx - 0.7) * bw);
      k *= 1 - 0.035 * (s1 + s2);
    }
    const double fib = Fbm(u, v, 128, 3, 11) - 0.5;
    const double blot = Fbm(u, v, 8, 3, 12) - 0.5;
    k *= 1 + 0.05 * fib + 0.05 * blot;
    const double warm = 1 + 0.03 * blot;
    r = base[0] * k * warm; g = base[1] * k; b = base[2] * k * (2 - warm);
  });
}

Image Carpet() {
  // the prototype's loop pile (64 x 80 loops per 0.4 m), at 0.8 m per texture
  const int S = 1024, rows = 128, cols = 160;
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double ry = v * rows;
    const int row = static_cast<int>(std::floor(ry));
    const double rx = u * cols + (row % 2 == 0 ? 0 : 0.5);
    const int col = static_cast<int>(std::floor(rx));
    const double fx = rx - col - 0.5, fy = ry - row - 0.5;
    const double loop = 1 - Smooth(0.25, 0.62, std::hypot(fx * 1.25, fy * 1.6));
    const double h = Hash2(((col % cols) + cols) % cols, row % rows, 3);
    const double fleck = h < 0.08 ? 0.78 : h > 0.93 ? 1.18 : 1.0;
    const double fiber = Fbm(u, v, 256, 2, 21) - 0.5;
    const double mottle = Fbm(u, v, 8, 3, 22) - 0.5;
    const double k = (0.62 + 0.48 * loop) * fleck * (1 + 0.22 * fiber + 0.12 * mottle);
    const double grey = h > 0.5 && h < 0.56 ? 1 : 0;
    r = (138 - grey * 10) * k; g = (120 - grey * 4) * k; b = (88 + grey * 6) * k;
  });
}

Image CeilingTile() {
  const int S = 512;
  std::vector<float> fis(static_cast<size_t>(S) * S, 0.f);
  uint64_t seed = 7;
  auto Rnd = [&]() { seed = (seed * 16807) % 2147483647; return static_cast<double>(seed) / 2147483647.0; };
  for (int n = 0; n < 700; ++n) {
    double x = Rnd() * S, y = Rnd() * S, a = Rnd() * kPi * 2;
    const double len = 4 + Rnd() * 12;
    for (int s = 0; s < len; ++s) {
      a += (Rnd() - 0.5) * 0.9;
      x += std::cos(a); y += std::sin(a);
      const int xi = ((static_cast<int>(std::lround(x)) % S) + S) % S, yi = ((static_cast<int>(std::lround(y)) % S) + S) % S;
      float& f = fis[static_cast<size_t>(yi) * S + xi];
      f = std::max(f, static_cast<float>(0.5 + Rnd() * 0.5));
    }
  }
  return Make(S, S, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    const double e = std::min(std::min(x, S - 1 - x), std::min(y, S - 1 - y));
    double k = 1 - 0.16 * fis[static_cast<size_t>(y) * S + x];
    k *= Hash2(x, y, 5) < 0.012 ? 0.75 : 1;
    k *= 1 + 0.05 * (Fbm(u, v, 32, 3, 31) - 0.5);
    // the panel's bevelled edge, just inside the tee (the tee itself is geometry)
    k *= 0.86 + 0.14 * Smooth(0, 9, e);
    r = 218 * k; g = 208 * k; b = 178 * k;
  });
}

Image Lens() {
  const int W = 128, H = 256;
  return Make(W, H, false, [&](int x, int y, double& r, double& g, double& b) {
    const double u = (x + 0.5) / W, v = (y + 0.5) / H;
    const double l1 = std::exp(-std::pow((u - 0.33) / 0.09, 2)), l2 = std::exp(-std::pow((u - 0.67) / 0.09, 2));
    const double ends = Smooth(0.0, 0.12, std::min(v, 1 - v));
    const double prism = (((x + y) % 4 < 2) != ((x - y + 400) % 4 < 2)) ? 0.96 : 1.0;
    const double k = (0.86 + 0.14 * (l1 + l2) * ends) * prism * (0.9 + 0.1 * ends);
    r = 255 * k; g = 252 * k; b = 236 * k;
  });
}

Image Macro() {
  const int S = 256;
  return Make(S, S, true, [&](int x, int y, double& r, double& g, double& b) {
    const double u = static_cast<double>(x) / S, v = static_cast<double>(y) / S;
    r = Fbm(u, v, 4, 4, 41) * 255;
    g = Fbm(u, v, 6, 4, 42) * 255;
    b = (0.5 + 0.5 * (TileNoise(u * 24, v * 24, 24, 43) - 0.5) + 0.5 * (Fbm(u, v, 3, 3, 44) - 0.5)) * 255;
  });
}

// ------------------------------------------------------------------ sounds
Sound HumLoop() {
  // every partial completes whole cycles in 4 s, so the loop point is seamless; the noise bed is
  // made periodic by crossfading its tail into its head
  Sound s;
  s.loop = true;
  const int n = s.rate * 4;
  std::vector<double> noise(static_cast<size_t>(n));
  uint32_t st = 12345;
  double lp = 0;
  std::vector<double> raw(static_cast<size_t>(n + s.rate / 2));
  for (double& x : raw) {
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    lp += 0.04 * (w - lp); // soft low-pass: the ballast's hiss, not a whistle
    x = lp;
  }
  const int fade = s.rate / 2;
  for (int i = 0; i < n; ++i) {
    double v = raw[static_cast<size_t>(i)];
    if (i < fade) {
      const double t = static_cast<double>(i) / fade;
      v = v * t + raw[static_cast<size_t>(n + i)] * (1 - t);
    }
    noise[static_cast<size_t>(i)] = v;
  }
  s.samples.resize(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    double v = 0.50 * std::sin(2 * kPi * 120 * t) + 0.22 * std::sin(2 * kPi * 240 * t + 0.7) + 0.12 * std::sin(2 * kPi * 360 * t + 1.9);
    v += 0.05 * std::sin(2 * kPi * 480 * t + 0.3) + 0.03 * std::sin(2 * kPi * 600 * t);
    v *= 1 + 0.06 * std::sin(2 * kPi * 0.5 * t); // a slow beat, two per loop
    v += 1.4 * noise[static_cast<size_t>(i)];
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * 0.35)) * 32767));
  }
  return s;
}

Sound FlickerBuzz() {
  Sound s;
  const int n = s.rate * 3 / 10;
  s.samples.resize(static_cast<size_t>(n));
  uint32_t st = 99;
  for (int i = 0; i < n; ++i) {
    const double t = static_cast<double>(i) / s.rate;
    // a few short stutters of a harsh 120 Hz buzz, each with a click at its start
    const double gate = std::fmod(t, 0.075) < 0.045 ? 1.0 : 0.15;
    const double env = std::exp(-t * 6) * gate * std::min(1.0, i / 48.0);
    st = st * 1664525u + 1013904223u;
    const double w = (st >> 8) / 16777216.0 - 0.5;
    double v = std::sin(2 * kPi * 120 * t);
    v = v > 0.3 ? 1 : v < -0.3 ? -1 : v / 0.3; // clipped: the rasp of a failing starter
    v = 0.5 * v + 0.3 * w;
    if (std::fmod(t, 0.075) < 0.002) v += 0.6 * w * 4;
    s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(std::max(-1.0, std::min(1.0, v * env * 0.5)) * 32767));
  }
  // end on silence
  for (int i = std::max(0, n - 240); i < n; ++i) s.samples[static_cast<size_t>(i)] = static_cast<int16_t>(s.samples[static_cast<size_t>(i)] * (n - i) / 240);
  return s;
}

// ------------------------------------------------------------------ encoders
uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc) {
  static uint32_t table[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 255] ^ (crc >> 8);
  return ~crc;
}

uint32_t Adler32(const uint8_t* p, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; ++i) { a = (a + p[i]) % 65521; b = (b + a) % 65521; }
  return (b << 16) | a;
}

std::vector<uint8_t> EncodePng(const Image& img) {
  std::vector<uint8_t> raw;
  const size_t stride = static_cast<size_t>(img.w) * img.channels;
  raw.reserve((stride + 1) * img.h);
  for (int y = 0; y < img.h; ++y) {
    raw.push_back(0); // filter: none
    raw.insert(raw.end(), img.px.begin() + static_cast<long>(y * stride), img.px.begin() + static_cast<long>((y + 1) * stride));
  }
  // zlib stream of stored (uncompressed) deflate blocks: simple and exact; the engine recompresses
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t pos = 0;
  do {
    const size_t len = std::min<size_t>(65535, raw.size() - pos);
    const bool last = pos + len == raw.size();
    z.push_back(last ? 1 : 0);
    Put16le(z, static_cast<uint16_t>(len));
    Put16le(z, static_cast<uint16_t>(~len & 0xFFFF));
    z.insert(z.end(), raw.begin() + static_cast<long>(pos), raw.begin() + static_cast<long>(pos + len));
    pos += len;
  } while (pos < raw.size());
  Put32(z, Adler32(raw.data(), raw.size()));

  std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  Put32(ihdr, static_cast<uint32_t>(img.w));
  Put32(ihdr, static_cast<uint32_t>(img.h));
  ihdr.push_back(8);
  ihdr.push_back(img.channels == 4 ? 6 : img.channels == 1 ? 0 : 2);
  ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  Chunk(o, "IHDR", ihdr);
  if (!img.linear) Chunk(o, "sRGB", {0});
  Chunk(o, "IDAT", z);
  Chunk(o, "IEND", {});
  return o;
}

bool DecodeOwnPng(const std::vector<uint8_t>& b, Image& out) {
  if (b.size() < 8 + 25 || b[1] != 'P' || b[2] != 'N' || b[3] != 'G') return false;
  size_t p = 8;
  std::vector<uint8_t> z;
  out = Image();
  out.linear = true;
  while (p + 12 <= b.size()) {
    const uint32_t len = Get32(&b[p]);
    if (p + 12 + len > b.size()) return false;
    const std::string type(reinterpret_cast<const char*>(&b[p + 4]), 4);
    if (Crc32(&b[p + 4], len + 4) != Get32(&b[p + 8 + len])) return false;
    const uint8_t* d = &b[p + 8];
    if (type == "IHDR") {
      out.w = static_cast<int>(Get32(d)); out.h = static_cast<int>(Get32(d + 4));
      out.channels = d[9] == 6 ? 4 : d[9] == 0 ? 1 : 3;
      if (d[8] != 8) return false;
    } else if (type == "sRGB") out.linear = false;
    else if (type == "IDAT") z.insert(z.end(), d, d + len);
    p += 12 + len;
  }
  if (z.size() < 6) return false;
  std::vector<uint8_t> raw;
  size_t q = 2;
  for (;;) {
    if (q + 5 > z.size()) return false;
    const bool last = z[q] & 1;
    if ((z[q] >> 1) != 0) return false; // only stored blocks
    const uint16_t len = static_cast<uint16_t>(z[q + 1] | (z[q + 2] << 8));
    const uint16_t nlen = static_cast<uint16_t>(z[q + 3] | (z[q + 4] << 8));
    if (static_cast<uint16_t>(~len) != nlen || q + 5 + len > z.size()) return false;
    raw.insert(raw.end(), z.begin() + static_cast<long>(q + 5), z.begin() + static_cast<long>(q + 5 + len));
    q += 5 + len;
    if (last) break;
  }
  if (q + 4 > z.size() || Get32(&z[q]) != Adler32(raw.data(), raw.size())) return false;
  const size_t stride = static_cast<size_t>(out.w) * out.channels;
  if (raw.size() != (stride + 1) * out.h) return false;
  out.px.clear();
  for (int y = 0; y < out.h; ++y) {
    if (raw[y * (stride + 1)] != 0) return false;
    out.px.insert(out.px.end(), raw.begin() + static_cast<long>(y * (stride + 1) + 1), raw.begin() + static_cast<long>((y + 1) * (stride + 1)));
  }
  return true;
}

std::vector<uint8_t> EncodeWav(const Sound& s) {
  std::vector<uint8_t> o;
  const uint32_t data = static_cast<uint32_t>(s.samples.size() * 2);
  o.insert(o.end(), {'R', 'I', 'F', 'F'});
  Put32le(o, 36 + data);
  o.insert(o.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
  Put32le(o, 16);
  Put16le(o, 1);  // PCM
  Put16le(o, 1);  // mono
  Put32le(o, static_cast<uint32_t>(s.rate));
  Put32le(o, static_cast<uint32_t>(s.rate * 2));
  Put16le(o, 2);
  Put16le(o, 16);
  o.insert(o.end(), {'d', 'a', 't', 'a'});
  Put32le(o, data);
  for (int16_t v : s.samples) Put16le(o, static_cast<uint16_t>(v));
  return o;
}

bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

} // namespace yrart
