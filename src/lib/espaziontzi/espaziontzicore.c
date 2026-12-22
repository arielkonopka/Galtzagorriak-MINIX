/* SPDX-License-Identifier: GPL-3.0-or-later
 * espaziontzicore - see espaziontzicore.h. */
#include <string.h>
#include "espaziontzicore.h"

#define START	0

static uint32_t rnd(uint32_t *s, uint32_t n)
{
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return (*s >> 7) % n;
}

/* The tiles furniture may stand on: never on row or column 3, so the doors
 * are always joined. */
static const uint8_t spot[7][2] = {
	{ 0, 0 }, { 1, 1 }, { 4, 1 }, { 5, 0 }, { 1, 4 }, { 0, 5 }, { 4, 4 }
};

int mx_next_room(int r, int dir)
{
	int x = r % 3, y = r / 3;

	if (dir == MX_N) y--;
	else if (dir == MX_S) y++;
	else if (dir == MX_E) x++;
	else x--;
	return x < 0 || x > 2 || y < 0 || y > 2 ? -1 : y * 3 + x;
}

static void join(MxShip *s, int r, int dir, int kind)
{
	s->door[r][dir] = (uint8_t) kind;
	s->door[mx_next_room(r, dir)][dir ^ 2] = (uint8_t) kind;
}

/* A random spanning tree from the start room; parent[r] and the side of
 * the parent the room hangs on.  Returns the deepest room. */
static int tree(uint32_t *rs, int8_t *parent, uint8_t *side, uint8_t *depth)
{
	int stack[MX_ROOMS], sp = 0, seen = 1 << START, best = START;

	stack[sp++] = START;
	parent[START] = -1;
	depth[START] = 0;
	while (sp) {
		int r = stack[sp - 1], d, n, k = 0, c[4];

		for (d = 0; d < 4; d++) {
			n = mx_next_room(r, d);
			if (n >= 0 && !(seen & (1 << n))) c[k++] = d;
		}
		if (!k) { sp--; continue; }
		d = c[rnd(rs, (uint32_t) k)];
		n = mx_next_room(r, d);
		seen |= 1 << n;
		parent[n] = (int8_t) r;
		side[n] = (uint8_t) d;
		depth[n] = (uint8_t)(depth[r] + 1);
		if (depth[n] > depth[best]) best = n;
		stack[sp++] = n;
	}
	return best;
}

/* A new piece in a room of `region`; 0 when all of them are full. */
static MxFurn *place(MxShip *s, uint32_t *rs, const uint8_t *region, int reg,
	int kind, int item)
{
	int r, i, k = 0, c[MX_ROOMS];
	MxFurn *f;

	for (r = 0; r < MX_ROOMS; r++) {
		if (region[r] != reg) continue;
		if (s->furn[r][MX_FURN - 1].kind == MXF_NONE) c[k++] = r;
	}
	if (!k) return 0;
	r = c[rnd(rs, (uint32_t) k)];
	for (i = 0; s->furn[r][i].kind != MXF_NONE; i++) ;
	f = &s->furn[r][i];
	f->kind = (uint8_t) kind;
	f->item = (uint16_t) item;
	/* a free spot */
	for (;;) {
		int p = (int) rnd(rs, 7), j;

		for (j = 0; j < i; j++)
			if (s->furn[r][j].x == spot[p][0] &&
			    s->furn[r][j].y == spot[p][1]) break;
		if (j < i) continue;
		f->x = spot[p][0];
		f->y = spot[p][1];
		return f;
	}
}

static int plain(uint32_t *rs)
{
	return MXF_CRATE + (int) rnd(rs, 3);
}

