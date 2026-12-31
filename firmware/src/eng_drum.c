/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments; GRAVEDRIFT changes 2026 */
/* DRUM, as GRAVEDRIFT 4 leaves it: silent. The kits (drum_voice.c, Felucca's and GHOULBOX's CRYPT) are gone and the engine is
 * never offered. A track of it in a project, a user preset or the autosave of before keeps everything: its engine, KIT,
 * steps, lane hits, levels. It opens, shows its grid, can be edited and saved, and plays nothing; GRAVEDRIFT 3.3.1 or
 * GHOULBOX plays it again. A sound picked on the track replaces it, as ever. MIDI > SEQ OUT still sends its hits.
 * What is left here is what the rest of the firmware asks: the lanes of the grid, their notes and names. */
#include "kits.h"                 /* generated: tools/gen_kits.py */
enum { DV_KICK, DV_SNARE, DV_CLAP, DV_HATC, DV_HATO, DV_TOM, DV_RIM, DV_BELL, DV_NLANE };
enum {
    DVT_PUNCH, DVT_ROUND, DVT_SNARE, DVT_CLAP, DVT_HATC, DVT_HATO, DVT_TOM, DVT_CONGA, DVT_RIM, DVT_CLAVE,
    DVT_BELL, DVT_CYM, DVT_COUNT
};
/* 1.4.1: each part's lanes muted (bit l: lane l), the EDIT layer's black keys 1..8 (ui_layer.c EQA_DRUM): a channel
 * mute (nothing sounds now: the grid still shows them). Performance state: not saved, not recorded, no undo; a sound load into the
 * track (ui.c load_begin) and a project load (project_restore_runtime) clear it, power-off too */
static uint8_t drum_mute[NPART];

/* ----------------------------------------------------- the grid's lanes --- */
/* A step's lane hits (step_t.hit / acc, the DRUM grid: SEQ > STEP on a DRUM track) play these GM notes, on any
 * engine: DRUM strikes its lanes, a synth plays the pitches. Each is the designed pitch of
 * its lane (st 0 in DRUM_GM) */
static const uint8_t DRUM_LANE_NOTE[NLANE] = {36, 40, 45, 47, 48, 50, 57, 59};   /* KICK SNARE CLAP HAT OPEN TOM RIDE BELL */

/* the lane a note's hit shows on: its own, or its nearest kin's (kit_hit_of: 27 hits) */
static uint32_t kit_hit_of(uint32_t note);
static uint32_t drum_lane(uint32_t note)
{
    static const uint8_t L[27] = {0, 0, 1, 1, 6, 2, 3, 4, 5, 5, 5, 6, 6, 7, 0, 0, 0, 1, 1, 3, 3, 2, 7, 7, 7, 7, 7};
    return L[kit_hit_of(note)];
}

static const char *const N_LANE[NLANE] = {"KICK", "SNARE", "CLAP", "HAT", "OPEN", "TOM", "RIDE", "BELL"};
static const char *drum_lane_name(const track_t *t, uint32_t l) { (void)t; return N_LANE[l & (NLANE - 1u)]; }
/* in two letters, where there is less room */
static const char *drum_lane_ab2(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"KK", "SN", "CP", "HH", "OH", "TM", "RD", "BL"};
    (void)t;
    return N[l & (NLANE - 1u)];
}
static const char *drum_lane_abbr(const track_t *t, uint32_t l)
{
    static const char *const N[NLANE] = {"KICK", "SNRE", "CLAP", "HAT", "OPEN", "TOM", "RIDE", "BELL"};
    (void)t;
    return N[l & (NLANE - 1u)];
}

/* the lanes step s strikes: its hits, and its notes on their lanes (a NOTE step only) */
static uint32_t step_lanes(const step_t *s)
{
    uint32_t m = 0, i;
    if (s->time != ST_NOTE)
        return 0;
    for (i = 0; i < s->n && i < 4u; i++)
        m |= 1u << drum_lane(s->note[i]);
    return m | s->hit;
}

/* .. and which of them are accented */
static uint32_t step_accents(const step_t *s) { return s->flags & SF_ACCENT ? step_lanes(s) : s->acc & step_lanes(s); }

/* a step's notes that are a lane's note become that lane's hits (the same note, the same velocity: nothing
 * sounds different). Other notes (a low tom 41, a crash 49) stay notes, shown on their lane. A step accent
 * of a step left with hits only becomes the hits' accents. Pattern loads into a DRUM track, projects of
 * before the grid, the grid's edits */
