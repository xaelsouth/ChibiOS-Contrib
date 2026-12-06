/*
    ChibiOS - Copyright (C) 2006-2026 Xael South.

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
#define BOARD_IMX23_EVK
#define BOARD_NAME              "NXP i.MX23 EVK (128MB SDRAM)"

/*
 * Board capabilities: applications gate features on these, not on the
 * board identifier.
 */
#define BOARD_HAS_LCD                   /* LCDIF panel + LRADC touch      */
#define BOARD_HAS_NAND                  /* GPMI NAND (ROM boot + storage) */

/*
 * SDRAM size: 128MB. Single knob sizing the ChibiOS memory map; the linker
 * script (IMX23.ld) is preprocessed with this board.h. Plain literal (no
 * U/L suffix), valid in both C and linker-script context.
 */
#define IMX23_RAM_SIZE          0x8000000

/*
 * CPU clock as left by the bootstream (informational).
 */
#define IMX23_CPU_HZ            454000000

/*
 * Test the 480x272 panel timings from the local U-Boot configuration.
 * The upstream EVK device tree describes an 800x480 Seiko panel instead.
 */
#define IMX23_LCD_WIDTH         480
#define IMX23_LCD_HEIGHT        272
#define IMX23_LCD_HSYNC         41
#define IMX23_LCD_HBP           2
#define IMX23_LCD_HFP           2
#define IMX23_LCD_VSYNC         10
#define IMX23_LCD_VBP           2
#define IMX23_LCD_VFP           2
#define IMX23_LCD_PIXCLK_HZ     9000000
/* DE high active, HSYNC/VSYNC low, DOTCLK samples on the falling edge. */
#define IMX23_LCD_FLAGS         0x04U  /* MXS_LCDIF_FLAG_DE_HIGH */

/* 4-wire resistive touch on the LRADC (imx23-evk.dts: 4 wires). */
#define BOARD_TOUCH_X_SENSE     4U      /* XM, sensed for Y coordinate    */
#define BOARD_TOUCH_Y_SENSE     3U      /* YP, sensed for X coordinate    */
/* Fallback raw edge values (uncalibrated, Y inverted as observed on the
   connected panel). Run the "touchcal" shell command and paste the
   BOARD_TOUCH_CAL_* lines it prints here to replace them. */
#define BOARD_TOUCH_RAW_LEFT    0
#define BOARD_TOUCH_RAW_RIGHT   4095
#define BOARD_TOUCH_RAW_TOP     4095
#define BOARD_TOUCH_RAW_BOTTOM  0
/* "touchcal" result on the EVK 4.3" panel (check corner error 12 px). */
#define BOARD_TOUCH_CAL_A       8169
#define BOARD_TOUCH_CAL_B       27
#define BOARD_TOUCH_CAL_C       -2239587
#define BOARD_TOUCH_CAL_D       -242
#define BOARD_TOUCH_CAL_E       -4768
#define BOARD_TOUCH_CAL_F       19287335

/* Optional 4x4 matrix keypad (see devices_lib/keypad/readme.md):
   rows on GPIO bank1 pins 0-3, columns on LRADC pads 4-7. */
#define BOARD_KEYPAD_ROWS       { PAL_LINE(GPIOB, 0U), PAL_LINE(GPIOB, 1U), \
                                  PAL_LINE(GPIOB, 2U), PAL_LINE(GPIOB, 3U) }
#define BOARD_KEYPAD_COLS       { 4U, 5U, 6U, 7U }
#define BOARD_KEYPAD_MAP        "123A456B789C*0#D"
#define BOARD_KEYPAD_THRESHOLD  0x8000U

/* ENC28J60 SPI ethernet on SSP0 (shares pads with SSP1, bank2 pins 0,2-6).
   CS is a GPIO (adjust to your wiring), IRQ = GPIO bank2 pin3 (ETHNINT). */
#define BOARD_ENC28J60              1
#define BOARD_ENC28J60_CS_BANK      1U
#define BOARD_ENC28J60_CS_PIN       20U
#define BOARD_ENC28J60_IRQ_BANK     2U
#define BOARD_ENC28J60_IRQ_PIN      3U
/* RESET line (adjust to your wiring; 0 = use SPI soft-reset only). */
#define BOARD_ENC28J60_RESET_BANK   1U
#define BOARD_ENC28J60_RESET_PIN    21U
#define BOARD_ENC28J60_SPI_CLK_HZ   6000000U

/*
 * The rest of the file is plain C and is hidden when board.h is preprocessed
 * into the linker script (the demo Makefile defines __IMX23_LDSCRIPT__).
 */
#if !defined(__IMX23_LDSCRIPT__)

/* SD slot (SSP0; also carries the ENC28J60 module). No user LEDs on these
   pads: GPIO_1_29 switches the slot's vddio-sd0 supply and GPIO_1_30 is the
   write-protect input (Linux imx23-evk.dts). Measured on the EVK: driven
   high the slot is powered (ENC28J60 link comes up); low or floating it is
   not, and the ENC28J60 then still answers on SPI, fed through its I/O
   pins, but its PHY is dead. Linux also ends up driving it high. */
#define BOARD_SD_POWER_PORT     GPIOB
#define BOARD_SD_POWER_PAD      29U     /* high = slot powered */
#define BOARD_SD_WP_PORT        GPIOB
#define BOARD_SD_WP_PAD         30U

/* LCD 3.3V enable and backlight control, active high. */
#define BOARD_LCD_POWER_PORT    GPIOB
#define BOARD_LCD_POWER_PAD     18U
#define BOARD_BACKLIGHT_PORT    GPIOB
#define BOARD_BACKLIGHT_PAD     28U

/* DUART (PL011) console: PWM0/PWM1 pads, function 2 (bank 1, pins 26/27). */
#define BOARD_DUART_RX_BANK     1U
#define BOARD_DUART_RX_PIN      26U
#define BOARD_DUART_TX_BANK     1U
#define BOARD_DUART_TX_PIN      27U
#define BOARD_DUART_FUNC        2U

#endif /* !__IMX23_LDSCRIPT__ */

#endif /* _BOARD_H_ */
