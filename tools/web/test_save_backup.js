#!/usr/bin/env node
// Browser round-trip for the settings-menu save backup/restore controls.
// Usage: NODE_PATH=<playwright node_modules> node tools/web/test_save_backup.js <output-dir> [port]
'use strict';

const { spawn } = require('node:child_process');
const { createRequire } = require('node:module');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { gzipSync, gunzipSync } = require('node:zlib');
const backup = require('../../lib/web/KotonohaWebBackup.js');

async function checkBrowserRestartPersistence(playwright, base, output) {
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), 'kotonoha-web-profile-'));
  const assetName = 'browser-restart-probe.txt';
  const assetBody = 'persistent asset bytes';
  const assetPath = path.join(output, 'game-assets', assetName);
  const manifest = JSON.stringify({
    entries: [{path: assetName, size: Buffer.byteLength(assetBody)}]
  });
  fs.writeFileSync(assetPath, assetBody);
  let context;
  try {
    const first = async () => {
      context = await playwright.chromium.launchPersistentContext(profile, {
        headless: true,
        serviceWorkers: 'block'
      });
      const page = await context.newPage();
      await page.goto(base + '/index.html', {waitUntil: 'domcontentloaded'});
      await page.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
      const stored = await page.evaluate(async ({base, manifest, assetName,
        assetBody}) => {
        const cache = window.KotonohaAssetCache;
        const assetBase = base + '/game-assets/';
        const bytes = new TextEncoder().encode(assetBody);
        const job = {path: assetName, url: assetBase + assetName,
          fileSize: bytes.length, start: 0, length: bytes.length};
        cache.configure(assetBase, manifest);
        await cache.storeManifest(assetBase, manifest);
        await cache.fetchJob(job);
        Module.FS.writeFile('/save/browser-restart-save.txt',
          new Uint8Array([31, 41, 59]));
        const syncError = await window.KotonohaSyncSave();
        await cache.whenWritesSettled();
        return {syncError: syncError ? String(syncError) : null};
      }, {base, manifest, assetName, assetBody});
      assert.equal(stored.syncError, null,
        'save must sync before browser process shutdown');
      await context.close();
      context = null;
    };
    await first();

    context = await playwright.chromium.launchPersistentContext(profile, {
      headless: true,
      serviceWorkers: 'block'
    });
    const page = await context.newPage();
    await page.goto(base + '/index.html', {waitUntil: 'domcontentloaded'});
    await page.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
    const reopened = await page.evaluate(async ({base, manifest, assetName}) => {
      const cache = window.KotonohaAssetCache;
      cache.configure(base + '/game-assets/', manifest);
      await cache.whenWritesSettled();
      return {
        asset: Array.from(await cache.readRange(assetName, 0, 22) || []),
        save: Array.from(Module.FS_readFile('/save/browser-restart-save.txt'))
      };
    }, {base, manifest, assetName});
    assert.deepEqual(reopened, {
      asset: Array.from(new TextEncoder().encode(assetBody)),
      save: [31, 41, 59]
    }, 'IndexedDB asset and IDBFS save must survive browser process restart');
    console.log('BROWSER_RESTART_PERSISTENCE passed: IndexedDB asset and IDBFS save ' +
      'survived closing and reopening Chromium with the same profile');
  } finally {
    if (context) await context.close();
    fs.rmSync(assetPath, {force: true});
    fs.rmSync(profile, {recursive: true, force: true});
  }
}

function playwright() {
  try { return require('playwright'); } catch (_) {
    return createRequire(path.join(process.cwd(), 'noop.js'))('playwright');
  }
}

async function checkAssetCacheClear(page, base) {
  const assetBase = base + '/game-assets/';
  const names = Array.from({length: 5}, (_, i) => `clear-probe-${i}.txt`);
  const manifest = JSON.stringify({entries: names.map(path => ({path, size: 1}))});
  const rangeJob = {path: names[0], url: assetBase + names[0],
    fileSize: 1, start: 0, length: 1};
  const routePath = '**/game-assets/clear-probe-*.txt';
  const started = new Set();
  let release;
  const waitingForClear = new Promise(resolve => { release = resolve; });
  let hold = false;
  await page.route(routePath, async route => {
    if (hold) {
      started.add(route.request().url());
      await waitingForClear;
    }
    await route.fulfill({
      status: 206, headers: {'Content-Range': 'bytes 0-0/1'}, body: 'K'
    });
  });
  try {
    const populated = await page.evaluate(async ({assetBase, manifest, names, rangeJob}) => {
      const cache = window.KotonohaAssetCache;
      cache.configure(assetBase, manifest);
      await cache.storeManifest(assetBase, manifest);
      for (const path of names.slice(0, 3))
        await cache.fetchJob({...rangeJob, path, url: assetBase + path});
      await cache.whenWritesSettled();
      return (await cache.getCacheStats()).usageBytes;
    }, {assetBase, manifest, names, rangeJob});
    assert.equal(populated, 3, 'ranges were committed to IndexedDB');

    hold = true;
    await page.evaluate(() => {
      // Park every catalog worker after its cache hit, then release just one.
      // One aborted GET alone must stop the entire queue.
      window.testIdleCallbacks = [];
      window.testOriginalIdleCallback = window.requestIdleCallback;
      window.requestIdleCallback = callback => window.testIdleCallbacks.push(callback);
      window.testCatalogDownload = window.KotonohaAssetCache.warmAll();
    });
    await page.waitForFunction(() => window.testIdleCallbacks.length === 3);
    await Promise.all([
      page.waitForRequest(assetBase + names[3]),
      page.evaluate(() => window.testIdleCallbacks.shift()())
    ]);
    await page.evaluate(() => window.KotonohaClearAssetCache());
    release();
    await page.evaluate(() => {
      window.requestIdleCallback = window.testOriginalIdleCallback;
      window.testIdleCallbacks.splice(0).forEach(callback => callback());
      return window.testCatalogDownload;
    });
    assert.deepEqual([...started], [assetBase + names[3]],
      'clear must stop the other catalog workers from starting new transfers');
    hold = false;
    const cleared = await page.evaluate(async ({path, url}) => {
      const cache = window.KotonohaAssetCache;
      await cache.whenWritesSettled();
      const stats = await cache.getCacheStats();
      return [stats.usageBytes, stats.recentBytes, await cache.readRange(path, 0, 1),
        await cache.cachedManifest(new URL('.', url).href)];
    }, rangeJob);
    assert.deepEqual(cleared, [0, 0, null, null],
      'pre-clear transfers must leave ranges and cached metadata empty');
    const repopulated = await page.evaluate(async job => {
      const cache = window.KotonohaAssetCache;
      const response = await cache.fetchJob(job);
      await cache.whenWritesSettled();
      const stats = await cache.getCacheStats();
      return [Array.from(response.bytes), stats.demandBytes, stats.usageBytes];
    }, rangeJob);
    assert.deepEqual(repopulated, [[75], 1, 1], 'demand must refill the cache via HTTP');
  } finally {
    release();
    await page.unroute(routePath);
  }
  await page.reload({waitUntil: 'domcontentloaded'});
  await page.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
  const persisted = await page.evaluate(async ({assetBase, manifest, rangeJob}) => {
    const cache = window.KotonohaAssetCache;
    cache.configure(assetBase, manifest);
    return {
      range: Array.from(await cache.readRange(rangeJob.path, 0, 1) || []),
      save: Array.from(Module.FS_readFile('/save/kotonoha-backup-probe.txt'))
    };
  }, {assetBase, manifest, rangeJob});
  assert.deepEqual(persisted, {range: [75], save: [7, 8, 9]},
    'the refetched range and the original save must survive reload');
  console.log('ASSET_CACHE_CLEAR passed: canceled catalog, refetched range, preserved /save');
}

