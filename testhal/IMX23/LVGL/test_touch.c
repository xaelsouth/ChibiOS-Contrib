/* Host tests for the demo's resistive touch filter and calibration. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "imx23_touch.h"

enum { W = 480, H = 272 };

static void check_filter_debounce(void) {
  imx23_touch_filter_t f;
  uint32_t t = 1000;
  unsigned i;

  imx23_touch_filter_reset(&f);
  assert(!imx23_touch_filter_update(&f, IMX23_TOUCH_RELEASED, 0, 0, t));
  assert(imx23_touch_filter_update(&f, IMX23_TOUCH_PRESSED, 1000, 2000, t));
  assert(f.raw_x == 1000 && f.raw_y == 2000);

  /* A drag with dropout bursts shorter than the release time (fast
     released reads, slow pressed ones) stays pressed. */
  for (i = 0; i < 20; i++) {
    unsigned k;
    for (k = 0; k < 6; k++) {
      t += 10;
      assert(imx23_touch_filter_update(&f, (k & 1) ? IMX23_TOUCH_UNSTABLE :
                                       IMX23_TOUCH_RELEASED, 0, 0, t));
    }
    t += 18;
    assert(imx23_touch_filter_update(&f, IMX23_TOUCH_PRESSED,
                                     1000 + 10 * (int)i, 2000, t));
  }
  assert(f.raw_x > 1000 && f.raw_x < 1200);

  /* Unstable samples keep a press alive without moving the point... */
  {
    int32_t x0 = f.raw_x;
    for (i = 0; i < 30; i++) {
      t += 12;
      assert(imx23_touch_filter_update(&f, IMX23_TOUCH_UNSTABLE, 4000, 4000, t));
    }
    assert(f.raw_x == x0);
  }
  /* ...but cannot start one. */
  {
    imx23_touch_filter_t g;
    imx23_touch_filter_reset(&g);
    assert(!imx23_touch_filter_update(&g, IMX23_TOUCH_UNSTABLE, 1, 1, 5));
  }

  /* Released exactly IMX23_TOUCH_RELEASE_MS after the last contact. */
  assert(imx23_touch_filter_update(&f, IMX23_TOUCH_ERROR, 0, 0,
                                   t + IMX23_TOUCH_RELEASE_MS - 1));
  assert(!imx23_touch_filter_update(&f, IMX23_TOUCH_RELEASED, 0, 0,
                                    t + IMX23_TOUCH_RELEASE_MS));

  /* A new press starts from its own point; the clock may wrap. */
  t = UINT32_MAX - 5;
  assert(imx23_touch_filter_update(&f, IMX23_TOUCH_PRESSED, 3000, 500, t));
  assert(f.raw_x == 3000 && f.raw_y == 500);
  assert(imx23_touch_filter_update(&f, IMX23_TOUCH_RELEASED, 0, 0, t + 20));
}

static void check_range(void) {
  imx23_touch_cal_t cal;
  int32_t x, y;

  /* Board fallback: X 0..4095 left to right, Y inverted. */
  assert(imx23_touch_cal_from_range(&cal, 0, 4095, 4095, 0, W, H));
  imx23_touch_cal_apply(&cal, 0, 4095, W, H, &x, &y);
  assert(x == 0 && y == 0);
  imx23_touch_cal_apply(&cal, 4095, 0, W, H, &x, &y);
  assert(x == W - 1 && y == H - 1);
  imx23_touch_cal_apply(&cal, 2048, 2048, W, H, &x, &y);
  assert(abs(x - W / 2) <= 1 && abs(y - H / 2) <= 1);
  /* Out-of-range raw values clamp to the display. */
  imx23_touch_cal_apply(&cal, -500, 9000, W, H, &x, &y);
  assert(x == 0 && y == 0);
  assert(!imx23_touch_cal_from_range(&cal, 100, 100, 0, 4095, W, H));
}

/* Synthetic panel: swapped axes, offsets and inversion. */
static imx23_touch_point_t panel_raw(int32_t sx, int32_t sy) {
  imx23_touch_point_t r = { 3800 - sy * 13, 250 + sx * 7 };
  return r;
}

static void check_points(void) {
  imx23_touch_point_t screen[3] = { { 48, 27 }, { 431, 27 }, { 48, 244 } };
  imx23_touch_point_t raw[3], bad[3];
  imx23_touch_cal_t cal;
  int32_t x, y, sx, sy;
  unsigned i;

  for (i = 0; i < 3; i++) raw[i] = panel_raw(screen[i].x, screen[i].y);
  assert(imx23_touch_cal_from_points(&cal, screen, raw));
  for (sy = 0; sy < H; sy += 17) {
    for (sx = 0; sx < W; sx += 23) {
      imx23_touch_point_t r = panel_raw(sx, sy);
      imx23_touch_cal_apply(&cal, r.x, r.y, W, H, &x, &y);
      assert(abs(x - sx) <= 1 && abs(y - sy) <= 1);
    }
  }

  /* Collinear points are rejected. */
  for (i = 0; i < 3; i++) bad[i] = (imx23_touch_point_t){ 500 + 1000 * (int)i, 600 + 1000 * (int)i };
  assert(!imx23_touch_cal_from_points(&cal, screen, bad));
}

int main(void) {
  check_filter_debounce();
  check_range();
  check_points();
  puts("touch filter/calibration tests passed");
  return 0;
}
