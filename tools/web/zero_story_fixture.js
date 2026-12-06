'use strict';

const {cookedIso, sector, tim2} = require('./ps2_story_disc');

function archive(entries) {
  const header = Buffer.alloc(entries.length * 4);
  const data = entries.map((entry, index) => {
    header.writeUInt32LE(entry.length, index * 4);
    const aligned = Buffer.alloc(Math.ceil(entry.length / sector) * sector);
    entry.copy(aligned);
    return aligned;
  });
  return {header, bytes: Buffer.concat(data)};
}

function create() {
  const green = tim2(16, 232, 64);
  const blue = tim2(32, 16, 232);
  const payload = 2 * 1024 * 1024; // Past the boot HTTP read-ahead.
  const pictures = archive([Buffer.alloc(payload), green, blue]);
  const script = Buffer.from(`
    waitTime(2400, 0);
    set("stage", {image=(0x02000000+1), show=1, opacity=100, level=100});
    waitTime(4000, 0);
    if (f.syntheticRoute) {
      set("stage", {image=(0x02000000+2), show=1});
    }
  `);
  const scenes = archive([...Array.from({length: 5}, () => Buffer.alloc(0)), script]);
  const {iso, offsets} = cookedIso(new Map([
    ['SLPS_257.09', Buffer.from([0])], // Edition marker only.
    ['SCENE_ID.HD', scenes.header], ['SCENE_ID.BIN', scenes.bytes],
    ['SCENEDAT.HD', pictures.header], ['SCENEDAT.BIN', pictures.bytes]
  ]));
  const sharedOffset = offsets.get('SCENEDAT.BIN') + payload;
  return {imageName: 'ZeroNoTsukaima.bin', iso, sharedOffset, size: green.length,
    payloadEnd: sharedOffset + sector + blue.length};
}

module.exports = {create};
