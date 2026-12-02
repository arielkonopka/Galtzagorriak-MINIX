# Sprite library: host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
SPR	= ../../../src/lib/sprite
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(SPR)

test: test_sprite
	./test_sprite

test_sprite: test_sprite.c $(SPR)/sprite.c $(SPR)/sprite.h
	$(CC) $(CFLAGS) -o $@ test_sprite.c $(SPR)/sprite.c

clean:
	-rm -f test_sprite

.PHONY: test clean
