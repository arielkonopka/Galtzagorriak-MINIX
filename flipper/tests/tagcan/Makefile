# make -C tests/tagcan test (#676): the Tag canary app on the PC, its real
# main loop driven through its desktop pipes, `ble` replaced by fakeble.sh:
# a scan, a tag's page, Beep (it beeps, it fails with a reason, it hangs and
# is ended), Beep after Find and Back.
MROOT	:= ../../..
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -std=gnu11 -O1 -g -Wall -Wextra $(SAN)
B	:= build
SRC	:= $(MROOT)/flipper/apps/tagcan/tagcan.c $(MROOT)/flipper/apps/canary/tagwatch.c \
	   $(MROOT)/flipper/apps/canary/follow.c $(MROOT)/src/lib/blescan/blescan.c \
	   $(MROOT)/src/lib/gm/gm.c

# CLK_TCK: the tick of times() on Linux (USER_HZ).
test: $(B)/tagcan $(B)/tctest
	./$(B)/tctest ./$(B)/tagcan

$(B)/tagcan: $(SRC) $(MROOT)/flipper/apps/canary/tagwatch.h fakeble.sh
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -DCLK_TCK=100 -DBEEP_MS=2500UL \
	    -DBLE_PATH='"$(CURDIR)/fakeble.sh"' -I$(MROOT)/flipper/apps/canary \
	    -I$(MROOT)/src/lib/blescan -I$(MROOT)/src/lib/gm -o $@ $(SRC)

$(B)/tctest: tctest.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -o $@ tctest.c

clean:
	rm -rf $(B)

.PHONY: test clean
