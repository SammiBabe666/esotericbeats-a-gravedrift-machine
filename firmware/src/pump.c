/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* ESOTERIC BEATS: PUMP, the LFO button on a kit. Every kick of any kit pushes the other tracks down, and they swell back: the
 * basses (WHO: BASS) or every track that did not strike it (ALL). G_PUMP how far (0: off, nothing is touched), G_PLEN how long
 * (0.06 .. 0.6 s). The kick itself is never pushed. (G_PUMP, G_PLEN, G_PWHO: the ids of the wind, its crackle and DREAM's mood) */
static struct {
    int32_t env, g, g0;                                 /* the push that is left; the gain now and a block before, Q15 */
    uint8_t by;                                         /* the tracks whose kick it was */
} pump = {0, 32767, 32767, 0};
static void pump_block(uint32_t n)                      /* once a block, before the tracks */
{
    int32_t d = song.g[G_PUMP], to = 32767;
    if (pump_hit) {
        pump.by = pump_hit;
        pump_hit = 0;
        pump.env = 32767;
    }
    pump.env -= (int32_t)n * 32767 / (2646 + song.g[G_PLEN] * 238);
    if (pump.env < 0)
        pump.env = 0;
    if (d > 0)
        to -= mulq15(mulq15(pump.env, pump.env), d * 254);
    pump.g0 = pump.g;
    pump.g += (to - pump.g) / (to < pump.g ? 3 : 6);
    if (to == 32767 && pump.g > 32700)
        pump.g = 32767;
}
static void pump_track(const track_t *t, int32_t *b, uint32_t n)
{
    int32_t g = pump.g0 >> 3, d = ((pump.g >> 3) - g);
    uint32_t i;
    if ((pump.g0 == 32767 && pump.g == 32767) || (t->engine == ENGI_DRUM && (!song.g[G_PWHO] || (pump.by >> (t - trk) & 1u))))
        return;
    for (i = 0; i < n; i++)
        b[i] = (int32_t)(((int64_t)b[i] * (g + d * (int32_t)(i + 1u) / (int32_t)n)) >> 12);
}
