const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('/usr/local/lib/pnpm/5/.pnpm/playwright-core@1.59.1/node_modules/playwright-core');
const rootDir = '/workspace/gta-dino-pokemon-xbox';
const mime = { '.html':'text/html', '.glb':'model/gltf-binary', '.jpg':'image/jpeg', '.json':'application/json', '.js':'application/javascript' };
const server = http.createServer((req, res) => {
  const clean = req.url.split('?')[0];
  const fp = path.join(rootDir, clean === '/' ? 'preview/v23_verify.html' : clean);
  if (!fs.existsSync(fp)) { res.writeHead(404); res.end('404'); return; }
  res.writeHead(200, { 'Content-Type': mime[path.extname(fp)] || 'application/octet-stream' });
  fs.createReadStream(fp).pipe(res);
});
(async () => {
  await new Promise(r => server.listen(0, '127.0.0.1', r));
  const port = server.address().port;
  const browser = await chromium.launch({
    executablePath: '/usr/bin/google-chrome',
    args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-webgl', '--ignore-gpu-blocklist']
  });
  const page = await browser.newPage({ viewport: { width: 1280, height: 720 } });
  for (const [mode, out] of [['dinos','preview_dinos_v23.png'], ['riding','preview_riding_v23.png'], ['okc','preview_okc_v23.png']]) {
    await page.goto(`http://127.0.0.1:${port}/preview/v23_verify.html?mode=${mode}`, { waitUntil: 'networkidle', timeout: 60000 });
    await page.waitForFunction(() => window.__V23_DONE === true, { timeout: 60000 });
    await page.screenshot({ path: path.join(rootDir, 'preview', out) });
    console.log('Saved preview/' + out);
  }
  await browser.close();
  server.close();
})();