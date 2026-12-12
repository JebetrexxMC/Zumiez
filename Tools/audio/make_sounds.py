#!/usr/bin/env python3
"""Zumiez - builds every game sound from scratch (procedural synthesis, no recordings, no licences to worry about).

    python3 Tools/audio/make_sounds.py            # writes Game/assets/audio/*.ogg
    python3 Tools/audio/make_sounds.py --wav DIR  # also keeps the raw .wav files in DIR

Each sound is synthesised with numpy / scipy at 44.1 kHz, then FFmpeg (https://github.com/JebetrexxMC/FFmpeg, a mirror
of upstream FFmpeg) applies the finishing filters (high-pass, per-sound EQ / echo), resamples and encodes Ogg Vorbis.
The game decodes them with stb_vorbis.

Families
  amb_*      seamless ambience loops (stereo): wind, grass, beach wash, distant surf, underwater, rain
  step_<surface>_<n>, run_<surface>_<n>, land_<surface>   footsteps on 22 surfaces, walk / run / landing stomp
  bird_*, gull_*, raven_*, wings_*                        bird calls and wing flaps
  splash_*, stroke_*, bubbles_*                           water
  v<m|f>_*                                                breathing, exhaustion, pain, gasps (male / female voice)
  eat_*, drink_*, ui_*                                    misc

The beach loop (amb_beach) is 48 s long with one wave every 8 s; the wave heights below are mirrored in the terrain
shader so the foam line you see runs up the sand in time with the wash you hear.
"""
import os, subprocess, sys, tempfile
import numpy as np
from scipy import signal
from scipy.io import wavfile

SR = 44100
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Game", "assets", "audio")
BEACH_WAVES = [1.00, 0.62, 0.85, 0.55, 0.95, 0.70]   # keep in sync with kWaveAmp in shaders.h
WAVE_PERIOD = 8.0

SURFACES = ["grass", "tallgrass", "moss", "drygrass", "dirt", "mud", "puddle", "gravel", "pebbles", "sand", "wetsand",
            "shallow", "wade", "snow", "deepsnow", "ice", "rock", "scree", "wetrock", "frozen", "clay", "slab"]
assert len(SURFACES) == 22


# ----------------------------------------------------------------------------------------------------------- helpers
def T(d):
    return np.arange(int(d * SR)) / SR


def white(n, rng):
    return rng.standard_normal(n)


def pink(n, rng):
    f = np.fft.rfft(rng.standard_normal(n))
    k = np.arange(len(f)); k[0] = 1
    return norm(np.fft.irfft(f / np.sqrt(k), n))


def brown(n, rng):
    f = np.fft.rfft(rng.standard_normal(n))
    k = np.arange(len(f)); k[0] = 1
    return norm(np.fft.irfft(f / k, n))


def norm(x, peak=1.0):
    m = np.max(np.abs(x))
    return x * (peak / m) if m > 0 else x


def bp(x, lo, hi, order=2):
    hi = min(hi, SR * 0.45)
    return signal.sosfilt(signal.butter(order, [lo, hi], "bandpass", fs=SR, output="sos"), x)


def lp(x, f, order=2):
    return signal.sosfilt(signal.butter(order, min(f, SR * 0.45), "lowpass", fs=SR, output="sos"), x)


def hp(x, f, order=2):
    return signal.sosfilt(signal.butter(order, f, "highpass", fs=SR, output="sos"), x)


def reson(x, f, q):
    b, a = signal.iirpeak(min(f, SR * 0.45), q, fs=SR)
    return signal.lfilter(b, a, x)


def curve(n, rate, rng, lo=0.0, hi=1.0):
    k = max(4, int(n / SR * rate) + 4)
    pts = rng.uniform(lo, hi, k)
    xs = np.linspace(0, n - 1, k)
    from scipy.interpolate import CubicSpline
    return np.clip(CubicSpline(xs, pts)(np.arange(n)), min(lo, hi), max(lo, hi))


def env_exp(n, tau, delay=0):
    t = np.arange(n) / SR - delay
    e = np.exp(-np.maximum(t, 0) / tau)
    e[t < 0] = 0
    return e


def env_ad(n, a, d, delay=0.0):
    t = np.arange(n) / SR - delay
    e = np.where(t < a, np.clip(t / max(a, 1e-4), 0, 1), np.exp(-(t - a) / d))
    e[t < 0] = 0
    return e


def place(dst, src, t, gain=1.0):
    i = int(t * SR)
    if i >= len(dst) or i + len(src) <= 0:
        return
    s0 = max(0, -i); i0 = max(0, i)
    m = min(len(src) - s0, len(dst) - i0)
    dst[i0:i0 + m] += src[s0:s0 + m] * gain


def make_loop(fn, length, xf=2.0):
    """fn(n) -> signal (n,) or (n, 2); returns a seamless loop of `length` seconds (equal-power crossfade)"""
    n = int(length * SR); x = int(xf * SR)
    s = fn(n + x)
    out = s[:n].copy()
    t = np.linspace(0, np.pi / 2, x)
    fi, fo = np.sin(t), np.cos(t)
    if s.ndim == 2:
        fi = fi[:, None]; fo = fo[:, None]
    out[:x] = out[:x] * fi + s[n:n + x] * fo
    return out


