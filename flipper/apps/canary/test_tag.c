/* Host tests for tagwatch (issue #507): scan bursts in, the follower out. */
#include <stdio.h>
#include <string.h>
#include "tagwatch.h"

static int checks, fails;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; \
	printf("FAIL %s\n", m); } else printf("ok %s\n", m); } while (0)

/* One report of a device with manufacturer data (company, type) or a
 * local name into s. */
static void rep(struct bs *s, int last, int kind_ad, const char *name, int rssi)
{
	uint8_t a[6] = { 1, 2, 3, 4, 5, (uint8_t) last }, d[31];
	int n = 0;

	if (kind_ad == 1) {		/* Find My: Apple 0x12 */
		d[n++] = 5; d[n++] = 0xFF; d[n++] = 0x4C; d[n++] = 0; d[n++] = 0x12; d[n++] = 0x19;
	} else if (kind_ad == 2) {	/* Tile: service 0xFEED */
		d[n++] = 3; d[n++] = 0x03; d[n++] = 0xED; d[n++] = 0xFE;
	}
	if (name) {
		d[n++] = (uint8_t) (1 + strlen(name)); d[n++] = 0x09;
		memcpy(d + n, name, strlen(name)); n += (int) strlen(name);
	}
	bs_report(s, a, 1, d, n, rssi);
}

static void t_follow(void)
{
	struct tw w;
	struct bs s;
	unsigned long t;
	int newly = 0, k, i;
	uint8_t idx[TW_N];

	tw_init(&w);
	/* a Tile and an iTAG heard every 65 s for 20 minutes; a phone (no
	 * kind) too; a Find My packet far away */
	for (t = 0, k = 0; t <= 20UL * 60 * 1000; t += 65000, k++) {
		bs_init(&s);
		rep(&s, 10, 2, 0, -60);
		rep(&s, 11, 0, "iTAG", -50);
		rep(&s, 12, 0, "Pixel", -40);
		rep(&s, 13, 1, 0, -90);
		newly += tw_fold(&w, &s, t);
		if (k == 5) CHECK(newly == 0, "not flagged after 6 bursts (5 min)");
	}
	CHECK(w.n == 2, "two tags: the Tile and the iTAG");
	CHECK(newly == 2, "both flagged once");
	tw_order(&w, idx);
	CHECK(tw_flagged(&w, &w.t[idx[0]]) && w.t[idx[0]].kind == TK_FINDER,
	      "the closer first");
	CHECK(tw_beeps(TK_FINDER) && !tw_beeps(BS_K_TILE), "only finders beep");
	for (i = 0; i < w.n; i++)
		if (w.t[i].kind == BS_K_TILE) CHECK(w.t[i].rssi == -60, "rssi kept");
}

static void t_rotate(void)
{
	struct tw w;
	struct bs s;
	unsigned long t;
	int newly = 0;

	tw_init(&w);
	/* a Find My tag that changes its address each burst: one identity */
	for (t = 0; t <= 20UL * 60 * 1000; t += 65000) {
		bs_init(&s);
		rep(&s, (int) (t / 65000) + 20, 1, 0, -60);
		newly += tw_fold(&w, &s, t);
	}
	CHECK(w.n == 1 && newly == 1, "rotating address: one tag, flagged");
	CHECK(tw_rotates(BS_K_FINDMY) && !tw_rotates(BS_K_TILE), "rotating kinds");
	/* far away: never counted */
	tw_init(&w);
	for (t = 0, newly = 0; t <= 40UL * 60 * 1000; t += 65000) {
		bs_init(&s);
		rep(&s, 30, 1, 0, -85);
		newly += tw_fold(&w, &s, t);
	}
	CHECK(w.n == 0 && newly == 0, "a far Find My packet is not counted");
}

static void t_expire(void)
{
	struct tw w;
	struct bs s;

	tw_init(&w);
	bs_init(&s);
	rep(&s, 10, 2, 0, -60);
	tw_fold(&w, &s, 1000);
	tw_expire(&w, 1000 + 29UL * 60 * 1000);
	CHECK(w.n == 1, "kept at 29 min");
	tw_expire(&w, 1000 + 31UL * 60 * 1000);
	CHECK(w.n == 0, "forgotten after 30 min");
}

static void t_full(void)
{
	struct tw w;
	struct bs s;
	int i, newly = 0;

	tw_init(&w);
	/* 14 Tiles at once: the table keeps 12, nothing overflows */
	bs_init(&s);
	for (i = 0; i < 14; i++) rep(&s, 40 + i, 2, 0, -70 + i);
	newly = tw_fold(&w, &s, 0);
	CHECK(w.n == TW_N && newly == 0, "table full is safe");
}

int main(void)
{
	t_follow();
	t_rotate();
	t_expire();
	t_full();
	printf("%d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
