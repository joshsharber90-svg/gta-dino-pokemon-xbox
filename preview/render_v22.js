
const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('/usr/local/lib/pnpm/5/.pnpm/playwright-core@1.59.1/node_modules/playwright-core');

const rootDir = '/workspace/gta-dino-pokemon-xbox';
const mime = { '.html': 'text/html', '.glb': 'model/gltf-binary', '.jpg': 'image/jpeg', '.png': 'image/png', '.js': 'application/javascript' };

const server = http.createServer((req, res) => {
  const clean = req.url.split('?')[0];
  let filePath = path.join(rootDir, clean === '/' ? 'preview/viewer.html' : clean);
  if (!fs.existsSync(filePath)) {
    const alt = path.join(rootDir, 'assets/models', path.basename(clean));
    if (fs.existsSync(alt)) filePath = alt;
  }
  if (!fs.existsSync(filePath)) { res.writeHead(404); res.end('not found'); return; }
  const ext = path.extname(filePath);
  res.writeHead(200, { 'Content-Type': mime[ext] || 'application/octet-stream' });
  fs.createReadStream(filePath).pipe(res);
});

(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const port = server.address().port;
  const browser = await chromium.launch({
    executablePath: '/usr/bin/google-chrome',
    args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist']
  });
  const page = await browser.newPage({ viewport: { width: 1280, height: 720 } });
  page.on('console', m => { if (m.type() === 'error') console.error('BROWSER:', m.text()); });

  for (const [outName, list] of [
    ['preview_seamless_dinos_1.png', 'brachiosaurus.glb,trex.glb,triceratops.glb,velociraptor.glb'],
    ['preview_seamless_dinos_2.png', 'stegosaurus.glb,pteranodon.glb']
  ]) {
    await page.goto(`http://127.0.0.1:${port}/?models=${list}`, { waitUntil: 'networkidle', timeout: 60000 });
    await page.waitForFunction(() => window.__RENDER_DONE === true, { timeout: 60000 });
    await page.screenshot({ path: path.join(rootDir, 'preview', outName) });
    console.log('Saved', outName);
  }

  await page.goto(`http://127.0.0.1:${port}/preview/city_verify.html`, { waitUntil: 'networkidle', timeout: 60000 });
  await page.waitForFunction(() => window.__CITY_DONE === true, { timeout: 60000 });
  await page.screenshot({ path: path.join(rootDir, 'preview', 'preview_city_v22.png') });
  console.log('Saved preview_city_v22.png');

  await browser.close();
  server.close();
})();