def stereo(fn, n, rng, width=0.6):
    """two partly decorrelated channels from a generator fn(n, rng)"""
    a = fn(n, np.random.default_rng(rng.integers(1 << 30)))
    b = fn(n, np.random.default_rng(rng.integers(1 << 30)))
    m = (a + b) * 0.5
    return np.stack([m + (a - m) * width * 2, m + (b - m) * width * 2], 1)


def clicks(n, rng, count, t0, t1, decay=None, amp=(0.3, 1.0)):
    """sparse impulse train with `count` clicks between t0 and t1 (density decays if decay is set)"""
    x = np.zeros(n)
    for _ in range(int(count)):
        if decay:
            t = t0 + min(rng.exponential(decay), t1 - t0)
        else:
            t = rng.uniform(t0, t1)
        i = int(t * SR)
        if 0 <= i < n:
            x[i] += rng.uniform(*amp) * rng.choice([-1, 1])
    return x


def tone_clicks(n, rng, count, t0, t1, flo, fhi, ring, decay=None, amp=(0.3, 1.0)):
    """clicks that ring at random pitches (pebbles, scree, ice)"""
    x = np.zeros(n)
    for _ in range(int(count)):
        t = t0 + (min(rng.exponential(decay), t1 - t0) if decay else rng.uniform(0, t1 - t0))
        f = rng.uniform(flo, fhi); r = ring * rng.uniform(0.6, 1.4)
        m = int(r * 6 * SR)
        tt = np.arange(m) / SR
        g = np.sin(2 * np.pi * f * tt + rng.uniform(0, 6.28)) * np.exp(-tt / r) * rng.uniform(*amp)
        place(x, g, t)
    return x


def droplets(n, rng, count, t0, t1, flo=900, fhi=3200):
    """small water drops: short rising sine chirps (the bubble resonance as it closes)"""
    x = np.zeros(n)
    for _ in range(int(count)):
        t = rng.uniform(t0, t1)
        d = rng.uniform(0.008, 0.03)
        tt = np.arange(int(d * SR)) / SR
        f0 = rng.uniform(flo, fhi); f1 = f0 * rng.uniform(1.3, 2.2)
        ph = 2 * np.pi * np.cumsum(f0 + (f1 - f0) * tt / d) / SR
        g = np.sin(ph) * np.sin(np.pi * tt / d) ** 2 * rng.uniform(0.2, 1.0)
        place(x, g, t)
    return x


# ----------------------------------------------------------------------------------------------------------- voice
FORM = {  # vowel formants (F, bandwidth, gain) male; female scales by ~1.17
    "a": [(730, 90, 1.0), (1090, 110, 0.5), (2440, 160, 0.25), (3400, 250, 0.1)],
    "u": [(640, 90, 1.0), (1190, 120, 0.45), (2390, 160, 0.2), (3300, 250, 0.08)],
    "o": [(570, 80, 1.0), (840, 100, 0.5), (2410, 170, 0.15), (3300, 250, 0.06)],
    "i": [(300, 70, 0.6), (2300, 150, 0.6), (3000, 200, 0.4), (3700, 260, 0.2)],
    "e": [(530, 80, 1.0), (1840, 130, 0.45), (2480, 170, 0.25), (3500, 260, 0.1)],
    "h": [(800, 300, 0.8), (1500, 400, 0.6), (2600, 500, 0.5), (3800, 600, 0.4)],
}


def formant(x, vowel, female):
    k = 1.17 if female else 1.0
    y = np.zeros_like(x)
    for f, bw, g in FORM[vowel]:
        y += reson(x, f * k, (f * k) / (bw * (1.15 if female else 1.0))) * g
    return y


def glottal(f0, rng, jitter=0.012):
    """band-rich glottal pulse train following the per-sample pitch curve f0"""
    n = len(f0)
    f = f0 * (1 + jitter * curve(n, 40, rng, -1, 1))
    ph = np.cumsum(f) / SR
    fr = ph % 1.0
    open_q = 0.6
    g = np.where(fr < open_q, 0.5 - 0.5 * np.cos(np.pi * fr / open_q * 2), 0.0)    # Rosenberg-like opening
    g = np.diff(g, prepend=0) * SR / np.maximum(f, 50)                                  # flow derivative
    return lp(g, 4200)


def voiced(dur, f0a, f0b, vowel, female, rng, breath=0.3, env=None):
    n = int(dur * SR)
    f0 = np.linspace(f0a, f0b, n) * (1.9 if female else 1.0)
    src = norm(glottal(f0, rng)) * (1 - breath) + white(n, rng) * breath * 0.35
    y = formant(src, vowel, female)
    if env is not None:
        y *= env
    return y


def breath_noise(dur, vowel, female, rng, env, hpf=300):
    n = int(dur * SR)
    y = formant(hp(white(n, rng), hpf), vowel, female)
    return y * env


