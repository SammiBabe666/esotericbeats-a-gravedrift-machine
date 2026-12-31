# Esoteric Beats

**A gothic drum and bass machine for the M-VAVE FM-1, by [Nola Drift](https://noladrift.com/).** A GRAVEDRIFT machine: GRAVEDRIFT is
the cathedral, Esoteric Beats is the crypt underneath it.

![Six of its screens](docs/screens.png)

**[Install it on your FM-1](https://sammibabe666.github.io/esotericbeats-a-gravedrift-machine/webapp/installer/)** · **[Play it in your browser](https://sammibabe666.github.io/esotericbeats-a-gravedrift-machine/webapp/emu/)** · **[Web editor](https://sammibabe666.github.io/esotericbeats-a-gravedrift-machine/webapp/editor/)**

It runs on Nola Drift's own FM-1.

**Where it comes from.** Three firmwares came before it, and it would not exist without them:

1. **[Felucca](https://github.com/hugelton/Felucca)** by Leo Kuroshita / [Hügelton Instruments](https://hugelton.com): the open firmware for the FM-1 that everything here is built on.
2. **[GHOULBOX](https://github.com/jasonpersinger/ghoulbox-fm1-dungeon-synth)** by Jason Persinger: the dungeon synth made from Felucca. [His page](https://ghoulbox.messy.quest/) · [support him on Ko-fi](https://ko-fi.com/ghoulbox)
3. **[GRAVEDRIFT](https://github.com/SammiBabe666/gravedrift)** by Nola Drift: made from GHOULBOX, and Esoteric Beats' sister.

## Your first beat

1. Tap **HOME** until you see seven coffins.
2. Press the white key furthest left. A beat and a bass line rise. Press it again for another.
3. Tap **PLAY**. Tap it again to stop.
4. Tap **LFO** and turn **KNOB 1** up. The bass ducks under every kick.
5. Keep one you like: press **PLAY** to stop, tap **SEQ** until BANKS shows, turn **KNOB 2** to a place, then press **OCT+** to save it.

## What is in it

- **Six kits, 27 hits each**, one on every key: IRON CHAPEL, THE GRAVE, MIDNIGHT JAZZ, CASKET ROCK, THE SIEGE and CATHEDRAL. Every
  key keeps its job in every kit, so a beat still works when you change kits.
- **Ten basses**, eight of them real instruments: THE LONG BOW, SMOKE UPRIGHT, SHIVER, DEAD PIANO, THORN, GRAVE BRASS, EARTH THROAT,
  KETTLE, and the synths GRAVE SUB and WRAITH.
- **The Rites**, seven ways to get a beat going: SUMMON, OMEN, GRAVEDIGGER, FAMILIAR, LAST RITES, BURY and MUTATE.
- **64 patterns** in 4 banks, songs, SEANCE, HAUNT, HAND and BLOOM, from [GRAVEDRIFT](https://github.com/SammiBabe666/gravedrift).
- **PUMP and WOBBLE:** the LFO button. On a drum kit, the kick pushes the bass down; on a bass, it wobbles in time.
- **The Crypt:** a screen of its own, in bone and blood, and more colours in the menu.

## A count-in before you record

Four clicks (or eight) before recording starts, so you can get your hands ready. It is off until you turn it on:

1. Hold **HOME** for the menu, turn ALGORITHM to the **AUDIO** tab, and turn PRESETS to **COUNT-IN**.
2. Turn **KNOB 1** right, for 1 BAR or 2 BARS. Tap HOME to leave.
3. Stopped, tap **REC**. The screen counts 4 3 2 1, and recording starts after the 1. PLAY stops it.

It only counts when the track is set to record: PLAY alone starts at once. On a bass, SEQ › STEP is where REC lets you write steps, so press PLAY after it for
the count. It counts whatever CLK (HOME › CLOCK) says; if another machine leads and you press start there, it begins at once.

## Several notes on a step of a bass

A bass plays one note at a time, so a step keeps only the last key you hold, and the screen says ONE NOTE ONLY. For more than one:

1. Tap **HOME** first. (On STEP, EDIT clears the step.)
2. Tap **EDIT** until VOICE shows, once or twice.
3. Turn **KNOB 1** left, to **POLY**.
4. Go back to SEQ › STEP and hold your keys again.

Turn KNOB 1 back to **LEG** for the bass as it was. Drums stack as they are.

## The seven Rites

The first seven white keys are the coffins. Press one to open it, and again to perform its rite. OCT- takes the last one back.

| Key | Rite | |
|---|---|---|
| 1 | SUMMON | a new beat and bass; KNOB 2 sets the mood, OCT+ keeps it on the shelf |
| 2 | OMEN | draw a card, and your beat meets its fate |
| 3 | GRAVEDIGGER | one drum, spread evenly |
| 4 | FAMILIAR | a bass line that listens to your kick |
| 5 | LAST RITES | a fill, so the loop turns around |
| 6 | BURY | your beat sinks or rises, small sounds first |
| 7 | MUTATE | your own beat, a little or a lot changed |

## Installing it

1. **Save a backup first**, in the editor of the firmware you have now. Esoteric Beats keeps its music in the same places as GRAVEDRIFT, GHOULBOX and
   Felucca, so it can write over yours.
2. Open the [installer](https://sammibabe666.github.io/esotericbeats-a-gravedrift-machine/webapp/installer/) in Chrome or Edge, plug the FM-1 straight into the computer and press Install.
3. Leave the cable in until it reaches 100%.

It accepts both memory chips the FM-1 has shipped with, so saving works on units sold since autumn 2026 too. Its identity is **FM-1_66614501**.

**To leave it**, install another firmware from its own page, or go back to M-VAVE's official V15 at the bottom of the [installer](https://sammibabe666.github.io/esotericbeats-a-gravedrift-machine/webapp/installer/). Then load your
backup.

## Building it

See [BUILDING.md](BUILDING.md). The kits: `tools/gen_kits.py`, `firmware/src/eng_drum.c`. The basses: `firmware/src/eng_bass.c`. The Rites: `firmware/src/rites.c`,
`firmware/src/bury.c`, `tools/gen_rites.py`. PUMP: `firmware/src/pump.c`. The look: `firmware/src/crypt.c`. The rest is GRAVEDRIFT's; its readme is in
[docs/GRAVEDRIFT-README.md](docs/GRAVEDRIFT-README.md).

## Credits and licence

Esoteric Beats is by **Nola Drift**, from her GRAVEDRIFT, which is made from **GHOULBOX by Jason Persinger**, built on **Felucca by Leo Kuroshita / Hügelton
Instruments**. The browser version follows **[X0X](https://github.com/charlesvestal/fm1-x0x) by charlesvestal**, another Felucca firmware. The drums and the recorded
basses are made from CC0 recordings by Versilian Studios (VCSL and VSCO-2 Community Edition). Everyone else whose work is inside is in [LICENSING.md](LICENSING.md)
and on the machine itself, under MENU › SYSTEM › ABOUT. Please bring problems with Esoteric Beats here, not to them.

GPL-3.0-only, see [LICENSE](LICENSE) and [LICENSING.md](LICENSING.md). Unofficial: not affiliated with or endorsed by them or M-VAVE. The
Nola Drift logo is not part of the licence.
