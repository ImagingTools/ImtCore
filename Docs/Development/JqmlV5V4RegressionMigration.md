# JQML v4 regression migration

The initial audit executed the 544 QML cases from v4's `test/jqml` and `test/desktop` against Qt 6.12 and v5. It also checks the 14 wheel scenarios in `test/input`. The 96 top-level MJS files include runtime-specific tests, benchmarks, runners and application integrations. Portable inline-component and handler-function checks from that collection are covered by migrated QML cases.

The migration adds 122 adapted v4 scenarios and 12 focused regressions. The migrated scenarios live under `Tools/JQML/v5/tests/diff/cases/v4_*`. Additional cases cover typed value defaults, minor import versions, Loader size resets, completion-time model updates and rich text block layout. Each case executes the same QML on Qt and v5 and compares its console trace.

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

The broad `RichText_001` through `RichText_005` measurements still expose differences between Chromium and QTextDocument, including glyph metrics, wrapping, CSS and complex block combinations. Focused regressions cover the confirmed font-size, implicit-width, paragraph, heading, list and plain-div fixes. Exact compatibility across the whole rich text measurement corpus remains a separate rendering concern.

The Map scenarios import QtLocation, which currently has no v5 runtime implementation. Several old input fixtures also need conversion into proper QtTest test functions before their fallback-heavy results can validate input delivery.