def breath_cycle(female, rng, cycle, voicing, gasp, out_len):
    """one inhale + exhale; voicing 0..1 (exhaustion adds a voiced 'hah'), gasp = sharp inhale"""
    n = int(out_len * SR)
    y = np.zeros(n)
    tin = cycle * rng.uniform(0.36, 0.44); tex = cycle - tin
    ein = np.sin(np.pi * np.clip(T(tin) / tin, 0, 1)) ** (1.2 if gasp else 2.0)
    inh = breath_noise(tin, "i" if gasp else "h", female, rng, ein, hpf=900 if gasp else 500) * (0.55 if gasp else 0.35)
    if gasp and voicing > 0.3:
        inh += voiced(tin, 260, 300, "i", female, rng, breath=0.8, env=ein) * 0.12 * voicing
    place(y, inh, 0)
    eex = np.sin(np.pi * np.clip(T(tex) / tex, 0, 1) ** 0.6) ** 1.5
    exh = breath_noise(tex, "a", female, rng, eex, hpf=250) * 0.9
    if voicing > 0:
        exh += voiced(tex, rng.uniform(118, 130), rng.uniform(95, 108), "a", female, rng, breath=0.55, env=eex ** 1.5) * 0.45 * voicing
    place(y, exh, tin + rng.uniform(0.0, 0.03))
    return y


def make_breath_loop(female, rng, length, cycle, voicing, gasp, jitter):
    n = int(length * SR)
    y = np.zeros(n)
    t = 0.0
    while t < length:
        c = cycle * rng.uniform(1 - jitter, 1 + jitter)
        place(y, breath_cycle(female, rng, c, voicing * rng.uniform(0.7, 1.1), gasp, c * 1.1), t)
        t += c * rng.uniform(1.0, 1.08)
    return y


# ----------------------------------------------------------------------------------------------------------- footsteps
def thump(n, rng, t, freq, tau, amp=1.0):
    """the foot / body hitting the ground: low sine + low-passed noise"""
    y = np.zeros(n)
    m = int(tau * 8 * SR)
    tt = np.arange(m) / SR
    f = freq * (1 + 0.6 * np.exp(-tt / 0.01))
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-tt / tau)
    s += lp(white(m, rng), freq * 4) * np.exp(-tt / (tau * 0.6)) * 0.6
    place(y, s * amp, t)
    return y


def rustle(n, rng, t, dur, lo, hi, flutter=25, amp=1.0, attack=0.02):
    m = int(dur * SR)
    e = env_ad(m, attack, dur * 0.35) * (0.4 + 0.6 * curve(m, flutter, rng, 0, 1)) ** 2
    y = np.zeros(n)
    place(y, bp(white(m, rng), lo, hi) * e * amp, t)
    return y


def squelch(n, rng, t, dur, f0, f1, amp=1.0):
    """wet suction: a resonance gliding down with noisy amplitude"""
    m = int(dur * SR)
    tt = np.arange(m) / SR
    f = f0 * (f1 / f0) ** (tt / dur)
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * (0.5 + 0.5 * curve(m, 60, rng, 0, 1))
    s = s * env_ad(m, 0.01, dur * 0.4) + bp(white(m, rng), f0 * 0.5, f0 * 3) * env_ad(m, 0.005, dur * 0.25) * 0.8
    y = np.zeros(n)
    place(y, s * amp, t)
    return y


def splashy(n, rng, t, dur, amp=1.0, drops=30, body=0.5):
    m = int(dur * SR)
    s = hp(white(m, rng), 700) * env_ad(m, 0.006, dur * 0.22) * 0.8
    s += lp(white(m, rng), 600) * env_ad(m, 0.02, dur * 0.35) * body
    s += droplets(m, rng, drops, 0.0, dur * 0.8)
    y = np.zeros(n)
    place(y, s * amp, t)
    return y


