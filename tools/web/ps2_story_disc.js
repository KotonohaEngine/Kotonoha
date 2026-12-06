'use strict';

const sector = 2048;

function tim2(red, green, blue) {
  const bytes = Buffer.alloc(64 + 8 * 8 * 4);
  bytes.write('TIM2');
  bytes.writeUInt32LE(bytes.length - 64, 24);
  bytes.writeUInt16LE(48, 28);
  bytes[35] = 3; // RGBA8888
  bytes.writeUInt16LE(8, 36);
  bytes.writeUInt16LE(8, 38);
  bytes.fill(Buffer.from([red, green, blue, 128]), 64);
  return bytes;
}

function directoryEntry(name, lba, size, directory = false) {
  const record = Buffer.alloc(33 + name.length + (name.length % 2 === 0 ? 1 : 0));
  record[0] = record.length;
  record.writeUInt32LE(lba, 2);
  record.writeUInt32BE(lba, 6);
  record.writeUInt32LE(size, 10);
  record.writeUInt32BE(size, 14);
  record[25] = directory ? 2 : 0;
  record.writeUInt16LE(1, 28);
  record.writeUInt16BE(1, 30);
  record[32] = name.length;
  record.write(name, 33);
  return record;
}

// Only the one-level directory tree and volume records used by the fixtures.
function cookedIso(files, folders = []) {
  const root = folders.map((name, i) => directoryEntry(name, 19 + i, sector, true));
  const directories = new Map([['', root], ...folders.map(name => [name, []])]);
  const offsets = new Map();
  let lba = 19 + folders.length;
  for (const [path, bytes] of files) {
    const slash = path.indexOf('/');
    directories.get(slash < 0 ? '' : path.slice(0, slash)).push(
      directoryEntry(path.slice(slash + 1), lba, bytes.length));
    offsets.set(path, lba * sector);
    lba += Math.ceil(bytes.length / sector);
  }
  const iso = Buffer.alloc(lba * sector);
  iso.set([1, 67, 68, 48, 48, 49, 1], 16 * sector);
  iso.set(directoryEntry('\0', 18, sector, true), 16 * sector + 156);
  iso.set([255, 67, 68, 48, 48, 49, 1], 17 * sector);
  [...directories.values()].forEach((records, i) =>
    iso.set(Buffer.concat(records), (18 + i) * sector));
  for (const [path, bytes] of files) iso.set(bytes, offsets.get(path));
  return {iso, offsets};
}

module.exports = {cookedIso, sector, tim2};
