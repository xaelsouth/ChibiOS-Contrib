EFR32FG23 port — mcuconf.h contract and update rule
====================================================

RULE: every mcuconf.h that uses this port MUST be kept in sync with
hal_lld.h. Whenever hal_lld.h adds, renames or tightens a configuration
macro or a compile-time #error check (clock sources, prescalers, voltage
scaling, flash wait states, SYSTICK selection, ...), update ALL mcuconf.h
files under:

    ChibiOS-Contrib/demos/SILABS/*/cfg/mcuconf.h
    ChibiOS-Contrib/testhal/SILABS/*/*/mcuconf.h
    application/*/cfg/mcuconf.h        (projects using this port)
    application/*/{secure,nonsecure}/cfg/mcuconf.h, application/*/common/clockconf.h

and verify by building every one of those projects (see "How to check"
below). A new check that fires in only one project is a sign the others
were not updated.

Why: hal_lld.h derives everything (EFR32_SYSCLK, EFR32_HCLK, EFR32_PCLK,
EFR32_HFRCOEM23CLK, EFR32_MSC_READCTRL_MODE, EFR32_EM01/23_VSCALE) from the
mcuconf.h defines and validates them with #error at compile time. The
checks only work if every project carries the required defines.

Current contract (hal_lld.h), all enforced at compile time:
  - EFR32_EM01VSCALE_SEL / EFR32_EM23VSCALE_SEL: voltage scale for EM0/EM1
    and EM2/EM3 (EFR32_EM01/23_VSCALESEL_0V9/1V0/1V1 = 0.9/1.0/1.1 V).
    EM01 must be >= EM23. SYSCLK or HFRCODPLL > 40 MHz requires EM01 = 1V1; if HFRCOEM23 is the EM2/EM3 HF clock and
    EFR32_HFRCOEM23CLK > 40 MHz, EM23 must be 1V1.
  - EFR32_SYSCLKSEL + EFR32_HPRE/EFR32_PPRE/EFR32_RHPRE + EFR32_HFRCOPRE:
    SYSCLK source and prescalers. EFR32_HCLK = SYSCLK / HPRE.
    PCLK <= 50 MHz and RHCLK <= 40 MHz, i.e. EFR32_PPRE_DIV2 is needed above
    50 MHz and EFR32_RHPRE_DIV2 above 40 MHz. EFR32_HFRCOPRE divides
    HFRCOEM23, a separate oscillator that always runs in its 19 MHz band.
  - EFR32_HFRCODPLL_FREQ: required, usually 19 MHz. efr32_clock_init() loads
    the factory calibration of this band into HFRCO0. Allowed: 1, 2, 4, 7, 13,
    16, 19, 26, 32, 38, 48, 56, 64 and 80 MHz.
  - EFR32_HFXO_CTUNE: optional, in board.h. Crystal tuning (0..255) of the
    board, used if neither DEVINFO nor the user data page has a value.
    Override efr32_get_hfxo_calibration_values() (CC_WEAK, like the one for the
    LFXO) to supply a value measured for each device.
  - User data page: efr32_userdata.h describes its content as a struct. Use
    EFR32_USERDATA->field instead of addresses. The HAL reads lfxo_tune and
    hfxo_ctune at startup, application[] is free for the application.
  - Order of the crystal calibration (efr32_hfxo.h): first the LFXO against an
    external reference, then the HFXO against the LFXO with
    efr32_hfxo_calibrate(). An error of the LFXO goes fully into the HFXO and
    the radio frequency.
  - EFR32_NO_INIT: optional, default FALSE. TRUE skips the chip and clock
    initialization, for a program started by another one (non-secure world).
  - Define SL_TRUSTZONE_SECURE in the Makefile (UDEFS); it is also the
    default in cmparams.h. Do not define
    SL_TRUSTZONE_NONSECURE together with DMA: the LDMA cannot access secure
    peripherals through their non-secure addresses.
  - Flash wait states are NOT set manually: EFR32_MSC_READCTRL_MODE is
    derived from EFR32_SYSCLK (WS0 <= 40 MHz at EM01 = 1V1, <= 20 MHz at 1V0,
    else WS1) and programmed into MSC->READCTRL at boot and by
    halClockSwitchMode(). #error if WS0 is selected above these limits. Override only via
    EFR32_MSC_READCTRL_MODE if you really know better.
  - EFR32_HFRCOEM23_ENABLED: whether HFRCOEM23 may keep HCLK alive in
    EM2/EM3.
  - System tick source: SYSTICKv2 (SYSRTC0, 32-bit, LF clock, EM2/EM3/EM4)
    is the platform default; SYSTICKv1 (core SysTick) is selected with
    EFR32_USE_SYSTICKV1=yes in the Makefile. LETIMER0 is not used as a
    tick (stays free for LETIMERv1/GPT); BURTC is the calendar only.

How to check all projects at once:

    cd <repo>/src
    for d in $(find ChibiOS-Contrib/demos/SILABS ChibiOS-Contrib/testhal/SILABS \
                    application -name Makefile | xargs -n1 dirname | sort -u); do
      make -C "$d" -j8 > /tmp/bo.log 2>&1 && echo "OK   $d" || { echo "FAIL $d"; grep -E 'error:|#error' /tmp/bo.log | head -3; }
    done

(Latest audit, 2027-01-01: all 38 and
application/EFR32FG23-SMARTMETER build OK. Previously broken demos fixed:
RT-EFR32FG23B010F512-BRD2600A — chconf.h CH_CFG_SAFETY_CHECK_HOOK, halconf.h
bumped to VER_9_1, Makefile uses contrib hal.mk + streams.mk;
RT-EFR32FG14P-SLWSTK6061B — startup mk gecko SDK paths, halconf VER_9_1,
chconf hook, FG14P port de-emlib'ed (raw CMU registers, escape hatch).)

Note: application/ is a git repository of its own; commit changes of its
mcuconf.h files there when the port contract changes.

Rules for port/LLD code (SILABS):
  - NO emlib in os/hal/ports/SILABS (EFR32FG14P, EFR32FG23, LLD/*): raw
    register access only, using the device headers from
    ext/gecko_sdk/platform/Device/SiliconLabs/<family>/Include and the
    system_efr32*.c from .../Source (CMSIS-style device support, allowed).
    The only exception is LLD/EFR32FG23/RAILv1, which wraps the Gecko RAIL
    library (sl_rail_*), not emlib.
  - The radio interrupts use the kernel and therefore need a priority that
    the kernel can mask. RAIL does not set one, rail_lld_init() does it with
    EFR32_RAIL_IRQ_PRIORITY (mcuconf.h, default 3). Before 2027-01-01 it was
    0, which stopped the kernel sporadically ("SV#8") under load.
  - When adding a new LLD driver under LLD/EFR32FG23/, add the matching
    EFR32_HAS_* / capability macros to EFR32FG23/efr32_registry.h so the
    port documents the real hardware (counts per ext/gecko_sdk device
    header *_COUNT macros) and drivers can #if on them.
  - The cli low-power hooks (cli_clock_users, cli_pm_lowpower_name,
    cli_pm_point_blocks_lowpower, cli_pm_lowpower_allowed,
    cli_pm_lowpower_enter_once) are implemented in efr32_clocks.c because
    they wrap the port-private clock consumer registry; the actual EM2
    entry lives in hal_lld.c as efr32_enter_em2(). To override them from
    the application (e.g. enter EM3 instead), define
    EFR32_CLI_PM_HOOKS_IN_APP in the project's mcuconf.h and provide the
    cli_* hooks in the application; the registry queries
    (efr32_clock_consumers, efr32_clock_pt_blocks_em2, efr32_em2_allowed)
    and efr32_enter_em2() are public for exactly that.
