# Galtzagorriak for the phone: the game's sources with engine/phone.h in front.
#   make test    build for this computer, make the data files and play a little
#   make data    only the data files the app carries (build/data)
CC	?= cc
CFLAGS	?= -O2 -Wall -Wextra -std=c99
B	?= build
GAME	= ../src/lib/galtzcity
GUI	= ../flipper/gui
TOOLS	= ../flipper/tools
MKPIECES = python3 -I $(TOOLS)/mkpieces.py
PSRC	= $(GAME)/pieces.txt $(GAME)/pieces.c $(GAME)/piece.h $(TOOLS)/mkpieces.py

# program of the Flipper = its name here (phone.c)
SCENES	= title=title ui=walk fight=fight talk=talk bag=bag tale=tale bar=bar \
	  room=room janusz=janusz map=map pin=pin valutor=valutor \
	  hall=hall local=local gong=gong cab=cab lab=lab parl=parl sphinx=sphinx people=people plan=plan haunt=haunt booth=booth milk=milk mall=mall pub=pub quests=quests sign=sign arcade=arcade snail=snail
CORE	= citycore namecore piece rats discord view barcore roomcore pincore pongcore arcadecore gongcore palcore cabcore labcore parlcore sphinxcore hallcore mallcore forkcore beltcore quizcore sync freecore questcore questsig waycore
ALL	= -D_GNU_SOURCE -Iengine -I$(GAME) -I$(GUI) -I$(B)/gen
FILES	= world names beings rats people folk tiles sprites ctiles csprites says cocoa notices quests pins registry \
	  trades apple.pbm title.pbm map.pbm praga.pbm wilanow.pbm
DATA	= $(FILES:%=$(B)/data/%)

test: $(B)/loti $(B)/touch data
	$(B)/touch $(B)/data/world $(B)/fight.state $(B)/pin.state $(B)/street.state
	python3 -I test/play.py $(B)/loti $(B)/data $(B)/shot.ppm $(B)/fight.state $(B)/pin.state $(B)/street.state

data: $(DATA)

# Every object is compiled again each time, over the one before.
$(B)/loti: $(B)/gen/native.c $(B)/gen/says.h $(B)/gen/quests.h engine/phone.c engine/phone.h engine/touch.c \
	   engine/touch.h \
	   $(wildcard $(GUI)/loti*.[ch] $(GUI)/gui.[ch] $(GAME)/*.[ch])
	@mkdir -p $(B)/obj
	for s in $(SCENES); do $(CC) $(CFLAGS) $(ALL) -include engine/phone.h \
		-Dmain=main_$${s#*=} -c $(GUI)/loti$${s%=*}.c -o $(B)/obj/$${s#*=}.o || exit 1; done
	for c in $(CORE); do $(CC) $(CFLAGS) $(ALL) -include engine/phone.h \
		-c $(GAME)/$$c.c -o $(B)/obj/$$c.o || exit 1; done
	$(CC) $(CFLAGS) $(ALL) -include engine/phone.h -c $(GUI)/loti.c -o $(B)/obj/loti.o
	$(CC) $(CFLAGS) $(ALL) -include engine/phone.h -c $(GUI)/lotifree.c -o $(B)/obj/lotifree.o
	$(CC) $(CFLAGS) $(ALL) -include engine/phone.h -I../flipper/hal/common \
		-c $(GUI)/gui.c -o $(B)/obj/gui.o
	$(CC) $(CFLAGS) -Werror $(ALL) $(LDFLAGS) -o $@ engine/phone.c engine/touch.c $(B)/gen/native.c \
		$(patsubst %,$(B)/obj/%.o,$(foreach s,$(SCENES),$(lastword $(subst =, ,$(s)))) $(CORE) loti lotifree gui)

$(B)/touch: test/touch.c engine/touch.c engine/touch.h $(wildcard $(GAME)/*.[ch])
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -g -fsanitize=address,undefined $(ALL) -o $@ test/touch.c engine/touch.c \
		$(GAME)/view.c $(GAME)/citycore.c

$(B)/gen/native.c: $(PSRC)
	@mkdir -p $(@D)
	$(MKPIECES) native $(GAME) $@

$(B)/gen/says.h: $(GAME)/says.txt $(GAME)/cocoa.txt $(GAME)/notices.txt $(TOOLS)/mkpieces.py $(TOOLS)/telling.py
	@mkdir -p $(@D) $(B)/data
	$(MKPIECES) says $(GAME) $@ $(B)/data/says

$(B)/gen/quests.h: $(GAME)/quests.txt $(TOOLS)/mkquests.py $(TOOLS)/telling.py
	@mkdir -p $(@D) $(B)/data
	python3 -I $(TOOLS)/mkquests.py $(GAME) $@ $(B)/data/quests
$(B)/data/quests: $(B)/gen/quests.h ;
$(B)/data/says $(B)/data/cocoa $(B)/data/notices: $(B)/gen/says.h ;
$(B)/data/world: $(GAME)/warsaw.world
	@mkdir -p $(@D)
	cp $< $@
$(B)/data/apple.pbm $(B)/data/map.pbm $(B)/data/praga.pbm $(B)/data/wilanow.pbm: $(B)/data/%.pbm: $(GAME)/%.pbm
	@mkdir -p $(@D)
	cp $< $@
$(B)/data/title.pbm: $(TOOLS)/mktitle.py
	@mkdir -p $(@D)
	python3 -I $< $@
$(B)/data/names: $(GAME)/names.txt $(TOOLS)/mknames.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mknames.py $< $@
$(B)/data/beings: $(GAME)/beings.txt $(TOOLS)/mkbeings.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mkbeings.py $< $@
$(B)/data/rats: $(GAME)/rats.txt $(TOOLS)/mkrats.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mkrats.py $< $@
$(B)/data/people: $(GAME)/people.txt $(GAME)/beings.txt $(GAME)/sprites.txt $(GAME)/citycore.h $(GAME)/view.h $(TOOLS)/mkpeople.py $(TOOLS)/telling.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mkpeople.py $(GAME) $@
$(B)/data/folk: $(GAME)/folk.txt $(TOOLS)/mkfolk.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mkfolk.py $< $@
$(B)/data/tiles: $(GAME)/sprites.txt $(TOOLS)/mktiles.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mktiles.py $< $@ $(B)/data/sprites
$(B)/data/sprites: $(B)/data/tiles ;
$(B)/data/ctiles: $(GAME)/sprites.txt $(TOOLS)/mktiles.py tools/mkcolour.py
	@mkdir -p $(@D)
	python3 -I tools/mkcolour.py $(TOOLS)/mktiles.py $< $@ $(B)/data/csprites
$(B)/data/csprites: $(B)/data/ctiles ;
$(B)/data/pins: $(PSRC) $(GAME)/warsaw.world
	@mkdir -p $(@D)
	$(MKPIECES) pins $(GAME) $(GAME)/warsaw.world $@
$(B)/data/trades: $(GAME)/trades.txt $(GAME)/citycore.h $(GAME)/warsaw.world $(B)/gen/says.h $(TOOLS)/mktrades.py
	@mkdir -p $(@D)
	python3 -I $(TOOLS)/mktrades.py $(GAME) $(B)/gen/says.h $@
# The records only: the phone runs the pieces compiled into the program.
$(B)/data/registry: $(PSRC) $(B)/gen/says.h
	@mkdir -p $(@D)
	$(MKPIECES) build "" $(GAME) $(B)/gen $@

.PHONY: test data
