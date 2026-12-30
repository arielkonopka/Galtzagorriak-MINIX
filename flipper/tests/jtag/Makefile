# make jtagtest: libjtag (src/lib/jtag, the JTAG/SWD pin search) on the PC
# against a simulated chip: every wiring of a few pins, chains of one to
# three devices, SWD, and pins with nothing behind them.
#
#	make test	build jtagtest with the host compiler and run it
#
# Needs a host C compiler only.  Run by `make jtagtest` (flipper/Makefile)
# and by tests/host, which the `build` CI job runs.
MROOT	:= ../../..
L	:= $(MROOT)/src/lib/jtag
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu89 -O2 -g -Wall -Wextra $(SAN)
B	:= build

test: $(B)/jtagtest
	./$(B)/jtagtest

$(B)/jtagtest: jtagtest.c $(L)/jtag.c $(L)/jtag.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -I$(L) -o $@ jtagtest.c $(L)/jtag.c

clean:
	rm -rf $(B)

.PHONY: test clean
