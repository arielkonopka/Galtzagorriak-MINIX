/* SPDX-License-Identifier: GPL-3.0-or-later
 * lotifight - Galtzagorriak: a fight, with dice (scene of loti.h).
 */
#include <stdio.h>
#include <string.h>
#include "loti.h"
#include "says.h"

#define ROWS	6
enum { M_SKILL = CCA_FLEE + 1, M_GUARD };

static uint32_t room[PIECE_MOST / 4];
static Piece piece;
static CcBeing b;
static CcTurn t;
static PieceEnv e;
static char said[2][2 * GUI_COLS];	/* what does not fit is cut off */
static int sel, hidden, used;		/* used: a skill, this turn */
static int thrown;			/* Nike's second throw is spent */
static int moves;			/* strikes, tricks, spells and skills: what the third hand waits for */
#define HAND	(CC_HAS_ODD(&L.s, CCL_HAND) && moves >= CC_HANDS)
static int last, did;			/* the number Loti threw last, 0: none yet, and for what */
static void play(int action);
static void over(int end, int fled);		/* fled: Loti; else for CCR_AWAY what it stole, below 0 */
#define OFF	99		/* it has gone home, because of the beer */

#define PISTOL	0		/* in skill()'s list, where no skill has this number */

#define TOP	7		/* the rows: six of them, so close that a lit one */
#define ROW	6		/* takes a line of the next */
static void draw(void)
{
	static const char *const verb[ROWS] = { "Strike", 0, "Trick", "Flee", "Skill", 0 };
	/* eight letters at most; and how the other is while it lasts */
	static const char *const spell[SP_ALL] = { "Spark", "Blast", "Gamma", "Stench", "Visions", "Fungus", "Breaking",
		"Inferno", "Kitchen", "Laughter", "Bolt", "Vanish", "Tumble", "Pants", "Music", "ADHD" };
	static const char *const ill[SP_ATTACKS] = { "", "", "it glows", "it stinks", "it sees things", "it is mouldy", "",
		"it burns", "", "" };
	char line[2 * GUI_COLS];
	int i, w, guard = CC_GUARD(&L.s);
	const char *what;

	gui_clear();
	strcpy(line, b.name);
	if (CC_ILL(&L.s)) sprintf(line + strlen(line), ": %s, %d", ill[CC_ATTACK(&L.s)], CC_ILL(&L.s));
	gui_title(line);
	loti_being(L.s.being, 88, 8, 2, 0);
	if (!(b.flags & CCB_NOFIGHT)) {
		w = 32 * L.s.foe_hp / (b.hp ? b.hp : 1);
		gui_frame(87, 41, 121, 44);
		gui_hline(88, 88 + w, 42, 1); gui_hline(88, 88 + w, 43, 1);
	}
	for (i = 0; i < ROWS; i++) {
		what = i == CCA_SPARK ? spell[CC_ATTACK(&L.s)] : i == M_GUARD ? spell[guard] : verb[i];
		if (i == M_SKILL) sprintf(line, "%-9s%s", what, used ? "-" : ">");
		else if (i == M_GUARD) {
			w = CC_ON(&L.s);
			if (guard == SP_BOLT || !w) sprintf(line, "%-13s-%d magic", what, CC_COST(&L.s, CC_GUARD_MP));
			else if (guard == SP_VANISH) sprintf(line, "%-9s%d turn%s", what, w, w == 1 ? "" : "s");
			else if (guard == SP_PANTS && w == 1) sprintf(line, "%-9storn", what);
			else if (guard == SP_PANTS) sprintf(line, "%-9s%d left", what, w - 1);
			else sprintf(line, "%-9son", what);
		} else if (i <= CCA_SPARK && b.flags & CCB_NOFIGHT) sprintf(line, "%-9sno use", what);
		else {
			sprintf(line, "%-8s%c%2d%%", what, HAND && i != CCA_FLEE ? '+' : ' ', i == CCA_FLEE && guard == SP_ADHD && CC_ON(&L.s) ? 100 - 100 / cc_pebbled(&L.s) :
				cc_odds(&L.s, &b, &t, i));
			if (i == CCA_SPARK) sprintf(line + strlen(line), " -%d magic", CC_COST(&L.s, CC_SPARK_MP));
		}
		if (i == sel) gui_fill(0, TOP + ROW * i, 85, TOP + 6 + ROW * i, 1);
		gui_text(2, TOP + 1 + ROW * i, line, i == sel);
	}
	said[0][GUI_COLS - 1] = said[1][GUI_COLS - 1] = 0;
	gui_text(1, 45, said[0], 0);
	gui_text(1, 51, said[1], 0);
	loti_status();
	gui_flush();
}

