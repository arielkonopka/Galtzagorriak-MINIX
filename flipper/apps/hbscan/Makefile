# hbscan host tests (parsers of hbgatt.c).  make test
CC	?= cc
CFLAGS	?= -O1 -g -Wall -Wextra -std=gnu99 -fsanitize=address,undefined -I../sbctl -I../../../src/lib/bleio
ARM	= arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os -std=gnu89 -Wall \
	  -Wextra -Werror -ffreestanding -I../sbctl

test: test_hbgatt
	./test_hbgatt

test_hbgatt: test_hbgatt.c hbgatt.c hbgatt.h ../sbctl/sbgatt.h ../sbctl/sbgatt.c
	$(CC) $(CFLAGS) -o $@ test_hbgatt.c hbgatt.c ../sbctl/sbgatt.c ../sbctl/sbproto.c ../../../src/lib/bleio/bleio.c

target-check:
	$(ARM) -c hbgatt.c -o hbgatt.o
	arm-none-eabi-size hbgatt.o
	-rm -f hbgatt.o

clean:
	-rm -f test_hbgatt hbgatt.o

.PHONY: test target-check clean
