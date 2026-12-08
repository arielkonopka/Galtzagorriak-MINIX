# Galtzagorri pet rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
GZ	= ../../../src/lib/galtz
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(GZ)

test: test_galtz
	./test_galtz

test_galtz: test_galtz.c $(GZ)/galtzcore.c $(GZ)/galtzcore.h
	$(CC) $(CFLAGS) -o $@ test_galtz.c $(GZ)/galtzcore.c

clean:
	-rm -f test_galtz

.PHONY: test clean
