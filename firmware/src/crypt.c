/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* ESOTERIC BEATS: the Crypt, under GRAVEDRIFT's cathedral (cath.c). Cut stone, a vault, sealed slabs, upside-down crosses. Light
 * only comes from behind the stone, and red is what is alive now. All drawn, no pictures, in the palette's own colours:
 * cr_m(p) the stone, p % from the dark to THEME; cr_r(p) the red. */
static uint16_t cr_m(int32_t p) { return ux_mix(T_BG, T_THEME, ux.light && p > 16 ? clamp(p * 3 / 2 + 8, 0, 100) : p); }   /* (on parchment the lines are inked harder) */
static uint16_t cr_r(int32_t p) { return ux_mix(T_BG, T_ACCENT, p); }

/* the cross, upside down: h tall, its arms low */
static void cr_cross(int32_t x, int32_t y, int32_t h, int32_t w, uint16_t c)
{
    int32_t a = h * 3 / 10;
    cv_rect(x, y, w, h, c);
    cv_rect(x - a, y + h * 7 / 10, 2 * a + w, w, c);
}
/* courses of cut stone */
static void cr_wall(int32_t y0, int32_t y1)
{
    int32_t x, y, k = 0;
    cv_rect(0, y0, 240, y1 - y0, T_BG);
    for (y = y0 + 4; y < y1; y += 11, k++) {
        cv_rect(0, y, 240, 1, cr_m(8));
        for (x = (k & 1) * 13 + 6; x < 240; x += 26)
            cv_rect(x, y, 1, y + 11 > y1 ? y1 - y : 11, cr_m(8));
    }
}
/* the vault over it: two arches on three columns, red when the kick strikes (glow 0..100) */
static void cr_vault(int32_t y0, int32_t y1, int32_t glow)
{
    /* the arch's drop at each 1/16 of its half width from the middle: 25 (d ^ 2.3) */
    static const uint8_t DROP[17] = {0, 0, 0, 1, 1, 2, 3, 4, 5, 7, 8, 11, 13, 16, 18, 22, 25};
    int32_t c, i, k;
    uint16_t hi = ux_mix(cr_m(58), T_ACCENT, glow), lo = ux_mix(cr_m(26), T_ACCENT, glow);
    for (c = 0; c < 2; c++)
        for (i = 0; i < 120; i++) {
            int32_t d = i < 60 ? 59 - i : i - 60, q = d * 16 / 60, f = d * 16 % 60, t = y0 + 1 + DROP[q] + (DROP[q + 1] - DROP[q]) * f / 60;
            cv_rect(c * 120 + i, y0, 1, t - y0, cr_m(4));
            cv_rect(c * 120 + i, t, 1, 2, hi);
            cv_rect(c * 120 + i, t + 4, 1, 1, lo);
        }
    for (k = 0; k < 3; k++) {
        int32_t x = k * 120;
        cv_rect(x - 4, y0 + 26, 8, 3, cr_m(48));
        cv_rect(x - 2, y0 + 30, 4, y1 - y0 - 30, cr_m(12));
        cv_rect(x - 2, y0 + 30, 1, y1 - y0 - 30, cr_m(36));
        cv_rect(x + 1, y0 + 30, 1, y1 - y0 - 30, cr_m(20));
    }
}
/* a sealed slab. n 0..3 how much is on it; on: it is alive, the light round it; ago: steps since it was (an ember); mark:
 * its cross and its cut lines */
