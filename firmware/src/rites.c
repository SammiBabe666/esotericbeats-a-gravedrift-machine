/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* ESOTERIC BEATS: the Rites, seven ways to get a beat going, behind seven doors (HOME, tapped on HOME). White keys 1..7: a door;
 * the open one again: its rite. KNOB 1 the door, 2 .. 4 the rite's own. OCT- takes the last rite back (again: it returns).
 *   SUMMON       a new beat and a bass line out of a mood (tools/gen_rites.py) and a seed; OCT+ puts its name on the shelf,
 *                white keys 9..16 are the shelf
 *   OMEN         a card is drawn, and the beat meets its fate
 *   GRAVEDIGGER  one drum, HITS of 16 as even as they go, SHIFT
 *   FAMILIAR     a bass line that listens to the kick; a shelf of its own
 *   LAST RITES   a fill at the end
 *   BURY         how much of it is heard (bury.c)
 *   MUTATE       the beat, a little or a lot changed (a bass track: its line)
 * The beat is the selected KITS track's, or the first one's; the bass the selected BASS track's, or the first one's. */
#include "rites_data.h"
enum { RT_SUMMON, RT_OMEN, RT_DIG, RT_FAMILIAR, RT_LAST, RT_BURY, RT_MUTATE, RT_N };
#define SHELF 8u
static const char *const RT_NAME[RT_N] = {"SUMMON", "OMEN", "GRAVEDIGGER", "FAMILIAR", "LAST RITES", "BURY", "MUTATE"};
static const char *const RT_WHAT[RT_N] = {"A NEW BEAT RISES", "DRAW A CARD", "EVEN HITS, ONE DRUM", "A BASS THAT LISTENS",
                                          "A FILL AT THE END", "HIDE THE SMALL SOUNDS", "YOUR BEAT, CHANGED"};
static const char *const RT_HOW[] = {"SHADOW", "ANSWER", "HOLD", "PULSE", "RESTLESS", "CREEP"};
static const char *const RT_HOW6[] = {"SHADOW", "ANSWER", "HOLD", "PULSE", "RESTL", "CREEP"};
static const char *const RT_MOOD6[MOOD_N] = {"D&B", "JUNGLE", "INDUST", "WITCH", "ROCK", "BLACK", "DOOM", "JAZZ", "MARCH"};
static const char *const RT_FILL[] = {"TOMS", "ROLL", "STOP"};
static const char *const RT_WAY[] = {"RISE", "SINK", "ALL"};
static const char *const RT_LOT[] = {"LITTLE", "A LOT"};
static const uint8_t RT_OPTS[RT_N] = {MOOD_N, 1, KIT_HITS, 6, 3, 3, 2};
static struct {
    uint8_t sel, opt[RT_N];                             /* the open door; KNOB 2 of each */
    uint8_t keep;                                       /* SUMMON: the sounds and the speed stay as they are */
    uint8_t hits, shift, digging;                       /* GRAVEDIGGER: HITS - 5 (5 at power-on), SHIFT */
    uint8_t have, sounds, d, b;                         /* rt_was holds what was before; its sounds too; the tracks */
    uint8_t swaps;
    uint32_t seed[2];                                   /* SUMMON's, FAMILIAR's last one; */
    uint8_t made[2], of[2];                             /* there is one; its mood, its way */
    uint8_t last[3];                                    /* SUMMON's last mood + 1, kick, hats */
    uint8_t card, lastf[2];
    int16_t p[2][P_COUNT];                              /* rt_was's sounds */
    uint8_t preset[2], user[2];
    int16_t bpm;
    char say[28];
    uint8_t beat[KIT_HITS][NSTEP];                      /* the beat being worked on: how loud, 0 .. 100 */
    int8_t line[NSTEP];                                 /* the bass: RT_NONE, or semitones from A; */
    uint8_t held[NSTEP];                                /* .. for so many steps */
} rt __attribute__((section(".pool")));
#define RT_NONE (-99)
static chain_pattern_t rt_was __attribute__((section(".pool")));

static int rites_on(void) { return !ui.home && cur_page()->graph == GR_RITES; }
static int rites_keys_on(void) { return rites_on() && !ui.menu && !ui.confirm && !ui.layer; }

/* ---- chance, out of a seed: the same seed, the same beat */
static uint32_t rt_rs;
static uint32_t rt_r(void)
{
    uint32_t t = rt_rs += 0x6D2B79F5u;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return t ^ (t >> 14);
}
static uint32_t rt_of(uint32_t n) { return (uint32_t)(((uint64_t)rt_r() * n) >> 32); }
static int rt_ch(uint32_t pct) { return rt_of(100) < pct; }
/* a new one each time: the moment the key goes down is in it (the machine's own generator starts the same at every power-on) */
static uint32_t rt_chance(void)
{
    uint32_t x = rng() ^ (fm1_ms + 1u) * 2654435761u;
    x = (x ^ x >> 15) * 0x2C1B3C6Du;
    return x ^ x >> 13;
}
static uint32_t rt_max(uint32_t a, uint32_t b) { return a > b ? a : b; }

