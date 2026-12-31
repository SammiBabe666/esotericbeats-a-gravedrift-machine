/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * factory patterns (SAVE > PHRASES) and the parts' sounds at power-on. */

/* The parts' engine memory (1.5): a part plays one engine at a time, so the engines with large per-part state
 * (engine_t.mem: PHYS's slots, GRAIN's grains and index, DRUM's lanes, FM6's notes, SLICE's reverse windows)
 * keep it in one region per part instead of an array each. The region holds the state of the engine that
 * last claimed it (eng_mem_owner); a switch to another such engine zeroes its engine_t.mem bytes, which is
 * the state each had at power-on, so a switch sounds as it did with the arrays (tests/union_test.c). State
 * that runs on across notes and switches stays outside (WHEEL's wheels, GRAIN's random numbers).
 * Sized by the largest, PHYS (3 x SYMP's slot); an engine that needs more than ENG_MEM_PART grows it for
 * every part (x NPART of the pool). Zero-initialised pool section: main.c fm1_cstart clears it. */
#define ENG_MEM_PART 6976u                 /* ESOTERIC BEATS: KITS is the only one that uses it (eng_drum.c kit_mem_t) */
static union {
    uint64_t align;
    uint8_t b[ENG_MEM_PART];
} eng_mem[NPART] __attribute__((section(".pool")));
static uint8_t eng_mem_owner[NPART];       /* engine index + 1 whose state is in the region, 0 = none (zeros) */
#define ENG_MEM(p) ((void *)eng_mem[p].b)  /* part p's region (p < NPART) */
#define ENG_MEM_FITS(name, size) _Static_assert((size) > 0u, name)   /* (the engines that are gone: never run) */

#include "dsp.c"
#include "eng_analog.c"
#include "eng_phase.c"
#include "eng_lofi.c"
#include "eng_sample.c"
#include "eng_formant.c"
#include "eng_trio.c"
#include "eng_wheel.c"
#include "eng_grain.c"
#include "eng_phys.c"           /* PHYS: DaisySP physical models (phys_dsp.c, MIT) */
#include "eng_drum.c"           /* KITS */
_Static_assert(sizeof(kit_mem_t) <= ENG_MEM_PART, "KITS over ENG_MEM_PART");
#include "eng_noise.c"
#include "eng_gone.c"           /* the silent engine, and what a stored project keeps of FM6 */
#if FELUCCA_SLICE
#include "eng_slice.c"
#endif
#include "eng_gurdy.c"          /* GURDY (GHOULBOX): the hurdy-gurdy */
#include "eng_lung.c"           /* LUNG (GRAVEDRIFT 4): the accordion */
#include "eng_bone.c"           /* BONE (GRAVEDRIFT 4): the bone flute */
#include "eng_glass.c"          /* GLASS (GRAVEDRIFT 4.1): the wine glasses */
#include "eng_bass.c"           /* BASS (ESOTERIC BEATS) */

/* the editor protocol, user presets and projects store these indices: append, never reorder */
/* ESOTERIC BEATS: two engines, KITS in DRUM's place and BASS in NOISE's. The others are gone: GRAVEDRIFT has them (a track of
 * one in a project from there opens, keeps its steps, and is silent) */
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE,
    &ENG_FM4_GONE, &ENG_FM4_GONE,
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) KITS */
    &ENG_BASS,                   /* 11 (ENGI_BASS) */
    &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE, &ENG_FM4_GONE,
};

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* part t's engine memory goes to its engine (t->engine; voice.c engine_block, once a block: on a switch, after
 * the old engine's fade, before any note on the new one): zeroed (its engine_t.mem bytes) when another
 * engine's state is in it. An engine without memory leaves it as it is: a switch back finds its state. */
static void eng_mem_claim(const track_t *t)
{
    uint32_t p = (uint32_t)(t - trk), e, k, n;
    uint32_t *w;
    if (p >= NPART)
        return;
    e = eng_idx(t->engine);
    n = ENGINES[e]->mem;
    if (!n || eng_mem_owner[p] == e + 1u)
        return;
    w = (uint32_t *)ENG_MEM(p);
    for (k = 0; k < (n + 3u) / 4u; k++)
        w[k] = 0;
    eng_mem_owner[p] = (uint8_t)(e + 1u);
}

/* the sample source a track's sound plays that has no data (SAMPLE's SET, GRAIN's SRC, SLICE's SRC: an empty or
 * invalid user slot, a set or PIANO this build lacks): its name (it plays a sine: eng_sample.c smp_sine), 0 = none;
 * *code a small number for it (1.., per engine and source) so the UI says it once (ui_input.c sample_notice) */
static uint8_t snd_said[NTRK];   /* per track: the code last said, 0 = none (a project load clears them: said again) */
static const char *snd_missing(const track_t *t, uint32_t *code)
{
    (void)t; (void)code;
    return 0;                    /* (every sound here is in the firmware) */
}

/* the order the engines are shown in (PRESETS browsing and its ENG knob, the EDIT layer's keys, the editor's list):
 * engine indices, never DIGITAL's reserved 1 (with FELUCCA_FM4 it follows FM6). The indices stay as they are (the
 * stores and the protocol hold them); only this table orders them */
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {ENGI_DRUM, ENGI_BASS};

/* GHOULBOX: factory presets the owner retired. Kept in their engines (a stored preset number - a project, a user
 * preset, an old format - still loads its sound) but not browsed: PRESETS, the knob, favourites, the editor
 * (ui.c preset_hidden). By name; every preset of that name in that engine. ui_test checks each name exists */