static void step_to_grid(step_t *s)
{
    uint32_t i, k = 0;
    if (s->time != ST_NOTE)
        return;
    for (i = 0; i < s->n && i < 4u; i++) {
        uint32_t l = drum_lane(s->note[i]);
        if (s->note[i] == DRUM_LANE_NOTE[l])
            s->hit |= (uint8_t)(1u << l);
        else
            s->note[k++] = s->note[i];
    }
    for (i = k; i < 4u; i++)
        s->note[i] = 0;
    s->n = (uint8_t)k;
    if (!k && (s->flags & SF_ACCENT)) {
        s->acc |= s->hit;
        s->flags &= (uint8_t)~SF_ACCENT;
    }
}

/* ------------------------------------------------------- the six kits --- */
/* ESOTERIC BEATS: 27 hits a kit, one on every key (tools/gen_kits.py: the tables). A hit is up to HIT_LAYERS layers: a
 * recording (IMA ADPCM), a falling tone, noise, struck partials, or metal (six squares); each with its high- and low-pass
 * and its decay; mixed, driven (tanh), crushed, darkened. The state of a part's hits is in its engine memory. */
typedef struct {
    int32_t env;                 /* Q24 */
    int32_t z[2][2];             /* its two filters' states */
    int32_t s0, s1, pred, idx;   /* a recording: the two samples between, the decoder */
    uint32_t pos, frac, ph[6];
    int32_t f, e[5];             /* the tone's fall Q16; the partials' levels Q16 */
} hl_t;
typedef struct {
    hl_t l[HIT_LAYERS];
    uint16_t t, hit;             /* blocks since it began */
    int32_t z[2], hold, choke;   /* the last filter, the crush's held sample, the fade of a closed hat (Q15, 0 = none) */
    int32_t rnd;
    uint8_t hc, over;
} hv_t;
typedef struct { hv_t v[NVOICE]; } kit_mem_t;
ENG_MEM_FITS("DRUM", sizeof(kit_mem_t));

#define KIT_NOTE0 36u                                  /* the lowest key's note over MIDI: 36 .. 62 are the 27 hits */
/* key k (from the left) -> its hit: white keys 0 .. 15, black 16 .. 26 */
static const uint8_t KIT_KEY[KIT_HITS] = {0, 16, 1, 17, 2, 18, 3, 4, 19, 5, 20, 6, 7, 21, 8, 22, 9, 23, 10, 11, 24, 12, 25, 13, 14, 26, 15};
static uint32_t kit_hit_of(uint32_t note) { return KIT_KEY[(note + 135u - KIT_NOTE0) % KIT_HITS]; }
static uint32_t kit_of(const track_t *t) { return (uint32_t)clamp(t->p[P_E0], 0, (int32_t)KIT_N - 1); }
static const char *kit_name_of(const track_t *t, uint32_t hit) { return KIT_HIT_NAME[kit_of(t) * KIT_HITS + hit % KIT_HITS]; }
static int kit_is_hat(uint32_t h) { return h == 6u || h == 7u || h == 20u; }   /* HAT SHUT, HAT OPEN, FOOT HAT */

static inline int32_t kit_tanh(int32_t x)              /* Q15 in (1.0 = 32768), Q15 out */
{
    uint32_t a = (uint32_t)(x < 0 ? -x : x), i = a >> 9;
    int32_t y;
    if (i >= 256u)
        y = KIT_TANH[256];
    else
        y = KIT_TANH[i] + (((KIT_TANH[i + 1u] - KIT_TANH[i]) * (int32_t)(a & 511u)) >> 9);
    return x < 0 ? -y : y;
}
/* a second-order Butterworth, Q28 coefficients, its state in the sample's scale << 6 */
static inline int32_t kit_biq(const int32_t *c, int32_t hp, int32_t x, int32_t *z)
{
    int64_t b = (int64_t)c[0] * (x << 6);
    int32_t y = z[0] + (int32_t)(b >> 28);
    z[0] = z[1] + (int32_t)(((hp ? -2 * b : 2 * b) - (int64_t)c[1] * y) >> 28);
    z[1] = (int32_t)((b - (int64_t)c[2] * y) >> 28);
    return y >> 6;
}
static inline void kit_next(const uint8_t *d, hl_t *q)
{
    uint32_t b = d[q->pos >> 1], code = q->pos & 1u ? b >> 4 : b & 15u;
    int32_t st = IMA_STEP[q->idx], vd = st >> 3;
    if (code & 4u) vd += st;
    if (code & 2u) vd += st >> 1;
    if (code & 1u) vd += st >> 2;
    q->pred = clamp(q->pred + (code & 8u ? -vd : vd), -32768, 32767);
    q->idx = clamp(q->idx + IMA_IDX[code & 7u], 0, 88);
    q->pos++;
    q->s0 = q->s1;
    q->s1 = q->pred;
}

