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
 * @file    EFR32FG23/efr32_hfxo.c
 * @brief   Tuning of the crystal oscillators, calibration of the HFXO.
 *
 * @details The calibration counter of the CMU counts HFXO cycles during a
 *          number of LFXO cycles. The result is only as accurate as the LFXO:
 *          its own tuning must be right or its deviation known, and both
 *          crystals should be at room temperature.
 *
 * @note    Not for use while the radio is active. The functions wait actively
 *          and must not run in two threads at the same time.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"

#if (EFR32_HFXO_ENABLED && EFR32_LFXO_ENABLED) || defined(__DOXYGEN__)

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/* LFXO cycles of one measurement: as many as possible without an overflow of
   the 20 bit HFXO counter, with 0.1 % reserve. 27 ms at 39 MHz. */
#define COUNTER_MAX             0xFFFFFULL
#define WINDOW_CYCLES           ((uint32_t)((COUNTER_MAX * 999ULL / 1000ULL) *  \
                                            EFR32_LFXO_FREQ / EFR32_HFXO_FREQ))

/* Number of measurements, one alone has a resolution of about 1 ppm. */
#define WINDOWS                 8U

/* Far longer than one measurement, in case an oscillator does not run. */
#define TIMEOUT_LOOPS           4000000UL

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* The core bias optimization must be finished before the tuning changes. */
static bool wait_ready(void) {
  const uint32_t ready = HFXO_STATUS_RDY | HFXO_STATUS_COREBIASOPTRDY;
  uint32_t loops;

  for (loops = 0U; loops < TIMEOUT_LOOPS; loops++) {
    if ((HFXO0->STATUS & (ready | HFXO_STATUS_SYNCBUSY)) == ready) {
      return true;
    }
  }
  return false;
}

/* Result of the next measurement, zero if there is none. */
static uint32_t wait_count(void) {
  uint32_t loops;

  for (loops = 0U; loops < TIMEOUT_LOOPS; loops++) {
    if ((CMU->IF & CMU_IF_CALRDY) != 0U) {
      CMU->IF_CLR = CMU_IF_CALRDY;
      return CMU->CALCNT + 1U;
    }
  }
  return 0U;
}

static uint32_t step_to(uint32_t value, uint32_t target) {

  if (value < target) {
    return value + 1U;
  }
  return (value > target) ? (value - 1U) : value;
}

