# MINIX 2.0.0 for ARM Cortex-M: C library, kernel, boot servers, user
# programs and the root file system image.  Included by Makefile.
#
#   make minix          kernel + MM + FS + INIT -> build/<board>/minix/minix.bin
#   make minix-run      run in QEMU (BOARD=qemu), disk = build/qemu/minix/disk.img
#   make minix-flash    flash the Flipper (BOARD=flipper, DFU mode)
#   make disk           root file system image (MINIX V2) for SD card / QEMU

MROOT	:= ..
COMMA	:= ,
NM	:= $(CROSS)nm
AR	:= $(CROSS)ar
GCCINC	:= $(shell $(CC) -print-file-name=include)
MB	:= $(BUILD)/minix

# K&R C from 1996: compile as gnu89, signed chars like ACK on the PC, and
# define the word-size symbols ACK predefines.
MCFLAGS	:= $(ARCH) -std=gnu89 -Os -g -fsigned-char -ffreestanding -fno-common \
	   -fno-strict-aliasing \
	   -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections \
	   -nostdinc -I$(MROOT)/include -I$(MB)/gen -isystem $(GCCINC) \
	   -Ihal -Ihal/common -DMACHINE=FLIPPER $(filter -DBOARD_FLIPPER -DBOARD_QEMU,$(CFLAGS)) \
	   -D_EM_WSIZE=4 -D_EM_PSIZE=4 -D_EM_LSIZE=4 -D__minix=1 \
	   -Wall -Wno-parentheses -Wno-unused -Wno-implicit-int \
	   -Wno-missing-braces -Wno-char-subscripts -Wno-pointer-sign \
	   -Wno-old-style-definition -Wno-dangling-else \
	   -Werror=return-type -Werror=pointer-compare -Werror=address \
	   -Werror=implicit-function-declaration \
	   -Wno-format -Wno-uninitialized -Wno-maybe-uninitialized \
	   -Wno-stringop-overflow	# FS passes "." for char[NAME_MAX]; reads stop at NUL
MCFLAGS	+= $(if $(LATTRACE),-DLATTRACE=1)
MCFLAGS	+= $(if $(WRAPTEST),-DREALTIME_WRAP=$(if $(filter 1,$(WRAPTEST)),10,$(WRAPTEST)))
MLDFLAGS := $(ARCH) -nostdlib -nostartfiles -Wl,--gc-sections \
	    -Wl,--no-warn-rwx-segments

