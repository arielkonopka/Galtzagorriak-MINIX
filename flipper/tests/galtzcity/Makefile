# Galtzagorriak rules, world, beings, rats and pieces: host unit tests.
#   make test    build and run them with the host compiler
# The registry needs a compiler for the ARM; without one a host stand-in with
# the same records is made, because the tests never run the ARM code.
CC	?= cc
CC_DIR	= ../../../src/lib/galtzcity
TOOLS	= ../../tools
CROSS	?= $(shell command -v arm-none-eabi-gcc >/dev/null && echo arm-none-eabi-)
CFLAGS	?= -O2 -Wall -Wextra -std=c99 -D_XOPEN_SOURCE=700 \
	   -fsanitize=address,undefined -g
MKPIECES = python3 -I $(TOOLS)/mkpieces.py
PSRC	= $(CC_DIR)/pieces.txt $(CC_DIR)/pieces.c $(CC_DIR)/piece.h $(CC_DIR)/citycore.h $(TOOLS)/mkpieces.py
FILES	= beings rats registry pins trades people folk

test: test_city test_keys test_sync $(FILES) names sprites
	@awk '/^#define CS_GAME/ { h = tolower($$3) } match($$0, /loti_[0-9]+\.[0-9]+/) && !v { v = substr($$0, RSTART + 5, RLENGTH - 5) } \
	  END { split(v, n, "."); w = sprintf("0x%02x%02x", n[1], n[2]); if (h != w) { print "CS_GAME in sync.h is " h ", loti " v " needs " w; exit 1 } }' \
	  $(CC_DIR)/sync.h ../../minix.mk
	./test_sync
	./test_city $(CC_DIR)/warsaw.world $(FILES)
	./test_keys $(CC_DIR)

names: $(CC_DIR)/names.txt $(TOOLS)/mknames.py
	python3 -I $(TOOLS)/mknames.py $(CC_DIR)/names.txt $@

beings: $(CC_DIR)/beings.txt $(TOOLS)/mkbeings.py
	python3 -I $(TOOLS)/mkbeings.py $(CC_DIR)/beings.txt $@

rats: $(CC_DIR)/rats.txt $(TOOLS)/mkrats.py
	python3 -I $(TOOLS)/mkrats.py $(CC_DIR)/rats.txt $@

people: $(CC_DIR)/people.txt $(CC_DIR)/beings.txt $(CC_DIR)/sprites.txt $(CC_DIR)/citycore.h $(CC_DIR)/view.h $(TOOLS)/mkpeople.py $(TOOLS)/telling.py
	python3 -I $(TOOLS)/mkpeople.py $(CC_DIR) $@

folk: $(CC_DIR)/folk.txt $(TOOLS)/mkfolk.py
	python3 -I $(TOOLS)/mkfolk.py $(CC_DIR)/folk.txt $@

says.h: $(CC_DIR)/says.txt $(CC_DIR)/cocoa.txt $(CC_DIR)/notices.txt $(TOOLS)/mkpieces.py $(TOOLS)/telling.py
	$(MKPIECES) says $(CC_DIR) $@ says

quests.h: $(CC_DIR)/quests.txt $(TOOLS)/mkquests.py $(TOOLS)/telling.py
	python3 -I $(TOOLS)/mkquests.py $(CC_DIR) $@ quests

native.c: $(PSRC)
	$(MKPIECES) native $(CC_DIR) $@

pins: $(PSRC) $(CC_DIR)/warsaw.world
	$(MKPIECES) pins $(CC_DIR) $(CC_DIR)/warsaw.world $@

trades: $(CC_DIR)/trades.txt $(CC_DIR)/citycore.h $(CC_DIR)/warsaw.world says.h $(TOOLS)/mktrades.py
	python3 -I $(TOOLS)/mktrades.py $(CC_DIR) says.h $@

registry: $(PSRC) says.h
	$(MKPIECES) build "$(CROSS)" $(CC_DIR) . $@

SRC	= test_city.c native.c test_pong.c $(CC_DIR)/citycore.c $(CC_DIR)/namecore.c $(CC_DIR)/piece.c $(CC_DIR)/rats.c \
	  $(CC_DIR)/discord.c $(CC_DIR)/view.c $(CC_DIR)/barcore.c $(CC_DIR)/roomcore.c $(CC_DIR)/hallcore.c \
	  $(CC_DIR)/pincore.c $(CC_DIR)/pongcore.c $(CC_DIR)/arcadecore.c $(CC_DIR)/gongcore.c $(CC_DIR)/palcore.c $(CC_DIR)/cabcore.c $(CC_DIR)/labcore.c $(CC_DIR)/parlcore.c $(CC_DIR)/sphinxcore.c $(CC_DIR)/mallcore.c $(CC_DIR)/forkcore.c $(CC_DIR)/beltcore.c $(CC_DIR)/quizcore.c $(CC_DIR)/freecore.c $(CC_DIR)/questcore.c $(CC_DIR)/questsig.c $(CC_DIR)/waycore.c
