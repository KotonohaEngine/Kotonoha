#!/usr/bin/env node
// Exercise Wasm script prediction with synthetic choices and HTTP Range assets.
'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { spawn } = require('node:child_process');
const { createRequire } = require('node:module');

const output = path.resolve(process.argv[2] || 'build-web/outputs/ArtemisGame');
const target = process.argv[4] || path.basename(output);
const port = Number(process.argv[3] || 8776);
const base = `http://127.0.0.1:${port}`;
const example = target === 'Kotonoha';
const storyInput = process.env.KOTONOHA_WEB_STORY_INPUT ||
  (example ? 'mouse' : 'keyboard');
assert(['keyboard', 'mouse', 'touch'].includes(storyInput),
  'KOTONOHA_WEB_STORY_INPUT must be keyboard, mouse, or touch');
const mobileViewport = process.env.KOTONOHA_WEB_MOBILE_VIEWPORT === '1';
const realLive = target === 'RealLive';
const nss = target === 'N2SystemGame';
const nitro = nss && process.env.KOTONOHA_WEB_N2_NITRO_TEST === '1';
const nitroFailPredictionOnce =
  nitro && process.env.KOTONOHA_WEB_NITRO_FAIL_PREDICTION_ONCE === '1';
const adv = target === 'SnowRadish';
const retrySelectedRoute = target === 'PonscripterGame' &&
  process.env.KOTONOHA_WEB_FAIL_SELECTED_ROUTE_ONCE === '1';
const pmail = target === 'Pmail';
const dat = adv || pmail;
const summer = target === 'SummerRadish';
const meo = target === 'MEO';
const cmp = summer || meo;
const amagami = target === 'Amagami'
  ? require('./amagami_story_fixture').create() : null;
const zero = target === 'ZeroNoTsukaima'
  ? require('./zero_story_fixture').create() : null;
const luca = target === 'LucaSystem'
  ? require('./luca_story_fixture').create() : null;
const ps2 = amagami || zero;
const bitmapSize = 54 + 8 * 8 * 3;
const school = target === 'SchoolDays'
  ? require('./school_days_story_fixture').create(bitmap(16, 232, 64),
    bitmap(32, 16, 232)) : null;
const indexedRange = ps2 || luca || school;
const archived = dat || cmp || Boolean(indexedRange);
const shared = example ? 'example/route-shared.bmp'
  : realLive ? 'G00/Shared.g00' : 'image/bg/shared.bmp';
const left = example ? 'example/cave-only.bmp'
  : realLive ? 'G00/Left.g00' : 'image/fg/left.bmp';
const right = example ? 'example/mountain-only.bmp'
  : realLive ? 'G00/Right.g00' : 'image/fg/right.bmp';

function bitmap(red, green, blue) {
  // An 8×8 24-bit BMP has no row padding.
  const image = Buffer.alloc(bitmapSize);
  image.write('BM');
  image.writeUInt32LE(image.length, 2);
  image.writeUInt32LE(54, 10);
  image.writeUInt32LE(40, 14);
  image.writeInt32LE(8, 18);
  image.writeInt32LE(8, 22);
  image.writeUInt16LE(1, 26);
  image.writeUInt16LE(24, 28);
  image.fill(Buffer.from([blue, green, red]), 54);
  return image;
}

function syntheticNitroPak() {
  const zlib = require('node:zlib');
  const unselected = Buffer.alloc(2 * 1024 * 1024);
  let randomState = 0x12345678;
  for (let i = 0; i < unselected.length; ++i) {
    randomState ^= randomState << 13;
    randomState ^= randomState >>> 17;
    randomState ^= randomState << 5;
    unselected[i] = randomState & 0xff;
  }
  const specs = [
    ['script/main.nps', Buffer.from(`
<BACKGROUND SRC="opening">
<WAIT TIME="30">
<BACKGROUND SRC="fixture">
<CHOICE HREF="#left" TEXT="Prologue"></A>
<CHOICE HREF="#right" TEXT="Manual"></A>
<MARKER NAME="#left">
  Synthetic left path.
<MARKER NAME="#right">
  Synthetic right path.
`)],
    ['cg/title/opening.png', bitmap(250, 250, 250)],
    ['cg/title/fixture.png', bitmap(16, 232, 64)],
    ['unused/unselected.bin', unselected]
  ];
  const data = [];
  const records = specs.map(([name, payload], index) => {
    const packed = zlib.deflateSync(payload);
    const offset = data.reduce((size, bytes) => size + bytes.length, 0);
    data.push(packed);
    const keyBytes = Buffer.from([0x41, 0x42, 0x43, 0x44]
      .map(value => (value + index * 4) & 0xff));
    return {name, size: payload.length, packed: packed.length, offset, keyBytes};
  });
  const table = [];
  let position = 0;
  const put32 = (buffer, value) => {
    const out = Buffer.alloc(4);
    out.writeUInt32LE(value >>> 0);
    buffer.push(out);
  };
  for (const record of records) {
    const name = Buffer.from(record.name);
    position += 4 + name.length + 20;
    const key = record.keyBytes.readUInt32LE();
    put32(table, name.length);
    table.push(name);
    for (const field of [record.offset, record.size, position, 1, record.packed])
      put32(table, field ^ key);
  }
  const compressedTable = zlib.deflateSync(Buffer.concat(table));
  const header = Buffer.alloc(276);
  header.writeUInt32LE(3, 0);
  Buffer.from('Kotonoha synthetic N2 title').copy(header, 4);
  header.writeUInt32LE(100, 260);
  header.writeUInt32LE(0x12345678, 264);
  header.writeUInt32LE(0x9abcdef0, 268);
  header.writeUInt32LE(compressedTable.length, 272);
  const dataOffset = header.length + compressedTable.length;
  return {
    bytes: Buffer.concat([header, compressedTable, ...data]),
    ranges: Object.fromEntries(records.map(record => [
      record.name,
      [dataOffset + record.offset, record.packed]
    ]))
  };
}

