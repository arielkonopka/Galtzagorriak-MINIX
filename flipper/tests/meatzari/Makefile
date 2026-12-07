# Meatzari game rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
HG	= ../../../src/lib/meatzari
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HG)

test: test_meatzari
	./test_meatzari

test_meatzari: test_meatzari.c $(HG)/meatzaricore.c $(HG)/meatzaricore.h
	$(CC) $(CFLAGS) -o $@ test_meatzari.c $(HG)/meatzaricore.c

clean:
	-rm -f test_meatzari

.PHONY: test clean
