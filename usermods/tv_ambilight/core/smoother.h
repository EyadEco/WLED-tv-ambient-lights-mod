#ifndef WLED_TVAMB_CORE_SMOOTHER_H
#define WLED_TVAMB_CORE_SMOOTHER_H

#include <stdint.h>
#include "rgb.h"

namespace tvamb {

// Temporal smoothing: output = alpha * new + (1 - alpha) * previous.
// alpha is derived from a time constant so smoothing looks the same at any render rate:
//   alpha = 1 - exp(-dt / tau)
// State is kept in 8.8 fixed point so slow fades still converge to the exact target instead of stalling.
class Smoother {
  public:
    // Spec form with an explicit alpha (0..1), used by tests and callers that run at a fixed rate.
    static RGBColor blend(const RGBColor& previous, const RGBColor& next, float alpha);
    // alpha for a frame of dtMs with time constant tauMs (tauMs == 0 -> 1.0 = no smoothing).
    static float alphaFor(uint32_t dtMs, uint32_t tauMs);

    void reset() { _primed = false; }
    // Moves count states towards target and writes the current outputs. First call after reset() jumps to target.
    void update(const RGBColor* target, uint8_t count, float alpha, RGBColor* out);

  private:
    uint16_t _state[MAX_ZONES][3] = {};
    bool _primed = false;
};

} // namespace tvamb

#endif // WLED_TVAMB_CORE_SMOOTHER_H