function g00(red, green, blue) {
  // Type 0 uses BGR pixels, stored here as eight literal groups of eight.
  const image = Buffer.alloc(13 + 8 * (1 + 8 * 3));
  image.writeUInt16LE(8, 1);
  image.writeUInt16LE(8, 3);
  image.writeUInt32LE(image.length - 5, 5);
  image.writeUInt32LE(8 * 8 * 4, 9);
  const pixel = Buffer.from([blue, green, red]);
  for (let start = 13; start < image.length; start += 25) {
    image[start] = 0xff;
    image.fill(pixel, start + 1, start + 25);
  }
  return image;
}

function realLiveStory() {
  // An authored SEEN0000: text pause, choice, and goto_on($store).
  const integer = value => {
    const bytes = Buffer.from([0x24, 0xff, 0, 0, 0, 0]);
    bytes.writeInt32LE(value, 2);
    return bytes;
  };
  const opcode = (type, module, number, argc, overload = 0) =>
    Buffer.from([0x23, type, module, number & 0xff, number >> 8,
      argc, 0, overload]);
  const call = (module, number, overload, args) => Buffer.concat([
    opcode(1, module, number, args.length, overload),
    ...args.flatMap((arg, i) => [Buffer.from(i ? ',' : '('),
      typeof arg === 'number' ? integer(arg) : Buffer.from(`"${arg}"`)]),
    Buffer.from(')')
  ]);
  const pause = opcode(0, 3, 1, 0);
  const branch = (object, text) => Buffer.concat([
    call(40, 100, 0, ['Shared', 0]),
    call(71, 1000, 2, [0, object, 1, 24, 24]),
    Buffer.from(`"${text}"`), pause,
    opcode(0, 1, 10, 0), Buffer.from([0])
  ]);
  const leftBranch = branch('Left', 'You picked left.');
  const rightBranch = branch('Right', 'You picked right.');
  const intro = Buffer.concat([
    Buffer.from('@\0\0"Pick a trail."'), pause,
    opcode(0, 2, 1, 2), Buffer.from('{\n\0\0"Left"\n\0\0"Right"\n\0\0}')
  ]);
  const dispatch = Buffer.concat([
    opcode(0, 1, 3, 2), Buffer.from([0x24, 0xc8, 0x7b]),
    Buffer.alloc(8), Buffer.from('}')
  ]);
  const leftOffset = intro.length + dispatch.length;
  dispatch.writeUInt32LE(leftOffset, 11);
  dispatch.writeUInt32LE(leftOffset + leftBranch.length, 15);
  const bytecode = Buffer.concat([intro, dispatch, leftBranch, rightBranch]);

  // Use the shared format mask to encode literal-only groups of eight bytes.
  const codec = fs.readFileSync(path.join(__dirname, '../../modules/formats',
    'data/rlcompression/include/RealLive/Compression.hpp'), 'utf8');
  const mask = codec.split('kXorMask[256] = {')[1].split('};')[0]
    .match(/0x[0-9a-f]+/gi).map(byte => Number(byte));
  assert.equal(mask.length, 256);
  const compressed = Array(8).fill(0);
  const emit = byte => compressed.push(byte ^ mask[compressed.length % 256]);
  for (let start = 0; start < bytecode.length; start += 8) {
    emit(0xff);
    bytecode.subarray(start, start + 8).forEach(emit);
  }
  const table = Buffer.alloc(80000);
  const header = Buffer.alloc(0x1d0 + 4);
  table.writeUInt32LE(table.length, 0);
  table.writeUInt32LE(header.length + compressed.length, 4);
  header.writeUInt32LE(0x1d0, 0);
  header.writeUInt32LE(10002, 4);
  header.writeUInt32LE(0x1d0, 8);
  header.writeUInt32LE(1, 0x0c);
  header.writeUInt32LE(header.length, 0x20);
  header.writeUInt32LE(bytecode.length, 0x24);
  header.writeUInt32LE(compressed.length, 0x28);
  header.writeUInt32LE(1000000, 0x1d0); // Entrypoint zero.
  return Buffer.concat([table, header, Buffer.from(compressed)]);
}

function advPack(entries) {
  const directory = Buffer.alloc(entries.length * 80);
  let offset = 0;
  for (const [index, [name, data]] of entries.entries()) {
    const record = index * 80;
    directory.write(name, record + 4, 64);
    directory.writeUInt32LE(offset, record + 68);
    directory.writeUInt32LE(data.length, record + 72);
    directory.writeUInt32LE(data.length, record + 76);
    offset += data.length;
  }
  const encoded = [];
  for (let at = 0; at < directory.length; at += 8) {
    encoded.push(Buffer.from([0]), directory.subarray(at, at + 8));
  }
  const packed = Buffer.concat(encoded);
  const footer = Buffer.alloc(12);
  footer.writeUInt32LE((packed.length ^ 0xf0f0f0f0) >>> 0, 0);
  footer.writeUInt32LE((directory.length ^ 0xf0f0f0f0) >>> 0, 4);
  return Buffer.concat([...entries.map(([, data]) => data), packed, footer]);
}

function advObject(id, names, words) {
  const strings = names.map(name => Buffer.from(name));
  const table = Buffer.alloc(6 + names.length * 6);
  let offset = table.length;
  table.writeUInt16LE(names.length, 4);
  for (const [index, bytes] of strings.entries()) {
    table.writeUInt32LE(offset, 6 + index * 6);
    table.writeUInt16LE(bytes.length, 10 + index * 6);
    offset += bytes.length;
  }
  table.writeUInt32LE(offset);
  const code = Buffer.alloc(8 + words.length * 4);
  code.writeUInt32LE(4); // Empty user-function table.
  words.forEach((word, index) => code.writeUInt32LE(word, 4 + index * 4));
  code.writeUInt16LE(id, code.length - 4);
  return Buffer.concat([table, ...strings, code]);
}

function compressedEvd(red, green, blue) {
  return Buffer.from([3, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0,
    0xc0, blue, green, red, 0xbe]);
}

function advStory() {
  // Wait for a click, show a green image, then wait again. The final image
  // lies beyond a jump and must not be speculated from the first wait.
  const wait = 0x05042000;
  const entry = advObject(3, ['shared', 'unresolved'], [
    wait, 0x11800000, 0x20000000, 0x05043001, wait,
    0x01100000, 0x11800001, 0x20000000, 0x05043001, 0
  ]);
  const sharedBytes = compressedEvd(16, 232, 64);
  const otherBytes = compressedEvd(32, 16, 232);
  return [
    ['SCRIPT.DAT', advPack([
      ['sub.obj', advObject(1, [], [0])], ['lib.obj', advObject(2, [], [0])],
      ['start.obj', entry]
    ])],
    ['GRAPHIC.DAT', advPack([
      ['shared.evd', sharedBytes], ['unresolved.evd', otherBytes]
    ])]
  ];
}