def footstep(surface, rng, power=1.0, land=False):
    """one footstep (heel then toe) on a surface; power ~1 walk, ~1.6 run, land = heavy stomp after a jump / fall"""
    dur = 0.9 if land else 0.5
    n = int(dur * SR)
    y = np.zeros(n)
    heel = 0.012
    toe = heel + rng.uniform(0.06, 0.10) / (1.35 if power > 1.2 else 1.0)
    tw = 0.5 if not land else 0.0               # toe weight
    P = power * (2.2 if land else 1.0)
    s = surface

    def both(f, *a, **k):
        r = f(n, rng, heel, *a, **k)
        if tw > 0:
            k2 = dict(k); k2["amp"] = k.get("amp", 1.0) * tw
            r += f(n, rng, toe, *a, **k2)
        return r

    if land:   # the body weight: a deep thud on everything
        y += thump(n, rng, heel, rng.uniform(55, 75), 0.09, 1.4)
    if s in ("grass", "tallgrass", "moss", "drygrass"):
        y += both(thump, 95, 0.025, amp=0.6 * P)
        lo, hi, d, fl = {"grass": (2200, 8000, 0.16, 30), "tallgrass": (1800, 7500, 0.30, 22),
                         "moss": (900, 3200, 0.12, 18), "drygrass": (2500, 9500, 0.20, 70)}[s]
        y += both(rustle, d * (1.3 if land else 1.0), lo, hi, fl, amp=0.5 * P)
        if s == "drygrass":
            y += bp(clicks(n, rng, 60 * P, heel, heel + 0.2, decay=0.06), 2500, 9000) * 1.2
        if s == "moss":
            y += both(squelch, 0.08, 500, 250, amp=0.12 * P)
    elif s in ("dirt", "clay", "frozen"):
        y += both(thump, {"dirt": 100, "clay": 85, "frozen": 130}[s], {"dirt": 0.03, "clay": 0.035, "frozen": 0.018}[s], amp=0.9 * P)
        g = {"dirt": 50, "clay": 12, "frozen": 90}[s]
        y += bp(clicks(n, rng, g * P, heel, heel + 0.12, decay=0.04), 1500, 6000) * 0.8
        y += bp(clicks(n, rng, g * 0.5 * P, toe, toe + 0.1, decay=0.04), 1500, 6000) * 0.5
        if s == "clay":
            y += both(squelch, 0.06, 420, 300, amp=0.18 * P)
        if s == "frozen":
            y += tone_clicks(n, rng, 14 * P, heel, heel + 0.1, 3000, 7000, 0.002, decay=0.03) * 0.4
    elif s in ("mud", "puddle"):
        y += both(thump, 80, 0.03, amp=0.6 * P)
        y += both(squelch, 0.22 if s == "mud" else 0.12, 380, 130, amp=0.7 * P)
        if s == "puddle":
            y += both(splashy, 0.28, amp=0.6 * P, drops=25 * P, body=0.3)
        else:
            y += droplets(n, rng, 8, toe + 0.05, toe + 0.2, 300, 900) * 0.4      # the sucking release
    elif s in ("gravel", "pebbles", "scree"):
        y += both(thump, 110, 0.02, amp=0.6 * P)
        cnt, lo, hi, ring, spread = {"gravel": (120, 2000, 6500, 0.0015, 0.14), "pebbles": (40, 1400, 3800, 0.004, 0.18),
                                     "scree": (55, 700, 2600, 0.006, 0.35)}[s]
        y += tone_clicks(n, rng, cnt * P, heel, heel + spread, lo, hi, ring, decay=spread * 0.35) * 0.55
        y += tone_clicks(n, rng, cnt * 0.6 * P, toe, toe + spread, lo, hi, ring, decay=spread * 0.35) * 0.4
        if s == "scree":   # loose stones keep sliding down after the step
            y += bp(white(n, rng), 600, 3000) * env_ad(n, 0.03, 0.12, heel) * 0.15 * P
    elif s in ("sand", "wetsand"):
        y += both(thump, 90 if s == "sand" else 100, 0.03, amp=(0.4 if s == "sand" else 0.8) * P)
        if s == "sand":   # the dry 'shff' of grains shifting
            y += both(rustle, 0.2, 500, 5000, 12, amp=0.55 * P, attack=0.03)
        else:
            y += both(squelch, 0.07, 600, 350, amp=0.18 * P)
            y += rustle(n, rng, heel, 0.1, 800, 4000, 10, amp=0.25 * P)
    elif s in ("shallow", "wade"):
        if s == "shallow":
            y += both(splashy, 0.3, amp=0.8 * P, drops=35 * P, body=0.4)
        else:      # knee-deep: the leg pushes a wall of water
            m = int(0.55 * SR)
            surge = lp(white(m, rng), 700) * env_ad(m, 0.12, 0.2) * 0.9 + hp(white(m, rng), 1500) * env_ad(m, 0.08, 0.15) * 0.3
            place(y, surge * P, 0.0)
            y += droplets(n, rng, 40 * P, 0.05, 0.45)
            y += splashy(n, rng, heel + 0.05, 0.25, amp=0.4 * P, drops=10)
    elif s in ("snow", "deepsnow"):
        y += both(thump, 70, 0.03, amp=0.4 * P)
        d = 0.16 if s == "snow" else 0.28
        # compacting snow crystals: dense crunch + the dry squeak of cold snow
        y += bp(clicks(n, rng, 400 * P, heel, heel + d, decay=d * 0.4, amp=(0.1, 1.0)), 800, 5000) * 0.55
        y += bp(clicks(n, rng, 200 * P, toe, toe + d * 0.7, decay=d * 0.3, amp=(0.1, 1.0)), 800, 5000) * 0.35
        sq = np.zeros(n); m = int(d * 0.6 * SR); tt = np.arange(m) / SR
        place(sq, np.sin(2 * np.pi * np.cumsum(rng.uniform(900, 1400) * (1 + 0.3 * curve(m, 80, rng, -1, 1))) / SR) * env_ad(m, 0.02, d * 0.2) * 0.12, heel + 0.02)
        y += sq * P
        if s == "deepsnow":
            y += lp(white(n, rng), 400) * env_ad(n, 0.05, 0.12, heel) * 0.5 * P
    elif s in ("ice",):
        y += both(thump, 140, 0.015, amp=0.7 * P)
        y += tone_clicks(n, rng, 6 * P, heel, heel + 0.03, 2500, 6000, 0.01) * 0.5
        y += bp(white(n, rng), 3000, 9000) * env_ad(n, 0.005, 0.05, toe) * 0.15 * P   # skate scrape
    elif s in ("rock", "wetrock", "slab"):
        y += both(thump, {"rock": 120, "wetrock": 115, "slab": 150}[s], 0.016, amp=0.9 * P)
        # the hard sole click
        y += bp(white(n, rng), 1200, 6000) * (env_exp(n, 0.008, heel) + tw * env_exp(n, 0.006, toe)) * 0.9 * P
        if s == "rock":
            y += bp(clicks(n, rng, 25 * P, heel, heel + 0.08, decay=0.03), 2000, 7000) * 0.5   # grit under the boot
        if s == "wetrock":
            y += both(squelch, 0.05, 900, 600, amp=0.12 * P)
            y += hp(white(n, rng), 2500) * env_exp(n, 0.02, heel) * 0.25 * P
    if land:
        y = lp(y, 9000)
    y = hp(y, 40)
    return norm(y, 0.9)


