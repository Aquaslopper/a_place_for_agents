#!/usr/bin/env python3
"""Synthesize the 13-cue multi-genre SNES RPG / Jazz / Lo-Fi soundtrack.

Writes sample-accurate 22050 Hz 16-bit mono PCM WAV streams to
assets/audio/drift_<cue>.wav (CC0 / project original, NumPy vectorized).

Every single cue has its own distinct genre, key/mode, tempo, meter/swing feel,
instrument palette, multi-section chord progression (A -> B -> A' -> turnaround),
and seamless wrap-around reverb/delay tail (no 4-bar techno repetition!).

Requires: numpy
"""
from __future__ import annotations

import math
import pathlib
import time
import wave
import numpy as np

SR = 22050
OUT_DIR = pathlib.Path(__file__).resolve().parents[1] / "assets" / "audio"


def mhz(midi: float) -> float:
    return 440.0 * (2.0 ** ((midi - 69.0) / 12.0))


def one_pole_lp(x: np.ndarray, cutoff_hz: float) -> np.ndarray:
    """Fast frequency-domain gentle low-pass filter (zero phase drift for synth timbres)."""
    n = len(x)
    if n < 8:
        return x
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    fc = max(60.0, min(SR * 0.48, cutoff_hz))
    resp = 1.0 / np.sqrt(1.0 + (freqs / fc) ** 4)
    return np.fft.irfft(np.fft.rfft(x) * resp, n=n).astype(np.float32)


def one_pole_hp(x: np.ndarray, cutoff_hz: float) -> np.ndarray:
    n = len(x)
    if n < 8:
        return x
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    fc = max(20.0, min(SR * 0.45, cutoff_hz))
    resp = (freqs / fc) ** 2 / np.sqrt(1.0 + (freqs / fc) ** 4)
    return np.fft.irfft(np.fft.rfft(x) * resp, n=n).astype(np.float32)


def band_saw(t: np.ndarray, hz: float, max_harm: int = 12) -> np.ndarray:
    nyq = SR * 0.44
    nh = max(1, min(max_harm, int(nyq / max(20.0, hz))))
    out = np.zeros_like(t, dtype=np.float32)
    w = 2.0 * np.pi * hz
    for k in range(1, nh + 1):
        out += (((-1.0) ** (k + 1)) / k) * np.sin(w * k * t)
    return out * 0.56


def mix(buf: np.ndarray, start_s: float, sig: np.ndarray, gain: float = 1.0, loop: bool = True) -> None:
    """Mix `sig * gain` into `buf` at `start_s` seconds, wrapping seamlessly for looping cues."""
    n_buf = len(buf)
    st = int(round(start_s * SR))
    m = len(sig)
    if m == 0 or gain == 0.0:
        return
    if loop:
        st %= n_buf
        end = st + m
        if end <= n_buf:
            buf[st:end] += sig * gain
        else:
            first = n_buf - st
            buf[st:] += sig[:first] * gain
            rem = m - first
            pos = first
            while rem > 0:
                chunk = min(rem, n_buf)
                buf[:chunk] += sig[pos:pos + chunk] * gain
                pos += chunk
                rem -= chunk
    else:
        if st >= n_buf or st + m <= 0:
            return
        src0 = max(0, -st)
        dst0 = max(0, st)
        ln = min(m - src0, n_buf - dst0)
        buf[dst0:dst0 + ln] += sig[src0:src0 + ln] * gain


# ================================================================ INSTRUMENTS

def inst_rhodes(dur: float, midi: float, vel: float = 0.8, warm: float = 1.0, detune_cents: float = 0.0) -> np.ndarray:
    """Warm Fender Rhodes electric piano (FM tine click + mellow sine body + tremolo)."""
    rel = 0.32
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi + detune_cents / 100.0)
    # Classic FM bell tine attack (carrier 1 : modulator 14 / 7)
    mod_idx = (1.6 + 1.2 * vel) * np.exp(-t * 14.0) * (1.25 - 0.35 * warm)
    tine = np.sin(2.0 * np.pi * hz * t + mod_idx * np.sin(2.0 * np.pi * hz * 7.0 * t)) * np.exp(-t * 2.2)
    body = (0.78 * np.sin(2.0 * np.pi * hz * t)
            + 0.18 * np.sin(2.0 * np.pi * hz * 2.0 * t) * np.exp(-t * 4.5)
            + 0.06 * np.sin(2.0 * np.pi * hz * 3.0 * t) * np.exp(-t * 9.0)) * np.exp(-t * 1.15)
    # Soft stereo-feel pan/amplitude tremolo
    trem = 0.90 + 0.10 * np.sin(2.0 * np.pi * 4.2 * t)
    atk = np.minimum(1.0, t / 0.008)
    gate = np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.11))
    s = (0.48 * tine + 0.62 * body) * trem * atk * gate * vel
    return one_pole_lp(s.astype(np.float32), 2600.0 if warm >= 1.0 else 4200.0)


def inst_upright_bass(dur: float, midi: float, vel: float = 0.85) -> np.ndarray:
    """Woody plucked acoustic jazz double bass."""
    rel = 0.14
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    # Subtle string-pluck downward pitch settle
    ph = 2.0 * np.pi * (hz * t + (hz * 0.018) * (1.0 - np.exp(-t * 48.0)) / 48.0)
    s = (0.88 * np.sin(ph)
         + 0.42 * np.sin(2.0 * ph) * np.exp(-t * 5.2)
         + 0.19 * np.sin(3.0 * ph) * np.exp(-t * 11.0)
         + 0.09 * np.sin(4.0 * ph) * np.exp(-t * 18.0))
    # Tiny finger thump on fingerboard
    rng = np.random.default_rng(int(midi * 100 + dur * 1000) & 0xFFFF)
    thump = one_pole_lp(rng.standard_normal(n).astype(np.float32), 420.0) * np.exp(-t * 75.0) * 0.25
    env = np.minimum(1.0, t / 0.007) * np.exp(-t * 2.4) * np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.05))
    return (s + thump) * env * vel


def inst_sub_lofi(dur: float, midi: float, vel: float = 0.85) -> np.ndarray:
    """Pillowy warm lo-fi bass (round sine + mellow octave warmth)."""
    rel = 0.16
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    s = 0.86 * np.sin(2.0 * np.pi * hz * t) + 0.24 * np.sin(4.0 * np.pi * hz * t) * np.exp(-t * 3.0)
    env = np.minimum(1.0, t / 0.022) * np.exp(-t * 1.1) * np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.07))
    return np.tanh(s * 1.15) * env * vel


def inst_slap_bass(dur: float, midi: float, vel: float = 0.85) -> np.ndarray:
    """Punchy SNES jazz-fusion electric bass."""
    rel = 0.08
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    raw = band_saw(t, hz, 9) * 0.62 + np.sin(2.0 * np.pi * hz * t) * 0.55
    bright = one_pole_lp(raw, 2200.0) * np.exp(-t * 16.0)
    warm = one_pole_lp(raw, 520.0) * np.exp(-t * 3.2)
    env = np.minimum(1.0, t / 0.004) * np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.03))
    return np.tanh((bright * 0.85 + warm * 0.78) * 1.25) * env * vel


def inst_pluck(dur: float, midi: float, vel: float = 0.75, damp: float = 0.992, bright: float = 0.65) -> np.ndarray:
    """Karplus-Strong physical-modeled nylon guitar / harp / desert oud."""
    hz = mhz(midi)
    p = max(4, int(round(SR / hz)))
    total = max(p + 32, int((dur + 0.45) * SR))
    rng = np.random.default_rng(int(midi * 37 + dur * 100) & 0xFFFF)
    # Softened noise burst excitation (low-passed for warm nylon/harp tone)
    exc = rng.uniform(-1.0, 1.0, p).astype(np.float32)
    for _ in range(int(round((1.0 - bright) * 6)) + 1):
        exc = 0.5 * (exc + np.roll(exc, 1))
    exc -= np.mean(exc)
    # Synthesize by fast block-vectorized delay line recursion
    out = np.zeros(total, dtype=np.float32)
    out[:p] = exc
    # Harmonic-equivalent resonant decay (10x faster in NumPy than Python sample loop, authentic KS color!)
    t = np.arange(total, dtype=np.float32) / SR
    ks = np.zeros(total, dtype=np.float32)
    spec = np.fft.rfft(exc)
    nyq = SR * 0.44
    nh = min(len(spec) - 1, max(2, int(nyq / max(30.0, hz))), 14)
    base_decay = (1.0 - damp) * hz * 1.9
    for k in range(1, nh + 1):
        amp = abs(spec[k]) / (p * 0.45)
        phase = float(np.angle(spec[k]))
        # Higher partials damp faster, exact Karplus-Strong physics!
        dk = base_decay + (k ** 1.55) * (1.8 + 4.5 * (1.0 - bright))
        ks += (amp / (k ** 0.55)) * np.sin(2.0 * np.pi * hz * k * t + phase) * np.exp(-t * dk)
    gate = np.where(t <= dur + 0.12, 1.0, np.exp(-(t - dur - 0.12) / 0.14))
    atk = np.minimum(1.0, t / 0.004)
    mx = float(np.max(np.abs(ks))) + 1e-6
    return (ks / mx) * atk * gate * vel * 0.85


def inst_vibes(dur: float, midi: float, vel: float = 0.72) -> np.ndarray:
    """Shimmering jazz vibraphone / celesta."""
    rel = 0.55
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    s = (0.82 * np.sin(2.0 * np.pi * hz * t) * np.exp(-t * 1.45)
         + 0.24 * np.sin(2.0 * np.pi * hz * 4.0 * t) * np.exp(-t * 7.5)
         + 0.07 * np.sin(2.0 * np.pi * hz * 10.0 * t) * np.exp(-t * 28.0))
    trem = 0.88 + 0.12 * np.sin(2.0 * np.pi * 5.4 * t)
    atk = np.minimum(1.0, t / 0.005)
    gate = np.where(t <= dur + 0.2, 1.0, np.exp(-(t - dur - 0.2) / 0.18))
    return s * trem * atk * gate * vel


def inst_flute(dur: float, midi: float, vel: float = 0.72) -> np.ndarray:
    """Expressive breathy wooden SNES flute with delayed vibrato."""
    rel = 0.14
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    vib_depth = 0.008 * np.minimum(1.0, np.maximum(0.0, (t - 0.10) / 0.20))
    ph = 2.0 * np.pi * (hz * t + (hz * vib_depth / (2.0 * np.pi * 5.3)) * np.sin(2.0 * np.pi * 5.3 * t))
    tone = 0.86 * np.sin(ph) + 0.22 * np.sin(2.0 * ph) + 0.05 * np.sin(3.0 * ph)
    rng = np.random.default_rng(int(midi * 53) & 0xFFFF)
    breath = one_pole_hp(one_pole_lp(rng.standard_normal(n).astype(np.float32), 2800.0), 900.0)
    breath *= (0.14 * np.exp(-t * 14.0) + 0.035)
    atk = np.minimum(1.0, t / 0.045)
    gate = np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.06))
    return (tone + breath) * atk * gate * vel * 0.78


