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
 * @file    devices_lib/usb_net/usb_msc.h
 * @brief   USB Mass Storage Class (Bulk-Only Transport + SCSI) gadget.
 *
 * @details Implements a USB MSC device with up to 16 LUNs on a single bulk
 *          IN/OUT endpoint pair (USB_RNDIS_MSC_EP, normally the endpoint
 *          freed by dropping the CDC serial notification endpoint). It is
 *          meant to be combined with usb_rndis.c into one composite gadget:
 *          build with USB_RNDIS_USE_MSC=1, register the LUNs with
 *          usb_msc_init()/usb_msc_attach() before usb_rndis_start().
 *
 *          Each LUN is described by a usb_msc_lun_t with 512-byte logical
 *          blocks; media access runs on a dedicated worker thread so slow
 *          backing stores (e.g. NAND) never stall the USB ISR.
 *
 * @addtogroup USB_NET
 * @{
 */

#ifndef USB_MSC_H
#define USB_MSC_H

#include "hal.h"
#include "hal_usb.h"
#include "usb_rndis.h"

/*===========================================================================*/
/* Module constants.                                                         */
/*===========================================================================*/

/* Logical block size exposed to the host, always 512 bytes. */
#define USB_MSC_BLOCK_SIZE      512U

/*===========================================================================*/
/* Module data structures and types.                                         */
/*===========================================================================*/

/**
 * @brief   Mass storage LUN operations.
 * @details All callbacks return 0 on success, -1 on error. Blocks are
 *          512-byte logical blocks (USB_MSC_BLOCK_SIZE).
 */
typedef struct {
  bool     (*ready)(void *ctx);            /* media present                */
  bool     (*write_protected)(void *ctx);  /* writes must fail             */
  uint32_t (*blocks)(void *ctx);           /* total 512-byte blocks        */
  int      (*read)(void *ctx, uint32_t lba, uint8_t *buf, uint32_t nblocks);
  int      (*write)(void *ctx, uint32_t lba, const uint8_t *buf,
                    uint32_t nblocks);
  int      (*sync)(void *ctx);             /* flush caches                 */
  /* Deallocate blocks (SCSI UNMAP); may be NULL for media where trimming
     is meaningless - UNMAP then succeeds as a no-op. */
  int      (*trim)(void *ctx, uint32_t lba, uint32_t nblocks);
  void     *ctx;
} usb_msc_lun_t;

typedef struct {
  USBDriver           *usbp;
  const usb_msc_lun_t *luns;
  uint32_t             nluns;
  bool                 configured;   /* SET_CONFIGURATION done             */
} usb_msc_t;

/*===========================================================================*/
/* External declarations.                                                    */
/*===========================================================================*/

#ifdef __cplusplus
extern "C" {
#endif
  void usb_msc_init(usb_msc_t *mp, const usb_msc_lun_t *luns, uint32_t nluns);
  /* Register the single instance used by the composite gadget. */
  void usb_msc_attach(usb_msc_t *mp);
  /* Create the worker thread; call before usb_rndis_start(). */
  bool usb_msc_start(USBDriver *usbp);
  /* Endpoint config for USB_RNDIS_MSC_EP (used by the composite event cb). */
  const USBEndpointConfig *usb_msc_ep_config(void);
  /* Composite event hook; must be called with the system lock held. */
  void usb_msc_event(USBDriver *usbp, usbevent_t event);
  /* Class request hook for the MSC interface; ISR context. */
  bool usb_msc_requests_hook(USBDriver *usbp);
#ifdef __cplusplus
}
#endif

#endif /* USB_MSC_H */

/** @} */
