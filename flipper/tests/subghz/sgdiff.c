/* SPDX-License-Identifier: GPL-3.0-or-later
 * sgdiff: proof that the sgtab table protocols behave as the C files they
 * replaced.  Built twice from this one source (Makefile):
 *
 *   build/sgdiff-ref  the library as it was: the original protocol files
 *                     (src/lib/subghz/subghz/reference/), no sgtab
 *   build/sgdiff-new  the library as shipped: the same protocols from
 *                     sgtab/protocols.sgt through the sgtab engine
 *
 * Both print a trace of everything a protocol does that anyone can see,
 * and the two traces must be identical (cmp):
 *
 *   1. every decoder on its own, fed every RAW capture in vectors/ and a
 *      stream of generated signals (below), with resets at random places:
 *      for each packet, its text (get_string), its key file (serialize),
 *      its hash and the button editor's globals;
 *   2. every encoder, for bit counts 0..80 and a set of keys, with and
 *      without Repeat and TE: the load status, then every pulse sent
 *      (as a checksum and a count);
 *   3. every decoder's deserialize of the same key files: status, text and
 *      the key file written back.
 *
 * The stream (sgdiff-ref -g): the frames of every encoder (keys of every
 * bit count it takes) sent as they are, with jitter of 5 to 40 per cent,
 * the whole frame faster or slower, pulses dropped, merged or split, and
 * random noise and gaps between frames.  Seeds are fixed: every run is the
 * same.
 *
 *	sgdiff -g STREAM EDGES		write the stream and STREAM.t (ref
 *					build; EDGES: sgtabc.py --edges)
 *	sgdiff VECDIR STREAM		print the trace
 */
#include <dirent.h>
#include <sgfile.h>
#include <subghz/registry.h>
#include <subghz/blocks/generic.h>
#include <lib/flipper_format/flipper_format.h>

extern const SubGhzProtocol* subghz_alloc_protocol;

static uint64_t rng = 0x9E3779B97F4A7C15ull;

static uint32_t rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (uint32_t)(rng >> 16);
}

static const SubGhzProtocolRegistry* reg = &subghz_protocol_registry;

/* ---- key files ---- */

static void key_file(
    FuriString* s,
    const char* proto,
    unsigned bits,
    uint64_t key,
    int repeat,
    int te) {
    furi_string_printf(
        s,
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: 433920000\n"
        "Preset: FuriHalSubGhzPresetOok650Async\nProtocol: %s\nBit: %u\nKey: ",
        proto,
        bits);
    for(int i = 7; i >= 0; i--)
        furi_string_cat_printf(s, "%02X%s", (unsigned)((key >> (8 * i)) & 0xFF), i ? " " : "\n");
    if(te) furi_string_cat_printf(s, "TE: %d\n", te);
    if(repeat) furi_string_cat_printf(s, "Repeat: %d\n", repeat);
}

static uint64_t key_n(int k, unsigned bits) {
    uint64_t m = bits >= 64 ? ~0ull : ((1ull << bits) - 1);
    if(k == 0) return 0;
    if(k == 1) return ~0ull & m;
    if(k == 2) return 0xAAAAAAAAAAAAAAAAull & m;
    return ((uint64_t)rnd() << 32 | rnd()) & m;
}

/* The pulses of a loaded transmitter, at most max; returns the count. */
static size_t pulses(SubGhzTransmitter* t, uint32_t* out, size_t max) {
    size_t n = 0;
    for(;;) {
        LevelDuration ld = subghz_transmitter_yield(t);
        if(level_duration_is_reset(ld) || n == max) break;
        if(out) out[n] = (level_duration_get_level(ld) ? 0x80000000u : 0) |
                         (level_duration_get_duration(ld) & 0x3FFFFFFF);
        n++;
    }
    return n;
}

/* ---- the stream (ref build) ---- */

static void put(FILE* f, bool level, uint32_t us) {
    uint32_t v = (level ? 0x80000000u : 0) | (us & 0x3FFFFFFF);
    fwrite(&v, 4, 1, f);
}

