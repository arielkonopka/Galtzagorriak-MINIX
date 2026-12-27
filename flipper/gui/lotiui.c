/* SPDX-License-Identifier: GPL-3.0-or-later
 * loti - Galtzagorriak: Loti wanders through the city.  The first of the
 * eight scenes (loti.h) and the one the launcher starts: it reads the state
 * and, when another scene was left open, becomes that one.
 *
 * arrows walk, OK: the way up or down when he stands on it, else his things;
 * Back saves and ends.
 */
#include <string.h>
#include "loti.h"
#include "says.h"
#include "view.h"

static uint32_t room[PIECE_MOST / 4];	/* the one buffer for pieces */
static Piece piece;
static View view;
static char name[CC_NAME], text[LOTI_TEXT], who[20];
static int hx, hy, left, step;

/* Become another scene; Loti stands here when it is over. */
static void scene(int n)
{
	L.s.hx = (uint8_t) hx; L.s.hy = (uint8_t) hy;
	loti_scene(n);
}

static void draw(int being)
{
	int x, y;

	gui_clear();
	gui_title(name);
	for (y = 0; y < VIEW_H; y++)
		for (x = 0; x < VIEW_W; x++) loti_tile(view[y][x], 16 * x, 7 + 16 * y);
	if (being >= 0) loti_sprite(SPRITE_BEINGS + being, hx < 7 ? 80 : 32, 24, 1, hx >= 7);
	loti_sprite(step, 8 * hx, 7 + 8 * hy, 1, left);
	loti_status();
	gui_flush();
}

static void say(int n, int being)
{
	draw(being);
	loti_say(n, text);
	if (text[0]) loti_popup((char *) 0, text);
	draw(being);
}

static void meet(int n)
{
	CcBeing b;
	PieceEnv e;

	if (n < 0 || !cc_being(L.beings, n & 0xFF, &b)) return;
	strcat(strcpy(who, "A "), b.name);
	if (n & CC_PASSED) {
		draw(n & 0xFF);
		loti_popup(who, L.s.favour == CCF_UNSEEN ? "It looks right through you." :
			"Sparks! It turns away.");
		return;
	}
	if (b.flags & CCB_FRIEND) {
		draw(n);
		loti_popup(who, "It waves at you.");
		scene(CCS_TALK);
	}
	/* a person in the way, and the mole's trumpet */
	if (CC_PERSON(b.flags) && CC_CAN_TOOT(&L.s)) {
		draw(n);
		loti_say(SAY_TRUMPET_ASKS, text);
		if (loti_ask(text) == 1 && cc_trumpet(&L.s)) {
			cc_mark(L.graph, L.s.place, CCG_CLEAR);
			say(SAY_TRUMPET_TUNE, n);
			return;
		}
	}
	/* or somebody who owes Loti a favour */
	if (L.s.known & CCK_ALLY && CC_PERSON(b.flags)) {
		draw(n);
		loti_popup(who, "It is in your way.");
		L.s.known &= (uint8_t) ~CCK_ALLY;
		cc_mark(L.graph, L.s.place, CCG_CLEAR);
		say(SAY_LUCE_HELPS, CC_LUCE);
		return;
	}
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll; e.being = b.flags; e.event = PE_MEET;
	piece_place(&L.f, &piece, &e, L.s.place);
	draw(n);
	if (e.say) loti_say(e.say, text);
	loti_popup(who, e.say ? text : "It is in your way.");
	if (!(e.what & PW_PASS)) scene(CCS_FIGHT);
}

static void look(void)
{
	CcPlace q;
	int below = 0;

	loti_place();
	L.p.poi = (uint8_t) cc_poi(&L.s, &L.p);
	if (L.p.out[CC_V] != CC_NONE && cc_place(L.world, &L.w, L.p.out[CC_V], &q))
		below = q.kind;
	view_make(&L.p, L.s.place, below, view);
	cc_name(L.world, &L.w, L.p.name, name);
}

/* His life is over: he wakes up at home. */
static void home(int tale)
{
	cc_home(&L.s, &L.w);
	L.s.tale = (uint8_t) tale;
	loti_scene(CCS_TALE);
}

/* What a place gives: the next of three levels from lo on, or anything. */
static int gift(int lo)
{
	int n;

	for (n = lo; lo && n < lo + 3; n++) if (!cc_owns(&L.s, n)) return n;
	return loti_fresh(1, CC_SKILLS);
}

/* Loti gets what the pieces promised him. */
static void given(const PieceEnv *e)
{
	int n;

	if (!(e->what & PW_GIFT) || (n = gift(e->arg)) == 0) return;
	cc_give(&L.s, n);
	loti_given(n);
	draw(-1);
}