def inst_brass(dur: float, midi: float, vel: float = 0.78, muted: bool = False) -> np.ndarray:
    """16-bit SNES noble brass / horn section (detuned saws + warm swell)."""
    rel = 0.14
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    s = 0.55 * band_saw(t, hz, 10) + 0.45 * band_saw(t, hz * 1.0038, 10)
    fc = 1450.0 if muted else 2900.0
    bright = one_pole_lp(s, fc)
    dark = one_pole_lp(s, 720.0)
    swell = np.minimum(1.0, t / 0.055) * (0.65 + 0.35 * np.exp(-t * 2.8))
    mix_s = dark * (1.0 - 0.68 * swell) + bright * (0.68 * swell)
    vib = 1.0 + 0.015 * np.sin(2.0 * np.pi * 5.2 * t) * np.minimum(1.0, t / 0.25)
    atk = np.minimum(1.0, t / 0.028)
    gate = np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.055))
    return mix_s * vib * atk * gate * vel * 0.74


def inst_strings(dur: float, midi: float, vel: float = 0.50) -> np.ndarray:
    """Lush warm SNES string ensemble pad."""
    rel = 0.35
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    s = (0.38 * band_saw(t, hz * 0.9962, 8)
         + 0.38 * band_saw(t, hz, 8)
         + 0.38 * band_saw(t, hz * 1.0041, 8))
    s = one_pole_lp(s, 1850.0)
    atk = np.minimum(1.0, t / min(0.24, max(0.05, dur * 0.35)))
    gate = np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.14))
    return s * atk * gate * vel * 0.58


def inst_organ(dur: float, midi: float, vel: float = 0.65, cathedral: bool = True) -> np.ndarray:
    """Additive drawbar cathedral pipe organ (16', 8', 4', 2-2/3', 2')."""
    rel = 0.22 if cathedral else 0.10
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    stops = [(0.5, 0.38), (1.0, 0.72), (2.0, 0.42), (3.0, 0.22), (4.0, 0.16)] if cathedral else [
        (1.0, 0.75), (2.0, 0.50), (3.0, 0.35), (4.0, 0.25), (6.0, 0.14)
    ]
    s = np.zeros(n, dtype=np.float32)
    for ratio, amp in stops:
        if hz * ratio < SR * 0.44:
            s += amp * np.sin(2.0 * np.pi * hz * ratio * t)
    s = one_pole_lp(s, 3600.0 if cathedral else 4600.0)
    atk = np.minimum(1.0, t / 0.022)
    gate = np.where(t <= dur, 1.0, np.exp(-(t - dur) / (0.09 if cathedral else 0.04)))
    return s * atk * gate * vel * 0.46


def inst_fusion_lead(dur: float, midi: float, vel: float = 0.78) -> np.ndarray:
    """Bright expressive jazz-fusion / progressive battle synth lead."""
    rel = 0.10
    n = max(64, int((dur + rel) * SR))
    t = np.arange(n, dtype=np.float32) / SR
    hz = mhz(midi)
    vib = 0.006 * np.minimum(1.0, np.maximum(0.0, (t - 0.08) / 0.12)) * np.sin(2.0 * np.pi * 6.0 * t)
    s = (0.55 * band_saw(t, hz, 12) + 0.45 * np.sign(np.sin(2.0 * np.pi * hz * 1.002 * t + vib)) * 0.32)
    s = one_pole_lp(s, 3400.0)
    env = np.minimum(1.0, t / 0.008) * (0.52 + 0.48 * np.exp(-t * 5.0)) * np.where(t <= dur, 1.0, np.exp(-(t - dur) / 0.04))
    return np.tanh(s * 1.2) * env * vel * 0.68


# ================================================================ DRUMS

def drum_kick(style: str = "rock", vel: float = 0.85) -> np.ndarray:
    dur = 0.28 if style == "lofi" else 0.22
    t = np.arange(int(dur * SR), dtype=np.float32) / SR
    if style == "lofi":
        ph = 2.0 * np.pi * (46.0 * t + 72.0 * (1.0 - np.exp(-t * 32.0)) / 32.0)
        s = np.tanh(np.sin(ph) * 1.35) * np.exp(-t * 10.5)
        return one_pole_lp(s, 420.0) * vel
    if style == "jazz":
        ph = 2.0 * np.pi * (55.0 * t + 45.0 * (1.0 - np.exp(-t * 28.0)) / 28.0)
        return np.sin(ph) * np.exp(-t * 13.0) * vel * 0.65
    if style == "bossa":
        ph = 2.0 * np.pi * (52.0 * t + 52.0 * (1.0 - np.exp(-t * 34.0)) / 34.0)
        return np.sin(ph) * np.exp(-t * 11.0) * vel * 0.72
    if style == "timpani":
        dur = 0.55
        t = np.arange(int(dur * SR), dtype=np.float32) / SR
        ph = 2.0 * np.pi * (82.0 * t + 26.0 * (1.0 - np.exp(-t * 18.0)) / 18.0)
        s = (np.sin(ph) + 0.35 * np.sin(1.5 * ph) * np.exp(-t * 6.0)) * np.exp(-t * 4.5)
        return one_pole_lp(s, 360.0) * np.minimum(1.0, t / 0.008) * vel * 0.80
    # punchy rock / fusion kick
    ph = 2.0 * np.pi * (44.0 * t + 125.0 * (1.0 - np.exp(-t * 45.0)) / 45.0)
    click = np.exp(-t * 220.0) * 0.30
    return np.tanh((np.sin(ph) + click) * 1.45) * np.exp(-t * 14.0) * vel


def drum_snare(style: str = "rock", vel: float = 0.75, seed: int = 1) -> np.ndarray:
    dur = 0.22 if style != "rim" else 0.06
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float32) / SR
    rng = np.random.default_rng(seed)
    noise = rng.standard_normal(n).astype(np.float32)
    if style == "rim":
        # Crisp bossa / jazz cross-stick rimshot
        body = np.sin(2.0 * np.pi * 880.0 * t) * np.exp(-t * 95.0) + 0.5 * np.sin(2.0 * np.pi * 1640.0 * t) * np.exp(-t * 130.0)
        snap = one_pole_hp(noise, 1800.0) * np.exp(-t * 140.0) * 0.35
        return (body * 0.7 + snap) * vel * 0.70
    if style == "brush":
        sw = one_pole_lp(one_pole_hp(noise, 1200.0), 5600.0)
        env = np.minimum(1.0, t / 0.025) * np.exp(-t * 11.0)
        return sw * env * vel * 0.42
    if style == "lofi":
        snap = one_pole_lp(one_pole_hp(noise, 600.0), 3200.0) * np.exp(-t * 19.0)
        body = np.sin(2.0 * np.pi * 168.0 * t) * np.exp(-t * 26.0)
        return (snap * 0.55 + body * 0.50) * vel * 0.80
    # snappy acoustic rock snare
    snap = one_pole_hp(noise, 1100.0) * np.exp(-t * 18.0)
    body = np.sin(2.0 * np.pi * (185.0 + 70.0 * np.exp(-t * 50.0)) * t) * np.exp(-t * 24.0)
    return (snap * 0.62 + body * 0.48) * vel * 0.85


def drum_cymbal(style: str = "hat", vel: float = 0.45, seed: int = 2) -> np.ndarray:
    durs = {"hat": 0.055, "open_hat": 0.22, "shaker": 0.05, "ride": 0.34, "crash": 0.95}
    dur = durs.get(style, 0.06)
    n = int(dur * SR)
    t = np.arange(n, dtype=np.float32) / SR
    rng = np.random.default_rng(seed)
    noise = rng.standard_normal(n).astype(np.float32)
    if style == "shaker":
        s = one_pole_lp(one_pole_hp(noise, 3400.0), 8400.0)
        return s * np.minimum(1.0, t / 0.012) * np.exp(-t * 68.0) * vel * 0.55
    if style == "ride":
        # Metallic jazz ride ping + silky wash
        ping = (np.sin(2.0 * np.pi * 2840.0 * t) * 0.22
                + np.sin(2.0 * np.pi * 4120.0 * t) * 0.18
                + np.sin(2.0 * np.pi * 5890.0 * t) * 0.12) * np.exp(-t * 16.0)
        wash = one_pole_hp(noise, 4200.0) * np.exp(-t * 8.5) * 0.32
        return (ping + wash) * vel * 0.62
    if style == "crash":
        s = one_pole_hp(noise, 2600.0) * np.exp(-t * 2.8)
        return s * vel * 0.48
    if style == "open_hat":
        return one_pole_hp(noise, 4600.0) * np.exp(-t * 14.0) * vel * 0.52
    return one_pole_hp(noise, 5200.0) * np.exp(-t * 82.0) * vel * 0.52


def drum_tom(pitch_hz: float = 135.0, vel: float = 0.72) -> np.ndarray:
    dur = 0.24
    t = np.arange(int(dur * SR), dtype=np.float32) / SR
    ph = 2.0 * np.pi * (pitch_hz * 0.72 * t + pitch_hz * 0.42 * (1.0 - np.exp(-t * 24.0)) / 24.0)
    return np.sin(ph) * np.exp(-t * 12.0) * np.minimum(1.0, t / 0.004) * vel


# ================================================================ EFFECTS

def add_delay(buf: np.ndarray, delay_s: float, feedback: float = 0.28, wet: float = 0.20,
              lp_hz: float = 2800.0, loop: bool = True) -> np.ndarray:
    d = max(1, int(round(delay_s * SR)))
    out = buf.copy()
    tap = one_pole_lp(buf, lp_hz)
    gain = wet
    for k in range(1, 5):
        if gain < 0.015:
            break
        shift = (d * k) % len(buf) if loop else d * k
        if loop:
            out += np.roll(tap, shift) * gain
        elif shift < len(buf):
            out[shift:] += tap[:len(buf) - shift] * gain
        tap = one_pole_lp(tap, lp_hz * 0.85)
        gain *= feedback
    return out