static void build(MxShip *s, uint32_t seed)
{
	uint32_t rs = seed ? seed : 1;
	int8_t parent[MX_ROOMS];
	uint8_t side[MX_ROOMS], depth[MX_ROOMS], region[MX_ROOMS];
	int far, path[MX_ROOMS], len, r, i, g1, g2, d, n, k;

	rnd(&rs, 2);
	memset(s, 0, sizeof *s);
	do {
		far = tree(&rs, parent, side, depth);
		len = depth[far];
		if (len < 3) continue;
		/* the way from the start to the drive, two bulkheads on it */
		for (r = far, i = len; r >= 0; r = parent[r], i--) path[i] = r;
		g1 = 1 + (int) rnd(&rs, (uint32_t)(len - 1));	/* 1..len-1 */
		g2 = g1 + 1 + (int) rnd(&rs, (uint32_t)(len - g1));
		/* region: how many bulkheads are on a room's way */
		for (r = 0, k = 0; r < MX_ROOMS; r++) {
			region[r] = 0;
			for (n = r; n > 0; n = parent[n]) {
				if (n == path[g1]) region[r]++;
				if (n == path[g2]) region[r]++;
			}
			if (region[r] == 1) k++;
		}
		/* four pieces belong between the bulkheads */
	} while (len < 3 || k < 2);
	for (r = 0; r < MX_ROOMS; r++)
		if (parent[r] >= 0)
			join(s, parent[r], side[r], r == path[g1] ? MXD_CARD :
			     r == path[g2] ? MXD_DEAD : MXD_OPEN);
	/* a few more doors, never around a bulkhead */
	for (r = 0; r < MX_ROOMS; r++)
		for (d = MX_E; d <= MX_S; d++) {
			n = mx_next_room(r, d);
			if (n >= 0 && s->door[r][d] == MXD_WALL &&
			    region[n] == region[r] && rnd(&rs, 3) == 0)
				join(s, r, d, MXD_OPEN);
		}
	s->drive_room = (uint8_t) far;
	for (r = 0; r < MX_ROOMS; r++)
		if (region[r] == 2) s->dark |= (uint16_t)(1 << r);
	/* the drive stands in the middle of its room's back */
	s->furn[far][0].kind = MXF_DRIVE;
	s->furn[far][0].x = 1;
	s->furn[far][0].y = 1;
	/* what the chain needs, each in its region */
	place(s, &rs, region, 0, plain(&rs), MXI_CARD);
	place(s, &rs, region, 0, plain(&rs), MXI_NOTE);
	place(s, &rs, region, 1, plain(&rs), MXI_LAMP);
	place(s, &rs, region, 1, plain(&rs), MXI_FUSE);
	place(s, &rs, region, 1, MXF_LOCKER, MXI_COIL);
	place(s, &rs, region, 1, MXF_FUSEBOX, 0);
	place(s, &rs, region, 2, plain(&rs), MXI_CELL);
	place(s, &rs, region, 2, plain(&rs), MXI_CHIP);
	/* the second act: the console near the start, the logs anywhere */
	if (!place(s, &rs, region, 0, MXF_CORE, 0))
		place(s, &rs, region, 1, MXF_CORE, 0);
	for (i = MXI_LOG1; i <= MXI_LOG3; i <<= 1) {
		g1 = (int) rnd(&rs, 3);
		for (k = 0; k < 3; k++)
			if (place(s, &rs, region, (g1 + k) % 3, plain(&rs), i))
				break;
	}
	/* drones: about half the rooms, never the cabin */
	for (r = 1; r < MX_ROOMS; r++)
		if (rnd(&rs, 2) == 0)
			s->drone[r] = (uint8_t)(1 + rnd(&rs, 10) +
						64 * rnd(&rs, 2));
	/* and some empty ones */
	for (k = 0; k < 6; k++)
		place(s, &rs, region, (int) rnd(&rs, 3), plain(&rs), 0);
	s->code = (uint16_t)(100 + rnd(&rs, 900));
	/* the tuning board: lit, then a few presses back, so it is solvable */
	s->tune0 = 0x1FF;
	for (k = 0; s->tune0 == 0x1FF || k < 4; k++) {
		int c = (int) rnd(&rs, 9), x = c % 3, y = c / 3;
		uint16_t m = (uint16_t)(1 << c);

		if (x > 0) m |= 1 << (c - 1);
		if (x < 2) m |= 1 << (c + 1);
		if (y > 0) m |= 1 << (c - 3);
		if (y < 2) m |= 1 << (c + 3);
		s->tune0 ^= m;
	}
}

void mx_init(Espaziontzia *g, uint32_t seed)
{
	build(&g->ship, seed);
	memset(&g->s, 0, sizeof g->s);
	g->s.seed = seed;
	g->s.tune = g->ship.tune0;
	g->s.room = START;
	g->s.x = MX_DOOR;
	g->s.y = MX_DOOR;
	g->s.face = MX_E;
	g->s.seen = 1 << START;
}

