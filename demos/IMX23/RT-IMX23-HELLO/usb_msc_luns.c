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

#include "hal.h"
#include "board.h"

#if USB_RNDIS_USE_MSC && defined(BOARD_IMX23_EVK) && \
    defined(BOARD_ENC28J60) && IMX23_HELLO_SHELL_ONLY && defined(NAND_DHARA)

#include <string.h>

#include "usb_msc.h"
#include "ramdisk.h"
#include "ramfs.h"
#if defined(NAND_DHARA)
#include "nand_dhara.h"
#include "dhara_bindings.h"
#endif

extern RamDisk ramfs_disk;
static bool msc_owned;

bool usb_msc_luns_owned(void) {
  return msc_owned;
}

/*===========================================================================*/
/* LUN 0: RAMdisk (512-byte blocks, direct BaseBlockDevice passthrough).     */
/*===========================================================================*/

static bool ram_lun_ready(void *ctx) {
  bool ready;

  chMtxLock(nand_dhara_mutex());
  ready = msc_owned && blkGetDriverState((RamDisk *)ctx) == BLK_READY;
  chMtxUnlock(nand_dhara_mutex());
  return ready;
}

static bool ram_lun_wp(void *ctx) {

  return blkIsWriteProtected((RamDisk *)ctx);
}

static uint32_t ram_lun_blocks(void *ctx) {

  return ((RamDisk *)ctx)->blk_num;
}

static int ram_lun_read(void *ctx, uint32_t lba, uint8_t *buf, uint32_t n) {
  int rc;

  chMtxLock(nand_dhara_mutex());
  rc = msc_owned && !blkRead((RamDisk *)ctx, lba, buf, n) ? 0 : -1;
  chMtxUnlock(nand_dhara_mutex());
  return rc;
}

static int ram_lun_write(void *ctx, uint32_t lba, const uint8_t *buf,
                         uint32_t n) {
  int rc;

  chMtxLock(nand_dhara_mutex());
  rc = msc_owned && !blkWrite((RamDisk *)ctx, lba, buf, n) ? 0 : -1;
  chMtxUnlock(nand_dhara_mutex());
  return rc;
}

static int ram_lun_sync(void *ctx) {
  int rc;

  chMtxLock(nand_dhara_mutex());
  rc = msc_owned && !blkSync((RamDisk *)ctx) ? 0 : -1;
  chMtxUnlock(nand_dhara_mutex());
  return rc;
}

/*===========================================================================*/
/* LUN 1: NAND via dhara.                                                    */
/*                                                                           */
/* dhara sectors are 4 KiB; the LUN exposes 512-byte logical blocks with a   */
/* one-sector read-modify-write cache. All dhara access is serialized with   */
/* the FatFs shell commands through nand_dhara_mutex().                      */
/*===========================================================================*/

#if defined(NAND_DHARA)
#define NAND_LBS_PER_SECTOR     (NAND_DHARA_SECTOR_SIZE / USB_MSC_BLOCK_SIZE)

static uint8_t nand_cache[NAND_DHARA_SECTOR_SIZE];
static uint32_t nand_cache_sector;
static bool nand_cache_valid;

static bool nand_lun_ready(void *ctx) {
  bool ready;

  (void)ctx;
  chMtxLock(nand_dhara_mutex());
  ready = msc_owned && nand_dhara_ready();
  chMtxUnlock(nand_dhara_mutex());
  return ready;
}

static bool nand_lun_wp(void *ctx) {

  (void)ctx;
  return false;
}

static uint32_t nand_lun_blocks(void *ctx) {

  (void)ctx;
  return NAND_DHARA_SECTOR_COUNT * NAND_LBS_PER_SECTOR;
}

static int nand_lun_read(void *ctx, uint32_t lba, uint8_t *buf, uint32_t n) {
  dhara_bindings_t *b = nand_dhara_binding();
  mutex_t *m = nand_dhara_mutex();
  int rc = 0;

  (void)ctx;
  chMtxLock(m);
  if (!msc_owned || !nand_dhara_ready() || lba >= nand_lun_blocks(ctx) ||
      n == 0U || n > nand_lun_blocks(ctx) - lba) {
    chMtxUnlock(m);
    return -1;
  }
  nand_cache_valid = false;
  for (uint32_t i = 0U; i < n && rc == 0; i++) {
    uint32_t sec = (lba + i) / NAND_LBS_PER_SECTOR;
    uint32_t off = ((lba + i) % NAND_LBS_PER_SECTOR) * USB_MSC_BLOCK_SIZE;
    if (!nand_cache_valid || nand_cache_sector != sec) {
      if (dhara_bindings_read(b, sec, nand_cache, 1U) != 0) {
        rc = -1;
      }
      else {
        nand_cache_sector = sec;
        nand_cache_valid = true;
      }
    }
    if (rc == 0) {
      memcpy(buf + i * USB_MSC_BLOCK_SIZE, nand_cache + off,
             USB_MSC_BLOCK_SIZE);
    }
  }
  chMtxUnlock(m);
  return rc;
}

