/* SPDX-License-Identifier: GPL-3.0-or-later
 * sgtab: the simple Sub-GHz protocols as descriptions run by one engine.
 *
 * A fixed-code protocol (Nice FLO, Gate TX, Holtek, ...) is no longer a C
 * file of its own.  It is a description in sgtab/protocols.sgt, compiled by
 * flipper/tools/sgtabc.py into byte programs in sgtab_gen.c:
 *
 *   decoder  a small state machine, one block of code per state, run on
 *            every level/duration pair (sgtab_feed)
 *   encoder  the pulses of one frame, built from the key (upload)
 *   text     the fields (serial, button) and the lines shown for a key
 *
 * The programs hold no pointers, so they stay in flash: a table protocol
 * costs no RAM for its vtables (one shared pair of vtables for all of
 * them), and its decoder state is 48 bytes instead of about 100.
 *
 * The behaviour of every migrated protocol is the one of its C file at the
 * time of the move, quirks included; flipper/tests/subghz/sgdiff.c runs
 * the original files (kept in src/lib/subghz/reference/, never linked into
 * the Flipper build) and the engine side by side and compares every
 * decoded packet, text, saved key and transmitted pulse.
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "../subghz/types.h"
#include "../subghz/protocols/base.h"

/* The protocol whose alloc is being called (receiver.c, transmitter.c set
 * it): SubGhzAlloc takes only the environment, and the table protocols
 * share one alloc. */
extern const SubGhzProtocol* subghz_alloc_protocol;

/* --- decoder byte code ------------------------------------------------
 * Conditions: 0x80 | neg << 4 | code, operands, then one byte: how far to
 * jump forward when the condition is false (counted from after that
 * byte).  Actions: below 0x80.  Durations are little-endian u16. */
#define SGC_NEG 0x10
enum {
    SGC_LOW = 0, /* level is low */
    SGC_HIGH, /* level is high */
    SGC_DN, /* a b: DURATION_DIFF(d, a) < b */
    SGC_DGE, /* a: d >= a */
    SGC_TN, /* a b: DURATION_DIFF(te_last, a) < b */
    SGC_SN, /* a b: DURATION_DIFF(te_last + d, a) < b */
    SGC_CEQ, /* n8: bit count == n */
    SGC_CGE, /* n8: bit count >= n */
    SGC_LAST, /* last == data && last != 0 */
    SGC_EXPR, /* expression (below) until SGE_END: true when non-zero */
    SGC_HOOK, /* n8: sgtab_hook(n) */
    SGC_AUXEQ, /* n8: aux == n */
    SGC_TGE, /* a: te_last >= a */
    SGC_AUXGE, /* n8: aux >= n */
};

enum {
    SGA_RET = 0,
    SGA_CLR, /* data = 0, count = 0 */
    SGA_B0, /* data = data << 1 | 0, count++ */
    SGA_B1,
    SGA_SAVE, /* te_last = d */
    SGA_TESET, /* te = d */
    SGA_TEADD, /* te += d */
    SGA_TEZERO, /* te = 0 */
    SGA_TEDIV, /* k8 m8: te /= count * k + m */
    SGA_EMIT, /* out = data, out bits = count, callback */
    SGA_LAST, /* last = data */
    SGA_LASTZ, /* last = 0 */
    SGA_GO, /* s8: step = s */
    SGA_JMP, /* r8: jump forward */
    SGA_AUXINC,
    SGA_AUXZ,
    SGA_SHIN, /* n8 v8: data = data << n | v, count++ */
    SGA_HOOK, /* n8: sgtab_hook(n), result ignored */
    SGA_TEADDF, /* mul8 div8: te += d / div * mul */
    SGA_SETOUT, /* expression: out = value, out bits = count */
};

/* --- expressions (conditions, fields, text) ---------------------------
 * A stack of 64-bit values. */
