#ifndef TEST_USB_MSC_H
#define TEST_USB_MSC_H

#include "hal.h"

#define USB_MSC_BLOCK_SIZE 512U

typedef struct {
  bool (*ready)(void *);
  bool (*write_protected)(void *);
  uint32_t (*blocks)(void *);
  int (*read)(void *, uint32_t, uint8_t *, uint32_t);
  int (*write)(void *, uint32_t, const uint8_t *, uint32_t);
  int (*sync)(void *);
  int (*trim)(void *, uint32_t, uint32_t);
  void *ctx;
} usb_msc_lun_t;

typedef struct { int unused; } usb_msc_t;
void usb_msc_init(usb_msc_t *, const usb_msc_lun_t *, uint32_t);
void usb_msc_attach(usb_msc_t *);

#endif
