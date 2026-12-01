/* SPDX-License-Identifier: GPL-3.0-or-later
 * sprite - see sprite.h. */
#include "sprite.h"

static int rowbyte(const Sprite *s, int px, int py, const uint8_t *src)
{
	int per = (s->w + 7) >> 3;

	return (src[py * per + (px >> 3)] >> (7 - (px & 7))) & 1;
}

static void src_xy(const Sprite *s, int flags, int *px, int *py)
{
	if (flags & SPR_FLIPX) *px = s->w - 1 - *px;
	if (flags & SPR_FLIPY) *py = s->h - 1 - *py;
}

int spr_ink(const Sprite *s, int px, int py, int flags)
{
	if (px < 0 || py < 0 || px >= s->w || py >= s->h) return 0;
	src_xy(s, flags, &px, &py);
	return rowbyte(s, px, py, s->bits);
}

void spr_draw(const Sprite *s, int x, int y, int flags, const SprCanvas *c)
{
	int px, py, sx, sy, ink, own, mode = flags & SPR_MODE;

	if (mode == SPR_XOR && c->get == 0) return;
	for (py = 0; py < s->h; py++)
		for (px = 0; px < s->w; px++) {
			sx = px; sy = py;
			src_xy(s, flags, &sx, &sy);
			ink = rowbyte(s, sx, sy, s->bits);
			switch (mode) {
			case SPR_COPY:
				own = s->mask ? rowbyte(s, sx, sy, s->mask) : 1;
				if (own || ink) c->put(c->ctx, x + px, y + py, ink);
				break;
			case SPR_OR:
				if (ink) c->put(c->ctx, x + px, y + py, 1);
				break;
			case SPR_ERASE:
				if (ink) c->put(c->ctx, x + px, y + py, 0);
				break;
			default:	/* SPR_XOR */
				if (ink)
					c->put(c->ctx, x + px, y + py,
					       !c->get(c->ctx, x + px, y + py));
				break;
			}
		}
}

int spr_box(const Sprite *a, int ax, int ay, const Sprite *b, int bx, int by)
{
	return ax < bx + b->w && bx < ax + a->w &&
	       ay < by + b->h && by < ay + a->h;
}

int spr_hit(const Sprite *a, int ax, int ay, const Sprite *b, int bx, int by)
{
	int x0, x1, y0, y1, x, y;

	if (!spr_box(a, ax, ay, b, bx, by)) return 0;
	x0 = ax > bx ? ax : bx;
	y0 = ay > by ? ay : by;
	x1 = (ax + a->w < bx + b->w ? ax + a->w : bx + b->w) - 1;
	y1 = (ay + a->h < by + b->h ? ay + a->h : by + b->h) - 1;
	for (y = y0; y <= y1; y++)
		for (x = x0; x <= x1; x++)
			if (spr_ink(a, x - ax, y - ay, 0) &&
			    spr_ink(b, x - bx, y - by, 0))
				return 1;
	return 0;
}

int spr_at(const Sprite *s, int x, int y, int px, int py)
{
	return spr_ink(s, px - x, py - y, 0);
}
