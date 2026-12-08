#!/usr/bin/env node
// Runtime exercise of the actual Kotonoha JS cache with deterministic fake
// IndexedDB and HTTP responses. The Playwright test exercises real WASM too.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const source = fs.readFileSync(path.join(__dirname, "..", "..",
    "lib", "web", "KotonohaPreloadCache.js"), "utf8");

function compare(a, b) {
    if (!Array.isArray(a)) return a < b ? -1 : a > b ? 1 : 0;
    for (let i = 0; i < Math.min(a.length, b.length); i++) {
        const v = compare(a[i], b[i]);
        if (v) return v;
    }
    return a.length - b.length;
}
const idbRange = {
    only(value) { return {only: value}; },
    bound(low, high) { return {low, high}; }
};
const tables = new Map();
const indexes = new Map();
// Minimal asynchronous IndexedDB transaction model: upgrade migrations,
// cursor iteration, atomic delete/put, and completion ordering are exercised.
let installedVersion = 0;
let quotaCap = Infinity;
let estimatedQuota = Infinity;
let estimatedUsage = 0;
let storageEstimateCalls = 0;
let storageEstimateUnavailable = false;
let persistenceGranted = false;
let persistenceCalls = 0;
function copyTables() {
    return new Map([...tables].map(([name, rows]) =>
        [name, new Map(rows)]));
}
function copyIndexes() {
    return new Map([...indexes].map(([name, rows]) =>
        [name, new Map(rows)]));
}
const storeNames = {contains(name) {return tables.has(name);}};
function keysForIndex(name, indexName) {
    const fields = indexes.get(name).get(indexName);
    return [...tables.get(name).values()].map(value => ({
        value,
        indexed: Array.isArray(fields) ? fields.map(f => value[f]) : value[fields]
    })).filter(x => x.indexed !== undefined &&
        (!Array.isArray(x.indexed) || x.indexed.every(v => v !== undefined)))
      .sort((a, b) => compare(a.indexed, b.indexed));
}
function createTransaction(names, mode = "readonly") {
    const snapshot = mode === "readonly" ? null : copyTables();
    let pending = 0, completed = false, aborted = false;
    const tx = {
        error: null,
        abort() {
            if (completed || aborted) return;
            aborted = true;
            if (snapshot) {
                tables.clear();
                for (const [name, rows] of snapshot) tables.set(name, rows);
            }
            queueMicrotask(() => tx.onabort?.());
        },
        maybeFinish() {
            if (pending || completed || aborted) return;
            queueMicrotask(() => {
                if (!pending && !completed && !aborted) {
                    completed = true;
                    tx.oncomplete?.();
                }
            });
        },
        enqueue(fn) {
            pending++;
            const req = {result: null, error: null};
            queueMicrotask(() => {
                if (aborted) return;
                try {
                    fn(req);
                    req.onsuccess?.({target: req});
                } catch (error) {
                    req.error = error;
                    tx.error = error;
                    tx.abort();
                } finally {
                    pending--;
                    tx.maybeFinish();
                }
            });
            return req;
        },
        objectStore(name) {
            if (!tables.has(name))
                throw new Error("Missing IndexedDB object store: " + name);
            const store = {
                indexNames: {
                    contains(indexName) {
                        return indexes.get(name).has(indexName);
                    }
                },
                createIndex(indexName, fields) {
                    indexes.get(name).set(indexName, fields);
                },
                put(value) {
                    return tx.enqueue(() => {
                        if (name === "chunks") {
                            const rows = tables.get(name);
                            const existing = rows.get(value.key);
                            const total = [...rows.values()].reduce(
                                (sum, row) => sum + row.length, 0);
                            if (total - (existing?.length || 0) +
                                value.length > quotaCap)
                                throw Object.assign(new Error("Quota exceeded"),
                                    {name: "QuotaExceededError"});
                        }
                        tables.get(name).set(value.key, value);
                    });
                },
                delete(key) {
                    return tx.enqueue(() => tables.get(name).delete(key));
                },
                clear() {
                    return tx.enqueue(() => tables.get(name).clear());
                },
                get(key) {
                    return tx.enqueue(req => {
                        req.result = tables.get(name).get(key);
                    });
                },
                openCursor(range, direction) {
                    return cursorRequest([...tables.get(name).values()]
                        .map(value => ({value, indexed: value.key}))
                        .sort((a, b) => compare(a.indexed, b.indexed)),
                        range, direction, name);
                },
                index(indexName) {
                    return {
                        openCursor(range, direction) {
                            return cursorRequest(
                                keysForIndex(name, indexName),
                                range, direction, name);
                        }
                    };
                }
            };
            return store;
        }
    };
    function cursorRequest(rows, range, direction, name) {
        const filtered = range ? rows.filter(row => {
            if (range.only !== undefined)
                return compare(row.indexed, range.only) === 0;
            return compare(row.indexed, range.low) >= 0 &&
                compare(row.indexed, range.high) <= 0;
        }) : rows;
        if (direction === "prev") filtered.reverse();
        const req = {};
        let position = 0;
        pending++;
        function fire() {
            queueMicrotask(() => {
                if (aborted) return;
                const row = filtered[position];
                if (row) {
                    let continued = false;
                    req.result = {
                        value: row.value,
                        key: row.value.key,
                        update(value) {
                            return tx.enqueue(() =>
                                tables.get(name).set(value.key, value));
                        },
                        continue() {continued = true; position++; fire();}
                    };
                    req.onsuccess?.({target: req});
                    // Real IndexedDB keeps the transaction alive only while a
                    // cursor is active; stop it when the consumer stops early.
                    if (!continued) {
                        pending--;
                        tx.maybeFinish();
                    }
                } else {
                    req.result = null;
                    req.onsuccess?.({target: req});
                    pending--;
                    tx.maybeFinish();
                }
            });
        }
        fire();
        return req;
    }
    tx.maybeFinish();
    return tx;
}
const database = {
    objectStoreNames: storeNames,
    createObjectStore(name) {
        tables.set(name, new Map());
        indexes.set(name, new Map());
        return createTransaction([name], "versionchange").objectStore(name);
    },
    transaction(names, mode) {
        return createTransaction(names, mode);
    }
};
const indexedDB = {
    open(name, version = 1) {
        const req = {result: database, transaction: null};
        queueMicrotask(() => {
            if (installedVersion < version) {
                const tx = createTransaction([], "versionchange");
                req.transaction = tx;
                req.onupgradeneeded?.();
                tx.oncomplete = () => {
                    installedVersion = version;
                    req.onsuccess?.();
                };
                tx.maybeFinish();
            } else {
                req.onsuccess?.();
            }
        });
        return req;
    }
};
let online = true;
let networkFetches = 0;
let activeNetworkFetches = 0;
let abortedNetworkFetches = 0;
let maxConcurrentFetches = 0;
let guide = null;
let malformed = false;
let ignoreRange = false;
let truncateRange = false;
let transientFailures = 0;
let withhold = null;
const archiveRequests = [];
const requestedPaths = [];
let onArchiveRequest;
const base = "https://example.invalid/RealLive/game-assets/";
const files = new Map([
    ["opening.bin", new TextEncoder().encode("Kotonoha opening!")],
    ["later.bin", new TextEncoder().encode("Next story scene")],
    ["future.bin", new TextEncoder().encode("Future scene asset")],
    ["own.bin", new TextEncoder().encode("Own scene asset!")],
    ["n1.bin", new TextEncoder().encode("one")],
    ["n2.bin", new TextEncoder().encode("two")],
    ["n3.bin", new TextEncoder().encode("tre")],
    ["n4.bin", new TextEncoder().encode("for")],
    ["oversized.bin", new Uint8Array(10 * 1024 * 1024)],
    ["retry.bin", new TextEncoder().encode("retry succeeded")],
    ["background.bin", new TextEncoder().encode("speculative background")],
    ["transient.bin", new TextEncoder().encode("retry succeeded")],
    ["resume-a.bin", new TextEncoder().encode("cached before interruption")],
    ["resume-b.bin", new TextEncoder().encode("retried after interruption")],
    ["truncated.bin", new TextEncoder().encode("truncated response")],
    ["cancel.bin", new TextEncoder().encode("shared speculative request")],
    ["orphan.bin", new TextEncoder().encode("cancel this request")],
    ["version.bin", new TextEncoder().encode("version-one-data")],
    ["story.dat", new TextEncoder().encode("LEFT|SHARED|RIGHT")]
]);
async function fetchNetwork(url, options = {}) {
    if (!online) throw new TypeError("Offline");
    const relative = new URL(url).href.slice(base.length);
    requestedPaths.push(relative);
    if (relative === "preload.json") {
        if (!guide) return new Response("", {status: 404});
        return new Response(guide, {status: 200});
    }
    const sourceBytes = files.get(relative);
    if (!sourceBytes) return new Response("", {status: 404});
    if (relative === "story.dat") {
        archiveRequests.push(options.headers?.Range);
        onArchiveRequest?.();
    }
    networkFetches++;
    activeNetworkFetches++;
    if (activeNetworkFetches > maxConcurrentFetches)
        maxConcurrentFetches = activeNetworkFetches;
    try {
        if (withhold) {
            await new Promise((resolve, reject) => {
                const onAbort = () => {
                    abortedNetworkFetches++;
                    reject(Object.assign(new Error("Request aborted"),
                        {name: "AbortError"}));
                };
                options.signal?.addEventListener("abort", onAbort, {once: true});
                withhold.then(() => {
                    options.signal?.removeEventListener("abort", onAbort);
                    resolve();
                }, reject);
            });
        }
    } finally {
        activeNetworkFetches--;
    }
    if (transientFailures > 0) {
        --transientFailures;
        return new Response("retry", {status: 503});
    }
    const range = /^bytes=(\d+)-(\d+)$/.exec(options.headers?.Range || "");
    if (ignoreRange) return new Response(sourceBytes, {status: 200});
    if (!range) {
        return new Response(sourceBytes, {status: 200,
            headers: {"Content-Length": sourceBytes.length,
                "Accept-Ranges": "bytes"}});
    }
    const from = Number(range[1]), to = Number(range[2]);
    if (malformed)
        return new Response(sourceBytes, {status: 200});
    const data = sourceBytes.slice(from, truncateRange ? to : to + 1);
    return new Response(data, {
        status: 206,
        headers: {"Content-Length": data.length,
            "Content-Range": `bytes ${from}-${to}/${sourceBytes.length}`}
    });
}
const browserWindow = {indexedDB, crypto: require("node:crypto").webcrypto,
    navigator: {onLine: true, connection: {saveData: false,
        effectiveType: "4g"}, storage: {
        async persist() {
            persistenceCalls++;
            return persistenceGranted;
        }
    }}, document: {hidden: false}};
