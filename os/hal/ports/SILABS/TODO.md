# SILABS port TODO

Known HAL defects that still need a fix.

## EFR32FG23

- [ ] SIO: DMA reception hangs (`EFR32_SIO_USE_DMA TRUE`, EUSARTv1).
  - Seen on 2026-12-31 on a BRD2600A REV A03, SIOD1 at 115200 baud, HCLK
    19 MHz, small reads with `chnReadTimeout()` alternating with writes.
    Transmitting alone works; the hang appears after data has been received.
  - State in the debugger: the read index of the RX ring is one ahead of the
    write index (`dma_rx.rd` = 87, `dma_rx.wr` = 86, `active` = true). The ring
    therefore looks almost full: reads return old buffer contents without end,
    and the EUSART RX interrupt is set pending again after every read
    (`usart_enable_rx_irq()`). The next received byte stays in RXDATA.
  - Root cause not found yet. Start with the write index in
    `efr32_stream_rx_dma.h`: it is derived from the LDMA `DST` register, also
    around `efr32_stream_rx_stop()` and `efr32_stream_rx_start()`.
  - The SERIAL driver uses the same `efr32_stream_rx_dma.h` and may be
    affected as well (not tested).
  - Workaround: `#define EFR32_SIO_USE_DMA FALSE`. With it more than 100 TLS
    sessions ran without errors.
  - Reproduce: application/EFR32-MBEDTLS-TEST with DMA enabled in
    `cfg/mcuconf.h`, then run `tools/tls_test.py`.
