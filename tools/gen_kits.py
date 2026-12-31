#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Nola Drift
"""Esoteric Beats: the six kits, 27 hits each, as tables for firmware/src/eng_drum.c.
A hit is up to HIT_LAYERS layers (a recording, a falling tone, noise, struck partials, or metal), mixed, then driven, crushed or
darkened. The recordings are in assets/kits (CC0, Versilian Studios VCSL). The recipes are at the bottom; order: the
16 white keys from the left, then the 11 black ones. Every kit keeps the same job on the same key.
  gen_kits.py OUT.h"""
import json
import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from sampleio import IMA_IDX, IMA_STEP, ima_encode, read_any_wav  # noqa: E402

ASSETS = Path(__file__).resolve().parents[1] / "assets" / "kits"
FS, CTL, SR = 44100, 32, 22050      # the FM-1's rate and control block; the rate the recipes were made at
SMP, SIN, SQR, NOI, MOD, MTL = range(6)
rng = np.random.default_rng(666)


def decode(b, n):
    p = i = 0
    o = []
    for byte in b:
        for c in (byte & 15, byte >> 4):
            st = IMA_STEP[i]
            d = (st >> 3) + (st if c & 4 else 0) + (st >> 1 if c & 2 else 0) + (st >> 2 if c & 1 else 0)
            p = max(-32768, min(32767, p - d if c & 8 else p + d))
            i = max(0, min(88, i + IMA_IDX[c & 7]))
            o.append(p)
    return np.array(o[:n]) / 32768


class Bank:
    def __init__(self):
        self.names, self.data, self.meta, self.pcm = [], bytearray(), [], {}

    def get(self, name):
        if name not in self.names:
            sr, x = read_any_wav(ASSETS / f"{name}.wav")
            b = ima_encode([int(v * 32767) for v in x], 0)[0]
            self.names.append(name)
            self.meta.append((len(self.data), len(x), sr))
            self.data += b
            self.pcm[name] = decode(b, len(x))
        return self.names.index(name)


bank = Bank()


def butter2(kind, f, fs):
    """a second-order Butterworth: b0, a1, a2 (b1 = +-2 b0, b2 = b0)"""
    w = math.tan(math.pi * min(max(f, 20), fs / 2 * .95) / fs)
    n = 1 / (1 + math.sqrt(2) * w + w * w)
    return (w * w * n if kind == "low" else n), 2 * (w * w - 1) * n, (1 - math.sqrt(2) * w + w * w) * n


def filt(x, kind, f):
    b0, a1, a2 = butter2(kind, f, SR)
    s = 1 if kind == "low" else -1
    y, z1, z2 = np.zeros(len(x)), 0.0, 0.0
    for i, v in enumerate(x):
        o = b0 * v + z1
        z1 = 2 * s * b0 * v - a1 * o + z2
        z2 = b0 * v - a2 * o
        y[i] = o
    return y


def env(n, dec):
    return np.exp(-np.arange(n) / SR / max(dec, 1e-3) * 4.6)


class Layer:
    """kind, its numbers, its gain, and the sound itself (at SR) that the gains are measured on"""
    def __init__(self, kind, x, g, **k):
        self.kind, self.g, self.k, self.at = kind, g, k, 0.0
        self.x = x * g

    def __mul__(self, f):
        self.g *= f
        self.x = self.x * f
        return self


class Hit:
    def __init__(self, layers, drv=0, lp=0, crush=0):
        self.layers, self.drv, self.lp, self.crush, self.out = layers, drv, lp, crush, 1.0
        n = max(len(q.x) + int(q.at * SR) for q in layers)
        o = np.zeros(n)
        for q in layers:
            i = int(q.at * SR)
            o[i:i + len(q.x)] += q.x
        if drv:
            o = np.tanh(o * (1 + drv)) / math.tanh(1 + drv)
        if crush:
            o = np.round(np.repeat(o[::crush], crush)[:len(o)] * 24) / 24
        if lp:
            o = filt(o, "low", lp)
        k = min(200, len(o))
        o[-k:] *= np.linspace(1, 0, k)
        self.out = 1 / (np.abs(o).max() + 1e-9)
        self.x = o * self.out

    def __mul__(self, f):
        self.out *= f
        self.x = self.x * f
        return self


