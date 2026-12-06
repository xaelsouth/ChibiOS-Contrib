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
 * @file    demos/IMX23/RT-IMX23-HELLO/lvgl/imx23_touchcal.h
 * @brief   Interactive 3-point touch calibration on the LVGL display.
 *
 * @details Shows targets at three corners, solves the affine map from the
 *          averaged raw readings and checks it against a fourth corner
 *          before installing it in the port. Touches are hidden from the
 *          rest of the UI while it runs.
 *
 * @addtogroup LVGL_IMX23
 * @{
 */

#ifndef IMX23_TOUCHCAL_H
#define IMX23_TOUCHCAL_H

#include "imx23_lvgl.h"

/*===========================================================================*/
/* Module pre-compile time settings.                                         */
/*===========================================================================*/

/** @brief  Give up when a target is not touched within this time. */
#if !defined(IMX23_TOUCHCAL_TIMEOUT_MS) || defined(__DOXYGEN__)
#define IMX23_TOUCHCAL_TIMEOUT_MS       20000U
#endif

/*===========================================================================*/
/* Module data structures and types.                                         */
/*===========================================================================*/

typedef enum {
  IMX23_TOUCHCAL_OK = 0,
  IMX23_TOUCHCAL_NOT_RUNNING,           /**< LVGL or touch not started     */
  IMX23_TOUCHCAL_TIMEOUT,               /**< a target was not touched      */
  IMX23_TOUCHCAL_BAD_POINTS,            /**< raw points degenerate         */
  IMX23_TOUCHCAL_VERIFY_FAILED          /**< check corner too far off      */
} imx23_touchcal_result_t;

/**
 * @brief   Calibration run state; only the outputs are meant for callers.
 */
typedef struct {
  /* Outputs, valid after imx23_touchcal_run() returns. */
  imx23_touchcal_result_t result;
  imx23_touch_cal_t   cal;              /**< solved map (if solved)        */
  imx23_touch_point_t raw[4];           /**< averaged raw per target       */
  imx23_touch_point_t screen[4];        /**< target positions              */
  int32_t             verify_error;     /**< check corner error, pixels    */
  /* Internal. */
  imx23_lvgl_t       *lp;
  lv_obj_t           *overlay, *hline, *vline, *label;
  lv_timer_t         *timer;
  uint32_t            index, ticks, idle_ms, quiet_ms;
  int64_t             sum_x, sum_y;
  uint32_t            count;
  bool                down;
  bool                armed;            /**< released long enough to touch */
  binary_semaphore_t  done;
} imx23_touchcal_t;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  imx23_touchcal_result_t imx23_touchcal_run(imx23_lvgl_t *lp,
                                             imx23_touchcal_t *tc);
#ifdef __cplusplus
}
#endif

#endif /* IMX23_TOUCHCAL_H */

/** @} */
