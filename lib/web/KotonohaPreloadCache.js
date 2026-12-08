// Kotonoha HTTP asset cache. Never touches /save or local-folder assets.
// preload.json is a dump of successfully fetched ranges, not manifest contents.
(function() {
    "use strict";
    const DB_NAME = "KotonohaAssetCache";
    const DB_VERSION = 3;
    const MAX_PRELOAD_JSON = 2 * 1024 * 1024;
    const NO_PRELOAD = "404";
    const CHUNK_SIZE = 1024 * 1024;
    const pending = new Set();
    const observed = new Map();
    let baseURL = null;
    let scope = null;
    let manifestHash = null;
    let dbPromise = null;
    let indexedSizes = new Map();
    let indexedPaths = new Map();
    let blockHashes = new Map();
    let activeNode = null;
    let activeOracle = null;
    let observedNodes = new Map();
    let sceneGraph = new Map();
    // Compact, cached serialization of `nodes` consumed by the C++
    // Prefetch::Scheduler in Runtime::init(). Same origin as the JS graph, so
    // both pathways agree on which ids are valid manifest assets.
    let prefetchGraphText = "";
    let predictionController = null;
    const PREDICTION_BUDGET = 8 * CHUNK_SIZE;
    // Downloaded bytes are kept in IndexedDB until the user clears site data.
    // The cap follows the origin's real quota instead of a fixed 2 GiB LRU
    // window, so a played game stays permanently cached. An explicit
    // window.KotonohaCacheMaxBytes still overrides it on constrained devices.
    const DEFAULT_CACHE_LIMIT = Number.MAX_SAFE_INTEGER;
    const MIN_QUOTA_HEADROOM = 8 * CHUNK_SIZE;
    const LIMIT_TTL_MS = 5000;
    const protectedBootRanges = new Map();
    const inFlightTouches = new Set();
    let cacheWriteTail = Promise.resolve();
    let lastAccessClock = 0;
    let cachedLimit = null;
    let cachedLimitAt = 0;
    let persistencePromise = null;
    // Bytes just downloaded stay in a bounded memory window until IndexedDB
    // commits. Demand reads return immediately and never re-download a range
    // merely because its write is still in flight.
    const RECENT_BYTES_LIMIT = 64 * CHUNK_SIZE;
    const recentBytes = new Map();
    let recentBytesTotal = 0;
    const inFlightFetches = new Map();
    const abortError = () => Object.assign(new Error("Aborted"),
        {name: "AbortError"});
    let cacheGeneration = 0;
    let clearTask = null;
    let transferStats = {};
    function recentKey(path, start) {
        return scope + "|" + canonical(path) + "@" + start;
    }
    function rememberRecent(path, start, bytes) {
        if (!bytes || !bytes.byteLength) return;
        const key = recentKey(path, start);
        const old = recentBytes.get(key);
        if (old) recentBytesTotal -= old.byteLength;
        recentBytes.set(key, bytes.slice());
        recentBytesTotal += bytes.byteLength;
        while (recentBytesTotal > RECENT_BYTES_LIMIT) {
            const oldest = recentBytes.keys().next().value;
            if (oldest === undefined) break;
            recentBytesTotal -= recentBytes.get(oldest).byteLength;
            recentBytes.delete(oldest);
        }
    }
    function forgetRecent(path, start) {
        const key = recentKey(path, start);
        const old = recentBytes.get(key);
        if (!old) return;
        recentBytesTotal -= old.byteLength;
        recentBytes.delete(key);
    }
    function recentFor(path, start, length) {
        const prefix = scope + "|" + canonical(path) + "@";
        const available = [];
        for (const [key, bytes] of recentBytes) {
            if (!key.startsWith(prefix)) continue;
            const at = Number(key.slice(prefix.length));
            if (!Number.isSafeInteger(at) || at + bytes.byteLength <= start ||
                at >= start + length)
                continue;
            available.push({at, bytes});
        }
        if (!available.length) return null;
        // Advance an absolute cursor: overlapping copies must never be
        // concatenated, otherwise a partial slice would look like a full hit.
        available.sort((a, b) => a.at - b.at);
        const output = new Uint8Array(length);
        let written = 0;
        for (const {at, bytes} of available) {
            if (written >= length) break;
            const offset = start + written - at;
            if (offset < 0 || offset >= bytes.byteLength) continue;
            const count = Math.min(length - written, bytes.byteLength - offset);
            output.set(bytes.subarray(offset, offset + count), written);
            written += count;
        }
        return written === length ? output : null;
    }
    function nextAccessStamp() {
        const now = Date.now();
        lastAccessClock = now > lastAccessClock ? now : lastAccessClock + 1;
        return lastAccessClock;
    }
    const cacheLimit = () => {
        const custom = Number(window.KotonohaCacheMaxBytes);
        return Number.isSafeInteger(custom) && custom > 0
            ? custom : DEFAULT_CACHE_LIMIT;
    };
    // Ask the browser to mark this origin as persistent. Without the hint the
    // UA may discard IndexedDB under pressure even while quota is available.
    // Best effort only: never awaited by startup or by any asset read.
    function ensurePersistentStorage() {
        if (persistencePromise) return persistencePromise;
        const storage = window.navigator?.storage;
        if (!storage || typeof storage.persist !== "function")
            return Promise.resolve(false);
        persistencePromise = Promise.resolve()
            .then(() => storage.persist())
            .then(granted => {
                if (!granted) persistencePromise = null;
                return !!granted;
            })
            .catch(error => {
                persistencePromise = null;
                console.warn("[Kotonoha] Persistent storage unavailable:", error);
                return false;
            });
        return persistencePromise;
    }
    const isQuotaError = error =>
        error?.name === "QuotaExceededError" ||
        /quota|disk full/i.test(String(error?.message || ""));
    function serializeWrite(task) {
        const next = cacheWriteTail.then(task);
        cacheWriteTail = next.catch(() => {});
        return next;
    }
    function isBootProtected(row) {
        const key = typeof row.path === "string" ? canonical(row.path) : "";
        if (!key) return false;
        for (const [pinScope, pinned] of protectedBootRanges) {
            const hashMark = pinScope.indexOf("#");
            const shaPrefix = hashMark >= 0 ? pinScope.slice(0, hashMark + 1) + "sha256:" : "";
            if (row.scope !== pinScope &&
                !(shaPrefix && String(row.scope || "").startsWith(shaPrefix)))
                continue;
            const ranges = pinned.get(key);
            if (ranges && ranges.some(([start, length]) =>
                row.start < start + length && row.start + row.length > start))
                return true;
        }
        return false;
    }

    function validPath(path) {
        return typeof path === "string" && path.length > 0 &&
            path.length <= 4096 && !path.startsWith("/") &&
            !path.includes("\\") && !path.includes(":") &&
            !path.includes("\0") &&
            path.split("/").every(part => part && part !== "." && part !== "..");
    }
    function canonical(path) {
        return path.toLowerCase();
    }
    function fileURL(path) {
        if (!validPath(path)) throw new Error("Invalid asset path: " + path);
        return new URL(path.split("/").map(encodeURIComponent).join("/"), baseURL);
    }
    // Non-cryptographic change token; manifest metadata is versioned as a unit.
    // Future manifests should provide strong per-file content hashes.
    function fingerprint(value) {
        let a = 2166136261, b = 2246822519;
        for (let i = 0; i < value.length; ++i) {
            const c = value.charCodeAt(i);
            a = Math.imul(a ^ c, 16777619);
            b = Math.imul(b ^ c, 3266489917);
        }
        return (a >>> 0).toString(16).padStart(8, "0") +
            (b >>> 0).toString(16).padStart(8, "0");
    }
    function configure(url, manifest) {
        if (typeof manifest !== "string" || !manifest.length)
            throw new Error("HTTP(S) game assets require a non-empty manifest");
        const parsed = JSON.parse(manifest);
        if (!parsed || !Array.isArray(parsed.entries) || !parsed.entries.length)
            throw new Error("HTTP manifest must list at least one asset");
        const sizes = new Map();
        const paths = new Map();
        const hashes = new Map();
        const isHash = value => typeof value === "string" &&
            /^[0-9a-f]{64}$/.test(value);
        for (const entry of parsed.entries) {
            if (!entry || !validPath(entry.path) ||
                !Number.isSafeInteger(entry.size) || entry.size < 0 ||
                sizes.has(canonical(entry.path)))
                throw new Error("Invalid or duplicate HTTP manifest entry");
            sizes.set(canonical(entry.path), entry.size);
            paths.set(canonical(entry.path), entry.path);
            if (entry.blocks !== undefined) {
                if (entry.blockSize !== CHUNK_SIZE || !Array.isArray(entry.blocks) ||
                    entry.blocks.length !== Math.ceil(entry.size / CHUNK_SIZE) ||
                    !entry.blocks.every(isHash))
                    throw new Error("Invalid manifest block index");
                hashes.set(canonical(entry.path), entry.blocks);
            } else if (entry.size <= CHUNK_SIZE && isHash(entry.sha256)) {
                hashes.set(canonical(entry.path), [entry.sha256]);
            }
        }
        baseURL = new URL(url).href;
        stopBackgroundPreload();
        backgroundResult = null;
        firstFrameSeen = false;
        offlineDownloadRequested = false;
        manifestHash = fingerprint(manifest);
        scope = baseURL + "#" + manifestHash;
        observed.clear();
        protectedBootRanges.clear();
        // Never reuse in-memory bytes or flights from a previous source.
        recentBytes.clear();
        recentBytesTotal = 0;
        for (const flight of inFlightFetches.values())
            flight.controller.abort();
        inFlightFetches.clear();
        activeNode = null;
        activeOracle = null;
        observedNodes.clear();
        sceneGraph.clear();
        prefetchGraphText = "";
        // A new origin/manifest invalidates any sampled quota limit.
        cachedLimit = null;
        cachedLimitAt = 0;
        ensurePersistentStorage();
        if (predictionController) predictionController.abort();
        predictionController = null;
        indexedSizes = sizes;
        indexedPaths = paths;
        blockHashes = hashes;
        transferStats = {demandBytes: 0, speculativeBytes: 0, cacheHitBytes: 0};
    }
    function openDB() {
        if (!dbPromise) {
            dbPromise = new Promise((resolve, reject) => {
                if (!window.indexedDB) {
                    reject(new Error("IndexedDB is not available"));
                    return;
                }
                const req = indexedDB.open(DB_NAME, DB_VERSION);
                req.onupgradeneeded = () => {
                    const db = req.result;
                    if (!db.objectStoreNames.contains("chunks")) {
                        const store = db.createObjectStore("chunks", { keyPath: "key" });
                        store.createIndex("byFileStart",
                            ["scope", "path", "start"]);
                    }
                    let records;
                    if (!db.objectStoreNames.contains("records")) {
                        records = db.createObjectStore("records", { keyPath: "key" });
                        records.createIndex("byScope", "scope");
                    } else {
                        records = req.transaction.objectStore("records");
                    }
                    if (!records.indexNames.contains("byLastAccess"))
                        records.createIndex("byLastAccess", ["lastAccess", "key"]);
                    if (!db.objectStoreNames.contains("documents"))
                        db.createObjectStore("documents", {keyPath: "key"});
                    if (!db.objectStoreNames.contains("cacheStats"))
                        db.createObjectStore("cacheStats", {keyPath: "key"});
                    // Migrate old records once. Only tiny metadata rows are
                    // enumerated; the binary chunks are never loaded here.
                    let total = 0;
                    const cursorRequest = records.openCursor();
                    cursorRequest.onsuccess = () => {
                        const cursor = cursorRequest.result;
                        if (cursor) {
                            const row = cursor.value;
                            total += Number(row.length) || 0;
                            if (!Number.isFinite(row.lastAccess)) {
                                row.lastAccess = 0;
                                cursor.update(row);
                            }
                            cursor.continue();
                        } else {
                            req.transaction.objectStore("cacheStats").put({
                                key: "total", bytes: total
                            });
                        }
                    };
                };
                req.onsuccess = () => resolve(req.result);
                req.onerror = () => reject(req.error ||
                    new Error("Unable to open IndexedDB"));
                req.onblocked = () => reject(new Error("IndexedDB upgrade blocked"));
            }).catch(error => {
                dbPromise = null;
                throw error;
            });
        }
        return dbPromise;
    }
    function storeDocument(kind, url, text) {
        return serializeWrite(async () => {
            const db = await openDB();
            return new Promise((resolve, reject) => {
                const tx = db.transaction("documents", "readwrite");
                tx.objectStore("documents").put({
                    key: kind + ":" + url,
                    text,
                    storedAt: Date.now()
                });
                tx.oncomplete = () => resolve();
                tx.onabort = () => reject(tx.error ||
                    new Error("Metadata write aborted"));
                tx.onerror = () => reject(tx.error ||
                    new Error("Metadata write failed"));
            });
        });
    }
    async function loadDocument(kind, url) {
        try {
            const db = await openDB();
            return await new Promise((resolve, reject) => {
                const req = db.transaction("documents", "readonly")
                    .objectStore("documents").get(kind + ":" + url);
                req.onsuccess = () => resolve(req.result?.text || null);
                req.onerror = () => reject(req.error);
            });
        } catch (error) {
            console.warn("[Kotonoha] Cached metadata unavailable:", error);
            return null;
        }
    }
    // Indexed file listing remains available to the VFS when offline.
    async function storeManifest(url, text) {
        if (clearTask) await clearTask;
        await storeDocument("manifest", url, text);
    }
    function cachedManifest(url) {
        return loadDocument("manifest", url);
    }
    function totalCacheBytes() {
        return openDB().then(db => new Promise((resolve, reject) => {
            const tx = db.transaction("cacheStats", "readonly");
            const req = tx.objectStore("cacheStats").get("total");
            req.onsuccess = () => resolve(Math.max(0, req.result?.bytes || 0));
            req.onerror = () => reject(req.error);
        }));
    }
    async function effectiveLimit() {
        let limit = cacheLimit();
        // An explicit cap is authoritative: skip the async storage probe on
        // every write, which is a large part of first-load latency.
        if (limit !== DEFAULT_CACHE_LIMIT) return limit;
        const now = Date.now();
        if (cachedLimit !== null && now - cachedLimitAt < LIMIT_TTL_MS)
            return cachedLimit;
        // navigator.storage.estimate is approximate, so leave headroom.
        // Only the Kotonoha chunks can be reclaimed; never touch saves.
        const estimate = await navigator.storage?.estimate?.().catch(() => null);
        if (estimate && Number.isFinite(estimate.quota) &&
            Number.isFinite(estimate.usage)) {
            const current = await totalCacheBytes();
            const available = Math.max(0, estimate.quota - estimate.usage -
                Math.min(MIN_QUOTA_HEADROOM, estimate.quota * 0.05));
            limit = Math.min(limit, Math.max(0, current + available));
        }
        cachedLimit = limit;
        cachedLimitAt = now;
        return limit;
    }
    // Oldest-first transaction. Deleting the chunk and its metadata in the
    // same transaction avoids orphaned entries and broken accounting.
    async function evictLRU(bytesNeeded, exceptKey = null) {
        if (bytesNeeded <= 0) return 0;
        const db = await openDB();
        return new Promise((resolve, reject) => {
            const tx = db.transaction(["chunks", "records", "cacheStats"], "readwrite");
            const records = tx.objectStore("records");
            const chunks = tx.objectStore("chunks");
            const stats = tx.objectStore("cacheStats");
            let freed = 0;
            let baseline = 0;
            let failure = null;
            stats.get("total").onsuccess = event => {
                baseline = Math.max(0, event.target.result?.bytes || 0);
                const cursorReq = records.index("byLastAccess").openCursor();
                cursorReq.onsuccess = () => {
                    const cursor = cursorReq.result;
                    if (!cursor || freed >= bytesNeeded) {
                        stats.put({key: "total",
                            bytes: Math.max(0, baseline - freed)});
                        return;
                    }
                    const row = cursor.value;
                    if (row.key !== exceptKey && !isBootProtected(row)) {
                        chunks.delete(row.key);
                        records.delete(row.key);
                        forgetRecent(row.path, row.start);
                        freed += row.length || 0;
                    }
                    cursor.continue();
                };
            };
            tx.oncomplete = () => resolve(freed);
            tx.onabort = () => reject(failure || tx.error ||
                new Error("LRU eviction failed"));
            tx.onerror = () => {};
        });
    }
    function commitRange(path, start, bytes, limit, writeScope) {
        const dbReady = openDB();
        return dbReady.then(db => new Promise((resolve, reject) => {
            const length = bytes.byteLength;
            const keyPath = canonical(path);
            const key = JSON.stringify([writeScope, keyPath, start, length]);
            const tx = db.transaction(["chunks", "records", "cacheStats"],
                "readwrite");
            const records = tx.objectStore("records");
            const chunks = tx.objectStore("chunks");
            const stats = tx.objectStore("cacheStats");
            let failure = null;
            const fail = reason => {
                failure = new Error(reason);
                tx.abort();
            };
            stats.get("total").onsuccess = event => {
                const baseline = Math.max(0, event.target.result?.bytes || 0);
                records.get(key).onsuccess = old => {
                    const previous = old.target.result?.length || 0;
                    const needed = Math.max(0, baseline - previous + length - limit);
                    let freed = 0;
                    const finish = () => {
                        if (baseline - previous + length - freed > limit) {
                            fail("Not enough space for mandatory cache data");
                            return;
                        }
                        const lastAccess = nextAccessStamp();
                        chunks.put({key, scope: writeScope, path: keyPath,
                            start, length, bytes});
                        records.put({key, scope: writeScope, path, start,
                            length, lastAccess});
                        stats.put({key: "total",
                            bytes: Math.max(0, baseline - previous + length - freed)});
                    };
                    if (!needed) {
                        finish();
                        return;
                    }
                    const cursorReq = records.index("byLastAccess").openCursor();
                    cursorReq.onsuccess = () => {
                        const cursor = cursorReq.result;
                        if (!cursor || freed >= needed) {
                            finish();
                            return;
                        }
                        const row = cursor.value;
                        if (row.key !== key && !isBootProtected(row)) {
                            chunks.delete(row.key);
                            records.delete(row.key);
                            forgetRecent(row.path, row.start);
                            freed += row.length || 0;
                        }
                        cursor.continue();
                    };
                };
            };
            tx.oncomplete = () => resolve();
            tx.onabort = () => reject(failure || tx.error ||
                new Error("Cache write aborted"));
            tx.onerror = () => {};
        }));
    }
    function storeRange(path, start, data, writeScope = scope) {
        if (!writeScope || !validPath(path)) return Promise.reject(
            new Error("Asset cache is not configured"));
        const length = data.byteLength;
        if (!Number.isSafeInteger(start) || start < 0 ||
            !length || length > 8 * CHUNK_SIZE ||
            start + length > Number.MAX_SAFE_INTEGER)
            return Promise.reject(new Error("Invalid cache range"));
        const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
        // Serialize writes and cleanups within this tab. IndexedDB readwrite
        // transactions serialize updates from other tabs.
        return serializeWrite(async () => {
            const key = JSON.stringify([writeScope, canonical(path), start, length]);
            const limit = await effectiveLimit();
            if (length > limit) throw new Error("Asset exceeds cache limit");
            for (let attempt = 0; attempt < 3; ++attempt) {
                try {
                    await commitRange(path, start, bytes, limit, writeScope);
                    return;
                } catch (error) {
                    if (!isQuotaError(error) || attempt === 2) throw error;
                    // Quota may be lower than storage.estimate(). Reclaim
                    // extra old chunks and retry the atomic write.
                    const freed = await evictLRU(
                        Math.max(length * (attempt + 1), MIN_QUOTA_HEADROOM), key);
                    if (!freed) throw error;
                }
            }
        });
    }
    function touchChunk(key) {
        return openDB().then(db => new Promise((resolve, reject) => {
            const tx = db.transaction("records", "readwrite");
            const records = tx.objectStore("records");
            records.get(key).onsuccess = event => {
                const row = event.target.result;
                if (row) {
                    row.lastAccess = nextAccessStamp();
                    records.put(row);
                }
            };
            tx.oncomplete = () => resolve();
            tx.onabort = () => reject(tx.error);
            tx.onerror = () => {};
        }));
    }
    async function getCacheStats() {
        return {usageBytes: await totalCacheBytes(),
            maxBytes: cacheLimit(), recentBytes: recentBytesTotal, ...transferStats};
    }
    // Drops every asset byte and document this cache owns. Saves and the
    // Browser's other origins are untouched; the current manifest config is
    // kept so reads after the clear can refill from the network on demand.
    function clear() {
        if (clearTask) return clearTask;
        // Stop queues as well as the current GETs: a catalog worker can
        // be between transfers when the cache is cleared.
        ++cacheGeneration;
        stopBackgroundPreload();
        backgroundResult = null;
        offlineDownloadRequested = false;
        for (const flight of inFlightFetches.values())
            flight.controller.abort();
        inFlightFetches.clear();
        clearTask = clearStoredAssets().finally(() => { clearTask = null; });
        return clearTask;
    }
    async function clearStoredAssets() {
        while (pending.size) await Promise.all([...pending]);
        await cacheWriteTail;
        recentBytes.clear();
        recentBytesTotal = 0;
        observed.clear();
        observedNodes.clear();
        sceneGraph.clear();
        prefetchGraphText = "";
        activeNode = null;
        activeOracle = null;
        protectedBootRanges.clear();
        inFlightTouches.clear();
        cachedLimit = null;
        cachedLimitAt = 0;
        transferStats = {demandBytes: 0, speculativeBytes: 0, cacheHitBytes: 0};
        const db = await openDB();
        return new Promise((resolve, reject) => {
            const stores = ["chunks", "records", "cacheStats", "documents"];
            const tx = db.transaction(stores, "readwrite");
            for (const name of stores) tx.objectStore(name).clear();
            tx.oncomplete = () => resolve();
            tx.onabort = () => reject(tx.error ||
                new Error("Asset cache clear aborted"));
            tx.onerror = () => {};
        });
    }
    // Return the most recent slice covering the position. Older larger
    // slices may still cover it if a newer short probe overlaps their start.
    async function coveringRange(path, position, readScope) {
        const db = await openDB();
        return new Promise((resolve, reject) => {
            const tx = db.transaction("chunks", "readonly");
            const index = tx.objectStore("chunks").index("byFileStart");
            const limit = IDBKeyRange.bound(
                [readScope, canonical(path), 0], [readScope, canonical(path), position]);
            const request = index.openCursor(limit, "prev");
            request.onsuccess = () => {
                const cursor = request.result;
                if (!cursor) return resolve(null);
                const row = cursor.value;
                if (row.start + row.length > position)
                    return resolve(row);
                cursor.continue();
            };
            request.onerror = () => reject(request.error ||
                new Error("Cache read failed"));
        });
    }
    async function readRange(path, start, length) {
        if (clearTask) await clearTask;
        if (!scope || !validPath(path) ||
            !Number.isSafeInteger(start) || start < 0 ||
            !Number.isSafeInteger(length) || length <= 0 ||
            length > CHUNK_SIZE || start + length > Number.MAX_SAFE_INTEGER)
            return null;
        const fresh = recentFor(path, start, length);
        if (fresh) return fresh;
        const output = new Uint8Array(length);
        const readScope = scope;
        const generation = cacheGeneration;
        let written = 0;
        while (written < length) {
            const position = start + written;
            const hash = blockHashes.get(canonical(path))?.[Math.floor(position / CHUNK_SIZE)];
            let row = hash && await coveringRange(path, position, baseURL + "#sha256:" + hash);
            if (!row) row = await coveringRange(path, position, readScope);
            if (!row || readScope !== scope || generation !== cacheGeneration)
                return null;
            const bytes = row.bytes instanceof Blob ?
                new Uint8Array(await row.bytes.arrayBuffer()) :
                new Uint8Array(row.bytes);
            if (generation !== cacheGeneration || readScope !== scope)
                return null;
            const within = position - row.start;
            const count = Math.min(length - written, row.length - within);
            if (count <= 0 || within + count > bytes.length) return null;
            output.set(bytes.subarray(within, within + count), written);
            written += count;
            // Refresh recency asynchronously so read-only cache hits return
            // bytes immediately without blocking on a readwrite fsync.
            if (!inFlightTouches.has(row.key)) {
                inFlightTouches.add(row.key);
                const touch = touchChunk(row.key).catch(() => {})
                    .finally(() => inFlightTouches.delete(row.key));
                pending.add(touch);
                touch.finally(() => pending.delete(touch));
            }
        }
        return output;
    }
    function remember(path, start, length) {
        if (!observed.has(path)) observed.set(path, []);
        observed.get(path).push([start, length]);
        if (activeNode) {
            const node = observedNodes.get(activeNode);
            if (node) {
                if (!node.assets.has(path)) node.assets.set(path, []);
                node.assets.get(path).push([start, length]);
            }
        }
    }
    function recordFetch(path, offset, bytes) {
        if (clearTask || !scope || !validPath(path) || !bytes || !bytes.byteLength)
            return;
        // Called only after C++ validates a completed HTTP response.
        const snapshot = bytes.slice();
        rememberRecent(path, offset, snapshot);
        remember(path, offset, snapshot.byteLength);
        const task = storeRange(path, offset, snapshot)
            .catch(error => console.warn(
                "[Kotonoha] Cannot persist downloaded range:", error));
        pending.add(task);
        task.finally(() => pending.delete(task));
    }
    // Read a bounded response without accepting a server that ignores Range
    // and unexpectedly sends a multi-gigabyte archive. Content-Length alone
    // is insufficient: enforce the limit while consuming the stream.
    async function readBoundedResponse(response, limit) {
        const declared = Number(response.headers.get("content-length") || 0);
        if (declared > limit)
            throw new Error("HTTP response exceeds allowed range size");
        if (!response.body || typeof response.body.getReader !== "function") {
            if (declared <= 0)
                throw new Error("Cannot safely stream an unbounded HTTP response");
            const bytes = new Uint8Array(await response.arrayBuffer());
            if (bytes.byteLength > limit)
                throw new Error("HTTP response exceeded range size");
            return bytes;
        }
        const reader = response.body.getReader();
        const chunks = [];
        let consumed = 0;
        try {
            while (true) {
                const next = await reader.read();
                if (next.done) break;
                consumed += next.value.byteLength;
                if (consumed > limit)
                    throw new Error("HTTP response exceeded range size");
                chunks.push(next.value);
            }
        } catch (error) {
            await reader.cancel().catch(() => {});
            throw error;
        } finally {
            reader.releaseLock();
        }
        const bytes = new Uint8Array(consumed);
        let at = 0;
        for (const chunk of chunks) {
            bytes.set(chunk, at);
            at += chunk.byteLength;
        }
        return bytes;
    }

    // Fetch transport for FetchAssetProvider's queued HEAD and byte-range
    // jobs. The same IndexedDB cache serves demand reads and boot preloads.
    async function fetchJobUncached(job) {
        if (!scope) throw new Error("HTTP asset cache is not configured");
        const {path, start, length, full, discovery} = job;
        const recordPath = validPath(job.remotePath) ? job.remotePath : path;
        const requestScope = scope;
        if (!validPath(path) || !indexedSizes.has(canonical(path)))
            throw new Error("Asset not listed in manifest: " + path);
        if (discovery)
            throw new Error("Manifest-only HTTP source cannot discover assets");
        if (!Number.isSafeInteger(job.fileSize) ||
            job.fileSize !== indexedSizes.get(canonical(path)))
            throw new Error("HTTP asset size differs from manifest");
        if (!full && (!Number.isSafeInteger(start) || start < 0 ||
            !Number.isSafeInteger(length) || length <= 0 ||
            start + length > Number.MAX_SAFE_INTEGER))
            throw new Error("Invalid fetch byte range");

        // Discovery must obtain authoritative remote metadata. Cache entries
        // cannot prove that an unknown file exists or determine its size.
        if (!discovery && !full && length <= CHUNK_SIZE) {
            try {
                const cached = await readRange(path, start, length);
                if (job.signal?.aborted) throw abortError();
                if (cached && scope === requestScope) {
                    // Synthesize exactly the Range response the C++ validator
                    // expects. The indexed manifest provides the total size.
                    const total = job.fileSize;
                    if (!Number.isSafeInteger(total) ||
                        start + length > total)
                        throw new Error("Missing indexed file size");
                    if (!job.speculative)
                        remember(recordPath, start, length);
                    transferStats.cacheHitBytes += cached.length;
                    return {
                        status: 206,
                        bytes: cached,
                        headers: "Content-Range: bytes " + start + "-" +
                            (start + length - 1) + "/" + total + "\r\n"
                    };
                }
            } catch (error) {
                if (error.name === "AbortError") throw error;
                console.warn("[Kotonoha] IndexedDB cache read failed:", error);
            }
        }
        const headers = {};
        if (!full) headers.Range = `bytes=${start}-${start + length - 1}`;
        // No HTTP conditional caching here: persistent byte caching is
        // versioned by the manifest, and responses are Range-validated.
        const networkFetch = (async () => {
            const response = await fetch(job.url, {
                method: discovery && full ? "HEAD" : "GET",
                headers, cache: "no-store", signal: job.signal
            });
            const responseHeaders = ["Content-Length", "Accept-Ranges",
                "Content-Range", "ETag"].map(name => {
                    const value = response.headers.get(name);
                    return value == null ? "" : name + ": " + value + "\r\n";
                }).join("");
            if (discovery && full)
                return {status: response.status, bytes: new Uint8Array(0),
                    headers: responseHeaders};
            // Avoid buffering huge error bodies into the WASM bridge.
            if (response.status !== 200 && response.status !== 206)
                return {status: response.status, bytes: new Uint8Array(0),
                    headers: responseHeaders};
            if (!full && response.status === 200 &&
                (start !== 0 || job.fileSize > 8 * CHUNK_SIZE)) {
                await response.body?.cancel();
                throw new Error("HTTP Range required for " + path);
            }
            const bytes = await readBoundedResponse(response,
                response.status === 206 ? length : 8 * CHUNK_SIZE);
            if (job.signal?.aborted) throw abortError();
            if (requestScope !== scope) throw new Error("Asset source changed");
            if (job.speculative) transferStats.speculativeBytes += bytes.length;
            else transferStats.demandBytes += bytes.length;
            // Persist only validated ranges. C++ performs the definitive
            // Content-Range and byte-length validation before accepting data.
            const expected = "bytes " + start + "-" +
                (start + length - 1) + "/" + job.fileSize;
            const isValidRange = !full && !discovery &&
                response.status === 206 &&
                response.headers.get("Content-Range") === expected &&
                bytes.length === length;
            const fullSmall = !discovery && response.status === 200 &&
                bytes.length === job.fileSize && (full || start === 0);
            if (!isValidRange && !fullSmall)
                throw new Error("Invalid HTTP Range or incomplete file: " + path);
            if ((isValidRange || fullSmall) && requestScope === scope) {
                // Return bytes before any IndexedDB commit. The bounded memory
                // window answers immediate rereads while the durable write
                // finishes in the background and never delays first frame.
                const origin = fullSmall ? 0 : start;
                for (let part = 0; part < bytes.length; part += CHUNK_SIZE) {
                    const slice = bytes.slice(part, part + CHUNK_SIZE);
                    const offset = origin + part;
                    const hash = blockHashes.get(canonical(path))?.[offset / CHUNK_SIZE];
                    let writeScope = requestScope;
                    if (hash && slice.length === Math.min(CHUNK_SIZE, job.fileSize - offset)
                        && window.crypto?.subtle) {
                        const digest = new Uint8Array(await window.crypto.subtle.digest("SHA-256", slice));
                        if (job.signal?.aborted) throw abortError();
                        if (requestScope !== scope) throw new Error("Asset source changed");
                        const hex = Array.from(digest, b => b.toString(16).padStart(2, "0")).join("");
                        if (hex !== hash) throw new Error("Invalid asset block hash: " + path);
                        writeScope = baseURL + "#sha256:" + hash;
                    }
                    rememberRecent(path, origin + part, slice);
                    if (recordPath !== path)
                        rememberRecent(recordPath, origin + part, slice);
                    if (!job.speculative) remember(recordPath, origin + part, slice.byteLength);
                    const task = storeRange(recordPath, origin + part, slice, writeScope)
                        .catch(error => console.warn(
                            "[Kotonoha] Cannot persist HTTP bytes:", error));
                    pending.add(task);
                    task.finally(() => pending.delete(task));
                }
            }
            return {status: response.status, bytes,
                headers: responseHeaders};
        })();
        return networkFetch;
    }

    // One flight covers RAM lookup, IndexedDB lookup and the network GET, so a
    // demand read and a warmer asking for the same bytes never duplicate work.
    function subscribeFetch(flight, signal) {
        if (signal?.aborted)
            return Promise.reject(abortError());
        const subscriber = {};
        flight.subscribers.add(subscriber);
        return new Promise((resolve, reject) => {
            let settled = false;
            const release = () => {
                signal?.removeEventListener("abort", abort);
                flight.subscribers.delete(subscriber);
                if (!flight.settled && !flight.subscribers.size) {
                    if (inFlightFetches.get(flight.key) === flight)
                        inFlightFetches.delete(flight.key);
                    flight.controller.abort();
                }
            };
            const abort = () => {
                if (settled) return;
                settled = true;
                release();
                reject(abortError());
            };
            signal?.addEventListener("abort", abort, {once: true});
            flight.promise.then(value => {
                if (settled) return;
                settled = true;
                release();
                resolve(value);
            }, error => {
                if (settled) return;
                settled = true;
                release();
                reject(error);
            });
        });
    }
    function fetchJob(job) {
        if (clearTask) return clearTask.then(() => fetchJob(job));
        if (!job || !scope) return fetchJobUncached(job);
        if (job.signal?.aborted)
            return Promise.reject(abortError());
        const flightKey = scope + "|" + job.url + "|" +
            (job.full ? "full" : job.start + ":" + job.length) +
            (job.discovery ? "|head" : "");
        let flight = inFlightFetches.get(flightKey);
        if (flight) {
            if (!job.speculative) flight.job.speculative = false;
            return subscribeFetch(flight, job.signal);
        }
        const requestScope = scope;
        const controller = new AbortController();
        flight = {key: flightKey, controller, subscribers: new Set(), settled: false,
            job: {...job, signal: controller.signal}, promise: null};
        flight.promise = (async () => {
            for (let attempt = 0; ; ++attempt) {
                if (controller.signal.aborted)
                    throw abortError();
                try {
                    const result = await fetchJobUncached(flight.job);
                    if (![408, 429, 502, 503, 504].includes(result.status) ||
                        attempt === 2 || flight.job.speculative)
                        return result;
                } catch (error) {
                    // Fetch and a disconnected response stream reject with a
                    // TypeError. Integrity, quota and permanent errors do not.
                    if (error.name !== "TypeError" || attempt === 2 ||
                        flight.job.speculative ||
                        window.navigator?.onLine === false)
                        throw error;
                }
                await new Promise((resolve, reject) => {
                    const onAbort = () => {
                        clearTimeout(timer);
                        reject(abortError());
                    };
                    const timer = setTimeout(() => {
                        controller.signal.removeEventListener("abort", onAbort);
                        resolve();
                    }, 250 * 2 ** attempt);
                    controller.signal.addEventListener("abort", onAbort, {once: true});
                    if (controller.signal.aborted) onAbort();
                });
                if (requestScope !== scope)
                    throw new Error("Asset source changed");
            }
        })();
        inFlightFetches.set(flightKey, flight);
        flight.promise.then(() => {
            flight.settled = true;
            if (inFlightFetches.get(flightKey) === flight)
                inFlightFetches.delete(flightKey);
        }, () => {
            flight.settled = true;
            if (inFlightFetches.get(flightKey) === flight)
                inFlightFetches.delete(flightKey);
        });
        return subscribeFetch(flight, job.signal);
    }

    async function listDownloaded() {
        await Promise.all([...pending]);
        const ranges = new Map();
        const collect = (path, offset, length) => {
            if (!validPath(path) || !Number.isSafeInteger(offset) ||
                !Number.isSafeInteger(length) || length <= 0) return;
            const key = canonical(path);
            if (!ranges.has(key)) ranges.set(key, {path, parts: []});
            ranges.get(key).parts.push([offset, length]);
        };
        try {
            const db = await openDB();
            await new Promise((resolve, reject) => {
                const tx = db.transaction("records", "readonly");
                const index = tx.objectStore("records").index("byScope");
                const request = index.openCursor(IDBKeyRange.only(scope));
                request.onsuccess = () => {
                    const cursor = request.result;
                    if (!cursor) return resolve();
                    collect(cursor.value.path, cursor.value.start,
                        cursor.value.length);
                    cursor.continue();
                };
                request.onerror = () => reject(request.error);
            });
        } catch (error) {
            console.warn("[Kotonoha] Cache metadata unavailable:", error);
        }
        for (const [path, parts] of observed) {
            for (const [start, length] of parts) collect(path, start, length);
        }
        return [...ranges].sort(([a], [b]) => a.localeCompare(b))
            .map(([, entry]) => {
                const {path, parts} = entry;
                parts.sort((a, b) => a[0] - b[0]);
                const merged = [];
                for (const [start, length] of parts) {
                    const last = merged[merged.length - 1];
                    if (last && start <= last[0] + last[1])
                        last[1] = Math.max(last[0] + last[1],
                            start + length) - last[0];
                    else merged.push([start, length]);
                }
                return {path, ranges: merged};
            });
    }
    // Line-oriented view of `nodes` for the C++ Scheduler. Kept deliberately
    // dependency-free (no JSON parser on the hot path) and bounded: ids are
    // capped at 512 by the preload validator, paths at 4096 by validPath().
    function serializePrefetchGraph() {
        const clean = value => typeof value === "string"
            ? value.replace(/[\t\n\r]/g, " ").slice(0, 4096) : "";
        const lines = [];
        for (const [id, node] of sceneGraph) {
            const nodeId = clean(id);
            if (!nodeId || !node) continue;
            lines.push("N\t" + nodeId);
            for (const asset of Array.isArray(node.assets) ? node.assets : []) {
                const path = typeof asset === "string" ? asset : asset?.path;
                if (validPath(path) && !/[\t\n\r]/.test(path))
                    lines.push("A\t" + path);
            }
            for (const next of Array.isArray(node.next) ? node.next : []) {
                const nextId = typeof next === "string" ? next : next?.id;
                const weight = typeof next === "string"
                    ? 1 : Number(next?.weight ?? 1);
                if (typeof nextId === "string" && nextId &&
                    Number.isFinite(weight) && weight > 0)
                    lines.push("X\t" + clean(nextId) + "\t" + weight);
            }
        }
        return lines.join("\n");
    }
    // First-run seed: a manifest has no `nodes` graph yet, so without this the
    // C++ Scheduler never dispatches anything. Derive a bounded, manifest-only
    // graph: "*" covers boot assets and every selected asset is also its own
    // node so a runtime that reports asset paths as scene ids predicts well.
    // A real preload.json graph always takes precedence over this seed.
    const MANIFEST_GRAPH_NODES = 256;
    const MANIFEST_GRAPH_BOOT_ASSETS = 3;
    function manifestPrefetchGraph() {
        if (sceneGraph.size) return prefetchGraphText;
        const entries = [...indexedPaths.values()].sort();
        const scripts = entries.filter(path =>
            /\.(?:nsb|ks|scn|ast|txt|utf|scf|json)$/i.test(path));
        const chosen = (scripts.length ? scripts : entries)
            .slice(0, MANIFEST_GRAPH_NODES);
        if (!chosen.length) return "";
        const lines = ["N\t*"];
        for (const path of chosen.slice(0, MANIFEST_GRAPH_BOOT_ASSETS))
            lines.push("A\t" + path);
        for (const path of chosen)
            lines.push("N\t" + path, "A\t" + path);
        return lines.join("\n");
    }

    function dumpedNodes() {
        const result = Object.create(null);
        for (const [id, node] of observedNodes) {
            result[id] = {
                assets: [...node.assets].map(([path, ranges]) =>
                    ({path, ranges})),
                next: [...node.next]
            };
        }
        return result;
    }
    async function buildPreload() {
        if (!baseURL) throw new Error("Choose HTTP(S) before exporting preload");
        return {
            schemaVersion: 1,
            generatedAt: new Date().toISOString(),
            manifestHash,
            entries: await listDownloaded(),
            nodes: dumpedNodes()
        };
    }
    async function dumpPreload() {
        const preload = await buildPreload();
        const blob = new Blob([JSON.stringify(preload, null, 2) + "\n"],
            {type: "application/json"});
        const objectURL = URL.createObjectURL(blob);
        const link = document.createElement("a");
        link.href = objectURL;
        link.download = "preload.json";
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(objectURL), 1000);
        console.info("[Kotonoha] Exported preload.json with",
            preload.entries.length, "downloaded asset(s)");
        return preload;
    }
    async function fetchRequiredRange(path, start, length, signal) {
        const indexedSize = indexedSizes.get(canonical(path));
        if (indexedSize === undefined || start < 0 || length <= 0 ||
            start + length > indexedSize)
            throw new Error("Preload asset/range not listed in manifest: " + path);
        if (signal?.aborted) return;
        // Stop scheduling on cancellation. A demand reader can still finish
        // the same bounded in-flight transfer.
        const response = await fetchJob({path, start, length, fileSize: indexedSize,
            url: fileURL(indexedPaths.get(canonical(path))).href,
            speculative: true, signal});
        if (response.status !== 206 && response.status !== 200)
            throw new Error("Cannot warm " + path + ": HTTP " + response.status);
        await Promise.all([...pending]);
    }
    // Only a 404 establishes that there is no boot guide. A network failure
    // may use a cached guide for the exact manifest revision.
    async function preparePreload() {
        if (clearTask) await clearTask;
        if (!scope) throw new Error("Asset cache is not configured");
        const generation = cacheGeneration;
        const preloadScope = scope;
        const checkSource = () => {
            if (generation !== cacheGeneration || preloadScope !== scope)
                throw abortError();
        };
        const url = new URL("preload.json", baseURL);
        let response;
        let source;
        try {
            response = await fetch(url, {cache: "no-store"});
        } catch (error) {
            // When offline, reuse the last validated boot guide for the
            // exact version of the indexed manifest.
            source = await loadDocument("preload", preloadScope);
            checkSource();
            if (source === NO_PRELOAD) return false;
            if (!source) {
                // A cold offline install cannot establish whether a required
                // guide exists. Do not bypass the mandatory boot barrier.
                throw error;
            }
            console.info("[Kotonoha] Using cached preload.json offline");
        }
        checkSource();
        if (response) {
            if (response.status === 404) {
                await storeDocument("preload", preloadScope, NO_PRELOAD).catch(() => {});
                checkSource();
                return false;
            }
            if (!response.ok) throw new Error(
                "Cannot fetch preload.json (HTTP " + response.status + ")");
            source = new TextDecoder().decode(
                await readBoundedResponse(response, MAX_PRELOAD_JSON));
        }
        checkSource();
        if (new TextEncoder().encode(source).byteLength > MAX_PRELOAD_JSON)
            throw new Error("preload.json is too large");
        const preload = JSON.parse(source);
        if (!preload || preload.schemaVersion !== 1 ||
            !Array.isArray(preload.entries) || preload.entries.length > 10000)
            throw new Error("Invalid preload.json structure");
        if (preload.manifestHash !== manifestHash)
            throw new Error("preload.json was generated for a different manifest");
        // Optional story graph produced by the runtime recorder (or edited
        // by game authors) guides speculative loading after initial boot.
        const graph = new Map();
        if (preload.nodes !== undefined) {
            if (!preload.nodes || typeof preload.nodes !== "object" ||
                Array.isArray(preload.nodes) ||
                Object.keys(preload.nodes).length > 10000)
                throw new Error("Invalid preload.json nodes");
            for (const [id, value] of Object.entries(preload.nodes)) {
                if (!id || id.length > 512 || !value ||
                    !Array.isArray(value.assets) ||
                    !Array.isArray(value.next) ||
                    value.assets.length > 1000 || value.next.length > 100)
                    throw new Error("Invalid predictive scene node: " + id);
                graph.set(id, value);
            }
        }
        const byPath = new Map();
        for (const entry of preload.entries) {
            if (!entry || !validPath(entry.path) ||
                !Array.isArray(entry.ranges) ||
                !indexedSizes.has(canonical(entry.path)))
                throw new Error("Preload asset not listed in manifest");
            const key = canonical(entry.path);
            const size = indexedSizes.get(key);
            if (!byPath.has(key)) byPath.set(key, []);
            for (const range of entry.ranges) {
                if (!Array.isArray(range) || range.length !== 2 ||
                    !range.every(Number.isSafeInteger) ||
                    range[0] < 0 || range[1] <= 0 ||
                    range[0] + range[1] > size)
                    throw new Error("Invalid preload.json byte range");
                let [start, length] = range;
                let end = start + length;
                if (blockHashes.has(key)) {
                    start = Math.floor(start / CHUNK_SIZE) * CHUNK_SIZE;
                    end = Math.min(size, Math.ceil(end / CHUNK_SIZE) * CHUNK_SIZE);
                }
                byPath.get(key).push([start, end]);
            }
        }
        const items = [];
        for (const [key, ranges] of byPath) {
            const merged = [];
            for (const [start, end] of ranges.sort((a, b) => a[0] - b[0])) {
                const last = merged[merged.length - 1];
                if (last && start <= last[1]) last[1] = Math.max(last[1], end);
                else merged.push([start, end]);
            }
            for (const [start, end] of merged) {
                for (let offset = start; offset < end; offset += CHUNK_SIZE) {
                    items.push([indexedPaths.get(key), offset,
                        Math.min(CHUNK_SIZE, end - offset)]);
                    if (items.length > 100000)
                        throw new Error("preload.json contains too many chunks");
                }
            }
        }
        await storeDocument("preload", preloadScope, source).catch(error =>
            console.warn("[Kotonoha] Cannot persist optional guide:", error));
        checkSource();
        sceneGraph = graph;
        prefetchGraphText = serializePrefetchGraph();
        return {items, graph, source};
    }

    async function preloadIfPresent(progress) {
        if (clearTask) await clearTask;
        const generation = cacheGeneration;
        const plan = await preparePreload();
        if (!plan) return false;
        const pinned = new Map();
        let total = 0;
        for (const [path, start, length] of plan.items) {
            const key = canonical(path);
            if (!pinned.has(key)) pinned.set(key, []);
            pinned.get(key).push([start, length]);
            total += length;
        }
        if (total > cacheLimit()) throw new Error("Mandatory preload exceeds cache limit");
        const pinScope = scope;
        protectedBootRanges.set(pinScope, pinned);
        const controller = new AbortController();
        const {items} = plan;
        const readBootRange = (path, start, length) =>
            readRange(path, start, length).catch(() => null);
        let done = 0;
        let cursor = 0;
        let failure;
        const worker = async () => {
            while (generation === cacheGeneration && !controller.signal.aborted &&
                   cursor < items.length) {
                const [path, start, length] = items[cursor++];
                try {
                    const cached = await readBootRange(path, start, length);
                    if (generation !== cacheGeneration) return;
                    if (!cached)
                        await fetchRequiredRange(path, start, length, controller.signal);
                    if (generation === cacheGeneration &&
                        !controller.signal.aborted && progress)
                        progress(++done, items.length, path);
                } catch (error) {
                    if (!controller.signal.aborted) {
                        failure = error;
                        controller.abort();
                    }
                }
            }
        };
        try {
            await Promise.all(Array.from({length: Math.min(6, items.length)}, worker));
            if (generation !== cacheGeneration) throw abortError();
            if (failure) throw failure;
            // Quota failures may leave small guides available only in memory.
            // Verify that earlier ranges have not fallen out of that window.
            for (const item of items)
                if (!await readBootRange(...item))
                    throw new Error("Required preload does not fit in cache: " + item[0]);
            if (generation !== cacheGeneration) throw abortError();
            console.info("[Kotonoha] Preload ready:", items.length, "chunk(s)");
            return true;
        } finally {
            if (protectedBootRanges.get(pinScope) === pinned)
                protectedBootRanges.delete(pinScope);
        }
    }

    function idleYield() {
        return new Promise(resolve => {
            if (typeof window.requestIdleCallback === "function")
                window.requestIdleCallback(resolve, {timeout: 2000});
            else setTimeout(resolve, 0);
        });
    }
    // Fill the persistent cache with the rest of the catalog after the game is
    // already playable. Small files go first so more of the game becomes
    // offline-ready early; quota pressure stops speculation, never demand.
    async function warmAll(signal, onProgress = null) {
        if (clearTask) await clearTask;
        if (!scope) return 0;
        const generation = cacheGeneration;
        const downloadScope = scope;
        const canceled = () => signal?.aborted || generation !== cacheGeneration ||
            downloadScope !== scope;
        // Sort only the file list; chunk work is produced lazily so a large
        // catalog does not allocate a giant queue before the first idle yield.
        const files = [...indexedPaths.keys()].sort((a, b) =>
            (indexedSizes.get(a) || 0) - (indexedSizes.get(b) || 0));
        const totalBytes = files.reduce((sum, file) =>
            sum + (indexedSizes.get(file) || 0), 0);
        let fileIndex = 0;
        let nextStart = 0;
        let doneBytes = 0;
        let warmedBytes = 0;
        let stoppedForFailures = false;
        const reportProgress = complete => {
            if (typeof onProgress !== "function") return;
            try {
                onProgress(doneBytes, totalBytes, warmedBytes, complete);
            } catch (error) {
                console.warn("[Kotonoha] Offline download progress callback:", error);
            }
        };
        const nextWork = () => {
            while (fileIndex < files.length) {
                const file = files[fileIndex];
                const size = indexedSizes.get(file) || 0;
                if (nextStart >= size) {
                    ++fileIndex;
                    nextStart = 0;
                    continue;
                }
                const length = Math.min(CHUNK_SIZE, size - nextStart);
                const item = [indexedPaths.get(file), nextStart, length];
                nextStart += length;
                return item;
            }
            return null;
        };
        let warmed = 0;
        let failures = 0;
        const worker = async () => {
            while (!canceled() && failures < 3) {
                const item = nextWork();
                if (!item) return;
                const [path, start, length] = item;
                try {
                    const cached = await readRange(path, start, length);
                    if (canceled()) return;
                    if (!cached) {
                        await fetchRequiredRange(path, start, length, signal);
                        if (canceled()) return;
                        ++warmed;
                        warmedBytes += length;
                        failures = 0;
                    }
                    doneBytes += length;
                    reportProgress(false);
                } catch (error) {
                    if (canceled()) return;
                    if (++failures >= 3) {
                        stoppedForFailures = true;
                        console.warn("[Kotonoha] Background cache full, stopping:",
                            error);
                    }
                }
                await idleYield();
            }
        };
        const workers = Math.min(3, Math.max(1, files.length));
        await Promise.all(Array.from({length: workers}, worker));
        let allRangesCached = !canceled() && !stoppedForFailures &&
            doneBytes >= totalBytes;
        // LRU/quota eviction can remove an earlier chunk while later catalog
        // chunks are being written. "Visited every byte" is not equivalent to
        // an offline-ready catalog; verify the final persistent coverage.
        if (allRangesCached) {
            for (const file of files) {
                const path = indexedPaths.get(file);
                const size = indexedSizes.get(file) || 0;
                for (let start = 0; start < size; start += CHUNK_SIZE) {
                    const length = Math.min(CHUNK_SIZE, size - start);
                    // Do not let the bounded RAM window mask an IndexedDB
                    // eviction: offline readiness is about persistent bytes.
                    forgetRecent(path, start);
                    if (canceled() || !await readRange(path, start, length)) {
                        allRangesCached = false;
                        break;
                    }
                }
                if (!allRangesCached) break;
            }
        }
        const complete = allRangesCached;
        reportProgress(complete);
        if (warmed)
            console.info("[Kotonoha] Background cache:", warmed, "new chunk(s)");
        return warmed;
    }

    let backgroundResult = null;
    function startBackgroundPreload() {
        if (backgroundResult) return backgroundResult;
        backgroundResult = sceneEntered(activeNode, activeOracle).catch(error => {
            console.warn("[Kotonoha] Background preload failed:", error);
            return false;
        });
        return backgroundResult;
    }
    function stopBackgroundPreload() {
        if (predictionController) predictionController.abort();
    }
    let firstFrameSeen = false;
    let offlineDownloadRequested = false;
    let offlineDownloadProgress = null;
    function onFirstFrame() {
        if (firstFrameSeen) return;
        firstFrameSeen = true;
        startBackgroundPreload();
        if (offlineDownloadRequested)
            warmAll(undefined, offlineDownloadProgress).catch(error =>
                console.warn("[Kotonoha] Offline download:", error));
    }
    function requestOfflineDownload(onProgress = null) {
        offlineDownloadRequested = true;
        if (typeof onProgress === "function")
            offlineDownloadProgress = onProgress;
        return firstFrameSeen
            ? warmAll(undefined, offlineDownloadProgress)
            : Promise.resolve(0);
    }

    function ensureNode(id) {
        if (!observedNodes.has(id) && observedNodes.size < 10000)
            observedNodes.set(id, {assets: new Map(), next: new Set()});
        return observedNodes.get(id);
    }

    async function sceneEntered(nodeId, oracle = null) {
        if (clearTask) await clearTask;
        const id = String(nodeId || "");
        if (!scope || !id || id.length > 512) return;
        const previousOracle = activeOracle;
        const nextOracle = Array.isArray(oracle) ? oracle : null;
        if (activeNode && activeNode !== id) {
            const previous = ensureNode(activeNode);
            if (previous) previous.next.add(id);
        }
        activeNode = id;
        activeOracle = nextOracle;
        ensureNode(id);
        // Record early transitions, but let demand own startup bandwidth.
        if (!firstFrameSeen) return;
        // Runtime cursors can advance while predicting the same exact asset.
        // Keep that flight alive instead of aborting and immediately refetching
        // the range when the next cursor publishes the same hint.
        const oracleSignature = asset => JSON.stringify(typeof asset === "string"
            ? [asset, null] : [asset?.path, asset?.ranges ?? null]);
        if (predictionController && previousOracle?.length &&
            nextOracle?.length &&
            previousOracle.length === nextOracle.length &&
            previousOracle.every((asset, index) =>
                oracleSignature(asset) === oracleSignature(nextOracle[index])))
            return;
        // Cancel obsolete speculative transfers on story transitions.
        if (predictionController) {
            const previousPrediction = predictionController;
            // Give the synchronous runtime transition's demand reader a task
            // turn to subscribe to a matching speculative flight before
            // canceling predictions that are no longer relevant.
            setTimeout(() => previousPrediction.abort(), 0);
        }
        predictionController = new AbortController();
        const signal = predictionController.signal;
        const node = sceneGraph.get(id);
        if (!node && !activeOracle) return;
        const canSpeculate = () => !window.document?.hidden &&
            !window.navigator?.connection?.saveData &&
            !["slow-2g", "2g"].includes(window.navigator?.connection?.effectiveType);
        if (!canSpeculate()) return;
        // A missing successor has unknown dependencies. Only warm ranges that
        // every possible successor explicitly needs.
        const neighbors = (node?.next || []).map(next =>
            typeof next === "string" ? {id: next, weight: 1} : next)
            .map(next => next && Object.assign({}, next,
                {weight: Number(next.weight ?? 1)}))
            .filter(next => next && typeof next.id === "string" &&
                next.id &&
                Number.isFinite(next.weight) && next.weight > 0)
            .map(next => sceneGraph.get(next.id));
        const signature = asset => JSON.stringify(typeof asset === "string"
            ? [asset, null] : [asset?.path, asset?.ranges ?? null]);
        const shared = new Map((neighbors[0]?.assets || [])
            .map(asset => [signature(asset), asset]));
        for (const neighbor of neighbors.slice(1)) {
            const keys = new Set((neighbor?.assets || []).map(signature));
            for (const key of shared.keys())
                if (!keys.has(key)) shared.delete(key);
        }
        const work = [];
        const scheduled = new Set();
        let remaining = PREDICTION_BUDGET;
        // Reserve the small speculative budget for likely next-scene data
        // before considering the current scene. Current-scene reads are
        // already demand-driven, and cached current ranges must not consume
        // prediction capacity just because they appear first in the graph.
        const futureAssets = [
            ...(activeOracle || []),
            ...shared.values()
        ];
        for (const assets of [futureAssets, node?.assets || []]) {
            for (const asset of assets) {
                const path = typeof asset === "string" ? asset : asset?.path;
                if (!validPath(path) || remaining <= 0) continue;
                const fileSize = indexedSizes.get(canonical(path));
                if (fileSize === undefined) continue;
                const ranges = Array.isArray(asset.ranges) ? asset.ranges :
                    (Number.isSafeInteger(fileSize) && fileSize > 0
                        ? [[0, fileSize]] : []);
                for (const range of ranges) {
                    if (!Array.isArray(range) || range.length !== 2 ||
                        !range.every(Number.isSafeInteger) ||
                        range[0] < 0 || range[1] <= 0 ||
                        range[0] + range[1] > Number.MAX_SAFE_INTEGER)
                        continue;
                    for (let start = range[0], end = Math.min(range[0] + range[1], fileSize);
                         start < end && remaining > 0; start += CHUNK_SIZE) {
                        const length = Math.min(end - start, CHUNK_SIZE, remaining);
                        const key = canonical(path) + "@" + start + ":" + length;
                        if (scheduled.has(key)) continue;
                        scheduled.add(key);
                        work.push([path, start, length]);
                        remaining -= length;
                    }
                    if (remaining <= 0) break;
                }
            }
        }
        let cursor = 0;
        const worker = async () => {
            while (!signal.aborted && canSpeculate() && cursor < work.length) {
                const [path, start, length] = work[cursor++];
                try {
                    if (!await readRange(path, start, length))
                        await fetchRequiredRange(path, start, length, signal);
                } catch (error) {
                    if (!signal.aborted)
                        console.warn("[Kotonoha] Predictive prefetch failed:",
                            path, error);
                }
            }
        };
        // Keep prediction responsive without opening a burst of connections on
        // mobile networks. Demand/preload work has its own bounded scheduler.
        const workers = Math.min(2, work.length);
        await Promise.all(Array.from({length: workers}, worker));
    }

    window.KotonohaSceneEntered = sceneEntered;
    window.KotonohaAssetCache = {
        configure, readRange, recordFetch, fetchJob,
        preparePreload, preloadIfPresent,
        catalogBytes: () => [...indexedSizes.values()].reduce((sum, size) => sum + size, 0),
        requestOfflineDownload,
        warmAll, startBackgroundPreload, stopBackgroundPreload, onFirstFrame,
        buildPreload, dumpPreload, clear,
        sceneEntered, prefetchGraph: () => prefetchGraphText,
        manifestPrefetchGraph,
        storeManifest, cachedManifest, getCacheStats,
        requestPersistence: ensurePersistentStorage,
        whenWritesSettled: () => Promise.all([...pending]).then(() => {})
    };
    window.KotonohaDumpPreload = dumpPreload;
    window.KotonohaClearAssetCache = clear;
})();