def smp(n, pit=0, dec=None, hp=0, lp=0, g=1., rev=0, keep=0):
    if rev:
        n += "-reversed"
    i = bank.get(n)
    sr = bank.meta[i][2]
    pcm = bank.pcm[n]
    r = 2 ** (pit / 12) * sr / SR
    x = np.interp(np.arange(0, len(pcm) - 1, r), np.arange(len(pcm)), pcm)
    if keep:
        x = x[:int(keep * SR)]
    if dec:
        x = x * env(len(x), dec)
    if hp:
        x = filt(x, "high", hp)
    if lp:
        x = filt(x, "low", lp)
    return Layer(SMP, x, g / (np.abs(x).max() + 1e-9), smp=i, step=2 ** (pit / 12) * sr / FS, dec=dec or 0, hp=hp, lp=lp,
                 len=keep)


def sine(f0, f1, tau, dec, g=1., click=0, sq=0):
    n = int(dec * 1.2 * SR)
    t = np.arange(n) / SR
    x = np.sin(2 * np.pi * np.cumsum(f1 + (f0 - f1) * np.exp(-t / tau)) / SR) * env(n, dec)
    if sq:                                              # a plain square: full level until it ends
        x, g = np.sign(x), 1.
    if click:
        x[:60] += click * rng.uniform(-1, 1, 60) * np.linspace(1, 0, 60)
    return Layer(SQR if sq else SIN, x, g, f0=f0, f1=f1, tau=tau, dec=dec, click=click, flat=sq)


def noi(lo, hi, dec, g=1., att=0):
    n = int((dec * 1.2 + att) * SR)
    x = filt(filt(rng.uniform(-1, 1, n), "high", lo), "low", hi)
    e = env(n, dec)
    if att:
        e = np.concatenate([np.linspace(0, 1, int(att * SR)) ** 2, e])[:n]
    x = x * e
    return Layer(NOI, x, g / np.abs(x).max(), hp=lo, lp=hi, dec=dec, att=att)


def mod(freqs, decs, g=1., click=.4):
    n = int(max(decs) * 1.2 * SR)
    t = np.arange(n) / SR
    x = sum(np.sin(2 * np.pi * f * t + i) * env(n, d) / (1 + .35 * i) for i, (f, d) in enumerate(zip(freqs, decs)))
    x[:40] += click * rng.uniform(-1, 1, 40) * np.linspace(1, 0, 40) * 2
    return Layer(MOD, x, g / np.abs(x).max(), fr=freqs, de=decs, click=click * 2, dec=max(decs))


def mt(f, dec, g=1., hp=5000):
    n = int(dec * 1.2 * SR)
    t = np.arange(n) / SR
    x = filt(sum(np.sign(np.sin(2 * np.pi * f * r * t)) for r in METAL), "high", hp) * env(n, dec)
    return Layer(MTL, x, g / np.abs(x).max(), f0=f, hp=hp, dec=dec)


METAL = (1, 1.34, 1.47, 1.79, 2.19, 2.63)


def mix(*a, drv=0, lp=0, crush=0, at=None):
    for q, s in zip(a, at or [0] * len(a)):
        q.at = s
    return Hit(list(a), drv, lp, crush)


def stone(f, d=.09, g=1.):
    return mod([f, f * 1.58, f * 2.36, f * 3.41, f * 4.9], [d, d * .7, d * .5, d * .35, d * .2], g, 1.)


def brush(d, g=1., a=.01):
    return noi(1800, 8500, d, g, a)


def level(h):
    """evened out by loudness; the soft ones stay soft -> the gain into the last soft clip"""
    n = min(len(h.x), int(.18 * SR))
    r = math.sqrt((h.x[:n] ** 2).mean())
    pk = np.abs(h.x).max()
    return min(.2 / r * (pk if pk < .99 else 1), .95 / pk)