static void frame(FILE* f, const uint32_t* p, size_t n, int variant) {
    int pct = 5 + (int)(rnd() % 36);
    int scale = 85 + (int)(rnd() % 31);
    uint32_t carry = 0;

    for(size_t i = 0; i < n; i++) {
        bool lv = p[i] >> 31;
        uint32_t us = p[i] & 0x3FFFFFFF;

        switch(variant) {
        case 1: /* jitter */
            us = us + (int64_t)us * ((int)(rnd() % (2 * pct + 1)) - pct) / 100;
            break;
        case 2: /* faster or slower */
            us = (uint32_t)((uint64_t)us * scale / 100);
            break;
        case 3: /* a pulse dropped */
            if(rnd() % 23 == 0) continue;
            break;
        case 4: /* two merged */
            if(rnd() % 19 == 0) {
                carry += us;
                continue;
            }
            us += carry;
            carry = 0;
            break;
        case 5: /* one split */
            if(rnd() % 17 == 0 && us > 60) {
                uint32_t a = us / 3;
                put(f, lv, a);
                put(f, !lv, 20 + rnd() % 80);
                us -= a;
            }
            break;
        }
        put(f, lv, us ? us : 1);
    }
}

/* The targeted part (STREAM.t): for each table protocol, its frames with
 * one pulse at a time set to each duration at the edge of one of its
 * decoder's conditions (sgtabc.py --edges), fed to its own decoder only. */
static void gen_edges(SubGhzEnvironment* env, const char* edges, const char* path) {
    FILE* in = fopen(edges, "r");
    FILE* f = fopen(path, "wb");
    FlipperFormat* ff = flipper_format_string_alloc();
    FuriString* s = furi_string_alloc();
    static uint32_t buf[20000], tmp[20000];
    char line[4096];
    const char* why;

    if(in == NULL || f == NULL) {
        perror(edges);
        exit(2);
    }
    while(fgets(line, sizeof(line), in)) {
        char* tab = strchr(line, '\t');
        uint32_t ev[256];
        int ne = 0;

        if(tab == NULL) continue;
        *tab = 0;
        for(char* q = strtok(tab + 1, " \n"); q && ne < 256; q = strtok(NULL, " \n"))
            ev[ne++] = strtoul(q, NULL, 10);
        const SubGhzProtocol* p = subghz_protocol_registry_get_by_name(reg, line);
        if(p == NULL || !p->encoder || !p->encoder->alloc) continue;

        unsigned ok[96];
        int nok = 0;
        for(unsigned b = 1; b <= 80; b++) {
            key_file(s, p->name, b, 1, 1, 0);
            flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
            SubGhzTransmitter* t = sg_transmitter(env, ff, &why);
            if(t) {
                ok[nok++] = b;
                subghz_transmitter_free(t);
            }
        }
        long start = ftell(f);
        uint32_t len = strlen(line), count = 0;
        fwrite(&len, 4, 1, f);
        fwrite(line, 1, len, f);
        fwrite(&count, 4, 1, f);
        for(int i = 0; i < nok; i++) {
            if(i != 0 && i != nok - 1) continue;
            for(int k = 1; k <= 3; k++) {
                key_file(s, p->name, ok[i], key_n(k, ok[i]), 2, 0);
                flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
                SubGhzTransmitter* t = sg_transmitter(env, ff, &why);
                if(t == NULL) continue;
                size_t n = pulses(t, buf, sizeof(buf) / sizeof(buf[0]));
                subghz_transmitter_free(t);
                for(size_t pos = 0; pos < n; pos++) {
                    if(n > 40 && pos >= 12 && pos + 12 < n && rnd() % (n / 16) != 0) continue;
                    for(int e = 0; e < ne; e++) {
                        memcpy(tmp, buf, n * 4);
                        tmp[pos] = (tmp[pos] & 0x80000000u) | ev[e];
                        put(f, false, 50000);
                        fwrite(tmp, 4, n, f);
                        put(f, false, 60000);
                        count += n + 2;
                    }
                }
            }
        }
        long end = ftell(f);
        fseek(f, start + 4 + len, SEEK_SET);
        fwrite(&count, 4, 1, f);
        fseek(f, end, SEEK_SET);
    }
    fclose(in);
    fclose(f);
    furi_string_free(s);
    flipper_format_free(ff);
}

