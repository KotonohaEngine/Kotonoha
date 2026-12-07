#!/usr/bin/env node
// Pure launch-schema tests for the web form. No browser or Wasm needed.
'use strict';

const assert = require('node:assert/strict');
const launcher = require('../../lib/web/KotonohaWebLauncher.js');

const schema = {
  version: 1,
  game: 'synthetic',
  source: {id: 'source', arg: '--game', defaultPath: '/game-assets'},
  settingsPath: '/save/synthetic/settings.json',
  files: [
    {id: 'route', arg: '--route', type: 'file'},
    {id: 'translation', arg: '--translation', type: 'file'}
  ],
  options: [
    {id: 'lxh', values: ['auto', 'on', 'off'],
     args: {on: ['--lxh'], off: ['--no-lxh']}},
    {id: 'aspect', values: ['auto', 'wide'], args: {wide: ['--wide']}}
  ],
  settings: [
    {id: 'renderer', type: 'select', json: 'renderer',
      values: ['', 'software', 'opengles2'], default: ''},
    {id: 'width', type: 'number', json: 'width', min: 320, max: 7680,
      default: 1280},
    {id: 'vsync', type: 'boolean', json: 'vsync', default: true},
    {id: 'swapControllerAB', type: 'boolean', json: 'swapControllerAB',
      default: false},
    {id: 'font', type: 'color', json: 'vnTextColor', default: '#ffffff'}
  ]
};

assert.deepEqual(launcher.defaults(schema),
  {lxh: 'auto', aspect: 'auto', renderer: '', width: 1280, vsync: true,
    swapControllerAB: false, font: '#ffffff'},
  'defaults come from the schema');

assert.deepEqual(
  launcher.sanitize(schema, {lxh: 'off', width: 99999, vsync: 'yes',
    renderer: 'metal', swapControllerAB: true, injected: '--evil'}),
  {lxh: 'off', aspect: 'auto', renderer: '', width: 1280, vsync: true,
    swapControllerAB: true, font: '#ffffff'},
  'out-of-range, wrong-typed and unknown values fall back to defaults');
assert.deepEqual(launcher.sanitize(schema, null), launcher.defaults(schema),
  'missing storage keeps the defaults');

assert.deepEqual(
  launcher.argumentsFor(schema, {lxh: 'off', aspect: 'wide'},
    {route: '/launch/route.ktnroute'}),
  ['--game', '/game-assets', '--route', '/launch/route.ktnroute',
   '--no-lxh', '--wide'],
  'arguments use mounted paths and option mappings');
assert.deepEqual(
  launcher.argumentsFor(schema, {lxh: 'auto'},
    {source: '/game-assets/SchoolDays', translation: '/launch/t.json'}),
  ['--game', '/game-assets/SchoolDays', '--translation', '/launch/t.json'],
  'the mounted source overrides the default path and "auto" adds no flag');
assert.deepEqual(launcher.argumentsFor(schema, {}, {}),
  ['--game', '/game-assets'], 'no mounted file means no file flag');

assert.deepEqual(
  launcher.settingsPatch(schema, {renderer: 'opengles2', width: 1920,
    vsync: false, swapControllerAB: true, font: '#42a6e8', lxh: 'off'}),
  {renderer: 'opengles2', width: 1920, vsync: false,
    swapControllerAB: true, vnTextColor: [66, 166, 232, 255]},
  'only schema-declared settings keys are exported');
assert.deepEqual(
  launcher.settingsPatch(schema, {width: 100000, renderer: 'metal'}),
  {},
  'invalid settings are not exported');

assert.equal(launcher.storageKey(schema), 'kotonoha-launch:synthetic',
  'storage is namespaced per game');

assert.deepEqual(launcher.argumentsFor({}, undefined, undefined), [],
  'a missing schema is harmless');
assert.deepEqual(launcher.settingsPatch(undefined, undefined), {},
  'a missing schema exports no settings');

async function testMounts() {
  const written = new Map();
  const module = {FS: {
    mkdirTree(path) { written.set(path, 'dir'); },
    writeFile(path, bytes) { written.set(path, bytes); }
  }};
  const mounted = await launcher.mountFiles(module, schema, {
    route: {name: 'My Route.KTRF', arrayBuffer: async () =>
      Uint8Array.from([1, 2, 3]).buffer},
    translation: {name: 'pt-BR.json', arrayBuffer: async () =>
      Uint8Array.from([4]).buffer},
    ignored: {name: 'not-in-schema.json', arrayBuffer: async () =>
      new ArrayBuffer(1)}
  });
  assert.deepEqual(mounted, {
    route: '/launch/synthetic/route.KTRF',
    translation: '/launch/synthetic/translation.json'
  }, 'mount paths use schema ids and the picked extension');
  assert.deepEqual([...written.get('/launch/synthetic/route.KTRF')],
    [1, 2, 3], 'picked bytes reach the virtual filesystem');
  assert(!written.has('/launch/synthetic/ignored.json'),
    'files without a schema entry are never mounted');
  assert.deepEqual(await launcher.mountFiles(null, schema, {}), {},
    'a missing Module.FS is harmless');
}

