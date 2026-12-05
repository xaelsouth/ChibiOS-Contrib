#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "hal.h"
#include "../../../os/various/devices_lib/usb_net/usb_msc.h"

bool usbStallReceiveI(USBDriver *p, usbep_t ep);
bool usbStallTransmitI(USBDriver *p, usbep_t ep);

#if USB_RNDIS_USE_MSC
typedef struct { unsigned count; } semaphore_t;
#define NORMALPRIO 10
#define THD_WORKING_AREA(name, size) uint8_t name[size]
#define THD_FUNCTION(name, arg) void name(void *arg)
static void chSemObjectInit(semaphore_t *sem, unsigned count) {
  sem->count = count;
}
static void chSemSignalI(semaphore_t *sem) { sem->count++; }
static void chSemWait(semaphore_t *sem) { (void)sem; }
static void chRegSetThreadName(const char *name) { (void)name; }
static void *chThdCreateStatic(void *wa, size_t size, int prio,
                               void (*fn)(void *), void *arg) {
  (void)wa; (void)size; (void)prio; (void)fn; (void)arg;
  return NULL;
}
#endif

#include "../../../os/various/devices_lib/usb_net/usb_msc.c"

#if USB_RNDIS_USE_MSC
static uint8_t tx_data[USB_MSC_DATA_BUF_SIZE];
static size_t tx_len;
static uint8_t *rx_data;
static size_t rx_capacity;
static uint32_t backing_blocks = 8192U;
static bool media_present = true;
static bool media_is_protected;
static uint32_t reads, writes, trims;
static uint32_t fail_read_call;
static uint32_t fail_write_call;
static uint32_t last_lba, last_blocks;
static bool stalled_out, stalled_in;

void osalSysLock(void) {}
void osalSysUnlock(void) {}
void osalSysLockFromISR(void) {}
void osalSysUnlockFromISR(void) {}
void usbStartTransmitI(USBDriver *p, usbep_t ep, const uint8_t *buf, size_t n) {
  (void)p; (void)ep;
  assert(n <= sizeof(tx_data));
  memcpy(tx_data, buf, n);
  tx_len = n;
}
void usbStartReceiveI(USBDriver *p, usbep_t ep, uint8_t *buf, size_t n) {
  (void)p; (void)ep;
  rx_data = buf;
  rx_capacity = n;
}
void usbInitEndpointI(USBDriver *p, usbep_t ep, const USBEndpointConfig *cfg) {
  p->epc[ep] = cfg;
}
bool usbStallReceiveI(USBDriver *p, usbep_t ep) {
  (void)p; (void)ep;
  stalled_out = true;
  return false;
}
bool usbStallTransmitI(USBDriver *p, usbep_t ep) {
  (void)p; (void)ep;
  stalled_in = true;
  return false;
}

static bool media_ready(void *ctx) { (void)ctx; return media_present; }
static bool media_writable(void *ctx) { (void)ctx; return media_is_protected; }
static uint32_t media_blocks(void *ctx) { (void)ctx; return backing_blocks; }
static int media_read(void *ctx, uint32_t lba, uint8_t *buf, uint32_t n) {
  (void)ctx;
  reads++;
  last_lba = lba;
  last_blocks = n;
  if (reads == fail_read_call) return -1;
  memset(buf, (int)(lba & 0xFFU), n * USB_MSC_BLOCK_SIZE);
  return 0;
}
static int media_write(void *ctx, uint32_t lba, const uint8_t *buf,
                       uint32_t n) {
  (void)ctx;
  writes++;
  last_lba = lba;
  last_blocks = n;
  assert(buf[0] == 0xA5U);
  if (writes == fail_write_call) return -1;
  return 0;
}
static int media_trim(void *ctx, uint32_t lba, uint32_t n) {
  (void)ctx;
  trims++;
  last_lba = lba;
  last_blocks = n;
  return 0;
}

static void put_be16_test(uint8_t *p, uint16_t n) {
  p[0] = (uint8_t)(n >> 8);
  p[1] = (uint8_t)n;
}
static void put_be32_test(uint8_t *p, uint32_t n) {
  p[0] = (uint8_t)(n >> 24);
  p[1] = (uint8_t)(n >> 16);
  p[2] = (uint8_t)(n >> 8);
  p[3] = (uint8_t)n;
}
static void put_be64_test(uint8_t *p, uint64_t n) {
  put_be32_test(p, (uint32_t)(n >> 32));
  put_be32_test(p + 4, (uint32_t)n);
}

