/*
    ChibiOS - Copyright (C) 2006-2026 Giovanni Di Sirio.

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
 * @file    ARM/devices/IMX23/imx23_mmu.S
 * @brief   i.MX23 data abort handler (guard-page fault recovery).
 *
 * @details vectors.S declares Abort_Handler weak; this strong override
 *          captures FAR/FSR and the faulting PC and calls
 *          imx23_data_abort_hook(), which reports them and resets the chip.
 *
 * @addtogroup ARM_SPECIFIC
 * @{
 */

#if !defined(__DOXYGEN__)

#ifndef IMX23_MMU_ENABLE
#define IMX23_MMU_ENABLE        1
#endif

#if IMX23_MMU_ENABLE

                .section .text, "ax"
                .code   32
                .balign 4
                .global Abort_Handler
                .type   Abort_Handler, %function
Abort_Handler:
                sub     lr, lr, #8              @ data abort return address
                mrc     p15, 0, r0, c6, c0, 0   @ FAR
                mrc     p15, 0, r1, c5, c0, 0   @ FSR
                mov     r2, lr                  @ faulting PC
                push    {r4, lr}
                bl      imx23_data_abort_hook
                pop     {r4, lr}
                b       .                       @ hook resets; never returns

#endif /* IMX23_MMU_ENABLE */

#endif

/** @} */
