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
 * @file    hal_lld.c
 * @brief   PLATFORM HAL subsystem low level driver source.
 *
 * @addtogroup HAL
 * @{
 */

#include "hal.h"

/*===========================================================================*/
/* Driver local definitions.                                                 */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/

#if defined(HAL_LLD_USE_CLOCK_MANAGEMENT) && !defined(__DOXYGEN__)
/**
 * @brief   Post-reset configuration, must be implemented.
 * @details SYSCLK runs from HFRCODPLL as after reset, with the smallest
 *          prescalers allowed for EFR32_HFRCODPLL_FREQ. The oscillator band
 *          is not switched back to the 19 MHz reset default.
 */
const halclkcfg_t hal_clkcfg_reset = {
  .sysclkctrl = EFR32_SYSCLKSEL_HFRCODPLL | EFR32_HPRE_DIV1 |
#if EFR32_HFRCODPLL_FREQ > EFR32_PCLK_MAX_FREQ
                EFR32_PPRE_DIV2 |
#else
                EFR32_PPRE_DIV1 |
#endif
#if EFR32_HFRCODPLL_FREQ > EFR32_RHCLK_MAX_FREQ
                EFR32_RHPRE_DIV2
#else
                EFR32_RHPRE_DIV1
#endif
};

/**
 * @brief   Configuration from mcuconf.h, must be implemented.
 */
const halclkcfg_t hal_clkcfg_default = {
  .sysclkctrl = EFR32_CMU_SYSCLKCTRL
};
#endif

/*===========================================================================*/
/* Clock points table.                                                       */
/*===========================================================================*/

/**
 * @brief   Run-time frequencies of the clock points, in Hz.
 * @details Initialized from the compile-time configuration, updated by
 *          hal_lld_clock_switch_mode() when HAL_LLD_USE_CLOCK_MANAGEMENT
 *          is enabled.
 */
static halfreq_t efr32_clk_point_freq[EFR32_CLK_ARRAY_SIZE];

/**
 * @brief   Initializes the clock points table from the compile-time
 *          clock configuration.
 */
static void efr32_clock_points_init(void) {

  efr32_clk_point_freq[EFR32_CLK_SYSCLK]       = EFR32_SYSCLK;
  efr32_clk_point_freq[EFR32_CLK_HCLK]         = EFR32_HCLK;
  efr32_clk_point_freq[EFR32_CLK_PCLK]         = EFR32_PCLK;
  efr32_clk_point_freq[EFR32_CLK_RHCLK]        = EFR32_RHCLK;
  efr32_clk_point_freq[EFR32_CLK_HFRCODPLL]    = EFR32_HFRCODPLLCLK;
  efr32_clk_point_freq[EFR32_CLK_HFRCOEM23]    = EFR32_HFRCOEM23CLK;
  efr32_clk_point_freq[EFR32_CLK_FSRCO]        = EFR32_FSRCOCLK;
  efr32_clk_point_freq[EFR32_CLK_HFXO]         = EFR32_HFXOCLK;
  efr32_clk_point_freq[EFR32_CLK_CLKIN0]       = EFR32_CLKIN0CLK;
  efr32_clk_point_freq[EFR32_CLK_EM01GRPACLK]  = EFR32_EM01GRPACLK;
  efr32_clk_point_freq[EFR32_CLK_EM01GRPCCLK]  = EFR32_EM01GRPCCLK;
  efr32_clk_point_freq[EFR32_CLK_EM23GRPACLK]  = EFR32_EM23GRPACLK;
  efr32_clk_point_freq[EFR32_CLK_EM4GRPACLK]   = EFR32_EM4GRPACLK;
  efr32_clk_point_freq[EFR32_CLK_LFXO]         = EFR32_LFXOCLK;
  efr32_clk_point_freq[EFR32_CLK_LFRCO]        = EFR32_LFRCOCLK;
  efr32_clk_point_freq[EFR32_CLK_ULFRCO]       = EFR32_ULFRCOCLK;
}

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/

__STATIC_INLINE void efr32_calibrate_lfxo(void) {

  uint32_t gain_cal_value, captune_cal_value;
  uint32_t gain, captune;

  efr32_get_lfxo_calibration_values(&gain_cal_value, &captune_cal_value);

  gain = (LFXO->CAL & _LFXO_CAL_GAIN_MASK) >> _LFXO_CAL_GAIN_SHIFT;
  if (gain != gain_cal_value) {
    { volatile uint32_t sp = 1000000UL;
      while (((LFXO->SYNCBUSY & _LFXO_SYNCBUSY_CAL_MASK) == LFXO_SYNCBUSY_CAL) && (--sp != 0U)); }
    LFXO->CAL = (LFXO->CAL & ~_LFXO_CAL_GAIN_MASK) |
                ((gain_cal_value << _LFXO_CAL_GAIN_SHIFT) & _LFXO_CAL_GAIN_MASK);
    { volatile uint32_t sp = 1000000UL;
      while (((LFXO->SYNCBUSY & _LFXO_SYNCBUSY_CAL_MASK) != 0U) && (--sp != 0U)); }
  }

  while (true) {
    captune = (LFXO->CAL & _LFXO_CAL_CAPTUNE_MASK) >> _LFXO_CAL_CAPTUNE_SHIFT;

    if (captune > captune_cal_value) {
      --captune;
    }
    else if (captune < captune_cal_value) {
      ++captune;
    }
    else {
      break;
    }

    { volatile uint32_t sp = 1000000UL;
      while (((LFXO->SYNCBUSY & _LFXO_SYNCBUSY_CAL_MASK) == LFXO_SYNCBUSY_CAL) && (--sp != 0U)); }
    LFXO->CAL = (LFXO->CAL & ~_LFXO_CAL_CAPTUNE_MASK) |
                ((captune << _LFXO_CAL_CAPTUNE_SHIFT) & _LFXO_CAL_CAPTUNE_MASK);
    { volatile uint32_t sp = 1000000UL;
      while (((LFXO->SYNCBUSY & _LFXO_SYNCBUSY_CAL_MASK) == LFXO_SYNCBUSY_CAL) && (--sp != 0U)); }
  }
}

__STATIC_INLINE void efr32_set_voltage_scaling(void) {

  EMU->CTRL = (EMU->CTRL & ~_EMU_CTRL_EM23VSCALE_MASK) | EFR32_EM23_VSCALE;

  if (((EMU->STATUS & _EMU_STATUS_VSCALE_MASK) >> _EMU_STATUS_VSCALE_SHIFT) !=
      EFR32_EM01VSCALE_SEL) {
    /* VSCALEBUSY is not set immediately, so wait for the interrupt flag. No
       RAM access is allowed while scaling, hence no timeout counter. */
    EMU->IF_CLR = EMU_IF_VSCALEDONE;
    EMU->CMD = EFR32_EM01_VSCALE;
    while (((EMU->IF & EMU_IF_VSCALEDONE) == 0U) &&
           ((EMU->STATUS & EMU_STATUS_VSCALEFAILED) == 0U)) {
    }
  }
}

__STATIC_INLINE void efr32_set_flash_wait_states(uint32_t mode) {

  CMU->CLKEN1_SET = CMU_CLKEN1_MSC;
  MSC->READCTRL = (MSC->READCTRL & ~_MSC_READCTRL_MODE_MASK) | mode;
}

/**
 * @brief   Waits until an HFRCO accepts a new calibration value.
 */
__STATIC_INLINE void efr32_wait_hfrco(HFRCO_TypeDef *hfrco) {
  volatile uint32_t spin = 1000000UL;

  while (((hfrco->STATUS & (HFRCO_STATUS_SYNCBUSY | HFRCO_STATUS_FREQBSY)) != 0U) &&
         (--spin != 0U)) {
  }
}

#if EFR32_HFRCODPLL_ENABLED
/**
 * @brief   Switches HFRCODPLL to the band EFR32_HFRCODPLL_FREQ.
 * @note    SYSCLK may already run from this oscillator: voltage, flash wait
 *          states and prescalers must be safe for the new frequency.
 */
__STATIC_INLINE void efr32_set_hfrcodpll_band(void) {

  CMU->CLKEN0_SET = CMU_CLKEN0_HFRCO0;
  efr32_wait_hfrco(HFRCO0);
  HFRCO0->CAL = (DEVINFO->HFRCODPLLCAL[EFR32_HFRCODPLL_CAL_INDEX].HFRCODPLLCAL &
                 ~_HFRCO_CAL_CLKDIV_MASK) | EFR32_HFRCODPLL_CLKDIV;
  efr32_wait_hfrco(HFRCO0);
}
#endif

__STATIC_INLINE void efr32_enable_clock_sources(void) {

#if EFR32_LFXO_ENABLED
  /* Enable clock. */
  CMU->CLKEN0_SET = CMU_CLKEN0_LFXO;

  if ((LFXO->STATUS & (LFXO_STATUS_RDY | LFXO_STATUS_ENS)) ==
      (LFXO_STATUS_RDY | LFXO_STATUS_ENS)) {
    /* It went on during a reset, or the other TrustZone world has started it.
       Without a stop BURTC loses no time: a start takes about a second. */
    LFXO->CTRL_SET = LFXO_CTRL_FORCEEN | LFXO_CTRL_DISONDEMAND;
    efr32_calibrate_lfxo();
  }
  else {
    /* Disable LFXO. Note: the LFXO lives in the backup domain and may survive
       a system reset still enabled and demanded by e.g. SYSRTC — bound the
       wait so we never hang forever. */
    LFXO->CTRL_SET = LFXO_CTRL_DISONDEMAND;
    LFXO->CTRL_CLR = LFXO_CTRL_FORCEEN;
    {
      volatile uint32_t spin = 1000000UL;
      while (((LFXO->STATUS & _LFXO_STATUS_ENS_MASK) == LFXO_STATUS_ENS) &&
             (--spin != 0U)) {
      }
    }

    uint32_t gain_cal_value, captune_cal_value;
    efr32_get_lfxo_calibration_values(&gain_cal_value, &captune_cal_value);

    /* Configure LFXO as specified. */
    LFXO->CAL = (LFXO->CAL & ~(_LFXO_CAL_GAIN_MASK | _LFXO_CAL_CAPTUNE_MASK)) |
                ((gain_cal_value << _LFXO_CAL_GAIN_SHIFT) & _LFXO_CAL_GAIN_MASK) |
                ((captune_cal_value << _LFXO_CAL_CAPTUNE_SHIFT) & _LFXO_CAL_CAPTUNE_MASK);
  }

  LFXO->CTRL_SET = LFXO_CTRL_FORCEEN;

  {
    /* Bounded but generous: a cold 32 kHz crystal can take over a second to
       start, and every LF clock tree selected from LFXO (LCDCLK, EM23GRPACLK,
       SYSRTCCLK) latches a dead mux if the source is selected before RDY. */
    volatile uint32_t spin = 200000000UL;
    while (((LFXO->STATUS & (_LFXO_STATUS_RDY_MASK | _LFXO_STATUS_ENS_MASK)) !=
            (LFXO_STATUS_RDY | LFXO_STATUS_ENS)) && (--spin != 0U)) {
    }
  }
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_LFXO;
#endif

#if EFR32_HFXO_ENABLED
  CMU->CLKEN0_SET = CMU_CLKEN0_HFXO0;
  if ((HFXO0->STATUS & HFXO_STATUS_ENS) == 0U) {
    uint32_t xi, xo;

    efr32_get_hfxo_calibration_values(&xi, &xo);

    /* The other fields keep their values: without core bias and fixed
       capacitance the oscillator is not reliable. */
    HFXO0->XTALCTRL = (HFXO0->XTALCTRL & ~(_HFXO_XTALCTRL_CTUNEXIANA_MASK |
                                           _HFXO_XTALCTRL_CTUNEXOANA_MASK)) |
                      ((xi << _HFXO_XTALCTRL_CTUNEXIANA_SHIFT) & _HFXO_XTALCTRL_CTUNEXIANA_MASK) |
                      ((xo << _HFXO_XTALCTRL_CTUNEXOANA_SHIFT) & _HFXO_XTALCTRL_CTUNEXOANA_MASK);
  }
  HFXO0->CTRL_SET = HFXO_CTRL_FORCEEN;
  {
    /* The core bias is still being optimized after RDY. The clock must not be
       used before, otherwise the CPU executes wrong instructions. */
    const uint32_t ready = HFXO_STATUS_RDY | HFXO_STATUS_COREBIASOPTRDY |
                           HFXO_STATUS_ENS;
    volatile uint32_t spin = 4000000UL;
    while (((HFXO0->STATUS & ready) != ready) && (--spin != 0U)) {
    }
  }
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_HFXO0;
#endif

#if EFR32_LFRCO_ENABLED
  CMU->CLKEN0_SET = CMU_CLKEN0_LFRCO;
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_LFRCO;
#endif

#if EFR32_ULFRCO_ENABLED
  CMU->CLKEN0_SET = CMU_CLKEN0_ULFRCO;
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_ULFRCO;
#endif

#if EFR32_HFRCODPLL_ENABLED
  efr32_set_hfrcodpll_band();
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_HFRCO0;
#endif

#if EFR32_HFRCOEM23_ENABLED
  CMU->CLKEN0_SET = CMU_CLKEN0_HFRCOEM23;
  efr32_wait_hfrco(HFRCOEM23);
  HFRCOEM23->CAL = (HFRCOEM23->CAL & ~_HFRCO_CAL_CLKDIV_MASK) | EFR32_HFRCOPRE;
  HFRCOEM23->CTRL_SET = HFRCO_CTRL_FORCEEN;
  while ((HFRCOEM23->STATUS & _HFRCO_STATUS_RDY_MASK) != HFRCO_STATUS_RDY);
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_HFRCOEM23;
#endif

#if EFR32_FSRCO_ENABLED
  CMU->CLKEN0_SET = CMU_CLKEN0_FSRCO;
#else
  CMU->CLKEN0_CLR = CMU_CLKEN0_FSRCO;
#endif

#if defined(EFR32_CMU_SYSCLKCTRL)
  CMU->SYSCLKCTRL = (CMU->SYSCLKCTRL & ~_CMU_SYSCLKCTRL_MASK) | EFR32_CMU_SYSCLKCTRL;
#endif
}

__STATIC_INLINE void efr32_enable_em01grpaclk(void) {

#if EFR32_EM01GRPACLKSEL != EFR32_EM01GRPACLKSEL_NOCLOCK
#if EFR32_FSRCO_ENABLED && (EFR32_EM01GRPACLKSEL == EFR32_EM01GRPACLKSEL_FSRCO)
  CMU->EM01GRPACLKCTRL = (CMU->EM01GRPACLKCTRL & ~_CMU_EM01GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPACLKCTRL_CLKSEL_FSRCO;
#elif EFR32_HFRCODPLL_ENABLED && (EFR32_EM01GRPACLKSEL == EFR32_EM01GRPACLKSEL_HFRCODPLL)
  CMU->EM01GRPACLKCTRL = (CMU->EM01GRPACLKCTRL & ~_CMU_EM01GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPACLKCTRL_CLKSEL_HFRCODPLL;
#elif EFR32_HFXO_ENABLED && (EFR32_EM01GRPACLKSEL == EFR32_EM01GRPACLKSEL_HFXO)
  CMU->EM01GRPACLKCTRL = (CMU->EM01GRPACLKCTRL & ~_CMU_EM01GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPACLKCTRL_CLKSEL_HFXO;
#else
#error "No clock source selected for EFR32_EM01GRPACLK"
#endif
#else
#warning "EFR32_EM01GRPACLK can't be disabled"
#endif
}

__STATIC_INLINE void efr32_enable_em01grpcclk(void) {

#if EFR32_EM01GRPCCLKSEL != EFR32_EM01GRPCCLKSEL_NOCLOCK
#if EFR32_FSRCO_ENABLED && (EFR32_EM01GRPCCLKSEL == EFR32_EM01GRPCCLKSEL_FSRCO)
  CMU->EM01GRPCCLKCTRL = (CMU->EM01GRPCCLKCTRL & ~_CMU_EM01GRPCCLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPCCLKCTRL_CLKSEL_FSRCO;
#elif EFR32_HFRCODPLL_ENABLED && (EFR32_EM01GRPCCLKSEL == EFR32_EM01GRPCCLKSEL_HFRCODPLL)
  CMU->EM01GRPCCLKCTRL = (CMU->EM01GRPCCLKCTRL & ~_CMU_EM01GRPCCLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPCCLKCTRL_CLKSEL_HFRCODPLL;
#elif EFR32_HFXO_ENABLED && (EFR32_EM01GRPCCLKSEL == EFR32_EM01GRPCCLKSEL_HFXO)
  CMU->EM01GRPCCLKCTRL = (CMU->EM01GRPCCLKCTRL & ~_CMU_EM01GRPCCLKCTRL_CLKSEL_MASK) |
                         CMU_EM01GRPCCLKCTRL_CLKSEL_HFXO;
#else
#error "No clock source selected for EFR32_EM01GRPCCLK"
#endif
#else
#warning "EFR32_EM01GRPCCLK can't be disabled"
#endif
}

__STATIC_INLINE void efr32_enable_em23grpaclk(void) {

#if EFR32_EM23GRPACLKSEL != EFR32_EM23GRPACLKSEL_NOCLOCK
#if EFR32_LFXO_ENABLED && (EFR32_EM23GRPACLKSEL == EFR32_EM23GRPACLKSEL_LFXO)
  CMU->EM23GRPACLKCTRL = (CMU->EM23GRPACLKCTRL & ~_CMU_EM23GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM23GRPACLKCTRL_CLKSEL_LFXO;

#elif EFR32_LFRCO_ENABLED && (EFR32_EM23GRPACLKSEL == EFR32_EM23GRPACLKSEL_LFRCO)
  CMU->EM23GRPACLKCTRL = (CMU->EM23GRPACLKCTRL & ~_CMU_EM23GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM23GRPACLKCTRL_CLKSEL_LFRCO;

#elif EFR32_ULFRCO_ENABLED && (EFR32_EM23GRPACLKSEL == EFR32_EM23GRPACLKSEL_ULFRCO)
  CMU->EM23GRPACLKCTRL = (CMU->EM23GRPACLKCTRL & ~_CMU_EM23GRPACLKCTRL_CLKSEL_MASK) |
                         CMU_EM23GRPACLKCTRL_CLKSEL_ULFRCO;
#else
#error "No clock source selected for EFR32_EM23GRPACLK"
#endif
#else
#warning "EFR32_EM23GRPACLK can't be disabled"
#endif
}

__STATIC_INLINE void efr32_enable_em4grpaclk(void) {

#if EFR32_LFXO_ENABLED && (EFR32_EM4GRPACLKSEL == EFR32_EM4GRPACLKSEL_LFXO)
  CMU->EM4GRPACLKCTRL = CMU_EM4GRPACLKCTRL_CLKSEL_LFXO;
#elif EFR32_LFRCO_ENABLED && (EFR32_EM4GRPACLKSEL == EFR32_EM4GRPACLKSEL_LFRCO)
  CMU->EM4GRPACLKCTRL = CMU_EM4GRPACLKCTRL_CLKSEL_LFRCO;
#elif EFR32_ULFRCO_ENABLED && (EFR32_EM4GRPACLKSEL == EFR32_EM4GRPACLKSEL_ULFRCO)
  CMU->EM4GRPACLKCTRL = CMU_EM4GRPACLKCTRL_CLKSEL_ULFRCO;
#elif EFR32_EM4GRPACLKSEL == EFR32_EM4GRPACLKSEL_NOCLOCK
  CMU->EM4GRPACLKCTRL = 0U;
#else
#error "No enabled clock source selected for EFR32_EM4GRPACLK"
#endif
}

__STATIC_INLINE void efr32_enable_buram(void) {

  CMU->CLKEN0_SET = CMU_CLKEN0_BURAM;
}

__STATIC_INLINE void efr32_enable_eusartclk(void) {

#if EFR32_EUSART1SEL != EFR32_EUSART1SEL_NOCLOCK
#if EFR32_LFRCO_ENABLED && EFR32_EUSART1SEL == EFR32_EUSART1SEL_LFRCO
  CMU->EUSART0CLKCTRL = (CMU->EUSART0CLKCTRL & ~_CMU_EUSART0CLKCTRL_CLKSEL_MASK)\
    | _CMU_EUSART0CLKCTRL_CLKSEL_LFRCO;
#elif EFR32_LFXO_ENABLED && EFR32_EUSART1SEL == EFR32_EUSART1SEL_LFXO
  CMU->EUSART0CLKCTRL = (CMU->EUSART0CLKCTRL & ~_CMU_EUSART0CLKCTRL_CLKSEL_MASK)\
    | _CMU_EUSART0CLKCTRL_CLKSEL_LFXO;
#elif EFR32_HFRCOEM23_ENABLED && EFR32_EUSART1SEL == EFR32_EUSART1SEL_HFRCOEM23
  CMU->EUSART0CLKCTRL = (CMU->EUSART0CLKCTRL & ~_CMU_EUSART0CLKCTRL_CLKSEL_MASK)\
    | CMU_EUSART0CLKCTRL_CLKSEL_HFRCOEM23;
#elif EFR32_HFRCODPLL_ENABLED && EFR32_EUSART1SEL == EFR32_EUSART1SEL_EM01GRPCCLK
  CMU->EUSART0CLKCTRL = (CMU->EUSART0CLKCTRL & ~_CMU_EUSART0CLKCTRL_CLKSEL_MASK)\
    | CMU_EUSART0CLKCTRL_CLKSEL_EM01GRPCCLK;
#else
#error "No clock source selected for EFR32_EUSART1SEL"
#endif
#else
  CMU->EUSART0CLKCTRL = (CMU->EUSART0CLKCTRL & ~_CMU_EUSART0CLKCTRL_CLKSEL_MASK)\
    | CMU_EUSART0CLKCTRL_CLKSEL_DISABLED;
#endif

/* EUSART1/EUSART2 (EUSART23) share EM01GRPCCLK on FG23 — the clock source
   is already configured by efr32_enable_em01grpcclk(). Nothing to do here
   regardless of EFR32_EUSART23SEL. */
}

__STATIC_INLINE void efr32_enable_vdacclk(void) {

#if EFR32_DAC1SEL != EFR32_DAC1SEL_NOCLOCK
#if EFR32_EM01GRPACLK_ENABLED && EFR32_DAC1SEL == EFR32_DAC1SEL_EM01GRPACLK
  CMU->VDAC0CLKCTRL = (CMU->VDAC0CLKCTRL & ~_CMU_VDAC0CLKCTRL_CLKSEL_MASK)\
    | CMU_VDAC0CLKCTRL_CLKSEL_EM01GRPACLK;
#elif EFR32_EM23GRPACLK_ENABLED && EFR32_DAC1SEL == EFR32_DAC1SEL_EM23GRPACLK
  CMU->VDAC0CLKCTRL = (CMU->VDAC0CLKCTRL & ~_CMU_VDAC0CLKCTRL_CLKSEL_MASK)\
    | CMU_VDAC0CLKCTRL_CLKSEL_EM23GRPACLK;
#elif EFR32_FSRCO_ENABLED && EFR32_DAC1SEL == EFR32_DAC1SEL_FSRCO
  CMU->VDAC0CLKCTRL = (CMU->VDAC0CLKCTRL & ~_CMU_VDAC0CLKCTRL_CLKSEL_MASK)\
    | CMU_VDAC0CLKCTRL_CLKSEL_FSRCO;
#elif EFR32_HFRCOEM23_ENABLED && EFR32_DAC1SEL == EFR32_DAC1SEL_HFRCOEM23
  CMU->VDAC0CLKCTRL = (CMU->VDAC0CLKCTRL & ~_CMU_VDAC0CLKCTRL_CLKSEL_MASK)\
    | CMU_VDAC0CLKCTRL_CLKSEL_HFRCOEM23;
#else
#error "No clock source selected for EFR32_DAC1SEL"
#endif
#else
  CMU->CLKEN1 = (CMU->CLKEN1 & ~_CMU_CLKEN1_VDAC0_MASK)\
    | CMU_CLKEN1_VDAC0_DEFAULT;
#endif
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/

/**
 * @brief   EFR32FG23 chip and errata initialization.
 * @note    All the involved constants come from the file @p board.h.
 * @note    This function should be invoked just after the system reset.
 *
 * @special
 */

void efr32_chip_init(void) {

  /* Erratum CUR_E302: with the FPU disabled the FSRCO keeps running in EM1,
     about 500 uA more. Programs built without FPU only enable it. */
  SCB->CPACR |= (3UL << 20) | (3UL << 22);
#if defined(__ARM_FEATURE_CMSE) && (__ARM_FEATURE_CMSE == 3U)
  SCB->NSACR |= SCB_NSACR_CP10_Msk | SCB_NSACR_CP11_Msk;
#endif
  __DSB();
  __ISB();

  /* Disable any watchdog left running by the bootloader or a previous
     application — the WDOG lives in the always-on domain and its enable
     survives system resets, causing spurious resets otherwise. */
#if defined(WDOG0) && !EFR32_NO_INIT
  CMU->CLKEN0_SET = CMU_CLKEN0_WDOG0;
  WDOG0->LOCK = 0x0000ABE8UL;   /* unlock (bootloader may have locked it) */
  WDOG0->EN_CLR = 1U;
#endif
}

/**
 * @brief   Returns the gain and the tuning of the LFXO, can be overridden.
 * @details The tuning is the field lfxo_tune of the user data page
 *          (efr32_userdata.h) or, if that is erased, the value of the board.
 *
 * @param[out] gain     gain of the oscillator
 * @param[out] captune  load capacitance, 0..127
 */
CC_WEAK void efr32_get_lfxo_calibration_values(uint32_t *gain, uint32_t *captune) {

  osalDbgAssert(gain != NULL, "gain must be not NULL");
  osalDbgAssert(captune != NULL, "captune must be not NULL");

  *gain = LFXO_RTC_GAIN_DEFAULT_VALUE;
  *captune = EFR32_USERDATA->lfxo_tune;
  if (*captune > (_LFXO_CAL_CAPTUNE_MASK >> _LFXO_CAL_CAPTUNE_SHIFT)) {
    /* Erased. */
    *captune = LFXO_RTC_CAPTUNE_DEFAULT_VALUE;
  }
}

#if EFR32_HFXO_ENABLED || defined(__DOXYGEN__)
/**
 * @brief   Returns the crystal tuning of the HFXO, can be overridden.
 * @details First valid value of: module calibration in DEVINFO, field
 *          hfxo_ctune of the user data page (efr32_userdata.h), @p EFR32_HFXO_CTUNE of the board.
 *          Without any of them the reset value of the chip is used.
 *
 * @param[out] ctune_xi load capacitance on XI, 0..255
 * @param[out] ctune_xo load capacitance on XO, 0..255
 */
CC_WEAK void efr32_get_hfxo_calibration_values(uint32_t *ctune_xi, uint32_t *ctune_xo) {
  uint32_t ctune;

  osalDbgAssert(ctune_xi != NULL, "ctune_xi must be not NULL");
  osalDbgAssert(ctune_xo != NULL, "ctune_xo must be not NULL");

  if ((DEVINFO->MODULEINFO & _DEVINFO_MODULEINFO_HFXOCALVAL_MASK) ==
      DEVINFO_MODULEINFO_HFXOCALVAL_VALID) {
    ctune = (DEVINFO->MODXOCAL & _DEVINFO_MODXOCAL_HFXOCTUNEXIANA_MASK) >>
            _DEVINFO_MODXOCAL_HFXOCTUNEXIANA_SHIFT;
  }
  else if (EFR32_USERDATA->hfxo_ctune != EFR32_USERDATA_ERASED16) {
    ctune = EFR32_USERDATA->hfxo_ctune & 0xFFU;
  }
  else {
#if defined(EFR32_HFXO_CTUNE)
    ctune = EFR32_HFXO_CTUNE;
#else
    ctune = _HFXO_XTALCTRL_CTUNEXIANA_DEFAULT;
#endif
  }

  *ctune_xi = ctune;
  ctune += EFR32_HFXO_CTUNE_XO_DELTA;
  *ctune_xo = (ctune > 0xFFU) ? 0xFFU : ctune;
}
#endif /* EFR32_HFXO_ENABLED */

/**
 * @brief   EFR32FG23 clocks initialization.
 * @note    All the involved constants come from the file @p board.h.
 * @note    This function should be invoked just after the system reset.
 *
 * @special
 */
void efr32_clock_init(void) {

#if !EFR32_NO_INIT
  /* The oscillator frequency changes below and a bootloader may have left a
     different setup: start with settings that are safe for all frequencies. */
  efr32_set_flash_wait_states(MSC_READCTRL_MODE_WS2);
  CMU->SYSCLKCTRL_SET = CMU_SYSCLKCTRL_PCLKPRESC_DIV2 | CMU_SYSCLKCTRL_RHCLKPRESC_DIV2;
#if EFR32_EM01VSCALE_SEL == EFR32_EM01_VSCALESEL_1V1
  /* Raise the voltage before the frequency. */
  efr32_set_voltage_scaling();
#endif

  efr32_enable_clock_sources();
  efr32_enable_em01grpaclk();
  efr32_enable_em01grpcclk();
  efr32_enable_em23grpaclk();
  efr32_enable_em4grpaclk();
  efr32_enable_buram();
  efr32_enable_eusartclk();
  efr32_enable_vdacclk();

#if EFR32_EM01VSCALE_SEL != EFR32_EM01_VSCALESEL_1V1
  /* Lower the voltage after the frequency. */
  efr32_set_voltage_scaling();
#endif
  efr32_set_flash_wait_states(EFR32_MSC_READCTRL_MODE);
#endif /* !EFR32_NO_INIT */
}

/**
 * @brief efr32_escape_hatch()
 * When developing or debugging code that enters EM2 or
 * lower, it's a good idea to have an "escape hatch" type
 * mechanism, e.g. a way to pause the device so that a debugger can
 * connect in order to erase flash, among other things.
 *
 * Before proceeding with this example, make sure ESCAPE_HATCH_PAD is not
 * grounded. If the ESCAPE_HATCH_PIN pin is low, execute the breakpoint instruction
 * to stop the processor in EM0 and allow a debug connection to be made.
 */
void efr32_escape_hatch(void) {

#if defined(ESCAPE_HATCH_ENABLE) && (ESCAPE_HATCH_ENABLE == TRUE)
  const uint32_t port = ESCAPE_HATCH_PORT;
  const uint32_t pin  = ESCAPE_HATCH_PIN;
  const bool gpio_clk_was_enabled = (CMU->CLKEN0 & CMU_CLKEN0_GPIO) != 0U;
  unsigned int pin_state;

  CMU->CLKEN0_SET = CMU_CLKEN0_GPIO;

  GPIO->P_SET[port].DOUT = 1UL << pin;
  if (pin < 8) {
    GPIO->P[port].MODEL = (GPIO->P[port].MODEL & ~(0xFu << (pin * 4))) |
                          (GPIO_P_MODEL_MODE0_INPUTPULLFILTER << (pin * 4));
  }
  else {
    GPIO->P[port].MODEH = (GPIO->P[port].MODEH & ~(0xFu << (pin * 4))) |
                          (GPIO_P_MODEL_MODE0_INPUTPULLFILTER << (pin * 4));
  }

  pin_state = (GPIO->P[port].DIN >> pin) & 1;

  if (pin_state == 0) { /* Pi asserted, so break into debugger. */
    __BKPT(0);
  }
  else { /* Pin not asserted, so disable input. */
    if (pin < 8) {
      GPIO->P[port].MODEL = (GPIO->P[port].MODEL & ~(0xFu << (pin * 4))) |
                            (GPIO_P_MODEL_MODE0_DISABLED << (pin * 4));
    }
    else {
      GPIO->P[port].MODEH = (GPIO->P[port].MODEH & ~(0xFu << (pin * 4))) |
                            (GPIO_P_MODEL_MODE0_DISABLED << (pin * 4));
    }

    if (!gpio_clk_was_enabled) {
      CMU->CLKEN0_CLR = CMU_CLKEN0_GPIO;
    }
  }
#endif
}


/**
 * @brief   Low level HAL driver initialization.
 *
 * @notapi
 */
void hal_lld_init(void) {

  /* Clock points table initialization from the compile-time config. */
  efr32_clock_points_init();

  /* DMA subsystems initialization.*/
#if defined(EFR32_DMA_REQUIRED)
  dmaInit();
#endif

  /* NVIC initialization.*/
  nvicInit();

#if EFR32_RAIL_USE_RAIL
  rail_lld_init();
#endif
}

/**
 * @brief   Returns the frequency of a clock point in Hz.
 *
 * @param[in] clkpt     clock point to be returned
 * @return              The clock point frequency in Hz or zero if the
 *                      frequency is unknown.
 *
 * @notapi
 */
halfreq_t hal_lld_get_clock_point(halclkpt_t clkpt) {

  if (clkpt >= (halclkpt_t)EFR32_CLK_ARRAY_SIZE) {
    return 0U;
  }

  return efr32_clk_point_freq[clkpt];
}

#if defined(HAL_LLD_USE_CLOCK_MANAGEMENT) || defined(__DOXYGEN__)
/**
 * @brief   Decodes the HCLK prescaler field of CMU_SYSCLKCTRL.
 * @return  The divider, or 0 if the field encoding is invalid.
 */
static uint32_t efr32_hclkpresc_div(uint32_t sysclkctrl) {

  switch ((sysclkctrl & _CMU_SYSCLKCTRL_HCLKPRESC_MASK) >>
          _CMU_SYSCLKCTRL_HCLKPRESC_SHIFT) {
  case _CMU_SYSCLKCTRL_HCLKPRESC_DIV1:  return 1U;
  case _CMU_SYSCLKCTRL_HCLKPRESC_DIV2:  return 2U;
  case _CMU_SYSCLKCTRL_HCLKPRESC_DIV4:  return 4U;
  case _CMU_SYSCLKCTRL_HCLKPRESC_DIV8:  return 8U;
  case _CMU_SYSCLKCTRL_HCLKPRESC_DIV16: return 16U;
  default:                              return 0U;
  }
}

/**
 * @brief   Switches to a different clock configuration
 * @details Applies the SYSCLK source and prescalers carried by @p ccp to
 *          CMU_SYSCLKCTRL and updates the run-time clock points table.
 *          Only the source/divider fields are switchable at run-time; the
 *          oscillator enables remain as configured at init.
 *
 * @param[in] ccp       pointer to clock a @p halclkcfg_t structure
 * @return              The clock switch result.
 * @retval false        if the clock switch succeeded
 * @retval true         if the clock switch failed
 *
 * @notapi
 */
bool hal_lld_clock_switch_mode(const halclkcfg_t *ccp) {
  uint32_t newctrl, hpre_div, wsmode;
  halfreq_t sysclk, hclk, pclk, rhclk;

  if (ccp == NULL) {
    return true;
  }

  newctrl = ccp->sysclkctrl & _CMU_SYSCLKCTRL_MASK;

  /* Resolve the new SYSCLK frequency from the selected source. */
  switch (newctrl & _CMU_SYSCLKCTRL_CLKSEL_MASK) {
  case _CMU_SYSCLKCTRL_CLKSEL_FSRCO:     sysclk = EFR32_FSRCOCLK;    break;
  case _CMU_SYSCLKCTRL_CLKSEL_HFRCODPLL: sysclk = EFR32_HFRCODPLLCLK; break;
  case _CMU_SYSCLKCTRL_CLKSEL_HFXO:
#if EFR32_HFXO_ENABLED
    sysclk = EFR32_HFXOCLK;
#else
    return true;  /* HFXO not enabled at init */
#endif
    break;
  case _CMU_SYSCLKCTRL_CLKSEL_CLKIN0:
    if (EFR32_CLKIN0CLK == 0U) {
      return true;  /* no external clock frequency known */
    }
    sysclk = EFR32_CLKIN0CLK;
    break;
  default:
    return true;
  }

  hpre_div = efr32_hclkpresc_div(newctrl);
  if (hpre_div == 0U) {
    return true;
  }
  hclk  = sysclk / hpre_div;
  pclk  = hclk / (((newctrl >> _CMU_SYSCLKCTRL_PCLKPRESC_SHIFT) & 1U) + 1U);
  rhclk = sysclk / (((newctrl >> _CMU_SYSCLKCTRL_RHCLKPRESC_SHIFT) & 1U) + 1U);

  /* The voltage scaling is fixed at compile time: refuse configurations
     that would exceed the limits of the configured scaling level. */
  if (sysclk > VSCALE_1V1_MAX_FREQ) {
    return true;
  }
  if ((sysclk > VSCALE_1V0_MAX_FREQ) && (EFR32_EM01_VSCALE != EFR32_EM01_VSCALE_1V1)) {
    return true;
  }
  if ((pclk > EFR32_PCLK_MAX_FREQ) || (rhclk > EFR32_RHCLK_MAX_FREQ)) {
    return true;
  }

  if (sysclk == EFR32_SYSCLK) {
    wsmode = EFR32_MSC_READCTRL_MODE;
  }
  else if (sysclk <= EFR32_FLASH_WS0_MAX_FREQ) {
    wsmode = MSC_READCTRL_MODE_WS0;
  }
  else {
    wsmode = MSC_READCTRL_MODE_WS1;
  }

  /* Apply the new settings, with safe wait states during the change. */
  efr32_set_flash_wait_states(MSC_READCTRL_MODE_WS2);
  CMU->SYSCLKCTRL = (CMU->SYSCLKCTRL & ~_CMU_SYSCLKCTRL_MASK) | newctrl;
  efr32_set_flash_wait_states(wsmode);

  /* Update the run-time clock points table. */
  efr32_clk_point_freq[EFR32_CLK_SYSCLK]     = sysclk;
  efr32_clk_point_freq[EFR32_CLK_HCLK]       = hclk;
  efr32_clk_point_freq[EFR32_CLK_PCLK]       = pclk;
  efr32_clk_point_freq[EFR32_CLK_RHCLK]      = rhclk;

  return false;
}
#endif /* defined(HAL_LLD_USE_CLOCK_MANAGEMENT) */

/*===========================================================================*/
/* Low-power mode support (EM2/EM3).                                         */
/*===========================================================================*/

/**
 * @brief   Configure whether WFI enters EM2 or EM3.
 *
 * @param[in] em3   true = WFI enters EM3, false = WFI enters EM2.
 */
void efr32_set_sleep_mode(bool em3) {
  /* On Series 2, the SLEEPDEEP bit in SCB->SCR controls EM2 vs EM3 entry.
     EM2 = normal sleep (SLEEPDEEP=0), EM3 = deep sleep (SLEEPDEEP=1). */
  if (em3) {
    SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
  } else {
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
  }
}

/**
 * @brief   Clocks for EM2.
 * @details EM2 stops the HFXO. The core must not use it again before it is
 *          stable, so it wakes up with the FSRCO. HFRCOEM23 would go on in EM2.
 */
void efr32_em2_prepare(void) {

#if EFR32_HFRCOEM23_ENABLED
  HFRCOEM23->CTRL_CLR = HFRCO_CTRL_FORCEEN;
#endif
#if EFR32_SYSCLKSEL == EFR32_SYSCLKSEL_HFXO
  CMU->SYSCLKCTRL = (CMU->SYSCLKCTRL & ~_CMU_SYSCLKCTRL_CLKSEL_MASK) |
                    CMU_SYSCLKCTRL_CLKSEL_FSRCO;
  (void)CMU->SYSCLKCTRL;
  HFXO0->CTRL_CLR = HFXO_CTRL_FORCEEN;
#endif
}

/**
 * @brief   Clocks as before EM2, waits until the HFXO is stable.
 */
void efr32_em2_restore(void) {

#if EFR32_SYSCLKSEL == EFR32_SYSCLKSEL_HFXO
  const uint32_t ready = HFXO_STATUS_RDY | HFXO_STATUS_COREBIASOPTRDY |
                         HFXO_STATUS_ENS;

  HFXO0->CTRL_SET = HFXO_CTRL_FORCEEN;
  while ((HFXO0->STATUS & ready) != ready) {
  }
  CMU->SYSCLKCTRL = (CMU->SYSCLKCTRL & ~_CMU_SYSCLKCTRL_CLKSEL_MASK) |
                    CMU_SYSCLKCTRL_CLKSEL_HFXO;
  (void)CMU->SYSCLKCTRL;
#endif
}

/**
 * @brief   Enter EM2 (deep sleep). Returns after wake-up interrupt.
 * @details On EFR32 Series 2, EM2 is entered by WFI with SLEEPDEEP set;
 *          SLEEPDEEP=0 would only reach EM1. Any enabled interrupt (e.g.
 *          the LETIMER0 tick, which keeps running in EM2) wakes the CPU.
 */
void efr32_enter_em2(void) {
  const uint32_t primask = __get_PRIMASK();

  __disable_irq();
  efr32_em2_prepare();
  SCB->SCR |= SCB_SCR_SLEEPDEEP_Msk;
  __DSB();
  __WFI();
  SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
  efr32_em2_restore();
  __set_PRIMASK(primask);
}

/**
 * @brief   Enter EM3 (deep sleep with RAM retention). Returns after wake-up.
 */
void efr32_enter_em3(void) {
  efr32_set_sleep_mode(true);
  __WFI();
}

/** @} */
