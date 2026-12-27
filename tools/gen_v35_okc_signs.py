#!/usr/bin/env python3
"""Generate ultra-crisp street-level Oklahoma City signs, Interstate shields, OKCPD markings & plates."""
import os, math
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX_DIR = os.path.join(ROOT, "assets", "textures")

def load_font(size, bold=True):
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf" if bold else "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",
    ]
    for p in candidates:
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def add_weathering(im, strength=0.05, seed=7):
    rng = np.random.default_rng(seed)
    arr = np.asarray(im, dtype=np.float32)
    h, w = arr.shape[:2]
    # Subtle fine grain + vertical rain-streak patina for photographic realism
    grain = (rng.random((h, w, 1), dtype=np.float32) - 0.5) * (255.0 * strength)
    streaks = (rng.random((1, w, 1), dtype=np.float32) - 0.5) * (255.0 * strength * 0.65)
    arr[..., :3] = np.clip(arr[..., :3] + grain + streaks, 0, 255)
    return Image.fromarray(arr.astype(np.uint8), im.mode)

def draw_interstate_shield(draw, x0, y0, w, h, num_text):
    # Background mounting plate (dark weathered aluminum)
    pad = 22
    draw.rounded_rectangle([x0+pad, y0+pad, x0+w-pad, y0+h-pad], radius=36, fill=(28, 32, 36, 255))
    # Shield polygon/rounded body
    sx0, sy0, sx1, sy1 = x0 + 46, y0 + 36, x0 + w - 46, y0 + h - 36
    sw, sh = sx1 - sx0, sy1 - sy0
    # Outer white reflective border
    draw.rounded_rectangle([sx0, sy0, sx1, sy1], radius=58, fill=(238, 240, 242, 255))
    # Inner navy blue lower body
    draw.rounded_rectangle([sx0+14, sy0+14, sx1-14, sy1-14], radius=48, fill=(14, 58, 128, 255))
    # Red Interstate crown top 28%
    crown_h = int(sh * 0.28)
    draw.rounded_rectangle([sx0+14, sy0+14, sx1-14, sy0+crown_h+16], radius=44, fill=(184, 28, 36, 255))
    draw.rectangle([sx0+14, sy0+crown_h-6, sx1-14, sy0+crown_h+14], fill=(184, 28, 36, 255))
    # Crisp white horizontal divider bar
    draw.rectangle([sx0+14, sy0+crown_h+10, sx1-14, sy0+crown_h+22], fill=(238, 240, 242, 255))

    f_top = load_font(44, True)
    f_state = load_font(34, True)
    f_num = load_font(170 if len(num_text) <= 2 else 142, True)

    cx = (sx0 + sx1) // 2
    draw.text((cx, sy0 + int(crown_h * 0.54)), "INTERSTATE", fill=(244, 246, 248, 255), font=f_top, anchor="mm")
    draw.text((cx, sy0 + crown_h + 52), "OKLAHOMA", fill=(236, 240, 246, 255), font=f_state, anchor="mm")
    draw.text((cx, sy0 + crown_h + int((sh - crown_h) * 0.58)), num_text, fill=(246, 248, 250, 255), font=f_num, anchor="mm")
    # Mounting bolts
    for bx in (cx - 120, cx + 120):
        for by in (sy0 + 38, sy1 - 38):
            draw.ellipse([bx-7, by-7, bx+7, by+7], fill=(168, 174, 180, 255), outline=(72, 76, 82, 255), width=2)

def draw_us_shield(draw, x0, y0, w, h, num_text):
    pad = 22
    draw.rounded_rectangle([x0+pad, y0+pad, x0+w-pad, y0+h-pad], radius=36, fill=(28, 32, 36, 255))
    sx0, sy0, sx1, sy1 = x0 + 48, y0 + 38, x0 + w - 48, y0 + h - 38
    draw.rounded_rectangle([sx0, sy0, sx1, sy1], radius=48, fill=(22, 24, 28, 255))
    draw.rounded_rectangle([sx0+14, sy0+14, sx1-14, sy1-14], radius=38, fill=(236, 238, 236, 255))
    draw.rectangle([sx0+22, sy0+125, sx1-22, sy0+136], fill=(22, 24, 28, 255))
    cx = (sx0 + sx1) // 2
    draw.text((cx, sy0 + 72), "OKLAHOMA US", fill=(20, 22, 26, 255), font=load_font(42, True), anchor="mm")
    draw.text((cx, sy0 + 275), num_text, fill=(18, 20, 24, 255), font=load_font(176, True), anchor="mm")

def draw_okc_street_sign(draw, x0, y0, w, h, name, block_text):
    # Authentic MUTCD Interstate-green OKC street blade
    bx0, by0, bx1, by1 = x0 + 18, y0 + 88, x0 + w - 18, y0 + h - 88
    draw.rounded_rectangle([bx0, by0, bx1, by1], radius=28, fill=(234, 238, 234, 255))
    draw.rounded_rectangle([bx0+10, by0+10, bx1-10, by1-10], radius=22, fill=(14, 108, 64, 255))
    draw.rounded_rectangle([bx0+18, by0+18, bx1-18, by1-18], radius=16, outline=(232, 238, 234, 255), width=4)
    cx = (bx0 + bx1) // 2
    cy = (by0 + by1) // 2
    f_main = load_font(48 if len(name) <= 13 else 42, True)
    f_sub  = load_font(28, True)
    draw.text((cx, cy - 22), name, fill=(244, 248, 244, 255), font=f_main, anchor="mm")
    draw.text((cx, cy + 54), block_text, fill=(216, 232, 220, 255), font=f_sub, anchor="mm")
    # Small OKC skyline emblem left corner
    draw.rectangle([bx0+32, by0+30, bx0+98, by0+62], fill=(228, 236, 230, 255))
    draw.text((bx0+65, by0+46), "OKC", fill=(14, 108, 64, 255), font=load_font(22, True), anchor="mm")

