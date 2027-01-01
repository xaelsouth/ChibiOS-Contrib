# EFR32FG23 LETIMER0-based system tick (SYSTICKv3), select with
#   EFR32_USE_SYSTICKV3=yes
# Runs in EM2 like SYSTICKv2. For a program that cannot use SYSRTC, such as the
# secure one if SYSRTC belongs to the non-secure world. 16-bit system time.
PLATFORMSRC_CONTRIB += $(CHIBIOS_CONTRIB)/os/hal/ports/SILABS/LLD/EFR32FG23/SYSTICKv3/hal_st_lld.c
PLATFORMINC_CONTRIB += $(CHIBIOS_CONTRIB)/os/hal/ports/SILABS/LLD/EFR32FG23/SYSTICKv3
