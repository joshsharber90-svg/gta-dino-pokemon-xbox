#!/usr/bin/env python3
import hashlib, json, os

assets_dir = "assets"
files = []
for root, dirs, fnames in os.walk(assets_dir):
    dirs.sort()
    fnames.sort()
    rel_dir = os.path.relpath(root, assets_dir)
    if rel_dir == "icons" or rel_dir.startswith("icons" + os.sep):
        continue
    for fn in fnames:
        full = os.path.join(root, fn)
        rel = os.path.relpath(full, assets_dir).replace(os.sep, "/")
        if rel.startswith("icons/"):
            continue
        data = open(full, "rb").read()
        files.append({
            "path": rel,
            "version": "3.0.0",
            "sha256": hashlib.sha256(data).hexdigest(),
            "size": len(data),
            "bytes": len(data),
        })

files.sort(key=lambda x: x["path"])
manifest = {
    "schemaVersion": 1,
    "contentVersion": "3.0.0",
    "minEngineVersion": "3.0.0.0",
    "baseUrl": "https://raw.githubusercontent.com/joshsharber90-svg/gta-dino-pokemon-xbox/main/assets/",
    "notes": "v3.0.0 Full-Game Photorealism Overhaul + Game Reviewer audit fixes (PBR human/cars/nest, real satellite ground, 64/64 off-road egg spots, schema 300 save, dino debris hazards).",
    "files": files,
}
with open("content-manifest.json", "w", encoding="utf-8") as f:
    json.dump(manifest, f, indent=2)
    f.write("\n")
print(f"Wrote content-manifest.json: {len(files)} files, {sum(x['size'] for x in files):,} bytes")