def build_okc_signs():
    W, H = 2048, 1024
    im = Image.new("RGBA", (W, H), (22, 26, 30, 255))
    draw = ImageDraw.Draw(im)
    cw, ch = W // 4, H // 2
    draw_interstate_shield(draw, 0*cw, 0, cw, ch, "35")
    draw_interstate_shield(draw, 1*cw, 0, cw, ch, "40")
    draw_interstate_shield(draw, 2*cw, 0, cw, ch, "240")
    draw_us_shield(draw,         3*cw, 0, cw, ch, "77")

    streets = [
        ("N ROBINSON AVE", "100 N · DOWNTOWN OKC"),
        ("W RENO AVE",     "200 W · BRICKTOWN"),
        ("E SHERIDAN AVE", "100 E · CANAL DIST"),
        ("SE 83RD ST",     "807 SE · WD DIST"),
    ]
    for i, (nm, blk) in enumerate(streets):
        draw_okc_street_sign(draw, i*cw, ch, cw, ch, nm, blk)

    im = add_weathering(im, 0.035, 35)
    out = os.path.join(TEX_DIR, "okc_signs.png")
    im.save(out, "PNG", optimize=True)
    print(f"wrote {out} ({W}x{H}, {os.path.getsize(out)//1024} KB)")

def draw_star(draw, cx, cy, r_out, r_in, fill, outline):
    pts = []
    for k in range(10):
        ang = -math.pi / 2 + k * math.pi / 5
        r = r_out if k % 2 == 0 else r_in
        pts.append((cx + math.cos(ang) * r, cy + math.sin(ang) * r))
    draw.polygon(pts, fill=fill, outline=outline)

def build_police_and_plates():
    W, H = 1024, 512
    im = Image.new("RGBA", (W, H), (236, 238, 240, 255))
    draw = ImageDraw.Draw(im)

    # Top half (y: 0..256): Authentic Oklahoma City Police Cruiser side livery
    draw.rectangle([0, 0, W, 256], fill=(238, 240, 242, 255))
    # Deep navy lower beltline + crisp Oklahoma gold accent stripe
    draw.rectangle([0, 168, W, 242], fill=(16, 36, 78, 255))
    draw.rectangle([0, 152, W, 168], fill=(214, 168, 46, 255))
    draw.rectangle([0, 242, W, 252], fill=(214, 168, 46, 255))
    # OKC Police gold star shield on front door
    draw.ellipse([78, 48, 210, 180], fill=(16, 36, 78, 255), outline=(214, 168, 46, 255), width=6)
    draw_star(draw, 144, 114, 52, 22, (226, 182, 54, 255), (120, 86, 18, 255))
    draw.text((144, 114), "OKC", fill=(16, 36, 78, 255), font=load_font(22, True), anchor="mm")
    # Crisp lettering
    draw.text((246, 68),  "OKLAHOMA CITY", fill=(16, 36, 78, 255), font=load_font(54, True), anchor="lm")
    draw.text((246, 122), "POLICE",        fill=(16, 36, 78, 255), font=load_font(66, True), anchor="lm")
    draw.text((246, 205), "TO PROTECT & SERVE  ·  EMERGENCY 911", fill=(236, 240, 246, 255), font=load_font(28, True), anchor="lm")
    draw.text((920, 96),  "405", fill=(184, 34, 38, 255), font=load_font(60, True), anchor="mm")

    # Bottom half (y: 256..512): 2 authentic Oklahoma license plates side-by-side
    plates = [("OKC-405", "EXPLORE OKLAHOMA"), ("OKCPD-9", "OKLAHOMA CITY")]
    for idx, (code, motto) in enumerate(plates):
        px0, py0, px1, py1 = idx * 512 + 24, 280, (idx + 1) * 512 - 24, 488
        # Sky-blue gradient plate body
        draw.rounded_rectangle([px0, py0, px1, py1], radius=20, fill=(236, 242, 248, 255), outline=(36, 74, 138, 255), width=6)
        draw.rectangle([px0+8, py0+8, px1-8, py0+62], fill=(42, 112, 192, 255))
        draw.rectangle([px0+8, py1-42, px1-8, py1-8], fill=(188, 68, 38, 255)) # Oklahoma red-earth footer bar
        cx = (px0 + px1) // 2
        draw.text((cx, py0 + 35), "OKLAHOMA", fill=(246, 248, 250, 255), font=load_font(34, True), anchor="mm")
        draw.text((cx, py0 + 118), code, fill=(18, 42, 92, 255), font=load_font(78, True), anchor="mm")
        draw.text((cx, py1 - 24), motto, fill=(248, 240, 224, 255), font=load_font(20, True), anchor="mm")

    im = add_weathering(im, 0.028, 99)
    out = os.path.join(TEX_DIR, "okc_police_decal.png")
    im.save(out, "PNG", optimize=True)
    print(f"wrote {out} ({W}x{H}, {os.path.getsize(out)//1024} KB)")

if __name__ == "__main__":
    build_okc_signs()
    build_police_and_plates()