int mx_load(Espaziontzia *g, const MxSave *s)
{
	if (s->room >= MX_ROOMS || s->x >= MX_W || s->y >= MX_W || s->face > 3)
		return 0;
	if (s->talk >= MX_QUESTIONS || s->hits >= MX_BODIES) return 0;
	build(&g->ship, s->seed);
	g->s = *s;
	return mx_furn_at(g, s->room, s->x, s->y) < 0;
}

int mx_furn_at(const Espaziontzia *g, int r, int x, int y)
{
	int i;

	for (i = 0; i < MX_FURN; i++) {
		const MxFurn *f = &g->ship.furn[r][i];

		if (f->kind != MXF_NONE && f->x == x && f->y == y) return i;
	}
	return -1;
}

int mx_door(const Espaziontzia *g, int r, int dir)
{
	int d = g->ship.door[r][dir];

	if (d == MXD_CARD && (g->s.flags & MXS_DOOR1)) return MXD_OPEN;
	if (d == MXD_DEAD && (g->s.flags & MXS_POWER)) return MXD_OPEN;
	return d;
}

int mx_dark(const Espaziontzia *g, int r)
{
	return (g->ship.dark >> r) & 1;
}

static MxResult res(MxEvent e, int val)
{
	MxResult r;

	r.ev = e;
	r.val = val;
	return r;
}

static const int8_t dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };

int mx_drone(const Espaziontzia *g, int r, int *x, int *y)
{
	int d = g->ship.drone[r], t;

	if (!d || (g->s.flags & MXS_FREE)) return 0;
	t = (g->s.turns + (d & 63)) % (2 * (MX_W - 1));
	if (t >= MX_W) t = 2 * (MX_W - 1) - t;
	if (d & 64) { *x = MX_LANE; *y = t; }
	else { *x = t; *y = MX_LANE; }
	return 1;
}

static void place_robot(MxSave *s)
{
	s->room = START;
	s->x = MX_DOOR;
	s->y = MX_DOOR;
	s->face = MX_E;
}

/* A turn has passed; the robot was at (ox, oy) of this room.  Did the drone
 * meet it? */
static int meet(Espaziontzia *g, int ox, int oy, MxResult *r)
{
	MxSave *s = &g->s;
	int bx = -1, by = -1, ax, ay;

	mx_drone(g, s->room, &bx, &by);
	s->turns = (uint16_t)((s->turns + 1) % 50000);	/* 10 divides it */
	if (!mx_drone(g, s->room, &ax, &ay)) return 0;
	if (!(s->x == ax && s->y == ay) &&
	    !(s->x == bx && s->y == by && ox == ax && oy == ay)) return 0;
	s->hits++;
	if (s->hits >= MX_BODIES) {
		*r = res(MXE_LOST, 0);
		return 1;
	}
	s->lost = (uint16_t)(s->lost + MX_REBUILD);
	place_robot(s);
	*r = res(MXE_KILLED, MX_BODIES - s->hits);
	return 1;
}

MxResult mx_wait(Espaziontzia *g)
{
	MxResult r;

	if (meet(g, g->s.x, g->s.y, &r)) return r;
	return res(MXE_NONE, 0);
}

MxResult mx_move(Espaziontzia *g, int dir)
{
	MxSave *s = &g->s;
	int ox = s->x, oy = s->y, x = ox + dx[dir], y = oy + dy[dir];
	int opened = 0, d;
	MxResult r;

	s->face = (uint8_t) dir;
	if (x >= 0 && x < MX_W && y >= 0 && y < MX_W) {
		if (mx_furn_at(g, s->room, x, y) >= 0) return res(MXE_BLOCKED, 0);
		s->x = (uint8_t) x;
		s->y = (uint8_t) y;
		if (meet(g, ox, oy, &r)) return r;
		return res(MXE_STEP, 0);
	}
	/* out of the room: only through the door's tile */
	if ((dir == MX_N || dir == MX_S ? s->x : s->y) != MX_DOOR)
		return res(MXE_BLOCKED, 0);
	d = mx_door(g, s->room, dir);
	if (d == MXD_WALL) return res(MXE_BLOCKED, 0);
	if (d == MXD_DEAD) return res(MXE_DEAD, 0);
	if (d == MXD_CARD) {
		if (!(s->items & MXI_CARD)) return res(MXE_LOCKED, 0);
		s->flags |= MXS_DOOR1;
		opened = 1;
	}
	s->room = (uint8_t) mx_next_room(s->room, dir);
	if (dir == MX_N) s->y = MX_W - 1;
	else if (dir == MX_S) s->y = 0;
	else if (dir == MX_E) s->x = 0;
	else s->x = MX_W - 1;
	s->seen |= (uint16_t)(1 << s->room);
	s->turns = (uint16_t)((s->turns + 1) % 50000);
	return res(opened ? MXE_UNLOCKED : MXE_ROOM, s->room);
}