/* ---- the beat and the steps */
static track_t *rt_drums(void)
{
    uint32_t i;
    if (drum_track(TSEL))
        return TSEL;
    for (i = 0; i < NTRK; i++)
        if (drum_track(&trk[i]))
            return &trk[i];
    return 0;
}
static track_t *rt_bass(void)
{
    uint32_t i;
    if (!drum_track(TSEL))
        return TSEL;
    for (i = 0; i < NTRK; i++)
        if (!drum_track(&trk[i]))
            return &trk[i];
    return 0;
}
static void rt_col(const step_t *s, uint8_t *c)         /* a step's 27 hits */
{
    uint32_t i, v = s->flags & SF_ACCENT ? 100u : (s->vel ? s->vel : 96u) * 100u / 127u;
    memset(c, 0, KIT_HITS);
    if (s->time != ST_NOTE)
        return;
    for (i = 0; i < NLANE; i++)
        if (s->hit >> i & 1u)
            c[kit_hit_of(DRUM_LANE_NOTE[i])] = (uint8_t)(s->acc >> i & 1u ? 100u : v);
    for (i = 0; i < s->n && i < 4u; i++)
        c[kit_hit_of(s->note[i])] = (uint8_t)v;
}
static void rt_load(const track_t *t)
{
    uint32_t i, h;
    uint8_t c[KIT_HITS];
    for (i = 0; i < NSTEP; i++) {
        rt_col(&t->step[i], c);
        for (h = 0; h < KIT_HITS; h++)
            rt.beat[h][i] = c[h];
    }
}
static uint32_t rt_key(uint32_t h)                      /* the note a hit is played with */
{
    uint32_t k;
    for (k = 0; k < KIT_HITS && KIT_KEY[k] != h; k++)
        ;
    return KIT_NOTE0 + k;
}
static void rt_step(step_t *s, uint32_t i)              /* step i of the beat: a hit with a lane on it, the others as notes */
{
    uint32_t h, l, sum = 0, n = 0, note, lo;
    step_clear(s);
    for (h = 0; h < KIT_HITS; h++) {
        uint32_t v = rt.beat[h][i];
        if (!v)
            continue;
        note = rt_key(h);
        for (l = 0; l < NLANE && DRUM_LANE_NOTE[l] != note; l++)
            ;
        if (l < NLANE) {
            s->hit |= (uint8_t)(1u << l);
            if (v >= 88u) {
                s->acc |= (uint8_t)(1u << l);
                continue;
            }
        } else if (s->n < 4u) {
            s->note[s->n++] = (uint8_t)note;
        } else {                                        /* a fifth: the quietest of them goes */
            for (lo = 0, l = 1; l < 4u; l++)
                if (rt.beat[kit_hit_of(s->note[l])][i] < rt.beat[kit_hit_of(s->note[lo])][i])
                    lo = l;
            if (rt.beat[kit_hit_of(s->note[lo])][i] < v)
                s->note[lo] = (uint8_t)note;
            continue;
        }
        sum += v;
        n++;
    }
    if (!s->n && !s->hit)
        return;
    s->time = ST_NOTE;
    s->vel = (uint8_t)(n ? clamp((int32_t)(sum * 127u / (n * 100u)), 8, 126) : 96);
}
static uint32_t rt_len(const track_t *t) { return (uint32_t)clamp(t->p[P_SLEN], 1, NSTEP); }
static void rt_done(void)                               /* other steps play now */
{
    seq_heard_forget();
    undo.trk = 0;                                       /* (SAVE held: this) */
    sync_reload = 1;
    ui.force = 1;
}
static void rt_put(track_t *t, int fresh)               /* a step that holds the same hits keeps its CHANCE, RATCH .. (fresh: none) */
{
    uint32_t i, h, f = motion_guard();
    uint8_t c[KIT_HITS];
    haunt_same();
    for (i = 0; i < NSTEP; i++) {
        rt_col(&t->step[i], c);
        for (h = 0; h < KIT_HITS && c[h] == rt.beat[h][i]; h++)
            ;
        if (fresh || h < KIT_HITS)
            rt_step(&t->step[i], i);
    }
    motion_unguard(f);
    rt_done();
}
static void rt_put_line(track_t *t, uint32_t len)
{
    uint32_t i, j, f = motion_guard();
    haunt_same();
    for (i = 0; i < NSTEP; i++)
        step_clear(&t->step[i]);
    for (i = 0; i < len; i++)
        if (rt.line[i] != RT_NONE) {
            step_t *s = &t->step[i];
            s->time = ST_NOTE;
            s->n = 1;
            s->note[0] = (uint8_t)(57 + rt.line[i]);
            s->vel = 104;
            for (j = 1; j < rt.held[i] && i + j < len && rt.line[i + j] == RT_NONE; j++)
                t->step[i + j].time = ST_TIE;
        }
    motion_unguard(f);
    rt_done();
}
/* ---- back */
static void rt_take(chain_pattern_t *q)                 /* what is there now, before a rite */
{
    uint32_t k;
    pb_capture(q);
    for (k = 0; k < 2u; k++) {
        const track_t *t = &trk[k ? rt.b : rt.d];
        memcpy(rt.p[k], t->p, sizeof rt.p[k]);
        rt.preset[k] = t->preset;
        rt.user[k] = (uint8_t)t->user;
    }
    rt.bpm = song.g[G_BPM];
}
static void rt_before(uint32_t sounds)
{
    const track_t *d = rt_drums(), *b = rt_bass();
    rt.d = (uint8_t)(d ? d - trk : 0);
    rt.b = (uint8_t)(b ? b - trk : 0);
    rt_take(&rt_was);
    rt.sounds = (uint8_t)sounds;
    rt.have = 1;
    rt.digging = 0;
}
static void rt_say(const char *a, const char *b)
{
    uint32_t n;
    str_cpy(rt.say, a, sizeof rt.say);
    n = str_len(rt.say);
    str_cpy(rt.say + n, b, sizeof rt.say - n);
}
static void rites_undo(void)                            /* OCT-, SAVE held: it and what was before change places */
{
    static chain_pattern_t now __attribute__((section(".pool")));
    static int16_t p[2][P_COUNT] __attribute__((section(".pool")));
    uint8_t pr[2], us[2];
    int16_t bpm = rt.bpm;
    uint32_t i, k, f;
    ui.force = 1;
    if (rt.sel == RT_BURY) {
        bury.way = 0;
        bury.deep = 0;
        rt_say("EVERYTHING IS BACK", "");
        return;
    }
    if (!rt.have || chain_busy()) {
        rt_say(rt.have ? "STOP THE SONG FIRST" : "NOTHING TO TAKE BACK", "");
        return;
    }
    memcpy(p, rt.p, sizeof p);
    memcpy(pr, rt.preset, 2);
    memcpy(us, rt.user, 2);
    now = rt_was;
    rt_take(&rt_was);
    f = motion_guard();
    haunt_same();
    for (i = 0; i < NTRK; i++) {
        motion_restore(&trk[i]);
        memcpy(trk[i].step, now.step[i], sizeof trk[i].step);
        memcpy(&trk[i].p[P_SLEN], now.timing[i], sizeof now.timing[i]);
    }
    motion = now.motion;
    for (k = 0; k < 2u && rt.sounds; k++) {
        track_t *t = &trk[k ? rt.b : rt.d];
        for (i = 0; i < P_COUNT; i++)
            if (!param_kept(i))
                t->p[i] = p[k][i];
        t->preset = pr[k];
        t->user = us[k];
        panic_req |= (uint8_t)(1u << trk_index(t));
    }
    motion_unguard(f);
    if (rt.sounds)
        song.g[G_BPM] = bpm;
    rt.digging = 0;
    rt.made[0] = rt.made[1] = 0;
    rt_done();
    rt_say("TAKEN BACK", "");
}
static int rites_back(void)
{
    if (!rites_on() || !rt.have || undo.trk || ui.confirm)
        return 0;
    rites_undo();
    return 1;
}
static void mutate_undone(void) {}                      /* (hold.c) */
static void mutate_forget(void)                         /* other music (bank_forget) */
{
    rt.have = rt.digging = rt.made[0] = rt.made[1] = 0;
    bury.deep = 0;
    bury.way = 0;
    rt.say[0] = 0;
}
static void rites_enter(void)
{
    rt.say[0] = 0;
    rt.digging = 0;
}
static void rites_tick(void)
{
    if (pb.swaps != rt.swaps) {                         /* (another pattern: its own steps. How deep it lies stays) */
        rt.swaps = pb.swaps;
        rt.have = rt.digging = rt.made[0] = rt.made[1] = 0;
    }
}

