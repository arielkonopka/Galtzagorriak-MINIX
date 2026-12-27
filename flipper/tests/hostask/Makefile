# make -C tests/hostask test (#733, the question about a new host): the rule of cmds/hostask.h
# on the PC under AddressSanitizer and UBSan; the screen's side (gui/askhost.h
# and updask -b, with a file as the LCD).
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra $(SAN)
B	:= build

test: $(B)/hatest $(B)/uatest
	./$(B)/hatest
	./$(B)/uatest

$(B)/hatest: hatest.c ../../cmds/hostask.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ hatest.c

# MINIX's headers last: only <minix/fg.h> comes from there
$(B)/uatest: uatest.c ../../gui/updask.c ../../gui/askhost.h ../../gui/gui.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-format-overflow -I../../../src/lib/cardlog \
		-idirafter ../../../include -o $@ uatest.c

clean:
	rm -rf $(B)

.PHONY: test clean