K = {}
K['IRON CHAPEL'] = [
 ('PRESS', mix(sine(190,46,.03,.32,1,.8), smp('bd',-2,.2,g=.5), drv=2.5)), ('FURNACE', mix(sine(120,36,.05,.6), smp('bdl',-3,.4,g=.5), drv=3.5, lp=3500)),
 ('RIVET', mix(smp('sn1',-1), smp('br1',3,.15,g=.6), noi(1200,9000,.16,.5), drv=2)), ('PLATE', mix(smp('sn2',-5), smp('slap',-6,g=.7), drv=3.5, crush=2)),
 ('PIPE', mix(smp('br2',5,.12), smp('rim',2,.1,g=.5), drv=1)), ('PISTON', mix(smp('clp',-3), smp('slap',0,g=.7), noi(800,6000,.1,.5), drv=2)),
 ('STEAM', noi(6000,10500,.045)), ('EXHAUST', mix(noi(4500,10500,.35), mt(420,.3,.4))),
 ('BOILER', mix(smp('tl',-6), smp('br1',-9,.3,g=.4), drv=2)), ('TANK', mix(smp('tl',-1), smp('br1',-5,.3,g=.4), drv=2)), ('DRUM OIL', mix(smp('th',1), smp('br1',0,.25,g=.4), drv=2)),
 ('SHEET', mix(smp('cr',-3), smp('br1',-2,g=.4), drv=2.5)), ('CHAIN', mix(smp('tmb',-5), smp('br2',9,.1,g=.5), drv=1)), ('ANVIL', smp('anv')),
 ('COLLAPSE', mix(smp('bdl',-5), smp('gong',-5,.8,g=.7), smp('br1',-12,g=.6), drv=3)), ('SHUTDOWN', mix(sine(300,28,.25,1.,1), noi(200,3000,.7,.5), drv=2)),
 ('SOFT PRESS', mix(sine(110,44,.03,.2), lp=900)*.55), ('SCRAPE', smp('gui',-5,.1,hp=900)*.5), ('RATCHET', mix(smp('rat',-4), drv=1)), ('GRIT', mix(smp('shk',-4), crush=2)*.8),
 ('VALVE', mix(smp('hp',-4), drv=1)*.8), ('SPARK', mix(smp('clv',9), mt(900,.03,.5))), ('HAMMER', mix(smp('anv',-7,.25), smp('br1',-4,.2), drv=2)), ('SAW', mix(mt(170,.22,1,900), noi(2000,9000,.15,.4), drv=2, crush=3)),
 ('ALARM', mix(sine(660,640,.1,.18, sq=1), lp=3000, crush=3)*.7), ('GEARS', mix(smp('rat',5), smp('rat',-9,g=.6), at=[0,.07], drv=1)), ('SHORT OUT', mix(noi(300,9000,.09), sine(90,55,.05,.12,.8, sq=1), drv=3, crush=4))]
K['THE GRAVE'] = [
 ('SPADE', mix(smp('caj',-4), sine(130,48,.03,.28), drv=.8)), ('OPEN EARTH', mix(smp('bdl',-4,.6), noi(80,500,.25,.5), drv=.8)),
 ('COFFIN LID', mix(smp('caj3',-3), smp('slap',-9,.12,g=.7), noi(900,5000,.09,.35))), ('STONE CRACK', mix(stone(420,.1), smp('slap',-3,g=.7), noi(1500,9000,.07,.5), drv=1)),
 ('BONE', mix(smp('clv',-5), smp('wd',-3,g=.6))), ('COFFIN KNOCK', mix(smp('caj3',-6,.12), smp('caj3',-6,.12,g=.8), smp('log',-5,.1,g=.35), at=[0,.11,0])),
 ('DRY LEAF', mix(smp('shk',7,.05,hp=4000), noi(5000,10000,.03,.4))), ('DUST', noi(3500,9000,.28,1,.012)),
 ('CRYPT DOOR', mix(smp('frm',-7), smp('log',-12,g=.5), drv=.6)), ('VAULT', mix(smp('frm',-2), smp('log',-7,g=.5), drv=.6)), ('HOLLOW', mix(smp('frm',4), smp('log',0,g=.5), drv=.6)),
 ('IRON GATE', mix(smp('cr',-7,.9,g=.6), smp('br1',-7,g=.7))), ('LANTERN', mix(smp('rb',5,.35), smp('br2',12,.1,g=.3))), ('DEATH KNELL', smp('bell',-2)),
 ('TOMB SHUT', mix(stone(75,.4), smp('bdl',-7), noi(60,900,.3,.6), drv=1.5)), ('LAST BELL', mix(smp('bell',-10), smp('gong',-7,g=.4))),
 ('FOOTSTEP', mix(noi(150,1400,.07), smp('caj',-9,.08,g=.5), lp=1800)*.6), ('FINGERNAIL', smp('gui',4,.06,hp=1500)*.5), ('RATTLE', mix(smp('rat',2,g=.6), smp('clv',-1), smp('clv',-3), smp('clv',1), at=[0,.03,.09,.14])), ('GRAVE DIRT', mix(noi(1200,7000,.1,1,.02), smp('shk',-7,g=.6))),
 ('LATCH', mix(smp('hp',-7), smp('wd',7,g=.4))*.8), ('PEBBLE', stone(1500,.03)), ('STONE KNOCK', stone(560,.07)), ('SLAB', mix(stone(210,.16), smp('caj3',-9,g=.4))),
 ('RIB', mix(smp('log',7,.1), smp('clv',-9,g=.5))), ('NAIL IN', mix(smp('anv',7,.07), smp('caj3',0,g=.7))), ('ROOT SNAP', mix(smp('wd',-7), smp('slap',5,g=.8), at=[0,.02]))]
