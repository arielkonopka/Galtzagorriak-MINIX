/* SPDX-License-Identifier: GPL-3.0-or-later
 * pincore - the rules of the pinball table (pincore.h).
 */
#include <string.h>
#include "pincore.h"

#define STEPS	4			/* in a tick: a ball never jumps a wall */
#define FASTEST	(5 * PIN_ONE / 2)	/* less than its radius in a step */
#define PULL	5

const PinDot pin_bumper[PIN_BUMPERS] = { { 32, 44 }, { 64, 44 }, { 48, 60 } };
const PinDot pin_wall[PIN_WALLS][2] = {
	{ { 1, 16 }, { 1, 84 } }, { { 94, 84 }, { 94, 16 } },
	{ { 1, 16 }, { 16, 1 } }, { { 16, 1 }, { 79, 1 } }, { { 79, 1 }, { 94, 16 } },
	{ { 1, 84 }, { 27, 97 } }, { { 68, 97 }, { 94, 84 } },	/* down to the flippers */
	{ { 14, 66 }, { 22, 80 } }, { { 81, 66 }, { 73, 80 } },	/* slingshots */
	{ { 48, 10 }, { 48, 16 } }
};
#define SLING	7

static int32_t root(int32_t n)
{
	int32_t r = 0, bit = 1L << 15;

	for (; bit; bit >>= 1) if ((r + bit) <= 46340 && (r + bit) * (r + bit) <= n) r += bit;
	return r;
}

static int dice(Pin1 *p, int n)
{
	p->seed ^= p->seed << 13; p->seed ^= p->seed >> 17; p->seed ^= p->seed << 5;
	return (int) ((p->seed >> 8) % (uint32_t) n);
}

static void serve(Pin1 *p)
{
	p->x = (80 + dice(p, 5)) * (int32_t) PIN_ONE;
	p->y = 12 * PIN_ONE;
	p->vx = -(150 + dice(p, 200));
	p->vy = dice(p, 60);
	p->still = 0;
	p->nudges = 3;
}

void pin_new(Pin1 *p, uint32_t seed)
{
	memset(p, 0, sizeof *p);
	p->seed = seed ? seed : 1;
	p->balls = PIN_BALLS;
	serve(p);
}

void pin_flipper(const Pin1 *p, int right, PinDot *pivot, PinDot *tip)
{
	static const int8_t dx[PIN_UP + 1] = { 15, 16, 16, 16, 14 };
	static const int8_t dy[PIN_UP + 1] = { 7, 4, 0, -4, -8 };
	int f = p->flip[right];

	pivot->x = right ? 68 : 27;
	pivot->y = tip->y = 98;
	tip->x = (int16_t) (pivot->x + (right ? -dx[f] : dx[f]));
	tip->y = (int16_t) (tip->y + dy[f]);
}

/* The ball against the point (cx, cy) with the reach r (all in 1/256): out of
 * it, and back with bounce/256 of its speed, and at least kick.  1: touched. */
static int touch(Pin1 *p, int32_t cx, int32_t cy, int32_t r, int bounce, int kick)
{
	int32_t nx = p->x - cx, ny = p->y - cy, d, v;

	if (nx > r || nx < -r || ny > r || ny < -r) return 0;
	d = root(nx * nx + ny * ny);
	if (d >= r) return 0;
	if (d == 0) { nx = 0; ny = -1; d = 1; }
	nx = nx * PIN_ONE / d; ny = ny * PIN_ONE / d;	/* its length is now 256 */
	p->x = cx + nx * r / PIN_ONE; p->y = cy + ny * r / PIN_ONE;
	v = (p->vx * nx + p->vy * ny) / PIN_ONE;
	d = v < 0 ? -v * bounce / PIN_ONE : v;
	if (d < kick) d = kick;
	if (d > v) {
		p->vx += (d - v) * nx / PIN_ONE;
		p->vy += (d - v) * ny / PIN_ONE;
	}
	return 1;
}

/* The same against a line; along: where it was touched, 0 to 256. */
static int line(Pin1 *p, PinDot a, PinDot b, int32_t r, int bounce, int kick, int32_t *along)
{
	int32_t dx = b.x - a.x, dy = b.y - a.y, t;

	t = (p->x - a.x * PIN_ONE) * dx + (p->y - a.y * PIN_ONE) * dy;
	t /= dx * dx + dy * dy;
	if (t < 0) t = 0;
	if (t > PIN_ONE) t = PIN_ONE;
	if (along) *along = t;
	return touch(p, a.x * PIN_ONE + dx * t, a.y * PIN_ONE + dy * t, r, bounce, kick);
}