static int nand_lun_write(void *ctx, uint32_t lba, const uint8_t *buf,
                          uint32_t n) {
  dhara_bindings_t *b = nand_dhara_binding();
  mutex_t *m = nand_dhara_mutex();
  int rc = 0;
  uint32_t i = 0U;

  (void)ctx;
  chMtxLock(m);
  if (!msc_owned || !nand_dhara_ready() || lba >= nand_lun_blocks(ctx) ||
      n == 0U || n > nand_lun_blocks(ctx) - lba) {
    chMtxUnlock(m);
    return -1;
  }
  nand_cache_valid = false;
  while (i < n && rc == 0) {
    uint32_t sec = (lba + i) / NAND_LBS_PER_SECTOR;
    uint32_t off = (lba + i) % NAND_LBS_PER_SECTOR;
    uint32_t span = NAND_LBS_PER_SECTOR - off;      /* blocks to sector end */
    if (span > n - i) {
      span = n - i;
    }
    if (off == 0U && span == NAND_LBS_PER_SECTOR) {
      /* Full sector: write directly, no cache round-trip. */
      rc = dhara_bindings_write(b, sec, buf + i * USB_MSC_BLOCK_SIZE, 1U);
      nand_cache_valid = false;
    }
    else {
      if (!nand_cache_valid || nand_cache_sector != sec) {
        if (dhara_bindings_read(b, sec, nand_cache, 1U) != 0) {
          rc = -1;
        }
        else {
          nand_cache_sector = sec;
          nand_cache_valid = true;
        }
      }
      if (rc == 0) {
        memcpy(nand_cache + off * USB_MSC_BLOCK_SIZE,
               buf + i * USB_MSC_BLOCK_SIZE, span * USB_MSC_BLOCK_SIZE);
        rc = dhara_bindings_write(b, sec, nand_cache, 1U);
        if (rc != 0) {
          nand_cache_valid = false;
        }
      }
    }
    i += span;
  }
  chMtxUnlock(m);
  return rc;
}

static int nand_lun_sync(void *ctx) {
  mutex_t *m = nand_dhara_mutex();
  int rc;

  (void)ctx;
  chMtxLock(m);
  rc = msc_owned && nand_dhara_ready() ?
       dhara_bindings_sync(nand_dhara_binding()) : -1;
  chMtxUnlock(m);
  return rc;
}

/* UNMAP hook: forward host-side deallocation to dhara so GC can reuse the
   blocks. Only dhara sectors fully covered by the unmapped range are
   trimmed; partial edge sectors are left alone so live data sharing a
   4 KiB NAND sector is never discarded. */
static int nand_lun_trim(void *ctx, uint32_t lba, uint32_t n) {
  dhara_bindings_t *b = nand_dhara_binding();
  mutex_t *m = nand_dhara_mutex();
  uint32_t first, last_excl;
  int rc = 0;

  (void)ctx;
  if (n == 0U) {
    return 0;
  }
  if (lba >= nand_lun_blocks(ctx) || n > nand_lun_blocks(ctx) - lba) {
    return -1;
  }
  first = lba / NAND_LBS_PER_SECTOR +
          ((lba % NAND_LBS_PER_SECTOR) != 0U);
  last_excl = (lba + n) / NAND_LBS_PER_SECTOR;
  chMtxLock(m);
  if (!msc_owned || !nand_dhara_ready()) {
    rc = -1;
  }
  else if (last_excl > first) {
    rc = dhara_bindings_trim(b, first, last_excl - first);
    if (nand_cache_valid && nand_cache_sector >= first &&
        nand_cache_sector < last_excl) {
      nand_cache_valid = false;
    }
  }
  chMtxUnlock(m);
  return rc;
}
#endif /* NAND_DHARA */

/*===========================================================================*/
/* LUN table and registration.                                               */
/*===========================================================================*/

static usb_msc_t msc1;

static usb_msc_lun_t msc_luns[] = {
  { ram_lun_ready, ram_lun_wp, ram_lun_blocks,
    ram_lun_read, ram_lun_write, ram_lun_sync, NULL, &ramfs_disk },
#if defined(NAND_DHARA)
  { nand_lun_ready, nand_lun_wp, nand_lun_blocks,
    nand_lun_read, nand_lun_write, nand_lun_sync, nand_lun_trim, NULL },
#endif
};

bool usb_msc_luns_start(BaseSequentialStream *chp) {

  if (!ramfs_prepare_export(chp)) {
    return false;
  }
  msc_owned = true;
  usb_msc_init(&msc1, msc_luns,
               (uint32_t)(sizeof(msc_luns) / sizeof(msc_luns[0])));
  usb_msc_attach(&msc1);
  return true;
}

bool usb_msc_luns_stop(void) {
  bool ok;

  chMtxLock(nand_dhara_mutex());
  ok = msc_owned && !blkSync(&ramfs_disk);
  if (ok && nand_dhara_ready()) {
    ok = nand_dhara_sync() == 0;
  }
  if (ok) {
    msc_owned = false;
    nand_cache_valid = false;
    if (nand_dhara_ready()) nand_dhara_close();
  }
  chMtxUnlock(nand_dhara_mutex());
  return ok;
}

#else

#endif
