/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotitalk - Galtzagorriak: a friend is met (scene of loti.h).
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "rats.h"
#include "says.h"

/* Has the one with this bit met Loti?  In a false moustache he is somebody else. */
static int met(uint8_t *known, int bit, int k)
{
	uint8_t *who = CC_MASKED(&L.s) ? &L.s.face : known;
	int b = CC_MASKED(&L.s) ? CC_FACE_SEEN(k) : bit, was = (*who & b) != 0;

	*who |= (uint8_t) b;
	return was;
}

static void tell(const char *who, const char *text)
{
	gui_clear();
	gui_title(who);
	loti_sprite(0, 12, 8, 2, 0);
	loti_being(L.s.being, 84, 8, 2, 0);
	loti_popup((char *) 0, text);
}

static void rest(int hp, int mp)
{
	L.s.hp = (uint8_t) (L.s.hp + hp > L.s.hpmax ? L.s.hpmax : L.s.hp + hp);
	L.s.mp = (uint8_t) (L.s.mp + mp > L.s.mpmax ? L.s.mpmax : L.s.mp + mp);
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
		if (l.gift) loti_given(l.gift);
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

/* The same picture, and a question. */
static int asks(const char *who, int n)
{
	char text[LOTI_TEXT];

	gui_clear();
	gui_title(who);
	loti_sprite(0, 12, 8, 2, 0);
	loti_being(L.s.being, 84, 8, 2, 0);
	loti_say(n, text);
	return loti_ask(text);
}

static void says(const char *who, int n)
{
	char text[LOTI_TEXT];

	loti_say(n, text);
	tell(who, text);
}

static void pebbles(int n)
{
	L.s.pebbles = (uint16_t) (L.s.pebbles > 0xFFFF - n ? 0xFFFF : L.s.pebbles + n);
}

/* One pebble in a stretch of 23 steps, from whichever cyclist. */
static int pebble(void)
{
	if (L.s.bike_at == CC_STRETCH(&L.s)) return 0;
	L.s.bike_at = CC_STRETCH(&L.s);
	pebbles(1);
	return 1;
}

/* To the end of this street, the way they were riding (lotiui.c, foe_hp). */
static void ride(void)
{
	unsigned at = L.s.place, name;
	int dir = L.s.foe_hp - 1, n;
	CcPlace p;

	loti_place();
	p = L.p;
	name = p.name;
	if (dir < 0 || dir > CC_W) for (dir = 0; dir < CC_W && p.out[dir] == CC_NONE; dir++) ;
	for (n = 0; n < 23 && p.out[dir] != CC_NONE; n++) {
		unsigned next = p.out[dir];

		if (!cc_place(L.world, &L.w, next, &p) || p.name != name || p.kind != CC_STREET ||
		    CC_ON_BRIDGE(&p)) break;
		at = next;
	}
	if (at == L.s.place) return;
	L.s.from = L.s.place;
	L.s.place = (uint16_t) at;
	L.s.hx = CC_CENTRE;
	L.s.stands = 0;
	cc_moved(&L.s);
}

static void cyclist(void)
{
	static const char *const name[] = { "A courier", "A cargo bike", "The path seeker", "A bike walker" };
	int k = L.s.being - CC_COURIER, again = met(&L.s.bikes, CCJ_MET1 << k, k), n;
	const char *who = name[k];

	switch (L.s.being) {
	case CC_COURIER:
		says(who, again ? SAY_COUR_AGAIN : SAY_COUR);
		if (asks(who, SAY_COUR_ASKS) != 1) { says(who, SAY_COUR_NO); break; }
		if (!L.s.coins) { says(who, SAY_COUR_BROKE); break; }
		L.s.coins--;
		L.s.hp = L.s.hpmax;
		L.s.ate = 1;
		says(who, SAY_COUR_FOOD);
		break;
	case CC_CARGO:
		says(who, SAY_CARGO);
		says(who, SAY_CARGO_WHY);
		if (L.s.box & CCB_NUT && asks(who, SAY_CARGO_NUT) == 1) {
			L.s.box &= (uint8_t) ~CCB_NUT;
			pebbles(5);
			says(who, SAY_CARGO_FIVE);
			break;
		}
		if (asks(who, SAY_CARGO_ASKS) == 1) {
			ride();
			says(who, pebble() ? SAY_CARGO_RIDE : SAY_CARGO_AGAIN);
		}
		says(who, SAY_CARGO_AFTER);
		break;
	case CC_SEEKER:
		says(who, again ? SAY_PATH_1 + (int) (L.s.steps % 3) : SAY_PATH);
		n = asks(who, SAY_PATH_ASKS);
		if (n == 1) { L.s.bikes |= CCJ_BACK; says(who, SAY_PATH_WAY); }
		else if (n == 2) says(who, pebble() ? SAY_PATH_NONE : SAY_PATH_TRUE);
		break;
	default:
		if (L.s.bikes & CCJ_BELL) {
			says(who, L.s.bikes & CCJ_RUNG ? SAY_WALK_AFTER : SAY_BELL_HOLD);
			L.s.bikes |= CCJ_RUNG;
			break;
		}
		if (!CC_LAMPLESS(&L.s)) { says(who, again ? SAY_WALK_1 : SAY_WALK); break; }
		says(who, SAY_WALK_LAMP);
		if (asks(who, SAY_WALK_ASKS) != 1) { says(who, SAY_WALK_SILENT); break; }
		L.s.bikes |= CCJ_BELL;
		cc_give(&L.s, CC_BELL);
		says(who, SAY_WALK_TOLD);
		says(who, SAY_WALK_BELL);
		loti_given(CC_BELL);
	}
}

/* The scooter gang and the patrol: what he tells the patrol, once a game, makes
 * friends of one of them; a stranger in a moustache is asked once more.  The friend gives him a lift, the other one takes a
 * little.  The policeman only is. */
static void traffic(void)
{
	const char *who = L.s.being == CC_SCOOTER ? "A scooter brat" : L.s.being == CC_PATROL ? "A police patrol" : "A policeman";
	int n = (int) (L.s.steps % 6), friend = L.s.being == CC_SCOOTER ? CCL_LIED : CCL_TOLD;
	int stranger = CC_MASKED(&L.s) && !(L.s.face & CC_FACE_ASKED);

	if (L.s.being == CC_OFFICER) {
		says(who, SAY_OFFICER + n);
		return;
	}
	if (stranger || !(L.s.posted & (CCL_TOLD | CCL_LIED))) {
		if (L.s.being == CC_SCOOTER) { says(who, SAY_SCOOT + n); return; }
		says(who, SAY_PATROL);
		n = asks(who, SAY_PATROL_ASKS);
		if (n && stranger) {
			L.s.face |= CC_FACE_ASKED;
			L.s.posted &= (uint8_t) ~(CCL_TOLD | CCL_LIED);
		}
		if (n == 1) { L.s.posted |= CCL_TOLD; says(who, SAY_PATROL_TRUE); }
		else if (n == 2) { L.s.posted |= CCL_LIED; says(who, SAY_PATROL_LIE); }
		else says(who, SAY_PATROL_LATER);
		return;
	}
	if (L.s.posted & friend) {
		if (asks(who, friend == CCL_LIED ? SAY_SCOOT_LIFT : SAY_PATROL_LIFT) == 1) {
			ride();
			says(who, friend == CCL_LIED ? SAY_SCOOT_RODE : SAY_PATROL_RODE);
		} else says(who, friend == CCL_LIED ? SAY_SCOOT_NO : SAY_PATROL_WALK);
	} else if (L.s.being == CC_SCOOTER) {
		says(who, L.s.pebbles ? SAY_SCOOT_TOLD : SAY_SCOOT_POOR);
		if (L.s.pebbles) L.s.pebbles--;
	} else {
		says(who, L.s.coins ? SAY_PATROL_FINE : SAY_PATROL_BROKE);
		if (L.s.coins) L.s.coins--;
	}
}

/* The food trucks: a word, what this one has against the other, and a snack. */
static void truck(void)
{
	int k = L.s.being - CC_HOTDOG, r;
	const char *who = k ? "Alfie, falafel" : "Frank, hot dogs";

	if (!met(&L.s.trucks, CCV_MET << k, 4 + k)) says(who, k ? SAY_ALFIE : SAY_FRANK);
	if (!CC_MASKED(&L.s) && L.s.trucks & (k ? CCV_DOG : CCV_BALLS)) {	/* he can smell it, once */
		L.s.trucks &= (uint8_t) ~(CCV_DOG | CCV_BALLS);
		says(who, k ? SAY_ALFIE_SMELL : SAY_FRANK_SMELL);
	} else says(who, (k ? SAY_ALFIE_1 : SAY_FRANK_1) + (int) (L.s.steps % 5));
	if (asks(who, k ? SAY_ALFIE_ASKS : SAY_FRANK_ASKS) != 1) { says(who, k ? SAY_ALFIE_NO : SAY_FRANK_NO); return; }
	r = cc_snack(&L.s, k);
	if (r == CCY_POOR) says(who, k ? SAY_ALFIE_POOR : SAY_FRANK_POOR);
	else if (r == CCY_NEEDLESS) says(who, k ? SAY_ALFIE_FULL : SAY_FRANK_FULL);
	else says(who, k ? SAY_ALFIE_SOLD : SAY_FRANK_SOLD);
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
	case CC_COURIER:
	case CC_CARGO:
	case CC_SEEKER:
	case CC_WALKER:
		cyclist();
		break;
	case CC_SCOOTER:
	case CC_PATROL:
	case CC_OFFICER:
		traffic();
		break;
	case CC_HOTDOG:
	case CC_FALAFEL:
		truck();
		break;
	case CC_TURTLE:
	case CC_CYBORG:
		loti_say(L.s.being == CC_TURTLE ? SAY_TURTLE : SAY_CYBORG, text);
		tell(L.s.being == CC_TURTLE ? "Turtle" : "Cyborg", text);
		n = L.s.being == CC_TURTLE ? loti_fresh(CC_SKILLS + 1, CC_BAG) : loti_fresh(1, CC_GIFTS);
		if (n) { cc_give(&L.s, n); loti_given(n); }
		rest(L.s.hpmax, L.s.mpmax);
		break;
	}
	loti_scene(CCS_WALK);
	return 0;
}