static int gen(const char* path) {
    SubGhzEnvironment* env = sg_env_alloc("/nonexistent", NULL);
    FlipperFormat* ff = flipper_format_string_alloc();
    FuriString* s = furi_string_alloc();
    static uint32_t buf[20000];
    FILE* f = fopen(path, "wb");
    const char* why;

    if(f == NULL) {
        perror(path);
        return 2;
    }
    for(size_t r = 0; r < subghz_protocol_registry_count(reg); r++) {
        const SubGhzProtocol* p = subghz_protocol_registry_get_by_index(reg, r);
        unsigned ok[96];
        int nok = 0;

        if(!p->encoder || !p->encoder->alloc) continue;
        for(unsigned b = 1; b <= 80; b++) {
            key_file(s, p->name, b, 1, 1, 0);
            flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
            SubGhzTransmitter* t = sg_transmitter(env, ff, &why);
            if(t) {
                ok[nok++] = b;
                subghz_transmitter_free(t);
            }
        }
        for(int i = 0; i < nok; i++) {
            /* every bit count up to 4 of them; else first, last and 2 */
            if(nok > 4 && i != 0 && i != nok - 1 && rnd() % (nok / 2) != 0) continue;
            for(int k = 0; k < 6; k++) {
                key_file(s, p->name, ok[i], key_n(k, ok[i]), 2, 0);
                flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
                SubGhzTransmitter* t = sg_transmitter(env, ff, &why);
                if(t == NULL) continue;
                size_t n = pulses(t, buf, sizeof(buf) / sizeof(buf[0]));
                subghz_transmitter_free(t);
                for(int v = 0; v < 6; v++) {
                    frame(f, buf, n, v);
                    for(int z = rnd() % 4; z > 0; z--)
                        put(f, rnd() & 1, 30 + rnd() % 3000);
                    put(f, false, 20000 + rnd() % 100000);
                    if(rnd() % 7 == 0) put(f, false, 0x40000000 >> 0); /* reset */
                }
            }
        }
    }
    /* noise */
    for(int i = 0; i < 200000; i++)
        put(f, i & 1, 50 + rnd() % (rnd() % 8 ? 2000 : 30000));
    fclose(f);
    furi_string_free(s);
    flipper_format_free(ff);
    sg_env_free(env);
    return 0;
}

/* ---- the trace ---- */

static void esc(const char* t) {
    for(; *t; t++) {
        if(*t == '\r')
            fputs("\\r", stdout);
        else if(*t == '\n')
            fputs("\\n", stdout);
        else
            putchar(*t);
    }
}

static void globals(void) {
    SubGhzBlockGenericGlobal* g = &subghz_block_generic_global;
    printf(" G%d/%u/%u", g->btn_is_available, g->current_btn, g->btn_length_bit);
}

static void show_decoder(SubGhzProtocolDecoderBase* d) {
    FuriString* s = furi_string_alloc();
    FlipperFormat* ff = flipper_format_string_alloc();
    SubGhzRadioPreset preset = {
        .name = furi_string_alloc_set("AM650"), .frequency = 433920000};
    size_t len;

    subghz_block_generic_global_reset(NULL);
    subghz_protocol_decoder_base_get_string(d, s);
    printf(" T:");
    esc(furi_string_get_cstr(s));
    globals();
    int st = subghz_protocol_decoder_base_serialize(d, ff, &preset);
    printf(" S%d:", st);
    esc(flipper_format_text(ff, &len));
    furi_string_free(preset.name);
    furi_string_free(s);
    flipper_format_free(ff);
}

static const char* where;
static long at;

static void cb(SubGhzProtocolDecoderBase* d, void* ctx) {
    UNUSED(ctx);
    printf("%s %s@%ld H%u", d->protocol->name, where, at,
           subghz_protocol_decoder_base_get_hash_data(d));
    show_decoder(d);
    putchar('\n');
}

static void feed_vectors(SubGhzProtocolDecoderBase* d, const char* dir) {
    DIR* dp = opendir(dir);
    struct dirent* e;
    char* names[256];
    int n = 0;

    while(dp && (e = readdir(dp)) != NULL && n < 256)
        if(strstr(e->d_name, ".sub")) names[n++] = strdup(e->d_name);
    if(dp) closedir(dp);
    for(int i = 0; i < n; i++)
        for(int j = i + 1; j < n; j++)
            if(strcmp(names[i], names[j]) > 0) {
                char* t = names[i];
                names[i] = names[j];
                names[j] = t;
            }
    for(int i = 0; i < n; i++) {
        char path[512];
        SgFile f;
        const char* why;
        bool level;
        uint32_t us;

        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        where = names[i];
        at = 0;
        if(sg_open(&f, path, &why) == 0) {
            if(f.raw)
                while(sg_raw_next(&f, &level, &us) == 1) {
                    d->protocol->decoder->feed(d, level, us);
                    at++;
                }
            sg_close(&f);
        }
        d->protocol->decoder->reset(d);
        free(names[i]);
    }
}

static void feed_stream(SubGhzProtocolDecoderBase* d, const uint32_t* v, long n) {
    where = "stream";
    for(at = 0; at < n; at++) {
        if(v[at] == 0x40000000u)
            d->protocol->decoder->reset(d);
        else
            d->protocol->decoder->feed(d, v[at] >> 31, v[at] & 0x3FFFFFFF);
    }
}

