#include "smoother.h"
#include <math.h>

namespace tvamb {

RGBColor Smoother::blend(const RGBColor& previous, const RGBColor& next, float alpha) {
  if (alpha <= 0.0f) return previous;
  if (alpha >= 1.0f) return next;
  const float k = 1.0f - alpha;
  return RGBColor{(uint8_t)(alpha * next.r + k * previous.r + 0.5f),
                  (uint8_t)(alpha * next.g + k * previous.g + 0.5f),
                  (uint8_t)(alpha * next.b + k * previous.b + 0.5f)};
}

float Smoother::alphaFor(uint32_t dtMs, uint32_t tauMs) {
  if (tauMs == 0) return 1.0f;
  if (dtMs == 0) return 0.0f;
  return 1.0f - expf(-(float)dtMs / (float)tauMs);
}

void Smoother::update(const RGBColor* target, uint8_t count, float alpha, RGBColor* out) {
  if (count > MAX_ZONES) count = MAX_ZONES;
  if (alpha < 0.0f) alpha = 0.0f;
  if (alpha > 1.0f) alpha = 1.0f;
  for (uint8_t i = 0; i < count; i++) {
    const uint8_t t[3] = {target[i].r, target[i].g, target[i].b};
    for (uint8_t c = 0; c < 3; c++) {
      const int32_t goal = (int32_t)t[c] << 8;
      int32_t s = _primed ? _state[i][c] : goal;
      const int32_t diff = goal - s;
      int32_t step = (int32_t)(diff * alpha);
      if (step == 0 && diff != 0 && alpha > 0.0f) step = diff > 0 ? 1 : -1; // never stall short of the target
      s += step;
      _state[i][c] = (uint16_t)s;
    }
    // state never overshoots its goal (<= 255 << 8), so rounding cannot exceed 255
    out[i] = RGBColor{(uint8_t)((_state[i][0] + 128) >> 8), (uint8_t)((_state[i][1] + 128) >> 8), (uint8_t)((_state[i][2] + 128) >> 8)};
  }
  _primed = true;
}

} // namespace tvamb
