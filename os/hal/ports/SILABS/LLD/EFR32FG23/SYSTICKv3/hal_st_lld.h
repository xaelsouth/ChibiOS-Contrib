/*
    ChibiOS - Copyright (C) 2026 Xael South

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
 * @file    EFR32FG23/SYSTICKv3/hal_st_lld.h
 * @brief   System tick from LETIMER0.
 * @details LETIMER0 counts down with the 32 kHz clock, 24 bits, also in EM2.
 *          The system time is the lower half of the inverted counter.
 *
 * @addtogroup ST
 * @{
 */

#ifndef HAL_ST_LLD_H
#define HAL_ST_LLD_H

/*===========================================================================*/
/* Driver constants.                                                         */
/*===========================================================================*/

#define ST_LLD_NUM_ALARMS               1
#define ST_LLD_COUNTER_MASK             0xFFFFFFUL

/*===========================================================================*/
/* Driver pre-compile time settings.                                         */
/*===========================================================================*/

#if !defined(EFR32_LETIMER_ST_IRQ_PRIORITY) || defined(__DOXYGEN__)
#define EFR32_LETIMER_ST_IRQ_PRIORITY   4
#endif

/*===========================================================================*/
/* Derived constants and error checks.                                       */
/*===========================================================================*/

#if (OSAL_ST_MODE != OSAL_ST_MODE_NONE) &&                                  \
    (OSAL_ST_MODE != OSAL_ST_MODE_FREERUNNING)
#error "SYSTICKv3 (LETIMER0) supports only OSAL_ST_MODE_FREERUNNING"
#endif

#if OSAL_ST_RESOLUTION != 16
#error "SYSTICKv3 (LETIMER0) supports only CH_CFG_ST_RESOLUTION 16"
#endif

#if OSAL_ST_FREQUENCY != EFR32_EM23GRPACLK
#error "SYSTICKv3 (LETIMER0): CH_CFG_ST_FREQUENCY must be the one of EM23GRPACLK"
#endif

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void st_lld_init(void);
  void st_lld_serve_interrupt(void);
#ifdef __cplusplus
}
#endif

/*===========================================================================*/
/* Driver inline functions.                                                  */
/*===========================================================================*/

/**
 * @brief   Returns the value of LETIMER0.
 * @details The counter is not synchronous to the core, two equal values are
 *          valid.
 */
static inline uint32_t st_lld_read(void) {
  uint32_t last, value = LETIMER0->CNT;

  do {
    last = value;
    value = LETIMER0->CNT;
  } while (value != last);
  return value;
}

static inline systime_t st_lld_get_counter(void) {

  return (systime_t)(~st_lld_read() & 0xFFFFUL);
}

static inline void st_lld_set_alarm(systime_t abstime) {
  const uint32_t counter = st_lld_read();
  const uint32_t ticks = (abstime - (~counter & 0xFFFFUL)) & 0xFFFFUL;

  LETIMER0->COMP0 = (counter - ticks) & ST_LLD_COUNTER_MASK;
}

static inline void st_lld_start_alarm(systime_t abstime) {

  st_lld_set_alarm(abstime);
  LETIMER0->IF_CLR = LETIMER_IF_COMP0;
  LETIMER0->IEN_SET = LETIMER_IEN_COMP0;
}

static inline void st_lld_stop_alarm(void) {

  LETIMER0->IEN_CLR = LETIMER_IEN_COMP0;
}

static inline systime_t st_lld_get_alarm(void) {

  return (systime_t)(~LETIMER0->COMP0 & 0xFFFFUL);
}

static inline bool st_lld_is_alarm_active(void) {

  return (LETIMER0->IEN & LETIMER_IEN_COMP0) != 0U;
}

#endif /* HAL_ST_LLD_H */

/** @} */