static voice_t *drum_reuse(track_t *t, uint32_t note) { (void)t; (void)note; return 0; }
static uint8_t pump_hit;                               /* the tracks a kick struck on since the last block (pump.c) */
static void drum_note_on(track_t *t, voice_t *v)
{
    kit_mem_t *m = (kit_mem_t *)ENG_MEM(t - trk);
    uint32_t vi = (uint32_t)(v - t->v), h = kit_hit_of(v->note), i;
    hv_t *q = &m->v[vi];
    uint32_t *w = (uint32_t *)q;
    if (kit_is_hat(h))                                  /* one hi-hat: a new hat shuts the one that rings */
        for (i = 0; i < NVOICE; i++)
            if (i != vi && t->v[i].active && !m->v[i].over && kit_is_hat(m->v[i].hit % KIT_HITS) && !m->v[i].choke)
                m->v[i].choke = 32767;
    for (i = 0; i < sizeof *q / 4u; i++)
        w[i] = 0;
    q->hit = (uint16_t)(kit_of(t) * KIT_HITS + h);
    if (h < 2u && t->p[P_MUTE] == 0)                    /* a kick (PUMP, pump.c) */
        pump_hit |= (uint8_t)(1u << (t - trk));
    q->rnd = 0x1234567 + (int32_t)(v->age * 7919u) + (int32_t)h;
    for (i = 0; i < HIT_LAYERS; i++)
        q->l[i].env = 1 << 24;
}

