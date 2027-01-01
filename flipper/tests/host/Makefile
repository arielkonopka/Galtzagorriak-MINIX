# PC tests of kernel code that parses outside input (security reviews,
# docs/security/).  The kernel sources are compiled unchanged with host
# stubs (stubs/), under AddressSanitizer and UBSan.
#
#	make -C tests/host		build and run every test
#
# Needs a host C compiler only (gcc or clang).
MROOT	:= ../../..
CC	?= cc
SAN	:= -fsanitize=address,undefined -fno-sanitize-recover=undefined
CFLAGS	:= -O1 -g -Wall -Wno-unused-function $(SAN)
B	:= build

TESTS	:= parttest usbtest ibemutest icontest wintest desktest settimetest stocktest \
	   spectest pmstattest tztest msctest

all: $(TESTS:%=run-%) run-winfit run-testcmd run-libfuri run-libapp run-native run-lfrfid run-modem run-hid run-subghz run-subghzsave run-subghzocode run-ibkey run-spiop run-hostask run-dht run-jtag run-ir \
     run-mtpd run-gzsig run-atea run-nfc run-radio run-flipperpb run-rpcd run-bled \
     run-music run-synth run-alert run-u2f run-libblk run-blescan run-tagcan run-pgpenc run-canary run-sbctl run-hbscan run-wirefind run-t2tpwd \
     run-hegan run-zarata run-galtz run-chaos run-holiday run-kbd run-meatzari run-biltegia run-muinoa run-espaziontzi run-galtzcity run-xake run-gmdir run-tartest run-testtest run-diskcrypt run-mkpart

# libfuri core (spec R5.1): its own host tests, run here so CI runs them.
run-libfuri:
	$(MAKE) -C $(MROOT)/flipper/lib/furi test

# libapp (spec R7b.4): the timer rules, the notification policy, the spool.
run-libapp:
	$(MAKE) -C $(MROOT)/flipper/lib/app test

# The synthesizer and its demo songs.
run-synth:
	$(MAKE) -C $(MROOT)/flipper/tests/synth test

# The alert of alarms and reminders: heard although something else has the
# screen or the speaker.
run-alert:
	$(MAKE) -C $(MROOT)/flipper/tests/alert test

# Zarata's log format and delay portrait.
run-zarata:
	$(MAKE) -C $(MROOT)/flipper/tests/zarata test

# Hegan's rules (the cave flyer): a cave an autopilot can fly.
run-hegan:
	$(MAKE) -C $(MROOT)/flipper/tests/hegan test

# The folder chooser core and the picker window of libgm (#608), over fake folders.
run-gmdir:
	$(MAKE) -C $(MROOT)/flipper/tests/gmdir test

# The galtzagorri's rules (Passport's pet): limits, use credit, slots, tasks, liking.
run-galtz:
	$(MAKE) -C $(MROOT)/flipper/tests/galtz test

# Meatzari's rules: levels from 300 seeds are all solvable by digging.
# Kaosa's maths (Lorenz, logistic map, life, Mandelbrot and Julia).
run-chaos:
	$(MAKE) -C $(MROOT)/flipper/tests/chaos test

# The lock screen's holidays (#493): Easter offsets, fixed days, the file.
run-holiday:
	$(MAKE) -C $(MROOT)/flipper/tests/holiday test
	$(MAKE) -C $(MROOT)/flipper/tests/skin test

run-kbd:
	$(MAKE) -C $(MROOT)/flipper/tests/kbd test

run-meatzari:
	$(MAKE) -C $(MROOT)/flipper/tests/meatzari test
run-biltegia:
	$(MAKE) -C $(MROOT)/flipper/tests/biltegia test
run-espaziontzi:
	$(MAKE) -C $(MROOT)/flipper/tests/espaziontzi test
run-muinoa:
	$(MAKE) -C $(MROOT)/flipper/tests/muinoa test
run-xake:
	$(MAKE) -C $(MROOT)/flipper/tests/xake test

# libblk (spec 12h, R12.38): frames over swappable memory blocks, against
# a fake block space (make -C tests/libblk).
run-libblk:
	$(MAKE) -C $(MROOT)/flipper/tests/libblk test

# libu2f (issue #420): U2F messages and U2FHID framing (make -C tests/u2f).
run-u2f:
	$(MAKE) -C $(MROOT)/flipper/tests/u2f test