enum {
    SGE_END = 0,
    SGE_DATA, /* the bits being received */
    SGE_OUT, /* the key (decoded or loaded) */
    SGE_BITS, /* its bit count */
    SGE_CNT, /* bits received so far */
    SGE_TE,
    SGE_K8, /* v8 */
    SGE_K16, /* v16 */
    SGE_K32, /* v32 */
    SGE_K64, /* v64 */
    SGE_SERIAL,
    SGE_BTN,
    SGE_NAME, /* the protocol name, for %s */
    SGE_SHR, /* n8 */
    SGE_SHL, /* n8 */
    SGE_AND,
    SGE_OR,
    SGE_XOR,
    SGE_ADD,
    SGE_SUB,
    SGE_MUL,
    SGE_NOT, /* ~ */
    SGE_EQ,
    SGE_NE,
    SGE_LT,
    SGE_REV, /* v n: reverse the n low bits of v */
    SGE_PAR, /* v n: parity of the n low bits of v */
    SGE_LNOT, /* ! */
    SGE_SETSER, /* serial = pop */
    SGE_SETBTN, /* btn = pop */
    SGE_FMT, /* string: print it with the whole stack as its arguments */
    SGE_JZ, /* r8: pop, jump forward when zero */
    SGE_JMP, /* r8 */
    SGE_GBTN, /* avail8 len8: the button editor's global (custom_btn) */
    SGE_LAST,
    SGE_U32, /* (uint32_t) */
    SGE_U8, /* (uint8_t) */
    SGE_U16, /* (uint16_t) */
    SGE_STR, /* string: push its address (for %s) */
    SGE_SETCNT, /* generic cnt = pop */
    SGE_CNTF, /* generic cnt */
    SGE_GCOUNTER, /* avail8 len8: the counter editor's global */
    SGE_DROP,
};

/* --- encoder ----------------------------------------------------------
 * In a bit's pulses, a word is level << 15 | value: value us, or (in a
 * program that starts with SGN_TE) value times the key file's TE. */
enum {
    SGN_END = 0,
    SGN_PULSE, /* level8 us16 */
    SGN_BITS, /* skip8 stop8 n1 p16... n0 p16...: the key's bits from the
                 top (less skip) down to stop */
    SGN_BIT, /* idx8 n1 p16... n0 p16...: one bit */
    SGN_TOP, /* n8 n1 p16... n0 p16...: the top n bits */
    SGN_LOOP, /* n8: what follows, up to SGN_ENDL, n times */
    SGN_ENDL,
    SGN_PULSET, /* level8 k16: k times TE */
    SGN_PULSEB, /* level8 default16 n8 {bits8 us16}*n: a pulse whose length
                   depends on the key's bit count (CAME's header) */
    SGN_TE, /* mode8 lo16 hi16 default16 (first, if at all): TE from the key
               file; mode 1: required, 2: default unless lo < TE < hi,
               3: default only when the file has none */
};

/* desc.flags */
#define SGF_TE 0x01 /* key files carry TE (decoder serialize/deserialize) */
#define SGF_TEREQ 0x02 /* decoder deserialize fails without TE */
#define SGF_RSTLAST 0x04 /* reset clears last too */
#define SGF_LAST32 0x08 /* last is 32 bits wide */
#define SGF_TENOLOAD 0x20 /* deserialize does not read TE (serialize still writes it) */
#define SGF_NOREPEAT 0x40 /* the key file's Repeat is ignored */
#define SGF_HASHN 0x10 /* hash over count / 8 bytes (not + 1) */

typedef struct {
    uint16_t dec; /* decoder: state offsets (u16 each), then the code */
    uint16_t enc; /* encoder program, 0 when none */
    uint16_t txt; /* text program */
    uint16_t maxup; /* the largest upload the stock encoder allows */
    uint8_t bits_lo, bits_hi; /* the bit counts a key file may have */
    uint8_t repeat; /* default Repeat */
    uint8_t flags;
} SgTabDesc;

extern const uint8_t sgtab_code[];
extern const SgTabDesc sgtab_desc[];
extern const SubGhzProtocol sgtab_protocols[];
extern const SubGhzProtocolDecoder sgtab_decoder;
extern const SubGhzProtocolEncoder sgtab_encoder;

#include "sgtab_gen.h"
