#!/usr/bin/env python3
"""v3.5.0 Studio 44.1 kHz 16-bit PCM WAV Audio Bank Generator (NumPy DSP, zero clipping)."""
import os, wave
import numpy as np

SR = 44100
OUT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "audio")
os.makedirs(OUT_DIR, exist_ok=True)
TWO_PI = 2.0 * np.pi

def write_wav(name, arr):
    arr = np.asarray(arr, dtype=np.float64)
    # Remove DC offset + soft-limit peak at 0.90 to guarantee zero clipping
    arr = arr - np.mean(arr)
    peak = float(np.max(np.abs(arr))) if arr.size else 1.0
    if peak > 0.90:
        arr = arr * (0.90 / peak)
    pcm = np.clip(arr * 32767.0, -32767, 32767).astype("<i2")
    path = os.path.join(OUT_DIR, name)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())
    print(f"wrote {name:28s} ({len(pcm):7d} samples, {len(pcm)/SR:4.2f}s, {os.path.getsize(path)//1024:3d} KB)")

def fft_bandpass(x, f_lo, f_hi):
    X = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), 1.0 / SR)
    mask = np.ones_like(freqs)
    if f_lo > 0:
        mask *= 1.0 / (1.0 + (f_lo / np.maximum(freqs, 1e-3)) ** 4)
    if f_hi > 0:
        mask *= 1.0 / (1.0 + (freqs / f_hi) ** 4)
    return np.fft.irfft(X * mask, n=len(x))

