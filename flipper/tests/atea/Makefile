# make ateatest (spec ACS.2-ACS.4, T33b): the boot stage core
# (flipper/atea/atea.c, the same C that runs on the chip) on the PC, under
# AddressSanitizer and UBSan, against a flash model that loses power at
# every erase and every double-word write, with a card model.  Needs
# python3's `cryptography` (tools/updatetest.py makes the signed file);
# without it the test is skipped.
#
#	make test [STEP=n]	every n-th cut point only (default 1: all)
MROOT	:= ../../..
L	:= $(MROOT)/src/lib/gzsig
A	:= $(MROOT)/flipper/atea
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu89 -O1 -g -Wall -Wextra $(SAN) -I$(L) -I$(A)
B	:= build
STEP	?= 1
SRC	:= $(L)/sha512.c $(L)/ed25519.c $(L)/gzu.c $(A)/atea.c

test: $(B)/ateatest
	if python3 -I -c 'import cryptography' 2>/dev/null; then \
	  python3 -I $(MROOT)/flipper/tools/updatetest.py -o $(B)/acs1 && \
	  $(B)/ateatest $(B)/acs1 $(STEP) && \
	  $(B)/ateatest $(B)/acs1 $(STEP) container; \
	else echo "ateatest: no python3 cryptography, skipped"; fi

$(B)/ateatest: ateatest.c $(SRC) $(A)/atea.h $(L)/gzsig.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ ateatest.c $(SRC)

clean:
	rm -rf $(B)
