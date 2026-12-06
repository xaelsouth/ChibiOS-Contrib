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
 * @file    demos/IMX23/RT-IMX23-HELLO/lvgl/imx23_touch.h
 * @brief   Resistive touch filtering and calibration (no OS/LVGL deps).
 *
 * @details The filter turns raw LRADC results into a debounced pointer:
 *          a release is reported only after IMX23_TOUCH_RELEASE_MS
 *          without a stable contact, so a pressure dip during a drag does
 *          not end the gesture, and unstable samples keep the last point.
 *
 *          Calibration is an affine map in 16.16 fixed point,
 *          screen = (A*xr + B*yr + C) >> 16 (likewise D, E, F for y), which
 *          covers per-axis scale, offset, inversion, axis swap and slight
 *          rotation. It comes from a raw range or from three touched points.
 *
 * @addtogroup LVGL_IMX23
 * @{
 */

#ifndef IMX23_TOUCH_H
#define IMX23_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

/*===========================================================================*/
/* Module pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   Time without a stable contact before a release is reported, ms.
 * @note    Measured in time, not samples: released reads return at once
 *          while pressed reads take several milliseconds.
 */
#if !defined(IMX23_TOUCH_RELEASE_MS) || defined(__DOXYGEN__)
#define IMX23_TOUCH_RELEASE_MS          150U
#endif

/**
 * @brief   Smoothing shift: each pressed sample moves the point by
 *          1/2^shift of the difference (0 disables smoothing).
 */
#if !defined(IMX23_TOUCH_SMOOTH_SHIFT) || defined(__DOXYGEN__)
#define IMX23_TOUCH_SMOOTH_SHIFT        1U
#endif

/*===========================================================================*/
/* Module data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   One raw reading as classified by the driver.
 */
typedef enum {
  IMX23_TOUCH_PRESSED = 0,      /**< stable contact, raw values valid      */
  IMX23_TOUCH_RELEASED,         /**< no contact                            */
  IMX23_TOUCH_UNSTABLE,         /**< contact, but noisy samples            */
  IMX23_TOUCH_ERROR             /**< conversion failed                     */
} imx23_touch_sample_t;

/**
 * @brief   Affine raw-to-screen map, 16.16 fixed point.
 */
typedef struct {
  int32_t a, b, c;              /**< x = (a*xr + b*yr + c) >> 16           */
  int32_t d, e, f;              /**< y = (d*xr + e*yr + f) >> 16           */
} imx23_touch_cal_t;

/**
 * @brief   A raw or screen coordinate pair.
 */
typedef struct {
  int32_t x, y;
} imx23_touch_point_t;

/**
 * @brief   Debounce/smoothing state.
 */
typedef struct {
  bool     pressed;             /**< debounced state                       */
  uint32_t last_ms;             /**< time of the last pressed sample       */
  int32_t  raw_x, raw_y;        /**< smoothed raw point (valid once down)  */
} imx23_touch_filter_t;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void imx23_touch_filter_reset(imx23_touch_filter_t *f);
  bool imx23_touch_filter_update(imx23_touch_filter_t *f,
                                 imx23_touch_sample_t sample,
                                 int32_t raw_x, int32_t raw_y,
                                 uint32_t now_ms);
  bool imx23_touch_cal_from_range(imx23_touch_cal_t *cal,
                                  int32_t x_left, int32_t x_right,
                                  int32_t y_top, int32_t y_bottom,
                                  int32_t width, int32_t height);
  bool imx23_touch_cal_from_points(imx23_touch_cal_t *cal,
                                   const imx23_touch_point_t screen[3],
                                   const imx23_touch_point_t raw[3]);
  void imx23_touch_cal_apply(const imx23_touch_cal_t *cal,
                             int32_t raw_x, int32_t raw_y,
                             int32_t width, int32_t height,
                             int32_t *x, int32_t *y);
#ifdef __cplusplus
}
#endif

#endif /* IMX23_TOUCH_H */

/** @} */