/* one layer, one block into b (Q15 of full scale; the sum of a hit's layers stays below 16.0) */
static void kit_layer(const hit_layer_t *y, hl_t *q, hv_t *h, uint32_t lt, int32_t *b, uint32_t n, int32_t tune, int32_t dscale)
{
    uint32_t i, k, inc[6], np = 0;
    int32_t e0 = q->env, e1, de, x, ck = 0, ckd = 0;
    int32_t x_[CTL];
    if (lt < y->att) {                                  /* the noise's swell in: a square curve */
        int32_t a0 = (int32_t)(lt * 4096u / y->att), a1 = (int32_t)((lt + 1u) * 4096u / y->att);
        e0 = a0 * a0;
        e1 = a1 * a1;
    } else {
        int32_t r = y->dec ? (int32_t)(65536u - y->dec) : 0;
        r = y->dec ? clamp((r * dscale) >> 8, 1, 65535) : dscale > 256 ? (dscale - 256) >> 1 : 0;
        e1 = q->env - (int32_t)(((int64_t)q->env * r) >> 16);
        q->env = e1;
    }
    de = (e1 - e0) / (int32_t)n;
    if (y->click && lt < 4u) {                          /* the stick: a burst of noise, gone in 2.8 ms */
        ck = (int32_t)(y->click * (int32_t)(4u - lt)) << 1;
        ckd = (int32_t)(y->click << 1) / (int32_t)n;
    }
    if (y->kind == HL_SMP) {
        const uint8_t *d = KIT_DATA + KIT_SMP[y->smp].off;
        uint32_t end = KIT_SMP[y->smp].n, st = (uint32_t)(((uint64_t)y->a * (uint32_t)tune) >> 16);
        if (!lt)
            kit_next(d, q), kit_next(d, q);
        for (i = 0; i < n; i++) {
            x_[i] = q->s0 + (((q->s1 - q->s0) * (int32_t)(q->frac >> 1)) >> 15);
            q->frac += st;
            while (q->frac >= 65536u) {
                q->frac -= 65536u;
                if (q->pos < end)
                    kit_next(d, q);
                else
                    q->s0 = q->s1, q->s1 = 0;
            }
        }
    } else if (y->kind == HL_SIN || y->kind == HL_SQR) {
        int32_t f0;
        uint32_t w0, w1;
        if (!lt)
            q->f = 65536;
        f0 = q->f;
        q->f = (int32_t)(((int64_t)q->f * y->tau) >> 16);
        w0 = y->b + (uint32_t)(((int64_t)((int32_t)(y->a - y->b)) * f0) >> 16);
        w1 = y->b + (uint32_t)(((int64_t)((int32_t)(y->a - y->b)) * q->f) >> 16);
        w0 = (uint32_t)(((uint64_t)w0 * (uint32_t)tune) >> 16);
        w1 = (uint32_t)(((uint64_t)w1 * (uint32_t)tune) >> 16);
        for (i = 0; i < n; i++) {
            q->ph[0] += w0 + (uint32_t)((int32_t)(w1 - w0) / (int32_t)n * (int32_t)i);
            x_[i] = y->kind == HL_SIN ? sine_i(q->ph[0]) : q->ph[0] >> 31 ? -32767 : 32767;
        }
    } else if (y->kind == HL_NOI) {
        for (i = 0; i < n; i++)
            x_[i] = (int32_t)noise32(&h->rnd) >> 16;
    } else {
        np = y->kind == HL_MOD ? y->b : 6u;
        for (i = 0; i < n; i++)
            x_[i] = 0;
        for (k = 0; k < np; k++) {
            static const uint16_t RT[6] = {256, 343, 376, 458, 561, 673};
            inc[k] = (uint32_t)(((uint64_t)(y->kind == HL_MOD ? KIT_PAR[y->a + k].inc : (y->a >> 8) * RT[k]) * (uint32_t)tune) >> 16);
            if (y->kind == HL_MOD) {                    /* a struck partial: its own decay (the layer's is the slowest) */
                int32_t a0, a1, r = clamp(((int32_t)(65536u - KIT_PAR[y->a + k].dec) * dscale) >> 8, 1, 65535);
                if (!lt) {
                    q->e[k] = (int32_t)(65536u * 20u / (20u + 7u * k));
                    q->ph[k] = k * 683565276u;          /* k radians */
                }
                a0 = q->e[k];
                a1 = a0 - (int32_t)(((int64_t)a0 * r) >> 16);
                q->e[k] = a1;
                for (i = 0; i < n; i++) {
                    q->ph[k] += inc[k];
                    x_[i] += (sine_i(q->ph[k]) * ((a0 + (a1 - a0) * (int32_t)i / (int32_t)n) >> 4)) >> 12;
                }
            } else
                for (i = 0; i < n; i++) {
                    q->ph[k] += inc[k];
                    x_[i] += q->ph[k] >> 31 ? -32767 : 32767;
                }
        }
        if (y->kind == HL_MOD)
            e0 = 1 << 24, de = 0;
    }
    for (i = 0; i < n; i++, e0 += de) {
        x = x_[i];
        if (y->kind == HL_NOI || y->kind == HL_MTL) {
            if (y->hp != 255u) x = kit_biq(KIT_FIL[y->hp], 1, x, q->z[0]);
            if (y->lp != 255u) x = kit_biq(KIT_FIL[y->lp], 0, x, q->z[1]);
            x = (x * (e0 >> 12)) >> 12;
        } else {                                        /* (a recording is shortened, then filtered, as it was made) */
            x = y->dec || dscale > 256 ? (int32_t)(((int64_t)x * e0) >> 24) : x;
            if (y->hp != 255u) x = kit_biq(KIT_FIL[y->hp], 1, x, q->z[0]);
            if (y->lp != 255u) x = kit_biq(KIT_FIL[y->lp], 0, x, q->z[1]);
        }
        if (ck > 0) {
            x += (((int32_t)noise32(&h->rnd) >> 16) * (ck >> 3)) >> 12;
            ck -= ckd;
        }
        b[i] += (int32_t)(((int64_t)x * y->gain) >> 12);
    }
}