K['MIDNIGHT JAZZ'] = [
 ('KICK', mix(smp('bd',2,.18), lp=2600)), ('BIG KICK', mix(smp('bdl',2,.4), lp=2000)), ('SNARE', smp('sn1',1)), ('BRUSH SLAP', mix(brush(.11), smp('sn1',0,.08,g=.35))),
 ('CROSS STICK', smp('xst')), ('FINGER SNAP', mix(smp('clp',7,.04,hp=1300), stone(1900,.03,.5))), ('HAT', smp('hc')*.8), ('OPEN HAT', smp('ho')*.8),
 ('FLOOR TOM', smp('tl',-2)), ('RACK TOM', smp('th',-1)), ('HIGH TOM', smp('th',5)), ('CRASH', smp('cr',2,1.)), ('RIDE', smp('rd')), ('RIDE BELL', smp('rb')),
 ('MALLET SWELL', mix(smp('cr',-2,rev=1)*.7, smp('bdl',0,.5,g=.5), at=[0,1.3])), ('TIN CAN', mix(smp('br2',10,.1), smp('wd',2,g=.6))),
 ('FEATHER KICK', mix(smp('bd',1,.12), lp=700)*.5), ('GHOST', mix(smp('sn1',2,.06), lp=5000)*.4), ('PRESS ROLL', smp('roll',1)*.8), ('SHAKER', smp('shk',3)*.8),
 ('FOOT HAT', smp('hp')*.8), ('RIM CLICK', smp('rim',5,.05)), ('BRUSH SWEEP', brush(.18,1,.12)*.55), ('BRUSH TAP', brush(.04)*.6), ('RIM SHOT', smp('rim',1)), ('WOOD BLOCK', smp('wd')), ('CONGA', smp('frm',11,.2))]
K['CASKET ROCK'] = [
 ('ROCK KICK', mix(smp('bd',-1), sine(120,55,.02,.22,.6,.6), drv=1.2)), ('METAL KICK', mix(smp('bd',4,.12), sine(210,58,.012,.16,.8,1.4), smp('wd',2,.02,g=.6), drv=2)),
 ('ROCK SNARE', mix(smp('sn2'), smp('sn1',-3,g=.5), drv=1.2)), ('BLAST SNARE', mix(smp('sn1',4,.12), smp('rim',3,.1,g=.7), drv=1.5)),
 ('RIM', smp('rim')), ('GANG CLAP', mix(smp('clp'), smp('clp',-3), smp('clp',2), at=[0,.012,.024], drv=1)), ('TIGHT HAT', mix(smp('hc',-1), drv=.8)), ('SLOSH HAT', mix(smp('ho',-1), drv=1.5)),
 ('FLOOR TOM', mix(smp('tl',-4), sine(95,68,.05,.4,.5), drv=1.2)), ('LOW TOM', mix(smp('tl',1), sine(130,98,.05,.3,.4), drv=1.2)), ('HIGH TOM', mix(smp('th',2), drv=1.2)),
 ('CRASH', mix(smp('cr'), drv=1)), ('RIDE', mix(smp('rd',-1), drv=.8)), ('METAL BELL', mix(smp('rb',-1), drv=1.2)), ('CHINA', mix(smp('cr',5,.6), noi(2500,10000,.4,.5), drv=3)), ('DOOM HIT', mix(smp('bdl',-4), smp('cr',-5), smp('gong',-7,g=.7), drv=2)),
 ('SOFT KICK', mix(smp('bd',-1,.15), lp=900)*.6), ('GHOST', mix(smp('sn2',1,.06), lp=5500)*.45), ('SNARE ROLL', mix(smp('roll',-2), drv=1)), ('TAMBOURINE', smp('tmb')*.8),
 ('FOOT HAT', smp('hp',-2)*.8), ('STICKS', smp('clv',-7)), ('FLAM', mix(smp('sn2',0,g=.45), smp('sn2'), at=[0,.028], drv=1.2)), ('SPLASH', smp('cr',9,.3)), ('CHOKE', mix(smp('cr',1,.12), drv=1)), ('COWBELL', mix(smp('br2',2,.12), mt(300,.1,.3,300), drv=1)), ('STACK', mix(smp('cr',7,.09), smp('hc',-5), drv=3))]
