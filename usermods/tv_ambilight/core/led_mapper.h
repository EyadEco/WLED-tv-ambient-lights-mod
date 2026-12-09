#ifndef WLED_TVAMB_CORE_LED_MAPPER_H
#define WLED_TVAMB_CORE_LED_MAPPER_H

#include <stdint.h>
#include "rgb.h"

namespace tvamb {

enum Edge : uint8_t { EDGE_TOP = 0, EDGE_RIGHT = 1, EDGE_BOTTOM = 2, EDGE_LEFT = 3 };
enum Corner : uint8_t { CORNER_TOP_LEFT = 0, CORNER_TOP_RIGHT = 1, CORNER_BOTTOM_RIGHT = 2, CORNER_BOTTOM_LEFT = 3 };

// Physical LED strip layout around the screen, as seen by a viewer facing the TV.
struct LedLayout {
  uint16_t count[4] = {15, 15, 15, 15};  // LEDs on top, right, bottom, left edge (0 = edge not fitted)
  uint8_t startCorner = CORNER_TOP_LEFT; // corner where the strip's walk begins
  bool clockwise = true;                 // walk direction from the start corner
  bool reverse[4] = {false, false, false, false}; // flip LED order within one edge
  uint16_t offset = 0;                   // physical LED 0 sits this many LEDs further along the walk (start mid-edge)

  uint16_t total() const { return (uint16_t)(count[0] + count[1] + count[2] + count[3]); }
};

// Per-LED blend of up to four zones (bilinear over zone centres); weights sum to 256.
struct LedMapEntry {
  uint8_t zone[4];
  uint16_t weight[4];
};

class LedMapper {
  public:
    static constexpr uint16_t MAX_LAYOUT_LEDS = 2048;

    // Position of physical LED p on the screen border in normalised screen coordinates (0..1).
    // Returns false if p >= layout.total() or the layout is empty.
    static bool ledPosition(const LedLayout& layout, uint16_t p, float& u, float& v, uint8_t& edge);

    // Builds layout.total() entries for a cols x rows zone grid. False for an empty/oversized layout or bad grid.
    static bool build(const LedLayout& layout, uint8_t cols, uint8_t rows, LedMapEntry* out);

    static RGBColor sample(const LedMapEntry& e, const RGBColor* zones) {
      uint32_t r = 128, g = 128, b = 128; // rounding
      for (uint8_t k = 0; k < 4; k++) {
        const RGBColor& c = zones[e.zone[k]];
        r += (uint32_t)e.weight[k] * c.r; g += (uint32_t)e.weight[k] * c.g; b += (uint32_t)e.weight[k] * c.b;
      }
      return RGBColor{(uint8_t)(r >> 8), (uint8_t)(g >> 8), (uint8_t)(b >> 8)};
    }
};

} // namespace tvamb

#endif // WLED_TVAMB_CORE_LED_MAPPER_H