# ----------------------------------------------------------------------------------------------------------- birds
def bird_note(f0, f1, dur, rng, trill=0.0, harm=0.12, bend=0.0):
    m = int(dur * SR); tt = np.arange(m) / SR
    u = tt / dur
    f = f0 + (f1 - f0) * u + bend * np.sin(np.pi * u) * f0
    if trill > 0:
        f = f * (1 + 0.06 * np.sin(2 * np.pi * trill * tt))
    ph = 2 * np.pi * np.cumsum(f) / SR
    e = np.sin(np.pi * u) ** 1.5
    return (np.sin(ph) + harm * np.sin(2 * ph)) * e


def bunting_song(rng):
    """snow bunting style warble: clear whistled notes and short trills, 2.5-6 kHz"""
    y = np.zeros(int(2.6 * SR)); t = 0.05
    motif = [(rng.uniform(2600, 3400), rng.uniform(3400, 4600), rng.uniform(0.06, 0.12)) for _ in range(3)]
    for k in range(rng.integers(6, 12)):
        a, b, d = motif[k % 3] if rng.random() < 0.7 else (rng.uniform(2600, 5200), rng.uniform(2600, 5600), rng.uniform(0.04, 0.14))
        tr = rng.choice([0, 0, 45, 60])
        place(y, bird_note(a, b, d, rng, trill=tr, bend=rng.uniform(-0.1, 0.15)) * rng.uniform(0.5, 1.0), t)
        t += d + rng.uniform(0.02, 0.07)
        if t > 2.3:
            break
    return y[:int((t + 0.1) * SR)]


def chirp_call(rng):
    """single 'tsip' / 'pyuu' contact or alarm call"""
    y = np.zeros(int(0.5 * SR)); t = 0.02
    for _ in range(rng.integers(1, 4)):
        d = rng.uniform(0.04, 0.09)
        place(y, bird_note(rng.uniform(4500, 6500), rng.uniform(3000, 4200), d, rng, harm=0.05), t)
        t += d + rng.uniform(0.05, 0.12)
    return y[:int((t + 0.05) * SR)]


def harmonic_voice(f0, rng, nh=14, tilt=1.2):
    ph = 2 * np.pi * np.cumsum(f0) / SR
    y = np.zeros(len(f0))
    for k in range(1, nh + 1):
        y += np.sin(k * ph + rng.uniform(0, 6.28)) / k ** tilt * (f0 * k < SR * 0.45)
    return y


def gull_call(rng, kind):
    """herring gull: the long 'kyow' and the laughing 'ha-ha-ha'"""
    if kind == 0:
        d = rng.uniform(0.45, 0.7); m = int(d * SR); u = np.arange(m) / m
        f0 = 950 + 600 * np.sin(np.pi * np.clip(u * 1.6, 0, 1)) ** 0.6 - 380 * u
        y = harmonic_voice(f0 * rng.uniform(0.9, 1.1), rng)
        y = reson(y, 1900, 3) + reson(y, 3300, 4) * 0.6 + y * 0.2
        y = y * np.sin(np.pi * u) ** 0.5 + bp(white(m, rng), 1500, 5000) * 0.05 * np.sin(np.pi * u)
        return y
    y = np.zeros(int(1.4 * SR)); t = 0.0
    for _ in range(rng.integers(4, 7)):
        d = rng.uniform(0.09, 0.14); m = int(d * SR); u = np.arange(m) / m
        f0 = rng.uniform(820, 980) * (1 - 0.15 * u)
        s = harmonic_voice(f0, rng)
        s = (reson(s, 1800, 3) + reson(s, 3100, 4) * 0.5 + s * 0.15) * np.sin(np.pi * u) ** 0.7
        place(y, s, t); t += d + rng.uniform(0.05, 0.09)
    return y[:int((t + 0.05) * SR)]


def raven_croak(rng):
    d = rng.uniform(0.28, 0.42); m = int(d * SR); u = np.arange(m) / m; tt = np.arange(m) / SR
    f0 = rng.uniform(330, 430) * (1 + 0.15 * np.sin(np.pi * u))
    y = harmonic_voice(f0, rng, 20, 0.9) * (0.6 + 0.4 * np.sin(2 * np.pi * rng.uniform(55, 80) * tt))   # rough voice
    y = reson(y, 1000, 2.5) + reson(y, 1700, 3) * 0.7 + reson(y, 2600, 4) * 0.3
    y += bp(white(m, rng), 800, 3000) * 0.15
    return y * np.sin(np.pi * u) ** 0.4


def wing_flaps(rng, count, rate):
    y = np.zeros(int((count / rate + 0.4) * SR)); t = 0.0
    for k in range(count):
        m = int(0.07 * SR)
        s = lp(white(m, rng), rng.uniform(900, 1600)) * env_ad(m, 0.012, 0.02) * (1 - k / (count * 1.4))
        place(y, s, t); t += 1 / rate * rng.uniform(0.9, 1.1)
    return y


# ----------------------------------------------------------------------------------------------------------- ambience
def wind_gen(strength):
    def g(n, rng):
        gust = curve(n, 0.25, rng, 0.15, 1.0) ** 2 * (0.7 + 0.3 * curve(n, 1.5, rng, 0, 1))
        body = lp(pink(n, rng), 500 + 500 * strength) * (0.35 + 0.65 * gust)
        # whistle: narrow resonances that rise with the gusts (wind past edges)
        wh = np.zeros(n)
        for f in (520, 760, 1130):
            wh += reson(white(n, rng), f * (1 + 0.3 * strength), 18) * 0.3
        wh *= gust ** 2 * (0.15 + 0.5 * strength)
        return body + wh
    return g