static void feed_targets(SubGhzProtocolDecoderBase* d, const char* stream) {
    char path[512], name[128];
    uint32_t len, count, x;
    FILE* f;

    snprintf(path, sizeof(path), "%s.t", stream);
    if((f = fopen(path, "rb")) == NULL) return;
    while(fread(&len, 4, 1, f) == 1 && len < sizeof(name)) {
        if(fread(name, 1, len, f) != len || fread(&count, 4, 1, f) != 1) break;
        name[len] = 0;
        if(strcmp(name, d->protocol->name) != 0) {
            fseek(f, 4L * count, SEEK_CUR);
            continue;
        }
        where = "edges";
        d->protocol->decoder->reset(d);
        for(at = 0; at < (long)count && fread(&x, 4, 1, f) == 1; at++)
            d->protocol->decoder->feed(d, x >> 31, x & 0x3FFFFFFF);
    }
    fclose(f);
}

static uint64_t fnv(uint64_t h, uint32_t v) {
    for(int i = 0; i < 4; i++) {
        h ^= (v >> (8 * i)) & 0xFF;
        h *= 0x100000001B3ull;
    }
    return h;
}

static void keys(SubGhzEnvironment* env, const SubGhzProtocol* p) {
    FlipperFormat* ff = flipper_format_string_alloc();
    FuriString* s = furi_string_alloc();
    static uint32_t buf[40000];
    const char* why;

    for(unsigned b = 0; b <= 80; b++)
        for(int k = 0; k < 5; k++)
            for(int var = 0; var < 3; var++) {
                int repeat = var == 1 ? 1 : 0, te = var == 2 ? 345 : 0;
                key_file(s, p->name, b, key_n(k, b), repeat, te);
                printf("%s b%u k%d v%d:", p->name, b, k, var);
                if(p->encoder && p->encoder->alloc) {
                    flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
                    SubGhzTransmitter* t = sg_transmitter(env, ff, &why);
                    if(t) {
                        size_t n = pulses(t, buf, sizeof(buf) / sizeof(buf[0]));
                        uint64_t h = 0xCBF29CE484222325ull;
                        for(size_t i = 0; i < n; i++)
                            h = fnv(h, buf[i]);
                        printf(" E%zu/%016llX", n, (unsigned long long)h);
                        subghz_transmitter_free(t);
                    } else
                        printf(" E-");
                }
                if(p->decoder && p->decoder->alloc) {
                    subghz_alloc_protocol = p;
                    SubGhzProtocolDecoderBase* d = p->decoder->alloc(env);
                    flipper_format_set_text(ff, furi_string_get_cstr(s), furi_string_size(s));
                    int st = subghz_protocol_decoder_base_deserialize(d, ff);
                    printf(" D%d", st);
                    if(st == 0) show_decoder(d);
                    p->decoder->free(d);
                }
                putchar('\n');
            }
    furi_string_free(s);
    flipper_format_free(ff);
}

int main(int argc, char** argv) {
    if(argc == 4 && strcmp(argv[1], "-g") == 0) {
        char t[512];
        int r = gen(argv[2]);
        SubGhzEnvironment* env = sg_env_alloc("/nonexistent", NULL);
        snprintf(t, sizeof(t), "%s.t", argv[2]);
        gen_edges(env, argv[3], t);
        sg_env_free(env);
        return r;
    }
    if(argc != 3) {
        fprintf(stderr, "usage: sgdiff -g STREAM EDGES | sgdiff VECDIR STREAM\n");
        return 2;
    }
    FILE* f = fopen(argv[2], "rb");
    if(f == NULL) {
        perror(argv[2]);
        return 2;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f) / 4;
    fseek(f, 0, SEEK_SET);
    uint32_t* v = malloc(n * 4 + 4);
    if(fread(v, 4, n, f) != (size_t)n) return 2;
    fclose(f);

    SubGhzEnvironment* env = sg_env_alloc("/nonexistent", NULL);
    for(size_t r = 0; r < subghz_protocol_registry_count(reg); r++) {
        const SubGhzProtocol* p = subghz_protocol_registry_get_by_index(reg, r);
        if(!p->decoder || !p->decoder->alloc) continue;
        subghz_alloc_protocol = p;
        SubGhzProtocolDecoderBase* d = p->decoder->alloc(env);
        subghz_protocol_decoder_base_set_decoder_callback(d, cb, NULL);
        feed_vectors(d, argv[1]);
        feed_stream(d, v, n);
        feed_targets(d, argv[2]);
        p->decoder->free(d);
    }
    for(size_t r = 0; r < subghz_protocol_registry_count(reg); r++)
        keys(env, subghz_protocol_registry_get_by_index(reg, r));
    sg_env_free(env);
    free(v);
    return 0;
}
