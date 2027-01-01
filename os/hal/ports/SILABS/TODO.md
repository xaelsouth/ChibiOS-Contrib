# SILABS port TODO

Known HAL defects.

## EFR32FG23

- [x] CPU crashed at random shortly after the start with SYSCLK from the HFXO
  (fixed 2027-01-01). `XTALCTRL` was overwritten completely, which cleared the
  core bias and the fixed capacitance, and the clock was used before the core
  bias optimization was finished. Without calibration data in the chip the
  crystal tuning was set to 255, about 39 ppm off the value of the BRD2600A.
  Now only the tuning is changed (`EFR32_HFXO_CTUNE` in `board.h` if the chip
  has no value) and `COREBIASOPTRDY` is awaited. On a BRD2600A at 39 MHz 6 of
  12 starts failed before, 0 of 26 after the fix. An additional flash wait
  state did not help (3 of 12 failed).
- [x] `EM01GRPACLK` and `EM01GRPCCLK` from the HFRCODPLL were calculated as HCLK
  (fixed 2027-01-01). Baud rates and timers were wrong if the CPU uses another
  clock, e.g. HFXO with 39 MHz and HFRCODPLL with 19 MHz.
- [ ] `EFR32_HFXO_CTUNE` is missing in the `board.h` of the BRD4001A, the reset
  value of the chip is used there.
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
