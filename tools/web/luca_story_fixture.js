'use strict';

function pak(idStart, entries, named = false) {
  const header = Buffer.alloc(40 + entries.length * 8);
  header.writeUInt32LE(header.length);
  header.writeUInt32LE(entries.length, 4);
  header.writeUInt32LE(idStart, 8);
  header.writeUInt32LE(4, 12); // Data offsets are stored in four-byte blocks.
  header.writeUInt32LE(named ? 512 : 0, 32);
  let offset = header.length;
  const data = entries.map(([, bytes], index) => {
    const row = 40 + index * 8;
    header.writeUInt32LE(offset / 4, row);
    header.writeUInt32LE(bytes.length, row + 4);
    const padded = Buffer.alloc(Math.ceil(bytes.length / 4) * 4);
    bytes.copy(padded);
    offset += padded.length;
    return padded;
  });
  if (!named) return Buffer.concat([header, ...data]);
  header.writeUInt32LE(offset, 36);
  return Buffer.concat([header, ...data,
    ...entries.map(([name]) => Buffer.from(name + '\0'))]);
}

function cz0(red, green, blue) {
  const image = Buffer.alloc(16 + 8 * 8 * 4);
  image.write('CZ0');
  image.writeUInt32LE(16, 4);
  image.writeUInt16LE(8, 8);
  image.writeUInt16LE(8, 10);
  image.writeUInt16LE(32, 12);
  image.fill(Buffer.from([red, green, blue, 255]), 16);
  return image;
}

function instruction(op, ...operands) {
  const bytes = Buffer.alloc(4 + 2 * operands.length);
  bytes.writeUInt16LE(bytes.length);
  bytes[2] = op;
  operands.forEach((value, i) => bytes.writeUInt16LE(value, 4 + i * 2));
  return bytes;
}

function create() {
  const script = Buffer.concat([
    instruction(72, 150), // WAIT leaves the first IMAGELOAD at the cursor.
    instruction(55, 100, 0, 0), // Legacy IMAGELOAD: id, x, y.
    instruction(74), // DRAW immediately commits the image.
    instruction(72, 480),
    instruction(21, 44, 0), // JUMP over the adjacent image.
    instruction(55, 101, 0, 0),
    instruction(25)
  ]);
  const green = cz0(16, 232, 64), blue = cz0(32, 16, 232);
  const imageName = 'IMAGE.PAK';
  const images = pak(100, [['', green], ['', blue]]);
  const sharedOffset = images.readUInt32LE(40) * images.readUInt32LE(12);
  return {imageName, sharedOffset, size: green.length, payloadEnd: images.length,
    files: [
      ['PARAM.PAK', pak(1, [['', Buffer.from([0])]])],
      ['SYSSE.PAK', pak(2, [['', Buffer.from([0])]])],
      ['SCRIPT.PAK', pak(10, [['synthetic', script]], true)],
      [imageName, images]
    ]};
}

module.exports = {create};
