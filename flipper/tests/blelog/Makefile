# BLE survey log (BLS1): host unit tests.
CC	?= cc
BD	= ../../../src/lib/blelog
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(BD)

test: test_blelog
	./test_blelog

test_blelog: test_blelog.c $(BD)/blelog.c $(BD)/blelog.h
	$(CC) $(CFLAGS) -o $@ test_blelog.c $(BD)/blelog.c

clean:
	-rm -f test_blelog

.PHONY: test clean
