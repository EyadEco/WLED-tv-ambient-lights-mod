#ifndef WLED_TVAMB_CORE_ZONE_GRID_H
#define WLED_TVAMB_CORE_ZONE_GRID_H

#include <stddef.h>
#include <stdint.h>
#include "rgb.h"

namespace tvamb {

struct PointF {
  float x;
  float y;
};

// Where the TV screen is inside the camera image and how it is divided into zones.
struct ZoneGridConfig {
  uint8_t cols = 4;
  uint8_t rows = 4;
  // Screen corners in normalised image coordinates (0..1, origin top-left of the decoded image):
  // top-left, top-right, bottom-right, bottom-left of the *screen*. Defaults: screen fills the image.
  PointF corners[4] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
  uint8_t rotation = 0;   // screen rotation in the image, quarter turns clockwise (0..3)
  bool mirrorX = false;   // swap screen left/right
  bool mirrorY = false;   // swap screen top/bottom
};

// Precomputes, for every pixel of the decoded image, which zone it belongs to (or OUTSIDE).
// Perspective (keystone) correction uses the homography that maps the unit square onto the screen quad,
// which is exact for a pinhole camera looking at a flat screen.
class ZoneGrid {
  public:
    static constexpr uint8_t OUTSIDE = 0xFF;

    // Fills table[imgW * imgH] with zone indices (row-major, zone = row * cols + col).
    // Returns false (table untouched) for an invalid configuration: zero/too many zones or a degenerate quad.
    static bool buildLookup(const ZoneGridConfig& cfg, uint16_t imgW, uint16_t imgH, uint8_t* table);

    // Maps a point in normalised image coordinates to normalised screen coordinates (u, v in 0..1 when on screen).
    // Exposed for tests and calibration UI. Returns false for a degenerate quad.
    static bool imageToScreen(const ZoneGridConfig& cfg, float x, float y, float& u, float& v);

    static uint8_t zoneCount(const ZoneGridConfig& cfg) { return (uint8_t)(cfg.cols * cfg.rows); }
    static bool isValid(const ZoneGridConfig& cfg);
};

} // namespace tvamb

#endif // WLED_TVAMB_CORE_ZONE_GRID_H
