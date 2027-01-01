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
 * @file    EFR32FG23/efr32_userdata.h
 * @brief   Map of the user data page.
 *
 * @details The page (1 kB at USERDATA_BASE) is not touched by firmware updates
 *          or a mass erase of the main flash. The first half has the layout of
 *          the manufacturing tokens of the Gecko SDK
 *          (sl_token_manufacturing_series_2.h), so that Simplicity Commander
 *          can write them. The second half belongs to the application.
 *          An erased value has all bits set.
 *
 * @addtogroup HAL
 * @{
 */

#ifndef EFR32_USERDATA_H
#define EFR32_USERDATA_H

#include <stddef.h>
#include <stdint.h>

/**
 * @brief   Content of the user data page.
 */
typedef struct {
  uint8_t   reserved_000[2];
  uint8_t   custom_eui64[8];            /**< 0x002 */
  uint8_t   reserved_00a[2];
  uint16_t  custom_version;             /**< 0x00C */
  uint8_t   reserved_00e[2];
  uint8_t   string[16];                 /**< 0x010 */
  uint8_t   board_name[16];             /**< 0x020 */
  uint16_t  manufacturer_id;            /**< 0x030 */
  uint8_t   reserved_032[2];
  uint16_t  phy_config;                 /**< 0x034 */
  uint8_t   reserved_036[2];
  uint16_t  ash_config[20];             /**< 0x038 */
  uint16_t  synth_freq_offset;          /**< 0x060 */
  uint8_t   reserved_062[2];
  uint16_t  cca_threshold;              /**< 0x064 */
  uint8_t   reserved_066[2];
  uint8_t   ezsp_storage[8];            /**< 0x068 */
  uint16_t  xo_tune;                    /**< 0x070 */
  uint8_t   reserved_072[2];
  uint8_t   zwave_country_freq;         /**< 0x074 */
  uint8_t   reserved_075[3];
  uint8_t   zwave_hw_version;           /**< 0x078 */
  uint8_t   reserved_079[3];
  uint8_t   zwave_random[16];           /**< 0x07C */
  uint8_t   serial_number[16];          /**< 0x08C */
  uint8_t   lfxo_tune;                  /**< 0x09C, LFXO tuning, 0..127.
                                             Read by the HAL at startup.      */
  uint8_t   reserved_09d[99];
  uint16_t  hfxo_ctune;                 /**< 0x100, HFXO tuning on XI, 0..255.
                                             Read by the HAL at startup.      */
  uint8_t   reserved_102[2];
  uint8_t   kit_signature[4];           /**< 0x104 */
  uint8_t   reserved_108[232];
  uint8_t   ember_eui64[8];             /**< 0x1F0 */
  uint8_t   reserved_1f8[8];
  uint32_t  application[128];           /**< 0x200, free for the application. */
} efr32_userdata_t;

/**
 * @brief   Value of an erased 16 bit field.
 */
#define EFR32_USERDATA_ERASED16         0xFFFFU

/**
 * @brief   The user data page, read only.
 * @note    Writing needs the Secure Engine or the EFL driver.
 */
#define EFR32_USERDATA                  ((const volatile efr32_userdata_t *)USERDATA_BASE)

/* The positions are fixed by the Gecko SDK. */
#define EFR32_USERDATA_CHECK(field, offset)                                   \
  _Static_assert(offsetof(efr32_userdata_t, field) == (offset),               \
                 "wrong position of " #field)

#if !defined(__cplusplus)
EFR32_USERDATA_CHECK(custom_eui64,       0x002U);
EFR32_USERDATA_CHECK(custom_version,     0x00CU);
EFR32_USERDATA_CHECK(string,             0x010U);
EFR32_USERDATA_CHECK(board_name,         0x020U);
EFR32_USERDATA_CHECK(manufacturer_id,    0x030U);
EFR32_USERDATA_CHECK(phy_config,         0x034U);
EFR32_USERDATA_CHECK(ash_config,         0x038U);
EFR32_USERDATA_CHECK(synth_freq_offset,  0x060U);
EFR32_USERDATA_CHECK(cca_threshold,      0x064U);
EFR32_USERDATA_CHECK(ezsp_storage,       0x068U);
EFR32_USERDATA_CHECK(xo_tune,            0x070U);
EFR32_USERDATA_CHECK(zwave_country_freq, 0x074U);
EFR32_USERDATA_CHECK(zwave_hw_version,   0x078U);
EFR32_USERDATA_CHECK(zwave_random,       0x07CU);
EFR32_USERDATA_CHECK(serial_number,      0x08CU);
EFR32_USERDATA_CHECK(lfxo_tune,          0x09CU);
EFR32_USERDATA_CHECK(hfxo_ctune,         0x100U);
EFR32_USERDATA_CHECK(kit_signature,      0x104U);
EFR32_USERDATA_CHECK(ember_eui64,        0x1F0U);
EFR32_USERDATA_CHECK(application,        0x200U);
_Static_assert(sizeof(efr32_userdata_t) == USERDATA_SIZE,
               "wrong size of the user data page");
#endif

#endif /* EFR32_USERDATA_H */

/** @} */
