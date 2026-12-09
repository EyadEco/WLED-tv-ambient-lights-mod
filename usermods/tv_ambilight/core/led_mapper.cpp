#include "led_mapper.h"

namespace tvamb {

// Walk model: starting at a corner, the strip follows the screen edges clockwise or counter-clockwise (viewer's view).
// Clockwise, edge e leaves corner e (TL->top, TR->right, BR->bottom, BL->left) and the edges run
//   top: left->right, right: top->bottom, bottom: right->left, left: bottom->top.
// Counter-clockwise, the walk leaves corner c along edge (c + 3) % 4 and every edge runs the opposite way.
bool LedMapper::ledPosition(const LedLayout& layout, uint16_t p, float& u, float& v, uint8_t& edge) {
  const uint16_t total = layout.total();
  if (total == 0 || p >= total) return false;
  uint16_t idx = (uint16_t)((p + (uint32_t)layout.offset) % total);

  const uint8_t start = layout.clockwise ? (layout.startCorner & 3) : (uint8_t)((layout.startCorner + 3) & 3);
  for (uint8_t step = 0; step < 4; step++) {
    const uint8_t e = layout.clockwise ? (uint8_t)((start + step) & 3) : (uint8_t)((start + 4 - step) & 3);
    const uint16_t n = layout.count[e];
    if (idx >= n) { idx -= n; continue; }
    float t = (idx + 0.5f) / n;                        // position along the edge in walk direction
    if (!layout.clockwise) t = 1.0f - t;               // express in clockwise direction
    if (layout.reverse[e]) t = 1.0f - t;
    switch (e) {
      case EDGE_TOP:    u = t;        v = 0.0f;     break;
      case EDGE_RIGHT:  u = 1.0f;     v = t;        break;
      case EDGE_BOTTOM: u = 1.0f - t; v = 1.0f;     break;
      default:          u = 0.0f;     v = 1.0f - t; break; // EDGE_LEFT
    }
    edge = e;
    return true;
  }
  return false; // unreachable: idx < total
}

// Bilinear weights over zone centres, clamped to the grid, so neighbouring LEDs blend smoothly across zone borders.
bool LedMapper::build(const LedLayout& layout, uint8_t cols, uint8_t rows, LedMapEntry* out) {
  const uint32_t total = (uint32_t)layout.count[0] + layout.count[1] + layout.count[2] + layout.count[3];
  if (!out || total == 0 || total > MAX_LAYOUT_LEDS || cols == 0 || rows == 0 || (unsigned)cols * rows > MAX_ZONES) return false;

  for (uint16_t p = 0; p < total; p++) {
    float u, v; uint8_t e;
    ledPosition(layout, p, u, v, e);
    float gx = u * cols - 0.5f, gy = v * rows - 0.5f; // grid coordinates, zone centres at integers
    if (gx < 0.0f) gx = 0.0f;
    if (gy < 0.0f) gy = 0.0f;
    if (gx > cols - 1) gx = (float)(cols - 1);
    if (gy > rows - 1) gy = (float)(rows - 1);
    const uint8_t x0 = (uint8_t)gx, y0 = (uint8_t)gy;
    const uint8_t x1 = x0 + 1 < cols ? x0 + 1 : x0;
    const uint8_t y1 = y0 + 1 < rows ? y0 + 1 : y0;
    const float fx = gx - x0, fy = gy - y0;

    LedMapEntry& m = out[p];
    m.zone[0] = (uint8_t)(y0 * cols + x0); m.zone[1] = (uint8_t)(y0 * cols + x1);
    m.zone[2] = (uint8_t)(y1 * cols + x0); m.zone[3] = (uint8_t)(y1 * cols + x1);
    m.weight[0] = (uint16_t)((1.0f - fx) * (1.0f - fy) * 256.0f + 0.5f);
    m.weight[1] = (uint16_t)(fx * (1.0f - fy) * 256.0f + 0.5f);
    m.weight[2] = (uint16_t)((1.0f - fx) * fy * 256.0f + 0.5f);
    const int rest = 256 - m.weight[0] - m.weight[1] - m.weight[2]; // exact sum of 256 despite rounding
    m.weight[3] = (uint16_t)(rest < 0 ? 0 : rest);
    if (rest < 0) m.weight[0] = (uint16_t)(m.weight[0] + rest);      // only possible by 1 LSB of rounding
  }
  return true;
}

} // namespace tvamb
