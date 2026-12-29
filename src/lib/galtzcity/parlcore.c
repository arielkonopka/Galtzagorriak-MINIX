/* SPDX-License-Identifier: GPL-3.0-or-later
 * parlcore - the Animal Parliament (parlcore.h).
 */
#include <string.h>
#include "parlcore.h"
#include "says.h"

#define P V_PILLAR
#define F V_FLOOR
#define E V_BENCHES

static const View rooms[PARL_VIEWS] = { {
	{ V_BOAR, F, F, V_HIPPO, V_HIPPO2, F, F, E },
	{ F, F, F, F, F, F, F, F },
	{ E, V_FIFTH, P, F, F, V_TUPTUS, P, E } }, {
	{ V_PIGEON2, V_PIGEON2, P, P, V_SLOTH, P, V_AGENDA, P },
	{ F, F, V_BEAVER, V_ROSTRUM, F, F, F, F },
	{ F, V_BASIA, F, F, F, F, V_CROW, F } } };

/* How many of his lines Loti has heard: four bits each. */
static int heard(const CcState *s, int who)
{
	who -= PR_TUPTUS;
	return s->heard[who / 2] >> 4 * (who & 1) & 15;
}

static void hears(CcState *s, int who, int n)
{
	uint8_t *h = &s->heard[(who - PR_TUPTUS) / 2];

	*h = (uint8_t) ((who - PR_TUPTUS) & 1 ? (*h & 0x0F) | n << 4 : (*h & 0xF0) | n);
}

void parl_view(const CcState *s, int room, View v)
{
	memcpy(v, rooms[room], sizeof(View));
	if (room == PARL_BACK && heard(s, PR_BOAR) > 1) v[0][0] = V_BOAR2;	/* he may sit */
}

void parl_enter(const View v, int room, int *hx, int *hy)
{
	View w;
	int d, x = *hx;

	memcpy(w, v, sizeof w);
	*hy = room == PARL_BACK ? 0 : 2 * VIEW_H - 2;
	for (d = 0; d < 2 * VIEW_W; d++) {
		if (view_free(w, x - d, *hy)) { *hx = x - d; return; }
		if (view_free(w, x + d, *hy)) { *hx = x + d; return; }
	}
}

static int what(int tile)
{
	switch (tile) {
	case V_BOAR: case V_BOAR2: return PR_BOAR;
	case V_HIPPO: case V_HIPPO2: return PR_HIPPO;
	case V_TUPTUS: return PR_TUPTUS;
	case V_SLOTH: return PR_CHAIR;
	case V_BASIA: return PR_CLERK;
	case V_CROW: return PR_CROW;
	case V_BEAVER: return PR_BEAVER;
	case V_AGENDA: return PR_AGENDA;
	case V_FIFTH: return PR_BENCH;
	case V_ROSTRUM: return PR_ROSTRUM;
	case V_PIGEON2: return PR_GALLERY;
	}
	return PR_WALL;
}

int parl_step(int room, View v, int *hx, int *hy, int dir)
{
	int x = *hx + (dir == CC_E) - (dir == CC_W);
	int y = *hy + (dir == CC_S) - (dir == CC_N), n;

	if (y > 2 * VIEW_H - 2) return room == PARL_BACK ? PR_OUT : PR_BACK;
	if (y < 0 && room == PARL_BACK) return PR_FRONT;
	if (view_free(v, x, y)) {
		*hx = x; *hy = y;
		return PR_ON;
	}
	if (x < 0 || x > 2 * VIEW_W - 2 || y < 0) return PR_WALL;
	n = what(v[(y + 1) / 2][x / 2]);
	return n != PR_WALL ? n : what(v[(y + 1) / 2][(x + 1) / 2]);
}

/* The next of who's lines: len of them, and after the first few, which come
 * once, the others in turn. */
static int next(CcState *s, int who, int once, int len)
{
	int n = heard(s, who);

	if (n >= len) n = once;
	hears(s, who, n + 1 < len ? n + 1 : once);
	return n;
}

