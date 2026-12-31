# SILABS port TODO

Known HAL defects.

## EFR32FG23

- [ ] `EFR32_HFRCODPLL_FREQ` does not change the oscillator. The HAL uses the
  value for all clock calculations, prescaler checks and flash wait states, but
  never writes `HFRCO0->CAL`. The chip keeps running at 19 MHz while baud rates
  and timers are calculated for the configured frequency.
  - Fix: load the factory calibration of the band from
    `DEVINFO->HFRCODPLLCAL[]` in `efr32_clock_init()`, after voltage scaling
    and wait states are set. Check PCLK <= 50 MHz as well.
  - Working example (19, 38 and 80 MHz): `set_cpu_clock()` in
    application/EFR32-MBEDTLS-TEST/src/main.c.
- [x] SIO reception with DMA hung (fixed 2026-12-31). Projects that defined
  neither `SL_TRUSTZONE_SECURE` nor `SL_TRUSTZONE_NONSECURE` used the
  non-secure peripheral addresses. The CPU can use them, the LDMA cannot: it
  read zeros, the receive FIFO was never emptied, and the endless DMA requests
  filled the ring buffer again and again. All DMA users were affected in such
  projects, not only SIO. Secure addresses are now the default
  (`cmparams.h`), and the Makefiles define `-DSL_TRUSTZONE_SECURE`. Verified on a BRD2600A at 19 and 80 MHz with 200 TLS
  sessions; not related to sleep modes.
- [ ] Projects with `SL_TRUSTZONE_NONSECURE` still cannot use DMA as long as
  the peripherals are secure; `efr32_dma.c` prints a warning. No project here
  does this any more. A real split into secure and non-secure world has to
  assign peripherals and LDMA to the same world in the SMU.
