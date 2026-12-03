# make subghztest (spec Phase 9, AC9.1; issue #302): libsubghz
# (src/lib/subghz, the Unleashed Sub-GHz protocols) on the PC: every
# RAW capture of the Unleashed unit tests (vectors/) decoded against
# decode.txt, the stock random-capture count, encoder -> decoder round
# trips for every protocol with an encoder, and a decoder fuzz, all under
# AddressSanitizer and UBSan.
#
#	make test	build subghztest with the host compiler and run it
#	make golden	rewrite decode.txt from the library; look at the diff
#			before keeping it
#
# Needs a host C compiler only.  Run by `make subghztest` (flipper/Makefile)
# and by tests/host, which the `build` CI job runs.
MROOT	:= ../../..
L	:= $(MROOT)/src/lib/subghz
CC	?= cc
# -fno-sanitize=alignment: Unleashed reads keys through casts at any byte;
# the Cortex-M4 does unaligned LDR (CCR.UNALIGN_TRP clear, as stock).
# -fno-sanitize=shift-base,shift-exponent: it shifts into the sign bit and
# by the bit count (data << 64 when a key is 64 bits), which GCC and the
# ARM compiler define on the Flipper (an LSL by 64 gives 0, as the code
# expects); the result is masked afterwards.
SAN	:= -fsanitize=address,undefined \
	   -fno-sanitize=alignment,shift-base,shift-exponent \
	   -fno-sanitize-recover=undefined
# -Wno-format: Unleashed passes uint32_t to %lX (right on the Flipper,
# where uint32_t is unsigned long); the shim's printf reads %l as 32 bits.
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wno-format $(SAN)
INC	:= -I$(L) -I$(L)/shim -I$(L)/subghz
# the library as shipped; subghz/reference/ holds the C files of the
# table protocols (sgtab), for sgdiff only
SRC	:= $(shell find $(L) -name '*.c' -not -path '*/reference/*')
HDR	:= $(shell find $(L) -name '*.h')
REFSRC	:= $(filter-out $(L)/sgtab/%,$(SRC)) $(wildcard $(L)/subghz/reference/*.c)
B	:= build

test: $(B)/subghztest sgdiff
	./$(B)/subghztest vectors decode.txt

# sgdiff (sgdiff.c): the table protocols against the C files they replaced
sgdiff: $(B)/sgdiff-ref $(B)/sgdiff-new
	python3 $(MROOT)/flipper/tools/sgtabc.py --check $(L)/sgtab/protocols.sgt \
		$(L)/sgtab/sgtab_gen.c $(L)/sgtab/sgtab_gen.h
	python3 $(MROOT)/flipper/tools/sgtabc.py --edges $(L)/sgtab/protocols.sgt > $(B)/edges.txt
	./$(B)/sgdiff-ref -g $(B)/stream.bin $(B)/edges.txt
	./$(B)/sgdiff-ref vectors $(B)/stream.bin > $(B)/trace-ref.txt
	./$(B)/sgdiff-new vectors $(B)/stream.bin > $(B)/trace-new.txt
	@if cmp -s $(B)/trace-ref.txt $(B)/trace-new.txt; then \
		echo "sgdiff: $$(wc -l < $(B)/trace-ref.txt) trace lines, table protocols identical"; \
	else diff $(B)/trace-ref.txt $(B)/trace-new.txt | head -40; \
		echo "sgdiff: the table protocols differ from their C files"; exit 1; fi

$(B)/sgdiff-ref: sgdiff.c $(REFSRC) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -DSGTAB_REFERENCE $(INC) -I$(L)/subghz/protocols -o $@ sgdiff.c $(REFSRC) -lm

$(B)/sgdiff-new: sgdiff.c $(SRC) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(INC) -o $@ sgdiff.c $(SRC) -lm

$(B)/subghztest: subghztest.c $(SRC) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(INC) -o $@ subghztest.c $(SRC) -lm

golden: $(B)/subghztest
	./$(B)/subghztest -g vectors > decode.txt

clean:
	rm -rf $(B)

.PHONY: test golden clean sgdiff
