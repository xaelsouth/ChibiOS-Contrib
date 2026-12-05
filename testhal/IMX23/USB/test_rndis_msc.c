#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "hal.h"

#define USB_RNDIS_USE_MSC 1
int usbStop(USBDriver *p);
#include "../../../os/various/devices_lib/usb_net/usb_rndis.c"

void osalSysLock(void) {}
void osalSysUnlock(void) {}
void osalSysLockFromISR(void) {}
void osalSysUnlockFromISR(void) {}
void usbStartTransmitI(USBDriver *p, usbep_t ep, const uint8_t *buf, size_t n) {
  (void)p; (void)ep; (void)buf; (void)n;
}
void usbStartReceiveI(USBDriver *p, usbep_t ep, uint8_t *buf, size_t n) {
  (void)p; (void)ep; (void)buf; (void)n;
}
void usbInitEndpointI(USBDriver *p, usbep_t ep, const USBEndpointConfig *cfg) {
  p->epc[ep] = cfg;
}
int usbStart(USBDriver *p, const USBConfig *cfg) {
  (void)p; (void)cfg;
  return 0;
}
int usbStop(USBDriver *p) { (void)p; return 0; }
void usbConnectBus(USBDriver *p) { (void)p; }

static USBEndpointConfig msc_ep;
bool usb_msc_start(USBDriver *p) { (void)p; return true; }
const USBEndpointConfig *usb_msc_ep_config(void) { return &msc_ep; }
void usb_msc_event(USBDriver *p, usbevent_t event) { (void)p; (void)event; }
bool usb_msc_requests_hook(USBDriver *p) { (void)p; return false; }

int main(void) {
  unsigned iad_count = 0U;
  unsigned msc_interface_count = 0U;
  unsigned endpoint_in_count = 0U;
  unsigned endpoint_out_count = 0U;

  assert(sizeof(config_desc_data) == 98U);
  assert(config_desc_data[2] == 98U && config_desc_data[3] == 0U);
  assert(config_desc_data[4] == 3U);
  for (size_t i = 0U; i < sizeof(config_desc_data);) {
    size_t len = config_desc_data[i];
    uint8_t type;

    assert(len >= 2U && len <= sizeof(config_desc_data) - i);
    type = config_desc_data[i + 1U];
    if (type == 0x0BU) {
      assert(len == 8U);
      assert(config_desc_data[i + 2U] == 0U);
      assert(config_desc_data[i + 3U] == 2U);
      assert(config_desc_data[i + 4U] == 0x02U);
      assert(config_desc_data[i + 5U] == 0x02U);
      assert(config_desc_data[i + 6U] == 0xFFU);
      iad_count++;
    }
    else if (type == USB_DESCRIPTOR_INTERFACE &&
             config_desc_data[i + 2U] == 2U) {
      assert(len == 9U);
      assert(config_desc_data[i + 3U] == 0U);
      assert(config_desc_data[i + 4U] == 2U);
      assert(config_desc_data[i + 5U] == 0x08U);
      assert(config_desc_data[i + 6U] == 0x06U);
      assert(config_desc_data[i + 7U] == 0x50U);
      msc_interface_count++;
    }
    else if (type == USB_DESCRIPTOR_ENDPOINT) {
      uint8_t address = config_desc_data[i + 2U];
      if (address == 0x84U) {
        assert(config_desc_data[i + 3U] == 0x02U);
        assert(config_desc_data[i + 4U] == 0x00U &&
               config_desc_data[i + 5U] == 0x02U);
        endpoint_in_count++;
      }
      if (address == 0x04U) {
        assert(config_desc_data[i + 3U] == 0x02U);
        assert(config_desc_data[i + 4U] == 0x00U &&
               config_desc_data[i + 5U] == 0x02U);
        endpoint_out_count++;
      }
    }
    i += len;
  }
  assert(iad_count == 1U && msc_interface_count == 1U);
  assert(endpoint_in_count == 1U && endpoint_out_count == 1U);
  return 0;
}
