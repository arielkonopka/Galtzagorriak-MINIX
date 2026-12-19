# Biltegia game rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
HG	= ../../../src/lib/biltegia
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HG)

test: test_biltegia
	./test_biltegia

test_biltegia: test_biltegia.c $(HG)/biltegiacore.c $(HG)/biltegiacore.h
	$(CC) $(CFLAGS) -o $@ test_biltegia.c $(HG)/biltegiacore.c

clean:
	-rm -f test_biltegia

.PHONY: test clean
