# Clock skins (lock screen): host unit tests.
CC	?= cc
SD	= ../../../src/lib/skin
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(SD)

test: test_skin
	./test_skin

test_skin: test_skin.c $(SD)/skin.c $(SD)/skin.h
	$(CC) $(CFLAGS) -o $@ test_skin.c $(SD)/skin.c

clean:
	-rm -f test_skin

.PHONY: test clean
