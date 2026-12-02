# Chaos toys (Lorenz, logistic map, life): host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
CH	= ../../../src/lib/chaos
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(CH)

test: test_chaos
	./test_chaos

test_chaos: test_chaos.c $(CH)/chaoscore.c $(CH)/chaoscore.h
	$(CC) $(CFLAGS) -o $@ test_chaos.c $(CH)/chaoscore.c

clean:
	-rm -f test_chaos

.PHONY: test clean
