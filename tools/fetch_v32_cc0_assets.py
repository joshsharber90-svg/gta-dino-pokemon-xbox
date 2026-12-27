#!/usr/bin/env python3
"""Fetch real CC0 Poly Haven photographic PBR textures & 3D-scanned sidewalk prop models
and pack the downloaded .gltf + .bin + .jpg into compact self-contained .glb files."""
import json, os, struct, tempfile, urllib.request
from io import BytesIO
from PIL import Image

REPO = "/workspace/gta-dino-pokemon-xbox"
TEX_DIR = os.path.join(REPO, "assets", "textures")
MOD_DIR = os.path.join(REPO, "assets", "models")

def fetch_bytes(url):
    req = urllib.request.Request(url, headers={"User-Agent": "GtaDinoPokemon-AssetFetcher/1.0"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()

def save_jpg(url, out_path, max_dim=1024, quality=84):
    raw = fetch_bytes(url)
    img = Image.open(BytesIO(raw)).convert("RGB")
    if max(img.size) > max_dim:
        img.thumbnail((max_dim, max_dim), Image.LANCZOS)
    img.save(out_path, "JPEG", quality=quality, optimize=True)
    print(f"Saved {out_path} ({os.path.getsize(out_path)} bytes, {img.size})")

# 1. Photographic CC0 brick paver sidewalk PBR textures (brick_pavement_02)
b_info = json.loads(fetch_bytes("https://api.polyhaven.com/files/brick_pavement_02"))
save_jpg(b_info["Diffuse"]["1k"]["jpg"]["url"], os.path.join(TEX_DIR, "paver_diff.jpg"), 1024, 85)
nor_key = "nor_dx" if "nor_dx" in b_info else "nor_gl"
save_jpg(b_info[nor_key]["1k"]["jpg"]["url"], os.path.join(TEX_DIR, "paver_nor.jpg"), 1024, 85)
save_jpg(b_info["Rough"]["1k"]["jpg"]["url"], os.path.join(TEX_DIR, "paver_rough.jpg"), 1024, 85)

# 2. Pack real Poly Haven CC0 glTF 1k scans into compact GLB (512px JPG textures for Series S VRAM)
def pack_polyhaven_glb(asset_id, out_glb_name, tex_max=512):
    info = json.loads(fetch_bytes(f"https://api.polyhaven.com/files/{asset_id}"))
    g_entry = info["gltf"]["1k"]["gltf"]
    gltf = json.loads(fetch_bytes(g_entry["url"]))
    inc = g_entry.get("include", {})

    # Download binary buffer
    bin_bytes = b""
    for k, v in inc.items():
        if k.endswith(".bin"):
            bin_bytes = fetch_bytes(v["url"])
            break
    if not bin_bytes:
        raise RuntimeError(f"No .bin for {asset_id}")

    buf = bytearray(bin_bytes)
    while len(buf) % 4 != 0:
        buf.append(0)

    # Clear external buffer URI
    gltf["buffers"][0].pop("uri", None)

    # Embed each image as a bufferView with resized JPEG (zero WebP!)
    bvs = gltf.setdefault("bufferViews", [])
    for img_obj in gltf.get("images", []):
        uri = img_obj.get("uri", "")
        if uri in inc:
            raw_img = fetch_bytes(inc[uri]["url"])
            im = Image.open(BytesIO(raw_img))
            has_alpha = (im.mode in ("RGBA", "LA") or "transparency" in im.info)
            if max(im.size) > tex_max:
                im.thumbnail((tex_max, tex_max), Image.LANCZOS)
            bio = BytesIO()
            if has_alpha:
                im.convert("RGBA").save(bio, "PNG", optimize=True)
                mime = "image/png"
            else:
                im.convert("RGB").save(bio, "JPEG", quality=82, optimize=True)
                mime = "image/jpeg"
            img_data = bio.getvalue()
            offset = len(buf)
            buf.extend(img_data)
            while len(buf) % 4 != 0:
                buf.append(0)
            bv_idx = len(bvs)
            bvs.append({"buffer": 0, "byteOffset": offset, "byteLength": len(img_data)})
            img_obj.pop("uri", None)
            img_obj["bufferView"] = bv_idx
            img_obj["mimeType"] = mime

    gltf["buffers"][0]["byteLength"] = len(buf)
    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(buf)
    out_path = os.path.join(MOD_DIR, out_glb_name)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
        f.write(json_bytes)
        f.write(struct.pack("<II", len(buf), 0x004E4942))
        f.write(buf)
    print(f"Packed {out_path} ({os.path.getsize(out_path)} bytes, {len(gltf.get('images',[]))} textures)")

pack_polyhaven_glb("planter_box_01", "planter_box.glb", 512)
pack_polyhaven_glb("potted_plant_01", "potted_plant.glb", 512)
pack_polyhaven_glb("outdoor_table_chair_set_01", "cafe_set.glb", 512)