K['THE SIEGE'] = [
 ('WAR DRUM', mix(smp('tab',2,.35), smp('bdl',3,.25,g=.6), sine(120,50,.03,.3,.5), drv=.8)), ('SIEGE DRUM', mix(smp('nk',-9), smp('bdl',-4,.6,g=.8), smp('tab',-5,g=.6), drv=1.2)),
 ('TABOR', mix(smp('dm',4,.2), noi(1800,7500,.13,.55), smp('dk',2,g=.5), drv=.8)), ('FIELD DRUM', mix(smp('tab',5,.25), noi(1100,5200,.2,.6), smp('dk',-5,g=.6), drv=1)),
 ('HILT', mix(smp('clv',-7), smp('anv',14,.06,g=.35))), ('SHIELD WALL', mix(smp('caj3',-2,.12), smp('br1',-3,.12,g=.7), smp('slap',-5,g=.6), smp('caj3',2,.1,g=.8), at=[0,.012,.022,.034], drv=1)),
 ('CHAINMAIL', mix(mt(610,.035,1,6000), smp('tmb',2,.04,hp=4000,g=.6))), ('TORCH', mix(noi(2200,9500,.26,1,.006), mod([3300],[.012],.6), mod([2500],[.012],.5), mod([3900],[.01],.45), at=[0,.055,.12,.17])),
 ('LOW NAKER', smp('nk',-5,.45)), ('MID NAKER', smp('nk',0,.4)), ('HIGH NAKER', mix(smp('nk',6,.3), smp('dk',4,g=.25))),
 ('SWORDS CROSS', mix(smp('anv',4,.5), smp('br2',9,.2,g=.6), smp('cr',4,.6,g=.35), at=[0,.018,.018], drv=.8)), ('WHETSTONE', mix(noi(3800,10000,.12,1,.05), mt(870,.17,.35,6500))), ('HELMET', mix(smp('br2',-2,.16), smp('anv',-6,.09,g=.6), smp('caj3',-3,.06,g=.5), drv=.8)),
 ('BATTERING RAM', mix(smp('bdl',-8), smp('caj',-9,g=.8), smp('nk',-12,g=.6), noi(80,1500,.22,.5), drv=1.6)), ('PORTCULLIS', mix(smp('rat',-7), smp('rat',-8), smp('rat',-10), smp('br1',-10,.45), smp('bdl',-6,.6), at=[0,.13,.27,.46,.46], drv=1.5)),
 ('SOFT DRUM', mix(smp('dm',-3,.16), lp=700)*.6), ('DRUM TAP', mix(smp('dk',-2,.05), smp('tab',7,.05,g=.5), lp=4500)*.45), ('MARCH ROLL', mix(*[mix_l for mix_l in [smp('tab',5+(i%2),.07,g=.5+.1*i) for i in range(5)]], noi(1300,6000,.3,.3,.18), at=[0,.062,.124,.186,.248,0], drv=1)),
 ('BONE DICE', mix(smp('clv',2), smp('clv',5,g=.7), smp('clv',-1,g=.8), smp('shk',4,g=.4), at=[0,.035,.085,0])*.8),
 ('BUCKLE', mix(smp('br2',14,.035), smp('shk',7,.03,g=.6))*.8), ('GOBLET TAP', smp('dk',3)), ('HOOVES', mix(smp('wd',-9), smp('caj3',4,.06,g=.7), smp('wd',-7), smp('caj3',7,.06,g=.6), at=[0,0,.105,.105])), ('HORSESHOE', mix(smp('anv',9,.08), smp('br2',4,.05,g=.4))),
 ('GOBLET DRUM', smp('dm',0)), ('ARROW', mix(noi(1800,9000,.05,.7,.12), smp('caj3',8,.07), smp('dk',9,g=.5), at=[0,.15,.15])), ('GALLOWS', mix(smp('gui',-9), smp('caj3',-7), smp('bdl',2,.15,g=.7), at=[0,.12,.12]))]
