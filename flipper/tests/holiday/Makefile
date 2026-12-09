# Holiday lookup (#493): host unit tests.
CC	?= cc
HD	= ../../../src/lib/holiday
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -fsanitize=address,undefined -g -I$(HD)

test: test_holiday
	./test_holiday

test_holiday: test_holiday.c $(HD)/holiday.c $(HD)/holiday.h
	$(CC) $(CFLAGS) -o $@ test_holiday.c $(HD)/holiday.c

clean:
	-rm -f test_holiday

.PHONY: test clean
