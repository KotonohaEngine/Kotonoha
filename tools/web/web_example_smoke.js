#!/usr/bin/env node
// Browser startup and input smoke for the bundled, copyright-safe example game.
// This is deliberately not a certificate for retail game playthrough parity.
'use strict';

const { spawn } = require('node:child_process');
const { createRequire } = require('node:module');
const path = require('node:path');
const fs = require('node:fs');
const { strict: assert } = require('node:assert');

const output = path.resolve(process.argv[2] || 'build-web/outputs/Kotonoha');
const port = Number(process.argv[3] || process.env.KOTONOHA_WEB_SMOKE_PORT || 8766);
const base = 'http://127.0.0.1:' + port;
const testWebGL = process.env.KOTONOHA_WEB_SMOKE_WEBGL === '1';

function playwright() {
  try { return require('playwright'); } catch (_) {
    const fromCwd = createRequire(path.join(process.cwd(), 'noop.js'));
    return fromCwd('playwright');
  }
}

const visitedNode = (page, id) => page.evaluate(async node =>
  Object.hasOwn((await window.KotonohaAssetCache.buildPreload()).nodes,
    'example | node ' + node), id);

async function activate(page, canvas, mode) {
  // Menu "New Game" is at design (640, 274). The canvas letterboxes 1280x720
  // into 960x640, so that point is CSS (480, 256).
  if (mode === 'touch') {
    await page.touchscreen.tap(480, 256);
  } else if (mode === 'keyboard') {
    await canvas.focus();
    await page.keyboard.press('Enter');
  } else if (mode === 'controller') {
    // Standard gamepad east face button is the engine's confirm control.
    await page.evaluate(() => window.__pressController(1, true));
    await page.waitForTimeout(120);
    await page.evaluate(() => window.__pressController(1, false));
  } else {
    await canvas.click({ position: {x: 480, y: 256} });
  }
  await page.waitForTimeout(950);
}

async function advanceToCamp(page, canvas, mode) {
  for (let attempt = 0; attempt < 8 && !await visitedNode(page, 0); ++attempt)
    await activate(page, canvas, mode);
  assert(await visitedNode(page, 0),
    'Example (' + mode + ') must reach the camp scene');
}

async function checkWebGLRecovery(page, canvas) {
  const visited = id => visitedNode(page, id);
  await advanceToCamp(page, canvas, 'keyboard');
  assert(!await visited(1), 'companion dialogue must not have played yet');

  const countTextPixels = async () => {
    const image = (await canvas.screenshot()).toString('base64');
    return page.evaluate(async data => {
      const bitmap = new Image();
      bitmap.src = 'data:image/png;base64,' + data;
      await bitmap.decode();
      const copy = document.createElement('canvas');
      copy.width = bitmap.width;
      copy.height = bitmap.height;
      const ctx = copy.getContext('2d');
      ctx.drawImage(bitmap, 0, 0);
      // Include the full authored viewport: the browser may letterbox it
      // inside a canvas whose CSS and drawable sizes differ.
      const pixels = ctx.getImageData(0, 0, copy.width, copy.height).data;
      let count = 0;
      for (let i = 0; i < pixels.length; i += 4)
        if (pixels[i] > 120 && pixels[i + 1] > 145 && pixels[i + 2] > 170)
          ++count;
      return count;
    }, image);
  };
  const before = await countTextPixels();
  assert(before > 300, `visible camp text before losing WebGL: ${before} pixels`);
  await canvas.evaluate(element => {
    const gl = element.getContext('webgl2') || element.getContext('webgl');
    const extension = gl?.getExtension('WEBGL_lose_context');
    if (!extension) throw new Error('WEBGL_lose_context unavailable');
    window.testWebGLState = {lost: false, restored: false};
    element.addEventListener('webglcontextlost', () => {
      window.testWebGLState.lost = true;
    }, {once: true});
    element.addEventListener('webglcontextrestored', () => {
      window.testWebGLState.restored = true;
    }, {once: true});
    window.testRestoreWebGL = () => extension.restoreContext();
    extension.loseContext();
  });
  await page.waitForFunction(() => window.testWebGLState?.lost);
  await page.waitForTimeout(250);
  const lost = await countTextPixels();
  await page.evaluate(() => window.testRestoreWebGL());
  await page.waitForFunction(() => window.testWebGLState?.restored,
    null, {timeout: 10000});
  let restored = 0;
  for (let frame = 0; frame < 10 && restored < before / 2; ++frame)
    restored = await countTextPixels();
  assert(!await visited(1), 'context recovery must preserve the current scene');
  for (let press = 0; press < 3 && !await visited(1); ++press)
    await canvas.click();
  const advanced = await visited(1);
  console.log('EXAMPLE_WEBGL', JSON.stringify({before, lost, restored, advanced}));
  assert(restored >= before / 2,
    'SDL texture text must reappear after the browser restores WebGL');
  assert(advanced, 'Example must advance to the companion dialogue after restore');
}

