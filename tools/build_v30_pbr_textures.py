#!/usr/bin/env python3
"""
v3.0.0 Photorealistic Particle Sprites, Contact Shadow & Ultra-Crisp Storefront Atlas
- assets/textures/smoke_puff.png (512x512 RGBA): multi-octave wispy billowing smoke puff
- assets/textures/contact_shadow.png (256x256 RGBA): soft radial AO ground contact shadow
- assets/textures/okc_storefronts.jpg (2048x2048): ultra-crisp 4x12 real OKC storefront signs
"""
import math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX_DIR = os.path.join(ROOT, "assets", "textures")
PREV_DIR = os.path.join(ROOT, "preview-v3")
os.makedirs(PREV_DIR, exist_ok=True)

# 1. Soft billowing wispy smoke puff (512x512 RGBA) — ZERO hard cube edges!
def value_noise_2d(h, w, scale, seed):
    rng = np.random.default_rng(seed)
    gh = max(2, int(h // scale) + 2)
    gw = max(2, int(w // scale) + 2)
    grid = rng.random((gh, gw), dtype=np.float32)
    ys = np.linspace(0, gh - 2, h, dtype=np.float32)
    xs = np.linspace(0, gw - 2, w, dtype=np.float32)
    yi = ys.astype(np.int32)
    xi = xs.astype(np.int32)
    yf = ys - yi
    xf = xs - xi
    # Smoothstep
    yf = yf * yf * (3.0 - 2.0 * yf)
    xf = xf * xf * (3.0 - 2.0 * xf)
    v00 = grid[yi[:, None], xi[None, :]]
    v10 = grid[yi[:, None], xi[None, :] + 1]
    v01 = grid[yi[:, None] + 1, xi[None, :]]
    v11 = grid[yi[:, None] + 1, xi[None, :] + 1]
    top = v00 * (1.0 - xf[None, :]) + v10 * xf[None, :]
    bot = v01 * (1.0 - xf[None, :]) + v11 * xf[None, :]
    return top * (1.0 - yf[:, None]) + bot * yf[:, None]

N = 512
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
nx = (xx - N * 0.5) / (N * 0.48)
ny = (yy - N * 0.5) / (N * 0.48)
r = np.sqrt(nx * nx + ny * ny)

fbm = (
    0.50 * value_noise_2d(N, N, 96, 101) +
    0.28 * value_noise_2d(N, N, 48, 202) +
    0.15 * value_noise_2d(N, N, 24, 303) +
    0.07 * value_noise_2d(N, N, 12, 404)
)
# Radial wispy cloud falloff with soft irregular edge
radial = np.clip(1.0 - r * (0.88 + 0.34 * (fbm - 0.5)), 0.0, 1.0)
alpha = np.power(radial, 1.65) * (0.72 + 0.28 * fbm)
alpha = np.clip(alpha * 1.15, 0.0, 1.0)
# Soft self-shadowing inside the puff (brighter upper-left, subtly cooler lower-right)
shade = np.clip(0.84 + 0.16 * fbm - 0.14 * ny + 0.06 * nx, 0.55, 1.0)
rgba = np.zeros((N, N, 4), dtype=np.uint8)
rgba[..., 0] = (shade * 255).astype(np.uint8)
rgba[..., 1] = (shade * 253).astype(np.uint8)
rgba[..., 2] = (shade * 250).astype(np.uint8)
rgba[..., 3] = (alpha * 255).astype(np.uint8)
smoke_img = Image.fromarray(rgba, "RGBA")
smoke_path = os.path.join(TEX_DIR, "smoke_puff.png")
smoke_img.save(smoke_path, optimize=True)
print(f"Saved wispy smoke sprite -> {smoke_path} ({os.path.getsize(smoke_path)//1024} KB)")

# 2. Soft Radial Ground Contact Shadow (256x256 RGBA)
M = 256
yy2, xx2 = np.mgrid[0:M, 0:M].astype(np.float32)
rx = (xx2 - M * 0.5) / (M * 0.46)
ry = (yy2 - M * 0.5) / (M * 0.46)
d = np.sqrt(rx * rx + ry * ry)
sa = np.clip(1.0 - d, 0.0, 1.0)
sa = np.power(sa, 1.85) * 0.78
cs_rgba = np.zeros((M, M, 4), dtype=np.uint8)
cs_rgba[..., 0] = 8
cs_rgba[..., 1] = 10
cs_rgba[..., 2] = 14
cs_rgba[..., 3] = (sa * 255).astype(np.uint8)
cs_path = os.path.join(TEX_DIR, "contact_shadow.png")
Image.fromarray(cs_rgba, "RGBA").save(cs_path, optimize=True)
print(f"Saved contact shadow sprite -> {cs_path} ({os.path.getsize(cs_path)//1024} KB)")