async function run() {
  const output = path.resolve(process.argv[2] ||
    'out/build/wasm-vcpkg/outputs/KotonohaWebSelfTest');
  const title = readFileSync(path.join(output, 'index.html'), 'utf8')
    .match(/<title>(.*?) - Kotonoha Engine<\/title>/)?.[1];
  assert(title, 'generated web page must declare its game title');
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
    await source.locator('#open-web-settings').click();
    assert(await source.locator('#export-progress').isDisabled());
    const exportBox = await source.locator('#export-progress').boundingBox();
    const importBox = await source.locator('#import-progress').boundingBox();
    assert(exportBox && importBox &&
      exportBox.x >= 0 && exportBox.y >= 0 &&
      importBox.y === exportBox.y &&
      importBox.x >= exportBox.x + exportBox.width,
    JSON.stringify(await source.evaluate(() => ({
      dialogOpen: document.getElementById('web-settings-menu').open,
      dialogDisplay: getComputedStyle(
        document.getElementById('web-settings-menu')).display,
      sectionHidden: document.getElementById('save-export-tools').hidden,
      sectionDisplay: getComputedStyle(
        document.getElementById('save-export-tools')).display,
      buttons: ['export-progress', 'import-progress'].map(id => {
        const element = document.getElementById(id);
        return {id, rect: element.getBoundingClientRect().toJSON(),
          display: getComputedStyle(element).display,
          visibility: getComputedStyle(element).visibility,
          disabled: element.disabled};
      }),
      runtimeStarted: window.KotonohaRuntimeStarted
    }))));
    await source.evaluate(async () => {
      Module.FS.writeFile('/save/kotonoha-backup-probe.txt', new Uint8Array([7, 8, 9]));
      await window.KotonohaSyncSave();
    });
    await checkAssetCacheClear(source, base);
    await source.locator('#open-web-settings').click();
    assert(await source.locator('#export-progress').isEnabled(),
      'export button enables once /save contains persisted data');
    const [download] = await Promise.all([
      source.waitForEvent('download'),
      source.locator('#export-progress').click()
    ]);
    assert(download.suggestedFilename().endsWith('-saves.tar.gz'),
      'backup must download as a compressed tar archive');
    const backupTar = new Uint8Array(gunzipSync(readFileSync(await download.path())));
    const archiveEntries = backup.parseTar(
      backupTar, title, 64 * 1024 * 1024);
    assert.deepEqual(archiveEntries.map(entry => entry.path),
      ['kotonoha-backup-probe.txt']);
    assert.deepEqual([...archiveEntries[0].bytes], [7, 8, 9]);

    const clean = await browser.newContext();
    try {
      const restore = await clean.newPage();
      await restore.goto(base + '/index.html', { waitUntil: 'domcontentloaded' });
      await restore.waitForFunction(() => window.Module?.KotonohaSaveReady === true);
      await restore.locator('#open-web-settings').click();
      await restore.locator('#progress-file').setInputFiles({
        name: 'broken.tar.gz', mimeType: 'application/gzip',
        buffer: gzipSync(Buffer.from('not a tar archive'))
      });
      await restore.waitForFunction(() =>
        document.querySelector('#progress-result').textContent ===
          window.KotonohaText('invalidBackup'));
      const damagedTar = backupTar.slice();
      damagedTar[0] ^= 1;
      await restore.locator('#progress-file').setInputFiles({
        name: 'tampered.tar.gz', mimeType: 'application/gzip',
        buffer: gzipSync(damagedTar)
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
    await checkBrowserRestartPersistence(playwright(), base, output);
    console.log('save backup/restore browser round-trip passed');
  } finally {
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