/* ---- SUMMON */
static int rt_kick(uint32_t i, uint32_t n) { i %= n; return rt.beat[0][i] > 50u || rt.beat[1][i] > 50u; }
static void rt_lay(uint32_t line, uint32_t bar, uint32_t v)   /* a line of MOOD_PAT into a bar */
{
    const uint8_t *q = MOOD_PAT[line];
    uint32_t i;
    for (i = 0; i < 16u; i++) {
        uint32_t c = i & 1u ? q[1u + i / 2u] % 5u : q[1u + i / 2u] / 5u, x = c == 1u ? 70u : c == 2u ? 40u : c == 3u ? 100u : 0u;
        x = c == 4u ? (rt_ch(50) ? 55u : 0u) : x * (90u + rt_of(11)) / 100u;
        x = x * v / 100u;
        rt.beat[q[0]][bar * 16u + i] = (uint8_t)rt_max(rt.beat[q[0]][bar * 16u + i], x);
    }
}
static uint32_t rt_any(const mood_t *m, uint32_t f) { return m->at[f] + rt_of(m->n[f]); }
static uint32_t rt_four(const uint8_t *q)               /* one of up to four */
{
    uint32_t n = 0;
    while (n < 4u && q[n] != 255u)
        n++;
    return q[rt_of(n)];
}
static uint32_t rt_seed(uint32_t mood, uint32_t seed) { return seed * 31u + mood * 7919u + 13u; }
static void rt_follow(uint32_t way)                     /* SUMMON's bass: 0 SIMPLE, 1 LONG, 2 BUSY */
{
    static const int8_t SC[10] = {0, 0, 0, 0, 3, 5, 7, 10, -2, 1}, TURN[4] = {0, 3, 5, -2}, STAY[4] = {0, 0, 0, 3};
    uint32_t i, any = 0;
    for (i = 0; i < 32u; i++) {
        int on = rt_kick(i, 32);
        rt.line[i] = RT_NONE;
        if (on && (way == 2u || !any || !(i & 1u) || rt_ch(40))) {
            rt.line[i] = !i ? 0 : i >= 24u ? TURN[rt_of(4)] : STAY[rt_of(4)];
            rt.held[i] = way == 1u ? 8 : 3;
            any = 1;
        } else if (!on && way != 1u && rt_ch(way == 2u ? 24 : 7)) {
            rt.line[i] = SC[rt_of(10)];
            rt.held[i] = 2;
        }
    }
    if (!any) {
        rt.line[0] = 0;
        rt.held[0] = 12;
    }
}
static void rt_grow(uint32_t mood, uint32_t seed, uint32_t *kit, uint32_t *bass, uint32_t *bpm)
{
    static const uint8_t TOM[4][4] = {{10, 10, 9, 8}, {9, 10, 8, 8}, {8, 9, 10, 9}, {10, 9, 9, 8}};
    const mood_t *m = &MOODS[mood % MOOD_N];
    uint32_t K, S, H, E[3], n, i, j, k, x;
    rt_rs = rt_seed(mood, seed);
    K = rt_any(m, 0);
    S = rt_any(m, 1);
    H = rt_any(m, 2);
    n = 1u + rt_of(3);
    for (i = 0; i < n; i++)
        do {
            E[i] = rt_any(m, 3);
            for (j = 0; j < i && E[j] != E[i]; j++)
                ;
        } while (j < i);
    memset(rt.beat, 0, sizeof rt.beat);
    *bpm = m->lo + rt_of(m->hi - m->lo + 1u);
    *kit = rt_four(m->kit);
    *bass = rt_four(m->bass);
    for (i = 0; i < 2u; i++) {
        rt_lay(i && rt_ch(55) ? rt_any(m, 0) : K, i, 100);
        rt_lay(i && rt_ch(30) ? rt_any(m, 1) : S, i, 100);
        rt_lay(i && rt_ch(12) ? rt_any(m, 2) : H, i, 85);
    }
    for (i = 0; i < n; i++) {                           /* the extra layers: in both bars, or in one */
        uint32_t w = rt_ch(45) ? 3u : rt_ch(35) ? 1u : 2u;
        for (j = 0; j < 2u; j++)
            if (w >> j & 1u)
                rt_lay(E[i], j, 85);
    }
    for (i = 0; i < 32u; i++)                           /* ghosts */
        if (i % 4u && !rt.beat[0][i] && !rt.beat[1][i] && !rt.beat[2][i] && !rt.beat[3][i] && rt_of(10000) < m->ghost * 42u)
            rt.beat[17][i] = (uint8_t)(30u + rt_of(25));
    x = rt_of(100);                                     /* how it ends */
    if (x < 16u) {
        k = rt_of(4);
        for (j = 0; j < 4u; j++)
            rt.beat[TOM[k][j]][28u + j] = (uint8_t)(65u + j * 10u);
    } else if (x < 27u) {
        rt.beat[18][28] = 70;
    } else if (x < 37u) {
        for (k = 0; k < KIT_HITS; k++)
            rt.beat[k][30] = rt.beat[k][31] = 0;
    } else if (x < 45u) {
        for (i = 16; i < 24u; i++)
            rt.beat[6][i] = rt.beat[12][i] = rt.beat[19][i] = 0;
    } else if (x < 52u) {
        rt.beat[14][0] = 90;
    }
    if (rt_ch(20))
        for (i = 2; i < 32u; i += 4u)
            if (rt_ch(50))
                rt.beat[7][i] = 50;
    if (rt_ch(22) && mood != 5u) {                      /* (not BLACK METAL) */
        j = 8u + 8u * rt_of(3);
        for (i = j + 1u; i < j + 4u; i++)
            rt.beat[0][i] = rt.beat[1][i] = 0;
    }
    rt_follow(rt_four(m->way));
    if (rt_ch(50))
        for (i = 0; i < 16u; i++)
            if (rt.line[i] != RT_NONE && rt_ch(80)) {
                rt.line[16u + i] = rt.line[i];
                rt.held[16u + i] = rt.held[i];
            }
    if (rt_ch(30)) {
        static const int8_t Q[3] = {3, 5, -2};
        k = rt_of(3);
        for (i = 16; i < 24u; i++)
            if (rt.line[i] != RT_NONE)
                rt.line[i] = Q[k];
    }
}
static void rt_name(char *o, uint32_t cap, uint32_t what, uint32_t seed)   /* 0: SUMMON's, 1: FAMILIAR's */
{
    static const char *const A[2][16] = {
        {"PALE", "BLACK", "DROWNED", "SILENT", "BROKEN", "VELVET", "BURIED", "LAST", "COLD", "WEEPING", "RUSTED", "FORGOTTEN", "HOLY", "BITTER", "SLEEPING", "SEVENTH"},
        {"CROOKED", "PATIENT", "STARVED", "LIMPING", "FAITHFUL", "BLIND", "WAKEFUL", "HUNGRY", "GENTLE", "WICKED", "OLD", "NAMELESS", "CREEPING", "LONELY", "MOURNING", "TETHERED"}};
    static const char *const B[2][16] = {
        {"VEIL", "ASH", "THORN", "MARROW", "VESPER", "SOOT", "RELIC", "OSSUARY", "CINDER", "HOLLOW", "SHROUD", "IRON", "VIGIL", "NOCTURNE", "GRIEF", "LANTERN"},
        {"SERPENT", "HOUND", "RAVEN", "SHADE", "WIDOW", "MOTH", "WOLF", "ADDER", "STAG", "OWL", "HARE", "SPIDER", "CROW", "EEL", "CAT", "TOAD"}};
    uint32_t n;
    str_cpy(o, A[what][seed >> 12 & 15u], cap);
    n = str_len(o);
    if (n + 1u < cap) {
        o[n] = ' ';
        str_cpy(o + n + 1u, B[what][seed >> 8 & 15u], cap - n - 1u);
    }
}
static void rt_named(uint32_t what)
{
    char b[24];
    rt_name(b, sizeof b, what, rt.seed[what] ^ rt.seed[what] >> 4);
    rt_say(b, "");
}
static void rt_unlock(const track_t *t)                 /* another beat: the old one's locks go */
{
    uint32_t i, n = 0, f = motion_guard();
    for (i = 0; i < motion.count; i++)
        if (!((motion.event[i].param & MOTION_LOCK) && (uint32_t)(motion.event[i].place >> 6) == trk_index(t)))
            motion.event[n++] = motion.event[i];
    memset(motion.event + n, 0, (MOTION_MAX - n) * sizeof motion.event[0]);
    motion.count = (uint8_t)n;
    motion_unguard(f);
}
static void rt_summon(uint32_t mood, uint32_t seed)
{
    track_t *d = rt_drums(), *b = rt_bass();
    uint32_t kit, bass, bpm;
    rt_before(!rt.keep);
    rt_grow(mood, seed, &kit, &bass, &bpm);
    if (!rt.keep) {
        apply_preset_to(d, kit);
        if (b && b->eng_req == ENGI_BASS)
            apply_preset_to(b, bass);
        if (!song.g[G_CLOCK])
            song.g[G_BPM] = (int16_t)bpm;
        d->p[P_SSWING] = mood == 7u ? 75 : mood == 3u ? 30 : 0;
        if (b)
            b->p[P_SSWING] = d->p[P_SSWING];
    }
    rt_unlock(d);
    d->p[P_SLEN] = 32;
    d->p[P_SDIV] = 2;
    rt_put(d, 1);
    if (b) {
        rt_unlock(b);
        b->p[P_SLEN] = 32;
        b->p[P_SDIV] = 2;
        rt_put_line(b, 32);
    }
    rt.seed[0] = seed;
    rt.of[0] = rt.opt[RT_SUMMON] = (uint8_t)mood;
    rt.made[0] = 1;
    rt_named(0);
}
static void rt_summon_new(void)                         /* never the kick or the hats of the one before */
{
    const mood_t *m = &MOODS[rt.opt[RT_SUMMON]];
    uint32_t t, s = 0, k = 0, h = 0;
    for (t = 0; t < 40u; t++) {
        s = rt_chance() >> 7 & 0xFFFFFu;
        rt_rs = rt_seed(rt.opt[RT_SUMMON], s);
        k = rt_any(m, 0);
        (void)rt_any(m, 1);
        h = rt_any(m, 2);
        if (rt.last[0] != rt.opt[RT_SUMMON] + 1u || (k - m->at[0] != rt.last[1] && h - m->at[2] != rt.last[2]))
            break;
    }
    rt.last[0] = (uint8_t)(rt.opt[RT_SUMMON] + 1u);
    rt.last[1] = (uint8_t)(k - m->at[0]);
    rt.last[2] = (uint8_t)(h - m->at[2]);
    rt_summon(rt.opt[RT_SUMMON], s);
}