K['CATHEDRAL'] = [
 ('NAVE KICK', mix(smp('bdl',-1), sine(90,42,.04,.4,.5))), ('CRYPT KICK', mix(smp('bdl',-7), drv=1)), ('PROCESSION', smp('rope')), ('FUNERAL SNARE', mix(smp('rope',-5), lp=5000)),
 ('PEW', mix(smp('caj3',2), smp('wd',-5,g=.4))), ('CONGREGATION', mix(smp('clp',-2), smp('clp',1), smp('clp',-5), smp('clp',3), at=[0,.018,.031,.05])), ('CENSER', mix(smp('tmb',9,.05,hp=5000))*.8), ('CENSER SWING', smp('tmb',4)*.8),
 ('LOW FRAME', smp('frm',-7)), ('MID FRAME', smp('frm',-2)), ('HIGH FRAME', smp('frm',5)), ('HOLY CRASH', smp('cr',-2)), ('ALTAR BELL', mod([1420,2890,4620,6900],[.6,.4,.25,.15],1,.3)), ('CHAPEL BELL', smp('bell',5)),
 ('GREAT DOOR', mix(smp('bdl',-9), smp('caj',-12,g=.7), noi(60,1200,.35,.4), drv=1)), ('GREAT BELL', smp('bell',-7)),
 ('SOFT STEP', mix(smp('frm',-9,.12), lp=700)*.6), ('GHOST', mix(smp('rope',0,.06), lp=5000)*.4), ('ROPE ROLL', smp('roll',-6)*.9), ('CHAIN', smp('tmb',-7)*.7),
 ('HYMNAL SHUT', mix(smp('caj3',5,.05), smp('hp',-9,g=.5))*.8), ('ROSARY', smp('clv',4,.05)), ('KNEELER', mix(smp('caj',-7,.12), smp('wd',-9,g=.5))), ('IRON RING', mix(smp('br2',-3), smp('anv',-12,.3,g=.3))),
 ('GONG', smp('gong')), ('GLASS PANE', mod([1100,1830,3270,5200],[.3,.25,.16,.1],1,1)), ('CANDLE OUT', noi(500,3500,.08,.6,.015))]



def basses():
    """the eight recorded basses (assets/kits/bass/samples.json) into the same data: off, samples, loop, the decoder's state there, root"""
    out = []
    for s in json.loads((ASSETS / "bass" / "samples.json").read_text()):
        z = s["zones"][0]
        sr, x = read_any_wav(ASSETS / "bass" / z["file"])
        assert sr == 11025
        ls, le = z.get("loop", (0, 0))
        b, (p, i) = ima_encode([int(v * 32767) for v in x], ls)
        out.append((len(bank.data), len(x), ls, le, round((z["root"] + 24 - 24) * 16), p if le else 0, i if le else 0))
        bank.data += b
    return out


HIT_LAYERS = 6
q = lambda v, b: int(round(v * (1 << b)))
DEC = lambda d: 0 if not d else min(65535, q(math.exp(-4.6 * CTL / FS / max(d, 1e-3)), 16))   # per control block