static void start_command_with_flags(const uint8_t *cdb, uint8_t cdb_len,
                                    uint32_t data_len, uint8_t lun,
                                    uint8_t flags) {
  memset(cbw, 0, sizeof(cbw));
  put_le32(cbw, CBW_SIG);
  put_le32(cbw + 4, 0x12345678U);
  put_le32(cbw + 8, data_len);
  cbw[12] = flags;
  cbw[13] = lun;
  cbw[14] = cdb_len;
  memcpy(cbw + 15U, cdb, cdb_len);
  tx_len = 0U;
  process_cbw();
}

static void start_command_on_lun(const uint8_t *cdb, uint8_t cdb_len,
                                 uint32_t data_len, uint8_t lun) {
  start_command_with_flags(cdb, cdb_len, data_len, lun, 0U);
}

static void start_command(const uint8_t *cdb, uint8_t cdb_len,
                          uint32_t data_len) {
  start_command_on_lun(cdb, cdb_len, data_len, 0U);
}

static void start_data_in_command(const uint8_t *cdb, uint8_t cdb_len,
                                 uint32_t data_len) {
  start_command_with_flags(cdb, cdb_len, data_len, 0U, 0x80U);
}

static uint32_t get_le32_test(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void test_little_endian_cbw_signature(void) {
  USBDriver *driver = msc->usbp;

  memset(cbw_rx, 0, sizeof(cbw_rx));
  put_le32(cbw_rx, CBW_SIG);
  put_le32(cbw_rx + 4U, 0x12345678U);
  cbw_rx[14] = 6U;
  msc_ep_cfg.out_state->rxcnt = sizeof(cbw_rx);
  state = MSC_ST_WAIT_CBW;
  ev_flags = 0U;
  msc_out_cb(driver, MSC_EP);
  assert((ev_flags & EV_CBW) != 0U);
  assert(memcmp(cbw, cbw_rx, sizeof(cbw)) == 0);

  ev_flags = 0U;
  put_le32(cbw_rx, 0x55534243U);
  rx_data = NULL;
  rx_capacity = 0U;
  msc_out_cb(driver, MSC_EP);
  assert((ev_flags & EV_CBW) == 0U && state == MSC_ST_BOT_RECOVERY);
  assert(stalled_out && stalled_in);
  assert(rx_data == NULL && rx_capacity == 0U);

  memset(driver->setup, 0, sizeof(driver->setup));
  driver->setup[0] = 0x21U;
  driver->setup[1] = MSC_REQ_BOT_RESET;
  driver->setup[4] = USB_RNDIS_MSC_IFACE;
  assert(usb_msc_requests_hook(driver));
  assert((ev_flags & EV_RESET) != 0U);
  stalled_out = false;
  stalled_in = false; /* model the host's required endpoint CLEAR_FEATUREs */
  process_reset_event(true);
  assert(state == MSC_ST_WAIT_CBW);
  assert(rx_data == cbw_rx && rx_capacity == sizeof(cbw_rx));
  ev_flags = 0U;

  memset(cbw_rx, 0, sizeof(cbw_rx));
  put_le32(cbw_rx, CBW_SIG);
  cbw_rx[14] = 0U;
  msc_ep_cfg.out_state->rxcnt = sizeof(cbw_rx);
  ev_flags = 0U;
  msc_out_cb(driver, MSC_EP);
  assert(state == MSC_ST_BOT_RECOVERY && stalled_out && stalled_in);
  assert(usb_msc_requests_hook(driver));
  stalled_out = false;
  stalled_in = false;
  process_reset_event(true);
  assert(state == MSC_ST_WAIT_CBW);
}

static void test_read_and_capacity(void) {
  uint8_t cdb[16] = {0};
  cdb[0] = SCSI_READ_10;
  put_be32_test(cdb + 2U, 17U);
  put_be16_test(cdb + 7U, 1U);
  start_data_in_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_IN && tx_len == USB_MSC_BLOCK_SIZE);
  assert(reads == 1U && last_lba == 17U && last_blocks == 1U);
  assert(tx_data[0] == 17U && tx_data[USB_MSC_BLOCK_SIZE - 1U] == 17U);
  send_csw();
  assert(tx_len == sizeof(csw) && tx_data[12] == 0U);
  assert(tx_data[0] == 0x55U && tx_data[1] == 0x53U &&
         tx_data[2] == 0x42U && tx_data[3] == 0x53U);
  assert(get_le32_test(tx_data + 8U) == 0U);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_READ_CAPACITY_10;
  start_data_in_command(cdb, 10U, 8U);
  assert(tx_len == 8U);
  assert(get_be32(tx_data) == backing_blocks - 1U);
  assert(get_be32(tx_data + 4U) == USB_MSC_BLOCK_SIZE);
}