/* ---- FAMILIAR */
static int32_t rt_deg(const int8_t *s, int32_t d)       /* a place in the scale, brought back into reach */
{
    int32_t o = d >= 0 ? d / 7 : -((6 - d) / 7), v = s[d - o * 7] + o * 12;
    while (v > 14)
        v -= 12;
    while (v < -8)
        v += 12;
    return v;
}
static const int8_t FR[16][4] = {{0, 0, 0, 0}, {0, 0, 2, 2}, {0, 0, -1, -1}, {0, 0, 3, 2}, {0, -1, -2, -1}, {0, 0, 1, 0}, {0, 2, 1, 0}, {0, 0, -3, -1},
                                 {0, -2, -1, 0}, {0, 0, 5, 4}, {0, 4, 3, 2}, {0, 0, -2, -3}, {0, 0, 0, -1}, {0, 1, 2, 1}, {0, -1, 0, 2}, {0, 3, 0, -1}};
static const int8_t FC[14][5] = {{1, 0}, {2, 0, 4}, {2, 0, 2}, {2, 0, 7}, {3, 0, 7, 4}, {3, 0, 2, 4}, {3, 0, 6, 7}, {2, 0, 1}, {3, 0, 3, 4}, {2, 0, -3},
                                 {2, 0, 6}, {4, 0, 7, 6, 4}, {3, 0, 2, 1}, {3, 0, 5, 4}};   /* (how many, then they) */