int mx_right(const Espaziontzia *g, int q)
{
	return (int)((g->s.seed >> (4 * q + 3)) % 3);
}

MxResult mx_say(Espaziontzia *g, int answer)
{
	MxSave *s = &g->s;

	if (!(s->flags & MXS_DONE) || (s->flags & MXS_FREE))
		return res(MXE_NONE, 0);
	if (answer != mx_right(g, s->talk)) {
		s->talk = 0;
		return res(MXE_NOPE, 0);
	}
	if (!(s->items & (MXI_LOG1 << s->talk)))
		return res(MXE_PROOF, s->talk);
	if (++s->talk < MX_QUESTIONS) return res(MXE_TALK, s->talk);
	s->talk = 0;
	s->flags |= MXS_FREE;
	return res(MXE_FREE, 0);
}

static MxResult take(Espaziontzia *g, int bit, const MxFurn *f)
{
	g->s.searched |= (uint32_t) 1 << bit;
	if (!f->item) return res(MXE_NOTHING, 0);
	g->s.items |= f->item;
	return res(MXE_FOUND, f->item);
}

MxResult mx_act(Espaziontzia *g)
{
	MxSave *s = &g->s;
	int i = mx_furn_at(g, s->room, s->x + dx[s->face], s->y + dy[s->face]);
	const MxFurn *f;
	int bit;

	if (i < 0 || (s->flags & MXS_FREE)) return res(MXE_NONE, 0);
	if (mx_dark(g, s->room) && !(s->items & MXI_LAMP))
		return res(MXE_DARK, 0);
	f = &g->ship.furn[s->room][i];
	bit = s->room * MX_FURN + i;
	switch (f->kind) {
	case MXF_CORE:
		if (!(s->flags & MXS_DONE)) return res(MXE_NOTYET, 0);
		return res(MXE_TALK, s->talk);
	case MXF_DRIVE:
		if (s->flags & MXS_DONE) return res(MXE_NOTHING, 0);
		if (!(s->flags & MXS_PARTS)) {
			if ((s->items & MXI_PARTS) != MXI_PARTS)
				return res(MXE_NEEDPARTS,
					   MXI_PARTS & ~s->items);
			s->flags |= MXS_PARTS;
		}
		return res(MXE_TUNE, 0);
	case MXF_FUSEBOX:
		if (s->flags & MXS_POWER) return res(MXE_NOTHING, 0);
		if (!(s->items & MXI_FUSE)) return res(MXE_NEEDFUSE, 0);
		s->flags |= MXS_POWER;
		return res(MXE_POWER, 0);
	case MXF_LOCKER:
		if (!(s->flags & MXS_LOCKER)) return res(MXE_ASKCODE, 0);
		break;
	}
	if (s->searched & ((uint32_t) 1 << bit)) return res(MXE_NOTHING, 0);
	return take(g, bit, f);
}

MxResult mx_code(Espaziontzia *g, int code)
{
	if (code != g->ship.code) {
		g->s.lost = (uint16_t)(g->s.lost + MX_PENALTY);
		return res(MXE_WRONG, 0);
	}
	g->s.flags |= MXS_LOCKER;
	return mx_act(g);
}

MxResult mx_tune(Espaziontzia *g, int c)
{
	int x = c % 3, y = c / 3;
	uint16_t m = (uint16_t)(1 << c);

	if ((g->s.flags & (MXS_PARTS | MXS_DONE)) != MXS_PARTS)
		return res(MXE_NONE, 0);
	if (x > 0) m |= 1 << (c - 1);
	if (x < 2) m |= 1 << (c + 1);
	if (y > 0) m |= 1 << (c - 3);
	if (y < 2) m |= 1 << (c + 3);
	g->s.tune ^= m;
	if (g->s.tune != 0x1FF) return res(MXE_TUNE, 0);
	g->s.flags |= MXS_DONE;
	return res(MXE_DONE, 0);
}
