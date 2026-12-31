# SILABS port TODO

Known HAL defects.

## EFR32FG23

- [x] `EFR32_HFRCODPLL_FREQ` did not change the oscillator (fixed 2027-01-01).
  The chip stayed at 19 MHz while baud rates, timers and wait states were
  calculated for the configured frequency. `efr32_clock_init()` now loads the
  factory calibration of the band. Fixed with it: PCLK, RHCLK and 1.0 V limits
  were not checked, HFRCOEM23 was calculated from the HFRCODPLL frequency,
  `halClockSwitchMode()` ignored the HCLK prescaler and left the flash wait
  states unchanged. All 14 bands were measured on a BRD2600A against the
  32768 Hz crystal, deviation below 1 %.
- [x] SIO reception with DMA hung (fixed 2026-12-31). Projects that defined
  neither `SL_TRUSTZONE_SECURE` nor `SL_TRUSTZONE_NONSECURE` used the
  non-secure peripheral addresses. The CPU can use them, the LDMA cannot: it
  read zeros, the receive FIFO was never emptied, and the endless DMA requests
  filled the ring buffer again and again. All DMA users were affected in such
  projects, not only SIO. Secure addresses are now the default
  (`cmparams.h`), and the Makefiles define `-DSL_TRUSTZONE_SECURE`. Verified on a BRD2600A at 19 and 80 MHz with 200 TLS
  sessions; not related to sleep modes.
- [ ] Test drivers with DMA in the non-secure world. Expected from the register
  description, not tested yet: it works only after the secure world has
  prepared it at startup in the SMU:
  - release the peripheral and the LDMA registers (`PPUSATD0/1`: e.g.
    EUSART0, LDMA, LDMAXBAR),
  - release the bus access of the LDMA (`BMPUSATD0`, bit LDMA). There is only
    one LDMA and this bit applies to all of its channels, so DMA belongs to one
    world as a whole.

  The HAL does not do this yet. Until then projects with
  `SL_TRUSTZONE_NONSECURE` cannot use DMA and `efr32_dma.c` prints a warning.