static void rt_creature(uint32_t how, uint32_t seed, uint32_t n)
{
    static const int8_t FSC[5][7] = {{0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 8, 11}, {0, 2, 3, 5, 7, 9, 10}};
    static const uint16_t PU[8] = {0x5555, 0xDDDD, 0x1111, 0x4444, 0xBBBB, 0xD5D5, 0x6666, 0x5249},   /* PULSE, bit i = step i */
                          RE[10] = {0x4949, 0x654D, 0x34B1, 0x9653, 0xA699, 0x6A65, 0x51C1, 0x4B29, 0x4747, 0xD945};
    static const uint8_t L5[5] = {1, 2, 2, 3, 4}, H1[6] = {4, 6, 8, 10, 11, 12}, D4[4] = {1, 2, 2, 3}, W4[4] = {4, 4, 2, 3};
    static const int8_t UP[5] = {-1, 1, 1, -1, 2}, AW[4] = {2, 4, 7, -3}, NEAR[4] = {0, 1, -1, 2};
    const int8_t *root, *cl, *sc;
    uint32_t i, j, d, len, same, c = 0, any = 0;
    int32_t w = 0;
    static uint8_t on[NSTEP];
    rt_rs = rt_seed(how + 20u, seed);
    root = FR[rt_of(16)];
    cl = FC[rt_of(14)];
    sc = FSC[rt_of(5)];
    len = L5[rt_of(5)];
    same = (uint32_t)rt_ch(60);
    memset(on, 0, sizeof on);
    if (how == 0u) {                                    /* SHADOW: with the kick, at times just before it */
        for (i = 0; i < n; i++)
            if (rt_kick(i, n)) {
                on[i] |= rt_ch(93);
                if (i && !rt_kick(i - 1u, n) && rt_ch(18))
                    on[i - 1u] = 1;
            }
    } else if (how == 1u) {                             /* ANSWER: after it */
        d = D4[rt_of(4)];
        for (i = 0; i < n; i++)
            if (rt_kick(i, n) && !rt_kick(i + d, n)) {
                on[(i + d) % n] = 1;
                if (rt_ch(35) && !rt_kick(i + d + 2u, n))
                    on[(i + d + 2u) % n] = 1;
            }
        on[0] |= rt_ch(70);
    } else if (how == 2u) {                             /* HOLD: long ones, on a kick if there is one near */
        for (i = 0; i < n; i += 8u) {
            uint32_t q = i;
            if (i % 16u) {
                if (!rt_ch(65))
                    continue;
                q = i - 8u + H1[rt_of(6)] + (i % 32u > 16u ? 2u : 0u);
            }
            for (j = 0; j < 4u; j++)
                if ((int32_t)q + NEAR[j] >= 0 && rt_kick(q + (uint32_t)NEAR[j], n)) {
                    q += (uint32_t)NEAR[j];
                    break;
                }
            on[q % n] = 1;
        }
        len = 16;
    } else if (how == 5u) {                             /* CREEP: a walk */
        len = W4[rt_of(4)];
        for (i = 0; i < n; i += len)
            on[i] = 1;
    } else {                                            /* PULSE, RESTLESS */
        uint32_t k = how == 3u ? 8u : 10u, a = rt_of(k), b = rt_ch(55) ? a : rt_of(k);
        const uint16_t *q = how == 3u ? PU : RE;
        for (i = 0; i < n; i++)
            on[i] = (uint8_t)(q[i & 16u ? b : a] >> (i & 15u) & 1u) | (rt_kick(i, n) && rt_ch(60));
    }
    for (i = 0; i < n; i++)
        any |= on[i];
    if (!any)
        on[0] = 1;
    for (i = 0; i < n; i++) {
        int32_t r = root[i >> 3 & 3u], g;
        rt.line[i] = RT_NONE;
        if (!on[i])
            continue;
        if (how == 5u) {
            w += UP[rt_of(5)];
            if (!(i % 8u) || w > 4 || w < -3)
                w = 0;
            g = r + w;
        } else if (how == 2u) {
            g = r + (i && rt_ch(35) ? AW[rt_of(4)] : 0);
        } else {
            g = r + (!(i % 8u) || (rt_kick(i, n) && rt_ch(55)) ? 0 : cl[1u + c++ % (uint32_t)cl[0]]);
        }
        rt.line[i] = (int8_t)rt_deg(sc, g);
        rt.held[i] = (uint8_t)len;
    }
    if (same && how != 2u)
        for (i = 0; i < 8u && 16u + i < n; i++)
            if (rt.line[i] != RT_NONE && rt.line[16u + i] != RT_NONE)
                rt.line[16u + i] = rt.line[i];
}
static void rt_familiar(uint32_t how, uint32_t seed)
{
    track_t *d = rt_drums(), *b = rt_bass();
    uint32_t n = rt_len(d);
    rt_before(0);
    rt_load(d);
    rt_creature(how, seed, n);
    rt_unlock(b);
    b->p[P_SLEN] = d->p[P_SLEN];
    b->p[P_SDIV] = d->p[P_SDIV];
    b->p[P_SSWING] = d->p[P_SSWING];
    rt_put_line(b, n);
    rt.seed[1] = seed;
    rt.of[1] = rt.opt[RT_FAMILIAR] = (uint8_t)how;
    rt.made[1] = 1;
    rt_named(1);
}
static void rt_familiar_new(void)                       /* never the shape of the one before */
{
    uint32_t t, s = 0, a = 0, c = 0;
    for (t = 0; t < 20u; t++) {
        s = rt_chance() >> 7 & 0xFFFFFu;
        rt_rs = rt_seed(rt.opt[RT_FAMILIAR] + 20u, s);
        a = rt_of(16);
        c = rt_of(14);
        if (a + 1u != rt.lastf[0] || c + 1u != rt.lastf[1])
            break;
    }
    rt.lastf[0] = (uint8_t)(a + 1u);
    rt.lastf[1] = (uint8_t)(c + 1u);
    rt_familiar(rt.opt[RT_FAMILIAR], s);
}

