/* SPDX-License-Identifier: GPL-3.0-or-later
 * sgtab: the engine that runs the table protocols (sgtab.h). */
#include "sgtab.h"

#include <string.h>
#include "../subghz/blocks/decoder.h"
#include "../subghz/blocks/encoder.h"
#include "../subghz/blocks/generic.h"
#include "../subghz/blocks/math.h"
#include "../subghz/protocols/common.h"

#define TAG "SubGhzTable"

typedef struct {
    SubGhzProtocolDecoderBase base;
    uint64_t data; /* decode_data */
    uint64_t out; /* generic.data */
    uint64_t last; /* last_data */
    uint32_t te_last;
    uint32_t te;
    uint16_t outbits; /* generic.data_count_bit */
    uint8_t step; /* parser_step */
    uint8_t cnt; /* decode_count_bit */
    uint16_t aux; /* a counter (header_count, end_count) */
} SgDec;

typedef struct {
    SubGhzProtocolEncoderBase base;
    SubGhzProtocolBlockEncoder encoder;
    SubGhzBlockGeneric generic;
    uint32_t te; /* from the key file (SGN_TE) */
} SgEnc;
SUBGHZ_ASSERT_ENCODER_GENERIC_LAYOUT(SgEnc);

static inline const SgTabDesc* desc_of(const SubGhzProtocol* p) {
    return &sgtab_desc[p - sgtab_protocols];
}

