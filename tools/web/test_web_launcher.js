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
    {id: 'vsync', type: 'boolean', json: 'vsync', default: true}
  ]
};

assert.deepEqual(launcher.defaults(schema),
  {lxh: 'auto', aspect: 'auto', renderer: '', width: 1280, vsync: true},
  'defaults come from the schema');

assert.deepEqual(
  launcher.sanitize(schema, {lxh: 'off', width: 99999, vsync: 'yes',
    renderer: 'metal', injected: '--evil'}),
  {lxh: 'off', aspect: 'auto', renderer: '', width: 1280, vsync: true},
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
    vsync: false, lxh: 'off'}),
  {renderer: 'opengles2', width: 1920, vsync: false},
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

testMounts().then(testPrepare).then(() => {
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
    {lxh: 'off', aspect: 'auto', renderer: '', width: 1280, vsync: true},
    'stored values round-trip through sanitize');
  memory.set(launcher.storageKey(schema), '{broken');
  assert.deepEqual(launcher.loadStored(storage, schema),
    launcher.defaults(schema), 'corrupt storage falls back to defaults');
  console.log('WEB_LAUNCHER_OK');
}).catch(error => { console.error(error); process.exitCode = 1; });
