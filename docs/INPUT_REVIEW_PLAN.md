# Input review plan for all 16 games

**English (US)** | [Português (Brasil)](INPUT_REVIEW_PLAN.pt-BR.md)

The [input reference](INPUT.md) describes expected controls; this plan checks whether players can use them from the title screen through gameplay. Run the scenario four times per game: **keyboard only, mouse only, gamepad only, and touch only**. Switching devices during a run would hide, for example, a menu that opens with a gamepad but requires a click to close.

## 1. Review the engine and each device path

Start with `lib/tests/InputMapperTests.cpp`, `lib/tests/InputActionsTests.cpp`, and `lib/tests/NativeInputTests.cpp`. Trace each event from `Engine::Event` to the action observed on screen. Check which layer consumed it (modal, component, or game); one activation must not also reach the next screen. Use the [engine mappings](INPUT_CONTROLS.md) as the reference while preserving intentional per-game differences.

| Review | Exercise | Acceptance criterion |
|---|---|---|
| Keyboard | Without moving the mouse, traverse enabled items in both directions; confirm, go back, hold an arrow, edit text where available, and lose focus while holding skip. | Focus is visible and restored on modal close; repeat navigates without confirming; typing does not trigger shortcuts; skip stops on focus loss. |
| Mouse | In a resized window and fullscreen, test the center, edge, and outside of a target; click, scroll a list, drag, and right-click to go back where supported. | Hit testing matches the visible item; scrolling/dragging does not select; closing a window does not advance the underlying dialogue. |
| Gamepad | Start at the title with the D-pad, repeat with the stick; test `swapControllerAB` on/off, triggers, unplug while held, and reconnect. | All essential options are reachable without a cursor; confirm prompts match the configured physical button; no drift, repeat, or stuck skip after reconnecting. |
| Touch | Without injecting mouse clicks in the test, tap adjacent choices, drag a list, cancel contact, use two fingers and an edge gesture; repeat after resize or rotation where supported. | Coordinates match the screen; a tap activates once even with platform-synthesized mouse events; drag/cancel does not confirm; back gesture does not advance the story. |

## 2. Review each game integration

For each modality: launch through the normal entry point, start, advance a line, select a **non-default** option, open/close history or pause, save to a disposable slot, load, and check the scene. Cover auto/skip, settings, and return to title where offered. Record an absent feature as not applicable with a reason; an existing but unreachable feature fails. Use synthetic fixtures; isolate `--documents` and `--config` for `school-days`.

| `games/` | Additional review point |
|---|---|
| `example` | Use the same choice in all four runs as a reference; switch between VN components and an ImGui modal. |
| `amagami` | Check `VitaInput`: leave the map/backlog without changing the previous selection. |
| `artemis` | Navigate from title to choices and slots; cancel without overwriting the slot. |
| `zero-no-tsukaima` | Cross frontend, text box, and backlog; check whether an already mapped event is consumed twice. |
| `snow-radish-vacation` | Open history in a custom scene and return to the original line. |
| `summer-radish-vacation` | Navigate the map and stop skip before a choice. |
| `meo` | Traverse title, scene menu, and overlay; close only the top layer. |
| `doki-doki-literature-club` | Check text capture, wheel, and two-finger gesture without triggering dialogue shortcuts. |
| `katawa-shoujo` | Exercise a choice and slot restore in this game; a shared runtime does not replace this run. |
| `school-days` | Check priority between menu bar, choice, and Back with `SchoolDaysInputPolicy`; dismiss only the active layer. |
| `reallive` | Check the `TitleInput` to `RealLiveInput` transition: the event starting play must not select the first answer. |
| `kirikiri` | Open and close an overlay over dialogue and check where Back is routed. |
| `luca-system` | Compare pointer selection with directional focus through title and choices. |
| `pmail` | Hide/restore the text box and check that the line does not also advance. |
| `n2system` | Distinguish revealing the current line from advancing to the next one. |
| `ponscripter` | Select the second option, cancel a menu, and check the script destination. |

## Implementation status

