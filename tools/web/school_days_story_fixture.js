'use strict';

const {deflateSync} = require('node:zlib');

function uint32(value) {
  const bytes = Buffer.alloc(4);
  bytes.writeUInt32LE(value);
  return bytes;
}

function archive(entries) {
  const rows = [], bodies = [];
  let offset = 0;
  for (const [name, bytes] of entries) {
    const filename = Buffer.from(name, 'utf16le');
    const count = Buffer.alloc(2);
    count.writeUInt16LE(filename.length / 2);
    rows.push(count, filename, Buffer.alloc(6), uint32(offset),
      uint32(bytes.length), Buffer.from('    '), uint32(bytes.length),
      Buffer.alloc(1));
    bodies.push(bytes);
    offset += bytes.length;
  }
  const index = Buffer.concat([...rows, Buffer.alloc(4)]);
  const encoded = Buffer.concat([uint32(index.length), deflateSync(index)]);
  const key = Buffer.from('82ee1db357e92cc22f547b104c9a7549', 'hex');
  for (let i = 0; i < encoded.length; i++) encoded[i] ^= key[i % key.length];
  return Buffer.concat([...bodies, encoded, Buffer.from('STKFile0PIDX'),
    uint32(encoded.length), Buffer.from('STKFile0PACKFILE')]);
}

exports.create = function(green, blue) {
  const names = ['BGM', 'Ini', 'Script', 'SysSe', 'System'];
  for (const prefix of ['Event', 'Movie', 'Se', 'Voice'])
    for (let i = 0; i < 6; ++i) names.push(`${prefix}0${i}`);
  const script = Buffer.from('[CreateBG]=00:03:00\t0\tEvent00/shared\t00:09:00;\n' +
    '[Next]=00:09:00;\n');
  const files = names.map(name => {
    let entries = [['unused', Buffer.from([0])]];
    if (name === 'Event00') entries = [['shared.PNG', green], ['unused.PNG', blue]];
    if (name === 'Script') entries = [['English/00/00-00-A00.ENG.ORS', script]];
    return [`Packs/${name}.GPK`, archive(entries)];
  });
  return {files, imageName: 'Packs/Event00.GPK', sharedOffset: 0,
    size: green.length, payloadEnd: green.length + blue.length};
};
