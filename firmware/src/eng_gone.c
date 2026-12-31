/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments; Nola Drift */
/* ESOTERIC BEATS: what is left of the engines that are gone. FM6, its patches, its operator pages, its preset and voice
 * bank stores and DIGITAL's conversion to it are GRAVEDRIFT's: no sound here uses them (their files stay in the tree, not built). What stays:
 *   - ENG_FM4_GONE, the silent engine in every place ENGINES[] keeps for a number that is gone;
 *   - the 128 bytes a track's FM6 patch takes in a stored project (project.c project_t.fm6): the layout of a project,
 *     its size and its checksum are as they were, so every save made before opens. They hold the init voice. */
#define ENGI_FM6 12u             /* engines.c ENGINES[] (append-only) */
#define FM6_PACKED 128u
#include "felucca_fm6.h"         /* tools/gen_fm6_patches.py: FM6_INIT (FM6_FACTORY is not used: not in the image) */

/* EDIT: the ranges are the stores' (a value of an engine that is gone is clamped to them) */
#define FM4_EDIT(l0, l1, l2, l3, l4, l5, l6, f0, f1, n0, n1) {                                              \
        {l0, f0, 0, 7, 0, n0, 0}, {l1, f0, 0, 14, 1, n1, 0}, {l2, f0, 0, 14, 1, n1, 0}, {l3, f0, 0, 14, 1, n1, 0}, \
        {l4, F_PCT, 0, 127, 60, 0, 0}, {l5, f1, 0, 127, 60, 0, 0}, {l6, F_PCT, 0, 127, 0, 0, 0},               \
        {"-", F_INT, 0, 0, 0, 0, 0}}

/* never selectable, no presets, silent */
static void fm4_gone_note_on(struct track *t, voice_t *v) { (void)t; (void)v; }
static void fm4_gone_render(struct track *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    (void)t; (void)v; (void)out; (void)n; (void)m;
}
static const engine_t ENG_FM4_GONE = {
    .name = "-",
    .page_title = {"-", "-"},
    .edit = FM4_EDIT("-", "-", "-", "-", "-", "-", "-", F_INT, F_INT, 0, 0),
    .note_on = fm4_gone_note_on,
    .render = fm4_gone_render,
    .knob = {P_E4, P_E5, P_E6, P_REL},
};
