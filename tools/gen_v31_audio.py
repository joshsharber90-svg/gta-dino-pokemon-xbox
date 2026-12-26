#!/usr/bin/env python3
"""Generate high-quality 22050 Hz 16-bit mono PCM WAV audio assets for v3.1.0."""
import os, math, wave, struct, random

SR = 22050
OUT_DIR = "assets/audio"
os.makedirs(OUT_DIR, exist_ok=True)

def write_wav(name, samples):
    path = os.path.join(OUT_DIR, name)
    peak = max((abs(s) for s in samples), default=1.0)
    scale = 0.92 / max(peak, 1e-5) if peak > 0.92 else 1.0
    data = bytearray()
    for s in samples:
        v = max(-1.0, min(1.0, s * scale))
        data.extend(struct.pack("<h", int(v * 32767.0)))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(bytes(data))
    print(f"wrote {path} ({len(samples)} samples, {len(samples)/SR:.2f}s)")

def make_noise(n, seed=42):
    rng = random.Random(seed)
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]

def lowpass(xs, cutoff):
    rc = 1.0 / (2.0 * math.pi * cutoff)
    dt = 1.0 / SR
    a = dt / (rc + dt)
    out = []
    y = 0.0
    for x in xs:
        y = y + a * (x - y)
        out.append(y)
    return out

def bandpass(xs, f0, q=4.0):
    w0 = 2.0 * math.pi * f0 / SR
    alpha = math.sin(w0) / (2.0 * q)
    b0 = alpha
    b1 = 0.0
    b2 = -alpha
    a0 = 1.0 + alpha
    a1 = -2.0 * math.cos(w0)
    a2 = 1.0 - alpha
    b0 /= a0; b2 /= a0; a1 /= a0; a2 /= a0
    out = []
    x1 = x2 = y1 = y2 = 0.0
    for x in xs:
        y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, x
        y2, y1 = y1, y
        out.append(y)
    return out

# 1. Car Engine Loop (exact integer cycles for click-free seamless looping, base firing ~56 Hz)
def gen_car_engine():
    dur = 2.0
    n = int(SR * dur)
    f0 = 56.0  # exact 112 cycles in 2.0s
    nz = lowpass(make_noise(n, 101), 420.0)
    out = []
    for i in range(n):
        t = i / SR
        # V8 uneven firing burble + harmonic warmth
        w = 2.0 * math.pi * f0 * t
        s = (
            0.48 * math.sin(w)
            + 0.34 * math.sin(2.0 * w + 0.3)
            + 0.22 * math.sin(3.0 * w + 0.7)
            + 0.14 * math.sin(4.0 * w + 1.1)
            + 0.09 * math.sin(6.0 * w)
            + 0.16 * math.sin(0.5 * w)  # deep exhaust sub-pulse
        )
        # Subtle cylinder lope modulation (integer 4 Hz in 2s = 8 cycles)
        lope = 0.86 + 0.14 * math.sin(2.0 * math.pi * 4.0 * t)
        val = math.tanh((s * lope + nz[i] * 0.22) * 1.45) * 0.78
        out.append(val)
    write_wav("car_engine_loop.wav", out)

# 2. Tire Screech Loop (seamless 1.2s resonant rubber squeal)
def gen_tire_screech():
    dur = 1.2
    n = int(SR * dur)
    nz = make_noise(n, 202)
    b1 = bandpass(nz, 1180.0, q=9.0)
    b2 = bandpass(nz, 2320.0, q=7.0)
    grit = bandpass(nz, 580.0, q=2.5)
    out = []
    for i in range(n):
        t = i / SR
        mod = 0.82 + 0.18 * math.sin(2.0 * math.pi * (5.0 / dur) * t)
        s = (b1[i] * 2.4 + b2[i] * 1.5 + grit[i] * 0.65) * mod
        out.append(math.tanh(s * 1.6) * 0.72)
    # Crossfade last 400 samples for seamless loop
    xf = 400
    for k in range(xf):
        a = k / xf
        out[k] = out[k] * a + out[n - xf + k] * (1.0 - a)
    write_wav("tire_screech_loop.wav", out[:n - xf])

