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
 * @file    EFR32FG23/SYSTICKv3/hal_st_lld.c
 * @brief   System tick from LETIMER0.
 *
 * @addtogroup ST
 * @{
 */

#include "hal.h"

#if (OSAL_ST_MODE != OSAL_ST_MODE_NONE) || defined(__DOXYGEN__)

/**
 * @brief   System tick interrupt.
 *
 * @isr
 */
OSAL_IRQ_HANDLER(EFR32_LETIM1_HANDLER) {

  OSAL_IRQ_PROLOGUE();
  st_lld_serve_interrupt();
  OSAL_IRQ_EPILOGUE();
}

/**
 * @brief   Low level ST driver initialization.
 *
 * @notapi
 */
void st_lld_init(void) {

  CMU->CLKEN0_SET = CMU_CLKEN0_LETIMER0;

  LETIMER0->EN_SET = LETIMER_EN_EN;
  LETIMER0->SWRST_SET = LETIMER_SWRST_SWRST;
  while ((LETIMER0->SWRST & LETIMER_SWRST_RESETTING) != 0U) {
  }
  /* CTRL can only be written while the timer is off. */
  LETIMER0->EN_CLR = LETIMER_EN_EN;
  while ((LETIMER0->EN & LETIMER_EN_DISABLING) != 0U) {
  }
  /* Free running over all 24 bits, without prescaler. */
  LETIMER0->CTRL = LETIMER_CTRL_REPMODE_FREE;
  LETIMER0->EN_SET = LETIMER_EN_EN;

  LETIMER0->IF_CLR = _LETIMER_IF_MASK;
  LETIMER0->CMD = LETIMER_CMD_START;
  while (LETIMER0->SYNCBUSY != 0U) {
  }

  nvicEnableVector(EFR32_LETIM1_NUMBER, EFR32_LETIMER_ST_IRQ_PRIORITY);
}

/**
 * @brief   IRQ handling code.
 */
void st_lld_serve_interrupt(void) {
  const uint32_t flags = LETIMER0->IF & LETIMER0->IEN;

  LETIMER0->IF_CLR = flags;
  if ((flags & LETIMER_IF_COMP0) != 0U) {
    osalSysLockFromISR();
    osalOsTimerHandlerI();
    osalSysUnlockFromISR();
  }
}

#endif /* OSAL_ST_MODE != OSAL_ST_MODE_NONE */

/** @} */
