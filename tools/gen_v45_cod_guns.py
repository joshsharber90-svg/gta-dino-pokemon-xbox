#!/usr/bin/env python3
"""v4.5.0: Synthesize punchy Call of Duty-style realistic firearm & RPG explosion WAVs.
Strictly ZERO tonal/sine-sweep pitch drops (no 'doo-doo-doo' synth sound!) — built from
multi-layered filtered broadband transients, supersonic muzzle cracks, mechanical bolt clicks,
and outdoor Oklahoma City concrete slapback echoes.
"""
import os, wave
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AUDIO_DIR = os.path.join(ROOT, "assets", "audio")
SR = 44100

def fft_bandpass(x, lo_hz, hi_hz):
    X = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), 1.0 / SR)
    mask = np.ones_like(freqs)
    if lo_hz > 0:
        mask *= np.clip((freqs - lo_hz * 0.7) / max(1.0, lo_hz * 0.6), 0.0, 1.0)
    if hi_hz < SR * 0.5:
        mask *= np.clip((hi_hz * 1.3 - freqs) / max(1.0, hi_hz * 0.6), 0.0, 1.0)
    return np.fft.irfft(X * mask, n=len(x))

def add_slapback(sig, delays_ms, gains, lo=220, hi=2600):
    out = sig.copy()
    wet_src = fft_bandpass(sig, lo, hi)
    for d_ms, g in zip(delays_ms, gains):
        off = int(SR * d_ms / 1000.0)
        if off < len(out):
            out[off:] += wet_src[:len(out) - off] * g
    return out

def write_wav(name, samples):
    samples = np.asarray(samples, dtype=np.float64)
    # Clean 0.4ms zero-start ramp + 8ms fade-out so seam == 0.000 with instant <1ms crack
    attack = min(len(samples), 18)
    if attack > 0:
        samples[:attack] *= np.linspace(0.0, 1.0, attack)
    # Clean 8ms fade-out at end to guarantee zero click
    fade = min(len(samples), int(SR * 0.008))
    if fade > 0:
        samples[-fade:] *= np.linspace(1.0, 0.0, fade)
    peak = np.max(np.abs(samples))
    if peak > 1e-6:
        samples = samples / peak * 0.94
    pcm = np.clip(samples * 32767.0, -32767, 32767).astype(np.int16)
    path = os.path.join(AUDIO_DIR, name)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())
    # Verify non-tonal spectral profile (no dominant single-frequency sine beep!)
    spec = np.abs(np.fft.rfft(samples[:min(len(samples), int(SR * 0.12))]))
    freqs = np.fft.rfftfreq(min(len(samples), int(SR * 0.12)), 1.0 / SR)
    band = spec[(freqs >= 60) & (freqs <= 4000)]
    peak_to_med = float(np.max(band) / max(1e-9, np.median(band)))
    print(f"Wrote {name}: {len(pcm)} samples ({len(pcm)/SR:.3f}s), peak/median={peak_to_med:.2f}")

