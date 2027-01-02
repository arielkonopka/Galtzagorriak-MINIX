/* SPDX-License-Identifier: GPL-3.0-or-later
 * questsig - has something changed that a quest depends on (questcore.h)?
 */
#include <sys/types.h>
#include <stddef.h>
#include "citycore.h"
#define QUEST_PLACES
#include "quests.h"

int quest_watched(unsigned place)
{
	unsigned i;

	for (i = 0; i < sizeof quest_seen / sizeof quest_seen[0]; i++) if (quest_seen[i] == place) return 1;
	return 0;
}

unsigned quest_sig(const CcState *s)
{
	/* the fields that the tests look at, and which bits of them */
#define ALL(f)		{ offsetof(CcState, f), 0xFF }
#define BITS(f, b)	{ offsetof(CcState, f), (uint8_t) (b) }
	static const struct { uint16_t at, bits; } look[] = {
		ALL(known), ALL(quest), ALL(tour), ALL(letter), ALL(posted), ALL(school), ALL(home), ALL(way), ALL(bear),
		ALL(box), ALL(sphinx), ALL(comb), ALL(torch), ALL(told), ALL(yard), ALL(hour), ALL(weather), ALL(list),
		ALL(george), ALL(zogg), ALL(court), ALL(house), ALL(acts), ALL(ring), ALL(errand), ALL(hipster), ALL(calm),
		ALL(cure), ALL(cab), ALL(fare), ALL(trumpet), ALL(haunt), ALL(nerd), ALL(cast), ALL(once), ALL(tick), ALL(dojo), ALL(duel), ALL(film),
		BITS(shoes, 0x30), BITS(smokes, ~CCZ_PASSED), BITS(round, ~(CCO_CLINK | CCO_TURNED | CCO_CORE)) };
	/* and those that only have to be there */
	static const uint16_t some[] = { offsetof(CcState, joy), offsetof(CcState, dollars), offsetof(CcState, lettuce),
		offsetof(CcState, left), offsetof(CcState, still), offsetof(CcState, still) + 1 };
	const uint8_t *b = (const uint8_t *) s;
	unsigned h = 23, i;

#define MIX(x)	(h = (h * 31 + (unsigned) (x)) & 0xFFFF)
	for (i = 0; i < sizeof look / sizeof look[0]; i++) MIX(b[look[i].at] & look[i].bits);
	for (i = 0; i < sizeof some / sizeof some[0]; i++) MIX(b[some[i]] != 0);
	for (i = 0; i < CCI_KINDS; i++) MIX(i == CCI_CLIP && s->pack[i] > 1 ? 2 : i != CCI_WINE && s->pack[i]);
	MIX(s->pebbles >= 5 ? 2 : s->pebbles > 0);
	MIX(cc_owns(s, CC_SILENCE) + 2 * cc_owns(s, CC_STRENGTH) + 4 * cc_owns(s, CC_BREAK));
	MIX(cc_owns(s, CC_JUDO));
	for (i = 0; i < CC_USED; i++) if (s->worn[i] == CC_BREAK) MIX(CC_BREAK);
	MIX(s->place >= CC_WILANOW);
	if (QUEST_GOES(s->follow) || s->follow >= CC_TOWARDS) MIX(CC_ROUND(s->steps));
	return h;
}