vm.runInNewContext(source, {
    window: browserWindow, indexedDB, IDBKeyRange: idbRange,
    URL, TextEncoder, TextDecoder, Uint8Array, Blob, Response, AbortController,
    console,
    navigator: {onLine: true, storage: {
        async estimate() {
            storageEstimateCalls++;
            if (storageEstimateUnavailable)
                throw new Error("storage estimate unavailable");
            return {quota: estimatedQuota, usage: estimatedUsage};
        }
    }}, fetch: fetchNetwork,
    setTimeout, clearTimeout, Date, Math
}, {filename: "KotonohaPreloadCache.js"});
const manager = browserWindow.KotonohaAssetCache;

(async () => {
    const manifest = JSON.stringify({entries: [
        {path: "opening.bin", size: 17},
        {path: "later.bin", size: 16},
        {path: "future.bin", size: 18},
        {path: "own.bin", size: 16},
        {path: "n1.bin", size: 3},
        {path: "n2.bin", size: 3},
        {path: "n3.bin", size: 3},
        {path: "n4.bin", size: 3},
        {path: "oversized.bin", size: 10 * 1024 * 1024},
        {path: "fresh.bin", size: new TextEncoder().encode("Fresh cache item of 24b!").length},
        {path: "quota.bin", size: new TextEncoder().encode("Quota fallback payload...").length},
        {path: "retry.bin", size: files.get("retry.bin").length},
        {path: "background.bin", size: files.get("background.bin").length},
        {path: "transient.bin", size: files.get("transient.bin").length},
        {path: "truncated.bin", size: files.get("truncated.bin").length},
        {path: "cancel.bin", size: files.get("cancel.bin").length},
        {path: "orphan.bin", size: files.get("orphan.bin").length}
    ]});
    assert.throws(() => manager.configure(base, '{"entries":[]}'),
        /manifest/i, "empty HTTP index must be rejected");
    manager.configure(base, manifest);
    const unknownFetches = networkFetches;
    await assert.rejects(manager.fetchJob({
        url: base + "missing.bin", path: "missing.bin",
        fileSize: 1, start: 0, length: 1, full: false
    }), /not listed in manifest/);
    assert.equal(networkFetches, unknownFetches,
        "unindexed file must not initiate HTTP GET");
    await manager.sceneEntered("node-A");
    const file = files.get("opening.bin");
    let reply = await manager.fetchJob({
        url: base + "opening.bin", path: "opening.bin",
        remotePath: "opening.bin", fileSize: file.length,
        start: 0, length: file.length, full: false, discovery: false
    });
    assert.equal(reply.status, 206);
    assert.equal(Buffer.from(reply.bytes).toString(), "Kotonoha opening!");
    assert.equal(networkFetches, 1);
    reply = await manager.fetchJob({
        url: base + "opening.bin", path: "opening.bin",
        remotePath: "opening.bin", fileSize: file.length,
        start: 0, length: file.length, full: false, discovery: false
    });
    assert.equal(reply.status, 206);
    assert.equal(networkFetches, 1,
        "second read must be fully served from IndexedDB");

    const dump = await manager.buildPreload();
    assert.equal(dump.entries.length, 1);
    assert.equal(dump.entries[0].path, "opening.bin");
    assert(dump.nodes["node-A"].assets.some(x => x.path === "opening.bin"),
        "console dump should attribute fetched ranges to the active node");
    assert.equal(dump.entries[0].ranges[0][1], file.length);
    guide = JSON.stringify({...dump, entries: [
        ...dump.entries, {path: "later.bin", ranges: [[0, 16]]}
    ], nodes: {
        "node-A": {assets: [{path: "opening.bin"},
                {path: "own.bin", ranges: [[4, 8]]}],
            next: [{id: "node-B", weight: 10},
                {id: "cand1", weight: 99}, // dangling edge must be ignored
                {id: "cand2", weight: 5},
                {id: "cand3", weight: 4},
                {id: "cand4", weight: 3},
                {id: "node-B", weight: -1}]},
        "node-B": {assets: [{path: "future.bin"}], next: ["node-C"]},
        "node-C": {assets: [{path: "background.bin"}], next: []},
        "cand2": {assets: [{path: "n1.bin"}], next: []},
        "cand3": {assets: [{path: "n2.bin"}], next: []},
        "cand4": {assets: [{path: "n3.bin"}], next: []},
        "cand5": {assets: [{path: "n4.bin"}], next: []}
    }});
    let resolveHold;
    withhold = new Promise(resolve => {resolveHold = resolve;});
    let finished = false;
    const boot = manager.preloadIfPresent().then(() => {finished = true;});
    await new Promise(resolve => setTimeout(resolve, 0));
    assert(!finished, "engine boot cannot release before the required range");
    resolveHold();
    await boot;
    withhold = null;
    assert(finished);
    assert.equal(Buffer.from(await manager.readRange(
        "later.bin", 0, 16)).toString(), "Next story scene");
    assert.equal(networkFetches, 2,
        "preload should fetch only missing chunks");

    manager.onFirstFrame();
    await manager.startBackgroundPreload();
    assert.equal(Buffer.from(await manager.readRange(
        "own.bin", 4, 8)).toString(), "scene as");
    assert.equal(await manager.readRange("future.bin", 0, 18), null);
    assert.equal(await manager.readRange("n1.bin", 0, 3), null);
    assert.equal(await manager.readRange("n2.bin", 0, 3), null);
    assert.equal(await manager.readRange("n3.bin", 0, 3), null,
        "fourth successor must not be prefetched");
    assert.equal(await manager.readRange("n4.bin", 0, 3), null,
        "unlinked successor must not be prefetched");
    assert.equal(networkFetches, 3, "no bytes from unresolved branches");
    browserWindow.document.hidden = true;
    await manager.sceneEntered("node-B");
    assert.equal(await manager.readRange("future.bin", 0, 18), null,
        "hidden tabs pause demand-independent downloads");
    assert.equal(await manager.readRange("background.bin", 0, 21), null);
    browserWindow.document.hidden = false;
    browserWindow.navigator.connection.saveData = true;
    await manager.sceneEntered("node-B");
    assert.equal(await manager.readRange("future.bin", 0, 18), null,
        "data saver disables speculative transfers");
    browserWindow.navigator.connection.saveData = false;
    let releasePrediction;
    withhold = new Promise(resolve => {releasePrediction = resolve;});
    const requestOrderStart = requestedPaths.length;
    const prediction = manager.sceneEntered("node-B", ["n4.bin"]);
    await new Promise(resolve => setTimeout(resolve, 10));
    assert(activeNetworkFetches >= 2,
        "predictive prefetch should fetch independent next-node assets concurrently");
    releasePrediction();
    await prediction;
    withhold = null;
    assert.deepEqual(requestedPaths.slice(requestOrderStart, requestOrderStart + 3),
        ["n4.bin", "background.bin", "future.bin"],
        "runtime oracle and branch-safe successor assets precede current-scene assets");
    assert.equal(Buffer.from(await manager.readRange(
        "future.bin", 0, 18)).toString(), "Future scene asset");
    assert.equal(Buffer.from(await manager.readRange(
        "background.bin", 0, files.get("background.bin").length)).toString(),
        "speculative background");
    const graphDump = await manager.buildPreload();
    assert(graphDump.nodes["node-A"].next.includes("node-B"),
        "console dump should record observed story-node transitions");

    online = false;
    manager.configure(base, manifest);
    assert.equal(await manager.preloadIfPresent(), true,
        "offline boot must reuse the cached guide and all chunks");
    assert.equal(networkFetches, 6,
        "offline restore must not fetch any asset again");

    // A required boot range that fails must stay a hard startup gate, while a
    // later explicit preload attempt can recover the same manifest and scope.
    online = true;
    browserWindow.navigator.onLine = true;
    const savedGuide = guide;
    const transientBytes = files.get("transient.bin");
    const transientManifest = JSON.stringify({entries: [
        {path: "transient.bin", size: transientBytes.length}
    ]});
    manager.configure(base, transientManifest);
    const transientManifestHash = (await manager.buildPreload()).manifestHash;
    guide = JSON.stringify({
        schemaVersion: 1,
        manifestHash: transientManifestHash,
        entries: [{path: "transient.bin", ranges: [[0, transientBytes.length]]}],
        nodes: {}
    });
    transientFailures = 1;
    await assert.rejects(manager.preloadIfPresent(),
        "failed required preload must reject rather than release startup");
    assert.equal(await manager.readRange(
        "transient.bin", 0, transientBytes.length), null,
        "failed required bytes must not appear cached");
    assert.equal(await manager.preloadIfPresent(), true,
        "retrying the required preload should recover after a transient error");
    assert.equal(Buffer.from(await manager.readRange(
        "transient.bin", 0, transientBytes.length)).toString(),
    "retry succeeded");
    guide = savedGuide;
    manager.configure(base, manifest);

    online = false;
    browserWindow.navigator.onLine = false;
    await assert.rejects(manager.fetchJob({
        url: base + "retry.bin", path: "retry.bin", remotePath: "retry.bin",
        fileSize: files.get("retry.bin").length, start: 0,
        length: files.get("retry.bin").length, full: false, discovery: false
    }), /Offline/);
    browserWindow.navigator.onLine = true;
    online = true;
    const recovered = await manager.fetchJob({
        url: base + "retry.bin", path: "retry.bin", remotePath: "retry.bin",
        fileSize: files.get("retry.bin").length, start: 0,
        length: files.get("retry.bin").length, full: false, discovery: false
    });
    assert.equal(Buffer.from(recovered.bytes).toString(), "retry succeeded",
        "a missing offline asset recovers on demand after reconnect");

    // A content update can preserve path and byte length. The manifest's
    // strong hash must still create a new cache scope and prevent stale reuse.
    const versionOne = files.get("version.bin");
    const versionOneHash = require("node:crypto").createHash("sha256")
        .update(versionOne).digest("hex");
    const revisionOne = JSON.stringify({entries: [{
        path: "version.bin", size: versionOne.length, sha256: versionOneHash
    }]});
    manager.configure(base, revisionOne);
    const firstRevision = await manager.fetchJob({
        url: base + "version.bin", path: "version.bin",
        remotePath: "version.bin", fileSize: versionOne.length,
        start: 0, length: versionOne.length, full: false, discovery: false
    });
    assert.equal(Buffer.from(firstRevision.bytes).toString(), "version-one-data");
    const versionTwo = new TextEncoder().encode("version-two-data");
    assert.equal(versionTwo.length, versionOne.length,
        "revision fixture intentionally keeps the same size");
    files.set("version.bin", versionTwo);
    const versionTwoHash = require("node:crypto").createHash("sha256")
        .update(versionTwo).digest("hex");
    manager.configure(base, JSON.stringify({entries: [{
        path: "version.bin", size: versionTwo.length, sha256: versionTwoHash
    }]}));
    const secondRevision = await manager.fetchJob({
        url: base + "version.bin", path: "version.bin",
        remotePath: "version.bin", fileSize: versionTwo.length,
        start: 0, length: versionTwo.length, full: false, discovery: false
    });
    assert.equal(Buffer.from(secondRevision.bytes).toString(), "version-two-data",
        "same-size asset updates must not reuse bytes from an older manifest");

    // If the cache has no guide/manifest and there is no network,
    // startup cannot falsely report successful mandatory preload.
    online = false;
    browserWindow.navigator.onLine = false;
    manager.configure("https://example.invalid/Other/game-assets/", manifest);
    await assert.rejects(manager.preloadIfPresent());

    online = true;
    browserWindow.navigator.onLine = true;
    manager.configure(base, manifest);
    malformed = true;
    await assert.rejects(manager.fetchJob({
        url: base + "oversized.bin", path: "oversized.bin",
        remotePath: "oversized.bin", fileSize: 10 * 1024 * 1024,
        start: 0, length: 64, full: false, discovery: false
    }), /exceed|Range/i);
    malformed = false;
    truncateRange = true;
    await assert.rejects(manager.fetchJob({
        url: base + "truncated.bin", path: "truncated.bin",
        remotePath: "truncated.bin", fileSize: files.get("truncated.bin").length,
        start: 0, length: files.get("truncated.bin").length,
        full: false, discovery: false
    }), /incomplete file/);
    assert.equal(await manager.readRange(
        "truncated.bin", 0, files.get("truncated.bin").length), null,
        "truncated response must never be published as a cache hit");
    truncateRange = false;
    const resumed = await manager.fetchJob({
        url: base + "truncated.bin", path: "truncated.bin",
        remotePath: "truncated.bin", fileSize: files.get("truncated.bin").length,
        start: 0, length: files.get("truncated.bin").length,
        full: false, discovery: false
    });
    assert.equal(Buffer.from(resumed.bytes).toString(), "truncated response");

    // A server ignoring Range for a large archive must be canceled before its
    // body enters memory or either cache tier.
    ignoreRange = true;
    await assert.rejects(manager.fetchJob({
        url: base + "oversized.bin", path: "oversized.bin",
        remotePath: "oversized.bin", fileSize: 10 * 1024 * 1024,
        start: 0, length: 64, full: false, discovery: false
    }), /Range required/);
    ignoreRange = false;
    assert.equal(await manager.readRange("oversized.bin", 0, 64), null,
        "ignored large range must never be persisted");

    // Transient server failures retry with bounded backoff; a successful
    // response then follows the ordinary verified range path.
    transientFailures = 2;
    const retryData = await manager.fetchJob({
        url: base + "transient.bin", path: "transient.bin",
        remotePath: "transient.bin",
        fileSize: files.get("transient.bin").length, start: 0,
        length: files.get("transient.bin").length, full: false, discovery: false
    });
    assert.equal(Buffer.from(retryData.bytes).toString(), "retry succeeded");
    assert.equal(transientFailures, 0);
    assert((await manager.getCacheStats()).demandBytes > 0);

    // LRU: the most recently accessed chunk survives while old blocks
    // are removed to satisfy a configurable, cross-game byte limit.
    manager.configure(base, manifest); // Releases boot pins from old session.
    browserWindow.KotonohaCacheMaxBytes = 51;
    await manager.readRange("later.bin", 0, 16);
    await new Promise(resolve => setTimeout(resolve, 12));
    const freshData = new TextEncoder().encode("Fresh cache item of 24b!");
    files.set("fresh.bin", freshData);
    await manager.fetchJob({
        url: base + "fresh.bin", path: "fresh.bin",
        remotePath: "fresh.bin", fileSize: freshData.length,
        start: 0, length: freshData.length, full: false, discovery: false
    });
    await manager.whenWritesSettled();
    let stats = await manager.getCacheStats();
    assert(stats.usageBytes <= 51, "cache cannot exceed its configured limit");
    assert.equal(await manager.readRange("opening.bin", 0, 17), null,
        "oldest chunk should have been evicted");
    assert.equal(Buffer.from(await manager.readRange("later.bin", 0, 16))
        .toString(), "Next story scene",
        "recently read chunk should survive oldest-first eviction");

    // Browser quota can be lower than the configured limit or estimate.
    // A quota rejection must evict more old chunks and retry the write.
    browserWindow.KotonohaCacheMaxBytes = 256;
    quotaCap = 48;
    const quotaData = new TextEncoder().encode("Quota fallback payload...");
    files.set("quota.bin", quotaData);
    await manager.fetchJob({
        url: base + "quota.bin", path: "quota.bin",
        remotePath: "quota.bin", fileSize: quotaData.length,
        start: 0, length: quotaData.length, full: false, discovery: false
    });
    await manager.whenWritesSettled();
    stats = await manager.getCacheStats();
    assert(stats.usageBytes <= 48, "quota retry must free oldest chunks");
    assert.equal(Buffer.from(await manager.readRange(
        "quota.bin", 0, quotaData.length)).toString(),
        "Quota fallback payload...");

    // The mandatory guide must pin all boot chunks while filling them.
    quotaCap = Infinity;
    browserWindow.KotonohaCacheMaxBytes = 35;
    manager.configure(base, manifest);
    assert.equal(await manager.preloadIfPresent(), true);
    assert.equal(Buffer.from(await manager.readRange(
        "opening.bin", 0, 17)).toString(), "Kotonoha opening!");
    assert.equal(Buffer.from(await manager.readRange(
        "later.bin", 0, 16)).toString(), "Next story scene");
    stats = await manager.getCacheStats();
    assert(stats.usageBytes <= 35);
    browserWindow.KotonohaCacheMaxBytes = 20;
    await assert.rejects(manager.preloadIfPresent(),
        /Mandatory preload exceeds cache limit/,
        "boot must fail if the required assets cannot fit in cache");

    // Verify concurrent mandatory preload dispatch across uncached chunks.
    browserWindow.KotonohaCacheMaxBytes = 1024;
    const parallelScope = "https://example.invalid/Parallel/game-assets/";
    manager.configure(parallelScope, manifest);
    const parallelDump = await manager.buildPreload();
    guide = JSON.stringify({
        ...parallelDump,
        entries: [
            {path: "opening.bin", ranges: [[0, 17]]},
            {path: "later.bin", ranges: [[0, 16]]},
            {path: "future.bin", ranges: [[0, 18]]},
            {path: "own.bin", ranges: [[0, 16]]}
        ],
        nodes: {}
    });
    maxConcurrentFetches = 0;
    let releaseParallel;
    withhold = new Promise(resolve => { releaseParallel = resolve; });
    const parallelBoot = manager.preloadIfPresent();
    await new Promise(resolve => setTimeout(resolve, 10));
    assert(maxConcurrentFetches >= 4,
        "mandatory boot preload must dispatch missing chunks concurrently");
    releaseParallel();
    assert.equal(await parallelBoot, true);
    withhold = null;

    // An obsolete scene must abort its active network request, not merely
    // abandon queued work. A demand subscriber keeps a shared GET alive.
    manager.configure(base, manifest);
    const cancelGuide = await manager.buildPreload();
    guide = JSON.stringify({...cancelGuide, entries: [], nodes: {
        orphan: {assets: ["orphan.bin"], next: []},
        shared: {assets: ["cancel.bin"], next: []},
        empty: {assets: [], next: []}
    }});
    await manager.preparePreload();
    manager.onFirstFrame();
    let releaseCancellation;
    withhold = new Promise(resolve => {releaseCancellation = resolve;});
    const abortedBefore = abortedNetworkFetches;
    const orphanScene = manager.sceneEntered("orphan");
    await new Promise(resolve => setTimeout(resolve, 10));
    assert.equal(activeNetworkFetches, 1);
    await manager.sceneEntered("empty");
    await orphanScene;
    assert.equal(abortedNetworkFetches, abortedBefore + 1,
        "scene change must abort an orphaned speculative GET");
    assert.equal(await manager.readRange(
        "orphan.bin", 0, files.get("orphan.bin").length), null);

    const sharedScene = manager.sceneEntered("shared");
    await new Promise(resolve => setTimeout(resolve, 10));
    const sharedFetches = networkFetches;
    const demand = manager.fetchJob({
        url: base + "cancel.bin", path: "cancel.bin",
        remotePath: "cancel.bin", fileSize: files.get("cancel.bin").length,
        start: 0, length: files.get("cancel.bin").length,
        full: false, discovery: false
    });
    await manager.sceneEntered("empty");
    assert.equal(networkFetches, sharedFetches,
        "demand must join the speculative GET, not issue a second GET");
    assert.equal(abortedNetworkFetches, abortedBefore + 1,
        "scene change must not abort the demand subscriber");
    releaseCancellation();
    await sharedScene;
    assert.equal(Buffer.from((await demand).bytes).toString(),
        "shared speculative request");
    withhold = null;

    // With no guide, an explicit script oracle still drives scene prefetch.
    assert.equal(typeof manager.preparePreload, "function");
    assert.equal(typeof manager.startBackgroundPreload, "function");
    assert.equal(typeof manager.onFirstFrame, "function");
    delete browserWindow.KotonohaCacheMaxBytes;
    quotaCap = Infinity;
    manager.configure(base, manifest);
    const warmBefore = networkFetches;
    await manager.startBackgroundPreload();
    await manager.whenWritesSettled();
    assert.equal(networkFetches, warmBefore,
        "no background download without a known scene");
    guide = null;
    assert.equal(await manager.preloadIfPresent(), false);
    online = false;
    assert.equal(await manager.preloadIfPresent(), false,
        "known guide absence permits offline boot for the same revision");
    online = true;
    // Reconfigure since the preceding empty-scene test called the idle hook.
    manager.configure(base, manifest);
    await manager.sceneEntered("runtime-script", ["n4.bin"]);
    assert.equal(await manager.readRange("n4.bin", 0, 3), null,
        "runtime oracle waits until the first frame");
    manager.onFirstFrame();
    await manager.startBackgroundPreload();
    assert.equal(Buffer.from(await manager.readRange("n4.bin", 0, 3)).toString(),
        "for", "runtime oracle can prefetch without preload.json");
    assert.equal(await manager.readRange("n3.bin", 0, 3), null,
        "an unpredicted asset is not fetched");
    const offlineProgress = [];
    assert((await manager.requestOfflineDownload((done, total, cached, complete) =>
        offlineProgress.push({done, total, cached, complete}))) > 0,
        "explicit offline download must warm the catalog after startup");
    assert(offlineProgress.length > 0 &&
        offlineProgress.at(-1).complete &&
        offlineProgress.at(-1).done === offlineProgress.at(-1).total &&
        offlineProgress.at(-1).cached > 0,
    "explicit download reports completion after catalog chunks are cached");
    for (const entry of JSON.parse(manifest).entries) {
        if (!entry.size) continue;
        const expected = Math.min(entry.size, 1024 * 1024);
        const chunk = await manager.readRange(entry.path, 0, expected);
        assert(chunk && chunk.byteLength === expected,
            "background warming must persist " + entry.path);
    }
    persistenceGranted = false;
    assert.equal(await manager.requestPersistence(), false,
        "denied persistence request is a best-effort failure");
    const callsAfterDenial = persistenceCalls;
    persistenceGranted = true;
    assert.equal(await manager.requestPersistence(), true,
        "a denied automatic request can be retried and granted later");
    assert.equal(persistenceCalls, callsAfterDenial + 1,
        "retry must call navigator.storage.persist again");
    assert.equal(await manager.requestPersistence(), true);
    assert.equal(persistenceCalls, callsAfterDenial + 1,
        "a granted persistence request is memoized");

    // An interrupted full-catalog download retains completed chunks. A retry
    // should fill only missing bytes and report completion without refetching
    // assets already committed to the cache.
    const resumableManifest = JSON.stringify({entries: [
        {path: "resume-a.bin", size: files.get("resume-a.bin").length},
        {path: "resume-b.bin", size: files.get("resume-b.bin").length}
    ]});
    manager.configure(base, resumableManifest);
    manager.onFirstFrame();
    transientFailures = 1;
    const interruptedProgress = [];
    await manager.requestOfflineDownload((done, total, cached, complete) =>
        interruptedProgress.push({done, total, cached, complete}));
    await manager.whenWritesSettled();
    assert(interruptedProgress.length > 0 &&
        !interruptedProgress.at(-1).complete &&
        interruptedProgress.at(-1).cached > 0,
    "interrupted catalog download reports incomplete progress and retains bytes");
    const fetchesBeforeResume = networkFetches;
    const resumedProgress = [];
    await manager.requestOfflineDownload((done, total, cached, complete) =>
        resumedProgress.push({done, total, cached, complete}));
    await manager.whenWritesSettled();
    assert(resumedProgress.at(-1).complete &&
        resumedProgress.at(-1).done === resumedProgress.at(-1).total,
    "retry completes the interrupted offline catalog download");
    assert.equal(networkFetches - fetchesBeforeResume, 1,
        "retry fetches the missing file without redownloading cached chunks");

    // The per-origin cache can be smaller than the full catalog. Each file
    // fits individually, but LRU evicts the first while the second is stored.
    // The download must not claim offline completion in that state.
    await manager.clear();
    browserWindow.KotonohaCacheMaxBytes = Math.max(
        files.get("resume-a.bin").length,
        files.get("resume-b.bin").length);
    manager.configure(base, resumableManifest);
    manager.onFirstFrame();
    const capacityProgress = [];
    await manager.requestOfflineDownload((done, total, cached, complete) =>
        capacityProgress.push({done, total, cached, complete}));
    await manager.whenWritesSettled();
    assert(capacityProgress.length > 0 &&
        !capacityProgress.at(-1).complete,
    "catalog larger than persistent cache capacity must remain incomplete");
    assert((await manager.getCacheStats()).usageBytes <=
        browserWindow.KotonohaCacheMaxBytes,
    "offline catalog still respects the persistent cache capacity");
    delete browserWindow.KotonohaCacheMaxBytes;

    // An archive hint warms only the indexed entry. When the entry is used,
    // its exact demand read must survive cancellation of the old scene.
    const archive = files.get("story.dat");
    manager.configure(base, JSON.stringify({
        entries: [{path: "story.dat", size: archive.length}]
    }));
    manager.onFirstFrame();
    let releaseArchive;
    withhold = new Promise(resolve => { releaseArchive = resolve; });
    const startedArchive = new Promise(resolve => { onArchiveRequest = resolve; });
    const warmArchive = manager.sceneEntered("archive-choice", [
        {path: "story.dat", ranges: [[5, 6]]}
    ]);
    await Promise.race([
        startedArchive,
        warmArchive.then(() => { throw new Error("Archive warm GET did not start"); })
    ]);
    const fromArchive = manager.fetchJob({
        path: "story.dat", url: base + "story.dat", start: 5, length: 6,
        fileSize: archive.length
    });
    await manager.sceneEntered("archive-chosen", []);
    releaseArchive();
    withhold = null;
    await warmArchive;
    assert.equal(Buffer.from((await fromArchive).bytes).toString(), "SHARED");
    assert.deepEqual(archiveRequests, ["bytes=5-10"],
        "demand must share the GET without fetching adjacent routes");
    assert.equal(await manager.readRange("story.dat", 12, 5), null);

    const hash = require("node:crypto").createHash("sha256").update(file).digest("hex");
    const revision = {entries: [{path: "opening.bin", size: file.length, sha256: hash}]};
    const job = {url: base + "opening.bin", path: "opening.bin",
        fileSize: file.length, start: 0, length: file.length};
    manager.configure(base, JSON.stringify(revision));
    await manager.fetchJob(job);
    await manager.whenWritesSettled();
    revision.entries.push({path: "later.bin", size: 16});
    manager.configure(base, JSON.stringify(revision));
    const beforeRevision = networkFetches;
    assert.deepEqual(Buffer.from((await manager.fetchJob(job)).bytes), Buffer.from(file));
    assert.equal(networkFetches, beforeRevision, "unchanged verified file survives update");
    revision.entries[0].sha256 = "0".repeat(64);
    manager.configure(base, JSON.stringify(revision));
    await assert.rejects(manager.fetchJob(job), /hash/);
    assert.equal(await manager.readRange(job.path, 0, file.length), null);

    // Explicit clear must remove persisted bytes, recency, observed ranges
    // and cached documents while leaving the current manifest config usable.
    revision.entries[0].sha256 = hash;
    manager.configure(base, JSON.stringify(revision));
    await manager.fetchJob(job);
    await manager.whenWritesSettled();
    assert((await manager.getCacheStats()).usageBytes > 0);
    assert.equal(typeof browserWindow.KotonohaClearAssetCache, "function");
    await browserWindow.KotonohaClearAssetCache();
    const cleared = await manager.getCacheStats();
    assert.equal(cleared.usageBytes, 0, "clear must empty persistent storage");
    assert.equal(cleared.recentBytes, 0, "clear must empty the memory window");
    assert.equal(await manager.readRange(job.path, 0, file.length), null,
        "cleared bytes must not remain readable");
    assert.equal((await manager.buildPreload()).entries.length, 0,
        "clear must drop observed asset ranges");
    const refetched = await manager.fetchJob(job);
    assert.deepEqual(Buffer.from(refetched.bytes), Buffer.from(file),
        "reads after clear must refill from the network");

    // A storage estimate is only advisory, but available space should cap
    // persistent writes while the demand response still reaches the engine.
    await manager.clear();
    estimatedQuota = 100;
    estimatedUsage = 90;
    manager.configure(base, JSON.stringify({
        entries: [{path: "opening.bin", size: file.length}]
    }));
    const estimatedJob = {...job, fileSize: file.length};
    const demandUnderPressure = await manager.fetchJob(estimatedJob);
    assert.deepEqual(Buffer.from(demandUnderPressure.bytes), Buffer.from(file),
        "low estimated storage must not interrupt the active demand read");
    await manager.whenWritesSettled();
    assert(storageEstimateCalls > 0,
        "default cache policy consults navigator.storage.estimate");
    assert.equal((await manager.getCacheStats()).usageBytes, 0,
        "estimated headroom prevents exceeding browser storage availability");

    // Once storage becomes available again, reconfiguration refreshes the
    // estimate and the missing range is fetched/persisted normally.
    estimatedQuota = 1024 * 1024;
    estimatedUsage = 0;
    manager.configure(base, JSON.stringify({
        entries: [{path: "opening.bin", size: file.length}]
    }));
    await manager.fetchJob(estimatedJob);
    await manager.whenWritesSettled();
    assert.deepEqual(Buffer.from(await manager.readRange(
        "opening.bin", 0, file.length)), Buffer.from(file),
        "a later read recovers and persists after quota availability returns");

    // Browsers may reject estimate() entirely. A later real quota error must
    // still evict an old asset and retry without interrupting demand reads.
    const noEstimateData = files.get("later.bin");
    storageEstimateUnavailable = true;
    quotaCap = file.length;
    manager.configure(base, JSON.stringify({
        entries: [{path: "later.bin", size: noEstimateData.length}]
    }));
    const noEstimateJob = {
        ...job, url: base + "later.bin", path: "later.bin",
        remotePath: "later.bin", fileSize: noEstimateData.length,
        length: noEstimateData.length
    };
    const demandWithoutEstimate = await manager.fetchJob(noEstimateJob);
    assert.deepEqual(Buffer.from(demandWithoutEstimate.bytes),
        Buffer.from(noEstimateData),
        "estimate rejection must not interrupt a demand response");
    await manager.whenWritesSettled();
    assert.deepEqual(Buffer.from(await manager.readRange(
        "later.bin", 0, noEstimateData.length)), Buffer.from(noEstimateData),
        "actual quota pressure after estimate rejection evicts and retries");
    const committedRows = [...tables.get("chunks").values()];
    assert(committedRows.some(row => row.path === "later.bin") &&
        !committedRows.some(row => row.path === "opening.bin"),
        "quota retry must evict the old block and commit the new one");
    assert((await manager.getCacheStats()).usageBytes <= file.length,
        "fallback after estimate rejection still respects actual quota");
    storageEstimateUnavailable = false;
    quotaCap = Infinity;

    console.log("Kotonoha persistent IndexedDB/preload/LRU runtime tests passed.");
})().catch(error => {
    console.error(error);
    process.exitCode = 1;
});