function pmailObject(id, names, words) {
  // PMAIL uses 16-bit string descriptors, unlike the ADV3 script object.
  const strings = names.map(name => Buffer.from(name));
  const table = Buffer.alloc(4 + 4 * strings.length);
  table.writeUInt16LE(strings.length, 2);
  let offset = table.length;
  for (const [index, bytes] of strings.entries()) {
    table.writeUInt16LE(offset, 4 + index * 4);
    table.writeUInt16LE(bytes.length, 6 + index * 4);
    offset += bytes.length;
  }
  table.writeUInt16LE(offset);
  const code = Buffer.alloc(8 + words.length * 4);
  code.writeUInt32LE(4);
  words.forEach((word, index) => code.writeUInt32LE(word, 4 + index * 4));
  code.writeUInt16LE(id, code.length - 4);
  return Buffer.concat([table, ...strings, code]);
}

function pmailStory() {
  const wait = ms => [0x11030000 | ms, 0x20000000, 0x05042101, 0x21030001];
  const graphic = index => [0x11800000 | index, 0x20000000, 0x05043001, 0x21030001];
  const start = pmailObject(2, ['shared', 'unresolved'], [
    ...wait(1000), ...wait(2600), ...graphic(0), ...wait(8000),
    0x01100004, ...graphic(1), 0
  ]);
  return [
    ['SCRIPT.DAT', advPack([
      ['pmail.obj', pmailObject(1, [], [0])], ['start.obj', start]
    ])],
    ['GRAPHIC.DAT', advPack([
      ['shared.CRGB', compressedEvd(16, 232, 64)],
      ['unresolved.CRGB', compressedEvd(32, 16, 232)]
    ])]
  ];
}

function cmpLiterals(data) {
  const length = Buffer.alloc(4);
  length.writeUInt32LE(data.length);
  const blocks = [length];
  for (let at = 0; at < data.length; at += 128) {
    const block = data.subarray(at, at + 128);
    blocks.push(Buffer.from([block.length - 1]), block);
  }
  return Buffer.concat(blocks);
}

function cmpPack(entries = []) {
  const records = [];
  let offset = 0;
  for (const [name, data, compressed] of entries) {
    const record = Buffer.alloc(10 + name.length * 2);
    record.writeUInt32LE(offset);
    record[4] = name.length;
    record[5] = Number(Boolean(compressed));
    record.write(name, 10, 'utf16le');
    records.push(record);
    offset += data.length;
  }
  const footer = Buffer.alloc(8);
  footer.write('PACK');
  footer.writeUInt32LE(offset, 4);
  const sentinel = Buffer.alloc(10);
  sentinel.writeUInt32LE(offset);
  return Buffer.concat([...entries.map(([, data]) => data),
    cmpLiterals(Buffer.concat([...records, sentinel])), footer]);
}

function cmpImage() {
  const image = Buffer.alloc(16 + 8 * 5);
  image.writeUInt32LE(8, 4);
  image.writeUInt32LE(8, 8);
  for (let row = 0; row < 8; ++row)
    image.set([0xc0, 64, 232, 16, 0x86], 16 + row * 5);
  return image;
}

function pcmWave() {
  const wav = Buffer.alloc(44 + 1600);
  wav.write('RIFF');
  wav.writeUInt32LE(wav.length - 8, 4);
  wav.write('WAVEfmt ', 8);
  wav.writeUInt32LE(16, 16);
  wav.writeUInt16LE(1, 20);
  wav.writeUInt16LE(1, 22);
  wav.writeUInt32LE(8000, 24);
  wav.writeUInt32LE(16000, 28);
  wav.writeUInt16LE(2, 32);
  wav.writeUInt16LE(16, 34);
  wav.write('data', 36);
  wav.writeUInt32LE(wav.length - 44, 40);
  return wav;
}

const cmpPayload = cmp ? cmpLiterals(meo ? pcmWave() : cmpImage()) : null;
const cmpRoot = meo ? 'PACKS' : 'PACK';
const cmpArchive = `${cmpRoot}/${meo ? 'SOUND' : 'GRAPHIC001'}.CMP`;

function cmpStory() {
  const packs = new Map(['INI', 'VOICE', 'GRAPHIC', 'SOUND']
    .map(name => [`${cmpRoot}/${name}.CMP`, cmpPack()]));
  if (summer) {
    const black = Buffer.alloc(16 + 3);
    black.writeUInt32LE(2, 4);
    black.writeUInt32LE(1, 8);
    packs.set('PACK/INI.CMP', cmpPack([
      ['CONFIG.INI', Buffer.from('[Config]\n', 'utf16le')]
    ]));
    packs.set('PACK/GRAPHIC.CMP', cmpPack([
      ['黒.BGD', black], ['SHARED.CGD', cmpImage()]
    ]));
    packs.set(cmpArchive, cmpPack([
      ['SHARED.CGD', cmpPayload, true], ['UNRESOLVED.CGD', cmpImage()]
    ]));
    packs.set('PACK/SCRIPT.CMP', cmpPack([['START.SPT', Buffer.from(`
      <SCRIPT>
        <FUNCTION name="WAITTIME"><CREATE type="INT">60000</CREATE></FUNCTION>
        <GAMESTART/>
        <FUNCTION name="WAITTIME"><CREATE type="INT">60000</CREATE></FUNCTION>
        <FUNCTION name="LOADEVENT"><CREATE type="STR">SHARED</CREATE></FUNCTION>
        <FUNCTION name="WIPE"><CREATE type="INT">0</CREATE></FUNCTION>
        <FUNCTION name="WAITTIME"><CREATE type="INT">60000</CREATE></FUNCTION>
        <JUMP><CREATE type="STR">END</CREATE></JUMP>
        <BLOCK label="END">
          <FUNCTION name="LOADEVENT"><CREATE type="STR">UNRESOLVED</CREATE></FUNCTION>
        </BLOCK>
      </SCRIPT>
    `)]]));
  } else {
    // The MEO title uses an atlas with the menu background and button rows.
    const title = Buffer.alloc(8 + 640 * 672 * 4, 255);
    title.writeUInt32LE(640, 0);
    title.writeUInt32LE(672, 4);
    packs.set('PACKS/GRAPHIC.CMP', cmpPack([['TITLE.TEX', title]]));
    packs.set(cmpArchive, cmpPack([
      ['SHARED.WAV', cmpPayload, true], ['UNRESOLVED.WAV', pcmWave()]
    ]));
    packs.set('PACKS/SCRIPT.CMP', cmpPack([['A-00.XML', Buffer.from(`
      <Timeline>
        <TextRes NO="1">A-00</TextRes><TextRes NO="2">Stay</TextRes>
        <SelectStartTime>240</SelectStartTime><SelectEndTime>480</SelectEndTime>
        <Code><FUNC NAME="SetSelectScript">
          <STRRES>1</STRRES><STRRES>2</STRRES>
        </FUNC></Code>
        <Frame TIME="0"><Text MESS="Ready."/></Frame>
        <Frame TIME="72"><Bgm>SHARED.WAV</Bgm><Text MESS="Range reused."/></Frame>
        <Frame TIME="479"><Bgm>UNRESOLVED.WAV</Bgm></Frame>
      </Timeline>
    `)]]));
  }
  return packs;
}

