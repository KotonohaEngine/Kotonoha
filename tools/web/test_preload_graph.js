// Regression test for the first-run prefetch graph seed.
// Usage: node tools/web/test_preload_graph.js
const fs = require("fs");
const path = require("path");
const vm = require("vm");
const assert = require("assert");

const source = fs.readFileSync(
    path.join(__dirname, "..", "..", "lib", "web", "KotonohaPreloadCache.js"),
    "utf8");
const sandbox = {window: {}, console, URL, TextEncoder, TextDecoder,
                 setTimeout, clearTimeout};
vm.createContext(sandbox);
vm.runInContext(source, sandbox, {filename: "KotonohaPreloadCache.js"});

const cache = sandbox.window.KotonohaAssetCache;
assert.strictEqual(typeof cache.manifestPrefetchGraph, "function",
                   "manifest graph seed must be exported to the engine");
assert.strictEqual(cache.manifestPrefetchGraph(), "",
                   "no seed before a manifest is configured");

cache.configure("https://example.test/game/", JSON.stringify({
    entries: [
        {path: "nss/0_boot.nsb", size: 123},
        {path: "nss/1_day.nsb", size: 456},
        {path: "bg/bg01.png", size: 789},
        {path: "sound/bgm.ogg", size: 999}
    ]
}));

const graph = cache.manifestPrefetchGraph();
const lines = graph.split("\n");
assert(lines.includes("N\t*"), "boot seed node must exist");
assert(lines.includes("A\tnss/0_boot.nsb"), "boot asset must be hinted");
assert(lines.includes("N\tnss/1_day.nsb"), "each asset must be a node");
assert(lines.includes("A\tnss/1_day.nsb"), "asset nodes carry their own path");
assert(graph.length < 4096, "seed graph must stay small");
assert(!lines.some(line => line.startsWith("A\tbg/")),
       "only script-like boot assets are seeded first");

console.log("preload graph seed OK:", lines.length, "lines,",
            graph.length, "bytes");