/* ---- the shelf: eight names of SUMMON's, eight of FAMILIAR's, in the settings (the stars of two engines that are gone) */
static uint8_t *rt_shelf(uint32_t what, uint32_t k) { return &favorites.factory[2u + what][k * 3u]; }   /* mood + 1 and the seed's top four bits, the rest */
static uint32_t rt_shelf_seed(const uint8_t *q) { return q[1] | (uint32_t)q[2] << 8 | (uint32_t)(q[0] >> 4) << 16; }
static uint32_t rt_shelved(uint32_t what)               /* the place of the one that plays, SHELF: it has none */
{
    uint32_t k;
    for (k = 0; k < SHELF; k++) {
        const uint8_t *q = rt_shelf(what, k);
        if (rt.made[what] && (q[0] & 15u) == rt.of[what] + 1u && rt_shelf_seed(q) == rt.seed[what])
            break;
    }
    return k;
}
static void rt_shelve(uint32_t what)                    /* OCT+: onto it; one that is there: off it */
{
    uint32_t k = rt_shelved(what);
    if (!rt.made[what]) {
        rt_say("PRESS ITS KEY FIRST", "");
        return;
    }
    if (k < SHELF) {
        rt_shelf(what, k)[0] = 0;
        settings_save();                                /* (while it plays: once stopped) */
        rt_say("OFF THE SHELF", "");
        return;
    }
    for (k = 0; k < SHELF && rt_shelf(what, k)[0]; k++)
        ;
    if (k == SHELF) {
        rt_say("THE SHELF IS FULL", "");
        return;
    }
    rt_shelf(what, k)[0] = (uint8_t)((rt.of[what] + 1u) | rt.seed[what] >> 16 << 4);
    rt_shelf(what, k)[1] = (uint8_t)rt.seed[what];
    rt_shelf(what, k)[2] = (uint8_t)(rt.seed[what] >> 8);
    settings_save();
    rt_named(what);
    rt_say(rt.say, " KEPT");
}