const artemis = [
  ['system/table/list_windows_en.tbl', Buffer.from(`
    lang = {
      ui_title01_en = {
        bt_start = { file="title/start", x=40, y=40, w=64, h=64,
                     com="btn", p1="start", p2="gamestart" },
      },
    }
  `)]
];

const fixtures = {
  Kotonoha: [null, []],
  ArtemisGame: ['--artemis', artemis],
  PonscripterGame: ['--ponscripter', [['0.utf', Buffer.from(String.raw`
*define
game
*start
^Pick a trail.\
select "Left",*left,"Right",*right
*left
bg "${shared}",1
lsp 0,"${left}",0,0
print 1
^You picked left.\
end
*right
bg "${shared}",1
lsp 0,"${right}",0,0
print 1
^You picked right.\
end
  `)]]],
  Kirikiri: ['--kirikiri', [['startup.ks', Buffer.from(`
[cm text="Pick a trail."]
[glink text="Left" target="*left"]
[glink text="Right" target="*right"]
[s]
*left
[bg storage="${shared}"]
[image storage="${left}" layer="1"]
[cm text="You picked left."]
[end]
*right
[bg storage="${shared}"]
[image storage="${right}" layer="1"]
[cm text="You picked right."]
[end]
  `)]]],
  RealLive: ['--reallive', realLive ? [
    ['Gameexe.ini', Buffer.from('#SEEN_START=0\n#CAPTION="Trails"\n')],
    ['Seen.txt', realLiveStory()]
  ] : []],
  SnowRadish: ['--snow', adv ? advStory() : []],
  Pmail: ['--pmail', pmail ? pmailStory() : []],
  SummerRadish: ['--summer', summer ? cmpStory() : []],
  MEO: ['--meo', meo ? cmpStory() : []],
  Amagami: ['--amagami', amagami ? [[amagami.imageName, amagami.iso]] : []],
  ZeroNoTsukaima: ['--zero', zero ? [[zero.imageName, zero.iso]] : []],
  LucaSystem: ['--luca-system', luca ? luca.files : []],
  SchoolDays: ['--school-days', school ? school.files : []],
  N2SystemGame: ['--n2system', [['scenario.nss', Buffer.from(`
chapter main {
  SetDialogue("Guide", "Pick a trail.");
  WaitKey();
  CreateChoice("trails", "Left", "Right");
  select {
    case Left:
      CreateSprite("background", "${shared}");
      SetScale("background", 16000, 9000);
      CreateSprite("marker", "${left}");
      SetPosition("marker", 96, 96);
      SetDialogue("Guide", "You picked left.");
      WaitKey();
    case Right:
      CreateSprite("background", "${shared}");
      SetScale("background", 16000, 9000);
      CreateSprite("marker", "${right}");
      SetPosition("marker", 96, 96);
      SetDialogue("Guide", "You picked right.");
      WaitKey();
  }
  Finish();
}
  `)]]],
};

assert(Object.hasOwn(fixtures, target), `No fixture for ${target}`);
const [sourceOption, scripts] = fixtures[target];
const storyImage = realLive ? g00 : bitmap;
const nitroPack = nitro ? syntheticNitroPak() : null;
const files = new Map([
  ...scripts,
  ...(nitro ? [['NitroFixture.pak', nitroPack.bytes]] : []),
  ['pc/en/title/start.bmp', bitmap(250, 250, 250)],
  ['script/gamestart.ast', Buffer.from(`
    astver = 2.0
    ast = {
      block_00000 = {
        {"select"},
        select = { en = {
          { text="Left", block="block_00001" },
          { text="Right", block="block_00002" },
        } },
      },
      block_00001 = {
        {"bg", file="shared", path=":bg/"},
        {"fg", file="left", path=":fg/", id=1},
        {"text"},
        text = { en = { { "You picked left.", {"rt2"} } } },
        linknext = "block_00003",
      },
      block_00002 = {
        {"bg", file="shared", path=":bg/"},
        {"fg", file="right", path=":fg/", id=1},
        {"text"},
        text = { en = { { "You picked right.", {"rt2"} } } },
      },
      block_00003 = {
        {"text"},
        text = { en = { { "The path continues.", {"rt2"} } } },
      },
    }
  `)],
  [shared, storyImage(16, 232, 64)],
  [left, storyImage(232, 16, 32)],
  [right, storyImage(32, 16, 232)]
]);
const sharedSize = indexedRange?.size ??
  (cmp ? cmpPayload.length : dat ? 17 : files.get(shared).length);
const sharedRequest = indexedRange?.imageName ??
  (cmp ? cmpArchive : dat ? 'GRAPHIC.DAT' : shared);
const sharedOffset = indexedRange?.sharedOffset ?? 0;
const sharedRange = `bytes=${sharedOffset}-${sharedOffset + sharedSize - 1}`;
const dataEnd = indexedRange?.payloadEnd ??
  (cmp ? sharedSize + (meo ? pcmWave().length : cmpImage().length)
    : sharedSize * 2);

