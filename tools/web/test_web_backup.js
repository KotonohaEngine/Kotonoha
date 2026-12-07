#!/usr/bin/env node
"use strict";
const assert = require("node:assert/strict");
const {gzipSync, gunzipSync} = require("node:zlib");
const backup = require("../../lib/web/KotonohaWebBackup.js");

const app = "Synthetic Game";
const files = [
  {path: "slot-1/save.dat", bytes: Uint8Array.from([0, 1, 2, 255])},
  {path: "settings.bin", bytes: new TextEncoder().encode("save bytes, not JSON")}
];
const tar = backup.createTar(files, app);
assert.equal(Buffer.from(tar.subarray(257, 263)).toString(), "ustar\0",
  "backup uses a standard ustar archive");
const compressed = gzipSync(tar);
const parsed = backup.parseTar(
  new Uint8Array(gunzipSync(compressed)), app);
assert.deepEqual(parsed.map(item => item.path), files.map(item => item.path));
for (let i = 0; i < files.length; ++i)
  assert.deepEqual(Buffer.from(parsed[i].bytes), Buffer.from(files[i].bytes));

assert.throws(() => backup.parseTar(new Uint8Array(gunzipSync(compressed)),
  "Different Game"), /Invalid Kotonoha save archive/,
"archives are bound to their game identity");
assert.throws(() => backup.createTar([
  {path: "../outside.dat", bytes: new Uint8Array([1])}
], app), /Invalid Kotonoha save archive/,
"archive creation rejects path traversal");
const corrupted = tar.slice();
corrupted[0] ^= 0x01;
assert.throws(() => backup.parseTar(corrupted, app),
  /Invalid Kotonoha save archive/,
"tampered tar headers fail checksum validation");
console.log("WEB_BACKUP_OK (ustar.gz round-trip, app binding, safe paths)");