def grass_gen(n, rng):
    """wind through grass and leaves: a soft, low 'whoosh' that swells with slow gusts plus a gentle rustle of
    blades brushing together during the gusts. Pink (not white) noise, rolled off above ~3.5 kHz so it never
    turns into a hiss / fizz; the rustle comes from sparse low-passed crackle grains, not a fast flutter."""
    gust = curve(n, 0.12, rng, 0.05, 1.0) ** 2.2                    # slow swells, mostly calm between them
    sway = curve(n, 0.9, rng, 0.5, 1.0)                              # blades swaying
    body = lp(bp(pink(n, rng), 180, 1400), 1100) * (0.25 + 0.75 * gust) * sway * 0.9
    rust = np.zeros(n)                                               # rustle grains, denser in the gusts
    k = int(n / SR * 55)
    pos = rng.integers(0, n - 2000, k)
    for p0 in pos:
        if rng.uniform() > 0.15 + 0.85 * gust[p0]:
            continue
        m = int(rng.uniform(0.008, 0.03) * SR)
        g = lp(white(m, rng), rng.uniform(1800, 3200)) * np.hanning(m) * rng.uniform(0.2, 0.6)
        rust[p0:p0 + m] += g
    rust = lp(hp(rust, 400), 3500) * 0.55
    return body + rust * (0.3 + 0.7 * gust)


def beach_loop(rng):
    """48 s, one wave every 8 s: break, the rushing hiss of the uprush over sand and pebbles, then the backwash
    draining through the shingle (dense pebble rattle + fizz)"""
    L = WAVE_PERIOD * len(BEACH_WAVES); n = int(L * SR)
    out = np.zeros((n, 2))
    bed = lambda m, r: lp(brown(m, r), 300) * 0.5 + bp(pink(m, r), 300, 2000) * 0.12
    out += stereo(bed, n, rng, 0.4)
    for k, A in enumerate(BEACH_WAVES):
        t0 = k * WAVE_PERIOD
        for ch in range(2):
            r = np.random.default_rng(rng.integers(1 << 30))
            y = np.zeros(n + int(12 * SR))
            m = int(2.0 * SR)
            place(y, lp(brown(m, r), 350) * env_ad(m, 0.08, 0.6) * 1.2 * A, t0)             # the break / thump
            m = int(4.0 * SR); tt = np.arange(m) / SR
            up = np.clip(tt / 1.4, 0, 1) ** 1.5 * np.exp(-np.maximum(tt - 1.6, 0) / 1.0)     # uprush envelope
            hiss = bp(pink(m, r), 450, 9000) * up * 1.0 + hp(white(m, r), 3500) * up ** 2 * 0.35
            place(y, hiss * A, t0 + 0.15)
            m = int(5.0 * SR); tt = np.arange(m) / SR
            bw = np.exp(-tt / 1.6) * np.clip(tt / 0.4, 0, 1)                                 # backwash
            rattle = tone_clicks(m, r, int(1600 * A), 0.0, 4.5, 1500, 5500, 0.0018, decay=1.3, amp=(0.05, 1.0))
            fizz = hp(white(m, r), 4500) * bw * 0.25
            place(y, (rattle * 0.5 + fizz + bp(pink(m, r), 800, 4000) * bw * 0.35) * A, t0 + 2.9)
            y = y[:n] + np.pad(y[n:], (0, max(0, 2 * n - len(y))))[:n]                       # wrap the tail around
            out[:, ch] += y * (0.9 + 0.2 * (ch == k % 2))
    return out


def surf_far_gen(n, rng):
    sw = curve(n, 0.15, rng, 0.3, 1.0)
    return lp(brown(n, rng), 220) * sw + bp(pink(n, rng), 200, 900) * sw ** 2 * 0.15


def underwater_gen(n, rng):
    """the sound in the sea: deep pressure rumble, slow surge, the muffled wash above, bubble streams"""
    rum = lp(brown(n, rng), 160) * (0.6 + 0.4 * curve(n, 0.2, rng, 0, 1))
    wash = lp(pink(n, rng), 600) * curve(n, 0.125, rng, 0.0, 1.0) ** 2 * 0.25
    bub = np.zeros(n); t = 0.5
    while t < n / SR - 1:
        burst = rng.integers(4, 18)
        for _ in range(burst):
            d = rng.uniform(0.01, 0.05); m = int(d * SR); tt = np.arange(m) / SR
            f0 = rng.uniform(250, 900)
            s = np.sin(2 * np.pi * np.cumsum(f0 * (1 + 2.5 * tt / d)) / SR) * np.exp(-tt / (d * 0.4))
            place(bub, s * rng.uniform(0.1, 0.4), t + rng.uniform(0, 0.6))
        t += rng.uniform(1.5, 5.0)
    return rum + wash + lp(bub, 1600) * 0.5


def rain_gen(n, rng):
    hiss = bp(pink(n, rng), 800, 10000) * (0.8 + 0.2 * curve(n, 0.5, rng, 0, 1))
    drops = bp(clicks(n, rng, n / SR * 900, 0, n / SR, amp=(0.05, 1.0)), 1500, 9000)
    return hiss * 0.6 + drops * 0.5