static inline uint32_t u16_at(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static inline uint32_t dd(uint32_t x, uint32_t y) {
    return x < y ? y - x : x - y;
}

/* ---- expressions ---- */

#define STACK 8

typedef struct {
    uint64_t v[STACK];
    int n;
    uint64_t out; /* the key the expression looks at */
    uint64_t data, last;
    uint32_t te, serial, cnt_f;
    uint16_t bits;
    uint8_t cnt, btn;
    const char* name;
    FuriString* text; /* SGE_FMT prints here; NULL: no text */
} Ctx;

/* Print one argument per conversion of fmt: the conversions of the stock
 * printf calls, through the shim's printf (furi_shim.c), one at a time. */
static void sg_print(FuriString* s, const char* fmt, const uint64_t* arg, int n) {
    char spec[16];
    int a = 0;

    while(*fmt) {
        const char* p = strchr(fmt, '%');
        size_t k;
        int len = 0;

        if(p == NULL) {
            furi_string_cat_str(s, fmt);
            return;
        }
        while(fmt < p)
            furi_string_push_back(s, *fmt++);
        k = 1;
        while(p[k] && strchr("-+ #0123456789.", p[k]))
            k++;
        while(p[k] == 'l' || p[k] == 'h') {
            if(p[k] == 'l') len++;
            k++;
        }
        if(p[k] == 0 || k + 2 > sizeof(spec)) {
            furi_string_cat_str(s, p);
            return;
        }
        memcpy(spec, p, k + 1);
        spec[k + 1] = 0;
        fmt = p + k + 1;
        if(p[k] == '%') {
            furi_string_push_back(s, '%');
            continue;
        }
        uint64_t v = a < n ? arg[a] : 0;
        a++;
        if(p[k] == 's')
            furi_string_cat_printf(s, spec, (const char*)(uintptr_t)v);
        else if(len >= 2)
            furi_string_cat_printf(s, spec, (unsigned long long)v);
        else if(len == 1)
            furi_string_cat_printf(s, spec, (unsigned long)(uint32_t)v);
        else
            furi_string_cat_printf(s, spec, (unsigned int)v);
    }
}

/* Run the expression at p; returns where it ended (after SGE_END). */
static const uint8_t* expr(Ctx* c, const uint8_t* p) {
#define PUSH(x)                         \
    do {                                \
        if(c->n < STACK) c->v[c->n++] = (x); \
    } while(0)
#define POP() (c->n > 0 ? c->v[--c->n] : 0)
    for(;;) {
        uint8_t op = *p++;
        uint64_t a, b;

        switch(op) {
        case SGE_END:
            return p;
        case SGE_DATA:
            PUSH(c->data);
            break;
        case SGE_OUT:
            PUSH(c->out);
            break;
        case SGE_BITS:
            PUSH(c->bits);
            break;
        case SGE_CNT:
            PUSH(c->cnt);
            break;
        case SGE_TE:
            PUSH(c->te);
            break;
        case SGE_K8:
            PUSH(*p++);
            break;
        case SGE_K16:
            PUSH(u16_at(p));
            p += 2;
            break;
        case SGE_K32:
            PUSH(u16_at(p) | u16_at(p + 2) << 16);
            p += 4;
            break;
        case SGE_K64:
            a = u16_at(p) | u16_at(p + 2) << 16;
            b = u16_at(p + 4) | u16_at(p + 6) << 16;
            PUSH(a | b << 32);
            p += 8;
            break;
        case SGE_SERIAL:
            PUSH(c->serial);
            break;
        case SGE_BTN:
            PUSH(c->btn);
            break;
        case SGE_CNTF:
            PUSH(c->cnt_f);
            break;
        case SGE_NAME:
            PUSH((uintptr_t)c->name);
            break;
        case SGE_LAST:
            PUSH(c->last);
            break;
        case SGE_SHR:
            a = POP();
            PUSH(*p >= 64 ? 0 : a >> *p);
            p++;
            break;
        case SGE_SHL:
            a = POP();
            PUSH(*p >= 64 ? 0 : a << *p);
            p++;
            break;
        case SGE_NOT:
            a = POP();
            PUSH(~a);
            break;
        case SGE_LNOT:
            a = POP();
            PUSH(!a);
            break;
        case SGE_U32:
            a = POP();
            PUSH((uint32_t)a);
            break;
        case SGE_U16:
            a = POP();
            PUSH((uint16_t)a);
            break;
        case SGE_U8:
            a = POP();
            PUSH((uint8_t)a);
            break;
        case SGE_SETSER:
            c->serial = (uint32_t)POP();
            break;
        case SGE_SETBTN:
            c->btn = (uint8_t)POP();
            break;
        case SGE_SETCNT:
            c->cnt_f = (uint32_t)POP();
            break;
        case SGE_DROP:
            (void)POP();
            break;
        case SGE_STR:
            PUSH((uintptr_t)p);
            p += strlen((const char*)p) + 1;
            break;
        case SGE_FMT:
            if(c->text) sg_print(c->text, (const char*)p, c->v, c->n);
            c->n = 0;
            p += strlen((const char*)p) + 1;
            break;
        case SGE_JZ:
            a = POP();
            if(a == 0) p += *p;
            p++;
            break;
        case SGE_JMP:
            p += *p;
            p++;
            break;
        case SGE_GBTN:
            subghz_block_generic_global.btn_is_available = p[0];
            subghz_block_generic_global.current_btn = c->btn;
            subghz_block_generic_global.btn_length_bit = p[1];
            p += 2;
            break;
        case SGE_GCOUNTER:
            subghz_block_generic_global.cnt_is_available = p[0];
            subghz_block_generic_global.current_cnt = c->cnt_f;
            subghz_block_generic_global.cnt_length_bit = p[1];
            p += 2;
            break;
        default:
            b = POP();
            a = POP();
            switch(op) {
            case SGE_AND:
                PUSH(a & b);
                break;
            case SGE_OR:
                PUSH(a | b);
                break;
            case SGE_XOR:
                PUSH(a ^ b);
                break;
            case SGE_ADD:
                PUSH(a + b);
                break;
            case SGE_SUB:
                PUSH(a - b);
                break;
            case SGE_MUL:
                PUSH(a * b);
                break;
            case SGE_EQ:
                PUSH(a == b);
                break;
            case SGE_NE:
                PUSH(a != b);
                break;
            case SGE_LT:
                PUSH(a < b);
                break;
            case SGE_REV:
                PUSH(subghz_protocol_blocks_reverse_key(a, (uint8_t)b));
                break;
            case SGE_PAR:
                PUSH(subghz_protocol_blocks_get_parity(a, (uint8_t)b));
                break;
            default:
                furi_crash("sgtab: bad expression");
            }
        }
    }
#undef PUSH
#undef POP
}

static void ctx_dec(Ctx* c, const SgDec* d) {
    memset(c, 0, sizeof(*c));
    c->out = d->out;
    c->bits = d->outbits;
    c->data = d->data;
    c->last = d->last;
    c->te = d->te;
    c->cnt = d->cnt;
    c->name = d->base.protocol->name;
}

/* ---- decoder ---- */

/* Protocol quirks too odd for the byte code (hook(n) in protocols.sgt).
 * 0: CAME's 12 bit frame that is really a fast Faac TM's: judged by the
 * gap that follows (dur) in units of the frame's mean Te: CAME repeats
 * every 47 Te (42 to 52), Faac TM every 35.  Only frames slower than any
 * CAME remote (Te 340 us and up) are tested. */
static bool sgtab_hook(uint8_t n, SgDec* d, bool level, uint32_t dur) {
    UNUSED(level);
    if(n == 0) {
        uint32_t te, gap_te;

        if(d->cnt != 12) return false;
        te = d->te / (12 * 3 + 1);
        if(te < 340) return false;
        gap_te = dur / te;
        return gap_te < 42 || gap_te > 52;
    }
    furi_crash("sgtab: no hook");
    return false;
}

static void* sgtab_decoder_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    SgDec* d = malloc(sizeof(SgDec));
    d->base.protocol = subghz_alloc_protocol;
    return d;
}