static int step(Pin1 *p, int buttons)
{
	int i, got = 0, up, moved;
	int32_t t;
	PinDot a, b;

	p->vy += PULL;
	if (p->vx > FASTEST) p->vx = FASTEST;
	if (p->vx < -FASTEST) p->vx = -FASTEST;
	if (p->vy > FASTEST) p->vy = FASTEST;
	if (p->vy < -FASTEST) p->vy = -FASTEST;
	p->x += p->vx; p->y += p->vy;
	for (i = 0; i < PIN_WALLS; i++) {
		if (!line(p, pin_wall[i][0], pin_wall[i][1], PIN_R * PIN_ONE, 140,
			  i == SLING || i == SLING + 1 ? 300 : 0, (int32_t *) 0)) continue;
		if (i == SLING || i == SLING + 1) { p->score += 5; got |= PIN_HIT; }
	}
	for (i = 0; i < PIN_BUMPERS; i++)
		if (touch(p, pin_bumper[i].x * (int32_t) PIN_ONE, pin_bumper[i].y * (int32_t) PIN_ONE,
			  (PIN_BUMPER_R + PIN_R) * PIN_ONE, 200, 330)) {
			p->score += 23;
			got |= PIN_HIT;
			p->vx += dice(p, 41) - 20;
		}
	for (i = 0; i < 2; i++) {
		up = buttons >> i & 1;
		moved = up && p->flip[i] < PIN_UP;
		if (moved) p->flip[i]++;
		else if (!up && p->flip[i]) p->flip[i]--;
		pin_flipper(p, i, &a, &b);
		/* the tip is quicker than the pivot */
		if (line(p, a, b, (PIN_R + 1) * PIN_ONE, moved ? 160 : 60, 0, &t) && moved) {
			p->vy -= 260 + t * 3 / 2;
			p->vx += (i ? -1 : 1) * (120 - t);
		}
	}
	/* a flipper may have pressed it into a wall */
	if (p->x < PIN_R * PIN_ONE) p->x = PIN_R * PIN_ONE;
	if (p->x > (PIN_W - PIN_R) * (int32_t) PIN_ONE) p->x = (PIN_W - PIN_R) * (int32_t) PIN_ONE;
	if (p->y < PIN_R * PIN_ONE) p->y = PIN_R * PIN_ONE;
	/* the letters: rolled over from any side */
	for (i = 0; i < PIN_LETTERS; i++) {
		t = p->x - PIN_LETTER_X(i) * (int32_t) PIN_ONE;
		if (t > 4 * PIN_ONE || t < -4 * PIN_ONE || p->letters >> i & 1) continue;
		t = p->y - PIN_LETTER_Y * PIN_ONE;
		if (t > 4 * PIN_ONE || t < -4 * PIN_ONE) continue;
		p->letters |= (uint8_t) (1 << i);
		p->score += 55;
		got |= PIN_LIT;
		if (p->letters == (1 << PIN_LETTERS) - 1) {
			p->letters = 0;
			p->score += 555;
			got |= PIN_ERIS;
		}
	}
	return got;
}

int pin_tick(Pin1 *p, int buttons)
{
	int i, got = 0;
	int32_t x = p->x, y = p->y;

	if (p->balls == 0) return PIN_OVER;
	for (i = 0; i < STEPS; i++) got |= step(p, buttons);
	x -= p->x; y -= p->y;
	/* one that lies somewhere (on a flipper held up, say) is pushed after a while */
	p->still = (uint16_t) (x * x + y * y < 40000L ? p->still + 1 : 0);
	if (p->still > 90) { p->vy -= 500; p->vx += dice(p, 201) - 100; p->still = 0; }
	if (p->y > (PIN_H + PIN_R) * (int32_t) PIN_ONE) {
		got |= PIN_LOST;
		if (--p->balls == 0) return got | PIN_OVER;
		serve(p);
	}
	return got;
}

int pin_nudge(Pin1 *p)
{
	if (p->nudges == 0 || p->balls == 0) return 0;
	p->nudges--;
	p->vy -= 150;
	p->vx += dice(p, 201) - 100;
	return 1;
}

int pin_pay(const Pin1 *p)
{
	uint32_t n = p->score / PIN_COIN;

	return n > PIN_COINS ? PIN_COINS : (int) n;
}
