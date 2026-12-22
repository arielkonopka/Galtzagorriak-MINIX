# Matxura rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
MX	= ../../../src/lib/matxura
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(MX)

test: test_matxura
	./test_matxura

test_matxura: test_matxura.c $(MX)/matxuracore.c $(MX)/matxuracore.h
	$(CC) $(CFLAGS) -o $@ test_matxura.c $(MX)/matxuracore.c

clean:
	-rm -f test_matxura

.PHONY: test clean