def emit(out):
    fil, lay, hits, par = [], [], [], []

    def biq(kind, f):
        if not f:
            return 255
        c = tuple(q(v, 28) for v in butter2(kind, f, FS))
        if c not in fil:
            fil.append(c)
        return fil.index(c)
    names = []
    for kit, hs in K.items():
        assert len(hs) == 27, kit
        for name, h in hs:
            if isinstance(h, Layer):
                x = h.x                                 # (one layer alone keeps its own level)
                h = mix(h)
                h.x, h.out = x, 1.0
            assert len(h.layers) <= HIT_LAYERS and len(name) <= 14, (kit, name)
            hits.append((len(lay), len(h.layers), q((1 + h.drv) if h.drv else 0, 12), q(h.out * level(h) * (1 / math.tanh(1 + h.drv) if h.drv else 1), 12),
                         biq("low", h.lp), h.crush * 2))
            names.append(name)
            for y in h.layers:
                k, d = y.k, dict(a=0, b=0, tau=0, att=0, click=0, smp=0, len=0)
                g = y.g
                if y.kind == SMP:
                    d.update(smp=k["smp"], a=q(k["step"], 16), len=int(k["len"] * FS / CTL))
                elif y.kind in (SIN, SQR):
                    d.update(a=int(k["f0"] / FS * 2 ** 32), b=int(k["f1"] / FS * 2 ** 32), tau=q(math.exp(-CTL / FS / k["tau"]), 16),
                             click=q(k["click"] , 12))
                elif y.kind == NOI:
                    g *= math.sqrt(2)                      # the same band out of noise twice as wide
                    d.update(att=int(k["att"] * FS / CTL))
                elif y.kind == MOD:
                    d.update(a=len(par), b=len(k["fr"]), click=q(k["click"], 12))
                    par.extend((int(f / FS * 2 ** 32), DEC(e)) for f, e in zip(k["fr"], k["de"]))
                else:
                    d.update(a=int(k["f0"] / FS * 2 ** 32))
                if y.kind != SMP:
                    d["len"] = int((k["dec"] * 1.2 + k.get("att", 0)) * FS / CTL)
                lay.append((y.kind, d["smp"], biq("high", k.get("hp")), biq("low", k.get("lp")), int(y.at * FS / CTL), d["len"], q(g, 12),
                            0 if k.get("flat") else DEC(k["dec"]), d["tau"], d["att"], d["click"], d["a"], d["b"]))
    assert len(fil) < 255
    bs = basses()
    row = lambda t: "{" + ", ".join(map(str, t)) + "}"
    o = ["/* generated by tools/gen_kits.py */", f"#define KIT_N {len(K)}u", "#define KIT_HITS 27u", f"#define HIT_LAYERS {HIT_LAYERS}u",
         "enum { HL_SMP, HL_SIN, HL_SQR, HL_NOI, HL_MOD, HL_MTL };",
         "typedef struct { uint8_t kind, smp, hp, lp; uint16_t at, len; int32_t gain; uint16_t dec, tau, att; int16_t click; uint32_t a, b; } hit_layer_t;",
         "typedef struct { uint16_t first; uint8_t n, lp, crush; int32_t drv, out; } hit_t;",
         f"static const uint8_t KIT_DATA[{len(bank.data)}] = {{" + ",".join(map(str, bank.data)) + "};",
         "static const struct { uint32_t off, n; } KIT_SMP[] = {" + ", ".join(row(m[:2]) for m in bank.meta) + "};",
         "typedef struct { uint32_t off, n, ls, le; int16_t root16, pred, idx; } bass_smp_t;",
         "static const bass_smp_t BASS_SMP[] = {" + ", ".join(map(row, bs)) + "};",
         "static const int32_t KIT_FIL[][3] = {" + ", ".join(map(row, fil)) + "};",
         "static const struct { uint32_t inc; uint16_t dec; } KIT_PAR[] = {" + ", ".join(map(row, par)) + "};",
         "static const hit_layer_t KIT_LAY[] = {\n" + ",\n".join(map(row, lay)) + "};",
         "static const hit_t KIT_HIT[] = {\n" + ",\n".join(row((a, n, l, c, d, g)) for a, n, d, g, l, c in hits) + "};",
         "static const char *const N_KIT[] = {" + '"IRON", "GRAVE", "JAZZ", "ROCK", "SIEGE", "CATHED"' + "};   /* (a knob card's room) */",
         "static const char *const KIT_HIT_NAME[] = {" + ", ".join(f'"{n}"' for n in names) + "};",
         "static const int16_t KIT_TANH[257] = {" + ", ".join(str(int(round(32767 * math.tanh(i / 64)))) for i in range(257)) + "};   /* 0 .. 4 */"]
    Path(out).write_text("\n".join(o) + "\n", encoding="utf-8")
    print(f"kits: {len(hits)} hits, {len(lay)} layers, {len(bank.names)} recordings, {len(bank.data)} B ADPCM, {len(fil)} filters, "
          f"most layers {max(h[1] for h in hits)}")


if __name__ == "__main__":
    emit(sys.argv[1])
