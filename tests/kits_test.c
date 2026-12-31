/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* Every hit of every kit through the firmware's own voices. kits_test OUT.raw: kit after kit, hit after hit, 3 s each, int16 mono
 * at 44.1 kHz. Checks: a sound on every key, each ends by itself and frees its voice, no two keys of a kit alike, a hat shuts a
 * hat, all twelve voices at once, every knob end. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define __attribute__(x)
#define memset felucca_memset
#define memcpy felucca_memcpy
#define memcmp felucca_memcmp
#include "felucca_tables.h"
#include "../firmware/src/libc.c"
#undef memset
#undef memcpy
#undef memcmp
static struct { volatile uint32_t notes, buttons; uint32_t frames, enc_dfr[7]; } fm1_in;
#include "../firmware/src/core.h"
#include "../firmware/src/engines.c"
#include "../firmware/src/params.c"
#include "../firmware/src/mod.c"
#include "../firmware/src/voice.c"
#include "../firmware/src/slicer.c"
#include "../firmware/src/fx.c"
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#include "../firmware/src/usb.c"
#include "../firmware/src/midi_uart.c"
#include "../firmware/src/song_chain.c"
#include "../firmware/src/seq.c"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static track_t *T = &trk[0];
static void kit(uint32_t k)
{
    uint32_t i;
    memset(trk, 0, sizeof trk);
    memset(eng_mem, 0, sizeof eng_mem);
    for (i = 0; i < P_E0; i++) T->p[i] = TP[i].def;
    for (i = 0; i < 8u; i++) T->p[P_E0 + i] = ENG_DRUM.edit[i].def;
    T->p[P_E0] = (int16_t)k;
    T->engine = T->eng_req = ENGI_DRUM;
    song.g[G_BPM] = GP[G_BPM].def;                      /* (the LFO is in time) */
    engine_block(T);
}
static uint32_t live(void) { uint32_t i, n = 0; for (i = 0; i < NVOICE; i++) n += T->v[i].active; return n; }
int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "wb") : 0;
    static int32_t b[CTL];
    static uint32_t sig[KIT_N * KIT_HITS];
    uint32_t k, h, j, i, B = 3u * FS / CTL;
    int32_t pk = 0;
    struct timespec t0, t1;
    for (k = 0; k < KIT_N; k++)
        for (h = 0; h < KIT_HITS; h++) {
            uint32_t key = 0, end = 0, s = 0;
            int64_t en = 0;
            while (KIT_KEY[key] != h) key++;
            kit(k);
            trk_note_on(T, (uint32_t)drum_keys(T, key), 127);
            for (j = 0; j < B; j++) {
                track_render(T, b, CTL);
                for (i = 0; i < CTL; i++) {
                    int32_t v = b[i] >> 1;
                    int16_t o = (int16_t)clamp(v, -32768, 32767);
                    en += (int64_t)v * v >> 8;
                    s = s * 31u + (uint32_t)v;
                    pk = v > pk ? v : -v > pk ? -v : pk;
                    if (f) fwrite(&o, 2, 1, f);
                }
                if (!live() && !end) end = j;
            }
            sig[k * KIT_HITS + h] = s;
            CHECK(en > 100000, "%s %s is silent", N_KIT[k], kit_name_of(T, h));
            CHECK(!live(), "%s %s never ends", N_KIT[k], kit_name_of(T, h));
            for (i = 0; i < h; i++) CHECK(sig[k * KIT_HITS + i] != s, "%s: two keys alike", N_KIT[k]);
        }
    kit(3);                                             /* OPEN then SHUT: the open one goes quiet in 30 ms */
    trk_note_on(T, 36 + 12, 127);
    for (j = 0; j < 60; j++) track_render(T, b, CTL);
    trk_note_on(T, 36 + 11, 127);
    for (j = 0; j < 80; j++) track_render(T, b, CTL);
    CHECK(live() == 1u, "a shut hat leaves %u voices", live());
    for (k = 0; k < 2u; k++)
    for (h = 0; h < 8u; h++) {                          /* EDIT > LANES: a lane at 0, or muted, is silent, and only that lane */
        uint32_t o;
        for (o = 0; o < 8u; o++) {
            int64_t en = 0;
            kit(1);
            if (k) drum_mute[0] = (uint8_t)(1u << h); else T->p[P_LN0 + h] = 0;
            trk_note_on(T, DRUM_LANE_NOTE[o], 127);
            for (j = 0; j < 200u; j++) { track_render(T, b, CTL); for (i = 0; i < CTL; i++) en += labs(b[i]); }
            CHECK(o == h ? en < 40000 : en > 40000, "lane %u at 0: lane %u sounds %lld", h, o, (long long)en);
        }
    }
    drum_mute[0] = 0;
    for (k = 0; k < KIT_N; k++)                         /* knob ends */
        for (h = 0; h < 8u; h++) {
            kit(k);
            T->p[P_E1] = h & 1u ? 127 : 0; T->p[P_E2] = h & 2u ? 127 : 0; T->p[P_E3] = h & 4u ? 127 : 0;
            for (i = 0; i < 12u; i++) trk_note_on(T, 36 + i * 2, 127);
            for (j = 0; j < 20u * FS / CTL; j++) track_render(T, b, CTL);
            CHECK(!live(), "%s: %u voices ring for ever at knob end %u", N_KIT[k], live(), h);
        }
    kit(5);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (j = 0; j < 4000u; j++) {
        if (j % 80u == 0u) for (i = 0; i < 12u; i++) trk_note_on(T, 36 + (i * 2 + j / 80u) % 27u, 127);
        track_render(T, b, CTL);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    for (k = 0; k < ENG_BASS.npresets; k++) {           /* the basses: every one held 1.5 s then let go, low and high */
        static const uint8_t AT[2] = {48, 60};
        const preset_t *p = &ENG_BASS.presets[k];
        for (h = 0; h < 2u; h++) {
            uint32_t off = 0;
            int64_t en = 0;
            kit(0);
            for (i = 0; i < 8u; i++) T->p[P_E0 + i] = p->e[i];
            for (i = 0; i < 4u; i++) T->p[P_ATK + i] = p->env[i];
            T->engine = T->eng_req = ENGI_BASS; T->preset = (uint8_t)k;
            engine_block(T);
            trk_note_on(T, AT[h], 127);
            for (j = 0; j < B; j++) {
                if (j == B / 2u) trk_note_off(T, AT[h]);
                track_render(T, b, CTL);
                for (i = 0; i < CTL; i++) { int16_t o = (int16_t)clamp(b[i] >> 1, -32768, 32767); en += (int64_t)o * o >> 8; if (f) fwrite(&o, 2, 1, f); }
                if (j > B / 2u && !live() && !off) off = j;
            }
            CHECK(en > 100000, "%s is silent", p->name);
            CHECK(off, "%s rings for ever", p->name);
        }
    }
    printf("kits: %u hits, loudest %d, 12 voices for 2.9 s of sound in %.1f ms; memory %u of %u B a part\n", KIT_N * KIT_HITS, pk,
           (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6, (unsigned)sizeof(kit_mem_t), ENG_MEM_PART);
    if (f) fclose(f);
    printf(bad ? "%d FAILED\n" : "ok\n", bad);
    return bad != 0;
}
