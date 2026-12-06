/*
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    demos/IMX23/RT-IMX23-HELLO/lvgl/imx23_touch.c
 * @brief   Resistive touch filtering and calibration.
 *
 * @addtogroup LVGL_IMX23
 * @{
 */

#include <stddef.h>

#include "imx23_touch.h"

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* Signed division rounding half away from zero; den != 0. */
static int64_t div_round(int64_t num, int64_t den) {

  if (den < 0) {
    num = -num;
    den = -den;
  }
  return (num >= 0) ? (num + den / 2) / den : -((-num + den / 2) / den);
}

static bool fits_i32(int64_t v) {

  return (v >= INT32_MIN) && (v <= INT32_MAX);
}

static int32_t clamp(int64_t v, int32_t limit) {

  if (v < 0) {
    return 0;
  }
  return (v > limit) ? limit : (int32_t)v;
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

void imx23_touch_filter_reset(imx23_touch_filter_t *f) {

  f->pressed = false;
  f->last_ms = 0U;
  f->raw_x = 0;
  f->raw_y = 0;
}

/**
 * @brief   Feeds one driver result; returns the debounced pressed state.
 * @details While pressed, f->raw_x/raw_y hold the smoothed point. A
 *          released or failed sample keeps the previous point and only
 *          ends the press IMX23_TOUCH_RELEASE_MS after the last contact;
 *          an unstable sample counts as contact but does not move the
 *          point, and cannot start a press. now_ms is a free-running millisecond clock.
 */
bool imx23_touch_filter_update(imx23_touch_filter_t *f,
                               imx23_touch_sample_t sample,
                               int32_t raw_x, int32_t raw_y,
                               uint32_t now_ms) {

  if (sample == IMX23_TOUCH_PRESSED) {
    f->last_ms = now_ms;
    if (!f->pressed) {
      f->pressed = true;
      f->raw_x = raw_x;
      f->raw_y = raw_y;
    }
    else {
      f->raw_x += (raw_x - f->raw_x) / (1 << IMX23_TOUCH_SMOOTH_SHIFT);
      f->raw_y += (raw_y - f->raw_y) / (1 << IMX23_TOUCH_SMOOTH_SHIFT);
    }
  }
  else if (sample == IMX23_TOUCH_UNSTABLE) {
    /* Contact confirmed by the driver, only the position is noisy: keep
       the press alive and the last point. */
    if (f->pressed) {
      f->last_ms = now_ms;
    }
  }
  else if (f->pressed && (now_ms - f->last_ms >= IMX23_TOUCH_RELEASE_MS)) {
    f->pressed = false;
  }
  return f->pressed;
}

/**
 * @brief   Linear map from raw edge values (left/right, top/bottom).
 * @details An edge pair given high-to-low inverts that axis.
 * @return  false if a range is empty or the coefficients overflow.
 */
bool imx23_touch_cal_from_range(imx23_touch_cal_t *cal,
                                int32_t x_left, int32_t x_right,
                                int32_t y_top, int32_t y_bottom,
                                int32_t width, int32_t height) {
  int64_t a, c, e, f;

  if ((x_left == x_right) || (y_top == y_bottom) ||
      (width < 1) || (height < 1)) {
    return false;
  }
  a = div_round((int64_t)(width - 1) << 16, (int64_t)x_right - x_left);
  e = div_round((int64_t)(height - 1) << 16, (int64_t)y_bottom - y_top);
  c = -a * x_left;
  f = -e * y_top;
  if (!fits_i32(a) || !fits_i32(c) || !fits_i32(e) || !fits_i32(f)) {
    return false;
  }
  cal->a = (int32_t)a; cal->b = 0;            cal->c = (int32_t)c;
  cal->d = 0;          cal->e = (int32_t)e;   cal->f = (int32_t)f;
  return true;
}

/**
 * @brief   Solves the affine map from three non-collinear touched points.
 * @return  false if the raw points are (nearly) collinear or the
 *          coefficients overflow.
 */
bool imx23_touch_cal_from_points(imx23_touch_cal_t *cal,
                                 const imx23_touch_point_t screen[3],
                                 const imx23_touch_point_t raw[3]) {
  int64_t xr0 = raw[0].x, xr1 = raw[1].x, xr2 = raw[2].x;
  int64_t yr0 = raw[0].y, yr1 = raw[1].y, yr2 = raw[2].y;
  int64_t xs0 = screen[0].x, xs1 = screen[1].x, xs2 = screen[2].x;
  int64_t ys0 = screen[0].y, ys1 = screen[1].y, ys2 = screen[2].y;
  int64_t div, k[6];

  div = (xr0 - xr2) * (yr1 - yr2) - (xr1 - xr2) * (yr0 - yr2);
  /* Twice the raw triangle area; reject slivers (< ~1% of a 4096^2 panel). */
  if ((div > -150000) && (div < 150000)) {
    return false;
  }
  k[0] = (xs0 - xs2) * (yr1 - yr2) - (xs1 - xs2) * (yr0 - yr2);
  k[1] = (xr0 - xr2) * (xs1 - xs2) - (xs0 - xs2) * (xr1 - xr2);
  k[2] = yr0 * (xr2 * xs1 - xr1 * xs2) + yr1 * (xr0 * xs2 - xr2 * xs0) +
         yr2 * (xr1 * xs0 - xr0 * xs1);
  k[3] = (ys0 - ys2) * (yr1 - yr2) - (ys1 - ys2) * (yr0 - yr2);
  k[4] = (xr0 - xr2) * (ys1 - ys2) - (ys0 - ys2) * (xr1 - xr2);
  k[5] = yr0 * (xr2 * ys1 - xr1 * ys2) + yr1 * (xr0 * ys2 - xr2 * ys0) +
         yr2 * (xr1 * ys0 - xr0 * ys1);
  for (size_t i = 0U; i < 6U; i++) {
    k[i] = div_round(k[i] * 65536, div);
    if (!fits_i32(k[i])) {
      return false;
    }
  }
  cal->a = (int32_t)k[0]; cal->b = (int32_t)k[1]; cal->c = (int32_t)k[2];
  cal->d = (int32_t)k[3]; cal->e = (int32_t)k[4]; cal->f = (int32_t)k[5];
  return true;
}

/**
 * @brief   Maps a raw point to screen coordinates clamped to the display.
 */
void imx23_touch_cal_apply(const imx23_touch_cal_t *cal,
                           int32_t raw_x, int32_t raw_y,
                           int32_t width, int32_t height,
                           int32_t *x, int32_t *y) {
  int64_t sx = (int64_t)cal->a * raw_x + (int64_t)cal->b * raw_y + cal->c;
  int64_t sy = (int64_t)cal->d * raw_x + (int64_t)cal->e * raw_y + cal->f;

  *x = clamp(div_round(sx, 65536), width - 1);
  *y = clamp(div_round(sy, 65536), height - 1);
}

/** @} */
