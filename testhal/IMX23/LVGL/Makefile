CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -Wno-unused-function -g

DEMO = ../../../demos/IMX23/RT-IMX23-HELLO
PORT = ../../../os/hal/ports/IMX23/IMX23xx

.PHONY: test clean
test: test_flush
	./test_flush

test_flush: test_flush.c hal.h $(DEMO)/lvgl/imx23_lvgl.c
	$(CC) $(CFLAGS) -fsanitize=address,undefined -ffunction-sections \
	  -Wl,--gc-sections -I. -I$(DEMO)/drivers -I$(PORT) \
	  -I../../../os/various/cli test_flush.c -o $@

clean:
	rm -f test_flush
