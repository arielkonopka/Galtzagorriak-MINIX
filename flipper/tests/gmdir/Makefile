# Folder chooser core (src/lib/gm/dirrow.c): host unit tests.
CC	?= cc
GM	= ../../../src/lib/gm
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(GM)

test: test_gmdir
	./test_gmdir

test_gmdir: test_gmdir.c $(GM)/dirrow.c $(GM)/gm.h
	$(CC) $(CFLAGS) -o $@ test_gmdir.c

clean:
	-rm -f test_gmdir

.PHONY: test clean