/* Practice: a spell that is at a new level now. */
static int known[2];

static void better(void)
{
	char text[LOTI_TEXT];
	int i, k, n;

	for (i = 0; i < 2; i++) {
		k = i ? CC_GUARD(&L.s) : CC_ATTACK(&L.s);
		n = cc_level(&L.s, k);
		if (n > known[i]) {
			sprintf(text, "Practice pays: level %s.|%s", loti_levels[n],
				n == CC_TOP ? "Nobody does it better." : LOTI_CAP_HE " does it better now.");
			loti_popup(loti_spells[k], text);
		}
		known[i] = n;
	}
}

/* The spell that saves him: magic, but no turn. */
static void guard(void)
{
	static const char *const now[] = { "Nobody there!", LOTI_CAP_HE " knows how to fall.", "Clang! Steel, all of it.",
		LOTI_CAP_HIS " pocket begins to play.", "Everything at once, now." };
	int n = CC_GUARD(&L.s), r = cc_defend(&L.s);

	if (r != CCY_SOLD) {
		loti_popup(loti_spells[n], r == CCY_POOR ? "Too little magic." : n == SP_PANTS && CC_ON(&L.s) == 1 ?
			"Torn. After the fight|they are whole again." : "It is on already.");
		return;
	}
	if (n == SP_BOLT) {
		/* the fight is over for this place too, as in over() */
		e.event = PE_AFTER; e.arg = CCR_AWAY;
		piece_place(&L.f, &piece, &e, L.s.place);
		loti_place();
		n = L.s.hp;
		if (!cc_bolt(&L.s, &L.p)) cc_back(&L.s);
		n -= L.s.hp;
		cc_mark(L.graph, L.s.place, CCG_SEEN);
		loti_popup(loti_spells[SP_BOLT], n > 0 ? "Eyes shut, and off! Into a|chimney. Learnt is not born." :
			"Eyes shut, and off! You are|unhurt, and somewhere.");
		better();
		loti_scene(CCS_WALK);
		return;			/* not reached: the walk takes over */
	}
	moves++;
	loti_tell(said[0], now[n - SP_VANISH], sizeof said[0]);
	said[1][0] = 0;
}

/* A new turn: what the place, the skills and the clothes make of it. */
static void turn(void)
{
	memset(&t, 0, sizeof t);
	if (hidden > 0) t.hidden = (uint8_t) hidden--;
	used = 0;
	e.event = PE_TURN;
	piece_place(&L.f, &piece, &e, L.s.place);
	piece_loti(&L.f, &piece, &e);
	if (thrown) t.again = 0;
}

static void skill(void)
{
	int list[CC_USED + 1], n = 0, i, k, was, at = 0;
	char line[GUI_COLS + 1];

	if (CC_SHOTS(&L.s) && !(b.flags & CCB_NOFIGHT)) list[n++] = PISTOL;
	for (i = 0; i < CC_USED; i++)
		if (L.s.worn[i] && piece_head(L.f.reg, L.s.worn[i], &piece) &&
		    piece.h.events >> PE_USE & 1) list[n++] = L.s.worn[i];
	if (n == 0 || used) {
		loti_popup("Skill", used ? "One in a turn." : "You wear none that is|used in a fight.");
		return;
	}
	do {
		gui_fill(0, 7, GUI_W - 1, 55, 0);
		for (i = 0; i < n; i++) {
			if (list[i] == PISTOL) sprintf(line, "%-20s %d shot%s", "Laser pistol", CC_SHOTS(&L.s), CC_SHOTS(&L.s) == 1 ? "" : "s");
			else {
				piece_head(L.f.reg, list[i], &piece);
				sprintf(line, "%-20s-%d magic", piece.h.name, CC_COST(&L.s, piece.h.cost));
			}
			if (i == at) gui_fill(0, 9 + 8 * i, GUI_W - 1, 16 + 8 * i, 1);
			gui_text(2, 10 + 8 * i, line, i == at);
		}
		gui_flush();
		LOTI_TOUCH_LIST(9, 8, n, GUI_W, &at, 0, n, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_UP) at = (at + n - 1) % n;
		if (k == KEY_DOWN) at = (at + 1) % n;
		if (k == KEY_BACK) return;
	} while (k != KEY_OK);
	if (list[at] == PISTOL) {	/* one shot, and it does not miss */
		used = 1;
		moves++;
		L.s.haunt -= 1 << 4;
		L.s.foe_hp = (uint8_t) (L.s.foe_hp > CC_ZAP ? L.s.foe_hp - CC_ZAP : 0);
		sprintf(said[0], "Zzap: hit for %d", CC_ZAP);
		said[1][0] = 0;
		if (!L.s.foe_hp) { draw(); over(CCR_WON, 0); }
		return;
	}
	if (list[at] == CC_RERUN) {
		if (!last) {
			char text[LOTI_TEXT];

			loti_say(SAY_RERUN_NONE, text);
			loti_popup("Rerun", text);
			return;
		}
		piece_head(L.f.reg, CC_RERUN, &piece);
		if (did == CCA_SPARK && L.s.mp < CC_COST(&L.s, piece.h.cost) + CC_COST(&L.s, CC_SPARK_MP)) {
			loti_popup("Rerun", "Too little magic for|that spell again.");
			return;
		}
	}
	was = t.hidden;
	i = piece_use(&L.f, &piece, &e, list[at]);
	if (i == -2) { loti_popup("Skill", "Too little magic."); return; }
	used = 1;
	moves++;
	if (i > 0 && t.rerun) {		/* the same number, for the same choice */
		t.fixed = (uint8_t) last;
		play(did);
		return;
	}
	if (i > 0 && t.rest) {		/* the bell: both go, and nobody has won */
		char text[LOTI_TEXT];

		L.s.stands = 0;
		L.s.foe_hp = 0;
		loti_say(list[at] == CC_BELL ? SAY_BELL_USE : SAY_BREAK_USE, text);
		loti_popup(list[at] == CC_BELL ? "Bike bell" : "Long break", text);
		loti_scene(CCS_WALK);
	}
	if (t.hidden) hidden = t.hidden - 1;
	strcpy(said[0], i <= 0 ? "It does nothing." : t.stun && t.hidden == was ? "It stands still." : "You are hard to see.");
	said[1][0] = 0;
}