static void test_read_failure_terminates_data_phase_before_csw(void) {
  uint8_t cdb[16] = {0};

  cdb[0] = SCSI_READ_10;
  put_be16_test(cdb + 7U, 9U);
  fail_read_call = reads + 2U;
  start_data_in_command(cdb, 10U, 9U * USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_IN && tx_len == USB_MSC_DATA_BUF_SIZE);
  assert(cur_transferred == USB_MSC_DATA_BUF_SIZE);

  data_in_kick();
  assert(csw_status == 1U && state == MSC_ST_DATA_IN);
  assert(in_remaining == 0U && tx_len == 0U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_len == sizeof(csw));
  assert(tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_READ_10;
  put_be16_test(cdb + 7U, 1U);
  fail_read_call = reads + 1U;
  start_data_in_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_IN && tx_len == 0U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_len == sizeof(csw));
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);
  fail_read_call = 0U;
}

static void test_vpd_provisioning_pages(void) {
  uint8_t cdb[16] = {0};

  cdb[0] = SCSI_INQUIRY;
  cdb[1] = 0x01U;
  cdb[2] = VPD_SUPPORTED;
  cdb[4] = 6U;
  start_data_in_command(cdb, 6U, 6U);
  assert(tx_len == 6U && tx_data[0] == 0U && tx_data[1] == VPD_SUPPORTED);
  assert(tx_data[2] == 0U && tx_data[3] == 2U);
  assert(tx_data[4] == VPD_BLOCK_LIMITS && tx_data[5] == VPD_LBP);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_INQUIRY;
  cdb[1] = 0x01U;
  cdb[2] = VPD_BLOCK_LIMITS;
  cdb[4] = 64U;
  start_data_in_command(cdb, 6U, 64U);
  assert(tx_len == 64U && tx_data[0] == 0U &&
         tx_data[1] == VPD_BLOCK_LIMITS);
  assert(tx_data[2] == 0U && tx_data[3] == 60U);
  assert(get_be32(tx_data + 8U) == 0x0000FFFFU);
  assert(get_be32(tx_data + 12U) ==
         USB_MSC_DATA_BUF_SIZE / USB_MSC_BLOCK_SIZE);
  assert(get_be32(tx_data + 20U) == 0xFFFFFFFFU);
  assert(get_be32(tx_data + 24U) == 0x0000FFFFU);
  assert(get_be32(tx_data + 28U) == 8U && tx_data[32] == 0x80U);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_INQUIRY;
  cdb[1] = 0x01U;
  cdb[2] = VPD_LBP;
  cdb[4] = 20U;
  start_data_in_command(cdb, 6U, 20U);
  assert(tx_len == 20U && tx_data[0] == 0U && tx_data[1] == VPD_LBP);
  assert(tx_data[2] == 0U && tx_data[3] == 16U);
  assert(tx_data[4] == 0U && tx_data[5] == 0x80U);
}

static void test_read_capacity_16_provisioning(void) {
  uint8_t cdb[16] = {0};
  cdb[0] = SCSI_READ_CAPACITY_16;
  cdb[1] = SCSI_RC16_SA;
  put_be32_test(cdb + 10U, 32U);
  start_data_in_command(cdb, 16U, 32U);
  assert(tx_len == 32U);
  assert(get_be64(tx_data) == backing_blocks - 1U);
  assert(get_be32(tx_data + 8U) == USB_MSC_BLOCK_SIZE);
  assert(tx_data[14] == 0x80U);
}

