# Harriak game rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
HAR	= ../../../src/lib/harriak
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HAR)

test: test_harriak
	./test_harriak

test_harriak: test_harriak.c $(HAR)/harriakcore.c $(HAR)/harriakcore.h
	$(CC) $(CFLAGS) -o $@ test_harriak.c $(HAR)/harriakcore.c

clean:
	-rm -f test_harriak

.PHONY: test clean
