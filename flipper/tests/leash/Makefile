# make -C tests/leash test (#550, the phone leash): the rule of cmds/leash.h
# on the PC under AddressSanitizer and UBSan.
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra $(SAN)
B	:= build

test: $(B)/lshtest
	./$(B)/lshtest

$(B)/lshtest: lshtest.c ../../cmds/leash.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ lshtest.c

clean:
	rm -rf $(B)

.PHONY: test clean
