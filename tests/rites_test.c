/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* The Rites on the whole machine (web/emu/felucca_web.c): SUMMON does not repeat itself, a name off the shelf is the very same beat,
 * OCT- brings back what was there, BURY changes no step, and any keys and knobs in any order leave sane steps. */
#include "../web/emu/felucca_web.c"
#include <stdio.h>
#include <stdlib.h>
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("  FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t one(const track_t *t)                   /* what is played (an empty step's old bytes are nothing) */
{
    uint32_t j, h = 1;
    for (j = 0; j < NSTEP; j++) {
        const step_t *s = &t->step[j];
        h = fnv(h, &s->n, 2);
        if (s->time == ST_NOTE) h = fnv(fnv(h, s->note, s->n), &s->flags, 5);
    }
    return h;
}
static uint32_t hash(void) { uint32_t i, h = 1; for (i = 0; i < NTRK; i++) h = h * 31u + one(&trk[i]); return h; }
static uint32_t snd(void) { return fnv(fnv(song.g[G_BPM], trk[0].p, sizeof trk[0].p), trk[3].p, sizeof trk[3].p) + trk[0].preset + trk[3].preset * 77u; }
static void run(uint32_t ms) { uint32_t n = ms * 44100u / 1000u / 128u + 1u; while (n--) web_render(128); }
static int sane(void)
{
    uint32_t i, j, k;
    for (i = 0; i < NTRK; i++)
        for (j = 0; j < NSTEP; j++) {
            const step_t *s = &trk[i].step[j];
            if (s->n > 4u || s->time > ST_REST || (s->acc & ~s->hit) || s->vel > 127u) return 0;
            for (k = 0; k < s->n; k++)
                if (s->note[k] > 127u || (i < 3u && (s->note[k] < 36u || s->note[k] > 62u)) || (i == 3u && (s->note[k] < 45u || s->note[k] > 74u))) return 0;
        }
    return 1;
}
int main(void)
{
    static uint32_t seen[2000];
    static step_t was[NTRK][NSTEP];
    uint32_t m, i, j, a, b, c, d, dup, kick;
    web_nor_erase();
    web_boot();
    run(1500);
    ui.home = 0; ui.page = (uint8_t)page_first(FAM_TRK); page_entered();
    CHECK(rites_keys_on(), "HOME's first page is not RITES");
    for (m = 0; m < MOOD_N; m++) {                      /* SUMMON */
        uint32_t same = 0, full = 0, empty = 0, lk = 0, lh = 0, hits = 0;
        rt.opt[RT_SUMMON] = (uint8_t)m;
        for (i = 0, dup = 0; i < 2000u; i++) {
            rt_perform();
            seen[i] = hash();
            for (j = 0; j < i && seen[j] != seen[i]; j++) ;
            dup += j < i;
            same += i && rt.last[1] == lk; full += i && rt.last[2] == lh;
            lk = rt.last[1]; lh = rt.last[2];
            for (j = kick = 0; j < 32u; j++) { kick += rt_kick(j, 32) != 0; for (a = 0; a < KIT_HITS; a++) hits += rt.beat[a][j] != 0; }
            empty += !kick;
            CHECK(sane(), "%s: a step that cannot be", MOODS[m].name);
        }
        printf("%-12s 2000 beats, %u heard before, %.1f hits a beat, %u with no loud kick\n", MOODS[m].name, dup, hits / 2000., empty);
        CHECK(dup < 30u && !same && !full, "%s: repeats itself (%u, %u, %u)", MOODS[m].name, dup, same, full);
    }
    rt.opt[RT_SUMMON] = 1;                              /* undo, redo, the shelf */
    rt_perform(); a = hash(); b = snd();
    rt_perform(); c = hash(); d = snd();
    rites_undo(); CHECK(hash() == a && snd() == b, "OCT- is not what was there");
    rites_undo(); CHECK(hash() == c && snd() == d, "OCT- again is not what it undid");
    rt_perform(); a = hash(); b = snd(); rites_act();
    CHECK(rt_shelved(0) == 0u, "not on the shelf");
    for (i = 0; i < 5u; i++) rt_perform();
    rites_keys(1u << 14); CHECK(hash() == a && snd() == b, "off the shelf: another beat");
    { uint8_t q[3]; memcpy(q, rt_shelf(0, 0), 3); run(3000); memset(&favorites, 0, sizeof favorites); { static persist_t p; CHECK(settings_import(&p, st_load(OBJ_SETTINGS, &p, sizeof p)), "no settings kept"); } CHECK(!memcmp(q, rt_shelf(0, 0), 3), "the shelf is gone after a power-off"); }
    rites_act(); CHECK(rt_shelved(0) == SHELF, "not forgotten");
    for (i = 0; i < 9u; i++) { rt_perform(); rites_act(); }
    CHECK(!strcmp(rt.say, "THE SHELF IS FULL"), "a ninth on the shelf: %s", rt.say);
    rt_open(RT_FAMILIAR);                               /* FAMILIAR: only the bass, on the shelf too */
    for (m = 0; m < 6u; m++) {
        rt.opt[RT_FAMILIAR] = (uint8_t)m;
        for (i = 0, dup = 0; i < 1000u; i++) {
            uint32_t h0 = steps_sig(&trk[0]), n = 0;
            rt_perform();
            seen[i] = one(&trk[3]);
            for (j = 0; j < i && seen[j] != seen[i]; j++) ;
            dup += j < i;
            for (j = 0; j < 32u; j++) n += trk[3].step[j].time == ST_NOTE;
            CHECK(h0 == steps_sig(&trk[0]) && n && sane(), "%s: drums touched, or no bass (%u)", RT_HOW[m], n);
        }
        printf("%-12s 1000 lines, %u heard before\n", RT_HOW[m], dup);
    }
    a = hash(); rites_act(); rt_perform(); rites_keys(1u << 14); CHECK(hash() == a, "FAMILIAR's shelf");
    rt_open(RT_BURY);                                   /* BURY: it comes and goes, the steps stay */
    memcpy(was, trk[0].step, 0); a = hash();
    for (i = 0, j = 999; i <= 100u; i += 5u) {
        uint32_t n = 0, s;
        bury.deep = (uint8_t)i;
        for (s = 0; s < 32u; s++) for (m = 0; m < KIT_HITS; m++) n += rt.beat[m][s] && !bury_note(&trk[0], rt_key(m), s);
        CHECK(n <= j, "BURY %u: more than above it", i);
        if (i == 0u || i == 50u || i == 100u) printf("BURY %3u: %u hits heard\n", i, n);
        j = n;
    }
    CHECK(j <= 1u, "BURY 100: %u left", j);
    bury.deep = 0; rt.opt[RT_BURY] = 1; rt_perform();
    web_buttons(1u << B_PLAY); run(60); web_buttons(0); run(200);
    CHECK(song.playing && !bury.deep, "SINK starts deep (%u)", bury.deep);
    run(32u * 15000u / (uint32_t)song.g[G_BPM] * 4u);
    CHECK(bury.deep == 90u && !bury.way, "SINK after four loops: %u", bury.deep);
    CHECK(hash() == a, "BURY changed a step");
    rites_undo(); CHECK(!bury.deep, "OCT- leaves it buried");
    srand(666);                                         /* anything, in any order, while it plays */
    for (i = 0; i < 20000u; i++) {
        uint32_t r = (uint32_t)rand();
        if (r % 7u < 3u) rites_keys(1u << (r / 7u % 27u));
        else if (r % 7u < 5u) rites_knob(r / 7u % 4u, (int32_t)(r / 28u % 9u) - 4);
        else if (r % 7u == 5u) rites_undo(); else rites_act();
        if (!(i % 97u)) trk[r / 77u % 4u].p[P_SLEN] = (int16_t)(1 + r / 777u % 64u);
        if (!(i % 211u)) song.sel = (uint8_t)(r / 99u % 4u);
        if (!(i % 40u)) web_render(128);
        if (!sane()) { CHECK(0, "after %u moves a step that cannot be", i); break; }
    }
    printf("20000 moves ok, room: rites %u B\n", (unsigned)(sizeof rt + sizeof rt_was));
    printf(bad ? "%d FAILED\n" : "rites tests passed\n", bad);
    return bad != 0;
}
