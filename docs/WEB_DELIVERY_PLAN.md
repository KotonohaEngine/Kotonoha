# Progressive delivery plan for Kotonoha

**English (US)** | [Português (Brasil)](WEB_DELIVERY_PLAN.pt-BR.md)

**Goal:** reduce transferred bytes, time to the first playable scene, and stalls during play. A CDN request for a missing range is desirable when it avoids downloading an entire file. This is an implementation and acceptance plan, not a claim of validated platform support.

## Starting point

The [Web guide](BUILD_WEB.md) describes the current path: `AssetProvider`/VFS, HTTP Range, IndexedDB cache, `preload.json` graph, and node publication by `Runtime`. The Service Worker owns the shell; it should not duplicate the range cache. Today `warmAll()` can traverse the remaining manifest after the first frame. Moving this work into the background does not reduce its byte cost.

## Implementation sequence

1. **Measure before changing policy.** Instrument demand and speculation in `Prefetch::Scheduler` and the Web backend. Per scene, record bytes received (including canceled work), speculative bytes used before eviction, hits by tier, time to first interaction, and p95 asset wait. Measure persistent storage, decoded heap, and estimated resident texture bytes separately. Use local synthetic traces; do not collect player choices.
2. **Define the content contract.** Extend `tools/web/generate_manifest.py` with a versioned schema: logical ID, size, content revision and, for large containers, offset, length, and hash per block. Use the provider index to map entries to independently readable compressed ranges; if the format requires a whole block, declare that block the minimum unit. Leave commercial files untouched. Resolve overlays before planning. Old manifests remain readable on demand; do not reuse bytes whose identity cannot be established.
3. **Schedule by story path.** The VM supplies position and transitions; the port publishes a stable scene key and the provider resolves IDs to ranges. Associate observed reads with scenes in `preload.json`; supplement them with known script dependencies. Serve blocking demand first, then certain dependencies of the current scene and the next linear sequence. At an unresolved choice, prefetch only dependencies common to all alternatives; without a reliable graph, use demand. On selection, load the confirmed route and cancel stale work without canceling a shared read still in use. Deduplicate in-flight requests. Replace automatic `warmAll()` traversal with an explicit full-download option showing estimated size.
4. **Separate content residency from game persistence.** Block lifecycle: missing → transferring → verified → available → evictable. Publish in the index only after committing bytes and metadata atomically. The contract requires lookup, commit, and eviction; test the existing adapter in `lib/web/KotonohaPreloadCache.js` first without requiring ports to use IndexedDB. On disk, use estimated quota, save headroom, and asset LRU. In RAM, bound in-flight buffers and decoded data, pinning active consumers' resources. On the GPU, the renderer budgets textures and recreates them after context loss. Texture eviction does not remove disk blocks. With storage denied, continue on demand in bounded memory.
5. **Recover and update.** Require correct `206`, `Content-Range`, size, and integrity for ranges; if a large file range returns `200`, stop before materializing the body. Retry only missing blocks with capped backoff; offline, continue while data is available and offer resume at the same scene when a required block is missing. Pause speculation in hidden tabs, data-saving mode, or degraded networks; without browser signals start with one speculative transfer and a conservative budget. Pin one manifest revision per session, publish the new one atomically between sessions, and reuse identical hashes. Collect orphan blocks only after old readers release them. A cleared cache is a cold start.
6. **Protect progress.** Keep per-app `/save` and global data outside the evictable index. Restore before reading slots; acknowledge a save in the UI only after successful persistent sync. Preserve the previous generation on error and detect cross-tab conflicts. Request persistence where available. Browsers cannot guarantee retention after clearing data or losing a device: offer versioned export/import with integrity checks, app validation, and clean-profile restore. Indicate when the latest external backup is stale. Without an off-origin copy, permanent recovery cannot be promised.

## Per-game integration and acceptance

Implement the contract once in the engine. Run the same scenario **for each slug**, not just one representative per group. Collect this additional evidence:

