#!/usr/bin/env python3
"""Re-synthesize police_siren.wav and police_siren_yelp.wav strictly < 600 Hz with seamless loop."""
import math
import wave
import numpy as np

SR = 44100

def synth_siren(path: str, duration_s: float, f_center: float, f_amp: float, cycles: int, gain: float):
    n = int(round(duration_s * SR))
    t = np.arange(n, dtype=np.float64) / SR
    # Exact analytical phase integral of f(t) = f_center - f_amp * cos(2*pi*cycles*t / duration_s)
    # Note: integral over [0, duration_s] is f_center * duration_s. Pick f_center so f_center * duration_s is an integer!
    f_c = round(f_center * duration_s) / duration_s
    w_mod = 2.0 * math.pi * cycles / duration_s
    phase = 2.0 * math.pi * (f_c * t - (f_amp / w_mod) * np.sin(w_mod * t))
    # Pure fundamental + tiny soft sub-octave (0.12x at f/2 = 175-275 Hz, strictly < 300 Hz!) for rich horn warmth
    sig = np.sin(phase) + 0.14 * np.sin(0.5 * phase)
    # Gentle amplitude modulation (slight acoustic horn resonance, still < 570 Hz)
    sig *= (0.88 + 0.12 * (0.5 - 0.5 * np.cos(w_mod * t)))

    # Apply FFT low-pass filter strictly cutting everything above 580 Hz to guarantee 0 energy >= 600 Hz
    spec = np.fft.rfft(sig)
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    roll = np.where(freqs <= 565.0, 1.0, np.where(freqs >= 585.0, 0.0, 0.5 * (1.0 + np.cos(math.pi * (freqs - 565.0) / 20.0))))
    sig = np.fft.irfft(spec * roll, n=n)

    # Normalize to warm non-piercing peak gain
    sig = sig / max(1e-9, np.max(np.abs(sig))) * gain
    pcm = np.clip(np.round(sig * 32767.0), -32768, 32767).astype(np.int16)

    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())

def inspect_wav(path: str):
    with wave.open(path, "rb") as wf:
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
    x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    # Compute short-time dominant frequency across overlapping 4096-sample windows
    win = 4096
    hop = 1024
    doms = []
    window = np.hanning(win)
    freqs = np.fft.rfftfreq(win, 1.0 / sr)
    for start in range(0, len(x) - win + 1, hop):
        mag = np.abs(np.fft.rfft(x[start:start + win] * window))
        doms.append(float(freqs[int(np.argmax(mag))]))
    # Compute loop seam ratio: |x[-1] - x[0]| / median(|diff(x)|)
    diffs = np.abs(np.diff(x))
    med_step = float(np.median(diffs)) + 1e-12
    seam_jump = float(abs(x[-1] - x[0]))
    seam_ratio = seam_jump / med_step
    # Compute energy ratio >= 600 Hz
    full_spec = np.abs(np.fft.rfft(x)) ** 2
    full_freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    hi_pct = 100.0 * float(np.sum(full_spec[full_freqs >= 600.0])) / max(1e-12, float(np.sum(full_spec)))
    print(f"{path}: dur={len(x)/sr:.2f}s min={min(doms):.1f}Hz median={float(np.median(doms)):.1f}Hz max={max(doms):.1f}Hz >=600Hz={hi_pct:.4f}% seam_ratio={seam_ratio:.3f}")
    assert max(doms) < 600.0, f"max dom {max(doms)} >= 600 Hz"
    assert seam_ratio < 2.0, f"seam_ratio {seam_ratio} >= 2.0"

synth_siren("assets/audio/police_siren.wav",      duration_s=4.0, f_center=445.0, f_amp=95.0, cycles=2, gain=0.42)
synth_siren("assets/audio/police_siren_yelp.wav", duration_s=2.0, f_center=460.0, f_amp=85.0, cycles=6, gain=0.44)
inspect_wav("assets/audio/police_siren.wav")
inspect_wav("assets/audio/police_siren_yelp.wav")
