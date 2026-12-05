CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g

.PHONY: test clean
test: test_rndis test_rndis_composite test_rndis_msc test_lwip_routes test_usb_msc test_usb_msc_disabled test_usb_lld
	./test_rndis
	./test_rndis_composite
	./test_rndis_msc
	./test_lwip_routes
	./test_usb_msc
	./test_usb_msc_disabled
	./test_usb_lld

test_rndis: test_rndis.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_rndis.c ../../../os/various/devices_lib/usb_net/usb_rndis.h
	$(CC) $(CFLAGS) -I. test_rndis.c -o $@

test_rndis_composite: test_rndis.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_rndis.c ../../../os/various/devices_lib/usb_net/usb_rndis.h
	$(CC) $(CFLAGS) -DUSB_RNDIS_USE_SERIAL=1 -DHAL_USE_SERIAL_USB=1 -I. test_rndis.c -o $@

test_rndis_msc: test_rndis_msc.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_rndis.c ../../../os/various/devices_lib/usb_net/usb_rndis.h
	$(CC) $(CFLAGS) -I. test_rndis_msc.c -o $@

test_lwip_routes: test_lwip_routes.c ../../../demos/IMX23/RT-IMX23-HELLO/lwip_start.c ../../../demos/IMX23/RT-IMX23-HELLO/lwip_start.h
	$(CC) $(CFLAGS) -I../../../../ChibiOS/os/rt/include -I../../../../ChibiOS/os/hal/include -I../../../../ChibiOS/ext/lwip/src/include test_lwip_routes.c -o $@

test_usb_msc: test_usb_msc.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_msc.c ../../../os/various/devices_lib/usb_net/usb_msc.h
	$(CC) $(CFLAGS) -DUSB_RNDIS_USE_MSC=1 -I. test_usb_msc.c -o $@

test_usb_msc_disabled: test_usb_msc.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_msc.c ../../../os/various/devices_lib/usb_net/usb_msc.h
	$(CC) $(CFLAGS) -I. test_usb_msc.c -o $@

test_usb_lld: test_usb_lld.c hal.h hal_usb.h ../../../os/hal/ports/IMX23/IMX23xx/hal_usb_lld.c ../../../os/hal/ports/IMX23/IMX23xx/hal_usb_lld.h
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections -I. -I../../../os/hal/ports/IMX23/IMX23xx test_usb_lld.c -o $@

clean:
	rm -f test_rndis test_rndis_composite test_rndis_msc test_lwip_routes test_usb_msc test_usb_msc_disabled test_usb_lld
