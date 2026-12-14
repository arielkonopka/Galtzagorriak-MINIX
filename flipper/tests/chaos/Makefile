# Chaos toys (Lorenz, logistic map, life, fractals): host unit tests, and
# Kaosa's Mandelbrot cursor (gui/kaosui.c with its screen stubbed).
#   make test    build and run them with the host compiler
CC	?= cc
CH	= ../../../src/lib/chaos
GUI	= ../../gui
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(CH)

test: test_chaos test_kaosui
	./test_chaos
	./test_kaosui

test_chaos: test_chaos.c $(CH)/chaoscore.c $(CH)/chaoscore.h
	$(CC) $(CFLAGS) -o $@ test_chaos.c $(CH)/chaoscore.c

test_kaosui: test_kaosui.c $(GUI)/kaosui.c $(GUI)/gui.h $(CH)/chaoscore.c $(CH)/chaoscore.h
	$(CC) $(CFLAGS) -I$(GUI) -o $@ test_kaosui.c $(CH)/chaoscore.c

clean:
	-rm -f test_chaos test_kaosui

.PHONY: test clean