# 3. Car Horn (dual-tone 400 Hz + 500 Hz American car horn)
def gen_car_horn():
    dur = 0.42
    n = int(SR * dur)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        env = min(1.0, u / 0.04) * min(1.0, (1.0 - u) / 0.08)
        s = 0.0
        for f in (400.0, 502.0):
            for h, amp in ((1, 0.55), (2, 0.32), (3, 0.20), (4, 0.12), (5, 0.06)):
                s += amp * math.sin(2.0 * math.pi * f * h * t)
        out.append(math.tanh(s * 0.95) * env * 0.82)
    write_wav("car_horn.wav", out)

# 4. Car Door Open (metallic latch click + hollow release)
def gen_car_door_open():
    dur = 0.28
    n = int(SR * dur)
    nz = bandpass(make_noise(n, 303), 1850.0, q=3.0)
    lo = lowpass(make_noise(n, 304), 320.0)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        click1 = math.exp(-u * 38.0) * (math.sin(2.0 * math.pi * 1620.0 * t) * 0.5 + nz[i] * 1.4)
        latch  = (math.exp(-(u - 0.18) * 28.0) if u > 0.18 else 0.0) * (math.sin(2.0 * math.pi * 920.0 * t) * 0.45 + nz[i] * 0.9)
        whoosh = math.sin(math.pi * u) * lo[i] * 0.85
        out.append(math.tanh((click1 + latch + whoosh) * 1.6) * 0.78)
    write_wav("car_door_open.wav", out)

# 5. Car Door Close (heavy damped automotive thud + lock click)
def gen_car_door_close():
    dur = 0.24
    n = int(SR * dur)
    nz = lowpass(make_noise(n, 404), 520.0)
    hi = bandpass(make_noise(n, 405), 1400.0, q=3.5)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        thud = math.exp(-u * 14.0) * (math.sin(2.0 * math.pi * (95.0 - 45.0 * u) * t) * 0.95 + nz[i] * 0.9)
        clunk = math.exp(-u * 26.0) * (math.sin(2.0 * math.pi * 340.0 * t) * 0.45 + hi[i] * 1.1)
        out.append(math.tanh((thud + clunk) * 1.8) * 0.88)
    write_wav("car_door_close.wav", out)

# 6. Car Crash (metallic crunch + low impact boom + glass rattle)
def gen_car_crash():
    dur = 0.58
    n = int(SR * dur)
    nz = make_noise(n, 505)
    lo = lowpass(nz, 240.0)
    mid = bandpass(nz, 860.0, q=1.8)
    glass = bandpass(nz, 3800.0, q=3.0)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        boom = math.exp(-u * 7.5) * (math.sin(2.0 * math.pi * (110.0 - 65.0 * u) * t) * 0.95 + lo[i] * 1.4)
        crunch = math.exp(-u * 5.2) * mid[i] * 1.8
        shatter = (math.exp(-(u - 0.08) * 6.0) if u > 0.08 else 0.0) * glass[i] * 1.4
        out.append(math.tanh((boom + crunch + shatter) * 1.9) * 0.92)
    write_wav("car_crash.wav", out)

# 7. Large Carnivore Roar (T-Rex / Spino / Allo / Carno)
def gen_dino_roar_large():
    dur = 1.35
    n = int(SR * dur)
    nz = make_noise(n, 606)
    rasp = bandpass(nz, 640.0, q=2.2)
    breath = lowpass(nz, 900.0)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        u = t / dur
        env = min(1.0, u / 0.09) * math.exp(-max(0.0, u - 0.28) * 2.8)
        f = 135.0 - 62.0 * (u ** 0.85) + 18.0 * math.sin(2.0 * math.pi * 17.0 * t)
        phase += 2.0 * math.pi * f / SR
        growl = (
            0.55 * math.sin(phase)
            + 0.35 * math.sin(2.0 * phase + 0.4)
            + 0.22 * math.sin(3.0 * phase)
            + 0.14 * math.sin(0.5 * phase)
        )
        formant = rasp[i] * (1.4 + 0.8 * math.sin(math.pi * u)) + breath[i] * 0.45
        out.append(math.tanh((growl + formant) * 1.95) * env * 0.90)
    write_wav("dino_roar_large.wav", out)