Shared fixes are in `lib/`: duplicated touch-as-mouse events are rejected at
`Engine::Event`, mouse-to-touch synthesis is disabled at startup,
`InputMapper::reset()` releases both directional repeat and analog-axis
latches, physical mouse hover updates focus across shared menus/choices/save
slots, `SDLK_KP_ENTER`/`SDLK_SPACE` confirmation and held `SDLK_BACKSPACE`
repeat are unified across dialogs/forms, `SelectBox` clips partially visible
rows instead of dropping them, and `SettingsMenu` handles fractional touchpad
and flipped wheel deltas. Regression sequences cover the touch scroll/cancel
choice case, physical-mouse hover + keypad confirm, fractional wheel scroll,
held backspace in forms, physical-mouse reach through letterboxing, and reset
after a held stick.

Automated evidence: 12 synthetic/game input suites pass with
`ctest --test-dir out/build/linux-x64-system -R 'Kotonoha\.(NativeInput|InputMapper|InputActions)$|Amagami.VitaInput|SchoolDaysInputPolicyTest|RealLive.Input|RealLive.SelectionRules|Pmail.ComputerUi|N2System.DialoguePresentation|DokiDoki.SyntheticFlow|Ponscripter.Runtime|Artemis.Runtime' --output-on-failure`.
At 1280×720, `web_example_smoke.js` passes in headless Chromium with mouse,
touch, keyboard, and an emulated standard gamepad. Each run starts at the
title, reaches camp, opens and closes pause, selects the second option (map),
and restores a save made at the greeting. The Example accepts a default name
when the player has no text-entry device. At 960×640, both the forced
WebGL-loss run and the full mouse flow pass; the mouse flow was fixed by
mapping design coordinates through the canvas backing store (1280×720) before
CSS pixels, instead of assuming the CSS box equals the SDL window.
Interactive widgets are now declared as children of `Kotonoha::UI`
(`InGameMenu`, `GameMenu`, `ChoiceQuestionScene`, `VNTextBox`). The UI element
tree routes pointer, touch, keyboard and mapped gamepad input with stable
focus IDs, modal isolation and one-shot activation; `Kotonoha.UIElements`
covers parent/child paths, navigation wrapping, pointer/touch activation,
gamepad mapping and identity stability. Elements are hit-tested per
coordinate space, so a 640×448 port cannot steal a click from the 1280×720
engine overlay (or the reverse).
Android
`:app:assembleExampleDebug -Pabis=arm64-v8a` builds successfully. Installing the
APK on the connected device was rejected by Android (`INSTALL_FAILED_USER_RESTRICTED`);
this requires the device owner to authorize USB/app installation, so it is not
physical-device input validation. Full-suite failures in
this environment (BuildVersion, GameTitle, DebugTranslation, Presentation,
School Days runtime/media tests) reproduce with unmodified `HEAD` sources and
are not caused by these input changes.

Pending: the 64 device/manual runs in the per-game table, physical controller
hotplug, and Android/iOS resume checks.

## 3. Record evidence and decide acceptance

1. **Automation:** use existing tests in `games/<slug>/tests/`; add an SDL regression sequence when the defect lacks coverage. Compare before/after state (scene, option, modal, slot), not just the returned event. Run `ctest --test-dir build --output-on-failure` in a build configured with the ports under review and check suite inclusion with `ctest --test-dir build -N`.
2. **Integration:** after isolated runs, switch mouse → gamepad → touch → keyboard at an open choice. Suspend and resume while holding an input. Selection changes only intentionally, focus remains usable, and no action stays held.
3. **Real devices:** repeat on shipped targets: desktop with keyboard, mouse, and physical controller; Android/iOS with touch, rotation where allowed, and resume; Web with focus leaving/reentering the canvas, page scrolling, and gamepad after user interaction. Distinguish mobile browser from native app. Without a build or device, record **pending**, not passed.
4. **Per-run record:** `game | revision | platform/device | modality | screen/action | expected | observed | test or capture | result`. Start with `example`, then fill all four modalities for each of the other 15 games. Block acceptance for unreachable essential actions, double activation, wrong selection, or stuck state; fix in `lib/` when shared, in `games/<slug>/` when contextual. Repeat the original case and those of other affected consumers. This plan does not certify unexecuted runs.
