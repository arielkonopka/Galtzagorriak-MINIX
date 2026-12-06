# Hegan game rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
HG	= ../../../src/lib/hegan
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HG)

test: test_hegan
	./test_hegan

test_hegan: test_hegan.c $(HG)/hegancore.c $(HG)/hegancore.h
	$(CC) $(CFLAGS) -o $@ test_hegan.c $(HG)/hegancore.c

clean:
	-rm -f test_hegan

.PHONY: test clean