| `games/` | Specific proof |
|---|---|
| `example` | Distributable A/B branch fixture with byte counters per branch; first reference port. |
| `amagami`, `zero-no-tsukaima`, `luca-system` | Check actual provider ranges, including a distant container entry; no whole disc in MEMFS. |
| `school-days` | Full scene key; seek and resume media without downloading the entire GPK. Use disposable settings and saves. |
| `snow-radish-vacation`, `summer-radish-vacation`, `pmail` | Check scene change, return through load, and cancellation of old predictions. |
| `reallive`, `kirikiri`, `artemis`, `meo`, `n2system`, `ponscripter` | Map script position to a stable node; a dynamic jump without a hint must continue on demand. |
| `doki-doki-literature-club`, `katawa-shoujo` | Exercise the contract and restore saves on the native backend; `KotonohaOptions.cmake` excludes both from the bulk Web build. Web acceptance requires porting and packaging the Ren'Py/CPython runtime and running the same scenario in-browser. |

### Static port inventory (source audit)

This inventory records wiring and test-fixture evidence, not gameplay
certification. Every listed `main.cpp` forwards game events to the shared
`Engine::Event` (N2System uses `activeEngine().Event`); the engine owns shared
touch translation, navigation actions, and event dispatch. The final column
lists SDL event families found in that port's own C++ tests. Absence means only
that this token search found no such fixture, not that the input is broken.

| `games/` | Runtime `predictiveAssets()` override | Port test event families |
|---|---|---|
| `example` | Yes | mouse, keyboard |
| `amagami` | Yes | touch, mouse, keyboard, gamepad |
| `zero-no-tsukaima` | Yes | touch, mouse, keyboard, gamepad |
| `snow-radish-vacation` | Yes | touch, mouse, keyboard, gamepad |
| `summer-radish-vacation` | Yes | mouse, keyboard, gamepad |
| `meo` | Yes; reuses `SummerRuntime` | touch, mouse, keyboard |
| `doki-doki-literature-club` | No; has node identity hooks | touch, mouse, keyboard |
| `katawa-shoujo` | No override found | no SDL event-family fixture found |
| `school-days` | Yes | touch, mouse, keyboard, gamepad |
| `reallive` | Yes | touch, mouse, keyboard, gamepad |
| `kirikiri` | Yes | touch |
| `luca-system` | Yes | touch, mouse, keyboard, gamepad |
| `pmail` | Yes | touch, mouse, keyboard |
| `ponscripter` | Yes | touch, keyboard |
| `n2system` | Yes | mouse, keyboard, gamepad |
| `artemis` | Yes | touch, mouse |

MEO is a useful exception to a per-folder source search: its `main.cpp` creates
`SummerRadish::SummerRuntime`, so its predictive-asset implementation is shared
from `games/summer-radish-vacation/src/SummerRuntime.cpp`.

The runtime base can publish a node using `nodeClockKey()` or `debugNode()`,
but an override is not proof that every branch has a complete dependency graph.
Conversely, no `predictiveAssets()` override means the browser still has
demand-loading and shared graph behavior; it does not prove that no
port-authored hints exist elsewhere. The inventory is a gap list for targeted
fixtures. Global Chromium smoke coverage and `check_port_contracts.py` do not
replace per-port mouse/touch/keyboard/gamepad route tests. Katawa Shoujo and
DDLC are not in the bulk Web target set, so their browser input and predictive
delivery remain inapplicable until their Web runtimes are packaged.

## Implementation status

