# test_subghzsave: `subghz rx -o OUT` (issue #424 item 3, Seed capturer)
# host unit test for the CLI glue in flipper/cmds/subghz.c's save_packet().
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

test: $(B)/test_subghzsave
	./$(B)/test_subghzsave $(VEC)

$(B)/test_subghzsave: test_subghzsave.c $(SRC) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(INC) -o $@ test_subghzsave.c $(SRC) -lm

clean:
	rm -rf $(B)

.PHONY: test clean