static void over(int end, int fled)
{
	char text[LOTI_TEXT];

	e.event = PE_AFTER; e.arg = (uint8_t) (end == OFF ? CCR_AWAY : end);
	piece_place(&L.f, &piece, &e, L.s.place);
	if (end == CCR_WON) {
		/* a cat with a temper stays: it may think better of Loti now */
		if (!(b.flags & CCB_TEMPER)) cc_mark(L.graph, L.s.place, CCG_CLEAR);
		strcpy(text, "It gives up and walks away.");
		if (++L.s.wins % 5 == 0 && L.s.hpmax < (L.s.pierog == 2 ? 80 : 40)) {
			L.s.hpmax++;
			strcat(text, "|The fifth win: you are|tougher now.");
		}
		loti_popup("You won", text);
	} else if (end == OFF)
		loti_popup("It went home", "Your own beer. It did not|even want to know.");
	else if (end == CCR_AWAY && fled > 0) {
		loti_popup("You got away", "Back to where you came from.");
		cc_back(&L.s);
	} else if (end == CCR_AWAY)
		loti_popup("It ran away", fled ? "With some of your magic." : "There was no magic to take.");
	else {
		cc_home(&L.s, &L.w);
		L.s.tale = CCT_DOWN;
		loti_scene(CCS_TALE);
	}
	loti_scene(CCS_WALK);
}

