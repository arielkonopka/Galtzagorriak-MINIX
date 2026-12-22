# Muinoa artillery rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
MU	= ../../../src/lib/muinoa
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(MU)

test: test_muinoa
	./test_muinoa

test_muinoa: test_muinoa.c $(MU)/muinoacore.c $(MU)/muinoacore.h
	$(CC) $(CFLAGS) -o $@ test_muinoa.c $(MU)/muinoacore.c

clean:
	-rm -f test_muinoa

.PHONY: test clean
