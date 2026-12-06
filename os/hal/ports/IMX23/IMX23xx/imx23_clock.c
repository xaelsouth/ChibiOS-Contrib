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
 * @file    IMX23/IMX23xx/imx23_clock.c
 * @brief   i.MX23 CPU clock / VDDD voltage scaling (ported from the Linux
 *          mxs clock tree and the U-Boot SPL power init).
 *
 * @addtogroup IMX23
 * @{
 */

#include "hal.h"
#include "imx23_clock.h"

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

/**
 * @brief   Speed profiles (values for the EVK's 454.74 MHz CPU reference).
 * @note    HBUS stays at or below 151.58 MHz, the bootstream's setting.
 *          Profile 0 restores the bootstream VDDD (1.55 V on the EVK). The
 *          lower voltages are conservative: Freescale's BSP runs 261.82 MHz
 *          at 1.275 V and 64 MHz at 1.05 V.
 */
const imx23_clock_profile_t imx23_clock_profiles[IMX23_CLOCK_PROFILE_COUNT] = {
  { 1U, 3U,    0U },   /* 454.74 MHz, HBUS 151.58 MHz, boot VDDD */
  { 2U, 2U, 1275U },   /* 227.37 MHz, HBUS 113.69 MHz, 1.275 V   */
  { 4U, 2U, 1150U },   /* 113.69 MHz, HBUS  56.84 MHz, 1.150 V   */
};

/*===========================================================================*/
/* Driver local variables.                                                   */
/*===========================================================================*/

static unsigned current_profile = 0U;
static uint32_t boot_vddd_trg = 0xFFFFFFFFU;   /* captured on first switch */

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

/* Wait until the CLKCTRL_CPU divider is not busy (RM: do not write while
   BUSY_REF_CPU / BUSY_REF_XTAL are set). */
static void clock_wait_not_busy(void) {
  volatile uint32_t *cpu = (volatile uint32_t *)IMX23_CLKCTRL_CPU;

  while ((*cpu & (IMX23_CLKCTRL_CPU_BUSY_REF_CPU |
                  IMX23_CLKCTRL_CPU_BUSY_REF_XTAL)) != 0U) {
    /* spin */
  }
}

/* Write a divider field in one access, so it never passes through an
   intermediate (zero or maximum) value; other bits are preserved. */
static void clock_set_div(volatile uint32_t *reg, uint32_t mask, uint8_t div) {
  *reg = (*reg & ~mask) | ((uint32_t)div & mask);
}

/* Set the VDDD target and wait for the DC-DC to report it is in range. */
static void clock_set_vddd_trg(uint32_t trg) {
  volatile uint32_t *vddd = (volatile uint32_t *)IMX23_POWER_VDDDCTRL;
  uint32_t t0;

  if ((*vddd & IMX23_POWER_VDDDCTRL_TRG_MASK) == trg) {
    return;
  }
  *(vddd + 2U) = IMX23_POWER_VDDDCTRL_TRG_MASK;   /* CLR TRG field */
  *(vddd + 1U) = trg;                             /* SET new TRG   */
  /* Let the regulator start moving, then wait for DC_OK (max 10 ms). */
  t0 = IMX23_REG(IMX23_DIGCTL_MICROSECONDS);
  while ((IMX23_REG(IMX23_DIGCTL_MICROSECONDS) - t0) < 100U) {
  }
  while (((IMX23_REG(IMX23_POWER_STS) & IMX23_POWER_STS_DC_OK) == 0U) &&
         ((IMX23_REG(IMX23_DIGCTL_MICROSECONDS) - t0) < 10000U)) {
  }
}

static uint32_t clock_mV_to_trg(uint32_t mV) {
  uint32_t trg = (mV - IMX23_POWER_VDDD_BASE_MV + IMX23_POWER_VDDD_STEP_MV - 1U) /
                 IMX23_POWER_VDDD_STEP_MV;   /* round up */

  return (trg > IMX23_POWER_VDDDCTRL_TRG_MASK) ? IMX23_POWER_VDDDCTRL_TRG_MASK
                                               : trg;
}

static uint32_t clock_profile_trg(unsigned profile) {

  if (boot_vddd_trg == 0xFFFFFFFFU) {
    boot_vddd_trg = IMX23_REG(IMX23_POWER_VDDDCTRL) &
                    IMX23_POWER_VDDDCTRL_TRG_MASK;
  }
  if (imx23_clock_profiles[profile].vddd_mV == 0U) {
    return boot_vddd_trg;
  }
  return clock_mV_to_trg(imx23_clock_profiles[profile].vddd_mV);
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

uint32_t imx23_clock_ref_cpu_hz(void) {
  uint32_t frac = IMX23_REG(IMX23_CLKCTRL_FRAC0) & IMX23_CLKCTRL_FRAC_MASK;

  if ((frac < 18U) || (frac > 35U)) {
    return 0U;
  }
  return (uint32_t)(((uint64_t)IMX23_PLL0_HZ * 18U) / frac);
}

uint32_t imx23_clock_hbus_hz(void) {
  uint32_t div = IMX23_REG(IMX23_CLKCTRL_HBUS) & IMX23_CLKCTRL_HBUS_DIV_MASK;

  return (div == 0U) ? 0U : imx23_clock_cpu_hz() / div;
}

uint32_t imx23_clock_vddd_mV(void) {

  return IMX23_POWER_VDDD_BASE_MV + IMX23_POWER_VDDD_STEP_MV *
         (IMX23_REG(IMX23_POWER_VDDDCTRL) & IMX23_POWER_VDDDCTRL_TRG_MASK);
}

uint32_t imx23_clock_profile_vddd_mV(unsigned profile) {

  if (profile >= IMX23_CLOCK_PROFILE_COUNT) {
    return 0U;
  }
  return IMX23_POWER_VDDD_BASE_MV +
         IMX23_POWER_VDDD_STEP_MV * clock_profile_trg(profile);
}

uint32_t imx23_clock_cpu_hz(void) {
  uint32_t cpu = IMX23_REG(IMX23_CLKCTRL_CPU);
  uint32_t div;
  uint32_t frac;

  if ((IMX23_REG(IMX23_CLKCTRL_CLKSEQ) & IMX23_CLKCTRL_CLKSEQ_BYPASS_CPU) != 0U) {
    div = (cpu & IMX23_CLKCTRL_CPU_DIV_XTAL_MASK) >> 16;
    osalDbgAssert((div != 0U) &&
                  ((cpu & IMX23_CLKCTRL_CPU_DIV_XTAL_FRAC_EN) == 0U),
                  "invalid or fractional CPU XTAL divider");
    if ((div == 0U) || ((cpu & IMX23_CLKCTRL_CPU_DIV_XTAL_FRAC_EN) != 0U)) {
      return 0U;
    }
    return 24000000U / div;
  }

  div = cpu & IMX23_CLKCTRL_CPU_DIV_CPU_MASK;
  frac = IMX23_REG(IMX23_CLKCTRL_FRAC0) & IMX23_CLKCTRL_FRAC_MASK;
  osalDbgAssert((div != 0U) && (frac >= 18U) && (frac <= 35U),
                "invalid CPU PLL divider");
  if ((div == 0U) || (frac < 18U) || (frac > 35U)) {
    return 0U;
  }
  return (uint32_t)(((uint64_t)IMX23_PLL0_HZ * 18U) / frac / div);
}

unsigned imx23_clock_current_profile(void) {

  return current_profile;
}

uint32_t imx23_clock_set_profile(unsigned profile) {
  const imx23_clock_profile_t *p;
  uint32_t trg;
  bool faster;

  if (profile >= IMX23_CLOCK_PROFILE_COUNT) {
    profile = IMX23_CLOCK_PROFILE_COUNT - 1U;
  }
  p = &imx23_clock_profiles[profile];
  trg = clock_profile_trg(profile);
  faster = p->div_cpu < (IMX23_REG(IMX23_CLKCTRL_CPU) &
                         IMX23_CLKCTRL_CPU_DIV_CPU_MASK);

  /* Make sure we are running from PLL0 (BYPASS_CPU clear), not the XTAL. */
  *(volatile uint32_t *)(IMX23_CLKCTRL_CLKSEQ + 0x08U) =
      IMX23_CLKCTRL_CLKSEQ_BYPASS_CPU;   /* CLR */

  /* Raise the voltage before speeding up. */
  if (faster) {
    clock_set_vddd_trg(trg);
  }

  /* Change the dividers only while the divider is idle. Slowing down: CPU
     first, so HBUS (divided from the CPU clock) never exceeds its old
     rate; speeding up: HBUS first, for the same reason. */
  clock_wait_not_busy();
  if (faster) {
    clock_set_div((volatile uint32_t *)IMX23_CLKCTRL_HBUS,
                  IMX23_CLKCTRL_HBUS_DIV_MASK, p->div_hbus);
    clock_wait_not_busy();
    clock_set_div((volatile uint32_t *)IMX23_CLKCTRL_CPU,
                  IMX23_CLKCTRL_CPU_DIV_CPU_MASK, p->div_cpu);
  }
  else {
    clock_set_div((volatile uint32_t *)IMX23_CLKCTRL_CPU,
                  IMX23_CLKCTRL_CPU_DIV_CPU_MASK, p->div_cpu);
    clock_wait_not_busy();
    clock_set_div((volatile uint32_t *)IMX23_CLKCTRL_HBUS,
                  IMX23_CLKCTRL_HBUS_DIV_MASK, p->div_hbus);
  }
  clock_wait_not_busy();

  /* Lower the voltage only once running slower. */
  if (!faster) {
    clock_set_vddd_trg(trg);
  }

  current_profile = profile;

  return imx23_clock_cpu_hz();
}

/** @} */
