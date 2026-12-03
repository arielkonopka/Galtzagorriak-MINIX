# test_subghzocode: `subghz ocode` (issue #424 item 4, Nice O-Code)
# host unit test for the CLI glue in flipper/cmds/subghz.c's cmd_ocode().
#
#	make test	build and run it with the host compiler
MROOT	:= ../../..
L	:= $(MROOT)/src/lib/subghz
CC	?= cc
SAN	:= -fsanitize=address,undefined \
	   -fno-sanitize=alignment,shift-base,shift-exponent \
	   -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wno-format $(SAN)
INC	:= -I$(L) -I$(L)/shim -I$(L)/subghz
SRC	:= $(shell find $(L) -name '*.c' -not -path '*/reference/*')
HDR	:= $(shell find $(L) -name '*.h')
VEC	:= ../subghz/vectors
B	:= build

test: $(B)/test_subghzocode
	./$(B)/test_subghzocode $(VEC)

$(B)/test_subghzocode: test_subghzocode.c $(SRC) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(INC) -o $@ test_subghzocode.c $(SRC) -lm

clean:
	rm -rf $(B)

.PHONY: test clean
