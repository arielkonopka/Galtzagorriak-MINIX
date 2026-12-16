# Zarata (radio noise toy): host unit tests.
#   make test    build and run them with the host compiler
CC	?= cc
ZR	= ../../../src/lib/zarata
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(ZR)

test: test_zarata test_gatt
	./test_zarata
	./test_gatt

test_zarata: test_zarata.c $(ZR)/zaratacore.c $(ZR)/zaratacore.h
	$(CC) $(CFLAGS) -o $@ test_zarata.c $(ZR)/zaratacore.c

test_gatt: test_gatt.c $(ZR)/zaratagatt.c $(ZR)/zaratagatt.h $(ZR)/zaratacore.c $(ZR)/zaratacore.h
	$(CC) $(CFLAGS) -o $@ test_gatt.c $(ZR)/zaratagatt.c $(ZR)/zaratacore.c

clean:
	-rm -f test_zarata test_gatt

.PHONY: test clean