static const struct { uint8_t e; const char *name; } GB_HIDDEN[] = {{255, "-"}};

/* the engines one can pick (engine 1 only with FELUCCA_FM4), in ENGINE_ORDER: eng_ok(e), the n-th of them
 * eng_vis(n), e's place among them eng_rank(e), the next / previous one eng_step(e, dir) (wraps) */
static int eng_ok(uint32_t e) { return e == ENGI_DRUM || e == ENGI_BASS; }
static uint32_t eng_vis(uint32_t n) { return ENGINE_ORDER[n % NENG_SHOWN]; }
static uint32_t eng_rank(uint32_t e)
{
    uint32_t n;
    if (!eng_ok(e))
        e = ENGI_DRUM;
    for (n = 0; n < NENG_SHOWN && ENGINE_ORDER[n] != e; n++)
        ;
    return n < NENG_SHOWN ? n : 0u;
}
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    return eng_vis((eng_rank(e % NENGINES) + (dir > 0 ? 1u : NENG_SHOWN - 1u)) % NENG_SHOWN);
}

/* factory sequence patterns: SAVE > PHRASES loads one into the selected track (ui.c pat_load); a preset
 * only suggests one with PAT(n), loading a sound never touches the steps. Absolute notes, loaded as they
 * are (DRUM plays them as GM drums, SLICE as slices; SCL TRANS and OCT transpose): 0 = rest;
 * flags 1 = accent, 2 = slide, 4 = tie (holds the previous note). Names: at most 8 characters */
#define T_ 4
static const struct {
    const char *name;
    uint8_t note[16], flags[16];
} PATTERNS[] = {
    {"", {0}, {0}},                                  /* (ESOTERIC BEATS: none; never read) */
};
#undef T_
#define NPATTERNS 0u

/* the parts at power-on (engine, preset, PATTERNS[n - 1] in the sequencer, 0 = empty: all are): bass, pad, lead, drums */
static const uint8_t TRK_DEF[NPART][3] = {{ENGI_DRUM, 1, 0}, {ENGI_DRUM, 0, 0}, {ENGI_DRUM, 5, 0}, {ENGI_BASS, 1, 0}};
/* GHOULBOX: what felucca_init plays instead (TRK_DEF stays Felucca's: an old project's missing parts are those), in D
 * minor, 1/8 steps, HALL (ui.c gb_scene_load). 1.3 .. GRAVEDRIFT 4.1: MENU > SYSTEM > SCENE picked one. The patterns are the dungeon nine (PATTERNS[n - 1]) */
/* GRAVEDRIFT 4.2: HOME > SCENES and MENU > SYSTEM > SCENE are gone, and the scenes with them: only the first is in the
 * firmware. The others stay for the host tests, as music to test with (GB_TEST_SCENES) */
#ifndef GB_TEST_SCENES
#define GB_TEST_SCENES 0
#endif
#define GB_NSCENE (GB_TEST_SCENES ? 6u : 1u)
static const struct { const char *name; uint8_t bpm, tape, part[NPART][3]; } GB_SCENES[GB_NSCENE] = {
    {"CRYPT", 172, 0, {{ENGI_DRUM, 1, 0}, {ENGI_DRUM, 0, 0}, {ENGI_DRUM, 5, 0}, {ENGI_BASS, 9, 0}}},   /* THE GRAVE, IRON CHAPEL,
                                    * CATHEDRAL, WRAITH, and no notes */
#if GB_TEST_SCENES
    {"CRYPT", 60, 55, {{5, 7, 17}, {5, 5, 14}, {11, 4, 17}, {ENGI_BONE, 1, 0}}},               /* LOW DRONE PEDAL,
                                    * CRYPT CHOIR DIRGE, CAVE WIND PEDAL, BONE BREATH (no notes; the drums went with 4) */
    {"TAVERN", 96, 30, {{ENGI_GURDY, 2, 15}, {ENGI_PHYS, 11, 20}, {ENGI_PHYS, 9, 18}, {ENGI_LUNG, 1, 0}}}, /* DANCE
                                    * GURDY BALLAD, DUNGEON HARP ARPEGGIO, LUTE MARCH, CARNIVAL (no notes) */
    {"CHAPEL", 66, 40, {{7, 6, 14}, {5, 4, 16}, {ENGI_SAMPLE, 7, 19}, {ENGI_GURDY, 4, 21}}},     /* CATHEDRAL DIRGE,
                                    * MONKS CHANT, BOWED PSALT LAMENT, VIELLE ANTIPHON */
    {"BLANK", 72, 40, {{ENGI_GURDY, 0, 0}, {0, 12, 0}, {5, 4, 0}, {ENGI_GURDY, 1, 0}}},         /* DUNGEON's sounds, no
                                    * notes: a clean start */
    {"DUNGEON", 72, 40, {{ENGI_GURDY, 0, 15}, {0, 12, 14}, {5, 4, 16}, {ENGI_GURDY, 1, 17}}},   /* HURDY GURDY BALLAD,
                                    * CRYPT PAD DIRGE, MONKS CHANT, DRONE WHEEL PEDAL: the scene up to 1.2 */
#endif
};
#define GB_SCENE (GB_SCENES[5].part)   /* (the scene up to 1.2: tests/descdump.c, tests/ghoulbox_shots.c) */
static uint32_t trk_def_engine(uint32_t i) { return TRK_DEF[i % NPART][0]; }
#include "levels.c"               /* each sound's trim (4.4.2) */