static void cr_slab(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t n, int on, uint32_t ago, int mark)
{
    static const uint8_t LV[4] = {18, 46, 64, 88}, EM[5] = {0, 46, 28, 15, 7}, GL[5] = {9, 20, 38, 66, 100};
    int32_t k, s = x * 7 + y * 13;
    uint16_t c = on ? T_ACCENT : cr_m(LV[n]), d = on ? T_ACCENT : cr_m(LV[n] / 2);
    if (on)
        for (k = 5; k > 0; k--)
            cv_rect(x - k, y - k, w + 2 * k, h + 2 * k, cr_r(GL[5 - k]));
    else if (ago > 0u && ago < 5u)
        cv_rect(x - 1, y - 1, w + 2, h + 2, cr_r(EM[ago]));
    cv_rect(x, y, w, h, cr_m(on ? 3 : n ? 10 : 4));
    cv_rect(x, y, w, 1, c);
    cv_rect(x, y, 1, h, c);
    cv_rect(x + w - 1, y, 1, h, d);
    cv_rect(x, y + h - 1, w, 1, d);
    for (k = 0; k < w * h / 80; k++) {                  /* the grain */
        s = (s * 1103 + 12345) & 0xFFFF;
        cv_rect(x + 2 + s % (w - 4), y + 2 + (s >> 6) % (h - 4), 1, 1, cr_m(n ? 18 : 9));
    }
    if (!n && !on)
        cv_line(x + w * 7 / 10, y + 2, x + w * 4 / 10, y + h * 4 / 10, cr_m(13));
    if (mark && n) {
        cr_cross(x + w / 2, y + 5, h * 46 / 100, 1, c);
        for (k = 0; k < (int32_t)n; k++)
            cv_rect(x + w / 2 - 6, y + h - 5 - k * 4, 13 - k * 3, 1, c);
    }
}
/* the rose window from upstairs, small: 8 panes, steps s0 .. s0 + 7 of the page */
static uint32_t cr_count(const track_t *t, uint32_t s)   /* 0..3: how much track t's step s holds */
{
    const step_t *st = &seq_steps(t)[s % NSTEP];
    uint32_t n = 0, h;
    if (s >= NSTEP || s >= (uint32_t)t->p[P_SLEN] || st->time != ST_NOTE)
        return 0;
    for (h = 0; h < NLANE && drum_track(t); h++)        /* (what BURY hides is not there) */
        n += (st->hit >> h & 1u) && !bury_note(t, DRUM_LANE_NOTE[h], s);
    for (h = 0; h < st->n && h < 4u; h++)
        n += !bury_note(t, st->note[h], s);
    return n > 3u ? 3u : n;
}
static uint32_t cr_all(uint32_t s)                      /* .. all four tracks: the whole beat */
{
    uint32_t i, n = 0;
    for (i = 0; i < NTRK; i++)
        n += cr_count(&trk[i], s);
    return n > 3u ? 3u : n;
}
static void cr_rose(int32_t cx, int32_t cy, uint32_t s0, int32_t now)
{
    static const int8_t P[8][2] = {{0, -9}, {6, -6}, {9, 0}, {6, 6}, {0, 9}, {-6, 6}, {-9, 0}, {-6, -6}};
    uint32_t i;
    uint16_t f = T_BG;
    ca_ring(cx, cy, 12, cr_m(48), &f);
    for (i = 0; i < 8u; i++) {
        uint32_t n = cr_all(s0 + i);
        f = (int32_t)(s0 + i) == now ? T_ACCENT : n ? (i & 1u ? cr_r(52) : cr_m(54)) : cr_m(15);
        ca_ring(cx + P[i][0], cy + P[i][1], 2, f, &f);
    }
    f = cr_r(60);
    ca_ring(cx, cy, 1, f, &f);
}
/* the cross under each vault, iron, struck red by the kick */
static void cr_iron(int32_t cx, int32_t y, int hit)
{
    uint16_t c = hit ? T_ACCENT : cr_m(62);
    cv_rect(cx, y, 1, 7, cr_m(34));                     /* its chain */
    cr_cross(cx - 1, y + 7, 17, 3, c);
}
/* the pages of four knobs: under each card its tomb, the red risen in it as far as the knob is turned */
static void cr_tombs(void)
{
    const page_t *pg = cur_page();
    uint32_t i;
    cr_wall(0, 124);
    for (i = 0; i < 4u; i++) {
        int16_t *vp;
        const param_desc_t *d = page_desc(pg, i, &vp);
        int32_t x = CARD_X(i) + 5, w = CARD_W - 10, h = 112, y = 7, k, lit, zero;
        if (!d || !vp)
            continue;
        lit = d->max > d->min ? (*vp - d->min) * (h - 2) / (d->max - d->min) : 0;
        zero = d->min < 0 ? -d->min * (h - 2) / (d->max - d->min) : 0;
        cv_rect(x, y, w, h, cr_m(6));
        for (k = zero < lit ? zero : lit; k < (zero < lit ? lit : zero); k++)
            cv_rect(x + 1, y + h - 2 - k, w - 2, 1, cr_r(16 + k * 40 / h));
        cv_rect(x + 1, y + h - 1 - lit, w - 2, 2, T_ACCENT);
        cv_rect(x, y, w, 1, cr_m(60));                  /* cut from the top left, as every slab */
        cv_rect(x, y, 1, h, cr_m(60));
        cv_rect(x + w - 1, y, 1, h, cr_m(26));
        cv_rect(x, y + h - 1, w, 1, cr_m(26));
        cr_cross(x + w / 2 - 1, y + 16, 50, 2, cr_m(40));
    }
}
/* ENV: the light behind the wall, in the shape of the sound */
static void cr_env(const track_t *t)
{
    const page_t *pg = cur_page();
    int32_t a = 4 + t->p[pg->id[0]] * 56 / 127, dl = 6 + t->p[pg->id[1]] * 56 / 127, r = 6 + t->p[pg->id[3]] * 66 / 127;
    int32_t sus = t->p[pg->id[2]] * 1000 / 127, x, e = 32768, r0 = 226 - r, was = 0;
    cr_wall(0, 124);
    for (x = 0; x < 212; x++) {
        int32_t l, y, X = 14 + x;
        if (x == a || X == r0)
            e = 32768;
        if (x < a)
            l = 1000 * x / a;
        else if (X >= r0)
            e = e * (32768 - 150733 / r) >> 15, l = sus * e >> 15;
        else if (x < a + dl)
            e = e * (32768 - 150733 / dl) >> 15, l = sus + ((1000 - sus) * e >> 15);
        else
            l = sus;
        y = 112 - l * 98 / 1000;
        if (112 - y > 0) {
            int32_t k;
            for (k = y; k < 112; k += 8)
                cv_rect(X, k, 1, k + 8 > 112 ? 112 - k : 8, cr_r(12 + (112 - k) * 30 / 100));
        }
        if (!x)
            was = y;
        cv_rect(X, was < y ? was : y, 1, (was < y ? y - was : was - y) + 2, T_ACCENT);
        was = y;
    }
    cv_rect(8, 114, 224, 2, cr_m(48));
}
/* PUMP: four kicks, and what lies over them pressed down by each */
static void cr_pump(void)
{
    int32_t x, d = song.g[G_PUMP], len = 8 + song.g[G_PLEN] * 46 / 100, was = 24;
    cr_wall(0, 124);
    for (x = 0; x < 216; x++) {
        int32_t p = x % 54, e = p < len ? 32767 - p * 32767 / len : 0, y = 24 + mulq15(mulq15(e, e), d * 78 / 127), k;
        for (k = y; k < 112; k += 8)
            cv_rect(12 + x, k, 1, k + 8 > 112 ? 112 - k : 8, cr_r(12 + (112 - k) * 30 / 100));
        cv_rect(12 + x, was < y ? was : y, 1, (was < y ? y - was : was - y) + 2, T_ACCENT);
        was = y;
        if (!p) {                                       /* the kick: a nail from above */
            cv_rect(12 + x, 4, 3, 13, cr_m(78));
            cv_rect(9 + x, 4, 9, 2, cr_m(78));
        }
    }
    cv_rect(8, 114, 224, 2, cr_m(48));
}
/* WOBBLE: a branch of thorns that bends as the wave does */
static void cr_vine(const track_t *t)
{
    int32_t x, py = 62, uni = t->p[P_LPOL] != 0, amp;
    uint32_t ph = (uint32_t)t->p[P_LPHASE] << 25;
    cr_wall(0, 124);
    amp = clamp((t->p[P_LD_FLT] < 0 ? -t->p[P_LD_FLT] : t->p[P_LD_FLT]) + (t->p[P_LD_AMP] < 0 ? -t->p[P_LD_AMP] : t->p[P_LD_AMP]), 0, 64) * 40 / 64 + 4;   /* (still when it does nothing) */
    cv_rect(8, uni ? 106 : 62, 224, 1, cr_m(30));
    for (x = 0; x < 216; x++) {
        int32_t w = lfo_wave((track_t *)t, ph + (uint32_t)x * (0xFFFFFFFFu / 108u)), y;
        if (t->p[P_LWAVE] == 4)
            w = (int32_t)((x / 20 * 2654435761u) >> 16) - 32768;
        y = uni ? 106 - (w + 32768) * amp / 32768 : 62 - w * amp / 32768;
        if (!x)
            py = y;
        cv_rect(12 + x, (py < y ? py : y) - 1, 1, (py < y ? y - py : py - y) + 3, cr_m(78));
        if (x % 12 == 6) {
            int32_t s = x / 12 & 1 ? 1 : -1;
            cv_line_t(12 + x, y, 12 + x + 5, y + s * 10, T_ACCENT, 2);
        }
        py = y;
    }
}
/* HOME: the Wall. The 16 steps of the page that plays, the four tracks together; every fourth slab stands at a column */
static int cr_kick(void)
{
    uint32_t i;
    for (i = 0; song.playing && i < NTRK; i++)
        if (drum_track(&trk[i])) {
            const step_t *s = &seq_steps(&trk[i])[trk[i].seq_idx % NSTEP];
            if (s->time == ST_NOTE && ((s->hit & 1u) || (s->n && (kit_hit_of(s->note[0]) < 2u))))
                return 1;
        }
    return 0;
}
static uint32_t cr_sig(void)
{
    uint32_t i, h = 0;
    for (i = 0; i < NTRK; i++)
        h = h * 31u + steps_hash(&trk[i]);
    return h + (song.playing ? TSEL->seq_idx + 1u : 0u) * 2654435761u;
}
static void cr_home(void)
{
    uint32_t pg = ca_page0(TSEL), i, pass, len = (uint32_t)TSEL->p[P_SLEN];
    int32_t now = song.playing ? (int32_t)TSEL->seq_idx : -1;
    cr_wall(0, 124);
    cr_vault(0, 124, cr_kick() ? 46 : 0);
    cr_iron(60, 3, cr_kick());
    cr_iron(180, 3, cr_kick());
    for (pass = 0; pass < 2u; pass++)                   /* the one that plays last: its light lies over the others */
        for (i = 0; i < 16u; i++) {
            uint32_t s = pg + i;
            int on = (int32_t)s == now;
            if ((uint32_t)on == pass)
                cr_slab(7 + (int32_t)(i % 4u) * 28 + (i % 8u > 3u ? 120 : 0), i < 8u ? 32 : 79, 22, 41, cr_all(s), on,
                        now < 0 ? 99u : (len + (uint32_t)now - s) % len, 1);
        }
}
/* SEQ > STEP: a niche, 9 x 13, lit or dark */
static void cr_niche(int32_t x, int32_t y, uint16_t rim, const uint16_t *fill)
{
    int32_t i, b, t, p = 12;
    for (i = 0; i < 9; i++) {
        t = ca_edge(i, 9, 6, p, &b);
        if (fill)
            cv_rect(x + i, y + t, 1, 13 - t, *fill);
        else
            cv_rect(x + i, y + (t < p ? t : p), 1, b - (t < p ? t : p) + 1, rim);
        p = t;
    }
    if (!fill) {
        cv_rect(x, y + 6, 1, 7, rim);
        cv_rect(x + 8, y + 6, 1, 7, rim);
        cv_rect(x, y + 12, 9, 1, rim);
    }
}
/* the crown of thorns: a ring R with 16 thorns, the first `lit` of them red */
static void cr_thorns(int32_t cx, int32_t cy, int32_t R, uint32_t lit)
{
    uint32_t a, n = (uint32_t)R * 7u;
    for (a = 0; a < n; a++) {                           /* two stems, winding */
        uint32_t ph = (uint32_t)(((uint64_t)a << 32) / n);
        int32_t s = sine_i(ph), c = sine_i(ph + 0x40000000u), w = sine_i(ph * 8u) / 16384;
        cv_rect(cx + s * (R + w) / 32767, cy - c * (R + w) / 32767, 1, 1, cr_m(66));
        cv_rect(cx + s * (R - w) / 32767, cy - c * (R - w) / 32767, 1, 1, cr_m(36));
    }
    for (a = 0; a < 16u; a++) {
        uint32_t ph = a << 28;
        int32_t s = sine_i(ph), c = -sine_i(ph + 0x40000000u), L = R + (a & 1u ? 9 : 14);
        uint16_t k = a < lit ? T_ACCENT : cr_m(66);
        cv_line(cx + (s * R - c * 2 * -1) / 32767, cy + (c * R - s * 2) / 32767, cx + s * L / 32767, cy + c * L / 32767, k);
        cv_line(cx + (s * R - c * 2) / 32767, cy + (c * R + s * 2) / 32767, cx + s * L / 32767, cy + c * L / 32767, k);
    }
}
/* a tall pointed doorway, three lines deep */
static void cr_door(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t lines, int32_t top)
{
    uint32_t k;
    for (k = 0; k < lines; k++, x -= 6, y -= 4, w += 12, h += 4) {
        int32_t i, b, t, p = w * 5 / 6, hh = w * 5 / 6;
        for (i = 0; i < w; i++) {
            t = ca_edge(i, w, hh, p, &b);
            cv_rect(x + i, y + (t < p ? t : p), 1, b - (t < p ? t : p) + 1, cr_m(top - (int32_t)k * top / 3));
            p = t;
        }
        cv_rect(x, y + hh, 1, h - hh, cr_m(top - (int32_t)k * top / 3));
        cv_rect(x + w - 1, y + hh, 1, h - hh, cr_m(top - (int32_t)k * top / 3));
    }
}
/* EDIT > KIT: the 27 keys as stones; the hit played last lights from behind, its name over them */
static void cr_kit(const track_t *t)
{
    uint32_t h = t->m_key ? kit_hit_of(t->m_key) : 99u, k, p, pass;
    const char *s = h < KIT_HITS ? kit_name_of(t, h) : kit_name_of(t, 2u);
    cr_wall(0, 124);
    cv_rect(20, 4, 200, 26, T_BG);
    cv_frame(20, 4, 200, 26, cr_m(44));
    cv_text_in(20, 9, 200, &AF_M, s, h < KIT_HITS ? T_TEXT : T_DIM, T_BG);
    for (pass = 0; pass < 2u; pass++)                   /* the white keys, then the black ones over them */
        for (k = 0; k < KIT_HITS; k++) {
            int on = KIT_KEY[k] == h, x;
            p = key_place(k);
            if ((uint32_t)key_black(k) != pass)
                continue;
            if (!pass) {
                x = 9 + (int32_t)p * 14;
                if (on)
                    cv_rect(x - 2, 36, 16, 88, cr_r(70));
                cv_rect(x, 38, 12, 86, cr_m(on ? 4 : 14));
                cv_rect(x, 38, 1, 86, on ? T_ACCENT : cr_m(48));
                if (on)
                    cr_cross(x + 6, 92, 20, 1, T_ACCENT);
            } else {
                static const uint8_t AT[11] = {1, 2, 3, 5, 6, 8, 9, 10, 12, 13, 15};
                x = 4 + AT[p % 11u] * 14;
                cv_rect(x - 1, 37, 11, 48, on ? T_ACCENT : T_BG);
                cv_rect(x, 38, 9, 46, ux.light ? cr_m(88) : T_BG);
                cv_frame(x, 38, 9, 46, on ? T_ACCENT : cr_m(40));
            }
        }
}
/* HOME > RITES: seven sealed doors; the open one lets the red out. Under them its rite, and what came of it */
static void cr_seal(int32_t x, uint32_t r)
{
    int32_t i, b, t, w = 24, h = 50, y = 2, p, hh = 20;
    int on = r == rt.sel;
    char n[2] = {(char)('1' + r), 0};
    for (i = 0, p = hh; i < w; i++) {
        t = ca_edge(i, w, hh, p, &b);
        if (on) {                                       /* the light behind it, brightest low in the middle */
            int32_t k, m = i < w / 2 ? i : w - 1 - i;
            for (k = t; k < h; k += 5)
                cv_rect(x + i, y + k, 1, k + 5 > h ? h - k : 5, cr_r(clamp(10 + m * 3 + k * 2 / 3, 0, 72)));
        } else {
            cv_rect(x + i, y + t, 1, h - t, cr_m(i % 6 == 5 ? 4 : 11));   /* planks */
        }
        cv_rect(x + i, y + (t < p ? t : p), 1, b - (t < p ? t : p) + 1, on ? T_ACCENT : cr_m(52));
        p = t;
    }
    cv_rect(x, y + hh, 1, h - hh, on ? T_ACCENT : cr_m(52));
    cv_rect(x + w - 1, y + hh, 1, h - hh, on ? T_ACCENT : cr_m(30));
    if (!on) {                                          /* two iron bands */
        cv_rect(x + 1, y + 21, w - 2, 1, cr_m(30));
        cv_rect(x + 1, y + 42, w - 2, 1, cr_m(30));
    }
    cr_cross(x + w / 2, y + 11, 24, on ? 2 : 1, on ? T_BG : cr_m(62));
    cv_rect(x - 3, y + h, w + 6, 2, cr_m(on ? 60 : 30));
    cv_text_in(x, y + h + 4, w, &AF_S, n, on ? T_ACCENT : T_MID, T_BG);
}
static void graph_rites(void)
{
    uint32_t r = rt.sel, i, w = rt_what(), at = w < 2u ? rt_shelved(w) : SHELF;
    const char *s = rt.say[0] ? rt.say : r == RT_SUMMON ? MOODS[rt.opt[r]].name : r == RT_FAMILIAR ? RT_HOW[rt.opt[r]] :
                    r == RT_DIG && rt_drums() ? kit_name_of(rt_drums(), rt.opt[r]) : "";
    cv_rect(0, 0, 240, 124, T_BG);
    cr_wall(0, 54);
    for (i = 0; i < RT_N; i++)
        cr_seal(8 + (int32_t)i * 33, i);
    cv_text_in(0, 71, 240, &AF_M, RT_NAME[r], T_TEXT, T_BG);
    if (r == RT_DIG) {                                  /* the sixteen graves */
        for (i = 0; i < 16u; i++) {
            int on = (i + 16u - rt.shift) % 16u * rt_hits() % 16u < rt_hits();
            cv_rect(26 + (int32_t)i * 12, 91, 8, 9, on ? T_ACCENT : cr_m(22));
        }
    } else {
        cv_text_in(0, 88, 240, &AF_S, RT_WHAT[r], T_MID, T_BG);
    }
    cv_text_in(0, w < 2u ? 102 : 106, 240, &AF_S, s, rt.say[0] ? T_ACCENT : T_THEME, T_BG);
    for (i = 0; i < SHELF && w < 2u; i++)               /* the shelf */
        cv_rect(26 + (int32_t)i * 24, 120, 20, 3, i == at ? T_ACCENT : rt_shelf(w, i)[0] ? cr_m(80) : cr_m(18));
}
