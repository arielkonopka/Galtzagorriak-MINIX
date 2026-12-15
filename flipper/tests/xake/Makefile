# Xake (chess) rules and engine: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
HG	= ../../../src/lib/xake
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HG)

test: test_xake
	./test_xake

test_xake: test_xake.c $(HG)/xakecore.c $(HG)/xakecore.h
	$(CC) $(CFLAGS) -o $@ test_xake.c $(HG)/xakecore.c

clean:
	-rm -f test_xake

.PHONY: test clean
