// Safe, compact ustar archive support for browser save backups.
(function(root, factory) {
  "use strict";
  const api = factory();
  if (typeof module === "object" && module.exports)
    module.exports = api;
  else
    root.KotonohaWebBackup = api;
})(typeof globalThis !== "undefined" ? globalThis : this, function() {
  "use strict";

  const BLOCK = 512;
  const MARKER = ".kotonoha-backup";
  const encoder = new TextEncoder();
  const decoder = new TextDecoder("utf-8", {fatal: true});

  function fail() {
    throw new Error("Invalid Kotonoha save archive");
  }

  function safePath(path) {
    return typeof path === "string" && path.length > 0 &&
      path.length <= 255 && !path.startsWith("/") &&
      !/[\\:\x00-\x1f\x7f]/.test(path) &&
      path.split("/").every(part => part && part !== "." && part !== "..");
  }

  function splitPath(path) {
    if (!safePath(path)) fail();
    if (encoder.encode(path).length <= 100)
      return {name: path, prefix: ""};
    for (let slash = path.lastIndexOf("/"); slash > 0;
         slash = path.lastIndexOf("/", slash - 1)) {
      const prefix = path.slice(0, slash);
      const name = path.slice(slash + 1);
      if (encoder.encode(prefix).length <= 155 &&
          encoder.encode(name).length <= 100)
        return {name, prefix};
    }
    fail();
  }

  function putText(header, offset, length, value) {
    const bytes = encoder.encode(value);
    if (bytes.length > length) fail();
    header.set(bytes, offset);
  }

  function putOctal(header, offset, length, value) {
    const text = Math.floor(value).toString(8).padStart(length - 1, "0");
    if (text.length >= length) fail();
    putText(header, offset, length, text + "\0");
  }

  function parseOctal(header, offset, length) {
    const text = decoder.decode(header.subarray(offset, offset + length))
      .replace(/\0.*$/, "").trim();
    if (!text) return 0;
    if (!/^[0-7]+$/.test(text)) fail();
    const value = Number.parseInt(text, 8);
    if (!Number.isSafeInteger(value)) fail();
    return value;
  }

  function makeHeader(path, size) {
    const {name, prefix} = splitPath(path);
    const header = new Uint8Array(BLOCK);
    putText(header, 0, 100, name);
    putOctal(header, 100, 8, 0o600);
    putOctal(header, 108, 8, 0);
    putOctal(header, 116, 8, 0);
    putOctal(header, 124, 12, size);
    putOctal(header, 136, 12, Math.floor(Date.now() / 1000));
    header.fill(0x20, 148, 156);
    header[156] = 0x30;
    putText(header, 257, 6, "ustar\0");
    putText(header, 263, 2, "00");
    if (prefix) putText(header, 345, 155, prefix);
    const checksum = header.reduce((sum, byte) => sum + byte, 0);
    const check = checksum.toString(8).padStart(6, "0") + "\0 ";
    putText(header, 148, 8, check);
    return header;
  }

  function createTar(files, appName) {
    if (!Array.isArray(files) || !files.length ||
        typeof appName !== "string" || !appName.length)
      fail();
    const rows = [{path: MARKER,
      bytes: encoder.encode(`Kotonoha save archive\nVersion: 1\nGame: ${appName}\n`)}];
    const seen = new Set([MARKER]);
    for (const item of files) {
      if (!item || !safePath(item.path) || item.path === MARKER ||
          seen.has(item.path))
        fail();
      const bytes = item.bytes instanceof Uint8Array
        ? item.bytes : new Uint8Array(item.bytes || []);
      rows.push({path: item.path, bytes});
      seen.add(item.path);
    }
    const total = rows.reduce((sum, row) =>
      sum + BLOCK + Math.ceil(row.bytes.byteLength / BLOCK) * BLOCK, 0) +
      2 * BLOCK;
    const tar = new Uint8Array(total);
    let offset = 0;
    for (const row of rows) {
      tar.set(makeHeader(row.path, row.bytes.byteLength), offset);
      offset += BLOCK;
      tar.set(row.bytes, offset);
      offset += Math.ceil(row.bytes.byteLength / BLOCK) * BLOCK;
    }
    return tar;
  }

  function parseTar(tar, appName, maxBytes = 64 * 1024 * 1024) {
    const bytes = tar instanceof Uint8Array ? tar : new Uint8Array(tar);
    if (bytes.byteLength < 3 * BLOCK || bytes.byteLength % BLOCK) fail();
    const rows = [];
    const seen = new Set();
    let offset = 0;
    let total = 0;
    while (offset + BLOCK <= bytes.byteLength) {
      const header = bytes.subarray(offset, offset + BLOCK);
      if (header.every(byte => byte === 0)) break;
      const check = parseOctal(header, 148, 8);
      let sum = 0;
      for (let i = 0; i < BLOCK; ++i)
        sum += i >= 148 && i < 156 ? 0x20 : header[i];
      if (sum !== check || decoder.decode(header.subarray(257, 263)) !== "ustar\0")
        fail();
      const name = decoder.decode(header.subarray(0, 100))
        .replace(/\0.*$/, "");
      const prefix = decoder.decode(header.subarray(345, 500))
        .replace(/\0.*$/, "");
      const path = prefix ? prefix + "/" + name : name;
      const type = header[156];
      const size = parseOctal(header, 124, 12);
      if (!safePath(path) || seen.has(path) ||
          (type !== 0 && type !== 0x30) ||
          offset + BLOCK + size > bytes.byteLength)
        fail();
      total += size;
      if (total > maxBytes) fail();
      const dataStart = offset + BLOCK;
      rows.push({path, bytes: bytes.slice(dataStart, dataStart + size)});
      seen.add(path);
      offset = dataStart + Math.ceil(size / BLOCK) * BLOCK;
    }
    if (offset + BLOCK > bytes.byteLength ||
        !bytes.subarray(offset, offset + BLOCK).every(byte => byte === 0))
      fail();
    const marker = rows.find(row => row.path === MARKER);
    if (!marker || rows[0] !== marker ||
        decoder.decode(marker.bytes) !==
          `Kotonoha save archive\nVersion: 1\nGame: ${appName}\n`)
      fail();
    return rows.filter(row => row.path !== MARKER);
  }

  return {createTar, parseTar};
});