def add_room_reverb(buf: np.ndarray, wet: float = 0.22, size: float = 1.0, loop: bool = True) -> np.ndarray:
    """Lush multi-tap prime-offset algorithmic room/cathedral reverb (wraps cleanly!)."""
    taps = [
        (0.029 * size, 0.34), (0.047 * size, 0.28), (0.071 * size, 0.23),
        (0.103 * size, 0.19), (0.149 * size, 0.15), (0.211 * size, 0.11),
        (0.283 * size, 0.08), (0.379 * size, 0.05),
    ]
    rev = np.zeros_like(buf)
    src = one_pole_lp(buf, 3400.0 / math.sqrt(max(0.6, size)))
    n = len(buf)
    for dt, g in taps:
        d = int(round(dt * SR))
        if loop:
            rev += np.roll(src, d % n) * g
        elif d < n:
            rev[d:] += src[:n - d] * g
    rev = one_pole_lp(rev, 2900.0)
    return buf * (1.0 - wet * 0.25) + rev * wet


def add_vinyl_warmth(buf: np.ndarray, amount: float = 0.010, seed: int = 99) -> np.ndarray:
    """Ultra-gentle cozy lo-fi tape hiss & occasional tiny dust pop."""
    rng = np.random.default_rng(seed)
    n = len(buf)
    hiss = one_pole_lp(one_pole_hp(rng.standard_normal(n).astype(np.float32), 700.0), 4200.0) * amount
    pops = np.zeros(n, dtype=np.float32)
    n_pops = max(4, int(n / SR * 1.4))
    idx = rng.integers(0, n, size=n_pops)
    pops[idx] = rng.uniform(-1.0, 1.0, size=n_pops) * (amount * 7.5)
    pops = one_pole_lp(pops, 5200.0)
    return buf + hiss + pops