def loop_crossfade(x, xf_samples=3528):
    xf = min(xf_samples, len(x) // 6)
    # Smooth cosine (Hann) crossfade: zero derivative at boundaries -> click-free loop seam
    a = 0.5 - 0.5 * np.cos(np.pi * (np.arange(xf) + 0.5) / xf)
    y = x[:-xf].copy()
    y[:xf] = y[:xf] * a + x[-xf:] * (1.0 - a)
    # Roll loop start to an interior low-slope, near-zero point so both loop wrap and playback start are click-free
    lo, hi = xf + 64, len(y) - 64
    d1 = np.abs(y[lo:hi] - y[lo - 1:hi - 1])
    d2 = np.abs(y[lo + 1:hi + 1] - 2.0 * y[lo:hi] + y[lo - 1:hi - 1])
    score = d1 + 2.0 * d2 + 0.15 * np.abs(y[lo:hi])
    best = lo + int(np.argmin(score))
    return np.roll(y, -best)

def main():
    rng = np.random.default_rng(3500)

    # 1. Multi-harmonic V8 Car Engine Loop (exact integer cycles in 2.0s + 80ms phase-locked crossfade)
    xf_eng = int(SR * 0.08)
    n_loop = int(SR * 2.0)
    n = n_loop + xf_eng
    t = np.arange(n) / SR
    f0 = 56.0
    w = TWO_PI * f0 * t
    v8 = (0.46*np.sin(w) + 0.34*np.sin(2*w + 0.35) + 0.24*np.sin(3*w + 0.72)
        + 0.16*np.sin(4*w + 1.1) + 0.11*np.sin(5*w) + 0.08*np.sin(6*w + 0.4)
        + 0.05*np.sin(8*w) + 0.20*np.sin(0.5*w))
    lope = 0.85 + 0.15*np.sin(TWO_PI * 4.0 * t)
    exh = fft_bandpass(rng.uniform(-1, 1, n), 65, 580) * 0.42
    write_wav("car_engine_loop.wav", loop_crossfade(np.tanh((v8 * lope + exh) * 1.45) * 0.82, xf_eng))

    # 2. Wet/Dry Resonant Tire Screech Loop (80ms cosine crossfade)
    xf_tire = int(SR * 0.08)
    n = int(SR * 1.4) + xf_tire
    t = np.arange(n) / SR
    nz = rng.uniform(-1, 1, n)
    s1 = fft_bandpass(nz, 1080, 1340) * 2.8
    s2 = fft_bandpass(nz, 2150, 2550) * 1.9
    grit = fft_bandpass(nz, 420, 820) * 0.85
    mod = 0.82 + 0.18 * np.sin(TWO_PI * 5.0 * t)
    write_wav("tire_screech_loop.wav", loop_crossfade(np.tanh((s1 + s2 + grit) * mod * 1.55) * 0.76, xf_tire))

    # 3. Rain & OKC City Ambience Loop (44.1 kHz crisp rainfall + distant low urban hum)
    dur = 3.0; n = int(SR * dur)
    rn = rng.uniform(-1, 1, n)
    rain_hi = fft_bandpass(rn, 1400, 9200) * 0.55
    rain_mid = fft_bandpass(rn, 350, 1400) * 0.42
    city_hum = fft_bandpass(rng.uniform(-1, 1, n), 45, 180) * 0.28
    write_wav("rain_ambience_loop.wav", loop_crossfade(np.tanh((rain_hi + rain_mid + city_hum) * 1.2) * 0.72, 4410))

    # 4. Car Horn (authentic American dual-tone 400 + 502 Hz)
    dur = 0.44; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.minimum(1.0, u / 0.035) * np.minimum(1.0, (1.0 - u) / 0.08)
    s = np.zeros(n)
    for f in (400.0, 502.0):
        for h, amp in ((1, 0.55), (2, 0.30), (3, 0.19), (4, 0.11), (5, 0.06)):
            s += amp * np.sin(TWO_PI * f * h * t)
    write_wav("car_horn.wav", np.tanh(s * 0.95) * env * 0.84)

    # 5. Car Door Open & Close
    dur = 0.28; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    hi = fft_bandpass(rng.uniform(-1, 1, n), 1400, 4200)
    lo = fft_bandpass(rng.uniform(-1, 1, n), 60, 380)
    c1 = np.exp(-u * 38.0) * (np.sin(TWO_PI * 1680 * t) * 0.45 + hi * 1.5)
    c2 = np.where(u > 0.18, np.exp(-(u - 0.18) * 28.0), 0.0) * (np.sin(TWO_PI * 940 * t) * 0.42 + hi * 0.9)
    write_wav("car_door_open.wav", np.tanh((c1 + c2 + np.sin(np.pi * u) * lo * 0.75) * 1.6) * 0.80)

    dur = 0.24; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    lo = fft_bandpass(rng.uniform(-1, 1, n), 45, 520)
    hi = fft_bandpass(rng.uniform(-1, 1, n), 900, 2800)
    thud = np.exp(-u * 14.0) * (np.sin(TWO_PI * (98.0 - 46.0 * u) * t) * 0.95 + lo * 0.95)
    clunk = np.exp(-u * 26.0) * (np.sin(TWO_PI * 340.0 * t) * 0.45 + hi * 0.95)
    write_wav("car_door_close.wav", np.tanh((thud + clunk) * 1.8) * 0.88)

    # 6. Car Crash (heavy metallic crumple + glass shatter + sub impact)
    dur = 0.58; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    nz = rng.uniform(-1, 1, n)
    boom = np.exp(-u * 7.2) * np.sin(TWO_PI * (112.0 - 62.0 * u) * t) * 1.05
    crunch = np.exp(-u * 4.8) * fft_bandpass(nz, 180, 2400) * 1.25
    glass = np.exp(-u * 6.5) * fft_bandpass(rng.uniform(-1, 1, n), 3600, 11000) * 0.58
    write_wav("car_crash.wav", np.tanh((boom + crunch + glass) * 1.85) * 0.90)

    # 7. Police Sirens (Wail & Urgent Yelp)
    dur = 1.6; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    freq = 640.0 + 420.0 * np.sin(np.pi * u)
    phase = np.cumsum(TWO_PI * freq / SR)
    s = 0.62*np.sin(phase) + 0.24*np.sin(2*phase) + 0.10*np.sin(3*phase)
    env = np.minimum(1.0, u / 0.04) * np.minimum(1.0, (1.0 - u) / 0.05)
    write_wav("police_siren.wav", np.tanh(s * 1.25) * env * 0.82)

    dur = 0.95; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    freq = 720.0 + 510.0 * (0.5 + 0.5 * np.sin(TWO_PI * 3.1 * t))
    phase = np.cumsum(TWO_PI * freq / SR)
    s = 0.60*np.sin(phase) + 0.26*np.sin(2*phase) + 0.12*np.sin(3*phase)
    env = np.minimum(1.0, u / 0.03) * np.minimum(1.0, (1.0 - u) / 0.04)
    write_wav("police_siren_yelp.wav", np.tanh(s * 1.35) * env * 0.85)

    # 8. Iconic GTA 'WASTED' Bass-Drop Drone
    dur = 1.35; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    f_sub = 98.0 * np.exp(-u * 1.55) + 30.0
    ph = np.cumsum(TWO_PI * f_sub / SR)
    sub = np.sin(ph) * 0.95 + 0.35 * np.sin(2 * ph)
    impact = np.exp(-u * 20.0) * fft_bandpass(rng.uniform(-1, 1, n), 60, 900) * 1.1
    env = np.minimum(1.0, u / 0.015) * np.exp(-u * 1.65)
    write_wav("wasted_sting.wav", np.tanh((sub * env + impact) * 1.75) * 0.90)

    # 9. Jurassic-Grade 44.1 kHz Dinosaur Vocalizations
    # T-Rex / Large Carnivore Roar (layered chest sub-rumble + raspy formant growl + breath)
    dur = 1.65; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.minimum(1.0, u / 0.07) * np.exp(-np.maximum(0.0, u - 0.18) * 2.1)
    f_roar = 128.0 - 52.0 * u + 16.0 * np.sin(TWO_PI * 11.0 * t)
    ph = np.cumsum(TWO_PI * f_roar / SR)
    core = 0.65*np.sin(ph) + 0.42*np.sin(2*ph) + 0.25*np.sin(3*ph) + 0.32*np.sin(0.5*ph)
    rasp = fft_bandpass(rng.uniform(-1, 1, n), 240, 1850) * (0.85 + 0.45 * np.sin(TWO_PI * 24.0 * t))
    write_wav("dino_roar_large.wav", np.tanh((core + rasp) * 1.75) * env * 0.90)

    # Velociraptor Bark/Chirp
    dur = 0.52; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.sin(np.pi * u) ** 0.7 * np.exp(-u * 1.8)
    f_ch = 580.0 + 720.0 * np.exp(-u * 5.0) + 120.0 * np.sin(TWO_PI * 34.0 * t)
    ph = np.cumsum(TWO_PI * f_ch / SR)
    rasp = fft_bandpass(rng.uniform(-1, 1, n), 900, 3800) * 0.55
    write_wav("dino_chirp_raptor.wav", np.tanh((np.sin(ph) * 0.7 + np.sin(2*ph) * 0.32 + rasp) * 1.5) * env * 0.84)

    # Herbivore Deep Bellow (Triceratops / Brachiosaurus)
    dur = 1.55; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.minimum(1.0, u / 0.12) * np.exp(-np.maximum(0.0, u - 0.32) * 2.2)
    f_bel = 82.0 + 26.0 * np.sin(np.pi * u)
    ph = np.cumsum(TWO_PI * f_bel / SR)
    horn = 0.72*np.sin(ph) + 0.45*np.sin(2*ph) + 0.22*np.sin(3*ph) + 0.12*np.sin(4*ph)
    breath = fft_bandpass(rng.uniform(-1, 1, n), 120, 680) * 0.42
    write_wav("dino_bellow_herbivore.wav", np.tanh((horn + breath) * 1.45) * env * 0.88)

    # Pteranodon High Screech
    dur = 0.88; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.minimum(1.0, u / 0.05) * np.exp(-np.maximum(0.0, u - 0.20) * 2.6)
    f_sc = 1480.0 - 460.0 * u + 95.0 * np.sin(TWO_PI * 26.0 * t)
    ph = np.cumsum(TWO_PI * f_sc / SR)
    air = fft_bandpass(rng.uniform(-1, 1, n), 1200, 5600) * 0.55
    write_wav("dino_screech_flyer.wav", np.tanh((0.68*np.sin(ph) + 0.32*np.sin(2*ph) + air) * 1.55) * env * 0.82)

    # Wing Flap
    dur = 0.34; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    env = np.sin(np.pi * u) ** 1.3
    whoosh = fft_bandpass(rng.uniform(-1, 1, n), 90, 720) * 1.25
    thump = np.sin(TWO_PI * (76.0 - 32.0 * u) * t) * 0.55
    write_wav("dino_wing_flap.wav", np.tanh((whoosh + thump) * 1.5) * env * 0.82)

    # 10. Punchy 44.1 kHz Gunfire & Explosion
    for name, dur, lo, hi, sub_f in [
        ("gun_pistol.wav",  0.22, 320, 6200, 145.0),
        ("gun_shotgun.wav", 0.38, 120, 4800, 92.0),
        ("gun_rifle.wav",   0.26, 260, 7400, 125.0),
        ("gun_sniper.wav",  0.48, 160, 8200, 108.0),
    ]:
        n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
        crack = np.exp(-u * 26.0) * fft_bandpass(rng.uniform(-1, 1, n), lo, hi) * 1.8
        tail  = np.exp(-u * 6.5)  * fft_bandpass(rng.uniform(-1, 1, n), 180, 1900) * 0.65
        punch = np.exp(-u * 18.0) * np.sin(TWO_PI * (sub_f - 55.0 * u) * t) * 0.95
        write_wav(name, np.tanh((crack + tail + punch) * 1.9) * 0.90)

    dur = 0.95; n = int(SR * dur); t = np.arange(n) / SR; u = t / dur
    boom = np.exp(-u * 3.8) * np.sin(TWO_PI * (78.0 - 44.0 * u) * t) * 1.15
    blast = np.exp(-u * 3.2) * fft_bandpass(rng.uniform(-1, 1, n), 55, 1600) * 1.45
    debris = np.exp(-u * 5.2) * fft_bandpass(rng.uniform(-1, 1, n), 1800, 7500) * 0.55
    write_wav("explosion.wav", np.tanh((boom + blast + debris) * 1.95) * 0.92)

if __name__ == "__main__":
    main()