static void write_tuning(uint32_t xi, uint32_t xo) {

  HFXO0->XTALCTRL = (HFXO0->XTALCTRL & ~(_HFXO_XTALCTRL_CTUNEXIANA_MASK |
                                         _HFXO_XTALCTRL_CTUNEXOANA_MASK)) |
                    (xi << _HFXO_XTALCTRL_CTUNEXIANA_SHIFT) |
                    (xo << _HFXO_XTALCTRL_CTUNEXOANA_SHIFT);
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   Returns the current tuning of the HFXO.
 *
 * @return              load capacitance on XI, 0..255
 */
uint32_t efr32_hfxo_get_ctune(void) {

  return (HFXO0->XTALCTRL & _HFXO_XTALCTRL_CTUNEXIANA_MASK) >>
         _HFXO_XTALCTRL_CTUNEXIANA_SHIFT;
}

/**
 * @brief   Changes the tuning of the running HFXO.
 * @details A higher value lowers the frequency. The value is changed in single
 *          steps, alternating between XI and XO, as the CPU may run from this
 *          clock.
 *
 * @param[in] ctune     load capacitance on XI, 0..EFR32_HFXO_CTUNE_MAX
 * @return              false if the value is not allowed or the oscillator
 *                      does not run or does not accept it
 */
bool efr32_hfxo_set_ctune(uint32_t ctune) {
  const uint32_t ctrl = HFXO0->CTRL;
  uint32_t xi, xo;
  bool ok;

  if (ctune > EFR32_HFXO_CTUNE_MAX) {
    return false;
  }

  /* The registers are locked while the hardware may switch the oscillator. */
  HFXO0->CTRL_SET = HFXO_CTRL_FORCEEN;
  HFXO0->CTRL_SET = HFXO_CTRL_DISONDEMAND;
  ok = wait_ready();
  if (ok) {
    xi = efr32_hfxo_get_ctune();
    xo = (HFXO0->XTALCTRL & _HFXO_XTALCTRL_CTUNEXOANA_MASK) >>
         _HFXO_XTALCTRL_CTUNEXOANA_SHIFT;
    while ((xi != ctune) || (xo != (ctune + EFR32_HFXO_CTUNE_XO_DELTA))) {
      xi = step_to(xi, ctune);
      write_tuning(xi, xo);
      xo = step_to(xo, ctune + EFR32_HFXO_CTUNE_XO_DELTA);
      write_tuning(xi, xo);
    }
    /* Locked registers ignore the new value. */
    ok = efr32_hfxo_get_ctune() == ctune;
  }

  if ((ctrl & HFXO_CTRL_DISONDEMAND) == 0U) {
    HFXO0->CTRL_CLR = HFXO_CTRL_DISONDEMAND;
  }
  if ((ctrl & HFXO_CTRL_FORCEEN) == 0U) {
    HFXO0->CTRL_CLR = HFXO_CTRL_FORCEEN;
  }
  return ok;
}

/**
 * @brief   Measures the HFXO against the LFXO, takes about 0.25 s.
 *
 * @param[in] lfxo_deviation known deviation of the LFXO in ppb, positive if it
 *                      is too fast, zero if unknown
 * @param[out] deviation deviation from EFR32_HFXO_FREQ in ppb, positive if the
 *                      HFXO is too fast
 * @return              false if an oscillator does not run or the deviation is
 *                      above 0.1 %
 */
bool efr32_hfxo_measure(int32_t lfxo_deviation, int32_t *deviation) {
  const int64_t expected = (int64_t)WINDOW_CYCLES * WINDOWS * EFR32_HFXO_FREQ;
  uint64_t sum = 0U;
  uint32_t i;
  bool ok = true;

  osalDbgCheck(deviation != NULL);

  CMU->CALCMD = CMU_CALCMD_CALSTOP;
  CMU->CALCTRL = CMU_CALCTRL_UPSEL_HFXO | CMU_CALCTRL_DOWNSEL_LFXO |
                 CMU_CALCTRL_CONT | (WINDOW_CYCLES - 1U);
  CMU->IF_CLR = CMU_IF_CALRDY;
  CMU->CALCMD = CMU_CALCMD_CALSTART;

  /* The first result is dropped: the counters do not start at the same time,
     and after a change of the tuning the oscillator needs time to settle. */
  for (i = 0U; (i <= WINDOWS) && ok; i++) {
    const uint32_t count = wait_count();

    ok = (count != 0U) && (count < COUNTER_MAX);
    if (i > 0U) {
      sum += count;
    }
  }

  CMU->CALCMD = CMU_CALCMD_CALSTOP;
  CMU->CALCTRL = 0U;
  CMU->IF_CLR = CMU_IF_CALRDY;

  if (ok) {
    const int64_t error = (int64_t)(sum * EFR32_LFXO_FREQ) - expected;

    ok = (error < (expected / 1000)) && (error > -(expected / 1000));
    if (ok) {
      /* A fast LFXO makes the measured time too short. */
      *deviation = (int32_t)((error * 1000000LL) / (expected / 1000LL)) +
                   lfxo_deviation;
    }
  }
  return ok;
}

/**
 * @brief   Finds the tuning of the HFXO with the smallest deviation.
 * @details Takes about 2 s. The HFXO keeps the new tuning until the next
 *          reset. To use it after a reset, store it in the field hfxo_ctune of
 *          the user data page, see efr32_userdata.h.
 *
 * @param[in] lfxo_deviation known deviation of the LFXO in ppb, see
 *                      efr32_hfxo_measure()
 * @param[out] result   tuning and remaining deviation
 * @return              false if the measurement failed or the nominal
 *                      frequency is out of reach, the tuning is then unchanged
 */
bool efr32_hfxo_calibrate(int32_t lfxo_deviation, efr32_hfxo_cal_t *result) {
  const uint32_t old = efr32_hfxo_get_ctune();
  uint32_t low = 0U, high = EFR32_HFXO_CTUNE_MAX + 1U;
  bool above = false, below = false, ok = true;
  efr32_hfxo_cal_t best = { 0U, INT32_MAX };

  osalDbgCheck(result != NULL);

  /* Looks for the change of sign. Both values next to it are measured. */
  while ((low < high) && ok) {
    const uint32_t ctune = (low + high) / 2U;
    int32_t deviation = 0;

    ok = efr32_hfxo_set_ctune(ctune) &&
         efr32_hfxo_measure(lfxo_deviation, &deviation);
    if (ok) {
      const int32_t size = (deviation < 0) ? -deviation : deviation;

      if (size < ((best.deviation < 0) ? -best.deviation : best.deviation)) {
        best.ctune = ctune;
        best.deviation = deviation;
      }
      if (deviation > 0) {
        above = true;
        low = ctune + 1U;
      }
      else {
        below = true;
        high = ctune;
      }
    }
  }

  ok = ok && above && below && efr32_hfxo_set_ctune(best.ctune);
  if (ok) {
    *result = best;
  }
  else {
    (void)efr32_hfxo_set_ctune(old);
  }
  return ok;
}

/**
 * @brief   Returns the current tuning of the LFXO.
 *
 * @return              load capacitance, 0..EFR32_LFXO_CAPTUNE_MAX
 */
uint32_t efr32_lfxo_get_captune(void) {

  return (LFXO->CAL & _LFXO_CAL_CAPTUNE_MASK) >> _LFXO_CAL_CAPTUNE_SHIFT;
}

/**
 * @brief   Changes the tuning of the running LFXO in single steps.
 * @details A higher value lowers the frequency. The LFXO keeps the new tuning
 *          until the next reset. To use it after a reset, store it in the
 *          field lfxo_tune of the user data page, see efr32_userdata.h.
 *
 * @param[in] captune   load capacitance, 0..EFR32_LFXO_CAPTUNE_MAX
 * @return              false if the value is not allowed or the oscillator
 *                      does not accept it
 */
bool efr32_lfxo_set_captune(uint32_t captune) {
  uint32_t value = efr32_lfxo_get_captune();
  uint32_t loops = 0U;

  if (captune > EFR32_LFXO_CAPTUNE_MAX) {
    return false;
  }
  while (value != captune) {
    value = step_to(value, captune);
    LFXO->CAL = (LFXO->CAL & ~_LFXO_CAL_CAPTUNE_MASK) |
                (value << _LFXO_CAL_CAPTUNE_SHIFT);
    while ((LFXO->SYNCBUSY & _LFXO_SYNCBUSY_CAL_MASK) != 0U) {
      if (++loops >= TIMEOUT_LOOPS) {
        return false;
      }
    }
  }
  return efr32_lfxo_get_captune() == captune;
}

#endif /* EFR32_HFXO_ENABLED && EFR32_LFXO_ENABLED */

/** @} */
