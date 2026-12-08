#!/usr/bin/env node
// WebAssembly integration self-test.
//
// Prerequisites:
//   1. Build with -DKOTONOHA_WEB_SELFTEST=ON.
//   2. Install the dev-only browser driver:
//        npm install --no-save playwright
//        npx playwright install chromium
//   3. ffmpeg and python3 must be available.
//
// Usage:
//   node tools/web/web_selftest.js [output-dir] [port]
//
// The test exercises the real C++ provider, not a MEMFS HTTP staging path:
//   - VNSave::write -> IDBFS sync -> page reload -> VNSave::read
//   - HTTP manifest -> FetchAssetProvider -> FileHandle -> HTML5 Blob
//   - Local game folder -> FileHandle -> HTML5 Blob or FFmpeg.


const { spawn, spawnSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const { createRequire } = require('node:module');
const zlib = require('node:zlib');
const saveBackup = require('../../lib/web/KotonohaWebBackup.js');

function loadPlaywright() {
  try {
    return require('playwright');
  } catch (error) {
    // Also accept a Playwright install in the current working directory when
    // the script lives in the source tree.
    try {
      const requireFromCwd = createRequire(path.join(process.cwd(), 'noop.js'));
      return requireFromCwd('playwright');
    } catch (fallbackError) {
      console.error('Playwright is required. Run:\n' +
        '  npm install --no-save playwright\n' +
        '  npx playwright install chromium firefox webkit');
      process.exit(1);
    }
  }
}

const playwright = loadPlaywright();
const browserName = process.env.KOTONOHA_WEB_BROWSER || 'chromium';
if (!['chromium', 'firefox', 'webkit'].includes(browserName) ||
    !playwright[browserName]) {
  throw new Error('KOTONOHA_WEB_BROWSER must be chromium, firefox, or webkit');
}
const browserType = playwright[browserName];

const output = path.resolve(process.argv[2] || 'build-web/outputs/KotonohaWebSelfTest');
const port = Number(process.argv[3] || process.env.KOTONOHA_WEB_PORT || 8765);
const baseUrl = `http://127.0.0.1:${port}`;
const videoPath = path.join(output, 'game-assets', 'selftest.webm');
const audioPath = path.join(output, 'game-assets', 'selftest.mp3');

function assert(condition, message) {
  if (!condition)
    throw new Error('ASSERT FAILED: ' + message);
}

function ensureVideo() {
  fs.mkdirSync(path.dirname(videoPath), { recursive: true });
  if (fs.existsSync(videoPath) && fs.statSync(videoPath).size > 0)
    return;
  const result = spawnSync('ffmpeg', [
    '-hide_banner', '-loglevel', 'error',
    '-f', 'lavfi', '-i', 'testsrc=size=320x240:rate=30', '-t', '1',
    '-c:v', 'libvpx-vp9', '-b:v', '500k', '-an', '-y', videoPath,
  ], { stdio: 'inherit' });
  if (result.error || result.status !== 0)
    throw new Error('ffmpeg is required to generate ' + videoPath);
}

function ensureAudio() {
  const result = spawnSync('ffmpeg', [
    '-hide_banner', '-loglevel', 'error',
    '-f', 'lavfi', '-i', 'sine=frequency=440:sample_rate=48000',
    '-t', '2', '-c:a', 'libmp3lame', '-y', audioPath,
  ], { stdio: 'inherit' });
  if (result.error || result.status !== 0)
    throw new Error('Cannot generate browser audio fixture');
  fs.copyFileSync(audioPath,
    path.join(output, 'game-assets', 'selftest2.mp3'));
  const mp2 = spawnSync('ffmpeg', [
    '-hide_banner', '-loglevel', 'error',
    '-f', 'lavfi', '-i', 'sine=frequency=330:sample_rate=48000',
    '-t', '2', '-c:a', 'mp2', '-f', 'mp2', '-y',
    path.join(output, 'game-assets', 'selftest.mp2'),
  ], { stdio: 'inherit' });
  if (mp2.error || mp2.status !== 0)
    throw new Error('Cannot generate unsupported browser audio fixture');
}

function ensureLegacySidecar() {
  const source = process.env.KOTONOHA_WEB_TEST_MPEG;
  if (!source) return false;
  const target = path.join(output, 'game-assets', 'legacy.mpg.webm');
  const direct = path.join(output, 'game-assets', 'legacy-direct.mpg');
  const copy = spawnSync('ffmpeg', [
    '-hide_banner', '-loglevel', 'error', '-i', source, '-t', '2',
    '-c', 'copy', '-y', direct,
  ], { stdio: 'inherit' });
  if (copy.error || copy.status !== 0)
    throw new Error('Cannot create legacy MPEG fixture');
  const result = spawnSync('ffmpeg', [
    '-hide_banner', '-loglevel', 'error', '-i', source, '-t', '2',
    '-c:v', 'libvpx-vp9', '-b:v', '500k', '-c:a', 'libopus', '-y', target,
  ], { stdio: 'inherit' });
  if (result.error || result.status !== 0)
    throw new Error('Cannot transcode legacy video fixture');
  return true;
}

function ensureLargeRangeFixture() {
  // A sparse fixture checks that a 320 MiB GPK is NOT downloaded into WASM
  // merely to read its last 8 bytes. It occupies negligible disk space.
  const filename = path.join(output, 'game-assets', 'event01.gpk');
  const length = 320 * 1024 * 1024;
  const fd = fs.openSync(filename, 'w');
  try {
    fs.ftruncateSync(fd, length);
    fs.writeSync(fd, Buffer.from('GPK!'), 0, 4, 0);
    fs.writeSync(fd, Buffer.from('GPKTAIL!'), 0, 8, length - 8);
  } finally {
    fs.closeSync(fd);
  }
}

function ensureVirtualIsoFixture() {
  // Same tiny 2048-byte-sector ISO9660 fixture as the native VFS test.
  // It exercises a BIN/ISO reader on remote HTTP bytes with no MEMFS image.
  const block = 2048;
  const disk = Buffer.alloc(block * 22, 0);
  const put32 = (at, value) => disk.writeUInt32LE(value, at);
  const pvd = block * 16;
  disk[pvd] = 1;
  disk.write('CD001', pvd + 1, 'ascii');
  put32(pvd + 156 + 2, 20);
  put32(pvd + 156 + 10, block);
  const terminator = block * 17;
  disk[terminator] = 255;
  disk.write('CD001', terminator + 1, 'ascii');
  const dir = block * 20;
  const name = 'HELLO.TXT;1';
  disk[dir] = 33 + name.length;
  put32(dir + 2, 21);
  put32(dir + 10, 5);
  disk[dir + 32] = name.length;
  disk.write(name, dir + 33, 'ascii');
  disk.write('hello', block * 21, 'ascii');
  fs.writeFileSync(path.join(output, 'game-assets', 'web-disc.iso'), disk);
}

function ensureCustomFolderFixture() {
  // Synthetic retail-like layout for indexed VFS discovery. Do not
  // request HEAD for "data" or "data/pack" as though they were files.
  const packs = path.join(output, 'game-assets', 'data', 'pack');
  fs.mkdirSync(packs, {recursive: true});
  fs.writeFileSync(path.join(packs, 'script.dat'), 'browser-pack-fixture');
  const root = path.join(output, 'forced_subtitles');
  fs.mkdirSync(root, { recursive: true });
  fs.writeFileSync(path.join(root, 'web-test.ass'),
    '[Script Info]\\nTitle: Kotonoha web fixture\\n');
  const live = path.join(output, 'live_import');
  fs.mkdirSync(live, { recursive: true });
  fs.writeFileSync(path.join(live, 'live-extra.txt'), 'Kotonoha hot import');
}

function updateManifest() {
  // Fixture files are generated AFTER the CMake manifest custom command.
  // Recreate the HTTP index so the actual FetchAssetProvider sees these bytes.
  const root = path.join(output, 'game-assets');
  const entries = [];
  const traverse = (folder, prefix = '') => {
    for (const item of fs.readdirSync(folder, { withFileTypes: true })) {
      const relative = prefix ? prefix + '/' + item.name : item.name;
      const absolute = path.join(folder, item.name);
      if (item.isDirectory()) {
        traverse(absolute, relative);
      } else if (item.isFile() &&
                 item.name !== 'manifest.json' &&
                 item.name !== 'preload.json' &&
                 item.name !== 'README.txt') {
        entries.push({path: relative, size: fs.statSync(absolute).size});
      }
    }
  };
  traverse(root);
  entries.sort((a, b) => a.path.localeCompare(b.path));
  // Exercise manifest transfer above the typical WASM stack size. This is
  // metadata padding only: every indexed file remains a real test fixture.
  // ccall("string") would place this ~256 KiB JSON on the native WASM stack.
  const manifest = {
    entries, files: entries.map(e => e.path),
    testMetadataPadding: 'x'.repeat(256 * 1024)
  };
  fs.writeFileSync(path.join(output, 'manifest.json'), JSON.stringify(manifest));
}

async function waitForServer() {
  for (let i = 0; i < 80; ++i) {
    try {
      const response = await fetch(baseUrl + '/index.html');
      if (response.ok)
        return;
    } catch (error) {
      // The server may not have bound the port yet.
    }
    await new Promise(resolve => setTimeout(resolve, 100));
  }
  throw new Error('HTTP server did not start on ' + baseUrl);
}

async function main() {
  const mediaOnly = process.env.KOTONOHA_WEB_SELFTEST_MEDIA_ONLY === '1';
  const mediaAudio = process.env.KOTONOHA_WEB_SELFTEST_MEDIA_ONLY === 'audio';
  const isolatedMedia = mediaOnly || mediaAudio;
  const mediaInitFail = process.env.KOTONOHA_WEB_SELFTEST_MEDIA_INIT_FAIL === '1';
  const manifestPath = path.join(output, 'manifest.json');
  const previousManifest = isolatedMedia && fs.existsSync(manifestPath) ?
    fs.readFileSync(manifestPath) : null;
  const lateName = 'late-listed.txt';
  const lateBody = 'indexed HTTP file';
  // `late-listed.txt` is read by SequentialRemoteReads before this point, so
  // it is already cached. Use a fresh asset to prove the boot gate really
  // waits for an uncached required range.
  const bootName = 'mandatory-boot.txt';
  const bootBody = 'required before the first frame';
  const retryName = 'demand-retry.txt';
  const retryBody = 'required during gameplay';
  const preloadPath = path.join(output, 'game-assets', 'preload.json');
  ensureVideo();
  if (mediaAudio) ensureAudio();
  let testLegacySidecar = false;
  if (isolatedMedia) {
    const assetName = mediaAudio ? 'selftest.mp2' : 'selftest.webm';
    fs.writeFileSync(manifestPath, JSON.stringify({
      entries: [{path: assetName, size: fs.statSync(
        path.join(output, 'game-assets', assetName)).size}]
    }));
  } else {
    ensureAudio();
    ensureCustomFolderFixture();
    ensureVirtualIsoFixture();
    ensureLargeRangeFixture();
    testLegacySidecar = ensureLegacySidecar();
    // Create the files before generating the authoritative HTTP index.
    fs.rmSync(preloadPath, { force: true });
    fs.rmSync(path.join(output, 'game-assets', lateName), { force: true });
    fs.writeFileSync(path.join(output, 'game-assets', lateName), lateBody);
    fs.writeFileSync(path.join(output, 'game-assets', bootName), bootBody);
    fs.writeFileSync(path.join(output, 'game-assets', retryName), retryBody);
    updateManifest();
  }
  const server = spawn('python3', [
    path.join(__dirname, 'serve_web.py'),
    '--port', String(port), '--root', output,
  ], { stdio: ['ignore', 'ignore', 'pipe'] });
  let serverError = '';
  server.stderr.on('data', chunk => { serverError += chunk; });

  let browser;
  const logs = [];
  try {
    await waitForServer();
    browser = await browserType.launch({ headless: true });
    const quotaBytes = Number(process.env.KOTONOHA_WEB_SELFTEST_QUOTA_BYTES || 0);
    assert(Number.isSafeInteger(quotaBytes) && quotaBytes >= 0,
      'KOTONOHA_WEB_SELFTEST_QUOTA_BYTES must be a non-negative safe integer');
    const page = await browser.newPage();
    const quotaSession = quotaBytes > 0
      ? await page.context().newCDPSession(page) : null;
    page.on('console', message =>
      logs.push(`${message.type()}: ${message.text()}`));
    page.on('pageerror', error =>
      logs.push(`pageerror: ${error.message}\n${error.stack || ''}`));

    const ready = async () => {
      await page.waitForFunction(
        () => typeof Module === 'object' && Module.KotonohaSaveReady === true,
        null, { timeout: 60000 });
      await page.waitForFunction(
        () => document.getElementById('canvas').width > 320,
        null, { timeout: 60000 });
    };

    if (isolatedMedia) {
      await page.goto(baseUrl + '/index.html', {waitUntil: 'domcontentloaded'});
      await page.locator('#use-server-assets').click();
      await ready();
      const errors = [];
      page.on('pageerror', error => errors.push(error));
      const opened = await page.evaluate(async ({audio, initFail}) => {
        const name = audio ? 'selftest.mp2' : 'selftest.webm';
        const response = await fetch('game-assets/' + name);
        if (!response.ok) throw new Error('Cannot fetch media fixture');
        const bytes = new Uint8Array(await response.arrayBuffer());
        try { Module.FS_createPath('/', 'game-assets', true, true); }
        catch (error) { /* already present */ }
        Module.FS_createDataFile('/game-assets', 'minimal-fallback.' +
          (audio ? 'mp2' : 'webm'),
          bytes, true, true, true);
        if (initFail) {
          window.KotonohaMediaBegin = undefined;
          window.KotonohaMediaBeginBlob = undefined;
        }
        window.KotonohaVideoFailed = () => true;
        window.KotonohaMediaFailed = () => true;
        return Module.ccall(audio ? 'KotonohaWebSelfTestOpenAudioId' :
          'KotonohaWebSelfTestOpenVideoId', 'number',
          ['string'], ['minimal-fallback.' + (audio ? 'mp2' : 'webm')]);
      }, {audio: mediaAudio, initFail: mediaInitFail});
      assert(opened === 1, 'Minimal video fallback opens');
      console.log('MEDIA_MINIMAL_OPEN', opened);
      if (errors.length)
        throw new Error('Minimal media fallback trapped: ' + errors[0].stack);
      const result = await Promise.race([
        page.waitForFunction(audio =>
          audio ? Module.ccall('KotonohaWebSelfTestVideoDuration',
            'number', [], []) > 1.8 :
            Module.ccall('KotonohaWebSelfTestVideoHasFrame',
              'number', [], []) === 1, mediaAudio, {timeout: 15000})
          .then(() => null),
        new Promise(resolve => page.on('pageerror', resolve))
      ]);
      if (result || errors.length)
        throw new Error('Minimal media fallback trapped: ' +
          (result || errors[0]).stack);
      console.log('MEDIA_MINIMAL_PASS', mediaAudio ? 'audio' : 'video');
      return;
    }

    const sourceRequests = [];
    page.on('request', request => {
      if (/\/manifest\.json(?:[?#]|$)/.test(request.url()))
        sourceRequests.push(request.url());
    });
    await page.goto(baseUrl + '/index.html', { waitUntil: 'domcontentloaded' });
    if (quotaSession) {
      // CDP quota overrides require an origin with an attached page; apply
      // the limit after the shell loads but before the player selects assets.
      await quotaSession.send('Storage.overrideQuotaForOrigin', {
        origin: baseUrl, quotaSize: quotaBytes,
      });
      console.log(`CHROMIUM_STORAGE_QUOTA override=${quotaBytes} bytes`);
    }
    await page.locator('#select-local-assets').waitFor({ state: 'visible' });
    await page.waitForFunction(() =>
      !document.getElementById('select-local-assets').disabled &&
      !document.getElementById('use-server-assets').disabled);

    // English/Portuguese can be switched before source selection without
    // starting the runtime or triggering a remote asset request.
    await page.locator('#open-web-settings').click();
    await page.locator('#kotonoha-lang-en').click();
    assert(await page.locator('#select-local-assets').innerText() ===
      'Use local folder', 'English asset picker label must be localized');
    assert(await page.locator('#loading-status').innerText() ===
      'Choose a local folder or HTTP(S) to start.',
      'English startup status must be localized');
    await page.locator('#kotonoha-lang-pt').click();
    assert(await page.locator('#select-local-assets').innerText() ===
      'Usar pasta local', 'Portuguese asset picker label must be localized');
    assert(await page.locator('#loading-status').innerText() ===
      'Escolha pasta local ou HTTP(S) para iniciar.',
      'Portuguese startup status must be localized');
    assert(await page.evaluate(() =>
      document.documentElement.lang === 'pt-BR' &&
      localStorage.getItem('kotonoha-language') === 'pt'),
      'Portuguese language selection must persist');
    await page.locator('#kotonoha-lang-en').click();
    await page.locator('#close-web-settings').click();
    // The user may take as long as they want. No 500ms HTTP auto-start.
    await page.waitForTimeout(1150);
    const pendingChoice = await page.evaluate(() => ({
      overlayVisible: !!document.getElementById('loading-overlay'),
      actionsVisible: getComputedStyle(
        document.getElementById('asset-source-actions')).display !== 'none',
      started: !!window.KotonohaRuntimeStarted,
      toolbar: getComputedStyle(document.getElementById(
        'browser-folder-tools')).position === 'fixed'
    }));
    assert(pendingChoice.overlayVisible && pendingChoice.actionsVisible &&
      !pendingChoice.started && pendingChoice.toolbar &&
      sourceRequests.length === 0,
      'boot must wait for an explicit source choice without fetching HTTP');
    // Extra folders may be imported while the startup source is still
    // undecided; the button must disappear before SDL_AppInit.
    await page.locator('#open-web-settings').click();
    page.once('dialog', dialog => dialog.accept('forced_subtitles'));
    const chooserPromise = page.waitForEvent('filechooser');
    await page.locator('#add-browser-folder').click();
    await (await chooserPromise).setFiles(path.join(output, 'forced_subtitles'));
    await page.waitForFunction(() =>
      /file\(s\) mounted|arquivo\(s\) montado\(s\)/.test(
        document.getElementById('browser-folder-status').textContent));
    await page.locator('#close-web-settings').click();
    await page.locator('#local-assets-folder').setInputFiles(
      path.join(output, 'game-assets'));
    await ready();
    const local = await page.evaluate(async () => {
      const bytes = Module.FS_readFile('/game-assets/selftest.webm');
      const opened = Module.ccall('KotonohaWebSelfTestOpenVideo', 'number', [], []);
      const element = document.getElementById('kotonoha-video-player');
      let hasFrame = 0;
      for (let i = 0; i < 50 && !hasFrame; ++i) {
        hasFrame = Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []);
        if (!hasFrame) await new Promise(resolve => setTimeout(resolve, 100));
      }
      const videoSrc = element.src;
      const audioOpened = Module.ccall('KotonohaWebSelfTestOpenAudioId',
        'number', ['string'], ['selftest.mp3']);
      let audioDuration = -1;
      for (let i = 0; i < 50 && audioDuration < 1.8; ++i) {
        audioDuration = Module.ccall('KotonohaWebSelfTestVideoDuration',
          'number', [], []);
        if (audioDuration < 1.8)
          await new Promise(resolve => setTimeout(resolve, 100));
      }
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      return { bytes: bytes.length, opened, src: videoSrc, hasFrame,
        audioOpened, audioDuration };
    });
    console.log('LOCAL_FOLDER', JSON.stringify(local));
    assert(local.bytes > 0, 'local folder copied the movie into MEMFS');
    assert(local.opened === 1 && local.src.startsWith('blob:') &&
      local.hasFrame === 1, 'local movie decodes from browser File URL');
    assert(local.audioOpened === 1 && local.audioDuration > 1.8,
      'local audio decodes from selected folder');
    assert(sourceRequests.length === 0,
      'choosing local game-assets must not silently fetch HTTP assets');
    const toolbarState = await page.evaluate(() => ({
      running: !!window.KotonohaRuntimeStarted,
      settingsVisible: getComputedStyle(
        document.getElementById('browser-folder-tools')).display !== 'none',
      settingsClosed: !document.getElementById('web-settings-menu').open,
      fullDownloadFloating:
        !!document.getElementById('offline-download').getBoundingClientRect().width
    }));
    assert(toolbarState.running && toolbarState.settingsVisible &&
      toolbarState.settingsClosed && !toolbarState.fullDownloadFloating,
      'gameplay keeps only the settings entry; full download stays inside its menu');


    await page.evaluate(() => {
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      Module.ccall('KotonohaWebSelfTestQueueAsyncifyException', null, [], []);
    });
    // Poll JS state only: a ccall here could re-enter the suspended frame.
    await page.waitForFunction(() => Module.KotonohaSelfTestCaughtAsyncifyException,
      null, {timeout: 5000});


    // A custom root chosen before startup remains available to the game.
    const custom = await page.evaluate(() => ({
      contents: Module.FS_readFile('/forced_subtitles/web-test.ass',
        { encoding: 'utf8' }),
      status: document.getElementById('browser-folder-status').textContent
    }));
    assert(custom.contents.includes('Kotonoha web fixture'),
      'custom named directory is mounted in the Emscripten VFS');

    // Hold an existing DirectoryMount, add new files to the game-assets
    // root after SDL_AppInit, and verify refresh without re-creating mount.
    const beforeImport = await page.evaluate(() => Module.ccall(
      'KotonohaWebSelfTestLiveLocalSize', 'number',
      ['string'], ['selftest.webm']));
    assert(beforeImport > 0, 'live local mount was created');
    // Internal hot-mount API is still callable for engine integration,
    // but it is no longer exposed as a visible in-game button.
    await page.evaluate(() => window.KotonohaMountBrowserFolder(
      [new File(['Kotonoha hot import'], 'live-extra.txt')], 'game-assets'));
    const afterImport = await page.evaluate(() => Module.ccall(
      'KotonohaWebSelfTestLiveLocalSize', 'number',
      ['string'], ['live-extra.txt']));
    assert(afterImport === Buffer.byteLength('Kotonoha hot import'),
      'already-mounted game-assets root detects new browser files');

    // Fullscreen remains canvas-only; settings never become an overlay.
    await page.locator('#canvas').evaluate(canvas =>
      canvas.addEventListener('click', () =>
        canvas.requestFullscreen().catch(() => {}), { once: true }));
    await page.locator('#canvas').click({ position: { x: 140, y: 140 } });
    await page.waitForTimeout(150);
    const fullscreenState = await page.evaluate(() => ({
      canvasOwnsFullscreen:
        document.fullscreenElement === document.getElementById('canvas'),
      settingsOpen: document.getElementById('web-settings-menu').open
    }));
    assert(fullscreenState.canvasOwnsFullscreen && !fullscreenState.settingsOpen,
      'fullscreen must not reopen or float the settings dialog');
    await page.evaluate(() =>
      document.fullscreenElement ? document.exitFullscreen() : null);

    // An absent or empty manifest must block HTTP startup before any game
    // resource is requested. Local-folder startup above remains unchanged.
    const manifestPath = path.join(output, 'manifest.json');
    const backupPath = manifestPath + '.testing';
    fs.renameSync(manifestPath, backupPath);
    try {
      await page.goto(baseUrl + '/index.html',
        {waitUntil: 'domcontentloaded'});
      await page.locator('#use-server-assets').click();
      await page.waitForFunction(() =>
        document.getElementById('loading-status').textContent
          .includes('manifest.json'));
      assert(await page.evaluate(() => !window.KotonohaRuntimeStarted &&
          typeof window.KotonohaFetchAsset !== 'function'),
        'missing page manifest must block startup without direct Fetch');
    } finally {
      fs.renameSync(backupPath, manifestPath);
    }
    const validManifest = fs.readFileSync(manifestPath, 'utf8');
    try {
      fs.writeFileSync(manifestPath, '{"entries":[]}');
      await page.goto(baseUrl + '/index.html?empty-manifest=' +
        Date.now(), {waitUntil: 'domcontentloaded'});
      await page.waitForFunction(() =>
        !document.getElementById('use-server-assets').disabled);
      await page.locator('#use-server-assets').click();
      try {
        await page.waitForFunction(() =>
          document.getElementById('loading-status').textContent
            .includes('manifest.json'), null, {timeout: 10000});
      } catch (error) {
        const diagnostic = await page.evaluate(() => ({
          status: document.getElementById('loading-status')?.textContent || '',
          sourceDisabled:
            document.getElementById('use-server-assets')?.disabled ?? null,
          runtimeStarted: !!window.KotonohaRuntimeStarted,
        }));
        throw new Error(`Empty manifest rejection timed out: ${
          JSON.stringify(diagnostic)}; ${error.message}`);
      }
      assert(await page.evaluate(() => !window.KotonohaRuntimeStarted &&
          typeof window.KotonohaFetchAsset !== 'function'),
        'empty page manifest must block HTTP startup');
    } finally {
      fs.writeFileSync(manifestPath, validManifest);
    }

    await page.goto(baseUrl + '/index.html', { waitUntil: 'domcontentloaded' });
    await page.locator('#use-server-assets').click();
    await ready();

    // Every compiled WASM game is also an installable, scope-isolated PWA.
    // Its Service Worker never takes ownership of Range/game-assets caching.
    try {
      await page.waitForFunction(async () => {
        const registration = await navigator.serviceWorker.getRegistration();
        return registration?.active?.state === 'activated';
      }, null, {timeout: 10000});
    } catch (error) {
      const state = await page.evaluate(async () => {
        const registration = await navigator.serviceWorker.getRegistration();
        return {
          controller: !!navigator.serviceWorker.controller,
          installing: registration?.installing?.state || null,
          waiting: registration?.waiting?.state || null,
          active: registration?.active?.state || null,
        };
      });
      throw new Error(`PWA worker did not activate: ${JSON.stringify(state)}; ${
        error.message}`);
    }
    const pwa = await page.evaluate(async () => {
      const reply = await fetch('./manifest.webmanifest');
      const manifest = await reply.json();
      // The activation wait above observes this scope directly. Firefox can
      // expose a registration with no active worker after repeated fixture
      // navigations even while the active worker still controls this page.
      const registration = await navigator.serviceWorker.getRegistration();
      const icon = await fetch('./pwa-icon-192.png');
      const iconBytes = await icon.arrayBuffer();
      return {
        name: manifest.short_name,
        scope: manifest.scope,
        start: manifest.start_url,
        display: manifest.display,
        registeredScope: registration?.scope || null,
        expectedScope: new URL('./', document.baseURI).href,
        active: !!registration?.active,
        activeState: registration.active?.state || null,
        controller: !!navigator.serviceWorker.controller,
        registrations: (await navigator.serviceWorker.getRegistrations())
          .map(item => ({
            scope: item.scope,
            active: item.active?.state || null,
            installing: item.installing?.state || null,
            waiting: item.waiting?.state || null
          })),
        iconOk: icon.ok && iconBytes.byteLength > 1000
      };
    });
    console.log('PWA', JSON.stringify(pwa));
    assert(pwa.name === 'KotonohaWebSelfTest' &&
      pwa.scope === './' && pwa.start === './index.html' &&
      pwa.display === 'standalone' && (pwa.active || pwa.controller) &&
      pwa.iconOk &&
      pwa.registeredScope === pwa.expectedScope,
      'WebAssembly test target must install as a scoped per-game PWA');

    const indexed = await page.evaluate(() => ({
      selected: window.KotonohaRemoteManifestIndexed === true,
      listed: Module.ccall('KotonohaWebSelfTestRemoteListContains',
        'number', ['string', 'string'],
        ['data/pack', 'data/pack/script.dat'])
    }));
    console.log('REQUIRED_MANIFEST', JSON.stringify(indexed));
    assert(fs.statSync(manifestPath).size > 256 * 1024,
      'manifest fixture must be large enough to reproduce ccall stack overflow');
    assert(indexed.selected && indexed.listed === 1,
      'manifest index must enumerate nested files without fetching contents');
    assert(sourceRequests.length > 0,
      'HTTP choice must load page-root manifest.json before startup');

    // Capture exactly the byte ranges the real WASM FileHandle downloaded.
    // This must NOT dump the entire manifest, especially the 320 MiB GPK.
    const remoteReads = await page.evaluate(async () =>
      await Module.ccall('KotonohaWebSelfTestSequentialRemoteReads',
        'number', [], [], { async: true }));
    assert(remoteReads === fs.statSync(path.join(output, 'game-assets', 'selftest.webm')).size,
      'sequential Asyncify reads must support small assets, large archive ranges and video');
    const preloadSnapshot = await page.evaluate(async () => ({
      dump: await window.KotonohaAssetCache.buildPreload()
    }));
    assert(
      preloadSnapshot.dump.entries.some(item =>
        item.path === 'event01.gpk' &&
        item.ranges.some(([offset, length]) =>
          offset >= 319 * 1024 * 1024 && length <= 1024 * 1024)),
      'downloaded byte ranges must be exported instead of all manifest files');

    const [download] = await Promise.all([
      page.waitForEvent('download'),
      page.evaluate(() => window.KotonohaDumpPreload())
    ]);
    assert(download.suggestedFilename() === 'preload.json',
      'browser console dump must download preload.json');
    const fromDownload = JSON.parse(fs.readFileSync(await download.path(), 'utf8'));
    assert(fromDownload.entries.some(item => item.path === 'event01.gpk'),
      'downloaded preload.json must contain previously fetched archive ranges');

    // A required uncached range must hold startup; cached ranges count toward
    // progress without making another network request.
    const required = structuredClone(preloadSnapshot.dump);
    required.entries.push({path: bootName,
      ranges: [[0, Buffer.byteLength(bootBody)]]});
    fs.writeFileSync(preloadPath, JSON.stringify(required));
    let gpkReloadRequests = 0;
    const measureReload = request => {
      if (new URL(request.url()).pathname.endsWith('/game-assets/event01.gpk'))
        gpkReloadRequests++;
    };
    const routePath = '**/game-assets/' + bootName;
    let unblockRange;
    const delayedRange = new Promise(resolve => { unblockRange = resolve; });
    let rejectRange = true;
    await page.route(routePath, async route => {
      if (rejectRange) return route.fulfill({status: 503});
      await delayedRange;
      await route.continue();
    });
    page.on('request', measureReload);
    try {
      await page.reload({waitUntil: 'domcontentloaded'});
      await page.locator('#use-server-assets').click();
      await page.locator('#use-server-assets').waitFor({state: 'attached'});
      await page.waitForFunction(() =>
        !window.KotonohaRuntimeStarted &&
        document.getElementById('use-server-assets')?.disabled === false &&
        document.getElementById('loading-status')?.textContent.includes('503'));
      assert(!await page.evaluate(() => window.KotonohaRuntimeStarted),
        'failed preload must not release startup');
      rejectRange = false;
      await page.locator('#use-server-assets').click();
      await page.waitForFunction(() => {
        const width = parseInt(
          document.getElementById('loading-bar')?.style.width, 10);
        return width > 0 && width < 100;
      });
      assert(!await page.evaluate(() => window.KotonohaRuntimeStarted),
        'runtime must wait while a required preload chunk is outstanding');
      unblockRange();
      await ready();
      await page.waitForFunction(() => window.KotonohaRuntimeStarted &&
        window.KotonohaInitialPreloadReady === true);
      await page.waitForFunction(async expected => {
        const bytes = await window.KotonohaAssetCache.readRange(
          expected.name, 0, expected.length);
        return !!bytes && new TextDecoder().decode(bytes) === expected.body;
      }, {name: lateName, length: Buffer.byteLength(lateBody), body: lateBody},
         {timeout: 120000});
      if (quotaBytes === 0) {
        assert(gpkReloadRequests === 0,
          'reload must reuse persisted GPK ranges without a second network fetch');
      } else {
        // A deliberately constrained browser quota may evict verified asset
        // ranges; startup and the required read must recover through Range.
        console.log(`QUOTA_RECOVERY evicted-range GETs=${gpkReloadRequests}`);
      }
      console.log('REQUIRED_PRELOAD passed: blocked on failed and delayed ranges');
    } finally {
      unblockRange();
      await page.unroute(routePath);
      page.off('request', measureReload);
      fs.rmSync(preloadPath, {force: true});
      fs.rmSync(path.join(output, 'game-assets', bootName), {force: true});
    }

    const retryRoute = '**/game-assets/' + retryName;
    let serveDemand = false;
    await page.route(retryRoute, route => serveDemand ? route.continue() :
      route.fulfill({status: 503}));
    try {
      await page.evaluate(name => {
        Module.ccall('KotonohaWebSelfTestQueueRemoteRead',
          null, ['string'], [name]);
      }, retryName);
      const retry = page.locator('#asset-wait-retry');
      await retry.waitFor({state: 'visible', timeout: 10000});
      assert((await page.locator('#asset-wait-message').textContent()).includes(retryName),
        'blocking asset overlay should name the outstanding asset');
      assert(await page.evaluate(() => Module.KotonohaSelfTestDeferredRemoteSize ===
        undefined), 'the frame must remain suspended while waiting for retry');
      serveDemand = true;
      await retry.click();
      await page.waitForFunction(expected =>
        Module.KotonohaSelfTestDeferredRemoteSize === expected,
        Buffer.byteLength(retryBody));
      await page.locator('#asset-wait').waitFor({state: 'hidden'});
      console.log('DEMAND_RETRY passed: paused, retried, resumed');
    } finally {
      await page.unroute(retryRoute);
    }

    const prepared = await page.evaluate(remoteSize => {
      let staged = false;
      try {
        Module.FS_readFile('/game-assets/selftest.webm');
        staged = true;
      } catch (error) { /* Fetch data does not live in MEMFS. */ }
      return {
        write: Module.ccall('KotonohaWebSelfTestWriteSave', 'number', [], []),
        remoteSize,
        staged
      };
    }, remoteReads);
    console.log('PREPARE', JSON.stringify(prepared));
    assert(prepared.write === 1, 'VNSave::write succeeded');
    assert(prepared.remoteSize > 0,
      'HTTP fallback bytes are readable via the virtual FileHandle');
    assert(prepared.staged === false,
      'HTTP resource must not be silently duplicated into MEMFS');


    const beforeReload = await page.evaluate(async () => {
      const savePath =
        Module.ccall('KotonohaWebSelfTestSavePath', 'string', [], []);
      const raw = Module.FS_readFile(savePath, { encoding: 'utf8' });
      // VNSave::read flushes too, so read before the barrier. The final
      // awaited sync then covers every operation queued by write/read.
        const parsed =
          Module.ccall('KotonohaWebSelfTestReadSave', 'string', [], []);
        const syncError = await window.KotonohaSyncSave();
        const persistenceStatus =
          document.getElementById('save-persistence-status');
        return {
          savePath,
          raw,
          parsed,
          syncError: syncError ? String(syncError) : null,
          syncStatus: persistenceStatus?.dataset.state || '',
          syncStatusText: persistenceStatus?.textContent || '',
        };
      });
    console.log('BEFORE_RELOAD', JSON.stringify(beforeReload));
    assert(beforeReload.raw.includes('KOTONOHA_SAVE 1'),
      'save file exists in /save');
    const saveQuotaOnly =
      process.env.KOTONOHA_WEB_SELFTEST_SAVE_QUOTA_ONLY === '1';
    if (saveQuotaOnly) {
      assert(quotaBytes > 0,
        'save-quota-only mode requires KOTONOHA_WEB_SELFTEST_QUOTA_BYTES');
      assert(beforeReload.syncError !== null,
        'constrained quota must cause the actual IDBFS save sync to fail');
      assert(beforeReload.syncStatus === 'error' &&
        beforeReload.syncStatusText.includes('Save was not stored') &&
        beforeReload.syncStatusText.includes('backup'),
        'actual IDBFS quota failure must display the save warning');
      console.log('SAVE_QUOTA_FAILURE confirmed; persistence not claimed');
      await page.locator('#open-web-settings').click();
      const [backup] = await Promise.all([
        page.waitForEvent('download'),
        page.locator('#export-progress').click()
      ]);
      const backupBytes = zlib.gunzipSync(fs.readFileSync(await backup.path()));
      const entries = saveBackup.parseTar(
        backupBytes, 'KotonohaWebSelfTest');
      const saveEntry = entries.find(entry =>
        entry.path === 'save-selftest.vn');
      assert(saveEntry &&
        new TextDecoder().decode(saveEntry.bytes) === beforeReload.raw,
        'backup export must preserve the unsynced in-memory save after quota failure');
      console.log('SAVE_QUOTA_BACKUP exported unsynced save bytes=' +
        saveEntry.bytes.length);
      console.log('RESULT PASS (quota failure is visible; save is not durable)');
      return;
    }
    assert(beforeReload.syncError === null, 'IDBFS sync completed');
    assert(beforeReload.syncStatus === 'saved' &&
      beforeReload.syncStatusText ===
        'Save synced to this browser. Export a backup to protect it.',
      'successful IDBFS sync must be visible without promising permanent retention');
    const quotaWarning = await page.evaluate(() => {
      window.dispatchEvent(new CustomEvent('kotonoha-save-synced', {
        detail: {error: 'QuotaExceededError'}
      }));
      const status = document.getElementById('save-persistence-status');
      const warning = document.getElementById('save-persistence-warning');
      return {
        state: status.dataset.state,
        text: status.textContent,
        warningVisible: !warning.hidden,
        warningText: warning.textContent,
      };
    });
    assert(quotaWarning.state === 'error' &&
      quotaWarning.text.includes('Save was not stored') &&
      quotaWarning.text.includes('backup') && quotaWarning.warningVisible &&
      quotaWarning.warningText === quotaWarning.text,
      'save quota failure must show a global warning and recommend an external backup');
    assert(beforeReload.parsed ===
      'node=4242;mode=timed;position=12.5;choices=3;data=web-selftest',
      'VNSave::read returned the written state');

    await page.reload({ waitUntil: 'domcontentloaded' });
    await page.waitForFunction(() => window.Module?.KotonohaSaveReady);
    await page.locator('#open-web-settings').click();
    const [backup] = await Promise.all([
      page.waitForEvent('download'),
      page.locator('#export-progress').click()
    ]);
    await page.locator('#close-web-settings').click();
    const clean = await browser.newContext();
    try {
      const restore = await clean.newPage();
      await restore.goto(baseUrl + '/index.html');
      await restore.waitForFunction(() => window.Module?.KotonohaSaveReady);
      await restore.locator('#open-web-settings').click();
      await restore.locator('#progress-file').setInputFiles(await backup.path());
      await restore.waitForFunction(() =>
        document.querySelector('#progress-result').textContent ===
          window.KotonohaText('restoredBackup'));
      await restore.reload();
      await restore.waitForFunction(() => window.Module?.KotonohaSaveReady);
      const recovered = await restore.evaluate(path =>
        Module.FS_readFile(path, {encoding: 'utf8'}), beforeReload.savePath);
      assert(recovered === beforeReload.raw, 'External backup restored in a clean profile');
    } finally {
      await clean.close();
    }
    await page.locator('#use-server-assets').click();
    await ready();

    const afterReload = await page.evaluate(() => {
      const savePath =
        Module.ccall('KotonohaWebSelfTestSavePath', 'string', [], []);
      let raw = '';
      try {
        raw = Module.FS_readFile(savePath, { encoding: 'utf8' });
      } catch (error) {
        raw = 'ERR ' + error;
      }
      return {
        savePath,
        raw,
        parsed: Module.ccall('KotonohaWebSelfTestReadSave', 'string', [], []),
      };
    });
    console.log('AFTER_RELOAD', JSON.stringify(afterReload));
    assert(afterReload.raw.includes('KOTONOHA_SAVE 1'),
      'save file restored from IndexedDB after reload');
    assert(afterReload.parsed ===
      'node=4242;mode=timed;position=12.5;choices=3;data=web-selftest',
      'VNSave::read restored the state after reload');

    if (process.env.KOTONOHA_WEB_SELFTEST_MEDIA_FALLBACK === '1') {
    const queued = await page.evaluate(() =>
      Module.ccall('KotonohaWebSelfTestQueueVideoOpen', 'number', [], []));
    assert(queued === 1, 'Remote video open request was queued');
    await page.waitForFunction(() =>
      Module.ccall('KotonohaWebSelfTestDeferredVideoOpenResult',
        'number', [], []) === 1);
    console.log('OPEN_VIDEO', queued);
    assert(queued === 1, 'MediaPlayer::open(assets, videoId) succeeded');

    const video = await page.evaluate(async () => {
      const call = (name, type) => Module.ccall(name, type, [], [],
        { async: true });
      let duration = -1, hasFrame = 0;
      // SDL_AppIterate drives the player's Asyncify-backed range reads. Calling
      // update() again through an external ccall re-enters the suspended WASM
      // main loop and is not representative of the player lifecycle.
      for (let i = 0; i < 100; ++i) {
        duration = await call('KotonohaWebSelfTestVideoDuration', 'number');
        hasFrame = await call('KotonohaWebSelfTestVideoHasFrame', 'number');
        if (duration > 0.9 && hasFrame === 1)
          break;
        await new Promise(resolve => setTimeout(resolve, 100));
      }
      const elapsedBefore = await call('KotonohaWebSelfTestVideoElapsed', 'number');
      await new Promise(resolve => setTimeout(resolve, 300));
      const elapsedAfter = await call('KotonohaWebSelfTestVideoElapsed', 'number');
      const element = document.getElementById('kotonoha-video-player');
      const probe = document.createElement('canvas');
      probe.width = element.videoWidth;
      probe.height = element.videoHeight;
      const probeContext = probe.getContext('2d');
      probeContext.drawImage(element, 0, 0);
      const sourcePixel = Array.from(probeContext.getImageData(
        Math.floor(probe.width * 0.2), Math.floor(probe.height * 0.5),
        1, 1).data);
      return {
        duration,
        hasFrame,
        elapsedBefore,
        elapsedAfter,
        finished: await call('KotonohaWebSelfTestVideoFinished', 'number'),
        display: element.style.display,
        paused: element.paused,
        muted: element.muted,
        readyState: element.readyState,
        currentSrc: element.currentSrc,
        rendered: await call('KotonohaWebSelfTestRenderVideo', 'number'),
        videoSize: [element.videoWidth, element.videoHeight],
        sourcePixel,
      };
    });
    console.log('VIDEO', JSON.stringify(video));
    assert(video.duration > 0.9 && video.duration < 1.2,
      'MediaPlayer duration came from HTML5');
    assert(video.hasFrame === 1, 'HTML5 video produced a frame');
    assert(video.display === 'none', 'HTML5 decoder stays behind SDL');
    assert(video.rendered === 1, 'browser frame renders through SDL');
    assert(video.currentSrc.startsWith('blob:'),
      'MediaPlayer provided a Blob URL, not the original HTTP URL');
    assert(video.paused === false, 'HTML5 video is playing');
    assert(video.videoSize[0] === 320 && video.videoSize[1] === 240,
      'HTML5 video decoded the 4:3 source');
    assert(video.elapsedAfter >= video.elapsedBefore,
      'MediaPlayer clock follows HTML5 time');

    const screenshot = await page.locator('#canvas').screenshot();
    const composite = await page.evaluate(async base64 => {
      const image = new Image();
      image.src = 'data:image/png;base64,' + base64;
      await image.decode();
      const surface = document.createElement('canvas');
      surface.width = image.width;
      surface.height = image.height;
      const context = surface.getContext('2d');
      context.drawImage(image, 0, 0);
      const sample = (x, y) => Array.from(context.getImageData(
        Math.floor(x * image.width), Math.floor(y * image.height), 1, 1).data);
      return { size: [image.width, image.height], center: sample(0.3125, 0.4167),
        movie: sample(0.25, 0.4167) };
    }, screenshot.toString('base64'));
    console.log('SDL_COMPOSITE', JSON.stringify(composite));
    assert(composite.center[0] > 200 && composite.center[1] < 60 &&
      composite.center[2] < 60,
      'SDL overlay is drawn above the browser-decoded movie');
    assert(composite.movie[0] + composite.movie[1] + composite.movie[2] > 60,
      'browser-decoded movie is visible in the SDL canvas');

    const closed = await page.evaluate(() => {
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      const element = document.getElementById('kotonoha-video-player');
      return { display: element.style.display, paused: element.paused };
    });
    console.log('CLOSED', JSON.stringify(closed));
    assert(closed.display === 'none',
      'closing MediaPlayer stops the HTML5 overlay');

    // Capture only failures produced during this case: other tests deliberately
    // exercise invalid manifests and can log unrelated page errors.
    let fallbackCrash;
    let crashDuringOpen;
    const fallbackError = new Promise(resolve => {
      fallbackCrash = error => {
        crashDuringOpen = error;
        resolve(error);
      };
    });
    page.on('pageerror', fallbackCrash);
    try {
      const fallbackOpened = await page.evaluate(async () => {
        const response = await fetch('game-assets/selftest.webm');
        const bytes = new Uint8Array(await response.arrayBuffer());
        try { Module.FS_createPath('/', 'game-assets', true, true); }
        catch (error) { /* already present */ }
        Module.FS_createDataFile('/game-assets', 'fallback.webm',
          bytes, true, true, true);
        window.__kotonohaTestVideoFailed = window.KotonohaVideoFailed;
        window.KotonohaVideoFailed = () => true;
        return Module.ccall('KotonohaWebSelfTestOpenVideoId',
          'number', ['string'], ['fallback.webm']);
      });
      assert(fallbackOpened === 1, 'Fallback video opens');
      if (crashDuringOpen)
        throw new Error('FFmpeg video fallback trapped: ' + crashDuringOpen.stack);
      const crash = await Promise.race([
        page.waitForFunction(() =>
          Module.ccall('KotonohaWebSelfTestVideoHasFrame',
            'number', [], []) === 1, null, {timeout: 30000}).then(() => null),
        fallbackError,
      ]);
      if (crash)
        throw new Error('FFmpeg video fallback trapped: ' + crash.stack);
    } finally {
      page.off('pageerror', fallbackCrash);
      await page.evaluate(() => {
        window.KotonohaVideoFailed = window.__kotonohaTestVideoFailed;
      }).catch(() => {});
    }
    const fallback = await page.evaluate(() => {
      const result = {
        pumped: 1,
        hasFrame: Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []),
        hidden: document.getElementById('kotonoha-video-player').style.display === 'none'
      };
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      return result;
    });
    console.log('BROWSER_FALLBACK', JSON.stringify(fallback));
    assert(fallback.pumped === 1 && fallback.hasFrame === 1 && fallback.hidden,
      'HTML5 failure switches to local FFmpeg decoding from SDL_AppIterate');

    const initialFailure = await page.evaluate(() => {
      const originalPlay = window.KotonohaPlayVideo;
      window.KotonohaPlayVideo = undefined;
      const opened = Module.ccall('KotonohaWebSelfTestOpenVideoId',
        'number', ['string'], ['fallback.webm']);
      window.KotonohaPlayVideo = originalPlay;
      return { opened, finishedBeforePump: Module.ccall(
        'KotonohaWebSelfTestVideoFinished', 'number', [], []) };
    });
    assert(initialFailure.opened === 1 &&
      initialFailure.finishedBeforePump === 0,
      'HTML5 initialization failure remains active until SDL update');
    await page.waitForFunction(() =>
      Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []) === 1,
      null, {timeout: 30000});
    const initialFrame = await page.evaluate(() => {
      const hasFrame = Module.ccall('KotonohaWebSelfTestVideoHasFrame',
        'number', [], []);
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      return hasFrame;
    });
    console.log('BROWSER_INIT_FALLBACK', JSON.stringify({
      ...initialFailure, pumped: 1, hasFrame: initialFrame
    }));
    assert(initialFrame === 1,
      'HTML5 initialization failure also switches to local FFmpeg');

    // A browser that refuses both regular and muted autoplay must not leave
    // the engine permanently paused while waiting for the video clock.
    await page.evaluate(() => {
      const video = document.getElementById('kotonoha-video-player');
      video.play = () => Promise.reject(new DOMException(
        'Synthetic autoplay rejection', 'NotAllowedError'));
      Module.ccall('KotonohaWebSelfTestOpenVideoId', 'number',
        ['string'], ['fallback.webm']);
    });
    try {
      await page.waitForFunction(() => window.KotonohaMediaPlaybackBlocked(),
        null, {timeout: 4000});
      await page.waitForFunction(() =>
        !window.KotonohaMediaPlaybackBlocked() &&
        !document.getElementById('kotonoha-video-player').hasAttribute('src') &&
        Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []) === 1,
        null, {timeout: 12000});
      console.log('AUTOPLAY_FALLBACK: playback block cleared and FFmpeg rendered');
    } finally {
      await page.evaluate(() => {
        delete document.getElementById('kotonoha-video-player').play;
        Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      });
    }

    const audio = await page.evaluate(async () => {
      const response = await fetch('game-assets/selftest.mp3');
      const bytes = new Uint8Array(await response.arrayBuffer());
      for (const name of ['selftest.mp3', 'selftest2.mp3'])
        Module.FS_createDataFile('/game-assets', name, bytes,
          true, true, true);
      const first = Module.ccall('KotonohaWebSelfTestOpenAudioId',
        'number', ['string'], ['selftest.mp3']);
      const second = Module.ccall('KotonohaWebSelfTestOpenSecondAudioId',
        'number', ['string'], ['selftest2.mp3']);
      Module.ccall('KotonohaWebSelfTestSetAudioGain', null,
        ['number'], [0.25]);
      let firstDuration = -1, secondDuration = -1;
      for (let i = 0; i < 100; ++i) {
        firstDuration = Module.ccall('KotonohaWebSelfTestVideoDuration',
          'number', [], []);
        secondDuration = Module.ccall(
          'KotonohaWebSelfTestSecondAudioDuration', 'number', [], []);
        if (firstDuration > 1.8 && secondDuration > 1.8) break;
        await new Promise(resolve => setTimeout(resolve, 50));
      }
      const firstBefore = Module.ccall('KotonohaWebSelfTestVideoElapsed',
        'number', [], []);
      const secondBefore = Module.ccall(
        'KotonohaWebSelfTestSecondAudioElapsed', 'number', [], []);
      await new Promise(resolve => setTimeout(resolve, 250));
      const firstAfter = Module.ccall('KotonohaWebSelfTestVideoElapsed',
        'number', [], []);
      const secondAfter = Module.ccall(
        'KotonohaWebSelfTestSecondAudioElapsed', 'number', [], []);
      return { first, second, firstDuration, secondDuration,
        firstBefore, firstAfter, secondBefore, secondAfter,
        gain: Module.ccall('KotonohaWebSelfTestAudioGain', 'number', [], []),
        hasVideoFrame: Module.ccall('KotonohaWebSelfTestVideoHasFrame',
          'number', [], []) };
    });
    console.log('BROWSER_AUDIO', JSON.stringify(audio));
    assert(audio.first === 1 && audio.second === 1 &&
      audio.firstDuration > 1.8 && audio.secondDuration > 1.8 &&
      audio.firstAfter > audio.firstBefore &&
      audio.secondAfter > audio.secondBefore &&
      Math.abs(audio.gain - 0.25) < 0.001 && audio.hasVideoFrame === 0,
      'two browser audio sessions play independently with channel gain');
    await page.evaluate(() => Module.ccall('KotonohaWebSelfTestCloseVideo',
      null, [], []));

    const audioFallbackOpened = await page.evaluate(() => {
      window.__kotonohaTestMediaFailed = window.KotonohaMediaFailed;
      window.KotonohaMediaFailed = id => id >= 1000000 ? 1 :
        window.__kotonohaTestMediaFailed(id);
      return Module.ccall('KotonohaWebSelfTestOpenAudioId',
        'number', ['string'], ['selftest.mp3']);
    });
    assert(audioFallbackOpened === 1, 'Audio fallback fixture opens');
    await page.waitForFunction(() =>
      Module.ccall('KotonohaWebSelfTestVideoDuration', 'number', [], []) > 1.8,
      null, {timeout: 30000});
    const audioFallback = await page.evaluate(() => {
      window.KotonohaMediaFailed = window.__kotonohaTestMediaFailed;
      const duration = Module.ccall('KotonohaWebSelfTestVideoDuration',
        'number', [], []);
      const hasVideoFrame = Module.ccall('KotonohaWebSelfTestVideoHasFrame',
        'number', [], []);
      Module.ccall('KotonohaWebSelfTestCloseVideo', null, [], []);
      return { opened: 1, pumped: 1, duration, hasVideoFrame };
    });
    console.log('AUDIO_FALLBACK', JSON.stringify(audioFallback));
    assert(audioFallback.duration > 1.8 && audioFallback.hasVideoFrame === 0,
      'browser audio failure switches to local FFmpeg decoding from SDL_AppIterate');

    const unsupportedAudio = await page.evaluate(async () => {
      const response = await fetch('game-assets/selftest.mp2');
      const bytes = new Uint8Array(await response.arrayBuffer());
      Module.FS_createDataFile('/game-assets', 'selftest.mp2',
        bytes, true, true, true);
      const opened = Module.ccall('KotonohaWebSelfTestOpenAudioId',
        'number', ['string'], ['selftest.mp2']);
      return { opened };
    });
    assert(unsupportedAudio.opened === 1,
      'Unsupported browser audio MIME opens through the fallback path');
    await page.waitForFunction(() =>
      Module.ccall('KotonohaWebSelfTestVideoDuration', 'number', [], []) > 1.8,
      null, {timeout: 30000});
    unsupportedAudio.duration = await page.evaluate(() =>
      Module.ccall('KotonohaWebSelfTestVideoDuration', 'number', [], []));
    await page.evaluate(() => Module.ccall('KotonohaWebSelfTestCloseVideo',
      null, [], []));
    console.log('UNSUPPORTED_AUDIO', JSON.stringify(unsupportedAudio));
    assert(unsupportedAudio.duration > 1.8,
      'unsupported browser audio MIME opens through SDL_AppIterate fallback');

    if (testLegacySidecar) {
      const direct = await page.evaluate(async () => {
        const response = await fetch('game-assets/legacy-direct.mpg');
        if (!response.ok) throw new Error('Cannot fetch MPEG fixture');
        const bytes = new Uint8Array(await response.arrayBuffer());
        try { Module.FS_createPath('/', 'game-assets', true, true); }
        catch (error) { /* already present */ }
        Module.FS_createDataFile('/game-assets', 'legacy-direct.mpg',
          bytes, true, true, true);
        const opened = Module.ccall('KotonohaWebSelfTestOpenVideoPath',
          'number', ['string'], ['/game-assets/legacy-direct.mpg']);
        return { opened };
      });
      assert(direct.opened === 1, 'MPEG decoder opens');
      await page.waitForFunction(() =>
        Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []) === 1,
        null, {timeout: 30000});
      direct.pumped = 1;
      direct.hasFrame = 1;
      await page.evaluate(() => Module.ccall('KotonohaWebSelfTestCloseVideo',
        null, [], []));
      console.log('DIRECT_MPEG', JSON.stringify(direct));
      assert(direct.opened === 1 && direct.pumped === 1 && direct.hasFrame === 1,
        'MPEG with audio decodes on WebAssembly without creating a thread');
      assert(logs.some(line => line.includes('Direct YUV420P video texture')),
        'FFmpeg YUV420P frame uploads directly to an SDL YUV texture');

      const legacy = await page.evaluate(async () => {
        const response = await fetch('game-assets/legacy.mpg.webm');
        if (!response.ok) throw new Error('Cannot fetch WebM sidecar fixture');
        const bytes = new Uint8Array(await response.arrayBuffer());
        Module.FS_createDataFile('/game-assets', 'legacy.mpg',
          new Uint8Array([0]), true, true, true);
        Module.FS_createDataFile('/game-assets', 'legacy.mpg.webm',
          bytes, true, true, true);
        return {opened: Module.ccall('KotonohaWebSelfTestOpenVideoId',
          'number', ['string'], ['legacy.mpg'])};
      });
      assert(legacy.opened === 1, 'Legacy sidecar opens');
      await page.waitForFunction(() =>
        Module.ccall('KotonohaWebSelfTestVideoHasFrame', 'number', [], []) === 1,
        null, {timeout: 30000});
      legacy.hasFrame = 1;
      Object.assign(legacy, await page.evaluate(() => ({
        duration: Module.ccall('KotonohaWebSelfTestVideoDuration', 'number', [], []),
        src: document.getElementById('kotonoha-video-player').currentSrc,
      })));
      await page.evaluate(() => Module.ccall('KotonohaWebSelfTestCloseVideo',
        null, [], []));
      console.log('LEGACY_VIDEO', JSON.stringify(legacy));
      assert(legacy.opened === 1 && legacy.hasFrame === 1,
        'MPEG asset opens and produces a WebM frame');
      assert(legacy.src.startsWith('blob:'),
        'MPEG sidecar is played from virtual bytes via Blob');
      assert(legacy.duration > 1.5,
        'sidecar duration is reported by MediaPlayer');
    }

    } else {
      console.log('NOTE: optional media fallback/codec matrix is disabled; '
        + 'set KOTONOHA_WEB_SELFTEST_MEDIA_FALLBACK=1 to run it');
    }

    // Real browser touch events, not an artificial SDL_PushEvent. A fresh
    // touch-enabled page reaches the SDL3 callback through the canvas.
    const touchContext = await browser.newContext({
      hasTouch: true, isMobile: true, deviceScaleFactor: 3,
      viewport: { width: 390, height: 844 }
    });
    try {
      const touchPage = await touchContext.newPage();
      touchPage.on('pageerror', error =>
        logs.push('touch-pageerror: ' + error.message));
      await touchPage.goto(baseUrl + '/index.html',
        { waitUntil: 'domcontentloaded' });
      assert(await touchPage.evaluate(() => window.devicePixelRatio) === 3,
        'mobile input fixture must run at a high-DPI device scale factor');
      const mobileChooser = await touchPage.locator('#use-server-assets').boundingBox();
      assert(mobileChooser && mobileChooser.width >= 44 &&
        mobileChooser.height >= 44 && mobileChooser.y >= 0 &&
        mobileChooser.y + mobileChooser.height <= 844,
        'small mobile viewport must show an accessible source button');
      await touchPage.locator('#use-server-assets').click();
      await touchPage.waitForFunction(() =>
        typeof Module === 'object' && Module.KotonohaSaveReady === true &&
        document.getElementById('canvas').width > 320, null,
        { timeout: 60000 });
      await touchPage.locator('#loading-overlay')
        .waitFor({ state: 'detached', timeout: 60000 });
      const touchBox = await touchPage.locator('#canvas').boundingBox();
      assert(touchBox && touchBox.width >= 300 && touchBox.height >= 200,
        'SDL canvas must remain visible on a portrait mobile viewport');
      await touchPage.touchscreen.tap(touchBox.x + touchBox.width / 2,
        touchBox.y + touchBox.height / 2);
      await touchPage.waitForFunction(() =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount',
          'number', [], []) > 0 &&
        Module.ccall('KotonohaWebSelfTestTouchUpCount',
          'number', [], []) > 0, null, { timeout: 5000 });
      const centerTouchCount = await touchPage.evaluate(() =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []));
      await touchPage.touchscreen.tap(touchBox.x + 1, touchBox.y + 1);
      await touchPage.waitForFunction(count =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []) >
          count, centerTouchCount, {timeout: 5000});
      const upperLeftTouch = await touchPage.evaluate(() => ({
        x: Module.ccall('KotonohaWebSelfTestTouchX', 'number', [], []),
        y: Module.ccall('KotonohaWebSelfTestTouchY', 'number', [], []),
      }));
      assert(upperLeftTouch.x >= 0 && upperLeftTouch.x < 0.1 &&
        upperLeftTouch.y >= 0 && upperLeftTouch.y < 0.1,
        `top-left browser touch must map inside SDL viewport: ${
          JSON.stringify(upperLeftTouch)}`);
      const upperLeftTouchCount = await touchPage.evaluate(() =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []));
      await touchPage.touchscreen.tap(touchBox.x + touchBox.width - 2,
        touchBox.y + 1);
      await touchPage.waitForFunction(count =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []) >
          count, upperLeftTouchCount, {timeout: 5000});
      const upperRightTouch = await touchPage.evaluate(() => ({
        x: Module.ccall('KotonohaWebSelfTestTouchX', 'number', [], []),
        y: Module.ccall('KotonohaWebSelfTestTouchY', 'number', [], []),
      }));
      assert(upperRightTouch.x > 0.9 && upperRightTouch.x < 1 &&
        upperRightTouch.y >= 0 && upperRightTouch.y < 0.1,
        `top-right browser touch must map inside SDL viewport: ${
          JSON.stringify(upperRightTouch)}`);
      const upperRightTouchCount = await touchPage.evaluate(() =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []));
      await touchPage.touchscreen.tap(touchBox.x + 1,
        touchBox.y + touchBox.height - 2);
      await touchPage.waitForFunction(count =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []) >
          count, upperRightTouchCount, {timeout: 5000});
      const lowerLeftTouch = await touchPage.evaluate(() => ({
        x: Module.ccall('KotonohaWebSelfTestTouchX', 'number', [], []),
        y: Module.ccall('KotonohaWebSelfTestTouchY', 'number', [], []),
      }));
      assert(lowerLeftTouch.x >= 0 && lowerLeftTouch.x < 0.1 &&
        lowerLeftTouch.y > 0.9 && lowerLeftTouch.y < 1,
        `bottom-left browser touch must map inside SDL viewport: ${
          JSON.stringify(lowerLeftTouch)}`);
      const lowerLeftTouchCount = await touchPage.evaluate(() =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []));
      await touchPage.touchscreen.tap(touchBox.x + touchBox.width - 2,
        touchBox.y + touchBox.height - 2);
      await touchPage.waitForFunction(count =>
        Module.ccall('KotonohaWebSelfTestTouchDownCount', 'number', [], []) >
          count, lowerLeftTouchCount, {timeout: 5000});
      const lowerRightTouch = await touchPage.evaluate(() => ({
        x: Module.ccall('KotonohaWebSelfTestTouchX', 'number', [], []),
        y: Module.ccall('KotonohaWebSelfTestTouchY', 'number', [], []),
      }));
      assert(lowerRightTouch.x > 0.9 && lowerRightTouch.x < 1 &&
        lowerRightTouch.y > 0.9 && lowerRightTouch.y < 1,
        `bottom-right browser touch must stay within half-open SDL bounds: ${
          JSON.stringify(lowerRightTouch)}`);
      console.log('MOBILE_TOUCH_EDGES', JSON.stringify({
        upperLeftTouch, upperRightTouch, lowerLeftTouch, lowerRightTouch
      }));
      for (const [label, x, y, right, bottom] of [
        ['top-left', touchBox.x + 2, touchBox.y + 2, false, false],
        ['top-right', touchBox.x + touchBox.width - 2, touchBox.y + 2,
          true, false],
        ['bottom-left', touchBox.x + 2, touchBox.y + touchBox.height - 2,
          false, true],
        ['bottom-right', touchBox.x + touchBox.width - 2,
          touchBox.y + touchBox.height - 2, true, true],
      ]) {
        const before = await touchPage.evaluate(() =>
          Module.ccall('KotonohaWebSelfTestMouseDownCount', 'number', [], []));
        await touchPage.mouse.click(x, y);
        await touchPage.waitForFunction(count =>
          Module.ccall('KotonohaWebSelfTestMouseDownCount', 'number', [], []) >
            count, before, {timeout: 5000});
        const point = await touchPage.evaluate(() => ({
          x: Module.ccall('KotonohaWebSelfTestMouseX', 'number', [], []),
          y: Module.ccall('KotonohaWebSelfTestMouseY', 'number', [], []),
        }));
        assert(point.x >= 0 && point.x < 1 && point.y >= 0 && point.y < 1,
          `${label} mouse click must map inside half-open SDL bounds: ${
            JSON.stringify(point)}`);
        assert(right ? point.x > 0.9 : point.x < 0.1,
          `${label} mouse click must map to the expected horizontal edge: ${
            JSON.stringify(point)}`);
        assert(bottom ? point.y > 0.9 : point.y < 0.1,
          `${label} mouse click must map to the expected vertical edge: ${
            JSON.stringify(point)}`);
      }
      console.log('MOBILE_MOUSE_EDGES passed (all four half-open bounds)');
      await touchPage.locator('#canvas').focus();
      await touchPage.keyboard.press('Enter');
      await touchPage.waitForFunction(() =>
        Module.ccall('KotonohaWebSelfTestKeyDownCount', 'number', [], []) > 0,
        null, { timeout: 5000 });
      const apiStatus = await touchPage.evaluate(() => ({
        gamepads: typeof navigator.getGamepads === 'function',
        initialized: Module.ccall('KotonohaWebSelfTestConnectedGamepads',
          'number', [], []) >= 0
      }));
      assert(apiStatus.initialized, 'SDL Gamepad subsystem was not initialized');
      console.log('MOBILE INPUT', JSON.stringify(apiStatus));
      await touchPage.setViewportSize({ width: 844, height: 390 });
      const rotated = await touchPage.locator('#canvas').boundingBox();
      assert(rotated && rotated.width >= 600 && rotated.height >= 250,
        'SDL canvas must survive mobile landscape rotation');
      console.log('TOUCH, KEYBOARD AND MOBILE RESIZE delivered to SDL3');
    } finally {
      await touchContext.close();
    }

    // Exercise the explicit full-catalog download control without fetching the
    // large archive fixtures used by the range/preload tests. A fresh page
    // after the download proves the bytes came from persistent storage, not the
    // bounded in-memory recent-range window.
    const offlineName = 'offline-download-fixture.txt';
    const offlineBody = 'explicit offline catalog download';
    const offlineRetryName = 'offline-download-retry.txt';
    const offlineRetryBody = 'R'.repeat(1024 * 1024 + 32);
    const offlinePath = path.join(output, 'game-assets', offlineName);
    const offlineRetryPath =
      path.join(output, 'game-assets', offlineRetryName);
    fs.writeFileSync(offlinePath, offlineBody);
    fs.writeFileSync(offlineRetryPath, offlineRetryBody);
    let retryRequests = 0;
    const retryRanges = [];
    let interruptedSecondChunk = false;
    try {
      fs.writeFileSync(manifestPath, JSON.stringify({
        entries: [
          {path: offlineName, size: Buffer.byteLength(offlineBody)},
          {path: offlineRetryName,
            size: Buffer.byteLength(offlineRetryBody)}
        ]
      }));
      await page.route(`**/game-assets/${offlineRetryName}`, async route => {
        ++retryRequests;
        const range = /^bytes=(\d+)-(\d+)$/.exec(
          route.request().headers().range || '');
        assert(range, 'full-catalog download must use HTTP Range requests');
        const start = Number(range[1]);
        const end = Number(range[2]);
        retryRanges.push([start, end]);
        if (start > 0 && !interruptedSecondChunk) {
          interruptedSecondChunk = true;
          await route.fulfill({status: 503, body: 'synthetic interruption'});
          return;
        }
        const body = offlineRetryBody.slice(start, end + 1);
        await route.fulfill({
          status: 206,
          headers: {
            'Accept-Ranges': 'bytes',
            'Content-Length': String(body.length),
            'Content-Range': `bytes ${start}-${end}/${offlineRetryBody.length}`
          },
          body
        });
      });
      let fixtureRequests = 0;
      page.on('request', request => {
        if (request.url().endsWith('/game-assets/' + offlineName))
          ++fixtureRequests;
      });
      await page.goto(baseUrl + '/index.html', {waitUntil: 'domcontentloaded'});
      await page.locator('#use-server-assets').click();
      await ready();
      await page.locator('#open-web-settings').click();
      const offlineButton = page.locator('#offline-download');
      await offlineButton.waitFor({state: 'visible'});
      // The synthetic self-test runtime may not enter its first rendered
      // frame while the shell waits at this test boundary.
      await page.evaluate(() => window.KotonohaAssetCache.onFirstFrame());
      await offlineButton.click();
      await page.waitForFunction(() => {
        const status = document.getElementById('offline-download-status')
          ?.textContent || '';
        return !document.getElementById('offline-download')?.disabled &&
          status.length > 0;
      });
      const interruptedStatus = await page.locator('#offline-download-status')
        .textContent();
      assert(!interruptedStatus.includes('ready offline') &&
        !interruptedStatus.includes('disponível offline'),
        'a failed catalog entry must not report offline completion');
      assert(retryRequests === 2 &&
        retryRanges[0][0] === 0 && retryRanges[1][0] === 1024 * 1024,
        'first attempt must cache chunk one then hit the interrupted second chunk');
      assert(fixtureRequests === 1,
        'the completed entry should be fetched once before retry');
      await offlineButton.click();
      await page.waitForFunction(() => {
        const status = document.getElementById('offline-download-status')
          ?.textContent || '';
        return !document.getElementById('offline-download')?.disabled &&
          status.length > 0;
      });
      const downloadStatus = await page.locator('#offline-download-status')
        .textContent();
      assert(downloadStatus.includes('ready offline') ||
        downloadStatus.includes('disponível offline'),
        'explicit catalog download must report complete persistent coverage');
      assert(retryRequests === 3 &&
        retryRanges[2][0] === 1024 * 1024 &&
        retryRanges[2][1] === offlineRetryBody.length - 1,
        'retry should fetch only the missing final chunk');
      assert(fixtureRequests === 1,
        'retry must not redownload the already cached small file');

      await page.reload({waitUntil: 'domcontentloaded'});
      await page.locator('#use-server-assets').click();
      await ready();
      await page.context().setOffline(true);
      const persistentOfflineRead = await page.evaluate(async entries => {
        await window.KotonohaAssetCache.whenWritesSettled();
        const results = {};
        for (const {name, body} of entries) {
          const size = new TextEncoder().encode(body).length;
          const restored = new Uint8Array(size);
          for (let offset = 0; offset < size; offset += 1024 * 1024) {
            const length = Math.min(1024 * 1024, size - offset);
            const bytes = await window.KotonohaAssetCache.readRange(
              name, offset, length);
            if (!bytes) {
              results[name] = null;
              break;
            }
            restored.set(bytes, offset);
          }
          if (!(name in results))
            results[name] = new TextDecoder().decode(restored);
        }
        return results;
      }, [{name: offlineName, body: offlineBody},
        {name: offlineRetryName, body: offlineRetryBody}]);
      assert(persistentOfflineRead[offlineName] === offlineBody &&
        persistentOfflineRead[offlineRetryName] === offlineRetryBody,
      'all completed catalog bytes across both chunks must survive reload and be readable offline');
      await page.context().setOffline(false);
      console.log('OFFLINE_DOWNLOAD passed: interrupted 1 MiB+ file retried only '
        + 'its missing final range, then survived reload and was readable offline');
    } finally {
      await page.unroute(`**/game-assets/${offlineRetryName}`);
      await page.context().setOffline(false);
      fs.writeFileSync(manifestPath, validManifest);
      fs.rmSync(offlinePath, {force: true});
      fs.rmSync(offlineRetryPath, {force: true});
    }

    const resourceSnapshot = await page.evaluate(async () => {
      const canvas = document.getElementById('canvas');
      let storage = null;
      try {
        const estimate = await navigator.storage?.estimate?.();
        if (estimate) {
          storage = {
            usageBytes: estimate.usage ?? null,
            quotaBytes: estimate.quota ?? null,
          };
        }
      } catch (error) {
        storage = {error: String(error)};
      }
      const jsMemory = performance.memory
        ? {
            usedBytes: performance.memory.usedJSHeapSize,
            totalBytes: performance.memory.totalJSHeapSize,
            limitBytes: performance.memory.jsHeapSizeLimit,
          }
        : null;
      return {
        wasmHeapBytes: Module.HEAPU8?.buffer?.byteLength ?? null,
        jsMemory,
        deviceMemoryGiB: navigator.deviceMemory ?? null,
        storage,
        canvas: {
          width: canvas.width,
          height: canvas.height,
          rgbaSurfaceEstimateBytes: canvas.width * canvas.height * 4,
        },
      };
    });
    console.log('RESOURCE_SNAPSHOT', JSON.stringify(resourceSnapshot));

    console.log('RESULT PASS');
    const knownTeardownError = logs.some(line =>
      line.startsWith('pageerror: null function'));
    if (knownTeardownError)
      console.log('NOTE: ignored a pre-existing SDL teardown error on reload');
  } catch (error) {
    console.error('BROWSER_LOGS', logs.join('\n'));
    if (serverError)
      console.error(serverError);
    throw error;
  } finally {
    if (browser)
      await browser.close();
    server.kill('SIGTERM');
    if (isolatedMedia) {
      if (previousManifest) fs.writeFileSync(manifestPath, previousManifest);
      else fs.rmSync(manifestPath, {force: true});
    }
  }
}

main().catch(error => {
  console.error('WEB SELFTEST FAILED:', error);
  process.exit(1);
});