# 8. Raptor Chirp / Bark (Velociraptor / Dilophosaurus)
def gen_dino_chirp_raptor():
    dur = 0.46
    n = int(SR * dur)
    nz = bandpass(make_noise(n, 707), 1600.0, q=3.2)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        u = t / dur
        # Two-syllable predatory bark-chirp
        e1 = math.sin(math.pi * min(1.0, u / 0.42)) if u < 0.42 else 0.0
        e2 = math.sin(math.pi * ((u - 0.48) / 0.50)) if 0.48 <= u <= 0.98 else 0.0
        env = max(e1, e2 * 0.9)
        f = 520.0 + 360.0 * math.sin(math.pi * u) + 55.0 * math.sin(2.0 * math.pi * 34.0 * t)
        phase += 2.0 * math.pi * f / SR
        s = 0.55 * math.sin(phase) + 0.30 * math.sin(2.0 * phase) + 0.18 * math.sin(3.0 * phase) + nz[i] * 0.95
        out.append(math.tanh(s * 1.65) * env * 0.84)
    write_wav("dino_chirp_raptor.wav", out)

# 9. Herbivore Bellow (Brachiosaurus / Diplodocus / Trike / Stego)
def gen_dino_bellow_herbivore():
    dur = 1.50
    n = int(SR * dur)
    nz = lowpass(make_noise(n, 808), 380.0)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        u = t / dur
        env = min(1.0, u / 0.16) * math.exp(-max(0.0, u - 0.35) * 2.4)
        f = 105.0 + 38.0 * math.sin(math.pi * u) - 28.0 * u + 4.5 * math.sin(2.0 * math.pi * 5.5 * t)
        phase += 2.0 * math.pi * f / SR
        s = 0.60 * math.sin(phase) + 0.34 * math.sin(2.0 * phase) + 0.18 * math.sin(3.0 * phase) + nz[i] * 0.35
        out.append(math.tanh(s * 1.35) * env * 0.86)
    write_wav("dino_bellow_herbivore.wav", out)

# 10. Flyer Screech (Pteranodon / Quetzalcoatlus)
def gen_dino_screech_flyer():
    dur = 0.85
    n = int(SR * dur)
    nz = bandpass(make_noise(n, 909), 2400.0, q=5.0)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        u = t / dur
        env = min(1.0, u / 0.06) * math.exp(-max(0.0, u - 0.25) * 3.1)
        f = 1480.0 - 520.0 * (u ** 1.1) + 95.0 * math.sin(2.0 * math.pi * 29.0 * t)
        phase += 2.0 * math.pi * f / SR
        s = 0.50 * math.sin(phase) + 0.28 * math.sin(2.0 * phase) + 0.15 * math.sin(3.0 * phase) + nz[i] * 1.35
        out.append(math.tanh(s * 1.55) * env * 0.78)
    write_wav("dino_screech_flyer.wav", out)

# 11. Dino Wing Flap (heavy leathery air whoosh)
def gen_dino_wing_flap():
    dur = 0.34
    n = int(SR * dur)
    nz = make_noise(n, 1010)
    lo = lowpass(nz, 340.0)
    mid = bandpass(nz, 520.0, q=1.5)
    out = []
    for i in range(n):
        t = i / SR
        u = t / dur
        env = (math.sin(math.pi * (u ** 0.75))) ** 1.4
        thump = math.sin(2.0 * math.pi * (72.0 - 30.0 * u) * t) * 0.45 * math.exp(-u * 6.0)
        s = thump + lo[i] * 1.35 + mid[i] * 0.85
        out.append(math.tanh(s * 1.5) * env * 0.82)
    write_wav("dino_wing_flap.wav", out)

gen_car_engine()
gen_tire_screech()
gen_car_horn()
gen_car_door_open()
gen_car_door_close()
gen_car_crash()
gen_dino_roar_large()
gen_dino_chirp_raptor()
gen_dino_bellow_herbivore()
gen_dino_screech_flyer()
gen_dino_wing_flap()
print("ALL 11 WAV FILES GENERATED!")