Implemented in the shared engine and every Web target: branch-aware prefetch
(current scene plus dependencies common to all linked successors), cancellation
on scene change, bounded single-flight speculation, rejection of `200` replies
to byte-range requests, capped retry of transient failures, SHA-256 block
identity with revision-safe cache reuse, independent cache/RAM accounting, and
an explicit opt-in full-catalog download. A published `preload.json` gates
HTTP startup and the progress bar counts each completed required block.
Slow demand reads suspend gameplay and surface a loading dialog; a failed
network read can be retried without advancing the scene. The Example, Artemis,
PONscripter, KiriKiri's source KAG runner, RealLive, and N2System's source NSS
runner supply dependencies from their scripts. The native script formats use a
bounded scan over parsed commands for loose backgrounds and sprites. At a
choice they only anticipate images shared by all available destinations.
RealLive recognizes direct
`goto_on` and `gosub_on` dispatch from the choice register. NSS scans indexed
`select`/`case` branches and only forecasts quoted image paths that resolve
to loose files. PONscripter, KAG, RealLive, and NSS refresh predictions at the
script cursor while preserving scene IDs. The ADV3 runtime in `SnowRadish`
scans literal background and sprite calls up to the first unknown operation
and warms only their compressed ranges from the DAT index. Demand reads of
those entries use the same byte range without reading ahead into an adjacent
entry. `SummerRadish` resolves literal background and sprite loads through
the shared CMP index, including numbered patch packs. `MEO` uses the same
index to warm literal music entries in upcoming timeline frames before a
choice. The demand read requests the stored range, even for compressed
entries. Opaque transitions can use demand reads or authored ranges.
The `Amagami` SCF runtime previews a literal background call from the paused
script cursor. For a contiguous archive in a 2048-byte-sector disc image,
the ARC index and disc directory identify the HTTP byte range. Raw sectors,
fragmented files, and unresolved SCF control flow keep the demand fallback.
`ZeroNoTsukaima` previews stage and picture tags on the linear path. It uses
the renderer's asset IDs and the `SCENEDAT` or `NORMAL` archive index to
request the stored range on a contiguous 2048-byte-sector image.
`Pmail` previews the next literal background or sprite call while the VM is
paused. It uses the renderer's extension order and the shared DAT index to
resolve the same range the renderer will read.
`LucaSystem` previews literal `IMAGELOAD` calls on the linear path and uses
the shared PAK image index to warm exactly the bytes requested by gameplay.
The remaining ports still need individual script integrations or authored
graphs. Save export
produces a versioned, integrity-checked `.json.gz` backup; import also accepts
older `.json` files.

