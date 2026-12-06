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
 * @file    IMX23/IMX23xx/imx23_lradc.c
 * @brief   i.MX23 LRADC driver (polled channel reads + 4-wire touch).
 *
 * @addtogroup IMX23
 * @{
 */

#include "hal.h"

#include "imx23_lradc.h"

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

#define IMX23_REG32(addr)   (*(volatile uint32_t *)(addr))

/* A conversion completes in microseconds; poll this many times before
   falling back to sleeping a tick. */
#define LRADC_SPIN_POLLS    2000U

/* Free-running microsecond counter. */

static MUTEX_DECL(lradc_mutex);

imx23_lradc_touch_stats_t imx23_lradc_touch_stats;

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

/* Short delays spin on the microsecond counter; whole ticks are too coarse
   for plate settling and would stall the caller for milliseconds. */
static void lradc_delay_us(uint32_t us) {
  uint32_t t0;

  if (us >= 2000U) {
    chThdSleepMicroseconds(us);
    return;
  }
  t0 = IMX23_REG32(IMX23_DIGCTL_MICROSECONDS);
  while ((IMX23_REG32(IMX23_DIGCTL_MICROSECONDS) - t0) < us) {
  }
}

/* Caller holds lradc_mutex. */
static msg_t lradc_convert(uint8_t pad, sysinterval_t timeout, uint32_t *value) {
  systime_t t0 = chVTGetSystemTimeX();

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, 1U);
  IMX23_REG_CLR(IMX23_LRADC_CTRL2, 1U << 24);
  IMX23_REG_CLR(IMX23_LRADC_CTRL4, IMX23_LRADC_CTRL4_SELECT_MASK(0U));
  IMX23_REG_SET(IMX23_LRADC_CTRL4, IMX23_LRADC_CTRL4_SELECT(0U, pad));
  IMX23_REG32(IMX23_LRADC_CH(0U)) = 0U;
  IMX23_REG_CLR(IMX23_LRADC_CTRL1, IMX23_LRADC_CTRL1_LRADC_IRQ(0U));
  IMX23_REG_SET(IMX23_LRADC_CTRL0, 1U);

  for (uint32_t spin = 0U; spin < LRADC_SPIN_POLLS; spin++) {
    if ((IMX23_REG32(IMX23_LRADC_CTRL1) &
         IMX23_LRADC_CTRL1_LRADC_IRQ(0U)) != 0U) {
      break;
    }
  }
  while ((IMX23_REG32(IMX23_LRADC_CTRL1) &
          IMX23_LRADC_CTRL1_LRADC_IRQ(0U)) == 0U) {
    if ((timeout != TIME_INFINITE) &&
        (chVTTimeElapsedSinceX(t0) >= timeout)) {
      IMX23_REG_CLR(IMX23_LRADC_CTRL0, 1U);
      return MSG_TIMEOUT;
    }
    chThdSleepMilliseconds(1U);
  }

  *value = IMX23_REG32(IMX23_LRADC_CH(0U)) & IMX23_LRADC_CH_VALUE_MASK;
  IMX23_REG_CLR(IMX23_LRADC_CTRL1, IMX23_LRADC_CTRL1_LRADC_IRQ(0U));
  return MSG_OK;
}

/*
 * Caller holds lradc_mutex and has switched the plate drivers. Discards one
 * conversion, takes IMX23_LRADC_TOUCH_SAMPLES more, drops the highest and
 * lowest and averages the rest; reports IMX23_LRADC_TOUCH_UNSTABLE when the
 * kept samples still spread too widely.
 */
static int lradc_touch_axis(uint8_t pad, uint32_t *value) {
  uint32_t v[IMX23_LRADC_TOUCH_SAMPLES], t, sum = 0U;
  uint32_t i, j;
  msg_t result;

  result = lradc_convert(pad, TIME_MS2I(10), &t);
  for (i = 0U; (result == MSG_OK) && (i < IMX23_LRADC_TOUCH_SAMPLES); i++) {
    result = lradc_convert(pad, TIME_MS2I(10), &v[i]);
  }
  if (result != MSG_OK) {
    return result;
  }
  /* Insertion sort; at most 16 entries. */
  for (i = 1U; i < IMX23_LRADC_TOUCH_SAMPLES; i++) {
    t = v[i];
    for (j = i; (j > 0U) && (v[j - 1U] > t); j--) {
      v[j] = v[j - 1U];
    }
    v[j] = t;
  }
  if ((v[IMX23_LRADC_TOUCH_SAMPLES - 2U] - v[1]) >
      IMX23_LRADC_TOUCH_MAX_SPREAD) {
    return IMX23_LRADC_TOUCH_UNSTABLE;
  }
  for (i = 1U; i < IMX23_LRADC_TOUCH_SAMPLES - 1U; i++) {
    sum += v[i];
  }
  *value = (sum + (IMX23_LRADC_TOUCH_SAMPLES - 2U) / 2U) /
           (IMX23_LRADC_TOUCH_SAMPLES - 2U);
  return MSG_OK;
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

void imx23_lradc_init(void) {

  chMtxLock(&lradc_mutex);
  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_SFTRST |
                                   IMX23_LRADC_CTRL0_CLKGATE);
  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_DETECT_EN);
  chThdSleepMilliseconds(5U);
  chMtxUnlock(&lradc_mutex);
}