int parl_talk(CcState *s, int who, int answer, uint16_t say[PARL_SAYS])
{
	static const uint16_t noise[] = { SAY_TUP_NOISE, SAY_SLOTH_NOISE, SAY_BASIA_NOISE, SAY_BOAR_NOISE,
		SAY_CROW_NOISE, SAY_BEAVER_NOISE, SAY_HIPPO_NOISE, SAY_AGENDA_DUMB };
	static const uint16_t crow[] = { SAY_CROW, SAY_CROW_SEAT, SAY_CROW_1928, SAY_CROW_HAWK,
		SAY_CROW_GALLERY, SAY_CROW_BREAD, SAY_CROW_PRES };
	static const uint16_t beaver[] = { SAY_BEAVER, SAY_BEAVER_1, SAY_BEAVER_2, SAY_BEAVER_MOLE, SAY_BEAVER_PONY };
	static const uint16_t clerk[] = { SAY_BASIA, SAY_BASIA_NAY, SAY_BASIA_GIVES, SAY_BASIA_GO, SAY_BASIA_1, SAY_BASIA_RATS };
	static const uint16_t boar[] = { SAY_BOAR, SAY_BOAR_GIVES, SAY_BOAR_1, SAY_BOAR_BISON, SAY_BOAR_COUSIN };
	static const uint16_t chair[] = { SAY_SLOTH_1, SAY_SLOTH_2, SAY_SLOTH_3, SAY_SLOTH_4 };
	int at = s->house & CCP_STATE, n;

	memset(say, 0, PARL_SAYS * sizeof say[0]);
	if (who == PR_BENCH) {
		if (at) say[0] = SAY_PARL_BENCH_KEPT;
		else if (answer == 0) { say[0] = SAY_PARL_BENCH; say[1] = SAY_PARL_BENCH_ASKS; return 1; }
		else if (answer == 1) { s->house |= CCP_QUORUM; say[0] = SAY_PARL_QUORUM; }
		return 0;
	}
	if (who == PR_ROSTRUM) {
		if (at == 0) say[0] = SAY_ROSTRUM;
		else if (at == CCP_TABLED) say[0] = SAY_ROSTRUM_WAITS;
		else if (at == CCP_FLOOR) {
			if (!(s->acts & CCA_HAS)) say[0] = SAY_ROSTRUM_AFTER;
			else if (!(s->acts & CCA_SIGNED)) say[0] = SAY_ROSTRUM_UNSIGNED;
			else if (answer == 0) { say[0] = SAY_ROSTRUM_ACT_ASKS; return 1; }
			else if (answer == 1) {
				s->acts = CCA_LAW;
				say[0] = SAY_ROSTRUM_LAW;
				say[1] = SAY_PARL_LAW;
			}
		}
		else if (!s->pack[CCI_BREAD] || CC_FROZEN(s, CCI_BREAD)) say[0] = SAY_ROSTRUM_PLATE;
		else if (answer == 0) { say[0] = SAY_ROSTRUM_ASKS; return 1; }
		else if (answer == 1 && CC_TAKE(s, CCI_BREAD)) {
			s->house = (uint8_t) ((s->house & ~CCP_STATE) | CCP_TABLED);
			say[0] = SAY_ROSTRUM_TABLED;
		}
		return 0;
	}
	if (who == PR_GALLERY) {	/* three pigeons, like those outside */
		say[0] = at == CCP_FLOOR ? CC_COO(s, s->steps) : SAY_PARL_GALLERY;
		return 0;
	}
	if (who == PR_CHAIR && at == CCP_TABLED) {
		if (answer == 0) { say[0] = SAY_SLOTH_ASKS; return 1; }
		s->house = (uint8_t) (s->house | CCP_FLOOR | (answer == 1 ? CCP_AYE : 0));
		if (answer == 1 && s->formal < CC_SCALE) s->formal++;
		if (answer != 1 && s->absurd < CC_SCALE) s->absurd++;
		say[0] = answer == 1 ? SAY_SLOTH_AYE : SAY_SLOTH_NAY;
		say[1] = SAY_SLOTH_FLOOR;
		say[2] = SAY_PARL_SKILL;
		return 0;
	}
	if (at != CCP_FLOOR) { say[0] = noise[who - PR_TUPTUS]; return 0; }
	switch (who) {
	case PR_TUPTUS:			/* two lines, a question, then two in turn */
		n = heard(s, who);
		if (n < 2) { say[0] = n ? SAY_TUP_1 : SAY_TUP; hears(s, who, n + 1); }
		else if (n == 2 && answer == 0) { say[0] = SAY_TUP_ASKS; return 1; }
		else if (n == 3) { say[0] = SAY_TUP_GULIK; hears(s, who, 4); }
		else {
			if (n == 2 && answer == 1) s->house |= CCP_CEILING;
			say[0] = s->house & CCP_CEILING ? SAY_TUP_YES : SAY_TUP_NO;
			hears(s, who, 3);
		}
		break;
	case PR_CHAIR: say[0] = chair[next(s, who, 2, 4)]; break;
	case PR_CROW: say[0] = crow[next(s, who, 1, 7)]; break;
	case PR_BEAVER: say[0] = beaver[next(s, who, 1, 5)]; break;
	case PR_AGENDA:			/* and then the acts, once they hang there */
		n = next(s, who, 0, s->acts & CCA_LAW ? 10 : 2);
		say[0] = n == 0 ? SAY_AGENDA_1 : n == 1 ? SAY_AGENDA_2 :
			 n == 2 ? SAY_ACTS_WALL : (uint16_t) (SAY_ACT_1 + n - 3);
		break;
	case PR_CLERK:
		if (heard(s, who) > 2 && !s->acts) {	/* somebody has to carry them */
			s->acts = CCA_HAS;
			say[0] = SAY_BASIA_ACT;
			hears(s, who, 3);
			break;
		}
		n = next(s, who, 3, 6);
		say[0] = n == 1 && s->house & CCP_AYE ? SAY_BASIA_AYE :
			 n == 3 && s->acts & CCA_LAW ? SAY_BASIA_LAW : clerk[n];
		if (n == 2) s->pebbles = (uint16_t) (s->pebbles > 0xFFFF - 5 ? 0xFFFF : s->pebbles + 5);
		break;
	case PR_BOAR:
		n = next(s, who, 2, 5);
		say[0] = boar[n];
		if (n == 1) s->coins = (uint8_t) (s->coins > 252 ? 255 : s->coins + 3);
		break;
	case PR_HIPPO:
		n = heard(s, who);
		if (n < 2) { say[0] = n ? SAY_HIPPO_1 : SAY_HIPPO; hears(s, who, n + 1); }
		else if (CC_SINCE(s, s->speech) < CC_LATER) say[0] = SAY_HIPPO_LATER;
		else if (answer == 0) { say[0] = SAY_HIPPO_ASKS; return 1; }
		else if (answer == 1) {
			s->mp = s->mpmax;
			s->speech = CC_NOW(s);
			say[0] = SAY_HIPPO_SPEECH;
		} else say[0] = SAY_HIPPO_NO;
		break;
	}
	return 0;
}