static void test_per_lun_sense_until_reported(void) {
  uint8_t cdb[16] = {0};

  cdb[0] = 0xFFU;
  start_command(cdb, 6U, 0U);
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_REQUEST_SENSE;
  cdb[4] = 18U;
  start_command_with_flags(cdb, 6U, 18U, 1U, 0x80U);
  assert(tx_len == 18U && tx_data[2] == SENSE_NO_SENSE);
  assert(tx_data[12] == 0U);

  start_data_in_command(cdb, 6U, 18U);
  assert(tx_len == 18U && tx_data[2] == SENSE_ILLEGAL_REQUEST);
  assert(tx_data[12] == 0x20U);
  start_data_in_command(cdb, 6U, 18U);
  assert(tx_data[2] == SENSE_NO_SENSE && tx_data[12] == 0U);
}

static void test_unsupported_commands_finish_advertised_data_phases(void) {
  uint8_t cdb[16] = {0};

  cdb[0] = 0x5AU; /* MODE SENSE(10), currently unsupported. */
  put_be16_test(cdb + 7U, 16U);
  start_command_with_flags(cdb, 10U, 16U, 0U, 0x80U);
  assert(state == MSC_ST_DATA_IN && tx_len == 0U && csw_status == 1U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == 16U);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = 0x41U; /* WRITE SAME(10), currently unsupported. */
  start_command(cdb, 10U, 32U);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == 32U);
  memset(rx_data, 0x5A, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == 32U);
}

static void test_write_and_bad_length(void) {
  uint8_t cdb[16] = {0};
  cdb[0] = SCSI_WRITE_10;
  put_be32_test(cdb + 2U, 31U);
  put_be16_test(cdb + 7U, 1U);
  start_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_BLOCK_SIZE);
  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(writes == 1U && last_lba == 31U && last_blocks == 1U);
  assert(state == MSC_ST_CSW && tx_len == sizeof(csw));
  assert(get_le32_test(tx_data + 4U) == 0x12345678U);
  assert(get_le32_test(tx_data + 8U) == 0U && tx_data[12] == 0U);

  start_command(cdb, 10U, USB_MSC_BLOCK_SIZE + 1U);
  assert(state == MSC_ST_DATA_OUT &&
         rx_capacity == USB_MSC_BLOCK_SIZE + 1U);
  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE + 1U);
  assert(writes == 1U);
}

static void test_write_failure_drains_remaining_out_data(void) {
  const uint32_t blocks = 17U;
  uint8_t cdb[16] = {0};

  cdb[0] = SCSI_WRITE_10;
  put_be32_test(cdb + 2U, 64U);
  put_be16_test(cdb + 7U, (uint16_t)blocks);
  fail_write_call = writes + 2U;
  start_command(cdb, 10U, blocks * USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_DATA_BUF_SIZE);

  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_DATA_BUF_SIZE);
  assert(cur_transferred == USB_MSC_DATA_BUF_SIZE);

  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(csw_status == 1U && state == MSC_ST_DATA_OUT);
  assert(rx_capacity == USB_MSC_BLOCK_SIZE);
  assert(tx_len == 0U);

  memset(rx_data, 0x5A, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_len == sizeof(csw));
  assert(tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) ==
         (blocks - 8U) * USB_MSC_BLOCK_SIZE);
  assert(writes == fail_write_call);
  fail_write_call = 0U;
}

static void test_read_write_predata_failures_finish_the_data_phase(void) {
  uint8_t cdb[16] = {0};
  uint32_t writes_before = writes;

  media_present = false;
  cdb[0] = SCSI_READ_10;
  put_be16_test(cdb + 7U, 1U);
  start_data_in_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_IN && tx_len == 0U && csw_status == 1U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_WRITE_10;
  put_be16_test(cdb + 7U, 1U);
  start_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_BLOCK_SIZE);
  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);
  assert(writes == writes_before);

  media_present = true;
  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_READ_10;
  put_be32_test(cdb + 2U, backing_blocks);
  put_be16_test(cdb + 7U, 1U);
  start_data_in_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_IN && tx_len == 0U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_WRITE_10;
  put_be32_test(cdb + 2U, backing_blocks);
  put_be16_test(cdb + 7U, 1U);
  start_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_BLOCK_SIZE);
  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);
  assert(writes == writes_before);

  memset(cdb, 0, sizeof(cdb));
  cdb[0] = SCSI_WRITE_10;
  put_be16_test(cdb + 7U, 1U);
  media_is_protected = true;
  start_command(cdb, 10U, USB_MSC_BLOCK_SIZE);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_BLOCK_SIZE);
  memset(rx_data, 0xA5, rx_capacity);
  rx_len = (uint32_t)rx_capacity;
  data_out_step();
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == USB_MSC_BLOCK_SIZE);
  assert(writes == writes_before);
  media_is_protected = false;
}

