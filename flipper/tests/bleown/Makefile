# bleown's routing of the Bluetooth stack's events (two owners at once): host unit tests.
CC	?= cc
BD	= ../../../src/lib/bleown
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(BD)

test: test_bleown
	./test_bleown

test_bleown: test_bleown.c $(BD)/bleown.c $(BD)/bleown.h
	$(CC) $(CFLAGS) -o $@ test_bleown.c $(BD)/bleown.c

clean:
	-rm -f test_bleown

.PHONY: test clean
