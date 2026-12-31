/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* The screens and what they do: no page with a dead knob on a kit or on a bass, PUMP, the basses' scale, ERASE and its undo, a
 * project that keeps PUMP; then the whole panel at random */
#include "../web/emu/felucca_web.c"
#include <math.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdlib.h>
static int bad;
static void ck(const char *w, int ok) { if (!ok) { printf("FAIL %s\n", w); bad++; } }
static float buf[300000];
static uint32_t got;
static void run(uint32_t ms) { uint32_t n = ms * 441u / 10u; while (n) { uint32_t m = n > 128u ? 128u : n; web_render(m); n -= m; } }
static void rec(uint32_t n) { got = 0; while (got < n) { uint32_t i; web_render(100); for (i = 0; i < 100 && got < n; i++) buf[got++] = out_l[i] + .7f * out_r[i]; } }
static void tap(uint32_t b) { web_buttons(1u << b); run(60); web_buttons(0); run(500); }
static void fresh(void) { web_nor_erase(); web_boot(); run(1200); }
static void go(uint32_t fam) { ui.home = 0; ui.page = (uint8_t)page_first(fam); page_entered(); run(60); }
/* the same phrase twice: a value at its least, then at its most; how much of the sound is another one */
static float *a_, *b_;
static void phrase(int e, float *o)
{
    uint32_t s, k, n = 0;
    for (s = 0; s < 16u; s++) {
        uint32_t note = e == ENGI_DRUM ? 36u + s * 4u % 27u : 53u + s * 5u % 14u;
        web_midi(0x90, note, s & 1u ? 60 : 110);
        for (k = 0; k < 6000u; k += 100u) {
            uint32_t i;
            if (k == 5200u) web_midi(0x80, note, 0);
            web_render(100);
            for (i = 0; i < 100u; i++) o[n++] = out_l[i] + .7f * out_r[i];
        }
    }
}
static double differs(int e, uint32_t page, uint32_t slot)
{
    int hi;
    double d = 0, s = 0;
    uint32_t i;
    for (hi = 0; hi < 2; hi++) {
        int16_t *v;
        const param_desc_t *q;
        fresh();
        set_engine_of(&trk[0], (uint32_t)e);
        apply_preset_to(&trk[0], e == ENGI_DRUM ? 1u : 9u);
        for (i = P_DIST; i <= P_REV; i++) trk[0].p[i] = 60;            /* (the effects' own pages need something in them) */
        trk[0].p[P_SLCR] = 1; trk[0].p[P_LD_AMP] = 50; trk[0].p[P_AMODE] = 1; trk[0].p[P_GLIDE] = 40; trk[0].p[P_DEC] = 40; trk[0].p[P_SUS] = 60;
        trk[0].p[P_SCALE] = 2; trk[0].p[P_QUANT] = QN_SNAP;
        q = page_desc(&PAGES[page], slot, &v);
        if (!q || !v) return 1;
        *v = (int16_t)(hi ? q->max : q->min);
        run(300);
        phrase(e, hi ? b_ : a_);
    }
    for (i = 0; i < 96000u; i++) { d += (a_[i] - b_[i]) * (a_[i] - b_[i]); s += a_[i] * a_[i] + b_[i] * b_[i]; }
    return sqrt(d / (s / 2 + 1e-9));
}
static void kick_and_bass(void)                         /* a held bass on track 4, a kick on 1 at 0.5 s */
{
    set_engine_of(&trk[3], ENGI_BASS); apply_preset_to(&trk[3], 8); run(100);
    web_midi(0x93, 57, 110); run(500); web_midi(0x90, 36, 120);
    rec(30000);
}
int main(void)
{
    static const int E[2] = {ENGI_DRUM, ENGI_BASS};
    uint32_t i, k, e, pages[2] = {0, 0}, knobs = 0;
    a_ = malloc(400000); b_ = malloc(400000);
    /* several keys on a step: a bass says ONE NOTE ONLY and the way it shows is this machine's; drums stack (GRAVEDRIFT 4.5.1) */
    for (e = 0; e < 2u; e++)
        for (k = 0; k < (e ? 40u : 1u); k++) {
            track_t *t = &trk[0];
            uint32_t v = k % 4u;
            int st, on = 0, was;
            fflush(stdout);
            if (fork()) { wait(&st); bad += st != 0; continue; }
            fresh(); set_engine_of(t, (uint32_t)E[e]); apply_preset_to(t, e ? k / 4u : 1u); run(100); if (e) t->p[P_VOICE] = (int16_t)v; was = t->p[P_VOICE];
            for (i = 0; i < 6u && cur_page()->graph != GR_ROLL; i++) tap(B_SEQ);
            step_clear(&t->step[0]); cursor_set(0); song.rec = 1u; run(60); ui.msg[0] = 0;
            web_keys(1u); run(60); ck("one key on a step: nothing said", !str_eq(ui.msg, "ONE NOTE ONLY") && !one_note_hint());
            web_keys(1u | 1u << 4); run(60); web_keys(1u | 1u << 4 | 1u << 7); run(60);
            if (!e) { ck("drums: never said", !str_eq(ui.msg, "ONE NOTE ONLY") && !one_note_hint()); fflush(stdout); _exit(bad != 0); }
            if (!v) { ck("a bass in POLY: 3 notes on the step, nothing said", t->step[0].n == 3u && !str_eq(ui.msg, "ONE NOTE ONLY") && !one_note_hint()); fflush(stdout); _exit(bad != 0); }
            ck("a one-note bass: one note, and it says so", t->step[0].n == 1u && str_eq(ui.msg, "ONE NOTE ONLY") && one_note_hint() == 1u);
            ck("  the sound is not changed", t->p[P_VOICE] == was);
            web_keys(0); run(200); song.rec = 0;
            tap(B_HOME); ck("  HOME", ui.home); for (i = 0; i < 2u && (ui.home || !str_eq(cur_page()->title, "VOICE")); i++) tap(B_EDIT);
            ck("  EDIT, twice at most: VOICE, and what to turn", str_eq(cur_page()->title, "VOICE") && one_note_hint() == 2u && t->step[0].n == 1u);
            web_enc(EN_K1, -3); run(60); ck("  KNOB 1 left: POLY, no hint any more", t->p[P_VOICE] == V_POLY && !one_note_hint());
            web_keys(1u | 1u << 4 | 1u << 7); run(200); for (i = 0; i < NVOICE; i++) on += t->v[i].active && t->v[i].gate; ck("  and it sounds 3 notes", on == 3); web_keys(0); run(100);
            for (i = 0; i < 6u && cur_page()->graph != GR_ROLL; i++) tap(B_SEQ);
            cursor_set(0); song.rec = 1u; run(60); web_keys(1u); run(60); web_keys(1u | 1u << 4); run(60); web_keys(1u | 1u << 4 | 1u << 7); run(60); ck("  back on STEP: 3 notes", t->step[0].n == 3u);
            fflush(stdout); _exit(bad != 0);
        }
    /* no PHRASES anywhere, no VOICE 2 or 3 page; what has no menu row is off */
    for (i = 0; i < NPAGES; i++) ck("PHRASES is no page", PAGES[i].graph != GR_PATS && !str_eq(PAGES[i].title, "PHRASES"));
    ck("  no ready-made one, none suggested", NPATTERNS == 0u && preset_pat_hint() < 0);
    fflush(stdout);
    if (!fork()) {
        fresh();
        for (e = 0; e < 2u; e++) { set_engine_of(&trk[0], (uint32_t)E[e]); run(60); for (i = 0; i < NPAGES; i++) ck("VOICE 2, VOICE 3 are not shown", !page_visible(i) || (!str_eq(PAGES[i].title, "VOICE 2") && !str_eq(PAGES[i].title, "VOICE 3"))); }
        ui_prefs2 = (uint8_t)((PREF_CHORD_ADD | PREF_SCOPE_MIX | PREF_NAMES_OFF) >> 16); run(60); ck("settings from GRAVEDRIFT: those without a row go off, the others stay", ui_prefs2 == PREF_NAMES_OFF >> 16);
        fflush(stdout); _exit(bad != 0); } else { int st; wait(&st); bad += st != 0; }
    /* the readme's count-in, button by button: the menu, REC, and what CLK says makes no difference (GRAVEDRIFT 4.5.1) */
    for (e = 0; e < 2u; e++)
        for (k = 0; k < 3u; k++) {
            int st;
            fflush(stdout);
            if (fork()) { wait(&st); bad += st != 0; continue; }
            fresh(); go_home(); set_engine_of(&trk[0], (uint32_t)E[e]); song.g[G_CLOCK] = (int16_t)k; song.g[G_BPM] = 120; run(100);
            web_buttons(1u << B_HOME); run(900); web_buttons(0); run(100); ck("HOME held: the menu", ui.menu);
            for (i = 0; i < 8u && MI_TAB[ui.menu_sel] != MTAB_AUDIO; i++) { web_enc(EN_ALGO, 1); run(60); }
            for (i = 0; i < 12u && ui.menu_sel != MI_COUNTIN; i++) { web_enc(EN_PRESET, 1); run(60); }
            ck("  AUDIO, COUNT-IN", MI_TAB[MI_COUNTIN] == MTAB_AUDIO && ui.menu_sel == MI_COUNTIN); web_enc(EN_K1, 1); run(60); ck("  KNOB 1: 1 BAR", cin_bars == 1u && str_eq(menu_vname(MI_COUNTIN, menu_get(MI_COUNTIN)), "1 BAR"));
            tap(B_HOME); ck("  HOME leaves it", !ui.menu);
            tap(B_REC); ck("  REC: it counts, nothing plays yet", seq_counting() && !song.playing && song.rec); run(2200); ck("  then it records", !seq_counting() && song.playing && song.rec);
            tap(B_PLAY); ck("  PLAY stops it", !song.playing); song.rec = 0; run(100); tap(B_PLAY); ck("  PLAY alone: at once", song.playing && !seq_counting()); tap(B_PLAY);
            for (i = 0; i < 6u && cur_page()->graph != GR_ROLL; i++) tap(B_SEQ);
            tap(B_REC); if (e) { ck("  on a bass's STEP page REC only arms", song.rec && !seq_counting() && !song.playing); tap(B_PLAY); }
            ck(e ? "  and PLAY counts" : "  on a kit's GRID REC counts", song.rec && seq_counting());
            fflush(stdout); _exit(bad != 0);
        }
    /* knob moves recorded on the steps stay with a project, on a kit and on a bass */
    fflush(stdout);
    if (!fork()) {
        static project_t p; static uint8_t raw[PROJ_STORE_SIZE]; static motion_store_t was;
        fresh(); set_engine_of(&trk[0], ENGI_DRUM); set_engine_of(&trk[1], ENGI_BASS); apply_preset_to(&trk[1], 8); run(100); motion.count = 0;
        for (i = 0; i < 8u; i++) { motion_put(&trk[i & 1u], i * 2u, i < 4u ? P_E0 + 1u + i / 2u : i < 6u ? P_PAN : P_REV, 20 + (int32_t)i, i & 2u ? MOTION_LOCK : 0); }
        ck("8 knob moves", motion.count == 8u); was = motion; project_capture(&p); ck("  stored", proj_pack((project_store_t *)raw, &p)); memset(&p, 0, sizeof p); motion.count = 0;
        ck("  read back, every one the same", proj_import(&p, raw, sizeof raw) && p.motion.count == 8u && !memcmp(p.motion.event, was.event, 8u * sizeof was.event[0]));
        fflush(stdout); _exit(bad != 0); } else { int st; wait(&st); bad += st != 0; }
    /* the ARP plays when it is switched on: whatever CLK says, keys held already or not (GRAVEDRIFT 4.5.1) */
    for (e = 0; e < 2u; e++)
        for (k = 0; k < 3u; k++) {
            track_t *t = &trk[0];
            uint32_t n, j, at, K = 1u | 1u << 4 | 1u << 7;
            int st;
            fflush(stdout);
            if (fork()) { wait(&st); bad += st != 0; continue; }   /* (each on a machine just switched on) */
            fresh(); go_home(); set_engine_of(t, (uint32_t)E[e]); apply_preset_to(t, e ? 8u : 1u); run(200); song.g[G_CLOCK] = (int16_t)k; run(50);
            tap(B_ARP); ck("the ARP page, off: it says how to switch it on", cur_page()->graph == GR_ARP && !t->p[P_AMODE] && arp_off_hint());
            web_enc(EN_K1, 1); run(60); ck("  KNOB 1, one click: on", t->p[P_AMODE] == 1 && !arp_off_hint());
#define ARPN(ms) (at = t->arp_idx, n = 0, ({ for (j = 0; j < (ms) / 10u; j++) { run(10); if (t->arp_idx != at) { at = t->arp_idx; n++; } } n; }))
            web_keys(K); ck("  keys pressed: it plays", ARPN(1500) >= 6u); web_keys(0); run(400); ck("  and ends", !t->arp_note && !t->nheld);
            t->p[P_AMODE] = 0; run(50); web_keys(K); run(200); t->p[P_AMODE] = 1; ck("  keys held, then ARP on: it takes them", ARPN(1500) >= 6u && t->nheld == 3u);
            transport_req = 1; ck("  PLAY", ARPN(1200) >= 4u && song.playing); transport_req = 2; run(20); ck("  STOP, keys still down: it goes on", ARPN(1200) >= 4u && !song.playing);
            web_keys(0); run(400); ck("  let go: quiet", !t->arp_note && !t->nheld);
            if (k) { t->p[P_AHOLD] = 1; web_keys(K); run(300); web_keys(0); run(100); transport_req = 1; run(400); transport_req = 2; run(50);
                ck("  another machine's clock: STOP quiets a chord HOLD kept", !ARPN(600) && !t->arp_note); }
            fflush(stdout); _exit(bad != 0);
        }
    fflush(stdout);
    if (!fork()) {
    /* the menu: ANIM leaves HOME alone; LOW WAY is there, not on HAUNT */
    fresh(); menu_put(MI_HOME, 1); menu_put(MI_ANIM, 1); ck("ANIM leaves HOME as it is", menu_get(MI_HOME) == 1u); menu_put(MI_HOME, 0); menu_put(MI_ANIM, 2); ck("  either way", !menu_get(MI_HOME));
    {   static const uint8_t M[6] = {0, 1, 2, 5, 10, 20};
        ck("LOW WAY: 2 MIN to begin with", lowway_min() == 2u);
        for (i = 0; i < 6u; i++) { menu_put(MI_LOWWAY, i); ck("  MENU > SYSTEM sets it", lowway_min() == M[i] && menu_get(MI_LOWWAY) == i && MI_TAB[MI_LOWWAY] == MTAB_SYSTEM); }
        for (ui.page = 0; PAGES[ui.page].graph != GR_HAUNT; ui.page++) ;
        ui.home = 0; page_entered(); run(60); web_enc(EN_K3, -2); run(60); ck("  HAUNT's KNOB 3: nothing", lowway_min() == 20u); }
    fflush(stdout); _exit(bad != 0); } else { int st; wait(&st); bad += st != 0; }
    /* ERASE */
    fflush(stdout);
    if (!fork()) { fresh(); { static step_t was[NTRK][NSTEP]; uint32_t n = 0;
        for (k = 0; k < NSTEP; k += 3u) { trk[1].step[k].time = ST_NOTE; trk[1].step[k].n = 1; trk[1].step[k].note[0] = 40; }
        for (i = 0; i < NTRK; i++) memcpy(was[i], trk[i].step, sizeof was[i]);
        bk_sel = 5; ck("a pattern saved", bank_put(5, 0) && bank_used(5));
        for (ui.page = 0; PAGES[ui.page].graph != GR_BANKS; ui.page++) ; ui.home = 0; page_entered(); run(60);
        ck("  and erased", bank_put(5, 1) && !bank_used(5));
        for (i = 0; i < NTRK; i++) for (k = 0; k < NSTEP; k++) n += trk[i].step[k].n || trk[i].step[k].hit;
        ck("  its notes with it, and it is there blank", !n && pb.cur == 5u);
        web_buttons(1u << B_SAVE); run(1200); web_buttons(0); run(300);
        for (n = 0, i = 0; i < NTRK; i++) n += !memcmp(was[i], trk[i].step, sizeof was[i]);
        ck("  SAVE held: back, every one", n == NTRK && cur_page()->graph == GR_BANKS);
        web_buttons(1u << B_SAVE); run(1200); web_buttons(0); run(300);
        ck("  held again: they stay", !memcmp(was[1], trk[1].step, sizeof was[1])); }
    fflush(stdout); _exit(bad != 0); } else { int st; wait(&st); bad += st != 0; }
    {   float *m = mmap(0, 480000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);   /* (each from the very same start) */
        for (i = 0; i < 4u; i++)
            if (!fork()) {
                fresh();
                if (i == 2u) { song.g[G_PLEN] = 100; song.g[G_PWHO] = 1; }
                if (i == 3u) song.g[G_PUMP] = 127;
                kick_and_bass(); memcpy(m + i * 30000u, buf, 120000); _exit(0);
            } else wait(0);
        ck("the same start, the same sound", !memcmp(m, m + 30000, 120000));
        ck("PUMP 0: the sound to the bit", !memcmp(m, m + 60000, 120000));
        {   double s = 0; for (i = 0; i < 30000u; i++) s += m[i] * m[i]; ck("it plays", s > 1); }
        ck("PUMP: it is heard", memcmp(m, m + 90000, 120000)); }
    for (e = 0; e < 2u; e++)
        for (i = 0; i < NPAGES; i++) {
            const page_t *p = &PAGES[i];
            fresh();
            set_engine_of(&trk[0], (uint32_t)E[e]);
            if (!page_visible(i)) continue;
            pages[e]++;
            ck("no ready-made phrases, chords, ANSWER", p->graph != GR_PATS && p->graph != GR_CHORD && p->graph != GR_ANSWER);
            if ((p->scope != SC_TRACK && p->scope != SC_ENGINE && p->graph != GR_NONE) || p->fam == FAM_SCL || p->fam == FAM_TRK) continue;
            for (k = 0; k < 4u; k++) {
                double d;
                int16_t *v;
                if (p->id[k] == 0xFFu || !page_desc(p, k, &v)) continue;
                if (p->scope == SC_TRACK && (p->id[k] == P_PRIO || p->id[k] == P_GLMODE || p->id[k] == P_AHOLD || p->id[k] == P_AORDER)) continue;   /* (held keys only) */
                d = differs(E[e], i, k);
                knobs++;
                if (d < .002) { printf("%s %s: ", e ? "BASS" : "KIT", p->title); ck(page_desc(p, k, &v)->label, 0); }
            }
        }
    printf("pages: a kit %u, a bass %u; %u knobs turned end to end\n", pages[0], pages[1], knobs);
    /* PUMP */
    {   double x = 0, y = 0, z = 0, w = 0; float m = 0;
        fresh(); song.g[G_PUMP] = 127; set_engine_of(&trk[3], ENGI_BASS); apply_preset_to(&trk[3], 8); run(100); web_midi(0x93, 57, 110); run(500);
        rec(3000); for (i = 0; i < 3000u; i++) x += buf[i] * buf[i];
        pump_hit = 1; rec(30000);
        for (i = 700; i < 3700u; i++) y += buf[i] * buf[i];
        for (i = 27000; i < 30000u; i++) z += buf[i] * buf[i];
        for (i = 1; i < 3000u; i++) m = fabsf(buf[i] - buf[i - 1]) > m ? fabsf(buf[i] - buf[i - 1]) : m;
        ck("PUMP: down by the kick, back after it", y < x * .1 && z > x * .8 && m < .05f);
        pump_hit = 1; song.g[G_PWHO] = 0; web_midi(0x90, 60, 100); run(5); w = pump.g; ck("PUMP: the gain stays inside", w >= 0 && w <= 32767); }
    /* it stays with a project */
    {   static project_t p; static uint8_t raw[PROJ_STORE_SIZE];
        fresh(); song.g[G_PUMP] = 88; song.g[G_PLEN] = 100; song.g[G_PWHO] = 1; project_capture(&p);
        ck("a project is stored", proj_pack((project_store_t *)raw, &p)); song.g[G_PUMP] = song.g[G_PLEN] = song.g[G_PWHO] = 0; memset(&p, 0, sizeof p);
        ck("  and read", proj_import(&p, raw, sizeof raw)); ck("  PUMP with it", p.g[G_PUMP] == 88 && p.g[G_PLEN] == 100 && p.g[G_PWHO] == 1); }
    /* the basses' keys */
    fresh(); set_engine_of(&trk[0], ENGI_BASS); trk[0].p[P_VOICE] = V_LEGATO; trk[0].p[P_SCALE] = 2; trk[0].p[P_ROOT] = 2;
    for (k = 0; k < 5u; k++) {
        trk[0].p[P_QUANT] = (int16_t)k;
        for (i = 0; i < 27u; i++) {
            uint32_t n = kb_map(&trk[0], i);
            if (n == KB_SILENT) continue;
            ck("a key plays a note a bass has", n >= 36u && n < 100u);
            if (k == QN_SNAP || k == QN_WHITE || k == QN_INKEY) ck("  and of the scale", scale_mask(&trk[0]) >> ((n + 120u - 2u) % 12u) & 1u);
        }
    }
    trk[0].p[P_QUANT] = QN_INKEY; ck("INKEY climbs", kb_map(&trk[0], 2) > kb_map(&trk[0], 0)); ck("  one note a key", !key_chrd(&trk[0], 1));
    /* the buttons on a kit */
    fresh(); set_engine_of(&trk[0], ENGI_DRUM); go_home(); tap(B_ENV); ck("ENV on a kit stays HOME", ui.home); tap(B_LFO); ck("LFO on a kit: PUMP", cur_page()->graph == GR_PUMP);
    set_engine_of(&trk[0], ENGI_BASS); run(100); ck("  and the track a bass now: WOBBLE", cur_page()->graph == GR_LFO && page_visible(ui.page));
    /* anything, 20000 times */
    fresh(); srand(7);
    for (i = 0; i < 20000u && !bad; i++) {
        uint32_t r = (uint32_t)rand();
        if (r % 5u == 0) web_buttons(rand() % 3 ? 1u << rand() % NB : 0);
        else if (r % 5u == 1) web_keys(rand() % 2 ? 1u << rand() % 27 : 0);
        else if (r % 5u == 2) web_enc((uint32_t)(rand() % NE), rand() % 9 - 4);
        else if (r % 97u == 3) set_engine_of(&trk[rand() % 4], (uint32_t)E[rand() % 2]);
        web_render(128); web_render(128);
        if (!ui.home && !ui.menu && !ui.confirm && !ui.layer && !seq_counting()) { run(20); if (!(ui.home || page_visible(ui.page) || ui.menu || ui.layer || ui.confirm || seq_counting())) { printf("move %u, %s, engine %d: ", i, PAGES[ui.page].title, TSEL->eng_req); ck("the page shown is one of the track's", 0); } }
        ck("PUMP in range", pump.g >= 0 && pump.g <= 32767);
    }
    printf(bad ? "SCREENS TEST FAILED\n" : "screens tests passed\n");
    return bad != 0;
}