static void test_unmap_descriptor_crossing_buffer_boundary(void) {
  const uint32_t descriptors = 256U;
  const uint32_t list_len = 8U + descriptors * 16U;
  uint8_t cdb[16] = {0};
  uint8_t list[8U + 256U * 16U];

  cdb[0] = SCSI_UNMAP;
  put_be16_test(cdb + 7U, (uint16_t)list_len);
  start_command(cdb, 10U, list_len);
  assert(state == MSC_ST_DATA_OUT && rx_capacity == USB_MSC_DATA_BUF_SIZE);

  memset(list, 0, sizeof(list));
  put_be16_test(list, (uint16_t)(6U + descriptors * 16U));
  put_be16_test(list + 2U, (uint16_t)(descriptors * 16U));
  for (uint32_t i = 0U; i < descriptors; i++) {
    uint8_t *d = list + 8U + i * 16U;
    put_be64_test(d, 1000U + i);
    put_be32_test(d + 8U, 2U);
  }
  memcpy(rx_data, list, USB_MSC_DATA_BUF_SIZE);
  rx_len = USB_MSC_DATA_BUF_SIZE;
  data_out_step();
  assert(trims == 255U && state == MSC_ST_DATA_OUT && rx_capacity == 8U);
  memcpy(rx_data, list + USB_MSC_DATA_BUF_SIZE, 8U);
  rx_len = 8U;
  data_out_step();
  assert(trims == descriptors && last_lba == 1000U + descriptors - 1U);
  assert(state == MSC_ST_CSW && get_le32_test(tx_data + 8U) == 0U);
}

static void test_zero_capacity(void) {
  uint8_t cdb[16] = {0};
  backing_blocks = 0U;
  cdb[0] = SCSI_READ_CAPACITY_10;
  start_data_in_command(cdb, 10U, 8U);
  assert(state == MSC_ST_DATA_IN && tx_len == 0U && csw_status == 1U);
  process_transfer_event(EV_TX, MSC_ST_DATA_IN);
  assert(state == MSC_ST_CSW && tx_data[12] == 1U);
  assert(get_le32_test(tx_data + 8U) == 8U);
  backing_blocks = 8192U;
}

int main(void) {
  USBDriver driver = {0};
  usb_msc_lun_t luns[2] = {
    {
      .ready = media_ready,
      .write_protected = media_writable,
      .blocks = media_blocks,
      .read = media_read,
      .write = media_write,
      .sync = NULL,
      .trim = media_trim,
      .ctx = NULL
    },
    {
      .ready = media_ready,
      .write_protected = media_writable,
      .blocks = media_blocks,
      .read = media_read,
      .write = media_write,
      .sync = NULL,
      .trim = media_trim,
      .ctx = NULL
    }
  };
  usb_msc_t dev;

  usb_msc_init(&dev, luns, 2U);
  dev.usbp = &driver;
  usb_msc_attach(&dev);
  driver.epc[MSC_EP] = &msc_ep_cfg;
  test_little_endian_cbw_signature();
  test_read_and_capacity();
  test_read_failure_terminates_data_phase_before_csw();
  test_write_and_bad_length();
  test_write_failure_drains_remaining_out_data();
  test_read_write_predata_failures_finish_the_data_phase();
  test_vpd_provisioning_pages();
  test_read_capacity_16_provisioning();
  test_per_lun_sense_until_reported();
  test_unsupported_commands_finish_advertised_data_phases();
  test_unmap_descriptor_crossing_buffer_boundary();
  test_zero_capacity();
  return 0;
}
#else
int main(void) {
  USBDriver driver = {0};
  usb_msc_t dev;

  usb_msc_init(&dev, NULL, 0U);
  usb_msc_attach(&dev);
  assert(!usb_msc_start(&driver));
  assert(usb_msc_ep_config() == NULL);
  assert(!usb_msc_requests_hook(&driver));
  usb_msc_event(&driver, USB_EVENT_RESET);
  return 0;
}
#endif