static void play(int action)
{
	/* what is seen when a spell lands */
	static const char *const hit[SP_ATTACKS] = { "Zzt!", "Boom!", "A green flash!", "The sock is out!", "It smells purple.",
		"Spores everywhere.", "Zero points!", "The floor is lit.", "Plates fly!", "Mwahahaha!" };
	static const char *const why[SP_ALL + 1] = { [0] = "It does nothing.", [SP_VISIONS + 1] = "It fights a lamp post.",
		[SP_BREAKING + 1] = "It watches. It has to.", [SP_VANISH + 1] = "It looks for you.",
		[SP_MUSIC + 1] = "It listens to the tune." };
	static const char *const skill[] = { "", "You dance out of its way.", "Worse meetings hurt more", "",
		"Beer foam softens it", "A sip: you feel better", "A sip: you feel magic", "It smells your beer. It goes." };
	CcBlow r;
	int blow;

	t.extra = HAND && action != CCA_FLEE;
	r = cc_fight(&L.s, &b, &t, action);
	blow = r.dealt > r.ill;

	if (r.end == CCR_NOMAGIC) { loti_popup(loti_spells[CC_ATTACK(&L.s)], "Too little magic."); return; }
	if (t.extra) moves = 0;
	else if (action != CCA_FLEE) moves++;
	last = r.d20;
	did = action;
	if (r.again) {
		char text[LOTI_TEXT];

		thrown = 1;
		loti_say(SAY_THROW_USE, text);
		loti_popup("Second throw", text);
	}
	if (r.lost) sprintf(said[0], "You count your pebbles: %u.", (unsigned) L.s.pebbles);
	else if (action == CCA_SPARK && r.d20 != 1 && (r.d20 >= r.need || r.d20 == 20) && !r.eris && !t.denied)
		sprintf(said[0], "%d of %d: %s", r.d20, r.need, hit[CC_ATTACK(&L.s)]);
	else {
		sprintf(said[0], "You: %d of %d%s", r.d20, r.need, r.eris ? ", hail Eris!" : "");
		if (!blow && !r.eris) strcat(said[0], r.d20 >= r.need && r.d20 != 1 ? ", done" : ", missed");
		else if (blow) strcat(said[0], ", hit");
	}
	if (r.dealt) sprintf(said[0] + strlen(said[0]), " -%d", r.dealt);
	if (t.extra) strcpy(said[1], "The third hand! It stares.");
	else if (r.foe_d20 == 0) strcpy(said[1], why[r.why]);
	else if (r.held && !r.taken) sprintf(said[1], "It: %d of %d, the pants hold", r.foe_d20, r.foe_need);
	else if (r.stolen) sprintf(said[1], "It: %d of %d, stole %d magic", r.foe_d20, r.foe_need, r.stolen);
	else if (r.taken) sprintf(said[1], "It: %d of %d, hurt you for %d", r.foe_d20, r.foe_need, r.taken);
	else sprintf(said[1], "It: %d of %d, no harm", r.foe_d20, r.foe_need);
	if (r.craft == CCS_FROTH) strcat(said[0], ", with beer");
	else if (r.craft == CCS_DODGED || r.craft == CCS_OFF) strcpy(said[1], skill[r.craft]);
	else if (r.judo) sprintf(said[1], "Hurt you for %d. Judo: -%d", r.taken, r.judo);
	else if (r.craft) sprintf(said[1], "%s: -%d", skill[r.craft], r.taken);
	draw();
	better();
	if (r.end != CCR_ON) over(r.craft == CCS_OFF && r.end == CCR_AWAY ? OFF : r.end,
		/* a thief that hits him as he runs is gone, and he is still here */
		r.craft == CCS_OFF ? 0 : r.foe_d20 ? -r.stolen : action == CCA_FLEE);
	if (!t.extra) { turn(); return; }
	/* still the same turn, but what was ready for one blow is spent (not Super
	 * Strength), and after a trick or Breaking the other does nothing in it */
	t.fixed = t.rerun = t.denied = 0;
	if (r.why == SP_BREAKING + 1 || (action == CCA_TRICK && r.d20 != 1 && r.d20 >= r.need)) t.stun = 1;
	if (thrown) t.again = 0;
}

int main(void)
{
	int k;

	loti_start(LF_BEINGS | LF_ART | LF_PIECES | LF_GRAPH);
	known[0] = cc_level(&L.s, CC_ATTACK(&L.s));
	known[1] = cc_level(&L.s, CC_GUARD(&L.s));
	if (!cc_being(L.beings, L.s.being, &b) || L.s.foe_hp == 0) loti_scene(CCS_WALK);
	piece.code = (uint8_t *) room;
	piece.room = sizeof room;
	e.s = &L.s; e.t = &t; e.roll = cc_roll; e.being = b.flags;
	if (b.flags & CCB_NOFIGHT) sel = CCA_FLEE;
	turn();
	if (L.s.foe_hp == b.hp) {	/* what they say of him changes the first blow */
		if (CC_IS_JOKE(&L.s)) { t.stun = 1; strcpy(said[0], "It laughs. Go on."); }
		else if (L.s.cure == CCX_TAKEN) { t.stun = 1; strcpy(said[0], "A snug soul. Go on."); }
		if (CC_IS_DENIAL(&L.s)) { t.denied = 1; strcpy(said[0], "Your first blow is denied."); }
	}
	for (;;) {
		draw();
		LOTI_TOUCH_LIST(TOP, ROW, ROWS, 86, &sel, 0, ROWS, 1, 0);
		k = loti_key(KEY_OK | KEY_BACK, KEY_UP | KEY_DOWN);
		if (k == KEY_BACK) loti_quit();		/* goes on here next time */
		if (k == KEY_UP) sel = (sel + ROWS - 1) % ROWS;
		if (k == KEY_DOWN) sel = (sel + 1) % ROWS;
		if (k != KEY_OK) continue;
		if (sel == M_SKILL) skill();
		else if (sel == M_GUARD) guard();
		else play(sel);
	}
}
