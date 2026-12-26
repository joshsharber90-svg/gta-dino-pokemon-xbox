
const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('/usr/local/lib/pnpm/5/.pnpm/playwright-core@1.59.1/node_modules/playwright-core');

const rootDir = '/workspace/gta-dino-pokemon-xbox';
const mime = { '.html': 'text/html', '.glb': 'model/gltf-binary', '.png': 'image/png', '.js': 'application/javascript' };
const server = http.createServer((req, res) => {
  const clean = req.url.split('?')[0];
  let filePath = path.join(rootDir, clean === '/' ? 'preview/viewer.html' : clean);
  if (!fs.existsSync(filePath)) {
    const alt = path.join(rootDir, 'assets/models', path.basename(clean));
    if (fs.existsSync(alt)) filePath = alt;
  }
  if (!fs.existsSync(filePath)) { res.writeHead(404); res.end('404'); return; }
  res.writeHead(200, { 'Content-Type': mime[path.extname(filePath)] || 'application/octet-stream' });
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
  await page.goto(`http://127.0.0.1:${port}/preview/human_verify.html`, { waitUntil: 'networkidle', timeout: 60000 });
  await page.waitForFunction(() => window.__HUMAN_DONE === true, { timeout: 60000 });
  await page.screenshot({ path: path.join(rootDir, 'preview', 'preview_human_v22.png') });
  console.log('Saved preview_human_v22.png');
  await browser.close();
  server.close();
})();
