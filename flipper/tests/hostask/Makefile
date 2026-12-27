# make -C tests/hostask test (#733, the question about a new host): the rule of cmds/hostask.h
# on the PC under AddressSanitizer and UBSan.
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra $(SAN)
B	:= build

test: $(B)/hatest
	./$(B)/hatest

$(B)/hatest: hatest.c ../../cmds/hostask.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ hatest.c

clean:
	rm -rf $(B)

.PHONY: test clean
