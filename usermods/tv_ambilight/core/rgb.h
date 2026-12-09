// Pure C++ (no Arduino/IDF headers) so it can be unit-tested on a host compiler.
#ifndef WLED_TVAMB_CORE_RGB_H
#define WLED_TVAMB_CORE_RGB_H

#include <stdint.h>

namespace tvamb {

struct RGBColor {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

inline bool operator==(const RGBColor& a, const RGBColor& b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
inline bool operator!=(const RGBColor& a, const RGBColor& b) { return !(a == b); }

// Rec.601 luma, integer approximation (weights 77/150/29 of 256).
inline uint8_t luma(const RGBColor& c) { return (uint8_t)((77u * c.r + 150u * c.g + 29u * c.b) >> 8); }

inline uint8_t maxChannel(const RGBColor& c) {
  uint8_t m = c.r > c.g ? c.r : c.g;
  return m > c.b ? m : c.b;
}

inline uint8_t clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }

// Upper bound for zone counts; keeps all per-zone buffers fixed-size (no heap use in the pipeline).
constexpr uint8_t MAX_ZONES = 64;

} // namespace tvamb

#endif // WLED_TVAMB_CORE_RGB_H
