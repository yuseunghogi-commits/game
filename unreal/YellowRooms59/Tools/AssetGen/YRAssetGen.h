// Engine-independent generator of Yellow Rooms' source art: tileable textures (PNG) and the
// fluorescent sounds (WAV). The patterns are the browser prototype's (src/yellowrooms/textures.ts),
// all original: a faded striped wallpaper with a small repeating motif, a tight loop-pile carpet,
// fissured mineral-fibre ceiling tiles and a prismatic troffer lens.
//
// Output goes to Content/SourceArt; Content/Python/yr_setup.py imports it into the editor.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace yrart {

struct Image {
  int w = 0, h = 0, channels = 3; // 8-bit, sRGB unless `linear`
  bool linear = false;
  std::vector<uint8_t> px;
  uint8_t At(int x, int y, int c) const { return px[(static_cast<size_t>(y) * w + x) * channels + c]; }
};

struct Sound {
  int rate = 48000;
  std::vector<int16_t> samples; // mono
  bool loop = false;
};

// texture sizes and their repeat in metres (must match yr::mesh::RepeatMetres)
constexpr double kWallpaperRepeat = 1.0;
constexpr double kCarpetRepeat = 0.8;
constexpr double kCeilingRepeat = 0.6;
constexpr double kMacroRepeat = 4.0;

Image Wallpaper();   // 1024 px per kWallpaperRepeat
Image Carpet();      // 1024 px per kCarpetRepeat
Image CeilingTile(); // 512 px per tile (0.6 m), no grid (the tees are geometry)
Image Lens();        // 128 x 256 px, u across the short side, v along the long side
Image Macro();       // 256 px, linear; R, G, B = three independent low-frequency fields

Sound HumLoop();     // 4 s seamless loop: ballast hum and tube buzz
Sound FlickerBuzz(); // short one-shot: a tube stuttering

std::vector<uint8_t> EncodePng(const Image& img);
std::vector<uint8_t> EncodeWav(const Sound& s);
bool WriteFile(const std::string& path, const std::vector<uint8_t>& bytes);

/** Decoder for exactly what EncodePng writes (stored deflate), with CRC and Adler checks. */
bool DecodeOwnPng(const std::vector<uint8_t>& bytes, Image& out);
uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc = 0);
uint32_t Adler32(const uint8_t* p, size_t n);

} // namespace yrart