/* ---- the others */
static void rt_omen(track_t *t)
{
    static const char *const CARD[8] = {"THE TOWER", "THE MOON", "DEATH", "THE HERMIT", "THE DEVIL", "THE STAR", "THE WHEEL", "THE HANGED MAN"};
    uint32_t n = rt_len(t), i, k, c = rt_of(8);
    uint8_t w[NSTEP];
    if (c + 1u == rt.card)
        c = (c + 1u + rt_of(7)) % 8u;
    rt.card = (uint8_t)(c + 1u);
    for (k = 0; k < KIT_HITS; k++) {
        uint8_t *q = rt.beat[k];
        for (i = 0; i < n; i++) {
            if (c == 0u && i >= n / 2u && (k == 0u || k == 2u))
                q[i] = rt_ch(30) ? 100 : 0;             /* the second half falls apart */
            if (c == 2u && (k == 6u || k == 7u || k == 12u || k == 19u))
                q[i] = 0;                               /* the hats go, the bones stay */
            if (c == 3u && i % 4u && rt_ch(75))
                q[i] = 0;                               /* only what matters */
        }
        if (c == 6u) {                                  /* three steps on */
            memcpy(w, q, n);
            for (i = 0; i < n; i++)
                q[(i + 3u) % n] = w[i];
        }
        if (c == 7u) {                                  /* upside down */
            memcpy(w, q, n);
            for (i = 0; i < n; i++)
                q[i] = w[n - 1u - i];
        }
    }
    for (i = 0; i < n; i++) {
        if (c == 1u && !rt.beat[2][i] && !rt.beat[0][i] && rt_ch(30))
            rt.beat[17][i] = 50;                        /* soft ghosts */
        if (c == 4u && (rt.beat[0][i] || rt_ch(12)))
            rt.beat[1][i] = 90;                         /* a second kick */
        if (c == 5u && i % 4u == 2u)
            rt.beat[7][i] = 60;                         /* bright metal */
    }
    if (c == 0u)
        rt.beat[14][n / 2u] = 100;
    if (c == 5u)
        rt.beat[13][0] = 70;
    rt_say(CARD[c], "");
}
static uint32_t rt_hits(void) { return (uint32_t)((rt.hits + 4u) % 16u + 1u); }
static void rt_dig(track_t *t)
{
    uint32_t i, n = rt_len(t), h = rt_hits();
    for (i = 0; i < n; i++)
        rt.beat[rt.opt[RT_DIG]][i] = (i + 16u - rt.shift) % 16u * h % 16u < h ? 85 : 0;
}
static void rt_last(track_t *t, uint32_t how)
{
    static const uint8_t TOM[8] = {10, 10, 9, 9, 8, 10, 9, 8};
    uint32_t n = rt_len(t), a = n > 8u ? n - 8u : 0u, i, k;
    for (i = a; i < n; i++)
        for (k = 0; k < KIT_HITS; k++)
            if (k || i > a + 3u)
                rt.beat[k][i] = 0;
    for (i = a; i < n; i++) {
        k = i - a;
        if (how == 0u && (!(k & 1u) || rt_ch(70)))
            rt.beat[TOM[k]][i] = (uint8_t)(75u + k * 3u);
        if (how == 1u && k > 3u)
            rt.beat[2][i] = (uint8_t)(45u + (k - 4u) * 17u);
    }
    if (how == 1u)
        rt.beat[18][a] = 80;
    if (how == 2u)
        rt.beat[14][a] = 100;
    if (a)
        rt.beat[11][0] = 70;
    rt_say("LAST RITES GIVEN", "");
}
static void rt_mutate(track_t *t, uint32_t lot)
{
    static const int8_t MV[4] = {-2, -1, 1, 2};
    uint32_t n = rt_len(t), i, k, j;
    for (k = 0; k < KIT_HITS; k++)
        for (i = 1; i < n; i++)
            if (rt.beat[k][i] && rt_ch(lot ? 40 : 15) && (lot || i % 8u)) {
                j = (uint32_t)clamp((int32_t)i + MV[rt_of(4)], 1, (int32_t)n - 1);
                if (!rt.beat[k][j]) {
                    rt.beat[k][j] = rt.beat[k][i];
                    rt.beat[k][i] = 0;
                }
            }
    rt_say(lot ? "CHANGED A LOT" : "CHANGED A LITTLE", "");
}
/* MUTATE on a bass line (GRAVEDRIFT 4.3): its pitches stay, what is where changes */
static int mu_note(const step_t *s) { return s->time == ST_NOTE && s->n; }
static int mu_free(const step_t *s) { return s->time == ST_REST || (s->time == ST_NOTE && !s->n && !s->hit); }
static uint32_t mu_len(const track_t *t) { return (uint32_t)clamp(t->p[P_SLEN], 1, NSTEP); }
static uint32_t mu_count(const step_t *d, uint32_t len)
{
    uint32_t i, n = 0;
    for (i = 0; i < len; i++)
        n += mu_note(&d[i]) != 0;
    return n;
}
static uint32_t mu_held(const step_t *d, uint32_t i, uint32_t len)   /* the steps of the note at i, its ties too */
{
    uint32_t e = i + 1u;
    while (e < len && d[e].time == ST_TIE)
        e++;
    return e - i;
}
static uint32_t mu_pick(const step_t *d, uint32_t len, uint32_t n)   /* one of the n notes: its step */
{
    uint32_t i, k = an_rnd(n);
    for (i = 0; i + 1u < len; i++)
        if (mu_note(&d[i]) && !k--)
            break;
    return i;
}
/* a variation of track t's own steps: about one change for every 80 / a notes (a: AMOUNT) */
static void mutate_make(step_t *d, const track_t *t, uint32_t a)
{
    uint32_t len = mu_len(t), n0 = mu_count(t->step, len), m = 1u + n0 * a / 80u, i, j, k, L, r, n;
    memcpy(d, t->step, sizeof t->step);
    for (m = m > 24u ? 24u : m; m; m--) {
        n = mu_count(d, len);
        i = mu_pick(d, len, n);
        L = mu_held(d, i, len);
        r = an_rnd(16);
        if (a >= 40u && an_rnd(100) < (a - 40u) / 4u + 2u)
            r = 16;
        if ((r < 5u || r > 6u) && r != 16u && (!i || (d[i].flags & SF_ACCENT)) && an_rnd(100) >= (a > 50u ? (a - 50u) * 2u : 0u))
            continue;                                   /* (the ones that carry the rhythm) */
        if (r < 5u) {                                   /* a softer note in a gap, or on a held one: the note before it, */
            for (k = 0; k < 6u; k++) {                  /* on a free step, best next to another */
                j = an_rnd(len);
                if (j && (mu_free(&d[j]) ? k > 2u || !mu_free(&d[j - 1u]) || !mu_free(&d[(j + 1u) % len]) : a >= 30u && d[j].time == ST_TIE))
                    break;
            }
            if (k == 6u || n >= n0 + 1u + n0 * a / 100u)
                continue;
            for (k = j; !mu_note(&d[k]); k = (k + len - 1u) % len)
                ;
            L = d[k].note[an_rnd(d[k].n < 4u ? d[k].n : 4u)];
            step_clear(&d[j]);
            d[j].time = ST_NOTE;
            d[j].n = 1;
            d[j].note[0] = (uint8_t)L;
            d[j].vel = an_rnd(3) ? SOFT_VEL : 76u;
        } else if (r < 7u) {                            /* louder, softer: never the ACC away below 50 */
            if ((d[i].flags & SF_ACCENT) && a <= 50u)
                continue;
            k = step_soft(&d[i]) ? 0u : d[i].flags & SF_ACCENT ? 2u : 1u;
            k = (k + 1u + an_rnd(2)) % 3u;
            d[i].flags = (uint8_t)((d[i].flags & ~SF_ACCENT) | (k == 2u ? SF_ACCENT : 0u));
            d[i].vel = k ? 96u : SOFT_VEL;
        } else if (r < 9u) {                            /* a gap */
            if (n > 1u && n * 200u > n0 * (130u - a))
                an_drop(d, i, len);
        } else if (r < 12u) {                           /* the note, as long as it is, a step or two aside */
            static step_t c[NSTEP] __attribute__((section(".pool")));
            int32_t s = (int32_t)i + (an_rnd(2) ? 1 : -1) * (int32_t)(1u + (a >= 60u ? an_rnd(2) : 0u));
            if (s < 0 || s + (int32_t)L > (int32_t)len)
                continue;
            for (j = 0; j < L && ((uint32_t)s + j - i < L || mu_free(&d[(uint32_t)s + j])); j++)
                ;
            if (j < L)
                continue;
            memcpy(c, &d[i], L * sizeof *c);
            for (j = 0; j < L; j++)
                step_clear(&d[i + j]);
            memcpy(&d[s], c, L * sizeof *c);
        } else if (r < 14u) {                           /* held half as long, or into the gap after it */
            if (L > 1u && an_rnd(2))
                for (j = i + (L + 1u) / 2u; j < i + L; j++)
                    step_clear(&d[j]);
            else if (i + L < len && mu_free(&d[i + L])) {
                step_clear(&d[i + L]);
                d[i + L].time = ST_TIE;
            }
        } else if (r < 16u) {                           /* twice in its step (three times), or once again */
            if (L == 1u)
                step_set_ratchet(&d[i], step_ratchet(&d[i]) > 1u ? 1u : a >= 60u ? 2u + an_rnd(2) : 2u);
        } else {                                        /* a beat heard again where another was */
            uint32_t u = len >= 32u && an_rnd(2) ? 8u : 4u, b = len / u;
            if (b < 2u)
                continue;
            k = an_rnd(b);
            j = 1u + an_rnd(b - 1u);
            if (mu_count(&d[k * u], u))
                memcpy(&d[j * u], &d[k * u], u * sizeof *d);     /* (k == j: as it is) */
        }
    }
    for (i = 0; i < len; i++) {                         /* a tie with nothing before it to hold (step 1: the loop's end) */
        const step_t *w = &d[(i + len - 1u) % len];
        if (d[i].time == ST_TIE && !mu_note(w) && w->time != ST_TIE)
            step_clear(&d[i]);
    }
}
static void rt_mutate_bass(track_t *t, uint32_t lot)
{
    static step_t d[NSTEP] __attribute__((section(".pool")));
    uint32_t f, k;
    for (k = 0; k < 16u; k++) {
        mutate_make(d, t, lot ? 70u : 25u);
        if (memcmp(d, t->step, sizeof d))
            break;
    }
    f = motion_guard();
    haunt_same();
    memcpy(t->step, d, sizeof d);
    motion_unguard(f);
    rt_done();
    rt_say(lot ? "THE BASS, A LOT" : "THE BASS, A LITTLE", "");
}

