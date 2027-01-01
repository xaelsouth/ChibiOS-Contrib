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
 * @file    ARM/devices/IMX23/imx23_mmu.c
 * @brief   i.MX23 MMU setup and cache activation (ARM926EJ-S, ARMv5).
 *
 * @details Builds an identity-mapped page table:
 *          - OCRAM/vectors (first 1MB at 0x00000000): strongly ordered,
 *          - SDRAM (IMX23_RAM_ORIGIN, IMX23_RAM_SIZE): write-back cachable,
 *            except the 1MB block holding the .dma section, which gets a
 *            second-level table so the .dma range itself is non-cacheable,
 *          - on-chip peripherals (0x80000000..0x803FFFFF): device,
 *          - everything else: unmapped (guard - any access faults).
 *
 *          DMA-shared buffers live in the .dma linker section, so mapping
 *          that range non-cacheable keeps DMA coherent without cache
 *          maintenance at the driver call sites.
 *
 *          A strong Abort_Handler reports data faults on the debug UART when
 *          available and requests a chip reset.
 *
 * @note    Runs from __early_init(), before .bss is cleared: no initialized
 *          globals may be used here.
 *
 * @addtogroup ARM_SPECIFIC
 * @{
 */

#include <stdbool.h>
#include <stdint.h>

#include "board.h"
#include "imx23_mem.h"

#if !defined(IMX23_MMU_ENABLE) || defined(__DOXYGEN__)
#define IMX23_MMU_ENABLE        1
#endif

#if IMX23_MMU_ENABLE

/* Linker-script symbols bounding the .dma section. */
extern uint32_t __dma_start__[];
extern uint32_t __dma_end__[];

/* ARMv5 L1 section descriptor bits: type=0b10010 (section, bit 4 is part
   of the type on ARMv5 -- Linux ORs PMD_BIT4 into every arm926 section
   entry), AP[11:10]=11 (full), domain 0, C/B cache bits. */
#define L1_SECTION_WB           0xC1EU   /* cacheable, write-back       */
#define L1_SECTION_DEV          0xC16U   /* device (bufferable)         */
#define L1_SECTION_SO           0xC12U   /* strongly ordered            */
#define L1_COARSE               0x01U    /* points to a L2 table        */

/* ARMv5 L2 small-page descriptor bits: AP[5:4]=11, type=10 (small page). */
#define L2_PAGE_WB              0x3EU
#define L2_PAGE_NC              0x32U    /* non-cacheable               */

/* Page tables live in .dma (non-cacheable once the MMU is on, which is
   exactly what the MMU hardware wants for them). TTBR needs 16KB
   alignment, the L2 table 1KB. */
static uint32_t imx23_l1[4096U] __attribute__((section(".dma"),
                                               aligned(16384)));
static uint32_t imx23_l2_dma[256U] __attribute__((section(".dma"),
                                                  aligned(1024)));

/**
 * @brief   Build the page table and enable MMU + I/D caches.
 * @note    Identity mapping; caches are off when this runs, so no cache
 *          maintenance is needed before enabling the MMU.
 */
void imx23_mmu_init(void) {
  uint32_t dma_start = (uint32_t)__dma_start__;
  uint32_t dma_end   = (uint32_t)__dma_end__;
  uint32_t dma_block = dma_start >> 20;      /* 1MB L1 index of .dma   */
  uint32_t ram_first = IMX23_RAM_ORIGIN >> 20;
  uint32_t ram_last  = (IMX23_RAM_ORIGIN + IMX23_RAM_SIZE) >> 20;
  uint32_t i, addr;

  /* Everything unmapped (guard) by default. */
  for (i = 0U; i < 4096U; i++) {
    imx23_l1[i] = 0U;
  }

  /* OCRAM + exception vectors, first 1MB: strongly ordered. */
  imx23_l1[0x000U] = 0x00000000U | L1_SECTION_SO;

  /* SDRAM: write-back cachable 1MB sections, except the .dma block. */
  for (i = ram_first; i < ram_last; i++) {
    if (i == dma_block) {
      imx23_l1[i] = ((uint32_t)imx23_l2_dma & 0xFFFFFC00U) | L1_COARSE;
    }
    else {
      imx23_l1[i] = (i << 20) | L1_SECTION_WB;
    }
  }

  /* The linker ensures .dma fits within this one 1MB block. */
  for (i = 0U; i < 256U; i++) {
    imx23_l2_dma[i] = ((dma_block << 20) | (i << 12)) | L2_PAGE_WB;
  }
  for (addr = dma_start & ~0xFFFU; addr < dma_end; addr += 0x1000U) {
    imx23_l2_dma[(addr >> 12) & 0xFFU] = addr | L2_PAGE_NC;
  }

  /* On-chip peripherals 0x80000000..0x803FFFFF: device. */
  for (i = 0x800U; i < 0x804U; i++) {
    imx23_l1[i] = (i << 20) | L1_SECTION_DEV;
  }

  /* Invalidate caches and TLB, program TTBR/DACR, enable MMU, then caches. */
  __asm__ volatile ("mcr p15, 0, %0, c7, c7, 0"  : : "r" (0U) : "memory");
  __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r" (0U) : "memory");
  __asm__ volatile ("mcr p15, 0, %0, c8, c7, 0"  : : "r" (0U) : "memory");
  __asm__ volatile ("mcr p15, 0, %0, c2, c0, 0"  : : "r" ((uint32_t)imx23_l1)
                    : "memory");
  __asm__ volatile ("mcr p15, 0, %0, c3, c0, 0"  : : "r" (0x3U) : "memory");
  {
    uint32_t c1;

    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r" (c1));
    c1 |= 1U;                                   /* MMU on                 */
    __asm__ volatile ("mcr p15, 0, %0, c1, c0, 0" : : "r" (c1) : "memory");
    __asm__ volatile ("mrc p15, 0, %0, c1, c0, 0" : "=r" (c1));  /* sync */
    c1 |= (1U << 2) | (1U << 12);               /* D-cache + I-cache on   */
    __asm__ volatile ("mcr p15, 0, %0, c1, c0, 0" : : "r" (c1) : "memory");
  }
}

#endif /* IMX23_MMU_ENABLE */

static bool abort_uart_putc(char c) {
  volatile uint32_t *fr = (volatile uint32_t *)0x80070018U;
  unsigned i;

  for (i = 0U; i < 1000000U; i++) {
    if ((*fr & (1U << 5)) == 0U) {
      *(volatile uint32_t *)0x80070000U = (uint32_t)c;
      return true;
    }
  }
  return false;
}

static bool abort_uart_text(const char *text) {
  while (*text != '\0') {
    if (!abort_uart_putc(*text++)) {
      return false;
    }
  }
  return true;
}

static bool abort_uart_hex(uint32_t value) {
  static const char digits[] = "0123456789ABCDEF";
  unsigned shift = 32U;

  do {
    shift -= 4U;
    if (!abort_uart_putc(digits[(value >> shift) & 15U])) {
      return false;
    }
  } while (shift != 0U);
  return true;
}

/**
 * @brief   Data abort hook (called from Abort_Handler in abort mode).
 * @details Reports the fault on the debug UART if it is available, then
 *          requests the same full-chip reset as the demo's reboot command.
 */
void imx23_data_abort_hook(uint32_t far, uint32_t fsr, uint32_t pc) {

  unsigned i;

  if (abort_uart_text("\r\nData abort FAR=") && abort_uart_hex(far) &&
      abort_uart_text(" FSR=") && abort_uart_hex(fsr) &&
      abort_uart_text(" PC=") && abort_uart_hex(pc)) {
    (void)abort_uart_text("\r\n");
  }
  for (i = 0U; i < 1000000U; i++) {
    if ((*(volatile uint32_t *)0x80070018U & (1U << 3)) == 0U) {
      break;
    }
  }
  *(volatile uint32_t *)0x80040120U = 2U;
  for (;;) { }
}

/** @} */
