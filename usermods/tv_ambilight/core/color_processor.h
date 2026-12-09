#ifndef WLED_TVAMB_CORE_COLOR_PROCESSOR_H
#define WLED_TVAMB_CORE_COLOR_PROCESSOR_H

#include <stdint.h>
#include "rgb.h"

namespace tvamb {

// Fixed-point factors use 256 = 1.0.
struct ColorParams {
  uint16_t gainR = 256, gainG = 256, gainB = 256; // calibration (white balance of camera + screen), 0..1024
  uint16_t saturation = 256;                      // 0 = grey, 256 = unchanged, up to 768
  uint16_t brightness = 256;                      // extra gain on top of WLED's master brightness, 0..1024
  uint8_t gammaX10 = 10;                          // 10 = off; >10 darkens mid-tones (camera linearisation), 5..30
  uint8_t minBrightness = 0;                      // floor for the brightest channel (keeps LEDs glowing)
  uint8_t maxBrightness = 255;                    // ceiling for the brightest channel
  uint8_t blackThreshold = 6;                     // frame mean luma at/below this counts as a black screen
};

// Per-zone colour correction. configure() builds a gamma LUT once; apply() is integer-only.
class ColorProcessor {
  public:
    ColorProcessor() { configure(ColorParams()); }
    void configure(const ColorParams& p);                // rebuilds the gamma LUT only if gamma changed
    const ColorParams& params() const { return _p; }
    // Cheap per-frame override for values driven by effect sliders (no LUT rebuild).
    void setLive(uint16_t saturation, uint16_t brightness, uint8_t minBrightness);

    // Order: calibration gains -> saturation -> gamma -> brightness gain -> max/min brightness.
    RGBColor apply(const RGBColor& c) const;

    // True when the mean luma of all zones is at/below the black threshold (TV off, black frame, fade).
    bool isBlackFrame(const RGBColor* zones, uint8_t count) const;

  private:
    ColorParams _p;
    uint8_t _gammaLut[256];
    uint8_t _lutGamma = 0;                             // gammaX10 the LUT was built for (0 = not built)
};

} // namespace tvamb

#endif // WLED_TVAMB_CORE_COLOR_PROCESSOR_H
