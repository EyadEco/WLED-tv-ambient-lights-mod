// Host unit tests for usermods/tv_ambilight/core (no Arduino, no IDF). Build: see test/host/run_tests.ps1
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "rgb.h"
#include "zone_grid.h"
#include "zone_averager.h"
#include "color_processor.h"
#include "smoother.h"
#include "led_mapper.h"

using namespace tvamb;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond) do { g_checks++; if (!(cond)) { g_failed++; std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_NEAR(a, b, tol) do { g_checks++; double _a = (a), _b = (b); if (std::fabs(_a - _b) > (tol)) { g_failed++; std::printf("  FAIL %s:%d: %s = %g, expected %g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
#define TEST(name) static void name(); struct name##_reg { name##_reg() { tests().push_back({#name, name}); } } name##_inst; static void name()

struct TestCase { const char* name; void (*fn)(); };
static std::vector<TestCase>& tests() { static std::vector<TestCase> t; return t; }

// ---------- helpers ----------
static std::vector<uint8_t> solidImage(uint16_t w, uint16_t h, RGBColor c) {
  std::vector<uint8_t> img((size_t)w * h * 3);
  for (size_t i = 0; i < (size_t)w * h; i++) { img[i * 3] = c.r; img[i * 3 + 1] = c.g; img[i * 3 + 2] = c.b; }
  return img;
}
static void setPx(std::vector<uint8_t>& img, uint16_t w, uint16_t x, uint16_t y, RGBColor c) {
  size_t i = ((size_t)y * w + x) * 3; img[i] = c.r; img[i + 1] = c.g; img[i + 2] = c.b;
}

// ---------- ZoneGrid ----------
TEST(grid_identity_4x4_assigns_quadrant_blocks) {
  ZoneGridConfig cfg; // 4x4, full image
  std::vector<uint8_t> t(40 * 32);
  CHECK(ZoneGrid::buildLookup(cfg, 40, 32, t.data()));
  CHECK(t[0] == 0);                    // top-left pixel -> zone 0
  CHECK(t[39] == 3);                   // top-right -> zone 3
  CHECK(t[31 * 40] == 12);             // bottom-left -> zone 12
  CHECK(t[31 * 40 + 39] == 15);        // bottom-right -> zone 15
  CHECK(t[8 * 40 + 10] == 1 * 4 + 1);  // (10,8): col 1 (10/40*4=1.06), row 1 (8.5/32*4=1.06)
  // every zone gets the same number of pixels when the image divides evenly
  int count[16] = {};
  for (uint8_t z : t) { CHECK(z < 16); if (z < 16) count[z]++; }
  for (int z = 0; z < 16; z++) CHECK(count[z] == 10 * 8);
}

TEST(grid_rejects_invalid_configs) {
  std::vector<uint8_t> t(16 * 16, 0xAB);
  ZoneGridConfig cfg;
  cfg.cols = 0;
  CHECK(!ZoneGrid::buildLookup(cfg, 16, 16, t.data()));
  cfg.cols = 9; cfg.rows = 8;          // 72 zones > MAX_ZONES
  CHECK(!ZoneGrid::buildLookup(cfg, 16, 16, t.data()));
  cfg = ZoneGridConfig();
  cfg.corners[1] = cfg.corners[0];     // degenerate quad
  cfg.corners[2] = cfg.corners[0];
  CHECK(!ZoneGrid::buildLookup(cfg, 16, 16, t.data()));
  CHECK(t[0] == 0xAB);                 // table untouched on failure
}

TEST(grid_inset_quad_marks_outside_pixels) {
  ZoneGridConfig cfg;
  cfg.cols = 1; cfg.rows = 1;
  cfg.corners[0] = {0.25f, 0.25f}; cfg.corners[1] = {0.75f, 0.25f};
  cfg.corners[2] = {0.75f, 0.75f}; cfg.corners[3] = {0.25f, 0.75f};
  std::vector<uint8_t> t(40 * 40);
  CHECK(ZoneGrid::buildLookup(cfg, 40, 40, t.data()));
  CHECK(t[0] == ZoneGrid::OUTSIDE);
  CHECK(t[20 * 40 + 20] == 0);
  CHECK(t[5 * 40 + 20] == ZoneGrid::OUTSIDE);
  int inside = 0;
  for (uint8_t z : t) if (z == 0) inside++;
  CHECK(inside == 20 * 20);
}

TEST(grid_homography_maps_corners_exactly) {
  ZoneGridConfig cfg; // trapezoid, like a camera looking up at a screen
  cfg.corners[0] = {0.2f, 0.1f}; cfg.corners[1] = {0.8f, 0.15f};
  cfg.corners[2] = {0.9f, 0.9f}; cfg.corners[3] = {0.1f, 0.85f};
  float u, v;
  CHECK(ZoneGrid::imageToScreen(cfg, 0.2f, 0.1f, u, v));  CHECK_NEAR(u, 0, 1e-4); CHECK_NEAR(v, 0, 1e-4);
  CHECK(ZoneGrid::imageToScreen(cfg, 0.8f, 0.15f, u, v)); CHECK_NEAR(u, 1, 1e-4); CHECK_NEAR(v, 0, 1e-4);
  CHECK(ZoneGrid::imageToScreen(cfg, 0.9f, 0.9f, u, v));  CHECK_NEAR(u, 1, 1e-4); CHECK_NEAR(v, 1, 1e-4);
  CHECK(ZoneGrid::imageToScreen(cfg, 0.1f, 0.85f, u, v)); CHECK_NEAR(u, 0, 1e-4); CHECK_NEAR(v, 1, 1e-4);
}

TEST(grid_mirror_and_rotation) {
  std::vector<uint8_t> t(40 * 40);
  ZoneGridConfig cfg; cfg.cols = 2; cfg.rows = 2;
  cfg.mirrorX = true;
  CHECK(ZoneGrid::buildLookup(cfg, 40, 40, t.data()));
  CHECK(t[0] == 1);                    // image top-left is now screen top-right
  cfg.mirrorX = false; cfg.mirrorY = true;
  CHECK(ZoneGrid::buildLookup(cfg, 40, 40, t.data()));
  CHECK(t[0] == 2);                    // image top-left is now screen bottom-left
  cfg.mirrorY = false; cfg.rotation = 1;  // screen rotated 90 deg clockwise in the image
  CHECK(ZoneGrid::buildLookup(cfg, 40, 40, t.data()));
  CHECK(t[0] == 2);                    // image top-left shows screen bottom-left
  CHECK(t[39] == 0);                   // image top-right shows screen top-left
  cfg.rotation = 2;
  CHECK(ZoneGrid::buildLookup(cfg, 40, 40, t.data()));
  CHECK(t[0] == 3);                    // upside down
}

// ---------- ZoneAverager ----------
TEST(averager_solid_image) {
  ZoneGridConfig cfg;
  std::vector<uint8_t> t(40 * 32);
  ZoneGrid::buildLookup(cfg, 40, 32, t.data());
  auto img = solidImage(40, 32, {10, 128, 250});
  RGBColor out[16];
  CHECK(ZoneAverager::average(img.data(), t.data(), 40 * 32, 16, AveragerConfig(), out));
  for (int z = 0; z < 16; z++) CHECK((out[z] == RGBColor{10, 128, 250}));
}

TEST(averager_per_zone_colours_and_outside_ignored) {
  std::vector<uint8_t> t = {0, 0, 1, 1, ZoneGrid::OUTSIDE, ZoneGrid::OUTSIDE};
  std::vector<uint8_t> img = {100, 0, 0,  200, 0, 0,   0, 50, 0,  0, 150, 0,   255, 255, 255,  255, 255, 255};
  RGBColor out[2];
  CHECK(ZoneAverager::average(img.data(), t.data(), 6, 2, AveragerConfig(), out));
  CHECK((out[0] == RGBColor{150, 0, 0}));
  CHECK((out[1] == RGBColor{0, 100, 0}));
}

TEST(averager_empty_zone_is_black_and_bad_count_rejected) {
  std::vector<uint8_t> t = {0, 0};
  std::vector<uint8_t> img = {10, 10, 10, 20, 20, 20};
  RGBColor out[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
  CHECK(ZoneAverager::average(img.data(), t.data(), 2, 3, AveragerConfig(), out));
  CHECK((out[1] == RGBColor{0, 0, 0}));
  CHECK(!ZoneAverager::average(img.data(), t.data(), 2, 0, AveragerConfig(), out));
  CHECK(!ZoneAverager::average(img.data(), t.data(), 2, MAX_ZONES + 1, AveragerConfig(), out));
}

TEST(averager_dark_skipping_keeps_colour_but_not_for_dark_scenes) {
  // zone with 75 % black bar pixels and 25 % red content
  std::vector<uint8_t> t(8, 0);
  std::vector<uint8_t> img(8 * 3, 0);
  img[0] = 200; img[3] = 200;          // 2 of 8 pixels red
  AveragerConfig cfg; cfg.darkThreshold = 16; cfg.minBrightShare = 32; // need >= 12.5 %
  RGBColor out[1];
  ZoneAverager::average(img.data(), t.data(), 8, 1, cfg, out);
  CHECK((out[0] == RGBColor{200, 0, 0}));  // black bar ignored
  cfg.darkThreshold = 0;
  ZoneAverager::average(img.data(), t.data(), 8, 1, cfg, out);
  CHECK((out[0] == RGBColor{50, 0, 0}));   // plain average

  // genuinely dark scene: all pixels below threshold -> plain average, not black, not boosted
  std::vector<uint8_t> dark(8 * 3, 8);
  cfg.darkThreshold = 16;
  ZoneAverager::average(dark.data(), t.data(), 8, 1, cfg, out);
  CHECK((out[0] == RGBColor{8, 8, 8}));
}

// ---------- ColorProcessor ----------
TEST(color_defaults_are_identity) {
  ColorProcessor cp;
  for (int v = 0; v < 256; v += 17) {
    RGBColor c{(uint8_t)v, (uint8_t)(255 - v), (uint8_t)(v / 2)};
    CHECK(cp.apply(c) == c);
  }
}

TEST(color_saturation_zero_gives_grey_and_boost_increases_spread) {
  ColorProcessor cp; ColorParams p; p.saturation = 0; cp.configure(p);
  RGBColor g = cp.apply({200, 100, 50});
  CHECK(g.r == g.g); CHECK(g.g == g.b);
  CHECK(g.r == luma({200, 100, 50}));
  p.saturation = 512; cp.configure(p);
  RGBColor s = cp.apply({150, 100, 100});
  CHECK(s.r > 150); CHECK(s.g < 100);
}

TEST(color_gains_brightness_and_limits) {
  ColorProcessor cp; ColorParams p;
  p.gainB = 128; cp.configure(p);
  CHECK((cp.apply({100, 100, 100}) == RGBColor{100, 100, 50}));
  p = ColorParams(); p.brightness = 512; cp.configure(p);
  CHECK((cp.apply({100, 50, 200}) == RGBColor{200, 100, 255}));      // clipped at 255
  p = ColorParams(); p.maxBrightness = 100; cp.configure(p);
  CHECK((cp.apply({200, 100, 0}) == RGBColor{100, 50, 0}));          // hue kept while limiting
  p = ColorParams(); p.minBrightness = 20; cp.configure(p);
  CHECK((cp.apply({0, 0, 0}) == RGBColor{20, 20, 20}));              // black -> dim white floor
  CHECK((cp.apply({10, 5, 0}) == RGBColor{20, 10, 0}));              // dark colour scaled up, hue kept
  CHECK((cp.apply({100, 5, 0}) == RGBColor{100, 5, 0}));             // above floor: untouched
}

TEST(color_gamma_darkens_midtones_keeps_ends) {
  ColorProcessor cp; ColorParams p; p.gammaX10 = 22; cp.configure(p);
  RGBColor c = cp.apply({0, 128, 255});
  CHECK(c.r == 0); CHECK(c.b == 255);
  CHECK(c.g < 70 && c.g > 45);         // 255 * 0.502^2.2 = ~56
}

TEST(color_live_overrides_and_gamma_lut_rebuild) {
  ColorProcessor cp; ColorParams p; p.gammaX10 = 22; p.maxBrightness = 200; cp.configure(p);
  const RGBColor g1 = cp.apply({0, 128, 0});
  cp.setLive(0, 256, 250);               // min brightness above max is limited to max
  CHECK(cp.params().minBrightness == 200);
  CHECK(cp.params().saturation == 0);
  cp.setLive(256, 256, 0);
  CHECK(cp.apply({0, 128, 0}) == g1);    // gamma LUT untouched by live changes
  p.gammaX10 = 10; cp.configure(p);      // gamma change rebuilds the LUT
  CHECK((cp.apply({0, 128, 0}) == RGBColor{0, 128, 0}));
}

TEST(color_black_frame_detection) {
  ColorProcessor cp;                   // threshold 6
  RGBColor dark[4] = {{0, 0, 0}, {5, 5, 5}, {2, 2, 2}, {0, 0, 0}};
  CHECK(cp.isBlackFrame(dark, 4));
  RGBColor scene[4] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {120, 80, 40}};
  CHECK(!cp.isBlackFrame(scene, 4));
  CHECK(cp.isBlackFrame(scene, 0));    // nothing to show counts as black
}

// ---------- Smoother ----------
TEST(smoother_blend_matches_spec_formula) {
  RGBColor prev{0, 100, 200}, next{200, 100, 0};
  CHECK((Smoother::blend(prev, next, 1.0f) == next));
  CHECK((Smoother::blend(prev, next, 0.0f) == prev));
  CHECK((Smoother::blend(prev, next, 0.25f) == RGBColor{50, 100, 150}));
}

TEST(smoother_alpha_from_time_constant) {
  CHECK_NEAR(Smoother::alphaFor(20, 0), 1.0, 1e-6);
  CHECK_NEAR(Smoother::alphaFor(100, 100), 1.0 - std::exp(-1.0), 1e-4);
  CHECK(Smoother::alphaFor(0, 100) == 0.0f);
  // two frames of 10 ms == one frame of 20 ms (rate independence)
  float a10 = Smoother::alphaFor(10, 200), a20 = Smoother::alphaFor(20, 200);
  CHECK_NEAR(1.0 - (1.0 - a10) * (1.0 - a10), a20, 1e-5);
}

TEST(smoother_first_update_jumps_then_converges_exactly) {
  Smoother s;
  RGBColor out[1];
  RGBColor a[1] = {{0, 0, 0}};
  s.update(a, 1, 0.1f, out);
  CHECK((out[0] == RGBColor{0, 0, 0}));
  RGBColor b[1] = {{255, 128, 1}};
  s.update(b, 1, 0.1f, out);
  CHECK(out[0].r > 20 && out[0].r < 30);   // ~10 % of the way
  for (int i = 0; i < 400; i++) s.update(b, 1, 0.05f, out);
  CHECK((out[0] == RGBColor{255, 128, 1})); // fixed point state reaches the exact target, no stall at 1 LSB
  s.reset();
  s.update(a, 1, 0.1f, out);
  CHECK((out[0] == RGBColor{0, 0, 0}));     // reset -> jump
}

// ---------- end-to-end: grid + averager on a synthetic frame ----------
TEST(pipeline_keystoned_screen_with_coloured_quadrants) {
  const uint16_t W = 40, H = 30;
  auto img = solidImage(W, H, {0, 0, 0}); // room is dark
  ZoneGridConfig cfg; cfg.cols = 2; cfg.rows = 2;
  cfg.corners[0] = {0.1f, 0.1f}; cfg.corners[1] = {0.9f, 0.1f};
  cfg.corners[2] = {0.9f, 0.9f}; cfg.corners[3] = {0.1f, 0.9f};
  const RGBColor q[4] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0}};
  for (uint16_t y = 0; y < H; y++) for (uint16_t x = 0; x < W; x++) {
    float u, v;
    ZoneGrid::imageToScreen(cfg, (x + 0.5f) / W, (y + 0.5f) / H, u, v);
    if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
    setPx(img, W, x, y, q[(v >= 0.5f) * 2 + (u >= 0.5f)]);
  }
  std::vector<uint8_t> t((size_t)W * H);
  CHECK(ZoneGrid::buildLookup(cfg, W, H, t.data()));
  RGBColor out[4];
  CHECK(ZoneAverager::average(img.data(), t.data(), (size_t)W * H, 4, AveragerConfig(), out));
  for (int z = 0; z < 4; z++) CHECK(out[z] == q[z]);
}

// ---------- LedMapper ----------
static int sumW(const LedMapEntry& e) { return e.weight[0] + e.weight[1] + e.weight[2] + e.weight[3]; }
static uint8_t edgeOf(const LedLayout& l, uint16_t p) { float u, v; uint8_t e = 0xFF; LedMapper::ledPosition(l, p, u, v, e); return e; }

TEST(mapper_clockwise_from_top_left) {
  LedLayout l; // 15 per edge, TL, clockwise
  float u, v; uint8_t e;
  CHECK(l.total() == 60);
  CHECK(LedMapper::ledPosition(l, 0, u, v, e));  CHECK(e == EDGE_TOP);    CHECK_NEAR(u, 0.5 / 15, 1e-5); CHECK_NEAR(v, 0, 1e-6);
  CHECK(LedMapper::ledPosition(l, 14, u, v, e)); CHECK(e == EDGE_TOP);    CHECK_NEAR(u, 14.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(l, 15, u, v, e)); CHECK(e == EDGE_RIGHT);  CHECK_NEAR(u, 1, 1e-6); CHECK_NEAR(v, 0.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(l, 30, u, v, e)); CHECK(e == EDGE_BOTTOM); CHECK_NEAR(u, 14.5 / 15, 1e-5); CHECK_NEAR(v, 1, 1e-6);
  CHECK(LedMapper::ledPosition(l, 59, u, v, e)); CHECK(e == EDGE_LEFT);   CHECK_NEAR(u, 0, 1e-6); CHECK_NEAR(v, 0.5 / 15, 1e-5);
  CHECK(!LedMapper::ledPosition(l, 60, u, v, e));
}

TEST(mapper_counterclockwise_and_start_corners) {
  LedLayout l; l.clockwise = false;      // from TL going down the left edge
  float u, v; uint8_t e;
  CHECK(LedMapper::ledPosition(l, 0, u, v, e));  CHECK(e == EDGE_LEFT);   CHECK_NEAR(v, 0.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(l, 15, u, v, e)); CHECK(e == EDGE_BOTTOM); CHECK_NEAR(u, 0.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(l, 30, u, v, e)); CHECK(e == EDGE_RIGHT);  CHECK_NEAR(v, 14.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(l, 45, u, v, e)); CHECK(e == EDGE_TOP);    CHECK_NEAR(u, 14.5 / 15, 1e-5);

  LedLayout b; b.startCorner = CORNER_BOTTOM_LEFT; // clockwise from bottom-left: up the left edge first
  CHECK(LedMapper::ledPosition(b, 0, u, v, e));  CHECK(e == EDGE_LEFT);   CHECK_NEAR(v, 14.5 / 15, 1e-5);
  CHECK(edgeOf(b, 15) == EDGE_TOP);
  LedLayout r; r.startCorner = CORNER_BOTTOM_RIGHT; r.clockwise = false; // ccw from bottom-right: up the right edge
  CHECK(LedMapper::ledPosition(r, 0, u, v, e));  CHECK(e == EDGE_RIGHT);  CHECK_NEAR(v, 14.5 / 15, 1e-5);
  CHECK(edgeOf(r, 15) == EDGE_TOP);
}

TEST(mapper_offset_reverse_and_unequal_edges) {
  LedLayout base, off; off.offset = 15;
  float u1, v1, u2, v2; uint8_t e1, e2;
  for (uint16_t p = 0; p < 60; p++) {
    LedMapper::ledPosition(off, p, u1, v1, e1);
    LedMapper::ledPosition(base, (uint16_t)((p + 15) % 60), u2, v2, e2);
    CHECK(e1 == e2); CHECK_NEAR(u1, u2, 1e-6); CHECK_NEAR(v1, v2, 1e-6);
  }
  LedLayout rev; rev.reverse[EDGE_TOP] = true;
  CHECK(LedMapper::ledPosition(rev, 0, u1, v1, e1)); CHECK(e1 == EDGE_TOP); CHECK_NEAR(u1, 14.5 / 15, 1e-5);
  CHECK(LedMapper::ledPosition(rev, 15, u1, v1, e1)); CHECK(e1 == EDGE_RIGHT); CHECK_NEAR(v1, 0.5 / 15, 1e-5); // other edges unchanged

  LedLayout tv; tv.count[EDGE_TOP] = 20; tv.count[EDGE_RIGHT] = 10; tv.count[EDGE_BOTTOM] = 0; tv.count[EDGE_LEFT] = 10; // no LEDs under a stand
  CHECK(tv.total() == 40);
  CHECK(edgeOf(tv, 19) == EDGE_TOP);
  CHECK(edgeOf(tv, 20) == EDGE_RIGHT);
  CHECK(edgeOf(tv, 30) == EDGE_LEFT);    // bottom skipped
}

TEST(mapper_build_weights_and_zone_choice) {
  LedLayout l;
  std::vector<LedMapEntry> m(l.total());
  CHECK(LedMapper::build(l, 4, 4, m.data()));
  for (auto& e : m) { CHECK(sumW(e) == 256); for (int k = 0; k < 4; k++) CHECK(e.zone[k] < 16); }
  RGBColor zones[16];
  for (int z = 0; z < 16; z++) zones[z] = RGBColor{(uint8_t)(z * 16), 0, 0};
  CHECK(LedMapper::sample(m[0], zones) == zones[0]);    // top-left corner LED -> zone 0 only
  CHECK(LedMapper::sample(m[14], zones) == zones[3]);   // top-right -> zone 3
  CHECK(LedMapper::sample(m[30], zones) == zones[15]);  // first bottom LED (right end) -> zone 15
  CHECK(LedMapper::sample(m[59], zones) == zones[0]);   // last left LED (top) -> zone 0
  // a top-edge LED never takes colour from rows below the top row
  for (int p = 0; p < 15; p++) for (int k = 0; k < 4; k++) if (m[p].weight[k]) CHECK(m[p].zone[k] < 4);

  LedLayout empty; for (auto& c : empty.count) c = 0;
  CHECK(!LedMapper::build(empty, 4, 4, m.data()));
  LedLayout huge; huge.count[0] = LedMapper::MAX_LAYOUT_LEDS; huge.count[1] = 1;
  CHECK(!LedMapper::build(huge, 4, 4, m.data()));
  CHECK(!LedMapper::build(l, 0, 4, m.data()));
  CHECK(!LedMapper::build(l, 9, 8, m.data())); // 72 zones > MAX_ZONES
}

TEST(mapper_transitions_are_smooth_along_an_edge) {
  // top row zones form a red ramp; along the top edge the LED colour must rise monotonically with small steps
  LedLayout l; l.count[EDGE_TOP] = 60;
  std::vector<LedMapEntry> m(l.total());
  CHECK(LedMapper::build(l, 4, 4, m.data()));
  RGBColor zones[16] = {};
  zones[0] = {0, 0, 0}; zones[1] = {80, 0, 0}; zones[2] = {160, 0, 0}; zones[3] = {240, 0, 0};
  int prev = -1, maxStep = 0;
  for (int p = 0; p < 60; p++) {
    int r = LedMapper::sample(m[p], zones).r;
    CHECK(r >= prev);
    if (prev >= 0 && r - prev > maxStep) maxStep = r - prev;
    prev = r;
  }
  CHECK(maxStep <= 6);                   // 80 per zone over 15 LEDs ~ 5.3 per LED, no jumps at zone borders
  CHECK(LedMapper::sample(m[0], zones).r == 0);
  CHECK(LedMapper::sample(m[59], zones).r == 240);
}

int main() {
  for (auto& tc : tests()) {
    int before = g_failed;
    tc.fn();
    std::printf("%s %s\n", g_failed == before ? "ok  " : "FAIL", tc.name);
  }
  std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