async function run() {
  assert(fs.existsSync(path.join(output, 'index.html')),
    'Example WASM output missing. Build the Kotonoha target.');
  const server = spawn('python3', [
    '-m', 'http.server', String(port), '--directory', output
  ], { stdio: 'ignore' });
  let browser;
  try {
    let online = false;
    for (let attempt = 0; attempt < 100; ++attempt) {
      try {
        const response = await fetch(base + '/index.html');
        if (response.ok) { online = true; break; }
      } catch (_) {}
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    assert(online, 'Example HTTP server did not start');
    browser = await playwright().chromium.launch({ headless: true });
    const modes = testWebGL ? ['keyboard']
      : ['mouse', 'touch', 'keyboard', 'controller'];
    for (const mode of modes) {
      const touch = mode === 'touch';
      const context = await browser.newContext({
        hasTouch: touch, isMobile: touch,
        viewport: {width: 960, height: 640}
      });
      const page = await context.newPage();
      const consoleErrors = [];
      page.on('console', message => {
        if (message.type() === 'error') consoleErrors.push(message.text());
        if (testWebGL && /WebGL renderer restored|Frame failed/.test(message.text()))
          console.log('EXAMPLE_WEBGL_RENDERER', message.text());
      });
      if (mode === 'controller') {
        await page.addInitScript(() => {
          const pad = {
            id: 'Kotonoha Test (STANDARD GAMEPAD Vendor: 054c Product: 09cc)',
            index: 0, connected: true, mapping: 'standard', timestamp: 0,
            axes: [0, 0, 0, 0],
            buttons: Array.from({length: 17}, () =>
              ({pressed: false, value: 0, touched: false}))
          };
          const pads = [pad];
          Object.defineProperty(navigator, 'getGamepads', {
            configurable: true, value: () => pads
          });
          window.__pressController = (button, down) => {
            pad.buttons[button].pressed = down;
            pad.buttons[button].value = down ? 1 : 0;
            pad.timestamp = performance.now();
          };
        });
      }
      const pageErrors = [];
      page.on('pageerror', error => pageErrors.push(error.message));
      await page.goto(base + '/index.html', { waitUntil: 'domcontentloaded' });
      // All ports require an explicit user choice; do not wait for the
      // removed 500ms auto-server timer.
      await page.locator('#use-server-assets').click();
      await page.waitForFunction(() => typeof Module !== 'undefined' &&
        !!document.getElementById('canvas') &&
        document.getElementById('canvas').width > 0,
        null, { timeout: 120000 });
      await page.locator('#loading-overlay')
        .waitFor({ state: 'detached', timeout: 120000 });
      const canvas = page.locator('#canvas');
      await advanceToCamp(page, canvas, mode);
      if (testWebGL) await checkWebGLRecovery(page, canvas);
      assert(pageErrors.length === 0,
        'Example (' + mode + ') JS exception: ' + pageErrors.join('; '));
      const state = await page.evaluate(() => ({
        width: document.getElementById('canvas').width,
        height: document.getElementById('canvas').height,
        abort: document.getElementById('loading-status')?.textContent || ''
      }));
      assert(state.width > 0 && state.height > 0,
        'Example canvas did not initialize');
      assert(!state.abort.startsWith('Erro fatal:'),
        'WASM abort reported during example startup');
      assert(!consoleErrors.some(text =>
        /\[Kotonoha\] (Game window created|Engine started)/.test(text)),
        'SDL informational logs must not be reported as browser errors');
      console.log('EXAMPLE_SMOKE', mode, JSON.stringify(state));
      await context.close();
    }
  } finally {
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