# ----------------------------------------------------------------------------------------------------------- output
def write(name, y, rate=32000, filt="", q=3):
    if y.ndim == 1:
        y = norm(y, 0.89)
    else:
        y = y * (0.89 / np.max(np.abs(y)))
    y = np.clip(y, -1, 1)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f:
        wavfile.write(f.name, SR, (y * 32767).astype(np.int16))
        src = f.name
    if KEEP:
        os.makedirs(KEEP, exist_ok=True)
        wavfile.write(os.path.join(KEEP, name + ".wav"), SR, (y * 32767).astype(np.int16))
    af = "highpass=f=28" + ("," + filt if filt else "")
    cmd = ["ffmpeg", "-v", "error", "-y", "-i", src, "-af", af, "-ar", str(rate), "-c:a", "libvorbis", "-q:a", str(q),
           os.path.join(OUT, name + ".ogg")]
    subprocess.run(cmd, check=True)
    os.unlink(src)
    NAMES.append(name)


KEEP = None
NAMES = []


def main():
    global KEEP
    if "--wav" in sys.argv:
        KEEP = sys.argv[sys.argv.index("--wav") + 1]
    os.makedirs(OUT, exist_ok=True)
    rng = np.random.default_rng(4904)
    only = [a for a in sys.argv[1:] if not a.startswith("--") and a != KEEP]
    if not only:   # a full build starts clean
        for f in os.listdir(OUT):
            if f.endswith(".ogg"):
                os.unlink(os.path.join(OUT, f))

    def want(prefix):
        return not only or any(prefix.startswith(o) for o in only)

    # ---- ambience loops (stereo, 22.05 kHz)
    if want("amb"):
        write("amb_wind_calm", make_loop(lambda n: stereo(wind_gen(0.0), n, rng), 30), 22050)
        write("amb_wind_strong", make_loop(lambda n: stereo(wind_gen(1.0), n, rng), 30), 22050)
        write("amb_grass", make_loop(lambda n: stereo(grass_gen, n, rng, 0.8), 24), 22050)
        write("amb_beach", beach_loop(rng), 32000)
        write("amb_surf_far", make_loop(lambda n: stereo(surf_far_gen, n, rng), 30), 22050)
        write("amb_underwater", make_loop(lambda n: stereo(underwater_gen, n, rng, 0.3), 30), 22050, "lowpass=f=2200")
        write("amb_rain", make_loop(lambda n: stereo(rain_gen, n, rng, 0.9), 20), 22050)
    # ---- footsteps: 22 surfaces x 4 walk + 3 run variants + 1 landing stomp
    if want("step") or want("run") or want("land"):
        for s in SURFACES:
            echo = "aecho=0.7:0.4:23|41:0.22|0.12" if s == "slab" else ""
            for v in range(4):
                write(f"step_{s}_{v}", footstep(s, rng, 1.0 + rng.uniform(-0.1, 0.1)), 32000, echo)
            for v in range(3):
                write(f"run_{s}_{v}", footstep(s, rng, 1.6 + rng.uniform(-0.1, 0.1)), 32000, echo)
            write(f"land_{s}", footstep(s, rng, 1.2, land=True), 32000, echo)
    # ---- birds
    if want("bird") or want("gull") or want("raven") or want("wings"):
        for v in range(5):
            write(f"bird_song_{v}", bunting_song(rng), 32000)
        for v in range(4):
            write(f"bird_chirp_{v}", chirp_call(rng), 32000)
        for v in range(4):
            write(f"gull_{v}", gull_call(rng, v % 2), 32000, "aecho=0.8:0.5:90:0.18")
        for v in range(2):
            write(f"raven_{v}", raven_croak(rng), 32000, "aecho=0.8:0.5:110:0.15")
        for v in range(3):
            write(f"wings_{v}", wing_flaps(rng, rng.integers(6, 11), rng.uniform(9, 13)), 32000)
    # ---- water
    if want("splash") or want("stroke") or want("bubbles"):
        for v in range(3):     # body falls into the water: slap, the cavity 'plunk', surge, falling drops
            n = int(1.6 * SR); y = np.zeros(n)
            y += hp(white(n, rng), 500) * env_ad(n, 0.003, 0.06) * 1.2
            m = int(0.25 * SR); tt = np.arange(m) / SR
            place(y, np.sin(2 * np.pi * np.cumsum(380 * np.exp(-tt / 0.15) + 120) / SR) * env_ad(m, 0.005, 0.07) * 0.6, 0.02)
            y += lp(white(n, rng), 900) * env_ad(n, 0.04, 0.35) * 0.9
            y += droplets(n, rng, 160, 0.08, 1.3)
            write(f"splash_big_{v}", y, 32000)
        for v in range(3):
            n = int(0.7 * SR); y = splashy(n, rng, 0.01, 0.5, 1.0, 45, 0.5)
            write(f"splash_small_{v}", y, 32000)
        for v in range(4):     # swim strokes: arms push through the water
            n = int(0.9 * SR); m = int(0.7 * SR)
            y = np.zeros(n)
            place(y, lp(white(m, rng), 900) * env_ad(m, 0.18, 0.15) * 0.8 + bp(white(m, rng), 1500, 5000) * env_ad(m, 0.1, 0.1) * 0.25, 0.0)
            y += droplets(n, rng, 25, 0.15, 0.6, 600, 2400) * 0.6
            write(f"stroke_{v}", y, 32000)
        for v in range(3):
            n = int(1.2 * SR); y = np.zeros(n)
            for _ in range(rng.integers(12, 25)):
                d = rng.uniform(0.012, 0.05); m = int(d * SR); tt = np.arange(m) / SR
                f0 = rng.uniform(300, 1100)
                place(y, np.sin(2 * np.pi * np.cumsum(f0 * (1 + 2.0 * tt / d)) / SR) * np.exp(-tt / (d * 0.5)) * rng.uniform(0.2, 1), rng.uniform(0, 1.0))
            write(f"bubbles_{v}", y, 32000, "lowpass=f=2500")
    # ---- voice: male / female
    if want("v"):
        for fem, tag in ((False, "m"), (True, "f")):
            r = np.random.default_rng(77 + fem)
            _ = (f"v{tag}_breath_run", make_loop(lambda n: make_breath_loop(fem, r, n / SR, 0.95, 0.15, False, 0.12), 12), 32000)
            _ = (f"v{tag}_breath_exhaust", make_loop(lambda n: make_breath_loop(fem, r, n / SR, 0.62, 0.9, True, 0.18), 10), 32000)
            # run / exhausted / recovering breath loops: removed from the game in 0.9.0 (only computed, not written)
            n = int(7 * SR); y = np.zeros(n); t = 0.0; c = 0.8
            while t < 6.0:
                place(y, breath_cycle(fem, r, c, max(0, 0.6 - t * 0.12), t < 2, c * 1.1), t)
                t += c; c *= 1.18
            _ = y   # run / exhausted / recover breathing no longer used (0.9.0); still generated so the random sequence stays the same
            for v in range(3):   # pain grunt
                d = r.uniform(0.22, 0.38); m = int(d * SR)
                e = env_ad(m, 0.015, d * 0.35)
                y = voiced(d, r.uniform(150, 175), r.uniform(100, 120), r.choice(["u", "a", "e"]), fem, r, breath=0.35, env=e)
                y += breath_noise(d, "h", fem, r, e, 400) * 0.25
                write(f"v{tag}_hurt_{v}", y, 32000)
            d = 0.3; m = int(d * SR); e = env_ad(m, 0.01, 0.1)    # landing effort
            write(f"v{tag}_land", voiced(d, 140, 105, "u", fem, r, 0.5, e) + breath_noise(d, "h", fem, r, e, 400) * 0.3, 32000)
            d = 0.75; m = int(d * SR); e = env_ad(m, 0.05, 0.25)  # surfacing gasp
            y = breath_noise(d, "i", fem, r, e, 600) * 0.8 + voiced(d, 230, 260, "i", fem, r, 0.85, e) * 0.2
            write(f"v{tag}_gasp", y, 32000)
            d = 1.2; m = int(d * SR); tt = np.arange(m) / SR      # drowning: choked, bubbling
            e = env_ad(m, 0.05, 0.5) * (0.5 + 0.5 * np.sin(2 * np.pi * 9 * tt))
            y = voiced(d, 170, 120, "o", fem, r, 0.5, e) + droplets(m, r, 40, 0, 1.1, 200, 700) * 0.5
            write(f"v{tag}_drown", y, 32000, "lowpass=f=2000")
    # ---- misc
    if want("eat") or want("drink") or want("ui"):
        for v in range(2):
            n = int(0.5 * SR); y = bp(clicks(n, rng, 300, 0.02, 0.25, decay=0.06), 1200, 6000) + lp(white(n, rng), 600) * env_ad(n, 0.005, 0.05) * 0.5
            write(f"eat_{v}", y, 32000)
        for v in range(2):
            n = int(0.6 * SR); y = np.zeros(n)
            for k in range(2):
                m = int(0.18 * SR); tt = np.arange(m) / SR
                place(y, np.sin(2 * np.pi * np.cumsum(220 + 500 * tt / 0.18) / SR) * env_ad(m, 0.02, 0.05) * 0.5 + lp(white(m, rng), 800) * env_ad(m, 0.01, 0.04) * 0.4, 0.05 + k * 0.26)
            write(f"drink_{v}", y, 32000)
        n = int(0.06 * SR); tt = np.arange(n) / SR
        write("ui_click", np.sin(2 * np.pi * 2200 * tt) * np.exp(-tt / 0.006) + bp(white(n, rng), 2000, 8000) * np.exp(-tt / 0.003) * 0.4, 32000)
        n = int(0.18 * SR); tt = np.arange(n) / SR
        write("ui_select", (np.sin(2 * np.pi * 880 * tt) + 0.5 * np.sin(2 * np.pi * 1320 * tt)) * env_ad(n, 0.004, 0.05), 32000)
    tot = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT))
    print(f"{len(NAMES)} sounds, {tot / 1e6:.1f} MB in {OUT}")


def write_index():
    """assets/audio/index.txt: every clip name, read by the game to load them all"""
    names = sorted(f[:-4] for f in os.listdir(OUT) if f.endswith(".ogg"))
    with open(os.path.join(OUT, "index.txt"), "w") as f:
        f.write("\n".join(names) + "\n")


if __name__ == "__main__":
    main()
    write_index()
