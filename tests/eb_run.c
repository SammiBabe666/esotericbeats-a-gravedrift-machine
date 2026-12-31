/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Nola Drift */
/* The whole machine on a computer, driven by words: eb_run DIR < script. A line each:
 *   ms N | tap BUTTON [N times] | down BUTTON | up BUTTON | key K [ms] | knob ROLE N | shot NAME | rec NAME | stop | midi A B C | set TRACK ENGINE PRESET
 *   step TRACK STEP NOTE [vel] */
#include "../web/emu/felucca_web.c"
#include <strings.h>
static FILE *rf;
static float pk;
static void run(uint32_t ms)
{
    uint32_t n = ms * 441u / 10u, i;
    while (n) {
        uint32_t m = n > 128u ? 128u : n;
        web_render(m);
        for (i = 0; i < m; i++) {
            float s[2] = {out_l[i], out_r[i]};
            if (rf) fwrite(s, sizeof s, 1, rf);
            pk = s[0] > pk ? s[0] : s[0] < -pk ? -s[0] : pk;
        }
        n -= m;
    }
}
static uint32_t held;
static uint32_t btn(const char *s) { uint32_t b; for (b = 0; b < NB && strcasecmp(s, B_NAME[b]); b++) ; if (b == NB) { printf("no button %s\n", s); exit(2); } return 1u << b; }
int main(int argc, char **argv)
{
    char l[200], c[40], a[60], p[300];
    int x, y, z, w;
    web_nor_erase();
    web_boot();
    run(20);
    while (fgets(l, sizeof l, stdin)) {
        x = y = z = 0; w = 0; a[0] = 0;
        if (sscanf(l, "%39s", c) != 1 || c[0] == '#') continue;
        if (!strcmp(c, "ms")) { sscanf(l, "%*s %d", &x); run((uint32_t)x); }
        else if (!strcmp(c, "tap")) { sscanf(l, "%*s %59s %d", a, &x); if (x < 1) x = 1; while (x--) { web_buttons(held | btn(a)); run(60); web_buttons(held); run(120); } }
        else if (!strcmp(c, "down")) { sscanf(l, "%*s %59s", a); held |= btn(a); web_buttons(held); run(40); }
        else if (!strcmp(c, "up")) { sscanf(l, "%*s %59s", a); held &= ~btn(a); web_buttons(held); run(60); }
        else if (!strcmp(c, "key")) { y = 60; sscanf(l, "%*s %d %d", &x, &y); web_keys(1u << x); run((uint32_t)y); web_keys(0); run(40); }
        else if (!strcmp(c, "knob")) { sscanf(l, "%*s %d %d", &x, &y); for (z = 0; z < (y < 0 ? -y : y); z++) { web_enc((uint32_t)x, y < 0 ? -1 : 1); run(30); } }
        else if (!strcmp(c, "keys")) { sscanf(l, "%*s %d", &x); web_keys((uint32_t)x); run(60); }   /* a mask, held */
        else if (!strcmp(c, "midi")) { sscanf(l, "%*s %d %d %d", &x, &y, &z); web_midi((uint32_t)x, (uint32_t)y, (uint32_t)z); run(5); }
        else if (!strcmp(c, "set")) { sscanf(l, "%*s %d %d %d", &x, &y, &z); set_engine_of(&trk[x], (uint32_t)y); apply_preset_to(&trk[x], (uint32_t)z); run(40); }
        else if (!strcmp(c, "step")) { w = 96; sscanf(l, "%*s %d %d %d %d", &x, &y, &z, &w); { step_t *s = &trk[x].step[y]; s->time = ST_NOTE; if (s->n < 4u) s->note[s->n++] = (uint8_t)z; s->vel = (uint8_t)w; trk[x].seq_active = 1; } }
        else if (!strcmp(c, "rec")) { sscanf(l, "%*s %59s", a); snprintf(p, sizeof p, "%s/%s.f32", argv[1], a); rf = fopen(p, "wb"); }
        else if (!strcmp(c, "stop")) { fclose(rf); rf = 0; }
        else if (!strcmp(c, "shot")) {
            FILE *f;
            sscanf(l, "%*s %59s", a);
            snprintf(p, sizeof p, "%s/%s.ppm", argv[1], a);
            f = fopen(p, "wb");
            fprintf(f, "P6 240 240 255\n");
            for (x = 0; x < 240 * 240; x++) {
                uint16_t v = (uint16_t)(web_fb[x] >> 8 | web_fb[x] << 8);
                uint8_t o[3] = {(uint8_t)((v >> 11) * 255 / 31), (uint8_t)((v >> 5 & 63) * 255 / 63), (uint8_t)((v & 31) * 255 / 31)};
                fwrite(o, 3, 1, f);
            }
            fclose(f);
        } else { printf("? %s", l); return 2; }
    }
    printf("loudest %.2f, playing %u, page %u\n", pk, song.playing, ui.home);
    return 0;
}
