# make -C tests/diskcrypt test: the user-space half of the encrypted /home
# (issue #584) on the PC under AddressSanitizer and UBSan: dcutil (the key
# derivation against hashlib, the backup file, the passphrase generator)
# and dckey against a software model of the kernel's ioctls (dcmodel.c).
MROOT	:= ../../..
L	:= $(MROOT)/src/lib/diskcrypt
U	:= $(MROOT)/src/lib/u2f
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter $(SAN) \
	   -Ishim -I$(MROOT)/include -I$(L) -DHOST
B	:= build
SRC	:= $(L)/dcutil.c $(U)/sha256.c

# -I$(MROOT)/include only for <minix/diskcrypt.h>: the MINIX errno.h and
# friends must not shadow the PC's, so the header is copied.
test: $(B)/dckey $(B)/kdfcli
	python3 -I dctest.py $(B)

$(B)/inc/minix/diskcrypt.h: $(MROOT)/include/minix/diskcrypt.h
	@mkdir -p $(dir $@)
	cp $< $@

CF := -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter $(SAN) \
      -Ishim -I$(B)/inc -I$(L) -DHOST -DDC_MODEL

$(B)/dckey: $(MROOT)/flipper/cmds/dckey.c dcmodel.c dcmodel.h $(SRC) \
	    $(B)/inc/minix/diskcrypt.h
	@mkdir -p $(B)
	$(CC) $(CF) -I. -o $@ $(MROOT)/flipper/cmds/dckey.c dcmodel.c $(SRC)

$(B)/kdfcli: kdfcli.c dcmodel.c dcmodel.h $(SRC) $(B)/inc/minix/diskcrypt.h
	@mkdir -p $(B)
	$(CC) $(CF) -I. -o $@ kdfcli.c dcmodel.c $(SRC)

clean:
	rm -rf $(B)

.PHONY: test clean
