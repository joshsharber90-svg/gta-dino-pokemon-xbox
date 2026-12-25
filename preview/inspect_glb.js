
const fs = require('fs');
const path = require('path');

const dir = '/workspace/gta-dino-pokemon-xbox/assets/models';
for (const file of fs.readdirSync(dir).sort()) {
  if (!file.endsWith('.glb')) continue;
  const buf = fs.readFileSync(path.join(dir, file));
  const magic = buf.toString('ascii', 0, 4);
  if (magic !== 'glTF') { console.log(file, 'NOT GLB'); continue; }
  const jsonLen = buf.readUInt32LE(12);
  const json = JSON.parse(buf.toString('utf8', 20, 20 + jsonLen));
  let verts = 0, tris = 0;
  for (const m of (json.meshes || [])) {
    for (const p of (m.primitives || [])) {
      if (p.attributes && p.attributes.POSITION !== undefined) {
        verts += json.accessors[p.attributes.POSITION].count;
      }
      if (p.indices !== undefined) {
        tris += Math.floor(json.accessors[p.indices].count / 3);
      } else if (p.attributes && p.attributes.POSITION !== undefined) {
        tris += Math.floor(json.accessors[p.attributes.POSITION].count / 3);
      }
    }
  }
  const anims = (json.animations || []).map(a => a.name || 'unnamed');
  const skins = (json.skins || []).map(s => (s.joints || []).length);
  const imgs = (json.images || []).map(i => i.mimeType || i.uri || 'unknown');
  const exts = json.extensionsRequired || [];
  console.log(JSON.stringify({
    file,
    sizeKB: Math.round(buf.length / 1024),
    verts,
    tris,
    meshes: (json.meshes || []).length,
    materials: (json.materials || []).length,
    images: imgs.length,
    imageTypes: [...new Set(imgs)],
    skins: skins,
    animations: anims,
    extensionsRequired: exts
  }));
}