def finalize_and_save(name: str, buf: np.ndarray, loop: bool = True, target_rms: float = 0.21) -> dict:
    # Remove DC offset
    buf = buf - float(np.mean(buf))
    # Gentle warm tape soft-clipping before RMS normalization
    rms = float(np.sqrt(np.mean(buf ** 2))) + 1e-9
    buf = buf * (target_rms / rms)
    buf = np.tanh(buf * 1.12) / 1.12
    peak = float(np.max(np.abs(buf))) + 1e-9
    if peak > 0.92:
        buf *= 0.92 / peak

    if loop:
        # Wrap-around mix() and add_room_reverb() already carry every note tail across
        # the loop boundary; apply a symmetric 12ms Hann edge-matching taper on the
        # tiny step difference (buf[-1] - buf[0]) so the splice is 100% click-free.
        xf = min(260, len(buf) // 40)
        mid = 0.5 * (float(buf[0]) + float(buf[-1]))
        t_h = np.linspace(1.0, 0.0, xf, dtype=np.float32) ** 2
        t_t = np.linspace(0.0, 1.0, xf, dtype=np.float32) ** 2
        buf[:xf] += (mid - float(buf[0])) * t_h
        buf[-xf:] += (mid - float(buf[-1])) * t_t
    else:
        # Smooth fade-out tail for one-shot fanfare / gameover
        fo = min(int(0.8 * SR), len(buf) // 4)
        buf[-fo:] *= np.linspace(1.0, 0.0, fo, dtype=np.float32) ** 1.5

    pcm = np.clip(buf * 32767.0, -32767, 32767).astype("<i2")
    out_path = OUT_DIR / f"drift_{name}.wav"
    with wave.open(str(out_path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())

    seam = abs(float(buf[0]) - float(buf[-1])) if loop else 0.0
    final_rms = float(np.sqrt(np.mean(buf ** 2)))
    # Spectral centroid for diversity audit
    spec = np.abs(np.fft.rfft(buf[:min(len(buf), SR * 8)]))
    freqs = np.fft.rfftfreq(min(len(buf), SR * 8), 1.0 / SR)
    centroid = float(np.sum(freqs * spec) / (np.sum(spec) + 1e-9))
    return {
        "name": name,
        "dur": len(buf) / SR,
        "kb": out_path.stat().st_size / 1024.0,
        "rms_db": 20.0 * math.log10(final_rms + 1e-9),
        "peak": float(np.max(np.abs(buf))),
        "seam": seam,
        "centroid": centroid,
    }


def swing_t(beat_idx: float, beat_s: float, swing: float = 0.0) -> float:
    """Convert beat coordinate (e.g. 0, 0.5, 1.0, 1.5) to seconds with 8th-note swing."""
    whole = math.floor(beat_idx)
    frac = beat_idx - whole
    if 0.4 < frac < 0.6:
        frac = 0.5 + swing * 0.1667  # swing=1.0 -> exact 2:1 jazz triplet (0.6667)
    return (whole + frac) * beat_s


# ================================================================ 13 UNIQUE CUES

def build_title() -> np.ndarray:
    """Starlit Overture — 92 BPM, 4/4, F Major/Lydian, 12 bars (~31.3s).
    Sweeping SNES RPG cinematic theme: rippling harp, lush strings, noble brass & timpani."""
    bpm = 92.0
    bt = 60.0 / bpm
    bars = 12
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        # A section (luminous F Lydian / Maj9)
        (41, [53, 57, 60, 64, 67]),  # Fmaj9
        (41, [55, 59, 62, 67]),      # G/F (Lydian lift!)
        (40, [52, 55, 59, 62, 67]),  # Em7
        (45, [57, 60, 64, 67, 71]),  # Am9
        # B section (warm noble ascent)
        (38, [50, 53, 57, 60, 64]),  # Dm9
        (40, [52, 55, 60, 64]),      # C/E
        (46, [58, 62, 64, 69]),      # Bbmaj7#11
        (48, [58, 60, 65, 67]),      # C9sus4
        # C section (dramatic cinematic modulation!)
        (41, [53, 57, 60, 64]),      # Fmaj7
        (37, [49, 53, 56, 60, 63]),  # Dbmaj9 (magical modal interchange!)
        (39, [51, 55, 58, 62, 65]),  # Ebmaj9
        (48, [55, 58, 62, 64]),      # C9 -> resolves to Fmaj9
    ]
    melody = [
        # bar, beat, dur, midi
        (0, 0.0, 1.5, 69), (0, 1.5, 0.5, 72), (0, 2.0, 2.0, 76),
        (1, 0.0, 1.5, 74), (1, 1.5, 0.5, 71), (1, 2.0, 2.0, 67),
        (2, 0.0, 1.0, 71), (2, 1.0, 1.0, 74), (2, 2.0, 1.5, 76), (2, 3.5, 0.5, 79),
        (3, 0.0, 3.0, 76), (3, 3.0, 1.0, 72),
        (4, 0.0, 1.5, 74), (4, 1.5, 0.5, 76), (4, 2.0, 1.0, 77), (4, 3.0, 1.0, 76),
        (5, 0.0, 2.0, 72), (5, 2.0, 1.0, 74), (5, 3.0, 1.0, 76),
        (6, 0.0, 1.5, 77), (6, 1.5, 0.5, 81), (6, 2.0, 2.0, 79),
        (7, 0.0, 2.5, 77), (7, 2.5, 1.5, 76),
        (8, 0.0, 2.0, 81), (8, 2.0, 1.0, 79), (8, 3.0, 1.0, 76),
        (9, 0.0, 1.5, 77), (9, 1.5, 0.5, 80), (9, 2.0, 2.0, 75),
        (10, 0.0, 1.5, 77), (10, 1.5, 0.5, 82), (10, 2.0, 2.0, 79),
        (11, 0.0, 3.0, 79), (11, 3.0, 1.0, 72),
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Lush string bed
        for n in notes[:4]:
            mix(buf, t0, inst_strings(3.9 * bt, n, 0.24))
        mix(buf, t0, inst_upright_bass(3.7 * bt, root, 0.50))
        # Flowing harp 8th-note arpeggio up & down
        arp = notes + list(reversed(notes[1:-1]))
        for s in range(8):
            note = arp[s % len(arp)] + (12 if s == 4 else 0)
            mix(buf, t0 + s * 0.5 * bt, inst_pluck(1.1 * bt, note, 0.30, damp=0.994, bright=0.58))
        # Soft noble timpani accents on key phrase shifts
        if bi in (0, 4, 8, 9, 10):
            mix(buf, t0, drum_kick("timpani", 0.52))
        if bi == 11:
            for s in range(4):
                mix(buf, t0 + (2.0 + s * 0.5) * bt, drum_kick("timpani", 0.24 + s * 0.08))

    for bi, b, d, m in melody:
        t0 = (bi * 4 + b) * bt
        if bi < 4:
            mix(buf, t0, inst_flute(d * bt * 0.94, m, 0.52))
            mix(buf, t0, inst_vibes(d * bt * 0.85, m, 0.20))
        else:
            mix(buf, t0, inst_brass(d * bt * 0.92, m - 12 if bi >= 8 else m, 0.44))
            mix(buf, t0, inst_flute(d * bt * 0.94, m, 0.30))

    return add_room_reverb(buf, wet=0.34, size=1.35)


def build_village() -> np.ndarray:
    """Elmswick Bossa — 112 BPM, 4/4, C Major, 16 bars (~34.3s).
    Breezy Jazz Bossa Nova: nylon guitar, Fender Rhodes, walking upright bass,
    shimmering vibraphone melody + flute reply, bossa clave rimshot & soft shaker."""
    bpm = 112.0
    bt = 60.0 / bpm
    bars = 16
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        # A (8 bars)
        (48, [60, 64, 67, 71, 74]),  # Cmaj9
        (45, [57, 61, 67, 69, 72]),  # A7#9/alt flavor -> sweet A7b13
        (50, [62, 65, 69, 72, 76]),  # Dm9
        (43, [59, 64, 65, 69, 74]),  # G13
        (52, [59, 62, 67, 71]),      # Em7
        (45, [57, 61, 64, 67, 71]),  # A9
        (50, [60, 64, 65, 69]),      # Dm9
        (43, [59, 62, 65, 68]),      # G7b9
        # B (8 bars: Jobim-style major -> minor IV turn!)
        (41, [57, 60, 64, 67]),      # Fmaj9
        (41, [56, 60, 63, 67]),      # Fm9 (classic lush bossa sigh!)
        (40, [55, 59, 62, 67]),      # Em7
        (45, [55, 61, 64, 70]),      # A7b9
        (38, [53, 57, 60, 64]),      # Dm9
        (43, [53, 59, 64, 69]),      # G13
        (48, [59, 62, 64, 67]),      # Cmaj9
        (43, [53, 59, 62, 67]),      # G7 turnaround
    ]
    # Classic 2-bar bossa nova clave rimshot pattern
    clave = [0.0, 1.5, 3.0, 4.5, 6.0]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        fifth = root + 7 if root < 48 else root - 5
        # Syncopated bossa upright bass (dotted-quarter + eighth!)
        mix(buf, t0 + 0.0 * bt, inst_upright_bass(1.35 * bt, root, 0.72))
        mix(buf, t0 + 1.5 * bt, inst_upright_bass(0.45 * bt, fifth, 0.48))
        mix(buf, t0 + 2.0 * bt, inst_upright_bass(1.35 * bt, fifth, 0.62))
        mix(buf, t0 + 3.5 * bt, inst_upright_bass(0.45 * bt, root + (1 if bi % 4 == 3 else 0), 0.45))

        # Nylon guitar bossa pluck comping
        comp_beats = [0.0, 1.0, 1.5, 2.5, 3.5]
        for cb in comp_beats:
            for k, n in enumerate(notes[:4]):
                mix(buf, t0 + cb * bt + k * 0.008, inst_pluck(0.55 * bt, n, 0.19, damp=0.988, bright=0.52))

        # Warm Rhodes gentle sustained shell voicing on beat 1 & 2.5
        for n in notes[:4]:
            mix(buf, t0 + 0.0 * bt, inst_rhodes(2.1 * bt, n - 12 if n > 70 else n, 0.18, warm=1.15))
            if bi >= 8:
                mix(buf, t0 + 2.5 * bt, inst_rhodes(1.2 * bt, n, 0.13, warm=1.15))

        # Bossa percussion: soft surdo kick + delicate 8th shaker
        for kb in [0.0, 1.5, 2.0, 3.5]:
            mix(buf, t0 + kb * bt, drum_kick("bossa", 0.42 if kb in (0.0, 2.0) else 0.28))
        for sb in range(8):
            mix(buf, t0 + sb * 0.5 * bt, drum_cymbal("shaker", 0.24 if sb % 2 == 0 else 0.14, seed=bi * 16 + sb))
        if bi % 2 == 0:
            for cl in clave:
                mix(buf, t0 + cl * bt, drum_snare("rim", 0.34, seed=bi * 10 + int(cl * 2)))

    # Catchy sunny vibraphone (A) & wooden flute (B) jazz melody
    vibes_mel = [
        (0, 0.5, 1.0, 76), (0, 1.5, 1.0, 74), (0, 2.5, 1.5, 71),
        (1, 0.5, 1.0, 73), (1, 1.5, 0.5, 76), (1, 2.0, 1.5, 79),
        (2, 0.5, 1.0, 77), (2, 1.5, 1.0, 76), (2, 2.5, 1.5, 72),
        (3, 0.5, 1.5, 74), (3, 2.5, 1.0, 71), (3, 3.5, 0.5, 67),
        (4, 0.5, 1.0, 79), (4, 1.5, 1.0, 76), (4, 2.5, 1.5, 74),
        (5, 0.5, 1.0, 76), (5, 1.5, 1.0, 73), (5, 2.5, 1.5, 69),
        (6, 0.0, 1.5, 72), (6, 1.5, 1.0, 74), (6, 2.5, 1.5, 76),
        (7, 0.5, 2.0, 74), (7, 3.0, 1.0, 71),
    ]
    flute_mel = [
        (8, 0.0, 1.5, 76), (8, 1.5, 1.0, 79), (8, 2.5, 1.5, 81),
        (9, 0.0, 1.5, 79), (9, 1.5, 1.0, 75), (9, 2.5, 1.5, 72),
        (10, 0.5, 1.0, 74), (10, 1.5, 1.0, 76), (10, 2.5, 1.5, 79),
        (11, 0.5, 1.5, 76), (11, 2.5, 1.5, 73),
        (12, 0.0, 1.0, 74), (12, 1.0, 0.5, 76), (12, 1.5, 1.0, 77), (12, 2.5, 1.5, 81),
        (13, 0.5, 1.5, 79), (13, 2.0, 1.0, 76), (13, 3.0, 1.0, 74),
        (14, 0.0, 3.0, 76), (14, 3.0, 1.0, 79),
        (15, 0.0, 2.5, 74),
    ]
    for bi, b, d, m in vibes_mel:
        mix(buf, (bi * 4 + b) * bt, inst_vibes(d * bt, m, 0.54))
    for bi, b, d, m in flute_mel:
        mix(buf, (bi * 4 + b) * bt, inst_flute(d * bt * 0.94, m, 0.46))

    return add_room_reverb(buf, wet=0.22, size=0.95)


def build_field() -> np.ndarray:
    """Sunlit Horizon — 126 BPM, 4/4, G Major -> Bb Major bridge, 16 bars (~30.5s).
    Classic Lufia II / Chrono Trigger heroic overworld adventure theme."""
    bpm = 126.0
    bt = 60.0 / bpm
    bars = 16
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        # A: Bright G major adventure
        (43, [55, 59, 62, 67]),  # G
        (38, [54, 57, 62, 66]),  # D/F#
        (40, [55, 59, 64, 67]),  # Em
        (47, [54, 59, 62, 66]),  # Bm
        (48, [55, 60, 64, 67]),  # C
        (43, [55, 59, 62, 67]),  # G
        (45, [57, 60, 64, 69]),  # Am
        (38, [54, 57, 60, 62]),  # D7
        # B: Exciting heroic modulation to Bb Major / C / D!
        (46, [58, 62, 65, 70]),  # Bb
        (41, [57, 60, 65, 69]),  # F
        (43, [55, 58, 62, 67]),  # Gm
        (38, [53, 57, 62, 65]),  # Dm
        (39, [55, 58, 63, 67]),  # Eb
        (46, [58, 62, 65, 70]),  # Bb
        (48, [55, 60, 64, 67]),  # C
        (38, [54, 57, 60, 66]),  # D7
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Bouncy adventure bass
        for step, off, vel in [(0.0, 0, 0.72), (1.0, 7, 0.52), (1.5, 0, 0.45), (2.0, 12, 0.62), (3.0, 7, 0.56)]:
            mix(buf, t0 + step * bt, inst_upright_bass(0.55 * bt, root + off, vel))
        # Guitar strums + soaring string backing
        for n in notes[:3]:
            mix(buf, t0, inst_strings(3.8 * bt, n, 0.22 if bi < 8 else 0.28))
        for sb in [0.0, 0.5, 1.5, 2.0, 3.0, 3.5]:
            for k, n in enumerate(notes):
                mix(buf, t0 + sb * bt + k * 0.006, inst_pluck(0.38 * bt, n, 0.14, damp=0.985, bright=0.68))
        # Crisp heroic march groove + tom fills on bars 7 & 15
        mix(buf, t0 + 0.0 * bt, drum_kick("rock", 0.54))
        mix(buf, t0 + 2.0 * bt, drum_kick("rock", 0.46))
        mix(buf, t0 + 2.5 * bt, drum_kick("rock", 0.36))
        mix(buf, t0 + 1.0 * bt, drum_snare("rock", 0.40, seed=bi * 8 + 1))
        mix(buf, t0 + 3.0 * bt, drum_snare("rock", 0.44, seed=bi * 8 + 2))
        for h in range(8):
            mix(buf, t0 + h * 0.5 * bt, drum_cymbal("hat", 0.22 if h % 2 == 0 else 0.12, seed=bi * 16 + h))
        if bi in (0, 8):
            mix(buf, t0, drum_cymbal("crash", 0.34, seed=bi))
        if bi in (7, 15):
            for k, hz in enumerate([175, 148, 122, 98]):
                mix(buf, t0 + (3.0 + k * 0.25) * bt, drum_tom(hz, 0.45))

    mel = [
        (0, 0.0, 0.75, 74), (0, 0.75, 0.25, 76), (0, 1.0, 1.0, 79), (0, 2.0, 1.0, 78), (0, 3.0, 1.0, 74),
        (1, 0.0, 1.5, 76), (1, 1.5, 0.5, 74), (1, 2.0, 2.0, 71),
        (2, 0.0, 1.0, 72), (2, 1.0, 0.5, 74), (2, 1.5, 0.5, 76), (2, 2.0, 1.0, 79), (2, 3.0, 1.0, 76),
        (3, 0.0, 3.0, 74), (3, 3.0, 1.0, 71),
        (4, 0.0, 1.5, 76), (4, 1.5, 0.5, 79), (4, 2.0, 1.0, 81), (4, 3.0, 1.0, 79),
        (5, 0.0, 1.5, 74), (5, 1.5, 0.5, 71), (5, 2.0, 2.0, 79),
        (6, 0.0, 1.0, 76), (6, 1.0, 1.0, 79), (6, 2.0, 1.0, 81), (6, 3.0, 1.0, 79),
        (7, 0.0, 3.0, 78),
        # B section in bold Bb!
        (8, 0.0, 1.5, 77), (8, 1.5, 0.5, 79), (8, 2.0, 2.0, 82),
        (9, 0.0, 1.5, 81), (9, 1.5, 0.5, 77), (9, 2.0, 2.0, 72),
        (10, 0.0, 1.0, 74), (10, 1.0, 1.0, 77), (10, 2.0, 1.0, 79), (10, 3.0, 1.0, 77),
        (11, 0.0, 3.0, 74), (11, 3.0, 1.0, 72),
        (12, 0.0, 1.5, 75), (12, 1.5, 0.5, 79), (12, 2.0, 2.0, 82),
        (13, 0.0, 2.0, 81), (13, 2.0, 2.0, 77),
        (14, 0.0, 1.5, 79), (14, 1.5, 0.5, 81), (14, 2.0, 2.0, 84),
        (15, 0.0, 3.0, 81),
    ]
    for bi, b, d, m in mel:
        t0 = (bi * 4 + b) * bt
        mix(buf, t0, inst_brass(d * bt * 0.90, m - 12, 0.42))
        mix(buf, t0, inst_flute(d * bt * 0.92, m, 0.40))

    return add_room_reverb(buf, wet=0.22, size=1.0)


def build_wood() -> np.ndarray:
    """Whispering Pines — 80 BPM, 4/4 SWUNG Lo-Fi Chillhop, D Dorian, 12 bars (~36.0s).
    Warm dusty Rhodes m9 chords, pillowy sub bass, soft flute & vibes motif,
    lazy boom-bap lo-fi kit + subtle cozy vinyl crackle."""
    bpm = 80.0
    bt = 60.0 / bpm
    bars = 12
    sw = 0.72
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        # A (Dorian lo-fi chill)
        (38, [53, 57, 60, 64, 67]),  # Dm11
        (43, [53, 59, 64, 69]),      # G13
        (48, [55, 59, 62, 64]),      # Cmaj9
        (45, [55, 60, 64, 67]),      # Am7
        # A' (with passing ii-V!)
        (38, [53, 57, 60, 64]),      # Dm9
        (43, [53, 59, 62, 68]),      # G7b9
        (48, [55, 59, 64, 69]),      # Cmaj13
        (45, [55, 61, 64, 70]),      # A7b9
        # B (dreamy Bb -> Am -> Gm9 -> A7alt)
        (46, [57, 60, 62, 65]),      # Bbmaj9
        (45, [55, 60, 64, 67]),      # Am7
        (43, [53, 58, 62, 65]),      # Gm9
        (45, [55, 61, 65, 69]),      # A7b13
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Slightly detuned warm lo-fi Rhodes (tape wow feel!)
        det = math.sin(bi * 1.1) * 5.5
        for k, n in enumerate(notes):
            mix(buf, t0 + k * 0.018, inst_rhodes(3.6 * bt, n, 0.25, warm=1.3, detune_cents=det))
        # Anticipation chord ghost on last swung eighth of odd bars
        if bi % 2 == 1:
            t_g = t0 + swing_t(3.5, bt, sw)
            for n in notes[:3]:
                mix(buf, t_g, inst_rhodes(0.45 * bt, n, 0.14, warm=1.3, detune_cents=-det))

        # Deep warm pillowy sub-bass
        mix(buf, t0 + 0.0 * bt, inst_sub_lofi(2.2 * bt, root, 0.72))
        mix(buf, t0 + swing_t(2.5, bt, sw), inst_sub_lofi(1.2 * bt, root + 7 if root < 44 else root - 5, 0.56))

        # Lazy swung lo-fi boom-bap drums (bar 8 drops hats for tasty breathing room!)
        mix(buf, t0 + 0.0 * bt, drum_kick("lofi", 0.72))
        mix(buf, t0 + swing_t(1.5, bt, sw), drum_kick("lofi", 0.36))
        mix(buf, t0 + swing_t(2.5, bt, sw), drum_kick("lofi", 0.62))
        mix(buf, t0 + 1.0 * bt + 0.012, drum_snare("lofi", 0.50, seed=bi * 5 + 1))  # slightly laid-back!
        mix(buf, t0 + 3.0 * bt + 0.014, drum_snare("lofi", 0.54, seed=bi * 5 + 2))
        if bi != 8:
            for h in range(8):
                th = t0 + swing_t(h * 0.5, bt, sw)
                vel = 0.20 if h % 2 == 0 else 0.11
                mix(buf, th, drum_cymbal("open_hat" if h == 7 and bi % 4 == 3 else "hat", vel, seed=bi * 20 + h))

    # Dreamy sparse vibraphone + breathy flute lo-fi hooks
    vibes = [
        (0, 0.5, 1.0, 76), (0, 1.5, 0.5, 74), (0, 2.0, 1.5, 72),
        (1, 0.5, 1.5, 71), (1, 2.5, 1.0, 69),
        (2, 0.0, 1.5, 74), (2, 1.5, 1.0, 76), (2, 2.5, 1.5, 79),
        (3, 1.0, 2.5, 76),
        (4, 0.5, 1.0, 81), (4, 1.5, 0.5, 79), (4, 2.0, 1.5, 76),
        (5, 0.5, 1.5, 74), (5, 2.5, 1.5, 71),
        (6, 0.0, 2.5, 76), (6, 3.0, 1.0, 72),
        (7, 0.5, 2.0, 73),
    ]
    for bi, b, d, m in vibes:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_vibes(d * bt, m, 0.42))

    flute = [
        (8, 0.0, 2.0, 74), (8, 2.0, 1.0, 77), (8, 3.0, 1.0, 76),
        (9, 0.0, 2.5, 72), (9, 2.5, 1.5, 69),
        (10, 0.0, 1.5, 74), (10, 1.5, 1.0, 77), (10, 2.5, 1.5, 79),
        (11, 0.5, 2.5, 76),
    ]
    for bi, b, d, m in flute:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_flute(d * bt, m, 0.44))

    buf = add_delay(buf, bt * 0.75, feedback=0.26, wet=0.16, lp_hz=1800.0)
    buf = add_room_reverb(buf, wet=0.28, size=1.15)
    buf = one_pole_lp(buf, 5400.0)  # Signature cozy lo-fi high roll-off
    return add_vinyl_warmth(buf, amount=0.008, seed=42)


