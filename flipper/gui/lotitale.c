/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotitale - Galtzagorriak: what is told between the walks: the prologue,
 * by the Discordian week, the golden apple, the end, Mr Anatol's parables
 * (scene of loti.h).
 */
#include <sys/types.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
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

/* The big picture: a raw PBM of 128 x 64. */
static void apple(void)
{
	unsigned char row[16];
	int fd = open(loti_data("apple.pbm"), O_RDONLY), x, y;

	gui_clear();
	if (fd >= 0 && lseek(fd, (off_t) 10, SEEK_SET) == 10)
		for (y = 0; y < GUI_H && read(fd, (char *) row, 16) == 16; y++)
			for (x = 0; x < 16; x++) gui_bits8(8 * x, y, row + x, 1, 0);
	if (fd >= 0) close(fd);
	gui_flush();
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
		for (i = 0; i < 5; i++) page(discord_week(i), SAY_DAY1 + i, i < 4 ? SPRITE_BEINGS + 9 : 0);
		break;
	case CCT_APPLE:
		apple();
		page("Under Zlote Tarasy", SAY_APPLE, 0);
		break;
	case CCT_END:
		for (i = 0; i < 3; i++) page("The forge", SAY_END1 + i, i == 2 ? 0 : 1);
		break;
	case CCT_DOWN:
	case CCT_VENOM:
		page("Solec", L.s.tale == CCT_DOWN ? SAY_DOWN : SAY_VENOM, SPRITE_BEINGS + CC_RAT);
		break;
	default:
		if (L.s.tale < CCT_PARABLE + CC_PARABLES) parable(L.s.tale - CCT_PARABLE);
		break;
	}
	loti_scene(CCS_WALK);
	return 0;
}
