#!/usr/bin/env node
// Browser startup and input flow for the bundled example game.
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

async function input(page, canvas, mode, [x, y],
                     key = 'Enter', button = 1) {
  if (mode === 'keyboard') {
    await canvas.focus();
    await page.keyboard.press(key);
  } else if (mode === 'controller') {
    await page.evaluate(index => window.__pressController(index, true), button);
    await page.waitForTimeout(120);
    await page.evaluate(index => window.__pressController(index, false), button);
    await page.waitForTimeout(120);
  } else {
    // The canvas backing store is the SDL window in device pixels while
    // boundingBox() is CSS pixels. Map design -> backing -> CSS instead of
    // assuming both are equal; on a 960x640 viewport the backing store is
    // still 1280x720, so letterboxing in CSS space would miss buttons.
    const box = await canvas.boundingBox();
    const backing = await canvas.evaluate(
      element => ({width: element.width, height: element.height}));
    const scale = Math.min(backing.width / 1280, backing.height / 720);
    const px = ((backing.width - 1280 * scale) / 2 + x * scale) *
      box.width / backing.width;
    const py = ((backing.height - 720 * scale) / 2 + y * scale) *
      box.height / backing.height;
    if (mode === 'touch')
      await page.touchscreen.tap(box.x + px, box.y + py);
    else
      await canvas.click({ position: {x: px, y: py} });
  }
}

async function advanceToCamp(page, canvas, mode) {
  for (let attempt = 0; attempt < 8 && !await visitedNode(page, 0); ++attempt) {
    await input(page, canvas, mode, [640, 274]);
    await page.waitForTimeout(950);
  }
  assert(await visitedNode(page, 0),
    'Example (' + mode + ') must reach the camp scene');
}

async function checkCampInput(page, canvas, mode) {
  await page.evaluate(() => {
    const enterScene = window.KotonohaSceneEntered;
    window.KotonohaSceneEntered = (node, oracle) => {
      window.testExampleNode = node;
      return enterScene(node, oracle);
    };
  });
  const trigger = (point, key, button) => input(page, canvas, mode, point, key, button);
  const waitForNode = id => page.waitForFunction(expected =>
    window.testExampleNode === expected, 'example | node ' + id, {timeout: 10000})
    .catch(cause => { throw new Error(`Example (${mode}) did not enter node ${id}`, {cause}); });
  const advanceTo = async id => {
    const reached = () => visitedNode(page, id);
    for (let attempt = 0; attempt < 6 && !await reached(); ++attempt) {
      await trigger([640, 350]);
      await page.waitForTimeout(150);
    }
    assert(await reached(), `Example (${mode}) must reach node ${id}`);
  };
  const directional = mode === 'keyboard' || mode === 'controller';
  const down = () => trigger([640, 274], 'ArrowDown', 13);

  await advanceTo(2); // Ask for a name.
  if (mode === 'keyboard') await page.keyboard.type('Alex');
  await trigger([500, 426]); // Accept the optional name.
  await waitForNode(3);

  const togglePause = point => trigger(point, 'Escape', 9);
  await togglePause([980, 528]);
  if (directional) for (let i = 0; i < 3; ++i) await down();
  await trigger([640, 384]); // Save...
  await trigger([500, 182]); // New save.
  await trigger([500, 426]); // Accept the default slot name.
  await page.waitForFunction(() =>
    Module.FS.readdir('/save').some(name => name.endsWith('.vn')),
    null, {timeout: 10000});
  const saved = await page.evaluate(() => {
    const file = Module.FS.readdir('/save').find(name => name.endsWith('.vn'));
    return Module.FS.readFile('/save/' + file, {encoding: 'utf8'});
  });
  assert.match(saved, /^KOTONOHA_SAVE 1\r?\n3 /, 'save must capture the greeting');
  assert.match(saved,
    mode === 'keyboard' ? /\\"Alex\\"/ : /\\"(Viajante|Traveler)\\"/);

  await togglePause([640, 222]); // Continue without advancing the story.
  await page.evaluate(() => new Promise(resolve =>
    requestAnimationFrame(() => requestAnimationFrame(resolve))));
  assert(!await visitedNode(page, 4), `Example (${mode}) must resume without click-through`);
  await advanceTo(4);
  if (directional) await down();
  await trigger([640, 272]); // Second equipment option: map.
  await waitForNode(8);
  assert(!await visitedNode(page, 7), `Example (${mode}) must not select the torch`);

  await togglePause([980, 528]);
  if (directional) await down(); // Pause menu remembers Save as its selection.
  await trigger([640, 438]); // Load...
  await trigger([500, 182]); // Restore the saved greeting.
  await waitForNode(3);
  return {choice: 'map', savedNode: 3, restoredNode: 3};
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
        viewport: testWebGL || mode === 'mouse'
          ? {width: 960, height: 640} : {width: 1280, height: 720}
      });
      const page = await context.newPage();
      const startupLogs = [];
      page.on('console', message => {
        if (/Game window created|Engine started/.test(message.text()))
          startupLogs.push(message.type());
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
      const controls = testWebGL ? null : await checkCampInput(page, canvas, mode);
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
      assert(startupLogs.length >= 2 && startupLogs.every(level => level === 'info'),
        'SDL startup logs must be reported as browser info');
      console.log('EXAMPLE_SMOKE', mode, JSON.stringify({...state, controls}));
      await context.close();
    }
  } finally {
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
}
run().catch(error => { console.error(error); process.exitCode = 1; });