static void drum_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    kit_mem_t *km = (kit_mem_t *)ENG_MEM(t - trk);
    hv_t *q = &km->v[v - t->v];
    const hit_t *h = &KIT_HIT[q->hit % (KIT_N * KIT_HITS)];
    int32_t b[CTL], tune = pow2_q16(clamp(t->p[P_E1] - 64, -48, 48) * 4), dscale, grit = t->p[P_E3], alive = 0, c0 = 32767, c1 = 32767;
    uint32_t i;
    int32_t lv = clamp(t->p[P_LN0 + drum_lane(v->note)], 0, 127) * 258 + 2;   /* the lane's volume (EDIT > LANES), Q15 */
    if (drum_mute[(uint32_t)(t - trk) % NPART] >> drum_lane(v->note) & 1u)
        lv = 0;
    dscale = clamp(64 - t->p[P_E2], -64, 64);
    dscale = pow2_q16(dscale * (dscale < 0 ? 8 : 12)) >> 8;   /* DECAY: 64 as made; up: six times as long, down: a sixteenth */
    if (q->over)
        return;
    for (i = 0; i < n; i++)
        b[i] = 0;
    for (i = 0; i < h->n; i++) {
        const hit_layer_t *y = &KIT_LAY[h->first + i];
        hl_t *l = &q->l[i];
        uint32_t lt = q->t - y->at;
        if (q->t < y->at) {
            alive = 1;
            continue;
        }
        if (y->len && lt >= y->len && (dscale >= 256 || !y->dec))
            continue;
        if (y->kind == HL_SMP ? l->pos >= KIT_SMP[y->smp].n && !l->s1 && !l->s0 && lt : lt > y->att && l->env < 6000)
            continue;
        kit_layer(y, l, q, lt, b, n, tune, dscale);
        alive = 1;
    }
    if (q->choke) {
        c0 = q->choke;
        c1 = q->choke = c0 - (c0 >> 3) - 1;
        if (c0 < 200)
            alive = c1 = 0;
    }
    for (i = 0; i < n; i++) {
        int32_t x = b[i];
        if (h->drv)
            x = kit_tanh((int32_t)(((int64_t)x * h->drv) >> 12));
        if (grit)
            x = kit_tanh(x + ((x * grit) >> 4));
        if (h->crush) {
            if (!q->hc) {
                q->hold = (x * 24 + 16384) >> 15;
                q->hold = (q->hold << 15) / 24;
                q->hc = h->crush;
            }
            q->hc--;
            x = q->hold;
        }
        if (h->lp != 255u)
            x = kit_biq(KIT_FIL[h->lp], 0, x, q->z);
        x = kit_tanh((int32_t)(((int64_t)x * h->out) >> 12));
        x = (x * (c0 + (c1 - c0) * (int32_t)i / (int32_t)n)) >> 15;
        x = (x * lv) >> 15;
        out[i] += voice_amp(x, m, i) << 1;
    }
    q->t++;
    if (!alive)
        q->over = 1;
}
/* a hit lasts as long as its layers */
static int32_t drum_amp(track_t *t, voice_t *v, int32_t adsr)
{
    kit_mem_t *m = (kit_mem_t *)ENG_MEM(t - trk);
    (void)adsr;
    if (m->v[v - t->v].over) {
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = 0;
        return 0;
    }
    v->active = 1;
    v->stage = 2;
    v->env = 1 << 24;
    return 32767;
}

/* every key its own hit; the octave buttons do not move them */
static int32_t drum_keys(const track_t *t, uint32_t k) { (void)t; return (int32_t)(KIT_NOTE0 + k % KIT_HITS); }

/* {KIT, TUNE, DECAY, GRIT} */
#define KITP(n, k, r) {n, {k, 64, 64, 0, 0, 0, 0, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, r), 0}
static const preset_t DRUM_PRESETS[] = {
    KITP("IRON CHAPEL", 0, 14), KITP("THE GRAVE", 1, 26), KITP("MIDNIGHT JAZZ", 2, 16), KITP("CASKET ROCK", 3, 18),
    KITP("THE SIEGE", 4, 26), KITP("CATHEDRAL", 5, 48),
};

static const engine_t ENG_DRUM = {
    .name = "KITS",
    .page_title = {"KIT", "-"},
    .edit = {
        {"KIT", F_ENUM, 0, KIT_N - 1, 0, N_KIT, 0},
        {"TUNE", F_PCT, 0, 127, 64, 0, 0},
        {"DECAY", F_PCT, 0, 127, 64, 0, 0},
        {"GRIT", F_PCT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
    },
    .presets = DRUM_PRESETS,
    .npresets = NELEM(DRUM_PRESETS),
    .note_on = drum_note_on,
    .render = drum_render,
    .amp = drum_amp,
    .knob = {P_E1, P_E2, P_E3, P_REV},
    .poly = NVOICE,
    .oneshot = 1,
    .keys = drum_keys,
    .mem = sizeof(kit_mem_t),
};
