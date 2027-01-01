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
 * @file    EFR32FG23/efr32_hfxo.h
 * @brief   Tuning of the crystal oscillators, calibration of the HFXO.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef EFR32_HFXO_H
#define EFR32_HFXO_H

/**
 * @brief   Load capacitance on XO is higher than on XI by this value.
 * @details Compensates an imbalance in the chip. Same value as in emlib.
 */
#if !defined(EFR32_HFXO_CTUNE_XO_DELTA) || defined(__DOXYGEN__)
#define EFR32_HFXO_CTUNE_XO_DELTA       40U
#endif

/**
 * @brief   Highest tuning value that leaves room for the higher value on XO.
 */
#define EFR32_HFXO_CTUNE_MAX            (255U - EFR32_HFXO_CTUNE_XO_DELTA)

/**
 * @brief   Highest tuning value of the LFXO.
 */
#define EFR32_LFXO_CAPTUNE_MAX          (_LFXO_CAL_CAPTUNE_MASK >>             \
                                         _LFXO_CAL_CAPTUNE_SHIFT)

/**
 * @brief   Result of a calibration.
 */
typedef struct {
  uint32_t          ctune;          /**< Tuning on XI, for the user data page. */
  int32_t           deviation;      /**< Remaining deviation in ppb.          */
} efr32_hfxo_cal_t;

#ifdef __cplusplus
extern "C" {
#endif
  uint32_t efr32_hfxo_get_ctune(void);
  bool efr32_hfxo_set_ctune(uint32_t ctune);
  bool efr32_hfxo_measure(int32_t lfxo_deviation, int32_t *deviation);
  bool efr32_hfxo_calibrate(int32_t lfxo_deviation, efr32_hfxo_cal_t *result);
  uint32_t efr32_lfxo_get_captune(void);
  bool efr32_lfxo_set_captune(uint32_t captune);
#ifdef __cplusplus
}
#endif

#endif /* EFR32_HFXO_H */

/** @} */
