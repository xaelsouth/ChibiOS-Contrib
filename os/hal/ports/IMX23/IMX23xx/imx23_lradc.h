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
 * @file    IMX23/IMX23xx/imx23_lradc.h
 * @brief   i.MX23 LRADC (low-resolution ADC, 8 channels) + 4-wire touch.
 *
 * @details Conversions use logical channel 0 and poll CTRL1/CH0.
 *
 *          The EVK device tree describes a 4-wire resistive touch panel;
 *          imx23_lradc_touch_read() drives the plates via the CTRL0
 *          switches and senses through the channels selected in CTRL4.
 *
 * @addtogroup IMX23
 * @{
 */

#ifndef IMX23_LRADC_H
#define IMX23_LRADC_H

#include "imx23.h"

/*===========================================================================*/
/* Module constants.                                                         */
/*===========================================================================*/

/* Register offsets. */
#define IMX23_LRADC_CTRL0           (IMX23_LRADC_BASE + 0x00U)
#define IMX23_LRADC_CTRL1           (IMX23_LRADC_BASE + 0x10U)
#define IMX23_LRADC_CTRL2           (IMX23_LRADC_BASE + 0x20U)
#define IMX23_LRADC_CTRL3           (IMX23_LRADC_BASE + 0x30U)
#define IMX23_LRADC_STATUS          (IMX23_LRADC_BASE + 0x40U)
#define IMX23_LRADC_CH(n)           (IMX23_LRADC_BASE + 0x50U + (uint32_t)(n) * 0x10U)
#define IMX23_LRADC_DELAY(n)        (IMX23_LRADC_BASE + 0xD0U + (uint32_t)(n) * 0x10U)
#define IMX23_LRADC_CTRL4           (IMX23_LRADC_BASE + 0x140U)

/* CTRL0 bits for i.MX23 (the i.MX28 switch layout differs). */
#define IMX23_LRADC_CTRL0_SFTRST            (1U << 31)
#define IMX23_LRADC_CTRL0_CLKGATE           (1U << 30)
#define IMX23_LRADC_CTRL0_ONCHIP_GROUNDREF  (1U << 26)
#define IMX23_LRADC_CTRL0_TOUCH_DETECT_EN   (1U << 20)
#define IMX23_LRADC_CTRL0_YM                (1U << 19)
#define IMX23_LRADC_CTRL0_XM                (1U << 18)
#define IMX23_LRADC_CTRL0_YP                (1U << 17)
#define IMX23_LRADC_CTRL0_XP                (1U << 16)
#define IMX23_LRADC_CTRL0_TOUCH_MASK        (0x1FU << 16)
#define IMX23_LRADC_CTRL0_SCHEDULE_MASK     0xFFU

/* CTRL1 status bits. */
#define IMX23_LRADC_CTRL1_LRADC_IRQ(ch)     (1U << (ch))
#define IMX23_LRADC_CTRL1_TOUCH_IRQ         (1U << 8)

/* STATUS bits. */
#define IMX23_LRADC_STATUS_TOUCH_DETECT_RAW (1U << 0)

/* CTRL2 bits. */
#define IMX23_LRADC_CTRL2_TEMPSENSE_PWD     (1U << 15)

/* Physical channels of the on-die temperature sensor (as in Linux
   mxs-lradc): T[K] = (ch9 - ch8) * 1.012 / 4. */
#define IMX23_LRADC_TEMP_CH_LOW             8U
#define IMX23_LRADC_TEMP_CH_HIGH            9U

/* CHn fields. */
#define IMX23_LRADC_CH_VALUE_MASK           0x3FFFFU    /* 18-bit result       */

/* CTRL4: LRADCnSELECT at bits 4*n (source pad 0..15 for logical channel n). */
#define IMX23_LRADC_CTRL4_SELECT(n, pad)    ((uint32_t)(pad) << (4U * (n)))
#define IMX23_LRADC_CTRL4_SELECT_MASK(n)    (0xFU << (4U * (n)))

/* imx23_lradc_touch_read() results besides MSG_OK and the MSG_* errors. */
#define IMX23_LRADC_TOUCH_RELEASED          1   /**< no contact               */
#define IMX23_LRADC_TOUCH_UNSTABLE          2   /**< contact, noisy samples   */

/*===========================================================================*/
/* Module pre-compile time settings.                                         */
/*===========================================================================*/

/**
 * @brief   Conversions per touch axis (after one discarded sample); the
 *          highest and lowest are dropped and the rest averaged.
 */
#if !defined(IMX23_LRADC_TOUCH_SAMPLES) || defined(__DOXYGEN__)
#define IMX23_LRADC_TOUCH_SAMPLES           6U
#endif

/**
 * @brief   Largest spread (raw 12-bit units) of the kept samples within one
 *          axis; wider spreads mean the contact changed during sampling.
 */
#if !defined(IMX23_LRADC_TOUCH_MAX_SPREAD) || defined(__DOXYGEN__)
#define IMX23_LRADC_TOUCH_MAX_SPREAD        64U
#endif

/**
 * @brief   Plate settling time after switching the touch drivers, in us.
 */
#if !defined(IMX23_LRADC_TOUCH_SETTLE_US) || defined(__DOXYGEN__)
#define IMX23_LRADC_TOUCH_SETTLE_US         500U
#endif

/**
 * @brief   Time for the touch-detect pull-up to settle after re-arming, in
 *          us; too short reads a lifted panel as still touched.
 */
#if !defined(IMX23_LRADC_TOUCH_DETECT_US) || defined(__DOXYGEN__)
#define IMX23_LRADC_TOUCH_DETECT_US         1000U
#endif

#if (IMX23_LRADC_TOUCH_SAMPLES < 3U) || (IMX23_LRADC_TOUCH_SAMPLES > 16U)
#error "IMX23_LRADC_TOUCH_SAMPLES must be 3..16"
#endif

/*===========================================================================*/
/* Module data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   4-wire touch panel wiring (which LRADC pads sense the plates).
 * @note    Raw results are not scaled; screen calibration belongs to the
 *          consumer (see the demo's imx23_touch module).
 */
typedef struct {
  uint8_t x_sense;      /**< LRADC pad sensing the X plate (Y read)        */
  uint8_t y_sense;      /**< LRADC pad sensing the Y plate (X read)        */
} imx23_lradc_ts_t;

/**
 * @brief   Touch read diagnostics: where reads decided there was no contact.
 */
typedef struct {
  volatile uint32_t released_at_start;  /**< detect low before measuring   */
  volatile uint32_t released_at_end;    /**< detect low after measuring    */
  volatile uint32_t unstable;           /**< spread too wide, still down   */
  volatile uint32_t ok;                 /**< valid coordinates             */
} imx23_lradc_touch_stats_t;

extern imx23_lradc_touch_stats_t imx23_lradc_touch_stats;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void     imx23_lradc_init(void);
  msg_t    imx23_lradc_read(uint8_t pad, sysinterval_t timeout, uint32_t *value);
  msg_t    imx23_lradc_read_temp(int32_t *milli_celsius, uint32_t *raw_diff);
  bool     imx23_lradc_touch_detect(void);
  int      imx23_lradc_touch_read(const imx23_lradc_ts_t *ts,
                                  uint16_t *x_raw, uint16_t *y_raw);
#ifdef __cplusplus
}
#endif

#endif /* IMX23_LRADC_H */

/** @} */
