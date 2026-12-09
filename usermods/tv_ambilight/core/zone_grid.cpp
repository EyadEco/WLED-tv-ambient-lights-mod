#include "zone_grid.h"
#include <math.h>

namespace tvamb {

namespace {

// Projective map from the unit square (u,v) to the screen quad in image space:
//   x = (a u + b v + c) / (g u + h v + 1),  y = (d u + e v + f) / (g u + h v + 1)
// Closed form for square-to-quad, after P. Heckbert, "Fundamentals of Texture Mapping and Image Warping" (1989), sec. 2.2.3.
struct Homography { double m[3][3]; };

bool squareToQuad(const PointF q[4], Homography& H) {
  const double x0 = q[0].x, y0 = q[0].y; // (0,0) top-left
  const double x1 = q[1].x, y1 = q[1].y; // (1,0) top-right
  const double x2 = q[2].x, y2 = q[2].y; // (1,1) bottom-right
  const double x3 = q[3].x, y3 = q[3].y; // (0,1) bottom-left
  const double dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3;
  const double dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;
  double g = 0, h = 0;
  if (fabs(dx3) > 1e-12 || fabs(dy3) > 1e-12) {
    const double det = dx1 * dy2 - dx2 * dy1;
    if (fabs(det) < 1e-12) return false;
    g = (dx3 * dy2 - dx2 * dy3) / det;
    h = (dx1 * dy3 - dx3 * dy1) / det;
  }
  H.m[0][0] = x1 - x0 + g * x1; H.m[0][1] = x3 - x0 + h * x3; H.m[0][2] = x0;
  H.m[1][0] = y1 - y0 + g * y1; H.m[1][1] = y3 - y0 + h * y3; H.m[1][2] = y0;
  H.m[2][0] = g;                H.m[2][1] = h;                H.m[2][2] = 1.0;
  return true;
}

bool invert(const Homography& A, Homography& R) {
  const double (*m)[3] = A.m;
  const double c00 = m[1][1] * m[2][2] - m[1][2] * m[2][1];
  const double c01 = m[1][2] * m[2][0] - m[1][0] * m[2][2];
  const double c02 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
  const double det = m[0][0] * c00 + m[0][1] * c01 + m[0][2] * c02;
  if (fabs(det) < 1e-12) return false;
  const double inv = 1.0 / det;
  R.m[0][0] = c00 * inv;
  R.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * inv;
  R.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * inv;
  R.m[1][0] = c01 * inv;
  R.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * inv;
  R.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * inv;
  R.m[2][0] = c02 * inv;
  R.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * inv;
  R.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * inv;
  return true;
}

// Screen corners (TL, TR, BR, BL) after applying rotation and mirroring to the configured corners.
void effectiveCorners(const ZoneGridConfig& cfg, PointF out[4]) {
  const uint8_t rot = cfg.rotation & 3;
  PointF r[4];
  for (uint8_t i = 0; i < 4; i++) r[i] = cfg.corners[(i + rot) & 3];
  if (cfg.mirrorX) { PointF t = r[0]; r[0] = r[1]; r[1] = t; t = r[2]; r[2] = r[3]; r[3] = t; }
  if (cfg.mirrorY) { PointF t = r[0]; r[0] = r[3]; r[3] = t; t = r[1]; r[1] = r[2]; r[2] = t; }
  for (uint8_t i = 0; i < 4; i++) out[i] = r[i];
}

bool imageToScreenH(const Homography& inv, double x, double y, float& u, float& v) {
  const double w = inv.m[2][0] * x + inv.m[2][1] * y + inv.m[2][2];
  if (fabs(w) < 1e-12) return false;
  u = (float)((inv.m[0][0] * x + inv.m[0][1] * y + inv.m[0][2]) / w);
  v = (float)((inv.m[1][0] * x + inv.m[1][1] * y + inv.m[1][2]) / w);
  return true;
}

bool buildInverse(const ZoneGridConfig& cfg, Homography& inv) {
  PointF q[4];
  effectiveCorners(cfg, q);
  Homography fwd;
  return squareToQuad(q, fwd) && invert(fwd, inv);
}

} // namespace

bool ZoneGrid::isValid(const ZoneGridConfig& cfg) {
  const unsigned zones = (unsigned)cfg.cols * cfg.rows;
  if (cfg.cols == 0 || cfg.rows == 0 || zones > MAX_ZONES) return false;
  Homography inv;
  return buildInverse(cfg, inv);
}

bool ZoneGrid::imageToScreen(const ZoneGridConfig& cfg, float x, float y, float& u, float& v) {
  Homography inv;
  if (!buildInverse(cfg, inv)) return false;
  return imageToScreenH(inv, x, y, u, v);
}

bool ZoneGrid::buildLookup(const ZoneGridConfig& cfg, uint16_t imgW, uint16_t imgH, uint8_t* table) {
  const unsigned zones = (unsigned)cfg.cols * cfg.rows;
  if (!table || imgW == 0 || imgH == 0 || cfg.cols == 0 || cfg.rows == 0 || zones > MAX_ZONES) return false;
  Homography inv;
  if (!buildInverse(cfg, inv)) return false;

  const double sx = 1.0 / imgW, sy = 1.0 / imgH;
  for (uint16_t y = 0; y < imgH; y++) {
    for (uint16_t x = 0; x < imgW; x++) {
      float u, v;
      uint8_t zone = OUTSIDE;
      // sample at the pixel centre
      if (imageToScreenH(inv, (x + 0.5) * sx, (y + 0.5) * sy, u, v) && u >= 0.0f && u < 1.0f && v >= 0.0f && v < 1.0f) {
        uint8_t col = (uint8_t)(u * cfg.cols);
        uint8_t row = (uint8_t)(v * cfg.rows);
        if (col >= cfg.cols) col = cfg.cols - 1; // float rounding guard
        if (row >= cfg.rows) row = cfg.rows - 1;
        zone = (uint8_t)(row * cfg.cols + col);
      }
      table[(size_t)y * imgW + x] = zone;
    }
  }
  return true;
}

} // namespace tvamb
