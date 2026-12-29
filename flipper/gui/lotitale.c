/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotitale - Galtzagorriak: what is told between the walks: the prologue,
 * by the Discordian week, the golden apple, the end, Mr Anatol's parables
 * (scene of loti.h).
 */
#include "discord.h"
#include "loti.h"
#include "says.h"
#include "view.h"

static void page(const char *title, int say, int sprite)
{
	char text[LOTI_TEXT];

	gui_clear();
	gui_title(title);
	loti_sprite(sprite, 48, 7, 2, 0);
	loti_say(say, text);
	loti_popup((char *) 0, text);
}

/* Mr. Angel's one question.  Who does not answer is asked where he lives. */
static void angel(void)
{
	char text[LOTI_TEXT];
	int k;

	gui_clear();
	gui_title("Mr. Angel");
	loti_tile(V_ANGEL, 56, 12);
	loti_say(SAY_ANGEL_ASKS, text);
	k = loti_ask(text);
	if (k != 1 && k != 2) return;
	L.s.angel = (uint8_t) k;
	gui_clear();
	gui_title("Mr. Angel");
	loti_tile(V_ANGEL, 56, 12);
	loti_say(k == CCG_NOSTALGIA ? SAY_ANGEL_NOSTALGIA : SAY_ANGEL_SLEPT, text);
	loti_popup((char *) 0, text);
}

static void apple(void)
{
	loti_paint(loti_data("apple.pbm"));
	gui_flush();
	LOTI_TOUCH(TOUCH_OK);
	while (!(loti_key(KEY_OK | KEY_BACK, 0) & (KEY_OK | KEY_BACK))) ;
}

/* Three pages of holy nonsense, read out over a horse. */
static void parable(int n)
{
	static const char *const book[CC_PARABLES] = { "Of the Ladder, 5:1",
		"Of the Umbrellas, 5:2", "Of the Odd Sock, 5:3", "Of the Queue, 5:4",
		"Of the Stale Bread, 5:5" };
	char text[LOTI_TEXT];
	int i;

	for (i = 0; i < 3; i++) {
		gui_clear();
		gui_title(book[n]);
		loti_tile(V_ANATOL, 48, 15);
		loti_tile(V_HORSE, 64, 15);
		loti_say(SAY_PARABLE1A + 3 * n + i, text);
		loti_popup((char *) 0, text);
	}
}

int main(void)
{
	int i;

	loti_start(LF_ART);
	switch (L.s.tale) {
	case CCT_START:
		page("A Basque Imp", SAY_EXCHANGE1, 0);
		page("Gnome International", SAY_EXCHANGE2, 1);
		for (i = 0; i < 5; i++) page(discord_week(i), SAY_DAY1 + i, i < 4 ? SPRITE_BEINGS + 9 : 0);
		if (!L.s.angel) angel();
		break;
	case CCT_APPLE:
		apple();
		page("Under Zlote Tarasy", SAY_APPLE, 0);
		break;
	case CCT_END:
		for (i = 0; i < 3; i++) page("The forge", i == 2 && L.s.angel == CCG_NOSTALGIA ? SAY_END_LERGA : SAY_END1 + i, i == 2 ? 0 : 1);
		break;
	case CCT_DOWN:
	case CCT_VENOM:
		L.s.school |= CCN_DOWN;		/* there is a teacher for that */
		page(CC_HOMED(&L.s) == CCO_DRAWER ? "Nowogrodzka" : "Solec", L.s.tale == CCT_VENOM ? SAY_VENOM :
			CC_HOMED(&L.s) == CCO_DRAWER ? SAY_DOWN_HOME : SAY_DOWN, SPRITE_BEINGS + CC_RAT);
		break;
	default:
		if (L.s.tale < CCT_PARABLE + CC_PARABLES) parable(L.s.tale - CCT_PARABLE);
		break;
	}
	/* the prologue ends with the way he has to go, once a game */
	loti_scene(L.s.tale == CCT_START ? CCS_MAP : CCS_WALK);
	return 0;
}