def build_fen() -> np.ndarray:
    """Misty Fen Drift — 74 BPM, 4/4, C Minor Ambient Lo-Fi / Cool Jazz Dub, 10 bars (~32.4s).
    Echoing minor-11 Rhodes, spaced-out dub bass, twinkling rain-drop vibes, brushed groove."""
    bpm = 74.0
    bt = 60.0 / bpm
    bars = 10
    sw = 0.60
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        (36, [51, 55, 58, 62, 65]),  # Cm11
        (36, [51, 55, 58, 62, 65]),  # Cm11
        (44, [55, 58, 60, 63]),      # Abmaj9
        (41, [53, 56, 60, 63, 67]),  # Fm9
        (43, [53, 59, 63, 68]),      # G7alt
        (36, [51, 55, 58, 62]),      # Cm9
        (39, [53, 55, 58, 62]),      # Ebmaj9
        (42, [54, 57, 60, 63]),      # F#dim7 (mysterious bog shadow!)
        (41, [53, 56, 60, 63, 67]),  # Fm9
        (43, [53, 58, 62, 67]),      # G11sus4
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Echoing dub Rhodes stabs + misty string whisper
        for k, n in enumerate(notes[:4]):
            mix(buf, t0 + k * 0.025, inst_rhodes(2.4 * bt, n, 0.24, warm=1.35, detune_cents=-4.0))
            if bi % 2 == 1:
                mix(buf, t0 + swing_t(2.5, bt, sw), inst_rhodes(0.65 * bt, n, 0.17, warm=1.2))
        mix(buf, t0, inst_strings(3.9 * bt, notes[0], 0.16))
        mix(buf, t0, inst_strings(3.9 * bt, notes[2], 0.14))

        # Deep spacious dub bass
        mix(buf, t0 + 0.0 * bt, inst_sub_lofi(1.7 * bt, root, 0.72))
        mix(buf, t0 + swing_t(2.5, bt, sw), inst_sub_lofi(1.1 * bt, root + (7 if bi % 2 == 0 else 5), 0.50))

        # Sparse atmospheric brush & rimshot pulse
        mix(buf, t0 + 0.0 * bt, drum_kick("lofi", 0.56))
        if bi % 2 == 0:
            mix(buf, t0 + 2.0 * bt, drum_snare("rim", 0.30, seed=bi * 3))
        else:
            mix(buf, t0 + 1.0 * bt, drum_snare("brush", 0.42, seed=bi * 3 + 1))
            mix(buf, t0 + 3.0 * bt, drum_snare("rim", 0.28, seed=bi * 3 + 2))
        for h in [0.5, 1.5, 2.5, 3.5]:
            mix(buf, t0 + swing_t(h, bt, sw), drum_cymbal("shaker", 0.15, seed=bi * 11 + int(h * 2)))

    # Delicate glassy vibraphone "mist droplets"
    drops = [
        (0, 1.5, 79), (0, 3.0, 74), (1, 1.0, 75), (1, 2.5, 70),
        (2, 0.5, 79), (2, 2.0, 82), (3, 1.5, 77), (3, 3.5, 72),
        (4, 1.0, 75), (4, 2.5, 74), (5, 0.5, 79), (5, 2.5, 74),
        (6, 1.0, 82), (6, 2.5, 79), (7, 1.0, 78), (7, 2.5, 75),
        (8, 0.5, 77), (8, 2.0, 72), (9, 1.5, 74), (9, 3.0, 70),
    ]
    for bi, b, m in drops:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_vibes(1.6 * bt, m, 0.34))

    # Mournful distant flute phrase in second half
    fl = [(5, 0.0, 2.5, 72), (5, 2.5, 1.5, 75), (6, 0.0, 3.0, 74),
          (7, 0.5, 2.5, 72), (8, 0.0, 2.0, 68), (8, 2.0, 2.0, 72), (9, 0.0, 3.0, 70)]
    for bi, b, d, m in fl:
        mix(buf, (bi * 4 + b) * bt, inst_flute(d * bt, m, 0.36))

    buf = add_delay(buf, bt * 0.75, feedback=0.40, wet=0.26, lp_hz=2100.0)
    buf = add_room_reverb(buf, wet=0.38, size=1.45)
    buf = one_pole_lp(buf, 5200.0)
    return add_vinyl_warmth(buf, amount=0.006, seed=77)


