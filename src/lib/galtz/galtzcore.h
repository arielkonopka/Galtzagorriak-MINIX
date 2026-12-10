/* SPDX-License-Identifier: GPL-3.0-or-later
 * galtzcore - the rules of the galtzagorri, the virtual pet of the Passport
 * app (Galtzagorriak MINIX; docs/spec/galtzagorri-pet.md).  Pure logic: no
 * I/O, no malloc, no globals, no clock: the caller passes the time.
 *
 * The pet "lives" by arithmetic: the state holds timestamps (minutes since
 * 2026-01-01 UTC) and is compared with the RTC when the app opens, so a
 * closed app costs no RAM and writes nothing.  Needs: water (dies after 10
 * days without), food (20 days), work (2 days at birth, up to 7 when old;
 * the user's own use of the Flipper counts as work).
 *
 * RAM: sizeof(GzPet) (about 100 B) owned by the caller.  No flash writes.
 */
#ifndef GALTZ_CORE_H
#define GALTZ_CORE_H

#include <stdint.h>

#define GZ_EPOCH	1767225600L	/* 2026-01-01 00:00 UTC, as a time_t */
#define GZ_DAY		1440L		/* minutes */
#define GZ_WATER_MAX	(10 * GZ_DAY)
#define GZ_FOOD_MAX	(20 * GZ_DAY)
#define GZ_WORK_MIN	(2 * GZ_DAY)	/* the work limit at birth */
#define GZ_WORK_CAP	(7 * GZ_DAY)	/* ... and when old */
#define GZ_USE_MULT	4		/* an awake minute counts as this many of work */
#define GZ_USE_DAY	480		/* at most this many minutes of credit a day */

#define GZ_NTRAITS	10
#define GZ_NFRIENDS	8
#define GZ_SLOT		112		/* bytes of a saved state slot */
#define GZ_SLOT_V2	104		/* the toy-lock layout (#624): no bertso */
#define GZ_NLOCK	16	/* words of the wierszi's shared dictionary */
#define GZ_BERTSO_LINES	4	/* lines of the pet's little wierszi (rhyme) */
#define GZ_BERTSO_SPACE	(GZ_NLOCK * GZ_NLOCK)	/* ordered word pairs it may try, a line */

enum { GZ_T_SOCIAL, GZ_T_APPETITE, GZ_T_DILIGENCE, GZ_T_CURIOSITY, GZ_T_HUMOUR,
       GZ_T_BRAVERY, GZ_T_NEATNESS, GZ_T_SLEEPY, GZ_T_MUSIC, GZ_T_STUBBORN };

enum { GZ_ALIVE = 0, GZ_D_WATER = 1, GZ_D_FOOD = 2, GZ_D_WORK = 3 };

typedef struct {
	uint32_t counter;		/* slot counter, the newer valid slot wins */
	uint32_t born, water, food, work;	/* minutes */
	uint32_t died;			/* minutes; 0 = alive */
	uint8_t  cause;			/* GZ_D_* */
	uint32_t seed;
	uint8_t  trait[GZ_NTRAITS];	/* 0..15 */
	uint32_t items, worn;		/* bit masks */
	uint16_t done, streak, mers, finds;
	uint32_t awake_seen;		/* the kernel's awake seconds at the last look */
	uint16_t credit_day;		/* the day (minutes / 1440) of the last use credit */
	uint16_t credit_used;		/* minutes of credit given that day */
	uint8_t  nfriends;
	uint32_t friend_[GZ_NFRIENDS];	/* peer id (24 bits) << 8 | liking (0..2) */
	uint8_t  bertso_found;		/* bit i: line i of the wierszi is found */
	uint16_t bertso_tries[GZ_BERTSO_LINES];	/* its search position in each line */
} GzPet;

/* Minutes since 2026-01-01 of a time_t (0 before it). */
uint32_t gz_minutes(long t);

/* A new pet: traits come from the seed. */
void gz_born(GzPet *p, uint32_t seed, uint32_t now);

/* The work limit in minutes for a pet of this age (also for a given pet). */
uint32_t gz_work_limit(uint32_t age_min);

/* Credit the user's own use: awake_s is the kernel's counter now. */
void gz_use(GzPet *p, uint32_t awake_s, uint32_t now);

/* Mark a pet dead if a limit has passed (call after gz_use); returns the
 * cause (GZ_ALIVE if it lives). */
int gz_check(GzPet *p, uint32_t now);

/* Minutes left until each need runs out (0 if past), or all 0 when dead. */
void gz_left(const GzPet *p, uint32_t now, uint32_t left[3]);