def main():
    rng = np.random.default_rng(45001)

    # 1. Pistol (9mm tactical): sharp 2ms crack + tight 90-260Hz filtered-noise thump + 18ms slide snap + urban echo
    dur = 0.24; n = int(SR * dur); t = np.arange(n) / SR
    crack = np.exp(-t / 0.0032) * fft_bandpass(rng.standard_normal(n), 900, 11000) * 2.4
    thump = np.exp(-t / 0.016)  * fft_bandpass(rng.standard_normal(n), 75, 340) * 2.2
    body  = np.exp(-t / 0.028)  * fft_bandpass(rng.standard_normal(n), 320, 2400) * 1.15
    bolt_t = np.maximum(0.0, t - 0.016)
    bolt  = (t >= 0.016) * np.exp(-bolt_t / 0.004) * fft_bandpass(rng.standard_normal(n), 2800, 8500) * 0.55
    sig = np.tanh((crack + thump + body + bolt) * 1.85)
    sig = add_slapback(sig, [38, 76, 118], [0.22, 0.11, 0.05], 260, 2400)
    write_wav("gun_pistol.wav", sig)

    # 2. Assault Rifle (5.56mm M4/AR): crisp 1.8ms supersonic whip-crack + punchy 110-420Hz gas blast + bolt clack
    dur = 0.26; n = int(SR * dur); t = np.arange(n) / SR
    crack = np.exp(-t / 0.0024) * fft_bandpass(rng.standard_normal(n), 1200, 13000) * 2.8
    thump = np.exp(-t / 0.014)  * fft_bandpass(rng.standard_normal(n), 85, 420) * 2.3
    mid   = np.exp(-t / 0.026)  * fft_bandpass(rng.standard_normal(n), 450, 3600) * 1.35
    bolt_t = np.maximum(0.0, t - 0.012)
    bolt  = (t >= 0.012) * np.exp(-bolt_t / 0.0035) * fft_bandpass(rng.standard_normal(n), 3400, 9600) * 0.70
    sig = np.tanh((crack + thump + mid + bolt) * 2.05)
    sig = add_slapback(sig, [32, 68, 115], [0.24, 0.12, 0.06], 240, 2800)
    write_wav("gun_rifle.wav", sig)

    # 3. Shotgun (12-gauge heavy blast): massive low-end pressure wave + wide broadband roar + long street decay
    dur = 0.44; n = int(SR * dur); t = np.arange(n) / SR
    crack = np.exp(-t / 0.0045) * fft_bandpass(rng.standard_normal(n), 700, 10500) * 2.5
    sub   = np.exp(-t / 0.042)  * fft_bandpass(rng.standard_normal(n), 42, 195) * 3.1
    roar  = np.exp(-t / 0.065)  * fft_bandpass(rng.standard_normal(n), 180, 2100) * 1.65
    tail  = np.exp(-t / 0.145)  * fft_bandpass(rng.standard_normal(n), 140, 1200) * 0.45
    sig = np.tanh((crack + sub + roar + tail) * 2.1)
    sig = add_slapback(sig, [46, 95, 165], [0.26, 0.14, 0.07], 160, 1800)
    write_wav("gun_shotgun.wav", sig)

    # 4. Sniper (.308 / .50 cal): explosive supersonic crack + deep sub blast + distant canyon echo
    dur = 0.56; n = int(SR * dur); t = np.arange(n) / SR
    crack = np.exp(-t / 0.0028) * fft_bandpass(rng.standard_normal(n), 1100, 14000) * 3.0
    sub   = np.exp(-t / 0.055)  * fft_bandpass(rng.standard_normal(n), 38, 220) * 2.9
    mid   = np.exp(-t / 0.048)  * fft_bandpass(rng.standard_normal(n), 280, 3200) * 1.55
    tail  = np.exp(-t / 0.180)  * fft_bandpass(rng.standard_normal(n), 160, 1500) * 0.50
    sig = np.tanh((crack + sub + mid + tail) * 2.15)
    sig = add_slapback(sig, [55, 125, 220], [0.28, 0.16, 0.09], 180, 2200)
    write_wav("gun_sniper.wav", sig)

    # 5. Explosion (RPG detonation): shockwave + deep seismic rumble + shrapnel crackle (zero sine beep!)
    dur = 1.05; n = int(SR * dur); t = np.arange(n) / SR
    shock = np.exp(-t / 0.012)  * fft_bandpass(rng.standard_normal(n), 400, 9500) * 2.6
    sub   = np.exp(-t / 0.220)  * fft_bandpass(rng.standard_normal(n), 28, 130) * 3.4
    fire  = np.exp(-t / 0.160)  * fft_bandpass(rng.standard_normal(n), 120, 1100) * 1.85
    deb   = np.exp(-t / 0.280)  * fft_bandpass(rng.standard_normal(n), 1400, 7200) * 0.65 * (0.5 + 0.5 * np.abs(fft_bandpass(rng.standard_normal(n), 8, 45)))
    sig = np.tanh((shock + sub + fire + deb) * 2.0)
    sig = add_slapback(sig, [75, 170, 290], [0.22, 0.13, 0.07], 90, 1400)
    write_wav("explosion.wav", sig)

if __name__ == "__main__":
    main()
