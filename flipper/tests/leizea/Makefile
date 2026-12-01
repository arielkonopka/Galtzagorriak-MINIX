# Leizea roguelike rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
LZ	= ../../../src/lib/leizea
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(LZ)

test: test_leizea
	./test_leizea

test_leizea: test_leizea.c $(LZ)/leizeacore.c $(LZ)/leizeacore.h
	$(CC) $(CFLAGS) -o $@ test_leizea.c $(LZ)/leizeacore.c

clean:
	-rm -f test_leizea

.PHONY: test clean
