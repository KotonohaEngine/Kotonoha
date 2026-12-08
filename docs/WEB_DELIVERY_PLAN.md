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
| `example` | Real in-app A/B choice: prefetch the common image, then fetch only the selected route asset; Chromium and Firefox HTTP/WASM fixtures record branch bytes. |
| `amagami`, `zero-no-tsukaima`, `luca-system` | Check actual provider ranges, including a distant container entry; no whole disc in MEMFS. |
| `school-days` | Full scene key; seek and resume media without downloading the entire GPK. Use disposable settings and saves. |
| `snow-radish-vacation`, `summer-radish-vacation`, `pmail` | Check scene change, return through load, and cancellation of old predictions. |
| `reallive`, `kirikiri`, `artemis`, `meo`, `n2system`, `ponscripter` | Map script position to a stable node; a dynamic jump without a hint must continue on demand. |
| `doki-doki-literature-club`, `katawa-shoujo` | Both are excluded from the bulk Web build. Opt-in Chromium fixtures run the shared CPython/Ren'Py VM with synthetic stories, branch-safe prediction, and keyboard/mouse/touch emulation. Katawa additionally checks its RPA provider identity. Retail scripts, complete app startup, saves/offline delivery, and physical devices remain unverified. |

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
| `katawa-shoujo` | No override found | synthetic touch gesture policy and gamepad confirm mapping |
| `school-days` | Yes | touch, mouse, keyboard, gamepad |
| `reallive` | Yes | touch, mouse, keyboard, gamepad |
| `kirikiri` | Yes | touch, mouse, keyboard (synthetic KAG story) |
| `luca-system` | Yes | touch, mouse, keyboard, gamepad |
| `pmail` | Yes | touch, mouse, keyboard |
| `ponscripter` | Yes | touch, mouse, keyboard |
| `n2system` | Yes | mouse, keyboard, gamepad |
| `artemis` | Yes | touch, mouse |

MEO is a useful exception to a per-folder source search: its `main.cpp` creates
`SummerRadish::SummerRuntime`, so its predictive-asset implementation is shared
from `games/summer-radish-vacation/src/SummerRuntime.cpp`.
`KatawaInputPolicyTest` now feeds synthetic finger and gamepad SDL events
through shared input policies. It covers discrete taps, cancellation of drag
and multi-finger synthetic clicks, and gamepad confirm mapping; it does not
launch the full game or establish browser/physical-device support.
The asset-free `KirikiriTouchAdvanceTest` now advances a four-line synthetic
KAG story once each via Engine touch, keyboard confirm, and left mouse click.
This is a port-level native input regression, not a Web/browser or retail-data
test.
The native `PonscripterRuntime` test now dispatches SDL right-button-down
events through `PonscripterRuntime::onEvent()` to open and reopen its in-game
menu, rather than calling the VM's right-click helper directly. The targeted
`Ponscripter.Runtime` CTest passed with the MinGW system build. This covers a
native right-click menu path; the separate synthetic WASM story fixture covers
left-click choice input, and neither establishes physical-device behavior.
The synthetic Web KAG `glink` fixture now also selects its first real
`ChoiceQuestionScene` route with Playwright Chromium keyboard, mouse, or touch.
All three modes passed with one shared-image GET, one selected-left GET, zero
right-route bytes, and the common backdrop rendered after speculative
cancellation. This checks the port's browser choice dispatch with synthetic
content; it is not physical touch validation.
The same Kirikiri fixture now enables test-only probes and sets
`masterVolume=0.37` in the Web options form. Rebuilt WASM/Chromium runs observed
`0.3700000047683716` in both the live Engine and AudioMixer for keyboard, mouse,
and touch executions. Every run retained one shared-image GET, one selected
left-route GET, and zero right-route bytes. This validates one shared option and
one synthetic branch, not retail content, every setting, or physical input.
RealLive now also has test-only probes in its app target. The rebuilt WASM
synthetic SEEN/G00 story set `masterVolume=0.37` through the Web options form;
the live Engine and AudioMixer both reported `0.3700000047683716`. Chromium
reported `RealLive WASM runtime: settings loaded and master volume applied to
its live AudioMixer`. Its branch-safe fixture still made one shared-image GET,
one left-route GET, and zero right-route bytes. This verifies one setting in
RealLive's running app with synthetic data, not all settings or retail content.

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
`test_save_backup.js` now also closes Chromium's persistent context and launches
a new browser process with the same temporary profile. It verified that a
cached asset range in IndexedDB and a synced `/save` file in IDBFS both survived
that process restart. This is evidence for one Chromium profile on this host,
not a browser guarantee against eviction, profile deletion, or device loss.
The rebuilt `KotonohaWebSelfTest` also passed in Chromium with real browser
touches at all four canvas corners; SDL reported normalized coordinates
`(0.0026, 0.0012)`, `(0.9974, 0.0012)`, `(0.0026, 0.9988)`, and
`(0.9974, 0.9988)`. Four browser mouse clicks at the same corners mapped to
the expected half-open SDL bounds `[0, 1)`. Keyboard delivery and mobile
portrait-to-landscape resize passed in the same run at emulated
`devicePixelRatio=3`. This validates the shared Web input adapter on the
synthetic self-test target, not every game's authored controls or physical
touch hardware.
The current Windows Emscripten `KotonohaWebSelfTest` run also passed its local
video/audio fixture, PWA and required-manifest checks, failed/delayed-range
preload gate, demand retry, IDBFS save/reload, interrupted full-download resume
and offline read, plus touch/mouse corner, keyboard, mobile resize, and resource
snapshot checks (`RESULT PASS`). The optional media fallback/codec matrix was
disabled. This remains synthetic Chromium coverage, not a per-game or
physical-device certification.
Cache tests cover hidden-tab/data-saver pause, offline-missing-asset recovery,
transient HTTP retries, truncated ranges, and refusal to buffer a server's
ignored large-file Range. Regression tests also verify active speculative GET
cancellation and preservation of shared demand.
The IndexedDB cache regression now simulates an asset update at the same URL
with the same byte length but a different SHA-256 in the manifest. It verifies
that the new manifest revision fetches and returns the new bytes instead of
reusing the old cached asset. `node tools/web/test_preload_cache.js` passed,
including this revision check and the existing interrupted-download resume and
quota/LRU cases. This depends on manifest hashes to distinguish same-size
updates; manifests without content hashes cannot provide that guarantee.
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
The same 13 story fixtures also passed in Playwright Firefox 159. Both browser
harnesses select an engine with `KOTONOHA_WEB_BROWSER=chromium|firefox|webkit`:

