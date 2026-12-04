#!/usr/bin/env node
// Browser round-trip for the startup save backup/restore controls.
// Usage: NODE_PATH=<playwright node_modules> node tools/web/test_save_backup.js <output-dir> [port]
'use strict';

const { spawn } = require('node:child_process');
const { createRequire } = require('node:module');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { gzipSync, gunzipSync } = require('node:zlib');

function playwright() {
  try { return require('playwright'); } catch (_) {
    return createRequire(path.join(process.cwd(), 'noop.js'))('playwright');
  }
}

async function run() {
  const output = path.resolve(process.argv[2] ||
    'out/build/wasm-vcpkg/outputs/KotonohaWebSelfTest');
  const port = Number(process.argv[3] || 8775);
  const base = `http://127.0.0.1:${port}`;
  const server = spawn('python3', [
    path.join(__dirname, 'serve_web.py'), '--port', String(port), '--root', output
  ], { stdio: ['ignore', 'ignore', 'pipe'] });
  let browser;
  try {
    for (let i = 0; i < 100; ++i) {
      try {
        if ((await fetch(base + '/index.html')).ok) break;
      } catch (_) {}
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    browser = await playwright().chromium.launch({ headless: true });
    const source = await browser.newPage();
    await source.goto(base + '/index.html', { waitUntil: 'domcontentloaded' });
    await source.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
    assert(await source.locator('#export-progress').isDisabled());
    const exportBox = await source.locator('#export-progress').boundingBox();
    const importBox = await source.locator('#import-progress').boundingBox();
    const catalog = await source.locator('#catalog-option').boundingBox();
    assert(exportBox.x < 16 && exportBox.y < 16 &&
      importBox.y === exportBox.y && importBox.x >= exportBox.x + exportBox.width);
    assert(catalog.x < 16 && catalog.y + catalog.height >= source.viewportSize().height - 16);
    await source.evaluate(async () => {
      Module.FS.writeFile('/save/kotonoha-backup-probe.txt', new Uint8Array([7, 8, 9]));
      await window.KotonohaSyncSave();
    });
    assert(await source.locator('#export-progress').isEnabled(),
      'export button enables once /save contains persisted data');
    const [download] = await Promise.all([
      source.waitForEvent('download'),
      source.locator('#export-progress').click()
    ]);
    assert(download.suggestedFilename().endsWith('-saves.json.gz'),
      'backup must download as a compressed file');
    const backupJSON = gunzipSync(readFileSync(await download.path()));

    const clean = await browser.newContext();
    try {
      const restore = await clean.newPage();
      await restore.goto(base + '/index.html', { waitUntil: 'domcontentloaded' });
      await restore.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
      await restore.locator('#progress-file').setInputFiles({
        name: 'broken.json', mimeType: 'application/json',
        buffer: Buffer.from('{not-json')
      });
      await restore.waitForFunction(() =>
        document.querySelector('#progress-result').textContent ===
          window.KotonohaText('invalidBackup'));
      const damaged = JSON.parse(backupJSON);
      damaged.files[0].sha256 = '0'.repeat(64);
      await restore.locator('#progress-file').setInputFiles({
        name: 'tampered.json.gz', mimeType: 'application/gzip',
        buffer: gzipSync(JSON.stringify(damaged))
      });
      await restore.waitForFunction(() =>
        document.querySelector('#progress-result').textContent ===
          window.KotonohaText('invalidBackup'));
      assert.deepEqual(await restore.evaluate(() =>
        Module.FS.readdir('/save').filter(name => name !== '.' && name !== '..')),
      [], 'corrupt backup must not write partial save files');
      await restore.locator('#progress-file').setInputFiles(await download.path());
      await restore.waitForFunction(() =>
        document.querySelector('#progress-result').textContent ===
          window.KotonohaText('restoredBackup'));
      await restore.reload({ waitUntil: 'domcontentloaded' });
      await restore.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
      const bytes = await restore.evaluate(() => Array.from(
        Module.FS_readFile('/save/kotonoha-backup-probe.txt')));
      assert.deepEqual(bytes, [7, 8, 9],
        'restored save must survive a fresh browser profile and reload');
    } finally {
      await clean.close();
    }
    console.log('save backup/restore browser round-trip passed');
  } finally {
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
