# The alert of timers and alarms (apps/timed/alert.c) on the PC: it must be
# heard although another program has the screen or the speaker.
#	make test
MROOT	:= ../../..
APP	:= ../../lib/app
CC	?= cc
CFLAGS	:= -O1 -g -Wall -std=gnu99 -Istubs -I../../gui -I$(APP)/include

test: test_alert
	./test_alert

test_alert: test_alert.c ../../apps/timed/alert.c
	$(CC) $(CFLAGS) -o $@ test_alert.c $(APP)/src/*.c

clean:
	-rm -f test_alert

.PHONY: test clean