#############################################################################
# C library
#############################################################################
LIBDIRS	:= ansi posix other stdio syslib math
# sort: wildcard's order follows the locale, and the link order with it
LIBC_SRC := $(foreach d,$(LIBDIRS),$(sort $(wildcard $(MROOT)/src/lib/$(d)/*.c))) \
	    $(MROOT)/src/lib/fphook/fltpr.c $(MROOT)/src/lib/fphook/strtod.c
# memcpy/memmove/memset: Cortex-M4 assembly (arm/rts/memops.S) instead of
# the byte-at-a-time C versions; the kernel uses them too.
LIBC_SRC := $(filter-out $(addprefix $(MROOT)/src/lib/ansi/,memcpy.c memmove.c \
		memset.c),$(LIBC_SRC))
LIBC_RTS := _sendrec.S setjmp.S __sigreturn.S brksize.S memops.S _vfork.S
LIBC_OBJ := $(LIBC_SRC:$(MROOT)/src/lib/%.c=$(MB)/libc/%.o) \
	    $(LIBC_RTS:%=$(MB)/libc/arm/%.o) $(MB)/libc/syscall_aliases.o
LIBCFLAGS := $(MCFLAGS) -D_MINIX -D_POSIX_SOURCE -I$(MROOT)/src

$(MB)/libc/%.o: $(MROOT)/src/lib/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(LIBCFLAGS) -MMD -MP -c $< -o $@
$(MB)/libc/arm/%.o: $(MROOT)/src/lib/arm/rts/%
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -c $< -o $@
# ARM versions of the src/lib/syscall/*.s name aliases (foo -> _foo).
$(MB)/libc/syscall_aliases.S: tools/genaliases.py \
		$(wildcard $(MROOT)/src/lib/syscall/*.s)
	@mkdir -p $(dir $@)
	python3 -I tools/genaliases.py $(MROOT)/src/lib/syscall $@
$(MB)/libc/syscall_aliases.o: $(MB)/libc/syscall_aliases.S
	$(CC) $(MCFLAGS) -c $< -o $@

$(MB)/libc.a: $(LIBC_OBJ)
	rm -f $@
	@$(AR) rcs $@ $^
	@echo "  libc.a: $(words $^) objects"

# User programs are position-independent (ld/user-pic.ld): data only through
# the GOT with r9 as its base, so a program's text can run in place from
# flash (installed there, finst.c) and serve every process.  Their C library is
# built a second time that way; kernel and servers keep the plain one.
PICFLAGS := -fpic -msingle-pic-base -mpic-register=r9 \
	    -mno-pic-data-is-text-relative
# LTOFLAG is set for the objects of LTOPROGS only (below): UCFLAGS is
# expanded when a recipe runs.
UCFLAGS	= $(LIBCFLAGS) $(PICFLAGS) $(LTOFLAG)
# Link-time optimisation for the largest programs of the flash set (#494,
# measured 2026-12-07): the program's own objects only, the libraries stay
# as they are (the shared libc with LTO loses errno and environ).  Each of
# the first four drops below a 4 KB page boundary: subghz -5.1 KB, rfid -4.0,
# nfc -1.0, infrared -0.8 = 16 KB of the installed region.  Not alarm and
# remind: their GOT (RAM) grows by 1.3 KB.  The objects are fat
# (-ffat-lto-objects), so another program may link them without LTO.  The
# scenes of Galtzagorriak run from the card: there it is RAM, 1 to 2 KB each
# (2026-12-31), and the walk needs its 48 KB in one piece.
LTOPROGS = subghz rfid nfc infrared $(LOTIPROGS)
lto_ld	= $(if $(filter $(1),$(LTOPROGS)),-flto $(LIBCFLAGS) $(PICFLAGS))
# R5.7: code that uses the FPU (float in hardware; double stays in software,
# the FPU is single precision).  softfp keeps the soft-float calling
# convention, so it links with the one libc.  The kernel saves such a
# process's FP registers on its own stack (+136 B of stack, no other RAM).
# Such a program must not use vfork: the child would run over the
# parent's saved S16-S31.  Link it with $(UFPLDFLAGS) (vfork becomes fork).
UFPFLAGS := -mfpu=fpv4-sp-d16 -mfloat-abi=softfp
UFPLDFLAGS := -Wl,--defsym=vfork=fork -Wl,--defsym=_vfork=fork
LIBCP_OBJ := $(LIBC_OBJ:$(MB)/libc/%=$(MB)/libcp/%)
$(MB)/libcp/%.o: $(MROOT)/src/lib/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/libcp/arm/%.o: $(MROOT)/src/lib/arm/rts/%
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) $(PICFLAGS) -c $< -o $@
$(MB)/libcp/syscall_aliases.o: $(MB)/libc/syscall_aliases.S
	$(CC) $(MCFLAGS) $(PICFLAGS) -c $< -o $@
$(MB)/libc-pic.a: $(LIBCP_OBJ)
	$(AR) rcs $@.new $^ && mv -f $@.new $@
	@echo "  libc-pic.a: $(words $^) objects"
$(MB)/user/crtso.o: $(MROOT)/src/lib/arm/rts/crtso.S
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) $(PICFLAGS) -c $< -o $@

# The shared C library in flash (spec Phase 2b, R2b.9; <minix/shlibc.h>,
# tools/mkshlibc.py).  The libc-pic objects are linked once, at
# SHLIBC_BASE (after the 188 KB of atea and the system image, in minix.bin), and programs
# call them through 12-byte stubs and the entry table, whose order is
# frozen in libc.exports (append only; spec J.3).  Members whose
# per-process data is big (password and group files, mtab, crypt,
# the time zone code, the float conversion tables, regexp, math) stay
# static, linked into the programs that use them, together with every
# member that needs one of them.  SHLIBC=0: every program static, as before.
SHLIBC	?= 1
SHL	:= $(MB)/shlibc
SHF	:= $(MB)/shfuri
SHG	:= $(MB)/shgui
SHB	:= $(MB)/shble
# Without the shared libc nothing is shared: libgui's code goes into each
# GUI program (GUIPROGS) as it did.
GUI_LINK := $(if $(filter 1,$(SHLIBC)),,$(MB)/cmd/gui/gui.o)
BLE_LINK := $(if $(filter 1,$(SHLIBC)),,$(MB)/blescan/blescan.o)
SHLIBC_BASE := $(if $(filter flipper,$(BOARD)),0x0802F000,0x0002F000)
SHLIBC_STATIC := getgrent getpwent mtab crypt misc ext_comp \
	   getttyent ctermid cuserid getlogin getpass popen fsversion \
	   setlocale localeconv regexp regsub printk difftime hypot \
	   asctime ctime ecvt localtime mktime strftime tzset ttyslot \
	   asynchio termcap lock tmpnam tmpfile ttyname system execlp itoa \
	   peekpoke putenv freopen cfopen strtok qsort rand \
	   lrand getopt gmtime bread blk tmnames
SHLIBC_GCC := __aeabi_uldivmod __aeabi_ldivmod	# R2d.4: once, here
# libgcc's soft float (single and double: add, sub, mul, single div,
# compares, conversions), which rfid, subghz, infrared and others
# each carried (3.5 KB); no data, so no RAM.  One name per libgcc member.
SHLIBC_GCC += __aeabi_dadd __aeabi_fadd __aeabi_dmul __aeabi_fmul \
	   __aeabi_dcmpeq __aeabi_fcmpeq __aeabi_f2iz __aeabi_f2uiz \
	   __aeabi_d2uiz __aeabi_d2ulz __aeabi_fdiv
LIBCP_STATIC := $(filter $(MB)/libcp/math/%.o \
	   $(foreach m,$(SHLIBC_STATIC),%/$(m).o),$(LIBCP_OBJ))
# _brksize: the library has its own (tab.S), which crtso-sh sets to _end.
LIBCP_SHARED := $(filter-out $(LIBCP_STATIC) %/brksize.S.o,$(LIBCP_OBJ))
$(SHL)/tab.S: libc.exports tools/mkshlibc.py $(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	python3 -I tools/mkshlibc.py tab $< $@
$(SHL)/tab.o: $(SHL)/tab.S
	$(CC) $(MCFLAGS) -c $< -o $@
# No --gc-sections: every global function of the members is exported.
# The 4x6 font (570 B of const data) once, here: every GUI program and
# libfuri carried a copy; the variable is exported with the others (the
# libc's variables are found in the ELF, see mkshlibc.py) and sits in flash.
$(SHL)/font4x6.o: hal/common/font4x6.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
FONT_SHARED := $(if $(filter 1,$(SHLIBC)),-DGUI_FONT_SHARED)
# libgm (src/lib/gm, spec K.8), the window client of 17 apps (2.4 KB in
# each): once, here; its state is 14 B of the libc area.
$(SHL)/gm.o: $(MROOT)/src/lib/gm/gm.c $(MROOT)/src/lib/gm/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -fno-merge-constants -MMD -MP -c $< -o $@
# (SHLIBC=0: each program links its own copy, as before)
GM_O	:= $(if $(filter 1,$(SHLIBC)),,$(MB)/gm/gm.o)
GM_WIN_O := $(if $(filter 1,$(SHLIBC)),,$(MB)/cmd/win/lib/gm.o)
GM_SET_O := $(if $(filter 1,$(SHLIBC)),,$(MB)/cmd/settings/gm.o)
$(SHL)/libc.elf: $(SHL)/tab.o $(LIBCP_SHARED) $(SHL)/font4x6.o $(SHL)/gm.o \
		ld/shlibc.ld
	@echo "  LD $@"
	@$(CC) $(ARCH) -nostdlib -nostartfiles -Wl,--no-warn-rwx-segments \
	   -Wl,-q -Wl,--defsym=SHLIBC_BASE=$(SHLIBC_BASE) -Tld/shlibc.ld \
	   -Wl,-Map=$@.map $(SHL)/tab.o $(LIBCP_SHARED) $(SHL)/font4x6.o \
	   $(SHL)/gm.o $(SHLIBC_GCC:%=-Wl,-u,%) -lgcc -o $@
$(SHL)/libc.bin $(SHL)/libc.json $(SHL)/stubs.S $(SHL)/shlibc-syms.ld &: \
		$(SHL)/libc.elf libc.exports tools/mkshlibc.py
	python3 -I tools/mkshlibc.py image $< libc.exports $(SHL)/libc.bin \
	   $(SHL)/libc.json $(SHL)/stubs.S $(SHL)/shlibc-syms.ld \
	   --name SHLIBC --slot 0 --max 0x9000
$(SHL)/stubs.o: $(SHL)/stubs.S
	$(CC) $(MCFLAGS) -c $< -o $@
$(MB)/libc-static.a: $(LIBCP_STATIC) minix.mk
	$(AR) rcs $@.new $^ && mv -f $@.new $@
$(MB)/user/crtso-sh.o: $(MROOT)/src/lib/arm/rts/crtso.S
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) $(PICFLAGS) -DSHLIBC -c $< -o $@
.PHONY: shlibc
shlibc: $(SHL)/libc.bin

#############################################################################
# Kernel
#############################################################################
KDIR	:= $(MROOT)/src/kernel
KSRC	:= main.c proc.c system.c clock.c table.c memory.c tty.c driver.c \
	   drvlib.c misc.c arm/klib.c arm/cons.c arm/shadow.c arm/nodev.c \
	   arm/disk.c arm/dcrypt.c arm/flipdev.c arm/lat.c arm/mpx.S arm/flip.S
# The build id (spec J.2): gzbuild.h, rewritten only when it changes.
GZBUILD	:= $(MB)/gen/gzbuild.h
.PHONY: gzbuild-check
$(GZBUILD): gzbuild-check
	@mkdir -p $(dir $@)
	@python3 -I tools/gzbuild.py $@
GZ_RELEASE = $(shell sed -n 's/.*define GZ_RELEASE[^"]*"\(.*\)".*/\1/p' \
		$(MROOT)/include/minix/gzversion.h)
KOBJ	:= $(KSRC:%=$(MB)/kernel/%.o) \
	   $(filter-out %/main.o %/string.o,$(HAL_SRC:%.c=$(BUILD)/%.o))
# (string routines come from libc.a: memops.S, ansi/memcmp.c, strlen.c)
# The system image must end before libc.bin (172 KB, --sys-max): the kernel,
# the HAL, MM and FS are compiled without the second scheduling pass, which
# only reorders instructions and picks longer encodings (about 600 B here).
SYSOPT	:= -fno-schedule-insns2
$(KOBJ): MCFLAGS += $(SYSOPT)
$(KOBJ): CFLAGS += $(SYSOPT)
$(MB)/mm/%.o: MCFLAGS += $(SYSOPT)
$(MB)/fs/%.o: MCFLAGS += $(SYSOPT)
# The device task also without the loop optimizers (about 250 B): its loops
# are timed by counters and timers, not by how fast they run.
$(MB)/kernel/arm/flipdev.c.o: MCFLAGS += -fno-tree-loop-optimize \
	-fno-move-loop-invariants

$(MB)/kernel/%.o: $(KDIR)/%
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -I$(KDIR) -MMD -MP -c $< -o $@

$(MB)/kernel.elf: $(KOBJ) $(MB)/libc.a ld/$(BOARD).ld ld/sections.ld
	$(CC) $(MLDFLAGS) -Lld -Tld/$(BOARD).ld -Wl,-Map=$(MB)/kernel.map \
	   $(KOBJ) $(MB)/libc.a -lgcc -o $@
	$(SIZE) $@

# Boot screen (shown from kernel start until the launcher takes the LCD).
# splash.c and the preview are in git; `make splash` makes them again after a
# change of the picture.  A normal build must not write into the source tree:
# a changed file there puts "-dirty" into the build id.
SPLASH_ART  := art/galtzagorri-boot.png
SPLASH_OPTS := --ready --bubble "Ongi etorri Galtzagorriak!" \
	   --bye "Agur, Galtzagorriak!" \
	   --label "MINIX@77,20,0"
.PHONY: splash
splash:
	python3 -I tools/mksplash.py $(SPLASH_ART) hal/common/splash.c $(SPLASH_OPTS) \
	   --preview art/splash-preview.png

#############################################################################
# Boot servers: MM, FS and INIT.  Each links at the flash and RAM addresses
# that follow the image before it: kernel -> mm -> fs -> init.
#############################################################################
RAM_END		:= 0x20030000
STACK_mm	:= 1024	# stack (+ gap) above bss
STACK_fs	:= 2048
STACK_init	:= 8192	# heap (brk) + stack: stdio, exec arg block
MM_SRC	:= main.c forkexit.c break.c exec.c signal.c alloc.c utility.c \
	   table.c putk.c trace.c getset.c finst.c swap.c blk.c
FS_SRC	:= main.c open.c read.c write.c pipe.c device.c path.c mount.c \
	   link.c super.c inode.c cache.c cache2.c filedes.c stadir.c \
	   protect.c time.c lock.c misc.c utility.c table.c putk.c poll.c
next_sym = $$($(NM) $(1) | awk '$$3 == "$(2)" { print "0x" $$1 }')

$(MB)/mm/%.o: $(MROOT)/src/mm/%
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -MMD -MP -c $< -o $@
$(MB)/fs/%.o: $(MROOT)/src/fs/%
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -MMD -MP -c $< -o $@
$(MB)/m2/%.o: m2/%.c
	@mkdir -p $(dir $@)
	$(CC) $(LIBCFLAGS) -MMD -MP -c $< -o $@

$(MB)/srv/%/bootimg.o: $(MROOT)/src/lib/arm/rts/bootimg.S minix.mk
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -DIMAGE_NAME='"$(shell echo $* | tr a-z A-Z)"' \
	   -DSTACK_SIZE=$(STACK_$*) -c $< -o $@
$(MB)/srv/crtso.o: $(MROOT)/src/lib/arm/rts/crtso.S
	@mkdir -p $(dir $@)
	$(CC) $(MCFLAGS) -c $< -o $@

$(MB)/srv/exit.o: srv/exit.c
	@mkdir -p $(dir $@)
	$(CC) $(LIBCFLAGS) -c $< -o $@

srv_head = $(MB)/srv/$(1)/bootimg.o $(MB)/srv/crtso.o $(MB)/srv/exit.o
SRV_mm	 = $(call srv_head,mm) $(MM_SRC:%=$(MB)/mm/%.o)
SRV_fs	 = $(call srv_head,fs) $(FS_SRC:%=$(MB)/fs/%.o)
# INIT: the real one (src/tools/init.c), or INIT=m2 for the test INIT that
# runs the milestone-2 checks and exits QEMU.
INIT	?= real
ifeq ($(INIT),m2)
SRV_init = $(MB)/srv/init/bootimg.o $(MB)/srv/crtso.o $(MB)/m2/init.o	# stdio: the libc exit
else
SRV_init = $(call srv_head,init) $(MB)/tools/init.o
endif
$(MB)/tools/%.o: $(MROOT)/src/tools/%.c
	@mkdir -p $(dir $@)
	$(CC) $(LIBCFLAGS) -MMD -MP -c $< -o $@

define link_server
	$(CC) $(MLDFLAGS) \
	   -Wl,--defsym=FLASH_ORG=$(call next_sym,$(2),_next_flash) \
	   -Wl,--defsym=RAM_ORG=$(call next_sym,$(2),_next_ram) \
	   -Wl,--defsym=RAM_END=$(RAM_END) \
	   -Wl,--defsym=STACK_SIZE=$(STACK_$(1)) \
	   -Tld/server.ld -Wl,-Map=$(MB)/$(1).map $(SRV_$(1)) $(MB)/libc.a \
	   -lgcc -o $@
	$(SIZE) $@
endef

$(MB)/mm.elf: $(MB)/kernel.elf $(SRV_mm) $(MB)/libc.a ld/server.ld
	$(call link_server,mm,$(MB)/kernel.elf)
$(MB)/fs.elf: $(MB)/mm.elf $(SRV_fs) $(MB)/libc.a ld/server.ld
	$(call link_server,fs,$(MB)/mm.elf)
# Relink when switching between INIT=real and INIT=m2.
$(MB)/.init-$(INIT):
	@mkdir -p $(MB)
	@rm -f $(MB)/.init-*
	@touch $@
$(MB)/init.elf: $(MB)/fs.elf $(SRV_init) $(MB)/libc.a ld/server.ld $(MB)/.init-$(INIT)
	$(call link_server,init,$(MB)/fs.elf)

# The system image (172 KB at most, --sys-max), then the library slots of
# <minix/shlibc.h> (ABI 7): the shared libc at 188 KB (SHLIBC_BASE, 36 KB at
# most), libfuri + libapp at 224 KB (SHFURI_BASE, 52 KB at most), libble at
# 276 KB (SHBLE_BASE, 4 KB at most, the BLE programs' shared code) and libgui
# at 280 KB (SHGUI_BASE, 8 KB at most); the installed programs start at
# 288 KB (hal_flash_layout(), R2b.1).
# Offsets from the kernel's start: on the Flipper atea (T33b) takes the first
# 16 KB of flash, the system image starts at 0x08004000 and the libraries
# keep their addresses (offsets 16 KB lower).
ifeq ($(BOARD),flipper)
SYS_LIBC := 0x2B000
SYS_FURI := 0x34000
SYS_BLE := 0x41000
SYS_GUI := 0x42000
SYS_LIMIT := 278528
SYS_BASE := 0x08004000
SYS_REGION := 0x44000
else
SYS_LIBC := 0x2F000
SYS_FURI := 0x38000
SYS_BLE := 0x45000
SYS_GUI := 0x46000
SYS_LIMIT := 294912
SYS_BASE := 0
SYS_REGION := 0x48000
endif
$(MB)/minix.bin: $(MB)/kernel.elf $(MB)/mm.elf $(MB)/fs.elf $(MB)/init.elf \
		 tools/mkflash.py $(SHL)/libc.bin $(SHF)/furi.bin \
		 $(SHB)/ble.bin $(SHG)/gui.bin
	python3 -I tools/mkflash.py --sys-max=0x2B000 --libc=$(SYS_LIBC),$(SHL)/libc.bin \
	   --lib=$(SYS_FURI),$(SHF)/furi.bin --lib=$(SYS_BLE),$(SHB)/ble.bin \
	   --lib=$(SYS_GUI),$(SHG)/gui.bin \
	   $(OBJCOPY) $(NM) $@ $(filter %.elf,$^)
	@test $$(stat -c %s $@) -le $(SYS_LIMIT) || \
	   { echo "$@ is over 288 KB: it would overlap the installed programs"; \
	     touch -d @0 $@; exit 1; }

# make base-flash: minix-base.bin = minix.bin with the programs used at boot
# and login built into the installed region (R2b.6, tools/mkbaseflash.py).
# Flash it with DFU like minix.bin, together with the base package or card
# of the same build; /etc/rc binds them at the next boot (pkg bind).
BASE_FLASH := sh launcher getty login cat pkg update mount rfid fsck
# printroot and test left the set with ABI 6 (2026-12-03, 8 KB): printroot
# runs once in /etc/rc, and sh has test and [ built in since #529.
# #494: then what cannot run from RAM or must not wait for the card (the
# radio's subghz, 132 KB) and what runs by itself (alarm, remind, timed).
# From /usr and /lib: /etc/rc binds those after /usr is mounted too.  The
# whole set (348 KB with LTOPROGS and packed on 256 B boundaries by
# mkbaseflash.py, 2026-12-28) must fit the installed
# region with BLE full: 384 KB of
# programs (400 KB with ABI 6; ABI 7, 2026-12-28, gave 16 KB of it to the
# system image), checked by
# mkbaseflash.py.  Those that do not fit run from RAM.
BASE_FLASH += subghz alarm remind timed
# nfc (the user's decision 2026-12-02): 41 KB of text; from RAM it left
# 34 KB free, from here 68 KB.
BASE_FLASH += nfc
# infrared ran from here from 2026-12-02 to 2026-12-28.  It runs from the
# card again (the user's decision 2026-12-28): its 25 KB of text take RAM
# while it runs, and the flash has 36 KB of room instead of 12.  nfc stays:
# from RAM it would not fit next to rpcd.
BASE_FLASH_KB := 384
# fsck: /etc/rc runs it before /usr is mounted (spec N.3), text in place.
# rfid: 46 KB of text with liblfrfid (spec R9.0.1); from here it runs in
# place, instead of from RAM.
$(MB)/minix-sys.bin: $(MB)/minix.bin $(BASE_FLASH:%=$(MB)/bin/%) \
		      tools/mkbaseflash.py $(MB)/rom.img
	python3 -I tools/mkbaseflash.py $< $@ \
	   $(SYS_BASE) $(SYS_REGION) \
	   --limit=$(BASE_FLASH_KB) \
	   --rom=$(MB)/rom.img $(BASE_FLASH:%=$(MB)/bin/%)

# minix-base.bin, the file for DFU at 0x08000000: on the Flipper atea (T33b,
# the boot stage, 16 KB) and then the system image above; on QEMU just the
# system image (no boot stage).  An update file's flash section is
# minix-sys.bin, loaded at 0x08004000: atea itself changes only by DFU.
ifeq ($(BOARD),flipper)
$(MB)/minix-base.bin: $(MB)/atea.bin $(MB)/minix-sys.bin
	cat $^ > $@
else
$(MB)/minix-base.bin: $(MB)/minix-sys.bin
	cp $< $@
endif

ifeq ($(BOARD),flipper)
GZSIG_DIR := $(MROOT)/src/lib/gzsig
GZKEYS := $(MB)/gen/gzkeys.h
# atea: its own link (no libc, no kernel); the trusted keys sit at
# 0x08003F00, 256 bytes before the system image (atea.ld).
ATEA_SRC := atea/atea_hw.c atea/atea.c hal/common/font4x6.c \
	    $(GZSIG_DIR)/sha512.c $(GZSIG_DIR)/ed25519.c $(GZSIG_DIR)/gzu.c
ATEA_OBJ := $(patsubst %.c,$(MB)/atea/%.o,$(notdir $(ATEA_SRC)))
ATEA_CFLAGS := $(ARCH) -std=gnu11 -Os -g -ffreestanding -fno-builtin -fno-common \
	   -fno-tree-loop-distribute-patterns -fno-stack-protector \
	   -ffunction-sections -fdata-sections -Wall -Wextra \
	   -Wno-unused-parameter -DSTM32WB55xx -Ivendor/cmsis_wb \
	   -Ivendor/cmsis_core -Iatea -I$(GZSIG_DIR) -I$(MB)/gen
# make ATEA_CUTTEST=1: a TEST atea that resets itself in the middle of
# flash operations (#572, the device power-cut test; atea_hw.c).  Never
# for a release.  Switching it on or off: rm -r $(MB)/atea first.
ifeq ($(ATEA_CUTTEST),1)
ATEA_CFLAGS += -DATEA_CUTTEST
endif
define ATEA_RULE
$(MB)/atea/$(notdir $(basename $(1))).o: $(1) $(GZKEYS) atea/atea.h \
		$(GZSIG_DIR)/gzsig.h
	@mkdir -p $$(dir $$@)
	@$(CC) $(ATEA_CFLAGS) -MMD -MP -c $$< -o $$@
endef
$(foreach f,$(ATEA_SRC),$(eval $(call ATEA_RULE,$(f))))
-include $(ATEA_OBJ:.o=.d)
$(MB)/atea.elf: $(ATEA_OBJ) atea/atea.ld
	$(CC) $(ARCH) -nostdlib -nostartfiles -Wl,--gc-sections \
	   -Latea -Tatea/atea.ld -Wl,-Map=$(MB)/atea.map -o $@ $(ATEA_OBJ) -lgcc
# 16 KB: the code, the keys at 0x3F00, 0xFF for the rest.
$(MB)/atea.bin: $(MB)/atea.elf
	$(OBJCOPY) -O binary --gap-fill=0xff $< $@.raw
	python3 -I -c "import sys; d=open(sys.argv[1],'rb').read(); \
	  n=16384; assert len(d)<=n, 'atea over 16 KB'; \
	  open(sys.argv[2],'wb').write(d+b'\xff'*(n-len(d)))" $@.raw $@
	@$(SIZE) $<
.PHONY: atea
atea: $(MB)/atea.bin
endif

# The M2 run's image (QEMU): the base set and m2test itself built into the
# installed region, as on the Flipper.  There is no run-time text cache, so
# what is not there runs from RAM, and m2test's 60 KB of text would leave
# none for the programs it starts.  m2/init.c binds them (pkg bind).
$(MB)/minix-m2.bin: $(MB)/minix.bin $(BASE_FLASH:%=$(MB)/bin/%) \
		    $(MB)/bin/m2test tools/mkbaseflash.py $(MB)/rom.img
	python3 -I tools/mkbaseflash.py $< $@ \
	   $(if $(filter flipper,$(BOARD)),0x08000000,0) 0x48000 \
	   --rom=$(MB)/rom.img $(BASE_FLASH:%=$(MB)/bin/%) $(MB)/bin/m2test

# The default settings image (spec L.2): /etc as built, read-only, 32 KB;
# in minix-base.bin after the installed region's directories (/dev/rom).
$(MB)/rom.img: rootfs/rom.proto tools/mkfsimg.py $(wildcard rootfs/etc/*)
	@mkdir -p $(MB)
	python3 -I tools/mkfsimg.py rootfs/rom.proto $@ --root .
.PHONY: base-flash
base-flash: $(MB)/minix-base.bin

#############################################################################
# User programs: position-independent (ld/user-pic.ld, -Wl,-q), converted
# to MINIX a.out (separate I&D) by tools/elf2mnx.py; their text runs from
# flash when installed there (src/mm/finst.c), else from RAM.
#############################################################################
# The shell, the MINIX commands (src/commands/simple, halt) and m2test.
CMDS	:= basename cat chmod chown cksum clr cmp comm cp cut date dd df \
	   dirname du echo ed expand expr factor fgrep find fold getty grep \
	   fsck head id kill login ls mkdir mkfifo mknod mkfs mount od paste \
	   printenv printroot pwd rev rmdir sed sleep sort split strings stty \
	   passwd su sum sync tail tar tee test touch tr tty umount uname uniq update \
	   wc which whoami yes
# Commands written for the port (flipper/cmds).
PORTCMDS := mkpart erase pkg free gpio beep lat ver ir backlight cfcat settings rtc rfid ikey \
	    swapon gmodem guimod jiggle region gzupdate gztree radio blescan pgpenc \
	    peek ble blehid logger devd usbfiles dckey rescuearea homekeep dht blekbd owtemp blezarata blelog bleown spiflash usbdrive usbreader \
	    jtag synth
# setgroup: the settings groups' window app (spec K.7, K.8), below.
SETCMDS	:= setgroup
# The editor (src/commands/mined, T8): EDITOR and VISUAL in /etc/profile.
EDITCMDS := mined
# ZMODEM (src/commands/zmodem): rz.c and sz.c include rbsb.c and zm.c.
ZMODEM	:= rz sz
# Programs for the LCD and buttons (flipper/gui), linked with gui.c.
GUIAPPS	:= launcher info lights console power lfrfid carddet spectrum jamcan infrared bootscreen chargescreen updask
# homelock: the "/home locked" and new-key screens of the encrypted /home (#584)
GUIAPPS	+= homelock
# Harriak, an original falling-block game drawn upright for a Flipper held
# on its side (gui/harriakui.c over src/lib/harriak, host-tested rules).
GUIAPPS	+= harriakui
# Leizea, an original roguelike (gui/leizeaui.c over src/lib/leizea, host-tested
# rules, and src/lib/sprite, the 1-bit sprite blitter shared by the games).
GUIAPPS	+= leizeaui
# Kaosa: Lorenz attractor, logistic map, game of life, Mandelbrot and Julia (gui/kaosui.c over
# src/lib/chaos, host-tested integer maths).
GUIAPPS	+= kaosui
# Hegan, an original cave flyer (gui/heganui.c over src/lib/hegan, host-tested
# rules).
GUIAPPS	+= heganui
# Zarata, the radio-noise toy (gui/zarataui.c over src/lib/zarata, host-tested; reads
# /dev/subghz, records the ZRS1 log).
GUIAPPS	+= zarataui
# Meatzari, an original digging game (gui/meatzariui.c over src/lib/meatzari,
# host-tested rules and level generator, sprites from src/lib/sprite).
GUIAPPS	+= meatzariui
# Biltegia, an original crate-pushing puzzle (gui/biltegiaui.c over src/lib/biltegia,
# host-tested rules and level generator, sprites from src/lib/sprite).
GUIAPPS	+= biltegiaui
# Muinoa, artillery over a hill (gui/muinoaui.c over src/lib/muinoa,
# host-tested integer rules).
GUIAPPS	+= muinoaui
# Espaziontzia, repair the ship in two hours (gui/espaziontziui.c over
# src/lib/espaziontzi, host-tested rules and ship generator).
GUIAPPS	+= espaziontziui
# Xake, chess against a small alpha-beta engine (gui/xakeui.c over src/lib/xake,
# host-tested rules and engine).
GUIAPPS	+= xakeui
# archive (issue #389): a window app (K.8), libgm statically, no gui.c.
WINBASE	:= archive nfc
# Stock app ports part 2 (issue #413): window apps over the commands.
WINBASE	+= subghzui ibuttonui gpioui
# "USB drive" (R10.3): a window over the usbdrive command.
WINBASE	+= usbdiskui
# "USB reader": a window over the usbreader command (card reader, wedge).
WINBASE	+= usbreaderui
# Stock app ports part 5 (issue #424): Snake, a window game (K.8); the game
# loop is src/lib/snake (host-tested).  subrem: the Sub-GHz Remote (maps a
# saved .sub to the pad's buttons, sends via the subghz command).
WINBASE	+= snakeui subrem
# mtpd: files to a PC over MTP (spec R10.4, flipper/mtpd), below.
# rpcd: the stock RPC for the mobile app (spec R15.5, issue #388), below.
DAEMONS	:= mtpd rpcd
UPROGS	:= sh halt m2test $(CMDS) $(PORTCMDS) $(SETCMDS) $(EDITCMDS) $(GUIAPPS) $(WINBASE) \
	   $(DAEMONS)
# libfuri's tests (spec R5.1, R5.2) only on the QEMU image, where m2test
# runs them; furihello and fptest are also in the tests package
# (/usr/tests) on the other boards.
ifeq ($(BOARD),qemu)
UPROGS	+= furitest furihello gmdemo fptest guiflood spinfifo
endif
# Set-uid root programs, and the password helper of crypt(3) in /lib
# (on the root file system, so login works before /usr is mounted).
SUIDPROGS := passwd su guimod blezarata bleown usbdrive usbreader
# Set-gid programs, PROG:GID: infrared opens /dev/ir as group ir (13) when
# the user is in that group, then goes back to its own (AC7.3, issue #389).
SGIDPROGS := infrared:13 nfc:14
sgid_of = $(word 2,$(subst :, ,$(filter $(1):%,$(SGIDPROGS))))
# The residents: programs that run from the boot to the power-off.  Their
# files get the sticky bit (mode 1755), and MM loads them at the top of
# memory, everything else from the bottom, so the free memory between stays
# in one piece (src/mm/exec.c).  timed is not one: it runs, arms the RTC
# alarm and exits (timed 2.6).
RESIDENTPROGS := launcher devd update getty
# guimod (spec K.6, T23a): set-uid root only to write the real uid into a
# desktop record (a FIFO does not say who wrote it); root's rights end
# right after it opens /var/run/gui.
# Programs that hold passwords or keys: a.out flag A_NOSWAP (Secret: yes),
# never swapped to the card in plain mode (spec R12.28).  login runs as
# root without set-uid, so the set-uid rule alone would not cover it.
SECRETPROGS := login passwd su swapsecret blksecret
LIBPROGS := pwdauth
# (rz/sz are buildable - make build/<board>/minix/bin/rz - but not shipped:
# MINIX 2.0's 1990 rz does not get along with today's lrzsz; pkg get and
# tools/flsend use their own CRC-checked transfer instead.)
# Apps: built like commands but shipped as packages (flipper/apps).
APPS	:= hello gmdemo
# Other names of multi-call programs, installed as copies.
ALIASES	:= mv=cp ln=cp cpdir=cp clone=cp [=test reboot=halt chgrp=chown
ALIASES	+= $(addsuffix =cp,rm)
# Stack + heap reserve per program (MINIX chmem).  RAM is ~114 KB for all
# user processes, and a fork needs a second copy of the data, so keep these
# small: default 6 KB (tools/elf2mnx.py), more only where needed.
# Values checked with "free -t on" (MM reports the untouched part of the
# reserve at exit), 2026-11-14: keep at least ~2 KB never used.
CHMEM_sh     := 10240	# echo /bin/* (97 names) uses 5.7 KB, three such globs
			# in one command 9.5 KB (heap in 256 B steps, word lists
			# not copied, 2026-11-16); exec needs no heap
			# (MM gathers argv/envp, mm/exec.c gather())
CHMEM_update := 2048
# gzupdate finish: pkgs() and stale_pkgs()'s opendir + fopen (#658) ran out
# of 8 KB on the device (bad stack pointer, signal 11).
CHMEM_gzupdate := 12288	# check: 4 KB read buffer (heap), verifier 2 KB stack, stdio
CHMEM_gztree := 4096	# 1 KB hash buffer and SHA-512 state on the stack, stdio
CHMEM_tail   := 8192	# reading a pipe it keeps a 4 KB ring
CHMEM_ed     := 20480	# one malloc per line (~24 B of overhead each) plus 3 KB of line
			# buffers on the stack: /etc/rc (6 KB, 150 lines) needs ~13 KB;
			# 10 KB made it die on the device (#496)
CHMEM_sort   := 12288	# mallocs its 8 KB work area
CHMEM_ls     := 12288	# ls -l /bin (83 files) used 7.4 KB
CHMEM_sed    := 10240	# R2a.5: cmds[], labels and the RE pool are malloc'd
# opendir() mallocs a 1 KB DIR per open directory level (and malloc grows
# the heap in 1 KB steps): recursive tools need room for a few levels.
CHMEM_find   := 10240	# 6 KB: "can't read directory" already at /etc
CHMEM_du     := 8192	# 6 KB: did not descend at all
CHMEM_radio  := 8192	# list/add: opendir (1 KB heap), 0.9 KB of buffers, stdio;
			# with 6 KB every image was "no manifest or image"
CHMEM_cp     := 8192	# cpdir /etc: 1.3 KB left of 6 KB (also rm -r, mv)
CHMEM_tar    := 10240	# 6 KB: "cannot getcwd()" at the 2nd level, the
			# subdirectories were left out (setup -H, T27a part 8)
# Small one-shot tools used < 1 KB of the default 6 KB.
SMALLCMDS    := basename dirname echo cat cmp date id kill backlight cfcat \
		mkdir mkfifo mknod pwd rmdir sleep sync test touch tr tty \
		uname whoami yes printenv gpio beep ver rtc
$(foreach c,$(SMALLCMDS),$(eval CHMEM_$(c) := 4096))
CHMEM_settings := 4096	# diff/reset (stdio, opendir's 1 KB DIR), apply at boot
CHMEM_setgroup := 1536	# K.7/K.8 window app, ACK7.4: all stack (no heap, so no
			# MM gap: no malloc, no stdio, no signal handler);
			# deepest About ~0.9 KB (-fstack-usage) + environment
CHMEM_m2test := 16384
CHMEM_fptest := 8192
CHMEM_guiflood := 6144	# #324: all stack (sprintf), a 64 B record
CHMEM_spinfifo := 1024	# #331: EAGAIN spinners, all stack
CHMEM_furitest := 16384	# 3 KB main stack + up to 3 thread stacks of 1 KB + heap
CHMEM_furihello := 12288	# main stack + gui thread 2 KB + heap (Canvas 1.1 KB, views)
CHMEM_mined  := 12288	# T8 follow-up: one malloc per line; ~1.6 B per file byte:
			# files to ~7 KB (~3.5 KB copying all of it); out of memory -> <file>.save
CHMEM_pkg    := 8192	# exec needs heap for the argument block
CHMEM_swapper := 32768	# tests/swapper: a big image (swap, AC12.1)
CHMEM_swapsecret := 32768
CHMEM_swapsmall := 12288	# tests/swapper as a small parked app (AC12.10)
CHMEM_blktest := 3072	# tests/blktest: parent + 2 holders in the 29+27 KB holes QEMU leaves
CHMEM_blksecret := 3072
CHMEM_swaptime := 8192	# tests/swaptime: the timer side
CHMEM_swapwear := 12288	# tests/swapwear: 20 KB of .bss + this: a 32 KB image (AC12.14)
CHMEM_alarmrace := 8192	# tests/alarmrace: 6 small children (#308)
CHMEM_swaptime64 := 65536	# its helper: a 64 KB image to swap (#109)
CHMEM_fsck   := 90112	# spec N.4: fsck_mem (64 KB of maps; less if it does not
			# fit, fsck shrinks its zone window) + 24 KB (stack:
			# ~0.5 KB per directory level, stdio).  Runs at boot
			# from /etc/rc, when the RAM is free; later it may need
			# apps closed first.
CHMEM_subghz := 16384	# every decoder's state (malloc'd once, ~5 KB),
			# key files (<= 4 KB), stdio; the 2 KB frame buffer
			# is bss.  ocode (#424 item 4) allocates the same
			# receiver as rx (feeding one slot directly costs
			# nothing extra) and no RAM bump.
CHMEM_chargescreen := 2048
CHMEM_bootscreen := 2048	# issue #399: stdin 64 B, two 25 B lines, stdio; fsck is running beside it
CHMEM_launcher := 4096
CHMEM_gmdemo := 2560	# K.8 window app: 1 KB of stack (two 128 B buffers),
			# no heap, MM's 1.5 KB gap
CHMEM_console  := 4096
CHMEM_infrared := 8192	# issue #389: the 4 KB frame is bss; heap: libir's
			# decoders and encoders (~0.5 KB), stdio buffers for
			# the remote file (1 KB), opendir's 1 KB DIR; Learn
			# and Debug fork a reader child (a copy of the app)
CHMEM_subghzui := 4096	# issue #413, K.8 window app: opendir's 1 KB DIR,
			# 1 KB of stack (records, two paths); subghz runs
			# as its own process (CHMEM_subghz).  Edit RAW and
			# the Security+ PIN editor (#424) stream a line at a
			# time (two buffers well under 128 B), no bump.  Save
			# a reading (#424) reuses the same path/argv buffers
			# as Read RAW.
CHMEM_ibuttonui := 4096	# as subghzui; ikey is its own process
CHMEM_gpioui := 4096	# as ibuttonui: dht -w is its child (Sensor readout)
CHMEM_snakeui := 3072	# issue #424: the Snake state (SNAKE_MAX points in
			# .bss) plus the records' and event buffers
CHMEM_harriakui := 2048	# all stack but the pit (44 B) and gui.c's frame
			# buffer, which are bss: no malloc, no stdio
CHMEM_leizeaui := 2560	# the cave (about 0.5 KB, .bss) and gui.c's frame buffer
			# (bss); the rest is stack (generating a level, drawing)
CHMEM_heganui := 2048	# the cave (about 0.4 KB, .bss) and gui.c's frame buffer (bss); the
			# rest is stack
CHMEM_zarataui := 5120	# the ring (128 B), the write buffer (256 B), the link (about 0.4 KB) and gui.c's frame buffer (bss);
			# the rest is stack
CHMEM_meatzariui := 2560	# the mine (about 0.7 KB, .bss) and gui.c's frame buffer (bss); the
			# rest is stack (generating a level)
CHMEM_biltegiaui := 2816	# the warehouse (about 0.4 KB, .bss) and gui.c's frame buffer (bss); the
			# rest is stack (generating a level)
CHMEM_muinoaui := 2560	# the field (about 0.2 KB, .bss) and gui.c's frame buffer
			# (bss); the rest is stack
CHMEM_espaziontziui := 3072	# the ship (about 0.2 KB, .bss) and gui.c's frame buffer
			# (bss); the rest is stack (building a ship, the screens)
CHMEM_xakeui := 5120	# the position, the engine's stacks and the game's moves (about 1.6 KB,
			# .bss) and gui.c's frame buffer (bss); the rest is stack (the search
			# recurses up to 16 plies)
CHMEM_kaosui := 2560	# one union of about 0.7 KB (.bss) and gui.c's frame buffer
			# (bss); the rest is stack (a 64-bit logistic column, life's
			# 24-row scratch)
CHMEM_subrem := 4096	# issue #424: opendir's DIR for the map list, two
			# paths, subghz runs as its own process (CHMEM_subghz)
			# and MM's 1.5 KB gap
CHMEM_archive := 4096	# issue #389, K.8 window app: opendir's 1 KB DIR
			# (malloc: MM's 1.5 KB gap back in), 1 KB of stack
			# (two 128 B paths, the record buffers)
CHMEM_nfc := 16384	# issue #412 (AC14.3, <= 35 KB in all): a read's card
			# (nfc_device_t 5.3 KB) and keys found (0.6 KB), the
			# loopback cards (-L, 1.6 KB), stdio for a .nfc file or
			# a dictionary (1 KB each), opendir's 1 KB DIR; all
			# malloc'd while used, freed after
CHMEM_jamcan := 2048	# all stack (no malloc, no stdio) and gui.c's frame buffer
CHMEM_updask := 8192	# #627 (8 KB: with 4 KB opendir()'s 1 KB DIR got ENOMEM and updask
			# never saw a file, found on the device): the 1 KB picture under it, the check's 256 B text, a few paths; the frame buffer is bss; updask -b: the picture, 512 B of a settings file
CHMEM_spectrum := 2048	# issue #157: all stack (no malloc, no stdio, no
			# handler); the frame buffer and the waterfall are bss
CHMEM_rfid     := 12288	# R9.0.6 long FSK/PSK emulation: 8 KB aborted (twoflip); rfid -s: its 4 KB capture ring (R9.0.5); emulate: the protocol dictionary (1.5 KB), a 2 KB
			# pulse buffer and 3 encoder states for the period
			# search; 6 KB aborted with "out of memory" (twoflip)
CHMEM_mtpd     := 2048	# R10.4 (<= 8 KB running, with data + bss):
			# all stack (no heap: its DIR is .bss, no stdio, no
			# handler, so no MM gap); deepest a folder delete
			# (rm_tree's 256 B path) or a move (two paths)
CHMEM_rpcd     := 16384	# issue #388: the session (rpc_state_size(),
			# 6272 B) and nanopb's request strings (a 1 KB ping,
			# a 255 B path) from the heap, stdio, stack
CHMEM_pgpenc   := 12288	# the file is read in 512 B pieces; RSA's five 512 B
			# numbers, the 1.5 KB message context and the key
			# block (3 KB, .bss) with stdio and stack
CHMEM_blescan  := 4096	# issue #388: the table (16 x 40 B), one HCI packet
CHMEM_ble  := 4096	# T30b: two 84 B packets, a 48 B command, no stdio
CHMEM_blelog := 3072	# the survey logger: a 512 B buffer, a 130 B link, 100 B events, no stdio
CHMEM_blekbd := 4096	# #642: 100 B events, a 256 B layout, no stdio
CHMEM_blezarata := 4096	# Zarata's Bluetooth side: 100 B packets, a 140 B link buffer, no stdio
CHMEM_bleown := 2048	# the one reader of /dev/ble: 100 B events, 96 B requests, 4 clients, the routing
			# state (about 70 B) and a 64 B piece of the bonds, no stdio
CHMEM_blehid := 4096	# #540 HID bring-up: 84 B packets, a 70 B update, no stdio
			# (258 B), stdio, stack
CHMEM_usbfiles := 1024	# #572: two ioctls and a 128 B read
CHMEM_usbdrive := 2048	# R10.3: the 1 KB buffer is in .bss
CHMEM_usbdiskui := 4096	# as gpioui: the picker, and usbdrive is its child
CHMEM_usbreader := 2048	# the message buffers and libnfc's state are in .bss
CHMEM_usbreaderui := 4096	# as usbdiskui: usbreader is its child
CHMEM_devd     := 768	# T29b: poll() and wait(), no buffers; the child's
			# exec is mtpd's own CHMEM_mtpd
CHMEM_jiggle   := 768	# R11.3.6: <= 1 KB with data + bss (188 B); all
			# stack: argv, environment and calls (nattest memuse)

SH_SRC	:= sh1.c sh2.c sh3.c sh4.c sh5.c sh6.c
MINED_SRC := mined1.c mined2.c
$(MB)/cmd/mined/%.o: $(MROOT)/src/commands/mined/%
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# The shell without -fdata-sections: its static variables then share GOT
# entries (section anchors), 48 B less RAM per shell process.
$(MB)/cmd/sh/%.o: $(MROOT)/src/commands/sh/%
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -MMD -MP -c $< -o $@
# test and [ built into the shell: the program's own source once more.
$(MB)/cmd/sh/test.o: $(MROOT)/src/commands/simple/test.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -DSH_BUILTIN -MMD -MP -c $< -o $@
$(MB)/cmd/reboot/%.o: $(MROOT)/src/commands/reboot/%
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# libibkey (spec R6.7 part 3b, src/lib/ibkey): Cyfral and Metakom iButton
# keys (Unleashed's line code), linked into ikey.
IBKEY_DIR := $(MROOT)/src/lib/ibkey
$(MB)/ibkey/ibkey.o: $(IBKEY_DIR)/ibkey.c $(IBKEY_DIR)/ibkey.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/ikey.o: cmds/ikey.c $(IBKEY_DIR)/ibkey.h $(MROOT)/include/minix/ibutton.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(IBKEY_DIR) -MMD -MP -c $< -o $@
# libdht (#358, src/lib/dht): the AM2301/DHT21 frame decoder, linked into dht.
DHT_DIR := $(MROOT)/src/lib/dht
$(MB)/dht/dht.o: $(DHT_DIR)/dht.c $(DHT_DIR)/dht.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/owtemp.o: cmds/owtemp.c $(IBKEY_DIR)/ibkey.h $(MROOT)/include/minix/ibutton.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(IBKEY_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/port/dht.o: cmds/dht.c $(DHT_DIR)/dht.h $(MROOT)/include/minix/gpio.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(DHT_DIR) -MMD -MP -c $< -o $@
# libjtag (src/lib/jtag): the JTAG/SWD pin search, linked into jtag.
JTAG_DIR := $(MROOT)/src/lib/jtag
$(MB)/jtag/jtag.o: $(JTAG_DIR)/jtag.c $(JTAG_DIR)/jtag.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/jtag.o: cmds/jtag.c $(JTAG_DIR)/jtag.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(JTAG_DIR) -MMD -MP -c $< -o $@
HID_DIR	:= $(MROOT)/src/lib/hid
$(MB)/cmd/m2test.o: m2/m2test.c $(HID_DIR)/libhid.h $(IBKEY_DIR)/ibkey.h tests/flipperpb/golden.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(HID_DIR) -I$(IBKEY_DIR) -Itests/flipperpb -MMD -MP -c $< -o $@
# libhid (spec R11.3.2, src/lib/hid): text and pointer actions as USB HID
# reports, the stock .kl layouts (US built in), static; m2test types with
# it (R11.3.1), badusb and Teklatua (T28c, T28d) link it too.
$(MB)/hid/hid.o: $(HID_DIR)/hid.c $(HID_DIR)/libhid.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
OBJS_m2test = $(MB)/cmd/m2test.o $(MB)/hid/hid.o $(MB)/ibkey/ibkey.o
# bleio (the way to /dev/ble through bleown, src/lib/bleio) and bleown (the one
# reader of /dev/ble, with its routing src/lib/bleown, host-tested): several
# Bluetooth programs at once.  Every program that talks to the stack links bleio.
BLEIO_DIR  := $(MROOT)/src/lib/bleio
BLEOWN_DIR := $(MROOT)/src/lib/bleown
$(MB)/bleio/bleio.o: $(BLEIO_DIR)/bleio.c $(BLEIO_DIR)/bleio.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/bleio/bleio.win.o: $(BLEIO_DIR)/bleio.c $(BLEIO_DIR)/bleio.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/bleown/bleown.o: $(BLEOWN_DIR)/bleown.c $(BLEOWN_DIR)/bleown.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/bleown.o: CFLAGS_EXTRA = -I$(BLEIO_DIR) -I$(BLEOWN_DIR)
$(MB)/cmd/port/ble.o: CFLAGS_EXTRA = -I$(BLEIO_DIR)

# blekbd (#642): a BLE keyboard as the Flipper's keyboard.  The boot report
# decoder (src/lib/kbd, host-tested), libhid's layouts and sbctl's central
# and GATT client (apps/sbctl/sbgatt.c, sbproto.c for its scan's names).
KBD_DIR	:= $(MROOT)/src/lib/kbd
$(MB)/kbd/bootkbd.o: $(KBD_DIR)/bootkbd.c $(KBD_DIR)/bootkbd.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/kbd/%.o: apps/sbctl/%.c apps/sbctl/sbgatt.h apps/sbctl/sbproto.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/port/blekbd.o: cmds/blekbd.c $(KBD_DIR)/bootkbd.h apps/sbctl/sbgatt.h \
		$(HID_DIR)/libhid.h $(MROOT)/include/minix/fg.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(KBD_DIR) -I$(HID_DIR) -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@

# blelog: the BLE survey logger.  The log format (src/lib/blelog, host-tested)
# and sbctl's /dev/ble client (the objects blekbd builds).
BLELOG_DIR := $(MROOT)/src/lib/blelog
$(MB)/blelog/blelog.o: $(BLELOG_DIR)/blelog.c $(BLELOG_DIR)/blelog.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BLELOG_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/port/blelog.o: cmds/blelog.c $(BLELOG_DIR)/blelog.h apps/sbctl/sbgatt.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BLELOG_DIR) -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@

# spinfifo (#331): processes spinning on EAGAIN, for m2test's L1 check.
OBJS_spinfifo = $(MB)/cmd/spinfifo.o
$(MB)/cmd/spinfifo.o: m2/spinfifo.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# guiflood (#324): ACK.3's four desktop modules, so they are not forks of
# m2test (each needed a copy of m2test's data).
OBJS_guiflood = $(MB)/cmd/guiflood.o
$(MB)/cmd/guiflood.o: m2/guiflood.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# fptest (R5.7): the FPU checks; m2fpu.c and fpregs.S use the FPU.
OBJS_fptest = $(MB)/cmd/fptest.o $(MB)/cmd/m2fpu.o $(MB)/cmd/fpregs.o
$(MB)/cmd/fptest.o: m2/fptest.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/m2fpu.o: m2/m2fpu.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) $(UFPFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/fpregs.o: m2/fpregs.S
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -c $< -o $@
$(MB)/cmd/zmodem/%.o: $(MROOT)/src/commands/zmodem/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -DPOSIX -MMD -MP -c $< -o $@
$(MB)/cmd/port/%.o: cmds/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) $(CFLAGS_EXTRA) -MMD -MP -c $< -o $@
$(MB)/cmd/%.o: $(MROOT)/src/commands/simple/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@

OBJS_sh	 = $(SH_SRC:%=$(MB)/cmd/sh/%.o) $(MB)/cmd/sh/test.o
OBJS_mined = $(MINED_SRC:%=$(MB)/cmd/mined/%.o)
OBJS_halt = $(MB)/cmd/reboot/halt.c.o $(MB)/cmd/reboot/log.c.o
$(foreach c,$(PORTCMDS),$(eval OBJS_$(c) = $(MB)/cmd/port/$(c).o))
# beep -w: libapp's WAV converter, linked in (it is not in the shared library).
$(MB)/cmd/port/beep.o: cmds/beep.c lib/app/include/app.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -Ilib/app/include -MMD -MP -c $< -o $@
OBJS_beep = $(MB)/cmd/port/beep.o $(MB)/app/wav.o
# synth: the four-voice synthesizer (src/lib/synth, tests/synth).
SYNTH_DIR := $(MROOT)/src/lib/synth
SYNTH_SONGS := rootfs/usr/share/synth/bolero.syn
$(MB)/synth/synth.o: $(SYNTH_DIR)/synth.c $(SYNTH_DIR)/synth.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(SYNTH_DIR) -c $< -o $@
$(MB)/cmd/port/synth.o: cmds/synth.c $(SYNTH_DIR)/synth.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(SYNTH_DIR) -MMD -MP -c $< -o $@
OBJS_synth = $(MB)/cmd/port/synth.o $(MB)/synth/synth.o
CHMEM_synth := 16384	# a song of up to 12 KB in the heap
# the Bluetooth programs: bleio (the way to /dev/ble), bleown's routing, above
OBJS_bleown += $(MB)/bleown/bleown.o
OBJS_ble += $(MB)/bleio/bleio.o
OBJS_blehid += $(MB)/bleio/bleio.o
OBJS_blezarata += $(MB)/bleio/bleio.o
# cardlog (#558): one line into /var/log/messages, linked where it logs.
# An explicit rule: a pattern one also matched cardlog.d.o, and make's
# built-in "%: %.o" then linked an ELF over the included cardlog.d.
CARDLOG_DIR := $(MROOT)/src/lib/cardlog
$(MB)/cardlog/cardlog.o: $(CARDLOG_DIR)/cardlog.c $(CARDLOG_DIR)/cardlog.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/logger.o: CFLAGS_EXTRA = -I$(CARDLOG_DIR)
$(MB)/cmd/port/blehid.o: CFLAGS_EXTRA = -I$(CARDLOG_DIR) -I$(BLEIO_DIR)
OBJS_logger += $(MB)/cardlog/cardlog.o
OBJS_blehid += $(MB)/cardlog/cardlog.o
# usbdrive (R10.3): the protocol (msc.c, tests/host msctest) and the line.
$(MB)/cmd/port/msc.o: cmds/msc.c cmds/msc.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/port/usbdrive.o: cmds/msc.h
OBJS_usbdrive += $(MB)/cmd/port/msc.o
# blezarata: Zarata's GATT service over /dev/ble, started by the app (set-uid: /dev/ble is root's)
$(MB)/cmd/port/blezarata.o: CFLAGS_EXTRA = -I$(MROOT)/src/lib/zarata -I$(BLEIO_DIR)
$(MB)/cmd/port/blezarata.o: $(MROOT)/src/lib/zarata/zaratagatt.h
OBJS_blezarata += $(MB)/zarata/zaratagatt.o	# the records' framing (zg_rec_next)
OBJS_ikey += $(MB)/ibkey/ibkey.o	# libibkey (R6.7 part 3b), above
OBJS_dht += $(MB)/dht/dht.o	# libdht (#358), above
OBJS_jtag += $(MB)/jtag/jtag.o	# libjtag, above
OBJS_blekbd += $(MB)/kbd/bootkbd.o $(MB)/hid/hid.o $(MB)/bleio/bleio.o \
	       $(MB)/cmd/port/kbd/sbgatt.o $(MB)/cmd/port/kbd/sbproto.o	# #642
OBJS_blelog += $(MB)/bleio/bleio.o $(MB)/blelog/blelog.o $(MB)/cmd/port/kbd/sbgatt.o $(MB)/cmd/port/kbd/sbproto.o	# the survey logger, above
OBJS_owtemp += $(MB)/ibkey/ibkey.o	# ibd_crc8 (libibkey), above
$(foreach c,$(ZMODEM),$(eval OBJS_$(c) = $(MB)/cmd/zmodem/$(c).o))
$(foreach c,$(GUIAPPS),$(eval OBJS_$(c) = $(MB)/cmd/gui/$(c).o $(GUI_LINK)))
OBJS_launcher += $(MB)/cmd/gui/appline.o $(MB)/cmd/gui/winsrv.o $(MB)/cmd/gui/winrec.o \
		 $(MB)/cmd/gui/desktop.o $(MB)/cmd/gui/launcher_stock.o \
		 $(MB)/cmd/gui/holidayui.o $(MB)/cmd/gui/holiday.o
# the lock screen's holiday (#493): the rule is src/lib/holiday (tests/holiday)
$(MB)/cmd/gui/holiday.o: $(MROOT)/src/lib/holiday/holiday.c $(MROOT)/src/lib/holiday/holiday.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MROOT)/src/lib/holiday -MMD -MP -c $< -o $@
$(MB)/cmd/gui/holidayui.o: UCFLAGS += -I$(MROOT)/src/lib/holiday
# the desk clock's temperature: the AM2301 on pin 2, else the battery
OBJS_launcher += $(MB)/cmd/gui/tempui.o $(MB)/dht/dht.o
$(MB)/cmd/gui/tempui.o: UCFLAGS += -I$(MROOT)/src/lib/dht
# the clock skins (the lock screen's layout files): src/lib/skin (tests/skin)
OBJS_launcher += $(MB)/cmd/gui/skin.o
$(MB)/cmd/gui/skin.o: $(MROOT)/src/lib/skin/skin.c $(MROOT)/src/lib/skin/skin.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MROOT)/src/lib/skin -MMD -MP -c $< -o $@
$(MB)/cmd/gui/winsrv.o: UCFLAGS += -I$(MROOT)/src/lib/skin
# the Spectrum app's steps, scale and zoom (issue #157; tests/host spectest)
OBJS_spectrum += $(MB)/cmd/gui/specmath.o
# the Sub-GHz jamming canary (spec M.2): Spectrum's /dev/subghz line parser
# and the rule of apps/canary/jamdet.c (host-tested in apps/canary)
OBJS_jamcan += $(MB)/cmd/gui/specmath.o $(MB)/canary/jamdet.o
$(MB)/canary/jamdet.o: apps/canary/jamdet.c apps/canary/jamdet.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -Iapps/canary -MMD -MP -c $< -o $@
$(MB)/cmd/gui/jamcan.o: gui/jamcan.c gui/gui.h gui/specmath.h apps/canary/jamdet.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -Iapps/canary -MMD -MP -c $< -o $@
# the Infrared app (issue #389): libir (src/lib/infrared) and the list UI
OBJS_infrared += $(MB)/cmd/gui/ui.o $(LIBIR_OBJ)
# lfrfid on the shared list, message and keyboard screens (issue #413)
OBJS_lfrfid += $(MB)/cmd/gui/ui.o $(GM_O)
# carddet: RFID and NFC taking turns, over rfid and nfc -r (stack only)
OBJS_carddet += $(MB)/cmd/gui/ui.o
# the desktop's module records (spec K.3, K.6): guimod builds them
OBJS_guimod = $(MB)/cmd/port/guimod.o $(MB)/cmd/gui/desktop.o
# Programs linked statically against libc-pic, never the shared libc:
# its per-process area (608 B of GOT and data) alone would break their
# RAM budget.  Only for tiny resident programs that call little of libc.
STATICPROGS := jiggle devd usbfiles
define static_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso.o $(MB)/libc-pic.a \
		ld/user-pic.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -Tld/user-pic.ld -Wl,-Map=$$@.map \
	   $(MB)/user/crtso.o $(call objs_of,$(1)) $(MB)/libc-pic.a -lgcc -o $$@
endef
# jiggle (spec R11.3.6, T28e): a <= 1 KB process.  Static (above): data
# 48 B + bss 140 B (libc's atexit table, errno); one .data/.rodata per
# object (no -fdata-sections, -fno-merge-constants): its strings share
# GOT words.  No malloc, no stdio, no signal handler: no MM gap.
$(MB)/cmd/port/jiggle.o: cmds/jiggle.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -fno-merge-constants -MMD -MP \
	   -c $< -o $@
# devd (T29b): starts mtpd when the PC speaks MTP; the same kind of program.
$(MB)/cmd/port/devd.o: cmds/devd.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -fno-merge-constants -MMD -MP \
	   -c $< -o $@
# usbfiles (#572): the MTP interface on demand; the same kind of program.
$(MB)/cmd/port/usbfiles.o: cmds/usbfiles.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -fno-merge-constants -MMD -MP \
	   -c $< -o $@
# mtpd (spec R10.4, T29a): the MTP container parser and operations
# (mtpcore.c), the files (mtpfs.c: handles = inode numbers, the parent
# ring), the stream transport for tests (mtpfd.c); the same sources build
# on the PC (make -C mtpd test, fuzz).  No stdio, no malloc but
# opendir's DIR, no signal handler.  One .data/.bss/.rodata per object
# (as the window apps, WIN_CFLAGS): its statics share GOT words.
MTPD_SRC := mtpd mtpcore mtpfs mtpfd
$(MB)/cmd/mtpd/%.o: mtpd/%.c mtpd/mtp.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -fno-data-sections -fno-merge-constants -MMD -MP \
	   -c $< -o $@
OBJS_mtpd = $(MTPD_SRC:%=$(MB)/cmd/mtpd/%.o) $(MB)/cardlog/cardlog.o
$(MB)/cmd/mtpd/mtpd.o: UCFLAGS += -I$(CARDLOG_DIR)
# rpcd (spec R15.5, R15.7; issue #388): the core (src/lib/rpcd), the stock
# protobuf (src/lib/flipperpb) and nanopb, built as C11 (nanopb needs
# <stdint.h>/<stdbool.h>: GCC's freestanding ones, through -isystem
# $(GCCINC)); the MINIX platform part is cmds/rpcd.c.  The same core runs
# on the PC (make -C tests/rpcd test).
NPB_DIR	:= $(MROOT)/src/lib/nanopb
FPB_DIR	:= $(MROOT)/src/lib/flipperpb
RPC_DIR	:= $(MROOT)/src/lib/rpcd
RPC_CFLAGS := $(UCFLAGS) -std=gnu11 -DPB_ENABLE_MALLOC -I$(NPB_DIR) \
	   -I$(FPB_DIR) -I$(FPB_DIR)/gen -I$(RPC_DIR)
FPB_GEN	:= $(notdir $(basename $(wildcard $(FPB_DIR)/gen/*.pb.c)))
$(MB)/rpcd/npb/%.o: $(NPB_DIR)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(RPC_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/rpcd/fpb/%.o: $(FPB_DIR)/gen/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(RPC_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/rpcd/core.o: $(RPC_DIR)/rpcd.c $(RPC_DIR)/rpcd.h
	@mkdir -p $(dir $@)
	@$(CC) $(RPC_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/rpcd/main.o: cmds/rpcd.c $(RPC_DIR)/rpcd.h
	@mkdir -p $(dir $@)
	@$(CC) $(RPC_CFLAGS) -MMD -MP -c $< -o $@
OBJS_rpcd = $(MB)/rpcd/main.o $(MB)/rpcd/core.o \
	   $(patsubst %,$(MB)/rpcd/npb/%.o,pb_common pb_decode pb_encode) \
	   $(FPB_GEN:%=$(MB)/rpcd/fpb/%.o)
# libblk (spec 12h, R12.38, src/lib/blk): frames over the swappable memory
# blocks of <blk.h>.  Static, one object: no malloc, no stdio, no data.
BLK_DIR	:= $(MROOT)/src/lib/blk
$(MB)/blk/libblk.o: $(BLK_DIR)/libblk.c $(MROOT)/include/libblk.h \
		$(MROOT)/include/blk.h $(MROOT)/include/minix/blk.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# libgm (spec K.8, src/lib/gm): window apps describe their screens, the
# launcher draws them (gui/winsrv.c).  Static, one object: no malloc, no
# stdio; programs link it with --gc-sections.
GM_DIR	:= $(MROOT)/src/lib/gm
$(MB)/gm/gm.o: $(GM_DIR)/gm.c $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/archive.o: gui/archive.c $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GM_DIR) -MMD -MP -c $< -o $@
OBJS_archive = $(MB)/cmd/gui/archive.o $(GM_O)
# issue #413: the window apps over subghz, ikey and gpio (gui/runwin.c:
# the command's output on a pipe, live)
$(MB)/cmd/gui/runwin.o $(MB)/cmd/gui/subghzui.o $(MB)/cmd/gui/ibuttonui.o \
		$(MB)/cmd/gui/gpioui.o $(MB)/cmd/gui/usbdiskui.o $(MB)/cmd/gui/usbreaderui.o: $(MB)/cmd/gui/%.o: gui/%.c \
		gui/runwin.h $(GM_DIR)/gm.h $(IBKEY_DIR)/ibkey.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GM_DIR) -I$(IBKEY_DIR) -MMD -MP -c $< -o $@
OBJS_subghzui = $(MB)/cmd/gui/subghzui.o $(MB)/cmd/gui/runwin.o $(GM_O)
OBJS_ibuttonui = $(MB)/cmd/gui/ibuttonui.o $(MB)/cmd/gui/runwin.o $(GM_O) \
	$(MB)/ibkey/ibkey.o	# the Dallas family table (libibkey)
OBJS_gpioui = $(MB)/cmd/gui/gpioui.o $(MB)/cmd/gui/runwin.o $(GM_O)
OBJS_usbdiskui = $(MB)/cmd/gui/usbdiskui.o $(MB)/cmd/gui/runwin.o $(GM_O)
OBJS_usbreaderui = $(MB)/cmd/gui/usbreaderui.o $(MB)/cmd/gui/runwin.o $(GM_O)
# issue #424: Snake (gui/snakeui.c over src/lib/snake) and the Sub-GHz
# Remote (gui/subrem.c, maps a .sub to the pad's buttons and runs the
# subghz command through runwin.c).
SNAKE_DIR := $(MROOT)/src/lib/snake
$(MB)/snake/snakecore.o: $(SNAKE_DIR)/snakecore.c $(SNAKE_DIR)/snakecore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(SNAKE_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/snakeui.o: gui/snakeui.c $(GM_DIR)/gm.h $(SNAKE_DIR)/snakecore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GM_DIR) -I$(SNAKE_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/subrem.o: gui/subrem.c gui/runwin.h $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GM_DIR) -MMD -MP -c $< -o $@
HARRIAK_DIR := $(MROOT)/src/lib/harriak
$(MB)/harriak/harriakcore.o: $(HARRIAK_DIR)/harriakcore.c $(HARRIAK_DIR)/harriakcore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(HARRIAK_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/harriakui.o: gui/harriakui.c gui/gui.h $(HARRIAK_DIR)/harriakcore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(HARRIAK_DIR) -MMD -MP -c $< -o $@
OBJS_harriakui += $(MB)/harriak/harriakcore.o
SPRITE_DIR := $(MROOT)/src/lib/sprite
LEIZEA_DIR := $(MROOT)/src/lib/leizea
$(MB)/sprite/sprite.o: $(SPRITE_DIR)/sprite.c $(SPRITE_DIR)/sprite.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(SPRITE_DIR) -MMD -MP -c $< -o $@
$(MB)/leizea/leizeacore.o: $(LEIZEA_DIR)/leizeacore.c $(LEIZEA_DIR)/leizeacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(LEIZEA_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/leizeaui.o: gui/leizeaui.c gui/gui.h $(LEIZEA_DIR)/leizeacore.h \
		$(LEIZEA_DIR)/leizeaart.h $(SPRITE_DIR)/sprite.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(LEIZEA_DIR) -I$(SPRITE_DIR) -MMD -MP -c $< -o $@
OBJS_leizeaui += $(MB)/leizea/leizeacore.o $(MB)/sprite/sprite.o
CHAOS_DIR := $(MROOT)/src/lib/chaos
$(MB)/chaos/chaoscore.o: $(CHAOS_DIR)/chaoscore.c $(CHAOS_DIR)/chaoscore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(CHAOS_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/kaosui.o: gui/kaosui.c gui/gui.h $(CHAOS_DIR)/chaoscore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(CHAOS_DIR) -MMD -MP -c $< -o $@
OBJS_kaosui += $(MB)/chaos/chaoscore.o
HEGAN_DIR := $(MROOT)/src/lib/hegan
$(MB)/hegan/hegancore.o: $(HEGAN_DIR)/hegancore.c $(HEGAN_DIR)/hegancore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(HEGAN_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/heganui.o: gui/heganui.c gui/gui.h $(HEGAN_DIR)/hegancore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(HEGAN_DIR) -MMD -MP -c $< -o $@
OBJS_heganui += $(MB)/hegan/hegancore.o
ZARATA_DIR := $(MROOT)/src/lib/zarata
$(MB)/zarata/zaratacore.o: $(ZARATA_DIR)/zaratacore.c $(ZARATA_DIR)/zaratacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(ZARATA_DIR) -MMD -MP -c $< -o $@
$(MB)/zarata/zaratagatt.o: $(ZARATA_DIR)/zaratagatt.c $(ZARATA_DIR)/zaratagatt.h $(ZARATA_DIR)/zaratacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(ZARATA_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/zarataui.o: gui/zarataui.c gui/gui.h gui/specmath.h $(ZARATA_DIR)/zaratacore.h $(ZARATA_DIR)/zaratagatt.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(ZARATA_DIR) -MMD -MP -c $< -o $@
OBJS_zarataui += $(MB)/zarata/zaratacore.o $(MB)/zarata/zaratagatt.o $(MB)/cmd/gui/specmath.o
MEATZARI_DIR := $(MROOT)/src/lib/meatzari
$(MB)/meatzari/meatzaricore.o: $(MEATZARI_DIR)/meatzaricore.c $(MEATZARI_DIR)/meatzaricore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MEATZARI_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/meatzariui.o: gui/meatzariui.c gui/gui.h $(MEATZARI_DIR)/meatzaricore.h \
		$(MEATZARI_DIR)/meatzariart.h $(SPRITE_DIR)/sprite.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MEATZARI_DIR) -I$(SPRITE_DIR) -MMD -MP -c $< -o $@
OBJS_meatzariui += $(MB)/meatzari/meatzaricore.o $(MB)/sprite/sprite.o
BILTEGIA_DIR := $(MROOT)/src/lib/biltegia
$(MB)/biltegia/biltegiacore.o: $(BILTEGIA_DIR)/biltegiacore.c $(BILTEGIA_DIR)/biltegiacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BILTEGIA_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/biltegiaui.o: gui/biltegiaui.c gui/gui.h $(BILTEGIA_DIR)/biltegiacore.h \
		$(BILTEGIA_DIR)/biltegiaart.h $(SPRITE_DIR)/sprite.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BILTEGIA_DIR) -I$(SPRITE_DIR) -MMD -MP -c $< -o $@
OBJS_biltegiaui += $(MB)/biltegia/biltegiacore.o $(MB)/sprite/sprite.o
MUINOA_DIR := $(MROOT)/src/lib/muinoa
$(MB)/muinoa/muinoacore.o: $(MUINOA_DIR)/muinoacore.c $(MUINOA_DIR)/muinoacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MUINOA_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/muinoaui.o: gui/muinoaui.c gui/gui.h $(MUINOA_DIR)/muinoacore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MUINOA_DIR) -MMD -MP -c $< -o $@
OBJS_muinoaui += $(MB)/muinoa/muinoacore.o
ESPAZIONTZI_DIR := $(MROOT)/src/lib/espaziontzi
$(MB)/espaziontzi/espaziontzicore.o: $(ESPAZIONTZI_DIR)/espaziontzicore.c $(ESPAZIONTZI_DIR)/espaziontzicore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(ESPAZIONTZI_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/espaziontziui.o: gui/espaziontziui.c gui/gui.h $(ESPAZIONTZI_DIR)/espaziontzicore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(ESPAZIONTZI_DIR) -MMD -MP -c $< -o $@
OBJS_espaziontziui += $(MB)/espaziontzi/espaziontzicore.o
XAKE_DIR := $(MROOT)/src/lib/xake
$(MB)/xake/xakecore.o: $(XAKE_DIR)/xakecore.c $(XAKE_DIR)/xakecore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(XAKE_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/xakeui.o: gui/xakeui.c gui/gui.h $(XAKE_DIR)/xakecore.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(XAKE_DIR) -MMD -MP -c $< -o $@
OBJS_xakeui += $(MB)/xake/xakecore.o
# updask logs its restarts (#715).
OBJS_updask += $(MB)/cardlog/cardlog.o
$(MB)/cmd/gui/updask.o: UCFLAGS += -I$(CARDLOG_DIR)
$(MB)/cmd/gui/updask.o: $(CARDLOG_DIR)/cardlog.h
OBJS_snakeui = $(MB)/cmd/gui/snakeui.o $(MB)/snake/snakecore.o $(GM_O)
OBJS_subrem = $(MB)/cmd/gui/subrem.o $(MB)/cmd/gui/runwin.o $(GM_O)
# nfc (spec Phase 14, issue #412 item 4): a window app (K.8) on the
# hand-written libnfc reader (src/lib/libnfc: poller, Crypto-1, the
# streaming dictionary, the .nfc files), C11 as that library is.
NFCL_DIR := $(MROOT)/src/lib/libnfc
NFCL_SRC := crypto1 iso14443_3a mf_classic mf_ultralight mf_dict mf_attack \
	    nfc_file nfc_poller iso_dep aid_scan t4t nfc_write t2t_pwd t2t_listen
NFCL_HDR := $(wildcard $(NFCL_DIR)/*.h)
NFCL_CFLAGS = $(filter-out -std=gnu89,$(UCFLAGS)) -std=gnu11 -I$(NFCL_DIR) \
	    -I$(GM_DIR) -Igui
$(MB)/libnfc/%.o: $(NFCL_DIR)/%.c $(NFCL_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(NFCL_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/nfc.o: gui/nfc.c gui/nfcloop.h $(GM_DIR)/gm.h $(NFCL_HDR) \
		$(MROOT)/include/minix/nfc.h
	@mkdir -p $(dir $@)
	@$(CC) $(NFCL_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/gui/nfcloop.o: gui/nfcloop.c gui/nfcloop.h $(NFCL_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(NFCL_CFLAGS) -MMD -MP -c $< -o $@
OBJS_nfc = $(MB)/cmd/gui/nfc.o $(MB)/cmd/gui/nfcloop.o $(GM_O) \
	   $(NFCL_SRC:%=$(MB)/libnfc/%.o)
# usbreader: CCID and the card commands (ccid.c, tests/ccid) on libnfc, the
# line, the keyboard wedge (libhid).
$(MB)/cmd/port/usbreader.o $(MB)/cmd/port/ccid.o: $(MB)/cmd/port/%.o: cmds/%.c \
		cmds/ccid.h $(NFCL_HDR) $(HID_DIR)/libhid.h \
		$(MROOT)/include/minix/nfc.h $(MROOT)/include/minix/usbfiles.h
	@mkdir -p $(dir $@)
	@$(CC) $(NFCL_CFLAGS) -Icmds -I$(HID_DIR) -c $< -o $@
OBJS_usbreader = $(MB)/cmd/port/usbreader.o $(MB)/cmd/port/ccid.o \
		 $(MB)/hid/hid.o $(NFCL_SRC:%=$(MB)/libnfc/%.o)
$(MB)/cmd/app/gmdemo.o: apps/gmdemo.c $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GM_DIR) -MMD -MP -c $< -o $@
# The system settings (spec K.7): the groups' files are
# src/commands/settings/.  settings (flipper/cmds) keeps diff/reset (L.4)
# and applies the files at boot; setgroup GROUP (win.c) is the window app
# of the launcher's SETTINGS page (K.8).  Their objects as the window
# apps' (WIN_CFLAGS below): one GOT word per section, unused rodata in
# flash.
SETGROUPS := groups conf display sound led time power region about bluetooth usb storage zones afmt
SET_OBJ	:= $(SETGROUPS:%=$(MB)/cmd/settings/%.o) $(GM_SET_O)
OBJS_settings = $(MB)/cmd/port/settings.o $(SET_OBJ)
OBJS_setgroup = $(MB)/cmd/settings/win.o $(SET_OBJ)
SET_CFLAGS = $(UCFLAGS) -fno-data-sections -fno-merge-constants -I$(GM_DIR)
$(MB)/cmd/settings/%.o: $(MROOT)/src/commands/settings/%.c \
		$(MROOT)/src/commands/settings/sgroup.h $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(SET_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/settings/gm.o: $(GM_DIR)/gm.c $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(SET_CFLAGS) -MMD -MP -c $< -o $@
# liblfrfid (spec R9.0.1, src/lib/lfrfid): the Unleashed LF RFID protocols,
# linked into rfid (code in flash; the decoders' state is malloc'd only
# while a read runs).  Third-party C11 code: built quietly (-w).
LFRFID_DIR := $(MROOT)/src/lib/lfrfid
# LC_ALL=C: the link order must not follow the language of the computer
LFRFID_C := $(shell cd $(LFRFID_DIR) && find . -name '*.c' | LC_ALL=C sort)
LFRFID_OBJ := $(patsubst ./%.c,$(MB)/lfrfid/%.o,$(LFRFID_C))
LFRFID_HDR := $(shell find $(LFRFID_DIR) -name '*.h')
LFRFID_CFLAGS = $(filter-out -std=gnu89,$(UCFLAGS)) -std=gnu11 \
	    -I$(LFRFID_DIR) -I$(LFRFID_DIR)/shim
$(MB)/lfrfid/%.o: $(LFRFID_DIR)/%.c $(LFRFID_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(LFRFID_CFLAGS) -w -c $< -o $@
$(MB)/cmd/port/rfid.o: cmds/rfid.c $(LFRFID_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(LFRFID_CFLAGS) -MMD -MP -c $< -o $@
OBJS_rfid = $(MB)/cmd/port/rfid.o $(LFRFID_OBJ)
# libir (spec Phase 7, issue #389, src/lib/infrared): the Unleashed infrared
# encoders and decoders (byte for byte) and irfile.c, linked into infrared.
# Third-party C11 code: built quietly (-w); the shim comes in by -include.
LIBIR_DIR := $(MROOT)/src/lib/infrared
LIBIR_C := $(shell cd $(LIBIR_DIR) && find . -name '*.c' | LC_ALL=C sort)
LIBIR_OBJ := $(patsubst ./%.c,$(MB)/libir/%.o,$(LIBIR_C))
LIBIR_HDR := $(shell find $(LIBIR_DIR) -name '*.h')
LIBIR_CFLAGS = $(filter-out -std=gnu89,$(UCFLAGS)) -std=gnu11 \
	    -I$(LIBIR_DIR) -I$(LIBIR_DIR)/shim -I$(LIBIR_DIR)/encoder_decoder \
	    -include irshim.h
$(MB)/libir/%.o: $(LIBIR_DIR)/%.c $(LIBIR_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(LIBIR_CFLAGS) -w -c $< -o $@
$(MB)/cmd/gui/infrared.o: gui/infrared.c gui/gui.h gui/ui.h $(LIBIR_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(LIBIR_CFLAGS) -MMD -MP -c $< -o $@
# libsubghz (Phase 9, issue #302, src/lib/subghz): the Unleashed Sub-GHz
# protocols, linked into subghz (code in flash; the decoders' state is
# malloc'd while it runs).  Third-party C11 code: built quietly (-w).
SUBGHZ_DIR := $(MROOT)/src/lib/subghz
# subghz/reference/: the C files of the table protocols (sgtab), kept
# for the host test sgdiff only
SUBGHZ_C := $(shell cd $(SUBGHZ_DIR) && find . -name '*.c' -not -path '*/reference/*' | LC_ALL=C sort)
SUBGHZ_OBJ := $(patsubst ./%.c,$(MB)/subghz/%.o,$(SUBGHZ_C))
SUBGHZ_HDR := $(shell find $(SUBGHZ_DIR) -name '*.h')
SUBGHZ_CFLAGS = $(filter-out -std=gnu89,$(UCFLAGS)) -std=gnu11 \
	    -I$(SUBGHZ_DIR) -I$(SUBGHZ_DIR)/shim -I$(SUBGHZ_DIR)/subghz
$(MB)/subghz/%.o: $(SUBGHZ_DIR)/%.c $(SUBGHZ_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(SUBGHZ_CFLAGS) -w -c $< -o $@
$(MB)/cmd/port/subghz.o: cmds/subghz.c $(SUBGHZ_HDR) $(MROOT)/include/minix/subghz.h
	@mkdir -p $(dir $@)
	@$(CC) $(SUBGHZ_CFLAGS) -MMD -MP -c $< -o $@
OBJS_subghz = $(MB)/cmd/port/subghz.o $(SUBGHZ_OBJ)
# Its own package (subghz_1.2.tar, Flash: required): 130 KB of text runs in
# place from the installed region, never from RAM.
SGPROGS	:= subghz
# libmodem (spec section P, src/lib/modem): the link layer, the RFID line
# code and the Sub-GHz presets and legal tables, linked into gmodem (not
# MINIX's modem(1), src/commands/simple/modem.c, which the port leaves out).
MODEM_DIR := $(MROOT)/src/lib/modem
# heatshrink (ISC, src/lib/modem/heatshrink) is C99: gnu11 and quiet.
MODEM_C	:= $(notdir $(wildcard $(MODEM_DIR)/*.c))
MODEM_HS := $(notdir $(wildcard $(MODEM_DIR)/heatshrink/*.c))
MODEM_OBJ := $(MODEM_C:%.c=$(MB)/modem/%.o) $(MODEM_HS:%.c=$(MB)/modem/hs/%.o)
MODEM_CFLAGS := $(filter-out -std=gnu89,$(UCFLAGS)) -std=gnu11 -I$(MODEM_DIR)
$(MB)/modem/%.o: $(MODEM_DIR)/%.c $(MODEM_DIR)/modem.h
	@mkdir -p $(dir $@)
	@$(CC) $(MODEM_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/modem/hs/%.o: $(MODEM_DIR)/heatshrink/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(MODEM_CFLAGS) -w -MMD -MP -c $< -o $@
$(MB)/cmd/port/gmodem.o: cmds/gmodem.c $(MODEM_DIR)/modem.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MODEM_DIR) -MMD -MP -c $< -o $@
OBJS_gmodem = $(MB)/cmd/port/gmodem.o \
	   $(filter-out $(MB)/modem/rgblob.o $(MB)/modem/rgsha.o,$(MODEM_OBJ))
# gzupdate (spec section S, T33a part 3) links gzsig (src/lib/gzsig, the
# verifier atea shares, part 2).  gzkeys.h: the public keys atea's slots
# will hold (RS.6): keys/release.pub, the builder's update.pub, and for
# the QEMU tests UPDATE_TESTKEY (a file with 64 hex digits).
GZSIG_DIR := $(MROOT)/src/lib/gzsig
GZSIG_OBJ := $(addprefix $(MB)/gzsig/,sha512.o ed25519.o gzu.o)
$(MB)/gzsig/%.o: $(GZSIG_DIR)/%.c $(GZSIG_DIR)/gzsig.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
GZKEYS	:= $(MB)/gen/gzkeys.h
# QEMU: the throw-away key of tools/updatetest.py, whose good and bad files
# go to /lib/gzu for m2test's ACS.2 check (tools/gzucases.py).
ifeq ($(BOARD),qemu)
UPDATE_TESTKEY ?= $(MB)/updatetest/trusted.pub
GZU_RUN	:= $(MB)/gzu/run
$(MB)/updatetest/trusted.pub: tools/updatetest.py tools/mkupdate.py \
		tools/gzsign tools/gzupdate-check.py
	python3 -I tools/updatetest.py -o $(MB)/updatetest --board qemu-mps2
$(GZU_RUN): $(MB)/updatetest/trusted.pub tools/gzucases.py
	python3 -I tools/gzucases.py $(MB)/updatetest $(MB)/gzu
endif
GZKEY_FILES = $(strip $(UPDATE_KEYS) $(UPDATE_TESTKEY))
.PHONY: gzkeys-check
$(GZKEYS): gzkeys-check $(UPDATE_TESTKEY)
	@mkdir -p $(dir $@)
	@python3 -I tools/gzkeys.py $@ $(GZKEY_FILES)
$(MB)/cmd/port/gzupdate.o: cmds/gzupdate.c $(GZSIG_DIR)/gzsig.h $(GZKEYS) \
		$(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GZSIG_DIR) -MMD -MP -c $< -o $@
OBJS_gzupdate = $(MB)/cmd/port/gzupdate.o $(GZSIG_OBJ)
# gztree (RS.14): the base-file switch INIT runs; SHA-512 only.
$(MB)/cmd/port/gztree.o: cmds/gztree.c $(GZSIG_DIR)/gzsig.h \
		$(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(GZSIG_DIR) -MMD -MP -c $< -o $@
OBJS_gztree = $(MB)/cmd/port/gztree.o $(MB)/gzsig/sha512.o
# region (spec section Q, issue #292): the radio region tables on the card.
$(MB)/cmd/port/region.o: cmds/region.c $(MODEM_DIR)/modem.h $(MROOT)/include/minix/subghz.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(MODEM_DIR) -MMD -MP -c $< -o $@
REGION_FILES := $(sort $(wildcard rootfs/usr/share/region/*.reg))
# RQ.5: the SHA-256 of every shipped table, a const list linked into region
# (34 B a table, flash); a changed table needs `region set -f`.
$(MB)/cmd/port/reghash.c: tools/mkreghash.py $(REGION_FILES)
	@mkdir -p $(dir $@)
	python3 -I tools/mkreghash.py $@ $(REGION_FILES)
$(MB)/cmd/port/reghash.o: $(MB)/cmd/port/reghash.c $(MODEM_DIR)/modem.h
	@$(CC) $(UCFLAGS) -I$(MODEM_DIR) -c $< -o $@
OBJS_region = $(MB)/cmd/port/region.o $(MB)/modem/region.o $(MB)/modem/rgblob.o \
	   $(MB)/modem/rgsha.o $(MB)/cmd/port/reghash.o $(MB)/modem/cc1101.o \
	   $(MB)/modem/duty.o
# radio (spec R16.0.2, R2b.1a; T30a): CPU2 stack images on the card;
# libradio (src/lib/radio) and libmodem's SHA-256.
RADIO_DIR := $(MROOT)/src/lib/radio
$(MB)/cmd/port/radio.o: cmds/radio.c $(RADIO_DIR)/radio.h $(MODEM_DIR)/modem.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(RADIO_DIR) -I$(MODEM_DIR) -MMD -MP -c $< -o $@
$(MB)/radio/radio.o: $(RADIO_DIR)/radio.c $(RADIO_DIR)/radio.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(RADIO_DIR) -MMD -MP -c $< -o $@
OBJS_radio = $(MB)/cmd/port/radio.o $(MB)/radio/radio.o $(MB)/modem/rgsha.o
# blescan (issue #388): the BLE scanner / tracker finder core (src/lib/blescan)
# and the command; the same core runs on the PC (make -C tests/blescan test).
BLESCAN_DIR := $(MROOT)/src/lib/blescan
$(MB)/cmd/port/blescan.o: cmds/blescan.c $(BLESCAN_DIR)/blescan.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BLESCAN_DIR) -MMD -MP -c $< -o $@
$(MB)/blescan/blescan.o: $(BLESCAN_DIR)/blescan.c $(BLESCAN_DIR)/blescan.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(BLESCAN_DIR) -MMD -MP -c $< -o $@
# pgpenc (user request 2026-11-25): encrypt a file to an OpenPGP RSA public
# key (src/lib/pgpenc); the same sources run on the PC (make -C tests/pgpenc
# test: gpg decrypts what it writes).
PGPENC_DIR := $(MROOT)/src/lib/pgpenc
$(MB)/cmd/port/pgpenc.o: cmds/pgpenc.c $(PGPENC_DIR)/pgpenc.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(PGPENC_DIR) -MMD -MP -c $< -o $@
$(MB)/pgpenc/pgpenc.o: $(PGPENC_DIR)/pgpenc.c $(PGPENC_DIR)/pgpenc.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(PGPENC_DIR) -MMD -MP -c $< -o $@
OBJS_pgpenc = $(MB)/cmd/port/pgpenc.o $(MB)/pgpenc/pgpenc.o
# dckey (issue #584): the key of the encrypted /home, its backup file and the
# passphrase generator (src/lib/diskcrypt over the SHA-256 of libu2f); the
# same sources run on the PC (make -C tests/diskcrypt test).
DCKEY_DIR := $(MROOT)/src/lib/diskcrypt
$(MB)/cmd/port/dckey.o: cmds/dckey.c $(DCKEY_DIR)/dcutil.h $(MROOT)/include/minix/diskcrypt.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(DCKEY_DIR) -MMD -MP -c $< -o $@
$(MB)/diskcrypt/dcutil.o: $(DCKEY_DIR)/dcutil.c $(DCKEY_DIR)/dcutil.h $(MROOT)/include/minix/diskcrypt.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -I$(DCKEY_DIR) -MMD -MP -c $< -o $@
$(MB)/diskcrypt/sha256.o: $(MROOT)/src/lib/u2f/sha256.c $(MROOT)/src/lib/u2f/sha256.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
OBJS_dckey = $(MB)/cmd/port/dckey.o $(MB)/diskcrypt/dcutil.o $(MB)/diskcrypt/sha256.o
# homekeep: list_pkgs()'s opendir + fopen did not fit in 2 KB on the device
# (no packages file, exit 0).
CHMEM_homekeep := 4096	# #627: a few paths; tar, cmp, cp, gzupdate are their own processes
CHMEM_rescuearea := 2048	# #627: a few paths; tar, mkfs and sh run as their own processes
CHMEM_dckey := 4096	# the HMAC states (2 x 108 B) and a 68 B file; stdio
CHMEM_homelock := 4096	# the keyboard's strings, a pipe and a fork; gui.c's frame is bss
OBJS_blescan = $(MB)/cmd/port/blescan.o $(BLE_LINK)
BLEPROGS := blescan
# the picker in ui.c and lfrfid.c use libgm's folder rows (#608); Infrared
# keeps its last Saved folder with gm_dirsave/gm_dirload
$(MB)/cmd/gui/infrared.o: UCFLAGS += -I$(GM_DIR)
$(MB)/cmd/gui/infrared.o: $(GM_DIR)/gm.h
$(MB)/cmd/gui/ui.o $(MB)/cmd/gui/lfrfid.o: UCFLAGS += -I$(GM_DIR)
$(MB)/cmd/gui/ui.o $(MB)/cmd/gui/lfrfid.o: $(GM_DIR)/gm.h
$(MB)/cmd/gui/%.o: gui/%.c gui/gui.h gui/appline.h gui/launcher_stock.h gui/ui.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) $(FONT_SHARED) -MMD -MP -c $< -o $@
objs_of	 = $(if $(OBJS_$(1)),$(OBJS_$(1)),$(MB)/cmd/$(1).o)

ifeq ($(SHLIBC),1)
# Against the shared libc: its stubs, then the static members it lacks.
define user_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso-sh.o \
		$(SHL)/stubs.o $(MB)/libc-static.a ld/user-shlibc.ld \
		$(SHL)/shlibc-syms.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -L$(SHL) -Tld/user-shlibc.ld \
	   -Wl,-Map=$$@.map $(MB)/user/crtso-sh.o $(call objs_of,$(1)) \
	   $(SHL)/stubs.o $(MB)/libc-static.a -lgcc -o $$@
endef
ELF2MNX_LIBC := --libc $(SHL)/libc.json
# Against both shared libraries (FURIPROGS): the furi stubs first.
define furi_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso-sh.o \
		$(SHF)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a \
		ld/user-shfuri.ld $(SHL)/shlibc-syms.ld $(SHF)/shfuri-syms.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -L$(SHL) -L$(SHF) -Tld/user-shfuri.ld \
	   -Wl,-Map=$$@.map $(MB)/user/crtso-sh.o $(call objs_of,$(1)) \
	   $(SHF)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a -lgcc -o $$@
endef
ELF2MNX_FURI = $(if $(filter $*,$(FURIPROGS)),--furi $(SHF)/furi.json)
# Against the shared libc and libgui (GUIPROGS): the gui stubs first.
define gui_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso-sh.o \
		$(SHG)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a \
		ld/user-shgui.ld $(SHL)/shlibc-syms.ld $(SHG)/shgui-syms.ld \
		$(SHB)/shble-syms.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -L$(SHL) -L$(SHG) -L$(SHB) -Tld/user-shgui.ld \
	   -Wl,-Map=$$@.map $(MB)/user/crtso-sh.o $(call objs_of,$(1)) \
	   $(SHG)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a -lgcc -o $$@
endef
ELF2MNX_GUI = $(if $(filter $*,$(GUIPROGS)),--gui $(SHG)/gui.json)
# Against the shared libc and libble (BLEPROGS)
define ble_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso-sh.o \
		$(SHB)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a \
		ld/user-shble.ld $(SHL)/shlibc-syms.ld $(SHB)/shble-syms.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -L$(SHL) -L$(SHB) -Tld/user-shble.ld \
	   -Wl,-Map=$$@.map $(MB)/user/crtso-sh.o $(call objs_of,$(1)) \
	   $(SHB)/stubs.o $(SHL)/stubs.o $(MB)/libc-static.a -lgcc -o $$@
endef
ELF2MNX_BLE = $(if $(filter $*,$(BLEPROGS)),--ble $(SHB)/ble.json)
else
furi_prog = $(call user_prog,$(1))
gui_prog = $(call user_prog,$(1))
ble_prog = $(call user_prog,$(1))
define user_prog
$(MB)/user/$(1).elf: $(call objs_of,$(1)) $(MB)/user/crtso.o $(MB)/libc-pic.a \
		ld/user-pic.ld
	@mkdir -p $$(dir $$@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -Tld/user-pic.ld -Wl,-Map=$$@.map \
	   $(MB)/user/crtso.o $(call objs_of,$(1)) $(MB)/libc-pic.a -lgcc -o $$@
endef
endif
$(foreach c,$(APPS),$(eval OBJS_$(c) = $(MB)/cmd/app/$(c).o))
OBJS_gmdemo += $(GM_O)	# libgm, statically (spec K.8)
# libfuri core (spec R5.1, flipper/lib/furi): the stock furi API for apps
# rebuilt from source.  In the shared furi library (R2b.9, AC5.3, below);
# furitest links the core statically.  C99 (the stock headers need it).
FURI_DIR := lib/furi
FURI_OBJ := $(addprefix $(MB)/furi/,thread.o sync.o timer.o record.o \
	    string.o check.o fdwait.o port_minix.o ctx_arm.o)
# libfuri GUI (spec R5.2): Canvas on u8g2, Gui, ViewDispatcher, modules.
# Programs link with --gc-sections: only what an app calls is in flash.
FURI_GUI_C := $(wildcard $(FURI_DIR)/src/gui/*.c $(FURI_DIR)/src/gui/modules/*.c \
	    $(FURI_DIR)/src/gui/modules/widget_elements/*.c $(FURI_DIR)/u8g2/*.c)
FURI_GUI_OBJ := $(patsubst $(FURI_DIR)/%.c,$(MB)/furi/%.o,$(FURI_GUI_C))
FURI_HDR := $(wildcard $(FURI_DIR)/include/*.h $(FURI_DIR)/include/*/*.h \
	    $(FURI_DIR)/include/gui/*/*.h $(FURI_DIR)/include/gui/modules/*/*.h \
	    $(FURI_DIR)/src/*.h $(FURI_DIR)/src/gui/*.h $(FURI_DIR)/src/gui/*/*/*.h \
	    $(FURI_DIR)/u8g2/*.h)
FURI_CFLAGS = $(UCFLAGS) -std=gnu99 -I$(FURI_DIR)/include
FURI_GUI_CFLAGS = $(FURI_CFLAGS) $(FONT_SHARED) -I$(FURI_DIR)/include/gui \
	    -I$(FURI_DIR)/include/gui/modules -I$(FURI_DIR)/u8g2 -I$(FURI_DIR)/src/gui
$(MB)/furi/%.o: $(FURI_DIR)/src/%.c $(FURI_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(FURI_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/furi/src/gui/%.o: $(FURI_DIR)/src/gui/%.c $(FURI_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(FURI_GUI_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/furi/u8g2/%.o: $(FURI_DIR)/u8g2/%.c $(FURI_HDR)
	@mkdir -p $(dir $@)
	@$(CC) $(FURI_GUI_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/furi/%.o: $(FURI_DIR)/src/%.S
	@mkdir -p $(dir $@)
	@$(CC) $(MCFLAGS) -c $< -o $@
$(MB)/libfuri.a: $(FURI_OBJ) $(FURI_GUI_OBJ)
	$(AR) rcs $@.new $^ && mv -f $@.new $@
.PHONY: libfuri
libfuri: $(MB)/libfuri.a
$(MB)/cmd/furitest.o: $(FURI_DIR)/test_furi.c $(MB)/libfuri.a
	@mkdir -p $(dir $@)
	@$(CC) $(FURI_CFLAGS) -MMD -MP -c $< -o $@
OBJS_furitest = $(MB)/cmd/furitest.o $(FURI_OBJ)
# libapp (spec F.2, R7b.4, flipper/lib/app): timers, notifications,
# settings for native apps.  In the shared furi library with libfuri
# (R2b.9, below).  timed and alert (flipper/apps/timed) use it; they ship
# as the package timed (/usr/lib).
APP_DIR := lib/app
APP_OBJ := $(MB)/app/tspec.o $(MB)/app/io.o $(MB)/app/tune.o
APP_CFLAGS = $(UCFLAGS) -I$(APP_DIR)/include
$(MB)/app/%.o: $(APP_DIR)/src/%.c $(APP_DIR)/include/app.h
	@mkdir -p $(dir $@)
	@$(CC) $(APP_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/libapp.a: $(APP_OBJ)
	$(AR) rcs $@.new $^ && mv -f $@.new $@
.PHONY: libapp
libapp: $(MB)/libapp.a
# The shared libfuri + libapp library in flash (spec R2b.9, R5.2, 7b; the
# "furi" library, <minix/shlibc.h>, ld/shfuri.ld, tools/mkshlibc.py): one
# copy of libfuri (core, GUI, u8g2, fonts) and libapp at SHFURI_BASE, after
# the shared libc, in minix.bin.  Only the functions the apps call are
# exported (furi.exports, frozen order, append only; spec J.3), and only
# what they reach is linked (--gc-sections).  Its per-process data (the
# furi area) follows the libc area in the data of the programs that use
# it (FURIPROGS, ld/user-shfuri.ld); the others do not carry it.
SHFURI_BASE := $(if $(filter flipper,$(BOARD)),0x08038000,0x00038000)
SHFURI_LIBOBJ := $(FURI_OBJ) $(FURI_GUI_OBJ) $(APP_OBJ)
$(SHF)/tab.S: furi.exports tools/mkshlibc.py $(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	python3 -I tools/mkshlibc.py tab $< $@ --furi
$(SHF)/tab.o: $(SHF)/tab.S
	$(CC) $(MCFLAGS) -c $< -o $@
$(SHF)/furi.elf: $(SHF)/tab.o $(SHFURI_LIBOBJ) $(SHL)/stubs.o \
		$(MB)/libc-static.a $(SHL)/shlibc-syms.ld ld/shfuri.ld
	@echo "  LD $@"
	@$(CC) $(ARCH) -nostdlib -nostartfiles -Wl,--no-warn-rwx-segments \
	   -Wl,--gc-sections -Wl,-q -L$(SHL) \
	   -Wl,--defsym=SHFURI_BASE=$(SHFURI_BASE) -Tld/shfuri.ld \
	   -Wl,-Map=$@.map $(SHF)/tab.o $(SHFURI_LIBOBJ) $(SHL)/stubs.o \
	   $(MB)/libc-static.a -lgcc -o $@
$(SHF)/furi.bin $(SHF)/furi.json $(SHF)/stubs.S $(SHF)/shfuri-syms.ld &: \
		$(SHF)/furi.elf furi.exports tools/mkshlibc.py $(SHL)/libc.json
	python3 -I tools/mkshlibc.py image $< furi.exports $(SHF)/furi.bin \
	   $(SHF)/furi.json $(SHF)/stubs.S $(SHF)/shfuri-syms.ld \
	   --dep $(SHL)/libc.json --name SHFURI --slot 1 --max 0xD000
$(SHF)/stubs.o: $(SHF)/stubs.S
	$(CC) $(MCFLAGS) -c $< -o $@
.PHONY: shfuri
shfuri: $(SHF)/furi.bin
# libble (<minix/shlibc.h> slot 2, ABI 4; ld/shble.ld, ble.exports): the BLE
# code the BLE programs share; so far the scanner core (src/lib/blescan),
# the HCI parser and tracker kinds.  It sits on the libc, and libgui's area
# follows its area, so a BLE app with a screen uses both.
SHBLE_BASE := $(if $(filter flipper,$(BOARD)),0x08045000,0x00045000)
$(SHB)/tab.S: ble.exports tools/mkshlibc.py $(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	python3 -I tools/mkshlibc.py tab $< $@ --ble
$(SHB)/tab.o: $(SHB)/tab.S
	$(CC) $(MCFLAGS) -c $< -o $@
$(SHB)/ble.elf: $(SHB)/tab.o $(MB)/blescan/blescan.o $(SHL)/stubs.o \
		$(MB)/libc-static.a $(SHL)/shlibc-syms.ld ld/shble.ld
	@echo "  LD $@"
	@$(CC) $(ARCH) -nostdlib -nostartfiles -Wl,--no-warn-rwx-segments \
	   -Wl,--gc-sections -Wl,-q -L$(SHL) \
	   -Wl,--defsym=SHBLE_BASE=$(SHBLE_BASE) -Tld/shble.ld \
	   -Wl,-Map=$@.map $(SHB)/tab.o $(MB)/blescan/blescan.o $(SHL)/stubs.o \
	   $(MB)/libc-static.a -lgcc -o $@
$(SHB)/ble.bin $(SHB)/ble.json $(SHB)/stubs.S $(SHB)/shble-syms.ld &: \
		$(SHB)/ble.elf ble.exports tools/mkshlibc.py $(SHL)/libc.json
	python3 -I tools/mkshlibc.py image $< ble.exports $(SHB)/ble.bin \
	   $(SHB)/ble.json $(SHB)/stubs.S $(SHB)/shble-syms.ld \
	   --dep $(SHL)/libc.json --name SHBLE --slot 2 --max 0x1000
$(SHB)/stubs.o: $(SHB)/stubs.S
	$(CC) $(MCFLAGS) -c $< -o $@
.PHONY: shble
shble: $(SHB)/ble.bin
# libgui (<minix/shlibc.h> slot 3, ABI 4; ld/shgui.ld, gui.exports): the
# drawing and input code of the GUI programs (flipper/gui/gui.c, with its
# fonts and the 1 KB frame buffer, which is in the per-process area) once at
# SHGUI_BASE instead of in each program.  Its area follows the libc's and
# libble's (used or not: libble's is small), the furi library's sits at the
# libble's place, so a program uses the furi library or the others
# (elf2mnx.py checks the offsets).
SHGUI_BASE := $(if $(filter flipper,$(BOARD)),0x08046000,0x00046000)
$(SHG)/tab.S: gui.exports tools/mkshlibc.py $(MROOT)/include/minix/gzversion.h
	@mkdir -p $(dir $@)
	python3 -I tools/mkshlibc.py tab $< $@ --gui
$(SHG)/tab.o: $(SHG)/tab.S
	$(CC) $(MCFLAGS) -c $< -o $@
$(SHG)/gui.elf: $(SHG)/tab.o $(MB)/cmd/gui/gui.o $(SHL)/stubs.o \
		$(MB)/libc-static.a $(SHL)/shlibc-syms.ld $(SHB)/shble-syms.ld \
		ld/shgui.ld
	@echo "  LD $@"
	@$(CC) $(ARCH) -nostdlib -nostartfiles -Wl,--no-warn-rwx-segments \
	   -Wl,--gc-sections -Wl,-q -L$(SHL) -L$(SHB) \
	   -Wl,--defsym=SHGUI_BASE=$(SHGUI_BASE) -Tld/shgui.ld \
	   -Wl,-Map=$@.map $(SHG)/tab.o $(MB)/cmd/gui/gui.o $(SHL)/stubs.o \
	   $(MB)/libc-static.a -lgcc -o $@
$(SHG)/gui.bin $(SHG)/gui.json $(SHG)/stubs.S $(SHG)/shgui-syms.ld &: \
		$(SHG)/gui.elf gui.exports tools/mkshlibc.py $(SHL)/libc.json \
		$(SHB)/ble.json
	python3 -I tools/mkshlibc.py image $< gui.exports $(SHG)/gui.bin \
	   $(SHG)/gui.json $(SHG)/stubs.S $(SHG)/shgui-syms.ld \
	   --dep $(SHL)/libc.json --dep $(SHB)/ble.json --name SHGUI --slot 3 --max 0x2000
$(SHG)/stubs.o: $(SHG)/stubs.S
	$(CC) $(MCFLAGS) -c $< -o $@
.PHONY: shgui
shgui: $(SHG)/gui.bin
# Programs linked against the libraries; with SHLIBC=0 all statically.
FURIPROGS := furihello timed alert notepost
FURI_LINK := $(if $(filter 1,$(SHLIBC)),,$(SHFURI_LIBOBJ))
TIMEDPROGS := timed alert
$(MB)/cmd/timed/%.o: apps/timed/%.c $(APP_DIR)/include/app.h
	@mkdir -p $(dir $@)
	@$(CC) $(APP_CFLAGS) -Igui -I$(MROOT)/src/lib/cardlog -MMD -MP -c $< -o $@
$(MB)/cmd/timed/cardlog.o: $(MROOT)/src/lib/cardlog/cardlog.c $(MROOT)/src/lib/cardlog/cardlog.h
	@mkdir -p $(dir $@)
	@$(CC) $(APP_CFLAGS) -MMD -MP -c $< -o $@
OBJS_timed = $(MB)/cmd/timed/timed.o $(MB)/cmd/timed/cardlog.o $(FURI_LINK)
# notepost (tests package, T23c): notify_post() from the shell, for nattest
$(MB)/cmd/test/notepost.o: tests/notepost.c $(APP_DIR)/include/app.h
	@mkdir -p $(dir $@)
	@$(CC) $(APP_CFLAGS) -MMD -MP -c $< -o $@
OBJS_alert = $(MB)/cmd/timed/alert.o $(MB)/cmd/gui/gui.o $(FURI_LINK)
CHMEM_timed := 5120	# R7b.4: about 3 KB while it runs; 7b: struct app_timer
			# grew (Tone:, Log:), 4 KB left opendir() no heap under INIT
CHMEM_alert := 6144	# gui, poll, the 1 KB picture under it (R7b.2); timedtest memuse
# The native apps (spec 7b.1, 7b.2) are window apps now (WINAPPS below);
# the nat rules stay for native apps that still use libfuri.
NATPROGS :=
NAT_CFLAGS = $(FURI_GUI_CFLAGS) -I$(FURI_DIR) -I$(APP_DIR)/include -Iapps/native
$(MB)/cmd/nat/%.o: apps/%.c $(FURI_HDR) $(APP_DIR)/include/app.h apps/native/nat.h
	@mkdir -p $(dir $@)
	@$(CC) $(NAT_CFLAGS) -MMD -MP -c $< -o $@
$(foreach p,$(NATPROGS),$(eval OBJS_$(p) = $(MB)/cmd/nat/$(p)/$(p).o \
	$(MB)/cmd/nat/native/nat_core.o $(FURI_LINK)))
# chmem: libfuri's main stack 3 KB and gui thread 2 KB (#188), the heap
# (Canvas 1.1 KB, views, the lists) and MM's 1.5 KB safety gap above it.
# Window apps with timers (spec K.8, T25a): remind (Kanpaia) describes its
# windows with libgm and keeps its timers with libapp, both linked
# statically (--gc-sections), never the shared libfuri: no Canvas, no gui
# thread, no furi data area.  Package remind (/usr/bin, own user).
# Their objects without -fdata-sections and with -fno-merge-constants:
# under -mno-pic-data-is-text-relative every static variable and string
# literal of its own section costs a GOT word in RAM; in one .data/.bss/
# .rodata per object they share one (section anchors): remind's GOT 868 ->
# ~300 B.  Unused rodata then stays in flash, not RAM.
WINAPPS	:= remind alarm usbremote
WIN_CFLAGS = $(APP_CFLAGS) -fno-data-sections -fno-merge-constants \
	-I$(GM_DIR) -Iapps/native -I$(HID_DIR) -I$(GALTZ_DIR)
$(MB)/cmd/win/%.o: apps/%.c $(GM_DIR)/gm.h $(APP_DIR)/include/app.h \
		apps/native/nat.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/lib/%.o: $(APP_DIR)/src/%.c $(APP_DIR)/include/app.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/lib/gm.o: $(GM_DIR)/gm.c $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/lib/hid.o: $(HID_DIR)/hid.c $(HID_DIR)/libhid.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/lib/nat_core.o: apps/native/nat_core.c apps/native/nat.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
# The galtzagorri's rules (Passport, docs/spec/galtzagorri-pet.md).
GALTZ_DIR := $(MROOT)/src/lib/galtz
$(MB)/cmd/win/lib/galtzcore.o: $(GALTZ_DIR)/galtzcore.c $(GALTZ_DIR)/galtzcore.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
# The poem's own crypt(3) DES (desgame.h): not pwdauth's, no privilege.
$(MB)/cmd/win/lib/desgame.o: $(GALTZ_DIR)/desgame.c $(GALTZ_DIR)/desgame.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
WIN_LIB	:= $(GM_WIN_O) $(addprefix $(MB)/cmd/win/lib/,nat_core.o tspec.o io.o tune.o)
OBJS_remind = $(MB)/cmd/win/remind/remind.o $(WIN_LIB)
CHMEM_remind := 2304	# K.8 (ACK8.3: 4.0 KB open with ~1.8 KB data+bss):
			# all stack, ~1.7 KB used (nattest memuse).  No heap:
			# MM's 1.5 KB gap is checked only by brk() and a caught
			# signal, and remind never calls brk and catches none.
# Ordua (alarm, T25b): the same libraries; no malloc (alarms are read by
# name, no opendir()), no stdio, no signal handler (libgm ignores SIGPIPE),
# so no MM gap either: the stack, where timer_add() keeps 2 x 512 B while
# it saves (nattest memuse).
OBJS_alarm = $(MB)/cmd/win/alarm/alarm.o $(WIN_LIB)
CHMEM_alarm  := 2560	# K.8 (ACK8.3: 4352 B open, <= 4.5 KB): 1008 B
			# never used (nattest memuse, after a Save)
# Teklatua (usbremote, T28d, spec R11.3.5): libgm and libhid, no libapp;
# no malloc, no stdio, no signal handler, so no MM gap (K.8, #251): the
# stack holds the 256 B layout and the record and event buffers.
OBJS_usbremote = $(MB)/cmd/win/usbremote/usbremote.o \
		 $(MB)/cmd/win/usbremote/scripts.o \
		 $(GM_WIN_O) $(MB)/cmd/win/lib/hid.o
$(MB)/cmd/win/usbremote/usbremote.o $(MB)/cmd/win/usbremote/scripts.o: \
		$(HID_DIR)/libhid.h apps/usbremote/scripts.h
CHMEM_usbremote := 3072	# K.8 / R11.3.5 (<= 4.5 KB open, nattest); the
			# Scripts page's pickers go deeper than the pages

# Bad USB (spec R11.3.3, T28c): the badusb command (the script engine
# ducky.c, libhid), built like the window apps (WIN_CFLAGS: one GOT word
# per object's sections), with its own copy of libhid in those flags.
# Package badusb.  Teklatua's Scripts page runs it (R11.3.4).
BU_DIR	:= apps/badusb
BUPROGS	:= badusb
$(MB)/cmd/bu/%.o: $(BU_DIR)/%.c $(BU_DIR)/ducky.h $(HID_DIR)/libhid.h \
		$(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -I$(HID_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/bu/hid.o: $(HID_DIR)/hid.c $(HID_DIR)/libhid.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
OBJS_badusb = $(MB)/cmd/bu/badusb.o $(MB)/cmd/bu/ducky.o $(MB)/cmd/bu/hid.o
CHMEM_badusb := 2048	# R11.3.3 (<= 3 KB running): the layout (256 B)
			# and the line (257 B) on the stack, no heap, no
			# handler (the stop signals are blocked and looked
			# at), so no MM gap (nattest memuse)
# The Music Player and the small utilities (issue #420): window apps like
# the ones above (WIN_CFLAGS), libgm only.  Packages music and utils.
WINAPPS	+= music clock dice passport
$(MB)/cmd/win/music/music.o $(MB)/cmd/win/music/fmf.o: apps/music/fmf.h
OBJS_music = $(MB)/cmd/win/music/music.o $(MB)/cmd/win/music/fmf.o \
	$(GM_WIN_O)
CHMEM_music := 2048	# K.8: no heap, no handler, so no MM gap; the stack
			# holds the record and event buffers and the path
$(foreach u,clock dice passport,$(eval OBJS_$(u) = $(MB)/cmd/win/utils/$(u).o \
	$(GM_WIN_O)))
OBJS_passport += $(MB)/cmd/win/lib/galtzcore.o $(MB)/cmd/win/lib/desgame.o
CHMEM_clock := 1536	# K.8: two 128 B buffers and a line on the stack
CHMEM_dice := 1536
CHMEM_passport := 2048	# struct utsname (~200 B) on the stack, the pet (~100 B) and a task in .bss
# U2F (issue #420): the window app on libu2f (src/lib/u2f: the messages,
# U2FHID, the key files, P-256 from micro-ecc in uecc/, which wants C99).
# While it is open the Flipper is a FIDO HID device.  Package u2f.
U2F_DIR	:= $(MROOT)/src/lib/u2f
WINAPPS	+= u2f
$(MB)/cmd/u2f/%.o: $(U2F_DIR)/%.c $(wildcard $(U2F_DIR)/*.h $(U2F_DIR)/uecc/*)
	@mkdir -p $(dir $@)
	@$(CC) $(filter-out -std=gnu89,$(WIN_CFLAGS)) -std=gnu99 -I$(U2F_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/u2f/u2fapp.o: apps/u2f/u2fapp.c $(GM_DIR)/gm.h $(wildcard $(U2F_DIR)/*.h)
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -I$(U2F_DIR) -MMD -MP -c $< -o $@
OBJS_u2f = $(addprefix $(MB)/cmd/u2f/,u2fapp.o u2f.o sha256.o p256.o u2fstore.o) \
	$(GM_WIN_O)
CHMEM_u2f := 4096	# K.8: P-256 on the stack (micro-ecc, ~1.5 KB at most),
			# the file text (384 B), the record buffers; no heap,
			# no handler, so no MM gap
# MIDI: the window app midi (apps/midi; the generators gen.c are host tested,
# tests/midi).  While it is open the Flipper is a USB-MIDI device.  In the
# package usbrem, with Teklatua (an update file has no room for one more).
WINAPPS	+= midi
$(MB)/cmd/win/midi/%.o: apps/midi/%.c apps/midi/gen.h $(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -MMD -MP -c $< -o $@
OBJS_midi = $(MB)/cmd/win/midi/midi.o $(MB)/cmd/win/midi/gen.o $(GM_WIN_O)
CHMEM_midi := 2048	# no heap, no handler, so no MM gap
# Tag canary (issue #507): the window app tagcan on libgm; the table and the
# follower rule (apps/canary/tagwatch.c, follow.c, host-tested) and blescan,
# all built like the window apps (WIN_CFLAGS).  The radio is the `ble`
# command, a child of the app; the app runs as the user tagcan, group ble.
# Package tagcan.
WINAPPS	+= tagcan
TAGCAN_CFLAGS = $(WIN_CFLAGS) -Iapps/canary -I$(BLESCAN_DIR)
$(MB)/cmd/win/tagcan/tagcan.o: apps/tagcan/tagcan.c apps/canary/tagwatch.h \
		apps/canary/follow.h $(BLESCAN_DIR)/blescan.h
	@mkdir -p $(dir $@)
	@$(CC) $(TAGCAN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/tagcan/%.o: apps/canary/%.c apps/canary/tagwatch.h \
		apps/canary/follow.h $(BLESCAN_DIR)/blescan.h
	@mkdir -p $(dir $@)
	@$(CC) $(TAGCAN_CFLAGS) -MMD -MP -c $< -o $@
$(MB)/cmd/win/tagcan/blescan.o: $(BLESCAN_DIR)/blescan.c $(BLESCAN_DIR)/blescan.h
	@mkdir -p $(dir $@)
	@$(CC) $(TAGCAN_CFLAGS) -MMD -MP -c $< -o $@
OBJS_tagcan = $(addprefix $(MB)/cmd/win/tagcan/,tagcan.o tagwatch.o follow.o \
		blescan.o) $(GM_WIN_O)
CHMEM_tagcan := 3584	# K.8 (<= 4.5 KB open): the tags (12 x 48 B), the
			# follower table (320 B), blescan's 640 B and the H4
			# packet; no heap, no handler, so no MM gap.  Not
			# measured yet (nattest memuse)
# sbctl (spec 16.4, R16.4.1-R16.4.7): the remote for Storz & Bickel vaporizers,
# a window app on libgm.  The protocol (sbproto.c) and the GATT client over
# /dev/ble (sbgatt.c) are host-tested (apps/sbctl, make test); the app runs as
# the user sbctl, group ble, and opens /dev/ble itself.  Package sbctl.
WINAPPS	+= sbctl
$(MB)/cmd/win/sbctl/%.o: apps/sbctl/%.c apps/sbctl/sbproto.h apps/sbctl/sbgatt.h \
		$(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@
OBJS_sbctl = $(MB)/cmd/win/sbctl/sbapp.o $(MB)/cmd/win/sbctl/sbproto.o \
		$(MB)/cmd/win/sbctl/sbgatt.o $(MB)/bleio/bleio.win.o $(GM_WIN_O)
CHMEM_sbctl := 3584	# K.8 (<= 4.5 KB open): the state (about 0.3 KB), the
			# handles (54 B), the devices (48 B), the event buffer
			# (100 B) and the stack of a register read (about
			# 0.3 KB); no heap, no handler, so no MM gap.  Not
			# measured yet (nattest memuse)
# hbscan: a read-only Bluetooth explorer for appliances (first: Haier washing
# machines, whose BLE protocol nobody has published).  A window app like sbctl;
# the GATT client is sbctl's sbgatt.c, the discovery is apps/hbscan/hbgatt.c
# (host-tested: make -C apps/hbscan test).  User hbscan (uid 28), group ble.
WINAPPS	+= hbscan
$(MB)/cmd/win/hbscan/%.o: apps/hbscan/%.c apps/hbscan/hbgatt.h apps/sbctl/sbgatt.h \
		$(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -Iapps/hbscan -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/win/hbscan/sbgatt.o: apps/sbctl/sbgatt.c apps/sbctl/sbgatt.h apps/sbctl/sbproto.h \
		$(GM_DIR)/gm.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -Iapps/sbctl -I$(BLEIO_DIR) -MMD -MP -c $< -o $@
$(MB)/cmd/win/hbscan/sbproto.o: apps/sbctl/sbproto.c apps/sbctl/sbproto.h
	@mkdir -p $(dir $@)
	@$(CC) $(WIN_CFLAGS) -Iapps/sbctl -MMD -MP -c $< -o $@
OBJS_hbscan = $(MB)/cmd/win/hbscan/hbapp.o $(MB)/cmd/win/hbscan/hbgatt.o \
		$(MB)/cmd/win/hbscan/sbgatt.o $(MB)/cmd/win/hbscan/sbproto.o $(MB)/bleio/bleio.win.o $(GM_WIN_O)
CHMEM_hbscan := 4096	# K.8 (<= 4.5 KB open): the screen lines (26 x 30 B), the
			# discovery tables (about 0.5 KB), the devices (8 x 23 B),
			# the event buffer (100 B), a read (20 B).  Not measured yet
$(MB)/cmd/furihello.o: $(FURI_DIR)/hello.c $(MB)/libfuri.a
	@mkdir -p $(dir $@)
	@$(CC) $(FURI_GUI_CFLAGS) -I$(FURI_DIR) -MMD -MP -c $< -o $@
OBJS_furihello = $(MB)/cmd/furihello.o $(FURI_LINK)
# Security tests (flipper/tests, spec rule 0.4), package tests: /usr/tests.
TESTS	:= sigret unaligned badreloc mpufrag abiexec \
	   pkgbad pkgplant sticky pwdcheck swapper swapsecret swapsmall \
	   swaptime swaptime64 swapwear regtest hidfake sgfake alarmrace \
	   notepost prwtest blktest blksecret dctest
$(foreach c,$(TESTS),$(eval OBJS_$(c) = $(MB)/cmd/test/$(c).o))
OBJS_notepost = $(MB)/cmd/test/notepost.o $(FURI_LINK)	# T23c: libapp
ifneq ($(BOARD),qemu)	# (QEMU: in UPROGS)
TESTS	+= furihello	# libfuri GUI (R5.2): OBJS_furihello above
TESTS	+= fptest	# R5.7 FPU checks (#436): OBJS_fptest above
endif
# swapsecret: swapper built with Secret: yes (A_NOSWAP, R12.28, AC12.13)
OBJS_swapsecret = $(MB)/cmd/test/swapper.o
# blksecret: blktest built with Secret: yes (12h, AC12.22: EPERM)
OBJS_blksecret = $(MB)/cmd/test/blktest.o $(MB)/blk/libblk.o
OBJS_blktest = $(MB)/cmd/test/blktest.o $(MB)/blk/libblk.o
# swapsmall: the same, a small image (placement, AC12.10)
OBJS_swapsmall = $(MB)/cmd/test/swapper.o
# swaptime64: swaptime's helper with a 64 KB image (swap-in time, #109)
OBJS_swaptime64 = $(MB)/cmd/test/swaptime.o
# regchild (issue #160): regtest's child, its own entry before crtso so
# it sees the registers exactly as exec left them (regstart.S).
$(MB)/cmd/test/regstart.o: tests/regstart.S
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -c $< -o $@
$(MB)/user/regchild.elf: $(MB)/cmd/test/regstart.o $(MB)/cmd/test/regtest.o \
		$(SHL)/stubs.o $(MB)/libc-static.a ld/user-shlibc.ld $(SHL)/shlibc-syms.ld
	@mkdir -p $(dir $@)
	@$(CC) $(MLDFLAGS) $(call lto_ld,$(1)) -Wl,-q -L$(SHL) -Tld/user-shlibc.ld \
	   -Wl,-Map=$@.map $(MB)/cmd/test/regstart.o $(MB)/cmd/test/regtest.o \
	   $(SHL)/stubs.o $(MB)/libc-static.a -lgcc -o $@
$(MB)/cmd/test/%.o: tests/%.c tests/t.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
# The hardware self test (spec 7b.3): the app and its modules, package
# stest (/usr/bin/selftest, /usr/lib/selftest/*; a short name: tar names
# of packages are at most 13 characters).
ST_MODS	:= board memory flash input av pins	# module names must not be base commands (gpio!)
STPROGS	:= selftest $(ST_MODS)
# Programs share one build directory: a module named like a base command
# would replace it (it happened with gpio).
$(if $(filter $(STPROGS),$(UPROGS) $(LIBPROGS) $(TESTS) $(TIMEDPROGS) $(APPS)),\
  $(error selftest: $(filter $(STPROGS),$(UPROGS) $(LIBPROGS) $(TESTS) $(TIMEDPROGS) $(APPS)) also names another program))
$(MB)/cmd/selftest/%.o: apps/selftest/%.c apps/selftest/st.h gui/gui.h
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -Igui -MMD -MP -c $< -o $@
$(foreach p,$(STPROGS),$(eval OBJS_$(p) = $(MB)/cmd/selftest/$(p).o $(MB)/cmd/selftest/st.o $(GUI_LINK)))
# Galtzagorriak, the city game (src/lib/galtzcity): scenes, each a small
# program, that take turns in memory, and the city as files on the card.  Its
# own package (loti_1.75.tar) and never in flash: the scenes run pieces of code
# from their own RAM, and the data of a flash program is not executable (R4a.2).
LOTI_DIR := $(MROOT)/src/lib/galtzcity
LOTI_GEN := $(MB)/galtzcity
LOTIPROGS := lotititle lotiui lotifight lotitalk lotibag lotitale lotibar lotiroom \
	lotijanusz lotimap lotipin lotivalutor lotihall lotilocal lotigong loticab lotilab lotiparl lotisphinx lotipeople lotiplan lotihaunt lotibooth lotimilk lotimall lotipub lotiquests lotisign lotiarcade lotisnail
CHMEM_lotiui := 4096	# the buffer for one piece (4.1 KB) and gui.c's frame
			# buffer are .bss; the rest is the stack
CHMEM_lotititle := 4096
CHMEM_lotifight := 4096
CHMEM_lotitalk := 4096
CHMEM_lotibag := 4096
CHMEM_lotitale := 4096
CHMEM_lotibar := 4096
CHMEM_lotiroom := 4096
CHMEM_lotijanusz := 4096
CHMEM_lotimap := 4096
CHMEM_lotipin := 4096
CHMEM_lotivalutor := 4096
CHMEM_lotigong := 4096
CHMEM_loticab := 4096
CHMEM_lotilab := 4096
CHMEM_lotiparl := 4096
CHMEM_lotisphinx := 4096
CHMEM_lotipeople := 4096
CHMEM_lotiplan := 4096
CHMEM_lotihaunt := 4096
CHMEM_lotibooth := 4096
CHMEM_lotimilk := 4096
CHMEM_lotimall := 4096
CHMEM_lotipub := 4096
CHMEM_lotiquests := 4096
CHMEM_lotisign := 4096
CHMEM_lotiarcade := 4096
CHMEM_lotisnail := 4096
CHMEM_lotilocal := 4096
CHMEM_lotihall := 4096	# as lotiui
# lotihop: from scene to scene when the memory is in pieces; no picture, so it is small.
CHMEM_lotihop := 2048
OBJS_lotihop := $(MB)/cmd/loti/lotihop.o
$(OBJS_lotihop): gui/lotihop.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@
$(eval $(call user_prog,lotihop))
# What makes the scenes smaller still (the walk by 0.7 KB, GCC 13).
LOTI_CFLAGS := -fno-tree-loop-im -fno-jump-tables -fno-tree-forwprop \
	-fno-schedule-insns2 -fno-move-loop-invariants
LOTI_HDRS := gui/loti.h gui/gui.h $(wildcard $(LOTI_DIR)/*.h) $(LOTI_GEN)/says.h $(LOTI_GEN)/quests.h
$(LOTI_GEN)/quests.h: $(LOTI_DIR)/quests.txt tools/mkquests.py tools/telling.py
	@mkdir -p $(@D)
	python3 -I tools/mkquests.py $(LOTI_DIR) $@ $(LOTI_GEN)/quests
$(LOTI_GEN)/quests: $(LOTI_GEN)/quests.h ;
$(LOTI_GEN)/says.h: $(LOTI_DIR)/says.txt $(LOTI_DIR)/cocoa.txt $(LOTI_DIR)/notices.txt tools/mkpieces.py tools/telling.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkpieces.py says $(LOTI_DIR) $@ $(LOTI_GEN)/says
$(LOTIPROGS:%=$(MB)/cmd/loti/%.o) $(MB)/cmd/loti/loti.o $(MB)/cmd/loti/lotifree.o: $(MB)/cmd/loti/%.o: gui/%.c $(LOTI_HDRS)
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) $(LOTI_CFLAGS) -Igui -I$(LOTI_DIR) -I$(LOTI_GEN) -MMD -MP -c $< -o $@
$(LOTI_GEN)/%.o: $(LOTI_DIR)/%.c $(LOTI_HDRS)
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) $(LOTI_CFLAGS) -I$(LOTI_DIR) -I$(LOTI_GEN) -MMD -MP -c $< -o $@
$(foreach p,$(LOTIPROGS),$(eval OBJS_$(p) = $(MB)/cmd/loti/$(p).o $(MB)/cmd/loti/loti.o \
	$(LOTI_GEN)/citycore.o $(LOTI_GEN)/namecore.o $(GUI_LINK)))
OBJS_lotititle += $(LOTI_GEN)/sync.o
OBJS_lotiui += $(LOTI_GEN)/piece.o $(LOTI_GEN)/view.o $(LOTI_GEN)/questsig.o $(LOTI_GEN)/waycore.o
OBJS_lotiquests += $(LOTI_GEN)/questcore.o $(LOTI_GEN)/questsig.o $(LOTI_GEN)/waycore.o
OBJS_lotifight += $(LOTI_GEN)/piece.o
OBJS_lotitalk += $(LOTI_GEN)/piece.o $(LOTI_GEN)/rats.o
OBJS_lotibag += $(LOTI_GEN)/piece.o $(LOTI_GEN)/discord.o
OBJS_lotitale += $(LOTI_GEN)/discord.o
OBJS_lotibar += $(LOTI_GEN)/barcore.o $(LOTI_GEN)/piece.o $(LOTI_GEN)/view.o
OBJS_lotiroom += $(LOTI_GEN)/roomcore.o
OBJS_lotipin += $(LOTI_GEN)/pincore.o
OBJS_lotiarcade += $(LOTI_GEN)/pongcore.o $(LOTI_GEN)/arcadecore.o
OBJS_lotigong += $(MB)/cmd/loti/lotifree.o $(LOTI_GEN)/freecore.o $(LOTI_GEN)/gongcore.o $(LOTI_GEN)/palcore.o $(LOTI_GEN)/view.o
OBJS_loticab += $(LOTI_GEN)/cabcore.o $(LOTI_GEN)/view.o
OBJS_lotiparl += $(LOTI_GEN)/parlcore.o $(LOTI_GEN)/view.o
OBJS_lotisphinx += $(LOTI_GEN)/sphinxcore.o $(LOTI_GEN)/view.o
OBJS_lotihaunt += $(LOTI_GEN)/view.o
OBJS_lotisnail += $(LOTI_GEN)/view.o
OBJS_lotimilk += $(LOTI_GEN)/view.o
OBJS_lotisign += $(LOTI_GEN)/quizcore.o
OBJS_lotimall += $(LOTI_GEN)/mallcore.o $(LOTI_GEN)/view.o
OBJS_lotipub += $(LOTI_GEN)/beltcore.o $(LOTI_GEN)/forkcore.o $(LOTI_GEN)/view.o
OBJS_lotilab += $(LOTI_GEN)/labcore.o $(LOTI_GEN)/view.o
OBJS_lotihall += $(LOTI_GEN)/piece.o $(LOTI_GEN)/view.o $(LOTI_GEN)/hallcore.o
# The files of the city, made on the PC.
LOTI_DATA := world names beings rats people folk tiles sprites says cocoa notices quests pins registry trades apple.pbm title.pbm map.pbm praga.pbm wilanow.pbm
$(LOTI_GEN)/world: $(LOTI_DIR)/warsaw.world
	@mkdir -p $(dir $@)
	cp $< $@
$(LOTI_GEN)/apple.pbm $(LOTI_GEN)/map.pbm $(LOTI_GEN)/praga.pbm $(LOTI_GEN)/wilanow.pbm: $(LOTI_GEN)/%.pbm: $(LOTI_DIR)/%.pbm
	@mkdir -p $(dir $@)
	cp $< $@
$(LOTI_GEN)/title.pbm: tools/mktitle.py
	@mkdir -p $(dir $@)
	python3 -I tools/mktitle.py $@
$(LOTI_GEN)/says $(LOTI_GEN)/cocoa $(LOTI_GEN)/notices: $(LOTI_GEN)/says.h ;
$(LOTI_GEN)/names: $(LOTI_DIR)/names.txt tools/mknames.py
	@mkdir -p $(dir $@)
	python3 -I tools/mknames.py $< $@
$(LOTI_GEN)/beings: $(LOTI_DIR)/beings.txt tools/mkbeings.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkbeings.py $< $@
$(LOTI_GEN)/rats: $(LOTI_DIR)/rats.txt tools/mkrats.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkrats.py $< $@
$(LOTI_GEN)/people: $(LOTI_DIR)/people.txt $(LOTI_DIR)/beings.txt $(LOTI_DIR)/sprites.txt $(LOTI_DIR)/citycore.h $(LOTI_DIR)/view.h tools/mkpeople.py tools/telling.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkpeople.py $(LOTI_DIR) $@
$(LOTI_GEN)/folk: $(LOTI_DIR)/folk.txt tools/mkfolk.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkfolk.py $< $@
$(LOTI_GEN)/tiles: $(LOTI_DIR)/sprites.txt tools/mktiles.py
	@mkdir -p $(dir $@)
	python3 -I tools/mktiles.py $< $@ $(LOTI_GEN)/sprites
$(LOTI_GEN)/sprites: $(LOTI_GEN)/tiles ;
$(LOTI_GEN)/pins: $(LOTI_DIR)/pieces.txt $(LOTI_DIR)/warsaw.world tools/mkpieces.py
	@mkdir -p $(dir $@)
	python3 -I tools/mkpieces.py pins $(LOTI_DIR) $(LOTI_DIR)/warsaw.world $@
$(LOTI_GEN)/trades: $(LOTI_DIR)/trades.txt $(LOTI_DIR)/citycore.h $(LOTI_DIR)/warsaw.world $(LOTI_GEN)/says.h tools/mktrades.py
	python3 -I tools/mktrades.py $(LOTI_DIR) $(LOTI_GEN)/says.h $@
$(LOTI_GEN)/registry: $(LOTI_DIR)/pieces.txt $(LOTI_DIR)/pieces.c $(LOTI_HDRS) tools/mkpieces.py
	python3 -I tools/mkpieces.py build $(CROSS) $(LOTI_DIR) $(LOTI_GEN) $@

# The programs that use the shared libgui (alert, which also uses the furi
# library, keeps its own copy)
GUIPROGS := $(GUIAPPS) $(STPROGS) $(LOTIPROGS)
CHMEM_selftest := 5120	# opendir() mallocs a 1 KB DIR, and MM keeps 1.5 KB
			# (SAFETY_BYTES) between heap and stack: 3 KB failed on the device
CHMEM_board := 3072	# 2 x 512 B buffers (static), stdio
CHMEM_input := 2048
CHMEM_av := 2048
CHMEM_pins := 2048
CHMEM_memory := 2048
CHMEM_flash := 4096	# SHA-256 work space, opendir() (1 KB) when naming one
$(foreach p,$(filter-out $(FURIPROGS) $(GUIPROGS) $(BLEPROGS) $(STATICPROGS),$(sort $(UPROGS) $(APPS)) $(LIBPROGS) $(TESTS) $(TIMEDPROGS) $(STPROGS) $(NATPROGS) $(WINAPPS) $(BUPROGS) $(SGPROGS)),$(eval $(call user_prog,$(p))))
$(foreach p,$(FURIPROGS),$(eval $(call furi_prog,$(p))))
$(foreach p,$(GUIPROGS),$(eval $(call gui_prog,$(p))))
$(foreach p,$(BLEPROGS),$(eval $(call ble_prog,$(p))))
$(foreach p,$(STATICPROGS),$(eval $(call static_prog,$(p))))
$(foreach p,$(LTOPROGS),$(eval $(call objs_of,$(p)): LTOFLAG := -flto -ffat-lto-objects))
$(MB)/cmd/app/%.o: apps/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(UCFLAGS) -MMD -MP -c $< -o $@

# Packages (tools/mkpkg.py), shipped in /lib/pkg on the root file system.
PKGDIR	:= $(MB)/pkgs
PKGS	:= $(PKGDIR)/hello_1.0.tar $(PKGDIR)/tests_1.0.tar $(PKGDIR)/timed_2.7.tar \
	   $(PKGDIR)/stest_1.0.tar $(PKGDIR)/gmdemo_1.1.tar \
	   $(PKGDIR)/remind_1.5.tar $(PKGDIR)/alarm_2.5.tar \
	   $(PKGDIR)/badusb_1.2.tar \
	   $(PKGDIR)/usbrem_1.6.tar $(PKGDIR)/subghz_1.2.tar \
	   $(PKGDIR)/music_1.0.tar $(PKGDIR)/utils_1.7.tar $(PKGDIR)/u2f_1.2.tar \
	   $(PKGDIR)/tagcan_1.1.tar $(PKGDIR)/sbctl_1.1.tar $(PKGDIR)/hbscan_1.0.tar \
	   $(PKGDIR)/loti_1.75.tar
# Packages pkg must refuse (AC3.4, tests/pkgbad.c): data of the tests one.
BADPKGS	:= $(foreach b,dep long dotdot name abs link,$(PKGDIR)/bad/$(b).tar)
$(BADPKGS) &: tools/mkbadpkg.py
	python3 -I tools/mkbadpkg.py $(PKGDIR)/bad
$(PKGDIR)/tests_1.0.tar: $(TESTS:%=$(MB)/bin/%) $(MB)/bin/regchild $(BADPKGS) tools/mkpkg.py
	python3 -I tools/mkpkg.py -n tests -v 1.0 -o $(PKGDIR) \
	   -D "Security tests (spec Phases 1 and 3)" \
	   $(foreach t,$(TESTS),/usr/tests/$(t)=$(MB)/bin/$(t)$(COMMA)755) \
	   /usr/tests/regchild=$(MB)/bin/regchild$(COMMA)755 \
	   $(foreach b,$(BADPKGS),/usr/tests/bad/$(notdir $(b))=$(b)$(COMMA)644)
$(PKGDIR)/hello_1.0.tar: $(MB)/bin/hello tools/mkpkg.py
	python3 -I tools/mkpkg.py -n hello -v 1.0 -o $(PKGDIR) \
	   -D "Kaixo! The first Galtzagorriak app" /usr/bin/hello=$<
# Timers and alerts (spec F.2, R7b.4): INIT runs /usr/lib/timed.
$(PKGDIR)/timed_2.7.tar: $(TIMEDPROGS:%=$(MB)/bin/%) tools/mkpkg.py \
		rootfs/timed.postinst
	python3 -I tools/mkpkg.py -n timed -v 2.7 -o $(PKGDIR) \
	   --postinst rootfs/timed.postinst \
	   -D "Timers and alerts for apps (timed, alert)" \
	   $(foreach p,$(TIMEDPROGS),/usr/lib/$(p)=$(MB)/bin/$(p)$(COMMA)755)
# The native apps (spec 7b.1, 7b.2): their own users, the launcher line.
# remind 1.1 (T25a): a window app (Type: window), ended on Back.
$(PKGDIR)/remind_1.5.tar: $(MB)/bin/remind tools/mkpkg.py rootfs/remind.postinst \
		rootfs/remind.prerm
	python3 -I tools/mkpkg.py -n remind -v 1.5 -d timed -o $(PKGDIR) \
	   --timers --notify reminder --flash --window --background exit \
	   -i @bell --postinst rootfs/remind.postinst --prerm rootfs/remind.prerm \
	   -D "Kanpaia: reminders (once, daily, every N minutes)" /usr/bin/remind=$<
# Ordua: a window app (spec K.8, T25b), ended on Back (Background: exit).
# set-gid gui (10): Ordua opens /dev/speaker for Try, then drops it (#480)
$(PKGDIR)/alarm_2.5.tar: $(MB)/bin/alarm tools/mkpkg.py rootfs/alarm.postinst \
		rootfs/alarm.prerm
	python3 -I tools/mkpkg.py -n alarm -v 2.5 -d timed -o $(PKGDIR) \
	   --timers --notify alarm --flash --window --background exit \
	   -i @alarm --postinst rootfs/alarm.postinst --prerm rootfs/alarm.prerm \
	   -D "Ordua: alarm clock with a desk clock (window app)" /usr/bin/alarm=$<,2755:10
# Teklatua (spec R11.3.5, T28d), package usbrem (a tar name is at most 14
# characters): a window app as the user usbremote
# (group usb), ended on Back; jiggle (R11.3.6) is its own command.  MIDI
# (apps/midi, set-uid root for /dev/mtpline) runs as usbremote too.
$(PKGDIR)/usbrem_1.6.tar: $(MB)/bin/usbremote $(MB)/bin/midi tools/mkpkg.py \
		rootfs/usbremote.postinst rootfs/usbremote.prerm
	python3 -I tools/mkpkg.py -n usbrem -v 1.6 -o $(PKGDIR) \
	   --flash --window --background exit -i @usb \
	   --postinst rootfs/usbremote.postinst --prerm rootfs/usbremote.prerm \
	   -D "Teklatua: keyboard, mouse, media keys, game pad, scripts; MIDI (window apps)" \
	   /usr/bin/usbremote=$< /usr/bin/midi=$(MB)/bin/midi$(COMMA)4755

# Bad USB (spec R11.3.3): the badusb command, the example
# scripts in /ext/badusb (/home/flipper/badusb: the package's files, an
# upgrade puts them back) and the German layout (libhid has US built in).
BU_EX	:= $(wildcard $(BU_DIR)/examples/*.txt)
$(PKGDIR)/badusb_1.2.tar: $(MB)/bin/badusb tools/mkpkg.py \
		rootfs/badusb.postinst $(BU_EX) \
		$(HID_DIR)/layouts/de-DE.kl
	python3 -I tools/mkpkg.py -n badusb -v 1.2 -o $(PKGDIR) --flash \
	   --postinst rootfs/badusb.postinst \
	   -D "DuckyScript as a USB keyboard: the badusb command" \
	   /usr/bin/badusb=$(MB)/bin/badusb \
	   /usr/share/hid/layouts/de-DE.kl=$(HID_DIR)/layouts/de-DE.kl$(COMMA)644 \
	   $(foreach e,$(BU_EX),/home/flipper/badusb/$(notdir $(e))=$(e)$(COMMA)644)
# Sub-GHz (spec Phase 9, issue #302): the subghz command with every
# Unleashed protocol (libsubghz), in place in flash; the user's keystore
# goes to /home/flipper/subghz/assets (D.3: none shipped).
$(PKGDIR)/subghz_1.2.tar: $(MB)/bin/subghz tools/mkpkg.py
	python3 -I tools/mkpkg.py -n subghz -v 1.2 -o $(PKGDIR) --flash-required \
	   -D "Sub-GHz remotes: rx, decode, tx, tx_from_file, chat (Unleashed protocols)" \
	   /usr/bin/subghz=$(MB)/bin/subghz
# U2F (issue #420): the app (set-uid root for /dev/mtpline, then the user
# u2f, group usb), its folder
# /ext/u2f/assets made by the postinst; no certificate or key shipped.
$(PKGDIR)/u2f_1.2.tar: $(MB)/bin/u2f tools/mkpkg.py rootfs/u2f.postinst \
		rootfs/u2f.prerm
	python3 -I tools/mkpkg.py -n u2f -v 1.2 -o $(PKGDIR) --flash \
	   --window --background exit -i @usb \
	   --postinst rootfs/u2f.postinst --prerm rootfs/u2f.prerm \
	   -D "U2F security key" \
	   /usr/bin/u2f=$(MB)/bin/u2f$(COMMA)4755
# Tag canary (issue #507): the app as the user tagcan (group ble, which
# alone may open /dev/ble besides root); it needs the `ble` command of base.
$(PKGDIR)/tagcan_1.1.tar: $(MB)/bin/tagcan tools/mkpkg.py rootfs/tagcan.postinst \
		rootfs/tagcan.prerm
	python3 -I tools/mkpkg.py -n tagcan -v 1.1 -o $(PKGDIR) --flash \
	   --window --background exit -i @ble \
	   --postinst rootfs/tagcan.postinst --prerm rootfs/tagcan.prerm \
	   -D "Tag canary: trackers around you, the ones that follow you (window app)" \
	   /usr/bin/tagcan=$(MB)/bin/tagcan
# sbctl (spec 16.4): the app as the user sbctl (group ble); it opens /dev/ble
# itself, so Bluetooth must be on (Settings > Bluetooth, or: ble up).
$(PKGDIR)/sbctl_1.1.tar: $(MB)/bin/sbctl tools/mkpkg.py rootfs/sbctl.postinst \
		rootfs/sbctl.prerm
	python3 -I tools/mkpkg.py -n sbctl -v 1.1 -o $(PKGDIR) --flash \
	   --window --background exit -i @ble \
	   --postinst rootfs/sbctl.postinst --prerm rootfs/sbctl.prerm \
	   -D "S&B remote: Storz & Bickel Venty, Veazy, Volcano and Crafty over Bluetooth (window app)" \
	   /usr/bin/sbctl=$(MB)/bin/sbctl
# hbscan: BLE Devices explorer, the app as the user hbscan (group ble); Bluetooth
# must be on (Settings > Bluetooth, or: ble up).
$(PKGDIR)/hbscan_1.0.tar: $(MB)/bin/hbscan tools/mkpkg.py rootfs/hbscan.postinst \
		rootfs/hbscan.prerm
	python3 -I tools/mkpkg.py -n hbscan -v 1.0 -o $(PKGDIR) --flash \
	   --window --background exit -i @ble \
	   --postinst rootfs/hbscan.postinst --prerm rootfs/hbscan.prerm \
	   -D "BLE Devices: read-only Bluetooth explorer, scan and list what a device offers (window app)" \
	   /usr/bin/hbscan=$(MB)/bin/hbscan
# The Music Player (issue #420): the app and one scale to try it in
# /ext/music_player (/home/flipper/music_player); the songs are the user's.
$(PKGDIR)/music_1.0.tar: $(MB)/bin/music tools/mkpkg.py rootfs/music.postinst \
		rootfs/music.prerm apps/music/scale.fmf
	python3 -I tools/mkpkg.py -n music -v 1.0 -o $(PKGDIR) --flash \
	   --window --background exit -i @music \
	   --postinst rootfs/music.postinst --prerm rootfs/music.prerm \
	   -D "Music Player: FMF and RTTTL songs on the speaker (window app)" \
	   /usr/bin/music=$(MB)/bin/music \
	   /home/flipper/music_player/scale.fmf=apps/music/scale.fmf$(COMMA)644
# Clock, Dice, Passport (issue #420): the stock small utilities.
$(PKGDIR)/utils_1.7.tar: $(MB)/bin/clock $(MB)/bin/dice $(MB)/bin/passport \
		tools/mkpkg.py rootfs/utils.postinst rootfs/utils.prerm rootfs/usr/share/pet/tasks \
		rootfs/usr/share/pet/bertso.hashes
	python3 -I tools/mkpkg.py -n utils -v 1.7 -o $(PKGDIR) --flash \
	   --window --background exit -i @clock \
	   --postinst rootfs/utils.postinst --prerm rootfs/utils.prerm \
	   -D "Clock, Dice, Passport with the galtzagorri (window apps)" \
	   /usr/bin/clock=$(MB)/bin/clock /usr/bin/dice=$(MB)/bin/dice \
	   /usr/bin/passport=$(MB)/bin/passport \
	   /usr/share/pet/tasks=rootfs/usr/share/pet/tasks$(COMMA)644 \
	   /usr/share/pet/bertso.hashes=rootfs/usr/share/pet/bertso.hashes$(COMMA)644
# The example window app (spec K.8): the program, its launcher line, and
# its source with libgm in /usr/share/examples/gui; with them the example
# desktop module of spec K.6 (battile.sh, a battery tile in three lines).
$(PKGDIR)/gmdemo_1.1.tar: $(MB)/bin/gmdemo tools/mkpkg.py rootfs/gmdemo.postinst \
		rootfs/gmdemo.prerm apps/gmdemo.c $(GM_DIR)/gm.c $(GM_DIR)/gm.h \
		apps/battile.sh
	python3 -I tools/mkpkg.py -n gmdemo -v 1.1 -o $(PKGDIR) --window --flash \
	   -i @app --postinst rootfs/gmdemo.postinst --prerm rootfs/gmdemo.prerm \
	   -D "Example window app (spec K.8): the launcher draws it" \
	   /usr/bin/gmdemo=$< \
	   /usr/share/examples/gui/gmdemo.c=apps/gmdemo.c \
	   /usr/share/examples/gui/gm.c=$(GM_DIR)/gm.c \
	   /usr/share/examples/gui/gm.h=$(GM_DIR)/gm.h \
	   /usr/share/examples/gui/battile.sh=apps/battile.sh$(COMMA)644
# Galtzagorriak, the city game: no --flash (see LOTIPROGS above).
$(PKGDIR)/loti_1.75.tar: $(LOTIPROGS:%=$(MB)/bin/%) $(MB)/bin/lotihop $(LOTI_DATA:%=$(LOTI_GEN)/%) \
		tools/mkpkg.py rootfs/loti.postinst rootfs/loti.prerm
	python3 -I tools/mkpkg.py -n loti -v 1.75 -o $(PKGDIR) -i @game \
	   --postinst rootfs/loti.postinst --prerm rootfs/loti.prerm \
	   -D "Galtzagorriak: Loti the imp wanders through Warsaw (map: OpenStreetMap contributors, ODbL)" \
	   /usr/bin/loti=$(MB)/bin/lotititle /usr/bin/lotiwalk=$(MB)/bin/lotiui /usr/bin/lotihop=$(MB)/bin/lotihop \
	   $(foreach p,$(filter-out lotititle lotiui,$(LOTIPROGS)),/usr/bin/$(p)=$(MB)/bin/$(p)) \
	   $(foreach f,$(LOTI_DATA),/usr/share/loti/$(f)=$(LOTI_GEN)/$(f)$(COMMA)644) \
	   /usr/share/loti/README=$(LOTI_DIR)/warsaw.README$(COMMA)644
# The hardware self test (spec 7b.3).
$(PKGDIR)/stest_1.0.tar: $(STPROGS:%=$(MB)/bin/%) tools/mkpkg.py \
		rootfs/selftest.postinst rootfs/selftest.prerm \
		$(ST_MODS:%=rootfs/selftest/%.d)
	python3 -I tools/mkpkg.py -n stest -v 1.0 -o $(PKGDIR) \
	   --postinst rootfs/selftest.postinst --prerm rootfs/selftest.prerm \
	   -D "Hardware self test (spec 7b.3)" \
	   /usr/bin/selftest=$(MB)/bin/selftest$(COMMA)755 \
	   $(foreach m,$(ST_MODS),/usr/lib/selftest/$(m)=$(MB)/bin/$(m)$(COMMA)755) \
	   $(foreach m,$(ST_MODS),/usr/lib/selftest/$(m).d=rootfs/selftest/$(m).d$(COMMA)644)
# The system programs as a package, to update a running Flipper over the
# cable (tools/flsend build/flipper/minix/pkgs/base_$(BASE_VER).tar) instead
# of rewriting the card.  Raise BASE_VER for every update sent.
BASE_VER := 11.0
BASEPKG	:= $(PKGDIR)/base_$(BASE_VER).tar
# The nfc service scanner's example AID dictionary (#451): public AIDs
# only (D.3); the user's own copy goes to /home/flipper/nfc/assets.
AID_EXAMPLE := rootfs/usr/share/nfc/aid_scan.nfc
$(BASEPKG): $(UPROGS:%=$(MB)/bin/%) $(LIBPROGS:%=$(MB)/bin/%) tools/mkpkg.py \
	    rootfs/base.postinst $(REGION_FILES) $(AID_EXAMPLE) rootfs/usr/share/skins/watch \
	    $(SYNTH_SONGS)
	python3 -I tools/mkpkg.py -n base -v $(BASE_VER) -o $(PKGDIR) \
	   --postinst rootfs/base.postinst \
	   --os $(GZ_RELEASE) \
	   -D "Galtzagorriak MINIX system programs" \
	   $(foreach p,$(UPROGS),/bin/$(p)=$(MB)/bin/$(p)$(if $(filter $(p),$(SUIDPROGS)),$(COMMA)4755)$(if $(filter $(p),$(RESIDENTPROGS)),$(COMMA)1755)$(if $(call sgid_of,$(p)),$(COMMA)2755:$(call sgid_of,$(p)))) \
	   $(foreach p,$(LIBPROGS),/lib/$(p)=$(MB)/bin/$(p)$(COMMA)4755) \
	   $(foreach r,$(REGION_FILES),/usr/share/region/$(notdir $(r))=$(r)$(COMMA)644) \
	   /usr/share/nfc/aid_scan.nfc=$(AID_EXAMPLE)$(COMMA)644 \
	   /usr/share/zones=rootfs/usr/share/zones$(COMMA)644 \
	   /usr/share/synth/bolero.syn=rootfs/usr/share/synth/bolero.syn$(COMMA)644 \
	   /usr/share/holidays=rootfs/usr/share/holidays$(COMMA)644 \
	   /usr/share/skins/watch=rootfs/usr/share/skins/watch$(COMMA)644 \
	   /usr/share/namedays=rootfs/usr/share/namedays$(COMMA)644 \
	   $(foreach a,$(ALIASES),/bin/$(word 1,$(subst =, ,$(a)))=$(MB)/bin/$(word 2,$(subst =, ,$(a))))
.PHONY: base
base: $(BASEPKG)

# make update: the signed update file (spec section S, RS.17).  mkupdate.py
# builds it from minix-base.bin, the base package, the app packages and the
# release notes; tools/gzsign signs it (key: GZ_UPDATE_KEY or
# ~/.config/galtzagorriak/update.key; without one it stops and says how to
# make one); gzupdate-check.py checks it with the keys atea will trust
# (keys/release.pub and ~/.config/galtzagorriak/update.pub, RS.6).
# Until atea (T33b) the flash section starts at the image's own address.
UPDATE		:= $(MB)/Galtzagorriak.update
UPDATE_BOARD	:= $(if $(filter flipper,$(BOARD)),flipper-f7,qemu-mps2)
UPDATE_LOAD	:= $(SYS_BASE)
# The oldest release that may install the file: 0.1.5, for 0.1.4 breaks its
# swap and Rescue table (versioncheck.py; mkupdate.py refuses a value newer
# than GZ_RELEASE).  UPDATE_FROM_OLD=1: a private file for a development
# build that still calls itself 0.1.4; never publish it.
UPDATE_FROM_MIN	?= 0.1.5
UPDATE_FROM_OLD	?=
FROM_CHECK	= --from-min $(UPDATE_FROM_MIN) $(if $(filter 1,$(UPDATE_FROM_OLD)),--from-old)
# test and demo packages are not part of a release (at most 16 sections)
UPDATE_NOT	:= tests hello stest gmdemo
UPDATE_PKGS	:= $(foreach p,$(PKGS),$(if $(filter $(UPDATE_NOT),\
		   $(firstword $(subst _, ,$(notdir $(p))))),,$(p)))
UPDATE_KEYS	= $(wildcard keys/release.pub) \
		  $(wildcard $(HOME)/.config/galtzagorriak/update.pub)
.PHONY: update
update: $(MB)/minix-sys.bin $(BASEPKG) $(UPDATE_PKGS) $(GZBUILD) \
	tools/mkupdate.py tools/gzsign tools/gzupdate-check.py
	@python3 -I tools/versioncheck.py $(FROM_CHECK) --only-from \
	   $(MROOT)/include/minix/gzversion.h $(MROOT)/CHANGELOG.md
	python3 -I tools/mkupdate.py -o $(UPDATE).tmp \
	   --version-h $(MROOT)/include/minix/gzversion.h \
	   --changelog $(MROOT)/CHANGELOG.md --gzbuild $(GZBUILD) \
	   --libc $(SHL)/libc.json --furi $(SHF)/furi.json \
	   --board $(UPDATE_BOARD) --flash $(MB)/minix-sys.bin \
	   --load $(UPDATE_LOAD) --root $(BASEPKG) \
	   --from-min $(UPDATE_FROM_MIN) $(UPDATE_PKGS:%=--pkg %)
	python3 -I tools/gzsign $(UPDATE).tmp || { rm -f $(UPDATE).tmp; exit 1; }
	@keys="$(strip $(UPDATE_KEYS))"; \
	if [ -z "$$keys" ]; then \
	   keys=$$(python3 -I tools/gzsign --pub) || exit 1; \
	   echo "update: no keys/release.pub or ~/.config/galtzagorriak/update.pub:" \
	        "no atea slot would trust this file; checking with its own key"; \
	fi; \
	python3 -I tools/gzupdate-check.py --board $(UPDATE_BOARD) -v \
	   $$(for k in $$keys; do printf -- '--key %s ' $$k; done) $(UPDATE).tmp \
	   || { rm -f $(UPDATE).tmp; exit 1; }
	mv $(UPDATE).tmp $(UPDATE)
	cd $(MB) && sha512sum $(notdir $(UPDATE)) > $(notdir $(UPDATE)).sha512
	@echo "update: $(UPDATE) and .sha512"
# The ACS.1 bad files, checked on the host (needs no build).
.PHONY: updatetest
updatetest:
	python3 -I tools/updatetest.py -o $(MB)/updatetest --board $(UPDATE_BOARD)
# QEMU: a real update file for the apply test (tools/gzapplytest.py): this
# build's minix-base.bin and base package, this build's epoch (the test
# runs `gzupdate apply -e` with a lower one), signed with updatetest's
# throw-away key, in /lib/gzu/apply.upd.  One app package, for the restore
# after a card rewrite (tools/homerewrite.py).
ifeq ($(BOARD),qemu)
GZU_APPLY := $(MB)/gzu/apply.upd
$(GZU_APPLY): $(GZU_RUN) $(MB)/minix-base.bin $(BASEPKG) $(GZBUILD) \
		$(PKGDIR)/hello_1.0.tar \
		tools/mkupdate.py tools/gzsign
	python3 -I tools/mkupdate.py -o $@.tmp \
	   --version-h $(MROOT)/include/minix/gzversion.h \
	   --changelog $(MROOT)/CHANGELOG.md --gzbuild $(GZBUILD) \
	   --libc $(SHL)/libc.json --furi $(SHF)/furi.json \
	   --board qemu-mps2 --flash $(MB)/minix-base.bin --load 0 \
	   --root $(BASEPKG) --pkg $(PKGDIR)/hello_1.0.tar
	python3 -I tools/gzsign --key $(MB)/updatetest/trusted.key $@.tmp
	mv $@.tmp $@
endif
.PHONY: pkgs
pkgs: $(PKGS)

# Convert ELF -> MINIX a.out with the chmem value above (default 6 KB).
$(MB)/bin/%: $(MB)/user/%.elf tools/elf2mnx.py minix.mk \
		$(if $(filter 1,$(SHLIBC)),$(SHL)/libc.json)
	@mkdir -p $(dir $@)
	@python3 -I tools/elf2mnx.py $< $@ $(if $(CHMEM_$*),--stack $(CHMEM_$*)) \
	   $(if $(filter $*,$(SECRETPROGS)),--secret) \
	   $(if $(filter $*,$(STATICPROGS)),,$(ELF2MNX_LIBC)) \
	   $(ELF2MNX_FURI) $(ELF2MNX_GUI) $(ELF2MNX_BLE)
$(if $(filter 1,$(SHLIBC)),$(FURIPROGS:%=$(MB)/bin/%)): $(SHF)/furi.json
$(if $(filter 1,$(SHLIBC)),$(GUIPROGS:%=$(MB)/bin/%)): $(SHG)/gui.json
$(if $(filter 1,$(SHLIBC)),$(BLEPROGS:%=$(MB)/bin/%)): $(SHB)/ble.json

# Root file system: rootfs/proto -> fs.img (dd to the SD card partition)
# and disk.img (MBR + partition 1, the QEMU "SD card").  @BINFILES@ in the
# proto becomes one entry per program.
$(MB)/proto: rootfs/proto minix.mk tools/mkproto.py $(PKGS) $(GZU_RUN) \
		$(GZU_APPLY)
	@mkdir -p $(MB)
	python3 -I tools/mkproto.py $< $@ $(MB)/bin "$(UPROGS)" "$(ALIASES)" \
	   "$(PKGS)" "$(SUIDPROGS) $(SGIDPROGS) $(RESIDENTPROGS:%=%+t)" $(if $(GZU_RUN),$(dir $(GZU_RUN)))
# The QEMU disk is as big as the SD card (sparse), so the first boot can
# partition it like the real card.
$(MB)/fs.img $(MB)/disk.img: $(MB)/proto tools/mkfsimg.py \
		$(wildcard rootfs/etc/*) $(UPROGS:%=$(MB)/bin/%) $(LIBPROGS:%=$(MB)/bin/%)
	python3 -I tools/mkfsimg.py $(MB)/proto $(MB)/fs.img --root . \
	   --mbr $(MB)/disk.img --disk-mb $(CARD_MB)

# SD card image: MBR + the 32 MB root partition, trimmed to the part in use.
# Write it to the WHOLE card (dd of=/dev/sdX); the first boot adds /usr,
# swap and /home in the rest (/etc/setup).
CARD_MB	?= 3800
$(MB)/card.img: $(MB)/proto tools/mkfsimg.py \
		$(wildcard rootfs/etc/*) $(UPROGS:%=$(MB)/bin/%) $(LIBPROGS:%=$(MB)/bin/%)
	python3 -I tools/mkfsimg.py $(MB)/proto $(MB)/root.img --root . --trim \
	   --mbr $@

.PHONY: minix minix-run minix-flash libc disk card ramcheck latcheck

# The latency trace build (spec R0.8e): the same system with the kernel's
# event ring (arm/lat.c); flash it, then run lat on the device.
latcheck:
	$(MAKE) LATTRACE=1 BOARD=$(BOARD) minix base
	@echo "Latency build: build/$(BOARD)-lat/minix/minix.bin and its base"
	@echo "package; flash both, then run 'lat -w 30' while testing."

# Static RAM of the system images against ram-budget.txt (spec rule 0.3).
# Version numbers and CHANGELOG.md agree (spec J.4); run with ramcheck.
.PHONY: versioncheck
versioncheck:
	@python3 -I tools/versioncheck.py $(FROM_CHECK) $(MROOT)/include/minix/gzversion.h \
	   $(MROOT)/CHANGELOG.md
# The Year-2038 audit (spec R2d.7): no time in an int or a long in the
# sources that are built; run with ramcheck and make check.
TIMECHECK_SRC := $(CMDS:%=$(MROOT)/src/commands/simple/%.c) \
	   $(MROOT)/src/commands/sh $(MROOT)/src/commands/mined \
	   $(MROOT)/src/commands/reboot/halt.c $(MROOT)/src/commands/reboot/log.c \
	   cmds gui apps lib/app tests m2 $(MROOT)/src/tools/init.c \
	   $(MROOT)/src/commands/settings \
	   $(LIBDIRS:%=$(MROOT)/src/lib/%) $(MROOT)/include
.PHONY: timecheck check
timecheck:
	@python3 -I tools/timecheck.py $(TIMECHECK_SRC)
check: versioncheck timecheck
ramcheck: $(MB)/minix.bin versioncheck timecheck bsscheck
	@python3 -I tools/ramcheck.py ram-budget.txt $(MB)/kernel.elf \
	   $(MB)/mm.elf $(MB)/fs.elf $(MB)/init.elf
# No base program above 4 KB of .bss except those in bss-exceptions.txt
# (spec R2a.5); run with ramcheck.
.PHONY: bsscheck
bsscheck: $(UPROGS:%=$(MB)/user/%.elf) $(LIBPROGS:%=$(MB)/user/%.elf)
	@python3 -I tools/bsscheck.py bss-exceptions.txt 4096 $^
# Flash size of every user program against size-budget.txt (the slim-down of
# the programs in flash starts with this report); SIZEREPORT_TOP=0 lists all.
.PHONY: sizecheck
sizecheck: $(UPROGS:%=$(MB)/user/%.elf) $(LIBPROGS:%=$(MB)/user/%.elf)
	@python3 -I tools/sizereport.py size-budget.txt $^
card: $(MB)/card.img
# QEMU: the test tools (tools/powercut.py and the ones built on it) boot
# with minix-seed.bin, the installed region of minix-base.bin: the base set
# in flash as on the Flipper (hal/qemu/board.c copies it in at power-on).
disk: $(MB)/disk.img $(if $(filter qemu,$(BOARD)),$(MB)/minix-seed.bin)
$(MB)/minix-seed.bin: $(MB)/minix-base.bin
	python3 -I -c "import sys; open(sys.argv[2], 'wb').write(open(sys.argv[1], 'rb').read()[0x48000:])" $< $@
minix: $(MB)/minix.bin
libc: $(MB)/libc.a

QEMU_MINIX := qemu-system-arm -M mps2-an386 -nographic -monitor none \
	   -serial stdio -semihosting-config enable=on,target=native,userspace=on

# The M2 self-test took 97 s under QEMU 10.0 (Debian 13) once #152 added
# the FPU checks: 90 s cut it off at its last test.  Slower hosts and a
# growing test list need room; a real hang still ends.
# INIT=m2: QEMU's second serial line (/dev/mtpline, spec R10.4) is a
# socket with tools/mtphost.py on it; m2test's mtpd test serves it, and
# its log follows QEMU's output.
MTPSOCK	:= $(MB)/mtpline.sock
M2TO	?= 240		# seconds QEMU gets for the M2 run
minix-run: $(MB)/$(if $(filter m2,$(INIT)),minix-m2.bin,minix.bin) $(MB)/disk.img
	@test "$(BOARD)" = qemu || { echo "minix-run needs BOARD=qemu"; exit 1; }
ifeq ($(INIT),m2)
	@rm -f $(MTPSOCK) $(MB)/mtphost.log
	@python3 -I tools/mtphost.py test --unix $(MTPSOCK) --name-max 14 \
	   --quick --wait 30 > $(MB)/mtphost.log 2>&1 & \
	timeout $(M2TO) $(QEMU_MINIX) -device loader,file=$<,addr=0 \
	   -chardev socket,id=mtp,path=$(MTPSOCK),server=on,wait=off \
	   -serial chardev:mtp; \
	r=$$?; wait; cat $(MB)/mtphost.log; rm -f $(MTPSOCK); exit $$r
else
	timeout $(M2TO) $(QEMU_MINIX) -device loader,file=$<,addr=0
endif

minix-flash: $(MB)/minix.bin
	@test "$(BOARD)" = flipper || { echo "minix-flash needs BOARD=flipper"; exit 1; }
	dfu-util -a 0 -s 0x08000000:leave -D $<

-include $(shell find $(MB) -name '*.d' 2>/dev/null)

# Objects that print the build id.
$(MB)/kernel/tty.c.o $(MB)/cmd/port/ver.o $(MB)/mm/alloc.c.o \
		$(MB)/mm/finst.c.o: $(GZBUILD)