static void sgtab_decoder_free(void* context) {
    free(context);
}

static void sgtab_decoder_reset(void* context) {
    SgDec* d = context;
    d->step = 0;
    if(desc_of(d->base.protocol)->flags & SGF_RSTLAST) d->last = 0;
}

static void sgtab_feed(void* context, bool level, uint32_t dur) {
    SgDec* d = context;
    const uint8_t* code = sgtab_code + desc_of(d->base.protocol)->dec;
    const uint8_t* p = code + u16_at(code + 2 * d->step);

    for(;;) {
        uint8_t op = *p++;

        if(op & 0x80) {
            bool ok;
            switch(op & 0x0F) {
            case SGC_LOW:
                ok = !level;
                break;
            case SGC_HIGH:
                ok = level;
                break;
            case SGC_DN:
                ok = dd(dur, u16_at(p)) < u16_at(p + 2);
                p += 4;
                break;
            case SGC_DGE:
                ok = dur >= u16_at(p);
                p += 2;
                break;
            case SGC_TN:
                ok = dd(d->te_last, u16_at(p)) < u16_at(p + 2);
                p += 4;
                break;
            case SGC_SN:
                ok = dd(d->te_last + dur, u16_at(p)) < u16_at(p + 2);
                p += 4;
                break;
            case SGC_TGE:
                ok = d->te_last >= u16_at(p);
                p += 2;
                break;
            case SGC_CEQ:
                ok = d->cnt == *p++;
                break;
            case SGC_CGE:
                ok = d->cnt >= *p++;
                break;
            case SGC_AUXEQ:
                ok = d->aux == *p++;
                break;
            case SGC_AUXGE:
                ok = d->aux >= *p++;
                break;
            case SGC_LAST:
                ok = d->last == d->data && d->last;
                break;
            case SGC_HOOK:
                ok = sgtab_hook(*p++, d, level, dur);
                break;
            case SGC_EXPR: {
                Ctx c;
                ctx_dec(&c, d);
                p = expr(&c, p);
                ok = c.n > 0 && c.v[c.n - 1] != 0;
                break;
            }
            default:
                furi_crash("sgtab: bad condition");
            }
            if(op & SGC_NEG) ok = !ok;
            if(!ok) p += *p;
            p++;
            continue;
        }
        switch(op) {
        case SGA_RET:
            return;
        case SGA_CLR:
            d->data = 0;
            d->cnt = 0;
            break;
        case SGA_B0:
        case SGA_B1:
            d->data = d->data << 1 | (op - SGA_B0);
            d->cnt++;
            break;
        case SGA_SHIN:
            d->data = d->data << p[0] | p[1];
            d->cnt++;
            p += 2;
            break;
        case SGA_SAVE:
            d->te_last = dur;
            break;
        case SGA_TESET:
            d->te = dur;
            break;
        case SGA_TEADD:
            d->te += dur;
            break;
        case SGA_TEADDF:
            d->te += dur / p[1] * p[0];
            p += 2;
            break;
        case SGA_TEZERO:
            d->te = 0;
            break;
        case SGA_TEDIV:
            d->te /= (uint32_t)d->cnt * p[0] + p[1];
            p += 2;
            break;
        case SGA_EMIT:
            d->out = d->data;
            d->outbits = d->cnt;
            if(d->base.callback) d->base.callback(&d->base, d->base.context);
            break;
        case SGA_SETOUT: {
            Ctx c;
            ctx_dec(&c, d);
            p = expr(&c, p);
            d->out = c.n ? c.v[c.n - 1] : 0;
            d->outbits = d->cnt;
            break;
        }
        case SGA_LAST:
            d->last = d->data;
            if(desc_of(d->base.protocol)->flags & SGF_LAST32) d->last = (uint32_t)d->last;
            break;
        case SGA_LASTZ:
            d->last = 0;
            break;
        case SGA_GO:
            d->step = *p++;
            break;
        case SGA_JMP:
            p += *p;
            p++;
            break;
        case SGA_AUXINC:
            d->aux++;
            break;
        case SGA_AUXZ:
            d->aux = 0;
            break;
        case SGA_HOOK:
            (void)sgtab_hook(*p++, d, level, dur);
            break;
        default:
            furi_crash("sgtab: bad action");
        }
    }
}

