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
 * @file    demos/IMX23/RT-IMX23-HELLO/lvgl/imx23_touchcal.c
 * @brief   Interactive 3-point touch calibration on the LVGL display.
 *
 * @addtogroup LVGL_IMX23
 * @{
 */

#include "hal.h"

#include <string.h>

#include "imx23_touchcal.h"

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

#define TC_PERIOD_MS        20U     /* state machine period                 */
#define TC_SKIP_TICKS       3U      /* ignore the first ticks of a press    */
#define TC_MIN_SAMPLES      5U      /* ticks averaged per target            */
#define TC_CROSS            21      /* crosshair arm length, pixels         */
#define TC_POINTS           4U      /* three to solve, one to verify        */
#define TC_REARM_MS         300U    /* release needed before the next target */
#define TC_MIN_RAW_DIST     400     /* raw distance between distinct targets */

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

static int32_t iabs32(int32_t v) {

  return (v < 0) ? -v : v;
}

static void tc_show_target(imx23_touchcal_t *tc) {
  const imx23_touch_point_t *p = &tc->screen[tc->index];

  lv_obj_set_pos(tc->hline, p->x - TC_CROSS / 2, p->y);
  lv_obj_set_pos(tc->vline, p->x, p->y - TC_CROSS / 2);
  lv_label_set_text_fmt(tc->label, "Touch calibration %lu/%u\n"
                        "Press and release the cross",
                        (unsigned long)(tc->index + 1U), TC_POINTS);
  tc->idle_ms = 0U;
}

/* LVGL thread. Removes the screen, restores touches and wakes the caller. */
static void tc_finish(imx23_touchcal_t *tc, imx23_touchcal_result_t result) {

  lv_timer_delete(tc->timer);
  lv_obj_delete(tc->overlay);
  if (result == IMX23_TOUCHCAL_OK) {
    tc->lp->cal = tc->cal;
  }
  tc->lp->touch_raw_mode = false;
  tc->result = result;
  chBSemSignal(&tc->done);
}

/* LVGL thread. Called with the averaged raw point of the current target. */
static void tc_capture(imx23_touchcal_t *tc) {
  imx23_lvgl_t *lp = tc->lp;
  int32_t x, y;
  imx23_touch_point_t r;

  r.x = (int32_t)(tc->sum_x / (int64_t)tc->count);
  r.y = (int32_t)(tc->sum_y / (int64_t)tc->count);
  tc->armed = false;
  tc->quiet_ms = 0U;
  /* A press split by a contact dropout would otherwise fill two targets
     with the same corner. */
  for (uint32_t j = 0U; j < tc->index; j++) {
    if (iabs32(r.x - tc->raw[j].x) + iabs32(r.y - tc->raw[j].y) <
        TC_MIN_RAW_DIST) {
      lv_label_set_text_fmt(tc->label, "Touch calibration %lu/%u\n"
                            "Same spot as before - lift, then touch the cross",
                            (unsigned long)(tc->index + 1U), TC_POINTS);
      return;
    }
  }
  tc->raw[tc->index] = r;
  tc->index++;
  if (tc->index == 3U) {
    if (!imx23_touch_cal_from_points(&tc->cal, tc->screen, tc->raw)) {
      tc_finish(tc, IMX23_TOUCHCAL_BAD_POINTS);
      return;
    }
  }
  else if (tc->index == TC_POINTS) {
    const imx23_touch_point_t *want = &tc->screen[TC_POINTS - 1U];
    int32_t limit = (int32_t)((lp->hor_res > lp->ver_res ?
                               lp->hor_res : lp->ver_res) / 32U);

    imx23_touch_cal_apply(&tc->cal, tc->raw[TC_POINTS - 1U].x,
                          tc->raw[TC_POINTS - 1U].y, (int32_t)lp->hor_res,
                          (int32_t)lp->ver_res, &x, &y);
    tc->verify_error = iabs32(x - want->x) > iabs32(y - want->y) ?
                       iabs32(x - want->x) : iabs32(y - want->y);
    tc_finish(tc, tc->verify_error <= limit ? IMX23_TOUCHCAL_OK :
                                              IMX23_TOUCHCAL_VERIFY_FAILED);
    return;
  }
  tc_show_target(tc);
}

/* LVGL timer. The indev read callback keeps lp->filter current. */
static void tc_timer_cb(lv_timer_t *timer) {
  imx23_touchcal_t *tc = (imx23_touchcal_t *)lv_timer_get_user_data(timer);
  const imx23_touch_filter_t *f = &tc->lp->filter;

  if (!tc->armed) {
    /* Wait for a clean release before accepting the next target. */
    if (f->pressed) {
      tc->quiet_ms = 0U;
    }
    else if ((tc->quiet_ms += TC_PERIOD_MS) >= TC_REARM_MS) {
      tc->armed = true;
      tc->down = false;
    }
    return;
  }
  if (f->pressed) {
    if (!tc->down) {
      tc->down = true;
      tc->ticks = 0U;
      tc->count = 0U;
      tc->sum_x = 0;
      tc->sum_y = 0;
    }
    if (++tc->ticks > TC_SKIP_TICKS) {
      tc->sum_x += f->raw_x;
      tc->sum_y += f->raw_y;
      tc->count++;
    }
    return;
  }
  if (tc->down) {
    tc->down = false;
    if (tc->count >= TC_MIN_SAMPLES) {
      tc_capture(tc);
      return;
    }
    lv_label_set_text(tc->label, "Too short - press and hold the cross");
  }
  tc->idle_ms += TC_PERIOD_MS;
  if (tc->idle_ms >= IMX23_TOUCHCAL_TIMEOUT_MS) {
    tc_finish(tc, IMX23_TOUCHCAL_TIMEOUT);
  }
}

static lv_obj_t *tc_bar(lv_obj_t *parent, int32_t w, int32_t h) {
  lv_obj_t *bar = lv_obj_create(parent);

  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, w, h);
  lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  return bar;
}