/* ---- the page */
static int rt_ready(uint32_t r)                         /* it can be done here, now; else it says why not */
{
    const track_t *d = rt_drums();
    const char *e = 0;
    if (chain_busy())
        e = "STOP THE SONG FIRST";
    else if (song.rec && song.playing)
        e = "STOP RECORDING FIRST";
    else if (!d && !(r == RT_MUTATE && !drum_track(TSEL)))
        e = "NEEDS A KITS TRACK";
    else if (r == RT_FAMILIAR && !rt_bass())
        e = "NEEDS A BASS TRACK";
    else if ((r == RT_OMEN || r == RT_MUTATE || r == RT_BURY) && seq_is_empty(r == RT_MUTATE ? drum_track(TSEL) ? d : TSEL : d))
        e = "SUMMON A BEAT FIRST";
    if (e)
        rt_say(e, "");
    return !e;
}
static void rt_perform(void)
{
    track_t *d = rt_drums();
    uint32_t r = rt.sel, o = rt.opt[r];
    ui.force = 1;
    if (!rt_ready(r))
        return;
    if (r == RT_SUMMON) {
        rt_summon_new();
    } else if (r == RT_FAMILIAR) {
        rt_familiar_new();
    } else if (r == RT_BURY) {
        bury.way = 0;
        bury.clk = (uint8_t)(d - trk);
        bury.fresh = !song.playing;                     /* (stopped: PLAY's own step 1 is no loop yet) */
        bury.deep = o == 0u ? 90 : 0;
        RING_PUBLISH();
        bury.way = o == 0u ? -1 : o == 1u ? 1 : 0;
        rt_say(o == 0u ? "CLIMBING OUT" : o == 1u ? "SINKING" : "EVERYTHING IS BACK", "");
    } else {
        rt_rs = rt_chance();
        if (r != RT_DIG || !rt.digging)
            rt_before(0);
        if (r == RT_MUTATE && !drum_track(TSEL)) {
            rt_mutate_bass(TSEL, o);
            return;
        }
        rt_load(d);
        if (r == RT_OMEN)
            rt_omen(d);
        else if (r == RT_DIG)
            rt_dig(d);
        else if (r == RT_LAST)
            rt_last(d, o);
        else
            rt_mutate(d, o);
        if (r == RT_DIG) {
            rt.digging = 1;
            rt_say(kit_name_of(d, o), "");
        }
        rt_put(d, 0);
    }
}
static void rt_open(uint32_t r)
{
    if (r == rt.sel)
        return;
    rt.sel = (uint8_t)r;
    rt.digging = 0;
    rt.say[0] = 0;
}
static uint32_t rt_what(void) { return rt.sel == RT_SUMMON ? 0u : rt.sel == RT_FAMILIAR ? 1u : 2u; }   /* 2: no shelf */
static void rites_keys(uint32_t notes)
{
    uint32_t k, w = rt_what();
    for (k = 0; k < 27u && !(notes >> k & 1u); k++)
        ;
    if (k == 27u || key_black(k))
        return;
    k = key_place(k);
    ui.force = 1;
    if (k < RT_N) {
        if (k == rt.sel)
            rt_perform();
        else
            rt_open(k);
    } else if (k >= 8u && k < 8u + SHELF && w < 2u) {
        const uint8_t *q = rt_shelf(w, k - 8u);
        if (!q[0])
            rt_say("AN EMPTY PLACE", "");
        else if (rt_ready(rt.sel))
            (w ? rt_familiar : rt_summon)(((q[0] & 15u) + 15u) % 16u % (w ? 6u : MOOD_N), rt_shelf_seed(q));
    }
}
static uint32_t rites_leds(uint32_t *glow)              /* lit: the open door, the name that plays; glowing: the others */
{
    uint32_t k, m = 0, w = rt_what(), at = w < 2u ? rt_shelved(w) : SHELF;
    *glow = 0;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_black(k) ? 7u : key_place(k);
        if (p < RT_N) {
            *glow |= 1u << k;
            m |= (uint32_t)(p == rt.sel) << k;
        } else if (p >= 8u && p < 8u + SHELF && w < 2u) {
            *glow |= (uint32_t)(rt_shelf(w, p - 8u)[0] != 0) << k;
            m |= (uint32_t)(p - 8u == at) << k;
        }
    }
    return m;
}
static void rites_knob(uint32_t slot, int32_t s)
{
    uint32_t r = rt.sel;
    if (slot == 0u) {
        rt_open((uint32_t)clamp((int32_t)r + s, 0, RT_N - 1));
    } else if (slot == 1u) {
        rt.opt[r] = (uint8_t)clamp((int32_t)rt.opt[r] + s, 0, RT_OPTS[r] - 1);
        rt.digging = 0;
        rt.say[0] = 0;
    } else if (slot == 2u && r == RT_SUMMON) {
        rt.keep = s > 0;
    } else if (slot == 2u && r == RT_BURY) {
        bury.way = 0;
        bury.deep = (uint8_t)clamp((int32_t)bury.deep + s, 0, 100);
        rt.say[0] = 0;
    } else if (slot >= 2u && r == RT_DIG) {             /* heard as it turns */
        if (slot == 2u)
            rt.hits = (uint8_t)((uint32_t)(clamp((int32_t)rt_hits() + s, 1, 16) + 11) % 16u);
        else
            rt.shift = (uint8_t)clamp((int32_t)rt.shift + s, 0, 15);
        rt_perform();
    }
    ui.force = 1;
}
static void rites_act(void)                             /* OCT+ */
{
    ui.force = 1;
    if (rt_what() < 2u)
        rt_shelve(rt_what());
    else
        rt_perform();
}
static const char *rites_act_name(void)
{
    static const char *const A[RT_N] = {"KEEP", "DRAW", "DIG", "KEEP", "GIVE", "BEGIN", "CHANGE"};
    return rt_what() < 2u && rt_shelved(rt_what()) < SHELF ? "FORGET" : A[rt.sel];
}
