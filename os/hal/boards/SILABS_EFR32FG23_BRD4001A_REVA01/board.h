/*
    ChibiOS - Copyright (C) 2023 Xael South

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

#ifndef _BOARD_H_
#define _BOARD_H_

/*
 * Board identifier.
 */
#define BOARD_SILABS_EFR32FG23_BRD4001A_REVA01
#define BOARD_NAME "BOARD_SILABS_EFR32FG23_BRD4001A_REVA01"

/*
 * Board frequencies.
 */

#if defined(LFXO_FREQ)
#define EFR32_LFXO_FREQ                 LFXO_FREQ
#endif

#if !defined(EFR32_LFXO_FREQ)
#define EFR32_LFXO_FREQ                 32768UL
#endif

#if defined(HFXO_FREQ)
#define EFR32_HFXO_FREQ                 HFXO_FREQ
#endif

#if !defined(EFR32_HFXO_FREQ)
#define EFR32_HFXO_FREQ                 39000000UL
#endif

#if defined(CLKIN0_FREQ)
#define EFR32_CLKIN0_FREQ               CLKIN0_FREQ
#endif

#if !defined(EFR32_CLKIN0_FREQ)
#define EFR32_CLKIN0_FREQ               0UL
#endif

#if defined(LFRCO_FREQ)
#define EFR32_LFRCO_FREQ                LFRCO_FREQ
#endif

#if !defined(EFR32_LFRCO_FREQ)
#define EFR32_LFRCO_FREQ                32768UL
#endif

#if defined(FSRCO_FREQ)
#define EFR32_FSRCO_FREQ                FSRCO_FREQ
#endif

#if !defined(EFR32_FSRCO_FREQ)
#define EFR32_FSRCO_FREQ                20000000UL
#endif

/* DC-DC converter of the chip: TRUE uses it, FALSE blocks it (bypass). It
   needs an inductor and a capacitor on the board. Not checked here. */
#if !defined(EFR32_DCDC_ENABLED)
#define EFR32_DCDC_ENABLED              FALSE
#endif

/*
 * Board calibration values.
 */

/** LFXO default gain value. */
#define LFXO_RTC_GAIN_DEFAULT_VALUE     0x02UL

/** LFXO captune default value, manually estimated by measuring 32.768 kHz on
    CLKOUTn pin. */
#define LFXO_RTC_CAPTUNE_DEFAULT_VALUE  0x1CUL

/*
 * Hatch port and pin to get into debugger on startup.
 */
#define ESCAPE_HATCH_PORT               GPIO_PORTC
#define ESCAPE_HATCH_PIN                3

/*
 * MCU type as defined in the Silicon Labs header.
 */
#if !defined(EFR32FG23A010F256GM48)
#define EFR32FG23A010F256GM48           1
#endif

#if !defined(_FROM_ASM_)
#ifdef __cplusplus
extern "C" {
#endif
  void boardInit(void);
#ifdef __cplusplus
}
#endif
#endif /* _FROM_ASM_ */

#endif /* _BOARD_H_ */
