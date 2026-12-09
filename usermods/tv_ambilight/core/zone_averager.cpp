#include "zone_averager.h"
#include "zone_grid.h"

namespace tvamb {

bool ZoneAverager::average(const uint8_t* rgb, const uint8_t* table, size_t imgPixels, uint8_t zoneCount,
                           const AveragerConfig& cfg, RGBColor* out) {
  if (!rgb || !table || !out || zoneCount == 0 || zoneCount > MAX_ZONES) return false;

  // all pixels / bright pixels only; 32-bit sums are enough for 255 * 65535 pixels per zone
  uint32_t sum[MAX_ZONES][3] = {};
  uint32_t bsum[MAX_ZONES][3] = {};
  uint32_t cnt[MAX_ZONES] = {};
  uint32_t bcnt[MAX_ZONES] = {};
  const uint8_t thr = cfg.darkThreshold;

  const uint8_t* p = rgb;
  for (size_t i = 0; i < imgPixels; i++, p += 3) {
    const uint8_t z = table[i];
    if (z >= zoneCount) continue; // OUTSIDE or a zone beyond the requested count
    sum[z][0] += p[0]; sum[z][1] += p[1]; sum[z][2] += p[2];
    cnt[z]++;
    if (thr) {
      const uint8_t m = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2]) : (p[1] > p[2] ? p[1] : p[2]);
      if (m >= thr) { bsum[z][0] += p[0]; bsum[z][1] += p[1]; bsum[z][2] += p[2]; bcnt[z]++; }
    }
  }

  for (uint8_t z = 0; z < zoneCount; z++) {
    const uint32_t* s = sum[z];
    uint32_t n = cnt[z];
    // use bright pixels only when there are enough of them; a genuinely dark zone keeps its plain average
    if (thr && bcnt[z] && (uint64_t)bcnt[z] * 256u >= (uint64_t)cfg.minBrightShare * cnt[z]) { s = bsum[z]; n = bcnt[z]; }
    if (n == 0) { out[z] = RGBColor{0, 0, 0}; continue; }
    out[z] = RGBColor{(uint8_t)((s[0] + n / 2) / n), (uint8_t)((s[1] + n / 2) / n), (uint8_t)((s[2] + n / 2) / n)};
  }
  return true;
}

} // namespace tvamb
