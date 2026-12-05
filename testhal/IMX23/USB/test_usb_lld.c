#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TEST_USB_HAL_H
#define TRUE 1
#define FALSE 0
#define HAL_USE_USB TRUE
#define USB_USE_WAIT FALSE
#define USB_USE_EP0_THREAD FALSE
#define USB_STOP 0U
#define USB_EP_MODE_TYPE 3U
#define USB_EP_MODE_TYPE_CTRL 0U
#define USB_EP_MODE_TYPE_ISOC 1U
#define USB_EP_MODE_TYPE_BULK 2U
#define USB_EP_MODE_TYPE_INTR 3U
#define USB_EVENT_SUSPEND 1U
#define EP_STATUS_STALLED 1U
#define EP_STATUS_ACTIVE 2U
#define EP_STATUS_DISABLED 3U
#define CH_IRQ_HANDLER(name) bool name(void)
#define CH_IRQ_PROLOGUE() ((void)0)
#define CH_IRQ_EPILOGUE() return true

typedef unsigned usbep_t, usbstate_t, usbep0state_t, usbepstatus_t;
typedef struct USBDriver USBDriver;
typedef void (*usbepcallback_t)(USBDriver *, usbep_t);
typedef void (*usbeventcb_t)(USBDriver *, unsigned);
typedef void *usbgetdescriptor_t;
typedef bool (*usbreqhandler_t)(USBDriver *);
typedef void (*usbcallback_t)(USBDriver *);

#include "../../../os/hal/ports/IMX23/IMX23xx/hal_usb_lld.h"

static uint32_t registers[0x100000U / sizeof(uint32_t)];
#undef IMX23_REG
#define IMX23_REG(addr) registers[((addr) - 0x80000000U) / 4U]

static unsigned in_callbacks, out_callbacks;
static void _usb_ep0setup(USBDriver *usbp, usbep_t ep) {(void)usbp; (void)ep;}
static void _usb_ep0in(USBDriver *usbp, usbep_t ep) {
  (void)usbp; (void)ep; in_callbacks++;
}
static void _usb_ep0out(USBDriver *usbp, usbep_t ep) {
  (void)usbp; (void)ep; out_callbacks++;
}
static void _usb_reset(USBDriver *usbp) {(void)usbp;}
#define _usb_isr_invoke_event_cb(usbp, event) ((void)(usbp), (void)(event))
#define _usb_isr_invoke_sof_cb(usbp) ((void)(usbp))
#define _usb_isr_invoke_in_cb(usbp, ep) ((usbp)->epc[ep]->in_cb((usbp), (ep)))
#define _usb_isr_invoke_out_cb(usbp, ep) ((usbp)->epc[ep]->out_cb((usbp), (ep)))
#define _usb_isr_invoke_setup_cb(usbp, ep) ((usbp)->epc[ep]->setup_cb((usbp), (ep)))

#include "../../../os/hal/ports/IMX23/IMX23xx/hal_usb_lld.c"

static void complete(bool in, size_t remaining) {
  usb_td[in ? 1U : 0U].info = (uint32_t)remaining << 16;
  IMX23_REG(IMX23_USBC_USBSTS) = IMX23_USBSTS_UI;
  IMX23_REG(IMX23_USBC_USBINTR) = IMX23_USBSTS_UI;
  IMX23_REG(IMX23_USBC_ENDPTSETUPSTAT) = 0U;
  IMX23_REG(IMX23_USBC_ENDPTCOMPLETE) =
      in ? IMX23_EPT_TX(0U) : IMX23_EPT_RX(0U);
  assert(usb_isr());
}

int main(void) {
  uint8_t input[150], output[150];
  USBInEndpointState *in = ep0config.in_state;
  USBOutEndpointState *out = ep0config.out_state;

  USBD1.epc[0] = &ep0config;
  for (size_t i = 0; i < sizeof(input); i++) input[i] = (uint8_t)i;

  in->txbuf = input;
  in->txsize = sizeof(input);
  in->txcnt = 0U;
  USBD1.transmitting = 1U;
  usb_lld_start_in(&USBD1, 0U);
  assert(usb_armed[1] == 64U && memcmp(ep0_tx_dma, input, 64U) == 0);
  complete(true, 0U);
  assert(in->txcnt == 64U && in_callbacks == 0U);
  assert(usb_armed[1] == 64U && memcmp(ep0_tx_dma, input + 64, 64U) == 0);
  complete(true, 0U);
  assert(in->txcnt == 128U && usb_armed[1] == 22U);
  assert(memcmp(ep0_tx_dma, input + 128, 22U) == 0);
  complete(true, 0U);
  assert(in->txcnt == sizeof(input) && in_callbacks == 1U);

  memset(output, 0, sizeof(output));
  out->rxbuf = output;
  out->rxsize = sizeof(output);
  out->rxcnt = 0U;
  USBD1.receiving = 1U;
  usb_lld_start_out(&USBD1, 0U);
  memcpy(ep0_rx_dma, input, 64U);
  complete(false, 0U);
  assert(out->rxcnt == 64U && out_callbacks == 0U);
  memcpy(ep0_rx_dma, input + 64, 64U);
  complete(false, 0U);
  assert(out->rxcnt == 128U && usb_armed[0] == 22U);
  memcpy(ep0_rx_dma, input + 128, 22U);
  complete(false, 0U);
  assert(out->rxcnt == sizeof(output) && out_callbacks == 1U);
  assert(memcmp(input, output, sizeof(input)) == 0);

  out->rxbuf = output;
  out->rxsize = sizeof(output);
  out->rxcnt = 0U;
  usb_lld_start_out(&USBD1, 0U);
  memcpy(ep0_rx_dma, input, 7U);
  complete(false, 57U);
  assert(out->rxcnt == 7U && out_callbacks == 2U);
  assert(memcmp(input, output, 7U) == 0);

  out->rxbuf = NULL;
  out->rxsize = 0U;
  out->rxcnt = 0U;
  usb_lld_start_out(&USBD1, 0U);
  complete(false, 0U);
  assert(out->rxcnt == 0U && out_callbacks == 3U);
  return 0;
}