# The Music Player's song parser (issue #420): FMF and RTTTL, a fuzz.
run-music:
	$(MAKE) -C $(MROOT)/flipper/apps/music test

# remind and alarm (spec 7b.1, 7b.2): the log reader, times, the form.
run-native:
	$(MAKE) -C $(MROOT)/flipper/apps/native test
# liblfrfid (spec R9.0.2, AC9.0.1): every Unleashed LF RFID protocol round
# trip, encoder -> edges -> decoders (make lfrfidtest).
run-lfrfid:
	$(MAKE) -C $(MROOT)/flipper/tests/lfrfid test
# libibkey (spec R6.7 part 3b): the Unleashed Cyfral and Metakom iButton
# protocols, every key round trip (make ibkeytest).
run-ibkey:
	$(MAKE) -C $(MROOT)/flipper/tests/ibkey test

# /dev/spi and /dev/spiprog: the opcode lists (src/kernel/arm/spiop.c).
run-spiop:
	$(MAKE) -C $(MROOT)/flipper/tests/spiop test
# libjtag: the JTAG/SWD pin search (make jtagtest).
run-jtag:
	$(MAKE) -C $(MROOT)/flipper/tests/jtag test

# libdht (issue #358): the AM2301/DHT21/DHT22 frame decoder (make dhttest).
run-dht:
	$(MAKE) -C $(MROOT)/flipper/tests/dht test
# libmodem (spec section P, ACP.1, ACP.2): data modems between two
# Flippers; the lossy-channel, line-code, legal and fuzz tests (make modemtest).
run-modem:
	$(MAKE) -C $(MROOT)/flipper/tests/modem test
# libhid (spec R11.3.2): layouts, all printable ASCII round trip in US and
# DE, UTF-8, the report builders (make hidtest).
run-hid:
	$(MAKE) -C $(MROOT)/flipper/tests/hid test
# libsubghz (Phase 9, issue #302): the Unleashed Sub-GHz protocols; every
# RAW capture of the Unleashed unit tests, encoder round trips, a fuzz
# (make subghztest).
run-subghz:
	$(MAKE) -C $(MROOT)/flipper/tests/subghz test
# `subghz rx -o OUT` (issue #424 item 3, Seed capturer): the save_packet()
# glue in flipper/cmds/subghz.c, against a real vectors/ capture.
run-subghzsave:
	$(MAKE) -C $(MROOT)/flipper/tests/subghzsave test
# `subghz ocode` (issue #424 item 4, Nice O-Code): cmd_ocode()'s glue in
# flipper/cmds/subghz.c, against vectors/nice_flor_s_raw.sub.
run-subghzocode:
	$(MAKE) -C $(MROOT)/flipper/tests/subghzocode test
# libir (Phase 7, issue #389): the stock infrared codecs against the stock
# .irtest vectors, .ir files round trip (make irtest).
run-ir:
	$(MAKE) -C $(MROOT)/flipper/tests/infrared test

# The question about a new Bluetooth host (#733): who is asked, light, keys.
run-hostask:
	$(MAKE) -C $(MROOT)/flipper/tests/hostask test

# mtpd (spec R10.4, T29a): tools/mtphost.py against the PC build on a
# pipe, then a short libFuzzer run of the container parser (AC10.4.6;
# needs clang, skipped without it; the PR runs it for an hour).
run-mtpd:
	$(MAKE) -C $(MROOT)/flipper/mtpd test
	if command -v clang >/dev/null; then \
	  $(MAKE) -C $(MROOT)/flipper/mtpd fuzz FUZZTIME=60; \
	else echo "mtpd fuzz: no clang, skipped"; fi

# The encrypted /home's user-space half (issue #584): key derivation, the
# backup file, the passphrase generator, dckey against a model of the ioctls.
run-diskcrypt:
	$(MAKE) -C $(MROOT)/flipper/tests/diskcrypt test

# mkpart's layouts for the first onboarding, the Rescue partition included.
run-mkpart:
	$(MAKE) -C $(MROOT)/flipper/tests/mkpart test

# libnfc (Phase 14, #387): Crypto-1, the streaming key dictionary, the
# MIFARE Classic reader authentication and the dictionary attack against a
# software card model (make nfctest).
run-nfc:
	$(MAKE) -C $(MROOT)/flipper/tests/nfc test

# gzsig (spec RS.4, ACS.1, T33a part 2): the update file's verifier
# (make gzsigtest); a flipped bit at every 3rd byte here, every byte there.
# libradio and radio-fetch.py (T30a, spec R16.0, R2b.1a).
run-radio:
	$(MAKE) -C $(MROOT)/flipper/tests/radio test