msg_t imx23_lradc_read(uint8_t pad, sysinterval_t timeout, uint32_t *value) {
  msg_t result;

  if ((pad > 7U) || (value == NULL)) {
    return MSG_RESET;
  }
  chMtxLock(&lradc_mutex);
  result = lradc_convert(pad, timeout, value);
  chMtxUnlock(&lradc_mutex);
  return result;
}

/* Samples averaged per temperature reading. */
#define LRADC_TEMP_SAMPLES  8U

msg_t imx23_lradc_read_temp(int32_t *milli_celsius, uint32_t *raw_diff) {
  uint32_t lo = 0U, hi = 0U, v;
  int32_t diff;
  msg_t result = MSG_OK;
  unsigned i;

  if (milli_celsius == NULL) {
    return MSG_RESET;
  }
  chMtxLock(&lradc_mutex);
  /* Block out of reset and clocked (no-op if already; keeps touch setup). */
  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_SFTRST |
                                   IMX23_LRADC_CTRL0_CLKGATE);
  /* Power the sensor; it stays on (as in Linux), letting it settle. */
  if ((IMX23_REG32(IMX23_LRADC_CTRL2) & IMX23_LRADC_CTRL2_TEMPSENSE_PWD) != 0U) {
    IMX23_REG_CLR(IMX23_LRADC_CTRL2, IMX23_LRADC_CTRL2_TEMPSENSE_PWD);
    chThdSleepMilliseconds(1U);
  }
  for (i = 0U; (i < LRADC_TEMP_SAMPLES) && (result == MSG_OK); i++) {
    result = lradc_convert(IMX23_LRADC_TEMP_CH_LOW, TIME_MS2I(10), &v);
    lo += v;
    if (result == MSG_OK) {
      result = lradc_convert(IMX23_LRADC_TEMP_CH_HIGH, TIME_MS2I(10), &v);
      hi += v;
    }
  }
  chMtxUnlock(&lradc_mutex);
  if (result != MSG_OK) {
    return result;
  }

  /* T[mK] = diff * 1012 / 4 = diff * 253 (diff averaged, kept x samples). */
  diff = (int32_t)hi - (int32_t)lo;
  if (raw_diff != NULL) {
    *raw_diff = (uint32_t)(diff / (int32_t)LRADC_TEMP_SAMPLES);
  }
  *milli_celsius = (diff * 253) / (int32_t)LRADC_TEMP_SAMPLES - 273150;
  return MSG_OK;
}

bool imx23_lradc_touch_detect(void) {
  bool pressed;

  chMtxLock(&lradc_mutex);
  pressed = (IMX23_REG32(IMX23_LRADC_STATUS) &
             IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) != 0U;
  chMtxUnlock(&lradc_mutex);
  return pressed;
}

int imx23_lradc_touch_read(const imx23_lradc_ts_t *ts, uint16_t *x_raw,
                           uint16_t *y_raw) {
  uint32_t x, y;
  int result;

  if ((ts == NULL) || (x_raw == NULL) || (y_raw == NULL) ||
      (ts->x_sense > 7U) || (ts->y_sense > 7U)) {
    return MSG_RESET;
  }
  chMtxLock(&lradc_mutex);
  if ((IMX23_REG32(IMX23_LRADC_STATUS) &
       IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) == 0U) {
    imx23_lradc_touch_stats.released_at_start++;
    chMtxUnlock(&lradc_mutex);
    return IMX23_LRADC_TOUCH_RELEASED;
  }

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_XP |
                                   IMX23_LRADC_CTRL0_XM);
  lradc_delay_us(IMX23_LRADC_TOUCH_SETTLE_US);
  result = lradc_touch_axis(ts->y_sense, &x);

  if (result == MSG_OK) {
    IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
    IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_YP |
                                     IMX23_LRADC_CTRL0_YM);
    lradc_delay_us(IMX23_LRADC_TOUCH_SETTLE_US);
    result = lradc_touch_axis(ts->x_sense, &y);
  }

  IMX23_REG_CLR(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_MASK);
  IMX23_REG_SET(IMX23_LRADC_CTRL0, IMX23_LRADC_CTRL0_TOUCH_DETECT_EN);
  lradc_delay_us(IMX23_LRADC_TOUCH_DETECT_US);
  /* Lifting during the conversions also shows up as unstable samples;
     the detect line decides which of the two it was. */
  if ((result == MSG_OK) || (result == IMX23_LRADC_TOUCH_UNSTABLE)) {
    if ((IMX23_REG32(IMX23_LRADC_STATUS) &
         IMX23_LRADC_STATUS_TOUCH_DETECT_RAW) == 0U) {
      result = IMX23_LRADC_TOUCH_RELEASED;
      imx23_lradc_touch_stats.released_at_end++;
    }
    else if (result == IMX23_LRADC_TOUCH_UNSTABLE) {
      imx23_lradc_touch_stats.unstable++;
    }
    else {
      imx23_lradc_touch_stats.ok++;
      *x_raw = (uint16_t)x;
      *y_raw = (uint16_t)y;
    }
  }
  chMtxUnlock(&lradc_mutex);
  return result;
}

/** @} */