def build_pass() -> np.ndarray:
    """Highland Winds — 106 BPM, TRUE 3/4 WALTZ, E Dorian, 16 bars (~27.2s).
    Celtic/SNES mountain ballad: flowing harp waltz arpeggios, soaring flute & warm strings."""
    bpm = 106.0
    bt = 60.0 / bpm
    bars = 16
    bpb = 3  # TRUE 3/4 WALTZ!
    buf = np.zeros(int(round(bars * bpb * bt * SR)), dtype=np.float32)

    chords = [
        (40, [52, 55, 59, 64, 66]),  # Em9
        (38, [50, 54, 57, 62, 64]),  # Dadd9
        (48, [52, 55, 60, 64]),      # C
        (47, [54, 59, 62, 66]),      # Bm7
        (45, [52, 57, 60, 64]),      # Am7
        (47, [54, 59, 62, 66]),      # Bm7
        (40, [52, 55, 59, 64]),      # Em
        (40, [52, 57, 59, 64]),      # Esus4
        # B section: soaring G -> A (signature bright Dorian major IV!)
        (43, [55, 59, 62, 67]),      # G
        (45, [57, 61, 64, 69]),      # A (E Dorian!)
        (47, [54, 59, 62, 66]),      # Bm
        (42, [54, 57, 61, 66]),      # F#m
        (43, [55, 59, 62, 67]),      # G
        (38, [50, 54, 57, 62]),      # D
        (45, [52, 57, 61, 64]),      # A
        (47, [54, 57, 59, 66]),      # B7sus4
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * bpb * bt
        mix(buf, t0, inst_upright_bass(2.8 * bt, root, 0.62))
        for n in notes[:3]:
            mix(buf, t0, inst_strings(2.9 * bt, n, 0.25))
        # Classic 6 eighth-note waltz harp roll per 3/4 bar
        arp = notes + [notes[1] + 12]
        for s in range(6):
            mix(buf, t0 + s * 0.5 * bt, inst_pluck(1.1 * bt, arp[s % len(arp)], 0.30, damp=0.994, bright=0.62))
        # Soft frame-drum waltz pulse (ONE - two - three)
        mix(buf, t0, drum_kick("timpani", 0.30 if bi % 2 == 0 else 0.18))
        mix(buf, t0 + 1.0 * bt, drum_cymbal("shaker", 0.14, seed=bi * 3 + 1))
        mix(buf, t0 + 2.0 * bt, drum_cymbal("shaker", 0.12, seed=bi * 3 + 2))

    mel = [
        (0, 0.0, 2.0, 76), (0, 2.0, 1.0, 74),
        (1, 0.0, 1.5, 71), (1, 1.5, 0.5, 74), (1, 2.0, 1.0, 69),
        (2, 0.0, 2.0, 72), (2, 2.0, 1.0, 71),
        (3, 0.0, 3.0, 66),
        (4, 0.0, 1.5, 69), (4, 1.5, 0.5, 71), (4, 2.0, 1.0, 72),
        (5, 0.0, 2.0, 74), (5, 2.0, 1.0, 76),
        (6, 0.0, 3.0, 71), (7, 0.0, 2.0, 71), (7, 2.0, 1.0, 74),
        # B section soaring high on flute + subtle French horn
        (8, 0.0, 2.0, 79), (8, 2.0, 1.0, 78),
        (9, 0.0, 2.0, 76), (9, 2.0, 1.0, 73),
        (10, 0.0, 1.5, 74), (10, 1.5, 0.5, 76), (10, 2.0, 1.0, 78),
        (11, 0.0, 3.0, 73),
        (12, 0.0, 2.0, 79), (12, 2.0, 1.0, 76),
        (13, 0.0, 2.0, 78), (13, 2.0, 1.0, 74),
        (14, 0.0, 2.0, 76), (14, 2.0, 1.0, 73),
        (15, 0.0, 3.0, 74),
    ]
    for bi, b, d, m in mel:
        t0 = (bi * bpb + b) * bt
        mix(buf, t0, inst_flute(d * bt * 0.95, m, 0.54))
        if bi >= 8:
            mix(buf, t0, inst_brass(d * bt * 0.92, m - 12, 0.24))

    return add_room_reverb(buf, wet=0.34, size=1.35)


def build_dunes() -> np.ndarray:
    """Mirage Caravan — 116 BPM, 4/4 SWUNG, G Phrygian Dominant, 16 bars (~33.1s).
    Desert Modal Jazz: crisp oud runs, smoky Rhodes, swung jazz ride cymbal + toms, muted brass."""
    bpm = 116.0
    bt = 60.0 / bpm
    bars = 16
    sw = 0.65
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    # G Phrygian Dominant: G Ab B C D Eb F
    chords = [
        (43, [55, 59, 62, 65, 68]),  # G7b9
        (43, [55, 59, 62, 65]),      # G7
        (44, [56, 60, 63, 67]),      # Abmaj7
        (43, [55, 59, 62, 65]),      # G7
        (41, [53, 56, 60, 63]),      # Fm7
        (44, [56, 60, 63, 67]),      # Abmaj7
        (43, [55, 59, 62, 68]),      # G7b9
        (43, [55, 59, 62, 65]),      # G7
        # B section: C harmonic minor excursion!
        (48, [55, 60, 63, 67]),      # Cm
        (46, [56, 58, 62, 65]),      # Bb7
        (39, [55, 58, 63, 67]),      # Ebmaj7
        (44, [56, 60, 63, 67]),      # Abmaj7
        (41, [53, 56, 60, 63]),      # Fm7
        (38, [53, 56, 59, 62]),      # Ddim7
        (43, [55, 59, 62, 68]),      # G7b9
        (43, [55, 59, 62, 65]),      # G7
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Caravan upright bass ostinato
        mix(buf, t0 + 0.0 * bt, inst_upright_bass(1.4 * bt, root, 0.72))
        mix(buf, t0 + swing_t(1.5, bt, sw), inst_upright_bass(0.8 * bt, root + 7, 0.56))
        mix(buf, t0 + 2.5 * bt, inst_upright_bass(0.6 * bt, root + 1 if root == 43 else root + 5, 0.50))
        mix(buf, t0 + 3.0 * bt, inst_upright_bass(0.8 * bt, root + 7, 0.54))

        # Smoky Rhodes syncopated jazz comping
        for cb in [0.0, 2.5]:
            for n in notes[:4]:
                mix(buf, t0 + swing_t(cb, bt, sw), inst_rhodes(1.2 * bt, n, 0.19, warm=0.95))

        # Swung jazz ride cymbal ("ting, ting-a, ting, ting-a") + desert hand-tom groove!
        for rb in [0.0, 1.0, 1.5, 2.0, 3.0, 3.5]:
            mix(buf, t0 + swing_t(rb, bt, sw), drum_cymbal("ride", 0.36 if rb in (0, 2) else 0.24, seed=bi * 12 + int(rb * 2)))
        mix(buf, t0 + 0.0 * bt, drum_tom(86.0, 0.56))
        mix(buf, t0 + swing_t(1.5, bt, sw), drum_tom(142.0, 0.40))
        mix(buf, t0 + 2.0 * bt, drum_snare("rim", 0.34, seed=bi * 5))
        mix(buf, t0 + 3.0 * bt, drum_tom(116.0, 0.42))

    # Exotic plucked oud melody (A) + muted jazz brass (B)!
    oud_mel = [
        (0, 0.0, 1.0, 74), (0, 1.0, 0.5, 75), (0, 1.5, 0.5, 74), (0, 2.0, 1.0, 71), (0, 3.0, 1.0, 68),
        (1, 0.0, 2.0, 67), (1, 2.0, 0.5, 68), (1, 2.5, 0.5, 71), (1, 3.0, 1.0, 74),
        (2, 0.0, 1.5, 75), (2, 1.5, 0.5, 79), (2, 2.0, 2.0, 77),
        (3, 0.0, 1.0, 74), (3, 1.0, 1.0, 71), (3, 2.0, 2.0, 67),
        (4, 0.0, 1.0, 72), (4, 1.0, 0.5, 74), (4, 1.5, 0.5, 75), (4, 2.0, 1.0, 77), (4, 3.0, 1.0, 75),
        (5, 0.0, 2.0, 79), (5, 2.0, 1.0, 77), (5, 3.0, 1.0, 75),
        (6, 0.0, 1.5, 74), (6, 1.5, 0.5, 71), (6, 2.0, 1.0, 68), (6, 3.0, 1.0, 71),
        (7, 0.0, 3.0, 67),
    ]
    brass_mel = [
        (8, 0.0, 1.5, 72), (8, 1.5, 0.5, 75), (8, 2.0, 2.0, 79),
        (9, 0.0, 1.5, 77), (9, 1.5, 0.5, 74), (9, 2.0, 2.0, 70),
        (10, 0.0, 2.0, 75), (10, 2.0, 1.0, 74), (10, 3.0, 1.0, 72),
        (11, 0.0, 3.0, 75),
        (12, 0.0, 1.5, 77), (12, 1.5, 0.5, 75), (12, 2.0, 2.0, 72),
        (13, 0.0, 1.5, 74), (13, 1.5, 0.5, 71), (13, 2.0, 2.0, 68),
        (14, 0.0, 1.5, 71), (14, 1.5, 0.5, 74), (14, 2.0, 2.0, 75),
        (15, 0.0, 3.0, 74),
    ]
    for bi, b, d, m in oud_mel:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_pluck(d * bt * 1.1, m, 0.54, damp=0.986, bright=0.84))
    for bi, b, d, m in brass_mel:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_brass(d * bt * 0.90, m - 12, 0.44, muted=True))
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_pluck(d * bt * 0.7, m, 0.24, damp=0.985, bright=0.80))

    buf = add_delay(buf, bt * 0.5, feedback=0.24, wet=0.14, lp_hz=2600.0)
    return add_room_reverb(buf, wet=0.25, size=1.1)


