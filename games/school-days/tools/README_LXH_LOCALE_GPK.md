# Private per-locale L×H GPK builder

**English (US)** | [Português (Brasil)](README_LXH_LOCALE_GPK.pt-BR.md)

The **build_lxh_locale_gpks.py** script converts the seven extended ORS scripts
from the integrated LxH.GPK using the 273-entry L×H sidecar JSONs. It preserves
speakers, timeline order, commands, and ticks, replacing only PrintText textual
content starting at the L×H PlayMovie event. Ordinals follow the native parser's
ordering: all commands sorted by startTick, preserving original order on ties.

LxH.GPK also includes the HQ prefix. For EN, that prefix comes **exclusively
from the original Packs/Script.GPK**, identified by SHA-256
E82DC824449381B9A132AA092740C4169EB3D77A820D969046B74CA1D9DF4ADF. The builder
rejects Script - english.GPK from translations. For PT-BR, the prefix must come
from the 1859-entry Script - Brazilian.GPK with compatible seven scenes so HQ
lines never fall back to English when PT-BR is selected.

Example invocation from the repository root:

    python games/school-days/tools/build_lxh_locale_gpks.py --lxh-gpk "build/school-days-dev-control4/games/school-days/Release/Packs/LxH.GPK" --sidecars "build/school-days-dev-control4/games/school-days/Release/translations" --base-gpk "en=build/school-days-dev-control4/games/school-days/Release/Packs/Script.GPK" --base-gpk "pt-BR=build/school-days-dev-control4/games/school-days/Release/translations/Script - Brazilian.GPK" --locales en,pt-BR

The converter reads sources in memory only without extracting or modifying any
retail pack. Output files are written strictly under
tools/qa-lab/state/lxh-locales/run-ID/ as en-lxh.GPK, pt-BR-lxh.GPK, and (when a
compatible Spanish HQ base exists) es-lxh.GPK. Each GPK contains only the seven
ORS scripts without PNG, WMV, or OGG assets. The private manifest records
SHA-256, byte size, line count, and status private-not-installed. The CLI
refuses output paths outside QA state and never overwrites existing packs,
Release files, or saves.

ES: the original es-lxh.json contains seven Juan Ochoa credit lines; only the
corresponding sentinel fields are normalized to U+200B in the generated GPK
without modifying the JSON. Building a valid es-lxh.GPK requires a Spanish base
Script.GPK covering the seven HQ scenes in compatible ORS format via
--base-gpk es=PATH or --base-overlay es=DIR.

ZH-CN: the original Script - chinese.GPK uses GB18030, reordered events, and an
incompatible ORS layout; NEVER mount it directly. Use
build_chinese_compatible_gpk.py to rebuild a compatible Script.GPK using
authenticated retail commands, media, and ticks (Packs/Script.GPK) combined with
zh-CN.json dialogues. Output Script - chinese-compatible.GPK stays under
tools/qa-lab/state/chinese-compatible/run-ID/ without automatic installation:

    python -B games/school-days/tools/build_chinese_compatible_gpk.py --retail-gpk "Packs/Script.GPK" --chinese-gpk "Script - chinese.GPK" --zh-json "zh-CN.json" --ktrf "school-days-hq.ktnroute" --build

For the seven Chinese L×H ORS scripts, pass
build_lxh_locale_gpks.py --locales zh-CN --base-gpk
zh-CN="Script - chinese-compatible.GPK" with complete sidecars. Native mounting
requires BOTH certified GPKs and blocks mixing with raw translation packs or
English fallbacks.

RU: the Script - Russian.GPK + ru-lxh.GPK pair is mandatory for L×H mounting.
The only structural exception is one extra Taisuke subtitle over PlayVoice in
03-KB-D10 at ticks 403-577; all remaining retail commands and timings are
validated. Without L×H, only the explicit RETAIL_ONLY profile accepts
Script - Russian.GPK standalone.

Synthetic ORS/GPK unit tests (no licensed assets modified):

    python -m unittest discover -s games/school-days/tools -p test_build_lxh_locale_gpks.py -v

These unit tests do not replace functional game testing.
