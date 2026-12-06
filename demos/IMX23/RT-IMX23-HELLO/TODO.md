# i.MX23 TODO

These items were moved from the session tracker. Some original statuses predate
later board tests; those results are noted below rather than marking unfinished
work complete.

## Platform and display

- [ ] Validate the enabled identity MMU map and I/D caches on the board. Add
  null and stack guards; low exception vectors currently require address zero
  to remain mapped. Unmapped holes fault and data aborts attempt a debug UART
  report followed by a chip reset; the report is not retained across reset.
- [ ] Validate the non-cacheable `.dma` reservation and every DMA user with
  caches enabled, including GPMI/BCH, USB, LCDIF/PXP, DCP and audio. Audit
  callers that supply their own buffers, use explicit cache maintenance where
  non-cacheable buffers are impractical, and verify ordering at handoff.
  A 32x32 PXP RGB565-to-RGB888 conversion passed with caches enabled, also
  while LCDIF and CPU-rendered LVGL were active. PXP-rendered LVGL with
  animated partial updates also worked on the EVK with caches enabled.
- [ ] Re-enable and validate the full LCD/LVGL/touch build (`SHELL_ONLY=0`).
- [x] Calibrate LVGL touch input: `touchcal` (3 corners + 1 check corner)
  measured raw ~650..3800 on the EVK panel; the result (check error 12 px)
  is stored as `BOARD_TOUCH_CAL_*` in `board.h`.
- [x] Touch filtering: trimmed-mean oversampling, unstable reads keep the
  press, time-based (150 ms) release debounce, 2 ms reads instead of 18 ms.
  Host tests in `testhal/IMX23/LVGL` (`test_touch`).
- [ ] Light touches are still missed (some taps, slow drags): the LRADC
  touch-detect comparator only fires under firm pressure. A firm hold
  measured 3000/3000 ms detected with no edges (`adc detect`), light
  touches 0 ms. Replace or supplement it with pressure (Z1/Z2) detection
  and a tunable threshold. First identify the EVK X+/Y- LRADC pads: driving
  YP+XM and reading pads 2/5 showed no change.
- [ ] Implement an `i2c-detect` command to scan for devices on an I2C bus.

## Boot

- [ ] `build_ldlb()` sets the primary and secondary firmware pointers to the
  same slot, so the BootROM has no fallback if the new image is bad. Point
  the secondary at the other (last known good) slot.

## Build warnings (shell-only EVK build)

- [ ] `main.c`: unused functions/variables in the shell-only build
  (`cmd_freq`, `cmd_dcp`, `lcd_vsync_cb`, `pwm_backlight_cfg`,
  `cmd_backlight`, `cmd_pxp`, `cmd_keypad`, `cmd_tone`, `mac_cfg`,
  `cmd_mac`, an unused `i`) and an overwritten initializer
  (`-Woverride-init`) near `pwm_backlight_cfg`.
- [ ] Port: implicit `boardInit` in `hal.c`; implicit `stGetCounter` in
  `hal_i2c_lld.c`; unused parameter `g` in `imx23_romboot.c`.
- [ ] `MXS_PXP_REG` and `MXS_AOUT_REG32` redefined in the demo drivers.
- [ ] `HAL_USE_*` `-Wundef` warnings from community HAL sources missing in
  `halconf_community.h`.
- [ ] Linker: `ch.elf` has a LOAD segment with RWX permissions.

## NAND

- [ ] Validate Dhara recovery under real power cuts and program/erase failures.
  FAT filesystem metadata is not transactional, and the `dist3` mapping has
  not been qualified for this chip's power-loss behavior.
- [ ] Protect raw NAND shell operations against concurrent FatFs access.
- [ ] Use BCH corrected-bit counts to refresh blocks approaching the
  correction limit, and investigate factory-bad marker scan gaps.
- [ ] Validate NAND DMA buffers and cache maintenance before enabling caches.
- [ ] Validate the reusable Dhara binding and supported geometries beyond the
  EVK test partition.
- [x] A binary file survived a Dhara/FatFs remount and software reset on the EVK.

## USB and networking

- [ ] **usb-protocol** (originally in progress): Verify RNDIS descriptors,
  control messages, OIDs and packet framing against the protocol and maintain
  focused host tests.
- [ ] **usb-integration:** Complete USB RNDIS integration in the shell-only EVK
  alongside ENC28J60 using one lwIP core, without disrupting Ethernet or NAND
  boot. USB-only TFTP, Ethernet-only ping and USB-preferred default-route
  switching have been tested. Depends on `usb-protocol`.
- [ ] **usb-board:** Complete board validation of enumeration, host binding,
  bidirectional ping and traffic; document limitations. Depends on
  `usb-integration`. Enumeration and both network links have already been
  exercised.
- [ ] **usb-serial:** Complete USB serial integration and stable Linux udev
  naming (`/dev/ttyUSBCH0`). The current CDC interface, udev link and binary
  echo have been tested.

## Debugging

- [ ] **gdb-remote-stub:** Complete generic reusable GDB remote support with
  serial and network transports and separate architecture-specific target
  hooks. Consider a `gdbserver <serial-port|address:port>` shell interface,
  access control and RTOS thread awareness.
- [ ] **gdb-design** (in progress): Complete the all-stop design, including a
  transport independent of stopped application threads and safe handling of
  RTOS and interrupt critical sections. Account for ARM926 exception stack
  requirements.
- [ ] **gdb-protocol** (originally in progress): Complete reusable RSP framing,
  command dispatch, session state, target operations and GDB interoperability.
  Protocol components and real-GDB simulator tests now exist. Depends on
  `gdb-design`.
- [ ] **gdb-target:** Finish ARM926 exception, stepping and breakpoint
  integration and validation without board-specific protocol logic. Depends on
  `gdb-design`.
- [ ] **gdb-transports:** Complete serial and network transports for the
  all-stop design and test on target. Depends on `gdb-design`.
- [ ] **debug-ownership** (in progress): Make dedicated USB serial ownership
  safe across stop, resume and disconnect. Running close and USB-reset
  recovery have been tested; further interleavings remain to validate.
- [ ] **debug-breakpoints:** Complete and validate ARM/Thumb software
  breakpoint handling, continuation and cleanup. ARM breakpoint hit,
  step-over and cleanup have been tested on the EVK; Thumb remains unverified.
  Depends on `debug-ownership`.
- [ ] **debug-step:** Validate real GDB software stepping, including Thumb and
  broader source stepping. ARM instruction and VS Code source stepping have
  been tested. Depends on `debug-breakpoints`.
- [ ] **debug-verification:** Complete GDB and VS Code validation, thread
  inspection and USB/Ethernet recovery testing and documentation. Depends on
  `debug-step`. Ctrl-C, ARM stepping, thread listing, running disconnect and
  USB reset, and VS Code ARM breakpoint/source stepping have been tested;
  physical disconnect and suspend/resume remain.
- [ ] **restructure-main:** Restructure `main.c` after debugger work.
