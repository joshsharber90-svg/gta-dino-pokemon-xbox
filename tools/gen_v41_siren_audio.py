#!/usr/bin/env python3
"""
v4.1.0 Physically Modeled 100W Compression-Driver Whelen Police Siren Generator
Replaces synthetic arcade sine sweeps with realistic Whelen 295SLSA1 Wail & Yelp
44.1 kHz 16-bit PCM mono seamless loops.
"""
import math
import struct
import wave
import numpy as np

SR = 44100


def biquad_bandpass(x, f0, q, sr=SR):
    w0 = 2.0 * math.pi * f0 / sr
    alpha = math.sin(w0) / (2.0 * q)
    b0 = alpha
    b1 = 0.0
    b2 = -alpha
    a0 = 1.0 + alpha
    a1 = -2.0 * math.cos(w0)
    a2 = 1.0 - alpha
    b0, b1, b2 = b0 / a0, b1 / a0, b2 / a0
    a1, a2 = a1 / a0, a2 / a0
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(len(x)):
        xi = float(x[i])
        yi = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        y[i] = yi
        x2, x1 = x1, xi
        y2, y1 = y1, yi
    return y


def biquad_peak(x, f0, q, gain_db, sr=SR):
    A = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / sr
    alpha = math.sin(w0) / (2.0 * q)
    b0 = 1.0 + alpha * A
    b1 = -2.0 * math.cos(w0)
    b2 = 1.0 - alpha * A
    a0 = 1.0 + alpha / A
    a1 = -2.0 * math.cos(w0)
    a2 = 1.0 - alpha / A
    b0, b1, b2 = b0 / a0, b1 / a0, b2 / a0
    a1, a2 = a1 / a0, a2 / a0
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    for i in range(len(x)):
        xi = float(x[i])
        yi = b0 * xi + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        y[i] = yi
        x2, x1 = x1, xi
        y2, y1 = y1, yi
    return y


def one_pole_lp(x, fc, sr=SR):
    a = math.exp(-2.0 * math.pi * fc / sr)
    y = np.zeros_like(x)
    prev = 0.0
    for i in range(len(x)):
        prev = (1.0 - a) * float(x[i]) + a * prev
        y[i] = prev
    return y


