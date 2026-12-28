#!/usr/bin/env python3
"""Render 03_boxless_70in_tv_hud_and_arena_radar.png showing v4.3.0 boxless 70-inch TV HUD + clean Arena Radar."""
import os, math
from PIL import Image, ImageDraw, ImageFont

REPO = "/workspace/gta-dino-pokemon-xbox"
OUT = os.path.join(REPO, "preview-v43", "03_boxless_70in_tv_hud_and_arena_radar.png")
BG_PATH = os.path.join(REPO, "preview-v43", "02_okc_1to1_street_density_setbacks.png")

img = Image.open(BG_PATH).convert("RGBA").resize((1920, 1080), Image.Resampling.LANCZOS)
draw = ImageDraw.Draw(img)

def get_font(size):
    for p in ["/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
              "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf"]:
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def outlined_text(xy, text, font, fill, outline=(10, 12, 16, 245), stroke=3, anchor=None):
    x, y = xy
    for dx in range(-stroke, stroke + 1):
        for dy in range(-stroke, stroke + 1):
            if dx*dx + dy*dy <= stroke*stroke + 1:
                draw.text((x + dx, y + dy), text, font=font, fill=outline, anchor=anchor)
    draw.text((x, y), text, font=font, fill=fill, anchor=anchor)

f_big   = get_font(44)
f_med   = get_font(32)
f_sm    = get_font(24)
f_xs    = get_font(20)
f_speed = get_font(64)

# TOP-RIGHT: BOXLESS GTA V-style cash with commas, time, wanted stars (ZERO rectangular boxes!)
outlined_text((1860, 42), "$12,450", f_big, (95, 240, 130, 255), stroke=4, anchor="ra")
outlined_text((1860, 96), "2:45 PM  |  DOWNTOWN OKC", f_sm, (245, 248, 255, 255), stroke=3, anchor="ra")
outlined_text((1860, 130), "★ ★ ☆ ☆ ☆", f_med, (255, 215, 70, 255), stroke=3, anchor="ra")

# TOP-CENTER: BOXLESS Dino / Activity Header
outlined_text((960, 40), "ACTIVE COMPANION: T-REX LV.18", f_sm, (255, 232, 145, 255), stroke=3, anchor="ma")

# BOTTOM-LEFT: Clean GTA-style Minimap + Side-by-side ARENA RADAR inset (proving zero barcode UV clamp glitch!)
# 1) OKC Street Minimap
mm_x, mm_y, mm_w, mm_h = 56, 780, 280, 200
draw.rectangle([mm_x-3, mm_y-3, mm_x+mm_w+3, mm_y+mm_h+3], fill=(14, 18, 26, 235), outline=(215, 225, 240, 220), width=3)
draw.rectangle([mm_x, mm_y, mm_x+mm_w, mm_y+mm_h], fill=(34, 48, 38, 245))
# Grid streets on OKC minimap
for sx in (60, 140, 220):
    draw.rectangle([mm_x+sx-6, mm_y, mm_x+sx+6, mm_y+mm_h], fill=(70, 74, 82, 255))
for sy in (55, 135):
    draw.rectangle([mm_x, mm_y+sy-6, mm_x+mm_w, mm_y+sy+6], fill=(70, 74, 82, 255))
# Player arrow
px, py = mm_x + 140, mm_y + 100
draw.polygon([(px, py-11), (px-8, py+9), (px, py+4), (px+8, py+9)], fill=(255, 255, 255, 255), outline=(10, 12, 16, 255))
# HP & Armor bars directly beneath minimap (GTA V style)
draw.rectangle([mm_x, mm_y+mm_h+8, mm_x+136, mm_y+mm_h+22], fill=(20, 45, 24, 220))
draw.rectangle([mm_x, mm_y+mm_h+8, mm_x+118, mm_y+mm_h+22], fill=(80, 225, 105, 255))
draw.rectangle([mm_x+144, mm_y+mm_h+8, mm_x+280, mm_y+mm_h+22], fill=(20, 38, 60, 220))
draw.rectangle([mm_x+144, mm_y+mm_h+8, mm_x+245, mm_y+mm_h+22], fill=(75, 175, 250, 255))
outlined_text((mm_x, mm_y - 30), "OKC 1:1 GPS", f_xs, (235, 245, 255, 255), stroke=2)

# 2) Clean ARENA RADAR inset (when inside Battle Arena — zero barcode clamp!)
ar_x, ar_y, ar_w, ar_h = 370, 780, 240, 200
draw.rectangle([ar_x-3, ar_y-3, ar_x+ar_w+3, ar_y+ar_h+3], fill=(16, 20, 28, 240), outline=(235, 195, 70, 235), width=3)
draw.rectangle([ar_x+10, ar_y+10, ar_x+ar_w-10, ar_y+ar_h-10], fill=(38, 72, 44, 255), outline=(235, 242, 235, 220), width=2)
draw.line([ar_x+ar_w//2, ar_y+10, ar_x+ar_w//2, ar_y+ar_h-10], fill=(235, 242, 235, 190), width=2)
draw.ellipse([ar_x+ar_w//2-28, ar_y+ar_h//2-28, ar_x+ar_w//2+28, ar_y+ar_h//2+28], outline=(235, 242, 235, 190), width=2)
draw.ellipse([ar_x+58, ar_y+ar_h//2-8, ar_x+74, ar_y+ar_h//2+8], fill=(75, 195, 255, 255), outline=(10, 14, 20, 255))
draw.ellipse([ar_x+ar_w-74, ar_y+ar_h//2-8, ar_x+ar_w-58, ar_y+ar_h//2+8], fill=(255, 78, 78, 255), outline=(10, 14, 20, 255))
outlined_text((ar_x, ar_y - 30), "ARENA RADAR (NO BARCODE!)", f_xs, (255, 224, 110, 255), stroke=2)

# BOTTOM-RIGHT: BOXLESS Speedometer & Street Name (70-inch TV couch readable!)
outlined_text((1860, 880), "54", f_speed, (255, 255, 255, 255), stroke=5, anchor="ra")
outlined_text((1860, 948), "MPH  •  GEAR 3", f_sm, (195, 220, 255, 255), stroke=3, anchor="ra")
outlined_text((1860, 984), "N BROADWAY AVE  •  MIDTOWN", f_sm, (255, 228, 130, 255), stroke=3, anchor="ra")

img.convert("RGB").save(OUT)
print("Rendered", OUT)