/* LVGL thread (imx23_lvgl_run). Builds the screen and starts the timer. */
static void tc_start(void *arg) {
  imx23_touchcal_t *tc = (imx23_touchcal_t *)arg;
  imx23_lvgl_t *lp = tc->lp;
  int32_t w = (int32_t)lp->hor_res, h = (int32_t)lp->ver_res;
  int32_t mx = w / 10, my = h / 10;

  /* Solve on three corners, verify on the fourth. */
  tc->screen[0] = (imx23_touch_point_t){ mx,         my };
  tc->screen[1] = (imx23_touch_point_t){ w - 1 - mx, my };
  tc->screen[2] = (imx23_touch_point_t){ mx,         h - 1 - my };
  tc->screen[3] = (imx23_touch_point_t){ w - 1 - mx, h - 1 - my };

  tc->overlay = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(tc->overlay);
  lv_obj_set_size(tc->overlay, w, h);
  lv_obj_set_style_bg_color(tc->overlay, lv_color_hex(0x000000), 0);
  lv_obj_set_style_bg_opa(tc->overlay, LV_OPA_COVER, 0);
  lv_obj_set_scrollable(tc->overlay, false);
  tc->hline = tc_bar(tc->overlay, TC_CROSS, 1);
  tc->vline = tc_bar(tc->overlay, 1, TC_CROSS);
  tc->label = lv_label_create(tc->overlay);
  lv_obj_set_style_text_color(tc->label, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_align(tc->label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(tc->label);

  lp->touch_raw_mode = true;
  tc_show_target(tc);
  tc->timer = lv_timer_create(tc_timer_cb, TC_PERIOD_MS, tc);
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Runs the calibration and blocks until it ends.
 * @details Call from any thread but the LVGL one. On success the new map
 *          is installed in lp->cal; tc->cal holds it for the caller to
 *          store. tc must stay valid until the function returns.
 */
imx23_touchcal_result_t imx23_touchcal_run(imx23_lvgl_t *lp,
                                           imx23_touchcal_t *tc) {

  memset(tc, 0, sizeof(*tc));
  tc->lp = lp;
  chBSemObjectInit(&tc->done, true);
  if ((lp->indev == NULL) || !imx23_lvgl_run(lp, tc_start, tc)) {
    tc->result = IMX23_TOUCHCAL_NOT_RUNNING;
    return tc->result;
  }
  (void)chBSemWait(&tc->done);
  return tc->result;
}

/** @} */