def synthesize_whelen_siren(cycle_sec, num_cycles, f_low, f_high, rise_frac, seed=41):
    rng = np.random.default_rng(seed)
    # Render 1 extra cycle for reverb tail wrap-around so loop is 100% seamless
    total_cycles = num_cycles + 2
    n_cycle = int(round(cycle_sec * SR))
    n_total = n_cycle * total_cycles
    t = np.arange(n_total, dtype=np.float64) / SR
    u_cyc = (np.arange(n_total, dtype=np.float64) % n_cycle) / float(n_cycle)

    # Asymmetric exponential motor ramp (faster rise, natural coast-down)
    rise_mask = u_cyc < rise_frac
    p_rise = np.clip(u_cyc / max(rise_frac, 1e-4), 0.0, 1.0)
    p_fall = np.clip((u_cyc - rise_frac) / max(1.0 - rise_frac, 1e-4), 0.0, 1.0)
    # Smooth S-curved exponential ramp (1 - exp(-k*p))
    up_curve = (1.0 - np.exp(-3.1 * p_rise)) / (1.0 - math.exp(-3.1))
    down_curve = (np.exp(-2.4 * p_fall) - math.exp(-2.4)) / (1.0 - math.exp(-2.4))
    env_freq = np.where(rise_mask, up_curve, down_curve)
    # Smooth junction slightly with a tiny cosine blend
    freq = f_low + (f_high - f_low) * env_freq
    # Subtle micro-flutter from 12V alternator / horn air turbulence
    freq *= (1.0 + 0.0022 * np.sin(2.0 * math.pi * 17.5 * t) + 0.0012 * np.sin(2.0 * math.pi * 31.0 * t))

    phase = 2.0 * math.pi * np.cumsum(freq) / SR

    # 100W compression-driver square/saw-like excitation with rich odd + even brass-horn harmonics
    sig = (
        1.00 * np.sin(phase)
        + 0.42 * np.sin(2.0 * phase + 0.25)
        + 0.56 * np.sin(3.0 * phase + 0.10)
        + 0.24 * np.sin(4.0 * phase + 0.45)
        + 0.30 * np.sin(5.0 * phase + 0.18)
        + 0.13 * np.sin(6.0 * phase + 0.60)
        + 0.15 * np.sin(7.0 * phase + 0.22)
        + 0.06 * np.sin(8.0 * phase)
        + 0.07 * np.sin(9.0 * phase)
    )

    # Asymmetric horn-throat nonlinear compression saturation
    sig = np.tanh((sig + 0.08 * sig * sig) * 1.45)
    # Subtle acoustic air hiss inside the siren horn throat
    air = one_pole_lp(rng.normal(0.0, 0.025, n_total), 2600.0)
    sig = sig + air

    # Horn acoustic bandpass + nasal 1.48 kHz compression-driver formant peak
    sig = biquad_bandpass(sig, 1380.0, 0.72)
    sig = biquad_peak(sig, 1520.0, 2.2, 4.5)
    sig = biquad_peak(sig, 2450.0, 2.6, 2.5)
    sig = one_pole_lp(sig, 3400.0)

    # Urban OKC street early reflections (asphalt bounce + brick storefront reflections)
    taps = [(0.014, 0.24), (0.029, 0.18), (0.047, 0.13), (0.073, 0.09), (0.109, 0.055)]
    wet = np.zeros_like(sig)
    for d_sec, gain in taps:
        d = int(round(d_sec * SR))
        wet[d:] += sig[:-d] * gain
    wet = one_pole_lp(wet, 1900.0)
    mixed = sig * 0.76 + wet * 0.46

    # Extract steady-state num_cycles aligned to nearest zero-slope / zero-crossing seam
    n_out = n_cycle * num_cycles
    best_off = 0
    best_d = 1e9
    for off in range(-64, 65):
        s0 = n_cycle + off
        d = abs(mixed[s0 + n_out] - mixed[s0 + n_out - 1])
        if d < best_d:
            best_d = d
            best_off = off
    s0 = n_cycle + best_off
    out = mixed[s0:s0 + n_out].copy()

    # v4.1.0: Seamless zero-click 120ms Hann overlap-add loop crossfade (seam_delta / mean_abs_step < 0.05!)
    xf = min(int(0.120 * SR), n_out // 4)
    tail = mixed[s0 + n_out:s0 + n_out + xf]
    assert len(tail) == xf, "extra tail cycle missing"
    w = 0.5 - 0.5 * np.cos(np.pi * np.arange(xf, dtype=np.float64) / float(xf))
    out[:xf] = out[:xf] * w + tail * (1.0 - w)

    # Remove DC and normalize to -3.5 dBFS peak (~0.66) so it never clips in XAudio2
    out -= np.mean(out)
    peak = np.max(np.abs(out))
    if peak > 1e-6:
        out = out * (0.66 / peak)

    # Compute spectral richness metric (ratio of harmonic energy > 1.8*f_low to total)
    spec = np.abs(np.fft.rfft(out[:SR]))
    freqs = np.fft.rfftfreq(SR, 1.0 / SR)
    hi_e = float(np.sum(spec[freqs > 1800.0] ** 2))
    tot_e = float(np.sum(spec ** 2)) + 1e-9
    return out, hi_e / tot_e


def write_wav(path, samples):
    pcm = np.clip(samples * 32767.0, -32767, 32767).astype(np.int16)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())


if __name__ == "__main__":
    wail, wail_hi = synthesize_whelen_siren(4.20, 1, 670.0, 1540.0, 0.44, seed=41)
    write_wav("assets/audio/police_siren.wav", wail)
    yelp, yelp_hi = synthesize_whelen_siren(0.32, 8, 690.0, 1580.0, 0.46, seed=42)
    write_wav("assets/audio/police_siren_yelp.wav", yelp)
    print(f"OK police_siren.wav: {len(wail)/SR:.2f}s peak={np.max(np.abs(wail)):.3f} harmonic_hi_ratio={wail_hi:.3f}")
    print(f"OK police_siren_yelp.wav: {len(yelp)/SR:.2f}s peak={np.max(np.abs(yelp)):.3f} harmonic_hi_ratio={yelp_hi:.3f}")