async function testPrepare() {
  const written = new Map();
  const module = {
    arguments: [],
    FS: {
      mkdirTree() {},
      readFile(path) {
        if (path !== '/save/synthetic/settings.json') throw new Error('missing');
        return new TextEncoder().encode('{"volume":3,"renderer":"webgl"}');
      },
      writeFile(path, bytes) { written.set(path, new TextDecoder().decode(bytes)); }
    }
  };
  const argumentsRef = module.arguments;
  const result = await launcher.prepare(module, schema, {
    values: {lxh: 'off', aspect: 'wide', renderer: 'opengles2', width: 1920,
      vsync: false},
    files: {}
  });
  assert.equal(module.arguments, argumentsRef,
    'prepare mutates the arguments array instead of replacing it');
  assert.deepEqual(module.arguments,
    ['--game', '/game-assets', '--no-lxh', '--wide', '--config',
     '/save/synthetic/settings.json'],
    'prepared arguments reach the live Module arguments');
  assert.deepEqual(result.settings,
    {renderer: 'opengles2', width: 1920, vsync: false},
    'prepared settings are reported to the caller');
  assert.deepEqual(JSON.parse(written.get('/save/synthetic/settings.json')),
    {volume: 3, renderer: 'opengles2', width: 1920, vsync: false},
    'settings are merged into the existing file');

  const isolated = {arguments: ['--game', '/custom',
    '--config', '/save/isolated.json'], FS: {
    mkdirTree() {},
    writeFile() { throw new Error('must not write'); },
    readFile() { throw new Error('must not read'); }
  }};
  await launcher.prepare(isolated, schema, {values: {lxh: 'off'}, files: {}});
  assert.deepEqual(isolated.arguments, ['--game', '/custom',
    '--config', '/save/isolated.json', '--no-lxh'],
    'existing flags are not duplicated and a caller config is respected');

  const noArguments = await launcher.prepare({}, schema, {values: {}, files: {}});
  assert.deepEqual(noArguments, {args: [], settings: {}},
    'a Module without arguments is left untouched');
}

async function testFormIntegration() {
  class Element {
    constructor(tag) {
      this.tagName = tag;
      this.children = [];
      this.listeners = {};
      this.files = [];
    }
    appendChild(child) { this.children.push(child); return child; }
    addEventListener(type, callback) { this.listeners[type] = callback; }
    dispatch(type) { this.listeners[type]?.(); }
  }
  const document = {createElement: tag => new Element(tag)};
  const container = new Element('section');
  const stored = new Map();
  const storage = {
    getItem: key => stored.get(key) ?? null,
    setItem: (key, value) => stored.set(key, value)
  };
  const state = launcher.createForm(container, schema, document, storage);
  assert.equal(container.children.length, 1, 'form renders into the boot card');
  const fieldset = container.children[0];
  assert.equal(fieldset.children[0].textContent, 'Launch options');
  const controls = new Map(fieldset.children.slice(1).map(label =>
    [label.children[0].tagName === 'input' &&
      label.children[0].type === 'file' ? label.textContent :
      label.textContent, label.children[0]]));

  controls.get('lxh').value = 'off';
  controls.get('lxh').dispatch('change');
  controls.get('renderer').value = 'software';
  controls.get('renderer').dispatch('change');
  controls.get('width').value = '1600';
  controls.get('width').dispatch('change');
  controls.get('vsync').checked = false;
  controls.get('vsync').dispatch('change');
  controls.get('swapControllerAB').checked = true;
  controls.get('swapControllerAB').dispatch('change');
  controls.get('font').value = '#42a6e8';
  controls.get('font').dispatch('change');
  controls.get('route').files = [{name: 'route.ktnroute',
    arrayBuffer: async () => Uint8Array.from([7, 8]).buffer}];
  controls.get('route').dispatch('change');

  assert.equal(state.values.lxh, 'off');
  assert.equal(state.values.renderer, 'software');
  assert.equal(state.values.width, 1600);
  assert.equal(state.values.vsync, false);
  assert.equal(state.values.swapControllerAB, true);
  assert.equal(state.values.font, '#42a6e8');
  assert.equal(state.files.route.name, 'route.ktnroute');
  const reloaded = launcher.createForm(new Element('section'), schema,
    document, storage);
  assert.equal(reloaded.values.width, 1600,
    'interactive edits persist and reload before next boot');
  assert.equal(reloaded.values.vsync, false);
  assert.equal(reloaded.values.swapControllerAB, true);
  assert.equal(reloaded.values.font, '#42a6e8');
  assert.equal(reloaded.values.lxh, 'off');
  const writes = new Map();
  const module = {arguments: [], FS: {
    mkdirTree() {},
    writeFile(path, bytes) { writes.set(path, bytes); }
  }};
  await launcher.prepare(module, schema, state);
  assert(module.arguments.includes('--no-lxh'));
  assert(module.arguments.includes('/launch/synthetic/route.ktnroute'));
  assert.deepEqual(JSON.parse(new TextDecoder().decode(
    writes.get(schema.settingsPath))),
    {renderer: 'software', width: 1600, vsync: false,
      swapControllerAB: true, vnTextColor: [66, 166, 232, 255]},
    'interactive settings and picked files reach the launch preparation path');
}

testMounts().then(testPrepare).then(testFormIntegration).then(() => {
  assert.deepEqual(launcher.mergeSettings({renderer: 'webgl', volume: 3},
    {renderer: 'opengles2'}), {renderer: 'opengles2', volume: 3},
  'settings merge keeps unknown existing keys');
  assert.deepEqual(launcher.mergeSettings(null, null), {});
  const memory = new Map();
  const storage = {
    getItem: key => memory.get(key) ?? null,
    setItem: (key, value) => memory.set(key, value)
  };
  launcher.saveStored(storage, schema, {lxh: 'off', width: 99999});
  assert.deepEqual(launcher.loadStored(storage, schema),
  {lxh: 'off', aspect: 'auto', renderer: '', width: 1280, vsync: true,
      swapControllerAB: false, font: '#ffffff'},
    'stored values round-trip through sanitize');
  memory.set(launcher.storageKey(schema), '{broken');
  assert.deepEqual(launcher.loadStored(storage, schema),
    launcher.defaults(schema), 'corrupt storage falls back to defaults');
  console.log('WEB_LAUNCHER_OK');
}).catch(error => { console.error(error); process.exitCode = 1; });