async function run() {
  assert(fs.existsSync(path.join(output, target + '.wasm')),
    `Build the ${target} Wasm target first`);
  const requireFromCwd = createRequire(path.join(process.cwd(), 'noop.js'));
  const playwright = requireFromCwd('playwright');
  const browserName = process.env.KOTONOHA_WEB_BROWSER || 'chromium';
  assert(['chromium', 'firefox', 'webkit'].includes(browserName) &&
    playwright[browserName], 'KOTONOHA_WEB_BROWSER must be chromium, firefox, or webkit');
  const browserType = playwright[browserName];
  const server = spawn('python3', [
    path.join(__dirname, 'serve_web.py'), '--root', output, '--port', String(port)
  ], { stdio: 'ignore' });
  let browser;
  let releaseShared;
  const errors = [];
  const diagnostics = [];
  const runtimeLogs = [];
  const requests = [];
  let runtimeSettingsPath = null;
  const holdShared = new Promise(resolve => { releaseShared = resolve; });
  let releaseNitroFuture;
  let nitroFutureRangeStartedAtLookups = null;
  let nitroFutureFailures = 0;
  let selectedRouteFailures = 0;
  const holdNitroFuture = new Promise(resolve => {
    releaseNitroFuture = resolve;
  });
  const nitroFutureRange = nitro
    ? nitroPack.ranges['cg/title/fixture.png'] : null;
  const nitroFutureRangeHeader = nitroFutureRange
    ? `bytes=${nitroFutureRange[0]}-${nitroFutureRange[0] + nitroFutureRange[1] - 1}`
    : null;
  let nitroFutureRequestPromise = null;
  try {
    let online = false;
    for (let i = 0; i < 100; ++i) {
      const response = await fetch(base + '/index.html').catch(() => null);
      if (response?.ok) {
        online = true;
        break;
      }
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    assert(online, 'HTTP server did not start');
    browser = await browserType.launch({ headless: true });
    const context = await browser.newContext({
      serviceWorkers: 'block', viewport: {width: 1280, height: 720},
      hasTouch: storyInput === 'touch', isMobile: mobileViewport,
      ...(mobileViewport ? {viewport: {width: 390, height: 844}} : {})
    });
    const page = await context.newPage();
    const runtimeSettingsTest = (school || luca || pmail || zero || amagami ||
      adv || summer || meo || target === 'Kirikiri' || realLive || nss ||
      target === 'ArtemisGame' || target === 'PonscripterGame') &&
      process.env.KOTONOHA_WEB_RUNTIME_SETTINGS_TEST === '1';
    page.on('pageerror', error => errors.push(error.message));
    page.on('console', message => {
      runtimeLogs.push(message.text());
      if (['warning', 'error'].includes(message.type()))
        diagnostics.push(message.text());
    });
    await page.route('**/index.html', async route => {
      const response = await route.fetch();
      const pageSource = await response.text();
      const moduleDeclaration = 'var Module = {';
      assert(pageSource.includes(moduleDeclaration));
      if (school || luca || pmail || zero || amagami || adv || summer || meo ||
          target === 'Kirikiri' || realLive || nss ||
          target === 'ArtemisGame' || target === 'PonscripterGame') {
        const schema = pageSource.match(
          /<meta id="kotonoha-launch-schema"[^>]*content='([\s\S]*?)'>/);
        assert(schema, `${target} launch schema must be embedded in its shell`);
        runtimeSettingsPath = JSON.parse(schema[1]).settingsPath;
      }
      // The fixture supplies its source instead of opening the SDL launcher.
      const args = JSON.stringify(['--no-launcher',
        ...(example ? [] : amagami ? ['--start', 'PREFETCH']
          : zero ? [] : [sourceOption, '/game-assets']),
        ...(school ? ['--ktrf', '/game-assets/school-days-hq.ktnroute',
          '--no-lxh', '--node', '0', '--documents', '/save/fixture'] : [])]);
      await route.fulfill({response, body: pageSource.replace(
        moduleDeclaration, moduleDeclaration + `\narguments: ${args},`)});
    });
    await page.route('**/manifest.json', route => route.fulfill({json: {
      entries: [...files].map(([path, bytes]) => ({path, size: bytes.length}))
    }}));
    await page.route('**/preload.json', route => route.fulfill({status: 404}));
    await page.route('**/game-assets/**', async route => {
      const request = route.request();
      const id = decodeURIComponent(new URL(request.url()).pathname)
        .slice('/game-assets/'.length);
      const range = /^bytes=(\d+)-(\d+)$/.exec(request.headers().range || '');
      const record = {id, range: range?.[0]};
      if (nitro || retrySelectedRoute) record.status = null;
      requests.push(record);
      const bytes = files.get(id);
      if (!bytes) {
        if (nitro || retrySelectedRoute) record.status = 404;
        return route.fulfill({status: 404});
      }
      if (!range) {
        if (nitro || retrySelectedRoute) record.status = 200;
        return route.fulfill({status: 200, body: bytes});
      }
      const start = Number(range[1]), end = Number(range[2]);
      assert(start <= end && end < bytes.length, 'fixture Range must be in bounds');
      if (retrySelectedRoute && id === left &&
          selectedRouteFailures++ === 0) {
        record.status = 503;
        return route.fulfill({status: 503});
      }
      if (nitro && id === 'NitroFixture.pak' &&
          range[0] === nitroFutureRangeHeader) {
        nitroFutureRangeStartedAtLookups = await page.evaluate(() =>
          Module.ccall('KotonohaWebTestN2SystemNitroBackgroundLookupCount',
            'number', [], []));
        if (nitroFailPredictionOnce && nitroFutureFailures++ === 0) {
          record.status = 503;
          return route.fulfill({status: 503});
        }
        if (!nitroFailPredictionOnce) await holdNitroFuture;
      }
      if (id === sharedRequest && range[0] === sharedRange) await holdShared;
      if (nitro || retrySelectedRoute) record.status = 206;
      await route.fulfill({
        status: 206, body: bytes.subarray(start, end + 1),
        headers: {'Content-Range': `bytes ${start}-${end}/${bytes.length}`}
      });
    });
    await page.goto(base + '/index.html', {waitUntil: 'domcontentloaded'});
    if (nitro) {
      nitroFutureRequestPromise = page.waitForRequest(request =>
        request.url() === base + '/game-assets/NitroFixture.pak' &&
        request.headers().range === nitroFutureRangeHeader,
      {timeout: 20000});
    }
    await page.evaluate(({sharedRequest, sharedOffset, sharedSize}) => {
      const trace = window.testStoryPrefetch = {
        prediction: null, predictionNode: null, demandReads: 0,
        demandBytes: 0, choiceCanceled: false
      };
      const cache = window.KotonohaAssetCache;
      const enter = window.KotonohaSceneEntered;
      const fetchJob = cache.fetchJob;
      let enterChosen;
      const sharedKey = sharedRequest.toLowerCase();
      window.KotonohaSceneEntered = (node, oracle) => {
        if (trace.prediction && !trace.demandReads) {
          // The engine publishes the new node before rendering it. Delay
          // just this notification so the actual Wasm render can subscribe
          // to the existing transfer before the old scene gets canceled.
          enterChosen = () => enter(node, oracle);
          return;
        }
        const warming = enter(node, oracle);
        if (!trace.prediction && oracle?.some(asset =>
          (typeof asset === 'string' ? asset : asset.path).toLowerCase() === sharedKey)) {
          trace.prediction = oracle;
          trace.predictionNode = node;
          warming.then(() => { trace.choiceCanceled = true; });
        }
        return warming;
      };
      cache.fetchJob = job => {
        const result = fetchJob(job);
        if (job.path.toLowerCase() === sharedKey &&
            job.start === sharedOffset && job.length === sharedSize &&
            trace.prediction && !trace.demandReads) {
          ++trace.demandReads;
          result.then(response => { trace.demandBytes = response.bytes?.length || 0; });
          if (enterChosen) enterChosen();
          else cache.stopBackgroundPreload();
          enterChosen = null;
        }
        return result;
      };
    }, {sharedRequest, sharedOffset, sharedSize});
    if (nitro) {
      await page.evaluate(() => {
        window.testNitroPredictions = [];
        const sceneEntered = window.KotonohaSceneEntered;
        window.KotonohaSceneEntered = (node, oracle) => {
          if (Array.isArray(oracle) && oracle.length)
            window.testNitroPredictions.push({node, oracle});
          return sceneEntered(node, oracle);
        };
      });
    }
    if (runtimeSettingsTest) {
      await page.locator('#open-web-settings').click();
      const volume = page.locator(
        '#launch-options fieldset input[type="range"]').first();
      await volume.waitFor({state: 'visible'});
      await volume.evaluate(element => {
        element.value = '0.37';
        element.dispatchEvent(new Event('change', {bubbles: true}));
      });
      await page.locator('#close-web-settings').click();
    }
    await page.locator('#use-server-assets').click();
    if (nitro) {
      await page.locator('#loading-overlay').waitFor(
        {state: 'detached', timeout: 90000});
      const runtimeSettings = await page.evaluate(() => ({
        loaded: Module.ccall('KotonohaWebTestN2SystemLoadedMasterVolume',
          'number', [], []),
        applied: Module.ccall('KotonohaWebTestN2SystemAppliedMasterVolume',
          'number', [], [])
      }));
      console.log('N2System Nitro live settings probe:', runtimeSettings);
      assert(Math.abs(runtimeSettings.loaded - 0.37) < 0.001);
      assert(Math.abs(runtimeSettings.applied - 0.37) < 0.001);
      const [futureOffset, futureLength] =
        nitroPack.ranges['cg/title/fixture.png'];
      await page.waitForFunction(({futureOffset, futureLength}) =>
        window.testNitroPredictions?.some(({oracle}) => oracle.some(hint =>
          typeof hint === 'object' &&
          hint.path === 'NitroFixture.pak' &&
          hint.ranges?.some(([offset, length]) =>
            offset === futureOffset && length === futureLength))),
      {futureOffset, futureLength}, {timeout: 10000});
      console.log('N2System Nitro next-background range predicted:',
        futureOffset, futureLength);
      await nitroFutureRequestPromise;
      await page.waitForFunction(() =>
        Module.ccall('KotonohaWebTestN2SystemNitroBackgroundLookupCount',
          'number', [], []) >= 2, null, {timeout: 10000});
      if (!nitroFailPredictionOnce)
        assert.equal(nitroFutureRangeStartedAtLookups, 1,
          'predicted range must start before the game demands that background');
      releaseNitroFuture();
      console.log(nitroFailPredictionOnce
        ? 'N2System Nitro demand recovered after speculative HTTP 503'
        : 'N2System Nitro prediction finished before demand; demand ' +
          'reused the same in-flight range');
      await page.waitForFunction(() =>
        Module.ccall('KotonohaWebTestN2SystemNitroChoosing',
          'number', [], []) === 1, null, {timeout: 20000});
      const canvasBox = await page.locator('#canvas').boundingBox();
      const x = canvasBox.x + canvasBox.width * 0.5;
      const y = canvasBox.y + canvasBox.height * (510 / 600);
      if (storyInput === 'touch')
        await page.touchscreen.tap(x, y);
      else if (storyInput === 'mouse')
        await page.mouse.click(x, y);
      else
        await page.keyboard.press('Enter');
      await page.waitForFunction(() =>
        Module.ccall('KotonohaWebTestN2SystemNitroSelectionCount',
          'number', [], []) === 1, null, {timeout: 5000});
      const pakRequests = requests.filter(request =>
        request.id === 'NitroFixture.pak');
      const packRanges = pakRequests.map(request => {
        const range = /^bytes=(\d+)-(\d+)$/.exec(request.range || '');
        assert(range, 'Nitro PAK network reads must use bounded HTTP ranges');
        return [Number(range[1]), Number(range[2])];
      });
      const packBytes = pakRequests.reduce((total, request) => {
        if (request.status !== 206) return total;
        const range = /^bytes=(\d+)-(\d+)$/.exec(request.range || '');
        return total + Number(range[2]) - Number(range[1]) + 1;
      }, 0);
      const predictedRangeRequests = pakRequests.filter(request =>
        request.range === `bytes=${futureOffset}-${futureOffset + futureLength - 1}`
      );
      if (nitroFailPredictionOnce) {
        assert.deepEqual(predictedRangeRequests.map(request => request.status),
          [503, 206],
          'demand must recover after the speculative range fails');
      } else {
        assert.deepEqual(predictedRangeRequests.map(request => request.status),
          [206],
          'predicted background and demand must share one network range read');
      }
      assert(packRanges.length >= 3,
        'Nitro must read the TOC and selected entries through separate ranges');
      assert(packBytes + 2 * 1024 * 1024 < files.get('NitroFixture.pak').length,
        'Nitro must not transfer the 2 MiB unselected synthetic PAK entry');
      console.log(`N2System Nitro PAK ranged reads: ${JSON.stringify(packRanges)}, ` +
        `${packBytes}/${files.get('NitroFixture.pak').length} bytes`);
      console.log(`N2System Nitro choice selected via ${storyInput}`);
      assert.deepEqual(errors, []);
      return;
    }
    await page.locator('#loading-overlay').waitFor({state: 'detached', timeout: 90000});
    if (runtimeSettingsTest) {
      const runtimeSettings = await page.evaluate(({targetName, settingsPath}) => {
        const probe = name => {
          try { return Module.ccall(name, 'number', [], []); }
          catch (error) { return String(error); }
        };
        let config = null;
        try {
          config = JSON.parse(new TextDecoder().decode(
            Module.FS.readFile(settingsPath)));
        } catch (_) {}
        const portName = targetName === 'SchoolDays' ? 'SchoolDays'
          : targetName === 'LucaSystem' ? 'Luca'
            : targetName === 'ZeroNoTsukaima' ? 'Zero'
              : targetName === 'Amagami' ? 'Amagami'
                : targetName === 'SnowRadish' ? 'SnowRadish'
                    : targetName === 'SummerRadish' ? 'SummerRadish'
                    : targetName === 'MEO' ? 'Meo'
                      : targetName === 'Kirikiri' ? 'Kirikiri'
                        : targetName === 'RealLive' ? 'RealLive'
                          : targetName === 'N2SystemGame' ? 'N2System'
                            : targetName === 'ArtemisGame' ? 'Artemis'
                              : targetName === 'PonscripterGame'
                                ? 'Ponscripter' : 'Pmail';
        return {
          loaded: probe(`KotonohaWebTest${portName}LoadedMasterVolume`),
          applied: probe(`KotonohaWebTest${portName}AppliedMasterVolume`),
          config
        };
      }, {targetName: target, settingsPath: runtimeSettingsPath});
      console.log(`${target} live settings probe:`, runtimeSettings);
      assert(Math.abs(runtimeSettings.loaded - 0.37) < 0.001,
        `${target} Engine must load synthetic masterVolume=0.37`);
      assert(Math.abs(runtimeSettings.applied - 0.37) < 0.001,
        `${target} AudioMixer must apply synthetic masterVolume=0.37`);
      console.log(`${target} WASM runtime: settings loaded and master volume `
        + 'applied to its live AudioMixer');
    }
    if (example) {
      const sourceProbe = await page.evaluate(shared =>
        ({manifestIndexed: window.KotonohaRemoteManifestIndexed === true,
          remoteAsset: window.Module.ccall(
            'KotonohaRequestRemoteAsset', 'number', ['string'], [shared])}),
      shared);
      console.log('Kotonoha Example HTTP source probe:', sourceProbe);
    }
    const canvas = page.locator('#canvas');
    await canvas.focus();
    await Promise.all([
      page.waitForRequest(request =>
        request.url() === base + '/game-assets/' + sharedRequest &&
        request.headers().range === sharedRange, {timeout: 15000}),
      (async () => {
        if (amagami || pmail || school) return;
        const maxPresses = example ? 80 : adv || zero ? 24 : 8;
        for (let press = 0; press < maxPresses; ++press) {
          const atChoice = await page.evaluate(() => window.testStoryPrefetch.prediction);
          if (atChoice) break;
          if (example) {
            // Start the Example's menu and traverse its timed opening,
            // optional-name prompt, equipment choice and storm choice using
            // actual SDL keyboard events. Stop as soon as node 10 publishes
            // its common-successor oracle, before selecting a route.
            await page.keyboard.press('Enter');
          } else if (adv) {
            // Click New Game until title startup finishes.
            const box = await canvas.boundingBox();
            const scale = Math.min(box.width / 800, box.height / 600);
            await canvas.click({position: {x: box.width / 2,
              y: (box.height - 600 * scale) / 2 + 389 * scale}});
          } else {
            await page.keyboard.press('Enter');
          }
          await page.waitForTimeout(example ? 150 : 200);
        }
      })()
    ]);
    const prediction = await page.evaluate(() => window.testStoryPrefetch.prediction);
    if (archived)
      assert.deepEqual(prediction,
        [{path: sharedRequest, ranges: [[sharedOffset, sharedSize]]}],
        `${target} must predict just the indexed entry`);
    else
      assert.deepEqual(prediction?.filter(Boolean).map(id => id.toLowerCase()),
        [shared.toLowerCase()],
        `${target} must publish only the dependency common to both routes`);
    if (realLive)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        '0', 'RealLive must keep the SEEN number as the preload graph ID');
    if (nss)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        'n2 | chapter main', 'NSS must keep the chapter as the preload graph ID');
    if (cmp)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        meo ? 'A-00.XML' : 'START', 'CMP must retain existing script IDs');
    if (amagami)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        'PREFETCH', 'SCF must retain the scenario as the preload graph ID');
    if (zero)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        '0005.KS', 'Zero must retain the scenario as the preload graph ID');
    if (pmail)
      assert.match(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        /^start\.obj \| pc=\d+$/, 'Pmail must retain the existing script and PC ID');
    if (luca)
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        'luca_system | scenario synthetic @1', 'LucaSystem must retain its graph ID');
    if (example) {
      assert.equal(await page.evaluate(() => window.testStoryPrefetch.predictionNode),
        'example | node 10', 'Example must reach its real story choice node');
      assert.deepEqual(prediction,
        [shared],
        'Example runtime must predict only the shared asset at the real choice');
    }
    assert.deepEqual(requests.filter(x => x.id === left || x.id === right), [],
      'neither exclusive sprite may be requested before selection');
    assert.equal(await page.evaluate(() => window.testStoryPrefetch.choiceCanceled), false,
      'the common speculation must still be waiting on the same response');
    // Wait for the gameplay read to subscribe before releasing the response.
    // Timed fixtures advance on their own after publishing the hint.
    if (example || target === 'ArtemisGame' ||
        target === 'PonscripterGame' || target === 'Kirikiri' ||
        target === 'SummerRadish' || nss || amagami || zero || pmail || luca) {
      // Advance/select through browser input after the prediction is published.
      const box = await canvas.boundingBox();
      const dimensions = await canvas.evaluate(element => ({
        width: element.width, height: element.height
      }));
      const logicalX = example || nss || amagami ||
        target === 'Kirikiri' || summer || zero || pmail || luca
        ? dimensions.width * 0.5 : 300;
      const x = box.x + box.width * logicalX / dimensions.width;
      const logicalY = example ? 214
        : summer || zero || pmail || luca ? dimensions.height * 0.5
        : nss || target === 'Kirikiri' ? 214
        : amagami ? dimensions.height * 0.5
        : target === 'ArtemisGame'
          ? (dimensions.height - (2 * (56 + 14) - 14)) * 0.45 + 28
          : 56;
      const y = box.y + box.height * logicalY / dimensions.height;
      if (nss) {
        // The synthetic NSS story pauses once before opening its choice scene.
        await page.keyboard.press('Enter');
        await page.waitForTimeout(250);
      }
      await page.waitForTimeout(150);
      if (storyInput === 'touch')
        await page.touchscreen.tap(x, y);
      else if (storyInput === 'mouse')
        await page.mouse.click(x, y);
      else
        await page.keyboard.press('Enter');
      console.log(amagami || summer || zero || pmail || luca
        ? `${target}_STORY_INPUT ${storyInput} -> demand read`
        : `${target}_BRANCH_INPUT ${storyInput} -> first choice`);
    } else if (!meo && !indexedRange && !pmail) await page.keyboard.press('Enter');
    await page.waitForFunction(() => {
      const trace = window.testStoryPrefetch;
      return trace.demandReads === 1 && trace.choiceCanceled;
    }, null, {timeout: 10000});
    assert.equal(requests.filter(x =>
      x.id === sharedRequest && x.range === sharedRange).length, 1,
      'demand must join the still-pending speculative HTTP request');
    releaseShared();
    await page.waitForFunction(async ({
      sharedRequest, sharedOffset, left, sharedSize, archived
    }) => {
      const cache = window.KotonohaAssetCache;
      return window.testStoryPrefetch.demandBytes === sharedSize &&
             (await cache.readRange(sharedRequest, sharedOffset, sharedSize))?.length === sharedSize &&
             (archived || (await cache.readRange(left, 0, sharedSize))?.length === sharedSize);
    }, {sharedRequest, sharedOffset, left, sharedSize, archived: Boolean(archived)},
    {timeout: 15000});
    await page.locator('#asset-wait').waitFor({state: 'hidden'});
    if (!meo && !example) {
      const image = (await canvas.screenshot()).toString('base64');
      const sharedWasRendered = await page.evaluate(async data => {
        const picture = new Image();
        picture.src = 'data:image/png;base64,' + data;
        await picture.decode();
        const target = document.createElement('canvas');
        target.width = picture.width;
        target.height = picture.height;
        const ctx = target.getContext('2d');
        ctx.drawImage(picture, 0, 0);
        const pixels = ctx.getImageData(0, 0, target.width, target.height).data;
        for (let i = 0; i < pixels.length; i += 4)
          if (pixels[i] === 16 && pixels[i + 1] === 232 && pixels[i + 2] === 64)
            return true;
        return false;
      }, image);
      assert(sharedWasRendered,
        'the port must render the common backdrop after cancellation');
    }
    assert.deepEqual(errors, []);
    if (archived) {
      assert.deepEqual(requests.filter(x => {
        if (x.id !== sharedRequest) return false;
        const match = /^bytes=(\d+)-(\d+)$/.exec(x.range || '');
        return !match || (Number(match[1]) < dataEnd && Number(match[2]) >= sharedOffset);
      }),
        [{id: sharedRequest, range: sharedRange}],
        'no bytes from the adjacent archive entry may be downloaded');
      const outcome = meo ? 'BGM bytes delivered' : 'backdrop rendered';
      console.log(`${target} PREFETCH passed: ${sharedRequest} ${sharedRange} ` +
        `GETs=1, adjacent entry bytes=0, ${outcome} after cancellation`);
    } else if (example) {
      assert.deepEqual(requests.filter(x => [shared, left, right].includes(x.id)),
        [shared, left].map(id => ({id, range: sharedRange})),
        'Example choice must transfer the common image once, the selected cave image once, and no mountain image');
      console.log(`Kotonoha Example PREFETCH passed: shared GETs=1, ` +
        `cave GETs=1, mountain-only bytes=0 (${sharedSize * 2} bytes)`);
    } else {
      const storyRequests = requests.filter(x =>
        [shared, left, right].includes(x.id));
      if (retrySelectedRoute) {
        assert.deepEqual(storyRequests.map(({id, range, status}) =>
          ({id, range, status})), [
          {id: shared, range: sharedRange, status: 206},
          {id: left, range: sharedRange, status: 503},
          {id: left, range: sharedRange, status: 206}
        ], 'selected-route demand must retry one transient HTTP 503');
        console.log(`${target} PREFETCH recovery passed: one transient 503, ` +
          'selected route retried successfully, unselected route bytes=0');
      } else {
        assert.deepEqual(storyRequests,
          [shared, left].map(id => ({id, range: sharedRange})),
          'the unselected route must transfer zero bytes, with no shared retry');
        console.log(`${target} PREFETCH passed: shared GETs=1, left GETs=1, right bytes=0, ` +
          'common backdrop rendered after speculative cancellation');
      }
    }
  } catch (error) {
    if (errors.length) console.error('Browser errors:', errors);
    if (diagnostics.length) console.error('Browser diagnostics:', diagnostics.slice(-10));
    if ((archived || example) && requests.length)
      console.error('Recent asset requests:', requests.slice(-12));
    throw error;
  } finally {
    releaseShared();
    releaseNitroFuture();
    if (browser) await browser.close();
    server.kill('SIGTERM');
  }
}

run().catch(error => { console.error(error); process.exitCode = 1; });