```powershell
$env:KOTONOHA_WEB_BROWSER = 'firefox'
node tools/web/web_story_prefetch.js <Wasm-output-directory> 8777 ArtemisGame
node tools/web/web_selftest.js <Wasm-self-test-output> 8766
```

The full Firefox 159 self-test now passes (`RESULT PASS`), including PWA,
required preload, interrupted-demand retry, save reload, offline download, and
mobile input. Firefox can report `registration.active === null` after the
fixture's repeated navigations while `navigator.serviceWorker.controller` is
present; the harness now accepts the controlling worker as evidence of an
active scoped PWA, and runtime caching posts to that controller when available.
Playwright WebKit 27.2 on this Windows host exposes WebGL but neither
`AudioContext` nor `webkitAudioContext`, so its game runtime fails during SDL
audio init before prefetch. Treat WebKit as an automation/browser compatibility
gap, not successful full-game validation. Close it by running this fixture in a
Safari/WebKit environment that exposes Web Audio and recording its OS, browser,
and device. Environment audit: this host is Windows 11 Pro, no Safari or
`idevice_id` is available, and `adb devices -l` lists no attached Android
devices. No physical-device or Safari/WebKit-with-audio result is claimed.
The Example now gives its cave and mountain successor nodes a common,
rendered `example/route-shared.bmp` plus distinct character images. The native
`Kotonoha.Runtime` test verifies the actual `DemoGame` graph predicts only the
common image before selection, then the selected route's own image. The
Playwright Chromium fixture passed against a rebuilt `Kotonoha.wasm` by
traversing the real Example story with SDL keyboard events, then selecting the
first `ChoiceQuestionScene` option with real browser mouse and touch input.
Repeat the touch route with
`$env:KOTONOHA_WEB_STORY_INPUT='touch'; node tools/web/web_story_prefetch.js <Wasm-output-directory> 8907 Kotonoha`.
Both inputs passed. At the real node `example | node 10`, the VM predicted only
the shared image. The server observed one 246-byte shared-image GET, then one
246-byte cave-image GET after route selection, and zero mountain-only bytes.
The HTTP manifest probe reported
`manifestIndexed: true, remoteAsset: 1`. This exposed and fixed a provider
inconsistency: `FileSystemAssetProvider::containsAsset()` accepted relative
IDs through its remote fallback, while `readAsset()` only read fallback IDs
prefixed with `game-assets/`; it now reads either spelling. Build used
Emscripten 7.0.1, and `check_wasm_asyncify.py` passed for the rebuilt artifact.
The Artemis synthetic branch fixture also now supports real browser choice
selection through `KOTONOHA_WEB_STORY_INPUT=mouse|touch`. Both Chromium runs
passed with one shared-image GET, one selected-left GET, and zero right-route
bytes. A further Chromium keyboard run passed with the same transfer counts.
The mouse run exposed a stale UI element ID scope
(`/artemis-choice/...` instead of `/artemis-gameplay/artemis-choice/...`), now
corrected in `ArtemisRuntime`. All three input modes now have explicit coverage
for this synthetic branch, not retail content or physical devices.
The Artemis fixture now also exercises the Web options-to-runtime handoff using
test-only probes. With `masterVolume=0.37`, keyboard, mouse, and touch runs each
observed `0.3700000047683716` in the active Engine and AudioMixer. All three
retained one shared-image GET, one selected-left GET, and zero right-route bytes.
This proves one shared option and one synthetic branch in Artemis WASM, not every
setting, retail content, or physical input.
The Ponscripter synthetic `select` fixture now also sets
`masterVolume=0.37` in the Web options form and probes the app's live Engine and
AudioMixer. Chromium keyboard, mouse, and touch runs each observed
`0.3700000047683716` in both. Each selected the left route with one shared-image
GET, one left-route GET, and zero right-route bytes. This is one setting and
synthetic story, not all Ponscripter options or retail/physical-device coverage.
The same fixture also passed in Playwright's emulated 390x844 mobile viewport
with keyboard, mouse, and touch. All three selected the same branch, kept
`masterVolume=0.37` applied, and fetched one shared image plus one selected
route image, with zero bytes from the unselected route. This checks CSS-to-canvas
coordinate mapping in one portrait viewport, not physical mobile browsers.
With `KOTONOHA_WEB_FAIL_SELECTED_ROUTE_ONCE=1`, the emulated mobile-touch run
also injected HTTP 503 on the selected Ponscripter image. The bounded demand
retry fetched that image successfully, continued the selected story, and still
transferred zero bytes from the unselected route. This is one synthetic
transient-error recovery, not a sustained offline or packet-loss test.
The N2System synthetic NSS fixture now opens its `ChoiceQuestionScene` after
the initial dialogue pause and selects the first route via browser keyboard,
mouse, or touch. All three Chromium runs passed: one shared-image GET, one
left-route GET, and zero right-route bytes; the shared backdrop rendered after
speculative cancellation. This adds browser coverage for the shared choice
component, not physical touch hardware.
N2System now has test-only settings probes that query its selected
`activeEngine()` (including the NSS/Nitro runtime dispatch). In the rebuilt
NSS/WASM fixture, the Web options form set `masterVolume=0.37`; the active
Engine and AudioMixer both reported `0.3700000047683716`. Chromium reported
`N2SystemGame WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. Keyboard, mouse, and touch each selected the first synthetic
branch, retaining one common-image GET, one left-route GET, and zero
right-route bytes. This checks one setting and the NSS app path, not the Nitro
runtime separately, every option, retail content, or physical input.
The Nitro title choice path had a separate input gap: its runtime accepted
keyboard navigation/confirm but ignored pointer events. `NitroTitleInput.hpp`
now maps left-click coordinates already converted by Engine and normalized SDL
finger coordinates to the same 800x600 choice boxes; right-clicks and
half-open/outside bounds do not select. The new MinGW synthetic CTest
`Kotonoha.N2System.NitroTitleInput` passed (1/1), covering both choices and
rejected inputs. This is a native helper regression, not yet a Nitro WASM
fixture, browser test, or physical-device validation.
That Nitro path now has its own synthetic WASM/Chromium fixture as well. The
fixture generated an in-memory version-3 PAK containing a tiny NPS title and
image, and exercised the real N2System app/provider/runtime dispatch. With the
Web settings form set to `masterVolume=0.37`, the Nitro runtime's active Engine
and AudioMixer probes both returned `0.3700000047683716`. Keyboard, mouse, and
touch runs each waited for the runtime's choice state and observed its selection
counter advance exactly once. This verifies the synthetic Nitro path and one
setting/input choice, not retail PAK behavior, all options, full-game prefetch,
or physical devices. The Nitro provider now retains the header/TOC and fetches
only requested entry ranges through the VFS. Its NPS runtime publishes the next
straight-line background range, but stops prediction at choices, markers, and
external scripts. The synthetic WASM fixture observed prediction range
`610-641` before the background lookup. Repeated cursor notifications with an
identical hint now preserve that flight, and cancellation on a changed hint is
deferred one task turn so the runtime's demand reader can subscribe. Keyboard,
mouse, and touch runs each made five range requests and transferred 642 bytes
from a 2,098,440-byte PAK; the predicted 32-byte range was requested only once
and reused at demand. The deterministic 2 MiB unselected entry remained
unfetched. This demonstrates coalescing in this synthetic runtime path, not
general latency or retail-file behavior. The native
`Kotonoha.NitroPak` test also verifies that mount reads no payload and an entry
read fetches only that entry's stored bytes. This synthetic byte count does not
establish peak memory or network behavior for large retail archives.
With `KOTONOHA_WEB_NITRO_FAIL_PREDICTION_ONCE=1`, Chromium returned HTTP 503
for the speculative background range; the subsequent demand retried that range
and the story still reached its choice. The failed response contributed no body
bytes, and successful transfer remained 642 bytes. This validates recovery
after one synthetic server error, not prolonged offline operation or browser
storage eviction.
The same real-node fixture passed in Playwright Firefox as well as Chromium.
KatawaShoujo builds as an Emscripten target and mounts its manifest-backed
`/game-assets` source through the shared VFS. The Ren'Py integration uses static
CPython 3.14 with a preloaded zipped stdlib; opt-in Chromium CPython and
synthetic VM story fixtures pass. Keep Web threads and dynamic extension
loading disabled until separately validated. This evidence does not establish
retail Ren'Py gameplay or complete app startup. Upstream references:
[CPython Emscripten README](https://github.com/python/cpython/blob/main/Platforms/emscripten/README.md)
and [PEP 776](https://peps.python.org/pep-0776/).
The first static CPython 3.14 Emscripten archive and zipped stdlib are staged.
The original KatawaShoujo post-link failed Binaryen Asyncify with
`Asyncify does not yet support non-number types, like references`. Removing
`emscripten_trampoline*.o` did not help, but removing `emscripten_syscalls.o`
from a temporary archive made the KatawaShoujo link succeed. That object
implements async WASI `fd_read`/`poll` using `__externref_t`. The staging script
now excludes that object only from its copied archive (the upstream build
archive remains intact), leaving Emscripten libc syscall implementations
available. The staged archive no longer contains `emscripten_syscalls.o`, and
the upstream archive still does. The rebuilt KatawaShoujo WASM passes
`check_wasm_asyncify.py`. The removed async syscall behavior still needs an
explicit runtime test.
An opt-in `DdlcPythonWasmSelfTest` target now runs without game assets and
checks CPython 3.14 imports (`copy`, `hashlib`, `math`, `random`, `zlib`) and
basic evaluation in Chromium. CPython's `zipimport` uses `_io.open_code`, which
failed with `OSError: [Errno 28] Invalid argument` on the preloaded Emscripten
path despite C stdio being able to open the same archive. The Engine now
installs an Emscripten-only open-code hook that opens the UTF-8 path with libc
and wraps the descriptor via `PyFile_FromFd`. CPython then reached the Ren'Py
bridge; exposing the available `zlib` module and raising the C stack from
Emscripten's 64 KiB default to 1 MiB allowed the browser fixture to pass:
`DdlcPythonWasmSelfTest: CPython 3.14 and stdlib OK`. It covers `copy`,
`hashlib`, `math`, `random`, `zlib`, and basic evaluation, not a Ren'Py game
script or story. The opt-in WASM link now uses a 1 MiB native stack separately
from its 1 MiB Asyncify stack. Both Ren'Py ports now have opt-in synthetic
Chromium fixtures. The DDLC fixture runs a generated `.rpyc` through Ren'Py
`Assets`, `Script`, the Python bridge, and VM; the Katawa variant also checks
`DdlcAssets::isKatawa()` and its loaded `start` label. Both create common,
left-route, and right-route image files and verify that the visible choice
predicts only `images/shared.png`. Playwright delivered four inputs per mode:
keyboard (`Space`), mouse click, and touch tap in a mobile-emulated viewport.
All modes passed on both targets. This verifies synthetic VM prediction and
input dispatch, not network byte counts, image decoding, retail scripts,
complete Ren'Py APIs, full app startup, or physical devices. The removed
async-syscall behavior remains unverified.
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
For `SummerRadish`, Chromium keyboard, mouse, and touch each skipped the
fixture's skippable `WAITTIME` and completed its pending demand read; all runs
requested `PACK/GRAPHIC001.CMP` once at `bytes=0-60`, transferred zero bytes of
the adjacent entry, and rendered the shared backdrop after cancellation. This
is browser-emulated input on a synthetic story, not physical touch validation.
The `Amagami` fixture served a synthetic cooked ISO as `Amagami.bin`. It
issued one GET at `bytes=3784704-3785023`, transferred zero bytes of the
adjacent ARC entry, and rendered the backdrop after speculative cancellation.
The scenario kept the graph ID `PREFETCH`. Chromium keyboard, mouse, and touch
input also each completed the fixture's demand read; this exercises input
delivery into the running WASM story, not selection of a route choice.
The same three inputs passed again in Playwright's emulated 390x844 portrait
viewport. Each still fetched only the same 320-byte ISO range and rendered the
backdrop. This remains browser emulation and demand-read coverage, not a route
choice or physical-device test.
The `ZeroNoTsukaima` fixture used a synthetic Concerto disc and kept graph ID
`0005.KS`. Chromium made one GET for `ZeroNoTsukaima.bin` at
`bytes=2144256-2144575`, transferred zero bytes of the adjacent `SCENEDAT`
entry, and rendered the background after speculative cancellation. Keyboard,
mouse, and touch each advanced the synthetic story's demand read; the same
single range GET and zero-neighbor-byte result held for all three modes.
The same keyboard, mouse, and touch runs passed again in Playwright's emulated
390x844 portrait viewport. Each fetched only the 320-byte `0005.KS` range and
rendered the background. This checks mobile-layout input delivery into the
synthetic demand read, not physical hardware or route selection.
The `Pmail` fixture used synthetic DAT packs and kept the `start.obj | pc=…`
graph ID format. Chromium made one GET for `GRAPHIC.DAT` at `bytes=0-16`,
transferred zero bytes of the adjacent entry, and rendered the backdrop
after speculative cancellation. Keyboard, mouse, and touch each completed the
same demand read, with the one-GET/zero-neighbor-byte result unchanged.
The same three Pmail inputs passed in Playwright's emulated 390x844 portrait
viewport. Each still fetched only `GRAPHIC.DAT` bytes `0-16` and rendered the
backdrop. This verifies mobile-layout input delivery to one synthetic DAT demand
read, not route choice or physical hardware.
The `LucaSystem` fixture used synthetic PAKs and kept
`luca_system | scenario synthetic @1`. Chromium made one GET for `IMAGE.PAK`
at `bytes=56-327`, transferred zero bytes of the adjacent entry, and rendered
the backdrop after speculative cancellation. Keyboard, mouse, and touch each
advanced the synthetic wait into the demand read; each preserved the single
range GET and zero bytes from the neighboring entry.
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
`node tools/web/test_preload_cache.js` now also isolates a transient HTTP 503
during a required boot range: the preload promise rejects, failed bytes remain
unreadable, and a second preload attempt succeeds from the same manifest. This
is a deterministic cache/HTTP fixture; Chromium separately covers the actual
WASM startup gate, and neither test implies permanent offline availability.
The Chromium self-test accepts `KOTONOHA_WEB_SELFTEST_QUOTA_BYTES` to apply a
per-origin quota through CDP. At 1 MiB it passes preload gating, demand retry,
save sync/reload, and offline download; the constrained cache evicts ranges and
recovers them with four additional GETs. At 512 KiB the test reports
`QuotaExceededError` syncing IDBFS saves, so that profile is recorded as a
storage-capacity failure, not as a guarantee of permanent saves. Reproduce and
verify the failure is visible (without treating the unsynced save as durable)
with `KOTONOHA_WEB_SELFTEST_QUOTA_BYTES=524288` and
`KOTONOHA_WEB_SELFTEST_SAVE_QUOTA_ONLY=1`; Chromium reports
`SAVE_QUOTA_FAILURE confirmed; persistence not claimed`. The quota-only path
also exports the in-memory save despite the failed IDBFS sync, decompresses and
parses the downloaded tar archive, and verifies the saved bytes; Chromium
reports `SAVE_QUOTA_BACKUP exported unsynced save bytes=56`. The export UI now
labels this as a memory-only backup and does not imply that browser persistence
recovered.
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
`node tools/web/test_generated_launch_schemas.js out/build/wasm-vcpkg/outputs
8926` reported generated launch schemas for all 16 known ports, including
shared Engine settings and School Days' custom option. Its Chromium check
rendered the Example's browser settings, changed master volume, controller
A/B, and VN text color, then confirmed all three values persisted after reload.
The test now also selects HTTP assets and intercepts the shell's startup
dependency release: before `main()`, the existing `Module.arguments` contains
`--config /save/settings.json`, and the file has the saved volume, controller,
and VN color values. This proves the Example's settings handoff to startup, not
that every port consumes every shared setting correctly in its own runtime.
The same Chromium test now selects `lxh=on` in the generated School Days
settings form and captures `--lxh` in `Module.arguments` immediately before
`main()`. It also changes the shared volume control and verifies
`masterVolume=0.3` in School Days' generated `settings.json` at that boundary.
This closes shell-to-pre-main handoff coverage for one shared setting on a
second port. Runtime consumption is checked separately below; this still does
not prove retail LxH content is mounted or played.
The native `KotonohaInfrastructureTests` now seeds the same generated settings
shape before Engine construction and checks that `masterVolume=0.4` reaches both
`Engine::GetSettings()` and the live `AudioMixer`, while controller swap and VN
text-color values are loaded. The rebuilt test executable passed from the
build `bin` directory (`Settings, logs, window/input and upscaler checks
passed`). The `KOTONOHA_WEB_SELFTEST`-only Example WASM build now exports
test-only probes for the live Engine setting and AudioMixer master gain. The
Chromium launch-schema test observed both as `0.4` after `main()` started and
reported `Example WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. This verifies the actual Example Engine runtime in WASM, not
every port runtime or every shared setting; the probes are not compiled into
normal builds.
The same test-only probe is enabled for School Days. Its synthetic GPK/KTRF
Chromium fixture changed the generated web volume setting to `0.37`, let the
shell write its schema settings path, then queried the running School Days
Engine and AudioMixer after startup. Both returned `0.3700000047683716`;
`SchoolDays WASM runtime: settings loaded and master volume applied to its live
AudioMixer` passed. The story fixture also retained selective delivery (one
`Packs/Event00.GPK` range GET and zero neighboring-entry bytes). This is a
synthetic route and one setting, not a test of retail content or all School Days
options. The overlay's SDL 3.4.16 patch contexts were updated to match that
source release; vcpkg rebuilt SDL3 and the School Days WASM target successfully.
LucaSystem now has the same probes, compiled only with
`KOTONOHA_WEB_SELFTEST`. On its rebuilt WASM target, the Chromium synthetic PAK
story changed the generated Web volume setting to `0.37`; both the live Engine
and AudioMixer returned `0.3700000047683716`. The run reported
`LucaSystem WASM runtime: settings loaded and master volume applied to its live
AudioMixer` and retained selective prefetch (`IMAGE.PAK` one range GET at
`bytes=56-327`, zero adjacent-entry bytes, backdrop rendered). This verifies one
shared setting on a third running port with synthetic assets, not all LucaSystem
settings or retail gameplay.
Pmail has now passed the same opt-in runtime settings check on its rebuilt WASM
target with synthetic DAT assets: the Web volume control set `0.37`, and both
the running Engine and AudioMixer returned `0.3700000047683716`. Chromium
reported `Pmail WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. The story fixture also passed selective delivery for
`GRAPHIC.DAT` (`bytes=0-16`, one GET, zero adjacent-entry bytes, backdrop
rendered after cancellation). This covers one shared setting and keyboard-driven
demand on a fifth port including Example, not every setting or retail content.
The same Pmail synthetic story was then run with actual Playwright mouse and
touch input (`KOTONOHA_WEB_STORY_INPUT=mouse|touch`); both reached the demand
read and passed with one `GRAPHIC.DAT` range GET (`bytes=0-16`) and zero adjacent
entry bytes. Together with the keyboard run above, all three browser input modes
are covered for this synthetic Pmail scene, not for every Pmail scene or
physical input hardware.
Zero no Tsukaima now has the same test-only Engine/AudioMixer probes. Its rebuilt
WASM synthetic disc fixture changed the Web volume setting to `0.37`; both live
values were `0.3700000047683716`. Chromium reported
`ZeroNoTsukaima WASM runtime: settings loaded and master volume applied to its
live AudioMixer`. The story also passed selective prefetch (`ZeroNoTsukaima.bin`
range `bytes=2144256-2144575`, one GET, zero adjacent-entry bytes). This proves
one shared setting in a synthetic Zero runtime, not all settings or retail
gameplay. Its story fixture also passed with keyboard, mouse, and touch, each
triggering the demand read with one range GET and zero adjacent-entry bytes.
These are synthetic scene results, not physical input or full-game coverage.
Amagami now has equivalent test-only runtime probes. In its rebuilt WASM
synthetic cooked-ISO fixture, the Web setting `masterVolume=0.37` reached both
the live Engine and AudioMixer (`0.3700000047683716`). Chromium reported
`Amagami WASM runtime: settings loaded and master volume applied to its live
AudioMixer`. Keyboard, mouse, and touch each also triggered demand for exactly
one `Amagami.bin` range (`bytes=3784704-3785023`), with zero adjacent-entry
bytes. This is one setting and synthetic scenario, not retail gameplay or
physical-device input.
Snow Radish also passed the opt-in settings probe on its rebuilt WASM target
with synthetic DAT assets: the Web form wrote `masterVolume=0.37`, and both
the live Engine and AudioMixer reported `0.3700000047683716`. Chromium reported
`SnowRadish WASM runtime: settings loaded and master volume applied to its live
AudioMixer`; the fixture retained selective delivery (`GRAPHIC.DAT`, one
`bytes=0-16` GET, zero neighboring-entry bytes, backdrop rendered). This is
one shared setting on a synthetic startup/story path, not all options or retail
content.
Summer Radish, which reuses the same runtime implementation as MEO, also passed
the opt-in settings probe on its rebuilt WASM target. With synthetic CMP assets,
the Web form wrote `masterVolume=0.37`, observed as `0.3700000047683716` by both
the running Engine and AudioMixer. Chromium reported
`SummerRadish WASM runtime: settings loaded and master volume applied to its live
AudioMixer`; the story fixture fetched one `PACK/GRAPHIC001.CMP` range
(`bytes=0-60`), zero adjacent-entry bytes, and rendered the backdrop. This adds
runtime settings evidence for the shared Summer/MEO runtime implementation, but
did not by itself validate MEO's app wiring.
MEO now has its own test-only probes and Chromium run. Its rebuilt WASM
synthetic CMP story set `masterVolume=0.37` through the Web form; both MEO's live
Engine and AudioMixer returned `0.3700000047683716`. The fixture then fetched
one `PACKS/SOUND.CMP` range (`bytes=0-1660`, zero adjacent-entry bytes) and
delivered BGM after speculative cancellation. This directly verifies MEO's app
wiring for one shared option and one synthetic audio asset, not all MEO settings
or retail/offline gameplay.
Acceptance run on the Windows host (Chromium headless, the existing
`KotonohaWebSelfTest` WASM artifact): `REQUIRED_PRELOAD passed: blocked on
failed and delayed ranges`, `DEMAND_RETRY passed: paused, retried, resumed`,
`OFFLINE_DOWNLOAD passed: interrupted 1 MiB+ file retried only its missing final
range, then survived reload and was readable offline`, and `RESULT PASS`. The
browser fixture downloaded a 1 MiB+ synthetic file in two HTTP ranges, failed
the second range once with HTTP 503, and verified the retry did not refetch its
first range or the previously cached small entry. After reload, both chunks
were read separately while the browser was offline. This proves multi-range
resume and persistence for a fixture in one Chromium profile, not permanent or
whole-game offline retention. `RESOURCE_SNAPSHOT` reported 128 MiB Wasm heap,
81.4 MB used JS heap, `navigator.deviceMemory=32` GiB, 56,516,711 bytes storage
usage / 10,793,934,951 bytes estimated quota, and a 1280x720 canvas (3,686,400
byte RGBA surface estimate). These are host-specific diagnostics, not mobile
or GPU budgets.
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
