#ifndef WLED_TVAMB_CORE_ZONE_AVERAGER_H
#define WLED_TVAMB_CORE_ZONE_AVERAGER_H

#include <stddef.h>
#include <stdint.h>
#include "rgb.h"

namespace tvamb {

struct AveragerConfig {
  // Pixels whose brightest channel is below this are ignored when averaging ("dark pixel skipping"),
  // so black bars and dark borders do not wash out a zone's colour. 0 disables skipping.
  uint8_t darkThreshold = 0;
  // ...but only if at least this share (of 256) of the zone's pixels is brighter than the threshold.
  // Otherwise the zone is genuinely dark and the plain average of all its pixels is used.
  uint8_t minBrightShare = 32; // 32/256 = 12.5 %
};

// Averages an RGB888 image into zones using a ZoneGrid lookup table. Fixed-size accumulators, no allocation.
class ZoneAverager {
  public:
    // rgb: imgPixels * 3 bytes (R,G,B); table: imgPixels zone indices (ZoneGrid::OUTSIDE = skip).
    // Zones without any pixel get black. Returns false if zoneCount is 0 or > MAX_ZONES.
    static bool average(const uint8_t* rgb, const uint8_t* table, size_t imgPixels, uint8_t zoneCount,
                        const AveragerConfig& cfg, RGBColor* out);
};

} // namespace tvamb

#endif // WLED_TVAMB_CORE_ZONE_AVERAGER_H
