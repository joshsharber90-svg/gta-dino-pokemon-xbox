#!/usr/bin/env python3
"""Fetch real CC0 2K photographic PBR texture packs from Poly Haven API for v3.5.0."""
import os, json, urllib.request
from concurrent.futures import ThreadPoolExecutor, as_completed
from io import BytesIO
from PIL import Image, ImageEnhance
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEX_DIR = os.path.join(ROOT, "assets", "textures")
os.makedirs(TEX_DIR, exist_ok=True)
HEADERS = {"User-Agent": "GTADinoPokemonXbox/3.5.0"}

SETS = [
    ("asphalt",          "asphalt_02",            None),
    ("concrete",         "concrete_floor_worn_001", None),
    ("brick",            "brick_wall_02",         None),
    ("grass",            "grass_ground",          None),
    ("bark",             "bark_brown_02",         None),
    ("paver",            "brick_pavement_02",     None),
    ("limestone",        "castle_brick_02_white", None),
    ("metal_corrugated", "corrugated_iron_02",    None),
    ("siding",           "grey_plaster_02",       None),
    ("red_soil",         "brown_mud_dry",         "okc_red_clay"),
    ("foliage",          "forest_leaves_03",      "green_foliage"),
]

def get_json(url):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=25) as r:
        return json.loads(r.read())

def download_bytes(url):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=45) as r:
        return r.read()

def pick_url(files_json, keys):
    for k in keys:
        node = files_json.get(k)
        if not isinstance(node, dict):
            continue
        res = node.get("2k") or node.get("1k")
        if not isinstance(res, dict):
            continue
        for fmt in ("jpg", "png"):
            if fmt in res and "url" in res[fmt]:
                return res[fmt]["url"]
    return None

def save_2k_jpg(raw_bytes, out_path, mode="RGB", tint=None, quality=86):
    im = Image.open(BytesIO(raw_bytes)).convert(mode)
    if im.size != (2048, 2048):
        im = im.resize((2048, 2048), Image.Resampling.LANCZOS)
    if tint == "okc_red_clay":
        arr = np.asarray(im, dtype=np.float32)
        # Authentic Oklahoma red-clay soil grading while keeping real photographic micro-detail
        arr[..., 0] = np.clip(arr[..., 0] * 1.28 + 18.0, 0, 255)
        arr[..., 1] = np.clip(arr[..., 1] * 0.80 + 4.0, 0, 255)
        arr[..., 2] = np.clip(arr[..., 2] * 0.62, 0, 255)
        im = Image.fromarray(arr.astype(np.uint8), "RGB")
    elif tint == "green_foliage":
        arr = np.asarray(im, dtype=np.float32)
        # Lush Oklahoma oak/elm canopy green grading from real CC0 photographic leaf scan
        arr[..., 0] = np.clip(arr[..., 0] * 0.72, 0, 255)
        arr[..., 1] = np.clip(arr[..., 1] * 1.18 + 14.0, 0, 255)
        arr[..., 2] = np.clip(arr[..., 2] * 0.68, 0, 255)
        im = Image.fromarray(arr.astype(np.uint8), "RGB")
    im.save(out_path, "JPEG", quality=quality, optimize=True)
    return os.path.getsize(out_path)

def fetch_one(prefix, ph_id, tint):
    meta = get_json(f"https://api.polyhaven.com/files/{ph_id}")
    diff_url = pick_url(meta, ["Diffuse", "col", "albedo"])
    nor_url  = pick_url(meta, ["nor_dx", "Normal", "nor_gl"])
    rough_url = pick_url(meta, ["Rough", "arm", "rough_ao"])
    if not (diff_url and nor_url and rough_url):
        raise RuntimeError(f"Missing maps for {ph_id}: diff={bool(diff_url)} nor={bool(nor_url)} rough={bool(rough_url)}")
    sizes = {}
    sizes["diff"]  = save_2k_jpg(download_bytes(diff_url),  os.path.join(TEX_DIR, f"{prefix}_diff.jpg"),  "RGB", tint, 86)
    sizes["nor"]   = save_2k_jpg(download_bytes(nor_url),   os.path.join(TEX_DIR, f"{prefix}_nor.jpg"),   "RGB", None, 86)
    sizes["rough"] = save_2k_jpg(download_bytes(rough_url), os.path.join(TEX_DIR, f"{prefix}_rough.jpg"), "RGB", None, 82)
    return prefix, ph_id, sizes

def main():
    total = 0
    with ThreadPoolExecutor(max_workers=6) as ex:
        futs = [ex.submit(fetch_one, p, pid, t) for p, pid, t in SETS]
        for f in as_completed(futs):
            prefix, ph_id, sizes = f.result()
            mb = sum(sizes.values()) / (1024 * 1024)
            total += sum(sizes.values())
            print(f"[OK] {prefix:17s} <- {ph_id:24s} ({mb:.2f} MB: diff={sizes['diff']//1024}K nor={sizes['nor']//1024}K rough={sizes['rough']//1024}K)")
    print(f"Total 2K CC0 PBR pack: {total/(1024*1024):.2f} MB across {len(SETS)} sets ({len(SETS)*3} textures)")

if __name__ == "__main__":
    main()
