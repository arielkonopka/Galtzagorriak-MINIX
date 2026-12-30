# The midi app's note generators (apps/midi/gen.c) on the PC, under ASan
# and UBSan.
#	make test
CC	?= cc
CFLAGS	:= -O1 -g -Wall -Wextra -std=gnu99 -fsanitize=address,undefined \
	   -fno-sanitize-recover=undefined -I../../apps/midi

test: miditest
	./miditest

miditest: miditest.c ../../apps/midi/gen.c ../../apps/midi/gen.h
	$(CC) $(CFLAGS) -o $@ miditest.c ../../apps/midi/gen.c

clean:
	-rm -f miditest

.PHONY: test clean
