'use strict';

// Minimal synthetic cooked ISO for the SCF/ARC Range integration test.
const {cookedIso, tim2} = require('./ps2_story_disc');
// The default Web boot discovers this image from the manifest.
const imageName = 'Amagami.bin';

function word(value) {
  const bytes = Buffer.alloc(2);
  bytes.writeUInt16LE(value);
  return bytes;
}

function text(value) {
  const bytes = Buffer.from(value);
  return Buffer.concat([word(bytes.length), bytes]);
}

function methods(records) {
  return [word(records.length), ...records.flatMap(([name, args, code]) =>
    [text(name), word(args), word(code.length), Buffer.from(code)])];
}

function script(name, instance, statics = [], constants = []) {
  return Buffer.concat([Buffer.from('SCF\x1a\x00\x04'), text(name), text(''),
    word(0), word(0), ...methods(instance), ...methods(statics),
    word(constants.length), ...constants.map(([type, value]) =>
      Buffer.concat([Buffer.from([type]), text(value)]))]);
}

function classImage() {
  const classes = [
    ['Heroine', [['initLevel', 0, [2]], ['initKaiwa', 0, [2]]],
      [['init', 0, [0x50, 0, 0x24, 0, 0x30, 1, 1, 0x0a, 2, 5, 2]]],
      [[6, 'Array'], [7, 'new'], [6, 'Heroine']]],
    ['Array', [['put', 1, [2]]]],
    ['GameParam', [], [['initMiyaFlag', 0, [2]]]]
  ];
  const index = Buffer.alloc(8 + classes.length * 8);
  index.writeUInt32LE(classes.length, 4);
  const names = classes.map(([name]) => Buffer.from(name + '\0'));
  let nameAt = index.length;
  let entryAt = nameAt + names.reduce((total, name) => total + name.length, 0);
  const entries = classes.map((spec, i) => {
    const bytes = script(...spec);
    index.writeUInt32LE(nameAt, 8 + i * 4);
    index.writeUInt32LE(entryAt, 8 + classes.length * 4 + i * 4);
    nameAt += names[i].length;
    entryAt += bytes.length;
    return bytes;
  });
  index.writeUInt32LE(entryAt);
  const raw = Buffer.concat([index, ...names, ...entries]);
  const size = Buffer.alloc(4);
  size.writeUInt32LE(raw.length);
  const packets = [size];
  for (let at = 0; at < raw.length; at += 8)
    packets.push(Buffer.from([255]), raw.subarray(at, at + 8));
  return Buffer.concat(packets);
}

function arc(entries, payloadOffset = 8 + entries.length * 20) {
  const index = Buffer.alloc(payloadOffset);
  const count = entries.length;
  index.writeUInt32LE(count);
  index.writeUInt32LE(8 + count * 20, 4);
  let at = payloadOffset;
  const records = entries.map(([name, bytes]) => {
    let hash = 0;
    for (const char of Buffer.from(name))
      hash = (Math.imul(hash, 0x3fad) + char) >>> 0;
    const entry = {hash, offset: at, length: bytes.length};
    at += bytes.length;
    return entry;
  }).sort((a, b) => a.hash % count - b.hash % count);
  records.forEach(({hash, offset, length}, i) => {
    const bucket = hash % count;
    const countAt = 8 + bucket * 2;
    const bucketCount = index.readUInt16LE(countAt);
    if (!bucketCount) index.writeUInt16LE(i, 8 + (count + bucket) * 2);
    index.writeUInt16LE(bucketCount + 1, countAt);
    const record = 8 + count * 4 + i * 16;
    index.writeUInt32LE(hash, record + 4);
    index.writeUInt32LE(offset, record + 8);
    index.writeUInt32LE(length, record + 12);
  });
  return Buffer.concat([index, ...entries.map(([, bytes]) => bytes)]);
}

function create() {
  const executable = Buffer.alloc(0x28e858 - 0xff000);
  executable.write('stub'); // Synthetic tables only; no executable code.
  for (let at = 0; at < 16 * 26 * 2; ++at)
    executable.writeUInt32LE(0xff000, 0x1b7a70 - 0xff000 + at * 4);
  const wait = [0x26, 0x24, 120, 0x30, 1, 1, 0x05];
  const background = number =>
    [0x08, 0, 9, 0x24, number, 0x24, 1, 0x24, 0, 0x30, 3, 2, 0x05];
  const scenario = script('PREFETCH', [['scriptMain', 1, [
    ...wait, ...background(1), ...wait, 0x40, 14, ...background(2),
    0x25, 3
  ]]], [], [[6, 'K2X_Script'], [7, 'sleep'], [7, 'cutIn']]);
  const green = tim2(16, 232, 64);
  const blue = tim2(32, 16, 232);
  const payload = 2 * 1024 * 1024; // Beyond boot's 1 MiB disc read-ahead.
  const afs = Buffer.alloc(16);
  afs.write('AFS\0');
  const files = new Map([
    ['SLPS_259.18', executable], ['AMAGAMI.IMG', classImage()],
    ['SCENARIO.ARC', arc([['PREFETCH', scenario]])],
    ['GRAPH/GRAPH0.ARC', arc([])],
    ['GRAPH/GRAPH1.ARC', arc([['bg/001_10.tm2', green],
      ['bg/002_10.tm2', blue]], payload)],
    ['GRAPH/GRAPH2.ARC', arc([])], ['SOUND/MUSIC.ARC', arc([])],
    ['SOUND/MUSIC.AFS', afs], ['SOUND/SOUND.AFS', afs],
    ['SOUND/VOICE.AFS', afs]
  ]);
  const {iso, offsets} = cookedIso(files, ['GRAPH', 'SOUND']);
  const sharedOffset = offsets.get('GRAPH/GRAPH1.ARC') + payload;
  return {imageName, iso, sharedOffset, size: green.length,
    payloadEnd: sharedOffset + green.length + blue.length};
}

module.exports = {create};