static uint8_t sgtab_get_hash_data(void* context) {
    SgDec* d = context;
    SubGhzBlockDecoder b = {.decode_data = d->data, .decode_count_bit = d->cnt};
    bool n = desc_of(d->base.protocol)->flags & SGF_HASHN;
    return subghz_protocol_blocks_get_hash_data(&b, (d->cnt / 8) + !n);
}

static SubGhzProtocolStatus
    sgtab_serialize(void* context, FlipperFormat* ff, SubGhzRadioPreset* preset) {
    SgDec* d = context;
    const SgTabDesc* t = desc_of(d->base.protocol);
    SubGhzBlockGeneric g = {
        .protocol_name = d->base.protocol->name, .data = d->out, .data_count_bit = d->outbits};
    SubGhzProtocolStatus ret = subghz_block_generic_serialize(&g, ff, preset);

    if((t->flags & SGF_TE) && ret == SubGhzProtocolStatusOk &&
       !flipper_format_write_uint32(ff, "TE", &d->te, 1)) {
        FURI_LOG_E(TAG, "Unable to add TE");
        ret = SubGhzProtocolStatusErrorParserTe;
    }
    return ret;
}

/* Bit, Key and the bit count check of a key file. */
static SubGhzProtocolStatus
    load_key(const SgTabDesc* t, SubGhzBlockGeneric* g, FlipperFormat* ff) {
    SubGhzProtocolStatus ret = subghz_block_generic_deserialize(g, ff);

    if(ret == SubGhzProtocolStatusOk &&
       (g->data_count_bit < t->bits_lo || g->data_count_bit > t->bits_hi)) {
        FURI_LOG_D(TAG, "Wrong number of bits in key");
        ret = SubGhzProtocolStatusErrorValueBitCount;
    }
    return ret;
}