# libflipperpb (#388): the stock RPC protobuf against golden frames.
run-flipperpb:
	$(MAKE) -C $(MROOT)/flipper/tests/flipperpb test

# the rpcd core (#388, R15.5, R15.7): fake platform, golden frames.
run-rpcd:
	$(MAKE) -C $(MROOT)/flipper/tests/rpcd test

# bled GATT serial service (#388): fake controller, rpcd behind it.
run-bled:
	$(MAKE) -C $(MROOT)/flipper/tests/bled test

# BLE scanner core and command (#388): golden HCI frames, a recorded stream.
run-blescan:
	$(MAKE) -C $(MROOT)/flipper/tests/blescan test

# Tag canary (#676): the app's loop with a stand-in ble.
run-tagcan:
	$(MAKE) -C $(MROOT)/flipper/tests/tagcan test

# pgpenc (user request 2026-11-25): gpg decrypts what the command writes.
run-pgpenc:
	$(MAKE) -C $(MROOT)/flipper/tests/pgpenc test

# The canary cores (T35): beacons, gpio rules, jamming alarm, tracker following.
run-canary:
	$(MAKE) -C $(MROOT)/flipper/apps/canary test

# sbctl: the protocol core and the GATT client (scripted controller).
run-sbctl:
	$(MAKE) -C $(MROOT)/flipper/apps/sbctl test

# hbscan: the discovery parsers of the Haier BLE explorer.
run-hbscan:
	$(MAKE) -C $(MROOT)/flipper/apps/hbscan test

# wirefind cores: 50 Hz Goertzel, RFID detune, RF noise sweep.
run-wirefind:
	$(MAKE) -C $(MROOT)/flipper/apps/wirefind test

# NFC password copier: password rules (dictionary first).
run-t2tpwd:
	$(MAKE) -C $(MROOT)/flipper/tests/t2tpwd test

run-gzsig:
	$(MAKE) -C $(MROOT)/flipper/tests/gzsig test STEP=3

# atea (T33b): the boot stage core against a flash that loses power at every
# erase and double-word write (every 37th cut point here, all with STEP=1).
run-atea:
	$(MAKE) -C $(MROOT)/flipper/tests/atea test STEP=37

# test(1) (src/commands/simple/test.c, #118): the POSIX file tests.
run-testcmd: $(B)/testcmd testcmd.sh
	sh testcmd.sh $(B)/testcmd

$(B)/testcmd: $(MROOT)/src/commands/simple/test.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-unused-result '-D_PROTOTYPE(f,a)=f a' $< -o $@

# tar(1) against headers without a null (review of the original code).
run-tartest: $(B)/tartest tartest.sh
	sh tartest.sh $(B)/tartest

# MINIX's <tar.h> alone (the header block), not the rest of its include/.
# No bounds check on array types: tar reads magic[TMAGLEN], the first byte
# of the next field of the same header block, on purpose.
$(B)/tartest: $(MROOT)/src/commands/simple/tar.c $(MROOT)/include/tar.h
	@mkdir -p $(B)/tarinc
	cp $(MROOT)/include/tar.h $(B)/tarinc/tar.h
	$(CC) $(CFLAGS) -fno-sanitize=bounds -w -std=gnu89 -I$(B)/tarinc \
		-include stdlib.h -include string.h -include unistd.h \
		-Dftime32_t='unsigned int' '-D_PROTOTYPE(f,a)=f a' $< -o $@

# test(1), which is also the shell's built-in test and [.
run-testtest: $(B)/testtest testtest.py
	python3 -I testtest.py $(B)/testtest

$(B)/testtest: $(MROOT)/src/commands/simple/test.c
	$(CC) $(CFLAGS) -w -std=gnu89 '-D_PROTOTYPE(f,a)=f a' $< -o $@

run-%: $(B)/%
	./$<

# drvlib.c: copied next to its stub headers, so that its "kernel.h" is
# the stub one; <ibm/partition.h> is the real one.
$(B)/drvlib.c: $(MROOT)/src/kernel/drvlib.c $(MROOT)/src/kernel/drvlib.h
	@mkdir -p $(B)/ibm
	cp $(MROOT)/src/kernel/drvlib.c $(MROOT)/src/kernel/drvlib.h $(B)/
	cp $(MROOT)/include/ibm/partition.h $(B)/ibm/

