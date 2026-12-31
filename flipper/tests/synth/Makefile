# The synthesizer (src/lib/synth): host tests, and the demo songs checked.
#   make test              build and run
#   ./render SONG OUT.wav  hear a song on the PC
CC	?= cc
SY	= ../../../src/lib/synth
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined \
	   -fno-sanitize-recover=undefined -g
SONGS	= $(wildcard ../../rootfs/usr/share/synth/*.syn)

test: test_synth render
	./test_synth
	for s in $(SONGS); do ./render $$s /dev/null || exit 1; done

test_synth: test_synth.c $(SY)/synth.c $(SY)/synth.h
	$(CC) $(CFLAGS) -I$(SY) -o $@ test_synth.c $(SY)/synth.c

render: render.c $(SY)/synth.c $(SY)/synth.h
	$(CC) $(CFLAGS) -I$(SY) -o $@ render.c $(SY)/synth.c

clean:
	-rm -f test_synth render

.PHONY: test clean
