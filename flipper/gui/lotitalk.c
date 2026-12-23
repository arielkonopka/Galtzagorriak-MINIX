/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotitalk - Galtzagorriak: a friend is met (scene of loti.h).
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "rats.h"
#include "says.h"

static Piece piece;			/* only heads: no buffer */

static void tell(const char *who, const char *text)
{
	gui_clear();
	gui_title(who);
	loti_sprite(0, 12, 8, 2, 0);
	loti_sprite(SPRITE_BEINGS + L.s.being, 84, 8, 2, 0);
	loti_popup((char *) 0, text);
}

static void rest(int hp, int mp)
{
	L.s.hp = (uint8_t) (L.s.hp + hp > L.s.hpmax ? L.s.hpmax : L.s.hp + hp);
	L.s.mp = (uint8_t) (L.s.mp + mp > L.s.mpmax ? L.s.mpmax : L.s.mp + mp);
}

static void given(int n)
{
	char text[64];

	if (!piece_head(L.f.reg, n, &piece)) return;
	sprintf(text, "%s|OK in the street opens|your things.", piece.h.name);
	loti_popup("A gift", text);
}

/* Something from lo to hi that Loti does not have yet, or 0. */
static int fresh(int lo, int hi)
{
	int n, k = 0;

	for (n = lo; n <= hi; n++)
		if (!cc_owns(&L.s, n) && piece_head(L.f.reg, n, &piece) &&
		    cc_roll(&L.s, ++k) == 1) lo = -n;
	return lo < 0 ? -lo : 0;
}

static void rat(void)
{
	RatFile f;
	RatFacts r;
	RatMemory m;
	RatLine l;
	char text[LOTI_TEXT];
	int n;

	if (!rat_file(L.rats, &f)) return;
	n = rat_here(&L.s, L.rats, &f, &L.p);
	if (!rat_facts(L.rats, &f, n, &r)) return;
	rat_meet(&L.s, L.ratmem, n, &r, &m);
	while (rat_says(&L.s, L.rats, &f, &r, &m, &l)) {
		tell(r.name, l.text);
		if (l.gift) given(l.gift);
		if (l.again) break;
	}
	rat_part(L.ratmem, n, &m);
	if (!L.s.ward) {			/* every rat has a charm to spare */
		L.s.ward = 1;
		loti_say(SAY_WARD, text);
		tell(r.name, text);
	}
	rest(5, 2);
}

int main(void)
{
	char text[LOTI_TEXT];
	int n;

	loti_start(LF_BEINGS | LF_ART | LF_PIECES | LF_RATS);
	switch (L.s.being) {
	case CC_RAT:
		rat();
		break;
	case CC_GULIK:
		n = cc_gulik(&L.s);
		loti_say(n == CCF_UNSEEN ? SAY_GULIK1 : SAY_GULIK2, text);
		tell("Gulik", text);
		if (L.s.venom) {
			L.s.venom = 0;
			loti_say(SAY_CURED, text);
			tell("Gulik", text);
		}
		rest(2, 1);
		break;
	case CC_TURTLE:
	case CC_CYBORG:
		loti_say(L.s.being == CC_TURTLE ? SAY_TURTLE : SAY_CYBORG, text);
		tell(L.s.being == CC_TURTLE ? "Turtle" : "Cyborg", text);
		n = L.s.being == CC_TURTLE ? fresh(CC_SKILLS + 1, CC_BAG) : fresh(1, CC_SKILLS);
		if (n) { cc_give(&L.s, n); given(n); }
		rest(L.s.hpmax, L.s.mpmax);
		break;
	}
	loti_scene(CCS_WALK);
	return 0;
}
