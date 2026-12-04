# make -C tests/mkpart test: mkpart's layouts for the first onboarding
# (issue #584) on the PC: its dry run (-n) and -l on a card image, for cards
# of 4 GB to 2 TB, with the Rescue partition in the swap container.
MROOT	:= ../../..
CC	?= cc
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined \
	   -fno-sanitize-recover=undefined -Ishim
B	:= build

test: $(B)/mkpart
	python3 -I mkparttest.py $(B)/mkpart

$(B)/mkpart: $(MROOT)/flipper/cmds/mkpart.c shim/minix/partition.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ $(MROOT)/flipper/cmds/mkpart.c

clean:
	rm -rf $(B)

.PHONY: test clean