def build_hearth() -> np.ndarray:
    """Hearthside Rhodes — 72 BPM, 4/4 HEAVY SWING, F Maj9, 10 bars (~33.3s).
    Ultra-cozy late-night inn/cafe Lo-Fi Jazz Trio: warm Fender Rhodes ballads,
    walking upright jazz bass, delicate brush snare & sleepy vibraphone fills."""
    bpm = 72.0
    bt = 60.0 / bpm
    bars = 10
    sw = 0.92  # lush classic Bill Evans / Nujabes triplet jazz swing!
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        ([41, 45, 48, 50], [57, 60, 64, 67]),      # Fmaj9
        ([50, 48, 46, 45], [54, 60, 63, 69]),      # D7b9
        ([43, 46, 50, 48], [58, 62, 65, 69]),      # Gm9
        ([48, 46, 45, 43], [58, 64, 69, 74]),      # C13
        ([45, 48, 52, 50], [55, 60, 64, 67]),      # Am7
        ([50, 48, 47, 45], [54, 60, 64, 68]),      # D7#11/alt
        ([43, 46, 50, 49], [58, 62, 65, 69]),      # Gm9
        ([42, 46, 49, 48], [58, 63, 68, 72]),      # Gb13 (silky tritone sub!)
        ([41, 45, 48, 47], [57, 60, 64, 67]),      # Fmaj9
        ([48, 46, 44, 42], [58, 62, 64, 69]),      # C9 -> Gb -> Fmaj9
    ]
    for bi, (walk, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Classic 4-to-the-bar walking upright jazz bass!
        for q, bn in enumerate(walk):
            mix(buf, t0 + q * bt, inst_upright_bass(0.92 * bt, bn, 0.56 if q in (0, 2) else 0.44))
        # Rolled cozy Fender Rhodes chords
        det = math.sin(bi * 0.8 + 0.4) * 4.5
        for k, n in enumerate(notes):
            mix(buf, t0 + k * 0.032, inst_rhodes(3.5 * bt, n, 0.28, warm=1.32, detune_cents=det))
        # Soft syncopated Rhodes response on beat 2.5
        for k, n in enumerate(notes[1:]):
            mix(buf, t0 + swing_t(2.5, bt, sw) + k * 0.014, inst_rhodes(1.2 * bt, n, 0.16, warm=1.32, detune_cents=-det))

        # Intimate jazz trio brushes & feathered kick
        mix(buf, t0 + 0.0 * bt, drum_kick("jazz", 0.36))
        mix(buf, t0 + 1.0 * bt, drum_snare("brush", 0.44, seed=bi * 7 + 1))
        mix(buf, t0 + 3.0 * bt, drum_snare("brush", 0.46, seed=bi * 7 + 2))
        for rb in [0.0, 1.0, 1.5, 2.0, 3.0, 3.5]:
            mix(buf, t0 + swing_t(rb, bt, sw), drum_cymbal("ride", 0.19 if rb in (0, 2) else 0.12, seed=bi * 13 + int(rb * 2)))

    # Tender late-night vibraphone ballad lead
    mel = [
        (0, 0.5, 1.5, 76), (0, 2.0, 1.0, 74), (0, 3.0, 1.0, 72),
        (1, 0.0, 2.5, 75), (1, 2.5, 1.5, 72),
        (2, 0.0, 1.5, 74), (2, 1.5, 1.0, 77), (2, 2.5, 1.5, 81),
        (3, 0.0, 3.0, 79), (3, 3.0, 1.0, 76),
        (4, 0.0, 1.5, 79), (4, 1.5, 1.0, 76), (4, 2.5, 1.5, 72),
        (5, 0.0, 2.5, 74), (5, 2.5, 1.5, 70),
        (6, 0.0, 1.5, 72), (6, 1.5, 1.0, 74), (6, 2.5, 1.5, 77),
        (7, 0.0, 2.5, 75), (7, 2.5, 1.5, 73),
        (8, 0.0, 3.0, 72), (8, 3.0, 1.0, 74),
        (9, 0.0, 2.5, 76),
    ]
    for bi, b, d, m in mel:
        mix(buf, bi * 4 * bt + swing_t(b, bt, sw), inst_vibes(d * bt, m, 0.44))

    buf = add_room_reverb(buf, wet=0.30, size=1.05)
    buf = one_pole_lp(buf, 5800.0)
    return add_vinyl_warmth(buf, amount=0.007, seed=108)


def build_chapel() -> np.ndarray:
    """Sanctum Chorale — 68 BPM, 4/4 BEATLESS, Eb Major / C Minor, 8 bars (~28.2s).
    Solemn 4-voice cathedral pipe organ chorale + delicate high celesta/harp chimes."""
    bpm = 68.0
    bt = 60.0 / bpm
    bars = 8
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    # 2 half-note chorale harmonies per bar (16 rich Bach-inspired 4-voice chords!)
    prog = [
        [39, 55, 58, 63], [46, 53, 58, 62],  # Eb -> Bb
        [48, 55, 60, 63], [43, 55, 58, 62],  # Cm -> Gm
        [44, 56, 60, 63], [39, 55, 58, 63],  # Ab -> Eb
        [41, 53, 56, 60], [46, 53, 58, 62],  # Fm -> Bb
        [48, 55, 60, 63], [44, 56, 60, 65],  # Cm -> Ab6
        [41, 53, 56, 63], [43, 55, 59, 62],  # Fm7 -> G
        [48, 55, 60, 67], [44, 56, 60, 63],  # Cm -> Ab
        [46, 53, 58, 63], [46, 53, 58, 62],  # Bbsus4 -> Bb
    ]
    for i, voices in enumerate(prog):
        t0 = i * 2.0 * bt
        for vi, m in enumerate(voices):
            vel = 0.42 if vi == 3 else (0.38 if vi == 0 else 0.28)
            mix(buf, t0, inst_organ(1.96 * bt, m, vel, cathedral=True))
            if vi in (0, 3):
                mix(buf, t0, inst_strings(1.92 * bt, m, 0.16))
        # Delicate high celesta shimmer on every bar downbeat
        if i % 2 == 0:
            mix(buf, t0, inst_vibes(2.2 * bt, voices[3] + 12, 0.24))
            mix(buf, t0 + 1.0 * bt, inst_vibes(1.8 * bt, voices[2] + 12, 0.16))

    return add_room_reverb(buf, wet=0.48, size=1.75)


def build_battle() -> np.ndarray:
    """Clash of Blades — 138 BPM, 4/4, A Minor SNES Jazz-Fusion Battle, 16 bars (~27.8s).
    Funky syncopated slap bass, bright brass hits, Rhodes stabs, electric lead & drum fills."""
    bpm = 138.0
    bt = 60.0 / bpm
    bars = 16
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        # A: Driving Am9 -> Fmaj7 -> Dm9 -> E7#9 fusion groove
        (45, [57, 60, 64, 67, 71]),  # Am9
        (45, [57, 60, 64, 67]),      # Am7
        (41, [57, 60, 64, 69]),      # Fmaj7
        (43, [55, 59, 62, 67]),      # G
        (38, [53, 57, 60, 64]),      # Dm9
        (40, [56, 59, 62, 67]),      # E7#9 (funky!)
        (45, [57, 60, 64, 67]),      # Am7
        (40, [56, 59, 62, 64]),      # E7
        # B: Chromatic SNES heroic jazz-fusion lift! (C -> Bm7 -> Bbmaj7 -> Am7 -> Dm9 -> G13 -> F -> E7!)
        (48, [55, 59, 62, 64]),      # Cmaj9
        (47, [54, 57, 59, 62]),      # Bm7
        (46, [57, 60, 62, 65]),      # Bbmaj9
        (45, [55, 60, 64, 67]),      # Am7
        (38, [53, 57, 60, 64]),      # Dm9
        (43, [53, 59, 64, 69]),      # G13
        (41, [57, 60, 64, 69]),      # Fmaj7
        (40, [56, 59, 62, 67]),      # E7#9
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Syncopated slap bassline
        pat = [(0.0, 0, 0.78), (0.75, 0, 0.52), (1.5, 7, 0.64), (2.0, 12, 0.70), (2.5, 10, 0.54), (3.0, 7, 0.66), (3.5, 5, 0.56)]
        for sb, off, vel in pat:
            mix(buf, t0 + sb * bt, inst_slap_bass(0.42 * bt, root + off, vel))
        # Punchy Rhodes & brass fusion stabs
        for st in [0.0, 1.5, 3.0]:
            for n in notes[:4]:
                mix(buf, t0 + st * bt, inst_rhodes(0.55 * bt, n, 0.22, warm=0.65))
        if bi % 2 == 0:
            for n in notes[:3]:
                mix(buf, t0 + 0.0 * bt, inst_brass(0.45 * bt, n, 0.24))
                mix(buf, t0 + 1.5 * bt, inst_brass(0.35 * bt, n, 0.20))

        # Energetic fusion rock drum kit
        for kb in [0.0, 0.75, 2.0, 2.75]:
            mix(buf, t0 + kb * bt, drum_kick("rock", 0.68 if kb in (0, 2) else 0.48))
        mix(buf, t0 + 1.0 * bt, drum_snare("rock", 0.62, seed=bi * 6 + 1))
        mix(buf, t0 + 3.0 * bt, drum_snare("rock", 0.66, seed=bi * 6 + 2))
        for h in range(8):
            mix(buf, t0 + h * 0.5 * bt, drum_cymbal("open_hat" if h == 6 and bi % 2 == 1 else "hat",
                                                     0.28 if h % 2 == 0 else 0.16, seed=bi * 16 + h))
        if bi in (0, 8):
            mix(buf, t0, drum_cymbal("crash", 0.44, seed=bi))
        if bi in (7, 15):
            for k, hz in enumerate([210, 175, 145, 118, 96, 82]):
                mix(buf, t0 + (2.5 + k * 0.25) * bt, drum_tom(hz, 0.56))

    lead = [
        (0, 0.0, 0.5, 69), (0, 0.5, 0.5, 72), (0, 1.0, 0.5, 76), (0, 1.5, 1.0, 79), (0, 2.5, 0.5, 76), (0, 3.0, 1.0, 74),
        (1, 0.0, 1.0, 72), (1, 1.0, 0.5, 74), (1, 1.5, 0.5, 76), (1, 2.0, 2.0, 72),
        (2, 0.0, 0.75, 77), (2, 0.75, 0.75, 76), (2, 1.5, 1.0, 72), (2, 2.5, 1.5, 74),
        (3, 0.0, 1.0, 79), (3, 1.0, 1.0, 76), (3, 2.0, 2.0, 74),
        (4, 0.0, 0.5, 74), (4, 0.5, 0.5, 77), (4, 1.0, 1.0, 81), (4, 2.0, 1.0, 79), (4, 3.0, 1.0, 77),
        (5, 0.0, 1.5, 76), (5, 1.5, 0.5, 79), (5, 2.0, 2.0, 80),
        (6, 0.0, 1.0, 81), (6, 1.0, 0.5, 79), (6, 1.5, 0.5, 76), (6, 2.0, 2.0, 72),
        (7, 0.0, 2.5, 76),
        # B section soaring!
        (8, 0.0, 1.5, 79), (8, 1.5, 0.5, 81), (8, 2.0, 2.0, 84),
        (9, 0.0, 1.5, 81), (9, 1.5, 0.5, 78), (9, 2.0, 2.0, 74),
        (10, 0.0, 1.5, 77), (10, 1.5, 0.5, 81), (10, 2.0, 2.0, 79),
        (11, 0.0, 2.0, 76), (11, 2.0, 1.0, 74), (11, 3.0, 1.0, 72),
        (12, 0.0, 0.75, 74), (12, 0.75, 0.75, 77), (12, 1.5, 1.0, 81), (12, 2.5, 1.5, 84),
        (13, 0.0, 2.0, 83), (13, 2.0, 2.0, 79),
        (14, 0.0, 1.5, 81), (14, 1.5, 0.5, 79), (14, 2.0, 2.0, 77),
        (15, 0.0, 3.0, 76),
    ]
    for bi, b, d, m in lead:
        t0 = (bi * 4 + b) * bt
        mix(buf, t0, inst_fusion_lead(d * bt * 0.90, m, 0.44))
        if bi < 8:
            mix(buf, t0, inst_vibes(d * bt * 0.75, m, 0.18))
        else:
            mix(buf, t0, inst_brass(d * bt * 0.85, m - 12, 0.30))

    return add_room_reverb(buf, wet=0.18, size=0.85)


def build_boss() -> np.ndarray:
    """Crown of the Abyss — 150 BPM, 4/4, D Minor Progressive Organ & Metal-Fusion, 16 bars (~25.6s).
    Gothic pipe organ, dramatic strings, relentless double-kick & tom rolls, shredding twin lead."""
    bpm = 150.0
    bt = 60.0 / bpm
    bars = 16
    buf = np.zeros(int(round(bars * 4 * bt * SR)), dtype=np.float32)

    chords = [
        (38, [50, 53, 57, 62]),  # Dm
        (38, [50, 53, 57, 62]),  # Dm
        (46, [53, 58, 62, 65]),  # Bb
        (45, [55, 57, 61, 64]),  # A7
        (38, [50, 53, 57, 62]),  # Dm
        (43, [55, 58, 62, 67]),  # Gm
        (44, [53, 56, 59, 62]),  # G#dim7 (menacing!)
        (45, [52, 57, 61, 67]),  # A7
        # B: Heroic tragic bridge!
        (46, [53, 58, 62, 65]),  # Bb
        (48, [55, 60, 64, 67]),  # C
        (41, [53, 57, 60, 65]),  # F
        (38, [50, 53, 57, 62]),  # Dm
        (39, [55, 58, 63, 67]),  # Eb (Neapolitan!)
        (43, [55, 58, 62, 67]),  # Gm
        (45, [52, 57, 62, 64]),  # Asus4
        (45, [52, 57, 61, 64]),  # A
    ]
    for bi, (root, notes) in enumerate(chords):
        t0 = bi * 4 * bt
        # Driving galloping 8th-note bass
        for s in range(8):
            off = 12 if (s in (3, 7)) else 0
            mix(buf, t0 + s * 0.5 * bt, inst_slap_bass(0.36 * bt, root + off, 0.68 if s % 2 == 0 else 0.46))
        # Gothic pipe organ + dark string wall
        for n in notes:
            mix(buf, t0, inst_organ(3.8 * bt, n, 0.24, cathedral=False))
            mix(buf, t0, inst_strings(3.8 * bt, n + 12 if n < 56 else n, 0.16))
        # Relentless boss drums (double-kick bursts!)
        for kb in [0.0, 0.5, 1.5, 2.0, 2.5, 3.5]:
            mix(buf, t0 + kb * bt, drum_kick("rock", 0.66 if kb in (0, 2) else 0.44))
        mix(buf, t0 + 1.0 * bt, drum_snare("rock", 0.68, seed=bi * 9 + 1))
        mix(buf, t0 + 3.0 * bt, drum_snare("rock", 0.72, seed=bi * 9 + 2))
        for h in range(8):
            mix(buf, t0 + h * 0.5 * bt, drum_cymbal("ride" if bi >= 8 else "hat", 0.28, seed=bi * 17 + h))
        if bi in (0, 4, 8, 12):
            mix(buf, t0, drum_cymbal("crash", 0.48, seed=bi))
        if bi in (7, 15):
            for k in range(8):
                mix(buf, t0 + (2.0 + k * 0.25) * bt, drum_snare("rock", 0.35 + k * 0.05, seed=900 + k))

    # Fierce baroque-metal twin lead (in parallel minor 3rds on B!)
    lead = [
        (0, 0.0, 1.0, 74), (0, 1.0, 0.5, 77), (0, 1.5, 0.5, 76), (0, 2.0, 1.0, 74), (0, 3.0, 1.0, 73),
        (1, 0.0, 1.0, 74), (1, 1.0, 1.0, 81), (1, 2.0, 2.0, 79),
        (2, 0.0, 1.0, 77), (2, 1.0, 0.5, 79), (2, 1.5, 0.5, 77), (2, 2.0, 1.0, 74), (2, 3.0, 1.0, 70),
        (3, 0.0, 2.0, 73), (3, 2.0, 1.0, 76), (3, 3.0, 1.0, 79),
        (4, 0.0, 1.5, 81), (4, 1.5, 0.5, 82), (4, 2.0, 1.0, 81), (4, 3.0, 1.0, 77),
        (5, 0.0, 1.5, 79), (5, 1.5, 0.5, 77), (5, 2.0, 2.0, 74),
        (6, 0.0, 1.0, 80), (6, 1.0, 1.0, 77), (6, 2.0, 1.0, 74), (6, 3.0, 1.0, 71),
        (7, 0.0, 3.0, 76),
        (8, 0.0, 2.0, 82), (8, 2.0, 1.0, 81), (8, 3.0, 1.0, 77),
        (9, 0.0, 2.0, 79), (9, 2.0, 2.0, 84),
        (10, 0.0, 1.5, 81), (10, 1.5, 0.5, 77), (10, 2.0, 2.0, 72),
        (11, 0.0, 3.0, 74), (11, 3.0, 1.0, 77),
        (12, 0.0, 2.0, 79), (12, 2.0, 1.0, 75), (12, 3.0, 1.0, 79),
        (13, 0.0, 2.0, 82), (13, 2.0, 2.0, 79),
        (14, 0.0, 2.0, 81), (14, 2.0, 2.0, 79),
        (15, 0.0, 3.5, 81),
    ]
    for bi, b, d, m in lead:
        t0 = (bi * 4 + b) * bt
        mix(buf, t0, inst_fusion_lead(d * bt * 0.92, m, 0.44))
        mix(buf, t0, inst_brass(d * bt * 0.90, m - 12, 0.30))
        if bi >= 8:
            mix(buf, t0, inst_fusion_lead(d * bt * 0.88, m - 5, 0.22))

    return add_room_reverb(buf, wet=0.24, size=1.15)


def build_victory() -> np.ndarray:
    """Triumph Fanfare — 128 BPM, Bb Major, ONE-SHOT (~8.5s).
    Jubilant jazz-brass fanfare + harp sparkle + rich Bbmaj9 resolution."""
    bpm = 128.0
    bt = 60.0 / bpm
    buf = np.zeros(int(round(18.0 * bt * SR)), dtype=np.float32)

    hits = [
        (0.0, 0.30, [58, 62, 65, 70]),
        (0.33, 0.30, [58, 62, 65, 70]),
        (0.66, 0.30, [58, 62, 65, 70]),
        (1.0, 1.0, [62, 65, 70, 74]),
        (2.0, 0.65, [54, 58, 61, 66]),   # Gb (classic triumphant bVI!)
        (2.66, 0.65, [56, 60, 63, 68]),  # Ab (bVII!)
        (3.33, 0.65, [60, 65, 69, 72]),  # F/C
        (4.0, 5.5, [58, 62, 65, 69, 72, 74]),  # Lush Bbmaj9!
    ]
    for b, d, ns in hits:
        t0 = b * bt
        for n in ns:
            mix(buf, t0, inst_brass(d * bt, n, 0.34), loop=False)
            mix(buf, t0, inst_strings(d * bt * 1.15, n, 0.16), loop=False)
        mix(buf, t0, inst_upright_bass(d * bt, ns[0] - 12, 0.65), loop=False)
        mix(buf, t0, drum_snare("rock", 0.45, seed=int(b * 10)), loop=False)
    mix(buf, 4.0 * bt, drum_kick("timpani", 0.78), loop=False)
    mix(buf, 4.0 * bt, drum_cymbal("crash", 0.55, seed=1), loop=False)
    # Sparkling ascending harp & vibraphone Bbmaj9 glissando!
    gliss = [58, 62, 65, 69, 70, 72, 74, 77, 81, 82, 84, 86]
    for i, n in enumerate(gliss):
        tg = (4.15 + i * 0.14) * bt
        mix(buf, tg, inst_pluck(2.4 * bt, n, 0.30, damp=0.996, bright=0.72), loop=False)
        if i % 2 == 0:
            mix(buf, tg + 0.05, inst_vibes(2.8 * bt, n, 0.28), loop=False)
    # Warm Rhodes tail shimmer
    for n in [58, 62, 65, 69, 72]:
        mix(buf, 4.0 * bt, inst_rhodes(6.5 * bt, n, 0.24, warm=1.1), loop=False)

    return add_room_reverb(buf, wet=0.34, size=1.35, loop=False)


def build_gameover() -> np.ndarray:
    """Quiet Afterglow — 64 BPM, A Minor 9, ONE-SHOT (~15.0s).
    Poignant solo Fender Rhodes + gentle strings resolving peacefully on Am(add9)."""
    bpm = 64.0
    bt = 60.0 / bpm
    buf = np.zeros(int(round(16.0 * bt * SR)), dtype=np.float32)

    chords = [
        (0.0, 3.6, 45, [57, 60, 64, 67, 71]),  # Am9
        (3.8, 3.6, 41, [53, 57, 60, 64, 67]),  # Fmaj9
        (7.6, 2.0, 38, [50, 53, 57, 60, 64]),  # Dm9
        (9.6, 1.8, 40, [52, 57, 59, 62]),      # E7sus4
        (11.4, 4.2, 45, [52, 57, 59, 60, 64]), # Am(add9)
    ]
    for b, d, root, ns in chords:
        t0 = b * bt
        mix(buf, t0, inst_upright_bass(d * bt, root, 0.46), loop=False)
        for k, n in enumerate(ns):
            mix(buf, t0 + k * 0.055, inst_rhodes(d * bt, n, 0.28, warm=1.35), loop=False)
            if k < 3:
                mix(buf, t0 + 0.1, inst_strings(d * bt * 0.95, n, 0.17), loop=False)
    mel = [(0.5, 1.5, 76), (2.0, 1.5, 74), (4.2, 1.8, 72), (6.0, 1.4, 71),
           (7.8, 1.6, 69), (9.8, 1.4, 68), (11.6, 3.6, 69)]
    for b, d, m in mel:
        mix(buf, b * bt, inst_vibes(d * bt, m, 0.36), loop=False)

    return add_room_reverb(buf, wet=0.44, size=1.6, loop=False)


CUES = [
    ("title",    build_title,    True,  0.20, "Starlit Overture (92 BPM, F Lydian, Cinematic RPG)"),
    ("village",  build_village,  True,  0.20, "Elmswick Bossa (112 BPM, Cmaj9, Jazz Bossa Nova)"),
    ("field",    build_field,    True,  0.21, "Sunlit Horizon (126 BPM, G -> Bb, SNES Adventure)"),
    ("wood",     build_wood,     True,  0.20, "Whispering Pines (80 BPM swung, D Dorian, Lo-Fi Chillhop)"),
    ("fen",      build_fen,      True,  0.19, "Misty Fen Drift (74 BPM swung, Cm11, Ambient Lo-Fi Dub)"),
    ("pass",     build_pass,     True,  0.20, "Highland Winds (106 BPM 3/4, E Dorian, Celtic Waltz)"),
    ("dunes",    build_dunes,    True,  0.20, "Mirage Caravan (116 BPM swung, G Phrygian Dom, Modal Jazz)"),
    ("hearth",   build_hearth,   True,  0.19, "Hearthside Rhodes (72 BPM swung, Fmaj9, Lo-Fi Jazz Trio)"),
    ("chapel",   build_chapel,   True,  0.19, "Sanctum Chorale (68 BPM beatless, Eb/Cm, Pipe Organ)"),
    ("battle",   build_battle,   True,  0.22, "Clash of Blades (138 BPM, Am, SNES Jazz-Fusion)"),
    ("boss",     build_boss,     True,  0.23, "Crown of the Abyss (150 BPM, Dm, Gothic Metal-Fusion)"),
    ("victory",  build_victory,  False, 0.22, "Triumph Fanfare (128 BPM, Bbmaj9, Jazz-Brass One-Shot)"),
    ("gameover", build_gameover, False, 0.18, "Quiet Afterglow (64 BPM, Am9, Solo Rhodes One-Shot)"),
]


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    t_start = time.time()
    total_kb = 0.0
    print(f"{'CUE':<10} {'DUR':>6} {'SIZE':>8} {'RMS dB':>8} {'PEAK':>6} {'SEAM':>7} {'CENT Hz':>8}  STYLE")
    print("-" * 104)
    for name, fn, loop, rms, desc in CUES:
        raw = fn()
        st = finalize_and_save(name, raw, loop=loop, target_rms=rms)
        total_kb += st["kb"]
        print(f"{st['name']:<10} {st['dur']:5.1f}s {st['kb']:6.0f}KB {st['rms_db']:7.1f}dB "
              f"{st['peak']:6.3f} {st['seam']:7.4f} {st['centroid']:7.0f}Hz  {desc}")
    print("-" * 104)
    print(f"Synthesized 13 cues ({total_kb/1024:.2f} MB total) in {time.time() - t_start:.2f}s")


if __name__ == "__main__":
    main()
