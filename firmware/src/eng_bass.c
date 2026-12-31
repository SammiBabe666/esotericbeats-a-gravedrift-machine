/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* BASS (ESOTERIC BEATS): ten basses. Eight are recordings of real instruments (assets/kits/bass, tools/gen_kits.py: BASS_SMP, IMA
 * ADPCM at 11,025 Hz, the bowed and blown ones with a loop), two are made here: GRAVE SUB, a round low tone, and WRAITH,
 * three saws sliding apart through a filter that opens and shuts. The keys play two octaves down: a bass lies under them. */
#define BASS_N 10u
#define BS_SUB 8u
#define BS_WRAITH 9u
static const char *const N_BASS[] = {"LONG BOW", "UPRIGHT", "SHIVER", "PIANO", "THORN", "BRASS", "THROAT", "KETTLE", "SUB", "WRAITH"};
#define BASS_DOWN 24                                    /* semitones: note 57 sounds 55 Hz */

/* a voice: ph[0] position / phase, ph[1] fraction / phase, ph[2] phase; s[0] predictor, s[1] index, s[2] s[3] the samples
 * between, s[4] ended, s[5] s[6] the filter, s[7] the blocks since the start */
static void bass_next(const bass_smp_t *z, voice_t *v)
{
    uint32_t pos = v->ph[0], b = KIT_DATA[z->off + (pos >> 1)], c = pos & 1u ? b >> 4 : b & 15u;
    int32_t st = IMA_STEP[clamp(v->s[1], 0, 88)], vd = st >> 3;
    if (c & 4u) vd += st;
    if (c & 2u) vd += st >> 1;
    if (c & 1u) vd += st >> 2;
    v->s[0] = clamp(v->s[0] + (c & 8u ? -vd : vd), -32768, 32767);
    v->s[1] = clamp(v->s[1] + IMA_IDX[c & 7u], 0, 88);
    v->s[2] = v->s[3];
    v->s[3] = v->s[0];
    if (++pos > z->le && z->le) {
        pos = z->ls;
        v->s[0] = z->pred;
        v->s[1] = z->idx;
    }
    v->ph[0] = pos;
}

static void bass_note_on(track_t *t, voice_t *v)
{
    uint32_t i;
    (void)t;
    v->ph[0] = v->ph[1] = v->ph[2] = 0;
    for (i = 0; i < 8u; i++)
        v->s[i] = 0;
}

static void bass_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    const int16_t *p = t->p;
    uint32_t k = (uint32_t)clamp(p[P_E0], 0, (int32_t)BASS_N - 1), i;
    int32_t d16 = m->pitch16 + (p[P_E1] - BASS_DOWN) * 16, grit = p[P_E3], x;
    int32_t cut = clamp((p[P_E2] << 8) + m->cutoff, 0, 127 << 8);
    tsvf_t c;
    if (k < BS_SUB) {
        const bass_smp_t *z = &BASS_SMP[k];
        uint32_t st = (uint32_t)(((uint64_t)pow2_q16(clamp(d16 - z->root16, -960, 576)) * (11025u * 65536u / FS)) >> 16), frac = v->ph[1];
        tsvf_coef(&c, cut, 0);
        if (!v->s[7])
            bass_next(z, v), bass_next(z, v);
        for (i = 0; i < n; i++) {
            x = v->s[2] + (((v->s[3] - v->s[2]) * (int32_t)(frac >> 1)) >> 15);
            frac += st;
            while (frac >= 65536u) {
                frac -= 65536u;
                if (v->ph[0] < z->n)
                    bass_next(z, v);
                else
                    v->s[2] = v->s[3], v->s[3] = 0, v->s[4]++;
            }
            if (grit)
                x = softclip(x + ((x * grit) >> 4));
            if (cut < 126 << 8)
                x = tsvf_lp(&c, x, &v->s[5], &v->s[6]);
            out[i] += voice_amp(x, m, i) << 1;
        }
        v->ph[1] = frac;
        if (v->s[4] > 2)
            v->active = v->gate = 0;
    } else {
        uint32_t inc = pitch_inc((uint32_t)clamp(d16, 0, 2047));
        inc += (uint32_t)((int32_t)(inc >> 12) * m->fine);
        if (k == BS_SUB) {
            for (i = 0; i < n; i++) {
                x = sine_i(v->ph[0] += inc);
                x = softclip(x + (x >> 2) + ((x * grit) >> 4));
                out[i] += (voice_amp(x, m, i) * 7) >> 3;
            }
        } else {
            /* the filter's breath: 2.9 times a second, 220 Hz .. 2.5 kHz */
            int32_t w = 32767 - sine_i((uint32_t)v->s[7] * 9037982u + 0x40000000u);   /* 0 .. 65534 */
            uint32_t i1 = inc - inc / 66u, i2 = inc + inc / 66u, i3 = inc * 2u + inc / 128u;
            w >>= 1;
            w = mulq15(w, w);
            tsvf_coef(&c, clamp((44 << 8) + mulq15(w, 46 << 8) + ((p[P_E2] - 127) << 7) + m->cutoff, 0, 127 << 8), 74);
            for (i = 0; i < n; i++) {
                x = (osc_saw(v->ph[0], i1) >> 1) + (osc_saw(v->ph[1], i2) >> 1) + (osc_saw(v->ph[2], i3) * 5 >> 4);
                v->ph[0] += i1;
                v->ph[1] += i2;
                v->ph[2] += i3;
                x = tsvf_lp(&c, x, &v->s[5], &v->s[6]);
                x = softclip(x + (x >> 1) + ((x * grit) >> 5));
                out[i] += voice_amp(x, m, i);
            }
        }
    }
    v->s[7]++;
}

/* the keys: the lowest one is the bass's lowest F, a semitone a key, or the scale's (SCL: seq.c kb_map) */

#define BSP(n, k, r) {n, {k, 0, 127, 0, 0, 0, 0, 0}, {0, 127, 127, r}, 0, 1, FX(0, 0, 0, 0), 0}
#define BSR(n, k, r, v) {n, {k, 0, 127, 0, 0, 0, 0, 0}, {0, 127, 127, r}, 0, 1, FX(0, 0, 0, v), 0}
static const preset_t BASS_PRESETS[] = {
    BSR("THE LONG BOW", 0, 40, 14), BSP("SMOKE UPRIGHT", 1, 52), BSR("SHIVER", 2, 42, 14), BSR("DEAD PIANO", 3, 60, 12),
    BSR("THORN", 4, 54, 12), BSP("GRAVE BRASS", 5, 26), BSP("EARTH THROAT", 6, 42), BSR("KETTLE", 7, 62, 14),
    BSP("GRAVE SUB", 8, 28), BSP("WRAITH", 9, 28),
};
static const engine_t ENG_BASS = {
    .name = "BASS",
    .page_title = {"BASS", "-"},
    .edit = {
        {"BASS", F_ENUM, 0, BASS_N - 1, 0, N_BASS, 0},
        {"TUNE", F_SEMI, -24, 24, 0, 0, 0},
        {"TONE", F_PCT, 0, 127, 127, 0, 0},
        {"GRIT", F_PCT, 0, 127, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
        {"-", F_INT, 0, 0, 0, 0, 0},
    },
    .presets = BASS_PRESETS,
    .npresets = NELEM(BASS_PRESETS),
    .note_on = bass_note_on,
    .render = bass_render,
    .knob = {P_E1, P_E2, P_E3, P_REL},
    .sampled = 1,
};