Automated evidence: `node tools/web/test_preload_cache.js`,
`node tools/web/check_web_shell.js`, `python -m unittest discover -s tools/web`,
`node tools/web/web_example_smoke.js` (mouse, touch, keyboard, emulated gamepad), and
`node tools/web/test_save_backup.js` (fresh-profile restore, corrupt-backup
rejection, and gzip import) pass. The Chromium backup test also clears
IndexedDB during an explicit full download, checks that the remaining queue
stops, and verifies that a subsequent HTTP read and the save survive reload.
Cache tests cover hidden-tab/data-saver pause, offline-missing-asset recovery,
transient HTTP retries, truncated ranges, and refusal to buffer a server's
ignored large-file Range. Regression tests also verify active speculative GET
cancellation and preservation of shared demand.
`node tools/web/web_story_prefetch.js <Wasm-output-directory>` passed in
Chromium for `ArtemisGame`, `Kirikiri`, `PonscripterGame`, `RealLive`, and
`N2SystemGame` with synthetic stories and intercepted HTTP Range responses.
Each run issued one GET for the shared image, one for the selected route, and
zero bytes for the other. The shared image renders after speculative
cancellation while the same GET serves the game's demand read. RealLive uses
SEEN bytecode and loose G00 images, keeping graph ID `0`. N2System uses a
source NSS script with literal image paths, keeping `n2 | chapter main`.
The complete synthetic Chromium story-prefetch matrix was rerun against the
current Windows Emscripten outputs: all 13 fixture-supported ports passed
(`ArtemisGame`, `PonscripterGame`, `Kirikiri`, `RealLive`, `N2SystemGame`,
`Amagami`, `ZeroNoTsukaima`, `SnowRadish`, `Pmail`, `SummerRadish`, `MEO`,
`LucaSystem`, and `SchoolDays`). Across indexed fixtures the requested entry
was fetched once and adjacent entry bytes were zero; branching fixtures also
left the unchosen route unfetched. This is synthetic Chromium coverage, not
certification of all 16 applications, real retail content, or other browsers.
With a synthetic DAT file, the Chromium cache test issued only
`Range: bytes=5-10`. The demand read survived speculative cancellation and
the adjacent entries were absent from IndexedDB. The `SnowRadish` Wasm fixture
also passed: it made one GET for `GRAPHIC.DAT` at `bytes=0-16`, transferred
zero bytes of the adjacent image, and rendered the backdrop after speculative
cancellation.
The same Chromium test passed with synthetic CMP packs for `SummerRadish`
and `MEO`. `SummerRadish` fetched `PACK/GRAPHIC001.CMP` at `bytes=0-60`
and rendered the backdrop; `MEO` fetched `PACKS/SOUND.CMP` at `bytes=0-1660`
and delivered the music bytes to the gameplay read. Each made one GET for
the predicted entry, transferred zero bytes of its neighbor, and completed
the demand read after speculative cancellation. The graph IDs stayed `START`
and `A-00.XML`.
The `Amagami` fixture served a synthetic cooked ISO as `Amagami.bin`. It
issued one GET at `bytes=3784704-3785023`, transferred zero bytes of the
adjacent ARC entry, and rendered the backdrop after speculative cancellation.
The scenario kept the graph ID `PREFETCH`.
The `ZeroNoTsukaima` fixture used a synthetic Concerto disc and kept graph ID
`0005.KS`. Chromium made one GET for `ZeroNoTsukaima.bin` at
`bytes=2144256-2144575`, transferred zero bytes of the adjacent `SCENEDAT`
entry, and rendered the background after speculative cancellation.
The `Pmail` fixture used synthetic DAT packs and kept the `start.obj | pc=…`
graph ID format. Chromium made one GET for `GRAPHIC.DAT` at `bytes=0-16`,
transferred zero bytes of the adjacent entry, and rendered the backdrop
after speculative cancellation.
The `LucaSystem` fixture used synthetic PAKs and kept
`luca_system | scenario synthetic @1`. Chromium made one GET for `IMAGE.PAK`
at `bytes=56-327`, transferred zero bytes of the adjacent entry, and rendered
the backdrop after speculative cancellation.
The `SchoolDays` fixture generated 29 synthetic GPKs behind a KTRF route and a
synthetic ORS scene. Chromium made one GET for `Packs/Event00.GPK` at
`bytes=0-245`, transferred zero bytes of the adjacent archive entry, and
rendered the backdrop after speculative cancellation. The port publishes the
predicted range from the authored `CREATE_BG` event, and the QA `--node` jump
runs after the splash handoff so the scene stays in gameplay.
The browser self-test adds `REQUIRED_PRELOAD`
(failed and delayed chunks keep boot blocked, progress shows 50%) and
`DEMAND_RETRY` (overlay, suspended frame, retry, resumed read). With
`KOTONOHA_WEB_SMOKE_WEBGL=1`, the Example regains text and advances through
a mouse click after forced context loss and restoration.
The Chromium self-test accepts `KOTONOHA_WEB_SELFTEST_QUOTA_BYTES` to apply a
per-origin quota through CDP. At 1 MiB it passes preload gating, demand retry,
save sync/reload, and offline download; the constrained cache evicts ranges and
recovers them with four additional GETs. At 512 KiB the test reports
`QuotaExceededError` syncing IDBFS saves, so that profile is recorded as a
storage-capacity failure, not as a guarantee of permanent saves. Reproduce and
verify the failure is visible (without treating the unsynced save as durable)
with `KOTONOHA_WEB_SELFTEST_QUOTA_BYTES=524288` and
`KOTONOHA_WEB_SELFTEST_SAVE_QUOTA_ONLY=1`; Chromium reports
`SAVE_QUOTA_FAILURE confirmed; persistence not claimed`.
The self-test prints `RESOURCE_SNAPSHOT` with the current Wasm linear-memory
size, Chromium JS-heap counters (when exposed), `navigator.deviceMemory`,
`navigator.storage.estimate()` usage/quota, and canvas dimensions plus an RGBA
surface estimate. These are separate observables: the canvas estimate is not
total GPU usage, and browser heap/storage estimates do not represent native
device-wide memory. They are diagnostic snapshots, not target-device budgets.
The CDP quota override is reported separately as `CHROMIUM_STORAGE_QUOTA`;
Chromium's `estimate().quota` may still show a much larger origin estimate and
must not be read as the effective test limit.

