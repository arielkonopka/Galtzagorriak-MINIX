# sbctl cores: host unit tests (spec task T6, R16.4).
#   make test          build and run them with the host compiler
#   make target-check  the same sources with the ARM compiler, and their size
CC	?= cc
BIO	= ../../../src/lib/bleio
CFLAGS	?= -O1 -g -Wall -Wextra -std=gnu99 -fsanitize=address,undefined -I$(BIO)
ARM	= arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os -std=gnu89 -Wall \
	  -Wextra -Werror -ffreestanding

test: test_sbproto test_sbgatt
	./test_sbproto
	./test_sbgatt

test_sbproto: test_sbproto.c sbproto.c sbproto.h
	$(CC) $(CFLAGS) -o $@ test_sbproto.c sbproto.c

test_sbgatt: test_sbgatt.c sbgatt.c sbgatt.h sbproto.c sbproto.h $(BIO)/bleio.c $(BIO)/bleio.h
	$(CC) $(CFLAGS) -o $@ test_sbgatt.c sbgatt.c sbproto.c $(BIO)/bleio.c

target-check:
	$(ARM) -c sbproto.c -o sbproto.o
	arm-none-eabi-size sbproto.o
	-rm -f sbproto.o

clean:
	-rm -f test_sbproto test_sbgatt sbproto.o

.PHONY: test target-check clean