static SubGhzProtocolStatus sgtab_decoder_deserialize(void* context, FlipperFormat* ff) {
    SgDec* d = context;
    const SgTabDesc* t = desc_of(d->base.protocol);
    SubGhzBlockGeneric g = {.data = d->out, .data_count_bit = d->outbits};
    SubGhzProtocolStatus ret = load_key(t, &g, ff);

    d->out = g.data;
    d->outbits = g.data_count_bit;
    if(ret == SubGhzProtocolStatusOk && (t->flags & SGF_TE) && !(t->flags & SGF_TENOLOAD)) {
        if(!flipper_format_rewind(ff)) {
            FURI_LOG_E(TAG, "Rewind error");
            return SubGhzProtocolStatusErrorParserOthers;
        }
        if(!flipper_format_read_uint32(ff, "TE", &d->te, 1) && (t->flags & SGF_TEREQ)) {
            FURI_LOG_E(TAG, "Missing TE");
            return SubGhzProtocolStatusErrorParserTe;
        }
    }
    return ret;
}

static void sgtab_get_string(void* context, FuriString* output) {
    SgDec* d = context;
    Ctx c;

    ctx_dec(&c, d);
    c.text = output;
    expr(&c, sgtab_code + desc_of(d->base.protocol)->txt);
}

const SubGhzProtocolDecoder sgtab_decoder = {
    .alloc = sgtab_decoder_alloc,
    .free = sgtab_decoder_free,
    .feed = sgtab_feed,
    .reset = sgtab_decoder_reset,
    .get_hash_data = sgtab_get_hash_data,
    .serialize = sgtab_serialize,
    .deserialize = sgtab_decoder_deserialize,
    .get_string = sgtab_get_string,
};

/* ---- encoder ---- */

static void* sgtab_encoder_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    const SubGhzProtocol* p = subghz_alloc_protocol;
    SgEnc* e = malloc(sizeof(SgEnc));

    e->base.protocol = p;
    e->generic.protocol_name = p->name;
    e->encoder.repeat = desc_of(p)->repeat;
    e->encoder.is_running = false;
    return e;
}

/* A pulse word: level << 15 | value: value us, or value times the TE of
 * the key file (scaled: the program starts with SGN_TE). */
static const uint8_t*
    pulses(const uint8_t* p, int n, LevelDuration* out, size_t* i, bool scaled, uint32_t te) {
    while(n-- > 0) {
        uint32_t v = u16_at(p);
        uint32_t us = v & 0x7FFF;
        if(scaled) us = te * us;
        if(out) out[*i] = level_duration_make(v >> 15, us);
        (*i)++;
        p += 2;
    }
    return p;
}