# (its "can't read partition table" messages go to t_quiet: thousands)
$(B)/drvlib.o: $(B)/drvlib.c stubs/*.h
	$(CC) $(CFLAGS) -DT_QUIET -Istubs -I$(B) -c $< -o $@

$(B)/parttest: parttest.c $(B)/drvlib.o stubs/*.h
	$(CC) $(CFLAGS) -Istubs -I$(B) parttest.c $(B)/drvlib.o -o $@

# usb.c: the PRIMASK save/restore is ARM assembly, compiled out (T_ASM).
USBINC	:= -Istubs/usb -I$(MROOT)/flipper/vendor/libusb_stm32/inc \
	   -DSTM32WB55xx -DUSBD_SOF_DISABLED
$(B)/usb.c: $(MROOT)/flipper/hal/flipper/usb.c
	@mkdir -p $(B)
	sed -e 's/__asm volatile/T_ASM/' -e 's/uint32_t primask;/uint32_t primask = 0;/' $< > $@

$(B)/usbtest: usbtest.c $(B)/usb.c stubs/usb/*.h \
		$(MROOT)/flipper/vendor/libusb_stm32/src/usbd_core.c
	$(CC) $(CFLAGS) $(USBINC) -D'T_ASM(...)=((void) 0)' usbtest.c \
	    $(B)/usb.c $(MROOT)/flipper/vendor/libusb_stm32/src/usbd_core.c -o $@

# ibemu.c: the Dallas key's 1-Wire slave (R6.7 part 3), included whole.
$(B)/ibemutest: ibemutest.c $(MROOT)/src/kernel/arm/ibemu.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-old-style-definition ibemutest.c -o $@

# appline.c: the launcher's /etc/apps lines and icons (R5.6a, T21a).
$(B)/icontest: icontest.c $(MROOT)/flipper/gui/appline.c $(MROOT)/flipper/gui/appline.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) icontest.c $(MROOT)/flipper/gui/appline.c -o $@

# The launcher's Stock style (R5.6b, AC5.7): launcher_stock.c against the
# stock menu.c and submenu as ported into libfuri, from the same entries.
FURI	:= $(MROOT)/flipper/lib/furi
FURI_SRC := $(FURI)/src/thread.c $(FURI)/src/sync.c $(FURI)/src/timer.c \
	    $(FURI)/src/record.c $(FURI)/src/string.c $(FURI)/src/check.c \
	    $(FURI)/src/fdwait.c $(FURI)/src/port_host.c \
	    $(wildcard $(FURI)/src/gui/*.c $(FURI)/src/gui/modules/*.c \
	    $(FURI)/src/gui/modules/widget_elements/*.c) $(wildcard $(FURI)/u8g2/*.c)
$(B)/stocktest: stocktest.c $(MROOT)/flipper/gui/gui.c $(MROOT)/flipper/gui/launcher_stock.c \
		$(MROOT)/flipper/gui/appline.c $(FURI_SRC)
	@mkdir -p $(B)
	$(CC) -O1 -g -Wall -Wno-unused-function -Wno-unused-parameter -std=gnu11 $(SAN) \
	    -DFURI_HOST -I$(FURI)/include -I$(FURI)/include/gui \
	    -I$(FURI)/include/gui/modules -I$(FURI)/u8g2 -I$(FURI)/src/gui -I$(FURI) \
	    -I$(MROOT)/flipper/hal/common stocktest.c \
	    $(MROOT)/flipper/gui/launcher_stock.c $(MROOT)/flipper/gui/appline.c \
	    $(FURI_SRC) -lpthread -o $@

# specmath.c: the Spectrum app's steps, scale, zoom and greys (issue #157).
$(B)/spectest: spectest.c $(MROOT)/flipper/gui/specmath.c $(MROOT)/flipper/gui/specmath.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wextra spectest.c $(MROOT)/flipper/gui/specmath.c -o $@

# usbdrive's protocol (R10.3): SCSI over Bulk-Only Transport, hostile host.
$(B)/msctest: msctest.c $(MROOT)/flipper/cmds/msc.c $(MROOT)/flipper/cmds/msc.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wextra -I$(MROOT)/flipper/cmds msctest.c \
	    $(MROOT)/flipper/cmds/msc.c -o $@

# winrec.c and libgm: the window records of spec K.8 (T23b).
$(B)/wintest: wintest.c $(MROOT)/flipper/gui/winrec.c $(MROOT)/flipper/gui/winrec.h \
		$(MROOT)/src/lib/gm/gm.c $(MROOT)/src/lib/gm/gm.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) wintest.c $(MROOT)/flipper/gui/winrec.c \
	    $(MROOT)/src/lib/gm/gm.c -o $@

# The GPIO app itself, with events on fd 3: every page must fit the desktop
# (its first window grew past the string pool: "bad window").
$(B)/winfit: winfit.c $(MROOT)/flipper/gui/winrec.c $(MROOT)/flipper/gui/winrec.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) winfit.c $(MROOT)/flipper/gui/winrec.c -o $@
$(B)/gpioui: $(MROOT)/flipper/gui/gpioui.c $(MROOT)/flipper/gui/runwin.c \
		$(MROOT)/src/lib/gm/gm.c $(MROOT)/src/lib/gm/gm.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -I$(MROOT)/src/lib/gm $(MROOT)/flipper/gui/gpioui.c \
	    $(MROOT)/flipper/gui/runwin.c $(MROOT)/src/lib/gm/gm.c -o $@
run-winfit: $(B)/winfit $(B)/gpioui
	printf 'ok\tmain\tsens\nback\tsens\nok\tmain\tjtag\nback\tjt\nok\tmain\tv5\nback\tnote\nok\tmain\tuart\n' \
	    >$(B)/gpio.ev
	$(B)/gpioui 3<$(B)/gpio.ev 4>$(B)/gpio.rec
	$(B)/winfit <$(B)/gpio.rec

# desktop.c: the desktop's module records, /var/run/gui (spec K.3, K.6, T23a).
$(B)/desktest: desktest.c $(MROOT)/flipper/gui/desktop.c $(MROOT)/flipper/gui/desktop.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) desktest.c $(MROOT)/flipper/gui/desktop.c -o $@
# settings time and about (spec K.7, T24b, T24d): the zone table, /etc/TZ,
# local time from a rule, the About rows, a group's file.
SETDIR	:= $(MROOT)/src/commands/settings
SETSRC	:= zones.c afmt.c conf.c groups.c display.c sound.c led.c power.c
$(B)/settimetest: settimetest.c $(SETSRC:%=$(SETDIR)/%) $(SETDIR)/zones.h \
		$(MROOT)/flipper/rootfs/usr/share/zones \
		$(SETDIR)/afmt.h $(SETDIR)/sgroup.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-unused-result \
	    -DTZ_SRC='"$(MROOT)/flipper/rootfs/usr/share/zones"' \
	    settimetest.c $(SETSRC:%=$(SETDIR)/%) -o $@

# The libc's time zone code (src/lib/ansi/tzcode.c, in the shared libc, and
# the per-program misc.c, gmtime.c, localtime.c, mktime.c) against the PC's
# C library, for every rule of /usr/share/zones.  The MINIX functions get
# other names, so both libraries are in the program.
TZDIR	:= $(MROOT)/src/lib/ansi
TZSRC	:= tzcode.c misc.c gmtime.c localtime.c mktime.c
TZREN	:= -Dgmtime=gz_gmtime -Dlocaltime=gz_localtime -Dmktime=gz_mktime \
	   -Dtzname=gz_tzname -D_tzset=gz_tzset -D_tz=gz_tz -D_br_time=gz_br_time
$(B)/tz_%.o: $(TZDIR)/%.c $(TZDIR)/loc_time.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(TZREN) -c $< -o $@
$(B)/tztest: tztest.c $(TZSRC:%.c=$(B)/tz_%.o) \
		$(MROOT)/flipper/rootfs/usr/share/zones
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -DTZ_SRC='"$(MROOT)/flipper/rootfs/usr/share/zones"' \
	    tztest.c $(TZSRC:%.c=$(B)/tz_%.o) -o $@

# pmstat.h: the Stop2 counters of /dev/power (T14b, R6.8, #284).
$(B)/pmstattest: pmstattest.c $(MROOT)/src/kernel/pmstat.h stubs/kernel.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) pmstattest.c -o $@

clean:
	rm -rf $(B)

.PHONY: all clean run-libfuri run-libapp run-native run-lfrfid run-modem run-hid run-subghz run-ir

# Galtzagorriak: the world of Warsaw, the dice, the fights, the gifts.
run-galtzcity:
	$(MAKE) -C $(MROOT)/flipper/tests/galtzcity test
