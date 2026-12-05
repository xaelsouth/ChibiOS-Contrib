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
 * @file    devices_lib/usb_net/usb_msc.c
 * @brief   USB Mass Storage Class (BOT + SCSI transparent) gadget code.
 *
 * @addtogroup USB_NET
 * @{
 */

#include "hal.h"
#include "usb_msc.h"

#include <string.h>

#if USB_RNDIS_USE_MSC

/*===========================================================================*/
/* Module local definitions.                                                 */
/*===========================================================================*/

#ifndef USB_MSC_DATA_BUF_SIZE
#define USB_MSC_DATA_BUF_SIZE   4096U   /* data staging buffer, bytes     */
#endif
#if USB_MSC_DATA_BUF_SIZE < USB_MSC_BLOCK_SIZE
#error "USB_MSC_DATA_BUF_SIZE must hold at least one logical block"
#endif
#ifndef USB_MSC_THREAD_PRIO
#define USB_MSC_THREAD_PRIO     (NORMALPRIO + 1)
#endif
#ifndef USB_MSC_THREAD_STACK
#define USB_MSC_THREAD_STACK    4096U
#endif

#define MSC_EP                  USB_RNDIS_MSC_EP

#define CBW_SIG                 0x43425355U   /* 'USBC' */
#define CSW_SIG                 0x53425355U   /* 'USBS' */

/* MSC class requests. */
#define MSC_REQ_GET_MAX_LUN     0xFEU
#define MSC_REQ_BOT_RESET       0xFFU

/* SCSI opcodes. */
#define SCSI_TEST_UNIT_READY    0x00U
#define SCSI_REQUEST_SENSE      0x03U
#define SCSI_INQUIRY            0x12U
#define SCSI_MODE_SENSE_6       0x1AU
#define SCSI_START_STOP_UNIT    0x1BU
#define SCSI_PREVENT_ALLOW      0x1EU
#define SCSI_READ_FORMAT_CAPS   0x23U
#define SCSI_READ_CAPACITY_10   0x25U
#define SCSI_READ_10            0x28U
#define SCSI_WRITE_10           0x2AU
#define SCSI_VERIFY_10          0x2FU
#define SCSI_SYNC_CACHE_10      0x35U
#define SCSI_UNMAP              0x42U
#define SCSI_READ_CAPACITY_16   0x9EU
#define SCSI_RC16_SA            0x10U   /* READ CAPACITY(16) service action */

/* INQUIRY EVPD pages we advertise so hosts issue UNMAP. */
#define VPD_SUPPORTED           0x00U
#define VPD_BLOCK_LIMITS        0xB0U
#define VPD_LBP                 0xB2U

/* Sense keys / ASC. */
#define SENSE_NO_SENSE          0x00U
#define SENSE_NOT_READY         0x02U
#define SENSE_MEDIUM_ERROR      0x03U
#define SENSE_ILLEGAL_REQUEST   0x05U
#define SENSE_DATA_PROTECT      0x07U

/* Worker thread events (bitmask). */
#define EV_CBW                  0x01U
#define EV_TX                   0x02U
#define EV_RX                   0x04U
#define EV_RESET                0x08U

typedef enum {
  MSC_ST_WAIT_CBW,
  MSC_ST_DATA_IN,
  MSC_ST_DATA_OUT,
  MSC_ST_CSW,
  MSC_ST_BOT_RECOVERY
} msc_state_t;

/*===========================================================================*/
/* Module local variables.                                                   */
/*===========================================================================*/

static usb_msc_t *msc;          /* single instance (one USB device)       */

static USBInEndpointState  msc_in_state;
static USBOutEndpointState msc_out_state;
static USBEndpointConfig msc_ep_cfg;

static semaphore_t        ev_sem;
static volatile uint32_t  ev_flags;
static volatile msc_state_t state;

static uint8_t cbw_rx[31U] USB_DMA_BUF, cbw[31U] USB_DMA_BUF, csw[13U] USB_DMA_BUF;
static uint8_t data_buf[USB_MSC_DATA_BUF_SIZE] USB_DMA_BUF;
static uint8_t max_lun_resp;

/* Current command context (owned by the worker thread). */
static const usb_msc_lun_t *cur_lun;
static uint32_t cur_lba;
static uint32_t cur_done_blocks;
static uint32_t cur_data_len;        /* dCBWDataTransferLength            */
static uint32_t cur_transferred;     /* bytes moved so far                */
static uint32_t in_remaining;        /* data-in bytes left                */
static uint32_t out_remaining;       /* data-out bytes left               */
static uint32_t out_armed;           /* data-out bytes armed on the EP    */
static uint32_t rx_len;              /* last OUT transfer size            */
static bool     in_is_read;          /* data-in comes from the LUN        */
static bool     out_is_trim;         /* data-out is an UNMAP list         */
static bool     out_discard;         /* discard remaining bytes on failure*/
static uint32_t unmap_pos;           /* parse offset in the UNMAP list    */
static uint32_t unmap_desc_bytes;    /* descriptor bytes from the header  */
static uint8_t  unmap_header[8U];
static uint8_t  unmap_desc[16U];
static uint32_t unmap_header_have;
static uint32_t unmap_desc_have;
static uint8_t  csw_status;
static uint8_t  sense_key[16U], sense_asc[16U], sense_ascq[16U];
static uint8_t  sense_lun;

/*===========================================================================*/
/* Module local functions.                                                   */
/*===========================================================================*/

static uint32_t get_be32(const uint8_t *p) {

  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t get_le32(const uint8_t *p) {

  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool cbw_is_valid(const uint8_t *p, size_t n) {
  uint8_t cdb_len;

  if (n != sizeof(cbw_rx)) return false;
  cdb_len = p[14] & 0x1FU;
  return get_le32(p) == CBW_SIG && (p[12] & 0x7FU) == 0U &&
         (p[13] & 0xF0U) == 0U && (p[14] & 0xE0U) == 0U &&
         cdb_len >= 1U && cdb_len <= 16U;
}

static uint16_t get_be16(const uint8_t *p) {

  return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void put_le32(uint8_t *p, uint32_t v) {

  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

static void put_be32(uint8_t *p, uint32_t v) {

  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}

static uint64_t get_be64(const uint8_t *p) {

  return ((uint64_t)get_be32(p) << 32) | (uint64_t)get_be32(p + 4);
}

static void put_be64(uint8_t *p, uint64_t v) {

  put_be32(p, (uint32_t)(v >> 32));
  put_be32(p + 4, (uint32_t)v);
}

static void set_sense(uint8_t key, uint8_t asc, uint8_t ascq) {

  sense_key[sense_lun] = key;
  sense_asc[sense_lun] = asc;
  sense_ascq[sense_lun] = ascq;
}

/* Queue the CSW on the bulk IN endpoint (worker thread context). */
static void send_csw(void) {

  put_le32(csw + 0, CSW_SIG);
  memcpy(csw + 4, cbw + 4, 4U);                        /* dCBWTag         */
  put_le32(csw + 8, cur_transferred <= cur_data_len ?
                    cur_data_len - cur_transferred : 0U); /* residue      */
  csw[12] = csw_status;
  state = MSC_ST_CSW;
  osalSysLock();
  usbStartTransmitI(msc->usbp, MSC_EP, csw, sizeof(csw));
  osalSysUnlock();
}

/* End a failed data-in phase before sending its failed CSW. If all data sent
   so far ended on a max-packet boundary, a ZLP is required to terminate it. */
static void data_in_fail(void) {

  in_remaining = 0U;
  if (cur_transferred == cur_data_len) {
    send_csw();
    return;
  }
  if ((cur_transferred % msc_ep_cfg.in_maxsize) == 0U) {
    state = MSC_ST_DATA_IN;
    osalSysLock();
    usbStartTransmitI(msc->usbp, MSC_EP, data_buf, 0U);
    osalSysUnlock();
  }
  else {
    send_csw();
  }
}

/* Start the next data-in chunk (worker thread context). */
static void data_in_kick(void) {
  uint32_t chunk = in_remaining > sizeof(data_buf) ? sizeof(data_buf) :
                   in_remaining;

  if (in_is_read) {
    uint32_t blocks;

    chunk -= chunk % USB_MSC_BLOCK_SIZE;
    blocks = chunk / USB_MSC_BLOCK_SIZE;
    if (cur_lun->read(cur_lun->ctx, cur_lba + cur_done_blocks, data_buf,
                      blocks) != 0) {
      set_sense(SENSE_MEDIUM_ERROR, 0x11U, 0x00U);     /* unrecovered read */
      csw_status = 1U;
      data_in_fail();
      return;
    }
    cur_done_blocks += blocks;
    cur_transferred += chunk;
  }
  in_remaining -= chunk;
  state = MSC_ST_DATA_IN;
  osalSysLock();
  usbStartTransmitI(msc->usbp, MSC_EP, data_buf, chunk);
  osalSysUnlock();
}

/* Arm the next data-out chunk (worker thread context). */
static void data_out_kick(void) {

  out_armed = out_remaining > sizeof(data_buf) ? sizeof(data_buf) :
              out_remaining;
  out_remaining -= out_armed;
  state = MSC_ST_DATA_OUT;
  osalSysLock();
  usbStartReceiveI(msc->usbp, MSC_EP, data_buf, out_armed);
  osalSysUnlock();
}

/* Fail a SCSI command without leaving the host's advertised BOT data phase
   unterminated. For OUT data, drain into the staging buffer and discard it. */
static void command_failed(uint8_t key, uint8_t asc, uint8_t ascq) {

  set_sense(key, asc, ascq);
  csw_status = 1U;
  if (cur_transferred >= cur_data_len) {
    send_csw();
  }
  else if ((cbw[12] & 0x80U) != 0U) {
    in_is_read = false;
    data_in_fail();
  }
  else {
    out_is_trim = false;
    out_discard = true;
    out_remaining = cur_data_len - cur_transferred;
    if (out_remaining > 0U) {
      data_out_kick();
    }
    else {
      send_csw();
    }
  }
}

/* Parse an UNMAP parameter list incrementally; USB transfers can split both
   the eight-byte header and any 16-byte block descriptor. */
static int unmap_parse(const uint8_t *buf, uint32_t len) {
  for (uint32_t i = 0U; i < len; i++) {
    if (unmap_header_have < sizeof(unmap_header)) {
      unmap_header[unmap_header_have++] = buf[i];
      if (unmap_header_have == sizeof(unmap_header)) {
        uint32_t data_len = get_be16(unmap_header);

        unmap_desc_bytes = get_be16(unmap_header + 2U);
        if (data_len < 6U || unmap_desc_bytes != data_len - 6U ||
            (unmap_desc_bytes % sizeof(unmap_desc)) != 0U) {
          return -1;
        }
      }
      continue;
    }

    if (unmap_pos - sizeof(unmap_header) >= unmap_desc_bytes) {
      continue;
    }
    unmap_desc[unmap_desc_have++] = buf[i];
    if (unmap_desc_have == sizeof(unmap_desc)) {
      uint64_t lba = get_be64(unmap_desc);
      uint32_t n = get_be32(unmap_desc + 8U);

      unmap_desc_have = 0U;
      unmap_pos += sizeof(unmap_desc);
      if (n != 0U && lba <= 0xFFFFFFFFU && cur_lun->trim != NULL &&
          cur_lun->trim(cur_lun->ctx, (uint32_t)lba, n) != 0) {
        return -2;
      }
      if (n != 0U && lba > 0xFFFFFFFFU) {
        return -1;
      }
    }
  }
  return 0;
}

/* Data-out chunk arrived (worker thread context). */
static void data_out_step(void) {

  if (rx_len > out_armed) {
    if (!out_discard) {
      set_sense(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      csw_status = 1U;
    }
    send_csw();
    return;
  }
  if (rx_len < out_armed) {
    if (!out_discard) {
      set_sense(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      csw_status = 1U;
    }
    out_remaining = 0U;
    send_csw();
    return;
  }
  if (!out_discard && out_is_trim) {
    int result = unmap_parse(data_buf, rx_len);

    if (result != 0) {
      if (result == -2) {
        set_sense(SENSE_MEDIUM_ERROR, 0x0CU, 0x00U);   /* trim error      */
      }
      else {
        set_sense(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      }
      csw_status = 1U;
      out_discard = true;
    }
    else {
      cur_transferred += rx_len;
    }
  }
  else if (!out_discard) {
    uint32_t blocks;

    if ((rx_len % USB_MSC_BLOCK_SIZE) != 0U) {
      set_sense(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      csw_status = 1U;
      out_discard = true;
    }
    else {
      blocks = rx_len / USB_MSC_BLOCK_SIZE;

      if (blocks > 0U &&
          cur_lun->write(cur_lun->ctx, cur_lba + cur_done_blocks, data_buf,
                         blocks) != 0) {
        set_sense(SENSE_MEDIUM_ERROR, 0x0CU, 0x00U);   /* write error     */
        csw_status = 1U;
        out_discard = true;
      }
      else {
        cur_done_blocks += blocks;
        cur_transferred += rx_len;
      }
    }
  }
  if (out_remaining > 0U) {
    data_out_kick();
  }
  else {
    if (out_is_trim && !out_discard &&
        (unmap_header_have != sizeof(unmap_header) ||
         unmap_desc_have != 0U ||
         unmap_pos - sizeof(unmap_header) != unmap_desc_bytes)) {
      set_sense(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      csw_status = 1U;
    }
    send_csw();
  }
}

/* Fill data_buf with a fixed command response and start the data-in phase. */
static void respond_in(const uint8_t *resp, uint32_t resp_len) {

  uint32_t n = cur_data_len < resp_len ? cur_data_len : resp_len;

  memcpy(data_buf, resp, n);
  cur_transferred = n;
  in_is_read = false;
  in_remaining = n;
  if (n == 0U) {
    send_csw();
  }
  else {
    data_in_kick();
  }
}

static void cmd_read_write(const uint8_t *cb, bool is_write) {
  uint32_t lba = get_be32(cb + 2);
  uint32_t n = get_be16(cb + 7);
  uint32_t want = n * USB_MSC_BLOCK_SIZE;
  uint32_t total;

  if ((cur_data_len % USB_MSC_BLOCK_SIZE) != 0U ||
      cur_data_len != want) {
    command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
    return;
  }
  if (!cur_lun->ready(cur_lun->ctx)) {
    command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);    /* medium not present */
    return;
  }
  total = cur_lun->blocks(cur_lun->ctx);
  if (n == 0U || lba > total || n > total - lba) {
    command_failed(SENSE_ILLEGAL_REQUEST, 0x21U, 0x00U); /* LBA out range */
    return;
  }
  if (is_write && cur_lun->write_protected(cur_lun->ctx)) {
    command_failed(SENSE_DATA_PROTECT, 0x27U, 0x00U); /* write protected  */
    return;
  }
  cur_lba = lba;
  cur_done_blocks = 0U;
  if (is_write) {
    out_remaining = want;
    if (out_remaining == 0U) {
      send_csw();
    }
    else {
      data_out_kick();
    }
  }
  else {
    in_is_read = true;
    in_remaining = want;
    if (in_remaining == 0U) {
      send_csw();
    }
    else {
      data_in_kick();
    }
  }
}

/* Parse the CBW and start the command (worker thread context). */
static void process_cbw(void) {
  uint32_t data_len = get_le32(cbw + 8);
  uint8_t lun = cbw[13] & 0x0FU;
  uint8_t cb_len = cbw[14] & 0x1FU;
  const uint8_t *cb = cbw + 15U;

  cur_data_len = data_len;
  cur_transferred = 0U;
  sense_lun = lun;
  out_is_trim = false;
  out_discard = false;
  unmap_pos = sizeof(unmap_header);
  unmap_header_have = 0U;
  unmap_desc_have = 0U;
  unmap_desc_bytes = 0U;
  csw_status = 0U;

  if (cb_len < 6U || cb_len > 16U || msc == NULL || lun >= msc->nluns) {
    command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
    return;
  }
  cur_lun = &msc->luns[lun];

  switch (cb[0]) {
  case SCSI_TEST_UNIT_READY:
    if (!cur_lun->ready(cur_lun->ctx)) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    send_csw();
    return;
  case SCSI_REQUEST_SENSE: {
    uint8_t resp[18U];
    uint8_t alloc = cb[4];

    memset(resp, 0, sizeof(resp));
    resp[0] = 0x70U;
    resp[2] = sense_key[sense_lun];
    resp[7] = 10U;
    resp[12] = sense_asc[sense_lun];
    resp[13] = sense_ascq[sense_lun];
    set_sense(SENSE_NO_SENSE, 0x00U, 0x00U);
    respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
    return;
  }
  case SCSI_INQUIRY: {
    uint8_t alloc = cb[4];

    if ((cb[1] & 0x01U) != 0U) {        /* EVPD: vital product data       */
      uint8_t page = cb[2];

      if (page == VPD_SUPPORTED) {
        static const uint8_t resp[] = { 0x00U, VPD_SUPPORTED,
                                        0x00U, 0x02U,
                                        VPD_BLOCK_LIMITS, VPD_LBP };
        respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
        return;
      }
      if (page == VPD_BLOCK_LIMITS) {
        uint8_t resp[64U];

        memset(resp, 0, sizeof(resp));
        resp[1] = VPD_BLOCK_LIMITS;
        resp[3] = 0x3CU;                /* page length                    */
        put_be32(resp + 8, 0x0000FFFFU);   /* max READ/WRITE(10) blocks */
        put_be32(resp + 12, USB_MSC_DATA_BUF_SIZE / USB_MSC_BLOCK_SIZE);
                                                    /* optimal blocks      */
        put_be32(resp + 20, 0xFFFFFFFFU);   /* max unmap LBA count       */
        put_be32(resp + 24, 0x0000FFFFU);   /* max unmap descriptor count*/
        put_be32(resp + 28, 8U);            /* optimal unmap granularity */
        resp[32] = 0x80U;               /* UGAVALID                       */
        respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
        return;
      }
      if (page == VPD_LBP) {
        uint8_t resp[20U];

        memset(resp, 0, sizeof(resp));
        resp[1] = VPD_LBP;
        resp[3] = 0x10U;                /* page length                    */
        resp[5] = 0x80U;                /* LBPU: UNMAP is supported        */
        respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
        return;
      }
      command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      return;
    }
    {
      uint8_t resp[36U];

      memset(resp, 0, sizeof(resp));
      resp[0] = 0x00U;                  /* direct access block device     */
      resp[1] = 0x80U;                  /* removable                      */
      resp[2] = 0x05U;                  /* SPC-3 (SBC-3 UNMAP support)    */
      resp[3] = 0x02U;                  /* response format                */
      resp[4] = 31U;                    /* additional length              */
      memcpy(resp + 8,  "ChibiOS ", 8U);
      memcpy(resp + 16, "USB Mass Storage", 16U);
      memcpy(resp + 32, "1.00", 4U);
      respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
      return;
    }
  }
  case SCSI_MODE_SENSE_6: {
    uint8_t resp[4U];
    uint8_t alloc = cb[4];

    resp[0] = 0x03U;
    resp[1] = 0x00U;
    resp[2] = cur_lun->write_protected(cur_lun->ctx) ? 0x80U : 0x00U;
    resp[3] = 0x00U;
    respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
    return;
  }
  case SCSI_READ_FORMAT_CAPS: {
    uint8_t resp[12U];
    uint32_t blocks = cur_lun->ready(cur_lun->ctx) ?
                      cur_lun->blocks(cur_lun->ctx) : 0U;

    memset(resp, 0, sizeof(resp));
    resp[3] = 8U;
    put_be32(resp + 4, blocks);
    resp[8] = 0x02U;                    /* formatted media                */
    resp[9] = 0x00U;
    resp[10] = (uint8_t)(USB_MSC_BLOCK_SIZE >> 8);
    resp[11] = (uint8_t)USB_MSC_BLOCK_SIZE;
    respond_in(resp, sizeof(resp));
    return;
  }
  case SCSI_READ_CAPACITY_10: {
    uint8_t resp[8U];
    uint32_t blocks;

    if (!cur_lun->ready(cur_lun->ctx)) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    blocks = cur_lun->blocks(cur_lun->ctx);
    if (blocks == 0U) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    put_be32(resp + 0, blocks - 1U);    /* last LBA                       */
    put_be32(resp + 4, USB_MSC_BLOCK_SIZE);
    respond_in(resp, sizeof(resp));
    return;
  }
  case SCSI_READ_10:
    cmd_read_write(cb, false);
    return;
  case SCSI_WRITE_10:
    cmd_read_write(cb, true);
    return;
  case SCSI_READ_CAPACITY_16: {
    uint8_t resp[32U];
    uint32_t blocks;

    if ((cb[1] & 0x1FU) != SCSI_RC16_SA || cb_len < 16U) {
      command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      return;
    }
    if (!cur_lun->ready(cur_lun->ctx)) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    blocks = cur_lun->blocks(cur_lun->ctx);
    if (blocks == 0U) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    memset(resp, 0, sizeof(resp));
    put_be64(resp + 0, blocks - 1U);    /* returned LBA                   */
    put_be32(resp + 8, USB_MSC_BLOCK_SIZE);
    resp[14] = 0x80U;                   /* LBPME: thin provisioning       */
    {
      uint32_t alloc = get_be32(cb + 10U);
      respond_in(resp, alloc < sizeof(resp) ? alloc : sizeof(resp));
    }
    return;
  }
  case SCSI_UNMAP: {
    uint32_t plen = get_be16(cb + 7);

    if (cb_len < 10U) {
      command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      return;
    }
    if (!cur_lun->ready(cur_lun->ctx)) {
      command_failed(SENSE_NOT_READY, 0x3AU, 0x00U);
      return;
    }
    if (cur_lun->write_protected(cur_lun->ctx)) {
      command_failed(SENSE_DATA_PROTECT, 0x27U, 0x00U);
      return;
    }
    if (cur_data_len != plen) {
      command_failed(SENSE_ILLEGAL_REQUEST, 0x24U, 0x00U);
      return;
    }
    out_is_trim = true;
    out_remaining = plen;
    if (out_remaining == 0U) {
      send_csw();
    }
    else {
      data_out_kick();
    }
    return;
  }
  case SCSI_VERIFY_10:
    command_failed(SENSE_ILLEGAL_REQUEST, 0x20U, 0x00U);
    return;
  case SCSI_SYNC_CACHE_10:
    if (cur_lun->sync != NULL && cur_lun->sync(cur_lun->ctx) != 0) {
      command_failed(SENSE_MEDIUM_ERROR, 0x0CU, 0x00U);
      return;
    }
    send_csw();
    return;
  case SCSI_START_STOP_UNIT:
  case SCSI_PREVENT_ALLOW:
    send_csw();
    return;
  default:
    command_failed(SENSE_ILLEGAL_REQUEST, 0x20U, 0x00U);
    return;
  }
}

/*===========================================================================*/
/* Endpoint callbacks (ISR context).                                         */
/*===========================================================================*/

static void msc_in_cb(USBDriver *usbp, usbep_t ep) {

  (void)usbp; (void)ep;
  osalSysLockFromISR();
  ev_flags |= EV_TX;
  chSemSignalI(&ev_sem);
  osalSysUnlockFromISR();
}

static void msc_out_cb(USBDriver *usbp, usbep_t ep) {
  size_t n = usbGetReceiveTransactionSizeX(usbp, ep);

  osalSysLockFromISR();
  if (state == MSC_ST_WAIT_CBW) {
    if (cbw_is_valid(cbw_rx, n)) {
      memcpy(cbw, cbw_rx, sizeof(cbw));
      ev_flags |= EV_CBW;
    }
    else {
      /* BOT requires reset recovery after an invalid CBW. */
      state = MSC_ST_BOT_RECOVERY;
      (void)usbStallReceiveI(usbp, ep);
      (void)usbStallTransmitI(usbp, ep);
    }
  }
  else if (state == MSC_ST_DATA_OUT) {
    rx_len = (uint32_t)n;
    ev_flags |= EV_RX;
  }
  chSemSignalI(&ev_sem);
  osalSysUnlockFromISR();
}

static USBEndpointConfig msc_ep_cfg = {
  .ep_mode      = USB_EP_MODE_TYPE_BULK,
  .setup_cb     = NULL,
  .in_cb        = msc_in_cb,
  .out_cb       = msc_out_cb,
  .in_maxsize   = 512U,
  .out_maxsize  = 512U,
  .in_state     = &msc_in_state,
  .out_state    = &msc_out_state,
  .ep_buffers   = 1U,
  .setup_buf    = NULL
};

/*===========================================================================*/
/* Worker thread.                                                            */
/*===========================================================================*/

static THD_WORKING_AREA(wa_msc_thread, USB_MSC_THREAD_STACK);

static void process_transfer_event(uint32_t f, msc_state_t st) {

  switch (st) {
  case MSC_ST_WAIT_CBW:
    if ((f & EV_CBW) != 0U) {
      process_cbw();
    }
    break;
  case MSC_ST_DATA_IN:
    if ((f & EV_TX) != 0U) {
      if (in_remaining > 0U) {
        data_in_kick();
      }
      else {
        send_csw();
      }
    }
    break;
  case MSC_ST_DATA_OUT:
    if ((f & EV_RX) != 0U) {
      data_out_step();
    }
    break;
  case MSC_ST_CSW:
    if ((f & EV_TX) != 0U) {
      osalSysLock();
      state = MSC_ST_WAIT_CBW;
      usbStartReceiveI(msc->usbp, MSC_EP, cbw_rx, sizeof(cbw_rx));
      osalSysUnlock();
    }
    break;
  case MSC_ST_BOT_RECOVERY:
    break;
  }
}

static void process_reset_event(bool configured) {

  osalSysLock();
  state = MSC_ST_WAIT_CBW;
  osalSysUnlock();
  if (configured) {
    osalSysLock();
    usbStartReceiveI(msc->usbp, MSC_EP, cbw_rx, sizeof(cbw_rx));
    osalSysUnlock();
  }
}

static THD_FUNCTION(msc_thread, arg) {
  usb_msc_t *mp = (usb_msc_t *)arg;

  chRegSetThreadName("usb_msc");
  (void)mp;
  for (;;) {
    uint32_t f;
    msc_state_t st;
    bool configured;

    chSemWait(&ev_sem);
    osalSysLock();
    f = ev_flags;
    ev_flags = 0U;
    st = state;
    configured = msc != NULL && msc->configured;
    osalSysUnlock();

    if ((f & EV_RESET) != 0U) {
      process_reset_event(configured);
      continue;
    }
    if (!configured) {
      continue;
    }
    process_transfer_event(f, st);
  }
}

/*===========================================================================*/
/* Module exported functions.                                                */
/*===========================================================================*/

void usb_msc_init(usb_msc_t *mp, const usb_msc_lun_t *luns, uint32_t nluns) {

  memset(mp, 0, sizeof(*mp));
  memset(sense_key, 0, sizeof(sense_key));
  memset(sense_asc, 0, sizeof(sense_asc));
  memset(sense_ascq, 0, sizeof(sense_ascq));
  mp->luns  = luns;
  mp->nluns = nluns;
}

void usb_msc_attach(usb_msc_t *mp) {

  msc = mp;
}

bool usb_msc_start(USBDriver *usbp) {

  if (msc == NULL) {
    return false;
  }
  msc->usbp = usbp;
  chSemObjectInit(&ev_sem, 0);
  ev_flags = 0U;
  state = MSC_ST_WAIT_CBW;
  chThdCreateStatic(wa_msc_thread, sizeof(wa_msc_thread), USB_MSC_THREAD_PRIO,
                    msc_thread, msc);
  return true;
}

const USBEndpointConfig *usb_msc_ep_config(void) {

  return &msc_ep_cfg;
}

void usb_msc_event(USBDriver *usbp, usbevent_t event) {

  /* Called from the composite event callback with the system lock held. */
  switch (event) {
  case USB_EVENT_CONFIGURED:
    usbInitEndpointI(usbp, MSC_EP, &msc_ep_cfg);
    if (msc != NULL) {
      msc->usbp = usbp;
      msc->configured = true;
    }
    state = MSC_ST_WAIT_CBW;
    ev_flags = 0U;
    usbStartReceiveI(usbp, MSC_EP, cbw_rx, sizeof(cbw_rx));
    break;
  case USB_EVENT_UNCONFIGURED:
  case USB_EVENT_RESET:
    if (msc != NULL) {
      msc->configured = false;
    }
    state = MSC_ST_WAIT_CBW;
    ev_flags |= EV_RESET;
    chSemSignalI(&ev_sem);
    break;
  default:
    break;
  }
}

bool usb_msc_requests_hook(USBDriver *usbp) {
  uint8_t  bm  = usbp->setup[0];
  uint8_t  req = usbp->setup[1];
  uint16_t len = (uint16_t)(usbp->setup[6] | ((uint16_t)usbp->setup[7] << 8));

  if ((bm & USB_RTYPE_TYPE_MASK) != USB_RTYPE_TYPE_CLASS) {
    return false;
  }
  if ((bm & USB_RTYPE_RECIPIENT_MASK) != USB_RTYPE_RECIPIENT_INTERFACE ||
      usbp->setup[4] != USB_RNDIS_MSC_IFACE) {
    return false;
  }
  switch (req) {
  case MSC_REQ_GET_MAX_LUN:
    if (bm != 0xA1U || len != 1U) return false;
    max_lun_resp = msc != NULL && msc->nluns > 0U ?
                   (uint8_t)((msc->nluns - 1U) > 15U ? 15U :
                             (msc->nluns - 1U)) : 0U;
    usbSetupTransfer(usbp, &max_lun_resp, 1U, NULL);
    return true;
  case MSC_REQ_BOT_RESET:
    if (bm != 0x21U || len != 0U || usbp->setup[2] != 0U ||
        usbp->setup[3] != 0U) return false;
    osalSysLockFromISR();
    ev_flags |= EV_RESET;
    chSemSignalI(&ev_sem);
    osalSysUnlockFromISR();
    return true;
  default:
    return false;
  }
}

/** @} */

#else /* USB_RNDIS_USE_MSC */

void usb_msc_init(usb_msc_t *mp, const usb_msc_lun_t *luns, uint32_t nluns) {

  memset(mp, 0, sizeof(*mp));
  mp->luns = luns;
  mp->nluns = nluns;
}

void usb_msc_attach(usb_msc_t *mp) {

  (void)mp;
}

bool usb_msc_start(USBDriver *usbp) {

  (void)usbp;
  return false;
}

const USBEndpointConfig *usb_msc_ep_config(void) {

  return NULL;
}

void usb_msc_event(USBDriver *usbp, usbevent_t event) {

  (void)usbp;
  (void)event;
}

bool usb_msc_requests_hook(USBDriver *usbp) {

  (void)usbp;
  return false;
}

#endif /* USB_RNDIS_USE_MSC */
