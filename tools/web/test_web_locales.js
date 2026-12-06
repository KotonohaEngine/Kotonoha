#!/usr/bin/env node
// Test the real inline browser UI translator without a WebAssembly build.
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const html = fs.readFileSync(path.join(__dirname, "..", "..",
    "buildsystems", "cmake", "packaging", "index.html.in"), "utf8");
const marker = "// All browser startup UI text is localized";
const anchor = html.indexOf(marker);
assert(anchor >= 0, "startup language initializer must be present");
const start = html.lastIndexOf("<script>", anchor);
const end = html.indexOf("</script>", anchor);
assert(start >= 0 && end > anchor, "could not extract the locale script");
const script = html.slice(start + "<script>".length, end);
new vm.Script(script, {filename: "index.html.in:localization"});

const values = new Map();
const storage = {
    getItem(key) {return values.get(key) || null;},
    setItem(key, value) {values.set(key, value);}
};
const staticKeys = [...html.matchAll(/data-i18n="([^"]+)"/g)]
    .map(match => match[1]);
const titleKeys = [...html.matchAll(/data-i18n-title="([^"]+)"/g)]
    .map(match => match[1]);
const ariaKeys = [...html.matchAll(/data-i18n-aria-label="([^"]+)"/g)]
    .map(match => match[1]);
function createUI(language) {
    const elements = new Map();
    function node(id, dataset = {}) {
        const el = {
            id, dataset, textContent: "", title: "", attrs: {},
            setAttribute(key, value) {this.attrs[key] = value;},
            addEventListener(name, callback) {
                this.handlers ??= new Map();
                this.handlers.set(name, callback);
            },
            click() {this.handlers?.get("click")?.();}
        };
        elements.set(id, el);
        return el;
    }
    const status = node("loading-status", {i18n: "chooseSource"});
    const en = node("kotonoha-lang-en");
    const pt = node("kotonoha-lang-pt");
    const local = node("select-local-assets", {i18n: "localFolder"});
    const remote = node("use-server-assets", {i18n: "useHttp"});
    const title = node("add-browser-folder", {i18nTitle: "mountFolder"});
    const aria = node("browser-folder-tools", {i18nAriaLabel: "gameFolders"});
    // The same inline script also installs the runtime asset-wait dialog.
    // Model its actual HTML nodes rather than ignoring the initializer.
    for (const id of ["asset-wait", "asset-wait-message", "asset-wait-retry"])
        assert(html.includes('id="' + id + '"'), "missing asset-wait DOM node " + id);
    const dialog = node("asset-wait");
    dialog.open = false;
    dialog.showModal = () => {dialog.open = true;};
    dialog.close = () => {dialog.open = false;};
    const waitMessage = node("asset-wait-message");
    const waitRetry = node("asset-wait-retry", {i18n: "retryAsset"});
    waitRetry.hidden = true;
    const docs = new Map([
        ["[data-i18n]", [status, local, remote, waitRetry]],
        ["[data-i18n-title]", [title]],
        ["[data-i18n-aria-label]", [aria]]
    ]);
    const document = {
        documentElement: {lang: ""},
        querySelectorAll(query) {return docs.get(query) || [];},
        getElementById(id) {return elements.get(id);}
    };
    const muteChanges = [];
    const window = {
        KotonohaSetAssetWaitMediaMuted(value) {muteChanges.push(value);}
    };
    let now = 0;
    let nextTimer = 0;
    const timers = new Map();
    function advance(ms) {
        now += ms;
        for (const [id, timer] of timers) {
            if (timer.due <= now) {
                timers.delete(id);
                timer.callback();
            }
        }
    }
    vm.runInNewContext(script, {
        window, document, navigator: {language}, localStorage: storage,
        String, console, performance: {now: () => now},
        setTimeout(callback, delay) {
            const id = ++nextTimer;
            timers.set(id, {callback, due: now + delay});
            return id;
        },
        clearTimeout(id) {timers.delete(id);}
    }, {filename: "index.html.in:localization"});
    return {window, document, status, en, pt, local, remote, title, aria,
        dialog, waitMessage, waitRetry, advance, muteChanges};
}
const first = createUI("en-US");
assert.equal(first.document.documentElement.lang, "en");
assert.equal(first.local.textContent, "Use local folder");
assert.equal(first.remote.textContent, "Use HTTP(S)");
assert.equal(first.waitRetry.textContent, "Retry");
first.window.KotonohaBeginAssetWait("menu.dat");
first.advance(180);
assert.equal(first.dialog.open, false, "startup must not show an in-game wait");
first.window.KotonohaRuntimeStarted = true;
first.window.KotonohaBeginAssetWait("menu.dat");
assert.equal(first.waitMessage.textContent, "Loading required asset: menu.dat");
first.advance(179);
assert.equal(first.dialog.open, false, "short waits must not open the dialog");
assert.deepEqual(first.muteChanges, [], "short waits must not mute playback");
first.advance(1);
assert.equal(first.dialog.open, true);
assert.deepEqual(first.muteChanges, [true], "visible asset wait mutes playback");
let cancelled = false;
first.dialog.handlers.get("cancel")({preventDefault() {cancelled = true;}});
assert.equal(cancelled, true, "the asset-wait dialog cannot be dismissed while loading");
first.window.KotonohaEndAssetWait();
first.advance(119);
assert.deepEqual(first.muteChanges, [true], "audio remains muted until dialog closes");
first.advance(1);
assert.equal(first.dialog.open, false);
assert.deepEqual(first.muteChanges, [true, false], "closing restores playback");
assert.equal(first.window.KotonohaTakeAssetWaitSeconds(), 0.18);
assert.equal(first.window.KotonohaTakeAssetWaitSeconds(), 0);
first.window.KotonohaStatus("preloadProgress",
    {done: 1, total: 3, path: "menu.dat"});
