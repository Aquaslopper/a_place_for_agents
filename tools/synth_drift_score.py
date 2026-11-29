#!/usr/bin/env python3
"""Synthesize the 13 Ridge Racer drift-techno cues in-tree (pure Python stdlib).

Produces sample-accurate looping 22050 Hz 16-bit PCM WAV files in
assets/audio/drift_<cue>.wav featuring:
  - four-on-the-floor kick + 909 clap/hat percussion
  - sidechained / 16th-gated chord synth pad
  - walking octave/chromatic synth bassline
  - plucked FM/saw lead with rhythmic delay echo
"""
from __future__ import annotations

import math
import pathlib
import struct
import wave

SR = 22050
OUT_DIR = pathlib.Path(__file__).resolve().parents[1] / "assets" / "audio"


def midi_hz(m: int) -> float:
    return 440.0 * (2.0 ** ((m - 69) / 12.0))


# Precomputed 4096-sample band-limited-ish waveforms for fast synthesis
WT_SIZE = 4096
SIN_WT = [math.sin(2.0 * math.pi * i / WT_SIZE) for i in range(WT_SIZE)]

# Band-limited saw (12 harmonics) & square (odd harmonics) so highs stay crisp without harsh aliasing
SAW_WT = [
    sum((((-1) ** (k + 1)) / k) * math.sin(2.0 * math.pi * k * i / WT_SIZE) for k in range(1, 13)) * 0.62
    for i in range(WT_SIZE)
]
PLS_WT = [
    sum((1.0 / k) * math.sin(2.0 * math.pi * k * i / WT_SIZE) for k in range(1, 13, 2)) * 0.78
    for i in range(WT_SIZE)
]
TRI_WT = [
    sum((((-1) ** ((k - 1) // 2)) / (k * k)) * math.sin(2.0 * math.pi * k * i / WT_SIZE) for k in range(1, 12, 2)) * 0.90
    for i in range(WT_SIZE)
]


def add_kick(buf: list[float], start: int, gain: float, hard: float = 1.0) -> None:
    dur = int(0.24 * SR)
    n_buf = len(buf)
    phase = 0.0
    for i in range(dur):
        idx = start + i
        if idx >= n_buf:
            break
        t = i / SR
        freq = 44.0 + 118.0 * hard * math.exp(-t * 42.0)
        phase += freq / SR
        env = math.exp(-t * 14.5) * (1.0 - math.exp(-t * 900.0))
        click = math.exp(-t * 180.0) * 0.35 * hard
        s = math.tanh((math.sin(2.0 * math.pi * phase) + click) * 1.45) * env * gain
        buf[idx] += s


def add_snare_clap(buf: list[float], start: int, gain: float, is_clap: bool = True) -> None:
    dur = int(0.19 * SR)
    n_buf = len(buf)
    rng = 0x9E3779B9 ^ (start + 17)
    prev_n = 0.0
    hp = 0.0
    for i in range(dur):
        idx = start + i
        if idx >= n_buf:
            break
        t = i / SR
        rng ^= (rng << 13) & 0xFFFFFFFF
        rng ^= (rng >> 17)
        rng ^= (rng << 5) & 0xFFFFFFFF
        w = ((rng & 0xFFFF) / 32768.0) - 1.0
        hp = 0.75 * (hp + w - prev_n)
        prev_n = w
        if is_clap:
            # Multi-burst 909 clap envelope
            burst = (
                math.exp(-t * 70.0)
                + 0.7 * math.exp(-abs(t - 0.011) * 95.0)
                + 0.55 * math.exp(-abs(t - 0.022) * 55.0)
            ) * 0.48
            body = math.sin(2.0 * math.pi * 190.0 * t) * math.exp(-t * 42.0) * 0.22
            s = (hp * burst + body) * gain
        else:
            body = math.sin(2.0 * math.pi * (175.0 + 90.0 * math.exp(-t * 45.0)) * t) * math.exp(-t * 24.0) * 0.45
            s = (hp * math.exp(-t * 18.0) * 0.65 + body) * gain
        buf[idx] += s


def add_hat(buf: list[float], start: int, gain: float, open_hat: bool = False) -> None:
    dur = int((0.16 if open_hat else 0.045) * SR)
    n_buf = len(buf)
    rng = 0xA5A51234 ^ (start * 31 + 7)
    prev = 0.0
    hp = 0.0
    decay = 20.0 if open_hat else 88.0
    for i in range(dur):
        idx = start + i
        if idx >= n_buf:
            break
        t = i / SR
        rng ^= (rng << 13) & 0xFFFFFFFF
        rng ^= (rng >> 17)
        rng ^= (rng << 5) & 0xFFFFFFFF
        w = ((rng & 0xFFFF) / 32768.0) - 1.0
        hp = 0.90 * (hp + w - prev)
        prev = w
        env = math.exp(-t * decay)
        buf[idx] += hp * env * gain


def add_bass_note(buf: list[float], start: int, dur_s: int, midi: int, gain: float, cutoff: float = 0.36) -> None:
    n_buf = len(buf)
    hz = midi_hz(midi)
    inc = hz * WT_SIZE / SR
    inc2 = (hz * 0.5) * WT_SIZE / SR
    lp = 0.0
    p1 = p2 = 0.0
    for i in range(dur_s):
        idx = start + i
        if idx >= n_buf:
            break
        t = i / SR
        p1 = (p1 + inc) % WT_SIZE
        p2 = (p2 + inc2) % WT_SIZE
        raw = SAW_WT[int(p1)] * 0.72 + SIN_WT[int(p2)] * 0.50
        # Pluck low-pass filter sweep
        f = max(0.08, min(0.85, cutoff * math.exp(-t * 9.0) + 0.10))
        lp += f * (raw - lp)
        atk = min(1.0, i / 45.0)
        rel = min(1.0, (dur_s - i) / 90.0)
        env = atk * rel * (0.45 + 0.55 * math.exp(-t * 7.5))
        buf[idx] += lp * env * gain


def add_pluck_note(buf: list[float], start: int, dur_s: int, midi: int, gain: float, bright: float = 1.0) -> None:
    n_buf = len(buf)
    hz = midi_hz(midi)
    inc1 = hz * WT_SIZE / SR
    inc2 = (hz * 1.0045) * WT_SIZE / SR
    inc3 = (hz * 2.0) * WT_SIZE / SR
    p1 = p2 = p3 = 0.0
    lp = 0.0
    for i in range(dur_s):
        idx = start + i
        if idx >= n_buf:
            break
        t = i / SR
        p1 = (p1 + inc1) % WT_SIZE
        p2 = (p2 + inc2) % WT_SIZE
        p3 = (p3 + inc3) % WT_SIZE
        raw = PLS_WT[int(p1)] * 0.48 + SAW_WT[int(p2)] * 0.42 + TRI_WT[int(p3)] * 0.20 * bright
        f = max(0.10, min(0.92, (0.22 + 0.68 * bright * math.exp(-t * 11.0))))
        lp += f * (raw - lp)
        atk = min(1.0, i / 30.0)
        env = atk * math.exp(-t * 8.0) * min(1.0, (dur_s - i) / 60.0)
        buf[idx] += lp * env * gain


def render_cue(
    filename: str,
    bpm: float,
    bars: int,
    chords: list[list[int]],
    bass_pattern: list[int],
    lead_pattern: list[int],
    *,
    kick_gain: float = 0.44,
    pad_gain: float = 0.16,
    bass_gain: float = 0.28,
    lead_gain: float = 0.22,
    gate_mask: tuple[int, ...] = (1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0),
    kick_steps: tuple[int, ...] = (0, 4, 8, 12),
    clap_steps: tuple[int, ...] = (4, 12),
    bright: float = 1.0,
    one_shot: bool = False,
) -> None:
    total_steps = bars * 16
    step_s = (60.0 / bpm / 4.0) * SR
    total_samples = int(round(total_steps * step_s))
    buf = [0.0] * total_samples

    # 1. Drums & Sidechained/Gated Pad + Walking Bass + Plucked Lead
    lead_delay = [0.0] * total_samples
    pad_buf = [0.0] * total_samples

    # Continuous detuned chord pad rendered bar-by-bar across chord progression
    steps_per_bar = 16
    voices_phase = [0.0] * 8
    lp_pad = 0.0
    for bar in range(bars):
        chord = chords[bar % len(chords)]
        b0 = int(round(bar * steps_per_bar * step_s))
        b1 = int(round((bar + 1) * steps_per_bar * step_s))
        b1 = min(total_samples, b1)
        freqs = []
        for m in chord:
            hz = midi_hz(m)
            freqs.append(hz * 0.9965 * WT_SIZE / SR)
            freqs.append(hz * 1.0035 * WT_SIZE / SR)
        n_v = min(len(freqs), 8)
        for idx in range(b0, b1):
            step_pos = (idx / step_s)
            step_i = int(step_pos) % 16
            frac = step_pos - int(step_pos)
            # 16th-note trance gate + kick ducking
            gate_on = gate_mask[step_i]
            g_env = (math.exp(-frac * 3.8) if gate_on else 0.16)
            beat_frac = (step_pos % 4.0) / 4.0
            duck = 0.25 + 0.75 * min(1.0, beat_frac * 2.4) if (step_i // 4) * 4 in kick_steps else 1.0
            acc = 0.0
            for v in range(n_v):
                voices_phase[v] = (voices_phase[v] + freqs[v]) % WT_SIZE
                acc += SAW_WT[int(voices_phase[v])]
            acc /= max(1, n_v)
            lp_pad += 0.26 * (acc - lp_pad)
            pad_buf[idx] = lp_pad * g_env * duck * pad_gain

    for step in range(total_steps):
        s0 = int(round(step * step_s))
        s1 = int(round((step + 1) * step_s))
        dur = max(1, s1 - s0)
        bar = step // 16
        st_in_bar = step % 16
        chord = chords[bar % len(chords)]
        root = chord[0]

        if st_in_bar in kick_steps:
            add_kick(buf, s0, kick_gain, hard=1.0)
        if st_in_bar in clap_steps:
            add_snare_clap(buf, s0, kick_gain * 0.56, is_clap=True)
        if st_in_bar % 4 == 2:
            add_hat(buf, s0, kick_gain * 0.28, open_hat=True)
        elif st_in_bar % 2 == 1:
            add_hat(buf, s0, kick_gain * 0.16, open_hat=False)

        # Walking bass: offsets relative to chord root (None = rest)
        boff = bass_pattern[step % len(bass_pattern)]
        if boff is not None:
            add_bass_note(buf, s0, int(dur * 0.92), root - 12 + boff, bass_gain, cutoff=0.40)

        # Plucked lead: MIDI note offsets relative to chord root + 12 (or absolute pattern)
        loff = lead_pattern[step % len(lead_pattern)]
        if loff is not None:
            add_pluck_note(lead_delay, s0, int(dur * 1.45), root + 12 + loff, lead_gain, bright=bright)

    # Mix pad + dotted-8th delay echo on lead
    d_samples = int(round(3.0 * step_s))
    for i in range(total_samples):
        d1 = lead_delay[(i - d_samples) % total_samples] * 0.42 if not one_shot or i >= d_samples else 0.0
        d2 = lead_delay[(i - d_samples * 2) % total_samples] * 0.18 if not one_shot or i >= d_samples * 2 else 0.0
        buf[i] += pad_buf[i] + lead_delay[i] + d1 + d2

    # Soft limiting + exact loop-edge cross-safety fade on one-shots
    peak = max((abs(x) for x in buf), default=1.0)
    scale = min(1.0, 0.88 / max(peak, 0.01))
    fade_edge = int(0.015 * SR) if one_shot else 32
    pcm = bytearray(total_samples * 2)
    for i, s in enumerate(buf):
        v = math.tanh(s * scale * 1.15) * 0.92
        if one_shot and i > total_samples - int(0.45 * SR):
            v *= max(0.0, (total_samples - i) / (0.45 * SR))
        elif not one_shot:
            if i < fade_edge:
                v *= i / fade_edge
            elif i > total_samples - fade_edge:
                v *= (total_samples - i) / fade_edge
        iv = max(-32767, min(32767, int(v * 32767.0)))
        struct.pack_into("<h", pcm, i * 2, iv)

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    out_path = OUT_DIR / filename
    with wave.open(str(out_path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm)
    print(f"Wrote {out_path.name:22s} ({total_samples / SR:5.2f}s @ {bpm:.0f} BPM, {len(pcm)//1024} KB)")


def main() -> None:
    # Classic Ridge Racer walking basslines (root, oct, b7, 5th, walkup)
    WALK_DRIFT = [0, None, 12, 0, None, 10, 12, None, 0, 7, 10, None, 12, None, 7, 10]
    WALK_GROOVE = [0, None, 0, 12, None, 7, 10, 12, 0, None, 7, None, 10, 12, 14, 10]
    WALK_TURBO = [0, 12, 0, 12, 7, 12, 10, 12, 0, 12, 3, 7, 10, 12, 14, 15]
    WALK_SOLO = [0, None, 7, None, 10, None, 12, 7, 0, None, 7, 10, 12, None, 10, 7]

    # Plucked synth hooks
    LEAD_ANTHEM = [12, None, 7, 10, 12, None, 15, None, 14, None, 12, 10, 7, None, 10, None]
    LEAD_PIT    = [7, None, 10, 12, None, 15, 14, None, 12, None, 10, 7, None, 5, 7, None]
    LEAD_APEX   = [0, 7, 10, 12, 15, 12, 10, 7, 12, 15, 19, 15, 14, 12, 10, 7]
    LEAD_TUNNEL = [12, 12, None, 15, 14, None, 12, 10, 7, None, 10, 12, 15, None, 14, None]
    LEAD_BOSS   = [12, 15, 12, 19, 17, 15, 14, 12, 15, 19, 22, 19, 17, 15, 14, 10]
    LEAD_SOLEMN = [12, None, None, 7, 10, None, None, 12, 15, None, 14, None, 12, None, 10, None]
    LEAD_VICTORY = [0, 4, 7, 12, 16, None, 19, None, 16, 19, 24, None, None, None, None, None]

    # 1. Title: Midnight Route 765 (Em - C - D - Bm)
    render_cue("drift_title.wav", 138.0, 4,
               [[52, 55, 59, 62], [48, 52, 55, 59], [50, 54, 57, 62], [47, 50, 54, 57]],
               WALK_DRIFT, LEAD_ANTHEM)

    # 2. Village / Pit Lane: Pit Lane Groove (Am9 - Fmaj7 - Dm9 - Em7)
    render_cue("drift_village.wav", 128.0, 4,
               [[45, 48, 52, 55], [41, 45, 48, 52], [50, 53, 57, 60], [52, 55, 59, 62]],
               WALK_GROOVE, LEAD_PIT, pad_gain=0.19, bright=0.85)

    # 3. Field / Highway: Apex Overdrive (F#m - D - E - C#m)
    render_cue("drift_field.wav", 142.0, 4,
               [[54, 57, 61, 64], [50, 54, 57, 61], [52, 56, 59, 64], [49, 52, 56, 59]],
               WALK_TURBO, LEAD_APEX, bright=1.08)

    # 4. Pine Switchbacks: Pine Switchback (Dm - Bb - C - Am)
    render_cue("drift_wood.wav", 136.0, 4,
               [[50, 53, 57, 60], [46, 50, 53, 58], [48, 52, 55, 60], [45, 48, 52, 55]],
               WALK_DRIFT, LEAD_PIT)

    # 5. Canyon Guardrail: Guardrail Heat (Gm - Eb - F - Dm)
    render_cue("drift_dunes.wav", 140.0, 4,
               [[55, 58, 62, 65], [51, 55, 58, 63], [53, 57, 60, 65], [50, 53, 57, 60]],
               WALK_TURBO, LEAD_ANTHEM)

    # 6. Wet Asphalt: Wet Tarmac (Cm - Ab - Bb - Gm)
    render_cue("drift_fen.wav", 132.0, 4,
               [[48, 51, 55, 58], [44, 48, 51, 55], [46, 50, 53, 58], [43, 46, 50, 55]],
               WALK_GROOVE, LEAD_SOLEMN, bright=0.82)

    # 7. Tunnel / Mountain Pass: Tunnel Echo (Bm - G - A - F#m)
    render_cue("drift_pass.wav", 144.0, 4,
               [[47, 50, 54, 57], [43, 47, 50, 54], [45, 49, 52, 57], [42, 45, 49, 54]],
               WALK_TURBO, LEAD_TUNNEL, bright=1.10)

    # 8. Works Garage / Interior: Works Garage (Fmaj7 - Dm7 - Gm7 - C9)
    render_cue("drift_hearth.wav", 122.0, 4,
               [[53, 57, 60, 64], [50, 53, 57, 60], [55, 58, 62, 65], [48, 52, 55, 58]],
               WALK_SOLO, LEAD_PIT, kick_gain=0.36, pad_gain=0.20, bright=0.75)

    # 9. Last Corner / Chapel: The Last Corner (C#m - A - B - G#m)
    render_cue("drift_chapel.wav", 126.0, 4,
               [[49, 52, 56, 59], [45, 49, 52, 56], [47, 51, 54, 59], [44, 47, 51, 56]],
               WALK_SOLO, LEAD_SOLEMN, pad_gain=0.21, bright=0.80)

    # 10. Battle: Touge Duel (Am - F - G - Em)
    render_cue("drift_battle.wav", 148.0, 4,
               [[45, 48, 52, 55], [41, 45, 48, 52], [43, 47, 50, 55], [40, 43, 47, 52]],
               WALK_TURBO, LEAD_BOSS, kick_gain=0.46, lead_gain=0.25, bright=1.15)

    # 11. Boss: Phantom of the Last Corner (Gm - F - Eb - D)
    render_cue("drift_boss.wav", 154.0, 4,
               [[43, 46, 50, 53], [41, 45, 48, 53], [39, 43, 46, 51], [38, 42, 45, 50]],
               WALK_TURBO, LEAD_BOSS, kick_gain=0.48, bass_gain=0.30, lead_gain=0.27, bright=1.20)

    # 12. Victory: Checkered Flag (C - G - F - C)
    render_cue("drift_victory.wav", 138.0, 2,
               [[48, 52, 55, 60], [55, 59, 62, 67]],
               WALK_GROOVE, LEAD_VICTORY, kick_gain=0.40, lead_gain=0.26, one_shot=True)

    # 13. Game Over: Lap Terminated (Dm - Bb - Gm - A)
    render_cue("drift_gameover.wav", 112.0, 2,
               [[50, 53, 57, 60], [46, 50, 53, 57]],
               WALK_SOLO, LEAD_SOLEMN, kick_gain=0.30, pad_gain=0.22, lead_gain=0.18,
               gate_mask=(1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0),
               bright=0.65, one_shot=True)


if __name__ == "__main__":
    main()
