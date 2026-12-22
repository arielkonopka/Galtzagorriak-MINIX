# Espaziontzia rules: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
MX	= ../../../src/lib/espaziontzi
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(MX)

test: test_espaziontzi
	./test_espaziontzi

test_espaziontzi: test_espaziontzi.c $(MX)/espaziontzicore.c $(MX)/espaziontzicore.h
	$(CC) $(CFLAGS) -o $@ test_espaziontzi.c $(MX)/espaziontzicore.c

clean:
	-rm -f test_espaziontzi

.PHONY: test clean