/* Run the encoder program; out NULL: only count. */
static size_t upload(const uint8_t* p, const SgEnc* e, LevelDuration* out) {
    const SubGhzBlockGeneric* g = &e->generic;
    bool scaled = *p == SGN_TE;
    uint32_t te = scaled ? e->te : 0;
    const uint8_t* loop = NULL;
    unsigned left = 0;
    size_t i = 0;

    for(;;) {
        uint8_t op = *p++;
        int hi, lo;

        switch(op) {
        case SGN_END:
            return i;
        case SGN_TE:
            p += 7;
            continue;
        case SGN_PULSE:
        case SGN_PULSET: {
            uint32_t v = u16_at(p + 1);
            if(op == SGN_PULSET) v = e->te * v;
            if(out) out[i] = level_duration_make(p[0], v);
            i++;
            p += 3;
            continue;
        }
        case SGN_PULSEB: { /* level8 default16 n8 {bits8 us16}...: by key length */
            uint8_t level = p[0];
            uint32_t v = u16_at(p + 1);
            unsigned n = p[3];

            p += 4;
            for(; n > 0; n--, p += 3)
                if(p[0] == g->data_count_bit) v = u16_at(p + 1);
            if(out) out[i] = level_duration_make(level, v);
            i++;
            continue;
        }
        case SGN_LOOP:
            left = *p++;
            loop = p;
            continue;
        case SGN_ENDL:
            if(--left > 0) p = loop;
            continue;
        case SGN_BITS: /* i = bits - skip; i > stop */
            hi = g->data_count_bit - p[0];
            lo = p[1];
            p += 2;
            break;
        case SGN_BIT:
            hi = p[0] + 1;
            lo = p[0];
            p++;
            break;
        case SGN_TOP:
            hi = g->data_count_bit;
            lo = g->data_count_bit > p[0] ? g->data_count_bit - p[0] : 0;
            p++;
            break;
        default:
            furi_crash("sgtab: bad encoder");
            return i;
        }
        const uint8_t* one = p + 1;
        const uint8_t* zero = one + 2 * p[0] + 1;
        for(int b = hi; b > lo; b--) {
            if(bit_read(g->data, b - 1))
                pulses(one, p[0], out, &i, scaled, te);
            else
                pulses(zero, zero[-1], out, &i, scaled, te);
        }
        p = zero + 2 * zero[-1];
    }
}

/* SGN_TE (first in a program): the TE of the key file. */
static SubGhzProtocolStatus enc_te(SgEnc* e, const uint8_t* p, FlipperFormat* ff) {
    uint32_t te = 0;

    if(p[0] == 1) { /* required */
        if(!flipper_format_rewind(ff)) {
            FURI_LOG_E(TAG, "Rewind error");
            return SubGhzProtocolStatusErrorParserOthers;
        }
        if(!flipper_format_read_uint32(ff, "TE", &e->te, 1)) {
            FURI_LOG_E(TAG, "Missing TE");
            return SubGhzProtocolStatusErrorParserTe;
        }
    } else { /* optional, used when lo < TE < hi (mode 3: any TE) */
        e->te = u16_at(p + 5);
        if(flipper_format_rewind(ff) && flipper_format_read_uint32(ff, "TE", &te, 1) &&
           (p[0] == 3 || (te > u16_at(p + 1) && te < u16_at(p + 3))))
            e->te = te;
    }
    return SubGhzProtocolStatusOk;
}

static SubGhzProtocolStatus sgtab_encoder_deserialize(void* context, FlipperFormat* ff) {
    SgEnc* e = context;
    const SgTabDesc* t = desc_of(e->base.protocol);
    const uint8_t* prog = sgtab_code + t->enc;
    SubGhzProtocolStatus ret = load_key(t, &e->generic, ff);
    size_t n;

    if(ret != SubGhzProtocolStatusOk) return ret;
    if(prog[0] == SGN_TE && (ret = enc_te(e, prog + 1, ff)) != SubGhzProtocolStatusOk)
        return ret;
    if(!(t->flags & SGF_NOREPEAT))
        flipper_format_read_uint32(ff, "Repeat", (uint32_t*)&e->encoder.repeat, 1);
    n = upload(prog, e, NULL);
    if(n > t->maxup) {
        FURI_LOG_E(TAG, "Size upload exceeds allocated encoder buffer.");
        return SubGhzProtocolStatusErrorEncoderGetUpload;
    }
    free(e->encoder.upload);
    e->encoder.upload = malloc(n * sizeof(LevelDuration));
    e->encoder.size_upload = upload(prog, e, e->encoder.upload);
    e->encoder.front = 0;
    e->encoder.is_running = true;
    return ret;
}

const SubGhzProtocolEncoder sgtab_encoder = {
    .alloc = sgtab_encoder_alloc,
    .free = subghz_protocol_encoder_common_free,
    .deserialize = sgtab_encoder_deserialize,
    .stop = subghz_protocol_encoder_common_stop,
    .yield = subghz_protocol_encoder_common_yield,
};