The Emscripten build succeeds for all 14 configured Web targets with Asyncify
checks. Default `node tools/web/web_selftest.js` passes Range, save reload,
PWA, touch, keyboard, and mobile-resize checks. Its emulated mobile touch page
now taps the canvas center and both near-edge corners, checks the SDL finger
coordinates remain in normalized half-open `[0, 1)` bounds, and then exercises
keyboard input and landscape resize. This remains browser emulation, not
physical-device validation.
`KOTONOHA_WEB_SELFTEST_MEDIA_ONLY=1` with
`KOTONOHA_WEB_SELFTEST_MEDIA_INIT_FAIL=1` and the optional
`KOTONOHA_WEB_SELFTEST_MEDIA_FALLBACK=1` matrix pass in headless Chromium.
The fallback now keeps its 64 KiB scratch buffer off the native Wasm stack,
preserving streaming for rewindable sources and leaving the Asyncify stack
size unchanged. The matrix also forces rejection of both regular and muted
autoplay: an unexpected pause times out, FFmpeg renders a frame, and the
browser playback block clears. Explicit pauses remain exempt from the timeout.
With a synthetic `KOTONOHA_WEB_TEST_MPEG` fixture, direct MPEG playback and
MPEG-to-WebM sidecar playback also pass.

Web providers use a soft 64 MiB budget for estimated base texture residency.
After presenting a frame, the engine evicts the least recently used textures
that were neither accessed in that frame nor retained by a lease or the legacy
API. An active scene can exceed the budget. Zero no Tsukaima now looks up
pictures per frame, and N2System's NPS path leases its current backdrop until
the scene changes. The `Kotonoha.AssetProvider` regression verifies removal of
the old backdrop, retention of active references, and reloading on return.
The estimate does not cover render targets or game-owned textures.

The Example opts into WebGL renderer recovery. The engine pauses during
context loss, releases renderer-owned resources, and rebuilds its SDL window
and renderer on the same canvas after `webglcontextrestored`. Dialogue and
scene state stay in memory; the new SDL window rebinds browser input.
Ports that retain their own textures still need to release them before
opting in. Measurements on real GPUs, per-port physical playthroughs,
quota/network profiles, and Web packaging for DDLC and Katawa Shoujo
remain pending.

## Validation and release gates

- **Repeatable baseline:** run `node tools/web/test_preload_graph.js`, `node tools/web/test_preload_cache.js`, `node tools/web/test_pwa_worker.js`, and `python -m unittest discover -s tools/web -p test_serve_web.py -v`. These cover the graph, cache, worker, and HTTP server; they do not simulate an entire game.
- **Integration:** extend `lib/tests/Prefetch/PrefetchTests.cpp` and Web tests with A/B, zero quota, truncated/`200`/`416` responses, manifest change with an active reader, and invalid hash. Require zero B-exclusive bytes before selection, zero refetch of still-resident verified blocks, and zero partial block publication. Compare the exported save before and after restore (slot, scene, and flags). Run `web_example_smoke.js` with `KOTONOHA_WEB_SMOKE_WEBGL=1` to force context loss during the Example and check rendered text and progression after restoration.
- **Per-port playthrough:** cold start, play to a choice or equivalent transition, suspend mid-transfer, return offline, reconnect, save, reload, and switch revisions with one block changed. Repeat warm and after clearing origin data/importing a backup. Validate local-folder mode with no asset traffic. Use synthetic content in CI and retail samples only in authorized private QA.
- **Performance and mobile:** replay the reference and candidate trace five times per network profile and device with the same quotas. Record median time to first interaction, p95 wait, bytes, and peak usage per tier. Accept if bytes decrease on the branching trace, times do not regress beyond measured baseline variability, and each tier stays within its configured budget. Check Chromium, Firefox, and Safari and physical Android and iOS devices with real suspension; mark untested environments pending.
- **Rollout:** enable in `example` first, then port by port. Attach revision, fixture, browser/device, budgets, before/after metrics, and recovery result to each game's record. Keep a demand-only fallback that needs no save migration. Mark a port validated only after all applicable checks; record platform blockers separately.
