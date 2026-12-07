#!/usr/bin/env node
// Validate generated per-port WASM launch schemas and exercise one real shell.
'use strict';

const assert = require('node:assert/strict');
const {spawn} = require('node:child_process');
const {createRequire} = require('node:module');
const fs = require('node:fs');
const path = require('node:path');

function loadChromium() {
  try { return require('playwright').chromium; } catch (_) {
    return createRequire(path.join(process.cwd(), 'noop.js'))('playwright').chromium;
  }
}

const output = path.resolve(process.argv[2] ||
  'out/build/wasm-vcpkg/outputs');
const port = Number(process.argv[3] || 8785);
const ports = [
  ['example', 'Kotonoha'], ['amagami', 'Amagami'],
  ['zero-no-tsukaima', 'ZeroNoTsukaima'],
  ['snow-radish-vacation', 'SnowRadish'],
  ['summer-radish-vacation', 'SummerRadish'], ['meo', 'MEO'],
  ['doki-doki-literature-club', 'DokiDoki'],
  ['katawa-shoujo', 'KatawaShoujo'],
  ['school-days', 'SchoolDays'], ['reallive', 'RealLive'],
  ['kirikiri', 'Kirikiri'], ['luca-system', 'LucaSystem'],
  ['pmail', 'Pmail'], ['ponscripter', 'PonscripterGame'],
  ['n2system', 'N2SystemGame'], ['artemis', 'ArtemisGame']
];
const shared = ['vsync', 'masterVolume', 'masterMuted',
  'swapControllerAB', 'vnTextSpeed', 'vnTextInstant',
  'vnTextColorOverride', 'vnTextColor', 'vnSpeakerColor'];

const enabledPorts = [];
for (const [slug, target] of ports) {
  const htmlPath = path.join(output, target, 'index.html');
  if (!fs.existsSync(htmlPath)) {
    console.log(`${slug}: not enabled in this WASM build`);
    continue;
  }
  const html = fs.readFileSync(htmlPath, 'utf8');
  const match = html.match(
    /<meta id="kotonoha-launch-schema"[^>]*content='([\s\S]*?)'>/);
  assert(match, `${target}: launch schema metadata is missing`);
  const schema = JSON.parse(match[1]);
  assert.equal(schema.game, slug, `${target}: schema game id mismatch`);
  const keys = (schema.settings || []).map(setting => setting.json);
  for (const key of shared)
    assert(keys.includes(key), `${target}: shared Engine setting missing: ${key}`);
  const totalFields = keys.length + (schema.options || []).length;
  if (slug === 'school-days')
    assert((schema.options || []).some(option => option.id === 'lxh'),
      'School Days custom launch option was lost');
  enabledPorts.push(target);
  console.log(`${slug}: generated schema OK (${totalFields} fields)`);
}
assert(enabledPorts.length > 0, 'no generated WASM target was found');
console.log(`Generated launch schema coverage: ${enabledPorts.length}/${ports.length} enabled/known targets`);

if (process.argv.includes('--static-only')) {
  console.log('Browser options test skipped (--static-only).');
  process.exit(0);
}

const chromium = loadChromium();

const server = spawn('python3', [
  path.join(__dirname, 'serve_web.py'), '--root', output, '--port', String(port)
], {stdio: 'ignore'});
let browser;
(async () => {
  try {
    let response;
    for (let attempt = 0; attempt < 80; ++attempt) {
      try {
        response = await fetch(`http://127.0.0.1:${port}/Kotonoha/`);
        if (response.ok) break;
      } catch (_) {}
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    assert(response?.ok, 'WASM output server did not become ready');
    browser = await chromium.launch({headless: true});
    const page = await browser.newPage();
    await page.goto(`http://127.0.0.1:${port}/Kotonoha/`,
      {waitUntil: 'domcontentloaded'});
    await page.locator('#open-web-settings').click();
    const options = page.locator('#launch-options');
    await options.waitFor({state: 'visible', timeout: 15000});
    const volume = options.locator('fieldset input[type="range"]');
    assert.equal(await volume.count(), 1, 'shared volume control is rendered');
    await volume.evaluate(element => {
      element.value = '0.4';
      element.dispatchEvent(new Event('change', {bubbles: true}));
    });
    const swapButtons = options.locator(
      'fieldset input[type="checkbox"]').nth(2);
    await swapButtons.check();
    const fontColor = options.locator('fieldset input[type="color"]').first();
    await fontColor.evaluate(element => {
      element.value = '#42a6e8';
      element.dispatchEvent(new Event('change', {bubbles: true}));
    });
    const stored = await page.evaluate(() =>
      JSON.parse(localStorage.getItem('kotonoha-launch:example') || '{}'));
    assert.equal(stored.masterVolume, 0.4,
      'interactive volume change is written to browser storage');
    assert.equal(stored.swapControllerAB, true,
      'controller A/B preference is written to browser storage');
    assert.equal(stored.vnTextColor, '#42a6e8',
      'font color preference is written to browser storage');
    await page.reload({waitUntil: 'domcontentloaded'});
    await page.locator('#open-web-settings').click();
    await page.locator('#launch-options').waitFor({state: 'visible'});
    const restored = await page.locator(
      '#launch-options fieldset input[type="range"]').inputValue();
    assert.equal(restored, '0.4',
      'launch settings survive a browser reload');
    assert.equal(await page.locator(
      '#launch-options fieldset input[type="checkbox"]').nth(2).isChecked(),
      true, 'controller preference survives a browser reload');
    assert.equal(await page.locator(
      '#launch-options fieldset input[type="color"]').first().inputValue(),
      '#42a6e8', 'font color survives a browser reload');
    console.log('WASM browser options: rendered and persisted across reload');
  } finally {
    if (browser) await browser.close();
    server.kill();
  }
})().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