# Each file by itself: make -j compiles them side by side.
CDEPS	= says.h quests.h $(PSRC) $(CC_DIR)/citycore.h $(CC_DIR)/namecore.h $(CC_DIR)/rats.h $(CC_DIR)/discord.h $(CC_DIR)/view.h $(CC_DIR)/barcore.h $(CC_DIR)/forkcore.h $(CC_DIR)/beltcore.h $(CC_DIR)/quizcore.h $(CC_DIR)/freecore.h $(CC_DIR)/questcore.h $(CC_DIR)/waycore.h $(CC_DIR)/roomcore.h $(CC_DIR)/hallcore.h $(CC_DIR)/mallcore.h $(CC_DIR)/pincore.h $(CC_DIR)/pongcore.h $(CC_DIR)/arcadecore.h $(CC_DIR)/gongcore.h $(CC_DIR)/palcore.h $(CC_DIR)/cabcore.h $(CC_DIR)/labcore.h $(CC_DIR)/parlcore.h $(CC_DIR)/sphinxcore.h
COBJ	= $(addprefix city.o/,$(notdir $(SRC:.c=.o)))
# test_city.c itself without optimising: that takes minutes, and its checks do not run faster
city.o/test_city.o: test_city.c native.c $(CDEPS)
	@mkdir -p city.o
	$(CC) $(CFLAGS) -O0 -I$(CC_DIR) -I. -c test_city.c -o $@
city.o/test_pong.o: test_pong.c $(CDEPS)
	@mkdir -p city.o
	$(CC) $(CFLAGS) -I$(CC_DIR) -I. -c test_pong.c -o $@
city.o/native.o: native.c $(CDEPS)
	@mkdir -p city.o
	$(CC) $(CFLAGS) -I$(CC_DIR) -I. -c native.c -o $@
city.o/%.o: $(CC_DIR)/%.c $(CDEPS)
	@mkdir -p city.o
	$(CC) $(CFLAGS) -I$(CC_DIR) -I. -c $< -o $@
test_city: $(COBJ)
	$(CC) $(CFLAGS) -o $@ $(COBJ)

test_sync: test_sync.c $(CC_DIR)/sync.c $(CC_DIR)/sync.h $(CC_DIR)/citycore.c $(CC_DIR)/citycore.h
	$(CC) $(CFLAGS) -D_GNU_SOURCE -I$(CC_DIR) -o $@ test_sync.c $(CC_DIR)/sync.c $(CC_DIR)/citycore.c

# The game's own programs with fake buttons (fakedev.h).
tiles: $(CC_DIR)/sprites.txt $(TOOLS)/mktiles.py
	python3 -I $(TOOLS)/mktiles.py $(CC_DIR)/sprites.txt $@ sprites
sprites: tiles ;

GUI	= ../../gui
SCENES	= ui=walk fight=fight talk=talk bag=bag tale=tale bar=bar room=room janusz=janusz map=map pin=pin valutor=valutor hall=hall local=local gong=gong cab=cab lab=lab parl=parl sphinx=sphinx people=people plan=plan haunt=haunt booth=booth milk=milk mall=mall pub=pub quests=quests sign=sign arcade=arcade snail=snail
KFLAGS	= $(CFLAGS) -D_GNU_SOURCE -I$(CC_DIR) -I$(GUI) -I.
KDEPS	= fakedev.h says.h quests.h $(PSRC) $(wildcard $(GUI)/loti*.[ch] $(GUI)/gui.[ch] $(CC_DIR)/*.h)
KNAMES	= $(foreach s,$(SCENES),$(lastword $(subst =, ,$(s))))
KOBJ	= $(KNAMES:%=keys.o/%.o) keys.o/loti.o keys.o/lotifree.o keys.o/gui.o
# Each scene is a main() of its own; make -j compiles them side by side.
define SCENE_RULE
keys.o/$(2).o: $(GUI)/loti$(1).c $(KDEPS)
	@mkdir -p keys.o
	$$(CC) $$(KFLAGS) -include fakedev.h -Dmain=main_$(2) -c $$< -o $$@
endef
$(foreach s,$(SCENES),$(eval $(call SCENE_RULE,$(firstword $(subst =, ,$(s))),$(lastword $(subst =, ,$(s))))))
keys.o/loti.o keys.o/lotifree.o: keys.o/%.o: $(GUI)/%.c $(KDEPS)
	@mkdir -p keys.o
	$(CC) $(KFLAGS) -include fakedev.h -c $< -o $@
keys.o/gui.o: $(GUI)/gui.c $(KDEPS)
	@mkdir -p keys.o
	$(CC) $(KFLAGS) -include fakedev.h -I../../../flipper/hal/common -c $< -o $@
test_keys: test_keys.c $(KDEPS) $(KOBJ) $(filter-out city.o/test_%.o,$(COBJ))
	$(CC) $(KFLAGS) -o $@ test_keys.c $(KOBJ) $(filter-out city.o/test_%.o,$(COBJ))

clean:
	-rm -rf keys.o
	-rm -rf city.o
	-rm -f test_city test_keys test_sync native.c says.h quests.h quests says cocoa notices names tiles sprites $(FILES)

.PHONY: test clean
