# make test: the opcode lists of /dev/spi and /dev/spiprog on the host (a
# host C compiler only; run by tests/host in the `build` CI job).
MROOT	:= ../../..
CC	?= cc
CFLAGS	:= -std=gnu89 -O2 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined
B	:= build

test: $(B)/spioptest
	./$(B)/spioptest

$(B)/spioptest: spioptest.c $(MROOT)/src/kernel/arm/spiop.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ spioptest.c

clean:
	rm -rf $(B)

.PHONY: test clean
