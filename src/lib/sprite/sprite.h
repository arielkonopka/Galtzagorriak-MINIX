/* SPDX-License-Identifier: GPL-3.0-or-later
 * sprite - 1-bit sprites for the games (Galtzagorriak MINIX).
 * Pure code: no I/O, no malloc, no globals, no RAM of its own.
 *
 * A sprite is a width, a height and rows of bits, MSB left, each row
 * ceil(w/8) bytes (so 8x8 is 8 bytes, 16x16 is 32).  An optional mask of
 * the same layout says which pixels the sprite owns (so a round sprite
 * does not erase the floor around it).  Declare sprites `const`: they
 * then stay in the program image and cost no RAM of their own.
 *
 * Drawing goes through a canvas of two callbacks, so the same code draws
 * into the LCD frame buffer (gui_pixel), a test bitmap or a 90-degree
 * turned view.  Clipping is the canvas's job (gui_pixel clips).
 *
 *   SPR_COPY   the pixels of the mask (all of them, with no mask) become
 *              the sprite's bits: ink and the opaque blanks
 *   SPR_OR     ink is set, everything else is left alone
 *   SPR_ERASE  where there is ink, the canvas is cleared
 *   SPR_XOR    where there is ink, the canvas is flipped: draw twice and it
 *              is gone, so a moving cursor or a shot needs no redraw.
 *              Needs canvas.get; without it the call does nothing.
 *
 * Add SPR_FLIPX and/or SPR_FLIPY to mirror it.  Collisions are on the
 * pixels (spr_hit), or on a sprite's box (spr_box).
 */
#ifndef SPRITE_H
#define SPRITE_H

#include <stdint.h>

typedef struct {
	uint8_t w, h;		/* in pixels, 1..16 wide, 1..16 high */
	const uint8_t *bits;	/* h rows of ceil(w/8) bytes */
	const uint8_t *mask;	/* the same, or NULL (opaque box) */
} Sprite;

typedef struct {
	void (*put)(void *ctx, int x, int y, int on);
	int (*get)(void *ctx, int x, int y);	/* NULL: no SPR_XOR */
	void *ctx;
} SprCanvas;

#define SPR_COPY	0
#define SPR_OR		1
#define SPR_ERASE	2
#define SPR_XOR		3
#define SPR_MODE	3
#define SPR_FLIPX	0x10
#define SPR_FLIPY	0x20

/* Draw s with its top left at (x, y). */
void spr_draw(const Sprite *s, int x, int y, int flags, const SprCanvas *c);

/* The bit at (px, py) of the sprite as drawn with flags (mirroring
 * included); 0 outside it. */
int spr_ink(const Sprite *s, int px, int py, int flags);

/* Do the two sprites, at their places, share a pixel of ink? */
int spr_hit(const Sprite *a, int ax, int ay, const Sprite *b, int bx, int by);

/* Do their boxes overlap?  (the cheap test; try it first) */
int spr_box(const Sprite *a, int ax, int ay, const Sprite *b, int bx, int by);

/* Is the point (px, py) on ink of the sprite at (x, y)? */
int spr_at(const Sprite *s, int x, int y, int px, int py);

#endif /* SPRITE_H */
