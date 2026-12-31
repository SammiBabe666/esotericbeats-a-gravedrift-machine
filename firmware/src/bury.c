/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* BURY (the sixth Rite, rites.c), the sequencer's side: how deep the beat lies, 0 .. 100. A hit is heard while it is worth more
 * than that: the first kick outlives everything, the ticks and ghosts go first. No step is ever changed */
static struct {
    volatile uint8_t deep;
    volatile int8_t way;                                /* RISE -1, SINK +1: a third a loop, 0 it stays */
    uint8_t clk, fresh;                                 /* the track whose loops count; its first start does not */
} bury __attribute__((section(".pool")));
static int32_t bury_worth(uint32_t h, uint32_t i)       /* in 1/1000 */
{
    static const uint8_t W[KIT_HITS] = {88, 74, 80, 80, 20, 68, 44, 38, 32, 30, 30, 58, 48, 34, 62, 62, 50, 10, 30, 24, 20, 12, 20, 20, 20, 20, 20};
    if (!h && !(i % 32u))
        return 9000;
    return W[h % KIT_HITS] * 10 + (!(i % 8u) ? 100 : !(i % 4u) ? 60 : 0) + (int32_t)((h * 37u + i * 61u) % 17u) * 6;
}
static int bury_note(const track_t *t, uint32_t note, uint32_t i)   /* 1: under the ground */
{
    uint32_t d = bury.deep;
    if (!d)
        return 0;
    if (drum_track(t))
        return bury_worth(kit_hit_of(note), i) <= (int32_t)d * 109 / 10;
    return (i % 16u ? 500 + (int32_t)(i * 29u % 13u) * 20 : 820) <= (int32_t)d * 10;
}
static void bury_loop(const track_t *t)                 /* a step 1 plays (the audio ISR) */
{
    int32_t d;
    if (!bury.way || (uint32_t)(t - trk) != bury.clk)
        return;
    if (bury.fresh) {
        bury.fresh = 0;
        return;
    }
    d = clamp((int32_t)bury.deep + bury.way * 30, 0, 90);
    bury.deep = (uint8_t)d;
    if (d <= 0 || d >= 90)
        bury.way = 0;
}