/* The pieces of this place hear of e, and Loti answers when one asks. */
static void happen(PieceEnv *e)
{
	piece_place(&L.f, &piece, e, L.s.place);
	if (!(e->what & PW_ASK)) return;
	loti_say(e->say, text);
	e->arg = (uint8_t) loti_ask(text);
	e->what = e->say = 0;
	if (e->arg) piece_place(&L.f, &piece, e, L.s.place);
}

static void attack(int n)
{
	CcBeing b;

	if (!cc_being(L.beings, (unsigned) n, &b)) return;
	L.s.being = (uint8_t) n;
	L.s.foe_hp = b.hp;
	scene(CCS_FIGHT);
}

/* Loti has come to a place, the way dir. */
static void arrive(int dir)
{
	PieceEnv e;
	int marks, n, falls = 0;

	for (;;) {
		look();
		view_enter(dir, &hx, &hy);
		marks = cc_marks(L.graph, L.s.place);
		cc_mark(L.graph, L.s.place, CCG_SEEN);
		draw(-1);
		memset(&e, 0, sizeof e);
		e.s = &L.s; e.roll = cc_roll; e.event = PE_ENTER;
		if (L.s.venom) {
			if (cc_venom(&L.s)) home(CCT_VENOM);
			draw(-1);
		}
		happen(&e);
		if (e.say) say(e.say, -1);
		if (e.what & PW_FIGHT) attack(e.being);	/* the place itself */
		given(&e);
		if (!(e.what & PW_FALL) || falls++ || !cc_go(&L.s, &L.p, CC_V)) break;
		dir = CC_V;
	}
	if (L.p.kind == CC_VAULT && !(L.s.quest & CCQ_APPLE)) {
		L.s.quest |= CCQ_APPLE;
		L.s.tale = CCT_APPLE;
		scene(CCS_TALE);
	}
	if (L.s.place == L.w.forge && !(L.s.quest & CCQ_DONE)) {
		if (!(L.s.quest & CCQ_APPLE)) { say(SAY_FORGE, -1); return; }
		L.s.quest |= CCQ_DONE;
		L.s.tale = CCT_END;
		scene(CCS_TALE);
	}
	if (e.say == 0 && (n = cc_pebble(&L.s, &L.p)) != 0) {
		draw(-1);
		loti_say(SAY_PEBBLE1 + n - 1, text);
		loti_popup("A pebble!", text);
	}
	if (L.s.place != L.w.home && L.s.place != L.w.forge)
		meet(cc_meet(&L.s, L.beings, &L.p, marks));
	draw(-1);
}

/* Loti walks into the one who lives here (view_make puts them at 5, 0, and
 * those who need more room at 6, 0 too). */
static void poke(int dir)
{
	int x = hx + (dir == CC_E) - (dir == CC_W);
	int y = hy + (dir == CC_S) - (dir == CC_N);
	PieceEnv e;

	if (L.p.poi < CC_SIREN || y != 0 || x < 9 || x > (view[0][6] >= V_SIREN ? 13 : 11)) return;
	memset(&e, 0, sizeof e);
	e.s = &L.s; e.roll = cc_roll; e.event = PE_THING;
	happen(&e);
	look();				/* it may have changed */
	if (e.say) say(e.say, -1);
	given(&e);
	if (e.what & PW_FIGHT) attack(e.being);
	if (e.what & PW_SCENE) scene(e.arg);
	if (e.what & PW_RIDE && cc_go(&L.s, &L.p, e.arg)) arrive(e.arg);
}

static void leave(int dir)
{
	cc_mark(L.graph, L.s.place, 1U << dir);
	if (cc_go(&L.s, &L.p, dir)) arrive(dir);
}

int main(void)
{
	int k, dir;

	loti_start(LF_BEINGS | LF_ART | LF_PIECES | LF_GRAPH);
	if (L.s.scene != CCS_WALK && L.s.scene < CCS_SCENES) loti_scene(L.s.scene);
	piece.code = (uint8_t *) room;
	piece.room = sizeof room;
	look();
	hx = L.s.hx; hy = L.s.hy;
	if (!view_free(view, hx, hy)) view_enter(-1, &hx, &hy);
	draw(-1);
	for (;;) {
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
		if (k == KEY_BACK) {
			L.s.hx = (uint8_t) hx; L.s.hy = (uint8_t) hy;
			loti_quit();
		}
		if (k == KEY_OK) {
			if (view_door(&L.p, hx, hy)) leave(CC_V);
			else scene(CCS_BAG);
			continue;
		}
		dir = k == KEY_UP ? CC_N : k == KEY_RIGHT ? CC_E :
		      k == KEY_DOWN ? CC_S : k == KEY_LEFT ? CC_W : -1;
		if (dir < 0) continue;
		if (dir == CC_W) left = 1;
		if (dir == CC_E) left = 0;
		step ^= 1;
		k = view_step(&L.p, view, &hx, &hy, dir);
		if (k == 2) { leave(dir); continue; }
		if (k == 0) poke(dir);
		draw(-1);
	}
}
