/*
    ChibiOS - Copyright (C) 2026 Xael South
    Apache License 2.0 — see repository root.

    HFXO-CAL test: deviation of the HFXO from the LFXO for several tunings,
    repeatability of the measurement and result of the calibration. The CPU
    runs from the HFXO all the time.
*/
#include "ch.h"
#include "hal.h"
#include "rtt_console.h"

static bool check(const char *name, bool ok) {

  PRINTF("%s: %s\r\n", name, ok ? "PASS" : "FAIL");
  return ok;
}

int main(void) {
  static const uint32_t tunings[] = { 0U, 40U, 80U, 107U, 140U, 180U,
                                      EFR32_HFXO_CTUNE_MAX };
  efr32_hfxo_cal_t first = { 0U, 0 }, second = { 0U, 0 };
  int32_t deviation = 0, last = INT32_MAX, low = INT32_MAX, high = INT32_MIN;
  bool ok = true, falling = true;
  uint32_t start;

  halInit();
  chSysInit();
  console_init();
  start = efr32_hfxo_get_ctune();
  PRINTF("\r\nHFXO-CAL test: tuning %lu at the start, user data page 0x%04x\r\n",
         (unsigned long)start, (unsigned)EFR32_USERDATA->hfxo_ctune);

  for (unsigned i = 0U; i < 8U; i++) {
    ok &= efr32_hfxo_measure(0, &deviation);
    low = (deviation < low) ? deviation : low;
    high = (deviation > high) ? deviation : high;
  }
  PRINTF("8 measurements: %ld to %ld ppb\r\n", (long)low, (long)high);
  ok &= check("repeatable within 1 ppm", (high - low) <= 1000);

  for (unsigned i = 0U; i < (sizeof(tunings) / sizeof(tunings[0])); i++) {
    ok &= efr32_hfxo_set_ctune(tunings[i]);
    ok &= (efr32_hfxo_get_ctune() == tunings[i]);
    ok &= efr32_hfxo_measure(0, &deviation);
    PRINTF("tuning %3lu: %ld ppb\r\n", (unsigned long)tunings[i], (long)deviation);
    falling = falling && (deviation < last);
    last = deviation;
  }
  ok &= check("frequency falls with the tuning", falling);
  ok &= check("too high value rejected",
              !efr32_hfxo_set_ctune(EFR32_HFXO_CTUNE_MAX + 1U));

  ok &= check("calibration", efr32_hfxo_calibrate(0, &first));
  PRINTF("result: tuning %lu, %ld ppb\r\n", (unsigned long)first.ctune,
         (long)first.deviation);
  ok &= efr32_hfxo_set_ctune(start);
  ok &= check("second calibration", efr32_hfxo_calibrate(0, &second));
  PRINTF("result: tuning %lu, %ld ppb\r\n", (unsigned long)second.ctune,
         (long)second.deviation);
  ok &= check("same result within 2 steps",
              (first.ctune <= (second.ctune + 2U)) &&
              (second.ctune <= (first.ctune + 2U)));

  PRINTF("HFXO-CAL result: %s\r\n", ok ? "ALL PASS" : "FAILED");
  while (true) {
    chThdSleepMilliseconds(1000);
  }
}
