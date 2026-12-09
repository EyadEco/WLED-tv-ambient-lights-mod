#include "color_processor.h"
#include <math.h>

namespace tvamb {

static uint16_t clampU16(uint16_t v, uint16_t lo, uint16_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

void ColorProcessor::configure(const ColorParams& p) {
  _p = p;
  _p.gainR = clampU16(p.gainR, 0, 1024);
  _p.gainG = clampU16(p.gainG, 0, 1024);
  _p.gainB = clampU16(p.gainB, 0, 1024);
  _p.saturation = clampU16(p.saturation, 0, 768);
  _p.brightness = clampU16(p.brightness, 0, 1024);
  _p.gammaX10 = (uint8_t)clampU16(p.gammaX10, 5, 30);
  if (_p.minBrightness > _p.maxBrightness) _p.minBrightness = _p.maxBrightness;

  if (_lutGamma == _p.gammaX10) return;
  if (_p.gammaX10 == 10) {
    for (int i = 0; i < 256; i++) _gammaLut[i] = (uint8_t)i; // exact identity
  } else {
    const float g = _p.gammaX10 / 10.0f;
    for (int i = 0; i < 256; i++) _gammaLut[i] = clamp8((int)lroundf(255.0f * powf(i / 255.0f, g)));
  }
  _lutGamma = _p.gammaX10;
}

void ColorProcessor::setLive(uint16_t saturation, uint16_t brightness, uint8_t minBrightness) {
  _p.saturation = clampU16(saturation, 0, 768);
  _p.brightness = clampU16(brightness, 0, 1024);
  _p.minBrightness = minBrightness > _p.maxBrightness ? _p.maxBrightness : minBrightness;
}

// Scale all channels so the brightest becomes target (keeps hue).
static RGBColor scaleToMax(const RGBColor& c, uint8_t m, uint8_t target) {
  return RGBColor{(uint8_t)((c.r * target + m / 2) / m), (uint8_t)((c.g * target + m / 2) / m), (uint8_t)((c.b * target + m / 2) / m)};
}

RGBColor ColorProcessor::apply(const RGBColor& in) const {
  int r = (in.r * _p.gainR) >> 8;
  int g = (in.g * _p.gainG) >> 8;
  int b = (in.b * _p.gainB) >> 8;
  RGBColor c{clamp8(r), clamp8(g), clamp8(b)};

  if (_p.saturation != 256) {
    const int l = luma(c);
    const int s = _p.saturation;
    c = RGBColor{clamp8(l + (c.r - l) * s / 256), clamp8(l + (c.g - l) * s / 256), clamp8(l + (c.b - l) * s / 256)};
  }

  c = RGBColor{_gammaLut[c.r], _gammaLut[c.g], _gammaLut[c.b]};

  if (_p.brightness != 256) {
    const unsigned k = _p.brightness;
    c = RGBColor{clamp8((int)((c.r * k) >> 8)), clamp8((int)((c.g * k) >> 8)), clamp8((int)((c.b * k) >> 8))};
  }

  const uint8_t m = maxChannel(c);
  if (m > _p.maxBrightness) c = scaleToMax(c, m, _p.maxBrightness);
  else if (m < _p.minBrightness) {
    c = (m == 0) ? RGBColor{_p.minBrightness, _p.minBrightness, _p.minBrightness} : scaleToMax(c, m, _p.minBrightness);
  }
  return c;
}

bool ColorProcessor::isBlackFrame(const RGBColor* zones, uint8_t count) const {
  if (!zones || count == 0) return true;
  uint32_t sum = 0;
  for (uint8_t i = 0; i < count; i++) sum += luma(zones[i]);
  return sum <= (uint32_t)_p.blackThreshold * count;
}

} // namespace tvamb
