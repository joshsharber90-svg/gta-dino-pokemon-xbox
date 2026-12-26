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
            "version": "3.1.0",
            "sha256": hashlib.sha256(data).hexdigest(),
            "size": len(data),
            "bytes": len(data),
        })

files.sort(key=lambda x: x["path"])
manifest = {
    "schemaVersion": 1,
    "contentVersion": "3.1.0",
    "minEngineVersion": "3.1.0.0",
    "baseUrl": "https://raw.githubusercontent.com/joshsharber90-svg/gta-dino-pokemon-xbox/main/assets/",
    "notes": "v3.1.0 Combined OKC & driving overhaul: real OpenStreetMap OKC buildings and WD lot, all-15 dino saddle placement, animated car door entry, rolling/steering wheels, grip-first steering, live MPH/gear/RPM HUD, speed-proportional camera, car and dinosaur audio, denser traffic and pedestrians.",
    "files": files,
}
with open("content-manifest.json", "w", encoding="utf-8") as f:
    json.dump(manifest, f, indent=2)
    f.write("\n")
print(f"Wrote content-manifest.json: {len(files)} files, {sum(x['size'] for x in files):,} bytes")