assert.equal(first.status.textContent,
    "Required preload: 1/3 chunks — menu.dat");
first.pt.click();
assert.equal(first.document.documentElement.lang, "pt-BR");
assert.equal(first.local.textContent, "Usar pasta local");
assert.equal(first.waitRetry.textContent, "Tentar novamente");
first.window.KotonohaBeginAssetWait("menu.dat");
assert.equal(first.waitMessage.textContent, "Carregando asset necessário: menu.dat");
first.window.KotonohaEndAssetWait();
first.advance(180);
assert.equal(first.dialog.open, false, "a completed short wait must not open a dialog");
assert.deepEqual(first.muteChanges, [true, false], "completed short waits do not alter audio");
assert.equal(first.status.textContent,
    "Preload obrigatório: 1/3 blocos — menu.dat");
assert.equal(first.title.title, "Montar uma pasta local no filesystem");
assert.equal(first.aria.attrs["aria-label"], "Pastas do jogo");
assert.equal(first.pt.attrs["aria-pressed"], "true");
assert.equal(values.get("kotonoha-language"), "pt");
const reloaded = createUI("en-US");
assert.equal(reloaded.document.documentElement.lang, "pt-BR",
    "stored preference must override browser's default language");
reloaded.en.click();
assert.equal(reloaded.document.documentElement.lang, "en");
assert.equal(reloaded.aria.attrs["aria-label"], "Game folders");
assert.equal(values.get("kotonoha-language"), "en");
for (const key of [...staticKeys, ...titleKeys, ...ariaKeys]) {
    assert.notEqual(reloaded.window.KotonohaText(key), key,
        "missing translation for HTML key " + key);
    reloaded.pt.click();
    assert.notEqual(reloaded.window.KotonohaText(key), key,
        "missing Portuguese translation for HTML key " + key);
    reloaded.en.click();
}
console.log("Kotonoha EN/PT browser startup localization tests passed.");
