# Boot keyboard reports into keys (#642): host unit tests.
CC	?= cc
KD	= ../../../src/lib/kbd
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(KD)

test: test_kbd
	./test_kbd ../../../src/lib/hid/layouts/en-US.kl ../../../src/lib/hid/layouts/de-DE.kl

test_kbd: test_kbd.c $(KD)/bootkbd.c $(KD)/bootkbd.h
	$(CC) $(CFLAGS) -o $@ test_kbd.c $(KD)/bootkbd.c

clean:
	-rm -f test_kbd

.PHONY: test clean
