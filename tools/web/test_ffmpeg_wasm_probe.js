#!/usr/bin/env node
// Run the standalone FFmpeg/AVIO fixture in a real browser, without the engine.
const {spawn} = require('node:child_process');
const path = require('node:path');
const {chromium} = require('playwright');

const root = path.resolve(process.argv[2]);
const port = Number(process.argv[3] || 8832);
const mode = process.argv[4] || 'avio';
if (!['avio', 'memory'].includes(mode))
  throw new Error('Probe mode must be avio or memory');
const url = `http://127.0.0.1:${port}/index.html`;

(async () => {
  const server = spawn('python3', [
    path.join(__dirname, 'serve_web.py'), '--root', root,
    '--port', String(port)
  ], {stdio: 'ignore'});
  let browser;
  try {
    browser = await chromium.launch({headless: true});
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', error => errors.push(error));
    await page.route(url, route => route.fulfill({
      contentType: 'text/html',
      body: `<script>var Module = {arguments: [${JSON.stringify(mode)}]};</script>` +
        '<script src="/ffmpeg-wasm-async-probe.js"></script>'
    }));
    const finished = page.waitForEvent('console', {
      predicate: message => message.text().includes('FFMPEG_PROBE_INFO'),
      timeout: 30000
    });
    await page.goto(url);
    const result = await finished;
    if (errors.length || !result.text().includes('INFO 0 streams=1'))
      throw new Error(errors[0]?.stack || result.text());
    console.log('FFMPEG_BROWSER_PROBE_PASS', result.text());
  } finally {
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
})().catch(error => {
  console.error('FFMPEG_BROWSER_PROBE_FAILED', error);
  process.exitCode = 1;
});