/* Care.  Return 0, or -1 when the pet is dead. */
int gz_give_water(GzPet *p, uint32_t now);
int gz_give_food(GzPet *p, uint32_t now, int favourite);
/* A task ended: full = 1 when it ran to its end (the work clock restarts),
 * 0 when you stopped it half way (half of the time since the last work). */
int gz_work_done(GzPet *p, uint32_t now, int full);

/* Is a notice due: the soonest need has less than 12 hours left. */
int gz_calling(const GzPet *p, uint32_t now);

/* Items unlocked by age and by the work done: a bit mask. */
uint32_t gz_unlocked(const GzPet *p, uint32_t now);

/* Two pets' liking from the traits and the ids: 0 dislike, 1 neutral, 2 like.
 * Symmetric in its arguments. */
int gz_liking(const uint8_t *ta, uint32_t ida, const uint8_t *tb, uint32_t idb);
/* Remember a friend (replaces a lower liking when full); 0 ok. */
int gz_befriend(GzPet *p, uint32_t id, int liking);

/* The saved slot: GZ_SLOT bytes with a CRC. */
void gz_pack(const GzPet *p, uint8_t *b);
int gz_unpack(const uint8_t *b, GzPet *p);	/* 0 ok, -1 bad CRC or version */
/* Choose the newer valid of two slots into p: 0 ok, -1 none valid. */
int gz_choose(const uint8_t *a, const uint8_t *b, GzPet *p);
/* Load from an n-byte buffer, trying every past slot size: 0 ok, -1 none
 * valid.  Read GZ_SLOT * 2 bytes (or the whole file, if shorter) into it
 * first - that covers every size a slot has ever had. */
int gz_load(const uint8_t *buf, int n, GzPet *p);

/* ---- the wierszi: a little made-up rhyme, 4 lines of 2 words each,
 * shipped only as its word-pair hashes (desgame.h's classic DES crypt,
 * the one "nobody uses any more": weak, retired, exactly why it can be
 * brute-forced for fun).  Nothing to do with the device's root account
 * or pwdauth's R3.3: these are the game's own data file, no shadow, no
 * privilege.  The fixed shuffle is the same for every device (the data
 * is shared, not per-pet), so core only needs the pet's own progress. */

/* The (a,b) word-list indices (0..15 each) to try at position idx (0..
 * GZ_BERTSO_SPACE-1) of line's fixed order. */
void gz_bertso_pair(int line, int idx, int *a, int *b);
/* The next untried candidate of this line, advancing its progress by one
 * (*a,*b set); 0 if the line is already found or (should not happen)
 * its whole space is spent.  The caller does the crypt(3) comparison and
 * calls gz_bertso_mark() on a match. */
int gz_bertso_next(GzPet *p, int line, int *a, int *b);
/* Mark a line found; harmless if called again. */
void gz_bertso_mark(GzPet *p, int line);
/* 1 once every line is found. */
int gz_bertso_done(const GzPet *p);

/* ---- the task catalogue: one tab separated line each ---- */
enum { GZ_K_UNKNOWN, GZ_K_SORTMENU, GZ_K_SORTTUNES, GZ_K_BLEDIFF, GZ_K_DUPES,
       GZ_K_EMPTY, GZ_K_NOISE, GZ_K_FIELD, GZ_K_MERSENNE, GZ_K_PI, GZ_K_COLLATZ,
       GZ_K_PRIMES, GZ_K_LIFE, GZ_K_FICTION, GZ_K_GAME, GZ_K_BERTSO, GZ_NKINDS };
#define GZN_LAUNCHER	1
#define GZN_RADIO	2
#define GZN_BLE		4
#define GZN_POWER	8
#define GZN_SD		16
#define GZF_CK		1	/* checkpoints */
#define GZF_BG		2	/* may continue with the app closed */
#define GZF_REAL	4	/* changes something on the Flipper */

typedef struct {
	char id[8];
	uint8_t kind, needs, flags;
	uint16_t minutes;
	char title[40];
} GzTask;

/* Parse "id<TAB>kind<TAB>minutes<TAB>needs<TAB>flags<TAB>title" (a line
 * without its newline).  0 ok, -1 not a task (comment, blank or bad). */
int gz_task_parse(const char *line, GzTask *t);

/* Offer up to 3 different line numbers of n catalogue lines, chosen by the
 * key (seed and day) and avoiding the recent ones; returns how many. */
int gz_offer(uint32_t n, uint32_t key, const uint16_t *recent, int nrecent, uint16_t out[3]);

#endif
