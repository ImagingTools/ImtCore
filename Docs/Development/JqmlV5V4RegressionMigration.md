# JQML v4 regression migration

The initial audit executed the 544 QML cases from v4's `test/jqml` and `test/desktop` against Qt 6.12 and v5. It also checks the 14 wheel scenarios in `test/input`. The 96 top-level MJS files include runtime-specific tests, benchmarks, runners and application integrations. Portable inline-component and handler-function checks from that collection are covered by migrated QML cases.

The migration adds 130 adapted v4 scenarios and 18 focused regressions. The migrated scenarios live under `Tools/JQML/v5/tests/diff/cases/v4_*`. Additional cases cover typed value defaults, minor import versions, Loader size resets, completion-time model updates and rich text block layout. Each case executes the same QML on Qt and v5 and compares its console trace.

Run from `Tools/JQML/v5`:

```sh
npm run build
npm test
node tests/diff/run.js
JQML_PLAYWRIGHT=/path/to/node_modules/playwright node tests/diff/run.js
JQML_PLAYWRIGHT=/path/to/node_modules/playwright npm run test:web
```

A case's `test.json` can declare module import roots through `dirs`. Cases with `browser: true` use Chromium through Playwright and a local HTTP server. The runner explicitly reports a skip when Playwright is unavailable. Binary assets are preserved and served with the generated page.

Changes to the runtime QML compiler also require rebuilding `dist/qmlcompiler.js` with Webpack 5:

```sh
webpack --config compiler/webpack.config.js
```

The raw corpus includes diagnostic measurements and tests that require adaptation. Some keyboard and mouse cases contain fallback code that writes the expected answer when input delivery fails. Their output alone cannot establish input correctness. The migrated wheel cases use real QtTest events. Data-URL image completion can race the first Canvas paint in Qt, so the migrated Canvas check asserts the final loading state.

`Text.RichText` now uses the same HTML importer, document layout and DOM view as `TextEdit`. `Text.StyledText` and rich `AutoText` use the smaller Qt Quick tag set and its separate block/line rules. Measurement and painting share their layout, including headings, margins, lists, font sizes, CSS, tables, images and links. List markers use glyphs as Qt Quick does; the first laid-out line determines the baseline, including larger inline fonts and padding. Asynchronous image completion recomputes sizes; changing formats discards the old document. Direct JavaScript property changes also run layout atomically before painting.

All five `RichText_001` through `RichText_005` measurement cases are migrated (249 trace lines). They fix the font to Arial and set Qt's font DPI to 96. `forceLayout()` flushes Qt's deferred document changes before reading sizes. Browser and native font engines still differ in fractional advances: `test.json` declares a 1px tolerance for named physical metrics `cw/ch/iw/ih` (1.5px for `iw` in the entity-heavy first case). Labels, line counts and other trace values remain exact; the runner prints these tolerances. This is measured parity with explicit font tolerances, not a claim of pixel-identical rendering for arbitrary fonts. Browser tests separately check painted styles, geometry, link activation/hover, images, tables and format changes. A real Qt offscreen screenshot was also compared visually with Chromium.

QtLocation/QtPositioning runtime support is included for the three migrated Map scenarios: plugin parameters, coordinates and geodesic functions, Web Mercator conversion, map view properties, map items/delegates, tiles and vector shapes. Browser coverage uses deterministic tile responses to check actual painting and updates. This covers the migrated Map API; it does not imply implementation of every QtLocation service, provider or gesture type.

Several old input fixtures still need conversion into proper QtTest test functions before their fallback-heavy results can validate input delivery. The initial raw corpus audit and the curated migrated regression suite are distinct; a passing migrated suite is not a claim that every unadapted v4 harness is portable.

Collection wheel regression coverage reproduces the vertical ListView of table rows with horizontal ListViews of cells used by TableBase. A rapid wheel stream previously restarted the Flickable timeline before its first animation frame: 20 notches 10ms apart moved only 72px in v5, versus roughly 379px in Qt in the diagnostic run. The wheel now samples the pending timeline before replacing it. Qt differential coverage checks single/double steps, a rapid stream, reversal, bounds, continuing after a direct scrollbar position change and horizontal cell scrolling. Timed streams compare a range because native and JavaScript event scheduling differ; fixed isolated steps compare exact offsets. Chromium coverage exercises DOM pixel/line modes and trackpad pixel deltas.