// Console-path check: with a real local manifest and a playthrough trace,
// exercise the same KotonohaAssetCache functions the DevTools console calls
// (configure/recordFetch/KotonohaSceneEntered/buildPreload) and validate the
// emitted preload.json graph. No C++ code generates the guide.
if (process.env.PRELOAD_MANIFEST && process.env.PRELOAD_TRACE) {
  (async () => {
    const manifestText = fs.readFileSync(process.env.PRELOAD_MANIFEST, "utf8");
    const trace = JSON.parse(fs.readFileSync(process.env.PRELOAD_TRACE, "utf8"));
    const consoleWindow = {
      KotonohaCppPrefetchActive: false,
      indexedDB,
      KotonohaCacheMaxBytes: 2 * 1024 * 1024 * 1024
    };
    const consoleSandbox = {
      window: consoleWindow, indexedDB, IDBKeyRange: idbRange,
      URL, TextEncoder, TextDecoder, Uint8Array, Blob, Response,
      AbortController, console, navigator: {onLine: true}, fetch: fetchNetwork,
       setTimeout, clearTimeout, Date, Math
    };
    vm.createContext(consoleSandbox);
    vm.runInContext(source, consoleSandbox, {filename: "KotonohaPreloadCache.js"});
    const cache = consoleWindow.KotonohaAssetCache;
    const scope = "https://local.invalid/kaigen/game-assets/";
    cache.configure(scope, manifestText);

    for (const step of trace.nodes) {
      consoleWindow.KotonohaSceneEntered(step.node);
      for (const asset of step.assets) {
        const length = Math.min(asset.length || 4096, 65536);
        cache.recordFetch(asset.path, asset.offset || 0, new Uint8Array(length));
      }
    }

    const preload = await cache.buildPreload();
    assert.equal(preload.schemaVersion, 1);
    assert(preload.entries.length > 0, "console guide must contain downloaded ranges");
    const nodeIds = Object.keys(preload.nodes);
    for (const step of trace.nodes)
      assert(nodeIds.includes(step.node), "console guide must contain visited node " + step.node);
    let edges = 0;
    for (const node of Object.values(preload.nodes))
      edges += node.next.length;
    assert(edges >= trace.nodes.length - 1,
        "console guide must record observed transitions as next edges");
    const first = preload.nodes[trace.nodes[0].node];
    assert(first.assets.length > 0, "first node must own recorded assets");

    if (process.env.PRELOAD_OUTPUT)
      fs.writeFileSync(process.env.PRELOAD_OUTPUT,
                       JSON.stringify(preload, null, 2) + "\n");
    console.log("console preload graph: " + preload.entries.length +
                " entries, " + nodeIds.length + " nodes, " + edges + " edges");
  })().catch(error => {
    console.error("console preload check failed:", error);
    process.exitCode = 1;
  });
}
