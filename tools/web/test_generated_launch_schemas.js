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
let exampleSchema = null;
let schoolDaysSchema = null;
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
  if (target === 'Kotonoha') exampleSchema = schema;
  if (target === 'SchoolDays') schoolDaysSchema = schema;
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
    await page.locator('#close-web-settings').click();

    // Observe the shell's actual pre-main boundary: launch preparation must
    // write the saved settings and add --config before SDL_AppInit can run.
    const handoffInstalled = await page.evaluate(settingsPath => {
      if (typeof Module.removeRunDependency !== 'function')
        return false;
      const remove = Module.removeRunDependency.bind(Module);
      Module.removeRunDependency = id => {
        if (id === 'choose_kotonoha_asset_source') {
          let settings = null;
          try {
            settings = JSON.parse(new TextDecoder().decode(
              Module.FS.readFile(settingsPath)));
          } catch (_) {}
          window.__kotonohaLaunchHandoff = {
            args: [...Module.arguments],
            settings
          };
        }
        return remove(id);
      };
      return true;
    }, exampleSchema.settingsPath);
    assert(handoffInstalled,
      'could not instrument the pre-main startup dependency');
    await page.locator('#use-server-assets').click();
    await page.waitForFunction(() =>
      !!window.__kotonohaLaunchHandoff, null, {timeout: 15000});
    const handoff = await page.evaluate(() => window.__kotonohaLaunchHandoff);
    assert(handoff.args.includes('--config') &&
      handoff.args[handoff.args.indexOf('--config') + 1] ===
        exampleSchema.settingsPath,
    'saved launcher options must add the generated config argument before main');
    assert.equal(handoff.settings.masterVolume, 0.4,
      'master volume must reach settings.json before main');
    assert.equal(handoff.settings.swapControllerAB, true,
      'controller preference must reach settings.json before main');
    assert.deepEqual(handoff.settings.vnTextColor, [66, 166, 232, 255],
      'VN text color must reach settings.json before main');
    console.log('WASM launch handoff: saved settings and --config reached '
      + 'the pre-main boundary');
    await page.waitForFunction(() => {
      try {
        return Math.abs(Module.ccall(
          'KotonohaWebTestAppliedMasterVolume', 'number', [], []) - 0.4) < 0.001 &&
          Math.abs(Module.ccall(
            'KotonohaWebTestLoadedMasterVolume', 'number', [], []) - 0.4) < 0.001;
      } catch (_) {
        return false;
      }
    }, null, {timeout: 15000});
    const appliedVolume = await page.evaluate(() =>
      Module.ccall('KotonohaWebTestAppliedMasterVolume', 'number', [], []));
    const loadedVolume = await page.evaluate(() =>
      Module.ccall('KotonohaWebTestLoadedMasterVolume', 'number', [], []));
    assert(Math.abs(appliedVolume - 0.4) < 0.001,
      `Example WASM AudioMixer must apply masterVolume=0.4; got ${appliedVolume}`);
    assert(Math.abs(loadedVolume - 0.4) < 0.001,
      `Example WASM Engine must load masterVolume=0.4; got ${loadedVolume}`);
    console.log('Example WASM runtime: settings loaded and master volume applied '
      + 'to its live AudioMixer');

    // Verify one per-port launcher option from the actual generated
    // School Days schema reaches argv before its runtime starts.
    const schoolPage = await browser.newPage();
    try {
      await schoolPage.goto(`http://127.0.0.1:${port}/SchoolDays/`,
        {waitUntil: 'domcontentloaded'});
      await schoolPage.locator('#open-web-settings').click();
      const schoolVolume = schoolPage.locator(
        '#launch-options fieldset input[type="range"]').first();
      await schoolVolume.waitFor({state: 'visible'});
      await schoolVolume.evaluate(element => {
        element.value = '0.3';
        element.dispatchEvent(new Event('change', {bubbles: true}));
      });
      const lxh = schoolPage.locator('#launch-options fieldset select').first();
      await lxh.waitFor({state: 'visible'});
      await lxh.selectOption('on');
      await schoolPage.locator('#close-web-settings').click();
      const schoolHook = await schoolPage.evaluate(settingsPath => {
        if (typeof Module.removeRunDependency !== 'function')
          return false;
        const remove = Module.removeRunDependency.bind(Module);
        Module.removeRunDependency = id => {
          if (id === 'choose_kotonoha_asset_source') {
            let settings = null;
            try {
              settings = JSON.parse(new TextDecoder().decode(
                Module.FS.readFile(settingsPath)));
            } catch (_) {}
            window.__schoolDaysLaunchHandoff = {
              args: [...Module.arguments], settings
            };
          }
          return remove(id);
        };
        return true;
      }, schoolDaysSchema.settingsPath);
      assert(schoolHook, 'could not instrument School Days pre-main boundary');
      await schoolPage.locator('#use-server-assets').click();
      await schoolPage.waitForFunction(() =>
        !!window.__schoolDaysLaunchHandoff, null, {timeout: 15000});
      const schoolHandoff = await schoolPage.evaluate(
        () => window.__schoolDaysLaunchHandoff);
      assert(schoolHandoff.args.includes('--lxh') &&
        !schoolHandoff.args.includes('--no-lxh'),
      'School Days web LxH selection must reach argv before main');
      assert.equal(schoolHandoff.settings.masterVolume, 0.3,
        'School Days shared volume setting must reach settings.json before main');
      console.log('School Days launch option: --lxh reached the pre-main '
        + 'boundary; shared master volume reached settings.json');
    } finally {
      await schoolPage.close();
    }
  } finally {
    if (browser) await browser.close();
    server.kill();
  }
})().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
